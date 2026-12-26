// Vendor-side subset of the platform header (not shipped in the public NDK).
#pragma once
#include <android/binder_ibinder.h>
enum { FLAG_PRIVATE_LOCAL = 0x10000000 };  // FLAG_PRIVATE_VENDOR
extern "C" void AIBinder_markVintfStability(AIBinder* binder);
