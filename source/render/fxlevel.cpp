// Level effect classes ported from the decompile: BackgroundFadeIn.cs, TrailManager.cs, plus the state (not the rendering) of
// BloomRenderer.cs (Level.Bloom.Base / Strength), BloomPoint.cs, VertexLight.cs, LightOcclude.cs, Distort.cs (Anxiety, GameRate),
// DisplacementRenderer.cs (Burst list) and Level.SnapColorGrade / NextColorGrade (Session.ColorGrade).
//
// NOT rendered (needs render targets / shaders that the 3DS layer does not have yet; they are clearly missing, nothing is faked):
//  - LightingRenderer IS rendered now (lighting.cpp, EFFECTS.md): Player.Light + torches, darkness; LightOcclude / shadows, blur, dither, other entities' lights are still missing.
//  - BloomRenderer.Apply (gaussian blur of the level buffer + BloomPoint gradients + EffectCutout): Base / Strength / BloomPoint are state.
//  - Distort.Render (anxiety / gamerate / water shader over the gameplay buffer) and DisplacementRenderer.BeforeRender (displacement buffer).
//  - ColorGrade.Effect (LUT shader): Session.ColorGrade is tracked, the screen is not graded.
// Deviation (TrailManager): the original draws each snapshot into a 64x64 cell of a render target (sprite, then hair), keeps its alpha as a
// silhouette (MaxBlendState) and draws the cell tinted. Here the snapshot draws the same silhouette directly with the same tint and alpha
// (0.75 * (1 - CubeOut(Percent))); where the sprite and hair overlap, a hair-carrying snapshot would blend twice. Only sprite-only snapshots
// (BadelineDummy has no PlayerHair in this port) exist, so there is no overlap; the 64x64 cell clip is not applied. MirrorReflection is not ported.
#include "game_internal.h"

// ------------------------------------------------------------------ VertexLight / BloomPoint / LightOcclude (components: data only)
struct BloomPoint { // BloomPoint(Vector2 position, float alpha, float radius)
	float x = 0, y = 0, alpha = 1.f, radius = 8.f; bool visible = true;
	BloomPoint() {}
	BloomPoint(float x_, float y_, float a, float r): x(x_), y(y_), alpha(a), radius(r) {}
};
struct LightOcclude { float alpha = 1.f; bool visible = true; }; // LightOcclude(alpha): the bounds come from the owner's collider

// Options "Effects" (EFFECTS.md): settings.FxQuality 0 Full, 1 Half resolution of the light buffer (2, the old "Off", reads as Half: essential passes cannot be turned off);
// the COSMETIC passes each have a switch (fxPassOn, lighting.cpp). The gameplay-essential pass (dark-room lighting) ignores the switches.
 // render-target size divisor for the passes

VertexLight playerLight(0.f, -8.f, 0xFFFFFFFF, 1.f, 32, 64); // Player.Light: new VertexLight(normalLightOffset (0, -8), White, 1, 32, 64)

// ------------------------------------------------------------------ Level.Bloom (BloomRenderer), Session.BloomBaseAdd, Session.ColorGrade
float lvBloomBase = 0.f, lvBloomStrength = 1.f; // Level.Bloom.Base, BloomRenderer.Strength (state only: BloomRenderer.Apply is not rendered)
static float sessBloomBaseAdd = 0.f;                   // Session.BloomBaseAdd
float sessBloomAddGet() { return sessBloomBaseAdd; } void sessBloomAddSet(float v) { sessBloomBaseAdd = v; } // resume.cpp (Session deserialization)
std::string cgLast;             // Session.ColorGrade ("" = null), Level.lastColorGrade
float cgEase = 0.f, cgEaseSpeed = 1.f;          // Level.colorGradeEase / colorGradeEaseSpeed
int fxArea() { return mapAreaNumber(mapIndex); }
float fxAreaBloomBase(int a) { // AreaData.BloomBase (areas 0-10, Farewell last)
	static const float t[11] = {0.f, 0.f, 0.5f, 0.f, 0.25f, 0.f, 0.2f, 0.2f, 0.f, 0.f, 0.5f};
	return a >= 0 && a < 11 ? t[a] : 0.f;
}
const char *fxAreaColorGrade(int a) { return a == 2 ? "oldsite" : a == 6 ? "reflection" : nullptr; } // AreaData.ColorGrade (Farewell's per-checkpoint grades: out of scope)
void levelSetBloom(float add) { // CS06_Campfire / CS06_StarJumpEnd.SetBloom
	sessBloomBaseAdd = add;
	lvBloomBase = fxAreaBloomBase(fxArea()) + add;
}
void levelSnapColorGrade(const char *next) { // Level.SnapColorGrade
	std::string n = next ? next : "";
	if (sessColorGrade != n) { cgLast = n; cgEase = 0.f; cgEaseSpeed = 1.f; sessColorGrade = n; }
}
void levelNextColorGrade(const char *next, float speed) { // Level.NextColorGrade
	std::string n = next ? next : "";
	if (sessColorGrade != n) { cgEase = 0.f; cgEaseSpeed = speed; sessColorGrade = n; }
}
static void colorGradeUpdate() { // Level.Update
	if (cgLast != sessColorGrade) {
		if (cgEase >= 1.f) { cgEase = 0.f; cgLast = sessColorGrade; }
		else cgEase = approach(cgEase, 1.f, DT * cgEaseSpeed);
	}
}
void fxRoomLoaded(bool newPlayer) {
	lightningRendererReset(); // Level.LoadLevel: LightningRenderer.Reset // Level.LoadLevel: Bloom.Base = AreaData.BloomBase + Session.BloomBaseAdd; a respawn makes a new Player (new Light)
	lvBloomBase = fxAreaBloomBase(fxArea()) + sessBloomBaseAdd;
	if (newPlayer) playerLight = VertexLight(0.f, -8.f, 0xFFFFFFFF, 1.f, 32, 64);
}

// ------------------------------------------------------------------ Distort (Anxiety / GameRate) and DisplacementRenderer (bursts)
// (distortAnxiety / distortAnxietyOriginX / Y / distortGameRate are declared in game.cpp: the cutscene files set them) // Distort.Anxiety / AnxietyOrigin / GameRate: set by the scenes, the shader is not run
// (DisplacementBurst / dispBursts / displacementAddBurst moved to game.cpp: the cutscene files add bursts)
static void displacementClear() { dispBursts.clear(); } // Level.Displacement.Clear
static void displacementUpdate() { // DisplacementRenderer.Update
	for (int i = (int)dispBursts.size() - 1; i >= 0; i--) {
		if (dispBursts[(size_t)i].percent >= 1.f) dispBursts.erase(dispBursts.begin() + i);
		else dispBursts[(size_t)i].percent += DT / dispBursts[(size_t)i].duration;
	}
}

// ------------------------------------------------------------------ BackgroundFadeIn (depth 10100: behind the BG tiles, in front of the backdrops)
struct BackgroundFadeIn { bool on = false; uint32_t color = 0x000000FF; float duration = 0.f, delay = 0.f, percent = 0.f; };
static BackgroundFadeIn bgFadeIn;
void backgroundFadeInAdd(uint32_t color, float delay, float duration) { bgFadeIn = BackgroundFadeIn(); bgFadeIn.on = true; bgFadeIn.color = color; bgFadeIn.delay = delay; bgFadeIn.duration = duration; }
void backgroundFadeInUpdate() { // Persistent | TransitionUpdate
	if (!bgFadeIn.on) return;
	if (bgFadeIn.delay <= 0.f) {
		if (bgFadeIn.percent >= 1.f) { bgFadeIn.on = false; return; } // RemoveSelf
		bgFadeIn.percent += DT / bgFadeIn.duration;
	} else bgFadeIn.delay -= DT;
}
void backgroundFadeInRender() { // Draw.Rect(Camera.X - 10, Camera.Y - 10, 340, 200, Color * (1 - Percent))
	if (!bgFadeIn.on) return;
	float a = 1.f - bgFadeIn.percent; if (a <= 0.f) return;
	uint32_t c = (bgFadeIn.color & 0xFFFFFF00u) | (uint32_t)(((bgFadeIn.color & 0xFFu) * a) + 0.5f);
	rect(-10.f, -10.f, 340.f, 200.f, c);
}

// ------------------------------------------------------------------ TrailManager (64 snapshots)
 // PlayerHair at Add: the node positions (world), Facing, the sprite frame's hair index (bangs), |Sprite.Scale.X|
// PlayerHair.Render as a flat silhouette (TrailManager.BeforeRender draws the hair and the sprite into the buffer, then MaxBlendState turns every drawn pixel white; the Snapshot tints the cell):
// the outline pass and the colour pass use the same tint, drawn at (ox, oy) + node - origin.
void trailDrawHair(const TrailHair &h, float ox, float oy, float k) {
	if (hairSub < 0 || h.n <= 0) return;
	const int off[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
	for (int pass = 0; pass < 2; pass++) for (int q = 0; q < h.n; q++) {
		int i = pass == 0 ? q : h.n - 1 - q; int s = (i == 0 && h.frame < (int)bangs.size()) ? bangs[(size_t)h.frame] : hairSub;
		float num = 0.25f + (1.f - (float)i / (float)h.n) * 0.75f, hsx = (i == 0 ? (float)h.facing : num) * h.sx, hsy = num;
		float hx = i == 0 ? floorf(h.hx[0]) : h.hx[i], hy = i == 0 ? floorf(h.hy[0]) : h.hy[i];
		if (pass == 0) { for (auto &o : off) drawSub(s, floorf(ox + hx) + (float)o[0] * k, floorf(oy + hy) + (float)o[1] * k, 5, 5, hsx * k, hsy * k, 0xFFFFFFFFu); }
		else drawSub(s, floorf(ox + hx), floorf(oy + hy), 5, 5, hsx * k, hsy * k, 0xFFFFFFFFu);
	}
}
static TrailSnapshot trailSnaps[64];
static int trailRt = -2; static bool trailDirty = false; // TrailManager.buffer (512 x 512, 8 x 8 cells of 64) / dirty
TrailSnapshot *trailAdd(const Sprite &spr, float x, float y, float scx, float scy, uint32_t color, int depth, float duration, bool useRawDeltaTime, const TrailHair *hair) { // TrailManager.Add(Vector2 position, Image sprite, PlayerHair, Vector2 scale, Color, depth, duration)
	int s = spr.curSub(); if (s < 0 || !spr.data) return nullptr;
	const Sub &u = subs[s];
	for (TrailSnapshot &t : trailSnaps) {
		if (t.used) continue;
		t = TrailSnapshot(); t.used = true; t.sub = s; t.x = x; t.y = y; t.px = spr.px; t.py = spr.py;
		t.ox = spr.data->hasOrigin ? spr.data->ox : u.w * spr.data->jx; t.oy = spr.data->hasOrigin ? spr.data->oy : u.h * spr.data->jy;
		t.scx = scx; t.scy = scy; t.color = color; t.duration = duration; t.depth = depth; t.rawDT = useRawDeltaTime;
		if (hair) { t.hasHair = true; t.hair = *hair; trailDirty = true; }
		return &t;
	}
	return nullptr; // all 64 cells busy
}
// TrailManager.Add(entity): the entity PlayerHair is snapshotted with the sprite (nodes in world space, Facing, the frame bangs index, |Sprite.Scale.X|)
static bool trailHairOf(const BHair &bh, const Sprite &sp, TrailHair &h) {
	HairMeta hm = {0, 0, 0, 0}; if (hairSub < 0 || !sprHairMeta(sp, &hm) || !hm.vis) return false;
	h = TrailHair(); h.n = 4; h.facing = bh.facing; h.frame = hm.frame; h.sx = fabsf(sp.scx); for (int i = 0; i < 4; i++) { h.hx[i] = bh.nx[i]; h.hy[i] = bh.ny[i]; }
	return true;
}
TrailSnapshot *trailAddActor(Actor &a, uint32_t color, float duration) { // TrailManager.Add(Entity, Color, duration): Sprite found on the entity, Scale = Image.Scale, depth = Entity.Depth + 1
	TrailHair th; bool hh = a.hair && trailHairOf(*a.hair, a.spr, th);
	return trailAdd(a.spr, a.x, a.y, a.facing * a.scale, (a.scaleY >= 0.f ? a.scaleY : a.scale) * (a.flipY ? -1.f : 1.f), color, a.depth + 1, duration, false, hh ? &th : nullptr);
}
void trailAddSprite(const Sprite &spr, float x, float y, float sx, float sy, uint32_t color, int depth, float duration, const BHair *bh) { TrailHair th; bool hh = bh && trailHairOf(*bh, spr, th); trailAdd(spr, x, y, sx, sy, color, depth, duration, false, hh ? &th : nullptr); }
void trailClear() { for (TrailSnapshot &t : trailSnaps) { t.used = false; t.hasHair = false; } } // TrailManager.Clear
// Player.CreateTrail: TrailManager.Add(this, (|Sprite.Scale.X| * Facing, Sprite.Scale.Y), wasDashB ? NormalHairColor : UsedHairColor): Entity.Position, the PlayerSprite frame, the PlayerHair, depth = Entity.Depth + 1
// (-12000 while dream dashing, DreamDashBegin). The frame / hair selection is the one Player::render draws.
void playerCreateTrail(const Player &p) {
	PathFrames *pf = apath(p.anim); int body = -1; bool hairVis = true; int hairFrame = 0;
	if (p.csAnimOn && p.csSpr.shown >= 0) { body = p.csSpr.shown; HairMeta cm; if (csHairMeta(p, &cm)) { hairVis = cm.vis != 0; hairFrame = cm.frame; } }
	else {
		if (!pf || pf->frames.empty()) return;
		int fi = curFrameIndex(p); if (fi >= (int)pf->frames.size()) fi = (int)pf->frames.size() - 1;
		body = pf->frames[fi]; if (fi < (int)pf->hair.size()) { hairVis = pf->hair[fi].vis != 0; hairFrame = pf->hair[fi].frame; }
	}
	if (body < 0) return;
	for (TrailSnapshot &t : trailSnaps) {
		if (t.used) continue;
		t = TrailSnapshot(); t.used = true; t.sub = body; t.x = (float)p.x; t.y = (float)p.y; t.px = t.py = 0.f; t.ox = 16.f; t.oy = 32.f;
		t.scx = fabsf(p.scaleX) * (float)p.facing; t.scy = p.scaleY; t.color = p.wasDashB ? (plBd ? 0x9B3FB5FFu : 0xAC3232FFu) : 0x44B7FFFFu; t.duration = 1.f; t.depth = (p.state == StDreamDash ? -12000 : 0) + 1;
		if (hairVis && hairSub >= 0) { t.hasHair = true; TrailHair &h = t.hair; h.n = p.hairCount; h.facing = p.facing; h.frame = hairFrame; h.sx = fabsf(p.scaleX); for (int i = 0; i < h.n && i < 8; i++) { h.hx[i] = p.hairX[i]; h.hy[i] = p.hairY[i]; } trailDirty = true; }
		return;
	}
}
static void trailUpdate() { // Snapshot.Update
	{ // memory: the 512 x 512 cell buffer (1 MB VRAM) is only needed while a snapshot with hair exists; freed after 2 s without one (the player dashes allocate it now), re-created on the next hair snapshot
		static float idle = 0.f; bool any = false;
		for (const TrailSnapshot &t : trailSnaps) if (t.used && t.hasHair) { any = true; break; }
		if (any || trailRt < 0) idle = 0.f;
		else if ((idle += DT) > 2.f) { plat_rt_free(trailRt); trailRt = -2; idle = 0.f; }
	}
	for (TrailSnapshot &t : trailSnaps) {
		if (!t.used) continue;
		if (t.duration <= 0.f) { if (t.drawn) t.used = false; continue; }
		if (t.percent >= 1.f) { t.used = false; continue; }
		t.percent += (t.rawDT ? RAW_DT : DT) / t.duration;
	}
}
void trailReleaseTarget() {
	if (trailRt >= 0) plat_rt_free(trailRt);
	trailRt = -2; trailDirty = true;
}
static void trailBake() {
	// Use trailRender's sprite fallback instead of reserving a 1 MiB hair atlas.
	if (stereoRequested) return; // BeforeRender: every snapshot with a hair into its cell (the buffer is rebuilt when one was added)
	if (!trailDirty) return; trailDirty = false;
	if (trailRt == -2) { trailRt = plat_rt_create(512, 512); if (trailRt >= 0) plat_rt_unit(trailRt); } if (trailRt < 0) return; // cell coordinates are texels (a 512 wide target would otherwise be drawn at 512 / 320)
	plat_rt_set(trailRt); plat_rt_clear(0x00000000u);
	for (int i = 0; i < 64; i++) { const TrailSnapshot &t = trailSnaps[i]; if (!t.used || !t.hasHair || t.sub < 0) continue;
		float ccx = ((float)(i % 8) + 0.5f) * 64.f, ccy = ((float)(i / 8) + 0.5f) * 64.f;
		TrailHair h = t.hair; for (int k = 0; k < h.n; k++) { h.hx[k] += ccx - t.x; h.hy[k] += ccy - t.y; }
		trailDrawHair(h, 0.f, 0.f, 1.f);
		drawSub(t.sub, floorf(ccx + t.px), floorf(ccy + t.py), t.ox, t.oy, t.scx, t.scy, 0xFFFFFFFFu);
	}
	plat_rt_set(-1);
}
void trailRender(float cx, float cy, bool front) { // Snapshot.Render, in the pass of its depth (depth < 0: after the tiles/entities of depth >= 0, like Actor)
	trailBake();
	for (int i = 0; i < 64; i++) {
		TrailSnapshot &t = trailSnaps[i];
		if (!t.used || (t.depth < 0) != front) continue;
		float num = t.duration > 0.f ? 0.75f * (1.f - easeCubeOut(t.percent)) : 1.f;
		t.drawn = true;
		if (num <= 0.f) continue;
		if (t.hasHair && trailRt >= 0) { // the cell tinted: Draw(buffer, Position, cell rect, Color * num, origin (32, 32))
			float sx = (float)(i % 8 * 64), sy = (float)(i / 8 * 64), x0 = floorf(t.x - cx - 32.f), y0 = floorf(t.y - cy - 32.f), r = (float)(t.color >> 24) / 255.f * num, g = (float)((t.color >> 16) & 255) / 255.f * num, b = (float)((t.color >> 8) & 255) / 255.f * num, a = (float)(t.color & 255) / 255.f * num;
			PVtx q[6] = {{x0, y0, sx, sy, r, g, b, a}, {x0 + 64.f, y0, sx + 64.f, sy, r, g, b, a}, {x0 + 64.f, y0 + 64.f, sx + 64.f, sy + 64.f, r, g, b, a}, {x0, y0, sx, sy, r, g, b, a}, {x0 + 64.f, y0 + 64.f, sx + 64.f, sy + 64.f, r, g, b, a}, {x0, y0 + 64.f, sx, sy + 64.f, r, g, b, a}};
			drawCalls++; plat_rt_tris(trailRt, q, 6, false); continue;
		}
		// Snapshot.Render: the white silhouette drawn with Color * num. Color is a PREMULTIPLIED XNA colour (Color.Red * 0.6f = 99000099): premultiplied output = Color.rgb * num * silhouette alpha, alpha = Color.a * num * silhouette
		// alpha. plat_draw ignores plat_alpha when a tint is given (the fade never applied: trails stayed at full alpha), so the fade goes into the tint: flat straight colour + alpha = Color.a * num.
		float ca = (float)(t.color & 255) / 255.f, ia = ca > 0.f ? 1.f / ca : 0.f;
		uint32_t tr = (uint32_t)fminf(255.f, (float)((t.color >> 24) & 255) * ia + 0.5f), tg = (uint32_t)fminf(255.f, (float)((t.color >> 16) & 255) * ia + 0.5f), tb = (uint32_t)fminf(255.f, (float)((t.color >> 8) & 255) * ia + 0.5f);
		uint32_t ta = (uint32_t)fminf(255.f, ca * num * 255.f + 0.5f); if (ta == 0) continue;
		drawSub(t.sub, floorf(t.x + t.px - cx), floorf(t.y + t.py - cy), t.ox, t.oy, t.scx, t.scy, (tr << 24) | (tg << 16) | (tb << 8) | ta);
	}
}

float dsTimer;
#ifdef FX_TEST_BURST // test builds only: a displacement burst on the player every half second
static void fxTestBurst() { static int n = 0; if (n++ % 30 == 0) displacementAddBurst((float)player.x, (float)player.y - 8.f, 1.f, 8.f, 60.f, 1.f); }
#else
static void fxTestBurst() {}
#endif
void fxUpdate() { fxTestBurst(); dsTimer += DT; glitchTimer += DT; glitchSeed = (float)(rand() & 0xFFFF) / 65536.f; /* Level.Update: glitchTimer += DeltaTime, glitchSeed = Calc.Random.NextFloat() (the sequence is not reproduced) */ if (glTwT >= 0.f) { glTwT += DT; float p = fminf(glTwT / 0.5f, 1.f); glitchValue = glTwFrom * (1.f - p); if (p >= 1.f) glTwT = -1.f; } /* TempleBigEyeball.Burst tween */ lgNonSpotMul = approach(lgNonSpotMul, lgInSpotlight ? 0.f : 1.f, DT * 2.f); /* LightingRenderer.Update */ colorGradeUpdate(); playerLight.update(); displacementUpdate(); confettiUpdate(); trailUpdate(); spinnersUpdate(floorf(camX), floorf(camY)); aniTilesUpdate(floorf(camX), floorf(camY)); iceTilesUpdate(); decalFxUpdate(floorf(camX), floorf(camY)); } // one level frame (Scene.Update)
#ifdef FX_SELFTEST // build with EXTRA=-DFX_SELFTEST: draws a tinted target with two rects over the game, to check the render-target path (orientation, blend, resolution)
void fxSelfTest() {
	static int rt = -2; if (rt == -2) rt = plat_rt_create(VIEW_W / fxDivisor(), VIEW_H / fxDivisor());
	if (rt < 0) return;
	plat_rt_set(rt); plat_rt_clear(0x400000FF);
	plat_rect(8.f, 8.f, 60.f, 30.f, 0xFFFFFFFF); plat_rect(250.f, 150.f, 60.f, 20.f, 0x00FF00FF);
	plat_rt_set(-1); plat_rt_draw(rt, RT_BLEND_ALPHA, 0.6f);
}
#endif
void fxMapStart() { // Session ctor / Level.Begin
	lgInSpotlight = false; lgNonSpotMul = 1.f; distortAnxiety = 0.f; distortGameRate = 1.f; glitchValue = 0.f; glTwT = -1.f; // Level.cs: Distort.Anxiety = 0, GameRate = 1, Glitch.Value = 0
	trailClear(); displacementClear(); bgFadeIn = BackgroundFadeIn(); // a new Level has none of these entities
	sessBloomBaseAdd = 0.f; lvBloomStrength = 1.f; lvBloomBase = fxAreaBloomBase(fxArea());
	const char *g = fxAreaColorGrade(fxArea()); sessColorGrade = g ? g : ""; cgLast = sessColorGrade; cgEase = 0.f; cgEaseSpeed = 1.f;
}
