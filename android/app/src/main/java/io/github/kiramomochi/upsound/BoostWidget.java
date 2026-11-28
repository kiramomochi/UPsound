package io.github.kiramomochi.upsound;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.Context;
import android.content.Intent;
import android.widget.RemoteViews;

/** Widget da tela inicial: nível, menos, mais e liga/desliga. */
public final class BoostWidget extends AppWidgetProvider {

    @Override public void onUpdate(Context c, AppWidgetManager m, int[] ids) {
        for (int id : ids) m.updateAppWidget(id, views(c));
    }

    static void updateAll(Context c) {
        int[] ids = Boost.widgetIds(c);
        if (ids.length == 0) return;
        RemoteViews v = views(c);
        AppWidgetManager m = AppWidgetManager.getInstance(c);
        for (int id : ids) m.updateAppWidget(id, v);
    }

    static RemoteViews views(Context c) {
        boolean on = Boost.enabled(c);
        int level = Boost.level(c);
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.widget);
        v.setTextViewText(R.id.w_level, Boost.percent(on ? level : Boost.MIN));
        v.setTextViewText(R.id.w_state, on ? Boost.dbText(level) : c.getString(R.string.widget_off));
        v.setImageViewResource(R.id.w_power, on ? R.drawable.w_power_on : R.drawable.w_power_off);
        v.setContentDescription(R.id.w_power, c.getString(on ? R.string.action_off : R.string.action_on));
        v.setImageViewResource(R.id.w_icon, on ? R.drawable.ic_bars_on : R.drawable.ic_bars_off);

        v.setOnClickPendingIntent(R.id.w_down, service(c, BoostService.ACTION_DOWN, 11));
        v.setOnClickPendingIntent(R.id.w_up, service(c, BoostService.ACTION_UP, 12));
        v.setOnClickPendingIntent(R.id.w_power, service(c, BoostService.ACTION_TOGGLE, 13));
        v.setOnClickPendingIntent(R.id.w_open, PendingIntent.getActivity(c, 14,
                new Intent(c, MainActivity.class), PendingIntent.FLAG_IMMUTABLE));
        return v;
    }

    /** Toques no widget podem abrir serviço em primeiro plano: tudo passa pelo BoostService. */
    private static PendingIntent service(Context c, String action, int req) {
        return PendingIntent.getForegroundService(c, req,
                new Intent(c, BoostService.class).setAction(action),
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
    }
}
