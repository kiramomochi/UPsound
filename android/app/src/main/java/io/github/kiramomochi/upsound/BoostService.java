package io.github.kiramomochi.upsound;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.ServiceInfo;
import android.graphics.drawable.Icon;
import android.media.audiofx.AudioEffect;
import android.os.IBinder;

/**
 * Segundo plano do UPsound: mantém os efeitos de áudio vivos enquanto o reforço está ligado.
 * A notificação fixa faz o papel do ícone perto do relógio no Windows. Desligar o reforço
 * encerra o serviço, solta os efeitos e o som volta a 100% na hora.
 */
public final class BoostService extends Service
        implements SharedPreferences.OnSharedPreferenceChangeListener, BoostEngine.Listener {

    public static final String ACTION_UP = "io.github.kiramomochi.upsound.UP";
    public static final String ACTION_DOWN = "io.github.kiramomochi.upsound.DOWN";
    public static final String ACTION_TOGGLE = "io.github.kiramomochi.upsound.TOGGLE";
    public static final String ACTION_OFF = "io.github.kiramomochi.upsound.OFF";

    static final String CHANNEL = "boost";
    static final int NOTIFICATION_ID = 1;

    static volatile boolean running;
    private static BoostService instance;

    private final BoostEngine engine = new BoostEngine();
    private SharedPreferences prefs;

    private final BroadcastReceiver sessions = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) {
            int id = i.getIntExtra(AudioEffect.EXTRA_AUDIO_SESSION, AudioEffect.ERROR_BAD_VALUE);
            if (AudioEffect.ACTION_OPEN_AUDIO_EFFECT_CONTROL_SESSION.equals(i.getAction())) engine.openSession(id);
            else engine.closeSession(id);
        }
    };

    @Override public void onCreate() {
        super.onCreate();
        running = true;
        instance = this;
        createChannel(this);
        prefs = Boost.prefs(this);
        prefs.registerOnSharedPreferenceChangeListener(this);
        BoostEngine.addListener(this);

        IntentFilter f = new IntentFilter();
        f.addAction(AudioEffect.ACTION_OPEN_AUDIO_EFFECT_CONTROL_SESSION);
        f.addAction(AudioEffect.ACTION_CLOSE_AUDIO_EFFECT_CONTROL_SESSION);
        // Os players mandam esse aviso para qualquer app: o receptor precisa ser exportado.
        if (Boost.atLeast(33)) registerReceiver(sessions, f, Context.RECEIVER_EXPORTED);
        else registerReceiver(sessions, f);
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        // Precisa virar serviço em primeiro plano logo no início, mesmo que vá se encerrar em seguida.
        try {
            if (Boost.atLeast(34)) {
                startForeground(NOTIFICATION_ID, buildNotification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            } else {
                startForeground(NOTIFICATION_ID, buildNotification());
            }
        } catch (RuntimeException e) {
            stopSelf();
            return START_NOT_STICKY;
        }

        String action = intent == null ? null : intent.getAction();
        if (ACTION_UP.equals(action)) {
            if (!Boost.enabled(this)) Boost.setEnabled(this, true);
            else Boost.nudge(this, Boost.STEP);
        } else if (ACTION_DOWN.equals(action)) {
            if (Boost.enabled(this)) Boost.nudge(this, -Boost.STEP);
        } else if (ACTION_TOGGLE.equals(action)) {
            Boost.toggle(this);
        } else if (ACTION_OFF.equals(action)) {
            Boost.setEnabled(this, false);
        }

        if (!Boost.enabled(this)) {
            stopSelf();
            return START_NOT_STICKY;
        }
        applyNow();
        return START_STICKY;
    }

    private void applyNow() {
        engine.apply(Boost.mode(this), Boost.level(this));
        updateNotification();
    }

    @Override public void onSharedPreferenceChanged(SharedPreferences p, String key) {
        if (!Boost.enabled(this)) { stopSelf(); return; }
        if (Boost.K_LEVEL.equals(key) || Boost.K_MODE.equals(key) || Boost.K_ENABLED.equals(key)) applyNow();
    }

    @Override public void onEngineChanged() { updateNotification(); }

    @Override public void onDestroy() {
        running = false;
        instance = null;
        prefs.unregisterOnSharedPreferenceChangeListener(this);
        BoostEngine.removeListener(this);
        try { unregisterReceiver(sessions); } catch (RuntimeException ignored) { }
        engine.release();
        Boost.refreshSurfaces(this);
        super.onDestroy();
    }

    @Override public IBinder onBind(Intent intent) { return null; }

    // ---------- Notificação ----------

    static void refreshNotification() {
        BoostService s = instance;
        if (s != null) s.updateNotification();
    }

    private void updateNotification() {
        if (!running) return;
        NotificationManager nm = getSystemService(NotificationManager.class);
        if (nm != null) nm.notify(NOTIFICATION_ID, buildNotification());
    }

    static void createChannel(Context c) {
        NotificationManager nm = c.getSystemService(NotificationManager.class);
        if (nm == null || nm.getNotificationChannel(CHANNEL) != null) return;
        NotificationChannel ch = new NotificationChannel(CHANNEL,
                c.getString(R.string.channel_name), NotificationManager.IMPORTANCE_LOW);
        ch.setDescription(c.getString(R.string.channel_desc));
        ch.setShowBadge(false);
        ch.setSound(null, null);
        ch.enableVibration(false);
        nm.createNotificationChannel(ch);
    }

    private Notification buildNotification() {
        int level = Boost.level(this);
        Notification.Builder b = new Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_stat_bars)
                .setColor(getColor(R.color.boost_low))
                .setContentTitle(getString(R.string.notif_title, Boost.percent(level)))
                .setContentText(statusLine(this))
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setShowWhen(false)
                .setCategory(Notification.CATEGORY_SERVICE)
                .setVisibility(Notification.VISIBILITY_PUBLIC)
                .setContentIntent(PendingIntent.getActivity(this, 0,
                        new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
                        PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
        if (Boost.atLeast(31)) b.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE);

        b.addAction(action(ACTION_DOWN, R.drawable.ic_minus, getString(R.string.action_down), 1));
        b.addAction(action(ACTION_UP, R.drawable.ic_plus, getString(R.string.action_up), 2));
        b.addAction(action(ACTION_OFF, R.drawable.ic_power, getString(R.string.action_off), 3));
        return b.build();
    }

    private Notification.Action action(String what, int icon, String label, int req) {
        PendingIntent pi = PendingIntent.getForegroundService(this, req,
                new Intent(this, BoostService.class).setAction(what),
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        return new Notification.Action.Builder(Icon.createWithResource(this, icon), label, pi).build();
    }

    /** Frase curta sobre o que o motor está fazendo. Usada na notificação, no app e no widget. */
    static String statusLine(Context c) {
        int level = Boost.level(c);
        switch (BoostEngine.state()) {
            case FAILED:
                return c.getString(R.string.status_failed);
            case NO_CONTROL:
                return c.getString(R.string.status_no_control);
            case WAITING:
                return c.getString(R.string.status_waiting);
            case ACTIVE:
                if (level <= Boost.MIN) return c.getString(R.string.status_original);
                if (Boost.mode(c) == Boost.MODE_PER_APP) {
                    int n = BoostEngine.sessions();
                    return Boost.dbText(level) + " · " + c.getResources().getQuantityString(R.plurals.status_apps, n, n);
                }
                return Boost.dbText(level) + " · " + c.getString(R.string.status_global);
            default:
                return c.getString(R.string.status_starting);
        }
    }
}
