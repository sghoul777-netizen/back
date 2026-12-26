// Pure C++ (no Android) so it can be tested on a PC. Keeps sample count unchanged.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>
#include "rnnoise.h"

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
    int rate, channels, hang = 0;
    float gain = 1;
    bool dirty = false;
    DenoiseState* st;
    Resampler up, down;
    std::vector<float> in48;
    std::deque<float> dry, out;

    void reset() {
        rnnoise_init(st, nullptr);
        up = Resampler(rate, 48000);
        down = Resampler(48000, rate);
        in48.clear();
        dry.assign(RNN_DELAY, 0.f);
        out.assign(rate / 100 + 16, 0.f);
        hang = 0;
        gain = 1;
        dirty = false;
    }

    void frame(const float* x, int mode) {
        float y[FRAME];
        float vad = rnnoise_process_frame(st, y, x);
        if (vad > 0.6f) hang = 30; else if (hang > 0) hang--;
        float target = (mode == 2 && hang == 0) ? 0.05f : 1.f;
        for (int i = 0; i < FRAME; i++) {
            dry.push_back(x[i]);
            float d = dry.front();
            dry.pop_front();
            gain += (target - gain) * (target > gain ? 0.01f : 0.001f);
            y[i] = mode == 1 ? 0.75f * y[i] + 0.25f * d : y[i] * gain;
        }
        if (rate == 48000) out.insert(out.end(), y, y + FRAME);
        else {
            std::vector<float> r;
            down.run(y, FRAME, r);
            out.insert(out.end(), r.begin(), r.end());
        }
    }

public:
    Processor(int r, int c) : rate(r), channels(c < 1 ? 1 : c), st(rnnoise_create(nullptr)),
                              up(r, 48000), down(48000, r) { reset(); }
    ~Processor() { rnnoise_destroy(st); }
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
        if (dirty) reset();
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
