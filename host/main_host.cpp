// PC test harness: runs the game modules (source/) with a software renderer.
//   host <romfs> <pages dir> script <script.txt> <outdir>   scripted input + PPM screenshots
//   host <romfs> <pages dir> tas <tas.bin> <outdir> [assisted] [skip]
//        plays a TAS, screenshots on every room entry, prints the log and timing
//   host <romfs> <pages dir> search <tas.bin> <from> <to>    tries TAS start offsets headlessly
// Script lines: "<frames> <buttons>" (L R U D J X G, N/P room, M map, '-' none), "shot <name>", "tp x y".
#include "../source/platform/platform.h"
#include "../source/platform/rectunion.h"
#include "../source/platform/clip2d.h"
#include <stdint.h>
#include <string>
#include "../source/core/settings.h"
#include <algorithm>
#include <chrono>
#include <map>
std::map<std::string,int> gRH;
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

static std::string romfs, pagesDir;
static std::vector<std::vector<uint8_t>> pages; // RGBA 1024x1024
// The host mirrors the 3DS: a 400x225 framebuffer, the 320x180 game view scaled 1.25x, the Overworld UI drawn in 400x225 units (plat_ui)
#define FBW 400
#define FBH 225
static uint8_t fb[FBH][FBW][3];
static bool uiSpace = false;
void plat_ui(bool on) { uiSpace = on; }
static bool tintMul = false;
void plat_tint_mode(bool multiply) { tintMul = multiply; }
// Render targets (plat_rt_*): premultiplied RGBA, mapped 1:1 onto game pixels (no 1.25 scale, no zoom), like the 3DS path.
struct HRt { std::vector<uint8_t> px; int w = 0, h = 0; bool used = false; float ox = 0.f, oy = 0.f; bool unit = false; };
static HRt hrts[32]; static int hrtCur = -1, hrtBase = -1; // hrtBase: what plat_rt_set(-1) returns to
static inline float SC() { return hrtCur >= 0 ? (uiSpace ? 1.f : hrts[hrtCur].unit ? 1.f : (float)hrts[hrtCur].w / 320.f) : (uiSpace ? 1.f : 1.25f); } // in a target: UI units are its texels, like the 3DS plat_ui
bool plat_zoomOn = false; float plat_zoomS = 1, plat_zoomCx = 0, plat_zoomCy = 0, plat_zoomOx = 0, plat_zoomOy = 0;
#define ZOOM_XY(x, y) do { if (hrtCur >= 0) { x += hrts[hrtCur].ox; y += hrts[hrtCur].oy; } else if (plat_zoomOn && !uiSpace) plat_zv(x, y); } while (0) // a target: its origin offset, no zoom
#define ZOOM_S() (plat_zoomOn && !uiSpace && hrtCur < 0 ? plat_zoomS : 1.f)
static bool rasterize = true;
static std::vector<uint8_t> fontPage; static int fontH = 256; // RGBA 1024 x fontH
static std::vector<uint8_t> fontHiPage; static int fontHiW = 512, fontHiH = 256; // the hi-res menu font (font_hi)

uint8_t *plat_load(const char *name, size_t *size) {
	std::string p = name[0] == '/' ? std::string(name) : romfs + "/" + name;
	FILE *f = fopen(p.c_str(), "rb");
	if (!f) return nullptr;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *d = (uint8_t *)malloc(n);
	if (fread(d, 1, n, f) != (size_t)n) { free(d); fclose(f); return nullptr; }
	fclose(f);
	*size = n; return d;
}
bool plat_asset_exists(const char *name) {
	std::string p = name[0] == '/' ? std::string(name) : romfs + "/" + name;
	FILE *f = fopen(p.c_str(), "rb");
	if (!f) return false;
	fclose(f);
	return true;
}
// Host saves are off unless CELESTE_SAVEDIR is set (test runs must not read or write profiles).
uint8_t *plat_save_read(int slot, size_t *size) {
	const char *dir = getenv("CELESTE_SAVEDIR"); if (!dir) return nullptr;
	std::string p = std::string(dir) + "/save" + std::to_string(slot) + ".bin";
	FILE *f = fopen(p.c_str(), "rb"); if (!f) return nullptr;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *d = n > 0 ? (uint8_t *)malloc(n) : nullptr;
	if (d && fread(d, 1, n, f) != (size_t)n) { free(d); d = nullptr; }
	fclose(f); *size = d ? n : 0; return d;
}
bool plat_save_write(int slot, const void *data, size_t size) {
	const char *dir = getenv("CELESTE_SAVEDIR"); if (!dir) return true;
	std::string p = std::string(dir) + "/save" + std::to_string(slot) + ".bin";
	if (!size) { remove(p.c_str()); return true; }
	FILE *f = fopen(p.c_str(), "wb"); if (!f) return false;
	bool ok = fwrite(data, 1, size, f) == size; fclose(f); return ok;
}
// Host: the write is synchronous (deterministic harness); a failure is queued for plat_save_take_failed like the 3DS thread's.
static int g_failedSlot = -1;
bool plat_save_write_async(int slot, const void *data, size_t size) { bool ok = plat_save_write(slot, data, size); if (!ok) g_failedSlot = slot; return true; }
void plat_save_drain() {}
int plat_save_take_failed() { int s = g_failedSlot; g_failedSlot = -1; return s; }
bool plat_snd_init() { return false; } // silent in the harness
void plat_snd_exit() {}
int plat_snd_find(const char *) { return -1; }
bool plat_snd_info(int, bool *, bool *, float *, float *) { return false; }
int plat_snd_start(int, float, float, float, const uint32_t *, const float *, int) { return -1; }
void plat_snd_voice(int, float, float, float) {}
void plat_snd_stop(int) {}
bool plat_snd_active(int) { return false; }
void plat_snd_pause(int, bool) {}
void plat_snd_update() {}
void plat_set_volumes(float, float) {}
void plat_snd_resume() {}
int plat_mus_find(const char *) { return -1; }
bool plat_mus_info(int, bool *) { return false; }
int plat_mus_start(int, float, const uint32_t *, const float *, int) { return -1; }
void plat_mus_params(int, const uint32_t *, const float *, int) {}
void plat_mus_volume(int, float) {}
void plat_mus_stop(int, bool) {}
bool plat_mus_active(int) { return false; }
void plat_mus_pause(int, bool) {}
double plat_prof_us() { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool plat_text_input(const char *, const char *initial, char *out, int maxChars) { // HOST-ONLY stand-in for the 3DS software keyboard
	const char *t = getenv("CELESTE_TEXT"); if (!t || !t[0]) t = initial; if (!t || !t[0]) return false;
	snprintf(out, (size_t)maxChars * 4 + 1, "%s", t); return true;
}
unsigned g_mtnDbg = 0; // overworld 3D diagnostics: 3DS only
void plat_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); }

static bool additiveBlend = false;
static long stPageSw = 0, stRect = 0, stAdd = 0, stTint = 0, stDraw = 0; static int stLastPage = -1, stPg[64];
void plat_additive(bool on) { additiveBlend = on; stAdd++; }
static int blendOp = PB_NORMAL;
void plat_blend_mode(int mode) { blendOp = mode; }
static void blend(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
	if (hrtCur >= 0) { // source-over into the premultiplied target: colour = c*a + dst*(1-a), alpha = a + dst.a*(1-a)
		HRt &t = hrts[hrtCur]; if (x < 0 || y < 0 || x >= t.w || y >= t.h || !a) return;
		uint8_t *p = &t.px[((size_t)y * t.w + x) * 4];
		if (additiveBlend) { p[0] = (uint8_t)fminf(255, p[0] + r * a / 255); p[1] = (uint8_t)fminf(255, p[1] + g * a / 255); p[2] = (uint8_t)fminf(255, p[2] + b * a / 255); p[3] = (uint8_t)fminf(255, p[3] + a * a / 255); return; } // like the 3DS (plat_additive holds in a target too)
		p[0] = (r * a + p[0] * (255 - a)) / 255; p[1] = (g * a + p[1] * (255 - a)) / 255; p[2] = (b * a + p[2] * (255 - a)) / 255; p[3] = a + p[3] * (255 - a) / 255;
		return;
	}
	if (x < 0 || y < 0 || x >= FBW || y >= FBH || !a) return;
	uint8_t *p = fb[y][x];
	if (blendOp != PB_NORMAL) { const int s[3] = {r, g, b}; for (int c = 0; c < 3; c++) { int d = p[c], v = blendOp == PB_SUB ? d - s[c] : blendOp == PB_ADD ? d + s[c] : (2 * s[c] * d + 127) / 255; p[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); } return; }
	if (additiveBlend) { p[0] = (uint8_t)fminf(255, p[0] + r * a / 255); p[1] = (uint8_t)fminf(255, p[1] + g * a / 255); p[2] = (uint8_t)fminf(255, p[2] + b * a / 255); return; }
	p[0] = (r * a + p[0] * (255 - a)) / 255; p[1] = (g * a + p[1] * (255 - a)) / 255; p[2] = (b * a + p[2] * (255 - a)) / 255;
}
void plat_rect(float x, float y, float w, float h, uint32_t c) {
	stRect++; stLastPage = -2;
	{ extern std::map<std::string,int> gRH; char k[64]; snprintf(k, sizeof k, "%.0fx%.0f c%08x", w, h, c); gRH[k]++; }
	if (!rasterize) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	{ float s = SC(); x *= s; y *= s; w *= s; h *= s; }
	for (int j = (int)y; j < (int)(y + h); j++)
		for (int i = (int)x; i < (int)(x + w); i++) blend(i, j, c >> 24, c >> 16, c >> 8, c);
}
// n rects of one opaque colour (platform.h): the pixels plat_rect would cover, drawn as their union (stRect counts the quads actually drawn)
int plat_rects(const float *xywh, int n, uint32_t c) {
	if (n < 2 || (c & 0xFFu) != 0xFFu) { for (int i = 0; i < n; i++) plat_rect(xywh[i * 4], xywh[i * 4 + 1], xywh[i * 4 + 2], xywh[i * 4 + 3], c); return n; }
	static std::vector<IRect> in, out; in.clear(); float s = SC();
	for (int i = 0; i < n; i++) {
		float x = xywh[i * 4], y = xywh[i * 4 + 1], w = xywh[i * 4 + 2], h = xywh[i * 4 + 3]; ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; } x *= s; y *= s; w *= s; h *= s;
		IRect q = {(int)x, (int)y, (int)(x + w), (int)(y + h)};
		if (q.r <= q.l || q.b <= q.t) { for (int k = 0; k < n; k++) plat_rect(xywh[k * 4], xywh[k * 4 + 1], xywh[k * 4 + 2], xywh[k * 4 + 3], c); return n; }
		in.push_back(q);
	}
	rectUnion(in.data(), n, out);
	for (const IRect &q : out) { stRect++; stLastPage = -2; { extern std::map<std::string,int> gRH; char k[64]; snprintf(k, sizeof k, "%dx%d c%08x", q.r - q.l, q.b - q.t, c); gRH[k]++; } if (!rasterize) continue; for (int j = q.t; j < q.b; j++) for (int i = q.l; i < q.r; i++) blend(i, j, c >> 24, c >> 16, c >> 8, c); }
	return (int)out.size();
}
float plat_alpha = 1.0f;
int plat_rt_create(int w, int h) {
	int i = 0; while (i < 32 && hrts[i].used) i++;
	if (i == 32 || w <= 0 || h <= 0 || w > 1024 || h > 1024) return -1;
	hrts[i].px.assign((size_t)w * h * 4, 0); hrts[i].w = w; hrts[i].h = h; hrts[i].used = true; hrts[i].ox = hrts[i].oy = 0.f; hrts[i].unit = false; return i;
}
int plat_rt_create3d(int w, int h) { return plat_rt_create(w, h); } // the host's plat3d keeps its own depth buffer
static int hrtSpare = -1;
int plat_rt_create_spare(int w, int h) { if (getenv("NO_SPARE_RT")) return -1; return hrtSpare = plat_rt_create(w, h); } // NO_SPARE_RT=1: draw without the cached layers
bool plat_rt_spare_alive(int rt) { return rt >= 0 && rt == hrtSpare && hrts[rt].used; }
int plat_battery(bool *charging) { if (charging) *charging = false; const char *b = getenv("HOST_BATTERY"); return b ? atoi(b) : -1; } // no battery on the host: none shown (dev option HOST_BATTERY=<percent> to check the layout)
void plat_rt_free(int rt) { if (rt < 0 || rt >= 32 || !hrts[rt].used) return; if (hrtBase == rt) hrtBase = -1; if (hrtCur == rt) hrtCur = hrtBase; hrts[rt].used = false; hrts[rt].px.clear(); hrts[rt].px.shrink_to_fit(); }
void plat_rt_origin(int rt, float ox, float oy) { if (rt >= 0 && rt < 32 && hrts[rt].used) { hrts[rt].ox = ox; hrts[rt].oy = oy; } }
void plat_rt_point(int) {}
bool plat_rt_write_flipped(int rt, const uint32_t *src) { return plat_rt_write(rt, src); } // the host's targets are linear: one row order
void plat_pages_prefetch_rooms(const int *, int) {}
// host: the quads are replayed through the draw calls they stand for (checks the caller's buffering against the direct path)
static std::vector<PSQuad> hsq[4]; static int hsqGen = 1;
int plat_squads_add(int s, const PSQuad *q, int n) { if (hsq[s].size() + n > 4000) { plat_squads_reset(false); return -1; } const int at = (int)hsq[s].size(); hsq[s].insert(hsq[s].end(), q, q + n); return at; }
int plat_squads_generation() { return hsqGen; }
bool plat_squads_ready(int) { return true; }
void plat_squads_draw(int s, int page, int first, int count, float x, float y) {
	for (int i = first; i < first + count; i++) { const PSQuad &q = hsq[s][(size_t)i]; const float px = x + (float)q.x2 * 0.5f, py = y + (float)q.y2 * 0.5f; const uint32_t tint = q.black ? 0x000000FFu : 0u;
		if (q.rot == 0) plat_draw(page, q.sx, q.sy, q.sw, q.sh, px, py, (float)q.ox, (float)q.oy, 1.f, 1.f, tint);
		else plat_draw_rot(page, q.sx, q.sy, q.sw, q.sh, px, py, (float)q.ox, (float)q.oy, 1.f, 1.f, (float)q.rot * (3.14159265f / 2.f), tint); }
}
void plat_squads_reset(bool) { for (auto &v : hsq) v.clear(); hsqGen++; }
int plat_tiles_create(const PTileQuad *, int) { return -1; }
bool plat_tiles_draw(int, float, float) { return false; }
bool plat_tiles_ready(int) { return false; }
void plat_tiles_free(int) {}
void plat_rt_base(int rt) { hrtBase = (rt >= 0 && rt < 32 && hrts[rt].used) ? rt : -1; }
int plat_rt_height(int rt) { return (rt >= 0 && rt < 32 && hrts[rt].used) ? hrts[rt].h : 0; }
void plat_rt_unit(int rt) { if (rt >= 0 && rt < 32 && hrts[rt].used) hrts[rt].unit = true; }
// STEREO_DEPTH=0..1 renders both eyes from one simulation tick. The normal shot
// is the left eye and .right.ppm is the right eye. No handheld display hardware needed.
static int hostStereoRt = -1;
static bool hostStereoDrawing = false, hostStereoPair = false;
static float hostDepth;
static uint8_t rightEye[FBH][FBW][3];
bool plat_stereo_begin() {
	static const char *setting = getenv("STEREO_DEPTH");
	hostStereoPair = false;
	if (!setting || !game_stereo_allowed()) return false;
	hostDepth = fminf(1.f, fmaxf(0.f, (float)atof(setting)));
	if (!hostDepth) return false;
	if (hostStereoRt < 0) hostStereoRt = plat_rt_create(FBW, FBH);
	if (hostStereoRt < 0) return false;
	hostStereoDrawing = true;
	memset(rightEye, 0, sizeof rightEye);
	memset(fb, 0, sizeof fb);
	plat_rt_set(hostStereoRt); plat_rt_clear(0);
	return true;
}
void plat_stereo_layer(StereoPlane plane, bool flip) {
	if (!hostStereoDrawing) return;
	bool zoom = plat_zoomOn, ui = uiSpace;
	plat_zoomOn = false; uiSpace = true; hrtCur = -1;
	static uint8_t leftEye[FBH][FBW][3];
	for (int eye = 0; eye < 2; eye++) {
		if (eye) { memcpy(leftEye, fb, sizeof fb); memcpy(fb, rightEye, sizeof fb); }
		StereoView view = stereoView(plane, hostDepth, eye != 0);
		plat_rt_blit(hostStereoRt, RT_BLIT_OVER, view.x, 0, view.width, FBH, 1.f, flip);
	}
	memcpy(rightEye, fb, sizeof fb); memcpy(fb, leftEye, sizeof fb);
	plat_zoomOn = zoom; uiSpace = ui;
	hostStereoDrawing = plane != STEREO_WORLD;
	hostStereoPair = !hostStereoDrawing;
	plat_rt_set(-1);
	if (hostStereoDrawing) plat_rt_clear(0);
}
void plat_rt_set(int rt) { if (rt < 0) rt = hrtBase; if (rt < 0 && hostStereoDrawing) rt = hostStereoRt; hrtCur = (rt >= 0 && rt < 32 && hrts[rt].used) ? rt : -1; }
void plat_rt_clear(uint32_t rgba) { if (hrtCur < 0) return; HRt &t = hrts[hrtCur]; for (size_t i = 0; i < (size_t)t.w * t.h; i++) { uint8_t *p = &t.px[i * 4]; p[0] = rgba >> 24; p[1] = (rgba >> 16) & 255; p[2] = (rgba >> 8) & 255; p[3] = rgba & 255; } } // the colour is stored as given: premultiplied, like the 3DS target clear
void plat_rt_draw_sub(int rt, int sx, int sy, int sw, int sh, float x, float y);
void plat_rt_draw_rect(int rt, float sx, float sy, float sw, float sh, float x, float y) { bool z = plat_zoomOn; plat_zoomOn = false; plat_rt_draw_sub(rt, (int)sx, (int)sy, (int)sw, (int)sh, x, y); plat_zoomOn = z; }
void plat_rt_draw(int rt, int blend, float alpha) { (void)blend; (void)alpha; if (rt < 0 || rt >= 32 || !hrts[rt].used) return; plat_rt_draw_rect(rt, 0, 0, hrts[rt].w, hrts[rt].h, 0, 0); } // host: whole target 1:1, alpha not applied
void plat_rt_draw_sub_begin() {}
void plat_rt_draw_sub_end() {}
// A rect of the target drawn 1:1 at game position (x, y) over the screen: premultiplied source-over.
void plat_rt_draw_sub(int rt, int sx, int sy, int sw, int sh, float x, float y) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used || hrtCur == rt) return;
	stDraw++; stLastPage = -3;
	if (!rasterize) return;
	HRt &t = hrts[rt];
	ZOOM_XY(x, y); float z = ZOOM_S(), s = SC(); x *= s; y *= s; float sc = z * s;
	int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	for (int py = (int)floorf(y); py < (int)ceilf(y + sh * sc); py++)
		for (int px = (int)floorf(x); px < (int)ceilf(x + sw * sc); px++) {
			if (px < 0 || py < 0 || px >= dw || py >= dh) continue;
			int u = (int)((px + 0.5f - x) / sc), v = (int)((py + 0.5f - y) / sc);
			if (u < 0 || v < 0 || u >= sw || v >= sh) continue;
			const uint8_t *q = &t.px[((size_t)(sy + v) * t.w + sx + u) * 4]; uint8_t a = q[3]; if (!a) continue;
			uint8_t *p = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
			for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255, q[c] + p[c] * (255 - a) / 255);
			if (hrtCur >= 0) p[3] = (uint8_t)std::min(255, a + p[3] * (255 - a) / 255);
		}
}
// plat_rt_blit: the whole target into the game-space rect (x, y, w, h) of the current target (modes: see platform.h)
void plat_rt_blit(int rt, int mode, float x, float y, float w, float h, float alpha, bool flipX) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used || hrtCur == rt || !rasterize) return;
	HRt &t = hrts[rt];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	float s = SC(); x *= s; y *= s; w *= s; h *= s;
	int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	for (int py = (int)floorf(y); py < (int)ceilf(y + h); py++)
		for (int px = (int)floorf(x); px < (int)ceilf(x + w); px++) {
			if (px < 0 || py < 0 || px >= dw || py >= dh) continue;
			float fu = (px + 0.5f - x) / w * t.w, fv = (py + 0.5f - y) / h * t.h;
			if (fu < 0 || fv < 0 || fu >= t.w || fv >= t.h) continue;
			if (flipX) fu = (float)t.w - fu; // mirrored inside the same destination rect
			if (fu >= t.w) fu = (float)t.w - 0.001f;
			uint8_t *p = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
			if (mode != RT_BLIT_OVER) {
				float gx = fu - 0.5f, gy = fv - 0.5f; int x0 = (int)floorf(gx), y0 = (int)floorf(gy); float tx = gx - x0, ty = gy - y0; float v[4] = {0, 0, 0, 0};
				for (int c = 0; c < 4; c++)
					for (int k = 0; k < 4; k++) { int xx = std::min(std::max(x0 + (k & 1), 0), t.w - 1), yy = std::min(std::max(y0 + (k >> 1), 0), t.h - 1); v[c] += ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty) * t.px[((size_t)yy * t.w + xx) * 4 + c]; }
				for (int c = 0; c < 4; c++) v[c] *= alpha;
				if (mode == RT_BLIT_DARKEN) { for (int c = 0; c < 3; c++) { int d = (int)p[c] - (int)(v[c] + 0.5f); p[c] = (uint8_t)(d < 0 ? 0 : d); } }
				else if (mode == RT_BLIT_MASKRGB) { for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255.f, v[c] + 0.5f); }
				else if (mode == RT_BLIT_OVERLIN) { for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255.f, v[c] + p[c] * (1.f - v[3] / 255.f) + 0.5f); if (hrtCur >= 0) p[3] = (uint8_t)std::min(255.f, v[3] + p[3] * (1.f - v[3] / 255.f) + 0.5f); }
				else { for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255.f, p[c] + v[c] * (v[3] / 255.f) + 0.5f); }
			} else {
				const uint8_t *q = &t.px[((size_t)(int)fv * t.w + (int)fu) * 4]; uint8_t a = q[3]; if (!a) continue;
				for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255, q[c] + p[c] * (255 - a) / 255);
				if (hrtCur >= 0) p[3] = (uint8_t)std::min(255, a + p[3] * (255 - a) / 255);
			}
		}
}
void plat_rt_blit_flat(int rt, float x, float y, float w, float h, float r, float g, float b) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used || hrtCur == rt || !rasterize || w <= 0.f || h <= 0.f) return;
	HRt &t = hrts[rt];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	float s = SC(); x *= s; y *= s; w *= s; h *= s;
	int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	auto b8 = [](float v) { return (int)(std::min(std::max(v, 0.f), 1.f) * 255.f + 0.5f); }; const int c8[3] = {b8(r), b8(g), b8(b)};
	for (int py = std::max((int)floorf(y), 0); py < std::min((int)ceilf(y + h), dh); py++)
		for (int px = std::max((int)floorf(x), 0); px < std::min((int)ceilf(x + w), dw); px++) {
			float fu = (px + 0.5f - x) / w * t.w, fv = (py + 0.5f - y) / h * t.h;
			if (fu < 0.f || fv < 0.f || fu >= (float)t.w || fv >= (float)t.h) continue;
			const uint8_t *q = &t.px[((size_t)(int)fv * t.w + (int)fu) * 4]; const int a = q[3]; if (!a && !q[0] && !q[1] && !q[2]) continue;
			uint8_t *p = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
			for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255, (q[c] * c8[c] + p[c] * (255 - a) + 127) / 255);
			if (hrtCur >= 0) p[3] = (uint8_t)std::min(255, a + (p[3] * (255 - a) + 127) / 255);
		}
}
void plat_rt_blit_sub_tint(int rt, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float r, float g, float b) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used || hrtCur == rt || !rasterize || w <= 0.f || h <= 0.f) return;
	HRt &t = hrts[rt];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	float s = SC(); x *= s; y *= s; w *= s; h *= s;
	int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	const float tint[3] = {r, g, b};
	for (int py = std::max((int)floorf(y), 0); py < std::min((int)ceilf(y + h), dh); py++)
		for (int px = std::max((int)floorf(x), 0); px < std::min((int)ceilf(x + w), dw); px++) {
			float fu = sx + (px + 0.5f - x) / w * sw - 0.5f, fv = sy + (py + 0.5f - y) / h * sh - 0.5f;
			int x0 = (int)floorf(fu), y0 = (int)floorf(fv); float tx = fu - x0, ty = fv - y0;
			uint8_t *p = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
			for (int c = 0; c < 3; c++) {
				float v = 0.f;
				for (int k = 0; k < 4; k++) { int xx = std::min(std::max(x0 + (k & 1), 0), t.w - 1), yy = std::min(std::max(y0 + (k >> 1), 0), t.h - 1); v += ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty) * t.px[((size_t)yy * t.w + xx) * 4 + c]; }
				int d = (int)p[c] - (int)(v * tint[c] + 0.5f); p[c] = (uint8_t)(d < 0 ? 0 : d);
			}
		}
}
// plat_rt_blur: GaussianBlur9 one direction into the current target (host: per destination texel, bilinear source taps k * step source texels away, clamped)
void plat_rt_blur_taps(int src, bool horizontal, int n, const float *off, const float *w) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return;
	HRt &s = hrts[src], &d = hrts[hrtCur];
	for (int py = 0; py < d.h; py++) for (int px = 0; px < d.w; px++) {
		float acc[4] = {0, 0, 0, 0};
		for (int k = 0; k < n; k++) {
			float fu = (px + 0.5f) / d.w * s.w - 0.5f + (horizontal ? off[k] : 0.f), fv = (py + 0.5f) / d.h * s.h - 0.5f + (horizontal ? 0.f : off[k]);
			int x0 = (int)floorf(fu), y0 = (int)floorf(fv); float tx = fu - x0, ty = fv - y0;
			for (int c = 0; c < 4; c++) for (int q = 0; q < 4; q++) { int xx = std::min(std::max(x0 + (q & 1), 0), s.w - 1), yy = std::min(std::max(y0 + (q >> 1), 0), s.h - 1); acc[c] += w[k] * ((q & 1) ? tx : 1 - tx) * ((q >> 1) ? ty : 1 - ty) * s.px[((size_t)yy * s.w + xx) * 4 + c]; }
		}
		uint8_t *p = &d.px[((size_t)py * d.w + px) * 4];
		for (int c = 0; c < 4; c++) p[c] = (uint8_t)std::min(255.f, p[c] + acc[c] + 0.5f);
	}
}
void plat_rt_clear_texels(int x, int y, int w, int h) {
	if (hrtCur < 0 || !rasterize) return; HRt &d = hrts[hrtCur];
	for (int py = std::max(y, 0); py < std::min(y + h, d.h); py++) for (int px = std::max(x, 0); px < std::min(x + w, d.w); px++) memset(&d.px[((size_t)py * d.w + px) * 4], 0, 4);
}
void plat_rt_mul_dsta(int src, int sx, int sy, int sw, int sh, int dx, int dy) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return; HRt &s = hrts[src], &d = hrts[hrtCur];
	for (int v = 0; v < sh; v++) for (int u = 0; u < sw; u++) {
		int px = dx + u, py = dy + v, qx = sx + u, qy = sy + v; if (px < 0 || py < 0 || px >= d.w || py >= d.h || qx < 0 || qy < 0 || qx >= s.w || qy >= s.h) continue;
		uint8_t *p = &d.px[((size_t)py * d.w + px) * 4]; const uint8_t *q = &s.px[((size_t)qy * s.w + qx) * 4]; int a = p[3];
		for (int c = 0; c < 4; c++) p[c] = (uint8_t)((q[c] * a + 127) / 255);
	}
}
void plat_rt_mirror_tint() {
	if (hrtCur < 0 || !rasterize) return; HRt &d = hrts[hrtCur]; static const int c8[3] = {96, 96, 179};
	for (size_t i = 0; i < (size_t)d.w * d.h; i++) { uint8_t *p = &d.px[i * 4]; for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255, 2 * ((c8[c] * p[c] + 127) / 255)); }
}
void plat_rt_max_shift(int src, int dx, int dy) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return; HRt &s = hrts[src], &d = hrts[hrtCur];
	for (int py = 0; py < d.h; py++) for (int px = 0; px < d.w; px++) {
		int qx = px - dx, qy = py - dy; if (qx < 0 || qy < 0 || qx >= s.w || qy >= s.h) continue;
		uint8_t *p = &d.px[((size_t)py * d.w + px) * 4]; const uint8_t *q = &s.px[((size_t)qy * s.w + qx) * 4]; for (int c = 0; c < 4; c++) p[c] = std::max(p[c], q[c]);
	}
}
static bool hftexWrap[8];
void plat_fxtex_wrap(int tex) { if (tex >= 0 && tex < 8) hftexWrap[tex] = true; }
void plat_rt_copy_rgb(int src) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return; HRt &s = hrts[src], &d = hrts[hrtCur];
	for (int py = 0; py < d.h && py < s.h; py++) for (int px = 0; px < d.w && px < s.w; px++) memcpy(&d.px[((size_t)py * d.w + px) * 4], &s.px[((size_t)py * s.w + px) * 4], 3);
}
void plat_rt_dust_rgb_zero() { if (hrtCur < 0 || !rasterize) return; HRt &d = hrts[hrtCur]; for (size_t i = 0; i < (size_t)d.w * d.h; i++) memset(&d.px[i * 4], 0, 3); }
void plat_rt_dust_add(int src, float r, float g, float b, bool subtract, int alphaRef) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return; HRt &s = hrts[src], &d = hrts[hrtCur];
	auto b8 = [](float v) { return (int)(std::min(std::max(v, 0.f), 1.f) * 255.f + 0.5f); }; const int c8[3] = {b8(r), b8(g), b8(b)};
	for (int py = 0; py < d.h && py < s.h; py++) for (int px = 0; px < d.w && px < s.w; px++) {
		const uint8_t *q = &s.px[((size_t)py * s.w + px) * 4]; if (alphaRef >= 0 && q[3] < alphaRef) continue; uint8_t *p = &d.px[((size_t)py * d.w + px) * 4];
		for (int c = 0; c < 3; c++) { int v = (q[c] * c8[c] + 127) / 255; p[c] = (uint8_t)std::min(255, std::max(0, p[c] + (subtract ? -v : v))); }
	}
}
void plat_rt_copy_runs(int src, const GlitchRun *runs, int n) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return; HRt &s = hrts[src], &d = hrts[hrtCur];
	for (int i = 0; i < n; i++) { const GlitchRun &g = runs[i];
		for (int v = 0; v < g.dh; v++) for (int u = 0; u < g.dw; u++) {
			int px = g.dx + u, py = g.dy + v, qx = g.sx + (int)((long)u * g.sw / g.dw), qy = g.sy + (int)((long)v * g.sh / g.dh);
			if (px < 0 || py < 0 || px >= d.w || py >= d.h || qx < 0 || qy < 0 || qx >= s.w || qy >= s.h) continue;
			memcpy(&d.px[((size_t)py * d.w + px) * 4], &s.px[((size_t)qy * s.w + qx) * 4], 4);
		} }
}
void plat_rt_add_rows(const uint32_t *rowK, int y0, int n) {
	if (hrtCur < 0 || !rasterize) return; HRt &d = hrts[hrtCur];
	for (int i = 0; i < n; i++) { int py = y0 + i; if (py < 0 || py >= d.h) continue; uint32_t k = rowK[i]; int kc[4] = {(int)((k >> 24) & 255u), (int)((k >> 16) & 255u), (int)((k >> 8) & 255u), (int)(k & 255u)};
		for (int px = 0; px < d.w; px++) { uint8_t *p = &d.px[((size_t)py * d.w + px) * 4]; int a = p[3]; for (int c = 0; c < 4; c++) { int add = (kc[c] * a + 127) / 255; p[c] = (uint8_t)std::min(255, p[c] + add); } } }
}
void plat_rt_blur_rows(int src, int y0, int y1, int n, const float *off, const float *w) { // integer taps, each added with its own 8-bit rounding like the GPU blend
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return;
	HRt &s = hrts[src], &d = hrts[hrtCur];
	for (int k = 0; k < n; k++) {
		int w8 = (int)(std::min(std::max(w[k], 0.f), 1.f) * 255.f + 0.5f);
		for (int py = std::max(y0, 0); py < std::min(y1, d.h); py++) {
			int sy = py + (int)off[k]; if (sy < 0 || sy >= s.h) continue;
			for (int px = 0; px < d.w && px < s.w; px++) { uint8_t *p = &d.px[((size_t)py * d.w + px) * 4]; const uint8_t *q = &s.px[((size_t)sy * s.w + px) * 4]; for (int c = 0; c < 4; c++) p[c] = (uint8_t)std::min(255, p[c] + (q[c] * w8 + 127) / 255); }
		}
	}
}
void plat_rt_blur(int src, bool horizontal, float step) { // GaussianBlur9: taps at k * step, weights 0.18, 0.15, 0.12, 0.09, 0.05
	float off[9], w[9]; static const float W[5] = {0.18f, 0.15f, 0.12f, 0.09f, 0.05f};
	for (int k = -4; k <= 4; k++) { off[k + 4] = (float)k * step; w[k + 4] = W[k < 0 ? -k : k]; }
	plat_rt_blur_taps(src, horizontal, 9, off, w);
}
bool plat_rt_read(int rt, uint32_t *dst) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used) return false;
	HRt &t = hrts[rt];
	for (size_t i = 0; i < (size_t)t.w * t.h; i++) { const uint8_t *p = &t.px[i * 4]; dst[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
	return true;
}
bool plat_rt_read_current() { static const bool off = getenv("NO_READBACK") != nullptr; return !off; } // NO_READBACK=1: run the passes as the 3DS does
bool plat_rt_write(int rt, const uint32_t *src) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used) return false;
	HRt &t = hrts[rt];
	for (size_t i = 0; i < (size_t)t.w * t.h; i++) { uint8_t *p = &t.px[i * 4]; p[0] = src[i] >> 24; p[1] = src[i] >> 16; p[2] = src[i] >> 8; p[3] = src[i]; }
	return true;
}
struct HFxImg { std::vector<uint8_t> px; int w = 0, h = 0; bool used = false; };
static HFxImg hftex[8];
void plat_rt_dust_noise(int texA, float uA, float vA, int texB, float uB, float vB, float ease) {
	if (hrtCur < 0 || !rasterize) return; HRt &d = hrts[hrtCur];
	const int ids[2] = {texA, texB}; const float us[2] = {uA, uB}, vs[2] = {vA, vB}, ws[2] = {1.f - ease, ease};
	for (int k = 0; k < 2; k++) {
		if (ids[k] < 0 || ids[k] >= 8 || !hftex[ids[k]].used || ws[k] <= 0.f) continue; HFxImg &t = hftex[ids[k]];
		int w8 = (int)(std::min(std::max(ws[k], 0.f), 1.f) * 255.f + 0.5f);
		for (int py = 0; py < d.h; py++) for (int px = 0; px < d.w; px++) {
			float fu = (us[k] + ((float)px + 0.5f) / (float)d.w) * (float)t.w - 0.5f, fv = (vs[k] + ((float)py + 0.5f) / (float)d.h * (72.f / 128.f)) * (float)t.h - 0.5f;
			int x0 = (int)floorf(fu), y0 = (int)floorf(fv); float tx = fu - (float)x0, ty = fv - (float)y0; auto T = [&](int a, int b) { a = ((a % t.w) + t.w) % t.w; b = ((b % t.h) + t.h) % t.h; return (float)t.px[((size_t)b * t.w + a) * 4 + 3]; };
			float v = (T(x0, y0) * (1 - tx) + T(x0 + 1, y0) * tx) * (1 - ty) + (T(x0, y0 + 1) * (1 - tx) + T(x0 + 1, y0 + 1) * tx) * ty;
			uint8_t *p = &d.px[((size_t)py * d.w + px) * 4]; p[3] = (uint8_t)std::min(255, p[3] + (int)(((int)(v + 0.5f) * w8 + 127) / 255));
		}
	}
}
int plat_fxtex_create(int w, int h, const uint8_t *rgba) { int i = 0; while (i < 8 && hftex[i].used) i++; if (i == 8) return -1; hftex[i].px.assign(rgba, rgba + (size_t)w * h * 4); hftex[i].w = w; hftex[i].h = h; hftex[i].used = true; return i; }
void plat_fxtex_free(int tex) { if (tex >= 0 && tex < 8) { hftex[tex].used = false; hftex[tex].px.clear(); } }
void plat_fxtex_mul(int tex, float x, float y, float w, float h, int sw, int sh) { // nearest texel at each pixel centre
	if (tex < 0 || tex >= 8 || !hftex[tex].used || !rasterize || hrtCur < 0) return;
	HFxImg &t = hftex[tex]; HRt &d = hrts[hrtCur];
	for (int py = (int)floorf(y); py < (int)ceilf(y + h); py++) for (int px = (int)floorf(x); px < (int)ceilf(x + w); px++) {
		if (px < 0 || py < 0 || px >= d.w || py >= d.h) continue;
		int tx = (int)((px + 0.5f - x) / w * sw), ty = (int)((py + 0.5f - y) / h * sh); if (tx < 0 || ty < 0 || tx >= sw || ty >= sh || tx >= t.w || ty >= t.h) continue;
		uint8_t *p = &d.px[((size_t)py * d.w + px) * 4]; const uint8_t *m = &t.px[((size_t)ty * t.w + tx) * 4];
		for (int c = 0; c < 4; c++) p[c] = (uint8_t)((p[c] * m[c] + 127) / 255);
	}
}
void plat_fxtex_draw(int tex, float x, float y, float w, float h, float alpha) {
	if (tex < 0 || tex >= 8 || !hftex[tex].used || !rasterize) return;
	HFxImg &t = hftex[tex];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	float s = SC(); x *= s; y *= s; w *= s; h *= s;
	for (int py = (int)floorf(y); py < (int)ceilf(y + h); py++)
		for (int px = (int)floorf(x); px < (int)ceilf(x + w); px++) {
			float fu = (px + 0.5f - x) / w * t.w - 0.5f, fv = (py + 0.5f - y) / h * t.h - 0.5f;
			int x0 = (int)floorf(fu), y0 = (int)floorf(fv); float tx = fu - x0, ty = fv - y0, v[4] = {0, 0, 0, 0};
			for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) { int xx = std::min(std::max(x0 + (k & 1), 0), t.w - 1), yy = std::min(std::max(y0 + (k >> 1), 0), t.h - 1); v[c] += ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty) * t.px[((size_t)yy * t.w + xx) * 4 + c]; }
			blend(px, py, (uint8_t)v[0], (uint8_t)v[1], (uint8_t)v[2], (uint8_t)(v[3] * alpha));
		}
}
// plat_rt_glow with the 3DS arithmetic: per term an 8-bit product (texel * noise), an 8-bit product with the 8-bit weight, added and clamped
bool plat_rt_glow(int src, int noiseTex, float ease, int n, const float *offY, const float *weight) {
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || noiseTex < 0 || noiseTex >= 8 || !hftex[noiseTex].used || n <= 0) return false;
	if (!rasterize) return true;
	HRt &s = hrts[src], &d = hrts[hrtCur]; HFxImg &z = hftex[noiseTex];
	for (int k = 0; k < n; k++) {
		const int w8 = (int)(std::min(std::max(weight[k], 0.f), 1.f) * 255.f + 0.5f);
		for (int py = 0; py < d.h; py++) for (int px = 0; px < d.w; px++) {
			const float ux = ((float)px + 0.5f) / (float)d.w, uy = ((float)py + 0.5f) / (float)d.h;
			const float fu = ux * (float)s.w - 0.5f, row = std::min(std::max((uy + offY[k]) * (float)s.h, 0.5f), (float)s.h - 0.5f) - 0.5f;
			const int x0 = (int)floorf(fu), y0 = (int)floorf(row); const float tx = fu - (float)x0, ty = row - (float)y0;
			const float nfu = ux * (float)z.w - 0.5f, nfv = (uy * 0.5f + ease) * (float)z.h - 0.5f;
			const int nx0 = (int)floorf(nfu), ny0 = (int)floorf(nfv); const float ntx = nfu - (float)nx0, nty = nfv - (float)ny0;
			auto Z = [&](int a, int b) { a = ((a % z.w) + z.w) % z.w; b = ((b % z.h) + z.h) % z.h; return (float)z.px[((size_t)b * z.w + a) * 4]; };
			const int nr = (int)((Z(nx0, ny0) * (1 - ntx) + Z(nx0 + 1, ny0) * ntx) * (1 - nty) + (Z(nx0, ny0 + 1) * (1 - ntx) + Z(nx0 + 1, ny0 + 1) * ntx) * nty + 0.5f);
			uint8_t *p = &d.px[((size_t)py * d.w + px) * 4];
			for (int c = 0; c < 4; c++) {
				auto T = [&](int a, int b) { a = std::min(std::max(a, 0), s.w - 1); b = std::min(std::max(b, 0), s.h - 1); return (float)s.px[((size_t)b * s.w + a) * 4 + c]; };
				const int tex = (int)((T(x0, y0) * (1 - tx) + T(x0 + 1, y0) * tx) * (1 - ty) + (T(x0, y0 + 1) * (1 - tx) + T(x0 + 1, y0 + 1) * tx) * ty + 0.5f);
				const int term = (((tex * nr + 127) / 255) * w8 + 127) / 255;
				p[c] = (uint8_t)std::min(255, (k == 0 ? 0 : (int)p[c]) + term);
			}
		}
	}
	return true;
}
// plat_tri: the pixels whose centres the triangle contains, through the same band clip as the 3DS (clip2d.h; the host framebuffer is the 400x225 UI area). stDraw counts the calls.
void plat_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba) {
	stDraw++; stLastPage = -2;
	if (!rasterize) return;
	float p[6] = {x0, y0, x1, y1, x2, y2}; const float s = SC();
	for (int i = 0; i < 3; i++) { float &x = p[i * 2], &y = p[i * 2 + 1]; ZOOM_XY(x, y); x *= s; y *= s; }
	const int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	float q[14]; const int n = clipTri2D(p, -0.12f * dw, -0.12f * dh, 1.12f * dw, 1.12f * dh, q);
	for (int k = 2; k < n; k++) {
		const float ax = q[0], ay = q[1], bx = q[2 * k - 2], by = q[2 * k - 1], cx = q[2 * k], cy = q[2 * k + 1];
		const float den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
		if (fabsf(den) < 1e-6f) continue;
		const int l = (int)floorf(fminf(ax, fminf(bx, cx))), r = (int)ceilf(fmaxf(ax, fmaxf(bx, cx))), t = (int)floorf(fminf(ay, fminf(by, cy))), b = (int)ceilf(fmaxf(ay, fmaxf(by, cy)));
		for (int py = std::max(t, 0); py < std::min(b, dh); py++) for (int px = std::max(l, 0); px < std::min(r, dw); px++) {
			const float fx = px + 0.5f, fy = py + 0.5f;
			const float l1 = ((by - cy) * (fx - cx) + (cx - bx) * (fy - cy)) / den, l2 = ((cy - ay) * (fx - cx) + (ax - cx) * (fy - cy)) / den, l3 = 1.f - l1 - l2;
			if (l1 < -1e-5f || l2 < -1e-5f || l3 < -1e-5f) continue;
			blend(px, py, rgba >> 24, rgba >> 16, rgba >> 8, rgba);
		}
	}
}
bool plat_circles32(const float *, int, uint32_t) { return false; } // the caller draws the triangles
static bool ownsEdge(const CVtx &p, const CVtx &q, const CVtx &opp) { // fill rule: of the two triangles at edge p-q exactly one has its third corner on the "positive" side of the line
	float nx = q.y - p.y, ny = p.x - q.x; if (nx < 0.f || (nx == 0.f && ny < 0.f)) { nx = -nx; ny = -ny; }
	return nx * (opp.x - p.x) + ny * (opp.y - p.y) > 0.f;
}
// plat_color_tris: untextured vertex-coloured triangles; CT_SUBTRACT: dst.rgb -= src.rgb (alpha kept)
void plat_color_tris(const CVtx *v, int n, int mode) {
	if (!rasterize) return;
	float s = SC(); int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	for (int t = 0; t + 2 < n; t += 3) {
		CVtx a = v[t], b = v[t + 1], c = v[t + 2];
		ZOOM_XY(a.x, a.y); ZOOM_XY(b.x, b.y); ZOOM_XY(c.x, c.y);
		a.x *= s; a.y *= s; b.x *= s; b.y *= s; c.x *= s; c.y *= s;
		float den = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
		if (fabsf(den) < 1e-6f) continue;
		int x0 = (int)floorf(fminf(a.x, fminf(b.x, c.x))), x1 = (int)ceilf(fmaxf(a.x, fmaxf(b.x, c.x))), y0 = (int)floorf(fminf(a.y, fminf(b.y, c.y))), y1 = (int)ceilf(fmaxf(a.y, fmaxf(b.y, c.y)));
		for (int py = std::max(y0, 0); py < std::min(y1, dh); py++) for (int px = std::max(x0, 0); px < std::min(x1, dw); px++) {
			float fx = px + 0.5f, fy = py + 0.5f;
			float l1 = ((b.y - c.y) * (fx - c.x) + (c.x - b.x) * (fy - c.y)) / den, l2 = ((c.y - a.y) * (fx - c.x) + (a.x - c.x) * (fy - c.y)) / den, l3 = 1.f - l1 - l2;
			if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
			if ((l1 <= 1e-4f && !ownsEdge(b, c, a)) || (l2 <= 1e-4f && !ownsEdge(c, a, b)) || (l3 <= 1e-4f && !ownsEdge(a, b, c))) continue; // a pixel centre on a shared edge is drawn once, as on the GPU (additive meshes)
			uint8_t *p = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
			float col[3] = {l1 * a.r + l2 * b.r + l3 * c.r, l1 * a.g + l2 * b.g + l3 * c.g, l1 * a.b + l2 * b.b + l3 * c.b};
			for (int k = 0; k < 3; k++) {
				int v = (int)(fminf(fmaxf(col[k], 0.f), 1.f) * 255.f + 0.5f);
				if (mode == CT_MAX) p[k] = (uint8_t)std::max((int)p[k], v);
				else if (mode == CT_MIN) p[k] = (uint8_t)std::min((int)p[k], v);
				else { int d = (int)p[k] - v; p[k] = (uint8_t)(d < 0 ? 0 : d); }
			}
		}
	}
}
void plat_glyph(int sx, int sy, int sw, int sh, float x, float y, float scx, float scy, float, uint32_t rgba) {
	if (!rasterize || fontPage.empty()) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); scx *= z; scy *= z; }
	{ float s = SC(); x *= s; y *= s; scx *= s; scy *= s; }
	for (int py = (int)floorf(y); py < (int)ceilf(y + sh * scy); py++)
		for (int px = (int)floorf(x); px < (int)ceilf(x + sw * scx); px++) {
			int u = (int)((px + 0.5f - x) / scx), v = (int)((py + 0.5f - y) / scy);
			if (u < 0 || v < 0 || u >= sw || v >= sh) continue;
			uint8_t a = fontPage[((size_t)(sy + v) * 1024 + (sx + u)) * 4 + 3];
			blend(px, py, rgba >> 24, rgba >> 16, rgba >> 8, (uint8_t)(a * (rgba & 0xFF) / 255));
		}
}
void plat_glyph_hi(int sx, int sy, int sw, int sh, float x, float y, float dw, float dh, uint32_t rgba, float rot) {
	if (!rasterize || fontHiPage.empty() || dw == 0 || dh <= 0) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); dw *= z; dh *= z; }
	{ float s = SC(); x *= s; y *= s; dw *= s; dh *= s; }
	float ca = cosf(rot), sa = sinf(rot), ext = fabsf(dw) + dh;
	int x0 = (int)floorf(x - ext), x1 = (int)ceilf(x + ext), y0 = (int)floorf(y - ext), y1 = (int)ceilf(y + ext);
	for (int py = y0; py < y1; py++)
		for (int px = x0; px < x1; px++) {
			float ddx = px + 0.5f - x, ddy = py + 0.5f - y;
			float lx = ddx * ca + ddy * sa, ly = -ddx * sa + ddy * ca; // inverse-rotate into glyph space
			if (lx / dw < 0 || lx / dw > 1 || ly / dh < 0 || ly / dh > 1) continue;
			float fu = lx / dw * sw - 0.5f, fv = ly / dh * sh - 0.5f; // bilinear, like the GPU's linear filter
			int u0 = (int)floorf(fu), v0 = (int)floorf(fv); float tu = fu - u0, tv = fv - v0; float a = 0;
			for (int k = 0; k < 4; k++) {
				int uu = u0 + (k & 1), vv = v0 + (k >> 1); float wgt = ((k & 1) ? tu : 1 - tu) * ((k >> 1) ? tv : 1 - tv);
				if (uu < 0) uu = 0; if (vv < 0) vv = 0; if (uu >= sw) uu = sw - 1; if (vv >= sh) vv = sh - 1;
				a += wgt * fontHiPage[((size_t)(sy + vv) * fontHiW + (sx + uu)) * 4 + 3];
			}
			blend(px, py, rgba >> 24, rgba >> 16, rgba >> 8, (uint8_t)(a * (rgba & 0xFF) / 255));
		}
}
static size_t hostMainPages = 0;
int plat_style_pages(const char *key, int count) {
	if (!hostMainPages) hostMainPages = pages.size();
	pages.resize(hostMainPages);
	for (int k = 0; k < count; k++) {
		char p[512]; snprintf(p, sizeof p, "%s/sty_%s_%d.rgba", pagesDir.c_str(), key, k);
		FILE *f = fopen(p, "rb"); if (!f) return -1;
		std::vector<uint8_t> d(1024 * 1024 * 4);
		bool ok = fread(d.data(), 1, d.size(), f) == d.size(); fclose(f);
		if (!ok) return -1;
		pages.push_back(d);
	}
	return (int)hostMainPages;
}
void plat_style_need(unsigned) {}
void plat_draw(int page, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy,
               float scx, float scy, uint32_t tint) {
	if (page >= (int)pages.size() || scx == 0 || scy == 0) return;
	stDraw++; if (page != stLastPage) { stPageSw++; stLastPage = page; } if (page >= 0 && page < 64) stPg[page]++;
	if (!rasterize) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); scx *= z; scy *= z; }
	{ float s = SC(); x *= s; y *= s; scx *= s; scy *= s; }
	if (const char *dd = getenv("DRAWDBG")) { float px = 0, py = 0; sscanf(dd, "%f,%f", &px, &py); float s2 = SC(); float X0 = x - ox * scx, X1 = x + (sw - ox) * scx, Y0 = y - oy * scy, Y1 = y + (sh - oy) * scy; if (px * s2 >= fminf(X0, X1) && px * s2 <= fmaxf(X0, X1) && py * s2 >= fminf(Y0, Y1) && py * s2 <= fmaxf(Y0, Y1)) fprintf(stderr, "DRAW page %d src %d,%d %dx%d at %.0f,%.0f sc %.2f,%.2f tint %08x\n", page, sx, sy, sw, sh, x / s2, y / s2, scx / s2, scy / s2, tint); }
	const uint8_t *pg = pages[page].data();
	float x0 = x - ox * scx, x1 = x + (sw - ox) * scx, y0 = y - oy * scy, y1 = y + (sh - oy) * scy;
	if (x0 > x1) { float t = x0; x0 = x1; x1 = t; }
	if (y0 > y1) { float t = y0; y0 = y1; y1 = t; }
	for (int py = (int)floorf(y0); py < (int)ceilf(y1); py++)
		for (int px = (int)floorf(x0); px < (int)ceilf(x1); px++) {
			float u = ox + (px + 0.5f - x) / scx, v = oy + (py + 0.5f - y) / scy;
			if (u < 0 || v < 0 || u >= sw || v >= sh) continue;
			const uint8_t *s = pg + ((size_t)(sy + (int)v) * 1024 + (sx + (int)u)) * 4;
			if (tint && tintMul) blend(px, py, (uint8_t)(s[0] * ((tint >> 24) & 255) / 255), (uint8_t)(s[1] * ((tint >> 16) & 255) / 255), (uint8_t)(s[2] * ((tint >> 8) & 255) / 255), (uint8_t)(s[3] * (tint & 0xFF) / 255 * plat_alpha));
			else if (tint) blend(px, py, tint >> 24, tint >> 16, tint >> 8, (uint8_t)(s[3] * (tint & 0xFF) / 255));
			else blend(px, py, s[0], s[1], s[2], (uint8_t)(s[3] * plat_alpha));
		}
}
// Software rotation for the host: nearest-neighbour warp of the same quad the 3DS draws.
void plat_draw_rot(int page, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy,
                   float scx, float scy, float rot, uint32_t tint) {
	if (page >= (int)pages.size() || scx == 0 || scy == 0) return;
	stDraw++; if (page != stLastPage) { stPageSw++; stLastPage = page; } if (page >= 0 && page < 64) stPg[page]++;
	if (!rasterize) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); scx *= z; scy *= z; }
	{ float s = SC(); x *= s; y *= s; scx *= s; scy *= s; }
	const uint8_t *pg = pages[page].data();
	float ca = cosf(rot), sa = sinf(rot);
	float ext = (float)sw * scx + (float)sh * scy; // generous bounds: the rotated rect spans ~ its diagonal
	for (int py = (int)floorf(y - ext); py < (int)ceilf(y + ext); py++)
		for (int px = (int)floorf(x - ext); px < (int)ceilf(x + ext); px++) {
			float dx = px + 0.5f - x, dy = py + 0.5f - y;
			float u = ox + (dx * ca + dy * sa) / scx;  // inverse-rotate the screen point into image space
			float v = oy + (-dx * sa + dy * ca) / scy;
			if (u < 0 || v < 0 || u >= sw || v >= sh) continue;
			const uint8_t *s = pg + ((size_t)(sy + (int)v) * 1024 + (sx + (int)u)) * 4;
			if (tint && tintMul) blend(px, py, (uint8_t)(s[0] * ((tint >> 24) & 255) / 255), (uint8_t)(s[1] * ((tint >> 16) & 255) / 255), (uint8_t)(s[2] * ((tint >> 8) & 255) / 255), (uint8_t)(s[3] * (tint & 0xFF) / 255 * plat_alpha));
			else if (tint) blend(px, py, tint >> 24, tint >> 16, tint >> 8, (uint8_t)(s[3] * (tint & 0xFF) / 255));
			else blend(px, py, s[0], s[1], s[2], (uint8_t)(s[3] * plat_alpha));
		}
}


struct HFxTex { std::vector<uint8_t> px; int w = 0, h = 0; };
// ---- runtime loaded images (chapter complete screens): bilinear sampled source rect -> destination rect
static std::vector<HFxTex> himg;
int plat_img_load(const char *name) {
	std::string base = pagesDir + "/" + name;
	FILE *fs = fopen((base + ".size").c_str(), "r"); if (!fs) return -1;
	HFxTex t; if (fscanf(fs, "%d %d", &t.w, &t.h) != 2) { fclose(fs); return -1; } fclose(fs);
	FILE *f = fopen((base + ".rgba").c_str(), "rb"); if (!f) return -1;
	t.px.resize((size_t)t.w * t.h * 4);
	bool ok = fread(t.px.data(), 1, t.px.size(), f) == t.px.size(); fclose(f);
	if (!ok) return -1;
	himg.push_back(std::move(t)); return (int)himg.size() - 1;
}
void plat_img_free(int img) { if (img >= 0 && img < (int)himg.size()) { himg[img].px.clear(); himg[img].px.shrink_to_fit(); } }
void plat_img_draw(int img, float sx, float sy, float sw, float sh, float x, float y, float dw, float dh, float alpha, bool flipX) {
	if (!rasterize || img < 0 || img >= (int)himg.size() || himg[img].px.empty() || dw <= 0 || dh <= 0 || alpha <= 0) return;
	const HFxTex &t = himg[img];
	{ float s = SC(); x *= s; y *= s; dw *= s; dh *= s; }
	for (int py = (int)floorf(y); py < (int)ceilf(y + dh); py++)
		for (int px = (int)floorf(x); px < (int)ceilf(x + dw); px++) {
			float fu = sx + (flipX ? 1.f - (px + 0.5f - x) / dw : (px + 0.5f - x) / dw) * sw - 0.5f, fv = sy + (py + 0.5f - y) / dh * sh - 0.5f;
			int u0 = (int)floorf(fu), v0 = (int)floorf(fv); float tu = fu - u0, tv = fv - v0; float c[4] = {0, 0, 0, 0}, wsum = 0;
			for (int k = 0; k < 4; k++) {
				int uu = u0 + (k & 1), vv = v0 + (k >> 1); float wgt = ((k & 1) ? tu : 1 - tu) * ((k >> 1) ? tv : 1 - tv);
				if (uu < 0) uu = 0; if (vv < 0) vv = 0; if (uu >= t.w) uu = t.w - 1; if (vv >= t.h) vv = t.h - 1;
				const uint8_t *p = &t.px[((size_t)vv * t.w + uu) * 4]; float a = p[3] * wgt;
				c[0] += p[0] * a; c[1] += p[1] * a; c[2] += p[2] * a; c[3] += a; wsum += wgt;
			}
			if (c[3] <= 0.f) continue;
			blend(px, py, (uint8_t)(c[0] / c[3]), (uint8_t)(c[1] / c[3]), (uint8_t)(c[2] / c[3]), (uint8_t)(c[3] * alpha));
		}
}

// ---- 3D backend (Overworld mountain): the same mesh API as the 3DS citro3d path, as a software rasterizer (perspective-correct, depth tested)
static std::vector<HFxTex> h3tex;
static std::vector<std::vector<float>> h3mesh; // (x, y, z, u, v) per vertex
static float h3fov, h3aspect, h3near, h3far;
static float h3z[FBH][FBW];
void plat3d_release() {}
void plat_pages_phase(int) {}
int plat3d_texture(const char *name) {
	std::string base = pagesDir + "/" + name;
	FILE *fs = fopen((base + ".size").c_str(), "r");
	if (!fs) return -1;
	HFxTex t; if (fscanf(fs, "%d %d", &t.w, &t.h) != 2) { fclose(fs); return -1; } fclose(fs);
	FILE *f = fopen((base + ".rgba").c_str(), "rb");
	if (!f) return -1;
	t.px.resize((size_t)t.w * t.h * 4);
	bool ok = fread(t.px.data(), 1, t.px.size(), f) == t.px.size(); fclose(f);
	if (!ok) return -1;
	h3tex.push_back(std::move(t));
	return (int)h3tex.size() - 1;
}
int plat3d_mesh(const float *v, int n) { h3mesh.emplace_back(v, v + 5 * n); return (int)h3mesh.size() - 1; }
void plat3d_begin(float fovy, float aspect, float znear, float zfar) {
	h3fov = fovy; h3aspect = aspect; h3near = znear; h3far = zfar;
	for (auto &row : h3z) for (float &z : row) z = 1e30f;
}
static void h3sample(const HFxTex &t, float u, float v, bool wrap, float out[4]) {
	if (wrap) { u -= floorf(u); v -= floorf(v); } else { u = fminf(fmaxf(u, 0.f), 1.f); v = fminf(fmaxf(v, 0.f), 1.f); }
	int x = (int)(u * (t.w - 1) + 0.5f), y = (int)(v * (t.h - 1) + 0.5f);
	const uint8_t *p = &t.px[((size_t)y * t.w + x) * 4];
	for (int i = 0; i < 4; i++) out[i] = p[i] / 255.f;
}
static uint8_t *h3px(int x, int y) { return hrtCur >= 0 ? (x < hrts[hrtCur].w && y < hrts[hrtCur].h ? &hrts[hrtCur].px[((size_t)y * hrts[hrtCur].w + x) * 4] : nullptr) : fb[y][x]; } // plat3d into the current target (rgba, opaque) or the screen
static void h3tri(const float view[16], const Vtx3 *tv, const P3State &st, int tex0, int tex1) {
	struct P { float sx, sy, z, iw, u, v, r, g, b, a; } p[3];
	float f = 1.f / tanf(h3fov / 2.f);
	for (int i = 0; i < 3; i++) {
		const Vtx3 &q = tv[i];
		float x = q.x * view[0] + q.y * view[4] + q.z * view[8] + view[12];
		float y = q.x * view[1] + q.y * view[5] + q.z * view[9] + view[13];
		float z = q.x * view[2] + q.y * view[6] + q.z * view[10] + view[14];
		float w = q.x * view[3] + q.y * view[7] + q.z * view[11] + view[15];
		// XNA CreatePerspectiveFieldOfView (right handed): clip = (x f/aspect, y f, z far/(near-far) + near far/(near-far), -z)
		float cx = x * f / h3aspect, cy = y * f, cz = z * h3far / (h3near - h3far) + w * h3near * h3far / (h3near - h3far), cw = -z;
		if (cw <= h3near * 0.5f) return; // no near clipping on the host
		p[i].iw = 1.f / cw;
		p[i].sx = (cx / cw * 0.5f + 0.5f) * FBW; p[i].sy = (1.f - (cy / cw * 0.5f + 0.5f)) * FBH; p[i].z = cz / cw;
		p[i].u = q.u; p[i].v = q.v; p[i].r = q.r; p[i].g = q.g; p[i].b = q.b; p[i].a = q.a;
	}
	float area = (p[1].sx - p[0].sx) * (p[2].sy - p[0].sy) - (p[2].sx - p[0].sx) * (p[1].sy - p[0].sy); // > 0: clockwise on screen (y down)
	if (area == 0) return;
	if (st.cull == P3_CULL_CW && area > 0) return;
	if (st.cull == P3_CULL_CCW && area < 0) return;
	int x0 = (int)fmaxf(0, floorf(fminf(p[0].sx, fminf(p[1].sx, p[2].sx)))), x1 = (int)fminf(FBW - 1, ceilf(fmaxf(p[0].sx, fmaxf(p[1].sx, p[2].sx))));
	int y0 = (int)fmaxf(0, floorf(fminf(p[0].sy, fminf(p[1].sy, p[2].sy)))), y1 = (int)fminf(FBH - 1, ceilf(fmaxf(p[0].sy, fmaxf(p[1].sy, p[2].sy))));
	for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
		float px = x + 0.5f, py = y + 0.5f;
		float b0 = ((p[1].sx - px) * (p[2].sy - py) - (p[2].sx - px) * (p[1].sy - py)) / area;
		float b1 = ((p[2].sx - px) * (p[0].sy - py) - (p[0].sx - px) * (p[2].sy - py)) / area;
		float b2 = 1.f - b0 - b1;
		if (b0 < 0 || b1 < 0 || b2 < 0) continue;
		float z = b0 * p[0].z + b1 * p[1].z + b2 * p[2].z;
		if (st.depthTest && z > h3z[y][x]) continue;
		float iw = b0 * p[0].iw + b1 * p[1].iw + b2 * p[2].iw;
		float c0 = b0 * p[0].iw / iw, c1 = b1 * p[1].iw / iw, c2 = b2 * p[2].iw / iw; // perspective-correct weights
		float u = c0 * p[0].u + c1 * p[1].u + c2 * p[2].u, v = c0 * p[0].v + c1 * p[1].v + c2 * p[2].v;
		float cr = c0 * p[0].r + c1 * p[1].r + c2 * p[2].r, cg = c0 * p[0].g + c1 * p[1].g + c2 * p[2].g;
		float cb = c0 * p[0].b + c1 * p[1].b + c2 * p[2].b, ca = c0 * p[0].a + c1 * p[1].a + c2 * p[2].a;
		float t0[4]; h3sample(h3tex[tex0], u, v, st.wrap, t0);
		float rgb[3], a = 1.f;
		if (st.mode == P3_TEXTURE) { rgb[0] = t0[0] * t0[3] * cr; rgb[1] = t0[1] * t0[3] * cg; rgb[2] = t0[2] * t0[3] * cb; a = t0[3] * ca; }
		else {
			if (st.mode == P3_MOUNTAIN_EASE && tex1 >= 0) { float t1[4]; h3sample(h3tex[tex1], u, v, false, t1); for (int i = 0; i < 3; i++) t0[i] += st.ease * (t1[i] - t0[i]); }
			for (int i = 0; i < 3; i++) rgb[i] = t0[i] + ca * (st.fog[i] - t0[i]);
		}
		uint8_t *d = h3px(x, y); if (!d) continue;
		for (int i = 0; i < 3; i++) {
			float dst = d[i] / 255.f, o = st.blend ? rgb[i] + dst * (1.f - a) : rgb[i];
			d[i] = (uint8_t)(fminf(fmaxf(o, 0.f), 1.f) * 255.f + 0.5f);
		}
		if (hrtCur >= 0) d[3] = 255;
		if (st.depthWrite) h3z[y][x] = z;
	}
}
static void h3draw(const float view[16], const Vtx3 *v, int n, const P3State &st, int tex0, int tex1) {
	if (!rasterize || tex0 < 0 || tex0 >= (int)h3tex.size()) return;
	for (int i = 0; i + 2 < n; i += 3) h3tri(view, v + i, st, tex0, tex1);
}
void plat3d_draw(const float view[16], int mesh, const P3State &st, int tex0, int tex1) {
	if (mesh < 0 || mesh >= (int)h3mesh.size()) return;
	const std::vector<float> &m = h3mesh[mesh];
	std::vector<Vtx3> v(m.size() / 5); // MountainRender.fx: fog = min((length(pos.xz)/18 - 0.25) * 4/3, 1), none when negative; uv.v flipped
	for (size_t i = 0; i < v.size(); i++) {
		const float *q = &m[i * 5];
		float fog = fminf((sqrtf(q[0] * q[0] + q[2] * q[2]) * 0.0555556f - 0.25f) * 1.33333f, 1.f);
		v[i] = {q[0], q[1], q[2], q[3], q[4], 1.f, 1.f, 1.f, fog < 0.f ? 0.f : fog};
	}
	h3draw(view, v.data(), (int)v.size(), st, tex0, tex1);
}
void plat3d_draw_dyn(const float view[16], const Vtx3 *v, int n, const P3State &st, int tex0, int tex1) { h3draw(view, v, n, st, tex0, tex1); }
void plat3d_fill(float r, float g, float b, float a) {
	if (!rasterize) return;
	for (int y = 0; y < FBH; y++) for (int x = 0; x < FBW; x++) {
		uint8_t *d = h3px(x, y); if (!d) continue; const float c[3] = {r, g, b};
		for (int i = 0; i < 3; i++) d[i] = (uint8_t)(fminf(fmaxf(c[i] + d[i] / 255.f * (1.f - a), 0.f), 1.f) * 255.f + 0.5f);
		if (hrtCur >= 0) d[3] = 255;
	}
}
void plat_tris(int page, const PVtx *v, int n, int wrapW, int wrapH) {
	if (!rasterize || page >= (int)pages.size()) return;
	const uint8_t *pg = pages[page].data(); float s = SC();
	for (int t = 0; t + 2 < n; t += 3) {
		PVtx a = v[t], b = v[t + 1], c = v[t + 2];
		float ax = a.x, ay = a.y, bx = b.x, by = b.y, cx2 = c.x, cy2 = c.y;
		ZOOM_XY(ax, ay); ZOOM_XY(bx, by); ZOOM_XY(cx2, cy2);
		ax *= s; ay *= s; bx *= s; by *= s; cx2 *= s; cy2 *= s;
		float den = (by - cy2) * (ax - cx2) + (cx2 - bx) * (ay - cy2);
		if (fabsf(den) < 1e-6f) continue;
		int x0 = (int)floorf(fminf(ax, fminf(bx, cx2))), x1 = (int)ceilf(fmaxf(ax, fmaxf(bx, cx2))), y0 = (int)floorf(fminf(ay, fminf(by, cy2))), y1 = (int)ceilf(fmaxf(ay, fmaxf(by, cy2)));
		for (int py = y0; py < y1; py++) for (int px = x0; px < x1; px++) {
			float fx = px + 0.5f, fy = py + 0.5f;
			float l1 = ((by - cy2) * (fx - cx2) + (cx2 - bx) * (fy - cy2)) / den, l2 = ((cy2 - ay) * (fx - cx2) + (ax - cx2) * (fy - cy2)) / den, l3 = 1.f - l1 - l2;
			if (l1 < 0 || l2 < 0 || l3 < 0) continue;
			float u = l1 * a.u + l2 * b.u + l3 * c.u, w = l1 * a.v + l2 * b.v + l3 * c.v;
			if (wrapW) { u = fmodf(u, (float)wrapW); if (u < 0) u += (float)wrapW; }
			if (wrapH) { w = fmodf(w, (float)wrapH); if (w < 0) w += (float)wrapH; }
			int tx = (int)u, ty = (int)w; if (tx < 0 || ty < 0 || tx >= 1024 || ty >= 1024) continue;
			const uint8_t *sp = pg + ((size_t)ty * 1024 + tx) * 4;
			float cr = l1 * a.r + l2 * b.r + l3 * c.r, cg = l1 * a.g + l2 * b.g + l3 * c.g, cb = l1 * a.b + l2 * b.b + l3 * c.b, ca = l1 * a.a + l2 * b.a + l3 * c.a;
			if (ca <= 0.f || !sp[3]) continue;
			float al = sp[3] / 255.f * ca; // output premultiplied = tex(pm) * colour(pm): back to straight for the host blend
			auto ch = [&](int i, float col) { float r = sp[i] / 255.f * col / ca; return (uint8_t)(fminf(r, 1.f) * 255.f); };
			blend(px, py, ch(0, cr), ch(1, cg), ch(2, cb), (uint8_t)(fminf(al, 1.f) * 255.f));
		}
	}
}
void plat3d_end() {}

static void shot(const std::string &path) {
	FILE *f = fopen(path.c_str(), "wb");
	fprintf(f, "P6\n%d %d\n255\n", FBW, FBH); fwrite(fb, 1, sizeof fb, f); fclose(f);
	if (hostStereoPair && game_stereo_allowed()) {
		FILE *r = fopen((path + ".right.ppm").c_str(), "wb");
		if (r) { fprintf(r, "P6\n%d %d\n255\n", FBW, FBH); fwrite(rightEye, 1, sizeof rightEye, r); fclose(r); }
	}
	if (getenv("BOTTOM")) { // dev option: also draw the bottom screen (320x240 units, 1:1) over a cleared frame buffer and write <path>.bot.ppm (the top-left 320x240); the top frame is restored after
		static uint8_t save[FBH][FBW][3]; memcpy(save, fb, sizeof fb); memset(fb, 0, sizeof fb);
		extern void game_render_bottom(); game_render_bottom();
		std::string p2 = path + ".bot.ppm"; FILE *g = fopen(p2.c_str(), "wb"); fprintf(g, "P6\n%d %d\n255\n", FBW, FBH); fwrite(fb, 1, sizeof fb, g); fclose(g);
		memcpy(fb, save, sizeof fb);
	}
}

static Input decode(const char *b) {
	Input in = {};
	for (const char *c = b; *c; c++) switch (*c) {
		case 'L': in.left = true; break; case 'R': in.right = true; break;
		case 'U': in.up = true; break;   case 'D': in.down = true; break;
		case 'J': in.jump = true; break; case 'X': in.dash = true; break;
		case 'G': in.grab = true; break; case 'N': in.nextRoom = true; break;
		case 'P': in.prevRoom = true; break; case 'S': in.start = true; break; case 'A': in.jump2 = true; break; case 'T': in.levelSelect = true; break; case 'M': in.nextMap = true; break; case 'K': in.dash2 = true; break;
	}
	return in;
}

static int runScript(const char *script, const char *outdir) {
	FILE *sc = fopen(script, "r");
	char line[256]; int frame = 0; char status[512];
	while (fgets(line, sizeof line, sc)) {
		if (line[0] == '#' || line[0] == '\n') continue;
		char a[64] = "", b[64] = "";
		sscanf(line, "%63s %63s", a, b);
		if (!strcmp(a, "tp")) { int tx = 0, ty = 0; sscanf(line, "tp %d %d", &tx, &ty); game_debug_teleport(tx, ty); continue; }
		if (!strcmp(a, "cam")) { extern void game_debug_cam(char *, size_t); char cb[256]; game_debug_cam(cb, sizeof cb); printf("[cam @%d] %s\n", frame, cb); continue; } // camera / anchor / offset dump
		if (!strcmp(a, "heartnow")) { extern void game_debug_heartnow(); game_debug_heartnow(); continue; }
		if (!strcmp(a, "heart")) { extern void game_debug_heart(); game_debug_heart(); continue; }
		if (!strcmp(a, "eyeball")) { extern void game_debug_eyeball(); game_debug_eyeball(); continue; }
		if (!strcmp(a, "assist")) { extern void game_debug_assist(int, int, int, int); int am = 0, vm = 0, mk = 0, sp = 10; sscanf(line, "assist %d %d %x %d", &am, &vm, &mk, &sp); game_debug_assist(am, vm, mk, sp); continue; }
		if (!strcmp(a, "hearts")) { extern void game_debug_hearts(int); game_debug_hearts(atoi(b)); continue; }
		if (!strcmp(a, "breathing")) { extern void game_debug_breathing(); game_debug_breathing(); continue; }
		if (!strcmp(a, "grade")) { extern void levelSnapColorGrade(const char *); levelSnapColorGrade(b); continue; } // Level.SnapColorGrade
		if (!strcmp(a, "greypull")) { extern bool g_gradeNoGrey; g_gradeNoGrey = atoi(b) == 0; continue; } // Approximate grade: 0 = without its grey pull
		if (!strcmp(a, "anx")) { extern float distortAnxiety; distortAnxiety = (float)atof(b); continue; } // Distort.Anxiety
		if (!strcmp(a, "glitch")) { extern float glitchValue; glitchValue = (float)atof(b); continue; } // Glitch.Value
		if (!strcmp(a, "fxap")) { settings.FxApprox = (uint8_t)strtoul(b, nullptr, 16); continue; } // like FXAPPROX, mid-script
		if (!strcmp(a, "fxa")) { extern void game_debug_fxapprox(int); game_debug_fxapprox(atoi(b)); continue; } // the passes in Approximate mode
		if (!strcmp(a, "fx")) { extern void game_debug_fx(int, int); int p = 0, v = 0; if (sscanf(line, "fx %d %d", &p, &v) == 2) game_debug_fx(p, v); continue; }
		if (!strcmp(a, "flag")) { extern void game_debug_flag(const char *); game_debug_flag(b); continue; }
		if (!strcmp(a, "state")) { extern void game_debug_state(int); game_debug_state(atoi(b)); continue; }
		if (!strcmp(a, "cassfly")) { extern void game_debug_cassfly(int, int); int tx = 0, ty = 0; sscanf(line, "cassfly %d %d", &tx, &ty); game_debug_cassfly(tx, ty); continue; }
		if (!strcmp(a, "complete")) { extern void game_debug_complete(int); game_debug_complete(atoi(b)); continue; }
		if (!strcmp(a, "ui")) { extern void game_debug_ui(int, const char *); int m = atoi(b); char k[64] = ""; sscanf(line, "ui %*d %63s", k); game_debug_ui(m, k); continue; }
		if (!strcmp(a, "tas")) { // tas <bin> [stopCursor]: play a stored movie to its end (or to a cursor, then hand the controls to the script)
			int stop = 1 << 30; sscanf(line, "tas %*s %d", &stop); Input none = {};
			if (game_tas_load(b, false)) { while (game_tas_running() && game_tas_cursor() < stop && frame < 40000) { game_update(none); frame++; } if (game_tas_running()) game_tas_set_cursor(1 << 30); game_update(none); frame++; }
			continue;
		}
		if (!strcmp(a, "bench")) { int n = atoi(b); double u = 0, r = 0, um = 0; char bb[64] = "-"; sscanf(line, "bench %*d %63s", bb); Input in2 = decode(bb); for (int i = 0; i < n; i++, frame++) { auto t0 = std::chrono::steady_clock::now(); game_update(in2); auto t1 = std::chrono::steady_clock::now(); game_render(); auto t2 = std::chrono::steady_clock::now(); double du = std::chrono::duration<double, std::micro>(t1 - t0).count(); u += du; if (du > um) um = du; r += std::chrono::duration<double, std::micro>(t2 - t1).count(); } if (getenv("RH")) { for (auto &kv : gRH) if (kv.second / n >= 4) printf("  rect %s x%d\n", kv.first.c_str(), kv.second / n); } gRH.clear(); printf("[bench %s %d frames] update avg %.1fus max %.1fus | render avg %.1fus | draws %d | sprites %ld pageSw %ld rects %ld additive %ld |", game_room_name(), n, u / n, um, r / n, (int)drawCalls, stDraw / n, stPageSw / n, stRect / n, stAdd / n); for (int q = 0; q < 8; q++) printf(" p%d=%d", q, stPg[q] / n); printf("\n"); { char rb[1024]; game_rprof_report(rb, sizeof rb); printf("  phases(us/draws): %s\n", rb); } stDraw = stPageSw = stRect = stAdd = 0; memset(stPg, 0, sizeof stPg); continue; }
		if (!strcmp(a, "shot")) {
			game_render(); shot(std::string(outdir) + "/" + b + ".ppm");
			game_status(status, sizeof status);
			printf("[%s @%d]\n%s\n", b, frame, status);
			continue;
		}
		int n = atoi(a); Input in = decode(b);
		for (int i = 0; i < n; i++, frame++) game_update(in);
	}
	return 0;
}

using clk = std::chrono::steady_clock;
static double us(clk::time_point a, clk::time_point b) { return std::chrono::duration<double, std::micro>(b - a).count(); }

static int runTas(const char *tasFile, const char *outdir, bool assisted, int skip) {
	if (!game_tas_load(tasFile, assisted)) return 1;
	game_tas_set_cursor(skip);
	int lastRoom = -1, shots = 0, frames = 0, idle = 0;
	double upd = 0, updMax = 0, ren = 0, renMax = 0; long draws = 0; int drawMax = 0;
	Input none = {};
	const bool roomBench = getenv("ROOMBENCH") != nullptr;
	int rbFrames = 0; double rbUpd = 0, rbUpdMax = 0; long rbDraws = 0; char rbName[32] = "";
	auto rbFlush = [&]() {
		if (!roomBench || rbFrames == 0) return;
		char rb[1024]; game_rprof_report(rb, sizeof rb);
		printf("[room %-6s %5d f] upd avg %6.1fus max %7.1fus | draws %5ld sprites %5ld pageSw %3ld rects %3ld\n    %s\n", rbName, rbFrames, rbUpd / rbFrames, rbUpdMax,
		       rbDraws / rbFrames, stDraw / rbFrames, stPageSw / rbFrames, stRect / rbFrames, rb);
		rbFrames = 0; rbUpd = rbUpdMax = 0; rbDraws = 0; stDraw = stPageSw = stRect = stAdd = 0;
	};
	while (frames < 20000) {
		auto t0 = clk::now();
		game_update(none);
		auto t1 = clk::now();
		game_render();
		auto t2 = clk::now();
		frames++;
		if (getenv("TRACE") && frames <= atoi(getenv("TRACE"))) {
			char st[512]; game_status(st, sizeof st);
			for (char *c = st; *c; c++) if (*c == '\n') *c = ' ';
			printf("f%d %s\n", frames, st);
		}
		double u = us(t0, t1), r = us(t1, t2);
		if (roomBench) { if (strcmp(rbName, game_room_name())) { rbFlush(); snprintf(rbName, sizeof rbName, "%s", game_room_name()); } rbFrames++; rbUpd += u; if (u > rbUpdMax) rbUpdMax = u; rbDraws += drawCalls; }
		upd += u; ren += r; if (u > updMax) updMax = u; if (r > renMax) renMax = r;
		draws += drawCalls; if (drawCalls > drawMax) drawMax = drawCalls;
		if (getenv("SHOTS")) {
			int a = 0, b = 0; sscanf(getenv("SHOTS"), "%d-%d", &a, &b);
			if (frames >= a && frames <= b && (frames - a) % 5 == 0) {
				char p[512]; snprintf(p, sizeof p, "%s/f%05d.ppm", outdir, frames); shot(p);
			}
		}
		if (game_room_index() != lastRoom && rasterize) {
			lastRoom = game_room_index();
			char p[512]; snprintf(p, sizeof p, "%s/%03d_%s.ppm", outdir, shots++, game_room_name()); shot(p);
		}
		if (!game_tas_running() && ++idle > 120) break;
	}
	rbFlush();
	char p[512]; snprintf(p, sizeof p, "%s/%03d_end.ppm", outdir, shots++); shot(p);
	char st[512]; game_status(st, sizeof st);
	printf("---\n%s\nframes %d deaths %d rooms %d\n", st, frames, deathCount, game_rooms_visited());
	printf("PC timing: update avg %.1fus max %.1fus | render(software) avg %.1fus | draws avg %.0f max %d\n",
	       upd / frames, updMax, ren / frames, (double)draws / frames, drawMax);
	return 0;
}

// Tries TAS start offsets; scores how many rooms are reached before the first death.
static int search(const char *tasFile, int from, int to) {
	rasterize = false; logQuiet = getenv("LOGLOUD") == nullptr;
	int best = -1, bestRooms = -1, bestFrame = 0;
	Input none = {};
	for (int off = from; off <= to; off++) {
		game_reset();
		game_tas_load(tasFile, false);
		game_tas_set_cursor(off);
		int f = 0;
		while (game_tas_running() && deathCount == 0 && f < 6000) { game_update(none); f++; }
		int rooms = game_rooms_visited();
		printf("offset %4d: rooms %2d, died %d, ended in %s after %d frames\n", off, rooms, deathCount, game_room_name(), f);
		if (rooms > bestRooms || (rooms == bestRooms && f > bestFrame)) { bestRooms = rooms; best = off; bestFrame = f; }
	}
	printf("best offset %d (%d rooms)\n", best, bestRooms);
	return 0;
}

// Plays until a not-yet-visited room is entered (1), the player dies (-1) or time runs out (0).
static int simulate(int maxFrames, int *usedFrames) {
	Input none = {};
	int rooms = game_rooms_visited(), deaths = deathCount;
	for (int f = 0; f < maxFrames; f++) {
		game_update(none);
		if (deathCount != deaths) { *usedFrames = f; return -1; }
		if (game_rooms_visited() != rooms) { *usedFrames = f; return 1; }
		if (!game_tas_running()) { *usedFrames = f; return 0; }
	}
	*usedFrames = maxFrames;
	return 0;
}

// Plays the TAS room by room. When the unmodified inputs fail to reach a new room, tries shifting the
// TAS cursor at the room entry by -window..+window frames and keeps the smallest shift that works.
static int resync(const char *tasFile, int skip, int window) {
	rasterize = false; logQuiet = getenv("LOGLOUD") == nullptr;
	game_tas_load(tasFile, false);
	game_tas_set_cursor(skip);
	std::vector<std::pair<std::string, int>> syncs;
	void *entry = game_snapshot();
	std::string room = game_room_name();
	for (;;) {
		int used, r;
		game_restore(entry);
		r = simulate(2400, &used);
		if (r == 1) {
			printf("%-5s ok        -> %s (%d frames)\n", room.c_str(), game_room_name(), used);
		} else {
			int bestD = 99999, bestUsed = 0;
			for (int a = 1; a <= window * 2; a++) {
				int d = (a % 2 ? 1 : -1) * ((a + 1) / 2);
				game_restore(entry);
				game_tas_set_cursor(game_tas_cursor() + d);
				if (simulate(2400, &used) == 1 && (abs(d) < abs(bestD) || (abs(d) == abs(bestD) && used < bestUsed))) { bestD = d; bestUsed = used; }
			}
			if (bestD == 99999) {
				game_restore(entry); simulate(2400, &used);
				printf("%-5s STUCK (%s) - no shift within +-%d frames reaches a new room\n", room.c_str(), r < 0 ? "dies" : "no exit", window);
				break;
			}
			game_restore(entry);
			int at = game_tas_cursor() + bestD;
			game_tas_set_cursor(at);
			simulate(2400, &used);
			syncs.push_back({room, at});
			printf("%-5s shift %+d -> %s (%d frames)\n", room.c_str(), bestD, game_room_name(), used);
		}
		game_snapshot_free(entry);
		entry = game_snapshot();
		room = game_room_name();
		if (room == "end" || !game_tas_running()) break;
	}
	printf("final room %s, TAS frame %d/%s\nsyncs:", game_room_name(), game_tas_cursor(), game_tas_running() ? "running" : "ended");
	for (auto &s : syncs) printf(" %s=%d", s.first.c_str(), s.second);
	printf("\n");
	return 0;
}

// For each game frame F in [from,to], shifts the TAS cursor by delta at F and reports the farthest room reached.
static int shiftScan(const char *tasFile, int skip, int from, int to, int delta) {
	rasterize = false; logQuiet = getenv("LOGLOUD") == nullptr;
	Input none = {};
	for (int F = from; F <= to; F++) {
		game_reset();
		game_tas_load(tasFile, false);
		game_tas_set_cursor(skip);
		int f = 0;
		while (game_tas_running() && deathCount == 0 && f < 4000) {
			if (f == F) game_tas_set_cursor(game_tas_cursor() + delta);
			game_update(none); f++;
		}
		printf("shift %+d at frame %4d: %2d rooms, %s in %s at frame %d\n", delta, F, game_rooms_visited(),
		       deathCount ? "died" : "stopped", game_room_name(), f);
	}
	return 0;
}

// Nudges the player by (dx,dy) at game frame F and reports how far the TAS then gets (rooms, farthest TAS frame).
static int perturb(const char *tasFile, int skip, int F, int span, int limit) {
	extern void game_debug_nudge(int, int);
	rasterize = false; logQuiet = getenv("LOGLOUD") == nullptr;
	Input none = {};
	for (int dy = -span; dy <= span; dy++)
		for (int dx = -span; dx <= span; dx++) {
			game_reset(); game_tas_load(tasFile, false); game_tas_set_cursor(skip);
			int f = 0;
			while (game_tas_running() && deathCount == 0 && f < limit) {
				if (f == F) game_debug_nudge(dx, dy);
				game_update(none); f++;
			}
			printf("nudge %+d,%+d at %d: %2d rooms, %s in %s, cursor %d\n", dx, dy, F, game_rooms_visited(), deathCount ? "died" : "stopped", game_room_name(), game_tas_cursor());
		}
	return 0;
}

// Writes one state line per game frame in the oracle's format: cursor room x y remX remY spdX spdY state dashes freeze
static int oracleLog(const char *tasFile, int skip, const char *outFile) {
	rasterize = false; logQuiet = getenv("LOGLOUD") == nullptr;
	game_tas_load(tasFile, false); game_tas_set_cursor(skip);
	FILE *f = fopen(outFile, "w");
	Input none = {};
	int idle = 0;
	while (idle < 90) {
		char line[256];
		int cur = game_tas_cursor();
		game_update(none);
		game_state_line(line, sizeof line);
		// the cursor shown is the one that drove this frame; after the movie ends the game keeps
		// running, so continue the cursor numbering (the oracle's log does the same)
		char *sp = strchr(line, ' ');
		fprintf(f, "%d%s\n", cur + idle, sp);
		if (!game_tas_running()) idle++;
	}
	fclose(f);
	return 0;
}

void plat_bottom(bool on) { uiSpace = on; if (on) hrtCur = -1; } // the bottom screen is drawn 1:1 (BOTTOM=1 dump in shot())
void plat_submit() {}
void plat_wipe_fit(bool) {} // the host renders the 400x225 UI area only
int main(int argc, char **argv) {
	if (argc < 5) { fprintf(stderr, "usage: see header\n"); return 1; }
	romfs = argv[1]; pagesDir = argv[2];
	for (int i = 0;; i++) {
		char p[512]; snprintf(p, sizeof p, "%s/page%d.rgba", pagesDir.c_str(), i);
		FILE *f = fopen(p, "rb"); if (!f) break;
		std::vector<uint8_t> d(1024 * 1024 * 4);
		if (fread(d.data(), 1, d.size(), f) != d.size()) { fclose(f); break; }
		fclose(f); pages.push_back(d);
	}
	{ char p[512]; snprintf(p, sizeof p, "%s/font.rgba", pagesDir.c_str()); FILE *f = fopen(p, "rb");
	  if (f) { { char q[512]; snprintf(q, sizeof q, "%s/font.size", pagesDir.c_str()); FILE *g = fopen(q, "r"); int w; if (g) { if (fscanf(g, "%d %d", &w, &fontH) != 2) fontH = 256; fclose(g); } } fontPage.resize(1024 * (size_t)fontH * 4); if (fread(fontPage.data(), 1, fontPage.size(), f) != fontPage.size()) fontPage.clear(); fclose(f); } }
	{ char p[512]; snprintf(p, sizeof p, "%s/font_hi.rgba", pagesDir.c_str()); FILE *f = fopen(p, "rb");
	  if (f) { char q[512]; snprintf(q, sizeof q, "%s/font_hi.size", pagesDir.c_str()); FILE *g = fopen(q, "r"); if (g) { if (fscanf(g, "%d %d", &fontHiW, &fontHiH) != 2) fontHiW = 512; fclose(g); }
	    fontHiPage.resize((size_t)fontHiW * fontHiH * 4); if (fread(fontHiPage.data(), 1, fontHiPage.size(), f) != fontHiPage.size()) fontHiPage.clear(); fclose(f); } }
	if (getenv("CH")) game_set_start(atoi(getenv("CH")), getenv("ROOM"));
	bool menuBoot = getenv("HOST_MENU") != nullptr;
	if (!game_init(!menuBoot)) { fprintf(stderr, "init failed\n"); return 1; }
	if (menuBoot) game_ui_begin();
	{ // dev switches: FXON=<hex mask of FXP_* passes to switch on>, FX_CPU=1 keeps the CPU versions of the GPU-ported passes (A/B comparison of renders)
		extern bool mrGpuOn;
		if (const char *m = getenv("FXON")) { unsigned v = (unsigned)strtoul(m, nullptr, 16); settings.FxSet |= (uint8_t)(v & 255); settings.FxVal |= (uint8_t)(v & 255); settings.FxSet2 |= (uint8_t)(v >> 8); settings.FxVal2 |= (uint8_t)(v >> 8); }
		if (const char *m = getenv("FXAPPROX")) settings.FxApprox = (uint8_t)strtoul(m, nullptr, 16); // the passes of FXON in Approximate mode
		if (getenv("FX_CPU")) { extern bool glowGpuOn; mrGpuOn = false; glowGpuOn = false; }
		if (getenv("DUSTSELF")) { extern void dustSelfTest(); dustSelfTest(); return 0; }
		if (getenv("GLSELF")) { extern void glitchSelfTest(); glitchSelfTest(); return 0; }
		if (getenv("DSSELF")) { extern void distortSelfTest(); distortSelfTest(); return 0; }
		if (getenv("MRSELF")) { extern void mirrorSelfTest(); mirrorSelfTest(); return 0; }
	}
	if (getenv("LISTROOMS")) { extern void game_debug_rooms(); game_debug_rooms(); return 0; }
	if (getenv("NORASTER")) rasterize = false; // bench: game-side CPU cost only
	if (getenv("DREAMDASH")) { extern void game_debug_dreamdash(bool); game_debug_dreamdash(true); }
	if (getenv("START_POS")) { extern void game_debug_teleport(int,int); extern void game_debug_cassdone(); int a=0,b=0; sscanf(getenv("START_POS"),"%d,%d",&a,&b); if (getenv("CASSDONE")) game_debug_cassdone(); game_debug_teleport(a,b); }
	if (getenv("START_REM")) { extern void game_debug_setrem(float,float); float a=0,b=0; sscanf(getenv("START_REM"),"%f,%f",&a,&b); game_debug_setrem(a,b); }
	if (getenv("TILES")) { extern void game_debug_tiles(int,int,int,int); int a,b,c,d; sscanf(getenv("TILES"),"%d,%d,%d,%d",&a,&b,&c,&d); game_debug_tiles(a,b,c,d); return 0; }
	std::string mode = argv[3];
	if (mode == "script") return runScript(argv[4], argv[5]);
	if (mode == "tas") return runTas(argv[4], argv[5], argc > 6 && !strcmp(argv[6], "assisted"), argc > 7 ? atoi(argv[7]) : 0);
	if (mode == "search") return search(argv[4], atoi(argv[5]), atoi(argv[6]));
	if (mode == "oraclelog") return oracleLog(argv[4], atoi(argv[5]), argv[6]);
	if (mode == "perturb") return perturb(argv[4], atoi(argv[5]), atoi(argv[6]), atoi(argv[7]), atoi(argv[8]));
	if (mode == "resync") return resync(argv[4], atoi(argv[5]), atoi(argv[6]));
	if (mode == "shiftscan") return shiftScan(argv[4], atoi(argv[5]), atoi(argv[6]), atoi(argv[7]), atoi(argv[8]));
	fprintf(stderr, "unknown mode\n");
	return 1;
}

// harness stubs for the newer platform.h entry points (storage always opens, no atlas residency, no extra textures / lowpass)
bool plat_save_open() { return true; }
bool plat_save_exists(int slot) { const char *dir = getenv("CELESTE_SAVEDIR"); if (!dir) return false; std::string p = std::string(dir) + "/save" + std::to_string(slot) + ".bin"; FILE *f = fopen(p.c_str(), "rb"); if (!f) return false; fclose(f); return true; }
bool plat_save_quarantine(int) { return true; }
void plat_pages_area(int) {}
void plat_pages_badeline(bool) {}
void plat_pages_prefetch(int) {}
void plat_pages_portraits_release() {}
void plat_pages_map(int) {}
void plat_pages_room(int) {}
void plat_fxtex_draw_sub(int, float, float, float, float, float, int, int, int, int) {}
// Triangles textured from a render target (u, v in its texels), premultiplied source-over; nearest texel (the 3DS default for the trail cells is nearest too)
static void hostTris(int rt, const PVtx *v, int n, bool replace, int mask) {
	if (rt < 0 || rt >= 32 || !hrts[rt].used || hrtCur == rt || !rasterize) return;
	const HRt &t = hrts[rt]; float s = SC();
	int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	for (int k = 0; k + 2 < n; k += 3) {
		PVtx a = v[k], b = v[k + 1], c = v[k + 2];
		float ax = a.x, ay = a.y, bx = b.x, by = b.y, cx2 = c.x, cy2 = c.y;
		ZOOM_XY(ax, ay); ZOOM_XY(bx, by); ZOOM_XY(cx2, cy2);
		ax *= s; ay *= s; bx *= s; by *= s; cx2 *= s; cy2 *= s;
		float den = (by - cy2) * (ax - cx2) + (cx2 - bx) * (ay - cy2);
		if (fabsf(den) < 1e-6f) continue;
		int x0 = (int)floorf(fminf(ax, fminf(bx, cx2))), x1 = (int)ceilf(fmaxf(ax, fmaxf(bx, cx2))), y0 = (int)floorf(fminf(ay, fminf(by, cy2))), y1 = (int)ceilf(fmaxf(ay, fmaxf(by, cy2)));
		for (int py = std::max(y0, 0); py < std::min(y1, dh); py++) for (int px = std::max(x0, 0); px < std::min(x1, dw); px++) {
			float fx = px + 0.5f, fy = py + 0.5f;
			float l1 = ((by - cy2) * (fx - cx2) + (cx2 - bx) * (fy - cy2)) / den, l2 = ((cy2 - ay) * (fx - cx2) + (ax - cx2) * (fy - cy2)) / den, l3 = 1.f - l1 - l2;
			if (l1 < 0 || l2 < 0 || l3 < 0) continue;
			int tx = (int)(l1 * a.u + l2 * b.u + l3 * c.u), ty = (int)(l1 * a.v + l2 * b.v + l3 * c.v);
			if (tx < 0 || ty < 0 || tx >= t.w || ty >= t.h) continue;
			const uint8_t *q = &t.px[((size_t)ty * t.w + tx) * 4];
			float cr = l1 * a.r + l2 * b.r + l3 * c.r, cg = l1 * a.g + l2 * b.g + l3 * c.g, cb = l1 * a.b + l2 * b.b + l3 * c.b, ca = l1 * a.a + l2 * b.a + l3 * c.a;
			float sr = q[0] / 255.f * cr, sg = q[1] / 255.f * cg, sb = q[2] / 255.f * cb, sa = q[3] / 255.f * ca; // texture (premultiplied) x vertex colour (premultiplied)
			if (!replace && sa <= 0.f && sr <= 0.f && sg <= 0.f && sb <= 0.f) continue;
			uint8_t *d = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
			const float src[3] = {sr, sg, sb};
			if (replace) { for (int i = 0; i < 3; i++) if (mask & (1 << i)) d[i] = (uint8_t)fminf(255.f, src[i] * 255.f + 0.5f); if (hrtCur >= 0 && (mask & 8)) d[3] = (uint8_t)fminf(255.f, sa * 255.f + 0.5f); continue; }
			for (int i = 0; i < 3; i++) d[i] = (uint8_t)fminf(255.f, src[i] * 255.f + d[i] * (1.f - sa) + 0.5f);
			if (hrtCur >= 0) d[3] = (uint8_t)fminf(255.f, sa * 255.f + d[3] * (1.f - sa) + 0.5f);
		}
	}
}
void plat_rt_tris(int rt, const PVtx *v, int n, bool) { hostTris(rt, v, n, false, 15); }
void plat_rt_tris_replace(int rt, const PVtx *v, int n, int mask) { hostTris(rt, v, n, true, mask); }
bool plat_rt_grade_lut(int, const float *, const float *) { return false; } // the host has no fragment lighting: the CPU grade runs
void plat_rt_desat(int src, float k) { // the TEV chain with its 8-bit constants
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur < 0 || hrtCur == src || !rasterize) return; HRt &s = hrts[src], &d = hrts[hrtCur];
	auto c8 = [](float v) { return (int)(std::min(std::max(v, 0.f), 1.f) * 255.f + 0.5f); }; const int wb[3] = {c8(0.5f + 0.3f * 0.5f), c8(0.5f + 0.59f * 0.5f), c8(0.5f + 0.11f * 0.5f)}; const int k8 = c8(k);
	for (int py = 0; py < d.h && py < s.h; py++) for (int px = 0; px < d.w && px < s.w; px++) {
		const uint8_t *q = &s.px[((size_t)py * s.w + px) * 4]; uint8_t *p = &d.px[((size_t)py * d.w + px) * 4];
		int h[3]; for (int c = 0; c < 3; c++) h[c] = (q[c] * 128 + 127) / 255 + 128; // tex * 0.5 + 0.5 (8-bit)
		float dot = 0.f; for (int c = 0; c < 3; c++) dot += ((float)h[c] / 255.f - 0.5f) * ((float)wb[c] / 255.f - 0.5f); int g = c8(4.f * dot);
		for (int c = 0; c < 3; c++) p[c] = (uint8_t)((g * k8 + q[c] * (255 - k8) + 127) / 255);
		p[3] = q[3];
	}
}
bool plat_rt_blit_grade(int src, float x, float y, float w, float h, bool flipX, float k, const float t[3], const float g[3], const float o[3]) { // the six TEV stages with their 8-bit constants, nearest
	if (src < 0 || src >= 32 || !hrts[src].used || hrtCur == src) return false;
	if (!rasterize) return true; HRt &s = hrts[src];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; } { float sc = SC(); x *= sc; y *= sc; w *= sc; h *= sc; }
	auto c8 = [](float v) { return (int)(std::min(std::max(v, 0.f), 1.f) * 255.f + 0.5f); }; const int wb[3] = {c8(0.5f + 0.3f * 0.5f), c8(0.5f + 0.59f * 0.5f), c8(0.5f + 0.11f * 0.5f)}; const int k8 = c8(k);
	const int dw = hrtCur >= 0 ? hrts[hrtCur].w : FBW, dh = hrtCur >= 0 ? hrts[hrtCur].h : FBH;
	for (int py = std::max(0, (int)floorf(y)); py < std::min(dh, (int)ceilf(y + h)); py++) for (int px = std::max(0, (int)floorf(x)); px < std::min(dw, (int)ceilf(x + w)); px++) {
		float fu = (px + 0.5f - x) / w * s.w, fv = (py + 0.5f - y) / h * s.h; if (fu < 0 || fv < 0 || fu >= s.w || fv >= s.h) continue;
		if (flipX) fu = std::min((float)s.w - fu, (float)s.w - 0.001f);
		const uint8_t *q = &s.px[((size_t)(int)fv * s.w + (int)fu) * 4]; const int a = q[3]; if (!a) continue;
		int hb[3]; for (int c = 0; c < 3; c++) hb[c] = (q[c] * 128 + 127) / 255 + 128;
		float dot = 0.f; for (int c = 0; c < 3; c++) dot += ((float)hb[c] / 255.f - 0.5f) * ((float)wb[c] / 255.f - 0.5f); const int grey = c8(4.f * dot);
		uint8_t *p = hrtCur >= 0 ? &hrts[hrtCur].px[((size_t)py * dw + px) * 4] : fb[py][px];
		for (int c = 0; c < 3; c++) {
			int v = (grey * k8 + q[c] * (255 - k8) + 127) / 255; v = std::max(v - c8(t[c]), 0); v = std::min((v * c8(g[c] * 0.5f) * 2 + 127) / 255, 255); v = std::min(v + c8(o[c]), 255);
			p[c] = (uint8_t)std::min(255, v + p[c] * (255 - a) / 255);
		}
	}
	return true;
}
void plat_snd_lowpass(int, float) {}
