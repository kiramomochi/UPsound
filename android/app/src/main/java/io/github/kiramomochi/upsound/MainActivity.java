package io.github.kiramomochi.upsound;

import android.Manifest;
import android.app.Activity;
import android.app.StatusBarManager;
import android.appwidget.AppWidgetManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.database.ContentObserver;
import android.graphics.drawable.Icon;
import android.media.AudioDeviceCallback;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;
import android.text.style.RelativeSizeSpan;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.widget.ImageView;
import android.widget.ProgressBar;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.util.concurrent.Executor;

import io.github.kiramomochi.upsound.ui.CapsuleView;
import io.github.kiramomochi.upsound.ui.SegmentedView;

/** A janela do UPsound: cápsula, predefinições, alcance e integração com o celular. */
public final class MainActivity extends Activity
        implements SharedPreferences.OnSharedPreferenceChangeListener, BoostEngine.Listener {

    private static final int REQ_NOTIF = 1;
    static final String ACTION_SET = "io.github.kiramomochi.upsound.SET";

    private final Handler main = new Handler(Looper.getMainLooper());
    private AudioManager audio;

    private CapsuleView capsule;
    private SegmentedView presets, mode;
    private TextView number, db, warnText, status, sysvolValue, sysvolHint, enabledSub, modeHelp, keysSub, tileSub;
    private View warn, statusDot, intro, rowNotif, sepNotif, rowWidget, sepWidget;
    private ImageView warnIcon;
    private ProgressBar sysvolBar;
    private Switch swEnabled, swKeys, swAutostart;
    private boolean headphones;
    private boolean askedNotif;

    private final ContentObserver volumeObserver = new ContentObserver(main) {
        @Override public void onChange(boolean selfChange) { syncSystemVolume(); }
    };

    private final AudioDeviceCallback devices = new AudioDeviceCallback() {
        @Override public void onAudioDevicesAdded(AudioDeviceInfo[] added) { syncHeadphones(); }
        @Override public void onAudioDevicesRemoved(AudioDeviceInfo[] removed) { syncHeadphones(); }
    };

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        setContentView(R.layout.activity_main);
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        audio = (AudioManager) getSystemService(Context.AUDIO_SERVICE);
        BoostService.createChannel(this);
        bind();
        edgeToEdge();
        wire();
        handleIntent(getIntent());
        sync();
        capsule.snap();
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        handleIntent(intent);
    }

    @Override protected void onStart() {
        super.onStart();
        Boost.prefs(this).registerOnSharedPreferenceChangeListener(this);
        BoostEngine.addListener(this);
        getContentResolver().registerContentObserver(Settings.System.CONTENT_URI, true, volumeObserver);
        audio.registerAudioDeviceCallback(devices, main);
        // O reforço estava ligado mas o serviço não subiu (por exemplo, após o celular encerrar o app).
        if (Boost.enabled(this) && !BoostService.running) Boost.syncService(this);
        syncHeadphones();
        sync();
    }

    @Override protected void onStop() {
        Boost.prefs(this).unregisterOnSharedPreferenceChangeListener(this);
        BoostEngine.removeListener(this);
        getContentResolver().unregisterContentObserver(volumeObserver);
        audio.unregisterAudioDeviceCallback(devices);
        super.onStop();
    }

    @Override protected void onResume() {
        super.onResume();
        // Volta das configurações de acessibilidade ou de notificação.
        sync();
    }

    @Override public void onSharedPreferenceChanged(SharedPreferences p, String key) { sync(); }

    @Override public void onEngineChanged() { syncStatus(); }

    // ---------- Montagem ----------

    private void bind() {
        capsule = findViewById(R.id.capsule);
        presets = findViewById(R.id.presets);
        mode = findViewById(R.id.mode);
        number = findViewById(R.id.number);
        db = findViewById(R.id.db);
        warn = findViewById(R.id.warn);
        warnText = findViewById(R.id.warn_text);
        warnIcon = findViewById(R.id.warn_icon);
        status = findViewById(R.id.status);
        statusDot = findViewById(R.id.status_dot);
        sysvolValue = findViewById(R.id.sysvol_value);
        sysvolHint = findViewById(R.id.sysvol_hint);
        sysvolBar = findViewById(R.id.sysvol_bar);
        enabledSub = findViewById(R.id.row_enabled_sub);
        modeHelp = findViewById(R.id.mode_help);
        keysSub = findViewById(R.id.row_keys_sub);
        tileSub = findViewById(R.id.row_tile_sub);
        swEnabled = findViewById(R.id.sw_enabled);
        swKeys = findViewById(R.id.sw_keys);
        swAutostart = findViewById(R.id.sw_autostart);
        intro = findViewById(R.id.intro);
        rowNotif = findViewById(R.id.row_notif);
        sepNotif = findViewById(R.id.sep_notif);
        rowWidget = findViewById(R.id.row_widget);
        sepWidget = findViewById(R.id.sep_widget);

        CharSequence[] labels = new CharSequence[Boost.PRESETS.length];
        CharSequence[] descs = new CharSequence[Boost.PRESETS.length];
        for (int i = 0; i < labels.length; i++) {
            labels[i] = String.valueOf(Boost.PRESETS[i]);
            descs[i] = getString(R.string.preset_desc, Boost.PRESETS[i]);
        }
        presets.setItems(labels, descs);
        mode.setItems(new CharSequence[]{getString(R.string.mode_global), getString(R.string.mode_per_app)}, null);
    }

    private void edgeToEdge() {
        final View content = findViewById(R.id.content);
        final int l = content.getPaddingLeft(), t = content.getPaddingTop(),
                r = content.getPaddingRight(), b = content.getPaddingBottom();
        findViewById(R.id.scroll).setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override public WindowInsets onApplyWindowInsets(View v, WindowInsets in) {
                int top, bottom, left, right;
                if (Boost.atLeast(30)) {
                    android.graphics.Insets s = in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                    top = s.top; bottom = s.bottom; left = s.left; right = s.right;
                } else {
                    top = in.getSystemWindowInsetTop(); bottom = in.getSystemWindowInsetBottom();
                    left = in.getSystemWindowInsetLeft(); right = in.getSystemWindowInsetRight();
                }
                content.setPadding(l + left, t + top, r + right, b + bottom);
                return in;
            }
        });
        if (!Boost.atLeast(30)) {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | (getResources().getBoolean(R.bool.light_bars)
                    ? View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR : 0));
        } else {
            getWindow().setDecorFitsSystemWindows(false);
        }
    }

    private void wire() {
        capsule.setOnLevelChange(new CapsuleView.OnLevelChange() {
            @Override public void onLevelChange(int level, boolean fromUser) {
                if (Boost.enabled(MainActivity.this)) Boost.setLevel(MainActivity.this, level);
                else turnOn(level);
            }
        });
        presets.setOnPick(new SegmentedView.OnPick() {
            @Override public void onPick(int index) { turnOn(Boost.PRESETS[index]); }
        });
        mode.setOnPick(new SegmentedView.OnPick() {
            @Override public void onPick(int index) {
                Boost.setMode(MainActivity.this, index == 0 ? Boost.MODE_GLOBAL : Boost.MODE_PER_APP);
            }
        });
        click(R.id.row_enabled, new Runnable() {
            @Override public void run() {
                if (Boost.enabled(MainActivity.this)) Boost.setEnabled(MainActivity.this, false);
                else turnOn(Boost.level(MainActivity.this));
            }
        });
        click(R.id.row_keys, new Runnable() { @Override public void run() { toggleKeys(); } });
        click(R.id.row_autostart, new Runnable() {
            @Override public void run() {
                Boost.setAutostart(MainActivity.this, !Boost.autostart(MainActivity.this));
                sync();
            }
        });
        click(R.id.row_notif, new Runnable() { @Override public void run() { askNotifications(true); } });
        click(R.id.row_tile, new Runnable() { @Override public void run() { addTile(); } });
        click(R.id.row_widget, new Runnable() { @Override public void run() { addWidget(); } });
        click(R.id.sysvol, new Runnable() {
            @Override public void run() {
                audio.adjustStreamVolume(AudioManager.STREAM_MUSIC, AudioManager.ADJUST_SAME, AudioManager.FLAG_SHOW_UI);
            }
        });
        click(R.id.intro_ok, new Runnable() {
            @Override public void run() {
                Boost.prefs(MainActivity.this).edit().putBoolean(Boost.K_INTRO, true).apply();
                intro.setVisibility(View.GONE);
            }
        });
    }

    private void click(int id, final Runnable r) {
        findViewById(id).setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { r.run(); }
        });
    }

    // ---------- Ações ----------

    private void turnOn(int level) {
        Boost.pick(this, level);
        askNotifications(false);
    }

    private void askNotifications(boolean fromRow) {
        if (!Boost.atLeast(33) || notificationsAllowed()) return;
        if (!fromRow && askedNotif) return;
        askedNotif = true;
        if (fromRow && !shouldShowRequestPermissionRationale(Manifest.permission.POST_NOTIFICATIONS)
                && Boost.prefs(this).getBoolean("notifAsked", false)) {
            // Já recusado de vez: só pelas configurações do app.
            startActivity(new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS)
                    .putExtra(Settings.EXTRA_APP_PACKAGE, getPackageName()));
            return;
        }
        Boost.prefs(this).edit().putBoolean("notifAsked", true).apply();
        requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, REQ_NOTIF);
    }

    private boolean notificationsAllowed() {
        return !Boost.atLeast(33) || checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED;
    }

    @Override public void onRequestPermissionsResult(int code, String[] perms, int[] results) {
        super.onRequestPermissionsResult(code, perms, results);
        if (code == REQ_NOTIF) {
            BoostService.refreshNotification();
            sync();
        }
    }

    private void toggleKeys() {
        boolean pref = Boost.volumeKeys(this), on = VolumeKeyService.isOn(this);
        if (pref && on) {
            Boost.setVolumeKeys(this, false);
        } else {
            Boost.setVolumeKeys(this, true);
            if (!on) openAccessibility();
        }
        sync();
    }

    private void openAccessibility() {
        Intent i = new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS);
        // Muitos Androids destacam o item do app com este extra.
        String comp = new ComponentName(this, VolumeKeyService.class).flattenToString();
        Bundle args = new Bundle();
        args.putString(":settings:fragment_args_key", comp);
        i.putExtra(":settings:fragment_args_key", comp);
        i.putExtra(":settings:show_fragment_args", args);
        try {
            startActivity(i);
        } catch (RuntimeException e) {
            startActivity(new Intent(Settings.ACTION_SETTINGS));
        }
    }

    private void addTile() {
        if (!Boost.atLeast(33)) {
            toast(getString(R.string.row_tile_manual));
            return;
        }
        StatusBarManager sbm = getSystemService(StatusBarManager.class);
        if (sbm == null) { toast(getString(R.string.row_tile_manual)); return; }
        Executor ui = getMainExecutor();
        sbm.requestAddTileService(new ComponentName(this, BoostTile.class), getString(R.string.app_name),
                Icon.createWithResource(this, R.drawable.ic_stat_bars), ui,
                new java.util.function.Consumer<Integer>() {
                    @Override public void accept(Integer result) {
                        if (result == StatusBarManager.TILE_ADD_REQUEST_RESULT_TILE_ALREADY_ADDED
                                || result == StatusBarManager.TILE_ADD_REQUEST_RESULT_TILE_ADDED) {
                            tileSub.setText(R.string.row_tile_sub);
                        } else if (result >= StatusBarManager.TILE_ADD_REQUEST_ERROR_APP_NOT_IN_FOREGROUND) {
                            toast(getString(R.string.row_tile_manual));
                        }
                    }
                });
    }

    private void addWidget() {
        AppWidgetManager m = AppWidgetManager.getInstance(this);
        if (m.isRequestPinAppWidgetSupported()) {
            m.requestPinAppWidget(new ComponentName(this, BoostWidget.class), null, null);
        } else {
            toast(getString(R.string.widget_unsupported));
        }
    }

    private void handleIntent(Intent i) {
        if (i == null || !ACTION_SET.equals(i.getAction()) || i.getData() == null) return;
        Uri u = i.getData();
        if ("off".equals(u.getHost())) {
            Boost.setEnabled(this, false);
        } else if ("level".equals(u.getHost()) && u.getLastPathSegment() != null) {
            try { turnOn(Integer.parseInt(u.getLastPathSegment())); } catch (NumberFormatException ignored) { }
        }
        i.setAction(Intent.ACTION_MAIN);
    }

    /** Com o app aberto, os botões de volume continuam além do máximo. */
    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        if ((keyCode == KeyEvent.KEYCODE_VOLUME_UP || keyCode == KeyEvent.KEYCODE_VOLUME_DOWN)
                && audio.getMode() == AudioManager.MODE_NORMAL) {
            boolean on = Boost.enabled(this);
            int level = Boost.level(this);
            if (keyCode == KeyEvent.KEYCODE_VOLUME_UP
                    && audio.getStreamVolume(AudioManager.STREAM_MUSIC) >= audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC)) {
                if (!on) turnOn(Boost.MIN + Boost.STEP);
                else Boost.nudge(this, Boost.STEP);
                return true;
            }
            if (keyCode == KeyEvent.KEYCODE_VOLUME_DOWN && on && level > Boost.MIN) {
                Boost.nudge(this, -Boost.STEP);
                return true;
            }
        }
        return super.onKeyDown(keyCode, event);
    }

    // ---------- Estado na tela ----------

    private void sync() {
        boolean on = Boost.enabled(this);
        int level = Boost.level(this);
        int eff = on ? level : Boost.MIN;

        capsule.setLevel(level);
        capsule.setActive(on);
        int presetIndex = -1;
        for (int i = 0; i < Boost.PRESETS.length; i++) if (Boost.PRESETS[i] == level) presetIndex = i;
        presets.setSelected(on ? presetIndex : -1, true);
        mode.setSelected(Boost.mode(this) == Boost.MODE_GLOBAL ? 0 : 1, true);
        modeHelp.setText(Boost.mode(this) == Boost.MODE_GLOBAL ? R.string.mode_global_help : R.string.mode_per_app_help);

        SpannableStringBuilder n = new SpannableStringBuilder(String.valueOf(eff));
        int start = n.length();
        n.append("%");
        n.setSpan(new RelativeSizeSpan(0.45f), start, n.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        n.setSpan(new ForegroundColorSpan(getColor(R.color.secondary)), start, n.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        number.setText(n);
        if (!on) db.setText(R.string.boost_off);
        else if (eff <= Boost.MIN) db.setText(R.string.original);
        else db.setText(getString(R.string.db_above, Boost.dbText(eff)));

        swEnabled.setChecked(on);
        enabledSub.setText(on ? R.string.row_enabled_on : R.string.row_enabled_off);

        boolean keysAvailable = VolumeKeyService.isAvailable(this);
        findViewById(R.id.row_keys).setVisibility(keysAvailable ? View.VISIBLE : View.GONE);
        findViewById(R.id.sep_keys).setVisibility(keysAvailable ? View.VISIBLE : View.GONE);
        boolean keysPref = Boost.volumeKeys(this), keysOn = VolumeKeyService.isOn(this);
        swKeys.setChecked(keysPref && keysOn);
        if (keysPref && !keysOn) {
            keysSub.setText(R.string.row_keys_needs);
            keysSub.setTextColor(getColor(R.color.warn));
        } else {
            keysSub.setText(keysPref ? R.string.row_keys_on : R.string.row_keys_off);
            keysSub.setTextColor(getColor(R.color.secondary));
        }
        swAutostart.setChecked(Boost.autostart(this));

        boolean showNotif = !notificationsAllowed();
        rowNotif.setVisibility(showNotif ? View.VISIBLE : View.GONE);
        sepNotif.setVisibility(showNotif ? View.VISIBLE : View.GONE);
        boolean pinWidget = AppWidgetManager.getInstance(this).isRequestPinAppWidgetSupported();
        rowWidget.setVisibility(pinWidget ? View.VISIBLE : View.GONE);
        sepWidget.setVisibility(pinWidget ? View.VISIBLE : View.GONE);
        if (!Boost.atLeast(33)) tileSub.setText(R.string.row_tile_manual);

        intro.setVisibility(Boost.prefs(this).getBoolean(Boost.K_INTRO, false) ? View.GONE : View.VISIBLE);

        syncWarning();
        syncSystemVolume();
        syncStatus();
    }

    private void syncStatus() {
        boolean on = Boost.enabled(this);
        int dot;
        String text;
        if (!on) {
            text = getString(R.string.status_off);
            dot = getColor(R.color.idle);
        } else if (!BoostService.running && BoostEngine.state() == BoostEngine.State.OFF) {
            text = getString(R.string.status_starting);
            dot = getColor(R.color.idle);
        } else {
            text = BoostService.statusLine(this);
            BoostEngine.State s = BoostEngine.state();
            dot = getColor(s == BoostEngine.State.ACTIVE ? R.color.ok : R.color.warn);
        }
        status.setText(text);
        statusDot.setBackgroundTintList(ColorStateList.valueOf(dot));
    }

    private void syncWarning() {
        boolean on = Boost.enabled(this);
        int level = Boost.level(this);
        if (on && headphones && level > 200) {
            warnText.setText(R.string.warn_headphones);
            warnIcon.setVisibility(View.VISIBLE);
            warn.setVisibility(View.VISIBLE);
        } else if (on && level > 300) {
            warnText.setText(R.string.warn_distort);
            warnIcon.setVisibility(View.GONE);
            warn.setVisibility(View.VISIBLE);
        } else {
            warn.setVisibility(View.INVISIBLE);
        }
    }

    private void syncSystemVolume() {
        int vol = audio.getStreamVolume(AudioManager.STREAM_MUSIC);
        int max = Math.max(1, audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC));
        int pct = Math.round(vol * 100f / max);
        sysvolValue.setText(pct + "%");
        sysvolBar.setMax(max);
        sysvolBar.setProgress(vol);
        if (vol >= max) sysvolHint.setText(R.string.sysvol_hint_max);
        else if (Boost.enabled(this) && pct < 70) sysvolHint.setText(R.string.sysvol_hint_low);
        else sysvolHint.setText(R.string.sysvol_hint);
        findViewById(R.id.sysvol).setContentDescription(getString(R.string.sysvol_title) + " " + pct + "%. " + sysvolHint.getText());
    }

    private void syncHeadphones() {
        boolean found = false;
        for (AudioDeviceInfo d : audio.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            switch (d.getType()) {
                case AudioDeviceInfo.TYPE_WIRED_HEADPHONES:
                case AudioDeviceInfo.TYPE_WIRED_HEADSET:
                case AudioDeviceInfo.TYPE_BLUETOOTH_A2DP:
                case AudioDeviceInfo.TYPE_USB_HEADSET:
                case 26: // TYPE_BLE_HEADSET (Android 12)
                    found = true;
            }
        }
        headphones = found;
        syncWarning();
    }

    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_LONG).show(); }
}
