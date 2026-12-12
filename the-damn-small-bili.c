/*
 * the-damn-small-bili — a bilibili client that fucks the big chrome.
 * a 512MB phone should not pay a 500MB protection fee to a webview,
 * so we talk to the public api, decode avc1 with ffmpeg, and blit fb0.
 * no chrome, no webview, no javascript engine — still a bilibili client.
 *
 * strategy: straight to the public web API (bilibili-API-collect),
 * wbi sign it, grab the dash stream, let ffmpeg decode avc1 only,
 * blit directly into /dev/graphics/fb0.
 *
 * build: arm-linux-gnueabihf-gcc -O2 -static -o the-damn-small-bili the-damn-small-bili.c
 * use:   the-damn-small-bili BV1xxxxxxxxx        play
 *        the-damn-small-bili -i BV1xxxxxxxxx     print stream info only
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>

#define UA "Mozilla/5.0 (Linux; Android 4.1.2; GT-S7562C) AppleWebKit/537.36 Chrome/40 Mobile Safari/537.36"
#define REFERER "https://www.bilibili.com/"
/* the video cdn 403s any mobile UA, it wants a desktop chrome string */
#define UA_DESK "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
#define MAXBUF (2*1024*1024)

static char g_b3[80], g_b4[200];

/* ---------- tiny shell helpers ---------- */
static char *sh(const char *fmt, ...)
{
	char cmd[4096];
	char *buf;
	size_t n = 0, cap = 8192;
	va_list ap;
	FILE *p;

	va_start(ap, fmt);
	vsnprintf(cmd, sizeof(cmd), fmt, ap);
	va_end(ap);

	p = popen(cmd, "r");
	if (!p) return NULL;
	buf = malloc(cap);
	if (!buf) { pclose(p); return NULL; }
	while (!feof(p)) {
		if (n + 4096 >= cap) {
			cap *= 2;
			if (cap > MAXBUF) break;
			buf = realloc(buf, cap);
			if (!buf) { pclose(p); return NULL; }
		}
		n += fread(buf + n, 1, 4096, p);
	}
	buf[n] = 0;
	pclose(p);
	return buf;
}

/* printf '%s' "$1" | md5sum  — busybox has md5sum, no libcrypto needed */
static void md5hex(const char *s, char out[33])
{
	char *r = sh("printf '%%s' '%s' | md5sum | cut -c1-32", s);
	if (r) {
		memcpy(out, r, 32);
		out[32] = 0;
		free(r);
	} else {
		strcpy(out, "00000000000000000000000000000000");
	}
}


/* bilibili ships urls with \u0026 (= &) and \/ escapes */
static void json_unescape(char *s)
{
	char *d = s;
	while (*s) {
		if (*s == '\\') {
			s++;
			if (*s == 'u') {
				unsigned v = 0;
				int k;
				for (k = 1; k <= 4; k++) {
					char c = s[k];
					v <<= 4;
					if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
					else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
					else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
				}
				*d++ = (char)v;
				s += 5;
			} else if (*s == '/') { *d++ = '/'; s++; }
			else if (*s == 'n') { *d++ = '\n'; s++; }
			else if (*s == 't') { *d++ = '\t'; s++; }
			else *d++ = *s++;
		} else {
			*d++ = *s++;
		}
	}
	*d = 0;
}

/* ---------- json-ish scraping ---------- */
static char *json_str(const char *doc, const char *key)
{
	const char *p = doc, *s, *e;
	char *out;
	size_t len;
	char pat[64];

	snprintf(pat, sizeof(pat), "\"%s\":\"", key);
	while ((p = strstr(p, pat)) != NULL) {
		p += strlen(pat);
		s = p;
		e = s;
		while (*e && *e != '"') e++;
		len = (size_t)(e - s);
		out = malloc(len + 1);
		if (!out) return NULL;
		memcpy(out, s, len);
		out[len] = 0;
		json_unescape(out);
		return out;
	}
	return NULL;
}

/* numbers are unquoted: "cid":44298866008 */
static int json_int(const char *doc, const char *key, long *v)
{
	char pat[64];
	const char *p = doc;
	snprintf(pat, sizeof(pat), "\"%s\":", key);
	if ((p = strstr(p, pat)) == NULL) return -1;
	p += strlen(pat);
	while (*p == ' ' || *p == '"') p++;
	*v = atol(p);
	return 0;
}

/* key of wbi: take the 32-hex basename out of a cdn url */
static void wbi_key_from(const char *url, char out[33])
{
	const char *slash = strrchr(url, '/');
	const char *dot;
	if (!slash) { strcpy(out, ""); return; }
	slash++;
	dot = strchr(slash, '.');
	if (!dot) dot = slash + strlen(slash);
	memcpy(out, slash, (size_t)(dot - slash) < 32 ? (size_t)(dot - slash) : 32);
	out[32] = 0;
}

static const int MIXIN[64] = {
	46,47,18,2,53,8,23,32,15,50,10,31,58,3,45,35,27,43,5,49,33,9,42,19,
	29,28,14,39,12,38,41,13,37,48,7,16,24,55,40,61,26,17,0,1,60,51,30,4,
	22,25,54,21,56,59,6,63,57,62,11,36,20,34,44,52
};

static void mixin_key(const char *img, const char *sub, char out[33])
{
	char raw[80];
	int i;
	snprintf(raw, sizeof(raw), "%s%s", img, sub);
	for (i = 0; i < 32; i++) out[i] = raw[MIXIN[i]];
	out[32] = 0;
}

/* ---------- network ---------- */
static char *api_get(const char *url)
{
	return sh("curl -sS -m 25 -A '%s' -e '%s' -H 'Cookie: buvid3=%s; buvid4=%s' '%s' 2>/dev/null",
		  UA, REFERER, g_b3, g_b4, url);
}

static void fingerprint(void)
{
	char *d = api_get("https://api.bilibili.com/x/frontend/finger/spi");
	char *v;
	if (!d) return;
	v = json_str(d, "b_3");
	if (v) { snprintf(g_b3, sizeof(g_b3), "%s", v); free(v); }
	v = json_str(d, "b_4");
	if (v) { snprintf(g_b4, sizeof(g_b4), "%s", v); free(v); }
	free(d);
}

/* ---------- wbi ---------- */
static char g_wbi[33];

static void load_wbi(void)
{
	char *d = api_get("https://api.bilibili.com/x/web-interface/nav");
	char *img, *sub, k1[33], k2[33];
	if (!d) return;
	img = json_str(d, "img_url");
	sub = json_str(d, "sub_url");
	if (img && sub) {
		wbi_key_from(img, k1);
		wbi_key_from(sub, k2);
		mixin_key(k1, k2, g_wbi);
	}
	free(img); free(sub); free(d);
}

static void url_enc(char *dst, const char *src)
{
	while (*src) {
		if (isalnum((unsigned char)*src) || *src == '-' || *src == '_' ||
		    *src == '.' || *src == '~') {
			*dst++ = *src;
		} else {
			sprintf(dst, "%%%02X", (unsigned char)*src);
			dst += 3;
		}
		src++;
	}
	*dst = 0;
}

/* ---------- framebuffer ---------- */
static unsigned char *fbp;
static int FB_W, FB_H, FB_BPP, FB_LINE;
static int fb_fd = -1;

static int fb_open(void)
{
	const char *paths[] = { "/dev/fb0", "/dev/graphics/fb0", "/dev/fb", NULL };
	struct fb_var_screeninfo vi;
	struct fb_fix_screeninfo fi;
	int i;

	for (i = 0; paths[i]; i++) {
		fb_fd = open(paths[i], O_RDWR);
		if (fb_fd < 0) continue;
		if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &vi) < 0 ||
		    ioctl(fb_fd, FBIOGET_FSCREENINFO, &fi) < 0) {
			close(fb_fd); fb_fd = -1; continue;
		}
		FB_W = vi.xres; FB_H = vi.yres; FB_BPP = vi.bits_per_pixel; FB_LINE = fi.line_length;
		fbp = mmap(NULL, (size_t)FB_LINE * vi.yres_virtual, PROT_READ | PROT_WRITE,
			   MAP_SHARED, fb_fd, 0);
		if (fbp == MAP_FAILED) { fbp = NULL; close(fb_fd); fb_fd = -1; continue; }
		fprintf(stderr, "fb: %s %dx%d %dbpp line=%d\n", paths[i], FB_W, FB_H, FB_BPP, FB_LINE);
		return 0;
	}
	return -1;
}

/* ffmpeg already pads to exactly FB_W x FB_H, so it is a plain row copy */
static void fb_blit(const unsigned char *frame)
{
	int y;
	if (FB_BPP == 32) {
		for (y = 0; y < FB_H; y++)
			memcpy(fbp + (size_t)y * FB_LINE, frame + (size_t)y * FB_W * 4, (size_t)FB_W * 4);
	} else if (FB_BPP == 16) {
		for (y = 0; y < FB_H; y++)
			memcpy(fbp + (size_t)y * FB_LINE, frame + (size_t)y * FB_W * 2, (size_t)FB_W * 2);
	}
}

/* ---------- stream resolve ---------- */
static char *pick_video_url(const char *doc)
{
	/* walk each "baseUrl":" and accept only the ones whose codecs is avc1 */
	const char *p = doc;
	while ((p = strstr(p, "\"baseUrl\":\"")) != NULL) {
		const char *s = p + 11, *e = s, *c;
		char *url;
		size_t len;
		while (*e && *e != '"') e++;
		len = (size_t)(e - s);
		c = strstr(e, "\"codecs\":\"");
		if (c && strncmp(c + 10, "avc1", 4) == 0) {
			url = malloc(len + 1);
			memcpy(url, s, len);
			url[len] = 0;
			json_unescape(url);
			return url;
		}
		p = e;
	}
	return NULL;
}

static char *pick_audio_url(const char *doc)
{
	const char *a = strstr(doc, "\"audio\":[");
	const char *p;
	if (!a) return NULL;
	p = strstr(a, "\"baseUrl\":\"");
	if (!p) return NULL;
	p += 11;
	{
		const char *e = p;
		char *url;
		while (*e && *e != '"') e++;
		url = malloc((size_t)(e - p) + 1);
		memcpy(url, p, (size_t)(e - p));
		url[e - p] = 0;
		json_unescape(url);
		return url;
	}
}

int main(int argc, char **argv)
{
	const char *bvid = NULL;
	int info_only = 0;
	char *view, *play;
	long cid = 0;
	char params[1024], sig[1100], rid[33];
	char url[2048];
	char *vurl, *aurl;
	double fps = 25.0;
	char *fps_s;
	int frame_bytes, i;

	if (argc < 2) {
		fprintf(stderr, "usage: the-damn-small-bili [-i] BV1xxxxxxxxx\n");
		return 2;
	}
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-i")) info_only = 1;
		else bvid = argv[i];
	}
	if (!bvid) {
		fprintf(stderr, "usage: the-damn-small-bili [-i] BV1xxxxxxxxx\n");
		return 2;
	}

	fingerprint();
	if (!g_b3[0]) fprintf(stderr, "warn: no buvid, api may 412\n");
	load_wbi();
	if (!g_wbi[0]) { fprintf(stderr, "no wbi key\n"); return 1; }

	snprintf(url, sizeof(url), "https://api.bilibili.com/x/web-interface/view?bvid=%s", bvid);
	view = api_get(url);
	if (!view) { fprintf(stderr, "view failed\n"); return 1; }
	if (json_int(view, "cid", &cid) < 0) { fprintf(stderr, "no cid\n"); return 1; }

	{
		long wts = (long)time(NULL);
		char bv_esc[256];
		/* bvid is alnum, escape anyway for safety */
		url_enc(bv_esc, bvid);
		snprintf(params, sizeof(params),
			 "bvid=%s&cid=%ld&fnval=16&fnver=0&fourk=1&qn=16&wts=%ld", bv_esc, cid, wts);
		snprintf(sig, sizeof(sig), "%s%s", params, g_wbi);
		md5hex(sig, rid);
	}
	snprintf(url, sizeof(url),
		 "https://api.bilibili.com/x/player/wbi/playurl?%s&w_rid=%s", params, rid);
	play = api_get(url);
	if (!play) { fprintf(stderr, "playurl failed\n"); return 1; }
	if (strstr(play, "\"code\":-") && !strstr(play, "\"code\":0")) {
		char *m = json_str(play, "message");
		fprintf(stderr, "playurl refused: %s\n", m ? m : "?");
		free(m);
		return 1;
	}

	vurl = pick_video_url(play);
	aurl = pick_audio_url(play);
	if (!vurl) { fprintf(stderr, "no avc1 stream (only hevc?)\n"); return 1; }

	fps_s = json_str(play, "frameRate");
	if (fps_s) { fps = atof(fps_s); if (fps < 1 || fps > 120) fps = 25.0; free(fps_s); }
	printf("bvid: %s\ncid: %ld\nfps: %.3f\nvideo(avc1): %s\naudio: %s\n",
	       bvid, cid, fps, vurl, aurl ? aurl : "(none)");

	if (info_only) return 0;

	if (fb_open() < 0) { fprintf(stderr, "no framebuffer\n"); return 1; }

	frame_bytes = FB_W * FB_H * (FB_BPP == 16 ? 2 : 4);
	{
		unsigned char *frame = malloc((size_t)frame_bytes);
		FILE *vp;
		char cmd[4096];
		struct timespec t0, t1;
		long frame_no = 0;

		if (!frame) return 1;

		snprintf(cmd, sizeof(cmd),
			 "ffmpeg -loglevel error -re -user_agent '%s' "
			 "-headers 'Referer: https://www.bilibili.com/\r\n' -i '%s' -an -vf "
			 "'scale=%d:%d:force_original_aspect_ratio=decrease,pad=%d:%d:(ow-iw)/2:(oh-ih)/2' "
			 "-pix_fmt %s -f rawvideo - 2>/dev/null",
			 UA_DESK, vurl, FB_W, FB_H, FB_W, FB_H, FB_BPP == 16 ? "rgb565le" : "bgra");

		vp = popen(cmd, "r");
		if (!vp) { fprintf(stderr, "ffmpeg not started\n"); return 1; }

		if (aurl) {
			snprintf(cmd, sizeof(cmd),
				 "ffmpeg -loglevel error -re -user_agent '%s' "
				 "-headers 'Referer: https://www.bilibili.com/\r\n' -i '%s' -vn -f alsa default >/dev/null 2>&1 &",
				 UA_DESK, aurl);
			if (system(cmd) != 0) fprintf(stderr, "audio start failed\n");
		}

		clock_gettime(CLOCK_MONOTONIC, &t0);
		while (fread(frame, 1, (size_t)frame_bytes, vp) == (size_t)frame_bytes) {
			fb_blit(frame);
			frame_no++;
			if ((frame_no & 31) == 0) {
				clock_gettime(CLOCK_MONOTONIC, &t1);
				fprintf(stderr, "\rframe %ld  %.1f fps",
					frame_no,
					frame_no / ((t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9));
			}
		}
		fprintf(stderr, "\n[stream ended]\n");
		pclose(vp);
	}

	(void)view;
	return 0;
}
