// Player states beyond normal/climb/dash: boosters (4), red dash (5), hit squash (6), launch (7),
// dream dash (9) and feather flight (19). Ported from the decompiled Player.cs; included by game.cpp.
#include "game_internal.h"

void aimValue(float *ax, float *ay) { // Input.Aim / Input.Feather with digital input (normalized)
	int mx = input.moveX, my = input.moveY;
	if (mx && my) { *ax = mx * 0.70710677f; *ay = my * 0.70710677f; } else { *ax = (float)mx; *ay = (float)my; }
}
static void vecApproach(float *x, float *y, float tx, float ty, float maxMove) {
	if (maxMove == 0 || (*x == tx && *y == ty)) return;
	float dx = tx - *x, dy = ty - *y, len = sqrtf(dx * dx + dy * dy);
	if (len < maxMove) { *x = tx; *y = ty; return; }
	*x += dx / len * maxMove; *y += dy / len * maxMove;
}

void Player::callDashEvents() {
	if (calledDashEvents) return;
	calledDashEvents = true;
	if (curBooster < 0) { // CurrentBooster == null: the dash sound (Player.CallDashEvents)
		bool wasDashB = dashes == 2; // set in DashBegin
		bool right = dashDirY < 0 || (dashDirY == 0 && dashDirX > 0);
		if (dashDirX == 0 && dashDirY == 0) right = facing == 1;
		if (right) sfx(wasDashB ? "event:/char/madeline/dash_pink_right" : "event:/char/madeline/dash_red_right");
		else sfx(wasDashB ? "event:/char/madeline/dash_pink_left" : "event:/char/madeline/dash_red_left");
		if (swimCheck()) sfx("event:/char/madeline/water_dash_gen");
	}
	// Player.CallDashEvents: with CurrentBooster == null the DashListeners run and it returns; otherwise only Booster.PlayerBoosted runs (a bubble dash never wakes swap blocks)
	if (curBooster < 0) { birdOnDash(); heartStatueOnDash(); } // ForsakenCitySatellite / ReflectionHeartStatue DashListeners
	if (curBooster < 0) for (Ent &e : ents) if (e.type == E_SWAPBLOCK) { // SwapBlock.OnDash (DashListener)
		e.up = e.fx < 1; e.counter = 1; e.timer = 0.8f;
		{ int si = (int)(&e - &ents[0]); float cxs = e.x + e.w * 0.5f, cys = e.y + e.h * 0.5f; // SwapBlock.OnDash: stop both loops; swapping -> swapblock_move, else the end sound
		  Audio::EntSource(si * 8 + 1, cxs, cys).Stop(); Audio::EntSource(si * 8, cxs, cys).Stop();
		  if (!e.up) Audio::Play("event:/game/05_mirror_temple/swapblock_move_end", cxs, cys); else Audio::EntSource(si * 8, cxs, cys).Play("event:/game/05_mirror_temple/swapblock_move"); }
		if (e.fx >= 0.2f) e.speed = e.len; else e.speed = lerpf(e.len * 0.333f, e.len, e.fx / 0.2f);
	}
	// A new dash ends any previous boost. Stop its loop before clearing BoostingPlayer.
	for (size_t i = 0; i < ents.size(); ++i) {
		Ent &e = ents[i];
		if ((int)i == curBooster || e.type != E_BOOSTER || !e.flag) continue;
		if (e.d.flags & 1) Audio::EntSource((int)i * 8, e.fx, e.fy).Stop(false);
		e.flag = false;
	}
	if (curBooster < 0) {
		hubBoosting = false;
	} else {
		ents[curBooster].flag = true; // Booster.PlayerBoosted: BoostingPlayer
		{ bool red = ents[curBooster].d.flags & 1; Ent &bo = ents[curBooster];
		  Audio::Play(red ? "event:/game/05_mirror_temple/redbooster_dash" : "event:/game/04_cliffside/greenbooster_dash", bo.fx, bo.fy);
		  if (red) Audio::EntSource(curBooster * 8, bo.fx, bo.fy).Play("event:/game/05_mirror_temple/redbooster_move"); // loopingSfx
		  if ((bo.d.flags & 2) && dashDirY < 0.f) { // Ch9HubBooster && direction.Y < 0: once every LockBlock has registered its unlock, Ch9HubTransition + an Alarm(2 s) for the timeline_bubble_to_remembered SoundSource
			  bool all = true; for (const Ent &lb : ents) if (lb.type == E_LOCKBLOCK && !lb.removed && lb.counter < 1) { all = false; break; }
			  if (all) { hubBubbleAlarm = 2.f; hubTransitionRoom = curRoom; hubBoosting = true; } } }
		curBooster = -1;
	}
}

void Player::boost(int b, bool red) {
	setState(StBoost);
	spdX = spdY = 0;
	boostX = ents[b].fx; boostY = ents[b].fy + 2; // Booster collider: Circle(10, 0, 2)
	boostRed = red; curBooster = b;
	Audio::Play(red ? "event:/game/05_mirror_temple/redbooster_enter" : "event:/game/04_cliffside/greenbooster_enter", ents[b].fx, ents[b].fy); // Booster.OnPlayer
	game_log(red ? "red booster" : "booster");
}
int Player::boostUpdate() {
	float ax, ay; aimValue(&ax, &ay);
	float ex = x + remX, ey = y + remY;
	vecApproach(&ex, &ey, boostX + ax * 3, boostY - (hbT() + hbB()) / 2.0f + ay * 3, 80 * DT);
	moveToX(ex); moveToY(ey);
	if (input.dashPressed()) { input.consumeDashPress(); return boostRed ? StRedDash : StDash; }
	return StBoost;
}
void Player::boostCoroutine() {
	if (boostPhase == 0) { boostWait = 0.25f; boostPhase = 1; return; }
	if (boostWait > 0) { boostWait -= DT; return; }
	setState(boostRed ? StRedDash : StDash);
}
void Player::boostEnd() {
	moveToX(floorf(boostX)); moveToY(floorf(boostY - (hbT() + hbB()) / 2.0f));
}

void Player::redDashBegin() {
	calledDashEvents = false; dashStartedOnGround = false;
	celesteFreeze(0.05f);
	dashCooldownTimer = 0.2f; dashRefillCooldownTimer = 0.1f; dashAttackTimer = 0.3f; gliderBoostTimer = 0.55f;
	dashDirX = dashDirY = 0; spdX = spdY = 0;
	if (!onGround && canUnDuck()) ducking = false;
	dashAssistInit();
	redPhase = 0;
}
int Player::redDashUpdate() {
	gliderBoostTimer = 0.05f;
	if (canDash()) return startDash();
	if (dashDirY == 0) {
		for (const Ent &e : ents)
			if (!e.removed && e.collidable && e.isJumpThru() && overlap(left(), top(), right(), bottom(), e.l(), e.t(), e.r(), e.b()) && bottom() - e.t() <= 6)
				moveVExact(e.t() - bottom(), false);
		if (canUnDuck() && input.jumpPressed() && jumpGraceTimer > 0) { superJump(); return StNormal; }
	}
	if (superWallJumpAngleCheck()) {
		if (input.jumpPressed() && canUnDuck()) {
			if (wallJumpCheck(1)) { superWallJump(-1); return StNormal; }
			if (wallJumpCheck(-1)) { superWallJump(1); return StNormal; }
		}
	} else if (input.jumpPressed() && canUnDuck()) {
		if (wallJumpCheck(1)) { if (facing == 1 && input.grabCheck && stamina > 0 && !climbBlock(3, 0)) climbJump(); else wallJump(-1); return StNormal; }
		if (wallJumpCheck(-1)) { if (facing == -1 && input.grabCheck && stamina > 0 && !climbBlock(-3, 0)) climbJump(); else wallJump(1); return StNormal; }
	}
	return StRedDash;
}
void Player::redDashCoroutine() {
	if (redPhase == 0) { redPhase = 1; return; }
	if (redPhase == 1) {
		spdX = lastAimX * 240; spdY = lastAimY * 240; dashDirX = lastAimX; dashDirY = lastAimY; gliderBoostX = lastAimX; gliderBoostY = lastAimY;
		if (dashDirX != 0) facing = sgn(dashDirX);
		callDashEvents();
		redPhase = 2;
	}
}

int Player::hitSquashUpdate() {
	spdX = approach(spdX, 0, 800 * DT); spdY = approach(spdY, 0, 800 * DT);
	if (input.jumpPressed()) {
		if (onGround) jump();
		else if (wallJumpCheck(1)) { if (facing == 1 && input.grabCheck && stamina > 0 && !climbBlock(3, 0)) climbJump(); else wallJump(-1); }
		else if (wallJumpCheck(-1)) { if (facing == -1 && input.grabCheck && stamina > 0 && !climbBlock(-3, 0)) climbJump(); else wallJump(1); }
		else input.consumeJump();
		return StNormal;
	}
	if (canDash()) return startDash();
	if (input.grabCheck && climbCheck(facing)) return StClimb;
	if (squashTimer > 0) { squashTimer -= DT; return StHitSquash; }
	return StNormal;
}

int Player::launchUpdate() {
	if (hasLaunchApproach) { float ex = x + remX, nx = approach(ex, launchApproachX, 60.0f * DT); moveH(nx - ex, false); } // MoveTowardsX
	if (canDash()) return startDash();
	if (input.grabCheck && !isTired() && !ducking && theoTryPickup()) return StPickup;
	if (spdY < 0) spdY = approach(spdY, 160, 450 * DT); else spdY = approach(spdY, 160, 225 * DT);
	spdX = approach(spdX, 0, 200 * DT);
	if (sqrtf(spdX * spdX + spdY * spdY) < 220) return StNormal;
	return StLaunch;
}
void Player::explodeLaunch(float fx, float fy, bool snapUp, bool sidesOnly) {
	hasLaunchApproach = false;
	celesteFreeze(0.1f);
	float vx = x - fx, vy = centerY() - fy, len = sqrtf(vx * vx + vy * vy);
	if (len == 0) { vx = 0; vy = -1; } else { vx /= len; vy /= len; }
	if (snapUp && vy <= -0.7f) { vx = 0; vy = -1; } // snapUp
	else if (vy <= 0.65f && vy >= -0.55f) { vy = 0; vx = (float)sgn(vx); }
	if (sidesOnly && vx != 0) { vy = 0; vx = (float)sgn(vx); } // Puffer.Explode: sidesOnly
	lastLaunchX = vx; lastLaunchY = vy;
	spdX = 280 * vx; spdY = 280 * vy;
	if (spdY <= 50) { spdY = fminf(-150, spdY); autoJump = true; }
	if (spdX != 0) {
		if (input.moveX == sgn(spdX)) { explodeBoostTimer = 0; spdX *= 1.2f; }
		else { explodeBoostTimer = 0.01f; explodeBoostSpeed = spdX * 1.2f; }
	}
	refillDash(); stamina = 110; dashCooldownTimer = 0.2f;
	setState(StLaunch);
	game_log("bumper");
}
void Player::pointBounce(float fx, float fy) {
	if (state == StDash) setState(StNormal);
	refillDash(); stamina = 110;
	float vx = x - fx, vy = centerY() - fy, len = sqrtf(vx * vx + vy * vy);
	if (len != 0) { vx /= len; vy /= len; }
	if (vy > -0.2f && vy <= 0.4f) vy = -0.2f;
	spdX = vx * 220 * 1.5f; spdY = vy * 220;
	if (fabsf(spdX) < 100) spdX = spdX == 0 ? -facing * 100.0f : sgn(spdX) * 100.0f;
}

// ---------------------------------------------------------------- dream dash
bool Player::dreamDashCheck(int dx, int dy) {
	if (!invDreamDash || !dashAttacking()) return false;
	if (!(dx == sgn(dashDirX) || dy == sgn(dashDirY))) return false;
	int db = dreamBlockAt(x + dx - 4, y + dy + hbT(), x + dx + 4, y + dy + hbB());
	if (db < 0) return false;
	skipDreamBlocks = true;
	bool blocked = collideAt(x + dx, y + dy);
	if (blocked) {
		int vx = abs(dy), vy = abs(dx);
		bool f1, f2;
		if (dx != 0) { f1 = spdY <= 0; f2 = spdY >= 0; } else { f1 = spdX <= 0; f2 = spdX >= 0; }
		if (f1)
			for (int n = -1; n >= -4; n--)
				if (!collideAt(x + dx + vx * n, y + dy + vy * n)) { x += vx * n; y += vy * n; dreamBlk = db; skipDreamBlocks = false; return true; }
		if (f2)
			for (int i = 1; i <= 4; i++)
				if (!collideAt(x + dx + vx * i, y + dy + vy * i)) { x += vx * i; y += vy * i; dreamBlk = db; skipDreamBlocks = false; return true; }
		skipDreamBlocks = false;
		return false;
	}
	skipDreamBlocks = false;
	dreamBlk = db;
	return true;
}
void Player::dreamDashBegin() {
	dustBurst((float)x, (float)y, atan2f(spdY, spdX), 16); // DreamBlock.Enter: Dust.Burst(player.Position, player.Speed.Angle(), 16)
	spdX = dashDirX * 240; spdY = dashDirY * 240;
	dreamCanEnd = 0.1f; stamina = 110; dreamJump = false;
	game_log("dream dash");
	sfx("event:/char/madeline/dreamblock_enter");
	dreamSfxLoop.Play("event:/char/madeline/dreamblock_travel");
}
bool Player::dreamDashedIntoSolid() {
	if (!collideAt(x, y)) return false;
	for (int i = 1; i <= 5; i++)
		for (int j = -1; j <= 1; j += 2)
			for (int k = 1; k <= 5; k++)
				for (int l = -1; l <= 1; l += 2)
					if (!collideAt(x + i * j, y + k * l)) { x += i * j; y += k * l; return false; }
	return true;
}
int Player::dreamDashUpdate() {
	int dpx = x, dpy = y; float dprx = remX, dpry = remY; // Vector2 position = Position
	remX += spdX * DT; remY += spdY * DT; // NaiveMove
	int mx = roundEven(remX), my = roundEven(remY);
	x += mx; y += my; remX -= mx; remY -= my;
	if (dreamCanEnd > 0) dreamCanEnd -= DT;
	int db = dreamBlockAt(x - 4, y + hbT(), x + 4, y + hbB());
	if (db >= 0) {
		dreamBlk = db;
		if (sceneOnInterval(0.1f)) createTrail(); // Scene.OnInterval(0.1f) -> CreateTrail()
		if (sceneOnInterval(0.04f)) { DisplacementBurst &bu = displacementAddBurst((float)x, centerY(), 0.3f, 0.f, 40.f); bu.clipEnt = db; bu.clipPad = 2; } // level.Displacement.AddBurst(Center, 0.3, 0, 40): WorldClipCollider = dreamBlock.Collider, WorldClipPadding = 2
		return StDreamDash;
	}
	if (dreamDashedIntoSolid()) {
		if (assists().Invincible) { x = dpx; y = dpy; remX = dprx; remY = dpry; spdX *= -1.f; spdY *= -1.f; sfx("event:/game/general/assist_dreamblockbounce"); } // Invincible: bounce back out
		else die("dream dash into solid", false);
		return StDreamDash;
	}
	if (dreamCanEnd > 0) return StDreamDash;
	celesteFreeze(0.05f);
	if (input.jumpPressed() && dashDirX != 0) { dreamJump = true; jump(); }
	else if (dashDirY >= 0 || dashDirX != 0) {
		if (dashDirX > 0 && collideAt(x - 5, y)) moveHExact(-5, false);
		else if (dashDirX < 0 && collideAt(x + 5, y)) moveHExact(5, false);
		bool c1 = climbCheck(-1), c2 = climbCheck(1);
		if (input.grabCheck && ((moveX == 1 && c2) || (moveX == -1 && c1))) { facing = moveX; if (!assists().NoGrabbing) return StClimb; climbTrigger(moveX); spdX = 0; }
	}
	return StNormal;
}
void Player::dreamDashEnd() {
	if (dreamSfxLoop.Playing) dreamSfxLoop.Stop();
	sfx("event:/char/madeline/dreamblock_exit");
	if (!dreamJump) { autoJump = true; autoJumpTimer = 0; }
	refillDash(); stamina = 110;
	if (dreamBlk >= 0) {
		if (dashDirX != 0) { jumpGraceTimer = 0.1f; dreamJump = true; } else jumpGraceTimer = 0;
		Ent &b = ents[dreamBlk];
		if (b.d.flags & 2) { b.collidable = false; b.removed = true; } // oneUse
		dreamBlk = -1;
	}
}

// ---------------------------------------------------------------- feather (StarFly)
PathFrames *startStarFlyAnim = nullptr;
bool Player::startStarFly() {
	stamina = 110;
	if (state == StStarFly) starTimer = 2;
	else setState(StStarFly);
	return true;
}
void Player::starFlyBegin() {
	starTransforming = true; starTimer = 2; starLerp = 0; jumpGraceTimer = 0; starBloomOn = true; starBloomA = 0.f;
	starHitbox = true; starPhase = 0; starWait = 0;
	starAnim = startStarFlyAnim ? startStarFlyAnim->frames.size() * 0.08f : 0.24f; // Sprite "startStarFly"
	game_log("feather");
	starFlyLoopSfx.Play("event:/game/06_reflection/feather_state_loop", "feather_speed", 1.0f);
	starFlyWarningSfx.Stop();
}
void Player::starFlyEnd() {
	sfx("event:/game/06_reflection/feather_state_end");
	if (pendingState != StDash) pEmitNDir(PS_MID, PT_FlyFeather_P_Boost, 12, (float)x, centerY(), 4.f, 4.f, atan2f(-spdY, -spdX)); // StarFlyEnd: Particles.Emit(P_Boost, 12, Center, One * 4, (-Speed).Angle())
	starFlyWarningSfx.Stop();
	starFlyLoopSfx.Stop();
	starBloomOn = false;
	starHitbox = false;
	if (collideAt(x, y)) {
		int oy = y; y -= 2;
		if (collideAt(x, y)) { y = oy; ducking = true; y -= 2; if (collideAt(x, y)) y = oy; }
	}
}
void Player::starFlyCoroutine() {
	if (starWait > 0) { starWait -= DT; return; }
	if (starPhase == 0) {
		if (starAnim > 0) { starAnim -= DT; if (starAnim > 0) return; }
		starPhase = 1;
	}
	if (starPhase == 1) {
		if (spdX != 0 || spdY != 0) return;
		starWait = 0.1f; starPhase = 2; return;
	}
	if (starPhase == 2) {
		starTransforming = false; starTimer = 2; refillDash(); stamina = 110;
		float fx = (float)input.moveX, fy = (float)input.moveY; // Input.Feather.Value
		if (fx == 0 && fy == 0) { fx = (float)facing; fy = 0; }
		spdX = fx * 250; spdY = fy * 250; starLastX = fx; starLastY = fy;
		pEmitNDir(PS_MID, PT_FlyFeather_P_Boost, 12, (float)x, centerY(), 4.f, 4.f, atan2f(-fy, -fx)); // Particles.Emit(P_Boost, 12, Center, One * 4, (-val).Angle())
		starPhase = 3;
	}
}
int Player::starFlyUpdate() {
	starBloomA = approach(starBloomA, 0.7f, DT * 2.f);
	if (starTransforming) {
		float tx = 0, ty = 0; float sx = spdX, sy = spdY;
		vecApproach(&sx, &sy, tx, ty, 1000 * DT); spdX = sx; spdY = sy;
		return StStarFly;
	}
	float vx = (float)input.moveX, vy = (float)input.moveY; // Input.Feather.Value (digital here: not normalised)
	bool none = false;
	if (vx == 0 && vy == 0) { none = true; vx = starLastX; vy = starLastY; }
	float len = (float)sqrt((double)(spdX * spdX + spdY * spdY));
	float dx = 0, dy = 0;
	if (spdX != 0 || spdY != 0) { float nv = 1.0f / (float)sqrt((double)(spdX * spdX + spdY * spdY)); dx = spdX * nv; dy = spdY * nv; }
	if (dx == 0 && dy == 0) { dx = vx; dy = vy; }
	else {
		float a = angleApproach((float)atan2((double)dy, (double)dx), (float)atan2((double)vy, (double)vx), 5.5850534f * DT);
		float l = (float)sqrt((double)(dx * dx + dy * dy));
		dx = (float)cos((double)a) * l; dy = (float)sin((double)a) * l;
	}
	starLastX = dx; starLastY = dy;
	float target;
	if (none) { starLerp = 0; target = 91; }
	else if ((dx != 0 || dy != 0) && dx * vx + dy * vy >= 0.45f) { starLerp = approach(starLerp, 1, DT); target = lerpf(140, 190, starLerp); }
	else { starLerp = 0; target = 140; }
	len = approach(len, target, 1000 * DT);
	spdX = dx * len; spdY = dy * len;
	if (sceneOnInterval(0.02f)) pEmitNDir(PS_MID, PT_FlyFeather_P_Flying, 1, (float)x, centerY(), 2.f, 2.f, atan2f(-spdY, -spdX)); // Particles.Emit(P_Flying, 1, Center, One * 2, (-Speed).Angle())
	if (input.jumpPressed()) {
		if (collideAt(x, y + 3) || jumpThruOutside(left(), top() + 3, right(), bottom() + 3, top(), bottom()) >= 0) { jump(); return StNormal; }
		if (wallJumpCheck(-1)) { wallJump(1); return StNormal; }
		if (wallJumpCheck(1)) { wallJump(-1); return StNormal; }
	}
	if (input.grabCheck) {
		int cdir = 0;
		if (input.moveX != -1 && climbCheck(1)) { facing = 1; cdir = 1; }
		else if (input.moveX != 1 && climbCheck(-1)) { facing = -1; cdir = -1; }
		if (cdir != 0) { if (assists().NoGrabbing) { spdX = spdY = 0; climbTrigger(cdir); return StNormal; } return StClimb; }
	}
	if (canDash()) return startDash();
	if (starTimer > 0.5f && starTimer - DT <= 0.5f) { starFlyWarningSfx.ownX = (float)x; starFlyWarningSfx.ownY = (float)y; starFlyWarningSfx.Play("event:/game/06_reflection/feather_state_warning"); } // the boost routine: wait for starFlyTimer <= 0.5, then the warning
	starTimer -= DT;
	if (starTimer <= 0) {
		if (input.moveY == -1) spdY = -100;
		if (input.moveY < 1) { varJumpSpeed = spdY; autoJump = true; autoJumpTimer = 0; varJumpTimer = 0.2f; }
		if (spdY > 0) spdY = 0;
		if (fabsf(spdX) > 140) spdX = 140.0f * sgn(spdX);
		return StNormal;
	}
	return StStarFly;
}

// ---------------------------------------------------------------- swimming (state 3)
bool waterAt(int l, int t, int r, int b) {
	for (const Ent &e : ents)
		if (!e.removed && e.type == E_WATER && overlap(l, t, r, b, e.l(), e.t(), e.r(), e.b())) return true;
	return false;
}
int waterFirstAt(int l, int t, int r, int b) {
	for (size_t i = 0; i < ents.size(); i++)
		if (!ents[i].removed && ents[i].type == E_WATER && overlap(l, t, r, b, ents[i].l(), ents[i].t(), ents[i].r(), ents[i].b())) return (int)i;
	return -1;
}
bool Player::swimCheck() const {
	if (waterAt(x - 4, y - 8 + hbT(), x + 4, y - 8 + hbB())) return waterAt(x - 4, y + hbT(), x + 4, y + hbB());
	return false;
}
bool Player::swimUnderwater() const { return waterAt(x - 4, y - 9 + hbT(), x + 4, y - 9 + hbB()); }
void Player::swimBegin() { if (spdY > 0) spdY *= 0.5f; stamina = 110; }
int Player::swimUpdate() {
	if (!swimCheck()) return StNormal;
	if (canUnDuck()) ducking = false;
	if (canDash()) { input.consumeDash(); berryOnDash(); return StDash; } // SwimUpdate: a dash out of water does not use up a dash (no StartDash)
	bool under = swimUnderwater();
	if (!under && spdY >= 0 && input.grabCheck && !isTired() && canUnDuck() && sgn(spdX) != -facing && climbCheck(facing)) {
		if (assists().NoGrabbing) climbTrigger(facing);
		else if (!moveVExact(-1, false)) { ducking = false; return StClimb; }
	}
	float vx, vy; aimValue(&vx, &vy);
	float len = sqrtf(vx * vx + vy * vy); if (len) { vx /= len; vy /= len; }
	float num = under ? 60.0f : 80.0f, num2 = 80;
	if (fabsf(spdX) > 80 && sgn(spdX) == sgn(vx)) spdX = approach(spdX, num * vx, 400 * DT);
	else spdX = approach(spdX, num * vx, 600 * DT);
	bool rise = !waterAt(x - 4, y - 18 + hbT(), x + 4, y - 18 + hbB());
	if (vy == 0 && rise) spdY = approach(spdY, -60, 600 * DT);
	else if (vy >= 0 || under) {
		if (fabsf(spdY) > 80 && sgn(spdY) == sgn(vy)) spdY = approach(spdY, num2 * vy, 400 * DT);
		else spdY = approach(spdY, num2 * vy, 600 * DT);
	}
	if (!under && moveX != 0 && collideAt(x + moveX, y) && !collideAt(x + moveX, y - 3)) climbHop();
	if (input.jumpPressed() && !waterAt(x - 4, y - 14 + hbT(), x + 4, y - 14 + hbB())) { jump(); return StNormal; }
	return StSwim;
}

// ---------------------------------------------------------------- cutscene dummy state (11)
int Player::dummyUpdate() {
	if (canUnDuck()) ducking = false;
	if (!onGround && dummyGravity) { // DummyGravity
		float num = (fabsf(spdY) < 40 && (input.jumpCheck || autoJump)) ? 0.5f : 1.0f;
		if (levelInSpace) num *= 0.6f; // Level.InSpace
		spdY = approach(spdY, 160, 900 * num * DT);
	}
	if (varJumpTimer > 0) {
		if (autoJump || input.jumpCheck) spdY = fminf(spdY, varJumpSpeed); else varJumpTimer = 0;
	}
	if (!dummyMoving) {
		if (fabsf(spdX) > 90) spdX = approach(spdX, 90.0f * sgn(spdX), 2500 * DT); // DummyMaxspeed
		spdX = approach(spdX, 0, 1000 * DT);                                         // DummyFriction
	}
	return StDummy;
}

// Player.SummitLaunchUpdate (state 10): rises at 240 px/s towards summitLaunchTargetX
// (particles, SpeedRing, CrystalStaticSpinner.Destroy of the spinner above are presentation/M2+)
int Player::summitLaunchUpdate() {
	summitPT -= DT;
	if (summitPT > 0.f && sceneOnInterval(0.03f)) pEmitN(PS_FG, PT_BadelineBoost_P_Move, 1, (float)x, centerY(), 4.f, 4.f); // ParticlesFG.Emit(BadelineBoost.P_Move, 1, Center, One * 4)
	facing = 1;
	{ float ex = x + remX, nx = approach(ex, summitTargetX, 20.0f * DT); moveH(nx - ex, false); } // MoveTowardsX
	spdX = 0; spdY = -240;
	if (sceneOnInterval(0.2f)) speedRingSpawn((float)x, centerY(), PC_PI / 2.f); // Level.OnInterval(0.2): SpeedRing.Init(Center, PI / 2)
	return StSummitLaunch;
}
// Player.IntroJumpCoroutine, arrival from a SummitLaunch (wasSummitJump) or the Jump intro type
Coro introJumpRoutine() {
	Player &p = player;
	bool wasSummitJump = p.prevState == StSummitLaunch;
	const Room &r = map.rooms[curRoom];
	int startY = p.y;
	p.facing = 1;
	if (!wasSummitJump) { p.y = r.bottom() + 16; co_await waitSeconds(0.5f); }
	else {
		startY = r.bottom() - 24;
		float ex = p.x + p.remX, tx = (float)((int)nearbyintf(p.x / 8.0f) * 8);
		p.moveH(tx - ex, false); // MoveToX
	}
	while (p.y > startY - 8.0f) { p.y = (int)nearbyintf((float)p.y + -120.0f * DT); co_await waitFrame(); }
	p.y = (int)nearbyintf((float)p.y);
	p.spdY = -100;
	while (p.spdY < 0) { p.spdY += DT * 800.0f; co_await waitFrame(); }
	p.spdY = 0;
	if (wasSummitJump) { co_await waitSeconds(0.2f); co_await waitSeconds(0.1f); }
	else co_await waitSeconds(0.1f);
	while (!p.onGround) { p.spdY += DT * 800.0f; co_await waitFrame(); }
	if (p.prevState != StSummitLaunch) p.y = startY;
	if (wasSummitJump) { // the summit landing burst, then the hair nodes reset
		pEmitNDir(PS_MID, PT_Player_P_SummitLandA, 12, (float)p.x, (float)p.y, 3.f, 0.f, -PC_PI / 2.f);
		pEmitNDir(PS_MID, PT_Player_P_SummitLandB, 8, (float)p.x - 2.f, (float)p.y, 2.f, 0.f, 3.403392f);
		pEmitNDir(PS_MID, PT_Player_P_SummitLandB, 8, (float)p.x + 2.f, (float)p.y, 2.f, 0.f, -PC_PI / 12.f);
		pEmitN(PS_BG, PT_Player_P_SummitLandC, 30, (float)p.x, (float)p.y, 5.f, 0.f);
		co_await waitSeconds(0.35f);
	}
	p.setState(StNormal);
}

// Player.BirdDashTutorialCoroutine (state 16: the prologue ending's scripted dash up and over the ledge). Trails, SlashFx, DirectionalShake,
// dash particles and Dust.Burst are presentation and not modelled; the sprite animations come from Sprites.xml through csPlay.
Coro birdDashRoutine() {
	Player &p = player;
	Audio::Play("event:/char/madeline/dash_red_right", (float)p.x, (float)p.y);
	p.csPlay("dash");
	co_await waitFrame();                                // yield return null
	p.createTrail();                                     // CreateTrail(), then Alarm(0.08) / Alarm(0.15) -> CreateTrail
	float alarmT = 0.f; bool alarm1 = false, alarm2 = false;
	const float k = 0.70710678f;                         // SafeNormalize((1, -1))
	p.facing = 1; p.spdX = k * 240.f; p.spdY = -k * 240.f; p.dashDirX = k; p.dashDirY = -k;
	for (float t = 0.f; t < 0.15f; t += DT) {
		if ((p.spdX != 0.f || p.spdY != 0.f) && sceneOnInterval(0.02f)) pEmitDir(PS_FG, PT_Player_P_DashA, (float)p.x + prRange(-2.f, 2.f), p.centerY() + prRange(-2.f, 2.f), atan2f(p.dashDirY, p.dashDirX)); // P_DashA along DashDir
		alarmT += DT; if (!alarm1 && alarmT >= 0.08f) { alarm1 = true; p.createTrail(); } if (!alarm2 && alarmT >= 0.15f) { alarm2 = true; p.createTrail(); }
		co_await waitFrame();
	}
	if (!alarm2) { alarm2 = true; p.createTrail(); }
	p.autoJump = true; p.autoJumpTimer = 0.f;
	if (p.dashDirY <= 0.f) { p.spdX = p.dashDirX * 160.f; p.spdY = p.dashDirY * 160.f; } // if (DashDir.Y <= 0) Speed = DashDir * 160
	if (p.spdY < 0.f) p.spdY *= 0.75f;
	p.csPlay("fallFast");
	bool climbing = false;
	while (!p.onGround && !climbing) {
		p.spdY = approach(p.spdY, 160.f, 900.f * DT);
		if (p.collideAt(p.x + 1, p.y)) climbing = true;
		if (p.top() > map.rooms[curRoom].bottom()) { csCancelAll(); p.die("fell"); co_return; } // level.CancelCutscene(); Die(Vector2.Zero)
		co_await waitFrame();
	}
	if (climbing) {
		p.csPlay("wallslide"); p.spdY = 0.f;
		dustBurst((float)p.x + 4.f, (float)p.y - 6.f, PC_PI); // Dust.Burst(Position + (4, -6), Angle((-4, 0)))
		co_await waitSeconds(0.2f);
		p.csPlay("climbUp");
		while (p.collideAt(p.x + 1, p.y)) { p.moveV(-45.f * DT, false); co_await waitFrame(); }
		p.y = (int)nearbyintf((float)p.y + p.remY); p.remY = 0.f; // base.Y = Math.Round(base.Y)
		Audio::Play("event:/char/madeline/climb_ledge", (float)p.x, (float)p.y);
		p.csPlay("jumpFast"); p.spdY = -105.f;
		while (!p.onGround) { p.spdY = approach(p.spdY, 160.f, 900.f * DT); p.spdX = 20.f; co_await waitFrame(); }
		p.spdX = 0.f; p.spdY = 0.f;
		p.csPlay("walk");
		for (float t = 0.f; t < 0.5f; t += DT) { p.moveH(32.f * DT, false); co_await waitFrame(); }
		p.csPlay("tired");
		co_return;
	}
	p.csPlay("tired"); p.spdY = 0.f;
	while (p.spdX != 0.f) { p.spdX = approach(p.spdX, 0.f, 240.f * DT); if (sceneOnInterval(0.04f)) dustBurst((float)p.x, (float)p.y - 2.f, PC_PI * -3.f / 4.f); co_await waitFrame(); }
}

// Player.TempleFallUpdate / TempleFallCoroutine (state 20): the fall into the Mirror Temple (CS05_Entrance's lead-in)
int Player::templeFallUpdate() {
	facing = 1;
	if (!onGround) {
		float num = (float)(map.rooms[curRoom].left() + 160), px = (float)x + remX;
		int num2 = fabsf(num - px) > 4.f ? (int)sgn(num - px) : 0;
		spdX = approach(spdX, 54.000004f * (float)num2, 325.f * DT);
	}
	if (!onGround && dummyGravity) spdY = approach(spdY, 320.f, 225.f * DT);
	return StTempleFall;
}
Coro templeFallRoutine() {
	Player &p = player;
	p.csPlay("fallFast");
	while (!p.onGround) co_await waitFrame();
	p.sfx("event:/char/madeline/mirrortemple_big_landing");
	p.csPlay(p.dashes <= 1 ? "fallPose" : "idle");
	p.scaleY = 0.7f;
	levelDirectionalShake(0.f, 1.f, 0.5f);
	p.spdX = 0.f;
	pEmitNDir(PS_MID, PT_Player_P_SummitLandA, 12, (float)p.x, (float)p.y, 3.f, 0.f, -PC_PI / 2.f);
	pEmitNDir(PS_MID, PT_Player_P_SummitLandB, 8, (float)p.x - 2.f, (float)p.y, 2.f, 0.f, 3.403392f);
	pEmitNDir(PS_MID, PT_Player_P_SummitLandB, 8, (float)p.x + 2.f, (float)p.y, 2.f, 0.f, -PC_PI / 12.f);
	for (float t = 0.f; t < 1.f; t += DT) co_await waitFrame();
	p.csAuto(); p.setState(StNormal);
}

// Player.ReflectionFallUpdate / ReflectionFallCoroutine (state 18): the long fall into Reflection's lake. Not modelled: CreateTrail
// (the afterimage), the pause-menu skip (OnReflectionFallSkip reloads room "00").
int Player::reflectionFallUpdate() {
	facing = 1;
	if (sceneOnInterval(0.05f)) { wasDashB = true; createTrail(); }
	if (waterAt(left(), top(), right(), bottom())) spdY = approach(spdY, -20.f, 400.f * DT);
	else spdY = approach(spdY, 320.f, 225.f * DT);
	for (Ent &e : ents) if (e.type == E_FEATHER && !e.removed) { e.removed = true; e.collidable = false; } // every FlyFeather RemoveSelf
	if (reflectionFallSpinnerSmash(x - 6, y - 6, x + 6, y + 6)) { levelShake(0.3f); celesteFreeze(0.01f); }
	return StReflectionFall;
}
Coro reflectionFallRoutine() {
	Player &p = player;
	p.csPlay("bigFall");
	for (float t = 0.f; t < 2.f; t += DT) { p.spdY = 0.f; co_await waitFrame(); }
	p.spdY = 320.f;
	while (!waterAt(p.left(), p.top(), p.right(), p.bottom())) co_await waitFrame();
	p.csPlay("bigFallRecover");
	sessAudio.Music.Event = "event:/music/lvl6/main"; sessAudio.Apply();
	co_await waitSeconds(1.2f);
	p.csAuto(); p.setState(StNormal);
}

// Player.StartCassetteFly / CassetteFlyCoroutine (state 21): the bubble flight to the cassette's target along a quadratic curve
// (FormationBackdrop, the sprite offset/scale and the camera snap are not modelled).
void Player::startCassetteFly(float tx, float ty, float cx, float cy) {
	setState(StCassetteFly);
	cfBx = (float)x + remX; cfBy = (float)y + remY; cfEx = tx; cfEy = ty; cfCx = cx; cfCy = cy; cfT = 0.f;
	spdX = spdY = 0.f;
	if (theoHolding()) playerDrop();
}
Coro cassetteFlyRoutine() {
	Player &p = player;
	levelCanRetry = false;
	co_await waitSeconds(0.4f);
	while (p.cfT < 1.f) {
		if (sceneOnInterval(0.03f)) pEmitN(PS_MID, PT_Player_P_CassetteFly, 2, (float)p.x, p.centerY(), 4.f, 4.f);
		p.cfT = approach(p.cfT, 1.f, 1.6f * DT);
		float e = easeSineInOut(p.cfT), a = (1.f - e) * (1.f - e), b = 2.f * (1.f - e) * e, c = e * e; // SimpleCurve.GetPoint
		float px = a * p.cfBx + b * p.cfCx + c * p.cfEx, py = a * p.cfBy + b * p.cfCy + c * p.cfEy;
		p.x = (int)floorf(px); p.remX = px - (float)p.x; p.y = (int)floorf(py); p.remY = py - (float)p.y;
		co_await waitFrame();
	}
	p.x = (int)floorf(p.cfEx); p.y = (int)floorf(p.cfEy); p.remX = p.remY = 0.f;
	p.csPlay("fallFast");
	co_await waitSeconds(0.2f);
	levelCanRetry = true;
	p.csAuto(); p.setState(StNormal);
}

// Player.BadelineBoostLaunch
void Player::badelineBoostLaunch(float atX) {
	hasLaunchApproach = true; launchApproachX = atX;
	spdX = 0; spdY = -330;
	autoJump = true;
	if (theoHolding()) playerDrop();
	refillDash(); stamina = 110; dashCooldownTimer = 0.2f;
	setState(StLaunch);
}

// Player.StartAttract (state 22, 6A finalBoss MoveSequence): reeled toward a point at 200 px/s
void Player::startAttract(float ax, float ay) {
	attractX = ax >= 0 ? (float)(int)(ax + 0.5f) : (float)(int)(ax - 0.5f); // Vector2.Round
	attractY = ay >= 0 ? (float)(int)(ay + 0.5f) : (float)(int)(ay - 0.5f);
	setState(StAttract);
}
int Player::attractUpdate() { // Player.AttractUpdate
	float ex = x + remX, ey = y + remY;
	float dx = attractX - ex, dy = attractY - ey;
	if (dx * dx + dy * dy <= 2.25f) { // Distance <= 1.5: Position = attractTo; ZeroRemainder
		x = (int)attractX; y = (int)attractY; remX = remY = 0;
	} else {
		float nx = approach(ex, attractX, 200.0f * DT), ny = approach(ey, attractY, 200.0f * DT);
		moveH(nx - ex); moveV(ny - (y + remY)); // MoveToX / MoveToY (with collision)
	}
	return StAttract;
}
bool Player::atAttract() const { // Player.AtAttractTarget: ExactPosition == attractTo
	return state == StAttract && attractX == x + remX && attractY == y + remY;
}
// Player.FinalBossPushLaunch
void Player::finalBossPushLaunch(int dir) {
	hasLaunchApproach = false;
	spdX = 0.9f * (float)dir * 280.0f; spdY = -150.0f;
	autoJump = true;
	refillDash(); stamina = 110; dashCooldownTimer = 0.28f;
	setState(StLaunch);
}

// Player.IntroWalkCoroutine (WalkInRight / WalkInLeft intro)
Coro introWalkRoutine() {
	Player &p = player;
	const Room &r = map.rooms[curRoom];
	int startX = p.x, startY = p.y;
	if (p.introWalkDir > 0) { p.x = r.left() - 16; p.facing = 1; }
	else { p.x = r.right() + 16; p.facing = -1; }
	co_await waitSeconds(0.3f);
	while (fabsf((float)p.x - (float)startX) > 2.0f && !p.collideAt(p.x + p.facing, p.y)) {
		float ex = p.x + p.remX, nx = approach(ex, (float)startX, 64.0f * DT); p.moveH(nx - ex, false); // MoveTowardsX
		co_await waitFrame();
	}
	p.x = startX; p.y = startY; // Position = start
	co_await waitSeconds(0.2f);
	p.setState(StNormal);
}
