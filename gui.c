/*
 * the-damn-small-bili — gui edition
 * one source tree, three targets: linux fb0 / android fb0 / windows gdi.
 * no chrome, no webview, no qt. just pixels.
 */
#if defined(_WIN32) || defined(_WIN64)
#define PLAT_WIN 1
#else
#define _GNU_SOURCE
#endif
#if defined(__ANDROID__)
#define PLAT_ANDROID 1
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"
#include "i18n.h"
#include "i18n_lx.h"
#include "i18n_zh.h"
#define APP_VER "gui-51"
#define APP_VER_W L"gui-51"
#define APP_DATE "2026-12-24"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <stdint.h>
#if !defined(_WIN32) && !defined(__ANDROID__)
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#ifdef PLAT_WIN
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#define NO_DSHOW_STRSAFE
#include <dshow.h>
#include <qedit.h>
#include <dvdmedia.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <wininet.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <d3d9.h>
#include <dxva2api.h>
#include <wintrust.h>
#include <softpub.h>
#include <wincrypt.h>
#include <conio.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <zlib.h>
#define POPEN _popen
#define PCLOSE _pclose
#define CURL "curl.exe"
#define FFMPEG "ffmpeg.exe"
#define msleep(x) Sleep((x) * 1000)
#define TMPJPG "tmp_t.jpg"
#define PMODE "rb"
#define DEVNULL "NUL"
#elif defined(PLAT_ANDROID)
#include <unistd.h>
#include <errno.h>
#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/input.h>
#include <android_native_app_glue.h>
#include <pthread.h>
#include <sys/stat.h>
#include <dirent.h>
#define POPEN popen
#define PCLOSE pclose
#define CURL "curl"
#define FFMPEG "ffmpeg"
#define msleep(x) usleep((x) * 1000)
#define TMPJPG "/data/local/tmp/.t.jpg"
#define PMODE "r"
#define DEVNULL "/dev/null"
#else
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#define POPEN popen
#define PCLOSE pclose
#define CURL "curl"
#define FFMPEG "ffmpeg"
#define msleep(x) sleep(x)
#define TMPJPG "/tmp/.t.jpg"
#define PMODE "r"
#define DEVNULL "/dev/null"
#endif
/* unifont 16x16: [u32 n][ (u32 cp, 32 bytes) ... ] */
static unsigned char *FONT; static unsigned FONTN;

static int font_load(const char *p)
{
	FILE *f = fopen(p, "rb"); unsigned char *b; unsigned n; long sz;
	if (!f) return -1;
	if (fread(&n, 4, 1, f) != 1) { fclose(f); return -1; }
	fseek(f, 0, SEEK_END); sz = ftell(f) - 4; fseek(f, 4, SEEK_SET);
	b = malloc((size_t)sz);
	if (!b) { fclose(f); return -1; }
	if (fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return -1; }
	fclose(f); FONT = b; FONTN = n;
	fprintf(stderr, "font: %u glyphs from %s\n", n, p);
	return 0;
}

#ifdef BILI_EMBED_FONT
/* font16.bin 用 objcopy -I binary 链接进可执行文件，单文件也能跑
 * PE(mingw) 的 C 符号会自动加下划线，ELF(arm/aarch64) 原样，所以分两种情况声明 */
#ifdef _WIN32
extern const unsigned char binary_font16_bin_start[];
#define FONT16_BLOB binary_font16_bin_start
#else
extern const unsigned char _binary_font16_bin_start[];
#define FONT16_BLOB _binary_font16_bin_start
#endif
static int font_load_embedded(void)
{
	const unsigned char *b = FONT16_BLOB;
	unsigned n = *(const unsigned *)b;
	if (!n) return -1;
	FONT = (unsigned char *)(b + 4);
	FONTN = n;
	return 0;
}
#endif

#ifdef BILI_EMBED_FFMPEG
#ifdef PLAT_WIN
/* ffmpeg.exe (upx packed so it fits) is linked in as a binary blob. on start it
 * is dropped into %TEMP%\dmsbili\ and that dir is prepended to PATH, so the
 * plain "ffmpeg.exe" in the popen commands below just works. no install, no
 * bundled folder, no user action. */
extern const unsigned char binary_ffmpeg_bin_start[];
extern const unsigned char binary_ffmpeg_bin_end[];
static int ffmpeg_unpack(void)
{
	char dir[MAX_PATH], path[MAX_PATH];
	static char oldp[32768], newp[32768];
	DWORD n, pl;
	FILE *f;
	size_t sz = (size_t)(binary_ffmpeg_bin_end - binary_ffmpeg_bin_start);

	n = GetTempPathA(sizeof(dir) - 16, dir);
	if (n == 0 || n >= sizeof(dir) - 16) return -1;
	snprintf(dir + n, sizeof(dir) - n, "dmsbili");
	CreateDirectoryA(dir, NULL);
	snprintf(path, sizeof(path), "%s\\ffmpeg.exe", dir);

	f = fopen(path, "rb");
	if (f) {
		long have;
		fseek(f, 0, SEEK_END); have = ftell(f); fclose(f);
		if ((size_t)have == sz) {
			SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY);   /* gone next boot, rewritten cleanly */
			goto on_path;
		}
	}
	SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
	f = fopen(path, "wb");
	if (!f) return -1;
	if (fwrite(binary_ffmpeg_bin_start, 1, sz, f) != sz) { fclose(f); remove(path); return -1; }
	fclose(f);
	SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY);
on_path:
	pl = GetEnvironmentVariableA("PATH", oldp, sizeof(oldp));
	if (pl == 0 || pl >= sizeof(oldp)) oldp[0] = 0;
	snprintf(newp, sizeof(newp), "\"%s\";%s", dir, oldp[0] ? oldp : "");
	SetEnvironmentVariableA("PATH", newp);
	return 0;
}
#endif
#endif

static const unsigned char *glyph(unsigned cp)
{
	unsigned lo = 0, hi = FONTN;
	if (!FONT) return NULL;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		unsigned ecp = *(const unsigned *)(FONT + (size_t)mid * 36);
		if (ecp < cp) lo = mid + 1; else hi = mid;
	}
	if (lo < FONTN && *(const unsigned *)(FONT + (size_t)lo * 36) == cp) return FONT + (size_t)lo * 36 + 4;
	return NULL;
}

static unsigned u8next(const char **s)
{
	unsigned c = (unsigned char)*(*s)++;
	if (c < 0x80) return c;
	if ((c & 0xe0) == 0xc0 && **s) { unsigned c1 = (unsigned char)*(*s)++; return ((c & 0x1f) << 6) | (c1 & 0x3f); }
	if ((c & 0xf0) == 0xe0 && (*s)[0] && (*s)[1]) { unsigned c1 = (unsigned char)*(*s)++; unsigned c2 = (unsigned char)*(*s)++; return ((c & 0x0f) << 12) | ((c1 & 0x3f) << 6) | (c2 & 0x3f); }
	return '?';
}

#define UA_M "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
#define UA_D "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
#define REF  "https://www.bilibili.com/"

#define C_BG    0x0e1116
#define C_CARD  0x1a2028
#define C_FG    0xe8e8e8
#define C_DIM   0x8a939e
#define C_ACC   0x00a1d6
#define C_TOP   0x141a22
#define C_SEL   0x27323f
#define C_KEY   0x232b35
#define C_KEYDN 0x00a1d6
#define C_PBAR  0x1b2530

static unsigned char *FB;
static int FBW, FBH, FBPP = 32, FBLN;
static char g_sub_lines[4][300];
static int g_sub_line_n, g_sub_y[4];
static volatile int g_sub_active;
#ifdef PLAT_WIN
static void win_draw_subs(HDC dc, int ox, int oy, int dw, int dh);
#endif
static int g_quit;
static int g_upd_back;

static void set_surface(unsigned char *mem, int w, int h)
{ FB = mem; FBW = w; FBH = h; FBPP = 32; FBLN = w * 4; }

enum { ST_LIST, ST_KBD, ST_LOADING, ST_PLAY, ST_LOGIN, ST_VERIFY, ST_DETAIL, ST_COMMENTS, ST_CACHE, ST_HISTORY, ST_PAGES, ST_FOLLOW, ST_DYNAMIC, ST_MSG, ST_CHAT, ST_MINE, ST_FAV, ST_USER, ST_WATCH, ST_UPDATE, ST_DL, ST_REGION, ST_PGC_HOME, ST_PGC_DETAIL, ST_ART_LIST, ST_ART_VIEW, ST_DYN_DETAIL, ST_DYN_POST };
#define BOTH 48    /* bottom taskbar height */
static void users_open(long long mid, const char *name, int from);
static int mine_wide(void);
static int g_up_x, g_up_y, g_up_w, g_up_h, g_dt_from_user, g_us_from, g_us_gen;
static int g_fav_sel, g_fav_scroll, g_fav_loading;
static char g_fav_msg[140];
static int g_qn = 64;                      /* preferred quality: 16/32/64/80/112/120 */
static const double SPEEDS[6] = { 0.5, 0.75, 1.0, 1.25, 1.5, 2.0 };
static int g_speed_idx = 2;                 /* legacy index, unused */
static double g_speed = 1.0;               /* 1.0 .. 200.0 free speed */
static int g_spd_typing; static char g_spd_buf[12];
static volatile int g_spd_changed;
static int g_spd_unlock;                  /* 0 = capped at 2x, 1 = up to 200x (settings toggle) */
static int g_dl_qn = 64;                  /* download-only quality, independent of playback g_qn */
static volatile int g_dl_conc = 2;         /* concurrent download workers: 1/2/4 */
static int g_ply_actual_qn;               /* quality actually returned by playurl for the current stream */
static int g_dm_typing; static char g_dm_toast[120]; static volatile int g_dm_redraw; static volatile long long g_ply_cur_ms;
static void dm_submit(void); static void dm_cancel(void); static void dm_place(void); static void dm_focus(void);
#ifndef PLAT_WIN
static void dm_place(void) {} static void dm_focus(void) {} static void dm_cancel(void) {} static void dm_submit(void) {}
#endif
static double spd_max(void);
static volatile int g_spd_redraw;
static int g_volume = 100;                  /* 0..100 */
static int g_dm_show = 1;                   /* danmaku on/off */
static int g_hw_decode = 1;                 /* 1 = MF DXVA hardware decode, 0 = software decode */
static int g_home_hot;                     /* 0 start on recommend, 1 start on hot */
static int g_ply_local;                     /* currently playing a cached local file */
static long long g_resume_ms;               /* pending resume position for next Windows playback start */
static long long g_prog_last_write_sec;     /* throttle periodic resume progress writes */
static char g_ply_title[140];              /* current video title for the player overlay */
static int state;
static int g_page_mode;
/* language + play session state is shared by every backend */
static volatile int g_lang;    /* 0 zh-CN 1 zh-TW 2 zh-HK 3 en 4 ja 5 ko */
#define TR(k) (TBL[g_lang][(k)])
/* UI string picker: zh-CN/TW/HK -> zh; en -> en; ja/ko -> table lookup (fallback en) */
static const char *LX(const char *zh, const char *en)
{
	int i;
	if (g_lang == 0) return zh;
	if (g_lang == 1 || g_lang == 2) {
		for (i = 0; i < (int)(sizeof ZHT / sizeof ZHT[0]); i++) {
			if (!strcmp(ZHT[i].s, zh)) return g_lang == 1 ? ZHT[i].tw : ZHT[i].hk;
		}
		return zh;
	}
	if (g_lang == 3) return en;
	for (i = 0; i < (int)(sizeof LXT / sizeof LXT[0]); i++) {
		if (!strcmp(LXT[i].en, en)) return g_lang == 4 ? LXT[i].ja : LXT[i].ko;
	}
	return en;
}
static char g_cur_bvid[24];    /* video the play screen belongs to */
static long long g_cur_cid;    /* page being played, 0 = unknown (cid can exceed 32 bit!) */
static long long g_rv_cid;     /* page the resolver should fetch, 0 = ask view */
#ifndef PLAT_ANDROID
/* desktop: the language sheet lives in c (android uses the java LangView) */
static int g_lang_sheet, g_lang_close, g_about_sheet, g_dl_sheet;
static void open_lang_sheet(int with_close);
static void lang_save(int v);
static void j_open_settings(void) { open_lang_sheet(1); }
#endif
static void history_open(void);
static const char *qn_label(int q);
static void follow_open(void);
static void follow_open_user(long long mid, int mode, int back_state);
static void watch_open(void);
static void watch_load(void);
static void shist_load(void);
static void update_check(void);
static void draw_update(void);
static int update_tap(int sx, int sy);
static void follow_load(void);
static void dyn_open(void);
static void msg_open(void);
static void cache_scan(void);
static void dl_init(void);
static void dl_add_current(void);
static void dl_kick(void);
static void draw_tasks(void);
static void dl_tap(int sx, int sy);
#ifdef PLAT_WIN
static void sub_cycle(void);
static void sub_prefetch(const char *bv, long long cid);
static void sub_forget_from_mp4(const char *mp4);
static void sub_label(char *out, size_t n);
static int sub_on(void);
#endif
static void do_live_list(void);
static void do_live_search(void);
static void live_open(int idx);
static char *live_playurl_fetch(long long roomid, int hls);
static void live_dm_stop(void);
#if !defined(PLAT_WIN) && !defined(PLAT_ANDROID)
static void live_open(int idx) { (void)idx; }
#endif
static char g_play_diag[900];
static void play_cached(int i);
static void mine_open(void);
static void draw_mine(void);
static void mine_tap(int sx, int sy);
static void mine_back(void);
static int g_mine_from;
static void acct_do(int kind);
static void clip_set(const char *utf8);
static long long g_my_mid;
static long long g_play_cid;
static int g_item_menu;
static void history_add(const char *bvid, const char *title, const char *owner, const char *pic);
static int utf8_snip(const char *src, char *dst, int maxn);
static int cm_sub;
static void cm_close_sub(void);
static void cin_insert_utf8(const char *s);
static char *api_post_web(const char *url, const char *body);
static char *api_post_vc(const char *url, const char *body);
static void chat_send_text(const char *txt);
static void im_fetch_sessions(void);
static void im_back_to_sessions(void);
static void csrf_get(char *o, size_t n);
static void tap(int sx, int sy);
static void ui_swipe(int dy);
static char query[64];
static int qlen;
static int g_pw_mode, g_pw_focus, g_pw_busy;      /* login tab: 0 QR, 1 account+password, 2 SMS code */
static char g_sms_tel[128], g_sms_code[64], g_sms_tok[80], g_sms_gt[80], g_sms_ch[100], g_sms_key[100], g_sms_msg[220];
static int g_sms_focus, g_sms_wait;
static int g_ed_ok;
static int g_sms_cd, g_sms_cd_t, g_sms_cd_shown;
static void sms_request(void);
static void sms_submit(void);
static void sms_key_char(unsigned c);
static int sms_tick(void);
static char g_pw_user[80], g_pw_pass[80], g_pw_msg[160];
static char g_verify_msg[260], g_verify_tmp[100], g_verify_req[100], g_verify_key[100], g_verify_status[180], g_verify_code[16];
static int g_verify_clen, g_verify_mode;   /* 0 = SMS code verify, 1 = server demands geetest before login */
static char g_verify_url[900];             /* geetest h5 verify url from -105 data.url */
static char g_verify_payload[1200];        /* query captured from the IE verify window */
static volatile int g_verify_got, g_verify_closed;
static volatile int g_sms_done, g_sms_ui_dirty;
static char g_sms_ack[400];
static int g_verify_ie_open;
#ifdef PLAT_WIN
static int g_px_port;
static int px_start(const char *vurl);
static int verify_open_ie(void);
#endif
static void do_search(void);
static void do_ranking(void);
static void do_related(const char *bvid);
static void reg_open(void);
static void do_region(int rid, const char *name);
static void pgc_open_home(void);
static void do_pgc_list(int stype, const char *name);
static void pgc_open_season(long long sid);
static void play_pgc_ep(int i);
static void login_form_geo(int *fx, int *fw);
static void cin_place(void);
static void cin_hide(void);
static void cin_submit(void);
static void cin_focus(void);
static void cin_set_cue(void);
#ifndef PLAT_WIN
static void cin_place(void) {}
static void cin_hide(void) {}
static void cin_submit(void) {}
static void cin_focus(void) {}
static void cin_set_cue(void) {}
static void cin_insert_utf8(const char *s) { (void)s; }
#endif

static void login_form_geo(int *fx, int *fw)
{
	/* phone: full width with 16px margins; desktop 16:9: a 560px centered column */
	if (FBW > 600) { *fw = 560; *fx = (FBW - 560) / 2; }
	else { *fx = 16; *fw = FBW - 32; }
}

static void render(void);
static void pw_submit(void);
static void pw_key_char(unsigned c);
static void login_edits_sync(void);
static void login_edits_place(void);
static void login_edits_hide(void);
static void sed_place(void);
static void sed_sync_to_query(void);
static void sed_set_from_query(void);
static void sed_focus(void);
static void do_search(void);
static int mine_x(void);
static int settings_x(void);
#if !defined(PLAT_WIN)
static int g_sed_ok;
static void login_edits_sync(void) {}
static void login_edits_place(void) {}
static void login_edits_hide(void) {}
static void sed_place(void) {}
static void sed_sync_to_query(void) {}
static void sed_set_from_query(void) {}
static void sed_focus(void) {}
#endif
static void verify_send(void);
static void verify_submit(void);
static void verify_key_char(unsigned c);
static void q_put_utf16(unsigned c);
static void q_back(void);
static void login_load_cookie(void);
static void login_check_nav(void);
#ifndef PLAT_ANDROID
static void login_begin(void);
static int g_login_status;
static void login_save_cookie(void);
#endif
static void lay_invalidate(void);
static double nowsec(void);
static char *play_urls(const char *bvid, long long cid_want, char **aurl_out);
static char *pgc_play_urls(long long ep_id, const char *bvid, long long cid, char **aurl_out);
static void art_open_list(void);
static void art_open_view(long long id);
static void dyn_publish_text(const char *text);
static int g_art_view_back;
static void show_loading(const char *msg);

#if !defined(PLAT_WIN) && !defined(PLAT_ANDROID)
/* ---------------- fb0 backend (linux fbdev) ---------------- */
static int fb_fd = -1, hw_w = 480, hw_h = 800, hw_bpp = 32, hw_ln = 1920;
static unsigned char *fb_map;

static int bak_open(void)
{
	/* 16:9 on desktop, the android/phone layout stays 480x800 portrait */
	const char *paths[] = { "/dev/fb0", "/dev/graphics/fb0", "/dev/fb", NULL };
	struct fb_var_screeninfo vi; struct fb_fix_screeninfo fi; int i;
	for (i = 0; paths[i]; i++) {
		fb_fd = open(paths[i], O_RDWR);
		if (fb_fd < 0) continue;
		if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &vi) < 0 || ioctl(fb_fd, FBIOGET_FSCREENINFO, &fi) < 0) { close(fb_fd); fb_fd = -1; continue; }
		fb_map = mmap(NULL, (size_t)fi.line_length * vi.yres_virtual, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
		if (fb_map == MAP_FAILED) { close(fb_fd); fb_fd = -1; continue; }
		hw_w = vi.xres; hw_h = vi.yres; hw_bpp = vi.bits_per_pixel; hw_ln = fi.line_length;
		set_surface(calloc((size_t)hw_w * hw_h * 4, 1), hw_w, hw_h);
		fprintf(stderr, "fb %s %dx%d %dbpp\n", paths[i], hw_w, hw_h, hw_bpp);
		return 0;
	}
	return -1;
}

static void bak_present(void)
{
	int y; unsigned x;
	if (!FB || !fb_map) return;
	for (y = 0; y < FBH; y++) {
		unsigned *s = (unsigned *)(FB + (size_t)y * FBLN);
		unsigned char *d = fb_map + (size_t)y * hw_ln;
		if (hw_bpp == 32) memcpy(d, s, (size_t)FBW * 4);
		else if (hw_bpp == 16)
			for (x = 0; x < (unsigned)FBW; x++) {
				unsigned v = s[x];
				((unsigned short *)d)[x] = (unsigned short)(((((v >> 16) & 255) >> 3) << 11) | ((((v >> 8) & 255) >> 2) << 5) | (((v & 255)) >> 3));
			}
	}
}

#elif defined(PLAT_ANDROID)
/* ---------------- android backend: ANativeWindow (480x800 buffer, system scales) ---------------- */
static struct android_app *g_app;
static ANativeWindow *g_awin;
static int g_win_w, g_win_h; /* decor px, fetched from java; 0 = not yet known */
static volatile int g_dirty = 1;
static int g_down, g_starty;
static volatile int g_video_ended;
static int g_lasty, g_moved;
/* ---- stream resolve runs on a worker thread so the ui keeps drawing ---- */
static pthread_mutex_t rv_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_t rv_th;
static volatile int rv_state;   /* 0 idle, 1 running, 2 finished */
static volatile int rv_cancel;  /* user tapped cancel */
static volatile int rv_live_mode;
static volatile long long rv_live_roomid;
static volatile int g_playing;  /* mediaplayer owns the screen */
static char *rv_vurl, *rv_aurl;
static char rv_bvid[20];
static char rv_title[130];
static char g_play_err[200];
static volatile int g_token_seq, g_my_token;
static volatile int g_play_err_t;   /* seconds since epoch when the error appeared, 0 = none */
static double g_last_input;
static int g_tv_cursor, g_tv_cx, g_tv_cy;
static void fill(int x, int y, int w, int h, unsigned long c);
static void j_stop_video(void);
static int j_window_size(int *w, int *h);
static void j_open_settings(void);

static void bak_present(void)
{
	ANativeWindow_Buffer b;
	int y, x, w, h;
	if (!g_awin || !FB) return;
	if (ANativeWindow_lock(g_awin, &b, NULL) != 0) return;
	w = FBW < b.width ? FBW : b.width;
	h = FBH < b.height ? FBH : b.height;
	if (b.format == WINDOW_FORMAT_RGB_565) {
		uint16_t *d0 = (uint16_t *)b.bits;
		for (y = 0; y < h; y++) {
			const uint32_t *s = (const uint32_t *)(FB + (size_t)y * FBLN);
			uint16_t *d = d0 + (size_t)y * b.stride;
			for (x = 0; x < w; x++) {
				uint32_t v = s[x];
				d[x] = (uint16_t)(((v >> 8) & 0xf800u) | ((v >> 5) & 0x07e0u) | ((v >> 3) & 0x001fu));
			}
		}
	} else {
		uint32_t *d0 = (uint32_t *)b.bits;
		for (y = 0; y < h; y++) {
			const uint32_t *s = (const uint32_t *)(FB + (size_t)y * FBLN);
			uint32_t *d = d0 + (size_t)y * b.stride;
			for (x = 0; x < w; x++) {
				uint32_t v = s[x];
				d[x] = ((v & 0xffu) << 16) | (v & 0xff00u) | ((v >> 16) & 0xffu) | 0xff000000u;
			}
		}
	}
	ANativeWindow_unlockAndPost(g_awin);
}

static void tv_cursor_draw(void)
{
	int x = g_tv_cx, y = g_tv_cy, i;
	if (!g_tv_cursor) return;
	if (x < 0) x = 0; if (x >= FBW) x = FBW - 1;
	if (y < 0) y = 0; if (y >= FBH) y = FBH - 1;
	/* crosshair with dark outline so it stays visible on both dark/light UI */
	for (i = -10; i <= 10; i++) {
		int xx = x + i, yy = y + i;
		if (xx >= 0 && xx < FBW) { fill(xx, y - 1, 1, 3, 0x000000); fill(xx, y, 1, 1, 0xffffff); }
		if (yy >= 0 && yy < FBH) { fill(x - 1, yy, 3, 1, 0x000000); fill(x, yy, 1, 1, 0xffffff); }
	}
	fill(x - 2, y - 2, 5, 5, 0x000000);
	fill(x - 1, y - 1, 3, 3, 0x00a1d6);
}

static int32_t android_input(struct android_app *app, AInputEvent *ev)
{
	int32_t t = AInputEvent_getType(ev);
	(void)app;
	g_last_input = nowsec();
	if (t == AINPUT_EVENT_TYPE_MOTION) {
		int32_t act = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK;
		int x, y;
		if (g_win_w <= 0 || g_win_h <= 0) j_window_size(&g_win_w, &g_win_h);
		x = (int)(AMotionEvent_getX(ev, 0) * FBW / (g_win_w > 0 ? g_win_w : FBW));
		y = (int)(AMotionEvent_getY(ev, 0) * FBH / (g_win_h > 0 ? g_win_h : FBH));
		if (act == AMOTION_EVENT_ACTION_DOWN) {
			g_down = 1; g_starty = y; g_lasty = y; g_moved = 0;
		} else if (act == AMOTION_EVENT_ACTION_MOVE) {
			/* finger follows the list 1:1, every move event is a frame */
			if (g_down && (state == ST_LIST || state == ST_COMMENTS || state == ST_HISTORY || state == ST_PAGES || state == ST_FOLLOW || state == ST_PGC_DETAIL || state == ST_ART_LIST || state == ST_ART_VIEW || state == ST_DYN_DETAIL || state == ST_MSG || state == ST_CHAT)) {
				int d = y - g_lasty;
				if (d) {
					ui_swipe(d);
					g_lasty = y;
					if (abs(y - g_starty) > 12) g_moved = 1;
					g_dirty = 1;
				}
			}
		} else if (act == AMOTION_EVENT_ACTION_UP || act == AMOTION_EVENT_ACTION_CANCEL) {
			if (g_down) {
				g_down = 0;
				if (state == ST_PLAY) {
					if (rv_state == 1) rv_cancel = 1;      /* drop the pending resolve */
					else { j_stop_video(); g_playing = 0; state = ST_LIST; }
				}
				else if ((state == ST_LIST || state == ST_COMMENTS || state == ST_HISTORY || state == ST_PAGES || state == ST_FOLLOW || state == ST_PGC_DETAIL || state == ST_ART_LIST || state == ST_ART_VIEW || state == ST_DYN_DETAIL || state == ST_MSG || state == ST_CHAT) && (g_moved || abs(y - g_starty) > 12)) { /* already scrolled */ }
				else tap(x, y);
				g_dirty = 1;
			}
		}
		return 1;
	}
	if (t == AINPUT_EVENT_TYPE_KEY) {
		int kc = AKeyEvent_getKeyCode(ev);
		int act = AKeyEvent_getAction(ev);
		if (act == AKEY_EVENT_ACTION_DOWN) {
			int sx = FBW / 22, sy = FBH / 22;
			if (sx < 16) sx = 16;
			if (sy < 16) sy = 16;
			if (!g_tv_cursor && (kc == AKEYCODE_DPAD_UP || kc == AKEYCODE_DPAD_DOWN || kc == AKEYCODE_DPAD_LEFT || kc == AKEYCODE_DPAD_RIGHT || kc == AKEYCODE_DPAD_CENTER || kc == AKEYCODE_ENTER)) {
				g_tv_cursor = 1;
				g_tv_cx = FBW / 2;
				g_tv_cy = FBH / 2;
			}
			if (kc == AKEYCODE_DPAD_LEFT) { g_tv_cx -= sx; g_dirty = 1; }
			else if (kc == AKEYCODE_DPAD_RIGHT) { g_tv_cx += sx; g_dirty = 1; }
			else if (kc == AKEYCODE_DPAD_UP) { g_tv_cy -= sy; g_dirty = 1; }
			else if (kc == AKEYCODE_DPAD_DOWN) { g_tv_cy += sy; g_dirty = 1; }
			else if (kc == AKEYCODE_CHANNEL_UP || kc == AKEYCODE_PAGE_UP) { ui_swipe(-180); g_dirty = 1; return 1; }
			else if (kc == AKEYCODE_CHANNEL_DOWN || kc == AKEYCODE_PAGE_DOWN) { ui_swipe(180); g_dirty = 1; return 1; }
			else if (kc == AKEYCODE_DPAD_CENTER || kc == AKEYCODE_ENTER || kc == AKEYCODE_NUMPAD_ENTER) {
				if (g_tv_cursor) { tap(g_tv_cx, g_tv_cy); g_dirty = 1; }
				return 1;
			}
			if (kc == AKEYCODE_DPAD_LEFT || kc == AKEYCODE_DPAD_RIGHT || kc == AKEYCODE_DPAD_UP || kc == AKEYCODE_DPAD_DOWN) {
				if (g_tv_cx < 0) g_tv_cx = 0; if (g_tv_cx >= FBW) g_tv_cx = FBW - 1;
				if (g_tv_cy < 0) g_tv_cy = 0; if (g_tv_cy >= FBH) g_tv_cy = FBH - 1;
				return 1;
			}
		}
		if (kc == AKEYCODE_BACK) {
			if (state == ST_KBD) state = ST_LIST;
			else if (state == ST_PLAY) {
				if (rv_state == 1) rv_cancel = 1;
				else { j_stop_video(); g_playing = 0; state = ST_LIST; }
			}
			else if (state == ST_REGION) state = ST_LIST;
			else if (state == ST_ART_LIST) state = ST_LIST;
			else if (state == ST_ART_VIEW) state = g_art_view_back ? g_art_view_back : ST_ART_LIST;
			else if (state == ST_DYN_DETAIL) state = ST_DYNAMIC;
			else if (state == ST_DYN_POST) { cin_hide(); state = ST_DYNAMIC; }
			else if (state == ST_CHAT) { cin_hide(); im_back_to_sessions(); }
			else if (state == ST_PGC_HOME || state == ST_PGC_DETAIL) state = ST_LIST;
			else if (state == ST_LIST && g_page_mode == 8) state = ST_REGION;
			else if (state == ST_LIST && g_page_mode == 9) state = ST_PGC_HOME;
			else if (state == ST_LIST && g_item_menu >= 0) g_item_menu = -1;
			else if (state == ST_PAGES) state = ST_DETAIL;
			else if (state == ST_COMMENTS) { if (cm_sub) cm_close_sub(); else state = ST_DETAIL; }
			else if (state == ST_DETAIL) state = ST_LIST;
			else if (state == ST_FAV) { if (g_fav_sel >= 0) { g_fav_sel = -1; g_fav_msg[0] = 0; } else mine_back(); }
			else if (state == ST_DL) { state = ST_CACHE; cache_scan(); }
			else if (state == ST_CACHE || state == ST_HISTORY || state == ST_FOLLOW || state == ST_DYNAMIC || state == ST_MSG) { mine_back(); }
			else if (state == ST_MINE) state = ST_LIST;
			else g_quit = 1;
			g_dirty = 1;
			return 1;
		}
	}
	return 0;
}

#else
/* ---------------- win32 gdi backend ---------------- */
static HDC g_memdc; static HBITMAP g_dib; static HWND g_wnd;
static HWND g_ed[4]; static int g_ed_vis[4];
static HWND g_sed; static int g_sed_vis; static HFONT g_sed_font; static int g_sed_fh;
static HWND g_cin; static int g_cin_vis; static HFONT g_cin_font; static int g_cin_fh;
static HWND g_den; static int g_den_vis; static HFONT g_den_font; static int g_den_fh;
static HFONT g_ed_font;
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif
 static int g_ed_fh; static HBRUSH g_ed_brush;
static WNDPROC g_ed_old;
static int g_down, g_starty;
static unsigned long long g_ld_tick;
static int g_startx;
static int g_pending_menu, g_pm_x, g_pm_y;
static int g_ffmpeg_ok;   /* decoder found: next to the exe or on PATH */
static volatile int g_win_stop; /* any key while playing stops the video */
/* clicks inside the player are collected here and consumed by the mf play loop */
static int g_ply_dn, g_ply_up, g_ply_mv, g_ply_dx, g_ply_dy, g_ply_ux, g_ply_uy, g_ply_mx, g_ply_my;
static volatile int g_pause_req; static volatile int g_seek_rel;
static volatile int g_aud_apply;

/* no embedded decoder: the user drops ffmpeg.exe next to this exe (or has it on
 * PATH). when it sits next to the exe its dir is prepended to PATH so the plain
 * "ffmpeg.exe" in the popen commands resolves. */
/* look for a BV id in the clipboard text (startup convenience) */
static int clip_find_bv(char *out)
{
	int ok = 0;
	HANDLE h;
	if (!OpenClipboard(g_wnd)) return 0;
	h = GetClipboardData(CF_UNICODETEXT);
	if (h) {
		const wchar_t *w = (const wchar_t *)GlobalLock(h);
		if (w) {
			char u[2048];
			WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, NULL, NULL);
			{
				char *p = u;
				while ((p = strstr(p, "BV")) != NULL) {
					int i;
					for (i = 0; i < 10; i++) if (!isalnum((unsigned char)p[2 + i])) break;
					if (i == 10) { memcpy(out, p, 12); out[12] = 0; ok = 1; break; }
					p += 2;
				}
			}
			GlobalUnlock(h);
		}
	}
	CloseClipboard();
	return ok;
}

static int ffmpeg_locate(void)
{
	char exe[MAX_PATH], cand[MAX_PATH], found[MAX_PATH], *sl;
	DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
	g_ffmpeg_ok = 0;
	if (n > 0 && n < MAX_PATH) {
		sl = strrchr(exe, '\\');
		if (sl) {
			*sl = 0;
			snprintf(cand, sizeof(cand), "%s\\ffmpeg.exe", exe);
			if (GetFileAttributesA(cand) != INVALID_FILE_ATTRIBUTES) {
				static char oldp[32768], newp[32770];
				DWORD pl = GetEnvironmentVariableA("PATH", oldp, sizeof(oldp));
				if (pl >= sizeof(oldp)) pl = 0;
				snprintf(newp, sizeof(newp), "\"%s\";%s", exe, pl ? oldp : "");
				SetEnvironmentVariableA("PATH", newp);
				g_ffmpeg_ok = 1;
				return 0;
			}
		}
	}
	if (SearchPathA(NULL, "ffmpeg.exe", NULL, MAX_PATH, found, NULL) > 0) { g_ffmpeg_ok = 1; return 0; }
	return -1;
}

static void ui_swipe(int dy);

/* the ui is laid out for a 480x800 phone surface. on a desktop window we
 * fit that surface into the client area keeping the 3:5 aspect and
 * center it (black bars on the sides when the window is wider, e.g.
 * maximized). it is never stretched non-uniformly. */
static void win_view(HWND h, int *ox, int *oy, int *ow, int *oh, int *cw0, int *ch0)
{
	RECT cr;
	int cw, ch, w, hh;
	GetClientRect(h, &cr);
	cw = cr.right; ch = cr.bottom; if (cw < 1) cw = 1; if (ch < 1) ch = 1;
	if ((long)cw * FBH <= (long)ch * FBW) { w = cw; hh = (int)((long)cw * FBH / FBW); }
	else { hh = ch; w = (int)((long)ch * FBW / FBH); }
	if (w < 1) w = 1; if (hh < 1) hh = 1;
	*ox = (cw - w) / 2; *oy = (ch - hh) / 2; *ow = w; *oh = hh;
	*cw0 = cw; *ch0 = ch;
}

static HDC g_bdc; static HBITMAP g_bdib; static int g_bw, g_bh;

static void win_blit(HDC dc, HWND h)
{
	int ox, oy, w, hh, cw, ch;
	if (!g_memdc) return;
	win_view(h, &ox, &oy, &w, &hh, &cw, &ch);
	/* compose into a client-sized back buffer, then blit once: no black
	   flash between "fill bars" and "draw frame" on non-composited win7 */
	if (!g_bdc || g_bw != cw || g_bh != ch) {
		HDC sdc = GetDC(h);
		if (g_bdc) { DeleteDC(g_bdc); g_bdc = NULL; }
		if (g_bdib) { DeleteObject(g_bdib); g_bdib = NULL; }
		g_bdc = CreateCompatibleDC(sdc);
		g_bdib = CreateCompatibleBitmap(sdc, cw, ch);
		SelectObject(g_bdc, g_bdib);
		ReleaseDC(h, sdc);
		g_bw = cw; g_bh = ch;
	}
	{
		RECT r; r.left = 0; r.top = 0; r.right = cw; r.bottom = ch;
		if (ox > 0 || oy > 0 || w < cw || hh < ch) FillRect(g_bdc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
		/* always HALFTONE: COLORONCOLOR drops rows/cols of in-video text
		   (hardcoded subtitles, UI text) when a windowed playback is downscaled */
		SetStretchBltMode(g_bdc, HALFTONE);
		SetBrushOrgEx(g_bdc, 0, 0, NULL);
		StretchBlt(g_bdc, ox, oy, w, hh, g_memdc, 0, 0, FBW, FBH, SRCCOPY);
#ifdef PLAT_WIN
		if (state == ST_PLAY && g_sub_active) win_draw_subs(g_bdc, ox, oy, w, hh);
#endif
		BitBlt(dc, 0, 0, cw, ch, g_bdc, 0, 0, SRCCOPY);
	}
}

static void win_mouse(HWND h, LPARAM lp, int *x, int *y)
{
	int ox, oy, w, hh, cw, ch, px = GET_X_LPARAM(lp), py = GET_Y_LPARAM(lp);
	win_view(h, &ox, &oy, &w, &hh, &cw, &ch);
	px -= ox; py -= oy;
	if (px < 0) px = 0; if (px >= w) px = w - 1;
	if (py < 0) py = 0; if (py >= hh) py = hh - 1;
	*x = (int)((long)px * FBW / w);
	*y = (int)((long)py * FBH / hh);
}


/* ---- real Win32 EDIT controls for the login page so the IME candidate
 * window (e.g. Sogou Pinyin) anchors to the caret instead of floating ---- */
static int g_ed_sel;
static void login_edits_sync(void)
{
	int i; static char *dst[4]; static int dsz[4];
	dst[0] = g_pw_user; dst[1] = g_pw_pass; dst[2] = g_sms_tel; dst[3] = g_sms_code;
	if (!g_ed_ok) return;
	dsz[0] = (int)sizeof g_pw_user; dsz[1] = (int)sizeof g_pw_pass; dsz[2] = (int)sizeof g_sms_tel; dsz[3] = (int)sizeof g_sms_code;
	for (i = 0; i < 4; i++) {
		wchar_t wb[120];
		if (!g_ed[i]) continue;
		GetWindowTextW(g_ed[i], wb, 120);
		wb[119] = 0;
		if (!WideCharToMultiByte(CP_UTF8, 0, wb, -1, dst[i], dsz[i], NULL, NULL)) dst[i][0] = 0;
		dst[i][dsz[i] - 1] = 0;
	}
}

static LRESULT CALLBACK ed_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
	int id = (int)(INT_PTR)GetWindowLongPtrW(h, GWLP_USERDATA);
	if (id == 6) {
		if (m == WM_KEYDOWN) {
			if (wp == VK_RETURN) { dm_submit(); return 0; }
			if (wp == VK_ESCAPE) { dm_cancel(); return 0; }
		}
		return CallWindowProcW(g_ed_old, h, m, wp, lp);
	}
	if (id == 5) {
		if (m == WM_KEYDOWN) {
			if (wp == VK_RETURN) { cin_submit(); return 0; }
			if (wp == VK_ESCAPE) { cin_hide(); if (state == ST_COMMENTS) { if (cm_sub) cm_close_sub(); else state = ST_DETAIL; } else if (state == ST_DYN_POST) state = ST_DYNAMIC; else if (state == ST_CHAT) { im_back_to_sessions(); } return 0; }
		}
		return CallWindowProcW(g_ed_old, h, m, wp, lp);
	}
	if (id == 4) {
		if (m == WM_KEYDOWN) {
			if (wp == VK_RETURN) { sed_sync_to_query(); do_search(); return 0; }
			if (wp == VK_ESCAPE) { sed_sync_to_query(); if (state == ST_KBD) state = ST_LIST; return 0; }
		}
		return CallWindowProcW(g_ed_old, h, m, wp, lp);
	}
	if (m == WM_CHAR && (id == 2 || id == 3)) {
		unsigned c = (unsigned)wp;
		if (c >= 0xFF10 && c <= 0xFF19) wp = (WPARAM)(c - 0xFF10 + '0');
		else if (c == '\b' || c == 0x7f) { }
		else if (c < '0' || c > '9') return 0;
	}
	if (m == WM_SETFOCUS) {
		if (g_pw_mode == 1) g_pw_focus = (id == 0) ? 0 : 1;
		else if (g_pw_mode == 2) g_sms_focus = (id == 2) ? 0 : 1;
		InvalidateRect(GetParent(h), NULL, FALSE);
	}
	if (m == WM_KEYDOWN) {
		if (wp == VK_TAB) {
			HWND nx = NULL;
			if (g_pw_mode == 1) nx = g_ed[id == 0 ? 1 : 0];
			else if (g_pw_mode == 2) nx = g_ed[id == 2 ? 3 : 2];
			if (nx && g_ed_ok) { SetFocus(nx); SendMessageW(nx, EM_SETSEL, 0, -1); }
			return 0;
		}
		if (wp == VK_RETURN) {
			login_edits_sync();
			if (g_pw_mode == 1) pw_submit();
			else if (g_pw_mode == 2) { if (g_sms_focus == 0) sms_request(); else sms_submit(); }
			return 0;
		}
		if (wp == VK_ESCAPE) {
			state = g_mine_from ? ST_MINE : ST_LIST; g_mine_from = 0;
			login_edits_hide();
			return 0;
		}
	}
	return CallWindowProcW(g_ed_old, h, m, wp, lp);
}

static HWND login_ed_make(int id, int password, int limit, const wchar_t *cue)
{
	HWND h = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | (password ? ES_PASSWORD : 0), 0, 0, 10, 10, g_wnd, NULL, GetModuleHandle(NULL), NULL);
	if (!h) return NULL;
	SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)id);
	g_ed_old = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)ed_proc);
	SendMessageW(h, EM_SETLIMITTEXT, (WPARAM)limit, 0);
	SendMessageW(h, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
	return h;
}

static void login_edits_ensure(void)
{
	if (g_ed_ok || !g_wnd) return;
	g_ed[0] = login_ed_make(0, 0, 64, L"账号 / 邮箱 / 手机号");
	g_ed[1] = login_ed_make(1, 1, 64, L"密码");
	g_ed[2] = login_ed_make(2, 0, 11, L"11 位手机号");
	g_ed[3] = login_ed_make(3, 0, 6, L"6 位短信码");
	g_sed = login_ed_make(4, 0, 60, L"搜索视频 / BV号 / UP主");
	g_cin = login_ed_make(5, 0, 300, L"写评论...");
	g_den = login_ed_make(6, 0, 60, L"发一条弹幕...");
	if (g_ed[0] && g_ed[1] && g_ed[2] && g_ed[3] && g_sed) g_ed_ok = 1;
}

static void login_edits_hide(void)
{
	int i;
	HWND f;
	if (!g_ed_ok) return;
	f = GetFocus();
	for (i = 0; i < 4; i++) {
		if (g_ed[i] && f == g_ed[i] && g_ed_vis[i]) { if (g_wnd) SetFocus(g_wnd); f = NULL; }
		if (g_ed[i] && g_ed_vis[i]) { ShowWindow(g_ed[i], SW_HIDE); g_ed_vis[i] = 0; }
	}
}

static void login_edits_place(void)
{
	int ox, oy, w, hh, cw, ch, i, fx, fw;
	double sc;
	if (!g_wnd || state != ST_LOGIN || g_lang_sheet || g_login_status == 3 || (g_pw_mode != 1 && g_pw_mode != 2)) { login_edits_hide(); return; }
	login_edits_ensure();
	if (!g_ed_ok) return;
	win_view(g_wnd, &ox, &oy, &w, &hh, &cw, &ch);
	sc = (double)w / (double)FBW;
	if (sc < 0.4) { login_edits_hide(); return; }
	{
		int fh = (int)(18 * sc + 0.5); if (fh < 10) fh = 10;
		if (fh != g_ed_fh || !g_ed_font) {
			if (g_ed_font) DeleteObject(g_ed_font);
			g_ed_font = CreateFontW(-fh, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
			g_ed_fh = fh;
			for (i = 0; i < 4; i++) if (g_ed[i]) SendMessageW(g_ed[i], WM_SETFONT, (WPARAM)g_ed_font, TRUE);
		}
	}
	{
		HWND first = NULL;
		login_form_geo(&fx, &fw);
		for (i = 0; i < 4; i++) {
		int vx = 0, vy = 0, vw = 0, vh = 0, on = 0;
		if (g_pw_mode == 1) {
			if (i == 0) { vx = fx + 10; vy = 185; vw = fw - 20; vh = 38; on = 1; }
			if (i == 1) { vx = fx + 10; vy = 277; vw = fw - 20; vh = 38; on = 1; }
		} else {
			if (i == 2) { vx = fx + 10; vy = 181; vw = fw - 20; vh = 38; on = 1; }
			if (i == 3) { vx = fx + 10; vy = 271; vw = fw - 164 - 12 - 20; vh = 38; on = 1; }
		}
		if (!g_ed[i]) continue;
		if (on) {
			int px = ox + (int)(vx * sc + 0.5), py = oy + (int)(vy * sc + 0.5);
			int pw = (int)(vw * sc + 0.5), ph = (int)(vh * sc + 0.5);
			if (pw < 10) pw = 10; if (ph < 8) ph = 8;
			MoveWindow(g_ed[i], px, py, pw, ph, TRUE);
			if (!g_ed_vis[i]) {
				SendMessageW(g_ed[i], WM_SETTEXT, 0, (LPARAM)L"");
				ShowWindow(g_ed[i], SW_SHOW);
				g_ed_vis[i] = 1;
			}
		} else if (g_ed_vis[i]) { ShowWindow(g_ed[i], SW_HIDE); g_ed_vis[i] = 0; }
		if (on && !first && g_ed[i]) first = g_ed[i];
		}
		if (first) {
			HWND f = GetFocus();
			if (f != g_ed[0] && f != g_ed[1] && f != g_ed[2] && f != g_ed[3]) {
				SetFocus(first);
				SendMessageW(first, EM_SETSEL, (WPARAM)0xFFFF, (LPARAM)0xFFFF);
			}
		}
	}
}

static void sed_sync_to_query(void)
{
	wchar_t wb[160];
	char tmp[256];
	int n;
	if (!g_sed) return;
	GetWindowTextW(g_sed, wb, 160); wb[159] = 0;
	n = WideCharToMultiByte(CP_UTF8, 0, wb, -1, tmp, sizeof tmp, NULL, NULL);
	if (n <= 0) tmp[0] = 0;
	n = (int)strlen(tmp);
	if (n > 60) { n = 60; while (n > 0 && ((unsigned char)tmp[n] & 0xC0) == 0x80) n--; tmp[n] = 0; }
	snprintf(query, sizeof query, "%s", tmp);
	qlen = (int)strlen(query);
}

static void sed_set_from_query(void)
{
	wchar_t wb[160];
	if (!g_sed) return;
	MultiByteToWideChar(CP_UTF8, 0, query, -1, wb, 160); wb[159] = 0;
	SetWindowTextW(g_sed, wb);
	SendMessageW(g_sed, EM_SETSEL, 0xFFFF, 0xFFFF);
}

static void sed_focus(void) { if (g_ed_ok && g_sed) { SetFocus(g_sed); SendMessageW(g_sed, EM_SETSEL, 0xFFFF, 0xFFFF); } }

static void sed_place(void)
{
	int ox, oy, w, hh, cw, ch, show = 0, vx = 0, vy = 0, vw = 0, vh = 0, want = 15;
	double sc;
	HWND f;
	if (!g_wnd) return;
	if (!g_ed_ok) login_edits_ensure();
	if (!g_ed_ok || !g_sed) return;
	if (state == ST_LIST && !g_lang_sheet) { show = 1; vx = 46; vy = 8; vw = FBW - 46 - 10; vh = 30; want = 15; }
	else if (state == ST_KBD) { show = 1; vx = 8; vy = 62; vw = FBW - 16; vh = 46; want = 22; }
	if (!show) {
		if (g_sed_vis) { f = GetFocus(); if (f == g_sed && g_wnd) SetFocus(g_wnd); ShowWindow(g_sed, SW_HIDE); g_sed_vis = 0; }
		return;
	}
	win_view(g_wnd, &ox, &oy, &w, &hh, &cw, &ch);
	sc = (double)w / (double)FBW;
	if (sc < 0.4) { if (g_sed_vis) { ShowWindow(g_sed, SW_HIDE); g_sed_vis = 0; } return; }
	{
		int fh = (int)(want * sc + 0.5); if (fh < 10) fh = 10;
		if (fh != g_sed_fh || !g_sed_font) {
			if (g_sed_font) DeleteObject(g_sed_font);
			g_sed_font = CreateFontW(-fh, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
			g_sed_fh = fh;
			SendMessageW(g_sed, WM_SETFONT, (WPARAM)g_sed_font, TRUE);
		}
	}
	MoveWindow(g_sed, ox + (int)(vx * sc + 0.5), oy + (int)(vy * sc + 0.5), (int)(vw * sc + 0.5), (int)(vh * sc + 0.5), TRUE);
	if (!g_sed_vis) {
		if (!query[0]) SendMessageW(g_sed, WM_SETTEXT, 0, (LPARAM)L"");
		ShowWindow(g_sed, SW_SHOW);
		g_sed_vis = 1;
	}
}

static void win_paint(HWND h)
{
	PAINTSTRUCT ps; HDC dc;
	if (!g_memdc) return;
	dc = BeginPaint(h, &ps);
	win_blit(dc, h);
	EndPaint(h, &ps);
}

static volatile int g_net_block;
static volatile int g_resolve_cancel;
static volatile int g_resolving;
static int g_click_stop;
static unsigned long long g_win_show_tick;
static DWORD g_ui_tid;
static int on_ui(void) { return g_ui_tid == 0 || GetCurrentThreadId() == g_ui_tid; }
static void ui_pump(void);
LRESULT CALLBACK g_wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
	if (g_net_block) {
		if (m == WM_KEYDOWN && wp == VK_ESCAPE && state == ST_PLAY) { g_resolve_cancel = 1; return 0; }
		if (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_MOUSEWHEEL || m == WM_KEYDOWN || m == WM_CHAR) return 0;
	}
	switch (m) {
	case WM_SETCURSOR:
		if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_ARROW)); return TRUE; }
		break;
	case WM_PAINT: win_paint(h); return 0;
	case WM_ERASEBKGND: return 1;
	case WM_CLOSE: g_quit = 1; PostQuitMessage(0); return 0;
	case WM_DESTROY: g_quit = 1; PostQuitMessage(0); return 0;
	case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
	case WM_CTLCOLOREDIT: {
		HDC dc = (HDC)wp;
		SetTextColor(dc, RGB(0xe8, 0xe8, 0xe8));
		SetBkColor(dc, RGB(0x1a, 0x20, 0x28));
		if (!g_ed_brush) g_ed_brush = CreateSolidBrush(RGB(0x1a, 0x20, 0x28));
		return (LRESULT)g_ed_brush;
	}
	case WM_SIZING: {
		RECT *r = (RECT *)lp;
		int w = r->right - r->left, h = r->bottom - r->top, nw, nh;
		if (wp == WMSZ_TOP || wp == WMSZ_BOTTOM) { nh = h; nw = nh * 3 / 5; }
		else { nw = w; nh = nw * 5 / 3; }
		if (nw < 240) { nw = 240; nh = 400; }
		r->right = r->left + nw; r->bottom = r->top + nh;
		return TRUE;
	}
	case WM_LBUTTONDOWN: {
		int mx, my;
		if (g_win_show_tick && GetTickCount64() - g_win_show_tick < 350) return 0;
		win_mouse(h, lp, &mx, &my);
		if (state == ST_PLAY) {
			g_ply_dn = 1; g_ply_dx = mx; g_ply_dy = my; g_ply_mx = mx; g_ply_my = my;
			g_down = 1; SetCapture(h); return 0;
		}
		if (state == ST_LOADING) g_click_stop = 1;
		g_ld_tick = GetTickCount64();
		g_down = 1; g_starty = my; g_startx = mx; SetCapture(h); return 0; }
	case WM_MOUSEMOVE:
		if (state == ST_PLAY && g_down) {
			int mx, my; win_mouse(h, lp, &mx, &my);
			g_ply_mv = 1; g_ply_mx = mx; g_ply_my = my;
			return 0;
		}
		break;
	case WM_LBUTTONUP: {
		int x, y;
		if (g_win_show_tick && GetTickCount64() - g_win_show_tick < 350) { if (g_down) { g_down = 0; ReleaseCapture(); } return 0; }
		win_mouse(h, lp, &x, &y);
		if (state == ST_PLAY) {
			if (g_down) { g_down = 0; ReleaseCapture(); }
			g_ply_up = 1; g_ply_ux = x; g_ply_uy = y; return 0;
		}
		if (g_ply_dn || g_ply_up) { g_ply_dn = g_ply_up = 0; g_down = 0; ReleaseCapture(); return 0; }
		if (g_down) {
			g_down = 0;
			ReleaseCapture();
			if (g_click_stop) { g_click_stop = 0; return 0; }
			if ((state == ST_LIST || state == ST_COMMENTS || state == ST_HISTORY || state == ST_PAGES || state == ST_FOLLOW || state == ST_DYNAMIC || state == ST_MSG || state == ST_CHAT || state == ST_PGC_DETAIL || state == ST_ART_LIST || state == ST_ART_VIEW || state == ST_DYN_DETAIL) && abs(y - g_starty) > 40) ui_swipe(y - g_starty);
			else if (state == ST_LIST && GetTickCount64() - g_ld_tick > 520) {
				g_pending_menu = 2; g_pm_x = x; g_pm_y = y;
			}
			else tap(x, y);
		}
		return 0;
	}
	case WM_RBUTTONUP: {
		if (g_win_show_tick && GetTickCount64() - g_win_show_tick < 350) return 0;
		if (state == ST_LIST) {
			int mx, my; win_mouse(h, lp, &mx, &my);
			g_pending_menu = 2; g_pm_x = mx; g_pm_y = my;
			return 0;
		}
		break;
	}
	case WM_MOUSEWHEEL: {
		int d = (int)GET_WHEEL_DELTA_WPARAM(wp);
		ui_swipe(d > 0 ? 120 : -120);
		return 0;
	}
	case WM_KEYDOWN:
		if (wp == VK_F11) {
			static int fs, saved;
			static WINDOWPLACEMENT wp0;
			static LONG st0;
			if (!fs) {
				HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
				MONITORINFO mi; mi.cbSize = sizeof mi;
				wp0.length = sizeof wp0;
				GetWindowPlacement(h, &wp0); st0 = GetWindowLongW(h, GWL_STYLE);
				if (mon && GetMonitorInfoW(mon, &mi)) {
					SetWindowLongW(h, GWL_STYLE, (st0 & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_VISIBLE);
					SetWindowPos(h, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
					fs = 1;
				}
			} else {
				SetWindowLongW(h, GWL_STYLE, st0);
				SetWindowPlacement(h, &wp0);
				SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
				fs = 0;
			}
			return 0;
		}
		if (g_lang_sheet && wp == VK_ESCAPE) { g_lang_sheet = 0; g_about_sheet = 0; return 0; }
		if (g_dl_sheet && wp == VK_ESCAPE) { g_dl_sheet = 0; return 0; }
		if (state == ST_COMMENTS && wp == VK_ESCAPE) { if (cm_sub) cm_close_sub(); else state = ST_DETAIL; return 0; }
		if (state == ST_DETAIL && wp == VK_ESCAPE) { if (g_dt_from_user) { g_dt_from_user = 0; state = ST_USER; } else state = ST_LIST; return 0; }
		if (state == ST_USER && wp == VK_ESCAPE) { state = g_us_from; return 0; }
		if (state == ST_PAGES && wp == VK_ESCAPE) { state = ST_DETAIL; return 0; }
		if (state == ST_FOLLOW && wp == VK_ESCAPE) { mine_back(); return 0; }
		if (state == ST_DYNAMIC && wp == VK_ESCAPE) { mine_back(); return 0; }
		if (state == ST_MSG && wp == VK_ESCAPE) { mine_back(); return 0; }
		if (state == ST_FAV && wp == VK_ESCAPE) { if (g_fav_sel >= 0) { g_fav_sel = -1; g_fav_msg[0] = 0; } else mine_back(); return 0; }
		if (state == ST_UPDATE && wp == VK_ESCAPE) { state = g_upd_back; return 0; }
		if (state == ST_MINE && wp == VK_ESCAPE) { state = ST_LIST; return 0; }
		if (state == ST_REGION && wp == VK_ESCAPE) { state = ST_LIST; return 0; }
		if (state == ST_PGC_HOME || state == ST_PGC_DETAIL) { if (wp == VK_ESCAPE) { state = ST_LIST; return 0; } }
		if (state == ST_ART_LIST && wp == VK_ESCAPE) { state = ST_LIST; return 0; }
		if (state == ST_ART_VIEW && wp == VK_ESCAPE) { state = g_art_view_back ? g_art_view_back : ST_ART_LIST; return 0; }
		if (state == ST_DYN_DETAIL && wp == VK_ESCAPE) { state = ST_DYNAMIC; return 0; }
		if (state == ST_DYN_POST && wp == VK_ESCAPE) { cin_hide(); state = ST_DYNAMIC; return 0; }
		if (state == ST_CHAT && wp == VK_ESCAPE) { cin_hide(); im_back_to_sessions(); return 0; }
		if (state == ST_LIST && g_page_mode == 8 && wp == VK_ESCAPE) { state = ST_REGION; return 0; }
		if (state == ST_LIST && g_page_mode == 9 && wp == VK_ESCAPE) { state = ST_PGC_HOME; return 0; }
		if (state == ST_LIST && g_item_menu >= 0 && wp == VK_ESCAPE) { g_item_menu = -1; return 0; }
		if (state == ST_HISTORY && wp == VK_ESCAPE) { mine_back(); return 0; }
		if (state == ST_DL && wp == VK_ESCAPE) { state = ST_CACHE; cache_scan(); return 0; }
		if (state == ST_CACHE && wp == VK_ESCAPE) { mine_back(); return 0; }
		if (state == ST_PLAY) {
			if (g_dm_typing) return 0;
			if (g_spd_typing) {
				if (wp == VK_ESCAPE) { g_spd_typing = 0; g_spd_buf[0] = 0; g_spd_redraw = 1; return 0; }
				return 0;
			}
			if (wp == VK_ESCAPE) { if (g_resolving) g_resolve_cancel = 1; else g_win_stop = 1; return 0; }
			if (wp == ' ') { g_pause_req = 1; return 0; }
			if (wp == VK_LEFT) { g_seek_rel -= 10; return 0; }
			if (wp == VK_RIGHT) { g_seek_rel += 10; return 0; }
			if (wp == VK_UP) { g_volume += 5; if (g_volume > 100) g_volume = 100; g_aud_apply = 1; return 0; }
			if (wp == VK_DOWN) { g_volume -= 5; if (g_volume < 0) g_volume = 0; g_aud_apply = 1; return 0; }
			return 0;
		}
		if (wp == VK_ESCAPE) {
			g_win_stop = 1;
			if (g_lang_sheet) { g_lang_sheet = 0; g_about_sheet = 0; return 0; }
			if (state == ST_VERIFY) { state = ST_LOGIN; g_pw_mode = 1; g_verify_payload[0] = 0; g_verify_got = 0; return 0; }
			if (state == ST_KBD) { state = ST_LIST; return 0; }
		} else if (wp == VK_TAB && state == ST_LOGIN && g_pw_mode) { if (g_pw_mode == 2) g_sms_focus ^= 1; else g_pw_focus ^= 1; InvalidateRect(h, NULL, FALSE); return 0; }
		else if (state == ST_PLAY) g_win_stop = 1;
		return 0;
	case WM_CHAR: {
		unsigned c = (unsigned)wp;
		if (state == ST_PLAY) {
			if (g_dm_typing) return 0;
			if (g_spd_typing) {
				if (c == '\r' || c == '\n') {
					if (g_spd_buf[0]) {
						double v = atof(g_spd_buf);
						if (v < 1.0) v = 1.0; if (v > spd_max()) v = spd_max();
						g_speed = v; g_spd_changed = 1; g_aud_apply = 1;
					}
					g_spd_typing = 0; g_spd_buf[0] = 0;
				} else if (c == '\b') {
					size_t L = strlen(g_spd_buf); if (L) g_spd_buf[L - 1] = 0;
				} else if ((c >= '0' && c <= '9') || c == '.') {
					size_t L = strlen(g_spd_buf); if (L < 6) { g_spd_buf[L] = (char)c; g_spd_buf[L + 1] = 0; }
				}
				g_spd_redraw = 1;
				return 0;
			}
			return 0;
		}
		if (state == ST_VERIFY) { verify_key_char(c); InvalidateRect(h, NULL, FALSE); return 0; }
		if (state == ST_LOGIN && g_pw_mode && !g_ed_ok) { if (g_pw_mode == 2) sms_key_char(c); else pw_key_char(c); InvalidateRect(h, NULL, FALSE); return 0; }
		if (c == '\b') { if (state == ST_KBD) { q_back(); InvalidateRect(h, NULL, FALSE); } return 0; }
		if (c == '\r' || c == '\n') { if (state == ST_KBD) { do_search(); InvalidateRect(h, NULL, FALSE); } return 0; }
		if (c >= 32 && c != 127 && !g_ed_ok) {
			if (state == ST_LIST && !g_lang_sheet) { state = ST_KBD; qlen = (int)strlen(query); }
			if (state == ST_KBD) { q_put_utf16(c); InvalidateRect(h, NULL, FALSE); }
			return 0;
		}
		return DefWindowProcW(h, m, wp, lp);
	}
	}
	return DefWindowProcW(h, m, wp, lp);
}

static int bak_open(void)
{
	WNDCLASSEXW wc; HDC dc; BITMAPINFO bi; void *bits; RECT rc, wa;
	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_CLIPCHILDREN;
	int cw = 1422, ch = 800, sw = 1280, sh = 720, wx = 0, wy = 0;
	double sc = 1.0;
	/* desktop surface is 16:9 (1422x800 virtual), fits the work area keeping 16:9 */
	wa.left = 0; wa.top = 0; wa.right = 1366; wa.bottom = 768;
	SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
	if (wa.right - wa.left > 100 && wa.bottom - wa.top > 100) {
		double s1 = (double)(wa.right - wa.left) * 0.94 / 1422.0;
		double s2 = (double)(wa.bottom - wa.top) * 0.92 / 800.0;
		sc = s1 < s2 ? s1 : s2;
		if (sc > 3.0) sc = 3.0;
		if (sc < 0.5) sc = 0.5;
	}
	sw = (int)(1422.0 * sc + 0.5); sh = (int)(800.0 * sc + 0.5);
	memset(&wc, 0, sizeof wc);
	wc.cbSize = sizeof wc;
	wc.lpfnWndProc = g_wndproc;
	wc.hInstance = GetModuleHandle(NULL);
	wc.lpszClassName = L"biliwnd";
	wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
	wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
	wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(1));
	wc.hIconSm = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(1), IMAGE_ICON, 16, 16, 0);
	RegisterClassExW(&wc);
	rc.left = 0; rc.top = 0; rc.right = sw; rc.bottom = sh;
	AdjustWindowRect(&rc, style, FALSE);
	wx = wa.left + ((wa.right - wa.left) - (rc.right - rc.left)) / 2;
	wy = wa.top + ((wa.bottom - wa.top) - (rc.bottom - rc.top)) / 2;
	if (wx < 0) wx = 0;
	if (wy < 0) wy = 0;
	g_wnd = CreateWindowExW(0, L"biliwnd", L"the-damn-small-bili " APP_VER_W, style,
			wx, wy, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, wc.hInstance, NULL);
	if (!g_wnd) return -1;
	g_ui_tid = GetCurrentThreadId();
	ShowWindow(g_wnd, SW_SHOW);
	g_win_show_tick = GetTickCount64();
	dc = GetDC(g_wnd);
	memset(&bi, 0, sizeof bi);
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = cw;
	bi.bmiHeader.biHeight = -ch;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	g_dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
	g_memdc = CreateCompatibleDC(dc);
	SelectObject(g_memdc, g_dib);
	ReleaseDC(g_wnd, dc);
	set_surface((unsigned char *)bits, cw, ch);
	return 0;
}

static void bak_present(void)
{
	HDC dc;
	if (!g_wnd || !g_memdc) return;
	dc = GetDC(g_wnd);
	win_blit(dc, g_wnd);
	ReleaseDC(g_wnd, dc);
}

static void ui_pump(void)
{
	MSG msg;
	if (!on_ui()) return;
	while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
		TranslateMessage(&msg);
		DispatchMessageA(&msg);
	}
}
static int bak_poll(int ms)
{
	MSG msg;
	int got = 0;
	while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
		TranslateMessage(&msg);
		DispatchMessageA(&msg);
		got = 1;
	}
	if (!got) Sleep(ms > 30 ? 30 : ms);
	return got;
}
#endif

/* TV mode is detected at runtime:
 * Android: UI_MODE_TYPE_TELEVISION, leanback without touch, or no touchscreen/telephony.
 * Windows: scan Bluetooth and HID devices; treat as TV when a device name looks like a TV/CMCC
 * remote, or a HID keyboard is reduced to arrow/enter/esc/volume/media keys (a remote control).
 * TV mode hides bangumi/PGC, paid videos/courses and paid zones. */
static int g_tv_mode;
static char g_tv_notice[160];
static double g_tv_notice_t;
#ifdef PLAT_WIN
static int win_name_is_tv(const char *utf8)
{
	char lo[256]; int i, n = 0;
	static const char *keys[] = { "cmcc", "遥控", "remote", "tv box", "android tv", "air mouse", "飞鼠",
		"电视盒", "机顶盒", "智慧屏", "蓝牙键盘遥控", "ble remote", "voice remote", "smart remote", NULL };
	if (!utf8) return 0;
	for (i = 0; utf8[i] && n < (int)sizeof lo - 1; i++) lo[n++] = (char)tolower((unsigned char)utf8[i]);
	lo[n] = 0;
	if (strstr(lo, "remote desktop") || strstr(lo, "remote display") || strstr(lo, "remote audio")) return 0;
	for (i = 0; keys[i]; i++) if (strstr(lo, keys[i])) return 1;
	return 0;
}
static int win_hid_is_remote(HANDLE h)
{
	PHIDP_PREPARSED_DATA pp = NULL;
	HIDP_CAPS caps; HIDP_BUTTON_CAPS *bc = NULL; USHORT n; ULONG i;
	int kbd_total = 0, has_alpha = 0, cons_total = 0, arrows = 0, vol = 0;
	if (!HidD_GetPreparsedData(h, &pp)) return 0;
	if (HidP_GetCaps(pp, &caps) != HIDP_STATUS_SUCCESS || caps.NumberInputButtonCaps == 0) { HidD_FreePreparsedData(pp); return 0; }
	n = (USHORT)caps.NumberInputButtonCaps;
	bc = (HIDP_BUTTON_CAPS *)calloc(n, sizeof *bc);
	if (!bc) { HidD_FreePreparsedData(pp); return 0; }
	if (HidP_GetButtonCaps(HidP_Input, bc, &n, pp) == HIDP_STATUS_SUCCESS) {
		for (i = 0; i < n; i++) {
			USAGE umin = bc[i].IsRange ? bc[i].Range.UsageMin : bc[i].NotRange.Usage;
			USAGE umax = bc[i].IsRange ? bc[i].Range.UsageMax : bc[i].NotRange.Usage;
			USAGE u;
			if (bc[i].UsagePage == HID_USAGE_PAGE_KEYBOARD) {
				/* A normal keyboard declares letters/digits (0x04-0x27) and 100+ usages.
				 * A TV/USB remote registered as a keyboard only declares navigation/enter/esc/media keys
				 * (often a range like 0x28-0x52), with no alphanumeric block. */
				for (u = umin; u <= umax && u >= umin; u++) {
					if (u >= 0x04 && u <= 0x27) has_alpha = 1;
					if (u == 0x4F || u == 0x50 || u == 0x51 || u == 0x52) arrows++;
					kbd_total++;
					if (kbd_total > 120) break;
					if (u == 0xFFFF) break;
				}
			} else if (bc[i].UsagePage == HID_USAGE_PAGE_CONSUMER) {
				for (u = umin; u <= umax && u >= umin; u++) {
					if (u == 0xE9 || u == 0xEA || u == 0xE2) vol++;
					cons_total++;
					if (cons_total > 64) break;
					if (u == 0xFFFF) break;
				}
			}
		}
	}
	free(bc);
	HidD_FreePreparsedData(pp);
	if (kbd_total == 0) return 0;
	if (has_alpha || kbd_total > 96 || cons_total > 64) return 0;
	/* 2+ arrow keys, or volume keys alongside navigation keys: a remote, not a presentation clicker. */
	return (arrows >= 2 || (vol >= 1 && (arrows >= 1 || kbd_total <= 32))) ? 1 : 0;
}
static int win_hid_name_is_tv(HANDLE h)
{
	WCHAR w[256]; char u[512];
	w[0] = 0;
	if (HidD_GetProductString(h, w, sizeof w) && w[0]) {
		w[255] = 0;
		if (WideCharToMultiByte(CP_UTF8, 0, w, -1, u, (int)sizeof u, NULL, NULL) > 0 && win_name_is_tv(u)) return 1;
	}
	w[0] = 0;
	if (HidD_GetManufacturerString(h, w, sizeof w) && w[0]) {
		w[255] = 0;
		if (WideCharToMultiByte(CP_UTF8, 0, w, -1, u, (int)sizeof u, NULL, NULL) > 0 && win_name_is_tv(u)) return 1;
	}
	return 0;
}
static void win_name_property(HDEVINFO dev, SP_DEVINFO_DATA *did, DWORD prop, char *out, size_t cap)
{
	WCHAR w[512]; DWORD typ = 0, cb = 0; out[0] = 0;
	if (!SetupDiGetDeviceRegistryPropertyW(dev, did, prop, &typ, (PBYTE)w, sizeof w - 2, &cb)) return;
	w[511] = 0;
	if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL) <= 0) out[0] = 0;
}
static int win_detect_tv(void)
{
	static const GUID hid_guid = { 0x4d1e55b2, 0xf16f, 0x11cf, { 0x88, 0xcb, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30 } };
	static const GUID bth_guid = { 0xe0cbf06c, 0xcd8b, 0x4647, { 0xbb, 0x8a, 0x26, 0x3b, 0x43, 0xf0, 0xf9, 0x74 } };
	HDEVINFO dev; SP_DEVINFO_DATA did; DWORD i; char name[512], desc[512];
	dev = SetupDiGetClassDevsA(&bth_guid, NULL, NULL, DIGCF_PRESENT);
	if (dev != INVALID_HANDLE_VALUE) {
		did.cbSize = sizeof did;
		for (i = 0; SetupDiEnumDeviceInfo(dev, i, &did); i++) {
			win_name_property(dev, &did, SPDRP_FRIENDLYNAME, name, sizeof name);
			win_name_property(dev, &did, SPDRP_DEVICEDESC, desc, sizeof desc);
			if (win_name_is_tv(name) || win_name_is_tv(desc)) { SetupDiDestroyDeviceInfoList(dev); return 1; }
		}
		SetupDiDestroyDeviceInfoList(dev);
	}
	dev = SetupDiGetClassDevsA(&hid_guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
	if (dev != INVALID_HANDLE_VALUE) {
		SP_DEVICE_INTERFACE_DATA ifd; SP_DEVICE_INTERFACE_DETAIL_DATA_A *det = NULL; DWORD need = 0, k;
		for (k = 0; ; k++) {
			ifd.cbSize = sizeof ifd;
			if (!SetupDiEnumDeviceInterfaces(dev, NULL, &hid_guid, k, &ifd)) break;
			did.cbSize = sizeof did;
			SetupDiGetDeviceInterfaceDetailA(dev, &ifd, NULL, 0, &need, &did);
			if (!need) continue;
			det = (SP_DEVICE_INTERFACE_DETAIL_DATA_A *)malloc(need);
			if (!det) break;
			det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
			if (SetupDiGetDeviceInterfaceDetailA(dev, &ifd, det, need, &need, &did)) {
				win_name_property(dev, &did, SPDRP_FRIENDLYNAME, name, sizeof name);
				win_name_property(dev, &did, SPDRP_DEVICEDESC, desc, sizeof desc);
				if (win_name_is_tv(name) || win_name_is_tv(desc)) { free(det); SetupDiDestroyDeviceInfoList(dev); return 1; }
				{
					HANDLE h = CreateFileA(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
					if (h != INVALID_HANDLE_VALUE) {
						int r = win_hid_name_is_tv(h) || win_hid_is_remote(h);
						CloseHandle(h);
						if (r) { free(det); SetupDiDestroyDeviceInfoList(dev); return 1; }
					}
				}
			}
			free(det); det = NULL;
		}
		SetupDiDestroyDeviceInfoList(dev);
	}
	return 0;
}
#endif
static int tv_mode(void)
{
#ifdef PLAT_WIN
	return g_tv_mode;
#else
	return g_tv_mode;
#endif
}
static void tv_block_notice(void)
{
	snprintf(g_tv_notice, sizeof g_tv_notice, "%s", LX("已禁用番剧与付费内容", "Anime and paid content are disabled"));
	g_tv_notice_t = nowsec();
}

/* ---------------- surface (always 32bpp bgra in memory) ---------------- */
static inline void px(int x, int y, unsigned long c)
{
	unsigned *row;
	if ((unsigned)x >= (unsigned)FBW || (unsigned)y >= (unsigned)FBH) return;
	row = (unsigned *)(FB + (size_t)y * FBLN);
	row[x] = (unsigned)c;
}

static void fill(int x, int y, int w, int h, unsigned long c)
{
	unsigned v = (unsigned)c;
	int i, j;
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > FBW) w = FBW - x;
	if (y + h > FBH) h = FBH - y;
	if (w <= 0 || h <= 0) return;
	{
		/* soft rounded corners for buttons / cards: flat boxes looked too harsh */
		int rad = 0;
		if (h >= 20 && w >= 32 && h <= 160 && w <= FBW - 4) {
			rad = 7;
			if (rad > h / 3) rad = h / 3;
			if (rad > w / 3) rad = w / 3;
			if (rad < 2) rad = 2;
		}
		for (j = 0; j < h; j++) {
			unsigned *row = (unsigned *)(FB + (size_t)(y + j) * FBLN) + x;
			int ix0 = 0, ix1 = w;
			if (rad) {
				int dy = -1;
				if (j < rad) dy = rad - 1 - j;
				else if (j >= h - rad) dy = j - (h - rad);
				if (dy >= 0) {
					/* find first column inside circle of radius rad */
					int k, cut = rad;
					for (k = 0; k < rad; k++) {
						double dx = rad - 0.5 - k, d2 = dx * dx + (rad - 0.5 - dy) * (rad - 0.5 - dy);
						if (d2 <= (double)rad * rad) { cut = k; break; }
					}
					ix0 = cut; ix1 = w - cut;
				}
			}
			for (i = ix0; i < ix1; i++) row[i] = v;
		}
	}
}


/* ---------------- player skin helpers (translucent gradients, circles, icons) ---------------- */
static void shade_rect(int x, int y, int w, int h, int pct)
{
	int i, j;
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > FBW) w = FBW - x;
	if (y + h > FBH) h = FBH - y;
	if (w <= 0 || h <= 0) return;
	if (pct < 0) pct = 0; if (pct > 95) pct = 95;
	for (j = 0; j < h; j++) {
		unsigned *row = (unsigned *)(FB + (size_t)(y + j) * FBLN) + x;
		for (i = 0; i < w; i++) {
			unsigned v = row[i], b = v & 255, g = (v >> 8) & 255, r = (v >> 16) & 255;
			r = r * pct / 100; g = g * pct / 100; b = b * pct / 100;
			row[i] = (r << 16) | (g << 8) | b;
		}
	}
}

static void disc(int cx, int cy, int r, unsigned long c)
{
	int dy, dx, r2 = r * r;
	for (dy = -r; dy <= r; dy++) {
		int span = 0;
		/* integer sqrt for row width */
		int rem = r2 - dy * dy;
		if (rem < 0) continue;
		while ((span + 1) * (span + 1) <= rem) span++;
		for (dx = -span; dx <= span; dx++) px(cx + dx, cy + dy, c);
	}
}

static void ring(int cx, int cy, int r, int th, unsigned long c)
{
	int dy, dx, ro = r * r, ri = (r - th) * (r - th);
	if (r - th < 0) ri = -1;
	for (dy = -r; dy <= r; dy++) for (dx = -r; dx <= r; dx++) {
		int d2 = dx * dx + dy * dy;
		if (d2 <= ro && d2 >= ri) px(cx + dx, cy + dy, c);
	}
}

static void icon_play(int cx, int cy, int half, unsigned long c)
{
	int dy, dx;
	for (dy = -half; dy <= half; dy++) {
		int xmax = cx + half - 2 * (dy < 0 ? -dy : dy);
		for (dx = cx - half; dx <= xmax; dx++) px(dx, cy + dy, c);
	}
}

static void icon_pause(int cx, int cy, int half, unsigned long c)
{
	int bw = half / 2 - 1; if (bw < 3) bw = 3;
	fill(cx - half / 2 - bw / 2, cy - half, bw, half * 2, c);
	fill(cx + half / 2 - bw / 2, cy - half, bw, half * 2, c);
}

static void seg(int x0, int y0, int x1, int y1, int th, unsigned long c)
{
	int x, y, minx = x0 < x1 ? x0 : x1, maxx = x0 > x1 ? x0 : x1;
	int miny = y0 < y1 ? y0 : y1, maxy = y0 > y1 ? y0 : y1;
	double vx = x1 - x0, vy = y1 - y0, len2 = vx * vx + vy * vy;
	if (len2 < 1) len2 = 1;
	for (y = miny - th; y <= maxy + th; y++) for (x = minx - th; x <= maxx + th; x++) {
		double t = ((x - x0) * vx + (y - y0) * vy) / len2;
		double ddx, ddy;
		if (t < 0) t = 0; if (t > 1) t = 1;
		ddx = x - (x0 + t * vx); ddy = y - (y0 + t * vy);
		if (ddx * ddx + ddy * ddy <= (double)th * th / 4.0) px(x, y, c);
	}
}

static int draw_glyph(int x, int y, unsigned cp, unsigned long c, int sc)
{
	const unsigned char *g = glyph(cp);
	int r, col, wide = (cp >= 0x2e80);
	unsigned v = (unsigned)c;
	if (!g) return wide ? 16 * sc : 8 * sc;
	if (sc == 1) {
		/* common case: 1px per dot, write straight into the row, clip once */
		for (r = 0; r < 16; r++) {
			int yy = y + r, x0, x1;
			unsigned bits, val, top;
			unsigned *row;
			if ((unsigned)yy >= (unsigned)FBH) continue;
			bits = ((unsigned)g[r * 2] << 8) | g[r * 2 + 1];
			val = wide ? bits : ((bits >> 4) & 0xff);
			top = wide ? 0x8000u : 0x80u;
			x0 = x < 0 ? 0 : x;
			x1 = x + (wide ? 16 : 8); if (x1 > FBW) x1 = FBW;
			row = (unsigned *)(FB + (size_t)yy * FBLN);
			for (col = x0 - x; col < x1 - x; col++)
				if (val & (top >> col)) row[x + col] = v;
		}
		return wide ? 16 : 8;
	}
	for (r = 0; r < 16; r++) {
		unsigned bits = ((unsigned)g[r * 2] << 8) | g[r * 2 + 1];
		unsigned val = wide ? bits : ((bits >> 4) & 0xff);
		unsigned top = wide ? 0x8000u : 0x80u;
		int n = wide ? 16 : 8;
		for (col = 0; col < n; col++)
			if (val & (top >> col)) fill(x + col * sc, y + r * sc, sc, sc, c);
	}
	return (wide ? 16 : 8) * sc;
}

static int text_w_bitmap(const char *s, int sc);
static int text_w_bitmap(const char *s, int sc)
{
	int w = 0;
	while (*s) { unsigned cp = u8next(&s); w += (cp >= 0x2e80) ? 16 * sc : 8 * sc; }
	return w;
}

#ifdef PLAT_WIN
/* ---- vector font (GDI) so text stays crisp at any size, no more unifont blocks ---- */
static HDC g_vdc; static HBITMAP g_vbmp; static unsigned *g_vbits; static HFONT g_vfont; static int g_vfh;
static int g_vw, g_vh;
static void vec_init(void)
{
	HDC sdc;
	if (g_vdc) return;
	sdc = GetDC(NULL);
	g_vdc = CreateCompatibleDC(sdc);
	ReleaseDC(NULL, sdc);
	if (!g_vdc) return;
	g_vbits = NULL; g_vw = 0; g_vh = 0;
}
static void vec_font(int px)
{
	if (g_vfh == px && g_vfont) return;
	if (g_vfont) { SelectObject(g_vdc, GetStockObject(DEFAULT_GUI_FONT)); DeleteObject(g_vfont); }
	g_vfont = CreateFontW(-px, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
	if (g_vfont) { g_vfh = px; SelectObject(g_vdc, g_vfont); }
}
static int vec_surf(int w, int h)
{
	BITMAPINFO bi;
	if (w < 64) w = 64;
	if (h < 32) h = 32;
	if (g_vbits && w <= g_vw && h <= g_vh) return 0;
	{
		HBITMAP old = g_vbmp;
		memset(&bi, 0, sizeof bi);
		bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bi.bmiHeader.biWidth = w;
		bi.bmiHeader.biHeight = -h;
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		g_vbits = NULL;
		g_vbmp = CreateDIBSection(g_vdc, &bi, DIB_RGB_COLORS, (void **)&g_vbits, NULL, 0);
		if (!g_vbmp) { g_vbmp = old; g_vbits = NULL; g_vw = g_vh = 0; return -1; }
		SelectObject(g_vdc, g_vbmp);
		if (old) DeleteObject(old);
	}
	g_vw = w; g_vh = h;
	return 0;
}
static int utf8_wide(const char *s, wchar_t *wb, int maxn)
{
	int n = 0; const char *p = s;
	while (*p && n < maxn - 2) {
		unsigned cp = u8next(&p);
		if (cp < 0x10000) wb[n++] = (wchar_t)cp;
		else { cp -= 0x10000; wb[n++] = (wchar_t)(0xD800 + (cp >> 10)); wb[n++] = (wchar_t)(0xDC00 + (cp & 1023)); }
	}
	wb[n] = 0;
	return n;
}
static HFONT g_subfont;
static int g_subfh;
/* subtitles are rendered natively at window resolution (antialiased GDI + black
   outline) so windowed scaling never drops glyph strokes and no black box is needed */
static void win_draw_subs(HDC dc, int ox, int oy, int dw, int dh)
{
	int i, oldmode, px, lh;
	HFONT oldf;
	HBRUSH oldbb;
	if (!g_sub_active || g_sub_line_n <= 0 || dh <= 0) return;
	px = (int)(16.0 * dh / FBH + 0.5);
	if (px < 10) px = 10;
	if (!g_subfont || g_subfh != px) {
		if (g_subfont) DeleteObject(g_subfont);
		g_subfont = CreateFontW(-px, 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
		g_subfh = px;
	}
	if (!g_subfont) return;
	lh = (int)(22.0 * dh / FBH + 0.5);
	if (lh < px + 2) lh = px + 2;
	oldmode = SetBkMode(dc, TRANSPARENT);
	oldf = (HFONT)SelectObject(dc, g_subfont);
	oldbb = (HBRUSH)SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
	{
		static const int off[12][2] = { {-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1},{-2,0},{2,0},{0,2},{0,-2} };
		for (i = 0; i < g_sub_line_n && i < 4; i++) {
			wchar_t wb[400];
			SIZE sz;
			int n = utf8_wide(g_sub_lines[i], wb, 400), x, y, k;
			if (n <= 0) continue;
			GetTextExtentPoint32W(dc, wb, n, &sz);
			x = ox + (dw - sz.cx) / 2;
			y = oy + (int)((double)g_sub_y[i] * (double)dh / (double)FBH + 0.5);
			SetTextColor(dc, RGB(0, 0, 0));
			for (k = 0; k < 12; k++) TextOutW(dc, x + off[k][0], y + off[k][1], wb, n);
			SetTextColor(dc, RGB(255, 255, 255));
			TextOutW(dc, x, y, wb, n);
		}
	}
	SelectObject(dc, oldbb);
	SelectObject(dc, oldf);
	SetBkMode(dc, oldmode);
}
/* plain blend: draws utf8 text with g_vfont into FB; returns pixel advance */
static int vec_text(int x, int y, const char *s, unsigned long c, int sc)
{
	wchar_t wb[1200];
	SIZE sz; int n, i, j, px = 16 * sc;
	if (!g_vdc) vec_init();
	if (!g_vdc) return (int)strlen(s) * 8 * sc;
	vec_font(px);
	n = utf8_wide(s, wb, 1200);
	if (!n) return 0;
	GetTextExtentPoint32W(g_vdc, wb, n, &sz);
	if (sz.cx <= 0) return 0;
	if (vec_surf(sz.cx + 8, px + 10)) return sz.cx;
	{
		RECT r; r.left = 0; r.top = 0; r.right = g_vw; r.bottom = g_vh;
		HBRUSH bk = CreateSolidBrush(RGB(0, 0, 0));
		FillRect(g_vdc, &r, bk); DeleteObject(bk);
	}
	SetBkMode(g_vdc, TRANSPARENT);
	SetTextColor(g_vdc, RGB(255, 255, 255));
	TextOutW(g_vdc, 2, 1, wb, n);
	for (j = 0; j < px + 8; j++) {
		int yy = y + j - 1;
		const unsigned *src;
		unsigned *dst;
		if ((unsigned)yy >= (unsigned)FBH) continue;
		src = g_vbits + (size_t)j * g_vw;
		dst = (unsigned *)(FB + (size_t)yy * FBLN);
		for (i = 0; i < sz.cx + 4; i++) {
			unsigned a = (src[i] >> 16) & 0xff, d;
			int xx = x + i - 2;
			if (!a) continue;
			if ((unsigned)xx >= (unsigned)FBW) continue;
			d = dst[xx];
			if (a >= 250) { dst[xx] = (unsigned)c; continue; }
			{
				unsigned dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
				unsigned cr = ((unsigned)c >> 16) & 255, cg = ((unsigned)c >> 8) & 255, cb = (unsigned)c & 255;
				unsigned o = 255 - a;
				dst[xx] = ((dr * o + cr * a) / 255 << 16) | ((dg * o + cg * a) / 255 << 8) | ((db * o + cb * a) / 255);
			}
		}
	}
	return sz.cx;
}
static int vec_measure(const char *s, int sc)
{
	wchar_t wb[1200];
	SIZE sz; int n;
	if (!g_vdc) vec_init();
	if (!g_vdc) return text_w_bitmap(s, sc);
	vec_font(16 * sc);
	n = utf8_wide(s, wb, 1200);
	if (!n) return 0;
	GetTextExtentPoint32W(g_vdc, wb, n, &sz);
	return sz.cx;
}
#endif

static void text(int x, int y, const char *s, unsigned long c, int sc)
{
	const char *p = s;
#ifdef PLAT_WIN
	if (g_vdc || 1) { vec_text(x, y, s, c, sc); return; } /* always vector on windows */
#endif
	while (*p) { unsigned cp = u8next(&p); x += draw_glyph(x, y, cp, c, sc); }
}

static int text_w(const char *s, int sc)
{
#ifdef PLAT_WIN
	return vec_measure(s, sc);
#endif
	return text_w_bitmap(s, sc);
}

static int text_wrap(int x, int y, int maxw, const char *s, unsigned long c, int sc, int maxlines)
{
	const char *p = s; int ln = 0;
#ifdef PLAT_WIN
	while (*p && ln < maxlines) {
		int cx = 0;
		while (*p) {
			const char *save = p, *q;
			char one[8]; int k = 0, w;
			unsigned cp = u8next(&p);
			q = save; while (q < p && k < 7) one[k++] = *q++; one[k] = 0;
			w = vec_measure(one, sc);
			if (cx + w > maxw && cx > 0) { p = save; break; }
			vec_text(x + cx, y + ln * 16 * sc, one, c, sc);
			cx += w;
		}
		while (*p == ' ' || *p == '\n' || *p == '\r') p++;
		if (!*p) break;
		ln++;
	}
	return ln + 1;
#else
	while (*p && ln < maxlines) {
		int cx = 0;
		while (*p) {
			const char *save = p;
			unsigned cp = u8next(&p);
			int w = (cp >= 0x2e80) ? 16 * sc : 8 * sc;
			if (cx + w > maxw) { p = save; break; }
			draw_glyph(x + cx, y + ln * 16 * sc, cp, c, sc);
			cx += w;
		}
		while (*p == ' ' || *p == '\n' || *p == '\r') p++;
		if (!*p) break;
		ln++;
	}
	return ln + 1;
#endif
}

#ifdef PLAT_WIN
/* wininet http client: win7 has this built in, no curl.exe required */
static int g_http_last_err;
static void wininet_to(HINTERNET h)
{
	DWORD t;
	if (g_resolving) {
		t = 2500; InternetSetOptionA(h, INTERNET_OPTION_CONNECT_TIMEOUT, &t, sizeof t);
		t = 3500; InternetSetOptionA(h, INTERNET_OPTION_SEND_TIMEOUT, &t, sizeof t);
		t = 4500; InternetSetOptionA(h, INTERNET_OPTION_RECEIVE_TIMEOUT, &t, sizeof t);
		return;
	}
	t = 4500; InternetSetOptionA(h, INTERNET_OPTION_CONNECT_TIMEOUT, &t, sizeof t);
	t = 9000; InternetSetOptionA(h, INTERNET_OPTION_SEND_TIMEOUT, &t, sizeof t);
	t = 9000; InternetSetOptionA(h, INTERNET_OPTION_RECEIVE_TIMEOUT, &t, sizeof t);
}
static unsigned char *win_http_ua(const char *url, const char *extra_hdr, size_t *outlen, const char *ua)
{
	HINTERNET hi, hu; unsigned char *buf = NULL, tmp[8192];
	size_t cap = 0, n = 0; DWORD got = 0;
	{ if (on_ui()) g_net_block++; }
	hi = InternetOpenA(ua ? ua : UA_M, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
	if (!hi) { g_http_last_err = (int)GetLastError(); { if (on_ui()) g_net_block--; } return NULL; }
	wininet_to(hi);
	ui_pump();
	hu = InternetOpenUrlA(hi, url, extra_hdr, extra_hdr ? (DWORD)strlen(extra_hdr) : 0,
			      INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
	if (!hu) { g_http_last_err = (int)GetLastError(); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return NULL; }
	wininet_to(hu);
	g_http_last_err = 0;
	for (;;) {
		ui_pump();
		if (g_resolving && g_resolve_cancel) break;
		if (!InternetReadFile(hu, tmp, (DWORD)sizeof(tmp), &got) || got == 0) break;
		if (n + got + 1 > cap) { size_t nc = cap ? cap * 2 : 65536; while (nc < n + got + 1) nc *= 2; buf = realloc(buf, nc); if (!buf) break; cap = nc; }
		memcpy(buf + n, tmp, got); n += got;
	}
	InternetCloseHandle(hu);
	InternetCloseHandle(hi);
	{ if (on_ui()) g_net_block--; }
	if (g_resolving && g_resolve_cancel) { free(buf); return NULL; }
	if (!buf) return NULL;
	buf[n] = 0;
	if (outlen) *outlen = n;
	return buf;
}
static unsigned char *win_http_ua_to(const char *url, const char *extra_hdr, size_t *outlen, const char *ua, DWORD timeout_ms)
{
	HINTERNET hi, hu; unsigned char *buf = NULL, tmp[8192];
	size_t cap = 0, n = 0; DWORD got = 0;
	ULONGLONG t0 = GetTickCount64();
	DWORD to = timeout_ms;
	int timed_out = 0;
	{ if (on_ui()) g_net_block++; }
	hi = InternetOpenA(ua ? ua : UA_M, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
	if (!hi) { g_http_last_err = (int)GetLastError(); { if (on_ui()) g_net_block--; } return NULL; }
	InternetSetOptionA(hi, INTERNET_OPTION_CONNECT_TIMEOUT, &to, sizeof to);
	InternetSetOptionA(hi, INTERNET_OPTION_SEND_TIMEOUT, &to, sizeof to);
	InternetSetOptionA(hi, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, sizeof to);
	ui_pump();
	hu = InternetOpenUrlA(hi, url, extra_hdr, extra_hdr ? (DWORD)strlen(extra_hdr) : 0,
			      INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
	if (!hu) { g_http_last_err = (int)GetLastError(); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return NULL; }
	InternetSetOptionA(hu, INTERNET_OPTION_CONNECT_TIMEOUT, &to, sizeof to);
	InternetSetOptionA(hu, INTERNET_OPTION_SEND_TIMEOUT, &to, sizeof to);
	InternetSetOptionA(hu, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, sizeof to);
	g_http_last_err = 0;
	for (;;) {
		ui_pump();
		if (GetTickCount64() - t0 >= (ULONGLONG)timeout_ms) { timed_out = 1; break; }
		if (!InternetReadFile(hu, tmp, (DWORD)sizeof(tmp), &got) || got == 0) break;
		if (n + got + 1 > cap) { size_t nc = cap ? cap * 2 : 65536; while (nc < n + got + 1) nc *= 2; buf = realloc(buf, nc); if (!buf) break; cap = nc; }
		memcpy(buf + n, tmp, got); n += got;
	}
	if (GetTickCount64() - t0 >= (ULONGLONG)timeout_ms) timed_out = 1;
	InternetCloseHandle(hu);
	InternetCloseHandle(hi);
	{ if (on_ui()) g_net_block--; }
	if (timed_out || !buf) { if (timed_out) g_http_last_err = 12002; free(buf); return NULL; }
	buf[n] = 0;
	if (outlen) *outlen = n;
	return buf;
}
static unsigned char *win_http(const char *url, const char *extra_hdr, size_t *outlen)
{
	return win_http_ua(url, extra_hdr, outlen, UA_M);
}
static unsigned char *win_http_post(const char *url, const char *body, const char *extra_hdr, size_t *outlen, const char *ua)
{
	HINTERNET hi = NULL, hc = NULL, hr = NULL; unsigned char *buf = NULL, tmp[8192];
	size_t cap = 0, n = 0; DWORD got = 0; const char *p, *slash; char host[200], path[1400]; int secure = 0; WORD port = 80;
	if (!strncmp(url, "https://", 8)) { p = url + 8; secure = 1; port = 443; }
	else if (!strncmp(url, "http://", 7)) { p = url + 7; }
	else return NULL;
	slash = strchr(p, '/');
	if (!slash) return NULL;
	if ((size_t)(slash - p) >= sizeof host) return NULL;
	memcpy(host, p, (size_t)(slash - p)); host[slash - p] = 0;
	snprintf(path, sizeof path, "%s", slash);
	g_http_last_err = 0;
	{ if (on_ui()) g_net_block++; }
	hi = InternetOpenA(ua ? ua : UA_D, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
	if (!hi) { g_http_last_err = (int)GetLastError(); { if (on_ui()) g_net_block--; } return NULL; }
	wininet_to(hi);
	ui_pump();
	hc = InternetConnectA(hi, host, port, NULL, NULL, INTERNET_SERVICE_HTTP, 0, 0);
	if (!hc) { g_http_last_err = (int)GetLastError(); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return NULL; }
	ui_pump();
	hr = HttpOpenRequestA(hc, "POST", path, NULL, NULL, NULL,
		INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | (secure ? INTERNET_FLAG_SECURE : 0), 0);
	if (!hr) { g_http_last_err = (int)GetLastError(); InternetCloseHandle(hc); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return NULL; }
	wininet_to(hr);
	if (!HttpSendRequestA(hr, extra_hdr, extra_hdr ? (DWORD)strlen(extra_hdr) : 0, (LPVOID)body, (DWORD)strlen(body))) {
		g_http_last_err = (int)GetLastError();
		InternetCloseHandle(hr); InternetCloseHandle(hc); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return NULL;
	}
	for (;;) {
		ui_pump();
		if (!InternetReadFile(hr, tmp, (DWORD)sizeof(tmp), &got) || got == 0) break;
		if (n + got + 1 > cap) { size_t nc = cap ? cap * 2 : 8192; while (nc < n + got + 1) nc *= 2; buf = realloc(buf, nc); if (!buf) break; cap = nc; }
		memcpy(buf + n, tmp, got); n += got;
	}
	InternetCloseHandle(hr); InternetCloseHandle(hc); InternetCloseHandle(hi);
	{ if (on_ui()) g_net_block--; }
	if (!buf) return NULL;
	buf[n] = 0; if (outlen) *outlen = n;
	return buf;
}
#elif defined(PLAT_ANDROID)
/* jni bridge: Java side (BiliActivity.httpGet) does HttpURLConnection */
static JavaVM *g_vm;
static jobject g_act;
static jmethodID g_m_http, g_m_post, g_m_play, g_m_playlive, g_m_stop, g_m_size, g_m_set, g_m_playlocal, g_m_filesdir, g_m_input, g_m_istv;

static int rv_pgc_mode;
static long long rv_pgc_ep, rv_pgc_cid;
static char rv_pgc_bvid[24];

static void *rv_thread(void *arg)
{
	char bvid[20], *a = NULL, *v = NULL;
	if (rv_pgc_mode) {
		if (arg) free(arg);
		v = pgc_play_urls(rv_pgc_ep, rv_pgc_bvid, rv_pgc_cid, &a);
	} else if (rv_live_mode) {
		if (arg) free(arg);
		v = live_playurl_fetch(rv_live_roomid, 1);
		if (!v) v = live_playurl_fetch(rv_live_roomid, 0);
	} else {
		snprintf(bvid, sizeof(bvid), "%s", (const char *)arg);
		free(arg);
		v = play_urls(bvid, g_rv_cid, &a);
	}
	pthread_mutex_lock(&rv_mu);
	rv_vurl = v; rv_aurl = a;
	pthread_mutex_unlock(&rv_mu);
	rv_state = 2;
	return NULL;
}

static void rv_start(const char *bvid, long long cid)
{
	char *arg = malloc(20);
	if (!arg) return;
	snprintf(arg, 20, "%s", bvid);
	g_rv_cid = cid;
	rv_live_mode = 0; rv_pgc_mode = 0;
	pthread_mutex_lock(&rv_mu);
	free(rv_vurl); rv_vurl = NULL;
	free(rv_aurl); rv_aurl = NULL;
	pthread_mutex_unlock(&rv_mu);
	rv_cancel = 0;
	rv_state = 1;
	if (pthread_create(&rv_th, NULL, rv_thread, arg) != 0) { free(arg); rv_state = 0; }
}

static void rv_start_live(long long roomid)
{
	pthread_mutex_lock(&rv_mu);
	free(rv_vurl); rv_vurl = NULL;
	free(rv_aurl); rv_aurl = NULL;
	pthread_mutex_unlock(&rv_mu);
	rv_live_roomid = roomid;
	rv_live_mode = 1; rv_pgc_mode = 0;
	rv_cancel = 0;
	rv_state = 1;
	if (pthread_create(&rv_th, NULL, rv_thread, NULL) != 0) { rv_state = 0; }
}

static void rv_start_pgc(long long ep_id, const char *bvid, long long cid)
{
	rv_pgc_mode = 1; rv_live_mode = 0;
	rv_pgc_ep = ep_id; rv_pgc_cid = cid;
	snprintf(rv_pgc_bvid, sizeof rv_pgc_bvid, "%s", bvid ? bvid : "");
	pthread_mutex_lock(&rv_mu);
	free(rv_vurl); rv_vurl = NULL;
	free(rv_aurl); rv_aurl = NULL;
	pthread_mutex_unlock(&rv_mu);
	rv_cancel = 0;
	rv_state = 1;
	if (pthread_create(&rv_th, NULL, rv_thread, NULL) != 0) { rv_state = 0; }
}

static JNIEnv *j_env(void)
{
	JNIEnv *env = NULL;
	if (!g_vm) return NULL;
	if ((*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_6) == JNI_OK) return env;
	if ((*g_vm)->AttachCurrentThread(g_vm, &env, NULL) == JNI_OK) return env;
	return NULL;
}

static unsigned char *j_http(const char *url, const char *hdr, size_t *outlen)
{
	JNIEnv *env = j_env();
	jstring ju, jh;
	jbyteArray arr;
	jsize n;
	unsigned char *buf;
	if (!env || !g_act || !g_m_http) return NULL;
	ju = (*env)->NewStringUTF(env, url);
	jh = (*env)->NewStringUTF(env, hdr ? hdr : "");
	arr = (jbyteArray)(*env)->CallObjectMethod(env, g_act, g_m_http, ju, jh);
	if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); arr = NULL; }
	buf = NULL;
	if (arr) {
		n = (*env)->GetArrayLength(env, arr);
		buf = (unsigned char *)malloc((size_t)n + 1);
		if (buf) {
			(*env)->GetByteArrayRegion(env, arr, 0, n, (jbyte *)buf);
			buf[n] = 0;
			if (outlen) *outlen = (size_t)n;
		}
		(*env)->DeleteLocalRef(env, arr);
	}
	(*env)->DeleteLocalRef(env, ju);
	(*env)->DeleteLocalRef(env, jh);
	return buf;
}

static char *j_get_cookie(void)
{
	JNIEnv *env = j_env();
	jmethodID mid;
	jstring js;
	const char *u;
	char *r;
	if (!env || !g_act) return NULL;
	{
		jclass cls = (*env)->GetObjectClass(env, g_act);
		mid = (*env)->GetMethodID(env, cls, "getCookie", "()Ljava/lang/String;");
		if (!mid) { (*env)->ExceptionClear(env); return NULL; }
		js = (jstring)(*env)->CallObjectMethod(env, g_act, mid);
		if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return NULL; }
		if (!js) return NULL;
		u = (*env)->GetStringUTFChars(env, js, NULL);
		r = u ? strdup(u) : NULL;
		if (u) (*env)->ReleaseStringUTFChars(env, js, u);
		return r;
	}
}

static unsigned char *j_http_post(const char *url, const char *body, const char *hdr, size_t *outlen)
{
	JNIEnv *env = j_env();
	jstring ju, jb, jh;
	jbyteArray arr;
	jsize n;
	unsigned char *buf;
	if (!env || !g_act || !g_m_post) return NULL;
	ju = (*env)->NewStringUTF(env, url);
	jb = (*env)->NewStringUTF(env, body ? body : "");
	jh = (*env)->NewStringUTF(env, hdr ? hdr : "");
	arr = (jbyteArray)(*env)->CallObjectMethod(env, g_act, g_m_post, ju, jb, jh);
	if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); arr = NULL; }
	buf = NULL;
	if (arr) {
		n = (*env)->GetArrayLength(env, arr);
		buf = (unsigned char *)malloc((size_t)n + 1);
		if (buf) {
			(*env)->GetByteArrayRegion(env, arr, 0, n, (jbyte *)buf);
			buf[n] = 0;
			if (outlen) *outlen = (size_t)n;
		}
		(*env)->DeleteLocalRef(env, arr);
	}
	(*env)->DeleteLocalRef(env, ju);
	(*env)->DeleteLocalRef(env, jb);
	(*env)->DeleteLocalRef(env, jh);
	return buf;
}

static void j_play_video(const char *vurl, const char *hdr, const char *aurl, int token)
{
	JNIEnv *env = j_env();
	jstring j1, j2, j3;
	if (!env || !g_act || !g_m_play) return;
	j1 = (*env)->NewStringUTF(env, vurl);
	j2 = (*env)->NewStringUTF(env, hdr ? hdr : "");
	j3 = (*env)->NewStringUTF(env, aurl ? aurl : "");
	(*env)->CallVoidMethod(env, g_act, g_m_play, j1, j2, j3, (jint)token);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, j1);
	(*env)->DeleteLocalRef(env, j2);
	(*env)->DeleteLocalRef(env, j3);
}

static void j_play_live(const char *vurl, const char *hdr, const char *title, int token)
{
	JNIEnv *env = j_env();
	jstring j1, j2, j3;
	if (!env || !g_act || !g_m_playlive) return;
	j1 = (*env)->NewStringUTF(env, vurl ? vurl : "");
	j2 = (*env)->NewStringUTF(env, hdr ? hdr : "");
	j3 = (*env)->NewStringUTF(env, title ? title : "");
	(*env)->CallVoidMethod(env, g_act, g_m_playlive, j1, j2, j3, (jint)token);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, j1);
	(*env)->DeleteLocalRef(env, j2);
	(*env)->DeleteLocalRef(env, j3);
}

static void j_play_local(const char *path, const char *title, long long cid, int token)
{
	JNIEnv *env = j_env();
	jstring j1, j2;
	if (!env || !g_act || !g_m_playlocal) return;
	j1 = (*env)->NewStringUTF(env, path);
	j2 = (*env)->NewStringUTF(env, title ? title : "");
	(*env)->CallVoidMethod(env, g_act, g_m_playlocal, j1, j2, (jlong)cid, (jint)token);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, j1);
	(*env)->DeleteLocalRef(env, j2);
}

static void j_stop_video(void)
{
	JNIEnv *env = j_env();
	if (!env || !g_act || !g_m_stop) return;
	(*env)->CallVoidMethod(env, g_act, g_m_stop);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

static void j_open_settings(void)
{
	JNIEnv *env = j_env();
	if (!env || !g_act || !g_m_set) return;
	(*env)->CallVoidMethod(env, g_act, g_m_set);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

static void open_lang_sheet(int with_close) { (void)with_close; j_open_settings(); }

static int j_window_size(int *w, int *h)
{
	JNIEnv *env = j_env();
	jintArray arr;
	jint tmp[2] = { 0, 0 };
	if (!env || !g_act || !g_m_size) return -1;
	arr = (jintArray)(*env)->CallObjectMethod(env, g_act, g_m_size);
	if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return -1; }
	if (arr) {
		(*env)->GetIntArrayRegion(env, arr, 0, 2, tmp);
		(*env)->DeleteLocalRef(env, arr);
	}
	if (tmp[0] > 0 && tmp[1] > 0) { *w = tmp[0]; *h = tmp[1]; return 0; }
	return -1;
}

/* called from java player thread when playback ends/aborts */
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeVideoEnded(JNIEnv *env, jclass cls, jint token)
{
	(void)env; (void)cls;
	if (token != (jint)g_my_token) return; /* stale session, ignore */
	g_video_ended = 1;
}

/* controls: stop / switch page. the java side owns the player, the ui state is ours */
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeStopPlayback(JNIEnv *env, jclass cls)
{
	(void)env; (void)cls;
	j_stop_video();
	g_playing = 0;
	g_video_ended = 0;
	g_play_err[0] = 0;
	g_play_err_t = 0;
	rv_cancel = 1;
	state = ST_LIST;
	g_dirty = 1;
}

JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativePlayPart(JNIEnv *env, jclass cls, jlong cid, jstring jtitle)
{
	const char *t;
	(void)cls;
	if (cid <= 0) return;
	j_stop_video();
	if (jtitle && (t = (*env)->GetStringUTFChars(env, jtitle, NULL)) != NULL) {
		snprintf(rv_title, sizeof(rv_title), "%s", t);
		(*env)->ReleaseStringUTFChars(env, jtitle, t);
	}
	g_playing = 0;
	g_video_ended = 0;
	g_play_err[0] = 0;
	g_play_err_t = 0;
	state = ST_PLAY;
	rv_start(g_cur_bvid, (long long)cid);
	g_dirty = 1;
}

JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeSetLang(JNIEnv *env, jclass cls, jint lang)
{
	(void)env; (void)cls;
	if (lang < 0 || lang > 5) lang = 0;
	g_lang = (int)lang;
	lay_invalidate();
	g_dirty = 1;
}

JNIEXPORT jstring JNICALL Java_org_damnsmall_bili_BiliActivity_nativeBvid(JNIEnv *env, jclass cls)
{
	(void)cls;
	return (*env)->NewStringUTF(env, g_cur_bvid);
}

JNIEXPORT jlong JNICALL Java_org_damnsmall_bili_BiliActivity_nativeCid(JNIEnv *env, jclass cls)
{
	(void)env; (void)cls;
	return (jlong)g_cur_cid;
}
JNIEXPORT jstring JNICALL Java_org_damnsmall_bili_BiliActivity_nativeTitle(JNIEnv *env, jclass cls)
{
	(void)cls;
	return (*env)->NewStringUTF(env, rv_title);
}

JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativePlayError(JNIEnv *env, jclass cls, jint token, jstring jmsg)
{
	const char *m;
	(void)cls;
	if (token != (jint)g_my_token) return;
	m = jmsg ? (*env)->GetStringUTFChars(env, jmsg, NULL) : NULL;
	if (m) {
		snprintf(g_play_err, sizeof(g_play_err), "%s", m);
		g_play_err_t = (int)time(NULL);
		(*env)->ReleaseStringUTFChars(env, jmsg, m);
	}
}
#endif

/* ---------------- shell / net ---------------- */
#ifndef PLAT_ANDROID /* android has no popen; api_get uses j_http there */
static char *sh(const char *fmt, ...)
{
	char cmd[4096]; char *b; size_t n = 0, cap = 8192; va_list ap; FILE *p;
	va_start(ap, fmt); vsnprintf(cmd, sizeof(cmd), fmt, ap); va_end(ap);
	p = POPEN(cmd, PMODE); if (!p) return NULL;
	b = malloc(cap); if (!b) { pclose(p); return NULL; }
	while (!feof(p)) { if (n + 4096 >= cap) { cap *= 2; if (cap > (4u<<20)) break; b = realloc(b, cap); if (!b) { pclose(p); return NULL; } } n += fread(b + n, 1, 4096, p); }
	b[n] = 0; pclose(p); return b;
}
#endif /* !PLAT_ANDROID */

static char g_b3[80], g_b4[200], g_wbi[33];
static char g_cookie[900];        /* logged-in cookie: SESSDATA=..; bili_jct=..; ... */
static char g_login_uname[80];    /* who is logged in (empty = not logged in) */
#ifdef PLAT_ANDROID
static char *j_get_cookie(void);
static void login_load_cookie(void) { char *c = j_get_cookie(); g_cookie[0] = 0; if (c) { snprintf(g_cookie, sizeof g_cookie, "%s", c); free(c); } }
static void login_save_cookie(void) { /* Android persists the cookie in SharedPreferences */ }
#endif

static char *api_get(const char *url)
{
#ifdef PLAT_WIN
	char hdr[1500];
	size_t n = 0;
	unsigned char *b;
	snprintf(hdr, sizeof(hdr), "Referer: %s\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", REF, g_b3, g_b4, g_cookie);
	b = win_http(url, hdr, &n);
	if (!b) fprintf(stderr, "http fail: %s\n", url);
	return (char *)b;
#elif defined(PLAT_ANDROID)
	{
		char hdr[640];
		size_t n = 0;
		snprintf(hdr, sizeof(hdr), "Referer: %s\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", REF, g_b3, g_b4, g_cookie);
		return (char *)j_http(url, hdr, &n);
	}
#else
	return sh(CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e '%s' -H 'Cookie: buvid3=%s; buvid4=%s' '%s' 2>/dev/null",
		  UA_M, REF, g_b3, g_b4, url);
#endif
}

static char *api_get_ua(const char *url, const char *ua)
{
#ifdef PLAT_WIN
	char hdr[1500];
	size_t n = 0;
	unsigned char *b;
	(void)ua;
	snprintf(hdr, sizeof(hdr), "Referer: %s\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", REF, g_b3, g_b4, g_cookie);
	b = win_http_ua(url, hdr, &n, ua ? ua : UA_M);
	if (!b) fprintf(stderr, "http fail: %s\n", url);
	return (char *)b;
#else
	(void)ua;
	return api_get(url);
#endif
}

/* GET with a custom Referer (live/search endpoints care about it) */
static char *api_get_ref(const char *url, const char *ref)
{
#ifdef PLAT_WIN
	char hdr[1500];
	size_t n = 0;
	unsigned char *b;
	snprintf(hdr, sizeof(hdr), "Referer: %s\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", ref ? ref : REF, g_b3, g_b4, g_cookie);
	b = win_http(url, hdr, &n);
	if (!b) fprintf(stderr, "http fail: %s\n", url);
	return (char *)b;
#elif defined(PLAT_ANDROID)
	{
		char hdr[640];
		size_t n = 0;
		snprintf(hdr, sizeof(hdr), "Referer: %s\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", ref ? ref : REF, g_b3, g_b4, g_cookie);
		return (char *)j_http(url, hdr, &n);
	}
#else
	return sh(CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e '%s' -H 'Cookie: buvid3=%s; buvid4=%s' '%s' 2>/dev/null",
		  UA_M, ref ? ref : REF, g_b3, g_b4, url);
#endif
}

/* POST application/x-www-form-urlencoded; returns body (malloc) */
static char *api_post(const char *url, const char *body, const char *extra_hdr)
{
#ifdef PLAT_WIN
	char hdr[1500];
	size_t n = 0;
	snprintf(hdr, sizeof hdr, "Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\nReferer: https://passport.bilibili.com/\r\nOrigin: https://passport.bilibili.com\r\nUser-Agent: %s\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n%s", UA_D, g_b3, g_b4, g_cookie, extra_hdr ? extra_hdr : "");
	return (char *)win_http_post(url, body, hdr, &n, UA_D);
#elif defined(PLAT_ANDROID)
	{
		char hdr[700]; size_t n = 0;
		snprintf(hdr, sizeof hdr, "Content-Type: application/x-www-form-urlencoded\r\nReferer: https://passport.bilibili.com/\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", g_b3, g_b4, g_cookie);
		(void)extra_hdr;
		return (char *)j_http_post(url, body, hdr, &n);
	}
#else
	char cmd[4096];
	(void)extra_hdr;
	snprintf(cmd, sizeof cmd, CURL " -sS --connect-timeout 4 -m 20 -A '%s' -H 'Content-Type: application/x-www-form-urlencoded' -H 'Referer: https://passport.bilibili.com/' --data-binary '%s' '%s' 2>/dev/null", UA_D, body, url);
	return sh("%s", cmd);
#endif
}

static void unesc(char *s)
{
	char *d = s;
	while (*s) {
		if (*s == '\\') {
			s++;
			if (*s == 'u') { unsigned v = 0; int k; for (k = 1; k <= 4; k++) { char c = s[k]; v <<= 4; if (c>='0'&&c<='9') v|=c-'0'; else if (c>='a'&&c<='f') v|=c-'a'+10; else if (c>='A'&&c<='F') v|=c-'A'+10; } *d++=(char)v; s+=5; }
			else if (*s == '/') { *d++ = '/'; s++; }
			else if (*s == 'n') { *d++ = '\n'; s++; }
			else if (*s == 't') { *d++ = '\t'; s++; }
			else *d++ = *s++;
		} else *d++ = *s++;
	}
	*d = 0;
}

static char *jstr(const char *doc, const char *key, int from)
{
	char pat[64]; const char *p = doc + from, *e; char *o; size_t n;
	snprintf(pat, sizeof(pat), "\"%s\":", key);
	if ((p = strstr(p, pat)) == NULL) return NULL;
	p += strlen(pat);
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
	if (*p != '"') return NULL;
	p++; e = p;
	while (*e) { if (*e == '\\' && e[1]) { e += 2; continue; } if (*e == '"') break; e++; }
	n = (size_t)(e - p); o = malloc(n + 1); memcpy(o, p, n); o[n] = 0; unesc(o);
	return o;
}

static long long jnum(const char *doc, const char *key, int from)
{
	char pat[64]; const char *p = doc + from;
	snprintf(pat, sizeof(pat), "\"%s\":", key);
	if ((p = strstr(p, pat)) == NULL) return -1;
	p += strlen(pat); while (*p == ' ' || *p == '"') p++;
	return atoll(p);
}

static int jbool(const char *doc, const char *key, int from)
{
	char pat[64]; const char *p = doc + from;
	snprintf(pat, sizeof(pat), "\"%s\":", key);
	if ((p = strstr(p, pat)) == NULL) return 0;
	p += strlen(pat);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	return !strncmp(p, "true", 4);
}

/* TV mode: never expose bangumi/PGC, paid videos/courses or charging-exclusive items. */
static int tv_json_blocked(const char *b)
{
	if (!tv_mode() || !b) return 0;
	if (jbool(b, "is_pgc", 0) || jbool(b, "is_upower_exclusive", 0) || jbool(b, "is_paid", 0)) return 1;
	if (jnum(b, "is_pay", 0) > 0 || jnum(b, "is_charge", 0) > 0 || jnum(b, "pay", 0) > 0) return 1;
	if (strstr(b, "\"goto\":\"bangumi\"") || strstr(b, "\"goto\":\"movie\"") || strstr(b, "\"goto\":\"pgc\"") || strstr(b, "\"goto\":\"cheese\"") || strstr(b, "\"type\":\"media_bangumi\"") || strstr(b, "\"redirect_url\":\"http")) return 1;
	return 0;
}

/* wbi */
static const int MIX[64] = { 46,47,18,2,53,8,23,32,15,50,10,31,58,3,45,35,27,43,5,49,33,9,42,19,29,28,14,39,12,38,41,13,37,48,7,16,24,55,40,61,26,17,0,1,60,51,30,4,22,25,54,21,56,59,6,63,57,62,11,36,20,34,44,52 };

static void wbi_key_from(const char *u, char *o)
{
	const char *s = strrchr(u, '/'), *d;
	if (!s) { o[0] = 0; return; }
	s++; d = strchr(s, '.'); if (!d) d = s + strlen(s);
	memcpy(o, s, (size_t)(d - s) < 32 ? (size_t)(d - s) : 32); o[32] = 0;
}

/* ---------------- md5 (built-in: no md5sum, works on windows too) ---------------- */
typedef struct { unsigned st[4]; unsigned long long len; unsigned char buf[64]; } MD5C;

static const unsigned MD5K[64] = {
	0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
	0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
	0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
	0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
	0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
	0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
	0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
	0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
};
static const unsigned char MD5S[64] = {
	7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
	5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
	4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
	6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
};

#define ROTL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void md5_block(MD5C *c, const unsigned char *p)
{
	unsigned a = c->st[0], b = c->st[1], cc = c->st[2], d = c->st[3], i, f, g, t, m;
	for (i = 0; i < 64; i++) {
		if (i < 16) { f = (b & cc) | (~b & d); g = i; }
		else if (i < 32) { f = (d & b) | (~d & cc); g = (5 * i + 1) & 15; }
		else if (i < 48) { f = b ^ cc ^ d; g = (3 * i + 5) & 15; }
		else { f = cc ^ (b | ~d); g = (7 * i) & 15; }
		m = (unsigned)p[g * 4] | ((unsigned)p[g * 4 + 1] << 8) | ((unsigned)p[g * 4 + 2] << 16) | ((unsigned)p[g * 4 + 3] << 24);
		t = d; d = cc; cc = b;
		b = b + ROTL(a + f + MD5K[i] + m, MD5S[i]);
		a = t;
	}
	c->st[0] += a; c->st[1] += b; c->st[2] += cc; c->st[3] += d;
}

static void md5_init(MD5C *c)
{
	c->st[0] = 0x67452301; c->st[1] = 0xefcdab89; c->st[2] = 0x98badcfe; c->st[3] = 0x10325476;
	c->len = 0;
}

static void md5_feed(MD5C *c, const unsigned char *p, size_t n)
{
	size_t off = (size_t)(c->len & 63), i;
	c->len += n;
	if (off) {
		size_t need = 64 - off;
		if (n < need) { memcpy(c->buf + off, p, n); return; }
		memcpy(c->buf + off, p, need);
		md5_block(c, c->buf);
		p += need; n -= need;
	}
	for (i = 0; i + 64 <= n; i += 64) md5_block(c, p + i);
	if (n - i) memcpy(c->buf, p + i, n - i);
}

static void md5_done(MD5C *c, char out[33])
{
	unsigned char pad[128], dig[16];
	size_t off = (size_t)(c->len & 63), pl, i;
	unsigned long long bits = c->len * 8;
	pl = (off < 56) ? (56 - off) : (120 - off);
	memset(pad, 0, sizeof(pad));
	pad[0] = 0x80;
	for (i = 0; i < 8; i++) pad[pl + i] = (unsigned char)((bits >> (8 * i)) & 255);
	md5_feed(c, pad, pl + 8);
	for (i = 0; i < 4; i++) {
		dig[i * 4 + 0] = (unsigned char)(c->st[i] & 255);
		dig[i * 4 + 1] = (unsigned char)((c->st[i] >> 8) & 255);
		dig[i * 4 + 2] = (unsigned char)((c->st[i] >> 16) & 255);
		dig[i * 4 + 3] = (unsigned char)((c->st[i] >> 24) & 255);
	}
	for (i = 0; i < 16; i++) {
		unsigned hi = dig[i] >> 4, lo = dig[i] & 15;
		out[i * 2] = (char)(hi < 10 ? '0' + hi : 'a' + hi - 10);
		out[i * 2 + 1] = (char)(lo < 10 ? '0' + lo : 'a' + lo - 10);
	}
	out[32] = 0;
}

static void md5hex(const char *s, char out[33])
{
	MD5C c;
	md5_init(&c);
	md5_feed(&c, (const unsigned char *)s, strlen(s));
	md5_done(&c, out);
}

static int boot_api(void)
{
	char *d, *img, *sub, k1[33], k2[33]; int i;
	login_load_cookie();
	d = api_get("https://api.bilibili.com/x/frontend/finger/spi");
	if (d) { char *v = jstr(d, "b_3", 0); if (v) { snprintf(g_b3, sizeof(g_b3), "%s", v); free(v); } v = jstr(d, "b_4", 0); if (v) { snprintf(g_b4, sizeof(g_b4), "%s", v); free(v); } free(d); }
	d = api_get("https://api.bilibili.com/x/web-interface/nav");
	if (!d) return -1;
	img = jstr(d, "img_url", 0); sub = jstr(d, "sub_url", 0);
	if (img && sub) { char raw[80]; wbi_key_from(img, k1); wbi_key_from(sub, k2); snprintf(raw, sizeof(raw), "%s%s", k1, k2); for (i = 0; i < 32; i++) g_wbi[i] = raw[MIX[i]]; g_wbi[32] = 0; }
	{ char *u = jstr(d, "uname", 0); if (u) { if (strstr(d, "\"isLogin\":true")) snprintf(g_login_uname, sizeof g_login_uname, "%s", u); free(u); } }
	{ long long dm = jnum(d, "mid", 0); if (dm > 0) g_my_mid = dm; }
	free(img); free(sub); free(d);
	return g_wbi[0] ? 0 : -1;
}

/* ---------------- thumb ---------------- */
#define THW 152
#define THH 86

static unsigned char *thumb(const char *url, int *outw, int *outh)
{
	unsigned char *src, *dst; int w, h, n, x, y;
	if (!url || !url[0]) return NULL;
#ifdef PLAT_WIN
	{
		size_t bits = 0;
		char hdr[300];
		unsigned char *raw;
		snprintf(hdr, sizeof(hdr), "Referer: %s\r\n", REF);
		raw = win_http(url, hdr, &bits);
		if (!raw) return NULL;
		src = stbi_load_from_memory(raw, (int)bits, &w, &h, &n, 3);
		free(raw);
	}
#elif defined(PLAT_ANDROID)
	{
		size_t bits = 0;
		char hdr[300];
		unsigned char *raw;
		snprintf(hdr, sizeof(hdr), "Referer: %s\r\n", REF);
		raw = j_http(url, hdr, &bits);
		if (!raw) return NULL;
		src = stbi_load_from_memory(raw, (int)bits, &w, &h, &n, 3);
		free(raw);
	}
#else
	char cmd[1024];
	snprintf(cmd, sizeof(cmd), CURL " -sSL --connect-timeout 3 -m 8 -A '%s' -e '%s' '%s' -o '%s' 2>/dev/null", UA_M, REF, url, TMPJPG);
	{
		FILE *wp = POPEN(cmd, PMODE);
		char sink[128];
		if (!wp) return NULL;
		while (fread(sink, 1, sizeof(sink), wp) > 0) {}
		PCLOSE(wp);
	}
	src = stbi_load(TMPJPG, &w, &h, &n, 3);
#endif
	if (!src) return NULL;
	dst = malloc(THW * THH * 4);
	if (!dst) { stbi_image_free(src); return NULL; }
	for (y = 0; y < THH; y++) for (x = 0; x < THW; x++) {
		int sx = x * w / THW, sy = y * h / THH, si = (sy * w + sx) * 3, di = (y * THW + x) * 4;
		dst[di] = src[si + 2]; dst[di + 1] = src[si + 1]; dst[di + 2] = src[si]; dst[di + 3] = 255;
	}
	stbi_image_free(src);
	if (outw) *outw = THW;
	if (outh) *outh = THH;
	return dst;
}

/* ---------------- model ---------------- */
typedef struct { char bvid[16]; char title[128]; char pic[220]; char owner[48]; char dur[16]; long long roomid, season_id, ep_id, cid; int is_pgc; unsigned char *th; } Item;

#define MAXI 120
static Item items[MAXI];
static int play_item(Item *it);
static int nitems;
static char page_title[64] = "popular";

/* search results come back with <em class="keyword"> highlighting; strip tags + entities */
static void strip_html(char *s)
{
	char *d = s;
	while (*s) {
		if (*s == '<') { while (*s && *s != '>') s++; if (*s) s++; continue; }
		if (*s == '&') {
			if (!strncmp(s, "&amp;", 5)) { *d++ = '&'; s += 5; continue; }
			if (!strncmp(s, "&lt;", 4)) { *d++ = '<'; s += 4; continue; }
			if (!strncmp(s, "&gt;", 4)) { *d++ = '>'; s += 4; continue; }
			if (!strncmp(s, "&quot;", 6)) { *d++ = '"'; s += 6; continue; }
			if (!strncmp(s, "&#39;", 5)) { *d++ = '\''; s += 5; continue; }
		}
		*d++ = *s++;
	}
	*d = 0;
}

static void list_item_add(const char *json, int a, int b)
{
	char *buf;
	int n = b - a;
	if (n <= 0 || nitems >= MAXI) return;
	buf = malloc((size_t)n + 1);
	if (!buf) return;
	memcpy(buf, json + a, (size_t)n);
	buf[n] = 0;
	if (tv_json_blocked(buf)) { free(buf); return; }
	{
		char *bv = jstr(buf, "bvid", 0), *ti = jstr(buf, "title", 0), *pi = jstr(buf, "pic", 0);
		char *ow = NULL, *du = jstr(buf, "duration", 0);
		{
			const char *oo = strstr(buf, "\"owner\":{");
			if (oo) ow = jstr(buf, "name", (int)(oo - buf));
		}
		if (!ow) ow = jstr(buf, "author", 0);
		if (!ow) ow = jstr(buf, "name", 0);
		if (!ow) ow = jstr(buf, "owner", 0);
		if (!du) { long long d = jnum(buf, "duration", 0); if (d >= 0) { char bb[16]; int m = (int)(d / 60), s2 = (int)(d % 60); snprintf(bb, sizeof(bb), "%d:%02d", m, s2); du = strdup(bb); } }
		if (bv && bv[0] && ti && ti[0]) {
			Item *it;
			int k, dup = 0;
			for (k = 0; k < nitems; k++) if (!strcmp(items[k].bvid, bv)) { dup = 1; break; }
			if (dup) { free(bv); free(ti); free(pi); free(ow); free(du); free(buf); return; }
			it = &items[nitems++];
			strip_html(ti);
			if (ow) strip_html(ow);
			snprintf(it->bvid, sizeof(it->bvid), "%s", bv);
			snprintf(it->title, sizeof(it->title), "%s", ti);
			snprintf(it->pic, sizeof(it->pic), "%s", pi ? pi : "");
			snprintf(it->owner, sizeof(it->owner), "%s", ow ? ow : "");
			snprintf(it->dur, sizeof(it->dur), "%s", du ? du : "");
			it->roomid = 0; it->season_id = 0; it->ep_id = 0; it->cid = 0; it->is_pgc = 0;
			it->th = NULL;
			if (it->pic[0] == '/' && it->pic[1] == '/') { char t[220]; snprintf(t, sizeof(t), "https:%s", it->pic); snprintf(it->pic, sizeof(it->pic), "%s", t); }
		}
		free(bv); free(ti); free(pi); free(ow); free(du);
	}
	free(buf);
}

/* end of the JSON object/array that starts at *s (skips quoted strings) */
static const char *json_obj_end(const char *s)
{
	int depth = 0;
	const char *p = s;
	while (*p) {
		if (*p == '"') {
			p++;
			while (*p) {
				if (*p == '\\' && p[1]) { p += 2; continue; }
				if (*p == '"') { p++; break; }
				p++;
			}
			continue;
		}
		if (*p == '{' || *p == '[') depth++;
		else if (*p == '}' || *p == ']') { depth--; if (depth <= 0) return p + 1; }
		p++;
	}
	return p;
}

/* NOTE: the two list apis put "bvid" in completely different places inside an
 * item object (search: near the front; popular: at the very END, after
 * title/pic/owner/duration).  Searching forward from the "bvid" offset made
 * every popular row show the NEXT item's title/cover/uploader — tapping a row
 * then played a different video than the one you saw.  So cut out each item
 * object first (brace matching, string aware) and parse inside it. */
#ifdef PLAT_WIN
static CRITICAL_SECTION g_th_cs; static int g_th_cs_on; static volatile int g_th_gen; static int g_th_started;
static void thumb_async_kick(void);
static void th_lock(void) { if (!g_th_cs_on) { InitializeCriticalSection(&g_th_cs); g_th_cs_on = 1; } EnterCriticalSection(&g_th_cs); }
static void th_unlock(void) { LeaveCriticalSection(&g_th_cs); }
#endif
static int g_page_no = 1, g_loading_more, g_no_more;
static int g_rec_idx = 1;
static int rec_feed_url(int idx, char *url, size_t ulen)
{
	if (g_wbi[0]) {
		char params[900], sig[960], rid[33];
		long wts = (long)time(NULL);
		/* alphabetical key order is required for wbi signing */
		snprintf(params, sizeof params, "brush=0&feed_version=V8&fetch_row=1&fresh_idx=%d&fresh_idx_1h=%d&homepage_ver=1&ps=12&web_location=1430650&wts=%ld&y_num=4", idx, idx, wts);
		snprintf(sig, sizeof sig, "%s%s", params, g_wbi); md5hex(sig, rid);
		snprintf(url, ulen, "https://api.bilibili.com/x/web-interface/wbi/index/top/feed/rcmd?%s&w_rid=%s", params, rid);
	} else {
		snprintf(url, ulen, "https://api.bilibili.com/x/web-interface/index/top/feed/rcmd?web_location=1430650&y_num=4&fresh_type=4&feed_version=V8&fresh_idx_1h=%d&fetch_row=1&fresh_idx=%d&brush=0&homepage_ver=1&ps=12", idx, idx);
	}
	return 1;
}

static int list_load_ex(const char *json, int append)
{
	const char *p, *q;
	int before = append ? nitems : 0;
	if (!append) nitems = 0;
	if (!json) { lay_invalidate(); return 0; }
	p = strstr(json, "\"result\":[");
	if (!p) p = strstr(json, "\"list\":[");
	if (!p) p = strstr(json, "\"item\":[");
	if (!p) p = strstr(json, "\"data\":[");
	if (!p) { lay_invalidate(); return 0; }
	q = strchr(p, '[') + 1;
	while (*q && nitems < MAXI) {
		const char *st, *en;
		while (*q && *q != '{' && *q != ']') q++;
		if (*q != '{') break;
		st = q;
		en = json_obj_end(st);
		list_item_add(json, (int)(st - json), (int)(en - json));
		q = en;
		while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
		if (*q == ']') break;
	}
	lay_invalidate();
	fprintf(stderr, "list: %d items (+%d)\n", nitems, nitems - before);
#ifdef PLAT_WIN
	g_th_gen++;
	thumb_async_kick();
#endif
	return nitems - before;
}

static void list_load(const char *json)
{
	list_load_ex(json, 0);
}

static int thumb_loaded;

static int thumb_next;
static void thumbs_begin(void) { thumb_next = 0; }
/* one cover per call so the ui thread never blocks for long; returns 1 if it fetched */
static int thumbs_step(void)
{
#ifdef PLAT_WIN
	return 0; /* windows: fetched by thumb_thread so the ui thread never waits on the network */
#else
	int cap = nitems < 8 ? nitems : 8;
	if (thumb_next < 0 || thumb_next >= cap) return 0;
	if (!items[thumb_next].th) {
		items[thumb_next].th = thumb(items[thumb_next].pic, NULL, NULL);
		if (items[thumb_next].th) thumb_loaded++;
		lay_invalidate();
	}
	thumb_next++;
	return 1;
#endif
}

#ifdef PLAT_WIN
static DWORD WINAPI thumb_thread(LPVOID a)
{
	int last_gen = -1, idx = 0;
	(void)a;
	for (;;) {
		char url[220], bv[16];
		int gen, n, ihave = 0;
		unsigned char *t = NULL;
		if (g_quit) break;
		th_lock();
		gen = g_th_gen; n = nitems < 60 ? nitems : 60;
		if (gen != last_gen) { last_gen = gen; idx = 0; }
		while (idx < n && items[idx].th) idx++;
		if (idx < n) {
			snprintf(url, sizeof url, "%s", items[idx].pic);
			snprintf(bv, sizeof bv, "%s", items[idx].bvid);
			ihave = 1; idx++;
		}
		th_unlock();
		if (!ihave) { Sleep(60); continue; }
		t = thumb(url, NULL, NULL);
		th_lock();
		if (t && gen == g_th_gen && idx - 1 < nitems && !strcmp(items[idx - 1].bvid, bv) && !items[idx - 1].th) {
			items[idx - 1].th = t;
			thumb_loaded++;
			lay_invalidate();
			if (g_wnd) InvalidateRect(g_wnd, NULL, FALSE);
		} else if (t) free(t);
		th_unlock();
		if (!t) Sleep(120); /* failed: don't spin on a dead url */
	}
	return 0;
}
static void thumb_async_kick(void)
{
	if (g_th_started) return;
	g_th_started = 1;
	{
		HANDLE h = CreateThread(NULL, 0, thumb_thread, NULL, 0, NULL);
		if (h) CloseHandle(h);
	}
}
#endif

/* ---------------- detail page + comments ---------------- */
static int wrap_lines(const char *s, int maxw)
{
	const char *p = s; int ln = 1, cx = 0;
	if (!s || !*s) return 1;
	while (*p) {
		const char *sv = p;
		unsigned cp = u8next(&p);
		int w = (cp >= 0x2e80) ? 16 : 8;
		if (cp == '\n') { ln++; cx = 0; continue; }
		if (cx + w > maxw) { ln++; cx = 0; }
		cx += w;
		(void)sv;
	}
	return ln;
}

static void fmt_count(long long v, char *o, size_t n)
{
	if (v < 0) v = 0;
	if (v >= 100000000LL) snprintf(o, n, LX("%.1f亿", "%.1f hundred million"), (double)v / 100000000.0);
	else if (v >= 10000) snprintf(o, n, LX("%.1f万", "%.1f ten thousand"), (double)v / 10000.0);
	else snprintf(o, n, "%lld", v);
}

/* fetch an image and scale+crop it to dw x dh bgra */
static unsigned char *img_bgra(const char *url, int dw, int dh)
{
	unsigned char *src = NULL, *dst; int w = 0, h = 0, n = 0, x, y;
	double k, cx0, cy0;
	if (!url || !url[0]) return NULL;
#ifdef PLAT_WIN
	{
		size_t bits = 0; char hdr[300]; unsigned char *raw;
		snprintf(hdr, sizeof hdr, "Referer: %s\r\n", REF);
		raw = win_http(url, hdr, &bits);
		if (!raw) return NULL;
		src = stbi_load_from_memory(raw, (int)bits, &w, &h, &n, 3);
		free(raw);
	}
#elif defined(PLAT_ANDROID)
	{
		size_t bits = 0; char hdr[300]; unsigned char *raw;
		snprintf(hdr, sizeof hdr, "Referer: %s\r\n", REF);
		raw = j_http(url, hdr, &bits);
		if (!raw) return NULL;
		src = stbi_load_from_memory(raw, (int)bits, &w, &h, &n, 3);
		free(raw);
	}
#else
	{
		char cmd[1024];
		snprintf(cmd, sizeof(cmd), CURL " -sSL --connect-timeout 4 -m 12 -A '%s' -e '%s' '%s' -o '%s' 2>/dev/null", UA_M, REF, url, TMPJPG);
		if (system(cmd)) {}
		src = stbi_load(TMPJPG, &w, &h, &n, 3);
	}
#endif
	if (!src || w <= 0 || h <= 0) { if (src) stbi_image_free(src); return NULL; }
	dst = malloc((size_t)dw * dh * 4);
	if (!dst) { stbi_image_free(src); return NULL; }
	k = (double)dw / w; if ((double)dh / h > k) k = (double)dh / h;
	cx0 = (w - dw / k) / 2.0; cy0 = (h - dh / k) / 2.0;
	for (y = 0; y < dh; y++) for (x = 0; x < dw; x++) {
		int sx = (int)(cx0 + x / k), sy = (int)(cy0 + y / k), si, di = (y * dw + x) * 4;
		if (sx < 0) sx = 0; if (sx >= w) sx = w - 1;
		if (sy < 0) sy = 0; if (sy >= h) sy = h - 1;
		si = (sy * w + sx) * 3;
		dst[di] = src[si + 2]; dst[di + 1] = src[si + 1]; dst[di + 2] = src[si]; dst[di + 3] = 255;
	}
	stbi_image_free(src);
	return dst;
}

typedef struct {
	char bvid[16];
	long long aid, cid, view, danmaku, reply, like, coin, fav, share, pubdate, duration;
	char title[220], owner[64], desc[800], pic[220];
	unsigned char *cover;
	int loaded, paid;
	long long owner_mid;
} DtInfo;
typedef struct { long long cid; char bvid[16]; char part[80]; long long dur; } DtPage;
static DtPage g_pages[40];
static int g_npages, g_dt_selp, g_pages_scroll, g_pages_totalH;
static char g_dt_msg[100];
static unsigned long long g_dt_msg_t;
static int g_pending_menu, g_pm_x, g_pm_y;

static DtInfo g_dt, g_dt_tmp;
static volatile int g_dt_stage;      /* 0 loading 1 ready(uncommitted) 2 failed(uncommitted) 3 ok 4 failed */
static volatile int g_dt_gen;
static Item g_dt_item;
static int g_play_back = ST_LIST;

static void dt_fetch(DtInfo *d, const char *bvid)
{
	char url[160];
	char *js, *t;
	long long c;
	memset(d, 0, sizeof *d);
	snprintf(d->bvid, sizeof d->bvid, "%s", bvid);
	snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/view?bvid=%s", d->bvid);
	js = api_get(url);
	if (!js) return;
	c = jnum(js, "code", 0);
	if (c != 0) { free(js); return; }
	d->aid = jnum(js, "aid", 0);
	d->duration = jnum(js, "duration", 0);
	d->pubdate = jnum(js, "pubdate", 0);
	{
		const char *pc = strstr(js, "\"cid\":");
		d->cid = pc ? atoll(pc + 6) : 0;
	}
	t = jstr(js, "title", 0); if (t) { snprintf(d->title, sizeof d->title, "%s", t); free(t); }
	t = jstr(js, "desc", 0);
	if (t) {
		int i; for (i = 0; t[i]; i++) if (t[i] == '\r' || t[i] == '\n' || t[i] == '\t') t[i] = ' ';
		snprintf(d->desc, sizeof d->desc, "%s", t); free(t);
	}
	t = jstr(js, "pic", 0);
	if (t) {
		if (!strncmp(t, "http://", 7)) snprintf(d->pic, sizeof d->pic, "https://%s", t + 7);
		else snprintf(d->pic, sizeof d->pic, "%s", t);
		free(t);
	}
	{
		const char *mo = strstr(js, "\"owner\":{");
		t = mo ? jstr(js, "name", (int)(mo - js)) : NULL;
		if (t) { snprintf(d->owner, sizeof d->owner, "%s", t); free(t); }
		if (mo) { long long om = jnum(js, "mid", (int)(mo - js)); if (om > 0) d->owner_mid = om; }
	}
	/* multi-part pages (分P) */
	g_npages = 0;
	{
		const char *pp = strstr(js, "\"pages\":[");
		if (pp) {
			const char *qq = strchr(pp, '[') + 1;
			while (*qq && g_npages < 40) {
				const char *st, *en; int n; char *buf, *tp, *tb;
				while (*qq && *qq != '{' && *qq != ']') qq++;
				if (*qq != '{') break;
				st = qq; en = json_obj_end(st); n = (int)(en - st);
				buf = malloc((size_t)n + 1); memcpy(buf, st, (size_t)n); buf[n] = 0;
				{
					DtPage *pg = &g_pages[g_npages];
					memset(pg, 0, sizeof *pg);
					pg->cid = jnum(buf, "cid", 0);
					pg->dur = jnum(buf, "duration", 0);
					tp = jstr(buf, "part", 0);
					snprintf(pg->part, sizeof pg->part, "%s", tp ? tp : "");
					free(tp);
					snprintf(pg->bvid, sizeof pg->bvid, "%s", d->bvid);
					if (pg->cid > 0) g_npages++;
				}
				free(buf);
				qq = en;
				while (*qq == ',' || *qq == ' ') qq++;
				if (*qq == ']') break;
			}
		}
	}
	/* collection (合集): ugc_season episodes */
	if (g_npages <= 1 && strstr(js, "\"ugc_season\":")) {
		const char *ep = strstr(js, "\"episodes\":[");
		if (ep) {
			const char *qq = strchr(ep, '[') + 1;
			int cnt = 0; DtPage tmp[40];
			while (*qq && cnt < 40) {
				const char *st, *en; int n; char *buf, *bv, *ti;
				while (*qq && *qq != '{' && *qq != ']') qq++;
				if (*qq != '{') break;
				st = qq; en = json_obj_end(st); n = (int)(en - st);
				buf = malloc((size_t)n + 1); memcpy(buf, st, (size_t)n); buf[n] = 0;
				bv = jstr(buf, "bvid", 0); ti = jstr(buf, "title", 0);
				if (bv && bv[0]) {
					DtPage *pg = &tmp[cnt];
					memset(pg, 0, sizeof *pg);
					pg->cid = jnum(buf, "cid", 0);
					snprintf(pg->bvid, sizeof pg->bvid, "%s", bv);
					snprintf(pg->part, sizeof pg->part, "%s", ti ? ti : "");
					pg->dur = jnum(buf, "duration", 0);
					cnt++;
				}
				free(bv); free(ti); free(buf);
				qq = en;
				while (*qq == ',' || *qq == ' ') qq++;
				if (*qq == ']') break;
			}
			if (cnt > 1) { memcpy(g_pages, tmp, sizeof(DtPage) * (size_t)cnt); g_npages = cnt; }
		}
	}
	{
		const char *so = strstr(js, "\"stat\":{");
		int off = so ? (int)(so - js) : 0;
		d->view = jnum(js, "view", off);
		d->danmaku = jnum(js, "danmaku", off);
		d->reply = jnum(js, "reply", off);
		d->like = jnum(js, "like", off);
		d->coin = jnum(js, "coin", off);
		d->fav = jnum(js, "favorite", off);
		d->share = jnum(js, "share", off);
	}
	if (tv_mode()) {
		const char *ro = strstr(js, "\"rights\":{");
		int roff = ro ? (int)(ro - js) : 0;
		if ((ro && (jnum(js, "pay", roff) > 0 || jnum(js, "arc_pay", roff) > 0 || jnum(js, "ugc_pay", roff) > 0)) ||
		    jnum(js, "is_pay", 0) > 0 || jbool(js, "is_upower_exclusive", 0) || jbool(js, "is_paid", 0) ||
		    strstr(js, "\"redirect_url\":\"http"))
			d->paid = 1;
	}
	free(js);
	if (d->pic[0]) d->cover = img_bgra(d->pic, FBW, 270);
	d->loaded = 1;
}

#ifdef PLAT_WIN
static DWORD WINAPI dt_thread(LPVOID a)
{
	int gen = (int)(intptr_t)a;
	DtInfo tmp;
	char bv[16];
	memcpy(bv, g_dt.bvid, sizeof bv); bv[15] = 0;
	dt_fetch(&tmp, bv);
	if (gen == g_dt_gen) {
		g_dt_tmp = tmp;
		g_dt_stage = tmp.loaded ? 1 : 2;
		if (g_wnd) InvalidateRect(g_wnd, NULL, FALSE);
	} else if (tmp.cover) free(tmp.cover);
	return 0;
}
#endif

static void detail_open(Item *it)
{
	if (tv_mode() && it->is_pgc) { tv_block_notice(); return; }
	g_dt_gen++;
	if (g_dt.cover) { free(g_dt.cover); g_dt.cover = NULL; }
	if (g_dt_tmp.cover) { free(g_dt_tmp.cover); g_dt_tmp.cover = NULL; }
	memset(&g_dt, 0, sizeof g_dt);
	memset(&g_dt_tmp, 0, sizeof g_dt_tmp);
	snprintf(g_dt.bvid, sizeof g_dt.bvid, "%s", it->bvid);
	snprintf(g_dt.title, sizeof g_dt.title, "%s", it->title);
	snprintf(g_dt.owner, sizeof g_dt.owner, "%s", it->owner);
	snprintf(g_dt.pic, sizeof g_dt.pic, "%s", it->pic);
	g_dt_item = *it;
	history_add(it->bvid, it->title, it->owner, it->pic);
	g_dt_stage = 0;
	g_dt_msg[0] = 0;
	g_play_cid = 0;
	g_pages_scroll = 0;
	g_dt_selp = 0;
	g_npages = 0;
	state = ST_DETAIL;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
#ifdef PLAT_WIN
	{
		HANDLE h = CreateThread(NULL, 0, dt_thread, (LPVOID)(intptr_t)g_dt_gen, 0, NULL);
		if (h) CloseHandle(h);
	}
#else
	{
		char bv[16];
		memcpy(bv, g_dt.bvid, sizeof bv); bv[15] = 0;
		dt_fetch(&g_dt, bv);
	}
	g_dt_stage = g_dt.loaded ? 3 : 4;
#endif
}

/* ---------------- comments ---------------- */
#define MAXCM 160
typedef struct { char user[48]; char msg[420]; int like, rcount, lines; long long rpid, mid; int liked, hated, mine; } Cm;
static char cm_msg[96];
static int g_cm_emoji;
static const char *const CM_EMOJIS[6] = { "[doge]", "[妙啊]", "[打call]", "[藏狐]", "[微笑]", "[脱单doge]" };
static Cm cms[MAXCM];
static int ncm, cm_count = -1, cm_page, cm_done, cm_loading, cm_scroll, cm_totalH, cm_limited;
static long long cm_oid;
static char cm_offset[300];
/* sub-replies view (single level): parent list snapshot kept here */
static long long cm_root;
static Cm cms_parent[MAXCM];
static int ncm_parent, cm_count_parent, cm_done_parent, cm_limited_parent, cm_page_parent;

static void cm_clear(long long oid)
{
	cm_msg[0] = 0;
	ncm = 0; cm_count = -1; cm_page = 0; cm_done = 0; cm_loading = 0; cm_scroll = 0; cm_totalH = 0; cm_oid = oid;
	cm_limited = 0; cm_offset[0] = 0; cm_sub = 0; cm_root = 0;
}

static int cm_parse_arr(char *js)
{
	char *p, *q;
	int added = 0;
	p = strstr(js, "\"replies\":");
	if (!p || !strncmp(p + 10, "null", 4)) return 0;
	p = strchr(p, '[');
	if (!p) return 0;
	q = p + 1;
	while (*q && ncm < MAXCM) {
		const char *st, *en;
		char *buf, *t;
		int n, off;
		while (*q && *q != '{' && *q != ']') q++;
		if (*q != '{') break;
		st = q;
		en = json_obj_end(st);
		n = (int)(en - st);
		buf = malloc((size_t)n + 1);
		if (!buf) break;
		memcpy(buf, st, (size_t)n); buf[n] = 0;
		{
			Cm *c = &cms[ncm];
			memset(c, 0, sizeof *c);
			t = strstr(buf, "\"rpid\":");
			if (t) c->rpid = atoll(t + 7);
			t = strstr(buf, "\"member\":{");
			off = t ? (int)(t - buf) : 0;
			t = jstr(buf, "uname", off);
			snprintf(c->user, sizeof c->user, "%s", t ? t : "?");
			free(t);
			t = strstr(buf, "\"content\":{");
			off = t ? (int)(t - buf) : 0;
			t = jstr(buf, "message", off);
			if (t) {
				int i; for (i = 0; t[i]; i++) if (t[i] == '\r' || t[i] == '\n' || t[i] == '\t') t[i] = ' ';
				snprintf(c->msg, sizeof c->msg, "%s", t);
				free(t);
			}
			{
				const char *mm = strstr(buf, "\"member\":{");
				long long mid = 0;
				if (mm) {
					const char *me2 = json_obj_end(mm);
					int n2 = (int)(me2 - mm); char tmp[512];
					if (n2 > (int)sizeof tmp - 1) n2 = (int)sizeof tmp - 1;
					memcpy(tmp, mm, (size_t)n2); tmp[n2] = 0;
					mid = jnum(tmp, "mid", 0);
				}
				c->mid = mid;
				c->mine = (mid > 0 && mid == g_my_mid);
			}
			{
				const char *lk = strstr(buf, "\"like\":");
				c->like = lk ? atoi(lk + 7) : 0;
				lk = strstr(buf, "\"rcount\":");
				c->rcount = lk ? atoi(lk + 9) : 0;
			}
			c->lines = wrap_lines(c->msg, FBW - 24);
			if (c->lines > 5) c->lines = 5;
			if (c->lines < 1) c->lines = 1;
			ncm++; added++;
		}
		free(buf);
		q = (char *)en;
		while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
		if (*q == ']') break;
	}
	return added;
}

static void cm_pct(const char *s, char *o, size_t n)
{
	size_t w = 0;
	static const char hx[] = "0123456789ABCDEF";
	for (; *s && w + 4 < n; s++) {
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o[w++] = (char)c;
		else { o[w++] = '%'; o[w++] = hx[c >> 4]; o[w++] = hx[c & 15]; }
	}
	o[w] = 0;
}

/* builds a wbi-signed reply/main url; returns 1 if built */
static int cm_wbi_url(long long oid, char *url, size_t ulen)
{
	char pagraw[340], pagenc[1024], qs[1400], sig[1440], rid[33];
	const char *safe;
	if (!g_wbi[0]) return 0;
	snprintf(pagraw, sizeof pagraw, "{\"offset\":\"%s\"}", cm_offset);
	/* wbi signing: strip !'()* from values before percent-encoding */
	{
		char clean[340]; int i, j = 0;
		for (i = 0; pagraw[i] && j < 330; i++) {
			char c = pagraw[i];
			if (c == '!' || c == '\'' || c == '(' || c == ')' || c == '*') continue;
			clean[j++] = c;
		}
		clean[j] = 0;
		cm_pct(clean, pagenc, sizeof pagenc);
	}
	snprintf(qs, sizeof qs, "mode=3&oid=%lld&pagination_str=%s&plat=1&type=1&web_location=1315875&wts=%ld", oid, pagenc, (long)time(NULL));
	snprintf(sig, sizeof sig, "%s%s", qs, g_wbi); md5hex(sig, rid);
	snprintf(url, ulen, "https://api.bilibili.com/x/v2/reply/wbi/main?%s&w_rid=%s", qs, rid);
	(void)safe;
	return 1;
}

static int cm_fetch_page(int page)
{
	char url[2400], wurl[2400];
	char *js = NULL;
	long long total;
	int added = 0, used_wbi = 0;
	if (cm_wbi_url(cm_oid, wurl, sizeof wurl)) {
		js = api_get(wurl);
		if (js && jnum(js, "code", 0) == 0) used_wbi = 1;
		else { free(js); js = NULL; }
	}
	if (!used_wbi) {
		snprintf(url, sizeof url, "https://api.bilibili.com/x/v2/reply?type=1&oid=%lld&sort=2&pn=%d&ps=20", cm_oid, page);
		js = api_get(url);
		if (!js) return -1;
		if (jnum(js, "code", 0) != 0) { free(js); return -1; }
	}
	if (used_wbi) {
		const char *co = strstr(js, "\"cursor\":{");
		if (co) cm_count = (int)jnum(js, "all_count", (int)(co - js));
		if (strstr(js, "\"is_end\":true")) cm_done = 1;
		{
			char *no = co ? jstr(js, "next_offset", (int)(co - js)) : NULL;
			if (no && no[0]) { snprintf(cm_offset, sizeof cm_offset, "%s", no); free(no); }
			else { free(no); cm_done = 1; }
		}
	} else {
		const char *po = strstr(js, "\"page\":{");
		total = po ? jnum(js, "count", (int)(po - js)) : -1;
		if (total >= 0) cm_count = (int)total;
	}
	added = cm_parse_arr(js);
	if (!used_wbi) cm_done = 1;          /* legacy endpoint: 3-comment preview for guests */
	else if (added == 0) cm_done = 1;
	if (cm_done && cm_count > ncm && !strstr(g_cookie, "SESSDATA=")) cm_limited = 1;
	free(js);
	return added;
}

static int cm_fetch_sub(int page)
{
	char url[240];
	char *js;
	const char *po;
	long long total;
	int added;
	snprintf(url, sizeof url, "https://api.bilibili.com/x/v2/reply/reply?root=%lld&type=1&oid=%lld&pn=%d&ps=20&sort=2", cm_root, cm_oid, page);
	js = api_get(url);
	if (!js) return -1;
	if (jnum(js, "code", 0) != 0) { free(js); return -1; }
	po = strstr(js, "\"page\":{");
	total = po ? jnum(js, "count", (int)(po - js)) : -1;
	if (total >= 0) cm_count = (int)total;
	added = cm_parse_arr(js);
	free(js);
	if (added < 20) cm_done = 1;
	return added;
}

static void cm_loadmore(void);

static void cm_open_sub(long long root, int rcount)
{
	memcpy(cms_parent, cms, sizeof(cms));
	ncm_parent = ncm; cm_count_parent = cm_count; cm_done_parent = cm_done;
	cm_limited_parent = cm_limited; cm_page_parent = cm_page;
	ncm = 0; cm_page = 0; cm_done = 0; cm_limited = 0; cm_scroll = 0; cm_totalH = 0;
	cm_count = rcount; cm_root = root; cm_sub = 1;
	cm_loadmore();
}

static void cm_close_sub(void)
{
	memcpy(cms, cms_parent, sizeof(cms));
	ncm = ncm_parent; cm_count = cm_count_parent; cm_done = cm_done_parent;
	cm_limited = cm_limited_parent; cm_page = cm_page_parent;
	cm_sub = 0; cm_root = 0; cm_scroll = 0; cm_totalH = 0;
}

static void cm_loadmore(void)
{
	int r;
	if (cm_loading || cm_done) return;
	cm_loading = 1;
	render(); bak_present();
	r = cm_sub ? cm_fetch_sub(cm_page + 1) : cm_fetch_page(cm_page + 1);
	if (r > 0) cm_page++;
	cm_loading = 0;
	if (r < 0 && cm_page == 0) cm_done = 0;
}

static void cm_open(void)
{
	g_cm_emoji = 0;
	cm_clear(g_dt.aid > 0 ? g_dt.aid : 0);
	state = ST_COMMENTS;
	cm_loadmore();
}

static int cm_row_h(int i) { return 34 + cms[i].lines * 16 + 22; }

#ifdef PLAT_WIN
static char g_cin_text[720];
static void cin_sync(void)
{
	wchar_t wb[400]; int n;
	if (!g_cin) return;
	GetWindowTextW(g_cin, wb, 400); wb[399] = 0;
	n = WideCharToMultiByte(CP_UTF8, 0, wb, -1, g_cin_text, sizeof g_cin_text, NULL, NULL);
	if (n <= 0) g_cin_text[0] = 0;
	g_cin_text[sizeof g_cin_text - 1] = 0;
}
static void cin_hide(void)
{
	if (g_cin && g_cin_vis) {
		if (GetFocus() == g_cin && g_wnd) SetFocus(g_wnd);
		ShowWindow(g_cin, SW_HIDE); g_cin_vis = 0;
	}
}
static void cin_set_cue(void)
{
	if (g_cin && g_ed_ok) {
		static const wchar_t *const cue_c[6] = { L"写评论...", L"寫評論...", L"寫評論...", L"Write a comment...", L"コメントを書く...", L"댓글 작성..." };
		static const wchar_t *const cue_r[6] = { L"写回复...", L"寫回覆...", L"寫回覆...", L"Write a reply...", L"返信を書く...", L"답글 작성..." };
		int li = (g_lang >= 0 && g_lang < 6) ? g_lang : 0;
		SendMessageW(g_cin, EM_SETCUEBANNER, TRUE, (LPARAM)(cm_sub ? cue_r[li] : cue_c[li]));
	}
}
static void cin_focus(void) { if (g_cin && g_cin_vis) SetFocus(g_cin); }
static void cin_insert_utf8(const char *s)
{
	wchar_t wb[128];
	if (!g_cin) return;
	MultiByteToWideChar(CP_UTF8, 0, s, -1, wb, 128);
	wb[127] = 0;
	SendMessageW(g_cin, EM_REPLACESEL, TRUE, (LPARAM)wb);
	SetFocus(g_cin);
}
static void cin_place(void)
{
	int ox, oy, w, hh, cw, ch; double sc;
	if (!g_wnd) return;
	if (!g_ed_ok) login_edits_ensure();
	if (!g_cin || !g_ed_ok || (state != ST_COMMENTS && state != ST_DYN_POST && state != ST_CHAT) || g_lang_sheet) { cin_hide(); return; }
	win_view(g_wnd, &ox, &oy, &w, &hh, &cw, &ch);
	sc = (double)w / (double)FBW;
	if (sc < 0.4) { cin_hide(); return; }
	{
		int fh = (int)(16 * sc + 0.5); if (fh < 10) fh = 10;
		if (fh != g_cin_fh || !g_cin_font) {
			if (g_cin_font) DeleteObject(g_cin_font);
			g_cin_font = CreateFontW(-fh, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
			g_cin_fh = fh;
			SendMessageW(g_cin, WM_SETFONT, (WPARAM)g_cin_font, TRUE);
		}
	}
	if (state == ST_CHAT) SendMessageW(g_cin, EM_SETCUEBANNER, TRUE, (LPARAM)L"发私信...");
	if (state == ST_DYN_POST) MoveWindow(g_cin, ox + (int)(28 * sc + 0.5), oy + (int)(514 * sc + 0.5), (int)((FBW - 56) * sc + 0.5), (int)(96 * sc + 0.5), TRUE);
	else MoveWindow(g_cin, ox + (int)(22 * sc + 0.5), oy + (int)((FBH - 50) * sc + 0.5), (int)((FBW - 136) * sc + 0.5), (int)(34 * sc + 0.5), TRUE);
	if (!g_cin_vis) { ShowWindow(g_cin, SW_SHOW); g_cin_vis = 1; }
}
static void cin_submit(void)
{
	char csrf[80], enc[1600], body[2400], *js; long long code; int i;
	char *p;
	if (state == ST_DYN_POST) { cin_sync(); dyn_publish_text(g_cin_text); return; }
	if (state == ST_CHAT) { cin_sync(); chat_send_text(g_cin_text); return; }
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("请先登录再评论", "Log in first")); return; }
	cin_sync();
	/* trim */
	p = g_cin_text; while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
	if (!p[0]) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("评论不能为空", "Empty comment")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	cm_pct(p, enc, sizeof enc);
	snprintf(body, sizeof body, "oid=%lld&type=1&message=%s&plat=1&csrf=%s", cm_oid, enc, csrf);
	if (cm_sub && cm_root > 0) {
		size_t L = strlen(body);
		snprintf(body + L, sizeof body - L, "&root=%lld&parent=%lld", cm_root, cm_root);
	}
	snprintf(cm_msg, sizeof cm_msg, "%s", LX("发送中...", "Sending..."));
	render(); bak_present();
	js = api_post_web("https://api.bilibili.com/x/v2/reply/add", body);
	if (!js) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("网络错误", "Network error")); return; }
	code = jnum(js, "code", -1);
	if (code == 0) {
		if (g_cin) SendMessageW(g_cin, WM_SETTEXT, 0, (LPARAM)L"");
		g_cin_text[0] = 0;
		snprintf(cm_msg, sizeof cm_msg, "%s", LX("评论已发布", "Comment posted"));
		free(js);
		for (i = 0; i < 1; i++) {
			if (!cm_sub) { long long oid = cm_oid; cm_clear(oid); cm_loadmore(); }
			else { ncm = 0; cm_done = 0; cm_page = 0; cm_scroll = 0; cm_totalH = 0; cm_loadmore(); }
		}
		if (g_cin) { SendMessageW(g_cin, WM_SETTEXT, 0, (LPARAM)L""); cin_focus(); }
		return;
	}
	{
		char *m = jstr(js, "message", 0);
		snprintf(cm_msg, sizeof cm_msg, "%s(%lld)", m && m[0] ? m : (LX("发送失败", "Post failed")), code);
		free(m);
	}
	free(js);
}
#endif

static void draw_comments(void)
{
	int y, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		if (cm_sub) {
			if (cm_count >= 0) snprintf(tb, sizeof tb, LX("回复 %d", "Replies %d"), cm_count);
			else snprintf(tb, sizeof tb, "%s", LX("回复", "Replies"));
		} else if (cm_count >= 0) snprintf(tb, sizeof tb, LX("评论 %d", "Comments %d"), cm_count);
		else snprintf(tb, sizeof tb, "%s", LX("评论", "Comments"));
		text(68, 14, tb, C_FG, 1);
	}
	y = 50 - cm_scroll;
	cm_totalH = 0;
	{
	int list_bot = g_cm_emoji ? 108 : 62;
	for (i = 0; i < ncm; i++) {
		int h = cm_row_h(i);
		if (i == ncm - 1) cm_totalH += h; else cm_totalH += h;
		if (y + h > 44 && y < FBH - list_bot) {
			char mb[64];
			text(12, y + 6, cms[i].user, C_ACC, 1);
			if (g_dt.owner_mid > 0 && cms[i].mid == g_dt.owner_mid) {
				int ux = 12 + text_w(cms[i].user, 1) + 8;
				fill(ux, y + 4, 28, 18, C_ACC);
				text(ux + 4, y + 5, "UP", 0xffffff, 1);
			}
			if (cms[i].rcount > 0) {
				snprintf(mb, sizeof mb, LX("%d 条回复 >", "%d replies >"), cms[i].rcount);
				text(FBW - 12 - text_w(mb, 1), y + 6, mb, C_DIM, 1);
			}
			text_wrap(12, y + 26, FBW - 24, cms[i].msg, C_FG, 1, cms[i].lines);
			{
				int by = y + 26 + cms[i].lines * 16;
				snprintf(mb, sizeof mb, LX("赞 %d", "Like %d"), cms[i].like);
				text(12, by + 4, mb, cms[i].liked ? C_ACC : C_DIM, 1);
				text(118, by + 4, LX("踩", "Dislike"), cms[i].hated ? C_ACC : C_DIM, 1);
				if (cms[i].mine) text(196, by + 4, LX("删除", "Delete"), 0xe06060, 1);
			}
			fill(12, y + h - 1, FBW - 24, 1, C_SEL);
		}
		y += h;
	}
	}
	if (ncm == 0 && !cm_loading) {
		text(24, 120, LX("暂无评论或加载失败", "No comments or failed to load"), C_DIM, 1);
	}
	if (y < FBH - 20) {
		if (cm_done && ncm > 0) {
			const char *s = cm_limited ? (LX("未登录只能看热门评论，登录后看全部", "Log in to see all comments")) : (LX("-- 没有更多了 --", "-- the end --"));
			text((FBW - text_w(s, 1)) / 2, y + 18, s, cm_limited ? C_ACC : C_DIM, 1);
			if (!cm_totalH) cm_totalH = y + 44 - 50;
		} else if (cm_loading) {
			const char *s = LX("加载中...", "Loading...");
			text((FBW - text_w(s, 1)) / 2, y + 18, s, C_DIM, 1);
		} else {
			const char *s = LX("加载更多", "Load more");
			fill(120, y + 8, FBW - 240, 44, C_ACC);
			text((FBW - text_w(s, 1)) / 2, y + 20, s, 0xffffff, 1);
			cm_totalH = y + 60 - 50;
		}
	}
	if (!cm_totalH) cm_totalH = y - 50;
	/* emoji quick panel */
	if (g_cm_emoji) {
		int ew = (FBW - 16 - 5 * 6) / 6, k;
		fill(0, FBH - 108, FBW, 46, C_CARD);
		for (k = 0; k < 6; k++) {
			int ex = 8 + k * (ew + 6);
			fill(ex, FBH - 102, ew, 34, C_SEL);
			text(ex + (ew - text_w(CM_EMOJIS[k], 1)) / 2, FBH - 93, CM_EMOJIS[k], C_FG, 1);
		}
	}
	/* composer bar */
	fill(0, FBH - 62, FBW, 62, C_TOP);
	fill(0, FBH - 62, FBW, 1, C_SEL);
	fill(12, FBH - 54, FBW - 152, 42, C_CARD);
	if (!g_ed_ok) text(22, FBH - 41, cm_sub ? (LX("写回复...", "Write a reply...")) : (LX("写评论...", "Write a comment...")), 0x55606c, 1);
	{
		const char *sb = LX("发送", "Send");
		fill(FBW - 128, FBH - 54, 40, 42, g_cm_emoji ? C_ACC : C_SEL);
		text(FBW - 128 + (40 - text_w("表", 1)) / 2, FBH - 41, "表", 0xffffff, 1);
		fill(FBW - 80, FBH - 54, 68, 42, C_ACC);
		text(FBW - 80 + (68 - text_w(sb, 1)) / 2, FBH - 41, sb, 0xffffff, 1);
	}
	if (cm_msg[0]) {
		int mw = text_w(cm_msg, 1);
		fill((FBW - mw) / 2 - 10, 46, mw + 20, 26, C_CARD);
		text((FBW - mw) / 2, 51, cm_msg, C_ACC, 1);
	}
}

static void cm_act(int i, int kind)
{
	char csrf[80], body[512], *js;
	int code;
	if (i < 0 || i >= ncm) return;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("请先在设置里登录", "Log in first")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	if (kind == 1 || kind == 2) {
		int on = kind == 1 ? !cms[i].liked : !cms[i].hated;
		const char *ep = kind == 1 ? "x/v2/reply/action" : "x/v2/reply/hate";
		snprintf(body, sizeof body, "oid=%lld&type=1&rpid=%lld&action=%d&jsonp=jsonp&csrf=%s", cm_oid, cms[i].rpid, on, csrf);
		js = api_post_web(kind == 1 ? "https://api.bilibili.com/x/v2/reply/action" : "https://api.bilibili.com/x/v2/reply/hate", body);
		(void)ep;
		if (!js) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("网络错误", "Network error")); return; }
		code = (int)jnum(js, "code", -1); free(js);
		if (code == 0) {
			if (kind == 1) {
				if (cms[i].liked) { cms[i].liked = 0; if (cms[i].like > 0) cms[i].like--; }
				else { cms[i].liked = 1; cms[i].like++; cms[i].hated = 0; }
			} else {
				if (cms[i].hated) cms[i].hated = 0;
				else { cms[i].hated = 1; if (cms[i].liked) { cms[i].liked = 0; if (cms[i].like > 0) cms[i].like--; } }
			}
			snprintf(cm_msg, sizeof cm_msg, "%s", kind == 1 ? (cms[i].liked ? (LX("已赞", "Liked")) : (LX("已取消赞", "Like cancelled"))) : (cms[i].hated ? (LX("已踩", "Disliked")) : (LX("已取消踩", "Dislike cancelled"))));
		} else snprintf(cm_msg, sizeof cm_msg, "%s(%d)", LX("操作失败", "Failed"), code);
		return;
	}
	if (kind == 3) {
		int k;
		snprintf(body, sizeof body, "type=1&oid=%lld&rpid=%lld&csrf=%s", cm_oid, cms[i].rpid, csrf);
		js = api_post_web("https://api.bilibili.com/x/v2/reply/del", body);
		if (!js) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("网络错误", "Network error")); return; }
		code = (int)jnum(js, "code", -1); free(js);
		if (code == 0) {
			for (k = i; k < ncm - 1; k++) cms[k] = cms[k + 1];
			ncm--;
			if (cm_count > 0) cm_count--;
			snprintf(cm_msg, sizeof cm_msg, "%s", LX("已删除", "Deleted"));
		} else snprintf(cm_msg, sizeof cm_msg, "%s(%d)", LX("删除失败", "Delete failed"), code);
	}
}

/* returns 1 if the tap was handled as load-more */
static int cm_tap(int sx, int sy)
{
	int y, i;
	if (cm_loading) return 0;
	y = 50 - cm_scroll;
	for (i = 0; i < ncm; i++) {
		int h = cm_row_h(i);
		if (sy >= y && sy < y + h) {
			int by = y + 26 + cms[i].lines * 16;
			if (sy >= by && sy < by + 24) {
				if (sx >= 8 && sx < 110) { cm_act(i, 1); return 1; }
				if (sx >= 114 && sx < 190) { cm_act(i, 2); return 1; }
				if (cms[i].mine && sx >= 192 && sx < 260) { cm_act(i, 3); return 1; }
				return 0;
			}
			if (sy < y + 26) {
				if (sx < FBW - 170 || cms[i].rcount <= 0) {
					if (cms[i].mid > 0) { users_open(cms[i].mid, cms[i].user, ST_COMMENTS); return 1; }
					return 0;
				}
				if (!cm_sub && cms[i].rcount > 0) { cm_open_sub(cms[i].rpid, cms[i].rcount); return 1; }
			}
			return 0;
		}
		y += h;
	}
	if (!cm_done && sy >= y + 8 - 20 && sy <= y + 60) { cm_loadmore(); return 1; }
	return 0;
}

#ifndef PLAT_ANDROID
static void cover_save(void)
{
	char dir[360], path[520]; FILE *f; unsigned char hdr[54]; int w = FBW, h = 270, stride, y, x;
	unsigned imgsz, fsz;
	if (!g_dt.cover) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("封面还没加载出来", "Cover not loaded yet")); return; }
#ifdef PLAT_WIN
	{
		const char *up = getenv("USERPROFILE");
		if (up && *up) {
			snprintf(dir, sizeof dir, "%s\\Pictures", up);
			CreateDirectoryA(dir, NULL);
			snprintf(dir, sizeof dir, "%s\\Pictures\\the-damn-small-bili", up);
			CreateDirectoryA(dir, NULL);
		} else snprintf(dir, sizeof dir, ".");
	}
	snprintf(path, sizeof path, "%s\\%s.bmp", dir, g_dt.bvid[0] ? g_dt.bvid : "cover");
#else
	snprintf(dir, sizeof dir, ".");
	snprintf(path, sizeof path, "%s/cover_%s.bmp", dir, g_dt.bvid[0] ? g_dt.bvid : "x");
#endif
	f = fopen(path, "wb");
	if (!f) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("保存失败：写不了文件", "Could not write cover file")); return; }
	stride = ((w * 3 + 3) / 4) * 4;
	imgsz = (unsigned)stride * (unsigned)h;
	fsz = 54 + imgsz;
	memset(hdr, 0, sizeof hdr);
	hdr[0] = 'B'; hdr[1] = 'M';
	hdr[2] = (unsigned char)(fsz & 255); hdr[3] = (unsigned char)((fsz >> 8) & 255); hdr[4] = (unsigned char)((fsz >> 16) & 255); hdr[5] = (unsigned char)((fsz >> 24) & 255);
	hdr[10] = 54;
	hdr[14] = 40;
	hdr[18] = (unsigned char)(w & 255); hdr[19] = (unsigned char)((w >> 8) & 255); hdr[20] = (unsigned char)((w >> 16) & 255); hdr[21] = (unsigned char)((w >> 24) & 255);
	hdr[22] = (unsigned char)(h & 255); hdr[23] = (unsigned char)((h >> 8) & 255); hdr[24] = (unsigned char)((h >> 16) & 255); hdr[25] = (unsigned char)((h >> 24) & 255);
	hdr[26] = 1; hdr[28] = 24;
	hdr[34] = (unsigned char)(imgsz & 255); hdr[35] = (unsigned char)((imgsz >> 8) & 255); hdr[36] = (unsigned char)((imgsz >> 16) & 255); hdr[37] = (unsigned char)((imgsz >> 24) & 255);
	fwrite(hdr, 1, 54, f);
	{
		unsigned char *row = calloc(1, (size_t)stride);
		if (!row) { fclose(f); snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("内存不足", "Out of memory")); return; }
		for (y = h - 1; y >= 0; y--) {
			const unsigned char *src = g_dt.cover + (size_t)y * w * 4;
			for (x = 0; x < w; x++) { row[x * 3] = src[x * 4]; row[x * 3 + 1] = src[x * 4 + 1]; row[x * 3 + 2] = src[x * 4 + 2]; }
			fwrite(row, 1, (size_t)stride, f);
		}
		free(row);
	}
	fclose(f);
	snprintf(g_dt_msg, sizeof g_dt_msg, LX("封面已保存：%s", "Cover saved: %s"), path);
}
#endif

static void draw_detail(void)
{
	DtInfo *d = &g_dt;
	int y, loading = 0;
	char b[160];
	if (g_dt_stage == 1) {
		if (g_dt.cover) free(g_dt.cover);
		g_dt = g_dt_tmp;
		memset(&g_dt_tmp, 0, sizeof g_dt_tmp);
		g_dt_stage = 3;
		{
			int pi;
			g_dt_selp = 0;
			for (pi = 0; pi < g_npages; pi++) if (g_pages[pi].cid == g_dt.cid) g_dt_selp = pi;
		}
	} else if (g_dt_stage == 2) {
		g_dt.loaded = 0; g_dt_stage = 4;
	}
	if (g_dt_stage == 0 || g_dt_stage == 2) loading = 1;
	d = &g_dt;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("视频详情", "Video detail"), C_FG, 1);
	if (tv_mode() && !loading && d->paid) {
		fill(0, 44, FBW, FBH - 44, C_BG);
		text_wrap(20, FBH / 2 - 64, FBW - 40, LX("已禁用番剧与付费内容", "Anime and paid content are disabled"), 0xffd166, 2, 3);
		{
			const char *s2 = LX("点击左上角返回", "Tap back to return");
			text((FBW - text_w(s2, 1)) / 2, FBH / 2 + 20, s2, C_DIM, 1);
		}
		return;
	}
#ifndef PLAT_ANDROID
	if (!loading && d->loaded && d->cover) {
		const char *sv = LX("存图", "Save");
		fill(FBW - 172, 6, 64, 34, C_CARD);
		text(FBW - 172 + (64 - text_w(sv, 1)) / 2, 15, sv, C_ACC, 1);
	}
#endif
	if (g_npages > 1) {
		char eb[32];
		snprintf(eb, sizeof eb, LX("选集 %d", "Eps %d"), g_npages);
		fill(FBW - 100, 6, 92, 34, C_CARD);
		text(FBW - 100 + (92 - text_w(eb, 1)) / 2, 15, eb, C_ACC, 1);
	}
	/* cover */
	if (d->cover) {
		for (y = 0; y < 270; y++) memcpy(FB + (size_t)(44 + y) * FBLN, d->cover + (size_t)y * FBW * 4, (size_t)FBW * 4);
	} else {
		fill(0, 44, FBW, 270, C_CARD);
	}
	y = 326;
	if (loading) {
		const char *s = LX("正在加载详情...", "Loading details...");
		text((FBW - text_w(s, 2)) / 2, 440, s, C_DIM, 2);
	} else if (d->loaded) {
		int ln = text_wrap(12, y, FBW - 24, d->title, C_FG, 1, 2);
		y += ln * 16 + 8;
		{
			int w;
			fill(0, y, FBW, 1, C_SEL); y += 10;
			snprintf(b, sizeof b, "UP %s", d->owner);
			text(12, y, b, C_ACC, 1);
			g_up_x = 12; g_up_y = y; g_up_w = text_w(b, 1); g_up_h = 22;
			{
				char ds[32]; time_t tt = (time_t)d->pubdate; struct tm *tmv = localtime(&tt);
				if (tmv) snprintf(ds, sizeof ds, "%04d-%02d-%02d", tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday);
				else snprintf(ds, sizeof ds, " ");
				w = text_w(ds, 1);
				text(FBW - 12 - w, y, ds, C_DIM, 1);
			}
			y += 24;
		}
		{
			char a1[24], a2[24], a3[24], a4[24], a5[24];
			fmt_count(d->view, a1, sizeof a1); fmt_count(d->danmaku, a2, sizeof a2); fmt_count(d->like, a3, sizeof a3);
			fmt_count(d->coin, a4, sizeof a4); fmt_count(d->fav, a5, sizeof a5);
			snprintf(b, sizeof b, LX("播放 %s | 弹幕 %s | 点赞 %s", "Views %s | Danmaku %s | Likes %s"), a1, a2, a3);
			text(12, y, b, C_FG, 1); y += 20;
			char a6[24]; fmt_count(d->reply, a6, sizeof a6);
			snprintf(b, sizeof b, LX("投币 %s | 收藏 %s | 评论 %s", "Coins %s | Favs %s | Comments %s"), a4, a5, a6);
			text(12, y, b, C_DIM, 1); y += 24;
		}
		fill(12, y, FBW - 24, 1, C_SEL); y += 10;
		if (d->desc[0]) text_wrap(12, y, FBW - 24, d->desc, C_DIM, 1, 6);
		else text(12, y, LX("（无简介）", "(no description)"), C_DIM, 1);
	} else {
		const char *s = LX("详情加载失败", "Failed to load details");
		text((FBW - text_w(s, 2)) / 2, 420, s, 0xff6b6b, 2);
		const char *s2 = LX("点这里重试", "Tap here to retry");
		text((FBW - text_w(s2, 1)) / 2, 480, s2, C_ACC, 1);
	}
	/* account actions row */
	if (!loading && d->loaded) {
		const char *zl[6] = { "点赞", "投币", "收藏", "关注UP", "稍后", "下载" };
		const char *el[6] = { "Like", "Coin", "Fav", "Follow", "Later", "Save" };
		int i;
		{
			int ag = 6, aw = (FBW - 24 - 5 * ag) / 6, ax0 = (FBW - (6 * aw + 5 * ag)) / 2;
			for (i = 0; i < 6; i++) {
				const char *lb = LX(zl[i], el[i]);
				fill(ax0 + i * (aw + ag), 592, aw, 42, C_CARD);
				text(ax0 + i * (aw + ag) + (aw - text_w(lb, 1)) / 2, 605, lb, C_ACC, 1);
			}
		}
		if (g_dt_msg[0]) {
			char mc[80];
			utf8_snip(g_dt_msg, mc, 76);
			text((FBW - text_w(mc, 1)) / 2, 650, mc, 0xffd166, 1);
		}
	}
	/* buttons */
	{
		const char *ps = LX("播放", "Play");
		fill(20, 676, FBW - 40, 54, C_ACC);
		text((FBW - text_w(ps, 2)) / 2, 692, ps, 0xffffff, 2);
		{
			int bw2 = (FBW - 52) / 2, bx2 = 32 + bw2;
			if (!loading && d->loaded) {
				int w = text_w(LX("评论", "Comments"), 1);
				fill(20, 744, bw2, 50, C_SEL);
				text(20 + (bw2 - w) / 2, 761, LX("评论", "Comments"), C_FG, 1);
				w = text_w(LX("相关推荐", "Related"), 1);
				fill(bx2, 744, bw2, 50, C_SEL);
				text(bx2 + (bw2 - w) / 2, 761, LX("相关推荐", "Related"), C_FG, 1);
			} else {
				fill(bx2, 744, bw2, 50, C_SEL);
				text(bx2 + (bw2 - text_w(LX("返回", "Back"), 1)) / 2, 761, LX("返回", "Back"), C_FG, 1);
			}
		}
	}
}



/* ---------------- local watch history ---------------- */
typedef struct { char bvid[16]; char title[180]; char owner[48]; char pic[220]; long long ts; } HistEnt;
#define MAXHIST 100
static HistEnt g_hist[MAXHIST];
static int g_hist_n, g_hist_scroll, g_hist_totalH;

static void history_path(char *out, size_t n)
{
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	char base[400];
	if (ad && *ad) snprintf(base, sizeof base, "%s\\the-damn-small-bili", ad);
	else snprintf(base, sizeof base, "dmsbili_data");
	CreateDirectoryA(base, NULL);
	snprintf(out, n, "%s\\history.tsv", base);
#elif defined(PLAT_ANDROID)
	snprintf(out, n, "history.tsv");
#else
	const char *h = getenv("HOME");
	if (h && *h) {
		char base[380];
		snprintf(base, sizeof base, "%s/.cache", h);
		mkdir(base, 0755);
		snprintf(base, sizeof base, "%s/.cache/dmsbili", h);
		mkdir(base, 0755);
		snprintf(out, n, "%s/.cache/dmsbili/history.tsv", h);
	} else snprintf(out, n, "history.tsv");
#endif
}

static void history_load(void)
{
	char p[540]; FILE *f; char line[1024];
	g_hist_n = 0;
	history_path(p, sizeof p);
	f = fopen(p, "rb");
	if (!f) return;
	while (g_hist_n < MAXHIST && fgets(line, sizeof line, f)) {
		char *f1 = line, *f2, *f3, *f4, *f5;
		int l = (int)strlen(line);
		while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
		f2 = strchr(f1, '\t'); if (!f2) continue; *f2++ = 0;
		f3 = strchr(f2, '\t'); if (!f3) continue; *f3++ = 0;
		f4 = strchr(f3, '\t'); if (!f4) continue; *f4++ = 0;
		f5 = strchr(f4, '\t'); if (!f5) continue; *f5++ = 0;
		if (!f1[0]) continue;
		memset(&g_hist[g_hist_n], 0, sizeof(HistEnt));
		snprintf(g_hist[g_hist_n].bvid, sizeof g_hist[g_hist_n].bvid, "%s", f1);
		g_hist[g_hist_n].ts = atoll(f2);
		snprintf(g_hist[g_hist_n].title, sizeof g_hist[g_hist_n].title, "%s", f3);
		snprintf(g_hist[g_hist_n].owner, sizeof g_hist[g_hist_n].owner, "%s", f4);
		snprintf(g_hist[g_hist_n].pic, sizeof g_hist[g_hist_n].pic, "%s", f5);
		g_hist_n++;
	}
	fclose(f);
}

static void history_save(void)
{
	char p[540]; FILE *f; int i;
	history_path(p, sizeof p);
	f = fopen(p, "wb");
	if (!f) return;
	for (i = 0; i < g_hist_n; i++)
		fprintf(f, "%s\t%lld\t%s\t%s\t%s\n", g_hist[i].bvid, g_hist[i].ts, g_hist[i].title, g_hist[i].owner, g_hist[i].pic);
	fclose(f);
}

static void history_add(const char *bvid, const char *title, const char *owner, const char *pic)
{
	int i, j;
	if (!bvid || !bvid[0] || !title || !title[0]) return;
	for (i = 0; i < g_hist_n; i++) if (!strcmp(g_hist[i].bvid, bvid)) {
		for (j = i; j < g_hist_n - 1; j++) g_hist[j] = g_hist[j + 1];
		g_hist_n--;
		break;
	}
	if (g_hist_n >= MAXHIST) g_hist_n = MAXHIST - 1;
	for (j = g_hist_n; j > 0; j--) g_hist[j] = g_hist[j - 1];
	memset(&g_hist[0], 0, sizeof(HistEnt));
	snprintf(g_hist[0].bvid, sizeof g_hist[0].bvid, "%s", bvid);
	snprintf(g_hist[0].title, sizeof g_hist[0].title, "%s", title);
	snprintf(g_hist[0].owner, sizeof g_hist[0].owner, "%s", owner ? owner : "");
	snprintf(g_hist[0].pic, sizeof g_hist[0].pic, "%s", pic ? pic : "");
	g_hist[0].ts = (long long)time(NULL);
	g_hist_n++;
	history_save();
}

/* ---------------- playback resume progress (bvid + cid) ---------------- */
typedef struct { char bvid[16]; long long cid, pos_ms, dur_ms, ts; } ProgEnt;
#define MAXPROG 400
static ProgEnt g_prog[MAXPROG];
static int g_prog_n, g_prog_loaded;

static void progress_path(char *out, size_t n)
{
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	char base[400];
	if (ad && *ad) snprintf(base, sizeof base, "%s\\the-damn-small-bili", ad);
	else snprintf(base, sizeof base, "dmsbili_data");
	CreateDirectoryA(base, NULL);
	snprintf(out, n, "%s\\progress.tsv", base);
#elif defined(PLAT_ANDROID)
	snprintf(out, n, "progress.tsv");
#else
	const char *h = getenv("HOME");
	if (h && *h) {
		char base[380];
		snprintf(base, sizeof base, "%s/.cache", h);
		mkdir(base, 0755);
		snprintf(base, sizeof base, "%s/.cache/dmsbili", h);
		mkdir(base, 0755);
		snprintf(out, n, "%s/.cache/dmsbili/progress.tsv", h);
	} else snprintf(out, n, "progress.tsv");
#endif
}

static void progress_load(void)
{
	char p[540], line[256]; FILE *f;
	if (g_prog_loaded) return;
	g_prog_loaded = 1;
	g_prog_n = 0;
	progress_path(p, sizeof p);
	f = fopen(p, "rb");
	if (!f) return;
	while (g_prog_n < MAXPROG && fgets(line, sizeof line, f)) {
		char bv[20] = ""; long long cid = 0, pos = 0, dur = 0, ts = 0;
		int l = (int)strlen(line);
		while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
		if (sscanf(line, "%15[^\t]\t%lld\t%lld\t%lld\t%lld", bv, &cid, &pos, &dur, &ts) != 5) continue;
		if (!bv[0] || cid <= 0 || pos < 0) continue;
		memset(&g_prog[g_prog_n], 0, sizeof(ProgEnt));
		snprintf(g_prog[g_prog_n].bvid, sizeof g_prog[g_prog_n].bvid, "%s", bv);
		g_prog[g_prog_n].cid = cid;
		g_prog[g_prog_n].pos_ms = pos;
		g_prog[g_prog_n].dur_ms = dur > 0 ? dur : 0;
		g_prog[g_prog_n].ts = ts;
		g_prog_n++;
	}
	fclose(f);
}

static void progress_save_file(void)
{
	char p[540]; FILE *f; int i;
	progress_path(p, sizeof p);
	f = fopen(p, "wb");
	if (!f) return;
	for (i = 0; i < g_prog_n; i++)
		fprintf(f, "%s\t%lld\t%lld\t%lld\t%lld\n", g_prog[i].bvid, g_prog[i].cid, g_prog[i].pos_ms, g_prog[i].dur_ms, g_prog[i].ts);
	fclose(f);
}

/* returns saved position in ms; cid<=0 means "latest page for this bvid" */
static long long progress_get(const char *bvid, long long cid, long long *dur_out)
{
	int i, best = -1;
	long long bestts = -1;
	if (dur_out) *dur_out = 0;
	if (!bvid || !bvid[0]) return 0;
	progress_load();
	for (i = 0; i < g_prog_n; i++) {
		if (strcmp(g_prog[i].bvid, bvid)) continue;
		if (cid > 0 && g_prog[i].cid != cid) continue;
		if (g_prog[i].ts > bestts) { bestts = g_prog[i].ts; best = i; }
	}
	if (best < 0) return 0;
	if (dur_out) *dur_out = g_prog[best].dur_ms;
	return g_prog[best].pos_ms;
}

static void progress_del(const char *bvid, long long cid)
{
	int i, j, changed = 0;
	if (!bvid || !bvid[0] || cid <= 0) return;
	progress_load();
	for (i = 0; i < g_prog_n; i++) {
		if (!strcmp(g_prog[i].bvid, bvid) && g_prog[i].cid == cid) {
			for (j = i; j < g_prog_n - 1; j++) g_prog[j] = g_prog[j + 1];
			g_prog_n--;
			changed = 1;
			break;
		}
	}
	if (changed) progress_save_file();
}

static void progress_set(const char *bvid, long long cid, long long pos_ms, long long dur_ms)
{
	int i, j, found = -1;
	if (!bvid || !bvid[0] || cid <= 0 || pos_ms < 3000) return;
	progress_load();
	for (i = 0; i < g_prog_n; i++) {
		if (!strcmp(g_prog[i].bvid, bvid) && g_prog[i].cid == cid) { found = i; break; }
	}
	if (found >= 0) {
		for (j = found; j > 0; j--) g_prog[j] = g_prog[j - 1];
		g_prog_n--;
	} else {
		if (g_prog_n >= MAXPROG) g_prog_n = MAXPROG - 1;
		for (j = g_prog_n; j > 0; j--) g_prog[j] = g_prog[j - 1];
	}
	memset(&g_prog[0], 0, sizeof(ProgEnt));
	snprintf(g_prog[0].bvid, sizeof g_prog[0].bvid, "%s", bvid);
	g_prog[0].cid = cid;
	g_prog[0].pos_ms = pos_ms;
	g_prog[0].dur_ms = dur_ms > 0 ? dur_ms : 0;
	g_prog[0].ts = (long long)time(NULL);
	g_prog_n++;
	progress_save_file();
}

static void draw_history(void)
{
	int y, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("历史记录 (%d)", "History (%d)"), g_hist_n);
		text(68, 14, tb, C_FG, 1);
	}
	fill(FBW - 78, 6, 66, 34, C_CARD);
	text(FBW - 78 + (66 - text_w(LX("清空", "Clear"), 1)) / 2, 15, LX("清空", "Clear"), C_DIM, 1);
	if (!g_hist_n) {
		const char *s0 = LX("还没有观看记录", "No history yet");
		text((FBW - text_w(s0, 1)) / 2, 120, s0, C_DIM, 1);
		g_hist_totalH = 0;
		return;
	}
	g_hist_totalH = g_hist_n * 66;
	y = 48 - g_hist_scroll;
	for (i = 0; i < g_hist_n; i++, y += 66) {
		char cut[48], sub[80];
		if (y + 66 < 44 || y > FBH) continue;
		utf8_snip(g_hist[i].title[0] ? g_hist[i].title : g_hist[i].bvid, cut, 78);
		text(12, y + 8, cut, C_FG, 1);
		{
			char ds[24] = ""; time_t tt = (time_t)g_hist[i].ts; struct tm *tmv = localtime(&tt);
			if (tmv) snprintf(ds, sizeof ds, "%04d-%02d-%02d %02d:%02d", tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday, tmv->tm_hour, tmv->tm_min);
			snprintf(sub, sizeof sub, "%s  %s", g_hist[i].owner, ds);
			utf8_snip(sub, cut, 72);
			text(12, y + 34, cut, C_DIM, 1);
			{
				long long pdur = 0, ppos = progress_get(g_hist[i].bvid, 0, &pdur);
				if (ppos > 3000) {
					int bw = FBW - 24, fw = 0;
					if (pdur > 0) {
						fw = (int)((double)ppos * (double)bw / (double)pdur);
						if (fw > bw) fw = bw;
						if (fw < 4) fw = 4;
					}
					fill(12, y + 59, bw, 2, C_SEL);
					if (fw > 0) fill(12, y + 59, fw, 2, C_ACC);
				}
			}
		}
		fill(12, y + 65, FBW - 24, 1, C_SEL);
	}
}

static void history_open(void)
{
	history_load();
	g_hist_scroll = 0;
	state = ST_HISTORY;
}


/* ---------------- account actions: like / coin / fav / follow ---------------- */
static char *api_post_web(const char *url, const char *body)
{
#ifdef PLAT_WIN
	char hdr[1600]; size_t n = 0;
	snprintf(hdr, sizeof hdr, "Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\nReferer: %s\r\nOrigin: https://www.bilibili.com\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", REF, g_b3, g_b4, g_cookie);
	return (char *)win_http_post(url, body, hdr, &n, UA_D);
#elif defined(PLAT_ANDROID)
	{
		char hdr[800]; size_t n = 0;
		snprintf(hdr, sizeof hdr, "Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\nReferer: %s\r\nOrigin: https://www.bilibili.com\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", REF, g_b3, g_b4, g_cookie);
		return (char *)j_http_post(url, body, hdr, &n);
	}
#else
	char cmd[4096];
	snprintf(cmd, sizeof cmd, CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e '%s' -H 'Content-Type: application/x-www-form-urlencoded' -H 'Cookie: buvid3=%s; buvid4=%s; %s' --data-binary '%s' '%s' 2>/dev/null", UA_D, REF, g_b3, g_b4, g_cookie, body, url);
	return sh("%s", cmd);
#endif
}

static char *api_post_vc(const char *url, const char *body)
{
#ifdef PLAT_WIN
	char hdr[1600]; size_t n = 0;
	snprintf(hdr, sizeof hdr, "Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\nReferer: https://message.bilibili.com/\r\nOrigin: https://message.bilibili.com\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", g_b3, g_b4, g_cookie);
	return (char *)win_http_post(url, body, hdr, &n, UA_D);
#elif defined(PLAT_ANDROID)
	{
		char hdr[800]; size_t n = 0;
		snprintf(hdr, sizeof hdr, "Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\nReferer: https://message.bilibili.com/\r\nOrigin: https://message.bilibili.com\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", g_b3, g_b4, g_cookie);
		return (char *)j_http_post(url, body, hdr, &n);
	}
#else
	char cmd[7000];
	snprintf(cmd, sizeof cmd, CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e 'https://message.bilibili.com/' -H 'Content-Type: application/x-www-form-urlencoded' -H 'Cookie: buvid3=%s; buvid4=%s; %s' --data-binary '%s' '%s' 2>/dev/null", UA_D, g_b3, g_b4, g_cookie, body, url);
	return sh("%s", cmd);
#endif
}

static char *api_post_json_web(const char *url, const char *body)
{
#ifdef PLAT_WIN
	char hdr[1600]; size_t n = 0;
	snprintf(hdr, sizeof hdr, "Content-Type: application/json\r\nAccept: application/json\r\nReferer: https://www.bilibili.com/\r\nOrigin: https://www.bilibili.com\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", g_b3, g_b4, g_cookie);
	return (char *)win_http_post(url, body, hdr, &n, UA_D);
#elif defined(PLAT_ANDROID)
	{
		char hdr[900]; size_t n = 0;
		snprintf(hdr, sizeof hdr, "Content-Type: application/json\r\nAccept: application/json\r\nReferer: https://www.bilibili.com/\r\nOrigin: https://www.bilibili.com\r\nCookie: buvid3=%s; buvid4=%s; %s\r\n", g_b3, g_b4, g_cookie);
		return (char *)j_http_post(url, body, hdr, &n);
	}
#else
	char cmd[4096];
	snprintf(cmd, sizeof cmd, CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e '%s' -H 'Content-Type: application/json' -H 'Cookie: buvid3=%s; buvid4=%s; %s' --data-binary '%s' '%s' 2>/dev/null", UA_D, REF, g_b3, g_b4, g_cookie, body, url);
	return sh("%s", cmd);
#endif
}

static void csrf_get(char *o, size_t n)
{
	const char *p = strstr(g_cookie, "bili_jct=");
	size_t i = 0;
	o[0] = 0;
	if (!p) return;
	p += 9;
	while (*p && *p != ';' && *p != ' ' && i + 1 < n) o[i++] = *p++;
	o[i] = 0;
}

static void clip_set(const char *utf8)
{
#ifdef PLAT_WIN
	int len;
	HANDLE h;
	if (!OpenClipboard(g_wnd)) return;
	EmptyClipboard();
	len = MultiByteToWideChar(CP_UTF8, 0, utf8 ? utf8 : "", -1, NULL, 0);
	h = GlobalAlloc(GMEM_MOVEABLE, (size_t)len * sizeof(wchar_t));
	if (h) {
		wchar_t *w = (wchar_t *)GlobalLock(h);
		if (w) { MultiByteToWideChar(CP_UTF8, 0, utf8 ? utf8 : "", -1, w, len); GlobalUnlock(h); SetClipboardData(CF_UNICODETEXT, h); }
	}
	CloseClipboard();
#else
	(void)utf8;
#endif
}

static void acct_do(int kind)
{
	char csrf[80], body[900], msg[140];
	char *js;
	long long code;
	const char *nm;
	dt_toast_reset: ;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("Cookie 缺 bili_jct，请重新登录", "Cookie has no bili_jct, log in again")); return; }
	g_dt_msg[0] = 0;
	if (kind == 0) {
		snprintf(body, sizeof body, "bvid=%s&like=1&csrf=%s", g_dt.bvid, csrf);
		js = api_post_web("https://api.bilibili.com/x/web-interface/archive/like", body);
		if (!js) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("网络错误", "Network error")); return; }
		code = jnum(js, "code", 0);
		if (code == 0) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("已点赞", "Liked"));
		else if (code == 65006) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("已经赞过了", "Already liked"));
		else { char *m = jstr(js, "message", 0); snprintf(g_dt_msg, sizeof g_dt_msg, "%s(%lld)", m ? m : "fail", code); free(m); }
		free(js);
	} else if (kind == 1) {
		snprintf(body, sizeof body, "bvid=%s&multiply=1&select_like=0&cross_refer=1&csrf=%s", g_dt.bvid, csrf);
		js = api_post_web("https://api.bilibili.com/x/web-interface/coin/add", body);
		if (!js) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("网络错误", "Network error")); return; }
		code = jnum(js, "code", 0);
		if (code == 0) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("投币成功", "Coin added"));
		else if (code == -102) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("硬币不足", "Not enough coins"));
		else { char *m = jstr(js, "message", 0); snprintf(g_dt_msg, sizeof g_dt_msg, "%s(%lld)", m ? m : "fail", code); free(m); }
		free(js);
	} else if (kind == 2) {
		char url[200], favname[60] = "";
		char *ls;
		long long fid = -1;
		snprintf(url, sizeof url, "https://api.bilibili.com/x/v2/fav/folder/created/list-all?rid=%lld&type=2", g_dt.aid);
		ls = api_get(url);
		if (ls) {
			const char *lo = strstr(ls, "\"list\":[");
			if (lo) {
				const char *idp = strstr(lo, "\"id\":");
				if (idp) fid = atoll(idp + 5);
				{
					const char *np = strstr(lo, "\"name\":\"");
					if (np) { int i = 0; np += 8; while (*np && *np != '"' && i < 55) favname[i++] = *np++; favname[i] = 0; }
				}
			}
			free(ls);
		}
		if (fid <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("没有找到收藏夹", "No favorite folder found")); return; }
		snprintf(body, sizeof body, "rid=%lld&type=2&add_media_ids=%lld&del_media_ids=&csrf=%s&platform=web", g_dt.aid, fid, csrf);
		js = api_post_web("https://api.bilibili.com/x/v3/fav/resource/deal", body);
		if (!js) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("网络错误", "Network error")); return; }
		code = jnum(js, "code", 0);
		if (code == 0) snprintf(g_dt_msg, sizeof g_dt_msg, LX("已收藏到「%s」", "Favorited: %s"), favname[0] ? favname : "默认收藏夹");
		else { char *m = jstr(js, "message", 0); snprintf(g_dt_msg, sizeof g_dt_msg, "%s(%lld)", m ? m : "fail", code); free(m); }
		free(js);
	} else if (kind == 3) {
		if (g_dt.owner_mid <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("缺少 UP 主 ID", "UP id unknown")); return; }
		snprintf(body, sizeof body, "fid=%lld&act=1&re_src=11&csrf=%s", g_dt.owner_mid, csrf);
		js = api_post_web("https://api.bilibili.com/x/relation/modify", body);
		if (!js) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("网络错误", "Network error")); return; }
		code = jnum(js, "code", 0);
		if (code == 0) snprintf(g_dt_msg, sizeof g_dt_msg, LX("已关注 %s", "Followed: %s"), g_dt.owner);
		else { char *m = jstr(js, "message", 0); snprintf(g_dt_msg, sizeof g_dt_msg, "%s(%lld)", m ? m : "fail", code); free(m); }
		free(js);
	}
	nm = msg; (void)nm;
}

/* ---------------- watch later (稍后再看) ---------------- */
typedef struct { long long aid; char bvid[16], title[150], owner[48], dur[16]; } WatchEnt;
static WatchEnt g_watch[40];
static int g_watch_n, g_watch_scroll, g_watch_totalH;
static char g_watch_msg[120];

static void watch_load(void)
{
	char *js, *q, *p;
	g_watch_n = 0; g_watch_scroll = 0; g_watch_msg[0] = 0;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_watch_msg, sizeof g_watch_msg, "%s", LX("请先登录后使用稍后再看", "Log in to use Watch Later")); return; }
	show_loading(LX("正在加载稍后再看...", "Loading watch later..."));
	js = api_get("https://api.bilibili.com/x/v2/history/toview?ps=30&pn=1");
	if (!js) { snprintf(g_watch_msg, sizeof g_watch_msg, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", 0) != 0) {
		char *m = jstr(js, "message", 0);
		snprintf(g_watch_msg, sizeof g_watch_msg, "%s(%lld)", m && m[0] ? m : (LX("加载失败", "Load failed")), jnum(js, "code", 0));
		free(m); free(js); return;
	}
	p = strstr(js, "\"list\":");
	if (!p) p = strstr(js, "\"data\":[");
	if (p) {
		q = strchr(p, '[');
		if (q) q++;
		while (q && *q && g_watch_n < 40) {
			const char *st, *en; int n; char *buf, *t;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			st = q; en = json_obj_end(st); n = (int)(en - st);
			if (n <= 0 || n > 30000) break;
			buf = malloc((size_t)n + 1); if (!buf) break;
			memcpy(buf, st, (size_t)n); buf[n] = 0;
			{
				WatchEnt *w = &g_watch[g_watch_n];
				memset(w, 0, sizeof *w);
				w->aid = jnum(buf, "aid", 0);
				t = jstr(buf, "bvid", 0); if (t) { snprintf(w->bvid, sizeof w->bvid, "%s", t); free(t); }
				t = jstr(buf, "title", 0); if (t) { strip_html(t); snprintf(w->title, sizeof w->title, "%s", t); free(t); }
				t = jstr(buf, "pic", 0); free(t);
				{
					long long d = jnum(buf, "duration", -1);
					if (d >= 0) {
						if (d > 3600) snprintf(w->dur, sizeof w->dur, "%lld:%02lld:%02lld", d / 3600, (d % 3600) / 60, d % 60);
						else snprintf(w->dur, sizeof w->dur, "%lld:%02lld", d / 60, d % 60);
					}
				}
				{
					const char *ow = strstr(buf, "\"owner\":{");
					if (ow) { t = jstr(buf, "name", (int)(ow - buf)); if (t) { snprintf(w->owner, sizeof w->owner, "%s", t); free(t); } }
				}
				if (w->aid > 0 || w->bvid[0]) g_watch_n++;
			}
			free(buf);
			q = (char *)en;
			while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
			if (*q == ']') break;
		}
	}
	free(js);
}

static void watch_open(void) { watch_load(); state = ST_WATCH; }

static void watch_add_current(void)
{
	char csrf[80], body[260], *js; long long aid, code;
	if (g_dt.aid <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("缺少 aid，稍后再试", "Missing aid")); return; }
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("请先登录", "Log in first")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	aid = g_dt.aid;
	snprintf(body, sizeof body, "aid=%lld&csrf=%s", aid, csrf);
	js = api_post_web("https://api.bilibili.com/x/v2/history/toview/add", body);
	if (!js) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("网络错误", "Network error")); return; }
	code = jnum(js, "code", -1);
	if (code == 0) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("已加入稍后再看", "Added to Watch Later"));
	else {
		char *m = jstr(js, "message", 0);
		snprintf(g_dt_msg, sizeof g_dt_msg, "%s(%lld)%s", LX("加入失败", "Failed"), code, m ? m : "");
		free(m);
	}
	free(js);
}

static void watch_remove(int i)
{
	char csrf[80], body[300], *js; long long code;
	if (i < 0 || i >= g_watch_n) return;
	csrf_get(csrf, sizeof csrf);
	snprintf(body, sizeof body, "aid=%lld&csrf=%s", g_watch[i].aid, csrf);
	/* Bilibili accepts resources=aid list for batch removal */
	snprintf(body, sizeof body, "resources=%lld&csrf=%s", g_watch[i].aid, csrf);
	js = api_post_web("https://api.bilibili.com/x/v2/history/toview/del", body);
	if (!js) { snprintf(g_watch_msg, sizeof g_watch_msg, "%s", LX("网络错误", "Network error")); return; }
	code = jnum(js, "code", -1);
	if (code == 0) {
		int k; for (k = i; k < g_watch_n - 1; k++) g_watch[k] = g_watch[k + 1];
		g_watch_n--; snprintf(g_watch_msg, sizeof g_watch_msg, "%s", LX("已移除", "Removed"));
	} else snprintf(g_watch_msg, sizeof g_watch_msg, "%s(%lld)", LX("移除失败", "Remove failed"), code);
	free(js);
}

static void draw_watch(void)
{
	int y, i, en = g_lang >= 3;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("稍后再看 (%d)", "Watch Later (%d)"), g_watch_n);
		text(68, 14, tb, C_FG, 1);
	}
	if (g_watch_msg[0]) {
		int mw = text_w(g_watch_msg, 1);
		fill((FBW - mw) / 2 - 10, 48, mw + 20, 26, C_CARD);
		text((FBW - mw) / 2, 53, g_watch_msg, C_ACC, 1);
	}
	if (!g_watch_n) {
		const char *s0 = g_watch_msg[0] ? "" : (LX("这里是空的，去视频详情页点「稍后」加入", "Nothing here. Add from a video detail page."));
		if (s0[0]) text((FBW - text_w(s0, 1)) / 2, 110, s0, C_DIM, 1);
		g_watch_totalH = 0;
		return;
	}
	g_watch_totalH = g_watch_n * 70;
	y = 78 - g_watch_scroll;
	for (i = 0; i < g_watch_n; i++, y += 70) {
		char cut[72], tb[200];
		if (y + 70 < 44 || y > FBH) continue;
		fill(10, y, FBW - 20, 64, C_CARD);
		snprintf(tb, sizeof tb, "%s", g_watch[i].title[0] ? g_watch[i].title : g_watch[i].bvid);
		utf8_snip(tb, cut, 70);
		text(20, y + 10, cut, C_FG, 1);
		{
			char sub[100];
			snprintf(sub, sizeof sub, "%s  %s", g_watch[i].owner, g_watch[i].dur);
			text(20, y + 38, sub, C_DIM, 1);
		}
		fill(FBW - 76, y + 14, 60, 36, C_SEL);
		text(FBW - 76 + (60 - text_w(LX("移除", "Del"), 1)) / 2, y + 24, LX("移除", "Del"), 0xff8080, 1);
	}
}

/* ---------------- following list ---------------- */
typedef struct { long long mid; char uname[48]; char sign[60]; } FollowEnt;
static FollowEnt g_flw[60];
static int g_flw_n, g_flw_scroll, g_flw_totalH;
static char g_flw_msg[90];
static long long g_flw_mid, g_flw_owner;
static int g_flw_mode, g_flw_back; /* 0 following, 1 followers */

static void follow_load(void)
{
	char url[260];
	char *js, *p, *q;
	long long mid = g_flw_mid > 0 ? g_flw_mid : g_my_mid;
	g_flw_n = 0;
	g_flw_msg[0] = 0;
	if (!mid) { snprintf(g_flw_msg, sizeof g_flw_msg, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	if (g_flw_mode == 1) snprintf(url, sizeof url, "https://api.bilibili.com/x/relation/followers?vmid=%lld&pn=1&ps=50&order=desc", mid);
	else snprintf(url, sizeof url, "https://api.bilibili.com/x/relation/followings?vmid=%lld&pn=1&ps=50&order=desc", mid);
	js = api_get(url);
	if (!js) { snprintf(g_flw_msg, sizeof g_flw_msg, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", 0) != 0) {
		char *m = jstr(js, "message", 0);
		snprintf(g_flw_msg, sizeof g_flw_msg, "%s(%lld)", m ? m : "fail", jnum(js, "code", 0));
		free(m); free(js);
		return;
	}
	p = strstr(js, "\"list\":[");
	if (p) {
		q = strchr(p, '[') + 1;
		while (*q && g_flw_n < 60) {
			const char *st, *en; int n; char *buf, *t;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			st = q; en = json_obj_end(st); n = (int)(en - st);
			buf = malloc((size_t)n + 1); memcpy(buf, st, (size_t)n); buf[n] = 0;
			{
				FollowEnt *fe = &g_flw[g_flw_n];
				memset(fe, 0, sizeof *fe);
				fe->mid = jnum(buf, "mid", 0);
				t = jstr(buf, "uname", 0); if (t) { snprintf(fe->uname, sizeof fe->uname, "%s", t); free(t); }
				t = jstr(buf, "sign", 0); if (t) { snprintf(fe->sign, sizeof fe->sign, "%s", t); free(t); }
				if (fe->uname[0]) g_flw_n++;
			}
			free(buf);
			q = (char *)en;
			while (*q == ',' || *q == ' ') q++;
			if (*q == ']') break;
		}
	}
	free(js);
}

static void follow_open(void)
{
	g_flw_mid = g_my_mid; g_flw_owner = g_my_mid; g_flw_mode = 0; g_flw_back = ST_MINE;
	follow_load();
	g_flw_scroll = 0;
	state = ST_FOLLOW;
}

static void follow_open_user(long long mid, int mode, int back_state)
{
	if (mid <= 0) return;
	g_flw_mid = mid; g_flw_owner = mid; g_flw_mode = mode; g_flw_back = back_state;
	follow_load();
	g_flw_scroll = 0;
	state = ST_FOLLOW;
}

static void draw_follow(void)
{
	int y, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		int own = (g_flw_mid <= 0 || g_flw_mid == g_my_mid);
		if (g_flw_mode == 1) snprintf(tb, sizeof tb, LX("粉丝 (%d)", "Followers (%d)"), g_flw_n);
		else snprintf(tb, sizeof tb, own ? LX("我的关注 (%d)", "Following (%d)") : LX("TA 的关注 (%d)", "Their following (%d)"), g_flw_n);
		text(68, 14, tb, C_FG, 1);
	}
	if (g_flw_msg[0]) {
		text(20, 100, g_flw_msg, C_DIM, 1);
		g_flw_totalH = 0;
		return;
	}
	if (!g_flw_n) {
		const char *s0 = LX("还没有关注任何人", "Not following anyone yet");
		text(20, 100, s0, C_DIM, 1);
		g_flw_totalH = 0;
		return;
	}
	g_flw_totalH = g_flw_n * 62;
	y = 48 - g_flw_scroll;
	for (i = 0; i < g_flw_n; i++, y += 62) {
		char cut[64];
		if (y + 62 < 44 || y > FBH) continue;
		utf8_snip(g_flw[i].uname, cut, 60);
		text(12, y + 8, cut, C_ACC, 1);
		utf8_snip(g_flw[i].sign[0] ? g_flw[i].sign : " ", cut, 78);
		text(12, y + 32, cut, C_DIM, 1);
		if (g_flw_mode == 0 && (g_flw_mid <= 0 || g_flw_mid == g_my_mid)) {
			fill(FBW - 82, y + 12, 70, 38, C_SEL);
			text(FBW - 82 + (70 - text_w(LX("取关", "Unfollow"), 1)) / 2, y + 23, LX("取关", "Unfollow"), 0xff8080, 1);
		} else {
			text(FBW - 58, y + 23, ">", C_DIM, 1);
		}
		fill(12, y + 61, FBW - 24, 1, C_SEL);
	}
}


/* ---------------- following dynamics feed ---------------- */
typedef struct {
	char author[48]; char time[24]; char text[240]; char bvid[16]; char title[140];
	int is_video; int major;
	char id[28]; long long article_id;
	long long like, fwd, cmt; int liked;
} DynEnt;
static DynEnt g_dyn[60];
static int g_dyn_n, g_dyn_scroll, g_dyn_totalH;
static char g_dyn_msg[90];
static char g_dyn_banner[110];
static DynEnt g_dynd;
static int g_dynd_ok, g_dynd_idx;

#define DYN_ROWH 118

static void dyn_parse_item(const char *ob, DynEnt *de)
{
	const char *ma, *md, *mj, *ms;
	char *t;
	memset(de, 0, sizeof *de);
	t = jstr(ob, "id_str", 0);
	if (t) { snprintf(de->id, sizeof de->id, "%s", t); free(t); }
	ma = strstr(ob, "\"module_author\":{");
	if (ma) {
		t = jstr(ma, "name", 0); if (t) { snprintf(de->author, sizeof de->author, "%s", t); free(t); }
		t = jstr(ma, "pub_time", 0); if (t) { snprintf(de->time, sizeof de->time, "%s", t); free(t); }
	}
	md = strstr(ob, "\"module_dynamic\":{");
	mj = md ? strstr(md, "\"major\":{") : NULL;
	if (md) {
		const char *ds = strstr(md, "\"desc\":{");
		if (ds) { t = jstr(ds, "text", 0); if (t) { snprintf(de->text, sizeof de->text, "%s", t); free(t); } }
	}
	if (mj) {
		char *mt = jstr(mj, "type", 0);
		if (mt && strstr(mt, "ARTICLE")) {
			const char *ar = strstr(mj, "\"article\":{");
			if (ar) {
				de->major = 3;
				de->article_id = jnum(ar, "id", 0);
				t = jstr(ar, "title", 0);
				if (t) { snprintf(de->title, sizeof de->title, "%s", t); free(t); }
				t = jstr(ar, "desc", 0);
				if (t) { if (!de->text[0]) snprintf(de->text, sizeof de->text, "%s", t); free(t); }
			}
		} else if (mt && strstr(mt, "OPUS")) {
			const char *op = strstr(mj, "\"opus\":{");
			de->major = 4;
			if (op) {
				char *ot = jstr(op, "title", 0);
				const char *sm = strstr(op, "\"summary\":{");
				char *st = sm ? jstr(sm, "text", 0) : NULL;
				if (ot) { snprintf(de->title, sizeof de->title, "%s", ot); free(ot); }
				if (st && st[0]) snprintf(de->text, sizeof de->text, "%s", st);
				else if (de->title[0]) snprintf(de->text, sizeof de->text, "%s", de->title);
				free(st);
			}
		} else if (mt && strstr(mt, "DRAW")) {
			de->major = 2;
		}
		free(mt);
	}
	{
		const char *ar = mj ? strstr(mj, "\"archive\":{") : NULL;
		if (!ar && md) ar = strstr(md, "\"archive\":{");
		if (ar) {
			de->major = 1;
			t = jstr(ar, "bvid", 0);
			if (t) { snprintf(de->bvid, sizeof de->bvid, "%s", t); free(t); }
			t = jstr(ar, "title", 0); if (t) { snprintf(de->title, sizeof de->title, "%s", t); free(t); }
			if (de->bvid[0]) de->is_video = 1;
		}
	}
	if (!de->is_video) {
		const char *bj = strstr(ob, "\"bvid\":\"");
		if (bj) {
			int i = 0; bj += 8;
			while (*bj && *bj != '"' && i < 15) de->bvid[i++] = *bj++;
			de->bvid[i] = 0;
			if (de->bvid[0]) { de->is_video = 1; if (!de->major) de->major = 1; }
		}
	}
	ms = strstr(ob, "\"module_stat\":{");
	if (ms) {
		const char *lk = strstr(ms, "\"like\":{");
		const char *fw = strstr(ms, "\"forward\":{");
		const char *cm = strstr(ms, "\"comment\":{");
		if (lk) {
			const char *le = json_obj_end(lk);
			const char *st = strstr(lk, "\"status\":true");
			de->like = jnum(lk, "count", 0);
			if (st && st < le) de->liked = 1;
		}
		if (fw) de->fwd = jnum(fw, "count", 0);
		if (cm) de->cmt = jnum(cm, "count", 0);
	}
	if (!de->text[0] && de->title[0]) snprintf(de->text, sizeof de->text, "%s", de->title);
}

static void dyn_open(void)
{
	char *js, *q;
	g_dyn_n = 0; g_dyn_scroll = 0; g_dyn_msg[0] = 0; g_dyn_banner[0] = 0;
	state = ST_DYNAMIC;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dyn_msg, sizeof g_dyn_msg, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	js = api_get_ua("https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/all?type=all&page=1&features=itemOpusStyle", UA_D);
	if (!js) { snprintf(g_dyn_msg, sizeof g_dyn_msg, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", 0) != 0) {
		char *m = jstr(js, "message", 0);
		snprintf(g_dyn_msg, sizeof g_dyn_msg, "%s(%lld)", m ? m : "fail", jnum(js, "code", 0));
		free(m); free(js); return;
	}
	q = strstr(js, "\"items\":[");
	if (q) {
		q = strchr(q, '[') + 1;
		while (*q && g_dyn_n < 60) {
			const char *st, *en; int n; char *ob;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			st = q; en = json_obj_end(st); n = (int)(en - st);
			ob = malloc((size_t)n + 1); memcpy(ob, st, (size_t)n); ob[n] = 0;
			{
				DynEnt *de = &g_dyn[g_dyn_n];
				dyn_parse_item(ob, de);
				if (de->author[0]) g_dyn_n++;
			}
			free(ob);
			q = (char *)en;
			while (*q == ',' || *q == ' ') q++;
			if (*q == ']') break;
		}
	}
	free(js);
	if (!g_dyn_n && !g_dyn_msg[0]) snprintf(g_dyn_msg, sizeof g_dyn_msg, "%s", LX("暂时没有关注动态", "No dynamics yet"));
}

static void draw_dynamic(void)
{
	int y, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("关注动态 (%d)", "Following feed (%d)"), g_dyn_n);
		text(68, 14, tb, C_FG, 1);
	}
	fill(FBW - 92, 8, 82, 28, C_ACC);
	text(FBW - 92 + (82 - text_w(LX("发布", "Post"), 1)) / 2, 14, LX("发布", "Post"), 0xffffff, 1);
	if (g_dyn_msg[0]) { text(20, 100, g_dyn_msg, C_DIM, 1); g_dyn_totalH = 0; return; }
	g_dyn_totalH = g_dyn_n * DYN_ROWH;
	y = 48 - g_dyn_scroll;
	for (i = 0; i < g_dyn_n; i++, y += DYN_ROWH) {
		char cut[120], head[100], cnt[64];
		if (y + DYN_ROWH < 44 || y > FBH) continue;
		snprintf(head, sizeof head, "%s%s%s", g_dyn[i].author, g_dyn[i].time[0] ? " · " : "", g_dyn[i].time);
		utf8_snip(head, cut, 72);
		text(12, y + 8, cut, C_ACC, 1);
		if (g_dyn[i].is_video) {
			char vb[200];
			utf8_snip(g_dyn[i].text[0] ? g_dyn[i].text : g_dyn[i].title, cut, 112);
			text(12, y + 30, cut, C_FG, 1);
			snprintf(vb, sizeof vb, "[%s] %s", g_dyn[i].bvid, g_dyn[i].title[0] ? g_dyn[i].title : g_dyn[i].text);
			utf8_snip(vb, cut, 112);
			text(12, y + 52, cut, C_DIM, 1);
		} else if (g_dyn[i].major == 3) {
			char ab[200];
			snprintf(ab, sizeof ab, "[专栏] %s", g_dyn[i].title[0] ? g_dyn[i].title : g_dyn[i].text);
			utf8_snip(ab, cut, 112);
			text(12, y + 30, cut, C_FG, 1);
			utf8_snip(g_dyn[i].text[0] ? g_dyn[i].text : " ", cut, 112);
			text(12, y + 52, cut, C_DIM, 1);
		} else {
			utf8_snip(g_dyn[i].text[0] ? g_dyn[i].text : LX("（图文动态）", "(image/text post)"), cut, 112);
			text(12, y + 30, cut, C_FG, 1);
			if (g_dyn[i].major == 4) text(12, y + 52, LX("（图文 / 专栏）", "(opus post)"), C_DIM, 1);
		}
		fill(12, y + 72, 116, 36, g_dyn[i].liked ? C_ACC : C_SEL);
		snprintf(cnt, sizeof cnt, "%s %lld", LX("赞", "Like"), g_dyn[i].like);
		text(12 + (116 - text_w(cnt, 1)) / 2, y + 82, cnt, g_dyn[i].liked ? 0xffffff : C_FG, 1);
		fill(136, y + 72, 116, 36, C_SEL);
		snprintf(cnt, sizeof cnt, "%s %lld", LX("转发", "Repost"), g_dyn[i].fwd);
		text(136 + (116 - text_w(cnt, 1)) / 2, y + 82, cnt, C_FG, 1);
		fill(260, y + 72, 92, 36, C_SEL);
		text(260 + (92 - text_w(LX("详情", "Open"), 1)) / 2, y + 82, LX("详情", "Open"), C_FG, 1);
		snprintf(cnt, sizeof cnt, "%s %lld", LX("评", "Cmts"), g_dyn[i].cmt);
		text(362, y + 82, cnt, C_DIM, 1);
		fill(12, y + DYN_ROWH - 2, FBW - 24, 1, C_SEL);
	}
	if (g_dyn_banner[0]) {
		char cutb[90];
		fill(10, FBH - 38, FBW - 20, 28, C_SEL);
		utf8_snip(g_dyn_banner, cutb, 44);
		text((FBW - text_w(cutb, 1)) / 2, FBH - 31, cutb, C_ACC, 1);
	}
}

static int dyn_find_idx(const char *id)
{
	int i;
	for (i = 0; i < g_dyn_n; i++) if (!strcmp(g_dyn[i].id, id)) return i;
	return -1;
}

static void dyn_json_esc(const char *s, char *o, int cap)
{
	int n = 0;
	while (*s && n < cap - 8) {
		unsigned char c = (unsigned char)*s++;
		if (c == '"' || c == '\\') { o[n++] = '\\'; o[n++] = (char)c; }
		else if (c == '\n') { o[n++] = '\\'; o[n++] = 'n'; }
		else if (c == '\r') { o[n++] = '\\'; o[n++] = 'r'; }
		else if (c == '\t') { o[n++] = '\\'; o[n++] = 't'; }
		else if (c >= 0x20) o[n++] = (char)c;
	}
	o[n] = 0;
}

static int dyn_commit(const char *text, const char *repost_id, char *err, int errn)
{
	char csrf[80], esc[1600], *body, *js, *m;
	char url[260];
	int ok = 0; long long code;
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(err, (size_t)errn, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return -1; }
	dyn_json_esc(text ? text : "", esc, sizeof esc);
	body = malloc(4096);
	if (!body) { snprintf(err, (size_t)errn, "oom"); return -1; }
	if (repost_id && repost_id[0]) {
		snprintf(body, 4096, "{\"dyn_req\":{\"content\":{\"contents\":[%s%s%s]},\"pics\":[],\"scene\":4,\"meta\":{\"app_meta\":{\"from\":\"create.dynamic.web\",\"mobi_app\":\"web\"}},\"option\":{\"aigc\":2}},\"web_repost_src\":{\"dyn_id_str\":\"%s\"}}",
		         esc[0] ? "{\"raw_text\":\"" : "", esc, esc[0] ? "\",\"type\":1,\"biz_id\":\"\"}" : "", repost_id);
	} else {
		snprintf(body, 4096, "{\"dyn_req\":{\"content\":{\"contents\":[{\"raw_text\":\"%s\",\"type\":1,\"biz_id\":\"\"}]},\"pics\":[],\"scene\":2,\"meta\":{\"app_meta\":{\"from\":\"create.dynamic.web\",\"mobi_app\":\"web\"}},\"option\":{\"aigc\":2}}}", esc);
	}
	snprintf(url, sizeof url, "https://api.bilibili.com/x/dynamic/feed/create/dyn?csrf=%s&platform=web", csrf);
	js = api_post_json_web(url, body);
	free(body);
	if (!js) { snprintf(err, (size_t)errn, "%s", LX("网络错误", "Network error")); return -1; }
	code = jnum(js, "code", -1);
	if (code == 0) ok = 1;
	else {
		m = jstr(js, "message", 0);
		snprintf(err, (size_t)errn, "%s(%lld)", (m && m[0]) ? m : "failed", code);
		free(m);
	}
	free(js);
	return ok ? 0 : -1;
}

static void dyn_do_like(DynEnt *de, int update_idx)
{
	char csrf[80], url[260], body[260], *js, *m;
	long long code;
	int ni;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("请先登录", "Log in first")); return; }
	if (!de->id[0]) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("缺少动态 ID", "Missing dynamic id")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	snprintf(url, sizeof url, "https://api.bilibili.com/x/dynamic/feed/dyn/thumb?csrf=%s", csrf);
	snprintf(body, sizeof body, "{\"dyn_id_str\":\"%s\",\"up\":%d}", de->id, de->liked ? 2 : 1);
	js = api_post_json_web(url, body);
	if (!js) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("网络错误", "Network error")); return; }
	code = jnum(js, "code", -1);
	if (code == 0) {
		de->liked = !de->liked;
		de->like += de->liked ? 1 : -1;
		if (de->like < 0) de->like = 0;
		snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", de->liked ? LX("已点赞", "Liked") : LX("已取消点赞", "Like removed"));
		ni = dyn_find_idx(de->id);
		if (ni >= 0 && update_idx >= 0 && &g_dyn[ni] != de) g_dyn[ni] = *de;
		if (g_dynd_ok && &g_dynd != de && !strcmp(g_dynd.id, de->id)) g_dynd = *de;
	} else {
		m = jstr(js, "message", 0);
		snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s(%lld)", (m && m[0]) ? m : "failed", code);
		free(m);
	}
	free(js);
}

static void dyn_do_forward(DynEnt *de)
{
	char err[110];
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("请先登录", "Log in first")); return; }
	if (!de->id[0]) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("缺少动态 ID", "Missing dynamic id")); return; }
	if (dyn_commit("", de->id, err, sizeof err) == 0) {
		int ni;
		de->fwd++;
		snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("转发成功", "Reposted"));
		ni = dyn_find_idx(de->id);
		if (ni >= 0 && &g_dyn[ni] != de) g_dyn[ni] = *de;
		if (g_dynd_ok && &g_dynd != de && !strcmp(g_dynd.id, de->id)) g_dynd = *de;
	} else snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", err);
}

static void dyn_publish_text(const char *text)
{
	char err[110], keep[110];
	const char *p = text;
	while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
	if (!p[0]) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("动态内容不能为空", "Post cannot be empty")); return; }
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", LX("请先登录", "Log in first")); return; }
	if (dyn_commit(p, NULL, err, sizeof err) != 0) { snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", err); return; }
#ifdef PLAT_WIN
	if (g_cin) SendMessageW(g_cin, WM_SETTEXT, 0, (LPARAM)L"");
#endif
	snprintf(keep, sizeof keep, "%s", LX("动态已发布", "Dynamic posted"));
	dyn_open();
	snprintf(g_dyn_banner, sizeof g_dyn_banner, "%s", keep);
}

static void dyn_post_open(void)
{
	state = ST_DYN_POST;
	g_dyn_banner[0] = 0;
#ifdef PLAT_WIN
	if (g_cin) SendMessageW(g_cin, WM_SETTEXT, 0, (LPARAM)L"");
	render(); bak_present();
	cin_focus();
#endif
}

static void dyn_open_detail(int idx)
{
	if (idx < 0 || idx >= g_dyn_n) return;
	g_dynd = g_dyn[idx];
	g_dynd_ok = 1; g_dynd_idx = idx;
	g_dyn_banner[0] = 0;
	state = ST_DYN_DETAIL;
}

static void draw_dyn_detail(void)
{
	char cut[120], cnt[64];
	int lines = 0, y = 62;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP); fill(0, 0, FBW, 2, C_ACC); fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	snprintf(cut, sizeof cut, "%s", g_dynd.author[0] ? g_dynd.author : LX("动态详情", "Dynamic"));
	text(68, 14, cut, C_FG, 1);
	if (g_dynd.time[0]) text(24, 48, g_dynd.time, C_DIM, 1);
	if (g_dynd.text[0]) lines = text_wrap(16, y, FBW - 32, g_dynd.text, C_FG, 1, 12);
	y += lines * 18 + 12;
	if (g_dynd.is_video) {
		char vb[220];
		snprintf(vb, sizeof vb, "[%s] %s", g_dynd.bvid, g_dynd.title[0] ? g_dynd.title : g_dynd.text);
		utf8_snip(vb, cut, 44);
		if (y < FBH - 190) text(16, y, cut, C_ACC, 1);
	} else if (g_dynd.major == 3) {
		char vb[220];
		snprintf(vb, sizeof vb, "[专栏] %s", g_dynd.title[0] ? g_dynd.title : g_dynd.text);
		utf8_snip(vb, cut, 44);
		if (y < FBH - 190) text(16, y, cut, C_ACC, 1);
	}
	if (g_dynd.is_video || g_dynd.major == 3) {
		fill(16, FBH - 170, FBW - 32, 44, C_ACC);
		snprintf(cut, sizeof cut, "%s", g_dynd.is_video ? LX("播放视频", "Play video") : LX("查看专栏", "Read article"));
		text((FBW - text_w(cut, 1)) / 2, FBH - 158, cut, 0xffffff, 1);
	}
	{
		int by = FBH - 108;
		fill(16, by, (FBW - 42) / 2, 46, g_dynd.liked ? C_ACC : C_SEL);
		snprintf(cnt, sizeof cnt, "%s %lld", LX("赞", "Like"), g_dynd.like);
		text(16 + ((FBW - 42) / 2 - text_w(cnt, 1)) / 2, by + 15, cnt, g_dynd.liked ? 0xffffff : C_FG, 1);
		fill(26 + (FBW - 42) / 2, by, (FBW - 42) / 2, 46, C_SEL);
		snprintf(cnt, sizeof cnt, "%s %lld", LX("转发", "Repost"), g_dynd.fwd);
		text(26 + (FBW - 42) / 2 + ((FBW - 42) / 2 - text_w(cnt, 1)) / 2, by + 15, cnt, C_FG, 1);
	}
	snprintf(cnt, sizeof cnt, "%s %lld    %s", LX("评论", "Comments"), g_dynd.cmt, g_dynd.id[0] ? g_dynd.id : "");
	utf8_snip(cnt, cut, 56);
	text(20, FBH - 52, cut, C_DIM, 1);
	if (g_dyn_banner[0]) {
		char cb[100];
		utf8_snip(g_dyn_banner, cb, 40);
		text((FBW - text_w(cb, 1)) / 2, FBH - 24, cb, C_ACC, 1);
	}
}

static void draw_dyn_post(void)
{
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP); fill(0, 0, FBW, 2, C_ACC); fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("发布动态", "New dynamic"), C_FG, 1);
#ifdef PLAT_WIN
	text(20, 70, LX("在下方输入框写动态内容，回车或点按钮发布", "Type below, press Enter or tap Post"), C_DIM, 1);
	fill(16, 504, FBW - 32, 118, C_CARD);
	fill(16, 504, FBW - 32, 2, C_ACC);
	fill(34, 632, FBW - 68, 48, C_ACC);
	text((FBW - text_w(LX("发布", "Post"), 1)) / 2, 645, LX("发布", "Post"), 0xffffff, 1);
#else
	text(20, 90, LX("安卓端暂未接入动态输入法", "Android input is not available"), C_DIM, 1);
	text(20, 120, LX("请先在 Windows 端发布，后续版本补齐", "Use the Windows client for now"), C_DIM, 1);
#endif
	if (g_dyn_banner[0]) {
		char cb[100]; utf8_snip(g_dyn_banner, cb, 40);
		text((FBW - text_w(cb, 1)) / 2, 696, cb, C_ACC, 1);
	}
}

static void dyn_tap(int sx, int sy)
{
	if (state == ST_DYN_POST) {
		if (sy < 44) { if (sx < 60) { cin_hide(); state = ST_DYNAMIC; } return; }
#ifdef PLAT_WIN
		if (sy >= 632 && sy < 680 && sx >= 34 && sx < FBW - 34) cin_submit();
		else cin_focus();
#endif
		return;
	}
	if (state == ST_DYN_DETAIL) {
		if (sy < 44) { if (sx < 60) state = ST_DYNAMIC; return; }
		if (sy >= FBH - 170 && sy < FBH - 126) {
			if (g_dynd.is_video) {
				Item hit; memset(&hit, 0, sizeof hit);
				snprintf(hit.bvid, sizeof hit.bvid, "%s", g_dynd.bvid);
				snprintf(hit.title, sizeof hit.title, "%s", g_dynd.title[0] ? g_dynd.title : g_dynd.text);
				snprintf(hit.owner, sizeof hit.owner, "%s", g_dynd.author);
				detail_open(&hit);
			} else if (g_dynd.major == 3 && g_dynd.article_id > 0) art_open_view(g_dynd.article_id);
			return;
		}
		if (sy >= FBH - 108 && sy < FBH - 62) {
			if (sx < FBW / 2) dyn_do_like(&g_dynd, 1);
			else dyn_do_forward(&g_dynd);
		}
		return;
	}
	if (state == ST_DYNAMIC) {
		if (sy < 44) {
			if (sx >= FBW - 96 && sx < FBW - 6) dyn_post_open();
			else if (sx < 60) mine_back();
			return;
		}
		if (sy >= 48 && g_dyn_n > 0) {
			int off = sy - 48 + g_dyn_scroll;
			int i = off / DYN_ROWH, ry = off % DYN_ROWH;
			if (i >= 0 && i < g_dyn_n) {
				if (ry >= 70 && ry < 114) {
					int px = sx;
					if (px >= 12 && px < 128) dyn_do_like(&g_dyn[i], i);
					else if (px >= 136 && px < 252) dyn_do_forward(&g_dyn[i]);
					else dyn_open_detail(i);
				} else if (g_dyn[i].is_video) {
					Item hit; memset(&hit, 0, sizeof hit);
					snprintf(hit.bvid, sizeof hit.bvid, "%s", g_dyn[i].bvid);
					snprintf(hit.title, sizeof hit.title, "%s", g_dyn[i].title[0] ? g_dyn[i].title : g_dyn[i].text);
					snprintf(hit.owner, sizeof hit.owner, "%s", g_dyn[i].author);
					detail_open(&hit);
				} else if (g_dyn[i].major == 3 && g_dyn[i].article_id > 0) {
					art_open_view(g_dyn[i].article_id);
				} else {
					dyn_open_detail(i);
				}
			}
		}
		return;
	}
}

/* ---------------- message center: replies / @ / likes / private messages ---------------- */
typedef struct { char head[72]; char body[200]; char title[140]; char bvid[16]; char when[24]; } MsgEnt;
static MsgEnt g_msg[60];
static int g_msg_n, g_msg_scroll, g_msg_totalH, g_msg_tab;
static char g_msg_banner[100];

typedef struct {
	long long talker;
	int session_type, is_group;
	long long unread;
	long long ts;
	char name[90], last[180], when[24];
} ImSess;
static ImSess g_sess[60];
static int g_sess_n, g_sess_scroll, g_sess_totalH;
static char g_sess_banner[120];
static long long g_chat_talker;
static int g_chat_stype;
static char g_chat_name[90];
typedef struct { long long sender, ts; int mtype, status, sys; char text[420]; } ImMsg;
static ImMsg g_chat[120];
static int g_chat_n, g_chat_scroll, g_chat_totalH;
static char g_chat_banner[140];

static void msg_bv_from_uri(const char *uri, char *out, int n)
{
	const char *v;
	out[0] = 0;
	if (!uri) return;
	v = strstr(uri, "/video/");
	if (!v) return;
	v += 7;
	if (v[0] == 'B' && v[1] == 'V') { int i = 0; while (v[i] && v[i] != '/' && v[i] != '?' && i + 1 < n) { out[i] = v[i]; i++; } out[i] = 0; }
}

static void msg_fmt_time(long long ts, char *out, int n)
{
	time_t t = (time_t)ts;
	struct tm *tm = localtime(&t);
	if (!tm) { out[0] = 0; return; }
	snprintf(out, (size_t)n, "%02d-%02d %02d:%02d", tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min);
}

static void im_rich_text_d(const char *raw, char *out, int cap, int depth)
{
	const char *p = raw;
	size_t used = 0;
	out[0] = 0;
	if (!raw || !raw[0] || !cap) return;
	if (raw[0] == '{') {
		char *t = jstr(raw, "content", 0);
		if (t) {
			if (t[0] == '{' || t[0] == '[') { if (depth < 4) im_rich_text_d(t, out, cap, depth + 1); else snprintf(out, (size_t)cap, "%s", t); }
			else snprintf(out, (size_t)cap, "%s", t);
			free(t);
		}
		return;
	}
	if (raw[0] == '[') {
		while (*p) {
			const char *m = strstr(p, "\"text\":");
			char *t;
			if (!m) break;
			t = jstr(m, "text", 0);
			if (!t) break;
			if (used + strlen(t) + 1 < (size_t)cap) {
				size_t l = strlen(t);
				memcpy(out + used, t, l); used += l; out[used] = 0;
			}
			free(t);
			p = m + 7;
		}
		return;
	}
	snprintf(out, (size_t)cap, "%s", raw);
}

static void im_rich_text(const char *raw, char *out, int cap)
{
	im_rich_text_d(raw, out, cap, 0);
}

static int im_raw_is_sys(const char *raw)
{
	char buf[600];
	int d;
	if (!raw) return 0;
	for (d = 0; d < 3; d++) {
		if (raw[0] == '[') return 1;
		if (raw[0] != '{') return 0;
		{
			char *t = jstr(raw, "content", 0);
			if (!t) return 0;
			snprintf(buf, sizeof buf, "%s", t);
			free(t);
			raw = buf;
		}
	}
	return raw[0] == '[';
}

static void im_msg_text(int mt, int status, const char *raw, char *out, int cap)
{
	out[0] = 0;
	if (!cap) return;
	if (status == 1) { snprintf(out, (size_t)cap, "%s", LX("[已撤回]", "[recalled]")); return; }
	if (!raw) raw = "";
	if (mt == 1 || mt == 5 || mt == 12 || mt == 13 || mt == 18) {
		const char *rp = raw; while (*rp == ' ' || *rp == '\n' || *rp == '\r') rp++;
		if (rp[0] == '{' || rp[0] == '[') im_rich_text(rp, out, cap);
		else if (rp[0]) snprintf(out, (size_t)cap, "%s", rp);
		if (!out[0]) snprintf(out, (size_t)cap, "%s", mt == 5 ? LX("[已撤回]", "[recalled]") : LX("[系统消息]", "[system]"));
	} else if (mt == 2) snprintf(out, (size_t)cap, "%s", LX("[图片]", "[image]"));
	else if (mt == 6) snprintf(out, (size_t)cap, "%s", LX("[分享]", "[share]"));
	else if (mt == 7) snprintf(out, (size_t)cap, "%s", LX("[视频分享]", "[video]"));
	else if (mt == 8) snprintf(out, (size_t)cap, "%s", LX("[语音]", "[voice]"));
	else if (mt == 10) snprintf(out, (size_t)cap, "%s", LX("[专栏分享]", "[article]"));
	else if (mt == 11) snprintf(out, (size_t)cap, "%s", LX("[番剧分享]", "[bangumi]"));
	else snprintf(out, (size_t)cap, "%s", LX("[消息]", "[message]"));
}

static void msg_fetch(void)
{
	char url[260];
	char *js, *q;
	const char *u;
	g_msg_n = 0; g_msg_scroll = 0; g_msg_banner[0] = 0;
	if (g_msg_tab == 3) { im_fetch_sessions(); return; }
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_msg_banner, sizeof g_msg_banner, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	if (g_msg_tab == 0) u = "https://api.bilibili.com/x/msgfeed/reply?platform=web&build=0&mobi_app=web";
	else if (g_msg_tab == 1) u = "https://api.bilibili.com/x/msgfeed/at?platform=web&build=0&mobi_app=web";
	else u = "https://api.bilibili.com/x/msgfeed/like?platform=web&build=0&mobi_app=web";
	js = api_get_ua(u, UA_D);
	if (!js) { snprintf(g_msg_banner, sizeof g_msg_banner, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", 0) != 0) {
		char *m = jstr(js, "message", 0);
		snprintf(g_msg_banner, sizeof g_msg_banner, "%s(%lld)", m ? m : "fail", jnum(js, "code", 0));
		free(m); free(js); return;
	}
	if (g_msg_tab == 2) q = strstr(js, "\"items\":[");
	else {
		const char *di = strstr(js, "\"data\":");
		q = di ? strstr(di, "\"items\":[") : NULL;
	}
	if (q) {
		q = strchr(q, '[') + 1;
		while (*q && g_msg_n < 60) {
			const char *st, *en; int n; char *ob, *t;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			st = q; en = json_obj_end(st); n = (int)(en - st);
			ob = malloc((size_t)n + 1); memcpy(ob, st, (size_t)n); ob[n] = 0;
			{
				MsgEnt *me = &g_msg[g_msg_n];
				const char *it = strstr(ob, "\"item\":{");
				const char *us = strstr(ob, "\"user\":{");
				long long ts = 0;
				memset(me, 0, sizeof *me);
				if (it) {
					char *uri, *tt;
					t = jstr(it, "source_content", 0); if (t) { snprintf(me->body, sizeof me->body, "%s", t); free(t); }
					t = jstr(it, "title", 0); if (t) { snprintf(me->title, sizeof me->title, "%s", t); free(t); }
					uri = jstr(it, "uri", 0); if (uri) { msg_bv_from_uri(uri, me->bvid, (int)sizeof me->bvid); free(uri); }
					tt = jstr(it, "type", 0); if (tt && !strcmp(tt, "video") && me->bvid[0] && me->title[0] && !me->body[0]) { snprintf(me->body, sizeof me->body, "%s", LX("在视频里提到了我", "mentioned you in a video")); }
					free(tt);
				}
				if (g_msg_tab == 2) {
					const char *uu = strstr(ob, "\"users\":[");
					if (uu) { t = jstr(uu, "nickname", 0); if (t) { snprintf(me->head, sizeof me->head, "%s", t); free(t); } }
					{
						char cnt[32]; long long c = jnum(ob, "counts", 0);
						snprintf(cnt, sizeof cnt, LX(" 等 %lld 人点赞", " and %lld others liked"), c);
						strncat(me->head, cnt, sizeof(me->head) - strlen(me->head) - 1);
					}
					ts = jnum(ob, "like_time", 0);
				} else {
					if (us) { t = jstr(us, "nickname", 0); if (t) { snprintf(me->head, sizeof me->head, "%s", t); free(t); } }
					ts = jnum(ob, g_msg_tab == 0 ? "reply_time" : "at_time", 0);
				}
				msg_fmt_time(ts, me->when, (int)sizeof me->when);
				if (me->head[0]) g_msg_n++;
			}
			free(ob);
			q = (char *)en;
			while (*q == ',' || *q == ' ') q++;
			if (*q == ']') break;
		}
	}
	free(js);
	if (!g_msg_n && !g_msg_banner[0]) snprintf(g_msg_banner, sizeof g_msg_banner, "%s", LX("暂时没有消息", "No messages"));
}

/* ---------------- private messages ---------------- */
static void im_repaint(void)
{
#ifdef PLAT_ANDROID
	g_dirty = 1;
#else
	render(); bak_present();
#endif
}

static void im_fetch_sessions(void)
{
	const char *u = "https://api.vc.bilibili.com/session_svr/v1/session_svr/get_sessions?session_type=4&group_fold=0&unfollow_fold=0&sort_rule=2&size=50&build=0&mobi_app=web";
	char *js, *q;
	int i;
	g_sess_n = 0; g_sess_scroll = 0; g_sess_banner[0] = 0;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_sess_banner, sizeof g_sess_banner, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	js = api_get_ua(u, UA_D);
	if (!js) { snprintf(g_sess_banner, sizeof g_sess_banner, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", 0) != 0) {
		char *m = jstr(js, "message", 0);
		snprintf(g_sess_banner, sizeof g_sess_banner, "%s(%lld)", m && m[0] ? m : "fail", jnum(js, "code", 0));
		free(m); free(js); return;
	}
	q = strstr(js, "\"session_list\":[");
	if (q) {
		q = strchr(q, '[') + 1;
		while (*q && g_sess_n < 60) {
			const char *st, *en; int n; char *ob, *t;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			st = q; en = json_obj_end(st); n = (int)(en - st);
			ob = malloc((size_t)n + 1); memcpy(ob, st, (size_t)n); ob[n] = 0;
			{
				ImSess *se = &g_sess[g_sess_n];
				const char *ai = strstr(ob, "\"account_info\":{");
				const char *lm = strstr(ob, "\"last_msg\":{");
				long long ts = jnum(ob, "session_ts", 0);
				memset(se, 0, sizeof *se);
				se->talker = jnum(ob, "talker_id", 0);
				se->session_type = (int)jnum(ob, "session_type", 1);
				se->is_group = (se->session_type == 2) || jnum(ob, "is_group", 0) || jnum(ob, "group_type", 0);
				se->unread = jnum(ob, "unread_count", 0);
				t = jstr(ob, "group_name", 0);
				if (se->is_group && t && t[0]) snprintf(se->name, sizeof se->name, "%s", t);
				free(t);
				if (!se->name[0] && ai) { t = jstr(ai, "name", 0); if (t) { snprintf(se->name, sizeof se->name, "%s", t); free(t); } }
				if (!se->name[0]) snprintf(se->name, sizeof se->name, LX("会话 %lld", "Session %lld"), se->talker);
				se->last[0] = 0;
				if (lm) {
					int mt = (int)jnum(lm, "msg_type", 1), stt = (int)jnum(lm, "msg_status", 0);
					long long lts = jnum(lm, "timestamp", 0);
					char *raw = jstr(lm, "content", 0);
					im_msg_text(mt, stt, raw, se->last, (int)sizeof se->last);
					free(raw);
					if (lts > 0) ts = lts * 1000000LL;
				}
				if (ts > 100000000000LL) ts /= 1000000LL;
				se->ts = ts;
				msg_fmt_time(ts, se->when, (int)sizeof se->when);
				if (se->talker > 0) g_sess_n++;
			}
			free(ob);
			q = (char *)en;
			while (*q == ',' || *q == ' ') q++;
			if (*q == ']') break;
		}
	}
	free(js);
	(void)i;
	if (!g_sess_n && !g_sess_banner[0]) snprintf(g_sess_banner, sizeof g_sess_banner, "%s", LX("暂时没有私信会话", "No conversations yet"));
}

static int im_count_lines(const char *s, int maxw)
{
	const char *p = s ? s : "";
	int lines = 1, cx = 0;
	while (*p) {
		const char *save = p;
		char one[8]; int k = 0, w;
		unsigned cp = u8next(&p);
		if (cp == '\n') { lines++; cx = 0; continue; }
		while (save < p && k < 7) one[k++] = *save++;
		one[k] = 0;
		w = text_w(one, 1);
		if (cx + w > maxw && cx > 0) { lines++; cx = 0; }
		cx += w;
	}
	if (lines > 10) lines = 10;
	return lines;
}

static int im_row_h(const ImMsg *m)
{
	if (m->sys) return im_count_lines(m->text, FBW - 48) * 16 + 16;
	return 22 + im_count_lines(m->text, FBW - 44) * 16 + 10;
}

static void im_calc_total(void)
{
	int i, h = 0;
	for (i = 0; i < g_chat_n; i++) h += im_row_h(&g_chat[i]);
	g_chat_totalH = h;
}

static void im_scroll_bottom(void)
{
	int view = FBH - 48 - 56, max = g_chat_totalH - view;
	if (max < 0) max = 0;
	g_chat_scroll = max;
}

static void im_mark_read(long long talker, int stype)
{
	char csrf[80], body[320], *js;
	if (!strstr(g_cookie, "SESSDATA=")) return;
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) return;
	snprintf(body, sizeof body, "talker_id=%lld&session_type=%d&csrf=%s&csrf_token=%s&build=0&mobi_app=web", talker, stype, csrf, csrf);
	js = api_post_vc("https://api.vc.bilibili.com/session_svr/v1/session_svr/update_ack", body);
	if (js) free(js);
}

static void im_fetch_history(void)
{
	char url[360], *js, *q;
	int i, n = 0;
	g_chat_n = 0; g_chat_scroll = 0; g_chat_totalH = 0; g_chat_banner[0] = 0;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	snprintf(url, sizeof url, "https://api.vc.bilibili.com/svr_sync/v1/svr_sync/fetch_session_msgs?talker_id=%lld&session_type=%d&size=100&build=0&mobi_app=web", g_chat_talker, g_chat_stype);
	js = api_get_ua(url, UA_D);
	if (!js) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", 0) != 0) {
		char *m = jstr(js, "message", 0);
		snprintf(g_chat_banner, sizeof g_chat_banner, "%s(%lld)", m && m[0] ? m : "fail", jnum(js, "code", 0));
		free(m); free(js); return;
	}
	q = strstr(js, "\"messages\":[");
	if (q) {
		q = strchr(q, '[') + 1;
		while (*q && n < 120) {
			const char *st, *en; int len; char *ob, *raw;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			st = q; en = json_obj_end(st); len = (int)(en - st);
			ob = malloc((size_t)len + 1); memcpy(ob, st, (size_t)len); ob[len] = 0;
			{
				ImMsg *m = &g_chat[n];
				int mt = (int)jnum(ob, "msg_type", 1), stt = (int)jnum(ob, "msg_status", 0);
				memset(m, 0, sizeof *m);
				m->sender = jnum(ob, "sender_uid", 0);
				m->ts = jnum(ob, "timestamp", 0);
				m->mtype = mt; m->status = stt;
				raw = jstr(ob, "content", 0);
				m->sys = im_raw_is_sys(raw) || mt == 12 || mt == 13 || mt == 18;
				im_msg_text(mt, stt, raw, m->text, (int)sizeof m->text);
				free(raw);
				if (m->text[0]) n++;
			}
			free(ob);
			q = (char *)en;
			while (*q == ',' || *q == ' ') q++;
			if (*q == ']') break;
		}
	}
	free(js);
	/* API returns newest first; reverse to oldest -> newest for display */
	for (i = 0; i < n / 2; i++) { ImMsg tmp = g_chat[i]; g_chat[i] = g_chat[n - 1 - i]; g_chat[n - 1 - i] = tmp; }
	g_chat_n = n;
	if (!g_chat_n && !g_chat_banner[0]) snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("还没有聊天记录，发条消息试试", "No messages yet. Say hi!"));
	im_calc_total();
	im_scroll_bottom();
}

#ifdef PLAT_ANDROID
static void im_android_ask_input(void)
{
	JNIEnv *env = j_env();
	jstring js;
	if (!env || !g_act || !g_m_input) return;
	js = (*env)->NewStringUTF(env, "发私信...");
	if (!js) return;
	(*env)->CallVoidMethod(env, g_act, g_m_input, js);
	(*env)->DeleteLocalRef(env, js);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
#endif

static void im_append_local(const char *text)
{
	ImMsg *m;
	if (g_chat_n >= 120) {
		memmove(&g_chat[0], &g_chat[1], sizeof(g_chat[0]) * 119);
		g_chat_n = 119;
	}
	m = &g_chat[g_chat_n++];
	memset(m, 0, sizeof *m);
	m->sender = g_my_mid; m->ts = (long long)time(NULL); m->mtype = 1; m->status = 0;
	snprintf(m->text, sizeof m->text, "%s", text);
	im_calc_total();
	im_scroll_bottom();
}

static void im_update_session_preview(long long talker, const char *text)
{
	int i;
	for (i = 0; i < g_sess_n; i++) {
		if (g_sess[i].talker == talker && g_sess[i].session_type == g_chat_stype) {
			snprintf(g_sess[i].last, sizeof g_sess[i].last, "%s", text);
			g_sess[i].ts = (long long)time(NULL);
			msg_fmt_time(g_sess[i].ts, g_sess[i].when, (int)sizeof g_sess[i].when);
			g_sess[i].unread = 0;
			break;
		}
	}
}

static void im_gen_uuid(char *o, int n)
{
	static const char hx[] = "0123456789ABCDEF";
	unsigned s = (unsigned)time(NULL) ^ (unsigned)(uintptr_t)&s ^ (unsigned)clock();
	int i;
	char tmp[40];
	for (i = 0; i < 32; i++) { s = s * 1103515245u + 12345u; tmp[i] = hx[(s >> 16) & 15]; }
	tmp[12] = '4';
	{ const char vh[] = "89AB"; tmp[16] = vh[(s >> 20) & 3]; }
	snprintf(o, (size_t)n, "%.8s-%.4s-%.4s-%.4s-%.12s", tmp, tmp + 8, tmp + 12, tmp + 16, tmp + 20);
}

static void chat_send_text(const char *txt)
{
	char csrf[80], dev[48], esc[1800], jc[2000], enc[4200], body[6500], url[420], sig[420], rid[33], wts_s[24];
	char *js, *raw;
	long long code, now;
	const char *p;
	int ok = 0;
	g_chat_banner[0] = 0;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("请先在设置里登录", "Log in first (Settings)")); return; }
	p = txt ? txt : "";
	while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
	if (!p[0]) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("私信不能为空", "Empty message")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	if (!g_wbi[0]) boot_api();
	if (g_my_mid <= 0) {
		char *nav = api_get("https://api.bilibili.com/x/web-interface/nav");
		if (nav) { long long m = jnum(nav, "mid", 0); if (m > 0) g_my_mid = m; free(nav); }
	}
	if (g_my_mid <= 0) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("拿不到自己的 UID，请重新登录", "Cannot get own UID, re-login")); return; }
	im_gen_uuid(dev, sizeof dev);
	now = (long long)time(NULL);
	dyn_json_esc(p, esc, (int)sizeof esc);
	snprintf(jc, sizeof jc, "{\"content\":\"%s\"}", esc);
	cm_pct(jc, enc, sizeof enc);
	snprintf(body, sizeof body,
		"msg%%5Bsender_uid%%5D=%lld&msg%%5Breceiver_id%%5D=%lld&msg%%5Breceiver_type%%5D=%d&msg%%5Bmsg_type%%5D=1&msg%%5Bmsg_status%%5D=0&msg%%5Bdev_id%%5D=%s&msg%%5Btimestamp%%5D=%lld&msg%%5Bnew_face_version%%5D=0&msg%%5Bcontent%%5D=%s&csrf=%s&csrf_token=%s&build=0&mobi_app=web",
		g_my_mid, g_chat_talker, g_chat_stype, dev, now, enc, csrf, csrf);
	if (g_wbi[0]) {
		long wts = (long)now;
		snprintf(wts_s, sizeof wts_s, "%ld", wts);
		snprintf(sig, sizeof sig, "w_dev_id=%s&w_receiver_id=%lld&w_sender_uid=%lld&wts=%s", dev, g_chat_talker, g_my_mid, wts_s);
		{ size_t L = strlen(sig); snprintf(sig + L, sizeof sig - L, "%s", g_wbi); md5hex(sig, rid); }
		snprintf(url, sizeof url, "https://api.vc.bilibili.com/web_im/v1/web_im/send_msg?w_sender_uid=%lld&w_receiver_id=%lld&w_dev_id=%s&wts=%s&w_rid=%s", g_my_mid, g_chat_talker, dev, wts_s, rid);
	} else snprintf(url, sizeof url, "%s", "https://api.vc.bilibili.com/web_im/v1/web_im/send_msg");
	snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("发送中...", "Sending..."));
	im_repaint();
	js = api_post_vc(url, body);
	if (!js) { snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("网络错误，消息未发送", "Network error, not sent")); im_repaint(); return; }
	code = jnum(js, "code", -1);
	if (code == 0) {
		ok = 1;
		snprintf(g_chat_banner, sizeof g_chat_banner, "%s", "");
		im_append_local(p);
		im_update_session_preview(g_chat_talker, p);
#ifdef PLAT_WIN
		if (g_cin) SendMessageW(g_cin, WM_SETTEXT, 0, (LPARAM)L"");
		g_cin_text[0] = 0;
		cin_focus();
#endif
	} else {
		if (code == 21047) snprintf(g_chat_banner, sizeof g_chat_banner, "%s", LX("对方回复或关注你前，最多只能发1条私信", "Only 1 message until they reply or follow you"));
		else {
			raw = jstr(js, "message", 0);
			snprintf(g_chat_banner, sizeof g_chat_banner, "%s(%lld)", raw && raw[0] ? raw : LX("发送失败", "Send failed"), code);
			free(raw);
		}
	}
	free(js);
	(void)ok;
	im_repaint();
}

static void chat_open(long long talker, int stype, const char *name)
{
	int i;
	g_chat_talker = talker; g_chat_stype = stype;
	snprintf(g_chat_name, sizeof g_chat_name, "%s", name && name[0] ? name : "私信");
	g_chat_n = 0; g_chat_scroll = 0; g_chat_totalH = 0; g_chat_banner[0] = 0;
	state = ST_CHAT;
#ifdef PLAT_WIN
	if (g_cin) SendMessageW(g_cin, WM_SETTEXT, 0, (LPARAM)L"");
	g_cin_text[0] = 0;
#endif
	for (i = 0; i < g_sess_n; i++) {
		if (g_sess[i].talker == talker && g_sess[i].session_type == stype) { g_sess[i].unread = 0; break; }
	}
	im_fetch_history();
	im_mark_read(talker, stype);
	im_repaint();
}

static void im_back_to_sessions(void)
{
	state = ST_MSG; g_msg_tab = 3;
	im_fetch_sessions();
}

static void msg_open(void)
{
	state = ST_MSG;
	g_msg_tab = 0;
	msg_fetch();
}

static void draw_msg(void)
{
	int y, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[64];
		long long un = 0;
		for (i = 0; i < g_sess_n; i++) un += g_sess[i].unread;
		if (g_msg_tab == 3 && un > 0) snprintf(tb, sizeof tb, LX("私信 (%lld)", "Messages (%lld)"), un);
		else snprintf(tb, sizeof tb, LX("消息中心 (%d)", "Messages (%d)"), g_msg_tab == 3 ? g_sess_n : g_msg_n);
		text(68, 14, tb, C_FG, 1);
	}
	{
		const char *tl[4] = { "回复我的", "@我的", "收到的赞", "私信" };
		const char *te[4] = { "Replies", "@ Me", "Likes", "Chats" };
		int i2, tw4 = (FBW - 16 - 18) / 4;
		for (i2 = 0; i2 < 4; i2++) {
			const char *lb = LX(tl[i2], te[i2]);
			int x = 8 + i2 * (tw4 + 6);
			fill(x, 48, tw4, 36, i2 == g_msg_tab ? C_ACC : C_CARD);
			text(x + (tw4 - text_w(lb, 1)) / 2, 58, lb, i2 == g_msg_tab ? 0xffffff : C_FG, 1);
		}
	}
	if (g_msg_tab == 3) {
		if (g_sess_banner[0]) { text(20, 120, g_sess_banner, C_DIM, 1); g_sess_totalH = 0; return; }
		g_sess_totalH = g_sess_n * 76;
		y = 90 - g_sess_scroll;
		for (i = 0; i < g_sess_n; i++, y += 76) {
			char cut[120], head[120];
			if (y + 76 < 86 || y > FBH) continue;
			fill(10, y + 2, FBW - 20, 70, C_CARD);
			snprintf(head, sizeof head, "%s%s%s", g_sess[i].name, g_sess[i].when[0] ? " · " : "", g_sess[i].when);
			utf8_snip(head, cut, 100);
			text(18, y + 10, cut, C_FG, 1);
			utf8_snip(g_sess[i].last[0] ? g_sess[i].last : " ", cut, 120);
			text(18, y + 34, cut, C_DIM, 1);
			if (g_sess[i].unread > 0) {
				char ub[24]; snprintf(ub, sizeof ub, "%lld", g_sess[i].unread);
				fill(FBW - 58, y + 10, 40, 22, C_ACC);
				text(FBW - 54, y + 13, ub, 0xffffff, 1);
			} else text(FBW - 42, y + 34, ">", C_DIM, 1);
		}
		return;
	}
	if (g_msg_banner[0]) { text(20, 120, g_msg_banner, C_DIM, 1); g_msg_totalH = 0; return; }
	g_msg_totalH = g_msg_n * 92;
	y = 90 - g_msg_scroll;
	for (i = 0; i < g_msg_n; i++, y += 92) {
		char cut[120], head[110];
		if (y + 92 < 86 || y > FBH) continue;
		snprintf(head, sizeof head, "%s%s%s", g_msg[i].head, g_msg[i].when[0] ? " · " : "", g_msg[i].when);
		utf8_snip(head, cut, 100);
		text(12, y + 8, cut, C_ACC, 1);
		utf8_snip(g_msg[i].body[0] ? g_msg[i].body : " ", cut, 112);
		text(12, y + 30, cut, C_FG, 1);
		if (g_msg[i].title[0]) {
			char tb[180];
			snprintf(tb, sizeof tb, "%s%s", g_msg[i].bvid[0] ? "▸ " : "", g_msg[i].title);
			utf8_snip(tb, cut, 112);
			text(12, y + 52, cut, C_DIM, 1);
		}
		if (g_msg[i].bvid[0]) text(FBW - 58, y + 66, LX("详情 >", "open >"), C_ACC, 1);
		fill(12, y + 90, FBW - 24, 1, C_SEL);
	}
}

static void draw_chat(void)
{
	int i, y;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[140], cut[120];
		snprintf(tb, sizeof tb, "%s · %s", g_chat_name, LX("私信", "Chat"));
		utf8_snip(tb, cut, 90);
		text(68, 14, cut, C_FG, 1);
		fill(FBW - 78, 6, 66, 34, C_CARD);
		text(FBW - 78 + (66 - text_w(LX("刷新", "Reload"), 1)) / 2, 15, LX("刷新", "Reload"), C_DIM, 1);
	}
	if (g_chat_banner[0]) text(16, 46, g_chat_banner, C_ACC, 1);
	y = 64 - g_chat_scroll;
	for (i = 0; i < g_chat_n; i++) {
		ImMsg *m = &g_chat[i];
		int rh = im_row_h(m), ln;
		char meta[80];
		if (y + rh < 40 || y > FBH - 50) { y += rh; continue; }
		if (m->sys) {
			int lines = im_count_lines(m->text, FBW - 48);
			ln = lines;
			text_wrap(24, y + 6, FBW - 48, m->text, 0x9a9a9a, 1, ln);
		} else {
			{
				time_t tt = (time_t)m->ts; struct tm *tmv = localtime(&tt);
				snprintf(meta, sizeof meta, "%s  %02d:%02d", m->sender == g_my_mid ? LX("我", "Me") : g_chat_name, tmv ? tmv->tm_hour : 0, tmv ? tmv->tm_min : 0);
			}
			text(14, y, meta, m->sender == g_my_mid ? C_ACC : C_DIM, 1);
			{
				int lines = im_count_lines(m->text, FBW - 44);
				int bh = lines * 16 + 8;
				fill(12, y + 18, FBW - 24, bh, m->sender == g_my_mid ? 0x1d4b78 : C_CARD);
				ln = lines;
				text_wrap(18, y + 22, FBW - 40, m->text, C_FG, 1, ln);
			}
		}
		y += rh;
	}
	/* bottom input bar */
	if (g_chat_banner[0] && !strcmp(g_chat_banner, LX("发送中...", "Sending..."))) {
		text(18, FBH - 42, g_chat_banner, C_ACC, 1);
	} else {
#ifdef PLAT_WIN
		fill(18, FBH - 46, FBW - 130, 30, C_CARD);
		text(26, FBH - 40, LX("点此输入，回车发送", "Click here, Enter to send"), C_DIM, 1);
#else
		fill(12, FBH - 48, FBW - 108, 38, C_CARD);
		text(22, FBH - 36, LX("点此输入私信...", "Tap to message..."), C_DIM, 1);
#endif
		fill(FBW - 106, FBH - 48, 94, 38, C_ACC);
		text(FBW - 106 + (94 - text_w(LX("发送", "Send"), 1)) / 2, FBH - 36, LX("发送", "Send"), 0xffffff, 1);
	}
}

static void chat_tap(int sx, int sy)
{
	if (sy < 44) {
		if (sx < 60) {
#ifdef PLAT_WIN
			cin_hide();
#endif
			state = ST_MSG; g_msg_tab = 3;
			im_fetch_sessions();
			im_repaint();
		} else if (sx >= FBW - 82) { im_fetch_history(); im_mark_read(g_chat_talker, g_chat_stype); im_repaint(); }
		return;
	}
	if (sy >= FBH - 54) {
		if (sx >= FBW - 110) {
#ifdef PLAT_WIN
			cin_sync();
			chat_send_text(g_cin_text);
#elif defined(PLAT_ANDROID)
			im_android_ask_input();
#endif
		} else {
#ifdef PLAT_WIN
			cin_focus();
#elif defined(PLAT_ANDROID)
			im_android_ask_input();
#endif
		}
		return;
	}
}


/* ---------------- "Mine" page (replaces the long settings list) ---------------- */
static void mine_back(void)
{
	if (g_mine_from) { g_mine_from = 0; state = ST_MINE; }
	else { state = ST_LIST; j_open_settings(); }
}

/* ---------------- profile data (real nav + relation/stat) ---------------- */
static char g_pf_face[300], g_pf_face_used[300];
static unsigned char *g_pf_av;
static long long g_pf_mid, g_pf_following, g_pf_follower, g_pf_coins;
static int g_pf_level, g_pf_vip, g_pf_loaded, g_pf_need, g_pf_fail;
typedef struct {
	char face[300], uname[80];
	long long mid, following, follower, coins;
	int level, vip, loaded, fail;
	unsigned char *av;
} PfData;
static PfData g_pf_tmp;
static volatile int g_pf_stage; /* 0 idle, 1 worker loading, 2 ready to apply */
static int g_pf_inited;

static void profile_clear(void)
{
	if (g_pf_av) { free(g_pf_av); g_pf_av = NULL; }
	if (g_pf_tmp.av) { free(g_pf_tmp.av); g_pf_tmp.av = NULL; }
	g_pf_face[0] = 0; g_pf_face_used[0] = 0;
	g_pf_mid = 0; g_pf_following = 0; g_pf_follower = 0; g_pf_coins = 0;
	g_pf_level = 0; g_pf_vip = 0; g_pf_loaded = 0; g_pf_fail = 0;
}

static void profile_fetch_data(PfData *p)
{
	char *d, *v, *ck;
	memset(p, 0, sizeof *p);
	ck = (char *)malloc(strlen(g_cookie) + 1);
	if (!ck) { p->fail = 1; return; }
	strcpy(ck, g_cookie);
	if (!ck[0]) { free(ck); p->loaded = 0; return; }
	d = api_get("https://api.bilibili.com/x/web-interface/nav");
	if (!d || !strstr(d, "\"isLogin\":true")) { if (d) free(d); free(ck); p->fail = 1; return; }
	v = jstr(d, "uname", 0); if (v) { snprintf(p->uname, sizeof p->uname, "%s", v); free(v); }
	p->mid = jnum(d, "mid", 0);
	v = jstr(d, "face", 0); if (v) { snprintf(p->face, sizeof p->face, "%s", v); free(v); }
	{
		const char *li = strstr(d, "\"level_info\":");
		int off = li ? (int)(li - d) : 0;
		long long lv = jnum(d, "current_level", off);
		if (lv > 0) p->level = (int)lv;
	}
	p->vip = (int)jnum(d, "vipStatus", 0);
	{
		long long c = -1;
		const char *w = strstr(d, "\"wallet\":{");
		if (w) { int o = (int)(w - d); c = jnum(d, "bcoin_balance", o); }
		if (c < 0) c = jnum(d, "money", 0);
		if (c < 0) c = 0;
		p->coins = c;
	}
	free(d);
	if (p->mid <= 0) { free(ck); p->fail = 1; return; }
	{
		char url[180], *r;
		snprintf(url, sizeof url, "https://api.bilibili.com/x/relation/stat?vmid=%lld", p->mid);
		r = api_get(url);
		if (r) {
			long long a = jnum(r, "following", 0), b = jnum(r, "follower", 0);
			if (a >= 0) p->following = a;
			if (b >= 0) p->follower = b;
			free(r);
		}
	}
	if (p->face[0]) p->av = img_bgra(p->face, 84, 84);
	p->loaded = 1;
	free(ck);
}

static void profile_apply(void)
{
	if (!g_cookie[0]) { profile_clear(); g_pf_stage = 0; return; }
	if (g_pf_av) { free(g_pf_av); g_pf_av = NULL; }
	g_pf_av = g_pf_tmp.av; g_pf_tmp.av = NULL;
	snprintf(g_pf_face, sizeof g_pf_face, "%s", g_pf_tmp.face);
	if (g_pf_av) snprintf(g_pf_face_used, sizeof g_pf_face_used, "%s", g_pf_tmp.face);
	if (g_pf_tmp.uname[0]) snprintf(g_login_uname, sizeof g_login_uname, "%s", g_pf_tmp.uname);
	if (g_pf_tmp.mid > 0) { g_my_mid = g_pf_tmp.mid; g_pf_mid = g_pf_tmp.mid; }
	g_pf_following = g_pf_tmp.following; g_pf_follower = g_pf_tmp.follower; g_pf_coins = g_pf_tmp.coins;
	g_pf_level = g_pf_tmp.level; g_pf_vip = g_pf_tmp.vip;
	g_pf_loaded = g_pf_tmp.loaded; g_pf_fail = g_pf_tmp.fail;
}

#ifdef PLAT_WIN
static DWORD WINAPI profile_thread(LPVOID arg)
{
	PfData *p = (PfData *)calloc(1, sizeof(PfData));
	(void)arg;
	if (!p) { g_pf_stage = 2; return 0; }
	profile_fetch_data(p);
	if (g_pf_tmp.av) { free(g_pf_tmp.av); g_pf_tmp.av = NULL; }
	memcpy(&g_pf_tmp, p, sizeof(PfData));
	free(p);
	g_pf_stage = 2;
	if (g_wnd) InvalidateRect(g_wnd, NULL, FALSE);
	return 0;
}
#endif

static int profile_tick(void)
{
	if (state != ST_MINE) return 0;
	if (g_pf_need) {
		if (g_pf_stage == 1) { g_pf_need = 0; return 0; }
		g_pf_need = 0;
		if (!g_pf_inited) { g_pf_inited = 1; g_pf_stage = 0; }
		if (!g_cookie[0]) { profile_clear(); return 1; }
		g_pf_fail = 0;
#ifdef PLAT_WIN
		if (g_pf_stage == 2) { profile_apply(); g_pf_stage = 0; return 1; }
		g_pf_stage = 1;
		{
			HANDLE h = CreateThread(NULL, 0, profile_thread, NULL, 0, NULL);
			if (h) CloseHandle(h); else { g_pf_stage = 0; g_pf_fail = 1; return 1; }
		}
		return 0;
#else
		{
			PfData *p = (PfData *)calloc(1, sizeof(PfData));
			profile_fetch_data(p);
			memcpy(&g_pf_tmp, p, sizeof(PfData)); free(p);
			profile_apply(); return 1;
		}
#endif
	}
	if (g_pf_stage == 2) { g_pf_stage = 0; profile_apply(); return 1; }
	return 0;
}

static void draw_avatar(int x, int y, int sz, unsigned char *im);
static void pf_fmt_count(long long n, char *b, int bn);
static void open_space_url(void);
/* ---------------- other users' profile page (UP / commenters) ---------------- */
typedef struct {
	long long mid, following_n, follower_n, archive_count, like_num;
	char name[64], face[300], sign[300], official[120];
	unsigned char *av;
	int level, vip, following, loaded, fail;
} UInfo;
typedef struct { char bvid[16], title[140], pic[220], dur[20]; } UVid;
static UInfo g_us;
static UVid g_uv[10];
static int g_uv_n, g_uv_fail;

static char g_us_msg[140];
static volatile int g_us_stage; /* 0 none, 1 loading, 2 ready */
static UInfo g_us_tmp;
static UVid g_uv_tmp[10];
static int g_uv_tmp_n, g_uv_tmp_fail;

static void users_clear(void)
{
	if (g_us.av) { free(g_us.av); g_us.av = NULL; }
	if (g_us_tmp.av) { free(g_us_tmp.av); g_us_tmp.av = NULL; }
	memset(&g_us, 0, sizeof g_us);
	g_uv_n = 0; g_uv_fail = 0; g_us_msg[0] = 0;
}

static void users_fetch_data(long long mid, UInfo *u, UVid *uv, int *uvn, int *uvfail)
{
	char url[260], *d, *v;
	const char *co;
	int off;
	memset(u, 0, sizeof *u);
	u->mid = mid;
	*uvn = 0; *uvfail = 0;
	snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/card?mid=%lld&photo=false", mid);
	d = api_get(url);
	if (!d) { u->fail = 1; return; }
	if (jnum(d, "code", 0) != 0) { free(d); u->fail = 1; return; }
	co = strstr(d, "\"card\":{");
	if (!co) { free(d); u->fail = 1; return; }
	off = (int)(co - d);
	v = jstr(d, "name", off); if (v) { snprintf(u->name, sizeof u->name, "%s", v); free(v); }
	v = jstr(d, "face", off); if (v) { snprintf(u->face, sizeof u->face, "%s", v); free(v); }
	v = jstr(d, "sign", off); if (v) {
		int i; for (i = 0; v[i]; i++) if (v[i] == '\r' || v[i] == '\n' || v[i] == '\t') v[i] = ' ';
		snprintf(u->sign, sizeof u->sign, "%s", v); free(v);
	}
	{
		const char *li = strstr(d, "\"level_info\":");
		long long lv = li ? jnum(d, "current_level", (int)(li - d)) : -1;
		if (lv > 0) u->level = (int)lv;
	}
	{
		const char *vi = strstr(d, "\"vip\":{");
		long long vs = vi ? jnum(d, "status", (int)(vi - d)) : -1;
		u->vip = (vs == 1);
	}
	{
		const char *ov = strstr(d, "\"official_verify\":{");
		if (ov) { v = jstr(d, "desc", (int)(ov - d)); if (v) { snprintf(u->official, sizeof u->official, "%s", v); free(v); } }
	}
	{
		long long a = jnum(d, "fans", off), b = jnum(d, "attention", off);
		if (a < 0) a = jnum(d, "follower", 0);
		if (b < 0) b = jnum(d, "following", 0);
		if (a < 0) a = 0;
		if (b < 0) b = 0;
		u->follower_n = a; u->following_n = b;
	}
	{
		long long ac = jnum(d, "archive_count", 0), ln = jnum(d, "like_num", 0);
		u->archive_count = ac > 0 ? ac : 0; u->like_num = ln > 0 ? ln : 0;
	}
	u->following = strstr(d, "\"following\":true") ? 1 : 0;
	free(d);
	if (u->face[0]) u->av = img_bgra(u->face, 84, 84);
	u->loaded = 1;
	/* video list: use the public upload-search backend (no wbi/w_webid gate) */
	{
		char vu[360], *r;
		snprintf(vu, sizeof vu, "https://api.bilibili.com/x/series/recArchivesByKeywords?mid=%lld&keywords=&ps=12&pn=1", mid);
		r = api_get(vu);
		if (r && jnum(r, "code", 0) == 0) {
			const char *vl = strstr(r, "\"archives\":[");
			if (vl) {
				const char *q = strchr(vl, '[');
				if (q) q++;
				while (q && *q && *uvn < 10) {
					while (*q && *q != '{' && *q != ']') q++;
					if (*q != '{') break;
					{
						const char *en = json_obj_end(q); int n = (int)(en - q);
						char *buf; char *t;
						if (n <= 0 || n > 12000) break;
						buf = (char *)malloc((size_t)n + 1); if (!buf) break;
						memcpy(buf, q, (size_t)n); buf[n] = 0;
						t = jstr(buf, "bvid", 0);
						if (t && t[0] && strlen(t) < 16) {
							UVid *e = &uv[*uvn];
							long long dv;
							memset(e, 0, sizeof *e);
							snprintf(e->bvid, sizeof e->bvid, "%s", t);
							free(t); t = jstr(buf, "title", 0);
							if (t) { strip_html(t); snprintf(e->title, sizeof e->title, "%s", t); free(t); }
							t = jstr(buf, "pic", 0);
							if (t) { snprintf(e->pic, sizeof e->pic, "%s", t); free(t); }
							dv = jnum(buf, "duration", 0);
							if (dv > 0) {
								if (dv >= 3600) snprintf(e->dur, sizeof e->dur, "%lld:%02lld:%02lld", dv / 3600, (dv / 60) % 60, dv % 60);
								else snprintf(e->dur, sizeof e->dur, "%02lld:%02lld", dv / 60, dv % 60);
							}
							(*uvn)++;
						} else free(t);
						free(buf);
						q = en;
						while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
						if (*q == ']') break;
					}
				}
			}
			free(r);
		} else {
			if (r) free(r);
			*uvfail = 1;
		}
	}
}

#ifdef PLAT_WIN
static DWORD WINAPI users_thread(LPVOID arg)
{
	int gen = (int)(INT_PTR)arg;
	UInfo *u = (UInfo *)calloc(1, sizeof(UInfo));
	UVid *uv = (UVid *)calloc(10, sizeof(UVid));
	int uvn = 0, uvf = 0;
	if (!u || !uv) { if (u) free(u); if (uv) free(uv); g_us_stage = 2; return 0; }
	users_fetch_data(g_us.mid, u, uv, &uvn, &uvf);
	if (gen == g_us_gen) {
		if (g_us_tmp.av) { free(g_us_tmp.av); g_us_tmp.av = NULL; }
		memcpy(&g_us_tmp, u, sizeof(UInfo));
		memcpy(g_uv_tmp, uv, sizeof(UVid) * 10);
		g_uv_tmp_n = uvn; g_uv_tmp_fail = uvf;
		g_us_stage = 2;
		if (g_wnd) InvalidateRect(g_wnd, NULL, FALSE);
	} else if (u->av) free(u->av);
	free(u); free(uv);
	return 0;
}
#endif

static void users_apply_tmp(void);
static void users_open(long long mid, const char *name, int from)
{
	if (mid <= 0) return;
	g_us_gen++;
	users_clear();
	g_us.mid = mid;
	if (name && name[0]) snprintf(g_us.name, sizeof g_us.name, "%s", name);
	g_us_from = from;
	g_us_stage = 1;
	state = ST_USER;
#ifdef PLAT_WIN
	{
		HANDLE h = CreateThread(NULL, 0, users_thread, (LPVOID)(INT_PTR)g_us_gen, 0, NULL);
		if (h) CloseHandle(h); else g_us_stage = 2;
	}
#else
	{
		UInfo *u = (UInfo *)calloc(1, sizeof(UInfo));
		UVid *uv = (UVid *)calloc(10, sizeof(UVid));
		int uvn = 0, uvf = 0;
		if (u && uv) {
			users_fetch_data(mid, u, uv, &uvn, &uvf);
			memcpy(&g_us_tmp, u, sizeof(UInfo)); memcpy(g_uv_tmp, uv, sizeof(UVid) * 10);
			g_uv_tmp_n = uvn; g_uv_tmp_fail = uvf; g_us_stage = 0;
			users_apply_tmp();
		}
		if (u) { if (u->av) u->av = NULL; free(u); } free(uv);
	}
#endif
}

static void users_apply_tmp(void)
{
	unsigned char *keep = NULL;
	if (g_us.av) { free(g_us.av); g_us.av = NULL; }
	if (g_us_tmp.av) { keep = g_us_tmp.av; g_us_tmp.av = NULL; }
	memset(&g_us, 0, sizeof g_us);
	memcpy(&g_us, &g_us_tmp, sizeof(UInfo));
	g_us.av = keep; g_us_tmp.av = NULL;
	g_uv_n = g_uv_tmp_n; memcpy(g_uv, g_uv_tmp, sizeof g_uv); g_uv_fail = g_uv_tmp_fail;
}

static int users_pump(void)
{
	if (state == ST_USER && g_us_stage == 2) { g_us_stage = 0; users_apply_tmp(); return 1; }
	return 0;
}

static void users_follow_toggle(void)
{
	char csrf[80], body[280], *js; long long code;
	if (!g_cookie[0]) { snprintf(g_us_msg, sizeof g_us_msg, "%s", LX("请先登录后再关注", "Log in first")); return; }
	if (g_us.mid <= 0) return;
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_us_msg, sizeof g_us_msg, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	{
		int act = g_us.following ? 2 : 1;
		snprintf(body, sizeof body, "fid=%lld&act=%d&re_src=11&csrf=%s", g_us.mid, act, csrf);
		js = api_post_web("https://api.bilibili.com/x/relation/modify", body);
		if (!js) { snprintf(g_us_msg, sizeof g_us_msg, "%s", LX("网络错误", "Network error")); return; }
		code = jnum(js, "code", -1);
		if (code == 0) {
			if (g_us.following) { g_us.following = 0; if (g_us.follower_n > 0) g_us.follower_n--; snprintf(g_us_msg, sizeof g_us_msg, "%s", LX("已取消关注", "Unfollowed")); }
			else { g_us.following = 1; g_us.follower_n++; snprintf(g_us_msg, sizeof g_us_msg, "%s", LX("已关注", "Followed")); }
		} else {
			char *m = jstr(js, "message", 0);
			snprintf(g_us_msg, sizeof g_us_msg, "%s(%lld)%s", LX("操作失败", "Failed"), code, m ? m : "");
			free(m);
		}
		free(js);
	}
}

static void users_geom(int *hy, int *sy0, int *ay, int *vy, int *rowh, int wide)
{
	if (wide) { *hy = 54; *sy0 = 226; *ay = 314; *vy = 392; *rowh = 56; }
	else { *hy = 54; *sy0 = 266; *ay = 348; *vy = 426; *rowh = 60; }
}

static void draw_user_page(void)
{
	int en = g_lang >= 3, wide = mine_wide(), i;
	int hy, sy0, ay, vy, rowh;
	users_geom(&hy, &sy0, &ay, &vy, &rowh, wide);
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char cut[40];
		utf8_snip(g_us.name[0] ? g_us.name : (LX("用户主页", "Profile")), cut, 32);
		text(68, 14, cut, C_FG, 1);
	}
	fill(FBW - 138, 7, 122, 30, C_CARD);
	text(FBW - 138 + (122 - text_w(LX("浏览器打开", "Open space"), 1)) / 2, 15, LX("浏览器打开", "Open space"), C_ACC, 1);
	/* header card */
	{
		int hh = wide ? 160 : 200;
		int ax = wide ? 40 : 30, ay2 = wide ? 80 : 76, asz = wide ? 84 : 64;
		int nx = ax + asz + 16;
		fill(16, hy, FBW - 32, hh, C_CARD);
		fill(16, hy, 6, hh, C_ACC);
		draw_avatar(ax, ay2, asz, g_us.av);
		if (g_us.loaded) {
			char cut[64], uid[64]; int nw;
			utf8_snip(g_us.name, cut, wide ? 36 : 24);
			text(nx, wide ? 78 : 72, cut, C_FG, 2);
			nw = text_w(cut, 2);
			if (g_us.level > 0) {
				char lv[16]; int bx = nx + nw + 10;
				snprintf(lv, sizeof lv, "LV%d", g_us.level);
				fill(bx, wide ? 82 : 76, 46, 24, C_ACC);
				text(bx + (46 - text_w(lv, 1)) / 2, wide ? 88 : 82, lv, 0xffffff, 1);
				nw += 56;
			}
			if (g_us.vip) {
				int bx = nx + nw + 4;
				fill(bx, wide ? 82 : 76, 58, 24, 0x8a6a25);
				text(bx + (58 - text_w(LX("大会员", "VIP"), 1)) / 2, wide ? 88 : 82, LX("大会员", "VIP"), 0xffe7a3, 1);
			}
			snprintf(uid, sizeof uid, LX("UID：%lld", "UID %lld"), g_us.mid);
			text(nx, wide ? 112 : 106, uid, C_DIM, 1);
			if (g_us.sign[0]) text_wrap(nx, wide ? 138 : 128, FBW - nx - 24, g_us.sign, C_FG, 1, 2);
			if (g_us.official[0]) {
				char of[120];
				utf8_snip(g_us.official, of, 72);
				text(nx, wide ? 178 : 166, of, 0xffd166, 1);
			}
		} else if (g_us.fail) {
			text(nx, wide ? 86 : 82, LX("主页加载失败", "Failed to load profile"), 0xff8080, 2);
			text(nx, wide ? 124 : 120, LX("可点右上角在浏览器打开查看", "Tap browser open to view"), C_DIM, 1);
		} else {
			text(nx, wide ? 86 : 82, g_us.name[0] ? g_us.name : (LX("正在加载主页...", "Loading...")), C_FG, 2);
			text(nx, wide ? 124 : 120, LX("正在从 B 站拉取主页资料…", "Loading profile from Bilibili..."), C_DIM, 1);
		}
	}
	/* stats row */
	{
		static const char *const lz[4] = { "关注", "粉丝", "投稿", "获赞" };
		static const char *const le[4] = { "Following", "Followers", "Videos", "Likes" };
		int c2 = (FBW - 32 - 3 * 10) / 4, k, sh = wide ? 76 : 70;
		long long vals[4];
		vals[0] = g_us.following_n; vals[1] = g_us.follower_n; vals[2] = g_us.archive_count; vals[3] = g_us.like_num;
		for (k = 0; k < 4; k++) {
			int x = 16 + k * (c2 + 10); char vb[32];
			fill(x, sy0, c2, sh, C_CARD);
			if (g_us.loaded) pf_fmt_count(vals[k], vb, sizeof vb); else snprintf(vb, sizeof vb, "--");
			text(x + (c2 - text_w(vb, 2)) / 2, sy0 + 9, vb, k == 1 ? C_ACC : C_FG, 2);
			text(x + (c2 - text_w(LX(lz[k], le[k]), 1)) / 2, sy0 + sh - 25, LX(lz[k], le[k]), C_DIM, 1);
		}
	}
	/* action row */
	{
		int bh = wide ? 46 : 44;
		int fw2 = wide ? 200 : 170;
		fill(16, ay, fw2, bh, g_us.following ? C_SEL : C_ACC);
		{
			const char *lb = g_us.following ? (LX("已关注 · 点击取关", "Following (tap to unfollow)")) : (LX("+ 关注", "+ Follow"));
			text(16 + (fw2 - text_w(lb, 1)) / 2, ay + (bh - 16) / 2, lb, g_us.following ? C_FG : 0xffffff, 1);
		}
		fill(16 + fw2 + 10, ay, 150, bh, C_SEL);
		text(16 + fw2 + 10 + (150 - text_w(LX("浏览器打开", "Open in browser"), 1)) / 2, ay + (bh - 16) / 2, LX("浏览器打开", "Open in browser"), C_FG, 1);
		if (g_us_msg[0]) {
			char mc[80]; utf8_snip(g_us_msg, mc, 70);
			text(16 + fw2 + 174, ay + (bh - 16) / 2, mc, 0xffd166, 1);
		}
	}
	/* videos list */
	text(18, vy - 26, LX("TA 的视频", "Videos"), C_DIM, 1);
	if (!g_us.loaded && !g_us.fail) {
		text(24, vy + 8, LX("加载中...", "Loading..."), C_DIM, 1);
	} else if (g_uv_n <= 0) {
		text(24, vy + 8, g_uv_fail ? (LX("视频列表被 B 站风控，点「浏览器打开」查看", "Video list unavailable (risk control). Tap Open in browser.")) : (LX("暂时没有视频", "No videos")), C_DIM, 1);
	} else {
		for (i = 0; i < g_uv_n; i++) {
			int yy = vy + i * rowh;
			if (yy + rowh - 6 > FBH - 18) break;
			fill(16, yy, FBW - 32, rowh - 8, C_CARD);
			disc(40, yy + (rowh - 8) / 2, 14, 0x243040);
			text(40 - text_w(">", 1) / 2, yy + (rowh - 8) / 2 - 8, ">", C_ACC, 1);
			{
				char cut[120], tb[180];
				snprintf(tb, sizeof tb, "%d. %s", i + 1, g_uv[i].title[0] ? g_uv[i].title : g_uv[i].bvid);
				utf8_snip(tb, cut, wide ? 140 : 50);
				text(66, yy + (rowh - 8) / 2 - 8, cut, C_FG, 1);
			}
			if (g_uv[i].dur[0]) text(FBW - 24 - text_w(g_uv[i].dur, 1), yy + (rowh - 8) / 2 - 8, g_uv[i].dur, C_DIM, 1);
		}
	}
}

static void users_tap(int sx, int sy)
{
	int en = g_lang >= 3, wide = mine_wide();
	int hy, sy0, ay, vy, rowh, i;
	users_geom(&hy, &sy0, &ay, &vy, &rowh, wide);
	if (sy < 44) {
		if (sx < 60) { state = g_us_from; return; }
		if (sx >= FBW - 146) { open_space_url(); return; }
		return;
	}
	/* header: tap name/avatar opens space */
	if (sy >= hy && sy < hy + (wide ? 160 : 200)) { if (sx < FBW / 2) open_space_url(); return; }
	{
		int sh = wide ? 76 : 70;
		if (g_us.loaded && sy >= sy0 && sy < sy0 + sh) {
			int c2 = (FBW - 32 - 3 * 10) / 4;
			int k = sx >= 16 ? (sx - 16) / (c2 + 10) : -1;
			if (k >= 0 && k < 4 && sx - 16 - k * (c2 + 10) < c2) {
				if (k == 0) follow_open_user(g_us.mid, 0, ST_USER);
				else if (k == 1) follow_open_user(g_us.mid, 1, ST_USER);
			}
			return;
		}
	}
	if (sy >= ay && sy < ay + (wide ? 46 : 44)) {
		int fw2 = wide ? 200 : 170;
		if (sx >= 16 && sx < 16 + fw2) { users_follow_toggle(); return; }
		if (sx >= 16 + fw2 + 10 && sx < 16 + fw2 + 160) { open_space_url(); return; }
		return;
	}
	if (sy >= vy) {
		i = (sy - vy) / rowh;
		if (i >= 0 && i < g_uv_n && sy - vy - i * rowh < rowh - 6) {
			Item it; memset(&it, 0, sizeof it);
			snprintf(it.bvid, sizeof it.bvid, "%s", g_uv[i].bvid);
			snprintf(it.title, sizeof it.title, "%s", g_uv[i].title);
			snprintf(it.owner, sizeof it.owner, "%s", g_us.name);
			snprintf(it.pic, sizeof it.pic, "%s", g_uv[i].pic);
			g_dt_from_user = 1;
			detail_open(&it);
		}
	}
}

static int mine_wide(void) { return FBW >= 760; }

static void mine_geom(int *gy, int *cols, int *cw, int *ch, int *stats_y, int *stats_h)
{
	if (mine_wide()) {
		*stats_y = 206; *stats_h = 78; *gy = 296;
		*cols = (FBW >= 1000) ? 4 : 3;
		*ch = 104;
		*cw = (FBW - 32 - (*cols - 1) * 12) / *cols;
	} else {
		*stats_y = 242; *stats_h = 72; *gy = 326;
		*cols = 2; *ch = 86;
		*cw = (FBW - 32 - 12) / 2;
	}
}

static void draw_avatar(int x, int y, int sz, unsigned char *im)
{
	int cx = x + sz / 2, cy = y + sz / 2, r = sz / 2 - 2;
	disc(cx, cy, r + 2, C_ACC);
	disc(cx, cy, r, 0x222a33);
	if (im) {
		int yy, xx, rr = r - 2;
		for (yy = 0; yy < sz; yy++) for (xx = 0; xx < sz; xx++) {
			int dx = xx - sz / 2, dy = yy - sz / 2, px2 = x + xx, py2 = y + yy;
			if (dx * dx + dy * dy > rr * rr) continue;
			if (px2 < 0 || px2 >= FBW || py2 < 0 || py2 >= FBH) continue;
			memcpy(FB + (size_t)py2 * FBLN + (size_t)px2 * 4, im + (size_t)(yy * sz + xx) * 4, 4);
		}
	}
}

static void pf_fmt_count(long long n, char *b, int bn)
{
	if (n >= 100000000LL) snprintf(b, bn, LX("%.1f亿", "%.1f hundred million"), (double)n / 100000000.0);
	else if (n >= 10000) snprintf(b, bn, LX("%.1f万", "%.1f ten thousand"), (double)n / 10000.0);
	else snprintf(b, bn, "%lld", n);
}

static void open_space_url(void)
{
	char url[120];
	if (g_my_mid <= 0) return;
	snprintf(url, sizeof url, "https://space.bilibili.com/%lld", g_my_mid);
#ifdef PLAT_WIN
	ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
#endif
}

static void mine_do_logout(void)
{
	/* tell passport to revoke this session before dropping local cookie */
#ifndef PLAT_ANDROID
	{
		const char *ck = strstr(g_cookie, "bili_jct=");
		if (ck) {
			char jct[128]; int j = 0;
			ck += 9;
			while (ck[j] && ck[j] != ';' && ck[j] != ' ' && j < 120) { jct[j] = ck[j]; j++; }
			jct[j] = 0;
			if (j) {
				char body[180], *r;
				snprintf(body, sizeof body, "biliCSRF=%s", jct);
				r = api_post("https://passport.bilibili.com/login/exit/v2", body, NULL);
				if (r) free(r);
			}
		}
	}
#endif
	g_cookie[0] = 0; login_save_cookie();
	g_login_uname[0] = 0; g_my_mid = 0;
	profile_clear();
}

static void mine_open(void)
{
	g_mine_from = 0;
	state = ST_MINE;
	g_pf_need = 1;
}

static unsigned long long g_dm_toast_t;
static char g_dm_text[400];
#ifdef PLAT_WIN
static void dm_sync(void)
{
	wchar_t wb[120]; int n;
	if (!g_den) return;
	GetWindowTextW(g_den, wb, 120); wb[119] = 0;
	n = WideCharToMultiByte(CP_UTF8, 0, wb, -1, g_dm_text, sizeof g_dm_text, NULL, NULL);
	if (n <= 0) g_dm_text[0] = 0;
	g_dm_text[sizeof g_dm_text - 1] = 0;
}
static void dm_place(void)
{
	int ox, oy, w, hh, cw, ch; double sc;
	if (!g_wnd) return;
	if (!g_ed_ok) login_edits_ensure();
	if (!g_den || !g_ed_ok) return;
	if (!g_dm_typing || state != ST_PLAY) {
		if (g_den_vis) { if (GetFocus() == g_den && g_wnd) SetFocus(g_wnd); ShowWindow(g_den, SW_HIDE); g_den_vis = 0; }
		return;
	}
	win_view(g_wnd, &ox, &oy, &w, &hh, &cw, &ch);
	sc = (double)w / (double)FBW;
	if (sc < 0.4) return;
	{
		int fh = (int)(16 * sc + 0.5); if (fh < 10) fh = 10;
		if (fh != g_den_fh || !g_den_font) {
			if (g_den_font) DeleteObject(g_den_font);
			g_den_font = CreateFontW(-fh, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
			g_den_fh = fh;
			SendMessageW(g_den, WM_SETFONT, (WPARAM)g_den_font, TRUE);
		}
	}
	MoveWindow(g_den, ox + (int)(24 * sc + 0.5), oy + (int)(758 * sc + 0.5), (int)((FBW - 170) * sc + 0.5), (int)(32 * sc + 0.5), TRUE);
	if (!g_den_vis) { ShowWindow(g_den, SW_SHOW); g_den_vis = 1; }
}
static void dm_focus(void) { if (g_den && g_den_vis) { SetFocus(g_den); SendMessageW(g_den, EM_SETSEL, 0xFFFF, 0xFFFF); } }
static void dm_cancel(void)
{
	g_dm_typing = 0; g_dm_redraw = 1;
	dm_place();
}
static void dm_submit(void)
{
	char csrf[80], enc[1200], body[1800], *js; long long code;
	char *p;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("请先登录再发弹幕", "Log in first to send danmaku")); g_dm_toast_t = GetTickCount64(); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("缺少 csrf，请重新登录", "Missing csrf, log in again")); g_dm_toast_t = GetTickCount64(); return; }
	if (g_cur_cid <= 0) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("缺少视频 cid，等重新进入播放页再试", "Missing video cid, reopen the player and try again")); g_dm_toast_t = GetTickCount64(); return; }
	dm_sync();
	p = g_dm_text; while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
	if (!p[0]) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("弹幕不能为空", "Danmaku cannot be empty")); g_dm_toast_t = GetTickCount64(); return; }
	cm_pct(p, enc, sizeof enc);
	snprintf(body, sizeof body, "type=1&oid=%lld&msg=%s&bvid=%s&progress=%lld&mode=1&fontsize=25&plat=1&pool=0&color=16777215&csrf=%s", g_cur_cid, enc, g_cur_bvid, g_ply_cur_ms > 0 ? g_ply_cur_ms : 0, csrf);
	js = api_post_web("https://api.bilibili.com/x/v2/dm/post", body);
	if (!js) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("网络错误，弹幕没发出去", "Network error, danmaku not sent")); g_dm_toast_t = GetTickCount64(); return; }
	code = jnum(js, "code", -1);
	if (code == 0) {
		snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("弹幕已发送", "Danmaku sent"));
		if (g_den) SendMessageW(g_den, WM_SETTEXT, 0, (LPARAM)L"");
		g_dm_text[0] = 0; g_dm_typing = 0;
	} else {
		char *m = jstr(js, "message", 0);
		snprintf(g_dm_toast, sizeof g_dm_toast, "%s(%lld)", m && m[0] ? m : LX("发送失败", "Send failed"), code);
		free(m);
	}
	free(js);
	g_dm_toast_t = GetTickCount64(); g_dm_redraw = 1;
	dm_place();
}
#endif

/* ---------------- favorites (我的收藏) ---------------- */
typedef struct { long long id; char name[72]; int count; } FavDir;
typedef struct { long long aid; char bvid[16]; char title[128]; char upper[48]; int dur; } FavItem;
static FavDir g_favdir[48]; static int g_favdir_n;
static FavItem g_favitem[80]; static int g_favitem_n;
static long long g_fav_media;
static char g_fav_title[72];

static void fav_fetch_dirs(void)
{
	char url[220], *js; int n = 0;
	g_favdir_n = 0; g_fav_msg[0] = 0;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("请先登录再看收藏夹", "Log in first")); return; }
	if (g_my_mid <= 0) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("还没拿到账号 UID，等首页刷新后再进", "UID unknown")); return; }
	snprintf(url, sizeof url, "https://api.bilibili.com/x/v3/fav/folder/created/list-all?up_mid=%lld&web_location=333.1387", g_my_mid);
	js = api_get(url);
	if (!js) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", -1) != 0) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s(%lld)", LX("加载失败", "Failed to load"), jnum(js, "code", -1)); free(js); return; }
	{
		const char *p = strstr(js, "\"list\":[");
		if (p) {
			p = strstr(p, "{\"id\":");
			while (p && n < 48) {
				const char *nx;
				g_favdir[n].id = atoll(p + 6);
				{
					char *t = jstr(p, "title", 0);
					snprintf(g_favdir[n].name, sizeof g_favdir[n].name, "%s", t ? t : "?");
					free(t);
				}
				{
					const char *mp = strstr(p, "\"media_count\":");
					g_favdir[n].count = mp ? atoi(mp + 14) : 0;
				}
				n++;
				nx = strstr(p + 1, "{\"id\":");
				p = nx;
			}
		}
	}
	g_favdir_n = n;
	if (!g_favdir_n) snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("没有收藏夹", "No favorite folders"));
	free(js);
}

static void fav_fetch_items(long long media_id)
{
	char url[300], *js; int n = 0;
	g_favitem_n = 0; g_fav_msg[0] = 0; g_fav_scroll = 0; g_fav_media = media_id;
	snprintf(url, sizeof url, "https://api.bilibili.com/x/v3/fav/resource/list?media_id=%lld&pn=1&ps=40&platform=web", media_id);
	js = api_get(url);
	if (!js) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("网络错误", "Network error")); return; }
	if (jnum(js, "code", -1) != 0) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s(%lld)", LX("加载失败", "Failed to load"), jnum(js, "code", -1)); free(js); return; }
	{
		const char *p = strstr(js, "\"medias\":[");
		if (p) {
			p = strstr(p, "{\"id\":");
			while (p && n < 80) {
				const char *nx;
				g_favitem[n].aid = atoll(p + 6);
				{
					char *t = jstr(p, "bvid", 0); snprintf(g_favitem[n].bvid, 16, "%s", t ? t : ""); free(t);
					t = jstr(p, "title", 0); snprintf(g_favitem[n].title, sizeof g_favitem[n].title, "%s", t ? t : ""); free(t);
				}
				{
					const char *up = strstr(p, "\"upper\":{");
					char *t = up ? jstr(up, "name", 0) : NULL;
					snprintf(g_favitem[n].upper, sizeof g_favitem[n].upper, "%s", t ? t : "");
					free(t);
				}
				{
					const char *dp = strstr(p, "\"duration\":");
					g_favitem[n].dur = dp ? atoi(dp + 11) : 0;
				}
				n++;
				nx = strstr(p + 1, "{\"id\":");
				p = nx;
			}
		}
	}
	g_favitem_n = n;
	if (!g_favitem_n) snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("收藏夹是空的", "Folder is empty"));
	free(js);
}

static void fav_open(void)
{
	g_mine_from = 1; state = ST_FAV; g_fav_sel = -1; g_fav_scroll = 0; g_fav_loading = 1;
	snprintf(g_fav_title, sizeof g_fav_title, "%s", LX("我的收藏", "Favorites"));
	render(); bak_present();
	fav_fetch_dirs(); g_fav_loading = 0;
}

static void fav_unfav(int i)
{
	char csrf[80], body[320], *js; long long code; int k;
	if (i < 0 || i >= g_favitem_n) return;
	if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("请先登录", "Log in first")); return; }
	csrf_get(csrf, sizeof csrf);
	if (!csrf[0]) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("缺少 csrf，请重新登录", "No csrf, re-login")); return; }
	snprintf(body, sizeof body, "rid=%lld&type=2&add_media_ids=&del_media_ids=%lld&platform=web&csrf=%s", g_favitem[i].aid, g_fav_media, csrf);
	js = api_post_web("https://api.bilibili.com/x/v3/fav/resource/deal", body);
	if (!js) { snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("网络错误", "Network error")); return; }
	code = jnum(js, "code", -1); free(js);
	if (code == 0) {
		for (k = i; k < g_favitem_n - 1; k++) g_favitem[k] = g_favitem[k + 1];
		g_favitem_n--;
		snprintf(g_fav_msg, sizeof g_fav_msg, "%s", LX("已取消收藏", "Removed from favorites"));
	} else snprintf(g_fav_msg, sizeof g_fav_msg, "%s(%lld)", LX("取消失败", "Failed"), code);
}

static void draw_fav(void)
{
	int i; int en = g_lang >= 3;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, g_fav_title, C_FG, 1);
	if (g_fav_msg[0]) text(12, 54, g_fav_msg, 0xffd166, 1);
	if (g_fav_sel < 0) {
		if (g_fav_loading) { text((FBW - text_w(TR(S_LOADING), 2)) / 2, FBH / 2, TR(S_LOADING), C_DIM, 2); return; }
		for (i = 0; i < g_favdir_n; i++) {
			int y = 86 + i * 70 - g_fav_scroll;
			char cnt[40];
			if (y < 44 || y > FBH) continue;
			fill(12, y, FBW - 24, 62, C_CARD);
			{
				char cut[160]; utf8_snip(g_favdir[i].name, cut, 60);
				text(24, y + 12, cut, C_FG, 1);
			}
			snprintf(cnt, sizeof cnt, "%d", g_favdir[i].count);
			text(24, y + 34, cnt, C_DIM, 1);
			text(FBW - 36, y + 20, ">", C_DIM, 1);
		}
	} else {
		if (g_fav_loading) { text((FBW - text_w(TR(S_LOADING), 2)) / 2, FBH / 2, TR(S_LOADING), C_DIM, 2); return; }
		for (i = 0; i < g_favitem_n; i++) {
			int y = 54 + i * 84 - g_fav_scroll;
			char du[24];
			if (y + 84 < 44 || y > FBH) continue;
			fill(12, y + 2, FBW - 24, 76, C_CARD);
			text_wrap(22, y + 10, FBW - 130, g_favitem[i].title, C_FG, 1, 2);
			text(22, y + 52, g_favitem[i].upper, C_DIM, 1);
			snprintf(du, sizeof du, "%02d:%02d", g_favitem[i].dur / 60, g_favitem[i].dur % 60);
			text(FBW - 128, y + 52, du, C_DIM, 1);
			fill(FBW - 96, y + 20, 78, 40, C_SEL);
			text(FBW - 96 + (78 - text_w(LX("取消", "Remove"), 1)) / 2, y + 32, LX("取消", "Remove"), 0xff8080, 1);
		}
	}
}

static void draw_mine(void)
{
	int en = g_lang >= 3, i, y, gy, cols, cw, ch, sy0, sh;
	int wide = mine_wide();
	static const char *const zh[8] = { "我的收藏", "离线缓存", "历史记录", "我的关注", "关注动态", "消息中心", "设置", "稍后再看" };
	static const char *const ee[8] = { "Favorites", "Offline cache", "History", "Following", "Following feed", "Messages", "Settings", "Watch Later" };
	static const char *const zs[8] = { "收藏夹与视频", "已下载的视频", "最近观看", "关注的 UP 主", "关注投稿更新", "回复 @ 与点赞", "语言与外观", "加进来的视频" };
	static const char *const es[8] = { "Folders and videos", "Downloaded videos", "Recently watched", "UP hosts you follow", "New posts from follows", "Replies, @ and likes", "Language and skin", "Saved for later" };
	static const char *const gi[8] = { "藏", "缓", "史", "关", "动", "信", "设", "稍" };
	mine_geom(&gy, &cols, &cw, &ch, &sy0, &sh);
	fill(0, 0, FBW, FBH, C_BG);
	/* top bar */
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("个人中心", "Profile"), C_FG, 1);
	fill(FBW - 118, 7, 102, 30, C_CARD);
	text(FBW - 118 + (102 - text_w(LX("刷新资料", "Refresh"), 1)) / 2, 15, LX("刷新资料", "Refresh"), C_ACC, 1);

	/* profile header */
	{
		int hh = wide ? 140 : 176;
		int ax, ay, asz;
		fill(16, 54, FBW - 32, hh, C_CARD);
		fill(16, 54, 6, hh, C_ACC);
		if (wide) { ax = 40; ay = 80; asz = 84; } else { ax = 30; ay = 78; asz = 64; }
		draw_avatar(ax, ay, asz, g_pf_av);
		if (g_login_uname[0]) {
			char cut[64], uid[64];
			int nx = ax + asz + 16, nw;
			int bw = wide ? 108 : 148;
			utf8_snip(g_login_uname, cut, wide ? 44 : 28);
			text(nx, wide ? 80 : 76, cut, C_FG, 2);
			nw = text_w(cut, 2);
			/* level / vip badges */
			if (g_pf_level > 0) {
				char lv[16]; int bx = nx + nw + 10;
				snprintf(lv, sizeof lv, "LV%d", g_pf_level);
				fill(bx, wide ? 84 : 80, 46, 24, C_ACC);
				text(bx + (46 - text_w(lv, 1)) / 2, wide ? 90 : 86, lv, 0xffffff, 1);
				nw += 56;
			}
			if (g_pf_vip) {
				int bx = nx + nw + 4;
				fill(bx, wide ? 84 : 80, 58, 24, 0x8a6a25);
				text(bx + (58 - text_w(LX("大会员", "VIP"), 1)) / 2, wide ? 90 : 86, LX("大会员", "VIP"), 0xffe7a3, 1);
			}
			snprintf(uid, sizeof uid, LX("UID：%lld", "UID %lld"), g_my_mid);
			text(nx, wide ? 116 : 110, uid, C_DIM, 1);
			{
				const char *st2;
				if (g_pf_fail) st2 = LX("资料加载失败，点右上角刷新资料", "Failed to load, tap Refresh");
				else if (!g_pf_loaded) st2 = LX("正在加载个人资料…", "Loading profile...");
				else st2 = LX("已同步 B 站账号资料", "Synced with Bilibili");
				text(nx, wide ? 146 : 134, st2, g_pf_fail ? 0xff8080 : C_DIM, 1);
			}
			/* right-side actions (wide) */
			if (wide) {
				int bx1 = FBW - 348, bx2 = FBW - 232;
				fill(bx1, 88, 108, 42, C_SEL);
				text(bx1 + (108 - text_w(LX("个人空间", "Space"), 1)) / 2, 100, LX("个人空间", "Space"), C_FG, 1);
				fill(bx2, 88, 108, 42, C_SEL);
				text(bx2 + (108 - text_w(LX("退出登录", "Log out"), 1)) / 2, 100, LX("退出登录", "Log out"), 0xff8080, 1);
			} else {
				int by = 158;
				fill(24, by, 148, 40, C_SEL);
				text(24 + (148 - text_w(LX("个人空间", "Space"), 1)) / 2, by + 12, LX("个人空间", "Space"), C_FG, 1);
				fill(24 + 156, by, 148, 40, C_SEL);
				text(24 + 156 + (148 - text_w(LX("退出登录", "Log out"), 1)) / 2, by + 12, LX("退出登录", "Log out"), 0xff8080, 1);
			}
		} else {
			int nx = ax + asz + 16;
			text(nx, wide ? 82 : 78, LX("未登录", "Not logged in"), C_FG, 2);
			text(nx, wide ? 120 : 116, LX("登录后同步收藏、关注、动态与消息", "Log in to sync favorites/follows/messages"), C_DIM, 1);
			if (wide) {
				fill(FBW - 224, 88, 190, 44, C_ACC);
				text(FBW - 224 + (190 - text_w(LX("登录 / 注册", "Log in"), 1)) / 2, 100, LX("登录 / 注册", "Log in"), 0xffffff, 1);
			} else {
				fill(30, 160, 180, 42, C_ACC);
				text(30 + (180 - text_w(LX("登录 / 注册", "Log in"), 1)) / 2, 172, LX("登录 / 注册", "Log in"), 0xffffff, 1);
			}
		}
	}
	/* stats */
	{
		static const char *const lz[4] = { "关注", "粉丝", "硬币", "等级" };
		static const char *const le[4] = { "Following", "Followers", "Coins", "Level" };
		int c2 = (FBW - 32 - 3 * 10) / 4, k;
		long long vals[4];
		vals[0] = g_pf_following; vals[1] = g_pf_follower; vals[2] = g_pf_coins; vals[3] = g_pf_level;
		for (k = 0; k < 4; k++) {
			int x = 16 + k * (c2 + 10);
			char vb[32];
			fill(x, sy0, c2, sh, C_CARD);
			if (g_login_uname[0] && g_pf_loaded) {
				if (k == 3) snprintf(vb, sizeof vb, "LV%d", g_pf_level);
				else pf_fmt_count(vals[k], vb, sizeof vb);
			} else snprintf(vb, sizeof vb, "--");
			text(x + (c2 - text_w(vb, 2)) / 2, sy0 + 10, vb, (k == 0 && g_login_uname[0]) ? C_ACC : C_FG, 2);
			text(x + (c2 - text_w(LX(lz[k], le[k]), 1)) / 2, sy0 + sh - 26, LX(lz[k], le[k]), C_DIM, 1);
		}
	}
	/* function grid */
	{
		int n = 8, rows = (n + cols - 1) / cols;
		(void)rows;
		for (i = 0; i < n; i++) {
#ifndef PLAT_WIN
			if (i == 7) continue;
#endif
			int col = i % cols, row = i / cols;
			int x = 16 + col * (cw + 12), yy = gy + row * (ch + 12);
			if (yy + ch > FBH - 28) break;
			fill(x, yy, cw, ch, C_CARD);
			if (g_mine_from == 0 && state == ST_MINE) { /* keep card style */ }
			disc(x + 38, yy + ch / 2, wide ? 21 : 18, 0x243040);
			if (i == 0) ring(x + 38, yy + ch / 2, wide ? 21 : 18, 2, 0x3a4a5c);
			text(x + 38 - text_w(LX(gi[i], gi[i]), 1) / 2, yy + ch / 2 - 8, LX(gi[i], gi[i]), C_ACC, 1);
			text(x + 68, yy + ch / 2 - 24, LX(zh[i], ee[i]), C_FG, 1);
			text(x + 68, yy + ch / 2 + 2, LX(zs[i], es[i]), C_DIM, 1);
			text(x + cw - 24, yy + ch / 2 - 8, ">", C_DIM, 1);
		}
	}
	{
		int rows = (8 + cols - 1) / cols;
		int by = gy + rows * (ch + 12) + 2;
		if (by + 72 <= FBH - 30) {
			fill(16, by, FBW - 32, 72, C_CARD);
			fill(16, by, 6, 72, g_login_uname[0] ? 0x3fb950 : C_SEL);
			text(32, by + 12, LX("账号与本地数据", "Account & local data"), C_DIM, 1);
			text(32, by + 40, g_login_uname[0] ? (LX("已登录 · Cookie 已加密保存在本机，不上传任何第三方", "Logged in · cookie is encrypted locally, never uploaded to third parties")) : (LX("未登录 · 登录后同步收藏、关注、动态与消息", "Not logged in · log in to sync favorites, follows and messages")), g_login_uname[0] ? C_FG : C_DIM, 1);
		}
	}
	text((FBW - text_w("the-damn-small-bili", 1)) / 2, FBH - 24, "the-damn-small-bili", 0x4a5563, 1);
}

static void mine_tap(int sx, int sy)
{
	int gy, cols, cw, ch, sy0, sh;
	int en = g_lang >= 3, wide = mine_wide();
	if (sy >= FBH - BOTH) { if (sx < FBW / 2) state = ST_LIST; return; }
	mine_geom(&gy, &cols, &cw, &ch, &sy0, &sh);
	if (sy < 44) {
		if (sx < 60) { state = ST_LIST; return; }
		if (sx >= FBW - 126) { g_pf_need = 1; g_pf_fail = 0; return; }
		return;
	}
	/* header buttons */
	{
		int hh = wide ? 140 : 176;
		if (sy >= 54 && sy < 54 + hh) {
			if (!g_login_uname[0]) {
				if (wide) {
					if (sy >= 88 && sy < 132 && sx >= FBW - 224 && sx < FBW - 34) {
#ifndef PLAT_ANDROID
						g_pw_mode = 0; g_pw_busy = 0; g_pw_msg[0] = 0; g_login_status = 0;
						g_mine_from = 1; login_begin();
#endif
					}
				} else {
					if (sy >= 160 && sy < 202 && sx >= 30 && sx < 210) {
#ifndef PLAT_ANDROID
						g_pw_mode = 0; g_pw_busy = 0; g_pw_msg[0] = 0; g_login_status = 0;
						g_mine_from = 1; login_begin();
#endif
					}
				}
				return;
			}
			if (wide) {
				if (sy >= 88 && sy < 130) {
					if (sx >= FBW - 348 && sx < FBW - 240) { open_space_url(); return; }
					if (sx >= FBW - 232 && sx < FBW - 124) { mine_do_logout(); return; }
				}
				if (sx < FBW - 360) { open_space_url(); return; }
			} else {
				if (sy >= 158 && sy < 198) {
					if (sx >= 24 && sx < 172) { open_space_url(); return; }
					if (sx >= 180 && sx < 328) { mine_do_logout(); return; }
				}
			}
			return;
		}
	}
	/* stats row */
	if (sy >= sy0 && sy < sy0 + sh) {
		int c2 = (FBW - 32 - 3 * 10) / 4;
		int k = (sx - 16) / (c2 + 10);
		if (k >= 0 && k < 4 && g_login_uname[0]) {
			if (k == 0) { g_mine_from = 1; follow_open(); }
			else if (k == 1) { g_mine_from = 1; follow_open_user(g_my_mid, 1, ST_MINE); }
		}
		return;
	}
	/* function grid */
	if (sy >= gy) {
		int row = (sy - gy) / (ch + 12), col = (sx - 16) / (cw + 12);
		int i;
		if (sx < 16 || col < 0 || col >= cols) return;
		if (row < 0) return;
		if (((sy - gy) % (ch + 12)) >= ch) return;
		i = row * cols + col;
		if (i < 0 || i >= 8) return;
		if (i == 7) { watch_open(); return; }
		g_mine_from = 1;
		if (i == 0) { fav_open(); }
		else if (i == 1) { state = ST_CACHE; cache_scan(); }
		else if (i == 2) history_open();
		else if (i == 3) follow_open();
		else if (i == 4) dyn_open();
		else if (i == 5) msg_open();
		else if (i == 6) { g_mine_from = 0; open_lang_sheet(1); }
	}
}

/* ---------------- item long-press / right-click menu ---------------- */
static void draw_item_menu(void)
{
	int i = g_item_menu, top = FBH - 320, r;
	char cut[64];
	static const char *zh[5] = { "复制标题", "复制BV号", "复制链接", "进入详情", "取消" };
	static const char *en[5] = { "Copy title", "Copy BV id", "Copy link", "Open detail", "Cancel" };
	if (i < 0 || i >= nitems) return;
	fill(0, top, FBW, FBH - top, 0x0e1116);
	fill(0, top, FBW, 2, C_ACC);
	utf8_snip(items[i].title, cut, 64);
	text(16, top + 12, cut, C_DIM, 1);
	for (r = 0; r < 5; r++) {
		int y = top + 44 + r * 52;
		fill(16, y, FBW - 32, 46, r == 4 ? C_SEL : C_CARD);
		text(32, y + 15, LX(zh[r], en[r]), r == 4 ? C_DIM : C_FG, 1);
	}
}

/* returns 1 if eaten */
static int item_menu_tap(int sx, int sy)
{
	int i = g_item_menu, top = FBH - 320, r;
	if (i < 0 || i >= nitems) { g_item_menu = -1; return 0; }
	if (sy < top) { g_item_menu = -1; return 0; }
	r = (sy - (top + 44)) / 52;
	(void)sx;
	if (sy >= top + 44 && r >= 0 && r < 5) {
		Item *it = &items[i];
		if (r == 0) clip_set(it->title);
		else if (r == 1) clip_set(it->bvid);
		else if (r == 2) { char lk[80]; snprintf(lk, sizeof lk, "https://www.bilibili.com/video/%s", it->bvid); clip_set(lk); }
		else if (r == 3) { g_item_menu = -1; detail_open(it); return 1; }
	}
	g_item_menu = -1;
	return 1;
}

/* ---------------- pages / episodes picker ---------------- */
static void draw_pages(void)
{
	int y, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("选集 (%d)", "Episodes (%d)"), g_npages);
		text(68, 14, tb, C_FG, 1);
	}
	g_pages_totalH = g_npages * 54;
	y = 48 - g_pages_scroll;
	for (i = 0; i < g_npages; i++, y += 54) {
		char cut[80], lb[128], db[24];
		if (y + 54 < 44 || y > FBH) continue;
		snprintf(lb, sizeof lb, "P%d  %s", i + 1, g_pages[i].part[0] ? g_pages[i].part : "");
		utf8_snip(lb, cut, 112);
		if (i == g_dt_selp) { fill(8, y + 2, FBW - 16, 48, 0x14232b); fill(8, y + 2, 3, 48, C_ACC); }
		text(16, y + 16, cut, i == g_dt_selp ? C_ACC : C_FG, 1);
		if (g_pages[i].dur > 0) {
			snprintf(db, sizeof db, "%lld:%02lld", g_pages[i].dur / 60, g_pages[i].dur % 60);
			text(FBW - 12 - text_w(db, 1), y + 16, db, C_DIM, 1);
		}
		fill(12, y + 53, FBW - 24, 1, C_SEL);
	}
}

/* ---------------- offline cache (played videos are kept here) ---------------- */
typedef struct { char path[512]; char name[96]; char title[160]; unsigned long long size; long long mtime; } CacheEnt;
#define MAXCACHE 64
static CacheEnt g_cache[MAXCACHE];
static int g_cache_n;
static volatile int g_cache_dirty;
static int dl_count(int running_only);

static int utf8_snip(const char *src, char *dst, int maxn)
{
	int n = 0, i, need;
	while (src[n] && n < maxn && (unsigned char)src[n] >= 32) { dst[n] = src[n]; n++; }
	dst[n] = 0;
	if (!src[n] || n == 0) return n;
	if (((unsigned char)dst[n - 1] & 0xC0) == 0x80) {
		for (i = n - 1; i >= 0 && ((unsigned char)dst[i] & 0xC0) == 0x80; i--) ;
		if (i >= 0) {
			unsigned char c = (unsigned char)dst[i];
			need = (c >= 0xF0) ? 4 : ((c >= 0xE0) ? 3 : 2);
			if (i + need > n) { dst[i] = 0; n = i; }
		}
	} else if ((unsigned char)dst[n - 1] >= 0xC0) {
		dst[n - 1] = 0; n--;
	}
	return n;
}

static const char *cache_dir(void)
{
	static char d[420];
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	char base[400];
	if (ad && *ad) snprintf(base, sizeof base, "%s\\the-damn-small-bili", ad);
	else snprintf(base, sizeof base, "dmsbili_data");
	CreateDirectoryA(base, NULL);
	snprintf(d, sizeof d, "%s\\cache", base);
	CreateDirectoryA(d, NULL);
#elif defined(PLAT_ANDROID)
	snprintf(d, sizeof d, ".");
#else
	const char *h = getenv("HOME");
	if (h && *h) {
		char base[380];
		snprintf(base, sizeof base, "%s/.cache", h);
		mkdir(base, 0755);
		snprintf(d, sizeof d, "%s/dmsbili", base);
		mkdir(d, 0755);
	} else snprintf(d, sizeof d, "dmsbili_cache");
#endif
	return d;
}

static void cache_file_path_q(const char *bvid, long long cid, int qn, char *out, size_t n)
{
#ifdef PLAT_WIN
	snprintf(out, n, "%s\\%s_%lld_q%d.mp4", cache_dir(), bvid, cid, qn);
#else
	snprintf(out, n, "%s/%s_%lld_q%d.mp4", cache_dir(), bvid, cid, qn);
#endif
}

static void cache_file_path(const char *bvid, long long cid, char *out, size_t n)
{
	cache_file_path_q(bvid, cid, g_qn, out, n);
}

static void cache_sidecar(const char *mp4, char *out, size_t n)
{
	size_t l = strlen(mp4);
	if (l >= 4 && l + 1 < n) { memcpy(out, mp4, l - 4); strcpy(out + l - 4, ".txt"); }
	else snprintf(out, n, "%s.txt", mp4);
}

static void cache_read_title(const char *mp4, char *title, size_t n)
{
	char sc[540]; FILE *f;
	title[0] = 0;
	cache_sidecar(mp4, sc, sizeof sc);
	f = fopen(sc, "rb");
	if (!f) return;
	if (fgets(title, (int)n, f)) {
		int l = (int)strlen(title);
		while (l > 0 && (title[l - 1] == '\n' || title[l - 1] == '\r')) title[--l] = 0;
	}
	fclose(f);
}

static void cache_save_title(const char *mp4, const char *title)
{
	char sc[540]; FILE *f;
	if (!title || !title[0]) return;
	cache_sidecar(mp4, sc, sizeof sc);
	f = fopen(sc, "wb");
	if (f) { fwrite(title, 1, strlen(title), f); fputc('\n', f); fclose(f); }
}

static void cache_delete(int i)
{
	char sc[540];
	if (i < 0 || i >= g_cache_n) return;
#ifdef PLAT_WIN
	DeleteFileA(g_cache[i].path);
	sub_forget_from_mp4(g_cache[i].path);
#else
	remove(g_cache[i].path);
#endif
	cache_sidecar(g_cache[i].path, sc, sizeof sc);
#ifdef PLAT_WIN
	DeleteFileA(sc);
#else
	remove(sc);
#endif
}

static void cache_scan(void)
{
	int i, j;
	g_cache_n = 0;
#ifdef PLAT_WIN
	{
		char pat[520]; WIN32_FIND_DATAA fd; HANDLE h;
		snprintf(pat, sizeof pat, "%s\\*.mp4", cache_dir());
		h = FindFirstFileA(pat, &fd);
		if (h != INVALID_HANDLE_VALUE) {
			do {
				if (g_cache_n >= MAXCACHE || (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
				{
					CacheEnt *c = &g_cache[g_cache_n++];
					memset(c, 0, sizeof *c);
					snprintf(c->name, sizeof c->name, "%s", fd.cFileName);
					snprintf(c->path, sizeof c->path, "%s\\%s", cache_dir(), fd.cFileName);
					c->size = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
					c->mtime = (long long)((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32 | fd.ftLastWriteTime.dwLowDateTime) / 10000000ULL - 11644473600LL;
					cache_read_title(c->path, c->title, sizeof c->title);
				}
			} while (FindNextFileA(h, &fd));
			FindClose(h);
		}
	}
#else
	{
		char base[420];
#ifdef PLAT_ANDROID
		if (!getcwd(base, sizeof base)) snprintf(base, sizeof base, "%s", cache_dir());
#else
		snprintf(base, sizeof base, "%s", cache_dir());
#endif
		DIR *dp = opendir(base);
		struct dirent *de;
		if (dp) {
			while ((de = readdir(dp)) && g_cache_n < MAXCACHE) {
				size_t l = strlen(de->d_name);
				struct stat st;
				CacheEnt *c;
				char full[540];
				if (l < 5 || strcmp(de->d_name + l - 4, ".mp4")) continue;
				if (strstr(de->d_name, ".tmp") || strstr(de->d_name, ".part")) continue;
				snprintf(full, sizeof full, "%s/%s", base, de->d_name);
				if (stat(full, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 50000) continue;
				c = &g_cache[g_cache_n++];
				memset(c, 0, sizeof *c);
				snprintf(c->name, sizeof c->name, "%s", de->d_name);
				snprintf(c->path, sizeof c->path, "%s", full);
				c->size = (unsigned long long)st.st_size;
				c->mtime = (long long)st.st_mtime;
				cache_read_title(c->path, c->title, sizeof c->title);
			}
			closedir(dp);
		}
	}
#endif
	for (i = 0; i < g_cache_n; i++) for (j = i + 1; j < g_cache_n; j++) {
		if (g_cache[j].mtime > g_cache[i].mtime) { CacheEnt t = g_cache[i]; g_cache[i] = g_cache[j]; g_cache[j] = t; }
	}
}

static void draw_cache(void)
{
	int y, i, dn;
	if (g_cache_dirty) { cache_scan(); g_cache_dirty = 0; }
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("离线缓存 (%d)", "Offline cache (%d)"), g_cache_n);
		text(68, 14, tb, C_FG, 1);
	}
	dn = dl_count(1);
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("任务 %d", "Tasks %d"), dn);
		fill(FBW - 96, 6, 84, 32, C_CARD);
		text(FBW - 96 + (84 - text_w(tb, 1)) / 2, 14, tb, dn ? C_ACC : C_DIM, 1);
	}
	if (!g_cache_n) {
		const char *s = LX("还没有缓存，播过的视频会自动存到这里", "Nothing cached yet. Played videos are saved here automatically.");
		text((FBW - text_w(s, 1)) / 2 > 20 ? 20 : (FBW - text_w(s, 1)) / 2, 120, s, C_DIM, 1);
		return;
	}
	y = 50;
	for (i = 0; i < g_cache_n && y < FBH; i++) {
		CacheEnt *c = &g_cache[i];
		char sub[80], mb[24];
		double m = (double)c->size / (1024.0 * 1024.0);
		snprintf(mb, sizeof mb, "%.1f MB", m);
		{
			time_t tt = (time_t)c->mtime; struct tm *tmv = localtime(&tt);
			if (tmv) snprintf(sub, sizeof sub, "%s  %04d-%02d-%02d %02d:%02d", mb, tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday, tmv->tm_hour, tmv->tm_min);
			else snprintf(sub, sizeof sub, "%s", mb);
		}
		{
			char cut[48];
			utf8_snip(c->title[0] ? c->title : c->name, cut, 76);
			text(12, y + 10, cut, C_FG, 1);
		}
		text(12, y + 34, sub, C_DIM, 1);
		fill(FBW - 72, y + 16, 60, 40, C_SEL);
		text(FBW - 72 + (60 - text_w(LX("删除", "Del"), 1)) / 2, y + 28, LX("删除", "Del"), 0xff8080, 1);
		fill(12, y + 74, FBW - 24, 1, C_SEL);
		y += 76;
	}
}

static void draw_cached_placeholder(void) {}

/* ---------------- offline download tasks (queue / pause / resume / retry) ---------------- */
#define MAXTASKS 24
enum { DL_Q = 0, DL_RUN = 1, DL_PAUSE = 2, DL_DONE = 3, DL_FAIL = 4, DL_CANCEL = 5 };
typedef struct {
	int used, status, qn, err, active;
	char bvid[16], title[160];
	char url[4096], aurl[4096];
	char path[560], part[560];
	long long cid, got, total, speed;
	long long resolved_at;
} DlTask;
static DlTask g_tasks[MAXTASKS];
static char g_dl_msg[120];

static long long dl_file_size(const char *p)
{
	FILE *f = fopen(p, "rb");
	long long sz = 0;
	if (!f) return 0;
#ifdef PLAT_WIN
	_fseeki64(f, 0, SEEK_END); sz = _ftelli64(f);
#else
	fseek(f, 0, SEEK_END); sz = (long long)ftell(f);
#endif
	fclose(f);
	return sz > 0 ? sz : 0;
}

static void dl_state_path(char *out, size_t n)
{
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	char base[400];
	if (ad && *ad) snprintf(base, sizeof base, "%s\\the-damn-small-bili", ad);
	else snprintf(base, sizeof base, "dmsbili_data");
	CreateDirectoryA(base, NULL);
	snprintf(out, n, "%s\\downloads.tsv", base);
#else
	const char *h = getenv("HOME");
	snprintf(out, n, "%s/.cache/dmsbili/downloads.tsv", (h && *h) ? h : ".");
#endif
}

#ifdef PLAT_WIN
static CRITICAL_SECTION g_dl_cs;
static volatile LONG g_dl_cs_ready;
static volatile LONG g_dl_started;
static void dl_lock(void)
{
	if (InterlockedCompareExchange(&g_dl_cs_ready, 1, 0) == 0) { InitializeCriticalSection(&g_dl_cs); InterlockedExchange(&g_dl_cs_ready, 2); }
	else while (g_dl_cs_ready != 2) Sleep(1);
	EnterCriticalSection(&g_dl_cs);
}
static void dl_unlock(void) { LeaveCriticalSection(&g_dl_cs); }
#else
static void dl_lock(void) {}
static void dl_unlock(void) {}
#endif

static void dl_save_locked(void)
{
	char lp[600], tp[606];
	FILE *f;
	int i, k;
	dl_state_path(lp, sizeof lp);
	snprintf(tp, sizeof tp, "%s.tmp", lp);
	f = fopen(tp, "wb");
	if (!f) return;
	for (i = 0; i < MAXTASKS; i++) {
		DlTask *t = &g_tasks[i];
		char title[160];
		if (!t->used || t->status == DL_CANCEL) continue;
		for (k = 0; t->title[k] && k < (int)sizeof(title) - 1; k++)
			title[k] = (t->title[k] == '\t' || t->title[k] == '\r' || t->title[k] == '\n') ? ' ' : t->title[k];
		title[k] = 0;
		fprintf(f, "%s\t%lld\t%d\t%d\t%lld\t%lld\t%s\n", t->bvid, t->cid, t->qn, t->status, t->got, t->total, title);
	}
	fclose(f);
#ifdef PLAT_WIN
	MoveFileExA(tp, lp, MOVEFILE_REPLACE_EXISTING);
#else
	rename(tp, lp);
#endif
}

static void dl_save(void)
{
	dl_lock(); dl_save_locked(); dl_unlock();
}

static int dl_count(int running_only)
{
	int i, n = 0;
	dl_lock();
	for (i = 0; i < MAXTASKS; i++) {
		if (!g_tasks[i].used) continue;
		if (!running_only || g_tasks[i].status == DL_Q || g_tasks[i].status == DL_RUN || g_tasks[i].status == DL_PAUSE) n++;
	}
	dl_unlock();
	return n;
}

static void dl_load(void)
{
	char lp[600], line[2048];
	FILE *f;
	dl_state_path(lp, sizeof lp);
	f = fopen(lp, "rb");
	if (!f) return;
	while (fgets(line, sizeof line, f)) {
		char *fld[7], *p;
		int k, nf = 1, slot = -1, st, qn;
		long long cid, got, total, fs;
		DlTask *t;
		fld[0] = line;
		for (k = 1; k < 7; k++) {
			p = strchr(fld[k - 1], '\t');
			if (!p) break;
			*p = 0; fld[k] = p + 1; nf++;
		}
		if (nf < 7) continue;
		p = strpbrk(fld[6], "\r\n"); if (p) *p = 0;
		for (k = 0; k < MAXTASKS; k++) if (!g_tasks[k].used) { slot = k; break; }
		if (slot < 0) break;
		st = atoi(fld[3]);
		if (st == DL_CANCEL) continue;
		if (st == DL_RUN) st = DL_PAUSE;
		cid = atoll(fld[1]); qn = atoi(fld[2]);
		t = &g_tasks[slot];
		memset(t, 0, sizeof *t);
		t->used = 1; t->status = st; t->cid = cid; t->qn = qn;
		snprintf(t->bvid, sizeof t->bvid, "%s", fld[0]);
		snprintf(t->title, sizeof t->title, "%s", fld[6][0] ? fld[6] : fld[0]);
		cache_file_path_q(t->bvid, cid, qn, t->path, sizeof t->path);
		snprintf(t->part, sizeof t->part, "%s.part", t->path);
		got = dl_file_size(t->part) ? dl_file_size(t->part) : dl_file_size(t->path);
		fs = dl_file_size(t->path);
		total = atoll(fld[5]);
		if (st == DL_DONE && fs <= 0) { t->used = 0; continue; }
		t->got = fs > 0 ? fs : got;
		t->total = total > 0 ? total : t->got;
		t->speed = 0;
	}
	fclose(f);
}

static void dl_init(void)
{
	dl_lock(); dl_load(); dl_unlock();
}

/* ---------------- automatic cache cleanup ---------------- */
#ifdef PLAT_WIN
static int cache_pinned_path(const char *path)
{
	int i;
	for (i = 0; i < MAXTASKS; i++) {
		DlTask *t = &g_tasks[i];
		if (!t->used) continue;
		if (t->status == DL_DONE && !strcmp(t->path, path)) return 1;
		if (!strcmp(t->part, path)) return 1;
	}
	return 0;
}

static void cache_drop_path(const char *path)
{
	char sc[560];
	DeleteFileA(path);
	sub_forget_from_mp4(path);
	cache_sidecar(path, sc, sizeof sc);
	DeleteFileA(sc);
}

/* Remove auto-playback leftovers (not owned by a download task). Runs at
   startup; with streaming playback this directory stays empty. */
static void cache_sweep_auto(void)
{
	char pat[520], full[560]; WIN32_FIND_DATAA fd; HANDLE h;
	snprintf(pat, sizeof pat, "%s\\*", cache_dir());
	{
		char tp[MAX_PATH + 32];
		GetTempPathA(MAX_PATH, tp);
		strncat(tp, "dmsbili_play.mp4", sizeof(tp) - strlen(tp) - 1);
		DeleteFileA(tp);
	}
	h = FindFirstFileA(pat, &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do {
		size_t l;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
		l = strlen(fd.cFileName);
		if (!((l > 4 && !_stricmp(fd.cFileName + l - 4, ".mp4")) || (l > 5 && !_stricmp(fd.cFileName + l - 5, ".part")))) continue;
		snprintf(full, sizeof full, "%s\\%s", cache_dir(), fd.cFileName);
		if (!cache_pinned_path(full)) cache_drop_path(full);
	} while (FindNextFileA(h, &fd));
	FindClose(h);
}
#else
static void cache_sweep_auto(void) {}
#endif

#ifdef PLAT_WIN
static DWORD WINAPI dl_worker(LPVOID pv);
#endif

static void dl_kick(void)
{
#ifdef PLAT_WIN
	int want = g_dl_conc;
	if (want < 1) want = 1;
	if (want > 4) want = 4;
	for (;;) {
		int cur = (int)InterlockedCompareExchange(&g_dl_started, 0, 0);
		if (cur >= want) break;
		if (InterlockedCompareExchange(&g_dl_started, cur + 1, cur) == cur) {
			HANDLE h = CreateThread(NULL, 0, dl_worker, NULL, 0, NULL);
			if (h) CloseHandle(h);
			else { InterlockedDecrement(&g_dl_started); break; }
		}
	}
#endif
}

/* resolve fresh stream urls on the UI thread only (never from the worker) */
static int dl_resolve(const char *bvid, long long cid, int qn, char *url, size_t un, char *aurl, size_t an)
{
#ifdef PLAT_WIN
	char *v, *a = NULL, *u;
	char diag[900];
	long long oldcid = g_cur_cid;
	int oldqn = g_qn, oldaq = g_ply_actual_qn, ok = 0;
	snprintf(diag, sizeof diag, "%s", g_play_diag);
	g_qn = qn;
	v = play_urls(bvid, cid, &a);
	g_qn = oldqn;
	g_ply_actual_qn = oldaq;
	g_cur_cid = oldcid;
	if (g_play_diag[0] && !diag[0]) g_play_diag[0] = 0;
	if (v && v[0]) {
		snprintf(url, un, "%s", v);
		u = strstr(url, "&amp;"); while (u) { memmove(u, u + 5, strlen(u + 5) + 1); u = strstr(url, "&amp;"); }
		if (aurl && an) { if (a && a[0]) snprintf(aurl, an, "%s", a); else aurl[0] = 0; }
		ok = 1;
	}
	free(v); free(a);
	return ok;
#else
	(void)bvid; (void)cid; (void)qn; (void)url; (void)un; (void)aurl; (void)an;
	return 0;
#endif
}

#ifdef PLAT_WIN
static DWORD WINAPI dl_worker(LPVOID pv)
{
	(void)pv;
	for (;;) {
		int i, pick = -1;
		char url[4096], path[560], part[560], title[160], p_bv[16] = { 0 };
		long long p_cid = 0;
		HINTERNET hi = NULL, hu = NULL;
		FILE *f = NULL;
		DWORD st = 0, sl = sizeof st, got = 0, last_tick, lastpost = 0;
		long long have = 0, total = 0, lastgot;
		int failed = 0, rd_err = 0, errcode = 0, stopkind = 0, cur;
		char hdr[1400];
		if (g_quit) break;
		{
			int need = g_dl_conc;
			if (need < 1) need = 1;
			if (InterlockedCompareExchange(&g_dl_started, 0, 0) > need) {
				InterlockedDecrement(&g_dl_started);
				return 0;
			}
		}
		dl_lock();
		{
			int changed = 0;
			for (i = 0; i < MAXTASKS; i++) {
				DlTask *t = &g_tasks[i];
				if (!t->used) continue;
				if (t->status == DL_CANCEL) {
					DeleteFileA(t->part);
					t->used = 0; t->active = 0; changed = 1;
				} else if (t->status == DL_Q && pick < 0) pick = i;
			}
			if (pick >= 0) {
				DlTask *t = &g_tasks[pick];
				t->status = DL_RUN; t->active = 1; t->err = 0; t->speed = 0; changed = 1;
			}
			if (changed) dl_save_locked();
		}
		if (pick >= 0) {
			DlTask *t = &g_tasks[pick];
			snprintf(url, sizeof url, "%s", t->url);
			snprintf(path, sizeof path, "%s", t->path);
			snprintf(part, sizeof part, "%s", t->part);
			snprintf(title, sizeof title, "%s", t->title);
			snprintf(p_bv, sizeof p_bv, "%s", t->bvid);
			p_cid = t->cid;
		}
		dl_unlock();
		if (pick < 0) { Sleep(120); continue; }

		have = dl_file_size(part);
		dl_lock(); g_tasks[pick].got = have; dl_unlock();

		if (!url[0]) { failed = 1; errcode = -404; }
		if (!failed) {
			snprintf(hdr, sizeof hdr, "Referer: https://www.bilibili.com/\r\n%s%s%s",
				 g_cookie[0] ? "Cookie: " : "", g_cookie, "\r\n");
			if (have > 0) {
				char rg[64];
				snprintf(rg, sizeof rg, "Range: bytes=%lld-\r\n", have);
				strncat(hdr, rg, sizeof(hdr) - strlen(hdr) - 1);
			}
			hi = InternetOpenA(UA_D, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
			if (!hi) { failed = 1; errcode = -(int)GetLastError(); }
			else {
				wininet_to(hi);
				hu = InternetOpenUrlA(hi, url, hdr, (DWORD)strlen(hdr), INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
				if (!hu) { failed = 1; errcode = -(int)GetLastError(); }
			}
		}
		if (!failed && hu) {
			HttpQueryInfoA(hu, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &st, &sl, NULL);
			if (st != 200 && st != 206) { failed = 1; errcode = (int)st; }
			else {
				DWORD clen = 0, cl = sizeof clen;
				if (st == 206) {
					char cr[160]; DWORD crl = sizeof cr; char *s2;
					cr[0] = 0;
					HttpQueryInfoA(hu, HTTP_QUERY_CONTENT_RANGE, cr, &crl, NULL);
					s2 = strrchr(cr, '/');
					if (s2) total = atoll(s2 + 1);
					f = fopen(part, have > 0 ? "ab" : "wb");
				} else {
					have = 0;
					if (HttpQueryInfoA(hu, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &clen, &cl, NULL)) total = (long long)clen;
					f = fopen(part, "wb");
				}
				if (!f) { failed = 1; errcode = -(int)GetLastError(); }
				else { dl_lock(); g_tasks[pick].total = total; g_tasks[pick].got = have; dl_unlock(); }
			}
		} else if (!failed) { failed = 1; errcode = -1; }

		last_tick = GetTickCount(); lastgot = have;
		if (!failed && f) {
			unsigned char buf[32768];
			for (;;) {
				BOOL ok;
				int changed = 0;
				DWORD nt;
				if (g_quit) { stopkind = DL_PAUSE; break; }
				ok = InternetReadFile(hu, buf, (DWORD)sizeof buf, &got);
				if (!ok) { rd_err = (int)GetLastError(); break; }
				if (got == 0) break;
				if (fwrite(buf, 1, got, f) != got) { failed = 1; errcode = -3; break; }
				have += (long long)got;
				nt = GetTickCount();
				dl_lock();
				if (g_tasks[pick].status != DL_RUN) changed = g_tasks[pick].status;
				else {
					g_tasks[pick].got = have; g_tasks[pick].total = total;
					if (nt - last_tick >= 400) {
						double dt = (nt - last_tick) / 1000.0;
						if (dt > 0) {
							double sp = (double)(have - lastgot) / dt;
							long long old = g_tasks[pick].speed;
							g_tasks[pick].speed = (long long)(old ? (old * 2 + sp) / 3 : sp);
							lastgot = have; last_tick = nt;
						}
					}
				}
				dl_unlock();
				if (changed) { stopkind = changed; break; }
				if (nt - lastpost >= 250) { lastpost = nt; if (g_wnd) PostMessageA(g_wnd, WM_NULL, 0, 0); }
			}
		}
		if (f) { fclose(f); f = NULL; }
		if (hu) { InternetCloseHandle(hu); hu = NULL; }
		if (hi) { InternetCloseHandle(hi); hi = NULL; }

		dl_lock(); cur = g_tasks[pick].status; dl_unlock();
		if (cur != DL_RUN) stopkind = cur;
		if (stopkind == DL_CANCEL) {
			DeleteFileA(part);
			dl_lock();
			if (g_tasks[pick].used && g_tasks[pick].status == DL_CANCEL) { g_tasks[pick].used = 0; g_tasks[pick].active = 0; }
			dl_save_locked(); dl_unlock();
		} else if (stopkind == DL_PAUSE || stopkind == DL_Q || g_quit) {
			dl_lock();
			if (g_tasks[pick].status == DL_RUN) g_tasks[pick].status = DL_PAUSE;
			g_tasks[pick].active = 0; g_tasks[pick].got = have; g_tasks[pick].speed = 0;
			if (total > 0) g_tasks[pick].total = total;
			dl_save_locked(); dl_unlock();
		} else if (!failed && !rd_err && (total <= 0 || have >= total) && have > 1024) {
			if (MoveFileExA(part, path, MOVEFILE_REPLACE_EXISTING)) {
				cache_save_title(path, title);
				dl_lock();
				if (g_tasks[pick].status == DL_RUN) {
					g_tasks[pick].status = DL_DONE; g_tasks[pick].got = have;
					g_tasks[pick].total = total > 0 ? total : have; g_tasks[pick].speed = 0; g_tasks[pick].active = 0; g_tasks[pick].err = 0;
				}
				dl_save_locked(); dl_unlock();
				g_cache_dirty = 1;
				sub_prefetch(p_bv, p_cid);
			} else {
				errcode = -(int)GetLastError();
				dl_lock();
				if (g_tasks[pick].status == DL_RUN) { g_tasks[pick].status = DL_FAIL; g_tasks[pick].err = errcode; g_tasks[pick].active = 0; g_tasks[pick].speed = 0; }
				dl_save_locked(); dl_unlock();
			}
		} else {
			if (!errcode) errcode = rd_err ? -rd_err : ((total > 0 && have < total) ? -100 : -2);
			dl_lock();
			if (g_tasks[pick].status == DL_RUN) { g_tasks[pick].status = DL_FAIL; g_tasks[pick].err = errcode; g_tasks[pick].active = 0; g_tasks[pick].speed = 0; g_tasks[pick].got = have; }
			dl_save_locked(); dl_unlock();
		}
		if (g_wnd) PostMessageA(g_wnd, WM_NULL, 0, 0);
	}
	return 0;
}
#endif

static void draw_tasks(void)
{
	int y = 50, i, n = 0, en = g_lang >= 3;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	dl_lock();
	for (i = 0; i < MAXTASKS; i++) if (g_tasks[i].used) n++;
	{
		char tb[48];
		snprintf(tb, sizeof tb, LX("下载任务 (%d)", "Downloads (%d)"), n);
		text(68, 14, tb, C_FG, 1);
	}
	fill(FBW - 96, 6, 84, 32, C_CARD);
	text(FBW - 96 + (84 - text_w(LX("缓存", "Cache"), 1)) / 2, 14, LX("缓存", "Cache"), C_ACC, 1);
	if (!n) {
#ifdef PLAT_WIN
		const char *s = LX("还没有下载任务，在视频详情页点「下载」加入", "No download tasks yet. Tap Download on a video detail page.");
#else
		const char *s = LX("下载任务目前仅 Windows 桌面版支持", "Download tasks are only supported on Windows desktop.");
#endif
		text(20, 120, s, C_DIM, 1);
		dl_unlock();
		return;
	}
	for (i = 0; i < MAXTASKS && y + 88 <= FBH; i++) {
		DlTask *t = &g_tasks[i];
		char cut[100], sb[160], mb[48], pctb[24];
		int pct = 0;
		if (!t->used) continue;
		utf8_snip(t->title[0] ? t->title : t->bvid, cut, 128);
		text(12, y + 7, cut, C_FG, 1);
		if (t->status == DL_RUN) {
			if (t->total > 0) {
				pct = (int)(t->got * 100 / t->total); if (pct < 0) pct = 0; if (pct > 100) pct = 100;
				snprintf(sb, sizeof sb, LX("下载中 %d%%  %.1f/%.1f MB  %.1f MB/s", "Downloading %d%%  %.1f/%.1f MB  %.1f MB/s"),
					 pct, t->got / 1048576.0, t->total / 1048576.0, t->speed / 1048576.0);
			} else {
				pct = -1;
				snprintf(sb, sizeof sb, LX("下载中 %.1f MB  %.1f MB/s", "Downloading %.1f MB  %.1f MB/s"), t->got / 1048576.0, t->speed / 1048576.0);
			}
		} else if (t->status == DL_Q) snprintf(sb, sizeof sb, "%s", LX("排队中", "Queued"));
		else if (t->status == DL_PAUSE) {
			snprintf(mb, sizeof mb, "%.1f/%.1f MB", t->got / 1048576.0, t->total / 1048576.0);
			snprintf(sb, sizeof sb, LX("已暂停 %s", "Paused %s"), mb);
			pct = t->total > 0 ? (int)(t->got * 100 / t->total) : 0;
		} else if (t->status == DL_DONE) {
			snprintf(sb, sizeof sb, LX("已完成 %.1f MB", "Completed %.1f MB"), t->got / 1048576.0);
			pct = 100;
		} else if (t->status == DL_CANCEL) snprintf(sb, sizeof sb, "%s", LX("取消中...", "Cancelling..."));
		else {
			if (t->err > 0) snprintf(sb, sizeof sb, LX("失败 HTTP %d，点重试", "Failed HTTP %d - tap Retry"), t->err);
			else snprintf(sb, sizeof sb, LX("网络错误 %d，点重试", "Network error %d - tap Retry"), -t->err);
			snprintf(mb, sizeof mb, "%.1f MB", t->got / 1048576.0);
			strncat(sb, " ", sizeof(sb) - strlen(sb) - 1); strncat(sb, mb, sizeof(sb) - strlen(sb) - 1);
		}
		text(12, y + 27, sb, t->status == DL_FAIL ? 0xff8080 : C_DIM, 1);
		fill(12, y + 48, FBW - 24, 8, C_SEL);
		if (t->status == DL_RUN || t->status == DL_PAUSE || t->status == DL_DONE || t->status == DL_Q || t->status == DL_FAIL) {
			int bw;
			if (pct < 0) { pct = (int)((unsigned long)(nowsec() * 25.0) % 100); bw = (FBW - 24) * (18 + pct % 22) / 100; }
			else bw = (FBW - 24) * pct / 100;
			if (bw < 2 && pct > 0) bw = 2;
			fill(12, y + 48, bw, 8, t->status == DL_FAIL ? 0xff6b6b : C_ACC);
		}
		{
			const char *p1 = "", *p2 = "";
			if (t->status == DL_RUN || t->status == DL_Q) { p1 = LX("暂停", "Pause"); p2 = LX("取消", "Cancel"); }
			else if (t->status == DL_PAUSE) { p1 = LX("继续", "Resume"); p2 = LX("取消", "Cancel"); }
			else if (t->status == DL_FAIL) { p1 = LX("重试", "Retry"); p2 = LX("取消", "Cancel"); }
			else if (t->status == DL_DONE) { p1 = LX("播放", "Play"); p2 = LX("移除", "Remove"); }
			if (p1[0]) {
				fill(FBW - 180, y + 6, 80, 32, C_SEL);
				text(FBW - 180 + (80 - text_w(p1, 1)) / 2, y + 14, p1, C_ACC, 1);
				fill(FBW - 92, y + 6, 80, 32, C_SEL);
				text(FBW - 92 + (80 - text_w(p2, 1)) / 2, y + 14, p2, t->status == DL_DONE ? C_DIM : 0xff8080, 1);
			}
		}
		fill(12, y + 86, FBW - 24, 1, C_SEL);
		y += 88;
	}
	dl_unlock();
	if (g_dl_msg[0]) text(20, FBH - 26, g_dl_msg, 0xffd166, 1);
}

static void dl_tap_primary(int i)
{
	int st;
	long long cid;
	char bv[16], bv2[16], title[160], path[560];
#ifdef PLAT_WIN
	char url[4096], aurl[4096], msg[120];
	int qn;
#endif
	dl_lock();
	if (i < 0 || i >= MAXTASKS || !g_tasks[i].used) { dl_unlock(); return; }
	st = g_tasks[i].status;
	snprintf(bv, sizeof bv, "%s", g_tasks[i].bvid);
	cid = g_tasks[i].cid;
	if (st == DL_RUN || st == DL_Q) {
		g_tasks[i].status = DL_PAUSE; g_tasks[i].speed = 0;
		dl_save_locked(); dl_unlock();
		dl_kick();
		return;
	}
#ifdef PLAT_WIN
	qn = g_tasks[i].qn;
	snprintf(title, sizeof title, "%s", g_tasks[i].title);
	snprintf(path, sizeof path, "%s", g_tasks[i].path);
	dl_unlock();
	if (st == DL_PAUSE || st == DL_FAIL) {
		if (!dl_resolve(bv, cid, qn, url, sizeof url, aurl, sizeof aurl)) { snprintf(g_dl_msg, sizeof g_dl_msg, "%s", LX("解析下载地址失败", "Failed to resolve download URL")); return; }
		dl_lock();
		if (g_tasks[i].used && g_tasks[i].status == st && !strcmp(g_tasks[i].bvid, bv) && g_tasks[i].cid == cid) {
			snprintf(g_tasks[i].url, sizeof g_tasks[i].url, "%s", url);
			snprintf(g_tasks[i].aurl, sizeof g_tasks[i].aurl, "%s", aurl);
			g_tasks[i].status = DL_Q; g_tasks[i].err = 0; g_tasks[i].resolved_at = (long long)time(NULL);
			dl_save_locked();
			g_dl_msg[0] = 0;
		}
		dl_unlock();
		dl_kick();
		return;
	}
	if (st == DL_DONE) {
		int j, hit = -1;
		cache_scan();
		for (j = 0; j < g_cache_n; j++) if (!strcmp(g_cache[j].path, path)) { hit = j; break; }
		if (hit < 0) {
			snprintf(g_dl_msg, sizeof g_dl_msg, "%s", LX("缓存文件已不在，点「移除」清理", "Cached file is gone"));
			return;
		}
		play_cached(hit);
		return;
	}
	(void)bv2; (void)title;
#else
	dl_unlock();
	(void)cid; (void)title; (void)path;
#endif
}

static void dl_tap_secondary(int i)
{
	int st;
	dl_lock();
	if (i < 0 || i >= MAXTASKS || !g_tasks[i].used) { dl_unlock(); return; }
	st = g_tasks[i].status;
	if (st == DL_DONE) {
		g_tasks[i].used = 0;
		dl_save_locked(); dl_unlock();
		return;
	}
	g_tasks[i].status = DL_CANCEL; g_tasks[i].speed = 0;
	dl_save_locked(); dl_unlock();
	dl_kick();
}

static void dl_tap(int sx, int sy)
{
	if (sy < 44) {
		if (sx < 60 || sx >= FBW - 100) { state = ST_CACHE; cache_scan(); }
		return;
	}
	if (sy < 50) return;
	{
		int i = (sy - 50) / 88, off = (sy - 50) % 88;
		dl_lock();
		if (i < 0 || i >= MAXTASKS || !g_tasks[i].used) { dl_unlock(); return; }
		if (g_tasks[i].status == DL_CANCEL) { dl_unlock(); return; }
		dl_unlock();
		if (off >= 6 && off < 38) {
			if (sx >= FBW - 180 && sx < FBW - 100) { g_dl_msg[0] = 0; dl_tap_primary(i); return; }
			if (sx >= FBW - 92 && sx < FBW - 12) { dl_tap_secondary(i); return; }
		}
	}
}

#define MAXBATCH 64
static struct { char bvid[16]; char title[160]; long long cid; } g_batch[MAXBATCH];
static int g_batch_n, g_batch_i, g_batch_ok, g_batch_dup, g_batch_fail;

#ifdef PLAT_WIN
static int dl_add_one(const char *bvid, long long cid, const char *title, int qn)
{
	char url[4096], aurl[4096], path[560];
	int i, j;
	if (!bvid || !bvid[0] || cid <= 0) return -1;
	dl_lock();
	for (i = 0; i < MAXTASKS; i++)
		if (g_tasks[i].used && !strcmp(g_tasks[i].bvid, bvid) && g_tasks[i].cid == cid) { dl_unlock(); return 1; }
	for (i = 0; i < MAXTASKS; i++) if (!g_tasks[i].used) break;
	dl_unlock();
	if (i >= MAXTASKS) return 2;
	url[0] = 0; aurl[0] = 0;
	if (!dl_resolve(bvid, cid, qn, url, sizeof url, aurl, sizeof aurl)) return -1;
	dl_lock();
	for (j = 0; j < MAXTASKS; j++)
		if (g_tasks[j].used && !strcmp(g_tasks[j].bvid, bvid) && g_tasks[j].cid == cid) { dl_unlock(); return 1; }
	for (j = 0; j < MAXTASKS; j++) if (!g_tasks[j].used) break;
	if (j >= MAXTASKS) { dl_unlock(); return 2; }
	{
		DlTask *t = &g_tasks[j];
		memset(t, 0, sizeof *t);
		t->used = 1; t->status = DL_Q; t->qn = qn; t->cid = cid;
		snprintf(t->bvid, sizeof t->bvid, "%s", bvid);
		snprintf(t->title, sizeof t->title, "%s", title && title[0] ? title : bvid);
		snprintf(t->url, sizeof t->url, "%s", url);
		if (aurl[0]) snprintf(t->aurl, sizeof t->aurl, "%s", aurl);
		cache_file_path_q(bvid, cid, qn, path, sizeof path);
		snprintf(t->path, sizeof t->path, "%s", path);
		snprintf(t->part, sizeof t->part, "%s.part", path);
		t->resolved_at = (long long)time(NULL);
	}
	dl_save_locked();
	dl_unlock();
	dl_kick();
	return 0;
}

static const int DL_Q_LIST[4] = { 16, 32, 64, 80 };

static void dl_add_current_toast(int rc)
{
	if (rc == 0) snprintf(g_dt_msg, sizeof g_dt_msg, LX("已加入下载（%s）：离线缓存页右上角「任务」查看", "Added (%s): Cache > Tasks"), qn_label(g_dl_qn));
	else if (rc == 1) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("已在下载列表中", "Already in download list"));
	else if (rc == 2) snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("下载任务已满（最多 24 个）", "Download list is full (24)"));
	else snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("解析下载地址失败，可能被风控或需要登录", "Failed to resolve download address"));
}

static void dl_add_current(void)
{
	if (!g_dt.loaded || !g_dt.bvid[0] || g_dt.cid <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("详情还没加载完", "Details not ready")); return; }
	dl_add_current_toast(dl_add_one(g_dt.bvid, g_dt.cid, g_dt.title[0] ? g_dt.title : g_dt.bvid, g_dl_qn));
}

static void dl_batch_start(void)
{
	int i, used = 0, avail;
	if (!g_dt.loaded || g_npages <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("选集还没加载完", "Episodes not ready")); return; }
	dl_lock();
	for (i = 0; i < MAXTASKS; i++) if (g_tasks[i].used) used++;
	dl_unlock();
	avail = MAXTASKS - used;
	if (avail <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("下载任务已满（最多 24 个）", "Download list is full (24)")); return; }
	g_batch_n = 0; g_batch_i = 0; g_batch_ok = g_batch_dup = g_batch_fail = 0;
	for (i = 0; i < g_npages && g_batch_n < avail && g_batch_n < MAXBATCH; i++) {
		int k, exists = 0;
		if (g_pages[i].cid <= 0) continue;
		dl_lock();
		for (k = 0; k < MAXTASKS; k++) if (g_tasks[k].used && !strcmp(g_tasks[k].bvid, g_pages[i].bvid) && g_tasks[k].cid == g_pages[i].cid) { exists = 1; break; }
		dl_unlock();
		if (exists) { g_batch_dup++; continue; }
		snprintf(g_batch[g_batch_n].bvid, sizeof g_batch[g_batch_n].bvid, "%s", g_pages[i].bvid);
		snprintf(g_batch[g_batch_n].title, sizeof g_batch[g_batch_n].title, "%s", g_pages[i].part[0] ? g_pages[i].part : g_dt.title);
		g_batch[g_batch_n].cid = g_pages[i].cid;
		g_batch_n++;
	}
	if (g_batch_n <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("全部 P 都已在下载列表中", "All episodes are already queued")); return; }
	snprintf(g_dt_msg, sizeof g_dt_msg, LX("批量下载：准备解析 %d 个 P...", "Batch: resolving %d episodes..."), g_batch_n);
}

/* called once per UI loop so a long multi-P list does not freeze the window */
static int batch_tick(void)
{
	int idx, rc;
	if (g_batch_i >= g_batch_n) return 0;
	idx = g_batch_i++;
	rc = dl_add_one(g_batch[idx].bvid, g_batch[idx].cid, g_batch[idx].title, g_dl_qn);
	if (rc == 0) g_batch_ok++;
	else if (rc == 1) g_batch_dup++;
	else { g_batch_fail++; if (rc == 2) g_batch_i = g_batch_n; }
	if (g_batch_i < g_batch_n) {
		snprintf(g_dt_msg, sizeof g_dt_msg, LX("批量下载：正在解析 %d/%d（已加入 %d）", "Batch: resolving %d/%d (%d queued)"), g_batch_i + 1, g_batch_n, g_batch_ok);
	} else if (g_batch_fail > 0 && g_batch_ok == 0 && g_batch_dup == 0) {
		snprintf(g_dt_msg, sizeof g_dt_msg, LX("批量下载失败：解析了 0 个（见失败任务提示）", "Batch failed: 0 resolved"));
	} else {
		snprintf(g_dt_msg, sizeof g_dt_msg, LX("批量下载完成：加入 %d 个，跳过 %d 个，失败 %d 个", "Batch done: %d queued, %d skipped, %d failed"), g_batch_ok, g_batch_dup, g_batch_fail);
	}
	return 1;
}
#else
static int batch_tick(void) { return 0; }
#endif

#ifdef PLAT_WIN
static void dl_sheet_geom(int *top, int *ph)
{
	*ph = 284;
	if (*ph > FBH - 12) *ph = FBH - 12;
	*top = (FBH - *ph) / 2;
}

static void dl_sheet_chip_rect(int i, int top, int *x, int *y, int *w, int *h)
{
	int gap = 8, cw = (FBW - 56 - 3 * gap) / 4;
	if (cw < 40) cw = 40;
	*x = 28 + i * (cw + gap);
	*y = top + 72;
	*w = cw;
	*h = 36;
}

static void dl_sheet_act_rect(int idx, int top, int *x, int *y, int *w, int *h)
{
	*x = 28;
	*w = FBW - 56;
	*h = idx == 2 ? 36 : 40;
	*y = top + (idx == 0 ? 122 : (idx == 1 ? 170 : 222));
}

static void draw_dl_sheet(void)
{
	int top, ph, i;
	char bb[100];
	dl_sheet_geom(&top, &ph);
	fill(0, 0, FBW, FBH, 0x0e1116);
	fill(16, top, FBW - 32, ph, 0x12181f);
	fill(16, top, FBW - 32, 2, C_ACC);
	text(28, top + 14, LX("下载设置", "Download options"), C_FG, 1);
	text(FBW - 28 - text_w(qn_label(g_dl_qn), 1), top + 14, qn_label(g_dl_qn), C_ACC, 1);
	text(28, top + 46, LX("下载清晰度（独立于播放清晰度）", "Download quality (separate from playback)"), C_DIM, 1);
	for (i = 0; i < 4; i++) {
		int x, y, w, h, on = (DL_Q_LIST[i] == g_dl_qn), tw;
		const char *lb = qn_label(DL_Q_LIST[i]);
		dl_sheet_chip_rect(i, top, &x, &y, &w, &h);
		fill(x, y, w, h, on ? 0x14232b : C_CARD);
		fill(x, y, 3, h, on ? C_ACC : C_SEL);
		tw = text_w(lb, 1);
		text(x + (w - tw) / 2, y + 10, lb, on ? C_ACC : C_FG, 1);
	}
	{
		int x, y, w, h, tw;
		const char *lb = LX("下载当前 P", "Download current P");
		dl_sheet_act_rect(0, top, &x, &y, &w, &h);
		fill(x, y, w, h, C_ACC);
		tw = text_w(lb, 1);
		text(x + (w - tw) / 2, y + 12, lb, 0xffffff, 1);
		dl_sheet_act_rect(1, top, &x, &y, &w, &h);
		if (g_npages > 1) {
			snprintf(bb, sizeof bb, LX("批量下载全部 P（%d）", "Download all %d P"), g_npages);
			fill(x, y, w, h, C_CARD);
		} else {
			snprintf(bb, sizeof bb, "%s", LX("批量下载全部 P（仅多 P 视频）", "Download all P (multi-P only)"));
			fill(x, y, w, h, 0x14181e);
		}
		tw = text_w(bb, 1);
		text(x + (w - tw) / 2, y + 12, bb, g_npages > 1 ? C_FG : C_DIM, 1);
		dl_sheet_act_rect(2, top, &x, &y, &w, &h);
		fill(x, y, w, h, C_SEL);
		lb = LX("取消", "Cancel");
		tw = text_w(lb, 1);
		text(x + (w - tw) / 2, y + 10, lb, C_FG, 1);
	}
}

static int dl_sheet_tap(int sx, int sy)
{
	int top, ph, i, x, y, w, h;
	if (!g_dl_sheet) return 0;
	dl_sheet_geom(&top, &ph);
	for (i = 0; i < 4; i++) {
		dl_sheet_chip_rect(i, top, &x, &y, &w, &h);
		if (sx >= x && sx < x + w && sy >= y && sy < y + h) {
			g_dl_qn = DL_Q_LIST[i];
			lang_save(g_lang);
			return 1;
		}
	}
	dl_sheet_act_rect(0, top, &x, &y, &w, &h);
	if (sx >= x && sx < x + w && sy >= y && sy < y + h) { g_dl_sheet = 0; dl_add_current(); return 1; }
	dl_sheet_act_rect(1, top, &x, &y, &w, &h);
	if (sx >= x && sx < x + w && sy >= y && sy < y + h) {
		if (g_npages > 1) { g_dl_sheet = 0; dl_batch_start(); }
		return 1;
	}
	dl_sheet_act_rect(2, top, &x, &y, &w, &h);
	if (sx >= x && sx < x + w && sy >= y && sy < y + h) { g_dl_sheet = 0; return 1; }
	if (sy < top || sy >= top + ph || sx < 16 || sx >= FBW - 16) g_dl_sheet = 0;
	return 1;
}

static void dl_sheet_open(void)
{
	if (!g_dt.loaded || !g_dt.bvid[0] || g_dt.cid <= 0) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("详情还没加载完", "Details not ready")); return; }
	g_lang_sheet = 0; g_about_sheet = 0;
	g_dl_sheet = 1;
}
#else
static void dl_sheet_open(void) { snprintf(g_dt_msg, sizeof g_dt_msg, "%s", LX("下载管理目前仅 Windows 桌面版支持", "Downloads are Windows-desktop only")); }
#endif

/* ---------------- play ---------------- */

static void diag_add(const char *tag, const char *doc)
{
	int j = (int)strlen(g_play_diag);
	int k = 0;
	if (j) {
		if (j >= (int)sizeof(g_play_diag) - 40) return;
		strncat(g_play_diag, " || ", sizeof(g_play_diag) - strlen(g_play_diag) - 1);
		j = (int)strlen(g_play_diag);
	}
	{
		int r = snprintf(g_play_diag + j, sizeof(g_play_diag) - (size_t)j, "%s:", tag);
		if (r > 0) j += r;
	}
	if (!doc) {
		strncat(g_play_diag, "NULL", sizeof(g_play_diag) - strlen(g_play_diag) - 1);
	} else {
		for (; doc[k] && j < (int)sizeof(g_play_diag) - 8 && k < 150; k++) {
			unsigned char c = (unsigned char)doc[k];
			if (c == '\n' || c == '\r') continue;
			g_play_diag[j++] = (c >= 32 && c <= 126) ? (char)c : '?';
		}
		if (k >= 150) { g_play_diag[j++] = '.'; g_play_diag[j++] = '.'; g_play_diag[j++] = '.'; }
		g_play_diag[j] = 0;
	}
#ifdef PLAT_WIN
	if (!doc && g_http_last_err) {
		char eb[40];
		snprintf(eb, sizeof(eb), "(winerr %d)", g_http_last_err);
		strncat(g_play_diag, eb, sizeof(g_play_diag) - strlen(g_play_diag) - 1);
	}
#endif
}

/* pull the first avc1 video url (+ audio url) out of a playurl json */
static char *parse_play_json(char *play, char **aurl_out)
{
	char *p, *s = NULL, *e = NULL;
	if (aurl_out) *aurl_out = NULL;
	if (!strstr(play, "\"code\":0")) return NULL;
	p = play;
	while ((p = strstr(p, "\"baseUrl\":\"")) != NULL) {
		const char *c;
		s = p + 11; e = s; while (*e && *e != '"') e++;
		c = strstr(e, "\"codecs\":\"");
		{ const char *nb = strstr(e, "\"baseUrl\":\""); if (c && nb && c > nb) c = NULL; }
		if (c) { c += 10; if (strncmp(c, "avc1", 4) == 0) break; }
		p = e;
	}
	if (!s) {
		/* durl flavour: plain mp4/flv urls */
		p = strstr(play, "\"durl\":[");
		if (p) {
			s = strstr(p, "\"url\":\"");
			if (s) { s += 7; e = s; while (*e && *e != '"') e++; }
		}
		if (!s) return NULL;
	}
	{
		char *v = malloc((size_t)(e - s) + 1); memcpy(v, s, (size_t)(e - s)); v[e - s] = 0; unesc(v);
		char *a = NULL, *ap = strstr(play, "\"audio\":[");
		if (ap) { ap = strstr(ap, "\"baseUrl\":\""); if (ap && ap - play < 200000) { const char *ae = ap + 11; while (*ae && *ae != '"') ae++; a = malloc((size_t)(ae - (ap + 11)) + 1); memcpy(a, ap + 11, (size_t)(ae - ap - 11)); a[ae - ap - 11] = 0; unesc(a); } }
		if (aurl_out) *aurl_out = a; else free(a);
		{
			long long aq = jnum(play, "quality", 0);
			if (aq > 0 && aq < 100000) g_ply_actual_qn = (int)aq;
		}
		return v;
	}
}

static char *pgc_play_urls(long long ep_id, const char *bvid, long long cid, char **aurl_out)
{
	if (tv_mode()) return NULL;
	char url[1024], *play, *v;
	int qs[3], i;
	if (aurl_out) *aurl_out = NULL;
	g_play_diag[0] = 0;
	g_ply_actual_qn = 0;
	if (ep_id <= 0) return NULL;
	g_cur_cid = cid;
	qs[0] = g_qn; qs[1] = 32; qs[2] = 16;
	for (i = 0; i < 3; i++) {
		if (i > 0 && qs[i] == qs[0]) continue;
		snprintf(url, sizeof url, "https://api.bilibili.com/pgc/player/web/playurl?ep_id=%lld&bvid=%s&cid=%lld&qn=%d&fnval=1&fnver=0&fourk=1&platform=html5&high_quality=1",
		         ep_id, bvid ? bvid : "", cid, qs[i]);
		play = api_get(url);
		if (play) {
			v = parse_play_json(play, aurl_out);
			if (v) { free(play); g_play_diag[0] = 0; return v; }
			diag_add(i ? "pgc-retry" : "pgc", play);
			free(play);
		} else diag_add(i ? "pgc-retry" : "pgc", NULL);
	}
	return NULL;
}

static char *play_urls(const char *bvid, long long cid_want, char **aurl_out)
{
	char url[1024], params[512], sig[600], rid[33]; char *view, *play, *v; long long cid, wts;
#ifdef PLAT_WIN
	DWORD deadline;
#endif

	if (aurl_out) *aurl_out = NULL;
	g_play_diag[0] = 0;
	g_ply_actual_qn = 0;
#ifdef PLAT_WIN
	deadline = GetTickCount() + 14000;
#define PLAY_ABORT() (g_resolve_cancel || (long)(GetTickCount() - deadline) > 0)
#endif
	if (cid_want > 0) { cid = cid_want; view = NULL; }
	else {
		/* pagelist is the lighter endpoint and is not behind the anti-crawl page */
#ifdef PLAT_WIN
		if (PLAY_ABORT()) { diag_add("cancelled", NULL); return NULL; }
#endif
		snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/pagelist?bvid=%s", bvid);
		view = api_get(url);
#ifdef PLAT_WIN
		if (PLAY_ABORT()) { free(view); diag_add("cancelled", NULL); return NULL; }
#endif
		cid = view ? jnum(view, "cid", 0) : -1;
		if (cid <= 0) {
			if (view) { diag_add("pagelist", view); free(view); }
			view = NULL;
#ifdef PLAT_WIN
			if (PLAY_ABORT()) { diag_add("cancelled", NULL); return NULL; }
#endif
			snprintf(url, sizeof(url), "https://api.bilibili.com/x/web-interface/view?bvid=%s", bvid);
			view = api_get(url);
#ifdef PLAT_WIN
			if (PLAY_ABORT()) { free(view); diag_add("cancelled", NULL); return NULL; }
#endif
			if (!view) { diag_add("view", NULL); return NULL; }
			cid = jnum(view, "cid", 0);
			if (cid <= 0) { diag_add("view", view); free(view); return NULL; }
		}
	}
	g_cur_cid = cid;
	wts = (long)time(NULL);
	{
		char hd[120];
		snprintf(hd, sizeof(hd), "bv=%s cid=%lld wbi=%d b3=%d b4=%d ", bvid, cid, g_wbi[0] ? 1 : 0, (int)strlen(g_b3), (int)strlen(g_b4));
		if (!g_play_diag[0]) snprintf(g_play_diag, sizeof(g_play_diag), "%s", hd);
	}

#ifdef PLAT_WIN
	/* windows first: platform=html5 gives one progressive mp4 (durl) instead of
	   fragmented-mp4 dash; old MF MPEG4 source can open progressive mp4 but
	   stalls on fMP4 (observed: app hangs on MFCreateSourceReaderFromURL) */
	if (PLAY_ABORT()) { free(view); diag_add("cancelled", NULL); return NULL; }
	snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&qn=%d&fnval=16&fnver=0&fourk=1&platform=html5&high_quality=1", bvid, cid, g_qn);
	play = api_get(url); free(view); view = NULL;
	if (PLAY_ABORT()) { if (play) free(play); diag_add("cancelled", NULL); return NULL; }
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add("html5-first", play);
		free(play);
	} else diag_add("html5-first", NULL);
	if (PLAY_ABORT()) { diag_add("cancelled", NULL); return NULL; }
	/* prefer another muxed mp4/flv (durl contains audio) before DASH fallbacks */
	snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&qn=%d&fnval=1&fnver=0&fourk=1", bvid, cid, g_qn);
	play = api_get_ua(url, UA_D);
	if (PLAY_ABORT()) { if (play) free(play); diag_add("cancelled", NULL); return NULL; }
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add("fnval1-first", play);
		free(play);
	} else diag_add("fnval1-first", NULL);
#endif

	/* 1: wbi signed call (normal) */
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { free(view); diag_add("cancelled", NULL); return NULL; }
#endif
	snprintf(params, sizeof(params), "bvid=%s&cid=%lld&fnval=16&fnver=0&fourk=1&qn=%d&wts=%lld", bvid, cid, g_qn, wts);
	snprintf(sig, sizeof(sig), "%s%s", params, g_wbi); md5hex(sig, rid);
	snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/wbi/playurl?%s&w_rid=%s", params, rid);
	play = api_get(url); free(view); view = NULL;
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { if (play) free(play); diag_add("cancelled", NULL); return NULL; }
#endif
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add(g_wbi[0] ? "wbi" : "wbi-nokey", play);
		free(play);
	} else diag_add("wbi", NULL);

	/* 2: unsigned legacy endpoint, android UA */
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { diag_add("cancelled", NULL); return NULL; }
#endif
	snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&fnval=16&fnver=0&fourk=1&qn=%d", bvid, cid, g_qn);
	play = api_get(url);
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { if (play) free(play); diag_add("cancelled", NULL); return NULL; }
#endif
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add("plain", play);
		free(play);
	} else diag_add("plain", NULL);

	/* 3: same, but PC chrome UA */
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { diag_add("cancelled", NULL); return NULL; }
#endif
	play = api_get_ua(url, UA_D);
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { if (play) free(play); diag_add("cancelled", NULL); return NULL; }
#endif
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add("plain-pc", play);
		free(play);
	} else diag_add("plain-pc", NULL);

#ifndef PLAT_WIN
	/* 4: html5 flavour -> durl mp4 (already tried first on windows) */
	snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&qn=%d&fnval=16&platform=html5&high_quality=1", bvid, cid, g_qn);
	play = api_get(url);
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add("html5", play);
		free(play);
	} else diag_add("html5", NULL);
#endif

	/* 5: old fnval=1 (flv/mp4 durl), PC UA */
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { diag_add("cancelled", NULL); return NULL; }
#endif
	snprintf(url, sizeof(url), "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&qn=16&fnval=1&fnver=0&fourk=1", bvid, cid);
	play = api_get_ua(url, UA_D);
#ifdef PLAT_WIN
	if (PLAY_ABORT()) { if (play) free(play); diag_add("cancelled", NULL); return NULL; }
#endif
	if (play) {
		v = parse_play_json(play, aurl_out);
		if (v) { free(play); g_play_diag[0] = 0; return v; }
		diag_add("fnval1-pc", play);
		free(play);
	} else diag_add("fnval1-pc", NULL);
	return NULL;
#ifdef PLAT_WIN
#undef PLAY_ABORT
#endif
}

#ifdef PLAT_WIN
typedef struct { char bvid[32]; long long cid, ep_id; int is_pgc; char *url, *aurl; volatile LONG done; } PlayUrlJob;
static DWORD WINAPI play_urls_thread(LPVOID pv)
{
	PlayUrlJob *j = (PlayUrlJob *)pv;
	j->url = j->is_pgc ? pgc_play_urls(j->ep_id, j->bvid, j->cid, &j->aurl) : play_urls(j->bvid, j->cid, &j->aurl);
	InterlockedExchange(&j->done, 1);
	return 0;
}
/* resolve on a worker so the window keeps painting/pumping; ESC cancels */
static char *play_urls_ui(const char *bvid, long long cid, char **aurl_out)
{
	PlayUrlJob j;
	HANDLE h;
	MSG msg;
	int oldblock;
	memset(&j, 0, sizeof j);
	snprintf(j.bvid, sizeof j.bvid, "%s", bvid);
	j.cid = cid;
	g_resolve_cancel = 0;
	g_resolving = 1;
	h = CreateThread(NULL, 0, play_urls_thread, &j, 0, NULL);
	if (!h) { g_resolving = 0; g_resolve_cancel = 0; return play_urls(bvid, cid, aurl_out); }
	oldblock = g_net_block;
	g_net_block = 1;
	while (!InterlockedCompareExchange(&j.done, 0, 0)) {
		while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
		if (g_quit) g_resolve_cancel = 1;
		Sleep(15);
	}
	g_net_block = oldblock;
	WaitForSingleObject(h, 200);
	CloseHandle(h);
	g_resolving = 0;
	if (g_resolve_cancel) {
		if (j.url) free(j.url);
		if (j.aurl) free(j.aurl);
		if (aurl_out) *aurl_out = NULL;
		return NULL;
	}
	if (aurl_out) *aurl_out = j.aurl;
	return j.url;
}
static char *pgc_play_urls_ui(long long ep_id, const char *bvid, long long cid, char **aurl_out)
{
	PlayUrlJob j;
	HANDLE h;
	MSG msg;
	int oldblock;
	memset(&j, 0, sizeof j);
	snprintf(j.bvid, sizeof j.bvid, "%s", bvid ? bvid : "");
	j.cid = cid; j.ep_id = ep_id; j.is_pgc = 1;
	g_resolve_cancel = 0; g_resolving = 1;
	h = CreateThread(NULL, 0, play_urls_thread, &j, 0, NULL);
	if (!h) { g_resolving = 0; g_resolve_cancel = 0; return pgc_play_urls(ep_id, bvid, cid, aurl_out); }
	oldblock = g_net_block; g_net_block = 1;
	while (!InterlockedCompareExchange(&j.done, 0, 0)) {
		while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
		if (g_quit) g_resolve_cancel = 1;
		Sleep(15);
	}
	g_net_block = oldblock;
	WaitForSingleObject(h, 200);
	CloseHandle(h);
	g_resolving = 0;
	if (g_resolve_cancel) { if (j.url) free(j.url); if (j.aurl) free(j.aurl); if (aurl_out) *aurl_out = NULL; return NULL; }
	if (aurl_out) *aurl_out = j.aurl;
	return j.url;
}
#endif

/* ---------------- ui state ---------------- */
static int scroll_y;
static int kb_row = -1, kb_col = -1;
static unsigned g_hi_sur;
static void q_put_utf16(unsigned c)
{
	char b[4]; int n, i;
	if (c >= 0xD800 && c <= 0xDBFF) { g_hi_sur = c; return; }
	if (c >= 0xDC00 && c <= 0xDFFF && g_hi_sur) { c = 0x10000u + ((g_hi_sur - 0xD800u) << 10) + (c - 0xDC00u); g_hi_sur = 0; }
	if (c < 0x80) { b[0] = (char)c; n = 1; }
	else if (c < 0x800) { b[0] = (char)(0xC0 | (c >> 6)); b[1] = (char)(0x80 | (c & 63)); n = 2; }
	else if (c < 0x10000) { b[0] = (char)(0xE0 | (c >> 12)); b[1] = (char)(0x80 | ((c >> 6) & 63)); b[2] = (char)(0x80 | (c & 63)); n = 3; }
	else { b[0] = (char)(0xF0 | (c >> 18)); b[1] = (char)(0x80 | ((c >> 12) & 63)); b[2] = (char)(0x80 | ((c >> 6) & 63)); b[3] = (char)(0x80 | (c & 63)); n = 4; }
	if (qlen + n > 60) return;
	for (i = 0; i < n; i++) query[qlen++] = b[i];
	query[qlen] = 0;
}
static void q_back(void)
{
	g_hi_sur = 0;
	while (qlen > 0) { qlen--; if (((unsigned char)query[qlen] & 0xC0) != 0x80) break; }
	query[qlen] = 0;
}

#define TOPH 92
#define ROWH (THH + 34)

static void draw_bottom_nav(int active)
{
	int en = g_lang >= 3, hw = FBW / 2, i;
	const char *labs[2];
	labs[0] = LX("首页", "Home");
	labs[1] = LX("我的", "Me");
	fill(0, FBH - BOTH, FBW, BOTH, C_TOP);
	fill(0, FBH - BOTH, FBW, 1, C_SEL);
	for (i = 0; i < 2; i++) {
		int x = i * hw, tw = text_w(labs[i], 2);
		if (i == active) fill(x, FBH - BOTH, hw, 3, C_ACC);
		text(x + (hw - tw) / 2, FBH - BOTH + (BOTH - 20) / 2, labs[i], i == active ? C_ACC : C_DIM, 2);
	}
}
#define SET_W 92   /* settings button box */
#define MINE_W 48
static int settings_x(void) { return FBW - SET_W - 6; }
static int mine_x(void) { return settings_x() - MINE_W - 4; }

/* 2px ring + handle, no icon font involved */
static void draw_lens(int cx, int cy)
{
	int dx, dy;
	for (dy = -8; dy <= 8; dy++)
		for (dx = -8; dx <= 8; dx++) {
			int d2 = dx * dx + dy * dy;
			if (d2 <= 56 && d2 >= 30) { px(cx + dx, cy + dy, C_FG); }
		}
	for (dx = 0; dx < 7; dx++) {
		px(cx + 6 + dx, cy + 6 + dx, C_FG);
		px(cx + 7 + dx, cy + 6 + dx, C_FG);
		px(cx + 6 + dx, cy + 7 + dx, C_FG);
	}
}

static void draw_header(void)
{
	fill(0, 0, FBW, TOPH, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, TOPH - 1, FBW, 1, C_SEL);
	if (state == ST_LIST && (g_page_mode == 7 || g_page_mode == 8 || g_page_mode == 9)) text(18, 14, "<", C_FG, 2);
	else draw_lens(24, 22);
	if (query[0] && !g_ed_ok && g_page_mode != 7 && g_page_mode != 8 && g_page_mode != 9) {
		int i;
		char cut[22];
		for (i = 0; i < 20 && query[i]; i++) { cut[i] = query[i]; cut[i + 1] = 0; }
		text(46, 10, cut, C_FG, 1);
	}
	{
		char st[160], num[24];
		int home = (state == ST_LIST && !query[0] && (g_page_mode == 0 || g_page_mode == 2 || g_page_mode == 3 || g_page_mode == 4 || g_page_mode == 5));
		snprintf(num, sizeof(num), "%d", nitems);
		{
			char fmt[64]; int k = 0, j = 0; const char *f = TR(S_ITEMS);
			for (; f[k] && j < 60; k++) {
				if (f[k] == '%' && f[k + 1] == 'd') { int q; for (q = 0; num[q] && j < 60; q++) fmt[j++] = num[q]; k++; }
				else fmt[j++] = f[k];
			}
			fmt[j] = 0;
			if (home) snprintf(st, sizeof(st), "%s", fmt);
			else snprintf(st, sizeof(st), "%s  %s", page_title, fmt);
		}
		if (home) {
			const char *lb[7]; int ti; int act[7]; int nt = 7;
			lb[0] = LX("推荐", "For you"); lb[1] = LX("热门", "Hot"); lb[2] = LX("排行", "Rank");
			lb[3] = LX("直播", "Live"); lb[4] = LX("分区", "Zones"); lb[5] = LX("番剧", "Anime"); lb[6] = LX("专栏", "Articles");
			act[0] = (g_page_mode == 2); act[1] = (g_page_mode == 0); act[2] = (g_page_mode == 5);
			act[3] = (g_page_mode == 3 || g_page_mode == 4); act[4] = 0; act[5] = 0; act[6] = 0;
			if (tv_mode()) { lb[5] = LX("专栏", "Articles"); nt = 6; }
			for (ti = 0; ti < nt; ti++) {
				int tx = 6 + ti * 44;
				fill(tx, 46, 40, 34, act[ti] ? C_ACC : C_CARD);
				text(tx + (40 - text_w(lb[ti], 1)) / 2, 55, lb[ti], act[ti] ? 0xffffff : C_FG, 1);
			}
			text(FBW - 8 - text_w(st, 1), 55, st, C_DIM, 1);
		} else {
			text(14, 55, st, C_DIM, 1);
		}
	}
}

/* ---- list layer: item rows are painted once into an offscreen strip, then
 * scrolling is just a memcpy per visible row. redraw-all-every-frame is what
 * made dragging stutter on a phone. ---- */
static unsigned char *LAY;
static int LAY_H, LAY_LN, LAY_N;
static int lay_valid;

static void lay_invalidate(void) { lay_valid = 0; }

static void draw_item(Item *it, int ry)
{
	int sx, sy;
	fill(8, ry + 4, FBW - 16, ROWH - 8, C_CARD);
	if (it->th) {
		for (sy = 0; sy < THH; sy++) {
			unsigned *d = (unsigned *)(FB + (size_t)(ry + 8 + sy) * FBLN) + 14;
			const unsigned char *q = it->th + (size_t)sy * THW * 4;
			for (sx = 0; sx < THW; sx++)
				d[sx] = (unsigned)q[sx * 4] | ((unsigned)q[sx * 4 + 1] << 8) | ((unsigned)q[sx * 4 + 2] << 16) | 0xff000000u;
		}
	} else fill(14, ry + 8, THW, THH, C_SEL);
	if (it->dur[0]) {
		int dw = (int)strlen(it->dur) * 8;
		int bx = 14 + THW - dw - 6, by = ry + 8 + THH - 18;
		fill(bx, by, dw + 6, 16, 0x000000);
		text(bx + 3, by, it->dur, 0xffffff, 1);
	}
	text_wrap(14 + THW + 10, ry + 8, FBW - (THW + 14 + 10) - 8, it->title, C_FG, 1, 2);
	text(14 + THW + 10, ry + 44, it->owner, C_DIM, 1);
}

static void lay_build(void)
{
	int i, need;
	unsigned char *save_fb = FB;
	int save_w = FBW, save_h = FBH, save_ln = FBLN;

	if (!nitems) { lay_valid = 0; return; }
	need = nitems * ROWH;
	if (need < FBH) need = FBH;
	if (!LAY || LAY_H < need) {
		unsigned char *n = realloc(LAY, (size_t)need * FBW * 4);
		if (!n) return;
		LAY = n; LAY_H = need;
	}
	set_surface(LAY, FBW, need);
	FBLN = FBW * 4; LAY_LN = FBLN;
	fill(0, 0, FBW, need, C_BG);
	for (i = 0; i < nitems; i++) draw_item(&items[i], i * ROWH);
	FB = save_fb; FBW = save_w; FBH = save_h; FBLN = save_ln;
	LAY_N = nitems;
	lay_valid = 1;
}

static void draw_list(void)
{
	int y;
	draw_header();
	if (!nitems) { fill(0, TOPH, FBW, FBH - TOPH, C_BG); text(20, TOPH + 40, TR(S_LOADING), C_DIM, 2); return; }
	if (!lay_valid || LAY_N != nitems) lay_build();
	if (!lay_valid) { fill(0, TOPH, FBW, FBH - TOPH, C_BG); return; }
	for (y = TOPH; y < FBH; y++) {
		unsigned *d = (unsigned *)(FB + (size_t)y * FBLN);
		int sy = scroll_y + (y - TOPH);
		if (sy < 0 || sy >= LAY_H) { fill(0, y, FBW, 1, C_BG); continue; }
		memcpy(d, LAY + (size_t)sy * LAY_LN, (size_t)FBW * 4);
	}
	{
		int fy = TOPH + nitems * ROWH - scroll_y;
		if (fy < FBH - BOTH - 8) {
			const char *s = g_loading_more ? (LX("加载中...", "Loading...")) : (g_no_more ? (LX("-- 没有更多了 --", "-- no more --")) : (LX("上滑加载更多", "Scroll for more")));
			char cut[48];
			utf8_snip(s, cut, 40);
			text((FBW - text_w(cut, 1)) / 2, fy + 18, cut, g_loading_more ? C_ACC : C_DIM, 1);
		}
	}
}

/* ---------------- keyboard ---------------- */
static const char *KROWS[5] = { "1234567890", "qwertyuiop", "asdfghjkl_", "zxcvbnm.,!", "          " };
static int KH, KY;

static void kbd_layout(void)
{
	KH = (FBH - 64) / 5; if (KH > 88) KH = 88; if (KH < 40) KH = 40;
	KY = FBH - KH * 5;
}

static void kbd_geom(int *base, int *kw)
{
	int k = FBW / 10;
	if (k > 60) k = 60;
	*kw = k; *base = (FBW - 10 * k) / 2;
}

#define MAXSH 12
static char g_shist[MAXSH][64];
static int g_shist_n, g_shist_loaded;

static void shist_path(char *out, size_t n)
{
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA"); char base[400];
	if (ad && *ad) snprintf(base, sizeof base, "%s\\the-damn-small-bili", ad);
	else snprintf(base, sizeof base, "dmsbili_data");
	CreateDirectoryA(base, NULL);
	snprintf(out, n, "%s\\search.tsv", base);
#elif defined(PLAT_ANDROID)
	snprintf(out, n, "search.tsv");
#else
	const char *h = getenv("HOME");
	if (h && *h) snprintf(out, n, "%s/.cache/dmsbili/search.tsv", h);
	else snprintf(out, n, "search.tsv");
#endif
}

static void shist_load(void)
{
	char path[520], line[128]; FILE *f;
	if (g_shist_loaded) return;
	g_shist_loaded = 1; g_shist_n = 0;
	shist_path(path, sizeof path);
	f = fopen(path, "rb");
	if (!f) return;
	while (g_shist_n < MAXSH && fgets(line, sizeof line, f)) {
		int l = (int)strlen(line);
		while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == '\t')) line[--l] = 0;
		if (!line[0]) continue;
		snprintf(g_shist[g_shist_n++], sizeof g_shist[0], "%s", line);
	}
	fclose(f);
}

static void shist_save(void)
{
	char path[520]; FILE *f; int i;
	shist_path(path, sizeof path);
	f = fopen(path, "wb");
	if (!f) return;
	for (i = 0; i < g_shist_n; i++) fprintf(f, "%s\n", g_shist[i]);
	fclose(f);
}

static void shist_add(const char *q)
{
	int i, k;
	if (!q || !q[0]) return;
	shist_load();
	for (i = 0; i < g_shist_n; i++) if (!strcmp(g_shist[i], q)) {
		for (k = i; k > 0; k--) memcpy(g_shist[k], g_shist[k - 1], sizeof g_shist[0]);
		break;
	}
	if (i >= g_shist_n) {
		if (g_shist_n < MAXSH) g_shist_n++;
		for (k = g_shist_n - 1; k > 0; k--) memcpy(g_shist[k], g_shist[k - 1], sizeof g_shist[0]);
	}
	snprintf(g_shist[0], sizeof g_shist[0], "%s", q);
	shist_save();
}

static void shist_clear(void)
{
	g_shist_n = 0; g_shist_loaded = 1; shist_save();
}

static void draw_kbd(void)
{
	int r, i, x, y, base, kw, tw;
	kbd_geom(&base, &kw);
	draw_header();
	fill(0, 64, FBW, FBH - 64, C_BG);
	{
		char l1[80];
		if (!g_ed_ok) { snprintf(l1, sizeof(l1), "%s", query[0] ? query : ""); text(10, 74, l1, C_FG, 2); }
		fill(10, 74 + 36, FBW - 20, 2, C_ACC);
	}
	shist_load();
	if (g_shist_n > 0) {
		int k, maxr = (KY - 132) / 44; if (maxr > 4) maxr = 4; if (maxr < 0) maxr = 0;
		text(14, 116, LX("最近搜索", "Recent searches"), C_DIM, 1);
		for (k = 0; k < g_shist_n && k < maxr; k++) {
			int ry = 136 + k * 44;
			char cut[40];
			utf8_snip(g_shist[k], cut, 32);
			fill(12, ry, FBW - 24, 38, C_CARD);
			text(22, ry + 11, cut, C_FG, 1);
			text(FBW - 30, ry + 11, ">", C_DIM, 1);
		}
	}
	for (r = 0; r < 4; r++) for (i = 0; i < 10; i++) {
		char lab[3] = { KROWS[r][i], 0 };
		x = base + i * kw; y = KY + r * KH;
		fill(x + 2, y + 2, kw - 4, KH - 4, (r == kb_row && i == kb_col) ? C_KEYDN : C_KEY);
		if (lab[0] == '_') lab[0] = '<';
		tw = text_w(lab, 1);
		text(x + (kw - tw) / 2, y + KH / 2 - 8, lab, C_FG, 1);
	}
	/* bottom row: space / backspace / search */
	y = KY + 4 * KH;
	fill(base + 2, y + 2, 5 * kw - 4, KH - 4, (kb_row == 4 && kb_col == 0) ? C_KEYDN : C_KEY);
	tw = text_w("space", 1);
	text(base + (5 * kw - tw) / 2, y + KH / 2 - 8, "space", C_FG, 1);
	fill(base + 5 * kw + 2, y + 2, kw - 4, KH - 4, (kb_row == 4 && kb_col == 5) ? C_KEYDN : C_KEY);
	tw = text_w("DEL", 1);
	text(base + 5 * kw + (kw - tw) / 2, y + KH / 2 - 8, "DEL", C_FG, 1);
	fill(base + 6 * kw + 2, y + 2, 4 * kw - 4, KH - 4, C_ACC);
	tw = text_w("SEARCH", 1);
	text(base + 6 * kw + (4 * kw - tw) / 2, y + KH / 2 - 8, "SEARCH", 0xffffff, 1);
}

/* ---------------- input (evdev: linux fbdev only) ---------------- */
#if !defined(PLAT_WIN) && !defined(PLAT_ANDROID)
static int in_fd = -1, ax_min, ax_max = 1, ay_min, ay_max = 1;
static int rx, ry_, touching, press_x, press_y;

static int in_try(int fd)
{
	unsigned long bits[8] = { 0 }; struct input_absinfo ai;
	if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(bits)), bits) < 0) return -1;
#define BIT(x) (bits[(x) / (8 * sizeof(long))] & (1UL << ((x) % (8 * sizeof(long)))))
	if (BIT(ABS_MT_POSITION_X) || BIT(ABS_X)) {
		ioctl(fd, EVIOCGABS(ABS_X), &ai); ax_min = ai.minimum ? ai.minimum : 0; ax_max = ai.maximum ? ai.maximum : 1;
		ioctl(fd, EVIOCGABS(ABS_Y), &ai); ay_min = ai.minimum ? ai.minimum : 0; ay_max = ai.maximum ? ai.maximum : 1;
		return 0;
	}
	return -1;
#undef BIT
}

static int in_open(void)
{
	char p[64]; int i, fd;
	for (i = 0; i < 32; i++) { snprintf(p, sizeof(p), "/dev/input/event%d", i); fd = open(p, O_RDONLY | O_NONBLOCK); if (fd < 0) continue; if (in_try(fd) == 0) { fprintf(stderr, "touch %s %d-%d/%d-%d\n", p, ax_min, ax_max, ay_min, ay_max); return fd; } close(fd); }
	return -1;
}

static void to_screen(int *sx, int *sy)
{ *sx = (rx - ax_min) * FBW / (ax_max - ax_min); *sy = (ry_ - ay_min) * FBH / (ay_max - ay_min); }
#endif /* PLAT_WIN: evdev part ends here */

/* returns: item index tapped, or -1 */
int ui_main(void);

static void scroll_limit(void)
{
	int h = nitems * ROWH - (FBH - TOPH - BOTH);
	if (scroll_y > h) scroll_y = h;
	if (scroll_y < 0) scroll_y = 0;
}

/* ---------------- actions ---------------- */
static void do_search(void)
{
	char url[1280], *d;
	if (!query[0]) return;
	if (g_page_mode == 3 || g_page_mode == 4) { do_live_search(); return; }
	shist_add(query);
	g_page_mode = 1; g_page_no = 1; g_no_more = 0; g_loading_more = 0;
	/* simple urlencode into enc */
	{
		char enc[700]; int o = 0; const char *s = query;
		while (*s && o < 690) {
			unsigned char c = (unsigned char)*s;
			if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') enc[o++] = (char)c;
			else { unsigned char hi = c >> 4, lo = c & 15; enc[o++] = '%'; enc[o++] = (char)(hi < 10 ? '0' + hi : 'A' + hi - 10); enc[o++] = (char)(lo < 10 ? '0' + lo : 'A' + lo - 10); }
			s++;
		}
		enc[o] = 0;
		{
			char params[1024], sig[1100], rid[33]; long wts = (long)time(NULL);
			snprintf(params, sizeof(params), "keyword=%s&page=1&search_type=video&wts=%ld", enc, wts);
			snprintf(sig, sizeof(sig), "%s%s", params, g_wbi); md5hex(sig, rid);
			snprintf(url, sizeof(url), "https://api.bilibili.com/x/web-interface/wbi/search/type?%s&w_rid=%s", params, rid);
		}
	}
	show_loading("searching...");
	d = api_get(url);
	if (d && strstr(d, "v_voucher") && !strstr(d, "\"result\":")) {
		/* risk control hiccup: retry once without buvid cookies */
#ifdef PLAT_WIN
		size_t dn = 0; unsigned char *b2 = win_http(url, "Referer: https://www.bilibili.com/\r\n", &dn);
		if (b2) { free(d); d = (char *)b2; }
#elif defined(PLAT_ANDROID)
		{
			size_t dn = 0; unsigned char *b2 = j_http(url, "Referer: https://www.bilibili.com/\r\n", &dn);
			if (b2) { free(d); d = (char *)b2; }
		}
#else
		free(d);
		d = sh(CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e '%s' '%s' 2>/dev/null", UA_M, REF, url);
#endif
	}
	if (d && d[0]) {
		const char *p; char tmp[64];
		p = strstr(d, "\"result\":[");
		snprintf(page_title, sizeof(page_title), "search:%.30s", query);
		list_load(p ? p : d);
		snprintf(tmp, sizeof(tmp), "search");
		(void)tmp;
		scroll_y = 0;
		thumbs_begin();
		free(d);
	}
	state = ST_LIST;
}

static void show_loading(const char *msg)
{
	state = ST_LOADING;
	fill(0, 0, FBW, FBH, C_BG);
	text(20, FBH / 2, msg, C_DIM, 2);
	bak_present();
}

static void do_recommend(void)
{
	char url[1100], *d;
	scroll_y = 0;
	g_page_mode = 2; g_page_no = 1; g_no_more = 0; g_loading_more = 0;
	g_rec_idx = 1;
	show_loading("loading for you...");
	snprintf(page_title, sizeof(page_title), "%s", LX("推荐", "For you"));
	rec_feed_url(g_rec_idx, url, sizeof url);
	d = api_get(url);
	if (d && d[0] && jnum(d, "code", 0) == 0) { list_load(d); thumbs_begin(); }
	else if (d && d[0]) { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); }
	free(d);
	state = ST_LIST;
}

static void do_popular(void)
{
	char *d;
	scroll_y = 0;
	g_page_mode = 0; g_page_no = 1; g_no_more = 0; g_loading_more = 0;
	show_loading("loading popular...");
	snprintf(page_title, sizeof(page_title), "%s", LX("热门", "Hot"));
	d = api_get("https://api.bilibili.com/x/web-interface/popular?ps=16&pn=1");
	if (d && d[0]) { list_load(d); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); }
	free(d);
	state = ST_LIST;
}

static void do_ranking(void)
{
	char *d;
	scroll_y = 0;
	g_page_mode = 5; g_page_no = 1; g_no_more = 1; g_loading_more = 0;
	show_loading("loading ranking...");
	snprintf(page_title, sizeof(page_title), "%s", LX("全站排行榜", "All-site ranking"));
	d = api_get("https://api.bilibili.com/x/web-interface/ranking/v2?rid=0&type=all");
	if (d && d[0] && strstr(d, "\"list\":[")) { list_load(d); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); }
	free(d);
	state = ST_LIST;
}

static void do_related(const char *bvid)
{
	char url[320], *d;
	if (!bvid || !bvid[0]) return;
	scroll_y = 0;
	g_page_mode = 7; g_page_no = 1; g_no_more = 1; g_loading_more = 0;
	show_loading("loading related...");
	snprintf(page_title, sizeof(page_title), "%s", LX("相关推荐", "Related"));
	snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/archive/related?bvid=%s", bvid);
	d = api_get(url);
	if (d && d[0] && strstr(d, "\"data\":[")) { list_load(d); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); }
	free(d);
	state = ST_LIST;
}

typedef struct { int rid; const char *zh, *en; } RegEnt;
static const RegEnt g_regs[] = {
	{ 1,   "动画", "Anime" },
	{ 3,   "音乐", "Music" },
	{ 4,   "游戏", "Gaming" },
	{ 36,  "知识", "Knowledge" },
	{ 188, "科技", "Tech" },
	{ 160, "生活", "Life" },
	{ 181, "影视", "Film & TV" },
	{ 5,   "娱乐", "Entertainment" },
	{ 129, "舞蹈", "Dance" },
	{ 211, "美食", "Food" },
	{ 223, "汽车", "Cars" },
	{ 155, "时尚", "Fashion" },
	{ 234, "运动", "Sports" },
	{ 177, "纪录片", "Documentary" },
	{ 23,  "电影", "Movies" }
};
#define NREG ((int)(sizeof g_regs / sizeof g_regs[0]))

static int reg_allowed(int i)
{
	if (!tv_mode()) return 1;
	if (i < 0 || i >= NREG) return 0;
	return !(g_regs[i].rid == 181 || g_regs[i].rid == 177 || g_regs[i].rid == 23);
}
static int reg_at(int vi)
{
	int i, n = 0;
	for (i = 0; i < NREG; i++) {
		if (!reg_allowed(i)) continue;
		if (n == vi) return i;
		n++;
	}
	return -1;
}

static void reg_open(void)
{
	state = ST_REGION;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
}

static void do_region(int rid, const char *name)
{
	char url[260], *d;
	if (tv_mode() && (rid == 181 || rid == 177 || rid == 23)) { tv_block_notice(); return; }
	scroll_y = 0;
	g_page_mode = 8; g_page_no = 1; g_no_more = 1; g_loading_more = 0;
	show_loading("loading zone...");
	if (name && name[0]) snprintf(page_title, sizeof(page_title), "%s", name);
	else snprintf(page_title, sizeof(page_title), "%s", LX("分区", "Zone"));
	snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/ranking/v2?rid=%d&type=all", rid);
	d = api_get(url);
	if (d && d[0] && strstr(d, "\"list\":[")) { list_load(d); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); }
	free(d);
	state = ST_LIST;
}

/* ---------------- PGC (bangumi / movie / documentary) ---------------- */
#define MAXPEP 80
typedef struct { long long ep_id, cid, durms; char bvid[16], title[80], long_title[160]; } PgcEp;
static PgcEp g_peps[MAXPEP];
static int g_pep_n, g_pep_scroll, g_pep_totalH;
static long long g_pgc_sid;
static char g_pgc_title[160], g_pgc_desc[600], g_pgc_msg[120];
static int g_pgc_type;

static const struct { int st; const char *zh, *en; } g_pgc_cats[5] = {
	{ 1, "番剧", "Anime" },
	{ 2, "电影", "Movies" },
	{ 3, "纪录片", "Docs" },
	{ 4, "国创", "Chinese Animation" },
	{ 5, "电视剧", "TV Series" }
};

static int pgc_list_load(const char *json)
{
	const char *p, *q;
	nitems = 0;
	g_no_more = 1;
	if (!json) { lay_invalidate(); return 0; }
	p = strstr(json, "\"list\":[");
	if (!p) { lay_invalidate(); return 0; }
	q = strchr(p, '[') + 1;
	while (*q && nitems < MAXI) {
		const char *st, *en; int n; char *buf, *t;
		long long sid;
		while (*q && *q != '{' && *q != ']') q++;
		if (*q != '{') break;
		st = q; en = json_obj_end(st); n = (int)(en - st);
		buf = malloc((size_t)n + 1);
		if (!buf) break;
		memcpy(buf, st, (size_t)n); buf[n] = 0;
		sid = jnum(buf, "season_id", 0);
		t = jstr(buf, "title", 0);
		if (sid > 0 && t && t[0]) {
			int k, dup = 0;
			for (k = 0; k < nitems; k++) if (items[k].season_id == sid) { dup = 1; break; }
			if (!dup) {
				Item *it = &items[nitems++];
				char *cv = jstr(buf, "cover", 0), *ix = jstr(buf, "index_show", 0), *sub = jstr(buf, "subTitle", 0), *scs = jstr(buf, "score", 0);
				double sc = (scs && scs[0]) ? atof(scs) : 0.0;
				memset(it, 0, sizeof *it);
				it->is_pgc = 1; it->season_id = sid;
				strip_html(t);
				snprintf(it->title, sizeof it->title, "%s", t);
				if (cv) snprintf(it->pic, sizeof it->pic, "%s", cv);
				if (ix && ix[0]) snprintf(it->dur, sizeof it->dur, "%s", ix);
				if (sub && sub[0]) {
					if (sc > 0) snprintf(it->owner, sizeof it->owner, "%.1f  %s", sc > 10.0 ? sc / 10.0 : sc, sub);
					else snprintf(it->owner, sizeof it->owner, "%s", sub);
				}
				else if (sc > 0) snprintf(it->owner, sizeof it->owner, "%.1f", sc > 10.0 ? sc / 10.0 : sc);
				else snprintf(it->owner, sizeof it->owner, "%s", LX("番剧", "PGC"));
				free(cv); free(ix); free(sub); free(scs);
			}
		}
		free(t); free(buf);
		q = (char *)en;
		while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r') q++;
		if (*q == ']') break;
	}
	lay_invalidate();
#ifdef PLAT_WIN
	g_th_gen++; thumb_async_kick();
#endif
	return nitems;
}

static void pgc_open_home(void)
{
	if (tv_mode()) { tv_block_notice(); return; }
	state = ST_PGC_HOME;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
}

static void do_pgc_list(int stype, const char *name)
{
	char url[320], *d;
	if (tv_mode()) { tv_block_notice(); return; }
	scroll_y = 0;
	g_page_mode = 9; g_page_no = 1; g_no_more = 1; g_loading_more = 0; g_pgc_type = stype;
	show_loading("loading pgc...");
	snprintf(page_title, sizeof page_title, "%s", name && name[0] ? name : "PGC");
	snprintf(url, sizeof url, "https://api.bilibili.com/pgc/season/index/result?season_type=%d&page=1&pagesize=24&sort=3&type=1&st=1", stype);
	d = api_get(url);
	if (d && d[0] && strstr(d, "\"list\":[")) { pgc_list_load(d); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof page_title, "%s", TR(S_NONET)); }
	free(d);
	state = ST_LIST;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
}

static void pgc_parse_ep(const char *ob)
{
	long long ep = jnum(ob, "ep_id", 0), cid = jnum(ob, "cid", 0), dur = jnum(ob, "duration", 0);
	char *b = jstr(ob, "bvid", 0), *t = jstr(ob, "title", 0), *lt = jstr(ob, "long_title", 0);
	if (ep > 0 && g_pep_n < MAXPEP) {
		PgcEp *pe = &g_peps[g_pep_n];
		memset(pe, 0, sizeof *pe);
		pe->ep_id = ep; pe->cid = cid; pe->durms = dur;
		if (b) snprintf(pe->bvid, sizeof pe->bvid, "%s", b);
		if (t) snprintf(pe->title, sizeof pe->title, "%s", t);
		if (lt) snprintf(pe->long_title, sizeof pe->long_title, "%s", lt);
		g_pep_n++;
	}
	free(b); free(t); free(lt);
}

static void pgc_open_season(long long sid)
{
	char url[220], *js = NULL, *buf = NULL, *rp, *t;
	if (tv_mode()) { tv_block_notice(); return; }
	const char *st, *en;
	g_pgc_sid = sid;
	g_pgc_title[0] = 0; g_pgc_desc[0] = 0; g_pgc_msg[0] = 0;
	g_pep_n = 0; g_pep_scroll = 0; g_pep_totalH = 0;
	show_loading("loading season...");
	snprintf(url, sizeof url, "https://api.bilibili.com/pgc/view/web/season?season_id=%lld", sid);
	js = api_get(url);
	if (!js) { snprintf(g_pgc_msg, sizeof g_pgc_msg, "%s", LX("网络错误", "Network error")); state = ST_PGC_DETAIL; return; }
	rp = strstr(js, "\"result\":{");
	if (!rp) { snprintf(g_pgc_msg, sizeof g_pgc_msg, "%s", LX("番剧信息加载失败", "Failed to load season")); free(js); state = ST_PGC_DETAIL; return; }
	st = strchr(rp, '{'); en = json_obj_end(st);
	if (en > st) {
		int n = (int)(en - st);
		buf = malloc((size_t)n + 1);
		if (buf) { memcpy(buf, st, (size_t)n); buf[n] = 0; }
	}
	free(js);
	if (!buf) { snprintf(g_pgc_msg, sizeof g_pgc_msg, "%s", LX("番剧信息加载失败", "Failed to load season")); state = ST_PGC_DETAIL; return; }
	t = jstr(buf, "title", 0); if (t) { snprintf(g_pgc_title, sizeof g_pgc_title, "%s", t); free(t); }
	t = jstr(buf, "evaluate", 0); if (!t) t = jstr(buf, "desc", 0);
	if (t) {
		int i;
		for (i = 0; t[i]; i++) if (t[i] == '\r' || t[i] == '\n' || t[i] == '\t') t[i] = ' ';
		snprintf(g_pgc_desc, sizeof g_pgc_desc, "%s", t);
		free(t);
	}
	{
		const char *ep = strstr(buf, "\"episodes\":[");
		if (ep) {
			const char *q = strchr(ep, '[') + 1;
			while (*q && g_pep_n < MAXPEP) {
				const char *es, *ee; int n; char *ob;
				while (*q && *q != '{' && *q != ']') q++;
				if (*q != '{') break;
				es = q; ee = json_obj_end(es); n = (int)(ee - es);
				ob = malloc((size_t)n + 1);
				if (!ob) break;
				memcpy(ob, es, (size_t)n); ob[n] = 0;
				pgc_parse_ep(ob);
				free(ob);
				q = ee;
				while (*q == ',' || *q == ' ') q++;
				if (*q == ']') break;
			}
		}
	}
	free(buf);
	if (!g_pep_n && !g_pgc_msg[0]) snprintf(g_pgc_msg, sizeof g_pgc_msg, "%s", LX("没有可播放的剧集", "No playable episodes"));
	state = ST_PGC_DETAIL;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
}

static void play_pgc_ep(int i)
{
	Item it;
	PgcEp *pe;
	if (tv_mode()) { tv_block_notice(); return; }
	if (i < 0 || i >= g_pep_n) return;
	pe = &g_peps[i];
	memset(&it, 0, sizeof it);
	it.is_pgc = 1; it.season_id = g_pgc_sid; it.ep_id = pe->ep_id; it.cid = pe->cid;
	snprintf(it.bvid, sizeof it.bvid, "%s", pe->bvid);
	if (pe->long_title[0]) snprintf(it.title, sizeof it.title, "%s", pe->long_title);
	else snprintf(it.title, sizeof it.title, "%s", pe->title);
	g_play_back = ST_PGC_DETAIL;
	g_play_cid = pe->cid;
	play_item(&it);
}

/* ---------------- articles (column / read) ---------------- */
typedef struct { long long id; char title[160]; char author[48]; char summary[220]; } ArtEnt;
static ArtEnt g_art[60];
static int g_art_n, g_art_scroll, g_art_totalH;
static char g_art_msg[100];
static char g_art_title[200], g_art_author[60], g_art_meta[120];
static char *g_art_body;
static char **g_art_lines;
static int g_art_nlines, g_art_view_scroll, g_art_view_totalH;

static void art_free_lines(void)
{
	int i;
	if (g_art_lines) {
		for (i = 0; i < g_art_nlines; i++) free(g_art_lines[i]);
		free(g_art_lines);
	}
	g_art_lines = NULL; g_art_nlines = 0;
}

static unsigned art_u8next(const char **pp)
{
	const unsigned char *p = (const unsigned char *)*pp;
	unsigned cp;
	if (!*p) return 0;
	if (*p < 0x80) { cp = *p++; }
	else if ((*p & 0xE0) == 0xC0 && p[1]) { cp = ((unsigned)(p[0] & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
	else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) { cp = ((unsigned)(p[0] & 0x0F) << 12) | ((unsigned)(p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
	else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) { cp = ((unsigned)(p[0] & 0x07) << 18) | ((unsigned)(p[1] & 0x3F) << 12) | ((unsigned)(p[2] & 0x3F) << 6) | (p[3] & 0x3F); p += 4; }
	else { cp = *p++; }
	*pp = (const char *)p;
	return cp;
}

static void art_put_utf8(char **dp, const char *end, unsigned cp)
{
	char *d = *dp;
	if (cp < 0x80) { if (d + 1 < end) *d++ = (char)cp; }
	else if (cp < 0x800) { if (d + 2 < end) { *d++ = (char)(0xC0 | (cp >> 6)); *d++ = (char)(0x80 | (cp & 0x3F)); } }
	else if (cp < 0x10000) { if (d + 3 < end) { *d++ = (char)(0xE0 | (cp >> 12)); *d++ = (char)(0x80 | ((cp >> 6) & 0x3F)); *d++ = (char)(0x80 | (cp & 0x3F)); } }
	else { if (d + 4 < end) { *d++ = (char)(0xF0 | (cp >> 18)); *d++ = (char)(0x80 | ((cp >> 12) & 0x3F)); *d++ = (char)(0x80 | ((cp >> 6) & 0x3F)); *d++ = (char)(0x80 | (cp & 0x3F)); } }
	*dp = d;
}

static void art_nl(char **dp, const char *end, int twice)
{
	char *d = *dp;
	int nl = (*d == '\n');
	if (d < end - 1) *d++ = '\n';
	if (twice && nl && d > *dp - 1 && d < end - 1 && *(d - 2) != '\n') *d++ = '\n';
	*dp = d;
}

static void art_html_text(const char *h, char **outp)
{
	size_t cap = strlen(h) + 512, oi = 0;
	char *o = malloc(cap), *d;
	if (!o) { *outp = NULL; return; }
	d = o;
	while (*h && d < o + cap - 12) {
		if (!strncmp(h, "<script", 7) || !strncmp(h, "<style", 6)) {
			const char *e = strstr(h, !strncmp(h, "<script", 7) ? "</script>" : "</style>");
			h = e ? e + (!strncmp(h, "<script", 7) ? 9 : 8) : h + strlen(h);
			continue;
		}
		if (*h == '<') {
			if (!strncmp(h, "<br", 3)) { art_nl(&d, o + cap, 0); }
			else if (!strncmp(h, "<img", 4)) { const char *t = "[图片]"; while (*t && d < o + cap - 1) *d++ = *t++; }
			else if (!strncmp(h, "</p", 3) || !strncmp(h, "</h1", 4) || !strncmp(h, "</h2", 4) || !strncmp(h, "</h3", 4) || !strncmp(h, "</div", 5) || !strncmp(h, "</tr", 4) || !strncmp(h, "</blockquote", 12)) art_nl(&d, o + cap, 1);
			else if (!strncmp(h, "</li", 4)) art_nl(&d, o + cap, 0);
			{
				const char *e = strchr(h, '>');
				h = e ? e + 1 : h + strlen(h);
			}
			continue;
		}
		if (*h == '&') {
			if (!strncmp(h, "&nbsp;", 6)) { *d++ = ' '; h += 6; continue; }
			if (!strncmp(h, "&amp;", 5)) { *d++ = '&'; h += 5; continue; }
			if (!strncmp(h, "&lt;", 4)) { *d++ = '<'; h += 4; continue; }
			if (!strncmp(h, "&gt;", 4)) { *d++ = '>'; h += 4; continue; }
			if (!strncmp(h, "&quot;", 6)) { *d++ = '"'; h += 6; continue; }
			if (!strncmp(h, "&#39;", 5)) { *d++ = '\''; h += 5; continue; }
			if (!strncmp(h, "&#x", 3) || !strncmp(h, "&#X", 3)) {
				unsigned v = 0; const char *q = h + 3; int any = 0;
				while ((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'f') || (*q >= 'A' && *q <= 'F')) { int x = *q <= '9' ? *q - '0' : (*q <= 'F' ? *q - 'A' + 10 : *q - 'a' + 10); v = v * 16 + (unsigned)x; q++; any = 1; }
				if (any && *q == ';') { if (v) art_put_utf8(&d, o + cap, v); h = q + 1; continue; }
			}
			if (h[1] == '#') {
				unsigned v = 0; const char *q = h + 2; int any = 0;
				while (*q >= '0' && *q <= '9') { v = v * 10 + (unsigned)(*q - '0'); q++; any = 1; }
				if (any && *q == ';') { if (v) art_put_utf8(&d, o + cap, v); h = q + 1; continue; }
			}
		}
		if (*h == '\r' || *h == '\t') { *d++ = ' '; h++; continue; }
		*d++ = *h++;
	}
	*d = 0; oi = (size_t)(d - o);
	while (oi > 0 && (o[oi - 1] == '\n' || o[oi - 1] == ' ')) o[--oi] = 0;
	*outp = o;
}

static void art_layout_body(void)
{
	int cap = 64, n = 0, curw = 0, len = 0;
	char cur[200];
	const char *p;
	char *r, *w;
	int nl = 0;
	art_free_lines();
	if (!g_art_body) return;
	r = g_art_body; w = g_art_body;
	while (*r) {
		unsigned char c = (unsigned char)*r;
		if (c == '\r') { r++; continue; }
		if (c == '\n') { if (nl < 2) *w++ = '\n'; nl++; r++; continue; }
		if (c == ' ' || c == '\t') {
			if (nl) { r++; continue; }
			if (w > g_art_body && w[-1] == ' ') { r++; continue; }
			*w++ = ' '; r++; continue;
		}
		nl = 0; *w++ = *r++;
	}
	*w = 0;
	g_art_lines = (char **)malloc((size_t)cap * sizeof(char *));
	if (!g_art_lines) { g_art_nlines = 0; return; }
	p = g_art_body;
	while (*p && n < 3000) {
		const char *s0;
		unsigned cp;
		int ww, l;
		if (*p == '\n') {
			if (len > 0) {
				cur[len] = 0;
				if (n >= cap) { cap *= 2; g_art_lines = (char **)realloc(g_art_lines, (size_t)cap * sizeof(char *)); }
				if (g_art_lines) { g_art_lines[n] = (char *)malloc((size_t)len + 1); if (g_art_lines[n]) { memcpy(g_art_lines[n], cur, (size_t)len + 1); n++; } }
				len = 0; curw = 0;
			}
			p++;
			continue;
		}
		s0 = p;
		cp = art_u8next(&p);
		ww = (cp >= 0x2e80) ? 2 : 1;
		l = (int)(p - s0);
		if (len > 0 && curw + ww > 56) {
			cur[len] = 0;
			if (n >= cap) { cap *= 2; g_art_lines = (char **)realloc(g_art_lines, (size_t)cap * sizeof(char *)); }
			if (g_art_lines) { g_art_lines[n] = (char *)malloc((size_t)len + 1); if (g_art_lines[n]) { memcpy(g_art_lines[n], cur, (size_t)len + 1); n++; } }
			len = 0; curw = 0;
		}
		if (len + l < (int)sizeof cur - 1) { memcpy(cur + len, s0, (size_t)l); len += l; curw += ww; }
	}
	if (len > 0 && n < 3000) {
		cur[len] = 0;
		if (n >= cap) { cap *= 2; g_art_lines = (char **)realloc(g_art_lines, (size_t)cap * sizeof(char *)); }
		if (g_art_lines) { g_art_lines[n] = (char *)malloc((size_t)len + 1); if (g_art_lines[n]) { memcpy(g_art_lines[n], cur, (size_t)len + 1); n++; } }
	}
	g_art_nlines = n;
}

static void art_open_list(void)
{
	char *js, *t, *p, *q;
	g_art_n = 0; g_art_scroll = 0; g_art_msg[0] = 0;
	show_loading("loading articles...");
	js = api_get("https://api.bilibili.com/x/article/rank/list?cid=2");
	if (!js) { snprintf(g_art_msg, sizeof g_art_msg, "%s", LX("网络错误", "Network error")); state = ST_ART_LIST; return; }
	if (jnum(js, "code", 0) != 0) { t = jstr(js, "message", 0); snprintf(g_art_msg, sizeof g_art_msg, "%s", t ? t : "failed"); free(t); free(js); state = ST_ART_LIST; return; }
	p = strstr(js, "\"data\":[");
	if (p) {
		q = strchr(p, '[') + 1;
		while (*q && g_art_n < 60) {
			const char *es, *ee; int n; char *ob;
			while (*q && *q != '{' && *q != ']') q++;
			if (*q != '{') break;
			es = q; ee = json_obj_end(es); n = (int)(ee - es);
			ob = malloc((size_t)n + 1); memcpy(ob, es, (size_t)n); ob[n] = 0;
			{
				long long id = jnum(ob, "id", 0);
				t = jstr(ob, "title", 0);
				if (id > 0 && t && t[0]) {
					ArtEnt *ae = &g_art[g_art_n]; char *a = jstr(ob, "author", 0), *sm = jstr(ob, "summary", 0);
					memset(ae, 0, sizeof *ae); ae->id = id;
					strip_html(t); snprintf(ae->title, sizeof ae->title, "%s", t);
					if (a) { char *an = jstr(a, "name", 0); if (an) { snprintf(ae->author, sizeof ae->author, "%s", an); free(an); } free(a); }
					if (sm) { strip_html(sm); snprintf(ae->summary, sizeof ae->summary, "%s", sm); free(sm); }
					g_art_n++;
				}
				free(t);
			}
			free(ob);
			q = (char *)ee;
			while (*q == ',' || *q == ' ' || *q == '\n') q++;
			if (*q == ']') break;
		}
	}
	free(js);
	if (!g_art_n) snprintf(g_art_msg, sizeof g_art_msg, "%s", LX("暂时没有专栏文章", "No articles"));
	state = ST_ART_LIST;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
}

static void art_open_view(long long id)
{
	char url[180], *js, *t;
	if (state != ST_LOADING) g_art_view_back = state;
	show_loading("loading article...");
	snprintf(url, sizeof url, "https://api.bilibili.com/x/article/view?id=%lld", id);
	js = api_get(url);
	art_free_lines();
	if (g_art_body) { free(g_art_body); g_art_body = NULL; }
	g_art_title[0] = 0; g_art_author[0] = 0; g_art_meta[0] = 0; g_art_msg[0] = 0;
	g_art_view_scroll = 0; g_art_view_totalH = FBH;
	if (!js) { snprintf(g_art_msg, sizeof g_art_msg, "%s", LX("网络错误", "Network error")); state = ST_ART_VIEW; return; }
	if (jnum(js, "code", 0) != 0) {
		t = jstr(js, "message", 0);
		snprintf(g_art_msg, sizeof g_art_msg, "%s(%lld)", t ? t : "failed", jnum(js, "code", 0));
		free(t); free(js); state = ST_ART_VIEW; return;
	}
	{
		const char *dt = strstr(js, "\"data\":{");
		dt = dt ? strchr(dt, '{') : NULL;
		if (!dt) { snprintf(g_art_msg, sizeof g_art_msg, "%s", LX("文章加载失败", "Failed to load article")); free(js); state = ST_ART_VIEW; return; }
		{
			const char *de = json_obj_end(dt);
			int n = de > dt ? (int)(de - dt) : 0;
			char *ob = n > 0 ? malloc((size_t)n + 1) : NULL;
			if (ob) {
				const char *au;
				memcpy(ob, dt, (size_t)n); ob[n] = 0;
				t = jstr(ob, "title", 0); if (t) { strip_html(t); snprintf(g_art_title, sizeof g_art_title, "%s", t); free(t); }
				au = strstr(ob, "\"author\":{");
				if (au) { t = jstr(au, "name", 0); if (t) { snprintf(g_art_author, sizeof g_art_author, "%s", t); free(t); } }
				{
					char *content = jstr(ob, "content", 0);
					if (content) { art_html_text(content, &g_art_body); free(content); }
				}
				{
					long long view = 0, like = 0;
					const char *sb = strstr(ob, "\"stats\":{");
					if (sb) { view = jnum(sb, "view", 0); like = jnum(sb, "like", 0); }
					if (like > 0) snprintf(g_art_meta, sizeof g_art_meta, "%s  %s %lld  %s %lld", g_art_author, LX("赞", "Likes"), like, LX("浏览", "Views"), view);
					else snprintf(g_art_meta, sizeof g_art_meta, "%s  %s %lld", g_art_author, LX("浏览", "Views"), view);
				}
				free(ob);
			}
		}
	}
	free(js);
	if (!g_art_body || !g_art_body[0]) snprintf(g_art_msg, sizeof g_art_msg, "%s", LX("文章内容为空或加载失败", "Empty or failed to load"));
	art_layout_body();
	g_art_view_totalH = 148 + g_art_nlines * 22;
	state = ST_ART_VIEW;
#ifdef PLAT_ANDROID
	g_dirty = 1;
#endif
}

static void draw_art_list(void)
{
	int i, y;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP); fill(0, 0, FBW, 2, C_ACC); fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	{
		char tb[64]; snprintf(tb, sizeof tb, LX("专栏文章 (%d)", "Articles (%d)"), g_art_n);
		text(68, 14, tb, C_FG, 1);
	}
	if (g_art_msg[0]) { text(20, 100, g_art_msg, C_DIM, 1); g_art_totalH = 0; return; }
	g_art_totalH = g_art_n * 96;
	y = 48 - g_art_scroll;
	for (i = 0; i < g_art_n; i++, y += 96) {
		char cut[120], sub[180];
		if (y + 96 < 44 || y > FBH) continue;
		fill(10, y + 3, FBW - 20, 90, C_CARD);
		utf8_snip(g_art[i].title, cut, 62);
		text(20, y + 10, cut, C_FG, 1);
		utf8_snip(g_art[i].author[0] ? g_art[i].author : " ", cut, 40);
		text(20, y + 34, cut, C_ACC, 1);
		utf8_snip(g_art[i].summary[0] ? g_art[i].summary : " ", sub, 64);
		text(20, y + 58, sub, C_DIM, 1);
	}
}

static void draw_art_view(void)
{
	int y0 = 148, i;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP); fill(0, 0, FBW, 2, C_ACC); fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("专栏文章", "Article"), C_FG, 1);
	if (g_art_msg[0]) { text(20, 100, g_art_msg, C_DIM, 1); return; }
	text_wrap(14, 54, FBW - 28, g_art_title, C_FG, 2, 2);
	if (g_art_meta[0]) { char cut[100]; utf8_snip(g_art_meta, cut, 80); text(14, 118, cut, C_DIM, 1); }
	fill(14, 138, FBW - 28, 1, C_SEL);
	{
		int max = g_art_view_totalH - FBH; if (max < 0) max = 0;
		if (g_art_view_scroll > max) g_art_view_scroll = max;
	}
	for (i = 0; i < g_art_nlines; i++) {
		int y = y0 + i * 22 - g_art_view_scroll;
		if (y < y0) continue;
		if (y > FBH - 16) break;
		text(14, y, g_art_lines[i], C_FG, 1);
	}
}

/* ---------------- live rooms (list / search / entry) ---------------- */
static void live_item_add(const char *buf)
{
	long long rid = jnum(buf, "roomid", 0);
	char *ti, *un, *cv = NULL, *ar = NULL;
	long long online;
	Item *it;
	int k;
	if (rid <= 0) return;
	if (tv_mode() && (jnum(buf, "is_paid", 0) > 0 || jnum(buf, "pay", 0) > 0 || jbool(buf, "is_paid", 0) || jbool(buf, "pay", 0))) return;
	for (k = 0; k < nitems; k++) if (items[k].roomid == rid) return;
	if (nitems >= MAXI) return;
	ti = jstr(buf, "title", 0);
	un = jstr(buf, "uname", 0);
	online = jnum(buf, "online", 0);
	{
		const char *keys[4] = { "cover", "show_cover", "user_cover", "system_cover" };
		int ki;
		for (ki = 0; ki < 4 && !cv; ki++) {
			char *v = jstr(buf, keys[ki], 0);
			if (v && v[0]) cv = v; else free(v);
		}
	}
	ar = jstr(buf, "area_name", 0);
	it = &items[nitems++];
	memset(it, 0, sizeof *it);
	it->roomid = rid;
	it->th = NULL;
	if (ti) strip_html(ti);
	if (un) strip_html(un);
	snprintf(it->title, sizeof it->title, "%s", ti && ti[0] ? ti : LX("直播", "Live"));
	if (un && un[0] && ar && ar[0]) snprintf(it->owner, sizeof it->owner, "%s · %s", un, ar);
	else snprintf(it->owner, sizeof it->owner, "%s", un ? un : "");
	if (cv) {
		if (!strncmp(cv, "//", 2)) snprintf(it->pic, sizeof it->pic, "https:%s", cv);
		else if (!strncmp(cv, "http://", 7)) snprintf(it->pic, sizeof it->pic, "https://%s", cv + 7);
		else snprintf(it->pic, sizeof it->pic, "%s", cv);
	}
	if (online >= 10000) snprintf(it->dur, sizeof it->dur, "%.1fw", online / 10000.0);
	else if (online >= 1000) snprintf(it->dur, sizeof it->dur, "%.1fk", online / 1000.0);
	else snprintf(it->dur, sizeof it->dur, "%lld", online);
	free(ti); free(un); free(cv); free(ar);
}

static int live_load_page(const char *json, int append)
{
	const char *p, *q;
	int before = append ? nitems : 0;
	if (!append) nitems = 0;
	if (!json) { lay_invalidate(); return 0; }
	p = strstr(json, "\"live_room\":[");
	if (!p) {
		p = strstr(json, "\"data\":[");
		if (!p) { lay_invalidate(); return 0; }
	}
	q = strchr(p, '[');
	if (!q) { lay_invalidate(); return 0; }
	q++;
	while (*q && nitems < MAXI) {
		const char *st, *en;
		while (*q && *q != '{' && *q != ']') q++;
		if (*q != '{') break;
		st = q; en = json_obj_end(st);
		{
			char *ob = malloc((size_t)(en - st) + 1);
			if (ob) { memcpy(ob, st, (size_t)(en - st)); ob[en - st] = 0; live_item_add(ob); free(ob); }
		}
		q = en;
		while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
		if (*q == ']') break;
	}
	lay_invalidate();
#ifdef PLAT_WIN
	g_th_gen++;
	thumb_async_kick();
#endif
	return nitems - before;
}

static void live_url_encode(const char *s, char *enc, int cap)
{
	int o = 0;
	while (*s && o < cap - 4) {
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') enc[o++] = (char)c;
		else { unsigned char hi = c >> 4, lo = c & 15; enc[o++] = '%'; enc[o++] = (char)(hi < 10 ? '0' + hi : 'A' + hi - 10); enc[o++] = (char)(lo < 10 ? '0' + lo : 'A' + lo - 10); }
		s++;
	}
	enc[o] = 0;
}

static void do_live_list(void)
{
	char url[512], *d;
	scroll_y = 0;
	g_page_mode = 3; g_page_no = 1; g_no_more = 0; g_loading_more = 0;
	query[0] = 0; if (g_ed_ok) sed_set_from_query();
	show_loading(LX("正在加载直播...", "loading live..."));
	snprintf(page_title, sizeof(page_title), "%s", LX("直播", "Live"));
	snprintf(url, sizeof url, "https://api.live.bilibili.com/room/v1/area/getRoomList?parent_area_id=0&area_id=0&sort_type=online&page=1&page_size=20");
	d = api_get_ref(url, "https://live.bilibili.com/");
	if (d && d[0] && jnum(d, "code", 0) == 0) { live_load_page(d, 0); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); lay_invalidate(); }
	free(d);
	state = ST_LIST;
}

static void do_live_search(void)
{
	char url[1400], enc[700], *d;
	if (!query[0]) return;
	shist_add(query);
	scroll_y = 0;
	g_page_mode = 4; g_page_no = 1; g_no_more = 0; g_loading_more = 0;
	live_url_encode(query, enc, sizeof enc);
	snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/search/type?search_type=live&keyword=%s&page=1", enc);
	show_loading(LX("正在搜索直播...", "searching live..."));
	snprintf(page_title, sizeof(page_title), LX("直播: %.24s", "Live: %.24s"), query);
	d = api_get_ref(url, "https://search.bilibili.com/");
	if (d && d[0] && jnum(d, "code", 0) == 0 && strstr(d, "\"live_room\":[")) { live_load_page(d, 0); thumbs_begin(); }
	else { nitems = 0; snprintf(page_title, sizeof(page_title), "%s", TR(S_NONET)); lay_invalidate(); }
	free(d);
	state = ST_LIST;
}

/* append next page of the current list (popular or search) */
static void do_load_more(void)
{
	char url[1400];
	char *d = NULL;
	int added = 0;
	if (g_loading_more || g_no_more || nitems <= 0 || nitems >= MAXI) return;
	if (g_page_mode == 5 || g_page_mode == 7 || g_page_mode == 8 || g_page_mode == 9) { g_no_more = 1; return; }
	g_loading_more = 1;
	render(); bak_present();
	if (g_page_mode == 2) {
		g_rec_idx++;
		rec_feed_url(g_rec_idx, url, sizeof url);
		d = api_get(url);
	} else if (g_page_mode == 0) {
		snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/popular?ps=16&pn=%d", g_page_no + 1);
		d = api_get(url);
	} else if (g_page_mode == 3) {
		snprintf(url, sizeof url, "https://api.live.bilibili.com/room/v1/area/getRoomList?parent_area_id=0&area_id=0&sort_type=online&page=%d&page_size=20", g_page_no + 1);
		d = api_get_ref(url, "https://live.bilibili.com/");
	} else if (g_page_mode == 4) {
		char enc[700];
		live_url_encode(query, enc, sizeof enc);
		snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/search/type?search_type=live&keyword=%s&page=%d", enc, g_page_no + 1);
		d = api_get_ref(url, "https://search.bilibili.com/");
	} else {
		char enc[700]; int o = 0; const char *sq = query;
		while (*sq && o < 690) {
			unsigned char c = (unsigned char)*sq;
			if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') enc[o++] = (char)c;
			else { unsigned char hi = c >> 4, lo = c & 15; enc[o++] = '%'; enc[o++] = (char)(hi < 10 ? '0' + hi : 'A' + hi - 10); enc[o++] = (char)(lo < 10 ? '0' + lo : 'A' + lo - 10); }
			sq++;
		}
		enc[o] = 0;
		{
			char params[1024], sig[1100], rid[33]; long wts = (long)time(NULL);
			snprintf(params, sizeof params, "keyword=%s&page=%d&search_type=video&wts=%ld", enc, g_page_no + 1, wts);
			snprintf(sig, sizeof sig, "%s%s", params, g_wbi); md5hex(sig, rid);
			snprintf(url, sizeof url, "https://api.bilibili.com/x/web-interface/wbi/search/type?%s&w_rid=%s", params, rid);
		}
		d = api_get(url);
		if (d && strstr(d, "v_voucher") && !strstr(d, "\"result\":")) {
#ifdef PLAT_WIN
			size_t dn = 0; unsigned char *b2 = win_http(url, "Referer: https://www.bilibili.com/\r\n", &dn);
			if (b2) { free(d); d = (char *)b2; }
#elif defined(PLAT_ANDROID)
			{
				size_t dn = 0; unsigned char *b2 = j_http(url, "Referer: https://www.bilibili.com/\r\n", &dn);
				if (b2) { free(d); d = (char *)b2; }
			}
#else
			free(d);
			d = sh(CURL " -sS --connect-timeout 4 -m 20 -A '%s' -e '%s' '%s' 2>/dev/null", UA_M, REF, url);
#endif
		}
	}
	if (d && d[0]) {
		if (g_page_mode == 3 || g_page_mode == 4) added = live_load_page(d, 1);
		else added = list_load_ex(d, 1);
	}
	free(d);
	if (added > 0) g_page_no++;
	else g_no_more = 1;
	g_loading_more = 0;
	render(); bak_present();
}

#ifndef PLAT_ANDROID
/* ---------------- QR encoder: byte mode, ECC M, v6 (<=106B) / v8 (<=152B), mask 0 ---------------- */
/* minimal QR encoder: byte mode, ECC level M, version 6 (<=106 bytes) or 8 (<=152 bytes), mask 0 */
static unsigned char qr_exp[512], qr_log[256];
static void qr_gf_init(void)
{
	int i, x = 1;
	for (i = 0; i < 255; i++) { qr_exp[i] = (unsigned char)x; qr_log[x] = (unsigned char)i; x <<= 1; if (x & 0x100) x ^= 0x11d; }
	for (i = 255; i < 512; i++) qr_exp[i] = qr_exp[i - 255];
}
static unsigned char qr_mul(unsigned char a, unsigned char b)
{
	if (!a || !b) return 0;
	return qr_exp[(int)qr_log[a] + (int)qr_log[b]];
}
/* returns matrix size (41 for v6, 49 for v8), or 0 on failure. out holds 49*49 bytes (1=black). */
static int qr_make(const char *text, unsigned char *out)
{
	int len = (int)strlen(text), ver, n, nblk, dbc[4], ecc, totaldata, totalcw, i, j, q, nb;
	int bitidx, row, dir, col;
	unsigned char data[300];
	unsigned char cw[300], ecb[4][32], ecw[300];
	int nw = 0;
	unsigned char mat[49 * 49], func[49 * 49];
	int align[3], nal = 0;

	if (!qr_exp[255]) qr_gf_init();
	if (len <= 106) {
		ver = 6; n = 41; nblk = 4; dbc[0] = dbc[1] = dbc[2] = dbc[3] = 27; ecc = 16;
		nal = 2; align[0] = 6; align[1] = 34;
	} else if (len <= 152) {
		ver = 8; n = 49; nblk = 4; dbc[0] = dbc[1] = 38; dbc[2] = dbc[3] = 39; ecc = 22;
		nal = 3; align[0] = 6; align[1] = 24; align[2] = 42;
	} else return 0;
	totaldata = 0; for (i = 0; i < nblk; i++) totaldata += dbc[i];
	totalcw = totaldata + nblk * ecc;

	/* --- bit stream --- */
	memset(cw, 0, sizeof cw);
	nb = 0;
#define QPUT(v, w) do { int _i; for (_i = (w) - 1; _i >= 0; _i--) { if ((nb >> 3) < (int)sizeof cw) { if (((v) >> _i) & 1) cw[nb >> 3] |= (unsigned char)(0x80 >> (nb & 7)); } nb++; } } while (0)
	QPUT(4, 4);
	QPUT(len, 8);
	for (i = 0; i < len; i++) QPUT((unsigned char)text[i], 8);
	QPUT(0, 4);
	while (nb & 7) QPUT(0, 1);
	{
		int idx = nb >> 3, p = 0;
		while (idx < totaldata) cw[idx++] = (p++ & 1) ? 0x11 : 0xEC;
	}
#undef QPUT
	memcpy(data, cw, (size_t)totaldata);

	/* --- RS generator poly g(x) = prod (x - a^i), coeffs low->high, g[ecc]=1 --- */
	{
		unsigned char g[64];
		int deg = 0;
		memset(g, 0, sizeof g); g[0] = 1;
		for (i = 0; i < ecc; i++) {
			unsigned char a = qr_exp[i];
			g[deg + 1] = 0;
			for (q = deg + 1; q >= 1; q--) g[q] = (unsigned char)(g[q - 1] ^ qr_mul(g[q], a));
			g[0] = qr_mul(g[0], a);
			deg++;
		}
		{
			int off = 0;
			for (i = 0; i < nblk; i++) {
				unsigned char rem[32];
				memset(rem, 0, sizeof rem);
				for (j = 0; j < dbc[i]; j++) {
					unsigned char f = (unsigned char)(data[off + j] ^ rem[0]);
					for (q = 0; q < ecc - 1; q++) rem[q] = rem[q + 1];
					rem[ecc - 1] = 0;
					for (q = 0; q < ecc; q++) rem[q] ^= qr_mul(g[ecc - 1 - q], f);
				}
				memcpy(ecb[i], rem, (size_t)ecc);
				off += dbc[i];
			}
		}
	}

	/* --- interleave codewords --- */
	{
		int maxd = 0, off[4], r = 0;
		for (i = 0; i < nblk; i++) if (dbc[i] > maxd) maxd = dbc[i];
		for (i = 0; i < nblk; i++) off[i] = i ? off[i - 1] + dbc[i - 1] : 0;
		for (i = 0; i < maxd; i++) for (j = 0; j < nblk; j++) if (i < dbc[j]) ecw[r++] = data[off[j] + i];
		for (i = 0; i < ecc; i++) for (j = 0; j < nblk; j++) ecw[r++] = ecb[j][i];
		if (r != totalcw) return 0;
	}

	/* --- matrix --- */
	memset(mat, 0, sizeof mat); memset(func, 0, sizeof func);
	/* finders + separators */
	{
		int f;
		for (f = 0; f < 3; f++) {
			int r0 = f == 0 ? 0 : (f == 1 ? 0 : n - 7);
			int c0 = f == 0 ? 0 : (f == 1 ? n - 7 : 0);
			for (i = -1; i <= 7; i++) for (j = -1; j <= 7; j++) {
				int rr = r0 + i, cc = c0 + j;
				if (rr < 0 || rr >= n || cc < 0 || cc >= n) continue;
				func[rr * n + cc] = 1;
				if (i >= 0 && i <= 6 && j >= 0 && j <= 6) {
					int on = (i == 0 || i == 6 || j == 0 || j == 6 || (i >= 2 && i <= 4 && j >= 2 && j <= 4));
					mat[rr * n + cc] = (unsigned char)on;
				}
			}
		}
	}
	/* alignment */
	for (i = 0; i < nal; i++) for (j = 0; j < nal; j++) {
		int rr0 = align[i], cc0 = align[j];
		if (func[rr0 * n + cc0]) continue;
		{
			int dr, dc;
			for (dr = -2; dr <= 2; dr++) for (dc = -2; dc <= 2; dc++) {
				/* 5x5: black border, white ring, black center */
				int on = (dr == -2 || dr == 2 || dc == -2 || dc == 2 || (dr == 0 && dc == 0));
				func[(rr0 + dr) * n + cc0 + dc] = 1;
				mat[(rr0 + dr) * n + cc0 + dc] = (unsigned char)on;
			}
		}
	}
	/* timing */
	for (i = 0; i < n; i++) {
		if (!func[6 * n + i]) { func[6 * n + i] = 1; mat[6 * n + i] = (unsigned char)((i & 1) == 0); }
		if (!func[i * n + 6]) { func[i * n + 6] = 1; mat[i * n + 6] = (unsigned char)((i & 1) == 0); }
	}
	/* dark module + reserve format areas */
	mat[(4 * ver + 9) * n + 8] = 1; func[(4 * ver + 9) * n + 8] = 1;
	for (i = 0; i < 9; i++) {
		if (!func[8 * n + i]) { func[8 * n + i] = 1; mat[8 * n + i] = 0; }
		if (!func[i * n + 8]) { func[i * n + 8] = 1; mat[i * n + 8] = 0; }
	}
	for (i = 0; i < 8; i++) {
		func[8 * n + (n - 1 - i)] = 1; mat[8 * n + (n - 1 - i)] = 0;
	}
	for (i = 0; i < 7; i++) {
		func[(n - 1 - i) * n + 8] = 1; mat[(n - 1 - i) * n + 8] = 0;
	}
	/* version info (v >= 7) */
	if (ver >= 7) {
		int rem = ver, vinfo;
		for (i = 0; i < 12; i++) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
		vinfo = (ver << 12) | rem;
		for (i = 0; i < 18; i++) {
			int b = (vinfo >> i) & 1;
			int r1 = i / 3, c1 = n - 11 + i % 3;
			int r2 = c1, c2 = r1;
			mat[r1 * n + c1] = (unsigned char)b; func[r1 * n + c1] = 1;
			mat[r2 * n + c2] = (unsigned char)b; func[r2 * n + c2] = 1;
		}
	}
	/* data placement, zigzag; mask 0: (row+col)%2==0 */
	bitidx = 0;
	dir = -1; row = n - 1;
	for (col = n - 1; col > 0; col -= 2) {
		if (col == 6) col--;
		for (;;) {
			for (q = 0; q < 2; q++) {
				int cc = col - q;
				if (!func[row * n + cc]) {
					int v = 0;
					if (bitidx < totalcw * 8) v = (ecw[bitidx >> 3] >> (7 - (bitidx & 7))) & 1;
					if (((row + cc) & 1) == 0) v ^= 1;
					mat[row * n + cc] = (unsigned char)v;
					bitidx++;
				}
			}
			row += dir;
			if (row < 0 || row >= n) { row -= dir; dir = -dir; break; }
		}
	}
	/* format info: ECC M = 00, mask 0 */
	{
		int data = (0 << 3) | 0, rem = data << 10, fbits;
		for (i = 14; i >= 10; i--) if (rem & (1 << i)) rem ^= 0x537 << (i - 10);
		fbits = ((data << 10) | rem) ^ 0x5412;
		for (i = 0; i < 15; i++) {
			int b = (fbits >> i) & 1;
			if (i < 6) mat[i * n + 8] = (unsigned char)b;
			else if (i < 8) mat[(i + 1) * n + 8] = (unsigned char)b;
			else mat[(n - 15 + i) * n + 8] = (unsigned char)b;
			if (i < 8) mat[8 * n + (n - 1 - i)] = (unsigned char)b;
			else if (i < 9) mat[8 * n + (15 - i - 1 + 1)] = (unsigned char)b;
			else mat[8 * n + (15 - i - 1)] = (unsigned char)b;
		}
	}
	memcpy(out, mat, (size_t)n * n);
	return n;
}

/* ---------------- login (scan QR with the bilibili app) ---------------- */
static char g_login_qr_url[260];
static char g_login_key[64];
static char g_login_msg[96];
static int g_login_status;    /* 0 waiting, 1 scanned, 2 expired, 3 ok, 4 error */
static int g_login_gen_t, g_login_last;

static void login_cookie_path(char *out, int n)
{
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	if (ad && ad[0]) snprintf(out, (size_t)n, "%s\\the-damn-small-bili.cookie", ad);
	else snprintf(out, (size_t)n, "the-damn-small-bili.cookie");
#else
	const char *hm = getenv("HOME");
	snprintf(out, (size_t)n, "%s/.the-damn-small-bili.cookie", hm ? hm : ".");
#endif
}
#ifdef PLAT_WIN
static const char g_cookie_entropy[] = "the-damn-small-bili-cookie-v1";
#endif
static void login_save_cookie(void)
{
	char p[700]; FILE *f;
	login_cookie_path(p, sizeof p);
	if (!g_cookie[0]) { remove(p); return; }
#ifdef PLAT_WIN
	{
		DATA_BLOB in, out, ent;
		in.pbData = (BYTE *)g_cookie;
		in.cbData = (DWORD)strlen(g_cookie);
		ent.pbData = (BYTE *)g_cookie_entropy;
		ent.cbData = (DWORD)strlen(g_cookie_entropy);
		if (CryptProtectData(&in, L"the-damn-small-bili-cookie", &ent, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
			f = fopen(p, "wb");
			if (f) { fwrite(out.pbData, 1, out.cbData, f); fclose(f); }
			LocalFree(out.pbData);
			return;
		}
	}
#endif
	/* Android persists via SharedPreferences encrypted by CookieVault; other platforms plain */
	f = fopen(p, "w");
	if (f) { fputs(g_cookie, f); fclose(f); }
}
static void login_load_cookie(void)
{
	char p[700]; FILE *f; size_t n;
	unsigned char raw[4096];
	login_cookie_path(p, sizeof p);
	f = fopen(p, "rb"); if (!f) return;
	n = fread(raw, 1, sizeof(raw), f); fclose(f);
	g_cookie[0] = 0;
#ifdef PLAT_WIN
	{
		DATA_BLOB in, out, ent;
		in.pbData = raw; in.cbData = (DWORD)n;
		ent.pbData = (BYTE *)g_cookie_entropy;
		ent.cbData = (DWORD)strlen(g_cookie_entropy);
		if (CryptUnprotectData(&in, NULL, &ent, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
			size_t c = out.cbData < sizeof(g_cookie) - 1 ? out.cbData : sizeof(g_cookie) - 1;
			memcpy(g_cookie, out.pbData, c);
			g_cookie[c] = 0;
			LocalFree(out.pbData);
		}
	}
#endif
	if (!strstr(g_cookie, "SESSDATA=")) {
		/* legacy plaintext file (or non-Windows): read text, then migrate to encrypted */
		size_t c = n < sizeof(g_cookie) - 1 ? n : sizeof(g_cookie) - 1;
		memcpy(g_cookie, raw, c); g_cookie[c] = 0;
		while (c > 0 && (g_cookie[c - 1] == '\n' || g_cookie[c - 1] == '\r' || g_cookie[c - 1] == ' ')) g_cookie[--c] = 0;
		if (!strstr(g_cookie, "SESSDATA=")) { g_cookie[0] = 0; return; }
#ifdef PLAT_WIN
		login_save_cookie();   /* overwrite legacy plaintext with DPAPI blob */
#endif
	}
}
static void login_check_nav(void)
{
	char *d;
	g_login_uname[0] = 0;
	if (!g_cookie[0]) return;
	d = api_get("https://api.bilibili.com/x/web-interface/nav");
	if (d) {
		if (strstr(d, "\"isLogin\":true")) {
			char *u = jstr(d, "uname", 0);
			if (u) { snprintf(g_login_uname, sizeof g_login_uname, "%s", u); free(u); }
		} else if (strstr(d, "\"code\":-101")) {
			g_cookie[0] = 0; login_save_cookie();
		}
		free(d);
	}
}
static void login_begin(void)
{
	char *d, *u, *k;
	g_login_status = 4; g_login_qr_url[0] = 0; g_login_msg[0] = 0; g_login_last = 0;
	d = api_get("https://passport.bilibili.com/x/passport-login/web/qrcode/generate");
	if (d) {
		k = jstr(d, "qrcode_key", 0);
		u = jstr(d, "url", 0);
		if (u && k && u[0] && strlen(u) <= 152 && strlen(k) < 60) {
			snprintf(g_login_qr_url, sizeof g_login_qr_url, "%s", u);
			snprintf(g_login_key, sizeof g_login_key, "%s", k);
			g_login_status = 0; g_login_gen_t = (int)time(NULL);
		}
		free(k); free(u); free(d);
	}
	if (g_login_status != 0) snprintf(g_login_msg, sizeof g_login_msg, "%s", LX("网络错误", "network error"));
	state = ST_LOGIN;
	lay_invalidate();
}
#ifdef PLAT_WIN
static void login_grab_cookies(void)
{
	char buf[1600], out[900]; DWORD sz; int o = 0; char *p, *seg;
	buf[0] = 0;
	sz = sizeof buf;
	if (!InternetGetCookieExA("https://www.bilibili.com/", NULL, buf, &sz, 0x00002000 /* HTTPONLY */, NULL)) {
		sz = sizeof buf;
		if (!InternetGetCookieExA("https://www.bilibili.com/", NULL, buf, &sz, 0, NULL)) buf[0] = 0;
	}
	out[0] = 0;
	p = buf;
	while (*p) {
		char *e; size_t L;
		while (*p == ' ' || *p == ';') p++;
		if (!*p) break;
		seg = p; e = strchr(p, ';'); L = e ? (size_t)(e - seg) : strlen(seg);
		if (L > 0 && L < 400 && (!strncmp(seg, "SESSDATA=", 9) || !strncmp(seg, "bili_jct=", 9) || !strncmp(seg, "DedeUserID=", 11) || !strncmp(seg, "DedeUserID__ckMd5=", 18) || !strncmp(seg, "sid=", 4))) {
			if (o + (int)L + 3 < (int)sizeof out) { memcpy(out + o, seg, L); o += (int)L; out[o++] = ';'; out[o++] = ' '; }
		}
		if (!e) break; p = e + 1;
	}
	out[o] = 0;
	if (strstr(out, "SESSDATA=")) snprintf(g_cookie, sizeof g_cookie, "%s", out);
}
#endif

/* ---------------- account + password login (APP oauth2 endpoint, no captcha normally) ---------------- */
static const char *PW_APPKEY = "1d8b6e7d45233436";
static const char *PW_APPSEC = "560c52ccd288fed045859ed18bffd973";

static void url_enc(const char *s, char *o, int omax)
{
	int j = 0;
	for (; *s && j < omax - 4; s++) {
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o[j++] = (char)c;
		else { const char *hx = "0123456789ABCDEF"; o[j++] = '%'; o[j++] = hx[c >> 4]; o[j++] = hx[c & 15]; }
	}
	o[j] = 0;
}

/* --- 1024-bit RSA (public key encrypt only, e = 65537), PKCS#1 v1.5 type 2 --- */
#define RL 32
static void bn_mulmod(const unsigned int *a, const unsigned int *b, const unsigned int *mod, unsigned int *out)
{
	unsigned int prod[2 * RL]; unsigned int rem[RL + 1];
	int i, j, bit;
	unsigned long long t, carry;
	memset(prod, 0, sizeof prod);
	for (i = 0; i < RL; i++) {
		if (!a[i]) continue;
		carry = 0;
		for (j = 0; j < RL; j++) {
			t = (unsigned long long)a[i] * b[j] + prod[i + j] + carry;
			prod[i + j] = (unsigned int)t; carry = t >> 32;
		}
		prod[i + RL] += (unsigned int)carry;
	}
	memset(rem, 0, sizeof rem);
	for (bit = 2 * RL * 32 - 1; bit >= 0; bit--) {
		int ge = 0;
		for (j = RL; j >= 1; j--) rem[j] = (rem[j] << 1) | (rem[j - 1] >> 31);
		rem[0] = (rem[0] << 1) | ((prod[bit >> 5] >> (bit & 31)) & 1);
		if (rem[RL]) ge = 1;
		else for (j = RL - 1; j >= 0; j--) { if (rem[j] != mod[j]) { ge = rem[j] > mod[j]; break; } if (j == 0) ge = 1; }
		if (ge) {
			unsigned long long br = 0;
			for (j = 0; j < RL; j++) {
				unsigned long long v = (unsigned long long)rem[j] - mod[j] - br;
				rem[j] = (unsigned int)v; br = v >> 63;
			}
			rem[RL] -= (unsigned int)br;
		}
	}
	memcpy(out, rem, (size_t)RL * 4);
}

static int b64d(int c) { if (c >= 'A' && c <= 'Z') return c - 'A'; if (c >= 'a' && c <= 'z') return c - 'a' + 26; if (c >= '0' && c <= '9') return c - '0' + 52; if (c == '+') return 62; if (c == '/') return 63; return -1; }
static int b64_decode(const char *s, unsigned char *out, int omax)
{
	int v = 0, bits = 0, n = 0;
	for (; *s; s++) {
		int d = b64d((unsigned char)*s);
		if (d < 0) { if (*s == '=') break; continue; }
		v = (v << 6) | d; bits += 6;
		if (bits >= 8) { bits -= 8; if (n < omax) out[n++] = (unsigned char)(v >> bits); }
	}
	return n;
}
static void b64_enc(const unsigned char *in, int n, char *out)
{
	static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	int i, o = 0;
	for (i = 0; i < n; i += 3) {
		unsigned v = (unsigned)in[i] << 16;
		if (i + 1 < n) v |= (unsigned)in[i + 1] << 8;
		if (i + 2 < n) v |= in[i + 2];
		out[o++] = T[(v >> 18) & 63]; out[o++] = T[(v >> 12) & 63];
		out[o++] = i + 1 < n ? T[(v >> 6) & 63] : '=';
		out[o++] = i + 2 < n ? T[v & 63] : '=';
	}
	out[o] = 0;
}
/* returns 1 on success; fills out[128] ciphertext */
static int rsa_pw_encrypt(const char *pem, const unsigned char *plain, int plen, unsigned char out[128])
{
	unsigned char der[512]; int dn, i, off = -1; unsigned int mod[RL], base[RL], res[RL], tmp[RL]; unsigned char em[128];
	int pslen = 128 - 3 - plen;
	if (plen <= 0 || pslen < 8) return 0;
	{
		const char *b = strstr(pem, "-----\n"); if (!b) b = strstr(pem, "-----\\n");
		/* skip BEGIN line: first newline after BEGIN */
		const char *nl = strchr(pem, '\n'); if (!nl) return 0; nl++;
		const char *e = strstr(nl, "-----END"); if (!e) e = nl + strlen(nl);
		char buf[600]; int n = 0;
		for (; nl < e && n < (int)sizeof buf - 1; nl++) if (isalnum((unsigned char)*nl) || *nl == '+' || *nl == '/' || *nl == '=') buf[n++] = *nl;
		buf[n] = 0; (void)b;
		dn = b64_decode(buf, der, sizeof der);
	}
	for (i = 0; i + 131 < dn; i++) if (der[i] == 0x02 && der[i + 1] == 0x81 && der[i + 2] == 0x81 && der[i + 3] == 0x00) { off = i + 4; break; }
	if (off < 0) return 0;
	for (i = 0; i < RL; i++) {
		int k = off + (RL - 1 - i) * 4;
		mod[i] = ((unsigned int)der[k] << 24) | ((unsigned int)der[k + 1] << 16) | ((unsigned int)der[k + 2] << 8) | der[k + 3];
	}
	/* PKCS#1 v1.5 type 2 */
	em[0] = 0; em[1] = 2;
	{
		unsigned int seed = (unsigned int)time(NULL) ^ 0x9e3779b9u;
		for (i = 0; i < pslen; i++) { seed = seed * 1103515245u + 12345u; em[2 + i] = (unsigned char)((seed >> 16) | 1); } /* never zero */
	}
	em[2 + pslen] = 0; memcpy(em + 3 + pslen, plain, (size_t)plen);
	for (i = 0; i < RL; i++) {
		int k = (RL - 1 - i) * 4;
		base[i] = ((unsigned int)em[k] << 24) | ((unsigned int)em[k + 1] << 16) | ((unsigned int)em[k + 2] << 8) | em[k + 3];
	}
	memset(res, 0, sizeof res); res[0] = 1;
	/* exponent 65537: square and multiply bit by bit from bit 16 down to 0 */
	for (i = 16; i >= 0; i--) {
		bn_mulmod(res, res, mod, tmp); memcpy(res, tmp, sizeof res);
		if ((65537u >> i) & 1) { bn_mulmod(res, base, mod, tmp); memcpy(res, tmp, sizeof res); }
	}
	for (i = 0; i < RL; i++) {
		int k = (RL - 1 - i) * 4;
		out[k] = (unsigned char)(res[i] >> 24); out[k + 1] = (unsigned char)(res[i] >> 16); out[k + 2] = (unsigned char)(res[i] >> 8); out[k + 3] = (unsigned char)res[i];
	}
	return 1;
}

static void cookies_from_login_json(const char *resp)
{
	const char *p = strstr(resp, "\"cookie_info\"");
	char out[900]; int o = 0;
	if (!p) p = resp;
	out[0] = 0;
	while ((p = strstr(p, "\"name\":\"")) != NULL) {
		const char *ns = p + 8, *ne = strchr(ns, '"'), *vs, *ve;
		int nl, vl, want = 0;
		if (!ne) break;
		vs = strstr(ne, "\"value\":\"");
		if (!vs || vs - ne > 120) { p = ne + 1; continue; }
		vs += 9; ve = strchr(vs, '"');
		if (!ve) break;
		nl = (int)(ne - ns); vl = (int)(ve - vs);
		if ((nl == 8 && !strncmp(ns, "SESSDATA", 8)) || (nl == 8 && !strncmp(ns, "bili_jct", 8)) ||
		    (nl == 10 && !strncmp(ns, "DedeUserID", 10)) || (nl == 18 && !strncmp(ns, "DedeUserID__ckMd5", 18)) ||
		    (nl == 3 && !strncmp(ns, "sid", 3))) want = 1;
		if (want && vl > 0 && vl < 400 && o + nl + vl + 4 < (int)sizeof out) {
			memcpy(out + o, ns, (size_t)nl); o += nl; out[o++] = '=';
			memcpy(out + o, vs, (size_t)vl); o += vl; out[o++] = ';'; out[o++] = ' ';
		}
		p = ve + 1;
	}
	out[o] = 0;
	if (strstr(out, "SESSDATA=")) snprintf(g_cookie, sizeof g_cookie, "%s", out);
}

static void goto_verify(const char *msg, const char *url)
{
	const char *q;
	snprintf(g_verify_msg, sizeof g_verify_msg, "%s", msg && msg[0] ? msg : LX("需要验证码验证", "Captcha verification required"));
	g_verify_tmp[0] = 0; g_verify_req[0] = 0; g_verify_key[0] = 0; g_verify_status[0] = 0; g_verify_code[0] = 0; g_verify_clen = 0;
	g_verify_url[0] = 0; g_verify_got = 0; g_verify_closed = 0; g_verify_ie_open = 0;
	g_verify_mode = (url && strstr(url, "tmp_token=")) ? 0 : 1;
	g_pw_msg[0] = 0; g_pw_busy = 0;
	if (url) {
		if ((q = strstr(url, "tmp_token=")) != NULL) { const char *e = q + 10; int n = 0; while (*e && *e != '&' && *e != '"' && *e != '\\' && n < 95) g_verify_tmp[n++] = *e++; g_verify_tmp[n] = 0; }
		if ((q = strstr(url, "request_id=")) != NULL) { const char *e = q + 11; int n = 0; while (*e && *e != '&' && *e != '"' && *e != '\\' && n < 95) g_verify_req[n++] = *e++; g_verify_req[n] = 0; }
		if (g_verify_mode == 1) snprintf(g_verify_url, sizeof g_verify_url, "%s", url);
	}
	state = ST_VERIFY;
}

/* ---- account/password login (sorted appkey sign, optional geetest fields) ---- */
static char *pw_login_post(const char *capq)
{
	struct { char k[24]; char v[720]; int enc; } kv[24];
	int nv = 0, i, j;
	char *d, *resp;
	char salt[64], key[900], sign[33], b64[300], msg[160];
	char qs[3600], sigsrc[3700], body[3800], user_e[300], pass_e[500];
	long ts;
	unsigned char em[128];
	char plain[200];

	d = api_get("https://passport.bilibili.com/x/passport-login/web/key");
	if (!d) { snprintf(msg, sizeof msg, "%s", LX("网络错误", "network error")); goto fail; }
	{
		char *h = jstr(d, "hash", 0), *k = jstr(d, "key", 0);
		if (!h || !k) { free(h); free(k); snprintf(msg, sizeof msg, "%s", LX("获取公钥失败", "no login key")); goto fail; }
		snprintf(salt, sizeof salt, "%s", h); snprintf(key, sizeof key, "%s", k);
		free(h); free(k);
	}
	free(d); d = NULL;
	snprintf(plain, sizeof plain, "%s%s", salt, g_pw_pass);
	if (!rsa_pw_encrypt(key, (const unsigned char *)plain, (int)strlen(plain), em)) { snprintf(msg, sizeof msg, "%s", LX("密码加密失败", "RSA encrypt failed")); goto fail; }
	b64_enc(em, 128, b64);
	url_enc(g_pw_user, user_e, sizeof user_e);
	url_enc(b64, pass_e, sizeof pass_e);
	ts = (long)time(NULL);
#define KV_ADD(K, V, E) do { if (nv < 24) { snprintf(kv[nv].k, sizeof kv[nv].k, "%s", (K)); snprintf(kv[nv].v, sizeof kv[nv].v, "%s", (V)); kv[nv].enc = (E); nv++; } } while (0)
	KV_ADD("appkey", PW_APPKEY, 0);
	KV_ADD("build", "7680300", 0);
	KV_ADD("device_name", "the-damn-small-bili", 0);
	KV_ADD("device_platform", "Windows", 0);
	KV_ADD("mobi_app", "android", 0);
	KV_ADD("model", "the-damn-small-bili", 0);
	KV_ADD("password", pass_e, 1);
	KV_ADD("platform", "android", 0);
	{ char t[32]; snprintf(t, sizeof t, "%ld", ts); KV_ADD("ts", t, 0); }
	KV_ADD("username", user_e, 1);
	if (capq && capq[0]) {
		char tmp[1200]; char *p;
		snprintf(tmp, sizeof tmp, "%s", capq);
		p = tmp;
		while (*p) {
			char *amp = strchr(p, '&');
			char *eq, *nk, *nvp, *a;
			if (amp) *amp = 0;
			eq = strchr(p, '=');
			if (eq) {
				*eq = 0; nk = p; nvp = eq + 1;
				if (*nk && nk[0] != '_' && strlen(nk) < 22 && strlen(nvp) < 700) {
					for (a = nk; *a; a++) if (!(*a == '_' || isalnum((unsigned char)*a))) break;
					if (!*a) KV_ADD(nk, nvp, 1);
				}
			}
			if (!amp) break;
			p = amp + 1;
		}
	}
#undef KV_ADD
	for (i = 0; i < nv; i++) for (j = i + 1; j < nv; j++) if (strcmp(kv[j].k, kv[i].k) < 0) { char tk[24], tv[720]; int te; memcpy(tk, kv[i].k, 24); memcpy(tv, kv[i].v, 720); te = kv[i].enc; memcpy(kv[i].k, kv[j].k, 24); memcpy(kv[i].v, kv[j].v, 720); kv[i].enc = kv[j].enc; memcpy(kv[j].k, tk, 24); memcpy(kv[j].v, tv, 720); kv[j].enc = te; }
	qs[0] = 0;
	for (i = 0; i < nv; i++) {
		char e[760];
		if (kv[i].enc) snprintf(e, sizeof e, "%s", kv[i].v);
		else url_enc(kv[i].v, e, sizeof e);
		if (i) strncat(qs, "&", sizeof qs - strlen(qs) - 1);
		strncat(qs, kv[i].k, sizeof qs - strlen(qs) - 1);
		strncat(qs, "=", sizeof qs - strlen(qs) - 1);
		strncat(qs, e, sizeof qs - strlen(qs) - 1);
	}
	snprintf(sigsrc, sizeof sigsrc, "%s%s", qs, PW_APPSEC);
	md5hex(sigsrc, sign);
	snprintf(body, sizeof body, "%s&sign=%s", qs, sign);
	resp = api_post("https://passport.bilibili.com/x/passport-login/oauth2/login", body, NULL);
	if (!resp) { snprintf(msg, sizeof msg, "%s", LX("网络错误", "network error")); goto fail; }
	return resp;
fail:
	g_pw_msg[0] = 0; snprintf(g_pw_msg, sizeof g_pw_msg, "%s", msg);
	return NULL;
}

static void pw_submit(void)
{
	char *resp = NULL, *je = NULL, *du = NULL;
	char capq[1200];
	long long code;
	int had_cap;
	if ((state != ST_LOGIN && state != ST_VERIFY) || !g_pw_mode || g_pw_busy) return;
	login_edits_sync();
	g_pw_msg[0] = 0;
	if (!g_pw_user[0]) { snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("请输入账号", "enter account first")); return; }
	if (!g_pw_pass[0]) { snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("请输入密码", "enter password first")); return; }
	capq[0] = 0; had_cap = 0;
	if (g_verify_payload[0]) { snprintf(capq, sizeof capq, "%s", g_verify_payload); g_verify_payload[0] = 0; had_cap = 1; }
	g_pw_busy = 1;
	if (state == ST_VERIFY && g_verify_mode == 1) snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("正在登录...", "logging in..."));
	else snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("登录中...", "logging in..."));
	render(); bak_present();
	resp = pw_login_post(capq);
	if (!resp) {
		if (state == ST_VERIFY && g_verify_mode == 1 && g_pw_msg[0]) snprintf(g_verify_status, sizeof g_verify_status, "%s", g_pw_msg);
		goto done;
	}
	code = jnum(resp, "code", 0);
	je = jstr(resp, "message", 0);
	du = jstr(resp, "url", 0);
	if (code == 0) {
		if (du && (strstr(du, "risk/verify") || strstr(du, "tmp_token="))) {
			goto_verify(je ? je : LX("本次登录环境存在风险，需使用手机号进行验证", "Login risk detected; verify with your phone number"), du);
			free(je); goto done;
		}
		cookies_from_login_json(resp);
		if (strstr(g_cookie, "SESSDATA=")) {
			login_save_cookie(); login_check_nav(); g_login_status = 3; g_pw_msg[0] = 0; g_verify_status[0] = 0; g_verify_payload[0] = 0;
			state = ST_LOGIN; g_pw_mode = 1;
		} else snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("登录成功但响应里没 Cookie", "login ok but no cookie in reply"));
	} else if (code == -629) {
		g_verify_payload[0] = 0;
		snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("账号或密码错误", "wrong account or password"));
		if (state == ST_VERIFY) { state = ST_LOGIN; g_pw_mode = 1; }
	} else if (code == -653) snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("账号或密码不能为空", "account/password empty"));
	else if (code == -662) snprintf(g_pw_msg, sizeof g_pw_msg, "%s", LX("提交超时，请重试", "submit timeout, try again"));
	else if (code == -105 || code == -2100 || (je && strstr(je, "验证"))) {
		goto_verify(je ? je : LX("需要验证码验证", "Captcha verification required"), du ? du : "");
		if (had_cap) snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("验证未通过或已过期，请重新点“打开验证窗口”", "verification rejected or expired, open the window again"));
	} else {
		if (state == ST_VERIFY) snprintf(g_verify_status, sizeof g_verify_status, "%s %lld: %s", LX("登录失败", "login failed"), code, je ? je : "");
		else snprintf(g_pw_msg, sizeof g_pw_msg, "%s %lld: %s", LX("登录失败", "login failed"), code, je ? je : "");
	}
done:
	g_pw_busy = 0;
	free(du); free(je); free(resp);
}

static void pw_key_char(unsigned c)
{
	if (g_pw_busy) return;
	if (c == '\t') { g_pw_focus ^= 1; return; }
	if (c == '\r' || c == '\n') { pw_submit(); return; }
	{
		char *buf = g_pw_focus ? g_pw_pass : g_pw_user; int lim = g_pw_focus ? 64 : 79; int L = (int)strlen(buf);
		if (c == '\b') { if (L > 0) buf[L - 1] = 0; return; }
		if (c >= 32 && c < 127 && L < lim) { buf[L] = (char)c; buf[L + 1] = 0; }
	}
}
static void verify_key_char(unsigned c)
{
	if (c == '\r' || c == '\n') { verify_submit(); return; }
	if (c == '\b') { if (g_verify_clen > 0) g_verify_code[--g_verify_clen] = 0; return; }
	if (c >= '0' && c <= '9' && g_verify_clen < 6) { g_verify_code[g_verify_clen++] = (char)c; g_verify_code[g_verify_clen] = 0; }
}

static void verify_send(void)
{
	char *r, *tok = NULL, *gc = NULL, body[900], msg[120]; long long code;
	snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("发送中...", "sending..."));
	render(); bak_present();
	r = api_post("https://passport.bilibili.com/x/safecenter/captcha/pre", "source=risk", NULL);
	if (!r) { snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("网络错误", "network error")); return; }
	tok = jstr(r, "recaptcha_token", 0); gc = jstr(r, "gee_challenge", 0);
	if (!tok || !gc) { free(r); free(tok); free(gc); snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("验证码初始化失败", "captcha init failed")); return; }
	free(r);
	{
		char t_e[200], k_e[200], c_e[200];
		url_enc(g_verify_tmp, t_e, sizeof t_e); url_enc(tok, k_e, sizeof k_e); url_enc(gc, c_e, sizeof c_e);
		snprintf(body, sizeof body, "tmp_code=%s&sms_type=loginTelCheck&recaptcha_token=%s&gee_challenge=%s&gee_validate=&gee_seccode=", t_e, k_e, c_e);
	}
	r = api_post("https://passport.bilibili.com/x/safecenter/common/sms/send", body, NULL);
	code = r ? jnum(r, "code", 0) : -1;
	if (r && code == 0) {
		char *ck = jstr(r, "captcha_key", 0);
		if (ck) { snprintf(g_verify_key, sizeof g_verify_key, "%s", ck); free(ck); }
		snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("验证码已发送", "code sent"));
	} else {
		char *m = r ? jstr(r, "message", 0) : NULL;
		snprintf(msg, sizeof msg, "%s", m ? m : "");
		snprintf(g_verify_status, sizeof g_verify_status, "%s: %s %lld %s", LX("发送失败", "send failed"), code >= 0 ? "" : "", code, msg);
		free(m);
	}
	free(tok); free(gc); free(r);
}
static void verify_submit(void)
{
	char *r, t_e[200], k_e[200], q_e[200], c_e[200], body[900];
	long long code;
	if (g_verify_clen < 4) { snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("请先输入验证码", "enter the code first")); return; }
	if (!g_verify_key[0]) { snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("请先点发送验证码", "tap send code first")); return; }
	snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("验证中...", "verifying..."));
	render(); bak_present();
	url_enc(g_verify_tmp, t_e, sizeof t_e); url_enc(g_verify_key, k_e, sizeof k_e); url_enc(g_verify_req, q_e, sizeof q_e); url_enc(g_verify_code, c_e, sizeof c_e);
	snprintf(body, sizeof body, "tmp_code=%s&captcha_key=%s&type=loginTelCheck&code=%s&request_id=%s&source=risk", t_e, k_e, c_e, q_e);
	r = api_post("https://passport.bilibili.com/x/safecenter/login/tel/verify", body, NULL);
	code = r ? jnum(r, "code", 0) : -1;
	if (r && code == 0) {
		char *ex = jstr(r, "code", 0); /* data.code shadows root; take the last "code":"<hex>" */
		char *p, *ex2 = NULL;
		for (p = r; (p = strstr(p, "\"code\":")) != NULL; p += 7) { char *q = jstr(p, "code", 0); if (q) { free(ex2); ex2 = q; } }
		free(ex);
		if (ex2) {
			char eb[300]; url_enc(ex2, eb, sizeof eb);
			free(r);
			snprintf(body, sizeof body, "source=risk&code=%s", eb);
			r = api_post("https://passport.bilibili.com/x/passport-login/web/exchange_cookie", body, NULL);
			code = r ? jnum(r, "code", 0) : -1;
			if (r && code == 0) {
				char *u = jstr(r, "url", 0);
				if (u) {
					const char *names[5] = { "SESSDATA", "bili_jct", "DedeUserID", "DedeUserID__ckMd5", "sid" };
					char out[900]; int o = 0, i; out[0] = 0;
					for (i = 0; i < 5; i++) {
						char pat[40]; const char *q, *e; snprintf(pat, sizeof pat, "%s=", names[i]);
						if ((q = strstr(u, pat)) != NULL && (q == u || q[-1] == '?' || q[-1] == '&')) {
							e = q; while (*e && *e != '&' && *e != '#' && o < (int)sizeof out - 3) out[o++] = *e++;
							out[o++] = ';'; out[o++] = ' ';
						}
					}
					out[o] = 0;
					if (strstr(out, "SESSDATA=")) {
						snprintf(g_cookie, sizeof g_cookie, "%s", out);
						login_save_cookie(); login_check_nav(); g_login_status = 3; g_pw_mode = 1; state = ST_LOGIN; g_pw_msg[0] = 0;
					} else snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("响应里没 Cookie", "no cookie in reply"));
					free(u);
				}
			} else snprintf(g_verify_status, sizeof g_verify_status, "%s %lld", LX("换取 Cookie 失败", "exchange failed"), code);
			free(ex2);
		} else snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("没拿到交换码", "no exchange code"));
	} else {
		char *m = r ? jstr(r, "message", 0) : NULL;
		snprintf(g_verify_status, sizeof g_verify_status, "%s %lld: %s", LX("验证失败", "verify failed"), code, m ? m : "");
		free(m);
	}
	free(r);
}

static void draw_verify(void)
{
	int en = (g_lang == 3 || g_lang == 4 || g_lang == 5);
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 2, C_ACC);
	if (g_verify_mode == 1) {
#if defined(PLAT_WIN)
		int half = (FBW - 44) / 2;
		text(16, 14, LX("需要验证", "Captcha required"), C_ACC, 2);
		text_wrap(16, 70, FBW - 32, LX("哔哩哔哩服务器要求先过极验滑动拼图，才允许密码登录：", "Bilibili demands a Geetest slide puzzle before login:"), C_DIM, 1, 3);
		text_wrap(16, 140, FBW - 32, g_verify_msg, 0xff6b6b, 2, 4);
		text_wrap(16, 240, FBW - 32, LX("点下面的按钮，会弹出一个浏览器窗口加载哔哩哔哩的验证码页面；在弹窗里拖完拼图，这里会自动拿结果继续登录。", "Tap the button below. It opens the bilibili verify page in a browser window. Finish the puzzle there and this app logs in automatically."), C_FG, 1, 7);
		fill(16, 450, FBW - 32, 2, 0x333333);
		text_wrap(16, 468, FBW - 32, g_verify_status[0] ? g_verify_status : (LX("还没打开验证窗口", "No window opened yet")), g_verify_status[0] ? C_ACC : C_DIM, 1, 5);
		fill(16, 520, FBW - 32, 54, C_ACC);
		text(16 + (FBW - 32 - text_w(LX("打开验证窗口", "Open verify window"), 1)) / 2, 538, LX("打开验证窗口", "Open verify window"), 0xffffff, 1);
		fill(16, 590, half, 50, C_SEL);
		text(16 + (half - text_w(LX("刷新验证", "New captcha"), 1)) / 2, 607, LX("刷新验证", "New captcha"), C_FG, 1);
		fill(28 + half, 590, half, 50, 0x444444);
		text(28 + half + (half - text_w(LX("去扫码登录", "QR login"), 1)) / 2, 607, LX("去扫码登录", "QR login"), C_FG, 1);
		text(16, FBH - 30, LX("ESC 返回密码登录", "ESC to go back"), C_DIM, 1);
#else
		text(16, 14, LX("需要验证", "Captcha required"), C_ACC, 2);
		text_wrap(16, 90, FBW - 32, g_verify_msg, 0xff6b6b, 2, 4);
		text_wrap(16, 240, FBW - 32, LX("请改用扫码登录。", "Use QR login on the other tab."), C_FG, 1, 4);
		text(16, FBH - 30, LX("ESC 返回密码登录", "ESC to go back"), C_DIM, 1);
#endif
		return;
	}
	text(16, 14, LX("账号验证", "Verify"), C_ACC, 2);
	text_wrap(16, 70, FBW - 32, g_verify_msg, C_FG, 1, 6);
	text(16, 220, LX("请输入手机收到的验证码", "SMS code sent to your phone"), C_DIM, 1);
	fill(16, 260, FBW - 32, 56, C_CARD);
	fill(16, 315, FBW - 32, 2, C_ACC);
	{
		char show[20]; int i;
		for (i = 0; i < g_verify_clen; i++) show[i] = g_verify_code[i];
		show[g_verify_clen] = 0;
		text(30, 276, show[0] ? show : "------", show[0] ? C_FG : C_DIM, 2);
	}
	fill(16, 340, (FBW - 44) / 2, 48, C_SEL);
	text(16 + ((FBW - 44) / 2 - text_w(LX("发送验证码", "Send code"), 1)) / 2, 356, LX("发送验证码", "Send code"), C_FG, 1);
	fill(28 + (FBW - 44) / 2, 340, (FBW - 44) / 2, 48, C_ACC);
	text(28 + (FBW - 44) / 2 + ((FBW - 44) / 2 - text_w(LX("确认", "Confirm"), 1)) / 2, 356, LX("确认", "Confirm"), 0xffffff, 1);
	text_wrap(16, 420, FBW - 32, g_verify_status, C_DIM, 1, 4);
	text(16, FBH - 30, LX("ESC 返回密码登录", "ESC to go back"), C_DIM, 1);
}

static int verify_tick(void)
{
	if (sms_tick()) return 1;
#ifdef PLAT_WIN
	if (state == ST_VERIFY && g_verify_mode == 1 && !g_pw_busy) {
		if (g_verify_got) {
			g_verify_got = 0; g_verify_closed = 0;
			snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("验证通过，正在登录...", "captcha passed, logging in..."));
			render(); bak_present();
			g_pw_busy = 0;
			pw_submit();
			return 1;
		}
		if (g_verify_closed) {
			g_verify_closed = 0;
			snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("验证窗口已关闭", "verify window closed"));
			return 1;
		}
	}
#endif
	return 0;
}

/* ---------------- SMS code login (web flow: geetest in browser -> sms/send -> login/sms) ---------------- */
static void sms_dec(const char *s, char *o, int omax)
{
	int n = 0;
	while (*s && n < omax - 1) {
		if (*s == '%' && s[1] && s[2]) {
			int h1 = -1, h2 = -1; char a = s[1], b = s[2];
			h1 = (a >= '0' && a <= '9') ? a - '0' : ((a >= 'a' && a <= 'f') ? a - 'a' + 10 : ((a >= 'A' && a <= 'F') ? a - 'A' + 10 : -1));
			h2 = (b >= '0' && b <= '9') ? b - '0' : ((b >= 'a' && b <= 'f') ? b - 'a' + 10 : ((b >= 'A' && b <= 'F') ? b - 'A' + 10 : -1));
			if (h1 >= 0 && h2 >= 0) { o[n++] = (char)(h1 * 16 + h2); s += 3; continue; }
		}
		if (*s == '+') { o[n++] = ' '; s++; continue; }
		o[n++] = *s++;
	}
	o[n] = 0;
}

static void sms_qval(const char *q, const char *key, char *out, int n)
{
	char pat[40];
	const char *p, *e;
	int L;
	out[0] = 0;
	if (!q || !key) return;
	snprintf(pat, sizeof pat, "%s=", key);
	p = q;
	while ((p = strstr(p, pat)) != NULL) {
		if (p == q || p[-1] == '&' || p[-1] == '?') break;
		p += strlen(pat);
	}
	if (!p) return;
	p += strlen(pat);
	e = p; while (*e && *e != '&' && *e != ' ' && *e != '\r' && *e != '\n') e++;
	L = (int)(e - p);
	if (L > 500) L = 500;
	{ char tmp[520]; if (L >= (int)sizeof tmp) L = (int)sizeof tmp - 1; memcpy(tmp, p, (size_t)L); tmp[L] = 0; sms_dec(tmp, out, n); }
}

#if defined(PLAT_WIN)
static int sms_file_exists(const char *p) { return p && p[0] && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }

static void browser_open_url(const char *loc)
{
	char pf[300] = "", pf86[300] = "", la[300] = "", ad[300] = "", exe[700], cmd[2900];
	const char *e;
	int k, found = 0;
	if ((e = getenv("ProgramFiles"))) snprintf(pf, sizeof pf, "%s", e);
	if ((e = getenv("ProgramFiles(x86)"))) snprintf(pf86, sizeof pf86, "%s", e);
	if ((e = getenv("LOCALAPPDATA"))) snprintf(la, sizeof la, "%s", e);
	if ((e = getenv("APPDATA"))) snprintf(ad, sizeof ad, "%s", e);
	{
		const char *paths[][2] = {
			{ pf,   "\\Microsoft\\Edge\\Application\\msedge.exe" },
			{ pf86, "\\Microsoft\\Edge\\Application\\msedge.exe" },
			{ pf,   "\\Google\\Chrome\\Application\\chrome.exe" },
			{ pf86, "\\Google\\Chrome\\Application\\chrome.exe" },
			{ la,   "\\Google\\Chrome\\Application\\chrome.exe" },
			{ pf86, "\\360se6\\Application\\360se.exe" },
			{ pf,   "\\360se6\\Application\\360se.exe" },
			{ ad,   "\\360se6\\Application\\360se.exe" },
			{ pf86, "\\360Chrome\\Chrome\\Application\\360chrome.exe" },
			{ pf,   "\\360Chrome\\Chrome\\Application\\360chrome.exe" },
			{ la,   "\\360chrome\\Chrome\\Application\\360chrome.exe" },
			{ pf86, "\\Tencent\\QQBrowser\\QQBrowser.exe" },
			{ pf,   "\\Tencent\\QQBrowser\\QQBrowser.exe" },
			{ pf86, "\\Mozilla Firefox\\firefox.exe" }
		};
		for (k = 0; k < (int)(sizeof paths / sizeof paths[0]); k++) {
			if (!paths[k][0][0]) continue;
			snprintf(exe, sizeof exe, "%s%s", paths[k][0], paths[k][1]);
			if (!sms_file_exists(exe)) continue;
			if (strstr(exe, "firefox.exe")) snprintf(cmd, sizeof cmd, "\"%s\"", loc);
			else snprintf(cmd, sizeof cmd, "--app=\"%s\" --window-size=460,640 --disable-features=Translate", loc);
			found = 1; break;
		}
		if (!found) { exe[0] = 0; cmd[0] = 0; found = 3; }
		{
			HINSTANCE hi;
			if (found == 3) hi = ShellExecuteA(NULL, "open", loc, NULL, NULL, SW_SHOWNORMAL);
			else hi = ShellExecuteA(NULL, "open", exe, cmd, NULL, SW_SHOWNORMAL);
			if ((INT_PTR)hi <= 32) {
				hi = ShellExecuteA(NULL, "open", loc, NULL, NULL, SW_SHOWNORMAL);
				if ((INT_PTR)hi <= 32) snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("启动浏览器失败", "cannot start browser"));
			}
		}
	}
}

static void sms_clean_tel(void)
{
	char raw[160], out[32]; int i = 0, j = 0;
	snprintf(raw, sizeof raw, "%s", g_sms_tel);
	while (raw[i] && j < 20) {
		unsigned char c = (unsigned char)raw[i];
		if (c >= '0' && c <= '9') { out[j++] = (char)c; i++; continue; }
		if (c == 0xEF && (unsigned char)raw[i + 1] == 0xBC && (unsigned char)raw[i + 2] >= 0x90 && (unsigned char)raw[i + 2] <= 0x99) {
			out[j++] = (char)('0' + ((unsigned char)raw[i + 2] - 0x90)); i += 3; continue;
		}
		i++;
	}
	out[j] = 0;
	if (j == 13 && out[0] == '8' && out[1] == '6') { memmove(out, out + 2, 12); j = 11; }
	snprintf(g_sms_tel, sizeof g_sms_tel, "%s", out);
}

#if defined(PLAT_WIN)
static void sms_log(const char *fmt, ...)
{
	char path[700], line[2400]; const char *ad = getenv("APPDATA"); FILE *f; va_list ap;
	if (!ad || !ad[0]) return;
	snprintf(path, sizeof path, "%s\\dmsbili-sms.log", ad);
	f = fopen(path, "a");
	if (!f) return;
	fprintf(f, "[%s] ", __DATE__);
	{
		SYSTEMTIME st; GetLocalTime(&st);
		fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	}
	va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap);
	fputs(line, f); fputc('\n', f); fclose(f);
}
static int sms_fetch_captcha(void)
{
	char *js = api_get("https://passport.bilibili.com/x/passport-login/captcha?source=main_web");
	char *tok, *gt, *ch; const char *off;
	if (!js) return -1;
	tok = jstr(js, "token", 0);
	off = strstr(js, "\"geetest\":{");
	if (!off) { free(tok); free(js); return -2; }
	{ int o = (int)(off - js); gt = jstr(js, "gt", o); ch = jstr(js, "challenge", o); }
	if (!tok || !gt || !ch) { free(tok); free(gt); free(ch); free(js); return -2; }
	snprintf(g_sms_tok, sizeof(g_sms_tok), "%s", tok);
	snprintf(g_sms_gt, sizeof(g_sms_gt), "%s", gt);
	snprintf(g_sms_ch, sizeof(g_sms_ch), "%s", ch);
	sms_log("captcha token=%s gt=%s challenge=%s", g_sms_tok, g_sms_gt, g_sms_ch);
	free(tok); free(gt); free(ch); free(js);
	return 0;
}
#endif

static void sms_send_with(const char *ch, const char *va, const char *se)
{
	char ce[600], ve[600], se2[700], te[200], body[2400], *r;
	sms_clean_tel();
	long long code; char msg[160] = "";
	url_enc(ch, ce, sizeof ce); url_enc(va, ve, sizeof ve); url_enc(se, se2, sizeof se2); url_enc(g_sms_tok, te, sizeof te);
	snprintf(body, sizeof body, "source=main_web&tel=%s&cid=86&go_url=https%%3A%%2F%%2Fwww.bilibili.com&token=%s&challenge=%s&validate=%s&seccode=%s", g_sms_tel, te, ce, ve, se2);
	g_sms_done = 0; g_sms_ack[0] = 0;
	g_pw_busy = 1; snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("正在发送短信验证码...", "sending code..."));
	if (on_ui()) { render(); bak_present(); }
#ifdef PLAT_WIN
	sms_log("sms/send tel=[%s] body=%s", g_sms_tel, body);
#endif
	r = api_post("https://passport.bilibili.com/x/passport-login/web/sms/send", body, NULL);
	g_pw_busy = 0;
	if (!r) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("网络错误", "network error"));
#ifdef PLAT_WIN
		sms_log("sms/send response=NULL");
#endif
		snprintf(g_sms_ack, sizeof g_sms_ack, "%s", g_sms_msg); g_sms_ui_dirty = 1; g_sms_done = 1;
		return; }
	code = jnum(r, "code", -1);
#ifdef PLAT_WIN
	sms_log("sms/send response=%s", r ? r : "(null)");
#endif
	if (code == 0) {
		char *ck = jstr(r, "captcha_key", 0);
		if (ck) { snprintf(g_sms_key, sizeof g_sms_key, "%s", ck); free(ck); }
		snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("短信验证码已发送，请查收", "SMS code sent, check your phone"));
		g_sms_focus = 1; g_sms_cd = 60; g_sms_cd_t = (int)time(NULL); g_sms_cd_shown = -1;
	} else {
		char *m = jstr(r, "message", 0);
		if (m) snprintf(msg, sizeof msg, "%s", m);
		free(m);
		if (code == 2400 || code == 2406 || code == -105) snprintf(g_sms_msg, sizeof g_sms_msg, "%s %lld: %s", LX("拼图校验失败/过期，请重新点发送验证码", "puzzle expired/changed, tap send again"), code, msg);
		else if (msg[0]) snprintf(g_sms_msg, sizeof g_sms_msg, "%s %lld: %s", LX("发送失败", "send failed"), code, msg);
		else snprintf(g_sms_msg, sizeof g_sms_msg, "%s %lld: %.70s", LX("发送失败", "send failed"), code, r);
	}
	snprintf(g_sms_ack, sizeof g_sms_ack, "%s", g_sms_msg); g_sms_ui_dirty = 1; g_sms_done = 1;
#ifdef PLAT_WIN
	sms_log("sms/send final msg=%s", g_sms_msg);
#endif
	free(r);
}

static void sms_request(void)
{
	int en = g_lang >= 3;
	if (g_pw_busy) return;
	login_edits_sync();
	{
		int left = g_sms_cd - ((int)time(NULL) - g_sms_cd_t);
		if (left > 0) { snprintf(g_sms_msg, sizeof g_sms_msg, LX("请等待 %d 秒后再重新发送", "wait %d seconds before resending"), left); return; }
	}
	sms_clean_tel();
	if (strlen(g_sms_tel) != 11 || g_sms_tel[0] != '1') { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("请输入 11 位大陆手机号（1 开头）", "enter an 11-digit mainland phone number")); return; }
	g_pw_busy = 1; g_sms_msg[0] = 0; snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("正在获取极验拼图...", "fetching captcha..."));
	render(); bak_present();
	{
		int rc = sms_fetch_captcha();
		g_pw_busy = 0;
		if (rc != 0) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", rc == -1 ? LX("网络错误", "network error") : LX("验证码初始化失败", "captcha init failed")); return; }
	}
	if (px_start(NULL) != 0) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("本地服务器启动失败", "local server failed")); return; }
	{
		char loc[120];
		snprintf(loc, sizeof loc, "http://127.0.0.1:%d/gt", g_px_port);
		g_verify_got = 0; g_verify_closed = 0; g_sms_done = 0; g_sms_ack[0] = 0; g_sms_wait = 1;
		snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("已打开浏览器验证窗口，请完成拼图…", "browser opened, finish the puzzle there..."));
#ifdef PLAT_WIN
		sms_log("open browser %s", loc);
#endif
		browser_open_url(loc);
	}
}

static void sms_submit(void)
{
	char *r, tk[300], body[1200], msg[160] = "";
	long long code;
	int en = g_lang >= 3;
	if (g_pw_busy) return;
	login_edits_sync();
	sms_clean_tel();
	if (strlen(g_sms_tel) != 11 || g_sms_tel[0] != '1') { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("请输入 11 位大陆手机号（1 开头）", "enter an 11-digit mainland phone number")); return; }
	if (strlen(g_sms_code) < 4) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("请先输入短信验证码", "enter the SMS code first")); return; }
	if (!g_sms_key[0]) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("请先点发送验证码", "tap send code first")); return; }
	url_enc(g_sms_key, tk, sizeof tk);
	snprintf(body, sizeof body, "source=main_web&captcha_key=%s&cid=86&tel=%s&code=%s&go_url=https%%3A%%2F%%2Fwww.bilibili.com", tk, g_sms_tel, g_sms_code);
	g_pw_busy = 1; snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("正在登录...", "logging in..."));
	render(); bak_present();
	r = api_post("https://passport.bilibili.com/x/passport-login/web/login/sms", body, NULL);
	if (!r) { g_pw_busy = 0; snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("网络错误", "network error")); return; }
	code = jnum(r, "code", -1);
	if (code == 0) {
		cookies_from_login_json(r);
		login_grab_cookies();
		if (!g_cookie[0]) {
			char *gu2 = jstr(r, "url", 0);
			if (gu2 && gu2[0]) { unsigned char *x = win_http(gu2, "Referer: https://www.bilibili.com/\r\n", NULL); if (x) free(x); }
			free(gu2);
			login_grab_cookies();
		}
		if (strstr(g_cookie, "SESSDATA=")) {
			login_save_cookie(); login_check_nav();
			g_login_status = 3; g_sms_key[0] = 0; g_sms_code[0] = 0; g_sms_msg[0] = 0; g_sms_wait = 0;
			state = ST_LOGIN; g_pw_mode = 2;
		} else snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("登录成功但没抓到 Cookie，请重试", "login ok but no cookie captured, try again"));
	} else {
		char *m = jstr(r, "message", 0);
		if (m) snprintf(msg, sizeof msg, "%s", m);
		free(m);
		snprintf(g_sms_msg, sizeof g_sms_msg, "%s %lld: %s", LX("登录失败", "login failed"), code, msg);
	}
	free(r);
	g_pw_busy = 0;
}

static int sms_tick(void)
{
	if (g_sms_ui_dirty) { g_sms_ui_dirty = 0; if (state == ST_LOGIN && g_pw_mode == 2) return 1; }
	if (g_sms_cd > 0) {
		int left = g_sms_cd - ((int)time(NULL) - g_sms_cd_t);
		if (left < 0) left = 0;
		if (left != g_sms_cd_shown) { g_sms_cd_shown = left; if (state == ST_LOGIN && g_pw_mode == 2) return 1; }
	}
	if (g_sms_wait && !g_pw_busy) {
		if (g_verify_got) {
			char ch[300] = "", va[600] = "", se[700] = "";
#ifdef PLAT_WIN
			sms_log("sms_tick consume got state=%d mode=%d wait=%d", state, g_pw_mode, g_sms_wait);
#endif
			g_verify_got = 0; g_verify_closed = 0; g_sms_wait = 0;
			sms_qval(g_verify_payload, "challenge", ch, sizeof ch);
			sms_qval(g_verify_payload, "validate", va, sizeof va);
			sms_qval(g_verify_payload, "seccode", se, sizeof se);
#ifdef PLAT_WIN
			sms_log("parsed challenge=[%s] validate=[%s] seccode=[%s]", ch, va, se);
#endif
			if (ch[0] && va[0] && se[0]) sms_send_with(ch, va, se);
			else {
				snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("拼图结果异常，请重新点发送验证码", "bad captcha result, tap send again"));
				snprintf(g_sms_ack, sizeof g_sms_ack, "%s", g_sms_msg); g_sms_done = 1;
			}
			return 1;
		}
		if (g_verify_closed) {
			g_verify_closed = 0; g_sms_wait = 0;
			snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("验证窗口已关闭", "verify window closed"));
			snprintf(g_sms_ack, sizeof g_sms_ack, "%s", g_sms_msg); g_sms_done = 1;
			return 1;
		}
	}
	return 0;
}
#else
static void sms_request(void) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("验证码登录仅 Windows 版可用", "SMS login is Windows-only")); }
static void sms_submit(void) { snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("验证码登录仅 Windows 版可用", "SMS login is Windows-only")); }
static int sms_tick(void) { return 0; }
#endif

static void sms_key_char(unsigned c)
{
	if (g_pw_busy) return;
	if (c == '\t') { g_sms_focus ^= 1; return; }
	if (c == '\r' || c == '\n') { if (g_sms_focus == 0) sms_request(); else sms_submit(); return; }
	if (g_sms_focus == 0) {
		int L = (int)strlen(g_sms_tel);
		if (c == '\b') { if (L > 0) g_sms_tel[L - 1] = 0; return; }
		if (c >= '0' && c <= '9' && L < 11) { g_sms_tel[L] = (char)c; g_sms_tel[L + 1] = 0; }
	} else {
		int L = (int)strlen(g_sms_code);
		if (c == '\b') { if (L > 0) g_sms_code[L - 1] = 0; return; }
		if (c >= '0' && c <= '9' && L < 6) { g_sms_code[L] = (char)c; g_sms_code[L + 1] = 0; }
	}
}

static int login_tick(void)
{
	int now = (int)time(NULL);
	char url[220], *d;
	if (state != ST_LOGIN || g_lang_sheet) return 0;
	if (g_pw_mode || g_login_status >= 2) return 0;
	if (now - g_login_last < 2) return 0;
	g_login_last = now;
	if (g_login_qr_url[0] && now - g_login_gen_t > 175) { g_login_status = 2; return 1; }
	if (!g_login_key[0]) return 0;
	snprintf(url, sizeof url, "https://passport.bilibili.com/x/passport-login/web/qrcode/poll?qrcode_key=%s", g_login_key);
	d = api_get(url);
	if (!d) return 0;
	if (strstr(d, "\"code\":86101")) { /* not scanned yet */ }
	else if (strstr(d, "\"code\":86090")) { g_login_status = 1; }
	else if (strstr(d, "\"code\":86038")) { g_login_status = 2; }
	else if (strstr(d, "\"code\":0") && strstr(d, "\"data\":{")) {
#ifdef PLAT_WIN
		login_grab_cookies();
		if (!g_cookie[0]) {
			char *gu = jstr(d, "url", 0);
			if (gu && gu[0]) { unsigned char *x = win_http(gu, NULL, NULL); free(x); }
			free(gu);
			login_grab_cookies();
		}
#endif
		if (g_cookie[0]) { login_save_cookie(); login_check_nav(); g_login_status = 3; g_login_last = 0; }
		else { g_login_status = 4; snprintf(g_login_msg, sizeof g_login_msg, "%s", LX("登录成功但没拿到 Cookie", "logged in but cookie save failed")); }
	}
	free(d);
	return 1;
}
static void draw_login(void)
{
	static unsigned char mat[49 * 49];
	int n = 0, i, j, x0 = 0, y0 = 200, sc, bs = 0;
	int en = (g_lang == 3 || g_lang == 4 || g_lang == 5);
	int th = (FBW - 40) / 2, fx, fw, bx;
	login_form_geo(&fx, &fw);
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 2, C_ACC);
	text(16, 14, "bilibili", C_ACC, 2);
	if (g_login_status == 3) {
		text(40, 260, LX("登录成功", "Logged in"), C_ACC, 2);
		if (g_login_uname[0]) text(40, 320, g_login_uname, C_FG, 2);
		text(40, 420, LX("点击任意处返回", "tap to continue"), C_DIM, 1);
		return;
	}
	/* tabs: scan QR | account + password | SMS code */
	{
		int tw3 = (fw - 8) / 3, tx0 = fx, tx1 = fx + tw3 + 4, tx2 = tx1 + tw3 + 4, w3;
		const char *l0 = LX("扫码登录", "QR scan"), *l1 = LX("账号密码", "Password"), *l2 = LX("验证码登录", "SMS code");
		fill(tx0, 92, tw3, 40, g_pw_mode == 0 ? C_ACC : C_SEL);
		fill(tx1, 92, tw3, 40, g_pw_mode == 1 ? C_ACC : C_SEL);
		fill(tx2, 92, tw3, 40, g_pw_mode == 2 ? C_ACC : C_SEL);
		w3 = text_w(l0, 1); text(tx0 + (tw3 - w3) / 2, 105, l0, g_pw_mode == 0 ? 0xffffff : C_FG, 1);
		w3 = text_w(l1, 1); text(tx1 + (tw3 - w3) / 2, 105, l1, g_pw_mode == 1 ? 0xffffff : C_FG, 1);
		w3 = text_w(l2, 1); text(tx2 + (tw3 - w3) / 2, 105, l2, g_pw_mode == 2 ? 0xffffff : C_FG, 1);
	}
	if (g_pw_mode == 2) {
		char show[16] = { 0 };
		int cw2 = fw - 164 - 12, bxx = fx + fw - 164;
		text(fx, 150, LX("手机号（中国大陆 +86）", "Phone (+86)"), C_DIM, 1);
		fill(fx, 176, fw, 48, C_CARD);
		fill(fx, 176, fw, g_sms_focus == 0 ? 2 : 1, g_sms_focus == 0 ? C_ACC : C_SEL);
		if (g_sms_focus == 0) fill(fx, 223, fw, 1, C_ACC);
		if (!g_ed_ok) text(fx + 10, 192, g_sms_tel[0] ? g_sms_tel : (LX("点这里输入 11 位手机号", "type 11 digits")), g_sms_tel[0] ? C_FG : 0x55606c, 1);
		text(fx, 240, LX("短信验证码", "SMS code"), C_DIM, 1);
		fill(fx, 266, cw2, 48, C_CARD);
		fill(fx, 266, cw2, g_sms_focus == 1 ? 2 : 1, g_sms_focus == 1 ? C_ACC : C_SEL);
		if (g_sms_focus == 1) fill(fx, 313, cw2, 1, C_ACC);
		{
			int k; size_t L = strlen(g_sms_code);
			for (k = 0; k < (int)L; k++) { show[k] = g_sms_code[k]; show[k + 1] = 0; }
			if (!g_ed_ok) text(fx + 10, 282, g_sms_code[0] ? show : (LX("输入验证码", "6 digits")), g_sms_code[0] ? C_FG : 0x55606c, 2);
		}
		{
			char sb[40]; int left = g_sms_cd - ((int)time(NULL) - g_sms_cd_t);
			int busy_send = g_sms_wait && g_pw_busy;
			if (left < 0) left = 0;
			if (left > 0) snprintf(sb, sizeof sb, LX("%ds 后重发", "Resend %ds"), left);
			else if (busy_send) snprintf(sb, sizeof sb, "%s", LX("发送中...", "Sending..."));
			else if (g_sms_wait) snprintf(sb, sizeof sb, "%s", LX("等待拼图...", "Waiting..."));
			else snprintf(sb, sizeof sb, "%s", LX("发送验证码", "Send code"));
			fill(bxx, 266, 164, 48, (left > 0 || g_sms_wait || busy_send) ? C_SEL : C_ACC);
			text(bxx + (164 - text_w(sb, 1)) / 2, 282, sb, (left > 0 || g_sms_wait || busy_send) ? C_DIM : 0xffffff, 1);
		}
		fill(fx, 336, fw, 52, g_pw_busy ? C_SEL : C_ACC);
		{
			const char *lb = g_pw_busy ? (LX("请稍候...", "Please wait...")) : (LX("登录 / 注册", "Log in / Register"));
			text(fx + (fw - text_w(lb, 2)) / 2, 351, lb, g_pw_busy ? C_DIM : 0xffffff, 2);
		}
		text_wrap(fx, 408, fw, g_sms_msg, C_ACC, 1, 5);
		text(fx, FBH - 46, LX("Tab 切换输入框  Enter 发送/登录", "Tab: switch box   Enter: send / log in"), C_DIM, 1);
		text(fx, FBH - 26, LX("点发送会弹浏览器窗口过滑块拼图", "Send opens a browser window for the slide puzzle"), C_DIM, 1);
		return;
	}
	if (g_pw_mode) {
		text(fx, 154, LX("账号（手机号 / 邮箱）", "Account (phone / email)"), C_DIM, 1);
		fill(fx, 180, fw, 48, C_CARD);
		fill(fx, 180, fw, g_pw_focus == 0 ? 2 : 1, g_pw_focus == 0 ? C_ACC : C_SEL);
		if (g_pw_focus == 0) fill(fx, 227, fw, 1, C_ACC);
		if (!g_ed_ok) text(fx + 10, 196, g_pw_user[0] ? g_pw_user : (LX("点这里，然后直接打字", "tap here and type")), g_pw_user[0] ? C_FG : 0x55606c, 1);
		text(fx, 246, LX("密码", "Password"), C_DIM, 1);
		fill(fx, 272, fw, 48, C_CARD);
		fill(fx, 272, fw, g_pw_focus == 1 ? 2 : 1, g_pw_focus == 1 ? C_ACC : C_SEL);
		if (g_pw_focus == 1) fill(fx, 319, fw, 1, C_ACC);
		{
			char mask[80]; int L = (int)strlen(g_pw_pass); size_t k;
			if (L > 60) L = 60;
			for (k = 0; k < (size_t)L; k++) mask[k] = '*';
			mask[L] = 0;
			if (!g_ed_ok) text(fx + 10, 288, L ? mask : (LX("点这里，然后直接打字", "tap here and type")), L ? C_FG : 0x55606c, 1);
		}
		fill(fx, 346, fw, 52, g_pw_busy ? C_SEL : C_ACC);
		text(fx + (fw - text_w(g_pw_busy ? (LX("登录中...", "Logging in...")) : (LX("登录", "Log in")), 2)) / 2, 361, g_pw_busy ? (LX("登录中...", "Logging in...")) : (LX("登录", "Log in")), g_pw_busy ? C_DIM : 0xffffff, 2);
		text_wrap(fx, 420, fw, g_pw_msg, 0xff6b6b, 1, 4);
		text(fx, FBH - 46, LX("Tab 切换输入框  Enter 登录", "Tab: switch box   Enter: log in"), C_DIM, 1);
		text(fx, FBH - 26, LX("点左上角返回", "tap top-left to go back"), C_DIM, 1);
		return;
	}

	text(16, 144, LX("用哔哩哔哩 App 扫码登录", "Scan with bilibili app to log in"), C_FG, 1);
	if (!g_login_qr_url[0]) {
		text_wrap(24, 300, FBW - 48, g_login_msg[0] ? g_login_msg : "QR failed", 0xff6b6b, 1, 3);
		text(16, FBH - 30, LX("点左上角返回", "tap to go back"), C_DIM, 1);
		return;
	}
	n = qr_make(g_login_qr_url, mat);
	if (n > 0) {
		sc = 343 / n; if (sc < 1) sc = 1;
		bs = n * sc;
		x0 = (FBW - bs) / 2;
		fill(x0 - 14, y0 - 14, bs + 28, bs + 28, 0xffffff);
		for (i = 0; i < n; i++) for (j = 0; j < n; j++) if (mat[i * n + j]) fill(x0 + j * sc, y0 + i * sc, sc, sc, 0x000000);
	}
	{
		const char *msg; unsigned long c = C_DIM;
		if (g_login_status == 0) msg = LX("请使用哔哩哔哩 App 扫描二维码", "Waiting for scan...");
		else if (g_login_status == 1) { msg = LX("已扫码，请在手机上确认登录", "Scanned, confirm on phone"); c = C_ACC; }
		else if (g_login_status == 2) { msg = LX("二维码已过期，点击屏幕刷新", "QR expired, tap to refresh"); c = 0xff6b6b; }
		else msg = g_login_msg;
		text_wrap(20, y0 + bs + 44, FBW - 40, msg, c, 1, 3);
	}
	text(16, FBH - 30, LX("点左上角返回", "tap top-left to go back"), C_DIM, 1);
}
#endif /* !PLAT_ANDROID */

static double nowsec(void)
{
#ifdef PLAT_WIN
	return (double)GetTickCount() / 1000.0;
#else
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
#endif
}

/* shared live playUrl fetch (web -> FLV, h5 -> HLS m3u8) */
static char *live_playurl_fetch(long long roomid, int hls)
{
	char url[512], *js, *p, *u;
	snprintf(url, sizeof url, "https://api.live.bilibili.com/room/v1/Room/playUrl?cid=%lld&qn=10000&platform=%s", roomid, hls ? "h5" : "web");
	js = api_get_ref(url, "https://live.bilibili.com/");
	if (!js) return NULL;
	p = strstr(js, "\"durl\":[");
	if (!p) { free(js); return NULL; }
	u = jstr(p, "url", 0);
	free(js);
	if (u && (!strncmp(u, "http://", 7) || !strncmp(u, "https://", 8))) return u;
	free(u);
	return NULL;
}

#ifdef PLAT_WIN
/* ======================================================================
 * windows playback without ffmpeg: Media Foundation SourceReader (the
 * decoder that ships with windows, or any HEVC/H264 decoder installed for
 * MF / the OS) + a tiny localhost http proxy.
 * bilibili's cdn rejects requests without Referer+UA, and MF cannot add
 * headers to its own http fetch, so we listen on 127.0.0.1:<ephemeral>,
 * fetch upstream ourselves with WinHTTP (Referer + UA + Range passthrough)
 * and let MF open http://127.0.0.1:<port>/s.m4s
 * ====================================================================== */
/* winhttp.h clashes with wininet.h in mingw, so declare just what we use */
typedef WORD BILI_HTTP_PORT;
extern void *WINAPI WinHttpOpen(const wchar_t *, unsigned long, const wchar_t *, const wchar_t *, unsigned long);
extern void *WINAPI WinHttpConnect(void *, const wchar_t *, BILI_HTTP_PORT, unsigned long);
extern void *WINAPI WinHttpOpenRequest(void *, const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t *const *, unsigned long);
extern int WINAPI WinHttpAddRequestHeaders(void *, const wchar_t *, unsigned long, unsigned long);
extern int WINAPI WinHttpSendRequest(void *, const wchar_t *, unsigned long, void *, unsigned long, unsigned long, unsigned long);
extern int WINAPI WinHttpReceiveResponse(void *, void *);
extern int WINAPI WinHttpReadData(void *, void *, unsigned long, unsigned long *);
extern int WINAPI WinHttpQueryHeaders(void *, unsigned long, const wchar_t *, void *, unsigned long *, unsigned long *);
extern int WINAPI WinHttpSetOption(void *, unsigned long, void *, unsigned long);
extern int WINAPI WinHttpSetTimeouts(void *, int, int, int, int);
extern int WINAPI WinHttpCloseHandle(void *);
#define WINHTTP_FLAG_SECURE                 0x00800000
#define WINHTTP_ACCESS_TYPE_DEFAULT_PROXY   0
#define WINHTTP_ADDREQ_FLAG_ADD              0x20000000
#define WINHTTP_ADDREQ_FLAG_REPLACE          0x80000000
#define WINHTTP_OPTION_REDIRECT_POLICY       88
#define WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS 2
#define WINHTTP_QUERY_CONTENT_TYPE           1
#define WINHTTP_QUERY_CONTENT_LENGTH         5
#define WINHTTP_QUERY_STATUS_CODE            19
#define WINHTTP_QUERY_CUSTOM                 65535
#define WINHTTP_QUERY_FLAG_NUMBER            0x20000000
static volatile int g_px_run;
static SOCKET g_px_listen = INVALID_SOCKET;
static int g_px_port;
static char g_px_host[200], g_px_path[2200];
static char g_px_ahost[200], g_px_apath[2200];
static int g_px_tls, g_px_port_up;
static int g_px_atls, g_px_aport_up;
static volatile int g_px_ahave;
static int g_px_err;

static void to_w(const char *s, wchar_t *out, int n)
{
	MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n);
	out[n - 1] = 0;
}

static int px_parse_into(const char *u, char *host, size_t hn, char *path, size_t pn, int *tls, int *portup)
{
	const char *p;
	*tls = 0; *portup = 80;
	if (!strncmp(u, "https://", 8)) { *tls = 1; *portup = 443; u += 8; }
	else if (!strncmp(u, "http://", 7)) u += 7;
	else return -1;
	p = strchr(u, '/');
	if (!p) return -1;
	if ((size_t)(p - u) >= hn) return -1;
	memcpy(host, u, (size_t)(p - u)); host[p - u] = 0;
	snprintf(path, pn, "%s", p);
	return 0;
}
static int px_parse_url(const char *u)
{
	return px_parse_into(u, g_px_host, sizeof g_px_host, g_px_path, sizeof g_px_path, &g_px_tls, &g_px_port_up);
}
static int px_set_audio(const char *u)
{
	g_px_ahave = 0;
	if (!u || !u[0]) return 0;
	if (px_parse_into(u, g_px_ahost, sizeof g_px_ahost, g_px_apath, sizeof g_px_apath, &g_px_atls, &g_px_aport_up) != 0) return -1;
	g_px_ahave = 1;
	return 0;
}

static int vhx(int c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}
static void v_url_dec(const char *s, char *o, int omax)
{
	int n = 0;
	while (*s && n < omax - 1) {
		if (*s == '%' && vhx(s[1]) >= 0 && vhx(s[2]) >= 0) { o[n++] = (char)(vhx(s[1]) * 16 + vhx(s[2])); s += 3; }
		else if (*s == '+') { o[n++] = ' '; s++; }
		else o[n++] = *s++;
	}
	o[n] = 0;
}
static void v_html_esc(const char *s, char *o, int omax)
{
	int n = 0;
	while (*s && n < omax - 7) {
		if (*s == '&') { memcpy(o + n, "&amp;", 5); n += 5; }
		else if (*s == '"') { memcpy(o + n, "&quot;", 6); n += 6; }
		else if (*s == '<') { memcpy(o + n, "&lt;", 4); n += 4; }
		else if (*s == '>') { memcpy(o + n, "&gt;", 4); n += 4; }
		else o[n++] = *s;
		s++;
	}
	o[n] = 0;
}
static void v_send_all(SOCKET c, const char *d, int n)
{
	int off = 0;
	while (off < n) { int r = send(c, d + off, n - off, 0); if (r <= 0) break; off += r; }
}
static void px_local_reply(SOCKET c, int code, const char *ctype, const char *body, int blen)
{
	char h[300];
	snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", code, code == 200 ? "OK" : "Error", ctype, blen);
	v_send_all(c, h, (int)strlen(h));
	if (blen > 0) v_send_all(c, body, blen);
}
static void px_verify_page(SOCKET c, const char *path)
{
	static const char pre[] =
		"<!DOCTYPE html><html><head><meta charset=\"utf-8\"><meta http-equiv=\"X-UA-Compatible\" content=\"IE=edge\">"
		"<title>the-damn-small-bili verify</title><style>html,body{margin:0;height:100%;overflow:hidden;background:#111}"
		"iframe{position:absolute;left:0;top:0;width:100%;height:100%;border:0}#st{position:fixed;left:0;right:0;bottom:0;"
		"height:22px;line-height:22px;text-align:center;font:12px sans-serif;color:#fff;background:rgba(0,0,0,.55);z-index:9}</style></head><body>"
		"<iframe id=\"fr\" src=\"";
	static const char post[] =
		"\"></iframe><div id=\"st\">请完成拼图，通过后自动返回登录</div><script>"
		"(function(){var st=document.getElementById('st');"
		"function send(u,tag){var x=new XMLHttpRequest();x.open('GET',u,true);x.onreadystatechange=function(){if(x.readyState===4){L(tag+' http='+x.status+' '+(x.responseText||'').slice(0,80));}};x.onerror=function(){L(tag+' network error');};x.send();}"
		"function onmsg(ev){var d=ev&&ev.data;if(!d)return;var m;try{m=(window.JSON&&JSON.parse)?JSON.parse(d):eval('('+d+')');}catch(e){return;}"
		"if(!m||!m.option)return;var op=m.option;"
		"if(op.method==='secure.captcha'&&op.data){var q=[];for(var k in op.data){if(op.data[k]!==null&&op.data[k]!==undefined&&op.data[k]!=='')q.push(encodeURIComponent(k)+'='+encodeURIComponent(op.data[k]));}"
		"st.textContent='验证通过，正在返回…';send('/vres?'+q.join('&')+'&_='+Math.random());}"
		"else if(op.method==='secure.closeCaptcha'){send('/vclose?_='+Math.random());}"
		"}"
		"if(window.addEventListener)window.addEventListener('message',onmsg,false);else window.attachEvent('onmessage',onmsg);"
		"})();</script></body></html>";
	char raw[1100], u[950], esc[1500];
	unsigned char *html;
	int hl = 0, cap = (int)sizeof(pre) + (int)sizeof(post) + 2400;
	const char *q = strstr(path, "u=");
	raw[0] = 0;
	if (q) { q += 2; { int i = 0; while (q[i] && q[i] != '&' && i < (int)sizeof raw - 1) { raw[i] = q[i]; i++; } raw[i] = 0; } }
	v_url_dec(raw, u, sizeof u);
	if (strncmp(u, "https://www.bilibili.com/", 25) && strncmp(u, "https://passport.bilibili.com/", 30)) u[0] = 0;
	if (!u[0]) { px_local_reply(c, 400, "text/html; charset=utf-8", "<h3>bad verify url</h3>", 22); return; }
	v_html_esc(u, esc, sizeof esc);
	html = malloc((size_t)cap);
	if (!html) return;
	memcpy(html + hl, pre, strlen(pre)); hl += (int)strlen(pre);
	memcpy(html + hl, esc, strlen(esc)); hl += (int)strlen(esc);
	memcpy(html + hl, post, strlen(post)); hl += (int)strlen(post);
	px_local_reply(c, 200, "text/html; charset=utf-8", (const char *)html, hl);
	free(html);
}


static void px_gt_page(SOCKET c)
{
	static const char *pre =
		"<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>the-damn-small-bili sms verify</title>"
		"<style>html,body{margin:0;background:#141a22;color:#ddd;font:14px sans-serif}"
		"#top{padding:10px 10px 4px;display:flex;align-items:center;gap:8px}"
		"#rf{background:#fb7299;color:#fff;border:0;border-radius:16px;padding:6px 14px;font-size:13px;cursor:pointer}"
		"#st{padding:0 10px 6px;font:12px sans-serif;color:#aaa}#box{padding:4px 6px}"
		"#log{margin:8px 10px;padding:8px;background:#0d1117;border-radius:6px;font:11px monospace;color:#7ee787;white-space:pre-wrap;word-break:break-all;min-height:18px}</style></head><body>"
		"<div id=\"top\"><button id=\"rf\">刷新拼图</button></div><div id=\"st\">正在获取新拼图…</div>"
		"<div id=\"box\"></div><div id=\"log\"></div>"
		"<script src=\"https://static.geetest.com/static/js/gt.0.4.9.js\"></script><script>"
		"var st=document.getElementById('st'),box=document.getElementById('box'),lg=document.getElementById('log'),rf=document.getElementById('rf'),cur=null,busy=0,sent=0;"
		"function L(s){lg.textContent+=s+'\\n';}"
		"function send(u){var i=new Image();i.src=u;}"
		"function fail(msg){st.textContent=msg;busy=0;rf.disabled=false;}"
		"function initFresh(){if(busy)return;busy=1;sent=0;rf.disabled=true;st.textContent='正在获取新拼图…';box.innerHTML='';"
		"var x=new XMLHttpRequest();x.onreadystatechange=function(){if(x.readyState!==4)return;"
		"L('gtcap http='+x.status+' '+(x.responseText||'').slice(0,120));"
		"if(x.status!==200){fail('获取拼图参数失败，再点刷新');return;}"
		"var j=null;try{j=JSON.parse(x.responseText);}catch(e){}"
		"if(!j||!j.gt||!j.challenge){fail('拼图参数异常，再点刷新');return;}"
		"if(typeof initGeetest!=='function'){fail('极验脚本加载失败，检查网络后点刷新');return;}"
		"busy=0;rf.disabled=false;"
		"initGeetest({gt:j.gt,challenge:j.challenge,offline:false,new_captcha:true,product:'float',width:'100%',lang:'zh-cn'},function(c){"
		"cur=c;c.appendTo('#box');st.textContent='请完成拼图验证';L('geetest ready');"
		"var tk=0,tm=setInterval(function(){var t=document.querySelector('#box .geetest_radar_tip');if(t){clearInterval(tm);t.click();L('auto open');st.textContent='请按提示完成拼图';}else if(++tk>25){clearInterval(tm);st.textContent='拼图加载较慢，可点刷新拼图重试';}},300);"
		"c.onSuccess(function(){if(sent)return;var r=c.getValidate();L('validate '+JSON.stringify(r));if(!r||!r.geetest_challenge||!r.geetest_validate||!r.geetest_seccode){L('validate fields missing');st.textContent='验证结果字段缺失，点刷新拼图重试';return;}sent=1;st.textContent='验证通过，正在回传结果…';L('validate ok');"
		"var x=new XMLHttpRequest();x.open('GET','/vres?challenge='+encodeURIComponent(r.geetest_challenge)+'&validate='+encodeURIComponent(r.geetest_validate)+'&seccode='+encodeURIComponent(r.geetest_seccode)+'&_='+Math.random(),true);"
		"x.onreadystatechange=function(){if(x.readyState!==4)return;L('vres http='+x.status+' '+(x.responseText||'').slice(0,300));try{var j=JSON.parse(x.responseText);if(j.ok)st.textContent='B站返回：'+j.msg;else{st.textContent='未发送：'+j.msg;sent=0;}}catch(e){st.textContent='已回传，请回小B站查看';}};"
		"x.onerror=function(){L('vres network error');st.textContent='回传失败，点刷新拼图重试';sent=0;};x.send();});"
		"c.onError(function(e){L('onError '+(e&&e.msg||e&&e.error_code||'?'));fail('拼图加载/校验失败，点刷新拼图重试');});"
		"c.onClose(function(){send('/vclose?_='+Math.random(),'vclose');});"
		"});};x.open('GET','/gtcap?_='+Math.random(),true);x.send();}"
		"rf.onclick=initFresh;initFresh();</script></body></html>";
	px_local_reply(c, 200, "text/html; charset=utf-8", pre, (int)strlen(pre));
}

/* serve one client (MF) connection: forward a single GET upstream */
static void px_serve(SOCKET c)
{
	char req[8192], range[300], hb[1024];
	int n = 0, is_audio = 0;
	HINTERNET ses = NULL, con = NULL, rq = NULL;
	DWORD status = 0, sl = sizeof(status), pol = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;

	range[0] = 0;
	while (n < (int)sizeof(req) - 1) {
		int r = recv(c, req + n, (int)sizeof(req) - 1 - n, 0);
		if (r <= 0) break;
		n += r; req[n] = 0;
		if (strstr(req, "\r\n\r\n")) break;
	}
	if (!n) return;
	if (!strncmp(req, "GET ", 4)) {
		char *p = req + 4, *sp = strchr(p, ' ');
		if (sp) *sp = 0;
		if (!strncmp(p, "/verify", 7)) { px_verify_page(c, p); return; }
		if (!strncmp(p, "/gtcap", 6)) {
			char jb[600]; int rc; size_t jl;
			rc = sms_fetch_captcha();
			if (rc == 0) snprintf(jb, sizeof jb, "{\"ok\":1,\"gt\":\"%s\",\"challenge\":\"%s\"}", g_sms_gt, g_sms_ch);
			else snprintf(jb, sizeof jb, "{\"ok\":0,\"err\":%d}", rc);
			jl = strlen(jb);
			sms_log("gtcap rc=%d resp=%s", rc, jb);
			px_local_reply(c, 200, "application/json", jb, (int)jl);
			return;
		}
		if (!strncmp(p, "/gt", 3)) { sms_log("GET /gt page"); px_gt_page(c); return; }
		if (!strncmp(p, "/vres?", 6)) {
			char ch[300] = "", va[600] = "", se[700] = "", resp[900], esc[420]; int k, eo = 0;
			snprintf(g_verify_payload, sizeof g_verify_payload, "%s", p + 6);
			sms_log("vres %s", p + 6);
			g_verify_got = 0; g_verify_closed = 0; g_sms_wait = 0;
			sms_qval(g_verify_payload, "challenge", ch, sizeof ch);
			sms_qval(g_verify_payload, "validate", va, sizeof va);
			sms_qval(g_verify_payload, "seccode", se, sizeof se);
			sms_log("vres parsed challenge=[%s] validate=[%s] seccode=[%s]", ch, va, se);
			if (ch[0] && va[0] && se[0]) sms_send_with(ch, va, se);
			else {
				snprintf(g_sms_msg, sizeof g_sms_msg, "%s", LX("拼图结果异常，请重新点发送验证码", "bad captcha result, tap send again"));
				snprintf(g_sms_ack, sizeof g_sms_ack, "%s", g_sms_msg); g_sms_ui_dirty = 1; g_sms_done = 1;
			}
			for (k = 0; g_sms_ack[k] && eo < (int)sizeof(esc) - 2; k++) {
				char ch2 = g_sms_ack[k];
				if (ch2 == '"' || ch2 == '\\' || ch2 == '\r' || ch2 == '\n') ch2 = ' ';
				esc[eo++] = ch2;
			}
			esc[eo] = 0;
			snprintf(resp, sizeof resp, "{\"ok\":%d,\"msg\":\"%s\"}", (int)g_sms_done, esc);
			sms_log("vres reply %s", resp);
			px_local_reply(c, 200, "application/json", resp, (int)strlen(resp));
			return;
		}
		if (!strncmp(p, "/vclose", 7)) { sms_log("vclose"); g_verify_closed = 1; px_local_reply(c, 200, "text/plain", "ok", 2); return; }
		if (!strncmp(p, "/favicon.ico", 12)) { px_local_reply(c, 404, "text/plain", "no", 2); return; }
		if (!strncmp(p, "/audio", 6)) {
			if (!g_px_ahave || !g_px_ahost[0]) { px_local_reply(c, 404, "text/plain", "no", 2); return; }
			is_audio = 1;
		} else if (!g_px_host[0]) { px_local_reply(c, 404, "text/plain", "no", 2); return; }
	}
	{
		char *r = strstr(req, "\r\nRange:");
		if (!r) r = strstr(req, "\r\nrange:");
		if (r) {
			char *e = strstr(r + 2, "\r\n");
			int len = e ? (int)(e - (r + 2)) : (int)strlen(r + 2);
			if (len > (int)sizeof(range) - 1) len = (int)sizeof(range) - 1;
			memcpy(range, r + 2, (size_t)len); range[len] = 0;
		}
	}

	g_px_err = 0;
	ses = WinHttpOpen(L"the-damn-small-bili", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
			NULL, NULL, 0);
	if (!ses) { g_px_err = (int)GetLastError(); return; }
	WinHttpSetTimeouts(ses, 3000, 3000, 5000, 8000);
	{
		const char *thost = (is_audio && g_px_ahave) ? g_px_ahost : g_px_host;
		const char *tpath = (is_audio && g_px_ahave) ? g_px_apath : g_px_path;
		int ttls = (is_audio && g_px_ahave) ? g_px_atls : g_px_tls;
		int tport = (is_audio && g_px_ahave) ? g_px_aport_up : g_px_port_up;
		wchar_t wh[220], wp[2300], whdr[1400];
		to_w(thost, wh, 220);
		to_w(tpath, wp, 2300);
		con = WinHttpConnect(ses, wh, (BILI_HTTP_PORT)tport, 0);
		if (!con) g_px_err = (int)GetLastError();
		if (con) rq = WinHttpOpenRequest(con, L"GET", wp, NULL, NULL,
				NULL, ttls ? WINHTTP_FLAG_SECURE : 0);
		if (con && !rq) g_px_err = (int)GetLastError();
		if (rq) {
			WinHttpSetOption(rq, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
			{
				char h[1100];
				snprintf(h, sizeof(h), "Referer: https://www.bilibili.com/\r\nUser-Agent: %s\r\nAccept: */*\r\n%s%s\r\n", UA_D, g_cookie[0] ? "Cookie: " : "", g_cookie);
				to_w(h, whdr, 1400);
				WinHttpAddRequestHeaders(rq, whdr, (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
			}
			if (range[0]) {
				to_w(range, whdr, 800);
				WinHttpAddRequestHeaders(rq, whdr, (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
			}
			if (!WinHttpSendRequest(rq, NULL, 0, NULL, 0, 0, 0)) { g_px_err = (int)GetLastError(); }
			else if (!WinHttpReceiveResponse(rq, NULL)) { g_px_err = (int)GetLastError(); }
			if (g_px_err == 0) {
				wchar_t vcl[64], vcr[160], vct[160];
				DWORD l1 = sizeof(vcl), l2 = sizeof(vcr), l3 = sizeof(vct);
				char cl[64], cr[160], ct[160];
				WinHttpQueryHeaders(rq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
						NULL, &status, &sl, NULL);
				vcl[0] = 0; vcr[0] = 0; vct[0] = 0;
				WinHttpQueryHeaders(rq, WINHTTP_QUERY_CONTENT_LENGTH, NULL, vcl, &l1, NULL);
				WinHttpQueryHeaders(rq, WINHTTP_QUERY_CUSTOM, L"Content-Range", vcr, &l2, NULL);
				WinHttpQueryHeaders(rq, WINHTTP_QUERY_CONTENT_TYPE, NULL, vct, &l3, NULL);
				if (vcl[0]) WideCharToMultiByte(CP_UTF8, 0, vcl, -1, cl, sizeof(cl), NULL, NULL); else cl[0] = 0;
				if (vcr[0]) WideCharToMultiByte(CP_UTF8, 0, vcr, -1, cr, sizeof(cr), NULL, NULL); else cr[0] = 0;
				if (vct[0]) WideCharToMultiByte(CP_UTF8, 0, vct, -1, ct, sizeof(ct), NULL, NULL); else ct[0] = 0;
				if (!ct[0]) snprintf(ct, sizeof(ct), "application/octet-stream");
				snprintf(hb, sizeof(hb), "HTTP/1.1 %lu %s\r\nContent-Type: %s\r\nAccept-Ranges: bytes\r\nConnection: close\r\n",
					 (unsigned long)status, status == 206 ? "Partial Content" : (status == 200 ? "OK" : "Status"), ct);
				if (cl[0]) { strncat(hb, "Content-Length: ", sizeof(hb) - strlen(hb) - 1); strncat(hb, cl, sizeof(hb) - strlen(hb) - 1); strncat(hb, "\r\n", sizeof(hb) - strlen(hb) - 1); }
				if (cr[0]) { strncat(hb, "Content-Range: ", sizeof(hb) - strlen(hb) - 1); strncat(hb, cr, sizeof(hb) - strlen(hb) - 1); strncat(hb, "\r\n", sizeof(hb) - strlen(hb) - 1); }
				strncat(hb, "\r\n", sizeof(hb) - strlen(hb) - 1);
				{
					int off = 0, hl = (int)strlen(hb);
					while (off < hl) { int s = send(c, hb + off, hl - off, 0); if (s <= 0) goto done; off += s; }
				}
				{
					unsigned char buf[65536]; DWORD got = 0;
					while (g_px_run && WinHttpReadData(rq, buf, sizeof(buf), &got) && got > 0) {
						int off = 0;
						while (off < (int)got) {
							int s = send(c, (const char *)buf + off, (int)got - off, 0);
							if (s <= 0) goto done;
							off += s;
						}
					}
				}
			}
		}
	}
done:
	if (rq) WinHttpCloseHandle(rq);
	if (con) WinHttpCloseHandle(con);
	if (ses) WinHttpCloseHandle(ses);
}

static DWORD WINAPI px_client(LPVOID arg)
{
	SOCKET c = (SOCKET)(INT_PTR)arg;
	px_serve(c);
	closesocket(c);
	return 0;
}

static DWORD WINAPI px_thread(LPVOID arg)
{
	SOCKET ls;
	struct sockaddr_in sa; int sl = (int)sizeof(sa);
	(void)arg;
	ls = socket(AF_INET, SOCK_STREAM, 0);
	if (ls == INVALID_SOCKET) return 0;
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sa.sin_port = 0;
	if (bind(ls, (struct sockaddr *)&sa, sizeof(sa)) == 0 && listen(ls, 16) == 0) {
		getsockname(ls, (struct sockaddr *)&sa, &sl);
		g_px_port = ntohs(sa.sin_port);
		g_px_listen = ls;
		while (g_px_run) {
			fd_set rf; struct timeval tv;
			FD_ZERO(&rf); FD_SET(ls, &rf);
			tv.tv_sec = 0; tv.tv_usec = 200000;
			if (select(0, &rf, NULL, NULL, &tv) > 0) {
				SOCKET c = accept(ls, NULL, NULL);
				if (c != INVALID_SOCKET) {
					HANDLE th = CreateThread(NULL, 0, px_client, (LPVOID)(INT_PTR)c, 0, NULL);
					if (th) CloseHandle(th); else { px_serve(c); closesocket(c); }
				}
			}
		}
	}
	closesocket(ls);
	g_px_listen = INVALID_SOCKET;
	return 0;
}

static HANDLE g_px_th;

static int px_start(const char *vurl)
{
	if (vurl) {
		if (px_parse_url(vurl) != 0) return -1;
		px_set_audio(NULL);
	}
	if (!g_px_host[0]) snprintf(g_px_host, sizeof g_px_host, "%s", "www.bilibili.com");
	if (g_px_listen != INVALID_SOCKET && g_px_port) return 0;
	g_px_port = 0;
	g_px_run = 1;
	g_px_th = CreateThread(NULL, 0, px_thread, NULL, 0, NULL);
	if (!g_px_th) { g_px_run = 0; return -1; }
	{
		int k;
		for (k = 0; k < 100 && !g_px_port; k++) Sleep(10);
	}
	return g_px_port ? 0 : -1;
}

static void px_stop(void)
{
	g_px_ahave = 0;
	g_px_run = 0;
	if (g_px_th) { WaitForSingleObject(g_px_th, 1500); CloseHandle(g_px_th); g_px_th = NULL; }
	g_px_listen = INVALID_SOCKET; g_px_port = 0;
}

static int vf_exists(const char *p) { return p && p[0] && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }

/* launch a real modern browser window for the local verify wrapper.
 * Win7+IE is often IE8/9 which cannot run bilibili's h5 geetest page, so try
 * Edge / Chrome / 360 / QQ / Firefox first, and only fall back to IE last. */
static int verify_open_ie(void)
{
	char loc[2600], ue[2000];
	char pf[300] = "", pf86[300] = "", la[300] = "", ad[300] = "";
	char exe[700], cmd[2900];
	const char *e;
	int k;
	if (!g_verify_url[0]) {
		snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("还没有验证地址，请点“刷新验证”", "no verify url yet, tap New captcha"));
		return -1;
	}
	if (!g_px_port || g_px_listen == INVALID_SOCKET) {
		if (px_start(NULL) != 0) {
			snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("本地服务器启动失败", "local server failed"));
			return -1;
		}
	}
	url_enc(g_verify_url, ue, sizeof ue);
	snprintf(loc, sizeof loc, "http://127.0.0.1:%d/verify?u=%s", g_px_port, ue);
	g_verify_got = 0; g_verify_closed = 0; g_verify_ie_open = 1;
	if ((e = getenv("ProgramFiles"))) snprintf(pf, sizeof pf, "%s", e);
	if ((e = getenv("ProgramFiles(x86)"))) snprintf(pf86, sizeof pf86, "%s", e);
	if ((e = getenv("LOCALAPPDATA"))) snprintf(la, sizeof la, "%s", e);
	if ((e = getenv("APPDATA"))) snprintf(ad, sizeof ad, "%s", e);
	{
		struct { const char *fmt; int arg; } cand[14];
		int nc = 0, found = 0;
		/* arg: 1 = chromium --app, 2 = plain url (firefox/ie) */
		(void)nc;
		{
			const char *paths[][2] = {
				{ pf,   "\\Microsoft\\Edge\\Application\\msedge.exe" },
				{ pf86, "\\Microsoft\\Edge\\Application\\msedge.exe" },
				{ pf,   "\\Google\\Chrome\\Application\\chrome.exe" },
				{ pf86, "\\Google\\Chrome\\Application\\chrome.exe" },
				{ la,   "\\Google\\Chrome\\Application\\chrome.exe" },
				{ pf86, "\\360se6\\Application\\360se.exe" },
				{ pf,   "\\360se6\\Application\\360se.exe" },
				{ ad,   "\\360se6\\Application\\360se.exe" },
				{ pf86, "\\360Chrome\\Chrome\\Application\\360chrome.exe" },
				{ pf,   "\\360Chrome\\Chrome\\Application\\360chrome.exe" },
				{ la,   "\\360chrome\\Chrome\\Application\\360chrome.exe" },
				{ pf86, "\\Tencent\\QQBrowser\\QQBrowser.exe" },
				{ pf,   "\\Tencent\\QQBrowser\\QQBrowser.exe" },
				{ pf86, "\\Mozilla Firefox\\firefox.exe" }
			};
			for (k = 0; k < (int)(sizeof paths / sizeof paths[0]); k++) {
				if (!paths[k][0][0]) continue;
				snprintf(exe, sizeof exe, "%s%s", paths[k][0], paths[k][1]);
				if (!vf_exists(exe)) continue;
				if (strstr(exe, "firefox.exe")) {
					snprintf(cmd, sizeof cmd, "\"%s\"", loc);
					found = 2;
				} else {
					snprintf(cmd, sizeof cmd, "--app=\"%s\" --window-size=460,780 --disable-features=Translate", loc);
					found = 1;
				}
				break;
			}
		}
		if (!found) {
			exe[0] = 0; cmd[0] = 0; found = 3;
		}
		(void)cand; (void)nc;
		snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("已打开浏览器验证窗口，请在弹窗里完成拼图…", "browser window opened, finish the puzzle there..."));
		{
			HINSTANCE hi;
			if (found == 3) hi = ShellExecuteA(NULL, "open", loc, NULL, NULL, SW_SHOWNORMAL);
			else hi = ShellExecuteA(NULL, "open", exe, cmd, NULL, SW_SHOWNORMAL);
			if ((INT_PTR)hi <= 32) {
				hi = ShellExecuteA(NULL, "open", loc, NULL, NULL, SW_SHOWNORMAL);
				if ((INT_PTR)hi <= 32) {
					snprintf(g_verify_status, sizeof g_verify_status, "%s", LX("启动浏览器失败", "cannot start browser"));
					return -1;
				}
			}
		}
	}
	return 0;
}

static int g_mf_nv12;   /* current MF reader delivers NV12 straight from decoder */
static int g_mf_hw;     /* current MF reader was opened with DXVA hardware decode */
static char g_mf_try_dg[240]; /* per-attempt open results: hw-nv12/hw-rgb/sw-nv12/sw-rgb */

/* D3D9 device manager used by the Windows built-in H.264 MFT (DXVA2).
   Created lazily; if the GPU/driver rejects it we silently fall back to software. */
static IDirect3DDeviceManager9 *g_mf_dxm;
static IDirect3DDevice9 *g_mf_d3d;
static UINT g_mf_dxva_token;
static int g_mf_dxva_tried, g_mf_dxva_ok;

static int mf_dxva_init(void)
{
	IDirect3D9 *d3d;
	D3DPRESENT_PARAMETERS pp;
	HRESULT hr;
	DWORD flags = D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE;
	if (g_mf_dxva_tried) return g_mf_dxva_ok;
	g_mf_dxva_tried = 1;
	d3d = Direct3DCreate9(D3D_SDK_VERSION);
	if (!d3d) return 0;
	ZeroMemory(&pp, sizeof pp);
	pp.Windowed = TRUE;
	pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	pp.hDeviceWindow = GetDesktopWindow();
	pp.BackBufferWidth = 16;
	pp.BackBufferHeight = 16;
	pp.BackBufferFormat = D3DFMT_UNKNOWN;
	hr = d3d->lpVtbl->CreateDevice(d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, GetDesktopWindow(), flags, &pp, &g_mf_d3d);
	d3d->lpVtbl->Release(d3d);
	if (FAILED(hr) || !g_mf_d3d) { g_mf_d3d = NULL; return 0; }
	hr = DXVA2CreateDirect3DDeviceManager9(&g_mf_dxva_token, &g_mf_dxm);
	if (FAILED(hr) || !g_mf_dxm) {
		g_mf_d3d->lpVtbl->Release(g_mf_d3d); g_mf_d3d = NULL; g_mf_dxm = NULL; return 0;
	}
	hr = g_mf_dxm->lpVtbl->ResetDevice(g_mf_dxm, g_mf_d3d, g_mf_dxva_token);
	if (FAILED(hr)) {
		g_mf_dxm->lpVtbl->Release(g_mf_dxm); g_mf_dxm = NULL;
		g_mf_d3d->lpVtbl->Release(g_mf_d3d); g_mf_d3d = NULL; return 0;
	}
	g_mf_dxva_ok = 1;
	return 1;
}
static void mf_geom(IMFSourceReader *rd, int *w, int *h, int *stride)
{
	IMFMediaType *cur = NULL;
	*w = 0; *h = 0; *stride = 0;
	if (SUCCEEDED(rd->lpVtbl->GetCurrentMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &cur)) && cur) {
		UINT64 fs = 0; UINT32 st = 0;
		cur->lpVtbl->GetUINT64(cur, &MF_MT_FRAME_SIZE, &fs);
		*w = (int)(fs >> 32); *h = (int)(fs & 0xffffffffu);
		if (SUCCEEDED(cur->lpVtbl->GetUINT32(cur, &MF_MT_DEFAULT_STRIDE, &st))) *stride = (int)st;
		{
			GUID sub = GUID_NULL;
			if (SUCCEEDED(cur->lpVtbl->GetGUID(cur, &MF_MT_SUBTYPE, &sub)))
				g_mf_nv12 = IsEqualGUID(&sub, &MFVideoFormat_NV12) ? 1 : 0;
		}
		cur->lpVtbl->Release(cur);
	}
}

/* ---- frame conversion: cached nearest-neighbour maps, no per-pixel divide ----
   RGB32: direct copy.  NV12: YUV->RGB + scaling in one pass (skips MF's RGB converter). */
static int *g_mf_xmap, *g_mf_ymap, *g_mf_x1, *g_mf_y1, *g_mf_xw, *g_mf_yw;
static int g_mf_svw, g_mf_svh, g_mf_dvw, g_mf_dvh;
static void mf_build_maps(int vw, int vh, int dw, int dh, int chroma)
{
	int i;
	(void)chroma;
	if (!g_mf_xmap) {
		g_mf_xmap = (int *)malloc(sizeof(int) * FBW);
		g_mf_x1   = (int *)malloc(sizeof(int) * FBW);
		g_mf_xw   = (int *)malloc(sizeof(int) * FBW);
		g_mf_ymap = (int *)malloc(sizeof(int) * FBH);
		g_mf_y1   = (int *)malloc(sizeof(int) * FBH);
		g_mf_yw   = (int *)malloc(sizeof(int) * FBH);
	}
	if (!g_mf_xmap || !g_mf_x1 || !g_mf_xw || !g_mf_ymap || !g_mf_y1 || !g_mf_yw) return;
	for (i = 0; i < dw; i++) {
		double f = ((double)i + 0.5) * vw / dw - 0.5;
		int i0, w;
		if (f < 0) f = 0;
		if (f > vw - 1) f = vw - 1;
		i0 = (int)f; w = (int)((f - i0) * 256.0 + 0.5);
		if (i0 >= vw - 1) { i0 = vw - 1; w = 0; }
		g_mf_xmap[i] = i0;
		g_mf_x1[i] = i0 + 1 < vw ? i0 + 1 : i0;
		g_mf_xw[i] = w;
	}
	for (i = 0; i < dh; i++) {
		double f = ((double)i + 0.5) * vh / dh - 0.5;
		int i0, w;
		if (f < 0) f = 0;
		if (f > vh - 1) f = vh - 1;
		i0 = (int)f; w = (int)((f - i0) * 256.0 + 0.5);
		if (i0 >= vh - 1) { i0 = vh - 1; w = 0; }
		g_mf_ymap[i] = i0;
		g_mf_y1[i] = i0 + 1 < vh ? i0 + 1 : i0;
		g_mf_yw[i] = w;
	}
	g_mf_svw = vw; g_mf_svh = vh; g_mf_dvw = dw; g_mf_dvh = dh;
}

static void mf_blit_nv12(const unsigned char *src, int vw, int vh, int stride, int dw, int dh, int x0, int y0)
{
	int ast = stride < 0 ? -stride : (stride > 0 ? stride : vw), flip = stride < 0;
	int dy, dx;
	const unsigned char *yp = src, *uvp = src + (size_t)ast * vh;
	static int *bx0, *bx1, *bwx, bxcap;
	static int *by0, *by1, *bwy, bycap;
	static int cvw = -1, cvh = -1, cdw = -1, cdh = -1;
	if (cvw != vw || cvh != vh || cdw != dw || cdh != dh) {
		if (bxcap < dw) { bx0 = (int *)realloc(bx0, sizeof(int) * (size_t)dw); bx1 = (int *)realloc(bx1, sizeof(int) * (size_t)dw); bwx = (int *)realloc(bwx, sizeof(int) * (size_t)dw); bxcap = dw; }
		if (bycap < dh) { by0 = (int *)realloc(by0, sizeof(int) * (size_t)dh); by1 = (int *)realloc(by1, sizeof(int) * (size_t)dh); bwy = (int *)realloc(bwy, sizeof(int) * (size_t)dh); bycap = dh; }
		if (!bx0 || !bx1 || !bwx || !by0 || !by1 || !bwy) return;
		for (dx = 0; dx < dw; dx++) {
			double f = ((double)dx + 0.5) * vw / dw - 0.5;
			int i0, w;
			if (f < 0) f = 0;
			if (f > vw - 1) f = vw - 1;
			i0 = (int)f; w = (int)((f - i0) * 256.0 + 0.5);
			if (i0 >= vw - 1) { i0 = vw - 1; w = 0; }
			bx0[dx] = i0; bx1[dx] = i0 + 1 < vw ? i0 + 1 : i0; bwx[dx] = w;
		}
		for (dy = 0; dy < dh; dy++) {
			double f = ((double)dy + 0.5) * vh / dh - 0.5;
			int i0, w;
			if (f < 0) f = 0;
			if (f > vh - 1) f = vh - 1;
			i0 = (int)f; w = (int)((f - i0) * 256.0 + 0.5);
			if (i0 >= vh - 1) { i0 = vh - 1; w = 0; }
			by0[dy] = i0; by1[dy] = i0 + 1 < vh ? i0 + 1 : i0; bwy[dy] = w;
		}
		cvw = vw; cvh = vh; cdw = dw; cdh = dh;
	}
	for (dy = 0; dy < dh; dy++) {
		int s0 = by0[dy], s1 = by1[dy], wy = bwy[dy], uvy;
		const unsigned char *r0, *r1, *uvrow;
		unsigned *drow = (unsigned *)(FB + (size_t)(y0 + dy) * FBLN) + x0;
		if (flip) { s0 = vh - 1 - s0; s1 = vh - 1 - s1; }
		uvy = (s0 >> 1); if (flip) uvy = (vh >> 1) - 1 - uvy;
		if (uvy < 0) uvy = 0; if (uvy >= (vh >> 1)) uvy = (vh >> 1) - 1;
		r0 = yp + (size_t)s0 * ast;
		r1 = yp + (size_t)s1 * ast;
		uvrow = uvp + (size_t)uvy * ast;
		for (dx = 0; dx < dw; dx++) {
			int ax = bx0[dx], bx = bx1[dx], wx = bwx[dx];
			int y00 = r0[ax], y01 = r0[bx], y10 = r1[ax], y11 = r1[bx];
			int yt = (y00 << 8) + (y01 - y00) * wx;
			int yb = (y10 << 8) + (y11 - y10) * wx;
			int yv = ((yt * 256 + (yb - yt) * wy) >> 16) - 16;
			int ui = ax & ~1;
			int d = uvrow[ui] - 128;
			int e = (ui + 1 < ast ? uvrow[ui + 1] : uvrow[ui]) - 128;
			int r, g, b;
			if (yv < 0) yv = 0;
			r = (298 * yv + 409 * e + 128) >> 8;
			g = (298 * yv - 100 * d - 208 * e + 128) >> 8;
			b = (298 * yv + 516 * d + 128) >> 8;
			if (r < 0) r = 0; else if (r > 255) r = 255;
			if (g < 0) g = 0; else if (g > 255) g = 255;
			if (b < 0) b = 0; else if (b > 255) b = 255;
			drow[dx] = (unsigned)((r << 16) | (g << 8) | b);
		}
	}
}

static void mf_blit(const unsigned char *src, DWORD cb, int vw, int vh, int stride)
{
	int dw, dh, x0, y0, dx, dy, rowbytes = vw * 4;
	double k;
	if (vw <= 0 || vh <= 0) return;
	if (g_mf_nv12) {
		int ast = stride < 0 ? -stride : (stride > 0 ? stride : vw);
		if (cb < (DWORD)((size_t)ast * (size_t)vh * 3 / 2)) return;
	} else if (cb < (DWORD)((size_t)vw * (size_t)vh * 4)) return;
	k = (double)FBW / vw;
	if ((double)FBH / vh < k) k = (double)FBH / vh;
	dw = (int)(vw * k + 0.5); dh = (int)(vh * k + 0.5);
	if (dw > FBW) dw = FBW;
	if (dh > FBH) dh = FBH;
	if (dw < 2) dw = 2;
	if (dh < 2) dh = 2;
	x0 = (FBW - dw) / 2; y0 = (FBH - dh) / 2;
	if (g_mf_svw != vw || g_mf_svh != vh || g_mf_dvw != dw || g_mf_dvh != dh)
		mf_build_maps(vw, vh, dw, dh, 0);
	if (!g_mf_xmap || !g_mf_ymap) return;
	if (dw != FBW || dh != FBH) fill(0, 0, FBW, FBH, 0);
	if (g_mf_nv12) { mf_blit_nv12(src, vw, vh, stride, dw, dh, x0, y0); return; }
	if (stride == 0) stride = -rowbytes;
	if (stride < 0 && -stride < rowbytes) stride = -rowbytes;
	if (stride > 0 && stride < rowbytes) stride = rowbytes;
	{
		int flip = stride < 0;
		int ast = flip ? -stride : stride;
		for (dy = 0; dy < dh; dy++) {
			int sy0 = g_mf_ymap[dy], sy1 = g_mf_y1[dy], wy = g_mf_yw[dy];
			const unsigned *r0, *r1;
			unsigned *drow = (unsigned *)(FB + (size_t)(y0 + dy) * FBLN) + x0;
			if (flip) { sy0 = vh - 1 - sy0; sy1 = vh - 1 - sy1; }
			r0 = (const unsigned *)(src + (size_t)sy0 * (size_t)ast);
			r1 = (const unsigned *)(src + (size_t)sy1 * (size_t)ast);
			for (dx = 0; dx < dw; dx++) {
				int ax = g_mf_xmap[dx], bx = g_mf_x1[dx], wx = g_mf_xw[dx];
				unsigned p00 = r0[ax], p01 = r0[bx], p10 = r1[ax], p11 = r1[bx];
				int rt, rb, r, g, b;
				rt = ((int)((p00 >> 16) & 255) << 8) + ((int)((p10 >> 16) & 255) - (int)((p00 >> 16) & 255)) * wy;
				rb = ((int)((p01 >> 16) & 255) << 8) + ((int)((p11 >> 16) & 255) - (int)((p01 >> 16) & 255)) * wy;
				r = ((rt << 8) + (rb - rt) * wx) >> 16;
				rt = ((int)((p00 >> 8) & 255) << 8) + ((int)((p10 >> 8) & 255) - (int)((p00 >> 8) & 255)) * wy;
				rb = ((int)((p01 >> 8) & 255) << 8) + ((int)((p11 >> 8) & 255) - (int)((p01 >> 8) & 255)) * wy;
				g = ((rt << 8) + (rb - rt) * wx) >> 16;
				rt = ((int)(p00 & 255) << 8) + ((int)(p10 & 255) - (int)(p00 & 255)) * wy;
				rb = ((int)(p01 & 255) << 8) + ((int)(p11 & 255) - (int)(p01 & 255)) * wy;
				b = ((rt << 8) + (rb - rt) * wx) >> 16;
				if (r < 0) r = 0; else if (r > 255) r = 255;
				if (g < 0) g = 0; else if (g > 255) g = 255;
				if (b < 0) b = 0; else if (b > 255) b = 255;
				drow[dx] = (unsigned)((r << 16) | (g << 8) | b);
			}
		}
	}
}

static void mf_fail_screen(HRESULT hr, const char *dg)
{
	char b[96];
	fill(0, 0, FBW, FBH, 0x000000);
	text(24, 280, TR(S_PLAYFAIL), 0xff6b6b, 2);
	fill(24, 340, FBW - 48, 1, C_SEL);
	snprintf(b, sizeof(b), "MF hresult 0x%08lX", (unsigned long)hr);
	text(24, 356, b, C_DIM, 1);
	if (dg && dg[0]) text_wrap(24, 380, FBW - 48, dg, C_DIM, 1, 8);
	bak_present();
	msleep(5);
}

/* pull a whole stream down to a local file (fallback when MF can't stream http) */
static int g_dl_err;
static DWORD g_dl_size;

static int win_dl_file(const char *url, const char *path, int show)
{
	HINTERNET hi, hu; FILE *f; static unsigned char tmp[65536]; DWORD got = 0;
	size_t total = 0;
	char ref[1100];
	DWORD st = 0, sl = sizeof(st);
	snprintf(ref, sizeof(ref), "Referer: https://www.bilibili.com/\r\n%s%s", g_cookie[0] ? "Cookie: " : "", g_cookie);
	g_dl_err = 0; g_dl_size = 0;
	{ if (on_ui()) g_net_block++; }
	hi = InternetOpenA(UA_D, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
	if (!hi) { g_dl_err = (int)GetLastError(); { if (on_ui()) g_net_block--; } return -1; }
	wininet_to(hi); ui_pump();
	hu = InternetOpenUrlA(hi, url, ref, (DWORD)strlen(ref),
			      INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
	if (!hu) { g_dl_err = (int)GetLastError(); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return -1; }
	wininet_to(hu);
	HttpQueryInfoA(hu, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &st, &sl, NULL);
	if (st != 200 && st != 206) { g_dl_err = (int)st; InternetCloseHandle(hu); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return -1; }
	f = fopen(path, "wb");
	if (!f) { g_dl_err = -2; InternetCloseHandle(hu); InternetCloseHandle(hi); { if (on_ui()) g_net_block--; } return -1; }
	for (;;) {
		if (g_quit) { g_dl_err = -9; break; }
		ui_pump();
		if (!InternetReadFile(hu, tmp, (DWORD)sizeof(tmp), &got) || got == 0) break;
		if (fwrite(tmp, 1, got, f) != got) { g_dl_err = -3; break; }
		total += got;
		if (show && (total & 0xfffff) < 0x10000) {
			char msg[64];
			fill(0, 0, FBW, FBH, 0x000000);
			snprintf(msg, sizeof(msg), "%u KB", (unsigned)(total >> 10));
			text(24, 360, TR(S_LOADING), C_DIM, 2);
			text(24, 410, msg, C_FG, 1);
			bak_present();
		}
	}
	if (!g_dl_err && got == 0) g_dl_err = (int)GetLastError();
	InternetCloseHandle(hu);
	InternetCloseHandle(hi);
	{ if (on_ui()) g_net_block--; }
	fclose(f);
	g_dl_size = (DWORD)total;
	return (total > 1024 && !g_dl_err) ? 0 : -1;
}

static HRESULT mf_open_subtype(const wchar_t *wurl, REFGUID sub, BOOL proc, int hw, IMFSourceReader **prd)
{
	IMFAttributes *at = NULL;
	IMFMediaType *mt = NULL;
	HRESULT hr;
	*prd = NULL;
	hr = MFCreateAttributes(&at, 4);
	if (SUCCEEDED(hr) && proc) hr = at->lpVtbl->SetUINT32(at, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
	if (SUCCEEDED(hr)) {
		if (hw && mf_dxva_init()) {
			at->lpVtbl->SetUINT32(at, &MF_SOURCE_READER_DISABLE_DXVA, FALSE);
			at->lpVtbl->SetUnknown(at, &MF_SOURCE_READER_D3D_MANAGER, (IUnknown *)g_mf_dxm);
		} else {
			at->lpVtbl->SetUINT32(at, &MF_SOURCE_READER_DISABLE_DXVA, TRUE);
		}
	}
	if (SUCCEEDED(hr)) hr = MFCreateSourceReaderFromURL(wurl, at, prd);
	if (at) at->lpVtbl->Release(at);
	if (FAILED(hr) || !*prd) return FAILED(hr) ? hr : (HRESULT)0x80004005L;
	hr = MFCreateMediaType(&mt);
	if (SUCCEEDED(hr)) {
		mt->lpVtbl->SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
		mt->lpVtbl->SetGUID(mt, &MF_MT_SUBTYPE, sub);
		hr = (*prd)->lpVtbl->SetCurrentMediaType(*prd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, mt);
	}
	if (mt) mt->lpVtbl->Release(mt);
	if (FAILED(hr)) { (*prd)->lpVtbl->Release(*prd); *prd = NULL; }
	return hr;
}
static HRESULT mf_try_open(const wchar_t *wurl, IMFSourceReader **prd)
{
	HRESULT hr;
	int n = 0;
	*prd = NULL;
	g_mf_hw = 0;
	g_mf_try_dg[0] = 0;
	/* Hardware decode first when the user selected it (Windows built-in MFT + DXVA2).
	   NV12 avoids the MF video processor; RGB32 is the fallback for odd drivers. */
	if (g_hw_decode && mf_dxva_init()) {
		hr = mf_open_subtype(wurl, &MFVideoFormat_NV12, FALSE, 1, prd);
		n += snprintf(g_mf_try_dg + n, sizeof g_mf_try_dg - (size_t)n, "hw-nv12=0x%08lX ", (unsigned long)hr);
		if (SUCCEEDED(hr) && *prd) { g_mf_nv12 = 1; g_mf_hw = 1; return hr; }
		hr = mf_open_subtype(wurl, &MFVideoFormat_RGB32, TRUE, 1, prd);
		n += snprintf(g_mf_try_dg + n, sizeof g_mf_try_dg - (size_t)n, "hw-rgb=0x%08lX ", (unsigned long)hr);
		if (SUCCEEDED(hr) && *prd) { g_mf_nv12 = 0; g_mf_hw = 1; return hr; }
	} else if (g_hw_decode) {
		n += snprintf(g_mf_try_dg + n, sizeof g_mf_try_dg - (size_t)n, "dxva-init=fail ");
	}
	/* Software decode: disable DXVA explicitly so a missing/failed GPU path never
	   blocks playback. */
	hr = mf_open_subtype(wurl, &MFVideoFormat_NV12, FALSE, 0, prd);
	n += snprintf(g_mf_try_dg + n, sizeof g_mf_try_dg - (size_t)n, "sw-nv12=0x%08lX ", (unsigned long)hr);
	if (SUCCEEDED(hr) && *prd) { g_mf_nv12 = 1; return hr; }
	hr = mf_open_subtype(wurl, &MFVideoFormat_RGB32, TRUE, 0, prd);
	n += snprintf(g_mf_try_dg + n, sizeof g_mf_try_dg - (size_t)n, "sw-rgb=0x%08lX", (unsigned long)hr);
	g_mf_nv12 = 0;
	return hr;
}

/* ---------------- audio playback (Media Foundation -> waveOut) ---------------- */
static volatile int g_aud_stop, g_aud_pause, g_aud_seek_flag, g_aud_apply;
static volatile LONGLONG g_aud_seek_pos;
static volatile LONG g_aud_clock_ms, g_aud_clock_ok, g_aud_clock_eof;
static HANDLE g_aud_th;

static int mf_open_audio(const wchar_t *wurl, IMFSourceReader **prd, WAVEFORMATEX *wf)
{
	IMFSourceReader *rd = NULL;
	IMFMediaType *mt = NULL, *am = NULL;
	UINT32 ch = 2, sr = 44100, bits = 16, ba = 4, abps = 176400;
	HRESULT hr;
	*prd = NULL;
	hr = MFCreateSourceReaderFromURL(wurl, NULL, &rd);
	if (FAILED(hr) || !rd) return -1;
	hr = MFCreateMediaType(&mt);
	if (SUCCEEDED(hr)) {
		mt->lpVtbl->SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
		mt->lpVtbl->SetGUID(mt, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
		hr = rd->lpVtbl->SetCurrentMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, NULL, mt);
	}
	if (mt) mt->lpVtbl->Release(mt);
	if (FAILED(hr)) { rd->lpVtbl->Release(rd); return -1; }
	if (SUCCEEDED(rd->lpVtbl->GetCurrentMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &am)) && am) {
		am->lpVtbl->GetUINT32(am, &MF_MT_AUDIO_NUM_CHANNELS, &ch);
		am->lpVtbl->GetUINT32(am, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &sr);
		am->lpVtbl->GetUINT32(am, &MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
		am->lpVtbl->GetUINT32(am, &MF_MT_AUDIO_BLOCK_ALIGNMENT, &ba);
		am->lpVtbl->GetUINT32(am, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &abps);
		am->lpVtbl->Release(am);
	}
	if (ch == 0 || ch > 2) ch = 2;
	if (sr < 8000 || sr > 96000) sr = 44100;
	if (bits != 16 && bits != 8) bits = 16;
	if (ba == 0) ba = ch * (bits / 8);
	if (abps == 0) abps = sr * ba;
	memset(wf, 0, sizeof *wf);
	wf->wFormatTag = 1;
	wf->nChannels = (WORD)ch;
	wf->nSamplesPerSec = sr;
	wf->wBitsPerSample = (WORD)bits;
	wf->nBlockAlign = (WORD)ba;
	wf->nAvgBytesPerSec = abps;
	wf->cbSize = 0;
	*prd = rd;
	return 0;
}

static DWORD WINAPI aud_thread(LPVOID arg)
{
	wchar_t *wurl = (wchar_t *)arg;
	IMFSourceReader *rd = NULL;
	WAVEFORMATEX wf;
	HWAVEOUT hwo = NULL;
	WAVEHDR hdr[4];
	unsigned char *bufs[4];
	int i, eof = 0;
#define AUD_CAP 32768
	if (mf_open_audio(wurl, &rd, &wf) != 0) { free(wurl); return 0; }
	free(wurl);
	if (waveOutOpen(&hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { rd->lpVtbl->Release(rd); return 0; }
	{
	DWORD bps = wf.nAvgBytesPerSec ? wf.nAvgBytesPerSec : (DWORD)(wf.nSamplesPerSec * wf.nBlockAlign);
	LONGLONG base100 = 0;
	waveOutSetPlaybackRate(hwo, (g_speed <= 2.0) ? (DWORD)(g_speed * 65536.0 + 0.5) : 65536);
	waveOutSetVolume(hwo, (g_speed <= 2.0) ? (((DWORD)(g_volume * 65535 / 100) << 16) | (DWORD)(g_volume * 65535 / 100)) : 0);
	g_aud_apply = 0;
	g_aud_clock_ms = 0; g_aud_clock_ok = 0; g_aud_clock_eof = 0;
	memset(hdr, 0, sizeof hdr);
	for (i = 0; i < 4; i++) {
		bufs[i] = malloc(AUD_CAP);
		hdr[i].lpData = (LPSTR)bufs[i];
		hdr[i].dwBufferLength = AUD_CAP;
		hdr[i].dwFlags = 0;
		waveOutPrepareHeader(hwo, &hdr[i], sizeof(WAVEHDR));
	}
	for (;;) {
		int wrote = 0, busy = 0;
		if (g_aud_stop) break;
		if (eof) {
			for (i = 0; i < 4; i++) if (hdr[i].dwFlags & WHDR_INQUEUE) busy = 1;
			if (!busy) g_aud_clock_eof = 1;
		}
		if (!g_aud_clock_eof && bps > 0) {
			MMTIME mt2; ZeroMemory(&mt2, sizeof mt2); mt2.wType = TIME_BYTES;
			if (waveOutGetPosition(hwo, &mt2, sizeof mt2) == MMSYSERR_NOERROR && mt2.wType == TIME_BYTES) {
				long long ms = base100 / 10000 + (long long)((double)mt2.u.cb * 1000.0 / (double)bps);
				g_aud_clock_ms = (LONG)ms;
				g_aud_clock_ok = 1;
			}
		}
		if (g_aud_apply) {
			DWORD dv = (g_speed <= 2.0) ? (DWORD)(g_volume * 65535 / 100) : 0;
			waveOutSetPlaybackRate(hwo, (g_speed <= 2.0) ? (DWORD)(g_speed * 65536.0 + 0.5) : 65536);
			waveOutSetVolume(hwo, (dv << 16) | dv);
			g_aud_apply = 0;
		}
		if (g_aud_seek_flag) {
			PROPVARIANT pv;
			ZeroMemory(&pv, sizeof pv);
			pv.vt = VT_I8; pv.hVal.QuadPart = g_aud_seek_pos;
			base100 = g_aud_seek_pos;
			g_aud_clock_ms = (LONG)(base100 / 10000);
			g_aud_clock_ok = 0; g_aud_clock_eof = 0;
			waveOutReset(hwo);
			rd->lpVtbl->SetCurrentPosition(rd, &GUID_NULL, &pv);
			g_aud_seek_flag = 0;
			eof = 0;
		}
		if (g_aud_pause) {
			waveOutPause(hwo);
			while (g_aud_pause && !g_aud_stop && !g_aud_seek_flag) Sleep(15);
			waveOutRestart(hwo);
			continue;
		}
		for (i = 0; i < 4 && !eof; i++) {
			DWORD idx = 0, flags = 0;
			LONGLONG ts = 0;
			IMFSample *smp = NULL;
			IMFMediaBuffer *mb = NULL;
			HRESULT hr;
			if (hdr[i].dwFlags & WHDR_INQUEUE) continue;
			hr = rd->lpVtbl->ReadSample(rd, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &idx, &flags, &ts, &smp);
			if (FAILED(hr)) { eof = 1; break; }
			if (flags & MF_SOURCE_READERF_ENDOFSTREAM) { if (smp) smp->lpVtbl->Release(smp); eof = 1; break; }
			if (!smp) continue;
			if (SUCCEEDED(smp->lpVtbl->ConvertToContiguousBuffer(smp, &mb)) && mb) {
				BYTE *pb = NULL; DWORD cb = 0;
				if (SUCCEEDED(mb->lpVtbl->Lock(mb, &pb, NULL, &cb)) && pb && cb) {
					if (cb > AUD_CAP) cb = AUD_CAP;
					memcpy(bufs[i], pb, cb);
					mb->lpVtbl->Unlock(mb);
					hdr[i].dwBufferLength = cb;
					hdr[i].dwFlags &= ~WHDR_DONE;
					if (waveOutWrite(hwo, &hdr[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) wrote = 1;
				}
				mb->lpVtbl->Release(mb);
			}
			smp->lpVtbl->Release(smp);
		}
		Sleep(wrote ? 3 : 12);
	}
	}
	g_aud_clock_ok = 0;
	waveOutReset(hwo);
	for (i = 0; i < 4; i++) { waveOutUnprepareHeader(hwo, &hdr[i], sizeof(WAVEHDR)); free(bufs[i]); }
	waveOutClose(hwo);
	rd->lpVtbl->Release(rd);
	return 0;
#undef AUD_CAP
}

static void aud_start(const wchar_t *wurl)
{
	wchar_t *cp;
	if (g_aud_th) return;
	cp = malloc((wcslen(wurl) + 1) * sizeof(wchar_t));
	if (!cp) return;
	wcscpy(cp, wurl);
	g_aud_stop = 0; g_aud_pause = 0; g_aud_seek_flag = 0;
	g_aud_clock_ms = 0; g_aud_clock_ok = 0; g_aud_clock_eof = 0;
	g_aud_th = CreateThread(NULL, 0, aud_thread, cp, 0, NULL);
	if (!g_aud_th) free(cp);
}
static int aud_clock_sync_on(void)
{
	return g_aud_clock_ok && !g_aud_clock_eof && g_speed > 0.95 && g_speed < 1.05;
}
static void aud_stop(void)
{
	g_aud_stop = 1; g_aud_pause = 0; g_aud_clock_ok = 0;
	if (g_aud_th) { WaitForSingleObject(g_aud_th, 1200); CloseHandle(g_aud_th); g_aud_th = NULL; }
}

/* ---------------- player overlay (pause / seek / stop / quality) ---------------- */
typedef struct { int paused, overlay, dragging, base_ok, want_stop, want_q, want_detail, seek_set, speed_changed, spdrag, press_shown; double dragp; ULONGLONG show_t; LONGLONG cur, dur, seek_to; } PlyUi;

static const char *qn_label(int q)
{
	if (q >= 127) return "8K";
	if (q >= 125) return "HDR";
	if (q >= 120) return "4K";
	if (q >= 116) return "1080P60";
	if (q >= 112) return "1080P+";
	if (q >= 80) return "1080P";
	if (q >= 74) return "720P60";
	if (q >= 64) return "720P";
	if (q >= 32) return "480P";
	return "360P";
}

static int next_play_qn(int cur)
{
	static const int qs[4] = { 16, 32, 64, 80 };
	int i;
	for (i = 0; i < 4; i++) if (qs[i] == cur) return qs[(i + 1) & 3];
	return 16;
}

static int spd_x0(void) { return 62; }
static int spd_x1(void) { return FBW - 136; }
static double spd_max(void) { return g_spd_unlock ? 200.0 : 2.0; }
static double spd_from_x(int x)
{
	double u2, mx = spd_max();
	int x0 = spd_x0(), x1 = spd_x1();
	if (x <= x0) return 1.0;
	if (x >= x1) return mx;
	u2 = (double)(x - x0) / (double)(x1 - x0);
	{
		double v = exp(u2 * log(mx));
		if (v < 1.0) v = 1.0; if (v > mx) v = mx;
		return v;
	}
}
static void spd_fmt(char *o, size_t n)
{
	if (g_speed < 9.995) snprintf(o, n, "%gx", (double)((int)(g_speed * 100.0 + 0.5) / 100.0));
	else snprintf(o, n, "%.0fx", g_speed);
}
static void ply_overlay(PlyUi *u)
{
	char tb[140];
	int bx = 24, bw = FBW - 48, py = 726, px, sec, tot;
	unsigned long PK = 0xfb7299, PILL = 0x2c2c38, ICONBG = 0x353542;
	double f = u->dragging ? u->dragp : (u->dur > 0 ? (double)u->cur / (double)u->dur : 0);
	if (f < 0) f = 0; if (f > 1) f = 1;

	/* ---- translucent top gradient ---- */
	{
		int yy;
		for (yy = 0; yy < 76; yy += 4) shade_rect(0, yy, FBW, 4, 100 - 44 * (76 - yy) / 76);
	}
	/* back chevron (icon only) */
	seg(38, 20, 26, 32, 3, 0xffffff);
	seg(26, 32, 38, 44, 3, 0xffffff);
	{
		char tt[48];
		utf8_snip(g_ply_title, tt, 60);
		text(58, 24, tt, 0xffffff, 1);
	}
	/* 详情 pill, subtle */
	fill(FBW - 100, 16, 76, 32, PILL);
	text(FBW - 100 + (76 - text_w(LX("详情", "Details"), 1)) / 2, 24, LX("详情", "Details"), 0xf0f0f5, 1);

	/* ---- translucent bottom gradient (video stays visible behind) ---- */
	{
		int yy;
		for (yy = 600; yy < FBH; yy += 4) {
			int a = 22 + 62 * (yy - 600) / 200;
			shade_rect(0, yy, FBW, 4, 100 - a);
		}
	}

	/* ---- center big play / pause ---- */
	{
		int cx = FBW / 2, cy = FBH / 2 - 36;
		/* darken a soft circular backdrop */
		{
			int dy, dx;
			for (dy = -46; dy <= 46; dy++) for (dx = -46; dx <= 46; dx++) {
				if (dx * dx + dy * dy <= 46 * 46) shade_rect(cx + dx, cy + dy, 1, 1, 55);
			}
		}
		if (u->paused) {
			disc(cx, cy, 36, PK);
			icon_play(cx + 3, cy, 14, 0xffffff);
		} else {
			ring(cx, cy, 36, 3, 0xffffff);
			icon_pause(cx, cy, 13, 0xffffff);
		}
	}

	/* ---- speed row: slim slider + value pill ---- */
	text(20, 670, LX("倍速", "Speed"), 0xd0d0d8, 1);
	{
		int x0 = spd_x0(), x1 = spd_x1(), sx, sy = 680;
		double frac = log(g_speed) / log(spd_max());
		if (frac < 0) frac = 0; if (frac > 1) frac = 1;
		sx = x0 + (int)((x1 - x0) * frac);
		fill(x0, sy - 1, x1 - x0, 3, 0x5a5a68);
		fill(x0, sy - 1, sx - x0, 3, PK);
		disc(sx, sy, 6, 0xffffff);
		disc(sx, sy, 3, PK);
		text(x0 - 2, 690, "1x", 0xb8b8c4, 1);
		text(x1 - (g_spd_unlock ? 34 : 14), 690, g_spd_unlock ? "200x" : "2x", 0xb8b8c4, 1);
	}
	fill(FBW - 126, 664, 114, 32, g_spd_typing ? 0x4a2634 : PILL);
	{
		char vb[24];
		if (g_spd_typing) snprintf(vb, sizeof vb, "%s_", g_spd_buf);
		else { char t0[16]; spd_fmt(t0, sizeof t0); snprintf(vb, sizeof vb, "%s", t0); }
		text(FBW - 126 + (114 - text_w(vb, 1)) / 2, 672, vb, g_spd_typing ? PK : 0xffffff, 1);
	}
	if (g_spd_typing) text(64, 690, g_spd_unlock ? LX("敲数字后回车（1-200）", "Type number, Enter (1-200)") : LX("敲数字后回车（1-2）", "Type number, Enter (1-2)"), 0xf0a0b8, 1);
	else if (g_ply_local) text(FBW - 260, 672, LX("本地播放", "Local playback"), 0xa0a0ac, 1);

	/* ---- progress bar ---- */
	fill(bx, py, bw, 3, 0x6a6a78);
	px = bx + (int)(bw * f);
	if (px > bx + bw) px = bx + bw;
	if (px > bx) fill(bx, py, px - bx, 3, PK);
	if (u->dragging) { disc(px, py + 1, 9, 0xf0608a); }
	disc(px, py + 1, 6, 0xffffff);
	disc(px, py + 1, 3, PK);

	/* time row under the bar */
	sec = (int)(u->cur / 10000000LL); tot = (int)(u->dur / 10000000LL);
	if (sec < 0) sec = 0;
	snprintf(tb, sizeof tb, "%02d:%02d / %02d:%02d", sec / 60, sec % 60, tot / 60, tot % 60);
	text(bx, 736, tb, 0xd8d8e0, 1);
	if (u->paused) text(bx + text_w(tb, 1) + 14, 736, LX("已暂停", "Paused"), PK, 1);

	/* ---- bottom control row: icons & pills, no boxes ---- */
	/* play / pause circular button */
	disc(44, 774, 18, u->paused ? PK : ICONBG);
	if (u->paused) icon_play(46, 774, 10, 0xffffff);
	else icon_pause(44, 774, 9, 0xffffff);
	/* stop */
	disc(96, 774, 15, ICONBG);
	fill(90, 768, 12, 12, 0xffffff);
	/* volume -  [音量 80%]  + */
	disc(134, 774, 14, ICONBG);
	fill(128, 773, 12, 2, 0xffffff);
	{
		char volb[32];
		snprintf(volb, sizeof volb, LX("音量 %d%%", "Volume %d%%"), g_volume);
		text(154, 766, volb, 0xd8d8e0, 1);
	}
	disc(244, 774, 14, ICONBG);
	fill(238, 773, 12, 2, 0xffffff);
	fill(243, 768, 2, 12, 0xffffff);
	/* danmaku toggle pill */
	fill(282, 758, 116, 32, g_dm_show ? 0x4a2634 : PILL);
	{
		const char *db = g_dm_show ? LX("弹幕 开", "Danmaku On") : LX("弹幕 关", "Danmaku Off");
		text(282 + (116 - text_w(db, 1)) / 2, 766, db, g_dm_show ? PK : 0xb0b0bc, 1);
	}
	/* send danmaku primary pill */
	fill(410, 758, 110, 32, PK);
	text(410 + (110 - text_w(LX("发弹幕", "Send"), 1)) / 2, 766, LX("发弹幕", "Send"), 0xffffff, 1);
	/* CC subtitle track pill */
	{
		char sl[100];
		int son = sub_on(), sw;
		sub_label(sl, sizeof sl);
		sw = text_w(sl, 1);
		fill(534, 758, 184, 32, son ? 0x4a2634 : PILL);
		text(534 + (184 - sw) / 2, 766, sl, son ? PK : 0xb0b0bc, 1);
	}
	/* right: speed cycle & quality pills */
	{
		char sb[32];
		spd_fmt(sb, sizeof sb);
		fill(1160, 758, 98, 32, PILL);
		text(1160 + (98 - text_w(sb, 1)) / 2, 766, sb, g_speed > 1.001 ? PK : 0xffffff, 1);
	}
	fill(1270, 758, 128, 32, PILL);
	{
		char qb[40];
		if (g_ply_local) snprintf(qb, sizeof qb, "%s", LX("本地播放", "Local playback"));
		else snprintf(qb, sizeof qb, LX("清晰度 %s", "Quality %s"), qn_label(g_ply_actual_qn > 0 ? g_ply_actual_qn : g_qn));
		text(1270 + (128 - text_w(qb, 1)) / 2, 766, qb, 0xffffff, 1);
	}

	/* ---- danmaku input bar (replaces control row) ---- */
	if (g_dm_typing) {
		const char *sb2 = LX("发送", "Send");
		shade_rect(0, 750, FBW, 50, 38);
		fill(0, 750, FBW, 1, 0x3a3a46);
		fill(22, 758, FBW - 166, 32, 0x1c1c24);
		fill(FBW - 134, 758, 116, 32, PK);
		text(FBW - 134 + (116 - text_w(sb2, 1)) / 2, 766, sb2, 0xffffff, 1);
	}
	dm_place();
	if (g_dm_toast[0] && GetTickCount64() - g_dm_toast_t < 3500) {
		int tw2 = text_w(g_dm_toast, 1);
		fill((FBW - tw2) / 2 - 14, 96, tw2 + 28, 32, 0x26262f);
		text((FBW - tw2) / 2, 104, g_dm_toast, PK, 1);
	}
}

/* consume queued mouse/key events; returns 1 if the overlay needs a repaint */
static int ply_events(PlyUi *u)
{
	int dirty = 0;
	ULONGLONG now = GetTickCount64();
	if (g_speed > spd_max()) g_speed = spd_max();
	if (g_spd_changed) { g_spd_changed = 0; u->speed_changed = 1; g_aud_apply = 1; u->show_t = now; dirty = 1; }
	if (g_spd_redraw) { g_spd_redraw = 0; u->show_t = now; dirty = 1; }
	if (g_pause_req) { g_pause_req = 0; u->paused ^= 1; g_aud_pause = u->paused; u->show_t = now; dirty = 1; }
	if (g_seek_rel) {
		int d = g_seek_rel; g_seek_rel = 0;
		LONGLONG t = u->cur + (LONGLONG)d * 10000000LL;
		if (t < 0) t = 0;
		if (u->dur > 0 && t > u->dur - 1000000LL) t = u->dur - 1000000LL;
		if (t < 0) t = 0;
		u->seek_to = t; u->seek_set = 1; u->show_t = now; dirty = 1;
	}
	if (g_ply_dn) {
		int just_shown = 0;
		g_ply_dn = 0;
		if (!u->overlay) { u->overlay = 1; u->show_t = now; u->press_shown = 1; just_shown = 1; dirty = 1; }
		else u->press_shown = 0;
		g_ply_mv = 0;
		if (u->overlay && g_ply_dy >= 712 && g_ply_dy < 740 && g_ply_dx >= 20 && g_ply_dx <= FBW - 20 && !just_shown) {
			u->dragging = 1;
			u->dragp = (g_ply_dx - 24.0) / (double)(FBW - 48);
			if (u->dragp < 0) u->dragp = 0; if (u->dragp > 1) u->dragp = 1;
		} else u->dragging = 0;
		if (u->overlay && g_ply_dy >= 656 && g_ply_dy < 706 && !just_shown) {
			if (g_ply_dx >= FBW - 132) {
				/* value box: start typing a number */
				g_spd_typing = 1; g_spd_buf[0] = 0; u->show_t = now; dirty = 1;
			} else if (g_ply_dx >= spd_x0() - 6 && g_ply_dx <= spd_x1() + 8) {
				u->spdrag = 1;
				g_spd_typing = 0;
				g_speed = spd_from_x(g_ply_dx);
				g_spd_changed = 1; u->show_t = now; dirty = 1;
			}
		} else if (g_spd_typing) {
			/* clicked elsewhere while typing: accept what's typed */
			if (g_spd_buf[0]) { double v = atof(g_spd_buf); if (v < 1.0) v = 1.0; if (v > spd_max()) v = spd_max(); g_speed = v; g_spd_changed = 1; g_aud_apply = 1; }
			g_spd_typing = 0; g_spd_buf[0] = 0; dirty = 1;
		}
		u->base_ok = 0;
	}
	if (g_ply_mv) {
		g_ply_mv = 0;
		if (u->dragging) {
			double dp = (g_ply_mx - 24.0) / (double)(FBW - 48);
			if (dp < 0) dp = 0; if (dp > 1) dp = 1;
			u->dragp = dp; u->show_t = now; dirty = 1;
		}
		if (u->spdrag) {
			g_speed = spd_from_x(g_ply_mx);
			g_spd_changed = 1; u->show_t = now; dirty = 1;
		}
	}
	if (g_dm_redraw) { g_dm_redraw = 0; u->show_t = now; dirty = 1; }
	if (g_ply_up) {
		int x = g_ply_ux, y = g_ply_uy;
		g_ply_up = 0;
		if (u->press_shown) {
			/* a single tap that only reveals the controls must keep them visible;
			   don't treat its release as a background click that hides the overlay */
			u->press_shown = 0;
			u->show_t = now;
			u->base_ok = 0;
			dirty = 1;
		} else if (g_dm_typing) {
			if (x >= FBW - 140 && y >= 750) dm_submit();
			dirty = 1;
		} else if (u->spdrag) { u->spdrag = 0; u->show_t = now; dirty = 1; u->base_ok = 0; }
		else if (u->dragging) {
			u->dragging = 0;
			u->seek_to = (LONGLONG)(u->dragp * (double)u->dur);
			u->seek_set = 1; u->show_t = now; dirty = 1;
		} else if (u->overlay) {
			if (y >= 750) {
				/* bottom control row */
				if (x >= 20 && x < 70) { u->paused ^= 1; g_aud_pause = u->paused; u->show_t = now; dirty = 1; }
				else if (x >= 70 && x < 118) { u->want_stop = 1; }
				else if (x >= 118 && x < 186) { g_volume -= 10; if (g_volume < 0) g_volume = 0; g_aud_apply = 1; u->show_t = now; dirty = 1; }
				else if (x >= 222 && x < 270) { g_volume += 10; if (g_volume > 100) g_volume = 100; g_aud_apply = 1; u->show_t = now; dirty = 1; }
				else if (x >= 282 && x < 398) { g_dm_show = !g_dm_show; u->show_t = now; u->base_ok = 0; dirty = 1; }
				else if (x >= 410 && x < 520) {
					if (!strstr(g_cookie, "SESSDATA=")) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("请先登录再发弹幕", "Log in first to send danmaku")); g_dm_toast_t = now; }
					else if (g_cur_cid <= 0) { snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("缺少视频 cid，重新进播放页再试", "Missing video cid, reopen the player and try again")); g_dm_toast_t = now; }
					else {
						if (!g_ed_ok) login_edits_ensure();
						g_dm_typing = 1; g_dm_toast[0] = 0;
						g_ply_cur_ms = (long long)(u->cur / 10000LL);
						u->paused = 1; g_aud_pause = 1; u->show_t = now;
						if (g_den) SendMessageW(g_den, WM_SETTEXT, 0, (LPARAM)L"");
						dm_place(); dm_focus();
					}
					dirty = 1;
				}
				else if (x >= 534 && x < 718) {
					sub_cycle();
					u->show_t = now; dirty = 1;
				}
				else if (x >= 1160 && x < 1258) {
					/* cycle common speeds */
					static const double cyc[] = { 1.0, 1.25, 1.5, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 100.0, 200.0 };
					int k, nx = 0, ncyc = g_spd_unlock ? 11 : 4;
					for (k = 0; k < ncyc; k++) if (g_speed < cyc[k] - 0.001) { nx = k; break; } else nx = 0;
					if (g_speed >= cyc[ncyc - 1] - 0.001) nx = 0;
					g_speed = cyc[nx]; g_spd_changed = 1; u->show_t = now; dirty = 1;
				}
				else if (x >= 1270 && x < 1398) {
					if (!g_ply_local) { g_qn = next_play_qn(g_qn); u->want_q = 1; u->want_stop = 1; }
					u->show_t = now;
				}
				else { u->show_t = now; }
			} else if (y >= 706 && y < 750) { u->show_t = now; }
			else if (y >= 656 && y < 706) { u->show_t = now; }
			else if (y >= 56 && y < 86 && x >= FBW - 104 && x < FBW - 20) { u->want_detail = 1; u->want_stop = 1; }
			else if (y < 56 && x < 56) { u->want_stop = 1; }
			else if (y < 56) { u->show_t = now; }
			else {
				int cx = FBW / 2, cy = FBH / 2 - 36;
				if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= 46 * 46) { u->paused ^= 1; g_aud_pause = u->paused; u->show_t = now; dirty = 1; }
				else { u->overlay = 0; dirty = 1; }
			}
		}
	}
	if (u->overlay && !u->paused && !u->dragging && !u->spdrag && !g_spd_typing && !g_dm_typing && now - u->show_t > 4000) { u->overlay = 0; dirty = 1; }
	return dirty;
}

static LONGLONG mf_duration(IMFSourceReader *rd)
{
	PROPVARIANT pv;
	ZeroMemory(&pv, sizeof pv);
	pv.vt = VT_I8;
	if (SUCCEEDED(rd->lpVtbl->GetPresentationAttribute(rd, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &pv))) {
		if (pv.vt == VT_I8) return pv.hVal.QuadPart;
	}
	return 0;
}

/* ---------------- danmaku: raw inflate + xml parse + overlay draw ---------------- */
typedef struct { unsigned char *out; int outcap, outlen; const unsigned char *in; int inlen, inpos; unsigned bitbuf; int bitcnt, err; } Inf;
static int inf_bits(Inf *d, int n)
{
	int v;
	while (d->bitcnt < n) {
		if (d->inpos >= d->inlen) { d->err = 1; return 0; }
		d->bitbuf |= (unsigned)d->in[d->inpos++] << d->bitcnt;
		d->bitcnt += 8;
	}
	v = (int)(d->bitbuf & ((1u << n) - 1));
	d->bitbuf >>= n; d->bitcnt -= n;
	return v;
}
static int inf_put(Inf *d, unsigned char c)
{
	if (d->outlen >= d->outcap) {
		int nc = d->outcap ? d->outcap * 2 : 65536;
		unsigned char *no = realloc(d->out, nc);
		if (!no) { d->err = 1; return -1; }
		d->out = no; d->outcap = nc;
	}
	d->out[d->outlen++] = c;
	return 0;
}
static void inf_build(const int *len, int n, int *count, int *sym)
{
	int i, off[16];
	for (i = 0; i < 16; i++) count[i] = 0;
	for (i = 0; i < n; i++) count[len[i]]++;
	off[1] = 0;
	for (i = 2; i < 16; i++) off[i] = off[i - 1] + count[i - 1];
	for (i = 0; i < n; i++) if (len[i]) sym[off[len[i]]++] = i;
}
static int inf_dec(Inf *d, int *count, int *sym)
{
	int code = 0, first = 0, index = 0, len;
	for (len = 1; len <= 15; len++) {
		code |= inf_bits(d, 1);
		if (d->err) return -1;
		if (code - count[len] < first) return sym[index + (code - first)];
		index += count[len];
		first = (first + count[len]) << 1;
		code <<= 1;
	}
	d->err = 1;
	return -1;
}
static unsigned char *inflate_raw(const unsigned char *in, int inlen, int *outlen)
{
	static const int lbase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
	static const int lext[29]  = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
	static const int dbase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
	static const int dext[30]  = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
	static const int clord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
	Inf d; int bfinal, btype, i;
	int lc[16], ls[288], dc[16], ds[32], clc[16], cls[19], len[320];
	memset(&d, 0, sizeof d);
	d.in = in; d.inlen = inlen;
	do {
		bfinal = inf_bits(&d, 1); btype = inf_bits(&d, 2);
		if (d.err) break;
		if (btype == 0) {
			int ln, nln;
			d.bitbuf >>= d.bitcnt; d.bitcnt = 0;
			if (d.inpos + 4 > d.inlen) { d.err = 1; break; }
			ln = in[d.inpos] | (in[d.inpos + 1] << 8);
			nln = in[d.inpos + 2] | (in[d.inpos + 3] << 8);
			d.inpos += 4;
			if ((ln ^ 0xffff) != nln || d.inpos + ln > d.inlen) { d.err = 1; break; }
			for (i = 0; i < ln; i++) if (inf_put(&d, in[d.inpos++])) break;
		} else if (btype == 1) {
			for (i = 0; i < 288; i++) len[i] = i < 144 ? 8 : (i < 256 ? 9 : (i < 280 ? 7 : 8));
			inf_build(len, 288, lc, ls);
			for (i = 0; i < 30; i++) len[i] = 5;
			inf_build(len, 30, dc, ds);
			goto block;
		} else if (btype == 2) {
			int hlit, hdist, hclen, k;
			hlit = inf_bits(&d, 5) + 257; hdist = inf_bits(&d, 5) + 1; hclen = inf_bits(&d, 4) + 4;
			if (hlit > 286 || hdist > 30) { d.err = 1; break; }
			for (i = 0; i < 19; i++) len[i] = 0;
			for (i = 0; i < hclen; i++) len[clord[i]] = inf_bits(&d, 3);
			inf_build(len, 19, clc, cls);
			k = 0;
			while (k < hlit + hdist) {
				int sym = inf_dec(&d, clc, cls), rep, v;
				if (sym < 0) break;
				if (sym < 16) { len[k++] = sym; continue; }
				if (sym == 16) { if (k == 0) { d.err = 1; break; } v = len[k - 1]; rep = 3 + inf_bits(&d, 2); }
				else if (sym == 17) { v = 0; rep = 3 + inf_bits(&d, 3); }
				else { v = 0; rep = 11 + inf_bits(&d, 7); }
				while (rep-- > 0 && k < hlit + hdist) len[k++] = v;
			}
			if (d.err) break;
			inf_build(len, hlit, lc, ls);
			inf_build(len + hlit, hdist, dc, ds);
		block:
			for (;;) {
				int sym = inf_dec(&d, lc, ls), l, dist, e;
				if (sym < 0) break;
				if (sym < 256) { if (inf_put(&d, (unsigned char)sym)) break; continue; }
				if (sym == 256) break;
				sym -= 257;
				if (sym >= 29) { d.err = 1; break; }
				l = lbase[sym] + inf_bits(&d, lext[sym]);
				dist = inf_dec(&d, dc, ds);
				if (dist < 0 || dist >= 30) { d.err = 1; break; }
				e = dbase[dist] + inf_bits(&d, dext[dist]);
				if (e <= 0 || e > d.outlen) { d.err = 1; break; }
				while (l-- > 0) {
					if (inf_put(&d, d.out[d.outlen - e])) break;
				}
			}
		} else { d.err = 1; break; }
	} while (!bfinal && !d.err);
	if (d.err && d.outlen == 0) { free(d.out); return NULL; }
	if (d.outlen >= d.outcap) {
		unsigned char *no = realloc(d.out, d.outlen + 1);
		if (no) d.out = no;
	}
	if (d.out) d.out[d.outlen] = 0;
	*outlen = d.outlen;
	return d.out;
}

typedef struct { float t; unsigned color; char *txt; } Dm;
static Dm *g_dm;
static int g_dm_n, g_dm_ready;
static HANDLE g_dm_th;
static long long g_dm_cid;

static void dm_unesc(char *s)
{
	char *r = s, *w = s;
	while (*r) {
		if (*r == '&') {
			if (!strncmp(r, "&amp;", 5)) { *w++ = '&'; r += 5; continue; }
			if (!strncmp(r, "&lt;", 4)) { *w++ = '<'; r += 4; continue; }
			if (!strncmp(r, "&gt;", 4)) { *w++ = '>'; r += 4; continue; }
			if (!strncmp(r, "&quot;", 6)) { *w++ = '"'; r += 6; continue; }
			if (!strncmp(r, "&apos;", 6)) { *w++ = '\''; r += 6; continue; }
		}
		*w++ = *r++;
	}
	*w = 0;
}

static void dm_parse(char *xml)
{
	char *p = xml, *end = xml + strlen(xml);
	Dm *arr = NULL; int n = 0, cap = 0;
	while ((p = strstr(p, "<d p=\"")) && p < end) {
		char *q = p + 6, *te, *endd;
		double t; unsigned color = 0xffffff; int commas = 0;
		t = atof(q);
		while (*q && *q != '"' && commas < 4) {
			if (*q == ',') {
				commas++;
				if (commas == 3) color = (unsigned)strtoul(q + 1, NULL, 10);
			}
			q++;
		}
		te = strchr(q, '>');
		if (!te) break;
		te++;
		endd = strstr(te, "</d>");
		if (!endd) break;
		if (t >= 0 && endd > te) {
			if (n >= cap) {
				cap = cap ? cap * 2 : 512;
				arr = realloc(arr, cap * sizeof(Dm));
				if (!arr) break;
			}
			arr[n].t = (float)t; arr[n].color = color;
			{
				int m = (int)(endd - te);
				arr[n].txt = malloc(m + 1);
				memcpy(arr[n].txt, te, m); arr[n].txt[m] = 0;
				dm_unesc(arr[n].txt);
				n++;
			}
		}
		p = endd + 4;
	}
	if (g_dm) { int i; for (i = 0; i < g_dm_n; i++) free(g_dm[i].txt); free(g_dm); }
	g_dm = arr; g_dm_n = n;
}
static DWORD WINAPI dm_thread(LPVOID arg)
{
	long long cid = *(long long *)arg; free(arg);
	char url[128];
	size_t n = 0; int xn = 0;
	unsigned char *raw, *xml = NULL;
	snprintf(url, sizeof(url), "https://comment.bilibili.com/%lld.xml", cid);
	raw = win_http_ua(url, "Referer: https://www.bilibili.com/\r\n", &n, UA_D);
	if (!raw) { g_dm_ready = -1; return 0; }
	if (n > 0 && raw[0] == '<') { xml = raw; xn = (int)n; }
	else {
		xml = inflate_raw(raw, (int)n, &xn);
		free(raw);
	}
	if (xml && xn > 0 && xml[0] == '<') dm_parse((char *)xml);
	if (xml && xml != raw) free(xml);
	g_dm_ready = 1;
	return 0;
}
static void dm_kick(long long cid)
{
	if (cid <= 0) return;
	if (g_dm_th) {
		if (WaitForSingleObject(g_dm_th, 0) != WAIT_OBJECT_0) {
			if (cid == g_dm_cid) return;   /* same video still loading */
			WaitForSingleObject(g_dm_th, 3000);
		}
		CloseHandle(g_dm_th); g_dm_th = NULL;
	}
	if (g_dm) { int i; for (i = 0; i < g_dm_n; i++) free(g_dm[i].txt); free(g_dm); g_dm = NULL; g_dm_n = 0; }
	g_dm_ready = 0; g_dm_cid = cid;
	{
		long long *a = malloc(sizeof(long long));
		*a = cid;
		g_dm_th = CreateThread(NULL, 0, dm_thread, a, 0, NULL);
		if (!g_dm_th) free(a);
	}
}
static void dm_draw(double sec)
{
	int i;
	if (!g_dm_show || !g_dm || !g_dm_n) return;
	for (i = 0; i < g_dm_n; i++) {
		Dm *m = &g_dm[i];
		double el = sec - m->t;
		int w, x, y, j;
		char ch;
		if (el < 0 || el > 7.0) continue;
		x = FBW - (int)(el * 105.0);
		y = 56 + (i % 26) * 21;
		if (y > 630) continue;
		{
			const char *wp = m->txt; w = 0;
			while (*wp) { unsigned cp2 = u8next(&wp); w += cp2 >= 0x2e80 ? 16 : 8; }
		}
		if (x > FBW || x + w < 0) continue;
		/* simple dark shadow, then colored text */
		for (j = 0; j < 2; j++) {
			int ox = j ? 0 : 1, oy = j ? 0 : 1;
			unsigned col = j ? (m->color ? m->color : 0xffffff) : 0x000000;
			const char *p = m->txt; int cx = x + ox, cy = y + oy;
			while (*p) {
				const char *sv = p; unsigned cp = u8next(&p);
				if (cx + (cp >= 0x2e80 ? 16 : 8) < 0) { cx += (cp >= 0x2e80 ? 16 : 8); continue; }
				if (cx > FBW) break;
				draw_glyph(cx, cy, cp, col, 1);
				cx += (cp >= 0x2e80 ? 16 : 8);
				(void)ch; (void)sv;
			}
		}
	}
}


/* ---------------- CC subtitles (multi-track, offline cache) ---------------- */
typedef struct { double from, to; char txt[240]; } SubLine;
typedef struct { char lan[32]; char doc[64]; char url[700]; } SubTrack;
#define SUB_MAX_TRACKS 12
static SubLine *g_sub;
static int g_sub_n;
static SubTrack g_sub_tr[SUB_MAX_TRACKS];
static int g_sub_trn;
static int g_sub_cur = -1;
static char g_sub_sel[32];
static char g_sub_bv[24];
static long long g_sub_cid;
static volatile LONG g_sub_gen;
static volatile LONG g_sub_cs;

static void sub_lock(void)
{
	int sp = 0;
	while (InterlockedCompareExchange(&g_sub_cs, 1, 0) != 0) {
		if (sp++ > 40) Sleep(1); else Sleep(0);
	}
}
static void sub_unlock(void) { InterlockedExchange(&g_sub_cs, 0); }

static void sub_sanitize_lan(const char *lan, char *out, size_t n)
{
	const unsigned char *p = (const unsigned char *)(lan ? lan : "");
	size_t o = 0;
	while (*p && o + 1 < n) {
		unsigned char c = *p++;
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') out[o++] = (char)c;
		else out[o++] = '_';
	}
	out[o] = 0;
	if (!o) snprintf(out, n, "und");
}
static void sub_cache_path(const char *bv, long long cid, const char *tail, char *out, size_t n)
{
	snprintf(out, n, "%s\\%s_%lld%s", cache_dir(), bv ? bv : "", cid, tail);
}
static void sub_body_path(const char *bv, long long cid, const char *lan, char *out, size_t n)
{
	char safe[40], tail[96];
	sub_sanitize_lan(lan, safe, sizeof safe);
	snprintf(tail, sizeof tail, ".sub.%s.json", safe);
	sub_cache_path(bv, cid, tail, out, n);
}
static char *sub_read_file(const char *path, size_t *outn)
{
	FILE *f = fopen(path, "rb");
	long sz;
	char *b;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
	if (sz <= 0 || sz > 8 * 1024 * 1024) { fclose(f); return NULL; }
	b = (char *)malloc((size_t)sz + 1);
	if (!b) { fclose(f); return NULL; }
	if (fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
	fclose(f);
	b[sz] = 0;
	if (outn) *outn = (size_t)sz;
	return b;
}
static void sub_write_file(const char *path, const void *data, size_t n)
{
	char tmp[640];
	FILE *f;
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	f = fopen(tmp, "wb");
	if (!f) return;
	if (fwrite(data, 1, n, f) != n) { fclose(f); DeleteFileA(tmp); return; }
	fclose(f);
	MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
}
static int sub_load_meta(const char *bv, long long cid, SubTrack *out)
{
	char p[600], *txt, *line;
	int n = 0;
	sub_cache_path(bv, cid, ".sublist", p, sizeof p);
	txt = sub_read_file(p, NULL);
	if (!txt) return 0;
	line = txt;
	while (*line && n < SUB_MAX_TRACKS) {
		char *e = strchr(line, '\n'), *t1, *t2;
		size_t l;
		if (e) *e = 0;
		l = strlen(line);
		while (l > 0 && line[l - 1] == '\r') line[--l] = 0;
		t1 = strchr(line, '\t');
		t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
		if (t1 && t2) {
			SubTrack *tr;
			*t1 = 0; *t2 = 0;
			tr = &out[n];
			memset(tr, 0, sizeof *tr);
			snprintf(tr->lan, sizeof tr->lan, "%s", line);
			snprintf(tr->doc, sizeof tr->doc, "%s", t1 + 1);
			snprintf(tr->url, sizeof tr->url, "%s", t2 + 1);
			if (tr->lan[0] && tr->url[0]) n++;
		}
		if (!e) break;
		line = e + 1;
	}
	free(txt);
	return n;
}
static void sub_save_meta(const char *bv, long long cid, SubTrack *tr, int n)
{
	char p[600];
	FILE *f;
	int i;
	sub_cache_path(bv, cid, ".sublist", p, sizeof p);
	f = fopen(p, "wb");
	if (!f) return;
	for (i = 0; i < n; i++) fprintf(f, "%s\t%s\t%s\n", tr[i].lan, tr[i].doc, tr[i].url);
	fclose(f);
}
static void sub_clean_tsv(char *s)
{
	char *p;
	if (!s) return;
	for (p = s; *p; p++) if (*p == '\t' || *p == '\r' || *p == '\n') *p = ' ';
}
static int sub_parse_tracks(const char *js, SubTrack *out, int max)
{
	const char *p;
	int n = 0;
	if (!js) return 0;
	p = strstr(js, "\"subtitles\":");
	if (!p) return 0;
	p = strchr(p, '[');
	if (!p) return 0;
	p++;
	while (*p && *p != ']' && n < max) {
		const char *st, *en;
		char *ob, *lan, *doc, *url;
		int l;
		while (*p && *p != '{' && *p != ']') p++;
		if (*p != '{') break;
		st = p;
		en = json_obj_end(st);
		if (en <= st) break;
		l = (int)(en - st);
		ob = (char *)malloc((size_t)l + 1);
		if (!ob) break;
		memcpy(ob, st, (size_t)l); ob[l] = 0;
		lan = jstr(ob, "lan", 0);
		doc = jstr(ob, "lan_doc", 0);
		url = jstr(ob, "subtitle_url", 0);
		if (url && url[0]) {
			SubTrack *tr = &out[n];
			memset(tr, 0, sizeof *tr);
			sub_clean_tsv(lan);
			sub_clean_tsv(doc);
			snprintf(tr->lan, sizeof tr->lan, "%s", lan ? lan : "und");
			snprintf(tr->doc, sizeof tr->doc, "%s", (doc && doc[0]) ? doc : (lan ? lan : "Subtitle"));
			if (url[0] == '/' && url[1] == '/') snprintf(tr->url, sizeof tr->url, "https:%s", url);
			else snprintf(tr->url, sizeof tr->url, "%s", url);
			n++;
		}
		free(lan); free(doc); free(url); free(ob);
		p = en;
		while (*p == ',' || *p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
	}
	return n;
}
static SubLine *sub_parse_body(const char *raw, int *outn)
{
	SubLine *arr = NULL;
	int cnt = 0, cap = 0;
	const char *bd, *q;
	if (outn) *outn = 0;
	if (!raw) return NULL;
	bd = strstr(raw, "\"body\":");
	if (!bd) return NULL;
	q = strchr(bd, '[');
	if (!q) return NULL;
	q++;
	while (q && *q && *q != ']') {
		const char *st, *en;
		int l;
		char *ob, *t;
		while (*q && *q != '{' && *q != ']') q++;
		if (*q != '{') break;
		st = q;
		en = json_obj_end(st);
		if (en <= st) break;
		l = (int)(en - st);
		ob = (char *)malloc((size_t)l + 1);
		if (!ob) break;
		memcpy(ob, st, (size_t)l); ob[l] = 0;
		t = jstr(ob, "content", 0);
		if (t && t[0]) {
			if (cnt == cap) {
				int nc = cap ? cap * 2 : 64;
				SubLine *na = (SubLine *)realloc(arr, sizeof(SubLine) * (size_t)nc);
				if (!na) { free(t); free(ob); break; }
				arr = na; cap = nc;
			}
			memset(&arr[cnt], 0, sizeof(SubLine));
			arr[cnt].from = (double)jnum(ob, "from", 0);
			arr[cnt].to = (double)jnum(ob, "to", 0);
			snprintf(arr[cnt].txt, sizeof arr[cnt].txt, "%s", t);
			cnt++;
		}
		free(t); free(ob);
		q = en;
		while (*q == ',' || *q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
	}
	if (outn) *outn = cnt;
	if (cnt == 0) { free(arr); return NULL; }
	return arr;
}
static int sub_fetch_tracks(const char *bv, long long cid, SubTrack *out)
{
	char url[256], *js;
	int n;
	if (!bv || !bv[0] || cid <= 0) return 0;
	snprintf(url, sizeof url, "https://api.bilibili.com/x/player/v2?bvid=%s&cid=%lld", bv, cid);
	js = api_get(url);
	if (!js) return 0;
	n = sub_parse_tracks(js, out, SUB_MAX_TRACKS);
	free(js);
	return n;
}
static int sub_read_sel(const char *bv, long long cid, char *out, size_t n)
{
	char p[600], *raw;
	size_t l;
	out[0] = 0;
	sub_cache_path(bv, cid, ".subsel", p, sizeof p);
	raw = sub_read_file(p, NULL);
	if (!raw) return 0;
	{
		char *p2 = raw;
		while (*p2 == ' ' || *p2 == '\t' || *p2 == '\r' || *p2 == '\n') p2++;
		snprintf(out, n, "%s", p2);
	}
	free(raw);
	l = strlen(out);
	while (l > 0 && (out[l - 1] == '\r' || out[l - 1] == '\n' || out[l - 1] == ' ' || out[l - 1] == '\t')) out[--l] = 0;
	return out[0] != 0;
}
static void sub_write_sel(const char *bv, long long cid, const char *sel)
{
	char p[600];
	if (!bv || !bv[0] || cid <= 0 || !sel || !sel[0]) return;
	sub_cache_path(bv, cid, ".subsel", p, sizeof p);
	sub_write_file(p, sel, strlen(sel));
}
static int sub_find_lan(SubTrack *tr, int n, const char *lan)
{
	int i;
	if (!lan || !lan[0]) return -1;
	for (i = 0; i < n; i++) if (!_stricmp(tr[i].lan, lan)) return i;
	return -1;
}
static int sub_choose_track(SubTrack *tr, int n, const char *saved)
{
	static const char *const pref[] = {
		"zh-CN", "zh-Hans", "ai-zh", "zh", "zh-Hant", "zh-TW", "zh-HK",
		"zh-Hant-TW", "zh-Hant-HK", "ai-en", "en-US", "en", NULL
	};
	int i, k;
	if (n <= 0) return -1;
	if (saved && saved[0]) {
		if (!_stricmp(saved, "off")) return -1;
		i = sub_find_lan(tr, n, saved);
		if (i >= 0) return i;
	}
	for (k = 0; pref[k]; k++) {
		i = sub_find_lan(tr, n, pref[k]);
		if (i >= 0) return i;
	}
	for (i = 0; i < n; i++) if (strstr(tr[i].lan, "zh") || strstr(tr[i].lan, "Chinese")) return i;
	return 0;
}
static SubLine *sub_get_body(const char *bv, long long cid, const SubTrack *tr, int *outn)
{
	char bp[600];
	char *raw;
	size_t rn = 0;
	SubLine *arr;
	unsigned char *net;
	if (outn) *outn = 0;
	if (!tr) return NULL;
	sub_body_path(bv, cid, tr->lan, bp, sizeof bp);
	raw = sub_read_file(bp, &rn);
	if (raw) {
		arr = sub_parse_body(raw, outn);
		free(raw);
		if (arr && outn && *outn > 0) return arr;
		free(arr);
	}
	if (!tr->url[0]) return NULL;
	net = win_http(tr->url, "Referer: https://www.bilibili.com/\r\n", &rn);
	if (!net) return NULL;
	if (rn > 0) sub_write_file(bp, net, rn);
	arr = sub_parse_body((char *)net, outn);
	free(net);
	return arr;
}

typedef struct {
	char bv[20];
	long long cid;
	LONG gen;
	int mode;          /* 0 = play load, 1 = prefetch, 2 = switch track */
	char lan[32];
} SubJob;

static DWORD WINAPI sub_thread(LPVOID pv)
{
	SubJob *j = (SubJob *)pv;
	SubTrack tr[SUB_MAX_TRACKS];
	int trn = 0;

	if (!j) return 0;
	if (j->mode == 2) {
		SubTrack one;
		SubLine *arr;
		int an = 0, found = 0, i;
		sub_lock();
		if (g_sub_gen == j->gen) {
			for (i = 0; i < g_sub_trn; i++)
				if (!strcmp(g_sub_tr[i].lan, j->lan)) { one = g_sub_tr[i]; found = 1; break; }
		}
		sub_unlock();
		if (!found) { free(j); return 0; }
		arr = sub_get_body(j->bv, j->cid, &one, &an);
		sub_lock();
		if (g_sub_gen == j->gen && g_sub_cur >= 0 && g_sub_cur < g_sub_trn &&
		    !strcmp(g_sub_tr[g_sub_cur].lan, j->lan)) {
			free(g_sub); g_sub = arr; g_sub_n = an; arr = NULL;
		}
		sub_unlock();
		free(arr); free(j);
		return 0;
	}

	trn = sub_load_meta(j->bv, j->cid, tr);
	if (trn <= 0) {
		SubTrack nt[SUB_MAX_TRACKS];
		int nn = sub_fetch_tracks(j->bv, j->cid, nt);
		if (nn > 0) {
			trn = nn;
			memcpy(tr, nt, sizeof(SubTrack) * (size_t)trn);
			sub_save_meta(j->bv, j->cid, tr, trn);
		}
	}
	{
		char saved[32] = { 0 }, sel[32] = { 0 };
		int cur, an = 0;
		SubLine *arr = NULL;
		sub_read_sel(j->bv, j->cid, saved, sizeof saved);
		cur = sub_choose_track(tr, trn, saved[0] ? saved : NULL);
		if (j->mode == 1 && cur < 0 && trn > 0) cur = sub_choose_track(tr, trn, NULL);
		if (cur >= 0) snprintf(sel, sizeof sel, "%s", tr[cur].lan);
		else if (saved[0] && !_stricmp(saved, "off")) snprintf(sel, sizeof sel, "off");

		if (j->mode == 1) {
			/* background prefetch for downloads: list + chosen/default track */
			if (cur >= 0) {
				arr = sub_get_body(j->bv, j->cid, &tr[cur], &an);
				free(arr);
			}
			free(j);
			return 0;
		}

		sub_lock();
		if (g_sub_gen == j->gen) {
			int i;
			for (i = 0; i < trn; i++) g_sub_tr[i] = tr[i];
			g_sub_trn = trn;
			g_sub_cur = cur;
			snprintf(g_sub_sel, sizeof g_sub_sel, "%s", sel);
		}
		sub_unlock();
		if (sel[0]) sub_write_sel(j->bv, j->cid, sel);

		if (cur >= 0) arr = sub_get_body(j->bv, j->cid, &tr[cur], &an);
		sub_lock();
		if (g_sub_gen == j->gen && g_sub_cur == cur) {
			free(g_sub); g_sub = arr; g_sub_n = an; arr = NULL;
		}
		sub_unlock();
		free(arr);
	}
	free(j);
	return 0;
}

static void sub_prefetch(const char *bv, long long cid)
{
	SubJob *j;
	HANDLE h;
	if (!bv || !bv[0] || cid <= 0) return;
	j = (SubJob *)calloc(1, sizeof(SubJob));
	if (!j) return;
	snprintf(j->bv, sizeof j->bv, "%s", bv);
	j->cid = cid;
	j->mode = 1;
	h = CreateThread(NULL, 0, sub_thread, j, 0, NULL);
	if (h) CloseHandle(h); else free(j);
}
static void sub_kick(const char *bv, long long cid)
{
	SubJob *j;
	HANDLE h;
	LONG gen;
#ifdef PLAT_WIN
	g_sub_active = 0; g_sub_line_n = 0;
#endif
	sub_lock();
	free(g_sub); g_sub = NULL; g_sub_n = 0;
	g_sub_trn = 0; g_sub_cur = -1; g_sub_sel[0] = 0;
	snprintf(g_sub_bv, sizeof g_sub_bv, "%s", bv ? bv : "");
	g_sub_cid = cid;
	gen = InterlockedIncrement(&g_sub_gen);
	sub_unlock();
	if (!bv || !bv[0] || cid <= 0) return;
	j = (SubJob *)calloc(1, sizeof(SubJob));
	if (!j) return;
	snprintf(j->bv, sizeof j->bv, "%s", bv);
	j->cid = cid;
	j->gen = gen;
	j->mode = 0;
	h = CreateThread(NULL, 0, sub_thread, j, 0, NULL);
	if (h) CloseHandle(h); else free(j);
}
static void sub_cycle(void)
{
	char bv[24] = { 0 }, lan[32] = { 0 };
	long long cid;
	LONG gen;
	int nxt = -1, n;
	SubJob *j;
	HANDLE h;
	sub_lock();
	n = g_sub_trn;
	if (n <= 0) {
		sub_unlock();
		snprintf(g_dm_toast, sizeof g_dm_toast, "%s", LX("这个视频没有字幕", "No subtitles for this video"));
		g_dm_toast_t = GetTickCount64();
		return;
	}
	if (g_sub_cur < 0) nxt = 0;
	else if (g_sub_cur + 1 < n) nxt = g_sub_cur + 1;
	else nxt = -1;
	g_sub_cur = nxt;
	if (nxt < 0) {
		snprintf(g_sub_sel, sizeof g_sub_sel, "off");
		free(g_sub); g_sub = NULL; g_sub_n = 0;
	} else {
		snprintf(g_sub_sel, sizeof g_sub_sel, "%s", g_sub_tr[nxt].lan);
		snprintf(lan, sizeof lan, "%s", g_sub_sel);
	}
	snprintf(bv, sizeof bv, "%s", g_sub_bv);
	cid = g_sub_cid;
	gen = g_sub_gen;
	sub_unlock();
	sub_write_sel(bv, cid, nxt < 0 ? "off" : lan);
	if (nxt < 0) return;
	j = (SubJob *)calloc(1, sizeof(SubJob));
	if (!j) return;
	snprintf(j->bv, sizeof j->bv, "%s", bv);
	j->cid = cid; j->gen = gen; j->mode = 2;
	snprintf(j->lan, sizeof j->lan, "%s", lan);
	h = CreateThread(NULL, 0, sub_thread, j, 0, NULL);
	if (h) CloseHandle(h); else free(j);
}
static int sub_on(void)
{
	int v;
	sub_lock();
	v = (g_sub_cur >= 0 && g_sub_cur < g_sub_trn);
	sub_unlock();
	return v;
}
static void sub_label(char *out, size_t n)
{
	sub_lock();
	if (g_sub_trn <= 0) {
		snprintf(out, n, "%s", LX("字幕 无", "CC N/A"));
	} else if (g_sub_cur < 0 || g_sub_cur >= g_sub_trn) {
		snprintf(out, n, "%s", LX("字幕 关", "CC Off"));
	} else {
		char doc[64];
		size_t l;
		snprintf(doc, sizeof doc, "%s", g_sub_tr[g_sub_cur].doc[0] ? g_sub_tr[g_sub_cur].doc : g_sub_tr[g_sub_cur].lan);
		l = strlen(doc);
		if (l > 18) {
			size_t cut = 18;
			while (cut > 0 && ((unsigned char)doc[cut] & 0xC0) == 0x80) cut--;
			doc[cut] = 0;
		}
		snprintf(out, n, LX("字幕 %s", "CC %s"), doc);
	}
	sub_unlock();
}
static void sub_draw(double sec)
{
	int i, hit = -1, have = 0;
	char src[300];
#ifdef PLAT_WIN
	g_sub_active = 0;
	g_sub_line_n = 0;
#endif
	sub_lock();
	if (g_sub && g_sub_n > 0) {
		for (i = 0; i < g_sub_n; i++) {
			if (sec >= g_sub[i].from && sec <= g_sub[i].to) { hit = i; break; }
			if (g_sub[i].from > sec) break;
		}
		if (hit >= 0) {
			snprintf(src, sizeof src, "%s", g_sub[hit].txt);
			have = 1;
		}
	}
	sub_unlock();
	if (!have) return;
	{
		char buf[300], line[300], lines[4][300];
		int o = 0, st = 0, nl = 0, li, len;
		const char *q = src;
		while (*q && o < (int)sizeof(buf) - 1) {
			if (*q == '\n' || *q == '\r') { buf[o++] = ' '; q++; }
			else buf[o++] = *q++;
		}
		buf[o] = 0;
		len = (int)strlen(buf);
		while (st < len && nl < 4) {
			int best = 0, e = st;
			while (e < len) {
				int ne = e + 1, cp;
				while (ne < len && ((unsigned char)buf[ne] & 0xC0) == 0x80) ne++;
				cp = ne - st;
				if (cp > (int)sizeof(line) - 1) cp = (int)sizeof(line) - 1;
				memcpy(line, buf + st, (size_t)cp); line[cp] = 0;
				if (text_w(line, 1) > FBW - 48) break;
				best = ne; e = ne;
			}
			if (best <= st) best = len;
			{
				int cp = best - st;
				if (cp > (int)sizeof(lines[0]) - 1) cp = (int)sizeof(lines[0]) - 1;
				memcpy(lines[nl], buf + st, (size_t)cp);
				lines[nl][cp] = 0;
			}
			nl++;
			st = best;
			while (st < len && buf[st] == ' ') st++;
		}
#ifdef PLAT_WIN
		{
			int y0 = 630 - nl * 22;
			for (li = 0; li < nl && li < 4; li++) {
				snprintf(g_sub_lines[li], sizeof g_sub_lines[li], "%s", lines[li]);
				g_sub_y[li] = y0 + li * 22 + 2;
			}
			g_sub_line_n = nl > 4 ? 4 : nl;
			g_sub_active = 1;
		}
#else
		{
			int y0 = 630 - nl * 22;
			for (li = 0; li < nl; li++) {
				int w = text_w(lines[li], 1);
				fill((FBW - w) / 2 - 6, y0 + li * 22, w + 12, 21, 0x000000);
				text((FBW - w) / 2, y0 + li * 22 + 2, lines[li], 0xffffff, 1);
			}
		}
#endif
	}
}
static void sub_forget_from_mp4(const char *mp4)
{
	const char *fn;
	char stem[180], p[660], full[720];
	char *q;
	WIN32_FIND_DATAA fd;
	HANDLE h;
	if (!mp4 || !mp4[0]) return;
	fn = strrchr(mp4, '\\');
	if (!fn) fn = strrchr(mp4, '/');
	fn = fn ? fn + 1 : mp4;
	snprintf(stem, sizeof stem, "%s", fn);
	q = strstr(stem, "_q");
	if (q) *q = 0;
	if (!stem[0]) return;
	snprintf(p, sizeof p, "%s\\%s.sublist", cache_dir(), stem); DeleteFileA(p);
	snprintf(p, sizeof p, "%s\\%s.subsel", cache_dir(), stem); DeleteFileA(p);
	snprintf(p, sizeof p, "%s\\%s.sub.*", cache_dir(), stem);
	h = FindFirstFileA(p, &fd);
	if (h != INVALID_HANDLE_VALUE) {
		do {
			snprintf(full, sizeof full, "%s\\%s", cache_dir(), fd.cFileName);
			DeleteFileA(full);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
}
static void ply_subs(double sec)
{
	if (g_dm_show) dm_draw(sec);
	sub_draw(sec);
}

/* ---------------- DirectShow backend: prefer third-party decoders (K-Lite / LAV) ----------------
   Uses a SampleGrabber on the video pin (NV12 preferred, RGB32 fallback) so the existing
   single-window framebuffer overlay still works. If no usable DirectShow graph can be built
   (decoder missing, connect fails, etc.) the caller silently falls back to Media Foundation. */
static const CLSID CLSID_DsGrabber = {0xc1f400a0,0x3f08,0x11d3,{0x9f,0x0b,0x00,0x60,0x08,0x03,0x9e,0x37}};
static const CLSID CLSID_DsNullRenderer = {0xc1f400a4,0x3f08,0x11d3,{0x9f,0x0b,0x00,0x60,0x08,0x03,0x9e,0x37}};
static const CLSID CLSID_LavSplitterSource = { 0xB98D13E7, 0x55DB, 0x4385, { 0xA3, 0x3D, 0x09, 0xFD, 0x1B, 0xA2, 0x63, 0x38 } };

typedef struct {
	IGraphBuilder *gb;
	IMediaControl *mc;
	IMediaSeeking *ms;
	IMediaEvent *me;
	IBaseFilter *src, *grab, *nullr, *asrc;
	IMediaSeeking *ams;
	ISampleGrabber *sg;
	ISampleGrabberCB cb;
	HANDLE ev_ready, ev_free;
	volatile int abort;
	int valid, nv12, vw, vh, rgb_bottomup;
	LONGLONG dur;
	BYTE *buf;
	DWORD cap, len;
	LONGLONG ts;
	int eof;
} DsState;
static DsState g_ds;
static int g_ds_live_audio;
static int g_ds_own_audio;   /* graph renders audio itself (live / streamed VOD) */
static IBasicAudio *g_ds_basic_audio;
static int g_ds_audio_ok;
static wchar_t g_ds_aurl[512];   /* separate DASH audio URL (through localhost proxy) */
static int g_ds_vol_have;
static long g_ds_orig_vol;
static char g_ds_diag[420];
static void ds_set_audio_mute(int mute)
{
	if (!g_ds_basic_audio) return;
	if (!g_ds_vol_have) { if (SUCCEEDED(g_ds_basic_audio->lpVtbl->get_Volume(g_ds_basic_audio, &g_ds_orig_vol))) g_ds_vol_have = 1; else g_ds_orig_vol = 0; }
	g_ds_basic_audio->lpVtbl->put_Volume(g_ds_basic_audio, mute ? -10000 : g_ds_orig_vol);
}
static void ds_diag(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(g_ds_diag, sizeof g_ds_diag, fmt, ap);
	va_end(ap);
}

static HRESULT STDMETHODCALLTYPE ds_cb_qi(ISampleGrabberCB *This, REFIID riid, void **ppv)
{
	(void)This;
	if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_ISampleGrabberCB)) { *ppv = This; return S_OK; }
	*ppv = NULL; return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE ds_cb_addref(ISampleGrabberCB *This) { (void)This; return 2; }
static ULONG STDMETHODCALLTYPE ds_cb_release(ISampleGrabberCB *This) { (void)This; return 1; }
static HRESULT STDMETHODCALLTYPE ds_cb_sample(ISampleGrabberCB *This, double t, IMediaSample *smp) { (void)This; (void)t; (void)smp; return S_OK; }
static HRESULT STDMETHODCALLTYPE ds_cb_buffer(ISampleGrabberCB *This, double t, BYTE *pb, LONG cb)
{
	(void)This;
	if (!g_ds.valid || g_ds.abort) return S_OK;
	/* block until the UI thread has finished consuming the previous frame */
	WaitForSingleObject(g_ds.ev_free, INFINITE);
	if (g_ds.abort) return S_OK;
	ResetEvent(g_ds.ev_free);
	ResetEvent(g_ds.ev_ready);
	if ((DWORD)cb > g_ds.cap) {
		BYTE *nb = (BYTE *)realloc(g_ds.buf, (size_t)cb);
		if (!nb) { SetEvent(g_ds.ev_free); return S_OK; }
		g_ds.buf = nb; g_ds.cap = (DWORD)cb;
	}
	if (pb && cb > 0) memcpy(g_ds.buf, pb, (size_t)cb);
	g_ds.len = (DWORD)cb;
	g_ds.ts = (LONGLONG)(t + 0.5);
	SetEvent(g_ds.ev_ready);
	return S_OK;
}
static ISampleGrabberCBVtbl g_ds_cb_vtbl = { ds_cb_qi, ds_cb_addref, ds_cb_release, ds_cb_sample, ds_cb_buffer };

static void ds_free_mt(AM_MEDIA_TYPE *mt)
{
	if (mt->cbFormat && mt->pbFormat) CoTaskMemFree(mt->pbFormat);
	if (mt->pUnk) mt->pUnk->lpVtbl->Release(mt->pUnk);
	ZeroMemory(mt, sizeof *mt);
}
static int ds_mt_dims(const AM_MEDIA_TYPE *mt, int *w, int *h)
{
	*w = 0; *h = 0;
	if (!mt->pbFormat) return -1;
	if (IsEqualGUID(&mt->formattype, &FORMAT_VideoInfo) && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) {
		const VIDEOINFOHEADER *v = (const VIDEOINFOHEADER *)mt->pbFormat;
		*w = v->bmiHeader.biWidth; *h = v->bmiHeader.biHeight < 0 ? -v->bmiHeader.biHeight : v->bmiHeader.biHeight;
	} else if (IsEqualGUID(&mt->formattype, &FORMAT_VideoInfo2) && mt->cbFormat >= sizeof(VIDEOINFOHEADER2)) {
		const VIDEOINFOHEADER2 *v = (const VIDEOINFOHEADER2 *)mt->pbFormat;
		*w = v->bmiHeader.biWidth; *h = v->bmiHeader.biHeight < 0 ? -v->bmiHeader.biHeight : v->bmiHeader.biHeight;
	} else return -1;
	return (*w > 0 && *h > 0) ? 0 : -1;
}
static IPin *ds_first_pin(IBaseFilter *f, PIN_DIRECTION dir, int want_video)
{
	IEnumPins *en = NULL; IPin *pin = NULL, *hit = NULL; ULONG got = 0;
	if (FAILED(f->lpVtbl->EnumPins(f, &en)) || !en) return NULL;
	while (en->lpVtbl->Next(en, 1, &pin, &got) == S_OK && got) {
		PIN_INFO pi;
		if (SUCCEEDED(pin->lpVtbl->QueryPinInfo(pin, &pi)) && pi.pFilter) pi.pFilter->lpVtbl->Release(pi.pFilter);
		if (pi.dir == dir) {
			int ok = 1;
			if (want_video) {
				IEnumMediaTypes *em = NULL; ok = 0;
				if (SUCCEEDED(pin->lpVtbl->EnumMediaTypes(pin, &em)) && em) {
					AM_MEDIA_TYPE *mt = NULL; ULONG n = 0;
					while (em->lpVtbl->Next(em, 1, &mt, &n) == S_OK && n) {
						if (IsEqualGUID(&mt->majortype, &MEDIATYPE_Video)) ok = 1;
						ds_free_mt(mt); CoTaskMemFree(mt); mt = NULL;
						if (ok) break;
					}
					em->lpVtbl->Release(em);
				}
			}
			if (ok) { hit = pin; break; }
		}
		pin->lpVtbl->Release(pin);
	}
	en->lpVtbl->Release(en);
	return hit;
}
static void ds_cleanup(void)
{
	int had = g_ds.valid || g_ds.gb || g_ds.mc;
	g_ds.abort = 1;
	if (g_ds.ev_free) SetEvent(g_ds.ev_free);
	if (g_ds.mc) { if (had) g_ds.mc->lpVtbl->Stop(g_ds.mc); }
	if (g_ds.sg) { g_ds.sg->lpVtbl->SetCallback(g_ds.sg, NULL, 0); g_ds.sg->lpVtbl->Release(g_ds.sg); }
	if (g_ds.ms) g_ds.ms->lpVtbl->Release(g_ds.ms);
	if (g_ds.me) g_ds.me->lpVtbl->Release(g_ds.me);
	if (g_ds.mc) g_ds.mc->lpVtbl->Release(g_ds.mc);
	if (g_ds.nullr) g_ds.nullr->lpVtbl->Release(g_ds.nullr);
	if (g_ds.grab) g_ds.grab->lpVtbl->Release(g_ds.grab);
	if (g_ds.ams) g_ds.ams->lpVtbl->Release(g_ds.ams);
	if (g_ds.asrc) { if (g_ds.gb) g_ds.gb->lpVtbl->RemoveFilter(g_ds.gb, g_ds.asrc); g_ds.asrc->lpVtbl->Release(g_ds.asrc); }
	if (g_ds.src) g_ds.src->lpVtbl->Release(g_ds.src);
	if (g_ds.gb) g_ds.gb->lpVtbl->Release(g_ds.gb);
	if (g_ds.ev_ready) CloseHandle(g_ds.ev_ready);
	if (g_ds.ev_free) CloseHandle(g_ds.ev_free);
	if (g_ds.buf) free(g_ds.buf);
	ZeroMemory(&g_ds, sizeof g_ds);
}
static IPin *ds_first_audio_pin(IBaseFilter *f)
{
	IEnumPins *en = NULL; IPin *pin = NULL, *hit = NULL; ULONG got = 0;
	if (!f || FAILED(f->lpVtbl->EnumPins(f, &en)) || !en) return NULL;
	while (en->lpVtbl->Next(en, 1, &pin, &got) == S_OK && got) {
		PIN_INFO pi;
		if (SUCCEEDED(pin->lpVtbl->QueryPinInfo(pin, &pi)) && pi.pFilter) pi.pFilter->lpVtbl->Release(pi.pFilter);
		if (pi.dir == PINDIR_OUTPUT) {
			IEnumMediaTypes *em = NULL;
			if (SUCCEEDED(pin->lpVtbl->EnumMediaTypes(pin, &em)) && em) {
				AM_MEDIA_TYPE *mt = NULL; ULONG n = 0;
				while (em->lpVtbl->Next(em, 1, &mt, &n) == S_OK && n) {
					if (IsEqualGUID(&mt->majortype, &MEDIATYPE_Audio)) got = 999;
					ds_free_mt(mt); CoTaskMemFree(mt); mt = NULL;
					if (got == 999) break;
				}
				em->lpVtbl->Release(em);
			}
			if (got == 999) { hit = pin; break; }
		}
		pin->lpVtbl->Release(pin);
	}
	en->lpVtbl->Release(en);
	return hit;
}

static int ds_pin_name_has(IPin *pin, const wchar_t *kw)
{
	PIN_INFO pi;
	wchar_t low[128]; int i;
	if (!pin || FAILED(pin->lpVtbl->QueryPinInfo(pin, &pi))) return 0;
	if (pi.pFilter) pi.pFilter->lpVtbl->Release(pi.pFilter);
	for (i = 0; i < 127 && pi.achName[i]; i++) low[i] = (pi.achName[i] >= 'A' && pi.achName[i] <= 'Z') ? (wchar_t)(pi.achName[i] + 32) : pi.achName[i];
	low[i] = 0;
	return wcsstr(low, kw) ? 1 : 0;
}

static IPin *ds_pick_out_by_name(IBaseFilter *f, const wchar_t *kw)
{
	IEnumPins *en = NULL; IPin *pin = NULL, *hit = NULL; ULONG got = 0;
	if (!f || FAILED(f->lpVtbl->EnumPins(f, &en)) || !en) return NULL;
	while (en->lpVtbl->Next(en, 1, &pin, &got) == S_OK && got) {
		PIN_INFO pi;
		if (SUCCEEDED(pin->lpVtbl->QueryPinInfo(pin, &pi)) && pi.pFilter) pi.pFilter->lpVtbl->Release(pi.pFilter);
		if (pi.dir == PINDIR_OUTPUT && ds_pin_name_has(pin, kw)) { hit = pin; break; }
		pin->lpVtbl->Release(pin); pin = NULL;
	}
	en->lpVtbl->Release(en);
	return hit;
}

/* render every LAV source output pin except the connected video pin */
static int ds_render_live_audio(IPin *vpin)
{
	IEnumPins *en = NULL; IPin *pin = NULL; ULONG got = 0;
	int done = 0;
	if (!g_ds.src || !g_ds.gb) return 0;
	if (FAILED(g_ds.src->lpVtbl->EnumPins(g_ds.src, &en)) || !en) return 0;
	/* first pass: pin literally named audio */
	while (en->lpVtbl->Next(en, 1, &pin, &got) == S_OK && got) {
		PIN_INFO pi;
		if (SUCCEEDED(pin->lpVtbl->QueryPinInfo(pin, &pi)) && pi.pFilter) pi.pFilter->lpVtbl->Release(pi.pFilter);
		if (pi.dir == PINDIR_OUTPUT && pin != vpin && ds_pin_name_has(pin, L"audio")) {
			if (SUCCEEDED(g_ds.gb->lpVtbl->Render(g_ds.gb, pin))) done = 1;
		}
		pin->lpVtbl->Release(pin); pin = NULL;
		if (done) break;
	}
	en->lpVtbl->Release(en);
	if (done) return 1;
	/* second pass: any other output pin that will render */
	en = NULL;
	if (FAILED(g_ds.src->lpVtbl->EnumPins(g_ds.src, &en)) || !en) return 0;
	while (en->lpVtbl->Next(en, 1, &pin, &got) == S_OK && got) {
		PIN_INFO pi;
		if (SUCCEEDED(pin->lpVtbl->QueryPinInfo(pin, &pi)) && pi.pFilter) pi.pFilter->lpVtbl->Release(pi.pFilter);
		if (pi.dir == PINDIR_OUTPUT && pin != vpin && !ds_pin_name_has(pin, L"video")) {
			if (SUCCEEDED(g_ds.gb->lpVtbl->Render(g_ds.gb, pin))) done = 1;
		}
		pin->lpVtbl->Release(pin); pin = NULL;
		if (done) break;
	}
	en->lpVtbl->Release(en);
	return done ? 1 : 0;
}

static int ds_open_extra_audio(void)
{
	IBaseFilter *af = NULL;
	IFileSourceFilter *fsf = NULL;
	IPin *apin = NULL;
	HRESULT hr;
	if (!g_ds.gb || !g_ds_aurl[0]) return 0;
	hr = CoCreateInstance(&CLSID_LavSplitterSource, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (void **)&af);
	if (FAILED(hr) || !af) return 0;
	if (FAILED(g_ds.gb->lpVtbl->AddFilter(g_ds.gb, af, L"lavasrc"))) { af->lpVtbl->Release(af); return 0; }
	if (FAILED(af->lpVtbl->QueryInterface(af, &IID_IFileSourceFilter, (void **)&fsf)) || !fsf) { goto fail; }
	hr = fsf->lpVtbl->Load(fsf, g_ds_aurl, NULL);
	fsf->lpVtbl->Release(fsf); fsf = NULL;
	if (FAILED(hr)) goto fail;
	apin = ds_pick_out_by_name(af, L"audio");
	if (!apin) {
		IEnumPins *ae = NULL; ULONG ag = 0;
		if (SUCCEEDED(af->lpVtbl->EnumPins(af, &ae)) && ae) {
			while (ae->lpVtbl->Next(ae, 1, &apin, &ag) == S_OK && ag) {
				PIN_INFO api;
				int outpin = 0;
				if (SUCCEEDED(apin->lpVtbl->QueryPinInfo(apin, &api))) {
					outpin = (api.dir == PINDIR_OUTPUT);
					if (api.pFilter) api.pFilter->lpVtbl->Release(api.pFilter);
				}
				if (outpin) break;
				apin->lpVtbl->Release(apin); apin = NULL;
			}
			ae->lpVtbl->Release(ae);
		}
	}
	if (!apin) goto fail;
	hr = g_ds.gb->lpVtbl->Render(g_ds.gb, apin);
	apin->lpVtbl->Release(apin); apin = NULL;
	if (FAILED(hr)) goto fail;
	if (SUCCEEDED(af->lpVtbl->QueryInterface(af, &IID_IMediaSeeking, (void **)&g_ds.ams)) && g_ds.ams) {
		/* optional: helps seek sync with the second source */
	}
	g_ds.asrc = af;
	return 1;
fail:
	if (apin) apin->lpVtbl->Release(apin);
	if (fsf) fsf->lpVtbl->Release(fsf);
	g_ds.gb->lpVtbl->RemoveFilter(g_ds.gb, af);
	af->lpVtbl->Release(af);
	return 0;
}

static int ds_try_open_sub(const wchar_t *wpath, int nv12)
{
	HRESULT hr;
	IPin *vp = NULL, *gin = NULL, *gout = NULL, *nin = NULL;
	AM_MEDIA_TYPE mtc;

	ZeroMemory(&g_ds, sizeof g_ds);
	g_ds_audio_ok = 0;
	g_ds_diag[0] = 0;
	g_ds.nv12 = nv12;
	g_ds.ev_ready = CreateEvent(NULL, TRUE, FALSE, NULL);
	g_ds.ev_free = CreateEvent(NULL, TRUE, TRUE, NULL); /* buffer starts free */
	if (!g_ds.ev_ready || !g_ds.ev_free) { ds_diag("event create fail"); goto fail; }
	g_ds.cb.lpVtbl = &g_ds_cb_vtbl;

	hr = CoCreateInstance(&CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, &IID_IGraphBuilder, (void **)&g_ds.gb);
	if (FAILED(hr) || !g_ds.gb) { ds_diag("filter graph create hr=0x%08lX", (unsigned long)hr); goto fail; }
	hr = g_ds.gb->lpVtbl->QueryInterface(g_ds.gb, &IID_IMediaControl, (void **)&g_ds.mc);
	if (FAILED(hr) || !g_ds.mc) { ds_diag("IMediaControl hr=0x%08lX", (unsigned long)hr); goto fail; }
	hr = g_ds.gb->lpVtbl->QueryInterface(g_ds.gb, &IID_IMediaSeeking, (void **)&g_ds.ms);
	if (FAILED(hr) || !g_ds.ms) { ds_diag("IMediaSeeking hr=0x%08lX", (unsigned long)hr); goto fail; }
	(void)g_ds.gb->lpVtbl->QueryInterface(g_ds.gb, &IID_IMediaEvent, (void **)&g_ds.me);

	if (g_ds_live_audio || g_ds_own_audio) {
		/* net streams: explicitly open through LAV Splitter Source, it handles
		   http-flv / hls URLs directly; fall back to the generic source filter */
		IBaseFilter *lf = NULL;
		hr = CoCreateInstance(&CLSID_LavSplitterSource, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (void **)&lf);
		if (FAILED(hr) || !lf) {
			ds_diag("LAV Splitter Source not registered: CoCreate hr=0x%08lX", (unsigned long)hr);
		} else {
			HRESULT ah = g_ds.gb->lpVtbl->AddFilter(g_ds.gb, lf, L"lavsrc");
			if (FAILED(ah)) {
				ds_diag("LAV AddFilter hr=0x%08lX", (unsigned long)ah);
			} else {
				IFileSourceFilter *fsf = NULL;
				HRESULT qh = lf->lpVtbl->QueryInterface(lf, &IID_IFileSourceFilter, (void **)&fsf);
				if (SUCCEEDED(qh) && fsf) {
					HRESULT lh = fsf->lpVtbl->Load(fsf, wpath, NULL);
					fsf->lpVtbl->Release(fsf);
					if (SUCCEEDED(lh)) { g_ds.src = lf; lf = NULL; }
					else ds_diag("LAV Load hr=0x%08lX", (unsigned long)lh);
				} else ds_diag("LAV IFileSourceFilter hr=0x%08lX", (unsigned long)qh);
			}
			if (lf) { g_ds.gb->lpVtbl->RemoveFilter(g_ds.gb, lf); lf->lpVtbl->Release(lf); }
		}
	}
	if (!g_ds.src) {
		HRESULT sh = g_ds.gb->lpVtbl->AddSourceFilter(g_ds.gb, wpath, L"src", &g_ds.src);
		if (FAILED(sh) || !g_ds.src) {
			if (!g_ds_diag[0]) ds_diag("AddSourceFilter hr=0x%08lX", (unsigned long)sh);
			else { size_t dl = strlen(g_ds_diag); snprintf(g_ds_diag + dl, sizeof g_ds_diag - dl, " | fallback AddSourceFilter hr=0x%08lX", (unsigned long)sh); }
			goto fail;
		}
	}
	hr = CoCreateInstance(&CLSID_DsGrabber, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (void **)&g_ds.grab);
	if (FAILED(hr) || !g_ds.grab) { ds_diag("SampleGrabber create hr=0x%08lX", (unsigned long)hr); goto fail; }
	hr = g_ds.grab->lpVtbl->QueryInterface(g_ds.grab, &IID_ISampleGrabber, (void **)&g_ds.sg);
	if (FAILED(hr) || !g_ds.sg) { ds_diag("ISampleGrabber hr=0x%08lX", (unsigned long)hr); goto fail; }
	{
		AM_MEDIA_TYPE mt; VIDEOINFOHEADER vih;
		ZeroMemory(&mt, sizeof mt); ZeroMemory(&vih, sizeof vih);
		vih.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		vih.bmiHeader.biPlanes = 1;
		vih.bmiHeader.biBitCount = nv12 ? 12 : 32;
		vih.bmiHeader.biCompression = nv12 ? 0x3231564e : BI_RGB;
		mt.majortype = MEDIATYPE_Video;
		mt.subtype = nv12 ? MEDIASUBTYPE_NV12 : MEDIASUBTYPE_RGB32;
		mt.bFixedSizeSamples = TRUE;
		mt.bTemporalCompression = FALSE;
		mt.formattype = FORMAT_VideoInfo;
		mt.cbFormat = sizeof(VIDEOINFOHEADER);
		mt.pbFormat = (BYTE *)&vih;
		if (FAILED(g_ds.sg->lpVtbl->SetMediaType(g_ds.sg, &mt))) goto fail;
	}
	g_ds.sg->lpVtbl->SetOneShot(g_ds.sg, FALSE);
	g_ds.sg->lpVtbl->SetBufferSamples(g_ds.sg, FALSE);
	if (FAILED(g_ds.gb->lpVtbl->AddFilter(g_ds.gb, g_ds.grab, L"grab"))) goto fail;
	hr = CoCreateInstance(&CLSID_DsNullRenderer, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (void **)&g_ds.nullr);
	if (FAILED(hr) || !g_ds.nullr) { ds_diag("NullRenderer create hr=0x%08lX", (unsigned long)hr); goto fail; }
	hr = g_ds.gb->lpVtbl->AddFilter(g_ds.gb, g_ds.nullr, L"null");
	if (FAILED(hr)) { ds_diag("NullRenderer AddFilter hr=0x%08lX", (unsigned long)hr); goto fail; }

	if (g_ds_live_audio || g_ds_own_audio) {
		vp = ds_pick_out_by_name(g_ds.src, L"video");
		if (!vp) vp = ds_first_pin(g_ds.src, PINDIR_OUTPUT, 1);
		if (!vp) {
			/* LAV live pins often do not enumerate media types before connecting */
			IEnumPins *de = NULL; ULONG dg = 0;
			if (SUCCEEDED(g_ds.src->lpVtbl->EnumPins(g_ds.src, &de)) && de) {
				IPin *dp = NULL;
				while (de->lpVtbl->Next(de, 1, &dp, &dg) == S_OK && dg) {
					if (!ds_pin_name_has(dp, L"audio")) { vp = dp; break; }
					dp->lpVtbl->Release(dp); dp = NULL;
				}
				de->lpVtbl->Release(de);
			}
		}
	} else vp = ds_first_pin(g_ds.src, PINDIR_OUTPUT, 1);
	gin = ds_first_pin(g_ds.grab, PINDIR_INPUT, 0);
	gout = ds_first_pin(g_ds.grab, PINDIR_OUTPUT, 0);
	nin = ds_first_pin(g_ds.nullr, PINDIR_INPUT, 0);
	if (!vp) { ds_diag("source video pin not found"); goto fail; }
	if (!gin || !gout || !nin) { ds_diag("grabber/null pin missing"); goto fail; }
	hr = g_ds.gb->lpVtbl->Connect(g_ds.gb, vp, gin);
	if (FAILED(hr)) { ds_diag("Connect video hr=0x%08lX", (unsigned long)hr); goto fail; }
	hr = g_ds.gb->lpVtbl->Connect(g_ds.gb, gout, nin);
	if (FAILED(hr)) { hr = g_ds.gb->lpVtbl->ConnectDirect(g_ds.gb, gout, nin, NULL); if (FAILED(hr)) { ds_diag("Connect grabber->null hr=0x%08lX", (unsigned long)hr); goto fail; } }
	if (g_ds_live_audio || g_ds_own_audio) {
		/* net mode: also render the audio pin so sound comes from the graph;
		   DASH fallback is video-only, so attach the separate audio URL as a
		   second LAV source into the same graph */
		g_ds_audio_ok = ds_render_live_audio(vp);
		if (!g_ds_audio_ok && g_ds_own_audio && g_ds_aurl[0]) g_ds_audio_ok = ds_open_extra_audio();
	}
	ZeroMemory(&mtc, sizeof mtc);
	if (SUCCEEDED(g_ds.sg->lpVtbl->GetConnectedMediaType(g_ds.sg, &mtc))) {
		ds_mt_dims(&mtc, &g_ds.vw, &g_ds.vh);
		if (mtc.pbFormat && IsEqualGUID(&mtc.formattype, &FORMAT_VideoInfo) && mtc.cbFormat >= sizeof(VIDEOINFOHEADER)) {
			const VIDEOINFOHEADER *vv = (const VIDEOINFOHEADER *)mtc.pbFormat;
			g_ds.rgb_bottomup = (vv->bmiHeader.biHeight > 0);
		} else if (mtc.pbFormat && IsEqualGUID(&mtc.formattype, &FORMAT_VideoInfo2) && mtc.cbFormat >= sizeof(VIDEOINFOHEADER2)) {
			const VIDEOINFOHEADER2 *vv = (const VIDEOINFOHEADER2 *)mtc.pbFormat;
			g_ds.rgb_bottomup = (vv->bmiHeader.biHeight > 0);
		}
		ds_free_mt(&mtc);
	}
	if (g_ds.vw <= 0 || g_ds.vh <= 0) {
		/* fall back to dimensions from the source pin's negotiated type */
		AM_MEDIA_TYPE smt;
		ZeroMemory(&smt, sizeof smt);
		if (SUCCEEDED(vp->lpVtbl->ConnectionMediaType(vp, &smt))) { ds_mt_dims(&smt, &g_ds.vw, &g_ds.vh); ds_free_mt(&smt); }
	}
	if (g_ds.vw <= 0 || g_ds.vh <= 0) { ds_diag("video dimensions unresolved (vw=%d vh=%d)", g_ds.vw, g_ds.vh); goto fail; }
	if (g_ds.ms) { LONGLONG d = 0; if (SUCCEEDED(g_ds.ms->lpVtbl->GetDuration(g_ds.ms, &d))) g_ds.dur = d; }
	g_ds.sg->lpVtbl->SetCallback(g_ds.sg, &g_ds.cb, 1);
	vp->lpVtbl->Release(vp); gin->lpVtbl->Release(gin); gout->lpVtbl->Release(gout); nin->lpVtbl->Release(nin);
	g_ds.valid = 1;
	return 0;
fail:
	if (vp) vp->lpVtbl->Release(vp);
	if (gin) gin->lpVtbl->Release(gin);
	if (gout) gout->lpVtbl->Release(gout);
	if (nin) nin->lpVtbl->Release(nin);
	ds_cleanup();
	return -1;
}
static int ds_ext_available(void)
{
	/* Only take the DirectShow route when a third-party decoder pack is actually
	   installed (K-Lite installs LAV Video Decoder here, others: ffdshow/FFmpeg/CoreAVC).
	   Otherwise stay on Media Foundation as before. */
	ICreateDevEnum *de = NULL;
	IEnumMoniker *en = NULL;
	int found = 0;
	{
		/* LAV Video Decoder CLSID (installed by K-Lite): fast path even if the
		   friendly display name is localised or numeric in the enumerator */
		HKEY hk;
		if (RegOpenKeyExA(HKEY_CLASSES_ROOT, "CLSID\\{EE30215D-164F-4A92-A4EB-9D4C13390F9F}", 0, KEY_READ, &hk) == ERROR_SUCCESS) { RegCloseKey(hk); return 1; }
	}
	if (FAILED(CoCreateInstance(&CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, &IID_ICreateDevEnum, (void **)&de)) || !de) return 0;
	if (FAILED(de->lpVtbl->CreateClassEnumerator(de, &CLSID_VideoCompressorCategory, &en, 0)) || !en) { de->lpVtbl->Release(de); return 0; }
	{
		IMoniker *mk = NULL; ULONG got = 0;
		while (en->lpVtbl->Next(en, 1, &mk, &got) == S_OK && got) {
			LPOLESTR name = NULL;
			if (SUCCEEDED(mk->lpVtbl->GetDisplayName(mk, NULL, NULL, &name)) && name) {
				wchar_t low[256]; int i;
				for (i = 0; i < 255 && name[i]; i++) low[i] = (name[i] >= 'A' && name[i] <= 'Z') ? (wchar_t)(name[i] + 32) : name[i];
				low[i] = 0;
				if (wcsstr(low, L"lav") || wcsstr(low, L"ffdshow") || wcsstr(low, L"k-lite") || wcsstr(low, L"ffmpeg") || wcsstr(low, L"coreavc")) found = 1;
				CoTaskMemFree(name);
			}
			mk->lpVtbl->Release(mk); mk = NULL;
			if (found) break;
		}
	}
	en->lpVtbl->Release(en);
	de->lpVtbl->Release(de);
	return found;
}
static int ds_open(const wchar_t *wpath)
{
	const char *force = getenv("DMSBILI_DS");
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	if (force && force[0] == '0') return -1;   /* DMSBILI_DS=0 forces the MF path */
	if (!force && !g_ds_live_audio && !g_ds_own_audio && !ds_ext_available()) return -1;
	/* try native decoder NV12 first, then RGB32 */
	if (ds_try_open_sub(wpath, 1) == 0) return 0;
	if (ds_try_open_sub(wpath, 0) == 0) return 0;
	return -1;
}
static int ds_poll_eof(void)
{
	long ev; LONG_PTR p1, p2;
	if (!g_ds.me) return 0;
	while (g_ds.me->lpVtbl->GetEvent(g_ds.me, &ev, &p1, &p2, 0) == S_OK) {
		if (ev == EC_COMPLETE) g_ds.eof = 1;
	}
	return g_ds.eof;
}
static void ds_seek(LONGLONG pos)
{
	if (!g_ds.valid) return;
	g_ds.abort = 1;
	if (g_ds.ev_free) SetEvent(g_ds.ev_free);
	if (g_ds.mc) g_ds.mc->lpVtbl->Stop(g_ds.mc);
	if (g_ds.ev_ready) ResetEvent(g_ds.ev_ready);
	if (g_ds.ev_free) SetEvent(g_ds.ev_free);
	g_ds.len = 0; g_ds.ts = 0; g_ds.eof = 0; g_ds.abort = 0;
	if (g_ds.ms) {
		LONGLONG p = pos;
		g_ds.ms->lpVtbl->SetPositions(g_ds.ms, &p, AM_SEEKING_AbsolutePositioning, NULL, AM_SEEKING_NoPositioning);
	}
	if (g_ds.ams) {
		LONGLONG p = pos;
		g_ds.ams->lpVtbl->SetPositions(g_ds.ams, &p, AM_SEEKING_AbsolutePositioning, NULL, AM_SEEKING_NoPositioning);
	}
	if (g_ds.mc) g_ds.mc->lpVtbl->Run(g_ds.mc);
}

#ifdef PLAT_WIN
static void progress_track(LONGLONG cur, LONGLONG dur)
{
	long long sec = (long long)(cur / 10000000LL);
	long long dm;
	if (sec < 3) return;
	if (sec - g_prog_last_write_sec < 5) return;
	g_prog_last_write_sec = sec;
	if (!g_cur_bvid[0] || g_cur_cid <= 0) return;
	dm = dur > 0 ? (long long)(dur / 10000LL) : 0;
	if (dm > 0 && sec * 1000LL >= dm - 10000LL) return;
	progress_set(g_cur_bvid, g_cur_cid, sec * 1000LL, dm);
}

static void progress_finish(LONGLONG cur, LONGLONG dur)
{
	long long pm = (long long)(cur / 10000LL);
	long long dm = dur > 0 ? (long long)(dur / 10000LL) : 0;
	if (!g_cur_bvid[0] || g_cur_cid <= 0 || pm < 3000) return;
	if (dm > 0 && pm >= dm - 10000LL) { progress_del(g_cur_bvid, g_cur_cid); return; }
	if (dm > 0 && pm > dm) pm = dm;
	progress_set(g_cur_bvid, g_cur_cid, pm, dm);
}
#endif

static int win_ds_play(const wchar_t *wpath, const wchar_t *waudio)
{
	PlyUi u; MSG msg;
	ULONGLONG t0; LONGLONG base = -1; ULONGLONG due = 0;
	unsigned char *basef; size_t fsz = (size_t)FBW * FBH * 4;
	int rc = 0, was_paused = 0;
	long long resume_ms;

	g_win_stop = 0; g_ply_dn = g_ply_up = g_ply_mv = 0; g_pause_req = 0; g_seek_rel = 0;
	resume_ms = g_resume_ms; g_resume_ms = 0;
	g_prog_last_write_sec = 0;
	memset(&u, 0, sizeof u);
	u.dur = g_ds.dur;
	basef = (unsigned char *)malloc(fsz);
	if (!basef) { ds_cleanup(); return -1; }
	g_mf_nv12 = g_ds.nv12;
	if (!g_ds_own_audio || !g_ds_audio_ok) aud_start((waudio && waudio[0]) ? waudio : wpath);
	{
		IBasicAudio *ba = NULL;
		if (g_ds_own_audio && g_ds_audio_ok && g_ds.gb && SUCCEEDED(g_ds.gb->lpVtbl->QueryInterface(g_ds.gb, &IID_IBasicAudio, (void **)&ba)) && ba) {
			g_ds_vol_have = 0;
			if (SUCCEEDED(ba->lpVtbl->get_Volume(ba, &g_ds_orig_vol))) g_ds_vol_have = 1; else g_ds_orig_vol = 0;
			ds_set_audio_mute(g_speed > 1.05);
		}
		if (ba) { g_ds_basic_audio = ba; }
	}
	if (resume_ms > 3000 && (g_ds.dur <= 0 || resume_ms * 10000LL < g_ds.dur - 10000000LL)) {
		LONGLONG sp = (LONGLONG)resume_ms * 10000LL;
		ds_seek(sp);
		u.cur = sp; g_ply_cur_ms = resume_ms;
		g_aud_seek_pos = sp; g_aud_seek_flag = 1; g_aud_clock_ok = 0; g_aud_clock_eof = 0;
	} else if (g_ds.mc) g_ds.mc->lpVtbl->Run(g_ds.mc);
	t0 = GetTickCount64();

	for (;;) {
		int dirty;
		DWORD wr;

		while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
			if (msg.message == WM_QUIT) g_quit = 1;
			TranslateMessage(&msg);
			DispatchMessageA(&msg);
		}
		if (g_quit || g_win_stop) break;
		dirty = ply_events(&u);
		if (u.want_stop) break;
		if (u.seek_set) {
			ds_seek(u.seek_to);
			u.cur = u.seek_to; base = -1; t0 = GetTickCount64();
			g_aud_seek_pos = u.seek_to; g_aud_seek_flag = 1; g_aud_clock_ok = 0; g_aud_clock_eof = 0;
			u.seek_set = 0; dirty = 1;
		}
		if (u.speed_changed) {
			u.speed_changed = 0; base = -1; t0 = GetTickCount64(); dirty = 1;
			if (g_ds_basic_audio) ds_set_audio_mute(g_speed > 1.05);
		}
		if (u.paused) {
			was_paused = 1;
			if (g_ds_basic_audio) ds_set_audio_mute(1);
			if (u.overlay && basef && u.base_ok) { memcpy(FB, basef, fsz); ply_subs((double)u.cur / 10000000.0); ply_overlay(&u); bak_present(); }
			Sleep(15);
			continue;
		}
		if (was_paused) {
			was_paused = 0; base = -1; t0 = GetTickCount64();
			if (g_ds_basic_audio) ds_set_audio_mute(g_speed > 1.05);
		}

		/* wait for the next decoded frame, keeping UI/messages alive */
		while (WaitForSingleObject(g_ds.ev_ready, 3) != WAIT_OBJECT_0) {
			if (g_quit || g_win_stop) break;
			while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
				if (msg.message == WM_QUIT) g_quit = 1;
				TranslateMessage(&msg); DispatchMessageA(&msg);
			}
			dirty = ply_events(&u);
			if (u.want_stop) break;
			if (u.seek_set || u.speed_changed) break;
			if (dirty && basef && u.base_ok) { memcpy(FB, basef, fsz); ply_subs((double)u.cur / 10000000.0); if (u.overlay || u.dragging) ply_overlay(&u); bak_present(); dirty = 0; }
			if (ds_poll_eof() && WaitForSingleObject(g_ds.ev_ready, 0) != WAIT_OBJECT_0) { rc = 0; goto done; }
		}
		if (g_quit || g_win_stop || u.want_stop) break;
		if (u.seek_set || u.speed_changed) continue;
		if (WaitForSingleObject(g_ds.ev_ready, 0) != WAIT_OBJECT_0) continue;
		{
			LONGLONG ts = g_ds.ts;
			if (ts > 0) { u.cur = ts; g_ply_cur_ms = (long long)(ts / 10000LL); progress_track(u.cur, u.dur); }
			if (base < 0) base = ts;
			for (;;) {
				int keep;
				if (aud_clock_sync_on()) {
					keep = (ts > 0 && (ts / 10000LL) > (long long)g_aud_clock_ms + 2);
				} else {
					due = t0 + (ULONGLONG)((double)(ts - base) / (10000.0 * g_speed));
					if (due > GetTickCount64() + 500) due = GetTickCount64() + 500;
					keep = (GetTickCount64() < due);
				}
				if (!keep || g_quit || g_win_stop) break;
				while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
					if (msg.message == WM_QUIT) g_quit = 1;
					TranslateMessage(&msg); DispatchMessageA(&msg);
				}
				dirty = ply_events(&u);
				if (u.want_stop || u.paused) break;
				if (u.seek_set || u.speed_changed) break;
				if (dirty && basef && u.base_ok) { memcpy(FB, basef, fsz); ply_subs((double)u.cur / 10000000.0); if (u.overlay || u.dragging) ply_overlay(&u); bak_present(); dirty = 0; }
				Sleep(4);
			}
			if (g_quit || g_win_stop || u.want_stop) break;
			if (u.seek_set || u.speed_changed) continue;
		}
		/* consume & display frame */
		{
			DWORD len = g_ds.len;
			int vw = g_ds.vw, vh = g_ds.vh, stride;
			if (g_ds.nv12) stride = (int)((unsigned long long)len * 2 / (3 * (unsigned long long)vh));
			else stride = (int)(len / (4 * (unsigned long long)vh)) * 4;
			if (stride <= 0) stride = g_ds.nv12 ? vw : vw * 4;
			if (!g_ds.nv12 && g_ds.rgb_bottomup) stride = -stride;
			mf_blit(g_ds.buf, len, vw, vh, stride);
			ResetEvent(g_ds.ev_ready);
			SetEvent(g_ds.ev_free);
			if (basef) { memcpy(basef, FB, fsz); u.base_ok = 1; }
			ply_subs((double)u.cur / 10000000.0);
			if (u.overlay || u.dragging) ply_overlay(&u);
			bak_present();
		}
		{
			LONGLONG ts = u.cur;
			if (g_speed > 4.0 && ts > 0 && u.dur > 0) {
				LONGLONG step = (LONGLONG)(g_speed * 0.10 * 10000000.0);
				LONGLONG nx = ts + step;
				if (nx > u.dur - 1000000LL) nx = u.dur - 1000000LL;
				if (nx > ts) { u.seek_to = nx; u.seek_set = 1; }
			}
		}
	}
done:
	progress_finish(u.cur, u.dur);
	ds_cleanup();
	if (g_ds_basic_audio) { g_ds_basic_audio->lpVtbl->Release(g_ds_basic_audio); g_ds_basic_audio = NULL; }
	g_ds_audio_ok = 0; g_ds_vol_have = 0;
	aud_stop();
	free(basef);
	if (u.want_detail) return 3;
	if (u.want_q) return 2;
	return rc;
}

/* ---------------- live playback + live danmaku ---------------- */
#define LIVE_DM_MAX 10
typedef struct { char uname[28], text[170]; unsigned long tick; } LiveDm;
static CRITICAL_SECTION g_live_cs;
static volatile LONG g_live_cs_ready;
static LiveDm g_live_dms[LIVE_DM_MAX];
static int g_live_dm_n;
static volatile LONG g_live_dm_gen;
static volatile int g_live_dm_show = 1, g_live_dm_state;   /* 0 connecting, 1 ok, 2 failed */
static HANDLE g_live_dm_th;
static void live_lock(void)
{
	if (InterlockedCompareExchange(&g_live_cs_ready, 1, 0) == 0) { InitializeCriticalSection(&g_live_cs); InterlockedExchange(&g_live_cs_ready, 2); }
	else while (g_live_cs_ready != 2) Sleep(1);
	EnterCriticalSection(&g_live_cs);
}
static void live_unlock(void) { LeaveCriticalSection(&g_live_cs); }

static void live_dm_push(const char *un, const char *tx)
{
	int i;
	if (!tx || !tx[0]) return;
	live_lock();
	{
		int j;
		for (j = g_live_dm_n - 1; j >= 0 && j >= g_live_dm_n - 4; j--)
			if (!strcmp(g_live_dms[j].text, tx) && !strcmp(g_live_dms[j].uname, un && un[0] ? un : LX("观众", "Viewer"))) { live_unlock(); return; }
	}
	if (g_live_dm_n >= LIVE_DM_MAX) {
		for (i = 1; i < LIVE_DM_MAX; i++) g_live_dms[i - 1] = g_live_dms[i];
		g_live_dm_n = LIVE_DM_MAX - 1;
	}
	snprintf(g_live_dms[g_live_dm_n].uname, sizeof g_live_dms[0].uname, "%s", un && un[0] ? un : LX("观众", "Viewer"));
	snprintf(g_live_dms[g_live_dm_n].text, sizeof g_live_dms[0].text, "%s", tx);
	g_live_dms[g_live_dm_n].tick = (unsigned)GetTickCount();
	g_live_dm_n++;
	live_unlock();
}

/* ---- tiny JSON helpers for the live danmaku packets ---- */
static const char *live_skip_val(const char *p)
{
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p == '"') { p++; while (*p) { if (*p == '\\' && p[1]) { p += 2; continue; } if (*p == '"') return p + 1; p++; } return p; }
	if (*p == '[' || *p == '{') {
		int d = 0;
		while (*p) {
			if (*p == '"') { p = live_skip_val(p); continue; }
			if (*p == '[' || *p == '{') d++;
			else if (*p == ']' || *p == '}') { d--; if (d == 0) return p + 1; }
			p++;
		}
		return p;
	}
	while (*p && *p != ',' && *p != ']' && *p != '}') p++;
	return p;
}

static void live_json_str(const char *p, char *out, int cap)
{
	int o = 0;
	if (*p != '"') { out[0] = 0; return; }
	p++;
	while (*p && *p != '"' && o < cap - 6) {
		if (*p == '\\' && p[1]) {
			p++;
			if (*p == 'u') {
				unsigned v = 0; int k;
				for (k = 1; k <= 4; k++) {
					char c = p[k]; v <<= 4;
					if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
					else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
					else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
				}
				p += 5;
				if (v < 0x80) out[o++] = (char)v;
				else if (v < 0x800) { out[o++] = (char)(0xC0 | (v >> 6)); out[o++] = (char)(0x80 | (v & 63)); }
				else { out[o++] = (char)(0xE0 | (v >> 12)); out[o++] = (char)(0x80 | ((v >> 6) & 63)); out[o++] = (char)(0x80 | (v & 63)); }
			} else if (*p == 'n') { out[o++] = ' '; p++; }
			else if (*p == 't') { out[o++] = ' '; p++; }
			else { out[o++] = *p++; }
		} else {
			unsigned char c = (unsigned char)*p++;
			out[o++] = (char)(c >= 32 ? c : ' ');
		}
	}
	out[o] = 0;
}

static void live_handle_danmaku_json(const char *js)
{
	const char *p, *q;
	char tx[180] = "", un[40] = "";
	if (!strstr(js, "DANMU_MSG")) return;
	p = strstr(js, "\"info\":[");
	if (!p) return;
	p = strchr(p, '[');
	if (!p) return;
	p++;
	p = live_skip_val(p);                 /* info[0] */
	while (*p == ' ' || *p == ',') p++;
	if (*p != '"') return;
	live_json_str(p, tx, sizeof tx);
	p = live_skip_val(p);
	while (*p == ' ' || *p == ',') p++;
	if (*p != '[') return;
	p++;
	p = live_skip_val(p);                 /* uid */
	while (*p == ' ' || *p == ',') p++;
	if (*p == '"') live_json_str(p, un, sizeof un);
	if (tx[0]) live_dm_push(un, tx);
}

static unsigned int live_rd32(const unsigned char *p) { return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | p[3]; }
static unsigned int live_rd16(const unsigned char *p) { return ((unsigned int)p[0] << 8) | p[1]; }

static void live_bili_handle(const unsigned char *data, int len)
{
	int off = 0;
	while (off + 16 <= len) {
		int total = (int)live_rd32(data + off);
		int ver = (int)live_rd16(data + off + 6);
		int op = (int)live_rd32(data + off + 8);
		const unsigned char *body;
		int bl;
		if (total < 16 || off + total > len) break;
		body = data + off + 16; bl = total - 16;
		if (ver == 2 && bl > 0) {
			uLongf dl = 524288;
			unsigned char *out = malloc((size_t)dl);
			if (out) {
				if (uncompress(out, &dl, body, (uLong)bl) == Z_OK) live_bili_handle(out, (int)dl);
				free(out);
			}
		} else if (op == 5 && bl > 0) {
			char *js = malloc((size_t)bl + 1);
			if (js) { memcpy(js, body, (size_t)bl); js[bl] = 0; live_handle_danmaku_json(js); free(js); }
		}
		off += total;
	}
}

static void live_b64(const unsigned char *in, int n, char *out)
{
	static const char *tb = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	int i = 0, o = 0;
	while (i + 2 < n) {
		unsigned v = ((unsigned)in[i] << 16) | ((unsigned)in[i + 1] << 8) | in[i + 2];
		out[o++] = tb[(v >> 18) & 63]; out[o++] = tb[(v >> 12) & 63]; out[o++] = tb[(v >> 6) & 63]; out[o++] = tb[v & 63];
		i += 3;
	}
	if (i < n) {
		unsigned v = ((unsigned)in[i] << 16) | (i + 1 < n ? ((unsigned)in[i + 1] << 8) : 0);
		out[o++] = tb[(v >> 18) & 63]; out[o++] = tb[(v >> 12) & 63];
		out[o++] = (i + 1 < n) ? tb[(v >> 6) & 63] : '=';
		out[o++] = '=';
	}
	out[o] = 0;
}

static int live_send_all(SOCKET s, const unsigned char *d, int n)
{
	int o = 0;
	while (o < n) {
		int r = send(s, (const char *)d + o, n - o, 0);
		if (r <= 0) return -1;
		o += r;
	}
	return 0;
}

static int live_ws_send(SOCKET s, const unsigned char *data, int len, int opcode)
{
	unsigned char hd[14], *pkt; int hl = 0, i; unsigned char mask[4];
	hd[hl++] = (unsigned char)(0x80 | (opcode & 15));
	if (len < 126) hd[hl++] = (unsigned char)(0x80 | len);
	else if (len < 65536) { hd[hl++] = (unsigned char)(0x80 | 126); hd[hl++] = (unsigned char)((len >> 8) & 255); hd[hl++] = (unsigned char)(len & 255); }
	else { hd[hl++] = (unsigned char)(0x80 | 127); for (i = 7; i >= 0; i--) hd[hl + i] = (unsigned char)(((unsigned long long)len >> ((7 - i) * 8)) & 255); hl += 8; }
	mask[0] = (unsigned char)(GetTickCount() & 255); mask[1] = (unsigned char)((GetTickCount() >> 8) & 255); mask[2] = 0x5a; mask[3] = 0xa5;
	memcpy(hd + hl, mask, 4); hl += 4;
	pkt = malloc((size_t)len + (size_t)hl + 1);
	if (!pkt) return -1;
	memcpy(pkt, hd, (size_t)hl);
	for (i = 0; i < len; i++) pkt[hl + i] = data[i] ^ mask[i & 3];
	i = live_send_all(s, pkt, hl + len);
	free(pkt);
	return i;
}

static int live_bili_send(SOCKET s, int op, const char *body)
{
	int bl = (int)strlen(body);
	unsigned char *pkt = malloc((size_t)bl + 16);
	int rc;
	if (!pkt) return -1;
	pkt[0] = 0; pkt[1] = 0; pkt[2] = (unsigned char)(((bl + 16) >> 8) & 255); pkt[3] = (unsigned char)((bl + 16) & 255);
	pkt[4] = 0; pkt[5] = 16; pkt[6] = 0; pkt[7] = 1;
	pkt[8] = 0; pkt[9] = 0; pkt[10] = 0; pkt[11] = (unsigned char)op;
	pkt[12] = 0; pkt[13] = 0; pkt[14] = 0; pkt[15] = 1;
	memcpy(pkt + 16, body, (size_t)bl);
	rc = live_ws_send(s, pkt, bl + 16, 2);
	free(pkt);
	return rc;
}

static char *live_get_playurl(long long roomid, int hls)
{
	char url[512], *js, *p, *u;
	snprintf(url, sizeof url, "https://api.live.bilibili.com/room/v1/Room/playUrl?cid=%lld&qn=10000&platform=%s", roomid, hls ? "h5" : "web");
	js = api_get_ref(url, "https://live.bilibili.com/");
	if (!js) return NULL;
	p = strstr(js, "\"durl\":[");
	if (!p) { free(js); return NULL; }
	u = jstr(p, "url", 0);
	free(js);
	if (u && (!strncmp(u, "http://", 7) || !strncmp(u, "https://", 8))) return u;
	free(u);
	return NULL;
}

static SOCKET live_ws_connect(const char *host, int port)
{
	SOCKET s;
	struct sockaddr_in a;
	struct hostent *he;
	char req[600], keyb[40], buf[2048]; unsigned char key[16];
	DWORD tv = 5000;
	int n = 0;
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s == INVALID_SOCKET) return s;
	he = gethostbyname(host);
	if (!he) { closesocket(s); return INVALID_SOCKET; }
	memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); memcpy(&a.sin_addr, he->h_addr, 4);
	if (connect(s, (struct sockaddr *)&a, sizeof a) != 0) { closesocket(s); return INVALID_SOCKET; }
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof tv);
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
	{
		unsigned long t = (unsigned long)GetTickCount();
		int i;
		for (i = 0; i < 16; i++) { t = t * 1103515245UL + 12345UL; key[i] = (unsigned char)(t >> 16); }
	}
	live_b64(key, 16, keyb);
	snprintf(req, sizeof req,
		 "GET /sub HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
		 "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nOrigin: https://live.bilibili.com\r\n"
		 "User-Agent: %s\r\n\r\n", host, port, keyb, UA_D);
	if (live_send_all(s, (const unsigned char *)req, (int)strlen(req)) != 0) { closesocket(s); return INVALID_SOCKET; }
	for (;;) {
		int r;
		if (n >= (int)sizeof buf - 1) break;
		r = recv(s, buf + n, (int)sizeof buf - 1 - n, 0);
		if (r <= 0) break;
		n += r; buf[n] = 0;
		if (strstr(buf, "\r\n\r\n")) break;
	}
	if (!strstr(buf, " 101 ") && !strstr(buf, " 101\r")) { closesocket(s); return INVALID_SOCKET; }
	return s;
}

static int live_dm_token(long long roomid, char *tok, int tn, char *host, int hn)
{
	char params[256], sig[320], rid[33], url[900], *js, *t, *h;
	long wts = (long)time(NULL);
	tok[0] = 0; host[0] = 0;
	snprintf(params, sizeof params, "id=%lld&type=0&web_location=444.8&wts=%ld", roomid, wts);
	snprintf(sig, sizeof sig, "%s%s", params, g_wbi); md5hex(sig, rid);
	snprintf(url, sizeof url, "https://api.live.bilibili.com/xlive/web-room/v1/index/getDanmuInfo?%s&w_rid=%s", params, rid);
	js = api_get_ref(url, "https://live.bilibili.com/");
	if (js) {
		t = jstr(js, "token", 0); h = jstr(js, "host", 0);
		if (t && t[0]) snprintf(tok, (size_t)tn, "%s", t);
		if (h && h[0]) snprintf(host, (size_t)hn, "%s", h);
		free(t); free(h); free(js);
	}
	if (!tok[0]) {
		/* logged-in fallback without wbi parameters */
		snprintf(url, sizeof url, "https://api.live.bilibili.com/xlive/web-room/v1/index/getDanmuInfo?id=%lld&type=0", roomid);
		js = api_get_ref(url, "https://live.bilibili.com/");
		if (js) {
			t = jstr(js, "token", 0); h = jstr(js, "host", 0);
			if (t && t[0]) snprintf(tok, (size_t)tn, "%s", t);
			if (h && h[0]) snprintf(host, (size_t)hn, "%s", h);
			free(t); free(h); free(js);
		}
	}
	return tok[0] ? 0 : -1;
}

/* HTTP polling fallback: used when the websocket cannot get a danmaku token */
static void live_dm_poll_loop(long long roomid, LONG gen)
{
	int empty = 0, any = 0;
	char url[320];
	while (!g_quit && gen == g_live_dm_gen) {
		char *js;
		int before;
		snprintf(url, sizeof url, "https://api.live.bilibili.com/xlive/web-room/v1/dM/gethistory?roomid=%lld&room_type=0", roomid);
		js = api_get_ref(url, "https://live.bilibili.com/");
		before = g_live_dm_n;
		if (js) {
			const char *p = strstr(js, "\"room\":[");
			if (p) {
				const char *q = strchr(p, '[');
				if (q) q++;
				while (q && *q && *q != ']') {
					const char *st, *en;
					while (*q && *q != '{' && *q != ']') q++;
					if (*q != '{') break;
					st = q; en = json_obj_end(st);
					{
						char *ob = malloc((size_t)(en - st) + 1);
						if (ob) {
							char *t, *n;
							memcpy(ob, st, (size_t)(en - st)); ob[en - st] = 0;
							t = jstr(ob, "text", 0); n = jstr(ob, "nickname", 0);
							if (t && t[0]) live_dm_push(n ? n : LX("观众", "Viewer"), t);
							free(t); free(n); free(ob);
						}
					}
					q = en;
					while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
					if (*q == ']') break;
				}
			}
			free(js);
		}
		if (g_live_dm_n > before) { any = 1; empty = 0; if (gen == g_live_dm_gen) g_live_dm_state = 1; }
		else { empty++; if (empty >= 3 && !any && gen == g_live_dm_gen) g_live_dm_state = 2; }
		{
			int k;
			for (k = 0; k < 10 && !g_quit && gen == g_live_dm_gen; k++) Sleep(200);
		}
	}
}

typedef struct { long long roomid; LONG gen; } LiveDmArg;
static DWORD WINAPI live_dm_thread(LPVOID pv)
{
	LiveDmArg *a = (LiveDmArg *)pv;
	long long roomid = a->roomid; LONG gen = a->gen;
	char tok[256] = "", host[160] = "broadcastlv.chat.bilibili.com", url[256], *d;
	SOCKET s = INVALID_SOCKET;
	int connected = 0;
	unsigned char *rb;
	int rlen = 0, closeflag = 0;
	unsigned long last_hb;
	free(a);
	snprintf(url, sizeof url, "https://api.live.bilibili.com/room/v1/Room/room_init?id=%lld", roomid);
	d = api_get_ref(url, "https://live.bilibili.com/");
	if (d) { long long r2 = jnum(d, "room_id", 0); if (r2 > 0) roomid = r2; free(d); }
	if (live_dm_token(roomid, tok, sizeof tok, host, sizeof host) != 0) {
		live_dm_poll_loop(roomid, gen);
		return 0;
	}
	s = live_ws_connect(host, 2244);
	if (s == INVALID_SOCKET) {
		live_dm_poll_loop(roomid, gen);
		return 0;
	}
	{
		char auth[700];
		snprintf(auth, sizeof auth, "{\"uid\":%lld,\"roomid\":%lld,\"protover\":2,\"platform\":\"web\",\"type\":2,\"key\":\"%s\"}",
			 g_my_mid > 0 ? g_my_mid : 0, roomid, tok);
		if (live_bili_send(s, 7, auth) != 0) goto done;
	}
	rb = malloc(131072);
	if (!rb) goto done;
	connected = 1;
	if (gen == g_live_dm_gen) g_live_dm_state = 1;
	last_hb = (unsigned long)GetTickCount();
	while (!g_quit && gen == g_live_dm_gen && !closeflag) {
		fd_set fs; struct timeval tv; int sr;
		FD_ZERO(&fs); FD_SET(s, &fs); tv.tv_sec = 1; tv.tv_usec = 0;
		sr = select(0, &fs, NULL, NULL, &tv);
		if (sr > 0 && FD_ISSET(s, &fs)) {
			int r = recv(s, (char *)rb + rlen, 131072 - rlen - 1, 0);
			if (r <= 0) break;
			rlen += r;
			while (rlen >= 2) {
				int op = rb[0] & 15, masked = rb[1] & 128, plen = rb[1] & 127, pos = 2;
				if (plen == 126) { if (rlen < 4) break; plen = (rb[2] << 8) | rb[3]; pos = 4; }
				else if (plen == 127) { int k; if (rlen < 10) break; plen = 0; for (k = 2; k < 10; k++) plen = (plen << 8) | rb[k]; pos = 10; }
				if (masked) pos += 4;
				if (plen < 0 || rlen < pos + plen) break;
				if (op == 2) live_bili_handle(rb + pos, plen);
				else if (op == 9) live_ws_send(s, rb + pos, plen, 10);
				else if (op == 8) closeflag = 1;
				memmove(rb, rb + pos + plen, (size_t)(rlen - pos - plen));
				rlen -= pos + plen;
				if (closeflag) break;
			}
		}
		if ((unsigned long)GetTickCount() - last_hb > 25000) {
			last_hb = (unsigned long)GetTickCount();
			if (live_bili_send(s, 2, "[object Object]") != 0) break;
		}
	}
	free(rb);
done:
	closesocket(s);
	if (gen == g_live_dm_gen && !g_quit) {
		if (connected) g_live_dm_state = 2;
		live_dm_poll_loop(roomid, gen);
	}
	return 0;
}

static void live_dm_start(long long roomid)
{
	LiveDmArg *a;
	live_lock(); g_live_dm_n = 0; live_unlock();
	g_live_dm_show = 1; g_live_dm_state = 0;
	{
		LONG gen = InterlockedIncrement(&g_live_dm_gen);
		if (g_live_dm_th) { CloseHandle(g_live_dm_th); g_live_dm_th = NULL; }
		a = malloc(sizeof *a);
		if (!a) return;
		a->roomid = roomid; a->gen = gen;
		g_live_dm_th = CreateThread(NULL, 0, live_dm_thread, a, 0, NULL);
		if (!g_live_dm_th) free(a);
	}
}

static void live_dm_stop(void)
{
	InterlockedIncrement(&g_live_dm_gen);
	if (g_live_dm_th) { CloseHandle(g_live_dm_th); g_live_dm_th = NULL; }
}

static void draw_live_hud(const char *title, const char *owner, long long roomid)
{
	char tb[180], cut[120];
	int en = g_lang >= 3;
	(void)roomid;
	shade_rect(0, 0, FBW, 48, 48);
	text(16, 12, LX("< 返回", "< Back"), C_FG, 2);
	snprintf(tb, sizeof tb, "%s  ·  %s", title ? title : "", owner ? owner : "");
	utf8_snip(tb, cut, 120);
	text(132, 14, cut, C_FG, 1);
	{
		const char *lb = g_live_dm_show ? LX("弹幕：开", "Danmaku On") : LX("弹幕：关", "Danmaku Off");
		fill(FBW - 146, 7, 132, 34, C_CARD);
		text(FBW - 146 + (132 - text_w(lb, 1)) / 2, 15, lb, g_live_dm_show ? C_ACC : C_DIM, 1);
	}
	if (!g_live_dm_show) return;
	{
		int i, y0 = FBH - 236, w = 640;
		LiveDm snap[LIVE_DM_MAX];
		int n;
		if (w > FBW - 20) w = FBW - 20;
		live_lock(); n = g_live_dm_n; memcpy(snap, g_live_dms, sizeof(LiveDm) * (size_t)n); live_unlock();
		shade_rect(8, y0, w, 228, 38);
		if (g_live_dm_state == 0) text(18, y0 + 8, LX("弹幕连接中...", "Connecting danmaku..."), C_DIM, 1);
		else if (g_live_dm_state == 2) text(18, y0 + 8, LX("弹幕未连接（可能被风控，视频不受影响）", "Danmaku offline (video still playing)"), 0xffb86b, 1);
		else if (n == 0) text(18, y0 + 8, LX("等待弹幕...", "Waiting for danmaku..."), C_DIM, 1);
		for (i = 0; i < n && i < 9; i++) {
			char ln[240], cn[72], cn2[200];
			snprintf(ln, sizeof ln, "%s: %s", snap[i].uname, snap[i].text);
			utf8_snip(snap[i].uname, cn, 56);
			utf8_snip(snap[i].text, cn2, 180);
			snprintf(ln, sizeof ln, "%s: %s", cn, cn2);
			text(18, y0 + 30 + i * 20, ln, 0xffffff, 1);
		}
	}
}

/* the bilivideo CDN rejects requests without a browser UA/Referer, and LAV's
   built-in HTTP reader does not send them -> feed LAV through our loopback
   relay (px_serve adds UA + Referer + Cookie and streams the FLV body). */
static int live_open_one(const char *url, int use_proxy)
{
	wchar_t wurl[4096];
	char local[160];
	const char *target = url;
	if (!url || !url[0]) return 0;
	if (use_proxy) {
		px_stop();
		if (px_start(url) != 0) return 0;
		snprintf(local, sizeof local, "http://127.0.0.1:%d/live.flv", g_px_port);
		target = local;
	}
	MultiByteToWideChar(CP_UTF8, 0, target, -1, wurl, 4096);
	g_ds_live_audio = 1;
	if (ds_open(wurl) == 0) return 1;
	if (use_proxy) px_stop();
	return 0;
}

/* returns 0 played / -1 failed */
static int win_live_play(const char *url, const char *alturl, long long roomid, const char *title, const char *owner)
{
	int opened = 0, via_proxy = 0;
	char d_proxy[420] = "", d_flv[420] = "", d_alt[420] = "";
	MSG msg;
	g_win_stop = 0; g_ply_dn = g_ply_up = g_ply_mv = 0;
	live_dm_start(roomid);
#ifdef PLAT_WIN
	g_sub_active = 0; g_sub_line_n = 0;
#endif
	state = ST_PLAY;
	sed_place();
	fill(0, 0, FBW, FBH, 0x000000);
	text(20, FBH / 2 - 20, LX("正在打开直播间...", "Opening live stream..."), C_DIM, 2);
	bak_present();
	if (url && url[0]) {
		if (live_open_one(url, 1)) { opened = 1; via_proxy = 1; }
		else {
			snprintf(d_proxy, sizeof d_proxy, "relay: %s", g_ds_diag[0] ? g_ds_diag : "px_start/ds_open failed");
			if (live_open_one(url, 0)) opened = 1;
			else snprintf(d_flv, sizeof d_flv, "direct: %s", g_ds_diag[0] ? g_ds_diag : "ds_open failed");
		}
	}
	if (!opened && alturl && alturl[0]) {
		if (live_open_one(alturl, 0)) opened = 1;
		else snprintf(d_alt, sizeof d_alt, "hls: %s", g_ds_diag[0] ? g_ds_diag : "ds_open failed");
	}
	if (!opened) {
		snprintf(g_ds_diag, sizeof g_ds_diag, "%s%s%s%s%s", d_proxy,
			 d_flv[0] ? " | " : "", d_flv, d_alt[0] ? " | " : "", d_alt);
		g_ds_live_audio = 0; live_dm_stop(); return -1;
	}
	g_ds_live_audio = 1;
	g_mf_nv12 = g_ds.nv12;   /* mf_blit dispatches on this global; must match SampleGrabber format */
	if (g_ds.mc) g_ds.mc->lpVtbl->Run(g_ds.mc);
	draw_live_hud(title, owner, roomid);
	bak_present();
	for (;;) {
		while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
			if (msg.message == WM_QUIT) g_quit = 1;
			TranslateMessage(&msg);
			DispatchMessageA(&msg);
		}
		if (g_quit || g_win_stop) break;
		g_ply_dn = 0;
		if (g_ply_up) {
			int x = g_ply_ux, y = g_ply_uy;
			g_ply_up = 0;
			if (y >= 0 && y < 50) {
				if (x >= 0 && x < 120) { g_win_stop = 1; break; }
				if (x >= FBW - 156) { g_live_dm_show = !g_live_dm_show; }
			}
		}
		if (WaitForSingleObject(g_ds.ev_ready, 3) == WAIT_OBJECT_0) {
			DWORD len = g_ds.len;
			int vw = g_ds.vw, vh = g_ds.vh, stride;
			if (g_ds.nv12) stride = (int)((unsigned long long)len * 2 / (3 * (unsigned long long)vh));
			else stride = (int)(len / (4 * (unsigned long long)vh)) * 4;
			if (stride <= 0) stride = g_ds.nv12 ? vw : vw * 4;
			if (!g_ds.nv12 && g_ds.rgb_bottomup) stride = -stride;
			mf_blit(g_ds.buf, len, vw, vh, stride);
			ResetEvent(g_ds.ev_ready);
			SetEvent(g_ds.ev_free);
			draw_live_hud(title, owner, roomid);
			bak_present();
		} else if (ds_poll_eof() && WaitForSingleObject(g_ds.ev_ready, 0) != WAIT_OBJECT_0) {
			break;
		}
	}
	ds_cleanup();
	g_ds_live_audio = 0;
	if (via_proxy) px_stop();
	live_dm_stop();
	return 0;
}

static void live_open(int idx)
{
#ifdef PLAT_WIN
	char title[160], owner[48], *u1 = NULL, *u2 = NULL;
	long long rid;
	int played = 0;
	if (idx < 0 || idx >= nitems || items[idx].roomid <= 0) return;
	rid = items[idx].roomid;
	snprintf(title, sizeof title, "%s", items[idx].title);
	snprintf(owner, sizeof owner, "%s", items[idx].owner);
	g_play_back = ST_LIST;
	state = ST_PLAY;
	sed_place();
	fill(0, 0, FBW, FBH, 0x000000);
	text(20, FBH / 2 - 40, LX("正在解析直播流...", "Resolving live stream..."), C_DIM, 2);
	bak_present();
	u1 = live_get_playurl(rid, 0);
	u2 = live_get_playurl(rid, 1);
	if (!u1 && !u2) {
		fill(0, 0, FBW, FBH, 0x000000);
		text(24, FBH / 2 - 20, LX("获取直播流失败（可能未开播或被风控）", "Failed to get live stream (maybe offline)"), 0xff6b6b, 2);
		bak_present();
		Sleep(1500);
		state = ST_LIST; render(); bak_present();
		return;
	}
	if (win_live_play(u1 ? u1 : "", u2, rid, title, owner) == 0) played = 1;
	if (!played) {
		fill(0, 0, FBW, FBH, 0x000000);
		text(24, FBH / 2 - 40, LX("直播播放失败", "Live playback failed"), 0xff6b6b, 2);
		text(24, FBH / 2, LX("直播流打开失败，诊断信息：", "Live stream failed to open (diagnostic below)."), C_DIM, 1);
		{
			char dp[MAX_PATH], *e;
			FILE *df;
			e = getenv("APPDATA");
			if (!e) e = ".";
			snprintf(dp, sizeof dp, "%s\\the-damn-small-bili", e);
			CreateDirectoryA(dp, NULL);
			snprintf(dp, sizeof dp, "%s\\the-damn-small-bili\\live_diag.txt", e);
			df = fopen(dp, "w");
			if (df) { fprintf(df, "roomid=%lld\nplay_url=%s\nlav_or_ds_error=%s\n", rid, u1 ? u1 : "(none)", g_ds_diag[0] ? g_ds_diag : "(empty)"); fclose(df); }
			text(24, FBH / 2 + 30, g_ds_diag[0] ? g_ds_diag : "diag: ds_open failed (empty stage)", 0xffb86b, 1);
		}
		bak_present();
		Sleep(2600);
	}
	free(u1); free(u2);
	state = ST_LIST;
	render(); bak_present();
#else
	(void)idx;
	show_loading(LX("直播播放目前仅 Windows 桌面版支持", "Live playback is Windows-desktop only"));
	Sleep(1200);
	state = ST_LIST;
#endif
}

/* returns 0 when it played (or ended), 2 when quality was changed (re-resolve+replay), -1 on failure */
static int win_ds_stream_play(const char *url, const char *aurl, int *opened_out)
{
	char local[160], alocal[160];
	wchar_t wurl[256], waurl[256];
	int has_a = 0, rc;
	if (opened_out) *opened_out = 0;
	px_stop();
	if (!url || !url[0] || px_start(url) != 0) return -1;
	if (aurl && aurl[0]) {
		px_set_audio(aurl);
		snprintf(alocal, sizeof alocal, "http://127.0.0.1:%d/audio", g_px_port);
		to_w(alocal, waurl, 256);
		has_a = 1;
	}
	snprintf(local, sizeof local, "http://127.0.0.1:%d/stream.mp4", g_px_port);
	to_w(local, wurl, 256);
	if (has_a) wcsncpy(g_ds_aurl, waurl, 511), g_ds_aurl[511] = 0;
	else g_ds_aurl[0] = 0;
	g_ds_own_audio = 1;
	if (ds_open(wurl) != 0) {
		g_ds_own_audio = 0;
		g_ds_aurl[0] = 0;
		px_stop();
		return -1;
	}
	g_ds_aurl[0] = 0;
	if (opened_out) *opened_out = 1;
	rc = win_ds_play(wurl, has_a ? waurl : NULL);
	if (g_ds_basic_audio) { g_ds_basic_audio->lpVtbl->Release(g_ds_basic_audio); g_ds_basic_audio = NULL; }
	g_ds_own_audio = 0;
	px_stop();
	return rc;
}

static int win_mf_play(const char *vurl, const char *aurl)
{
	IMFSourceReader *rd = NULL;
	HRESULT hr = 0, hr1 = 0, hr2 = 0;
	char curl[128], alocal[160], dg[400], tpath[MAX_PATH + 32];
	wchar_t wurl[128] = {0}, waurl[256] = {0}, wpath[MAX_PATH + 32];
	int vw = 0, vh = 0, stride = 0, rc = 0, tmpfile_used = 0, temp_is_tmp = 0;
	ULONGLONG t0, due = 0;
	LONGLONG base = -1, old_base = 0;
	int skip = 0;
	MSG msg;
	PlyUi u;
	unsigned char *basef = NULL;
	size_t fsz = (size_t)FBW * FBH * 4;
	char cpath[MAX_PATH + 64];
	long long resume_ms;

	g_win_stop = 0;
	g_ply_dn = g_ply_up = g_ply_mv = 0;
	g_pause_req = 0; g_seek_rel = 0;
	g_ply_local = 0;
	resume_ms = g_resume_ms; g_resume_ms = 0;
	g_prog_last_write_sec = 0;
	memset(&u, 0, sizeof u);
	dg[0] = 0;
	GetTempPathA(MAX_PATH, tpath);
	strncat(tpath, "dmsbili_play.mp4", sizeof(tpath) - strlen(tpath) - 1);

	if (!strncmp(vurl, "FILE:", 5)) {
		/* offline cached file played straight from the cache directory */
		g_ply_local = 1;
		MultiByteToWideChar(CP_ACP, 0, vurl + 5, -1, wpath, MAX_PATH + 32);
		tmpfile_used = 1;
		if (!g_hw_decode && ds_open(wpath) == 0) { g_resume_ms = resume_ms; return win_ds_play(wpath, NULL); }
		hr1 = mf_try_open(wpath, &rd);
		snprintf(dg, sizeof(dg), "local file open hr=0x%08lX [%s]", (unsigned long)hr1, g_mf_try_dg);
		if (!rd && ds_open(wpath) == 0) { g_resume_ms = resume_ms; return win_ds_play(wpath, NULL); }
	} else {
		cache_file_path(g_cur_bvid, g_cur_cid, cpath, sizeof cpath);
		{
			HANDLE hf = CreateFileA(cpath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
			if (hf != INVALID_HANDLE_VALUE) {
				DWORD sz = GetFileSize(hf, NULL);
				CloseHandle(hf);
				if (sz > 50000) {
					MultiByteToWideChar(CP_ACP, 0, cpath, -1, wpath, MAX_PATH + 32);
					if (!g_hw_decode && ds_open(wpath) == 0) { g_resume_ms = resume_ms; return win_ds_play(wpath, NULL); }
					hr1 = mf_try_open(wpath, &rd);
					if (rd) tmpfile_used = 1;   /* cached file: keep it, audio from it */
					if (!rd && ds_open(wpath) == 0) { g_resume_ms = resume_ms; return win_ds_play(wpath, NULL); }
				}
			}
			if (rd) snprintf(dg, sizeof(dg), "cache hit %s", cpath);
			else DeleteFileA(cpath);
		}
	}
	if (!rd && !g_ply_local) {
		/* MF 硬解或软解失败时都回退 DirectShow/LAV，避免硬解模式直接卡死在播放失败 */
		int opened = 0;
		int drc;
		char before[280];
		snprintf(before, sizeof before, "%s", dg);
		g_resume_ms = resume_ms;
		drc = win_ds_stream_play(vurl, aurl, &opened);
		if (opened) return drc;
		g_resume_ms = 0;
		snprintf(dg, sizeof(dg), "mf open hr=0x%08lX [%s] | ds stream open fail: %s", (unsigned long)hr1,
			g_mf_try_dg, g_ds_diag[0] ? g_ds_diag : "n/a");
		(void)before;
	}

	if (!rd) {
		/* 2nd choice: stream through the localhost referer proxy */
		if (px_start(vurl) == 0) {
			snprintf(curl, sizeof(curl), "http://127.0.0.1:%d/stream.mp4", g_px_port);
			to_w(curl, wurl, 128);
			if (aurl && aurl[0]) {
				px_set_audio(aurl);
				snprintf(alocal, sizeof alocal, "http://127.0.0.1:%d/audio", g_px_port);
				to_w(alocal, waurl, 256);
			}
			hr2 = mf_try_open(wurl, &rd);
			hr = hr2;
			snprintf(dg + strlen(dg), sizeof(dg) - strlen(dg), " | px http hr=0x%08lX pxerr=%d [%s]", (unsigned long)hr2, g_px_err, g_mf_try_dg);
		} else {
			strncat(dg, " | px start fail", sizeof(dg) - strlen(dg) - 1);
		}
	}
	if (!rd) { px_stop(); mf_fail_screen(hr1 ? hr1 : hr, dg); return -1; }

	mf_geom(rd, &vw, &vh, &stride);
	u.dur = mf_duration(rd);
	basef = malloc(fsz);
	if (tmpfile_used) aud_start(wpath);
	else if (aurl && aurl[0] && waurl[0]) aud_start(waurl);
	else aud_start(wurl);
	if (resume_ms > 3000 && (u.dur <= 0 || resume_ms * 10000LL < u.dur - 10000000LL)) {
		PROPVARIANT pv;
		LONGLONG sp = (LONGLONG)resume_ms * 10000LL;
		ZeroMemory(&pv, sizeof pv);
		pv.vt = VT_I8; pv.hVal.QuadPart = sp;
		rd->lpVtbl->SetCurrentPosition(rd, &GUID_NULL, &pv);
		u.cur = sp; g_ply_cur_ms = resume_ms;
		g_aud_seek_pos = sp; g_aud_seek_flag = 1; g_aud_clock_ok = 0; g_aud_clock_eof = 0;
		base = -1;
	}
	t0 = GetTickCount64();
	for (;;) {
		DWORD idx = 0, flags = 0;
		LONGLONG ts = 0;
		IMFSample *smp = NULL;
		int dirty;

		while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
			if (msg.message == WM_QUIT) g_quit = 1;
			TranslateMessage(&msg);
			DispatchMessageA(&msg);
		}
		if (g_quit || g_win_stop) break;
		dirty = ply_events(&u);
		if (u.want_stop) break;
		if (u.seek_set) {
			PROPVARIANT pv;
			ZeroMemory(&pv, sizeof pv);
			pv.vt = VT_I8; pv.hVal.QuadPart = u.seek_to;
			rd->lpVtbl->SetCurrentPosition(rd, &GUID_NULL, &pv);
			u.cur = u.seek_to; base = -1; t0 = GetTickCount64();
			g_aud_seek_pos = u.seek_to; g_aud_seek_flag = 1; g_aud_clock_ok = 0; g_aud_clock_eof = 0;
			u.seek_set = 0;
			skip = 1;
			dirty = 1;
		}
		if (u.speed_changed) {
			u.speed_changed = 0;
			base = -1; t0 = GetTickCount64(); skip = 0; dirty = 1;
		}
		if (u.paused) {
			if (u.overlay && basef && u.base_ok) { memcpy(FB, basef, fsz); ply_subs((double)u.cur / 10000000.0); ply_overlay(&u); bak_present(); }
			Sleep(15);
			continue;
		}

		hr = rd->lpVtbl->ReadSample(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &idx, &flags, &ts, &smp);
		if (FAILED(hr)) { rc = -1; break; }
		if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) mf_geom(rd, &vw, &vh, &stride);
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM) { if (smp) smp->lpVtbl->Release(smp); break; }
		if (!smp) continue;

		skip = 0;
		if (ts > 0) { u.cur = ts; g_ply_cur_ms = (long long)(ts / 10000LL); progress_track(u.cur, u.dur); }
		/* pace against the sample timestamp so it is not a fast-forward */
		if (ts > 0 && !dirty) {
			if (base < 0) { base = ts; old_base = ts; }
			due = 0;
			for (;;) {
				int keep;
				if (aud_clock_sync_on()) {
					keep = ((ts / 10000LL) > (long long)g_aud_clock_ms + 2);
				} else {
					due = t0 + (ULONGLONG)((double)(ts - base) / (10000.0 * g_speed));
					if (due > GetTickCount64() + 500) due = GetTickCount64() + 500;   /* jumped ahead: do not stall */
					keep = (GetTickCount64() < due);
				}
				if (!keep || g_quit || g_win_stop) break;
				while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
					if (msg.message == WM_QUIT) g_quit = 1;
					TranslateMessage(&msg);
					DispatchMessageA(&msg);
				}
				dirty = ply_events(&u);
				if (u.want_stop) break;
				if (u.seek_set) break;
				if (dirty && basef && u.base_ok) { memcpy(FB, basef, fsz); ply_subs((double)u.cur / 10000000.0); if (u.overlay || u.dragging) ply_overlay(&u); bak_present(); dirty = 0; }
				if (u.speed_changed) break;
				if (u.paused) break;
				Sleep(4);
			}
		}
		if (g_quit || g_win_stop || u.want_stop) { smp->lpVtbl->Release(smp); break; }
		if (u.seek_set) { smp->lpVtbl->Release(smp); continue; }
		if (u.speed_changed) {
			/* try to correct pacing without dropping this frame */
			u.speed_changed = 0;
			base = ts; t0 = GetTickCount64();
			due = t0;
		}
		if (ts > 0) {
			if (aud_clock_sync_on()) { if ((long long)g_aud_clock_ms > ts / 10000LL + 90) skip = 1; }
			else if (due && GetTickCount64() > due + 90) skip = 1; /* already late: drop the draw, keep pacing */
		}

		if (!skip) {
			IMFMediaBuffer *mb = NULL;
			if (SUCCEEDED(smp->lpVtbl->ConvertToContiguousBuffer(smp, &mb)) && mb) {
				BYTE *pb = NULL; DWORD cb = 0;
				if (SUCCEEDED(mb->lpVtbl->Lock(mb, &pb, NULL, &cb)) && pb) {
					mf_blit(pb, cb, vw, vh, stride);
					if (basef) { memcpy(basef, FB, fsz); u.base_ok = 1; }
					ply_subs((double)u.cur / 10000000.0);
					mb->lpVtbl->Unlock(mb);
				}
				mb->lpVtbl->Release(mb);
			}
			if (u.overlay || u.dragging) ply_overlay(&u);
			bak_present();
		} else if (dirty && basef && u.base_ok) {
			memcpy(FB, basef, fsz);
			ply_subs((double)u.cur / 10000000.0);
			if (u.overlay || u.dragging) ply_overlay(&u);
			bak_present();
		}
		smp->lpVtbl->Release(smp);
		if (g_speed > 4.0 && ts > 0 && !u.seek_set && u.dur > 0) {
			/* 5x..200x: jump-seek stepping instead of decoding every frame */
			LONGLONG step = (LONGLONG)(g_speed * 0.10 * 10000000.0);
			LONGLONG nx = ts + step;
			if (nx > u.dur - 1000000LL) nx = u.dur - 1000000LL;
			if (nx > ts) { u.seek_to = nx; u.seek_set = 1; }
		}
	}

	progress_finish(u.cur, u.dur);
	aud_stop();
	free(basef);
	rd->lpVtbl->Release(rd);
	px_stop();
	if (temp_is_tmp) DeleteFileA(tpath);
	if (u.want_detail) return 3;
	if (u.want_q) return 2;
	if (rc != 0) { mf_fail_screen(hr, "ReadSample failed mid-play"); return -1; }
	return 0;
}
#endif /* PLAT_WIN */

static void play_cached(int i)
{
#ifdef PLAT_WIN
	CacheEnt *c;
	char cmd[600];
	int mr;
	if (i < 0 || i >= g_cache_n) return;
	c = &g_cache[i];
	g_play_back = ST_CACHE;
	snprintf(g_ply_title, sizeof g_ply_title, "%s", c->title[0] ? c->title : c->name);
	{
		char bv[16] = { 0 }; long long cid = 0;
		const char *us = strchr(c->name, '_');
		int l = us ? (int)(us - c->name) : 0;
		if (l > 0 && l < 16) { memcpy(bv, c->name, (size_t)l); bv[l] = 0; cid = us ? atoll(us + 1) : 0; }
		snprintf(g_cur_bvid, sizeof g_cur_bvid, "%s", bv);
		g_cur_cid = cid;
		g_resume_ms = progress_get(g_cur_bvid, g_cur_cid, NULL);
		if (cid > 0) { dm_kick(cid); sub_kick(bv, cid); }
	}
	state = ST_PLAY;
#ifdef PLAT_WIN
	g_sub_active = 0; g_sub_line_n = 0;
#endif
	fill(0, 0, FBW, FBH, 0x000000);
	text(20, FBH / 2 - 20, TR(S_RESOLVE), C_DIM, 2);
	bak_present();
	snprintf(cmd, sizeof cmd, "FILE:%s", c->path);
	mr = win_mf_play(cmd, NULL);
	if (mr == 3) {
		Item dit;
		memset(&dit, 0, sizeof dit);
		snprintf(dit.bvid, sizeof dit.bvid, "%s", g_cur_bvid);
		snprintf(dit.title, sizeof dit.title, "%s", g_ply_title);
		detail_open(&dit);
		return;
	}
	state = ST_CACHE;
	cache_scan();
	bak_present();
#elif defined(PLAT_ANDROID)
	CacheEnt *c;
	long long cid = 0;
	if (i < 0 || i >= g_cache_n) return;
	c = &g_cache[i];
	g_play_back = ST_CACHE;
	snprintf(g_ply_title, sizeof g_ply_title, "%s", c->title[0] ? c->title : c->name);
	{
		char bv[16] = { 0 };
		const char *us = strchr(c->name, '_');
		int l = us ? (int)(us - c->name) : 0;
		if (l > 0 && l < 16) { memcpy(bv, c->name, (size_t)l); bv[l] = 0; cid = us ? atoll(us + 1) : 0; }
		snprintf(g_cur_bvid, sizeof g_cur_bvid, "%s", bv);
		g_cur_cid = cid;
	}
	snprintf(g_play_err, sizeof g_play_err, "%s", "");
	g_play_err[0] = 0;
	g_play_err_t = 0;
	g_playing = 0;
	state = ST_PLAY;
	g_my_token = ++g_token_seq;
	j_play_local(c->path, g_ply_title, cid, g_my_token);
	g_dirty = 1;
#else
	(void)i;
#endif
}

static int play_item(Item *it)
{
	char *vurl, *aurl = NULL, cmd[4096]; FILE *vp; unsigned int fc = 0;
	if (tv_mode()) {
		int ok = 0;
		if (it->is_pgc || !it->bvid[0]) { tv_block_notice(); return -1; }
		if (g_dt.loaded && !strcmp(it->bvid, g_dt.bvid)) ok = !g_dt.paid;
		else {
			DtInfo tmp; char bv[24];
			memset(&tmp, 0, sizeof tmp);
			snprintf(bv, sizeof bv, "%s", it->bvid);
			dt_fetch(&tmp, bv);
			ok = tmp.loaded && !tmp.paid;
			if (tmp.cover) free(tmp.cover);
		}
		if (!ok) { tv_block_notice(); return -1; }
	}
	double t0, t1; unsigned char *frame; size_t fsz;

	fprintf(stderr, "play %s\n", it->bvid);
#ifdef PLAT_ANDROID
	snprintf(rv_title, sizeof(rv_title), "%s", it->title);
	g_play_err[0] = 0;
	g_play_err_t = 0;
	g_playing = 0;
	state = ST_PLAY;
	snprintf(g_cur_bvid, sizeof(g_cur_bvid), "%s", it->bvid);
	g_cur_cid = it->cid > 0 ? it->cid : 0;
	{
		long long cw = g_play_cid;
		g_play_cid = 0;
		if (it->is_pgc) rv_start_pgc(it->ep_id, it->bvid, it->cid > 0 ? it->cid : cw);
		else rv_start(it->bvid, cw);
	}
	g_dirty = 1;
	return 0;
#else
	state = ST_PLAY;
#ifdef PLAT_WIN
	g_sub_active = 0; g_sub_line_n = 0;
#endif
	snprintf(g_cur_bvid, sizeof g_cur_bvid, "%s", it->bvid);
	g_cur_cid = 0;

	fill(0, 0, FBW, FBH, 0x000000);
	text(20, FBH / 2 - 20, TR(S_RESOLVE), C_DIM, 2);
	bak_present();
	{
		long long cw = g_play_cid;
		g_play_cid = 0;
		if (it->is_pgc) {
			g_cur_cid = it->cid > 0 ? it->cid : cw;
#ifdef PLAT_WIN
			vurl = pgc_play_urls_ui(it->ep_id, it->bvid, g_cur_cid, &aurl);
#else
			vurl = pgc_play_urls(it->ep_id, it->bvid, g_cur_cid, &aurl);
#endif
		} else {
#ifdef PLAT_WIN
			vurl = play_urls_ui(it->bvid, cw, &aurl);
#else
			vurl = play_urls(it->bvid, cw, &aurl);
#endif
		}
	}
#ifdef PLAT_WIN
	if (g_resolve_cancel) {
		g_resolve_cancel = 0;
		state = g_play_back;
		bak_present();
		return 0;
	}
#endif
#ifdef PLAT_WIN
	dm_kick(g_cur_cid);
	sub_kick(g_cur_bvid, g_cur_cid);
#endif
	if (!vurl) {
		fill(0, 0, FBW, FBH, 0x000000);
		text(20, FBH / 2 - 60, "failed: no avc1 stream", 0xff6666, 2);
		if (g_play_diag[0]) text_wrap(12, FBH / 2 - 10, FBW - 24, g_play_diag, C_DIM, 1, 14);
		bak_present();
		msleep(4);
		state = g_play_back;
		bak_present();
		return -1;
	}

#ifdef PLAT_WIN
	{
		/* prefer the decoder built into windows (Media Foundation); only if that
		   fails and an ffmpeg.exe happens to be lying around, fall through to it */
		int mr;
		for (;;) {
			snprintf(g_ply_title, sizeof(g_ply_title), "%s", it->title);
			g_resume_ms = progress_get(g_cur_bvid, g_cur_cid, NULL);
			fill(0, 0, FBW, FBH, 0x000000);
			text(20, FBH / 2 - 20, TR(S_LOADING), C_DIM, 2);
			bak_present();
			mr = win_mf_play(vurl, aurl);
			if (mr == 2) {
				/* quality switched from the overlay: resolve again and replay */
				free(vurl); vurl = NULL; free(aurl); aurl = NULL;
				fill(0, 0, FBW, FBH, 0x000000);
				text(20, FBH / 2 - 20, TR(S_RESOLVE), C_DIM, 2);
				bak_present();
#ifdef PLAT_WIN
				if (it->is_pgc) vurl = pgc_play_urls_ui(it->ep_id, it->bvid, g_cur_cid, &aurl);
				else vurl = play_urls_ui(it->bvid, g_cur_cid, &aurl);
				if (g_resolve_cancel) { g_resolve_cancel = 0; mr = -1; break; }
#else
				if (it->is_pgc) vurl = pgc_play_urls(it->ep_id, it->bvid, g_cur_cid, &aurl);
				else vurl = play_urls(it->bvid, g_cur_cid, &aurl);
#endif
				if (!vurl) { mr = -1; break; }
				continue;
			}
			break;
		}
		if (mr == 3) {
			/* "详情" button in the player overlay */
			Item dit;
			free(vurl); free(aurl);
			memset(&dit, 0, sizeof dit);
			snprintf(dit.bvid, sizeof dit.bvid, "%s", it->bvid);
			snprintf(dit.title, sizeof dit.title, "%s", it->title);
			snprintf(dit.owner, sizeof dit.owner, "%s", it->owner);
			snprintf(dit.pic, sizeof dit.pic, "%s", it->pic);
			detail_open(&dit);
			bak_present();
			return 0;
		}
		if (mr == 0 || !g_ffmpeg_ok || mr < 0) {
			free(vurl); free(aurl);
			state = g_play_back;
			bak_present();
			return mr < 0 ? -1 : 0;
		}
	}
#endif

	fsz = (size_t)FBW * FBH * 4;
	frame = malloc(fsz);
	if (!frame) { free(vurl); free(aurl); state = g_play_back; return -1; }

#ifdef PLAT_WIN
	snprintf(cmd, sizeof(cmd),
		 FFMPEG " -loglevel error -re -user_agent \"%s\" -headers \"Referer: https://www.bilibili.com/\r\n\" -i \"%s\" -an "
		 "-vf \"scale=%d:%d:force_original_aspect_ratio=decrease,pad=%d:%d:(ow-iw)/2:(oh-ih)/2\" -pix_fmt bgra -f rawvideo - "
		 "2>NUL",
		 UA_D, vurl, FBW, FBH, FBW, FBH);
#else
	snprintf(cmd, sizeof(cmd),
		 FFMPEG " -loglevel error -re -user_agent '%s' -headers 'Referer: https://www.bilibili.com/\r\n' -i '%s' -an "
		 "-vf 'scale=%d:%d:force_original_aspect_ratio=decrease,pad=%d:%d:(ow-iw)/2:(oh-ih)/2' -pix_fmt bgra -f rawvideo - "
		 "2>/dev/null",
		 UA_D, vurl, FBW, FBH, FBW, FBH);
#endif

#ifndef PLAT_WIN
	if (aurl) {
		char acmd[2048];
		snprintf(acmd, sizeof(acmd),
			 FFMPEG " -loglevel error -re -user_agent '%s' -headers 'Referer: https://www.bilibili.com/\r\n' -i '%s' -vn -f alsa default >/dev/null 2>&1 &",
			 UA_D, aurl);
		if (system(acmd)) {}
	}
#endif

	vp = POPEN(cmd, PMODE);
	if (!vp) { free(frame); free(vurl); free(aurl); state = g_play_back; return -1; }

	t0 = nowsec();
	while (fread(frame, 1, fsz, vp) == fsz) {
		memcpy(FB, frame, fsz);
		bak_present();
		fc++;
		if ((fc & 63) == 0) {
			t1 = nowsec();
			fprintf(stderr, "\rframe %u %.1f fps", fc, fc / (t1 - t0 > 0.001 ? (t1 - t0) : 0.001));
		}
#ifdef PLAT_WIN
		if (_kbhit()) { _getch(); break; }
#else
		{
			struct pollfd p[1]; int r;
			p[0].fd = in_fd; p[0].events = POLLIN;
			r = poll(p, 1, 0);
			if (r > 0) {
				struct input_event ev[16]; int n = read(in_fd, ev, sizeof(ev)), k;
				if (n > 0) {
					n /= (int)sizeof(struct input_event);
					for (k = 0; k < n; k++)
						if (ev[k].type == EV_KEY && (ev[k].code == BTN_TOUCH || ev[k].code == BTN_MOUSE) && ev[k].value == 0) { fc = 0xffffffff; break; }
				}
				if (fc == 0xffffffff) break;
			}
		}
#endif
	}
	PCLOSE(vp);
	free(frame); free(vurl); free(aurl);
	state = g_play_back;
	bak_present();
	return 0;
#endif
}

/* ---------------- main loop ---------------- */
static int shot_mode, bench_mode, bench_n = 500;
static const char *shot_path;

#ifdef PLAT_ANDROID
static void draw_play_status(void)
{
	int y = 150;
	if (state != ST_PLAY) return;
	fill(0, 0, FBW, FBH, 0x000000);
	text_wrap(24, y, FBW - 48, rv_title[0] ? rv_title : "(no title)", C_FG, 2, 3);
	y += 3 * 32 + 20;
	fill(24, y, FBW - 48, 1, 0x2a3340);
	y += 22;

	if (g_play_err[0]) {
		text(24, y, TR(S_PLAYFAIL), 0xff6b6b, 2);
		y += 38;
		text_wrap(24, y, FBW - 48, g_play_err, 0xff9a9a, 1, 6);
		y += 6 * 16 + 20;
		text(24, y, TR(S_TAPBACK), C_DIM, 1);
		return;
	}
	if (rv_state == 1) {
		/* marquee dots, no timers needed: one more dot per frame */
		char lab[40], dots[6] = { 0 };
		int k, n, w;
		static int dot;
		snprintf(lab, sizeof(lab), "%s", rv_cancel ? TR(S_CANCEL) : TR(S_RESOLVE));
		dot = (dot + 1) % 5;
		for (k = 0; k < dot; k++) dots[k] = '.';
		n = (int)strlen(lab);
		w = n * 16 + dot * 16;
		text(FBW / 2 - w / 2, y, lab, C_ACC, 2);
		if (dot) text(FBW / 2 - w / 2 + n * 16, y, dots, C_ACC, 2);
		y += 44;
		text(24, y, rv_cancel ? TR(S_WAITDROP) : TR(S_TAPCANCEL), C_DIM, 1);
		return;
	}
	if (g_playing) {
		/* the video only fills the letterboxed part of the screen, so the rest
		 * must be plain black - the java control layer is the visible ui now */
		fill(0, 0, FBW, FBH, 0x000000);
		return;
	}
	text(24, y, "idle", C_DIM, 2);
}
#endif

#ifndef PLAT_ANDROID
/* ---------------- online update from GitHub releases ---------------- */
#if defined(PLAT_WIN) && (!defined(BILI_SELF_VERIFY) || BILI_SELF_VERIFY)
static int self_cert_pinned(const WCHAR *path);
static LONG self_wintrust(const WCHAR *path);
#endif
static char g_upd_tag[80], g_upd_name[140], g_upd_asset[160], g_upd_url[900], g_upd_when[48], g_upd_body[4096], g_upd_msg[220];
static unsigned long long g_upd_size, g_upd_time;
static int g_upd_ready;
static int g_upd_scroll, g_upd_nlines, g_upd_test, g_upd_test_open;
static const char *const g_gh_proxy_urls[2] = { "https://gh-proxy.org/", "https://gh-proxy.com/" };
static int g_upd_proxy_idx;
#define UPD_NOTES_Y 282
#define UPD_NOTES_W 1380
#define UPD_LINE_H 22

static void upd_layout_notes(char lines[128][180], int maxw)
{
	const char *p = g_upd_body;
	int nl = 0;
	char cur[180];
	int cl = 0, cx = 0;
	g_upd_nlines = 0;
	if (g_upd_test && !g_upd_test_open) {
		snprintf(lines[0], 180, "测试");
		g_upd_nlines = 1;
		return;
	}
	while (p && *p && nl < 128) {
		const char *save;
		char one[8]; int k = 0, w;
		unsigned cp;
		if (*p == '\r') { p++; continue; }
		if (*p == '\n') {
			cur[cl] = 0;
			snprintf(lines[nl++], 180, "%s", cur);
			cl = 0; cx = 0; p++;
			continue;
		}
		save = p;
		cp = u8next(&p);
		(void)cp;
		while (save < p && k < 7) one[k++] = *save++;
		one[k] = 0;
		w = text_w(one, 1);
		if (cx + w > maxw && cl > 0) {
			cur[cl] = 0;
			snprintf(lines[nl++], 180, "%s", cur);
			cl = 0; cx = 0;
			p = save - k;
			continue;
		}
		if (cl + k >= (int)sizeof(cur) - 1) {
			cur[cl] = 0;
			snprintf(lines[nl++], 180, "%s", cur);
			cl = 0; cx = 0;
		}
		memcpy(cur + cl, one, (size_t)k); cl += k;
		cx += w;
	}
	if (cl > 0 && nl < 128) {
		cur[cl] = 0;
		snprintf(lines[nl++], 180, "%s", cur);
	}
	if (nl == 0) { lines[0][0] = 0; nl = 1; }
	g_upd_nlines = nl;
}

static long long up_days(int y, unsigned m, unsigned d)
{
	int era, yoe, doy;
	if (m <= 2) y--;
	era = (y >= 0 ? y : y - 399) / 400;
	yoe = y - era * 400;
	doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	return (long long)era * 146097 + (long long)(yoe * 365 + yoe / 4 - yoe / 100) + doy - 719468;
}

static unsigned long long up_iso_epoch(const char *s)
{
	int y, m, d, hh, mm, ss;
	if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mm, &ss) != 6) return 0;
	return (unsigned long long)(up_days(y, (unsigned)m, (unsigned)d) * 86400LL + hh * 3600 + mm * 60 + ss);
}

static unsigned long long up_mtime(const char *path)
{
#ifdef PLAT_WIN
	WIN32_FILE_ATTRIBUTE_DATA fa;
	if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa)) return 0;
	{
		ULARGE_INTEGER u; u.LowPart = fa.ftLastWriteTime.dwLowDateTime; u.HighPart = fa.ftLastWriteTime.dwHighDateTime;
		if (u.QuadPart < 116444736000000000ULL) return 0;
		return (unsigned long long)((u.QuadPart - 116444736000000000ULL) / 10000000ULL);
	}
#else
	return 0;
#endif
}

static int up_ver_parts(const char *s, int *out, int maxn)
{
	int n = 0;
	const char *p = s ? s : "";
	while (*p && n < maxn) {
		while (*p && (*p < '0' || *p > '9')) p++;
		if (!*p) break;
		{
			unsigned long v = 0;
			while (*p >= '0' && *p <= '9') { if (v < 100000000UL) v = v * 10 + (unsigned long)(*p - '0'); p++; }
			out[n++] = (int)v;
		}
	}
	return n;
}

/* compare numeric segments: gui-21 < gui-22, Release 1.0 < Release 1.0.1, 1.0 == 1.0.0 */
static int up_ver_cmp(const char *remote, const char *local)
{
	int a[8], b[8], na, nb, i, m;
	na = up_ver_parts(remote, a, 8);
	nb = up_ver_parts(local, b, 8);
	if (!na || !nb) return 0;
	m = na > nb ? na : nb;
	for (i = 0; i < m; i++) {
		int x = i < na ? a[i] : 0;
		int y = i < nb ? b[i] : 0;
		if (x != y) return x > y ? 1 : -1;
	}
	return 0;
}

/* tag prefix scheme, e.g. gui-21 -> "gui", Release 1.0 -> "release", v1.0 -> "v" */
static void up_ver_prefix(const char *s, char *out, size_t cap)
{
	const char *p = s ? s : "";
	size_t n = 0;
	while (*p && (*p < '0' || *p > '9')) {
		if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) {
			if (n + 1 < cap) out[n++] = (char)((*p >= 'A' && *p <= 'Z') ? *p - 'A' + 'a' : *p);
		}
		p++;
	}
	out[n] = 0;
}

/* compile timestamp of this exe, used only when tag naming scheme changes */
static unsigned long long up_build_epoch(void)
{
	static const char *mons[12] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
	char mb[8] = {0}; int day = 1, year = 2026, hh = 0, mm = 0, ss = 0, i, mo = 0;
	if (sscanf(__DATE__, "%7s %d %d", mb, &day, &year) != 3) return 0;
	if (sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss) != 3) return 0;
	for (i = 0; i < 12; i++) if (!strncmp(mb, mons[i], 3)) { mo = i + 1; break; }
	if (!mo) return 0;
	return (unsigned long long)(up_days(year, (unsigned)mo, (unsigned)day) * 86400LL + hh * 3600 + mm * 60 + ss);
}

static void update_check(void)
{
#ifdef PLAT_WIN
	char url[256];
	char *js = NULL;
	char exe[MAX_PATH];
	size_t n = 0;
	unsigned char *raw;
	g_upd_ready = 0; g_upd_tag[0] = g_upd_name[0] = g_upd_asset[0] = g_upd_url[0] = g_upd_body[0] = g_upd_msg[0] = 0;
	g_upd_size = 0; g_upd_time = 0;
	g_upd_scroll = 0; g_upd_nlines = 0; g_upd_test = 0; g_upd_test_open = 0;
	g_upd_proxy_idx = -1;
	show_loading(LX("正在检查 GitHub 更新...", "Checking GitHub update..."));
	{
		char orig[512], full[700];
		char zhdr[] = "Accept: application/vnd.github+json\r\nUser-Agent: the-damn-small-bili\r\nCache-Control: no-cache\r\nPragma: no-cache\r\n";
		int is_cn = 0, used_proxy = -1, timed_out = 0;
		ULONGLONG deadline = GetTickCount64() + 5000ULL;
		/* lightweight geo check via Bilibili (reachable in mainland), max 1.1s */
		{
			size_t zn = 0;
			unsigned char *z = win_http_ua_to("https://api.bilibili.com/x/web-interface/zone",
				"User-Agent: the-damn-small-bili\r\n", &zn, UA_D, 1100);
			if (z) {
				const char *zs = (const char *)z;
				if (strstr(zs, "\"country_code\":86") || strstr(zs, "\"country\":\"中国\"")) is_cn = 1;
				free(z);
			}
		}
		snprintf(orig, sizeof orig, "https://api.github.com/repos/xiaowu152/the-damn-small-bili/releases/latest?t=%lu", (unsigned long)time(NULL));
		for (int attempt = 0; attempt < 3 && !raw; attempt++) {
			ULONGLONG now = GetTickCount64();
			DWORD rem;
			int use = -1;
			if (now >= deadline) { timed_out = 1; break; }
			if (is_cn) use = attempt == 0 ? 0 : (attempt == 1 ? 1 : -1);
			else use = attempt == 0 ? -1 : (attempt == 1 ? 0 : 1);
			rem = (DWORD)(deadline - now);
			if (attempt < 2 && rem > 2000) rem = 2000;
			if (use >= 0) snprintf(full, sizeof full, "%s%s", g_gh_proxy_urls[use], orig);
			else snprintf(full, sizeof full, "%s", orig);
			raw = win_http_ua_to(full, zhdr, &n, UA_M, rem);
			if (raw && !strstr((char *)raw, "\"tag_name\"")) {
				/* proxy returned an error page; try next path */
				free(raw); raw = NULL;
				continue;
			}
			if (raw) used_proxy = use;
		}
		if (!raw) {
			snprintf(g_upd_msg, sizeof g_upd_msg, "%s", timed_out ? LX("连接超时（5 秒），检查网络后再试", "Timed out after 5 seconds. Check network and retry.") : LX("连不上 GitHub，检查网络后再试", "Cannot reach GitHub. Try again later."));
			state = ST_UPDATE; return;
		}
		g_upd_proxy_idx = used_proxy >= 0 ? used_proxy : (is_cn ? 0 : -1);
	}
	js = (char *)raw;
	{
		long long ghcode = jnum(js, "code", 0);
		int has_tag = strstr(js, "\"tag_name\"") != NULL;
		int has_msg = strstr(js, "\"message\"") != NULL;
		if (ghcode > 0 || (!has_tag && has_msg)) {
			char *m = jstr(js, "message", 0);
			if (m && m[0]) snprintf(g_upd_msg, sizeof g_upd_msg, "%s: %s", LX("GitHub 返回错误", "GitHub API error"), m);
			else snprintf(g_upd_msg, sizeof g_upd_msg, "%s", LX("GitHub 返回错误", "GitHub API error"));
			free(m); free(js); state = ST_UPDATE; return;
		}
	}
	{
		char *t = jstr(js, "tag_name", 0); if (t) { snprintf(g_upd_tag, sizeof g_upd_tag, "%s", t); free(t); }
		t = jstr(js, "name", 0); if (t) { snprintf(g_upd_name, sizeof g_upd_name, "%s", t); free(t); }
		t = jstr(js, "body", 0);
		if (t) {
			const char *q = t;
			snprintf(g_upd_body, sizeof g_upd_body, "%s", t);
			if (!strncmp(q, "\xEF\xBB\xBF", 3)) q += 3;
			while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
			g_upd_test = !strncmp(q, "\xE6\xB5\x8B\xE8\xAF\x95", 6); /* starts with 测试 */
			free(t);
		}
		t = jstr(js, "published_at", 0); if (t) { g_upd_time = up_iso_epoch(t); snprintf(g_upd_when, sizeof g_upd_when, "%.16s", t); free(t); }
	}
	/* pick a Windows executable asset; ignore non-exe assets (source zip, linux bins, etc.) */
	{
		const char *ap = strstr(js, "\"assets\":");
		if (ap) {
			const char *q = strchr(ap, '[');
			if (q) q++;
			int best = 0;
			while (q && *q) {
				const char *st, *en; int len; char *buf, *nm = NULL, *du = NULL, *ua = NULL;
				while (*q && *q != '{' && *q != ']') q++;
				if (*q != '{') break;
				st = q; en = json_obj_end(st); len = (int)(en - st);
				if (len <= 0 || len > 60000) break;
				buf = (char *)malloc((size_t)len + 1); if (!buf) break;
				memcpy(buf, st, (size_t)len); buf[len] = 0;
				nm = jstr(buf, "name", 0);
				du = jstr(buf, "browser_download_url", 0);
				ua = jstr(buf, "updated_at", 0);
				if (nm && du) {
					size_t nl = strlen(nm);
					int isexe = (nl >= 4 && (!strcmp(nm + nl - 4, ".exe") || !strcmp(nm + nl - 4, ".EXE")));
					if (isexe) {
						int pref = (strstr(nm, "win") || strstr(nm, "Win")) ? 2 : 1;
						if (!g_upd_asset[0] || pref > best) {
							best = pref;
							snprintf(g_upd_asset, sizeof g_upd_asset, "%s", nm);
							snprintf(g_upd_url, sizeof g_upd_url, "%s", du);
							g_upd_size = (unsigned long long)jnum(buf, "size", 0);
							if (ua) { unsigned long long ut = up_iso_epoch(ua); if (ut && (!g_upd_time || ut > g_upd_time)) g_upd_time = ut; }
						}
					}
				}
				free(nm); free(du); free(ua); free(buf);
				q = (const char *)en;
				while (*q == ',' || *q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
				if (*q == ']') break;
			}
			/* reset static selector state next call */
		}
	}
	if (!g_upd_asset[0] || !g_upd_url[0]) {
		snprintf(g_upd_msg, sizeof g_upd_msg, LX("GitHub 最新版本没有上传 Windows 的 .exe 安装包，所以不更新。", "Latest GitHub release has no Windows .exe asset. Nothing to update."));
		free(js); state = ST_UPDATE; return;
	}
	if (g_upd_proxy_idx >= 0 && !strncmp(g_upd_url, "https://github.com/", 19)) {
		char pu[1000];
		snprintf(pu, sizeof pu, "%s%s", g_gh_proxy_urls[g_upd_proxy_idx], g_upd_url);
		snprintf(g_upd_url, sizeof g_upd_url, "%s", pu);
	}
	if (!GetModuleFileNameA(NULL, exe, MAX_PATH)) exe[0] = 0;
	{
		int cmp = up_ver_cmp(g_upd_tag, APP_VER);
		char pr[24], pl[24];
		int is_new = 0;
		up_ver_prefix(g_upd_tag, pr, sizeof pr);
		up_ver_prefix(APP_VER, pl, sizeof pl);
		if (cmp > 0) {
			is_new = 1;
		} else if (cmp < 0) {
			/* same scheme: remote number really is older (stale cache / re-tag) -> no downgrade.
			   different scheme (e.g. gui-21 -> Release 1.0): fall back to release publish time vs build time. */
			if (strcmp(pr, pl) != 0) {
				unsigned long long be = up_build_epoch();
				is_new = (be && g_upd_time && g_upd_time > be + 60ULL);
			}
		} else {
			/* equal version: if scheme differs and this release was published after our build, accept */
			if (strcmp(pr, pl) != 0) {
				unsigned long long be = up_build_epoch();
				is_new = (be && g_upd_time && g_upd_time > be + 60ULL);
			}
		}
		if (!is_new) {
			snprintf(g_upd_msg, sizeof g_upd_msg, LX("已经是最新版（当前 %s）。", "Already up to date (current: %s)."), APP_VER);
			free(js); state = ST_UPDATE; return;
		}
	}
	g_upd_ready = 1;
	free(js);
	state = ST_UPDATE;
#else
	g_upd_ready = 0;
	snprintf(g_upd_msg, sizeof g_upd_msg, "%s", LX("在线更新目前仅 Windows 桌面版支持。", "Online update is available on Windows desktop build."));
	state = ST_UPDATE;
#endif
}

static void draw_update(void)
{
	int en = g_lang >= 3, i, y;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("在线更新", "Software Update"), C_FG, 1);
	if (g_upd_ready) {
		fill(16, 60, FBW - 32, 178, C_CARD);
		fill(16, 60, 6, 178, C_ACC);
		text(32, 74, LX("发现 GitHub 新版本", "New version on GitHub"), C_ACC, 2);
		{
			char tb[220], tt[220];
			snprintf(tt, sizeof tt, "%s  %s", g_upd_tag, g_upd_name);
			utf8_snip(tt, tb, 42);
			text(32, 106, tb, C_FG, 1);
		}
		{
			char tb[220];
			snprintf(tb, sizeof tb, "%s  %.16s", LX("发布时间", "Published"), g_upd_when);
			text(32, 130, tb, C_DIM, 1);
			snprintf(tb, sizeof tb, "%s  %.1f MB", LX("安装包", "Package"), (double)g_upd_size / 1048576.0);
			text(32, 152, tb, C_DIM, 1);
			utf8_snip(g_upd_asset, tb, 44);
			text(32, 174, tb, C_FG, 1);
		}
		text(32, 198, LX("下载完成后自动替换当前 exe 并重启", "Download replaces the current exe after restart."), C_DIM, 1);
		text(20, 256, LX("更新说明", "Release notes"), C_DIM, 1);
		{
			static char nl[128][180];
			int vy0 = UPD_NOTES_Y, vy1 = FBH - 150, lh = UPD_LINE_H;
			int maxl = (vy1 - vy0) / lh;
			int totalh, maxsc, first, k;
			upd_layout_notes(nl, FBW - 40);
			totalh = g_upd_nlines * lh;
			maxsc = totalh - (vy1 - vy0);
			if (maxsc < 0) maxsc = 0;
			if (g_upd_scroll > maxsc) g_upd_scroll = maxsc;
			if (g_upd_scroll < 0) g_upd_scroll = 0;
			first = g_upd_scroll / lh;
			for (k = 0, y = vy0; k < maxl && first + k < g_upd_nlines; k++)
				text(g_upd_test && !g_upd_test_open ? (FBW - text_w("测试", 2)) / 2 : 20, y + k * lh, nl[first + k], C_FG, g_upd_test && !g_upd_test_open ? 2 : 1);
			if (g_upd_nlines > maxl) {
				int track = vy1 - vy0;
				int th = track * maxl / g_upd_nlines;
				int tp = maxsc > 0 ? (track - th) * g_upd_scroll / maxsc : 0;
				fill(FBW - 12, vy0, 4, track, C_CARD);
				fill(FBW - 12, vy0 + tp, 4, th < 20 ? 20 : th, C_ACC);
			}
		}
		fill(20, FBH - 142, FBW - 40, 52, C_ACC);
		{
			const char *lb = LX("下载并立即更新", "Download and update now");
			text((FBW - text_w(lb, 2)) / 2, FBH - 126, lb, 0xffffff, 2);
		}
		fill(20, FBH - 78, FBW - 40, 46, C_SEL);
		{
			const char *lb = LX("取消", "Cancel");
			text((FBW - text_w(lb, 1)) / 2, FBH - 64, lb, C_FG, 1);
		}
	} else {
		{
			int tw = text_w(g_upd_msg, 1);
			int ty = FBH / 2 - 40, lines = 1;
			if (tw > FBW - 40) lines = 2;
			text_wrap((FBW - (tw > FBW - 40 ? FBW - 40 : tw)) / 2, ty, FBW - 40, g_upd_msg, C_FG, 1, 3);
			(void)lines;
		}
		fill(20, FBH - 90, FBW - 40, 46, C_SEL);
		{
			const char *lb = LX("返回", "Back");
			text((FBW - text_w(lb, 1)) / 2, FBH - 76, lb, C_FG, 1);
		}
	}
}

#ifdef PLAT_WIN
static int update_dl_file(const char *url, const char *path)
{
	HINTERNET hi = NULL, hu = NULL;
	FILE *f = NULL;
	static unsigned char tmp[65536];
	DWORD got = 0, st = 0, sl = sizeof(st);
	unsigned long long total = 0, total_hint = 0;
	int rc = -1;
	hi = InternetOpenA(UA_D, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
	if (!hi) return -1;
	wininet_to(hi);
	hu = InternetOpenUrlA(hi, url, "Accept: application/octet-stream\r\nUser-Agent: the-damn-small-bili\r\n",
			      (DWORD)-1L, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
	if (!hu) { InternetCloseHandle(hi); return -1; }
	wininet_to(hu);
	HttpQueryInfoA(hu, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &st, &sl, NULL);
	if (st != 200 && st != 206) { InternetCloseHandle(hu); InternetCloseHandle(hi); return -2; }
	{
		char cl[64]; DWORD cln = sizeof cl;
		if (HttpQueryInfoA(hu, HTTP_QUERY_CONTENT_LENGTH, cl, &cln, NULL)) total_hint = (unsigned long long)_atoi64(cl);
	}
	{
		DWORD rt = 15000;
		InternetSetOptionA(hu, INTERNET_OPTION_RECEIVE_TIMEOUT, &rt, sizeof rt);
	}
	f = fopen(path, "wb");
	if (!f) { InternetCloseHandle(hu); InternetCloseHandle(hi); return -3; }
	rc = 0;
	for (;;) {
		BOOL rok;
		if (g_quit) { rc = -9; break; }
		ui_pump();
		rok = InternetReadFile(hu, tmp, (DWORD)sizeof tmp, &got);
		if (!rok) { rc = -6; break; }
		if (got == 0) break;
		if (fwrite(tmp, 1, got, f) != got) { rc = -4; break; }
		total += got;
		if ((total & 0x7ffff) < 0x10000) {
			char msg[128];
			double pct = total_hint ? (double)total * 100.0 / (double)total_hint : -1.0;
			fill(0, 0, FBW, FBH, C_BG);
			text((FBW - text_w(LX("正在下载更新...", "Downloading update..."), 2)) / 2, 280, LX("正在下载更新...", "Downloading update..."), C_FG, 2);
			if (pct >= 0) snprintf(msg, sizeof msg, "%.1f MB / %.1f MB  %.0f%%", (double)total / 1048576.0, (double)total_hint / 1048576.0, pct);
			else snprintf(msg, sizeof msg, "%.1f MB", (double)total / 1048576.0);
			text((FBW - text_w(msg, 1)) / 2, 340, msg, C_DIM, 1);
			fill(60, 380, FBW - 120, 10, C_SEL);
			if (pct > 0) { int fw = (int)((FBW - 120) * pct / 100.0); if (fw > FBW - 120) fw = FBW - 120; fill(60, 380, fw, 10, C_ACC); }
			text((FBW - text_w(g_upd_asset, 1)) / 2, 410, g_upd_asset, C_DIM, 1);
			bak_present();
		}
	}
	if (rc == 0 && total < 65536) rc = -5;
	if (rc == 0 && total_hint && total != total_hint) rc = -7;
	if (rc == 0 && g_upd_size && total != g_upd_size) rc = -7;
	fclose(f);
	InternetCloseHandle(hu);
	InternetCloseHandle(hi);
	return rc;
}

#if !defined(BILI_SELF_VERIFY) || BILI_SELF_VERIFY
static DWORD g_upd_verify_err;
static int self_trust_acceptable(LONG st)
{
	DWORD e = (DWORD)st;
	if (e == 0) return 1;
	/* pinned above, so chain/trust errors from the self-signed root are expected */
	if (e == 0x800B0109UL || e == 0x800B0107UL || e == 0x800B0101UL || e == 0x800B0004UL || e == 0x800B010AUL) return 1;
	return 0;
}
static int update_pkg_signed(const char *path)
{
	WCHAR wp[MAX_PATH]; LONG st;
	g_upd_verify_err = 0;
	if (MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH) <= 0) { g_upd_verify_err = 0xFFFFFF01UL; return 0; }
	if (!self_cert_pinned(wp)) { g_upd_verify_err = 0xFFFFFF02UL; return 0; }
	st = self_wintrust(wp);
	if (self_trust_acceptable(st)) return 1;
	g_upd_verify_err = (DWORD)st;
	return 0;
}
#endif

static void update_apply(void)
{
	char tmpdir[MAX_PATH], newp[MAX_PATH + 80], exe[MAX_PATH], bat[MAX_PATH + 80], cmd[MAX_PATH * 2 + 160];
	FILE *f; unsigned char mz[2] = {0, 0};
	int rc;
	GetTempPathA(MAX_PATH, tmpdir);
	snprintf(newp, sizeof newp, "%sthe-damn-small-bili-update.exe", tmpdir);
	snprintf(bat, sizeof bat, "%sbili-update.bat", tmpdir);
	DeleteFileA(newp);
	rc = update_dl_file(g_upd_url, newp);
	if (rc != 0 && g_upd_proxy_idx >= 0) {
		/* one retry for transient proxy / truncated transfer */
		DeleteFileA(newp);
		rc = update_dl_file(g_upd_url, newp);
	}
	if (rc != 0) {
		DeleteFileA(newp);
		snprintf(g_upd_msg, sizeof g_upd_msg, LX("下载失败或不完整，检查网络后重试。", "Download failed or was incomplete. Check the network and retry."));
		g_upd_ready = 0;
		return;
	}
	f = fopen(newp, "rb");
	if (f) { if (fread(mz, 1, 2, f) != 2) mz[0] = 0; fclose(f); }
	if (mz[0] != 'M' || mz[1] != 'Z') {
		DeleteFileA(newp);
		snprintf(g_upd_msg, sizeof g_upd_msg, LX("下载到的不是 Windows exe，已取消更新。", "Downloaded file is not a Windows exe. Update cancelled."));
		g_upd_ready = 0;
		return;
	}
#if !defined(BILI_SELF_VERIFY) || BILI_SELF_VERIFY
	if (!update_pkg_signed(newp)) {
		DWORD ve = g_upd_verify_err;
		DeleteFileA(newp);
		snprintf(g_upd_msg, sizeof g_upd_msg, LX("更新包签名校验失败（0x%08lX），已取消更新；请从官方仓库重新下载。", "Update package signature check failed (0x%08lX); update cancelled. Download again from the official repo."), (unsigned long)ve);
		g_upd_ready = 0;
		return;
	}
#endif
	if (!GetModuleFileNameA(NULL, exe, MAX_PATH)) { snprintf(g_upd_msg, sizeof g_upd_msg, "%s", LX("无法获取当前 exe 路径", "Cannot get current exe path")); g_upd_ready = 0; return; }
	f = fopen(bat, "wb");
	if (!f) { snprintf(g_upd_msg, sizeof g_upd_msg, "%s", LX("无法写入更新脚本", "Cannot write update script")); g_upd_ready = 0; return; }
	fprintf(f, "@echo off\r\n");
	fprintf(f, "ping 127.0.0.1 -n 3 >nul\r\n");
	fprintf(f, "set i=0\r\n");
	fprintf(f, ":loop\r\n");
	fprintf(f, "move /Y \"%s\" \"%s\" >nul 2>&1\r\n", newp, exe);
	fprintf(f, "if not exist \"%s\" goto run\r\n", newp);
	fprintf(f, "set /a i+=1\r\n");
	fprintf(f, "if %%i%% GEQ 20 goto run\r\n");
	fprintf(f, "ping 127.0.0.1 -n 2 >nul\r\n");
	fprintf(f, "goto loop\r\n");
	fprintf(f, ":run\r\n");
	fprintf(f, "start \"\" \"%s\"\r\n", exe);
	fprintf(f, "del \"%%~f0\"\r\n");
	fclose(f);
	snprintf(cmd, sizeof cmd, "cmd.exe /c \"\"%s\"\"", bat);
	{
		STARTUPINFOA si; PROCESS_INFORMATION pi;
		ZeroMemory(&si, sizeof si); si.cb = sizeof si;
		ZeroMemory(&pi, sizeof pi);
		if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
			snprintf(g_upd_msg, sizeof g_upd_msg, "%s", LX("无法启动更新脚本，请检查杀毒软件是否拦截", "Cannot start update script; check whether antivirus blocked it"));
			g_upd_ready = 0;
			return;
		}
		CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
	}
	g_quit = 1;
	if (g_wnd) PostMessageA(g_wnd, WM_CLOSE, 0, 0);
}
#else
static void update_apply(void) {}
#endif

static int update_tap(int sx, int sy)
{
	if (sy < 44 && sx < 60) { state = g_upd_back; return 1; }
	if (g_upd_ready) {
		if (g_upd_test && sy >= UPD_NOTES_Y && sy < FBH - 150) {
			g_upd_test_open = !g_upd_test_open;
			g_upd_scroll = 0;
			return 1;
		}
		if (sy >= FBH - 142 && sy < FBH - 90) { update_apply(); return 1; }
		if (sy >= FBH - 78 && sy < FBH - 32) { state = g_upd_back; return 1; }
	} else {
		if (sy >= FBH - 90 && sy < FBH - 44) { state = g_upd_back; return 1; }
	}
	return 1;
}
#endif

#ifndef PLAT_ANDROID
static const char *const LANG_NAMES[6] = { "简体中文", "繁體中文（中國台灣）", "繁體中文（中國香港）", "English", "日本語", "한국어" };

static void lang_save(int v)
{
	char p[512]; FILE *f = NULL;
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	if (ad && *ad) { snprintf(p, sizeof(p), "%s\\dmsbili.lang", ad); f = fopen(p, "w"); }
	if (!f) f = fopen("dmsbili.lang", "w");
#else
	const char *h = getenv("HOME");
	if (h && *h) { snprintf(p, sizeof(p), "%s/.dmsbili.lang", h); f = fopen(p, "w"); }
#endif
	if (f) { fprintf(f, "%d %d %d %d %d %d %d\n", v, g_spd_unlock, g_home_hot, g_dm_show, g_dl_qn, g_dl_conc, g_hw_decode); fclose(f); }
}

static int lang_load(void)
{
	char p[512]; FILE *f = NULL; int v = -1;
#ifdef PLAT_WIN
	const char *ad = getenv("APPDATA");
	if (ad && *ad) { snprintf(p, sizeof(p), "%s\\dmsbili.lang", ad); f = fopen(p, "r"); }
	if (!f) f = fopen("dmsbili.lang", "r");
#else
	const char *h = getenv("HOME");
	if (h && *h) { snprintf(p, sizeof(p), "%s/.dmsbili.lang", h); f = fopen(p, "r"); }
#endif
	if (f) {
		int u = 0, hh = 0, dm = 1, dq = 64, dc = 2, hw = 1;
		if (fscanf(f, "%d", &v) != 1) v = -1;
		if (fscanf(f, "%d", &u) == 1) g_spd_unlock = u ? 1 : 0;
		if (fscanf(f, "%d", &hh) == 1) g_home_hot = hh ? 1 : 0;
		if (fscanf(f, "%d", &dm) == 1) g_dm_show = dm ? 1 : 0;
		if (fscanf(f, "%d", &dq) == 1) {
			if (dq != 16 && dq != 32 && dq != 64 && dq != 80) dq = 64;
			g_dl_qn = dq;
		}
		if (fscanf(f, "%d", &dc) == 1) {
			if (dc != 1 && dc != 2 && dc != 4) dc = 2;
			g_dl_conc = dc;
		}
		if (fscanf(f, "%d", &hw) == 1) g_hw_decode = hw ? 1 : 0;
		fclose(f);
	}
	if (v < 0 || v > 5) v = -1;
	return v;
}

static void open_lang_sheet(int with_close) { g_lang_sheet = 1; g_lang_close = with_close; g_about_sheet = 0; }

/* compact settings grid that always fits a 16:9 window (old vertical sheet overflowed and hid the Close button) */
static void sheet_metrics(int *top, int *ph)
{
	int h = 48 + 3 * 46 + 6 + 4 * 46 + 6 + 40 + 14;
	if (h > FBH - 12) h = FBH - 12;
	if (h < 80) h = 80;
	*ph = h;
	*top = (FBH - h) / 2;
}

static void sheet_cell(int row, int col, int cols, int y0, int *x, int *y, int *w, int *h)
{
	int pad = 24, gap = 8;
	int cw = (FBW - 2 * pad - gap * (cols - 1)) / cols;
	if (cw < 50) cw = 50;
	*x = pad + col * (cw + gap);
	*y = y0 + row * 46;
	*w = cw;
	*h = 40;
}

static void sheet_lang_rect(int i, int top, int *x, int *y, int *w, int *h)
{
	sheet_cell(i / 2, i % 2, 2, top + 46, x, y, w, h);
}

static void sheet_opt_rect(int i, int top, int *x, int *y, int *w, int *h)
{
	int y0 = top + 46 + 3 * 46 + 6;
	sheet_cell(i / 2, i % 2, 2, y0, x, y, w, h);
}

static void sheet_bottom_rect(int right, int top, int *x, int *y, int *w, int *h)
{
	int y0 = top + 46 + 3 * 46 + 6 + 4 * 46 + 6;
	if (!right) { sheet_cell(0, 0, 2, y0, x, y, w, h); return; }
	if (!g_lang_close) { *x = 0; *y = 0; *w = 0; *h = 0; return; }
	sheet_cell(0, 1, 2, y0, x, y, w, h);
}

static void draw_about_sheet(void)
{
	int ph = 308, top;
	char line[260];
	if (ph > FBH - 20) ph = FBH - 20;
	top = (FBH - ph) / 2;
	fill(0, 0, FBW, FBH, 0x0e1116);
	fill(20, top, FBW - 40, ph, 0x12181f);
	fill(20, top, FBW - 40, 2, C_ACC);
	text(32, top + 16, LX("关于 / About", "About"), C_FG, 1);
	fill(32, top + 44, FBW - 64, 1, C_SEL);
	text(32, top + 60, "the-damn-small-bili", C_ACC, 1);
	snprintf(line, sizeof line, "%s" APP_VER "  (%s)", LX("版本：", "Version: "), APP_DATE);
	text(32, top + 86, line, C_FG, 1);
	snprintf(line, sizeof line, "%s", LX("平台：Windows 7 x86 / 桌面窗口版", "Platform: Windows 7 x86 desktop"));
	text(32, top + 110, line, C_FG, 1);
	text(32, top + 134, LX("作者：xiaowu152", "Author: xiaowu152"), C_FG, 1);
	snprintf(line, sizeof line, "%s%s", LX("仓库：", "Repo: "), "github.com/xiaowu152/the-damn-small-bili");
	text(32, top + 158, line, C_DIM, 1);
	snprintf(line, sizeof line, "%s", LX("窗口标题栏也会显示当前版本号。", "The window title also shows the current version."));
	text(32, top + 184, line, C_DIM, 1);
	text(32, top + 208, LX("合规提示：不推荐在中国大陆地区安装。", "Notice: not recommended in mainland China."), 0xffd166, 1);
	{
		int bx = 32, by = top + ph - 58, bw = FBW - 64, bh = 40, w;
		const char *bt = LX("返回设置", "Back to Settings");
		fill(bx, by, bw, bh, C_SEL);
		w = text_w(bt, 1);
		text(bx + (bw - w) / 2, by + 12, bt, C_FG, 1);
	}
}

static void draw_lang_sheet(void)
{
	int top, ph, i;
	if (g_about_sheet) { draw_about_sheet(); return; }
	sheet_metrics(&top, &ph);
	fill(0, 0, FBW, FBH, 0x0e1116);
	fill(20, top, FBW - 40, ph, 0x12181f);
	fill(20, top, FBW - 40, 2, C_ACC);
	{
		char hdr[64];
		snprintf(hdr, sizeof hdr, "%s · " APP_VER, TR(S_SETTINGS));
		text(28, top + 16, hdr, C_FG, 1);
	}
	if (g_lang >= 0 && g_lang < 6) {
		int w = text_w(LANG_NAMES[g_lang], 1);
		text(FBW - 28 - w, top + 16, LANG_NAMES[g_lang], C_DIM, 1);
	}
	for (i = 0; i < 6; i++) {
		int x, y, w, h, on = (i == g_lang), tw;
		sheet_lang_rect(i, top, &x, &y, &w, &h);
		fill(x, y, w, h, on ? 0x14232b : C_CARD);
		fill(x, y, 3, h, on ? C_ACC : C_SEL);
		tw = text_w(LANG_NAMES[i], 1);
		text(x + (w - tw) / 2, y + 12, LANG_NAMES[i], on ? C_ACC : C_FG, 1);
	}
	{
		const char *labels[7];
		char lb4[64], lb5[64];
		labels[0] = g_spd_unlock ? LX("200x倍速：开", "200x speed: ON") : LX("200x倍速：关（限2x）", "200x speed: OFF (2x max)");
		labels[1] = g_home_hot ? LX("启动页：热门", "Start page: Hot") : LX("启动页：推荐", "Start page: For you");
		labels[2] = g_dm_show ? LX("默认弹幕：开", "Danmaku: ON") : LX("默认弹幕：关", "Danmaku: OFF");
		labels[3] = LX("检查在线更新", "Check update");
		snprintf(lb4, sizeof lb4, LX("下载并发：%d", "Downloads at once: %d"), g_dl_conc);
		labels[4] = lb4;
		snprintf(lb5, sizeof lb5, LX("默认下载清晰度：%s", "Default download quality: %s"), qn_label(g_dl_qn));
		labels[5] = lb5;
		labels[6] = g_hw_decode ? LX("视频解码：硬解", "Video decode: Hardware") : LX("视频解码：软解", "Video decode: Software");
		for (i = 0; i < 7; i++) {
			int x, y, w, h, on = (i == 0) ? g_spd_unlock : (i == 1) ? g_home_hot : (i == 2) ? g_dm_show : (i == 4) ? (g_dl_conc > 1) : (i == 6) ? g_hw_decode : 0, tw;
			sheet_opt_rect(i, top, &x, &y, &w, &h);
			fill(x, y, w, h, on ? 0x14232b : C_CARD);
			fill(x, y, 3, h, on ? C_ACC : C_SEL);
			tw = text_w(labels[i], 1);
			text(x + (w - tw) / 2, y + 12, labels[i], on ? C_ACC : C_FG, 1);
		}
	}
	{
		int x, y, w, h, tw;
		sheet_bottom_rect(0, top, &x, &y, &w, &h);
		fill(x, y, w, h, C_CARD);
		fill(x, y, 3, h, C_ACC);
		tw = text_w(LX("关于 / 版本", "About / Version"), 1);
		text(x + (w - tw) / 2, y + 12, LX("关于 / 版本", "About / Version"), C_FG, 1);
		sheet_bottom_rect(1, top, &x, &y, &w, &h);
		if (w > 0) {
			fill(x, y, w, h, C_SEL);
			tw = text_w(TR(S_CLOSE), 1);
			text(x + (w - tw) / 2, y + 12, TR(S_CLOSE), C_FG, 1);
		}
	}
}

/* returns 1 when the tap was eaten by the sheet */
static int lang_sheet_tap(int sx, int sy)
{
	int top, ph, i;
	if (!g_lang_sheet) return 0;
	if (g_about_sheet) { g_about_sheet = 0; return 1; }
	sheet_metrics(&top, &ph);
	for (i = 0; i < 6; i++) {
		int x, y, w, h;
		sheet_lang_rect(i, top, &x, &y, &w, &h);
		if (sx >= x && sx < x + w && sy >= y && sy < y + h) {
			g_lang = i; g_lang_sheet = 0; lang_save(i);
			return 1;
		}
	}
	for (i = 0; i < 7; i++) {
		int x, y, w, h;
		sheet_opt_rect(i, top, &x, &y, &w, &h);
		if (sx >= x && sx < x + w && sy >= y && sy < y + h) {
			if (i == 0) {
				g_spd_unlock = !g_spd_unlock;
				if (!g_spd_unlock && g_speed > 2.0) g_speed = 2.0;
				lang_save(g_lang);
			} else if (i == 1) {
				g_home_hot = !g_home_hot;
				lang_save(g_lang);
			} else if (i == 2) {
				g_dm_show = !g_dm_show;
				lang_save(g_lang);
			} else if (i == 3) {
				g_upd_back = state;
				g_lang_sheet = 0;
				update_check();
			} else if (i == 4) {
				g_dl_conc = g_dl_conc == 1 ? 2 : (g_dl_conc == 2 ? 4 : 1);
				lang_save(g_lang);
				dl_kick();
			} else if (i == 5) {
				g_dl_qn = next_play_qn(g_dl_qn);
				lang_save(g_lang);
			} else if (i == 6) {
				g_hw_decode = !g_hw_decode;
				lang_save(g_lang);
			}
			return 1;
		}
	}
	{
		int x, y, w, h;
		sheet_bottom_rect(0, top, &x, &y, &w, &h);
		if (sx >= x && sx < x + w && sy >= y && sy < y + h) { g_about_sheet = 1; return 1; }
		sheet_bottom_rect(1, top, &x, &y, &w, &h);
		if (w > 0 && sx >= x && sx < x + w && sy >= y && sy < y + h) { g_lang_sheet = 0; return 1; }
	}
	return 1;
}

#endif

static void draw_pgc_home(void)
{
	int i, y0 = 68, h = 78, gap = 10;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("番剧 / 影视", "Anime / PGC"), C_FG, 1);
	text(16, 48, LX("选择类型，查看番剧、电影、纪录片等", "Pick a type for anime, movies and more"), C_DIM, 1);
	for (i = 0; i < 5; i++) {
		int y = y0 + i * (h + gap);
		const char *lb = LX(g_pgc_cats[i].zh, g_pgc_cats[i].en);
		fill(12, y, FBW - 24, h, C_CARD);
		fill(12, y, 4, h, C_ACC);
		text(30, y + 16, lb, C_FG, 2);
		text(FBW - 38, y + 28, ">", C_DIM, 1);
	}
}

static void draw_pgc_detail(void)
{
	int i, y0 = 236, rh = 58, y;
	char cut[110];
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	utf8_snip(g_pgc_title[0] ? g_pgc_title : LX("番剧详情", "Season"), cut, 34);
	text(68, 14, cut, C_FG, 1);
	if (g_pgc_msg[0]) {
		text((FBW - text_w(g_pgc_msg, 1)) / 2, 180, g_pgc_msg, 0xff6b6b, 1);
		g_pep_totalH = 0;
		return;
	}
	text(16, 54, LX("剧集列表", "Episodes"), C_DIM, 1);
	if (g_pgc_desc[0]) text_wrap(16, 82, FBW - 32, g_pgc_desc, C_DIM, 1, 3);
	else text(16, 82, g_pgc_title, C_DIM, 1);
	{
		g_pep_totalH = y0 + g_pep_n * rh;
		{
			int max = g_pep_totalH - FBH;
			if (max < 0) max = 0;
			if (g_pep_scroll > max) g_pep_scroll = max;
		}
		y = y0 - g_pep_scroll;
		for (i = 0; i < g_pep_n; i++, y += rh) {
			char line[260], dur[24];
			if (y < y0 || y > FBH) continue;
			fill(10, y + 3, FBW - 20, rh - 6, C_CARD);
			if (g_peps[i].durms > 0) {
				long long sec = g_peps[i].durms / 1000;
				snprintf(dur, sizeof dur, "%lld:%02lld", sec / 60, sec % 60);
			} else dur[0] = 0;
			if (g_peps[i].long_title[0]) snprintf(line, sizeof line, "%s  %s", g_peps[i].title, g_peps[i].long_title);
			else snprintf(line, sizeof line, "%s", g_peps[i].title);
			utf8_snip(line, cut, 88);
			text(20, y + 18, cut, C_FG, 1);
			if (dur[0]) text(FBW - 18 - text_w(dur, 1), y + 18, dur, C_DIM, 1);
		}
	}
}

static void draw_region(void)
{
	int i, cols = 3, gap = 8, mx = 12;
	int w = (FBW - 2 * mx - 2 * gap) / cols, h = 66, y0 = 70;
	fill(0, 0, FBW, FBH, C_BG);
	fill(0, 0, FBW, 44, C_TOP);
	fill(0, 0, FBW, 2, C_ACC);
	fill(0, 0, 56, 44, C_CARD);
	text(18, 14, "<", C_FG, 2);
	text(68, 14, LX("分区浏览", "Browse zones"), C_FG, 1);
	text(16, 50, LX("选择一个分区，查看该分区的排行榜", "Pick a zone to open its ranking"), C_DIM, 1);
	for (i = 0; i < NREG; i++) {
		int row, col;
		int x, y;
		const char *lb;
		if (!reg_allowed(i)) continue;
		{
			int vi = 0, j;
			for (j = 0; j < i; j++) if (reg_allowed(j)) vi++;
			row = vi / cols; col = vi % cols;
		}
		x = mx + col * (w + gap); y = y0 + row * (h + gap);
		lb = LX(g_regs[i].zh, g_regs[i].en);
		fill(x, y, w, h, C_CARD);
		fill(x, y, 4, h, C_ACC);
		text(x + (w - text_w(lb, 1)) / 2, y + 25, lb, C_FG, 1);
	}
}

static void render(void)
{
#ifdef PLAT_WIN
	login_edits_place();
	sed_place();
	cin_place();
#endif
#ifdef PLAT_ANDROID
	if (state == ST_PLAY) { draw_play_status(); return; }
#else
	if (g_lang_sheet) { draw_lang_sheet(); return; }
#endif
	if (state == ST_LIST) draw_list();
	else if (state == ST_KBD) draw_kbd();
#ifndef PLAT_ANDROID
	else if (state == ST_LOGIN) draw_login();
	else if (state == ST_VERIFY) draw_verify();
#endif
#ifdef PLAT_ANDROID
	else if (state == ST_DETAIL) draw_detail();
	else if (state == ST_USER) draw_user_page();
	else if (state == ST_COMMENTS) draw_comments();
	else if (state == ST_CACHE) draw_cache();
	else if (state == ST_HISTORY) draw_history();
	else if (state == ST_PAGES) draw_pages();
	else if (state == ST_FOLLOW) draw_follow();
#endif
	else if (state == ST_LOADING) { fill(0, 0, FBW, FBH, C_BG); text(20, FBH / 2, TR(S_LOADING), C_DIM, 2); }
#ifndef PLAT_ANDROID
	else if (state == ST_DETAIL) draw_detail();
	else if (state == ST_USER) draw_user_page();
	else if (state == ST_COMMENTS) draw_comments();
	else if (state == ST_CACHE) draw_cache();
	else if (state == ST_HISTORY) draw_history();
	else if (state == ST_PAGES) draw_pages();
	else if (state == ST_FOLLOW) draw_follow();
#endif
	if (state == ST_FAV) draw_fav();
#ifndef PLAT_ANDROID
	if (state == ST_UPDATE) draw_update();
#endif
	if (state == ST_DL) draw_tasks();
	if (state == ST_WATCH) draw_watch();
	if (state == ST_REGION) draw_region();
	if (state == ST_PGC_HOME) draw_pgc_home();
	if (state == ST_PGC_DETAIL) draw_pgc_detail();
	if (state == ST_ART_LIST) draw_art_list();
	if (state == ST_ART_VIEW) draw_art_view();
	if (state == ST_DYN_DETAIL) draw_dyn_detail();
	if (state == ST_DYN_POST) draw_dyn_post();
	if (state == ST_DYNAMIC) draw_dynamic();
	if (state == ST_MSG) draw_msg();
	if (state == ST_CHAT) draw_chat();
	if (state == ST_MINE) draw_mine();
	if (state == ST_LIST || state == ST_MINE) draw_bottom_nav(state == ST_MINE ? 1 : 0);
	if (state == ST_LIST && g_item_menu >= 0) draw_item_menu();
#ifdef PLAT_WIN
	if (g_dl_sheet) draw_dl_sheet();
#endif
	if (g_tv_notice[0] && nowsec() - g_tv_notice_t < 3.2) {
		int tw = text_w(g_tv_notice, 1);
		int bx = (FBW - tw) / 2 - 10, by = FBH - 132;
		if (bx < 6) bx = 6;
		fill(bx, by, tw + 20, 34, 0x000000);
		text((FBW - tw) / 2, by + 8, g_tv_notice, 0xffd166, 1);
	}
}

static int hit_list(int sx, int sy)
{
	int i;
	(void)sx;
	if (sy < TOPH) return -2; /* header */
	if (sy >= FBH - BOTH) return -3; /* bottom taskbar */
	for (i = 0; i < nitems; i++) {
		int ry = TOPH - scroll_y + i * ROWH;
		if (sy >= ry + 4 && sy < ry + ROWH - 4) return i;
	}
	return -1;
}

static void tap(int sx, int sy)
{
#ifndef PLAT_ANDROID
	/* settings / about sheet is modal: it must swallow taps in EVERY state (Mine/DL/etc.) */
	if (g_lang_sheet) { lang_sheet_tap(sx, sy); return; }
#endif
#ifdef PLAT_WIN
	if (g_dl_sheet) { dl_sheet_tap(sx, sy); return; }
#endif
	if (state == ST_DL) { dl_tap(sx, sy); return; }
#ifndef PLAT_ANDROID
	if (state == ST_UPDATE) { update_tap(sx, sy); return; }
#endif
	if (state == ST_MINE) { mine_tap(sx, sy); return; }
	if (state == ST_LIST && g_item_menu >= 0) { item_menu_tap(sx, sy); return; }
	if (state == ST_PAGES) {
		if (sy < 44) { if (sx < 60) state = ST_DETAIL; return; }
		if (sy >= 46) {
			int i = (sy - 48 + g_pages_scroll) / 54;
			if (i >= 0 && i < g_npages) {
				if (!strcmp(g_pages[i].bvid, g_dt.bvid)) {
					g_dt_selp = i;
					g_play_cid = g_pages[i].cid;
					g_play_back = ST_DETAIL;
					play_item(&g_dt_item);
				} else {
					Item hit;
					memset(&hit, 0, sizeof hit);
					snprintf(hit.bvid, sizeof hit.bvid, "%s", g_pages[i].bvid);
					snprintf(hit.title, sizeof hit.title, "%s", g_pages[i].part[0] ? g_pages[i].part : g_dt.title);
					snprintf(hit.owner, sizeof hit.owner, "%s", g_dt.owner);
					snprintf(hit.pic, sizeof hit.pic, "%s", g_dt.pic);
					detail_open(&hit);
				}
			}
		}
		return;
	}
	if (state == ST_FOLLOW) {
		if (sy < 44) { if (sx < 60) { if (g_flw_back == ST_USER) state = ST_USER; else mine_back(); } return; }
		if (sy >= 48 && g_flw_n > 0) {
			int i = (sy - 48 + g_flw_scroll) / 62;
			if (i >= 0 && i < g_flw_n) {
				if (g_flw_mode == 0 && (g_flw_mid <= 0 || g_flw_mid == g_my_mid) && sx >= FBW - 84) {
					char csrf[80], body[200]; long long code;
					csrf_get(csrf, sizeof csrf);
					snprintf(body, sizeof body, "fid=%lld&act=2&re_src=11&csrf=%s", g_flw[i].mid, csrf);
					{
						char *js = api_post_web("https://api.bilibili.com/x/relation/modify", body);
						code = js ? jnum(js, "code", 0) : -999;
						if (js) free(js);
					}
					if (code == 0) { follow_load(); if (g_flw_scroll > g_flw_totalH - (FBH - 44)) g_flw_scroll = 0; }
					else snprintf(g_flw_msg, sizeof g_flw_msg, "%s(%lld)", LX("取关失败", "Unfollow failed"), code);
				} else if (g_flw[i].mid > 0) {
					users_open(g_flw[i].mid, g_flw[i].uname, ST_FOLLOW);
				}
			}
		}
		return;
	}
	if (state == ST_WATCH) {
		if (sy < 44) { if (sx < 60) state = ST_MINE; return; }
		if (g_watch_n > 0) {
			int i = (sy - 78 + g_watch_scroll) / 70;
			if (i >= 0 && i < g_watch_n && sy - 78 + g_watch_scroll - i * 70 < 64) {
				if (sx >= FBW - 80) { watch_remove(i); return; }
				if (g_watch[i].bvid[0]) {
					Item hit;
					memset(&hit, 0, sizeof hit);
					snprintf(hit.bvid, sizeof hit.bvid, "%s", g_watch[i].bvid);
					snprintf(hit.title, sizeof hit.title, "%s", g_watch[i].title);
					snprintf(hit.owner, sizeof hit.owner, "%s", g_watch[i].owner);
					detail_open(&hit);
				}
			}
		}
		return;
	}
	if (state == ST_FAV) {
		if (sy < 44 && sx < 60) {
			if (g_fav_sel >= 0) { g_fav_sel = -1; g_fav_msg[0] = 0; }
			else mine_back();
			return;
		}
		if (g_fav_sel < 0) {
			if (g_fav_loading) return;
			if (sy >= 86) {
				int i = (sy - 86 + g_fav_scroll) / 70;
				if (i >= 0 && i < g_favdir_n) {
					snprintf(g_fav_title, sizeof g_fav_title, "%s", g_favdir[i].name);
					g_fav_sel = i; g_fav_loading = 1;
					render(); bak_present();
					fav_fetch_items(g_favdir[i].id); g_fav_loading = 0;
				}
			}
			return;
		}
		if (sy >= 54) {
			int i = (sy - 54 + g_fav_scroll) / 84;
			if (i >= 0 && i < g_favitem_n) {
				if (sx >= FBW - 102 && sx < FBW - 12) { fav_unfav(i); return; }
				{
					Item hit;
					memset(&hit, 0, sizeof hit);
					snprintf(hit.bvid, sizeof hit.bvid, "%s", g_favitem[i].bvid);
					snprintf(hit.title, sizeof hit.title, "%s", g_favitem[i].title);
					snprintf(hit.owner, sizeof hit.owner, "%s", g_favitem[i].upper);
					detail_open(&hit);
				}
			}
		}
		return;
	}
	if (state == ST_DYNAMIC || state == ST_DYN_DETAIL || state == ST_DYN_POST) { dyn_tap(sx, sy); return; }
	if (state == ST_CHAT) { chat_tap(sx, sy); return; }
	if (state == ST_MSG) {
		if (sy < 44) { if (sx < 60) { mine_back(); } return; }
		if (sy >= 48 && sy < 84) {
			int tw4 = (FBW - 16 - 18) / 4, tb;
			for (tb = 0; tb < 4; tb++) {
				int tx = 8 + tb * (tw4 + 6);
				if (sx >= tx && sx < tx + tw4) { g_msg_tab = tb; msg_fetch(); return; }
			}
			return;
		}
		if (g_msg_tab == 3) {
			if (sy >= 90 && g_sess_n > 0) {
				int i = (sy - 90 + g_sess_scroll) / 76;
				if (i >= 0 && i < g_sess_n) chat_open(g_sess[i].talker, g_sess[i].session_type, g_sess[i].name);
			}
			return;
		}
		if (sy >= 90 && g_msg_n > 0) {
			int i = (sy - 90 + g_msg_scroll) / 92;
			if (i >= 0 && i < g_msg_n && g_msg[i].bvid[0]) {
				Item hit;
				memset(&hit, 0, sizeof hit);
				snprintf(hit.bvid, sizeof hit.bvid, "%s", g_msg[i].bvid);
				snprintf(hit.title, sizeof hit.title, "%s", g_msg[i].title[0] ? g_msg[i].title : g_msg[i].body);
				snprintf(hit.owner, sizeof hit.owner, "%s", g_msg[i].head);
				detail_open(&hit);
			}
		}
		return;
	}
#ifndef PLAT_ANDROID
	if (state == ST_LOGIN) {
		if (sy < TOPH && sx < 46) { state = g_mine_from ? ST_MINE : ST_LIST; g_mine_from = 0; return; }
		if (g_login_status == 3) { state = g_mine_from ? ST_MINE : ST_LIST; g_mine_from = 0; return; }
		{
		int fx, fw; login_form_geo(&fx, &fw);
		if (sy >= 90 && sy < 134) {
			int tw3 = (fw - 8) / 3, tx0 = fx, tx1 = fx + tw3 + 4, tx2 = tx1 + tw3 + 4;
			if (sx >= tx0 && sx < tx0 + tw3) { g_pw_mode = 0; if (!g_login_qr_url[0] && !g_login_key[0]) login_begin(); return; }
			if (sx >= tx1 && sx < tx1 + tw3) { g_pw_mode = 1; g_pw_focus = 0; return; }
			if (sx >= tx2 && sx < tx2 + tw3) { g_pw_mode = 2; g_sms_focus = 0; return; }
		}
		if (g_pw_mode == 2) {
			if (sy >= 176 && sy < 224 && sx >= fx && sx < fx + fw) { g_sms_focus = 0; return; }
			if (sy >= 266 && sy < 314 && sx >= fx && sx < fx + fw) {
				if (sx >= fx + fw - 164) { sms_request(); return; }
				g_sms_focus = 1; return;
			}
			if (sy >= 336 && sy < 388 && sx >= fx && sx < fx + fw) { sms_submit(); return; }
			return;
		}
		if (g_pw_mode) {
			if (sy >= 180 && sy < 228 && sx >= fx && sx < fx + fw) { g_pw_focus = 0; return; }
			if (sy >= 272 && sy < 320 && sx >= fx && sx < fx + fw) { g_pw_focus = 1; return; }
			if (sy >= 346 && sy < 398 && sx >= fx && sx < fx + fw) { pw_submit(); return; }
			return;
		}
		}
		if (g_login_status == 2 || g_login_status == 4) login_begin();
		return;
	}
	if (state == ST_VERIFY) {
		int half = (FBW - 44) / 2;
		if (sy < TOPH && sx < 46) { state = ST_LOGIN; g_pw_mode = 1; g_verify_payload[0] = 0; g_verify_got = 0; return; }
		if (g_verify_mode == 1) {
#ifdef PLAT_WIN
			if (sy >= 520 && sy < 574 && sx >= 16 && sx < FBW - 16) { verify_open_ie(); return; }
			if (sy >= 590 && sy < 640) {
				if (sx >= 16 && sx < 16 + half) { g_verify_status[0] = 0; g_verify_payload[0] = 0; g_pw_busy = 0; pw_submit(); return; }
				if (sx >= 28 + half && sx < 28 + 2 * half) { g_pw_mode = 0; state = ST_LOGIN; if (!g_login_qr_url[0]) login_begin(); return; }
			}
#endif
			return;
		}
		if (sy >= 340 && sy < 388) {
			if (sx >= 16 && sx < 16 + half) { verify_send(); return; }
			if (sx >= 28 + half && sx < 28 + 2 * half) { verify_submit(); return; }
		}
		return;
	}
#endif
	if (state == ST_LIST) {
		if (sy >= FBH - BOTH) {
			if (sx < FBW / 2) { scroll_y = 0; }
			else mine_open();
			return;
		}
		if (sy < TOPH) {
			if (!query[0] && (g_page_mode == 0 || g_page_mode == 2 || g_page_mode == 3 || g_page_mode == 4 || g_page_mode == 5) && sy >= 44 && sy < 84) {
				if (sx >= 6 && sx < 46) { do_recommend(); return; }
				if (sx >= 50 && sx < 90) { do_popular(); return; }
				if (sx >= 94 && sx < 134) { do_ranking(); return; }
				if (sx >= 138 && sx < 178) { do_live_list(); return; }
				if (sx >= 182 && sx < 222) { reg_open(); return; }
				if (tv_mode()) {
					if (sx >= 226 && sx < 266) { art_open_list(); return; }
				} else {
					if (sx >= 226 && sx < 266) { pgc_open_home(); return; }
					if (sx >= 270 && sx < 310) { art_open_list(); return; }
				}
			}
			if (sy < 44 && sx < 46) {
				if (g_page_mode == 7) { state = ST_DETAIL; return; }
				if (g_page_mode == 8) { state = ST_REGION; return; }
				if (g_page_mode == 9) { state = ST_PGC_HOME; return; }
				if (g_ed_ok) sed_sync_to_query();
				state = ST_KBD; qlen = (int)strlen(query); sed_focus(); return;  /* the lens */
			}
			return;
		}
		{
			int idx = hit_list(sx, sy);
			if (idx >= 0 && idx < nitems) {
				if (g_page_mode == 9 && items[idx].is_pgc) pgc_open_season(items[idx].season_id);
				else if ((g_page_mode == 3 || g_page_mode == 4) && items[idx].roomid > 0) live_open(idx);
				else detail_open(&items[idx]);
			}
		}
		return;
	}
	if (state == ST_ART_LIST) {
		if (sy < 44) { if (sx < 60) state = ST_LIST; return; }
		if (sy >= 48 && g_art_n > 0) {
			int i = (sy - 48 + g_art_scroll) / 96;
			if (i >= 0 && i < g_art_n) art_open_view(g_art[i].id);
		}
		return;
	}
	if (state == ST_ART_VIEW) {
		if (sy < 44) { if (sx < 60) state = g_art_view_back ? g_art_view_back : ST_ART_LIST; return; }
		return;
	}
	if (state == ST_PGC_HOME) {
		if (sy < 44) { if (sx < 60) state = ST_LIST; return; }
		if (sy >= 68) {
			int i = (sy - 68) / 88, ry = (sy - 68) % 88;
			if (i >= 0 && i < 5 && ry < 78) do_pgc_list(g_pgc_cats[i].st, LX(g_pgc_cats[i].zh, g_pgc_cats[i].en));
		}
		return;
	}
	if (state == ST_PGC_DETAIL) {
		if (sy < 44) { if (sx < 60) state = ST_LIST; return; }
		if (sy >= 236 && g_pep_n > 0) {
			int i = (sy - 236 + g_pep_scroll) / 58;
			if (i >= 0 && i < g_pep_n) play_pgc_ep(i);
		}
		return;
	}
	if (state == ST_REGION) {
		if (sy < 44) { if (sx < 60) state = ST_LIST; return; }
		if (sy >= 70) {
			int cols = 3, gap = 8, mx = 12, w = (FBW - 2 * mx - 2 * gap) / cols, h = 66, y0 = 70;
			int col = (sx - mx) / (w + gap), row = (sy - y0) / (h + gap);
			int rx = (sx - mx) % (w + gap), ry = (sy - y0) % (h + gap);
			int idx = row * cols + col, ri;
			if (col >= 0 && col < cols && rx < w && ry < h && idx >= 0 && (ri = reg_at(idx)) >= 0) do_region(g_regs[ri].rid, LX(g_regs[ri].zh, g_regs[ri].en));
		}
		return;
	}
	if (state == ST_CACHE) {
		if (sy < 44 && sx >= FBW - 100) { state = ST_DL; g_dl_msg[0] = 0; return; }
		if (sy < 44 && sx < 60) { mine_back(); return; }
		if (sy >= 50) {
			int i = (sy - 50) / 76;
			if (i >= 0 && i < g_cache_n) {
				if (sx >= FBW - 80) { cache_delete(i); cache_scan(); }
				else { play_cached(i); }
			}
		}
		return;
	}
	if (state == ST_HISTORY) {
		if (sy < 44) {
			if (sx < 60) { mine_back(); return; }
			if (sx >= FBW - 84 && g_hist_n > 0) {
				g_hist_n = 0; g_hist_scroll = 0; history_save();
				return;
			}
		}
		if (sy >= 46) {
			int i = (sy - 48 + g_hist_scroll) / 66;
			if (i >= 0 && i < g_hist_n) {
				Item hit;
				memset(&hit, 0, sizeof hit);
				snprintf(hit.bvid, sizeof hit.bvid, "%s", g_hist[i].bvid);
				snprintf(hit.title, sizeof hit.title, "%s", g_hist[i].title);
				snprintf(hit.owner, sizeof hit.owner, "%s", g_hist[i].owner);
				snprintf(hit.pic, sizeof hit.pic, "%s", g_hist[i].pic);
				detail_open(&hit);
			}
		}
		return;
	}
	if (state == ST_DETAIL) {
		if (tv_mode() && g_dt.paid) { if (sy < 44 && sx < 60) state = ST_LIST; return; }
		if (sy < 44 && sx < 60) { if (g_dt_from_user) { g_dt_from_user = 0; state = ST_USER; } else state = ST_LIST; return; }
#ifndef PLAT_ANDROID
		if (sy >= 6 && sy < 40 && sx >= FBW - 172 && sx < FBW - 108 && g_dt.loaded && g_dt.cover) { cover_save(); return; }
#endif
		if (sy < 44 && sx >= FBW - 104 && g_npages > 1) { g_pages_scroll = 0; state = ST_PAGES; return; }
		if (g_dt_stage == 0 || g_dt_stage == 2) return;
		if (!g_dt.loaded) { if (sy >= 380 && sy < 540) detail_open(&g_dt_item); return; }
		if (g_dt.owner_mid > 0 && sy >= g_up_y && sy < g_up_y + g_up_h && sx >= 4 && sx < g_up_x + g_up_w + 24) {
			users_open(g_dt.owner_mid, g_dt.owner, ST_DETAIL); return;
		}
		if (sy >= 592 && sy < 634) {
			int ag = 6, aw = (FBW - 24 - 5 * ag) / 6, ax0 = (FBW - (6 * aw + 5 * ag)) / 2;
			int ai = (sx - ax0) / (aw + ag);
			if (sx >= ax0 && ai >= 0 && ai < 6 && (sx - ax0) % (aw + ag) < aw) {
				if (ai == 5) dl_sheet_open();
				else if (ai == 4) watch_add_current();
				else acct_do(ai);
				return;
			}
		}
		if (sy >= 676 && sy < 730 && sx >= 20 && sx < FBW - 20) { g_play_back = ST_DETAIL; play_item(&g_dt_item); return; }
		if (sy >= 744 && sy < 794) {
			int bw2 = (FBW - 52) / 2, bx2 = 32 + bw2;
			if (sx >= 20 && sx < 20 + bw2) { cm_open(); return; }
			if (sx >= bx2 && sx < bx2 + bw2) {
				if (g_dt.loaded && g_dt.bvid[0]) do_related(g_dt.bvid);
				else state = ST_LIST;
				return;
			}
		}
		return;
	}
	if (state == ST_USER) { users_tap(sx, sy); return; }
	if (state == ST_COMMENTS) {
		if (sy < 44 && sx < 60) {
			if (cm_sub) { cm_close_sub(); return; }
			state = ST_DETAIL; return;
		}
		if (g_cm_emoji && sy >= FBH - 104 && sy < FBH - 64) {
			int ew = (FBW - 16 - 5 * 6) / 6;
			int k = sx < 8 ? -1 : (sx - 8) / (ew + 6);
			if (k >= 0 && k < 6 && sx - 8 - k * (ew + 6) < ew) {
#ifdef PLAT_WIN
				if (strstr(g_cookie, "SESSDATA=")) cin_insert_utf8(CM_EMOJIS[k]);
				else snprintf(cm_msg, sizeof cm_msg, "%s", LX("请先登录再评论", "Log in first"));
#endif
			}
			return;
		}
		if (sy >= FBH - 62) {
			if (sx >= FBW - 128 && sx < FBW - 88) { g_cm_emoji = !g_cm_emoji; return; }
			if (!strstr(g_cookie, "SESSDATA=")) { snprintf(cm_msg, sizeof cm_msg, "%s", LX("请先登录再评论", "Log in first")); return; }
#ifdef PLAT_WIN
			if (sx >= FBW - 80) cin_submit();
			else cin_focus();
#else
			snprintf(cm_msg, sizeof cm_msg, "%s", LX("发评论目前仅 Windows 桌面版支持", "Posting is Windows-desktop only"));
#endif
			return;
		}
		if (sy >= 44) cm_tap(sx, sy);
		return;
	}
	if (state == ST_KBD) {
		int base, kw, y4;
		kbd_geom(&base, &kw);
		y4 = KY + 4 * KH;
		if (sy >= 136 && sy < KY && g_shist_n > 0) {
			int k = (sy - 136) / 44;
			int maxr = (KY - 132) / 44; if (maxr > 4) maxr = 4;
			if (k >= 0 && k < maxr && k < g_shist_n && sy - 136 - k * 44 < 38) {
				snprintf(query, sizeof query, "%s", g_shist[k]); qlen = (int)strlen(query);
				if (g_ed_ok) sed_set_from_query();
				do_search(); return;
			}
		}
		if (sy >= KY && sy < y4) {
			int r = (sy - KY) / KH, c = sx < base ? 0 : (sx - base) / kw;
			if (r < 0) r = 0;
			if (r > 3) r = 3;
			if (c > 9) c = 9;
			{
				char ch = KROWS[r][c];
				if (ch == '_') { if (qlen > 0) query[--qlen] = 0; }
				else if (qlen < 60) { query[qlen++] = ch; query[qlen] = 0; }
				if (g_ed_ok) sed_set_from_query();
			}
		} else if (sy >= y4) {
			if (sx < base + 5 * kw) { if (qlen < 60) { query[qlen++] = ' '; query[qlen] = 0; } if (g_ed_ok) sed_set_from_query(); }
			else if (sx < base + 6 * kw) { if (qlen > 0) query[--qlen] = 0; if (g_ed_ok) sed_set_from_query(); }
			else { if (g_ed_ok) sed_sync_to_query(); do_search(); return; }
		}
		kb_row = kb_col = -1;
	}
}

static void ui_swipe(int dy)
{
#ifndef PLAT_ANDROID
	if (state == ST_UPDATE) {
		int viewh = (FBH - 150) - UPD_NOTES_Y;
		int max = g_upd_nlines * UPD_LINE_H - viewh;
		if (max < 0) max = 0;
		g_upd_scroll -= dy;
		if (g_upd_scroll < 0) g_upd_scroll = 0;
		if (g_upd_scroll > max) g_upd_scroll = max;
		return;
	}
#endif
	if (state == ST_ART_LIST) {
		int max = g_art_totalH - (FBH - 48); if (max < 0) max = 0;
		g_art_scroll -= dy; if (g_art_scroll < 0) g_art_scroll = 0; if (g_art_scroll > max) g_art_scroll = max; return;
	}
	if (state == ST_ART_VIEW) {
		int max = g_art_view_totalH - FBH; if (max < 0) max = 0;
		g_art_view_scroll -= dy; if (g_art_view_scroll < 0) g_art_view_scroll = 0; if (g_art_view_scroll > max) g_art_view_scroll = max; return;
	}
	if (state == ST_PGC_DETAIL) {
		int max = g_pep_totalH - FBH;
		if (max < 0) max = 0;
		g_pep_scroll -= dy;
		if (g_pep_scroll < 0) g_pep_scroll = 0;
		if (g_pep_scroll > max) g_pep_scroll = max;
		return;
	}
	if (state == ST_WATCH) {
		int max = g_watch_totalH - (FBH - 78);
		if (max < 0) max = 0;
		g_watch_scroll -= dy;
		if (g_watch_scroll < 0) g_watch_scroll = 0;
		if (g_watch_scroll > max) g_watch_scroll = max;
		return;
	}
	if (state == ST_FOLLOW) {
		int max = g_flw_totalH - (FBH - 48);
		if (max < 0) max = 0;
		g_flw_scroll -= dy;
		if (g_flw_scroll < 0) g_flw_scroll = 0;
		if (g_flw_scroll > max) g_flw_scroll = max;
		return;
	}
	if (state == ST_MSG) {
		int *sc = g_msg_tab == 3 ? &g_sess_scroll : &g_msg_scroll;
		int tot = g_msg_tab == 3 ? g_sess_totalH : g_msg_totalH;
		int max = tot - (FBH - 90);
		if (max < 0) max = 0;
		*sc -= dy;
		if (*sc < 0) *sc = 0;
		if (*sc > max) *sc = max;
		return;
	}
	if (state == ST_CHAT) {
		int max = g_chat_totalH - (FBH - 64 - 56);
		if (max < 0) max = 0;
		g_chat_scroll -= dy;
		if (g_chat_scroll < 0) g_chat_scroll = 0;
		if (g_chat_scroll > max) g_chat_scroll = max;
		return;
	}
	if (state == ST_DYNAMIC) {
		int max = g_dyn_totalH - (FBH - 44);
		if (max < 0) max = 0;
		g_dyn_scroll -= dy;
		if (g_dyn_scroll < 0) g_dyn_scroll = 0;
		if (g_dyn_scroll > max) g_dyn_scroll = max;
		return;
	}
	if (state == ST_PAGES) {
		int max = g_pages_totalH - (FBH - 44);
		if (max < 0) max = 0;
		g_pages_scroll -= dy;
		if (g_pages_scroll < 0) g_pages_scroll = 0;
		if (g_pages_scroll > max) g_pages_scroll = max;
		return;
	}
	if (state == ST_FOLLOW) {
		int max = g_flw_totalH - (FBH - 44);
		if (max < 0) max = 0;
		g_flw_scroll -= dy;
		if (g_flw_scroll < 0) g_flw_scroll = 0;
		if (g_flw_scroll > max) g_flw_scroll = max;
		return;
	}
	if (state == ST_HISTORY) {
		int max = g_hist_totalH - (FBH - 44);
		if (max < 0) max = 0;
		g_hist_scroll -= dy;
		if (g_hist_scroll < 0) g_hist_scroll = 0;
		if (g_hist_scroll > max) g_hist_scroll = max;
		return;
	}
	if (state == ST_COMMENTS) {
		int max = cm_totalH - (FBH - 44 - 62);
		if (max < 0) max = 0;
		cm_scroll -= dy;
		if (cm_scroll < 0) cm_scroll = 0;
		if (cm_scroll > max) cm_scroll = max;
		if (cm_scroll >= max && !cm_done && !cm_loading && ncm > 0) cm_loadmore();
		return;
	}
	if (state != ST_LIST) return;
	scroll_y -= dy;
	scroll_limit();
	{
		int viewh = FBH - TOPH;
		int limit = nitems * ROWH - viewh;
		(void)limit;
		if (nitems > 0 && scroll_y + viewh >= nitems * ROWH - 260 && !g_no_more && !g_loading_more) do_load_more();
	}
}

#if !defined(PLAT_WIN) && !defined(PLAT_ANDROID)
static void handle_touch(void);
static int bak_poll(int ms)
{
	struct pollfd p[1];
	p[0].fd = in_fd; p[0].events = POLLIN;
	if (poll(p, 1, ms) > 0) { handle_touch(); return 1; }
	return 0;
}
#endif

#if !defined(PLAT_WIN) && !defined(PLAT_ANDROID)
static void handle_touch(void)
{
	struct input_event ev[32]; int n, i, up = 0, down = 0;
	for (;;) {
		n = read(in_fd, ev, sizeof(ev)); if (n <= 0) break;
		n /= (int)sizeof(struct input_event);
		for (i = 0; i < n; i++) {
			if (ev[i].type == EV_ABS) {
				if (ev[i].code == ABS_X || ev[i].code == ABS_MT_POSITION_X) rx = ev[i].value;
				else if (ev[i].code == ABS_Y || ev[i].code == ABS_MT_POSITION_Y) ry_ = ev[i].value;
				else if (ev[i].code == ABS_MT_TRACKING_ID) { if (ev[i].value >= 0) down = 1; else up = 1; }
			} else if (ev[i].type == EV_KEY && (ev[i].code == BTN_TOUCH || ev[i].code == BTN_MOUSE)) {
				if (ev[i].value) down = 1; else up = 1;
			}
		}
	}
	if (down) { to_screen(&press_x, &press_y); touching = 1; }
	if (up && touching) {
		int sx, sy; to_screen(&sx, &sy); touching = 0;
		if (state == ST_LIST) {
			int dy = sy - press_y;
			if (abs(dy) > 40 && sy < TOPH - 10) ui_swipe(dy);
			else tap(sx, sy);
		} else tap(sx, sy);
	}
}

#endif /* PLAT_WIN */

static int save_ppm(const char *path)
{
	FILE *f = fopen(path, "wb"); int x, y; unsigned char *buf;
	if (!f) return -1;
	/* render into FB (already), then downsample to rgb24 */
	buf = malloc((size_t)FBW * FBH * 3);
	for (y = 0; y < FBH; y++) for (x = 0; x < FBW; x++) {
		int ji = y * (FBW * 3) + x * 3;
		unsigned v = *(unsigned *)(FB + (size_t)y * FBLN + (size_t)x * 4);
		buf[ji] = (unsigned char)((v >> 16) & 255); buf[ji + 1] = (unsigned char)((v >> 8) & 255); buf[ji + 2] = (unsigned char)(v & 255);
	}
	fprintf(f, "P6\n%d %d\n255\n", FBW, FBH);
	fwrite(buf, 1, (size_t)FBW * FBH * 3, f);
	free(buf); fclose(f);
	return 0;
}

#ifdef PLAT_WIN
static LONG WINAPI bili_crash_filter(EXCEPTION_POINTERS *ep)
{
	char dir[400], logp[520], exe[MAX_PATH];
	const char *ad = getenv("APPDATA");
	FILE *f;
	DWORD code = 0; void *addr = NULL;
	if (ep && ep->ExceptionRecord) { code = ep->ExceptionRecord->ExceptionCode; addr = ep->ExceptionRecord->ExceptionAddress; }
	if (ad && *ad) snprintf(dir, sizeof dir, "%s\\the-damn-small-bili", ad);
	else snprintf(dir, sizeof dir, "dmsbili_data");
	CreateDirectoryA(dir, NULL);
	snprintf(logp, sizeof logp, "%s\\crash.log", dir);
	f = fopen(logp, "ab");
	if (f) {
		fprintf(f, "[%ld] crash code=0x%08lX addr=%p\n", (long)time(NULL), (unsigned long)code, addr);
		fclose(f);
	}
	if (MessageBoxW(NULL, L"小哔哩崩了。崩溃日志已写入 crash.log。\n\n点「是」立即重启，点「否」退出。", L"the-damn-small-bili", MB_YESNO | MB_ICONERROR | MB_SYSTEMMODAL) == IDYES) {
		if (GetModuleFileNameA(NULL, exe, MAX_PATH) > 0) ShellExecuteA(NULL, "open", exe, NULL, NULL, SW_SHOWNORMAL);
	}
	TerminateProcess(GetCurrentProcess(), 0);
	return EXCEPTION_EXECUTE_HANDLER;
}

#if !defined(BILI_SELF_VERIFY) || BILI_SELF_VERIFY
/* SHA-256 of sign/xiaowu.crt (DER) used to sign official Windows builds */
static const unsigned char g_self_pin_sha256[32] = {
	0x39,0xfa,0x2b,0x85,0xd7,0x70,0x1d,0xc2,0xed,0x36,0xaf,0x5a,0x61,0xaf,0xee,0x6b,
	0x57,0x31,0x44,0x11,0xa1,0x7a,0x4b,0xea,0x6b,0x6f,0x32,0xe9,0xc4,0x14,0x83,0xd2
};
static DWORD g_self_verify_err;

static int self_sha256(const void *data, DWORD len, unsigned char out[32])
{
	HCRYPTPROV hProv = 0; HCRYPTHASH hHash = 0; DWORD n = 32; int ok = 0;
	if (!CryptAcquireContextA(&hProv, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return 0;
	if (CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash)) {
		if (CryptHashData(hHash, (const BYTE *)data, len, 0) &&
		    CryptGetHashParam(hHash, HP_HASHVAL, out, &n, 0) && n == 32) ok = 1;
		CryptDestroyHash(hHash);
	}
	CryptReleaseContext(hProv, 0);
	return ok;
}

static int self_cert_pinned(const WCHAR *path)
{
	HCERTSTORE hStore = NULL; HCRYPTMSG hMsg = NULL;
	DWORD enc = 0, ctype = 0, fmt = 0;
	DWORD cb = 0; PCMSG_SIGNER_INFO si = NULL; PCCERT_CONTEXT cert = NULL;
	int ok = 0;
	if (!CryptQueryObject(CERT_QUERY_OBJECT_FILE, path,
	                      CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED_EMBED,
	                      CERT_QUERY_FORMAT_FLAG_BINARY, 0,
	                      &enc, &ctype, &fmt, &hStore, &hMsg, NULL)) return 0;
	if (hMsg && CryptMsgGetParam(hMsg, CMSG_SIGNER_INFO_PARAM, 0, NULL, &cb) && cb > 0)
		si = (PCMSG_SIGNER_INFO)malloc(cb);
	if (si && CryptMsgGetParam(hMsg, CMSG_SIGNER_INFO_PARAM, 0, si, &cb)) {
		CERT_INFO ci; ZeroMemory(&ci, sizeof ci);
		ci.Issuer = si->Issuer; ci.SerialNumber = si->SerialNumber;
		cert = CertFindCertificateInStore(hStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
		                                  0, CERT_FIND_SUBJECT_CERT, &ci, NULL);
	}
	if (cert) {
		unsigned char h[32]; DWORD i; int diff = 0;
		if (self_sha256(cert->pbCertEncoded, cert->cbCertEncoded, h)) {
			for (i = 0; i < 32; i++) diff |= (int)(h[i] ^ g_self_pin_sha256[i]);
			ok = (diff == 0);
		}
		CertFreeCertificateContext(cert);
	}
	if (si) free(si);
	if (hMsg) CryptMsgClose(hMsg);
	if (hStore) CertCloseStore(hStore, 0);
	return ok;
}

static LONG self_wintrust(const WCHAR *path)
{
	WINTRUST_FILE_INFO fi; WINTRUST_DATA wd; GUID act = WINTRUST_ACTION_GENERIC_VERIFY_V2; LONG st;
	ZeroMemory(&fi, sizeof fi); fi.cbStruct = sizeof fi; fi.pcwszFilePath = path;
	ZeroMemory(&wd, sizeof wd); wd.cbStruct = sizeof wd;
	wd.dwUIChoice = WTD_UI_NONE;
	wd.fdwRevocationChecks = WTD_REVOKE_NONE;
	wd.dwUnionChoice = WTD_CHOICE_FILE;
	wd.pFile = &fi;
	wd.dwStateAction = WTD_STATEACTION_VERIFY;
	wd.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
	st = WinVerifyTrust(NULL, &act, &wd);
	wd.dwStateAction = WTD_STATEACTION_CLOSE;
	WinVerifyTrust(NULL, &act, &wd);
	return st;
}

static int bili_self_verify(void)
{
	WCHAR path[MAX_PATH]; DWORD n; LONG st;
	n = GetModuleFileNameW(NULL, path, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) { g_self_verify_err = 1; return 0; }
	if (!self_cert_pinned(path)) { g_self_verify_err = 2; return 0; }
	st = self_wintrust(path);
	g_self_verify_err = (DWORD)st;
	return self_trust_acceptable(st);
}
#endif
#endif

#ifndef PLAT_ANDROID
int main(int argc, char **argv)
{
	int i, play_arg = -1, want_search = 0;
	const char *direct = NULL;

#if defined(PLAT_WIN) && (!defined(BILI_SELF_VERIFY) || BILI_SELF_VERIFY)
	if (!bili_self_verify()) {
		WCHAR msg[256];
		wsprintfW(msg, L"签名校验失败（错误码 0x%08lX），程序拒绝启动。\n请从官方 GitHub 重新下载。", (unsigned long)g_self_verify_err);
		MessageBoxW(NULL, msg, L"the-damn-small-bili", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
		return 1;
	}
#endif

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--shot")) { shot_mode = 1; if (i + 1 < argc) shot_path = argv[++i]; }
		else if (!strcmp(argv[i], "--bench")) { bench_mode = 1; if (i + 1 < argc) bench_n = atoi(argv[++i]); }
		else if (!strcmp(argv[i], "--diag")) {
			char *v;
#ifdef PLAT_WIN
			{
				size_t dn = 0; unsigned char *pb = win_http("https://api.bilibili.com/x/frontend/finger/spi", NULL, &dn);
				fprintf(stderr, "wininet https => %s (%d bytes)\n", pb ? "OK" : "FAILED", (int)dn);
				free(pb);
			}
#else
			v = sh(CURL " -V"); fprintf(stderr, "curl  => %.60s\n", v ? v : "(NOT FOUND)"); free(v);
#endif
			v = sh(FFMPEG " -version"); fprintf(stderr, "ffmpeg=> %.60s\n", v ? v : "(NOT FOUND)"); free(v);
			return 0;
		}
		else if (!strcmp(argv[i], "--search") && i + 1 < argc) { snprintf(query, sizeof(query), "%s", argv[++i]); want_search = 1; }
		else if (!strcmp(argv[i], "-p") && i + 1 < argc) direct = argv[++i];
		else if (!strcmp(argv[i], "-g")) { /* gui, default */ }
		else if (!strcmp(argv[i], "-i")) { }
		else if (!strcmp(argv[i], "--list")) { }
		else direct = argv[i];
	}
	(void)play_arg;

#if defined(PLAT_WIN) && defined(BILI_EMBED_FFMPEG)
	if (ffmpeg_unpack() != 0) fprintf(stderr, "warn: ffmpeg unpack failed, falling back to PATH\n");
#endif
#ifdef PLAT_WIN
	SetUnhandledExceptionFilter(bili_crash_filter);
	ffmpeg_locate();
	{ WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd); MFStartup(MF_VERSION, MFSTARTUP_LITE); }
	g_tv_mode = win_detect_tv();
#endif
	dl_init();
	cache_sweep_auto();

	if (shot_mode || bench_mode) {
		/* offscreen 480x800 for preview */
		unsigned char *m = calloc((size_t)480 * 800 * 4, 1);
		set_surface(m, 480, 800);
	} else {
		if (bak_open() < 0) { fprintf(stderr, "no display: fb0 (linux/android) or gdi (windows)\n"); return 1; }
	}

	{
		static const char *try_paths[] = { "font16.bin", "./font16.bin", "/usr/local/share/font16.bin",
			"/system/font16.bin", "/data/local/tmp/font16.bin", "/sdcard/font16.bin", NULL };
		const char *fp = getenv("FONT16"); int ok = 0, k;
		{ const char *lg = getenv("BILI_LANG"); if (lg) { g_lang = atoi(lg); if (g_lang < 0 || g_lang > 5) g_lang = 0; } }
		if (fp && font_load(fp) == 0) ok = 1;
		for (k = 0; !ok && try_paths[k]; k++) if (font_load(try_paths[k]) == 0) ok = 1;
#ifdef BILI_EMBED_FONT
		if (!ok && font_load_embedded() == 0) ok = 1;
#endif
		if (!ok) { fprintf(stderr, "font16.bin not found (put it next to the binary, or set FONT16)\n"); return 1; }
	}

#ifndef PLAT_ANDROID
	if (!shot_mode && !bench_mode) {
		int lv = lang_load();
		if (lv >= 0) g_lang = lv;
		else { g_lang = 0; g_lang_sheet = 1; g_lang_close = 0; }
	}
#endif

	if (bench_mode) {
		int k;
		unsigned char *scratch = malloc((size_t)480 * 800 * 4);
		double t0, t1;
		for (k = 0; k < 16; k++) {
			Item *it = &items[k];
			memset(it, 0, sizeof(*it));
			snprintf(it->bvid, sizeof(it->bvid), "BV1xx411c7m%c", 'A' + k);
			snprintf(it->title, sizeof(it->title), "some fairly long video title number %d 一个中文标题测试", k);
			snprintf(it->owner, sizeof(it->owner), "uploader-%d", k);
			snprintf(it->dur, sizeof(it->dur), "1%d:0%d", k % 6, k % 10);
			it->th = NULL;
		}
		nitems = 16;
		snprintf(page_title, sizeof(page_title), "bench");
		state = ST_LIST;
		scroll_y = 0;
		lay_invalidate();
		render(); /* builds the layer, first frame is the expensive one */
		t0 = nowsec();
		for (k = 0; k < bench_n; k++) { scroll_y = (k * 7) % 1400; render(); }
		t1 = nowsec();
		fprintf(stderr, "bench render  : %.2f ms/frame  (%d frames, 480x800)\n", 1000.0 * (t1 - t0) / bench_n, bench_n);
		lay_invalidate();
		t0 = nowsec();
		render();
		t1 = nowsec();
		fprintf(stderr, "bench rebuild : %.2f ms  (what every frame used to cost: all 16 rows repainted)\n", 1000.0 * (t1 - t0));
		t0 = nowsec();
		for (k = 0; k < bench_n; k++) {
			int y, x;
			for (y = 0; y < FBH; y++) {
				const uint32_t *s = (const uint32_t *)(FB + (size_t)y * FBLN);
				uint32_t *d = (uint32_t *)scratch + (size_t)y * FBW;
				for (x = 0; x < FBW; x++) {
					uint32_t v = s[x];
					d[x] = ((v & 0xffu) << 16) | (v & 0xff00u) | ((v >> 16) & 0xffu) | 0xff000000u;
				}
			}
		}
		t1 = nowsec();
		fprintf(stderr, "bench present : %.2f ms/frame  (swizzle 480x800 to rgba)\n", 1000.0 * (t1 - t0) / bench_n);
		free(scratch);
		return 0;
	}

	history_load();
	if (boot_api() < 0) fprintf(stderr, "warn: no wbi, search may fail\n");

	if (direct && !shot_mode) {
		Item it; memset(&it, 0, sizeof(it));
		snprintf(it.bvid, sizeof(it.bvid), "%s", direct);
		play_item(&it);
		return 0;
	}

	state = ST_LIST;
	if (want_search) do_search();
	else if (g_home_hot) do_popular();
	else do_recommend();
#ifdef PLAT_WIN
	if (!direct && !shot_mode && !want_search) {
		char cbv[16];
		if (clip_find_bv(cbv)) {
			Item ci;
			memset(&ci, 0, sizeof ci);
			snprintf(ci.bvid, sizeof ci.bvid, "%s", cbv);
			detail_open(&ci);
		}
	}
#endif
#ifndef PLAT_ANDROID
	if (shot_mode) { const char *ls = getenv("BILI_SHEET"); if (ls) { g_lang_sheet = 1; g_lang_close = atoi(ls) > 1; } }
#endif
	if (shot_mode) { while (thumbs_step()) {} render(); save_ppm(shot_path ? shot_path : "shot.ppm"); return 0; }
#ifndef PLAT_WIN
	if (in_fd < 0) in_fd = in_open();
#endif
	kbd_layout();
	render();
	bak_present();
	for (;;) {
#ifndef PLAT_ANDROID
		int pgot = profile_tick();
		int ugot = users_pump();
		int bgot = batch_tick();
		int lgot = login_tick() | verify_tick() | pgot | ugot | bgot;
		if (g_pending_menu && state == ST_LIST) {
			int pm = g_pending_menu; g_pending_menu = 0;
			if (pm == 2) {
				int li = hit_list(g_pm_x, g_pm_y);
				if (li >= 0 && li < nitems && g_page_mode != 3 && g_page_mode != 4) g_item_menu = li;
			}
			render(); bak_present(); continue;
		}
		if (bak_poll((state == ST_LOGIN || state == ST_VERIFY) ? 30 : 50) || lgot) { render(); bak_present(); }
#else
		if (bak_poll(50)) { render(); bak_present(); }
#endif
		else if (thumbs_step()) { render(); bak_present(); }
		if (g_quit) break;
	}
	return 0;
}
#else
static void android_cmd(struct android_app *app, int32_t cmd)
{
	switch (cmd) {
	case APP_CMD_INIT_WINDOW:
		if (app->window) {
			g_awin = app->window;
			if (j_window_size(&g_win_w, &g_win_h) != 0) { g_win_w = 0; g_win_h = 0; }
			ANativeWindow_setBuffersGeometry(g_awin, 480, 800, WINDOW_FORMAT_RGBA_8888);
			g_dirty = 1;
		}
		break;
	case APP_CMD_TERM_WINDOW:
		g_awin = NULL;
		break;
	case APP_CMD_DESTROY:
		g_quit = 1;
		break;
	}
}

JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeSetCookie(JNIEnv *env, jclass cls, jstring jc)
{
	const char *c = jc ? (*env)->GetStringUTFChars(env, jc, NULL) : NULL;
	char *d;
	(void)cls;
	g_cookie[0] = 0;
	if (c) { snprintf(g_cookie, sizeof g_cookie, "%s", c); (*env)->ReleaseStringUTFChars(env, jc, c); }
	g_login_uname[0] = 0;
	g_my_mid = 0;
	if (g_cookie[0]) {
		d = api_get("https://api.bilibili.com/x/web-interface/nav");
		if (d) {
			if (strstr(d, "\"isLogin\":true")) {
				char *u = jstr(d, "uname", 0);
				if (u) { snprintf(g_login_uname, sizeof g_login_uname, "%s", u); free(u); }
				{ long long m = jnum(d, "mid", 0); if (m > 0) g_my_mid = m; }
			}
			free(d);
		}
	}
	g_dirty = 1;
}
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeOpenMsg(JNIEnv *env, jclass cls)
{
	(void)env; (void)cls;
	msg_open(); g_dirty = 1;
}
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeOpenDynamic(JNIEnv *env, jclass cls)
{
	(void)env; (void)cls;
	dyn_open(); g_dirty = 1;
}
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeOpenCache(JNIEnv *env, jclass cls)
{
	(void)env; (void)cls;
	state = ST_CACHE; cache_scan(); g_dirty = 1;
}
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeOpenHistory(JNIEnv *env, jclass cls)
{
	(void)env; (void)cls;
	history_open(); g_dirty = 1;
}
JNIEXPORT void JNICALL Java_org_damnsmall_bili_BiliActivity_nativeChatInput(JNIEnv *env, jclass cls, jstring jt)
{
	const char *s;
	(void)cls;
	if (!jt) return;
	s = (*env)->GetStringUTFChars(env, jt, NULL);
	if (s) {
		chat_send_text(s);
		(*env)->ReleaseStringUTFChars(env, jt, s);
	}
}
JNIEXPORT jstring JNICALL Java_org_damnsmall_bili_BiliActivity_nativeGetUname(JNIEnv *env, jclass cls)
{
	(void)cls;
	return (*env)->NewStringUTF(env, g_login_uname);
}

static void live_open(int idx)
{
	char title[160];
	if (idx < 0 || idx >= nitems || items[idx].roomid <= 0) return;
	snprintf(title, sizeof title, "%s", items[idx].title);
	snprintf(rv_title, sizeof rv_title, "%s", title);
	g_play_back = ST_LIST;
	g_play_err[0] = 0; g_play_err_t = 0;
	g_video_ended = 0;
	g_playing = 0;
	state = ST_PLAY;
	rv_start_live(items[idx].roomid);
	if (rv_state != 1) {
		snprintf(g_play_err, sizeof g_play_err, "%s", LX("直播解析线程启动失败", "Failed to start live resolver"));
		g_play_err_t = (int)time(NULL);
	}
	g_dirty = 1;
}

void android_main(struct android_app *app)
{
	JNIEnv *env = NULL;
	jclass cls;

	g_app = app;
	app->onAppCmd = android_cmd;
	app->onInputEvent = android_input;
	g_vm = app->activity->vm;
	(*g_vm)->AttachCurrentThread(g_vm, &env, NULL);
	g_act = (*env)->NewGlobalRef(env, app->activity->clazz);
	cls = (*env)->GetObjectClass(env, g_act);
	g_m_http = (*env)->GetMethodID(env, cls, "httpGet", "(Ljava/lang/String;Ljava/lang/String;)[B");
	g_m_post = (*env)->GetMethodID(env, cls, "httpPost", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)[B");
	g_m_play = (*env)->GetMethodID(env, cls, "playVideo", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V");
	g_m_playlive = (*env)->GetMethodID(env, cls, "playLive", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V");
	g_m_stop = (*env)->GetMethodID(env, cls, "stopVideo", "()V");
	g_m_playlocal = (*env)->GetMethodID(env, cls, "playLocal", "(Ljava/lang/String;Ljava/lang/String;JI)V");
	g_m_size = (*env)->GetMethodID(env, cls, "getWindowSize", "()[I");
	g_m_set = (*env)->GetMethodID(env, cls, "showSettings", "()V");
	g_m_filesdir = (*env)->GetMethodID(env, cls, "filesDirPath", "()Ljava/lang/String;");
	g_m_input = (*env)->GetMethodID(env, cls, "showInputDialog", "(Ljava/lang/String;)V");
	g_m_istv = (*env)->GetMethodID(env, cls, "isTelevision", "()Z");
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	if (g_m_istv) {
		g_tv_mode = (*env)->CallBooleanMethod(env, g_act, g_m_istv) ? 1 : 0;
		if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); g_tv_mode = 0; }
	}

	if (font_load_embedded() != 0) return;
	set_surface((unsigned char *)calloc((size_t)480 * 800 * 4, 1), 480, 800);
	{
		const char *dd = NULL;
		jstring jd = g_m_filesdir ? (jstring)(*env)->CallObjectMethod(env, g_act, g_m_filesdir) : NULL;
		if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); jd = NULL; }
		if (jd) dd = (*env)->GetStringUTFChars(env, jd, NULL);
		if (!dd) dd = "/data/data/org.damnsmall.bili/files";
		mkdir(dd, 0700);
		if (chdir(dd) == 0) setenv("HOME", dd, 1);
		if (jd && dd) (*env)->ReleaseStringUTFChars(env, jd, dd);
		if (jd) (*env)->DeleteLocalRef(env, jd);
	}

	boot_api();
	state = ST_LIST;
	do_recommend();
	kbd_layout();

	for (;;) {
		int events;
		struct android_poll_source *source;
		/* block up to one frame when idle, return at once when a redraw is owed */
		while (ALooper_pollAll(g_dirty ? 0 : 16, NULL, &events, (void **)&source) >= 0) {
			if (source) source->process(app, source);
			if (app->destroyRequested) g_quit = 1;
		}
		if (g_quit) break;
		if (g_video_ended) {
			g_video_ended = 0;
			g_playing = 0;
			if (state == ST_PLAY && !g_play_err[0]) state = ST_LIST;
			g_dirty = 1;
		}
		if (rv_state == 2) {
			char *v = NULL, *a = NULL;
			int cancelled, live;
			rv_state = 0;
			pthread_join(rv_th, NULL);
			pthread_mutex_lock(&rv_mu);
			v = rv_vurl; a = rv_aurl; rv_vurl = NULL; rv_aurl = NULL;
			pthread_mutex_unlock(&rv_mu);
			live = rv_live_mode;
			rv_live_mode = 0;
			cancelled = rv_cancel;
			rv_cancel = 0;
			if (cancelled) {
				state = ST_LIST;
			} else if (live) {
				if (v) {
					char hdr[512];
					snprintf(hdr, sizeof(hdr), "Referer: https://live.bilibili.com/\r\nUser-Agent: %s\r\n", UA_D);
					g_my_token = ++g_token_seq;
					g_video_ended = 0;
					j_play_live(v, hdr, rv_title, g_my_token);
					g_playing = 1;
				} else {
					snprintf(g_play_err, sizeof(g_play_err), "%s", LX("直播流解析失败（未开播、被风控或网络错误）", "Failed to resolve live stream (offline, blocked or network error)"));
					g_play_err_t = (int)time(NULL);
				}
			} else if (v) {
				char hdr[512];
				snprintf(hdr, sizeof(hdr), "Referer: %s\r\nUser-Agent: %s\r\n", REF, UA_D);
				g_my_token = ++g_token_seq;
				g_video_ended = 0;
				j_play_video(v, hdr, a ? a : "", g_my_token);
				g_playing = 1;
			} else {
				snprintf(g_play_err, sizeof(g_play_err), "playurl gave no avc1 stream (wbi rejected, or paid/vip only)");
				g_play_err_t = (int)time(NULL);
			}
			free(v); free(a);
			g_dirty = 1;
		}
		if (state == ST_PLAY && rv_state == 1) g_dirty = 1;
		if (g_play_err[0] && g_play_err_t && (int)time(NULL) - g_play_err_t > 5) {
			g_play_err[0] = 0; g_play_err_t = 0; state = ST_LIST; g_dirty = 1;
		}
		if (g_dirty && g_awin) {
			render();
			tv_cursor_draw();
			bak_present();
			g_dirty = 0;
		} else if (!g_down && nowsec() - g_last_input > 0.25 && thumbs_step()) {
			/* one cover per idle frame, never while dragging */
		}
	}
}
#endif
