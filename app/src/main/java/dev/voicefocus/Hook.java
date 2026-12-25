package dev.voicefocus;

import android.media.AudioFormat;
import android.media.AudioRecord;
import android.os.Build;
import android.os.Process;
import android.os.SystemClock;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Map;
import java.util.WeakHashMap;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.IXposedHookZygoteInit;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XSharedPreferences;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

public class Hook implements IXposedHookZygoteInit, IXposedHookLoadPackage {
    private static final String SELF = "dev.voicefocus";
    private static String apk;
    private static XSharedPreferences prefs;
    private static volatile int mode;
    private static long checkedAt;
    // read(a,b,c) calls read(a,b,c,mode) internally: process only once, at the outer call
    private static final ThreadLocal<int[]> depth = ThreadLocal.withInitial(() -> new int[1]);
    private static final Map<AudioRecord, Long> handles = new WeakHashMap<>();

    @Override public void initZygote(StartupParam p) { apk = p.modulePath; }

    @Override public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lp) {
        if (SELF.equals(lp.packageName)) return;
        try {
            String abi = Process.is64Bit() ? Build.SUPPORTED_64_BIT_ABIS[0] : Build.SUPPORTED_32_BIT_ABIS[0];
            System.load(apk + "!/lib/" + abi + "/libvoicefocus.so");
        } catch (Throwable t) {
            XposedBridge.log("VoiceFocus: native load failed: " + t);
            return;
        }
        prefs = new XSharedPreferences(SELF, Config.FILE);
        mode = prefs.getInt(Config.KEY, 0);

        XposedBridge.hookAllMethods(AudioRecord.class, "read", new XC_MethodHook() {
            @Override protected void beforeHookedMethod(MethodHookParam m) { depth.get()[0]++; }

            @Override protected void afterHookedMethod(MethodHookParam m) {
                if (--depth.get()[0] != 0) return;
                try {
                    handle(m);
                } catch (Throwable t) {
                    XposedBridge.log("VoiceFocus: " + t);
                }
            }
        });
        XposedBridge.hookAllMethods(AudioRecord.class, "release", new XC_MethodHook() {
            @Override protected void beforeHookedMethod(MethodHookParam m) {
                synchronized (handles) {
                    Long h = handles.remove((AudioRecord) m.thisObject);
                    if (h != null) Dsp.destroy(h);
                }
            }
        });
        XposedBridge.log("VoiceFocus: hooked " + lp.packageName);
    }

    private static int currentMode() {
        long now = SystemClock.elapsedRealtime();
        if (now - checkedAt > 500) {
            checkedAt = now;
            prefs.reload();
            mode = prefs.getInt(Config.KEY, 0);
        }
        return mode;
    }

    private static void handle(XC_MethodHook.MethodHookParam m) {
        if (!(m.getResult() instanceof Integer)) return;
        int n = (Integer) m.getResult();
        if (n <= 0) return;
        AudioRecord rec = (AudioRecord) m.thisObject;
        int mode = currentMode();
        Object buf = m.args[0];
        int enc = rec.getAudioFormat();

        if (buf instanceof short[]) {
            run(rec, (short[]) buf, (Integer) m.args[1], n, mode);
        } else if (buf instanceof float[]) {
            float[] f = (float[]) buf;
            int off = (Integer) m.args[1];
            short[] s = new short[n];
            for (int i = 0; i < n; i++)
                s[i] = (short) Math.max(-32768, Math.min(32767, Math.round(f[off + i] * 32767f)));
            run(rec, s, 0, n, mode);
            if (mode != 0) for (int i = 0; i < n; i++) f[off + i] = s[i] / 32767f;
        } else if (enc == AudioFormat.ENCODING_PCM_16BIT && buf instanceof byte[]) {
            bytes(rec, ByteBuffer.wrap((byte[]) buf, (Integer) m.args[1], n), n, mode);
        } else if (enc == AudioFormat.ENCODING_PCM_16BIT && buf instanceof ByteBuffer) {
            // the framework writes from the start of a direct buffer
            ByteBuffer d = ((ByteBuffer) buf).duplicate();
            d.clear();
            d.limit(n);
            bytes(rec, d, n, mode);
        }
    }

    private static void bytes(AudioRecord rec, ByteBuffer b, int n, int mode) {
        b.order(ByteOrder.nativeOrder());
        int start = b.position();
        short[] s = new short[n / 2];
        b.asShortBuffer().get(s);
        run(rec, s, 0, s.length, mode);
        b.position(start);
        if (mode != 0) b.asShortBuffer().put(s);
    }

    private static void run(AudioRecord rec, short[] pcm, int off, int samples, int mode) {
        synchronized (handles) {
            Long h = handles.get(rec);
            if (h == null) {
                h = Dsp.create(rec.getSampleRate(), rec.getChannelCount());
                handles.put(rec, h);
            }
            Dsp.process(h, pcm, off, samples, mode);
        }
    }
}
