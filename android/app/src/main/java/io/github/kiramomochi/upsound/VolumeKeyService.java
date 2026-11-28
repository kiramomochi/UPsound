package io.github.kiramomochi.upsound;

import android.accessibilityservice.AccessibilityService;
import android.content.Context;
import android.graphics.PixelFormat;
import android.media.AudioManager;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityEvent;

import io.github.kiramomochi.upsound.ui.OverlayPill;

/**
 * Botões de volume além do máximo, em qualquer app. Equivale aos atalhos Ctrl + Alt + PgUp/PgDn
 * do Windows. Só age enquanto há mídia tocando e fora de ligações:
 *  - volume + com o volume do celular já no máximo: sobe o reforço 10%;
 *  - volume − com reforço acima de 100%: desce o reforço antes de mexer no volume do celular.
 * Nos outros casos o botão segue normal para o Android. O serviço não lê nada da tela.
 */
public final class VolumeKeyService extends AccessibilityService {

    private AudioManager audio;
    private WindowManager wm;
    private OverlayPill pill;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean upHeld, downHeld;
    private final Runnable hide = new Runnable() {
        @Override public void run() {
            if (pill != null) pill.animate().alpha(0f).setDuration(180).withEndAction(new Runnable() {
                @Override public void run() { removePill(); }
            });
        }
    };

    @Override protected void onServiceConnected() {
        audio = (AudioManager) getSystemService(Context.AUDIO_SERVICE);
        wm = (WindowManager) getSystemService(Context.WINDOW_SERVICE);
    }

    @Override protected boolean onKeyEvent(KeyEvent e) {
        int code = e.getKeyCode();
        if (code != KeyEvent.KEYCODE_VOLUME_UP && code != KeyEvent.KEYCODE_VOLUME_DOWN) return false;
        boolean up = code == KeyEvent.KEYCODE_VOLUME_UP;

        if (e.getAction() == KeyEvent.ACTION_UP) {
            // Solta o botão: consome só se a descida também foi consumida.
            boolean held = up ? upHeld : downHeld;
            if (up) upHeld = false; else downHeld = false;
            return held;
        }
        if (e.getAction() != KeyEvent.ACTION_DOWN) return false;
        if (!handle(up)) return up ? upHeld : downHeld;
        if (up) upHeld = true; else downHeld = true;
        return true;
    }

    /** Verdadeiro quando o UPsound tratou o toque (o Android não vê). */
    private boolean handle(boolean up) {
        if (audio == null || !Boost.volumeKeys(this)) return false;
        if (audio.getMode() != AudioManager.MODE_NORMAL || !audio.isMusicActive()) return false;

        boolean on = Boost.enabled(this);
        int level = Boost.level(this);
        if (up) {
            int vol = audio.getStreamVolume(AudioManager.STREAM_MUSIC);
            if (vol < audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC)) return false;
            if (!on) {
                Boost.setLevel(this, Boost.MIN + Boost.STEP);
                Boost.setEnabled(this, true);
            } else if (level < Boost.MAX) {
                Boost.nudge(this, Boost.STEP);
            }
        } else {
            if (!on || level <= Boost.MIN) return false;
            Boost.nudge(this, -Boost.STEP);
        }
        show(Boost.level(this));
        return true;
    }

    private void show(int level) {
        if (wm == null) return;
        handler.removeCallbacks(hide);
        if (pill == null) {
            pill = new OverlayPill(this);
            WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
                    WindowManager.LayoutParams.WRAP_CONTENT, WindowManager.LayoutParams.WRAP_CONTENT,
                    WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
                    WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                            | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
                    PixelFormat.TRANSLUCENT);
            lp.gravity = Gravity.TOP | Gravity.CENTER_HORIZONTAL;
            lp.y = (int) (getResources().getDisplayMetrics().density * 56);
            try {
                wm.addView(pill, lp);
            } catch (RuntimeException ex) {
                pill = null;
                return;
            }
            pill.setAlpha(0f);
        }
        pill.setLevel(level);
        pill.animate().cancel();
        pill.animate().alpha(1f).setDuration(120);
        handler.postDelayed(hide, 1400);
    }

    private void removePill() {
        if (pill == null) return;
        try { wm.removeView(pill); } catch (RuntimeException ignored) { }
        pill = null;
    }

    @Override public void onAccessibilityEvent(AccessibilityEvent event) { }

    @Override public void onInterrupt() { }

    @Override public void onDestroy() {
        handler.removeCallbacks(hide);
        removePill();
        super.onDestroy();
    }

    /** A edição instalada traz este serviço? (Só a edição completa.) */
    public static boolean isAvailable(Context c) {
        try {
            c.getPackageManager().getServiceInfo(new android.content.ComponentName(c, VolumeKeyService.class), 0);
            return true;
        } catch (android.content.pm.PackageManager.NameNotFoundException e) {
            return false;
        }
    }

    /** O usuário ligou o serviço nas configurações de acessibilidade? */
    public static boolean isOn(Context c) {
        String list = android.provider.Settings.Secure.getString(c.getContentResolver(),
                android.provider.Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES);
        if (list == null) return false;
        String me = c.getPackageName() + "/" + VolumeKeyService.class.getName();
        String shortMe = c.getPackageName() + "/." + VolumeKeyService.class.getSimpleName();
        for (String s : list.split(":")) {
            if (s.equalsIgnoreCase(me) || s.equalsIgnoreCase(shortMe)) return true;
        }
        return false;
    }
}
