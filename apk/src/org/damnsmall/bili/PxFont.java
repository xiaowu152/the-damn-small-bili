package org.damnsmall.bili;

import java.io.DataInputStream;
import java.io.InputStream;
import java.util.HashMap;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.RectF;
import android.util.Log;

/** the same 16x16 dot-matrix font the native ui uses (assets/font16.bin) */
public final class PxFont {
    private static final String TAG = "bili";
    private static final int NARROW = 8, CELL = 16;

    private static HashMap<Integer, byte[]> G;          /* codepoint -> 32 bytes */
    private static final HashMap<Integer, Bitmap> BM = new HashMap<Integer, Bitmap>();
    private static final Paint PAINT = new Paint();

    static {
        PAINT.setAntiAlias(false);
        PAINT.setFilterBitmap(false);   /* nearest neighbour: keep the dots square */
        PAINT.setDither(false);
    }

    private PxFont() {}

    public static synchronized boolean init(Context ctx) {
        if (G != null) return true;
        HashMap<Integer, byte[]> m = new HashMap<Integer, byte[]>();
        try {
            InputStream is = ctx.getAssets().open("font16.bin");
            DataInputStream in = new DataInputStream(new java.io.BufferedInputStream(is, 65536));
            int n = Integer.reverseBytes(in.readInt());
            if (n <= 0 || n > 40000) throw new RuntimeException("bad font count " + n);
            byte[] body = new byte[36];
            for (int i = 0; i < n; i++) {
                in.readFully(body);
                int cp = (body[0] & 0xff) | ((body[1] & 0xff) << 8) | ((body[2] & 0xff) << 16) | ((body[3] & 0xff) << 24);
                byte[] g = new byte[32];
                System.arraycopy(body, 4, g, 0, 32);
                m.put(Integer.valueOf(cp), g);
            }
            in.close();
            G = m;
            Log.i(TAG, "font loaded: " + n + " glyphs");
            return true;
        } catch (Throwable t) {
            Log.w(TAG, "font load failed: " + t);
            G = null;
            return false;
        }
    }

    public static boolean ok() { return G != null; }

    public static boolean wide(int cp) { return cp >= 0x2e80; }

    private static synchronized Bitmap glyph(int cp) {
        Integer key = Integer.valueOf(cp);
        Bitmap b = BM.get(key);
        if (b != null) return b;
        byte[] g = (G == null) ? null : G.get(key);
        if (g == null) { BM.put(key, null); return null; }
        int[] px = new int[CELL * CELL];
        for (int r = 0; r < CELL; r++) {
            int bits = ((g[r * 2] & 0xff) << 8) | (g[r * 2 + 1] & 0xff);
            for (int c = 0; c < CELL; c++)
                px[r * CELL + c] = ((bits >> (15 - c)) & 1) != 0 ? Color.WHITE : 0;
        }
        b = Bitmap.createBitmap(px, CELL, CELL, Bitmap.Config.ARGB_8888);
        BM.put(key, b);
        return b;
    }

    /** advance width in pixels for one char at scale */
    public static float adv(int cp, float sc) {
        return (wide(cp) ? 16f : 8f) * sc;
    }

    public static float width(String s, float sc) {
        if (s == null) return 0;
        float w = 0;
        for (int i = 0; i < s.length(); i++) w += adv(s.charAt(i), sc);
        return w;
    }

    /** draws baseline-less: y is the top of the 16px cell */
    public static void draw(Canvas c, float x, float y, String s, int color, float sc) {
        if (s == null) return;
        PAINT.setColorFilter(new PorterDuffColorFilter(color, PorterDuff.Mode.SRC_IN));
        PAINT.setAlpha(255);
        float cx = x;
        for (int i = 0; i < s.length(); i++) {
            int cp = s.charAt(i);
            Bitmap b = glyph(cp);
            if (b != null) {
                RectF dst = new RectF(cx, y, cx + 16 * sc, y + 16 * sc);
                c.drawBitmap(b, null, dst, PAINT);
            }
            cx += adv(cp, sc);
        }
        PAINT.setColorFilter(null);
    }

    /** single line clipped to maxw, ellipsis free: just stops early */
    public static void drawClipped(Canvas c, float x, float y, String s, int color, float sc, float maxw) {
        if (s == null) return;
        PAINT.setColorFilter(new PorterDuffColorFilter(color, PorterDuff.Mode.SRC_IN));
        PAINT.setAlpha(255);
        float cx = x;
        for (int i = 0; i < s.length(); i++) {
            int cp = s.charAt(i);
            float a = adv(cp, sc);
            if (cx + a > x + maxw) break;
            Bitmap b = glyph(cp);
            if (b != null) c.drawBitmap(b, null, new RectF(cx, y, cx + 16 * sc, y + 16 * sc), PAINT);
            cx += a;
        }
        PAINT.setColorFilter(null);
    }
}
