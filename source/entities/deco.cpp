// ------------------------------------------------------------------ decorations (Ch3-6 deco sweep)
// Rendering-only ports of the scenery entities: Torch, Lamp, HangingLamp, ResortLantern, TempleEye,
// LightBeam, Clothesline/Flagline/CliffFlags, CliffsideWindFlag, Wire, Cobweb, WaterFall, BigWaterfall,
// FlutterBird, FloatingDebris, ForegroundDebris. None of them affect gameplay: no colliders, no RNG
// shared with the game (all randomness comes from the private decoRnd stream) and no update-order
// changes for other entities.
//
// Where the game rotates sprites the port cannot, the visuals are approximated (see MERGE_NOTES.md).
#include "game_internal.h"

DotNetRandom decoRnd;
static bool decoRndInit = false;
static void decoRndSeed() { if (!decoRndInit) { decoRnd.init(0x1CCA7E); decoRndInit = true; } }
int decoRandI(int maxV) { decoRndSeed(); return decoRnd.next(maxV); }            // Calc.Random.Next
float decoRandF() { decoRndSeed(); return decoRnd.nextFloat(); }                 // Calc.Random.NextFloat()
float decoRandRange(float mn, float mx) { decoRndSeed(); return decoRnd.range(mn, mx); }
float decoRandFM(float mx) { decoRndSeed(); return decoRnd.nextFloat(mx); }

// Color.Lerp on packed 0xRRGGBBAA (XNA rounds to nearest)
uint32_t colorLerp(uint32_t a, uint32_t b, float t) {
	uint32_t out = 0;
	for (int s = 0; s < 4; s++) {
		int ca = (int)((a >> (s * 8)) & 0xFF), cb = (int)((b >> (s * 8)) & 0xFF);
		int v = (int)(ca + (cb - ca) * t + 0.5f);
		if (v < 0) v = 0;
		if (v > 255) v = 255;
		out |= (uint32_t)v << (s * 8);
	}
	return out;
}

// Draw.Line without rotation: 1px column/row runs along the major axis (closest to the game's rotated 1px quad)
// The steps are collected and drawn through plat_rects: the same screen pixels as one rect per step, as the union of the snapped pixels (rectunion.h). Steps wholly outside the
// 320x192 screen (the top screen is 400x240 = 1.25 x 320x192) are not submitted at all (not while the view zoom is on: it can pull far-away pixels in).
std::vector<float> decoLineBuf;
static inline void decoLineStep(float x, float y, float w, float h) {
	if (!plat_zoomOn && (x + w < -16.f || x > (float)VIEW_W + 16.f || y + h < -16.f || y > 192.f + 16.f)) return;
	decoLineBuf.push_back(x); decoLineBuf.push_back(y); decoLineBuf.push_back(w); decoLineBuf.push_back(h);
}
// True when every step of every line whose end points lie in the box would be rejected by decoLineStep: a step reaches at most 2 px past its line's end points, and the margin here is 4.
static inline bool decoBoxOff(float minX, float minY, float maxX, float maxY) {
	return !plat_zoomOn && (maxX + 4.f < -16.f || minX - 4.f > (float)VIEW_W + 16.f || maxY + 4.f < -16.f || minY - 4.f > 192.f + 16.f);
}
void decoLine(float x0, float y0, float x1, float y1, uint32_t c) {
	float dx = x1 - x0, dy = y1 - y0;
	if ((fabsf(dx) >= 0.001f || fabsf(dy) >= 0.001f) && decoBoxOff(fminf(x0, x1), fminf(y0, y1), fmaxf(x0, x1), fmaxf(y0, y1))) return; // wholly off screen: skip the per-step divisions (a dot keeps its rect)
	decoLineBuf.clear();
	if (fabsf(dx) >= fabsf(dy)) {
		if (fabsf(dx) < 0.001f) { rect(x0, y0, 1, 1, c); return; }
		float st = dx > 0 ? 1.0f : -1.0f;
		for (float x = x0; st > 0 ? x <= x1 : x >= x1; x += st) {
			float y = y0 + dy * (x - x0) / dx;
			float y2 = y0 + dy * (x + st - x0) / dx;
			if (y2 < y) decoLineStep(x, y2, 1, y - y2 + 1); else decoLineStep(x, y, 1, y2 - y + 1);
		}
	} else {
		float st = dy > 0 ? 1.0f : -1.0f;
		for (float y = y0; st > 0 ? y <= y1 : y >= y1; y += st) {
			float x = x0 + dx * (y - y0) / dy;
			float x2 = x0 + dx * (y + st - y0) / dy;
			if (x2 < x) decoLineStep(x2, y, x - x2 + 1, 1); else decoLineStep(x, y, x2 - x + 1, 1);
		}
	}
	int n = (int)decoLineBuf.size() / 4; if (!n) return;
	if (clipOn) { for (int i = 0; i < n; i++) rect(decoLineBuf[(size_t)i * 4], decoLineBuf[(size_t)i * 4 + 1], decoLineBuf[(size_t)i * 4 + 2], decoLineBuf[(size_t)i * 4 + 3], c); return; } // rect() clips to the clip box
	drawCalls += plat_rects(decoLineBuf.data(), n, c);
}

// monochrome 1px box outline (for the solid-colored entities)
static void decoRectOutline(float x, float y, float w, float h, uint32_t c) {
	rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c);
	rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c);
}

// deco textures (found in loadAtlas; -1 when the romfs predates the deco sweep -> nothing is drawn)
DecoSubs dsub;
void decoLoadSubs() {
	dsub.lamp = findSub("scenery/lamp");
	dsub.hanginglamp = findSub("objects/hanginglamp");
	dsub.lightbeam = findSub("util/lightbeam");
	dsub.lightbeamV = findSub("deco/lightbeam_v");
	dsub.debris = findSub("scenery/debris");
	char nm[48];
	for (int i = 0; i < 3; i++) { snprintf(nm, sizeof nm, "scenery/fgdebris/rock_a%02d", i); dsub.rockA[i] = findSub(nm); }
	for (int i = 0; i < 2; i++) { snprintf(nm, sizeof nm, "scenery/fgdebris/rock_b%02d", i); dsub.rockB[i] = findSub(nm); }
	for (int i = 0; i < 11; i++) {
		snprintf(nm, sizeof nm, "scenery/cliffside/flag%02d", i);
		dsub.flag[i] = findSub(nm);
		dsub.flagW[i] = dsub.flag[i] >= 0 ? subs[dsub.flag[i]].w : 0;
	}
	dsub.lanternHolder = findSub("objects/resortLantern/holder");
	snprintf(nm, sizeof nm, "objects/resortLantern/lantern00"); dsub.lantern[0] = findSub(nm);
	snprintf(nm, sizeof nm, "objects/resortLantern/lantern01"); dsub.lantern[1] = findSub(nm);
	snprintf(nm, sizeof nm, "objects/resortLantern/lantern02"); dsub.lantern[2] = findSub(nm);
	dsub.eyeBG = findSub("scenery/temple/eye/bg_eye");
	dsub.eyeFG = findSub("scenery/temple/eye/fg_eye");
	dsub.pupilBG = findSub("scenery/temple/eye/bg_pupil");
	dsub.pupilFG = findSub("scenery/temple/eye/fg_pupil");
	for (int i = 0; i < 4; i++) {
		snprintf(nm, sizeof nm, "scenery/temple/eye/bg_lid%02d", i); dsub.lidBG[i] = findSub(nm);
		snprintf(nm, sizeof nm, "scenery/temple/eye/fg_lid%02d", i); dsub.lidFG[i] = findSub(nm);
	}
	dsub.rhStatue = findSub("objects/reflectionHeart/statue");
	dsub.rhGem = findSub("objects/reflectionHeart/gem");
	for (int i = 0; i < 4; i++) { snprintf(nm, sizeof nm, "objects/reflectionHeart/hint%02d", i); dsub.rhHint[i] = findSub(nm); }
	for (int i = 0; i < 7; i++) { snprintf(nm, sizeof nm, "objects/reflectionHeart/torch%02d", i); dsub.rhTorch[i] = findSub(nm); }
}

// Level.WindSineTimer / WindSine (the global sine the Wire and CliffsideWindFlag sway with)
static float windSineTimer = 0, windSine = 0;
void decoWindTick() { windSineTimer += DT; windSine = (sinf(windSineTimer) + 1.0f) / 2.0f; }

// Scene.TimeActive equivalent: base.Update() increments it only on frames where the level fully
// updates (not during transitions/freezes), before the entity passes. TempleEye's blink interval
// samples it; reset on chapter (re)start like Monocle does for a new Scene.
float sceneTime = 0;
void decoTimeTick() { sceneTime += DT; }
void decoLevelStart() { windSineTimer = windSine = 0; sceneTime = 0; }
bool sceneOnInterval(float interval) {
	return (int)((sceneTime - DT) / interval) < (int)(sceneTime / interval); // Scene.OnInterval (stateless boundary crossing)
}

// ------------------------------------------------------------------ Torch / Lamp (mirror temple, Golden Ridge)
std::deque<TorchData> torchd;

void decoLoadTorch(Ent &e) {
	e.w = e.h = 32; e.collidable = false;
	TorchData t;
	t.startLit = (e.d.flags & 1) != 0;
	t.sp.create(t.startLit ? "litTorch" : "torch");
	if (t.startLit) { t.lit = true; t.sp.play("on"); } // Added(): startLit -> lit, sprite "on"
	e.aux = (int)torchd.size();
	torchd.push_back(t);
}
void decoTorchUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)torchd.size()) return;
	TorchData &t = torchd[e.aux];
	t.sp.update();
	if (t.lit || player.dead) return;
	if (overlap(player.left(), player.top(), player.right(), player.bottom(), e.x - 16, e.y - 16, e.x + 16, e.y + 16)) {
		// OnPlayer: light up. The torch_<id> session flag, light tween and particles are deferred (no EntityID/lights in the port)
		t.lit = true;
		Audio::Play("event:/game/05_mirror_temple/torch_activate", (float)e.x, (float)e.y);
		t.sp.play("turnOn");
		pEmitN(PS_FG, PT_Torch_P_OnLight, 12, (float)e.x, (float)e.y, 3.f, 3.f); // ParticlesFG.Emit(P_OnLight, 12, Position, (3, 3))
	}
}
void decoTorchDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.aux < 0 || e.aux >= (int)torchd.size()) return;
	TorchData &t = torchd[e.aux];
	t.sp.render((float)e.x, (float)e.y, cx, cy);
	if (t.lit) bloomAdd((float)e.x, (float)e.y, 0.5f, 8.f); // Torch.bloom: BloomPoint(0.5, 8)
	if (t.lit) lightingAdd((float)e.x, (float)e.y, t.startLit ? 0xFFD280FFu : 0x80FFFFFFu, 1.f, 48.f, 64.f); // Torch.light: VertexLight(Color, 1, 48, 64), StartLitColor = Lerp(White, Orange, .5), Color = Lerp(White, Cyan, .5); the OnPlayer BackOut tween (radius +32 fading to 0) is not modelled
}

// Lamp.cs: a static 16x80 image (origin centre-bottom); the broken half of scenery/lamp
void decoLampDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || dsub.lamp < 0) return;
	int sx = (e.d.flags & 1) ? 16 : 0;
	if (!(e.d.flags & 1)) bloomAdd((float)e.x, (float)e.y - 66.f, 1.f, 16.f); // !broken: BloomPoint((0, -66), 1, 16)
	drawSubRect(dsub.lamp, sx, 0, 16, 80, floorf(e.x - cx) - 8, floorf(e.y - cy) - 80);
}

// ------------------------------------------------------------------ HangingLamp / ResortLantern (Old Site, Resort, Summit)
// HangingLamp.cs: a chain of 8x8 images (origin (4, -i)), the ceiling cap and the lamp head, all rotated by the
// pendulum angle around the entity position; Render() draws each image's black outline (DrawOutline: the 8 neighbours) first. Light + bloom ride the lamp head.
std::deque<HangLampData> hangd;
void decoLoadHangingLamp(Ent &e) {
	int len = e.d.h; if (len < 16) len = 16; // Length = Math.Max(16, data.Height)
	e.x = e.d.x + 4; // Position = position + UnitX * 4
	e.w = 8; e.h = len; e.collidable = false;
	e.len = (float)len;
	HangLampData l;
	e.aux = (int)hangd.size(); hangd.push_back(l);
}
void decoHangingLampUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)hangd.size()) return;
	HangLampData &l = hangd[e.aux];
	float len = e.len;
	if (!player.dead && overlap(e.x - 4, e.y, e.x + 4, e.y + (int)len, player.left(), player.top(), player.right(), player.bottom())) {
		l.speed = -player.spdX * 0.005f * (((float)player.y - (float)e.y) / len); // Collider.Collide(player)
		if (fabsf(l.speed) < 0.1f) l.speed = 0;
	}
	float num = (sgn(l.rotation) == sgn(l.speed) ? 8.0f : 6.0f);
	if (fabsf(l.rotation) < 0.5f) num *= 0.5f;
	if (fabsf(l.rotation) < 0.25f) num *= 0.5f;
	l.speed += -(float)sgn(l.rotation) * num * DT;
	l.rotation += l.speed * DT;
	l.rotation = fmaxf(-0.4f, fminf(0.4f, l.rotation));
	if (fabsf(l.rotation) < 0.02f && fabsf(l.speed) < 0.2f) l.rotation = l.speed = 0;
}
void drawSubRectRot(int s, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy, float rot, uint32_t tint) {
	if (s < 0) return;
	const Sub &u = subs[s];
	drawCalls++;
	plat_draw_rot(u.page, u.x + sx, u.y + sy, sw, sh, x, y, ox, oy, 1, 1, rot, tint);
}
static void hangingLampImages(int len, float x, float y, float rot, uint32_t tint) { // the images in Add order: links, cap, head
	for (int i = 0; i < len - 8; i += 8) drawSubRectRot(dsub.hanginglamp, 0, 8, 8, 8, x, y, 4.0f, (float)-i, rot, tint);
	drawSubRectRot(dsub.hanginglamp, 0, 0, 8, 8, x, y, 4.0f, 0.0f, rot, tint);
	drawSubRectRot(dsub.hanginglamp, 0, 16, 8, 8, x, y, 4.0f, (float)-(len - 8), rot, tint);
}
void decoHangingLampDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || dsub.hanginglamp < 0 || e.aux < 0 || e.aux >= (int)hangd.size()) return;
	HangLampData &l = hangd[e.aux];
	int len = (int)e.len;
	float x = e.x - cx, y = e.y - cy;
	{ float lx = (float)e.x + cosf(l.rotation + (float)M_PI / 2.f) * (e.len - 4.f), ly = (float)e.y + sinf(l.rotation + (float)M_PI / 2.f) * (e.len - 4.f);
	  if (e.visible) lightingAdd(lx, ly, 0xFFFFFFFFu, 1.f, 24.f, 48.f); bloomAdd(lx, ly, 1.f, 48.f); } // light / bloom Position = AngleToVector(rotation + PI / 2, Length - 4)
	for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) // GraphicsComponent.DrawOutline(1): black, the 8 neighbours
		if (dx != 0 || dy != 0) hangingLampImages(len, x + (float)dx, y + (float)dy, l.rotation, 0x000000FFu);
	hangingLampImages(len, x, y, l.rotation, 0u);
}

// ResortLantern.cs: holder + lantern sprite (AddLoop "light" over lantern00/01/02, frames 0,0,1,2,1 @ 0.3) that swings by a
// Wiggler(2.5, 1.2, StartZero) rotation when the moving player touches the Hitbox(8, 8, -4, -4). Awake mirrors both images
// when a Solid is at Position + (8, 0). The VertexLight / BloomPoint pulse on alphaTimer.
std::deque<LanternData> lanternd;
static const int lanternSeq[5] = {0, 0, 1, 2, 1};
void decoLoadResortLantern(Ent &e) {
	e.w = 8; e.h = 8; e.collidable = false; // Hitbox(8, 8, -4, -4)
	LanternData l;
	l.rnd.init(e.roomIdx * 100003 + e.entIdx * 31 + 5); // Calc.Random.Choose(1, -1): the global RNG is time-seeded
	l.flip = solidAny(e.x + 4, e.y - 4, e.x + 12, e.y + 4); // Awake: CollideCheck<Solid>(Position + UnitX * 8)
	e.aux = (int)lanternd.size(); lanternd.push_back(l);
}
void decoResortLanternUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)lanternd.size()) return;
	LanternData &l = lanternd[e.aux];
	l.timer += DT;
	if (l.timer >= 0.3f) { l.timer -= 0.3f; l.frame = (l.frame + 1) % 5; }
	if (l.wActive) { // Wiggler.Update
		l.wSine += 6.2831855f * 1.2f * DT;
		l.wCounter -= DT / 2.5f;
		if (l.wCounter <= 0.0f) { l.wCounter = 0.0f; l.wActive = false; }
		l.wValue = cosf(l.wSine) * l.wCounter;
	}
	if (l.collideTimer > 0.0f) l.collideTimer -= DT; // Update: collideTimer -= dt
	l.alphaTimer += DT; l.alpha = l.bloomA = 0.95f + sinf(l.alphaTimer * 1.f) * 0.05f; // bloom.Alpha = light.Alpha = 0.95 + sin(alphaTimer) * 0.05
	if (!player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), e.x - 4, e.y - 4, e.x + 4, e.y + 4)) { // PlayerCollider(OnPlayer)
		if (l.collideTimer <= 0.0f) {
			if (player.spdX != 0 || player.spdY != 0) {
				l.collideTimer = 0.5f;
				l.mult = l.rnd.next(2) == 0 ? 1 : -1;
				l.wCounter = 1.0f; l.wSine = 1.5707964f; l.wValue = 0.0f; l.wActive = true; // wiggler.Start() with StartZero
			}
		} else l.collideTimer = 0.5f;
	}
}
void decoResortLanternDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.aux < 0 || e.aux >= (int)lanternd.size()) return;
	LanternData &l = lanternd[e.aux];
	float x = e.x - cx, y = e.y - cy, flip = l.flip ? -1.0f : 1.0f;
	if (e.visible) lightingAdd((float)e.x, (float)e.y, 0xFFFFFFFFu, l.alpha, 32.f, 64.f); bloomAdd((float)e.x, (float)e.y, l.bloomA, 8.f);
	if (dsub.lanternHolder >= 0) { const Sub &u = subs[dsub.lanternHolder]; drawSub(dsub.lanternHolder, x, y, (float)u.w / 2.0f, (float)u.h / 2.0f, flip, 1); } // holder: CenterOrigin
	int s = dsub.lantern[lanternSeq[l.frame]];
	if (s >= 0) drawSubRot(s, x + (l.flip ? 1.0f : -1.0f), y - 5, 7, 7, flip, 1, l.wValue * (float)l.mult * 0.017453292f * 30.0f); // Origin (7,7), Position (-1,-5) (+2 mirrored), Rotation = wiggler * mult * 30 deg
}

// ------------------------------------------------------------------ TempleEye (Mirror Temple)
// TempleEye.cs: bg/fg eye + pupil textures (16x16, DrawCentered) with a 16x16 eyelid sprite on top.
// "blink" = frames 0,1,1,2,3,0 at 0.08s after an idle timer of Range(1,15)s. isBG (depth 8990 vs
// -10001) comes from a point solid query at Added time; the pupil tracks the TheoCrystal at 16 px/s.
std::deque<EyeData> eyed;
static const int eyeLidSeq[6] = {0, 1, 1, 2, 3, 0};
static void decoTempleEyeBlink(EyeData &l) { l.blinking = true; l.lidFrame = 0; l.lidTime = 0; }
void decoLoadTempleEye(Ent &e) {
	e.w = e.h = 0; e.collidable = false;
	EyeData l;
	e.aux = (int)eyed.size(); eyed.push_back(l);
}
static void decoTempleEyeAdded(Ent &e) { // Added(): isBG check, SetBlinkTimer
	if (e.aux < 0 || e.aux >= (int)eyed.size()) return;
	EyeData &l = eyed[e.aux];
	e.flag = !solidPoint(e.x, e.y); // isBG = !CollideCheck<Solid>(Position); tiles-only approximation
	l.blinkTimer = decoRnd.range(1.0f, 15.0f);
}
static void decoTempleEyeAwake(Ent &e) { // Awake(): the pupil starts on the TheoCrystal
	const Ent *t = firstTheo();
	if (!t || e.aux < 0 || e.aux >= (int)eyed.size()) return;
	EyeData &l = eyed[e.aux];
	const TheoData &td = thd[t->aux];
	float dx = td.px - (float)e.x, dy = (td.py - 5.0f) - (float)e.y; // (Center - Position).SafeNormalize()
	if (dx != 0.0f || dy != 0.0f) { float inv = 1.0f / sqrtf(dx * dx + dy * dy); l.tx = dx * inv; l.ty = dy * inv; }
	l.px = l.tx * 3.0f; l.py = l.ty * 3.0f;
}
void decoTempleEyeUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)eyed.size()) return;
	EyeData &l = eyed[e.aux];
	float ttx = l.tx * 3.0f, tty = l.ty * 3.0f; // Calc.Approach(pupilPosition, pupilTarget * 3f, DT * 16f)
	float maxMove = DT * 16.0f;
	if (maxMove != 0.0f && (l.px != ttx || l.py != tty)) {
		float dx = ttx - l.px, dy = tty - l.py, d = sqrtf(dx * dx + dy * dy);
		if (d < maxMove) { l.px = ttx; l.py = tty; }
		else { float inv = 1.0f / d; l.px += dx * inv * maxMove; l.py += dy * inv * maxMove; }
	}
	const Ent *t = firstTheo();
	if (t) {
		const TheoData &td = thd[t->aux];
		float dx = td.px - (float)e.x, dy = (td.py - 5.0f) - (float)e.y;
		if (dx != 0.0f || dy != 0.0f) { float inv = 1.0f / sqrtf(dx * dx + dy * dy); l.tx = dx * inv; l.ty = dy * inv; }
		if (sceneOnInterval(0.25f) && decoRnd.nextFloat() < 0.01f) decoTempleEyeBlink(l); // Calc.Random.Chance(0.01f) via the private RNG
	}
	l.blinkTimer -= DT;
	if (l.blinkTimer <= 0.0f) { l.blinkTimer = decoRnd.range(1.0f, 15.0f); decoTempleEyeBlink(l); }
	if (l.blinking) { // eyelid Sprite component update (Monocle advances at most one frame per update)
		l.lidTime += DT;
		if (l.lidTime >= 0.08f) { l.lidTime -= 0.08f; if (++l.lidFrame >= 6) l.blinking = false; }
	}
}
void decoTempleEyeDraw(const Ent &e, float cx, float cy, bool front) {
	if (front != e.flag || e.aux < 0 || e.aux >= (int)eyed.size()) return; // isBG: bg eyes draw in the back pass, fg in the front pass
	EyeData &l = eyed[e.aux];
	float x = floorf(e.x - cx), y = floorf(e.y - cy);
	drawSub(e.flag ? dsub.eyeBG : dsub.eyeFG, x, y, 8, 8);                                    // DrawCentered(Position)
	drawSub(e.flag ? dsub.pupilBG : dsub.pupilFG, floorf(x + l.px), floorf(y + l.py), 8, 8);  // Position + pupilPosition
	int f = l.blinking ? eyeLidSeq[l.lidFrame > 5 ? 5 : l.lidFrame] : 0;
	drawSub(e.flag ? dsub.lidBG[f] : dsub.lidFG[f], x, y, 8, 8);                               // eyelid renders on top (base.Render last)
}

// ------------------------------------------------------------------ LightBeam (Mirror Temple, Golden Ridge)
// LightBeam.cs: 80x1 "util/lightbeam" drawn as a quad scaled to (LightLength/80, LightWidth) and
// rotated by Rotation + 90deg; the port cannot rotate sprites, so the axis-aligned rotations use the
// original texture (horizontal) or the transposed deco/lightbeam_v (vertical). alpha approaches the
// player-distance visibility target; flag="badeline_connection" beams (bit3) are inert. Emitter
// particles (level.OnInterval + Calc.Random) are deferred.
std::deque<BeamData> beamd;
void decoLoadLightBeam(Ent &e) {
	e.collidable = false;
	e.counter = e.d.flags & 3;              // bits0-1: rotation quadrant ((rot/90) mod 4)
	e.flag = (e.d.flags & 8) != 0;          // bit3: flag == badeline_connection
	BeamData l;
	l.timer = decoRnd.nextFloat(1000.0f);   // Calc.Random.NextFloat(1000f)
	e.aux = (int)beamd.size(); beamd.push_back(l);
}
void decoLightBeamUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)beamd.size()) return;
	BeamData &l = beamd[e.aux];
	l.timer += DT;
	if (player.dead || e.flag) return; // GetEntity<Player>() != null && (Flag empty || session flag)
	float rot = (float)(e.counter & 3) * (float)M_PI / 2.0f;
	float dx = cosf(rot + (float)M_PI / 2.0f), dy = sinf(rot + (float)M_PI / 2.0f); // AngleToVector(Rotation + pi/2, 1)
	// Calc.ClosestPointOnLine(Position, Position + dir * 10000, player.Center)
	V2 pc = playerCenter();
	float ex = dx * 10000.0f, ey = dy * 10000.0f;
	float t = ((pc.x - (float)e.x) * ex + (pc.y - (float)e.y) * ey) / (ex * ex + ey * ey);
	t = fmaxf(0.0f, fminf(1.0f, t));
	float qx = (float)e.x + ex * t, qy = (float)e.y + ey * t;
	float vx = qx - (float)e.x, vy = qy - (float)e.y;
	float target = fminf(1.0f, fmaxf(0.0f, (sqrtf(vx * vx + vy * vy) - 8.0f) / (float)e.d.h));
	vx = qx - pc.x; vy = qy - pc.y;
	if (sqrtf(vx * vx + vy * vy) > (float)e.d.w / 2.0f) target = 1.0f;
	if (trans.active) target = 0.0f; // Level.Transitioning
	l.alpha = approach(l.alpha, target, DT * 4.0f);
	if (l.alpha >= 0.5f && sceneOnInterval(0.8f)) { // the drifting glow P_Glow along the beam
		float num = (float)(int)floorf(prRange(0.f, (float)(e.d.w - 4))) + 2.f - (float)(e.d.w / 2);
		float px = (float)e.x - dx * 4.f + num * -dy, py = (float)e.y - dy * 4.f + num * dx; // Perpendicular() = (-y, x)
		pEmitDir(PS_MID, PT_LightBeam_P_Glow, px, py, rot + (float)M_PI / 2.0f);
	}
}
void decoLightBeamDraw(const Ent &e, float cx, float cy, bool front) {
	// depth -9998: in front of the player, behind the fg tiles (vanilla draws Foreground after all entities)
	if (!front || e.aux < 0 || e.aux >= (int)beamd.size() || dsub.lightbeam < 0 || dsub.lightbeamV < 0) return;
	BeamData &l = beamd[e.aux];
	if (!(l.alpha > 0.0f)) return;
	int q = e.counter & 3;
	float W = (float)e.d.w, L = (float)e.d.h;
	float rot = (float)q * (float)M_PI / 2.0f;
	float ax = cosf(rot), ay = sinf(rot); // AngleToVector(Rotation, 1)
	float x = e.x - cx, y = e.y - cy;
	auto tex = [&](float offset, float width, float length, float a) { // DrawTexture(offset, width, length, a)
		if (width < 1.0f) return;
		float al = a * l.alpha;
		if (al <= 0.0f) return;
		float tx = x + ax * offset, ty = y + ay * offset;
		// color (0.8, 1, 1) * a * alpha: the tint is 0xRRGGBBAA - RGB replaces the texture colour, A scales it
		uint32_t tint = 0xCCFFFF00 | (uint32_t)(al < 1.0f ? al * 255.0f : 255.0f);
		drawCalls++;
		if (q == 0 || q == 2) { // vertical beam via the transposed texture: pixel (a,b) -> pos + ((a-0.5)W, +/-b*L/80)
			const Sub &u = subs[dsub.lightbeamV];
			plat_draw(u.page, u.x, u.y, u.w, u.h, tx, ty, 0.5f, 0.0f, width, (q == 0 ? 1.0f : -1.0f) * length / 80.0f, tint);
		} else { // horizontal beam: pixel (a,b) -> pos + (+/-a*L/80, (b-0.5)W)
			const Sub &u = subs[dsub.lightbeam];
			plat_draw(u.page, u.x, u.y, u.w, u.h, tx, ty, 0.0f, 0.5f, (q == 3 ? 1.0f : -1.0f) * length / 80.0f, width, tint);
		}
	};
	tex(0.0f, W, (L - 4.0f) + sinf(l.timer * 2.0f) * 4.0f, 0.4f);
	for (int i = 0; i < (int)W; i += 4) {
		float num = l.timer + (float)i * 0.6f;
		float num2 = 4.0f + sinf(num * 0.5f + 1.2f) * 4.0f;
		float offset = sinf((num + (float)(i * 32)) * 0.1f + sinf(num * 0.05f + (float)i * 0.1f) * 0.25f) * (W / 2.0f - num2 / 2.0f);
		float length = L + sinf(num * 0.25f) * 8.0f;
		float a = 0.6f + sinf(num + 0.8f) * 0.3f;
		tex(offset, num2, length, a);
	}
}

// ------------------------------------------------------------------ Cobweb (Old Site / Mirror Temple)
// Cobweb.cs: a 12-step quadratic curve sagging 8px mid-way (wobbling +-4) plus one short 4-step curve
// per offshoot node; the first two and last two steps use the darkened `edge` colour.
std::deque<WebData> webd;

void decoLoadCobweb(Ent &e) {
	e.collidable = false;
	decoRndSeed();
	WebData w;
	w.ax = (float)e.x; w.ay = (float)e.y;
	w.bx = (float)e.d.nx; w.by = (float)e.d.ny;
	// one offshoot per extra node; ending = Calc.Random.Range(0.3f, 0.7f)
	for (size_t k = 0; k + 1 < e.d.tiles.size(); k += 2) {
		w.shoots.push_back(v2((float)(int16_t)e.d.tiles[k], (float)(int16_t)e.d.tiles[k + 1]));
		w.endings.push_back(0.3f + decoRnd.nextFloat() * 0.4f);
	}
	w.wave = decoRnd.nextFloat();
	e.aux = (int)webd.size(); webd.push_back(w);
}
static void decoCobwebAdded(Ent &e) {
	if (e.aux < 0 || e.aux >= (int)webd.size()) return;
	WebData &w = webd[e.aux];
	decoRandI(1); // Calc.Random.Choose(CobwebColor): one sample even for a 1-colour palette
	// AreaData.CobwebColor: MirrorTemple #9f2166, every other ported area the default #696a6a
	w.col = (mapIndex == 5 || mapIndex == 8 || mapIndex == 19) ? 0x9F2166FF : 0x696A6AFF;
	w.edge = colorLerp(w.col, 0x0F0E17FF, 0.2f);
	// Added: RemoveSelf unless BOTH anchors collide with a Solid
	if (!solidAny((int)w.ax - 2, (int)w.ay - 2, (int)w.ax + 2, (int)w.ay + 2) ||
	    !solidAny((int)w.bx - 2, (int)w.by - 2, (int)w.bx + 2, (int)w.by + 2)) {
		e.removed = true;
		return;
	}
	for (size_t i = 0; i < w.shoots.size();) {
		if (!solidAny((int)w.shoots[i].x - 2, (int)w.shoots[i].y - 2, (int)w.shoots[i].x + 2, (int)w.shoots[i].y + 2)) {
			w.shoots.erase(w.shoots.begin() + i);
			w.endings.erase(w.endings.begin() + i);
		} else i++;
	}
}
void decoCobwebUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)webd.size()) return;
	webd[e.aux].wave += DT;
}
static V2 decoWebPoint(float ax, float ay, float bx, float by, float wave, float t) {
	float mx = (ax + bx) * 0.5f, my = (ay + by) * 0.5f + 8.0f + sinf(wave) * 4.0f;
	float u = 1.0f - t;
	return v2(u * u * ax + 2.0f * u * t * mx + t * t * bx, u * u * ay + 2.0f * u * t * my + t * t * by);
}
static void decoWebCurve(const WebData &w, float ax, float ay, float bx, float by, int steps, bool shoots, float cx, float cy) {
	if (shoots) {
		for (size_t i = 0; i < w.shoots.size(); i++) {
			V2 p = decoWebPoint(ax, ay, bx, by, w.wave, w.endings[i]);
			decoWebCurve(w, w.shoots[i].x, w.shoots[i].y, p.x, p.y, 4, false, cx, cy);
		}
	}
	float vx = ax, vy = ay;
	for (int j = 1; j <= steps; j++) {
		V2 p = decoWebPoint(ax, ay, bx, by, w.wave, (float)j / (float)steps);
		decoLine(vx - cx, vy - cy, p.x - cx, p.y - cy, (j <= 2 || j >= steps - 1) ? w.edge : w.col);
		float dx = vx - p.x, dy = vy - p.y; // val = point + (val - point).SafeNormalize(): start the next line 1px back
		float len = sqrtf(dx * dx + dy * dy);
		if (len != 0) { vx = p.x + dx / len; vy = p.y + dy / len; } else { vx = p.x; vy = p.y; }
	}
}
void decoCobwebDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || e.aux < 0 || e.aux >= (int)webd.size()) return; // depth -1: after the player, behind the fg tiles
	const WebData &w = webd[e.aux];
	// whole-web cull, before any curve is built. Main curve: inside the hull of the anchors and the control point, whose y is 4..12 below their mid point. Offshoots: from their
	// own point to a point on the main curve, with a control point again up to 12 below. A line's start, stepped 1 px back, is covered by decoBoxOff's margin.
	float minX = fminf(w.ax, w.bx), maxX = fmaxf(w.ax, w.bx), minY = fminf(w.ay, w.by), maxY = fmaxf(w.ay, w.by) + 12.f;
	for (const V2 &s : w.shoots) { minX = fminf(minX, s.x); maxX = fmaxf(maxX, s.x); minY = fminf(minY, s.y); maxY = fmaxf(maxY, s.y); }
	if (!w.shoots.empty()) maxY += 12.f;
	if (decoBoxOff(minX - cx, minY - cy, maxX - cx, maxY - cy)) return;
	decoWebCurve(w, w.ax, w.ay, w.bx, w.by, 12, true, cx, cy);
}

// ------------------------------------------------------------------ Clothesline / CliffFlags (Flagline.cs)
// Shared engine: a sagging curve from `From` to node[0] with alternating gaps and hanging cloth flags
// (pins + lighter highlights cap every cloth). Clothesline and CliffFlags differ only in palette,
// sizes and the droop amount (0.6 vs 0.2).
std::deque<FlaglineData> fld;

void decoLoadFlagline(Ent &e, int kind) {
	e.collidable = false;
	uint32_t cs[4];
	int mnH, mxH, mnL, mxL;
	float droop;
	if (kind == 0) { // Clothesline: 8..20 / 8..16, droop 0.6
		cs[0] = 0x0D2E6BFF; cs[1] = 0x3D2688FF; cs[2] = 0x4F6E9DFF; cs[3] = 0x47194AFF;
		mnH = 8; mxH = 20; mnL = 8; mxL = 16; droop = 0.6f;
	} else { // CliffFlags: 10 / 10, droop 0.2
		cs[0] = 0xD85F2FFF; cs[1] = 0xD82F63FF; cs[2] = 0x2FD8A2FF; cs[3] = 0xD8D62FFF;
		mnH = 10; mxH = 10; mnL = 10; mxL = 10; droop = 0.2f;
	}
	decoRndSeed();
	FlaglineData f;
	for (int i = 0; i < 4; i++) { f.cols[i] = cs[i]; f.high[i] = colorLerp(cs[i], 0xFFFFFFFF, 0.1f); }
	f.droop = droop;
	f.wave = decoRnd.nextFloat() * 6.2831853f; // Calc.Random.NextFloat() * (PI * 2)
	for (int i = 0; i < 10; i++) {
		f.clothes[i].color = decoRnd.next(4);
		f.clothes[i].height = decoRnd.rangeI(mnH, mxH);
		f.clothes[i].length = decoRnd.rangeI(mnL, mxL);
		f.clothes[i].step = decoRnd.rangeI(2, 8);
	}
	e.aux = (int)fld.size(); fld.push_back(f);
}
void decoFlaglineUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)fld.size()) return;
	fld[e.aux].wave += DT;
}
void decoFlaglineDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.aux < 0 || e.aux >= (int)fld.size()) return; // depth 8999: behind the player
	const FlaglineData &f = fld[e.aux];
	float fx = (float)e.x, fy = (float)e.y, tx = (float)e.d.nx, ty = (float)e.d.ny;
	bool fromFirst = fx < tx;
	float ax = fromFirst ? fx : tx, ay = fromFirst ? fy : ty; // curve begin: the smaller-X end
	float bx = fromFirst ? tx : fx, by = fromFirst ? ty : fy;
	float dx = ax - bx, dy = ay - by;
	float len = sqrtf(dx * dx + dy * dy);
	if (len < 0.001f) return;
	float sag = len / 8.0f;
	float ccx = (ax + bx) * 0.5f;
	float ccy = (ay + by) * 0.5f + sag + sinf(f.wave) * sag * 0.3f;
	float t = 0.0f;
	int ci = 0;
	bool flag = false;
	float p4x = ax, p4y = ay;
	while (t < 1.0f) {
		const ClothData &c = f.clothes[ci % 10];
		t += (float)(flag ? c.length : c.step) / len;
		float u = 1.0f - t;
		float p5x = u * u * ax + 2.0f * u * t * ccx + t * t * bx;
		float p5y = u * u * ay + 2.0f * u * t * ccy + t * t * by;
		decoLine(p4x - cx, p4y - cy, p5x - cx, p5y - cy, f.lineCol);
		if (t < 1.0f && flag) {
			float num5 = (float)c.length * f.droop;
			float scx = (p4x + p5x) * 0.5f;
			float scy = (p4y + p5y) * 0.5f + num5 + sinf(f.wave * 2.0f + t) * num5 * 0.4f;
			float v6x = p4x, v6y = p4y;
			for (float k = 1.0f; k <= (float)c.length; k += 1.0f) {
				float pct = k / (float)c.length;
				float u2 = 1.0f - pct;
				float px2 = u2 * u2 * p4x + 2.0f * u2 * pct * scx + pct * pct * p5x;
				float py2 = u2 * u2 * p4y + 2.0f * u2 * pct * scy + pct * pct * p5y;
				if (px2 != v6x) { // Draw.Rect truncates its rect (XNA Rectangle(int) casts)
					rect((float)(int)(v6x - cx), (float)(int)(v6y - cy), (float)(int)(px2 - v6x + 1.0f), (float)c.height, f.cols[c.color]);
					v6x = px2; v6y = py2;
				}
			}
			rect((float)(int)(p4x - cx), (float)(int)(p4y - cy), 1, (float)c.height, f.high[c.color]);
			rect((float)(int)(p5x - cx), (float)(int)(p5y - cy), 1, (float)c.height, f.high[c.color]);
			rect((float)(int)(p4x - cx), (float)(int)(p4y - cy) - 1, 1, 3, f.pinCol);
			rect((float)(int)(p5x - cx), (float)(int)(p5y - cy) - 1, 1, 3, f.pinCol);
			ci++;
		}
		p4x = p5x; p4y = p5y;
		flag = !flag;
	}
}

// ------------------------------------------------------------------ CliffsideWindFlag (golden ridge)
// Every 1px texture column shears with the wind (rising shear, drooping tip that fades as the wind
// picks up) and approaches its target at 40px/s; a small per-column sine adds the ripple.
std::deque<ClfData> clfd;

static float decoClifWind() { // Calc.ClampedMap(|Wind.X|, 0, 800)
	return fminf(fmaxf(fabsf(windX) / 800.0f, 0.0f), 1.0f);
}
void decoLoadCliffsideFlag(Ent &e) {
	e.collidable = false;
	decoRndSeed();
	ClfData f;
	int idx = e.d.flags & 0xF; // data.Int("index") 0..10
	if (idx > 10 || dsub.flag[idx] < 0) idx = 0;
	f.sub = dsub.flag[idx];
	f.n = f.sub >= 0 ? subs[f.sub].w : 0; // Segment[] is the texture's width
	if (f.n > 48) f.n = 48;
	f.sine = decoRnd.nextFloat(6.2831853f);
	f.random = decoRnd.nextFloat();
	e.aux = (int)clfd.size(); clfd.push_back(f);
}
static void decoClifSet(ClfData &f, int i, bool snap, float wind, float sineTerm) { // wind = decoClifWind() and sineTerm = 0.9f + sinf(-f.sine) * 0.1f are the same for every node of a flag: the callers evaluate them once
	float val = (float)(i * f.sign) * (0.2f + wind * 0.8f * (0.8f + f.random * 0.2f)) * sineTerm;
	float num = sinf((float)i * 0.1f - f.sine * 0.5f) * ((float)i / (float)f.n) * (float)i * 0.2f; // Sin(sine*0.5 - i*0.1)
	float amt = fminf(fmaxf(ceilf(wind), 0.0f), 1.0f); // Calc.LerpClamp(..., ceil(wind))
	float tx = num + (val - num) * amt;
	float ty = (float)i / (float)f.n * fmaxf(0.1f, 1.0f - wind) * 16.0f;
	if (snap) { f.ox[i] = tx; f.oy[i] = ty; }
	else { f.ox[i] = approach(f.ox[i], tx, DT * 40.0f); f.oy[i] = approach(f.oy[i], ty, DT * 40.0f); }
}
static void decoCliffsideFlagAdded(Ent &e) {
	if (e.aux < 0 || e.aux >= (int)clfd.size()) return;
	ClfData &f = clfd[e.aux];
	f.sign = 1;
	if (decoClifWind() != 0.0f) f.sign = windX > 0 ? 1 : -1; // Math.Sign(Level.Wind.X)
	{ float wind0 = decoClifWind(), st0 = 0.9f + sinf(-f.sine) * 0.1f; for (int i = 0; i < f.n; i++) decoClifSet(f, i, true, wind0, st0); }
}
void decoCliffsideFlagUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)clfd.size()) return;
	ClfData &f = clfd[e.aux];
	float wind = decoClifWind();
	if (wind != 0.0f) f.sign = windX > 0 ? 1 : -1;
	f.sine += DT * (4.0f + wind * 4.0f) * (0.8f + f.random * 0.2f);
	{ float wind1 = decoClifWind(), st1 = 0.9f + sinf(-f.sine) * 0.1f; for (int k = 0; k < f.n; k++) decoClifSet(f, k, false, wind1, st1); }
}
void decoCliffsideFlagDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.aux < 0 || e.aux >= (int)clfd.size()) return; // depth 8999: behind the player
	const ClfData &f = clfd[e.aux];
	if (f.sub < 0 || f.n <= 0) return;
	float x = floorf(e.x - cx), y = floorf(e.y - cy);
	int h = subs[f.sub].h;
	for (int i = 0; i < f.n; i++) {
		float wave = (float)i / (float)f.n * sinf((float)i * 0.1f - f.sine) * 2.0f; // Sin(-i*0.1 + sine)
		drawSubRect(f.sub, i, 0, 1, h, x + f.ox[i], y + f.oy[i] + wave);
	}
}

// ------------------------------------------------------------------ Wire (golden ridge)
// 16-segment quadratic curve; the control point sways with Level.WindSineTimer and Level.VisualWind.
 // bx, by = Curve.Begin (CS02_DreamingPhonecall.WireFalls moves it)
std::deque<WireData> wired;
void decoLoadWire(Ent &e) {
	e.collidable = false;
	WireData w;
	w.rnd.init((int)fminf((float)e.x, (float)e.d.nx)); // new Random((int)Math.Min(from.X, to.X))
	w.s1 = w.rnd.nextFloat(4.0f); // RandomExt.NextFloat(4f)
	w.s2 = w.rnd.nextFloat(4.0f);
	w.bx = (float)e.x; w.by = (float)e.y;
	e.aux = (int)wired.size(); wired.push_back(w);
}
void decoWireDraw(const Ent &e, float cx, float cy, bool front) {
	if (front != e.up) return; // above -> depth -8500 (in front of the player), below -> 2000
	if (e.aux < 0 || e.aux >= (int)wired.size()) return;
	const WireData &w = wired[e.aux];
	float ax = w.bx, ay = w.by, bx = (float)e.d.nx, by = (float)e.d.ny;
	float vw = windX + windSine; // Level.VisualWind
	float vx = sinf(w.s1 + windSineTimer * 2.0f) * 8.0f * vw;
	float vy = sinf(w.s2 + windSineTimer * 2.8f) * 8.0f * vw;
	float ccx = (ax + bx) * 0.5f + vx;
	float ccy = (ay + by) * 0.5f + 24.0f + vy;
	float px = ax, py = ay;
	for (int i = 1; i <= 16; i++) {
		float t = (float)i / 16.0f, u = 1.0f - t;
		float qx = u * u * ax + 2.0f * u * t * ccx + t * t * bx;
		float qy = u * u * ay + 2.0f * u * t * ccy + t * t * by;
		decoLine(px - cx, py - cy, qx - cx, qy - cy, 0x595866FF);
		px = qx; py = qy;
	}
}

// ------------------------------------------------------------------ WaterFall (small falls, ch6/ch7)
// Awake scans down in 8px steps until the level bottom, a Water hit or a solid that blocks waterfalls.
// The render is the flat fill + two surface edges; the decomp's water-surface ripple block and the
// splash particles are deferred (see MERGE_NOTES.md).
 // endHit: the fall stops on water or a solid (WaterFall.water / solid != null)
std::deque<WaterfallData> wfd;

void decoLoadWaterfall(Ent &e) {
	e.collidable = false;
	wfd.push_back(WaterfallData());
	e.aux = (int)wfd.size() - 1;
}
static void decoWaterfallAwake(Ent &e) { // WaterFall.Awake: height = 8; probe step 8 until blocked
	if (e.aux < 0 || e.aux >= (int)wfd.size()) return;
	float h = 8.0f;
	int roomBottom = map.rooms[curRoom].bottom();
	for (;;) {
		if (!((float)e.y + h < (float)roomBottom)) break; // num < level.Bounds.Bottom
		int probe = (int)((float)e.y + h);
		if (waterAt(e.x, probe, e.x + 8, probe + 8)) { wfd[e.aux].endHit = true; break; }
		int sf = solidFirst(e.x, probe, e.x + 8, probe + 8);
		// Solid.BlockWaterfalls: map tiles block; only the decal-created bridge solids set it false
		if (sf != -1 && !(sf >= 0 && ents[sf].type == E_DECALSOLID)) { wfd[e.aux].endHit = true; break; }
		h += 8.0f;
	}
	wfd[e.aux].height = h;
}
void decoWaterfallUpdate(int i) { // WaterFall.Update: the splash where it lands (the water ripple is not modelled)
	const Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)wfd.size() || !wfd[e.aux].endHit) return;
	pEmitNDir(PS_FG, PT_Water_P_Splash, 1, (float)e.x + 4.f, (float)e.y + wfd[e.aux].height + 2.f, 8.f, 2.f, -PC_PI / 2.f);
}
void decoWaterfallDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || e.aux < 0 || e.aux >= (int)wfd.size()) return; // depth -9999: after the player
	float h = wfd[e.aux].height;
	float x = (float)e.x - cx, y = (float)e.y - cy;
	// XNA premultiplied Color * float == port straight RGB with alpha = (int)(255 * k)
	rect(x + 1.0f, y, 6.0f, h, 0x87CEFA4C); // Water.FillColor = LightSkyBlue * 0.3
	rect(x - 1.0f, y, 2.0f, h, 0x87CEFACC); // Water.SurfaceColor = LightSkyBlue * 0.8
	rect(x + 7.0f, y, 2.0f, h, 0x87CEFACC);
}

// ------------------------------------------------------------------ BigWaterfall (golden ridge lines)
// FG: solid fill + two surface edges + 1px streak lines (depth -49900, in front of the player).
// BG: fill + 3px scanline caps and streaks waving with sin(y / 6 - sine * 8) (depth 10010, behind).
// RenderPositionAtCamera parallaxes X around the camera centre (+0.2 * val FG / -0.6 * val BG); the
// decomp's unused `parallax` field is kept for the RNG draw order, and the transition fade skipped.
std::deque<BigWaterfallData> bwfd;

void decoLoadBigWaterfall(Ent &e) {
	e.collidable = false;
	decoRndSeed();
	BigWaterfallData b;
	if (e.up) { // FG
		b.parallax = 0.1f + decoRnd.nextFloat() * 0.2f;
		b.lines.push_back(3.0f);
		b.lines.push_back((float)e.w - 4.0f);
	} else { // BG
		b.parallax = -(0.7f + decoRnd.nextFloat() * 0.2f);
		b.lines.push_back(6.0f);
		b.lines.push_back((float)e.w - 7.0f);
	}
	if (e.w > 16) {
		int num = decoRnd.next(e.w / 16); // Calc.Random.Next(width / 16)
		for (int i = 0; i < num; i++) b.lines.push_back(8.0f + decoRnd.nextFloat((float)(e.w - 16)));
	}
	bwfd.push_back(b);
	e.aux = (int)bwfd.size() - 1;
}
void decoBigWaterfallUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)bwfd.size()) return;
	bwfd[e.aux].sine += DT; // BigWaterfall.Update
}
void decoBigWaterfallDraw(const Ent &e, float cx, float cy, bool front) {
	if (front != e.up || e.aux < 0 || e.aux >= (int)bwfd.size()) return; // FG front pass, BG back pass
	const BigWaterfallData &b = bwfd[e.aux];
	// RenderPositionAtCamera(Camera.Position + (160, 90))
	float valx = (float)e.x + (float)e.w * 0.5f - (cx + 160.0f);
	float sx = (e.up ? (float)e.x + valx * 0.2f : (float)e.x - valx * 0.6f) - cx;
	float sy = (float)e.y - cy;
	uint32_t fill = e.up ? 0x87CEFA4C : 0x29A7EA4C; // Water.FillColor / 29a7ea * 0.3
	uint32_t surf = e.up ? 0x87CEFACC : 0x89DBF07F; // Water.SurfaceColor / 89dbf0 * 0.5
	rect(sx, sy, (float)e.w, (float)e.h, fill);
	if (e.up) {
		rect(sx - 1.0f, sy, 3.0f, (float)e.h, surf);
		rect(sx + (float)e.w - 2.0f, sy, 3.0f, (float)e.h, surf);
		for (float line : b.lines) rect(sx + line, sy, 1.0f, (float)e.h, surf);
		return;
	}
	float row0 = fmaxf((float)e.y, floorf(cy / 3.0f) * 3.0f); // scanlines only in the camera's y span
	float row1 = fminf((float)e.y + (float)e.h, cy + 180.0f);
	for (float row = row0; row < row1; row += 3.0f) {
		int wave = (int)(sinf(row / 6.0f - b.sine * 8.0f) * 2.0f);
		rect(sx, row - cy, 4.0f + (float)wave, 3.0f, surf);
		rect(sx + (float)e.w - 4.0f + (float)wave, row - cy, 4.0f - (float)wave, 3.0f, surf);
		for (float line : b.lines) rect(sx + (float)wave + line, row - cy, 1.0f, 3.0f, surf);
	}
}

// ------------------------------------------------------------------ FlutterBird (Resort rooftops, Golden Ridge)
// A little bird that idles in place, hops around its start and flies away when the player comes within
// 48px horizontally around its height. The port runs the idle/flyaway coroutines as a per-frame state
// machine and flat-tints the (white) frames with the chosen palette colour; particles/audio and the
// digging of neighbouring birds through the dust cloud are skipped.
std::deque<BirdData> birdd;
static const uint32_t birdTint[4] = {0x89FBFFFF, 0xF0FC6CFF, 0xF493FFFF, 0x93BAFFFF};

void decoLoadFlutterBird(Ent &e) {
	e.w = e.h = 8; e.collidable = false;
	decoRndSeed();
	BirdData b;
	b.sp.create("flutterBird");
	b.color = decoRnd.next(4); // Calc.Random.Choose(colors)
	b.px = (float)e.x; b.py = (float)e.y;
	birdd.push_back(b);
	e.aux = (int)birdd.size() - 1;
	Audio::EntSource(0x100000 + e.aux * 8, b.px, b.py).Play("event:/game/general/birdbaby_tweet_loop"); // tweetingSfx
}
static void decoBirdFly(BirdData &b, int dir, float delay) { // FlutterBird.FlyAway
	if (b.flying) return;
	b.flying = true; b.phase = 2; b.dir = dir; b.delay = delay; b.t = 0;
	int bi = (int)(&b - &birdd[0]); Audio::EntSource(0x100000 + bi * 8, b.px, b.py).Stop(); Audio::EntSource(0x100000 + bi * 8 + 1, b.px, b.py).Play("event:/game/general/birdbaby_flyaway"); // tweetingSfx.Stop(); flyawaySfx.Play
}
void decoFlutterBirdUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)birdd.size()) return;
	BirdData &b = birdd[e.aux];
	// Update(): sprite.Scale approaches Sign(Scale.X) / 1 at 4 per second, then the components (sprite
	// animation, then the routine) run.
	float want = (b.sx < 0) ? -1.0f : (b.sx > 0 ? 1.0f : 0.0f);
	b.sx += fmaxf(-4.0f * DT, fminf(4.0f * DT, want - b.sx));
	b.sy += fmaxf(-4.0f * DT, fminf(4.0f * DT, 1.0f - b.sy));
	b.sp.update();
	if (b.phase == 0) { // IdleRoutine: wait (drawing the delay on the first step), alert check, hop
		if (b.t < 0) { b.delay = 0.25f + decoRnd.nextFloat(1.0f); b.t = 0; }
		if (!player.dead && fabsf((float)player.x - b.px) < 48.0f &&
		    (float)player.y > b.py - 40.0f && (float)player.y < b.py + 8.0f) {
			decoBirdFly(b, ((float)player.x < b.px) ? 1 : -1, decoRnd.nextFloat(0.2f)); // Sign(X - player.X)
			return;
		}
		b.t += DT;
		if (b.t >= b.delay) {
			Audio::Play("event:/game/general/birdbaby_hop", b.px, b.py);
			float tx = (float)e.x - 4.0f + decoRnd.nextFloat(8.0f); // target = start + (-4 + rnd * 8, 0)
			b.sx = (tx < b.px) ? -1.0f : 1.0f;
			b.hx = b.px; b.hy = b.py; b.ax = tx; b.ay = b.py;
			b.cx2 = (b.px + tx) * 0.5f; b.cy2 = b.py - 14.0f; // (from + to) / 2 - UnitY * 14
			b.t = 0; b.phase = 1; // SimpleCurve.GetPoint(0) == from
		}
	}
	else if (b.phase == 1) { // hop along the quadratic bezier at 4x speed
		b.t += 4.0f * DT;
		if (b.t >= 1.0f) {
			b.sx = (b.sx < 0.0f) ? -1.4f : 1.4f; b.sy = 0.6f; // squash on landing
			b.px = b.ax; b.py = b.ay;
			b.phase = 0; b.t = 0; b.delay = 0.25f + decoRnd.nextFloat(1.0f);
		} else {
			float p = b.t, u = 1.0f - p;
			b.px = u * u * b.hx + 2 * u * p * b.cx2 + p * p * b.ax;
			b.py = u * u * b.hy + 2 * u * p * b.cy2 + p * p * b.ay;
		}
	}
	else if (b.phase == 2) { // FlyAwayRoutine: wait, then flap and rise 4px towards the direction + 8px up
		b.t += DT;
		if (b.t >= b.delay) {
			b.sp.play("fly");
			b.sx = -(float)b.dir * 1.25f; b.sy = 1.25f;
			b.hx = b.px; b.hy = b.py; b.ax = b.px + (float)b.dir * 4.0f; b.ay = b.py - 8.0f;
			b.t = 0; b.phase = 3;
		}
	}
	else if (b.phase == 3) {
		b.t += 3.0f * DT;
		if (b.t >= 1.0f) {
			b.px = b.ax; b.py = b.ay;
			b.sx = -b.sx; b.vx = (float)b.dir * 8.0f; b.vy = -32.0f; // to = (direction, -4) * 8
			b.phase = 4;
		} else {
			float k = cubeOut(b.t);
			b.px = b.hx + (b.ax - b.hx) * k;
			b.py = b.hy + (b.ay - b.hy) * k;
		}
	}
	else if (b.phase == 4) { // fly up until 8px above the map top, scaring birds on the way
		if (!(b.py + 8.0f > (float)(map.TY * 8))) { e.removed = true; b.phase = 5; return; }
		b.vx += (float)(b.dir * 64) * DT; b.vy += -128.0f * DT;
		b.px += b.vx * DT; b.py += b.vy * DT;
		if (sceneOnInterval(0.1f) && b.py > camY + 32.0f) {
			for (size_t k = 0; k < ents.size(); k++) {
				Ent &o = ents[k];
				if (o.removed || o.type != E_FLUTTERBIRD || o.aux < 0 || o.aux >= (int)birdd.size()) continue;
				BirdData &ob = birdd[o.aux];
				if (!ob.flying && fabsf(b.px - ob.px) < 48.0f && fabsf(b.py - ob.py) < 48.0f)
					decoBirdFly(ob, b.dir, decoRnd.nextFloat(0.25f));
			}
		}
	}
}
void decoFlutterBirdDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || e.aux < 0 || e.aux >= (int)birdd.size()) return; // depth -9999: in front of the player
	BirdData &b = birdd[e.aux];
	b.sp.scx = b.sx; b.sp.scy = b.sy;
	b.sp.render(b.px, b.py, cx, cy, birdTint[b.color]);
}

// ------------------------------------------------------------------ FloatingDebris / ForegroundDebris (Old Site)
// FloatingDebris: an 8x8 fragment of the scenery/debris sheet, bobbing on a random-phase 0.4Hz sine,
// pushed away when the player touches it and creeping back to its start. The image rotation is skipped
// (the port cannot rotate sprites). ForegroundDebris: the big dark rocks drawn over everything with a
// small parallax around the camera centre; every atlas frame of the chosen rock bobs on its own sine.
std::deque<FloatDebrisData> dbd;

void decoLoadFloatingDebris(Ent &e) {
	e.w = e.h = 12; e.collidable = false; // the PlayerCollider only pushes, it never blocks
	decoRndSeed();
	FloatDebrisData d;
	int nt = (dsub.debris >= 0) ? subs[dsub.debris].w / 8 : 8; if (nt < 1) nt = 1;
	d.tile = decoRnd.next(nt) * 8;                                  // Calc.Random.Next(sheet.Width / 8)
	static const int rot[11] = {-2, -1, 0, 0, 0, 0, 0, 0, 0, 1, 2}; // Choose(-2,-1,0,0,0,0,0,0,0,1,2)
	d.rotSpeed = (float)rot[decoRnd.next(11)] * 40.0f * (float)M_PI / 180.0f;
	d.sineOff = decoRnd.nextFloat(); // sine.Randomize()
	d.x = d.startX = (float)e.x; d.y = d.startY = (float)e.y;
	dbd.push_back(d);
	e.aux = (int)dbd.size() - 1;
}
void decoFloatingDebrisUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)dbd.size()) return;
	FloatDebrisData &d = dbd[e.aux];
	d.sineT += DT;
	// OnPlayer: a 12x12 hitbox pushes the debris away from the player (speed * 0.2)
	if (!player.dead && overlap((int)(d.x - 6.0f), (int)(d.y - 6.0f), (int)(d.x + 6.0f), (int)(d.y + 6.0f),
	                            player.left(), player.top(), player.right(), player.bottom())) {
		V2 pc = playerCenter();
		V2 v = safeNorm(v2(d.x - pc.x, d.y - pc.y), sqrtf(player.spdX * player.spdX + player.spdY * player.spdY) * 0.2f);
		if (v.x * v.x + v.y * v.y > d.px * d.px + d.py * d.py) { d.px = v.x; d.py = v.y; }
		d.accel = 1.0f;
	}
	if (d.px != 0.0f || d.py != 0.0f) {
		d.x += d.px * DT; d.y += d.py * DT;
		float len = sqrtf(d.px * d.px + d.py * d.py), m = 64.0f * d.accel * DT; // pushOut approaches 0 at 64/s
		if (len <= m) { d.px = d.py = 0; }
		else { d.px -= d.px / len * m; d.py -= d.py / len * m; }
	} else {
		d.accel = 1.0f;
		float dx = d.startX - d.x, dy = d.startY - d.y, len = sqrtf(dx * dx + dy * dy), m = 6.0f * DT;
		if (len <= m) { d.x = d.startX; d.y = d.startY; } // Position approaches start at 6/s
		else { d.x += dx / len * m; d.y += dy / len * m; }
	}
}
void decoFloatingDebrisDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || dsub.debris < 0 || e.aux < 0 || e.aux >= (int)dbd.size()) return; // depth -5: in front of the player
	const FloatDebrisData &d = dbd[e.aux];
	float bob = sinf((d.sineOff + d.sineT * 0.4f) * 6.2831853f) * 2.0f; // image.Y = sine.Value * 2
	drawSubRect(dsub.debris, d.tile, 0, 8, 8, d.x - cx - 4.0f, d.y - cy + bob - 4.0f);
}

std::deque<FgDebrisData> fgd;

void decoLoadForegroundDebris(Ent &e) {
	e.w = e.h = 0; e.collidable = false;
	decoRndSeed();
	int which = decoRnd.next(2); // Calc.Random.Choose("rock_a", "rock_b")
	const int *lst = which ? dsub.rockB : dsub.rockA;
	FgDebrisData d;
	for (int i = (which ? 1 : 2); i >= 0; i--) { // atlasSubtextures.Reverse(): rock_*02 first
		if (lst[i] < 0) continue;
		d.sub[d.n] = lst[i];
		d.sineOff[d.n] = decoRnd.nextFloat(); // each frame's SineWave(0.4).Randomize()
		d.n++;
	}
	d.parallax = 0.05f + decoRnd.nextFloat(0.08f);
	fgd.push_back(d);
	e.aux = (int)fgd.size() - 1;
}
void decoForegroundDebrisUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)fgd.size()) return;
	fgd[e.aux].sineT += DT;
}
void decoForegroundDebrisDraw(const Ent &e, float cx, float cy, bool front) {
	if (getenv("FGDBG")) fprintf(stderr, "fgdENTER f%d front=%d aux=%d fgdsz=%d n=%d\n", frameCounter, (int)front, e.aux, (int)fgd.size(), (e.aux >= 0 && e.aux < (int)fgd.size()) ? fgd[e.aux].n : -1);
	if (!front || e.aux < 0 || e.aux >= (int)fgd.size()) return; // depth -999900: drawn from game_render after the fg tiles/decals
	const FgDebrisData &d = fgd[e.aux];
	// Render(): val = Camera.Position + (160, 90) - start; Position -= val * parallax
	float valx = cx + 160.0f - (float)e.x, valy = cy + 90.0f - (float)e.y;
	float rx = (float)e.x - valx * d.parallax, ry = (float)e.y - valy * d.parallax;
	for (int i = 0; i < d.n; i++) {
		if (d.sub[i] < 0) continue;
		const Sub &u = subs[d.sub[i]];
		float bob = sinf((d.sineOff[i] + d.sineT * 0.4f) * 6.2831853f) * 2.0f;
		if (getenv("FGDBG")) fprintf(stderr, "fgdDRAW f%d i=%d sub=%d rect %d,%d %dx%d bob=%.2f at %.1f,%.1f screen %.1f,%.1f dc=%d\n",
		                              frameCounter, i, d.sub[i], u.x, u.y, u.w, u.h, bob, rx, ry + bob, rx - cx, ry + bob - cy, drawCalls);
		drawSub(d.sub[i], rx, ry + bob, u.w * 0.5f, u.h * 0.5f); // Image.CenterOrigin
	}
}

// ------------------------------------------------------------------ pool bookkeeping
void decoBeforeClear() {
	torchd.clear();
	hangd.clear();
	lanternd.clear();
	eyed.clear();
	beamd.clear();
	webd.clear();
	fld.clear();
	clfd.clear();
	wired.clear();
	wfd.clear();
	bwfd.clear();
	birdd.clear();
	dbd.clear();
	fgd.clear();
}
bool decoPre(const Ent &e) {
	// Decomp depths (verified against the oracle): EntityList sorts by actualDepth DESCENDING, so
	// entities with depth > 0 update BEFORE the player, depth < 0 AFTER (Player.Depth = 0).
	//   pre : torch 2000, lamp 5, hanginglamp 2000, lantern(resortLantern) 2000,
	//         cliffflag 8999, clothesline 8999, cliffside_flag 8999, templeEye bg 8990,
	//         wire below 2000, bigWaterfall bg 10010
	//   post: templeEye fg -10001, wire above -8500, bigWaterfall fg -49900,
	//         lightbeam -9998, cobweb -1, waterfall -9999, foregroundDebris -999900,
	//         floatingDebris -5, flutterbird -9999/-10001
	switch (e.type) {
	case E_TORCH: case E_LAMP: case E_HANGINGLAMP: case E_LANTERN:
	case E_CLIFFFLAG: case E_CLOTHESLINE: case E_CLIFFSIDEFLAG:
		return true;
	case E_TEMPLEEYE: return e.flag;   // flag = isBG
	case E_WIRE: return !e.up;         // up = above
	case E_BIGWATERFALL: return !e.up; // up = FG layer
	}
	return false;
}
void decoRoomLoaded() {
	// Awake-time scans (Added/Awake run for every entity after the whole room is loaded; Added for
	// all entities first, then Awake, both in map order - EntityList.UpdateLists)
	for (Ent &e : ents) {
		if (e.type == E_LANTERN && e.aux >= 0 && e.aux < (int)lanternd.size()) {
			LanternData &l = lanternd[e.aux];
			l.flip = solidAny(e.x + 4, e.y - 4, e.x + 12, e.y + 4); // CollideCheck<Solid>(Position + UnitX * 8)
		}
		else if (e.type == E_TEMPLEEYE) decoTempleEyeAdded(e);
		else if (e.type == E_COBWEB) decoCobwebAdded(e);
		else if (e.type == E_CLIFFSIDEFLAG) decoCliffsideFlagAdded(e);
	}
	for (Ent &e : ents) {
		if (e.type == E_TEMPLEEYE) decoTempleEyeAwake(e);
		else if (e.type == E_WATERFALL) decoWaterfallAwake(e); // WaterFall.Awake scans the fall height
	}
}

// ------------------------------------------------------------------ ReflectionHeartStatue (6-Reflection secret)
// ReflectionHeartStatue.cs: the statue (Depth 8999) with six code gems, four Torch entities (Depth 8999, nodes 0-3, hint image + torch sprite)
// and a DashListener. Each dash appends its direction (U/D + L/R) to the last six inputs; a torch whose code (the satellite code, flipped
// horizontally / vertically / both per torch) matches lights after 0.2 s. All four lit: ActivateRoutine (absorb orbs into a growing white
// heart, flash) and a HeartGem 52 px above the statue; a session with all four flags already set gets the HeartGem straight away.
// d.tiles: nodes 0-4 as int16 pairs (node 4 = the gems' centre).
std::deque<HeartStatueData> hsd;
static const char *HS_CODE[6] = {"U", "L", "DR", "UR", "L", "UL"};
static uint32_t hsCodeColor(const char *c) { // ForsakenCitySatellite.Colors
	if (!strcmp(c, "U")) return 0xF0F0F0FFu;
	if (!strcmp(c, "L")) return 0x9171F2FFu;
	if (!strcmp(c, "DR")) return 0x0A44E0FFu;
	if (!strcmp(c, "UR")) return 0xB32D00FFu;
	return 0xFFCD37FFu; // UL
}
static std::string hsFlip(const char *c, bool h, bool v) { // FlipCode
	std::string t = c;
	if (h) { if (t.find('L') != std::string::npos) std::replace(t.begin(), t.end(), 'L', 'R'); else std::replace(t.begin(), t.end(), 'R', 'L'); }
	if (v) { if (t.find('U') != std::string::npos) std::replace(t.begin(), t.end(), 'U', 'D'); else std::replace(t.begin(), t.end(), 'D', 'U'); }
	return t;
}
static bool hsTorchActivated(int t) { char fl[32]; snprintf(fl, sizeof fl, "heartTorch_%d", t); return sessFlags.count(fl) > 0; }
static void hsPlayLit(HeartStatueTorch &t) { t.shown = true; t.frame = (int)(prNext() % 6u); t.animT = 0.f; } // Play("lit") + SetAnimationFrame(Random.Next(6))
static void heartStatueSpawnGem(const Ent &e) { // new HeartGem(Position + (0, -52))
	Ent h{}; h.type = E_HEART; h.d.type = E_HEART; h.x = e.x; h.y = e.y - 52; h.w = h.h = 0; h.counter = 0; h.collidable = false;
	h.roomIdx = curRoom; h.entIdx = (int)ents.size();
	ents.push_back(h);
}
static HeartStatueData &hsOf(int i) { return hsd[(size_t)ents[(size_t)i].aux]; } // the coroutine re-reads it every resume (ents can reallocate)
static Coro hsActivateRoutine(int i) {
	co_await waitSeconds(0.533f);
	Audio::Play("event:/game/06_reflection/supersecret_heartappear");
	hsOf(i).dummyOn = true; hsOf(i).whiteScale = 0.f; hsOf(i).glow = 0.f;
	for (int k = 0; k < 20; k++) { // 20 AbsorbOrbs from (0, -20), one per frame, into the dummy
		const Ent &e = ents[(size_t)i];
		absorbOrbAdd(hsOf(i).orbs, (float)e.x, (float)e.y - 20.f, true, (float)e.x, (float)e.y - 52.f);
		co_await waitFrame();
	}
	co_await waitSeconds(0.8f);
	for (float p = 0.f; p < 1.f; p += DT / 0.6f) { hsOf(i).whiteScale = p; hsOf(i).glow = p; levelShake(); co_await waitFrame(); }
	hsOf(i).orbs.clear(); csFlash(0xFFFFFFFFu); hsOf(i).dummyOn = false; // absorbs removed; Level.Flash(White); the dummy goes
	heartStatueSpawnGem(ents[(size_t)i]);
}
static void hsCheckIfAllActivated(int i, bool skipRoutine) {
	HeartStatueData &d = hsOf(i);
	if (!d.enabled) return;
	for (int t = 0; t < 4; t++) if (!hsTorchActivated(t)) return;
	d.enabled = false; // Activate
	if (skipRoutine) heartStatueSpawnGem(ents[(size_t)i]); else d.activate.start(hsActivateRoutine(i));
}
void decoLoadHeartStatue(Ent &e) { // Added
	e.w = e.h = 0; e.collidable = false;
	HeartStatueData d;
	for (int t = 0; t < 4; t++) if (hsTorchActivated(t)) hsPlayLit(d.torch[t]); // Torch.Added: Activated -> PlayLit
	d.enabled = !sess.heart;
	bool all = true; for (int t = 0; t < 4; t++) if (!hsTorchActivated(t)) all = false;
	if (d.enabled && all) { d.enabled = false; heartStatueSpawnGem(e); } // CheckIfAllActivated(skipActivateRoutine: true) (e is not in ents yet: no index)
	hsd.push_back(std::move(d));
	e.aux = (int)hsd.size() - 1;
}
void heartStatueOnDash() { // DashListener.OnDash(dir)
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_HEARTSTATUE || ents[i].removed || ents[i].aux < 0) continue;
		HeartStatueData &d = hsd[(size_t)ents[i].aux];
		if (!d.enabled) continue;
		int dx = player.dashDirX < 0 ? -1 : player.dashDirX > 0 ? 1 : 0, dy = player.dashDirY < 0 ? -1 : player.dashDirY > 0 ? 1 : 0;
		std::string text = dy < 0 ? "U" : dy > 0 ? "D" : "";
		text += dx < 0 ? "L" : dx > 0 ? "R" : "";
		static const int DIRS[3][3] = {{2, 3, 4}, {1, 0, 5}, {8, 7, 6}}; // dash_direction: 1 L, 2 UL, 3 U, 4 UR, 5 R, 6 DR, 7 D, 8 DL
		Audio::Play("event:/game/06_reflection/supersecret_dashflavour", (float)player.x, (float)player.y, "dash_direction", (float)DIRS[dy + 1][dx + 1]);
		d.inputs.push_back(text);
		if (d.inputs.size() > 6) d.inputs.erase(d.inputs.begin());
		for (int t = 0; t < 4; t++) { // torch t's code: Code, FlipCode(h), FlipCode(v), FlipCode(h, v)
			if (hsTorchActivated(t) || d.inputs.size() < 6) continue;
			bool ok = true;
			for (int j = 0; j < 6 && ok; j++) ok = d.inputs[(size_t)j] == hsFlip(HS_CODE[j], t == 1 || t == 3, t == 2 || t == 3);
			if (ok) { char fl[32]; snprintf(fl, sizeof fl, "heartTorch_%d", t); sessFlags.insert(fl); d.torch[t].alarm = 0.2f; } // Torch.Activate: SetFlag + Alarm(0.2)
		}
		hsCheckIfAllActivated((int)i, false);
	}
}
void decoHeartStatueUpdate(int i) {
	Ent &e = ents[(size_t)i];
	if (e.aux < 0 || e.aux >= (int)hsd.size()) return;
	HeartStatueData &d = hsd[(size_t)e.aux];
	for (int t = 0; t < 4; t++) { // Torch.Update: the Alarm, then the "lit" loop (frames 1-6, 0.08 s)
		HeartStatueTorch &tr = d.torch[t];
		if (tr.alarm > 0.f) {
			tr.alarm -= DT;
			if (tr.alarm <= 0.f) { tr.alarm = -1.f; Audio::Play(("event:/game/06_reflection/supersecret_torch_" + std::to_string(t + 1)).c_str()); hsPlayLit(tr); }
		}
		if (tr.shown) { tr.animT += DT; while (tr.animT >= 0.08f) { tr.animT -= 0.08f; tr.frame = (tr.frame + 1) % 6; } }
	}
	if (d.activate.active) d.activate.update();
	absorbOrbsUpdate(hsOf(i).orbs);
}
void decoHeartStatueDraw(const Ent &e, float cx, float cy, bool front) {
	if (e.aux < 0 || e.aux >= (int)hsd.size()) return;
	const HeartStatueData &d = hsd[(size_t)e.aux];
	if (front) { absorbOrbsRender(d.orbs, cx, cy, "collectables/heartGem/orb"); return; } // AbsorbOrbs (Depth -2000000)
	auto node = [&](int k, float &nx, float &ny) { nx = (float)(int16_t)e.d.tiles[(size_t)k * 2]; ny = (float)(int16_t)e.d.tiles[(size_t)k * 2 + 1]; };
	for (int t = 0; t < 4 && (size_t)t * 2 + 1 < e.d.tiles.size(); t++) { // Torch (Depth 8999)
		float tx, ty; node(t, tx, ty);
		float px = floorf(tx - cx), py = floorf(ty - cy);
		if (dsub.rhHint[t] >= 0) drawSub(dsub.rhHint[t], px, py + 28.f, subs[dsub.rhHint[t]].w / 2.f, subs[dsub.rhHint[t]].h / 2.f);
		int fr = d.torch[t].shown ? 1 + d.torch[t].frame : 0;
		if (dsub.rhTorch[fr] >= 0) drawSub(dsub.rhTorch[fr], px, py, 32.f, 64.f);
		if (d.torch[t].shown) { lightingAdd(tx, ty, 0x20B2AAFFu, 1.f, 24.f, 48.f); bloomAdd(tx, ty, 0.6f, 16.f); } // VertexLight(LightSeaGreen, 1, 24, 48), BloomPoint(0.6, 16)
	}
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	if (dsub.rhStatue >= 0) drawSub(dsub.rhStatue, x, y, subs[dsub.rhStatue].w / 2.f, (float)subs[dsub.rhStatue].h - 1.f); // JustifyOrigin(0.5, 1); Origin.Y -= 1
	if (dsub.rhGem >= 0 && e.d.tiles.size() >= 10) {
		float gx, gy; node(4, gx, gy);
		for (int j = 0; j < 6; j++) {
			float px = gx + ((float)j - 2.5f) * 24.f;
			drawSub(dsub.rhGem, floorf(px - cx), floorf(gy - cy), subs[dsub.rhGem].w / 2.f, subs[dsub.rhGem].h / 2.f, 1, 1, hsCodeColor(HS_CODE[j]));
			bloomAdd(px, gy, 0.3f, 12.f); // BloomPoint(image.Position, 0.3, 12)
		}
	}
	if (d.dummyOn) { // the dummy (Depth 1): white00 at Scale p, BloomPoint(p, 16)
		static int white = -2; if (white == -2) white = findSub("collectables/heartGem/white00");
		float wx = (float)e.x, wy = (float)e.y - 52.f;
		if (white >= 0 && d.whiteScale > 0.f) drawSub(white, floorf(wx - cx), floorf(wy - cy), subs[(size_t)white].w / 2.f, subs[(size_t)white].h / 2.f, d.whiteScale, d.whiteScale);
		bloomAdd(wx, wy, d.glow, 16.f);
	}
}
