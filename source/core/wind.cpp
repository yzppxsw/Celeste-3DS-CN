// wind.cpp - wind: WindController + WindTrigger.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ wind (WindController + WindTrigger)
#include "game_internal.h"
float windX = 0, windY = 0;              // Level.Wind
static float wcTX = 0, wcTY = 0;                // WindController.targetSpeed
static int wcPattern = 0; static bool wcEver = false; static Co wcCo;
void windSetPattern(int p) {
	if (wcPattern == p && wcEver) return;
	wcEver = true; wcPattern = p; wcCo = Co();
	switch (p) {
	case 0: wcTX = wcTY = 0; break;
	case 1: wcTX = -400; break;
	case 2: wcTX = 400; break;
	case 3: wcTX = -800; break;
	case 4: wcTX = 800; break;
	case 11: wcTX = 1200; break;
	case 12: wcTY = 300; break;
	case 13: wcTY = -400; break;
	case 14: wcTY = -600; break;
	}
}
static int roomWindPattern() { for (const EntData &d : map.rooms[curRoom].ents) if (d.type == E_WINDPATTERN) return d.flags; return 0; }
void windNewController() { wcTX = wcTY = 0; wcPattern = 0; wcEver = false; wcCo = Co(); }
void windSetStart() { if (!wcEver) windSetPattern(roomWindPattern()); }
void windApplyPending() { windNewController(); if (windPending >= 0) windSetPattern(windPending); windSetStart(); windPending = -2; }
static void windSequence() { // the OnOff / Alternating coroutines
	float a = 0, b = 0, on = 0, off = 0; bool alt = false;
	switch (wcPattern) {
	case 5: a = -800; on = off = 3; break;   case 6: a = 800; on = off = 3; break;
	case 7: a = -800; on = off = 2; break;   case 8: a = 800; on = off = 2; break;
	case 9: alt = true; break;
	default: return;
	}
	(void)b;
	CO_BEGIN(wcCo)
	for (;;) {
		if (alt) {
			wcTX = -400; WAIT(wcCo, 1, 3.0f); wcTX = 0; WAIT(wcCo, 2, 2.0f); wcTX = 400; WAIT(wcCo, 3, 3.0f); wcTX = 0; WAIT(wcCo, 4, 2.0f);
		} else {
			wcTX = a; WAIT(wcCo, 5, on); wcTX = 0; WAIT(wcCo, 6, off);
		}
	}
	CO_END(wcCo)
}
static int gliderWindOn = -1; static int windMovedOn = -1; // frameCounter of the last wind move: exactly one application per frame (the transition-begin frame re-orders the new room's controller but must not double-apply)
void windControllerUpdate(bool transitioning) {
	windSequence();
	if (getenv("WINDDBG")) fprintf(stderr, "W %d tx=%.1f wind=%.3f,%.3f pat=%d\n", frameCounter + 67, wcTX, windX, windY, wcPattern);
	float tx = wcTX, ty = wcTY, dx = tx - windX, dy = ty - windY, len = sqrtf(dx * dx + dy * dy), maxMove = 1000 * DT;
	if (windX != tx || windY != ty) {
		if (len <= maxMove) { windX = tx; windY = ty; }
		else { windX += dx / len * maxMove; windY += dy / len * maxMove; }
	}
	if (getenv("WINDDBG")) fprintf(stderr, "WP %d %.4f\n", frameCounter + 67, windX);
	if ((windX != 0 || windY != 0) && !transitioning && !player.dead && windMovedOn != frameCounter) { windMovedOn = frameCounter; player.windMove(windX * 0.1f * DT, windY * 0.1f * DT); }
	if ((windX != 0 || windY != 0) && !transitioning && gliderWindOn != frameCounter) { gliderWindOn = frameCounter; gliderWindMove(windX * 0.1f * DT, windY * 0.1f * DT); } // WindMover components (the Glider)
}
void Player::windMove(float mx, float my) {
	const Room &wr = map.rooms[windRoom >= 0 ? windRoom : curRoom];
	if (getenv("WINDDBG") && frameCounter + 67 >= 1309 && frameCounter + 67 <= 1313) fprintf(stderr, "WM %d mx=%.5f rem=%.5f x=%d st=%d nw=%.2f\n", frameCounter + 67, mx, remX, x, state, noWindTimer);
	if ((windFirst ? justRespawned : jrWindBlock) || noWindTimer > 0 || state == StBoost || state == StDash || state == 10 || state == StDummy || (state >= 12 && state <= 15)) return;
	const Room &r = wr;
	if (mx != 0 && state != StClimb) {
		if (!collideAt(x - sgn(mx) * 3, y)) {
			if (ducking && onGround) mx *= 0;
			float ex = x + remX;
			if (mx < 0) mx = fmaxf(mx, (float)r.left() - (ex - 4)); else mx = fminf(mx, (float)r.right() - (ex + 4));
			moveH(mx, false);
		}
	}
	if (my == 0) return;
	if (!(bottom() > r.top()) || (!(spdY < 0) && onGroundAt(x, y))) return;
	if (state == StClimb) { if (!(my > 0 && climbNoMoveTimer <= 0)) return; my *= 0.4f; }
	if (my < 0) windMovedUp = true;
	moveV(my, false);
}
bool snowPending = false;
bool oshiroPending = false; // OshiroTrigger: the boss entity is added at the start of the next frame (EntityList.UpdateLists)
static void windTriggers() { // Trigger.OnEnter for WindTriggers the player just entered
	Player &p = player;
	for (Ent &e : ents) {
		if (e.type == E_WINDATTACK && !e.removed && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h)) { // WindAttackTrigger: one Snowball per room, then the trigger goes
			bool have = false; for (const Ent &s : ents) if (s.type == E_SNOWBALL) have = true;
			if (!have) snowPending = true;
			e.removed = true; continue;
		}
		if (e.type != E_WINDTRIGGER) continue;
		bool inside = overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h);
		if (inside && !e.triggered) { e.triggered = true; windSetPattern(e.d.flags); }
		else if (!inside) e.triggered = false;
	}
}
static bool windFirst_unused = false; // the controller is re-added with every room, after the player

static void spaceControllerUpdate() { // SpaceController.Update (the entity Level.LoadLevel adds when LevelData.Space): wraps the player round the camera's top / bottom edge
	if (!levelInSpace || player.dead) return;
	float top = camY, bottom = camY + 180.f; // Level.Camera.Top / Bottom (the port's int position: the target row is rounded)
	if ((float)player.top() > bottom + 12.f) player.y = (int)lroundf(top - 4.f) - player.hbB();                  // Bottom = Camera.Top - 4
	else if ((float)player.bottom() < top - 4.f) player.y = (int)lroundf(bottom + 12.f) - player.hbT();         // Top = Camera.Bottom + 12
}
void playerFrame() {
	if (getenv("MVDBG") && frameCounter + 67 == 1398) fprintf(stderr, "PF start x=%d spdX=%.2f state=%d%c", player.x, player.spdX, player.state, 10);
	if (windFirst) windControllerUpdate();
	player.update();
	spaceControllerUpdate();
	if (getenv("MVDBG") && frameCounter + 67 == 1398) fprintf(stderr, "PF after update x=%d dead=%d%c", player.x, player.dead, 10);
	chaseRecord(); // Player.UpdateChaserStates: a ChaserState per frame for BadelineOldsite (holds ints only)
	if (player.dead) return;
	windTriggers();
	player.playerColliders();
	if (!player.dead && player.inControl() && player.state != StDreamDash && plEnforceLevelBounds) enforceBounds(); // Player.Update: InControl && !Dead && State != 9 && EnforceLevelBounds // Player.InControl: false in the cutscene/dummy-like states 11-17, 23, 25
	player.updateHair();
	if (!windFirst) windControllerUpdate(false); // the controller entity updates after the player (Transitioning is only set from the next frame)
}
