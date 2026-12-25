// cutscenes/farewell.cpp - Farewell (LostLevels, chapter 10) cutscenes: CS10_FinalRoom, CS10_MoonIntro, CS10_HubIntro, CS10_BadelineHelps and the helpers they share
// (Celeste/CS10_*.cs, EventTrigger.cs "ch9_*"). Started from the eventTrigger entities through CsEventReg.
// Not modelled (the runtime has none of it): Audio.*, Input.Rumble, the Level.Wipe object (csFadeWipe stands in for FadeWipe's cover and holds the wipe slot), Player.Depth / Active, MuffleLanding.
#include "game_internal.h"
#define FW_ROOM() (map.rooms[(size_t)curRoom])

void fwSpawnPoint(int *sx, int *sy) { *sx = player.x; *sy = player.y; nearestSpawn(FW_ROOM(), player.x, player.y, sx, sy); } // Level.GetSpawnPoint(player.Position)
static void fwBadelineVanish() { // BadelineDummy.Vanish(): P_Vanish burst + displacement burst, RemoveSelf
	if (Actor *b = bdActor()) { bdVanishFx(b->x, b->y); displacementAddBurst(b->x, b->y - 4.f, 0.5f, 8.f, 32.f, 0.5f); b->dead = true; }
}
static void fwBadelineRemove() { if (Actor *b = bdActor()) b->dead = true; }
static void fwTeleportTo(const char *room) { // Level.TeleportTo(player, room, IntroTypes.Transition)
	for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == room) { enterRoom((int)i, true); player.muffleLanding = true; return; } // Level.TeleportTo: player.MuffleLanding = true
	game_log("TeleportTo %s: room missing", room);
}
static Coro fwMoonLanding(int gx, int gy) { // Player.MoonLanding(groundPosition)
	Player &p = player;
	p.spdX = p.spdY = 0; p.visible = true; p.muffleLanding = true; p.csPlay("jumpSlow"); // Player.MoonLanding / CS10_Farewell: MuffleLanding = true
	while (p.y > gy - 8) { p.moveV(-200.f * DT); co_await waitFrame(); }
	p.spdY = -200.f;
	while (p.spdY < 0.f) { p.spdY += DT * 400.f; co_await waitFrame(); }
	p.spdY = 0.f;
	co_await waitSeconds(0.2f);
	p.csPlay("fallSlow");
	float s = 100.f;
	while (!p.onGroundAt(p.x, p.y)) { p.spdY += DT * s; s = approach(s, 2.f, DT * 50.f); co_await waitFrame(); }
}

// ------------------------------------------------------------------ CS10_FinalRoom
static bool fwFinalFirst = true;
static Coro fwBadelineAppearsFinal() { // BadelineAppears
	Player &p = player;
	bdCreate((float)p.x + 18.f, (float)p.y - 8.f);
	displacementAddBurst((float)p.x + 18.f, (float)p.y - 12.f, 0.5f, 8.f, 32.f, 0.5f); // AddBurst(badeline.Center, 0.5, 8, 32, 0.5)
	if (Actor *b = bdActor()) b->facing = -1;
	co_await waitFrame();
}
static Coro fwBadelineVanishesFinal() { co_await waitSeconds(0.2f); fwBadelineVanish(); co_await waitSeconds(0.5f); player.facing = 1; }
static Coro fwFinalRoom() {
	Player &p = player;
	csPlayerFreeze();
	if (fwFinalFirst) { co_await sub(csPlayerWalkToExact(p.x + 16)); co_await waitSeconds(0.5f); }
	else {
		p.dummyAutoAnimate = false; p.csPlay("sitDown"); // SetAnimationFrame(last frame): the pose stays as banked
		co_await waitSeconds(1.25f);
	}
	co_await sub(fwBadelineAppearsFinal());
	co_await sub(csSay(fwFinalFirst ? "CH9_LAST_ROOM" : "CH9_LAST_ROOM_ALT"));
	co_await sub(fwBadelineVanishesFinal());
}
static void fwFinalRoomEnd(bool) { // OnEnd
	invDashes = 1; // Level.Session.Inventory.Dashes = 1
	player.dummyAutoAnimate = true; player.csAuto();
	player.setState(StNormal);
	fwBadelineRemove();
}

// ------------------------------------------------------------------ CS10_MoonIntro
static float fwMoonTargetX = 0.f; static int fwMoonBird = -1;
static Coro fwMoonBadelineAppears() {
	Player &p = player; invDashes = 1; p.dashes = 1;
	bdCreate((float)p.x, (float)p.y);
	displacementAddBurst(csPcx(), csPcy(), 0.5f, 8.f, 32.f, 0.5f);
	if (Actor *b = bdActor()) b->facing = 1;
	co_await sub(bdFloatTo((float)p.x - 16.f, (float)p.y - 16.f, 0, false));
	p.facing = -1;
	co_await waitFrame();
}
static Coro fwMoonBadelineTurns() {
	co_await waitSeconds(0.1f);
	Actor *b = bdActor(); if (!b) co_return;
	int target = b->facing * -1;
	// Wiggler(0.5, 3): Sprite.Scale = (target, 1) * (1 + 0.2 * v) runs on the side (the facing flips at once)
	b->facing = target;
	co_await waitSeconds(0.6f);
}
static Coro fwMoonBadelineVanishes() {
	co_await waitSeconds(0.5f);
	fwBadelineVanish();
	co_await waitSeconds(0.8f);
	player.facing = 1;
	co_await waitSeconds(0.6f);
}
static Coro fwMoonIntro() {
	Player &p = player; Room &r = FW_ROOM();
	csPlayerFreeze(); p.visible = false; p.dashes = 2;
	csFadeAlpha = 1.f; csFadeColor = 0x000000FF;
	for (float t = 0.f; t < 1.f; t += DT / 0.9f) { csWipeHold(0.5f); co_await waitFrame(); } // level.Wipe = FadeWipe(wipeIn), held at Percent = 0 (covered); it then runs its 0.5 s
	csSideStart(csFadeTo(0.f, 5.f)); // FadeIn(5)
	csCamFree = true; camX = (float)r.left() - 100.f; camY = (float)r.top();
	co_await sub(csCamTo(fwMoonTargetX, camY, 6.f, easeSineOut));
	camX = fwMoonTargetX;
	if (fwMoonBird >= 0) { co_await sub(bnpStartleAndFlyAway(fwMoonBird)); goneEnts.push_back({ents[(size_t)fwMoonBird].roomIdx, ents[(size_t)fwMoonBird].entIdx}); fwMoonBird = -1; }
	co_await waitSeconds(0.5f);
	int sx, sy; fwSpawnPoint(&sx, &sy);
	p.spdX = p.spdY = 0; p.x = sx; p.y = sy;
	// StateMachine.State = 23 (IntroMoonJump): Visible = false, Y = Bounds.Bottom + 16, 0.5 s, MoonLanding(start)
	p.dummyGravity = false; p.facing = 1; p.visible = false; p.y = r.bottom() + 16;
	co_await waitSeconds(0.5f);
	co_await sub(fwMoonLanding(sx, sy));
	p.dummyGravity = true;
	while (!p.onGroundAt(p.x, p.y) && p.bottom() < r.bottom()) p.moveVExact(16);
	csPlayerFreeze();
	co_await waitSeconds(0.5f);
	co_await sub(fwMoonBadelineAppears());
	std::vector<std::function<Coro()>> ev; ev.push_back(fwMoonBadelineTurns); ev.push_back(fwMoonBadelineVanishes);
	co_await sub(csSay("CH9_LANDING", ev));
}
static void fwMoonIntroEnd(bool) { // OnEnd
	Player &p = player; Room &r = FW_ROOM();
	invDashes = 1; p.dashes = 1; p.spdX = p.spdY = 0;
	int sx, sy; fwSpawnPoint(&sx, &sy);
	p.x = sx; p.y = sy - 32; p.visible = true; p.dummyGravity = true;
	p.setState(StNormal);
	while (!p.onGroundAt(p.x, p.y) && p.bottom() < r.bottom()) p.moveVExact(16);
	fwBadelineRemove();
	if (fwMoonBird >= 0) { Ent &b = ents[(size_t)fwMoonBird]; b.removed = true; b.visible = false; goneEnts.push_back({b.roomIdx, b.entIdx}); fwMoonBird = -1; }
	camX = fwMoonTargetX; csCamRelease(); csFadeAlpha = 0.f;
	csSetFlag("moon_intro");
}

// ------------------------------------------------------------------ CS10_HubIntro
std::vector<int> fwHubLocks; static int fwHubBooster = -1; int fwHubSpawnX = 0, fwHubSpawnY = 0;
static Coro fwHubIntro() {
	Player &p = player; Room &r = FW_ROOM();
	csPlayerFreeze(); p.forceCameraUpdate = true;
	while (!p.onGroundAt(p.x, p.y)) co_await waitFrame();
	p.forceCameraUpdate = false;
	co_await waitSeconds(0.1f);
	p.dummyAutoAnimate = false; p.csPlay("lookUp");
	co_await waitSeconds(0.25f);
	Actor &bird = actorAdd("bird", (float)fwHubSpawnX, (float)r.top() + 190.f, "hubbird"); // CS10_HubIntro.Bird: Sprite "bird" hover, Depth -8500
	bird.depth = -1; bird.spr.play("hover");
	co_await sub(csCamTo((float)fwHubSpawnX - 160.f, (float)r.top() + 190.f - 90.f, 2.f, easeCubeInOut));
	co_await waitSeconds(0.5f); // IdleRoutine
	csSideStart(csCamToDelayed(camX, (float)r.top(), 0.8f, 0.1f));
	if (Actor *b = actorFind("hubbird")) { // FlyAwayRoutine
		b->spr.play("flyup");
		float spd = -32.f;
		while (b->y > (float)(r.top() - 32)) { spd -= 400.f * DT; b->y += spd * DT; co_await waitFrame(); }
		b->dead = true;
	}
	co_await waitSeconds(0.5f);
	float duration = 6.f;
	csSideStart(csCamTo(camX, (float)(r.bottom() - 180), duration, easeSineInOut));
	csSideStart(csZoomTo(160.f, 90.f, 1.5f, duration)); // Level.ZoomTo((160, 90), 1.5, duration)
	for (float t = 0.f; t < duration; t += DT) {
		for (int li : fwHubLocks) {
			Ent &l = ents[(size_t)li];
			if (!l.visible && camY + 90.f > (float)l.y - 20.f) { lockBlockAppear(l); l.visible = true; } // Appear(): sfx locked_door_appear_<n> + rumble not modelled
		}
		co_await waitFrame();
	}
	co_await waitSeconds(0.5f);
	if (fwHubBooster >= 0) { Ent &b = ents[(size_t)fwHubBooster]; boosterAppear(b); b.visible = true; }
	co_await waitSeconds(0.3f);
	co_await sub(csZoomBack(0.3f));
}
static void fwHubIntroEnd(bool skipped) { // OnEnd
	Player &p = player; Room &r = FW_ROOM();
	p.forceCameraUpdate = false;
	for (int li : fwHubLocks) ents[(size_t)li].visible = true;
	if (fwHubBooster >= 0) ents[(size_t)fwHubBooster].visible = true;
	if (Actor *b = actorFind("hubbird")) b->dead = true;
	if (skipped) { p.x = fwHubSpawnX; p.y = fwHubSpawnY; }
	p.spdX = p.spdY = 0; p.dummyAutoAnimate = true; p.csAuto();
	p.setState(StNormal);
	camY = (float)(r.bottom() - 180); csCamRelease();
	csSetFlag("hub_intro");
	zoomResetState();
}

// ------------------------------------------------------------------ CS10_BadelineHelps
int fwBhSpawnX = 0, fwBhSpawnY = 0;
static Coro fwBhBadelineAppears() {
	Player &p = player;
	bdCreate(csPcx(), csPcy());
	displacementAddBurst(csPcx(), csPcy(), 0.5f, 8.f, 32.f, 0.5f);
	p.dashes = 1;
	if (Actor *b = bdActor()) b->facing = -1;
	co_await sub(bdFloatTo(csPcx() + 18.f, csPcy() - 10.f, -1, false));
	co_await waitSeconds(0.2f);
	p.facing = 1;
	co_await waitFrame();
}
static Coro fwBhFacesAway() { levelSnapColorGrade("feelingdown"); co_await sub(csPlayerWalkTo((float)player.x - 16.f)); } // NextColorGrade("feelingdown", 0.1)
static Coro fwBhFacesBadeline() { player.facing = 1; co_await waitSeconds(0.2f); }
static Coro fwBhStepsForward() {
	csSideStart(csPlayerWalkToExact(fwBhSpawnX));
	co_await waitSeconds(0.1f);
	if (Actor *b = bdActor()) co_await sub(bdFloatTo(b->x + 20.f, b->y, 0, false));
}
static Coro fwBhVanishes() { co_await waitSeconds(0.2f); fwBadelineVanish(); co_await waitSeconds(0.2f); }
Coro fwBadelineHelps() {
	Player &p = player;
	p.dashes = 2; csPlayerFreeze(); p.dummyGravity = false;
	co_await sub(fwMoonLanding(fwBhSpawnX, fwBhSpawnY)); // player.MoonLanding(spawn)
	co_await sub(csZoomTo((float)fwBhSpawnX - camX, 134.f, 2.f, 0.5f));
	co_await waitSeconds(1.f);
	co_await sub(fwBhBadelineAppears());
	co_await waitSeconds(0.3f);
	std::vector<std::function<Coro()>> ev; ev.push_back(fwBhFacesAway); ev.push_back(fwBhFacesBadeline); ev.push_back(fwBhStepsForward);
	co_await sub(csSay("CH9_HELPING_HAND", ev));
	if (bdActor()) co_await sub(fwBhVanishes());
	co_await sub(csZoomBack(0.5f));
}
void fwBadelineHelpsEnd(bool skipped) { // OnEnd
	Player &p = player;
	invDashes = 1; p.dashes = 1; p.spdX = p.spdY = 0;
	p.x = fwBhSpawnX; p.y = fwBhSpawnY - 12; p.moveVExact(100);
	p.visible = true; p.dummyGravity = true; p.setState(StNormal);
	fwBadelineRemove();
	zoomResetState();
	csSetFlag("badeline_helps");
	if (skipped) levelSnapColorGrade("feelingdown");
}

// ------------------------------------------------------------------ DisperseImage (Celeste/DisperseImage.cs): one particle per pixel of the sprite frame, drawn as 1x1 rects of the frame's sub
std::vector<FwDisperse> fwDisperses;
static uint32_t fwRngState = 2463534242u;
static float fwRand() { fwRngState ^= fwRngState << 13; fwRngState ^= fwRngState >> 17; fwRngState ^= fwRngState << 5; return (float)(fwRngState & 0xFFFFFF) / 16777216.f; }
static float fwRange(float a, float b) { return a + (b - a) * fwRand(); } // Calc.Random.Range
static void fwDisperseAdd(float x, float y, float dirX, float dirY, float ox, float oy, float scaleX, float scaleY, int sub) { // new DisperseImage(position, direction, origin, scale, texture)
	if (sub < 0) return;
	const Sub &u = subs[sub];
	fwDisperses.emplace_back(); FwDisperse &d = fwDisperses.back(); d.sub = sub; d.scale = fabsf(scaleX);
	float ang = atan2f(dirY, dirX);
	for (int i = u.tx; i < u.tx + u.tw; i++) for (int j = u.ty; j < u.ty + u.th; j++) { // only the packed (non-transparent) box of the frame: the rest of the texture is empty
		float a = ang + fwRange(-0.2f, 0.2f);
		FwDispPart p; p.x = x + fabsf(scaleX) * ((float)i - ox) * (scaleX < 0 ? 1.f : 1.f); p.y = y + fabsf(scaleY) * ((float)j - oy);
		p.dx = cosf(a); p.dy = sinf(a); p.sine = fwRand() * 6.2831855f; p.speed = fwRange(0.f, 4.f); p.percent = 0.f; p.duration = fwRange(1.f, 3.f);
		p.px = i - u.tx; p.py = j - u.ty;
		d.parts.push_back(p);
	}
}
void fwDisperseUpdate() { // DisperseImage.Update
	for (size_t k = 0; k < fwDisperses.size();) {
		FwDisperse &d = fwDisperses[k]; bool any = false;
		for (FwDispPart &p : d.parts) {
			p.percent += DT / p.duration;
			p.x += p.dx * p.speed * DT; p.y += p.dy * p.speed * DT;
			float s = sinf(p.sine) * p.percent * 4.f * DT; p.x += -p.dy * s; p.y += p.dx * s; // Direction.Perpendicular() = (Y, -X)... = (-dy, dx) after the sign flip of Monocle's Perpendicular
			p.speed += DT * (4.f + p.percent * 80.f); p.sine += DT * 4.f;
			if (p.percent < 1.f) any = true;
		}
		if (!any) fwDisperses.erase(fwDisperses.begin() + (long)k); else k++;
	}
}
void fwDisperseRender(float cx, float cy) { // DisperseImage.Render (world layer: it zooms with the level)
	for (FwDisperse &d : fwDisperses) for (FwDispPart &p : d.parts) {
		if (p.percent >= 1.f) continue;
		plat_alpha = 1.f - p.percent;
		drawSubRect(d.sub, p.px, p.py, 1, 1, floorf(p.x - cx), floorf(p.y - cy));
	}
	plat_alpha = 1.f;
}

// ------------------------------------------------------------------ CS10_Farewell
float fwFarewellFade = 0.f; static bool fwGrannyWalking = false;
static Coro fwFarewellGrannyWalk(float tx, float ty) {
	Actor *g = actorFind("fwgranny"); if (!g) { fwGrannyWalking = false; co_return; }
	fwGrannyWalking = true;
	co_await sub(csActorMoveTo(*g, tx, ty, true, 15.f, "walk", "idle"));
	fwGrannyWalking = false;
}
static Coro fwFarewellWaitForGranny() { while (fwGrannyWalking) co_await waitFrame(); }
static Coro fwFarewellLaugh() { if (Actor *g = actorFind("fwgranny")) g->spr.play("laugh"); co_await waitFrame(); }
static Coro fwFarewellStopLaughing() { if (Actor *g = actorFind("fwgranny")) g->spr.play("idle"); co_await waitFrame(); }
static Coro fwFarewellStepForward() { co_await sub(csPlayerWalkToExact(player.x + 8, false, 0.4f)); }
static Coro fwFarewellGrannyDisappear() {
	// Audio.SetMusicParam("end", 1)
	csSideStart(csPlayerWalkToExact(player.x + 8, false, 0.4f));
	co_await waitSeconds(0.1f);
	if (Actor *g = actorFind("fwgranny")) { // new DisperseImage(granny.Position, (1, -0.1), Sprite.Origin, Sprite.Scale, current frame)
		int s = g->spr.curSub();
		if (s >= 0 && g->spr.data) {
			const Sub &u = subs[s];
			float ox = g->spr.data->hasOrigin ? g->spr.data->ox : u.w * g->spr.data->jx, oy = g->spr.data->hasOrigin ? g->spr.data->oy : u.h * g->spr.data->jy;
			fwDisperseAdd(g->x, g->y, 1.f, -0.1f, ox, oy, (float)g->facing, 1.f, s);
		}
	}
	co_await waitFrame();
	if (Actor *g = actorFind("fwgranny")) g->visible = false;
	co_await waitSeconds(3.5f);
}
static Coro fwFarewellDoFadeToWhite() {
	csSideStart(csZoomBack(8.f));
	while (fwFarewellFade < 1.f) { fwFarewellFade = approach(fwFarewellFade, 1.f, DT / 8.f); co_await waitFrame(); }
}
static Coro fwFarewellFadeToWhite() { csSideStart(fwFarewellDoFadeToWhite()); co_await waitFrame(); co_return; }
void fwFarewellHud() { if (fwFarewellFade > 0.f) screenCover(0xFFFFFF00u | (uint32_t)(fminf(fwFarewellFade, 1.f) * 255.f)); } // Render: Color.White * fade
static Coro fwFarewell() {
	Player &p = player;
	Audio::GrannyCloudsSnapshotBegin(); // CS10_Farewell.Awake: snapshot:/game_10_granny_clouds_dialogue
	p.dashes = 1; csPlayerFreeze(); p.csPlay("idle"); p.visible = false;
	// Audio.SetMusic("event:/new_content/music/lvl10/granny_farewell")
	csFadeAlpha = 1.f; csFadeColor = 0xFFFFFFFF;
	co_await sub(csFadeWipe(true, 2.f, 0xFFFFFFFF)); // FadeWipe(wipeIn) Duration 2, WipeColor white
	co_await waitSeconds(1.5f);
	csSideStart(csZoomTo(160.f, 125.f, 2.f, 5.f));
	co_await waitSeconds(0.2f);
	co_await waitSeconds(0.3f);
	p.y = FW_ROOM().bottom() + 8; p.spdY = -160.f; p.visible = true; p.dummyGravity = false; // MuffleLanding: audio only
	while (!p.onGroundAt(p.x, p.y) || p.spdY < 0.f) {
		float y = p.spdY;
		p.spdY += DT * 900.f * 0.2f;
		if (y < 0.f && p.spdY >= 0.f) { p.spdY = 0.f; co_await waitSeconds(0.2f); }
		co_await waitFrame();
	}
	Actor &g = actorAdd("granny", (float)p.x + 164.f, (float)p.y, "fwgranny"); // NPC: IdleAnim idle, MoveAnim walk, Maxspeed 15, GrannyLaughSfx (audio only)
	g.facing = -1; g.spr.play("idle");
	csSideStart(fwFarewellGrannyWalk((float)p.x + 32.f, (float)p.y));
	co_await waitSeconds(2.f);
	p.facing = -1;
	co_await waitSeconds(1.6f);
	p.facing = 1;
	co_await waitSeconds(0.8f);
	co_await sub(csPlayerWalkToExact(p.x + 4, false, 0.4f));
	co_await waitSeconds(0.8f);
	std::vector<std::function<Coro()>> ev;
	ev.push_back(fwFarewellLaugh); ev.push_back(fwFarewellStopLaughing); ev.push_back(fwFarewellStepForward);
	ev.push_back(fwFarewellGrannyDisappear); ev.push_back(fwFarewellFadeToWhite); ev.push_back(fwFarewellWaitForGranny);
	co_await sub(csSay("CH9_FAREWELL", ev));
	co_await waitSeconds(2.f);
	while (fwFarewellFade < 1.f) co_await waitFrame();
}
static void fwFarewellEnd(bool) { // OnEnd (fadeInOnSkip: false): Achievements.Register(FAREWELL), TeleportTo "end-cinematic"
	Audio::GrannyCloudsSnapshotEnd(); // Audio.ReleaseSnapshot
	fwFarewellFade = 0.f; csFadeAlpha = 0.f;
	if (Actor *g = actorFind("fwgranny")) g->dead = true;
	player.dummyGravity = true; player.visible = true;
	zoomResetState();
	fwTeleportTo("end-cinematic");
}

// ------------------------------------------------------------------ CS10_FinalLaunch (started by the final ch9 BadelineBoost: fwFinalLaunchStart)
// Not modelled (other threads own them): BlackholeBG (Direction / SnapStrength / offsets, Parallax "blackhole" FadeAlphaMultiplier), AscendManager.Streaks, Audio.
static float fwFlFade = 0.f, fwFlTimer = 0.f; static float fwFlCamOffY = 0.f, fwFlWaveX = 0.f, fwFlWaveY = 0.f, fwFlBirdX = 0.f, fwFlBirdY = 0.f;
static bool fwFlHasGolden = false, fwFlBirdOn = false, fwFlBoostGo = false, fwFlSayDialog = true;
bool fwFlBoostReleased() { return fwFlBoostGo; } // BadelineBoost.Active = true (the boost routine waits for it)
static bool fwHasGoldenFollower() { for (const FBerry &b : berries) if (b.following && b.golden) return true; return false; } // player.Leader.Followers: Strawberry { Golden }
static Coro fwFlWave() {
	float timer = 0.f;
	for (;;) {
		fwFlWaveX = sinf(timer) * 16.f;
		fwFlWaveY = sinf(timer * 0.5f) * 16.f + sinf(timer * 0.25f) * 8.f;
		timer += DT * 2.f;
		co_await waitFrame();
	}
}
static Coro fwFlBirdRoutine(float delay) {
	co_await waitSeconds(delay);
	Actor &bd = actorAdd("bird", 0.f, 0.f, "flbird"); bd.depth = -1; bd.spr.play("flyupIdle"); fwFlBirdOn = true; // new BirdNPC(Zero, Modes.None)
	float cxm = 160.f, cym = 90.f;
	float topX = cxm, topY = 0.f;
	float fromX = cxm + 40.f, fromY = 180.f + 40.f, toX = cxm - 32.f, toY = cym - 24.f;
	for (float t = 0.f; t < 1.f; t += DT / 4.f) { float e = easeBackOut(t); fwFlBirdX = fromX + (toX - fromX) * e; fwFlBirdY = fromY + (toY - fromY) * e; co_await waitFrame(); }
	if (Actor *b = actorFind("flbird")) b->spr.play("flyupRoll");
	for (float t = 0.f; t < 1.f; t += DT / 2.f) { float e = easeCubeInOut(t); fwFlBirdX = toX + 64.f * e; fwFlBirdY = toY; co_await waitFrame(); }
	toX = fwFlBirdX; toY = fwFlBirdY;
	fromX = topX - 40.f; fromY = topY - 100.f;
	bool playedAnim = false;
	for (float t = 0.f; t < 1.f; t += DT / 4.f) {
		if (t >= 0.35f && !playedAnim) { if (Actor *b = actorFind("flbird")) b->spr.play("flyupRoll", true); playedAnim = true; }
		float e = easeBigBackIn(t);
		fwFlBirdX = toX + (fromX - toX) * e + t * 32.f; fwFlBirdY = toY + (fromY - toY) * e;
		co_await waitFrame();
	}
	if (Actor *b = actorFind("flbird")) b->dead = true;
	fwFlBirdOn = false;
}
static void fwFlPostStep() { // CS10_FinalLaunch.Update: the bird follows the screen position, Level.CameraOffset
	fwFlTimer += DT;
	if (fwFlBirdOn) if (Actor *b = actorFind("flbird")) { b->x = camX + fwFlBirdX + sinf(fwFlTimer) * 4.f; b->y = camY + fwFlBirdY + sinf(fwFlTimer * 0.1f) * 4.f + sinf(fwFlTimer * 0.25f) * 4.f; }
	lvCamOffX = fwFlWaveX; lvCamOffY = fwFlCamOffY + fwFlWaveY;
}
static Coro fwFinalLaunch() {
	timeRate = 1.f; // Engine.TimeRate
	fwFlBoostGo = false;
	co_await waitFrame();
	if (fwFlSayDialog) co_await sub(csSay("CH9_LAST_BOOST"));
	else co_await waitSeconds(0.152f);
	fwFlCamOffY = -20.f;
	fwFlBoostGo = true; plEnforceLevelBounds = false;
	co_await waitFrame();
	csSideStart(fwFlWave(), true);
	csSideStart(fwFlBirdRoutine(0.8f));
	float p;
	for (p = 0.f; p < 1.f; p += DT / 12.f) { fwFlFade = p; csFadeColor = 0xFFFFFFFF; csFadeAlpha = p; co_await waitFrame(); } // white rect over the level: fadeToWhite
	while (fwFlBirdOn) co_await waitFrame();
	float wipeDur = 4.f, wipeT = 0.f; csWipeHold(wipeDur); // FadeWipe(wipeIn: false), Duration 4, white
	// Audio.SetMusic("event:/new_content/music/lvl10/granny_farewell") when !hasGolden
	float from = fwFlCamOffY; const int to = 180;
	for (float p2 = 0.f; p2 < 1.f; p2 += DT / 2.f) {
		fwFlCamOffY = from + ((float)to - from) * easeBigBackIn(p2);
		wipeT += DT; csFadeAlpha = fmaxf(csFadeAlpha, easeCubeOut(fminf(wipeT / wipeDur, 1.f)));
		co_await waitFrame();
	}
	while (wipeT < wipeDur) { wipeT += DT; csFadeAlpha = fmaxf(csFadeAlpha, easeCubeOut(fminf(wipeT / wipeDur, 1.f))); co_await waitFrame(); }
}
static void fwFinalLaunchEnd(bool) { // OnEnd
	Player &p = player; p.forceCameraUpdate = false;
	fwFlBirdOn = false; if (Actor *b = actorFind("flbird")) b->dead = true;
	for (CsSide &s : csSides) if (s.keep) s.co.cancel(); // the camera wave Coroutine dies with the entity
	p.spdX = p.spdY = 0; plEnforceLevelBounds = true;
	p.setState(StNormal); p.dummyGravity = true; p.dummyAutoAnimate = true;
	timeRate = 1.f; lvCamOffX = lvCamOffY = 0.f; csPostStep = nullptr; fwFlBoostGo = true;
	fwTeleportTo(fwFlHasGolden ? "end-golden" : "end-granny");
	if (fwFlHasGolden) { // Intro Jump; SnapColorGrade("golden"); FadeWipe(wipeIn) 2 s, white
		p.setState(StIntroJump);
		levelSnapColorGrade("golden");
		csFadeColor = 0xFFFFFFFF; csFadeAlpha = 1.f; csSideStart(csFadeWipe(true, 2.f, 0xFFFFFFFF));
	} else csFadeAlpha = 0.f;
	fwFlFade = 0.f;
}
void fwFinalLaunchStart(bool sayDialog) { // Scene.Add(new CS10_FinalLaunch(player, boost, finalCh9Dialog))
	fwFlSayDialog = sayDialog; fwFlHasGolden = fwHasGoldenFollower(); fwFlFade = 0.f; fwFlTimer = 0.f; fwFlCamOffY = 0.f; fwFlWaveX = fwFlWaveY = 0.f;
	csStart("CS10_FinalLaunch", fwFinalLaunch(), fwFinalLaunchEnd, false);
	csPostStep = fwFlPostStep;
}

// ------------------------------------------------------------------ CS10_Ending (ch9_ending): the Farewell cinematic (Graphics/Atlases/Farewell, 1920x1080 frames drawn at 1/6 on the HUD layer)
// The frames are looked up as subs "fw/end<NN>" (a frame drawn over its linked base frame, see fw-cutscenes/FAREWELL_ATLAS.md) and "fw/end21-window|button|cursor|picture".
// They are packed as per-picture runtime images (see fwEDrawPic below). Not modelled: rumble, AutoSave, TimerStopped / AllowHudHide flags, the speedrun
// (the speedrun timer overlay is ported: AreaComplete.Info, see fwEndingHud)
FwEnding fwE;
// Packing (decision, port/audit-rest): the 26 Farewell pictures are 1920x1080 full frames; tools/complete_assets.py writes one ETC1A4 image each (gfx/fw_<name>, 400x225 texels,
// romfs/farewell_slides.txt incl. the atlas LINKS as "link <frame> <base>"), and they are loaded on demand with plat_img_load (never packed into the atlas page).
// A few are resident at once: the cache is flushed when it grows past FW_E_CACHE and when the cinematic ends.
std::map<std::string, int> fwESlides; static std::map<std::string, std::string> fwELinks; static bool fwELinksLoaded = false;
static const size_t FW_E_CACHE = 6;
static void fwESlidesFlush() { for (auto &kv : fwESlides) if (kv.second >= 0) plat_img_free(kv.second); fwESlides.clear(); }
static int fwESlide(const std::string &nm) {
	if (nm.empty()) return -1;
	auto f = fwESlides.find(nm); if (f != fwESlides.end()) return f->second;
	if (fwESlides.size() >= FW_E_CACHE) fwESlidesFlush();
	return fwESlides[nm] = plat_img_load(nm.c_str());
}
static void fwELinksLoad() {
	if (fwELinksLoaded) return; fwELinksLoaded = true;
	size_t n; uint8_t *d = plat_load("farewell_slides.txt", &n); if (!d) return;
	std::string t((const char *)d, n); free(d);
	size_t p = 0;
	while (p < t.size()) {
		size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
		char a[64], b[64]; std::string ln = t.substr(p, e - p);
		if (sscanf(ln.c_str(), "link %63s %63s", a, b) == 2) fwELinks[a] = b;
		p = e + 1;
	}
}
// Image / MTexture.DrawJustified in 1920x1080 HUD pixels: the full frame is placed so that its point (ox, oy) sits at (x, y), scaled by (sx, sy)
static void fwEDrawPic(const std::string &nm, float x, float y, float ox, float oy, float sx, float sy, float alpha) {
	int h = fwESlide(nm); if (h < 0) return;
	const float K = 400.f / 1920.f;
	plat_ui(true); // K is in 400x225 top-screen units (in view units the pictures came out 1.25 times too big)
	plat_img_draw(h, 0.f, 0.f, 400.f, 225.f, (x - ox * sx) * K, (y - oy * sy) * K, 400.f * sx, 225.f * sy, alpha);
	plat_ui(false);
}
static void fwEImgDraw(const FwEImg &im) {
	if (!im.vis || im.nm.empty()) return;
	fwEDrawPic(im.nm, im.x, im.y, im.ox, im.oy, im.sx, im.sy, im.alpha);
}
// CS10_Ending's screen-covering rects: the whole 400x240 top screen, so the level never shows in the rows above / below the 400x225 view
static void fwEFullRect(uint32_t c) { plat_ui(true); plat_wipe_fit(true); rect(0, 0, UI_W, UI_H, c); plat_wipe_fit(false); plat_ui(false); }
void fwEndingHud() { // CS10_Ending.Render
	if (!fwE.on) return;
	fwEFullRect(0x000000FFu); // Draw.Rect(-100, -100, 2120, 1280, Black)
	char fn[24]; snprintf(fn, sizeof fn, "fw_%02d", fwE.frame); fwELinksLoad();
	auto lk = fwELinks.find(fn); if (lk != fwELinks.end()) fwEDrawPic(lk->second, fwE.cx, fwE.cy, fwE.cx, fwE.cy, fwE.zoom, fwE.zoom, 1.f); // linkedTexture.DrawJustified first
	fwEDrawPic(fn, fwE.cx, fwE.cy, fwE.cx, fwE.cy, fwE.zoom, fwE.zoom, 1.f); // DrawJustified(center, (center / size), White, zoom)
	if (fwE.computerFade > 0.f) rect(-2.f, -2.f, 324.f, 184.f, (uint32_t)(fminf(fwE.computerFade, 1.f) * 255.f));
	fwEImgDraw(fwE.attachment); fwEImgDraw(fwE.picture); fwEImgDraw(fwE.ok); fwEImgDraw(fwE.cursor);
	if (fwE.timerEase > 0.f) { uiHires = true; plat_ui(true); areaCompleteInfo(fwE.timerEase, fwE.chapterStr, fwE.fileStr, fwE.chapterText, "1.4.0.0"); plat_ui(false); uiHires = false; } // AreaComplete.Info(speedrunTimerEase, ...)
	if (fwE.fade > 0.f) fwEFullRect((fwE.fadeColor & 0xFFFFFF00u) | (uint32_t)(fminf(fwE.fade, 1.f) * 255.f));
	if (pauseMenu.on || pauseMenu.giveUp) fwEFullRect(0x0000007Fu); // Level.Paused: Black * 0.5 (the HudRenderer's own pause fade lies under the cinematic)
}
bool fwEndingCovers() { return fwE.on; }
static std::vector<int> fwEFrameData(const char *data) { // GetFrameData: "a-b", "a*n", "a"
	std::vector<int> out; std::string s = data; size_t i = 0;
	while (i <= s.size()) {
		size_t j = s.find(',', i); if (j == std::string::npos) j = s.size();
		std::string t = s.substr(i, j - i);
		size_t star = t.find('*'), dash = t.find('-');
		if (star != std::string::npos) { int a = atoi(t.c_str()), n = atoi(t.c_str() + star + 1); for (int k = 0; k < n; k++) out.push_back(a); }
		else if (dash != std::string::npos) { int a = atoi(t.c_str()), b = atoi(t.c_str() + dash + 1); for (int k = a; k <= b; k++) out.push_back(k); }
		else if (!t.empty()) out.push_back(atoi(t.c_str()));
		i = j + 1;
	}
	return out;
}
static Coro fwEZoom(float from, float to, float dur, EaseFn ease = easeLinear) {
	fwE.zoom = from;
	for (float p = 0.f; p < 1.f; p += DT / dur) { fwE.zoom = from + (to - from) * ease(p); fwE.picture.sx = fwE.picture.sy = fwE.zoom; co_await waitFrame(); }
	fwE.zoom = to;
}
static Coro fwEFade(float from, float to, float dur, float delay = 0.f) {
	fwE.fade = from;
	if (delay > 0.f) co_await waitSeconds(delay);
	for (float p = 0.f; p < 1.f; p += DT / dur) { fwE.fade = from + (to - from) * p; co_await waitFrame(); }
	fwE.fade = to;
}
static Coro fwEPlay(std::vector<int> frames) { for (int f : frames) { fwE.frame = f; co_await waitSeconds(1.f / 12.f); } }
static Coro fwELoop(const char *data, float duration = -1.f) {
	std::vector<int> frames = fwEFrameData(data); float time = 0.f;
	while (time < duration || duration < 0.f) {
		if (duration < 0.f && !fwE.talkingLoop) co_return; // talkingLoop.RemoveSelf()
		fwE.frame = frames[(size_t)(time / (1.f / 12.f)) % frames.size()];
		time += DT; co_await waitFrame();
	}
}
static Coro fwEShowPicture() {
	const float C = 960.f, M = 540.f;
	fwE.cx = 1230.f; fwE.cy = 312.f;
	csSideStart(fwEFade(0.f, 1.f, 0.25f)); csSideStart(fwEZoom(1.f, 1.1f, 0.25f));
	co_await waitSeconds(0.25f);
	fwE.talkingLoop = false;
	co_await waitFrame();
	fwE.frame = 21; fwE.cursor.vis = true;
	fwE.cx = C; fwE.cy = M;
	csSideStart(fwEFade(1.f, 0.f, 0.25f)); csSideStart(fwEZoom(1.1f, 1.f, 0.25f));
	co_await waitSeconds(0.25f);
	fwE.attachment.ox = fwE.attachment.x = C; fwE.attachment.oy = fwE.attachment.y = M; fwE.attachment.vis = true; fwE.attachment.sx = fwE.attachment.sy = 0.f;
	for (float p = 0.f; p < 1.f; p += DT / 0.3f) { fwE.attachment.sy = 0.25f + 0.75f * easeBigBackOut(p); fwE.attachment.sx = 1.5f - 0.5f * easeBigBackOut(p); co_await waitFrame(); }
	co_await waitSeconds(0.25f);
	fwE.ok.x = fwE.ok.ox = 1208.f; fwE.ok.y = fwE.ok.oy = 620.f; fwE.ok.vis = true;
	for (float p = 0.f; p < 1.f; p += DT / 0.25f) { fwE.ok.sy = 0.25f + 0.75f * easeBigBackOut(p); fwE.ok.sx = 1.5f - 0.5f * easeBigBackOut(p); co_await waitFrame(); }
	co_await waitSeconds(0.8f);
	float fx = fwE.cursor.x, fy = fwE.cursor.y, tx = fx - 160.f, ty = fy - 190.f;
	for (float p = 0.f; p < 1.f; p += DT / 0.5f) { float e = easeCubeInOut(p); fwE.cursor.x = fx + (tx - fx) * e; fwE.cursor.y = fy + (ty - fy) * e; co_await waitFrame(); }
	co_await waitSeconds(0.2f);
	for (float p = 0.f; p < 1.f; p += DT / 0.25f) { fwE.ok.sy = fwE.ok.sx = 1.f - easeBigBackIn(p); co_await waitFrame(); }
	fwE.ok.vis = false;
	co_await waitSeconds(0.1f);
	fwE.picture.ox = fwE.picture.x = C; fwE.picture.oy = fwE.picture.y = M; fwE.picture.vis = true;
	for (float p = 0.f; p < 1.f; p += DT / 0.4f) {
		fwE.picture.sy = (0.9f + 0.1f * easeBigBackOut(p)) * 0.9f; fwE.picture.sx = (1.1f - 0.1f * easeBigBackOut(p)) * 0.9f;
		fwE.picture.x = C; fwE.picture.y = M + 120.f * (1.f - easeCubeOut(p)); fwE.picture.alpha = p;
		co_await waitFrame();
	}
	fwE.picture.x = C; fwE.picture.y = M;
	fwE.attachment.vis = false;
	tx = fwE.cursor.x; ty = fwE.cursor.y; fx = 120.f; fy = 30.f;
	for (float p = 0.f; p < 1.f; p += DT / 0.5f) { float e = easeCubeInOut(p); fwE.cursor.x = tx + (fx - tx) * e; fwE.cursor.y = ty + (fy - ty) * e; co_await waitFrame(); }
	fwE.cursor.vis = false;
	co_await waitSeconds(2.f);
}
static Coro fwTimerEase() { while (fwE.on || fwE.timerEase > 0.f) { fwE.timerEase = approach(fwE.timerEase, fwE.showTimer ? 1.f : 0.f, DT * 4.f); co_await waitFrame(); } } // CS10_Ending.Update
static EventInstance *fwECinIntro = nullptr, *fwEAmbience = nullptr; // cinIntro / endAmbience: kept (not released) so they can be stopped / parametrised later
static EventInstance *fwEStart(const char *path) { EventInstance *e = Audio::CreateInstance(path); if (e) Audio::start(e); return e; }
static Coro fwEDialTheo(float t) { co_await waitSeconds(t); Audio::Play("event:/new_content/game/10_farewell/endscene_dial_theo"); } // Alarm(num)
static Coro fwEnding() {
	fwE = FwEnding(); fwE.on = true; Audio::SetAmbience(nullptr); // OnBegin: Audio.SetAmbience(null)
	{ char b[48]; fmtTime(sess.time, b, sizeof b); fwE.chapterStr = b; } fwE.fileStr = completeFileTime(prof.time); fwE.chapterText = dialogClean("OPTIONS_SPEEDRUN_CHAPTER") + ":"; speedrunCalculateBaseSizes(); // Added: ShortGameplayFormat(Session.Time), Dialog.FileTime(SaveData.Time), CalculateBaseSizes
	csSideStart(fwTimerEase(), true);
	fwE.attachment.nm = "fw_21-window"; fwE.picture.nm = "fw_21-picture"; fwE.ok.nm = "fw_21-button"; fwE.cursor.nm = "fw_21-cursor";
	co_await waitSeconds(1.f);
	levelPauseLock = false; // the frames are loaded: the cinematic can be paused (and skipped)
	co_await waitSeconds(2.f);
	fwECinIntro = fwEStart("event:/new_content/music/lvl10/cinematic/end_intro"); Audio::SetAmbience(nullptr);
	csSideStart(fwEFade(1.f, 0.f, 4.f)); csSideStart(fwEZoom(1.38f, 1.2f, 4.f));
	co_await sub(fwELoop("0", 2.f));
	co_await sub(fwELoop("0,1,1,0,0,1,1,0*8", 2.f));
	Audio::SetMusic("event:/new_content/music/lvl10/cinematic/end", true, false); fwEAmbience = fwEStart("event:/new_content/env/10_endscene");
	csSideStart(fwEZoom(1.2f, 1.05f, 0.06f, easeCubeOut));
	co_await sub(fwEPlay(fwEFrameData("2-7")));
	co_await sub(fwELoop("7", 1.5f));
	co_await sub(fwEPlay(fwEFrameData("8-10,10*20")));
	std::vector<int> frameData = fwEFrameData("10-13,13*16,14*28,14-17,14*24");
	float num = (float)(frameData.size() + 3) * (1.f / 12.f);
	fwE.fadeColor = 0x000000FFu;
	csSideStart(fwEZoom(1.05f, 1.f, num, easeLinear));
	csSideStart(fwEFade(0.f, 1.f, num * 0.1f, num * 0.85f)); csSideStart(fwEDialTheo(num));
	co_await sub(fwEPlay(frameData));
	fwE.frame = 18; fwE.fade = 1.f;
	co_await waitSeconds(0.5f);
	co_await sub(fwEFade(1.f, 0.f, 1.2f));
	fwE.talkingLoop = true; csSideStart(fwELoop("18*24,19,19,18*6,20,20"));
	co_await waitSeconds(1.f);
	std::vector<std::function<Coro()>> ev; ev.push_back(fwEShowPicture);
	co_await sub(csSay("CH9_END_CINEMATIC", ev));
	Audio::SetMusicParam("end", 1.f); Audio::Play("event:/new_content/game/10_farewell/endscene_photo_zoom");
	for (float p = 0.f; p < 1.f; p += DT / 4.f) { Audio::SetParameter(fwEAmbience, "fade", 1.f - p); fwE.computerFade = p; fwE.picture.sx = fwE.picture.sy = 0.9f + 0.100000024f * p; co_await waitFrame(); }
}
static Coro fwEndingRoutine() { // EndingRoutine (after OnEnd)
	levelPauseLock = true;
	co_await waitSeconds(0.5f);
	if (settings.SpeedrunClock != 0) fwE.showTimer = true;
	while (!csMenuIn.confirm) co_await waitFrame(); // Input.MenuConfirm.Pressed
	Audio::Play("event:/new_content/game/10_farewell/endscene_final_input");
	fwE.showTimer = false;
	csSideStart(fwEZoom(1.f, 0.75f, 5.f, easeCubeIn)); csSideStart(fwEFade(0.f, 1.f, 5.f));
	co_await waitSeconds(4.f);
	for (float p = 0.f; p < 1.f; p += DT / 3.f) { Audio::SetMusicParam("fade", 1.f - p); co_await waitFrame(); }
	Audio::SetMusic(nullptr);
	co_await waitSeconds(1.f);
	fwE.on = false; fwESlidesFlush();
	completeNoSpotlight = true; completeSkipScreen = true; levelComplete(); // Level.CompleteArea(spotlightWipe: false, skipScreenWipe: true, skipCompleteScreen: true)
}
static void fwEndingEnd(bool) { // OnEnd (RemoveOnSkipped = false: the entity stays for EndingRoutine)
	levelPauseLock = true;
	fwE.on = true; fwE.frame = 21; fwE.zoom = 1.f; fwE.fade = 0.f; fwE.fadeColor = 0x000000FFu; fwE.cx = 960.f; fwE.cy = 540.f; fwE.talkingLoop = false;
	fwE.picture.sx = fwE.picture.sy = 1.f; fwE.picture.vis = true; fwE.picture.x = fwE.picture.ox = 960.f; fwE.picture.y = fwE.picture.oy = 540.f; fwE.picture.alpha = 1.f;
	fwE.computerFade = 1.f; fwE.attachment.vis = fwE.cursor.vis = fwE.ok.vis = false;
	tb.active = false; // Scene.Entities.FindFirst<Textbox>()?.RemoveSelf()
	if (!Audio::currentMusicEvent) Audio::SetMusic("event:/new_content/music/lvl10/cinematic/end");
	Audio::SetMusicParam("end", 1.f);
	Audio::Stop(fwECinIntro); fwECinIntro = nullptr; Audio::Stop(fwEAmbience); fwEAmbience = nullptr;
	csSideStart(fwEndingRoutine(), true);
}

// ------------------------------------------------------------------ EventTrigger ch9_hub_transition_out / ch9_end_golden
int fwHubTransOutRoom = -1;
static Coro fwHubTransitionOut(int room, int y, int h) { // Ch9HubTransitionBackgroundToBright: runs while the trigger entity exists (the room is loaded)
	float start = (float)(y + h), end = (float)y;
	while (curRoom == room) {
		float m = clampedMap((float)player.y, start, end);
		for (auto &b : styBg.backdrops) if (b->tags.count("bright")) { b->forceVisible = true; b->fadeAlphaMultiplier = m; }
		co_await waitFrame();
	}
	fwHubTransOutRoom = -1;
}
Coro fwEndGolden() { // FadeWipe(wipeIn: false, white, Duration 1) then OnEndOfFrame: TeleportTo "end-granny", Speed = Zero
	co_await sub(csFadeWipe(false, 1.f, 0xFFFFFFFF));
	fwTeleportTo("end-granny"); player.spdX = player.spdY = 0;
	csFadeAlpha = 0.f;
}

// ------------------------------------------------------------------ NPC10_Gravestone + CS10_Gravestone (map entity gravestone_10 -> csNpc kind 33, convert.py; its node = the BadelineBoost target)
static int fwGsX = 0, fwGsY = 0, fwGsTx = 0, fwGsTy = 0; static bool fwGsAddedBooster = false;
static void fwSpawnBadelineBoost(int tx, int ty) { // Level.Add(new BadelineBoost(new[] { target }, lockCamera: false))
	Ent e; e.d = EntData(); e.d.type = E_BADELINEBOOST; e.type = E_BADELINEBOOST; e.d.x = e.x = e.startX = tx; e.d.y = e.y = e.startY = ty; e.d.nx = tx; e.d.ny = ty; e.d.flags = 0;
	e.roomIdx = curRoom; e.entIdx = (int)ents.size() + 60000;
	loadNewEntity(e); ents.push_back(e);
}
static Coro fwBirdStartleAndFlyAway(const char *tag) { // BirdNPC.StartleAndFlyAway on an Actor bird: Startle(0.8 s CubeOut drift) then FlyAway
	Actor *b = actorFind(tag); if (!b) co_return;
	b->spr.play("jump");
	for (float t = 0.f; t < 0.8f; t += DT) {
		float e = easeCubeOut(fminf(t / 0.8f, 1.f));
		float vx = 100.f + (20.f - 100.f) * e, vy = -100.f + (-20.f + 100.f) * e;
		vx *= (float)(0 - b->facing);
		b->x += vx * DT; b->y += vy * DT;
		co_await waitFrame(); if (!(b = actorFind(tag))) co_return;
	}
	b->spr.play("fly"); b->facing = -b->facing;
	float sx = (float)(b->facing * 20), sy = -40.f;
	while (b->y > (float)FW_ROOM().top()) {
		sx += (float)(b->facing * 140) * DT; sy += -120.f * DT;
		b->x += sx * DT; b->y += sy * DT;
		co_await waitFrame(); if (!(b = actorFind(tag))) co_return;
	}
	b->dead = true;
}
static Coro fwGsStepForward() { co_await sub(csPlayerWalkTo((float)player.x + 8.f)); }
static Coro fwGsBadelineAppears() {
	invDashes = 1; player.dashes = 1;
	float vx = (float)player.x - 12.f, vy = (float)player.y - 10.f;
	displacementAddBurst(vx, vy, 0.5f, 8.f, 32.f, 0.5f);
	bdCreate(vx, vy);
	if (Actor *b = bdActor()) b->facing = 1;
	co_await sub(bdFloatTo(vx, vy - 6.f, 1, false));
}
static Coro fwGsSitDown() { co_await waitSeconds(0.2f); player.dummyAutoAnimate = false; player.csPlay("sitDown"); co_await waitSeconds(0.3f); }
static Coro fwGsBirdStuff() {
	Actor &bird = actorAdd("bird", (float)player.x + 88.f, (float)player.y - 200.f, "gsbird"); // new BirdNPC(player.Position + (88, -200), Modes.None), DisableFlapSfx
	bird.facing = -1; bird.spr.play("fall");
	float fx = bird.x, fy = bird.y, tx = (float)fwGsX + 1.f, ty = (float)fwGsY - 16.f;
	for (float percent = 0.f; percent < 1.f; percent += DT * 0.5f) {
		Actor *b = actorFind("gsbird"); if (!b) co_return;
		float q = easeQuadOut(percent); b->x = fx + (tx - fx) * q; b->y = fy + (ty - fy) * q;
		if (percent > 0.5f) b->spr.play("fly");
		co_await waitFrame();
	}
	if (Actor *b = actorFind("gsbird")) { b->x = tx; b->y = ty; b->spr.play("idle"); }
	co_await waitSeconds(0.5f);
	if (Actor *b = actorFind("gsbird")) b->spr.play("croak");
	co_await waitSeconds(0.6f);
	co_await waitSeconds(0.9f); // Audio.Play bird_squawk
	player.csPlay("idle"); // Audio madeline/stand
	co_await waitSeconds(1.f);
	co_await sub(fwBirdStartleAndFlyAway("gsbird"));
}
static Coro fwGsBadelineRejoin() {
	Actor *b = bdActor(); if (!b) co_return;
	float fx = b->x, fy = b->y, px = (float)player.x, py = (float)player.y;
	for (float p = 0.f; p < 1.f; p += DT / 0.25f) {
		float e = easeCubeIn(p); if (!(b = bdActor())) co_return;
		b->x = fx + (px - fx) * e; b->y = fy + (py - fy) * e; co_await waitFrame();
	}
	displacementAddBurst(csPcx(), csPcy(), 0.5f, 8.f, 32.f, 0.5f);
	invDashes = 2; player.dashes = 2;
	fwBadelineRemove();
}
static Coro fwGravestone() {
	Player &p = player;
	csPlayerFreeze(); p.forceCameraUpdate = true; p.dummyGravity = false; p.spdY = 0.f;
	co_await waitSeconds(0.1f);
	co_await sub(csPlayerWalkToExact(fwGsX - 30));
	co_await waitSeconds(0.1f);
	p.facing = 1;
	co_await waitSeconds(0.2f);
	co_await sub(csZoomTo(160.f, 90.f, 2.f, 3.f));
	p.forceCameraUpdate = false;
	co_await waitSeconds(0.5f);
	std::vector<std::function<Coro()>> ev; ev.push_back(fwGsStepForward); ev.push_back(fwGsBadelineAppears); ev.push_back(fwGsSitDown);
	co_await sub(csSay("CH9_GRAVESTONE", ev));
	co_await waitSeconds(1.f);
	co_await sub(fwGsBirdStuff());
	co_await sub(fwGsBadelineRejoin());
	co_await waitSeconds(0.1f);
	co_await sub(csZoomBack(0.5f));
	co_await waitSeconds(0.3f);
	fwGsAddedBooster = true;
	displacementAddBurst((float)fwGsTx, (float)fwGsTy, 0.5f, 8.f, 32.f, 0.5f);
	fwSpawnBadelineBoost(fwGsTx, fwGsTy);
	co_await waitSeconds(0.2f);
}
static void fwGravestoneEnd(bool) { // OnEnd
	Player &p = player;
	p.facing = 1; p.dummyAutoAnimate = true; p.csAuto(); p.dummyGravity = true; p.setState(StNormal);
	invDashes = 2; p.dashes = 2;
	fwBadelineRemove();
	if (Actor *b = actorFind("gsbird")) b->dead = true;
	if (!fwGsAddedBooster) fwSpawnBadelineBoost(fwGsTx, fwGsTy);
	zoomResetState();
}
void fwGravestoneRoomLoad() { // NPC10_Gravestone ctor + Added
	int n = firstEnt(E_CSNPC, 33); if (n < 0) return;
	const Ent &g = ents[(size_t)n];
	fwGsX = g.x; fwGsY = g.y; fwGsAddedBooster = false;
	fwGsTx = g.d.tiles.size() >= 2 ? (int)(int16_t)g.d.tiles[0] : g.x; fwGsTy = g.d.tiles.size() >= 2 ? (int)(int16_t)g.d.tiles[1] : g.y; // boostTarget = the first node
	if (csHasFlag("gravestone")) { fwSpawnBadelineBoost(fwGsTx, fwGsTy); return; } // Added: the booster exists, no talk
	Talker &t = talkerAdd("gravestone10", -24, -8, 32, 8, [] { // Interact: SetFlag, Scene.Add(CS10_Gravestone), talk.Enabled = false
		csSetFlag("gravestone"); csStart("CS10_Gravestone", fwGravestone(), fwGravestoneEnd);
	});
	t.fixed = true; t.fx = (float)fwGsX; t.fy = (float)fwGsY; t.mustFace = false; t.dax = -0.5f; t.day = -20.f; // DrawAt (-0.5, -20)
	 // PlayerMustBeFacing = false
	t.enabledFn = [] { return !csHasFlag("gravestone"); };
}

// ------------------------------------------------------------------ BirdNPC-on-Actor helpers (the cutscene birds: new BirdNPC(position, Modes.None) added by the scripts)
static Coro fwBirdStartle(const char *tag, float duration = 0.8f, float mx = 1.f, float my = 1.f) { // BirdNPC.Startle (sfx / feathers / Dust.Burst: not modelled)
	Actor *b = actorFind(tag); if (!b) co_return;
	b->spr.play("jump");
	for (float t = 0.f; t < duration; t += DT) {
		float e = easeCubeOut(fminf(t / duration, 1.f));
		float vx = 100.f * mx + (20.f * mx - 100.f * mx) * e, vy = -100.f * my + (-20.f * my + 100.f * my) * e;
		vx *= (float)(0 - b->facing);
		b->x += vx * DT; b->y += vy * DT;
		co_await waitFrame(); if (!(b = actorFind(tag))) co_return;
	}
}
static Coro fwBirdFlyAway(const char *tag, float up = 1.f) { // BirdNPC.FlyAway(upwardsMultiplier)
	Actor *b = actorFind(tag); if (!b) co_return;
	b->spr.play("fly"); b->facing = -b->facing;
	float sx = (float)(b->facing * 20), sy = -40.f * up;
	while (b->y > (float)FW_ROOM().top()) {
		sx += (float)(b->facing * 140) * DT; sy += -120.f * up * DT;
		b->x += sx * DT; b->y += sy * DT;
		co_await waitFrame(); if (!(b = actorFind(tag))) co_return;
	}
	b->dead = true;
}
static Coro fwBirdFlyTo(const char *tag, float tx, float ty, float mult) { // BirdNPC.FlyTo(target, durationMult, relocateSfx)
	Actor *b = actorFind(tag); if (!b) co_return;
	b->spr.play("fly");
	int num = (int)sgn(tx - b->x); if (num != 0) b->facing = num;
	float fx = b->x, fy = b->y, dx = tx - fx, dy = ty - fy;
	float cx = fx + dx * 0.75f, cy = fy + dy * 0.75f - 30.f; // SimpleCurve(position, target, position + (target - position) * 0.75 - (0, 30))
	float duration = sqrtf(dx * dx + dy * dy) / 100.f * mult;
	for (float p = 0.f; p < 0.95f; p += DT / duration) {
		float e = easeSineInOut(p), u = 1.f - e;
		b->x = floorf(u * u * fx + 2.f * u * e * cx + e * e * tx); b->y = floorf(u * u * fy + 2.f * u * e * cy + e * e * ty);
		b->spr.rate = 1.f - p * 0.5f;
		co_await waitFrame(); if (!(b = actorFind(tag))) co_return;
	}
	dustBurst(tx, ty, -PC_PI / 2.f, 8);
	b->x = tx; b->y = ty; b->facing = -1; b->spr.rate = 1.f; b->spr.play("idle");
}
static Coro fwBirdCaw(const char *tag) { // BirdNPC.Caw
	Actor *b = actorFind(tag); if (!b) co_return;
	b->spr.play("croak");
	while (b->spr.frame < 9) { co_await waitFrame(); if (!(b = actorFind(tag))) co_return; }
}
static Actor &fwSpawnCutsceneBird(const char *tag, float x, float y) { Actor &b = actorAdd("bird", x, y, tag); b.depth = -1; b.spr.play("idle"); return b; }

// ------------------------------------------------------------------ CS10_MissTheBird (FlingBirdIntro, !crashes)
static int fwIntroEnt = -1; static bool fwMissZoomDone = false;
static FlingIntroD &fwIntroD() { return flid[(size_t)ents[(size_t)fwIntroEnt].aux]; }
static Coro fwMissZoom() { fwMissZoomDone = false; co_await sub(csZoomTo(160.f, 110.f, 1.5f, 6.f)); fwMissZoomDone = true; }
static Coro fwMissStandUp() {
	while (!fwMissZoomDone) co_await waitFrame();
	co_await waitSeconds(0.2f);
	player.dummyAutoAnimate = true; player.csPlay("idle"); player.csAuto();
	co_await waitSeconds(0.2f);
	player.facing = -1;
	co_await waitSeconds(0.5f);
}
static Coro fwMissStepLeft() { co_await sub(csPlayerWalkTo((float)player.x - 16.f)); }
static Coro fwMissStepRight() { co_await sub(csPlayerWalkTo((float)player.x + 32.f)); }
static Coro fwMissFlicker() {
	co_await waitSeconds(0.5f);
	Audio::Play("event:/new_content/game/10_farewell/glitch_medium");
	co_await sub(mgGlitchRoutine(0.5f, false)); // MoonGlitchBackgroundTrigger.GlitchRoutine(0.5, stayOn: false)
	co_await sub(csPlayerWalkTo((float)player.x - 8.f, true));
	co_await waitSeconds(0.4f);
}
static void fwMissEnv() { // TriggerEnvironmentalEvents: RumbleTrigger.ManuallyTrigger(CutsceneNode "player_skip".X, 0), then the first MoonGlitchBackgroundTrigger.Invoke
	int nx, ny; if (csNodeFind("player_skip", &nx, &ny)) rumbleManual((float)nx, 0.f);
	mgInvokeFirst();
}
static void fwMissStartMusic() { Audio::SetMusic("event:/new_content/music/lvl10/part03"); Audio::SetAmbience("event:/new_content/env/10_voidspiral"); } // StartMusic
static Coro fwMissOpenBlackhole() {
	co_await waitSeconds(0.2f);
	zoomResetState(); csFlash(); levelShake(0.4f);
	{ const Room &rm = map.rooms[(size_t)curRoom]; lsAdd((float)player.x, (float)rm.top(), 80, 240.f, 0.f); lsAdd((float)player.x - 100.f, (float)rm.top(), 90, 240.f, 0.5f); } // two LightningStrikes (x, Bounds.Top) + the sfx
	Audio::Play("event:/new_content/game/10_farewell/lightning_strike");
	// TriggerEnvironmentalEvents: the CutsceneNode "player_skip" RumbleTrigger.ManuallyTrigger is not ported (cutsceneNode is not converted); the MoonGlitch Invoke:
	fwMissEnv(); fwMissStartMusic();
	co_await waitSeconds(1.2f);
}
static Coro fwMissTheBird() {
	Player &p = player; int ei = fwIntroEnt;
	co_await sub(flingBirdIntroGrab(ei));
	FlingIntroD &b = fwIntroD();
	fwSpawnCutsceneBird("mbbird", b.px, b.py); // new BirdNPC(flingBird.Position, Modes.None)
	ents[(size_t)ei].removed = true;
	co_await waitFrame();
	zoomResetState(); levelShake(0.5f);
	p.dummyGravity = true; p.dummyAutoAnimate = false; p.dummyMoving = true; // DummyFriction = false
	p.forceCameraUpdate = true;
	p.spdX = 200.f; p.spdY = 200.f;
	if (Actor *a = actorFind("mbbird")) a->x += 16.f;
	csSideStart(fwBirdStartle("mbbird", 0.5f, 3.f, 0.25f));
	csSideStart([]() -> Coro {
		co_await waitSeconds(0.1f);
		if (Actor *a = actorFind("mbbird")) a->spr.play("hoverStressed");
		co_await waitSeconds(0.8f);
		csSideStart(fwBirdFlyAway("mbbird", 0.2f));
		if (Actor *a = actorFind("mbbird")) a->y += -4.f;
	}());
	while (!p.onGroundAt(p.x, p.y)) p.moveVExact(1);
	timeRate = 0.5f;
	p.csPlay("roll");
	while (p.spdX != 0.f) {
		p.spdX = approach(p.spdX, 0.f, 120.f * DT);
		if (sceneOnInterval(0.1f)) dustBurstFG((float)p.x, (float)p.y, -PC_PI / 2.f, 2);
		co_await waitFrame();
	}
	while (timeRate < 1.f) { timeRate = approach(timeRate, 1.f, 4.f * RAW_DT); co_await waitFrame(); }
	p.spdX = 0.f; p.dummyMoving = false;
	co_await waitSeconds(0.25f);
	csSideStart(fwMissZoom());
	co_await waitSeconds(1.5f);
	p.csPlay("rollGetUp");
	co_await waitSeconds(0.5f);
	p.forceCameraUpdate = false;
	std::vector<std::function<Coro()>> ev;
	ev.push_back(fwMissStandUp); ev.push_back(fwMissStepLeft); ev.push_back(fwMissStepRight); ev.push_back(fwMissFlicker); ev.push_back(fwMissOpenBlackhole);
	co_await sub(csSay("CH9_MISS_THE_BIRD", ev));
	// StartMusic: Session audio (no audio)
}
static void fwMissTheBirdEnd(bool skipped) { // OnEnd (the FlingBird CrashSfxEmitter removal is not modelled)
	Player &p = player;
	timeRate = 1.f; csSetFlag("MissTheBird"); p.forceCameraUpdate = false;
	if (skipped) {
		p.csPlay("idle");
		{ int nx, ny; if (csNodeFind("player_skip", &nx, &ny)) { p.x = nx; p.y = ny; csCamSnapToPlayer(); } } // player.Position = node.Position.Floor(); Camera.Position = player.CameraTarget
		if (fwIntroEnt >= 0) ents[(size_t)fwIntroEnt].removed = true;
		if (Actor *a = actorFind("mbbird")) a->dead = true;
		fwMissEnv(); fwMissStartMusic(); // TriggerEnvironmentalEvents(); StartMusic()
	}
	p.spdX = p.spdY = 0.f; p.dummyAutoAnimate = true; p.csAuto(); p.dummyMoving = false; p.dummyGravity = true;
	p.setState(StNormal);
}

// ------------------------------------------------------------------ CS10_CatchTheBird (FlingBirdIntro, crashes)
static void fwBoostSetAll(bool on) { for (Ent &e : ents) if (e.type == E_BADELINEBOOST && !e.removed) { e.collidable = e.visible = e.active = on; } } // BadelineBoost Active / Visible / Collidable
static Coro fwCatchTwitch() { // BirdTwitches(sfx)
	FlingIntroD &b = fwIntroD(); b.spr.scy = 1.6f;
	while (b.spr.scy > 1.f) { b.spr.scy = approach(b.spr.scy, 1.f, 2.f * DT); co_await waitFrame(); }
}
static Coro fwCatchLooksHurt() {
	co_await waitSeconds(0.8f); co_await sub(fwCatchTwitch()); co_await waitSeconds(0.4f); co_await sub(fwCatchTwitch()); co_await waitSeconds(0.5f);
}
static Coro fwCatchSquawk() {
	co_await waitSeconds(0.6f); co_await sub(fwCatchTwitch()); co_await waitSeconds(0.8f);
	FlingIntroD &b = fwIntroD();
	float bx = b.px, by = b.py;
	ents[(size_t)fwIntroEnt].removed = true; // flingBird.RemoveSelf()
	Actor &a = fwSpawnCutsceneBird("cbbird", bx, by); a.facing = 1; a.spr.play("recover");
	co_await waitSeconds(0.6f);
	if (Actor *c = actorFind("cbbird")) { c->facing = -1; c->spr.play("idle"); c->x += 3.f; }
	co_await waitSeconds(0.4f);
	co_await sub(fwBirdCaw("cbbird"));
}
static Coro fwCatchApproach() {
	player.dummyAutoAnimate = true; player.csAuto();
	co_await waitSeconds(0.25f);
	co_await sub(fwBirdCaw("cbbird"));
	csSideStart(csPlayerWalkTo((float)player.x + 20.f));
	co_await waitSeconds(0.1f);
	co_await sub(fwBirdStartle("cbbird"));
	co_await sub(fwBirdFlyTo("cbbird", (float)player.x + 80.f, (float)player.y, 3.f));
}
static Coro fwCatchApproachAgain() {
	FlingIntroD &b = fwIntroD();
	csSideStart(fwBirdFlyTo("cbbird", b.endX, b.endY, 2.f));
	co_await sub(csPlayerWalkTo((float)player.x + 20.f));
	Audio::WingsSilencedSnapshotBegin(); // snapshot = Audio.CreateSnapshot("snapshot:/game_10_bird_wings_silenced")
	co_await waitSeconds(0.8f);
	if (Actor *a = actorFind("cbbird")) a->dead = true; // bird.RemoveSelf; new BirdNPC(birdWaitPosition, Modes.WaitForLightningOff) (the mode is inert: birds.cpp), Facing right
	Actor &w = fwSpawnCutsceneBird("cbbird", b.endX, b.endY); w.facing = 1;
}
static Coro fwCatchBadelineAppears() {
	co_await sub(csPlayerWalkToExact(player.x + 20, false, 0.5f));
	bdCreate((float)player.x + 24.f, (float)player.y - 8.f);
	displacementAddBurst((float)player.x + 24.f, (float)player.y - 12.f, 0.5f, 8.f, 32.f, 0.5f);
	if (Actor *b = bdActor()) b->facing = -1;
	co_await waitSeconds(0.2f);
}
static Coro fwCatchWaitABeat() { co_await sub(csPlayerWalkToExact(player.x - 4, true, 0.5f)); co_await waitSeconds(0.8f); }
static Coro fwCatchSits() {
	co_await waitSeconds(0.5f);
	co_await sub(csPlayerWalkToExact(player.x - 16, false, 0.25f));
	player.dummyAutoAnimate = false; player.csPlay("sitDown");
	co_await waitSeconds(1.5f);
}
static Coro fwCatchHugs() {
	co_await waitSeconds(1.f);
	if (Actor *b = bdActor()) co_await sub(bdFloatTo(b->x, b->y + 8.f, 0, true)); // FloatTo(..., quickEnd: true, fadeLight: false): quickEnd is not modelled
	bdf.floatness = 0.f;
	if (Actor *b = bdActor()) { b->spr.px = b->spr.py = 0.f; b->spr.play("idle"); }
	co_await waitSeconds(0.5f);
	co_await sub(bdWalkTo((float)player.x - 9.f, 40.f));
	if (Actor *b = bdActor()) { b->facing = 1; }
	co_await waitSeconds(0.2f);
	if (Actor *b = bdActor()) { b->depth = 1; b->spr.play("hug"); }
	co_await waitSeconds(1.f);
}
static Coro fwCatchStandUp() {
	co_await sub(bdWalkTo((bdActor() ? bdActor()->x : 0.f) - 8.f));
	if (Actor *b = bdActor()) b->facing = 1;
	co_await waitSeconds(0.2f);
	player.dummyAutoAnimate = true; player.csAuto();
	levelSnapColorGrade("none"); // NextColorGrade("none", 0.25)
	co_await waitSeconds(0.25f);
}
static Coro fwCatchShiftCamera() {
	Audio::WingsSilencedSnapshotEnd(); // ShiftCameraToBird: Audio.ReleaseSnapshot(snapshot)
	csSideStart(bdFloatToRoutine((float)player.x - 16.f, (float)player.y - 16.f, 1));
	player.facing = 1;
	co_await sub(csZoomAcross(lvZoomFx + 70.f, lvZoomFy, 1.5f, 1.f)); // ZoomAcross(ZoomFocusPoint + (70, 0), 1.5, 1)
	co_await waitSeconds(0.4f);
}
static Coro fwCatchTheBird() {
	Player &p = player; int ei = fwIntroEnt;
	fwBoostSetAll(false);
	co_await sub(flingBirdIntroGrab(ei));
	FlingIntroD &b = fwIntroD();
	b.spr.play("hurt"); b.px += 8.f;
	while (!p.onGroundAt(p.x, p.y)) p.moveVExact(1);
	while (p.collideAt(p.x, p.y)) p.y--;
	timeRate = 0.65f;
	float ground = (float)p.y;
	p.dashes = 1; p.csPlay("roll"); p.spdX = 200.f; p.dummyMoving = true; // DummyFriction = false
	for (float t = 0.f; t < 1.f; t += DT) {
		p.spdX = approach(p.spdX, 0.f, 160.f * DT);
		if (p.spdX != 0.f && sceneOnInterval(0.1f)) dustBurstFG((float)p.x, (float)p.y, -PC_PI / 2.f, 2);
		b.px += DT * 80.f * easeCubeOut(1.f - t); b.py = ground;
		co_await waitFrame();
	}
	p.spdX = 0.f; p.dummyMoving = false; p.dummyGravity = true;
	co_await waitSeconds(0.25f);
	while (timeRate < 1.f) { timeRate = approach(timeRate, 1.f, 4.f * RAW_DT); co_await waitFrame(); }
	p.forceCameraUpdate = false;
	co_await waitSeconds(0.6f);
	p.csPlay("rollGetUp");
	co_await waitSeconds(0.8f);
	// music: reconciliation
	std::vector<std::function<Coro()>> ev;
	ev.push_back(fwCatchLooksHurt); ev.push_back(fwCatchSquawk); ev.push_back(fwCatchApproach); ev.push_back(fwCatchApproachAgain); ev.push_back(fwCatchBadelineAppears);
	ev.push_back(fwCatchWaitABeat); ev.push_back(fwCatchSits); ev.push_back(fwCatchHugs); ev.push_back(fwCatchStandUp); ev.push_back(fwCatchShiftCamera);
	co_await sub(csSay("CH9_CATCH_THE_BIRD", ev));
	co_await sub(csZoomBack(0.5f));
	fwBadelineVanish();
	co_await waitSeconds(0.5f);
	for (Ent &e : ents) if (e.type == E_BADELINEBOOST && !e.removed) { displacementAddBurst(e.fx, e.fy, 0.5f, 8.f, 32.f, 0.5f); break; }
	fwBoostSetAll(true);
	co_await waitSeconds(0.2f);
}
static void fwCatchTheBirdEnd(bool skipped) { // OnEnd (Lightning.ToggleCheck / ToggleEdges of a skip: not ported)
	Audio::WingsSilencedSnapshotEnd(); // OnEnd releases the snapshot too
	Player &p = player; p.forceCameraUpdate = false;
	p.spdX = p.spdY = 0.f; p.dummyGravity = true; p.dummyMoving = false; p.dummyAutoAnimate = true; p.csAuto(); p.setState(StNormal);
	timeRate = 1.f;
	fwBoostSetAll(true);
	fwBadelineRemove();
	FlingIntroD &b = fwIntroD();
	float ex = b.endX, ey = b.endY;
	if (fwIntroEnt >= 0) ents[(size_t)fwIntroEnt].removed = true;
	if (skipped) {
		{ int nx, ny; if (csNodeFind("player_skip", &nx, &ny)) { player.csPlay("idle"); player.x = nx; player.y = ny; csCamSnapToPlayer(); } } // CutsceneNode "player_skip": Position.Floor(), Camera = player.CameraTarget
		if (Actor *a = actorFind("cbbird")) a->dead = true;
		Actor &w = fwSpawnCutsceneBird("cbbird", ex, ey); w.facing = 1; // WaitForLightningOff bird (inert mode)
		levelSnapColorGrade("none");
	}
	zoomResetState();
}

// ------------------------------------------------------------------ FlingBirdIntro wiring + CS10_FreeBird
void fwIntroStart(int ei, bool crashes) { // FlingBirdIntro.OnPlayer: Scene.Add(new CS10_MissTheBird / CS10_CatchTheBird(player, this))
	fwIntroEnt = ei;
	if (!crashes) csStart("CS10_MissTheBird", fwMissTheBird(), fwMissTheBirdEnd);
	else csStart("CS10_CatchTheBird", fwCatchTheBird(), fwCatchTheBirdEnd);
}
void fwIntroPostSpawn(int ei) { // CS10_CatchTheBird.HandlePostCutsceneSpawn(flingBird, level)
	fwBoostSetAll(true);
	FlingIntroD &b = flid[(size_t)ents[(size_t)ei].aux];
	Actor &w = fwSpawnCutsceneBird("cbbird", b.endX, b.endY); w.facing = 1; // BirdNPC(BirdEndPosition, Modes.WaitForLightningOff), FlyAwayUp = false
}

static Coro fwFreeBird() {
	co_await sub(csSay("CH9_FREE_BIRD"));
	co_await sub(csFadeWipe(false, 3.f)); // FadeWipe(wipeIn: false) Duration 3
}
static void fwFreeBirdEnd(bool) { levelComplete(); } // CompleteArea(spotlightWipe: false, skipScreenWipe: true)
void fwFreeBirdStart() { csStart("CS10_FreeBird", fwFreeBird(), fwFreeBirdEnd); } // AscendManager (ch9_ending) after FadeTo(1)

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerFarewellHooks() {
	csAddEvent("ch9_final_room", [](Ent &) {
	int n = sessGetCounter("final_room_deaths");
	if (n == 0 || n == 50) { fwFinalFirst = n == 0; csStart("CS10_FinalRoom", fwFinalRoom(), fwFinalRoomEnd); }
	sessIncCounter("final_room_deaths");
	});
	csAddEvent("ch9_moon_intro", [](Ent &) {
	if (!csHasFlag("moon_intro") && player.state == StIntroJump) {
		float tx = 0.f, ty = 0.f; cameraTargetAt(player.x, player.y, &tx, &ty); fwMoonTargetX = tx + 8.f; // player.CameraTarget.X + 8
		fwMoonBird = firstEnt(E_BIRD);
		csStart("CS10_MoonIntro", fwMoonIntro(), fwMoonIntroEnd);
		return;
	}
	int b = firstEnt(E_BIRD); if (b >= 0) { ents[(size_t)b].removed = true; ents[(size_t)b].visible = false; } // FindFirst<BirdNPC>()?.RemoveSelf()
	invDashes = 1; player.dashes = 1;
	});
	csAddEvent("ch9_hub_intro", [](Ent &) {
	if (csHasFlag("hub_intro")) return;
	fwSpawnPoint(&fwHubSpawnX, &fwHubSpawnY);
	fwHubLocks.clear();
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_LOCKBLOCK && !ents[i].removed) fwHubLocks.push_back((int)i);
	std::sort(fwHubLocks.begin(), fwHubLocks.end(), [](int a, int b) { return ents[(size_t)a].y < ents[(size_t)b].y; }); // locks.Sort(by Y)
	for (int li : fwHubLocks) ents[(size_t)li].visible = false;
	fwHubBooster = firstEnt(E_BOOSTER);
	if (fwHubBooster >= 0) ents[(size_t)fwHubBooster].visible = false;
	csStart("CS10_HubIntro", fwHubIntro(), fwHubIntroEnd);
	});
	csAddEvent("ch9_badeline_helps", [](Ent &) {
	if (csHasFlag("badeline_helps")) return;
	fwSpawnPoint(&fwBhSpawnX, &fwBhSpawnY);
	csStart("CS10_BadelineHelps", fwBadelineHelps(), fwBadelineHelpsEnd);
	});
	csTickHooks.push_back(fwDisperseUpdate); csWorldHooks.push_back(fwDisperseRender);
	csHudHooks.push_back(fwFarewellHud);
	csAddEvent("ch9_farewell", [](Ent &) {
	fwFarewellFade = 0.f; levelSnapColorGrade("none"); // TimerStopped / TimerHidden / SaveQuitDisabled: the port has no in-level chapter timer
	levelSaveQuitDisabled = true; /* CS10_Farewell.Awake */ csStart("CS10_Farewell", fwFarewell(), fwFarewellEnd);
	});
	csHudHooks.push_back(fwEndingHud);
	csAddRoomHook([]() { // the entity goes with its scene (Restart Chapter / Return to Map from the pause menu mid-cinematic); LevelEndingHook: Audio.Stop(cinIntro)
		if (!fwE.on) return;
		fwE = FwEnding(); fwESlidesFlush();
		Audio::Stop(fwECinIntro); fwECinIntro = nullptr; Audio::Stop(fwEAmbience); fwEAmbience = nullptr;
	});
	csAddEvent("ch9_ending", [](Ent &) {
	csPlayerFreeze(); player.dummyAutoAnimate = false; // Sprite.Rate = 0 (the pose freezes)
	levelSaveQuitDisabled = true; levelPauseLock = true; /* CS10_Ending.Awake */ csStart("CS10_Ending", fwEnding(), fwEndingEnd);
	});
	csAddEvent("ch9_hub_transition_out", [](Ent &e) {
	if (fwHubTransOutRoom == curRoom) return; // the Coroutine component is already running
	fwHubTransOutRoom = curRoom;
	csSideStart(fwHubTransitionOut(curRoom, e.y, e.h), true);
	});
	csAddEvent("ch9_end_golden", [](Ent &) { csSideStart(fwEndGolden()); });
	csAddRoomHook(fwGravestoneRoomLoad);
	fwIntroCutsceneStart = fwIntroStart; fwIntroPostCutsceneSpawn = fwIntroPostSpawn;
}
