package org.damnsmall.bili;

import android.content.Context;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;

/** Persistent CC subtitle cache: list + selected language + per-language body JSON. */
public final class SubCache {
    static final class Track {
        String lan = "";
        String lanDoc = "";
        String url = "";
    }

    private SubCache() {}

    private static String key(String bv, long cid) {
        return (bv == null ? "" : bv) + "_" + cid;
    }

    private static String safeLan(String lan) {
        if (lan == null || lan.length() == 0) return "und";
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < lan.length() && b.length() < 24; i++) {
            char c = lan.charAt(i);
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') b.append(c);
        }
        return b.length() == 0 ? "und" : b.toString();
    }

    private static File listFile(Context c, String bv, long cid) {
        return new File(c.getFilesDir(), key(bv, cid) + ".sublist.json");
    }

    private static File selFile(Context c, String bv, long cid) {
        return new File(c.getFilesDir(), key(bv, cid) + ".subsel");
    }

    private static File bodyFile(Context c, String bv, long cid, String lan) {
        return new File(c.getFilesDir(), key(bv, cid) + ".sub." + safeLan(lan) + ".json");
    }

    private static String readText(File f) {
        if (f == null || !f.exists() || f.length() <= 0 || f.length() > 8L * 1024 * 1024) return null;
        FileInputStream in = null;
        try {
            in = new FileInputStream(f);
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            return new String(bo.toByteArray(), "UTF-8");
        } catch (Throwable t) {
            return null;
        } finally {
            try { if (in != null) in.close(); } catch (Throwable t) { }
        }
    }

    private static void writeText(File f, String s) {
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(f);
            out.write(s.getBytes("UTF-8"));
            out.flush();
        } catch (Throwable t) {
        } finally {
            try { if (out != null) out.close(); } catch (Throwable t) { }
        }
    }

    static List<Track> loadList(Context c, String bv, long cid) {
        ArrayList<Track> out = new ArrayList<Track>();
        String js = readText(listFile(c, bv, cid));
        if (js == null) return out;
        try {
            JSONArray arr = new JSONArray(js);
            for (int i = 0; i < arr.length(); i++) {
                JSONObject o = arr.optJSONObject(i);
                if (o == null) continue;
                Track t = new Track();
                t.lan = o.optString("lan", "");
                t.lanDoc = o.optString("lan_doc", "");
                t.url = o.optString("url", "");
                if (t.lan.length() > 0 && t.url.length() > 0) out.add(t);
            }
        } catch (Throwable t) { }
        return out;
    }

    static void saveList(Context c, String bv, long cid, List<Track> ls) {
        try {
            JSONArray arr = new JSONArray();
            for (int i = 0; i < ls.size(); i++) {
                Track t = ls.get(i);
                JSONObject o = new JSONObject();
                o.put("lan", t.lan == null ? "" : t.lan);
                o.put("lan_doc", t.lanDoc == null ? "" : t.lanDoc);
                o.put("url", t.url == null ? "" : t.url);
                arr.put(o);
            }
            writeText(listFile(c, bv, cid), arr.toString());
        } catch (Throwable t) { }
    }

    static String loadBody(Context c, String bv, long cid, String lan) {
        String s = readText(bodyFile(c, bv, cid, lan));
        return (s != null && s.indexOf("\"body\"") >= 0) ? s : null;
    }

    static void saveBody(Context c, String bv, long cid, String lan, String js) {
        if (js == null || js.indexOf("\"body\"") < 0) return;
        writeText(bodyFile(c, bv, cid, lan), js);
    }

    static String getSelected(Context c, String bv, long cid) {
        String s = readText(selFile(c, bv, cid));
        return s == null ? "" : s.trim();
    }

    static void setSelected(Context c, String bv, long cid, String lan) {
        if (lan == null) lan = "";
        writeText(selFile(c, bv, cid), lan);
    }

    static int choose(List<Track> ls, String selected) {
        if (ls == null || ls.isEmpty()) return -1;
        if (selected != null && selected.length() > 0) {
            for (int i = 0; i < ls.size(); i++) if (selected.equals(ls.get(i).lan)) return i;
        }
        String[] pref = { "zh-CN", "zh-Hans", "ai-zh", "zh-Hant", "zh-TW", "zh-HK", "ai-en", "en-US", "en" };
        for (int k = 0; k < pref.length; k++) {
            for (int i = 0; i < ls.size(); i++) {
                if (pref[k].equalsIgnoreCase(ls.get(i).lan)) return i;
            }
        }
        return 0;
    }

    private static String headerFor(BiliActivity act) {
        String h = "Referer: https://www.bilibili.com/\r\n";
        try {
            String ck = act.getCookie();
            if (ck != null && ck.length() > 0) h += "Cookie: " + ck + "\r\n";
        } catch (Throwable t) { }
        return h;
    }

    /** returns null on network/API failure, empty list when the video genuinely has no subtitle */
    static List<Track> fetchList(BiliActivity act, String bv, long cid) {
        if (bv == null || bv.length() == 0 || cid <= 0) return null;
        String js = null;
        try {
            js = act.httpGetStr("https://api.bilibili.com/x/player/v2?bvid=" + bv + "&cid=" + cid, headerFor(act));
        } catch (Throwable t) { }
        if (js == null) return null;
        ArrayList<Track> out = new ArrayList<Track>();
        try {
            JSONObject o = new JSONObject(js);
            JSONObject data = o.optJSONObject("data");
            if (data == null) return null;
            JSONObject sub = data.optJSONObject("subtitle");
            JSONArray arr = sub == null ? null : sub.optJSONArray("subtitles");
            if (arr != null) {
                for (int i = 0; i < arr.length(); i++) {
                    JSONObject it = arr.optJSONObject(i);
                    if (it == null) continue;
                    String lan = it.optString("lan", "");
                    String su = it.optString("subtitle_url", "");
                    if (lan.length() == 0 || su.length() == 0) continue;
                    if (su.startsWith("//")) su = "https:" + su;
                    else if (su.startsWith("http://")) su = "https://" + su.substring(7);
                    Track t = new Track();
                    t.lan = lan;
                    t.lanDoc = it.optString("lan_doc", lan);
                    t.url = su;
                    out.add(t);
                }
            }
        } catch (Throwable t) {
            return null;
        }
        saveList(act, bv, cid, out);
        return out;
    }

    static String fetchBody(BiliActivity act, String bv, long cid, Track t) {
        if (t == null || t.url == null || t.url.length() == 0) return null;
        String cached = loadBody(act, bv, cid, t.lan);
        if (cached != null) return cached;
        String js = null;
        try {
            js = act.httpGetStr(t.url, "Referer: https://www.bilibili.com/\r\n");
        } catch (Throwable x) { }
        if (js != null && js.indexOf("\"body\"") >= 0) {
            saveBody(act, bv, cid, t.lan, js);
            return js;
        }
        return null;
    }

    /** called by the offline cache worker so cached videos carry subtitles for offline playback */
    static void prefetch(BiliActivity act, String bv, long cid) {
        try {
            List<Track> ls = fetchList(act, bv, cid);
            if (ls == null || ls.isEmpty()) return;
            String sel = getSelected(act, bv, cid);
            int idx = choose(ls, sel);
            if (idx < 0) return;
            if (sel.length() == 0) setSelected(act, bv, cid, ls.get(idx).lan);
            fetchBody(act, bv, cid, ls.get(idx));
        } catch (Throwable t) { }
    }
}