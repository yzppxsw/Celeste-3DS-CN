// birds.cpp - the retro-sweep bird family: BirdNPC with its Modes enum (Celeste/BirdNPC.cs; convert.py packs the mode index
// into ent flags bits 0..3, onlyOnce bit 4, onlyIfPlayerLeft bit 5, id 71) and the ForsakenCitySatellite heart-gem console
// (Celeste/ForsakenCitySatellite.cs, "birdForsakenCityGem", id 72). FlutterBird itself is deco.cpp decoFlutterBird* (id 104).
// Every routine is the decompile's Coroutine, line for line (coroutine.cpp runtime), on the same RawDeltaTime/DeltaTime clocks.
//
// Missing (not stood in for; listed in ROADMAP.md):
//  - The BirdTutorialGui is rendered (bnpGuiRender); the Theo/Glider "tutorial_carry" prompt is not ported.
//  - CS00_Ending is ported in cutscenes/ch0_ch2.cpp (the DashingTutorial bird starts it).
//  - Feathers,
//    all Audio, the Sprite.OnFrameChange sfx hooks.
//  - Satellite: Displacement bursts/Clear, the per-code ParticlesBG streaks, the UnlockGem feather burst, the
//    CodeBird -> heart Transform image (collectables/heartGem/shape: drawn in satBirdsRender), HeartGem.ScaleWiggler.
//  - Calc.Random is time-seeded in the game; the port uses a fixed-seed DotNetRandom (like the other entity sweeps).
#include "game_internal.h"

DotNetRandom birdRnd; static bool birdRndInit = false;
static void birdRndEnsure() { if (!birdRndInit) { birdRnd.init(104729); birdRndInit = true; } }
static float birdRandF() { birdRndEnsure(); return (float)birdRnd.nextDouble(); } // Calc.Random.NextFloat()
static int birdRandInt(int n) { birdRndEnsure(); return birdRnd.next(n); }         // Calc.Random.Next(n)
static int birdSign(float v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }               // Math.Sign

// ================================================= BirdNPC
// Ent: aux = Bnp slot, fx/fy = Position, startX/startY = StartPosition, co3 = the tutorial/wait coroutine.
// Coroutines index ents[] on every access (the vector can reallocate while they are suspended).
 // BirdTutorialGui controls: kind 0 ButtonPrompt (v: 0 Dash, 1 Jump, 2 Grab), 1 direction (v = (dx + 1) * 3 + dy + 1), 2 string, 3 MTexture
 // BirdTutorialGui: the Scale clock + its info / controls
 // Facings.Left = -1, Right = 1
std::deque<Bnp> bnp;
std::deque<BirdGui> bgui;
static void birdsClearBnp() { bnp.clear(); bgui.clear(); }
Bnp &bnpOf(int i) { return bnp[(size_t)ents[(size_t)i].aux]; }
static int bnpGuiNew(int owner) { bgui.emplace_back(); bgui.back().owner = owner; return (int)bgui.size() - 1; }
static GuiTex btGuiDir[9], btGuiTiny, btGuiHj0, btGuiHj1; static bool btGuiLoaded = false;
static void btGuiLoad() {
	if (btGuiLoaded) return; btGuiLoaded = true;
	btGuiDir[(0 + 1) * 3 + (-1 + 1)].load("gui/controls/directions/0x-1", 72, 72); btGuiDir[(1 + 1) * 3 + (-1 + 1)].load("gui/controls/directions/1x-1", 72, 72); btGuiDir[(1 + 1) * 3 + (0 + 1)].load("gui/controls/directions/1x0", 72, 72); btGuiDir[(1 + 1) * 3 + (1 + 1)].load("gui/controls/directions/1x1", 72, 72);
	btGuiDir[(-1 + 1) * 3 + (-1 + 1)].load("gui/controls/directions/-1x-1", 72, 72); btGuiDir[(-1 + 1) * 3 + (0 + 1)].load("gui/controls/directions/-1x0", 72, 72); btGuiDir[(-1 + 1) * 3 + (1 + 1)].load("gui/controls/directions/-1x1", 72, 72); btGuiDir[(0 + 1) * 3 + (1 + 1)].load("gui/controls/directions/0x1", 72, 72); // the MirrorMode images
	btGuiTiny.load("gui/tinyarrow", 30, 64); btGuiHj0.load("gui/hyperjump/tutorial00", 240, 140); btGuiHj1.load("gui/hyperjump/tutorial01", 240, 140);
}
static const GuiTex &birdButton(int v) {
	return bindingGlyph(v == 1 ? BA_JUMP : v == 0 ? BA_DASH : BA_GRAB);
}
BCtl bcBtn(int prompt) { BCtl c; c.kind = 0; c.v = prompt; return c; }
static BCtl bcDir(int dx, int dy) { BCtl c; c.kind = 1; c.v = (dx + 1) * 3 + dy + 1; return c; }
BCtl bcStr(const std::string &s) { BCtl c; c.kind = 2; c.text = s; return c; }
static BCtl bcTex(const GuiTex &t) { BCtl c; c.kind = 3; c.tex = t; return c; }
int bnpGuiSpec(int owner, const std::string &info, std::vector<BCtl> controls) { btGuiLoad(); int g = bnpGuiNew(owner); bgui[(size_t)g].infoText = info; bgui[(size_t)g].ctl = std::move(controls); return g; }
static int bnpGuiSpecTex(int owner, const GuiTex &info, std::vector<BCtl> controls) { btGuiLoad(); int g = bnpGuiNew(owner); bgui[(size_t)g].infoTex = info; bgui[(size_t)g].infoIsTex = true; bgui[(size_t)g].ctl = std::move(controls); return g; }
std::vector<BCtl> bcV(const BCtl &a) { std::vector<BCtl> v; v.push_back(a); return v; }
std::vector<BCtl> bcV(const BCtl &a, const BCtl &b) { std::vector<BCtl> v = bcV(a); v.push_back(b); return v; }
std::vector<BCtl> bcV(const BCtl &a, const BCtl &b, const BCtl &c) { std::vector<BCtl> v = bcV(a, b); v.push_back(c); return v; }
std::vector<BCtl> bcV(const BCtl &a, const BCtl &b, const BCtl &c, const BCtl &d, const BCtl &e) { std::vector<BCtl> v = bcV(a, b, c); v.push_back(d); v.push_back(e); return v; }
// the BirdNPC constructors' BirdTutorialGui(this, (0, -16), info, controls...)
static int spClimb1(int i) { return bnpGuiSpec(i, dialogClean("tutorial_climb"), bcV(bcStr(dialogClean("tutorial_hold")), bcBtn(2))); }
static int spClimb2(int i) { return bnpGuiSpec(i, dialogClean("tutorial_climb"), bcV(bcBtn(2), bcStr("+"), bcDir(0, -1))); }
int spDash(int i) { return bnpGuiSpec(i, dialogClean("tutorial_dash"), bcV(bcDir(1, -1), bcStr("+"), bcBtn(0))); } // CS00_Ending
static int spDreamJump(int i) { return bnpGuiSpec(i, dialogClean("tutorial_dreamjump"), bcV(bcDir(1, 0), bcStr("+"), bcBtn(1))); }
static int spSuper1(int i) { btGuiLoad(); return bnpGuiSpecTex(i, btGuiHj0, bcV(bcStr(dialogClean("TUTORIAL_DASH")), bcDir(0, -1))); }
static int spSuper2(int i) { btGuiLoad(); return bnpGuiSpecTex(i, btGuiHj1, bcV(bcStr(dialogClean("TUTORIAL_DREAMJUMP")))); }
static int spHyper(int i) { return bnpGuiSpec(i, dialogClean("TUTORIAL_DREAMJUMP"), bcV(bcDir(1, 1), bcStr("+"), bcBtn(0), bcTex(btGuiTiny), bcBtn(1))); }
void bnpGuiAdd(BirdGui &g) { g.inScene = true; g.addFrame = frameCounter; } // Scene.Add: its first Update is the next frame
void bnpGuiUpdate(BirdGui &g) { // BirdTutorialGui.Update: Scale = Approach(Scale, Open ? 1 : 0, RawDeltaTime * 8)
	if (!g.inScene || g.addFrame == frameCounter) return;
	g.scale = approach(g.scale, g.open ? 1.0f : 0.0f, RAW_DT * 8.0f);
}
static float bnpRoomTop() { return (float)map.rooms[curRoom].top(); } // level.Bounds.Top
static std::string bnpFlownFlag() { return std::string("bird_fly_away_") + map.rooms[curRoom].name; } // FlownFlag + Session.Level

static Coro bnpCaw(int i) { // Caw (sfx missing)
	Bnp &b = bnpOf(i);
	b.spr.play("croak");
	while (b.spr.frame < 9) co_await waitFrame();
	Audio::Play("event:/game/general/bird_squawk", BN(i).fx, BN(i).fy);
}
Coro bnpShowTutorial(int i, int g, bool caw) { // ShowTutorial
	if (caw) co_await sub(bnpCaw(i));
	bnpOf(i).gui = g; bgui[(size_t)g].open = true; bnpGuiAdd(bgui[(size_t)g]);
	while (bgui[(size_t)g].scale < 1.0f) co_await waitFrame();
}
Coro bnpHideTutorial(int i) { // HideTutorial
	if (bnpOf(i).gui >= 0) {
		int g = bnpOf(i).gui;
		bgui[(size_t)g].open = false;
		while (bgui[(size_t)g].scale > 0.0f) co_await waitFrame();
		bgui[(size_t)g].inScene = false; bnpOf(i).gui = -1;
	}
}
static int bnpStartleTween(int i, float duration, float mx, float my) { // Startle's Tween.Create(Oneshot, CubeOut, duration, start) + Add(tween)
	int t = tweenAlloc();
	tweens[(size_t)t].init(TW_ONESHOT, easeCubeOut, duration, true);
	tweens[(size_t)t].onUpdate = [i, mx, my](Tween &tw) {
		float vx = 100.0f * mx + (20.0f * mx - 100.0f * mx) * tw.eased; // Vector2.Lerp((100,-100) * m, (20,-20) * m, Eased)
		float vy = -100.0f * my + (-20.0f * my - -100.0f * my) * tw.eased;
		vx *= (float)(0 - bnpOf(i).facing); // val.X *= 0 - Facing
		BN(i).fx += vx * DT; BN(i).fy += vy * DT;
	};
	tweens[(size_t)t].add(i);
	bnpOf(i).tween = t;
	return t;
}
static Coro bnpStartle(int i, const char *sfx = "event:/game/general/bird_startle", float duration = 0.8f, float mx = 1.0f, float my = 1.0f) { // Startle (feathers: missing)
	Audio::Play(sfx, BN(i).fx, BN(i).fy);
	dustBurst(BN(i).fx, BN(i).fy, -PC_PI / 2.f, 8); // Dust.Burst(Position, -PI / 2, 8)
	bnpOf(i).spr.play("jump");
	int t = bnpStartleTween(i, duration, mx, my);
	while (tweens[(size_t)t].active) co_await waitFrame();
}
static Coro bnpFlyAway(int i, float up = 1.0f) { // FlyAway(upwardsMultiplier)
	bnpOf(i).spr.play("fly");
	bnpOf(i).facing = 0 - bnpOf(i).facing;
	float sx = (float)(bnpOf(i).facing * 20), sy = -40.0f * up;
	while (BN(i).fy > bnpRoomTop()) {
		sx += (float)(bnpOf(i).facing * 140) * DT; sy += -120.0f * up * DT;
		BN(i).fx += sx * DT; BN(i).fy += sy * DT;
		co_await waitFrame();
	}
	BN(i).removed = true; BN(i).visible = false; // RemoveSelf
}
Coro bnpStartleAndFlyAway(int i) {
	sessFlags.insert(bnpFlownFlag()); // Depth = -1000000 (draw/update order only)
	co_await sub(bnpStartle(i));
	co_await sub(bnpFlyAway(i));
}
static bool bnpPlayerThere() { return !player.dead; } // Tracker.GetEntity<Player>() != null
static std::vector<std::pair<float, float>> bnpNodes(int i) { // data.NodesOffset: d.tiles = (x, y) int32 pairs
	const auto &t = BN(i).d.tiles; std::vector<std::pair<float, float>> out;
	for (size_t k = 0; k + 3 < t.size(); k += 4) out.push_back({(float)(int32_t)((uint32_t)t[k] | ((uint32_t)t[k + 1] << 16)), (float)(int32_t)((uint32_t)t[k + 2] | ((uint32_t)t[k + 3] << 16))});
	return out;
}
static Coro bnpFlyTo(int i, float tx, float ty, float durationMult = 1.f) { // FlyTo(target, durationMult, relocateSfx = true)
	bnpOf(i).spr.play("fly");
	Audio::Play("event:/new_content/game/10_farewell/bird_relocate", BN(i).fx, BN(i).fy); // SoundSource (follows the bird)
	float dx = tx - BN(i).fx; if (dx != 0.f) bnpOf(i).facing = dx > 0.f ? 1 : -1;
	float px = BN(i).fx, py = BN(i).fy, cx = px + (tx - px) * 0.75f, cy = py + (ty - py) * 0.75f - 30.f; // SimpleCurve(position, target, position + (target - position) * 0.75 - UnitY * 30)
	float duration = sqrtf((tx - px) * (tx - px) + (ty - py) * (ty - py)) / 100.f * durationMult;
	for (float p = 0.f; p < 0.95f; p += DT / duration) {
		float e = easeSineInOut(p), u = 1.f - e;
		BN(i).fx = floorf(u * u * px + 2.f * u * e * cx + e * e * tx); BN(i).fy = floorf(u * u * py + 2.f * u * e * cy + e * e * ty);
		bnpOf(i).spr.rate = 1.f - p * 0.5f;
		co_await waitFrame();
	}
	dustBurst(BN(i).fx, BN(i).fy, -PC_PI / 2.f, 8);
	BN(i).fx = tx; BN(i).fy = ty; bnpOf(i).facing = -1; bnpOf(i).spr.rate = 1.f; bnpOf(i).spr.play("idle");
}
static Coro bnpMoveToNodes(int i) { // MoveToNodesRoutine (Farewell)
	size_t index = 0;
	while (true) {
		float dx = (float)player.x - BN(i).fx, dy = player.centerY() - BN(i).fy; // entity.Center - Position
		if (bnpPlayerThere() && sqrtf(dx * dx + dy * dy) < 80.f) {
			co_await sub(bnpStartle(i, "event:/new_content/game/10_farewell/bird_startle", 0.2f)); // Depth = -1000000 (draw order only)
			std::vector<std::pair<float, float>> nodes = bnpNodes(i);
			if (index < nodes.size()) { co_await sub(bnpFlyTo(i, nodes[index].first, nodes[index].second, 0.6f)); index++; continue; }
			Audio::Play("event:/new_content/game/10_farewell/bird_relocate", BN(i).fx, BN(i).fy); // Tag = Persistent; the SoundSource
			if (BN(i).d.flags & 16) goneEnts.push_back({BN(i).roomIdx, BN(i).entIdx}); // onlyOnce: Session.DoNotLoad
			bnpOf(i).spr.play("fly"); bnpOf(i).facing = 1;
			float sx = 20.f, sy = -40.f;
			while (BN(i).fy > bnpRoomTop() - 200.f) { sx += 140.f * DT; sy += -60.f * DT; BN(i).fx += sx * DT; BN(i).fy += sy * DT; co_await waitFrame(); }
			BN(i).removed = true; BN(i).visible = false; co_return; // RemoveSelf
		}
		co_await waitFrame();
	}
}
static Coro bnpWaitForLightningOff(int i) { // WaitForLightningOffRoutine (FlyAwayUp = true, WaitForLightningPostDelay = 0 for map birds)
	bnpOf(i).spr.play("hoverStressed");
	while (true) { bool any = false; for (const Ent &l : ents) if (l.type == E_LIGHTNING && !l.removed) { any = true; break; } if (!any) break; co_await waitFrame(); }
	bnpOf(i).spr.play("flyup");
	float sy = -32.f;
	while (BN(i).fy > bnpRoomTop()) { sy += -100.f * DT; BN(i).fy += sy * DT; co_await waitFrame(); }
	BN(i).removed = true; BN(i).visible = false; // RemoveSelf
}
static float bnpDist(int i, float tx, float ty) { float dx = BN(i).fx - tx, dy = BN(i).fy - ty; return sqrtf(dx * dx + dy * dy); }

static Coro bnpClimbing(int i) { // ClimbingTutorial
	co_await waitSeconds(0.25f);
	Player &p = player;
	while (fabsf((float)p.x - BN(i).fx) > 120.0f) co_await waitFrame();
	int tut1 = spClimb1(i), tut2 = spClimb2(i);
	bool first = true, willEnd;
	do {
		co_await sub(bnpShowTutorial(i, tut1, first));
		first = false;
		while (p.state != StClimb && (float)p.y > BN(i).fy) co_await waitFrame();
		if ((float)p.y > BN(i).fy) {
			Audio::Play("event:/ui/game/tutorial_note_flip_back", 0.f, 0.f);
			co_await sub(bnpHideTutorial(i));
			co_await sub(bnpShowTutorial(i, tut2, false));
		}
		while (!p.deathGone && (!p.onGround || p.state == StClimb)) co_await waitFrame();
		willEnd = (float)p.y <= BN(i).fy + 4.0f;
		if (!willEnd) Audio::Play("event:/ui/game/tutorial_note_flip_front", 0.f, 0.f);
		co_await sub(bnpHideTutorial(i));
	} while (!willEnd);
	co_await sub(bnpStartleAndFlyAway(i));
}
 // cutscenes/ch0_ch2.cpp
static Coro bnpDashing(int i) { // DashingTutorial
	BN(i).fy = bnpRoomTop(); BN(i).fx += 32.0f;
	co_await waitSeconds(1.0f);
	Player &p = player;
	while (!(!p.dead && (float)p.x > (float)BN(i).startX - 92.0f && (float)p.y > (float)BN(i).startY - 20.0f && (float)p.y < (float)BN(i).startY - 10.0f) &&
	       !(assists().Invincible && !p.dead && (float)p.x > (float)BN(i).startX - 60.0f && (float)p.y > (float)BN(i).startY && (float)p.y < (float)BN(i).startY + 34.0f)) co_await waitFrame(); // || the Invincible alternative rect
	cs00EndingStart(i); // Scene.Add(new CS00_Ending(player, this, bridge))
}
static Coro bnpDreamJump(int i) { // DreamJumpTutorial
	co_await sub(bnpShowTutorial(i, spDreamJump(i), true));
	while (true) {
		if (bnpPlayerThere()) {
			if ((float)player.x > BN(i).fx) break;
			if (bnpDist(i, (float)player.x, (float)player.y) < 32.0f) break;
		}
		co_await waitFrame();
	}
	co_await sub(bnpHideTutorial(i));
	while (true) {
		if (bnpPlayerThere() && bnpDist(i, (float)player.x, (float)player.y) < 24.0f) break;
		co_await waitFrame();
	}
	co_await sub(bnpStartleAndFlyAway(i));
}
static Coro bnpSuperWallJump(int i) { // SuperWallJumpTutorial
	bnpOf(i).facing = 1;
	co_await waitSeconds(0.25f);
	bool caw = true;
	int tut1 = spSuper1(i), tut2 = spSuper2(i);
	bool again;
	do {
		co_await sub(bnpShowTutorial(i, tut1, caw));
		bnpOf(i).spr.play("idleRarePeck");
		co_await waitSeconds(2.0f);
		bnpOf(i).gui = tut2; bgui[(size_t)tut2].open = true; bgui[(size_t)tut2].scale = 1.0f; bnpGuiAdd(bgui[(size_t)tut2]);
		co_await waitFrame();
		bgui[(size_t)tut1].open = false; bgui[(size_t)tut1].scale = 0.0f; bgui[(size_t)tut1].inScene = false;
		co_await waitSeconds(2.0f);
		co_await sub(bnpHideTutorial(i));
		co_await waitSeconds(2.0f);
		caw = false;
		again = !bnpPlayerThere() || !((float)player.y <= BN(i).fy) || !((float)player.x > BN(i).fx + 144.0f);
	} while (again);
	co_await sub(bnpStartleAndFlyAway(i));
}
static Coro bnpHyperJump(int i) { // HyperJumpTutorial
	bnpOf(i).facing = -1;
	int tut = spHyper(i);
	co_await waitSeconds(0.3f);
	co_await sub(bnpShowTutorial(i, tut, true));
}
static Coro bnpWait(int i) { // WaitRoutine (AutoFly is false for map-placed birds)
	while (true) {
		if (bnpPlayerThere() && fabsf((float)player.x - BN(i).fx) < 120.0f) break;
		co_await waitFrame();
	}
	co_await sub(bnpCaw(i));
	while (true) {
		if (bnpPlayerThere() && bnpDist(i, (float)player.x, player.centerY()) < 32.0f) break; // (entity.Center - Position).Length()
		co_await waitFrame();
	}
	co_await sub(bnpStartleAndFlyAway(i));
}

void birdLoad(Ent &e) {
	int idx = (int)ents.size();
	Bnp b; b.spr.create("bird");
	int flags = e.d.flags;
	b.mode = flags & 15;
	e.fx = (float)e.d.x; e.fy = (float)e.d.y; e.startX = e.d.x; e.startY = e.d.y; // StartPosition = Position
	e.x = e.d.x; e.y = e.d.y; e.w = e.h = 0; e.collidable = false;
	e.co3 = -1; e.counter = 0;
	b.facing = -1; // Facing = Left
	if (b.mode == 7) { b.spr.play("sleep"); b.facing = 1; } // SetMode(Sleeping)
	bool gone = false;
	if (b.mode == 0 && lvlVisited.count("2")) gone = true; // Added: ClimbingTutorial + Session.GetLevelFlag("2")
	else if (b.mode == 5 && sessFlags.count(bnpFlownFlag())) gone = true; // Added: FlyAway + GetFlag(FlownFlag + Session.Level)
	if (!gone && b.mode == 3 && !player.dead && (float)player.y < e.fy + 32.0f) gone = true; // Awake: SuperWallJumpTutorial
	if (!gone && (flags & 32) && !player.dead && (float)player.x > e.fx) gone = true; // Awake: onlyIfPlayerLeft
	e.aux = (int)bnp.size(); bnp.push_back(b);
	if (gone) { e.removed = true; e.visible = false; return; }
	e.co3 = coroAlloc();
	switch (b.mode) {
	case 0: coros[e.co3].start(bnpClimbing(idx)); break;
	case 1: coros[e.co3].start(bnpDashing(idx)); break;
	case 2: coros[e.co3].start(bnpDreamJump(idx)); break;
	case 3: coros[e.co3].start(bnpSuperWallJump(idx)); break;
	case 4: coros[e.co3].start(bnpHyperJump(idx)); break;
	case 5: coros[e.co3].start(bnpWait(idx)); break;
	case 8: coros[e.co3].start(bnpMoveToNodes(idx)); break;
	case 9: coros[e.co3].start(bnpWaitForLightningOff(idx)); break;
	default: e.co3 = -1; break; // 6 None, 7 Sleeping
	}
}
void birdsRideSolid(int si, int dx, int dy) { // BirdNPC.IsRiding: CollideCheck(Rectangle((int)X - 4, (int)Y, 8, 2), solid); an Actor with no Collider, so MoveH/VExact carries it unobstructed
	const Ent &s = ents[(size_t)si];
	if (!s.collidable) return;
	for (Ent &e : ents) {
		if (e.type != E_BIRD || e.removed) continue;
		if (!overlap((int)e.fx - 4, (int)e.fy, (int)e.fx + 4, (int)e.fy + 2, s.l(), s.t(), s.r(), s.b())) continue;
		e.fx += (float)dx; e.fy += (float)dy; e.x += dx; e.y += dy;
	}
}
void birdUpdate(int i) {
	if (BN(i).removed) return;
	Bnp &b = bnpOf(i);
	b.spr.scx = (float)b.facing; // Update(): Sprite.Scale.X = Facing
	b.spr.update();              // UseRawDeltaTime
	if (BN(i).co3 >= 0) coros[BN(i).co3].update();
	if (b.tween >= 0) tweens[(size_t)b.tween].update();
	for (BirdGui &g : bgui) if (g.owner == i) bnpGuiUpdate(g);
}
// BirdTutorialGui.Render (a HUD entity: 1920x1080 space, drawn through the 400x225 UI units): the speech-bubble panel with its tail, the info text / picture and the control row
static void bnpGuiRender(const BirdGui &g, float cx, float cy) {
	if (!g.inScene || g.scale <= 0.f || g.owner < 0 || pauseMenu.on || freezeTimer > 0.f) return; // Level.FrozenOrPaused
	const Ent &o = ents[(size_t)g.owner]; float S = g.scale;
	float lineHeight = activeLineHeight(), infoW = 0.f, infoH = lineHeight;
	if (g.infoIsTex) { infoW = g.infoTex.fw; infoH = g.infoTex.fh; } else { float h; activeMeasure(g.infoText.c_str(), infoW, h); }
	float ctlW = 0.f;
	for (const BCtl &c : g.ctl) {
		if (c.kind == 0) ctlW += birdButton(c.v).fw + 16.f;
		else if (c.kind == 1) ctlW += btGuiDir[c.v].fw + 16.f;
		else if (c.kind == 2) { float w, h; activeMeasure(c.text.c_str(), w, h); ctlW += w; }
		else ctlW += c.tex.fw;
	}
	float gx = o.fx - floorf(cx); if (assists().MirrorMode) gx = 320.f - gx; // BirdTutorialGui.Render: val.X = 320 - val.X
	float vx = gx * 6.f, vy = (o.fy - g.offY - floorf(cy)) * 6.f;
	float num = (fmaxf(ctlW, infoW) + 64.f) * S, num2 = infoH + lineHeight + 32.f, num3 = vx - num / 2.f, num4 = vy - num2 - 32.f;
	const uint32_t WHITE = 0xFFFFFFFFu, BG = 0x061526FFu, TXT = 0x6179E2FFu;
	uiHires = true; plat_ui(true);
	rect((num3 - 6.f) * HS, (num4 - 6.f) * HS, (num + 12.f) * HS, (num2 + 12.f) * HS, WHITE);
	rect(num3 * HS, num4 * HS, num * HS, num2 * HS, BG);
	for (int i = 0; i <= 36; i++) { // the tail
		float n5 = (float)(73 - i * 2) * S;
		rect((vx - n5 / 2.f) * HS, (num4 + num2 + (float)i) * HS, n5 * HS, 1.f * HS, WHITE);
		if (n5 > 12.f) rect((vx - n5 / 2.f + 6.f) * HS, (num4 + num2 + (float)i) * HS, (n5 - 12.f) * HS, 1.f * HS, BG);
	}
	if (num > 3.f) {
		float px = vx, py = num4 + 16.f;
		if (g.infoIsTex) { const GuiTex &t = g.infoTex; if (t.sub >= 0) { const Sub &u = subs[t.sub]; drawCalls++; plat_draw(u.page, u.x, u.y, u.w, u.h, px * HS, py * HS, 0.5f * u.w, 0.f, S, 1.f, 0); } }
		else activeDraw(g.infoText.c_str(), px, py, 0.5f, 0.f, S, TXT); // (the text is scaled in x only by the original: uniform here)
		py += infoH + lineHeight * 0.5f;
		float x3 = -ctlW / 2.f;
		for (const BCtl &c : g.ctl) {
			const GuiTex *t = nullptr; float pad = 8.f;
			if (c.kind == 0) t = &birdButton(c.v); else if (c.kind == 1) t = &btGuiDir[assists().MirrorMode ? ((2 - c.v / 3) * 3 + c.v % 3) : c.v]; /* MirrorMode: val4.X = -val4.X */ else if (c.kind == 3) { t = &c.tex; pad = 0.f; }
			if (t) {
				x3 += pad;
				if (t->sub >= 0) { const Sub &u = subs[t->sub]; drawCalls++; plat_draw(u.page, u.x, u.y, u.w, u.h, px * HS, py * HS, (-x3 / t->fw) * u.w, 0.5f * u.h, S, 1.f, 0); } // MTexture.Draw(position, origin (-x, Height / 2), White, (Scale, 1))
				x3 += t->fw + pad;
			} else {
				float w, h; activeMeasure(c.text.c_str(), w, h);
				float jx = -x3 / w;
				activeDraw(c.text.c_str(), px + 1.f, py + 2.f, jx, 0.5f, S, TXT);
				activeDraw(c.text.c_str(), px + 1.f, py - 2.f, jx, 0.5f, S, WHITE);
				x3 += w + 1.f;
			}
		}
	}
	plat_ui(false); uiHires = false;
}
void birdGuiRender(float cx, float cy) { for (const BirdGui &g : bgui) bnpGuiRender(g, cx, cy); }
void birdDraw(const Ent &e, float cx, float cy) {
	if (e.removed) return;
	Bnp &b = bnp[(size_t)e.aux];
	b.spr.scx = (float)b.facing; b.spr.px = 0; b.spr.py = 0;
	b.spr.render(e.fx, e.fy, cx, cy, 0, 1); // front pass; Sprite "bird", Origin (16, 24)
	if (e.visible) lightingAdd(e.fx, e.fy - 8.f, 0xFFFFFFFFu, 1.f, 8.f, 32.f); // Light = VertexLight((0, -8), White, 1, 8, 32)
}

// ================================================= ForsakenCitySatellite (Depth 8999 back pass, the CodeBirds Depth 0)
// Ent: aux = sats slot, d.nx/ny = birdFlyPosition (node 0), d.tiles = gemSpawnPosition (node 1) as int16 pairs.
static const char *SAT_CODE[6] = {"U", "L", "DR", "UR", "L", "UL"};
static const char *SAT_UNIQUE[5] = {"U", "L", "DR", "UR", "UL"}; // uniqueCodes: the distinct codes in order of first appearance
std::deque<SatData> sats;
SData satBirdData, satNoiseData; static bool satDataInit = false;
static uint32_t satColor(int code) { // Colors: U f0f0f0, L 9171f2, DR 0a44e0, UR b32d00, UL ffcd37
	static const uint32_t c[5] = {0xf0f0f0ffu, 0x9171f2ffu, 0x0a44e0ffu, 0xb32d00ffu, 0xffcd37ffu};
	return c[code];
}
static int satCodeIndex(const char *code) { for (int k = 0; k < 5; k++) if (!strcmp(SAT_UNIQUE[k], code)) return k; return 0; }
static uint32_t satLerpColor(uint32_t a, uint32_t b, float t) { // Color.Lerp: per-channel (byte)MathHelper.Lerp
	t = fminf(fmaxf(t, 0.0f), 1.0f);
	uint32_t o = 0;
	for (int s = 24; s >= 0; s -= 8) {
		float av = (float)((a >> s) & 255), bv = (float)((b >> s) & 255);
		o |= (uint32_t)(int)(av + (bv - av) * t) << s;
	}
	return o;
}
static void satNorm(float &x, float &y, float len = 1.0f) { // SafeNormalize(length) (zero stays zero)
	float l = sqrtf(x * x + y * y);
	if (l == 0) { x = 0; y = 0; return; }
	x = x / l * len; y = y / l * len;
}
static void satV2Approach(float &x, float &y, float tx, float ty, float maxMove) { // Calc.Approach(Vector2, Vector2, maxMove)
	if (maxMove == 0 || (x == tx && y == ty)) return;
	float dx = tx - x, dy = ty - y, l = sqrtf(dx * dx + dy * dy);
	if (l < maxMove) { x = tx; y = ty; return; }
	x += dx / l * maxMove; y += dy / l * maxMove;
}

static Coro cbAimless(int s, int k) { // AimlessFlightRoutine
	CodeBird &c = sats[(size_t)s].b[k];
	c.sx = c.sy = 0;
	while (true) {
		float ang = birdRandF() * 6.2831855f, len = 16.0f + birdRandF() * 40.0f; // Calc.AngleToVector(NextFloat(2PI), 16 + NextFloat(40))
		float tx = c.ox + cosf(ang) * len, ty = c.oy + sinf(ang) * len;
		float reset = 0;
		while (reset < 1.0f) {
			float dx = tx - c.x, dy = ty - c.y;
			if (sqrtf(dx * dx + dy * dy) > 8.0f) {
				float nx = dx, ny = dy; satNorm(nx, ny);
				c.sx += nx * 420.0f * DT; c.sy += ny * 420.0f * DT;
				if (sqrtf(c.sx * c.sx + c.sy * c.sy) > 90.0f) satNorm(c.sx, c.sy, 90.0f);
				c.x += c.sx * DT; c.y += c.sy * DT;
				reset += DT;
				if (birdSign(nx) != 0) c.spr.scx = (float)birdSign(nx);
				co_await waitFrame();
				continue;
			}
			break;
		}
	}
}
static Coro cbDash(int s, int k) { // DashRoutine
	CodeBird &c = sats[(size_t)s].b[k];
	for (float t = 0.25f; t > 0.0f; t -= DT) {
		satV2Approach(c.sx, c.sy, 0, 0, 200.0f * DT);
		c.x += c.sx * DT; c.y += c.sy * DT;
		co_await waitFrame();
	}
	float fx = c.x, fy = c.y, tx = c.ox + c.dx * 8.0f, ty = c.oy + c.dy * 8.0f;
	if (birdSign(tx - fx) != 0) c.spr.scx = (float)birdSign(tx - fx);
	for (float t = 0.0f; t < 1.0f; t += DT * 1.5f) {
		float e = easeCubeInOut(t);
		c.x = fx + (tx - fx) * e; c.y = fy + (ty - fy) * e;
		co_await waitFrame();
	}
	c.x = tx; c.y = ty;
	co_await waitSeconds(0.2f);
	if (c.dx != 0.0f) c.spr.scx = (float)birdSign(c.dx);
	c.sx = c.dx * 300.0f; c.sy = c.dy * 300.0f; // (Displacement burst: missing)
	for (float t = 0.4f; t > 0.0f; t -= DT) { // (ParticlesBG streak while t > 0.1 on the 0.02 interval: missing)
		satV2Approach(c.sx, c.sy, 0, 0, 800.0f * DT);
		c.x += c.sx * DT; c.y += c.sy * DT;
		co_await waitFrame();
	}
	co_await waitSeconds(0.4f);
	coros[c.co].replace(cbAimless(s, k));
}
static Coro cbTransform(int s, int k, float duration) { // TransformRoutine (the heart image is missing; its Scale drives the sprite squash)
	CodeBird &c = sats[(size_t)s].b[k];
	uint32_t from = c.color, to = 0xffffffffu;
	float tx = c.ox, ty = c.oy;
	c.heartScale = 0;
	for (float t = 0.0f; t < 1.0f; t += DT / duration) {
		float vx = tx - c.x, vy = ty - c.y; satNorm(vx, vy);
		c.sx += 400.0f * vx * DT; c.sy += 400.0f * vy * DT;
		float num = fmaxf(20.0f, (1.0f - t) * 200.0f);
		if (sqrtf(c.sx * c.sx + c.sy * c.sy) > num) satNorm(c.sx, c.sy, num);
		c.x += c.sx * DT; c.y += c.sy * DT;
		c.color = satLerpColor(from, to, t);
		c.heartScale = fmaxf(0.0f, (t - 0.75f) * 4.0f);
		if (vx != 0.0f) c.spr.scx = fabsf(c.spr.scx) * (float)birdSign(vx);
		c.spr.scx = (float)birdSign(c.spr.scx) * (1.0f - c.heartScale);
		c.scaleY = 1.0f - c.heartScale;
		co_await waitFrame();
	}
}
static void satBirdUpdate(int s, int k) { // CodeBird.Update
	CodeBird &c = sats[(size_t)s].b[k];
	if (c.removed || c.co < 0) return;
	c.timer += DT;
	c.spr.py = sinf(c.timer * 2.0f);
	c.spr.update(DT);
	coros[c.co].update();
}
static Coro satPulse(int i) { // PulseRoutine
	SatData &d = sats[(size_t)BN(i).aux];
	int s = BN(i).aux;
	d.pulseVis = false;
	while (d.enabled) {
		co_await waitSeconds(2.0f);
		for (int k = 0; k < 6; k++) {
			if (!d.enabled) break;
			d.pulseCol = satColor(satCodeIndex(SAT_CODE[k])); d.pulseVis = true;
			{ const char *c = SAT_CODE[k]; const char *snd = !strcmp(c, "U") ? "white" : !strcmp(c, "L") ? "purple" : !strcmp(c, "DR") ? "blue" : !strcmp(c, "UR") ? "red" : "yellow"; // Sounds[Code[i]]
			  char p[80]; snprintf(p, sizeof p, "event:/game/01_forsaken_city/console_%s", snd); Audio::Play(p, (float)BN(i).d.x + 8.f, (float)BN(i).d.y + 8.f); }
			co_await waitSeconds(0.5f);
			d.pulseVis = false;
			Audio::Play(k < 5 ? "event:/game/01_forsaken_city/console_static_short" : "event:/game/01_forsaken_city/console_static_long", (float)BN(i).d.x + 8.f, (float)BN(i).d.y + 8.f);
			co_await waitSeconds(0.2f);
		}
		if (d.enabled) Audio::PlayDelayed("event:/game/01_forsaken_city/birdbros_thrust", 1.1f, d.flyX, d.flyY); // Alarm(1.1 s): birdThrustSfx
		for (int n = 5; --n > 0;) { int v = d.order[n]; int idx = birdRandInt(n + 1); d.order[n] = d.order[idx]; d.order[idx] = v; } // birds.Shuffle()
		for (int k = 0; k < 5; k++) {
			if (d.enabled) {
				coros[d.b[d.order[k]].co].replace(cbDash(s, d.order[k])); // CodeBird.Dash: routine.Replace(DashRoutine())
				co_await waitSeconds(0.02f);
			}
		}
	}
	d.pulseVis = false;
}
static Coro satUnlock(int i) { // UnlockGem
	int s = BN(i).aux;
	SatData &d = sats[(size_t)s];
	sessFlags.insert("unlocked_satellite");
	Audio::Play("event:/game/01_forsaken_city/birdbros_finish", d.flyX, d.flyY); // birdFinishSfx
	Audio::EntSource(i * 8 + 1, (float)BN(i).d.x + 8.f, (float)BN(i).d.y + 8.f).Play("event:/game/01_forsaken_city/console_static_loop"); // staticLoopSfx
	d.enabled = false;
	co_await waitSeconds(0.25f);
	co_await waitFrame(); // (level.Displacement.Clear(): no displacement bursts to clear)
	Audio::EntSource(i * 8, d.flyX, d.flyY).Stop(); // birdFlyingSfx.Stop()
	levelFrozen = true; d.frozenTag = true; // Level.Frozen = true; Tag = FrozenUpdate
	d.bloomAlpha = 0; d.unlockBloom = true;
	for (int k = 0; k < 5; k++) { // foreach bird: Transform(3f)
		d.b[k].frozenTag = true;
		coros[d.b[k].co].replace(cbTransform(s, k, 3.0f));
	}
	while (d.bloomAlpha < 1.0f) { d.bloomAlpha += DT / 3.0f; co_await waitFrame(); }
	co_await waitSeconds(0.25f);
	for (int k = 0; k < 5; k++) d.b[k].removed = true; // bird.RemoveSelf() (feather burst: missing)
	{ // new HeartGem(birdFlyPosition) { Tag = FrozenUpdate }
		Ent h{}; h.type = E_HEART; h.d.type = E_HEART; h.x = (int)d.flyX; h.y = (int)d.flyY; h.w = h.h = 0; h.counter = 0; h.collidable = false;
		h.roomIdx = curRoom; h.entIdx = (int)ents.size();
		d.heartEnt = (int)ents.size(); ents.push_back(h);
	}
	co_await waitFrame();
	co_await waitSeconds(0.85f);
	float bx = d.flyX, by = d.flyY, ex = d.gemX, ey = d.gemY, cx = (bx + ex) / 2.0f, cy = (by + ey) / 2.0f - 64.0f; // SimpleCurve(gem.Position, gemSpawnPosition, mid + (0,-64))
	for (float t = 0.0f; t < 1.0f; t += DT) {
		co_await waitFrame();
		float p = easeCubeInOut(t), n = 1.0f - p;
		ents[(size_t)d.heartEnt].x = (int)nearbyintf(n * n * bx + 2.0f * n * p * cx + p * p * ex);
		ents[(size_t)d.heartEnt].y = (int)nearbyintf(n * n * by + 2.0f * n * p * cy + p * p * ey);
	}
	co_await waitSeconds(0.5f);
	levelFrozen = false; // particles.RemoveSelf(); Remove(bloom); level.Frozen = false
}

void satelliteLoad(Ent &e) {
	int idx = (int)ents.size();
	if (!satDataInit) {
		satDataInit = true;
		satBirdData.id = "codeBird"; satBirdData.jx = satBirdData.jy = 0.5f; // sprite.CenterOrigin()
		SAnim fly; fly.id = "fly"; fly.delay = 0.08f; fly.loop = true; // AddLoop("fly", "flap", 0.08f)
		fly.frames.push_back(findSub("scenery/flutterbird/flap00")); fly.frames.push_back(findSub("scenery/flutterbird/flap01"));
		satBirdData.anims.push_back(fly);
		satNoiseData.id = "computerScreenNoise"; // AddLoop("static", "", 0.05f)
		SAnim st; st.id = "static"; st.delay = 0.05f; st.loop = true;
		for (int n = 0; n < 3; n++) { char nm[64]; snprintf(nm, sizeof nm, "objects/citysatellite/computerScreenNoise%02d", n); st.frames.push_back(findSub(nm)); }
		satNoiseData.anims.push_back(st);
	}
	SatData d;
	d.flyX = (float)e.d.nx; d.flyY = (float)e.d.ny;
	d.gemX = e.d.tiles.size() >= 2 ? (float)(int16_t)e.d.tiles[0] : d.flyX; d.gemY = e.d.tiles.size() >= 2 ? (float)(int16_t)e.d.tiles[1] : d.flyY;
	d.sDish = findSub("objects/citysatellite/dish"); d.sLight = findSub("objects/citysatellite/light");
	d.sComputer = findSub("objects/citysatellite/computer"); d.sScreen = findSub("objects/citysatellite/computerscreen");
	d.sShine = findSub("objects/citysatellite/computerscreenShine");
	d.noise.data = &satNoiseData; d.noise.play("static");
	d.enabled = !sess.heart && !hasFlag("unlocked_satellite"); // Added()
	d.pendingGem = !sess.heart && hasFlag("unlocked_satellite"); // HeartGem at gemSpawnPosition (queued for after the update pass)
	e.aux = (int)sats.size(); sats.push_back(d);
	int s = e.aux;
	SatData &sd = sats.back();
	e.w = e.h = 0; e.collidable = false; e.visible = true;
	e.co3 = -1;
	sd.coPulse = coroAlloc(); coros[sd.coPulse].start(satPulse(idx)); // Add(new Coroutine(PulseRoutine()))
	if (sd.enabled) Audio::EntSource(idx * 8, sd.flyX, sd.flyY).Play("event:/game/01_forsaken_city/birdbros_fly_loop"); // Added: birdFlyingSfx
	else Audio::EntSource(idx * 8 + 1, (float)e.d.x + 8.f, (float)e.d.y + 8.f).Play("event:/game/01_forsaken_city/console_static_loop"); // staticLoopSfx
	if (sd.enabled) {
		for (int k = 0; k < 5; k++) { // new CodeBird(birdFlyPosition, uniqueCode) per distinct code
			CodeBird &c = sd.b[k];
			c.spr.data = &satBirdData; c.spr.scx = c.spr.scy = 1; c.spr.play("fly");
			c.color = satColor(k);
			c.ox = c.x = sd.flyX; c.oy = c.y = sd.flyY;
			c.timer = birdRandF(); // private timer = Calc.Random.NextFloat()
			const char *cd = SAT_UNIQUE[k];
			c.dx = (float)(strchr(cd, 'L') ? -1 : (strchr(cd, 'R') ? 1 : 0));
			c.dy = (float)(strchr(cd, 'U') ? -1 : (strchr(cd, 'D') ? 1 : 0));
			satNorm(c.dx, c.dy);
			c.co = coroAlloc(); coros[c.co].start(cbAimless(s, k));
		}
	}
}
void satelliteUpdate(int i) { // ForsakenCitySatellite.Update (the dish components, then the pulse / unlock coroutines)
	if (BN(i).removed) return;
	SatData &d = sats[(size_t)BN(i).aux];
	d.noise.update(DT);
	if (d.coPulse >= 0) coros[d.coPulse].update();
	if (d.coUnlock >= 0) coros[d.coUnlock].update();
}
void birdOnDash() { // DashListener.OnDash(DashDir) (Player.CallDashEvents)
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_BIRDGEM || ents[i].removed) continue;
		SatData &d = sats[(size_t)ents[i].aux];
		std::string text;
		if (player.dashDirY < 0) text = "U"; else if (player.dashDirY > 0) text = "D";
		if (player.dashDirX < 0) text += "L"; else if (player.dashDirX > 0) text += "R";
		d.inputs.push_back(text);
		if (d.inputs.size() > 6) d.inputs.erase(d.inputs.begin());
		if (d.inputs.size() == 6) {
			bool flag = true;
			for (int k = 0; k < 6; k++) if (d.inputs[(size_t)k] != SAT_CODE[k]) flag = false;
			if (flag && camX + 32.0f < d.gemX && d.enabled) { // Add(new Coroutine(UnlockGem()))
				d.coUnlock = coroAlloc(); coros[d.coUnlock].start(satUnlock((int)i));
			}
		}
	}
}
void birdsPostUpdate() { // after updateEntities(false): the Depth 0 CodeBirds, then the queued HeartGem spawn (no ents.push_back mid-pass)
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_BIRDGEM || ents[i].removed) continue;
		int s = ents[i].aux;
		for (int k = 0; k < 5; k++) satBirdUpdate(s, k);
		SatData &d = sats[(size_t)s];
		if (d.pendingGem) { // ForsakenCitySatellite.Added: unlocked, gem not yet taken -> HeartGem(gemSpawnPosition)
			d.pendingGem = false;
			Ent h{}; h.type = E_HEART; h.d.type = E_HEART; h.x = (int)d.gemX; h.y = (int)d.gemY; h.w = h.h = 0; h.counter = 0; h.collidable = false;
			h.roomIdx = curRoom; h.entIdx = (int)ents.size();
			ents.push_back(h);
			return;
		}
	}
}
void birdsFrozenUpdate() { // Level.Frozen: only the FrozenUpdate entities run (the satellite after UnlockGem, its transformed CodeBirds)
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_BIRDGEM || ents[i].removed) continue;
		int s = ents[i].aux;
		if (!sats[(size_t)s].frozenTag) continue;
		satelliteUpdate((int)i);
		for (int k = 0; k < 5; k++) if (sats[(size_t)s].b[k].frozenTag) satBirdUpdate(s, k);
	}
}
void satelliteDraw(const Ent &e, float cx, float cy, bool front) {
	SatData &d = sats[(size_t)e.aux];
	if (!front) { // the images in add order: dish, pulse, computer, computerScreen, noise, shine (textures arrive with the next atlas regen)
		float px = (float)e.d.x - cx, py = (float)e.d.y - cy;
		auto img = [&](int s, float ox, float oy, float jx, float jy, uint32_t tint) {
			if (s < 0) return;
			const Sub &u = subs[(size_t)s];
			drawSub(s, floorf(px + ox), floorf(py + oy), (float)u.w * jx, (float)u.h * jy, 1, 1, tint);
		};
		img(d.sDish, 0, 0, 0.5f, 1.0f, 0);
		if (d.pulseVis) img(d.sLight, 0, 0, 0.5f, 1.0f, d.pulseCol);
		img(d.sComputer, 8, 8, 0, 0, 0);
		if (d.pulseVis) img(d.sScreen, 8, 8, 0, 0, d.pulseCol);
		else img(d.noise.curSub(), 8, 8, 0, 0, 0);
		img(d.sShine, 8, 8, 0, 0, 0);
		float wx = (float)e.d.x, wy = (float)e.d.y;
		if (d.pulseVis) bloomAdd(wx - 12.f, wy - 44.f, 1.f, 8.f); // pulseBloom((-12, -44), 1, 8)
		if (d.pulseVis) bloomAdd(wx + 32.f, wy + 20.f, 1.f, 8.f); // screenBloom((32, 20), 1, 8): Update copies pulseBloom.Visible after the coroutine ran
		if (d.unlockBloom) bloomAdd(d.flyX, d.flyY, d.bloomAlpha, 32.f); // UnlockGem: BloomPoint(birdFlyPosition - Position, Alpha, 32)
		return;
	}
	for (int k = 0; k < 5; k++) {
		CodeBird &c = d.b[k];
		if (c.removed || c.co < 0) continue;
		c.spr.scy = c.scaleY;
		c.spr.render(c.x, c.y, cx, cy, c.color, 1);
		if (c.heartScale > 0.f) { // TransformRoutine: Add(heartImage = Image(collectables/heartGem/shape)), CenterOrigin, Scale = (t - 0.75) * 4 (after the sprite, so on top)
			static int shape = -2; if (shape == -2) shape = findSub("collectables/heartGem/shape");
			if (shape >= 0) { const Sub &u = subs[(size_t)shape]; drawSub(shape, floorf(c.x - cx), floorf(c.y - cy), u.w / 2.f, u.h / 2.f, c.heartScale, c.heartScale); }
		}
	}
}
void birdsClear() { birdsClearBnp(); sats.clear(); } // per-room reset (kept at the loadRoomEntities clearDs call site)
