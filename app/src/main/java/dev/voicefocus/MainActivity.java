package dev.voicefocus;

import android.app.Activity;
import android.os.Bundle;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.TextView;

public class MainActivity extends Activity {
    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(48, 160, 48, 48);
        TextView status = new TextView(this);
        status.setText(Config.shared(this) != null
                ? "Модуль активен. Выбери приложения в LSPosed и перезапусти их."
                : "Модуль НЕ включён в LSPosed.");
        box.addView(status);
        RadioGroup group = new RadioGroup(this);
        for (int i = 0; i < Config.NAMES.length; i++) {
            RadioButton r = new RadioButton(this);
            r.setId(i + 1);
            r.setText(Config.NAMES[i]);
            group.addView(r);
        }
        group.check(Config.prefs(this).getInt(Config.KEY, 0) + 1);
        group.setOnCheckedChangeListener((g, id) ->
                Config.prefs(this).edit().putInt(Config.KEY, id - 1).commit());
        box.addView(group);
        setContentView(box);
    }
}
