// Pure C++ (no Android) so it can be tested on a PC. Keeps sample count unchanged.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>
#include "rnnoise.h"
#include "vfdf.h"

struct Resampler {
    double step, pos = 0;
    float prev = 0;
    Resampler(int from, int to) : step(double(from) / to) {}
    void run(const float* in, int n, std::vector<float>& out) {
        if (n <= 0) return;
        while (pos < n - 1) {
            int i = int(std::floor(pos));
            float a = i < 0 ? prev : in[i], b = in[i + 1];
            out.push_back(a + (b - a) * float(pos - i));
            pos += step;
        }
        pos -= n;
        prev = in[n - 1];
    }
};

class Processor {
    static constexpr int FRAME = 480;       // 10 ms at 48 kHz
    static constexpr int RNN_DELAY = 960;   // measured delay of rnnoise 0.2
    int rate, channels, applied = -1;
    bool dirty = false;
    void* st = nullptr;  // DeepFilterNet state, null while the model is loading
    DenoiseState* rnn = nullptr;
    int engine = -1, hang = 0;
    float gain = 1;
    std::deque<float> dry, gains;  // gains: what each frame still inside the model was boosted by
    float level = 0;
    Resampler up, down;
    std::vector<float> in48;
    std::deque<float> out;

    void reset() {
        vfdf_free(st);  // a fresh clone on the next frame carries no old audio
        st = nullptr;
        if (rnn) rnnoise_destroy(rnn);
        rnn = nullptr;
        applied = -1;
        hang = 0;
        gain = 1;
        dry.assign(RNN_DELAY, 0.f);
        level = 0;
        // model delay in frames: DeepFilterNet3 3, low latency 1, RNNoise 2
        gains.assign(engine == 0 ? 3 : engine == 1 ? 1 : 2, 1.f);
        up = Resampler(rate, 48000);
        down = Resampler(48000, rate);
        in48.clear();
        out.assign(rate / 100 + 16, 0.f);
        dirty = false;
    }

    void rnnoise(const float* x, float* y, int mode) {
        if (!rnn) rnn = rnnoise_create(nullptr);
        float vad = rnnoise_process_frame(rnn, y, x);
        if (vad > 0.6f) hang = 30; else if (hang > 0) hang--;
        float target = (mode == 2 && hang == 0) ? 0.05f : 1.f;
        for (int i = 0; i < FRAME; i++) {
            dry.push_back(x[i]);
            float d = dry.front();
            dry.pop_front();
            gain += (target - gain) * (target > gain ? 0.01f : 0.001f);
            y[i] = mode == 1 ? 0.75f * y[i] + 0.25f * d : y[i] * gain;
        }
    }

    // The HAL hands us the mics before the vendor gain, so speech is very quiet and the
    // networks take it for silence. Boost it going in and undo the same boost coming out.
    float boost(const float* x) {
        float peak = 0, sum = 0;
        for (int i = 0; i < FRAME; i++) {
            peak = std::max(peak, std::fabs(x[i]));
            sum += x[i] * x[i];
        }
        level = std::max(std::sqrt(sum / FRAME), level * 0.997f);
        float g = std::max(1.f, std::min(300.f, 3300.f / std::max(level, 1.f)));
        if (!levelFix) g = 1;
        if (peak * g > 30000.f) g = 30000.f / peak;
        return g;
    }

    void frame(const float* raw, int mode) {
        float y[FRAME], in[FRAME], x[FRAME];
        const float g = boost(raw);
        for (int i = 0; i < FRAME; i++) x[i] = raw[i] * g;
        gains.push_back(g);
        const float undo = gains.front();
        gains.pop_front();
        if (engine != 2 && !st) st = vfdf_new(engine);
        bool done = false;
        if (engine == 2) {
            rnnoise(x, y, mode);
        } else if (st) {
            if (mode != applied) {  // standard keeps some ambience, voice-only removes all it can
                vfdf_set(st, mode == 1 ? 18.f : 40.f, 0.f);
                applied = mode;
            }
            for (int i = 0; i < FRAME; i++) in[i] = x[i] / 32768.f;
            done = vfdf_process(st, in, y) != 0;
        }
        if (engine != 2)
            for (int i = 0; i < FRAME; i++) y[i] = done ? y[i] * 32768.f : raw[i] * undo;
        for (int i = 0; i < FRAME; i++) y[i] /= undo;
        if (rate == 48000) out.insert(out.end(), y, y + FRAME);
        else {
            std::vector<float> r;
            down.run(y, FRAME, r);
            out.insert(out.end(), r.begin(), r.end());
        }
    }

public:
    static inline int (*engineSource)() = nullptr;
    static inline bool levelFix = true;  // off only in the test, to show what it fixes
    Processor(int r, int c) : rate(r), channels(c < 1 ? 1 : c), up(r, 48000), down(48000, r) { reset(); }
    ~Processor() {
        vfdf_free(st);
        if (rnn) rnnoise_destroy(rnn);
    }
    Processor(const Processor&) = delete;

    // mode: 0 = untouched, 1 = standard, 2 = voice only. pcm is interleaved.
    void process(int16_t* pcm, int samples, int mode) {
        std::vector<float> f(pcm, pcm + samples);
        process(f.data(), samples, mode);
        if (mode != 0)
            for (int i = 0; i < samples; i++) pcm[i] = int16_t(f[i]);
    }

    // same, on floats in the int16 range (keeps the precision of 24-bit input)
    void process(float* pcm, int samples, int mode) {
        if (mode == 0) { dirty = true; return; }
        int wanted = engineSource ? engineSource() : 0;
        if (dirty || wanted != engine) {
            engine = wanted;
            reset();
        }
        int frames = samples / channels;
        std::vector<float> mono(frames);
        for (int i = 0; i < frames; i++) {
            float s = 0;
            for (int c = 0; c < channels; c++) s += pcm[i * channels + c];
            mono[i] = s / channels;
        }
        if (rate == 48000) in48.insert(in48.end(), mono.begin(), mono.end());
        else up.run(mono.data(), frames, in48);
        size_t used = 0;
        for (; used + FRAME <= in48.size(); used += FRAME) frame(&in48[used], mode);
        in48.erase(in48.begin(), in48.begin() + used);
        for (int i = 0; i < frames; i++) {
            float v = 0;
            if (!out.empty()) { v = out.front(); out.pop_front(); }
            float s = std::max(-32768.f, std::min(32767.f, v));
            for (int c = 0; c < channels; c++) pcm[i * channels + c] = s;
        }
    }
    size_t buffered() const { return out.size(); }
};
