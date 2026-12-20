package org.damnsmall.bili;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.Inflater;

/**
 * Danmaku (scrolling comments) + CC subtitles overlay, drawn with the same
 * dot-matrix font. Data is fetched on a worker thread: comment XML (raw
 * deflate) and x/player/v2 subtitle JSON + body JSON.
 */
public class OverlayView extends View {
    static class Dm { double t; int color; String txt; }
    static class Sub { double from, to; String txt; }

    private final BiliActivity act;
    private final Paint p = new Paint();
    private volatile ArrayList<Dm> dms = new ArrayList<Dm>();
    private volatile ArrayList<Sub> subs = new ArrayList<Sub>();
    private volatile boolean dmOn = true, subOn = true;
    private volatile long gen = 0;
    private volatile int loading = 0;
    private volatile List<SubCache.Track> tracks = new ArrayList<SubCache.Track>();
    private volatile int trackIdx = -1;
    private volatile String curBv = "";
    private volatile long curCid = 0;
    private float s = 1f, fs = 1f;
    private int W, H;
    private boolean collecting;

    public OverlayView(BiliActivity a) {
        super(a);
        act = a;
        setFocusable(false);
        setClickable(false);
        p.setAntiAlias(false);
    }

    public void setDmOn(boolean on) { dmOn = on; invalidate(); }
    public void setSubOn(boolean on) { subOn = on; invalidate(); }
    public boolean dmOn() { return dmOn; }
    public boolean subOn() { return subOn; }

    public void clear() {
        gen++;
        dms = new ArrayList<Dm>();
        subs = new ArrayList<Sub>();
        tracks = new ArrayList<SubCache.Track>();
        trackIdx = -1;
        invalidate();
    }

    public boolean hasSubs() {
        List<SubCache.Track> ls = tracks;
        return ls != null && !ls.isEmpty();
    }
    public String subLabel() {
        if (!subOn) return "字幕关";
        return "字幕";
    }

    /** Controls 的“字幕”按钮：关 -> 轨道1 -> 轨道2 ... -> 关 */
    public synchronized void cycleSubtitle() {
        List<SubCache.Track> ls = tracks;
        if (ls == null || ls.isEmpty()) {
            subOn = !subOn;
            invalidate();
            return;
        }
        if (!subOn) {
            subOn = true;
            if (trackIdx < 0 || trackIdx >= ls.size()) trackIdx = 0;
        } else if (trackIdx + 1 < ls.size()) {
            trackIdx++;
        } else {
            subOn = false;
        }
        if (subOn) loadTrack(trackIdx);
        invalidate();
    }

    private void loadTrack(final int idx) {
        final List<SubCache.Track> ls = tracks;
        if (ls == null || idx < 0 || idx >= ls.size()) return;
        final SubCache.Track t = ls.get(idx);
        final long my = gen;
        SubCache.setSelected(act, curBv, curCid, t.lan);
        String body = SubCache.loadBody(act, curBv, curCid, t.lan);
        if (body != null) {
            parseSub(body);
            postInvalidate();
            return;
        }
        Thread th = new Thread(new Runnable() {
            public void run() {
                String b = SubCache.fetchBody(act, curBv, curCid, t);
                if (b != null && my == gen) {
                    parseSub(b);
                    postInvalidate();
                }
            }
        });
        th.setDaemon(true);
        th.start();
    }

    private static String unesc(String x) {
        return x.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&amp;", "&");
    }

    public void load(final String bvid, final long cid) {
        clear();
        if (cid <= 0 && (bvid == null || bvid.length() == 0)) return;
        curBv = bvid == null ? "" : bvid;
        curCid = cid;
        final long my = gen;
        loading = 1;
        Thread th = new Thread(new Runnable() {
            public void run() {
                /* 1. cached subtitle list/body first: works offline for cached videos */
                try {
                    List<SubCache.Track> cached = SubCache.loadList(act, curBv, curCid);
                    if (!cached.isEmpty() && my == gen) {
                        tracks = cached;
                        String sel = SubCache.getSelected(act, curBv, curCid);
                        int idx = SubCache.choose(cached, sel);
                        trackIdx = idx;
                        if (idx >= 0) {
                            String body = SubCache.loadBody(act, curBv, curCid, cached.get(idx).lan);
                            if (body != null && my == gen) parseSub(body);
                        }
                        postInvalidate();
                    }
                } catch (Throwable t) { }

                String hdr = "Referer: https://www.bilibili.com/\r\n";
                if (cid > 0) {
                    try {
                        byte[] raw = act.httpGet("https://comment.bilibili.com/" + cid + ".xml", hdr);
                        if (raw != null && raw.length > 0) {
                            byte[] xml = raw;
                            if (raw[0] != '<') {
                                Inflater inf = new Inflater(true);
                                inf.setInput(raw);
                                ByteArrayOutputStream bo = new ByteArrayOutputStream();
                                byte[] buf = new byte[16384];
                                while (!inf.finished()) {
                                    int n = inf.inflate(buf);
                                    if (n <= 0) break;
                                    bo.write(buf, 0, n);
                                }
                                inf.end();
                                xml = bo.toByteArray();
                            }
                            if (my == gen) parseDm(new String(xml, "UTF-8"));
                        }
                    } catch (Throwable t) { }
                }
                /* 2. online refresh: save subtitle list + selected track for offline cache */
                try {
                    List<SubCache.Track> fresh = SubCache.fetchList(act, curBv, curCid);
                    if (fresh != null && !fresh.isEmpty() && my == gen) {
                        tracks = fresh;
                        String sel = SubCache.getSelected(act, curBv, curCid);
                        int idx = SubCache.choose(fresh, sel);
                        trackIdx = idx;
                        if (idx >= 0) {
                            if (sel.length() == 0) SubCache.setSelected(act, curBv, curCid, fresh.get(idx).lan);
                            String body = SubCache.fetchBody(act, curBv, curCid, fresh.get(idx));
                            if (body != null && my == gen) parseSub(body);
                        }
                        postInvalidate();
                    }
                } catch (Throwable t) { }
                loading = 0;
                postInvalidate();
            }
        });
        th.setDaemon(true);
        th.start();
    }

    private void parseDm(String xml) {
        ArrayList<Dm> out = new ArrayList<Dm>();
        int i = 0;
        while (true) {
            int a = xml.indexOf("<d p=\"", i);
            if (a < 0) break;
            int b = xml.indexOf('"', a + 6);
            int c = xml.indexOf('>', b);
            int e = xml.indexOf("</d>", c);
            if (b < 0 || c < 0 || e < 0) break;
            i = e + 4;
            String[] f = xml.substring(a + 6, b).split(",");
            if (f.length < 4) continue;
            Dm d = new Dm();
            try { d.t = Double.parseDouble(f[0]); } catch (Throwable t) { continue; }
            try { d.color = (int) Long.parseLong(f[3]) & 0xFFFFFF; } catch (Throwable t) { d.color = 0xFFFFFF; }
            if (d.color == 0) d.color = 0xFFFFFF;
            d.txt = unesc(xml.substring(c + 1, e));
            if (d.txt.length() > 0) out.add(d);
            if (out.size() >= 4000) break;
        }
        if (out.size() > 0) dms = out;
    }

    private void parseSub(String js) {
        try {
            JSONObject o = new JSONObject(js);
            JSONArray arr = o.optJSONArray("body");
            if (arr == null) return;
            ArrayList<Sub> out = new ArrayList<Sub>();
            for (int i = 0; i < arr.length(); i++) {
                JSONObject it = arr.getJSONObject(i);
                Sub sb = new Sub();
                sb.from = it.optDouble("from", 0);
                sb.to = it.optDouble("to", 0);
                sb.txt = it.optString("content", "").replace('\n', ' ');
                if (sb.txt.length() > 0) out.add(sb);
            }
            subs = out;
        } catch (Throwable t) { }
    }

    @Override
    protected void onDraw(Canvas c) {
        W = getWidth();
        H = getHeight();
        if (W <= 0 || H <= 0) return;
        s = W / 480f;
        fs = Math.max(1f, (float) Math.floor(s + 0.35f));
        int[] pr = act.progress();
        int pos = pr[0];
        double sec = pos / 1000.0;
        boolean playing = !act.isPaused() && pos > 0;

        if (dmOn) {
            ArrayList<Dm> list = dms;
            int n = list == null ? 0 : list.size();
            for (int i = 0; i < n; i++) {
                Dm d = list.get(i);
                double el = sec - d.t;
                if (el < 0 || el > 7.0) continue;
                float tw = PxFont.width(d.txt, fs);
                float x = W - (float) (el * W / 8.0);
                if (x > W || x + tw < 0) continue;
                float y = (float) d(58 + (i % 18) * 20);
                PxFont.draw(c, x + d(1), y + d(1), d.txt, 0xFF000000, fs);
                PxFont.draw(c, x, y, d.txt, 0xFF000000 | (d.color & 0xFFFFFF), fs);
            }
        }
        if (subOn) {
            ArrayList<Sub> list = subs;
            int n = list == null ? 0 : list.size();
            for (int i = 0; i < n; i++) {
                Sub sb = list.get(i);
                if (sb.from > sec) break;
                if (sec >= sb.from && sec <= sb.to) {
                    drawSubtitle(c, sb.txt);
                    break;
                }
            }
        }
        if (playing && ((dmOn && dms.size() > 0) || (subOn && subs.size() > 0) || loading == 1)) {
            postInvalidateDelayed(50);
        }
    }

    private void drawSubtitle(Canvas c, String t) {
        if (t == null || t.length() == 0) return;
        float maxw = W - d(28);
        if (maxw < 16) return;
        ArrayList<String> lines = new ArrayList<String>();
        String rest = t.replace('\n', ' ').replace('\r', ' ');
        while (rest.length() > 0 && lines.size() < 3) {
            float w = 0;
            int i = 0;
            while (i < rest.length()) {
                char ch = rest.charAt(i);
                float a = PxFont.adv(ch, fs);
                if (w + a > maxw && i > 0) break;
                w += a;
                i++;
            }
            if (i == 0) i = 1;
            lines.add(rest.substring(0, i));
            rest = rest.substring(i);
        }
        int n = lines.size();
        if (n == 0) return;
        float lh = d(20);
        float ly = H - d(160) - (n - 1) * lh;
        c.drawRect(d(8), ly - d(4), W - d(8), ly + n * lh + d(1), pColor(0x99000000));
        for (int k = 0; k < n; k++) {
            String ln = lines.get(k);
            float tw = PxFont.width(ln, fs);
            float lx = (W - tw) / 2f;
            if (lx < d(10)) lx = d(10);
            PxFont.draw(c, lx, ly + k * lh, ln, 0xFFFFFFFF, fs);
        }
    }

    private Paint pColor(int col) {
        p.setColor(col);
        return p;
    }

    private float d(float v) { return v * s; }
}