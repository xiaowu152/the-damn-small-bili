package org.damnsmall.bili;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/**
 * Language sheet. Doubles as the first-run picker (no close button) and as the
 * settings panel opened from the header. Flat rectangles, dot-matrix text only.
 */
public class LangView extends View {
    private static final int C_PANEL = 0xFF12181F;
    private static final int C_FG = 0xFFE8E8E8;
    private static final int C_DIM = 0xFF8A939E;
    private static final int C_ACC = 0xFF00A1D6;
    private static final int C_SEL = 0xFF27323F;
    private static final int C_ON = 0xFF14232B;

    private final BiliActivity act;
    private boolean withClose;
    private float s = 1f, fs = 1f;
    private final Paint p = new Paint();
    private final RectF[] rows = new RectF[Lang.COUNT];
    private final RectF rClose = new RectF(), rLogin = new RectF(), rCache = new RectF(), rHist = new RectF(), rDyn = new RectF(), rMsg = new RectF();
    private int W, H;
    private float panelTop, rowTop;

    public LangView(BiliActivity a) {
        super(a);
        act = a;
        p.setAntiAlias(false);
        p.setFilterBitmap(false);
        for (int i = 0; i < rows.length; i++) rows[i] = new RectF();
    }

    public void setMode(boolean closeButton) {
        withClose = closeButton;
        invalidate();
    }

    private float d(float v) { return v * s; }

    private void layout() {
        W = getWidth();
        H = getHeight();
        s = W / 480f;
        if (s < 1f) s = 1f;
        fs = Math.max(1f, (float) Math.floor(s + 0.35f));
        float panelH = d(72) + Lang.COUNT * d(56) + (withClose ? d(388) : d(20));
        panelTop = (H - panelH) / 2f;
        rowTop = panelTop + d(72);
        float x0 = d(28), x1 = W - d(28);
        for (int i = 0; i < Lang.COUNT; i++) {
            float y = rowTop + i * d(56);
            rows[i].set(x0, y, x1, y + d(50));
        }
        float cy = rowTop + Lang.COUNT * d(56) + d(6);
        rClose.set(x0, cy, x1, cy + d(46));
        rLogin.set(x0, cy + d(52), x1, cy + d(98));
        rCache.set(x0, cy + d(106), x1, cy + d(152));
        rHist.set(x0, cy + d(160), x1, cy + d(206));
        rDyn.set(x0, cy + d(214), x1, cy + d(260));
        rMsg.set(x0, cy + d(268), x1, cy + d(314));
    }

    @Override
    protected void onDraw(Canvas c) {
        layout();
        c.drawColor(0xCC000000);
        c.drawRect(d(20), panelTop, W - d(20), panelTop + (rClose.bottom - panelTop) + d(12), fill(C_PANEL));
        c.drawRect(d(20), panelTop, W - d(20), panelTop + d(2), fill(C_ACC));

        PxFont.draw(c, d(36), panelTop + d(20), Lang.s(Lang.CHOOSE), C_FG, fs);

        for (int i = 0; i < Lang.COUNT; i++) {
            RectF r = rows[i];
            boolean on = (i == Lang.cur);
            if (on) c.drawRect(r, fill(C_ON));
            c.drawRect(r.left, r.bottom - d(1), r.right, r.bottom, fill(C_SEL));
            String nm = Lang.name(i);
            float tw = PxFont.width(nm, fs);
            PxFont.draw(c, r.centerX() - tw / 2f, r.centerY() - 8 * fs, nm, on ? C_ACC : C_FG, fs);
            if (on) {
                c.drawRect(r.left, r.top, r.left + d(3), r.bottom, fill(C_ACC));
            }
        }

        if (withClose) {
            boolean li = act.isLoggedIn();
            String un = li ? act.loginName() : "";
            String lb = li ? ("退出登录" + (un.length() > 0 ? "：" + un : "")) : "登录（账号 / 扫码）";
            c.drawRect(rLogin, fill(li ? C_SEL : C_ACC));
            float lw = PxFont.width(lb, fs);
            float lx = rLogin.centerX() - lw / 2f;
            if (lw > rLogin.width() - d(12)) lx = rLogin.left + d(6);
            PxFont.drawClipped(c, lx, rLogin.centerY() - 8 * fs, lb, li ? C_FG : 0xFFFFFFFF, fs, rLogin.width() - d(12));
            c.drawRect(rCache, fill(C_SEL));
            { String lb2 = "离线缓存"; float w2 = PxFont.width(lb2, fs); PxFont.draw(c, rCache.centerX() - w2 / 2f, rCache.centerY() - 8 * fs, lb2, C_FG, fs); }
            c.drawRect(rMsg, fill(C_SEL));
            { String lb2 = "消息中心"; float w2 = PxFont.width(lb2, fs); PxFont.draw(c, rMsg.centerX() - w2 / 2f, rMsg.centerY() - 8 * fs, lb2, C_FG, fs); }
            c.drawRect(rDyn, fill(C_SEL));
            { String lb2 = "关注动态"; float w2 = PxFont.width(lb2, fs); PxFont.draw(c, rDyn.centerX() - w2 / 2f, rDyn.centerY() - 8 * fs, lb2, C_FG, fs); }
            c.drawRect(rHist, fill(C_SEL));
            { String lb2 = "历史记录"; float w2 = PxFont.width(lb2, fs); PxFont.draw(c, rHist.centerX() - w2 / 2f, rHist.centerY() - 8 * fs, lb2, C_FG, fs); }
            c.drawRect(rClose, fill(C_SEL));
            float tw = PxFont.width(Lang.s(Lang.CLOSE), fs);
            PxFont.draw(c, rClose.centerX() - tw / 2f, rClose.centerY() - 8 * fs, Lang.s(Lang.CLOSE), C_FG, fs);
        }
    }

    private Paint fill(int color) {
        p.setColor(color);
        return p;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (e.getActionMasked() != MotionEvent.ACTION_UP) return true;
        float x = e.getX(), y = e.getY();
        for (int i = 0; i < Lang.COUNT; i++) {
            if (rows[i].contains(x, y)) {
                act.applyLang(i, withClose);
                return true;
            }
        }
        if (withClose && rLogin.contains(x, y)) { act.onLoginButton(); invalidate(); return true; }
        if (withClose && rCache.contains(x, y)) { act.openCache(); return true; }
        if (withClose && rHist.contains(x, y)) { act.openHistory(); return true; }
        if (withClose && rDyn.contains(x, y)) { act.openDynamic(); return true; }
        if (withClose && rMsg.contains(x, y)) { act.openMsg(); return true; }
        if (withClose && rClose.contains(x, y)) act.closeLangView();
        return true;
    }
}
