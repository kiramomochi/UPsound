package io.github.kiramomochi.upsound.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.AttributeSet;
import android.view.HapticFeedbackConstants;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;

import io.github.kiramomochi.upsound.Boost;
import io.github.kiramomochi.upsound.R;

/**
 * A cápsula do UPsound, igual à do Windows: o bloco de baixo é o volume normal do celular (100%)
 * e o preenchimento acima é o reforço, num degradê laranja-vermelho fixo. Toque ou arraste para
 * ajustar de 5 em 5%; cada passo dá um toque leve de vibração.
 */
public final class CapsuleView extends View {

    public interface OnLevelChange { void onLevelChange(int level, boolean fromUser); }

    private static final float MAX = Boost.MAX;

    private final float dp;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint tick = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private final Path clip = new Path();
    private final Path glyph = new Path();
    private LinearGradient heat;
    private float heatTop = -1, heatBase = -1;

    private int cTrack, cBase, cGlyph, cWindow, cLow, cHigh, cIdle, cText, cAccent;

    private int level = 150;
    private float shown = 150;
    private boolean active = true;
    private float activeShown = 1;
    private long lastFrame;
    private boolean dragging;
    private OnLevelChange listener;

    public CapsuleView(Context c) { this(c, null); }

    public CapsuleView(Context c, AttributeSet a) {
        super(c, a);
        dp = getResources().getDisplayMetrics().density;
        tick.setStyle(Paint.Style.STROKE);
        tick.setStrokeCap(Paint.Cap.ROUND);
        tick.setStrokeWidth(2 * dp);
        setFocusable(true);
        setClickable(true);
        setContentDescription(c.getString(R.string.capsule_desc));
        loadColors();
        describe();
    }

    private void loadColors() {
        Context c = getContext();
        cTrack = c.getColor(R.color.track);
        cBase = c.getColor(R.color.base);
        cGlyph = c.getColor(R.color.base_glyph);
        cWindow = c.getColor(R.color.window);
        cLow = c.getColor(R.color.boost_low);
        cHigh = c.getColor(R.color.boost_high);
        cIdle = c.getColor(R.color.idle);
        cText = c.getColor(R.color.text);
        cAccent = c.getColor(R.color.accent);
    }

    public void setOnLevelChange(OnLevelChange l) { listener = l; }

    public int getLevel() { return level; }

    public void setLevel(int v) {
        v = Boost.clamp(v);
        if (v == level) return;
        level = v;
        describe();
        animateNow();
    }

    public void setActive(boolean on) {
        if (on == active) return;
        active = on;
        animateNow();
    }

    /** Pula a animação (primeira exibição). */
    public void snap() {
        shown = level;
        activeShown = active ? 1 : 0;
        invalidate();
    }

    // ---------- Medidas ----------

    @Override protected void onMeasure(int wSpec, int hSpec) {
        int w = (int) (116 * dp);
        int screenH = getResources().getDisplayMetrics().heightPixels;
        int h = (int) Math.min(360 * dp, Math.max(250 * dp, screenH * 0.44f));
        if (MeasureSpec.getMode(hSpec) == MeasureSpec.EXACTLY) h = MeasureSpec.getSize(hSpec);
        else if (MeasureSpec.getMode(hSpec) == MeasureSpec.AT_MOST) h = Math.min(h, MeasureSpec.getSize(hSpec));
        setMeasuredDimension(resolveSize(w, wSpec), h);
    }

    private float inset() { return 4 * dp; }
    private float top() { return getPaddingTop() + inset(); }
    private float bottom() { return getHeight() - getPaddingBottom() - inset(); }
    private float yFor(float v) { return bottom() - v / MAX * (bottom() - top()); }

    // ---------- Desenho ----------

    @Override protected void onDraw(Canvas canvas) {
        step();
        float in = inset();
        r.set(getPaddingLeft() + in, top(), getWidth() - getPaddingRight() - in, bottom());
        float radius = Math.min(34 * dp, r.width() / 2.6f);
        float yBase = yFor(100), yLevel = yFor(shown);

        canvas.save();
        clip.reset();
        clip.addRoundRect(r, radius, radius, Path.Direction.CW);
        canvas.clipPath(clip);

        paint.setShader(null);
        paint.setColor(cTrack);
        canvas.drawRect(r, paint);

        if (shown > 100.5f) {
            if (heat == null || heatTop != r.top || heatBase != yBase) {
                heat = new LinearGradient(0, yBase, 0, r.top, cLow, cHigh, Shader.TileMode.CLAMP);
                heatTop = r.top;
                heatBase = yBase;
            }
            if (activeShown > 0) {
                paint.setShader(heat);
                paint.setAlpha(Math.round(255 * activeShown));
                canvas.drawRect(r.left, yLevel, r.right, yBase, paint);
            }
            if (activeShown < 1) {
                paint.setShader(null);
                paint.setColor(cIdle);
                paint.setAlpha(Math.round(115 * (1 - activeShown)));
                canvas.drawRect(r.left, yLevel, r.right, yBase, paint);
            }
            paint.setShader(null);
            paint.setAlpha(255);
        }

        // Marcas discretas em 200, 300 e 400%.
        for (int v = 200; v <= 400; v += 100) {
            if (Math.abs(v - shown) < 8) continue;
            float y = yFor(v);
            boolean onFill = v < shown - 2;
            tick.setColor(onFill ? 0x8CFFFFFF : (cText & 0x00FFFFFF) | 0x29000000);
            canvas.drawLine(r.right - 22 * dp, y, r.right - 12 * dp, y, tick);
        }

        // Volume normal do celular: o bloco de base, separado por uma fresta.
        paint.setColor(cBase);
        canvas.drawRect(r.left, yBase, r.right, r.bottom, paint);
        paint.setColor(cWindow);
        canvas.drawRect(r.left, yBase - 1.5f * dp, r.right, yBase + 1f * dp, paint);
        canvas.restore();

        int lit = !active ? 1 : level <= 150 ? 1 : level <= 300 ? 2 : 3;
        drawSpeaker(canvas, r.centerX(), (yBase + r.bottom) / 2, lit);

        if (isFocused() && !isInTouchMode()) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(3 * dp);
            paint.setColor(cAccent);
            RectF ring = new RectF(r);
            ring.inset(-2.5f * dp, -2.5f * dp);
            canvas.drawRoundRect(ring, radius + 2.5f * dp, radius + 2.5f * dp, paint);
            paint.setStyle(Paint.Style.FILL);
        }

        if (shown != level || activeShown != (active ? 1 : 0)) postInvalidateOnAnimation();
        else lastFrame = 0;
    }

    private void drawSpeaker(Canvas c, float cx, float cy, int lit) {
        float u = dp * 1.1f;
        float ox = cx - 5 * u, oy = cy;
        glyph.reset();
        glyph.moveTo(ox - 10 * u, oy - 4 * u);
        glyph.lineTo(ox - 5.5f * u, oy - 4 * u);
        glyph.lineTo(ox + 0.5f * u, oy - 9.5f * u);
        glyph.lineTo(ox + 0.5f * u, oy + 9.5f * u);
        glyph.lineTo(ox - 5.5f * u, oy + 4 * u);
        glyph.lineTo(ox - 10 * u, oy + 4 * u);
        glyph.close();
        paint.setColor(cGlyph);
        paint.setStyle(Paint.Style.FILL);
        c.drawPath(glyph, paint);

        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeWidth(2.2f * u);
        for (int i = 0; i < 3; i++) {
            float rad = (6 + i * 4.5f) * u;
            paint.setAlpha(i < lit ? 255 : 70);
            RectF arc = new RectF(ox + 1.5f * u - rad, oy - rad, ox + 1.5f * u + rad, oy + rad);
            c.drawArc(arc, -45, 90, false, paint);
        }
        paint.setAlpha(255);
        paint.setStyle(Paint.Style.FILL);
    }

    // ---------- Animação ----------

    private void animateNow() {
        if (!ValueAnimator.areAnimatorsEnabled()) snap();
        else postInvalidateOnAnimation();
    }

    private void step() {
        long now = SystemClock.uptimeMillis();
        float dt = lastFrame == 0 ? 0.016f : Math.min(0.05f, (now - lastFrame) / 1000f);
        lastFrame = now;
        if (!ValueAnimator.areAnimatorsEnabled()) { shown = level; activeShown = active ? 1 : 0; return; }
        shown = approach(shown, level, dt, dragging ? 28 : 16);
        activeShown = approach(activeShown, active ? 1 : 0, dt, 10);
    }

    private static float approach(float cur, float target, float dt, float speed) {
        float v = cur + (target - cur) * (1 - (float) Math.exp(-dt * speed));
        if (Math.abs(target - v) < 0.0005f * (1 + Math.abs(target))) v = target;
        return v;
    }

    // ---------- Toque e teclado ----------

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (!isEnabled()) return false;
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                getParent().requestDisallowInterceptTouchEvent(true);
                dragging = true;
                setFromY(e.getY());
                return true;
            case MotionEvent.ACTION_MOVE:
                setFromY(e.getY());
                return true;
            case MotionEvent.ACTION_UP:
                performClick();
                // fall through
            case MotionEvent.ACTION_CANCEL:
                dragging = false;
                getParent().requestDisallowInterceptTouchEvent(false);
                return true;
        }
        return super.onTouchEvent(e);
    }

    @Override public boolean performClick() { return super.performClick(); }

    private void setFromY(float y) {
        float v = (bottom() - y) / (bottom() - top()) * MAX;
        userSet(Math.round(v / 5f) * 5);
    }

    private void userSet(int v) {
        v = Boost.clamp(v);
        if (v == level) return;
        int old = level;
        level = v;
        // Vibração: toque leve a cada passo, mais firme nos limites e nas marcas.
        if (v == Boost.MIN || v == Boost.MAX) performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
        else if (v % 100 == 0 || old / 100 != v / 100) performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
        else performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
        animateNow();
        describe();
        if (listener != null) listener.onLevelChange(level, true);
    }

    /** Leitores de tela anunciam a mudança de estado sozinhos (Android 11+). */
    private void describe() {
        if (android.os.Build.VERSION.SDK_INT >= 30) setStateDescription(level + "%");
    }

    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_DPAD_UP: userSet(level + 5); return true;
            case KeyEvent.KEYCODE_DPAD_DOWN: userSet(level - 5); return true;
            case KeyEvent.KEYCODE_PAGE_UP: userSet(level + 25); return true;
            case KeyEvent.KEYCODE_PAGE_DOWN: userSet(level - 25); return true;
            case KeyEvent.KEYCODE_MOVE_HOME: userSet(Boost.MIN); return true;
            case KeyEvent.KEYCODE_MOVE_END: userSet(Boost.MAX); return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    // ---------- Acessibilidade: se apresenta como um controle deslizante ----------

    @Override public CharSequence getAccessibilityClassName() { return "android.widget.SeekBar"; }

    @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setRangeInfo(AccessibilityNodeInfo.RangeInfo.obtain(
                AccessibilityNodeInfo.RangeInfo.RANGE_TYPE_INT, Boost.MIN, Boost.MAX, level));
        if (level < Boost.MAX) info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD);
        if (level > Boost.MIN) info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD);
        info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_PROGRESS);
    }

    @Override public boolean performAccessibilityAction(int action, Bundle args) {
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD) { userSet(level + 10); return true; }
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD) { userSet(level - 10); return true; }
        if (action == android.R.id.accessibilityActionSetProgress && args != null) {
            userSet((int) args.getFloat(AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE, level));
            return true;
        }
        return super.performAccessibilityAction(action, args);
    }
}
