// Thin platform layer shared by the 3DS build (main_3ds.cpp) and the PC test harness (host/main_host.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define VIEW_W 320
#define VIEW_H 180
#define GAME_LOG_LINES 12
// Test shortcuts (Start+L: chapter select with all chapters unlocked). On in current test builds; build with -DNO_TEST_SHORTCUTS to remove them
// (packaging: CELESTE_EXTRA=-DNO_TEST_SHORTCUTS bash packaging/package_cia.sh).
#ifndef NO_TEST_SHORTCUTS
#define TEST_SHORTCUTS 1
#endif
void game_draw_toast(const char *msg); // brief top-left message (screenshot confirmation, Select+L+R)
void game_draw_fps(double fps); // small FPS readout in the top right of the top screen (main_3ds toggles it with Start+Select)
#define UI_W 400 // the real top-screen area (400x225 of 400x240): the Overworld UI draws in these units, gameplay in VIEW_W x VIEW_H (scaled 1.25)
#define UI_H 225

// Raw console buttons (the 3DS sends them every frame; the game maps them to actions through the saved binding table, settings.cpp)
enum { BTN_A = 1 << 0, BTN_B = 1 << 1, BTN_X = 1 << 2, BTN_Y = 1 << 3, BTN_L = 1 << 4, BTN_R = 1 << 5, BTN_ZL = 1 << 6, BTN_ZR = 1 << 7, BTN_START = 1 << 8, BTN_SELECT = 1 << 9,
       BTN_DUP = 1 << 10, BTN_DDOWN = 1 << 11, BTN_DLEFT = 1 << 12, BTN_DRIGHT = 1 << 13 };
struct Input {
	uint32_t rawHeld = 0, rawDown = 0; bool hasRaw = false; bool padL = false, padR = false, padU = false, padD = false; // hasRaw: gameplay actions come from the bindings (padX: the circle pad, always movement)
	bool talk = false, crouch = false;      // bound Talk / Crouch Dash (derived from the raw buttons)
	float padAX = 0.f, padAY = 0.f;         // circle pad as an analog aim, -1..1, +Y down (Input.Aim analog; used by ThreeSixtyDashing only)
	bool left, right, up, down;
	bool jump, dash, grab;           // held state; presses are derived in game.cpp
	bool jump2, dash2;               // second binding (Y jump, B dash): a press on either counts
	bool start;                      // pause (TAS playback only)
	bool prevRoom, nextRoom, nextMap; // debug, edge-triggered in game.cpp
	bool touchDown = false, touchHeld = false; int touchX = 0, touchY = 0; // bottom-screen stylus/finger (320x240): the Retry button
	bool levelSelect;                // Start+L (test builds, see TEST_SHORTCUTS): opens the chapter select with everything unlocked
};

// Draws the source rect (sx,sy,sw,sh) of atlas page `page` so that its point (ox,oy) lands on
// view pixel (x,y), scaled by (scx,scy) around that point (negative scale mirrors).
// If tint != 0, RGB is replaced by the tint colour (0xRRGGBBAA) and alpha multiplied.
void plat_draw(int page, int sx, int sy, int sw, int sh, float x, float y,
               float ox, float oy, float scx, float scy, uint32_t tint);
// plat_draw_rot: same draw but rotated by `rot` radians (clockwise) around the
// (ox, oy) image pivot, which stays at screen point (x, y).
void plat_draw_rot(int page, int sx, int sy, int sw, int sh, float x, float y,
                   float ox, float oy, float scx, float scy, float rot, uint32_t tint);
void plat_rect(float x, float y, float w, float h, uint32_t rgba);
// plat_rects: n rects (x, y, w, h each, game space, w and h > 0) of ONE opaque colour. Draws exactly the pixels n plat_rect calls would (every rect is snapped to whole screen pixels first),
// but as the union of those pixels in the fewest rects (rectunion.h): a 1px line drawn as one rect per column becomes a handful of runs.
int plat_rects(const float *xywh, int n, uint32_t rgba); // returns the number of quads drawn
int plat_battery(bool *charging); // the battery charge in percent (0..100) and whether it charges; -1 when it cannot be read (the host)
// A solid triangle in the current 2D space (the space and plat_wipe_fit mapping of plat_rect), colour 0xRRGGBBAA, covering the pixels whose centres it contains: ScreenWipe.DrawPrimitives. Corners may lie far
// outside the screen (clip2d.h). One citro2d triangle (3 vertices) per piece, no GX queue entry.
void plat_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba);
// n filled 32-segment circles (DreamWipe's fans: corner i at angle i / 32 * 2 PI from +X), xyr = n x (centre x, centre y, radius > 0), same space as plat_tri. The 3DS draws one static vertex buffer per
// circle (no per-vertex CPU work, nothing from citro2d's per-frame budget); a circle may stick out of the screen by its radius, like any partly visible sprite. false: not drawn (use plat_tri).
bool plat_circles32(const float *xyr, int n, uint32_t rgba);
// plat_submit: hand the draws recorded so far to the GPU now (citro3d only runs its queue from C3D_FrameEnd otherwise, so the GPU idles during the whole CPU build of the frame). No effect on the picture;
// ignored inside a render-target pass. 3DS: does something only in a build with EXTRA=-DGPU_MIDFRAME (off by default: slower on hardware; main_3ds.cpp). The host harness ignores it.
void plat_submit();
// Draws glyph rect (sx,sy,sw,sh) of the font page with its top-left at view (x,y), scaled (scx,scy), rotated by rot radians around its top-left; colour = rgba (0xRRGGBBAA).
void plat_glyph(int sx, int sy, int sw, int sh, float x, float y, float scx, float scy, float rot, uint32_t rgba);
// View zoom (Level.Render's final blit of the 320x180 gameplay buffer): while on, every game-space (not plat_ui / bottom screen) draw below is mapped by
// p' = (p - (cx, cy)) * s + (cx, cy) + (ox, oy) and its size multiplied by s. Off = identity.
extern bool plat_zoomOn; extern float plat_zoomS, plat_zoomCx, plat_zoomCy, plat_zoomOx, plat_zoomOy;
static inline void plat_zv(float &x, float &y) { x = (x - plat_zoomCx) * plat_zoomS + plat_zoomCx + plat_zoomOx; y = (y - plat_zoomCy) * plat_zoomS + plat_zoomCy + plat_zoomOy; }
void plat_additive(bool on); // BlendState.Additive for the draws that follow (HiresSnow); false restores alpha blending
// Colour-only blends for opaque flat quads on the screen (the Approximate colour grade): dst - src, dst * 2 src, dst + src (clamped); PB_NORMAL restores alpha blending
enum { PB_NORMAL, PB_SUB, PB_GAIN2, PB_ADD };
void plat_blend_mode(int mode);
// plat_ui(true): the following 2D calls take coordinates in the 400x225 screen units (no 1.25x scaling); false: the 320x180 game view
void plat_ui(bool on);
// plat_tint_mode(true): a plat_draw tint colour multiplies the texture (XNA Color), false: it replaces the colour (flat silhouettes)
void plat_tint_mode(bool multiply);
// Draws source rect (sx,sy,sw,sh) of the hi-res menu font page (font_hi) into the destination rect (x,y,dw,dh) of the current space; colour = rgba
void plat_glyph_hi(int sx, int sy, int sw, int sh, float x, float y, float dw, float dh, uint32_t rgba, float rot = 0.f); // rot: radians clockwise around the glyph top-left (OuiJournal)
extern float plat_alpha; // multiplies the alpha of plat_draw (1 = opaque)
// Per-map styleground page set (tools/convert.py export_style): loads `count` pages sty_<key>_<k> after the atlas pages (replacing the previous map's), returns the
// page index of the first one (= the atlas page count) or -1 when they cannot be loaded. count 0 just releases the old set.
int plat_style_pages(const char *key, int count);
// Loads a whole file from the asset folder (romfs on 3DS). Caller frees.
uint8_t *plat_load(const char *name, size_t *size);
bool plat_asset_exists(const char *name); // same asset search paths as plat_load, without reading the file
void plat_log(const char *fmt, ...);
// Text entry for the save name: the 3DS system software keyboard (swkbd, touch on the bottom screen), 2 buttons (Cancel / OK), not empty, at most maxChars characters,
// pre-filled with `initial`. Returns false on Cancel (out untouched). Host: HOST-ONLY stand-in, the CELESTE_TEXT env var (else `initial`).
bool plat_text_input(const char *hint, const char *initial, char *out, int maxChars);
// Save files (SD card on the 3DS). Read returns a malloc'd copy or nullptr; write with size 0 deletes.
uint8_t *plat_save_read(int slot, size_t *size);
bool plat_save_write(int slot, const void *data, size_t size); // size 0 deletes the slot; false = the write failed (the previous save is untouched)
// Asynchronous write (the 3DS SD card takes hundreds of ms per atomic save: a background thread does it). The data is copied before the call returns; a newer request for a slot that has
// not started yet replaces the older one (coalesced, the last state wins); every other plat_save_* call and plat_save_drain wait for the queue first. A failed write is reported later
// by plat_save_take_failed (slot, or -1), the caller then raises FileErrorOverlay. size 0 = delete (always synchronous).
bool plat_save_write_async(int slot, const void *data, size_t size);
void plat_save_drain();       // block until every queued write has finished (HOME / sleep / exit)
int plat_save_take_failed();  // slot of a finished async write that failed (each reported once), or -1
bool plat_save_open(); // UserIO.Open(Mode.Read): the save storage can be opened (false -> OuiFileSelect raises FileErrorOverlay(Load))
bool plat_save_exists(int slot); // a file is there (after recovering an interrupted write), whether or not it can be read
bool plat_save_quarantine(int slot); // moves a slot's file aside as save<N>.bin.bad (a damaged save the player deletes: kept, never overwritten)

// ---- 3D backend for the Overworld mountain (MountainModel): citro3d on the 3DS, a small software rasterizer on the host.
// View matrices are XNA row-vector matrices (v * M), 16 floats row-major: clip = v * view * projection. The projection is set by plat3d_begin.
struct Vtx3 { float x, y, z, u, v, r, g, b, a; };
enum { P3_TEXTURE, P3_MOUNTAIN, P3_MOUNTAIN_EASE, P3_FILL }; // Texture.fx (tex * vertex color), MountainRender.fx Single / Easing (fog from the model position), flat vertex color
enum { P3_CULL_NONE, P3_CULL_CW, P3_CULL_CCW };     // XNA CullMode
struct P3State { int mode = P3_TEXTURE, cull = P3_CULL_NONE; bool depthTest = true, depthWrite = true, blend = false, wrap = false; float ease = 0, fog[3] = {0, 0, 0}; };
// Offscreen colour buffers (render targets) for the full-screen passes (lighting, bloom, distort, ...): w x h pixels of the 320x180 game view, so a
// 320x180 target is 1:1 and a 160x90 one is the Half resolution mode. plat_rt_set routes the following 2D calls (plat_draw / plat_rect / plat_tris, game space)
// into the target, mapped 1:1 onto it (no 1.25 scale, no zoom); -1 returns to the screen. RGBA, no depth. Draws INTO a target blend source-over with a premultiplied result (see plat_rt_draw_sub).
// plat_rt_clear takes the colour as stored (PREMULTIPLIED rgba).
enum { RT_BLEND_ALPHA, RT_BLEND_ADD, RT_BLEND_MULT }; // source over (straight alpha) / dest + src * alpha / dest * src
int plat_rt_create(int w, int h);       // handle, or -1 when it cannot be allocated
// A SPARE target, for a cache that can be redrawn or done without (nearest sampling): -1 unless the video memory is plentiful, and a later plat_rt_create that does not
// fit takes it away; plat_rt_spare_alive is then false and the owner must drop the handle (not free it). One at a time.
int plat_rt_create_spare(int w, int h);
bool plat_rt_spare_alive(int rt);
void plat_rt_free(int rt);
void plat_rt_set(int rt);
void plat_rt_clear(uint32_t rgba);      // clears the current plat_rt_set target
void plat_rt_draw(int rt, int blend, float alpha);
// Targets hold PREMULTIPLIED colour (dst.rgb = src.rgb*a + dst.rgb*(1-a), dst.a = a + dst.a*(1-a)). plat_rt_draw_sub draws a texel rect of a target 1:1 at a game
// position over the current screen target with premultiplied source-over; bracket a batch of them with _begin / _end (one blend-state change, no per-quad flush).
void plat_rt_draw_sub_begin();
void plat_rt_draw_sub(int rt, int sx, int sy, int sw, int sh, float x, float y);
void plat_rt_draw_sub_end();
void plat_rt_draw_rect(int rt, float sx, float sy, float sw, float sh, float x, float y); // Farewell lightning: a source rect (target pixels) at game position (x, y), size (sw, sh) game units, premultiplied source-over
void plat_rt_draw(int rt, int blend, float alpha); // draws the whole target over the 320x180 game view of the current screen target
// Effects passes (lighting). plat_rt_origin: game-space offset added to every 2D draw into target rt (so a target can cover rows above y = 0); plat_rt_base: plat_rt_set(-1) returns to
// this target instead of the screen while a pass is open (-1 = the screen again), so nested targets (tile cache bakes, lightning) come back to it. plat_rt_blit: the whole target
// (w x h texels) drawn into the game-space rect (x, y, w, h) of the current target; RT_BLIT_OVER = premultiplied source-over (nearest filter, the gameplay buffer),
// RT_BLIT_DARKEN = dst.rgb -= src.rgb, alpha kept (linear filter; GFX.DestinationTransparencySubtract). plat_color_tris: untextured triangles with vertex colour (0..1),
// CT_SUBTRACT = dst.rgb -= src.rgb, alpha kept (LightingRenderer's gradients; the light buffer is cleared to the darkness and the lights are subtracted from it).
enum { RT_BLIT_OVER, RT_BLIT_DARKEN, RT_BLIT_MASKRGB, RT_BLIT_ADDMASK, RT_BLIT_OVERLIN }; // MASKRGB: dst.rgb = src.rgb, dst alpha kept (BloomRenderer.BlurredScreenToMask); ADDMASK: dst.rgb += src.rgb * src.a, alpha kept (AdditiveMaskToScreen); `alpha` multiplies rgb and a of the source // OVERLIN: RT_BLIT_OVER with a linear filter (a scaled-up target, SamplerState.LinearClamp)
int plat_rt_height(int rt); // the target's height in texels (0 when unused)
void plat_rt_unit(int rt); // the target's texels are 1:1 game pixels whatever its width (the default scale is width / 320: 384 px wide would draw at 1.2): the mirror targets, 384 x 244 around the 320 x 180 view
void plat_rt_origin(int rt, float ox, float oy);
void plat_rt_base(int rt);
void plat_rt_blit(int rt, int mode, float x, float y, float w, float h, float alpha = 1.f, bool flipX = false); // flipX: SpriteEffects.FlipHorizontally (MirrorMode): the texels mirrored inside the same destination rect
// GaussianBlur.fx GaussianBlur9, one direction: the current plat_rt_set target (cleared) += sum over taps k = -4..4 of weight(|k|) * src(texel + k * step), weights 0.18 0.15 0.12 0.09 0.05, step in SOURCE texels
void plat_rt_blur(int src, bool horizontal, float step);
// The same with any tap list: the current target (cleared) += sum of w[i] * src(texel + off[i] source texels), linear filter (integer offsets sample texels exactly)
void plat_rt_blur_taps(int src, bool horizontal, int n, const float *off, const float *w);
// Vertical taps for the destination rows y0 .. y1 - 1 only (source and current target the same size, 1:1): row y of the current target (cleared) += sum of w[i] * src(row y + off[i]), integer offsets, no filtering.
// A caller keeps taps inside the image by splitting the border rows into their own call (clamp-to-edge = folded weights): NorthernLights.
// Mirrors.fx on blends only (MirrorSurfaces): all positions are TEXELS of the current target, no origin offset or zoom.
// plat_rt_clear_texels: the rect := transparent black. plat_rt_mul_dsta: the rect (dx, dy, sw, sh) := src texels (sx, sy, sw, sh) * the rect's own alpha (rgb and a, nearest): the mask's alpha in the target selects
// and weights a shifted copy of the source. plat_rt_mirror_tint: the whole target's rgb := min(1, rgb * (0.75, 0.75, 1.4)) (about 0.4 % off: 8-bit blend constants), alpha kept.
void plat_rt_clear_texels(int x, int y, int w, int h);
void plat_rt_mul_dsta(int src, int sx, int sy, int sw, int sh, int dx, int dy);
void plat_rt_mirror_tint();
// DustEdges.fx on blends (spinners.cpp). Texel coordinates of the current target, 1:1; every call keeps what it does not name.
// plat_rt_max_shift: dst = max(dst, src shifted by (dx, dy)) per channel. plat_fxtex_wrap: the texture repeats (any UV). plat_rt_dust_noise: the target's ALPHA += texel alpha of A * (1 - ease) + of B * ease,
// both sampled linearly over the whole target with u from uA / uB across 1.0 per target width and v from vA / vB across 72 / 128 per target height (a 128 x 128 noise texture). plat_rt_copy_rgb: dst.rgb = src.rgb.
// plat_rt_dust_rgb_zero: dst.rgb = 0. plat_rt_dust_add: dst.rgb +/-= src.rgb * (r, g, b), only where src.a >= alphaRef (alphaRef < 0: everywhere).
void plat_rt_max_shift(int src, int dx, int dy);
// The whole target over the game-space rect (x, y, w, h) of the current target in one colour: dst.rgb = (r, g, b) * src.rgb + dst.rgb * (1 - src.a), nearest filter
// (a white premultiplied silhouette comes out in that colour). Dust outlines, Approximate mode.
void plat_rt_blit_flat(int rt, float x, float y, float w, float h, float r, float g, float b);
void plat_fxtex_wrap(int tex);
void plat_rt_dust_noise(int texA, float uA, float vA, int texB, float uB, float vB, float ease);
void plat_rt_copy_rgb(int src);
void plat_rt_dust_rgb_zero();
void plat_rt_dust_add(int src, float r, float g, float b, bool subtract, int alphaRef);
// Glitch.fx on blends (bloom.cpp). plat_rt_copy_runs: replaces the destination rects with the (nearest sampled) source rects of src, one batch; a 1-texel-wide source rect stretched over a wider
// destination rect is a block of one colour. plat_rt_add_rows: for n rows from y0 (the whole width), dst.rgb += k.rgb * dst.a and dst.a += k.a * dst.a, k = the 8-bit rgba of rowK[i] (0xRRGGBBAA).
struct GlitchRun { int sx, sy, sw, sh, dx, dy, dw, dh; };
void plat_rt_copy_runs(int src, const GlitchRun *runs, int n);
void plat_rt_add_rows(const uint32_t *rowK, int y0, int n);
void plat_rt_blur_rows(int src, int y0, int y1, int n, const float *off, const float *w);
// A render target with a depth buffer: plat3d_* draws go into it while it is the current target (plat_rt_set), with the view's 400x225 at its top left.
int plat_rt_create3d(int w, int h);
// CPU access to a target (ColorGrade / Distort have no GPU equivalent: dependent texture reads): plat_rt_read copies the target's w x h pixels to dst (row 0 = top, 0xRRGGBBAA, premultiplied as
// stored), plat_rt_write puts them back. 3DS: a GX display transfer to / from a linear buffer. Both return false when they cannot (the pass is then skipped).
bool plat_rt_read(int rt, uint32_t *dst);
bool plat_rt_write(int rt, const uint32_t *src);
// Whether plat_rt_read returns the target as drawn THIS frame. True on the 3DS unless built with NO_GPU_READBACK; without it inside a frame the transfer is only queued (citro3d runs its GX queue at C3D_FrameEnd), so a
// read returns what an earlier transfer left. Passes that need this frame's pixels must not run then (the CPU colour grade, the CPU Distort loop, the poem and breathing smoke). The burst displacement mesh still reads: it takes the
// previous map. Host: true (NO_READBACK=1 makes it false, to run the 3DS paths there).
bool plat_rt_read_current();
// plat_rt_write with the vertically flipped transfer in every build: the Pico-8 frame upload, left as it was (GPU_READBACK builds turn plat_rt_write's rows the other way).
bool plat_rt_write_flipped(int rt, const uint32_t *src);
// Static 8 x 8 tile quads, drawn from a vertex buffer instead of one plat_draw each (3DS builds with -DTILE_VBO; elsewhere plat_tiles_create returns -1 and the caller draws tile by tile).
struct PTileQuad { int16_t x, y; uint16_t page, u, v; }; // position in game units from the chunk's origin, texel position of the tile on the atlas page
int plat_tiles_create(const PTileQuad *q, int n);   // a handle, or -1
bool plat_tiles_draw(int h, float x, float y);      // the chunk's origin at view position (x, y); the pixels plat_draw would give. false (nothing drawn): zoom, a page not resident
bool plat_tiles_ready(int h);                       // false: plat_tiles_draw would refuse now
void plat_tiles_free(int h);                        // safe during a frame: the memory goes once the GPU is done with it
// -DPAGE_PREFETCH (3DS; otherwise nothing happens): the rooms the player can walk into next. A map in room mode then loads their atlas pages in the background while memory allows.
void plat_pages_prefetch_rooms(const int *rooms, int n);
// Static sprite quads (the crystal spinners; 3DS builds with -DSPINNER_VBO, elsewhere plat_squads_add refuses). A quad holds the parameters of the plat_draw / plat_draw_rot call (scale 1) it replaces:
// the pivot in half game units from an origin the caller keeps, the anchor (ox, oy) in texels, rot in quarter turns (0 = the snapped path of plat_draw), black = tinted solid black (else untinted).
struct PSQuad { uint16_t page, sx, sy, sw, sh; int16_t x2, y2; int8_t ox, oy; uint8_t rot, black; };
int plat_squads_add(int stream, const PSQuad *q, int n);   // appends to stream 0..3: the index of the first quad, or -1 (no buffers, or full: everything is dropped before the next frame)
int plat_squads_generation();                              // changes when everything was dropped: earlier indices are void then
bool plat_squads_ready(int page);                          // false: zoom, the page is not resident
void plat_squads_draw(int stream, int page, int first, int count, float x, float y); // the origin at view position (x, y)
void plat_squads_reset(bool release);                      // drop everything before the next frame (release: also free the memory)
// Sample this target without filtering (plat_rt_draw_sub of pixel art baked into it; a new target filters linearly on the 3DS, the host always takes the nearest texel).
void plat_rt_point(int rt);
// The MagicGlow gather (the heart poem and BreathingMinigame smoke): the current target := the sum over k of weight[k] * src(uv + (0, offY[k])) * noise(uv.x, uv.y * 0.5 + ease).r, in all four channels.
// uv = the target pixel's centre over the target (0..1); src is sampled bilinearly over its image (rows clamped to it), the noise (a plat_fxtex made repeating with plat_fxtex_wrap) bilinear and repeating.
// Term 0 replaces the target (no clear needed), the others are added; every term is rounded to 8 bits and the sum clamped as it grows, like the shader's saturated output. false: nothing drawn.
bool plat_rt_glow(int src, int noiseTex, float ease, int n, const float *offY, const float *weight);
// A small runtime RGBA8 texture (straight alpha) for the effect textures: bloom gradient. plat_fxtex_draw: premultiplied-blend alpha draw of the whole texture into the game-space rect (x, y, w, h)
// of the current target, tinted white * alpha. Returns -1 / does nothing when it cannot be allocated.
int plat_fxtex_create(int w, int h, const uint8_t *rgba);
void plat_fxtex_draw(int tex, float x, float y, float w, float h, float alpha);
void plat_fxtex_draw_sub(int tex, float x, float y, float w, float h, float alpha, int sx, int sy, int sw, int sh); // the same for the texel rectangle (sx, sy, sw, sh) of the texture (MTexture.Draw with a clip rectangle)
void plat_fxtex_free(int tex);
void plat_fxtex_mul(int tex, float x, float y, float w, float h, int sw, int sh); // the current target's rgba multiplied by the texels (0, 0, sw, sh) of the texture over the rect (a fade mask)
struct CVtx { float x, y, r, g, b, a; };
enum { CT_SUBTRACT, CT_MAX, CT_MIN }; // CT_MAX / CT_MIN: dst = max / min(dst, src) per channel (LightingRenderer GradientBlendState / OccludeBlendState)
void plat_color_tris(const CVtx *v, int n, int mode);
// The texel rect (sx, sy, sw, sh) of target rt into the game-space rect (x, y, w, h) of the current target, linear filter: dst.rgb -= src.rgb * (r, g, b), alpha kept
// (LightingRenderer.DrawLight: a light's shadow cell times its colour, subtracted from the inverted light buffer).
void plat_rt_blit_sub_tint(int rt, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float r, float g, float b);
// Runtime loaded 2D images (the chapter complete screens): a power-of-two texture of romfs gfx/<name>.t3x (3DS) / cache/<name>.rgba (host), drawn as a
// source rect (in texels) to a destination rect in 400x225 UI units. Free them with plat_img_free when the screen ends.
int plat_img_load(const char *name);   // handle, or -1 if the file is missing / out of memory
void plat_img_draw(int img, float sx, float sy, float sw, float sh, float x, float y, float dw, float dh, float alpha, bool flipX = false); // flipX: the source rect mirrored inside the same destination rect
void plat_img_free(int img);
void plat3d_release();                                // frees every mountain texture and mesh (the Overworld is gone): a level needs the linear heap, the next Overworld reloads them
int plat3d_texture(const char *name);                 // "mtn_terrain0"...: loads the converted texture, -1 if it is missing
int plat3d_mesh(const float *xyzuv, int n);            // static triangle list of (x, y, z, u, v) for the MOUNTAIN modes (fog is derived from x, z)
#ifdef __3DS__
extern bool g_isNew3DS;
inline bool g_reduceDecor = false; // Set by frame timing, independent of the saved quality setting.
inline bool plat_low_power() { return !g_isNew3DS; }
float plat_slot_timer(bool begin);
void plat_warm_shared_pages();
void plat_prepare_chapter(int area, const char *map);
void plat_load_mark(int map, int stage);
void plat_prefetch_ambience(const char *path);
#else
inline constexpr bool g_reduceDecor = false;
inline bool plat_low_power() { return false; }
inline float plat_slot_timer(bool) { return 0.f; }
inline void plat_warm_shared_pages() {}
inline void plat_prepare_chapter(int, const char *) {}
inline void plat_load_mark(int, int) {}
inline void plat_prefetch_ambience(const char *) {}
#endif
void plat_pages_map(int map);                       // the mapNames[] index of the map that starts (before plat_pages_area; per-room page residency, 3DS only)
void plat_pages_room(int room);                     // a room of that map is entered: when the map runs in room mode (its pages do not fit the linear heap) the room's pages are swapped in
void plat_pages_area(int area);                     // the AreaData id of the map that starts (10 = Farewell): gameplay atlas pages are resident per area (no-op on the host)
void plat_pages_badeline(bool on);                  // Assists.PlayAsBadeline on / off: the player_badeline art (atlas page group 4) is resident only while it is on (no-op on the host)
void plat_pages_prefetch(int page);                 // a textbox opens: start loading a dialogue portrait page (group 3) on a background thread (no-op on the host)
void plat_pages_portraits_release();                 // a textbox closed: free the demand-loaded dialogue portrait pages (group 3; no-op on the host)
void plat_pages_phase(int phase);                    // 3DS atlas residency: 0 = Overworld (title, menus, chapter select), 1 = a level / cutscene scene (no-op on the host)
void plat3d_release();                                // frees every texture / mesh plat3d_texture / plat3d_mesh returned (the Overworld ended)
void plat3d_begin(float fovy, float aspect, float znear, float zfar);
void plat3d_draw(const float view[16], int mesh, const P3State &st, int tex0, int tex1);
void plat3d_draw_dyn(const float view[16], const Vtx3 *v, int n, const P3State &st, int tex0, int tex1);
void plat3d_fill(float r, float g, float b, float a); // full-view quad, premultiplied color, alpha blended over what is drawn so far
void plat3d_end();
// Textured triangle list with per-vertex colour from an atlas (or style) page: ReflectionTentacles' GFX.DrawVertices(FxTexture). x,y: game-view pixels (the camera is
// already subtracted); u,v: texels of the page; r,g,b,a: the XNA (premultiplied) vertex Color in 0..1. Output = texture * colour, premultiplied alpha blending.
struct PVtx { float x, y, u, v, r, g, b, a; };
// wrapW / wrapH > 0: the page IS one power-of-two texture of that size (u, v repeat; SamplerState.LinearWrap), otherwise coordinates clamp.
void plat_tris(int page, const PVtx *v, int n, int wrapW = 0, int wrapH = 0);
// The same for a render target as the texture: premultiplied texels (u, v in target texels, v from the top), bilinear, the vertex colour multiplies rgb and alpha (premultiplied vertex colour,
// e.g. (a, a, a, a)). The target must not be the current target. WaveDashPresentation.RenderQuad / the Spiral transition draw a whole page target through it.
void plat_rt_tris(int rt, const PVtx *v, int n, bool linear = true); // linear = false: nearest (SamplerState.PointClamp)
// The same, but the triangles REPLACE the destination (blend one / zero) in the colour channels of `mask` only (1 = R, 2 = G, 4 = B, 8 = A), nearest: Distort.fx on a CPU-fed mesh (distort.cpp).
void plat_rt_tris_replace(int rt, const PVtx *v, int n, int mask);
// The Approximate colour grade with its grey pull: the target src drawn into the game-space rect of the current target (premultiplied source-over, nearest; zoom applies on
// the screen), colour = min(min(max(y - t, 0) * g, 1) + o, 1) with y = src + k * (grey(src) - src), g <= 2. One draw, six TEV stages. false: nothing drawn (blit src as usual).
bool plat_rt_blit_grade(int src, float x, float y, float w, float h, bool flipX, float k, const float t[3], const float g[3], const float o[3]);
// Distort.fx desaturation on the GPU: the current target := src + k * (grey(src) - src), grey = 0.3 r + 0.59 g + 0.11 b (rgb; alpha copied), over the whole target, 1:1. TEV: tex * 0.5 + 0.5, DOT3_RGB against
// 0.5 + w / 2 (= grey), INTERPOLATE by k; the constants are 8-bit (grey within about 1 / 255, k within 0.2 %). src must not be the current target.
void plat_rt_desat(int src, float k);
// ColorGrade on the GPU for the grades that are per-channel curves: the RGB of the current target := the curves applied to src (alpha untouched: copy src there first). The fragment-lighting unit does
// the lookup (measured on Azahar / OpenGL, see bloom.cpp): the target colour is the normal map (GPU_BUMP_AS_BUMP: x = 2 r - 1, y = 2 g - 1, z = 2 b - 1, not renormalised), the light lies along
// +/- the channel's axis and the D0 LUT is indexed with the product, idx = 128 * x for x >= 0 and 0 (no lookup) for x < 0. So each channel needs two passes that are added: the +axis light covers
// the levels >= 128 (idx = 256 n / 255 - 128), the -axis light the levels <= 127 (idx = 128 - 256 n / 255). rawP / rawM: 3 x 256 table entries (0..1) each, channel-major (R, G, B).
bool plat_rt_grade_lut(int src, const float *rawP, const float *rawM);

// game.cpp
bool game_init(bool startLevel = true);
void game_update(const Input &in);
void game_render();
// Per-eye shift in 400-pixel screen units at full depth. Gameplay and HUD stay at convergence.
enum StereoPlane { STEREO_CARD = -1, STEREO_WORLD = 0, STEREO_SCENERY = 1, STEREO_SKY = 3 };
struct StereoView { float x, width; };
inline StereoView stereoView(StereoPlane plane, float slider, bool right) {
	// Shift flat cards as a unit without stretching glyphs.
	if (plane == STEREO_CARD) return {right ? slider : -slider, 400.f};
	// Extend both sides equally before shifting so neither eye sees a gap at the edge.
	float pad = (float)plane * slider;
	return {right ? 0.f : -2.f * pad, 400.f + 2.f * pad};
}
bool game_stereo_allowed();
inline bool stereoRequested = false;
void game_prepare_stereo(bool requested);
bool game_playing();
bool game_render_60fps();
void game_set_render_60fps(bool enabled);
bool game_stereo_mountain();
bool plat_stereo_begin();
void plat_stereo_layer(StereoPlane plane, bool flip = false);
void game_bottom_steps(int n);        // how many 60 Hz frames the next game_render_bottom call stands for (the bottom screen is redrawn every second frame: its snow keeps its speed)
void game_render_bottom();          // the bottom screen (320x240 units): the gameplay counters; called after game_render when the platform has a bottom target
void game_set_bottom_hud(bool on);  // the counters move to the bottom screen (the top screen keeps the gameplay only)
void plat_bottom(bool on);          // 3DS: route the following 2D calls to the bottom target in 320x240 units (false: back to the top view)
void game_status(char *buf, size_t n);
void game_log(const char *fmt, ...);
int game_log_lines(const char **out, int max); // newest last
bool game_tas_load(const char *name, bool assisted);
bool game_tas_running();
int game_tas_cursor();
void game_tas_set_cursor(int c);
const char *game_room_name();
double plat_prof_us(); // profiling clock in microseconds (host, CELESTE_DEBUG 3DS builds)
void game_eprof_report(char *buf, size_t n); // per entity type update / draw time since the last report (hardware test build, CELESTE_REMOTE)
void game_rprof_report(char *buf, size_t n); // per-phase render profile since the last report (host, CELESTE_DEBUG builds)
int game_room_index();
bool game_player_dead();
void game_debug_teleport(int x, int y);
// plat_wipe_fit(true): UI-space (400x225) rects / images / triangles are stretched vertically over the whole 400x240 top screen (the 16:9 view is
// letterboxed by VY on the 5:3 screen; a wipe or fade drawn in the 225-row area left the bands above and below it uncovered)
void plat_wipe_fit(bool on);
void game_debug_fit(int m);
int game_screen_fit(); // settings.ScreenFit: 0 Backdrop, 1 Stretch, 2 As is, 3 Crop (the 3DS top screen is 400x240, the 16:9 view 400x225)
void game_debug_scene(const char *name); // autorun `scene <name>`: summitvignette | credits | epilogue | prologuebird
extern int drawCalls;
extern int deathCount;
extern bool logQuiet;
void game_reset();
void game_save_flush();         // write a dirty save profile now (HOME menu / sleep / exit: the 2 s debounce must not lose it)
void game_ui_begin();           // 3DS front end: title screen -> chapter select (default is straight into the map)
bool game_quit_requested();     // title menu "Exit"
void game_debug_ui(int mode, const char *dialogKey); // harness: 1 title, 2 chapter select, 3 dialog
void game_set_start(int mapIdx, const char *room); // before game_init/game_reset
int game_rooms_visited();
int game_frame();
void *game_snapshot();
void game_restore(void *s);
void game_snapshot_free(void *s);
bool game_transitioning();
void game_state_line(char *buf, size_t n);

// ---- audio backend (source/platform/audio_3ds.cpp on the 3DS, silent stub in the host harness) ----
// Event-level primitives for the Audio port in audio.cpp. Event handles are indexes into the pack's
// event table; voice ids are generation-tagged, so a stale id is simply inactive.
bool plat_snd_init();
void plat_snd_exit();
int  plat_snd_find(const char *eventPath);                       // event handle or -1
bool plat_snd_info(int ev, bool *loop, bool *is3d, float *minDist, float *maxDist);
// phash[i] = fnv1a(param name), pval[i] = its value: picks the rendered variant that matches
int  plat_snd_start(int ev, float vol, float pan, float pitch, const uint32_t *phash, const float *pval, int np);
void plat_snd_voice(int voice, float vol, float pan, float pitch);
size_t plat_snd_cache_trim(); // frees the idle SFX cache (linear heap) so a graphics page import can succeed; returns the bytes freed
void plat_snd_lowpass(int voice, float cutoffHz); // 1-pole low-pass on the voice (ndsp IIR mono filter); <= 0 off (snapshot:/game_10_inside_cafe)
void plat_snd_stop(int voice);
bool plat_snd_active(int voice);
void plat_snd_pause(int voice, bool paused);
void plat_snd_update();
void plat_set_volumes(float music, float sfx); // Settings.MusicVolume / SFXVolume (0..1): scales every music stem and SFX voice mix (ndsp on the 3DS, no-op on the host)
void plat_snd_resume();                                         // after sleep / wake: re-establish the DSP channel state (3DS only)
// streamed music (sdmc:/3ds/celeste3ds/audio/music.{idx,pack}); same param convention as plat_snd_start
int  plat_mus_find(const char *eventPath);
bool plat_mus_info(int ev, bool *loop);
int  plat_mus_start(int ev, float vol, const uint32_t *phash, const float *pval, int np);
void plat_mus_params(int id, const uint32_t *phash, const float *pval, int np);
void plat_mus_volume(int id, float v);
void plat_mus_stop(int id, bool fade);
bool plat_mus_active(int id);
void plat_mus_pause(int id, bool p);
void game_audio_update();    // per frame: Audio.Update() equivalent (instance bookkeeping, bus pause, volumes)
