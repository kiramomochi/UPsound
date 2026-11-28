package io.github.kiramomochi.upsound;

import android.media.audiofx.AudioEffect;
import android.media.audiofx.LoudnessEnhancer;
import android.os.Handler;
import android.os.Looper;
import android.util.SparseArray;
import android.util.SparseBooleanArray;

import java.util.concurrent.CopyOnWriteArrayList;

/**
 * Motor de áudio. Faz no Android o papel que o Equalizer APO faz no Windows.
 *
 * O Android não deixa um app subir o volume além do máximo do sistema, mas deixa ligar efeitos
 * de áudio. O LoudnessEnhancer aplica ganho (em milibéis) com um compressor embutido, que
 * segura os picos e distorce menos que um ganho puro.
 *
 * Modo global: o efeito vai na sessão 0, a mistura final de todo o som do celular. O Android
 * marca esse uso como obsoleto, mas a maioria dos aparelhos ainda aceita.
 * Modo por app: o efeito vai na sessão de cada player que se anuncia (Spotify, YouTube Music,
 * Poweramp, VLC...). É o caminho garantido pelo Android, mas só alcança esses players.
 */
public final class BoostEngine {

    public enum State { OFF, ACTIVE, WAITING, NO_CONTROL, FAILED }

    public interface Listener { void onEngineChanged(); }

    private static final CopyOnWriteArrayList<Listener> listeners = new CopyOnWriteArrayList<>();
    private static final Handler main = new Handler(Looper.getMainLooper());

    private static volatile State state = State.OFF;
    private static volatile int sessions = 0;
    private static volatile String detail = null;

    public static State state() { return state; }
    /** Players reforçados no modo por app. */
    public static int sessions() { return sessions; }
    public static String detail() { return detail; }

    public static void addListener(Listener l) { listeners.add(l); }
    public static void removeListener(Listener l) { listeners.remove(l); }

    private static void publish(State s, int count, String d) {
        state = s;
        sessions = count;
        detail = d;
        main.post(new Runnable() {
            @Override public void run() {
                for (Listener l : listeners) l.onEngineChanged();
            }
        });
    }

    // ---------- Instância (vive dentro do BoostService) ----------

    private int mode = -1;
    private int millibels = 0;
    private LoudnessEnhancer global;
    private boolean globalControl = true;
    private final SparseArray<LoudnessEnhancer> perApp = new SparseArray<>();
    /** Sessões anunciadas pelos players, lembradas mesmo no modo global (para trocar de modo sem perdê-las). */
    private final SparseBooleanArray known = new SparseBooleanArray();

    /** Aplica modo e ganho. Chamado ao iniciar e sempre que as preferências mudam. */
    public void apply(int newMode, int percent) {
        millibels = Boost.millibels(percent);
        if (newMode != mode) {
            releaseAll();
            mode = newMode;
            if (mode == Boost.MODE_GLOBAL) openGlobal();
            else {
                int[] ids = new int[known.size()];
                for (int i = 0; i < ids.length; i++) ids[i] = known.keyAt(i);
                for (int id : ids) attach(id);
            }
        }
        if (mode == Boost.MODE_GLOBAL) {
            if (global != null) setGain(global);
        } else {
            for (int i = 0; i < perApp.size(); i++) setGain(perApp.valueAt(i));
        }
        report();
    }

    private void openGlobal() {
        try {
            global = new LoudnessEnhancer(0);
            globalControl = global.hasControl();
            global.setControlStatusListener(new AudioEffect.OnControlStatusChangeListener() {
                @Override public void onControlStatusChange(AudioEffect effect, boolean controlGranted) {
                    globalControl = controlGranted;
                    if (controlGranted && global != null) setGain(global);
                    report();
                }
            });
            setGain(global);
        } catch (RuntimeException e) {
            // UnsupportedOperationException / IllegalStateException: o aparelho recusou a sessão 0.
            global = null;
            detail = e.getMessage();
        }
    }

    /** Um player anunciou uma sessão de áudio (ACTION_OPEN_AUDIO_EFFECT_CONTROL_SESSION). */
    public void openSession(int session) {
        if (session <= 0) return;
        known.put(session, true);
        if (mode != Boost.MODE_PER_APP) return;
        attach(session);
        report();
    }

    private void attach(int session) {
        if (perApp.get(session) != null) return;
        try {
            LoudnessEnhancer le = new LoudnessEnhancer(session);
            setGain(le);
            perApp.put(session, le);
        } catch (RuntimeException ignored) {
            // Sessão já encerrada ou recusada: esquece.
            known.delete(session);
        }
    }

    public void closeSession(int session) {
        known.delete(session);
        LoudnessEnhancer le = perApp.get(session);
        if (le == null) return;
        perApp.remove(session);
        try { le.release(); } catch (RuntimeException ignored) { }
        report();
    }

    private void setGain(LoudnessEnhancer le) {
        try {
            le.setTargetGain(millibels);
            le.setEnabled(millibels > 0);
        } catch (RuntimeException ignored) {
            // Sem controle no momento (outro app de áudio com prioridade maior).
        }
    }

    private void report() {
        if (mode == Boost.MODE_GLOBAL) {
            if (global == null) publish(State.FAILED, 0, detail);
            else if (!globalControl) publish(State.NO_CONTROL, 0, null);
            else publish(State.ACTIVE, 0, null);
        } else {
            int n = perApp.size();
            publish(n > 0 ? State.ACTIVE : State.WAITING, n, null);
        }
    }

    private void releaseAll() {
        if (global != null) {
            try { global.release(); } catch (RuntimeException ignored) { }
            global = null;
        }
        for (int i = 0; i < perApp.size(); i++) {
            try { perApp.valueAt(i).release(); } catch (RuntimeException ignored) { }
        }
        perApp.clear();
    }

    /** Solta os efeitos: o som volta na hora a 100%. */
    public void release() {
        releaseAll();
        mode = -1;
        publish(State.OFF, 0, null);
    }
}
