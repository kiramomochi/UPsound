package io.github.kiramomochi.upsound;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/** Liga o reforço de novo ao ligar o celular (se "Iniciar com o celular" estiver marcado) e após atualizar o app. */
public final class BootReceiver extends BroadcastReceiver {
    @Override public void onReceive(Context c, Intent i) {
        String a = i.getAction();
        boolean boot = Intent.ACTION_BOOT_COMPLETED.equals(a) || "android.intent.action.QUICKBOOT_POWERON".equals(a);
        boolean updated = Intent.ACTION_MY_PACKAGE_REPLACED.equals(a);
        if (!boot && !updated) return;
        if (Boost.enabled(c) && (updated || Boost.autostart(c))) Boost.syncService(c);
        else if (boot && Boost.enabled(c)) Boost.setEnabled(c, false);
        Boost.refreshSurfaces(c);
    }
}
