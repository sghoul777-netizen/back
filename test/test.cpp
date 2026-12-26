// Noise-only input must be strongly reduced, sample counts kept, and fast enough.
#include <chrono>
#include <cstring>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "processor.h"
// samples of a 16-bit mono 48 kHz wav
static std::vector<int16_t> wav(const char* path) {
    std::vector<char> d;
    if (FILE* f = fopen(path, "rb")) {
        for (int c; (c = fgetc(f)) != EOF;) d.push_back(char(c));
        fclose(f);
    }
    for (size_t i = 12; i + 8 < d.size();) {
        uint32_t n;
        memcpy(&n, &d[i + 4], 4);
        if (!memcmp(&d[i], "data", 4)) {
            std::vector<int16_t> s(std::min<size_t>(n, d.size() - i - 8) / 2);
            memcpy(s.data(), &d[i + 8], s.size() * 2);
            return s;
        }
        i += 8 + n + (n & 1);
    }
    return {};
}
// how much of a clean voice survives, at a given recording level
static double kept(const std::vector<int16_t>& voice, double dB, int mode) {
    Processor p(48000, 1);
    double in = 0, out = 0;
    for (size_t at = 0; at + 960 <= voice.size(); at += 960) {
        float b[960];
        for (int i = 0; i < 960; i++) b[i] = voice[at + i] * float(pow(10, dB / 20));
        for (float v : b) in += double(v) * v;
        p.process(b, 960, mode);
        for (float v : b) out += double(v) * v;
    }
    return 10 * log10(out / in + 1e-12);
}
int main() {
    vfdf_prewarm();
    for (int kind : {0, 1}) {
        void* probe = nullptr;
        for (int i = 0; i < 600 && !(probe = vfdf_new(kind)); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!probe) { printf("model %d did not load\n", kind); return 1; }
        vfdf_free(probe);
    }
    static int engine = 0;
    Processor::engineSource = [] { return engine; };
    int failed = 0;
    auto voice = wav("voice.wav");
    if (voice.empty()) { puts("no voice.wav"); return 1; }
    for (int nn : {0, 1, 2}) for (int mode : {1, 2}) for (double dB : {0.0, -30.0, -45.0}) {
        engine = nn;
        Processor::levelFix = false;
        double before = kept(voice, dB, mode);
        Processor::levelFix = true;
        double after = kept(voice, dB, mode);
        printf("voice nn=%d mode=%d level %+.0f dB: kept %.1f dB (without fix %.1f)\n", nn, mode, dB, after, before);
        if (after < -4) failed = 1;
    }
    for (int nn : {0, 1, 2}) for (int rate : {16000, 48000}) for (int mode : {1, 2}) {
        engine = nn;
        Processor p(rate, 1);
        srand(7);
        double in = 0, out = 0;
        auto begin = std::chrono::steady_clock::now();
        for (int done = 0; done < rate * 5;) {
            int frames = rate / 50;
            std::vector<int16_t> b(frames);
            for (auto& s : b) s = int16_t(rand() % 6000 - 3000);
            if (done > rate) for (auto s : b) in += double(s) * s;
            p.process(b.data(), frames, mode);
            if (done > rate) for (auto s : b) out += double(s) * s;
            done += frames;
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() / 250;
        double db = 10 * log10(out / in + 1e-12);
        printf("nn=%d ", nn);
        printf("rate=%5d mode=%d noise %.1f dB, %.2f ms per 20 ms block\n", rate, mode, db, ms);
        if (db > (nn == 2 ? -6 : -10) || ms > 10) failed = 1;
    }
    return failed;
}
