#include <jni.h>
#include "processor.h"

extern "C" JNIEXPORT jlong JNICALL
Java_dev_voicefocus_Dsp_create(JNIEnv*, jclass, jint rate, jint channels) {
    return reinterpret_cast<jlong>(new Processor(rate, channels));
}
extern "C" JNIEXPORT void JNICALL
Java_dev_voicefocus_Dsp_process(JNIEnv* env, jclass, jlong h, jshortArray pcm, jint off, jint n, jint mode) {
    if (off < 0 || n <= 0 || off + n > env->GetArrayLength(pcm)) return;
    std::vector<int16_t> tmp(n);
    env->GetShortArrayRegion(pcm, off, n, tmp.data());
    reinterpret_cast<Processor*>(h)->process(tmp.data(), n, mode);
    env->SetShortArrayRegion(pcm, off, n, tmp.data());
}
extern "C" JNIEXPORT void JNICALL
Java_dev_voicefocus_Dsp_destroy(JNIEnv*, jclass, jlong h) {
    delete reinterpret_cast<Processor*>(h);
}
