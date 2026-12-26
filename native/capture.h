// Denoise microphone data right after the vendor audio HAL reads it from PAL.
// Only active while a VoiceFocus effect (attached to mic sources only) is running.
#pragma once
#include <sys/types.h>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include "gothook.h"
#include "processor.h"

namespace capture {

struct Config { int rate, channels; size_t frames; };
struct PalBuffer { uint8_t* buffer; size_t size; };  // leading fields of struct pal_buffer
// One processor per channel: the vendor algorithm that runs next still gets separate mics.
struct Stream { std::vector<std::unique_ptr<Processor>> dsp; size_t bytes; int width; };
using Read = ssize_t (*)(void*, PalBuffer*);

inline std::mutex mutex;
inline std::map<const void*, Config> active;  // running effect instances
inline std::map<const void*, Stream> streams;  // one processor per PAL stream
inline Read original = nullptr;
inline int (*modeSource)() = nullptr;
inline size_t lastSkipped = 0;
inline int places = 0;
inline long reads = 0, processed = 0;
inline double spentMs = 0;
inline float peaks[2] = {0, 0};  // input peak per mic channel, int16 scale

inline ssize_t hooked(void* handle, PalBuffer* b) {
    ssize_t got = original(handle, b);
    if (got <= 0 || !b || !b->buffer || size_t(got) > b->size) return got;
    std::lock_guard<std::mutex> lock(mutex);
    if (active.empty()) return got;
    reads++;
    int mode = modeSource ? modeSource() : 0;
    auto it = streams.find(handle);
    if (it == streams.end() || it->second.bytes != b->size) {
        // The buffer must hold exactly one effect period: either 24-in-32-bit (ColorOS
        // reads the mics as stereo S24_LE before its own algorithm) or plain PCM16.
        const Config* match = nullptr;
        int width = 0, channels = 0;
        for (auto& a : active) {
            const size_t frames = a.second.frames;
            if (b->size == frames * 8) { match = &a.second; width = 4; channels = 2; }
            else if (b->size == frames * a.second.channels * 2) { match = &a.second; width = 2; channels = a.second.channels; }
        }
        if (!match) {
            if (lastSkipped != b->size) LOGI("capture: unexpected buffer of %zu bytes, left as is", b->size);
            lastSkipped = b->size;
            return got;
        }
        LOGI("capture: processing %zu-byte buffers, rate=%d ch=%d bits=%d mode=%d nn=%d", b->size, match->rate, channels, width * 8, mode,
             Processor::engineSource ? Processor::engineSource() : 0);
        Stream s{{}, b->size, width};
        for (int c = 0; c < channels; c++) s.dsp.push_back(std::make_unique<Processor>(match->rate, 1));
        it = streams.insert_or_assign(handle, std::move(s)).first;
    }
    Stream& s = it->second;
    const auto begin = std::chrono::steady_clock::now();
    const int channels = int(s.dsp.size());
    const int frames = int(got) / (s.width * channels);
    std::vector<float> mono(frames);
    for (int c = 0; c < channels; c++) {
        if (s.width == 4) {
            auto* p = reinterpret_cast<int32_t*>(b->buffer) + c;
            for (int i = 0; i < frames; i++)  // low 24 bits, sign taken from bit 23
                mono[i] = float(int32_t(uint32_t(p[i * channels]) << 8) >> 8) / 256.f;
            for (float v : mono) peaks[c & 1] = std::max(peaks[c & 1], std::fabs(v));
            s.dsp[c]->process(mono.data(), frames, mode);
            if (mode != 0)
                for (int i = 0; i < frames; i++) p[i * channels] = int32_t(mono[i] * 256.f);
        } else {
            auto* p = reinterpret_cast<int16_t*>(b->buffer) + c;
            for (int i = 0; i < frames; i++) mono[i] = p[i * channels];
            s.dsp[c]->process(mono.data(), frames, mode);
            if (mode != 0)
                for (int i = 0; i < frames; i++) p[i * channels] = int16_t(mono[i]);
        }
    }
    processed++;
    spentMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    return got;
}

inline void install() {
    static std::once_flag once;
    std::call_once(once, [] {
        places = gotHook("libaudiocorehal.qti.so", "pal_stream_read", reinterpret_cast<void*>(&hooked),
                        reinterpret_cast<void**>(&original));
    });
}
inline void start(const void* effect, Config c) {
    std::lock_guard<std::mutex> lock(mutex);
    active[effect] = c;
    reads = processed = 0;
    spentMs = 0;
    peaks[0] = peaks[1] = 0;
    lastSkipped = 0;
    LOGI("capture: hooked pal_stream_read in %d place(s)", places);
}
inline void stop(const void* effect) {
    std::lock_guard<std::mutex> lock(mutex);
    if (active.erase(effect)) LOGI("capture: session end, %ld reads, %ld processed, %.1f ms per block", reads, processed, processed ? spentMs / processed : 0.0);
    if (processed)
        LOGI("capture: input peak mic1 %.0f dBFS, mic2 %.0f dBFS", 20 * std::log10(peaks[0] / 32768 + 1e-9),
             20 * std::log10(peaks[1] / 32768 + 1e-9));
    if (active.empty()) streams.clear();
}

}  // namespace capture
