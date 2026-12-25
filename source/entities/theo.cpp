#include "game_internal.h"
  // ---------------------------------------------------------------- TheoCrystal + Holdable + the player's carry code
// Theo's Position is a float pair (carrying sets it to Player.Position + carryOffset + CarryYOffset); collisions follow
// Hitbox rules: tiles use the (int)-truncated bounds, entity solids compare floats.
std::vector<TheoData> thd;
int theoHeld = -1; // ents index of the carried crystal
bool haveHeldSave = false; static Ent heldSaveEnt; static TheoData heldSaveTd;

static int theoSolidFirst(float px, float py) {
	int L = (int)(px - 4.0f), T = (int)(py - 10.0f);
	if (tilesRect(L, T, L + 8, T + 10)) return -2;
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if (e.removed || !e.collidable) continue;
		if (!e.isSolid() && e.type != E_THEOHOLDINGBARRIER) continue;
		if (ovf(px - 4, py - 10, px + 4, py, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b())) return (int)i;
	}
	return -1;
}
bool theoOnGroundAt(float px, float py, int down) {
	if (theoSolidFirst(px, py + (float)down) != -1) return true;
	for (const Ent &e : ents) { // CollideCheckOutside<JumpThru>
		if (e.removed || !e.collidable || !e.isJumpThru()) continue;
		if (ovf(px - 4, py + (float)down - 10, px + 4, py + (float)down, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b()) &&
		    !ovf(px - 4, py - 10, px + 4, py, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b())) return true;
	}
	return false;
}
static V2 theoCenter(const TheoData &t) { return v2(t.px, t.py - 5.0f); }

struct TheoHit { int hit; int dirx, diry; };
static void theoOnCollideH(int i, TheoHit d);
static void theoOnCollideV(int i, TheoHit d);
static bool theoMoveHExact(int i, int move, bool cb) {
	TheoData &t = thd[ents[i].aux]; int s = move > 0 ? 1 : -1;
	while (move != 0) {
		int hit = theoSolidFirst(t.px + (float)s, t.py);
		if (hit != -1) { t.remX = 0; if (cb) theoOnCollideH(i, {hit, s, 0}); return true; }
		move -= s; t.px += (float)s;
	}
	return false;
}
static bool theoMoveVExact(int i, int move, bool cb) {
	TheoData &t = thd[ents[i].aux]; int s = move > 0 ? 1 : -1;
	while (move != 0) {
		int hit = theoSolidFirst(t.px, t.py + (float)s);
		if (hit != -1) { t.remY = 0; if (cb) theoOnCollideV(i, {hit, 0, s}); return true; }
		if (move > 0) { // CollideFirstOutside<JumpThru>
			bool jt = false;
			for (const Ent &e : ents) {
				if (e.removed || !e.collidable || !e.isJumpThru()) continue;
				if (ovf(t.px - 4, t.py + (float)s - 10, t.px + 4, t.py + (float)s, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b()) &&
				    !ovf(t.px - 4, t.py - 10, t.px + 4, t.py, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b())) { jt = true; break; }
			}
			if (jt) { t.remY = 0; if (cb) theoOnCollideV(i, {-1, 0, s}); return true; }
		}
		move -= s; t.py += (float)s;
	}
	return false;
}
void theoMoveH(int i, float amt, bool cb) { TheoData &t = thd[ents[i].aux]; t.remX += amt; int n = roundEven(t.remX); if (n) { t.remX -= n; theoMoveHExact(i, n, cb); } }
void theoMoveV(int i, float amt, bool cb) { TheoData &t = thd[ents[i].aux]; t.remY += amt; int n = roundEven(t.remY); if (n) { t.remY -= n; theoMoveVExact(i, n, cb); } }

static void theoImpactParticles(const TheoData &t, int dx, int dy) { // TheoCrystal.ImpactParticles(dir)
	float dir, px, py, rx, ry;
	if (dx > 0) { dir = PC_PI; px = t.px + 4.f; py = t.py - 4.f; rx = 0.f; ry = 6.f; }
	else if (dx < 0) { dir = 0.f; px = t.px - 4.f; py = t.py - 4.f; rx = 0.f; ry = 6.f; }
	else if (dy > 0) { dir = -PC_PI / 2.f; px = t.px; py = t.py; rx = 6.f; ry = 0.f; }
	else { dir = PC_PI / 2.f; px = t.px; py = t.py - 10.f; rx = 6.f; ry = 0.f; }
	pEmitNDir(PS_MID, PT_TheoCrystal_P_Impact, 12, px, py, rx, ry, dir);
}
    // glider.cpp
static void theoOnCollideH(int i, TheoHit d) {
	if (ents[i].type == E_GLIDER) { gliderOnCollideH(i, d.hit); return; }
	TheoData &t = thd[ents[i].aux];
	if (fabsf(t.speed.x) > 100.f) theoImpactParticles(t, d.dirx, d.diry);
	if (d.hit >= 0 && ents[d.hit].type == E_DASHSWITCH) dashSwitchDashed(ents[d.hit], t.speed.x > 0 ? 1 : t.speed.x < 0 ? -1 : 0, 0);
	t.speed.x *= -0.4f;
}
static void theoOnCollideV(int i, TheoHit d) {
	if (ents[i].type == E_GLIDER) { gliderOnCollideV(i, d.hit); return; }
	TheoData &t = thd[ents[i].aux];
	if (t.speed.y > 160.f) theoImpactParticles(t, d.dirx, d.diry);
	bool swapOrSwitch = d.hit >= 0 && (ents[d.hit].type == E_SWAPBLOCK || ents[d.hit].type == E_DASHSWITCH);
	if (d.hit >= 0 && ents[d.hit].type == E_DASHSWITCH) dashSwitchDashed(ents[d.hit], 0, t.speed.y > 0 ? 1 : t.speed.y < 0 ? -1 : 0);
	if (t.speed.y > 140.0f && !swapOrSwitch) t.speed.y *= -0.6f; else t.speed.y = 0;
}

// ---- Holdable
static void holdableRelease(int i, V2 force) {
	Ent &e = ents[i]; TheoData &t = thd[e.aux];
	if (theoSolidFirst(t.px, t.py) != -1) {
		if (force.x != 0) {
			bool flag = false; int num = force.x > 0 ? 1 : -1, n2 = 0;
			while (!flag && n2++ < 10) if (theoSolidFirst(t.px + (float)(num * n2), t.py) == -1) flag = true;
			if (flag) t.px += (float)(num * n2);
		}
		while (theoSolidFirst(t.px, t.py) != -1) t.py += 1.0f;
	}
	t.held = false; theoHeld = -1;
	if (e.type == E_GLIDER) { t.gravT = 0.1f; t.cannotHold = 0.3f; gliderOnRelease(i, force); return; } // Holdable.Release: gravityTimer 0.1, cannotHoldTimer = cannotHoldDelay (Glider 0.3); Glider.OnRelease
	t.gravT = 0.1f; t.cannotHold = 0.1f;
	// TheoCrystal.OnRelease
	if (force.x != 0 && force.y == 0) force.y = -0.4f;
	t.speed = force * 200.0f;
	if (t.speed.x != 0 || t.speed.y != 0) t.noGrav = 0.1f;
}
static void playerSwat(int dir) { if (theoHeld >= 0) holdableRelease(theoHeld, v2(0.8f * (float)dir, -0.25f)); }
void playerDrop() { if (theoHeld >= 0) holdableRelease(theoHeld, v2(0, 0)); }
void playerThrow() {
	if (theoHeld < 0) return;
	if (input.moveY == 1) playerDrop();
	else {
		holdableRelease(theoHeld, v2((float)player.facing, 0));
		player.spdX += 80.0f * (float)(-player.facing);
	}
}

// ---- carry-animation tracker (PlayerSprite frames that carry a CarryYOffset)
enum { CaNone = 0, CaIdle = 1, CaRun = 2, CaJump = 3, CaFall = 4 };
static const int caCount[5] = {0, 9, 12, 2, 2};
static const float caDelay[5] = {0, 0.1f, 0.07f, 0.1f, 0.1f};
static const int caLoop[5] = {0, 1, 0, 1, 0};
static const int caOff[5][12] = {{0}, {-1, -1, -1, 0, 0, 0, 0, 0, -1}, {-1, 0, 0, 0, -3, -2, -1, 0, 0, 0, -3, -1}, {-3, -3}, {-1, -1}};
static void carryAnimPlay(int id) { // Sprite.Play(id): id 0 = any other animation
	Player &p = player;
	if (p.cAnim == id && id != CaNone) return;
	if (id == CaNone) { p.cAnim = CaNone; p.cTexKind = CaNone; p.cTexFrame = 0; p.cAnimating = false; return; }
	p.cAnim = id; p.cFrame = 0; p.cTimer = 0; p.cAnimating = true; p.cTexKind = id; p.cTexFrame = 0;
}
void carryAnimStep() { // Sprite.Update
	Player &p = player;
	if (!p.cAnimating || p.cAnim == CaNone) return;
	p.cTimer += DT;
	if (fabsf(p.cTimer) < caDelay[p.cAnim]) return;
	p.cFrame += 1; p.cTimer -= caDelay[p.cAnim];
	if (p.cFrame >= caCount[p.cAnim]) {
		if (caLoop[p.cAnim]) { p.cFrame = 0; p.cTexFrame = 0; }
		else { p.cTexFrame = caCount[p.cAnim] - 1; p.cFrame = p.cTexFrame; p.cAnimating = false; p.cAnim = CaNone; p.cTimer = 0; } // ID cleared, texture stays on the last frame
	} else p.cTexFrame = p.cFrame;
}
void carryAnimDecide() { // Player.UpdateSprite for the holding branches
	Player &p = player;
	if (theoHeld < 0) { carryAnimPlay(CaNone); return; }
	int st = p.state;
	if (st == 20 || st == 18 || st == 19 || st == 21) return;
	if (st == 22 || st == 10 || st == StPickup || st == StSwim || st == StDreamDash || st == StClimb) { carryAnimPlay(CaNone); return; }
	if (p.dashAttacking()) { carryAnimPlay(CaNone); return; }
	if (p.ducking && st == StNormal) { carryAnimPlay(CaNone); return; }
	if (p.onGround) {
		if (fabsf(p.spdX) <= 25.0f && p.moveX == 0) carryAnimPlay(CaIdle);
		else carryAnimPlay(CaRun);
	} else if (p.spdY < 0) carryAnimPlay(CaJump);
	else carryAnimPlay(CaFall);
}
static float carryYOffset() {
	Player &p = player;
	if (p.cTexKind == CaNone) return 0;
	int idx = p.cTexFrame;
	if (p.cTexKind == CaFall) idx = p.cTexFrame; // frames 2,3 of jump_carry are stored as 0,1
	return (float)caOff[p.cTexKind][idx] * p.scaleY;
}
void playerCarry() { // Player.UpdateCarry
	if (theoHeld < 0) return;
	Player &p = player; TheoData &t = thd[ents[theoHeld].aux];
	t.px = (float)p.x + p.carryX; t.py = (float)p.y + p.carryY + carryYOffset();
}

// ---- pickup
static bool theoCheckPickup(int i) { // Holdable.Check(player): PickupCollider Hitbox(16,22,-8,-16) vs the player's collider
	const Ent &e = ents[i]; const TheoData &t = thd[e.aux];
	if (e.removed || t.dead) return false;
	Player &p = player;
	if (e.type == E_GLIDER) return ovf((float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), t.px - 10, t.py - 16, t.px + 10, t.py + 6); // Glider: Hold.PickupCollider = Hitbox(20, 22, -10, -16)
	return ovf((float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), t.px - 8, t.py - 16, t.px + 8, t.py + 6);
}
bool theoTryPickup() { // foreach Holdable: Check && Pickup
	Player &p = player;
	for (size_t i = 0; i < ents.size(); i++) {
		if ((ents[i].type != E_THEO && ents[i].type != E_GLIDER) || !theoCheckPickup((int)i)) continue;
		TheoData &t = thd[ents[i].aux];
		if (t.cannotHold > 0) continue; // Holdable.Pickup refuses while cannotHoldTimer runs
		t.held = true; theoHeld = (int)i; t.speed = v2(0, 0); // OnPickup
		if (ents[i].type == E_GLIDER) gliderOnPickup((int)i); // Glider.OnPickup (bubble burst, Persistent tag, wiggler)
		p.ducking = false; p.minHoldTimer = 0.35f;
		return true;
	}
	return false;
}
// Player.PickupCoroutine: Tween (CubeInOut, 0.16 s) moves carryOffset along a bezier to (0,-12)
Coro pickupRoutine() {
	Player &p = player;
	// Play(crystaltheo_lift); Rumble -- audio (M3)
	if (gliderSlowFall() && ((p.gliderBoostTimer - 0.16f > 0 && p.gliderBoostY < 0) || (sqrtf(p.spdX * p.spdX + p.spdY * p.spdY) > 180.f && p.spdY <= 0))) Audio::Play("event:/new_content/game/10_farewell/glider_platform_dissipate", (float)p.x, (float)p.y);
	float oldSpdX = p.spdX, oldSpdY = p.spdY, oldVarJump = p.varJumpTimer;
	p.spdX = p.spdY = 0;
	TheoData &t = thd[ents[theoHeld].aux];
	float bx = t.px - (float)p.x, by = t.py - (float)p.y; // val = Holding.Entity.Position - Position
	float sx = bx > 0 ? 1.0f : bx < 0 ? -1.0f : 0.0f;
	float cx = bx + sx * 2.0f, cy = -12.0f - 2.0f; // control = (val.X + Sign(val.X)*2, CarryOffsetTarget.Y - 2)
	p.carryX = bx; p.carryY = by; // carryOffset = val
	{ // tween = Tween.Create(Oneshot, CubeInOut, 0.16f, start: true); OnUpdate: carryOffset = curve.GetPoint(Eased); Add(tween)
		int tw = tweenAlloc();
		Tween &tt = tweens[tw];
		tt.init(TW_ONESHOT, easeCubeInOut, 0.16f, true);
		tt.onUpdate = [bx, by, cx, cy](Tween &e) {
			float num = 1.0f - e.eased; // SimpleCurve(begin = (bx,by), end = (0,-12), control)
			player.carryX = num * num * bx + 2.0f * num * e.eased * cx + e.eased * e.eased * 0.0f;
			player.carryY = num * num * by + 2.0f * num * e.eased * cy + e.eased * e.eased * -12.0f;
		};
		tt.add(-2);
		p.pickTw = tw;
	}
	co_await sub(tweenWaitRoutine(p.pickTw)); // yield return tween.Wait()
	p.spdX = oldSpdX; p.spdY = fminf(oldSpdY, 0.0f);
	p.varJumpTimer = oldVarJump;
	p.setState(StNormal); // StateMachine.State = 0
	gliderPickupBoost(); // if (Holding.SlowFall): the up-dash boost / -105 clamp / holdCannotDuck
}

// ---- Theo's own update
static void theoHitSeeker(int ti, int si) { // Holdable.HitSeeker + Seeker.OnHoldable reaction
	(void)ti; (void)si;
}
static void theoCheckColliders(int i);
static void theoShatterStep(int i);
static void updateTheo(int i) {
	Ent &e = ents[i]; TheoData &t = thd[e.aux]; Player &p = player;
	if (getenv("THDBG") && frameCounter >= atoi(getenv("THDBG")) && frameCounter < atoi(getenv("THDBG")) + 40) fprintf(stderr, "TH %d pos=%.3f,%.3f spd=%.3f,%.3f held=%d%c", frameCounter, t.px, t.py, t.speed.x, t.speed.y, (int)t.held, 10);
	// Actor.Update runs the components (Holdable timers) first
	if (t.cannotHold > 0) t.cannotHold -= DT;
	if (t.gravT > 0) t.gravT -= DT;
	t.liftX = t.liftY = 0; // Actor.Update: LiftSpeed = 0, the grace timer then drops lastLiftSpeed
	if (t.liftTimer > 0) { t.liftTimer -= DT; if (t.liftTimer <= 0) t.lastLiftX = t.lastLiftY = 0; }
	if (t.shattering) { theoShatterStep(i); return; } // Update: components first, then `if (shattering || dead) return`
	if (t.dead) return;
	if (t.swat > 0) t.swat -= DT;
	if (t.pedestal) return;
	if (t.held) t.prevLift = v2(0, 0);
	else {
		if (theoOnGroundAt(t.px, t.py)) {
			float target = !theoOnGroundAt(t.px + 3.0f, t.py) ? 20.0f : (theoOnGroundAt(t.px - 3.0f, t.py) ? 0.0f : -20.0f);
			t.speed.x = approach(t.speed.x, target, 800.0f * DT);
			V2 lift = (t.liftX == 0 && t.liftY == 0) ? v2(t.lastLiftX, t.lastLiftY) : v2(t.liftX, t.liftY);
			if (lift.x == 0 && lift.y == 0 && (t.prevLift.x != 0 || t.prevLift.y != 0)) {
				t.speed = t.prevLift; t.prevLift = v2(0, 0);
				t.speed.y = fminf(t.speed.y * 0.6f, 0.0f);
				if (t.speed.x != 0 && t.speed.y == 0) t.speed.y = -60.0f;
				if (t.speed.y < 0) t.noGrav = 0.15f;
			} else {
				t.prevLift = lift;
				if (lift.y < 0 && t.speed.y < 0) t.speed.y = 0;
			}
		} else if (t.gravT <= 0) {
			float num = 800.0f;
			if (fabsf(t.speed.y) <= 30.0f) num *= 0.5f;
			float num2 = 350.0f;
			if (t.speed.y < 0) num2 *= 0.5f;
			t.speed.x = approach(t.speed.x, 0.0f, num2 * DT);
			if (t.noGrav > 0) t.noGrav -= DT;
			else t.speed.y = approach(t.speed.y, 200.0f, num * DT);
		}
		{ TheoData &q = thd[ents[i].aux]; q.prevX = q.px + q.remX; q.prevY = q.py + q.remY; }
		theoMoveH(i, thd[ents[i].aux].speed.x * DT, true);
		theoMoveV(i, thd[ents[i].aux].speed.y * DT, true);
		TheoData &u = thd[ents[i].aux];
		const Room &rm = map.rooms[curRoom];
		float cx = u.px;
		if (cx > (float)rm.right()) {
			theoMoveH(i, 32.0f * DT, false);
			if (u.px - 4.0f - 8.0f > (float)rm.right()) { ents[i].removed = true; return; }
		} else {
			if (u.px - 4.0f < (float)rm.left()) { u.px = (float)rm.left() + 4.0f; u.speed.x *= -0.4f; }
			else if (u.py - 10.0f < (float)(rm.top() - 4)) { u.py = (float)(rm.top() + 4) + 10.0f; u.speed.y = 0; }
			else if (u.py > (float)rm.bottom() && assists().Invincible) { u.py = (float)rm.bottom(); u.speed.y = -300.f; Audio::Play("event:/game/general/assist_screenbottom", u.px, u.py); } // Invincible: bounce off the screen bottom
			else if (u.py - 10.0f > (float)rm.bottom()) {
				u.dead = true; // Die(): kills the player
				if (!p.dead) p.die("theo fell");
			}
		}
		if (u.px < (float)(rm.left() + 10)) theoMoveH(i, 32.0f * DT, false);
		// CollideFirst<TempleGate>: nudged out of a closing gate
		for (size_t g = 0; g < ents.size(); g++) {
			if (ents[g].type != E_TEMPLEGATE || ents[g].removed || !ents[g].collidable) continue;
			TheoData &w = thd[ents[i].aux];
			if (ovf(w.px - 4, w.py - 10, w.px + 4, w.py, (float)ents[g].l(), (float)ents[g].t(), (float)ents[g].r(), (float)ents[g].b()) && !p.dead) {
				ents[g].collidable = false;
				float d = (float)p.x - w.px; int sg = d > 0 ? 1 : d < 0 ? -1 : 0;
				theoMoveH(i, (float)(sg * 32) * DT, false);
				ents[g].collidable = true;
				break;
			}
		}
	}
	if (!thd[ents[i].aux].dead) theoCheckColliders(i);
	TheoData &v = thd[ents[i].aux];
	if (v.hitSeeker >= 0 && v.swat <= 0) {
		// hitSeeker.Check(Hold): still overlapping the seeker's attack hitbox?
		const Ent &s = ents[v.hitSeeker];
		bool still = ovf(v.px - 4, v.py - 10, v.px + 4, v.py, (float)s.x - 6, (float)s.y - 2, (float)s.x + 6, (float)s.y + 6);
		if (!still) v.hitSeeker = -1;
	}
}
static void seekerOnHoldable(int si, int ti) {
	Ent &se = ents[si]; SeekerData &s = skd[se.aux]; TheoData &t = thd[ents[ti].aux];
	V2 sc = skPos(se), tc = theoCenter(t);
	bool dangerous = !t.held && (t.speed.x != 0 || t.speed.y != 0) && t.hitSeeker != si;
	if (s.state != SkRegenerate && dangerous) {
		if (!t.held) t.speed = safeNorm(tc - sc, 120.0f); // HitSeeker
		skSetState(si, SkStunned);
		skd[se.aux].speed = safeNorm(sc - tc, 120.0f);
		skd[se.aux].scaleWiggler.start();
	} else if ((s.state == SkAttack || s.state == SkSkidding) && t.held) {
		float sx = s.speed.x; int dir = sx > 0 ? 1 : sx < 0 ? -1 : 0;
		if (t.held && t.hitSeeker == -1) { t.swat = 0.1f; t.hitSeeker = si; playerSwat(dir); } // Swat
		skSetState(si, SkStunned);
		skd[se.aux].speed = safeNorm(sc - tc, 120.0f);
		skd[se.aux].scaleWiggler.start();
	}
}
static void theoCheckColliders(int i) { // Holdable.CheckAgainstColliders
	for (size_t k = 0; k < ents.size(); k++) {
		Ent &o = ents[k];
		if (o.removed) continue;
		TheoData &t = thd[ents[i].aux];
		float l = t.px - 4, tp = t.py - 10, r = t.px + 4, b = t.py;
		if (o.type == E_SEEKER && o.collidable) {
			if (ovf(l, tp, r, b, (float)o.x - 6, (float)o.y - 2, (float)o.x + 6, (float)o.y + 6)) seekerOnHoldable((int)k, i);
		} else if (o.type == E_SPINNER && o.collidable) { // CrystalStaticSpinner.OnHoldable -> Holdable.HitSpinner
			bool hit = rectCircle(l, tp, r, b, o.fx, o.fy, 6) || ovf(l, tp, r, b, floorf(o.fx - 8), floorf(o.fy - 3), floorf(o.fx + 8), floorf(o.fy + 1));
			if (hit && !t.held && sqrtf(t.speed.x * t.speed.x + t.speed.y * t.speed.y) < 0.01f) {
				float lx = t.liftX == 0 && t.liftY == 0 ? t.lastLiftX : t.liftX, ly = t.liftX == 0 && t.liftY == 0 ? t.lastLiftY : t.liftY;
				float dx = t.prevX - (t.px + t.remX), dy = t.prevY - (t.py + t.remY);
				if (sqrtf(lx * lx + ly * ly) < 0.01f && sqrtf(dx * dx + dy * dy) < 0.01f && theoOnGroundAt(t.px, t.py)) {
					float sx = t.px - o.fx; int num = sx > 0 ? 1 : sx < 0 ? -1 : 0; if (num == 0) num = 1;
					t.speed.x = (float)num * 120.0f; t.speed.y = -30.0f;
				}
			}
		} else if (o.type == E_BIGEYEBALL && o.collidable) { // TempleBigEyeball.OnHoldable: the crystal must fly into the eye (Speed.X > 32, not held)
			if (!t.held && t.speed.x > 32.0f) eyeballTrigger((int)k);
		} else if (o.type == E_MINITEXTBOXTRIG && (o.d.flags & 3) == 2) { // MiniTextboxTrigger OnTheoEnter: HoldableCollider
			if (ovf(l, tp, r, b, (float)o.d.x, (float)o.d.y, (float)(o.d.x + o.d.w), (float)(o.d.y + o.d.h))) miniTrigger((int)k);
		} else if (o.type == E_HEART) { // HeartGem.OnHoldable: Dangerous = !IsHeld && Speed != Zero
			hgHoldable((int)k, l, tp, r, b, !t.held && (t.speed.x != 0 || t.speed.y != 0));
		} else if (o.type == E_TOUCHSWITCH) {
			if (!o.flag && ovf(l, tp, r, b, (float)o.x - 10, (float)o.y - 10, (float)o.x + 10, (float)o.y + 10)) { o.flag = true; game_log("touch switch (theo) %d,%d", o.x, o.y); touchSwitchSfx(o); }
		}
	}
}
void theoRoomLoaded() {
	// a held crystal travels with the player; other crystals in the new room remove themselves
	if (haveHeldSave) {
		for (Ent &e : ents) if (e.type == E_THEO) e.removed = true;
		Ent h = heldSaveEnt; h.aux = (int)thd.size(); thd.push_back(heldSaveTd);
		ents.push_back(h); theoHeld = (int)ents.size() - 1;
		haveHeldSave = false;
	}
}
void theoBeforeClear() {
	haveHeldSave = false;
	if (theoHeld >= 0 && theoHeld < (int)ents.size() && !player.dead) { heldSaveEnt = ents[theoHeld]; heldSaveTd = thd[heldSaveEnt.aux]; haveHeldSave = true; }
	else theoHeld = -1;
}
void clearTheos() { thd.clear(); }
bool theoHolding() { return theoHeld >= 0; }

void updateTheos(bool pre) {
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_THEO || ents[i].removed) continue;
		bool heldNow = thd[ents[i].aux].held;
		if (heldNow == pre) continue; // an unheld crystal (depth 100) updates before the player, a held one (depth -1) after it
		updateTheo((int)i);
	}
}

void theoGateAwake() { // TempleGate.Awake for HoldingTheo: starts open when Theo is nearby
	for (Ent &g : ents) if (g.type == E_TEMPLEGATE && g.d.flags == 3 && theoGateNearby(g)) gateStartOpen(g);
}

const Ent *firstTheo() { for (const Ent &e : ents) if (e.type == E_THEO && !e.removed) return &e; return nullptr; }
bool theoGateNearby(const Ent &g) { // TempleGate.TheoIsNearby
	const Ent *t = firstTheo();
	if (!t || thd[t->aux].px > (float)g.x + 10.0f) return true;
	V2 from = v2((float)g.x + 4.0f, (float)g.y + (float)(g.d.h / 2)), c = theoCenter(thd[t->aux]);
	return v2distsq(from, c) < (g.flag ? 6400.0f : 4096.0f);
}
void gateCloseBehindTheo(int i) { // CloseBehindPlayerAndTheo
	Ent &g = ents[i];
	CO_BEGIN(g.co)
	for (;;) {
		bool ok;
		{ const Ent *t = firstTheo(); ok = !player.dead && player.left() > ents[i].r() + 4 && !ents[i].up && t && thd[t->aux].px - 4.0f > (float)ents[i].r() + 4.0f; }
		if (ok) break;
		YIELD(g.co, 1);
	}
	gateClose(ents[i]); ents[i].counter = 11;
	CO_END(g.co)
}

// ---- solids carrying / pushing the crystal (Solid.MoveHExact / MoveVExact over Tracker<Actor>)
std::vector<char> theoRiders(int si) {
	std::vector<char> r(ents.size(), 0);
	const Ent &s = ents[si];
	for (size_t i = 0; i < ents.size(); i++) {
		if ((ents[i].type != E_THEO && ents[i].type != E_GLIDER) || ents[i].removed) continue;
		const TheoData &t = thd[ents[i].aux];
		if (t.speed.y == 0 && ovf(t.px - 4, t.py + 1 - 10, t.px + 4, t.py + 1, (float)s.l(), (float)s.t(), (float)s.r(), (float)s.b())) r[i] = 1;
	}
	pufferRiders(si, r); // Puffer: Actor.IsRiding(solid) = CollideCheck(solid, Position + UnitY)

	return r;
}
static bool theoSquish(int i, int pusher, float targetX, float targetY) { // Actor.TrySquishWiggle; false -> TheoCrystal.Die
	TheoData &t = thd[ents[i].aux];
	ents[pusher].collidable = true;
	for (int a = 0; a <= 3; a++) for (int b = 0; b <= 3; b++) {
		if (!a && !b) continue;
		for (int n1 = 1; n1 >= -1; n1 -= 2) for (int n2 = 1; n2 >= -1; n2 -= 2) {
			float vx = (float)(a * n1), vy = (float)(b * n2);
			if (theoSolidFirst(t.px + vx, t.py + vy) == -1) { t.px += vx; t.py += vy; ents[pusher].collidable = false; return true; }
		}
	}
	for (int a = 0; a <= 3; a++) for (int b = 0; b <= 3; b++) {
		if (!a && !b) continue;
		for (int n1 = 1; n1 >= -1; n1 -= 2) for (int n2 = 1; n2 >= -1; n2 -= 2) {
			float vx = (float)(a * n1), vy = (float)(b * n2);
			if (theoSolidFirst(targetX + vx, targetY + vy) == -1) { t.px = targetX + vx; t.py = targetY + vy; ents[pusher].collidable = false; return true; }
		}
	}
	ents[pusher].collidable = false;
	if (ents[i].type == E_GLIDER) { if (t.held) playerDrop(); ents[i].removed = true; ents[i].collidable = false; return false; } // Glider.OnSquish: !TrySquishWiggle -> RemoveSelf
	if (!t.dead && !assists().Invincible) { t.dead = true; if (!player.dead) player.die("theo squished"); } // TheoCrystal.OnSquish: !TrySquishWiggle && !Invincible
	return false;
}
 // puffer.cpp
void theoCarryH(int si, int move, int left, int right, const std::vector<char> &riders) {
	if (!ents[si].collidable) return;
	pufferCarry(si, true, move, left, right, riders); // Solid.MoveHExact over the puffers (Farewell)
	for (size_t i = 0; i < ents.size(); i++) {
		if ((ents[i].type != E_THEO && ents[i].type != E_GLIDER) || ents[i].removed) continue;
		TheoData &t = thd[ents[i].aux];
		if (t.dead) continue;
		const Ent &s = ents[si];
		if (ovf(t.px - 4, t.py - 10, t.px + 4, t.py, (float)s.l(), (float)s.t(), (float)s.r(), (float)s.b())) {
			int mv = move <= 0 ? move - (int)((t.px + 4) - (float)left) : move - (int)((t.px - 4) - (float)right);
			float tx = t.px + (float)mv, ty = t.py;
			ents[si].collidable = false;
			if (mv != 0 && theoMoveHExact((int)i, mv, false)) { /* collided: squish */ if (!theoSquish((int)i, si, tx, ty)) {} }
			t = thd[ents[i].aux];
			TheoData &u = thd[ents[i].aux]; u.liftX = ents[si].liftX; u.liftY = ents[si].liftY; if (u.liftX != 0 || u.liftY != 0) { u.lastLiftX = u.liftX; u.lastLiftY = u.liftY; u.liftTimer = 0.1f; }
			ents[si].collidable = true;
		} else if (riders[i]) {
			ents[si].collidable = false;
			theoMoveHExact((int)i, move, false);
			TheoData &u = thd[ents[i].aux]; u.liftX = ents[si].liftX; u.liftY = ents[si].liftY; if (u.liftX != 0 || u.liftY != 0) { u.lastLiftX = u.liftX; u.lastLiftY = u.liftY; u.liftTimer = 0.1f; }
			ents[si].collidable = true;
		}
	}
}
void theoCarryV(int si, int move, int top, int bottom, const std::vector<char> &riders) {
	if (!ents[si].collidable) return;
	pufferCarry(si, false, move, top, bottom, riders); // Solid.MoveVExact over the puffers (Farewell)
	for (size_t i = 0; i < ents.size(); i++) {
		if ((ents[i].type != E_THEO && ents[i].type != E_GLIDER) || ents[i].removed) continue;
		TheoData &t = thd[ents[i].aux];
		if (t.dead) continue;
		const Ent &s = ents[si];
		if (ovf(t.px - 4, t.py - 10, t.px + 4, t.py, (float)s.l(), (float)s.t(), (float)s.r(), (float)s.b())) {
			int mv = move <= 0 ? move - (int)(t.py - (float)top) : move - (int)((t.py - 10) - (float)bottom);
			float tx = t.px, ty = t.py + (float)mv;
			ents[si].collidable = false;
			if (mv != 0 && theoMoveVExact((int)i, mv, false)) { if (!theoSquish((int)i, si, tx, ty)) {} }
			TheoData &u = thd[ents[i].aux]; u.liftX = ents[si].liftX; u.liftY = ents[si].liftY; if (u.liftX != 0 || u.liftY != 0) { u.lastLiftX = u.liftX; u.lastLiftY = u.liftY; u.liftTimer = 0.1f; }
			ents[si].collidable = true;
		} else if (riders[i]) {
			ents[si].collidable = false;
			theoMoveVExact((int)i, move, false);
			TheoData &u = thd[ents[i].aux]; u.liftX = ents[si].liftX; u.liftY = ents[si].liftY; if (u.liftX != 0 || u.liftY != 0) { u.lastLiftX = u.liftX; u.lastLiftY = u.liftY; u.liftTimer = 0.1f; }
			ents[si].collidable = true;
		}
	}
}

bool theoBlocksRightExit() { for (const Ent &e : ents) if (e.type == E_THEO && !e.removed) return theoHeld < 0; return false; }

// ---------------------------------------------------------------- HeartGem (crystal heart): heartgem.cpp / fakeheart.cpp

// ---- TheoCrystalPedestal (e-00) - ports Celeste/TheoCrystalPedestal.cs
// The frozen crystal is pinned to the pedestal until a dash breaks it free. In the real game CS05_SaveTheo (started by the
// ch5_found_theo EventTrigger) walks the player over and dashes the pedestal; the cutscene is not ported (M3), so the trigger
// only unlocks the pedestal (TryToBreakCrystal's Collidable = true) and the player dashes it manually.
int firstCrystal() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_THEO && !ents[i].removed) return (int)i; return -1; }
int firstPedestal() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_THEOPEDESTAL && !ents[i].removed) return (int)i; return -1; }
void updateTheoPedestal(int i) { // Update: pin the crystal to Position + (0,-32) while !DroppedTheo
	Ent &p = ents[i];
	if (p.flag) return; // DroppedTheo
	int ci = firstCrystal();
	if (ci < 0) return;
	TheoData &t = thd[ents[ci].aux];
	t.px = (float)p.x + 16.0f; t.py = (float)p.y + 32.0f; // e.x = data.x - 16, e.y = data.y - 64 (Collider.Position (-16,-64))
	t.pedestal = true; // OnPedestal
}
void theoPedestalDash(int i) { // OnDashCollide: frees the crystal (returns Rebound; the caller re-bounds the player)
	Ent &p = ents[i];
	p.flag = true; p.collidable = false; // DroppedTheo = true; Collidable = false
	int ci = firstCrystal();
	if (ci >= 0) { TheoData &t = thd[ents[ci].aux]; t.pedestal = false; t.speed = v2(0.0f, -300.0f); }
	game_log("theo crystal break free");
	celesteFreeze(0.1f); // Level.Flash / rumble / crystaltheo_break_free are presentation (M3)
}

// ---- TempleBigEyeball (e-11) - ports Celeste/TempleBigEyeball.cs
void eyeballTrigger(int i) { // OnHoldable: a thrown (not held) crystal with Speed.X > 32 bursts the eye
	Ent &e = ents[i];
	e.flag = true; e.counter = 1; e.collidable = false; // triggered = true, Collidable = false
	int ci = firstCrystal();
	if (ci >= 0) { TheoData &t = thd[ents[ci].aux]; t.speed = v2(-50.0f, -10.0f); }
	for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_TEMPLEEYE) ents[k].flag = true; // TempleEye.Burst()
	game_log("eyeball destroy");
}
void eyeballPlayerCollider(int i, int hl, int ht, int hr, int hb) { // OnPlayer (before triggered): bounce the player off
	Ent &e = ents[i];
	if (e.flag) return;
	if (!overlap(hl, ht, hr, hb, e.x, e.y, e.x + e.w, e.y + e.h)) return;
	player.explodeLaunch((float)player.x + 20.0f, player.centerY()); // Player.Center + UnitX * 20
	playerSwat(-1);
	game_log("eyeball bounce");
}
static void theoShatterStart(int i) { TheoData &t = thd[ents[i].aux]; t.shattering = true; t.shatterStage = 0; t.shatterP = 0; }
static void theoShatterStep(int i) { // IEnumerator Shatter: Position += Speed*(1-p)*dt; 0.5s; 1s (Shake/sprite are presentation)
	TheoData &t = thd[ents[i].aux];
	if (t.shatterStage == 0) {
		if (t.shatterP < 1.0f) { t.px += t.speed.x * (1.0f - t.shatterP) * DT; t.py += t.speed.y * (1.0f - t.shatterP) * DT; t.shatterP += DT; }
		else { t.shatterStage = 1; t.shatterT = 0.5f; }
		return;
	}
	if (t.shatterStage == 1) { t.shatterT -= DT; if (t.shatterT <= 0) { t.shatterStage = 2; t.shatterT = 1.0f; } return; }
	if (t.shatterStage == 2) { t.shatterT -= DT; if (t.shatterT <= 0) t.shatterStage = 3; return; }
}
   // temple.cpp
void updateBigEyeball(int i) {
	Ent &e = ents[i];
	if (e.counter < 2 && !player.dead) glitchValue = clampedMapRange(fabsf((float)e.d.x - (float)player.x), 100.f, 900.f, 0.2f, 0.f); // Update: Glitch.Value = ClampedMap(|X - player.X|, 100, 900, 0.2, 0) unless bursting
	eyeballShockwaveTick(i); // Update: the shockwave timer runs while not triggered
	if (!e.counter) return; // waits for the holdable trigger
	if (e.counter == 1) { e.counter = 2; return; } // Add(new Coroutine(Burst())): the first step runs one update later
	CO_BEGIN(e.co2)
	celesteFreeze(0.1f); // StartCutscene / RegisterAreaComplete; audio is presentation
	YIELD(e.co2, 1);
	glTwFrom = glitchValue; glTwT = 0.f; // float start = Glitch.Value; Tween 0.5 s: Glitch.Value = Lerp(start, 0, t.Eased) (fxUpdate)
	player.setState(StDummy); // StateMachine.State = 11, Locked (state 11 is out of control)
	{ int ci = firstCrystal(); if (ci >= 0) theoShatterStart(ci); } // Add(new Coroutine(entity.Shatter()))
	WAIT(e.co2, 2, 2.0f);
	e.visible = false;
	WAIT(e.co2, 3, 1.0f); // Fader fade
	WAIT(e.co2, 4, 1.0f);
	eyeballComplete(); // EndCutscene; CompleteArea(spotlightWipe: false)
	game_log("5a area complete");
	CO_END(e.co2)
}

// ---- EventTrigger.OnEnter for the 5A events (eventTrigger -> csEvents; the event names live in the converted data
// as the entity's tile string, read with entString()). Handlers may re-fire if the player leaves and re-enters the trigger
// (the framework re-arms; C# EventTrigger fires once per room visit) -- both here are idempotent, so that is parity-safe.
// ch5_found_theo -> CS05_SaveTheo (cutscene is M3): the placeholder only unlocks the pedestal
// (TryToBreakCrystal's `TheoCrystalPedestal.Collidable = true`), guarded by the C# `if (!GetFlag(CS05_SaveTheo.Flag))`.
// (ch5_found_theo -> CS05_SaveTheo runs from cutscenes/ch5.cpp)
// cancel_ch5_see_theo -> sets the interact flags and the darkness-ignore for the current level (EventTrigger.cs case; the
// `Add(new Coroutine(Brighten()))` presentation is M3)

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerTheoHooks() {
	csAddEvent("cancel_ch5_see_theo", [](Ent &e) {
	const Room &r = map.rooms[curRoom];
	sessFlags.insert("it_ch5_see_theo"); sessFlags.insert("it_ch5_see_theo_b");
	sessFlags.insert("ignore_darkness_" + r.name);
	game_log("cancel ch5 see theo");
	});
}
