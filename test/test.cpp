// Noise-only input must be strongly reduced, sample counts kept, and fast enough.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "processor.h"
int main() {
    vfdf_prewarm();
    void* probe = nullptr;
    for (int i = 0; i < 600 && !(probe = vfdf_new()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!probe) { puts("model did not load"); return 1; }
    vfdf_free(probe);
    int failed = 0;
    for (int rate : {16000, 48000}) for (int mode : {1, 2}) {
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
        printf("rate=%5d mode=%d noise %.1f dB, %.2f ms per 20 ms block\n", rate, mode, db, ms);
        if (db > -10 || ms > 10) failed = 1;
    }
    return failed;
}
