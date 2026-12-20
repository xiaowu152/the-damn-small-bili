package org.damnsmall.bili;

/** ui strings for the java control layer, mirroring gui.c/i18n.h */
public final class Lang {
    public static final int ZHCN = 0, ZHTW = 1, ZHHK = 2, EN = 3, JA = 4, KO = 5;
    public static final int COUNT = 6;

    /* keys */
    public static final int BACK = 0, PAUSE = 1, PLAY = 2, STOP = 3, PARTS = 4, CLOSE = 5,
            LOADPARTS = 6, SINGLE = 7, SETTINGS = 8, LANGUAGE = 9, CHOOSE = 10;

    public static volatile int cur = ZHCN;

    public static final String[] NAMES = {
            "简体中文", "繁體中文（台灣）", "繁體中文（香港）", "English", "日本語", "한국어"
    };

    private static final String[][] S = {
        { "返回", "暂停", "播放", "停止", "选集", "关闭", "读取分P...", "只有一集", "设置", "语言", "选择语言" },
        { "返回", "暫停", "播放", "停止", "選集", "關閉", "讀取分P...", "只有一集", "設定", "語言", "選擇語言" },
        { "返回", "暫停", "播放", "停止", "選集", "關閉", "讀取分P...", "只有一集", "設定", "語言", "選擇語言" },
        { "BACK", "PAUSE", "PLAY", "STOP", "PARTS", "CLOSE", "loading parts...", "single part", "SETTINGS", "LANGUAGE", "CHOOSE LANGUAGE" },
        { "戻る", "一時停止", "再生", "停止", "選択", "閉じる", "読み込み中...", "1件のみ", "設定", "言語", "言語を選択" },
        { "뒤로", "일시정지", "재생", "정지", "회차", "닫기", "불러오는 중...", "한 개뿐", "설정", "언어", "언어 선택" }
    };

    private Lang() {}

    public static String s(int key) {
        int l = cur;
        if (l < 0 || l >= COUNT) l = ZHCN;
        if (key < 0 || key >= S[l].length) return "";
        return S[l][key];
    }

    public static String name(int idx) {
        if (idx < 0 || idx >= COUNT) idx = ZHCN;
        return NAMES[idx];
    }
}
