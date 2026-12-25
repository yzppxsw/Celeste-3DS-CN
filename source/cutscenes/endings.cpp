// endings.cpp - chapter ending cutscenes (CS01..CS08_Ending family), translated from the decompiled classes step by step.
// Built on cutscenes/runtime.cpp's runner; events from csEvents ("end_city", "end_oldsite_awake", "ch7_summit", "ch8_door") and
// starter polls for the entity-driven ones (ResortRoofEnding, NPC06_Badeline_Crying, NPC06_Granny_Ending).
//
// Presentation that the port has no system for is left out, never replaced: audio, particles, Displacement bursts, Level.ZoomTo /
// ZoomBack (waits keep their duration), BadelineAutoAnimator/PlayerHair, the Bonfire entity modes, the player's
// bagdown/sleep/sitDown/hug/shaking frames (the pose stays as it is), the CS06_BossEnd hug pictures, the CS08 vignette/stat screen.
// Those are listed in ROADMAP.md.
//
// CH 7's credits are credits_flight.cpp (CS07_Credits flight, started from the Summit AreaComplete) + credits.cpp (Credits.cs).
#include "game_internal.h"

// (the shared helpers - firstEnt, endingDone, csPcx/csPcy, BadelineDummy, csCamToDelayed, csWaitRaw - moved to cutscenes/npc.cpp)

// ------------------------------------------------------------------ CS01_Ending (Forsaken City)
static float e1BonfireX = 0;
static Coro e1EndCityTrigger() { // EndCityTrigger
	Player &p = player;
	co_await waitSeconds(0.2f);
	co_await sub(csPlayerWalkTo(e1BonfireX - 12.f));
	co_await waitSeconds(0.2f);
	p.facing = 1;
	p.dummyAutoAnimate = false;
	p.anim = A_DUCK; // Sprite.Play("duck")
	co_await waitSeconds(0.5f);
	// bonfire.SetMode(Bonfire.Mode.Lit): the Bonfire entity has no modes in the port
	co_await waitSeconds(1.f);
	p.anim = A_IDLE; // Sprite.Play("idle")
	co_await waitSeconds(0.4f);
	p.dummyAutoAnimate = true;
	co_await sub(csPlayerWalkTo(e1BonfireX - 24.f));
	co_await waitSeconds(0.4f);
	p.dummyAutoAnimate = false;
	p.facing = 1; // Sprite.Play("sleep"): the sleep frames are not banked
	co_await waitSeconds(4.f);
	Actor &bird = actorAdd("bird", (float)p.x + 88.f, (float)p.y - 200.f, "end1bird"); // new BirdNPC(player.Position + (88, -200), Modes.None)
	bird.facing = -1; bird.spr.play("fall");
	float fx = bird.x, fy = bird.y, tx = (float)p.x + 1.f, ty = (float)p.y - 12.f;
	for (float percent = 0.f; percent < 1.f; percent += DT * 0.5f) {
		float q = easeQuadOut(percent);
		bird.x = fx + (tx - fx) * q; bird.y = fy + (ty - fy) * q;
		if (percent > 0.5f) bird.spr.play("fly");
		co_await waitFrame();
	}
	bird.x = tx; bird.y = ty;
	bird.spr.play("idle");
	co_await waitSeconds(0.5f);
	bird.spr.play("croak");
	co_await waitSeconds(0.6f);
	co_await waitSeconds(0.9f); // bird_squawk sfx
	bird.spr.play("sleep");
	co_await waitFrame();
	co_await waitSeconds(2.f);
}
std::vector<std::function<Coro()>> e1Events() { std::vector<std::function<Coro()>> v; v.push_back(e1EndCityTrigger); return v; }
static Coro csEndCity() {
	Player &p = player;
	p.setState(StDummy);
	p.dashes = 1;
	co_await waitSeconds(0.5f);
	co_await sub(csPlayerWalkTo(e1BonfireX + 40.f)); // DummyWalkTo(bonfire.X + 40)
	co_await waitSeconds(1.5f);
	p.facing = -1;
	co_await waitSeconds(0.5f);
	co_await sub(csSay("CH1_END", e1Events()));
	co_await waitSeconds(0.3f);
}
static void endCityOnEnd(bool) { csPlayerRelease(); player.dummyAutoAnimate = true; endingDone(); }

// ------------------------------------------------------------------ CS02_Ending (Old Site, awake at the phone)
int e2Phone = -1;
static Coro csEndAwake() {
	Player &p = player;
	p.setState(StDummy);
	p.dashes = 1;
	// while (player.Light.Alpha > 0) Light.Alpha -= dt * 1.25: the light fade is lighting (not ported); its frames still pass
	for (float a = 1.f; a > 0.f; a -= DT * 1.25f) co_await waitFrame();
	co_await waitSeconds(1.f);
	float px = e2Phone >= 0 ? (float)ents[e2Phone].x : (float)p.x;
	co_await sub(csPlayerWalkTo(px - 4.f));
	co_await waitSeconds(0.2f);
	p.facing = 1;
	co_await waitSeconds(0.5f);
	p.visible = false; // player.Visible = false
	if (e2Phone >= 0 && ents[e2Phone].aux >= 0 && ents[e2Phone].aux < (int)payd.size()) { // payphone.Sprite.PlayRoutine("pickUp")
		Sprite &ps = payd[ents[e2Phone].aux].sp;
		ps.play("pickUp");
		while (ps.animating) co_await waitFrame();
	}
	co_await waitSeconds(0.25f);
	co_await waitSeconds(6.f); // sequence_phone_ringtone_loop
	if (e2Phone >= 0 && ents[e2Phone].aux >= 0 && ents[e2Phone].aux < (int)payd.size()) payd[ents[e2Phone].aux].sp.play("talkPhone");
	co_await sub(csSay("CH2_END_PHONECALL"));
	co_await waitSeconds(0.3f);
}
static void endAwakeOnEnd(bool) { player.visible = true; csPlayerRelease(); endingDone(); }

// ------------------------------------------------------------------ CS02_DreamingPhonecall (Old Site room 13, EventTrigger "end_oldsite_dream"): the dream phone call, the payphone eats the dream
// Replaces the legacy csEnd2 flow (the dialog started by dialogTick + the teleport of startWake2). csEnd2 stays as the "this scene runs" marker the pause menu reads (its skip fade timing).
// Not modelled: the ringtone loop / music cues / sfx (no-op Audio), player.Light (lighting: its fade frames still pass), Level.ZoomTo's view zoom,
// payphone VertexLight and its Tween, Payphone.Blink.X += 1 (the blink overlay offset), Leader.StoreStrawberries / RestoreStrawberries (followers are not carried over the room change).
int dpPhone = -1;                                       // the Payphone entity
static PayData *dpPay() { return dpPhone >= 0 && ents[dpPhone].aux >= 0 && ents[dpPhone].aux < (int)payd.size() ? &payd[ents[dpPhone].aux] : nullptr; }
static Coro dpPlay(const char *anim) { // Sprite.PlayRoutine(id): Play, then wait while Animating
	PayData *pd = dpPay(); if (!pd) co_return;
	pd->sp.play(anim);
	while (pd->sp.animating) co_await waitFrame();
}
static Coro dpWireFalls() { // WireFalls: Curve.Begin falls with an accelerating speed until it is past the room's right edge
	co_await waitSeconds(0.5f);
	int w = firstEnt(E_WIRE); if (w < 0) co_return;
	WireData &wd = wired[ents[w].aux]; float sx = 0.f, sy = 0.f;
	while (wd.bx < (float)map.rooms[curRoom].right()) {
		sx += 0.7f * 200.f * DT; sy += 1.f * 200.f * DT;
		wd.bx += sx * DT; wd.by += sy * DT;
		co_await waitFrame();
	}
}
static Coro dpShadowMadeline() { // CS02_DreamingPhonecall.ShowShadowMadeline
	co_await sub(csZoomTo(240.f, 116.f, 2.f, 0.5f)); // level.ZoomTo((240, 116), 2, 0.5)
	if (dpPhone >= 0) { bdCreate((float)ents[dpPhone].x + 32.f, (float)ents[dpPhone].y - 24.f); bdVanishFx((float)ents[dpPhone].x + 32.f, (float)ents[dpPhone].y - 24.f); } // new BadelineDummy(payphone.Position + (32, -24)); Appear(level)
	co_await waitSeconds(0.2f);
	co_await sub(dpPlay("jumpBack"));
	co_await sub(dpPlay("scare"));
	co_await waitSeconds(1.2f);
}
std::vector<std::function<Coro()>> dpEvents() { std::vector<std::function<Coro()>> v; v.push_back(dpShadowMadeline); return v; }
static Coro cs02DreamingPhonecall() {
	Player &p = player;
	p.setState(StDummy);
	p.dashes = 1;
	co_await waitSeconds(0.3f);
	for (float a = 1.f; a > 0.f; a -= DT * 2.f) co_await waitFrame(); // while (player.Light.Alpha > 0) Light.Alpha -= dt * 2
	co_await waitSeconds(3.2f);
	float px = dpPhone >= 0 ? (float)ents[dpPhone].x : (float)p.x;
	co_await sub(csPlayerWalkTo(px - 24.f));
	co_await waitSeconds(1.5f);
	p.facing = -1;
	co_await waitSeconds(1.5f);
	p.facing = 1;
	co_await waitSeconds(0.25f);
	co_await sub(csPlayerWalkTo(px - 4.f));
	co_await waitSeconds(1.5f);
	p.visible = false;
	co_await sub(dpPlay("pickUp"));
	co_await waitSeconds(1.f);
	if (PayData *pd = dpPay()) pd->sp.play("talkPhone");
	co_await sub(csSay("CH2_DREAM_PHONECALL", dpEvents()));
	if (Actor *evil = bdActor()) { // evil.Vanish(): P_Vanish burst, RemoveSelf
		bdVanishFx(evil->x, evil->y);
		evil->dead = true;
		co_await waitSeconds(1.f);
	}
	csSideStart(dpWireFalls());
	levelShake(0.2f); // payphone.Broken = true; the light tween is lighting
	co_await sub(dpPlay("transform"));
	co_await waitSeconds(0.4f);
	co_await sub(dpPlay("eat"));
	if (PayData *pd = dpPay()) pd->sp.play("monsterIdle");
	co_await waitSeconds(1.2f);
	co_await sub(csFadeWipe(false, 0.5f)); // level.EndCutscene(); new FadeWipe(level, wipeIn: false, EndCutscene) (Duration 0.5)
}
static void cs02DreamingPhonecallEnd(bool) { // CS02_DreamingPhonecall.OnEnd: the dream ends in end_0, waking up
	csFadeAlpha = 0.f; csResetZoom(); // level.ResetZoom()
	for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == "end_0") { enterRoom((int)i, true); break; }
	player.visible = true; player.setState(StIntroWake); player.introTimer = 189;
	sessDreaming = false; // level.Session.Dreaming = false
	csEnd2 = false;
	game_log("chapter end: woke from the dream phone call");
}

// ------------------------------------------------------------------ CS03_Ending (Celestial Resort roof smash)
// The ghost (AngryOshiro dummy), the roof's wobble/fall (ResortRoofEnding.Wobble/BeginFalling) and the lightning sprite are
// presentation without a system in the port; their durations are kept so the player's timeline stays exact.
static int e3Roof = -1; static bool e3Rumble = false;
static Coro e3GhostSmash(float topDelay, bool final) { // GhostSmash(topDelay, final): up 0.5 s, down 0.125 s, then back up / settle
	for (float p = 0.f; p < 1.f; p += DT * 2.f) co_await waitFrame();
	if (topDelay > 0) co_await waitSeconds(topDelay);
	for (float p = 0.f; p < 1.f; p += DT * 8.f) co_await waitFrame();
	// angryOshiro.Squish(); Level.Shake(0.5); roof.StartShaking(0.5)
	e3Rumble = true;
	if (!final) for (float p = 0.f; p < 1.f; p += DT * 16.f) co_await waitFrame();
	player.dummyAutoAnimate = false; // player.Sprite.Play("shaking"): the frames are not banked
	if (!final) co_await waitSeconds(0.5f);
}
static Coro e3GhostSmashEvent() { co_await sub(e3GhostSmash(0.f, false)); }
std::vector<std::function<Coro()>> e3Events() { std::vector<std::function<Coro()>> v; v.push_back(e3GhostSmashEvent); return v; }
static Coro e3OshiroTurns() { co_await waitSeconds(1.f); co_await waitSeconds(0.2f); } // OshiroTurns (the oshiro sprite flips)
std::vector<std::function<Coro()>> e3Events2() { std::vector<std::function<Coro()>> v; v.push_back(e3OshiroTurns); return v; }
static Coro e3RunPlayerRight() { co_await waitSeconds(0.75f); co_await sub(csPlayerRunTo((float)player.x + 128.f)); }
static Coro e3MoveGhost() { co_await waitSeconds(0.f); } // MoveGhostTo(roof.X + 40, roof.Y - 12): invisible here, no gameplay effect
static Coro csEndRoof() {
	Player &p = player;
	const Room &rm = map.rooms[curRoom];
	p.setState(StDummy); p.forceCameraUpdate = false;
	csSideStart(csPlayerRunTo((float)(ents[e3Roof].x + ents[e3Roof].d.w) - 32.f, true));
	co_await waitFrame();
	p.dummyAutoAnimate = false;
	co_await waitSeconds(0.5f);
	csSideStart(e3MoveGhost());
	co_await waitSeconds(1.f);
	p.dummyAutoAnimate = true;
	co_await sub(csZoomTo(130.f, 60.f, 2.f, 0.5f)); // level.ZoomTo(new Vector2(130, 60), 2, 0.5)
	p.facing = -1;
	co_await waitSeconds(0.5f);
	co_await sub(csSay("CH3_OSHIRO_CHASE_END", e3Events()));
	co_await sub(e3GhostSmash(0.5f, true));
	// Audio.SetMusic(null); BgFlash alpha 1; Distort.GameRate = 0; the lightning sprite
	co_await waitFrame();
	celesteFreeze(0.3f);
	co_await waitFrame();
	e3Rumble = false;
	co_await waitSeconds(0.2f);
	csFlash(0xFFFFFFFF); // level.Flash(Color.White)
	p.dummyGravity = false;
	p.anim = A_FALLSLOW; // Sprite.Play("fall")
	co_await waitFrame();
	timeRate = 0.01f; // Engine.TimeRate = 0.01
	p.anim = A_FALLFAST;
	p.dummyGravity = true;
	p.spdY = -200.f; p.spdX = 300.f;
	for (float t = 0.f; t < 2.f; t += DT) { // the ghost falls; bgFlash.Alpha / TimeRate approach 1 at RawDeltaTime * 0.6
		timeRate = approach(timeRate, 1.f, RAW_DT * 0.6f);
		co_await waitFrame();
	}
	// level.DirectionalShake(up, 0.5)
	co_await waitSeconds(1.f);
	while (!p.onGroundAt(p.x, p.y) && p.y < rm.bottom()) p.moveV(1, false); // while (!OnGround()) player.MoveV(1)
	p.dummyAutoAnimate = false;
	p.anim = A_TIRED; // Sprite.Play("tired")
	for (Ent &o : ents) if (o.type == E_ANGRYOSHIRO && !o.removed) { o.removed = true; o.collidable = false; } // angryOshiro.RemoveSelf()
	Actor &osh = actorAdd("oshiro", (float)(rm.left() + 110), (float)p.y, "end3oshiro"); // new Entity((Bounds.Left + 110, player.Y)) + SpriteBank "oshiro"
	osh.spr.play("fall"); osh.facing = 1;
	{ float cx0 = camX, cy0 = camY; cameraTargetAt(p.x, p.y, &camX, &camY); float tx = camX, ty = camY + 40.f; camX = cx0; camY = cy0;
	  co_await sub(csCamTo(tx, ty, 1.f, easeCubeOut)); } // CameraTo(player.CameraTarget + (0, 40), 1, CubeOut)
	co_await waitSeconds(1.5f);
	// Audio.SetMusic("event:/music/lvl3/intro")
	co_await waitSeconds(3.f);
	osh.spr.play("recover"); // chat_get_up sfx
	{ float target = osh.y + 4.f; while (osh.y != target) { osh.y = approach(osh.y, target, 6.f * DT); co_await waitFrame(); } }
	co_await waitSeconds(0.6f);
	co_await sub(csSay("CH3_ENDING", e3Events2()));
	csSideStart(csCamTo(camX - 80.f, camY, 3.f));
	co_await waitSeconds(0.5f);
	osh.facing = -1;
	co_await waitSeconds(0.2f);
	for (float t = 0.f; osh.x > (float)(rm.left() - 16);) { // oshiro walks out to the left, bobbing
		osh.x -= 40.f * DT;
		t += DT * 2.f;
		osh.spr.py = sinf(t) * 2.f;
		co_await waitFrame();
	}
	csSideStart(csCamTo(camX + 80.f, camY, 2.f));
	co_await waitSeconds(1.2f);
	p.dummyAutoAnimate = true;
	co_await sub(csPlayerWalkTo((float)p.x - 16.f));
	co_await waitSeconds(2.f);
	p.facing = 1;
	co_await waitSeconds(1.f);
	p.forceCameraUpdate = false;
	csSideStart(e3RunPlayerRight()); // player.Add(new Coroutine(RunPlayerRight()))
}
static void endRoofOnEnd(bool) { timeRate = 1.f; csPlayerRelease(); csCamRelease(); player.dummyAutoAnimate = true; endingDone(); }
bool startEndRoof() { // ResortRoofEnding.Awake: Add(new CS03_Ending(this, player)) while the oshiroEnding flag is unset
	if (player.dead) return false;
	int r = -1;
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_ROOFENDING && !ents[i].removed && ents[i].roomIdx == curRoom) { r = (int)i; break; }
	if (r < 0 || ents[r].triggered) return false;
	ents[r].triggered = true;
	e3Roof = r;
	csStart("CS03_Ending", csEndRoof(), endRoofOnEnd);
	return true;
}

// CS06_BossEnd + NPC06_Badeline_Crying: cutscenes/ch6.cpp

// ------------------------------------------------------------------ CS06_Ending (granny + theo at the mountain car)
static Coro e6GrannyEnter() {
	Actor *bad = bdActor(), *gr = actorFind("end6granny"); if (!bad || !gr) co_return;
	co_await waitSeconds(0.25f);
	bad->facing = 1;
	co_await waitSeconds(0.1f);
	gr->visible = true;
	csSideStart(bdFloatToRoutine(bad->x - 10.f, bad->y, 1));
	co_await sub(csActorMoveTo(*gr, (float)player.x + 40.f, (float)player.y, false, 30.f, "walk", "idle"));
}
static Coro e6TheoEnter() {
	Actor *bad = bdActor(), *th = actorFind("end6theo"); if (!bad || !th) co_return;
	player.facing = -1;
	bad->facing = -1;
	co_await waitSeconds(0.25f);
	co_await sub(csCamTo(camX - 40.f, camY, 1.f));
	th->visible = true;
	csSideStart(csCamToDelayed(camX + 40.f, camY, 2.f, 1.f));
	csSideStart(bdFloatToRoutine(bad->x + 6.f, bad->y + 4.f, -1));
	co_await sub(csActorMoveTo(*th, (float)player.x - 32.f, (float)player.y, false, 72.f, "run", "idle"));
	th->spr.play("tired");
}
static Coro e6MaddyTurnsRight() {
	co_await waitSeconds(0.1f);
	player.facing = 1;
	co_await waitSeconds(0.1f);
	if (Actor *b = bdActor()) co_await sub(bdFloatTo(b->x - 2.f, b->y + 10.f, -1, false));
	co_await waitSeconds(0.1f);
}
static Coro e6BadelineTurnsRight() { co_await waitSeconds(0.1f); if (Actor *b = bdActor()) b->facing = 1; co_await waitSeconds(0.1f); }
static Coro e6BadelineTurnsLeft() { co_await waitSeconds(0.1f); if (Actor *b = bdActor()) b->facing = -1; co_await waitSeconds(0.1f); }
static Coro e6WaitAbit() { co_await waitSeconds(0.4f); }
static Coro e6TurnToLeft() {
	co_await waitSeconds(0.1f);
	player.facing = -1;
	co_await waitSeconds(0.05f);
	if (Actor *b = bdActor()) b->facing = -1;
	co_await waitSeconds(0.1f);
}
static Coro e6TheoYoloEnd() { co_await waitSeconds(0.8f); if (Actor *t = actorFind("end6theo")) t->spr.play("yoloEnd"); } // Alarm(0.8): yoloEnd
static Coro e6TheoRaiseFist() {
	if (Actor *t = actorFind("end6theo")) t->spr.play("yolo");
	csSideStart(e6TheoYoloEnd());
	co_await waitFrame();
}
static Coro e6TheoStopTired() { if (Actor *t = actorFind("end6theo")) t->spr.play("idle"); co_await waitFrame(); }
std::vector<std::function<Coro()>> e6Events() {
	std::vector<std::function<Coro()>> v;
	v.push_back(e6GrannyEnter); v.push_back(e6TheoEnter); v.push_back(e6MaddyTurnsRight); v.push_back(e6BadelineTurnsRight); v.push_back(e6BadelineTurnsLeft);
	v.push_back(e6WaitAbit); v.push_back(e6TurnToLeft); v.push_back(e6TheoRaiseFist); v.push_back(e6TheoStopTired);
	return v;
}
static Coro csEndReflect() {
	Player &p = player;
	p.setState(StDummy);
	co_await waitSeconds(1.f);
	p.dashes = 1;
	invDashes = 1; // level.Session.Inventory.Dashes = 1
	bdCreate(csPcx(), csPcy()); bdVanishFx(csPcx(), csPcy() + 4.f); // new BadelineDummy(player.Center); Appear(silent)
	bdf.speed = 80.f; // FloatSpeed
	co_await sub(bdFloatTo((float)p.x + 24.f, (float)p.y - 20.f, -1, false));
	co_await sub(csZoomTo(160.f, 120.f, 2.f, 1.f)); // level.ZoomTo(new Vector2(160, 120), 2, 1)
	co_await sub(csSay("CH6_ENDING", e6Events()));
	p.dummyAutoAnimate = false; // Sprite.Play("bagdown"): the frame is not banked
}
static void endReflectOnEnd(bool) { csPlayerRelease(); csCamRelease(); endingDone(); }
bool startEndReflect() { // NPC06_Granny_Ending.Update: the player is on the ground -> CS06_Ending
	if (csHasFlag("ch6_ending_started") || player.dead || !player.onGround) return false;
	int g = firstEnt(E_CSNPC, 20); // granny_06_ending
	int t = firstEnt(E_CSNPC, 31); // theo_06_ending
	if (g < 0 || t < 0) return false;
	csSetFlag("ch6_ending_started");
	Actor &ga = actorAdd("granny", (float)ents[g].x, (float)ents[g].y, "end6granny"); // Visible = false; Scale.X = -1
	ga.facing = -1; ga.visible = false; ga.spr.play("idle");
	Actor &th = actorAdd("theo", (float)ents[t].x, (float)ents[t].y, "end6theo");     // Visible = false; gravity
	th.visible = false; th.spr.play("idle"); th.onUpdate = [](Actor &a) { theoGravity(a); }; // NPC06_Theo_Ending.Update: speedY += 400 dt until a Solid is below
	ents[g].removed = true; ents[t].removed = true;
	csStart("CS06_Ending", csEndReflect(), endReflectOnEnd);
	return true;
}

// ------------------------------------------------------------------ CS07_Ending (the summit top)
float end7Tx = 0, end7Ty = 0;
static Coro e7WaitABit() { co_await waitSeconds(3.f); }
static Coro e7SitDown() {
	Player &p = player;
	co_await waitSeconds(0.5f);
	p.dummyAutoAnimate = true;
	co_await sub(csPlayerWalkTo((float)p.x + 16.f, false, 0.25f));
	co_await waitSeconds(0.1f);
	p.dummyAutoAnimate = false; // Sprite.Play("sitDown"): the frames are not banked
	co_await waitSeconds(1.f);
}
static Coro e7BadelineApproaches() {
	Player &p = player;
	co_await waitSeconds(0.5f);
	if (Actor *b = bdActor()) b->facing = -1;
	co_await waitSeconds(1.f);
	if (Actor *b = bdActor()) b->facing = 1;
	co_await waitSeconds(1.f);
	csSideStart(csCamTo(camX + 88.f, camY, 6.f)); // CameraTo(Camera.Position + (88, 0), 6, CubeInOut)
	bdf.speed = 40.f; // FloatSpeed
	co_await sub(bdFloatTo((float)p.x - 10.f, (float)p.y - 4.f, 0, true));
	co_await waitSeconds(0.5f);
}
std::vector<std::function<Coro()>> e7Events() { std::vector<std::function<Coro()>> v; v.push_back(e7WaitABit); v.push_back(e7SitDown); v.push_back(e7BadelineApproaches); return v; }
static Coro csEndSummit() {
	Player &p = player;
	p.setState(StDummy);
	co_await sub(csPlayerWalkTo(end7Tx));
	co_await waitSeconds(0.25f);
	csSideStart(csCamTo(end7Tx - 160.f, end7Ty - 130.f, 3.f)); // CameraTo(target + (-160, -130), 3, CubeInOut)
	p.facing = 1;
	co_await waitSeconds(1.f);
	p.anim = A_IDLE;
	p.dummyAutoAnimate = false;
	p.dashes = 1;
	invDashes = 1; // level.Session.Inventory.Dashes = 1
	bdCreate(csPcx(), csPcy()); playerSplitParticles(); displacementAddBurst(csPcx(), csPcy(), 0.4f, 8.f, 32.f, 0.5f); // new BadelineDummy(player.Center); CreateSplitParticles; Displacement.AddBurst(player.Center, 0.4, 8, 32, 0.5)
	if (Actor *b = bdActor()) b->facing = 1;
	co_await sub(bdFloatTo(end7Tx - 10.f, end7Ty - 30.f, 1, false));
	co_await waitSeconds(0.5f);
	co_await sub(csSay("CH7_ENDING", e7Events()));
	co_await waitSeconds(1.f);
}
static void endSummitOnEnd(bool) { player.dummyAutoAnimate = true; csPlayerRelease(); csCamRelease(); endingDone(); }

// ------------------------------------------------------------------ CS08_EnterDoor + CS08_Ending (Epilogue)
// The CS08_Ending vignette (GFX.Portraits final1..5 / finalbg, e8Vig*), the stat counters, the file time and the version number
// (e8EndingRoutine) are ported, then the area completes.
float e8TargetX = 0;
static Coro e8Walk() { co_await sub(csPlayerWalkToExact((int)e8TargetX, false, 0.7f)); } // DummyWalkToExact(targetX, false, 0.7)
static Coro csEnterDoor() {
	csPlayerFreeze();
	csSideStart(e8Walk());
	csSideStart(csZoomTo(e8TargetX - camX, 90.f, 2.f, 2.f)); // level.ZoomTo(new Vector2(targetX - Camera.X, 90), 2, 2); FadeWipe(level, wipeIn: false) Duration = 2
	co_await sub(csFadeWipe(false, 2.f));
}
static const char *endPieKey() { // CS08_Ending: SaveData.Instance.TotalStrawberries buckets
	int b = (int)prof.totalBerries;
	return b < 20 ? "EP_PIE_DISAPPOINTED" : b < 50 ? "EP_PIE_GROSSED_OUT" : b < 90 ? "EP_PIE_OKAY" : b < 150 ? "EP_PIE_REALLY_GOOD" : "EP_PIE_AMAZING";
}
static Coro e8BadelineEmerges() {
	Player &p = player;
	displacementAddBurst(csPcx(), csPcy(), 0.5f, 8.f, 32.f, 0.5f); // Level.Displacement.AddBurst(player.Center, 0.5, 8, 32, 0.5)
	invDashes = 1; p.dashes = 1;
	bdCreate((float)p.x, (float)p.y); // new BadelineDummy(player.Position)
	if (Actor *b = bdActor()) b->facing = 1;
	co_await sub(bdFloatTo((float)p.x - 12.f, (float)p.y - 16.f, 1, false));
}
static Coro e8OshiroEnters() {
	Player &p = player;
	co_await sub(csFadeWipe(false, 1.5f)); // FadeWipe out, then fade = 1
	co_await waitSeconds(0.25f);
	Actor *gr = actorFind("end8granny"), *th = actorFind("end8theo"), *bad = bdActor();
	if (!gr || !th || !bad) co_return;
	float x = (float)p.x;
	p.x = (int)(gr->x + 8.f);
	bad->x = (float)p.x + 12.f;
	p.facing = -1;
	bad->facing = -1;
	gr->x = x + 8.f;
	th->x += 16.f;
	Actor &osh = actorAdd("oshiro", gr->x - 24.f, gr->y + 4.f, "end8oshiro"); // new Entity((granny.X - 24, granny.Y + 4)) + OshiroSprite(1)
	osh.spr.play("idle"); osh.facing = 1;
	csSideStart(csFadeWipe(true, 1.f)); // fade = 0; FadeWipe(level, wipeIn: true) Duration = 1
	co_await waitSeconds(0.25f);
	while (osh.y > gr->y - 4.f) { osh.y -= DT * 32.f; co_await waitFrame(); }
}
static Coro e8OshiroSettles() {
	Actor *osh = actorFind("end8oshiro"), *gr = actorFind("end8granny"); if (!osh || !gr) co_return;
	float fx = osh->x, fy = osh->y, tx = osh->x + 40.f, ty = osh->y + 8.f;
	for (float p = 0.f; p < 1.f; p += DT) { osh->x = fx + (tx - fx) * p; osh->y = fy + (ty - fy) * p; co_await waitFrame(); }
	gr->facing = 1;
	co_await waitFrame();
}
static Coro e8MaddyTurns() { co_await waitSeconds(0.1f); player.facing = -player.facing; co_await waitSeconds(0.1f); }
std::vector<std::function<Coro()>> e8Events() { std::vector<std::function<Coro()>> v; v.push_back(e8BadelineEmerges); v.push_back(e8OshiroEnters); v.push_back(e8OshiroSettles); v.push_back(e8MaddyTurns); return v; }
// CS08_Ending.EndingRoutine: after 0.5 s the strawberry / death counters and the file time slide up from below, the version fades in,
// the confirm press then ends the chapter (Level.CompleteArea). Drawn in the 1920x1080 HUD space by a csHudHooks entry.
// CS08_Ending: the vignette pictures (Image components, drawn in the HUD space after the black fade)
static bool e8FadeBlack = false, e8VigVisible = false; static float e8VigAlpha = 0.f, e8VigScale = 1.f, e8VigRot = 0.f, e8VigX = 960.f, e8VigY = 540.f, e8BgAlpha = 1.f, e8BgBlack = 0.f; static int e8VigSub = -1, e8BgSub = -1;
static int e8FinalIndex() { int b = (int)prof.totalBerries; return b < 20 ? 1 : b < 50 ? 2 : b < 90 ? 3 : b < 150 ? 4 : 5; } // SaveData.TotalStrawberries buckets
void e8VigHud() {
	if (!e8FadeBlack && !e8VigVisible) return;
	uiHires = true; plat_ui(true);
	if (e8FadeBlack) rect(0, 0, UI_W, UI_H, 0x000000FFu); // Draw.Rect(-10, -10, 1940, 1100, Black * fade)
	if (e8VigVisible) {
		if (e8BgSub >= 0) { const Sub &u = subs[e8BgSub]; drawCalls++; plat_alpha = 1.f; plat_tint_mode(true); plat_draw(u.page, u.x, u.y, u.w, u.h, 0.f, 0.f, 0.f, 0.f, 1.f, 1.f, e8BgBlack > 0.f ? 0x000000FFu : 0); plat_tint_mode(false); } // vignettebg (Color.Black at first, then White)
		if (e8VigSub >= 0) { const Sub &u = subs[e8VigSub]; drawCalls++; plat_alpha = e8VigAlpha; plat_draw_rot(u.page, u.x, u.y, u.w, u.h, e8VigX * HS, e8VigY * HS, u.w / 2.f, u.h / 2.f, e8VigScale, e8VigScale, e8VigRot, 0); plat_alpha = 1.f; }
	}
	plat_ui(false); uiHires = false;
}
static Coro e8VignetteIn() { // Cutscene: vignette fade-in (1 s), hold (2 s)
	char nm[32]; snprintf(nm, sizeof nm, "pt/final%d", e8FinalIndex());
	e8VigSub = findSub(nm); e8BgSub = findSub("pt/finalbg");
	e8VigVisible = true; e8BgBlack = 1.f; e8VigAlpha = 0.f; e8VigX = 960.f; e8VigY = 540.f;
	for (float p = 0.f; p < 1.f; p += DT) {
		e8VigAlpha = p * p * p; e8VigScale = 1.f + 0.25f * (1.f - p); e8VigRot = 0.05f * (1.f - p);
		co_await waitFrame();
	}
	e8VigAlpha = 1.f; e8BgBlack = 0.f;
	co_await waitSeconds(2.f);
	for (float p2 = 0.f; p2 < 1.f; p2 += DT / 1.f) {
		float n = easeCubeOut(p2);
		e8VigY = 540.f + 140.f * n; e8VigScale = 0.65f + 0.35f * (1.f - n); e8VigRot = -0.025f * n;
		co_await waitFrame();
	}
}
static Coro e8VignetteRecentre() { // after the pie dialog: recentre (2 s), then OnEnd sets the final pose
	float fy = e8VigY, fs = e8VigScale, fr = e8VigRot;
	for (float p3 = 0.f; p3 < 1.f; p3 += DT / 2.f) {
		float n = easeCubeOut(p3);
		e8VigY = fy + (540.f - fy) * n; e8VigScale = fs + (1.f - fs) * n; e8VigRot = fr + (0.f - fr) * n;
		co_await waitFrame();
	}
	e8VigX = 960.f; e8VigY = 540.f; e8VigScale = 1.f; e8VigRot = 0.f; e8VigAlpha = 1.f; e8BgBlack = 0.f; // OnEnd
}
static StrawberriesCounter *e8Strawbs = nullptr; static DeathsCounter *e8Deaths = nullptr;
float e8CounterY = 1180.f, e8VersionAlpha = 0.f; static bool e8ShowVersion = false, e8CountersOn = false; static std::string e8TimeText;
void e8Hud() {
	if (!e8CountersOn) return;
	uiHires = true; plat_ui(true);
	e8Strawbs->render(960.f - 170.f, e8CounterY); e8Deaths->render(960.f + 170.f, e8CounterY);
	float tw = 0.f, th = 0.f; activeMeasure(e8TimeText.c_str(), tw, th);
	speedrunDrawTime(960.f - tw / 2.f, e8CounterY + 100.f, e8TimeText);
	if (settings.SpeedrunClock != 0 && e8VersionAlpha > 0.f) versionNumberAndVariants("1.4.0.0", 1.f, e8VersionAlpha); // AreaComplete.VersionNumberAndVariants
	plat_ui(false); uiHires = false;
}
static Coro e8EndingRoutine() {
	levelPauseLock = true;
	co_await waitSeconds(0.5f);
	uint64_t ms = prof.time / 10000, secs = ms / 1000; char tb[48];
	snprintf(tb, sizeof tb, "%d:%02d:%02d.%03d", (int)(secs / 3600), (int)((secs / 60) % 60), (int)(secs % 60), (int)(ms % 1000)); // (int)TotalHours + "\\:mm\\:ss\\.fff"
	e8TimeText = tb;
	delete e8Strawbs; delete e8Deaths;
	e8Strawbs = new StrawberriesCounter(true, (int)prof.totalBerries, 175, true);
	e8Deaths = new DeathsCounter(0, true, (int)prof.totalDeaths);
	e8CountersOn = true; e8CounterY = 1180.f; e8VersionAlpha = 0.f; e8ShowVersion = false;
	for (float p = 0.f; p < 1.f; p += DT / 0.5f) {
		e8CounterY = 1180.f + (940.f - 1180.f) * easeCubeOut(p);
		e8Strawbs->update(); e8Deaths->update();
		co_await waitFrame();
	}
	e8ShowVersion = true;
	for (float t = 0.f; t < 0.25f; t += DT) { e8VersionAlpha = approach(e8VersionAlpha, 1.f, DT * 5.f); e8Strawbs->update(); e8Deaths->update(); co_await waitFrame(); }
	while (!input.jumpPressed()) { // Input.MenuConfirm.Pressed
		e8VersionAlpha = approach(e8VersionAlpha, 1.f, DT * 5.f); e8Strawbs->update(); e8Deaths->update();
		co_await waitFrame();
	}
	e8ShowVersion = false;
	for (float t = 0.f; t < 0.25f; t += DT) { e8VersionAlpha = approach(e8VersionAlpha, 0.f, DT * 5.f); co_await waitFrame(); }
	e8CountersOn = false;
}
static Coro csEndEpilogue() {
	Player &p = player;
	e8FadeBlack = false; e8VigVisible = false; e8CountersOn = false;
	csSideStart(csFadeWipe(true, 0.5f)); // new FadeWipe(level, wipeIn: true) (the EnterDoor wipe left the screen black)
	csPlayerFreeze();
	co_await waitSeconds(1.f);
	co_await sub(csPlayerWalkToExact(p.x + 16));
	co_await waitSeconds(0.25f);
	co_await sub(csSay("EP_CABIN", e8Events()));
	co_await sub(csFadeWipe(false, 1.5f)); // FadeWipe out (Duration 1.5), fade = 1
	e8FadeBlack = true; csFadeAlpha = 0.f; // the cutscene's own black rect (drawn under the vignette) takes over from the wipe
	co_await sub(csSay("EP_PIE_START"));
	co_await waitSeconds(0.5f);
	co_await sub(e8VignetteIn());
	co_await sub(csSay(endPieKey()));
	co_await waitSeconds(0.25f);
	co_await sub(e8VignetteRecentre());
	co_await sub(e8EndingRoutine());
}
static Coro e8SkippedEnding() { co_await sub(e8EndingRoutine()); endingDone(); }
static void endEpilogueOnEnd(bool skipped) {
	csFadeAlpha = 0.f;
	if (!skipped) { csPlayerRelease(); csCamRelease(); endingDone(); return; } // the coroutine has already run EndingRoutine
	// CS08_Ending.OnEnd: the vignette in its final pose, the textbox removed, then EndingRoutine (the counters and the confirm press) with the pause locked
	char nm[32]; snprintf(nm, sizeof nm, "pt/final%d", e8FinalIndex());
	e8VigSub = findSub(nm); e8BgSub = findSub("pt/finalbg");
	e8FadeBlack = true; e8VigVisible = true; e8BgBlack = 0.f; e8VigX = 960.f; e8VigY = 540.f; e8VigScale = 1.f; e8VigRot = 0.f; e8VigAlpha = 1.f;
	tb.active = false;
	levelPauseLock = true;
	csSideStart(e8SkippedEnding(), true);
}
bool e8Pending = false;
bool startEpilogueEnding() { // level.Add(new CS08_Ending()) once the "inside" room is loaded
	if (!e8Pending || csRunning || player.dead) return false;
	e8Pending = false;
	int g = firstEnt(E_CSNPC, 23), t = firstEnt(E_CSNPC, 32); // NPC08_Granny / NPC08_Theo
	if (g >= 0) { Actor &a = actorAdd("granny", (float)ents[g].x, (float)ents[g].y, "end8granny"); a.facing = -1; a.spr.play("idle"); ents[g].removed = true; }
	if (t >= 0) { Actor &a = actorAdd("theo", (float)ents[t].x, (float)ents[t].y, "end8theo"); a.facing = -1; a.spr.play("idle"); ents[t].removed = true; }
	levelSaveQuitDisabled = true; // CS08_Ending.OnBegin
	csStart("CS08_Ending", csEndEpilogue(), endEpilogueOnEnd);
	return true;
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerEndingsHooks() {
	csAddEvent("end_city", [](Ent &e) {
	(void)e;
	if (csRunning) return;
	int bf = firstEnt(E_BONFIRE);
	e1BonfireX = bf >= 0 ? (float)ents[bf].x : (float)player.x + 40.f;
	csStart("CS01_Ending", csEndCity(), endCityOnEnd);
	});
	csAddEvent("end_oldsite_awake", [](Ent &e) {
	(void)e;
	if (csRunning) return;
	e2Phone = firstEnt(E_PAYPHONE);
	csStart("CS02_Ending", csEndAwake(), endAwakeOnEnd);
	});
	csAddEvent("end_oldsite_dream", [](Ent &) {
	if (csRunning) return;
	dpPhone = firstEnt(E_PAYPHONE);
	csEnd2 = true;
	csStart("CS02_DreamingPhonecall", cs02DreamingPhonecall(), cs02DreamingPhonecallEnd);
	});
	csAddStarter(startEndRoof);
	csAddStarter(startEndReflect);
	csAddEvent("ch7_summit", [](Ent &e) {
	if (csRunning) return;
	end7Tx = (float)(e.x + (e.d.w >> 1)); // base.Center.X
	end7Ty = (float)(e.y + e.d.h);         // base.Bottom
	csStart("CS07_Ending", csEndSummit(), endSummitOnEnd);
	});
	csHudHooks.push_back(e8VigHud);
	csHudHooks.push_back(e8Hud);
	csAddEvent("ch8_door", [](Ent &e) {
	if (csRunning || e8Pending) return;
	e8TargetX = (float)e.x; // CS08_EnterDoor(player, base.Left)
	csStart("CS08_EnterDoor", csEnterDoor(), [](bool) { // OnEnd (end of frame): unload the level, session level "inside", respawn at (Left, Top), Add(CS08_Ending)
		csPlayerRelease();
		for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == "inside") { enterRoom((int)i, true); break; }
		e8Pending = true;
	});
	});
	csAddStarter(startEpilogueEnding);
}
