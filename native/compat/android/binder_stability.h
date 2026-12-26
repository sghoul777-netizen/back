// Vendor-side subset of the platform header (not shipped in the public NDK).
// The stability function is LL-NDK: exported by the device's libbinder_ndk, so look it up at run time.
#pragma once
#include <android/binder_ibinder.h>
#include <android/log.h>
#include <dlfcn.h>
enum { FLAG_PRIVATE_LOCAL = 0x10000000 };  // FLAG_PRIVATE_VENDOR
static inline void AIBinder_markVintfStability(AIBinder* binder) {
    void* lib = dlopen("libbinder_ndk.so", RTLD_NOW);
    auto mark = lib ? reinterpret_cast<void (*)(AIBinder*)>(dlsym(lib, "AIBinder_markVintfStability")) : nullptr;
    if (mark) mark(binder);
    else __android_log_print(ANDROID_LOG_ERROR, "VoiceFocus", "no AIBinder_markVintfStability");
}
