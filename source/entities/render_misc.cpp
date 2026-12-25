// entities/render_misc.cpp - the Render halves of entities whose logic was ported without any draw code (audit 2026-10-30, batch 1). Included from objects.cpp right before drawNewEntity.
// Every function translates the decompiled Render/Added/Update presentation code of its class; deviations are noted where they exist.
#include "game_internal.h"

  // spinners.cpp (included after objects.cpp)

// ---- Water (Depth -9999) + Water.Surface (Water.cs): the body fill rect, a top surface (and a bottom one with hasBottom = d.flags & 1) built from 4 px mesh strips with ripples / rays / the player's tension.
// Not ported: RenderDisplacement (the water refraction pass) and the WaterInteraction ripples of non-player entities (Theo, glider, jellyfish ...).
float wcm(float v, float lo, float hi, float a, float b) { float t = fminf(fmaxf((v - lo) / (hi - lo), 0.f), 1.f); return a + (b - a) * t; } // Calc.ClampedMap

// Per-entity presentation state (Sprites / LavaRects that the logic side never needed). Keyed by the index into ents, validated against the entity's identity
// (type / room / entIdx), so a reloaded room starts fresh. Sprites advance once per game frame (the first draw of that frame), like a Component.Update.
std::deque<AdState> adStates; static std::vector<int> adIndex; // adIndex[ents index] = index into adStates, -1 none (a flat table, not a std::map: adGet runs for every drawn entity every frame)
void adClear() { adStates.clear(); adIndex.clear(); }
AdState &adGet(const Ent &e, bool *fresh) {
	int key = (int)(&e - &ents[0]);
	if ((size_t)key >= adIndex.size()) adIndex.resize((size_t)key + 64, -1);
	if (adIndex[(size_t)key] >= 0) { AdState &a = adStates[(size_t)adIndex[(size_t)key]]; if (a.type == e.type && a.room == e.roomIdx && a.idx == e.entIdx) { if (fresh) *fresh = false; return a; } }
	adStates.emplace_back(); AdState &a = adStates.back(); a.type = e.type; a.room = e.roomIdx; a.idx = e.entIdx; adIndex[(size_t)key] = (int)adStates.size() - 1;
	if (fresh) *fresh = true;
	return a;
}
bool adTick(AdState &a) { if (a.lastFrame == frameCounter) return false; a.lastFrame = frameCounter; return freezeTimer <= 0.f; } // true once per unfrozen frame
Sprite adMake(const char *id, const char *anim) { Sprite s; s.create(id); if (anim && *anim) s.play(anim); return s; }
void adSprOutline(Sprite &s, float ex, float ey, float cx, float cy) { // Sprite.DrawOutline(Color.Black, 1): eight black copies around the sprite
	int sub = s.curSub(); if (sub < 0 || !s.data) return;
	const Sub &u = subs[(size_t)sub];
	float ox = s.data->hasOrigin ? s.data->ox : u.w * s.data->jx, oy = s.data->hasOrigin ? s.data->oy : u.h * s.data->jy;
	float bx = floorf(ex + s.px - cx), by = floorf(ey + s.py - cy);
	for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (i || j) drawSub(sub, bx + (float)i, by + (float)j, ox, oy, s.scx, s.scy, 0x000000FFu);
}

// ---- TriggerSpikes.Render / RenderSpikes (Depth -50). Edge colours: DustStyles.Get(scene).EdgeColors lerped 0.4 towards DarkSlateBlue (the DustEdge pass: spinners.cpp dustEdgesRender)
static int tsTentacleCount(bool v) { static int cv = -1, ch = -1; int &c = v ? cv : ch; if (c < 0) { c = 0; char b[64]; for (;;) { snprintf(b, sizeof b, "danger/triggertentacle/wiggle_%c%02d", v ? 'v' : 'h', c); if (findSub(b) < 0) break; c++; } } return c; }
// the wiggle_v / wiggle_h frame ids, resolved once per atlas (trigSpikesDraw ran snprintf + findSub for every spike, twice a frame)
static int tsTentSub(bool v, int f) {
	static int tab[2][32]; static size_t stamp = 0;
	if (f < 0 || f >= 32) { char b[64]; snprintf(b, sizeof b, "danger/triggertentacle/wiggle_%c%02d", v ? 'v' : 'h', f); return findSub(b); }
	if (stamp != atlasSubCount + 1 && atlasSubCount) {
		for (int o = 0; o < 2; o++) for (int k = 0; k < 32; k++) { char b[64]; snprintf(b, sizeof b, "danger/triggertentacle/wiggle_%c%02d", o == 0 ? 'v' : 'h', k); tab[o][k] = findSub(b); }
		stamp = atlasSubCount + 1;
	}
	return stamp == atlasSubCount + 1 ? tab[v ? 0 : 1][f] : -1;
}
static uint32_t tsColor(int idx) {
	static const float s3[3][3] = {{0xf2 / 255.f, 0x5a / 255.f, 0x10 / 255.f}, {1.f, 0.f, 0.f}, {0xf2 / 255.f, 0x10 / 255.f, 0x67 / 255.f}}; // DustStyles 3
	static const float s5[3][3] = {{0x24 / 255.f, 0x5e / 255.f, 0xbb / 255.f}, {0x17 / 255.f, 0xa0 / 255.f, 1.f}, {0x17 / 255.f, 0xa0 / 255.f, 1.f}}; // DustStyles 5
	const float (*s)[3] = spArea() == 5 ? s5 : s3; const float dsb[3] = {72 / 255.f, 61 / 255.f, 139 / 255.f}; // Color.DarkSlateBlue
	float c[3]; for (int k = 0; k < 3; k++) c[k] = s[idx % 3][k] + (dsb[k] - s[idx % 3][k]) * 0.4f;
	return ((uint32_t)(c[0] * 255.f + 0.5f) << 24) | ((uint32_t)(c[1] * 255.f + 0.5f) << 16) | ((uint32_t)(c[2] * 255.f + 0.5f) << 8) | 0xFFu;
}
void trigSpikesDraw(const Ent &e, float cx, float cy) {
	TSData &d = tsd[(size_t)e.aux];
	float ax = d.dir < 2 ? 1.f : 0.f, ay = d.dir < 2 ? 0.f : 1.f; // val = (|outwards.Y|, |outwards.X|)
	float outx = d.dir == 2 ? -1.f : d.dir == 3 ? 1.f : 0.f, outy = d.dir == 0 ? -1.f : d.dir == 1 ? 1.f : 0.f;
	int count = tsTentacleCount(d.dir < 2); int nd = 3;
	float scx = d.dir == 2 ? -1.f : 1.f, scy = (d.dir != 2 && d.dir == 0) ? -1.f : 1.f;
	float jx = d.dir < 2 ? 0.5f : 0.f, jy = d.dir < 2 ? 0.f : 0.5f;
	plat_tint_mode(true);
	for (size_t i = 0; i < d.sp.size(); i++) {
		TSpike &s = d.sp[i];
		if (s.trig || count <= 0) continue;
		int sub = tsTentSub(d.dir < 2, (int)fmodf(s.tFrame, (float)count)); if (sub < 0) continue;
		const Sub &u = subs[(size_t)sub];
		float px = (float)e.x + ax * (float)(2 + (int)i * 4), py = (float)e.y + ay * (float)(2 + (int)i * 4);
		drawSub(sub, floorf(px + ax - cx), floorf(py + ay - cy), u.w * jx, u.h * jy, scx, scy, 0x000000FFu);
		drawSub(sub, floorf(px - cx), floorf(py - cy), u.w * jx, u.h * jy, scx, scy, tsColor(s.color));
	}
	trigSpikesRenderDust(e, cx, cy);
	plat_tint_mode(false);
}
bool trigSpikesHasDust(const Ent &e) { // a TriggerSpikes with its DustEdge (the dust kind: every TriggerSpikes of the port)
	return (e.type == E_TRIGSPIKEU || e.type == E_TRIGSPIKED || e.type == E_TRIGSPIKEL || e.type == E_TRIGSPIKER) && e.aux >= 0 && e.aux < (int)tsd.size();
}
void trigSpikesRenderDust(const Ent &e, float cx, float cy) { // RenderSpikes: the dust bunnies pushing out of the wall (also the DustEdge)
	TSData &d = tsd[(size_t)e.aux];
	float ax = d.dir < 2 ? 1.f : 0.f, ay = d.dir < 2 ? 0.f : 1.f;
	float outx = d.dir == 2 ? -1.f : d.dir == 3 ? 1.f : 0.f, outy = d.dir == 0 ? -1.f : d.dir == 1 ? 1.f : 0.f;
	const int nd = 3;
	for (size_t i = 0; i < d.sp.size(); i++) {
		TSpike &s = d.sp[i];
		if (!s.trig) continue;
		int sub = s.texIdx >= 0 ? dustBaseSub(s.texIdx % nd) : -1; if (sub < 0) continue;
		const Sub &u = subs[(size_t)sub];
		float px = (float)e.x + outx * (-4.f + s.lerp * (float)s.dustOut) + ax * (float)(2 + (int)i * 4), py = (float)e.y + outy * (-4.f + s.lerp * (float)s.dustOut) + ay * (float)(2 + (int)i * 4);
		drawSubRot(sub, floorf(px - cx), floorf(py - cy), u.w * 0.5f, u.h * 0.5f, 0.5f * s.lerp, 0.5f * s.lerp, s.rot, 0xFFFFFFFFu);
	}
}

// ---- Snowball.Render (Depth -12500): sprite "snowball" with a black outline; fx/fy = Position, collidable false = broken (the "break" animation holds its last frame)
void snowballDraw(const Ent &e, float cx, float cy) {
	if (!e.visible || e.removed) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("snowball", "spin"));
	Sprite &s = a.spr[0];
	if (adTick(a)) { s.play(e.collidable ? "spin" : "break"); s.update(); }
	adSprOutline(s, e.fx, e.fy, cx, cy); s.render(e.fx, e.fy, cx, cy);
}

// ---- AngryOshiro.Render (Depth -12500): the boss sprite plus the lightning flash (counter: 0 chase, 1 charge up, 2 attack, 4 waiting, 5 hurt; fx = X, fy = Y, cx = cameraXOffset)
void oshiroDraw(const Ent &e, float cx, float cy) {
	if (e.removed) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("oshiro_boss", "idle")); a.spr.push_back(adMake("oshiro_boss_lightning", "once")); a.mark = -1; a.flagA = true; a.flagB = false; } // flagA: doRespawnAnim (Visible = false until cameraXOffset >= 0), flagB: lightningVisible
	Sprite &s = a.spr[0], &lt = a.spr[1];
	if (adTick(a)) {
		int st = e.counter;
		if (st != a.mark) { // StateMachine begin callbacks
			if (st == 0) s.play("idle", true); // ChaseBegin
			if (st == 5) s.play("hurt", true); // HurtBegin
			if (st == 1) { a.flagB = true; lt.play("once", true); lt.finished = false; } // ChargeUpCoroutine: lightning.Play("once", restart: true)
			if (st == 2 || st == 5) { /* AttackUpdate / HurtUpdate set doRespawnAnim when they wrap around, below */ }
			a.mark = st;
		}
		if (st == 0 && e.cx <= -48.f + 0.001f && e.fx < floorf(camX) - 40) a.flagA = true;           // doRespawnAnim = true; Visible = false
		if (st == 0 && a.flagA && e.cx >= 0.f) { a.flagA = false; s.play("respawn", true); }          // ChaseUpdate: Sprite.Play("respawn")
		if (st == 0 && !a.flagA && e.co.pc >= 2 && s.currentId != "charge" && s.currentId != "respawn") s.play("charge"); // ChaseCoroutine: Sprite.Play("charge") before the 0.7 s wait
		if (st == 0 && e.co.pc < 2 && s.currentId == "charge") s.play("idle");
		s.update();
		if (a.flagB) { lt.update(); if (lt.finished) a.flagB = false; } // OnFinish: lightningVisible = false
		if (st == 1 && sceneOnInterval(0.05f)) { s.px = prRange(-1.f, 1.f) < 0 ? (float)(int)prRange(-1.f, 1.f) : (float)(int)prRange(-1.f, 1.f); s.py = (float)(int)prRange(-1.f, 1.f); } // ChargeUpUpdate: Sprite.Position = Random.ShakeVector()
		if (st != 1) { s.px = s.py = 0; }
	}
	bool visible = !a.flagA && e.fx > (float)map.rooms[curRoom].left() - 14.f;
	if (a.flagB) { lt.render(floorf(camX) - 2.f, e.fy - 10.f + 16.f, cx, cy); } // lightning.RenderPosition = (Camera.Left - 2, Top + 16), Top = Y + 4 - 14
	if (visible) { s.render(e.fx, e.fy, cx, cy); lightingAdd(e.fx, e.fy, 0xFFFFFFFFu, 1.f, 32.f, 64.f); } // VertexLight(White, 1, 32, 64), shown with the entity
}

// AngryOshiro attack trail: TrailManager.Add(this, Color.Red * 0.6f (premultiplied 99000099), 0.5): Position, the boss sprite frame (Scale 1), depth -12500 + 1
void oshiroTrail(int i) {
	const Ent &e = ents[(size_t)i];
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("oshiro_boss", "idle")); a.spr.push_back(adMake("oshiro_boss_lightning", "once")); a.mark = -1; a.flagA = true; a.flagB = false; }
	trailAddSprite(a.spr[0], e.fx, e.fy, a.spr[0].scx, a.spr[0].scy, 0x99000099u, -12500 + 1, 0.5f);
}

static int entGateSprite(const Ent &e) { std::string s = entString(e.d); for (char &c : s) c = (char)tolower((unsigned char)c); return s == "mirror" ? 1 : s == "theo" ? 2 : 0; } // TempleGate "sprite" attribute (default / mirror / theo)
// ---- TempleGate.Render (Depth -9000): black cap rect + the bottom `drawHeight` rows of the sprite frame (pct = drawHeight, at = shaker time left, flag = open)
void templeGateDraw(const Ent &e, float cx, float cy) {
	bool fresh; AdState &a = adGet(e, &fresh);
	static const char *ids[3] = {"templegate_default", "templegate_mirror", "templegate_theo"};
	if (fresh) { int k = e.d.flags; (void)k; a.spr.push_back(adMake(ids[entGateSprite(e)], "idle")); a.mark = e.flag ? 1 : 0; a.mark2 = e.counter; }
	Sprite &s = a.spr[0];
	if (adTick(a)) {
		if (e.counter == 1 && a.mark2 != 1) s.play("open"); // SwitchOpen
		if (e.d.flags == 4 && e.co.pc >= 2 && a.mark2 < 100) { s.play("open"); a.mark2 = 100; } // CheckTouchSwitches: Play("open") once the switches are down
		if (e.counter != 1 && a.mark2 < 100) a.mark2 = e.counter;
		if ((e.flag ? 1 : 0) != a.mark) { s.play(e.flag ? "open" : "hit", true); a.mark = e.flag ? 1 : 0; } // Open() / Close()
		s.update();
	}
	int sub = s.curSub(); if (sub < 0) return;
	float shake = 0.f; if (e.at > 0.f) { int r = (int)(e.at / 0.04f) * 7 + (int)(e.x) * 13; r = ((r % 3) + 3) % 3; shake = (float)(r - 1); } // Shaker.Value.X sign (ShakeVector in -1..1)
	float x = floorf(e.x - cx), y = floorf(e.y - cy);
	rect(x - 2, y - 8, 14, 10, 0x000000FF);
	const Sub &u = subs[(size_t)sub]; int dh = (int)e.pct;
	spPart(sub, 0, u.h - dh, u.w, dh, x + shake, y, 0);
}

// ---- WallBooster (Depth 1999): one sprite per 8 px of height (flag = ice mode); left-facing: d.flags & 1; the right-facing sprites are flipped at Position + 4
void wallBoosterDraw(const Ent &e, float cx, float cy) {
	bool left = e.d.flags & 1; int h = e.h;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) {
		for (int i = 0; i < h; i += 8) {
			Sprite s = adMake(i == 0 ? "wallBoosterTop" : (!(i + 16 > h) ? "wallBoosterMid" : "wallBoosterBottom"), "hot");
			if (!left) { s.scx = -1.f; s.px = 4.f; } else s.px = 0.f;
			s.py = (float)i; a.spr.push_back(s);
		}
		a.mark = -1;
	}
	bool ice = e.flag;
	if (a.mark != (ice ? 1 : 0)) { for (Sprite &s : a.spr) s.play(ice ? "ice" : "hot", true); a.mark = ice ? 1 : 0; }
	if (adTick(a)) for (Sprite &s : a.spr) s.update();
	float px = (float)(left ? e.x : e.x - 6), py = (float)e.y;
	for (Sprite &s : a.spr) s.render(px, py, cx, cy);
}

// ---- CoreModeToggle (Depth 2000): "coreFlipSwitch" at Position (the hitbox centre); flag = ice mode
void coreToggleDraw(const Ent &e, float cx, float cy) {
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("coreFlipSwitch", "hotLoop"));
	Sprite &s = a.spr[0]; bool ice = e.flag, usable = coreToggleUsable(e);
	int m = (ice ? 2 : 0) | (usable ? 1 : 0);
	if (a.mark != m) {
		if (fresh || a.mark < 0) s.play(usable ? (ice ? "iceLoop" : "hotLoop") : (ice ? "iceOffLoop" : "hotOffLoop"), true); // Added: SetSprite(animate: false)
		else s.play(usable ? (ice ? "ice" : "hot") : (ice ? "iceOff" : "hotOff"), true);                                     // OnChangeMode: SetSprite(animate: true)
		a.mark = m;
	}
	if (adTick(a)) s.update();
	s.render((float)e.x + 8.f, (float)e.y + 12.f, cx, cy);
}

// ---- ClutterSwitch (colorSwitch; Solid 32x16): sprite "clutterSwitch" at (16, 16) (+2 when pressed), squashing in X while the player stands on it, plus the colour icon until it is pressed
void clutterSwitchDraw(const Ent &e, float cx, float cy) {
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("clutterSwitch", e.flag ? "active" : "idle")); a.mark = e.flag ? 1 : 0; a.f0 = 1.f; }
	Sprite &s = a.spr[0];
	if (a.mark != (e.flag ? 1 : 0)) { s.play("break", true); a.mark = e.flag ? 1 : 0; } // OnDashed: Play("break") -> active
	if (adTick(a)) {
		float tgt = playerOnTop(e) ? 1.2f : 1.f; s.scx = approach(s.scx, tgt, 0.8f * DT); s.update();
	}
	s.px = 16.f; s.py = 16.f + (e.flag ? 2.f : 0.f);
	s.render((float)e.x, (float)e.y, cx, cy);
	if (e.visible) lightingAdd((float)e.x + 16.f, (float)e.y - 1.f, 0x00FFFFFFu, 1.f, e.flag ? 24.f : 32.f, e.flag ? 48.f : 64.f); // VertexLight((CenterX - X, -1), Aqua, 1, 32, 64); 24/48 once pressed
	if (!e.flag) {
		static const char *icons[4] = {"red", "green", "yellow", "lightning"};
		static int iconIds[4] = {-2, -2, -2, -2}; const int ic = e.d.flags < 4 ? e.d.flags : 3;
		if (iconIds[ic] == -2) { char b[64]; snprintf(b, sizeof b, "objects/resortclutter/icon_%s", icons[ic]); iconIds[ic] = findSub(b); }
		const int sub = iconIds[ic];
		if (sub >= 0) drawSub(sub, floorf(e.x + 16.f - cx), floorf(e.y + 8.f - cy), subs[(size_t)sub].w * 0.5f, subs[(size_t)sub].h * 0.5f);
	}
}

// ---- IceBlock / FireBarrier (Depth -8500): a LavaRect (sandwich.cpp) while collidable. IceBlock: step 2, frozen (UpdateMultiplier 0), Spikey 3; FireBarrier: step 4, Hot colours
void lavaBlockDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || !e.collidable) return;
	bool ice = e.type == E_ICEBLOCK;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) {
		a.lava.emplace_back(); LavaRectC &l = a.lava[0]; l.resize((float)e.w, (float)e.h, ice ? 2 : 4);
		static const float ic[3][3] = {{0xa6 / 255.f, 1.f, 0xf4 / 255.f}, {0x6c / 255.f, 0xd6 / 255.f, 0xeb / 255.f}, {0x4c / 255.f, 0xa8 / 255.f, 0xd6 / 255.f}}; // a6fff4 / 6cd6eb / 4ca8d6
		for (int k = 0; k < 3; k++) { l.surf[k] = ice ? ic[0][k] : RL_HOT[0][k]; l.edge[k] = ice ? ic[1][k] : RL_HOT[1][k]; l.center[k] = ice ? ic[2][k] : RL_HOT[2][k]; }
		if (ice) { l.updateMult = 0.f; l.smallWave = 1.f; l.bigWave = 1.f; l.curveAmp = 1.f; l.spikey = 3.f; } else { l.smallWave = 2.f; l.bigWave = 1.f; l.curveAmp = 1.f; }
	}
	if (adTick(a)) a.lava[0].update(4);
	lrRender(a.lava[0], (float)e.x, (float)e.y, cx, cy);
}

// ---- FireBall.Render (default depth): the "fireball" sprite with a black outline while not broken (up = !broken, flag = iceMode); a kill wiggles the sprite along the hit direction (hitWiggler)
void fireBallDraw(const Ent &e, float cx, float cy) {
	bool fresh; AdState &a = adGet(e, &fresh);
	auto randomize = [](Sprite &s) { if (s.cur && !s.cur->frames.empty()) { s.frame = (int)(prFloat() * (float)s.cur->frames.size()); s.shown = s.cur->frames[(size_t)s.frame]; } }; // Play(..., randomizeFrame: true)
	if (fresh) { a.spr.push_back(adMake("fireball", e.flag ? "ice" : "hot")); randomize(a.spr[0]); a.mark = e.flag ? 1 : 0; a.mark2 = e.up ? 1 : 0; }
	Sprite &s = a.spr[0];
	if (a.mark2 == 1 && !e.up) { s.play("shatter"); a.mark2 = 0; a.mark = e.flag ? 1 : 0; }                              // OnBounce: Play("shatter")
	else if (a.mark2 == 0 && e.up) { s.play(e.flag ? "ice" : "hot"); randomize(s); a.mark2 = 1; a.mark = e.flag ? 1 : 0; }  // the ball regrows at the end of the path
	else if (e.up && a.mark != (e.flag ? 1 : 0)) { s.play(e.flag ? "ice" : "hot"); randomize(s); a.mark = e.flag ? 1 : 0; } // OnChangeMode
	if (adTick(a)) s.update();
	const FireData &fd = fbd[(size_t)e.aux];
	const float wx = e.fx + fd.hitX * fd.hitWiggler.Value * 8.f, wy = e.fy + fd.hitY * fd.hitWiggler.Value * 8.f; // sprite.Position
	if (e.up) adSprOutline(s, wx, wy, cx, cy);
	s.render(wx, wy, cx, cy);
}

// ---- RisingLava: a LavaRect (400x200, OnlyTop, SmallWaveAmplitude 2) at Position + (-40, 0), colours lerped Hot -> Cold by `lerp` (Depth -1000000: called from game_render next to sandwichRender)
void risingLavaRender(float cx, float cy) {
	for (Ent &e : ents) {
		if (e.type != E_RISINGLAVA || e.removed) continue;
		bool fresh; AdState &a = adGet(e, &fresh);
		if (fresh) { a.lava.emplace_back(); LavaRectC &l = a.lava[0]; l.resize(400.f, 200.f, 4); l.px = -40.f; l.py = 0.f; l.onlyMode = 1; l.smallWave = 2.f; a.f0 = e.flag ? 1.f : 0.f; }
		LavaRectC &l = a.lava[0];
		if (adTick(a)) {
			l.update(4);
			a.f0 = approach(a.f0, e.flag ? 1.f : 0.f, DT * 4.f); // lerp = Approach(lerp, iceMode, dt * 4)
			for (int k = 0; k < 3; k++) { l.surf[k] = RL_HOT[0][k] + (RL_COLD[0][k] - RL_HOT[0][k]) * a.f0; l.edge[k] = RL_HOT[1][k] + (RL_COLD[1][k] - RL_HOT[1][k]) * a.f0; l.center[k] = RL_HOT[2][k] + (RL_COLD[2][k] - RL_HOT[2][k]) * a.f0; }
			l.spikey = a.f0 * 5.f; l.updateMult = (1.f - a.f0) * 2.f; l.fade = e.flag ? 128.f : 32.f;
		}
		lrRender(l, e.fx, e.fy, cx, cy);
	}
}

// ---- SwapBlock (Depth -9999) + its PathRenderer (Depth 8999). fx = lerp, counter = target, speed, len = maxForwardSpeed, up = Swapping, d.flags & 1 = Moon theme
static void adNineSlice(const char *tex, float x, float y, float w, float h, float alpha) { // SwapBlock.DrawBlockStyle's 3x3 slices (8x8 each) of one texture
	int s = findSub(tex); if (s < 0) return;
	int nx = (int)(w / 8.f), ny = (int)(h / 8.f);
	plat_alpha = alpha;
	spPart(s, 0, 0, 8, 8, x, y, 0); spPart(s, 16, 0, 8, 8, x + w - 8.f, y, 0); spPart(s, 0, 16, 8, 8, x, y + h - 8.f, 0); spPart(s, 16, 16, 8, 8, x + w - 8.f, y + h - 8.f, 0);
	for (int i = 1; i < nx - 1; i++) { spPart(s, 8, 0, 8, 8, x + (float)(i * 8), y, 0); spPart(s, 8, 16, 8, 8, x + (float)(i * 8), y + h - 8.f, 0); }
	for (int j = 1; j < ny - 1; j++) { spPart(s, 0, 8, 8, 8, x, y + (float)(j * 8), 0); spPart(s, 16, 8, 8, 8, x + w - 8.f, y + (float)(j * 8), 0); }
	for (int i = 1; i < nx - 1; i++) for (int j = 1; j < ny - 1; j++) spPart(s, 8, 8, 8, 8, x + (float)(i * 8), y + (float)(j * 8), 0);
	plat_alpha = 1.f;
}
static void swapBlockStyle(const Ent &e, float x, float y, float cx, float cy, const char *tex, Sprite *mid, float alpha) {
	float w = (float)e.w, h = (float)e.h;
	adNineSlice(tex, x - cx, y - cy, w, h, alpha);
	if (mid) mid->render(x + w / 2.f, y + h / 2.f, cx, cy, 0, alpha);
}
void swapBlockDraw(const Ent &e, float cx, float cy, bool front) {
	bool moon = e.d.flags & 1;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) {
		a.spr.push_back(adMake(moon ? "swapBlockLightMoon" : "swapBlockLight", "idle")); a.spr.push_back(adMake(moon ? "swapBlockLightRedMoon" : "swapBlockLightRed", "idle"));
		a.f0 = 1.f; a.f1 = prFloat(); // redAlpha, PathRenderer.timer
	}
	if (adTick(a)) {
		a.f0 = approach(a.f0, e.counter != 1 ? 1.f : 0.f, DT * 32.f);
		a.f1 += DT * 4.f;
		if (e.counter == 0 && e.fx == 0.f) for (Sprite &s : a.spr) { s.frame = 0; s.timer = 0; if (s.cur && !s.cur->frames.empty()) s.shown = s.cur->frames[0]; } // SetAnimationFrame(0)
		for (Sprite &s : a.spr) s.update();
	}
	const char *green = moon ? "objects/swapblock/moon/block" : "objects/swapblock/block", *red = moon ? "objects/swapblock/moon/blockRed" : "objects/swapblock/blockRed", *target = moon ? "objects/swapblock/moon/target" : "objects/swapblock/target";
	if (!front) { // PathRenderer (Depth 8999)
		int l = std::min(e.d.x, e.d.nx), t = std::min(e.d.y, e.d.ny), r = std::max(e.d.x + e.w, e.d.nx + e.w), b = std::max(e.d.y + e.h, e.d.ny + e.h);
		if (!moon) {
			int ps = findSub(e.d.x == e.d.nx ? "objects/swapblock/pathV" : "objects/swapblock/pathH");
			if (ps >= 0) {
				int pw = subs[(size_t)ps].w, ph = subs[(size_t)ps].h;
				for (int i = l; i < r; i += pw) for (int j = t; j < b; j += ph) spPart(ps, 0, 0, std::min(pw, r - i), std::min(ph, b - j), (float)i - cx, (float)j - cy, 0);
			}
		}
		float al = 0.5f * (0.5f + (sinf(a.f1) + 1.f) * 0.25f);
		adNineSlice(target, (float)l - cx, (float)t - cy, (float)(r - l), (float)(b - t), al);
		return;
	}
	float x = (float)e.x, y = (float)e.y;
	if (e.fx != (float)e.counter && e.speed > 0.f) { // the motion trail
		float dx = (float)(e.d.nx - e.d.x), dy = (float)(e.d.ny - e.d.y), dl = sqrtf(dx * dx + dy * dy); if (dl > 0.f) { dx /= dl; dy /= dl; }
		if (e.counter == 1) { dx = -dx; dy = -dy; }
		float num2 = 16.f * (e.speed / e.len);
		for (int i = 2; (float)i < num2; i += 2) swapBlockStyle(e, x + dx * (float)i, y + dy * (float)i, cx, cy, green, &a.spr[0], 1.f - (float)i / num2);
	}
	if (a.f0 < 1.f) swapBlockStyle(e, x, y, cx, cy, green, &a.spr[0], 1.f);
	if (a.f0 > 0.f) swapBlockStyle(e, x, y, cx, cy, red, &a.spr[1], a.f0);
}

// ---- MoveBlock (Depth -1) + its Border (Depth 1). counter = state (0 idle, 1 moving, 2 breaking), fx = angle, d.flags: dir | canSteer << 2 | fast << 3.
// The Debris actors that scatter and return while the block regrows: render_special_blocks.cpp (mbDebris*). The black Border outline stays where the block reforms, like in the game.
static void adPartRot(int s, int qx, int qy, int qw, int qh, float x, float y, float rot, float scx, float scy) { // a qw x qh region of the virtual frame, centred on (x, y), rotated about its centre
	if (s < 0) return;
	const Sub &u = subs[(size_t)s];
	int l = std::max(qx, u.tx), t = std::max(qy, u.ty), r = std::min(qx + qw, u.tx + u.tw), b = std::min(qy + qh, u.ty + u.th);
	if (r <= l || b <= t) return;
	drawCalls++;
	plat_draw_rot(u.page, u.x + l - u.tx, u.y + t - u.ty, r - l, b - t, x, y, (float)qw * 0.5f - (float)(l - qx), (float)qh * 0.5f - (float)(t - qy), scx, scy, rot, 0);
}
static uint32_t adRGBA(const float *c, float a = 1.f) { return ((uint32_t)(c[0] * 255.f + 0.5f) << 24) | ((uint32_t)(c[1] * 255.f + 0.5f) << 16) | ((uint32_t)(c[2] * 255.f + 0.5f) << 8) | (uint32_t)(a * 255.f + 0.5f); }
void moveBlockDraw(const Ent &e, float cx, float cy, bool front) {
	int dir = e.d.flags & 3; bool canSteer = (e.d.flags >> 2) & 1;
	bool fresh; AdState &a = adGet(e, &fresh);
	static const float idleC[3] = {0x47 / 255.f, 0x40 / 255.f, 0x70 / 255.f}, pressC[3] = {0x30 / 255.f, 0xb3 / 255.f, 0x35 / 255.f}, breakC[3] = {0xcc / 255.f, 0x25 / 255.f, 0x41 / 255.f};
	if (fresh) { for (int k = 0; k < 3; k++) a.c[k] = idleC[k]; a.f0 = 0.f; a.flagA = e.visible; }
	if (adTick(a)) {
		const float *tc = e.counter == 1 ? pressC : e.counter == 2 ? breakC : idleC;
		for (int k = 0; k < 3; k++) a.c[k] += (tc[k] - a.c[k]) * fminf(10.f * DT, 1.f); // UpdateColors: Color.Lerp(fillColor, target, 10 * dt)
		a.f0 = approach(a.f0, 0.f, DT * 5.f);
		if (e.visible && !a.flagA) { for (int k = 0; k < 3; k++) a.c[k] = idleC[k]; a.f0 = 1.f; } // regrown: fillColor = idle, flash = 1
		a.flagA = e.visible;
	}
	float x = (float)e.x, y = (float)e.y, w = (float)e.w, h = (float)e.h;
	if (!front) { rect(floorf(x - 1.f - cx), floorf(y - 1.f - cy), w + 2.f, h + 2.f, 0x000000FF); return; } // Border
	if (!e.visible) return;
	int nx = e.w / 8, ny = e.h / 8; float bx = floorf(x - cx), by = floorf(y - cy);
	int btn = findSub("objects/moveBlock/button");
	const char *baseName = canSteer && (dir == 0 || dir == 1) ? "objects/moveBlock/base_h" : canSteer && (dir == 2 || dir == 3) ? "objects/moveBlock/base_v" : "objects/moveBlock/base";
	int base = findSub(baseName);
	bool pl = false, pr = false, pt = false; // button presses: the player touching the side / top (Update)
	if (canSteer && !player.dead) {
		auto touch = [&](int ox, int oy) { return overlap(player.left(), player.top(), player.right(), player.bottom(), e.x + ox, e.y + oy, e.x + e.w + ox, e.y + e.h + oy); };
		pl = (dir == 2 || dir == 3) && touch(-1, 0); pr = (dir == 2 || dir == 3) && touch(1, 0); pt = (dir == 0 || dir == 1) && touch(0, -1);
	}
	if (canSteer && btn >= 0) {
		if (dir == 0 || dir == 1) for (int i = 0; i < nx; i++) adPartRot(btn, (i != 0 ? (i < nx - 1 ? 1 : 2) : 0) * 8, 0, 8, 8, bx + (float)(i * 8) + 4.f, by + (pt ? 2.f : 0.f), 0.f, 1.f, 1.f);
		else for (int j = 0; j < ny; j++) {
			int sl = (j != 0 ? (j < ny - 1 ? 1 : 2) : 0) * 8;
			adPartRot(btn, sl, 0, 8, 8, bx + (pl ? 2.f : 0.f), by + (float)(j * 8) + 4.f, (float)M_PI / 2.f, 1.f, -1.f);
			adPartRot(btn, sl, 0, 8, 8, bx + w + (pr ? -2.f : 0.f), by + (float)(j * 8) + 4.f, (float)M_PI / 2.f, 1.f, 1.f);
		}
	}
	uint32_t fill = adRGBA(a.c);
	rect(bx + 3.f, by + 3.f, w - 6.f, h - 6.f, fill);
	if (base >= 0) for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) spPart(base, (i != 0 ? (i < nx - 1 ? 1 : 2) : 0) * 8, (j != 0 ? (j < ny - 1 ? 1 : 2) : 0) * 8, 8, 8, bx + (float)(i * 8), by + (float)(j * 8), 0);
	rect(floorf(bx + w / 2.f - 4.f), floorf(by + h / 2.f - 4.f), 8.f, 8.f, fill);
	int cs = -1;
	if (e.counter != 2) { int v = (int)floorf(fmodf(-e.fx + (float)M_PI * 2.f, (float)M_PI * 2.f) / ((float)M_PI * 2.f) * 8.f + 0.5f); v = std::max(0, std::min(7, v)); static int arrowIds[8] = {-2, -2, -2, -2, -2, -2, -2, -2}; if (arrowIds[v] == -2) { char b[48]; snprintf(b, sizeof b, "objects/moveBlock/arrow%02d", v); arrowIds[v] = findSub(b); } cs = arrowIds[v]; }
	else { static int xId = -2; if (xId == -2) xId = findSub("objects/moveBlock/x"); cs = xId; }
	if (cs >= 0) drawSub(cs, floorf(bx + w / 2.f), floorf(by + h / 2.f), subs[(size_t)cs].w * 0.5f, subs[(size_t)cs].h * 0.5f);
	if (a.f0 > 0.f) { float n = a.f0 * 4.f; rect(bx - n, by - n, w + n * 2.f, h + n * 2.f, 0xFFFFFF00u | (uint32_t)(a.f0 * 255.f)); } // flash
}

static void waterRender(const Ent &e, const std::vector<WSurface> &sf, float cx, float cy, bool hasTop) {
	static int pxs = -2; if (pxs == -2) pxs = findSub("jn/px");
	int fillY = hasTop ? 8 : 0, fillH = e.h - (hasTop ? 8 : 0) - (sf.size() > (hasTop ? 1u : 0u) ? 8 : 0);
	{ uint32_t c = 0x87CEFA00u | (uint32_t)(0.3f * 255.f); rect(floorf(e.x - cx), floorf(e.y + fillY - cy), (float)e.w, (float)fillH, c); } // Color.LightSkyBlue * 0.3
	if (pxs < 0) return;
	const Sub &s = subs[(size_t)pxs]; float u = (float)s.x + s.w * 0.5f, v = (float)s.y + s.h * 0.5f;
	auto vert = [&](std::vector<PVtx> &o, float x, float y, float r, float g, float b, float a) { PVtx p; p.x = x - cx; p.y = y - cy; p.u = u; p.v = v; p.r = r; p.g = g; p.b = b; p.a = a; o.push_back(p); };
	const float lr = 135.f / 255.f, lg = 206.f / 255.f, lb = 250.f / 255.f;
	for (const WSurface &sw : sf) {
		std::vector<PVtx> o; o.reserve(1200);
		float vx = sw.oy < 0.f ? 1.f : -1.f; // Outwards.Perpendicular(): (0,-1) -> (1,0), (0,1) -> (-1,0)
		for (int p = 0; p < sw.width; p += 4) { // fill strip + surface line
			int p2 = std::min(p + 4, sw.width); float h1 = sw.height((float)p), h2 = sw.height((float)p2);
			float ax = sw.px + vx * (float)(-sw.width / 2 + p), bx = sw.px + vx * (float)(-sw.width / 2 + p2);
			float ay = sw.py + sw.oy * h1, by = sw.py + sw.oy * h2;
			vert(o, ax, ay, lr, lg, lb, 0.3f); vert(o, bx, by, lr, lg, lb, 0.3f); vert(o, ax, sw.py, lr, lg, lb, 0.3f);
			vert(o, bx, by, lr, lg, lb, 0.3f); vert(o, bx, sw.py, lr, lg, lb, 0.3f); vert(o, ax, sw.py, lr, lg, lb, 0.3f);
		}
		float x0 = sw.px + vx * ((float)(-sw.width) / 2.f);
		for (const WRay &r : sw.rays) {
			float a = 1.f; if (r.pct < 0.1f) a = wcm(r.pct, 0.f, 0.1f); else if (r.pct > 0.9f) a = wcm(r.pct, 0.9f, 1.f, 1.f, 0.f);
			float n9 = fmaxf(0.f, r.pos - r.width / 2.f), n10 = fminf((float)sw.width, r.pos + r.width / 2.f), n11 = fminf((float)sw.body, 0.7f * r.len), n12 = 0.3f * r.len;
			float ax = x0 + vx * n9, ay = sw.py + sw.oy * sw.height(n9), bx = x0 + vx * n10, by = sw.py + sw.oy * sw.height(n10);
			float cx2 = x0 + vx * (n10 - n12), cy2 = sw.py - sw.oy * n11, dx = x0 + vx * (n9 - n12), dy = sw.py - sw.oy * n11; // RayAngle skew
			float ta = 0.6f * a;
			vert(o, ax, ay, lr, lg, lb, ta); vert(o, bx, by, lr, lg, lb, ta); vert(o, dx, dy, lr, lg, lb, 0.f);
			vert(o, bx, by, lr, lg, lb, ta); vert(o, cx2, cy2, lr, lg, lb, 0.f); vert(o, dx, dy, lr, lg, lb, 0.f);
		}
		for (int p = 0; p < sw.width; p += 4) { // surface line (1 px, 0.8 alpha)
			int p2 = std::min(p + 4, sw.width); float h1 = sw.height((float)p), h2 = sw.height((float)p2);
			float ax = sw.px + vx * (float)(-sw.width / 2 + p), bx = sw.px + vx * (float)(-sw.width / 2 + p2);
			vert(o, ax, sw.py + sw.oy * (h1 + 1.f), lr, lg, lb, 0.8f); vert(o, bx, sw.py + sw.oy * (h2 + 1.f), lr, lg, lb, 0.8f); vert(o, ax, sw.py + sw.oy * h1, lr, lg, lb, 0.8f);
			vert(o, bx, sw.py + sw.oy * (h2 + 1.f), lr, lg, lb, 0.8f); vert(o, bx, sw.py + sw.oy * h2, lr, lg, lb, 0.8f); vert(o, ax, sw.py + sw.oy * h1, lr, lg, lb, 0.8f);
		}
		drawCalls++; plat_tris(s.page, o.data(), (int)o.size());
	}
}
void waterDraw(const Ent &e, float cx, float cy) {
	bool fresh; AdState &a = adGet(e, &fresh);
	bool hasBottom = e.d.flags & 1;
	if (fresh) {
		a.water.emplace_back(); a.water[0].init((float)e.x + (float)e.w / 2.f, (float)e.y + 8.f, 0.f, -1.f, (float)e.w, (float)e.h); // TopSurface
		if (hasBottom) { a.water.emplace_back(); a.water[1].init((float)e.x + (float)e.w / 2.f, (float)e.y + (float)e.h - 8.f, 0.f, 1.f, (float)e.w, (float)e.h); }
	}
	if (adTick(a)) {
		for (WSurface &s : a.water) s.update();
		const Player &p = player;
		bool inside = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h);
		float pcy = p.centerY(), cyw = (float)e.y + (float)e.h / 2.f;
		if (inside != a.flagB) { // WaterInteraction: entering / leaving the water ripples the nearer surface
			{ // Water.WaterInteraction: water_in / water_out (dash variants) with "deep" = the player's centre is above the water's centre and no Solid under it
				bool dashing = p.state == StDash || p.state == StRedDash;
				int deep = (pcy < cyw && !solidPoint((int)p.x - 4, (int)pcy + 8) && !solidPoint((int)p.x + 3, (int)pcy + 8) && !solidPoint((int)p.x, (int)pcy + 4)) ? 1 : 0;
				if (a.flagB) Audio::Play(dashing ? "event:/char/madeline/water_dash_out" : "event:/char/madeline/water_out", (float)p.x, pcy, "deep", (float)deep);
				else Audio::Play(dashing && deep == 1 ? "event:/char/madeline/water_dash_in" : "event:/char/madeline/water_in", (float)p.x, pcy, "deep", (float)deep);
			}
			if (pcy <= cyw) a.water[0].doRipple((float)p.x, 1.f); else if (hasBottom) a.water[1].doRipple((float)p.x, 1.f);
			a.flagB = inside;
		}
		if (hasBottom) { // playerBottomTension
			WSurface &b = a.water[1];
			if (inside && (float)p.y > (float)(e.y + e.h) - 8.f) { b.tension = true; b.tPos = b.along((float)p.x); b.tStr = wcm((float)p.y, (float)(e.y + e.h) - 8.f, (float)(e.y + e.h) + 4.f); }
			else b.tension = false;
		}
	}
	waterRender(e, a.water, cx, cy, true);
}

// ---- TempleMirrorPortal (Depth 2000) + Bg (9500) + the two TemplePortalTorch (8999) + Curtain (1999, -8999 once dropped). startX encodes the side of each switch hit (side + 1 in bits 0-1 / 2-3), startY bit0/1 = left/right torch lit.
// Not ported: the swirling portal render target and its debris (they run in TempleMirrorPortal.Activate, started by CS04_MirrorPortal), Bg's MirrorSurface reflection. The torch bloom / light are drawn (TemplePortalTorch).
  // entities/render_special_blocks.cpp
// part 0: Bg (Depth 9500, under the MirrorSurfaces reflection at 9490); part 1: the torches (8999), the swirl, the frame and the debris (all above it)
void portalDraw(const Ent &e, float cx, float cy, int part) {
	bool fresh; AdState &a = adGet(e, &fresh);
	if (part != 1) {
	if (fresh) { a.f0 = a.f1 = -1.f; }
	if ((e.startY & 1) && a.f0 < 0.f) a.f0 = 0.f; // Light(): sprite.Play("lit")
	if ((e.startY & 2) && a.f1 < 0.f) a.f1 = 0.f;
	if (adTick(a)) { if (a.f0 >= 0.f) a.f0 += DT; if (a.f1 >= 0.f) a.f1 += DT; }
	}
	float px = (float)e.x - cx, py = (float)e.y - cy;
	if (part != 1) {
	int sf = findSub("objects/temple/portal/surface");
	if (sf >= 0) drawSub(sf, floorf(px), floorf(py), subs[(size_t)sf].w * 0.5f, subs[(size_t)sf].h * 0.5f); // Bg.Render
	}
	if (part == 0) return;
	for (int k = 0; k < 2; k++) { // TemplePortalTorch: Origin (32, 64), loop "lit" frames 1-6 at 0.08 s
		float t = k == 0 ? a.f0 : a.f1; int fr = t < 0.f ? 0 : 1 + (int)(t / 0.08f) % 6;
		static int torchIds[7] = {-2, -2, -2, -2, -2, -2, -2}; if (torchIds[fr] == -2) { char b[56]; snprintf(b, sizeof b, "objects/temple/portal/portaltorch%02d", fr); torchIds[fr] = findSub(b); }
		const int ts = torchIds[fr];
		if (ts >= 0) drawSub(ts, floorf(px + (k == 0 ? -90.f : 90.f)), floorf(py), 32.f, 64.f);
		if (t >= 0.f) { // TemplePortalTorch.Light + Update: BloomPoint(1, 16) whose Alpha falls by dt while > 0.5; VertexLight(LightSeaGreen, 0, 32, 128) whose Alpha rises by dt to 1
			int n = (int)(t / DT + 0.5f); float ba = 1.f; for (int i = 0; i < n && ba > 0.5f; i++) ba -= DT;
			float tx = (float)e.x + (k == 0 ? -90.f : 90.f), ty = (float)e.y;
			bloomAdd(tx, ty, ba, 16.f); lightingAdd(tx, ty, 0x20B2AAFFu, fminf(1.f, (float)n * DT), 32.f, 128.f);
		}
	}
	mpSwirlDraw(px, py); // the swirling buffer (Activate), under the frame
	int fs = findSub("objects/temple/portal/portalframe");
	if (fs >= 0) drawSub(fs, floorf(px), floorf(py), subs[(size_t)fs].w * 0.5f, subs[(size_t)fs].h * 0.5f);
	mpDebrisDraw(px, py);
}
void curtainDraw(const Ent &e, float cx, float cy, bool front) {
	bool dropped = e.collidable; // Drop(): Depth = -8999, Collidable = true
	if (dropped != front) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("temple_portal_curtain", "idle")); a.flagA = false; }
	Sprite &s = a.spr[0];
	if (dropped && !a.flagA) { s.play("fall"); a.flagA = true; }
	if (adTick(a)) s.update();
	s.render((float)e.x + 70.f, (float)e.y - 33.f, cx, cy); // Position = the portal's Position; the Solid collider sits at (-70, 33)
}
