package dev.voicefocus;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;

import java.util.function.Consumer;

final class Config {
    static final String KEY = "mode", PROP = "persist.vendor.audio.voicefocus";
    static final String[] NAMES = {"Весь спектр", "Стандарт", "Только голос"};

    static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("cfg", Context.MODE_PRIVATE);
    }

    /** The effect in the audio HAL reads this property; setting it needs root. */
    static void set(Context c, int mode, Consumer<Boolean> done) {
        new Thread(() -> {
            boolean ok = false;
            try {
                ok = new ProcessBuilder("su", "-c", "setprop " + PROP + " " + mode)
                        .start().waitFor() == 0;
            } catch (Exception ignored) {
            }
            final boolean result = ok;
            if (result) prefs(c).edit().putInt(KEY, mode).commit();
            new Handler(Looper.getMainLooper()).post(() -> done.accept(result));
        }).start();
    }
}
