// VoiceFocus: AIDL (v4) audio pre-processing effect, loaded by the vendor effect HAL.
#include <aidl/android/hardware/audio/effect/BnEffect.h>
#include <android/log.h>
#include <sys/resource.h>
#include <sys/system_properties.h>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>
#include "fmq.h"
#include "processor.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "VoiceFocus", __VA_ARGS__)
#include "capture.h"

using namespace ::aidl::android::hardware::audio::effect;
using ::aidl::android::media::audio::common::AudioChannelLayout;
using ::aidl::android::media::audio::common::AudioUuid;
using ::ndk::ScopedAStatus;

namespace {

constexpr uint32_t kNotFull = 0x1, kStatusNotEmpty = 0x2;
constexpr uint32_t kDataMqUpdate = 1u << 10, kDataNotEmpty = 1u << 11;

AudioUuid uuid(int32_t low, uint8_t last) {
    AudioUuid u;
    u.timeLow = low;
    u.timeMid = 0x5b0e;
    u.timeHiAndVersion = 0x4c2a;
    u.clockSeq = 0x9e31;
    u.node = {0x6a, 0x1d, 0x0f, 0x0c, 0x00, last};
    return u;
}
// 7f2a1c10-5b0e-4c2a-9e31-6a1d0f0c0001 (type) and ...0002 (implementation)
const AudioUuid kType = uuid(0x7f2a1c10, 0x01);
const AudioUuid kImpl = uuid(0x7f2a1c10, 0x02);

Descriptor makeDescriptor() {
    Descriptor d;
    d.common.id.type = kType;
    d.common.id.uuid = kImpl;
    d.common.flags.type = Flags::Type::PRE_PROC;
    d.common.flags.insert = Flags::Insert::ANY;
    d.common.flags.volume = Flags::Volume::NONE;
    d.common.name = "VoiceFocus";
    d.common.implementor = "VoiceFocus";
    return d;
}

int channelCount(const AudioChannelLayout& m) {
    int bits = 0;
    switch (m.getTag()) {
        case AudioChannelLayout::layoutMask: bits = m.get<AudioChannelLayout::layoutMask>(); break;
        case AudioChannelLayout::indexMask: bits = m.get<AudioChannelLayout::indexMask>(); break;
        case AudioChannelLayout::voiceMask: bits = m.get<AudioChannelLayout::voiceMask>(); break;
        default: break;
    }
    return __builtin_popcount(unsigned(bits));
}

int currentMode() {
    char v[PROP_VALUE_MAX] = {};
    __system_property_get("persist.vendor.audio.voicefocus", v);
    int m = atoi(v);
    return m < 0 || m > 2 ? 0 : m;
}

int currentEngine() {
    char v[PROP_VALUE_MAX] = {};
    __system_property_get("persist.vendor.audio.voicefocus.nn", v);
    int m = atoi(v);
    return m < 0 || m > 2 ? 0 : m;
}

class VoiceFocus : public BnEffect {
    std::mutex mutex;
    State state = State::INIT;
    Parameter::Common common;
    std::unique_ptr<Queue> statusQ, inQ, outQ;
    std::unique_ptr<Processor> dsp;
    std::vector<float> buf;
    std::vector<int16_t> pcm;
    std::thread worker;
    std::atomic<bool> quit{false};
    int channels = 1, mode = 0, tick = 0;

    static ScopedAStatus fail(binder_exception_t e) { return ScopedAStatus::fromExceptionCode(e); }

    bool configure(const Parameter::Common& c) {  // mutex held
        int ch = channelCount(c.input.base.channelMask);
        int rate = c.input.base.sampleRate;
        size_t frames = size_t(c.input.frameCount);
        if (ch <= 0 || rate < 8000 || frames == 0 || ch != channelCount(c.output.base.channelMask)) return false;
        common = c;
        channels = ch;
        inQ = std::make_unique<Queue>(frames * ch, sizeof(float), false);
        outQ = std::make_unique<Queue>(size_t(c.output.frameCount) * ch, sizeof(float), false);
        dsp = std::make_unique<Processor>(rate, ch);
        buf.resize(frames * ch);
        pcm.resize(frames * ch);
        LOGI("configured rate=%d ch=%d frames=%zu", rate, ch, frames);
        return inQ->valid() && outQ->valid();
    }

    void describe(IEffect::OpenEffectReturn* r) {
        statusQ->describe(&r->statusMQ);
        inQ->describe(&r->inputDataMQ);
        outQ->describe(&r->outputDataMQ);
    }

    void loop() {
        setpriority(PRIO_PROCESS, 0, -19);
        while (!quit) {
            if (!statusQ->wait(kDataNotEmpty, 100) || quit) continue;
            std::lock_guard<std::mutex> lock(mutex);
            if (state != State::PROCESSING) continue;
            size_t n = std::min(inQ->readable(), outQ->writable());
            n = std::min(n - n % channels, buf.size());
            if (!n || !inQ->read(buf.data(), n)) continue;
            if (tick-- <= 0) {
                tick = 20;
                int next = currentMode();
                if (next != mode) LOGI("mode=%d", next);
                mode = next;
            }
            if (mode != 0) {
                for (size_t i = 0; i < n; i++)
                    pcm[i] = int16_t(std::max(-32768.f, std::min(32767.f, buf[i] * 32768.f)));
                dsp->process(pcm.data(), int(n), mode);
                for (size_t i = 0; i < n; i++) buf[i] = pcm[i] / 32768.f;
            } else {
                dsp->process(static_cast<int16_t*>(nullptr), 0, 0);  // reset state on the next enable
            }
            outQ->write(buf.data(), n);
            const int32_t status[3] = {0, int32_t(n), int32_t(n)};
            if (statusQ->writable() == 0) statusQ->wait(kNotFull, 20);
            if (statusQ->write(status, 1)) statusQ->wake(kStatusNotEmpty);
        }
    }

    void shutdown() {
        quit = true;
        if (statusQ) statusQ->wake(kDataNotEmpty);
        if (worker.joinable()) worker.join();
        capture::stop(this);
        std::lock_guard<std::mutex> lock(mutex);
        statusQ.reset();
        inQ.reset();
        outQ.reset();
        dsp.reset();
        state = State::INIT;
    }

public:
    ~VoiceFocus() override { shutdown(); }

    ScopedAStatus open(const Parameter::Common& c, const std::optional<Parameter::Specific>&,
                       IEffect::OpenEffectReturn* r) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (state != State::INIT) return ScopedAStatus::ok();
        statusQ = std::make_unique<Queue>(1, 12, true);
        if (!statusQ->valid() || !configure(c)) return fail(EX_ILLEGAL_ARGUMENT);
        describe(r);
        capture::modeSource = currentMode;
        Processor::engineSource = currentEngine;
        capture::install();
        state = State::IDLE;
        quit = false;
        worker = std::thread(&VoiceFocus::loop, this);
        return ScopedAStatus::ok();
    }
    ScopedAStatus reopen(IEffect::OpenEffectReturn* r) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (state == State::INIT) return fail(EX_ILLEGAL_STATE);
        describe(r);
        return ScopedAStatus::ok();
    }
    ScopedAStatus close() override {
        shutdown();
        return ScopedAStatus::ok();
    }
    ScopedAStatus getDescriptor(Descriptor* d) override {
        *d = makeDescriptor();
        return ScopedAStatus::ok();
    }
    ScopedAStatus command(CommandId id) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (state == State::INIT) return fail(EX_ILLEGAL_STATE);
        if (id == CommandId::START) {
            state = State::PROCESSING;
            capture::start(this, {common.input.base.sampleRate, channels, size_t(common.input.frameCount)});
            LOGI("effect started");
        } else if (id == CommandId::STOP || id == CommandId::RESET) {
            state = State::IDLE;
            capture::stop(this);
        } else {
            return fail(EX_ILLEGAL_ARGUMENT);
        }
        tick = 0;
        return ScopedAStatus::ok();
    }
    ScopedAStatus getState(State* s) override {
        std::lock_guard<std::mutex> lock(mutex);
        *s = state;
        return ScopedAStatus::ok();
    }
    ScopedAStatus setParameter(const Parameter& p) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (p.getTag() == Parameter::common && state != State::INIT) {
            const auto& c = p.get<Parameter::common>();
            bool changed = c.input.frameCount != common.input.frameCount ||
                           c.input.base.sampleRate != common.input.base.sampleRate ||
                           channelCount(c.input.base.channelMask) != channels;
            if (changed) {
                if (!configure(c)) return fail(EX_ILLEGAL_ARGUMENT);
                statusQ->wake(kDataMqUpdate);
            }
        }
        return ScopedAStatus::ok();  // source, device, volume: nothing to do
    }
    ScopedAStatus getParameter(const Parameter::Id& id, Parameter* p) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (id.getTag() != Parameter::Id::commonTag || id.get<Parameter::Id::commonTag>() != Parameter::common)
            return fail(EX_ILLEGAL_ARGUMENT);
        p->set<Parameter::common>(common);
        return ScopedAStatus::ok();
    }
};

}  // namespace

#define EXPORT extern "C" __attribute__((visibility("default")))

EXPORT binder_exception_t createEffect(const AudioUuid* impl, std::shared_ptr<IEffect>* out) {
    if (!impl || *impl != kImpl || !out) return EX_ILLEGAL_ARGUMENT;
    *out = ::ndk::SharedRefBase::make<VoiceFocus>();
    LOGI("effect created");
    return EX_NONE;
}
EXPORT binder_exception_t queryEffect(const AudioUuid* impl, Descriptor* out) {
    vfdf_prewarm();  // the model is ready long before the first recording
    if (!impl || *impl != kImpl || !out) return EX_ILLEGAL_ARGUMENT;
    *out = makeDescriptor();
    return EX_NONE;
}
EXPORT binder_exception_t destroyEffect(const std::shared_ptr<IEffect>& effect) {
    if (!effect) return EX_ILLEGAL_ARGUMENT;
    effect->close();
    return EX_NONE;
}
