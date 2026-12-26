package dev.voicefocus;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

public class MainActivity extends Activity {
    private TextView status;
    private String lastStatus = "";
    private static final int BG = 0xFF0F1115, CARD = 0xFF1A1D24, ACCENT = 0xFF4A90D9,
            MUTED = 0xFF9AA0AA, WARN = 0xFFE0A84A;
    private static final String[] HINTS = {
            "Звук как есть, без обработки",
            "Убирает шум, оставляя немного фона для естественности",
            "Только голос: убирает шум, пока вы говорите и в паузах"};

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().setStatusBarColor(BG);
        getWindow().setNavigationBarColor(BG);
        render();
    }

    // the tile may have changed the mode while we were in the background
    @Override protected void onResume() {
        super.onResume();
        render();
    }

    private void render() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(20), dp(48), dp(20), dp(24));

        box.addView(text("VoiceFocus", 32, Color.WHITE, true));
        box.addView(text("Режим микрофона", 15, MUTED, false));

        status = text("", 14, MUTED, false);
        status.setPadding(0, dp(20), 0, dp(8));
        status.setText(lastStatus);
        box.addView(status);

        int current = Config.prefs(this).getInt(Config.KEY, 0);
        for (int i = 0; i < Config.NAMES.length; i++) box.addView(card(i, i == current));

        TextView note = text("Переключать можно плиткой «Микрофон» в шторке.", 13, MUTED, false);
        note.setPadding(0, dp(20), 0, 0);
        box.addView(note);

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        scroll.setFillViewport(true);
        scroll.addView(box);
        setContentView(scroll);
    }

    private View card(int mode, boolean selected) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(20), dp(18), dp(20), dp(18));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(selected ? 0xFF1D2E42 : CARD);
        bg.setCornerRadius(dp(22));
        bg.setStroke(dp(2), selected ? ACCENT : CARD);
        card.setBackground(bg);
        card.addView(text(Config.NAMES[mode], 18, Color.WHITE, true));
        card.addView(text(HINTS[mode], 14, MUTED, false));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(12);
        card.setLayoutParams(lp);
        card.setOnClickListener(v -> {
            Config.set(this, mode, ok -> {
                lastStatus = ok ? "● Режим применён"
                        : "● Нет рута: выдай его VoiceFocus в KernelSU Next";
                render();
            });
        });
        return card;
    }

    private TextView text(String s, int sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
