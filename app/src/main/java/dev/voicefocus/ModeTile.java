package dev.voicefocus;

import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

public class ModeTile extends TileService {
    @Override public void onStartListening() { render(null); }

    @Override public void onClick() {
        int next = (Config.prefs(this).getInt(Config.KEY, 0) + 1) % Config.NAMES.length;
        Config.set(this, next, ok -> render(ok ? null : "Нет рута"));
    }

    private void render(String error) {
        Tile t = getQsTile();
        if (t == null) return;
        int mode = Config.prefs(this).getInt(Config.KEY, 0);
        t.setLabel(error != null ? error : Config.NAMES[mode]);
        t.setSubtitle("Микрофон");
        t.setState(mode > 0 ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
        t.updateTile();
    }
}
