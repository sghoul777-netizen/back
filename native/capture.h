// Denoise microphone data right after the vendor audio HAL reads it from PAL.
// Only active while a VoiceFocus effect (attached to mic sources only) is running.
#pragma once
#include <sys/types.h>
#include <map>
#include <memory>
#include <mutex>
#include "gothook.h"
#include "processor.h"

namespace capture {

struct Config { int rate, channels; size_t frames; };
struct PalBuffer { uint8_t* buffer; size_t size; };  // leading fields of struct pal_buffer
struct Stream { std::unique_ptr<Processor> dsp; size_t bytes; };
using Read = ssize_t (*)(void*, PalBuffer*);

inline std::mutex mutex;
inline std::map<const void*, Config> active;  // running effect instances
inline std::map<const void*, Stream> streams;  // one processor per PAL stream
inline Read original = nullptr;
inline int (*modeSource)() = nullptr;
inline size_t lastSkipped = 0;

inline ssize_t hooked(void* handle, PalBuffer* b) {
    ssize_t got = original(handle, b);
    if (got <= 0 || !b || !b->buffer || size_t(got) > b->size) return got;
    std::lock_guard<std::mutex> lock(mutex);
    if (active.empty()) return got;
    int mode = modeSource ? modeSource() : 0;
    auto it = streams.find(handle);
    if (it == streams.end() || it->second.bytes != b->size) {
        const Config* match = nullptr;  // PCM16 buffer of exactly the effect's size
        for (auto& a : active)
            if (a.second.frames * a.second.channels * 2 == b->size) match = &a.second;
        if (!match) {
            if (lastSkipped != b->size) LOGI("capture: unexpected buffer of %zu bytes, left as is", b->size);
            lastSkipped = b->size;
            return got;
        }
        LOGI("capture: processing %zu-byte buffers, rate=%d ch=%d mode=%d", b->size, match->rate, match->channels, mode);
        it = streams.insert_or_assign(handle, Stream{std::make_unique<Processor>(match->rate, match->channels), b->size}).first;
    }
    it->second.dsp->process(reinterpret_cast<int16_t*>(b->buffer), int(got / 2), mode);
    return got;
}

inline void install() {
    static std::once_flag once;
    std::call_once(once, [] {
        int n = gotHook("libaudiocorehal.qti.so", "pal_stream_read", reinterpret_cast<void*>(&hooked),
                        reinterpret_cast<void**>(&original));
        LOGI("capture: hooked pal_stream_read in %d place(s)", n);
    });
}
inline void start(const void* effect, Config c) {
    std::lock_guard<std::mutex> lock(mutex);
    active[effect] = c;
}
inline void stop(const void* effect) {
    std::lock_guard<std::mutex> lock(mutex);
    active.erase(effect);
    if (active.empty()) streams.clear();
}

}  // namespace capture
