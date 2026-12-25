// credits_flight.cpp - CS07_Credits (Celeste/CS07_Credits.cs): the chapter 7 credits flight. Part 1: the cutscene's state, its per-frame
// Update / PostUpdate (auto walk, Badeline following, camera), FadeTo, SetupLevel and NextLevel (room swap through enterRoom).
// Not started from anywhere yet: the Routine, the CreditsTrigger events and Credits.cs follow, and the hook into the chapter 7 ending
// is only added with them (nothing here runs until then).
// Not modelled: Level.SnapColorGrade(credits) (effects on hold), MInput.Disabled, DashAssist, Audio.BusMuted, Level.InCredits.
#include "game_internal.h"

static bool ccAutoWalk = true, ccAutoCamera = true, ccBadelineAutoFloat = true, ccBadelineAutoWalk = false;
static float ccFade = 1.f, ccBadelineWalkApproach = 0.f, ccWalkOffset = 0.f, ccBadelineFromX = 0.f, ccBadelineFromY = 0.f;
std::string ccEvent; // CS07_Credits.Event (set by a CreditsTrigger)
static float ccCameraOffX = 0.f, ccCameraOffY = 0.f;

static void ccCameraTarget(float *tx, float *ty) { // Player.CameraTarget: position - half view + Level.CameraOffset, clamped to the room
	const Room &r = map.rooms[curRoom];
	float x = (float)player.x - VIEW_W / 2.0f + ccCameraOffX, y = (float)player.y - VIEW_H / 2.0f + ccCameraOffY;
	x = fmaxf((float)r.left(), fminf(x, (float)(r.right() - VIEW_W)));
	y = fmaxf((float)r.top(), fminf(y, (float)(r.bottom() - VIEW_H)));
	*tx = x; *ty = y;
}
static Coro ccFadeTo(float value) { // FadeTo
	while ((ccFade = approach(ccFade, value, DT * 0.5f)) != value) co_await waitFrame();
	ccFade = value;
}
static Coro ccSetupLevel() { // SetupLevel
	levelSnapColorGrade("credits"); // Level.SnapColorGrade("credits")
	while (player.dead) co_await waitFrame();
	bdCreate((float)player.x + 16.f, (float)player.y - 16.f);
	bdf.floatness = 4.f;
	ccBadelineAutoFloat = true; ccBadelineAutoWalk = false; ccBadelineWalkApproach = 0.f;
	invDashes = 1; player.dashes = 1;
	player.setState(StDummy);
	player.facing = -1;
	ccAutoWalk = true; ccAutoCamera = true;
	ccCameraOffX = 70.f; ccCameraOffY = -24.f;
	ccCameraTarget(&camX, &camY);
}
static Coro ccNextLevel(const char *name) { // NextLevel: unload, Session.Level = name, spawn at GetSpawnPoint(bounds top-left), Wipe.Cancel
	int to = -1;
	for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == name) to = (int)i;
	if (to >= 0) enterRoom(to, true, map.rooms[to].left(), map.rooms[to].top());
	co_await waitFrame();
	co_await waitFrame();
}
static void ccBadelineWalkStep() { // CS07_Credits.Update: badelineAutoWalk follows Player.GetChasePosition(TimeActive, 0.35 + sin(walkOffset) * 0.1)
	Actor *b = bdActor();
	if (!b || !ccBadelineAutoWalk) return;
	ChaseRec c;
	if (!chaseStateAt(0.35f + sinf(ccWalkOffset) * 0.1f, c)) return;
	if (player.onGround) ccWalkOffset += DT; // (chaseState.OnGround: the records do not keep it; the player's current flag stands in)
	if (ccBadelineWalkApproach >= 1.f) {
		b->x = (float)c.x; b->y = (float)c.y;
		const char *an = c.anim < A_COUNT ? chaseAnimName[c.anim] : "idle";
		if (b->spr.has(an)) b->spr.play(an);
		b->facing = c.facing;
	} else {
		float t = ccBadelineWalkApproach; // Vector2.Lerp(badelineWalkApproachFrom, chaseState.Position, approach)
		b->x = ccBadelineFromX + ((float)c.x - ccBadelineFromX) * t; b->y = ccBadelineFromY + ((float)c.y - ccBadelineFromY) * t;
	}
}
static void ccUpdate() { // CS07_Credits.Update (the player part): auto walk to the left, jump ledges, cap the speed
	Player &p = player;
	if (p.dead) return;
	if (ccAutoWalk) {
		if (p.onGround) {
			p.spdX = -44.8f;
			bool wall = p.collideAt(p.x - 20, p.y);
			bool gap = !p.collideAt(p.x - 8, p.y + 1) && !p.collideAt(p.x - 8, p.y + 32);
			if (wall || gap) { p.jump(); p.autoJump = true; p.autoJumpTimer = wall ? 0.6f : 2.f; }
		} else p.spdX = -64.f;
	}
	if (ccBadelineAutoFloat) {
		Actor *b = bdActor();
		if (b) {
			float k = 1.f - powf(0.01f, DT);
			b->x += ((float)p.x + 16.f - b->x) * k; b->y += ((float)p.y - 16.f - b->y) * k;
			b->facing = -1;
		}
	}
	ccBadelineWalkStep();
	if (fabsf(p.spdX) > 90.f) p.spdX = approach(p.spdX, 90.f * sgn(p.spdX), 1000.f * DT);
}
static void ccPostUpdate() { // CS07_Credits.PostUpdate: the camera follows Player.CameraTarget
	Player &p = player;
	if (p.dead || !ccAutoCamera) return;
	float tx, ty; ccCameraTarget(&tx, &ty);
	if (!p.onGround) ty = (camY * 2.f + ty) / 3.f;
	float k = 1.f - powf(0.01f, DT);
	camX += (tx - camX) * k; camY += (ty - camY) * k;
	camX = (float)(int)tx;
}

// ---- part 2: events (CS07_Credits.DoEvent and its helpers) and the first rooms of Routine
static bool ccDummyFriction = true; static float ccBgFade = 0.f; static bool ccOverrideDash = false; static float ccOverrideDashX = 0.f, ccOverrideDashY = 0.f;
static void ccSetBgFade(float alpha) { ccBgFade = alpha; } // SetBgFade: fillbg.Color = Black * alpha (the Fill backdrop; drawn by the flight's render in part 3)
static void ccApplyPlayerFlags() { player.dummyMoving = !ccDummyFriction; } // DummyFriction / DummyMaxspeed false = the dummy state skips friction and the speed cap
static void ccPlayerJump(int direction) { // PlayerJump
	Player &p = player;
	p.facing = direction; ccDummyFriction = false; p.dummyAutoAnimate = true;
	p.spdX = (float)(direction * 120);
	p.jump(); p.autoJump = true; p.autoJumpTimer = 2.f;
}
static void ccStartDash(float dx, float dy) { // player.OverrideDashDirection = dir; StateMachine.State = player.StartDash()
	ccOverrideDash = true; ccOverrideDashX = dx; ccOverrideDashY = dy;
	float len = sqrtf(dx * dx + dy * dy); player.lastAimX = dx / len; player.lastAimY = dy / len; // Input.GetAimVector of the overridden MoveX / MoveY
	input.moveX = (int)dx; input.moveY = (int)dy;
	player.setState(player.startDash());
}
static Coro ccEventWaitJumpDash() {
	ccAutoWalk = false; ccDummyFriction = true;
	co_await waitSeconds(0.1f);
	ccPlayerJump(-1);
	co_await waitSeconds(0.2f);
	ccStartDash(-1.f, -1.f);
	co_await waitSeconds(0.6f);
	ccOverrideDash = false;
	player.setState(StDummy);
	ccAutoWalk = true;
}
static Coro ccBadelineCombine() {
	Actor *b = bdActor(); if (!b) co_return;
	float fx = b->x, fy = b->y;
	ccBadelineAutoFloat = false;
	for (float p = 0.f; p < 1.f; p += DT / 0.25f) {
		float e = p * p * p; // Ease.CubeIn
		b = bdActor(); if (!b) co_return;
		b->x = fx + ((float)player.x - fx) * e; b->y = fy + ((float)player.y - fy) * e;
		co_await waitFrame();
	}
	b = bdActor(); if (b) b->visible = false;
	displacementAddBurst((float)player.x, (float)player.y, 0.4f, 8.f, 32.f, 0.5f); // Level.Displacement.AddBurst(player.Position, 0.4, 8, 32, 0.5)
}
static Coro ccEventWaitJumpDoubleDash() {
	Player &p = player;
	ccAutoWalk = false; ccDummyFriction = true;
	co_await waitSeconds(0.1f);
	p.facing = 1;
	co_await waitSeconds(0.25f);
	co_await sub(ccBadelineCombine());
	p.dashes = 2;
	co_await waitSeconds(0.5f);
	p.facing = -1;
	co_await waitSeconds(0.7f);
	ccPlayerJump(-1);
	co_await waitSeconds(0.4f);
	ccStartDash(-1.f, -1.f);
	co_await waitSeconds(0.6f);
	ccStartDash(-1.f, 0.f);
	co_await waitSeconds(0.6f);
	ccOverrideDash = false;
	p.setState(StDummy);
	ccAutoWalk = true;
	while (!p.onGround) co_await waitFrame();
	ccAutoWalk = false; ccDummyFriction = true;
	p.dashes = 2;
	co_await waitSeconds(0.5f);
	p.facing = 1;
	co_await waitSeconds(1.f);
	{ Actor *b = bdActor(); if (b) { b->x = (float)p.x; b->y = (float)p.y; b->visible = true; } }
	displacementAddBurst((float)p.x, (float)p.y, 0.4f, 8.f, 32.f, 0.5f); // Level.Displacement.AddBurst(player.Position, 0.4, 8, 32, 0.5)
	ccBadelineAutoFloat = true;
	p.dashes = 1;
	co_await waitSeconds(0.8f);
	p.facing = -1;
	ccAutoWalk = true; ccDummyFriction = false;
}
static Coro ccDoEvent(std::string e); // defined after the events below
static Coro ccWaitForPlayer() { // WaitForPlayer
	while (player.x > map.rooms[curRoom].left() + 160) {
		if (!ccEvent.empty()) co_await sub(ccDoEvent(ccEvent));
		ccEvent.clear();
		co_await waitFrame();
	}
}

static Coro ccBadelineApproachWalking() { // BadelineApproachWalking
	while (ccBadelineWalkApproach < 1.f) {
		bdf.floatness = approach(bdf.floatness, 0.f, DT * 8.f);
		ccBadelineWalkApproach = approach(ccBadelineWalkApproach, 1.f, DT * 0.6f);
		co_await waitFrame();
	}
}
// Routine, rooms credits-summit .. credits-walking (the Credits object, the fillbg backdrop and the rooms from credits-tree on follow).
static Coro ccRoutineFirstRooms() {
	co_await waitSeconds(3.f);
	ccSetBgFade(0.f);
	csSideStart(ccFadeTo(0.f));
	co_await sub(ccSetupLevel());
	co_await sub(ccWaitForPlayer());
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.1f);
	co_await sub(ccNextLevel("credits-dashes"));
	co_await sub(ccSetupLevel());
	csSideStart(ccFadeTo(0.f));
	co_await sub(ccWaitForPlayer());
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.2f);
	co_await sub(ccNextLevel("credits-walking"));
	co_await sub(ccSetupLevel());
	csSideStart(ccFadeTo(0.f));
	co_await waitSeconds(5.8f);
	ccBadelineAutoFloat = false;
	co_await waitSeconds(0.5f);
	{ Actor *b = bdActor(); if (b) b->facing = 1; }
	co_await waitSeconds(0.5f);
	ccAutoWalk = false;
	player.spdX = player.spdY = 0.f;
	player.facing = 1;
	co_await waitSeconds(1.5f);
	{ Actor *b = bdActor(); if (b) b->facing = -1; }
	co_await waitSeconds(1.f);
	{ Actor *b = bdActor(); if (b) { b->facing = -1; ccBadelineFromX = b->x; ccBadelineFromY = b->y; } }
	ccBadelineAutoWalk = true;
	csSideStart(ccBadelineApproachWalking());
	co_await waitSeconds(0.7f);
	ccAutoWalk = true;
	player.facing = -1;
	co_await sub(ccWaitForPlayer());
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.3f);
}

// ---- part 3a: CreditsTrigger, the ClimbDown / Wait events and the rest of Routine (credits-tree .. credits-prologue)
static bool ccActive = false; // CS07_Credits.Instance != null
bool creditsActiveGet() { return ccActive; }
void ccTriggerEntered(const std::string &ev) { if (ccActive) ccEvent = ev; } // CreditsTrigger.OnEnter
static float ccCreditsBottomTimer = 0.f; // Credits.BottomTimer (advanced by Credits.cs, part 3b)
static bool ccOshiroHalt = false;
static Coro ccEventClimbDown() {
	Player &p = player;
	ccAutoWalk = false; ccDummyFriction = true;
	co_await waitSeconds(0.1f);
	ccPlayerJump(-1);
	co_await waitSeconds(0.4f);
	while (!p.collideAt(p.x - 1, p.y)) co_await waitFrame();
	p.dummyAutoAnimate = false; p.csPlay("wallslide");
	while (p.collideAt(p.x - 1, p.y + 32)) {
		p.createWallSlideParticles(-1);
		p.spdY = fminf(p.spdY, 40.f);
		co_await waitFrame();
	}
	ccPlayerJump(1);
	co_await waitSeconds(0.4f);
	while (!p.collideAt(p.x + 1, p.y)) co_await waitFrame();
	p.dummyAutoAnimate = false; p.csPlay("wallslide");
	while (!p.collideAt(p.x, p.y + 32)) {
		p.createWallSlideParticles(1);
		p.spdY = fminf(p.spdY, 40.f);
		co_await waitFrame();
	}
	ccPlayerJump(-1);
	co_await waitSeconds(0.4f);
	ccAutoWalk = true;
}
static Coro ccEventWait() { // (BirdNPC.AutoFly = true: the credits-city bird is a regular map BirdNPC, the port has no AutoFly)
	Player &p = player;
	{ Actor *b = bdActor(); if (b) b->spr.play("idle"); }
	ccBadelineAutoWalk = false; ccAutoWalk = false; ccDummyFriction = true;
	co_await waitSeconds(0.1f);
	p.dummyAutoAnimate = false;
	p.spdX = p.spdY = 0.f;
	co_await waitSeconds(0.5f);
	p.csPlay("lookUp");
	co_await waitSeconds(2.f);
	co_await waitSeconds(0.1f);
	p.csPlay("idle");
	co_await waitSeconds(1.f);
	ccAutoWalk = true; ccDummyFriction = false; p.dummyAutoAnimate = true; p.csAuto();
	ccBadelineAutoWalk = true; ccBadelineWalkApproach = 0.f;
	{ Actor *b = bdActor(); if (b) { ccBadelineFromX = b->x; ccBadelineFromY = b->y; b->spr.play("walk"); } }
	while (ccBadelineWalkApproach < 1.f) { ccBadelineWalkApproach += DT * 4.f; co_await waitFrame(); }
}
static Coro ccBadelineAround(float sx, float sy, float ax, float ay, const char *tag) { // BadelineAround
	Actor *b = actorFind(tag);
	bool removeAtEnd = !strcmp(tag, "ccBadeline2");
	if (!b) { b = &actorAdd("badeline", sx, sy, tag); b->depth = -1; }
	b->spr.play("fallSlow");
	float angle = atan2f(sy - ay, sx - ax), dx = ax - sx, dy = ay - sy, dist = sqrtf(dx * dx + dy * dy);
	for (float p = 0.f; p < 1.f; p += DT / 3.f) {
		b = actorFind(tag); if (!b) co_return;
		float n = p * 2.f, yoyo = p <= 0.5f ? p * 2.f : 1.f - (p - 0.5f) * 2.f;
		float r = dist + yoyo * 16.f + sinf(p * ((float)M_PI * 2.f) * 4.f) * 5.f, a = angle - n * ((float)M_PI * 2.f);
		b->x = ax + cosf(a) * r; b->y = ay + sinf(a) * r;
		b->facing = (int)sgn(ax - b->x);
		if (!removeAtEnd) player.facing = (int)sgn(b->x - (float)player.x);
		if (sceneOnInterval(0.1f)) trailAddActor(*b, 0xAC3232FFu); // TrailManager.Add(badeline, Player.NormalHairColor)
		co_await waitFrame();
	}
	b = actorFind(tag); if (!b) co_return;
	if (removeAtEnd) { bdVanishFx(b->x, b->y); b->dead = true; } else b->spr.play("laugh");
}
static Coro ccOshiroMove(float tx, float ty, float maxspeed) { // NPC.MoveTo for the sweeping Oshiro (ccOshiroHalt = Coroutine.RemoveSelf)
	Actor *a = actorFind("ccOshiro"); if (!a) co_return;
	float speed = 0.f;
	while (!ccOshiroHalt && (a->x != tx || a->y != ty)) {
		speed = approach(speed, maxspeed, 160.f * DT);
		csApproachV(&a->x, &a->y, tx, ty, speed * DT);
		co_await waitFrame();
		if (!(a = actorFind("ccOshiro"))) co_return;
	}
}
static Coro ccRoutineRestRooms() {
	Player &p = player;
	co_await sub(ccNextLevel("credits-tree"));
	co_await sub(ccSetupLevel());
	Petals *petals = new Petals(); styFg.backdrops.emplace_back(petals); // Level.Foreground.Backdrops.Add(new Petals())
	ccAutoCamera = false; p.forceCameraUpdate = false;
	float targetX = camX - 220.f, targetY = camY + 32.f;
	camX -= 100.f;
	ccBadelineWalkApproach = 1.f; ccBadelineAutoFloat = false; ccBadelineAutoWalk = true; bdf.floatness = 0.f;
	csSideStart(ccFadeTo(0.f));
	csSideStart(csCamTo(targetX, targetY, 12.f, easeLinear));
	co_await waitSeconds(3.5f);
	{ Actor *b = bdActor(); if (b) b->spr.play("idle"); }
	ccBadelineAutoWalk = false;
	co_await waitSeconds(0.25f);
	ccAutoWalk = false;
	p.csPlay("idle"); p.spdX = p.spdY = 0.f; p.dummyAutoAnimate = false; p.facing = 1;
	co_await waitSeconds(0.5f);
	p.csPlay("sitDown");
	co_await waitSeconds(4.f);
	{ Actor *b = bdActor(); if (b) b->spr.play("laugh"); }
	co_await waitSeconds(1.75f);
	co_await sub(ccFadeTo(1.f));
	for (size_t i = 0; i < styFg.backdrops.size(); i++) if (styFg.backdrops[i].get() == petals) { styFg.backdrops.erase(styFg.backdrops.begin() + (long)i); break; }
	co_await waitSeconds(1.f);
	ccSetBgFade(0.4f);
	// credits-clouds: the second Player (PlayerSpriteMode.Badeline at the BadelineOffset trigger) cannot be created, the port has one Player
	co_await sub(ccNextLevel("credits-clouds"));
	co_await sub(ccSetupLevel());
	ccAutoWalk = false; p.spdX = p.spdY = 0.f; ccAutoCamera = false;
	{ Actor *b = bdActor(); if (b) b->visible = false; }
	csSideStart(ccFadeTo(0.f));
	camY -= 100.f;
	csSideStart(csCamTo(camX, camY + 160.f, 12.f, easeLinear));
	{ float playerHighJump = 0.f;
	  for (float t = 0.f; t < 10.f; t += DT) {
		if (((t > 3.f && t < 6.f) || t > 9.f) && p.spdY < 0.f && p.onGroundAt(p.x, p.y + 4)) playerHighJump = 0.25f;
		if (playerHighJump > 0.f) { playerHighJump -= DT; p.spdY = -200.f; }
		co_await waitFrame();
	  } }
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.5f);
	// credits-resort: Oshiro sweeping; the dusty boxes (DustGraphic / brokenbox decals) and the bird are not ported
	co_await sub(ccNextLevel("credits-resort"));
	co_await sub(ccSetupLevel());
	csSideStart(ccFadeTo(0.f));
	ccBadelineWalkApproach = 1.f; ccBadelineAutoFloat = false; ccBadelineAutoWalk = true; bdf.floatness = 0.f;
	float ox = 0.f, oy = 0.f;
	for (const Ent &e : ents) if (e.type == E_CREDITSTRIG && !e.removed && entString(e.d) == "Oshiro") { ox = (float)e.d.x; oy = (float)e.d.y; }
	{ Actor &o = actorAdd("oshiro", ox, oy + 4.f, "ccOshiro"); o.depth = -60; o.spr.play("sweeping"); ccOshiroHalt = false; }
	co_await waitSeconds(4.8f);
	float otx = ox + 116.f, oty = oy + 4.f;
	csSideStart(ccOshiroMove(otx, oty, 10.f));
	co_await waitSeconds(2.f);
	ccAutoCamera = false;
	co_await sub(csCamTo((float)(map.rooms[curRoom].left() + 64), (float)map.rooms[curRoom].top(), 2.f));
	co_await waitSeconds(5.f);
	// the bird's fall-in / croak / startle fly-away: a BirdNPC cannot be spawned from a cutscene yet
	ccOshiroHalt = true;
	{ Actor *o = actorFind("ccOshiro"); if (o) o->spr.play("putBroomAway"); } // (the broom Image placed at animation frame 10 is not placed)
	co_await waitSeconds(0.5f);
	co_await waitSeconds(0.6f);
	{ Actor *o = actorFind("ccOshiro"); if (o) o->spr.play("move"); }
	ccOshiroHalt = false;
	co_await sub(ccOshiroMove(otx + 14.f, oty, 40.f));
	{ Actor *o = actorFind("ccOshiro"); if (o) o->spr.play("idle"); }
	co_await waitSeconds(2.f);
	co_await waitSeconds(0.75f);
	{ Actor *o = actorFind("ccOshiro"); if (o) o->facing = -1; }
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.6f);
	co_await sub(ccNextLevel("credits-wallslide"));
	co_await sub(ccSetupLevel());
	ccBadelineAutoFloat = false; bdf.floatness = 0.f;
	{ Actor *b = bdActor(); if (b) { b->spr.play("idle"); b->facing = 1; } }
	for (const Ent &e : ents) if (e.type == E_CREDITSTRIG && !e.removed && entString(e.d) == "BadelineOffset") { Actor *b = bdActor(); if (b) { b->x = (float)e.d.x + 8.f; b->y = (float)e.d.y + 16.f; } }
	csSideStart(ccFadeTo(0.f));
	csSideStart(ccWaitForPlayer());
	for (;;) { Actor *b = bdActor(); if (!b || !(p.x > b->x - 16.f)) break; co_await waitFrame(); }
	{ Actor *b = bdActor(); if (b) b->facing = -1; }
	co_await waitSeconds(0.1f);
	ccBadelineAutoWalk = true;
	{ Actor *b = bdActor(); if (b) { ccBadelineFromX = b->x; ccBadelineFromY = b->y; b->spr.play("walk"); } }
	ccBadelineWalkApproach = 0.f;
	while (ccBadelineWalkApproach != 1.f) { ccBadelineWalkApproach = approach(ccBadelineWalkApproach, 1.f, DT * 4.f); co_await waitFrame(); }
	while (p.x > map.rooms[curRoom].left() + 160) co_await waitFrame();
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.7f);
	co_await sub(ccNextLevel("credits-payphone"));
	co_await sub(ccSetupLevel());
	p.spdX = p.spdY = 0.f; p.facing = -1; ccAutoWalk = false;
	{ Actor *b = bdActor(); if (b) { b->spr.play("idle"); b->y = (float)p.y; b->facing = 1; } }
	bdf.floatness = 0.f; ccBadelineAutoFloat = false; ccAutoCamera = false;
	camX += 100.f;
	csSideStart(csCamTo(camX - 200.f, camY, 14.f, easeLinear));
	csSideStart(ccFadeTo(0.f));
	co_await waitSeconds(1.5f);
	{ Actor *b = bdActor(); if (b) b->facing = -1; }
	co_await waitSeconds(0.5f);
	{ Actor *b = bdActor(); if (b) csSideStart(bdFloatTo(b->x + 16.f, b->y - 12.f, -1, false)); }
	co_await waitSeconds(0.5f);
	p.facing = 1;
	co_await waitSeconds(1.5f);
	float bsx = 0.f, bsy = 0.f; { Actor *b = bdActor(); if (b) { bsx = b->x; bsy = b->y; } }
	float pcx = (float)p.x, pcy = p.centerY();
	csSideStart(ccBadelineAround(bsx, bsy, pcx, pcy, "badeline"));
	co_await waitSeconds(0.5f);
	csSideStart(ccBadelineAround(bsx, bsy, pcx, pcy, "ccBadeline2"));
	co_await waitSeconds(0.5f);
	csSideStart(ccBadelineAround(bsx, bsy, pcx, pcy, "ccBadeline2"));
	co_await waitSeconds(3.f);
	{ Actor *b = bdActor(); if (b) b->spr.play("laugh"); }
	co_await waitSeconds(0.5f);
	p.facing = -1;
	co_await waitSeconds(0.5f);
	p.dummyAutoAnimate = false; p.csPlay("sitDown");
	co_await waitSeconds(3.f);
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.8f);
	co_await sub(ccNextLevel("credits-city"));
	co_await sub(ccSetupLevel());
	ccBadelineWalkApproach = 1.f; ccBadelineAutoFloat = false; ccBadelineAutoWalk = true; bdf.floatness = 0.f;
	csSideStart(ccFadeTo(0.f));
	co_await sub(ccWaitForPlayer());
	co_await sub(ccFadeTo(1.f));
	co_await waitSeconds(1.f);
	ccSetBgFade(0.f);
	co_await sub(ccNextLevel("credits-prologue"));
	co_await sub(ccSetupLevel());
	ccBadelineWalkApproach = 1.f; ccBadelineAutoFloat = false; ccBadelineAutoWalk = true; bdf.floatness = 0.f;
	csSideStart(ccFadeTo(0.f));
	co_await sub(ccWaitForPlayer());
	co_await sub(ccFadeTo(1.f));
	while (ccCreditsBottomTimer < 2.f) co_await waitFrame();
}

static Coro ccDoEvent(std::string e) { // DoEvent
	if (e == "WaitJumpDash") co_await sub(ccEventWaitJumpDash());
	else if (e == "WaitJumpDoubleDash") co_await sub(ccEventWaitJumpDoubleDash());
	else if (e == "ClimbDown") co_await sub(ccEventClimbDown());
	else if (e == "Wait") co_await sub(ccEventWait());
}

// ---- part 3b: the Credits object, the full Routine, Render, start (from the Summit AreaComplete) and OnEnd (-> the Epilogue)
// Not modelled: Level.SnapColorGrade("credits"),
// Audio.BusMuted, DashAssist, MInput.Disabled, the SpeedrunTimerDisplay / TotalStrawberriesDisplay / GameplayStats removal (the port's HUD),
// HiresSnow (gotoEpilogue is always true in the original, so the snow path never runs).
struct CcFill : Backdrop { // CS07_Credits.Fill: Draw.Rect(-10, -10, 340, 200, Color)
	void render(float cx, float cy) override { (void)cx; (void)cy; if (ccBgFade > 0.f) rect(-10.f, -10.f, 340.f, 200.f, 0x00000000u | (uint32_t)(fminf(ccBgFade, 1.f) * 255.f)); }
};
static CreditsScroll *ccCredits = nullptr;
static Coro ccEndFade();
static Coro ccRoutine() { // Routine
	styBg.backdrops.emplace_back(new CcFill());
	co_await waitFrame();
	co_await waitSeconds(0.5f);
	ccCredits = new CreditsScroll(assists().MirrorMode ? 0.f : 1.f, 0.6f, false, true); // alignment 1 (0 under MirrorMode), 0.6 scale, no title, polaroids
	ccCredits->AllowInput = false;
	co_await sub(ccRoutineFirstRooms());
	co_await sub(ccRoutineRestRooms());
	co_await sub(ccEndFade());
}
static void ccTick() { // CS07_Credits.Update (after the cutscene runner) + PostUpdate
	ccUpdate();
	if (ccCredits) { ccCredits->update(); ccCreditsBottomTimer = ccCredits->BottomTimer; }
	ccApplyPlayerFlags();
	ccPostUpdate();
}
static int ccGradient = -2;
void ccHud() { // CS07_Credits.Render: the gradient, the black fade, then the credits
	if (!ccActive) return;
	uiHires = true; plat_ui(true);
	if (ccGradient == -2) ccGradient = findSub("gui/creditsgradient");
	if (ccGradient >= 0 && !pauseMenu.on) { // gradient.Draw((200, -10), Zero, White * 0.6, (1, 1100)): the 1920x1 strip stretched to 1100 tall
		const Sub &u = subs[ccGradient]; drawCalls++; plat_alpha = 0.6f;
		const bool mir = assists().MirrorMode != 0; // MirrorMode: gradient.Draw((1720, -10), Zero, White * 0.6, (-1, 1100))
		plat_draw(u.page, u.x, u.y, u.w, u.h, (mir ? 1720.f : 200.f) * HS, -10.f * HS, 0.f, 0.f, mir ? -1.f : 1.f, 1100.f * HS / (float)u.h, 0);
		plat_alpha = 1.f;
	}
	if (ccFade > 0.f) { float f = ccFade; float e = f < 0.5f ? 4.f * f * f * f : 1.f - powf(-2.f * f + 2.f, 3.f) / 2.f; rect(0, 0, UI_W, UI_H, 0x00000000u | (uint32_t)(fminf(e, 1.f) * 255.f)); } // Ease.CubeInOut(fade)
	if (ccCredits && !pauseMenu.on) ccCredits->render(assists().MirrorMode ? 100.f : 1820.f, 0.f);
	plat_ui(false); uiHires = false;
}
static void ccGotoEpilogue(); // OnEnd
static void ccOnEnd(bool) { // CS07_Credits.OnEnd
	ccActive = false; ccFade = 1.f; delete ccCredits; ccCredits = nullptr;
	ccGotoEpilogue();
}
static Coro ccEndFade() { // FadeWipe(Level, wipeIn: false, EndCutscene) with gotoEpilogue = true
	co_await sub(csFadeWipe(false, 0.5f));
	csEnd(false);
}
void ccStart() { // AreaComplete -> Session.Level = "credits-summit", Level.Add(new CS07_Credits()), PlayerIntroTypeOverride None
	int to = -1;
	for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == "credits-summit") to = (int)i;
	if (to < 0) { game_log("credits-summit not found"); return; }
	uiMode = UI_PLAY; pauseMenu.on = false; timeRate = 1.f; levelFrozen = false; csFadeAlpha = 0.f; wipeInLeft = 0.f; trans.active = false;
	ccActive = true; ccFade = 1.f; ccBgFade = 0.f; ccAutoWalk = true; ccAutoCamera = true; ccBadelineAutoFloat = true; ccBadelineAutoWalk = false; ccEvent.clear();
	ccDummyFriction = true; ccCreditsBottomTimer = 0.f; csCamFree = true;
	enterRoom(to, true, map.rooms[to].left(), map.rooms[to].top());
	csStart("cs07_credits", ccRoutine(), ccOnEnd, false);
	csPostStep = ccTick;
}
static void ccGotoEpilogue() { // LevelEnter.Go(new Session(new AreaKey(8)), fromSaveData: false)
	int idx = -1;
	for (int i = 0; i < (int)(sizeof(mapNames) / sizeof(*mapNames)); i++) if (!strcmp(mapNames[i], "8-Epilogue")) idx = i;
	if (idx < 0) { backToTitle(SM_RETURN_FROM_OPTIONS); return; }
	csCamFree = false; startMapIdx = idx; startRoom = "";
	game_reset();
	pauseMenu.on = false; pauseMenu.skipCount = -1; tb.active = false; dlgShownKey = nullptr;
	uiMode = UI_PLAY;
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCreditsFlightHooks() {
	csHudHooks.push_back(ccHud);
}
