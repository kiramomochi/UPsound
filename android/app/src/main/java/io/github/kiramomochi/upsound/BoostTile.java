package io.github.kiramomochi.upsound;

import android.app.PendingIntent;
import android.content.Intent;
import android.graphics.drawable.Icon;
import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

/** Bloco nas Configurações rápidas: toque liga e desliga, toque longo abre o app. */
public final class BoostTile extends TileService implements BoostEngine.Listener {

    @Override public void onStartListening() {
        BoostEngine.addListener(this);
        render();
    }

    @Override public void onStopListening() {
        BoostEngine.removeListener(this);
    }

    @Override public void onEngineChanged() { render(); }

    @Override public void onClick() {
        boolean turnOn = !Boost.enabled(this);
        Boost.setEnabled(this, turnOn);
        if (turnOn && !BoostService.running && !Boost.syncService(this)) {
            // Este Android não deixou abrir o serviço daqui: abre o app, que liga o reforço.
            openApp();
        }
        render();
    }

    private void openApp() {
        Intent i = new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        if (Boost.atLeast(34)) {
            startActivityAndCollapse(PendingIntent.getActivity(this, 0, i, PendingIntent.FLAG_IMMUTABLE));
        } else {
            startActivityAndCollapseCompat(i);
        }
    }

    @SuppressWarnings("deprecation")
    private void startActivityAndCollapseCompat(Intent i) {
        startActivityAndCollapse(i);
    }

    private void render() {
        Tile t = getQsTile();
        if (t == null) return;
        boolean on = Boost.enabled(this);
        t.setState(on ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
        t.setIcon(Icon.createWithResource(this, R.drawable.ic_stat_bars));
        t.setLabel(getString(R.string.app_name));
        String sub = on ? Boost.percent(Boost.level(this)) : getString(R.string.tile_off);
        if (Boost.atLeast(29)) t.setSubtitle(sub);
        t.setContentDescription(getString(R.string.app_name) + ", " + sub);
        t.updateTile();
    }
}
