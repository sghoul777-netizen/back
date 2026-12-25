#include <cstdio>
#include <cstdlib>
#include "processor.h"
int main() {
    for (int rate : {8000, 16000, 44100, 48000}) for (int ch : {1, 2}) for (int mode : {1, 2}) {
        Processor p(rate, ch);
        srand(7);
        double in = 0, out = 0;
        size_t low = 1u << 30;
        for (int done = 0; done < rate * 5;) {
            int frames = 1 + rand() % (rate / 25);
            std::vector<int16_t> b(frames * ch);
            for (auto& s : b) s = int16_t(rand() % 6000 - 3000);
            if (done > rate) for (auto s : b) in += double(s) * s;
            p.process(b.data(), int(b.size()), mode);
            if (done > rate) for (auto s : b) out += double(s) * s;
            low = std::min(low, p.buffered());
            done += frames;
        }
        printf("rate=%5d ch=%d mode=%d noise %.1f dB, min spare %zu\n", rate, ch, mode, 10 * log10(out / in + 1e-12), low);
    }
}
