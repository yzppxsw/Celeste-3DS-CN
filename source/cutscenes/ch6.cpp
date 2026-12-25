// cutscenes/ch6.cpp - cutscenes: Reflection (CS06_*, NPC06_*). See CUTSCENES.md for the framework (cutscenes/runtime.cpp). Included after objects.cpp.
// Already elsewhere: CS06_BossIntro (entities/final_boss.cpp), CS06_BossEnd / CS06_Ending / NPC06_Granny_Ending (endings.cpp).
#include "game_internal.h"
 // tentacles.cpp
// Player.FlipInReflection is only ever set false in the original (CS05_Reflection1 / CS06_Reflection OnEnd), so it has nothing to port.

// ------------------------------------------------------------------ NPC06_Granny + CS06_Granny (the old lady on the way to the mirror; kind granny_06_intro = 21)
static int g6Next = 0, g6Running = 0; static bool g6FirstLaugh = false; // NPC06_Granny.cutsceneIndex; the index of the running CS06_Granny
static float g6X() { Actor *g = actorFind("granny06"); return g ? g->x : 0.f; }
static Coro g6ZoomIn() { // ZoomIn: Level.ZoomTo(Lerp(granny.Position, player.Position, 0.5) - Camera.Position + (0, -20), 2, 0.5)
	Actor *g = actorFind("granny06"); float gx = g ? g->x : (float)player.x, gy = g ? g->y : (float)player.y;
	co_await sub(csZoomTo((gx + (float)player.x) * 0.5f - camX, (gy + (float)player.y) * 0.5f - camY - 20.f, 2.f, 0.5f));
}
static Coro g6Laughs() {
	if (g6FirstLaugh) { g6FirstLaugh = false; co_await waitSeconds(0.5f); }
	if (Actor *g = actorFind("granny06")) g->spr.play("laugh");
	co_await waitSeconds(1.f);
}
static Coro g6StopLaughing() { if (Actor *g = actorFind("granny06")) g->spr.play("idle"); co_await waitSeconds(0.25f); }
static Coro g6MaddyWalksLeft() {
	co_await waitSeconds(0.1f); player.facing = -1;
	co_await sub(csPlayerWalkToExact(player.x - 8));
	co_await waitSeconds(0.1f);
}
static Coro g6MaddyWalksRight() {
	co_await waitSeconds(0.1f); player.facing = 1;
	co_await sub(csPlayerWalkToExact(player.x + 8));
	co_await waitSeconds(0.1f);
}
static Coro g6WaitABit() { co_await waitSeconds(0.8f); }
static Coro g6MaddyTurnsRight() { co_await waitSeconds(0.1f); player.facing = 1; co_await waitSeconds(0.1f); }
std::vector<std::function<Coro()>> g6Events() { // ZoomIn, Laughs, StopLaughing, MaddyWalksRight, MaddyWalksLeft, WaitABit, MaddyTurnsRight
	std::vector<std::function<Coro()>> v;
	v.push_back(g6ZoomIn); v.push_back(g6Laughs); v.push_back(g6StopLaughing); v.push_back(g6MaddyWalksRight); v.push_back(g6MaddyWalksLeft); v.push_back(g6WaitABit); v.push_back(g6MaddyTurnsRight);
	return v;
}
static Coro cs06Granny(int index) { // CS06_Granny.Cutscene
	player.setState(StDummy); player.forceCameraUpdate = true;
	if (index == 0) {
		co_await sub(csPlayerWalkTo(g6X() - 40.f));
		player.facing = 1; g6FirstLaugh = true;
		co_await sub(csSay("CH6_OLDLADY", g6Events()));
	} else {
		co_await sub(g6ZoomIn());
		co_await sub(csPlayerWalkTo(g6X() - 20.f));
		player.facing = 1;
		co_await sub(csSay(index == 1 ? "CH6_OLDLADY_B" : "CH6_OLDLADY_C"));
	}
	co_await sub(csZoomBack(0.5f));
}
static void cs06GrannyEnd(bool) { // CS06_Granny.OnEnd
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false;
	if (Actor *g = actorFind("granny06")) g->spr.play("idle");
	char f[24]; snprintf(f, sizeof f, "granny_%d", g6Running); csSetFlag(f);
}
static void g6OnTalk() { // NPC06_Granny.OnTalk: Scene.Add(new CS06_Granny(this, player, cutsceneIndex)); cutsceneIndex++
	g6Running = g6Next; g6Next++;
	csStart("CS06_Granny", cs06Granny(g6Running), cs06GrannyEnd);
}
bool g6PreTick() { // NPC06_Granny.Update (depth 1000: before the player): the first conversation starts when the player passes X - 60
	Actor *g = actorFind("granny06"); if (!g || player.dead) return false;
	if (g6Next == 0 && (float)player.x > g->x - 60.f) { g6OnTalk(); return true; }
	return false;
}
void g6RoomLoad() { // NPC06_Granny ctor + Added
	int n = firstEnt(E_CSNPC, 21); if (n < 0) return;
	Actor &g = actorAdd("granny", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, "granny06"); g.facing = -1; g.depth = 1000; g.spr.play("idle");
	Haha &h = hahaAdd((float)ents[(size_t)n].x + 8.f, (float)ents[(size_t)n].y - 4.f, "", false, 0.f, 0.f); h.setEnabled(false); hahaFollow.push_back({(int)hahas.size() - 1, "granny06"});
	g6Next = 0; for (;;) { char f[24]; snprintf(f, sizeof f, "granny_%d", g6Next); if (!csHasFlag(f)) break; g6Next++; }
	Talker &t = talkerAdd("granny06", -20, -8, 30, 8, [] { g6OnTalk(); });
	t.enabledFn = [] { return g6Next > 0 && g6Next < 3; }; // Talker.Enabled = cutsceneIndex > 0 && cutsceneIndex < 3
}

// ------------------------------------------------------------------ CS06_Reflection (EventTrigger "ch6_reflect": the first look in the mirror after the temple)
Coro cs06Reflection(float targetX) {
	player.setState(StDummy); player.forceCameraUpdate = true;
	co_await sub(csPlayerWalkToExact((int)targetX));
	co_await waitSeconds(0.1f);
	player.facing = 1;
	co_await waitSeconds(0.1f);
	co_await sub(csZoomTo(200.f, 90.f, 2.f, 1.f));
	co_await sub(csSay("CH6_REFLECT_AFTER"));
	co_await sub(csZoomBack(0.5f));
}
void cs06ReflectionEnd(bool) { csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false; csSetFlag("reflection"); }

// ------------------------------------------------------------------ CS06_BossMid (FinalBoss.Added in boss-14 while pattern 0 and the flag boss_mid is unset)
static Coro cs06BossMid() {
	player.setState(StDummy);
	co_await sub(csWaitPlayerGround());
	co_await sub(csPlayerWalkToExact(player.x + 20));
	co_await sub(csZoomTo(80.f, 110.f, 2.f, 0.5f));
	co_await sub(csSay("CH6_BOSS_MIDDLE"));
	co_await waitSeconds(0.1f);
	co_await sub(csZoomBack(0.4f));
}
static void cs06BossMidEnd(bool skipped) { // CS06_BossMid.OnEnd
	if (skipped && !player.dead) {
		const Room &r = map.rooms[curRoom];
		while (!player.onGroundAt(player.x, player.y) && player.y < r.bottom()) player.y++;
	}
	csPlayerRelease(); player.setState(StNormal);
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_FINALBOSS && !ents[i].removed) { fbOnPlayer((int)i, false); break; } // FindFirst<FinalBoss>()?.OnPlayer(null)
	csSetFlag("boss_mid");
}
void bossMidRoomLoad() {
	if (map.rooms[curRoom].name != "boss-14" || csHasFlag("boss_mid") || csRunning) return;
	for (const Ent &e : ents) if (e.type == E_FINALBOSS && !e.removed && (e.d.flags & 0xF) == 0) { csStart("CS06_BossMid", cs06BossMid(), cs06BossMidEnd); return; }
}

// ------------------------------------------------------------------ NPC06_Badeline_Crying + CS06_BossEnd (the end of the boss gauntlet, boss-20; kind badeline_06_crying = 17)
// The NPC's VertexLight((0, -6), White, 1, 24, 64) + BloomPoint((0, -6), 0, 16): the light rides the crying actor until the white one takes both over (TurnWhite / Disperse). Each orb has BloomPoint(0, 32) with Alpha = Ease.
static int bcNpc = -1; static bool bcStarted = false;
SoundSource bcLoop;                      // LoopingSfx: boss_idle_ground
static float bcWhiteAlpha = 0.f;                // white.Color alpha
std::vector<std::shared_ptr<BcOrb>> bcOrbs;
static void bcOrbStep(Actor &a, const std::shared_ptr<BcOrb> &op) {
	BcOrb &o = *op;
	if (o.mode == 0) { // FloatRoutine: Target is the orb's own anchor (o.toX/toY holds it)
		for (int guard = 0; guard < 4; guard++) {
			if (o.needTarget) { float an = decoRandFM((float)M_PI * 2.f); o.tx = o.toX + cosf(an) * (16.f + decoRandFM(40.f)); o.ty = o.toY + sinf(an) * (16.f + decoRandFM(40.f)); o.reset = 0.f; o.needTarget = false; }
			float dx = o.tx - o.x, dy = o.ty - o.y, d = sqrtf(dx * dx + dy * dy);
			if (d > 8.f && o.reset < 1.f) {
				o.vx += dx / d * 420.f * DT; o.vy += dy / d * 420.f * DT;
				float sp = sqrtf(o.vx * o.vx + o.vy * o.vy); if (sp > 90.f) { o.vx = o.vx / sp * 90.f; o.vy = o.vy / sp * 90.f; }
				o.x += o.vx * DT; o.y += o.vy * DT; o.reset += DT; o.ease = approach(o.ease, 1.f, DT * 4.f);
				break;
			}
			o.needTarget = true;
		}
	} else if (o.mode == 1) { // CircleRoutine(offset)
		float an = sceneTime * 2.f + o.offset;
		float tx = csPcx() + cosf(an) * 24.f, ty = csPcy() + sinf(an) * 24.f;
		o.cease = approach(o.cease, 1.f, DT * 2.f);
		float e = easeCubeInOut(o.cease);
		o.x = o.fromX + (tx - o.fromX) * e; o.y = o.fromY + (ty - o.fromY) * e;
	} else if (o.mode == 2) { // AbsorbRoutine
		if (o.p < 1.f) {
			float num = easeBigBackIn(o.p);
			o.x = o.fromX + (o.toX - o.fromX) * num; o.y = o.fromY + (o.toY - o.fromY) * num; o.ease = 0.2f + (1.f - num) * 0.8f;
			o.p += DT;
		}
	}
	a.x = o.x; a.y = o.y; a.scale = o.ease; a.visible = o.ease > 0.f;
	a.bmR = 32.f; a.bmA = o.ease; // Orb.Ease: Bloom.Alpha = ease
}
static void bcSetMode(const std::shared_ptr<BcOrb> &op, int mode, float offset = 0.f) { // Routine.Replace(...)
	BcOrb &o = *op; o.mode = mode; o.fromX = o.x; o.fromY = o.y; o.cease = 0.f; o.p = 0.f; o.offset = offset;
	if (mode == 2) { o.toX = csPcx(); o.toY = csPcy(); }
}
static Coro bcTurnWhite(float duration) { // TurnWhite
	float alpha = 0.f;
	while (alpha < 1.f) {
		alpha += DT / duration; bcWhiteAlpha = fminf(alpha, 1.f);
		if (Actor *c = actorFind("end6cry")) c->lgC = 0; // one entity, one light: the white actor carries it from here
		if (Actor *w = actorFind("end6white")) { w->alpha = bcWhiteAlpha; w->lgC = 0xFFFFFFFFu; w->lgY = -6.f; w->lgS = 24.f; w->lgE = 64.f; w->bmR = 16.f; w->bmA = bcWhiteAlpha; } // bloom.Alpha = alpha; VertexLight((0, -6), White, 1, 24, 64) + BloomPoint((0, -6), 0, 16)
		co_await waitFrame();
	}
	if (Actor *a = actorFind("end6cry")) a->visible = false; // Sprite.Visible = false
}
static Coro bcDisperse(float x, float y) { // Disperse
	float size = 1.f;
	while (bcOrbs.size() < 8) {
		float to = size - 0.125f;
		while (size > to) { if (Actor *w = actorFind("end6white")) { w->scale = size; w->lgA = w->bmA = size; } size -= DT; co_await waitFrame(); } // white.Scale / light.Alpha / bloom.Alpha = size
		auto orb = std::make_shared<BcOrb>(); orb->x = x; orb->y = y; orb->toX = x - 16.f; orb->toY = y - 40.f; // Orb ctor at Position, Target = Position + (-16, -40)
		static int orbSub = -2; if (orbSub == -2) orbSub = findSub("characters/badeline/orb");
		Actor &a = actorAdd("badeline", x, y, "end6orb"); a.spr.data = nullptr; a.img = orbSub; a.imgJx = a.imgJy = 0.5f; a.depth = -10001; a.scale = 0.2f; a.user = orb;
		std::shared_ptr<BcOrb> keep = orb; a.onUpdate = [keep](Actor &self) { bcOrbStep(self, keep); };
		bcOrbs.push_back(orb);
	}
	co_await waitSeconds(3.25f);
	int i = 0;
	for (auto &o : bcOrbs) { bcSetMode(o, 1, (float)i / 8.f * ((float)M_PI * 2.f)); i++; co_await waitSeconds(0.2f); }
	co_await waitSeconds(2.f);
	for (auto &o : bcOrbs) bcSetMode(o, 2);
	co_await waitSeconds(1.f);
}
static void bcRemoveOrbs() { for (Actor &a : actors) if (a.tag == "end6orb") a.dead = true; bcOrbs.clear(); }

struct Be6 { float fade = 0.f, pictureFade = 0.f, pictureGlow = 0.f, timer = 0.f; int picture = -1; bool waitKey = false; };
static Be6 be6;
void be6Hud() { // CS06_BossEnd.Render (HUD layer, 1920x1080 at 1/6)
	if (be6.fade <= 0.f) return;
	float cf = easeCubeOut(fminf(be6.fade, 1.f));
	rect(-2.f, -2.f, 324.f, 184.f, (uint32_t)(cf * 0.8f * 255.f)); // Color.Black * CubeOut(fade) * 0.8
	if (be6.picture >= 0 && be6.pictureFade > 0.f) {
		float num = easeCubeOut(fminf(be6.pictureFade, 1.f)), scale = 1.f + (1.f - num) * 0.025f;
		const Sub &u = subs[be6.picture]; plat_alpha = num;
		drawSubRot(be6.picture, 160.f, 90.f, u.w * 0.5f, u.h * 0.5f, scale, scale, 0.f);
		if (be6.pictureGlow > 0.f) {
			static int g[3] = {-2, -2, -2}; if (g[0] == -2) { g[0] = findSub("cs/hug-light2a"); g[1] = findSub("cs/hug-light2b"); g[2] = findSub("cs/hug-light2c"); }
			float ga = easeCubeOut(fminf(be6.pictureFade * be6.pictureGlow, 1.f));
			plat_alpha = ga; for (int k = 0; k < 3; k++) if (g[k] >= 0) drawSubRot(g[k], 160.f, 90.f, subs[g[k]].w * 0.5f, subs[g[k]].h * 0.5f, scale, scale, 0.f);
			plat_additive(true); plat_alpha = ga * ga; // the Additive pass: source alpha counts twice
			for (int k = 0; k < 3; k++) if (g[k] >= 0) drawSubRot(g[k], 160.f, 90.f, subs[g[k]].w * 0.5f, subs[g[k]].h * 0.5f, scale, scale, 0.f);
			plat_additive(false);
		}
		plat_alpha = 1.f;
		if (be6.waitKey) { int bt = findSub("tb/button"); if (bt >= 0) drawSub(bt, 1520.f / 6.f, (880.f + (fmodf(be6.timer, 1.f) < 0.25f ? 6.f : 0.f)) / 6.f, subs[bt].w / 2.f, subs[bt].h / 2.f); }
	}
}

static Coro be6StartMusic() { sessAudio.Music.SetEvent("event:/music/lvl6/badeline_acoustic"); sessAudio.Apply(); co_await waitSeconds(0.5f); }
static Coro be6PlayerHug() {
	if (Actor *bz = actorFind("end6cry")) csSideStart(csZoomTo(bz->x - camX, bz->y - 6.f - 24.f - camY, 2.f, 0.5f)); // badeline.Center + (0, -24) - Camera.Position (Center = Position + (0, -6))
	co_await waitSeconds(0.6f);
	if (Actor *bz = actorFind("end6cry")) co_await sub(csPlayerWalkToExact((int)bz->x - 10));
	player.facing = 1;
	co_await waitSeconds(0.25f);
	player.csPlay("hug"); // DummyAutoAnimate = false; Sprite.Play("hug")
	co_await waitSeconds(0.5f);
}
static Coro be6CalmDown() {
	Audio::SetParameter(Audio::currentAmbientEvent, "postboss", 0.f);
	bcLoop.Param("end", 1.f);
	co_await waitSeconds(0.5f);
	if (Actor *a = actorFind("end6cry")) a->spr.play("scaredTransition");
	if (FinalBossStarfield *sf = styBg.get<FinalBossStarfield>()) while (sf->alpha > 0.f) { sf->alpha -= DT; co_await waitFrame(); } // bossBg.Alpha -= dt
	co_await waitSeconds(1.5f);
}
std::vector<std::function<Coro()>> be6Events() { std::vector<std::function<Coro()>> v; v.push_back(be6StartMusic); v.push_back(be6PlayerHug); v.push_back(be6CalmDown); return v; }
static Coro be6PictureFade(float to, float duration = 1.f) {
	for (;;) { be6.pictureFade = approach(be6.pictureFade, to, DT / duration); if (be6.pictureFade == to) break; co_await waitFrame(); }
}
static Coro be6WaitForPress() { be6.waitKey = true; while (!csMenuIn.confirm) co_await waitFrame(); be6.waitKey = false; }
static Coro be6CenterCameraOnPlayer() { // the zoom focus slides to (Left + 580, Top + 124) - Camera.Position
	co_await waitSeconds(0.5f);
	const Room &r = map.rooms[curRoom];
	float fx = lvZoomFx, fy = lvZoomFy, tx = (float)(r.left() + 580) - camX, ty = (float)(r.top() + 124) - camY;
	for (float p = 0.f; p < 1.f; p += DT) { float e = easeSineInOut(p); lvZoomFx = fx + (tx - fx) * e; lvZoomFy = fy + (ty - fy) * e; co_await waitFrame(); }
}
static Coro cs06BossEnd() {
	Player &p = player;
	p.setState(StDummy);
	co_await sub(csWaitPlayerGround());
	p.facing = 1;
	co_await waitSeconds(1.f);
	sessAudio.Music.SetEvent("event:/music/lvl6/badeline_acoustic"); sessAudio.Apply();
	co_await sub(csSay("CH6_BOSS_ENDING", be6Events()));
	co_await waitSeconds(0.5f);
	while ((be6.fade += DT) < 1.f) co_await waitFrame();
	be6.picture = findSub("cs/hug1");
	Audio::Play("event:/game/06_reflection/hug_image_1");
	co_await sub(be6PictureFade(1.f));
	co_await sub(be6WaitForPress());
	Audio::Play("event:/game/06_reflection/hug_image_2");
	co_await sub(be6PictureFade(0.f, 0.5f));
	be6.picture = findSub("cs/hug2");
	co_await sub(be6PictureFade(1.f));
	co_await sub(be6WaitForPress());
	Audio::Play("event:/game/06_reflection/hug_image_3");
	while ((be6.pictureGlow += DT / 2.f) < 1.f) co_await waitFrame();
	co_await waitSeconds(0.2f);
	co_await sub(be6PictureFade(0.f, 0.5f));
	while ((be6.fade -= DT * 12.f) > 0.f) co_await waitFrame();
	sessAudio.Music.Param("levelup", 1.f); sessAudio.Apply();
	csSideStart(bcTurnWhite(1.f));
	co_await waitSeconds(0.5f);
	p.csPlay("idle");
	co_await waitSeconds(0.25f);
	co_await sub(csPlayerWalkToExact(p.x - 8, true));
	csSideStart(be6CenterCameraOnPlayer());
	{ float bx = (float)ents[(size_t)bcNpc].x, by = (float)ents[(size_t)bcNpc].y; co_await sub(bcDisperse(bx, by)); }
	csSetFlag("badeline_connection");
	csFlash();
	invDashes = 2; // level.Session.Inventory.Dashes = 2
	if (bcNpc >= 0 && bcNpc < (int)ents.size()) { ents[(size_t)bcNpc].removed = true; ents[(size_t)bcNpc].collidable = false; }
	if (Actor *a = actorFind("end6cry")) a->dead = true;
	if (Actor *a = actorFind("end6white")) a->dead = true;
	bcRemoveOrbs(); // NPC.Removed: the orbs go with it
	co_await waitSeconds(0.1f);
	{ Actor &fx = actorAdd("player_level_up", csPcx() - 0.f, (float)p.y, "levelup"); fx.depth = -1000000; fx.spr.play("levelUp"); // new LevelUpEffect(player.Position)
	  Audio::Play("event:/game/06_reflection/hug_levelup_text_in", (float)p.x, (float)p.y);
	  fx.onUpdate = [](Actor &s) { if (s.spr.finished) s.dead = true; }; }
	co_await waitSeconds(2.f);
	co_await sub(csZoomBack(0.5f));
}
static void cs06BossEndEnd(bool skipped) { // CS06_BossEnd.OnEnd
	csResetZoom(); csCamRelease();
	invDashes = 2;
	sessAudio.Music.SetEvent("event:/music/lvl6/badeline_acoustic");
	if (skipped) sessAudio.Music.Param("levelup", 2.f);
	sessAudio.Apply();
	if (skipped) { Actor &fx = actorAdd("player_level_up", csPcx(), (float)player.y, "levelup"); fx.depth = -1000000; fx.spr.play("levelUp"); fx.onUpdate = [](Actor &s) { if (s.spr.finished) s.dead = true; }; }
	player.csAuto();
	csPlayerRelease(); player.setState(StNormal);
	if (FinalBossStarfield *sf = styBg.get<FinalBossStarfield>()) sf->alpha = 0.f;
	if (bcNpc >= 0 && bcNpc < (int)ents.size()) { ents[(size_t)bcNpc].removed = true; ents[(size_t)bcNpc].collidable = false; }
	if (Actor *a = actorFind("end6cry")) a->dead = true;
	if (Actor *a = actorFind("end6white")) a->dead = true;
	bcRemoveOrbs();
	be6 = Be6(); bcLoop.Stop();
	csSetFlag("badeline_connection");
	bcNpc = -1;
}
static void be6Tick() { be6.timer += DT; } // CS06_BossEnd.Update: timer += dt
void bcRoomLoad() { // NPC06_Badeline_Crying ctor + Awake
	bcLoop.Stop(); bcStarted = false; bcNpc = -1; be6 = Be6(); bcOrbs.clear(); bcWhiteAlpha = 0.f;
	int n = firstEnt(E_CSNPC, 17); if (n < 0) return;
	if (csHasFlag("badeline_connection")) { // Awake: the flag is already set -> the starfield fades out, the tentacles go, the NPC removes itself
		if (FinalBossStarfield *sf = styBg.get<FinalBossStarfield>()) sf->alpha = 0.f;
		tentaclesRemoveAll();
		ents[(size_t)n].removed = true; ents[(size_t)n].collidable = false;
		return;
	}
	float x = (float)ents[(size_t)n].x, y = (float)ents[(size_t)n].y;
	Actor &a = actorAdd("badeline_boss", x, y, "end6cry"); a.spr.play("scaredIdle"); a.depth = 1000;
	a.lgC = 0xFFFFFFFFu; a.lgY = -6.f; a.lgS = 24.f; a.lgE = 64.f;
	static int whiteSub = -2; if (whiteSub == -2) whiteSub = findSub("characters/badelineBoss/calm_white");
	Actor &w = actorAdd("badeline_boss", x, y, "end6white"); w.spr.data = nullptr; w.img = whiteSub; w.depth = 1000; w.alpha = 0.f;
	if (a.spr.data) { w.imgJx = a.spr.data->jx; w.imgJy = a.spr.data->jy; } // white.Origin = Sprite.Origin
	bcLoop.ownX = x; bcLoop.ownY = y; bcLoop.Play("event:/char/badeline/boss_idle_ground");
}
bool bcPreTick() { // NPC06_Badeline_Crying.Update (depth 1000: before the player): the player passes X - 32
	bcLoop.Update();
	if (bcStarted || csHasFlag("badeline_connection") || player.dead) return false;
	int n = firstEnt(E_CSNPC, 17); if (n < 0) return false;
	if ((float)player.x <= (float)ents[(size_t)n].x - 32.f) return false;
	bcStarted = true; bcNpc = n; be6 = Be6();
	csStart("CS06_BossEnd", cs06BossEnd(), cs06BossEndEnd); csPostStep = be6Tick;
	return true;
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCh6Hooks() {
	csAddPreHook(g6PreTick);
	csAddRoomHook(g6RoomLoad);
	csAddEvent("ch6_reflect", [](Ent &e) {
	if (csHasFlag("reflection") || csRunning) return;
	csStart("CS06_Reflection", cs06Reflection((float)e.x + (float)e.w * 0.5f - 5.f), cs06ReflectionEnd); // base.Center.X - 5
	});
	csAddRoomHook(bossMidRoomLoad);
	csHudHooks.push_back(be6Hud);
	csAddRoomHook(bcRoomLoad);
	csAddPreHook(bcPreTick);
}
