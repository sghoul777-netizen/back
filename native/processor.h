// Pure C++ (no Android) so it can be tested on a PC. Keeps sample count unchanged.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>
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
    static constexpr int FRAME = 480;  // 10 ms at 48 kHz
    int rate, channels, applied = -1;
    bool dirty = false;
    void* st = nullptr;  // DeepFilterNet state, null while the model is loading
    Resampler up, down;
    std::vector<float> in48;
    std::deque<float> out;

    void reset() {
        vfdf_free(st);  // a fresh clone on the next frame carries no old audio
        st = nullptr;
        applied = -1;
        up = Resampler(rate, 48000);
        down = Resampler(48000, rate);
        in48.clear();
        out.assign(rate / 100 + 16, 0.f);
        dirty = false;
    }

    void frame(const float* x, int mode) {
        float y[FRAME], in[FRAME];
        if (!st) st = vfdf_new();
        bool done = false;
        if (st) {
            if (mode != applied) {  // standard keeps some ambience, voice-only removes all it can
                vfdf_set(st, mode == 1 ? 18.f : 100.f, mode == 1 ? 0.f : 0.02f);
                applied = mode;
            }
            for (int i = 0; i < FRAME; i++) in[i] = x[i] / 32768.f;
            done = vfdf_process(st, in, y) != 0;
        }
        for (int i = 0; i < FRAME; i++) y[i] = done ? y[i] * 32768.f : x[i];
        if (rate == 48000) out.insert(out.end(), y, y + FRAME);
        else {
            std::vector<float> r;
            down.run(y, FRAME, r);
            out.insert(out.end(), r.begin(), r.end());
        }
    }

public:
    Processor(int r, int c) : rate(r), channels(c < 1 ? 1 : c), up(r, 48000), down(48000, r) { reset(); }
    ~Processor() { vfdf_free(st); }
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
