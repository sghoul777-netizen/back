package dev.voicefocus;

import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

public class ModeTile extends TileService {
    @Override public void onStartListening() { render(); }

    @Override public void onClick() {
        int next = (Config.prefs(this).getInt(Config.KEY, 0) + 1) % Config.NAMES.length;
        Config.prefs(this).edit().putInt(Config.KEY, next).commit();
        render();
    }

    private void render() {
        Tile t = getQsTile();
        if (t == null) return;
        boolean active = Config.shared(this) != null;
        int mode = Config.prefs(this).getInt(Config.KEY, 0);
        t.setLabel(active ? Config.NAMES[mode] : "Включи в LSPosed");
        t.setSubtitle("Микрофон");
        t.setState(active && mode > 0 ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
        t.updateTile();
    }
}
