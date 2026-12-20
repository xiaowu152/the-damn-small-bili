package org.damnsmall.bili;

import java.util.ArrayList;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/**
 * Player controls drawn on top of the SurfaceView with the same dot-matrix font
 * as the rest of the app. Tap the picture -> bar; tap again -> gone.
 * Everything is flat rectangles, 1px borders, black/white - no rounding, no gradients.
 */
public class Controls extends View {
    public static final int HIDDEN = 0, BAR = 1, SHEET = 2;

    private static final int C_BG = 0xF0000000;
    private static final int C_LINE = 0xFF27323F;
    private static final int C_FG = 0xFFE8EDF2;
    private static final int C_DIM = 0xFF8B96A5;
    private static final int C_ACC = 0xFF00A1D6;
    private static final int C_BTN = 0xFF1A1F26;

    private final BiliActivity act;
    private int mode = HIDDEN;
    private float s = 1f, fs = 1f;
    private int W, H;

    private final RectF rBack = new RectF(), rPause = new RectF(), rStop = new RectF(),
            rSheet = new RectF(), rClose = new RectF(), rRail = new RectF(),
            rSpeed = new RectF(), rVdn = new RectF(), rVup = new RectF(), rSub = new RectF();
    private final Paint p = new Paint();

    private float downX, downY;
    private boolean moved;
    private boolean live;
    private int scroll;
    private long lastTouch = System.currentTimeMillis();

    public Controls(BiliActivity a) {
        super(a);
        act = a;
        setFocusable(false);
        p.setAntiAlias(false);
    }

    public int mode() { return mode; }
    public void setLive(boolean v) { live = v; invalidate(); }

    public void showBar() {
        mode = BAR;
        setVisibility(VISIBLE);
        invalidate();
    }

    public void hideAll() {
        mode = HIDDEN;
        scroll = 0;
        invalidate();
    }

    private float d(float v) { return v * s; }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        W = w;
        H = h;
        s = w / 480f;
        if (s < 1f) s = 1f;
        fs = Math.max(1f, (float) Math.floor(s + 0.35f));
        layoutRects();
    }

    private void layoutRects() {
        if (W <= 0) return;
        rBack.set(d(8), d(8), d(8) + d(66), d(8) + d(38));
        rVup.set(W - d(10) - d(44), d(8), W - d(10), d(8) + d(38));
        rVdn.set(rVup.left - d(4) - d(44), d(8), rVup.left - d(4), d(8) + d(38));
        rSpeed.set(rVdn.left - d(4) - d(88), d(8), rVdn.left - d(4), d(8) + d(38));
        float y0 = H - d(126);
        float gap = d(8);
        float bw = (W - d(24) - 3 * gap) / 4f;
        float by = y0 + d(56), bh = d(52);
        rPause.set(d(12), by, d(12) + bw, by + bh);
        rStop.set(rPause.right + gap, by, rPause.right + gap + bw, by + bh);
        rSub.set(rStop.right + gap, by, rStop.right + gap + bw, by + bh);
        rSheet.set(rSub.right + gap, by, W - d(12), by + bh);
        rClose.set(W - d(12) - d(66), d(60), W - d(12), d(60) + d(38));
    }

    private int rowH() { return (int) d(56); }

    private int sheetTop() { return (int) d(104); }

    private ArrayList<BiliActivity.Part> parts() { return act.parts; }

    @Override
    protected void onDraw(Canvas c) {
        if (mode == HIDDEN) return;
        if (W != getWidth() || H != getHeight()) {
            W = getWidth();
            H = getHeight();
            s = W / 480f;
            if (s < 1f) s = 1f;
            fs = Math.max(1f, (float) Math.floor(s + 0.35f));
            layoutRects();
        }

        /* auto-hide a bar nobody touched, like every other player */
        if (mode == BAR && !act.isPaused() && System.currentTimeMillis() - lastTouch > 4500) {
            mode = HIDDEN;
            return;
        }
        c.drawColor(0x8A000000);

        if (mode == SHEET) { drawSheet(c); return; }

        /* ---- top bar ---- */
        c.drawRect(0, 0, W, d(52), fill(C_BG));
        c.drawRect(0, d(52) - d(1), W, d(52), fill(C_LINE));
        button(c, rBack, Lang.s(Lang.BACK), false);
        float titleEnd = (live ? rVdn.left : rSpeed.left) - d(84) - d(6);
        PxFont.drawClipped(c, d(84), d(14), act.currentTitle(), C_FG, fs, titleEnd);
        if (!live) button(c, rSpeed, String.format("%.2gx", act.mSpeed).replace("x", "x"), false);
        button(c, rVdn, "-", false);
        button(c, rVup, "+", false);

        /* ---- bottom bar ---- */
        float y0 = H - d(126);
        c.drawRect(0, y0, W, H, fill(C_BG));
        c.drawRect(0, y0, W, y0 + d(1), fill(C_ACC));

        if (live) {
            PxFont.draw(c, d(12), y0 + d(10), "LIVE", C_ACC, fs);
            button(c, rPause, act.isPaused() ? Lang.s(Lang.PLAY) : Lang.s(Lang.PAUSE), false);
            button(c, rStop, Lang.s(Lang.STOP), false);
            if (mode == BAR) postInvalidateDelayed(500);
            return;
        }

        int[] pr = act.progress();
        int pos = pr[0], dur = pr[1];
        String tc = fmt(pos) + " / " + fmt(dur);
        PxFont.draw(c, d(12), y0 + d(10), tc, C_FG, fs);
        /* flat 1-line progress rail */
        float px0 = d(12), px1 = W - d(12), py = y0 + d(40);
        c.drawRect(px0, py, px1, py + d(3), fill(0xFF2C333D));
        if (dur > 0) {
            float k = Math.min(1f, (float) pos / dur);
            float kx = px0 + (px1 - px0) * k;
            c.drawRect(px0, py, kx, py + d(3), fill(C_ACC));
            c.drawRect(kx - d(1), py - d(3), kx + d(2), py + d(6), fill(C_FG));
        }

        rRail.set(px0, py - d(9), px1, py + d(10));
        button(c, rPause, act.isPaused() ? Lang.s(Lang.PLAY) : Lang.s(Lang.PAUSE), false);
        button(c, rStop, Lang.s(Lang.STOP), false);
        button(c, rSub, act.subLabel(), act.subOn());
        int n = parts() == null ? 0 : parts().size();
        button(c, rSheet, n > 1 ? (Lang.s(Lang.PARTS) + "(" + n + ")") : Lang.s(Lang.PARTS), false);

        if (mode == BAR) postInvalidateDelayed(500);
    }

    private void drawSheet(Canvas c) {
        c.drawRect(0, 0, W, H, fill(C_BG));
        c.drawRect(0, 0, W, d(52), fill(0xF6000000));
        c.drawRect(0, d(51), W, d(52), fill(C_ACC));
        PxFont.draw(c, d(12), d(14), Lang.s(Lang.PARTS), C_FG, fs);
        button(c, rClose, Lang.s(Lang.CLOSE), false);

        ArrayList<BiliActivity.Part> ls = parts();
        if (ls == null) {
            PxFont.draw(c, d(12), d(70), Lang.s(Lang.LOADPARTS), C_DIM, fs);
            postInvalidateDelayed(300);
            return;
        }
        if (ls.isEmpty()) {
            PxFont.draw(c, d(12), d(70), Lang.s(Lang.SINGLE), C_DIM, fs);
            return;
        }

        int top = sheetTop(), rh = rowH();
        c.save();
        c.clipRect(0, top, W, H);
        for (int i = 0; i < ls.size(); i++) {
            float y = top + i * rh - scroll;
            if (y + rh < top || y > H) continue;
            BiliActivity.Part pt = ls.get(i);
            boolean cur = act.currentCid() == pt.cid;
            if (cur) c.drawRect(d(6), y + d(2), W - d(6), y + rh - d(2), fill(0xFF14231F));
            c.drawRect(d(6), y + rh - d(1), W - d(6), y + rh, fill(C_LINE));
            PxFont.draw(c, d(12), (float) (y + d(18)), "P" + pt.page, cur ? C_ACC : C_DIM, fs);
            PxFont.drawClipped(c, d(12) + PxFont.width("P" + pt.page, fs) + d(10), (float) (y + d(18)),
                    pt.title, cur ? C_ACC : C_FG, fs, W - d(150) - d(12) - PxFont.width("P" + pt.page, fs));
            String du = fmt(pt.dur);
            PxFont.draw(c, W - d(12) - PxFont.width(du, fs), (float) (y + d(18)), du, C_DIM, fs);
        }
        c.restore();
        /* thin scrollbar */
        int total = ls.size() * rh;
        int view = H - top;
        if (total > view) {
            float kh = Math.max(d(24), (float) view * view / total);
            float kp = (float) scroll / (total - view);
            float y = top + (view - kh) * Math.min(1f, Math.max(0f, kp));
            c.drawRect(W - d(3), y, W - d(1), y + kh, fill(C_DIM));
        }
    }

    private Paint fill(int color) {
        p.setColor(color);
        return p;
    }

    private void button(Canvas c, RectF r, String label, boolean on) {
        c.drawRect(r, fill(on ? C_FG : C_BTN));
        float tw = PxFont.width(label, fs);
        float th = 16 * fs;
        float x = r.centerX() - tw / 2f;
        float y = r.centerY() - th / 2f;
        if (tw > r.width() - d(6)) x = r.left + d(4);
        if (on) {
            PxFont.drawClipped(c, x, y, label, 0xFF000000, fs, r.width() - d(8));
        } else {
            PxFont.drawClipped(c, x, y, label, C_FG, fs, r.width() - d(8));
            c.drawRect(r.left, r.top, r.right, r.top + d(1), fill(C_LINE));
            c.drawRect(r.left, r.bottom - d(1), r.right, r.bottom, fill(0xFF0B0E12));
        }
    }

    static String fmt(int ms) {
        if (ms < 0) ms = 0;
        int t = ms / 1000;
        int hh = t / 3600, mm = (t % 3600) / 60, ss = t % 60;
        if (hh > 0) return String.format("%d:%02d:%02d", hh, mm, ss);
        return String.format("%02d:%02d", mm, ss);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                lastTouch = System.currentTimeMillis();
                downX = e.getX();
                downY = e.getY();
                moved = false;
                return true;
            case MotionEvent.ACTION_MOVE:
                if (mode == SHEET) {
                    float dy = e.getY() - downY;
                    if (Math.abs(dy) > d(6)) {
                        moved = true;
                        int total = (parts() == null ? 0 : parts().size()) * rowH();
                        int view = getHeight() - sheetTop();
                        int max = Math.max(0, total - view);
                        scroll = (int) Math.max(0, Math.min(max, scroll - dy));
                        downY = e.getY();
                        invalidate();
                    }
                } else if (Math.abs(e.getY() - downY) > d(10) || Math.abs(e.getX() - downX) > d(10)) {
                    moved = true;
                }
                return true;
            case MotionEvent.ACTION_UP:
                lastTouch = System.currentTimeMillis();
                if (!moved) click(e.getX(), e.getY());
                return true;
            case MotionEvent.ACTION_CANCEL:
                return true;
            default:
                return true;
        }
    }

    private void click(float x, float y) {
        if (mode == SHEET) {
            if (rClose.contains(x, y)) { mode = BAR; invalidate(); return; }
            ArrayList<BiliActivity.Part> ls = parts();
            int top = sheetTop(), rh = rowH();
            if (ls != null && y >= top) {
                int idx = (int) ((y - top + scroll) / rh);
                if (idx >= 0 && idx < ls.size()) {
                    BiliActivity.Part pt = ls.get(idx);
                    mode = HIDDEN;
                    invalidate();
                    act.hostPlayPart(pt.cid, pt.page, pt.title);
                    return;
                }
            }
            return; /* taps in the empty area do nothing, 关闭 is explicit */
        }
        if (mode != BAR) { mode = BAR; invalidate(); return; }
        if (!live && rRail.contains(x, y) && rRail.width() > 0) {
            act.seekTo((x - rRail.left) / rRail.width());
            invalidate();
            return;
        }
        if (!live && rSpeed.contains(x, y)) { act.cycleSpeed(); invalidate(); return; }
        if (rVdn.contains(x, y)) { act.volStep(-1); invalidate(); return; }
        if (rVup.contains(x, y)) { act.volStep(1); invalidate(); return; }
        if (rBack.contains(x, y) || rStop.contains(x, y)) { act.hostStop(); return; }
        if (rPause.contains(x, y)) { act.togglePause(); invalidate(); return; }
        if (!live && rSub.contains(x, y)) { act.cycleSubtitle(); invalidate(); return; }
        if (!live && rSheet.contains(x, y)) {
            mode = SHEET;
            scroll = 0;
            act.requestParts();
            invalidate();
            return;
        }
        mode = HIDDEN;
        invalidate();
    }
}
