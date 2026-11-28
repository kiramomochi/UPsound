package io.github.kiramomochi.upsound;

import android.appwidget.AppWidgetManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;
import android.service.quicksettings.TileService;

import java.text.NumberFormat;
import java.util.Locale;

/**
 * Estado do UPsound e o único lugar que o altera. Interface, notificação, bloco das
 * Configurações rápidas, widget, atalhos e botões de volume passam todos por aqui.
 */
public final class Boost {
    public static final int MIN = 100, MAX = 500, STEP = 10;
    public static final int[] PRESETS = {100, 150, 200, 300, 500};

    /** Todo o som do celular (sessão global) ou só os players que se anunciam (por app). */
    public static final int MODE_GLOBAL = 0, MODE_PER_APP = 1;

    static final String FILE = "upsound";
    static final String K_LEVEL = "level", K_ENABLED = "enabled", K_AUTOSTART = "autostart",
            K_MODE = "mode", K_KEYS = "volumeKeys", K_INTRO = "introSeen";

    private Boost() {}

    public static SharedPreferences prefs(Context c) {
        return c.getApplicationContext().getSharedPreferences(FILE, Context.MODE_PRIVATE);
    }

    public static int level(Context c) { return clamp(prefs(c).getInt(K_LEVEL, 150)); }
    public static boolean enabled(Context c) { return prefs(c).getBoolean(K_ENABLED, false); }
    public static boolean autostart(Context c) { return prefs(c).getBoolean(K_AUTOSTART, true); }
    public static int mode(Context c) { return prefs(c).getInt(K_MODE, MODE_GLOBAL); }
    public static boolean volumeKeys(Context c) { return prefs(c).getBoolean(K_KEYS, true); }

    /** Nível que de fato chega ao som: 100% quando desligado. */
    public static int effective(Context c) { return enabled(c) ? level(c) : MIN; }

    public static int clamp(int v) {
        v = Math.round(v / 5f) * 5;
        return Math.max(MIN, Math.min(MAX, v));
    }

    // ---------- Alterações ----------

    public static void setLevel(Context c, int v) {
        v = clamp(v);
        if (v == level(c)) return;
        prefs(c).edit().putInt(K_LEVEL, v).apply();
        changed(c, false);
    }

    public static void nudge(Context c, int delta) {
        setLevel(c, level(c) + delta);
    }

    /** Escolher um nível (predefinição, atalho) também liga o reforço. */
    public static void pick(Context c, int v) {
        boolean wasOn = enabled(c);
        prefs(c).edit().putInt(K_LEVEL, clamp(v)).putBoolean(K_ENABLED, true).apply();
        changed(c, !wasOn);
    }

    public static void setEnabled(Context c, boolean on) {
        if (on == enabled(c)) return;
        prefs(c).edit().putBoolean(K_ENABLED, on).apply();
        changed(c, true);
    }

    public static void toggle(Context c) { setEnabled(c, !enabled(c)); }

    public static void setAutostart(Context c, boolean on) {
        prefs(c).edit().putBoolean(K_AUTOSTART, on).apply();
    }

    public static void setVolumeKeys(Context c, boolean on) {
        prefs(c).edit().putBoolean(K_KEYS, on).apply();
    }

    public static void setMode(Context c, int mode) {
        if (mode == mode(c)) return;
        prefs(c).edit().putInt(K_MODE, mode).apply();
        changed(c, false);
    }

    /**
     * Depois de qualquer mudança: liga ou desliga o serviço e atualiza widget e bloco.
     * O serviço lê as preferências sozinho quando já está rodando.
     */
    static void changed(Context c, boolean serviceStateMayChange) {
        Context app = c.getApplicationContext();
        if (serviceStateMayChange || !BoostService.running) syncService(app);
        refreshSurfaces(app);
    }

    /** Garante o serviço rodando quando ligado e parado quando desligado. */
    public static boolean syncService(Context c) {
        Context app = c.getApplicationContext();
        if (enabled(app)) {
            if (BoostService.running) return true;
            try {
                app.startForegroundService(new Intent(app, BoostService.class));
                return true;
            } catch (RuntimeException e) {
                // Android 12+: sem permissão para abrir serviço a partir do segundo plano.
                return false;
            }
        } else {
            app.stopService(new Intent(app, BoostService.class));
            return true;
        }
    }

    public static void refreshSurfaces(Context c) {
        BoostWidget.updateAll(c);
        try {
            TileService.requestListeningState(c, new ComponentName(c, BoostTile.class));
        } catch (RuntimeException ignored) { }
        BoostService.refreshNotification();
    }

    // ---------- Texto ----------

    static final Locale PT_BR = new Locale("pt", "BR");

    public static double decibels(int percent) {
        return 20 * Math.log10(Math.max(percent, 1) / 100.0);
    }

    /** Ganho do LoudnessEnhancer, em milibéis. */
    public static int millibels(int percent) {
        return (int) Math.round(decibels(percent) * 100);
    }

    public static String percent(int v) { return v + "%"; }

    public static String dbText(int v) {
        NumberFormat f = NumberFormat.getNumberInstance(PT_BR);
        f.setMinimumFractionDigits(1);
        f.setMaximumFractionDigits(1);
        return "+" + f.format(decibels(v)) + " dB";
    }

    static boolean atLeast(int api) { return Build.VERSION.SDK_INT >= api; }

    static int[] widgetIds(Context c) {
        return AppWidgetManager.getInstance(c).getAppWidgetIds(new ComponentName(c, BoostWidget.class));
    }
}
