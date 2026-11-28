package io.github.kiramomochi.upsound.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.AttributeSet;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

import io.github.kiramomochi.upsound.R;

/**
 * Controle segmentado no estilo do UPsound para Windows. Cada opção é um botão de verdade
 * (leitores de tela leem "selecionado"); o fundo claro desliza até a opção escolhida.
 */
public final class SegmentedView extends LinearLayout {

    public interface OnPick { void onPick(int index); }

    private final float dp;
    private final Paint thumb = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint track = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();
    private int selected = -1;
    private float pos = -1, alpha = 0;
    private ValueAnimator anim;
    private OnPick listener;

    public SegmentedView(Context c) { this(c, null); }

    public SegmentedView(Context c, AttributeSet a) {
        super(c, a);
        dp = getResources().getDisplayMetrics().density;
        setOrientation(HORIZONTAL);
        setWillNotDraw(false);
        int p = (int) (3 * dp);
        setPadding(p, p, p, p);
        track.setColor(c.getColor(R.color.seg_track));
        thumb.setColor(c.getColor(R.color.seg_thumb));
        thumb.setShadowLayer(3 * dp, 0, 1 * dp, 0x22000000);
        setLayerType(LAYER_TYPE_SOFTWARE, null);
    }

    public void setOnPick(OnPick l) { listener = l; }

    public void setItems(CharSequence[] labels, CharSequence[] descriptions) {
        removeAllViews();
        for (int i = 0; i < labels.length; i++) {
            TextView t = new TextView(getContext());
            t.setText(labels[i]);
            if (descriptions != null) t.setContentDescription(descriptions[i]);
            t.setGravity(Gravity.CENTER);
            t.setTextSize(15);
            t.setTextColor(getContext().getColor(R.color.text));
            t.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
            t.setFontFeatureSettings("tnum");
            t.setMinHeight((int) (38 * dp));
            t.setSingleLine(true);
            final int index = i;
            t.setOnClickListener(new OnClickListener() {
                @Override public void onClick(View v) {
                    v.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
                    setSelected(index, true);
                    if (listener != null) listener.onPick(index);
                }
            });
            addView(t, new LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
        }
    }

    /** -1 deixa nenhuma opção marcada. */
    public void setSelected(int index, boolean animate) {
        if (index == selected && pos >= 0 == index >= 0) return;
        selected = index;
        for (int i = 0; i < getChildCount(); i++) getChildAt(i).setSelected(i == index);
        float targetAlpha = index >= 0 ? 1 : 0;
        float targetPos = index >= 0 ? index : Math.max(pos, 0);
        if (anim != null) anim.cancel();
        if (!animate || pos < 0 || !ValueAnimator.areAnimatorsEnabled()) {
            pos = targetPos;
            alpha = targetAlpha;
            invalidate();
            return;
        }
        final float fromPos = pos, fromAlpha = alpha;
        final float toPos = targetPos, toAlpha = targetAlpha;
        anim = ValueAnimator.ofFloat(0, 1);
        anim.setDuration(220);
        anim.setInterpolator(new android.view.animation.DecelerateInterpolator(1.6f));
        anim.addUpdateListener(new ValueAnimator.AnimatorUpdateListener() {
            @Override public void onAnimationUpdate(ValueAnimator a) {
                float f = (float) a.getAnimatedValue();
                pos = fromAlpha == 0 ? toPos : fromPos + (toPos - fromPos) * f;
                alpha = fromAlpha + (toAlpha - fromAlpha) * f;
                invalidate();
            }
        });
        anim.start();
    }

    @Override protected void onDraw(Canvas c) {
        float r = 10 * dp;
        rect.set(0, 0, getWidth(), getHeight());
        c.drawRoundRect(rect, r, r, track);
        int n = getChildCount();
        if (n == 0 || alpha <= 0) return;
        float inner = getWidth() - getPaddingLeft() - getPaddingRight();
        float w = inner / n;
        float x = getPaddingLeft() + pos * w;
        rect.set(x, getPaddingTop(), x + w, getHeight() - getPaddingBottom());
        thumb.setAlpha(Math.round(255 * alpha));
        c.drawRoundRect(rect, r - 3 * dp, r - 3 * dp, thumb);
    }
}
