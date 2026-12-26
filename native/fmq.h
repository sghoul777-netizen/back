// Minimal server side of libfmq (synchronized read/write), same memory layout.
#pragma once
#include <aidl/android/hardware/common/fmq/MQDescriptor.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <climits>
#include <cstring>

inline int shmCreate(size_t size) {
    static void* lib = dlopen("libcutils.so", RTLD_NOW);
    auto create = lib ? reinterpret_cast<int (*)(const char*, size_t)>(dlsym(lib, "ashmem_create_region")) : nullptr;
    if (create) return create("VoiceFocusMQ", size);
    int fd = int(syscall(__NR_memfd_create, "VoiceFocusMQ", 0));
    if (fd >= 0 && ftruncate(fd, off_t(size)) != 0) { close(fd); return -1; }
    return fd;
}

class Queue {
    static size_t align8(size_t v) { return (v + 7) & ~size_t(7); }
    int fd = -1;
    uint8_t* mem = nullptr;
    size_t mapped = 0, bytes, quantum, evOffset = 0;
    bool hasFlag;

    std::atomic<uint64_t>* readPos() const { return reinterpret_cast<std::atomic<uint64_t>*>(mem); }
    std::atomic<uint64_t>* writePos() const { return reinterpret_cast<std::atomic<uint64_t>*>(mem + 8); }
    uint8_t* data() const { return mem + 16; }

public:
    Queue(size_t count, size_t quantumSize, bool flag) : bytes(count * quantumSize), quantum(quantumSize), hasFlag(flag) {
        evOffset = align8(16 + bytes);
        size_t page = size_t(getpagesize());
        mapped = (evOffset + 4 + page - 1) / page * page;
        fd = shmCreate(mapped);
        if (fd < 0) return;
        void* p = mmap(nullptr, mapped, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) return;
        mem = static_cast<uint8_t*>(p);
        memset(mem, 0, mapped);
    }
    ~Queue() {
        if (mem) munmap(mem, mapped);
        if (fd >= 0) close(fd);
    }
    Queue(const Queue&) = delete;
    bool valid() const { return mem != nullptr; }

    size_t readable() const { return size_t(writePos()->load() - readPos()->load()) / quantum; }
    size_t writable() const { return bytes / quantum - readable(); }

    bool read(void* dst, size_t count) {
        if (count > readable()) return false;
        uint64_t pos = readPos()->load();
        size_t n = count * quantum, off = size_t(pos % bytes), first = std::min(n, bytes - off);
        memcpy(dst, data() + off, first);
        memcpy(static_cast<uint8_t*>(dst) + first, data(), n - first);
        readPos()->store(pos + n);
        return true;
    }
    bool write(const void* src, size_t count) {
        if (count > writable()) return false;
        uint64_t pos = writePos()->load();
        size_t n = count * quantum, off = size_t(pos % bytes), first = std::min(n, bytes - off);
        memcpy(data() + off, src, first);
        memcpy(data(), static_cast<const uint8_t*>(src) + first, n - first);
        writePos()->store(pos + n);
        return true;
    }

    // event flag word (only the status queue has one)
    uint32_t* word() const { return reinterpret_cast<uint32_t*>(mem + evOffset); }
    void wake(uint32_t mask) {
        __atomic_fetch_or(word(), mask, __ATOMIC_SEQ_CST);
        syscall(__NR_futex, word(), FUTEX_WAKE_BITSET, INT_MAX, nullptr, nullptr, mask);
    }
    bool wait(uint32_t mask, int timeoutMs) {
        uint32_t old = __atomic_fetch_and(word(), ~mask, __ATOMIC_SEQ_CST);
        if (old & mask) return true;
        timespec t{};
        clock_gettime(CLOCK_MONOTONIC, &t);
        t.tv_nsec += long(timeoutMs) * 1000000L;
        t.tv_sec += t.tv_nsec / 1000000000L;
        t.tv_nsec %= 1000000000L;
        syscall(__NR_futex, word(), FUTEX_WAIT_BITSET, old & ~mask, &t, nullptr, mask);
        return (__atomic_fetch_and(word(), ~mask, __ATOMIC_SEQ_CST) & mask) != 0;
    }

    template <typename Desc>
    void describe(Desc* d) const {
        d->grantors.clear();
        auto add = [&](size_t offset, size_t extent) {
            ::aidl::android::hardware::common::fmq::GrantorDescriptor g;
            g.fdIndex = 0;
            g.offset = int32_t(offset);
            g.extent = int64_t(extent);
            d->grantors.push_back(g);
        };
        add(0, 8);
        add(8, 8);
        add(16, bytes);
        if (hasFlag) add(evOffset, 4);
        d->handle.fds.clear();
        d->handle.ints.clear();
        d->handle.fds.emplace_back(fcntl(fd, F_DUPFD_CLOEXEC, 0));
        d->quantum = int32_t(quantum);
        d->flags = 1;  // synchronized read/write
    }
};
