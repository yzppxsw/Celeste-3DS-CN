// cutscenes/ch4_gondola.cpp - NPC04_Theo + CS04_Gondola (Celeste/NPC04_Theo.cs, CS04_Gondola.cs): the end of Golden Ridge. Theo waits at the gondola; when Madeline walks up he falls
// off the ledge, they ride the gondola, Madeline has a panic attack (BurstTentacles, BreathingMinigame) and the chapter ends with the selfie.
// Distort.Anxiety: cutscenes/effects.cpp. Not modelled: Level.NextColorGrade("panicattack") / SnapColorGrade, the Input.Rumble calls.
#include "game_internal.h"

Cs04State gdl;

static Actor *gdlTheo() { return actorFind("theo04"); }
void levelRegisterAreaComplete() { for (FBerry &b : berries) if (b.following) berryCollect(b); } // Level.RegisterAreaComplete: the following strawberries are collected
static float gdlLevelLeft() { return (float)map.rooms[curRoom].left(); }

static Coro gdlPanCamera(float tx, float ty, float duration, EaseFn ease = easeCubeInOut) { // CS04_Gondola.PanCamera
	csCamFree = true; float fx = camX, fy = camY;
	for (float t = 0.f; t < 1.f; t += DT / duration) { co_await waitFrame(); float e = ease(fminf(t, 1.f)); camX = fx + (tx - fx) * e; camY = fy + (ty - fy) * e; }
}
static Coro gdlMovePlayerOnGondola(float x) {
	player.csPlay("walk");
	player.facing = (int)sgn(x - gdl.playerXOffset);
	while (gdl.playerXOffset != x) { gdl.playerXOffset = approach(gdl.playerXOffset, x, 48.f * DT); co_await waitFrame(); }
	player.csPlay("idle");
}
static Coro gdlMoveTheoOnGondola(float x, bool changeFacing = true) {
	Actor *t = gdlTheo(); if (t) t->spr.play("walk");
	if (changeFacing && t) t->facing = (int)sgn(x - gdl.theoXOffset);
	while (gdl.theoXOffset != x) { gdl.theoXOffset = approach(gdl.theoXOffset, x, 48.f * DT); co_await waitFrame(); }
	if ((t = gdlTheo())) t->spr.play("idle");
}
static void gdlBurstTentacles(int layer, float dist, float from = 200.f) { // BurstTentacles(layer, dist, from)
	float cx = camX + 160.f, cy = camY + 90.f;
	std::vector<std::pair<float, float>> a, b;
	a.push_back({cx - from, cy}); a.push_back({cx - 800.f, cy});
	b.push_back({cx + from, cy}); b.push_back({cx + 800.f, cy});
	ReflTent *l = tentacleCreate(0.f, 0, layer, a); l->snap(); l->nodes[0] = {cx - dist, cy};
	ReflTent *r = tentacleCreate(0.f, 0, layer, b); r->snap(); r->nodes[0] = {cx + dist, cy};
	gdl.tentacles.push_back(l); gdl.tentacles.push_back(r);
}
static void gdlMoveGondolaTowards(float percent) {
	float dx = gnd.startX - gnd.destX, dy = gnd.startY - gnd.destY, num = sqrtf(dx * dx + dy * dy);
	gdl.gondolaSpeed = approach(gdl.gondolaSpeed, 64.f, 120.f * DT);
	gdl.gondolaPercent = approach(gdl.gondolaPercent, percent, gdl.gondolaSpeed / num * DT);
	gondolaSetPosition(gnd.startX + (gnd.destX - gnd.startX) * gdl.gondolaPercent, gnd.startY + (gnd.destY - gnd.startY) * gdl.gondolaPercent); // .Floor()
	camX = gondolaX() - 160.f; camY = gondolaY() - 120.f; // Level.Camera.Position = gondola.Position + (-160, -120)
}
static void gdlUpdate() { // CS04_Gondola.Update (after the cutscene's Coroutine)
	gdl.moveLoopSfx.ownX = gdl.haltLoopSfx.ownX = gondolaX(); gdl.moveLoopSfx.ownY = gdl.haltLoopSfx.ownY = gondolaY(); // moveLoopSfx.Position = gondola.Position
	gdl.moveLoopSfx.Update(); gdl.haltLoopSfx.Update();
	if (gdl.gondolaState == GS_MovingToCenter) {
		gdlMoveGondolaTowards(0.5f);
		if (gdl.gondolaPercent >= 0.5f) gdl.gondolaState = GS_InCenter;
	} else if (gdl.gondolaState == GS_InCenter) {
		float vx = gnd.destX - gondolaX(), vy = gnd.destY - gondolaY(), l = sqrtf(vx * vx + vy * vy); if (l > 0.f) { vx /= l; vy /= l; }
		vx *= gdl.gondolaSpeed; vy *= gdl.gondolaSpeed;
		if (gdl.loopingCloud) { gdl.loopingCloud->camOffX += vx * DT; gdl.loopingCloud->camOffY += vy * DT; gdl.loopingCloud->loopY = true; }
		if (gdl.windSnowFg && gdl.loopingCloud) { gdl.windSnowFg->camOffX = gdl.loopingCloud->camOffX; gdl.windSnowFg->camOffY = gdl.loopingCloud->camOffY; }
	} else if (gdl.gondolaState != GS_Stopped) {
		if (gdl.gondolaState == GS_Shaking) {
			windX = -400.f; // Level.Wind.X
			if (gdl.shakeTimer <= 0.f && (gnd.rot == 0.f || gnd.rot < -0.25f)) { gdl.shakeTimer = 1.f; gnd.rotSpeed = 0.5f; }
			gdl.shakeTimer -= DT;
		} else if (gdl.gondolaState == GS_MovingToEnd) {
			gdlMoveGondolaTowards(1.f);
			if (gdl.gondolaPercent >= 1.f) gdl.gondolaState = GS_Stopped;
		}
	}
	if (gdl.loopingCloud && !gdl.loopingCloud->loopY && camY + 180.f < gdl.loopCloudsAt) gdl.loopingCloud->loopY = true; // Level.Camera.Bottom < LoopCloudsAt
	if (gdl.autoSnap) {
		Actor *t = gdlTheo(); float x, y;
		if (t) { gondolaGetRotatedFloorPositionAt(gdl.theoXOffset, 52.f, &x, &y); t->x = x; t->y = y; }
		gondolaGetRotatedFloorPositionAt(gdl.playerXOffset, 52.f, &x, &y); player.x = (int)floorf(x); player.y = (int)floorf(y); player.remX = player.remY = 0.f;
		if (gdl.evil) if (Actor *e = bdActor()) { gondolaGetRotatedFloorPositionAt(-24.f, 20.f, &x, &y); e->x = x; e->y = y; }
	}
}

// ------------------------------------------------------------------ the dialogue events (CH4_GONDOLA)
static Coro gdlTheoScaleTween() { // Tween(Oneshot, linear, 2 s): Sprite.Scale lerps (1.3, 0.8) -> (1, 1)
	for (float t = 0.f; t < 2.f;) { t += DT; float p = fminf(t / 2.f, 1.f); if (Actor *a = gdlTheo()) { a->scale = 1.3f + (1.f - 1.3f) * p; a->scaleY = 0.8f + (1.f - 0.8f) * p; } co_await waitFrame(); }
}
static Coro gdlEnterTheo() {
	player.facing = -1;
	co_await waitSeconds(0.2f);
	Actor *theo = gdlTheo(); if (!theo) co_return;
	co_await sub(gdlPanCamera(gdlLevelLeft(), theo->y - 90.f, 1.f));
	theo->visible = true;
	float theoStartX = theo->x;
	co_await sub(csActorMoveTo(*theo, theoStartX + 35.f, theo->y, true, 48.f, "walk", "idle"));
	co_await waitSeconds(0.6f);
	co_await sub(csActorMoveTo(*theo, theoStartX + 60.f, theo->y, true, 48.f, "walk", "idle"));
	Audio::Play("event:/game/04_cliffside/gondola_theo_fall", theo->x, theo->y);
	theo->spr.play("idleEdge");
	co_await waitSeconds(1.f);
	theo->spr.play("falling"); theo->x += 4.f; theo->depth = -10010;
	float speed = 80.f;
	while (theo->y < (float)player.y) { theo->y += speed * DT; speed += 120.f * DT; co_await waitFrame(); }
	levelDirectionalShake(0.f, 1.f);
	theo->y = (float)player.y; theo->spr.play("hitGround"); theo->spr.rate = 0.f; theo->depth = 1000; theo->scale = 1.3f; theo->scaleY = 0.8f;
	co_await waitSeconds(0.5f);
	csSideStart(gdlTheoScaleTween());
	co_await sub(gdlPanCamera(gdlLevelLeft(), theo->y - 120.f, 1.f));
	co_await waitSeconds(0.6f);
}
static Coro gdlCheckOnTheo() { co_await sub(csPlayerWalkTo(gondolaX() - 18.f)); }
static Coro gdlGetUpTheo() {
	co_await waitSeconds(1.4f);
	Actor *theo = gdlTheo(); if (!theo) co_return;
	Audio::Play("event:/game/04_cliffside/gondola_theo_recover", theo->x, theo->y);
	theo->spr.rate = 1.f; theo->spr.play("recoverGround");
	co_await waitSeconds(1.6f);
	co_await sub(csActorMoveTo(*theo, gondolaX() - 50.f, (float)player.y, true, 48.f, "walk", "idle"));
	co_await waitSeconds(0.2f);
}
static Coro gdlLookAtLever() {
	Actor *theo = gdlTheo(); if (!theo) co_return;
	co_await sub(csActorMoveTo(*theo, gondolaX() + 7.f, theo->y, true, 48.f, "walk", "idle"));
	player.facing = 1; theo->facing = -1;
}
static Coro gdlBackdropSetup() {
	Parallax *lp = new Parallax, *bp = new Parallax; // new Parallax(GFX.Game["bgs/04/bgCloudLoop"]) / ["bgs/04/bgCloud"], appended to Level.Background
	lp->sub = findSub("bgs/04/bgCloudLoop"); lp->name = "bgs/04/bgCloudLoop"; bp->sub = findSub("bgs/04/bgCloud"); bp->name = "bgs/04/bgCloud";
	lp->loopX = bp->loopX = true; lp->loopY = bp->loopY = false;
	lp->renderer = bp->renderer = &styBg;
	float lh = lp->sub >= 0 ? (float)subs[lp->sub].h : 0.f, bh = bp->sub >= 0 ? (float)subs[bp->sub].h : 0.f;
	lp->posY = camY - lh - bh; bp->posY = camY - bh; // Level.Camera.Top
	gdl.loopCloudsAt = bp->posY;
	styBg.backdrops.emplace_back(lp); styBg.backdrops.emplace_back(bp);
	gdl.loopingCloud = lp; gdl.bottomCloud = bp;
	co_return;
}
static Coro gdlMusicFade() { // Tween(Oneshot, 16 s): music "fade" = 1 - Eased
	for (float t = 0.f; t < 16.f;) { t += DT; if (Audio::CurrentMusic == "event:/music/lvl1/theo") Audio::SetMusicParam("fade", 1.f - fminf(t / 16.f, 1.f)); co_await waitFrame(); }
}
static Coro gdlPullLever() {
	Actor *theo = gdlTheo(); if (!theo) co_return;
	csSideStart(csPlayerWalkToExact((int)gondolaX() - 7));
	theo->facing = -1;
	co_await waitSeconds(0.2f);
	Audio::Play("event:/game/04_cliffside/gondola_theo_lever_start", theo->x, theo->y);
	theo->spr.play("pullVent");
	co_await waitSeconds(1.f);
	gondolaLeverPull(); theo->spr.play("fallVent");
	co_await waitSeconds(0.6f);
	levelShake();
	co_await waitSeconds(0.5f);
	co_await sub(gdlPanCamera(gondolaX() - 160.f, gondolaY() - 120.f, 1.f));
	co_await waitSeconds(0.5f);
	co_await sub(gdlBackdropSetup());
	gdl.autoSnap = true;
	theo = gdlTheo(); gdl.theoXOffset = theo->x - gondolaX(); gdl.playerXOffset = (float)player.x - gondolaX();
	player.setState(StFrozen);
	csSideStart(gdlMusicFade());
	Audio::Play("event:/game/04_cliffside/gondola_cliffmechanism_start", gnd.leftX, gnd.leftY);
	gdl.moveLoopSfx.Play("event:/game/04_cliffside/gondola_movement_loop");
	levelShake();
	gdl.gondolaSpeed = 32.f; gnd.rotSpeed = 1.f; gdl.gondolaState = GS_MovingToCenter;
	co_await waitSeconds(1.f);
	co_await sub(gdlMoveTheoOnGondola(12.f, false));
	co_await waitSeconds(0.2f);
	if ((theo = gdlTheo())) theo->facing = -1;
}
static Coro gdlWaitABit() { co_await waitSeconds(1.f); }
static Coro gdlWaitForCenter() {
	while (gdl.gondolaState != GS_InCenter) co_await waitFrame();
	if (Actor *t = gdlTheo()) t->facing = 1;
	co_await waitSeconds(1.f);
	co_await sub(gdlMovePlayerOnGondola(-20.f));
	co_await waitSeconds(0.5f);
}
static Coro gdlSelfieThenStallsOut() {
	Audio::SetMusic("event:/music/lvl4/minigame");
	csSideStart(csZoomTo(160.f, 110.f, 2.f, 0.5f));
	co_await waitSeconds(0.3f);
	if (Actor *t = gdlTheo()) t->facing = 1;
	co_await waitSeconds(0.2f);
	csSideStart(gdlMovePlayerOnGondola(gdl.theoXOffset - 8.f));
	co_await waitSeconds(0.4f);
	if (Actor *t = gdlTheo()) { Audio::Play("event:/game/04_cliffside/gondola_theoselfie_halt", t->x, t->y); t->spr.play("holdOutPhone"); }
	co_await waitSeconds(1.5f);
	gdl.theoXOffset += 4.f; gdl.playerXOffset += 4.f;
	gnd.rotSpeed = -1.f; gdl.gondolaState = GS_Stopped;
	if (Actor *t = gdlTheo()) t->spr.play("takeSelfieImmediate");
	{
		float vx = gnd.destX - gondolaX(), vy = gnd.destY - gondolaY(), l = sqrtf(vx * vx + vy * vy); if (l > 0.f) { vx /= l; vy /= l; }
		csSideStart(gdlPanCamera(gondolaX() + vx * 32.f - 160.f, gondolaY() + vy * 32.f - 120.f, 0.3f, easeCubeOut));
	}
	co_await waitSeconds(0.5f);
	csFlash();
	bdCreate(0.f, 0.f); gdl.evil = true; // Level.Add(evil = new BadelineDummy(Vector2.Zero)); evil.Appear(Level)
	Audio::Play("event:/char/badeline/appear", 0.f, 0.f); bdVanishFx(0.f, 0.f);
	bdf.floatness = 0.f; if (Actor *e = bdActor()) e->depth = -1000000;
	gdl.moveLoopSfx.Stop();
	gdl.haltLoopSfx.Play("event:/game/04_cliffside/gondola_halted_loop");
	gdl.gondolaState = GS_Shaking;
	co_await sub(gdlPanCamera(gondolaX() - 160.f, gondolaY() - 120.f, 1.f));
	co_await waitSeconds(1.f);
}
static Coro gdlMovePlayerLeft() {
	co_await sub(gdlMovePlayerOnGondola(-20.f));
	if (Actor *t = gdlTheo()) t->facing = -1;
	co_await waitSeconds(0.5f);
	co_await sub(gdlMovePlayerOnGondola(20.f));
	co_await waitSeconds(0.5f);
	co_await sub(gdlMovePlayerOnGondola(-10.f));
	co_await waitSeconds(0.5f);
	player.facing = 1;
}
static Coro gdlSnapLeverOff() {
	co_await sub(gdlMoveTheoOnGondola(7.f));
	Actor *t = gdlTheo();
	if (t) { Audio::Play("event:/game/04_cliffside/gondola_theo_lever_fail", t->x, t->y); t->spr.play("pullVent"); }
	co_await waitSeconds(1.f);
	if ((t = gdlTheo())) t->spr.play("fallVent");
	co_await waitSeconds(1.f);
	gondolaBreakLever();
	levelShake();
	co_await waitSeconds(2.5f);
}
static Coro gdlDarknessAppears() {
	Audio::SetMusicParam("calm", 0.f);
	co_await waitSeconds(0.25f);
	player.csPlay("tired");
	co_await waitSeconds(0.25f);
	if (Actor *e = bdActor()) { Audio::Play("event:/char/badeline/disappear", e->x, e->y); bdVanishFx(e->x, e->y); e->dead = true; } // evil.Vanish(): the shockwave is in bdVanishFx
	gdl.evil = false;
	co_await waitSeconds(0.3f);
	levelNextColorGrade("panicattack", 1.f); // Level.NextColorGrade("panicattack")
	levelShake();
	gdlBurstTentacles(3, 90.f);
	Audio::Play("event:/game/04_cliffside/gondola_scaryhair_01", gondolaX(), gondolaY());
	for (float p = 0.f; p < 1.f; p += DT / 2.f) {
		co_await waitFrame();
		styBg.fade = p; gdl.anxiety = p;
		if (gdl.windSnowFg) gdl.windSnowFg->alpha = 1.f - p;
	}
	co_await waitSeconds(0.25f);
}
static Coro gdlDarknessConsumes() {
	levelShake();
	Audio::Play("event:/game/04_cliffside/gondola_scaryhair_02", gondolaX(), gondolaY());
	gdlBurstTentacles(2, 60.f);
	co_await sub(gdlMoveTheoOnGondola(0.f));
	if (Actor *t = gdlTheo()) t->spr.play("comfortStart");
}
static Coro gdlCantBreath() {
	levelShake();
	Audio::Play("event:/game/04_cliffside/gondola_scaryhair_03", gondolaX(), gondolaY());
	gdlBurstTentacles(1, 30.f);
	gdlBurstTentacles(0, 0.f, 100.f);
	gdl.rumbler = BreathingRumbler(); gdl.hasRumbler = true; // Scene.Add(rumbler = new BreathingRumbler())
	co_await waitFrame();
}
static Coro gdlStartBreathing() {
	bmgStart(true, gdl.hasRumbler ? &gdl.rumbler : nullptr);
	while (!bmg.completed) co_await waitFrame();
	for (ReflTent *t : gdl.tentacles) t->removed = true;
	gdl.tentacles.clear();
	gdl.anxiety = 0.f; styBg.fade = 0.f; levelSnapColorGrade(nullptr); // Level.SnapColorGrade(null)
	gondolaCancelPullSides();
	csResetZoom(); // Level.ResetZoom()
	co_await waitSeconds(0.5f);
	Audio::Play("event:/game/04_cliffside/gondola_restart", gondolaX(), gondolaY());
	co_await waitSeconds(1.f);
	gdl.moveLoopSfx.Play("event:/game/04_cliffside/gondola_movement_loop");
	gdl.haltLoopSfx.Stop();
	levelShake();
	gdl.gondolaState = GS_InCenter; gnd.rotSpeed = 0.5f;
	co_await waitSeconds(1.2f);
}
static Coro gdlAscend() {
	gdl.gondolaState = GS_MovingToEnd;
	while (gdl.gondolaState != GS_Stopped) co_await waitFrame();
	levelShake();
	gdl.moveLoopSfx.Stop();
	Audio::Play("event:/game/04_cliffside/gondola_finish", gondolaX(), gondolaY());
	gnd.rotSpeed = 0.5f;
	co_await waitSeconds(0.1f);
	while (gnd.rot > 0.f) co_await waitFrame();
	gnd.rot = gnd.rotSpeed = 0.f;
	levelShake();
	gdl.autoSnap = false;
	player.setState(StDummy);
	while (player.collideAt(player.x, player.y)) player.y--; // while (player.CollideCheck<Solid>()) player.Y--
	if (Actor *t = gdlTheo()) { t->y = (float)player.y; t->spr.play("comfortRecover"); t->facing = 1; }
	co_await sub(csPlayerWalkTo(gondolaX() + 80.f));
	player.csPlay("tired"); // DummyAutoAnimate = false
	if (Actor *t = gdlTheo()) co_await sub(csActorMoveTo(*t, gondolaX() + 64.f, t->y, true, 48.f, "walk", "idle"));
	co_await waitSeconds(0.5f);
}
static Coro gdlTheoTakesOutPhone() {
	player.facing = 1;
	co_await waitSeconds(0.25f);
	if (Actor *t = gdlTheo()) t->spr.play("usePhone");
	co_await waitSeconds(2.f);
}
static Coro gdlFaceTheo() {
	player.csAuto(); // DummyAutoAnimate = true
	co_await waitSeconds(0.2f);
	player.facing = -1;
	co_await waitSeconds(0.2f);
}
std::vector<std::function<Coro()>> gdlEvents() {
	std::vector<std::function<Coro()>> v;
	v.push_back(gdlEnterTheo); v.push_back(gdlCheckOnTheo); v.push_back(gdlGetUpTheo); v.push_back(gdlLookAtLever); v.push_back(gdlPullLever); v.push_back(gdlWaitABit);
	v.push_back(gdlWaitForCenter); v.push_back(gdlSelfieThenStallsOut); v.push_back(gdlMovePlayerLeft); v.push_back(gdlSnapLeverOff); v.push_back(gdlDarknessAppears);
	v.push_back(gdlDarknessConsumes); v.push_back(gdlCantBreath); v.push_back(gdlStartBreathing); v.push_back(gdlAscend); v.push_back(gdlWaitABit);
	v.push_back(gdlTheoTakesOutPhone); v.push_back(gdlFaceTheo);
	return v;
}
static Coro gdlShowPhoto() {
	Actor *t = gdlTheo();
	if (t) t->facing = -1;
	co_await waitSeconds(0.25f);
	if (t) co_await sub(csPlayerWalkTo(t->x + 5.f));
	co_await waitSeconds(1.f);
	co_await sub(selfieOpen("cs/selfieGondola")); // Selfie.OpenRoutine("selfieGondola")
	co_await sub(selfieWaitForInput());
}
static Coro cs04Gondola() { // CS04_Gondola.Cutscene
	player.setState(StDummy);
	co_await sub(csPlayerWalkToExact((int)gondolaX() + 16));
	co_await sub(csWaitPlayerGround());
	Audio::SetMusic("event:/music/lvl1/theo");
	co_await sub(csSay("CH4_GONDOLA", gdlEvents()));
	co_await sub(gdlShowPhoto());
}
static void cs04GondolaEnd(bool skipped) { // CS04_Gondola.OnEnd
	gdl.hasRumbler = false; // rumbler.RemoveSelf
	gdl.moveLoopSfx.Stop(); gdl.haltLoopSfx.Stop(); // the SoundSource components leave with the entity
	levelRegisterAreaComplete();
	levelComplete();
	if (!skipped) { SpotlightWipe::Modifier = 120.f; SpotlightWipe::FocusX = 160.f; SpotlightWipe::FocusY = 90.f; }
	csPostStep = nullptr;
}

// ------------------------------------------------------------------ NPC04_Theo (the invisible Theo that starts the cutscene)
void gdlRoomLoad() {
	gdl.moveLoopSfx.Stop(); gdl.haltLoopSfx.Stop();
	gdl = Cs04State();
	if (!csRunning) selfieRemove(); // a previous chapter's photo
	for (const Ent &e : ents) {
		if (e.type != E_CSNPC || e.d.flags != 29 || e.removed) continue; // theo_04_cliffside
		Actor &a = actorAdd("theo", (float)e.x, (float)e.y, "theo04"); // Visible = false, Maxspeed 48
		a.visible = false; a.spr.play("idle"); a.depth = 1000;
		break;
	}
}
bool gdlPreTick() { // NPC04_Theo.Update (depth 1000: before the player)
	if (gdl.started || gdlTheo() == nullptr || gnd.ent < 0 || player.dead) return false;
	const Ent &g = ents[(size_t)gnd.ent];
	if (g.type != E_GONDOLA || (float)player.x <= (float)g.x - 16.f) return false;
	gdl.started = true;
	gdl.windSnowFg = styFg.get<WindSnowFG>(); // OnBegin: the Foreground's WindSnowFG
	gdl.moveLoopSfx = SoundSource(); gdl.haltLoopSfx = SoundSource();
	csPostStep = gdlUpdate;
	csStart("CS04_Gondola", cs04Gondola(), cs04GondolaEnd);
	return true;
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCh4GondolaHooks() {
	csAddRoomHook(gdlRoomLoad);
	csAddPreHook(gdlPreTick);
}
