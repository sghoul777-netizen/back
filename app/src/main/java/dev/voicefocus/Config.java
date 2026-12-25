package dev.voicefocus;

import android.content.Context;
import android.content.SharedPreferences;

final class Config {
    static final String FILE = "cfg", KEY = "mode";
    static final String[] NAMES = {"Весь спектр", "Стандарт", "Только голос"};

    /** MODE_WORLD_READABLE works only when LSPosed has the module enabled. */
    @SuppressWarnings("deprecation")
    static SharedPreferences shared(Context c) {
        try {
            return c.getSharedPreferences(FILE, Context.MODE_WORLD_READABLE);
        } catch (SecurityException e) {
            return null;
        }
    }

    static SharedPreferences prefs(Context c) {
        SharedPreferences p = shared(c);
        return p != null ? p : c.getSharedPreferences(FILE, Context.MODE_PRIVATE);
    }
}
