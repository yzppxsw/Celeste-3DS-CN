// atlas.cpp - the texture atlas: sub-image table, lookup by name, sprite / rect drawing.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ atlas
#include "game_internal.h"
 // w,h = the original image size; x,y,tw,th = its packed copy, cropped to the box at (tx, ty) (the whole image for tile sheets / UI art)

std::vector<Sub> subs;
std::vector<PathFrames> paths;
std::vector<int> bangs;
int hairSub = -1;
int spikeSub[4] = {-1, -1, -1, -1}; // up, down, left, right
static const char *texNames[T_COUNT] = {"objects/jumpthru/wood", "objects/zipmover/block", "objects/zipmover/cog",
	"objects/zipmover/light00", "objects/zipmover/light01", "objects/crumbleBlock/default", "objects/spring/00",
	"objects/refill/idle00", "objects/refill/outline", "collectables/strawberry/normal00",
	"danger/crystal/fg_blue00", "danger/crystal/fg_red00", "danger/crystal/fg_purple00", "danger/dustcreature/base00",
	"objects/clouds/cloud00", "objects/clouds/fragile00", "objects/booster/booster00", "objects/booster/boosterRed00",
	"objects/flyFeather/idle00", "objects/Bumper/Idle22",
	"objects/woodPlatform/default", "objects/woodPlatform/cliffside", "scenery/memorial/memorial", "objects/ridgeGate"};
int texSub[T_COUNT];
 // deco.cpp (included from objects.cpp)

 // particles.cpp
size_t atlasSubCount = 0; // atlas.bin subs (the map's style subs are appended after them)
// findSub: the atlas subs (0..atlasSubCount) never change after loadAtlas, so they are indexed once; a hit returns the FIRST index with that name, exactly like the linear scan it replaces
// (it ran every frame from many draw paths, 2490 std::string compares per call). Names the atlas does not hold (the map's style subs after it, or nothing) scan the short tail.
std::unordered_map<std::string, int, SubNameHash, SubNameEq> subIdx; static bool subIdxDirty = true;
int findSub(const char *name) {
	if (atlasSubCount && atlasSubCount <= subs.size()) {
		if (subIdxDirty) { subIdx.clear(); subIdx.reserve(atlasSubCount * 2); for (size_t i = 0; i < atlasSubCount; i++) subIdx.emplace(subs[i].name, (int)i); subIdxDirty = false; } // emplace keeps the first of equal names
		auto it = subIdx.find(std::string_view(name)); if (it != subIdx.end()) return it->second;
		for (size_t i = atlasSubCount; i < subs.size(); i++) if (subs[i].name == name) return (int)i;
		return -1;
	}
	for (size_t i = 0; i < subs.size(); i++) if (subs[i].name == name) return (int)i;
	return -1;
}
PathFrames *findPath(const char *p) {
	for (auto &pf : paths) if (pf.path == p) return &pf;
	return nullptr;
}

 // styleground.cpp
  // debris.cpp
  // tentacles.cpp
float lvCamOffYSet = 0.f; bool lvCamOffYOn = false; // Level.CameraOffset.Y while starjump.cpp drives it (cameraTargetAt adds it instead of the room's offset)
bool cfReapply = false;  // campfire.cpp: CS06_Campfire added by a room (re)load whose flag is set ends at once
    // campfire.cpp / starjump.cpp
   // gondola.cpp
bool loadAtlas() {
	size_t n; uint8_t *d = plat_load("atlas.bin", &n);
	if (!d || memcmp(d, "CATL", 4)) { plat_log("atlas.bin missing\n"); return false; }
	Reader r(d, n); r.p = 4;
	r.get<int32_t>(); int ns = r.get<int32_t>();
	atlasSubCount = 0; subIdxDirty = true; // the index is rebuilt once the new atlas is complete
	subs.resize(ns);
	for (auto &s : subs) {
		s.name = r.str(); s.page = r.get<uint16_t>();
		s.x = r.get<int16_t>(); s.y = r.get<int16_t>(); s.w = r.get<int16_t>(); s.h = r.get<int16_t>();
		s.tx = r.get<int16_t>(); s.ty = r.get<int16_t>(); s.tw = r.get<int16_t>(); s.th = r.get<int16_t>();
	}
	int na = r.get<int32_t>();
	for (int i = 0; i < na; i++) {
		PathFrames pf; pf.path = r.str(); int nf = r.get<int32_t>();
		for (int k = 0; k < nf; k++) pf.frames.push_back(r.get<uint16_t>());
		paths.push_back(pf);
	}
	int nb = r.get<int32_t>();
	for (int i = 0; i < nb; i++) bangs.push_back(r.get<uint16_t>());
	int nm = r.get<int32_t>();
	for (int i = 0; i < nm; i++) {
		std::string p = r.str(); int c = r.get<int32_t>();
		std::vector<HairMeta> hm(c);
		for (auto &h : hm) { h.x = r.get<int8_t>(); h.y = r.get<int8_t>(); h.frame = r.get<uint8_t>(); h.vis = r.get<uint8_t>(); }
		for (auto &pf : paths) if (pf.path == p) pf.hair = hm;
	}
	free(d);
	hairSub = findSub("characters/player/hair00");
	const char *sp[4] = {"danger/spikes/default_up00", "danger/spikes/default_down00",
	                     "danger/spikes/default_left00", "danger/spikes/default_right00"};
	for (int i = 0; i < 4; i++) spikeSub[i] = findSub(sp[i]);
	for (int i = 0; i < T_COUNT; i++) texSub[i] = findSub(texNames[i]);
	atlasSubCount = subs.size(); subIdxDirty = true;
	decoLoadSubs();
	particleTypesLoad();
	return true;
}

// Clip rectangle (game pixels) for the draws below: DreamMirror / ResortMirror draw their reflections into a window of the screen (the decompile renders them into a
// VirtualRenderTarget). Applied by cropping the source rectangle, so it works on every platform; rotated draws (drawSubRot) are not clipped.
bool clipOn = false; float clipL = 0, clipT = 0, clipR = 0, clipB = 0;
void clipSet(float l, float t, float r, float b) { clipOn = true; clipL = l; clipT = t; clipR = r; clipB = b; }
void clipOff() { clipOn = false; }
void drawSub(int s, float x, float y, float ox, float oy, float scx, float scy, uint32_t tint) {
	if (s < 0) return;
	const Sub &u = subs[s];
	if (clipOn && scx != 0.f && scy != 0.f) {
		float dl = fminf(x - ox * scx, x + ((float)u.w - ox) * scx), dw = fabsf((float)u.w * scx), dt = fminf(y - oy * scy, y + ((float)u.h - oy) * scy), dh = fabsf((float)u.h * scy);
		float il = fmaxf(dl, clipL), ir = fminf(dl + dw, clipR), it = fmaxf(dt, clipT), ib = fminf(dt + dh, clipB);
		if (ir <= il || ib <= it) return;
		float fl = (il - dl) / dw, fr = (ir - dl) / dw, ft = (it - dt) / dh, fb = (ib - dt) / dh;
		float u0 = scx > 0 ? fl * u.w : (1.f - fr) * u.w, u1 = scx > 0 ? fr * u.w : (1.f - fl) * u.w;
		float v0 = scy > 0 ? ft * u.h : (1.f - fb) * u.h, v1 = scy > 0 ? fb * u.h : (1.f - ft) * u.h;
		int i0 = (int)floorf(u0 + 0.001f), i1 = (int)ceilf(u1 - 0.001f), j0 = (int)floorf(v0 + 0.001f), j1 = (int)ceilf(v1 - 0.001f);
		i0 = std::max(i0, u.tx); i1 = std::min(i1, u.tx + u.tw); j0 = std::max(j0, u.ty); j1 = std::min(j1, u.ty + u.th); // only the packed (cropped) box exists
		if (i1 <= i0 || j1 <= j0) return;
		drawCalls++;
		plat_draw(u.page, u.x + i0 - u.tx, u.y + j0 - u.ty, i1 - i0, j1 - j0, x + ((float)i0 - ox) * scx, y + ((float)j0 - oy) * scy, 0.f, 0.f, scx, scy, tint);
		return;
	}
	drawCalls++;
	plat_draw(u.page, u.x, u.y, u.tw, u.th, x, y, ox - (float)u.tx, oy - (float)u.ty, scx, scy, tint);
}
void drawSubRot(int s, float x, float y, float ox, float oy, float scx, float scy, float rot, uint32_t tint) {
	if (s < 0) return;
	const Sub &u = subs[s];
	drawCalls++;
	if (rot == 0) { plat_draw(u.page, u.x, u.y, u.tw, u.th, x, y, ox - (float)u.tx, oy - (float)u.ty, scx, scy, tint); return; }
	plat_draw_rot(u.page, u.x, u.y, u.tw, u.th, x, y, ox - (float)u.tx, oy - (float)u.ty, scx, scy, rot, tint);
}
void drawSubRect(int s, int sx, int sy, int sw, int sh, float x, float y) {
	if (s < 0) return;
	const Sub &u = subs[s];
	drawCalls++;
	plat_draw(u.page, u.x + sx, u.y + sy, sw, sh, x, y, 0, 0, 1, 1, 0);
}
void rect(float x, float y, float w, float h, uint32_t c) {
	if (clipOn) { float l = fmaxf(x, clipL), r = fminf(x + w, clipR), t = fmaxf(y, clipT), b = fminf(y + h, clipB); if (r <= l || b <= t) return; x = l; y = t; w = r - l; h = b - t; }
	drawCalls++; plat_rect(x, y, w, h, c);
}
// a plain full-screen colour (fade, flash): covers the whole 400x240 screen, not only the 400x225 view
void screenCover(uint32_t c) { plat_ui(true); plat_wipe_fit(true); rect(0, 0, UI_W, UI_H, c); plat_wipe_fit(false); plat_ui(false); }
