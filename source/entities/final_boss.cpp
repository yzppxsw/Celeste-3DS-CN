// entities/final_boss.cpp - 6A: the Badeline boss. Ports Celeste/FinalBoss.cs, FinalBossShot.cs,
// FinalBossBeam.cs and FinalBossMovingBlock.cs, plus FallingBlock.CreateFinalBossBlock
// (the boss-triggered falling blocks; the fall sequence itself lives in game.cpp updateFalling).
//
// Field carrier table (per entity, mirroring the surrounding port style):
// E_FINALBOSS:           fx/fy = Position (fy holds the Sitting +16 shift until the first hit), counter = nodeIndex,
//                        flag = Moving, timer2 = startHit Alarm, at = MoveSequence attract grace,
//                        pct = relocation tween timer, co = MoveSequence (pc 99 = idle), co3 = attack Coroutine slot,
//                        up = playerHasMoved, aux = FbData slot (facing / helpers)
// E_BOSSFALLINGBLOCK:    Solid record; len = FallDelay set by the boss (updateFalling reads it for the E_BOSSFALLINGBLOCK branch)
// E_BOSSMOVINGBLOCK:     Solid record; pct = StartMoving delay, len = pending Destroy timer, aux = destroy pending,
//                        flag = started, co = MoveSequence (pc 99 = idle); d.flags = BossNodeIndex;
//                        d.tiles = box tiles, then the move path as (x, y) int16 pairs (node 0 is the start position)
// E_BOSSSHOT/E_BOSSBEAM: runtime-only entities (spawned by the boss); fx/fy = Position,
//                        shots: at = AppearTime, timer = CantKillTime, pct = sine phase, len = sineMult,
//                        beams: len = chargeTimer, timer2 = FollowTimer, timer = ActiveTime, pct = BeamAlpha, up = locked,
//                        aux = BossShot/BossBeam data slot (Speed / Perpendicular / Angle)
//
// Sprites (sprites.txt "badeline_boss" family + characters/badelineBoss/ atlas frames, sprite_ids.d/a6boss):
// FbData.spr = badeline_boss (idle / attack1* / attack2* / getHit->star->recoverHit per vanilla; created at load,
//                        idle until the first touch; the Sitting NormalSprite (PlayerSprite Badeline "laugh") is
//                        NOT ported - the silhouette renders while sitting). BossShot.spr = badeline_projectile
//                        (charge auto-loop), BossBeam.spr/spr2 = badeline_beam (_start) rotated-tiled by Beam tessellation.
// Remaining presentation gaps (M3/M4): ReflectionTentacles raise/retreat (E_TENTACLES inert), CS06_BossIntro/BossMid
// cutscenes, CameraLocker, MiniTextbox discussions, particles, TrailManager, Displacement, rumble, FMOD audio, bossBg.
#include "game_internal.h"
 // runtime-only entity kinds (no map records)

 // Speed, Perpendicular, anchor, SineWave counter, sineMult, Position
std::deque<FbData> fbs;
std::deque<BossShot> fpsd;
std::deque<BossBeam> fpbd;
std::vector<PendShot> pendShots; // EntityList.toAdd: Add during an update merges at the next UpdateLists, first Update the frame after
std::vector<PendBeam> pendBeams;
void clearFb() { fbs.clear(); fpsd.clear(); fpbd.clear(); pendShots.clear(); pendBeams.clear(); }

static void fbPerp(float *px, float *py) { // Vector2.Perpendicular() = (Y, -X), then SafeNormalize
	float vx = *py, vy = -*px; *px = vx; *py = vy;
	float l = sqrtf(vx * vx + vy * vy);
	if (l > 0) { *px /= l; *py /= l; }
}
static void fbApproachV(float *x, float *y, float tx, float ty, float m) { // Calc.Approach(Vector2, Vector2, maxMove)
	float dx = tx - *x, dy = ty - *y;
	if (m == 0.0f || (dx == 0.0f && dy == 0.0f)) return;
	float l = sqrtf(dx * dx + dy * dy);
	if (l < m) { *x = tx; *y = ty; return; }
	*x += dx / l * m; *y += dy / l * m;
}
static void fbRotate(float *x, float *y, float a) { // Vector2.Rotate: (x*cos - y*sin, x*sin + y*cos)
	float c = cosf(a), s = sinf(a);
	float nx = *x * c - *y * s, ny = *x * s + *y * c;
	*x = nx; *y = ny;
}

static void fbNode(const Ent &e, int k, float *nx, float *ny) { // nodes[0] = Position (the ctor), then the map nodes
	if (k <= 0) { *nx = (float)e.d.x; *ny = (float)e.d.y; }
	else { *nx = (float)(int16_t)e.d.tiles[(k - 1) * 2]; *ny = (float)(int16_t)e.d.tiles[(k - 1) * 2 + 1]; }
}
static int fbNodeTotal(const Ent &e) { return 1 + (int)e.d.tiles.size() / 2; }

static bool fbInCam(const Ent &e, float margin) {
	return e.fx >= camX - margin && e.fx <= camX + VIEW_W + margin && e.fy >= camY - margin && e.fy <= camY + VIEW_H + margin;
}

static Ent fbNewEnt(int type) {
	Ent q; q.type = type; q.d.type = type; q.d.x = q.d.y = q.d.w = q.d.h = q.d.nx = q.d.ny = q.d.flags = 0;
	q.x = q.y = q.w = q.h = 0; q.roomIdx = curRoom; q.entIdx = 0;
	return q;
}

// ------------------------------------------------------------------ trigger helpers (FinalBoss.Awake snapshots, x-ascending)

static void fbTriggerFalling(int i) { // TriggerFallingBlocks(boss.X): start the fall of every boss falling block left of the boss
	Ent &e = ents[i];
	std::vector<size_t> list;
	for (size_t j = 0; j < ents.size(); j++)
		if (ents[j].type == E_BOSSFALLINGBLOCK && !ents[j].removed) list.push_back(j);
	std::stable_sort(list.begin(), list.end(), [](size_t a, size_t b) { return ents[a].x < ents[b].x; });
	int n = 0;
	for (size_t j : list) {
		Ent &fb2 = ents[j];
		if (fb2.x >= (int)floorf(e.fx)) break;
		fb2.triggered = true; fb2.len = 0.4f * (float)n; n++; // Triggered + FallDelay (StartShaking is presentation)
	}
}
static void fbTriggerMoving(int i) { // TriggerMovingBlocks(nodeIndex) / DestroyMovingBlocks(nodeIndex - 1)
	Ent &e = ents[i]; int nidx = e.counter;
	if (nidx > 0) {
		float d = 0;
		for (Ent &m : ents) {
			if (m.removed || m.type != E_BOSSMOVINGBLOCK || m.d.flags != nidx - 1) continue;
			if (d <= 0) { m.removed = true; m.visible = false; m.collidable = false; } // Destroy(0): Finish immediately
			else { m.aux = 1; m.len = d; }                                             // Destroy(delay): StartShaking + Alarm -> Finish
			d += 0.05f;
		}
	}
	float sd = 0;
	for (Ent &m : ents) {
		if (m.removed || m.type != E_BOSSMOVINGBLOCK || m.d.flags != nidx) continue;
		m.flag = true; m.pct = sd; m.aux = 0; m.co.pc = 0; m.co.wait = 0; // StartMoving(0.15 * k): Add(new Coroutine(MoveSequence()))
		sd += 0.15f;
	}
}

// ------------------------------------------------------------------ spawn plumbing (UpdateLists-merge ordering)

// FinalBoss.Center = Position + (0, -6) (Circle(14, 0, -6)); Sprite.Position is the avoidPos + floatSine bob (spr.px/py)
static void fbShotOrigin(const Ent &b2, float *x, float *y) { // ShotOrigin = Center + Sprite.Position + (6 * Sprite.Scale.X, 2)
	const FbData &f3 = fbs[b2.aux];
	*x = b2.fx + f3.spr.px + 6.0f * (float)f3.facing; *y = b2.fy - 6.0f + f3.spr.py + 2.0f;
}
static void fbBeamOrigin(const Ent &b2, float *x, float *y) { // BeamOrigin = Center + Sprite.Position + (0, -14)
	const FbData &f3 = fbs[b2.aux];
	*x = b2.fx + f3.spr.px; *y = b2.fy - 6.0f + f3.spr.py - 14.0f;
}
static void fbShoot(int i, float angleOffset) { // FinalBoss.Shoot: a shot aimed at (player.Center - boss.Center).SafeNormalize(100)
	Ent &b2 = ents[i];
	fbs[b2.aux].spr.play("attack1Recoil", true); // FinalBoss.Shoot: Sprite.Play("attack1Recoil", restart)
	if (player.dead) return;                     // Tracker.GetEntity<Player>() == null
	// EntityList.Add during the boss's update merges next BeforeUpdate; a shot spawned while Moving is Removed in its Added (net none)
	if (b2.flag) return;
	PendShot s; s.boss = i;
	fbShotOrigin(b2, &s.ox, &s.oy);
	s.tx = (float)player.x; s.ty = (float)player.y - 5.5f; s.bcx = b2.fx; s.bcy = b2.fy - 6.0f; s.ang = angleOffset;
	pendShots.push_back(s);
}
static void fbShootAt(int i, float ax, float ay) { // FinalBoss.ShootAt(at): speed = (at - Center).SafeNormalize(100)
	Ent &b2 = ents[i];
	fbs[b2.aux].spr.play("attack1Recoil", true); // ShootAt: sprite recoil too
	if (b2.flag) return;
	PendShot s; s.boss = i;
	fbShotOrigin(b2, &s.ox, &s.oy);
	s.tx = ax; s.ty = ay; s.bcx = b2.fx; s.bcy = b2.fy - 6.0f; s.ang = 0;
	pendShots.push_back(s);
}
static void fbBeamQueue(int i) { // FinalBoss.Beam: Add(new FinalBossBeam().Init(boss, player)) at the 0.1s mark
	Ent &b2 = ents[i];
	if (player.dead) return;                            // Tracker.GetEntity<Player>() == null
	PendBeam s; s.boss = i;
	fbBeamOrigin(b2, &s.ox, &s.oy);
	s.tx = (float)player.x; s.ty = (float)player.y - 5.5f; s.bx = b2.fx; s.by = b2.fy;
	pendBeams.push_back(s);
}
void fbSpawnPending() { // called right after updateEntities(false) (no ents.push_back while another Ent & is live)
	for (size_t k = 0; k < pendShots.size(); k++) {
		const PendShot &s = pendShots[k];
		if (ents[s.boss].removed || ents[s.boss].flag) continue; // Added(): RemoveSelf when boss.Moving
		float vx = s.tx - s.bcx, vy = s.ty - s.bcy, vv = vx * vx + vy * vy;
		if (vv > 0) { float l = sqrtf(vv); vx = vx / l * 100.0f; vy = vy / l * 100.0f; } else { vx = vy = 0; } // SafeNormalize(100)
		if (s.ang != 0) fbRotate(&vx, &vy, s.ang);                                                            // speed.Rotate(angleOffset)
		float px = vy, py = -vx;
		fbPerp(&px, &py);                                                                                     // speed.Perpendicular().SafeNormalize()
		Ent q = fbNewEnt(E_BOSSSHOT);
		q.fx = s.bcx; q.fy = s.bcy; q.x = (int)floorf(s.bcx); q.y = (int)floorf(s.bcy); // Init: anchor = Position = boss.Center
		q.at = 0.1f; q.timer = 0.15f; q.pct = 0; q.len = 0;
		q.startX = s.boss;
		q.aux = (int)fpsd.size();
		ents.push_back(q);
		fpsd.push_back({vx, vy, px, py, false});
		fpsd.back().ax = s.bcx; fpsd.back().ay = s.bcy;
		fpsd.back().spr.create("badeline_projectile"); // SpriteBank start "charge" auto-loop
	}
	pendShots.clear();
	for (size_t k = 0; k < pendBeams.size(); k++) {
		const PendBeam &s = pendBeams[k];
		if (ents[s.boss].removed || ents[s.boss].flag) continue; // Added(): RemoveSelf when boss.Moving
		// Init: angle = Angle(BeamOrigin->target), offset 100px to one side via ClosestPointOnLine
		float a = atan2f(s.ty - s.oy, s.tx - s.ox);
		int num = ((float)player.y <= s.by + 16.0f) ? 1 : -1; // target.Y <= boss.Y + 16 (Position, not Center)
		if ((float)player.x >= s.bx) num = -num;              // target.X >= boss.X
		float dirx = cosf(a), diry = sinf(a);
		float along = (s.tx - s.ox) * dirx + (s.ty - s.oy) * diry;
		along = fmaxf(0.0f, fminf(2000.0f, along));            // Calc.ClosestPointOnLine clamps to the 2000px segment
		float cxl = s.ox + dirx * along, cyl = s.oy + diry * along;
		float px = s.ty - s.oy, py = -(s.tx - s.ox); // (target - origin).Perpendicular().SafeNormalize(100) * num
		fbPerp(&px, &py); px *= 100.0f; py *= 100.0f;
		float vx = cxl + px * (float)num, vy = cyl + py * (float)num;
		float angle = atan2f(vy - s.oy, vx - s.ox);
		Ent q = fbNewEnt(E_BOSSBEAM);
		q.fx = s.ox; q.fy = s.oy; q.x = (int)floorf(s.ox); q.y = (int)floorf(s.oy);
		q.len = 1.4f; q.timer2 = 0.9f; q.timer = 0.12f; q.pct = 0; q.up = false; q.startX = s.boss;
		q.aux = (int)fpbd.size();
		ents.push_back(q);
		fpbd.push_back({angle});
		fpbd.back().spr.create("badeline_beam");          // bank start "charge" (looping tiles)
		fpbd.back().spr2.create("badeline_beam_start");   // start anim "shoot"; only drawn while the shot plays
	}
	pendBeams.clear();
}

void fbShotUpdate(int i) { // FinalBossShot.Update
	Ent &e = ents[i]; BossShot &s = fpsd[e.aux]; Player &p = player;
	s.spr.update(DT);
	// base.Update(): the PlayerCollider (Hitbox(4, 4, -2, -2)) tests the previous Update's Position, then the SineWave(1.4) ticks
	if (!s.dead && !p.dead && s.px2 - 2.0f < (float)p.right() && s.px2 + 2.0f > (float)p.left() && s.py2 - 2.0f < (float)p.bottom() && s.py2 + 2.0f > (float)p.top()) {
		if (e.timer > 0) { s.dead = true; e.removed = true; e.visible = false; return; } // OnPlayer: cantKillTimer > 0 -> Destroy
		p.die("badeline");
	}
	s.sine = fmodf(s.sine + 6.2831855f * 1.4f * DT, 25.132742f);
	if (e.at > 0) { // AppearTime 0.1: Position = anchor = boss.ShotOrigin
		fbShotOrigin(ents[e.startX], &s.ax, &s.ay);
		s.px2 = s.ax; s.py2 = s.ay; e.fx = s.px2; e.fy = s.py2;
		e.at -= DT; return;
	}
	if (e.timer > 0) e.timer -= DT;         // CantKillTime 0.15
	s.ax += s.vx * DT; s.ay += s.vy * DT;   // anchor += speed * dt
	float sine = sinf(s.sine);
	s.px2 = s.ax + s.px * s.mult * sine * 3.0f; // Position = anchor + perp * sineMult * Sine * 3
	s.py2 = s.ay + s.py * s.mult * sine * 3.0f;
	e.fx = s.px2; e.fy = s.py2;
	s.mult = approach(s.mult, 1.0f, 2.0f * DT); // sineMult = Approach(sineMult, 1, 2 dt)
	bool inCam = s.px2 >= (float)(int)camX - 8 && s.py2 >= (float)(int)camY - 8 && s.px2 < (float)(int)camX + VIEW_W + 8 && s.py2 < (float)(int)camY + VIEW_H + 8; // Level.IsInCamera(Position, 8)
	if (inCam) s.inCam = true;
	else if (s.inCam) { s.dead = true; e.removed = true; e.visible = false; return; } // left the camera after having entered: Destroy
}

void fbBeamUpdate(int i) { // FinalBossBeam.Update
	Ent &e = ents[i]; BossBeam &b2 = fpbd[e.aux]; Player &p = player;
	b2.spr.update(DT); b2.spr2.update(DT);
	b2.spr.rot = b2.spr2.rot = b2.angle;    // Render(): Rotation = angle
	fbBeamOrigin(ents[e.startX], &e.fx, &e.fy); // boss.BeamOrigin is read live (the boss keeps floating while the beam exists)
	e.pct = fminf(1.0f, e.pct + 2.0f * DT); // BeamAlpha = Approach(BeamAlpha, 1, 2 dt) (presentation)
	if (e.len > 0) {                        // ChargeTime 1.4
		if (!p.dead) {
			float pcx = (float)(p.left() + p.right()) * 0.5f, pcy = (float)(p.top() + p.bottom()) * 0.5f; // player.Center
			e.timer2 -= DT; e.len -= DT;    // FollowTime 0.9 / ChargeTime 1.4
			if (e.timer2 > 0 && (pcx != e.fx || pcy != e.fy)) { // follow: the line's closest point to the player approaches the player at 200 px/s
				float dirx = cosf(b2.angle), diry = sinf(b2.angle);
				float along = (pcx - e.fx) * dirx + (pcy - e.fy) * diry;
				along = fmaxf(0.0f, fminf(2000.0f, along)); // ClosestPointOnLine clamps to the 2000px segment
				float cxl = e.fx + dirx * along, cyl = e.fy + diry * along;
				fbApproachV(&cxl, &cyl, pcx, pcy, 200.0f * DT); // Calc.Approach(closest point, player.Center, 200 dt)
				b2.angle = atan2f(cyl - e.fy, cxl - e.fx);
			} else if (b2.spr.currentId == "charge") b2.spr.play("lock"); // follow ran out: the beam locks on
			if (e.len <= 0) e.up = true; // chargeTimer <= 0: shake / dissipate particles (presentation)
		}
	} else if (e.timer > 0) {               // ActiveTime 0.12: the beam kills
		e.timer -= DT;
		if (b2.spr.currentId != "shoot") { b2.spr.play("shoot"); b2.spr2.play("shoot", true); } // the fire anim + start burst
		if (e.timer > 0 && !p.dead) {
			// PlayerCollideCheck: Scene.CollideFirst<Player>(line) at +/- CollideCheckSep (2) and on the line, from 12 to 2000 px along the beam
			float dirx = cosf(b2.angle), diry = sinf(b2.angle);
			float pcx = (float)(p.left() + p.right()) * 0.5f, pcy = (float)(p.top() + p.bottom()) * 0.5f;
			float hw = (float)(p.right() - p.left()) * 0.5f, hh = (float)(p.bottom() - p.top()) * 0.5f;
			float along = (pcx - e.fx) * dirx + (pcy - e.fy) * diry;
			float cd = (pcx - e.fx) * -diry + (pcy - e.fy) * dirx; // signed distance across the beam
			float rc = hw * fabsf(diry) + hh * fabsf(dirx);        // the player box's half extent across the beam
			float ra = hw * fabsf(dirx) + hh * fabsf(diry);        // ... and along it
			if (along + ra >= 12.0f && along - ra <= 2000.0f && fabsf(cd) <= 2.0f + rc) p.die("badeline");
		}
	}
	if (b2.spr.finished && b2.spr.onFinishId == "shoot") { e.removed = true; e.visible = false; } // beamSprite.OnLastFrame("shoot"): Destroy
}

// ------------------------------------------------------------------ FinalBossMovingBlock

static int fbmbBox(const Ent &e) { return (e.w / 8) * (e.h / 8); }
static int fbmbNodeTotal(const Ent &e) { return 1 + ((int)e.d.tiles.size() - fbmbBox(e)) / 2; }
static void fbmbNode(const Ent &e, int k, float *nx, float *ny) { // nodes[0] = Position (NodesWithPosition), then the map nodes
	if (k <= 0) { *nx = (float)e.d.x; *ny = (float)e.d.y; }
	else { int off2 = fbmbBox(e) + (k - 1) * 2; *nx = (float)(int16_t)e.d.tiles[off2]; *ny = (float)(int16_t)e.d.tiles[off2 + 1]; }
}
static void fbmbMoveH(int i, float amt, float lift) {
	Ent &e = ents[i]; e.liftX = lift; e.remX += amt;
	int n = roundEven(e.remX);
	if (n) { e.remX -= n; solidMoveHExact(i, n); }
}
static void fbmbMoveV(int i, float amt, float lift) {
	Ent &e = ents[i]; e.liftY = lift; e.remY += amt;
	int n = roundEven(e.remY);
	if (n) { e.remY -= n; solidMoveVExact(i, n); }
}
static void fbmbMoveTo(int i, float tx3, float ty3, float lx, float ly) { // Platform.MoveTo(position, liftSpeed)
	fbmbMoveH(i, tx3 - (ents[i].x + ents[i].remX), lx);
	fbmbMoveV(i, ty3 - (ents[i].y + ents[i].remY), ly);
}

void fbMovingUpdate(int i) { // FinalBossMovingBlock.StartMoving -> MoveSequence Coroutine
	Ent &e = ents[i];
	if (e.aux) { // Destroy(delay) alarm: Finish() -> RemoveSelf once the shake ends
		e.len -= DT;
		if (e.len <= 0) { e.removed = true; e.visible = false; e.collidable = false; }
		return; // the move Coroutine is Removed on Destroy
	}
	if (e.co.pc == 99) return;
	float tx, ty2, t2, eased2, vx, vy, lx, ly;
	Player &p = player;
	CO_BEGIN(e.co)
	for (;;) {
		WAIT(e.co, 1, 0.4f + e.pct); // StartShaking(0.2 + startDelay) + the 0.2s highlight fade (already highlighted)
		e.pct = 0;                   // startDelay consumed
		e.counter = (e.counter + 1) % fbmbNodeTotal(e);
		e.startX = (int)e.x; e.startY = (int)e.y; // 'from' (Platform.MoveTo's Tweens drive MoveTo directly per frame)
		e.pct = 0;
		for (;;) {
			YIELD(e.co, 2);
			e.pct += DT;                             // Tween.Update: TimeLeft -= dt first, so the first frame already moves by dt / duration
			fbmbNode(e, e.counter, &tx, &ty2);
			float fx3 = (float)e.startX, fy3 = (float)e.startY;
			t2 = fminf(e.pct / 0.8f, 1.0f);
			eased2 = easeCubeIn(t2);
			vx = fx3 + (tx - fx3) * eased2;
			vy = fy3 + (ty2 - fy3) * eased2;
			lx = (vx - (e.x + e.remX)) / DT;         // MoveTo's LiftSpeed
			ly = (vy - (e.y + e.remY)) / DT;
			fbmbMoveTo(i, vx, vy, lx, ly);
			if (e.pct >= 0.8f) break;                // OnComplete impact/stop particles: presentation (Tween.OnComplete)
		}
		e.pct = 0;
		(void)p;
	}
	e.co.pc = 99; return;
	case 99:; // idle until StartMoving
	CO_END(e.co)
}

// ------------------------------------------------------------------ FinalBoss attacks (attackCoroutine = pattern coroutines)

static Coro fbSpawnBeamAfterCharge(int i); // FinalBoss.Beam(): 'attack2Begin' 0.1s, Add(beam), 'attack2Lock' 0.5s, fire sfx
static Coro fbSpawnBeamAfterCharge(int i) {
	fbs[ents[i].aux].spr.play("attack2Begin", true); // FinalBoss.Beam: Sprite.Play("attack2Begin", restart)
	co_await waitSeconds(0.1f);
	fbBeamQueue(i);
	co_await waitSeconds(0.9f);
	fbs[ents[i].aux].spr.play("attack2Lock", true);  // (attack2Lock, restart): the lock-on anim while the fire builds
	co_await waitSeconds(0.5f);
	fbs[ents[i].aux].spr.play("attack2Recoil");      // after the laser fires
}

static Coro fbAttackAB(int i) { // Attack01Sequence (pattern 0/1); StartShootCharge is sprite/audio
	fbs[ents[i].aux].spr.play("attack1Begin"); // StartShootCharge on the first charge
	for (;;) {
		co_await waitSeconds(0.5f);
		fbShoot(i, 0.0f);
		co_await waitSeconds(1.0f);
		fbs[ents[i].aux].spr.play("attack1Begin"); // StartShootCharge of the next cycle
		co_await waitSeconds(0.45f); // charge anim 0.15 + 0.3
	}
}
static void fbCharge(int i) { fbs[ents[i].aux].spr.play("attack1Begin"); } // StartShootCharge (the chargeSfx is audio)
static Coro fbAttackRoutine(int i, int pat) {
	switch (pat) {
	case 0: case 1:
		co_await sub(fbAttackAB(i));
		break;
	case 2: // Attack02Sequence
		for (;;) {
			co_await waitSeconds(0.5f);
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(0.4f);
			fbCharge(i);
			co_await waitSeconds(0.3f);
			fbShoot(i, 0.0f);
			co_await waitSeconds(0.5f);
			co_await waitSeconds(0.3f);
		}
	case 3: { // Attack03Sequence
		fbCharge(i);
		co_await waitSeconds(0.1f);
		for (;;) {
			for (int ii = 0; ii < 5; ii++) {
				if (!player.dead) {
					float ax = (float)(player.left() + player.right()) * 0.5f, ay = (float)(player.top() + player.bottom()) * 0.5f;
					for (int j = 0; j < 2; j++) { fbShootAt(i, ax, ay); co_await waitSeconds(0.15f); }
				}
				if (ii < 4) { fbCharge(i); co_await waitSeconds(0.5f); }
			}
			co_await waitSeconds(2.0f);
			fbCharge(i);
			co_await waitSeconds(0.7f);
		}
	}
	case 4: { // Attack04Sequence
		fbCharge(i);
		co_await waitSeconds(0.1f);
		for (;;) {
			for (int ii = 0; ii < 5; ii++) {
				if (!player.dead) {
					float ax = (float)(player.left() + player.right()) * 0.5f, ay = (float)(player.top() + player.bottom()) * 0.5f;
					for (int j = 0; j < 2; j++) { fbShootAt(i, ax, ay); co_await waitSeconds(0.15f); }
				}
				if (ii < 4) { fbCharge(i); co_await waitSeconds(0.5f); }
			}
			co_await waitSeconds(1.5f);
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(1.5f);
			fbCharge(i);
		}
	}
	case 5: // Attack05Sequence
		co_await waitSeconds(0.2f);
		for (;;) {
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(0.6f);
			fbCharge(i);
			co_await waitSeconds(0.3f);
			for (int ii = 0; ii < 3; ii++) {
				if (!player.dead) {
					float ax = (float)(player.left() + player.right()) * 0.5f, ay = (float)(player.top() + player.bottom()) * 0.5f;
					for (int j = 0; j < 2; j++) { fbShootAt(i, ax, ay); co_await waitSeconds(0.15f); }
				}
				if (ii < 2) { fbCharge(i); co_await waitSeconds(0.5f); }
			}
			co_await waitSeconds(0.8f);
		}
	case 6: // Attack06Sequence
		for (;;) {
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(0.7f);
		}
	case 7: // Attack07Sequence
		for (;;) {
			fbShoot(i, 0.0f);
			co_await waitSeconds(0.8f);
			fbCharge(i);
			co_await waitSeconds(0.8f);
		}
	case 8: // Attack08Sequence
		for (;;) {
			co_await waitSeconds(0.1f);
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(0.8f);
		}
	case 9: // Attack09Sequence
		fbCharge(i);
		for (;;) {
			co_await waitSeconds(0.5f);
			fbShoot(i, 0.0f);
			co_await waitSeconds(0.15f);
			fbCharge(i);
			fbShoot(i, 0.0f);
			co_await waitSeconds(0.4f);
			fbCharge(i);
			co_await waitSeconds(0.1f);
		}
	case 10: break; // Attack10Sequence: instant end (the coroutine stays finished)
	case 11: { // Attack11Sequence
		if (ents[i].counter == 0) { fbCharge(i); co_await waitSeconds(0.6f); }
		for (;;) {
			fbShoot(i, 0.0f);
			co_await waitSeconds(1.9f);
			fbCharge(i);
			co_await waitSeconds(0.6f);
		}
	}
	case 13: // Attack13Sequence: Attack01 forever from node 1 on, silence at node 0
		if (ents[i].counter != 0) co_await sub(fbAttackAB(i));
		break;
	case 14: // Attack14Sequence
		for (;;) {
			co_await waitSeconds(0.2f);
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(0.3f);
		}
	case 15: // Attack15Sequence
		for (;;) {
			co_await waitSeconds(0.2f);
			co_await sub(fbSpawnBeamAfterCharge(i));
			co_await waitSeconds(1.2f);
		}
	case 12: break; // Attack12 does not exist in the switch: null attack
	default: break;
	}
}
static void fbAttackStart(int i) { // StartAttacking: attackCoroutine.Replace(<pattern>)
	Ent &e = ents[i];
	int cs2 = e.co3;
	if (cs2 < 0 || !coros[cs2].active) cs2 = coroAlloc();
	e.co3 = cs2;
	coros[cs2].replace(fbAttackRoutine(i, e.d.flags & 0xF));
}

// ------------------------------------------------------------------ FinalBoss move sequence + OnPlayer
 // tentacles.cpp

static void fbSequence(int i) { // FinalBoss OnPlayer -> Add(new Coroutine(MoveSequence(player, lastHit)))
	Ent &e = ents[i]; FbData &f3 = fbs[e.aux]; Player &p = player;
	const bool hasP = !f3.viaNull; // OnPlayer(null) (the startHit Alarm) passes no player
	float tx, ty2;
	CO_BEGIN(e.co)
		f3.gl1T = 0.f; f3.gl1Last = f3.lastHit; // MoveSequence: Tween.Create(Oneshot, null, 0.3) driving Glitch.Value
		if (hasP && !p.dead) p.startAttract(e.fx, e.fy - 2.0f); // StartAttract(base.Center + UnitY * 4): Center = Position + (0, -6)
		e.at = 0.15f;
		while (hasP && !p.dead && !p.atAttract()) { e.at -= DT; YIELD(e.co, 1); }
		if (e.at > 0) WAIT(e.co, 2, e.at);
		tentaclesRetreatAll(); // foreach (ReflectionTentacles) Retreat()
		if (hasP) { celesteFreeze(0.1f); timeRate = f3.lastHit ? 0.5f : 0.75f; } // Engine.TimeRate 0.5 / 0.75
		{ // PushPlayer: away from the NEW node
			fbNode(e, e.counter, &tx, &ty2);
			int dir = (int)sgn(e.fx - tx);
			if (dir == 0) dir = -1;
			if (hasP && !p.dead) p.finalBossPushLaunch(dir);
		}
		WAIT(e.co, 3, 0.05f);
		WAIT(e.co, 4, 0.05f); // (the P_Burst ring)
		f3.restoreFrom = timeRate; f3.restoreT = 0.35f; // Tween(0.35 / TimeRateB, UseRawDeltaTime): TimeRate lerps back to 1
		WAIT(e.co, 5, 0.2f);
		{ // the relocation Tween: Position -> nodes[nodeIndex], Ease.SineInOut, Duration = Distance / 600
			e.startX = (int)e.fx; e.startY = (int)e.fy;
			e.pct = 0;
			for (;;) {
				YIELD(e.co, 6);
				e.pct += DT; // Tween.Update: TimeLeft -= dt before the first OnUpdate
				fbNode(e, e.counter, &tx, &ty2);
				float fx3 = (float)e.startX, fy3 = (float)e.startY;
				float dur = sqrtf((tx - fx3) * (tx - fx3) + (ty2 - fy3) * (ty2 - fy3)) / 600.0f;
				float tt = dur > 0.0f ? fminf(e.pct / dur, 1.0f) : 1.0f;
				float eased3 = easeSineInOut(tt);
				e.fx = fx3 + (tx - fx3) * eased3;
				e.fy = fy3 + (ty2 - fy3) * eased3;
				if (eased3 >= 0.1f && eased3 <= 0.9f && sceneOnInterval(0.02f)) trailAddSprite(f3.spr, e.fx, e.fy, (float)f3.facing * (1.f + f3.scaleWiggler.Value * 0.2f), 1.f + f3.scaleWiggler.Value * 0.2f, 0xAC3232FFu, 0 + 1, 0.5f); // OnUpdate: TrailManager.Add(this, Player.NormalHairColor, 0.5) (the dash particles are emitted elsewhere)
				if (e.pct >= dur) break; // OnComplete: recover, face the player
			}
		}
		e.flag = false; e.collidable = true;
		f3.spr.play("recoverHit"); // Tween.OnComplete: recover, face the player
		if (!p.dead) { int fc = (int)sgn((float)p.x - e.fx); if (fc == 0) fc = -1; f3.facing = fc; }
		fbAttackStart(i);
		f3.sine = 0; // floatSine.Reset()
		e.co.pc = 99; return;
	case 99:; // idle: the sequence starts on a hit
	CO_END(e.co)
}

void fbOnPlayer(int i, bool viaPlayer) { // FinalBoss.OnPlayer
	Ent &e = ents[i]; FbData &f3 = fbs[e.aux];
	if (f3.normal) { // Sprite == null -> CreateBossSprite: the NormalSprite (+ hair) is swapped for the boss sprite where it floated
		f3.normal = false; f3.spr.px = f3.nspr.px; f3.spr.py = f3.nspr.py; f3.facing = -1;
	}
	f3.spr.play("getHit");                    // Sprite.Play("getHit")
	e.collidable = false;
	f3.avx = f3.avy = 0;                      // avoidPos = Zero
	e.counter++;                              // nodeIndex++
	for (Ent &s : ents) if (s.type == E_BOSSSHOT || s.type == E_BOSSBEAM) { s.removed = true; s.visible = false; } // shots/beams Destroy
	fbTriggerFalling(i);
	fbTriggerMoving(i);
	if (e.co3 >= 0) coros[e.co3].cancel(); // attackCoroutine.Active = false
	e.flag = true; // Moving
	e.at = 0; e.pct = 0;
	f3.lastHit = e.counter == fbNodeTotal(e) - 1;
	f3.viaNull = !viaPlayer;
	if (f3.lastHit && map.rooms[e.roomIdx].name == "boss-19") { // boss-19: spinners burst 0.25s after the final hit
		f3.b19 = true; f3.b19Timer = 0.25f;
	}
	e.co.pc = 0; e.co.wait = 0;
}

void fbUpdate(int i) { // FinalBoss.Update + Alarms
	Ent &e = ents[i]; FbData &f3 = fbs[e.aux]; Player &p = player;
	if (f3.inactive) return; // Active = false
	if (e.timer2 > 0) { // the startHit Alarm(0.5s) -> OnPlayer(null)
		e.timer2 -= DT;
		if (e.timer2 <= 0) { e.timer2 = 0; fbOnPlayer(i, false); }
	}
	if (f3.b19) { // Alarm(0.25): boss-19 spikes burst
		f3.b19Timer -= DT;
		if (f3.b19Timer <= 0) {
			f3.b19 = false;
			for (Ent &s : ents) if (s.type == E_SPINNER && !s.removed) { s.removed = true; s.visible = false; s.collidable = false; }
		}
	}
	if (f3.gl1T >= 0) { f3.gl1T += DT; float gp = fminf(f3.gl1T / 0.3f, 1.f); glitchValue = f3.gl1Last ? 0.6f * gp : 0.5f * (1.f - gp); if (gp >= 1.f) f3.gl1T = -1; }
	if (f3.restoreT > 0) { // the TimeRate restore tween (raw dt)
		f3.restoreT -= RAW_DT;
		float tt = 1.0f - f3.restoreT / 0.35f;
		if (f3.lastHit) glitchValue = 0.6f * (1.f - fmaxf(0.f, fminf(1.f, tt))); // tween3 (lastHit): Glitch.Value = 0.6 * (1 - t.Eased)
		timeRate = f3.restoreFrom + (1.0f - f3.restoreFrom) * fmaxf(0.0f, fminf(1.0f, tt));
		if (f3.restoreT <= 0) timeRate = 1.0f;
	}
	// base.Update(): the Components in Add order - attackCoroutine, floatSine, the Sprite - run before the entity body below
	if (e.co3 >= 0) coros[e.co3].update();                         // the attack Coroutine component
	f3.sine = fmodf(f3.sine + 6.2831855f * 0.6f * DT, 25.132742f); // SineWave(0.6): Counter wraps at 8 PI
	Sprite &sp = f3.normal ? f3.nspr : f3.spr;                     // Sprite ?? NormalSprite
	sp.update(DT);
	if (f3.scaleWiggler.Active) f3.scaleWiggler.update();
	if (!f3.sitting) {
		if (!e.flag && !p.dead) { // facing toward the player
			if (f3.facing == -1 && (float)p.x > e.fx + 20.0f) { f3.facing = 1; f3.scaleWiggler.start(); }
			else if (f3.facing == 1 && (float)p.x < e.fx - 20.0f) { f3.facing = -1; f3.scaleWiggler.start(); }
		}
		if (!e.up && !p.dead && (p.spdX != 0 || p.spdY != 0)) { // playerHasMoved: start attacking + raise the node-0 moving blocks
			e.up = true;
			if ((e.d.flags & 0xF) != 0) fbAttackStart(i);
			fbTriggerMoving(i);
		}
		if (!e.flag) { // Sprite.Position = avoidPos + (floatSine.Value * 3, floatSine.ValueOverTwo * 4)
			sp.px = f3.avx + sinf(f3.sine) * 3.0f;
			sp.py = f3.avy + sinf(f3.sine * 0.5f) * 4.0f;
		} else {
			fbApproachV(&sp.px, &sp.py, 0, 0, 12.0f * DT); // Calc.Approach(Sprite.Position, Zero, 12 dt)
		}
		{ // Circle radius 6: CollideFirst<DashBlock>()?.Break(Center, -UnitY)
			for (Ent &d : ents)
				if (d.type == E_DASHBLOCK && !d.removed && d.collidable && rectCircle((float)d.l(), (float)d.t(), (float)d.r(), (float)d.b(), e.fx, e.fy - 6.0f, 6.0f)) { breakDashBlock(d); break; }
		}
		{ // !level.IsInBounds(Position, 24): Active = Visible = Collidable = false
			const Room &r = map.rooms[e.roomIdx];
			if (!(e.fx >= (float)r.left() - 24 && e.fy >= (float)r.top() - 24 && e.fx < (float)r.right() + 24 && e.fy < (float)r.bottom() + 24)) {
				e.visible = false; e.collidable = false; f3.inactive = true;
				return;
			}
		}
		float tgx = 0, tgy = 0; // avoidPos target: pushed away from the player within 88px of its Center
		if (!e.flag && !p.dead) {
			float cx2 = e.fx, cy2 = e.fy - 6.0f, dx = cx2 - (float)(p.left() + p.right()) * 0.5f, dy = cy2 - (float)(p.top() + p.bottom()) * 0.5f;
			float dist = sqrtf(dx * dx + dy * dy);
			float v = dist <= 32.0f ? 12.0f : dist >= 88.0f ? 0.0f : 12.0f * (1.0f - (dist - 32.0f) / 56.0f); // Calc.ClampedMap(dist, 32, 88, 12, 0)
			if (v > 0.0f && dist > 0.0f) { tgx = dx / dist * v; tgy = dy / dist * v; }
		}
		fbApproachV(&f3.avx, &f3.avy, tgx, tgy, 40.0f * DT); // avoidPos = Calc.Approach(avoidPos, target, 40 dt)
	}
	if (e.co.pc != 99) fbSequence(i);      // the MoveSequence Coroutine component (added by OnPlayer, last in the list)
}

// ------------------------------------------------------------------ CS06_BossIntro (EventTrigger "ch6_boss_intro" in boss-00)
// Presentation gaps: BadelineAutoAnimator hair. The Sitting pose and the float use the NormalSprite (PlayerSprite Badeline, bank "badeline") without its PlayerHair.
static int bi6Boss = -1; static float bi6TargetX = 0, bi6EndY = 0;
static Coro bi6Float() { // BadelineFloat
	csSideStart(csZoomTo(170.f, 110.f, 2.f, 1.f)); // Add(new Coroutine(Level.ZoomTo(new Vector2(170, 110), 2, 1)))
	if (bi6Boss < 0) co_return;
	Audio::Play("event:/char/badeline/boss_prefight_getup", ents[(size_t)bi6Boss].fx, ents[(size_t)bi6Boss].fy); // Audio.Play(.., boss.Position)
	{ Ent &b = ents[(size_t)bi6Boss]; FbData &f3 = fbs[b.aux]; f3.sitting = false; f3.nspr.play("fallSlow"); f3.facing = -1; }
	float fromY = ents[(size_t)bi6Boss].fy;
	for (float p = 0.0f; p < 1.0f; p += DT * 4.0f) {
		ents[(size_t)bi6Boss].fy = fromY + (bi6EndY - fromY) * cubeInOut(p);
		co_await waitFrame();
	}
}
static Coro bi6StepForward() { co_await sub(csPlayerWalkToExact(player.x + 8)); } // PlayerStepForward
std::vector<std::function<Coro()>> bi6Events() { std::vector<std::function<Coro()>> v; v.push_back(bi6Float); v.push_back(bi6StepForward); return v; }
static Coro csBossIntro() {
	csPlayerFreeze(); // player.StateMachine.State = 11 (Locked)
	co_await sub(csWaitPlayerGround());
	while (player.dead) co_await waitFrame();
	player.facing = 1;
	{ const Room &r = map.rooms[ents[(size_t)bi6Boss].roomIdx];
	  csSideStart(csCamTo(((float)player.x + ents[(size_t)bi6Boss].fx) / 2.0f - 160.0f, (float)(r.bottom() - 180), 1.0f)); }
	co_await waitSeconds(0.5f);
	if (!player.dead) co_await sub(csPlayerWalkToExact((int)(bi6TargetX - 8.0f)));
	player.facing = 1;
	co_await sub(csSay("CH6_BOSS_START", bi6Events()));
	co_await sub(csZoomBack(0.5f)); // yield return level.ZoomBack(0.5f)
}
static void bi6OnEnd(bool skipped) { // CS06_BossIntro.OnEnd
	if (skipped && !player.dead) {
		player.x = (int)bi6TargetX;
		const Room &r = map.rooms[ents[(size_t)bi6Boss].roomIdx];
		while (!player.onGroundAt(player.x, player.y) && player.y < r.bottom()) player.y++;
	}
	csPlayerRelease();
	csCamRelease();
	if (bi6Boss >= 0) {
		Ent &b = ents[(size_t)bi6Boss]; FbData &f3 = fbs[b.aux];
		b.fy = bi6EndY; // boss.Position = bossEndPosition
		f3.facing = -1; f3.nspr.play("laugh"); f3.sitting = false;
	}
	sessFlags.insert("boss_intro");
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerFinalBossHooks() {
	csAddEvent("ch6_boss_intro", [](Ent &t) {
	if (csHasFlag("boss_intro") || csRunning) return;
	int bi = -1; // level.Entities.FindFirst<FinalBoss>()
	for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_FINALBOSS && !ents[k].removed) { bi = (int)k; break; }
	if (bi < 0) return;
	bi6Boss = bi; bi6TargetX = (float)(t.x + (t.d.w >> 1)); bi6EndY = ents[(size_t)bi].fy - 16.0f; // bossEndPosition = boss.Position + (0, -16)
	csStart("CS06_BossIntro", csBossIntro(), bi6OnEnd);
	});
}

void fbHairAfterUpdate() { // Level.Update: the boss's normalHair (PlayerHair.AfterUpdate) while it still has its NormalSprite and is Active
	for (Ent &e : ents) if (e.type == E_FINALBOSS && !e.removed) {
		FbData &f3 = fbs[(size_t)e.aux];
		if (f3.normal && !f3.inactive) f3.nhair.after(f3.nspr, e.fx + f3.nspr.px, e.fy + f3.nspr.py, f3.nspr.scy); // Sprite.RenderPosition
	}
}
