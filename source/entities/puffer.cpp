// puffer.cpp - Celeste/Puffer.cs ("eyebomb", Farewell): the puffer fish. Idle on a 0.5 Hz sine, inflates when the player is near, explodes on a bottom hit / when the player is
// within 32 px below it, bounces off a head stomp, is launched by springs; returns 2.5 s after exploding. d.flags bit 0 = right (faces right).
// An Actor with Hitbox(12, 10, -6, -5) at Position (px, py, + remX / remY like Actor.movementCounter); depth 0, updates after the player; the PlayerCollider (Hitbox(14, 12, -7, -7)) runs in
// Player::playerColliders (pufferOnPlayer).
// Not ported: Level.Displacement bursts (no displacement pass), Input.Rumble, WaterInteraction.
#include "game_internal.h"

std::deque<PufferD> pfd;
void pufferClear() { pfd.clear(); }

// ---- Actor movement for the 12x10 hitbox (the same rules as theoMoveH / theoMoveV: tiles use the int-truncated bounds, solids compare floats)
static int pfSolidFirst(float px, float py) {
	int L = (int)(px - 6.0f), T = (int)(py - 5.0f);
	if (tilesRect(L, T, L + 12, T + 10)) return -2;
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if (e.removed || !e.collidable || !e.isSolid()) continue;
		if (ovf(px - 6, py - 5, px + 6, py + 5, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b())) return (int)i;
	}
	return -1;
}
static bool pfJumpThruBelow(float px, float py, float ny) { // CollideFirstOutside<JumpThru>
	for (const Ent &e : ents) {
		if (e.removed || !e.collidable || !e.isJumpThru()) continue;
		if (ovf(px - 6, ny - 5, px + 6, ny + 5, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b()) && !ovf(px - 6, py - 5, px + 6, py + 5, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b())) return true;
	}
	return false;
}
static bool pfOnGround(float px, float py) { return pfSolidFirst(px, py + 1.f) != -1 || pfJumpThruBelow(px, py, py + 1.f); }
static void pfOnCollideV(PufferD &t, int dirY);
static void pfMoveHExact(PufferD &t, int move, bool cb) {
	int s = move > 0 ? 1 : -1;
	while (move != 0) {
		if (pfSolidFirst(t.px + (float)s, t.py) != -1) { t.remX = 0; if (cb) t.hitSpeed.x *= -0.8f; return; } // OnCollideH
		move -= s; t.px += (float)s;
	}
}
static void pfMoveVExact(PufferD &t, int move, bool cb) {
	int s = move > 0 ? 1 : -1;
	while (move != 0) {
		bool hit = pfSolidFirst(t.px, t.py + (float)s) != -1 || (move > 0 && pfJumpThruBelow(t.px, t.py, t.py + (float)s));
		if (hit) { t.remY = 0; if (cb) pfOnCollideV(t, s); return; }
		move -= s; t.py += (float)s;
	}
}
static void pfMoveH(PufferD &t, float amt, bool cb) { t.remX += amt; int n = roundEven(t.remX); if (n) { t.remX -= n; pfMoveHExact(t, n, cb); } }
static void pfMoveV(PufferD &t, float amt, bool cb) { t.remY += amt; int n = roundEven(t.remY); if (n) { t.remY -= n; pfMoveVExact(t, n, cb); } }
static void pfMoveToX(PufferD &t, float x) { pfMoveH(t, x - (t.px + t.remX), false); }
static void pfMoveToY(PufferD &t, float y) { pfMoveV(t, y - (t.py + t.remY), false); }
static void pfOnCollideV(PufferD &t, int dirY) { // Puffer.OnCollideV
	if (!(dirY > 0)) return;
	for (int i = -1; i <= 1; i += 2)
		for (int j = 1; j <= 2; j++) {
			float vx = t.px + (float)(j * i), vy = t.py;
			if (pfSolidFirst(vx, vy) == -1 && !pfOnGround(vx, vy)) { t.px = vx; return; }
		}
	t.hitSpeed.y *= -0.2f;
}

void pufferLoad(Ent &e) { // Puffer(Vector2 position, bool faceRight)
	PufferD t; t.spr.create("pufferFish"); t.spr.play("idle");
	if (!(e.d.flags & 1)) t.facing.x = -1.f;
	t.idleSine.freq = 0.5f; t.idleSine.set(0.f); t.idleSine.randomize();
	t.anchorX = (float)e.d.x; t.anchorY = (float)e.d.y;
	t.px = (float)e.d.x + t.idleSine.value * 3.f; t.py = (float)e.d.y + t.idleSine.valueOverTwo * 2.f; // Position += (idleSine.Value * 3, idleSine.ValueOverTwo * 2)
	t.startX = t.lastSineX = t.lastSpeedX = t.px; t.startY = t.lastSineY = t.lastSpeedY = t.py;
	t.bounceW.init(0.6f, 2.5f); t.bounceW.onChange = nullptr; t.inflateW.init(0.6f, 2.f);
	e.w = e.h = 0; e.aux = (int)pfd.size(); pfd.push_back(t);
}

static bool pufferExploded(PufferD &t) { return t.state == 2; }
static void pufferExplode(int i) { // Puffer.Explode (Collider = pushRadius, Circle(40))
	PufferD &t = pfd[(size_t)ents[(size_t)i].aux]; Player &p = player;
	Audio::Play("event:/new_content/game/10_farewell/puffer_splode", t.px, t.py);
	t.spr.play("explode");
	V2 pc = playerCenter();
	if (!p.dead && rectCircle((float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), t.px, t.py, 40.f) && lineClear(t.px, t.py, pc.x, pc.y)) p.explodeLaunch(t.px, t.py, false, true);
	for (size_t k = 0; k < ents.size(); k++) { // TheoCrystal.ExplodeLaunch, TempleCrackedBlock.Break, TouchSwitch.TurnOn, FloatingDebris.OnExplode
		Ent &o = ents[k];
		if (o.removed) continue;
		if (o.type == E_THEO) {
			TheoData &th = thd[(size_t)o.aux];
			if (rectCircle(th.px - 4, th.py - 10, th.px + 4, th.py, t.px, t.py, 40.f) && lineClear(t.px, t.py, th.px, th.py - 5.f) && !th.held) { th.speed = safeNorm(v2(th.px - t.px, th.py - 5.f - t.py), 120.f); }
		} else if (o.type == E_TOUCHSWITCH) {
			if (rectCircle((float)o.x - 7, (float)o.y - 7, (float)o.x + 7, (float)o.y + 7, t.px, t.py, 40.f) && !o.flag) { o.flag = true; touchSwitchSfx(o); }
		} else if (o.type == E_FLOATING_DEBRIS && o.aux >= 0 && o.aux < (int)dbd.size()) {
			FloatDebrisData &d = dbd[(size_t)o.aux];
			if (rectCircle(d.x - 6, d.y - 6, d.x + 6, d.y + 6, t.px, t.py, 40.f)) { V2 v = safeNorm(v2(d.x - t.px, d.y - t.py), 160.f); d.px = v.x; d.py = v.y; d.accel = 4.f; } // pushOut = (Position - from).SafeNormalize(160), accelMult = 4
		}
	}
	templeCrackedBreakRadius(t.px, t.py);
	levelShake(0.3f);
	for (float num = 0.f; num < PC_PI * 2.f; num += 0.17453292f) {
		float ang = num + prRange(-PC_PI / 90.f, PC_PI / 90.f), len = floorf(prRange(12.f, 18.f));
		pEmitDir(PS_MID, PT_Seeker_P_Regen, t.px + cosf(ang) * len, t.py + sinf(ang) * len, num);
	}
}
static void pufferGotoGone(int i) {
	PufferD &t = pfd[(size_t)ents[(size_t)i].aux];
	float vx = t.px + (t.startX - t.px) * 0.5f, vy = t.py + (t.startY - t.py) * 0.5f;
	float dx = t.startX - t.px, dy = t.startY - t.py;
	if (dx * dx + dy * dy > 100.f) {
		if (fabsf(t.py - t.startY) > fabsf(t.px - t.startX)) { if (t.px > t.startX) vx += -24.f; else vx += 24.f; }
		else { if (t.py > t.startY) vy += -24.f; else vy += 24.f; }
	}
	t.curve[0] = t.px; t.curve[1] = t.py; t.curve[2] = t.startX; t.curve[3] = t.startY; t.curve[4] = vx; t.curve[5] = vy;
	t.collidable = false; ents[(size_t)i].collidable = false;
	t.goneTimer = 2.5f; t.state = 2;
}
static void pufferGotoIdle(int i) {
	PufferD &t = pfd[(size_t)ents[(size_t)i].aux];
	if (t.state == 2) { t.px = t.startX; t.py = t.startY; t.cantExplodeTimer = 0.5f; t.spr.play("recover"); Audio::Play("event:/new_content/game/10_farewell/puffer_reform", t.px, t.py); }
	t.lastSineX = t.lastSpeedX = t.anchorX = t.px; t.lastSineY = t.lastSpeedY = t.anchorY = t.py;
	t.hitSpeed = v2(0, 0); t.idleSine.set(0.f); t.state = 0;
}
static void pufferAlert(PufferD &t, bool restart, bool playSfx) {
	if (t.spr.currentId == "idle") {
		if (playSfx) Audio::Play("event:/new_content/game/10_farewell/puffer_expand", t.px, t.py);
		t.spr.play("alert"); t.inflateW.start();
	} else if (restart && playSfx) Audio::Play("event:/new_content/game/10_farewell/puffer_expand", t.px, t.py);
	t.alertTimer = 2.f;
}
static bool pufferProximityExplode(PufferD &t) {
	if (t.cantExplodeTimer > 0.f) return false;
	Player &p = player;
	if (p.dead) return false;
	V2 pc = playerCenter();
	return rectCircle((float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), t.px, t.py, 32.f) && pc.y >= t.py + 5.f - 4.f && lineClear(t.px, t.py, pc.x, pc.y); // CenterY >= Y + collider.Bottom - 4
}

static bool pufferHitSpring(int i, Ent &sp) { // Puffer.HitSpring
	PufferD &t = pfd[(size_t)ents[(size_t)i].aux];
	auto towardsX = [&](float target, float m) { float cur = t.px + t.remX; pfMoveH(t, approach(cur, target, m) - cur, false); };
	auto towardsY = [&](float target, float m) { float cur = t.py + t.remY; pfMoveV(t, approach(cur, target, m) - cur, false); };
	if (sp.type == E_SPRING) {
		if (t.hitSpeed.y >= 0.f) { t.hitSpeed = v2(0.f, -224.f); t.state = 1; towardsX((float)sp.x, 4.f); t.bounceW.start(); pufferAlert(t, true, false); return true; }
		return false;
	}
	if (sp.type == E_SPRINGL) {
		if (t.hitSpeed.x <= 60.f) { t.facing.x = 1.f; t.hitSpeed = v2(280.f, 0.f); t.state = 1; towardsY((float)sp.y, 4.f); t.bounceW.start(); pufferAlert(t, true, false); return true; }
		return false;
	}
	if (t.hitSpeed.x >= -60.f) { t.facing.x = -1.f; t.hitSpeed = v2(-280.f, 0.f); t.state = 1; towardsY((float)sp.y, 4.f); t.bounceW.start(); pufferAlert(t, true, false); return true; }
	return false;
}
static void pufferSpringCheck(int i) { // PufferCollider.Check (Spring.OnPuffer)
	for (size_t k = 0; k < ents.size(); k++) {
		Ent &o = ents[k];
		if (o.removed || !o.collidable || (o.type != E_SPRING && o.type != E_SPRINGL && o.type != E_SPRINGR)) continue;
		PufferD &t = pfd[(size_t)ents[(size_t)i].aux];
		float sl = (float)o.x - 8, st = (float)o.y - 10, sr = (float)o.x + 8, sb = (float)o.y; // Floor: Hitbox(16, 10, -8, -10)
		if (o.type == E_SPRINGL) { sl = (float)o.x; st = (float)o.y - 8; sr = (float)o.x + 12; sb = (float)o.y + 8; } // WallLeft: Hitbox(12, 16, 0, -8)
		if (o.type == E_SPRINGR) { sl = (float)o.x - 12; st = (float)o.y - 8; sr = (float)o.x; sb = (float)o.y + 8; } // WallRight: Hitbox(12, 16, -12, -8)
		if (ovf(t.px - 6, t.py - 5, t.px + 6, t.py + 5, sl, st, sr, sb) && pufferHitSpring(i, o)) { // Spring.BounceAnimate
			Audio::Play("event:/game/general/spring", (float)o.x, (float)o.y); springBounceAnim(o);
			if (o.attached >= 0) ents[(size_t)o.attached].triggered = true;
		}
	}
}

void pufferUpdate(int i) {
	Ent &e = ents[(size_t)i]; PufferD &t = pfd[(size_t)e.aux]; Player &p = player;
	// components: sprite, idleSine, bounceWiggler (sprite.Rotation = v * 20 deg), inflateWiggler
	t.spr.update(DT); t.idleSine.update();
	t.bounceW.update(); t.spr.rot = t.bounceW.Value * 20.f * (PC_PI / 180.f);
	t.inflateW.update();
	t.eyeSpin = approach(t.eyeSpin, 0.f, DT * 1.5f);
	t.scale = v2approach(t.scale, v2(1.f, 1.f), 1.f * DT);
	if (t.cannotHitTimer > 0.f) t.cannotHitTimer -= DT;
	if (t.state != 2 && t.cantExplodeTimer > 0.f) t.cantExplodeTimer -= DT;
	if (t.alertTimer > 0.f) t.alertTimer -= DT;
	if (p.dead) t.playerAliveFade = approach(t.playerAliveFade, 0.f, 1.f * DT);
	else { t.playerAliveFade = approach(t.playerAliveFade, 1.f, 1.f * DT); V2 pc = playerCenter(); t.lastPlayerX = pc.x; t.lastPlayerY = pc.y; }
	switch (t.state) {
	case 0: {
		if (t.px != t.lastSineX) t.anchorX += t.px - t.lastSineX;
		if (t.py != t.lastSineY) t.anchorY += t.py - t.lastSineY;
		float vx = t.anchorX + t.idleSine.value * 3.f, vy = t.anchorY + t.idleSine.valueOverTwo * 2.f;
		pfMoveToX(t, vx); pfMoveToY(t, vy);
		t.lastSineX = t.px; t.lastSineY = t.py;
		if (pufferProximityExplode(t)) { pufferExplode(i); pufferGotoGone(i); break; }
		bool alerted = !p.dead && ((float)p.x - t.px) * ((float)p.x - t.px) + (playerCenter().y - t.py) * (playerCenter().y - t.py) < 60.f * 60.f;
		if (alerted) pufferAlert(t, false, true);
		else if (t.spr.currentId == "alerted" && t.alertTimer <= 0.f) { Audio::Play("event:/new_content/game/10_farewell/puffer_shrink", t.px, t.py); t.spr.play("unalert"); }
		pufferSpringCheck(i);
		break;
	}
	case 1: {
		t.lastSpeedX = t.px; t.lastSpeedY = t.py;
		pfMoveH(t, t.hitSpeed.x * DT, true);
		pfMoveV(t, t.hitSpeed.y * DT, true);
		t.anchorX = t.px; t.anchorY = t.py;
		t.hitSpeed.x = approach(t.hitSpeed.x, 0.f, 150.f * DT);
		t.hitSpeed = v2approach(t.hitSpeed, v2(0, 0), 320.f * DT);
		if (pufferProximityExplode(t)) { pufferExplode(i); pufferGotoGone(i); break; }
		const Room &rm = map.rooms[curRoom];
		if (t.py - 5.f >= (float)(rm.bottom() + 5)) { t.spr.play("hidden"); pufferGotoGone(i); break; }
		pufferSpringCheck(i);
		if (t.hitSpeed.x == 0.f && t.hitSpeed.y == 0.f) { t.remX = t.remY = 0.f; pufferGotoIdle(i); }
		break;
	}
	case 2: {
		float num = t.goneTimer; t.goneTimer -= DT;
		if (t.goneTimer <= 0.5f) {
			SimpleCurve c; c.bx = t.curve[0]; c.by = t.curve[1]; c.ex = t.curve[2]; c.ey = t.curve[3]; c.cx = t.curve[4]; c.cy = t.curve[5];
			if (num > 0.5f) { // GetLengthParametric(8) > 8: the Position -> start curve is longer than 8 px
				float len = 0.f, lx = c.bx, ly = c.by;
				for (int k = 1; k <= 8; k++) { float x, y; c.point((float)k / 8.f, x, y); len += sqrtf((x - lx) * (x - lx) + (y - ly) * (y - ly)); lx = x; ly = y; }
				if (len > 8.f) Audio::Play("event:/new_content/game/10_farewell/puffer_return", t.px, t.py);
			}
			float x, y; c.point(easeCubeInOut(clampedMap(t.goneTimer, 0.5f, 0.f)), x, y); t.px = x; t.py = y;
		}
		if (t.goneTimer <= 0.f) { t.collidable = true; e.collidable = true; pufferGotoIdle(i); }
		break;
	}
	}
}

void pufferOnPlayer(int i, int hl, int ht, int hr, int hb) { // PlayerCollider(OnPlayer, Hitbox(14, 12, -7, -7)), run with the player's hurtbox
	Ent &e = ents[(size_t)i]; PufferD &t = pfd[(size_t)e.aux];
	if (!e.collidable || !ovf((float)hl, (float)ht, (float)hr, (float)hb, t.px - 7, t.py - 7, t.px + 7, t.py + 5)) return;
	if (t.state == 2 || !(t.cantExplodeTimer <= 0.f)) return;
	if (t.cannotHitTimer <= 0.f) {
		if ((float)hb > t.lastSpeedY + 3.f) { pufferExplode(i); pufferGotoGone(i); }
		else {
			player.bounce(t.py - 5.f);
			PufferD &u = pfd[(size_t)ents[(size_t)i].aux];
			u.scale = v2(1.2f, 0.8f); u.hitSpeed = v2(0.f, 200.f); u.state = 1; u.bounceW.start(); pufferAlert(u, true, false); // GotoHit
			Audio::Play("event:/new_content/game/10_farewell/puffer_boop", u.px, u.py);
			pfMoveToX(u, u.anchorX); u.idleSine.set(0.f); u.anchorX = u.lastSineX = u.px; u.anchorY = u.lastSineY = u.py; u.eyeSpin = 1.f;
		}
	}
	pfd[(size_t)ents[(size_t)i].aux].cannotHitTimer = 0.1f;
}

void pufferDraw(const Ent &e, float cx, float cy, bool front) { // Puffer.Render (depth 0: the "behind" pass)
	if (front || e.removed) return;
	PufferD &t = pfd[(size_t)e.aux];
	float inflate = 1.f + t.inflateW.Value * 0.4f;
	t.spr.scx = t.scale.x * inflate * t.facing.x; t.spr.scy = t.scale.y * inflate * t.facing.y;
	bool flag = false; int fr = t.spr.frame;
	const std::string &id = t.spr.currentId;
	if (id != "hidden" && id != "explode" && id != "recover") flag = true;
	else if (id == "explode" && fr <= 1) flag = true;
	else if (id == "recover" && fr >= 4) flag = true;
	float bx = floorf(t.px), by = floorf(t.py);
	if (flag) { // sprite.DrawSimpleOutline()
		int sub = t.spr.curSub();
		if (sub >= 0 && t.spr.data) {
			const Sub &u = subs[(size_t)sub];
			float ox = t.spr.data->hasOrigin ? t.spr.data->ox : u.w * t.spr.data->jx, oy = t.spr.data->hasOrigin ? t.spr.data->oy : u.h * t.spr.data->jy;
			static const int off[4][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};
			for (int k = 0; k < 4; k++) {
				float qx = bx - cx + (float)off[k][0], qy = by - cy + (float)off[k][1];
				if (t.spr.rot != 0) drawSubRot(sub, qx, qy, ox, oy, t.spr.scx, t.spr.scy, t.spr.rot, 0x000000FFu); else drawSub(sub, qx, qy, ox, oy, t.spr.scx, t.spr.scy, 0x000000FFu);
			}
		}
	}
	float dxp = t.px - t.lastPlayerX, dyp = t.py - t.lastPlayerY;
	float num2 = t.playerAliveFade * clampedMap(sqrtf(dxp * dxp + dyp * dyp), 128.f, 96.f);
	if (num2 > 0.f && t.state != 2) { // the 28-point arc of the player-direction indicator
		bool flag2 = false; float vx = t.lastPlayerX, vy = t.lastPlayerY;
		if (vy < t.py) { vy = t.py - (vy - t.py) * 0.5f; vx += vx - t.px; flag2 = true; }
		float radiansB = atan2f(vy - t.py, vx - t.px);
		for (int k = 0; k < 28; k++) {
			float num3 = sinf(sceneTime * 0.5f) * 0.02f;
			float num4 = -PC_PI / 30.f + ((float)k / 28.f + num3) * (3.2463126f - (-PC_PI / 30.f)); // Calc.Map (unclamped)
			num4 += t.bounceW.Value * 20.f * (PC_PI / 180.f);
			float ax = cosf(num4), ay = sinf(num4), px2 = t.px + ax * 32.f, py2 = t.py + ay * 32.f;
			float ad = fabsf(angleDiff(num4, radiansB));
			float tt = clampedMap(ad, PC_PI / 2.f, 0.17453292f);
			tt = easeCubeOut(tt) * 0.8f * num2;
			if (!(tt > 0.f)) continue;
			uint32_t col = 0xFFFFFF00u | (uint32_t)(fminf(tt, 1.f) * 255.f + 0.5f);
			if (k == 0 || k == 27) { drawLine(px2 - cx, py2 - cy, px2 - ax * 10.f - cx, py2 - ay * 10.f - cy, col); continue; }
			float sx = ax * sinf(sceneTime * 2.f + (float)k * 0.6f), sy = ay * sinf(sceneTime * 2.f + (float)k * 0.6f);
			if (k % 2 == 0) { sx = -sx; sy = -sy; }
			px2 += sx; py2 += sy;
			if (!flag2 && ad <= 0.17453292f) drawLine(px2 - cx, py2 - cy, px2 - ax * 3.f - cx, py2 - ay * 3.f - cy, col);
			else rect(floorf(px2 - cx), floorf(py2 - cy), 1.f, 1.f, col);
		}
	}
	t.spr.render(bx, by, cx, cy);
	if (t.spr.currentId == "alerted") { // the eye pupil: a 1x1 black rect
		float ex = t.px + 3.f * t.spr.scx, ey = t.py + (t.facing.x < 0.f ? -5.f : -4.f) * t.spr.scy;
		float ang = atan2f((t.lastPlayerY - 4.f) - ey, t.lastPlayerX - ex) + t.eyeSpin * (PC_PI * 2.f) * 2.f;
		float ux = cosf(ang), uy = sinf(ang);
		float oy2 = (float)roundf(-1.f + (fminf(fmaxf(uy, -1.f), 1.f) + 1.f) / 2.f * 3.f); // Calc.ClampedMap(val.Y, -1, 1, -1, 2)
		rect(floorf(ex + roundf(ux) - cx), floorf(ey + oy2 - cy), 1.f, 1.f, 0x000000FFu);
	}
}

// Solid.MoveHExact / MoveVExact over Tracker<Actor>: a solid that moves into a puffer pushes it (Actor.MoveHExact / MoveVExact with the SquishCallback); blocked -> Puffer.OnSquish: Explode(); GotoGone().
// Every puffer is tested, also a Gone one (the solid loop sets Collidable = true for the duration of the test). Called from theoCarryH / theoCarryV with the solid already moved and uncollidable.
void pufferRiders(int si, std::vector<char> &r) { // Solid.GetRiders, before the solid moves
	const Ent &s = ents[(size_t)si];
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_PUFFER || ents[i].removed) continue;
		const PufferD &t = pfd[(size_t)ents[i].aux];
		if (ovf(t.px - 6, t.py - 5 + 1, t.px + 6, t.py + 5 + 1, (float)s.l(), (float)s.t(), (float)s.r(), (float)s.b())) r[i] = 1;
	}
}
bool pufferCarry(int si, bool horiz, int move, int a, int b, const std::vector<char> &riders) { // horiz: a = left, b = right (before the move's resolution); vertical: a = top, b = bottom
	if (!ents[(size_t)si].collidable) return false;
	bool any = false;
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_PUFFER || ents[i].removed) continue;
		PufferD &t = pfd[(size_t)ents[i].aux]; const Ent &s = ents[(size_t)si];
		if (!ovf(t.px - 6, t.py - 5, t.px + 6, t.py + 5, (float)s.l(), (float)s.t(), (float)s.r(), (float)s.b())) {
			if (i < riders.size() && riders[i]) { // else if (riders.Contains(actor)): actor.MoveHExact / MoveVExact(move) with no squish callback
				ents[(size_t)si].collidable = false;
				if (horiz) pfMoveHExact(t, move, false); else pfMoveVExact(t, move, false);
				ents[(size_t)si].collidable = true; any = true;
			}
			continue;
		}
		int mv = horiz ? (move <= 0 ? move - (int)((t.px + 6) - (float)a) : move - (int)((t.px - 6) - (float)b))
		               : (move <= 0 ? move - (int)((t.py + 5) - (float)a) : move - (int)((t.py - 5) - (float)b));
		if (mv == 0) continue;
		ents[(size_t)si].collidable = false;
		int sg = mv > 0 ? 1 : -1; bool blocked = false;
		for (int m = mv; m != 0; m -= sg) {
			bool hit = horiz ? pfSolidFirst(t.px + (float)sg, t.py) != -1 : (pfSolidFirst(t.px, t.py + (float)sg) != -1 || (mv > 0 && pfJumpThruBelow(t.px, t.py, t.py + (float)sg)));
			if (hit) { blocked = true; break; }
			if (horiz) t.px += (float)sg; else t.py += (float)sg;
		}
		if (blocked) { if (horiz) t.remX = 0; else t.remY = 0; pufferExplode((int)i); pufferGotoGone((int)i); } // Puffer.OnSquish
		ents[(size_t)si].collidable = true; any = true;
	}
	return any;
}
