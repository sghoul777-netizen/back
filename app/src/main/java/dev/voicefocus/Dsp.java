package dev.voicefocus;

final class Dsp {
    static native long create(int sampleRate, int channels);
    static native void process(long handle, short[] pcm, int offset, int samples, int mode);
    static native void destroy(long handle);
}
