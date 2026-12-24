package org.damnsmall.bili;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import java.io.IOException;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

import android.app.NativeActivity;
import android.content.Context;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.content.SharedPreferences;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Bundle;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.webkit.CookieManager;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.TextView;
import android.os.Build;
import android.media.PlaybackParams;
import android.media.MediaExtractor;
import android.media.MediaCodec;
import android.media.MediaFormat;
import android.media.MediaMuxer;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.ByteBuffer;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;

public class BiliActivity extends NativeActivity {
    private static final String TAG = "bili";
    private static final String DEFAULT_UA = "Mozilla/5.0 (Linux; Android 4.1.2; GT-S7562C)";

    static {
        System.loadLibrary("bili");
    }

    /* native callbacks */
    private static native void nativeVideoEnded(int token);
    private static native void nativePlayError(int token, String msg);
    private static native void nativePlayPart(long cid, String title);
    private static native void nativeStopPlayback();
    private static native String nativeBvid();
    private static native long nativeCid();
    private static native String nativeTitle();
    private static native void nativeSetLang(int lang);
    private static native void nativeSetCookie(String cookie);
    private static native String nativeGetUname();
    private static native void nativeOpenCache();
    private static native void nativeOpenHistory();
    private static native void nativeOpenDynamic();
    private static native void nativeOpenMsg();
    private static native void nativeChatInput(String text);

    /* video overlay; every field guarded by mVideoLock */
    private final Object mVideoLock = new Object();
    private SurfaceView mVideoView;
    private Surface mVideoSurface;
    private boolean mVideoReady;
    private boolean mStopPlay;
    private int mPlayGen;
    private int mPlayToken;

    /* ---- playback session, read by the controls view ---- */
    static class Part {
        long cid;
        int page;
        String title;
        int dur;
    }

    private Controls mControls;
    private LangView mLangView;
    private SharedPreferences mPrefs;
    private static final String P_LANG = "lang";
    volatile MediaPlayer mPlayer, mAudio;
    volatile boolean mPaused;
    volatile boolean mLive;
    volatile float mSpeed = 1f, mVol = 1f;
    private View mLoginWrap;
    volatile OverlayView mOverlay;
    volatile String mPlayBv = "";
    volatile String mTitle = "";
    private static final Set<String> CACHE_ACTIVE = Collections.synchronizedSet(new HashSet<String>());
    volatile long mCid;
    volatile ArrayList<Part> parts;
    private String mPartsBv = "";
    private boolean mPartsLoading;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        PxFont.init(this);
        mPrefs = getSharedPreferences("bili", Context.MODE_PRIVATE);
        int saved = mPrefs.getInt(P_LANG, -1);
        if (saved >= 0 && saved < Lang.COUNT) {
            Lang.cur = saved;
            try { nativeSetLang(saved); } catch (Throwable t) { }
        } else {
            getWindow().getDecorView().postDelayed(new Runnable() {
                public void run() { showLangView(false); }
            }, 500);
        }
        Log.i(TAG, "BiliActivity onCreate");
    }

    /* ---- language ---- */

    /** first launch (false) or the settings sheet (true) */
    public void showLangView(final boolean withClose) {
        runOnUiThread(new Runnable() {
            public void run() {
                if (!PxFont.ok()) PxFont.init(BiliActivity.this);
                if (mLangView == null) {
                    mLangView = new LangView(BiliActivity.this);
                    addContentView(mLangView, new FrameLayout.LayoutParams(
                            FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
                }
                mLangView.setVisibility(View.VISIBLE);
                mLangView.setMode(withClose);
                mLangView.bringToFront();
            }
        });
    }

    /** simple native-style text dialog for private messages */
    public void showInputDialog(final String cue) {
        runOnUiThread(new Runnable() {
            public void run() {
                final android.widget.EditText et = new android.widget.EditText(BiliActivity.this);
                et.setHint(cue);
                et.setSingleLine(false);
                et.setMaxLines(4);
                new android.app.AlertDialog.Builder(BiliActivity.this)
                    .setTitle(cue)
                    .setView(et)
                    .setPositiveButton(android.R.string.ok, new android.content.DialogInterface.OnClickListener() {
                        public void onClick(android.content.DialogInterface d, int w) {
                            String s = et.getText().toString();
                            if (s.length() > 0) nativeChatInput(s);
                        }
                    })
                    .setNegativeButton(android.R.string.cancel, null)
                    .show();
            }
        });
    }

    /** called by the native header when the settings box is tapped */
    public void showSettings() {
        showLangView(true);
    }

    public void closeLangView() {
        runOnUiThread(new Runnable() {
            public void run() {
                if (mLangView != null) mLangView.setVisibility(View.GONE);
            }
        });
    }

    public void applyLang(int idx, boolean fromSettings) {
        if (idx < 0 || idx >= Lang.COUNT) idx = Lang.ZHCN;
        Lang.cur = idx;
        try { nativeSetLang(idx); } catch (Throwable t) { Log.w(TAG, "setLang: " + t); }
        if (mPrefs != null) mPrefs.edit().putInt(P_LANG, idx).apply();
        closeLangView();
        if (mControls != null) mControls.invalidate();
    }

    /* ---- called from the controls view / native ---- */

    public String currentTitle() { return mTitle == null ? "" : mTitle; }

    /* ---- account (cookie from WebView login, persisted in prefs) ---- */
    public String getCookie() {
        if (mPrefs == null) return "";
        String enc = mPrefs.getString("cookie_enc", "");
        if (enc != null && enc.length() > 0) {
            String c = CookieVault.decrypt(this, enc);
            if (c != null) return c;
        }
        String legacy = mPrefs.getString("cookie", "");
        if (legacy != null && legacy.length() > 0) {
            saveCookie(legacy);   // migrate old plaintext pref to encrypted storage
            return legacy;
        }
        return "";
    }
    public boolean isLoggedIn() { return getCookie().indexOf("SESSDATA=") >= 0; }
    public String loginName() {
        try { String u = nativeGetUname(); return u == null ? "" : u; } catch (Throwable t) { return ""; }
    }
    private void saveCookie(String c) {
        c = c == null ? "" : c;
        if (mPrefs != null) {
            if (c.length() == 0) {
                mPrefs.edit().remove("cookie_enc").remove("cookie").apply();
            } else {
                String enc = CookieVault.encrypt(this, c);
                if (enc != null && enc.length() > 0)
                    mPrefs.edit().putString("cookie_enc", enc).remove("cookie").apply();
                else
                    mPrefs.edit().putString("cookie", c).remove("cookie_enc").apply();
            }
        }
        try { nativeSetCookie(c); } catch (Throwable t) { Log.w(TAG, "setCookie: " + t); }
    }
    public void logout() { saveCookie(""); if (mLangView != null) mLangView.invalidate(); }
    public void openCache() { closeLangView(); try { nativeOpenCache(); } catch (Throwable t) { Log.w(TAG, "openCache: " + t); } }
    public void openHistory() { closeLangView(); try { nativeOpenHistory(); } catch (Throwable t) { Log.w(TAG, "openHistory: " + t); } }
    public void openDynamic() { closeLangView(); try { nativeOpenDynamic(); } catch (Throwable t) { Log.w(TAG, "openDynamic: " + t); } }
    public void openMsg() { closeLangView(); try { nativeOpenMsg(); } catch (Throwable t) { Log.w(TAG, "openMsg: " + t); } }
    public void onLoginButton() {
        if (isLoggedIn()) { logout(); return; }
        showLogin();
    }
    public void showLogin() {
        runOnUiThread(new Runnable() {
            public void run() {
                if (mLoginWrap != null) return;
                FrameLayout wrap = new FrameLayout(BiliActivity.this);
                final WebView wv = new WebView(BiliActivity.this);
                WebSettings st = wv.getSettings();
                st.setJavaScriptEnabled(true);
                st.setDomStorageEnabled(true);
                st.setUserAgentString("Mozilla/5.0 (Linux; Android 10; Mobile) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36");
                CookieManager.getInstance().setAcceptCookie(true);
                CookieManager.getInstance().setAcceptThirdPartyCookies(wv, true);
                TextView close = new TextView(BiliActivity.this);
                close.setText("关闭 / Close");
                close.setTextColor(0xFFFFFFFF);
                close.setBackgroundColor(0xCC000000);
                close.setPadding(24, 12, 24, 12);
                close.setOnClickListener(new View.OnClickListener() {
                    public void onClick(View v) { dismissLogin(); }
                });
                wv.setWebViewClient(new WebViewClient() {
                    public void onPageFinished(WebView view, String url) {
                        try {
                            String ck = CookieManager.getInstance().getCookie("https://www.bilibili.com");
                            if (ck == null || ck.indexOf("SESSDATA=") < 0) return;
                            StringBuilder sb = new StringBuilder();
                            String[] keys = { "SESSDATA", "bili_jct", "DedeUserID", "DedeUserID__ckMd5", "sid" };
                            String[] parts = ck.split(";");
                            for (int k = 0; k < keys.length; k++) {
                                for (int i = 0; i < parts.length; i++) {
                                    String seg = parts[i].trim();
                                    if (seg.startsWith(keys[k] + "=")) { if (sb.length() > 0) sb.append("; "); sb.append(seg); break; }
                                }
                            }
                            final String cookie = sb.toString();
                            runOnUiThread(new Runnable() {
                                public void run() {
                                    saveCookie(cookie);
                                    dismissLogin();
                                    if (mControls != null) mControls.invalidate();
                                }
                            });
                        } catch (Throwable t) { Log.w(TAG, "cookie: " + t); }
                    }
                });
                wrap.addView(wv, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
                FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.LEFT);
                wrap.addView(close, clp);
                mLoginWrap = wrap;
                addContentView(wrap, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
                wv.loadUrl("https://passport.bilibili.com/login");
            }
        });
    }
    private void dismissLogin() {
        if (mLoginWrap == null) return;
        ViewGroup vg = (ViewGroup) mLoginWrap.getParent();
        if (vg != null) vg.removeView(mLoginWrap);
        mLoginWrap = null;
        if (mLangView != null) { mLangView.setVisibility(View.VISIBLE); mLangView.invalidate(); }
    }

    /* ---- playback params: speed + volume ---- */
    private static final float[] SPEEDS = { 0.5f, 0.75f, 1f, 1.25f, 1.5f, 2f };
    private void applyParams(MediaPlayer p) {
        if (p == null) return;
        try { p.setVolume(mVol, mVol); } catch (Throwable t) { }
        if (!mLive) try { if (Build.VERSION.SDK_INT >= 23) { PlaybackParams pp = p.getPlaybackParams(); pp.setSpeed(mSpeed); p.setPlaybackParams(pp); } } catch (Throwable t) { }
    }
    public float cycleSpeed() {
        int idx = 2;
        for (int i = 0; i < SPEEDS.length; i++) if (Math.abs(SPEEDS[i] - mSpeed) < 0.01f) idx = i;
        idx = (idx + 1) % SPEEDS.length;
        mSpeed = SPEEDS[idx];
        applyParams(mPlayer);
        applyParams(mAudio);
        return mSpeed;
    }

    public void cycleSubtitle() {
        if (mOverlay != null) mOverlay.cycleSubtitle();
        if (mControls != null) mControls.invalidate();
    }
    public String subLabel() { return mOverlay == null ? "字幕" : mOverlay.subLabel(); }
    public boolean subOn() { return mOverlay != null && mOverlay.hasSubs() && mOverlay.subOn(); }
    public void volStep(int dir) {
        mVol = Math.max(0f, Math.min(1f, mVol + dir * 0.1f));
        try { if (mPlayer != null) mPlayer.setVolume(mVol, mVol); } catch (Throwable t) { }
        try { if (mAudio != null) mAudio.setVolume(mVol, mVol); } catch (Throwable t) { }
    }

    public long currentCid() { return mCid; }

    public int[] progress() {
        MediaPlayer p = mPlayer;
        if (p == null) return new int[] { 0, 0 };
        try {
            return new int[] { p.getCurrentPosition(), p.getDuration() };
        } catch (Throwable t) {
            return new int[] { 0, 0 };
        }
    }

    public boolean isPaused() { return mPaused; }

    public void seekTo(float k) {
        MediaPlayer p = mPlayer;
        if (p == null || mLive) return;
        try {
            int d = p.getDuration();
            if (d > 0) p.seekTo((int) (d * Math.max(0f, Math.min(1f, k))));
            if (mAudio != null) try { int ad = mAudio.getDuration(); if (ad > 0) mAudio.seekTo((int) (ad * Math.max(0f, Math.min(1f, k)))); } catch (Throwable x) {}
        } catch (Throwable t) {
            Log.w(TAG, "seek: " + t);
        }
    }

    public void togglePause() {
        MediaPlayer p = mPlayer;
        if (p == null) return;
        try {
            if (mPaused) { if (mAudio != null) try { mAudio.start(); } catch (Throwable x) {} p.start(); mPaused = false; }
            else if (p.isPlaying()) { p.pause(); mPaused = true; if (mAudio != null) try { mAudio.pause(); } catch (Throwable x) {} }
        } catch (Throwable t) {
            Log.w(TAG, "togglePause: " + t);
        }
    }

    /** 停止 / 返回：kill the player and hand the screen back to the list */
    public void hostStop() {
        stopVideo();
        if (mControls != null) mControls.setVisibility(View.GONE);
        hideOverlay(mPlayGen);
        try { nativeStopPlayback(); } catch (Throwable t) { Log.w(TAG, "hostStop: " + t); }
    }

    /** 选集：resolve another page of the same video */
    public void hostPlayPart(long cid, int page, String title) {
        mCid = cid;
        mTitle = title == null ? "" : title;
        mPaused = false;
        if (mControls != null) mControls.setVisibility(View.GONE);
        hideOverlay(mPlayGen);   /* let the native resolve screen show instead of a frozen frame */
        try { nativePlayPart(cid, mTitle); } catch (Throwable t) { Log.w(TAG, "hostPlayPart: " + t); }
    }

    /** 选集 needs the pages[] array; fetch it once per video */
    public void requestParts() {
        if (parts != null || mPartsLoading) return;
        mPartsLoading = true;
        final String bv;
        try { bv = nativeBvid(); } catch (Throwable t) { mPartsLoading = false; return; }
        if (bv == null || bv.length() == 0) { parts = new ArrayList<Part>(); mPartsLoading = false; return; }
        Thread t = new Thread(new Runnable() {
            public void run() {
                ArrayList<Part> ls = new ArrayList<Part>();
                try {
                    byte[] raw = httpGet("https://api.bilibili.com/x/web-interface/view?bvid=" + bv, "");
                    if (raw != null) parsePages(new String(raw, "UTF-8"), ls);
                } catch (Throwable e) {
                    Log.w(TAG, "parts: " + e);
                }
                parts = ls;
                mPartsLoading = false;
                runOnUiThread(new Runnable() {
                    public void run() {
                        if (mControls != null) mControls.invalidate();
                    }
                });
            }
        }, "bili-parts");
        t.start();
    }

    /** the pages[] objects come out in a fixed field order, so a linear scan is enough */
    private static void parsePages(String js, ArrayList<Part> out) {
        int i = js.indexOf("\"pages\":[");
        if (i < 0) return;
        for (int guard = 0; guard < 200; guard++) {
            int c = js.indexOf("\"cid\":", i);
            if (c < 0) return;
            Part pt = new Part();
            pt.cid = numAt(js, c + 6, -1);
            if (pt.cid <= 0) return;
            int pg = js.indexOf("\"page\":", c);
            int du = js.indexOf("\"duration\":", c);
            int pa = js.indexOf("\"part\":", c);
            int end = js.indexOf("\"cid\":", c + 6);
            if (end < 0) end = js.length();
            if (pg >= 0 && pg < end) pt.page = (int) numAt(js, pg + 7, 1);
            if (du >= 0 && du < end) pt.dur = (int) numAt(js, du + 11, 0);
            if (pa >= 0 && pa < end) pt.title = strAt(js, pa + 7);
            if (pt.title == null || pt.title.length() == 0) pt.title = "P" + pt.page;
            out.add(pt);
            i = end;
            if (i <= c) return;
        }
    }

    private static long numAt(String o, int i, long def) {
        int n = o.length();
        while (i < n && (o.charAt(i) == ' ' || o.charAt(i) == '\n' || o.charAt(i) == '\t')) i++;
        int st = i;
        long v = 0;
        while (i < n && o.charAt(i) >= '0' && o.charAt(i) <= '9') { v = v * 10 + (o.charAt(i) - '0'); i++; }
        return i > st ? v : def;
    }

    private static String strAt(String o, int i) {
        int n = o.length();
        while (i < n && o.charAt(i) == ' ') i++;
        if (i >= n || o.charAt(i) != '"') return null;
        i++;
        StringBuilder b = new StringBuilder();
        while (i < n && o.charAt(i) != '"') {
            char ch = o.charAt(i);
            if (ch == '\\' && i + 1 < n) {
                i++;
                char e = o.charAt(i);
                if (e == 'n') b.append(' ');
                else if (e == 'u' && i + 4 < n) {
                    try {
                        b.append((char) Integer.parseInt(o.substring(i + 1, i + 5), 16));
                        i += 4;
                    } catch (Throwable t) { }
                } else b.append(e);
            } else {
                b.append(ch);
            }
            i++;
        }
        return b.toString();
    }

    public boolean isTelevision() {
        try {
            Configuration c = getResources().getConfiguration();
            if ((c.uiMode & Configuration.UI_MODE_TYPE_MASK) == Configuration.UI_MODE_TYPE_TELEVISION) return true;
            PackageManager pm = getPackageManager();
            boolean leanback = pm.hasSystemFeature("android.software.leanback");
            boolean touch = pm.hasSystemFeature("android.hardware.touchscreen");
            boolean telephony = pm.hasSystemFeature("android.hardware.telephony");
            return (leanback && !touch) || (!touch && !telephony);
        } catch (Throwable t) {
            return false;
        }
    }

    public String filesDirPath() {
        try { return getFilesDir().getAbsolutePath(); } catch (Throwable t) { return "."; }
    }

    public int[] getWindowSize() {
        View d = getWindow().getDecorView();
        int w = d.getWidth(), h = d.getHeight();
        if (w <= 0 || h <= 0) {
            DisplayMetrics dm = getResources().getDisplayMetrics();
            w = dm.widthPixels;
            h = dm.heightPixels;
        }
        return new int[] { w, h };
    }

    public String httpGetStr(String url, String headers) {
        byte[] b = httpGet(url, headers);
        if (b == null) return null;
        try { return new String(b, "UTF-8"); } catch (Throwable t) { return null; }
    }

    public byte[] httpGet(String url, String headers) {
        HttpURLConnection conn = null;
        try {
            URL u = new URL(url);
            conn = (HttpURLConnection) u.openConnection();
            conn.setInstanceFollowRedirects(true);
            conn.setConnectTimeout(8000);
            conn.setReadTimeout(15000);
            conn.setRequestMethod("GET");
            conn.setRequestProperty("User-Agent", DEFAULT_UA);
            conn.setRequestProperty("Accept", "*/*");
            conn.setRequestProperty("Accept-Encoding", "identity");
            conn.setRequestProperty("Connection", "close");
            if (headers != null && headers.length() > 0) {
                String[] lines = headers.split("\r\n|\n");
                for (int i = 0; i < lines.length; i++) {
                    int c = lines[i].indexOf(':');
                    if (c > 0) {
                        String k = lines[i].substring(0, c).trim();
                        String v = lines[i].substring(c + 1).trim();
                        if (k.length() > 0) conn.setRequestProperty(k, v);
                    }
                }
            }
            int code = conn.getResponseCode();
            InputStream in = (code >= 400) ? conn.getErrorStream() : conn.getInputStream();
            if (in == null) return null;
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            in.close();
            return bo.toByteArray();
        } catch (Throwable t) {
            Log.w(TAG, "httpGet fail " + url + ": " + t);
            return null;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    public byte[] httpPost(String url, String body, String headers) {
        HttpURLConnection conn = null;
        try {
            URL u = new URL(url);
            conn = (HttpURLConnection) u.openConnection();
            conn.setInstanceFollowRedirects(true);
            conn.setConnectTimeout(8000);
            conn.setReadTimeout(15000);
            conn.setRequestMethod("POST");
            conn.setDoOutput(true);
            conn.setRequestProperty("User-Agent", DEFAULT_UA);
            conn.setRequestProperty("Accept", "application/json");
            conn.setRequestProperty("Accept-Encoding", "identity");
            conn.setRequestProperty("Connection", "close");
            conn.setRequestProperty("Content-Type", "application/x-www-form-urlencoded");
            if (headers != null && headers.length() > 0) {
                String[] lines = headers.split("\r\n|\n");
                for (int i = 0; i < lines.length; i++) {
                    int c = lines[i].indexOf(':');
                    if (c > 0) {
                        String k = lines[i].substring(0, c).trim();
                        String v = lines[i].substring(c + 1).trim();
                        if (k.length() > 0) conn.setRequestProperty(k, v);
                    }
                }
            }
            byte[] data = body == null ? new byte[0] : body.getBytes("UTF-8");
            conn.setFixedLengthStreamingMode(data.length);
            OutputStream os = conn.getOutputStream();
            os.write(data);
            os.close();
            int code = conn.getResponseCode();
            InputStream in = (code >= 400) ? conn.getErrorStream() : conn.getInputStream();
            if (in == null) return null;
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            in.close();
            return bo.toByteArray();
        } catch (Throwable t) {
            Log.w(TAG, "httpPost fail " + url + ": " + t);
            return null;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    /* ---- local playback (offline cache) ---- */
    public void playLocal(final String path, final String title, final long cid, final int token) {
        mCid = cid;
        mTitle = title == null ? "" : title;
        final String uri = Uri.fromFile(new File(path)).toString();
        Log.i(TAG, "playLocal " + uri);
        playVideo(uri, "", "", token);
    }

    private static final long CACHE_MAX_BYTES = 512L * 1024 * 1024;
    private static final int CACHE_MAX_FILES = 20;

    /** keep the cache from filling the phone: newest first, cap 20 videos / 512 MB */
    private void pruneCache(String dir, String keepBase) {
        try {
            File d = new File(dir);
            File[] all = d.listFiles();
            if (all == null) return;
            ArrayList<File> mp4s = new ArrayList<File>();
            for (int i = 0; i < all.length; i++) {
                String nm = all[i].getName();
                if (all[i].isFile() && nm.endsWith(".mp4")) mp4s.add(all[i]);
            }
            for (int i = 0; i < mp4s.size(); i++) {
                int best = i;
                for (int j = i + 1; j < mp4s.size(); j++)
                    if (mp4s.get(j).lastModified() > mp4s.get(best).lastModified()) best = j;
                File tmp = mp4s.get(i); mp4s.set(i, mp4s.get(best)); mp4s.set(best, tmp);
            }
            long total = 0;
            int kept = 0;
            for (int i = 0; i < mp4s.size(); i++) {
                File f = mp4s.get(i);
                String nm = f.getName();
                String base = nm.substring(0, nm.length() - 4);
                boolean keep = nm.startsWith(keepBase) || (kept < CACHE_MAX_FILES && total + f.length() <= CACHE_MAX_BYTES);
                if (keep) {
                    total += f.length();
                    kept++;
                    continue;
                }
                f.delete();
                new File(d, base + ".txt").delete();
                String core = base;
                int q = core.lastIndexOf("_q");
                if (q > 0) core = core.substring(0, q);
                File[] rest = d.listFiles();
                if (rest != null) {
                    String p1 = base + ".";
                    String p2 = core + ".sub";
                    for (int k = 0; k < rest.length; k++) {
                        String rn = rest[k].getName();
                        if (rn.startsWith(p1) || rn.startsWith(p2)) rest[k].delete();
                    }
                }
            }
        } catch (Throwable t) { }
    }

    /* ---- offline cache: resumable video+audio download, mux to mp4, save title + subtitles ---- */
    private void cacheInBackground(final String bv, final long cid, final String title,
                                   final String vurl, final String aurl, final String headers) {
        if (bv == null || bv.length() == 0 || cid <= 0 || vurl == null) return;
        final String dir = getFilesDir().getAbsolutePath();
        final String base = bv + "_" + cid + "_q64";
        final File out = new File(dir, base + ".mp4");
        if (out.exists() && out.length() > 50000) return;
        if (!CACHE_ACTIVE.add(base)) return;
        Thread t = new Thread(new Runnable() {
            public void run() {
                File vpart = new File(dir, base + ".v.part");
                File vdone = new File(dir, base + ".v.done");
                File apart = new File(dir, base + ".a.part");
                File adone = new File(dir, base + ".a.done");
                File tf = new File(dir, base + ".mp4.tmp");
                boolean ok = false;
                try {
                    boolean hasA = aurl != null && aurl.length() > 0;
                    if (!downloadResumable(vurl, headers, vpart, vdone)) return;
                    if (hasA) {
                        if (!downloadResumable(aurl, headers, apart, adone)) return;
                    } else {
                        apart.delete(); adone.delete();
                    }
                    if (!mux(vdone, hasA ? adone : null, tf)) return;
                    if (tf.length() > 50000) {
                        if (out.exists()) out.delete();
                        if (tf.renameTo(out)) {
                            ok = true;
                            try { FileOutputStream fo = new FileOutputStream(new File(dir, base + ".txt")); fo.write((title == null ? "" : title).getBytes("UTF-8")); fo.close(); } catch (Throwable x) { }
                            pruneCache(dir, base);
                        }
                    }
                } catch (Throwable x) {
                    Log.w(TAG, "cache: " + x);
                } finally {
                    if (ok) {
                        vpart.delete(); vdone.delete(); apart.delete(); adone.delete(); tf.delete();
                    } else {
                        tf.delete(); /* keep .part / .done so the next attempt resumes */
                    }
                    CACHE_ACTIVE.remove(base);
                }
                if (ok) {
                    try { SubCache.prefetch(BiliActivity.this, bv, cid); } catch (Throwable x) { }
                }
            }
        }, "cache-dl");
        t.setDaemon(true);
        t.start();
    }

    /** append/resume with HTTP Range; returns true only when the whole track is saved as done */
    private boolean downloadResumable(String url, String headers, File part, File done) {
        if (done.exists() && done.length() > 1000) return true;
        final int attempts = 4;
        for (int attempt = 0; attempt < attempts; attempt++) {
            HttpURLConnection conn = null;
            try {
                long have = part.exists() ? part.length() : 0;
                conn = (HttpURLConnection) new URL(url).openConnection();
                conn.setInstanceFollowRedirects(true);
                conn.setConnectTimeout(10000);
                conn.setReadTimeout(25000);
                conn.setRequestProperty("User-Agent", DEFAULT_UA);
                conn.setRequestProperty("Referer", "https://www.bilibili.com/");
                if (headers != null) {
                    String[] lines = headers.split("\r\n|\n");
                    for (int i = 0; i < lines.length; i++) {
                        int c = lines[i].indexOf(':');
                        if (c > 0) conn.setRequestProperty(lines[i].substring(0, c).trim(), lines[i].substring(c + 1).trim());
                    }
                }
                if (have > 0) conn.setRequestProperty("Range", "bytes=" + have + "-");
                conn.connect();
                int code = conn.getResponseCode();
                if (code == 416 && have > 0) {
                    part.delete();
                    continue;
                }
                if (code != 200 && code != 206) throw new IOException("http " + code);
                boolean append = (code == 206 && have > 0);
                long cl = -1;
                try {
                    String cls = conn.getHeaderField("Content-Length");
                    if (cls != null && cls.length() > 0) cl = Long.parseLong(cls.trim());
                } catch (Throwable x) { }
                InputStream in = conn.getInputStream();
                OutputStream os = new FileOutputStream(part, append);
                byte[] buf = new byte[65536];
                long got = 0;
                int n;
                while ((n = in.read(buf)) > 0) { os.write(buf, 0, n); got += n; }
                os.flush();
                os.close();
                in.close();
                if (cl >= 0 && got < cl) throw new IOException("short read " + got + "/" + cl);
                if (part.length() > 1000) {
                    if (done.exists()) done.delete();
                    if (part.renameTo(done)) return true;
                }
            } catch (Throwable t) {
                Log.w(TAG, "download try " + (attempt + 1) + "/" + attempts + ": " + t);
                if (attempt + 1 < attempts) {
                    try { Thread.sleep(1500); } catch (Throwable x) { }
                }
            } finally {
                if (conn != null) conn.disconnect();
            }
        }
        return false;
    }

    private boolean mux(File vf, File af, File out) {
        MediaExtractor ve = null, ae = null;
        MediaMuxer mux = null;
        try {
            ve = new MediaExtractor();
            ve.setDataSource(vf.getAbsolutePath());
            int vt = -1;
            for (int i = 0; i < ve.getTrackCount(); i++) {
                MediaFormat f = ve.getTrackFormat(i);
                String m = f.getString(MediaFormat.KEY_MIME);
                if (m != null && m.startsWith("video/")) { vt = i; break; }
            }
            if (vt < 0) return false;
            ve.selectTrack(vt);
            int at = -1;
            if (af != null) {
                ae = new MediaExtractor();
                ae.setDataSource(af.getAbsolutePath());
                for (int i = 0; i < ae.getTrackCount(); i++) {
                    MediaFormat f = ae.getTrackFormat(i);
                    String m = f.getString(MediaFormat.KEY_MIME);
                    if (m != null && m.startsWith("audio/")) { at = i; break; }
                }
                if (at >= 0) ae.selectTrack(at);
            }
            mux = new MediaMuxer(out.getAbsolutePath(), MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4);
            int vTrack = mux.addTrack(ve.getTrackFormat(vt));
            int aTrack = -1;
            if (ae != null && at >= 0) aTrack = mux.addTrack(ae.getTrackFormat(at));
            mux.start();
            ByteBuffer buf = ByteBuffer.allocate(2 * 1024 * 1024);
            int vSize = ve.getTrackFormat(vt).containsKey(MediaFormat.KEY_MAX_INPUT_SIZE) ? ve.getTrackFormat(vt).getInteger(MediaFormat.KEY_MAX_INPUT_SIZE) : 0;
            if (vSize > buf.capacity()) buf = ByteBuffer.allocate(vSize);
            while (true) {
                buf.clear();
                int n = ve.readSampleData(buf, 0);
                if (n < 0) break;
                MediaCodec.BufferInfo bi = new MediaCodec.BufferInfo();
                bi.offset = 0; bi.size = n; bi.presentationTimeUs = ve.getSampleTime();
                bi.flags = (ve.getSampleFlags() & MediaExtractor.SAMPLE_FLAG_SYNC) != 0 ? MediaCodec.BUFFER_FLAG_KEY_FRAME : 0;
                mux.writeSampleData(vTrack, buf, bi);
                ve.advance();
            }
            if (ae != null && at >= 0) {
                MediaFormat fmt = ae.getTrackFormat(at);
                ByteBuffer ab = buf;
                if (fmt.containsKey(MediaFormat.KEY_MAX_INPUT_SIZE)) {
                    int need = fmt.getInteger(MediaFormat.KEY_MAX_INPUT_SIZE);
                    if (need > ab.capacity()) ab = ByteBuffer.allocate(need);
                }
                while (true) {
                    ab.clear();
                    int n = ae.readSampleData(ab, 0);
                    if (n < 0) break;
                    MediaCodec.BufferInfo bi = new MediaCodec.BufferInfo();
                    bi.offset = 0; bi.size = n; bi.presentationTimeUs = ae.getSampleTime();
                    bi.flags = 0;
                    mux.writeSampleData(aTrack, ab, bi);
                    ae.advance();
                }
            }
            mux.stop();
            return out.length() > 0;
        } catch (Throwable t) {
            Log.w(TAG, "mux: " + t);
            return false;
        } finally {
            try { if (mux != null) mux.release(); } catch (Throwable t) {}
            try { if (ve != null) ve.release(); } catch (Throwable t) {}
            try { if (ae != null) ae.release(); } catch (Throwable t) {}
        }
    }

    private static Map<String, String> parseHeaders(String headers) {
        Map<String, String> m = new HashMap<String, String>();
        if (headers != null && headers.length() > 0) {
            String[] lines = headers.split("\r\n|\n");
            for (int i = 0; i < lines.length; i++) {
                int c = lines[i].indexOf(':');
                if (c > 0) {
                    String k = lines[i].substring(0, c).trim();
                    String v = lines[i].substring(c + 1).trim();
                    if (k.length() > 0) m.put(k, v);
                }
            }
        }
        return m;
    }

    /** fit the overlay to the video aspect ratio, centred, black bars around it */
    private void fitVideo(final int vw, final int vh) {
        if (vw <= 0 || vh <= 0 || mVideoView == null) return;
        final int[] win = getWindowSize();
        runOnUiThread(new Runnable() {
            public void run() {
                if (mVideoView == null) return;
                int cw = win[0], ch = win[1];
                if (cw <= 0 || ch <= 0) return;
                double k = Math.min((double) cw / vw, (double) ch / vh);
                int w = (int) (vw * k + 0.5), h = (int) (vh * k + 0.5);
                if (w < 2) w = 2;
                if (h < 2) h = 2;
                FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(w, h, Gravity.CENTER);
                mVideoView.setLayoutParams(lp);
                Log.i(TAG, "video " + vw + "x" + vh + " -> view " + w + "x" + h);
            }
        });
    }

    /** must run on the ui thread */
    private void ensureOverlay() {
        if (mVideoView == null) {
            mVideoView = new SurfaceView(this);
            mVideoView.getHolder().addCallback(new SurfaceHolder.Callback() {
                public void surfaceCreated(SurfaceHolder h) { markSurface(h.getSurface()); }
                public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) { markSurface(h.getSurface()); }
                public void surfaceDestroyed(SurfaceHolder h) {
                    /* only drop the surface reference. do NOT touch mStopPlay here:
                     * hiding the overlay at the end of one video destroys the surface
                     * asynchronously and used to cancel the next video before it began */
                    synchronized (mVideoLock) {
                        mVideoReady = false;
                        mVideoSurface = null;
                        mVideoLock.notifyAll();
                    }
                }
            });
        }
        if (mVideoView.getParent() == null) {
            ViewGroup.LayoutParams lp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT);
            addContentView(mVideoView, lp);
        }
        if (mOverlay == null) {
            mOverlay = new OverlayView(this);
            addContentView(mOverlay, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        }
        mOverlay.setVisibility(View.VISIBLE);
        if (mControls == null) {
            mControls = new Controls(this);
            addContentView(mControls, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        }
        mControls.setVisibility(View.VISIBLE);
        mControls.hideAll();
        mVideoView.setVisibility(View.VISIBLE);
        Surface cur = mVideoView.getHolder().getSurface();
        if (cur != null && cur.isValid()) markSurface(cur);
    }

    private void markSurface(Surface s) {
        if (s == null || !s.isValid()) return;
        synchronized (mVideoLock) {
            mVideoSurface = s;
            mVideoReady = true;
            mVideoLock.notifyAll();
        }
    }

    private void hideOverlay(final int gen) {
        runOnUiThread(new Runnable() {
            public void run() {
                synchronized (mVideoLock) {
                    if (gen != mPlayGen) return; /* a newer video already owns the overlay */
                }
                if (mVideoView != null) mVideoView.setVisibility(View.GONE);
                if (mOverlay != null) { mOverlay.setVisibility(View.GONE); mOverlay.clear(); }
                if (mControls != null) mControls.setVisibility(View.GONE);
            }
        });
    }

    /**
     * Called from the native glue thread. Non-blocking: shows the overlay, starts a
     * player thread, returns. nativeVideoEnded() fires once for the current session.
     */
    public void playVideo(final String videoUrl, final String headers, final String audioUrl, final int token) {
        startPlayback(videoUrl, headers, audioUrl, token, false);
    }

    public void playLive(final String videoUrl, final String headers, final String title, final int token) {
        mTitle = title == null ? "" : title;
        mPlayBv = "";
        mCid = 0;
        startPlayback(videoUrl, headers, "", token, true);
    }

    private void startPlayback(final String videoUrl, final String headers, final String audioUrl, final int token, final boolean live) {
        if (videoUrl == null || videoUrl.length() == 0) {
            nativePlayError(token, "empty stream url");
            nativeVideoEnded(token);
            return;
        }
        final int gen;
        mPlayToken = token;
        mPaused = false;
        mLive = live;
        if (!live) {
            try {
                String bv = nativeBvid();
                if (bv != null) mPlayBv = bv;
                if (bv != null && !bv.equals(mPartsBv)) { mPartsBv = bv; parts = null; }
                long nc = nativeCid();
                if (nc > 0) mCid = nc;
                if (!videoUrl.startsWith("file:")) {
                    String nt = nativeTitle();
                    if (nt != null && nt.length() > 0) mTitle = nt;
                }
            } catch (Throwable t) { }
        }
        final String fbv = mPlayBv;
        final long fcid = mCid;
        final Controls cb = mControls;
        if (cb != null) {
            runOnUiThread(new Runnable() {
                public void run() { cb.hideAll(); }
            });
        }
        synchronized (mVideoLock) {
            gen = ++mPlayGen;
            mStopPlay = false;
            mVideoSurface = null;
            mVideoReady = false;
        }
        runOnUiThread(new Runnable() {
            public void run() {
                ensureOverlay();
                if (mControls != null) mControls.setLive(live);
                if (live && mOverlay != null) {
                    mOverlay.clear();
                    mOverlay.setVisibility(View.GONE);
                } else if (mOverlay != null) {
                    mOverlay.setVisibility(View.VISIBLE);
                    mOverlay.load(fbv, fcid);
                }
            }
        });
        Thread t = new Thread(new Runnable() {
            public void run() { runPlayback(gen, videoUrl, headers, audioUrl, live); }
        }, "bili-player-" + gen);
        t.start();
    }

    public void stopVideo() {
        synchronized (mVideoLock) {
            mStopPlay = true;
            mVideoLock.notifyAll();
        }
    }

    private boolean cancelled(int gen) {
        synchronized (mVideoLock) {
            return gen != mPlayGen || mStopPlay;
        }
    }

    private void fail(int gen, String stage, String detail) {
        String msg = (detail == null || detail.length() == 0) ? stage : stage + " " + detail;
        Log.w(TAG, "play fail: " + msg);
        synchronized (mVideoLock) {
            if (gen != mPlayGen) return;
        }
        nativePlayError(mPlayToken, msg);
    }

    /** waits up to ms for a valid surface of the current generation */
    private Surface waitSurface(int gen, long ms) {
        long deadline = System.currentTimeMillis() + ms;
        while (!cancelled(gen)) {
            synchronized (mVideoLock) {
                if (mVideoReady && mVideoSurface != null && mVideoSurface.isValid()) return mVideoSurface;
            }
            SurfaceHolder h = (mVideoView == null) ? null : mVideoView.getHolder();
            if (h != null) {
                Surface s = h.getSurface();
                if (s != null && s.isValid()) {
                    markSurface(s);
                    continue;
                }
            }
            long left = deadline - System.currentTimeMillis();
            if (left <= 0) return null;
            try {
                Thread.sleep(60);
            } catch (InterruptedException ie) {
                return null;
            }
        }
        return null;
    }

    private void runPlayback(int gen, String videoUrl, String headers, String audioUrl, boolean live) {
        MediaPlayer vp = null, ap = null;
        try {
            Surface sf = waitSurface(gen, 6000);
            if (sf == null) {
                if (!cancelled(gen)) fail(gen, "surface", "none after 6s");
                return;
            }

            Map<String, String> hdr = parseHeaders(headers);
            final CountDownLatch prepared = new CountDownLatch(1);
            final int[] prepErr = { 0, 0 };

            vp = new MediaPlayer();
            vp.setAudioStreamType(AudioManager.STREAM_MUSIC);
            vp.setOnPreparedListener(new MediaPlayer.OnPreparedListener() {
                public void onPrepared(MediaPlayer mp) { prepared.countDown(); }
            });
            vp.setOnErrorListener(new MediaPlayer.OnErrorListener() {
                public boolean onError(MediaPlayer mp, int what, int extra) {
                    prepErr[0] = what;
                    prepErr[1] = extra;
                    prepared.countDown();
                    return true;
                }
            });
            vp.setDataSource(this, Uri.parse(videoUrl), hdr);
            vp.setSurface(sf);
            vp.prepareAsync();
            if (!prepared.await(15, TimeUnit.SECONDS)) {
                fail(gen, "prepare timeout", "15s, no onPrepared");
                return;
            }
            if (prepErr[0] != 0) {
                fail(gen, "prepare", "what=" + prepErr[0] + " extra=" + prepErr[1]);
                return;
            }
            if (cancelled(gen)) return;

            /* landscape video must not be stretched into the portrait screen */
            int vw = 0, vh = 0;
            try {
                vw = vp.getVideoWidth();
                vh = vp.getVideoHeight();
            } catch (Throwable t) { /* pre-16 or not decoded yet */ }
            try {
                vp.setVideoScalingMode(MediaPlayer.VIDEO_SCALING_MODE_SCALE_TO_FIT);
            } catch (Throwable t) { }
            if (vw > 0 && vh > 0) {
                fitVideo(vw, vh);
                /* resizing the SurfaceView destroys and recreates its Surface: wait for
                 * the *new* one, otherwise the first frames land on a dead buffer */
                Surface sf2 = null;
                long dl = System.currentTimeMillis() + 2000;
                while (System.currentTimeMillis() < dl && !cancelled(gen)) {
                    Surface cur = (mVideoView == null) ? null : mVideoView.getHolder().getSurface();
                    if (cur != null && cur.isValid() && cur != sf) { sf2 = cur; break; }
                    Thread.sleep(50);
                }
                if (sf2 == null) {
                    Surface any = waitSurface(gen, 800);
                    if (any != null && any != sf) sf2 = any;
                }
                if (sf2 != null) {
                    try { vp.setSurface(sf2); } catch (Throwable t) { Log.w(TAG, "re-setSurface: " + t); }
                    sf = sf2;
                }
                if (cancelled(gen)) return;
            }

            /* the dash audio track is optional: a failure must not kill the video */
            if (!live && audioUrl != null && audioUrl.length() > 0) {
                try {
                    ap = new MediaPlayer();
                    ap.setAudioStreamType(AudioManager.STREAM_MUSIC);
                    ap.setDataSource(this, Uri.parse(audioUrl), hdr);
                    ap.prepare();
                } catch (Throwable t) {
                    Log.w(TAG, "audio skipped: " + t);
                    if (ap != null) {
                        try { ap.release(); } catch (Throwable x) {}
                        ap = null;
                    }
                }
            }

            final CountDownLatch finished = new CountDownLatch(1);
            vp.setOnCompletionListener(new MediaPlayer.OnCompletionListener() {
                public void onCompletion(MediaPlayer mp) { finished.countDown(); }
            });
            vp.setOnErrorListener(new MediaPlayer.OnErrorListener() {
                public boolean onError(MediaPlayer mp, int what, int extra) {
                    Log.w(TAG, "runtime error what=" + what + " extra=" + extra);
                    finished.countDown();
                    return true;
                }
            });

            mPlayer = vp;
            mAudio = ap;
            applyParams(vp);
            applyParams(ap);
            vp.start();
            if (!live && !videoUrl.startsWith("file:")) cacheInBackground(mPlayBv, mCid, mTitle, videoUrl, audioUrl, headers);
            if (ap != null) {
                try { ap.start(); applyParams(ap); } catch (Throwable t) { Log.w(TAG, "audio start: " + t); }
            }

            /* do NOT break on !isPlaying(): right after start() it is false while
             * buffering, which is what made it show one frame and quit */
            int lastPos = -1, stall = 0;
            while (!cancelled(gen)) {
                if (finished.await(200, TimeUnit.MILLISECONDS)) break;
                if (!sf.isValid()) {
                    Surface ns = waitSurface(gen, 1500);
                    if (ns != null && ns != sf) {
                        try { vp.setSurface(ns); } catch (Throwable t) { Log.w(TAG, "re-attach: " + t); }
                        sf = ns;
                    } else {
                        Log.i(TAG, "surface gone, stop");
                        break;
                    }
                }
                if (!live) {
                    int pos;
                    try { pos = vp.getCurrentPosition(); } catch (Throwable t) { break; }
                    if (mPaused) {
                        stall = 0;
                        lastPos = pos;
                    } else if (pos == lastPos) {
                        stall += 200;
                        if (stall > 15000) {
                            fail(gen, "stalled", "no progress for 15s at " + pos + "ms");
                            break;
                        }
                    } else {
                        stall = 0;
                        lastPos = pos;
                    }
                }
            }
        } catch (Throwable t) {
            fail(gen, "MediaPlayer", t.getClass().getSimpleName() + ": " + t.getMessage());
        } finally {
            if (mPlayer == vp) mPlayer = null;
            if (ap != null) {
                try { ap.stop(); } catch (Throwable t) {}
                try { ap.release(); } catch (Throwable t) {}
            }
            if (vp != null) {
                try { vp.stop(); } catch (Throwable t) {}
                try { vp.release(); } catch (Throwable t) {}
            }
            boolean current;
            synchronized (mVideoLock) {
                current = (gen == mPlayGen);
            }
            if (current) {
                hideOverlay(gen);
                nativeVideoEnded(mPlayToken);
            }
        }
    }
}