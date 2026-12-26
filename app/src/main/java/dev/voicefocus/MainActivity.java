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

    private static final String[] NN_HINTS = {
            "Самое сильное подавление, задержка около 40 мс",
            "Меньше задержка, подавление чуть слабее",
            "Лёгкая и быстрая, заметно слабее"};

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
        for (int i = 0; i < Config.NAMES.length; i++) {
            final int mode = i;
            View v = card(Config.NAMES[i], HINTS[i], i == current);
            v.setOnClickListener(x -> Config.set(this, mode, this::applied));
            box.addView(v);
        }

        TextView nnTitle = text("Нейросеть", 15, MUTED, false);
        nnTitle.setPadding(0, dp(24), 0, 0);
        box.addView(nnTitle);
        int nn = Config.prefs(this).getInt(Config.NN_KEY, 0);
        for (int i = 0; i < Config.NN_NAMES.length; i++) {
            final int model = i;
            View v = card(Config.NN_NAMES[i], NN_HINTS[i], i == nn);
            v.setOnClickListener(x -> Config.setModel(this, model, this::applied));
            box.addView(v);
        }

        TextView note = text("Переключать можно плиткой «Микрофон» в шторке.", 13, MUTED, false);
        note.setPadding(0, dp(20), 0, 0);
        box.addView(note);

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        scroll.setFillViewport(true);
        scroll.addView(box);
        setContentView(scroll);
    }

    private void applied(boolean ok) {
        lastStatus = ok ? "● Применено" : "● Нет рута: выдай его VoiceFocus в KernelSU Next";
        render();
    }

    private View card(String name, String hint, boolean selected) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(20), dp(18), dp(20), dp(18));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(selected ? 0xFF1D2E42 : CARD);
        bg.setCornerRadius(dp(22));
        bg.setStroke(dp(2), selected ? ACCENT : CARD);
        card.setBackground(bg);
        card.addView(text(name, 18, Color.WHITE, true));
        card.addView(text(hint, 14, MUTED, false));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(12);
        card.setLayoutParams(lp);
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
