// 3DS entry point: citro2d renderer on the top screen; status, timing and the event log on the bottom screen.
// SELECT+Y runs the bundled Chapter 1 TAS as a benchmark and writes sdmc:/3ds/celeste3ds/logs/bench.txt.
#include <3ds.h>
#include <citro2d.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include "perf_log.h"
#include <dirent.h>
#include "platform/platform.h"
#include "platform/rectunion.h"
#include "platform/clip2d.h"
#include "platform/saveio.h"
#include <malloc.h>
#include <vector>

// libctru's default heap allocator (__system_allocateHeaps) splits free application memory
// in half and then caps the linear (GSP) heap at LINEAR_HEAP_SIZE_CAP = 32MB regardless of
// the exheader SystemMode, so "SystemMode: 96MB" only enlarged the non-linear main heap.
// Boot needs ~30MB of linearAlloc (7 atlas pages x 4MB + font 2MB, allocated last) plus
// gfxInitDefault/C3D/C2D reserves, which leaves under 2MB -- so on real hardware the font's
// 2MB linearAlloc failed and the boot screen printed "font: t3x=MISSING (0x0)".
// Define the weak symbols ourselves: 36MB linear for the textures and gfx pipeline,
// the rest of the region (>=64MB with SystemMode 96MB) goes to the main heap.
// The original 3DS has no more than this to give (SystemMode 96MB, packaging/celeste3ds.rsf): do not raise it.
#if !defined(ASSET_MAX_PAGES) || !defined(ASSET_STYLE_RESERVE) || !defined(ASSET_LINEAR_MB)
#error "build with the Makefile: ASSET_MAX_PAGES / ASSET_STYLE_RESERVE / ASSET_LINEAR_MB come from tools/ASSET_LIMITS"
#endif
u32 __ctru_linear_heap_size = ASSET_LINEAR_MB * 1024 * 1024; // the wanted budget; __system_allocateHeaps below lowers it when the console cannot give that much
u32 __ctru_heap_size = 0; // set by __system_allocateHeaps
// Runtime heap split (replaces libctru's weak version, which svcBreak()s when heap+linear exceed the process commit limit: a fixed 52MB linear
// cannot exist on a retail Old 3DS with its 64MB application region). The linear heap gets min(budget, avail - HEAP_FLOOR); the rest is the main heap.
extern "C" {
extern u32 __ctru_heap, __ctru_linear_heap;
extern char *fake_heap_start, *fake_heap_end;
void mappableInit(u32 addrMin, u32 addrMax);
}
#define HEAP_FLOOR_MB 16 // measured: the heap arena peaks at 14.5MB (Farewell map start); 12MB made the LostLevels.map read fail
u32 g_commitAvail = 0;
extern "C" void __system_allocateHeaps(void) {
	Handle rl = 0; s64 lim = 0, cur = 0; ResourceLimitType t = RESLIMIT_COMMIT;
	if (svcGetResourceLimit(&rl, CUR_PROCESS_HANDLE) < 0) svcBreak(USERBREAK_PANIC);
	svcGetResourceLimitLimitValues(&lim, rl, &t, 1);
	svcGetResourceLimitCurrentValues(&cur, rl, &t, 1);
	svcCloseHandle(rl);
	u32 avail = (u32)(lim - cur) & ~0xFFFu;
#ifdef CELESTE_COMMIT_CAP_KB // emulator test only: Azahar gives a homebrew 3dsx the 96MB region, a retail original 3DS has a 64MB one; this caps the commit limit the heap split sees
	if (avail > (u32)CELESTE_COMMIT_CAP_KB * 1024u) avail = (u32)CELESTE_COMMIT_CAP_KB * 1024u;
#endif
	g_commitAvail = avail;
	u32 want = __ctru_linear_heap_size, floorB = HEAP_FLOOR_MB * 1024 * 1024;
	u32 lin = want;
	if (avail < want + floorB) lin = avail > floorB ? (avail - floorB) & ~0xFFFu : 0;
	__ctru_linear_heap_size = lin;
	__ctru_heap_size = avail - lin;
	u32 tmp = 0;
	if (svcControlMemory(&tmp, 0x08000000, 0, __ctru_heap_size, MEMOP_ALLOC, (MemPerm)(MEMPERM_READ | MEMPERM_WRITE)) < 0) svcBreak(USERBREAK_PANIC);
	__ctru_heap = tmp;
	if (lin && svcControlMemory(&tmp, 0, 0, lin, MEMOP_ALLOC_LINEAR, (MemPerm)(MEMPERM_READ | MEMPERM_WRITE)) < 0) svcBreak(USERBREAK_PANIC);
	__ctru_linear_heap = tmp;
	mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
	fake_heap_start = (char *)__ctru_heap;
	fake_heap_end = (char *)__ctru_heap + __ctru_heap_size;
}
// New 3DS family (also New 2DS XL): set at the top of main(). Original 3DS/2DS never take a path gated on it.
bool g_isNew3DS = false;
static unsigned cmdBufferBytes = 0;
static float cmdPeak = 0.f;
static int cmdPeakMap = -1, cmdPeakRoom = -1;
static const char *consoleModel = "unknown";
static const char *consoleFamily = "unknown";
static void initPerfLogs() {
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/celeste3ds", 0777);
	mkdir(PERF_DIR, 0777);
	if (R_FAILED(cfguInit())) return;
	u8 model = 0xff;
	Result rc = CFGU_GetSystemModel(&model);
	cfguExit();
	if (R_FAILED(rc)) return;
	if (model <= CFG_MODEL_N2DSXL)
		consoleFamily = (model == CFG_MODEL_N3DS || model == CFG_MODEL_N3DSXL || model == CFG_MODEL_N2DSXL) ? "New" : "Old";
	switch (model) {
		case CFG_MODEL_3DS: consoleModel = "3DS"; break;
		case CFG_MODEL_3DSXL: consoleModel = "3DS_LL/XL"; break;
		case CFG_MODEL_N3DS: consoleModel = "New_3DS"; break;
		case CFG_MODEL_2DS: consoleModel = "2DS"; break;
		case CFG_MODEL_N3DSXL: consoleModel = "New_3DS_LL/XL"; break;
		case CFG_MODEL_N2DSXL: consoleModel = "New_2DS_LL/XL"; break;
	}
}
void writePerfHeader(FILE *f) {
#ifdef PORT_STABLE
#define PERF_STR_(v) #v
#define PERF_STR(v) PERF_STR_(v)
	fprintf(f, "version=stable_%s build=%d ", PERF_STR(PORT_STABLE), PORT_BUILD);
#endif
	fprintf(f, "model=%s family=%s\n", consoleModel, consoleFamily);
}

#define MAX_PAGES ASSET_MAX_PAGES // tools/ASSET_LIMITS MAX_PAGES: the page table size = the atlas pages (38 now) + the style pages of one map (up to ASSET_STYLE_RESERVE = 7: LostLevels). tools/asset_budget.py fails the conversion when the atlas outgrows it; the limit that matters is the linear heap, and a page is resident only while its areas run
static C3D_Tex pages[MAX_PAGES];
static int pageCount = 0;
static bool pageRes[MAX_PAGES]; static u8 pageGroup[MAX_PAGES]; // pageRes: the page's texture is in linear memory; pageGroup: tools/convert.py Packer.PAGE_GROUP (0 common, 1 Overworld only, 2 gameplay only)
static int pageArea = 0; // the area (AreaData id, 10 = Farewell) whose gameplay pages are resident
static int pageLimit = 0, styCount = 0; // pageLimit: atlas pages + the map's style pages (draws above it are ignored)
static u32 pageMask[MAX_PAGES]; static int pageH[MAX_PAGES]; static bool pageWant[MAX_PAGES]; // pageMask: the areas (bit = area 0..10) whose maps need a gameplay page resident; pageH: the stored height; pageWant: drawn while not resident
static int pageMissX[MAX_PAGES], pageMissY[MAX_PAGES]; // the first texel origin drawn from a page that was not resident (logged by pagesDemand: names the image the static analysis missed)
static inline bool pageOk(int page, int sx = -1, int sy = -1) {
	if (page >= 0 && page < pageLimit && pageRes[page]) return true;
	if (page >= 0 && page < pageCount) { if (!pageWant[page]) { pageMissX[page] = sx; pageMissY[page] = sy; } pageWant[page] = true; } // demand loading (pagesDemand, before the next frame): the static area analysis missed this image
	return false;
}
// The 320x180 game view is scaled 1.25x to 400x225 (full width of the 400x240 top screen, 7px bars above and below).
static const float SCALE = 400.0f / VIEW_W, VX = 0, VY = floorf((240 - VIEW_H * SCALE) / 2);
static C3D_Tex fontTex, fontHiTex; static bool fontOk = false, fontHiOk = false;
bool plat_zoomOn = false; float plat_zoomS = 1, plat_zoomCx = 0, plat_zoomCy = 0, plat_zoomOx = 0, plat_zoomOy = 0;
static float curScale = SCALE; // plat_ui(true): 1 (400x225 units), false: the 320x180 view scaled 1.25
static float curVX = VX, curVY = VY; // view origin of the target being drawn (plat_bottom: the bottom target, 320x240 units from (0, 0))
static C3D_RenderTarget *botTarget = nullptr; // the bottom screen (null in profiling builds with the console there)
static void bottomRebind(); // plat_bottom(true) after a plat_rt_set: back to the bottom screen (plat_rt_set(-1) would go to the top one)
void plat_bottom(bool on) { C2D_Flush(); if (on) { bottomRebind(); curVX = 0; curVY = 0; curScale = 1.0f; } else { curVX = VX; curVY = VY; curScale = SCALE; } }
void plat_ui(bool on) { C2D_Flush(); curScale = on ? 1.0f : SCALE; }
static bool wipeFit = false;
static int fitMode = 0; // game_screen_fit(): 0 Backdrop, 1 Stretch, 2 As is, 3 Crop
// Stretch / Crop transform the whole top-screen scene (the view matrix is applied on top of the VX / VY view origin); Backdrop / As is draw the view as is
static void applyFitView() {
	C2D_ViewReset();
	if (fitMode == 1) { C2D_ViewScale(1.0f, 240.0f / 225.0f); C2D_ViewTranslate(0.0f, -VY); }
	else if (fitMode == 3) { const float k = 240.0f / 225.0f; C2D_ViewTranslate(200.0f, 0.0f); C2D_ViewScale(k, k); C2D_ViewTranslate(-200.0f, -VY); }
}
static void fitPoint(float &x, float &y) { // the same transform for the vertices citro3d draws itself (plat_tris)
	if (fitMode == 1) y = (y - VY) * (240.0f / 225.0f);
	else if (fitMode == 3) { const float k = 240.0f / 225.0f; x = (x - 200.0f) * k + 200.0f; y = (y - VY) * k; }
}
void plat_wipe_fit(bool on) { C2D_Flush(); wipeFit = on && (fitMode == 0 || fitMode == 2); } // Stretch / Crop already cover all 240 rows
// wipeFit: a UI-space (scale 1) y / height pair is mapped onto the full 240-row screen (no VY offset)
static int rtCur = -1; // the render target being drawn to (-1: the screen)
// citro2d's C2D_Prepare turns the depth test ON (GEQUAL, write all), but every 2D quad of this port has depth 0, so the test only ever compares equal values: the 2D scenes run with it OFF (same pixels, no depth
// buffer read / write per fragment). The mountain sets its own depth state for its passes (mtnDraw).
static inline void depth2D() { C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); }
// The GX command queue holds 32 entries and libctru panics (svcBreak USERBREAK_PANIC in gxCmdQueueAdd: the build 254 crash on a New 2DS XL) when a command is added to a full queue. Every render-target clear
// (C2D_TargetClear), mid-frame C3D_FrameSplit and read-back / write transfer is one or two entries. citro3d keeps the queue STOPPED from C3D_FrameBegin to C3D_FrameEnd (disassembly of citro3d 1.7.1), so
// nothing leaves it during a frame by itself, C3D_SyncDisplayTransfer included: gxQ counts every entry added since the frame began (a GPU_READBACK build restarts the count when it drains the queue).
// Past its budget a clear is drawn as a replace-blend quad and a plat_submit is skipped (no queue entry, same pixels); a read-back / write that no longer fits is refused (the caller skips its pass).
static int gxQ = 0;
#ifdef CELESTE_REMOTE // hardware test build: where a frame's time and queue entries go (written by the script command `prof <name>`, which also starts a new window)
struct HwStat { double sum = 0, max = 0; long n = 0; void add(double v) { sum += v; n++; if (v > max) max = v; } };
enum { HS_FRAME, HS_UPDATE, HS_AUDIO, HS_PAGES, HS_VSYNC, HS_FENCE, HS_TOP, HS_BOT, HS_END, HS_PROC, HS_GPU_BOT, HS_GPU_NOBOT, HS_DRAINMS, HS_DRAINS, HS_KICKS, HS_GXPEAK, HS_DRAWS, HS_QUADS, HS_PAGESW, HS_TINTED, HS_CMDBUF, HS_CLEARQUAD, HS_SUBSKIP, HS_XFERNO, HS_COUNT };
static const char *const hsName[HS_COUNT] = {"frame_ms", "update_ms", "audio_ms", "pages_ms", "vsync_wait_ms", "gpu_fence_wait_ms", "build_top_ms", "build_bottom_ms(frames_that_draw_it)", "frame_end_ms", "citro3d_processing_ms",
	"gpu_ms_after_bottom_frame", "gpu_ms_after_top_only_frame", "midframe_wait_ms", "midframe_waits", "midframe_kicks", "gx_queue_peak", "draw_calls", "sprite_quads", "texture_page_switches", "tinted_quads", "cmdbuf_used_pct",
	"clears_drawn_as_quads(budget)", "submits_skipped(budget)", "transfers_refused(budget)"};
static HwStat hs[HS_COUNT]; static long hsSlow = 0, hsVerySlow = 0;
#ifdef GPU_MIDFRAME
static bool hsPipe = true; // script `pipesplit 0|1`: whether plat_submit starts the GPU mid-frame (read-backs drain either way)
#else
static bool hsPipe = false;
#endif
static double hsDrainMs = 0; static int hsDrains = 0, hsKicks = 0, hsPeak = 0, hsClearQuad = 0, hsSubSkip = 0, hsXferNo = 0;
static inline double hsMs(u64 t) { return t * 1000.0 / SYSCLOCK_ARM11; }
static void hsQueue() { if (gxQ > hsPeak) hsPeak = gxQ; }
static void hsReport(FILE *f) {
	fprintf(f, "frames %ld | over 17.5 ms: %ld | over 34 ms: %ld\n", hs[HS_FRAME].n, hsSlow, hsVerySlow);
	for (int i = 0; i < HS_COUNT; i++) if (hs[i].n) fprintf(f, "%-40s avg %9.3f  max %9.3f  frames %ld\n", hsName[i], hs[i].sum / hs[i].n, hs[i].max, hs[i].n);
	for (HwStat &s : hs) s = HwStat();
	hsSlow = hsVerySlow = 0;
}
#define HS_QUEUE() hsQueue()
#define HS_COUNT_UP(x) (x)++
#else
#define HS_QUEUE() ((void)0)
#define HS_COUNT_UP(x) ((void)0)
#endif
#ifndef GXQ_CLEAR_BUDGET_V
#define GXQ_CLEAR_BUDGET_V 14 // test builds: -DGXQ_CLEAR_BUDGET_V=0 draws every render-target clear as a quad
#endif
static const int GXQ_CLEAR_BUDGET = GXQ_CLEAR_BUDGET_V, GXQ_SUBMIT_BUDGET = 22;
static int gxTransferLimit = 32 - 3; // final command list + two screen transfers, one more for stereo
// ---- Running the GX queue inside a frame. Two switches:
// GPU_READBACK (on by default, Makefile; EXTRA=-DNO_GPU_READBACK leaves it out): a read-back / write inside a frame runs and is waited for, and the queue is drained and stopped again before
// C3D_FrameEnd, which then behaves as ever. Without it nothing runs before C3D_FrameEnd and plat_rt_read_current() is false.
// GPU_MIDFRAME (off by default; EXTRA=-DGPU_MIDFRAME): plat_submit also starts the queue, so the GPU draws while the CPU builds the rest of the frame. Measured on a New 2DS XL this loses frames
// (the end-of-frame drain makes the CPU wait for the whole GPU: Summit e-13 26 ms with it, 17 without), so plat_submit does nothing by default. It implies GPU_READBACK.
// While the queue runs, an entry added to it may execute at once, so gpuPrepare() goes before everything that adds one: it ends the command list
// (with its flush flag) after flushing the whole linear heap, the flush C3D_FrameEnd does once per frame. The queue is the first member of citro3d's context (GX_BindQueue(&__C3D_Context), citro3d 1.7.1).
#if defined(GPU_MIDFRAME) && !defined(GPU_READBACK)
#define GPU_READBACK
#endif
#ifdef GPU_READBACK
extern "C" { extern gxCmdQueue_s __C3D_Context; extern u32 __ctru_linear_heap; }
static bool gpuLive = false; // the queue has been started and not stopped since
static void gpuSplit() { C2D_Flush(); GSPGPU_FlushDataCache((void *)__ctru_linear_heap, __ctru_linear_heap_size); C3D_FrameSplit(GX_CMDLIST_FLUSH); }
static inline void gpuPrepare() { if (gpuLive) gpuSplit(); }
static void gpuKick() { gpuSplit(); gxCmdQueueRun(&__C3D_Context); gpuLive = true; HS_COUNT_UP(hsKicks); }
static void gpuDrain() { // everything queued has run on return; the queue is stopped and empty, as after C3D_FrameBegin
	HS_QUEUE();
#ifdef CELESTE_REMOTE
	const u64 hsT = svcGetSystemTick();
#endif
	gpuKick();
	gxCmdQueueWait(&__C3D_Context, -1); gxCmdQueueStop(&__C3D_Context); gxCmdQueueClear(&__C3D_Context);
	gpuLive = false; gxQ = 2; // the bottom screen's clear may still be to come
#ifdef CELESTE_REMOTE
	hsDrainMs += hsMs(svcGetSystemTick() - hsT); hsDrains++;
#endif
}
#else
static inline void gpuPrepare() {}
#endif
void plat_submit() {
#if defined(GPU_MIDFRAME) || (defined(CELESTE_REMOTE) && defined(GPU_READBACK)) // the test build can switch it on at run time
#ifdef CELESTE_REMOTE
	if (!hsPipe) return;
#endif
	if (rtCur >= 0) return;
	if (gxQ + 1 > GXQ_SUBMIT_BUDGET) { HS_COUNT_UP(hsSubSkip); return; }
	gxQ++; HS_QUEUE(); gpuKick();
#endif
}
// A quad that lies wholly outside the screen target produces no pixel, so it is not submitted (exact; no target is larger than 400x240, a render target keeps its own size and is never rejected here).
static inline bool offScreen(float x, float y, float w, float h) { return rtCur < 0 && w > 0.f && h > 0.f && (x + w <= 0.f || x >= 400.f || y + h <= 0.f || y >= 240.f); }
static inline void fitY(float &y, float &h) { if (wipeFit && curScale == 1.0f) { const float k = 240.0f / (float)UI_H; y = y * k - curVY; h *= k; } }
static inline bool zoomNow() { return plat_zoomOn && curScale != 1.0f; } // game space only (not plat_ui / the bottom screen)
#define ZOOM_XY(x, y) do { if (zoomNow()) plat_zv(x, y); } while (0)
#define ZOOM_S() (zoomNow() ? plat_zoomS : 1.f)
void plat_tint_mode(bool multiply) { C2D_Flush(); C2D_SetTintMode(multiply ? C2D_TintMult : C2D_TintSolid); }
static const int TAS_SKIP = 85; // first TAS frame we feed (inputs start at 89, after the chapter intro)

// Converted assets live on the SD card (sdmc:/3ds/celeste3ds/, made by the web SD card maker) and win over the copy inside the CIA's romfs, which is
// only there in development builds. The asset-free CIA has no romfs at all. assetError is set by checkAssets() and shown by main().
#define SD_ASSETS "sdmc:/3ds/celeste3ds/"
#ifdef CELESTE_REMOTE // hardware test build: files that differ from the player's own set are overlaid from here, saves live apart (ctr-hwtest README)
#define SD_OVERLAY "sdmc:/3ds/hwtest/celeste/assets/"
#define SAVE_DIR "sdmc:/3ds/hwtest/celeste/saves"
#include "hwtarget.h" // from the ctr-hwtest repo
static void remoteLog(const char *s);
#else
#define SAVE_DIR "sdmc:/3ds/celeste3ds"
#endif
#ifdef CELESTE_REMOTE
#define SAVE_MKDIR() (mkdir("sdmc:/3ds/hwtest", 0777), mkdir("sdmc:/3ds/hwtest/celeste", 0777), mkdir(SAVE_DIR, 0777))
#else
#define SAVE_MKDIR() mkdir(SAVE_DIR, 0777)
#endif
static const char *assetError = nullptr;
static FILE *openAsset(const char *rel) {
	char p[160];
#ifdef CELESTE_REMOTE
	snprintf(p, sizeof p, SD_OVERLAY "%s", rel);
	if (FILE *f = fopen(p, "rb")) return f;
#endif
	snprintf(p, sizeof p, SD_ASSETS "%s", rel);
	if (FILE *f = fopen(p, "rb")) return f;
	snprintf(p, sizeof p, "romfs:/%s", rel);
	return fopen(p, "rb");
}
bool plat_asset_exists(const char *name) {
	FILE *f = openAsset(name);
	if (!f) return false;
	fclose(f);
	return true;
}
// Tex3DS streams compressed data in small chunks. Batch these into larger SD reads.
// The FILE owns its buffer, so main-thread and background reads never share storage.
static FILE *openTexture(const char *path) {
	FILE *f = openAsset(path);
	if (f) setvbuf(f, nullptr, _IOFBF, 32 * 1024);
	return f;
}
// version.txt (written by tools/convert.py from tools/ASSET_FORMAT_VERSION) must exist and match the game's compiled-in ASSET_FORMAT_VERSION. The SD copy wins, as for every other asset.
// A set without version.txt is from before the format was versioned (or half copied) and is refused, like atlas.bin / pagegroups.txt missing: loadPages needs both.
#ifdef PORT_BUILD
#define PORT_BUILD_NUM PORT_BUILD
#else
#define PORT_BUILD_NUM 0
#endif
static bool checkAssets() {
	static char msg[320];
	FILE *f = openAsset("version.txt");
	if (!f) {
		FILE *a = openAsset("atlas.bin");
		if (a) { fclose(a); assetError = "The game files have no version.txt\n(made by an old SD card maker, or\nonly partly copied).\nMake them again with the SD card maker."; }
		else assetError = "No game files found.\nMake them with the SD card maker\nand copy them to sdmc:/3ds/celeste3ds/";
		return false;
	}
	int v = -1; if (fscanf(f, "%d", &v) != 1) v = -1;
	fclose(f);
	if (v != ASSET_FORMAT_VERSION) {
		if (v > ASSET_FORMAT_VERSION) snprintf(msg, sizeof msg, "The game files on the SD card are\nformat %d (newer), this game (build %d)\nneeds format %d (older).\nThe GAME is out of date: install the\nlatest celeste3ds.cia from the releases\npage, or use an older SD card maker.", v, (int)PORT_BUILD_NUM, ASSET_FORMAT_VERSION);
		else if (v < 0) snprintf(msg, sizeof msg, "version.txt on the SD card is unreadable.\nThis game (build %d) needs format %d.\nMake the files again with the SD card maker.", (int)PORT_BUILD_NUM, ASSET_FORMAT_VERSION);
		else snprintf(msg, sizeof msg, "The game files on the SD card are\nformat %d (older), this game (build %d)\nneeds format %d (newer).\nThe FILES are out of date: make them\nagain with the current SD card maker.", v, (int)PORT_BUILD_NUM, ASSET_FORMAT_VERSION);
		assetError = msg; return false;
	}
	static const char *need[] = {"atlas.bin", "pagegroups.txt"}; // pagebudget.txt is only read by the converter-side budget check (tools/asset_budget.py), never by the game
	for (const char *n : need) {
		FILE *a = openAsset(n);
		if (a) { fclose(a); continue; }
		snprintf(msg, sizeof msg, "The game files are incomplete:\n%s is missing.\nMake them again with the SD card maker.", n);
		assetError = msg; return false;
	}
	return true;
}

// The caller owns the returned buffer. Keep the immutable model outside the linear heap.
static uint8_t *mountainModel = nullptr;
static size_t mountainBytes = 0;
static unsigned mountainHits = 0;
// A single owned map buffer passes from the page worker to loadMap.
void plat_snd_pump_ready();
static LightEvent mapReady;
static char pendingMap[64];
static uint8_t *prefetchedMap = nullptr;
static size_t prefetchedSize = 0;
static unsigned mapHits = 0;
static u64 mapWaitTicks = 0;
static uint8_t *readAsset(const char *name, size_t *size) {
	const bool model = g_isNew3DS && __ctru_heap_size >= (56u << 20) && !strcmp(name, "mtn_models.bin");
	if (model && mountainModel) {
		uint8_t *copy = (uint8_t *)malloc(mountainBytes);
		if (!copy) return nullptr;
		memcpy(copy, mountainModel, mountainBytes);
		*size = mountainBytes;
		++mountainHits;
		return copy;
	}
	FILE *f = openAsset(name);
	if (!f) return nullptr;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *d = (uint8_t *)malloc(n);
	if (d && fread(d, 1, n, f) != (size_t)n) { free(d); d = nullptr; }
	fclose(f);
	if (model && d && n >= 8 && n <= (4 << 20) && !memcmp(d, "MMDL", 4)) {
		mountainModel = (uint8_t *)malloc(n);
		if (mountainModel) { memcpy(mountainModel, d, n); mountainBytes = n; }
	}
	*size = n; return d;
}

uint8_t *plat_load(const char *name, size_t *size) {
	if (*pendingMap && !strcmp(name, pendingMap)) {
		u64 start = svcGetSystemTick();
		while (LightEvent_WaitTimeout(&mapReady, 4000000)) plat_snd_pump_ready();
		mapWaitTicks += svcGetSystemTick() - start;
		*pendingMap = 0;
		if (prefetchedMap) {
			++mapHits;
			*size = prefetchedSize;
			uint8_t *data = prefetchedMap;
			prefetchedMap = nullptr;
			return data;
		}
	}
	return readAsset(name, size);
}

bool plat_text_input(const char *hint, const char *initial, char *out, int maxChars) {
	C2D_Flush();
	SwkbdState swkbd; swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, maxChars);
	swkbdSetValidation(&swkbd, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	swkbdSetHintText(&swkbd, hint);
	if (initial && initial[0]) swkbdSetInitialText(&swkbd, initial);
	static char buf[128];
	SwkbdButton b = swkbdInputText(&swkbd, buf, sizeof buf);
	if (b != SWKBD_BUTTON_RIGHT || !buf[0]) return false; // left = Cancel, right = OK
	snprintf(out, (size_t)maxChars * 4 + 1, "%s", buf);
	return true;
}
void plat_log(const char *fmt, ...) {
	va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); fflush(stdout);
#ifdef CELESTE_REMOTE // the log goes to the PC (an SD append per line would disturb the timing being measured)
	{ char b[320]; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap); remoteLog(b); }
#elif defined(CELESTE_DEBUG) // debug builds also append to the SD card (emulator runs read it: the screenshot capture of the bottom-screen log is unreliable)
	if (FILE *lf = fopen(PERF_DIR "/debug.log", "a")) { va_start(ap, fmt); vfprintf(lf, fmt, ap); va_end(ap); fclose(lf); }
#endif
}

static void savePath(int slot, char *out, size_t n) { snprintf(out, n, SAVE_DIR "/save%d.bin", slot); }
// Save writes run on a background thread: saveio_write (tmp write + read-back verify + .bak rotation + 2 renames) costs several hundred ms to seconds on the SD card, and used to
// stall the frame loop for that long. Callers hand over a copy; the queue holds at most one job per slot (a newer state replaces a job that has not started). All the other plat_save_*
// calls drain the queue first, so the file layer is only ever used by one thread at a time.
struct SaveJob { int slot; std::vector<uint8_t> data; };
static LightLock g_svLock; static LightEvent g_svWake; static std::vector<SaveJob> g_svQ; static std::vector<int> g_svFailed;
static bool g_svInflight = false, g_svInit = false; static Thread g_svThread = nullptr;
static bool saveWriteSync(int slot, const void *data, size_t size) {
	char path[96]; savePath(slot, path, sizeof path);
	if (size) { mkdir("sdmc:/3ds", 0777); SAVE_MKDIR(); }
	return saveio_write(path, data, size);
}
// WORKERS_CORE2 (Makefile, on by default; never run on a New 3DS): the save writer and the page loader go to the New 3DS's second application core; everywhere else, and when that core is refused, they stay on
// the default core as before. Their hand-overs to the main thread then need a memory barrier, and data the GPU reads must leave the worker core's own cache (ARM11 cache maintenance is per core).
static bool pgOnCore2 = false;
static Thread workerCreate(ThreadFunc f, size_t stack, int prio, bool *onCore2) {
	if (onCore2) *onCore2 = false;
#ifdef WORKERS_CORE2
	bool isNew = false; APT_CheckNew3DS(&isNew);
	if (isNew) { Thread t = threadCreate(f, nullptr, stack, prio, 2, false); if (t) { if (onCore2) *onCore2 = true; return t; } }
#endif
	return threadCreate(f, nullptr, stack, prio, -2, false);
}
static void saveWorker(void *) { // runs until the process ends (the queue is drained before exit)
	for (;;) {
		LightEvent_Wait(&g_svWake);
		for (;;) {
			SaveJob j; LightLock_Lock(&g_svLock);
			if (g_svQ.empty()) { g_svInflight = false; LightLock_Unlock(&g_svLock); break; }
			j = std::move(g_svQ.front()); g_svQ.erase(g_svQ.begin()); g_svInflight = true; LightLock_Unlock(&g_svLock);
			bool ok = saveWriteSync(j.slot, j.data.data(), j.data.size());
			if (!ok) { LightLock_Lock(&g_svLock); g_svFailed.push_back(j.slot); LightLock_Unlock(&g_svLock); }
		}
	}
}
static void saveInit() {
	if (g_svInit) return; g_svInit = true;
	LightLock_Init(&g_svLock); LightEvent_Init(&g_svWake, RESET_ONESHOT);
	s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	g_svThread = workerCreate(saveWorker, 32 * 1024, prio + 1 > 0x3F ? 0x3F : prio + 1, nullptr); // below the game thread; null = fall back to synchronous writes
}
void plat_save_drain() {
	if (!g_svInit || !g_svThread) return;
	for (;;) { LightLock_Lock(&g_svLock); bool idle = g_svQ.empty() && !g_svInflight; LightLock_Unlock(&g_svLock); if (idle) return; svcSleepThread(1000000); }
}
bool plat_save_write_async(int slot, const void *data, size_t size) {
	saveInit();
	if (!g_svThread || !size) { // no thread (or a delete): synchronous, the failure is still reported through plat_save_take_failed
		bool ok = saveWriteSync(slot, data, size); if (!ok && size) { LightLock_Lock(&g_svLock); g_svFailed.push_back(slot); LightLock_Unlock(&g_svLock); } return true;
	}
	std::vector<uint8_t> copy((const uint8_t *)data, (const uint8_t *)data + size);
	LightLock_Lock(&g_svLock);
	bool replaced = false;
	for (SaveJob &j : g_svQ) if (j.slot == slot) { j.data = std::move(copy); replaced = true; break; }
	if (!replaced) g_svQ.push_back(SaveJob{slot, std::move(copy)});
	g_svInflight = true; // set under the lock before the worker wakes, so plat_save_drain never sees an idle gap
	LightLock_Unlock(&g_svLock);
	LightEvent_Signal(&g_svWake);
	return true;
}
int plat_save_take_failed() {
	if (!g_svInit) return -1;
	LightLock_Lock(&g_svLock); int s = -1; if (!g_svFailed.empty()) { s = g_svFailed.front(); g_svFailed.erase(g_svFailed.begin()); } LightLock_Unlock(&g_svLock); return s;
}
uint8_t *plat_save_read(int slot, size_t *size) { // saveio.h: recovers an interrupted write first; nullptr = no (readable) save
	plat_save_drain(); char path[96]; savePath(slot, path, sizeof path);
	*size = 0; return saveio_read(path, size);
}
bool plat_save_write(int slot, const void *data, size_t size) { // false = the write failed and the previous save is still in place (the game shows FileErrorOverlay)
	plat_save_drain(); return saveWriteSync(slot, data, size);
}
bool plat_save_open() { mkdir("sdmc:/3ds", 0777); SAVE_MKDIR(); DIR *d = opendir(SAVE_DIR); if (!d) return false; closedir(d); return true; }
bool plat_save_exists(int slot) { plat_save_drain(); char path[96]; savePath(slot, path, sizeof path); saveio_heal(path); return saveio_exists(path); }
bool plat_save_quarantine(int slot) { plat_save_drain(); char path[96]; savePath(slot, path, sizeof path); return saveio_quarantine(path); }


static inline u32 toC2D(uint32_t rgba) { return C2D_Color32(rgba >> 24, rgba >> 16, rgba >> 8, rgba); }

void plat_draw_rot(int page, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy, float scx, float scy, float rot, uint32_t tint);
// Screen-edge snapping (the "vertical line" fix): at 1.25x a quad edge lands on k + 0.5 whenever the game x is 2 (mod 4), i.e. exactly on a pixel centre. Two abutting quads that
// compute that shared edge differently (x0*s + (x1-x0)*s vs x'*s, 1 ulp apart) then leave the pixel to neither (a 1px hairline) or both (a double-blended column). Rounding both edges to
// whole screen pixels gives bit-identical shared edges. Pixel coverage of the point-sampled quads is unchanged except on those ties. Extents keep their sign (a negative extent is a mirror) and are at least 1px.
static inline void snapEdges(float &p, float &len) {
	float a = floorf(p + 0.5f), b = floorf(p + len + 0.5f);
	if (b == a) b = a + (len < 0.f ? -1.f : 1.f);
	p = a; len = b - a;
}
// not while the zoom is on (subpixel zoom motion) nor for a rotated quad
static inline void snapRect(float &x, float &y, float &w, float &h) { if (!plat_zoomOn) { snapEdges(x, w); snapEdges(y, h); } }
#ifdef CELESTE_DEBUG
int g_dbgQuads = 0, g_dbgPageSw = 0, g_dbgTinted = 0; static int dbgLastPage = -1; static long g_fastGlyphs = 0; // per-frame counters (profiling builds)
#define DBG_QUAD(page, tinted) do { g_dbgQuads++; if ((page) != dbgLastPage) { g_dbgPageSw++; dbgLastPage = (page); } if (tinted) g_dbgTinted++; } while (0)
double plat_prof_us() { return (double)svcGetSystemTick() * 1e6 / SYSCLOCK_ARM11; }
#else
#define DBG_QUAD(page, tinted) ((void)0)
#endif
static inline float texInv(u16 n) { return n == 1024 ? 1.0f / 1024.0f : n == 512 ? 1.0f / 512.0f : n == 256 ? 1.0f / 256.0f : 1.0f / (float)n; } // power-of-two sizes are exact
void plat_draw(int page, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy,
               float scx, float scy, uint32_t tint) {
	if (!pageOk(page, sx, sy) || scx == 0 || scy == 0) return;
	// a vertically mirrored image draws through the negative-extent path of plat_draw_rot: swapping the V coordinates stretched a single row of the sheet on the GPU (the "glitched" decal rectangles)
	if (scy < 0) { plat_draw_rot(page, sx, sy, sw, sh, x, y, ox, oy, scx, scy, 0.f, tint); return; }
	DBG_QUAD(page, tint || plat_alpha < 1.0f);
	C3D_Tex *t = &pages[page];
	// destination rect with positive size; a mirrored sprite (negative scale) swaps its texture coordinates instead
	ZOOM_XY(x, y); { float z = ZOOM_S(); scx *= z; scy *= z; }
	float x0 = x - ox * scx, x1 = x + (sw - ox) * scx, y0 = y - oy * scy, y1 = y + (sh - oy) * scy;
	const float iw = texInv(t->width), ih = texInv(t->height); // atlas pages are 1024 wide: a multiply, not 4 VFP11 divides per quad
	float u0 = sx * iw, u1 = (sx + sw) * iw;
	float v0 = 1.0f - sy * ih, v1 = 1.0f - (sy + sh) * ih;
	if (x1 < x0) { float a = x0; x0 = x1; x1 = a; a = u0; u0 = u1; u1 = a; }
	if (y1 < y0) { float a = y0; y0 = y1; y1 = a; a = v0; v0 = v1; v1 = a; }
	Tex3DS_SubTexture st;
	st.width = sw; st.height = sh; st.left = u0; st.right = u1; st.top = v0; st.bottom = v1;
	C2D_Image img = {t, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x0 * curScale; p.pos.y = curVY + y0 * curScale;
	p.pos.w = (x1 - x0) * curScale; p.pos.h = (y1 - y0) * curScale;
	if (wipeFit && curScale == 1.0f) { float fy = y0, fh = y1 - y0; fitY(fy, fh); p.pos.y = curVY + fy; p.pos.h = fh; }
	snapRect(p.pos.x, p.pos.y, p.pos.w, p.pos.h);
	if (offScreen(p.pos.x, p.pos.y, p.pos.w, p.pos.h)) return;
	p.center.x = 0; p.center.y = 0;
	p.depth = 0; p.angle = 0;
	if (tint) {
		C2D_ImageTint it; C2D_PlainImageTint(&it, toC2D(tint), 1.0f);
		C2D_DrawImage(img, &p, &it);
	} else if (plat_alpha < 1.0f) {
		C2D_ImageTint it; C2D_AlphaImageTint(&it, plat_alpha);
		C2D_DrawImage(img, &p, &it);
	} else C2D_DrawImage(img, &p, nullptr);
}

// The normal alpha blend: the screen keeps a straight result, a render target a PREMULTIPLIED one (alpha = a + dst.a * (1 - a))
static inline void blendNormal() {
	if (rtCur >= 0) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
	else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}
float plat_alpha = 1.0f;
void plat_blend_mode(int mode) {
	C2D_Flush();
	if (mode == PB_SUB) C3D_AlphaBlend(GPU_BLEND_REVERSE_SUBTRACT, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
	else if (mode == PB_GAIN2) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_COLOR, GPU_SRC_COLOR, GPU_ZERO, GPU_ONE);
	else if (mode == PB_ADD) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
	else blendNormal();
}
void plat_additive(bool on) {
	C2D_Flush();
	if (on) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
	else blendNormal();
}
void plat_draw_rot(int page, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy,
                   float scx, float scy, float rot, uint32_t tint) {
	if (!pageOk(page, sx, sy) || scx == 0 || scy == 0) return;
	DBG_QUAD(page, tint || plat_alpha < 1.0f);
	C3D_Tex *t = &pages[page];
	// pivot stays at (x, y); the image anchors so its (ox, oy) texel sits there. citro2d rotates the
	// pos rect around `center`, given in the scaled draw space relative to the rect's top-left.
	ZOOM_XY(x, y); { float z = ZOOM_S(); scx *= z; scy *= z; }
	float x0 = x - ox * scx, y0 = y - oy * scy;
	const float iw = texInv(t->width), ih = texInv(t->height); // as plat_draw: texture sizes are powers of two, the products equal the quotients
	float u0 = sx * iw, u1 = (sx + sw) * iw;
	float v0 = 1.0f - sy * ih, v1 = 1.0f - (sy + sh) * ih;
	Tex3DS_SubTexture st;
	st.width = sw; st.height = sh; st.left = u0; st.right = u1; st.top = v0; st.bottom = v1;
	C2D_Image img = {t, &st};
	C2D_DrawParams p;
	p.pos.w = sw * scx * curScale; p.pos.h = sh * scy * curScale;
	p.center.x = ox * scx * curScale; p.center.y = oy * scy * curScale;
	// citro2d: pos is where the CENTER point lands (C2D_DrawImageAtRotated passes pos = the image centre, center = w/2,h/2), so the top-left is pos - center. Passing the
	// already offset top-left (x0, y0) subtracted the origin twice for any rot != 0 draw with a non-zero origin (the postcard drawn up-left of its text). The pivot is (x, y).
	if (rot != 0.f) { p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; }
	else { p.pos.x = curVX + x0 * curScale; p.pos.y = curVY + y0 * curScale; snapRect(p.pos.x, p.pos.y, p.pos.w, p.pos.h); p.center.x = p.center.y = 0.f;
		if (p.pos.w < 0.f) p.pos.x += p.pos.w; if (p.pos.h < 0.f) p.pos.y += p.pos.h; } // citro2d lays a negative extent out from pos in the positive direction (mirrored texels): pos must be the rect's top-left // (x0, y0) is already the top-left: the centre would subtract the origin a second time (the vertically flipped decals, e.g. snow caps, sat oy px too low)
	p.depth = 0; p.angle = rot;
	if (tint) {
		C2D_ImageTint it; C2D_PlainImageTint(&it, toC2D(tint), 1.0f);
		C2D_DrawImage(img, &p, &it);
	} else if (plat_alpha < 1.0f) {
		C2D_ImageTint it; C2D_AlphaImageTint(&it, plat_alpha);
		C2D_DrawImage(img, &p, &it);
	} else C2D_DrawImage(img, &p, nullptr);
}

// Glyphs are by far the most numerous 2D primitive in menus (a text-heavy page can
// issue thousands of draws per frame). C2D_DrawImage revalidates its state and computes
// a quad for every one of them, even though a text run shares one texture, one mode and
// one transform. Fast path: append the same four vertices / six indices straight into
// citro2d's own frame buffers when its cached state already matches. Any state change
// (texture switch, tint mode, rotation or a full buffer) falls back to C2D_DrawImage,
// which updates citro2d's state and keeps flush ordering intact.
//
// The layout mirrors citro2d 1.7.0 source/internal.h. It is checked against the live
// context before every fast append, so a different libcitro2d falls back safely.
namespace glyphfast {
struct Vertex { float pos[3]; float texcoord[2]; float ptcoord[2]; u32 color; };
struct Context {
	DVLB_s *shader;
	shaderProgram_s program;
	C3D_AttrInfo attrInfo;
	C3D_BufInfo bufInfo;
	C3D_ProcTex ptBlend;
	C3D_ProcTex ptCircle;
	C3D_ProcTexLut ptBlendLut;
	C3D_ProcTexLut ptCircleLut;
	u32 sceneW, sceneH;
	Vertex *vtxBuf;
	u16 *idxBuf;
	size_t vtxBufSize, vtxBufPos, idxBufSize, idxBufPos, idxBufLastPos;
	u32 flags;
	C3D_Mtx projMtx, mdlvMtx;
	C3D_Tex *curTex;
	u32 fadeClr;
};
extern "C" Context __C2Di_Context;
enum {
	Active = 1u << 0, DirtyAny = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5),
	ModeShift = 8, ModeMask = 0xfu << ModeShift, ModeImageSolid = 3u << ModeShift,
	TintShift = 16, TintMask = 0xfu << TintShift,
};
// C2D_Init(8192) sizes (see main): 4 vertices and 6 indices per object.
constexpr size_t VTX_CAP = 4u * 8192u, IDX_CAP = 6u * 8192u;
inline bool append(C3D_Tex *tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1, u32 color) {
	Context &c = __C2Di_Context;
	if (!(c.flags & Active) || c.vtxBufSize != VTX_CAP || c.idxBufSize != IDX_CAP || !c.shader || !c.vtxBuf || !c.idxBuf) return false;
	const u32 mode = (c.flags & TintMask) >> (TintShift - ModeShift);
	if (mode != ModeImageSolid || (c.flags & ModeMask) != mode || (c.flags & DirtyAny) || c.curTex != tex) return false;
	if (c.idxBufSize - c.idxBufPos < 6 || c.vtxBufSize - c.vtxBufPos < 4) return false;
	const u16 base = (u16)c.vtxBufPos;
	Vertex *v = &c.vtxBuf[base];
	auto put = [&](Vertex &o, float px, float py, float pu, float pv) {
		o.pos[0] = px; o.pos[1] = py; o.pos[2] = 0.f;
		o.texcoord[0] = pu; o.texcoord[1] = pv;
		o.ptcoord[0] = 0.f; o.ptcoord[1] = 1.f; // C2D_PlainImageTint(color, 1.0f)
		o.color = color;
	};
	put(v[0], x, y, u0, v0); put(v[1], x + w, y, u1, v0);
	put(v[2], x, y + h, u0, v1); put(v[3], x + w, y + h, u1, v1);
	u16 *i = &c.idxBuf[c.idxBufPos];
	i[0] = base; i[1] = base + 2; i[2] = base + 1; i[3] = base + 1; i[4] = base + 2; i[5] = base + 3;
	c.vtxBufPos += 4; c.idxBufPos += 6;
	return true;
}
} // namespace glyphfast

void plat_glyph(int sx, int sy, int sw, int sh, float x, float y, float scx, float scy, float rot, uint32_t rgba) {
	if (!fontOk) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); scx *= z; scy *= z; }
	Tex3DS_SubTexture st;
	st.width = sw; st.height = sh;
	const float iw = texInv(fontTex.width), ih = texInv(fontTex.height);
	st.left = sx * iw; st.right = (sx + sw) * iw;
	st.top = 1.0f - sy * ih; st.bottom = 1.0f - (sy + sh) * ih;
	C2D_Image img = {&fontTex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = sw * scx * curScale; p.pos.h = sh * scy * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = rot;
	if (rot == 0.f && p.pos.w > 0.f && p.pos.h > 0.f &&
	    glyphfast::append(&fontTex, p.pos.x, p.pos.y, p.pos.w, p.pos.h, st.left, st.top, st.right, st.bottom, toC2D(rgba))) {
#ifdef CELESTE_DEBUG
		g_fastGlyphs++;
#endif
		return;
	}
	C2D_ImageTint it; C2D_PlainImageTint(&it, toC2D(rgba), 1.0f);
	C2D_DrawImage(img, &p, &it);
}

void plat_glyph_hi(int sx, int sy, int sw, int sh, float x, float y, float dw, float dh, uint32_t rgba, float rot) {
	if (!fontHiOk) return;
	ZOOM_XY(x, y); { float z = ZOOM_S(); dw *= z; dh *= z; }
	Tex3DS_SubTexture st;
	st.width = sw; st.height = sh;
	const float iw = texInv(fontHiTex.width), ih = texInv(fontHiTex.height);
	st.left = sx * iw; st.right = (sx + sw) * iw;
	st.top = 1.0f - sy * ih; st.bottom = 1.0f - (sy + sh) * ih;
	C2D_Image img = {&fontHiTex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = dw * curScale; p.pos.h = dh * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = rot;
	if (rot == 0.f && p.pos.w > 0.f && p.pos.h > 0.f &&
	    glyphfast::append(&fontHiTex, p.pos.x, p.pos.y, p.pos.w, p.pos.h, st.left, st.top, st.right, st.bottom, toC2D(rgba))) {
#ifdef CELESTE_DEBUG
		g_fastGlyphs++;
#endif
		return;
	}
	C2D_ImageTint it; C2D_PlainImageTint(&it, toC2D(rgba), 1.0f);
	C2D_DrawImage(img, &p, &it);
}
void plat_rect(float x, float y, float w, float h, uint32_t rgba) {
	u32 c = toC2D(rgba);
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	if (wipeFit && curScale == 1.0f) { fitY(y, h); float rx = curVX + x, ry = curVY + y, rw = w, rh = h; snapRect(rx, ry, rw, rh); if (offScreen(rx, ry, rw, rh)) return; C2D_DrawRectangle(rx, ry, 0, rw, rh, c, c, c, c); return; }
	float rx = curVX + x * curScale, ry = curVY + y * curScale, rw = w * curScale, rh = h * curScale; snapRect(rx, ry, rw, rh);
	if (offScreen(rx, ry, rw, rh)) return;
	C2D_DrawRectangle(rx, ry, 0, rw, rh, c, c, c, c);
}

// n rects of one opaque colour (platform.h): snapped exactly like plat_rect, then drawn as the union of the snapped screen pixels
int plat_rects(const float *xywh, int n, uint32_t rgba) {
	if (n < 2 || (rgba & 0xFFu) != 0xFFu || plat_zoomOn || wipeFit) { for (int i = 0; i < n; i++) plat_rect(xywh[i * 4], xywh[i * 4 + 1], xywh[i * 4 + 2], xywh[i * 4 + 3], rgba); return n; }
	static std::vector<IRect> in, out; in.clear();
	for (int i = 0; i < n; i++) {
		float rx = curVX + xywh[i * 4] * curScale, ry = curVY + xywh[i * 4 + 1] * curScale, rw = xywh[i * 4 + 2] * curScale, rh = xywh[i * 4 + 3] * curScale; snapEdges(rx, rw); snapEdges(ry, rh);
		if (rw <= 0.f || rh <= 0.f) { for (int k = 0; k < n; k++) plat_rect(xywh[k * 4], xywh[k * 4 + 1], xywh[k * 4 + 2], xywh[k * 4 + 3], rgba); return n; }
		in.push_back({(int)rx, (int)ry, (int)(rx + rw), (int)(ry + rh)});
	}
	u32 c = toC2D(rgba); rectUnion(in.data(), n, out);
	for (const IRect &q : out) C2D_DrawRectangle((float)q.l, (float)q.t, 0, (float)(q.r - q.l), (float)(q.b - q.t), c, c, c, c);
	return (int)out.size();
}

// ---------------------------------------------------------------- runtime loaded images (chapter complete screens)
static const int IMG_MAX = 96;
static C3D_Tex imgTex[IMG_MAX]; static bool imgUsed[IMG_MAX];
int plat_img_load(const char *name) {
	int i = 0; while (i < IMG_MAX && imgUsed[i]) i++;
	if (i == IMG_MAX) return -1;
	char path[128]; snprintf(path, sizeof path, "gfx/%s.t3x", name);
	FILE *f = openTexture(path); if (!f) return -1;
	Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &imgTex[i], nullptr, false);
	fclose(f);
	if (!t3x) return -1;
	Tex3DS_TextureFree(t3x);
	C3D_TexSetFilter(&imgTex[i], GPU_LINEAR, GPU_LINEAR);
	imgUsed[i] = true;
	return i;
}
void plat_img_free(int img) { if (img < 0 || img >= IMG_MAX || !imgUsed[img]) return; C3D_TexDelete(&imgTex[img]); imgUsed[img] = false; }
void plat_img_draw(int img, float sx, float sy, float sw, float sh, float x, float y, float dw, float dh, float alpha, bool flipX) {
	if (img < 0 || img >= IMG_MAX || !imgUsed[img] || sw <= 0 || sh <= 0 || alpha <= 0) return;
	C3D_Tex *t = &imgTex[img];
	Tex3DS_SubTexture st;
	st.width = (u16)sw; st.height = (u16)sh;
	st.left = sx / (float)t->width; st.right = (sx + sw) / (float)t->width;
	st.top = 1.0f - sy / (float)t->height; st.bottom = 1.0f - (sy + sh) / (float)t->height;
	if (flipX) std::swap(st.left, st.right);
	C2D_Image im = {t, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = dw * curScale; p.pos.h = dh * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	if (alpha < 1.0f) { C2D_ImageTint it; C2D_AlphaImageTint(&it, alpha); C2D_DrawImage(im, &p, &it); }
	else C2D_DrawImage(im, &p, nullptr);
}

// ---------------------------------------------------------------- render targets (plat_rt_*)
// citro2d's C2D_SceneBegin on a texture target (not linked to a screen) uses a plain, untilted ortho projection, so 2D draws land upright in the texture.
static const int RT_MAX = 32;
struct RtSlot { C3D_Tex tex; C3D_RenderTarget *tgt = nullptr; int w = 0, h = 0; bool used = false, dying = false; float ox = 0.f, oy = 0.f; bool unit = false, spare = false, texGone = false; }; // spare: plat_rt_create_spare; texGone: its video memory was already given up
static bool rtInFrame = false; // between C3D_FrameBegin and C3D_FrameEnd: C3D_RenderTargetDelete panics (svcBreak) there, so plat_rt_free defers
static RtSlot rts[RT_MAX]; static int rtBase = -1; // rtBase: what plat_rt_set(-1) returns to (-1 = the screen)
static C3D_RenderTarget *topTarget = nullptr;
static C3D_RenderTarget *stereoRight = nullptr;
static int stereoCanvas = -1;
static float stereoDepth = 0;
static bool stereoDrawing = false, stereoBlocked = false, stereoHasDepth = false;
static unsigned sliderOnFrames = 0, sliderZeroFrames = 0, stereoDenied = 0, stereoDrawFrames = 0;
static bool drewRight = false;
static float readStereoDepth(bool allowed, bool resumed) {
	// Ignore brief zero readings, but honour a deliberate switch to 2D.
	static float last = 0.f;
	static unsigned zeros = 0;
	if (resumed || !allowed) { last = 0.f; zeros = 0; }
	const float raw = osGet3DSliderState();
	if (raw > 0.f) {
		++sliderOnFrames;
		if (!allowed) { ++stereoDenied; return 0.f; }
		zeros = 0;
		last = raw;
	} else {
		++sliderZeroFrames;
		if (++zeros >= 4) last = 0.f;
	}
	return last;
}
static unsigned stereoFailures = 0, stereoRecoveries = 0, stereoFallbackFrames = 0;
// 2D never reads or writes depth (depth2D), so the screens are cleared in colour only; the top target's depth buffer (the mountain) is cleared the first time a frame draws 3D straight to the screen
static bool topDepthClean = false;
static void screenClear(C3D_RenderTarget *t, C3D_ClearBits bits) { C2D_Flush(); C3D_FrameSplit(0); C3D_RenderTargetClear(t, bits, 0x000000FF, 0); } // black, opaque (C2D_TargetClear without the depth fill)
static int pow2up(int n) { int p = 8; while (p < n) p <<= 1; return p; }
// Battery for the bottom screen: mcu::HWC gives the charge in percent, ptm:u whether the charger is on. Read every 2 s (the MCU is a slow I2C device).
int plat_battery(bool *charging) {
	static bool init = false, ok = false, chg = false; static int pct = -1; static u64 last = 0;
	if (!init) { init = true; ok = R_SUCCEEDED(mcuHwcInit()); if (R_FAILED(ptmuInit())) {} }
	u64 now = svcGetSystemTick();
	if (ok && (pct < 0 || now - last > (u64)SYSCLOCK_ARM11 * 2)) {
		last = now; u8 lvl = 0; if (R_SUCCEEDED(MCUHWC_GetBatteryLevel(&lvl))) pct = lvl > 100 ? 100 : lvl;
		u8 c = 0; if (R_SUCCEEDED(PTMU_GetBatteryChargeState(&c))) chg = c != 0;
	}
	if (charging) *charging = chg;
	return ok ? pct : -1;
}
// A render target did not fit: give up the spare one's video memory (its texture at once; the target object goes after the frame, when citro3d allows it). The GPU is not
// using it: the only pass that draws with it is the bottom screen's, which comes after the frame's other allocations, and C3D_FrameBegin has waited for the previous frame.
static bool rtDropSpare() {
	for (int i = 0; i < RT_MAX; i++) if (rts[i].used && rts[i].spare && !rts[i].dying) {
		if (rtInFrame) { C3D_TexDelete(&rts[i].tex); rts[i].texGone = true; rts[i].dying = true; }
		else plat_rt_free(i);
		return true;
	}
	return false;
}
static bool rtTexInit(C3D_Tex *t, int w, int h) {
	if (C3D_TexInitVRAM(t, (u16)pow2up(w), (u16)pow2up(h), GPU_RGBA8)) return true;
	if (rtDropSpare() && C3D_TexInitVRAM(t, (u16)pow2up(w), (u16)pow2up(h), GPU_RGBA8)) return true;
	if (stereoRight) stereoBlocked = true; // give the space back before the next frame
	return false;
}
int plat_rt_create(int w, int h) {
	int i = 0; while (i < RT_MAX && rts[i].used) i++;
	if (i == RT_MAX || w <= 0 || h <= 0 || w > 1024 || h > 1024) return -1;
	RtSlot &r = rts[i];
	if (!rtTexInit(&r.tex, w, h)) return -1;
	C3D_TexSetFilter(&r.tex, GPU_LINEAR, GPU_LINEAR);
	C3D_TexSetWrap(&r.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	r.tgt = C3D_RenderTargetCreateFromTex(&r.tex, GPU_TEXFACE_2D, 0, (u32)-1);
	if (!r.tgt) { C3D_TexDelete(&r.tex); return -1; }
	r.w = w; r.h = h; r.used = true; r.ox = r.oy = 0.f; r.unit = false; r.spare = false; r.texGone = false;
	return i;
}
// The static vertex buffer paths: citro2d's projection of the target being drawn (with the Stretch / Crop view on the screen), and its state for textured quads
[[maybe_unused]] static void screenMtx(C3D_Mtx &m) {
	if (rtCur >= 0) { Mtx_Ortho(&m, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true); return; } // as plat_tris
	Mtx_OrthoTilt(&m, 0.0f, 400.0f, 240.0f, 0.0f, 1.0f, -1.0f, true);
	if (fitMode == 1) { Mtx_Scale(&m, 1.0f, 240.0f / 225.0f, 1.0f); Mtx_Translate(&m, 0.0f, -VY, 0.0f, true); } // applyFitView
	else if (fitMode == 3) { const float k = 240.0f / 225.0f; Mtx_Translate(&m, 200.0f, 0.0f, 0.0f, true); Mtx_Scale(&m, k, k, 1.0f); Mtx_Translate(&m, -200.0f, -VY, 0.0f, true); }
}
[[maybe_unused]] static void staticQuadState(C3D_Tex *t) {
	C3D_CullFace(GPU_CULL_NONE); depth2D(); blendNormal();
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e = C3D_GetTexEnv(0); C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0); C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
	C3D_TexBind(0, t);
}
// ---- Tile chunks from static vertex buffers (plat_tiles_*, -DTILE_VBO). Not verified on a console.
#ifdef TILE_VBO
#include "tile_shbin.h"
struct TileVtx { s16 x, y, u, v; };
static const int TILE_CHUNKS = 48, TILE_QUADS = 256, TILE_RANGES = 8;
struct TileChunkBuf { TileVtx *v = nullptr; int n = 0, ranges = 0; u16 page[TILE_RANGES]; u16 first[TILE_RANGES], count[TILE_RANGES]; bool used = false, dying = false; };
static TileChunkBuf tileBuf[TILE_CHUNKS];
static DVLB_s *tileDvlb = nullptr; static shaderProgram_s tileProg; static int tileUMvp, tileUXf, tileUUv, tileUCol; static C3D_AttrInfo tileAttr;
static void tilesReap() { for (TileChunkBuf &c : tileBuf) if (c.dying) { linearFree(c.v); c = TileChunkBuf(); } } // right after C3D_FrameBegin: the GPU has finished the frame that drew them
int plat_tiles_create(const PTileQuad *q, int n) {
	if (n <= 0 || n > TILE_QUADS || linearSpaceFree() < (1u << 20)) return -1;
	int h = 0; while (h < TILE_CHUNKS && tileBuf[h].used) h++;
	if (h == TILE_CHUNKS) return -1;
	TileChunkBuf &c = tileBuf[h]; c = TileChunkBuf();
	c.v = (TileVtx *)linearAlloc((size_t)n * 6 * sizeof(TileVtx)); if (!c.v) return -1;
	static bool done[TILE_QUADS]; memset(done, 0, sizeof done);
	int nv = 0;
	for (int i = 0; i < n; i++) { // one draw range per atlas page; the tiles of a layer do not overlap, so their order does not matter
		if (done[i]) continue;
		if (c.ranges == TILE_RANGES) { linearFree(c.v); c = TileChunkBuf(); return -1; }
		const u16 page = q[i].page; c.page[c.ranges] = page; c.first[c.ranges] = (u16)nv;
		for (int k = i; k < n; k++) {
			if (done[k] || q[k].page != page) continue;
			done[k] = true; const PTileQuad &t = q[k];
			const TileVtx tl = {t.x, t.y, (s16)t.u, (s16)t.v}, tr = {(s16)(t.x + 8), t.y, (s16)(t.u + 8), (s16)t.v}, bl = {t.x, (s16)(t.y + 8), (s16)t.u, (s16)(t.v + 8)}, br = {(s16)(t.x + 8), (s16)(t.y + 8), (s16)(t.u + 8), (s16)(t.v + 8)};
			c.v[nv++] = tl; c.v[nv++] = bl; c.v[nv++] = tr; c.v[nv++] = tr; c.v[nv++] = bl; c.v[nv++] = br;
		}
		c.count[c.ranges] = (u16)(nv - c.first[c.ranges]); c.ranges++;
	}
	c.n = nv; c.used = true;
	GSPGPU_FlushDataCache(c.v, (size_t)nv * sizeof(TileVtx));
	return h;
}
bool plat_tiles_ready(int h) {
	if (h < 0 || h >= TILE_CHUNKS || !tileBuf[h].used || tileBuf[h].dying || plat_zoomOn || (wipeFit && curScale == 1.0f)) return false;
	for (int i = 0; i < tileBuf[h].ranges; i++) if (!pageOk(tileBuf[h].page[i], 0, 0)) return false;
	return true;
}
bool plat_tiles_draw(int h, float x, float y) {
	if (!plat_tiles_ready(h)) return false;
	if (!tileDvlb) {
		tileDvlb = DVLB_ParseFile((u32 *)tile_shbin, tile_shbin_size); if (!tileDvlb) return false;
		shaderProgramInit(&tileProg); shaderProgramSetVsh(&tileProg, &tileDvlb->DVLE[0]);
		tileUMvp = shaderInstanceGetUniformLocation(tileProg.vertexShader, "mvp"); tileUXf = shaderInstanceGetUniformLocation(tileProg.vertexShader, "xf");
		tileUUv = shaderInstanceGetUniformLocation(tileProg.vertexShader, "uvs"); tileUCol = shaderInstanceGetUniformLocation(tileProg.vertexShader, "col");
		AttrInfo_Init(&tileAttr); AttrInfo_AddLoader(&tileAttr, 0, GPU_SHORT, 4);
	}
	C2D_Flush();
	C3D_Mtx m;
	if (rtCur >= 0) Mtx_Ortho(&m, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true); // as plat_tris
	else {
		Mtx_OrthoTilt(&m, 0.0f, 400.0f, 240.0f, 0.0f, 1.0f, -1.0f, true);
		if (fitMode == 1) { Mtx_Scale(&m, 1.0f, 240.0f / 225.0f, 1.0f); Mtx_Translate(&m, 0.0f, -VY, 0.0f, true); } // applyFitView
		else if (fitMode == 3) { const float k = 240.0f / 225.0f; Mtx_Translate(&m, 200.0f, 0.0f, 0.0f, true); Mtx_Scale(&m, k, k, 1.0f); Mtx_Translate(&m, -200.0f, -VY, 0.0f, true); }
	}
	C3D_BindProgram(&tileProg); C3D_SetAttrInfo(&tileAttr);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, tileUMvp, &m);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, tileUXf, curScale, curScale, curVX + x * curScale, curVY + y * curScale);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, tileUCol, 1.f, 1.f, 1.f, plat_alpha < 1.0f ? (float)(u32)(plat_alpha * 255.0f) / 255.0f : 1.f);
	C3D_CullFace(GPU_CULL_NONE); depth2D(); blendNormal();
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e = C3D_GetTexEnv(0); C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0); C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
	const TileChunkBuf &c = tileBuf[h];
	C3D_BufInfo *bi = C3D_GetBufInfo(); BufInfo_Init(bi); BufInfo_Add(bi, c.v, sizeof(TileVtx), 1, 0x0);
	for (int i = 0; i < c.ranges; i++) {
		C3D_Tex *t = &pages[c.page[i]];
		C3D_FVUnifSet(GPU_VERTEX_SHADER, tileUUv, 1.0f / (float)t->width, -1.0f / (float)t->height, 0.f, 1.f);
		C3D_TexBind(0, t);
		C3D_DrawArrays(GPU_TRIANGLES, c.first[i], c.count[i]);
	}
	C2D_Prepare(); depth2D(); blendNormal();
	return true;
}
void plat_tiles_free(int h) { if (h >= 0 && h < TILE_CHUNKS && tileBuf[h].used) tileBuf[h].dying = true; }
#else
int plat_tiles_create(const PTileQuad *, int) { return -1; }
bool plat_tiles_ready(int) { return false; }
bool plat_tiles_draw(int, float, float) { return false; }
void plat_tiles_free(int) {}
static inline void tilesReap() {}
#endif
// ---- Sprite quads from static vertex buffers (plat_squads_*, -DSPINNER_VBO). Not verified on a console.
#ifdef SPINNER_VBO
#include "squad_shbin.h"
struct SqVtx { s16 x, y, u, v; u8 snap, black, pad0, pad1; };
static const int SQ_CAP[4] = {800, 2400, 600, 800}; // quads per stream: about 200 spinners, 330 KB
static SqVtx *sqBuf = nullptr; static int sqCount[4] = {0, 0, 0, 0}; static int sqGen = 1; static bool sqDrop = false, sqRelease = false;
static DVLB_s *sqDvlb = nullptr; static shaderProgram_s sqProg; static int sqUMvp, sqUXf, sqUUv, sqUCol; static C3D_AttrInfo sqAttr;
static int sqBase(int s) { int b = 0; for (int i = 0; i < s; i++) b += SQ_CAP[i] * 6; return b; }
static void sqReap() { // right after C3D_FrameBegin: the GPU has finished the frame that drew from the buffer
	if (!sqDrop) return;
	if (sqRelease && sqBuf) { linearFree(sqBuf); sqBuf = nullptr; }
	sqDrop = sqRelease = false; memset(sqCount, 0, sizeof sqCount); sqGen++;
}
void plat_squads_reset(bool release) { if (sqBuf) { sqDrop = true; sqRelease = sqRelease || release; } }
int plat_squads_generation() { return sqGen; }
int plat_squads_add(int s, const PSQuad *q, int n) {
	if (s < 0 || s > 3 || n < 0 || sqDrop) return -1;
	if (!sqBuf) { if (linearSpaceFree() < (3u << 19)) return -1; sqBuf = (SqVtx *)linearAlloc((size_t)(sqBase(3) + SQ_CAP[3] * 6) * sizeof(SqVtx)); if (!sqBuf) return -1; }
	if (sqCount[s] + n > SQ_CAP[s]) { sqDrop = true; return -1; }
	const int at = sqCount[s]; SqVtx *o = sqBuf + sqBase(s) + at * 6;
	for (int i = 0; i < n; i++) {
		const PSQuad &t = q[i];
		const int ox = 2 * t.ox, oy = 2 * t.oy, w = 2 * t.sw, h = 2 * t.sh;
		auto corner = [&](int cx, int cy, int u, int v) { // (cx, cy): the corner relative to the pivot, half units; quarter turns clockwise on the screen
			int rx = cx, ry = cy; if (t.rot == 1) { rx = -cy; ry = cx; } else if (t.rot == 2) { rx = -cx; ry = -cy; } else if (t.rot == 3) { rx = cy; ry = -cx; }
			const SqVtx p = {(s16)(t.x2 + rx), (s16)(t.y2 + ry), (s16)u, (s16)v, (u8)(t.rot == 0), (u8)(t.black ? 1 : 0), 0, 0}; return p; };
		const SqVtx tl = corner(-ox, -oy, t.sx, t.sy), tr = corner(w - ox, -oy, t.sx + t.sw, t.sy), bl = corner(-ox, h - oy, t.sx, t.sy + t.sh), br = corner(w - ox, h - oy, t.sx + t.sw, t.sy + t.sh);
		*o++ = tl; *o++ = bl; *o++ = tr; *o++ = tr; *o++ = bl; *o++ = br;
	}
	if (n) GSPGPU_FlushDataCache(sqBuf + sqBase(s) + at * 6, (size_t)n * 6 * sizeof(SqVtx));
	sqCount[s] += n;
	return at;
}
bool plat_squads_ready(int page) { return !sqDrop && !plat_zoomOn && !(wipeFit && curScale == 1.0f) && pageOk(page, 0, 0); }
void plat_squads_draw(int s, int page, int first, int count, float x, float y) {
	if (!sqBuf || count <= 0 || !plat_squads_ready(page)) return;
	if (!sqDvlb) {
		sqDvlb = DVLB_ParseFile((u32 *)squad_shbin, squad_shbin_size); if (!sqDvlb) return;
		shaderProgramInit(&sqProg); shaderProgramSetVsh(&sqProg, &sqDvlb->DVLE[0]);
		sqUMvp = shaderInstanceGetUniformLocation(sqProg.vertexShader, "mvp"); sqUXf = shaderInstanceGetUniformLocation(sqProg.vertexShader, "xf");
		sqUUv = shaderInstanceGetUniformLocation(sqProg.vertexShader, "uvs"); sqUCol = shaderInstanceGetUniformLocation(sqProg.vertexShader, "col");
		AttrInfo_Init(&sqAttr); AttrInfo_AddLoader(&sqAttr, 0, GPU_SHORT, 4); AttrInfo_AddLoader(&sqAttr, 1, GPU_UNSIGNED_BYTE, 4);
	}
	C2D_Flush();
	C3D_Mtx m; screenMtx(m);
	C3D_BindProgram(&sqProg); C3D_SetAttrInfo(&sqAttr);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, sqUMvp, &m);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, sqUXf, curScale * 0.5f, curScale * 0.5f, curVX + x * curScale, curVY + y * curScale);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, sqUCol, 1.f, 1.f, 1.f, plat_alpha < 1.0f ? (float)(u32)(plat_alpha * 255.0f) / 255.0f : 1.f);
	C3D_Tex *t = &pages[page];
	C3D_FVUnifSet(GPU_VERTEX_SHADER, sqUUv, 1.0f / (float)t->width, -1.0f / (float)t->height, 0.f, 1.f);
	staticQuadState(t);
	C3D_BufInfo *bi = C3D_GetBufInfo(); BufInfo_Init(bi); BufInfo_Add(bi, sqBuf + sqBase(s), sizeof(SqVtx), 2, 0x10);
#ifdef CELESTE_DEBUG
	{ static bool said = false; if (!said) { said = true; plat_log("spinner quads: drawing from the static buffer\n"); } }
#endif
	C3D_DrawArrays(GPU_TRIANGLES, first * 6, count * 6);
	C2D_Prepare(); depth2D(); blendNormal();
}
#else
int plat_squads_add(int, const PSQuad *, int) { return -1; }
int plat_squads_generation() { return 0; }
bool plat_squads_ready(int) { return false; }
void plat_squads_draw(int, int, int, int, float, float) {}
void plat_squads_reset(bool) {}
static inline void sqReap() {}
#endif
void plat_rt_point(int rt) { if (rt >= 0 && rt < RT_MAX && rts[rt].used) C3D_TexSetFilter(&rts[rt].tex, GPU_NEAREST, GPU_NEAREST); }
int plat_rt_create_spare(int w, int h) {
	if (vramSpaceFree() < (u32)(pow2up(w) * pow2up(h) * 4) + 1536 * 1024) return -1; // leave room for the effects
	// The optional lower-screen cache must never evict the right eye.
	const bool wasBlocked = stereoBlocked;
	int i = plat_rt_create(w, h);
	stereoBlocked = wasBlocked;
	if (i >= 0) { rts[i].spare = true; C3D_TexSetFilter(&rts[i].tex, GPU_NEAREST, GPU_NEAREST); }
	return i;
}
bool plat_rt_spare_alive(int rt) { return rt >= 0 && rt < RT_MAX && rts[rt].used && rts[rt].spare && !rts[rt].dying; }
int plat_rt_create3d(int w, int h) { // plat_rt_create plus a depth buffer for plat3d (the Overworld mountain drawn into a target, like MountainModel.buffer)
	int i = 0; while (i < RT_MAX && rts[i].used) i++;
	if (i == RT_MAX || w <= 0 || h <= 0 || w > 1024 || h > 1024) return -1;
	RtSlot &r = rts[i];
	if (!rtTexInit(&r.tex, w, h)) return -1;
	C3D_TexSetFilter(&r.tex, GPU_LINEAR, GPU_LINEAR);
	C3D_TexSetWrap(&r.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	r.tgt = C3D_RenderTargetCreateFromTex(&r.tex, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH24_STENCIL8);
	if (!r.tgt) { C3D_TexDelete(&r.tex); return -1; }
	r.w = w; r.h = h; r.used = true; r.ox = r.oy = 0.f; r.unit = false; r.spare = false; r.texGone = false;
	return i;
}
static void rtReallyFree(int rt) { C3D_RenderTargetDelete(rts[rt].tgt); if (!rts[rt].texGone) C3D_TexDelete(&rts[rt].tex); rts[rt].tgt = nullptr; rts[rt].used = false; rts[rt].dying = false; rts[rt].spare = false; rts[rt].texGone = false; }
void plat_rt_free(int rt) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || rts[rt].dying) return;
	if (rtBase == rt) rtBase = -1;
	if (rtCur == rt) plat_rt_set(-1);
	if (rtInFrame) { rts[rt].dying = true; return; } // the slot stays reserved until rtFlushFree (after C3D_FrameEnd)
	rtReallyFree(rt);
}
static void rtFlushFree() { for (int i = 0; i < RT_MAX; i++) if (rts[i].used && rts[i].dying) rtReallyFree(i); }
int plat_rt_height(int rt) { return (rt >= 0 && rt < RT_MAX && rts[rt].used) ? rts[rt].h : 0; }
void plat_rt_unit(int rt) { if (rt >= 0 && rt < RT_MAX && rts[rt].used) rts[rt].unit = true; }
void plat_rt_origin(int rt, float ox, float oy) { if (rt >= 0 && rt < RT_MAX && rts[rt].used) { rts[rt].ox = ox; rts[rt].oy = oy; if (rtCur == rt) { curVX = ox * curScale; curVY = oy * curScale; } } }
void plat_rt_base(int rt) { rtBase = (rt >= 0 && rt < RT_MAX && rts[rt].used) ? rt : -1; }
void plat_rt_set(int rt) {
	C2D_Flush();
	if (rt < 0) rt = rtBase;
	if (rt < 0 && stereoDrawing) rt = stereoCanvas; // nested passes return to the current plane
	if (rt >= 0 && rt < RT_MAX && rts[rt].used) {
		rtCur = rt; C2D_SceneBegin(rts[rt].tgt); C2D_ViewReset(); depth2D();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA); // premultiplied result: alpha = a + dst.a * (1 - a)
		curScale = rts[rt].unit ? 1.f : (float)rts[rt].w / (float)VIEW_W; curVX = rts[rt].ox * curScale; curVY = rts[rt].oy * curScale;
	} else {
		rtCur = -1; C2D_SceneBegin(topTarget); applyFitView(); depth2D();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
		curVX = VX; curVY = VY; curScale = SCALE;
	}
}
static void bottomRebind() {
	if (rtCur < 0 || !botTarget) return; // already on a screen target (the frame loop begins the bottom scene)
	rtCur = -1; C2D_SceneBegin(botTarget); C2D_ViewReset(); depth2D();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}
void plat_rt_clear(uint32_t rgba) {
	if (rtCur < 0) return;
	if (gxQ + 2 > GXQ_CLEAR_BUDGET) HS_COUNT_UP(hsClearQuad);
	if (gxQ + 2 <= GXQ_CLEAR_BUDGET) { gxQ += 2; HS_QUEUE(); gpuPrepare(); C2D_TargetClear(rts[rtCur].tgt, toC2D(rgba)); return; } // C2D_TargetClear = C3D_FrameSplit + a GX memory fill
	C2D_Flush(); C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO); // over the budget: the colour as a replace quad over the target's image area
	C2D_DrawRectSolid(0.f, 0.f, 0.f, (float)rts[rtCur].w, (float)rts[rtCur].h, toC2D(rgba));
	C2D_Flush(); blendNormal();
}
void plat_rt_draw(int rt, int blend, float alpha) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || alpha <= 0.f) return;
	C2D_Flush();
	RtSlot &r = rts[rt];
	if (blend == RT_BLEND_ADD) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
	else if (blend == RT_BLEND_MULT) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_SRC_COLOR, GPU_ZERO, GPU_ONE);
	Tex3DS_SubTexture st;
	st.width = (u16)r.w; st.height = (u16)r.h;
	st.left = 0.f; st.right = (float)r.w / (float)r.tex.width; st.top = 1.f; st.bottom = 1.f - (float)r.h / (float)r.tex.height; // the scene is drawn into the top r.h rows of the target: v counts from the bottom, like every texture
	C2D_Image im = {&r.tex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX; p.pos.y = curVY; p.pos.w = (float)VIEW_W * curScale; p.pos.h = (float)VIEW_H * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_ImageTint it; C2D_AlphaImageTint(&it, alpha);
	C2D_DrawImage(im, &p, &it);
	C2D_Flush();
	blendNormal();
}

// Batched sub-rect draws of a (premultiplied) target: one blend change around the whole batch, so citro2d keeps the quads in one draw.
void plat_rt_draw_sub_begin() { C2D_Flush(); C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA); }
void plat_rt_draw_sub_end() { C2D_Flush(); blendNormal(); }
void plat_rt_draw_sub(int rt, int sx, int sy, int sw, int sh, float x, float y) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || rtCur == rt) return;
	RtSlot &r = rts[rt];
	ZOOM_XY(x, y); float z = ZOOM_S();
	Tex3DS_SubTexture st;
	st.width = (u16)sw; st.height = (u16)sh;
	st.left = (float)sx / (float)r.tex.width; st.right = (float)(sx + sw) / (float)r.tex.width;
	st.top = 1.f - (float)sy / (float)r.tex.height; st.bottom = 1.f - (float)(sy + sh) / (float)r.tex.height;
	C2D_Image im = {&r.tex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = (float)sw * z * curScale; p.pos.h = (float)sh * z * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_DrawImage(im, &p, nullptr);
}
// Farewell's LightningRenderer: one source rect (target pixels) drawn at game position (x, y) with the size (sw, sh) game units, premultiplied source-over like the XNA target.
void plat_rt_draw_rect(int rt, float sx, float sy, float sw, float sh, float x, float y) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || sw <= 0.f || sh <= 0.f) return;
	RtSlot &r = rts[rt];
	Tex3DS_SubTexture st;
	st.width = (u16)sw; st.height = (u16)sh;
	st.left = sx / (float)r.tex.width; st.right = (sx + sw) / (float)r.tex.width; st.top = 1.f - sy / (float)r.tex.height; st.bottom = 1.f - (sy + sh) / (float)r.tex.height;
	C2D_Image im = {&r.tex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = sw * curScale; p.pos.h = sh * curScale;
	if (wipeFit && curScale == 1.0f) { float fy = y, fh = sh; fitY(fy, fh); p.pos.y = curVY + fy; p.pos.h = fh; }
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	plat_rt_draw_sub_begin();
	C2D_DrawImage(im, &p, nullptr);
	plat_rt_draw_sub_end();
}

// The whole target (w x h texels) into the game-space rect (x, y, w, h) of the current target (zoom applies on the screen). OVER: premultiplied source-over, nearest (the
// gameplay buffer); DARKEN: dst.rgb = dst.rgb - src.rgb, alpha kept, linear (GFX.DestinationTransparencySubtract).
void plat_rt_blit(int rt, int mode, float x, float y, float w, float h, float alpha, bool flipX) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || rtCur == rt) return;
	C2D_Flush();
	RtSlot &r = rts[rt];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	if (mode == RT_BLIT_DARKEN) C3D_AlphaBlend(GPU_BLEND_REVERSE_SUBTRACT, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
	else if (mode == RT_BLIT_MASKRGB) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ZERO, GPU_ONE);
	else if (mode == RT_BLIT_ADDMASK) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_ZERO, GPU_ONE);
	else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
	GPU_TEXTURE_FILTER_PARAM f = mode == RT_BLIT_OVER ? GPU_NEAREST : GPU_LINEAR; // OVERLIN: the OVER blend (the last branch above), linear
	C3D_TexSetFilter(&r.tex, f, f);
	Tex3DS_SubTexture st;
	st.width = (u16)r.w; st.height = (u16)r.h;
	st.left = 0.f; st.right = (float)r.w / (float)r.tex.width; st.top = 1.f; st.bottom = 1.f - (float)r.h / (float)r.tex.height;
	if (flipX) std::swap(st.left, st.right); // mirrored texture coordinates, same destination rect (SpriteEffects.FlipHorizontally)
	C2D_Image im = {&r.tex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = w * curScale; p.pos.h = h * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	if (alpha < 1.f) {
		C2D_ImageTint it; u32 c = C2D_Color32f(alpha, alpha, alpha, alpha);
		C2D_SetImageTint(&it, C2D_TopLeft, c, 0.f); C2D_SetImageTint(&it, C2D_TopRight, c, 0.f); C2D_SetImageTint(&it, C2D_BotLeft, c, 0.f); C2D_SetImageTint(&it, C2D_BotRight, c, 0.f);
		C2D_SetTintMode(C2D_TintMult); C2D_DrawImage(im, &p, &it); C2D_Flush(); C2D_SetTintMode(C2D_TintSolid);
	} else C2D_DrawImage(im, &p, nullptr);
	C2D_Flush();
	blendNormal();
}
// Manage linked outputs only outside C3D_FrameBegin/End. A 512x256 canvas is reused
// for all planes. Only its 400x240 image rectangle is sampled by the physical screens.
static void stereoRelease() {
	if (stereoRight) { C3D_RenderTargetDelete(stereoRight); stereoRight = nullptr; }
	if (stereoCanvas >= 0) { plat_rt_free(stereoCanvas); stereoCanvas = -1; }
	stereoDepth = 0.f;
}
static unsigned fallbackMountain = 0, fallbackGameplay = 0;
static void stereoPrepare(float slider, bool resumed) {
	static unsigned retry = 0, delay = 15;
	static bool recovering = false;
	static u32 lastFree = 0;
	if (!(slider > 0.f)) {
		stereoBlocked = recovering = false;
		retry = 0; delay = 15;
		stereoRelease();
		return;
	}
	const bool mountain = game_stereo_mountain();
	if (resumed || stereoHasDepth != mountain) {
		stereoRelease();
		stereoBlocked = false;
		retry = 0; delay = 15;
	}
	if (stereoBlocked) {
		stereoRelease();
		stereoBlocked = false;
		recovering = true;
		++stereoFailures;
		lastFree = vramSpaceFree();
		retry = delay;
		if (delay < 120) delay *= 2;
	}
	if (!stereoRight) {
		if (retry && vramSpaceFree() <= lastFree) {
			--retry; ++stereoFallbackFrames;
			return;
		}
		stereoHasDepth = mountain;
		stereoCanvas = mountain ? plat_rt_create3d(400, 240) : plat_rt_create(400, 240);
		if (mountain && stereoCanvas < 0 && rtDropSpare()) stereoCanvas = plat_rt_create3d(400, 240);
		if (stereoCanvas >= 0) {
			plat_rt_origin(stereoCanvas, VX / SCALE, VY / SCALE);
			stereoRight = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
			if (!stereoRight && rtDropSpare())
				stereoRight = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
		}
		if (!stereoRight) {
			stereoRelease(); stereoBlocked = true;
			++stereoFallbackFrames;
			return;
		}
		C3D_RenderTargetSetOutput(stereoRight, GFX_TOP, GFX_RIGHT, topTarget->transferFlags);
		if (recovering) ++stereoRecoveries;
		recovering = false;
		retry = 0;
	} else delay = 15;
	stereoDepth = fminf(slider, 1.f);
}
bool plat_stereo_begin() {
	if (!stereoRight) return false;
	stereoDrawing = true;
	plat_rt_set(stereoCanvas);
	plat_rt_clear(0);
	return true;
}
void plat_stereo_layer(StereoPlane plane, bool flip) {
	if (!stereoDrawing) return;
	drewRight = true;
	C2D_Flush();
	bool ui = curScale == 1.f;
	bool zoom = plat_zoomOn; plat_zoomOn = false; // zoom was already applied inside the plane
	rtCur = -1; curVX = curVY = 0.f; curScale = 1.f;
	for (int eye = 0; eye < 2; eye++) {
		C2D_SceneBegin(eye ? stereoRight : topTarget); applyFitView(); depth2D();
		StereoView v = stereoView(plane, stereoDepth, eye != 0);
		plat_rt_blit(stereoCanvas, RT_BLIT_OVER, v.x, 0.f, v.width, 240.f, 1.f, flip);
	}
	plat_zoomOn = zoom;
	stereoDrawing = plane != STEREO_WORLD;
	plat_rt_set(-1);
	if (stereoDrawing) { plat_rt_clear(0); if (ui) plat_ui(true); }
}

void plat_rt_blit_sub_tint(int rt, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float r, float g, float b) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || rtCur == rt || w <= 0.f || h <= 0.f) return;
	C2D_Flush();
	RtSlot &t = rts[rt];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	// dst.rgb -= src.rgb * tint: the tint is the GPU blend constant colour (a citro2d tint did not modulate render-target textures, see plat_rt_blur)
	C3D_AlphaBlend(GPU_BLEND_REVERSE_SUBTRACT, GPU_BLEND_ADD, GPU_CONSTANT_COLOR, GPU_ONE, GPU_ZERO, GPU_ONE);
	auto b8 = [](float v) { return (u32)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
	C3D_BlendingColor(b8(r) | b8(g) << 8 | b8(b) << 16 | 0xFF000000u);
	C3D_TexSetFilter(&t.tex, GPU_LINEAR, GPU_LINEAR);
	float tw = (float)t.tex.width, th = (float)t.tex.height;
	Tex3DS_SubTexture st; st.width = (u16)sw; st.height = (u16)sh;
	st.left = sx / tw; st.right = (sx + sw) / tw; st.top = 1.f - sy / th; st.bottom = 1.f - (sy + sh) / th;
	C2D_Image im = {&t.tex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = w * curScale; p.pos.h = h * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C3D_TexBind(0, &t.tex); // rebinding makes citro3d clear the texture cache: the target was drawn into since it was last sampled
	C2D_DrawImage(im, &p, nullptr);
	C2D_Flush();
	blendNormal();
}
void plat_rt_blit_flat(int rt, float x, float y, float w, float h, float r, float g, float b) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || rtCur == rt || w <= 0.f || h <= 0.f) return;
	C2D_Flush();
	RtSlot &t = rts[rt];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_COLOR, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA); // the colour is the blend constant, as in plat_rt_blit_sub_tint
	auto b8 = [](float v) { return (u32)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
	C3D_BlendingColor(b8(r) | b8(g) << 8 | b8(b) << 16 | 0xFF000000u);
	C3D_TexSetFilter(&t.tex, GPU_NEAREST, GPU_NEAREST);
	Tex3DS_SubTexture st; st.width = (u16)t.w; st.height = (u16)t.h;
	st.left = 0.f; st.right = (float)t.w / (float)t.tex.width; st.top = 1.f; st.bottom = 1.f - (float)t.h / (float)t.tex.height;
	C2D_Image im = {&t.tex, &st};
	C2D_DrawParams p;
	p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = w * curScale; p.pos.h = h * curScale;
	p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_DrawImage(im, &p, nullptr);
	C2D_Flush();
	blendNormal();
}
// GaussianBlur9, one direction (see platform.h): nine additive taps of the source, each shifted by k * step source texels and weighted, into the whole current target.
void plat_rt_blur_taps(int src, bool horizontal, int n, const float *off, const float *w) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src) return;
	C2D_Flush();
	RtSlot &s = rts[src], &d = rts[rtCur];
	// Each tap is weighted by the GPU blend constant colour (dst += src * w), not by a citro2d tint: C2D_TintMult did not modulate the texture here (the blur came out as flat white).
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_COLOR, GPU_ONE, GPU_CONSTANT_ALPHA, GPU_ONE);
	C3D_TexSetFilter(&s.tex, GPU_LINEAR, GPU_LINEAR);
	for (int k = 0; k < n; k++) {
		float tw = (float)s.tex.width, th = (float)s.tex.height;
		float dx = horizontal ? off[k] : 0.f, dy = horizontal ? 0.f : off[k];
		Tex3DS_SubTexture st; st.width = (u16)s.w; st.height = (u16)s.h;
		st.left = dx / tw; st.right = ((float)s.w + dx) / tw; st.top = 1.f - dy / th; st.bottom = 1.f - ((float)s.h + dy) / th;
		C2D_Image im = {&s.tex, &st};
		C2D_DrawParams p; p.pos.x = 0; p.pos.y = 0; p.pos.w = (float)d.w; p.pos.h = (float)d.h; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
		u32 w8 = (u32)(fminf(fmaxf(w[k], 0.f), 1.f) * 255.f + 0.5f);
		C3D_BlendingColor(w8 * 0x01010101u);
		C2D_DrawImage(im, &p, nullptr);
		C2D_Flush(); // the constant colour is per draw call: one batch per tap
	}
	blendNormal();
}
// Mirrors.fx on blends (see platform.h). Raw target texel coordinates: the C2D draw position is the texel position.
void plat_rt_clear_texels(int x, int y, int w, int h) {
	if (rtCur < 0 || w <= 0 || h <= 0) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ZERO, GPU_ZERO, GPU_ZERO); // dst = 0
	C2D_DrawRectSolid((float)x, (float)y, 0.f, (float)w, (float)h, 0xFFFFFFFFu);
	C2D_Flush(); blendNormal();
}
void plat_rt_mul_dsta(int src, int sx, int sy, int sw, int sh, int dx, int dy) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src || sw <= 0 || sh <= 0) return;
	C2D_Flush();
	RtSlot &r = rts[src];
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_ALPHA, GPU_ZERO, GPU_DST_ALPHA, GPU_ZERO); // dst = src * dst.a (rgb and alpha)
	C3D_TexSetFilter(&r.tex, GPU_NEAREST, GPU_NEAREST);
	Tex3DS_SubTexture st; st.width = (u16)sw; st.height = (u16)sh;
	st.left = (float)sx / (float)r.tex.width; st.right = (float)(sx + sw) / (float)r.tex.width;
	st.top = 1.f - (float)sy / (float)r.tex.height; st.bottom = 1.f - (float)(sy + sh) / (float)r.tex.height;
	C2D_Image im = {&r.tex, &st};
	C2D_DrawParams p; p.pos.x = (float)dx; p.pos.y = (float)dy; p.pos.w = (float)sw; p.pos.h = (float)sh; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_DrawImage(im, &p, nullptr);
	C2D_Flush(); blendNormal();
}
void plat_rt_mirror_tint() {
	if (rtCur < 0) return;
	C2D_Flush();
	// dst.rgb = c * dst + c * dst with c = (0.375, 0.375, 0.7): the quad colour is the first c, the blend constant the second; alpha kept
	const u32 c8r = 96, c8g = 96, c8b = 179;
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_COLOR, GPU_CONSTANT_COLOR, GPU_ZERO, GPU_ONE);
	C3D_BlendingColor(c8r | c8g << 8 | c8b << 16 | 0xFF000000u);
	C2D_DrawRectSolid(0.f, 0.f, 0.f, (float)rts[rtCur].w, (float)rts[rtCur].h, C2D_Color32(c8r, c8g, c8b, 255));
	C2D_Flush(); blendNormal();
}
// DustEdges.fx on blends (see platform.h)
static void rtDrawWhole(RtSlot &r, int dx, int dy) { // the whole source texels 1:1 at (dx, dy), nearest
	C3D_TexSetFilter(&r.tex, GPU_NEAREST, GPU_NEAREST);
	Tex3DS_SubTexture st; st.width = (u16)r.w; st.height = (u16)r.h;
	st.left = 0.f; st.right = (float)r.w / (float)r.tex.width; st.top = 1.f; st.bottom = 1.f - (float)r.h / (float)r.tex.height;
	C2D_Image im = {&r.tex, &st};
	C2D_DrawParams p; p.pos.x = (float)dx; p.pos.y = (float)dy; p.pos.w = (float)r.w; p.pos.h = (float)r.h; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_DrawImage(im, &p, nullptr);
}
void plat_rt_max_shift(int src, int dx, int dy) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_MAX, GPU_BLEND_MAX, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE);
	rtDrawWhole(rts[src], dx, dy);
	C2D_Flush(); blendNormal();
}
void plat_rt_copy_rgb(int src) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ZERO, GPU_ONE); // rgb = src, alpha kept
	rtDrawWhole(rts[src], 0, 0);
	C2D_Flush(); blendNormal();
}
void plat_rt_dust_rgb_zero() {
	if (rtCur < 0) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ZERO, GPU_ZERO, GPU_ONE);
	C2D_DrawRectSolid(0.f, 0.f, 0.f, (float)rts[rtCur].w, (float)rts[rtCur].h, 0xFFFFFFFFu);
	C2D_Flush(); blendNormal();
}
void plat_rt_dust_add(int src, float r, float g, float b, bool subtract, int alphaRef) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src) return;
	C2D_Flush();
	C3D_AlphaBlend(subtract ? GPU_BLEND_REVERSE_SUBTRACT : GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_COLOR, GPU_ONE, GPU_ZERO, GPU_ONE); // dst.rgb = dst +/- src.rgb * c, alpha kept
	auto b8 = [](float v) { return (u32)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
	C3D_BlendingColor(b8(r) | b8(g) << 8 | b8(b) << 16 | 0xFF000000u);
	if (alphaRef >= 0) C3D_AlphaTest(true, GPU_GEQUAL, alphaRef);
	rtDrawWhole(rts[src], 0, 0);
	C2D_Flush();
	if (alphaRef >= 0) C3D_AlphaTest(false, GPU_ALWAYS, 0);
	blendNormal();
}
// Glitch.fx on blends (see platform.h)
void plat_rt_copy_runs(int src, const GlitchRun *runs, int n) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src || n <= 0) return;
	C2D_Flush();
	RtSlot &r = rts[src];
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO); // replace
	C3D_TexSetFilter(&r.tex, GPU_NEAREST, GPU_NEAREST);
	float tw = (float)r.tex.width, th = (float)r.tex.height;
	for (int i = 0; i < n; i++) {
		const GlitchRun &g = runs[i];
		Tex3DS_SubTexture st; st.width = (u16)g.sw; st.height = (u16)g.sh;
		st.left = (float)g.sx / tw; st.right = (float)(g.sx + g.sw) / tw; st.top = 1.f - (float)g.sy / th; st.bottom = 1.f - (float)(g.sy + g.sh) / th;
		C2D_Image im = {&r.tex, &st};
		C2D_DrawParams p; p.pos.x = (float)g.dx; p.pos.y = (float)g.dy; p.pos.w = (float)g.dw; p.pos.h = (float)g.dh; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
		C2D_DrawImage(im, &p, nullptr);
	}
	C2D_Flush(); blendNormal();
}
void plat_rt_add_rows(const uint32_t *rowK, int y0, int n) {
	if (rtCur < 0 || n <= 0) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_ALPHA, GPU_ONE, GPU_DST_ALPHA, GPU_ONE); // dst += src * dst.a (rgb and alpha)
	for (int i = 0; i < n; i++) { uint32_t k = rowK[i]; C2D_DrawRectSolid(0.f, (float)(y0 + i), 0.f, (float)rts[rtCur].w, 1.f, C2D_Color32((k >> 24) & 255u, (k >> 16) & 255u, (k >> 8) & 255u, k & 255u)); }
	C2D_Flush(); blendNormal();
}
// Vertical weighted taps over the destination rows y0 .. y1 - 1 (see platform.h): the same additive blend as plat_rt_blur_taps, a sub-rectangle per tap, point filtered (integer offsets).
void plat_rt_blur_rows(int src, int y0, int y1, int n, const float *off, const float *w) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src || y1 <= y0) return;
	C2D_Flush();
	RtSlot &s = rts[src], &d = rts[rtCur];
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_COLOR, GPU_ONE, GPU_CONSTANT_ALPHA, GPU_ONE);
	C3D_TexSetFilter(&s.tex, GPU_NEAREST, GPU_NEAREST);
	for (int k = 0; k < n; k++) {
		float tw = (float)s.tex.width, th = (float)s.tex.height, dy = off[k];
		Tex3DS_SubTexture st; st.width = (u16)s.w; st.height = (u16)(y1 - y0);
		st.left = 0.f; st.right = (float)s.w / tw; st.top = 1.f - ((float)y0 + dy) / th; st.bottom = 1.f - ((float)y1 + dy) / th;
		C2D_Image im = {&s.tex, &st};
		C2D_DrawParams p; p.pos.x = 0; p.pos.y = (float)y0; p.pos.w = (float)d.w; p.pos.h = (float)(y1 - y0); p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
		u32 w8 = (u32)(fminf(fmaxf(w[k], 0.f), 1.f) * 255.f + 0.5f);
		C3D_BlendingColor(w8 * 0x01010101u);
		C2D_DrawImage(im, &p, nullptr);
		C2D_Flush();
	}
	blendNormal();
}
// GaussianBlur9, one direction (see platform.h): taps at k * step, weights 0.18, 0.15, 0.12, 0.09, 0.05.
void plat_rt_blur(int src, bool horizontal, float step) {
	float off[9], w[9]; static const float W[5] = {0.18f, 0.15f, 0.12f, 0.09f, 0.05f};
	for (int k = -4; k <= 4; k++) { off[k + 4] = (float)k * step; w[k + 4] = W[k < 0 ? -k : k]; }
	plat_rt_blur_taps(src, horizontal, 9, off, w);
}
// CPU access to a target (see platform.h). Inside a frame the display transfer is only QUEUED by default (see gxQ above): it runs at C3D_FrameEnd, after the draws recorded so far, and the copy below
// returns what an earlier transfer left in rtLinBuf, not this frame's picture. A GPU_READBACK build (the default) runs the queue and waits (gpuDrain). A target holds its image in the rows that v = 1 downwards samples.
// Row order: in Azahar a GPU_READBACK build sees image row 0 in the FIRST row in memory: with FLIP_VERT its read-back held the texture's unused rows and then the image upside down, and without
// the flip linear row y is image row y. The CPU colour grade draws the right way up on a New 2DS XL (2026-12-03). GPU_READBACK builds transfer without the flip; Pico-8's frame upload keeps it (plat_rt_write_flipped).
#ifdef GPU_READBACK
#define RT_XFER_FLIP 0
#else
#define RT_XFER_FLIP 1
#endif
static u32 *rtLinBuf = nullptr; static size_t rtLinSize = 0;
static bool rtLinear(size_t bytes) {
	if (rtLinSize >= bytes) return true;
	if (rtLinBuf) linearFree(rtLinBuf);
	rtLinBuf = (u32 *)linearAlloc(bytes); rtLinSize = rtLinBuf ? bytes : 0; return rtLinBuf != nullptr;
}
// Room for one read-back / write: a command list (the draws recorded so far) and the transfer, counted as 2. Outside a frame citro3d runs the transfer at once and waits for it.
static bool gxqTransfer() { if (!rtInFrame) return true; if (gxQ + 2 > gxTransferLimit) { HS_COUNT_UP(hsXferNo); return false; } gxQ += 2; HS_QUEUE(); return true; }
// Before and after a transfer that must be finished when the call returns (GPU_READBACK, inside a frame; outside one citro3d already waits)
static void transferBegin() {
#ifdef GPU_READBACK
	if (rtInFrame) { gpuSplit(); return; }
#endif
	C2D_Flush(); C3D_FrameSplit(0);
}
static void transferEnd() {
#ifdef GPU_READBACK
	if (rtInFrame) gpuDrain();
#endif
}
#ifdef GPU_READBACK
bool plat_rt_read_current() { return true; }
#else
bool plat_rt_read_current() { return false; } // see above: no read-back inside a frame sees this frame's draws
#endif
bool plat_rt_read(int rt, uint32_t *dst) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used) return false;
	RtSlot &r = rts[rt]; int tw = r.tex.width, th = r.tex.height;
	if (!rtLinear((size_t)tw * th * 4) || !gxqTransfer()) return false;
	transferBegin();
	GSPGPU_InvalidateDataCache(rtLinBuf, (size_t)tw * th * 4);
	C3D_SyncDisplayTransfer((u32 *)r.tex.data, GX_BUFFER_DIM(tw, th), rtLinBuf, GX_BUFFER_DIM(tw, th),
	                        GX_TRANSFER_FLIP_VERT(RT_XFER_FLIP) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
	transferEnd();
	GSPGPU_InvalidateDataCache(rtLinBuf, (size_t)tw * th * 4); // again after the DMA: no stale lines of the buffer survive in the CPU cache (emulators have no cache, hardware does)
	for (int y = 0; y < r.h; y++) memcpy(dst + (size_t)y * r.w, rtLinBuf + (size_t)y * tw, (size_t)r.w * 4);
	return true;
}
static bool rtWrite(int rt, const uint32_t *src, u32 flip) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used) return false;
	RtSlot &r = rts[rt]; int tw = r.tex.width, th = r.tex.height;
	if (!rtLinear((size_t)tw * th * 4) || !gxqTransfer()) return false;
	for (int y = 0; y < r.h; y++) memcpy(rtLinBuf + (size_t)y * tw, src + (size_t)y * r.w, (size_t)r.w * 4);
	GSPGPU_FlushDataCache(rtLinBuf, (size_t)tw * th * 4);
#ifdef GPU_READBACK
	if (rtInFrame) gpuSplit();
#endif
	C3D_SyncDisplayTransfer(rtLinBuf, GX_BUFFER_DIM(tw, th), (u32 *)r.tex.data, GX_BUFFER_DIM(tw, th),
	                        GX_TRANSFER_FLIP_VERT(flip) | GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
	transferEnd(); // done before rtLinBuf is used again
	return true;
}
bool plat_rt_write(int rt, const uint32_t *src) { return rtWrite(rt, src, RT_XFER_FLIP); }
bool plat_rt_write_flipped(int rt, const uint32_t *src) { return rtWrite(rt, src, 1); }
// The top screen as drawn so far: its render buffer (240 x 400, tilted, tiled) -> a linear copy in the LCD framebuffer layout (the transfer C3D_FrameEnd uses:
// column x of the screen is row x of the copy, screen row y at 239 - y), then the 400 x 225 game view at rows VY .. VY + 224.
// Effect textures (bloom gradient): RGBA8, swizzled on the CPU into the 8x8 tiles (Morton order) the GPU reads.
struct FxTex { C3D_Tex tex; int w = 0, h = 0, tw = 0, th = 0; bool used = false; }; // w x h: the image; tw x th: the texture (rounded up to powers of two, transparent padding)
static FxTex fxtex[8];
void plat_fxtex_wrap(int tex) { if (tex >= 0 && tex < 8 && fxtex[tex].used) C3D_TexSetWrap(&fxtex[tex].tex, GPU_REPEAT, GPU_REPEAT); }
void plat_rt_dust_noise(int texA, float uA, float vA, int texB, float uB, float vB, float ease) {
	if (rtCur < 0) return;
	const int ids[2] = {texA, texB}; const float us[2] = {uA, uB}, vs[2] = {vA, vB}, ws[2] = {1.f - ease, ease};
	RtSlot &d = rts[rtCur];
	for (int k = 0; k < 2; k++) {
		if (ids[k] < 0 || ids[k] >= 8 || !fxtex[ids[k]].used || ws[k] <= 0.f) continue;
		FxTex &t = fxtex[ids[k]];
		C2D_Flush();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ONE, GPU_CONSTANT_ALPHA, GPU_ONE); // dst.a += src.a * w, rgb kept
		C3D_BlendingColor((u32)(fminf(fmaxf(ws[k], 0.f), 1.f) * 255.f + 0.5f) * 0x01010101u);
		C3D_TexSetFilter(&t.tex, GPU_LINEAR, GPU_LINEAR);
		Tex3DS_SubTexture st; st.width = (u16)d.w; st.height = (u16)d.h;
		st.left = us[k]; st.right = us[k] + 1.f; st.top = 1.f - vs[k]; st.bottom = 1.f - (vs[k] + 72.f / 128.f);
		C2D_Image im = {&t.tex, &st};
		C2D_DrawParams p; p.pos.x = 0; p.pos.y = 0; p.pos.w = (float)d.w; p.pos.h = (float)d.h; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
		C2D_DrawImage(im, &p, nullptr);
		C2D_Flush();
	}
	blendNormal();
}
int plat_fxtex_create(int w, int h, const uint8_t *rgba) {
	int i = 0; while (i < 8 && fxtex[i].used) i++;
	if (i == 8 || w <= 0 || h <= 0 || w > 1024 || h > 1024) return -1;
	auto pow2 = [](int v) { int p = 8; while (p < v) p <<= 1; return p; }; const int pw = pow2(w), ph = pow2(h); // PICA textures are powers of two (8 .. 1024): util/displacementcircle is 290 x 290 (512 x 512 here), its hollow half 145 x 290; a texture refused here switched Distort off on the console
	FxTex &t = fxtex[i];
	if (!C3D_TexInit(&t.tex, (u16)pw, (u16)ph, GPU_RGBA8)) return -1;
	u8 *d = (u8 *)t.tex.data; memset(d, 0, (size_t)pw * ph * 4);
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		int ty = ph - 1 - y; // bottom-left origin
		int tile = (ty >> 3) * (pw >> 3) + (x >> 3);
		int m = ((x & 1) | ((ty & 1) << 1) | (((x >> 1) & 1) << 2) | (((ty >> 1) & 1) << 3) | (((x >> 2) & 1) << 4) | (((ty >> 2) & 1) << 5));
		u8 *o = d + ((size_t)tile * 64 + m) * 4; const uint8_t *s = rgba + ((size_t)y * w + x) * 4;
		o[0] = s[3]; o[1] = s[2]; o[2] = s[1]; o[3] = s[0]; // ABGR bytes
	}
	GSPGPU_FlushDataCache(t.tex.data, (size_t)pw * ph * 4);
	C3D_TexSetFilter(&t.tex, GPU_LINEAR, GPU_LINEAR); C3D_TexSetWrap(&t.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	t.w = w; t.h = h; t.tw = pw; t.th = ph; t.used = true; return i;
}
static DVLB_s *glowDvlb = nullptr; static shaderProgram_s glowProg; static int glowUMvp = -1; // plat_rt_glow
void plat_fxtex_free(int tex) { if (tex < 0 || tex >= 8 || !fxtex[tex].used) return; C3D_TexDelete(&fxtex[tex].tex); fxtex[tex].used = false; }
void plat_fxtex_draw_sub(int tex, float x, float y, float w, float h, float alpha, int sx, int sy, int sw, int sh);
void plat_fxtex_draw(int tex, float x, float y, float w, float h, float alpha) {
	if (tex < 0 || tex >= 8 || !fxtex[tex].used) return;
	plat_fxtex_draw_sub(tex, x, y, w, h, alpha, 0, 0, fxtex[tex].w, fxtex[tex].h);
}
void plat_fxtex_draw_sub(int tex, float x, float y, float w, float h, float alpha, int sx, int sy, int sw, int sh) {
	if (tex < 0 || tex >= 8 || !fxtex[tex].used || alpha <= 0.f || sw <= 0 || sh <= 0) return;
	FxTex &t = fxtex[tex];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	Tex3DS_SubTexture st; st.width = (u16)sw; st.height = (u16)sh; st.left = (float)sx / (float)t.tw; st.right = (float)(sx + sw) / (float)t.tw; st.top = 1.f - (float)sy / (float)t.th; st.bottom = 1.f - (float)(sy + sh) / (float)t.th;
	C2D_Image im = {&t.tex, &st};
	C2D_DrawParams p; p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = w * curScale; p.pos.h = h * curScale; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_ImageTint it; C2D_AlphaImageTint(&it, alpha); // straight-alpha texture: the normal blend (blendNormal) premultiplies it
	C2D_DrawImage(im, &p, &it);
}
void plat_fxtex_mul(int tex, float x, float y, float w, float h, int sw, int sh) { // dst.rgba *= texture.rgba (GPU blend ZERO, SRC_COLOR / SRC_ALPHA)
	if (tex < 0 || tex >= 8 || !fxtex[tex].used) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_SRC_COLOR, GPU_ZERO, GPU_SRC_ALPHA);
	FxTex &t = fxtex[tex];
	ZOOM_XY(x, y); { float z = ZOOM_S(); w *= z; h *= z; }
	Tex3DS_SubTexture st; st.width = (u16)sw; st.height = (u16)sh; st.left = 0.f; st.right = (float)sw / (float)t.tw; st.top = 1.f; st.bottom = 1.f - (float)sh / (float)t.th;
	C3D_TexSetFilter(&t.tex, GPU_NEAREST, GPU_NEAREST);
	C2D_Image im = {&t.tex, &st};
	C2D_DrawParams p; p.pos.x = curVX + x * curScale; p.pos.y = curVY + y * curScale; p.pos.w = w * curScale; p.pos.h = h * curScale; p.center.x = 0; p.center.y = 0; p.depth = 0; p.angle = 0;
	C2D_DrawImage(im, &p, nullptr);
	C2D_Flush();
	C3D_TexSetFilter(&t.tex, GPU_LINEAR, GPU_LINEAR);
	blendNormal();
}
// Untextured vertex-coloured triangles (game space, 0..1 colour). CT_SUBTRACT: dst.rgb -= src.rgb, alpha kept.
void plat_color_tris(const CVtx *v, int n, int mode) {
	if (n < 3) return;
	C2D_Flush();
	if (mode == CT_SUBTRACT) C3D_AlphaBlend(GPU_BLEND_REVERSE_SUBTRACT, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
	else if (mode == CT_MAX) C3D_AlphaBlend(GPU_BLEND_MAX, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE); // the factors are ignored by MIN / MAX
	else if (mode == CT_MIN) C3D_AlphaBlend(GPU_BLEND_MIN, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
	for (int i = 0; i + 2 < n; i += 3) {
		const CVtx &a = v[i], &b = v[i + 1], &c = v[i + 2];
		float ax = a.x, ay = a.y, bx = b.x, by = b.y, cx = c.x, cy = c.y; ZOOM_XY(ax, ay); ZOOM_XY(bx, by); ZOOM_XY(cx, cy);
		C2D_DrawTriangle(curVX + ax * curScale, curVY + ay * curScale, C2D_Color32f(a.r, a.g, a.b, 1.f),
		                 curVX + bx * curScale, curVY + by * curScale, C2D_Color32f(b.r, b.g, b.b, 1.f),
		                 curVX + cx * curScale, curVY + cy * curScale, C2D_Color32f(c.r, c.g, c.b, 1.f), 0.f);
	}
	C2D_Flush();
	blendNormal();
}

// ---------------------------------------------------------------- 3D backend (Overworld mountain)
// A citro3d mesh renderer on the top-screen target. Two vertex programs: mountain.v.pica (static terrain-style models, fog derived from the
// model position) and mtntex.v.pica (Texture.fx style dynamic geometry). The pixel work of the .fx files (tex * color, state easing, fog
// lerp) is done by the texture environment. 2D drawing resumes in plat3d_end.
#include "mountain_shbin.h"
#include "grade_shbin.h"
#include "glow_shbin.h"
#include "mtntex_shbin.h"
#ifdef MTN_DIAG // hardware diagnostic build only (make MTN_DIAG_BUILD=1 EXTRA=-DMTN_DIAG): labelled SELECT toggles, see the on-screen DIAG line
#include "mountain_diag_shbin.h"
#include "mountain_diag2_shbin.h"
static DVLB_s *dgDvlb[2] = {nullptr, nullptr}; static shaderProgram_s dgProg, dgProg2; static int dgLoc[2][6]; // per program: mvp, dgf, dgv, dgs, dgo, fogcol
#ifndef MTN_DIAG_OLD0
#define MTN_DIAG_OLD0 0
#endif
#ifndef MTN_DIAG_VIZ0
#define MTN_DIAG_VIZ0 0
#endif
unsigned g_dgOrder = MTN_DIAG_OLD0; // SELECT+R: 0 = the new defensive fog maths (mountain.v.pica), 1 = the old fog maths of builds 234-240
unsigned g_dgFog = 0, g_dgViz = MTN_DIAG_VIZ0, g_dgVtxCol = 0, g_dgVflip = 0; // SELECT+A fog factor override (off/0/0.5/1), +B show vertex fog alpha as grey, +Y fog colour from vertex colour instead of GPU_CONSTANT, +L flip texture v
#endif
#include "platform/mtnclip.h"
static DVLB_s *mtnDvlb = nullptr, *texDvlb = nullptr;
static shaderProgram_s mtnProg, texProg; static int mtnUMvp = -1, texUMvp = -1;
static C3D_AttrInfo mtnAttr, texAttr;
static C3D_Tex mtnTex[40]; static int mtnTexCount = 0;
struct MtnStatic { float *v; int n; std::vector<MtnChunk> ch; };
static MtnStatic mtnMesh[8]; static int mtnMeshCount = 0;
static const int MTN_DYN_MAX = 16384;
static Vtx3 *mtnDyn[2] = {nullptr, nullptr}; static int mtnDynUsed = 0, mtnDynFrame = 0;
static C3D_Mtx mtnProj; static bool mtnReady = false;
// CPU clipping (mtnclip.h): the PICA200 has no guard band, so triangles crossing the near plane / far off-screen are clipped before the GPU sees them
static const int MTN_CLIP_MAX = 8192, MTN_CLIP_SOFT = 6144; // vertices of the static-mesh clip buffer; unclipped triangles of a partly visible chunk stop at the soft cap
static float *mtnClip[2] = {nullptr, nullptr}; static int mtnClipUsed = 0;
static float mtnClipM[16]; static bool mtnClipOk = false; static float mtnNearW = 0.255f; // current view-projection (row-major, clip = M * (x, y, z, 1)), near plane
// CPU clipping of the mountain (mtnclip.h) is OFF by default: the original has no CPU clipper, and on hardware (New 2DS XL, build 239) switching it off made the overworld
// run much faster with no visible loss. SELECT + X toggles it back on (1 = no CPU clipping, 0 = clipped).
unsigned g_mtnClipOff = 1;
// Every vertex buffer handed to the GPU starts on a 16-byte boundary. The ring buffers are carved into sub-ranges (offset = vertices used so far), and a range
// of N * 36 (Vtx3) or N * 20 (position + uv) bytes is only 4-byte aligned for odd N; the PICA200 fetches vertex data through ATTRIBBUFFERi_OFFSET and
// an emulator (Azahar) reads any byte address, so a misaligned range renders fine there and as garbage (huge dark triangles) on hardware.
// 4 vertices = 144 / 80 bytes, a multiple of 16 for both strides. Linear allocations start 128-byte aligned.
static inline int mtnAlign4(int n) { return (n + 3) & ~3; }

static bool mtnInit() {
	if (mtnReady) return true;
	mtnDvlb = DVLB_ParseFile((u32 *)mountain_shbin, mountain_shbin_size);
	texDvlb = DVLB_ParseFile((u32 *)mtntex_shbin, mtntex_shbin_size);
	if (!mtnDvlb || !texDvlb) return false;
	shaderProgramInit(&mtnProg); shaderProgramSetVsh(&mtnProg, &mtnDvlb->DVLE[0]);
	shaderProgramInit(&texProg); shaderProgramSetVsh(&texProg, &texDvlb->DVLE[0]);
	mtnUMvp = shaderInstanceGetUniformLocation(mtnProg.vertexShader, "mvp");
	texUMvp = shaderInstanceGetUniformLocation(texProg.vertexShader, "mvp");
#ifdef MTN_DIAG
	dgDvlb[0] = DVLB_ParseFile((u32 *)mountain_diag_shbin, mountain_diag_shbin_size); dgDvlb[1] = DVLB_ParseFile((u32 *)mountain_diag2_shbin, mountain_diag2_shbin_size); if (!dgDvlb[0] || !dgDvlb[1]) return false;
	shaderProgramInit(&dgProg); shaderProgramSetVsh(&dgProg, &dgDvlb[0]->DVLE[0]); shaderProgramInit(&dgProg2); shaderProgramSetVsh(&dgProg2, &dgDvlb[1]->DVLE[0]);
	for (int k = 0; k < 2; k++) { shaderInstance_s *vs = (k ? dgProg2 : dgProg).vertexShader; static const char *un[6] = {"mvp", "dgf", "dgv", "dgs", "dgo", "fogcol"}; for (int j = 0; j < 6; j++) dgLoc[k][j] = shaderInstanceGetUniformLocation(vs, un[j]); }
	mtnUMvp = dgLoc[0][0]; // the diagnostic programs replace mtnProg for the static meshes
#endif
	AttrInfo_Init(&mtnAttr);
	AttrInfo_AddLoader(&mtnAttr, 0, GPU_FLOAT, 3); // position
	AttrInfo_AddLoader(&mtnAttr, 1, GPU_FLOAT, 2); // texcoord
	AttrInfo_Init(&texAttr);
	AttrInfo_AddLoader(&texAttr, 0, GPU_FLOAT, 3);
	AttrInfo_AddLoader(&texAttr, 1, GPU_FLOAT, 2);
	AttrInfo_AddLoader(&texAttr, 2, GPU_FLOAT, 4); // color
	for (int i = 0; i < 2; i++) { mtnDyn[i] = (Vtx3 *)linearAlloc(sizeof(Vtx3) * MTN_DYN_MAX); if (!mtnDyn[i]) { plat_log("mtn dyn buffer alloc FAILED\n"); return false; } }
	for (int i = 0; i < 2; i++) { mtnClip[i] = (float *)linearAlloc(sizeof(float) * 5 * MTN_CLIP_MAX); if (!mtnClip[i]) { plat_log("mtn clip buffer alloc FAILED\n"); mtnClip[0] = mtnClip[1] = nullptr; break; } }
	mtnReady = true;
	return true;
}

#ifdef CELESTE_DEBUG
static void memLog(const char *tag) { struct mallinfo mi = mallinfo(); plat_log("mem %s: linear free %uK, heap free %uK, heap in use %uK, heap arena %uK\n", tag, (unsigned)(linearSpaceFree() >> 10), (unsigned)(mi.fordblks >> 10), (unsigned)(mi.uordblks >> 10), (unsigned)(mi.arena >> 10)); }
#else
static inline void memLog(const char *) {}
#endif
void plat3d_release() { // the Overworld ended: the mountain textures and meshes leave the linear heap (a map's style pages need it)
	for (int i = 0; i < mtnTexCount; i++) C3D_TexDelete(&mtnTex[i]);
	mtnTexCount = 0;
	for (int i = 0; i < mtnMeshCount; i++) { linearFree(mtnMesh[i].v); mtnMesh[i].v = nullptr; }
	for (int i = 0; i < 8; i++) mtnMesh[i].ch.clear();
	mtnMeshCount = 0;
	memLog("mountain released");
}
// Retain decoded menu pixels in regular RAM, where they cannot crowd out
// atlas pages or DSP buffers. Only cache non-mipmapped 2D textures.
struct MenuPixels {
	std::string path;
	void *pixels;
	u32 size;
	u16 w, h;
	GPU_TEXCOLOR fmt;
};
static std::vector<MenuPixels> menuPixels;
static unsigned menuBytes = 0, menuHits = 0;
static const MenuPixels *menuFind(const char *path) {
	for (const auto &entry : menuPixels) if (entry.path == path) return &entry;
	return nullptr;
}
static void menuKeep(const char *path, const C3D_Tex &tex) {
	if (!g_isNew3DS || __ctru_heap_size < (52u << 20) || tex.maxLevel || !tex.size ||
	    menuBytes + tex.size > (22u << 20) || menuFind(path)) return;
	void *pixels = malloc(tex.size);
	if (!pixels) return;
	memcpy(pixels, tex.data, tex.size);
	menuBytes += tex.size;
	menuPixels.push_back({path, pixels, tex.size, tex.width, tex.height, tex.fmt});
}
static bool menuRestore(const char *path, C3D_Tex &tex) {
	const MenuPixels *p = menuFind(path);
	if (!p || !C3D_TexInit(&tex, p->w, p->h, p->fmt)) return false;
	if (tex.size != p->size) { C3D_TexDelete(&tex); return false; }
	memcpy(tex.data, p->pixels, tex.size);
	C3D_TexFlush(&tex);
	++menuHits;
	return true;
}
int plat3d_texture(const char *name) {
	if (mtnTexCount >= 40) { plat_log("mtn tex %s: table full\n", name); return -1; }
	char path[96]; snprintf(path, sizeof path, "gfx/%s.t3x", name);
	C3D_Tex &tex = mtnTex[mtnTexCount];
	if (!menuRestore(path, tex)) {
		FILE *f = openTexture(path);
		if (!f) return -1;
		Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &tex, nullptr, false);
		fclose(f);
		if (!t3x) { plat_log("mtn tex %s FAILED\n", name); return -1; }
		Tex3DS_TextureFree(t3x);
		menuKeep(path, tex);
	}
	C3D_TexSetFilter(&mtnTex[mtnTexCount], GPU_LINEAR, GPU_LINEAR);
	memLog(name);
	return mtnTexCount++;
}

int plat3d_mesh(const float *xyzuv, int n) {
	if (mtnMeshCount >= 8) return -1;
	float *m = (float *)linearAlloc(sizeof(float) * 5 * n);
	if (!m) { plat_log("mtn mesh alloc %d FAILED (linear free %uK)\n", n, (unsigned)(linearSpaceFree() >> 10)); return -1; }
	memcpy(m, xyzuv, sizeof(float) * 5 * n);
	// The game code uses XNA texture coordinates (v = 0 at the TOP row of the image). tex3ds stores the image bottom-up (PICA t = 0 is the bottom row, as plat_tris'
	// 1 - v / height already assumes), so the GPU needs t = 1 - v. Without this every mountain texture is sampled upside down: the baked light / shadow of the
	// terrain and building atlases lands on the wrong triangles.
	for (int i = 0; i < n; i++) m[(size_t)i * 5 + 4] = 1.f - m[(size_t)i * 5 + 4];
	mtnChunkBuild(m, n, mtnMesh[mtnMeshCount].ch); // spatial chunks for the CPU clipper (reorders the triangles in place)
	GSPGPU_FlushDataCache(m, sizeof(float) * 5 * n);
	memLog("mesh");
	memLog("mesh");
	mtnMesh[mtnMeshCount].v = m; mtnMesh[mtnMeshCount].n = n;
	return mtnMeshCount++;
}

void plat3d_begin(float fovy, float aspect, float znear, float zfar) {
	C2D_Flush();
	if (!mtnInit()) return;
	if (rtCur >= 0) { // a texture target (plat_rt_create3d): untilted like citro2d's texture scenes, the 400x225 view at the image's top (the texture's last rows)
		Mtx_Persp(&mtnProj, fovy, aspect, znear, zfar, false);
		C3D_SetViewport(0, (u32)(rts[rtCur].tex.height - UI_H - (rtCur == stereoCanvas ? (u32)VY : 0)), (u32)UI_W, (u32)UI_H);
	} else {
		Mtx_PerspTilt(&mtnProj, fovy, aspect, znear, zfar, false);
		if (!topDepthClean) { gpuPrepare(); gxQ += 2; screenClear(topTarget, C3D_CLEAR_DEPTH); topDepthClean = true; }
		// the 400x225 game area of the 240x400 (tilted) target: 225 wide in the target's x, centred
		C3D_SetViewport((u32)(240 - (VY + (u32)UI_H)), 0, (u32)UI_H, 400);
	}
	mtnDynUsed = 0; mtnClipUsed = 0; mtnDynFrame ^= 1; mtnNearW = znear * 1.02f;
}

static u32 mtnPackRgb(const float *c) {
	return 0xFF000000u | ((u32)(fminf(fmaxf(c[2], 0.f), 1.f) * 255.f + 0.5f) << 16) | ((u32)(fminf(fmaxf(c[1], 0.f), 1.f) * 255.f + 0.5f) << 8) | (u32)(fminf(fmaxf(c[0], 0.f), 1.f) * 255.f + 0.5f);
}

// matrix = XNA row-vector view matrix (nullptr: identity, i.e. vertices are clip coordinates)
unsigned g_mtnDbg = 0; // hardware diagnostics for the overworld 3D: bit0 depth test off, bit1 culling off, bit2 plain texture (no fog / ease stage), bit3 nearest filtering
static void mtnState(bool staticMesh, const float *view, const P3State &st, int tex0, int tex1) {
#ifdef MTN_DIAG
	C3D_BindProgram(staticMesh ? (g_dgOrder ? &dgProg2 : &dgProg) : &texProg);
	mtnUMvp = dgLoc[g_dgOrder ? 1 : 0][0];
#else
	C3D_BindProgram(staticMesh ? &mtnProg : &texProg);
#endif
	C3D_SetAttrInfo(staticMesh ? &mtnAttr : &texAttr);
	C3D_Mtx mvp;
	if (view) {
		C3D_Mtx v;
		for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) v.m[i * 4 + (3 - j)] = view[j * 4 + i]; // XNA row-vector matrix -> column matrix
		Mtx_Multiply(&mvp, &mtnProj, &v);
		for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) mtnClipM[i * 4 + j] = mvp.m[i * 4 + (3 - j)];
		mtnClipOk = true;
	} else { Mtx_Identity(&mvp); mtnClipOk = false; }
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, staticMesh ? mtnUMvp : texUMvp, &mvp);
#ifdef MTN_DIAG
	if (staticMesh) {
		const int *lc = dgLoc[g_dgOrder ? 1 : 0];
		const float f = g_dgFog ? 1.f : 0.f, v = g_dgFog == 1 ? 0.f : g_dgFog == 2 ? 0.5f : 1.f, sc = g_dgVflip ? -1.f : 1.f, of = g_dgVflip ? 1.f : 0.f;
		C3D_FVUnifSet(GPU_VERTEX_SHADER, lc[1], f, f, f, f); C3D_FVUnifSet(GPU_VERTEX_SHADER, lc[2], v, v, v, v); // all four lanes equal: the shaders use plain registers
		C3D_FVUnifSet(GPU_VERTEX_SHADER, lc[3], sc, sc, sc, sc); C3D_FVUnifSet(GPU_VERTEX_SHADER, lc[4], of, of, of, of);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, lc[5], st.fog[0], st.fog[1], st.fog[2], 1.f);
	}
#endif
	C3D_CullFace((g_mtnDbg & 2) || st.cull == P3_CULL_NONE ? GPU_CULL_NONE : st.cull == P3_CULL_CW ? GPU_CULL_BACK_CCW : GPU_CULL_FRONT_CCW);
	C3D_DepthTest(st.depthTest && !(g_mtnDbg & 1), GPU_GEQUAL, st.depthWrite ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
	if (st.blend) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA); // XNA BlendState.AlphaBlend (premultiplied)
	else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	if ((g_mtnDbg & 4) && st.mode != P3_FILL) { // diagnostic: the texture as is (no fog lerp, no ease lerp, no vertex colour)
		C3D_TexEnv *e = C3D_GetTexEnv(0);
		C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
		C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE);
		if (tex0 >= 0 && tex0 < mtnTexCount) { C3D_TexSetWrap(&mtnTex[tex0], st.wrap ? GPU_REPEAT : GPU_CLAMP_TO_EDGE, st.wrap ? GPU_REPEAT : GPU_CLAMP_TO_EDGE); C3D_TexSetFilter(&mtnTex[tex0], (g_mtnDbg & 8) ? GPU_NEAREST : GPU_LINEAR, (g_mtnDbg & 8) ? GPU_NEAREST : GPU_LINEAR); C3D_TexBind(0, &mtnTex[tex0]); }
		return;
	}
	if (st.mode == P3_FILL) { // vertex color only
		C3D_TexEnv *e = C3D_GetTexEnv(0);
		C3D_TexEnvSrc(e, C3D_Both, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
		C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE);
		return;
	}
	if (st.mode == P3_TEXTURE) { // tex * vertex color; the texture is straight alpha, so premultiply it first (XNA textures are premultiplied)
		C3D_TexEnv *e = C3D_GetTexEnv(0);
		C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_TEXTURE0, (GPU_TEVSRC)0);
		C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA, (GPU_TEVOP_RGB)0);
		C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
		C3D_TexEnvSrc(e, C3D_Alpha, GPU_TEXTURE0, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
		C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
		e = C3D_GetTexEnv(1);
		C3D_TexEnvSrc(e, C3D_Both, GPU_PREVIOUS, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0);
		C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
	} else {
		int stage = 0;
		if (st.mode == P3_MOUNTAIN_EASE) { // lrp(ease, tex1, tex0)
			C3D_TexEnv *e = C3D_GetTexEnv(stage++);
			C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE1, GPU_TEXTURE0, GPU_CONSTANT);
			C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR);
			C3D_TexEnvFunc(e, C3D_RGB, GPU_INTERPOLATE);
			float ez[3] = {st.ease, st.ease, st.ease};
			C3D_TexEnvColor(e, mtnPackRgb(ez));
			C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
			C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
		}
		// fog: color + fogAmt * (fog - color) with fogAmt in the vertex alpha; alpha = 1
		C3D_TexEnv *e = C3D_GetTexEnv(stage);
		C3D_TexEnvSrc(e, C3D_RGB, GPU_CONSTANT, st.mode == P3_MOUNTAIN_EASE ? GPU_PREVIOUS : GPU_TEXTURE0, GPU_PRIMARY_COLOR);
		C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
		C3D_TexEnvFunc(e, C3D_RGB, GPU_INTERPOLATE);
		C3D_TexEnvColor(e, mtnPackRgb(st.fog));
		C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
		C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
#ifdef MTN_DIAG
		if (staticMesh && g_dgViz) { // the vertex fog value (primary alpha) as a grey level
			C3D_TexEnvSrc(e, C3D_RGB, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
			C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR);
			C3D_TexEnvFunc(e, C3D_RGB, GPU_REPLACE);
		} else if (staticMesh && g_dgVtxCol) { // fog colour from the vertex colour rgb (uniform-fed) instead of the TEV constant
			C3D_TexEnvSrc(e, C3D_RGB, GPU_PRIMARY_COLOR, st.mode == P3_MOUNTAIN_EASE ? GPU_PREVIOUS : GPU_TEXTURE0, GPU_PRIMARY_COLOR);
		}
#endif
	}
	if (tex0 >= 0 && tex0 < mtnTexCount) { C3D_TexSetWrap(&mtnTex[tex0], st.wrap ? GPU_REPEAT : GPU_CLAMP_TO_EDGE, st.wrap ? GPU_REPEAT : GPU_CLAMP_TO_EDGE); C3D_TexBind(0, &mtnTex[tex0]); }
	if (tex1 >= 0 && tex1 < mtnTexCount) { C3D_TexSetWrap(&mtnTex[tex1], GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE); C3D_TexBind(1, &mtnTex[tex1]); }
}

static void mtnDraw(const void *verts, int stride, int attrs, u64 perm, int n) {
	C3D_BufInfo *bi = C3D_GetBufInfo();
	BufInfo_Init(bi);
	BufInfo_Add(bi, verts, stride, attrs, perm);
	C3D_DrawArrays(GPU_TRIANGLES, 0, n);
}

void plat3d_draw(const float view[16], int mesh, const P3State &st, int tex0, int tex1) {
	if (!mtnReady || mesh < 0 || mesh >= mtnMeshCount || tex0 < 0) return;
	mtnState(true, view, st, tex0, tex1);
	MtnStatic &ms = mtnMesh[mesh];
	if (!mtnClipOk || ms.ch.empty() || !mtnClip[0] || (g_mtnClipOff & 1)) { mtnDraw(ms.v, sizeof(float) * 5, 2, 0x10, ms.n); return; }
	mtnClipUsed = mtnAlign4(mtnClipUsed); if (mtnClipUsed > MTN_CLIP_MAX) mtnClipUsed = MTN_CLIP_MAX;
	float *cb = mtnClip[mtnDynFrame]; int start = mtnClipUsed, runFirst = -1, runEnd = 0;
	auto flushRun = [&]() { if (runFirst >= 0) { mtnDraw(ms.v + (size_t)runFirst * 5, sizeof(float) * 5, 2, 0x10, runEnd - runFirst); runFirst = -1; } };
	for (const MtnChunk &c : ms.ch) {
		int k = mtnChunkClass(mtnClipM, c, mtnNearW);
		if (k == 0) { if (runFirst < 0) runFirst = c.first; runEnd = c.first + c.count; continue; } // wholly inside the band: straight from the GPU buffer
		flushRun();
		if (k == 2) continue; // wholly outside one clip plane
		for (int t = 0; t < c.count; t += 3) {
			const float *tri = ms.v + (size_t)(c.first + t) * 5;
			float out[5 * 24]; int room = MTN_CLIP_MAX - mtnClipUsed; if (room < 3) break;
			int n = mtnClipTri<5>(mtnClipM, tri, mtnNearW, out, room < 24 ? room : 24);
			if (n == 3 && mtnClipUsed >= MTN_CLIP_SOFT && !memcmp(out, tri, sizeof(float) * 15)) continue; // unclipped triangle, buffer nearly full: dropped
			memcpy(cb + (size_t)mtnClipUsed * 5, out, sizeof(float) * 5 * n); mtnClipUsed += n;
		}
	}
	flushRun();
	if (mtnClipUsed > start) { GSPGPU_FlushDataCache(cb + (size_t)start * 5, sizeof(float) * 5 * (mtnClipUsed - start)); mtnDraw(cb + (size_t)start * 5, sizeof(float) * 5, 2, 0x10, mtnClipUsed - start); }
}

static void mtnDyn3(const float *view, const Vtx3 *v, int n, const P3State &st, int tex0, int tex1) {
	if (!mtnReady || n <= 0 || mtnAlign4(mtnDynUsed) + n > MTN_DYN_MAX) return;
	mtnState(false, view, st, tex0, tex1);
	mtnDynUsed = mtnAlign4(mtnDynUsed);
	Vtx3 *dst = mtnDyn[mtnDynFrame] + mtnDynUsed;
	int cnt = n;
	if (mtnClipOk && !(g_mtnClipOff & 1)) { // CPU clip (mtnclip.h), the triangles are independent
		cnt = 0;
		for (int t = 0; t + 2 < n; t += 3) { int room = MTN_DYN_MAX - mtnDynUsed - cnt; if (room < 3) break; cnt += mtnClipTri<9>(mtnClipM, (const float *)(v + t), mtnNearW, (float *)(dst + cnt), room < 24 ? room : 24); }
		if (cnt <= 0) return;
	} else memcpy(dst, v, sizeof(Vtx3) * n);
	for (int i = 0; i < cnt; i++) dst[i].v = 1.f - dst[i].v; // XNA v (0 = top row) -> PICA t (0 = bottom row), see plat3d_mesh
	GSPGPU_FlushDataCache(dst, sizeof(Vtx3) * cnt);
	mtnDynUsed += cnt;
	mtnDraw(dst, sizeof(Vtx3), 3, 0x210, cnt);
}
void plat3d_draw_dyn(const float view[16], const Vtx3 *v, int n, const P3State &st, int tex0, int tex1) { if (tex0 >= 0) mtnDyn3(view, v, n, st, tex0, tex1); }
void plat3d_fill(float r, float g, float b, float a) { // full-screen clip-space quad, premultiplied color, alpha blended
	Vtx3 q[6]; const float xs[6] = {-1, 1, 1, -1, 1, -1}, ys[6] = {-1, -1, 1, -1, 1, 1};
	for (int i = 0; i < 6; i++) q[i] = {xs[i], ys[i], -0.5f, 0, 0, r, g, b, a};
	P3State st; st.mode = P3_FILL; st.depthTest = false; st.depthWrite = false; st.blend = true;
	mtnDyn3(nullptr, q, 6, st, 0, -1);
}

static C3D_Mtx triProj; static bool triProjInit = false;
void plat_tris(int page, const PVtx *v, int n, int wrapW, int wrapH) {
	if (!pageOk(page) || n < 3 || !mtnInit()) return;
	if (mtnAlign4(mtnDynUsed) + n > MTN_DYN_MAX) return;
	mtnDynUsed = mtnAlign4(mtnDynUsed);
	C2D_Flush();
	if (!triProjInit) { Mtx_OrthoTilt(&triProj, 0.0f, 400.0f, 240.0f, 0.0f, 1.0f, -1.0f, true); triProjInit = true; } // citro2d's scene projection
	static C3D_Mtx rtProj; // a render target (not linked to a screen): citro2d's plain untilted ortho over the target texture
	if (rtCur >= 0) Mtx_Ortho(&rtProj, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true); // exactly citro2d C2D_SceneSize for a texture target (Mtx_OrthoTilt here drew the triangles transposed)
	C3D_Tex *t = &pages[page];
	Vtx3 *dst = mtnDyn[mtnDynFrame] + mtnDynUsed;
	for (int i = 0; i < n; i++) {
		float x = v[i].x, y = v[i].y; ZOOM_XY(x, y);
		float px = curVX + x * curScale, py = curVY + y * curScale; if (rtCur < 0) fitPoint(px, py);
		dst[i] = {px, py, 0.0f, v[i].u / (float)t->width, 1.0f - v[i].v / (float)t->height, v[i].r, v[i].g, v[i].b, v[i].a};
	}
	GSPGPU_FlushDataCache(dst, sizeof(Vtx3) * n);
	mtnDynUsed += n;
	C3D_BindProgram(&texProg); C3D_SetAttrInfo(&texAttr);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, texUMvp, rtCur >= 0 ? &rtProj : &triProj);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA); // XNA BlendState.AlphaBlend (premultiplied)
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e = C3D_GetTexEnv(0); // the page is straight alpha: premultiply it, then multiply by the vertex colour (Texture.fx)
	C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_TEXTURE0, (GPU_TEVSRC)0);
	C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA, (GPU_TEVOP_RGB)0);
	C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
	C3D_TexEnvSrc(e, C3D_Alpha, GPU_TEXTURE0, (GPU_TEVSRC)0, (GPU_TEVSRC)0);
	C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
	e = C3D_GetTexEnv(1);
	C3D_TexEnvSrc(e, C3D_Both, GPU_PREVIOUS, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0);
	C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
	C3D_TexSetWrap(t, wrapW ? GPU_REPEAT : GPU_CLAMP_TO_EDGE, wrapH ? GPU_REPEAT : GPU_CLAMP_TO_EDGE);
	C3D_TexBind(0, t);
	mtnDraw(dst, sizeof(Vtx3), 3, 0x210, n);
	if (wrapW || wrapH) C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	blendNormal();
	C2D_Prepare(); // citro2d re-binds its shader, attributes and texenv
	depth2D();
}

// The point (x, y) of the current 2D space in target pixels, mapped as plat_rect maps a rect corner (the Stretch / Crop view is citro2d's own: it applies to citro2d draws, fitPoint does it for citro3d's)
static inline void triPoint(float &x, float &y) {
	ZOOM_XY(x, y);
	if (wipeFit && curScale == 1.0f) { x = curVX + x; y *= 240.0f / (float)UI_H; return; }
	x = curVX + x * curScale; y = curVY + y * curScale;
}
void plat_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba) {
	float p[6] = {x0, y0, x1, y1, x2, y2};
	for (int i = 0; i < 3; i++) triPoint(p[i * 2], p[i * 2 + 1]);
	const float W = rtCur >= 0 ? (float)rts[rtCur].w : 400.0f, H = rtCur >= 0 ? (float)rts[rtCur].h : 240.0f;
	if (rtCur < 0 && ((p[0] <= 0.f && p[2] <= 0.f && p[4] <= 0.f) || (p[0] >= W && p[2] >= W && p[4] >= W) || (p[1] <= 0.f && p[3] <= 0.f && p[5] <= 0.f) || (p[1] >= H && p[3] >= H && p[5] >= H))) return;
	float q[14]; const int n = clipTri2D(p, -0.12f * W, -0.12f * H, 1.12f * W, 1.12f * H, q); // the band of mtnclip.h (x / y within 1.25 w)
	const u32 c = toC2D(rgba);
	for (int k = 2; k < n; k++) C2D_DrawTriangle(q[0], q[1], c, q[2 * k - 2], q[2 * k - 1], c, q[2 * k], q[2 * k + 1], c, 0.f);
}
static Vtx3 *circleVbo = nullptr; // the unit circle as DreamWipe builds it: 32 triangles (centre, corner i, corner i + 1)
bool plat_circles32(const float *xyr, int n, uint32_t rgba) {
	if (!mtnInit()) return false;
	if (!circleVbo) {
		circleVbo = (Vtx3 *)linearAlloc(sizeof(Vtx3) * 96); if (!circleVbo) return false;
		float ax = 1.f, ay = 0.f;
		for (int i = 0; i < 32; i++) {
			const float a = (float)(i + 1) / 32.f * 6.2831855f, bx = cosf(a), by = sinf(a);
			circleVbo[i * 3] = {0, 0, 0, 0, 0, 1, 1, 1, 1}; circleVbo[i * 3 + 1] = {ax, ay, 0, 0, 0, 1, 1, 1, 1}; circleVbo[i * 3 + 2] = {bx, by, 0, 0, 0, 1, 1, 1, 1};
			ax = bx; ay = by;
		}
		GSPGPU_FlushDataCache(circleVbo, sizeof(Vtx3) * 96);
	}
	C2D_Flush();
	if (!triProjInit) { Mtx_OrthoTilt(&triProj, 0.0f, 400.0f, 240.0f, 0.0f, 1.0f, -1.0f, true); triProjInit = true; }
	static C3D_Mtx rtProj; if (rtCur >= 0) Mtx_Ortho(&rtProj, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true); // as plat_tris
	C3D_BindProgram(&texProg); C3D_SetAttrInfo(&texAttr);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
	blendNormal();
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e = C3D_GetTexEnv(0);
	C3D_TexEnvSrc(e, C3D_Both, GPU_CONSTANT, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE); C3D_TexEnvColor(e, toC2D(rgba));
	C3D_BufInfo *bi = C3D_GetBufInfo(); BufInfo_Init(bi); BufInfo_Add(bi, circleVbo, sizeof(Vtx3), 3, 0x210); // once: the circles differ only in the matrix
	for (int i = 0; i < n; i++) {
		float cx = xyr[i * 3], cy = xyr[i * 3 + 1]; const float r = xyr[i * 3 + 2];
		if (r <= 0.f) continue;
		triPoint(cx, cy);
		float sx = r * ZOOM_S() * curScale, sy = (wipeFit && curScale == 1.0f) ? r * (240.0f / (float)UI_H) : sx;
		if (rtCur < 0) {
			fitPoint(cx, cy);
			if (fitMode == 1) sy *= 240.0f / 225.0f; else if (fitMode == 3) { sx *= 240.0f / 225.0f; sy *= 240.0f / 225.0f; }
			if (cx + sx <= 0.f || cx - sx >= 400.f || cy + sy <= 0.f || cy - sy >= 240.f) continue;
		}
		C3D_Mtx m; Mtx_Copy(&m, rtCur >= 0 ? &rtProj : &triProj); Mtx_Translate(&m, cx, cy, 0.f, true); Mtx_Scale(&m, sx, sy, 1.f);
		C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, texUMvp, &m);
		C3D_DrawArrays(GPU_TRIANGLES, 0, 96);
	}
	C2D_Prepare(); // citro2d re-binds its shader, attributes and texenv
	depth2D();
	return true;
}

// plat_rt_glow: one additive draw per term, source (texture unit 0) times noise red (unit 1) times the term's weight (TEV constant). The row clamp splits a term into up to three quads.
bool plat_rt_glow(int src, int noiseTex, float ease, int n, const float *offY, const float *weight) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src || noiseTex < 0 || noiseTex >= 8 || !fxtex[noiseTex].used || n <= 0 || !mtnInit()) return false;
	if (!glowDvlb) {
		glowDvlb = DVLB_ParseFile((u32 *)glow_shbin, glow_shbin_size); if (!glowDvlb) return false;
		shaderProgramInit(&glowProg); shaderProgramSetVsh(&glowProg, &glowDvlb->DVLE[0]); glowUMvp = shaderInstanceGetUniformLocation(glowProg.vertexShader, "mvp");
	}
	if (mtnAlign4(mtnDynUsed) + n * 20 > MTN_DYN_MAX) return false; // 18 vertices per term at most, 4-vertex aligned
	C2D_Flush();
	static C3D_Mtx proj; Mtx_Ortho(&proj, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true); // as plat_tris into a target
	RtSlot &s = rts[src]; C3D_Tex &nz = fxtex[noiseTex].tex; const float W = (float)rts[rtCur].w, H = (float)rts[rtCur].h, sh = (float)s.h;
	C3D_BindProgram(&glowProg); C3D_SetAttrInfo(&texAttr); C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, glowUMvp, &proj);
	C3D_CullFace(GPU_CULL_NONE); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e0 = C3D_GetTexEnv(0);
	C3D_TexEnvSrc(e0, C3D_Both, GPU_TEXTURE0, GPU_TEXTURE1, (GPU_TEVSRC)0);
	C3D_TexEnvOpRgb(e0, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_R, (GPU_TEVOP_RGB)0);
	C3D_TexEnvOpAlpha(e0, GPU_TEVOP_A_SRC_ALPHA, GPU_TEVOP_A_SRC_R, (GPU_TEVOP_A)0);
	C3D_TexEnvFunc(e0, C3D_Both, GPU_MODULATE);
	C3D_TexEnv *e1 = C3D_GetTexEnv(1);
	C3D_TexEnvSrc(e1, C3D_Both, GPU_PREVIOUS, GPU_CONSTANT, (GPU_TEVSRC)0); C3D_TexEnvFunc(e1, C3D_Both, GPU_MODULATE);
	C3D_TexSetFilter(&s.tex, GPU_LINEAR, GPU_LINEAR); C3D_TexSetWrap(&s.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE); C3D_TexBind(0, &s.tex);
	C3D_TexSetFilter(&nz, GPU_LINEAR, GPU_LINEAR); C3D_TexBind(1, &nz);
	const float uMax = (float)s.w / (float)s.tex.width, ih = 1.0f / (float)s.tex.height;
	for (int k = 0; k < n; k++) {
		if (k == 0) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
		else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE);
		C3D_TexEnvColor(C3D_GetTexEnv(1), (u32)(fminf(fmaxf(weight[k], 0.f), 1.f) * 255.f + 0.5f) * 0x01010101u); // fetched each time: that marks the stage for upload
		const float off = offY[k];
		float y1 = H * (0.5f / sh - off), y2 = H * ((sh - 0.5f) / sh - off); // the source row is clamped above y1 and below y2
		y1 = fminf(fmaxf(y1, 0.f), H); y2 = fminf(fmaxf(y2, y1), H);
		const float ys[4] = {0.f, y1, y2, H};
		mtnDynUsed = mtnAlign4(mtnDynUsed); Vtx3 *dst = mtnDyn[mtnDynFrame] + mtnDynUsed; int nv = 0;
		for (int q = 0; q < 3; q++) {
			const float a = ys[q], b = ys[q + 1]; if (b <= a) continue;
			auto row = [&](float y) { return q == 0 ? 0.5f : q == 2 ? sh - 0.5f : (y / H + off) * sh; }; // source row (texel centre units from the image top)
			const float va = 1.0f - row(a) * ih, vb = 1.0f - row(b) * ih, na = 1.0f - (a / H * 0.5f + ease), nb = 1.0f - (b / H * 0.5f + ease);
			const Vtx3 tl = {0.f, a, 0.f, 0.f, va, 0.f, na, 0.f, 1.f}, tr = {W, a, 0.f, uMax, va, 1.f, na, 0.f, 1.f}, bl = {0.f, b, 0.f, 0.f, vb, 0.f, nb, 0.f, 1.f}, br = {W, b, 0.f, uMax, vb, 1.f, nb, 0.f, 1.f};
			dst[nv++] = tl; dst[nv++] = tr; dst[nv++] = bl; dst[nv++] = tr; dst[nv++] = br; dst[nv++] = bl;
		}
		GSPGPU_FlushDataCache(dst, sizeof(Vtx3) * nv);
		mtnDynUsed += nv;
		mtnDraw(dst, sizeof(Vtx3), 3, 0x210, nv);
	}
	C3D_TexSetWrap(&nz, GPU_REPEAT, GPU_REPEAT);
	blendNormal();
	C2D_Prepare(); depth2D();
	return true;
}
static float rtDesatK = -1.f; // >= 0: the desaturation TEV (plat_rt_desat) instead of texture * vertex colour
static const float *rtGradeTGO = nullptr; // with rtDesatK: three more stages, the Approximate colour grade's t, g, o (plat_rt_blit_grade)
static void rtTrisImpl(int rt, const PVtx *v, int n, bool linear, bool replace, int mask) {
	if (rt < 0 || rt >= RT_MAX || !rts[rt].used || rtCur == rt || n < 3 || !mtnInit()) return;
	if (mtnAlign4(mtnDynUsed) + n > MTN_DYN_MAX) return;
	mtnDynUsed = mtnAlign4(mtnDynUsed);
	C2D_Flush();
	if (!triProjInit) { Mtx_OrthoTilt(&triProj, 0.0f, 400.0f, 240.0f, 0.0f, 1.0f, -1.0f, true); triProjInit = true; } // citro2d's scene projection
	static C3D_Mtx rtProj; // a render target (not linked to a screen): citro2d's plain untilted ortho over the target texture
	if (rtCur >= 0) Mtx_Ortho(&rtProj, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true); // exactly citro2d C2D_SceneSize for a texture target (Mtx_OrthoTilt here drew the triangles transposed)
	C3D_Tex *t = &rts[rt].tex;
	Vtx3 *dst = mtnDyn[mtnDynFrame] + mtnDynUsed;
	for (int i = 0; i < n; i++) {
		float x = v[i].x, y = v[i].y; ZOOM_XY(x, y);
		float px = curVX + x * curScale, py = curVY + y * curScale; if (rtCur < 0) fitPoint(px, py);
		dst[i] = {px, py, 0.0f, v[i].u / (float)t->width, 1.0f - v[i].v / (float)t->height, v[i].r, v[i].g, v[i].b, v[i].a};
	}
	GSPGPU_FlushDataCache(dst, sizeof(Vtx3) * n);
	mtnDynUsed += n;
	C3D_BindProgram(&texProg); C3D_SetAttrInfo(&texAttr);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, texUMvp, rtCur >= 0 ? &rtProj : &triProj);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_DepthTest(false, GPU_ALWAYS, (GPU_WRITEMASK)((mask & 1 ? GPU_WRITE_RED : 0) | (mask & 2 ? GPU_WRITE_GREEN : 0) | (mask & 4 ? GPU_WRITE_BLUE : 0) | (mask & 8 ? GPU_WRITE_ALPHA : 0)));
	if (replace) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA); // XNA BlendState.AlphaBlend (premultiplied)
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e = C3D_GetTexEnv(0); // the target is premultiplied: texture * vertex colour
	if (rtDesatK >= 0.f) { // plat_rt_desat: stage 0 tex * 0.5 + 0.5, stage 1 DOT3_RGB against 0.5 + w / 2 (= grey), stage 2 INTERPOLATE(grey, tex, k); alpha = the texture's
		auto c8 = [](float v) { return (u32)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
		C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_CONSTANT, GPU_CONSTANT); C3D_TexEnvFunc(e, C3D_RGB, GPU_MULTIPLY_ADD); C3D_TexEnvColor(e, 0xFF808080u);
		C3D_TexEnvSrc(e, C3D_Alpha, GPU_TEXTURE0, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
		C3D_TexEnv *e1 = C3D_GetTexEnv(1);
		C3D_TexEnvSrc(e1, C3D_RGB, GPU_PREVIOUS, GPU_CONSTANT, (GPU_TEVSRC)0); C3D_TexEnvFunc(e1, C3D_RGB, GPU_DOT3_RGB); C3D_TexEnvColor(e1, 0xFF000000u | c8(0.5f + 0.11f * 0.5f) << 16 | c8(0.5f + 0.59f * 0.5f) << 8 | c8(0.5f + 0.3f * 0.5f));
		C3D_TexEnvSrc(e1, C3D_Alpha, GPU_TEXTURE0, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(e1, C3D_Alpha, GPU_REPLACE);
		C3D_TexEnv *e2 = C3D_GetTexEnv(2);
		C3D_TexEnvSrc(e2, C3D_RGB, GPU_PREVIOUS, GPU_TEXTURE0, GPU_CONSTANT); C3D_TexEnvFunc(e2, C3D_RGB, GPU_INTERPOLATE); C3D_TexEnvColor(e2, 0xFF000000u | c8(rtDesatK) * 0x010101u);
		C3D_TexEnvSrc(e2, C3D_Alpha, GPU_TEXTURE0, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(e2, C3D_Alpha, GPU_REPLACE);
		if (rtGradeTGO) for (int s = 0; s < 3; s++) { // stage 3 previous - t, stage 4 previous * g / 2, scaled by 2, stage 5 previous + o (each stage clamps)
			const float *v = rtGradeTGO + 3 * s; const float m = s == 1 ? 0.5f : 1.f;
			C3D_TexEnv *es = C3D_GetTexEnv(3 + s);
			C3D_TexEnvSrc(es, C3D_RGB, GPU_PREVIOUS, GPU_CONSTANT, (GPU_TEVSRC)0); C3D_TexEnvFunc(es, C3D_RGB, s == 0 ? GPU_SUBTRACT : s == 1 ? GPU_MODULATE : GPU_ADD);
			C3D_TexEnvSrc(es, C3D_Alpha, GPU_PREVIOUS, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(es, C3D_Alpha, GPU_REPLACE);
			C3D_TexEnvColor(es, 0xFF000000u | c8(v[2] * m) << 16 | c8(v[1] * m) << 8 | c8(v[0] * m));
			if (s == 1) C3D_TexEnvScale(es, C3D_RGB, GPU_TEVSCALE_2);
		}
	} else {
	C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, (GPU_TEVSRC)0);
	C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
	}
	C3D_TexSetFilter(t, linear ? GPU_LINEAR : GPU_NEAREST, linear ? GPU_LINEAR : GPU_NEAREST);
	C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	C3D_TexBind(0, t);
	mtnDraw(dst, sizeof(Vtx3), 3, 0x210, n);
	blendNormal();
	C2D_Prepare(); // citro2d re-binds its shader, attributes and texenv
	depth2D();
}
void plat_rt_tris(int rt, const PVtx *v, int n, bool linear) { rtTrisImpl(rt, v, n, linear, false, 15); }
void plat_rt_tris_replace(int rt, const PVtx *v, int n, int mask) { rtTrisImpl(rt, v, n, false, true, mask); }
// ColorGrade through the fragment lighting unit (see platform.h). One pass per channel: the light vector is the channel's axis, the D0 LUT is that channel's curve, the lit (secondary) colour goes to
// the channel only (colour write mask).
int g_gradeVar = 0; // debug autorun `gradevar N`: lighting configuration variants for the probe
static DVLB_s *gradeDvlb = nullptr; static shaderProgram_s gradeProg; static int gradeUMvp = -1, gradeUQuat = -1; static bool gradeReady = false, gradeFailed = false;
static C3D_LightEnv gradeEnv; static C3D_Light gradeLight;
static C3D_LightLut gradeLuts[6]; static float gradeRaw[2][768]; static bool gradeLutsSet = false; // the six converted tables (channel x half) of the curves in gradeRaw
static bool gradeInit() {
	if (gradeReady) return true;
	if (gradeFailed || !mtnInit()) return false;
	gradeDvlb = DVLB_ParseFile((u32 *)grade_shbin, grade_shbin_size);
	if (!gradeDvlb) { gradeFailed = true; return false; }
	shaderProgramInit(&gradeProg); shaderProgramSetVsh(&gradeProg, &gradeDvlb->DVLE[0]);
	gradeUMvp = shaderInstanceGetUniformLocation(gradeProg.vertexShader, "mvp"); gradeUQuat = shaderInstanceGetUniformLocation(gradeProg.vertexShader, "quat");
	C3D_LightEnvInit(&gradeEnv);
	C3D_Material mtl = {{0, 0, 0}, {0, 0, 0}, {1, 1, 1}, {0, 0, 0}, {0, 0, 0}}; C3D_LightEnvMaterial(&gradeEnv, &mtl);
	C3D_LightEnvBumpMode(&gradeEnv, GPU_BUMP_AS_TANG); C3D_LightEnvBumpSel(&gradeEnv, 0); C3D_LightEnvBumpNormalZ(&gradeEnv, true);
	C3D_LightInit(&gradeLight, &gradeEnv);
	gradeLight.diffuse[0] = gradeLight.diffuse[1] = gradeLight.diffuse[2] = 0.f; gradeLight.specular0[0] = gradeLight.specular0[1] = gradeLight.specular0[2] = 1.f; gradeLight.specular1[0] = gradeLight.specular1[1] = gradeLight.specular1[2] = 0.f;
	gradeLight.flags |= C3DF_Light_MatDirty;
	C3D_LightEnable(&gradeLight, true);
	gradeReady = true; return true;
}
bool plat_rt_grade_lut(int src, const float *rawP, const float *rawM) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src || !gradeInit()) return false;
	if (mtnAlign4(mtnDynUsed) + 6 > MTN_DYN_MAX) return false;
	mtnDynUsed = mtnAlign4(mtnDynUsed);
	C2D_Flush();
	static C3D_Mtx gProj; Mtx_Ortho(&gProj, 0.0f, (float)rts[rtCur].tex.width, (float)rts[rtCur].tex.height, 0.0f, 1.0f, -1.0f, true);
	C3D_Tex *t = &rts[src].tex; const RtSlot &r = rts[src], &d = rts[rtCur];
	Vtx3 *dst = mtnDyn[mtnDynFrame] + mtnDynUsed;
	const float w = (float)d.w, h = (float)d.h, sw = (float)r.w, sh = (float)r.h; // 1:1 texels over the whole destination
	const float px[6] = {0, w, 0, w, w, 0}, py[6] = {0, 0, h, 0, h, h}, pu[6] = {0, sw, 0, sw, sw, 0}, pv[6] = {0, 0, sh, 0, sh, sh};
	for (int i = 0; i < 6; i++) dst[i] = {px[i], py[i], 0.0f, pu[i] / (float)t->width, 1.0f - pv[i] / (float)t->height, 1.f, 1.f, 1.f, 1.f};
	GSPGPU_FlushDataCache(dst, sizeof(Vtx3) * 6);
	mtnDynUsed += 6;
	C3D_BindProgram(&gradeProg); C3D_SetAttrInfo(&texAttr);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, gradeUMvp, &gProj);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *e = C3D_GetTexEnv(0);
	C3D_TexEnvSrc(e, C3D_RGB, GPU_FRAGMENT_SECONDARY_COLOR, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(e, C3D_RGB, GPU_REPLACE);
	C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, (GPU_TEVSRC)0, (GPU_TEVSRC)0); C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE); C3D_TexEnvColor(e, 0xFFFFFFFFu);
	C3D_TexSetFilter(t, GPU_NEAREST, GPU_NEAREST); C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	C3D_TexBind(0, t);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, gradeUQuat, 0.f, 0.f, 0.f, 1.f);
	C3D_LightEnvBumpMode(&gradeEnv, GPU_BUMP_AS_BUMP); C3D_LightEnvBumpNormalZ(&gradeEnv, true); // GPU_BUMP_AS_BUMP is the hardware's normal-map mode; AS_TANG ignores the texture as a normal
	C3D_LightEnvBind(&gradeEnv);
	if (!gradeLutsSet || memcmp(gradeRaw[0], rawP, sizeof gradeRaw[0]) || memcmp(gradeRaw[1], rawM, sizeof gradeRaw[1])) { // the curves changed: convert them again
		gradeLutsSet = true; memcpy(gradeRaw[0], rawP, sizeof gradeRaw[0]); memcpy(gradeRaw[1], rawM, sizeof gradeRaw[1]);
		for (int c = 0; c < 3; c++) for (int half = 0; half < 2; half++) {
			const float *raw = half ? rawM : rawP;
			static float data[512];
			for (int i = 0; i < 256; i++) { data[i] = raw[c * 256 + i]; data[256 + i] = i < 255 ? raw[c * 256 + i + 1] - raw[c * 256 + i] : 0.f; }
			LightLut_FromArray(&gradeLuts[c * 2 + half], data);
		}
	}
	for (int c = 0; c < 3; c++) for (int half = 0; half < 2; half++) { // half 0: the +axis light (levels >= 128), replaces the channel; half 1: the -axis light (levels <= 127), added
		C3D_LightEnvLut(&gradeEnv, GPU_LUT_D0, GPU_LUTINPUT_LN, true, &gradeLuts[c * 2 + half]);
		const float sgn = half ? -1.f : 1.f; C3D_FVec pos = FVec4_New(c == 0 ? sgn : 0.f, c == 1 ? sgn : 0.f, c == 2 ? sgn : 0.f, 0.f); C3D_LightPosition(&gradeLight, &pos);
		if (half) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE); else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
		C3D_DepthTest(false, GPU_ALWAYS, (GPU_WRITEMASK)(1 << c));
		mtnDraw(dst, sizeof(Vtx3), 3, 0x210, 6);
	}
	C3D_LightEnvBind(nullptr);
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
	blendNormal();
	C2D_Prepare(); depth2D();
	return true;
}
void plat_rt_desat(int src, float k) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur < 0 || rtCur == src) return;
	const RtSlot &d = rts[rtCur]; float w = (float)d.w / (d.unit ? 1.f : (float)d.w / (float)VIEW_W) , h = (float)d.h / (d.unit ? 1.f : (float)d.w / (float)VIEW_W); // game units covering the whole target
	const RtSlot &r = rts[src]; float sw = (float)r.w, sh = (float)r.h;
	PVtx q[6]; auto V = [&](int i, float x, float y, float u, float v) { q[i] = {x - d.ox, y - d.oy, u, v, 1.f, 1.f, 1.f, 1.f}; };
	V(0, 0, 0, 0, 0); V(1, w, 0, sw, 0); V(2, 0, h, 0, sh); V(3, w, 0, sw, 0); V(4, w, h, sw, sh); V(5, 0, h, 0, sh);
	rtDesatK = k; rtTrisImpl(src, q, 6, false, true, 15); rtDesatK = -1.f;
}
bool plat_rt_blit_grade(int src, float x, float y, float w, float h, bool flipX, float k, const float t[3], const float g[3], const float o[3]) {
	if (src < 0 || src >= RT_MAX || !rts[src].used || rtCur == src || !mtnInit() || mtnAlign4(mtnDynUsed) + 6 > MTN_DYN_MAX) return false;
	const RtSlot &r = rts[src]; const float u0 = flipX ? (float)r.w : 0.f, u1 = flipX ? 0.f : (float)r.w, sh = (float)r.h;
	PVtx q[6]; auto V = [&](int i, float px, float py, float u, float v) { q[i] = {px, py, u, v, 1.f, 1.f, 1.f, 1.f}; };
	V(0, x, y, u0, 0); V(1, x + w, y, u1, 0); V(2, x, y + h, u0, sh); V(3, x + w, y, u1, 0); V(4, x + w, y + h, u1, sh); V(5, x, y + h, u0, sh);
	float tgo[9]; for (int c = 0; c < 3; c++) tgo[c] = t[c], tgo[3 + c] = g[c], tgo[6 + c] = o[c];
	rtDesatK = k; rtGradeTGO = tgo; rtTrisImpl(src, q, 6, false, false, 15); rtDesatK = -1.f; rtGradeTGO = nullptr;
	return true;
}

void plat3d_end() {
	if (!mtnReady) return;
	C3D_CullFace(GPU_CULL_NONE);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
	C2D_Prepare();            // citro2d re-binds its shader, attributes and texenv
	if (rtCur >= 0) { C2D_SceneBegin(rts[rtCur].tgt); C2D_ViewReset(); } // back to the full target; 2D draws in submission order
	else { C2D_SceneBegin(topTarget); applyFitView(); }
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
}

static bool loadFontTex() {
	FILE *f = openTexture("gfx/font.t3x");
	if (!f) return false;
	Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &fontTex, nullptr, false);
	fclose(f);
	if (!t3x) return false;
	Tex3DS_TextureFree(t3x);
	C3D_TexSetFilter(&fontTex, GPU_LINEAR, GPU_LINEAR);
	return true;
}

static bool loadFontHiTex() {
	FILE *f = openTexture("gfx/font_hi.t3x");
	if (!f) return false;
	Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &fontHiTex, nullptr, false);
	fclose(f);
	if (!t3x) return false;
	Tex3DS_TextureFree(t3x);
	C3D_TexSetFilter(&fontHiTex, GPU_LINEAR, GPU_LINEAR);
	return true;
}

// A page that the boot or a map start needs and cannot make resident is a hard error, never an invisible drop: the first failure is kept here, boot reports it as assetError and the
// main loop stops the game on the error screen (fatalConsole). The only memory that is given back first is the SFX cache (decoded samples, re-read from the pack on demand):
// plat_snd_cache_trim. An on-demand load (pagesDemand) is the exception, see there.
static char g_gfxError[240] = "";
static void gfxFail(const char *fmt, ...) {
	char b[240]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
	plat_log("GFX ERROR: %s\n", b);
	if (!g_gfxError[0]) snprintf(g_gfxError, sizeof g_gfxError, "%s", b);
}
static bool roomFallback(); static bool pageWanted(int i, int phase);
static bool loadAtlasPage(int i, bool fatal = true) {
	if (pageRes[i]) return true;
	char path[64]; snprintf(path, sizeof path, "gfx/page%d.t3x", i);
	if (pageGroup[i] == 1 && menuRestore(path, pages[i])) {
		C3D_TexSetFilter(&pages[i], GPU_NEAREST, GPU_NEAREST);
		pageRes[i] = true;
		return true;
	}
	for (int attempt = 0; attempt < 3; attempt++) {
		FILE *f = openTexture(path);
		if (!f) { gfxFail("%s is missing.", path); return false; }
		Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &pages[i], nullptr, false);
		fclose(f);
		if (t3x) {
			Tex3DS_TextureFree(t3x);
			if (pageGroup[i] == 1) menuKeep(path, pages[i]);
			C3D_TexSetFilter(&pages[i], GPU_NEAREST, GPU_NEAREST);
			pageRes[i] = true;
			return true;
		}
		size_t freed = attempt == 0 ? plat_snd_cache_trim() : 0;
		plat_log("atlas page %d import FAILED (linear free %uK)%s\n", i, (unsigned)(linearSpaceFree() >> 10), freed ? ": SFX cache trimmed, retrying" : "");
		if (!freed && !roomFallback()) break;
		if (!pageWanted(i, 1) && pageGroup[i] == 2) return true; // room mode: this page is not needed by the current room
	}
	if (fatal && pageGroup[i] == 4) plat_log("Play as Badeline: art page %d not loaded (linear free %uK)\n", i, (unsigned)(linearSpaceFree() >> 10)); // group 4 is optional art: the player is then not drawn, never a fatal stop
	else if (fatal) gfxFail("Not enough memory for graphics\npage %d (%d rows, area %d): %uK linear\nmemory free.", i, pageH[i] > 0 ? pageH[i] : 1024, pageArea, (unsigned)(linearSpaceFree() >> 10));
	return false;
}
// The linear heap cannot hold the whole atlas plus a map's style pages or the Overworld's mountain, so the atlas pages are grouped by use (pagegroups.txt, written by
// tools/convert.py): common pages stay resident, the Overworld-only pages (checkpoint art, file select, journal) and the gameplay-only pages swap with the phase.
// Sprites on a page that is not resident are not drawn (pageOk), like pages beyond pageLimit.
static int pagePhase = -1;
// Per-room residency (roomres.txt, tools/convert.py Packer.page_rooms): a map whose area pages do not fit the free linear heap (Summit, Farewell on an original 3DS) runs in room mode: a page that
// is needed only in some rooms of the map (roomMask holds that map's room bits) is resident only while one of those rooms runs; shared pages and every page without room data stay resident for the map.
struct PageRoom { int map; u32 w[8]; };   // up to 256 rooms of one map
static std::vector<PageRoom> pageRooms[MAX_PAGES];
static int pageMapIdx = -1, pageRoom = -1; static bool roomMode = false;
static bool pageRoomSel(int i, bool *wanted) { // the page has room data for the running map: *wanted = needed in the current room
	for (const PageRoom &r : pageRooms[i]) if (r.map == pageMapIdx) { *wanted = pageRoom >= 0 && pageRoom < 256 && ((r.w[pageRoom >> 5] >> (pageRoom & 31)) & 1); return true; }
	return false;
}
static bool pageBadeline = false; // Assists.PlayAsBadeline (the player's Sprite.Mode is MadelineAsBadeline): the group 4 pages are resident
static bool pageWanted(int i, int phase) { // gameplay pages (group 2) are loaded per area: mask bit = area
	if (pageGroup[i] == 0) return true;
	if (pageGroup[i] == 4) return phase == 1 && pageBadeline;
	if (phase == 0) return pageGroup[i] == 1;
	if (!(pageGroup[i] == 2 && pageArea >= 0 && pageArea < 32 && ((pageMask[i] >> pageArea) & 1))) return false;
	bool w; if (roomMode && pageRoomSel(i, &w)) return w;
	return true;
}
// With -DPAGE_PREFETCH or -DWORKERS_CORE2 the background loader also carries gameplay pages. Everything that loads or frees pages first lets it finish and takes its pages over (pgDrain), so those paths see
// the same state as without it: only the main thread allocates, frees and marks a page resident, and the loader writes only into a page that no draw can sample yet. The portrait loader also runs without those switches.
static void pgDrain();
static bool roomFallback() { // an import failed: when the map has room data it runs in room mode from now on (the pages its current room does not need are freed); false = nothing to gain
	if (roomMode || pagePhase != 1 || pageMapIdx < 0) return false;
	bool any = false;
	for (int i = 0; i < pageCount; i++) { bool w; if (pageGroup[i] == 2 && pageRoomSel(i, &w)) { any = true; break; } }
	if (!any) return false;
	pgDrain();
	roomMode = true; plat_log("map %d: out of linear memory (%uK free): room mode\n", pageMapIdx, (unsigned)(linearSpaceFree() >> 10));
	for (int i = 0; i < pageCount; i++) if (pageRes[i] && !pageWanted(i, 1)) { C3D_TexDelete(&pages[i]); pageRes[i] = false; }
	return true;
}
// The linear heap fragments: 4 MB style pages need contiguous blocks. A map start therefore frees what it does not need first (the previous map's style pages and the gameplay pages of other areas),
// then the style pages are imported (plat_style_pages, the largest blocks) and only then the area's atlas pages, tallest first (pagesCommit).
static bool pagesPending = false;
static void styleFree();
static inline double ms(u64 ticks) { return ticks * 1000.0 / SYSCLOCK_ARM11; }
static struct ChapterLoad {
	int map;
	double setup, data, graphics, room;
} chapterLoads[8];
static unsigned chapterCountLogged = 0, loadSerial = 0, perfFrame = 0;
static int loadingMap = -1;
static u64 slotStart = 0;
static double slotPeakMs = 0;
float plat_slot_timer(bool begin) {
	if (begin) { slotStart = svcGetSystemTick(); ++loadSerial; return 0.f; }
	double elapsed = ms(svcGetSystemTick() - slotStart);
	slotStart = 0;
	if (elapsed > slotPeakMs) slotPeakMs = elapsed;
	return (float)(elapsed / 1000.);
}
extern const char *game_perf_phase();
PerfScene perfScene() {
	return {perfFrame, loadSerial, loadingMap >= 0 ? loadingMap : pagePhase == 1 ? pageMapIdx : -1,
	        pagePhase == 1 && loadingMap < 0 ? pageRoom : -1,
	        loadingMap >= 0 ? "chapter_load" : slotStart ? "slot_load" : game_perf_phase()};
}
void plat_load_mark(int map, int stage) {
	if (stage < 0) { loadingMap = -1; return; }
	if (stage == 0) { loadingMap = map; ++loadSerial; }
	plat_snd_pump_ready();
	static u64 last;
	const u64 now = svcGetSystemTick();
	ChapterLoad &sample = chapterLoads[chapterCountLogged % 8];
	double elapsed = ms(now - last);
	last = now;
	if (stage == 0) sample.map = map;
	if (stage == 1) sample.setup = elapsed;
	if (stage == 2) sample.data = elapsed;
	if (stage == 3) sample.graphics = elapsed;
	if (stage == 4) { sample.room = elapsed; ++chapterCountLogged; loadingMap = -1; }
}
static bool pageDemandFailed[MAX_PAGES]; // pagesDemand: the on-demand load of this page failed since the last map start (not tried again every frame; cleared by plat_style_pages)
static bool pgBusy(int i);
static void pagesRelease(int phase) {
	// A wanted texture already owns its allocation. Let the worker finish it
	// alongside map parsing. Drain before freeing any in-flight page.
	if (phase != 1) pgDrain();
	else for (int i = 0; i < pageCount; ++i)
		if (pgBusy(i) && !pageWanted(i, phase)) { pgDrain(); break; }
	styleFree(); // the title mountain never uses the previous chapter’s backgrounds
	for (int i = 0; i < pageCount; i++) { pageWant[i] = false; if (!pageWanted(i, phase) && pageRes[i]) { C3D_TexDelete(&pages[i]); pageRes[i] = false; } }
}
static bool pgShare(int i); // -DWORKERS_CORE2 on a New 3DS: hand page i to the loader on the second core (false: load it here)
static bool pagesCommit(int phase) { // true = every wanted page is resident; a failure is recorded in g_gfxError (the main loop stops on it)
	pgDrain();
	bool all = true; bool tried[MAX_PAGES] = {}; int order[MAX_PAGES], n = 0;
	for (int h = 1024; h >= 64; h >>= 1)
		for (int i = 0; i < pageCount; i++) if (pageWanted(i, phase) && !pageRes[i] && (pageH[i] > 0 ? pageH[i] : 1024) == h) order[n++] = i;
	for (int k = 0; k < n; k++) { const int i = order[k]; if (k + 1 < n && pgShare(i)) continue; plat_snd_pump_ready(); tried[i] = true; if (!loadAtlasPage(i)) all = false; } // shared: the second core takes this one while the next loads here
	pgDrain();
	for (int i = 0; i < pageCount; i++) if (pageWanted(i, phase) && !pageRes[i] && !tried[i]) { if (!loadAtlasPage(i)) all = false; } // a stored height that is not a power of two, or the second core's load failed
	pagesPending = false;
	memLog(phase == 0 ? "pages: overworld" : "pages: gameplay");
	return all;
}
void plat_pages_phase(int phase) { // 0: Overworld (title, menus, chapter select), 1: a level / cutscene scene
	if (pagePhase == phase) return;
	pagePhase = phase;
	pagesRelease(phase);
	if (phase == 1) pagesPending = true;
	else {
		pagesCommit(0);
		plat_prefetch_ambience("event:/ui/main/savefile_begin");
	}
}
// Group 3 pages (dialogue portraits, tools/convert.py Packer.PAGE_GROUP) are never part of a phase: pagesDemand loads the page a portrait is drawn from, and the textbox calls this when it closes
// Background load of the group 3 pages. libctru's linearAlloc is NOT thread safe (no locks in linear.o), so the main thread owns every allocation: the worker only does the SD read and
// the LZ11 decode. Format 6 gives us the width (1024) and pagegroups.txt gives us
// the height, so allocate on the main thread and check the header on the worker.
// One open per page, no second round trip through the frame loop to start decoding.
enum { PG_NONE = 0, PG_DECQ, PG_DEC, PG_DONE, PG_FAIL };
static volatile int pgSt[MAX_PAGES];
static bool pgNoAsync[MAX_PAGES];
static u64 pgT0[MAX_PAGES];
static LightLock pgLock; static LightSemaphore pgSem; static Thread pgThread = nullptr; static bool pgInit = false; static int pgQ[64]; static unsigned pgHead = 0, pgTail = 0;
static void pgPush(int i) { LightLock_Lock(&pgLock); pgQ[pgTail++ & 63] = i; LightLock_Unlock(&pgLock); LightSemaphore_Release(&pgSem, 1); }
// Both profiles use the same atlas coordinates. The resident common sheet
// gives an allocation hint; pgHeader checks each actual file before decode.
static GPU_TEXCOLOR pageFormat() {
	return pageRes[0] && pages[0].fmt == GPU_RGBA4 ? GPU_RGBA4 : GPU_RGBA8;
}
static u32 pageBytes(int i) {
	return (pageFormat() == GPU_RGBA4 ? 2048u : 4096u) * (pageH[i] > 0 ? pageH[i] : 1024);
}
static bool pgHeader(FILE *f, int i) { // tex3ds header: u16 numSubTextures, u8 (w_log2-3 | (h_log2-3) << 3 | type << 6), u8 format, u8 mipmaps, 12 bytes per subtexture (stream at offset 17 for one), then the compressed data
	u8 h[21]; if (!f || fread(h, 1, 21, f) != 21) return false;
	unsigned ns = h[0] | (h[1] << 8), wl = h[2] & 7, hl = (h[2] >> 3) & 7; bool cube = (h[2] >> 6) & 1;
	if (ns != 1 || cube || h[3] != pageFormat() || h[4] != 0 || (h[17] != 0x11 && h[17] != 0x10)) return false; // One LZ10/LZ11 texture without mipmaps
	u32 sz = h[18] | (h[19] << 8) | (h[20] << 16);
	return wl == 7 && (8 << hl) == pageH[i] && sz == pageBytes(i);
}
// Only the page worker touches this cache until pgDrain at shutdown.
// Keep the two decoded common gameplay sheets outside the linear heap.
static void *sharedPixels[MAX_PAGES] = {};
static unsigned sharedBytes = 0, sharedHits = 0;
static LightEvent warmDone;
static bool warmQueued = false;
static unsigned warmSheets = 0;
static bool decodeSheet(int i, const char *path, void *dst, u32 bytes) {
	FILE *f = openTexture(path);
	bool ok = pgHeader(f, i) && fseek(f, 17, SEEK_SET) == 0 &&
	          decompress(dst, bytes, decompressCallback_Stdio, f, 0);
	if (f) fclose(f);
	return ok;
}
// Decode directly into the existing heap cache. No GPU or linear allocations on the worker.
static void warmSharedSheets() {
	for (int i = 0; i < pageCount; ++i) {
		if (pageGroup[i] != 2 || pageMask[i] != 0x7ff || sharedPixels[i]) continue;
		const u32 bytes = pageBytes(i);
		if (sharedBytes + bytes > (6u << 20)) continue;
		void *copy = malloc(bytes);
		if (!copy) break;
		char path[64]; snprintf(path, sizeof path, "gfx/page%d.t3x", i);
		if (!decodeSheet(i, path, copy, bytes)) { free(copy); continue; }
		sharedPixels[i] = copy;
		sharedBytes += bytes;
		++warmSheets;
	}
}
static bool loadWorkerPage(int i, const char *path, u32 bytes) {
	if (sharedPixels[i]) {
		memcpy(pages[i].data, sharedPixels[i], bytes);
		++sharedHits;
		return true;
	}
	bool ok = decodeSheet(i, path, pages[i].data, bytes);
	if (ok && pgOnCore2 && __ctru_heap_size >= (62u << 20) && pageGroup[i] == 2 &&
	    pageMask[i] == 0x7ff && sharedBytes + bytes <= (6u << 20)) {
		if (void *copy = malloc(bytes)) {
			memcpy(copy, pages[i].data, bytes);
			sharedPixels[i] = copy;
			sharedBytes += bytes;
		}
	}
	return ok;
}

static void pgWorker(void *) {
	for (;;) {
		LightSemaphore_Acquire(&pgSem, 1);
		LightLock_Lock(&pgLock); int i = pgQ[pgHead++ & 63]; LightLock_Unlock(&pgLock);
		if (i == -3) { warmSharedSheets(); LightEvent_Signal(&warmDone); continue; }
		if (i == -2) {
			prefetchedMap = readAsset(pendingMap, &prefetchedSize);
			LightEvent_Signal(&mapReady);
			continue;
		}
		if (i < 0) return;
		pgSt[i] = PG_DEC;
		char path[64]; snprintf(path, sizeof path, "gfx/page%d.t3x", i);
		const u32 bytes = pageBytes(i);
		bool ok = loadWorkerPage(i, path, bytes);
		if (pgOnCore2 && ok) ok = R_SUCCEEDED(GSPGPU_FlushDataCache(pages[i].data, bytes));
		__dmb(); pgSt[i] = ok ? PG_DONE : PG_FAIL;
	}
}
static bool pgStart() { // the loader thread, made on first use; false: there is none (the synchronous paths do the work)
	if (!pgInit) {
		pgInit = true; LightLock_Init(&pgLock); LightSemaphore_Init(&pgSem, 0, 64);
		s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		pgThread = workerCreate(pgWorker, 32 * 1024, prio + 1 > 0x3F ? 0x3F : prio + 1, &pgOnCore2); // below the game thread
	}
	return pgThread != nullptr;
}
void plat_warm_shared_pages() {
#ifdef WORKERS_CORE2
	if (warmQueued || pagePhase != 0 || !g_isNew3DS || __ctru_heap_size < (62u << 20)) return;
	if (!pgStart() || !pgOnCore2) return;
	LightEvent_Init(&warmDone, RESET_ONESHOT);
	warmQueued = true;
	pgPush(-3);
#endif
}
static bool pgRequest(int i) {
	int h = pageH[i];
	if (h < 8 || h > 1024 || (h & (h - 1)) || !C3D_TexInit(&pages[i], 1024, h, pageFormat())) return false;
	pgT0[i] = svcGetSystemTick(); pgSt[i] = PG_DECQ; pgPush(i);
	return true;
}
// Load shared sheets first, then small area sheets during the chapter/continue wipe.
// Only use the spare core. Keep space for the mountain and transition targets.
void plat_prepare_chapter(int area, const char *map) {
#ifdef WORKERS_CORE2
	if (pagePhase != 0 || !g_isNew3DS || !pgStart() || !pgOnCore2) return;
	u32 budget = 9u << 20;
	if (area < 0 || area > 10) return;
	if (!*pendingMap && __ctru_heap_size >= (56u << 20)) {
		snprintf(pendingMap, sizeof pendingMap, "%s.map", map);
		LightEvent_Init(&mapReady, RESET_ONESHOT);
		pgPush(-2);
	}
	for (int pass = 0; pass < 2; pass++) for (int i = 0; i < pageCount; i++) {
		if (pageGroup[i] != 2 || !(pageMask[i] & (1u << area)) || (pageMask[i] == 0x7ff) != (pass == 0)) continue;
		if (pageRes[i] || pgNoAsync[i] || pgSt[i] != PG_NONE) continue;
		const u32 bytes = pageBytes(i);
		if (pass && bytes > (2u << 20)) continue;
		if (bytes && bytes <= budget && linearSpaceFree() >= bytes + ((pass ? 10u : 6u) << 20) && pgRequest(i)) budget -= bytes;
	}
#endif
}
void plat_pages_prefetch(int page) { // a textbox opens: start loading the group 3 page its portrait art is on (no-op unless it is not resident and not queued)
	if (pagePhase != 1 || page < 0 || page >= pageCount || pageGroup[page] != 3 || pageRes[page] || pgNoAsync[page] || pgSt[page] != PG_NONE) return;
	if (!pgStart()) { pgNoAsync[page] = true; return; }
	pgRequest(page);
}
static bool pgBusy(int i) { return pgSt[i] != PG_NONE; } // PG_FAIL owns its texture until pgPoll releases it
static void pgPoll();
static u64 pageWaitTicks = 0;
static void pgWaitPage(int i) {
	const u64 start = svcGetSystemTick();
	while (pgSt[i] == PG_DECQ || pgSt[i] == PG_DEC) {
		plat_snd_pump_ready();
		svcSleepThread(200000);
	}
	pgPoll();
	pageWaitTicks += svcGetSystemTick() - start;
}
static void pgDrain() { // every request is finished and taken over when this returns
	if (!pgInit || !pgThread) return;
	pgPoll();
	for (int i = 0; i < pageCount; ++i) if (pgBusy(i)) pgWaitPage(i);
}
// Keep at most one map-start read on the second core while the main thread loads the next page.
static bool pgShare(int i) {
#ifdef WORKERS_CORE2
	if (pageGroup[i] == 1 && menuBytes) {
		char path[64]; snprintf(path, sizeof path, "gfx/page%d.t3x", i);
		if (menuFind(path)) return false;
	}
	if (!pgStart() || !pgOnCore2) return false;
	pgPoll();
	for (int k = 0; k < pageCount; k++) if (pgBusy(k)) return false; // still on the previous one
	return !pgNoAsync[i] && pgRequest(i);
#else
	(void)i; return false;
#endif
}
// -DPAGE_PREFETCH: one page at a time, only while this much stays free afterwards (render targets, sound and the next room's own pages come out of the same heap)
static const u32 PREFETCH_RESERVE = 4u << 20;
[[maybe_unused]] static int pfList[MAX_PAGES]; static int pfCount = 0, pfNext = 0;
void plat_pages_prefetch_rooms(const int *rooms, int n) {
	pfCount = pfNext = 0;
#ifdef PAGE_PREFETCH
	if (!roomMode || pagePhase != 1) return;
	const int here = pageRoom; bool in[MAX_PAGES] = {};
	for (int r = 0; r < n; r++) { pageRoom = rooms[r]; for (int i = 0; i < pageCount; i++) if (pageGroup[i] == 2 && !pageRes[i] && !in[i] && pageWanted(i, 1)) { in[i] = true; pfList[pfCount++] = i; } }
	pageRoom = here;
#else
	(void)rooms; (void)n;
#endif
}
static void pfStep() { // main thread, once a frame
#ifdef PAGE_PREFETCH
	if (pfNext >= pfCount || !roomMode || pagePhase != 1 || pagesPending) return;
	for (int k = 0; k < pageCount; k++) if (pgSt[k] != PG_NONE) return; // one at a time
	const int i = pfList[pfNext++];
	if (i >= pageCount || pageRes[i] || pgNoAsync[i]) return;
	const u32 need = pageBytes(i);
	if (linearSpaceFree() < need + PREFETCH_RESERVE || !pgStart()) return;
	plat_log("prefetch page %d (%uK, linear free %uK)\n", i, (unsigned)(need >> 10), (unsigned)(linearSpaceFree() >> 10));
	pgRequest(i);
#endif
}
static void pgPoll() { // main thread, once a frame
	if (!pgInit) return;
	for (int i = 0; i < pageCount; i++) {
		int st = pgSt[i]; __dmb(); // what the worker wrote before the state is read after it (it may run on another core)
		if (st == PG_DONE) {
			if (!pgOnCore2) C3D_TexFlush(&pages[i]); // core 2 already flushed before PG_DONE
			C3D_TexSetFilter(&pages[i], GPU_NEAREST, GPU_NEAREST); pageRes[i] = true; pgSt[i] = PG_NONE;
			if (pageGroup[i] == 1) {
				char path[64]; snprintf(path, sizeof path, "gfx/page%d.t3x", i);
				menuKeep(path, pages[i]);
			}
			plat_log("page %d loaded in background in %.1f ms\n", i, ms(svcGetSystemTick() - pgT0[i]));
		} else if (st == PG_FAIL) {
			C3D_TexDelete(&pages[i]);
			pgNoAsync[i] = true; pgSt[i] = PG_NONE; plat_log("page %d background load failed: synchronous fallback\n", i);
		}
	}
}
void plat_pages_portraits_release() {
	for (int i = 0; i < pageCount; i++) if (pageGroup[i] == 3) {
		while (pgSt[i] == PG_DECQ || pgSt[i] == PG_DEC) svcSleepThread(1000000);
		__dmb();
		if (pgSt[i] != PG_NONE) { C3D_TexDelete(&pages[i]); pgSt[i] = PG_NONE; }
		if (pageRes[i]) { C3D_TexDelete(&pages[i]); pageRes[i] = false; }
		pageDemandFailed[i] = false; pgNoAsync[i] = false;
	}
}
static bool pagesCommit(int phase);
void plat_pages_map(int map) { pfCount = pfNext = 0; pageMapIdx = map; pageRoom = -1; roomMode = false; pagesPending = true; }
void plat_pages_room(int room) { // a room is entered: in room mode swap the pages (free what the room does not need first: the heap fragments)
	pageRoom = room;
	if (!roomMode || pagePhase != 1) return;
	// When prefetch covered the entire room, no allocation or global drain is needed.
	pgPoll();
	bool ready = true;
	for (int i = 0; i < pageCount; ++i)
		if (pageWanted(i, 1) && !pageRes[i]) { ready = false; break; }
	if (ready) {
		for (int i = 0; i < pageCount; ++i)
			if (pageRes[i] && !pageWanted(i, 1)) { C3D_TexDelete(&pages[i]); pageRes[i] = false; }
		pagesPending = false;
		return;
	}
	pgDrain();
	for (int i = 0; i < pageCount; i++) if (pageRes[i] && !pageWanted(i, 1)) { C3D_TexDelete(&pages[i]); pageRes[i] = false; }
#ifdef PAGE_PREFETCH
	// Pages loaded ahead of time sit elsewhere in the linear heap than the ones loaded on entry. If a needed page does not fit between them, start again from no room page at all, as without the prefetch.
	bool fits = true; for (int i = 0; i < pageCount; i++) if (pageWanted(i, 1) && !pageRes[i] && !loadAtlasPage(i, false)) fits = false;
	if (!fits) for (int i = 0; i < pageCount; i++) if (pageRes[i] && pageGroup[i] == 2) { C3D_TexDelete(&pages[i]); pageRes[i] = false; }
#endif
	pagesCommit(1);
}
void plat_pages_badeline(bool on) { // PlayerSprite.Mode changed to / from MadelineAsBadeline (game.cpp Player::resetSprite / spawn): load or free the group 4 pages (the heap is shared with the area's pages: loads are best effort)
	if (pageBadeline == on) return;
	pgDrain();
	pageBadeline = on;
	if (pagePhase != 1) return;
	if (on) { for (int i = 0; i < pageCount; i++) if (pageGroup[i] == 4 && !pageRes[i]) loadAtlasPage(i, false); }
	else for (int i = 0; i < pageCount; i++) if (pageGroup[i] == 4 && pageRes[i]) { C3D_TexDelete(&pages[i]); pageRes[i] = false; }
}
void plat_pages_area(int area) { // the area of the map that starts (AreaData id; 10 = Farewell): the gameplay pages of other areas are freed, this area's loaded after the map's style pages
	if (pageArea == area) return;
	pageArea = area;
	if (pagePhase == 1) { pagesRelease(1); pagesPending = true; }
}
// An image drawn from a gameplay page that is not resident (the static analysis in tools/page_deps.py can miss code-driven or runtime-spawned sprites): load it before the next frame while the linear heap allows.
// A failed demand load is NOT fatal: mid-level the linear heap is shared with audio, render targets and effects and is fragmented, so a 4 MB contiguous block can be missing even when
// tools/asset_budget.py check 4 (headroom + SFX cache >= the biggest page, byte arithmetic only) passed; that check is necessary, not sufficient. Stopping the game there for an image
// the static analysis missed would turn a missing sprite into a lost run, so the image keeps not being drawn (pageOk), the failure is logged once with the first texel (which names the
// image to add to page_deps.py), and the page is tried again after the next map start. Boot and map-start loads (pagesCommit, loadPages) stay fatal.
static void pagesDemand() {
	if (pagePhase != 1) return;
	if (pagesPending) pagesCommit(1); // a map start that did not import style pages
	for (int i = 0; i < pageCount; i++) {
		if (!pageWant[i]) continue;
		pageWant[i] = false;
		if (pageRes[i]) continue;
		if (pageGroup[i] != 2 && pageGroup[i] != 3 && pageGroup[i] != 4) { // an Overworld-only page drawn during a level: the code draws an image of the wrong phase (a port bug, never loaded here)
			static bool warned[MAX_PAGES]; if (!warned[i]) { warned[i] = true; plat_log("page %d (group %d) drawn during a level, not loaded (first texel %d,%d)\n", i, pageGroup[i], pageMissX[i], pageMissY[i]); }
			continue;
		}
		if (pageDemandFailed[i]) continue;
		if (pgBusy(i) && pageGroup[i] != 3) { pgWaitPage(i); if (pageRes[i]) continue; } // a gameplay page on its way (-DPAGE_PREFETCH): wait for it instead of drawing without it
		if (pgBusy(i)) { pageWant[i] = true; continue; } // queued for the background loader: stays undrawn until resident, never loaded here
		plat_log("page %d loaded on demand (area %d, first drawn texel %d,%d, linear free %uK)\n", i, pageArea, pageMissX[i], pageMissY[i], (unsigned)(linearSpaceFree() >> 10));
		u64 dT = svcGetSystemTick(); bool dOk = loadAtlasPage(i, false); plat_log("page %d synchronous load took %.1f ms (main thread)\n", i, ms(svcGetSystemTick() - dT));
		if (!dOk) { pageDemandFailed[i] = true; plat_log("page %d on-demand load FAILED: its images are not drawn until the next map start (image at texel %d,%d: add it to tools/page_deps.py)\n", i, pageMissX[i], pageMissY[i]); }
	}
}

static bool loadPages() {
	static char msg[200];
	int np = 0;
	if (FILE *af = openAsset("atlas.bin")) { char hdr[8]; if (fread(hdr, 1, 8, af) == 8) memcpy(&np, hdr + 4, 4); fclose(af); }
	if (np <= 0) { assetError = "atlas.bin is damaged (no pages).\nMake the game files again with the\nSD card maker."; return false; }
	if (np > MAX_PAGES - ASSET_STYLE_RESERVE) { // tools/asset_budget.py refuses to make such a set; a hand-made or newer one is refused here
		snprintf(msg, sizeof msg, "The atlas has %d pages, this game\nsupports %d.\nUse the SD card maker that matches\nthis game.", np, MAX_PAGES - ASSET_STYLE_RESERVE);
		assetError = msg; return false;
	}
	int rows = 0;
	if (FILE *gf = openAsset("pagegroups.txt")) { int g, h, mk; while (rows < np && fscanf(gf, "%d %d %d", &g, &h, &mk) == 3) { pageGroup[rows] = (u8)g; pageH[rows] = h; pageMask[rows] = (u32)mk; rows++; } fclose(gf); }
	if (rows != np) {
		snprintf(msg, sizeof msg, "pagegroups.txt lists %d of the atlas's\n%d pages.\nMake the game files again with the\nSD card maker.", rows, np);
		assetError = msg; return false;
	}
	// loadAtlasPage reports missing pages when first needed. Avoid reopening every atlas file just to probe it at boot.
	if (FILE *rf = openAsset("roomres.txt")) { // optional: per page "<map>:<hex room mask>" entries
		char line[1024]; int row = 0;
		while (row < np && fgets(line, sizeof line, rf)) {
			char *p = line;
			for (;;) {
				while (*p == ' ') p++;
				if (*p < '0' || *p > '9') break;
				PageRoom pr; memset(&pr, 0, sizeof pr); pr.map = (int)strtol(p, &p, 10);
				if (*p != ':') break;
				p++; char *hs = p; while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')) p++;
				int n = (int)(p - hs);   // hex digits, least significant last: 8 per word
				for (int d = 0; d < n && d < 64; d++) { char c = hs[n - 1 - d]; u32 v = c <= '9' ? c - '0' : c - 'a' + 10; pr.w[d >> 3] |= v << ((d & 7) * 4); }
				pageRooms[row].push_back(pr);
			}
			row++;
		}
		fclose(rf);
	}
	pageCount = np;
	pageLimit = pageCount;
	for (int i = 0; i < pageCount; i++) if (pageGroup[i] <= 1 && !loadAtlasPage(i)) { assetError = g_gfxError; return false; } // the Overworld phase is resident from boot (group 3, the dialogue portraits, loads on demand)
	memLog("pages");
	return pageCount > 0;
}

static u64 styleTicks = 0, atlasTicks = 0;
static unsigned styleBulk = 0;
static std::string styleKey;
static void styleFree() {
	styleKey.clear();
	for (int i = 0; i < styCount; i++) { C3D_TexDelete(&pages[pageCount + i]); pageRes[pageCount + i] = false; }
	styCount = 0; pageLimit = pageCount;
}
static int styleLoad(const char *key, int count);
int plat_style_pages(const char *key, int count) { // every map start (styleground.cpp, "none" for a map without style pages)
	memset(pageDemandFailed, 0, sizeof pageDemandFailed);
	const u64 begin = svcGetSystemTick();
	int r = (count > 0 && count == styCount && styleKey == key) ? pageCount : styleLoad(key, count);
	const u64 afterStyle = svcGetSystemTick();
	styleTicks += afterStyle - begin;
	if (r >= 0) styleKey = key;
	pgDrain(); // account for completed preloads before the room-mode memory check
	if (pagePhase == 1 && pageMapIdx >= 0 && !roomMode) { // room mode only for a map whose pages do not fit the free linear heap (nothing changes where they fit: the New 3DS)
		u32 need = 0; bool any = false;
		for (int i = 0; i < pageCount; i++) if (pageGroup[i] == 2 && !pageRes[i] && pageWanted(i, 1)) { need += pageBytes(i); bool w; if (pageRoomSel(i, &w)) any = true; }
		if (any && need + (g_isNew3DS ? 0u : PREFETCH_RESERVE) > (u32)linearSpaceFree()) { roomMode = true; plat_log("map %d: pages need %uK, %uK linear free: room mode\n", pageMapIdx, (unsigned)(need >> 10), (unsigned)(linearSpaceFree() >> 10)); }
	}
	if (pagesPending && pagePhase == 1 && !(roomMode && pageRoom < 0)) pagesCommit(1); // room mode: the pages follow the first plat_pages_room   // the atlas pages of the area follow the style pages
	atlasTicks += svcGetSystemTick() - afterStyle;
	return r;
}
static int styleLoad(const char *key, int count) { // -1 = failed (recorded in g_gfxError, the main loop stops on it); the pages already imported are released, never left resident
	styleFree();
	if (count > MAX_PAGES - pageCount) { gfxFail("The style pages of '%s' (%d) do not fit\nthe page table (%d of %d used).", key, count, pageCount, MAX_PAGES); return -1; }
	for (int k = 0; k < count; k++) {
		plat_snd_pump_ready();
		char path[96]; snprintf(path, sizeof path, "gfx/sty_%s_%d.t3x", key, k);
		bool ok = false;
		// Read compressed tiles in one pass, then decode from RAM. On a smaller
		// heap or failed allocation the existing streaming importer still works.
		if (g_isNew3DS && __ctru_heap_size >= (62u << 20)) {
			size_t size = 0;
			if (uint8_t *data = readAsset(path, &size)) {
				plat_snd_pump_ready();
				if (Tex3DS_Texture t = Tex3DS_TextureImport(data, size, &pages[pageCount + k], nullptr, false)) {
					Tex3DS_TextureFree(t);
					++styleBulk;
					ok = true;
				}
				free(data);
			}
		}
		for (int attempt = 0; attempt < 3 && !ok; attempt++) {
			FILE *f = openTexture(path);
			if (!f) { gfxFail("%s is missing.", path); styleFree(); return -1; }
			Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &pages[pageCount + k], nullptr, false);
			fclose(f);
			if (t3x) { Tex3DS_TextureFree(t3x); ok = true; break; }
			size_t freed = attempt == 0 ? plat_snd_cache_trim() : 0;
			plat_log("style page %s import FAILED (linear free %uK)%s\n", path, (unsigned)(linearSpaceFree() >> 10), freed ? ": SFX cache trimmed, retrying" : "");
			if (!freed && !roomFallback()) break;
		}
		if (!ok) { gfxFail("Not enough memory for style page\n%s: %uK linear memory free.", path, (unsigned)(linearSpaceFree() >> 10)); styleFree(); return -1; }
		C3D_TexSetFilter(&pages[pageCount + k], GPU_NEAREST, GPU_NEAREST); pageRes[pageCount + k] = true;
		styCount = k + 1; pageLimit = pageCount + styCount;
	}
	return pageCount;
}


// ---------------------------------------------------------------- sleep / HOME-menu handling
// aptMainLoop() blocks while the console sleeps (lid closed) or while another applet owns the screen,
// and the game itself is stepped once per displayed frame, so nothing needs catching up on resume.
// What does need care is wall-clock bookkeeping: tick deltas spanning the suspension would show up as
// one enormous frame (poisoning FPS and the benchmark), and the pre-sleep button state is stale.
static volatile bool aptResumed = false;
static int audioResync = 0; // frames until plat_snd_resume() after a wake (lets libctru's own ndsp wake hook finish first)
static aptHookCookie aptCookie;
static double gdFrames = 0, gdUpd = 0, gdBuild = 0, gdGpu = 0, gdFrame = 0, gdFrameMax = 0; // CELESTE_DEBUG: per-shot averages (autorun `shot` writes them)
static void aptEvent(APT_HookType hook, void *) {
#ifdef CELESTE_REMOTE
	if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP) hwtSuspend(true);
	else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) hwtSuspend(false);
#endif
	switch (hook) {
	case APTHOOK_ONRESTORE:
	case APTHOOK_ONWAKEUP: aptResumed = true; break;
	case APTHOOK_ONSUSPEND: case APTHOOK_ONSLEEP: case APTHOOK_ONEXIT: game_save_flush(); plat_save_drain(); break; // the queued write must be on the card before the suspend; a debounced save (strawberry, death) must not be lost to a HOME press / sleep / exit
	default: break;
	}
}

#ifdef TEST_SHORTCUTS
static bool autoShotReq = false; // set by the debug autorun `shot` command, read where the frame is captured (test shortcut builds only)
#endif
#ifdef CELESTE_DEBUG
// ---------------------------------------------------------------- debug tooling (build with DEBUG=1; off in normal builds)
// SELECT+Y runs the bundled Chapter 1 TAS as a benchmark and writes sdmc:/3ds/celeste3ds/logs/bench.txt;
// SELECT+L/R room hop, SELECT+X next chapter; the bottom screen shows timings and the event log.

struct Stat {
	double sum = 0, max = 0; int n = 0;
	void add(double v) { sum += v; n++; if (v > max) max = v; }
	double avg() const { return n ? sum / n : 0; }
};
extern int g_dbgSfxLoads; extern unsigned g_dbgSfxBytes; extern double g_dbgSfxMs, g_dbgSfxMaxMs; // audio_3ds.cpp
static int spUpd = 0, spAud = 0, spDraw = 0; static double spUpdMax = 0, spAudMax = 0, spDrawMax = 0; static char spUpdRoom[16] = "", spAudRoom[16] = "";
#include <vector>
struct RoomStat { char name[16] = ""; int frames = 0, slow = 0; Stat upd, aud, build, gpu, frame; long quads = 0, pageSw = 0, tinted = 0, draws = 0; char phases[640] = ""; };
static std::vector<RoomStat> benchRooms; // per-room breakdown of a TAS bench (in visiting order; a room entered twice gets two rows)
struct Bench {
	bool on = false, done = false; char tas[32] = "tas_ch1.bin";
	Stat update, build, gpu, frame;
	int frames = 0, slow = 0, drawMax = 0; long drawSum = 0;
	char worstRoom[16] = ""; double worstFrame = 0;
};
static Bench bench;
// Rolling window for the debug `prof <name>` autorun command. The bottom console only
// shows the latest frame; this records the shape of a whole window (spikes included).
struct ProfWindow {
	long n = 0, slow = 0, verySlow = 0;
	Stat frame, update, audio, build, wait, end;
	double maxDraws = 0;
	void add(double frameMs, double updMs, double audMs, double buildMs, double waitMs, double endMs) {
		n++; frame.add(frameMs); update.add(updMs); audio.add(audMs); build.add(buildMs); wait.add(waitMs); end.add(endMs);
		if (frameMs > 17.5) slow++;
		if (frameMs > 34.0) verySlow++;
		if ((double)drawCalls > maxDraws) maxDraws = drawCalls;
	}
	void reset() { *this = ProfWindow(); }
};
static ProfWindow dp;
static bool dpSkipFrame = false; // the frame that executes `prof` includes the SD write

static void benchStart(const char *tas = "tas_ch1.bin", int skip = TAS_SKIP) {
	g_dbgSfxLoads = 0; g_dbgSfxBytes = 0; g_dbgSfxMs = g_dbgSfxMaxMs = 0;
	bench = Bench(); spUpd = spAud = spDraw = 0; spUpdMax = spAudMax = spDrawMax = 0; benchRooms.clear();
	snprintf(bench.tas, sizeof bench.tas, "%s", tas);
	game_reset();
	{ char rb[8]; game_rprof_report(rb, sizeof rb); } // drop the phase sums gathered before the bench
	if (game_tas_load(tas, false)) { game_tas_set_cursor(skip); bench.on = true; }
}
static void benchRoomClose() { if (!benchRooms.empty()) game_rprof_report(benchRooms.back().phases, sizeof benchRooms.back().phases); }
static void benchRoomFrame(double upd, double aud, double build, double gpu, double frame) {
	const char *rn = game_room_name();
	if (benchRooms.empty() || strcmp(benchRooms.back().name, rn)) { benchRoomClose(); benchRooms.emplace_back(); snprintf(benchRooms.back().name, sizeof benchRooms.back().name, "%s", rn); }
	RoomStat &r = benchRooms.back();
	r.frames++; r.upd.add(upd); r.aud.add(aud); r.build.add(build); r.gpu.add(gpu); r.frame.add(frame); if (frame > 17.5) r.slow++;
	r.quads += g_dbgQuads; r.pageSw += g_dbgPageSw; r.tinted += g_dbgTinted; r.draws += drawCalls;
}

static void benchFinish() {
	bench.on = false; bench.done = true;
	game_log("bench: %d frames, %d slow", bench.frames, bench.slow);
	game_log("sfx loads %d, %u KB, %.1f ms (max %.1f)", g_dbgSfxLoads, g_dbgSfxBytes >> 10, g_dbgSfxMs, g_dbgSfxMaxMs);
	game_log("upd>2ms %d (max %.1f %s)", spUpd, spUpdMax, spUpdRoom); game_log("aud>1ms %d (max %.1f %s)", spAud, spAudMax, spAudRoom); game_log("draw>4ms %d (max %.1f)", spDraw, spDrawMax);
	benchRoomClose();
	char path[96];
#ifdef CELESTE_REMOTE
	snprintf(path, sizeof path, "sdmc:/3ds/hwtest/celeste/bench_%s.txt", bench.tas);
#else
	if (!strcmp(bench.tas, "tas_ch1.bin")) snprintf(path, sizeof path, "sdmc:/3ds/celeste3ds/logs/bench.txt"); else snprintf(path, sizeof path, "sdmc:/3ds/celeste3ds/logs/bench_%s.txt", bench.tas);
#endif
	FILE *f = fopen(path, "w");
	if (!f) return;
	writePerfHeader(f);
	fprintf(f, "Celeste 3DS prototype - %s TAS benchmark (emulator numbers are approximate)\nconsole: %s\n", bench.tas, g_isNew3DS ? "New 3DS family (804 MHz requested)" : "Old 3DS family");
	fprintf(f, "frames: %d, frames over 17.5ms: %d\n", bench.frames, bench.slow);
	fprintf(f, "game update  avg %.2f ms  max %.2f ms\n", bench.update.avg(), bench.update.max);
	fprintf(f, "draw build   avg %.2f ms  max %.2f ms\n", bench.build.avg(), bench.build.max);
	fprintf(f, "GPU          avg %.2f ms  max %.2f ms\n", bench.gpu.avg(), bench.gpu.max);
	fprintf(f, "frame time   avg %.2f ms  max %.2f ms (worst in room %s)\n", bench.frame.avg(), bench.frame.max, bench.worstRoom);
	fprintf(f, "draw calls   avg %.0f  max %d\n", bench.frames ? (double)bench.drawSum / bench.frames : 0.0, bench.drawMax);
	fprintf(f, "final room: %s, deaths: %d, rooms visited: %d\n\nlog:\n", game_room_name(), deathCount, game_rooms_visited());
	const char *lines[GAME_LOG_LINES]; int n = game_log_lines(lines, GAME_LOG_LINES);
	for (int i = 0; i < n; i++) fprintf(f, "%s\n", lines[i]);
	fprintf(f, "\nper room (ms avg/max; quads, atlas page switches and tinted quads per frame; phases = CPU build us/draw calls per frame):\n");
	for (const RoomStat &r : benchRooms) {
		int fr = r.frames ? r.frames : 1;
		fprintf(f, "room %-6s %4d f slow %4d | frame %5.2f/%6.2f upd %5.2f/%6.2f aud %4.2f/%5.2f build %5.2f/%6.2f gpu %5.2f/%6.2f | draws %4ld quads %4ld pageSw %3ld tinted %4ld\n    %s\n",
		        r.name, r.frames, r.slow, r.frame.avg(), r.frame.max, r.upd.avg(), r.upd.max, r.aud.avg(), r.aud.max, r.build.avg(), r.build.max, r.gpu.avg(), r.gpu.max,
		        r.draws / fr, r.quads / fr, r.pageSw / fr, r.tinted / fr, r.phases);
	}
	fclose(f);
}

// Autorun (debug builds only, off in normal CIAs): sdmc:/3ds/celeste3ds_auto.txt is a script in the host harness format, played from boot so an
// emulator run can reach a scene without hand-fed buttons:  start <map> [room] | tp <x> <y> | tas <file> <skipCursor> | <frames> <keys> | shot <name>
// keys: L R U D J(ump) X(dash) G(rab) S(tart) A(second jump) or - for none (a running TAS ignores them). `shot` writes sdmc:/3ds/shot_<name>.txt and pauses the
// game until the emulator-side capture script answers with sdmc:/3ds/shot_ack.
void game_debug_teleport(int x, int y); void game_debug_heart(); void game_debug_csidepc(); void game_debug_heartnow(); void game_debug_play(); void game_debug_fxmask(int m); void game_debug_fxapprox(int m);
#include <string>
#include <vector>
#include <errno.h>
struct AutoRun { std::vector<std::string> lines; size_t pc = 0; int left = 0; Input hold = {}; bool on = false, waitAck = false; };
static AutoRun autoRun;
static bool autoFreeze = false; // script `freeze 0|1`: frames are drawn but not updated, so captures with different settings show the same frame
static Input autoDecode(const char *b) {
	Input in = {};
	for (const char *c = b; *c; c++) switch (*c) {
		case 'L': in.left = true; break; case 'R': in.right = true; break;
		case 'U': in.up = true; break;   case 'D': in.down = true; break;
		case 'J': in.jump = true; break; case 'X': in.dash = true; break;
		case 'G': in.grab = true; break; case 'S': in.start = true; break; case 'A': in.jump2 = true; break; case 'Y': in.dash2 = true; break; // Y = Talk (no raw buttons)
	}
	return in;
}
static void autoLoad() {
#ifdef CELESTE_REMOTE
	return; // lines come from the PC; a script left on the SD card is ignored
#endif
	FILE *f = fopen("sdmc:/3ds/celeste3ds_auto.txt", "r");
	if (!f) { game_log("autorun: no script (errno %d)", errno); return; }
	char line[256];
	while (fgets(line, sizeof line, f)) if (line[0] != '#' && line[0] != '\n' && line[0] != '\r') autoRun.lines.push_back(line);
	fclose(f);
	autoRun.on = !autoRun.lines.empty();
	game_log("autorun: %d lines", (int)autoRun.lines.size());
}
static bool autoStep(Input &in) { // true: skip this frame's game_update (waiting for the capture)
	AutoRun &a = autoRun;
	if (bench.on) return false; // a TAS bench owns the inputs until it finishes
	if (a.waitAck) {
		FILE *f = fopen("sdmc:/3ds/shot_ack", "r");
		if (!f) return true;
		fclose(f); remove("sdmc:/3ds/shot_ack"); a.waitAck = false;
	}
	while (a.left == 0 && a.pc < a.lines.size()) {
		char c1[64] = "", c2[64] = ""; const char *ln = a.lines[a.pc++].c_str();
		sscanf(ln, "%63s %63s", c1, c2); game_log("auto> %s %s", c1, c2);
		if (!strcmp(c1, "start")) { int m = 0; char room[64] = ""; sscanf(ln, "start %d %63s", &m, room); game_set_start(m, room[0] ? room : nullptr); game_reset(); game_debug_play(); }
		else if (!strcmp(c1, "scene")) game_debug_scene(c2);
		else if (!strcmp(c1, "say")) { extern bool dialogLoad(const char *); dialogLoad(c2); } // a textbox of the dialogue key over the running level (portrait checks)
		else if (!strcmp(c1, "assist")) { extern void game_debug_assist(int, int, int, int); int am = 0, vm = 0, mk = 0, sp = 10; sscanf(ln, "assist %d %d %x %d", &am, &vm, &mk, &sp); game_debug_assist(am, vm, mk, sp); } // Variant Mode flags (host harness syntax; 1000 = Play as Badeline)
		else if (!strcmp(c1, "fit")) game_debug_fit(atoi(c2));
		else if (!strcmp(c1, "fx")) game_debug_fxmask(atoi(c2));
		else if (!strcmp(c1, "fxa")) game_debug_fxapprox(atoi(c2)); // the passes in Approximate mode
		else if (!strcmp(c1, "gpufx")) { extern bool mrGpuOn, deGpuOn, glGpuOn, dsGpuOn; mrGpuOn = deGpuOn = glGpuOn = dsGpuOn = atoi(c2) != 0; } // 1 = the GPU passes, 0 = the CPU passes (A/B captures; start with 1 so the mirror scratch target exists)
		else if (!strcmp(c1, "freeze")) autoFreeze = atoi(c2) != 0;
		else if (!strcmp(c1, "grade")) { extern void levelSnapColorGrade(const char *); levelSnapColorGrade(c2); } // Level.SnapColorGrade
		else if (!strcmp(c1, "greypull")) { extern bool g_gradeNoGrey; g_gradeNoGrey = atoi(c2) == 0; } // Approximate grade: 0 = without its grey pull (comparisons)
		else if (!strcmp(c1, "gradevar")) { extern int g_gradeVar; g_gradeVar = atoi(c2); }
		else if (!strcmp(c1, "gradegpu")) { extern bool glGradeGpu; glGradeGpu = atoi(c2) != 0; }
		else if (!strcmp(c1, "gradetest")) { extern int gradeTestMode; gradeTestMode = atoi(c2); }
		else if (!strcmp(c1, "anx")) { extern float distortAnxiety; distortAnxiety = (float)atof(c2); }   // Distort.Anxiety
		else if (!strcmp(c1, "glitch")) { extern float glitchValue; glitchValue = (float)atof(c2); }       // Glitch.Value
		else if (!strcmp(c1, "csidepc")) game_debug_csidepc();
		else if (!strcmp(c1, "heartnow")) game_debug_heartnow();
		else if (!strcmp(c1, "heart")) game_debug_heart(); // spawn a HeartGem above the player
		else if (!strcmp(c1, "tp")) { int x = 0, y = 0; sscanf(ln, "tp %d %d", &x, &y); game_debug_teleport(x, y); }
		else if (!strcmp(c1, "ui")) { char arg[64] = ""; sscanf(ln, "ui %*s %63s", arg); game_debug_ui(atoi(c2), arg[0] ? arg : nullptr); } // debug harness: enter a front-end screen directly
		else if (!strcmp(c1, "bench")) { int skip = 0; sscanf(ln, "bench %*s %d", &skip); benchStart(c2, skip); return false; }
#ifdef CELESTE_REMOTE
		else if (!strcmp(c1, "pipesplit")) hsPipe = atoi(c2) != 0;
		else if (!strcmp(c1, "skip")) { extern int g_hwSkip; g_hwSkip = atoi(c2); }
#endif
		else if (!strcmp(c1, "prof")) {
#ifdef CELESTE_REMOTE
			char path[128]; snprintf(path, sizeof path, "sdmc:/3ds/hwtest/celeste/prof_%s.txt", c2);
#else
			char path[128]; snprintf(path, sizeof path, "sdmc:/3ds/prof_%s.txt", c2);
#endif
			char rb[1024]; game_rprof_report(rb, sizeof rb);
			FILE *f = fopen(path, "w"); if (f) {
				char st[256]; game_status(st, sizeof st); fputs(st, f);
				if (gdFrames > 0) fprintf(f, "\nframes %.0f upd %.3f build %.3f gpu %.3f frame avg %.2f max %.2f ms draws %d quads %d pageSw %d\n", gdFrames, gdUpd / gdFrames, gdBuild / gdFrames, gdGpu / gdFrames, gdFrame / gdFrames, gdFrameMax, drawCalls, g_dbgQuads, g_dbgPageSw);
				if (dp.n) fprintf(f, "window frames %ld | >17.5ms %ld (>34ms %ld)\n  frame  avg %.2f max %.2f\n  update avg %.2f max %.2f\n  audio  avg %.2f max %.2f\n  build  avg %.2f max %.2f\n  wait   avg %.2f max %.2f\n  end    avg %.2f max %.2f\n  draws  max %.0f\n",
					dp.n, dp.slow, dp.verySlow, dp.frame.avg(), dp.frame.max, dp.update.avg(), dp.update.max, dp.audio.avg(), dp.audio.max,
					dp.build.avg(), dp.build.max, dp.wait.avg(), dp.wait.max, dp.end.avg(), dp.end.max, dp.maxDraws);
				fprintf(f, "glyph fast path: %ld quads this frame\n", g_fastGlyphs);
				fprintf(f, "phases %s\n", rb); fclose(f);
			}
			#ifdef CELESTE_REMOTE
			if (FILE *pf = fopen(path, "a")) { fputs("\n== hardware frame window\n", pf); hsReport(pf); static char eb[4096]; game_eprof_report(eb, sizeof eb); fputs(eb, pf); fclose(pf); }
#endif
			gdFrames = gdUpd = gdBuild = gdGpu = gdFrame = gdFrameMax = 0;
			dp.reset();
			dpSkipFrame = true;
		}
		else if (!strcmp(c1, "tas")) { int skip = 0; sscanf(ln, "tas %*s %d", &skip); if (game_tas_load(c2, false)) game_tas_set_cursor(skip); }
#ifdef CELESTE_REMOTE
		else if (!strcmp(c1, "shot")) {} // the PC takes the picture itself (SHOT) between script chunks
#endif
		else if (!strcmp(c1, "shot")) {
			char path[128]; snprintf(path, sizeof path, "sdmc:/3ds/shot_%s.txt", c2);
			FILE *f = fopen(path, "w"); if (f) { char st[256]; game_status(st, sizeof st); fputs(st, f); if (gdFrames > 0) fprintf(f, "\nframes %.0f upd %.3f build %.3f gpu %.3f frame avg %.2f max %.2f ms draws %d\n", gdFrames, gdUpd / gdFrames, gdBuild / gdFrames, gdGpu / gdFrames, gdFrame / gdFrames, gdFrameMax, drawCalls); gdFrames = gdUpd = gdBuild = gdGpu = gdFrame = gdFrameMax = 0; fclose(f); }
			
#ifdef TEST_SHORTCUTS
			autoShotReq = true; // emulator checks: the game's own top/bottom BMPs (sdmc:/3ds/celeste3ds/screenshots) next to the status file; the Azahar window grab is unreliable
#endif
			a.waitAck = true; return true;
		} else if (atoi(c1) > 0) { a.left = atoi(c1); a.hold = autoDecode(c2); }
	}
	if (a.left > 0) { a.left--; if (!game_tas_running()) { Input keep = in; in = a.hold; in.touchHeld = keep.touchHeld; } }
	return autoFreeze;
}

// Rewrites the console in place without clearing it, so the CPU-rendered bottom screen does not flicker.
static void drawBottom(double fps, double upd, double build, double gpu) {
	char st[256]; game_status(st, sizeof st);
	printf("\x1b[1;1H");
	const char *p = st;
	for (int i = 0; i < 3; i++) {
		const char *nl = strchr(p, '\n');
		printf("%-40.*s", nl ? (int)(nl - p) : 40, p);
		p = nl ? nl + 1 : p + strlen(p);
	}
	printf("FPS %4.1f upd %.2f draw %.2f gpu %.2f lin %uK     ", fps, upd, build, gpu, (unsigned)(linearSpaceFree() >> 10));
	if (bench.on) printf("%-40s", "BENCH running");
	else if (bench.done) printf("BENCH %d/%d slow  upd max %.1fms     ", bench.slow, bench.frames, bench.update.max);
	else printf("%-40s", "");
	const char *lines[GAME_LOG_LINES]; int n = game_log_lines(lines, GAME_LOG_LINES);
	for (int i = 0; i < GAME_LOG_LINES; i++) printf("%-40.39s", i < n ? lines[i] : "");
}
#endif // CELESTE_DEBUG

#ifdef TEST_SHORTCUTS
// Hardware screenshot (Select+L+R): writes the top and bottom screens as 24-bit BMPs to sdmc:/3ds/celeste3ds/screenshots/shot_NNNN_{top,bot}.bmp.
// Reads the render target's VRAM colour buffer (240x400 / 240x320 RGBA8, 8x8-tiled/morton, a screen rotated 90 degrees: target x = screen row from the
// bottom, target y = screen column from the left) after the GPU finished the frame, so it needs no extra buffer; rows go out through a 1.2 KB stack buffer.
// Zero cost unless triggered; any SD failure just returns false.
static bool shotWriteBmp(const char *path, const C3D_FrameBuf &fb) {
	const int tw = fb.width, th = fb.height; // target size: tw = screen height (240), th = screen width (400 or 320)
	if (!fb.colorBuf || tw != 240 || (th != 400 && th != 320)) return false;
	const int W = th, H = tw; const u32 *src = (const u32 *)fb.colorBuf;
	GSPGPU_InvalidateDataCache(fb.colorBuf, (u32)(tw * th * 4));
	FILE *f = fopen(path, "wb"); if (!f) return false;
	const u32 rowBytes = (u32)W * 3, imgBytes = rowBytes * (u32)H, fileBytes = 54 + imgBytes; // 400*3 and 320*3 are multiples of 4: no row padding
	u8 hd[54] = {'B', 'M'};
	auto p32 = [&](int o, u32 v) { hd[o] = v; hd[o + 1] = v >> 8; hd[o + 2] = v >> 16; hd[o + 3] = v >> 24; };
	p32(2, fileBytes); p32(10, 54); p32(14, 40); p32(18, (u32)W); p32(22, (u32)-H); hd[26] = 1; hd[28] = 24; p32(34, imgBytes); // negative height: rows top-down
	bool ok = fwrite(hd, 1, 54, f) == 54;
	u8 row[400 * 3];
	for (int y = 0; ok && y < H; y++) { // screen row y from the top
		const int tx = H - 1 - y;
		for (int x = 0; x < W; x++) {
			const int ty = x;
			const int ix = tx & 7, iy = ty & 7;
			const int m = (ix & 1) | ((iy & 1) << 1) | ((ix & 2) << 1) | ((iy & 2) << 2) | ((ix & 4) << 2) | ((iy & 4) << 3); // morton within the 8x8 tile
			const u32 v = src[(((ty >> 3) * (tw >> 3)) + (tx >> 3)) * 64 + m]; // 0xRRGGBBAA
			row[x * 3] = (u8)(v >> 8); row[x * 3 + 1] = (u8)(v >> 16); row[x * 3 + 2] = (u8)(v >> 24); // BMP is B,G,R
		}
		ok = fwrite(row, 1, rowBytes, f) == rowBytes;
	}
	fclose(f);
	if (!ok) remove(path);
	return ok;
}
static bool shotCapture(C3D_RenderTarget *top, C3D_RenderTarget *bottom) {
	static int next = 0;
	mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/celeste3ds", 0777); mkdir("sdmc:/3ds/celeste3ds/screenshots", 0777);
	char p[96];
	for (; next < 10000; next++) { // first unused number (survives restarts: existing files are skipped)
		snprintf(p, sizeof p, "sdmc:/3ds/celeste3ds/screenshots/shot_%04d_top.bmp", next);
		if (FILE *t = fopen(p, "rb")) { fclose(t); continue; }
		break;
	}
	if (next >= 10000) return false;
	gspWaitForP3D(); // the frame just queued must be fully drawn before its colour buffer is read
	bool ok = top && shotWriteBmp(p, top->frameBuf);
	if (bottom) { snprintf(p, sizeof p, "sdmc:/3ds/celeste3ds/screenshots/shot_%04d_bot.bmp", next); ok = shotWriteBmp(p, bottom->frameBuf) && ok; }
	if (ok) next++;
	return ok;
}
#endif

#ifdef CELESTE_REMOTE
#include "platform/remote_3ds.inc"
#endif

// Both screens become a text console that says what went wrong; nothing else runs (no crash, no black screen, no silently missing graphics). `howTo` adds the SD card maker steps.
static void fatalConsole(C3D_RenderTarget *&top, C3D_RenderTarget *&bottom, const char *what, const char *why, bool howTo) {
#ifdef CELESTE_REMOTE
	(void)top; (void)bottom; (void)howTo; hwtFatal(why ? why : what); return;
#endif
	if (bottom) { C3D_RenderTargetDelete(bottom); bottom = nullptr; }
	if (top) { C3D_RenderTargetDelete(top); top = nullptr; topTarget = nullptr; }
	static PrintConsole conTop, conBot;
	consoleInit(GFX_TOP, &conTop); consoleInit(GFX_BOTTOM, &conBot);
	consoleSelect(&conTop);
	printf("\n  CELESTE (3DS port)");
#ifdef PORT_BUILD
	printf("   build %d", (int)PORT_BUILD);
#endif
	printf("\n  ----------------------------------------\n\n  %s\n\n  ", what);
	for (const char *c = why; *c; c++) { putchar(*c); if (*c == '\n') printf("  "); }
	printf("\n");
	consoleSelect(&conBot);
	if (howTo) printf("\n  How to get the game files:\n\n  1. On a computer, open the SD card\n     maker (web converter):\n     nattensmadrigal.codeberg.page/\n     madeleine-3ds/\n     and load your own Steam copy of\n     Celeste (the PC game).\n  2. Copy the generated files to the SD\n     card, folder sdmc:/3ds/celeste3ds/\n  3. Start the game again.\n\n  This install holds no game data.\n  Needs file format %d (build %d).\n\n  Press START or HOME to exit.\n", (int)ASSET_FORMAT_VERSION, (int)PORT_BUILD_NUM);
	else printf("\n  Progress up to the last save is kept.\n  Close and start the game again.\n  If this repeats, the game files do not\n  fit this console's memory.\n\n  Press START or HOME to exit.\n");
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START) break;
		gfxFlushBuffers(); gfxSwapBuffers(); gspWaitForVBlank();
	}
}

// Track frame intervals without writing to the card during play. A slow
// frame can include a normal VBlank wait, so report that separately.
struct FrameSample {
	unsigned frame;
	int map, room;
	bool stereo, bottom;
	float total, update, audio, pages, pageWait, sync, top, lower, finish, prevGpu;
	const char *phase;
};
// Fixed 60 Hz game ticks. Under ordinary render overruns, keep the scheduled
// deadline and skip drawing until the simulation catches up.
constexpr u64 simStepTicks = SYSCLOCK_ARM11 / 60;
constexpr unsigned maxLogicStepsPerDraw = 4;
static unsigned discardOldTicks(u64 now, u64 &deadline) {
	if (now < deadline || now - deadline < simStepTicks * maxLogicStepsPerDraw) return 0;
	const u64 skipped = (now - deadline) / simStepTicks;
	deadline = now;
	return (unsigned)skipped;
}
struct FrameRun {
	unsigned start = 0, frames = 0, ge20 = 0, ge34 = 0, ge50 = 0;
	int map = -1, room = -1, target = 30;
	bool stereo = false, wantsStereo = false;
	double total = 0, shortest = 0, longest = 0;
	unsigned logicTicks = 0, skippedTicks = 0;
};
static struct FrameStats {
	FrameRun runs[128] = {};
	unsigned runCount = 0;
	bool runActive = false;
	void sampleRun(double dt, bool eligible, bool wantsStereo, unsigned logicTicks, unsigned skippedTicks) {
		if (!eligible) { runActive = false; return; }
		const int target = game_render_60fps() ? 60 : 30;
		FrameRun &current = runs[(runCount + 127) % 128];
		if (!runActive || current.target != target || current.stereo != drewRight ||
		    current.wantsStereo != wantsStereo || current.map != pageMapIdx || current.room != pageRoom) {
			// The interval ending at a mode or room change belongs to both frames.
			runs[runCount++ % 128] = {count, 0, 0, 0, 0, pageMapIdx, pageRoom, target, drewRight, wantsStereo};
			runActive = true;
			return;
		}
		if (!current.frames || dt < current.shortest) current.shortest = dt;
		if (dt > current.longest) current.longest = dt;
		current.total += dt;
		current.logicTicks += logicTicks;
		current.skippedTicks += skippedTicks;
		++current.frames;
		if (dt >= 20) ++current.ge20;
		if (dt >= 34) ++current.ge34;
		if (dt >= 50) ++current.ge50;
	}
	unsigned count = 0, slow = 0, severe = 0, reduced = 0, windowSlow = 0, stable = 0;
	u64 previous = 0, elapsed = 0, playElapsed = 0;
	unsigned playFrames = 0, playSlow = 0, playStereo = 0;
	bool wasPlaying = false;
	FrameSample worst = {}, recent[16] = {}, spikes[256] = {};
	unsigned lastLoad = 0, fallbackCount = 0, lastFallbackFrames = 0;
	bool inFallback = false;
	PerfScene fallbacks[64] = {};
	void add(u64 start, u64 audio, u64 pages, u64 sync, u64 top, u64 lower, u64 finish, bool bottom, bool playing, bool wantsStereo, u64 firstUpdate, u64 firstAudio, unsigned logicTicks, unsigned skippedTicks) {
		const u64 end = svcGetSystemTick();
		const u64 dt = previous ? end - previous : 0;
		previous = end;
		bool playInterval = playing && wasPlaying;
		wasPlaying = playing;
		const bool loadFrame = lastLoad != loadSerial || loadingMap >= 0 || slotStart;
		lastLoad = loadSerial;
		const bool fallback = stereoFallbackFrames != lastFallbackFrames;
		lastFallbackFrames = stereoFallbackFrames;
		if (fallback && !inFallback) fallbacks[fallbackCount++ % 64] = perfScene();
		inFallback = fallback;
		if (!dt) { runActive = false; return; }
		elapsed += dt;
		++count;
		sampleRun(ms(dt), playInterval && !loadFrame && !strcmp(game_perf_phase(), "play"), wantsStereo, logicTicks, skippedTicks);
		if (g_reduceDecor) ++reduced;
		const double total = ms(dt);
		if (playInterval) {
			++playFrames;
			playElapsed += dt;
			if (drewRight) ++playStereo;
			if (total >= 40) ++playSlow;
		}
		if (total >= (playing ? 40 : 25)) {
			FrameSample &r = recent[slow++ % 16];
			r = {count, pagePhase == 1 ? pageMapIdx : -1, pagePhase == 1 ? pageRoom : -1,
				stereoRight != nullptr, bottom, (float)total, (float)ms(audio-start + firstUpdate),
				(float)ms(pages-audio + firstAudio), (float)ms(sync-pages), (float)ms(pageWaitTicks),
				(float)ms(top-sync), (float)ms(lower-top), (float)ms(finish-lower),
				(float)ms(end-finish), C3D_GetDrawingTime(), loadFrame ? "loading" : game_perf_phase()};
			if (total > worst.total) worst = r;
			if (total >= 50) spikes[severe++ % 256] = r;
			++windowSlow;
		}
		// Hysteresis: isolated loads do not lower detail. Recover after 3 quiet windows.
		if (count % 30 == 0) {
			if (windowSlow >= 3) g_reduceDecor = true;
			if (windowSlow) stable = 0;
			else if (++stable >= 3) g_reduceDecor = false;
			windowSlow = 0;
		}
	}
	void write() {
		if (!count) return;
		FILE *f = fopen(PERF_DIR "/frame-time.log", "w");
		if (!f) return;
		writePerfHeader(f);
		fprintf(f, "frames=%u avg_fps=%.2f slow=%u ge50ms=%u reduced=%u\n",
			count, count * 1000.0 / ms(elapsed), slow, severe, reduced);
		fprintf(f, "play_frames=%u play_fps=%.2f play_ge40ms=%u play_stereo=%u\n",
			playFrames, playElapsed ? playFrames * 1000.0 / ms(playElapsed) : 0., playSlow, playStereo);
		fprintf(f, "fps_run_overflow=%u\n", runCount > 128 ? runCount - 128 : 0);
		for (unsigned i = runCount > 128 ? runCount - 128 : 0; i < runCount; ++i) {
			const auto &r = runs[i % 128];
			if (!r.frames || r.total <= 0) continue;
			fprintf(f, "fps_run target=%d stereo=%d wants_stereo=%d map=%d room=%d start=%u frames=%u fps=%.2f min_ms=%.2f avg_ms=%.2f max_ms=%.2f ge20=%u ge34=%u ge50=%u logic_ticks=%u logic_hz=%.2f skipped_ticks=%u\n",
			        r.target, (int)r.stereo, (int)r.wantsStereo, r.map, r.room, r.start, r.frames,
			        1000. * r.frames / r.total, r.shortest, r.total / r.frames, r.longest, r.ge20, r.ge34, r.ge50,
			        r.logicTicks, 1000. * r.logicTicks / r.total, r.skippedTicks);
		}
		fprintf(f, "slider_on=%u slider_zero=%u stereo_denied=%u right_draws=%u\n",
			sliderOnFrames, sliderZeroFrames, stereoDenied, stereoDrawFrames);
		fprintf(f, "gpu_cmd_kb=%u gpu_peak_pct=%.2f gpu_peak_map=%d gpu_peak_room=%d\n",
			cmdBufferBytes >> 10, cmdPeak * 100.f, cmdPeakMap, cmdPeakRoom);
		fprintf(f, "stereo_blocks=%u stereo_recoveries=%u stereo_fallback_frames=%u\n",
			stereoFailures, stereoRecoveries, stereoFallbackFrames);
		fprintf(f, "fallback_mountain=%u fallback_level_phase=%u\n", fallbackMountain, fallbackGameplay);
		for (unsigned i = chapterCountLogged > 8 ? chapterCountLogged - 8 : 0; i < chapterCountLogged; ++i) {
			const auto &s = chapterLoads[i % 8];
			fprintf(f, "chapter=%d setup_ms=%.2f map_data_ms=%.2f graphics_ms=%.2f room_audio_ms=%.2f\n",
				s.map, s.setup, s.data, s.graphics, s.room);
		}
		fprintf(f, "file_select_warm_sheets=%u\n", warmSheets);
		fprintf(f, "shared_cache_kb=%u shared_restores=%u style_bulk=%u style_ms=%.2f atlas_ms=%.2f\n",
			sharedBytes >> 10, sharedHits, styleBulk, ms(styleTicks), ms(atlasTicks));
		fprintf(f, "map_prefetch_hits=%u map_wait_ms=%.2f\n", mapHits, ms(mapWaitTicks));
		fprintf(f, "model_cache_kb=%u model_restores=%u\n", (unsigned)(mountainBytes >> 10), mountainHits);
		fprintf(f, "menu_cache_kb=%u menu_restores=%u heap_kb=%u\n", menuBytes >> 10, menuHits, (unsigned)(__ctru_heap_size >> 10));
		fprintf(f, "sample frame map room stereo bottom total_ms update_ms audio_ms pages_ms page_wait_subset_ms sync_ms top_ms bottom_ms end_ms prev_gpu_ms\n");
		auto print = [f](const char *name, const FrameSample &r) {
			fprintf(f, "%s %u %d %d %d %d %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n",
				name, r.frame, r.map, r.room, r.stereo, r.bottom, r.total, r.update, r.audio,
				r.pages, r.pageWait, r.sync, r.top, r.lower, r.finish, r.prevGpu);
		};
		fprintf(f, "slot_peak_ms=%.2f spike_overflow=%u fallback_events=%u\n", slotPeakMs, severe > 256 ? severe - 256 : 0, fallbackCount);
		for (unsigned i = fallbackCount > 64 ? fallbackCount - 64 : 0; i < fallbackCount; ++i) {
			const auto &e = fallbacks[i % 64];
			fprintf(f, "stereo_drop frame=%u phase=%s map=%d room=%d\n", e.frame, e.phase, e.map, e.room);
		}
		for (unsigned i = severe > 256 ? severe - 256 : 0; i < severe; ++i) {
			const auto &r = spikes[i % 256];
			const char *cause = r.update > r.total / 2 ? "update" : r.audio > r.total / 2 ? "audio" :
				r.pages > r.total / 2 ? "pages" : r.sync > r.total / 2 ? "sync" :
				r.top + r.lower > r.total / 2 ? "draw" : "mixed";
			fprintf(f, "spike_phase=%s dominant=%s ", r.phase, cause);
			print("spike", r);
		}
		if (slow) print("worst", worst);
		for (unsigned i = slow > 16 ? slow - 16 : 0; i < slow; ++i) print("recent", recent[i % 16]);
		fclose(f);
	}
} frameStats;

int main() {
#ifdef CELESTE_REMOTE
	remoteBoot();
#endif
	// New 3DS: request the 804 MHz clock + L2 cache. Only CPU headroom: the frame clock stays 60 Hz, so game timing and behaviour are unchanged.
	// Memory budgets are unchanged too: the original 3DS is the target and the linear heap must stay at 52MB.
	if (R_SUCCEEDED(APT_CheckNew3DS(&g_isNew3DS))) consoleFamily = g_isNew3DS ? "New" : "Old";
	initPerfLogs();
	if (g_isNew3DS) osSetSpeedupEnable(true);
	plat_log("boot: new3ds=%d commit avail %uK, linear heap %uK, main heap %uK\n", (int)g_isNew3DS, (unsigned)(g_commitAvail >> 10), (unsigned)(__ctru_linear_heap_size >> 10), (unsigned)(__ctru_heap_size >> 10));
	romfsInit();
	gfxInitDefault();
	// All stereo layers and the lower LCD share one command buffer per frame.
	cmdBufferBytes = C3D_DEFAULT_CMDBUF_SIZE * (g_isNew3DS ? 4u : 2u);
	while (!C3D_Init(cmdBufferBytes)) {
		if (cmdBufferBytes <= C3D_DEFAULT_CMDBUF_SIZE) { gfxExit(); return 1; }
		cmdBufferBytes /= 2;
	}
	C2D_Init(8192);
	C2D_Prepare(); depth2D();
#if defined(CELESTE_DEBUG) && !defined(CELESTE_REAL_BOTTOM)
	consoleInit(GFX_BOTTOM, nullptr); // profiling builds: timings and the event log on the bottom screen (-DCELESTE_REAL_BOTTOM: the real gameplay bottom screen instead, for emulator checks of its layout)
#endif
	// Same as C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT), with a 24-bit depth buffer for the 3D mountain.
	C3D_RenderTarget *top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
	                          GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
	topTarget = top;
	C3D_RenderTarget *bottom = nullptr;
#if !defined(CELESTE_DEBUG) || defined(CELESTE_REAL_BOTTOM)
	bottom = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, -1); // the gameplay counters live on the bottom screen (2D only: no depth buffer)
	botTarget = bottom;
	C3D_RenderTargetSetOutput(bottom, GFX_BOTTOM, GFX_LEFT, GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
	                          GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
#endif
	aptHook(&aptCookie, aptEvent, nullptr);
#ifdef CELESTE_REMOTE
	hwtStart();
#endif

	bool ok = checkAssets() && loadPages() && game_init(false);
#ifdef CELESTE_DEBUG
	printf("game_init: ok=%d font=%s\n", ok ? 1 : 0, fontOk ? "OK" : "MISSING");
#endif
	fontOk = loadFontTex();
	fontHiOk = loadFontHiTex();
	if (ok) game_ui_begin();
#ifndef CELESTE_DEBUG
	if (!ok) { // no usable game files: the error screen says what to do
		fatalConsole(top, bottom, "The game files are missing or out of date.", assetError ? assetError : "Asset load failed.\nMake the game files again with the\nSD card maker.", true);
		aptUnhook(&aptCookie);
		C2D_Fini(); C3D_Fini(); gfxExit(); romfsExit();
		return 0;
	}
	if (bottom) game_set_bottom_hud(true);
#else
	if (!ok) printf("%s\nHOME to exit.\n", assetError ? assetError : "Asset load failed.\nRebuild with tools/convert.py.");
#ifdef CELESTE_REMOTE
	if (!ok) { hwtFatal(assetError ? assetError : "the game files are missing or out of date"); hwtLeaving(); aptUnhook(&aptCookie); plat_snd_exit(); C2D_Fini(); C3D_Fini(); gfxExit(); romfsExit(); hwtExit(); return 0; }
	if (bottom) game_set_bottom_hud(true);
#endif
	u64 lastSec = osGetTime(); int frames = 0; double fps = 0;
	u64 lastFrame = svcGetSystemTick();
	double updMs = 0, buildMs = 0, gpuMs = 0, audMs = 0, waitMs = 0, endMs = 0;
	int bottomTimer = 0;
#endif
	u64 simDeadline = 0, firstUpdate = 0, firstAudio = 0;
	unsigned logicSteps = 0, skippedTicks = 0;
	bool bottomTouchPending = false;
	bool resumed = false; // this iteration is the first after sleep / HOME
	while (aptMainLoop()) {
#ifdef CELESTE_REMOTE
		if (!hwtFrame()) break; // the PC asked the game to leave
		remotePhase("input");
#endif
		if (!aptIsActive()) { // staged out to the HOME menu (or locked): the system owns the screen, so pause the game
			aptHandleJumpToHome(); // serve a pending jump-to-HOME request if the system is asking for one
			gspWaitForVBlank();
			continue;
		}
		if (aptResumed) {
			aptResumed = false; resumed = true; audioResync = 2;
#ifdef CELESTE_DEBUG
			// restart the timing windows so the suspended time is not counted as a slow frame
			lastFrame = svcGetSystemTick(); lastSec = osGetTime(); frames = 0;
#endif
		}
		// Each pass polls fresh input and advances one fixed logic tick.
		// The renderer consumes the latest state when it can submit a frame.
		bool paced = ok && game_playing();
#ifdef CELESTE_DEBUG
		paced = false;
#endif
		perfFrame = frameStats.count + 1;
		if (resumed) frameStats.previous = 0;
		if (!paced || resumed) simDeadline = 0;
		if (resumed) { logicSteps = 0; bottomTouchPending = false; }
		if (!logicSteps) {
			pageWaitTicks = 0;
			firstUpdate = firstAudio = 0;
			skippedTicks = 0;
		}
		if (paced) {
			const u64 now = svcGetSystemTick();
			if (!simDeadline) simDeadline = now;
			skippedTicks += discardOldTicks(now, simDeadline);
			if (now < simDeadline) svcSleepThread((simDeadline - now) * 1000000000ULL / SYSCLOCK_ARM11);
			simDeadline += simStepTicks;
		}
		const unsigned tickLoadSerial = loadSerial;
		++logicSteps;
		const u64 perfStart = svcGetSystemTick();
		u64 perfAudio = perfStart;
		if (audioResync && --audioResync == 0) plat_snd_resume();
		hidScanInput();
		u32 held = hidKeysHeld();
		u32 pressedNow = hidKeysDown();
		if (resumed) { held = 0; pressedNow = 0; } // ignore buttons held across the suspension
		bottomTouchPending |= (pressedNow & KEY_TOUCH) != 0;
#ifdef TEST_SHORTCUTS // FPS counter and the mountain diagnostics are test-build only
		static bool showFps = false; static double fpsValue = 0; static u64 fpsT0 = osGetTime(); static int fpsFrames = 0;
		fpsFrames++;
		if (osGetTime() - fpsT0 >= 1000) { fpsValue = fpsFrames * 1000.0 / (double)(osGetTime() - fpsT0); fpsFrames = 0; fpsT0 = osGetTime(); }
		if ((held & KEY_START) && (held & KEY_SELECT) && (pressedNow & (KEY_START | KEY_SELECT))) showFps = !showFps; // Start+Select toggles the FPS readout
		if ((held & KEY_SELECT) && !(held & KEY_START)) { // overworld 3D hardware diagnostics: SELECT + Up / Down / Left / Right toggle depth test / culling / plain texture / nearest filter
			extern unsigned g_mtnDbg;
			if (pressedNow & KEY_DUP) g_mtnDbg ^= 1; if (pressedNow & KEY_DDOWN) g_mtnDbg ^= 2; if (pressedNow & KEY_DLEFT) g_mtnDbg ^= 4; if (pressedNow & KEY_DRIGHT) g_mtnDbg ^= 8; if (pressedNow & KEY_X) { extern unsigned g_mtnClipOff; g_mtnClipOff ^= 1; }
#ifdef MTN_DIAG
			{ extern unsigned g_dgFog, g_dgViz, g_dgVtxCol, g_dgVflip, g_dgOrder; if (pressedNow & KEY_R) g_dgOrder ^= 1; if (pressedNow & KEY_A) g_dgFog = (g_dgFog + 1) & 3; if (pressedNow & KEY_B) g_dgViz ^= 1; if (pressedNow & KEY_Y) g_dgVtxCol ^= 1; if (pressedNow & KEY_L) g_dgVflip ^= 1; }
#endif
		}
#endif
		bool levelSelectReq = false;
#ifdef TEST_SHORTCUTS
		static int shotMsg = 0; static bool shotOk = false; static bool shotReq = false;
		if ((held & KEY_SELECT) && (held & KEY_L) && (held & KEY_R) && !(held & KEY_START) && (pressedNow & (KEY_SELECT | KEY_L | KEY_R))) shotReq = true; // Select+L+R: screenshot after this frame is drawn
		levelSelectReq = (held & KEY_START) && (held & KEY_L) && (pressedNow & (KEY_START | KEY_L)) && !(held & KEY_SELECT);
#endif
		if (ok) {
#ifdef CELESTE_DEBUG
			u32 down = hidKeysDown(); if (resumed) down = 0;
			bool sel = held & KEY_SELECT;
			if (sel && (down & KEY_Y)) benchStart();
#else
			const bool sel = false;
#endif
			Input in = {};
			bool autoSkip = false;
			// Circle Pad as an analog stick (vanilla Celeste presses a thumbstick direction at 0.5
			// deflection; raw units are ~+-155, so ON at 78): press at 78, release at 60 (hysteresis
			// so a settled pad can't twitch near the threshold), and the latches reset across the
			// `resumed` gap like the buttons.
			circlePosition cp; hidCircleRead(&cp);
			static bool cpL = false, cpR = false, cpU = false, cpD = false;
			if (resumed) cpL = cpR = cpU = cpD = false;
			const int CP_ON = 78, CP_OFF = 60;
			cpL = cp.dx <= -CP_ON || (cpL && cp.dx <= -CP_OFF);
			cpR = cp.dx >= CP_ON || (cpR && cp.dx >= CP_OFF);
			cpU = cp.dy >= CP_ON || (cpU && cp.dy >= CP_OFF); // dy is up-positive on libctru
			cpD = cp.dy <= -CP_ON || (cpD && cp.dy <= -CP_OFF);
			in.left = (held & KEY_DLEFT) || cpL;
			in.right = (held & KEY_DRIGHT) || cpR;
			in.up = (held & KEY_DUP) || cpU;
			in.down = (held & KEY_DDOWN) || cpD;
			in.jump = held & KEY_A;
			in.jump2 = !sel && (held & KEY_X);
			in.dash = held & KEY_B;
			in.dash2 = !sel && (held & KEY_Y);
			in.grab = !sel && (held & (KEY_R | KEY_L | KEY_ZR | KEY_ZL));
			in.start = held & KEY_START;
			{ // raw buttons for the binding table (the fixed fields above stay the menu mapping)
				auto bit = [&](u32 k, u32 b) { return (held & k) ? b : 0u; }; auto bitD = [&](u32 k, u32 b) { return (pressedNow & k) ? b : 0u; };
				in.rawHeld = bit(KEY_A, BTN_A) | bit(KEY_B, BTN_B) | bit(KEY_X, BTN_X) | bit(KEY_Y, BTN_Y) | bit(KEY_L, BTN_L) | bit(KEY_R, BTN_R) | bit(KEY_ZL, BTN_ZL) | bit(KEY_ZR, BTN_ZR) | bit(KEY_START, BTN_START) | bit(KEY_SELECT, BTN_SELECT) | bit(KEY_DUP, BTN_DUP) | bit(KEY_DDOWN, BTN_DDOWN) | bit(KEY_DLEFT, BTN_DLEFT) | bit(KEY_DRIGHT, BTN_DRIGHT);
				in.rawDown = bitD(KEY_A, BTN_A) | bitD(KEY_B, BTN_B) | bitD(KEY_X, BTN_X) | bitD(KEY_Y, BTN_Y) | bitD(KEY_L, BTN_L) | bitD(KEY_R, BTN_R) | bitD(KEY_ZL, BTN_ZL) | bitD(KEY_ZR, BTN_ZR) | bitD(KEY_START, BTN_START) | bitD(KEY_SELECT, BTN_SELECT) | bitD(KEY_DUP, BTN_DUP) | bitD(KEY_DDOWN, BTN_DDOWN) | bitD(KEY_DLEFT, BTN_DLEFT) | bitD(KEY_DRIGHT, BTN_DRIGHT);
				in.hasRaw = true; in.padL = cpL; in.padR = cpR; in.padU = cpU; in.padD = cpD;
				in.padAX = fminf(fmaxf((float)cp.dx / 155.f, -1.f), 1.f); in.padAY = -fminf(fmaxf((float)cp.dy / 155.f, -1.f), 1.f); // analog aim (dy is up-positive)
			}
			{ touchPosition tp; hidTouchRead(&tp); in.touchHeld = (held & KEY_TOUCH) != 0; in.touchDown = !resumed && (pressedNow & KEY_TOUCH); in.touchX = tp.px; in.touchY = tp.py; }
			in.levelSelect = levelSelectReq;
#ifdef CELESTE_DEBUG
			in.prevRoom = sel && (held & KEY_L) && !(held & KEY_R); // L+R together is the screenshot combo
			in.nextRoom = sel && (held & KEY_R) && !(held & KEY_L);
			in.nextMap = sel && (held & KEY_X);
			u64 t0 = svcGetSystemTick();
			static bool autoTried = false; if (!autoTried) { autoTried = true; autoLoad(); }
#ifdef CELESTE_REMOTE
			remoteFrameStart(); remotePhase("update");
#endif
			if (autoRun.on) autoSkip = autoStep(in);
#endif
			if (!autoSkip) game_update(in);
#ifdef CELESTE_DEBUG
			updMs = ms(svcGetSystemTick() - t0); u64 t0a = svcGetSystemTick();
#endif
#ifdef CELESTE_REMOTE
			remotePhase("audio");
#endif
			perfAudio = svcGetSystemTick();
			game_audio_update();
#ifdef CELESTE_DEBUG
			audMs = ms(svcGetSystemTick() - t0a);
#endif
			if (game_quit_requested()) break;
			if (tickLoadSerial != loadSerial || !game_playing()) {
				simDeadline = 0;
			} else if (paced && !resumed && logicSteps < maxLogicStepsPerDraw) {
				const u64 now = svcGetSystemTick();
				const unsigned minSteps = game_render_60fps() ? 1 : 2;
				if (logicSteps < minSteps || now >= simDeadline) {
					firstUpdate += perfAudio - perfStart;
					firstAudio += now - perfAudio;
					continue;
				}
			}
		}

#ifdef CELESTE_DEBUG
		g_dbgQuads = g_dbgPageSw = g_dbgTinted = 0; g_fastGlyphs = 0; dbgLastPage = -1;
#endif
#ifdef CELESTE_REMOTE
		remotePhase("pages");
#endif
#ifdef CELESTE_REMOTE
		const u64 hsPg = svcGetSystemTick();
#endif
		const u64 perfPages = svcGetSystemTick();
		pgPoll(); pagesDemand(); pfStep();
#ifdef CELESTE_REMOTE
		const double hsPagesMs = hsMs(svcGetSystemTick() - hsPg); double hsVsyncMs = 0, hsFenceMs = 0, hsBotMs = -1, hsEndMs = 0;
#endif
		if (g_gfxError[0]) break; // a page or style import failed at boot or a map start: stop on the error screen below, never start a map with missing graphics (a demand load is not fatal: pagesDemand)
		drewRight = false;
		const float depth = readStereoDepth(ok && g_isNew3DS && game_stereo_allowed(), resumed);
		game_prepare_stereo(depth > 0.f);
		stereoPrepare(depth, resumed);
		if (depth > 0 && !stereoRight) {
			if (game_stereo_mountain()) ++fallbackMountain;
			if (pagePhase == 1) ++fallbackGameplay;
		}
		const u64 perfSync = svcGetSystemTick();
#ifdef CELESTE_REMOTE
		remotePhase("frame_begin (waits for the GPU)");
#endif
#ifdef CELESTE_REMOTE
		{ // C3D_FrameBegin(C3D_FRAME_SYNCDRAW) taken apart, in its order (disassembled): the vblank, then the previous frame's GPU queue
			const u64 a = svcGetSystemTick(); C3D_FrameSync(); const u64 b = svcGetSystemTick(); extern gxCmdQueue_s __C3D_Context_hs __asm__("__C3D_Context"); gxCmdQueueWait(&__C3D_Context_hs, -1); const u64 c = svcGetSystemTick();
			C3D_FrameBegin(0); hsVsyncMs = hsMs(b - a); hsFenceMs = hsMs(c - b);
		}
#else
#ifdef CELESTE_DEBUG
		u64 dbgPreBegin = svcGetSystemTick();
#endif
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
#ifdef CELESTE_DEBUG
		waitMs = ms(svcGetSystemTick() - dbgPreBegin);
#endif
#endif
		const u64 perfTop = svcGetSystemTick();
		rtInFrame = true;
		// FrameBegin has waited for the previous screen swap. Keep the lower LCD monoscopic.
		gfxSet3D(stereoRight != nullptr);
		gxQ = stereoRight ? 6 : 4; // each screen clear costs at most two queue entries
		gxTransferLimit = 32 - (stereoRight ? 4 : 3);
#ifdef CELESTE_REMOTE
		hwtShotPoint(); // here the last frame is fully drawn and nothing of the next one has run
#endif
		tilesReap(); sqReap();
		mtnDynUsed = 0; mtnClipUsed = 0; mtnDynFrame ^= 1; // the dynamic vertex ring (plat_tris, the mountain) restarts every frame
		if (stereoRight) screenClear(stereoRight, C3D_CLEAR_COLOR);
		screenClear(top, C3D_CLEAR_COLOR); topDepthClean = false;
		fitMode = ok ? game_screen_fit() : 0;
		C2D_SceneBegin(top); applyFitView(); depth2D();
#ifdef CELESTE_DEBUG
		u64 t1 = svcGetSystemTick();
#endif
#ifdef CELESTE_REMOTE
		remotePhase("render");
#endif
		if (ok) game_render();
#ifdef CELESTE_DEBUG
		buildMs = ms(svcGetSystemTick() - t1);
#endif
#ifdef TEST_SHORTCUTS
		if (ok && showFps) game_draw_fps(fpsValue);
#endif
#ifdef MTN_DIAG
		if (ok) { extern unsigned g_dgFog, g_dgViz, g_dgVtxCol, g_dgVflip, g_dgOrder, g_mtnDbg, g_mtnClipOff; static const char *fn[4] = {"off", "0", "0.5", "1"}; char b[220];
			snprintf(b, sizeof b, "A fog:%s B viz:%u Y vc:%u L vf:%u R old:%u X clip:%s dpad U%u D%u L%u R%u", fn[g_dgFog & 3], g_dgViz, g_dgVtxCol, g_dgVflip, g_dgOrder, g_mtnClipOff ? "off" : "on", g_mtnDbg & 1, (g_mtnDbg >> 1) & 1, (g_mtnDbg >> 2) & 1, (g_mtnDbg >> 3) & 1);
			game_draw_toast(b); }
#endif
#ifdef TEST_SHORTCUTS
		if (ok && shotMsg > 0) { game_draw_toast(shotOk ? "Screenshot saved" : "Screenshot FAILED"); shotMsg--; }
#endif
		const u64 perfLower = svcGetSystemTick();
		static unsigned botPhase = 0;
#ifdef CELESTE_REMOTE
		const u64 hsBotT = svcGetSystemTick();
#endif
		const unsigned botInterval = g_reduceDecor ? (g_isNew3DS ? 3u : 4u) : (g_isNew3DS ? 2u : 3u);
		botPhase += logicSteps;
		const bool drawBottom = bottom && (botPhase >= botInterval || !frameStats.count || bottomTouchPending);
		bottomTouchPending = false;
		if (drawBottom) {
			gpuPrepare(); screenClear(bottom, C3D_CLEAR_COLOR);
			C2D_SceneBegin(bottom); C2D_ViewReset(); depth2D();
			game_bottom_steps(botPhase); botPhase = 0;
			if (ok) game_render_bottom();
		}
		const u64 perfFinish = svcGetSystemTick();
#ifdef CELESTE_REMOTE
		if (drawBottom) hsBotMs = hsMs(svcGetSystemTick() - hsBotT);
		HS_QUEUE(); const u64 hsEndT = svcGetSystemTick();
#endif
#ifdef GPU_READBACK
		if (gpuLive) gpuDrain(); // C3D_FrameEnd expects the stopped queue
#endif
#ifdef CELESTE_REMOTE
		remotePhase("frame_end");
#endif
#ifdef CELESTE_DEBUG
		u64 dbgPreEnd = svcGetSystemTick();
#endif
		C3D_FrameEnd(0); rtInFrame = false; rtFlushFree();
		const float usage = C3D_GetCmdBufUsage();




		if (usage > cmdPeak) {
			cmdPeak = usage;
			cmdPeakMap = pagePhase == 1 ? pageMapIdx : -1;
			cmdPeakRoom = pagePhase == 1 ? pageRoom : -1;
		}
		if (drewRight) ++stereoDrawFrames;
		if (ok) frameStats.add(perfStart, perfAudio, perfPages, perfSync, perfTop, perfLower, perfFinish, drawBottom, paced && game_playing(), depth > 0.f, firstUpdate, firstAudio, logicSteps, skippedTicks);
		logicSteps = 0;
#ifdef CELESTE_DEBUG
		endMs = ms(svcGetSystemTick() - dbgPreEnd);
#endif
#ifdef CELESTE_REMOTE
		hsEndMs = hsMs(svcGetSystemTick() - hsEndT);
#endif
#ifdef TEST_SHORTCUTS
		if (shotReq || autoShotReq) { shotReq = false; autoShotReq = false; shotOk = shotCapture(top, bottom); shotMsg = 90; }
#endif
#ifdef CELESTE_DEBUG
		gpuMs = C3D_GetDrawingTime();
		u64 now = svcGetSystemTick();
		double frameMs = ms(now - lastFrame); lastFrame = now;
		if (!autoRun.waitAck) { gdFrames++; gdUpd += updMs; gdBuild += buildMs; gdGpu += gpuMs; gdFrame += frameMs; if (frameMs > gdFrameMax) gdFrameMax = frameMs; }
		if (!autoRun.waitAck && !resumed && !dpSkipFrame) dp.add(frameMs, updMs, audMs, buildMs, waitMs, endMs);
		dpSkipFrame = false;
#ifdef CELESTE_REMOTE
		{
			static bool hsPrevBot = false; // C3D_GetDrawingTime read here is the previous frame's
			if (!autoRun.waitAck && !resumed) {
				hs[HS_FRAME].add(frameMs); if (frameMs > 17.5) hsSlow++; if (frameMs > 34.0) hsVerySlow++;
				hs[HS_UPDATE].add(updMs); hs[HS_AUDIO].add(audMs); hs[HS_PAGES].add(hsPagesMs); hs[HS_VSYNC].add(hsVsyncMs); hs[HS_FENCE].add(hsFenceMs);
				hs[HS_TOP].add(buildMs); if (hsBotMs >= 0) hs[HS_BOT].add(hsBotMs); hs[HS_END].add(hsEndMs); hs[HS_PROC].add(C3D_GetProcessingTime());
				hs[hsPrevBot ? HS_GPU_BOT : HS_GPU_NOBOT].add(gpuMs);
				hs[HS_DRAINMS].add(hsDrainMs); hs[HS_DRAINS].add(hsDrains); hs[HS_KICKS].add(hsKicks); hs[HS_GXPEAK].add(hsPeak); hs[HS_DRAWS].add(drawCalls);
				hs[HS_QUADS].add(g_dbgQuads); hs[HS_PAGESW].add(g_dbgPageSw); hs[HS_TINTED].add(g_dbgTinted); hs[HS_CMDBUF].add(C3D_GetCmdBufUsage() * 100.0);
				hs[HS_CLEARQUAD].add(hsClearQuad); hs[HS_SUBSKIP].add(hsSubSkip); hs[HS_XFERNO].add(hsXferNo);
			}
			hsPrevBot = hsBotMs >= 0; hsDrainMs = 0; hsDrains = hsKicks = hsPeak = hsClearQuad = hsSubSkip = hsXferNo = 0;
		}
#endif
		if (bench.on && resumed) bench.on = false; // a benchmark interrupted by sleep is not valid: abandon it
		if (resumed) game_log("resumed");
		if (bench.on) { // spike finder (profiling builds only): frames over 2 ms update / 1 ms audio / 4 ms draw
			if (updMs > 2.0) { spUpd++; if (updMs > spUpdMax) { spUpdMax = updMs; snprintf(spUpdRoom, sizeof spUpdRoom, "%s", game_room_name()); } }
			if (audMs > 1.0) { spAud++; if (audMs > spAudMax) { spAudMax = audMs; snprintf(spAudRoom, sizeof spAudRoom, "%s", game_room_name()); } }
			if (buildMs > 4.0) { spDraw++; if (buildMs > spDrawMax) spDrawMax = buildMs; }
		}
		if (bench.on) {
			bench.frames++;
			bench.update.add(updMs); bench.build.add(buildMs); bench.gpu.add(gpuMs);
			if (bench.frames > 2) { // the first frames include the reset
				bench.frame.add(frameMs);
				if (frameMs > 17.5) bench.slow++;
				if (frameMs > bench.worstFrame) { bench.worstFrame = frameMs; snprintf(bench.worstRoom, sizeof bench.worstRoom, "%s", game_room_name()); }
			}
			bench.drawSum += drawCalls; if (drawCalls > bench.drawMax) bench.drawMax = drawCalls;
			if (bench.frames > 2) benchRoomFrame(updMs, audMs, buildMs, gpuMs, frameMs);
			if (!game_tas_running()) benchFinish();
		}
#ifdef CELESTE_REMOTE
		remoteFrameEnd(updMs, audMs, buildMs, gpuMs, resumed);
#endif
		frames++;
		u64 sec = osGetTime();
		if (sec - lastSec >= 1000) { fps = frames * 1000.0 / (sec - lastSec); frames = 0; lastSec = sec; }
		if (ok && !bottom && ++bottomTimer >= 20) { bottomTimer = 0; drawBottom(fps, updMs, buildMs, gpuMs); }
#endif
		resumed = false;
	}
	// Shutdown (menu "Exit", or aptMainLoop() == false when closed from the HOME menu): drain the GPU, then
	// release everything in reverse order of creation. No files are held open between frames.
#ifdef CELESTE_REMOTE
	hwtLeaving();
#endif
	game_save_flush(); plat_save_drain(); // menu Exit / HOME close: a pending debounced save is written before the process ends
	pgDrain();
	if (warmQueued) LightEvent_Wait(&warmDone);
	frameStats.write();
	for (void *data : sharedPixels) free(data);
	if (*pendingMap) { LightEvent_Wait(&mapReady); free(prefetchedMap); }
	free(mountainModel);
	for (auto &entry : menuPixels) free(entry.pixels);
	menuPixels.clear();
	aptUnhook(&aptCookie);
	stereoRelease(); gfxSet3D(false);
	gspWaitForP3D();
	for (int i = 0; i < pageCount + styCount; i++) if (pageRes[i]) C3D_TexDelete(&pages[i]);
	if (fontOk) C3D_TexDelete(&fontTex);
	if (fontHiOk) C3D_TexDelete(&fontHiTex);
	if (g_gfxError[0]) fatalConsole(top, bottom, "The game stopped loading graphics.", g_gfxError, false); // after the textures are released
	if (top) C3D_RenderTargetDelete(top);
	plat_snd_exit(); C2D_Fini(); C3D_Fini(); gfxExit(); romfsExit();
#ifdef CELESTE_REMOTE
	hwtExit();
#endif
	return 0;
}
