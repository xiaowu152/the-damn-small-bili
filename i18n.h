/* ui strings, one row per language. keep S_NKEYS in sync with the arrays below.
 * glyphs for every character here live in font16.bin (ja/ko were merged from unifont). */
#ifndef BILI_I18N_H
#define BILI_I18N_H

enum {
	S_SEARCH, S_GO, S_ITEMS, S_NONET, S_LOADING, S_RESOLVE,
	S_CANCEL, S_TAPCANCEL, S_WAITDROP, S_PLAYFAIL, S_TAPBACK, S_SETTINGS, S_CHOOSE, S_CLOSE, S_NODEC, S_DECHINT,
	S_NKEYS
};

/* 0 zh-CN  1 zh-TW  2 zh-HK  3 en  4 ja  5 ko */
static const char *const TBL[6][S_NKEYS] = {
	{ "搜索...", "搜", "%d 个视频", "没有网络", "加载中...", "正在解析线路",
	  "正在取消", "点击任意处取消", "等待请求结束", "播放失败", "点击返回", "设置", "选择语言", "关闭", "未找到解码器", "请下载 ffmpeg.exe 并放到程序同目录" },
	{ "搜尋...", "搜", "%d 部影片", "沒有網路", "載入中...", "正在解析串流",
	  "正在取消", "點任意處取消", "等待請求結束", "播放失敗", "點擊返回", "設定", "選擇語言", "關閉", "找不到解碼器", "請下載 ffmpeg.exe 並放到程式同目錄" },
	{ "搜尋...", "搜", "%d 部影片", "沒有網絡", "載入中...", "正在解析串流",
	  "正在取消", "點任意處取消", "等待請求結束", "播放失敗", "點擊返回", "設定", "選擇語言", "關閉", "找不到解碼器", "請下載 ffmpeg.exe 並放到程式同目錄" },
	{ "search...", "GO", "%d items", "no network", "loading...", "resolving stream",
	  "cancelling", "tap anywhere to cancel", "waiting for the request to drop", "playback failed", "tap to go back", "SETTINGS", "CHOOSE LANGUAGE", "CLOSE", "no decoder found", "download ffmpeg.exe and put it next to this program" },
	{ "検索...", "検", "%d 件", "ネットワークなし", "読み込み中...", "ストリーム取得中",
	  "キャンセル中", "どこでもタップで中止", "応答待ち", "再生失敗", "タップで戻る", "設定", "言語を選択", "閉じる", "デコーダーが見つかりません", "ffmpeg.exe をダウンロードして exe と同じ場所に置いてください" },
	{ "검색...", "검", "동영상 %d개", "네트워크 없음", "불러오는 중...", "주소 확인 중",
	  "취소 중", "아무 곳이나 눌러 취소", "응답 대기 중", "재생 실패", "눌러서 돌아가기", "설정", "언어 선택", "닫기", "디코더를 찾을 수 없음", "ffmpeg.exe를 내려받아 이 exe 옆에 두세요" }
};

#endif
