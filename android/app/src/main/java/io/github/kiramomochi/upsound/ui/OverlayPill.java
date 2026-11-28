package io.github.kiramomochi.upsound.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.View;

import io.github.kiramomochi.upsound.Boost;
import io.github.kiramomochi.upsound.R;

/** Aviso flutuante que aparece ao usar os botões de volume além do máximo. */
public final class OverlayPill extends View {

    private final float dp;
    private final Paint bg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint bar = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private final int low, high, trackColor;
    private int level = 100;

    public OverlayPill(Context c) {
        super(c);
        dp = getResources().getDisplayMetrics().density;
        bg.setColor(c.getColor(R.color.card));
        bg.setShadowLayer(12 * dp, 0, 4 * dp, 0x40000000);
        setLayerType(LAYER_TYPE_SOFTWARE, null);
        text.setColor(c.getColor(R.color.text));
        text.setTextSize(17 * dp);
        text.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        text.setFontFeatureSettings("tnum");
        low = c.getColor(R.color.boost_low);
        high = c.getColor(R.color.boost_high);
        trackColor = c.getColor(R.color.track);
    }

    public void setLevel(int v) {
        level = v;
        setContentDescription("UPsound " + v + "%");
        invalidate();
    }

    @Override protected void onMeasure(int w, int h) {
        setMeasuredDimension((int) (236 * dp), (int) (76 * dp));
    }

    @Override protected void onDraw(Canvas c) {
        float pad = 14 * dp;
        r.set(pad, pad, getWidth() - pad, getHeight() - pad);
        float rad = r.height() / 2;
        c.drawRoundRect(r, rad, rad, bg);

        String label = Boost.percent(level);
        float tx = r.left + 18 * dp;
        float ty = r.centerY() - (text.descent() + text.ascent()) / 2;
        c.drawText(label, tx, ty, text);

        float bx = tx + text.measureText("500%") + 14 * dp, bw = r.right - 20 * dp - bx;
        float by = r.centerY(), bh = 6 * dp;
        bar.setShader(null);
        bar.setColor(trackColor);
        c.drawRoundRect(bx, by - bh / 2, bx + bw, by + bh / 2, bh / 2, bh / 2, bar);
        float f = (level - Boost.MIN) / (float) (Boost.MAX - Boost.MIN);
        if (f > 0) {
            bar.setShader(new LinearGradient(bx, 0, bx + bw, 0, low, high, Shader.TileMode.CLAMP));
            c.drawRoundRect(bx, by - bh / 2, bx + Math.max(bh, bw * f), by + bh / 2, bh / 2, bh / 2, bar);
        }
    }
}
