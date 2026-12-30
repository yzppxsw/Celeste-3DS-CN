// Objects from Chapters 2-7: spinners, clouds, clutter, barriers, kill boxes, exit blocks, dream blocks,
// boosters, feathers, bumpers and star jump blocks. Included by game.cpp after the Player definition.
#include "game_internal.h"

std::deque<Sprite> entSprs; // one Sprite per DashSwitch / LockBlock, indexed by Ent::cy
       bool playerRidingJumpThru(const Ent &j) { // Player.IsRiding(JumpThru)
	const Player &p = player;
	if (p.dead || p.state == StClimb || p.state == StDreamDash || p.spdY < 0) return false;
	return overlap(p.left(), p.top() + 1, p.right(), p.bottom() + 1, j.l(), j.t(), j.r(), j.b()) &&
	       !overlap(p.left(), p.top(), p.right(), p.bottom(), j.l(), j.t(), j.r(), j.b());
}

// JumpThru.MoveVExact (clouds)
void jumpThruMoveVExact(int i, int move) {
	Ent &j = ents[i];
	Player &p = player;
	if (j.collidable && !p.dead && move) {
		bool riding = playerRidingJumpThru(j);
		if (move < 0) {
			if (riding) { j.collidable = false; p.moveVExact(move, false); p.liftSet(j.liftX, j.liftY); j.collidable = true; }
			else if (overlap(p.left(), p.top(), p.right(), p.bottom(), j.l(), j.t() + move, j.r(), j.b() + move) &&
			         !overlap(p.left(), p.top(), p.right(), p.bottom(), j.l(), j.t(), j.r(), j.b())) {
				j.collidable = false; p.moveVExact(j.t() + move - p.bottom(), false); p.liftSet(j.liftX, j.liftY); j.collidable = true;
			}
		} else if (riding) { j.collidable = false; p.moveVExact(move, false); p.liftSet(j.liftX, j.liftY); j.collidable = true; }
	}
	j.y += move;
	moveStatic(i, 0, move);
}

 // entities/render_pickups.cpp
static void updateCloud(int i) {
	Ent &e = ents[i];
	bool fragile = e.d.flags & 1;
	if (e.timer > 0) { // respawnTimer
		e.timer -= DT;
		if (e.timer <= 0) { e.flag = true; e.y = e.startY; e.remY = 0; e.speed = 0; e.collidable = true; if (fragile) Audio::Play("event:/game/04_cliffside/cloud_pink_reappear", (float)e.x, (float)e.y); }
		return;
	}
	if (e.flag) { // waiting
		if (playerRidingJumpThru(e) && player.spdY >= 0) { e.speed = 180; e.flag = false; game_log("cloud"); Audio::Play(fragile ? "event:/game/04_cliffside/cloud_pink_boost" : "event:/game/04_cliffside/cloud_blue_boost", (float)e.x, (float)e.y); }
		return;
	}
	if (e.counter == 1) { // returning
		e.speed = approach(e.speed, 180, 600 * DT);
		float ey = e.y + e.remY, ty = approach(ey, (float)e.startY, e.speed * DT);
		e.liftY = (ty - ey) / DT; e.remY += ty - ey;
		int n = roundEven(e.remY); if (n) { e.remY -= n; jumpThruMoveVExact(i, n); }
		if (ents[i].y + ents[i].remY == ents[i].startY) { ents[i].counter = 0; ents[i].flag = true; ents[i].speed = 0; }
		return;
	}
	if (fragile && e.collidable && !playerRidingJumpThru(e)) e.collidable = false;
	if (e.y >= e.startY) e.speed -= 1200 * DT;
	else {
		e.speed += 1200 * DT;
		if (e.speed >= -100) {
			if (playerRidingJumpThru(e) && player.spdY >= 0) player.spdY = -200;
			if (fragile) { e.collidable = false; e.timer = 2.5f; }
			else e.counter = 1;
		}
	}
	if (e.speed < 0 && sceneOnInterval(0.02f)) pEmitNDir(PS_BG, fragile ? PT_Cloud_P_FragileCloud : PT_Cloud_P_Cloud, 1, (float)e.x + (float)e.w / 2.f, (float)e.y + 2.f, (float)e.w / 2.f, 1.f, PC_PI / 2.f); // ParticlesBG.Emit(particleType, 1, Position + (0, 2), (Width / 2, 1), PI / 2)
	float lift = e.speed < 0 ? -220 : e.speed;
	e.liftY = lift; e.remY += e.speed * DT; // MoveV(speed * dt, liftSpeed)
	int n = roundEven(e.remY);
	if (n) { e.remY -= n; jumpThruMoveVExact(i, n); }
}

static void updateSinking(int i) { // SinkingPlatform (depth 1: updates before the player)
	Ent &e = ents[i];
	bool rider = playerRidingJumpThru(e);
	if (rider) {
		if (e.pct <= 0 && (float)e.y + e.remY <= (float)e.startY) Audio::Play("event:/game/03_resort/platform_vert_start", (float)e.x, (float)e.y); // riseTimer <= 0 and at the start height
		e.pct = 0.1f; // riseTimer
		e.speed = approach(e.speed, player.ducking ? 60.0f : 30.0f, 400 * DT);
	} else if (e.pct > 0) {
		e.pct -= DT;
		e.speed = approach(e.speed, 45.0f, 600 * DT);
	} else e.speed = approach(e.speed, -50.0f, 400 * DT);
	SoundSource &sDown = Audio::EntSource(i * 8, (float)e.x, (float)e.y), &sUp = Audio::EntSource(i * 8 + 1, (float)e.x, (float)e.y);
	if (e.speed > 0) {
		if (!sDown.Playing) sDown.Play("event:/game/03_resort/platform_vert_down_loop", "ducking", player.ducking ? 1.f : 0.f); // the ducking parameter is read when the loop starts
		if (sUp.Playing) sUp.Stop();
		float amt = e.speed * DT;
		e.liftY = amt / DT; e.remY += amt;
		int n = roundEven(e.remY); if (n) { e.remY -= n; jumpThruMoveVExact(i, n); }
	} else if (e.speed < 0 && e.y + e.remY > e.startY) {
		if (!sUp.Playing) sUp.Play("event:/game/03_resort/platform_vert_up_loop");
		if (sDown.Playing) sDown.Stop();
		float ey = e.y + e.remY, ty = approach(ey, (float)e.startY, -e.speed * DT);
		e.liftY = (ty - ey) / DT; e.remY += ty - ey;
		int n = roundEven(e.remY); if (n) { e.remY -= n; jumpThruMoveVExact(i, n); }
		if (ents[i].y + ents[i].remY <= ents[i].startY) { sUp.Stop(); Audio::Play("event:/game/03_resort/platform_vert_end", (float)ents[i].x, (float)ents[i].y); }
	}
}

static void jumpThruMoveHExact(int i, int move) { // JumpThru.MoveHExact: riders are carried
	Ent &j = ents[i];
	if (j.collidable && !player.dead && move && playerRidingJumpThru(j)) player.moveHExact(move, false);
	ents[i].x += move;
	moveStatic(i, move, 0);
}
void platMoveToX(int i, float tx) { // Platform.MoveToX -> MoveH
	Ent &e = ents[i];
	float amt = tx - (e.x + e.remX);
	e.liftX = amt / DT; e.remX += amt;
	int n = roundEven(e.remX); if (n) { e.remX -= n; jumpThruMoveHExact(i, n); }
}
void platMoveToY(int i, float ty) {
	Ent &e = ents[i];
	float amt = ty - (e.y + e.remY);
	e.liftY = amt / DT; e.remY += amt;
	int n = roundEven(e.remY); if (n) { e.remY -= n; jumpThruMoveVExact(i, n); }
}
static void updateMovingPlatform(int i) { // MovingPlatform: a 2s yoyo SineInOut tween between the start and the node, sinking 3px under the player
	Ent &e = ents[i];
	tweens[e.tw].update(); // the Tween component (added in the ctor): moves the platform; YoyoLooping restarts it on completion
	if (getenv("PLATDBG")) fprintf(stderr, "P %d %d,%d rem=%.4f add=%.4f\n", frameCounter + 59, ents[i].x, ents[i].y, ents[i].remY, ents[i].cx);
	Ent &f = ents[i];
	if (f.triggered) { f.triggered = false; f.pct = 0.4f; } // OnStaticMoverTrigger: sinkTimer
	if (playerRidingJumpThru(f)) { f.pct = 0.2f; f.cx = approach(f.cx, 3.0f, 50 * DT); }
	else if (f.pct > 0) { f.pct -= DT; f.cx = approach(f.cx, 3.0f, 50 * DT); }
	else f.cx = approach(f.cx, 0.0f, 20 * DT);
}

static void updateRotateSpinner(Ent &e) {
	if (e.d.flags & 1) { e.pct -= DT / 1.8f; e.pct += 1; } else e.pct += DT / 1.8f;
	e.pct = fmodf(e.pct, 1);
	float a = lerpf(4.712389f, -(float)M_PI / 2, e.pct);
	e.fx = e.cx + cosf(a) * e.len; e.fy = e.cy + sinf(a) * e.len;
}
static const float trackPause[3] = {0.3f, 0.2f, 0.6f}, trackMove[3] = {0.9f, 0.4f, 0.3f};
float sineInOut(float t) { return (0.0f - (float)cos((float)M_PI * t)) / 2.0f + 0.5f; }
 // spinners.cpp
static void updateTrackSpinner(Ent &e) {
	int sp = e.d.flags & 3;
	if (!e.active) return; // Moving
	if (e.pause > 0) { e.pause -= DT; return; }
	e.pct = approach(e.pct, e.up ? 1.0f : 0.0f, DT / trackMove[sp]);
	float t = sineInOut(e.pct);
	e.fx = e.d.x + (e.d.nx - e.d.x) * t; e.fy = e.d.y + (e.d.ny - e.d.y) * t;
	if ((e.up && e.pct == 1) || (!e.up && e.pct == 0)) { e.up = !e.up; e.pause = trackPause[sp]; dustTrackEnd(e); }
}

 // TouchSwitch.TurnOn sounds + OnActivate burst (defined after allSwitchesOn)
bool allSwitchesOn() { // Switch.Check: every touch switch in the room is activated
	bool any = false;
	for (const Ent &e : ents) if (e.type == E_TOUCHSWITCH) { any = true; if (!e.flag) return false; }
	return any;
}
void touchSwitchSfx(Ent &e) {
	Audio::Play("event:/game/general/touchswitch_any", (float)e.x, (float)e.y);
	e.timer2 = 4.f; // OnActivate: icon.Rate = 4
	for (int i = 0; i < 32; i++) { float num = prFloat() * 6.2831855f; pEmitDir(PS_MID, PT_TouchSwitch_P_FireWhite, (float)e.x + cosf(num) * 6.f, (float)e.y + sinf(num) * 6.f, num); }
	if (allSwitchesOn()) { Audio::Play("event:/game/general/touchswitch_last_oneshot"); Audio::Play("event:/game/general/touchswitch_last_cutoff"); } // Switch.Activate() true
}
float cubeOut(float t) { float u = 1 - t; return 1 - u * u * u; }
static void updateSwitchGate(int i) { // components: the Coroutine (Awake), then the Tween (added by the sequence)
	Ent &g = ents[i];
	if (g.co3 >= 0) coros[g.co3].update();
	if (g.tw >= 0) tweens[g.tw].update();
	if (getenv("GATEDBG") && g.tw >= 0 && tweens[g.tw].active) fprintf(stderr, "gate f%d x=%d y=%d\n", frameCounter + 59, ents[i].x, ents[i].y);
}
static Coro gateSequence(int i) { // SwitchGate.Sequence(node)
	float sx = (float)ents[i].x, sy = (float)ents[i].y; // Vector2 start = Position (Awake)
	if (getenv("GATEDBG")) fprintf(stderr, "seq f%d i=%d A-start\n", frameCounter + 59, i);
	while (!allSwitchesOn()) co_await waitFrame();
	game_log("switch gate");
	if (getenv("GATEDBG")) fprintf(stderr, "seq f%d i=%d B-switches-on\n", frameCounter + 59, i);
	// if (persistent) SetLevelFlag; openSfx.Play; StartShaking(0.5f) -- session flag + audio/visual (M3)
	co_await waitSeconds(0.1f);
	if (getenv("GATEDBG")) fprintf(stderr, "seq f%d i=%d C-icon-begin\n", frameCounter + 59, i);
	Audio::Play("event:/game/general/touchswitch_gate_open", (float)ents[i].x, (float)ents[i].y); // openSfx.Play
	ents[i].timer = 0; // icon.Rate
	while (ents[i].timer < 1.0f) { ents[i].timer += DT * 2; co_await waitFrame(); }
	co_await waitSeconds(0.1f);
	if (getenv("GATEDBG")) fprintf(stderr, "seq f%d i=%d D-gate-open\n", frameCounter + 59, i);
	{ // tween = Tween.Create(Oneshot, CubeOut, 2f, start: true); OnUpdate: MoveTo(Lerp(start, node, Eased)); Add(tween)
		int tw = tweenAlloc();
		Tween &t = tweens[tw];
		t.init(TW_ONESHOT, easeCubeOut, 2.0f, true);
		auto particleAt = std::make_shared<int>(0);
		t.onUpdate = [i, sx, sy, particleAt](Tween &tt) {
			solidMoveTo(i, sx + (ents[i].d.nx - sx) * tt.eased, sy + (ents[i].d.ny - sy) * tt.eased);
			if (sceneOnInterval(0.1f)) { // the tween update: P_Behind on a checkerboard of 8 px cells
				*particleAt = (*particleAt + 1) % 2;
				const Ent &g = ents[i]; float px = (float)g.x + g.remX, py = (float)g.y + g.remY;
				for (int a = 0; (float)a < g.w / 8.f; a++) for (int b = 0; (float)b < g.h / 8.f; b++)
					if ((a + b) % 2 == *particleAt) pEmit(PS_BG, PT_SwitchGate_P_Behind, px + (float)(a * 8) + prRange(2.f, 6.f), py + (float)(b * 8) + prRange(2.f, 6.f));
			}
		};
		t.add(i);
		ents[i].tw = tw;
		if (getenv("GATEDBG")) fprintf(stderr, "seq f%d i=%d E-tween tw=%d\n", frameCounter + 59, i, tw);
	}
	co_await waitSeconds(1.8f);
	if (getenv("GATEDBG")) fprintf(stderr, "seq f%d i=%d F-done\n", frameCounter + 59, i);
	{ // the dust where the gate stops against a wall (Collidable = false while probing)
		Ent &g = ents[i]; bool wasCol = g.collidable; g.collidable = false;
		float L = (float)g.x + g.remX, T = (float)g.y + g.remY, R = L + (float)g.w, B = T + (float)g.h;
		bool toL = g.d.nx <= sx, toR = g.d.nx >= sx, toU = g.d.ny <= sy, toD = g.d.ny >= sy;
		auto probe = [&](float px, float py, float qx, float qy) { return solidPoint((int)floorf(px), (int)floorf(py)) && !solidPoint((int)floorf(qx), (int)floorf(qy)); };
		if (toL) for (int n = 0; (float)n < g.h / 8.f; n++) { float px = L - 1.f, py = T + 4.f + (float)(n * 8); if (probe(px, py, px + 1.f, py)) { pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px, py + 2.f, PC_PI); pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px, py - 2.f, PC_PI); } }
		if (toR) for (int n = 0; (float)n < g.h / 8.f; n++) { float px = R + 1.f, py = T + 4.f + (float)(n * 8); if (probe(px, py, px - 2.f, py)) { pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px, py + 2.f, 0.f); pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px, py - 2.f, 0.f); } }
		if (toU) for (int n = 0; (float)n < g.w / 8.f; n++) { float px = L + 4.f + (float)(n * 8), py = T - 1.f; if (probe(px, py, px, py + 1.f)) { pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px + 2.f, py, -PC_PI / 2.f); pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px - 2.f, py, -PC_PI / 2.f); } }
		if (toD) for (int n = 0; (float)n < g.w / 8.f; n++) { float px = L + 4.f + (float)(n * 8), py = B + 1.f; if (probe(px, py, px, py - 2.f)) { pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px + 2.f, py, PC_PI / 2.f); pEmitDir(PS_FG, PT_SwitchGate_P_Dust, px - 2.f, py, PC_PI / 2.f); } }
		g.collidable = wasCol;
	}
	Audio::Play("event:/game/general/touchswitch_gate_finish", (float)ents[i].x, (float)ents[i].y);
	while (ents[i].timer > 0.f) { ents[i].timer -= DT * 4.f; co_await waitFrame(); } // icon.Rate drains
	ents[i].timer = 0.f;
	{ // the burst from the icon, unless the gate's centre sits inside a solid
		Ent &g = ents[i]; bool wasCol = g.collidable; g.collidable = false;
		if (!solidPoint((int)floorf((float)g.x + g.remX + g.w * 0.5f), (int)floorf((float)g.y + g.remY + g.h * 0.5f)))
			for (int n = 0; n < 32; n++) { float a = prFloat() * 6.2831855f; pEmitDir(PS_FG, PT_TouchSwitch_P_Fire, (float)g.x + g.remX + g.w * 0.5f + cosf(a) * 4.f, (float)g.y + g.remY + g.h * 0.5f + sinf(a) * 4.f, a); }
		g.collidable = wasCol;
	}
}

static void keySpriteUpdate(float &timer, int &frame, float rate) { // Sprite.Update of the 14-frame "idle" loop (0.1s per frame)
	timer += DT * rate;
	if (fabsf(timer) >= 0.1f) { frame++; timer -= 0.1f; if (frame >= 14) frame = 0; }
}
void updateHeldKeys() {
	for (HeldKey &k : heldKeys) {
		if (k.used && !k.turning && !k.tw1 && !k.tw2) continue;
		keySpriteUpdate(k.sTimer, k.sFrame, k.rate); // the sprite component is updated before the tween components
		if (k.wigC > 0.f) { k.wigS += (float)M_PI * 2.f * 4.f * DT; k.wigC -= DT / 0.4f; if (k.wigC < 0.f) k.wigC = 0.f; } // Wiggler.Create(0.4, 4)
		if (k.tw1) {
			k.tw1Left -= DT;
			k.rate = 1 + cubeOut(1 - fmaxf(0, k.tw1Left) / 1.0f) * 2;
			if (k.tw1Left <= 0) k.tw1 = false;
		}
		if (k.tw2) { k.tw2Left -= DT; if (k.tw2Left <= 0) k.tw2 = false; }
		if (k.turning) { // UseRoutine: SimpleCurve(position, target, mid + (0, -48)) over 1 s CubeOut, then Rotation = CubeIn * 90 deg over 0.3 s
			if (k.tw1 || k.tw1Left > 0.f) { float t = cubeOut(1 - fmaxf(0, k.tw1Left) / 1.0f), u = 1 - t, cx2 = (k.toX + k.fromX) / 2.f, cy2 = (k.toY + k.fromY) / 2.f - 48.f; k.px = u * u * k.fromX + 2 * u * t * cx2 + t * t * k.toX; k.py = u * u * k.fromY + 2 * u * t * cy2 + t * t * k.toY; }
			else { k.px = k.toX; k.py = k.toY; }
			if (!k.tw1 && k.sFrame == 4) k.entering = true;
			if (k.tw2) { float q = 1 - fmaxf(0, k.tw2Left) / 0.3f; k.rot = q * q * q * ((float)M_PI / 2.f); } else if (k.entering && k.tw2Left <= 0.f && k.tw2Left != 0.f) k.rot = (float)M_PI / 2.f;
		}
		if (getenv("KEYDBG")) fprintf(stderr, "K %d %d %.6f t1=%d t2=%d turn=%d\n", frameCounter + 59, k.sFrame, k.rate, k.tw1, k.tw2, k.turning);
	}
}
// Grid.Collide(from, to): Bresenham walk over the solid tile grid (cell coordinates relative to the grid origin)
static bool gridLineHit(float fx, float fy, float tx, float ty) {
	fx = fx / 8.0f - map.TX; fy = fy / 8.0f - map.TY; tx = tx / 8.0f - map.TX; ty = ty / 8.0f - map.TY;
	bool steep = fabsf(ty - fy) > fabsf(tx - fx);
	if (steep) { std::swap(fx, fy); std::swap(tx, ty); }
	if (fx > tx) { std::swap(fx, tx); std::swap(fy, ty); }
	float acc = 0, slope = fabsf(ty - fy) / (tx - fx);
	int dir = fy < ty ? 1 : -1, cy = (int)fy, xEnd = (int)tx;
	for (int cx = (int)fx; cx <= xEnd; cx++) {
		int gx = (steep ? cy : cx) + map.TX, gy = (steep ? cx : cy) + map.TY;
		if (solidTile(gx, gy)) { if (getenv("LOSDBG")) fprintf(stderr, "  cell %d,%d\n", gx, gy); return true; }
		acc += slope;
		if (acc >= 0.5f) { cy += dir; acc -= 1.0f; }
	}
	return false;
}
static bool segmentHitsRect(float x0, float y0, float x1, float y1, float l, float t, float r, float b) {
	float t0 = 0, t1 = 1, dx = x1 - x0, dy = y1 - y0;
	float p[4] = {-dx, dx, -dy, dy}, q[4] = {x0 - l, r - x0, y0 - t, b - y0};
	for (int k = 0; k < 4; k++) {
		if (p[k] == 0) { if (q[k] < 0) return false; }
		else { float u = q[k] / p[k]; if (p[k] < 0) { if (u > t1) return false; if (u > t0) t0 = u; } else { if (u < t0) return false; if (u < t1) t1 = u; } }
	}
	return true;
}
bool lineClear(float x0, float y0, float x1, float y1) { // !Scene.CollideCheck<Solid>(from, to)
	if (gridLineHit(x0, y0, x1, y1)) { if (getenv("LOSDBG")) fprintf(stderr, "LOS f%d tile-blocked %.1f,%.1f -> %.1f,%.1f\n", frameCounter + 59, x0, y0, x1, y1); return false; }
	for (const Ent &e : ents)
		if (!e.removed && e.collidable && e.isSolid() && segmentHitsRect(x0, y0, x1, y1, (float)e.l(), (float)e.t(), (float)e.r(), (float)e.b())) { if (getenv("LOSDBG")) fprintf(stderr, "LOS f%d ent-blocked type %d at %d,%d %dx%d\n", frameCounter + 59, e.type, e.x, e.y, e.w, e.h); return false; }
	return true;
}
// LockBlock: UnlockRoutine (A) and the key's UseRoutine (B), each a coroutine that first runs the frame after it was added
static void lockRoutineA(int i) {
	Ent &e = ents[i];
	CO_BEGIN(e.co)
	e.flag = true;
	WAIT(e.co, 1, 1.2f);
	if (ents[i].d.flags & 4) { int pr = sessAudio.Music.Progress() + 1; sessAudio.Music.SetProgress(pr); Audio::SetMusicParam("progress", (float)pr); } // stepMusicProgress: Session.Audio.Music.Progress++, Apply()
	goneEnts.push_back({e.roomIdx, e.entIdx});
	heldKeys[e.aux].used = true; // Key.RegisterUsed
	for (size_t q = 0; q < berries.size(); q++) if (berries[q].kind == 2 && berries[q].seedIdx == e.aux) { berries.erase(berries.begin() + (long)q); break; } // Leader.LoseFollower
	while (heldKeys[e.aux].turning) YIELD(e.co, 2);
	ents[i].collidable = false;
	game_log("lock block opened");
	entSprs[(size_t)ents[i].cy].play("open");
	WAIT(e.co, 3, (ents[i].d.flags & 3) == 3 ? 0.48f : 0.6f); // sprite.PlayRoutine("open")
	levelShake(0.3f);
	entSprs[(size_t)ents[i].cy].play("burst");
	WAIT(e.co, 4, (ents[i].d.flags & 3) == 3 ? 0.66f : 0.54f); // sprite.PlayRoutine("burst"), then RemoveSelf
	ents[i].counter = 2;
	CO_END(e.co)
}
static void lockRoutineB(int i) {
	Ent &e = ents[i];
	CO_BEGIN(e.co2)
	{ HeldKey &hk = heldKeys[e.aux]; for (const FBerry &f : berries) if (f.kind == 2 && f.seedIdx == e.aux) { hk.px = f.x; hk.py = f.y; } hk.fromX = hk.px; hk.fromY = hk.py; hk.toX = (float)e.x + 16.f; hk.toY = (float)e.y + 16.f + 2.f; hk.wigC = 1.f; hk.wigS = 0.f; } // UseRoutine(Center + (0, 2)): the key stops following, wiggler.Start
	heldKeys[e.aux].turning = true; heldKeys[e.aux].tw1 = true; heldKeys[e.aux].tw1Left = 1.0f;
	YIELD(e.co2, 1);
	while (heldKeys[e.aux].tw1) YIELD(e.co2, 2);
	YIELD(e.co2, 3);
	while (heldKeys[e.aux].sFrame != 4) YIELD(e.co2, 4);
	WAIT(e.co2, 5, 0.3f);
	heldKeys[e.aux].tw2 = true; heldKeys[e.aux].tw2Left = 0.3f;
	YIELD(e.co2, 6);
	while (heldKeys[e.aux].tw2) YIELD(e.co2, 7);
	YIELD(e.co2, 8);
	WAIT(e.co2, 9, 0.2f);
	heldKeys[e.aux].turning = false;
	CO_END(e.co2)
}
static void updateLockBlock(int i) {
	Ent &e = ents[i];
	const Player &p = player;
	if (e.counter == 0) {
		if (p.dead || !rectCircle((float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), e.x + 16.0f, e.y + 16.0f, 60.0f)) return;
		for (size_t k = 0; k < heldKeys.size(); k++) {
			if (heldKeys[k].started || heldKeys[k].used) continue;
			e.collidable = false;
			float hy = p.ducking ? p.y - 4.0f : p.y - 6.5f; // Player.Center with the collider swapped to the hurtbox (PlayerColliders run inside Player.Update)
			bool clear = lineClear((float)p.x, hy, e.x + 16.0f, e.y + 16.0f);
			e.collidable = true;
			if (clear) { e.counter = 1; e.aux = (int)k; heldKeys[k].started = true; game_log("lock block: key inserted"); { int sp = e.d.flags & 3; std::string uh = entString(e.d); const char *ev = !uh.empty() ? sfxEventByHandle(uh.c_str()) : sp == 1 ? "event:/game/05_mirror_temple/key_unlock_light" : sp == 2 ? "event:/game/05_mirror_temple/key_unlock_dark" : "event:/game/03_resort/key_unlock"; if (*ev) Audio::Play(ev, (float)e.x + 16.f, (float)e.y + 16.f); } /* UnlockRoutine: SoundEmitter(unlockSfxName): the unlock_sfx handle of the placement (the Farewell moon doors), else the Resort / Temple event */ lockRoutineA(i); /* the coroutine added by OnPlayer already runs this frame */ }
			break;
		}
	} else if (e.counter == 1) {
		bool runB = e.flag;
		lockRoutineA(i);
		if (runB) lockRoutineB(i);
	}
}
// TalkComponent.Update; returns true when OnTalk fires (cooldown e.timer2, disableDelay e.len, Enabled e.active)
bool talkUpdate(Ent &e, float ex, float ey, int bx, int by, int bw, int bh, bool mustFace, float dax, float day, int hover) { // dax/day: TalkComponent.DrawAt, hover: talkui.cpp
	const Player &p = player;
	int rl = (int)(ex + bx), rt = (int)(ey + by);
	bool over = e.len < 0.05f && !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), rl, rt, rl + bw, rt + bh) &&
	            p.onGroundAt(p.x, p.y) && p.bottom() < ey + (by + bh) + 4 && p.state == StNormal &&
	            (!mustFace || fabsf((float)p.x - ex) <= 16 || p.facing == sgn(ex - (float)p.x)) && (talkOwner < 0 || talkOwner == e.entIdx);
	TalkUi &ui = talkUiReg(e.entIdx, ex, ey, dax, day, hover, e.active); // the UI exists from the first update
	if (over) ui.hoverTimer += DT; else if (talkUiDisplay(ui)) ui.hoverTimer = 0;
	if (talkOwner == e.entIdx && !over) talkOwner = -1; else if (over) talkOwner = e.entIdx;
	bool fire = false;
	if (over && e.timer2 <= 0 && p.state == StNormal && input.talkPressed() && e.active) { e.timer2 = 0.1f; fire = true; }
	if (over && p.state == StNormal) e.timer2 -= DT;
	if (!e.active) e.len += DT; else e.len = 0;
	talkUiSetHighlighted(ui, over && ui.hoverTimer > 0.1f);
	return fire;
}
bool clutterDoorLocked(int color) { // ClutterDoor.IsLocked: open once the door flag is set, locked again after its colour is cleared
	if (!hasFlag("oshiro_clutter_door_open")) return true;
	return hasFlag(color == 0 ? "oshiro_clutter_cleared_0" : color == 1 ? "oshiro_clutter_cleared_1" : "oshiro_clutter_cleared_2");
}
// NPC03_Oshiro_Cluttter (section 0): paces 20px left and back while the player has not talked to it; TalkComponent(-24,-8,48,8)
// Pace(): every nested enumerator costs the frame it starts and the frame it ends
static void clutterPace(int i) {
	Ent &e = ents[i];
		CO_BEGIN(e.co)
		for (;;) { // counter = leg (0: left, 1: back home)
			YIELD(e.co, 1);   // Pace pushes PaceLeft/PaceRight
			YIELD(e.co, 2);   // which pushes MoveTo
			ents[i].speed = 0;
			while (ents[i].fx != (ents[i].counter == 0 ? ents[i].cx - 20 : ents[i].cx)) {
				ents[i].speed = approach(ents[i].speed, 80.0f, 160 * DT);
				ents[i].fx = approach(ents[i].fx, ents[i].counter == 0 ? ents[i].cx - 20 : ents[i].cx, ents[i].speed * DT);
				YIELD(e.co, 3);
			}
			YIELD(e.co, 4);   // MoveTo ended
			YIELD(e.co, 5);   // PaceLeft/Right ended
			while (ents[i].pct < 2.266f) YIELD(e.co, 6);
			ents[i].pct = 0; ents[i].counter ^= 1;
		}
		CO_END(e.co)
}
static void updateClutterNpc(int i) {
	Ent &e = ents[i];
	if (getenv("CLDBG") && frameCounter + 59 >= 4425 && frameCounter + 59 <= 4434) fprintf(stderr, "C %d fx=%.3f pct=%.3f p.x=%d y=%d fac=%d st=%d og=%d tp=%d owner=%d\n", frameCounter + 59, e.fx, e.pct, player.x, player.y, player.facing, player.state, player.onGroundAt(player.x, player.y), input.talkPressed(), talkOwner);
	int sections = e.aux; // sectionsComplete
	if (sections == 3 && !e.triggered && !player.dead && player.x < e.fx + 32 && player.y <= e.fy) { // the ending talks to the player by itself
		e.triggered = true; csNpc = CS_CLUTTER3; csPending = 1; game_log("oshiro clutter ending");
	}
	if (e.up && talkUpdate(e, e.fx, e.fy, -24, -8, 48, 8, true)) { // e.up = Talker present
		e.flag = true; // talked: the pace routine is removed
		char fl[40]; snprintf(fl, sizeof fl, "oshiro_clutter_%d", sections);
		if (!hasFlag(fl)) { csNpc = CS_CLUTTER0 + sections; csPending = 1; game_log("talk: oshiro clutter %d", sections); }
		else { // optional chat: Level.StartCutscene(EndTalkRoutine)
			snprintf(fl, sizeof fl, "oshiro_clutter_optional_%d", sections); sessFlags.insert(fl);
			csNpc = CS_CLUTTERB; e.active = false; game_log("talk: oshiro clutter optional %d", sections);
		}
	}
	if (!e.flag) clutterPace(i);
	ents[i].pct += DT; // paceTimer
}
// ClutterSwitch (colorSwitch): a 32x16 solid that sinks under the player; dashing down into it absorbs that colour's clutter
void clutterSwitchDashed(Ent &e) {
	if (e.flag) return; // pressed
	int color = e.d.flags;
	static const char *cleared[3] = {"oshiro_clutter_cleared_0", "oshiro_clutter_cleared_1", "oshiro_clutter_cleared_2"};
	celesteFreeze(0.2f); // Celeste.Freeze(0.2)
	sessFlags.insert(cleared[color]); sessFlags.erase("oshiro_clutter_door_open");
	e.flag = true; e.startY += 10; e.y += 10; // BePressed
	e.counter = 1; // AbsorbRoutine
	{ static const char *snd[3] = {"linens", "books", "boxes"}; static const float dur[3] = {6.15f, 6.366f, 6.066f}; // AbsorbRoutine: cutsceneSfx.Play + Alarm(duration): clutterswitch_finish
	  if (color >= 0 && color < 3) { char p[80]; snprintf(p, sizeof p, "event:/game/03_resort/clutterswitch_%s", snd[color]); Audio::Play(p, (float)e.x, (float)e.y); Audio::PlayDelayed("event:/game/03_resort/clutterswitch_finish", dur[color], (float)e.x, (float)e.y); } }
	game_log("clutter switch %d", color);
}
static void clutterSwitchRoutine(int i) {
	Ent &e = ents[i];
	CO_BEGIN(e.co)
	player.setState(StDummy);
	clutterAbsorbStart(ents[i].d.flags, (float)ents[i].x + (float)ents[i].w / 2.f, (float)ents[i].y); // ClutterAbsorbEffect + ClutterBlock.Absorb (entities/clutter.cpp)
	for (Ent &b : ents) if (b.type == E_CLUTTER && b.d.flags == ents[i].d.flags) b.collidable = false; // ClutterBlockBase.Deactivate
	WAIT(e.co, 1, 1.5f);
	player.setState(StNormal);
	ents[i].counter = 2; // routine finished
	CO_END(e.co)
}
static void updateClutterSwitch(int i) {
	clutterSwitchTick(); // the rest of AbsorbRoutine: the 25 x 5 extra pieces and CloseCabinets (entities/clutter.cpp)
	if (ents[i].counter == 1) clutterSwitchRoutine(i);
	Ent &e = ents[i];
	if (playerOnTop(e)) {
		if (e.up) Audio::Play("event:/game/03_resort/clutterswitch_squish", (float)e.x, (float)e.y); e.up = false; // !playerWasOnTop (e.up = !playerWasOnTop)
		if (e.speed < 0) e.speed = 0;
		e.speed = approach(e.speed, 70.0f, 200 * DT);
		float ey = e.y + e.remY, ty = approach(ey, (float)(e.startY + (e.flag ? 2 : 4)), e.speed * DT);
		solidMoveV(i, ty - ey);
	} else {
		if (!e.up) Audio::Play("event:/game/03_resort/clutterswitch_return", (float)e.x, (float)e.y); e.up = true;
		if (e.speed > 0) e.speed = 0;
		e.speed = approach(e.speed, -150.0f, 200 * DT);
		float ey = e.y + e.remY, ty = approach(ey, (float)e.startY, -e.speed * DT);
		solidMoveV(i, ty - ey);
	}
}
// AngryOshiro (the Chapter 3 rooftop boss): a state machine whose only gameplay effects are freezes and kills.
// counter = state (0 chase, 1 charge up, 2 attack, 4 waiting), aux = attackIndex, fx = X, cx = cameraXOffset, speed = attackSpeed
bool oshCanTime = true; // AngryOshiro.canControlTimeRate (StopControllingTime: the HeartGem collect)
static float oshTargetAnx = 0.f, oshAnxSpeed = 0.f, oshAtkTimer = 0.f; // AngryOshiro.targetAnxiety / anxietySpeed; the 0.1 s of AttackCoroutine
static void oshiroSetState(Ent &e, int s) {
	if (e.counter == s) return;
	if (e.counter == 2) { oshTargetAnx = 0.f; oshAnxSpeed = 0.5f; } // AttackEnd
	e.counter = s; e.co = Co();
	if (s == 2) { e.speed = 0; oshTargetAnx = 0.3f; oshAnxSpeed = 4.f; oshAtkTimer = 0.f; } // AttackBegin: targetAnxiety = 0.3, anxietySpeed = 4
	if (s == 1) distortAnxiety = 0.3f; // ChargeUpCoroutine: Distort.Anxiety = 0.3
}
static void oshiroCoroutine(int i) {
	static const float waitTimes[5] = {1, 2, 3, 2, 3};
	Ent &e = ents[i];
	if (e.counter == 0) {
		bool normal = mapNames[mapIndex][1] == '-'; // Area.Mode == Normal (A-sides); B/C-sides yield 1f and never advance attackIndex
		CO_BEGIN(e.co)
		WAIT(e.co, 1, normal ? waitTimes[ents[i].aux] : 1.0f);
		if (normal) ents[i].aux = (ents[i].aux + 1) % 5;
		Audio::EntSource(i * 8, ents[i].fx, ents[i].fy).Play("event:/char/oshiro/boss_precharge"); // prechargeSfx
		WAIT(e.co, 2, 0.7f);
		oshiroSetState(ents[i], 1);
		CO_END(e.co)
	} else if (e.counter == 1) {
		CO_BEGIN(e.co)
		celesteFreeze(0.05f); // Celeste.Freeze(0.05)
		Audio::PlayDelayed("event:/char/oshiro/boss_charge", 0.216f, ents[i].fx, ents[i].fy); // Alarm 0.216 s: chargeSfx
		WAIT(e.co, 1, 0.3f);
		oshiroSetState(ents[i], 2);
		CO_END(e.co)
	}
}
// OshiroTrigger.OnEnter: new AngryOshiro(Bounds.Left - 32, Bounds.Top + Height/2, fromCutscene: false). EntityList.UpdateLists adds it at the start of the next frame.
void oshiroSpawn() {
	oshCanTime = true;
	const Room &r = map.rooms[curRoom];
	Ent b; b.type = E_ANGRYOSHIRO; b.d.type = E_ANGRYOSHIRO; b.d.x = b.d.y = 0; b.roomIdx = curRoom; b.entIdx = (int)ents.size();
	if (hasFlag("oshiroEnding") || (!hasFlag("oshiro_resort_roof") && r.name == "roof00")) return; // Added(): RemoveSelf
	b.x = r.left() - 32; b.y = r.top() + r.h / 2;
	b.w = b.h = 0; b.counter = 4; b.aux = 0; b.timer2 = 3; b.cx = -48; b.fx = (float)b.x; b.len = 100;
	float pcy = player.y - (player.ducking ? 3.0f : 5.5f); // Added(): Position.Y = TargetY (the player centre, clamped)
	b.fy = fmaxf((float)(r.top() + 8), fminf(pcy, (float)(r.bottom() - 8)));
	ents.push_back(b);
}
 // entities/render_misc.cpp
static void updateAngryOshiro(int i) {
	Ent &e = ents[i];
	{ // TargetY: the player's centre clamped to the room
		const Player &pl = player;
		float pcy = pl.y - (pl.ducking ? 3.0f : 5.5f), tY = fmaxf((float)(map.rooms[curRoom].top() + 8), fminf(pcy, (float)(map.rooms[curRoom].bottom() - 8)));
		if (!pl.dead) {
			if (e.counter == 0) e.fy = approach(e.fy + 4, tY, e.len * DT) - 4; // ChaseUpdate
			else if (e.counter == 1) e.fy = approach(e.fy + 4, tY, 30 * DT) - 4; // ChargeUpUpdate
		}
	}
	switch (e.counter) {
	case 0: if (!e.triggered && e.cx >= -16.f) { e.triggered = true; Audio::Play("event:/char/oshiro/boss_enter_screen", e.fx, e.fy); } // hasEnteredSfx
		if (e.assistNS && e.cx >= 0.f) { e.assistNS = false; if (!player.dead) Audio::Play("event:/char/oshiro/boss_reform", e.fx, e.fy); } // doRespawnAnim
		e.timer2 = approach(e.timer2, 3.0f, DT * 128); e.cx = approach(e.cx, 20.0f, 80 * DT); e.fx = floorf(camX) + e.cx; break; // Camera.Left uses the floored position
	case 1: e.cx = approach(e.cx, 0.0f, 40 * DT); e.fx = floorf(camX) + e.cx; break;
	case 2:
		e.fx += e.speed * DT; e.speed = approach(e.speed, 500.0f, 2000 * DT);
		if (e.fx >= floorf(camX) + 320 + 48) {
			if (e.flag) { e.removed = true; e.collidable = false; break; } // Leave(): RemoveSelf
			e.fx = floorf(camX) - 48; e.cx = -48; e.timer2 = -48; oshiroSetState(e, 0);
		} else if (sceneOnInterval(0.05f)) oshiroTrail(i); // AttackUpdate: Input.Rumble, if (Scene.OnInterval(0.05f)) TrailManager.Add(this, Color.Red * 0.6f, 0.5f)
		break;
	case 5: // HurtUpdate
		e.fx += 100 * DT; e.fy += 200 * DT;
		if (e.fy - 10 > map.rooms[curRoom].bottom() + 20) {
			if (e.flag) { e.removed = true; e.collidable = false; break; } // Leave(): RemoveSelf
			e.fx = floorf(camX) - 48; e.cx = -48; e.timer2 = -48; e.assistNS = true; oshiroSetState(e, 0);
		}
		break;
	case 4:
		if ((player.spdX != 0 || player.spdY != 0) && player.x > map.rooms[curRoom].left() + 48) oshiroSetState(e, 0);
		break;
	}
	if (e.counter == 0 || e.counter == 1) oshiroCoroutine(i);
	// Update(): the vertical chase of the player and the slow-down while an attack closes in
	Ent &f = ents[i];
	const Player &p = player;
	float pcy = p.y - (p.ducking ? 3.0f : 5.5f), tY = fmaxf((float)(map.rooms[curRoom].top() + 8), fminf(pcy, (float)(map.rooms[curRoom].bottom() - 8)));
	f.len = approach(f.len, 100.0f, 300 * DT); // yApproachSpeed
	if (f.counter == 2) { oshAtkTimer += DT; if (oshAtkTimer >= 0.1f) { oshTargetAnx = 0.f; oshAnxSpeed = 0.5f; } } // AttackCoroutine: yield 0.1; targetAnxiety = 0; anxietySpeed = 0.5
	if (f.counter != 3 && oshCanTime) { // state != 3 && canControlTimeRate
		timeRate = 1;
	if (getenv("OSDBG") && frameCounter + 59 >= 11214 && frameCounter + 59 <= 11245) fprintf(stderr, "O %d st=%d fx=%.3f fy=%.3f spd=%.2f cx=%.3f cam=%.3f\n", frameCounter + 59, f.counter, f.fx, f.fy, f.speed, f.cx, camX);
	if (f.counter == 2 && f.speed > 200 && !p.dead && f.fx + 3 < p.x + 4) {
		auto cmap = [](float v, float lo, float hi, float a, float b) { return fmaxf(0.0f, fminf((v - lo) / (hi - lo), 1.0f)) * (b - a) + a; };
		float t = cmap(fabsf(pcy - (f.fy + 4)), 32, 48, 0, 1);
		float a = cmap((float)p.x - (f.fx + 3), 30, 80, 0.5f, 1);
		timeRate = a + (1 - a) * t;
	}
	distortGameRate = approach(distortGameRate, (timeRate - 0.5f) / 0.5f, DT * 8.f); // Distort.GameRate = Approach(GameRate, Map(TimeRate, 0.5, 1), dt * 8)
	distortAnxiety = approach(distortAnxiety, oshTargetAnx, oshAnxSpeed * DT); // Distort.Anxiety = Approach(Anxiety, targetAnxiety, anxietySpeed * dt)
	} else { distortGameRate = 1.f; distortAnxiety = 0.f; } // Distort.GameRate = 1, Anxiety = 0
	distortAnxietyOriginX = 1.f; distortAnxietyOriginY = 0.5f; // AnxietyOrigin = (1, 0.5) (set in the constructor)
}
// MoveBlock (Solid): counter = state (0 idle, 1 moving, 2 breaking); fx angle, fy targetAngle, cx homeAngle, cy angleSteerSign,
// speed, len targetSpeed, timer crashTimer, timer2 crashResetTimer, pause noSteerTimer; flags dir | canSteer << 2 | fast << 3
static bool mbNoSquish = false;
static void mbMoveHExact(int i, int move) { // MoveBlock.MoveHExact: do not squish the player that is running into the block
	if (mbNoSquish && !player.dead && ((move < 0 && player.x < ents[i].x) || (move > 0 && player.x > ents[i].x)))
		while (move != 0 && player.collideAt(player.x + move, player.y)) move -= sgn((float)move);
	solidMoveHExact(i, move);
}
static void mbMoveVExact(int i, int move) {
	if (mbNoSquish && !player.dead && move < 0 && player.y <= ents[i].y)
		while (move != 0 && player.collideAt(player.x, player.y + move)) move -= sgn((float)move);
	solidMoveVExact(i, move);
}
static bool mbMoveHExactCollide(int i, int moveH) { // Platform.MoveHExactCollideSolids
	Ent &e = ents[i];
	int s = sgn((float)moveH), moved = 0, ox = e.x; bool hit = false;
	while (moveH) {
		if (solidAny(e.l() + s, e.t(), e.r() + s, e.b(), i)) { hit = true; break; }
		moved += s; moveH -= s; e.x += s;
	}
	ents[i].x = ox;
	mbMoveHExact(i, moved);
	return hit;
}
static bool mbMoveVExactCollide(int i, int moveV) {
	Ent &e = ents[i];
	int s = sgn((float)moveV), moved = 0, oy = e.y; bool hit = false;
	while (moveV) {
		if (solidAny(e.l(), e.t() + s, e.r(), e.b() + s, i)) { hit = true; break; }
		if (moveV > 0) {
			for (const Ent &j : ents)
				if (!j.removed && j.collidable && j.isJumpThru() && overlap(e.l(), e.t() + s, e.r(), e.b() + s, j.l(), j.t(), j.r(), j.b()) &&
				    !overlap(e.l(), e.t(), e.r(), e.b(), j.l(), j.t(), j.r(), j.b())) { hit = true; break; }
			if (hit) break;
		}
		moved += s; moveV -= s; e.y += s;
	}
	ents[i].y = oy;
	mbMoveVExact(i, moved);
	return hit;
}
static bool mbMoveHCollide(int i, float amt) { // Platform.MoveHCollideSolids
	Ent &e = ents[i];
	e.liftX = amt / DT; e.remX += amt;
	int n = roundEven(e.remX);
	if (!n) return false;
	e.remX -= n;
	return mbMoveHExactCollide(i, n);
}
static bool mbMoveVCollide(int i, float amt) {
	Ent &e = ents[i];
	e.liftY = amt / DT; e.remY += amt;
	int n = roundEven(e.remY);
	if (!n) return false;
	e.remY -= n;
	return mbMoveVExactCollide(i, n);
}
static bool mbMoveCheck(int i, float sx, float sy) { // MoveBlock.MoveCheck: slide around corners of up to 3px
	if (sx != 0) {
		if (mbMoveHCollide(i, sx)) {
			for (int k = 1; k <= 3; k++)
				for (int sg = 1; sg >= -1; sg -= 2) {
					Ent &e = ents[i];
					if (!solidAny(e.l() + (int)sgn(sx), e.t() + k * sg, e.r() + (int)sgn(sx), e.b() + k * sg, i)) {
						mbMoveVExact(i, k * sg);
						mbMoveHExact(i, (int)sgn(sx));
						return false;
					}
				}
			return true;
		}
		return false;
	}
	if (sy != 0) {
		if (mbMoveVCollide(i, sy)) {
			for (int k = 1; k <= 3; k++)
				for (int sg = 1; sg >= -1; sg -= 2) {
					Ent &e = ents[i];
					if (!solidAny(e.l() + k * sg, e.t() + (int)sgn(sy), e.r() + k * sg, e.b() + (int)sgn(sy), i)) {
						mbMoveHExact(i, k * sg);
						mbMoveVExact(i, (int)sgn(sy));
						return false;
					}
				}
			return true;
		}
		return false;
	}
	return false;
}
static void mbActivateParticles(const Ent &e, int dir, bool canSteer) { // MoveBlock.ActivateParticles
	bool vert = dir == 3 || dir == 2;
	const Player &p = player;
	auto hitsPlayer = [&](int dx, int dy) { return !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x + dx, e.y + dy, e.x + e.w + dx, e.y + e.h + dy); };
	bool a = (!canSteer || !vert) && !hitsPlayer(-1, 0), b = (!canSteer || !vert) && !hitsPlayer(1, 0), c = (!canSteer || vert) && !hitsPlayer(0, -1);
	float cx = (float)e.x + (float)e.w * 0.5f, cy = (float)e.y + (float)e.h * 0.5f;
	if (a) pEmitNDir(PS_BG, PT_MoveBlock_P_Activate, (int)((float)e.h / 2.f), (float)e.x, cy, 0.f, (float)(e.h - 4) * 0.5f, PC_PI);
	if (b) pEmitNDir(PS_BG, PT_MoveBlock_P_Activate, (int)((float)e.h / 2.f), (float)e.x + (float)e.w, cy, 0.f, (float)(e.h - 4) * 0.5f, 0.f);
	if (c) pEmitNDir(PS_BG, PT_MoveBlock_P_Activate, (int)((float)e.w / 2.f), cx, (float)e.y, (float)(e.w - 4) * 0.5f, 0.f, -PC_PI / 2.f);
	pEmitNDir(PS_BG, PT_MoveBlock_P_Activate, (int)((float)e.w / 2.f), cx, (float)e.y + (float)e.h, (float)(e.w - 4) * 0.5f, 0.f, PC_PI / 2.f);
}
static void mbBreakParticles(const Ent &e) { // MoveBlock.BreakParticles
	float cx = (float)e.x + (float)e.w * 0.5f, cy = (float)e.y + (float)e.h * 0.5f;
	for (int i = 0; (float)i < (float)e.w; i += 4) for (int j = 0; (float)j < (float)e.h; j += 4) {
		float vx = (float)e.x + (float)(2 + i), vy = (float)e.y + (float)(2 + j);
		pEmitNDir(PS_MID, PT_MoveBlock_P_Break, 1, vx, vy, 2.f, 2.f, atan2f(vy - cy, vx - cx));
	}
}
static void mbMoveParticles(Ent &e, int dir) { // MoveBlock.MoveParticles
	float px, py, rx, ry, ang, num2;
	float cx = (float)e.x + (float)e.w * 0.5f, cy = (float)e.y + (float)e.h * 0.5f;
	if (dir == 1) { px = (float)e.x + 1.f; py = cy; rx = 0.f; ry = (float)e.h - 4.f; ang = PC_PI; num2 = (float)e.h / 32.f; }
	else if (dir == 0) { px = (float)e.x + (float)e.w; py = cy; rx = 0.f; ry = (float)e.h - 4.f; ang = 0.f; num2 = (float)e.h / 32.f; }
	else if (dir == 3) { px = cx; py = (float)e.y + 1.f; rx = (float)e.w - 4.f; ry = 0.f; ang = -PC_PI / 2.f; num2 = (float)e.w / 32.f; }
	else { px = cx; py = (float)e.y + (float)e.h; rx = (float)e.w - 4.f; ry = 0.f; ang = PC_PI / 2.f; num2 = (float)e.w / 32.f; }
	e.at += num2; int n = (int)e.at; e.at -= (float)n; // particleRemainder
	if (n > 0) pEmitNDir(PS_BG, PT_MoveBlock_P_Move, n, px, py, rx * 0.5f, ry * 0.5f, ang);
}
static void mbScrapeParticles(int i, int dirx, int diry) { // MoveBlock.ScrapeParticles: uses the ZipMover scrape type, Collidable = false while probing
	Ent &e = ents[i]; bool wasCol = e.collidable; e.collidable = false;
	if (dirx != 0) {
		float num = dirx > 0 ? (float)e.r() : (float)e.x - 1.f;
		for (int a = 0; a < e.h; a += 8) { float vy = (float)e.y + 4.f + (float)a; if (solidPoint((int)floorf(num), (int)floorf(vy))) pEmit(PS_FG, PT_ZipMover_P_Scrape, num, vy); }
	} else {
		float num2 = diry > 0 ? (float)e.b() : (float)e.y - 1.f;
		for (int b = 0; b < e.w; b += 8) { float vx = (float)e.x + 4.f + (float)b; if (solidPoint((int)floorf(vx), (int)floorf(num2))) pEmit(PS_FG, PT_ZipMover_P_Scrape, vx, num2); }
	}
	e.collidable = wasCol;
}
// ------------------------------------------------------------------ CrystalDebris (Celeste/CrystalDebris.cs): display-only shards (the physics uses the display RNG)
CDeb cdebs[64]; static int cdebNext = 0; static int cdebSub = -2;
static bool cdMove(CDeb &d, bool horiz, float amt) { // Actor.MoveH / MoveV against solids with the 2x2 hitbox (-1,-1)
	float &rem = horiz ? d.remX : d.remY; float &pos = horiz ? d.x : d.y; rem += amt; int n = roundEven(rem); if (!n) return false;
	rem -= (float)n; int step = n > 0 ? 1 : -1;
	while (n) {
		int nx = (int)pos + (horiz ? step : 0), ny = (int)(horiz ? d.y : pos) + (horiz ? 0 : step), ox = horiz ? nx : (int)d.x, oy = horiz ? (int)d.y : ny;
		if (solidAny(ox - 1, oy - 1, ox + 1, oy + 1)) { rem = 0; return true; }
		pos += (float)step; n -= step;
	}
	return false;
}
static void crystalDebrisBurst(float px, float py, PColor col, bool boss, int count) { // CrystalDebris.Burst
	if (cdebSub == -2) cdebSub = findSub("particles/shard");
	for (int i = 0; i < count; i++) {
		CDeb &d = cdebs[cdebNext]; cdebNext = (cdebNext + 1) & 63;
		d = CDeb(); d.active = true;
		d.x = px + floorf(prRange(-4.f, 4.f)); d.y = py + floorf(prRange(-4.f, 4.f)); d.col = col; d.boss = boss;
		d.duration = boss ? prRange(0.25f, 1.f) : prRange(1.f, 2.f);
		float ang = prFloat() * 6.2831855f, sp = boss ? floorf(prRange(200.f, 240.f)) : floorf(prRange(60.f, 160.f));
		d.sx = cosf(ang) * sp; d.sy = sinf(ang) * sp;
	}
}
void crystalDebrisUpdate() {
	for (CDeb &d : cdebs) {
		if (!d.active) continue;
		if (d.percent > 1.f) { d.active = false; continue; }
		d.percent += DT / d.duration;
		if (!d.boss) { d.sx = approach(d.sx, 0.f, DT * 20.f); d.sy += 200.f * DT; }
		else { float v = sqrtf(d.sx * d.sx + d.sy * d.sy); v = approach(v, 0.f, 300.f * DT); float l = sqrtf(d.sx * d.sx + d.sy * d.sy); if (l > 0.f) { d.sx = d.sx / l * v; d.sy = d.sy / l * v; } }
		if (cdMove(d, true, d.sx * DT)) d.sx *= -0.8f;
		if (cdMove(d, false, d.sy * DT)) { // OnCollideV
			if (d.boss) { d.active = false; continue; }
			if (d.sx != 0.f) d.sx += (float)sgn(d.sx) * 5.f; else d.sx += (prChoose2() ? -1.f : 1.f) * 5.f;
			d.sy *= -1.2f;
		}
		if (sceneOnInterval(0.05f)) pEmit(PS_FG, PT_CrystalDebris_P_Dust, d.x, d.y);
	}
}
void crystalDebrisRender(float cx, float cy) {
	if (cdebSub < 0) return;
	const Sub &u = subs[cdebSub]; bool any = false;
	for (const CDeb &d : cdebs) if (d.active) { any = true; break; }
	if (!any) return;
	for (const CDeb &d : cdebs) {
		if (!d.active) continue;
		float len = sqrtf(d.sx * d.sx + d.sy * d.sy), rot = len > 0.f ? atan2f(d.sy, d.sx) : 0.f;
		float k = d.percent < 0.8f ? 1.f : fmaxf(0.f, 1.f - (d.percent - 0.8f) / 0.2f);
		float lerpL = fminf(len / 400.f, 1.f), scx = k * (1.f + lerpL), scy = k * (1.f - 0.8f * lerpL);
		float x = floorf(d.x) - cx, y = floorf(d.y) - cy;
		if (x < -16.f || y < -16.f || x > VIEW_W + 16.f || y > VIEW_H + 16.f) continue;
		for (int o = 0; o < 4; o++) drawSubRot(cdebSub, x + (o == 0 ? -1.f : o == 2 ? 1.f : 0.f), y + (o == 1 ? -1.f : o == 3 ? 1.f : 0.f), u.w * 0.5f, u.h * 0.5f, scx, scy, rot, 0x000000FF); // the black outline
		uint32_t tint = ((uint32_t)(fminf(d.col.r, 1.f) * 255.f + 0.5f) << 24) | ((uint32_t)(fminf(d.col.g, 1.f) * 255.f + 0.5f) << 16) | ((uint32_t)(fminf(d.col.b, 1.f) * 255.f + 0.5f) << 8) | 0xFFu;
		drawSubRot(cdebSub, x, y, u.w * 0.5f, u.h * 0.5f, scx, scy, rot, tint);
	}
}
bool reflectionFallSpinnerSmash(int l, int t, int r, int b) { // CrystalStaticSpinner.Destroy for the first spinner touching the rect
	if (mapIndex == 3) return false; // the Resort's spinners are dust bunnies, not crystals
	for (Ent &e : ents) {
		if (e.removed || e.type != E_SPINNER || !hazardCircle(e, l, t, r, b, 6, true)) continue;
		Audio::Play("event:/game/06_reflection/fall_spike_smash", e.fx, e.fy);
		PColor c = pcC_White; if (mapIndex == 5) c = pcHex(0xff4f4f); else if (mapIndex == 6) c = pcHex(0xff4fef); else c = pcHex(0x639bff);
		crystalDebrisBurst(e.fx, e.fy, c, false, 8);
		e.removed = true; e.collidable = false;
		return true;
	}
	return false;
}

// ------------------------------------------------------------------ DashSwitch / LockBlock art (Sprites.xml dashSwitch_*, lockdoor_*), the CS10 Appear emitters
 // entities/render_misc.cpp
 // entities/render_special_blocks.cpp
void clearEntSprites() { entSprs.clear(); adClear(); dbActivateReset(); }
int entSprNew(const char *id) { entSprs.emplace_back(); entSprs.back().create(id); entSprs.back().play("idle"); return (int)entSprs.size() - 1; }
static void dashSwitchSpriteInit(Ent &e) {
	bool mirror = (e.d.flags >> 4) & 1; int side = e.d.flags & 3;
	e.cy = (float)entSprNew(mirror ? "dashSwitch_mirror" : "dashSwitch_default");
	static const float sx[4] = {8.f, 8.f, 0.f, 8.f}, sy[4] = {0.f, 8.f, 8.f, 8.f}, rot[4] = {-PC_PI / 2.f, PC_PI / 2.f, PC_PI, 0.f};
	Sprite &s = entSprs[(size_t)e.cy]; s.px = sx[side]; s.py = sy[side]; s.rot = rot[side];
}
static void lockBlockSpriteInit(Ent &e) {
	static const char *ids[4] = {"lockdoor_wood", "lockdoor_temple_a", "lockdoor_temple_b", "lockdoor_moon"};
	e.cy = (float)entSprNew(ids[e.d.flags & 3]);
	Sprite &s = entSprs[(size_t)e.cy]; s.px = 16.f; s.py = 16.f; // sprite.Position = (Width / 2, Height / 2)
}
[[maybe_unused]] void lockBlockAppear(Ent &e) { // LockBlock.Appear(): the sprite "appear", then after 0.25 s the P_Appear bursts on the open sides (CS10_HubIntro; the caller is not ported)
	entSprs[(size_t)e.cy].play("appear");
	e.timer2 = 0.25f; // Alarm
}
static void lockBlockAppearTick(Ent &e) {
	if (e.timer2 <= 0.f) return;
	if ((e.timer2 -= DT) > 0.f) return;
	if (!solidPoint(e.x - 1, e.y)) { // !CollideCheck<Solid>(Position - UnitX)
		pEmitNDir(PS_MID, PT_LockBlock_P_Appear, 16, (float)e.x + 3.f, (float)e.y + 16.f, 2.f, 10.f, PC_PI);
		pEmitNDir(PS_MID, PT_LockBlock_P_Appear, 16, (float)e.x + 29.f, (float)e.y + 16.f, 2.f, 10.f, 0.f);
	}
	levelShake(0.3f);
}
[[maybe_unused]] void boosterAppear(Ent &e) { // Booster.Appear(): the ring of P_Appear / P_RedAppear (CS10_HubIntro; the caller is not ported)
	Audio::Play((e.d.flags & 1) ? "event:/game/05_mirror_temple/redbooster_reappear" : "event:/game/04_cliffside/greenbooster_reappear", e.fx, e.fy);
	e.timer = 0.f;
	for (int a = 0; a < 360; a += 30) pEmitDir(PS_BG, (e.d.flags & 1) ? PT_Booster_P_RedAppear : PT_Booster_P_Appear, prRange(e.fx - 2.f, e.fx + 2.f), prRange(e.fy - 2.f, e.fy + 2.f), (float)a * (PC_PI / 180.f));
}
     // entities/render_special_blocks.cpp
static void updateMoveBlock(int i) {
	Ent &e = ents[i];
	if (getenv("MBDBG") && frameCounter + 67 >= 4225 && frameCounter + 67 <= 4245 && e.x == 7664) fprintf(stderr, "MB %d y=%d rem=%.3f st=%d spd=%.2f ang=%.3f%c", frameCounter + 67, e.y, e.remY, e.counter, e.speed, e.fx, 10);
	int dir = e.d.flags & 3; bool canSteer = (e.d.flags >> 2) & 1, fast = (e.d.flags >> 3) & 1;
	bool horiz = dir == 0 || dir == 1;
	CO_BEGIN(e.co)
	for (;;) {
		ents[i].triggered = false; ents[i].counter = 0;
		while (!ents[i].triggered && !(!player.dead && player.isRidingSolid(ents[i]))) YIELD(e.co, 1);
		ents[i].counter = 1;
		Audio::Play("event:/game/04_cliffside/arrowblock_activate", (float)ents[i].x, (float)ents[i].y);
		mbActivateParticles(ents[i], dir, canSteer);
		WAIT(e.co, 2, 0.2f);
		Audio::EntSource(i * 8, (float)ents[i].x, (float)ents[i].y).Play("event:/game/04_cliffside/arrowblock_move", "arrow_stop", 0.f); // moveSfx (arrow_stop / arrow_influence are live parameters of the original; the variant is chosen at start)
		ents[i].len = fast ? 75.0f : 60.0f;
		ents[i].timer = 0.15f; ents[i].timer2 = 0.1f; ents[i].pause = 0.2f;
		for (;;) {
			{
			Ent &b = ents[i];
			if (canSteer) {
				b.fy = b.cx;
				bool flag = horiz ? (!player.dead && playerOnTop(b)) : playerClimbing(b);
				if (flag && b.pause > 0) b.pause -= DT;
				if (flag) {
					if (b.pause <= 0) b.fy = b.cx + (float)M_PI / 4 * b.cy * (float)(horiz ? input.moveY : input.moveX);
				} else b.pause = 0.2f;
			}
			if (sceneOnInterval(0.02f)) mbMoveParticles(b, dir);
			b.speed = approach(b.speed, b.len, 300 * DT);
			b.fx = approach(b.fx, b.fy, (float)M_PI * 16 * DT);
			float vx = cosf(b.fx) * b.speed, vy = sinf(b.fx) * b.speed, dx = vx * DT, dy = vy * DT;
			bool crashed;
			const Room &r = map.rooms[curRoom];
			if (horiz) {
				crashed = mbMoveCheck(i, dx, 0);
				mbNoSquish = true; mbMoveVCollide(i, dy); mbNoSquish = false;
			} else {
				crashed = mbMoveCheck(i, 0, dy);
				mbNoSquish = true; mbMoveHCollide(i, dx); mbNoSquish = false;
				if (dir == 3 && ents[i].t() > r.bottom() + 32) crashed = true;
			}
			ents[i].liftX = vx; ents[i].liftY = vy;
			if (sceneOnInterval(0.03f)) {
				if (horiz) { if (dy > 0.f) mbScrapeParticles(i, 0, 1); else if (dy < 0.f) mbScrapeParticles(i, 0, -1); }
				else { if (dx > 0.f) mbScrapeParticles(i, 1, 0); else if (dx < 0.f) mbScrapeParticles(i, -1, 0); }
			}
			Ent &c = ents[i];
			if (crashed) {
				c.timer2 = 0.1f;
				if (!(c.timer > 0)) break;
				c.timer -= DT;
			} else {
				if (c.timer2 > 0) c.timer2 -= DT; else c.timer = 0.15f;
			}
			if (c.l() < r.left() || c.t() < r.top() || c.r() > r.right()) break;
			}
			YIELD(e.co, 3);
		}
		// breaking: shake, burst into debris and regrow at the start position
		Audio::Play("event:/game/04_cliffside/arrowblock_break", (float)ents[i].x, (float)ents[i].y); Audio::EntSource(i * 8, (float)ents[i].x, (float)ents[i].y).Stop();
		ents[i].counter = 2; ents[i].speed = ents[i].len = 0; ents[i].fx = ents[i].fy = ents[i].cx;
		WAIT(e.co, 4, 0.2f);
		mbBreakParticles(ents[i]); mbDebrisSpawn(i);
		{
			Ent &b = ents[i];
			moveStatic(i, b.startX - b.x, b.startY - b.y);
			b.x = b.startX; b.y = b.startY; b.remX = b.remY = 0;
			b.collidable = false; b.visible = false;
		}
		WAIT(e.co, 5, 2.2f);
		mbDebrisStop(i);
		while ((!player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), ents[i].l(), ents[i].t(), ents[i].r(), ents[i].b())) ||
		       solidAny(ents[i].l(), ents[i].t(), ents[i].r(), ents[i].b(), i)) YIELD(e.co, 6);
		ents[i].collidable = true;
		Audio::Play("event:/game/04_cliffside/arrowblock_reform_begin", (float)ents[i].x, (float)ents[i].y); // at debris[0] (the debris-centre follower is not modelled)
		mbDebrisShake(i);
		WAIT(e.co, 7, 0.2f);
		mbDebrisReturn(i, 0.65f);
		WAIT(e.co, 8, 0.6f);
		mbDebrisRemove(i);
		Audio::Play("event:/game/04_cliffside/arrowblock_reappear", (float)ents[i].x, (float)ents[i].y);
		ents[i].visible = true; ents[i].speed = ents[i].len = 0; ents[i].fx = ents[i].fy = ents[i].cx;
	}
	CO_END(e.co)
}
// Snowball (WindAttackTrigger): fx/fy position, cx atY, pct sine counter, timer resetTimer; depth -12500: updates last
static void snowballReset(Ent &e) {
	const Player &p = player;
	const Room &r = map.rooms[curRoom];
	if (!p.dead && p.x + 4 < r.right() - 64) {
		e.collidable = true; e.visible = true; e.timer = 0;
		e.fx = floorf(camX) + 320 + 10;
		e.fy = e.cx = p.y - (p.ducking ? 3.0f : 5.5f);
		e.pct = 0; // sine.Reset()
	} else e.timer = 0.05f;
}
void spawnSnowball() {
	Ent e; e.type = E_SNOWBALL; e.d.type = E_SNOWBALL; e.x = e.y = 0; e.w = e.h = 0; e.roomIdx = curRoom; e.entIdx = (int)ents.size();
	e.fx = e.fy = 0; e.cx = 0; e.pct = 0; e.timer = 0; e.collidable = true;
	snowballReset(e);
	ents.push_back(e);
}
static void updateSnowball(int i) {
	Ent &e = ents[i];
	e.pct = fmodf(e.pct + (float)M_PI * 2 * 0.5f * 1.0f * DT + (float)M_PI * 8, (float)M_PI * 8); // SineWave(0.5)
	e.fx -= 200 * DT;
	e.fy = e.cx + 4 * (float)sin((double)e.pct);
	if (e.fx < floorf(camX) - 60) {
		e.timer += DT;
		if (e.timer >= 0.8f) snowballReset(e);
	}
}
// SwapBlock: fx lerp, counter target, speed, timer returnTimer, len maxForwardSpeed, pct maxBackwardSpeed

// ---------------------------------------------------------------- cassette blocks (CassetteBlock + CassetteBlockManager)
// Chapter music uses AreaData.CassetteSong, so the manager keeps its own 1/6 s beat clock (16 lead beats before the song starts)
// The song (AreaData.CassetteSong) is a pre-rendered loop of the event stepped through sixteenth_note 1..256 at 6 steps/s (tools/audio, BankRender `seq=`): the beat clock
// below starts it at beat 0 (leadBeats 16) and the loop wraps with beatIndex, so no per-beat parameter is needed (tempo is always 1 here). Farewell (area 10) uses the level music (isLevelMusic): no song.
struct CassetteMgr { bool exists = false, sfx = false, levelMusic = false, snap = false; int curIdx = 0, beatIndex = 0, lead = 16, maxBeat = 2; float beatTimer = 0, tempo = 1; EventInstance *song = nullptr; };
static CassetteMgr cm;
int areaOfMap(int m) { // AreaData area ID of a port map index (A/B/C sides and heart sides share it)
	static const int a[26] = {0, 1, 2, 3, 4, 5, 6, 7, 5, 6, 1, 2, 3, 4, 7, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 9};
	return (m >= 0 && m < 26) ? a[m] : 10;
}
static const char *cassetteSongEvent() { // AreaData.Areas[ID].CassetteSong (null: Farewell and the interludes)
	static const char *s[10] = {nullptr, "event:/music/cassette/01_forsaken_city", "event:/music/cassette/02_old_site", "event:/music/cassette/03_resort", "event:/music/cassette/04_cliffside",
		"event:/music/cassette/05_mirror_temple", "event:/music/cassette/06_reflection", "event:/music/cassette/07_summit", nullptr, "event:/music/cassette/09_core"};
	int a = areaOfMap(mapIndex); return a >= 0 && a < 10 ? s[a] : nullptr;
}
static void cassetteSongEnd(bool snapshotToo) { // Removed / SceneEnd / StopBlocks: Audio.Stop(sfx) (+ Audio.Stop(snapshot) in Finish and on removal)
	if (cm.levelMusic) return;
	if (cm.song) { Audio::Stop(cm.song); cm.song = nullptr; }
	if (snapshotToo && cm.snap) { Audio::EndSnapshot(Audio::mainDownSnapshot); cm.snap = false; }
}
static void cbVisual(Ent &e) { // UpdateVisualState: depth 8990 (off), 10 (player below) or -10
	if (!e.collidable) { e.triggered = true; return; }
	e.triggered = !player.dead && player.top() >= e.b() - 1;
}
static void cbShift(int i, int amt) { solidMoveV(i, (float)amt); }
// Platform.Enable / DisableStaticMovers on a cassette block: Spikes and Springs stay visible (VisibleWhenDisabled) but stop colliding; a Spring plays "disabled" / "idle".
// (No game map attaches any other static mover to a cassette block.)
static void cbStaticMovers(int i, bool on) {
	for (Ent &s : ents) {
		if (s.attached != i || s.removed) continue;
		if (s.type >= E_SPIKEU && s.type <= E_SPIKER) s.collidable = on;
		else if (s.type >= E_SPRING && s.type <= E_SPRINGR) {
			s.collidable = on;
			if (s.sg < 0) springSpriteUpdate(s);
			entSprs[(size_t)s.sg].play(on ? "idle" : "disabled");
		}
	}
}
std::deque<CasBlk> casBlks;
float casWiggle(const Ent &e) { if (e.counter < 0 || (size_t)e.counter >= ents.size() || ents[(size_t)e.counter].type != E_CASSETTE) return 0.f; const int a = ents[(size_t)e.counter].aux; return a >= 0 && (size_t)a < casBlks.size() ? casBlks[(size_t)a].wig.Value : 0.f; } // the group shares the leader's wiggler
static bool cbTryWiggle(int i) { // TryActorWiggleUp(player) after CollideFirst<Player>
	Player &p = player;
	for (size_t k = 0; k < ents.size(); k++) {
		Ent &o = ents[k];
		if (o.type != E_CASSETTE || (int)k == i || o.counter != ents[i].counter) continue;
		if (overlap(p.left(), p.top(), p.right(), p.bottom(), o.l(), o.t() + 4, o.r(), o.b() + 4)) return false;
	}
	bool col = ents[i].collidable; ents[i].collidable = true;
	for (int n = 1; n <= 4; n++)
		if (!p.collideAt(p.x, p.y - n)) { p.y -= n; ents[i].collidable = col; return true; }
	ents[i].collidable = col;
	return false;
}
static bool cbBlockedCheck(int i) {
	Player &p = player; Ent &e = ents[i];
	if (p.dead || !overlap(p.left(), p.top(), p.right(), p.bottom(), e.l(), e.t(), e.r(), e.b())) return false;
	return !cbTryWiggle(i);
}
static void updateCassetteBlock(int i) {
	Ent &e = ents[i];
	if (e.counter == i && e.aux >= 0 && casBlks[(size_t)e.aux].stamp != frameCounter) { CasBlk &c = casBlks[(size_t)e.aux]; c.stamp = frameCounter; if (c.wig.Active) c.wig.update(); } // base.Update: the leader's component, once a frame (a block changing depth is visited twice)
	if (e.counter == i && e.flag && !e.collidable) {
		bool blocked = false;
		for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_CASSETTE && ents[k].counter == i && cbBlockedCheck((int)k)) { blocked = true; break; }
		if (!blocked)
			for (size_t k = 0; k < ents.size(); k++)
				if (ents[k].type == E_CASSETTE && ents[k].counter == i) { ents[k].collidable = true; cbStaticMovers((int)k, true); cbShift((int)k, -1); }
		if (!blocked && ents[i].aux >= 0) casBlks[(size_t)ents[i].aux].wig.start();
	} else if (!e.flag && e.collidable) {
		cbShift(i, 1); ents[i].collidable = false; cbStaticMovers(i, false);
	}
	cbVisual(ents[i]);
}
void cassetteBeforeClear() {
	if (!cmFromTransition) { cassetteSongEnd(true); cm.exists = false; return; }
	bool prev = false;
	for (const Ent &e : ents) if (e.type == E_CASSETTE) prev = true;
	if (cm.exists && !prev) { cassetteSongEnd(true); cm.exists = false; } // TransitionListener.OnOutBegin: RemoveSelf
}
void cassetteRoomLoaded() {
	if (cassDone) for (Ent &e : ents) if (e.type == E_CASSITEM) { e.removed = true; e.collidable = false; }
	std::vector<int> idx;
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_CASSETTE) idx.push_back((int)i);
	if (idx.empty()) return;
	int beats = 2;
	for (int i : idx) { ents[i].counter = -1; if ((ents[i].d.flags & 3) + 1 > beats) beats = (ents[i].d.flags & 3) + 1; }
	for (int i : idx) { // Awake: groups of touching blocks with the same index; the first one is the leader
		if (ents[i].counter >= 0) continue;
		std::vector<int> grp{i}; ents[i].counter = i;
		for (size_t g = 0; g < grp.size(); g++) {
			const Ent a = ents[grp[g]];
			for (int k : idx) {
				Ent &b = ents[k];
				if (b.counter >= 0 || b.d.flags != a.d.flags) continue;
				if (overlap(b.l(), b.t(), b.r(), b.b(), a.x - 1, a.y, a.x + a.w + 1, a.y + a.h) || overlap(b.l(), b.t(), b.r(), b.b(), a.x, a.y - 1, a.x + a.w, a.y + a.h + 1)) { b.counter = i; grp.push_back(k); }
			}
		}
	}
	casBlks.clear();
	for (int i : idx) { // Awake: groupOrigin (centre x, bottom of the group) and wigglerScaler, before any ShiftSize
		float l = 1e9f, r = -1e9f, t = 1e9f, b = -1e9f; const int lead = ents[i].counter;
		for (int k : idx) if (ents[k].counter == lead) { l = fminf(l, (float)ents[k].l()); r = fmaxf(r, (float)ents[k].r()); t = fminf(t, (float)ents[k].t()); b = fmaxf(b, (float)ents[k].b()); }
		auto clampedMap = [](float v) { return 1.f + (0.2f - 1.f) * fmaxf(0.f, fminf(1.f, (v - 32.f) / 64.f)); }; // Calc.ClampedMap(v, 32, 96, 1, 0.2)
		CasBlk c; c.lx = (float)((int)(l + (r - l) / 2.f) - ents[i].x); c.ly = (float)((int)b - ents[i].y); c.wsx = clampedMap(r - l); c.wsy = clampedMap(b - t); c.wig.init(0.3f, 3.f);
		ents[i].aux = (int)casBlks.size(); casBlks.push_back(c);
	}
	for (int i : idx) cbVisual(ents[i]);
	if (cassDone) { for (int i : idx) { ents[i].flag = ents[i].collidable = false; cbVisual(ents[i]); cbShift(i, 2); cbStaticMovers(i, false); } return; }
	if (!cm.exists) {
		cm = CassetteMgr(); cm.exists = true; cm.maxBeat = beats;
		cm.levelMusic = cassetteSongEvent() == nullptr; // Awake: isLevelMusic = CassetteSong == null; else a "music_mains_mute" snapshot silences the level music
		if (!cm.levelMusic) {
			if (!Audio::mainDownSnapshot) Audio::mainDownSnapshot = Audio::CreateSnapshot("snapshot:/music_mains_mute"); else Audio::ResumeSnapshot(Audio::mainDownSnapshot);
			cm.snap = true;
		}
	}
	cm.maxBeat = beats; cm.tempo = 1; // OnLevelStart
	for (int i : idx) { static const float tmp[4] = {1.f, 0.7f, 0.8f, 1.25f}; float tv = tmp[(ents[i].d.flags >> 2) & 3]; if (cm.tempo == 1.f && tv != 1.f) cm.tempo = tv; } // Level.LoadLevel: CassetteBlockTempo = the first cassetteBlock of the room with Tempo != 1
	cm.curIdx = (cm.beatIndex % 8 >= 5) ? cm.maxBeat - 2 : cm.maxBeat - 1;
	for (int i : idx) { // SilentUpdateBlocks
		bool act = (ents[i].d.flags & 3) == cm.curIdx;
		ents[i].flag = ents[i].collidable = act;
		cbVisual(ents[i]);
		if (!act) cbShift(i, 2);
		cbStaticMovers(i, act); // SetActivatedSilently
	}
}
static void cmSetActive(int index) { for (Ent &e : ents) if (e.type == E_CASSETTE) e.flag = (e.d.flags & 3) == index; }
static void cmSetWillActivate(int index) {
	for (size_t i = 0; i < ents.size(); i++)
		if (ents[i].type == E_CASSETTE && ((ents[i].d.flags & 3) == index || ents[i].flag)) { cbShift((int)i, ents[i].collidable ? 1 : -1); cbVisual(ents[i]); }
}
void cassetteStopBlocks() { // CassetteBlockManager.StopBlocks (the collect routine): every block Finish() = Activated = false, Audio.Stop(sfx)
	if (!cm.exists) return;
	for (Ent &e : ents) if (e.type == E_CASSETTE) e.flag = false;
	cassetteSongEnd(false);
}
void cassetteFinish() { if (!cm.exists) return; cassetteSongEnd(true); cm.exists = false; } // CassetteBlockManager.Finish: Audio.Stop(snapshot), RemoveSelf
void cassetteAdvance(float time) { // CassetteBlockManager.AdvanceMusic
	if (!cm.exists) return;
	cm.beatTimer += time;
	if (!(cm.beatTimer >= 1.0f / 6.0f)) return;
	cm.beatTimer -= 1.0f / 6.0f;
	cm.beatIndex = (cm.beatIndex + 1) % 256;
	if (cm.beatIndex % 8 == 0) { cm.curIdx = (cm.curIdx + 1) % cm.maxBeat; cmSetActive(cm.curIdx); if (!cm.levelMusic) Audio::Play("event:/game/general/cassette_block_switch_2"); }
	else if ((cm.beatIndex + 1) % 8 == 0) cmSetWillActivate((cm.curIdx + 1) % cm.maxBeat);
	else if ((cm.beatIndex + 4) % 8 == 0 && !cm.levelMusic) Audio::Play("event:/game/general/cassette_block_switch_1");
	if (cm.lead > 0 && --cm.lead == 0) { cm.beatIndex = 0; if (!cm.levelMusic && cm.song) Audio::start(cm.song); } // the song starts at beat 0
}
void cassetteManagerUpdate() {
	if (!cm.exists) return;
	if (!cm.sfx) { // the song instance is created on the first update (a level-music manager already has its instance and advances at once; the port returns for both)
		cm.sfx = true;
		if (!cm.levelMusic) { cm.song = Audio::CreateInstance(cassetteSongEvent()); Audio::Play("event:/game/general/cassette_block_switch_2"); }
		return;
	}
	cassetteAdvance(DT * cm.tempo);
}

// ---------------------------------------------------------------- TempleMirrorPortal (+ Curtain)
static float portalLightTarget[2]; // the two switch routines' lightTarget
static void portalRoutine(int i, Co &co) { // OnSwitchRoutine (Mode Normal = A-side: Lighting.Alpha falls by 0.2 first)
	int slot = &co == &ents[i].co ? 0 : 1;
	CO_BEGIN(co)
	WAIT(co, 1, 0.4f);
	ents[i].counter++; ents[i].startY |= ((((ents[i].startX >> (ents[i].counter == 1 ? 0 : 2)) & 3) - 1) < 0) ? 1 : 2; /* leftTorch / rightTorch.Light */ if (getenv("PDBG")) fprintf(stderr, "PC %d %d\n", frameCounter, ents[i].counter);
	if (mapNames[mapIndex][1] == '-') { // Session.Area.Mode == Normal: lightTarget = Math.Max(0, Alpha - 0.2); while ((Alpha -= dt) > lightTarget) yield
		portalLightTarget[slot] = fmaxf(0.f, lightAlpha - 0.2f);
		for (;;) { lightAlpha -= DT; if (!(lightAlpha > portalLightTarget[slot])) break; co.pc = 4; return; case 4:; }
	}
	WAIT(co, 2, 0.15f);
	if (ents[i].counter < 2) { co.pc = 99; return; }
	WAIT(co, 3, 0.1f);
	{ // Curtain.Drop
		Ent &c = ents[ents[i].aux]; Player &p = player;
		c.collidable = true;
		bool flag = false;
		while (!p.dead && !flag && overlap(p.left(), p.top(), p.right(), p.bottom(), c.l(), c.t(), c.r(), c.b())) {
			c.collidable = false; flag = p.moveVExact(-1, false); c.collidable = true;
		}
		ents[i].flag = true; // canTrigger
	}
	co.pc = 99;
	case 99:;
	CO_END(co)
}
static void portalHit(int side) {
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_PORTAL) {
		Ent &e = ents[i];
		if (e.fx == 0) { e.fx = 1; e.co = Co(); e.startX |= (side + 1); } else { e.fy = 1; e.co2 = Co(); e.startX |= (side + 1) << 2; } // startX remembers the switch side (which torch Light() lights)
		return;
	}
}
static void updatePortal(int i) {
	Ent &e = ents[i];
	if (e.fx != 0) portalRoutine(i, ents[i].co);
	if (ents[i].fy != 0) portalRoutine(i, ents[i].co2);
}
static void updateCurtain(int i) {
	Ent &c = ents[i]; Player &p = player;
	if (!c.collidable || p.dead) return;
	if (overlap(p.left(), p.top(), p.right(), p.bottom(), c.l() - 1, c.t(), c.r() - 1, c.b()) && p.onGround && input.moveX > 0) { p.moveV((float)(c.t() - p.bottom())); p.moveH(1.0f); }
	else if (overlap(p.left(), p.top(), p.right(), p.bottom(), c.l() + 1, c.t(), c.r() + 1, c.b()) && p.onGround && input.moveX < 0) { p.moveV((float)(c.t() - p.bottom())); p.moveH(-1.0f); }
}

static void swapMoveParticles(Ent &e, float nx, float ny) { // SwapBlock.MoveParticles(end - start)
	float px, py, rx, ry, dir, num;
	float cx = (float)e.x + (float)e.w * 0.5f, cy = (float)e.y + (float)e.h * 0.5f;
	if (nx > 0.f) { px = (float)e.x; py = cy; rx = 0.f; ry = (float)e.h - 6.f; dir = PC_PI; num = fmaxf(2.f, (float)e.h / 14.f); }
	else if (nx < 0.f) { px = (float)e.x + (float)e.w; py = cy; rx = 0.f; ry = (float)e.h - 6.f; dir = 0.f; num = fmaxf(2.f, (float)e.h / 14.f); }
	else if (ny > 0.f) { px = cx; py = (float)e.y; rx = (float)e.w - 6.f; ry = 0.f; dir = -PC_PI / 2.f; num = fmaxf(2.f, (float)e.w / 14.f); }
	else { px = cx; py = (float)e.y + (float)e.h; rx = (float)e.w - 6.f; ry = 0.f; dir = PC_PI / 2.f; num = fmaxf(2.f, (float)e.w / 14.f); }
	e.cy += num; int n = (int)e.cy; e.cy -= (float)n; // particlesRemainder
	pEmitNDir(PS_MID, PT_SwapBlock_P_Move, n, px, py, rx * 0.5f, ry * 0.5f, dir);
}
static void updateSwapBlock(int i) {
	Ent &e = ents[i];
	if (getenv("SWDBG") && frameCounter >= atoi(getenv("SWDBG")) && frameCounter < atoi(getenv("SWDBG")) + 12) fprintf(stderr, "SW %d y=%d lerp=%.3f tgt=%d spd=%.2f t=%.2f len=%.4f%c", frameCounter + 129, e.y, e.fx, e.counter, e.speed, e.timer, e.len, 10);
	if (e.timer > 0) {
		e.timer -= DT;
		if (e.timer <= 0) {
			e.counter = 0;
			e.speed = 0;
			const float cxs = e.x + e.w * 0.5f, cys = e.y + e.h * 0.5f;
			Audio::EntSource(i * 8, cxs, cys).Stop(false);
			// At the origin there will be no movement or arrival to stop a new loop.
			if (e.fx > 0.f)
				Audio::EntSource(i * 8 + 1, cxs, cys).Play("event:/game/05_mirror_temple/swapblock_return");
			else
				Audio::EntSource(i * 8 + 1, cxs, cys).Stop(false);
		}
	}
	if (e.counter == 1) e.speed = approach(e.speed, e.len, e.len / 0.2f * DT);
	else e.speed = approach(e.speed, e.pct, e.pct / 1.5f * DT);
	float prev = e.fx;
	e.fx = approach(e.fx, (float)e.counter, e.speed * DT);
	if (e.up && e.fx >= 1) e.up = false;
	if (e.fx != prev) {
		float sx = (float)e.startX, sy = (float)e.startY, ex2 = (float)e.d.nx, ey2 = (float)e.d.ny;
		float vx = (ex2 - sx) * e.speed, vy = (ey2 - sy) * e.speed;
		if (e.counter == 1) { vx = (ex2 - sx) * e.len; vy = (ey2 - sy) * e.len; }
		if (e.fx < prev) { vx *= -1; vy *= -1; }
		if (e.counter == 1 && sceneOnInterval(0.02f)) swapMoveParticles(e, ex2 - sx, ey2 - sy);
		const float cxs = e.x + e.w * 0.5f, cys = e.y + e.h * 0.5f;
		if (e.fx == 0.f && e.counter == 0) {
			Audio::EntSource(i * 8 + 1, cxs, cys).Stop(false);
			Audio::Play("event:/game/05_mirror_temple/swapblock_return_end", cxs, cys);
		} else if (e.fx == 1.f && e.counter == 1) {
			Audio::EntSource(i * 8, cxs, cys).Stop(false);
			Audio::Play("event:/game/05_mirror_temple/swapblock_move_end", cxs, cys);
		}
		float tx = sx + (ex2 - sx) * e.fx, ty = sy + (ey2 - sy) * e.fx;
		Ent &s = ents[i];
		s.liftX = vx; s.remX += tx - (s.x + s.remX);
		int n = roundEven(s.remX); if (n) { s.remX -= n; solidMoveHExact(i, n); }
		Ent &t = ents[i];
		t.liftY = vy; t.remY += ty - (t.y + t.remY);
		n = roundEven(t.remY); if (n) { t.remY -= n; solidMoveVExact(i, n); }
	}
}
// DashSwitch (Solid 8x16 / 16x8): e.flag pressed, e.counter side (0 up, 1 down, 2 left, 3 right); flags side | persistent << 2 | allGates << 3
// TempleGate (Solid 8 wide): e.h height, d.h closed height, counter alarm stage, timer alarm, pct drawHeight, len drawHeightMoveSpeed, flag open, up lockState, aux claimed
static void gateSetHeight(Ent &g, int h) { g.h = h; }
static void gateOpen(Ent &g) { Audio::Play((g.d.flags == 3 || g.d.flags == 5) ? "event:/game/05_mirror_temple/gate_theo_open" : "event:/game/05_mirror_temple/gate_main_open", (float)g.x, (float)g.y); /* theoGate = the "theo" sprite: the Theo gate types */ g.cx = 0.2f; g.len = 200; g.pct = (float)g.h; gateSetHeight(g, 0); g.flag = true; g.counter = 3; g.at = 0.2f; /* shaker.ShakeFor(0.2) */ }
void gateStartOpen(Ent &g) { gateSetHeight(g, 0); g.pct = 4; g.flag = true; g.counter = 3; }
static void gateSwitchOpen(Ent &g) { g.counter = 1; g.timer = 0.2f; }
void gateClose(Ent &g) { Audio::Play((g.d.flags == 3 || g.d.flags == 5) ? "event:/game/05_mirror_temple/gate_theo_close" : "event:/game/05_mirror_temple/gate_main_close", (float)g.x, (float)g.y); g.cx = 0.2f; g.len = 300; g.pct = fmaxf(4.0f, (float)g.h); gateSetHeight(g, g.d.h); g.flag = false; g.at = 0.2f; /* shaker.ShakeFor(0.2) */ }
static int dashSwitchGate(const Ent &sw, bool all, int room) {
	int best = -1; float bd = 0;
	for (size_t k = 0; k < ents.size(); k++) {
		Ent &g = ents[k];
		if (g.type != E_TEMPLEGATE || g.d.flags != 0 || g.roomIdx != room) continue;
		if (all) { gateSwitchOpen(g); continue; }
		if (g.aux) continue;
		float dx = (float)(sw.x - g.x), dy = (float)(sw.y - g.y), d2 = dx * dx + dy * dy;
		if (best < 0 || d2 < bd) { best = (int)k; bd = d2; }
	}
	if (!all && best >= 0) { ents[best].aux = 1; gateSwitchOpen(ents[best]); }
	return best;
}
void dashSwitchDashed(Ent &e, int dirx, int diry) {
	int side = e.d.flags & 3;
	int pdx = side == 2 ? -1 : side == 3 ? 1 : 0, pdy = side == 0 ? -1 : side == 1 ? 1 : 0;
	if (e.flag || dirx != pdx || diry != pdy) return;
	Audio::Play("event:/game/05_mirror_temple/button_activate", (float)e.x, (float)e.y);
	e.flag = true;
	entSprs[(size_t)e.cy].play("push");
	{ int idx = (int)(&e - &ents[0]); if (pdx) solidMoveHExact(idx, pdx * 8); if (pdy) solidMoveVExact(idx, pdy * 8); } // MoveTo(pressedTarget): riders are carried
	e.collidable = false; e.x -= pdx * 2; e.y -= pdy * 2; // Position -= pressDirection * 2
	{ // the press bursts (P_PressA x10, P_PressB x4) off the sprite, against the dash direction; the mirror sprite variant is not in the converted data
		static const float sx[4] = {8.f, 8.f, 0.f, 8.f}, sy[4] = {0.f, 8.f, 8.f, 8.f}, rot[4] = {-PC_PI / 2.f, PC_PI / 2.f, PC_PI, 0.f};
		float px = (float)e.x + sx[side], py = (float)e.y + sy[side], rx = fabsf((float)(-diry) * 6.f), ry = fabsf((float)dirx * 6.f);
		bool mir = (e.d.flags >> 4) & 1;
		pEmitNDir(PS_FG, mir ? PT_DashSwitch_P_PressAMirror : PT_DashSwitch_P_PressA, 10, px, py, rx, ry, rot[side] - PC_PI);
		pEmitNDir(PS_FG, mir ? PT_DashSwitch_P_PressBMirror : PT_DashSwitch_P_PressB, 4, px, py, rx, ry, rot[side] - PC_PI);
	}
	dashSwitchGate(e, (e.d.flags >> 3) & 1, e.roomIdx);
	if ((e.d.flags >> 2) & 1) { char fl[64]; snprintf(fl, sizeof fl, "dashSwitch_%d_%d", e.roomIdx, e.entIdx); sessFlags.insert(fl); }
	{ const Room &rm = map.rooms[curRoom]; portalHit(sgn((float)(e.x - (rm.x + rm.w / 2)))); }
	game_log("dash switch");
}
static void gateCloseBehind(int i) { // CloseBehindPlayer / ...Always coroutine
	Ent &g = ents[i];
	CO_BEGIN(g.co)
	for (;;) {
		if (!ents[i].up && !player.dead && player.left() > ents[i].r() + 4) break;
		YIELD(g.co, 1);
	}
	gateClose(ents[i]); ents[i].counter = 11;
	CO_END(g.co)
}
static void gateTouchSwitches(int i) {
	Ent &g = ents[i];
	CO_BEGIN(g.co)
	while (!allSwitchesOn()) YIELD(g.co, 1);
	WAIT(g.co, 2, 0.5f);
	WAIT(g.co, 3, 0.2f);
	while (ents[i].up) YIELD(g.co, 4);
	gateOpen(ents[i]);
	CO_END(g.co)
}
 static void updateTempleGate(int i) {
	Ent &g = ents[i];
	int type = g.d.flags;
	if (type == 1 || type == 2) { if (g.counter == 10) gateCloseBehind(i); }
	else if (type == 5) { if (g.counter == 10) gateCloseBehindTheo(i); }
	else if (type == 3) { // HoldingTheo
		if (g.cx > 0) g.cx -= DT;
		else if (!g.up) {
			bool near = theoGateNearby(g);
			if (g.flag && !near) {
				gateClose(g);
				if (!player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), g.x + 8, g.y, g.x + 8 + g.w, g.y + g.h)) player.die("gate", false);
			} else if (!g.flag && near) gateOpen(g);
		}
	}
	else if (type == 4) gateTouchSwitches(i);
	Ent &h = ents[i];
	if (h.at > 0) h.at -= DT; // Shaker time left
	if (h.counter == 1) { h.timer -= DT; if (h.timer <= 0) { h.counter = 2; h.timer = 0.2f; h.at = 0.2f; } } // SwitchOpen alarms (the first one starts shaker.ShakeFor(0.2))
	else if (h.counter == 2) { h.timer -= DT; if (h.timer <= 0) gateOpen(h); }
	float target = fmaxf(4.0f, (float)h.h);
	if (h.pct != target) { h.up = true; h.pct = approach(h.pct, target, h.len * DT); } else h.up = false;
}
void clearSeekers() { skd.clear(); }
// ------------------------------------------------------------------ CrushBlock (Kevin) - ports Celeste/CrushBlock.cs
// Simulation only: audio, particles, shake, face sprite and the lit-edge images are presentation (M3/M4).
// Components in add order: attackCoroutine (co3), then images/face/sound; Update runs base.Update (coroutine) then the face logic.
 // MoveState: From, Direction
std::deque<CrushData> crd;
void clearCrush() { crd.clear(); }

// Platform.MoveHExactCollideSolids / MoveVExactCollideSolids (thruDashBlocks = true)
static bool platMoveHExactCollide(int i, int moveH) {
	Ent &e = ents[i];
	int s = sgn((float)moveH), moved = 0, ox = e.x; bool hit = false;
	while (moveH) {
		for (Ent &d : ents) // thruDashBlocks: DashBlock.Break
			if (!d.removed && d.type == E_DASHBLOCK && overlap(e.l() + s, e.t(), e.r() + s, e.b(), d.l(), d.t(), d.r(), d.b())) breakDashBlock(d);
		if (solidAny(e.l() + s, e.t(), e.r() + s, e.b(), i)) { hit = true; break; }
		moved += s; moveH -= s; e.x += s;
	}
	ents[i].x = ox;
	solidMoveHExact(i, moved);
	return hit;
}
static bool platMoveVExactCollide(int i, int moveV) {
	Ent &e = ents[i];
	int s = sgn((float)moveV), moved = 0, oy = e.y; bool hit = false;
	while (moveV) {
		for (Ent &d : ents)
			if (!d.removed && d.type == E_DASHBLOCK && overlap(e.l(), e.t() + s, e.r(), e.b() + s, d.l(), d.t(), d.r(), d.b())) breakDashBlock(d);
		if (solidAny(e.l(), e.t() + s, e.r(), e.b() + s, i)) { hit = true; break; }
		if (moveV > 0 && jumpThruOutside(e.l(), e.t() + s, e.r(), e.b() + s, e.t(), e.b()) >= 0) { hit = true; break; }
		moved += s; moveV -= s; e.y += s;
	}
	ents[i].y = oy;
	solidMoveVExact(i, moved);
	return hit;
}
// Platform.MoveHCollideSolidsAndBounds / MoveVCollideSolidsAndBounds(checkBottom: false)
static bool platMoveHCollideBounds(int i, float amt) {
	Ent &e = ents[i];
	const Room &r = map.rooms[curRoom];
	e.liftX = amt / DT; e.remX += amt;
	int n = roundEven(e.remX);
	if (!n) return false;
	e.remX -= n;
	bool flag;
	if (e.l() + n < r.left()) { flag = true; n = r.left() - e.l(); }
	else if (e.r() + n > r.right()) { flag = true; n = r.right() - e.r(); }
	else flag = false;
	return platMoveHExactCollide(i, n) || flag;
}
static bool platMoveVCollideBounds(int i, float amt) {
	Ent &e = ents[i];
	const Room &r = map.rooms[curRoom];
	e.liftY = amt / DT; e.remY += amt;
	int n = roundEven(e.remY);
	if (!n) return false;
	e.remY -= n;
	bool flag;
	if (e.t() + n < r.top()) { flag = true; n = r.top() - e.t(); }
	else flag = false;
	return platMoveVExactCollide(i, n) || flag;
}
static bool crushMoveHCheck(int i, float amount) {
	if (platMoveHCollideBounds(i, amount)) {
		const Room &r = map.rooms[curRoom];
		if (amount < 0 && ents[i].l() <= r.left()) return true;
		if (amount > 0 && ents[i].r() >= r.right()) return true;
		int sg = amount < 0 ? -1 : amount > 0 ? 1 : 0;
		for (int k = 1; k <= 4; k++)
			for (int s = 1; s >= -1; s -= 2) {
				Ent &e = ents[i];
				if (!solidAny(e.l() + sg, e.t() + k * s, e.r() + sg, e.b() + k * s, i)) {
					solidMoveVExact(i, k * s);
					solidMoveHExact(i, sg);
					return false;
				}
			}
		return true;
	}
	return false;
}
static bool crushMoveVCheck(int i, float amount) {
	if (platMoveVCollideBounds(i, amount)) {
		const Room &r = map.rooms[curRoom];
		if (amount < 0 && ents[i].t() <= r.top()) return true;
		int sg = amount < 0 ? -1 : amount > 0 ? 1 : 0;
		for (int k = 1; k <= 4; k++)
			for (int s = 1; s >= -1; s -= 2) {
				Ent &e = ents[i];
				if (!solidAny(e.l() + k * s, e.t() + sg, e.r() + k * s, e.b() + sg, i)) {
					solidMoveHExact(i, k * s);
					solidMoveVExact(i, sg);
					return false;
				}
			}
		return true;
	}
	return false;
}
static void crushActivateParticles(const Ent &e, int dx, int dy) { // CrushBlock.ActivateParticles(crushDir)
	float dir, px, py, rx, ry; int num;
	float cx = (float)e.x + (float)e.w * 0.5f, cy = (float)e.y + (float)e.h * 0.5f;
	if (dx == 1) { dir = 0.f; px = (float)e.r() - 1.f; py = cy; rx = 0.f; ry = (float)(e.h - 2) * 0.5f; num = (int)((float)e.h / 8.f) * 4; }
	else if (dx == -1) { dir = PC_PI; px = (float)e.x + 1.f; py = cy; rx = 0.f; ry = (float)(e.h - 2) * 0.5f; num = (int)((float)e.h / 8.f) * 4; }
	else if (dy == 1) { dir = PC_PI / 2.f; px = cx; py = (float)e.b() - 1.f; rx = (float)(e.w - 2) * 0.5f; ry = 0.f; num = (int)((float)e.w / 8.f) * 4; }
	else { dir = -PC_PI / 2.f; px = cx; py = (float)e.y + 1.f; rx = (float)(e.w - 2) * 0.5f; ry = 0.f; num = (int)((float)e.w / 8.f) * 4; }
	pEmitNDir(PS_MID, PT_CrushBlock_P_Activate, num + 2, px, py, rx, ry, dir);
}
static bool crushWaterPoint(int x, int y) { for (const Ent &w : ents) if (!w.removed && w.type == E_WATER && x >= w.l() && x < w.r() && y >= w.t() && y < w.b()) return true; return false; }
static void crushImpactParticles(const Ent &e, int dx, int dy) { // the P_Impact bursts along the wall the block hit
	auto hit = [&](float px, float py) { return !crushWaterPoint((int)floorf(px), (int)floorf(py)) && solidPoint((int)floorf(px), (int)floorf(py)); };
	if (dx == -1) { for (int n = 0; (float)n < (float)e.h / 8.f; n++) { float px = (float)e.x - 1.f, py = (float)e.y + 4.f + (float)(n * 8); if (hit(px, py)) { pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px, py + 2.f, 0.f); pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px, py - 2.f, 0.f); } } }
	else if (dx == 1) { for (int n = 0; (float)n < (float)e.h / 8.f; n++) { float px = (float)e.r() + 1.f, py = (float)e.y + 4.f + (float)(n * 8); if (hit(px, py)) { pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px, py + 2.f, PC_PI); pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px, py - 2.f, PC_PI); } } }
	else if (dy == -1) { for (int n = 0; (float)n < (float)e.w / 8.f; n++) { float px = (float)e.x + 4.f + (float)(n * 8), py = (float)e.y - 1.f; if (hit(px, py)) { pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px + 2.f, py, PC_PI / 2.f); pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px - 2.f, py, PC_PI / 2.f); } } }
	else if (dy == 1) { for (int n = 0; (float)n < (float)e.w / 8.f; n++) { float px = (float)e.x + 4.f + (float)(n * 8), py = (float)e.b() + 1.f; if (hit(px, py)) { pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px + 2.f, py, -PC_PI / 2.f); pEmitDir(PS_FG, PT_CrushBlock_P_Impact, px - 2.f, py, -PC_PI / 2.f); } } }
}
static Coro crushAttackSequence(int i) {
	co_await waitSeconds(0.4f); // StartShaking(0.4f)
	CrushData *c = &crd[ents[i].aux];
	if (!c->chill) c->canActivate = true;
	bool slowing = false; float speed = 0;
	for (;;) {
		c = &crd[ents[i].aux];
		Ent &e = ents[i];
		if (!c->chill) speed = approach(speed, 240.0f, 500.0f * DT);
		else if (slowing || tilesRect(e.l() + c->dirx * 256, e.t() + c->diry * 256, e.r() + c->dirx * 256, e.b() + c->diry * 256)) {
			speed = approach(speed, 24.0f, 500.0f * DT * 0.25f);
			if (!slowing) { slowing = true; Audio::EntSource(i * 8, ents[i].x + ents[i].w * 0.5f, ents[i].y + ents[i].h * 0.5f).Stop(); } // Alarm 0.5s: face "hurt", stop loop sfx (stopped at once here), TurnOffImages (presentation)
		} else speed = approach(speed, 240.0f, 500.0f * DT);
		bool flag = c->dirx == 0 ? crushMoveVCheck(i, speed * c->diry * DT) : crushMoveHCheck(i, speed * c->dirx * DT);
		if (ents[i].t() >= map.rooms[curRoom].bottom() + 32) { ents[i].removed = true; ents[i].collidable = false; co_return; }
		if (flag) break;
		if (sceneOnInterval(0.02f)) { // P_Crushing on the trailing face
			const Ent &t = ents[i]; float px, py, dir;
			if (c->dirx == 1) { px = (float)t.x + 1.f; py = prRange((float)t.y + 3.f, (float)t.b() - 3.f); dir = PC_PI; }
			else if (c->dirx == -1) { px = (float)t.r() - 1.f; py = prRange((float)t.y + 3.f, (float)t.b() - 3.f); dir = 0.f; }
			else if (c->diry == 1) { px = prRange((float)t.x + 3.f, (float)t.r() - 3.f); py = (float)t.y + 1.f; dir = -PC_PI / 2.f; }
			else { px = prRange((float)t.x + 3.f, (float)t.r() - 3.f); py = (float)t.b() - 1.f; dir = PC_PI / 2.f; }
			pEmitDir(PS_MID, PT_CrushBlock_P_Crushing, px, py, dir);
		}
		co_await waitFrame();
	}
	c = &crd[ents[i].aux];
	{ // FallingBlock fallingBlock = CollideFirst<FallingBlock>(Position + crushDir); Triggered = true
		Ent &e = ents[i];
		for (Ent &f : ents)
			if (&f != &e && !f.removed && f.collidable && f.type == E_FALLING && overlap(e.l() + c->dirx, e.t() + c->diry, e.r() + c->dirx, e.b() + c->diry, f.l(), f.t(), f.r(), f.b())) { f.triggered = true; break; }
	}
	crushImpactParticles(ents[i], c->dirx, c->diry);
	Audio::Play("event:/game/06_reflection/crushblock_impact", ents[i].x + ents[i].w * 0.5f, ents[i].y + ents[i].h * 0.5f);
	Audio::EntSource(i * 8, ents[i].x + ents[i].w * 0.5f, ents[i].y + ents[i].h * 0.5f).Stop(); // currentMoveLoopSfx end (+ removal after 0.5 s)
	c->dirx = c->diry = 0; // shake elided
	if (c->chill) co_return;
	Audio::EntSource(i * 8 + 1, ents[i].x + ents[i].w * 0.5f, ents[i].y + ents[i].h * 0.5f).Play("event:/game/06_reflection/crushblock_return_loop"); // returnLoopSfx
	co_await waitSeconds(0.4f);
	speed = 0; float waypointSfxDelay = 0.f;
	while (!crd[ents[i].aux].returnStack.empty()) {
		co_await waitFrame(); waypointSfxDelay -= DT;
		c = &crd[ents[i].aux];
		CrushMove ms = c->returnStack.back();
		speed = approach(speed, 60.0f, 160.0f * DT);
		Ent &e = ents[i];
		if (ms.dx != 0) solidMoveH(i, approach(e.x + e.remX, ms.fx, speed * DT) - (e.x + e.remX)); // MoveTowardsX
		if (ms.dy != 0) { Ent &f = ents[i]; solidMoveV(i, approach(f.y + f.remY, ms.fy, speed * DT) - (f.y + f.remY)); }
		Ent &g = ents[i];
		if ((ms.dx != 0 && g.x + g.remX != ms.fx) || (ms.dy != 0 && g.y + g.remY != ms.fy)) continue;
		speed = 0;
		c->returnStack.pop_back();
		{ float cxs = ents[i].x + ents[i].w * 0.5f, cys = ents[i].y + ents[i].h * 0.5f;
		  if (c->returnStack.empty()) { Audio::EntSource(i * 8 + 1, cxs, cys).Stop(); if (waypointSfxDelay <= 0.f) Audio::Play("event:/game/06_reflection/crushblock_rest", cxs, cys); }
		  else if (waypointSfxDelay <= 0.f) Audio::Play("event:/game/06_reflection/crushblock_rest_waypoint", cxs, cys);
		  waypointSfxDelay = 0.1f; }
		co_await waitSeconds(0.2f); // StartShaking(0.2f)
	}
}
static bool crushCanActivate(int i, int dx, int dy) {
	CrushData &c = crd[ents[i].aux];
	if (c.giant && dx <= 0) return false;
	if (c.canActivate && !(c.dirx == dx && c.diry == dy)) {
		if (dx != 0 && !c.canH) return false;
		if (dy != 0 && !c.canV) return false;
		return true;
	}
	return false;
}
static void crushAttack(int i, int dx, int dy) {
	CrushData &c = crd[ents[i].aux];
	c.dirx = dx; c.diry = dy;
	c.canActivate = false;
	coros[ents[i].co3].replace(crushAttackSequence(i));
	ents[i].remX = ents[i].remY = 0; // ClearRemainder
	crushActivateParticles(ents[i], dx, dy);
	{ float cxs = ents[i].x + ents[i].w * 0.5f, cys = ents[i].y + ents[i].h * 0.5f; Audio::Play("event:/game/06_reflection/crushblock_activate", cxs, cys); Audio::EntSource(i * 8, cxs, cys).Play("event:/game/06_reflection/crushblock_move_loop"); } // currentMoveLoopSfx (the "covert" FWAHAHA file name variant is not in the pack)
	bool flag = true;
	if (!c.returnStack.empty()) {
		CrushMove &m = c.returnStack.back();
		if ((m.dx == dx && m.dy == dy) || (m.dx == -dx && m.dy == -dy)) flag = false;
	}
	if (flag) c.returnStack.push_back({(float)ents[i].x, (float)ents[i].y, dx, dy}); // MoveState(Position, crushDir)
}
// CrushBlock.OnDashed: true = DashCollisionResults.Rebound (direction = the player's move direction)
bool crushDashed(int i, int dirx, int diry) {
	if (crushCanActivate(i, -dirx, -diry)) { crushAttack(i, -dirx, -diry); return true; }
	return false;
}
static void updateCrush(int i) {
	if (ents[i].co3 >= 0) coros[ents[i].co3].update();
}

// ------------------------------------------------------------------ AscendManager (SummitBackgroundManager) - ports Celeste/AscendManager.cs
// flags: bit0 intro_launch, bit1 dark; the Streaks/Clouds/Fader entities, fade, camera, HeightDisplay and wipes are presentation (M4);
// the CS07_Ascend cutscene (M3) is skipped. Calc.Random.ShakeVector uses a .NET Random with a fixed seed (Calc.Random is time-seeded in the game).
DotNetRandom ascendRnd; static bool ascendRndInit = false;
 // cutscenes/farewell.cpp
static Coro ascendRoutine(int i) {
	Player &p = player;
	bool introLaunch = ents[i].d.flags & 1, dark = (ents[i].d.flags >> 1) & 1;
	int index = ((ents[i].d.flags >> 2) & 0x3FF) - 1; bool ch9Ending = (ents[i].d.flags >> 12) & 1; // bit 12: Ch9Ending (convert.py)
	while (p.dead || p.y > ents[i].y) co_await waitFrame();
	if (index == 9) co_await waitSeconds(1.6f); // Routine: if (index == 9) yield return 1.6
	ascStreaksCreate(dark, true, 1.f); ascFade = 0.f; ascFader = 0.f; ascIndex = index; ascIntro = introLaunch; // Streaks (+ Clouds, invisible), Added before the flag and the launch pose
	sessFlags.insert("beginswap_" + std::to_string(index));
	p.spdX = p.spdY = 0; p.setState(StDummy); p.dummyGravity = false; p.dummyAutoAnimate = false;
	if (introLaunch) { ascFade = 1.f; if (dark) ascFadeSnapDark(1.f, 1.f); co_await waitSeconds(2.3f); } // FadeSnapTo(1), camera snap, yield 2.3
	else {
		float dur = dark ? 2.0f : 0.8f; // FadeTo(1, dur): fade = Approach(fade, target, dt / dur) until it reaches the target
		while ((ascFade = approach(ascFade, 1.0f, DT / dur)) != 1.0f) { if (dark) ascFadeSnapDark(ascFade, ascFade); co_await waitFrame(); } // FadeTo: FadeSnapTo(fade) every step, then FadeSnapTo(target)
		if (dark) ascFadeSnapDark(1.f, 1.f);
		if (ch9Ending) { fwFreeBirdStart(); for (;;) co_await waitFrame(); } // Ch9Ending: Level.Add(CS10_FreeBird), then the routine idles (cutscenes/farewell.cpp)
		if (!ents[i].d.tiles.empty()) { // cutscene != "": 0.25s, then CS07_Ascend(index, cutscene, dark) runs until it ends or is skipped
			co_await waitSeconds(0.25f);
			ascendKey.clear(); for (uint16_t ch : ents[i].d.tiles) ascendKey += (char)toupper((int)ch);
			ascendOx = p.x; ascendOy = p.y;
			ascendCs = 1; // Level.Add(cs)
			co_await waitFrame();
			while (ascendCs) co_await waitFrame();
		} else co_await waitSeconds(0.5f);
	}
	levelCanRetry = false;
	co_await waitSeconds(0.25f); // CanRetry = false; Sprite.Play("launch"); summit_flytonext; yield 0.25
	{
		if (!ascendRndInit) { ascendRnd.init(getenv("ASCEND_SEED") ? atoi(getenv("ASCEND_SEED")) : 1234); ascendRndInit = true; }
		int fromX = p.x; float fromY = (float)p.y;
		for (float t = 0.0f; t < 1.0f; t += DT / 1.0f) {
			float e = t < 0.5f ? 4.0f * t * t * t : 1.0f - powf(-2.0f * t + 2.0f, 3.0f) / 2.0f; // Ease.CubeInOut
			int sx = ascendRnd.next(3) - 1, sy = ascendRnd.next(3) - 1; // Calc.Random.ShakeVector()
			p.x = fromX + sx; p.y = (int)nearbyintf(fromY + 60.0f * e) + sy;
			co_await waitFrame();
		}
		{ // test hook (host only): the oracle's Calc.Random is time-seeded, so its final shake x is supplied: ASCEND_X (intro), ASCEND_XS="index=x,..."
			const char *env = introLaunch ? getenv("ASCEND_X") : nullptr;
			if (env) p.x = atoi(env);
			else if (const char *xs = getenv("ASCEND_XS")) { char key[16]; snprintf(key, sizeof key, "%d=", index); const char *f = strstr(xs, key); if (f) p.x = atoi(f + strlen(key)); }
		}
		fromX = p.x; fromY = (float)p.y;
		for (float t = 0.0f; t < 1.0f; t += DT / 0.5f) {
			float e = 1.0f - cosf(t * (float)M_PI / 2.0f); // Ease.SineIn
			float prevY = (float)p.y; p.y = (int)nearbyintf(fromY + -160.0f * e);
			ascFader = t >= 0.5f ? (t - 0.5f) * 2.f : 0.f; // Fader.Fade
			if (t == 0.f || (int)(prevY / 16.f) != (int)((float)p.y / 16.f)) speedRingSpawn((float)p.x, p.centerY(), -PC_PI / 2.f); // p == 0 || Calc.OnInterval(player.Y, y, 16): SpeedRing.Init(Center, Angle(0, -1))
			co_await waitFrame();
		}
	}
	levelCanRetry = true;
	p.y = map.rooms[curRoom].top();
	p.summitTargetX = (float)p.x; p.setState(StSummitLaunch);
	p.dummyGravity = true; p.dummyAutoAnimate = true;
	sessFlags.insert("bgswap_" + std::to_string(index));
	nextTransitionDuration = 0.05f;
}

// ------------------------------------------------------------------ BadelineBoost - ports Celeste/BadelineBoost.cs
// fx,fy = Position, counter = nodeIndex, flag = travelling, aux = holding the player, co3 = BoostRoutine, tw = travel Tween.
// Presentation (sprite follow, wiggle, stretch image, light/bloom, BadelineDummy, particles, audio, camera lock/zoom) is M3/M4.
static int bbNodeCount(const Ent &e) { return 1 + (int)e.d.tiles.size() / 2; }
static void bbNode(const Ent &e, int k, float *nx, float *ny) {
	if (k == 0) { *nx = (float)e.d.x; *ny = (float)e.d.y; }
	else { *nx = (float)(int16_t)e.d.tiles[(k - 1) * 2]; *ny = (float)(int16_t)e.d.tiles[(k - 1) * 2 + 1]; }
}
  // entities/render_sprites.cpp / entities/render_misc.cpp
static void bbTravel(int i, bool skip) { // the relocation Tween shared by the boost routine and Skip()
	Ent &e = ents[i];
	float fx = e.fx, fy = e.fy, tx, ty;
	bbNode(e, e.counter, &tx, &ty);
	float dx = tx - fx, dy = ty - fy;
	float dur = fminf(3.0f, sqrtf(dx * dx + dy * dy) / 320.0f);
	int tw = tweenAlloc();
	Tween &t = tweens[tw];
	t.init(TW_ONESHOT, easeSineInOut, dur, true);
	t.onUpdate = [i, fx, fy, tx, ty](Tween &tt) { ents[i].fx = fx + (tx - fx) * tt.eased; ents[i].fy = fy + (ty - fy) * tt.eased; if (tt.eased < 0.9f && sceneOnInterval(0.03f)) badelineBoostTrail(i); };
	t.onComplete = [i](Tween &) {
		Ent &b = ents[i];
		if (b.fx >= map.rooms[curRoom].right()) { b.removed = true; b.collidable = false; }
		else { b.flag = false; b.collidable = true; }
	};
	t.add(i);
	e.tw = tw;
	(void)skip;
}
  // cutscenes/farewell.cpp (CS10_FinalLaunch)
static Coro badelineBoostRoutine(int i) {
	Player &p = player;
	ents[i].aux = 1; ents[i].flag = true; ents[i].counter++;
	ents[i].collidable = false;
	bool finalBoost = ents[i].counter >= bbNodeCount(ents[i]);
	if (theoHolding()) playerDrop();
	p.setState(StDummy); p.dummyAutoAnimate = false; p.dummyGravity = false;
	if (p.maxD() > 1) p.dashes = 1; else p.refillDash();
	p.stamina = 110;
	p.spdX = p.spdY = 0;
	int num = sgn((float)p.x - ents[i].fx);
	if (num == 0) num = -1;
	p.facing = -num;
	float pfx = (float)p.x, pfy = (float)p.y;
	float ptx = ents[i].fx + (float)(num * 4), pty = ents[i].fy + -3.0f;
	for (float t = 0.0f; t < 1.0f; t += DT / 0.2f) {
		float vx = pfx + (ptx - pfx) * t, vy = pfy + (pty - pfy) * t;
		if (!p.dead) { float ex = p.x + p.remX; p.moveH(vx - ex, false); }
		if (!p.dead) { float ey = p.y + p.remY; p.moveV(vy - ey, false); }
		co_await waitFrame();
	}
	if (finalBoost) timeRate = 0.5f; // Engine.TimeRate (the zoom is presentation)
	co_await waitSeconds(0.1f);
	if (!p.dead) p.moveV(5.0f, false);
	co_await waitSeconds(0.1f);
	if (finalBoost && ((ents[i].d.flags >> 2) & 1)) { fwFinalLaunchStart((ents[i].d.flags >> 4) & 1); while (!fwFlBoostReleased()) co_await waitFrame(); } // finalCh9Boost: Scene.Add(CS10_FinalLaunch) (cutscenes/farewell.cpp); the boost's Active = false until its dialog ends
	// Alarm(0.15): Dashes++ when below Inventory.Dashes; the BadelineDummy leaves (presentation)
	ents[i].aux = 0; // holding = null
	if (!finalBoost) {
		p.badelineBoostLaunch(ents[i].fx);
		bbTravel(i, false);
	} else {
		freezeTimer = 0.1f; // Engine.FreezeTimer
		co_await waitFrame();
		p.summitTargetX = ents[i].fx; p.setState(StSummitLaunch);
		timeRate = 1.0f;
		camLockMode = CLM_None; lvCamOffX = 0.f; lvCamOffY = -16.f; // Finish(): CameraLockMode = None; CameraOffset = (0, -16)
		ents[i].removed = true; ents[i].collidable = false; // Finish(): RemoveSelf
	}
}
static void badelineBoostPlayerCollider(int i) {
	if (ents[i].co3 >= 0 && coros[ents[i].co3].active) return; // the running routine already set Collidable = false on its first step
	ents[i].co3 = coroAlloc();
	coros[ents[i].co3].start(badelineBoostRoutine(i));
}
static void updateBadelineBoost(int i) {
	Ent &e = ents[i];
	if (e.aux == 1 && !player.dead) { player.spdX = 0; player.spdY = 0; } // holding.Speed = Zero
	if (!e.flag && !player.dead && (e.d.flags & 2) && player.x - e.fx >= 100.0f && e.counter + 1 < bbNodeCount(e)) { // Skip()
		e.flag = true; e.counter++; e.collidable = false;
		bbTravel(i, true);
	}
	if (ents[i].co3 >= 0) coros[ents[i].co3].update();
	if (ents[i].tw >= 0) tweens[ents[i].tw].update();
}

// ------------------------------------------------------------------ Triggers (Player.Update: Trigger.OnEnter when the player first overlaps)
void applySpawnFacing(bool introNone) { // Player.Added: SpawnFacingTrigger, else face the room's centre when the intro is not None
	Player &p = player; const Room &r = map.rooms[curRoom];
	for (const Ent &e : ents) if (!e.removed && e.type == E_SPAWNTRIG && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h)) { p.facing = e.d.flags ? -1 : 1; return; }
	if (p.x > r.x + r.w / 2 && !introNone) p.facing = -1;
}
 // credits_flight.cpp
static void triggerEnter(int i) {
	Ent &e = ents[i]; const Room &r = map.rooms[curRoom];
	switch (e.type) {
	case E_RESPAWNTRIG: { // ChangeRespawnTrigger
		float tx = (e.d.nx != e.d.x || e.d.ny != e.d.y) ? (float)e.d.nx : e.x + e.w / 2.0f, ty = (e.d.nx != e.d.x || e.d.ny != e.d.y) ? (float)e.d.ny : e.y + e.h / 2.0f;
		int sx = (int)tx, sy = (int)ty;
		nearestSpawn(r, sx, sy, &sx, &sy); // Added: Target = GetSpawnPoint(Target)
		if (!solidPoint(sx, sy - 4) && (sx != respawnX || sy != respawnY)) { sess.hitCheckpoint = true; respawnX = sx; respawnY = sy; sessUpdateLevelStartDashes(); } // ChangeRespawnTrigger: HitCheckpoint, RespawnPoint, UpdateLevelStartDashes
		break;
	}
	case E_NOREFILLTRIG: noRefills = e.d.flags & 1; break;
	case E_OSHIROTRIG: // OshiroTrigger.OnEnter: queue the boss (state) or tell the running one to leave
		if (e.flag) oshiroPending = true;
		else for (Ent &o : ents) if (o.type == E_ANGRYOSHIRO && !o.removed) o.flag = true; // Leave(): the boss goes at the next wrap-around
		break;
	case E_EVENTTRIG: csEventTrigger(i); break;
	case E_RUMBLETRIG: rumbleTriggerEnter(i); break; // RumbleTrigger.OnEnter
	case E_MOONGLITCH: mgTriggerEnter(i); break; // MoonGlitchBackgroundTrigger.OnEnter (moonglitch.cpp)
	case E_BLACKHOLESTR: bhNextStrength(e.d.flags & 3); break; // BlackholeStrengthTrigger.OnEnter: Background.Get<BlackholeBG>()?.NextStrength
	case E_CREDITSTRIG: ccTriggerEntered(entString(e.d)); break; // CreditsTrigger.OnEnter: CS07_Credits.Instance.Event = Event
	case E_MINITEXTBOXTRIG: csMiniTextTrigger(i); break;
	case E_GOLDBERRYTRIG: game_log("golden berry collect trigger"); break; // GoldBerryCollectTrigger: empty Trigger subclass
	case E_CAMOFFTRIG: camOffsetTriggerEnter(e.d); break; // CameraOffsetTrigger.OnEnter
	case E_BIRDPATHTRIG: birdPathTriggerEnter(i); break; // BirdPathTrigger.OnEnter (flingbird.cpp)
	default: break;
	}
}
static void triggerStay(int i) { // Trigger.OnStay: every frame the player overlaps (after OnEnter)
	Ent &e = ents[i]; const Player &p = player;
	float cx = (p.left() + p.right()) / 2.0f, cy = (p.top() + p.bottom()) / 2.0f; // player.CenterX / CenterY
	if (e.type == E_CAMTARGETTRIG) camTargetTriggerStay(e.d, cx, cy);
	else if (e.type == E_CAMADVTRIG) camAdvanceTriggerStay(e.d, cx, cy);
	else if ((e.type == E_LIGHTFADE || e.type == E_BLOOMFADE) && e.d.tiles.size() < 4) { /* data made before the trigger values were converted: no effect */ }
	else if (e.type == E_LIGHTFADE) { // LightFadeTrigger.OnStay: Session.LightingAlphaAdd = From + (To - From) * Clamp(GetPositionLerp); Lighting.Alpha = BaseLightingAlpha + add
		float from = f32FromTiles(e.d, 0), to = f32FromTiles(e.d, 2);
		lightAdd = from + (to - from) * fmaxf(0.f, fminf(triggerPositionLerp(e.d, e.d.flags & 7, cx, cy), 1.f)); lightAlpha = baseLight() + lightAdd;
	} else if (e.type == E_BLOOMFADE) { // BloomFadeTrigger.OnStay: Session.BloomBaseAdd = From + (To - From) * Clamp(GetPositionLerp); Bloom.Base = AreaData.BloomBase + add
		float from = f32FromTiles(e.d, 0), to = f32FromTiles(e.d, 2);
		levelSetBloom(from + (to - from) * fmaxf(0.f, fminf(triggerPositionLerp(e.d, e.d.flags & 7, cx, cy), 1.f)));
	}
}
static void triggerLeave(int i) { // Trigger.OnLeave (e.triggered is already false = base.OnLeave's PlayerIsInside = false)
	Ent &e = ents[i];
	if (e.type != E_CAMTARGETTRIG && e.type != E_CAMADVTRIG) return;
	for (const Ent &o : ents) if (!o.removed && o.triggered && (o.type == E_CAMTARGETTRIG || o.type == E_CAMADVTRIG)) return; // another CameraTarget/AdvanceTarget trigger still has the player inside
	camAnchorLerpX = camAnchorLerpY = 0.f; // player.CameraAnchorLerp = Vector2.Zero
}
static bool isTriggerType(int t) { if (t == E_BIRDPATHTRIG) return true; return t == E_LIGHTFADE || t == E_BLOOMFADE || t == E_CAMTARGETTRIG || t == E_CAMADVTRIG || t == E_CAMOFFTRIG || t == E_CREDITSTRIG || t == E_RESPAWNTRIG || t == E_NOREFILLTRIG || t == E_OSHIROTRIG || t == E_EVENTTRIG || t == E_MINITEXTBOXTRIG || t == E_GOLDBERRYTRIG || t == E_RUMBLETRIG || t == E_MOONGLITCH || t == E_BLACKHOLESTR; }
bool berriesBlocked() { // Player.StrawberriesBlocked = CollideCheck<BlockField>(): no collection while the player overlaps a blockField
	const Player &p = player;
	for (const Ent &e : ents) if (!e.removed && e.type == E_BLOCKFIELD && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h)) return true;
	return false;
}
void playerTriggers() {
	Player &p = player;
	for (size_t i = 0; i < ents.size(); i++) {
		Ent &e = ents[i];
		if (e.removed || !isTriggerType(e.type)) continue;
		bool inside = overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h);
		if (inside) {
			if (!e.triggered) { e.triggered = true; triggerEnter((int)i); }
			triggerStay((int)i);
		} else if (e.triggered) { e.triggered = false; triggerLeave((int)i); }
	}
}
void playerCleanUpTriggers() { // Player.CleanUpTriggers
	for (size_t i = 0; i < ents.size(); i++) {
		Ent &e = ents[i];
		if (e.removed || !isTriggerType(e.type) || !e.triggered) continue;
		e.triggered = false; triggerLeave((int)i);
	}
}

// ------------------------------------------------------------------ Core mode (Level.CoreMode, CoreModeListener) and ClimbBlocker
// toggle: e.flag = iceMode, e.timer = cooldown; ice block / fire barrier: aux = index of the inner Solid (+2,+3, w-4, h-5); wall booster: flag = IceMode
bool climbBlockRect(int l, int t, int r, int b) { // ClimbBlocker.Check: blocking blockers whose (collidable) entity overlaps the rect
	for (const Ent &e : ents) {
		if (e.removed || !e.collidable) continue;
		bool blocking = e.type == E_BARRIER || (e.type == E_WALLBOOSTER && e.flag);
		if (blocking && overlap(l, t, r, b, e.x, e.y, e.x + e.w, e.y + e.h)) return true;
	}
	return false;
}
bool climbEdgeRect(int l, int t, int r, int b) { // ClimbBlocker.EdgeCheck: only edge blockers (InvisibleBarrier)
	for (const Ent &e : ents)
		if (!e.removed && e.collidable && e.type == E_BARRIER && overlap(l, t, r, b, e.x, e.y, e.x + e.w, e.y + e.h)) return true;
	return false;
}
bool wallBoosterAtP(int l, int t, int r, int b, int facing) {
	for (const Ent &e : ents)
		if (!e.removed && e.type == E_WALLBOOSTER && ((e.d.flags & 1) ? -1 : 1) == facing && overlap(l, t, r, b, e.x, e.y, e.x + e.w, e.y + e.h)) return true;
	return false;
}
static void bounceListener(Ent &e, int m);
static void coreModeSet(int m) { // Level.CoreMode setter -> CoreModeListener.OnChange
	if (coreMode == m) return;
	coreMode = m;
	for (Ent &e : ents) {
		if (e.removed) continue;
		switch (e.type) {
		case E_ICEBLOCK: case E_FIREBARRIER: {
			bool on = m == (e.type == E_ICEBLOCK ? 2 : 1);
			if (!on) { // OnChangeMode: Collidable = false -> P_Deactivate over the block
				float cxx = (float)e.x + (float)e.w * 0.5f, cyy = (float)e.y + (float)e.h * 0.5f;
				for (int a = 0; (float)a < (float)e.w; a += 4) for (int b = 0; (float)b < (float)e.h; b += 4) {
					float vx = (float)e.x + (float)(a + 2) + prRange(-2.f, 2.f), vy = (float)e.y + (float)(b + 2) + prRange(-2.f, 2.f);
					pEmitDir(PS_MID, e.type == E_ICEBLOCK ? PT_IceBlock_P_Deactivate : PT_FireBarrier_P_Deactivate, vx, vy, atan2f(vy - cyy, vx - cxx));
				}
			}
			e.collidable = on; if (e.aux >= 0) ents[e.aux].collidable = on;
			break;
		}
		case E_WALLBOOSTER: e.flag = (m == 2); break;
		case E_BUMPER: e.flag = (m == 1); break; // OnChangeMode: fireMode = mode == Hot
		case E_FIREBALL: e.flag = (m == 2); if (e.up) {} break; // OnChangeMode: iceMode = mode == Cold
		case E_COREMODETOGGLE: e.flag = (m == 2); break;
		case E_BOUNCEBLOCK: bounceListener(e, m); break;
		default: break;
		}
	}
}
void coreRoomLoaded() { // Added: inner solids and the initial CoreMode state
	size_t n = ents.size();
	for (size_t i = 0; i < n; i++) {
		Ent &e = ents[i];
		if (e.removed || (e.type != E_ICEBLOCK && e.type != E_FIREBARRIER)) continue;
		bool on = coreMode == (e.type == E_ICEBLOCK ? 2 : 1);
		Ent s{}; s.type = E_DECALSOLID; s.d.type = E_DECALSOLID; s.x = e.x + 2; s.y = e.y + 3; s.w = e.w - 4; s.h = e.h - 5; s.d.x = s.x; s.d.y = s.y; s.d.w = s.w; s.d.h = s.h; s.d.nx = s.d.ny = s.d.flags = 0;
		s.collidable = on; s.roomIdx = e.roomIdx; s.entIdx = (int)ents.size();
		e.collidable = on; e.aux = (int)ents.size();
		ents.push_back(s);
	}
	for (Ent &e : ents) {
		if (e.removed) continue;
		if (e.type == E_WALLBOOSTER) e.flag = (coreMode == 2) || (e.d.flags & 2);
		if (e.type == E_BUMPER) e.flag = (coreMode == 1); // Added: fireMode = Level.CoreMode == Hot
		if (e.type == E_COREMODETOGGLE) e.flag = (coreMode == 2);
	}
}
bool coreToggleUsable(const Ent &e) {
	bool onlyFire = e.d.flags & 1, onlyIce = e.d.flags & 2, ice = e.flag;
	if (!onlyFire || ice) return onlyIce ? !ice : true;
	return false;
}
static void coreToggleCollider(int i) {
	Ent &e = ents[i];
	if (coreToggleUsable(e) && e.timer <= 0) {
		coreModeSet(coreMode == 2 ? 1 : 2);
		if (e.d.flags & 4) sessCoreMode = coreMode;
		celesteFreeze(0.05f);
		ents[i].timer = 1.0f;
	}
}

// ------------------------------------------------------------------ FireBall - ports Celeste/FireBall.cs (fire in hot mode, ice in cold mode)
// side table fbd: nodes (position first), lengths, amount, index, offset, mult, notCoreMode. e: fx,fy Position, pct percent, speed, cx speedMult, flag iceMode, up = !broken
std::deque<FireData> fbd;
std::deque<BumperHit> bumperHits;
void clearFire() { fbd.clear(); bumperHits.clear(); }
static void fireBallPos(const FireData &f, float percent, float *ox, float *oy) { // GetPercentPosition
	int n = (int)f.nx.size();
	if (percent <= 0) { *ox = f.nx[0]; *oy = f.ny[0]; return; }
	if (percent >= 1) { *ox = f.nx[n - 1]; *oy = f.ny[n - 1]; return; }
	float total = f.len[n - 1], at = total * percent;
	int i = 0;
	while (i < n - 1 && !(f.len[i + 1] > at)) i++;
	float mn = f.len[i] / total, mx = f.len[i + 1] / total;
	float t = (percent - mn) / (mx - mn); t = t < 0 ? 0 : t > 1 ? 1 : t; // Calc.ClampedMap(percent, min, max)
	*ox = f.nx[i] + (f.nx[i + 1] - f.nx[i]) * t; *oy = f.ny[i] + (f.ny[i + 1] - f.ny[i]) * t;
}
static void fireBallInit(Ent &e, const FireData &f) {
	e.fx = e.cx = 0; e.up = true; e.flag = (coreMode == 2) || f.notCore; e.cx = e.flag ? 0.0f : 1.0f;
	e.speed = 60.0f / f.len[f.len.size() - 1] * f.mult;
	float p = f.index == 0 ? 0.0f : (float)f.index / (float)f.amount;
	p += 1.0f / (float)f.amount * f.offset;
	e.pct = fmodf(p, 1.0f);
	fireBallPos(f, e.pct, &e.fx, &e.fy);
	e.x = (int)floorf(e.fx - 6); e.y = (int)floorf(e.fy - 6); e.w = e.h = 12;
	e.collidable = true;
}
static FireData fireBallData(const EntData &d) {
	FireData f;
	f.nx.push_back((float)d.x); f.ny.push_back((float)d.y);
	for (size_t k = 0; k + 1 < d.tiles.size(); k += 2) { f.nx.push_back((float)(int16_t)d.tiles[k]); f.ny.push_back((float)(int16_t)d.tiles[k + 1]); }
	f.amount = d.flags & 0xFF; if (f.amount < 1) f.amount = 1; f.notCore = (d.flags >> 8) & 1;
	f.offset = d.w / 1000.0f; f.mult = d.h / 1000.0f;
	f.len.assign(f.nx.size(), 0.0f);
	for (size_t i = 1; i < f.len.size(); i++) { float dx = f.nx[i] - f.nx[i - 1], dy = f.ny[i] - f.ny[i - 1]; f.len[i] = f.len[i - 1] + sqrtf(dx * dx + dy * dy); }
	return f;
}
void fireBallRoomLoaded() { // index 0 adds the other balls in Added
	size_t n = ents.size();
	for (size_t i = 0; i < n; i++) {
		if (ents[i].removed || ents[i].type != E_FIREBALL || ents[i].counter != 0) continue;
		FireData base = fbd[ents[i].aux];
		for (int k = 1; k < base.amount; k++) {
			Ent b = ents[i]; FireData f = base; f.index = k;
			b.counter = k; b.aux = (int)fbd.size(); fbd.push_back(f);
			fireBallInit(b, f); b.roomIdx = ents[i].roomIdx; b.entIdx = (int)ents.size();
			ents.push_back(b);
		}
	}
}
static void updateFireBall(int i) {
	Ent &e = ents[i]; const FireData &f = fbd[e.aux];
	if (f.hitWiggler.Active) fbd[e.aux].hitWiggler.update();
	e.cx = approach(e.cx, e.flag ? 0.5f : 1.0f, 2.0f * DT);
	e.pct += e.speed * e.cx * DT;
	if (e.pct >= 1.0f) {
		e.pct = fmodf(e.pct, 1.0f);
		if (!e.up && !(f.nx.back() == f.nx[0] && f.ny.back() == f.ny[0])) { e.up = true; e.collidable = true; } // broken ball regrows when the path is not a loop
	}
	fireBallPos(f, e.pct, &e.fx, &e.fy);
	e.x = (int)floorf(e.fx - 6); e.y = (int)floorf(e.fy - 6);
	if (e.up && sceneOnInterval(e.flag ? 0.08f : 0.05f)) pEmitN(PS_BG, e.flag ? PT_FireBall_P_IceTrail : PT_FireBall_P_FireTrail, 1, e.fx, e.fy, 4.f, 4.f); // !broken: the trail behind the ball
}
static void fireBallColliders(int i, int hl, int ht, int hr, int hb) {
	Ent &e = ents[i]; Player &p = player;
	bool kill = false;
	if (rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy, 6)) { // OnPlayer
		if (!e.flag && e.up) kill = true;
		else if (e.flag && e.up && (float)hb > e.fy + 4) kill = true;
	}
	if (kill) {
		const bool was = p.dead;
		p.die(e.flag ? "iceball" : "fireball", true, p.x - e.fx, p.centerY() - e.fy);
		if (!was && p.dead) { // player.Die(direction) != null: hitDir = direction, hitWiggler.Start()
			FireData &f = fbd[e.aux]; const V2 d = safeNorm(playerCenter() - v2(e.fx, e.fy), 1.f);
			f.hitX = d.x; f.hitY = d.y; f.hitWiggler.start();
		}
		return;
	}
	// OnBounce: Hitbox(16, 6, -8, -3)
	if (overlap(hl, ht, hr, hb, (int)floorf(e.fx - 8), (int)floorf(e.fy - 3), (int)floorf(e.fx + 8), (int)floorf(e.fy + 3)) && e.flag && e.up && (float)hb <= e.fy + 4 && p.spdY >= 0) {
		e.up = false; e.collidable = false;
		p.bounce(floorf(e.fy - 2.0f)); // Player.Bounce((int)(Y - 2))
		pEmitN(PS_MID, PT_FireBall_P_IceBreak, 18, e.fx, e.fy, 6.f, 6.f);
	}
}

// ------------------------------------------------------------------ BounceBlock - ports Celeste/BounceBlock.cs (Core)
// states 0 Waiting, 1 WindingUp, 2 Bouncing, 3 BounceEnd, 4 Broken. Debris, particles, sprites, shaking and audio are presentation.
std::deque<BounceData> bbd;
// BounceBlock.BreakDebris / RespawnDebris (pooled entities, Depth 0): one rubble image per 8x8 cell, drawn with a black outline.
// BreakDebris flies off (fire: along the break direction at 120..200 px/s, ice: away from the centre at 20..40) and fades over Range(2, 3) = 2 s;
// RespawnDebris eases in (CubeIn) from 12 px outside the cell to the cell in 0.35 s while fading in.
struct BbDebris { float x, y, fromX, fromY, toX, toY, sx, sy, pct, dur; int sub; bool respawn; int addFrame; };
static std::vector<BbDebris> bbDebris;
static int bbRubble(bool ice) { // Calc.Random.Choose(GFX.Game.GetAtlasSubtextures(ice ? "objects/bumpblocknew/ice_rubble" : ".../fire_rubble"))
	static std::vector<int> fire, icev; static bool init = false;
	if (!init) { init = true; for (int k = 0; k < 100; k++) { char n[64];
		snprintf(n, sizeof n, "objects/BumpBlockNew/fire_rubble%02d", k); int s = findSub(n); if (s >= 0) fire.push_back(s); else if (k > 0) break; }
		for (int k = 0; k < 100; k++) { char n[64]; snprintf(n, sizeof n, "objects/BumpBlockNew/ice_rubble%02d", k); int s = findSub(n); if (s >= 0) icev.push_back(s); else if (k > 0) break; } }
	const std::vector<int> &v = ice ? icev : fire;
	return v.empty() ? -1 : v[prNext() % (unsigned)v.size()];
}
static int bbRandInt(int lo, int hi) { return lo + (int)(prNext() % (unsigned)(hi - lo)); } // Calc.Random.Range(int, int)
void bbDebrisUpdate() {
	for (size_t i = 0; i < bbDebris.size();) {
		BbDebris &d = bbDebris[i];
		if (d.addFrame == frameCounter) { i++; continue; } // added this frame: its first Update is the next one
		bool done = false;
		if (d.respawn) { // RespawnDebris.Update
			if (d.pct > 1.f) done = true;
			else { d.pct += DT / d.dur; float e = easeCubeIn(d.pct); d.x = d.fromX + (d.toX - d.fromX) * e; d.y = d.fromY + (d.toY - d.fromY) * e; }
		} else { // BreakDebris.Update
			if (d.pct >= 1.f) done = true;
			else { d.x += d.sx * DT; d.y += d.sy * DT; d.sx = approach(d.sx, 0.f, 180.f * DT); d.sy += 200.f * DT; d.pct += DT / d.dur; }
		}
		if (done) bbDebris.erase(bbDebris.begin() + (long)i); else i++;
	}
}
void bbDebrisRender(float cx, float cy) { // sprite.DrawOutline(Black) + the image, Color = White * (respawn ? percent : 1 - percent)
	for (const BbDebris &d : bbDebris) {
		if (d.sub < 0) continue;
		const Sub &u = subs[(size_t)d.sub]; float a = fminf(fmaxf(d.respawn ? d.pct : 1.f - d.pct, 0.f), 1.f);
		float x = floorf(d.x - cx), y = floorf(d.y - cy);
		for (int ox = -1; ox <= 1; ox++) for (int oy = -1; oy <= 1; oy++) if (ox || oy) drawSub(d.sub, x + (float)ox, y + (float)oy, u.w * 0.5f, u.h * 0.5f, 1, 1, 0x000000FFu);
		plat_alpha = a; drawSub(d.sub, x, y, u.w * 0.5f, u.h * 0.5f); plat_alpha = 1.f;
	}
}
void clearBounce() { bbd.clear(); bbDebris.clear(); }
static void bounceListener(Ent &e, int m) { bbd[e.aux].iceNext = (m == 2); } // OnChangeMode
static void vnormalize(float &x, float &y) { float f = 1.0f / (float)sqrt((double)(x * x + y * y)); x *= f; y *= f; } // Vector2.Normalize (FNA)
static void vsafe(float &x, float &y, float length) { if (x == 0 && y == 0) { x = y = 0; return; } vnormalize(x, y); x *= length; y *= length; } // SafeNormalize(length)
static void bbMoveH(int i, float amt, float lift) { Ent &e = ents[i]; e.liftX = lift; e.remX += amt; int n = roundEven(e.remX); if (n) { e.remX -= n; solidMoveHExact(i, n); } }
static void bbMoveV(int i, float amt, float lift) { Ent &e = ents[i]; e.liftY = lift; e.remY += amt; int n = roundEven(e.remY); if (n) { e.remY -= n; solidMoveVExact(i, n); } }
void bbMoveTo(int i, float tx, float ty, float lx, float ly) { // Platform.MoveTo(position, liftSpeed)
	bbMoveH(i, tx - (ents[i].x + ents[i].remX), lx);
	bbMoveV(i, ty - (ents[i].y + ents[i].remY), ly);
}
bool bbPlayerAt(const Ent &e, int dx, int dy) { const Player &p = player; return !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x + dx, e.y + dy, e.x + e.w + dx, e.y + e.h + dy); }
static bool bbWindUpPlayer(const Ent &e) { // WindUpPlayerCheck
	const Player &p = player;
	bool found = bbPlayerAt(e, 0, -1);
	if (found && p.spdY < 0) found = false;
	if (!found) {
		found = bbPlayerAt(e, 1, 0);
		if (!found || p.state != StClimb || p.facing != -1) {
			found = bbPlayerAt(e, -1, 0);
			if (!found || p.state != StClimb || p.facing != 1) found = false;
		}
	}
	return found;
}
static void bbBreak(int i) {
	Ent &e = ents[i]; BounceData &b = bbd[e.aux];
	b.state = 4; e.collidable = false; b.respawnTimer = 1.6f;
	if (!b.ice) Audio::Play("event:/game/09_core/bounceblock_break", e.x + e.w * 0.5f, e.y + e.h * 0.5f);
	{ // BounceBlock.Break: a BreakDebris per 8x8 cell, then the burst of P_FireBreak / P_IceBreak
		float num = atan2f(b.debY, b.debX), cx = (float)e.x + (float)e.w * 0.5f, cy = (float)e.y + (float)e.h * 0.5f;
		for (int ci = 0; (float)ci < (float)e.w; ci += 8) for (int cj = 0; (float)cj < (float)e.h; cj += 8) {
			float px = (float)e.x + (float)ci + 4.f, py = (float)e.y + (float)cj + 4.f, dx = b.ice ? px - cx : b.debX, dy = b.ice ? py - cy : b.debY; // direction: debrisDirection, or (cell - center).SafeNormalize() on ice
			if (!b.ice && dx == 0.f && dy == 0.f) dy = 1.f; // the default (0, 1)
			BbDebris d{}; d.sub = bbRubble(b.ice); d.x = px; d.y = py;
			float ang = atan2f(dy, dx) + prRange(-0.1f, 0.1f), sp = (float)(b.ice ? bbRandInt(20, 40) : bbRandInt(120, 200));
			d.sx = cosf(ang) * sp; d.sy = sinf(ang) * sp; d.dur = (float)bbRandInt(2, 3); d.addFrame = frameCounter;
			bbDebris.push_back(d);
		}
		for (int k = 0; (float)k < (float)e.w; k += 4) for (int l = 0; (float)l < (float)e.h; l += 4) {
			float vx = (float)e.x + (float)(2 + k) + prRange(-1.f, 1.f), vy = (float)e.y + (float)(2 + l) + prRange(-1.f, 1.f);
			pEmitDir(PS_MID, b.ice ? PT_BounceBlock_P_IceBreak : PT_BounceBlock_P_FireBreak, vx, vy, b.ice ? atan2f(vy - cy, vx - cx) : num);
		}
	}
	for (Ent &s : ents) if (s.attached == i && !s.removed) s.collidable = false; // DisableStaticMovers
}
static void bbApproach(float ex, float ey, float tx, float ty, float m, float *vx, float *vy) { // Calc.Approach(Vector2, Vector2, maxMove)
	*vx = ex; *vy = ey;
	if (m == 0 || (ex == tx && ey == ty)) return;
	float dx = tx - ex, dy = ty - ey;
	if ((float)sqrt((double)(dx * dx + dy * dy)) < m) { *vx = tx; *vy = ty; return; }
	vnormalize(dx, dy); *vx = ex + dx * m; *vy = ey + dy * m;
}
static void updateBounceBlock(int i) {
	Ent &e = ents[i]; BounceData &b = bbd[e.aux];
	auto checkMode = [&]() { if (b.iceNext != b.ice) b.ice = b.iceNext; };
	b.reappearFlash = approach(b.reappearFlash, 0.f, DT * 8.f);
	if (b.reformTimer > 0) { b.reformTimer -= DT; if (b.reformTimer <= 0) { b.reappearFlash = 0.6f; // Alarm: reformed, reappearFlash = 0.6, EnableStaticMovers + ReformParticles
		for (Ent &s : ents) if (s.attached == i && !s.removed) s.collidable = true;
		for (int k = 0; (float)k < (float)e.w; k += 4) {
			pEmitDir(PS_MID, PT_BounceBlock_P_Reform, (float)e.x + 2.f + (float)k + floorf(prRange(-1.f, 1.f)), (float)e.y, -PC_PI / 2.f);
			pEmitDir(PS_MID, PT_BounceBlock_P_Reform, (float)e.x + 2.f + (float)k + floorf(prRange(-1.f, 1.f)), (float)e.b() - 1.f, PC_PI / 2.f);
		}
		for (int k = 0; (float)k < (float)e.h; k += 4) {
			pEmitDir(PS_MID, PT_BounceBlock_P_Reform, (float)e.x, (float)e.y + 2.f + (float)k + floorf(prRange(-1.f, 1.f)), PC_PI);
			pEmitDir(PS_MID, PT_BounceBlock_P_Reform, (float)e.r() - 1.f, (float)e.y + 2.f + (float)k + floorf(prRange(-1.f, 1.f)), 0.f);
		}
	} }
	if (b.state == 0) {
		checkMode();
		b.moveSpeed = approach(b.moveSpeed, 100.0f, 400.0f * DT);
		float ex = e.x + e.remX, ey = e.y + e.remY, vx, vy;
		bbApproach(ex, ey, (float)e.startX, (float)e.startY, b.moveSpeed * DT, &vx, &vy);
		float lx = vx - ex, ly = vy - ey; vsafe(lx, ly, b.moveSpeed); lx *= 0.75f;
		bbMoveTo(i, vx, vy, lx, ly);
		b.windUpProgress = approach(b.windUpProgress, 0.0f, 1.0f * DT);
		if (bbWindUpPlayer(ents[i])) {
			b.moveSpeed = 80; b.windUpStartTimer = 0;
			if (b.ice) { b.bdx = 0; b.bdy = -1; }
			else { float dx = player.x - (ents[i].x + ents[i].w / 2.0f), dy = player.centerY() - (ents[i].y + ents[i].h / 2.0f); vsafe(dx, dy, 1.0f); b.bdx = dx; b.bdy = dy; }
			Audio::Play(b.ice ? "event:/game/09_core/iceblock_touch" : "event:/game/09_core/bounceblock_touch", ents[i].x + ents[i].w * 0.5f, ents[i].y + ents[i].h * 0.5f);
			b.state = 1;
		}
	} else if (b.state == 1) {
		if (bbWindUpPlayer(e)) {
			if (b.ice) { b.bdx = 0; b.bdy = -1; }
			else { float dx = player.x - (e.x + e.w / 2.0f), dy = player.centerY() - (e.y + e.h / 2.0f); vsafe(dx, dy, 1.0f); b.bdx = dx; b.bdy = dy; }
		}
		if (b.windUpStartTimer > 0) { b.windUpStartTimer -= DT; b.windUpProgress = approach(b.windUpProgress, 0.0f, 1.0f * DT); return; }
		b.moveSpeed = approach(b.moveSpeed, b.ice ? 35.0f : 40.0f, 600.0f * DT);
		float mult = b.ice ? 0.333f : 1.0f;
		float tx = e.startX - b.bdx * (b.ice ? 16.0f : 10.0f), ty = e.startY - b.bdy * (b.ice ? 16.0f : 10.0f);
		float ex = e.x + e.remX, ey = e.y + e.remY, vx, vy;
		bbApproach(ex, ey, tx, ty, b.moveSpeed * mult * DT, &vx, &vy);
		float lx = vx - ex, ly = vy - ey; vsafe(lx, ly, b.moveSpeed * mult); lx *= 0.75f;
		bbMoveTo(i, vx, vy, lx, ly);
		Ent &f = ents[i]; float cx = f.x + f.remX - tx, cy = f.y + f.remY - ty; float d2 = cx * cx + cy * cy, dist = (float)sqrt((double)d2);
		b.windUpProgress = fminf(fmaxf((dist - 16.0f) / (2.0f - 16.0f), 0.0f), 1.0f); // Calc.ClampedMap(dist, 16, 2)
		if (d2 <= 2.0f) { if (b.ice) bbBreak(i); else b.state = 2; b.moveSpeed = 0; }
	} else if (b.state == 2) {
		b.moveSpeed = approach(b.moveSpeed, 140.0f, 800.0f * DT);
		float tx = e.startX + b.bdx * 24.0f, ty = e.startY + b.bdy * 24.0f;
		float ex = e.x + e.remX, ey = e.y + e.remY, vx, vy;
		bbApproach(ex, ey, tx, ty, b.moveSpeed * DT, &vx, &vy);
		float lx = vx - ex, ly = vy - ey; vsafe(lx, ly, fminf(b.moveSpeed * 3.0f, 200.0f)); lx *= 0.75f;
		b.liftX = lx; b.liftY = ly;
		bbMoveTo(i, vx, vy, lx, ly);
		b.windUpProgress = 1.0f;
		Ent &f = ents[i];
		if ((f.x + f.remX == tx && f.y + f.remY == ty) || (!b.ice && !bbWindUpPlayer(f))) {
			float dx = tx - e.startX, dy = ty - e.startY; vsafe(dx, dy, 1.0f); b.debX = dx; b.debY = dy;
			b.state = 3; b.moveSpeed = 0; b.bounceEndTimer = 0.05f;
			if (bbWindUpPlayer(f)) { Player &p = player; p.setState(StNormal); p.spdX = b.liftX; p.spdY = b.liftY; p.jumpGraceTimer = 0.1f; } // ShakeOffPlayer
		}
	} else if (b.state == 3) {
		b.bounceEndTimer -= DT;
		if (b.bounceEndTimer <= 0) bbBreak(i);
	} else if (b.state == 4) {
		if (b.respawnTimer > 0) { b.respawnTimer -= DT; return; }
		int ox = e.x, oy = e.y;
		e.x = e.startX; e.y = e.startY;
		bool actor = !player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), e.x, e.y, e.x + e.w, e.y + e.h);
		if (!actor && !solidAny(e.l(), e.t(), e.r(), e.b(), i)) {
			checkMode();
			Audio::Play(b.ice ? "event:/game/09_core/iceblock_reappear" : "event:/game/09_core/bounceblock_reappear", e.x + e.w * 0.5f, e.y + e.h * 0.5f);
			for (int ci = 0; (float)ci < (float)e.w; ci += 8) for (int cj = 0; (float)cj < (float)e.h; cj += 8) { // RespawnDebris per cell, from 12 px out
				float tx = (float)e.x + (float)ci + 4.f, ty = (float)e.y + (float)cj + 4.f, dx = tx - ((float)e.x + (float)e.w * 0.5f), dy = ty - ((float)e.y + (float)e.h * 0.5f);
				float l = sqrtf(dx * dx + dy * dy); if (l > 0.f) { dx /= l; dy /= l; } else dx = dy = 0.f; // SafeNormalize
				BbDebris d{}; d.sub = bbRubble(b.ice); d.respawn = true; d.fromX = d.x = tx + dx * 12.f; d.fromY = d.y = ty + dy * 12.f; d.toX = tx; d.toY = ty; d.dur = 0.35f; d.addFrame = frameCounter;
				bbDebris.push_back(d);
			}
			moveStatic(i, e.x - ox, e.y - oy);
			e.collidable = true; b.state = 0; b.reformTimer = 0.35f;
		} else { e.x = ox; e.y = oy; }
	}
}

// ------------------------------------------------------------------ RisingLava - ports Celeste/RisingLava.cs
// fx,fy = Position (X follows Camera.X, Y rises), flag = iceMode, up = waiting, timer = delay, pct = lerp (colour, presentation), counter bit0 = intro
static void lavaInit(Ent &e) {
	const Room &r = map.rooms[curRoom];
	e.fx = (float)(r.left() - 10); e.fy = (float)(r.bottom() + 16);
	e.flag = sessCoreMode == 2; e.w = 340; e.h = 120; e.timer = 0; e.up = false;
	e.counter = e.d.flags & 1;
	if (e.counter) e.up = true; // Awake: intro waits
	else if (player.justRespawned) e.up = true;
	e.x = (int)floorf(e.fx); e.y = (int)floorf(e.fy);
}
// Entity.Awake sees Player.JustRespawned; the port sets the flag after the room entities are created
void respawnFlagSet() { sandwichRespawned(); for (Ent &e : ents) if (!e.removed && e.type == E_RISINGLAVA && !(e.d.flags & 1)) e.up = true; }
static void updateRisingLava(int i) {
	Ent &e = ents[i]; Player &p = player;
	bool intro = e.counter;
	e.timer -= DT;
	e.fx = camX;
	if (e.pause > 0.f) { e.pause = fmaxf(e.pause - DT, 0.f); e.fy = lerpf(e.cx, e.cy, easeCubeOut(1.f - e.pause / 0.4f)); } // the Invincible bounce's Tween.Set(0.4, CubeOut): Y from -> from + 48
	if (e.up) { // waiting
		if (!intro && !p.dead && p.justRespawned) e.fy = approach(e.fy, (float)p.y + 32.0f, 32.0f * DT);
		if ((!e.flag || !intro) && (p.dead || !p.justRespawned)) e.up = false;
	} else {
		float camBottom = camY + 180.0f - 12.0f;
		if (e.fy > camBottom + 96.0f) e.fy = camBottom + 96.0f;
		float num;
		if (!(e.fy > camBottom)) { float t = fminf(fmaxf((camBottom - e.fy) / 32.0f, 0.0f), 1.0f); num = t * (0.5f - 1.0f) + 1.0f; }
		else { float t = fminf(fmaxf((e.fy - camBottom) / 96.0f, 0.0f), 1.0f); num = t * (2.0f - 1.0f) + 1.0f; }
		if (e.timer <= 0) e.fy += -30.0f * num * DT;
	}
	e.x = (int)floorf(e.fx); e.y = (int)floorf(e.fy);
}
static void lavaColliders(int i, int hl, int ht, int hr, int hb) {
	Ent &e = ents[i];
	if ((float)hr > e.fx && (float)hb > e.fy && (float)hl < e.fx + 340.0f && (float)ht < e.fy + 120.0f && !player.dead) {
		if (assists().Invincible) { // RisingLava.OnPlayer: bounce the player up and lower the lava
			if (e.timer <= 0.f) { e.cx = e.fy; e.cy = e.fy + 48.f; player.spdY = -200.f; player.refillDash(); e.pause = 0.4f; e.timer = 0.5f; Audio::Play("event:/game/general/assist_screenbottom", (float)player.x, (float)player.y); }
		} else player.die("lava"); // Die(-UnitY)
	}
}

static void updateTrigSpikes(int i);
// Player.OnGround(): solids only, and only when not moving up; the collider is tested 1px below the (float) position
static bool npcOnGround() {
	const Player &p = player;
	if (p.spdY < 0) return false;
	int py = (int)ceilf((float)p.y + p.remY + 1.0f);
	return p.collideAt(p.x - 1, py) || p.collideAt(p.x, py) || p.collideAt(p.x + 1, py);
}
void updateNewEntity(int i) {
	Ent &e = ents[i];
	const Player &p = player;
	bool inside = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.l(), e.t(), e.r(), e.b());
	switch (e.type) {
	case E_RESORTMIRROR: resortMirrorUpdate(i); break; // cutscenes/ch3_ch4.cpp
	case E_MIRROR: mirrorUpdate(i); break; // cutscenes/ch0_ch2.cpp: DreamMirror.Update + InteractRoutine -> CS02_Mirror
	case E_TOUCHSWITCH: // activated by the player collider; gates poll it
		if (e.flag && allSwitchesOn()) { // Update: Switch.Finished
			if (e.timer2 > 0.1f) { e.timer2 -= 2.f * DT; if (e.timer2 <= 0.1f) e.timer2 = 0.1f; } // icon.Rate eases down, then the fire starts
			else if (sceneOnInterval(0.03f)) { float a = prFloat() * 6.2831855f; pEmit(PS_BG, PT_TouchSwitch_P_Fire, (float)e.x + cosf(a) * 5.f, (float)e.y + 1.f + sinf(a) * 5.f); }
		}
		break;
	case E_LOCKBLOCK: entSprs[(size_t)e.cy].update(); lockBlockAppearTick(e); updateLockBlock(i); break;
	case E_CSNPC: // NPC03_Oshiro_Hallway1: the cutscene starts once the player passes x - 60 (the player takes the dummy state a frame later)
		if (e.d.flags >= CS_KINDS) break; // unported cutscene NPC (M3): inert until its Cinematic is ported
		if (e.d.flags == CS_THEOMIRROR) break; // NPC05_Theo_Mirror + CS05_TheoInMirror run from cutscenes/ch5.cpp
		if (e.d.flags == CS_GRANNY) break; // NPC04_Granny + CS04_Granny run from cutscenes/ch3_ch4.cpp
		if (e.d.flags == CS_THEOESC) break; // NPC03_Theo_Escaping + CS03_TheoEscape run from cutscenes/ch3_ch4.cpp
		if (e.d.flags == CS_BREAKDOWN) break; // NPC03_Oshiro_Breakdown + CS03_OshiroBreakdown run from cutscenes/ch3_ch4.cpp
		if (e.d.flags == CS_HALL1 || e.d.flags == CS_HALL2) break; // NPC03_Oshiro_Hallway1/2 + CS03_OshiroHallway1/2 run from cutscenes/ch3_ch4.cpp
		if (e.d.flags == 22 || e.d.flags == 24) break; // NPC07X_Granny_Ending / NPC09_Granny_Inside run from cutscenes/grannies.cpp
		if (e.d.flags == 19) break; // granny_00_house: NPC00_Granny/CS00_Granny run from cutscenes/ch0_ch2.cpp
		if (e.d.flags == CS_SUITE || e.d.flags == CS_ROOF || e.d.flags == CS_CAMPFIRE) break; // started by the room load
		if (e.d.flags == CS_GRANNY09OUT) { // NPC09_Granny_Outside: player.X > base.X - 48f -> StartCutscene + TalkRoutine (State 11, wait OnGround, DummyWalkToExact((int)base.X - 16), 0.5s, ZoomTo, textbox APP_OLDLADY_A)
			if (!e.flag && !p.dead && p.x + p.remX > (float)e.x - 48.0f) { e.flag = true; csNpc = e.d.flags; goutTarget = e.x - 16; goutStage = 0; goutTimer = 0; game_log("npc cutscene %d", csNpc); } // Add(new Coroutine(...)): its first MoveNext runs the frame after
			else if (e.flag && csNpc == CS_GRANNY09OUT) {
				if (goutStage == 0) { player.setState(StDummy); goutStage = npcOnGround() ? 2 : 1; } // TalkRoutine: State = 11; while (!OnGround()): an already-grounded player pushes the walk in this same MoveNext
				else if (goutStage == 1) { if (npcOnGround()) goutStage = 2; } // the OnGround MoveNext follows the nested enumerator: its first step comes one frame later
				else if (goutStage == 2 || goutStage == 3) { // DummyWalkToExact: Facing is latched when the walk starts; the loop exits at (int)X == target or a solid 1px ahead; then Speed.X = 0, DummyMoving = false
					float ex = player.x + player.remX;
					if (goutStage == 2) goutFacing = sgn((float)goutTarget - ex);
					if (player.x != goutTarget && !player.collideAt(player.x + goutFacing, player.y) && ex != (float)goutTarget) { player.dummyMoving = true; player.spdX = approach(player.spdX, sgn((float)goutTarget - ex) * 64.0f, 1000 * DT); goutStage = 3; }
					else { player.spdX = 0; player.dummyMoving = false; goutStage = 4; }
				}
				else if (goutStage == 4) { goutTimer += DT; if (goutTimer >= 1.0f) goutStage = 5; } // yield 0.5f then ZoomTo(0.5f): presentation, invisible in the oracle rows
			}
			break;
		}
		if (!e.flag && !p.dead && (e.d.flags == CS_BREAKDOWN ? p.x <= map.rooms[curRoom].left() + 320 : p.x > e.x - (e.d.flags == CS_THEOESC ? 100 : e.d.flags == CS_GRANNY ? 40 : e.d.flags == CS_THEOMIRROR ? 64 : 60))) { e.flag = true; csNpc = e.d.flags; csPending = 1; if (e.d.flags == CS_THEOMIRROR) { dwNext = true; dwTarget = e.x - 16; } game_log("npc cutscene %d", csNpc); }
		break;
	case E_TALKNPC: break; // NPC03_Oshiro_Lobby + CS03_OshiroLobby run from cutscenes/ch3_ch4.cpp
	case E_OSHIRODOOR: oshiroDoorUpdate(i); break; // cutscenes/ch3_ch4.cpp
	case E_CLUTTERNPC: break; // NPC03_Oshiro_Cluttter + CS03_OshiroClutter run from cutscenes/ch3_ch4.cpp
	case E_MOVEBLOCK: updateMoveBlock(i); break;
	case E_SWAPBLOCK: updateSwapBlock(i); break;
	case E_GONDOLA: gondolaUpdate(i); break;
	case E_CASSITEM:
		if (e.cy >= 0.f && e.cy < (float)entSprs.size()) { // hover = SineWave(0.5): sprite.Y = f * 2
			Sprite &sp = entSprs[(size_t)e.cy]; sp.update();
			e.pct = fmodf(e.pct + (float)M_PI * 2 * 0.5f * DT, (float)M_PI * 2); sp.py = sinf(e.pct) * 2.f;
		}
		if (sceneOnInterval(0.1f)) pEmitN(PS_MID, PT_Cassette_P_Shine, 1, (float)e.x, (float)e.y, 12.f, 10.f); break; // Update: P_Shine while not collecting
	case E_CRUSHBLOCK: updateCrush(i); break;
	case E_BADELINEBOOST: updateBadelineBoost(i); break;
	case E_SUMMITCLOUD: summitCloudUpdate(i); break;
	case E_SUMMITGEM: summitGemUpdate(i); break;            // 7A: smash routine + gem animation
	case E_SUMMITGEMMGR: summitGemMgrUpdate(i); break;      // 7A: unlock scan + the six slot gems
	case E_RIDGEGATE: ridgeGateUpdate(i); break;             // 4A: EnterSequence slide-in
	case E_SUMMITCHECKPOINT: summitCheckpointUpdate(i); break; // 7A: activate on ground-touch
	case E_TRAPDOOR: trapdoorUpdate(i); break; // Sprite + OpenFromBottom
	case E_COVERUPWALL: break; // static overlay (depth -13000), nothing to update
	case E_PICOCONSOLE: pcUpdate(i); break; // PicoConsole (pico8_console.cpp)
	case E_PAYPHONE: payphoneUpdate(i); break; // sprite anim + idle lamp flicker (presentation)
	case E_FINALBOSS: fbUpdate(i); break;
	case E_HEARTGEMDOOR: hgdUpdate(i); break;
	case E_DOOR: doorUpdate(i); break;
	case E_WHITEBLOCK: wbUpdate(i); break;
	case E_TOWERVIEWER: lookoutUpdate(i); break;
	case E_COREMESSAGE: coreMessageUpdate(i); break;
	case E_CHECKPOINT: checkpointUpdate(i); break;                    // 6A: the Badeline boss
	case E_BOSSSHOT: fbShotUpdate(i); break;
	case E_BOSSBEAM: fbBeamUpdate(i); break;
	case E_BOSSMOVINGBLOCK: fbMovingUpdate(i); break;        // E_BOSSFALLINGBLOCK falls via updateFalling (game.cpp)
	case E_COREMODETOGGLE: if (e.timer > 0) e.timer -= DT; break;
	case E_FIREBALL: updateFireBall(i); break;
	case E_LIGHTNING: updateLightning(i); break; // lightning.cpp
	case E_RUMBLETRIG: rumbleUpdate(i); break; // rumble.cpp
	case E_BREAKERBOX: breakerUpdate(i); break; // breakerbox.cpp
	case E_FLOATY: floatyUpdate(i); break; // floaty.cpp
	case E_GLIDER: gliderUpdate(i); break; // glider.cpp
	case E_PUFFER: pufferUpdate(i); break; // puffer.cpp
	case E_MOONCREATURE: moonUpdate(i); break; // mooncreature.cpp
	case E_POWERNUM: powerNumUpdate(i); break;
	case E_PBBILLBOARD: pbUpdate(i); break; // playback.cpp
	case E_KEVINSPC: kpcUpdate(i); break;
	case E_WAVEDASHMACHINE: wdmUpdate(i); break;
	case E_DETACHTRIG: detachUpdate(i); break;
	case E_PBTUTORIAL: pgUpdate(i); break; // playbackghost.cpp
	case E_FLINGBIRD: flingBirdUpdate(i); break; // flingbird.cpp
	case E_BIRDPATH: birdPathUpdate(i); break;
	case E_FLINGBIRDINTRO: flingIntroUpdate(i); break;
	case E_TRIGSPIKEU: case E_TRIGSPIKED: case E_TRIGSPIKEL: case E_TRIGSPIKER: updateTrigSpikes(i); break;
	case E_RISINGLAVA: updateRisingLava(i); break;
	case E_BOUNCEBLOCK: updateBounceBlock(i); break;
	case E_SUMMITBG: if (ents[i].co3 >= 0) coros[ents[i].co3].update(); break; // AscendManager's Coroutine
	case E_CASSETTE: updateCassetteBlock(i); break;
	case E_PORTAL: updatePortal(i); break;
	case E_SEEKER: updateSeeker(i); break;
	case E_PLAYERSEEKER: updatePlayerSeeker(i); break;
	case E_SEEKERSTATUE: updateSeekerStatue(i); break;
	case E_EYESHOCK: updateEyeShockwave(i); break;
	case E_THEOPEDESTAL: updateTheoPedestal(i); break; // pins the frozen crystal; OnDashCollide frees it
	case E_BIGEYEBALL: updateBigEyeball(i); break; // burst coroutine (co2) after the crystal hits it
	case E_TORCH: decoTorchUpdate(i); break;
	case E_HANGINGLAMP: decoHangingLampUpdate(i); break;
	case E_LANTERN: decoResortLanternUpdate(i); break;
	case E_LIGHTBEAM: decoLightBeamUpdate(i); break;
	case E_HEARTSTATUE: decoHeartStatueUpdate(i); break;
	case E_COBWEB: decoCobwebUpdate(i); break;
	case E_CLOTHESLINE: case E_CLIFFFLAG: decoFlaglineUpdate(i); break;
	case E_CLIFFSIDEFLAG: decoCliffsideFlagUpdate(i); break;
	case E_BIGWATERFALL: decoBigWaterfallUpdate(i); break;
	case E_WATERFALL: decoWaterfallUpdate(i); break;
	case E_FLUTTERBIRD: decoFlutterBirdUpdate(i); break;
	case E_FLOATING_DEBRIS: decoFloatingDebrisUpdate(i); break;
	case E_FOREGROUND_DEBRIS: decoForegroundDebrisUpdate(i); break;
	case E_SEEKERBARRIER: case E_CRACKED: case E_THEO: case E_BONFIRE: case E_PLATEAU: break;
	case E_TEMPLEEYE: if (e.flag != (e.counter != 0)) { e.removed = true; e.collidable = false; } else decoTempleEyeUpdate(i); break; // counter shadows isBG; a departure = TempleEye.Burst(): close/remove once the big eye bursts
	case E_HEART: hgUpdate(i); break; // heartgem.cpp
	case E_BIRD: birdUpdate(i); break;
	case E_BIRDGEM: satelliteUpdate(i); break;
	case E_CURTAIN: updateCurtain(i); break;
	case E_TEMPLEGATE: updateTempleGate(i); break;
	case E_DASHSWITCH: { // DashSwitch.Update: a floor switch sinks under the player and is pressed outright when a Holdable is carried onto it
		entSprs[(size_t)e.cy].update();
		if (e.flag || (e.d.flags & 3) != 1) break;
		bool on = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.l(), e.t() - 1, e.r(), e.b() - 1);
		if (on) {
			if (theoHolding()) dashSwitchDashed(ents[i], 0, 1);
			else {
				if (!e.triggered) Audio::Play("event:/game/05_mirror_temple/button_depress", (float)e.x, (float)e.y); // !playerWasOn (e.triggered = playerWasOn)
				if (e.speed < 0) e.speed = 0;
				e.speed = approach(e.speed, 70.0f, 200.0f * DT);
				float cur = (float)e.y + e.remY, to = approach(cur, (float)e.startY + 2.0f, e.speed * DT);
				solidMoveV(i, to - cur);
			}
		} else {
			if (e.triggered) Audio::Play("event:/game/05_mirror_temple/button_return", (float)e.x, (float)e.y); // playerWasOn
			if (e.speed > 0) e.speed = 0;
			e.speed = approach(e.speed, -150.0f, 200.0f * DT);
			float cur = (float)e.y + e.remY, to = approach(cur, (float)e.startY, -e.speed * DT);
			solidMoveV(i, to - cur);
		}
		ents[i].triggered = on;
		break;
	}
	case E_SNOWBALL: updateSnowball(i); break;
	case E_ANGRYOSHIRO: updateAngryOshiro(i); break;
	case E_DARKCHASER: dsUpdate(i); break; // 2A: the chaser ghosts (purely visual: the vanilla collider never fires)
	case E_MEMORIAL: memorialUpdate(i); break; // 1A/2A: drives the HUD text reveal
	case E_CABINET: cabinetUpdate(i); break;   // 3A: the open/opened/close frame clocks
	case E_CLUTTERSWITCH: updateClutterSwitch(i); break;
	case E_CLUTTERDOOR: clutterDoorUpdate(i); break; // cutscenes/ch3_ch4.cpp
	case E_KEY: {
		if (!p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x - 6, e.y - 6, e.x + 6, e.y + 6)) {
			HeldKey k; k.room = e.roomIdx; k.idx = e.entIdx; k.sTimer = e.timer; k.sFrame = e.counter;
			k.px = (float)e.x; k.py = (float)e.y; k.wigC = 1.f; // wiggler.Start()
			heldKeys.push_back(k);
			sessUpdateLevelStartDashes(); // Key.OnPlayer: Session.UpdateLevelStartDashes
			{ FBerry f = {}; f.room = -1; f.idx = -2000 - (int)heldKeys.size(); f.x = f.sx = (float)e.x; f.y = f.sy = (float)e.y; f.delay = 0.5f; f.following = true; f.kind = 2; f.seedIdx = (int)heldKeys.size() - 1; berries.push_back(f); } // Leader.GainFollower(follower): Follower.FollowDelay 0.5
			goneEnts.push_back({e.roomIdx, e.entIdx});
			e.removed = true; e.collidable = false;
			game_log("key collected");
			pEmitN(PS_MID, PT_Key_P_Collect, 10, (float)e.x, (float)e.y, 3.f, 3.f); // Particles.Emit(P_Collect, 10, Position, One * 3)
			Audio::Play("event:/game/general/key_get", (float)e.x, (float)e.y); // Key.OnPlayer
		} else { keySpriteUpdate(e.timer, e.counter, 1.0f); if (getenv("KEYDBG")) fprintf(stderr, "E %d %d %d\n", frameCounter + 59, e.counter, e.x); }
		break;
	}
	case E_SWITCHGATE: updateSwitchGate(i); break;
	case E_CLOUD: updateCloud(i); break;
	case E_SINKING: updateSinking(i); break;
	case E_BRIDGE: bridgeUpdate(i); break;
	case E_INTROCAR: introCarUpdate(i); break;
	case E_INTROCRUSHER: introCrusherUpdate(i); break;
	case E_BRIDGETILE: bridgeTileUpdate(i); break;
	case E_MOVINGPLAT: updateMovingPlatform(i); break;
	case E_ROTSPIN: updateRotateSpinner(e); break;
	case E_TRACKSPIN: updateTrackSpinner(e); break;
	case E_BARRIER: // InvisibleBarrier: turns off for good once the player overlaps it
		if (e.active) { e.collidable = !inside; if (!e.collidable) e.active = false; }
		break;
	case E_EXITBLOCK:
		if (!e.collidable && !inside) { e.collidable = true; Audio::Play("event:/game/general/passage_closed_behind", (float)e.x + e.w * 0.5f, (float)e.y + e.h * 0.5f); }
		break;
	case E_KILLBOX:
		if (!e.collidable) { if (!p.dead && p.bottom() < e.y - 32) e.collidable = true; }
		else if (!p.dead && p.top() > e.y + 32 + 32) e.collidable = false;
		break;
	case E_BOOSTER:
		if (e.flag && (p.state == StDash || p.state == StRedDash) && sceneOnInterval(0.02f)) // BoostRoutine: the trail behind the player
			pEmitNDir(PS_BG, (e.d.flags & 1) ? PT_Booster_P_BurstRed : PT_Booster_P_Burst, 2, (float)p.x - p.dashDirX * 3.f, p.centerY() - p.dashDirY * 3.f - 2.f, 3.f, 3.f, atan2f(-p.dashDirY, -p.dashDirX));
		if (e.flag && !(p.state == StDash || p.state == StRedDash)) { // PlayerReleased
			Audio::Play((e.d.flags & 1) ? "event:/game/05_mirror_temple/redbooster_end" : "event:/game/04_cliffside/greenbooster_end", e.fx, e.fy); Audio::EntSource((int)i * 8, e.fx, e.fy).Stop(); // + loopingSfx.Stop()
			e.flag = false; e.timer2 = 0; e.timer = 1;
		} // (the BoostRoutine coroutine runs before Update's own body)
		if (e.timer2 > 0) e.timer2 -= DT; // cannotUseTimer
		if (e.timer > 0 && (e.timer -= DT) <= 0) for (int a = 0; a < 360; a += 30) pEmitDir(PS_BG, (e.d.flags & 1) ? PT_Booster_P_RedAppear : PT_Booster_P_Appear, prRange(e.fx - 2.f, e.fx + 2.f), prRange(e.fy - 2.f, e.fy + 2.f), (float)a * (PC_PI / 180.f)); // Respawn: AppearParticles
		break;
	case E_FEATHER:
		if (e.timer > 0) { e.timer -= DT; if (e.timer <= 0) { e.collidable = true; Audio::Play("event:/game/06_reflection/feather_reappear", (float)e.x, (float)e.y); } }
		e.lightAlpha = approach(e.lightAlpha, e.collidable ? 1.f : 0.f, 4.f * DT); // light.Alpha -> sprite.Visible (bloom.Alpha = light.Alpha * 0.8)
		break;
	case E_BUMPER: {
		if (e.sg < 0) { e.sg = entSprNew("bumper"); entSprNew("bumper_evil"); } // Sprite "bumper" + spriteEvil "bumper_evil" (fireMode shows the evil one)
		entSprs[(size_t)e.sg].update(); entSprs[(size_t)e.sg + 1].update();
		if (e.aux >= 0 && bumperHits[(size_t)e.aux].wig.Active) { BumperHit &h = bumperHits[(size_t)e.aux]; h.wig.update(); entSprs[(size_t)e.sg + 1].px = h.dx * h.wig.Value * 8.f; entSprs[(size_t)e.sg + 1].py = h.dy * h.wig.Value * 8.f; }
		if (e.timer > 0) { if ((e.timer -= DT) <= 0) { entSprs[(size_t)e.sg].play("on"); entSprs[(size_t)e.sg + 1].play("on"); if (!e.flag) Audio::Play("event:/game/06_reflection/pinballbumper_reset", (float)e.d.x, (float)e.d.y); } } // respawnTimer: sprite.Play("on")
		else if (sceneOnInterval(0.05f)) { // Update: the ambience around the ring
			float num = prFloat() * 6.2831855f, len = e.flag ? 12.f : 8.f;
			pEmitNDir(PS_MID, e.flag ? PT_Bumper_P_FireAmbience : PT_Bumper_P_Ambience, 1, e.fx + cosf(num) * len, e.fy + sinf(num) * len, 2.f, 2.f, e.flag ? -PC_PI / 2.f : num);
		}
		e.timer2 += (float)(M_PI * 2) * 0.44f * DT; // SineWave (starts at 0 here; the game randomizes it)
		if (e.d.nx != e.d.x || e.d.ny != e.d.y) { // node bumper: Looping Tween, OnComplete flips goBack and restarts (same reverse)
			e.pct -= DT; // TimeLeft
			float eased = cubeInOut(e.pct > 0.0f ? 1.0f - e.pct / 1.8181819f : 1.0f); // Percent = 1 - TimeLeft/Duration
			if (e.up) { e.cx = (float)e.d.nx + (e.d.x - e.d.nx) * eased; e.cy = (float)e.d.ny + (e.d.y - e.d.ny) * eased; } // goBack: Lerp(end,start,Eased)
			else { e.cx = (float)e.d.x + (e.d.nx - e.d.x) * eased; e.cy = (float)e.d.y + (e.d.ny - e.d.y) * eased; } // Lerp(start,end,Eased)
			if (e.pct <= 0.0f) { e.pct = 1.8181819f; e.up = !e.up; } // OnComplete: goBack = !goBack; Start(Reverse)
		}
		e.fx = e.cx + sinf(e.timer2) * 3; e.fy = e.cy + sinf(e.timer2 / 2) * 2;
		break;
	}
	case E_STARJUMP:
		if (e.d.flags & 1) {
			if (!p.dead && p.isRidingSolid(e)) e.timer = 0.1f; else if (e.timer > 0) e.timer -= DT;
			e.pct = approach(e.pct, e.timer > 0 ? 1.0f : 0.0f, DT);
			solidMoveV(i, lerpf((float)e.startY, e.startY + 12.0f, sineInOut(e.pct)) - (ents[i].y + ents[i].remY));
		}
		break;
	case E_DREAMBLOCK:
		if (e.flag && (e.d.nx != e.d.x || e.d.ny != e.d.y)) { // YoyoLooping SineInOut tween between the nodes (e.flag: the tween Component exists, added by Added() only when the Session already had the dream dash)
			float dur = sqrtf((float)((e.d.nx - e.d.x) * (e.d.nx - e.d.x) + (e.d.ny - e.d.y) * (e.d.ny - e.d.y))) / 12.0f;
			if (e.d.flags & 1) dur /= 3;
			e.timer -= DT;
			float pc = fmaxf(0, e.timer) / dur; if (e.up) pc = 1 - pc;
			float t = sineInOut(pc);
			solidMoveTo(i, e.d.x + (e.d.nx - e.d.x) * t, e.d.y + (e.d.ny - e.d.y) * t);
			if (ents[i].timer <= 0) { ents[i].timer = dur; ents[i].up = !ents[i].up; }
		}
		break;
	}
}

bool hazardCircle(const Ent &e, int hl, int ht, int hr, int hb, float rad, bool withRect) {
	if (rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy, rad)) return true;
	return withRect && overlap(hl, ht, hr, hb, (int)floorf(e.fx - 8), (int)floorf(e.fy - 3), (int)floorf(e.fx + 8), (int)floorf(e.fy + 1));
}

// ------------------------------------------------------------------ TriggerSpikes - ports Celeste/TriggerSpikes.cs (fluff tendrils that pop up when touched)
// side table tsd: one SpikeInfo per 4px. Entity Position = (x, y); collider: Up (x,y-4,size,4), Down (x,y,size,4), Left (x-4,y,4,size), Right (x,y,4,size).
 // rot TextureRotation, tFrame TentacleFrame, texIdx TextureIndex, dustOut DustOutDistance, color TentacleColor (Added)
std::deque<TSData> tsd;
void clearTrigSpikes() { tsd.clear(); }
static bool tsIsTrig(int t) { return t == E_TRIGSPIKEU || t == E_TRIGSPIKED || t == E_TRIGSPIKEL || t == E_TRIGSPIKER; }
static void tsRect(const Ent &e, int *l, int *t, int *r, int *b) {
	const TSData &d = tsd[e.aux];
	switch (d.dir) {
	case 0: *l = e.x; *t = e.y - 4; *r = e.x + d.size; *b = e.y; break;
	case 1: *l = e.x; *t = e.y; *r = e.x + d.size; *b = e.y + 4; break;
	case 2: *l = e.x - 4; *t = e.y; *r = e.x; *b = e.y + d.size; break;
	default: *l = e.x; *t = e.y; *r = e.x + 4; *b = e.y + d.size; break;
	}
}
static void tsIndexRange(const Ent &e, float pl, float pt, float pr, float pb, float sx, float sy, int *mn, int *mx) { // GetPlayerCollideIndex
	const TSData &d = tsd[e.aux];
	*mn = *mx = -1;
	switch (d.dir) {
	case 0: if (sy >= 0) { *mn = (int)((pl - e.x) / 4.0f); *mx = (int)((pr - e.x) / 4.0f); } break;
	case 1: if (sy <= 0) { *mn = (int)((pl - e.x) / 4.0f); *mx = (int)((pr - e.x) / 4.0f); } break;
	case 2: if (sx >= 0) { *mn = (int)((pt - e.y) / 4.0f); *mx = (int)((pb - e.y) / 4.0f); } break;
	default: if (sx <= 0) { *mn = (int)((pt - e.y) / 4.0f); *mx = (int)((pb - e.y) / 4.0f); } break;
	}
}
static bool tsSafeBlock(const Ent &e) { // UpSafeBlockCheck / SideSafeBlockCheck (LedgeBlocker.BlockChecker): evaluated at the player's real position
	const TSData &d = tsd[e.aux]; const Player &p = player; int n = (int)d.sp.size();
	float a, b;
	if (d.dir == 0) { int off = 8 * p.facing; a = (float)(int)((p.left() + off - e.x) / 4.0f); b = (float)(int)((p.right() + off - e.x) / 4.0f); }
	else { a = (float)(int)((p.top() - e.y) / 4.0f); b = (float)(int)((p.bottom() - e.y) / 4.0f); }
	if (b < 0 || a >= n) return false;
	int lo = a < 0 ? 0 : (int)a, hi = b > n - 1 ? n - 1 : (int)b;
	for (int i = lo; i <= hi; i++) if (d.sp[i].lerp >= 1.0f) return true;
	return false;
}
static bool tsPlayerCheck(const Ent &e, int idx) { // Parent.PlayerCheck(Index): CollideFirst<Player>() with the normal hitbox
	const Player &p = player; int l, t, r, b; tsRect(e, &l, &t, &r, &b);
	if (p.dead || !overlap(p.left(), p.top(), p.right(), p.bottom(), l, t, r, b)) return false;
	int mn, mx; tsIndexRange(e, (float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), p.spdX, p.spdY, &mn, &mx);
	return mn <= idx + 1 && mx >= idx - 1;
}
static float tsWorldX(const Ent &e, int k) { const TSData &d = tsd[e.aux]; return d.dir < 2 ? (float)e.x + (float)k * 4.f + 2.f : (float)e.x + (d.dir == 3 ? 0.f : (float)e.w); } // TriggerSpikes.WorldPosition: the spike's base point
static float tsWorldY(const Ent &e, int k) { const TSData &d = tsd[e.aux]; return d.dir >= 2 ? (float)e.y + (float)k * 4.f + 2.f : (float)e.y + (d.dir == 0 ? 0.f : (float)e.h); }
static void updateTrigSpikes(int i) {
	Ent &e = ents[i]; TSData &d = tsd[e.aux];
	for (size_t k = 0; k < d.sp.size(); k++) {
		TSpike &s = d.sp[k];
		if (s.trig) {
			if (s.delay > 0) {
				s.delay -= DT;
				if (s.delay <= 0) { if (tsPlayerCheck(ents[i], (int)k)) s.delay = 0.05f; else Audio::Play("event:/game/03_resort/fluff_tendril_emerge", tsWorldX(ents[i], (int)k), tsWorldY(ents[i], (int)k)); }
			} else s.lerp = approach(s.lerp, 1.0f, 8.0f * DT);
			s.rot += DT * 1.2f; // TextureRotation
		} else {
			s.lerp = approach(s.lerp, 0.0f, 4.0f * DT);
			s.tFrame += DT * 12.f; // TentacleFrame
			if (s.lerp <= 0) s.trig = false;
		}
	}
}
static void trigSpikeColliders(int i, int hl, int ht, int hr, int hb) {
	Ent &e = ents[i]; TSData &d = tsd[e.aux]; Player &p = player;
	int l, t, r, b; tsRect(e, &l, &t, &r, &b);
	if (!overlap(hl, ht, hr, hb, l, t, r, b)) return;
	int mn, mx; tsIndexRange(e, (float)hl, (float)ht, (float)hr, (float)hb, p.spdX, p.spdY, &mn, &mx);
	int n = (int)d.sp.size();
	if (mx >= 0 && mn < n) {
		mn = mn < 0 ? 0 : mn; mx = mx > n - 1 ? n - 1 : mx;
		for (int k = mn; k <= mx; k++) {
			TSpike &s = d.sp[k];
			if (!s.trig) { Audio::Play("event:/game/03_resort/fluff_tendril_touch", tsWorldX(e, k), tsWorldY(e, k)); s.trig = true; s.delay = 0.4f; }
			else if (s.lerp >= 1.0f) { p.die("tentacles"); return; }
		}
	}
}

static bool ledgeBlockerHit(const Ent &e, int l, int t, int r, int b) {
	switch (e.type) {
	case E_SPIKEU: return overlap(l, t, r, b, e.x, e.y - 3, e.x + e.w, e.y);
	case E_SPIKEL: return overlap(l, t, r, b, e.x - 3, e.y, e.x, e.y + e.h);
	case E_SPIKER: return overlap(l, t, r, b, e.x, e.y, e.x + 3, e.y + e.h);
	case E_TRIGSPIKEU: case E_TRIGSPIKEL: case E_TRIGSPIKER: { int a, bb, c, d2; tsRect(e, &a, &bb, &c, &d2); return overlap(l, t, r, b, a, bb, c, d2) && tsSafeBlock(e); }
	case E_SPINNER: return hazardCircle(e, l, t, r, b, 6, true);
	}
	return false;
}
bool Player::ledgeBlocked(int mode, int dx, int dy) const {
	int l, t, r, b;
	if (mode == 2) { l = x - 4 + dx; r = x + 4 + dx; t = (ducking ? y - 6 : y - 11) + dy; b = y - 2 + dy; } // hurtbox
	else { l = left() + dx; r = right() + dx; t = top() + dy; b = bottom() + dy; }
	for (const Ent &e : ents)
		if (!e.removed && e.collidable && ledgeBlockerHit(e, l, t, r, b)) return true;
	return false;
}

// PlayerCollider checks for the new objects; returns after state changes that end the frame's checks
void newPlayerColliders(int hl, int ht, int hr, int hb) {
	Player &p = player;
	sandwichPlayerColliders(hl, ht, hr, hb);
	for (size_t i = 0; i < ents.size() && !p.dead; i++) {
		Ent &e = ents[i];
		if (e.type == E_BERRY || e.type == E_GOLDBERRY) { berryPlayerCollider(e, hl, ht, hr, hb); continue; }
		if (e.removed || !e.collidable) continue;
		switch (e.type) {
		case E_SEEKER: seekerPlayerColliders(i, hl, ht, hr, hb); break;
		case E_COREMODETOGGLE: if (overlap(hl, ht, hr, hb, e.x, e.y, e.x + e.w, e.y + e.h)) coreToggleCollider((int)i); break;
		case E_FIREBALL: fireBallColliders((int)i, hl, ht, hr, hb); break;
		case E_LIGHTNING: lightningColliders((int)i, hl, ht, hr, hb); break;
		case E_TRIGSPIKEU: case E_TRIGSPIKED: case E_TRIGSPIKEL: case E_TRIGSPIKER: trigSpikeColliders((int)i, hl, ht, hr, hb); break;
		case E_RISINGLAVA: lavaColliders((int)i, hl, ht, hr, hb); break;
		case E_ICEBLOCK: case E_FIREBARRIER: if (overlap(hl, ht, hr, hb, e.x, e.y, e.x + e.w, e.y + e.h)) p.die(e.type == E_ICEBLOCK ? "ice" : "fire"); break;
		case E_BADELINEBOOST: if (rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy, 16)) badelineBoostPlayerCollider((int)i); break;
		case E_SUMMITGEM: summitGemPlayerCollider((int)i, hl, ht, hr, hb); break; // 7A: dash-smash / point bounce
		case E_TRAPDOOR: trapdoorPlayerCollider((int)i, hl, ht, hr, hb); break; // 3A/7A d-03: Open once
		case E_FINALBOSS: // Circle(14, 0, -6) centred on Position: PlayerCollider(OnPlayer)
			if (!p.dead && e.collidable && rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy - 6, 14)) fbOnPlayer((int)i, true);
			break;
		case E_HEART: heartPlayerCollider(i, hl, ht, hr, hb); break;
		case E_DOOR: if (overlap(hl, ht, hr, hb, e.x, e.y, e.x + e.w, e.y + e.h)) doorPlayerCollider((int)i); break;
		case E_PORTAL:
			if (e.flag && overlap(hl, ht, hr, hb, e.x - 60, e.y - 32, e.x + 60, e.y + 32)) { e.flag = false; mirrorPortalStart((int)i); game_log("mirror portal"); } // cutscenes/ch5.cpp: CS04_MirrorPortal
			break;
		case E_CASSITEM:
			if (overlap(hl, ht, hr, hb, e.x - 8, e.y - 8, e.x + 8, e.y + 8)) {
				p.stamina = 110; e.collidable = false; e.removed = true; celesteFreeze(0.1f); cassHold = 1; cassCollectStart(e); cassNodes = e.d.tiles.size() >= 4; if (cassNodes) { cassCtlX = (int16_t)e.d.tiles[0]; cassCtlY = (int16_t)e.d.tiles[1]; cassTgtX = (int16_t)e.d.tiles[2]; cassTgtY = (int16_t)e.d.tiles[3]; } game_log("cassette"); Audio::Play("event:/game/general/cassette_get", (float)e.x, (float)e.y); sess.cassette = true; sessUpdateLevelStartDashes(); areaSave().cassette = 1; profileSave(); // key event: save now
			}
			break;
		case E_SNOWBALL: {
			float sx = e.fx, sy = e.fy; // Hitbox(12,9,-5,-2) kills; Hitbox(16,6,-6,-8) bounces (when the player is not inside the main one)
			bool inMain = (float)hl < sx + 7 && (float)hr > sx - 5 && (float)ht < sy + 7 && (float)hb > sy - 2;
			if (inMain) { p.die("snowball"); e.collidable = false; break; }
			if ((float)hl < sx + 10 && (float)hr > sx - 6 && (float)ht < sy - 2 && (float)hb > sy - 8) {
				celesteFreeze(0.1f); // Celeste.Freeze(0.1)
				p.bounce(sy - 2 - 2); e.collidable = false; game_log("snowball bounce");
			}
			break;
		}
		case E_ANGRYOSHIRO: {
			float cxo = e.timer2, top = e.fy - 10;
			if (e.counter == 2 && overlap(hl, ht, hr, hb, (int)floorf(e.fx - 11), (int)floorf(e.fy - 11), (int)floorf(e.fx + 17), (int)floorf(e.fy - 5)) && hb <= top + 6) {
				celesteFreeze(0.2f); // Celeste.Freeze(0.2)
				Audio::Play("event:/game/general/thing_booped", e.fx, e.fy); p.bounce(top + 2); oshiroSetState(e, 5); game_log("boss bounce"); Audio::EntSource((int)i * 8, e.fx, e.fy).Stop(); Audio::EntSource((int)i * 8 + 1, e.fx, e.fy).Stop(); // prechargeSfx / chargeSfx.Stop
			} else if (e.counter != 5 && rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx + cxo, e.fy + 4, 14)) p.die("oshiro");
			break;
		}
		case E_SPINNER: case E_TRACKSPIN:
			if (fabsf(p.x - e.fx) < 128 && fabsf(p.y - e.fy) < 128 && hazardCircle(e, hl, ht, hr, hb, 6, true)) { if (getenv("DIEDBG")) fprintf(stderr, "spinner %.1f,%.1f type %d hurt %d,%d,%d,%d\n", e.fx, e.fy, e.type, hl, ht, hr, hb); { p.die("spinner", true, (float)p.x - e.fx, (float)p.y - e.fy); if (e.type == E_SPINNER || e.type == E_TRACKSPIN) dustOnHitPlayer(e); } }
			break;
		case E_ROTSPIN:
			if (hazardCircle(e, hl, ht, hr, hb, 6, false)) { p.die("spinner", true, (float)p.x - e.fx, (float)p.y - e.fy); dustOnHitPlayer(e); } // Die((player.Position - Position).SafeNormalize()); DustRotateSpinner.OnPlayer -> dusty.OnHitPlayer
			break;
		case E_KILLBOX:
			if (overlap(hl, ht, hr, hb, e.x, e.y, e.x + e.w, e.y + 32)) { if (assists().Invincible) { p.sfx("event:/game/general/assist_screenbottom"); p.bounce((float)e.y); } else p.die("killbox", false); } // Killbox.OnPlayer: Invincible bounces off the top
			break;
		case E_BOOSTER:
			if (getenv("BDBG") && frameCounter + 67 >= 1533 && frameCounter + 67 <= 1536) fprintf(stderr, "B %d fx=%.1f fy=%.1f t=%.2f t2=%.2f fl=%d hurt %d,%d,%d,%d%c", frameCounter + 67, e.fx, e.fy, e.timer, e.timer2, e.flag, hl, ht, hr, hb, 10);
			if (e.timer <= 0 && e.timer2 <= 0 && !e.flag && rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy + 2, 10)) {
				e.timer2 = 0.45f; p.boost((int)i, e.d.flags & 1);
			}
			break;
		case E_FEATHER:
			if (overlap(hl, ht, hr, hb, e.x - 10, e.y - 10, e.x + 10, e.y + 10)) {
				if ((e.d.flags & 1) && !p.dashAttacking()) { p.pointBounce((float)e.x, (float)e.y); featherBounceHook((int)i, (float)p.x, p.centerY()); Audio::Play("event:/game/06_reflection/feather_bubble_bounce", (float)e.x, (float)e.y); break; }
				bool wasFly = p.state == StStarFly;
				if (p.startStarFly()) {
					bool sh = e.d.flags & 1; // shielded
					Audio::Play(wasFly ? (sh ? "event:/game/06_reflection/feather_bubble_renew" : "event:/game/06_reflection/feather_renew") : (sh ? "event:/game/06_reflection/feather_bubble_get" : "event:/game/06_reflection/feather_get"), (float)e.x, (float)e.y); e.collidable = false; if (!(e.d.flags & 2)) e.timer = 3; else e.removed = true; }
			}
			break;
		case E_TOUCHSWITCH:
			if (overlap(hl, ht, hr, hb, e.x - 8, e.y - 8, e.x + 8, e.y + 8)) { if (!e.flag) { game_log("touch switch %d,%d", e.x, e.y); e.flag = true; touchSwitchSfx(e); } e.flag = true; } // 30x30 is only the feather collider
			break;
		case E_BIGEYEBALL: eyeballPlayerCollider((int)i, hl, ht, hr, hb); break; // OnPlayer: ExplodeLaunch + Swat(-1)
		case E_PLAYERSEEKER: psOnPlayer((int)i, hl, ht, hr, hb); break;
		case E_EYESHOCK: eyeShockwaveOnPlayer((int)i, hl, ht, hr, hb); break;
		case E_BUMPER:
			if (e.flag) { // fireMode: a touch kills regardless of respawnTimer
				if (!p.dead && !assists().Invincible && rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy, 12)) {
					if (e.aux < 0) { e.aux = (int)bumperHits.size(); bumperHits.emplace_back(); }
					{ BumperHit &h = bumperHits[(size_t)e.aux]; const V2 d = safeNorm(playerCenter() - v2(e.fx, e.fy), 1.f); h.dx = -d.x; h.dy = -d.y; h.wig.start();
					  if (e.sg >= 0) { entSprs[(size_t)e.sg + 1].px = h.dx * 8.f; entSprs[(size_t)e.sg + 1].py = h.dy * 8.f; } } // hitDir = -(player.Center - Center); hitWiggler.Start()
					Audio::Play("event:/game/09_core/hotpinball_activate", (float)e.d.x, (float)e.d.y); e.timer = 0.6f; float vx = (float)p.x - e.fx, vy = p.centerY() - e.fy, l = sqrtf(vx * vx + vy * vy); if (l > 0.f) { vx /= l; vy /= l; } p.die("hot bumper", true, vx, vy); pEmitNDir(PS_MID, PT_Bumper_P_FireHit, 12, e.fx + vx * 12.f, e.fy + vy * 12.f, 3.f, 3.f, atan2f(vy, vx)); }
			} else if (e.timer <= 0 && rectCircle((float)hl, (float)ht, (float)hr, (float)hb, e.fx, e.fy, 12)) { Audio::Play(mapIndex == 23 || mapIndex == 24 || mapIndex == 25 ? "event:/game/09_core/pinballbumper_hit" : "event:/game/06_reflection/pinballbumper_hit", (float)e.d.x, (float)e.d.y); e.timer = 0.6f; if (e.sg >= 0) { entSprs[(size_t)e.sg].play("hit", true); entSprs[(size_t)e.sg + 1].play("hit", true); }  p.explodeLaunch(e.fx, e.fy); pEmitNDir(PS_MID, PT_Bumper_P_Launch, 12, e.fx + p.lastLaunchX * 12.f, e.fy + p.lastLaunchY * 12.f, 3.f, 3.f, atan2f(p.lastLaunchY, p.lastLaunchX)); }
			break;
		}
	}
}

void loadNewEntity(Ent &e) {
	const EntData &d = e.d;
	switch (e.type) {
	case E_SPINNER: case E_TRACKSPIN: case E_BOOSTER: case E_BUMPER:
		e.fx = (float)d.x; e.fy = (float)d.y; e.cx = e.fx; e.cy = e.fy;
		e.w = e.h = 0;
		if (e.type == E_BUMPER) { e.flag = (coreMode == 1); if (d.nx != d.x || d.ny != d.y) { e.pct = 1.8181819f; e.up = false; } } // Added: fireMode + fresh Looping tween
		if (e.type == E_TRACKSPIN) { e.pct = (d.flags & 4) ? 0.5f : 0.0f; float t = sineInOut(e.pct); e.fx = d.x + (d.nx - d.x) * t; e.fy = d.y + (d.ny - d.y) * t; }
		break;
	case E_ROTSPIN: {
		e.cx = (float)d.nx; e.cy = (float)d.ny;
		float a = atan2f((float)(d.y - d.ny), (float)(d.x - d.nx));
		while (a > (float)M_PI) a -= (float)(M_PI * 2);
		while (a <= -(float)M_PI) a += (float)(M_PI * 2);
		e.pct = (a - (-(float)M_PI / 2)) / (4.712389f - (-(float)M_PI / 2));
		e.len = sqrtf((float)((d.x - d.nx) * (d.x - d.nx) + (d.y - d.ny) * (d.y - d.ny)));
		float ang = lerpf(4.712389f, -(float)M_PI / 2, e.pct);
		e.fx = e.cx + cosf(ang) * e.len; e.fy = e.cy + sinf(ang) * e.len;
		e.w = e.h = 0;
		break;
	}
	case E_WATER: e.collidable = false; break; // not solid
	case E_TORCH: decoLoadTorch(e); break;
	case E_HANGINGLAMP: decoLoadHangingLamp(e); break;
	case E_LANTERN: decoLoadResortLantern(e); break;
	case E_TEMPLEEYE: e.visible = true; decoLoadTempleEye(e); break; // TempleEye: visual eye that tracks TheoCrystal
	case E_LIGHTBEAM: decoLoadLightBeam(e); break;
	case E_HEARTSTATUE: decoLoadHeartStatue(e); break;
	case E_COBWEB: decoLoadCobweb(e); break;
	case E_CLOTHESLINE: decoLoadFlagline(e, 0); break;
	case E_CLIFFFLAG: decoLoadFlagline(e, 1); break;
	case E_WIRE: e.up = (d.flags & 1) != 0; decoLoadWire(e); break;
	case E_CLIFFSIDEFLAG: decoLoadCliffsideFlag(e); break;
	case E_WATERFALL: decoLoadWaterfall(e); break;
	case E_BIGWATERFALL: e.up = (d.flags & 1) != 0; decoLoadBigWaterfall(e); break;
	case E_FLUTTERBIRD: decoLoadFlutterBird(e); break;
	case E_FLOATING_DEBRIS: decoLoadFloatingDebris(e); break;
	case E_FOREGROUND_DEBRIS: decoLoadForegroundDebris(e); break;
	case E_LAMP: e.w = 16; e.h = 80; e.collidable = false; break;
	case E_RESORTMIRROR: resortMirrorLoad(e); break; // cutscenes/ch3_ch4.cpp
	case E_MIRROR: mirrorLoad(e); break; // cutscenes/ch0_ch2.cpp
	case E_TOUCHSWITCH: e.w = e.h = 0; break; // collidable, but not solid
	case E_KEY: e.w = e.h = 0; break;
	case E_LOCKBLOCK: e.w = e.h = 32; lockBlockSpriteInit(e); break;
	case E_CLUTTERDOOR: clutterDoorLoad(e); break; // cutscenes/ch3_ch4.cpp
	case E_MOVEBLOCK: {
		int dir = d.flags & 3;
		float home = dir == 0 ? (float)M_PI : dir == 1 ? 0.0f : dir == 2 ? -(float)M_PI / 2 : (float)M_PI / 2;
		e.cx = e.fx = e.fy = home; e.cy = (dir == 1 || dir == 2) ? 1.0f : -1.0f; e.speed = e.len = 0; e.counter = 0; e.startX = e.x; e.startY = e.y;
		break;
	}
	case E_BADELINEBOOST: e.w = e.h = 0; e.fx = (float)d.x; e.fy = (float)d.y; e.counter = 0; e.flag = false; e.aux = 0; e.co3 = -1; e.tw = -1; break;
	case E_SUMMITCLOUD: summitCloudLoad(e); break;
	case E_SUMMITGEM: summitGemLoad(e); break;      // 7A: gem / dash-smash collider
	case E_SUMMITGEMMGR: summitGemMgrLoad(e); break; // 7A: unlock routine + heart pull
	case E_SUMMITCHECKPOINT: summitCheckpointLoad(e); break; // 7A: checkpoint flag + respawn hook
	case E_TRAPDOOR: trapdoorLoad(e); break; // 3A/7A d-03: PlayerCollider 'Open'
	case E_DARKCHASER: dsLoad(e); break; // 2A: the chaser ghosts + the room "3" pretendDead fixture
	case E_MEMORIAL: memorialLoad(e); break;   // 1A/2A: statue + the HUD reveal text (MemorialText)
	case E_CABINET: cabinetLoad(e); break;     // 3A: scenery; the absorb cutscene opens/closes it
	case E_ROOFENDING: e.w = e.d.w; e.h = 2; e.collidable = true; break; // ResortRoofEnding: Solid(position, width, 2, safe: true); starts CS03_Ending (endings.cpp)
	case E_RIDGEGATE: ridgeGateLoad(e); break; // 4A b-00: a Solid that appears once its berries are collected
	case E_BIRD: birdLoad(e); break; // BirdNPC: the Modes enum rides d.flags (convert.py ent_flags)
	case E_BIRDGEM: satelliteLoad(e); break; // ForsakenCitySatellite: node0 birdFly, node1 gemSpawn (d.tiles)
	case E_COVERUPWALL: coverupWallLoad(e); break; // 1A/3A/7A b-03: cover graphic (no collision)
	case E_PICOCONSOLE: pcLoad(e); break;
	case E_PAYPHONE: payphoneLoad(e); break; // 2A/7A: sprite + idle flicker (Broken/eat = credits)
	case E_INTROCRUSHER: e.w = d.w; e.h = d.h; if (lvlVisited.count("1") || lvlVisited.count("0b")) { e.x = d.nx; e.y = d.ny; e.counter = 99; } break; // IntroCrusher.Added: already fallen once the level flag is set
	case E_INTROCAR: e.w = e.h = 0; e.collidable = false; e.startY = d.y; break; // IntroCar: its two JumpThru hitboxes are spawned after the room load
	case E_BRIDGE: e.w = e.d.w; e.h = 0; e.collidable = false; break; // Bridge: an Entity (its BridgeTiles are spawned after the room load)
	case E_BRIDGEFIXED: bridgeFixedLoad(e); break; // 7A/epilogue: Solid(w, 8, safe)
	case E_FINALBOSS: { // 6A: FinalBoss ctor + Added (Sitting until CS06_BossIntro's flag; d.flags = pattern|dialog|startHit|lockY)
		e.w = e.h = 0; e.fx = (float)d.x; e.fy = (float)d.y;
		e.counter = 0; e.flag = false; e.up = false; e.co3 = -1; e.tw = -1;
		e.co.pc = 99; e.co.wait = 0; e.aux = (int)fbs.size(); fbs.push_back(FbData()); e.len = 0;
		FbData &f3 = fbs[e.aux];
		f3.spr.create("badeline_boss"); // CreateBossSprite: Sprite = SpriteBank "badeline_boss", start "idle"
		f3.facing = -1;                 // CreateBossSprite: facing = -1
		if ((d.flags & 0xF) == 0) { f3.normal = true; f3.nspr.create("badeline"); f3.nspr.play("laugh"); f3.nhair = BHair(); f3.nhair.facing = -1; } // Added: patternIndex 0 -> NormalSprite (PlayerSprite Badeline) + normalHair
		f3.sitting = (d.flags & 0xF) == 0 && map.rooms[curRoom].name == "boss-00" && sessFlags.count("boss_intro") == 0;
		if (f3.sitting) { e.fy += 16.0f; e.len = 16; f3.nspr.play("pretendDead"); } // Sitting: Position.Y += 16 (nodes[0] keeps the unshifted d.y); CS06_BossIntro lifts it
		else if ((d.flags & 0xF) == 0 && !hasFlag("boss_mid") && map.rooms[curRoom].name == "boss-14") {} // Added: Add(new CS06_BossMid) (cutscenes/ch6.cpp); its OnEnd runs OnPlayer(null)
		else if ((d.flags & 32) != 0) e.timer2 = 0.5f; // startHit: Alarm(0.5, OnPlayer(null)) (the else-if chain of Added)
		break;
	}
	case E_BOSSMOVINGBLOCK: e.co.pc = 99; e.co.wait = 0; e.flag = false; e.aux = 0; e.pct = 0; e.len = 0; break; // Solid; moves once the boss triggers BossNodeIndex
	case E_BOSSFALLINGBLOCK: e.len = 0; break; // Solid box (tiletype 'g'); falls only when the boss triggers it (updateFalling branch)
	case E_SUMMITBG: e.w = e.h = 0; e.collidable = false; e.co3 = coroAlloc(); coros[e.co3].start(ascendRoutine((int)ents.size())); break; // Added: Add(new Coroutine(Routine()))
	case E_RISINGLAVA: lavaInit(e); break;
	case E_FIREBALL: { FireData f = fireBallData(d); e.aux = (int)fbd.size(); e.counter = 0; fbd.push_back(f); fireBallInit(e, f); break; }
	case E_BOUNCEBLOCK: { BounceData b; b.ice = b.iceNext = (coreMode == 2); e.aux = (int)bbd.size(); bbd.push_back(b); e.startX = d.x; e.startY = d.y; break; }
	case E_COREMODETOGGLE: e.x = d.x - 8; e.y = d.y - 12; e.w = 16; e.h = 24; e.timer = 0; e.flag = false; break; // Hitbox(16, 24, -8, -12)
	case E_HEARTGEMDOOR: { // Added: TopSolid = (X, level top - 32) .. Y (heartdoor.cpp spawns the BotSolid and the open routine after the room load)
		const Room &rm = map.rooms[e.roomIdx];
		e.y = rm.y - 32; e.h = d.y - e.y; e.aux = -1; e.co3 = -1; e.fx = (float)d.x; e.fy = (float)d.y;
		break;
	}
	case E_DOOR: doorLoad(e); break; // Door.cs (heartdoor.cpp)
	case E_WHITEBLOCK: wbLoad(e); break; // WhiteBlock.cs (whiteblock.cpp)
	case E_LIGHTNING: lightningLoad(e); break; // Lightning.cs (lightning.cpp)
	case E_BREAKERBOX: breakerLoad(e); break; // LightningBreakerBox (breakerbox.cpp)
	case E_FLOATY: floatyLoad(e); break; // FloatySpaceBlock (floaty.cpp)
	case E_GLIDER: gliderLoad(e); break; // Glider (glider.cpp)
	case E_PUFFER: pufferLoad(e); break; // puffer.cpp
	case E_MOONCREATURE: moonLoad(e); break; // mooncreature.cpp
	case E_POWERNUM: powerNumLoad(e); break;
	case E_PBBILLBOARD: pbLoad(e); break; // playback.cpp
	case E_KEVINSPC: kpcLoad(e); break;
	case E_WAVEDASHMACHINE: wdmLoad(e); break;
	case E_PBTUTORIAL: pgLoad(e); break; // playbackghost.cpp
	case E_FLINGBIRD: flingBirdLoad(e); break; // flingbird.cpp
	case E_BIRDPATH: birdPathLoad(e); break;
	case E_FLINGBIRDINTRO: flingIntroLoad(e); break;
	case E_BIRDPATHTRIG: e.aux = -1; e.counter = 0; break;
	case E_MOONGLITCH: mgLoad(e); break; // moonglitch.cpp
	case E_CRUMBLEWALL: case E_RUMBLETRIG: rumbleLoad(e); break; // CrumbleWallOnRumble / RumbleTrigger (rumble.cpp)
	case E_TOWERVIEWER: lookoutLoad(e); break; // Lookout.cs (lookout.cpp)
	case E_COREMESSAGE: e.w = e.h = 0; e.collidable = false; e.fx = (float)e.d.x; e.fy = (float)e.d.y; e.pct = 0.f; break; // CoreMessage (coremessage.cpp)
	case E_CHECKPOINT: checkpointLoad(e); break; // Checkpoint.cs (checkpoint.cpp)
	case E_ICEBLOCK: case E_FIREBARRIER: e.aux = -1; break;
	case E_WALLBOOSTER: e.w = 2; e.h = d.h; e.x = (d.flags & 1) ? d.x : d.x + 6; e.flag = false; break; // Hitbox(2, height[, 6])
	case E_TRIGSPIKEU: case E_TRIGSPIKED: case E_TRIGSPIKEL: case E_TRIGSPIKER: { TSData t; t.dir = e.type == E_TRIGSPIKEU ? 0 : e.type == E_TRIGSPIKED ? 1 : e.type == E_TRIGSPIKEL ? 2 : 3; t.size = (t.dir < 2) ? d.w : d.h; t.sp.assign(t.size / 4, TSpike()); { uint32_t rs = (uint32_t)(e.x * 73856093) ^ (uint32_t)(e.y * 19349663); auto rn = [&rs]() { rs = rs * 1664525u + 1013904223u; return (float)(rs >> 8) * (1.f / 16777216.f); }; static const int dist[3] = {3, 4, 6}; for (TSpike &sp : t.sp) { rn(); sp.texIdx = (int)(rn() * 3.f); sp.dustOut = dist[(int)(rn() * 3.f)]; sp.color = (int)(rn() * 3.f); sp.tFrame = rn() * 9.f; } } /* Added(): per-spike look (Calc.Random is time-seeded in the game; seeded from the position here) */ e.aux = (int)tsd.size(); tsd.push_back(t); e.w = (t.dir < 2) ? d.w : 4; e.h = (t.dir < 2) ? 4 : d.h; break; }
	case E_CRUSHBLOCK: { // CrushBlock ctor: axes (flags&3: both, horizontal, vertical), chillout (flags&4)
		CrushData c; int ax = d.flags & 3;
		c.canH = ax != 2; c.canV = ax != 1; c.chill = (d.flags >> 2) & 1; c.giant = e.w >= 48 && e.h >= 48 && c.chill;
		e.aux = (int)crd.size(); crd.push_back(c); e.co3 = coroAlloc();
		break;
	}
	case E_SWAPBLOCK: {
		float dx = (float)(d.nx - d.x), dy = (float)(d.ny - d.y), dist = sqrtf(dx * dx + dy * dy);
		e.startX = d.x; e.startY = d.y; e.fx = 0; e.counter = 0; e.speed = 0; e.timer = 0;
		e.len = 360.0f / dist; e.pct = e.len * 0.4f;
		break;
	}
	case E_DASHSWITCH: {
		int side = d.flags & 3;
		if (side <= 1) { e.w = 16; e.h = 8; } else { e.w = 8; e.h = 16; }
		e.flag = false;
		dashSwitchSpriteInit(e);
		break;
	}
	case E_TEMPLEGATE: {
		e.w = 8; e.h = d.h; e.pct = fmaxf(4.0f, (float)e.h); e.len = 0; e.flag = false; e.up = false; e.aux = 0; e.counter = 0;
		int type = d.flags;
		if (type == 1) { // CloseBehindPlayer: open only when the player starts behind/inside the gate
			const Player &p = player;
			if (!p.dead && p.left() < e.x + 8 && p.bottom() >= e.y && p.top() <= e.y + e.h) { gateStartOpen(e); e.counter = 10; }
		} else if (type == 2) { gateStartOpen(e); e.counter = 10; }
		else if (type == 5) { gateStartOpen(e); e.counter = 10; }
		else if (type == 3) { e.cx = 0.2f; e.w = 16; e.cy = 1; } // HoldingTheo: Awake opens it when Theo is nearby (done in theoGateAwake)
		break;
	}
	case E_CASSETTE: e.collidable = false; e.flag = false; e.triggered = true; break;
	case E_SEEKER: {
		SeekerData s; s.state = -1;
		for (size_t k = 0; k + 1 < d.tiles.size(); k += 2) s.patrol.push_back(v2((float)(int16_t)d.tiles[k], (float)(int16_t)d.tiles[k + 1]));
		int sum = 0; for (char ch : map.rooms[curRoom].name) sum += (unsigned char)ch;
		s.rnd.init(sum);
		e.w = e.h = 0; e.x = d.x; e.y = d.y; e.aux = (int)skd.size(); skd.push_back(s);
		break;
	}
	case E_SEEKERBARRIER: e.collidable = false; break;
	case E_CRACKED: e.collidable = false; break;
	case E_HEART: e.w = e.h = 0; e.counter = 0; if (sess.heart && areaOfMap(mapIndex) >= 0 && !(chapters[chapterOfMap(mapIndex)].side[1] == mapIndex || chapters[chapterOfMap(mapIndex)].side[2] == mapIndex)) { e.removed = true; e.collidable = false; } break; // Level.cs blackGem: if (!Session.HeartGem || Session.Area.Mode != Normal) Add(new HeartGem)
	case E_CASSITEM: e.cy = (float)entSprNew(areaSave().cassette ? "cassetteGhost" : "cassette"); break; // Cassette.Added: IsGhost = SaveData Cassette; the sprite "cassette" / "cassetteGhost"
	case E_BONFIRE: e.w = e.h = 0; e.collidable = false; break;
	case E_PLATEAU: e.x = d.x + 8; e.w = 104; e.h = 4; break; // Collider.Left += 8
	case E_GONDOLA: { // Gondola: Solid(Position, 64, 8, safe), Hitbox.Position.X = -32 (x is the hitbox left). Start = Position, Destination = nodes[0]; inactive (flags & 1): Position = Destination
		bool inactive = d.flags & 1;
		e.startX = d.x; e.startY = d.y; e.w = 64; e.h = 8; e.x = (inactive ? d.nx : d.x) - 32; e.y = inactive ? d.ny : d.y; e.flag = false;
		break; }
	case E_INTERACTTRIG: e.collidable = false; break; // InteractTrigger: TalkComponent only (M3 cutscene starters); inert no-collider placeholder
	case E_MINITEXTBOXTRIG: e.collidable = false; break; // MiniTextboxTrigger: Trigger only (M4 HUD text); the OnEnter log lives in the trigger framework
	case E_BLOCKFIELD: e.collidable = false; break; // BlockField: no Update/Render; only Player.StrawberriesBlocked = CollideCheck<BlockField>() consumes the collider
	case E_THEO: { TheoData t; t.px = (float)d.x; t.py = (float)d.y; e.w = e.h = 0; e.aux = (int)thd.size(); thd.push_back(t); break; }
	case E_THEOPEDESTAL: e.x = d.x - 16; e.y = d.y - 64; e.w = 32; e.h = 32; e.collidable = false; e.flag = hasFlag("foundTheoInCrystal"); break; // Awake: DroppedTheo from the session flag
	case E_BIGEYEBALL: e.x = d.x - 24; e.y = d.y - 32; e.w = 48; e.h = 64; e.flag = false; e.counter = 0; e.timer = 2.f; e.up = false; break; // Hitbox(48, 64, -24, -32); shockwaveTimer = 2, shockwaveFlag = false
	case E_PLAYERSEEKER: e.x = d.x; e.y = d.y; e.w = e.h = 0; break; // Hitbox(10, 10, -5, -5), handled by temple.cpp
	case E_SEEKERSTATUE: e.x = d.x; e.y = d.y; e.w = e.h = 0; e.collidable = false; e.cy = (float)entSprNew("seeker"); entSprs[(size_t)e.cy].play("statue"); break; // Depth 8999; sprite "seeker" / statue
	case E_THEOHOLDINGBARRIER: e.x = d.x; e.y = d.y; e.w = d.w ? d.w : 8; e.h = d.h; e.collidable = true; break; // TheoCrystalHoldingBarrier: a Solid for the TheoCrystal only — never added to isSolid(), so player solids()/LOS pass through, and theoSolidFirst (theo.cpp) explicitly matches it
	case E_PORTAL: e.w = e.h = 0; e.fx = e.fy = 0; e.counter = 0; e.flag = false; break;
	case E_DARKROOM: e.w = e.h = 0; e.collidable = false; e.removed = true; break;
	case E_CAMOFFSET: e.w = e.h = 0; e.collidable = false; e.removed = true; break;
	case E_WINDPATTERN: e.w = e.h = 0; e.collidable = false; e.removed = true; break;
	case E_WINDTRIGGER: case E_WINDATTACK: e.collidable = false; break;
	case E_CAMTARGETTRIG: case E_CAMADVTRIG: case E_CAMOFFTRIG: case E_LIGHTFADE: case E_BLOOMFADE: e.collidable = false; break; // Trigger subclasses (Level.cs / Player.Update dispatch)
	case E_OSHIROTRIG: e.collidable = false; e.flag = !(e.d.flags & 1); break;
	case E_ANGRYOSHIRO: oshCanTime = true; e.w = e.h = 0; e.counter = 4; e.aux = 0; e.timer2 = 3; e.cx = -48; e.fx = camX - 48; e.len = 100; { float pcy = player.y - 5.5f; e.fy = fmaxf((float)(map.rooms[curRoom].top() + 8), fminf(pcy, (float)(map.rooms[curRoom].bottom() - 8))); } if (hasFlag("oshiroEnding") || (!hasFlag("oshiro_resort_roof") && map.rooms[curRoom].name == "roof00")) { e.removed = true; e.collidable = false; } break; // Added(): waits for the player
	case E_CLUTTERSWITCH: e.w = 32; e.h = 16; e.startY = d.y; e.speed = 0; e.counter = 0; e.flag = hasFlag(d.flags == 0 ? "oshiro_clutter_cleared_0" : d.flags == 1 ? "oshiro_clutter_cleared_1" : "oshiro_clutter_cleared_2"); if (e.flag) { e.y += 10; e.startY += 10; } break;
	case E_CLUTTERNPC: {
		e.fx = (float)d.x; e.fy = (float)d.y; e.w = e.h = 0; e.pct = 0; e.speed = 0; e.timer2 = 0; e.len = 0;
		int sec = (hasFlag("oshiro_clutter_cleared_0") ? 1 : 0) + (hasFlag("oshiro_clutter_cleared_1") ? 1 : 0) + (hasFlag("oshiro_clutter_cleared_2") ? 1 : 0);
		e.aux = sec;
		if (sec > 0 && (size_t)sec * 2 <= d.tiles.size()) { e.fx = (float)(int16_t)d.tiles[(sec - 1) * 2]; e.fy = (float)(int16_t)d.tiles[(sec - 1) * 2 + 1]; }
		e.cx = e.fx;
		e.flag = sec > 0 || hasFlag("oshiro_clutter_0"); // the pace routine only runs before the first chat
		char fl[40]; snprintf(fl, sizeof fl, "oshiro_clutter_optional_%d", sec);
		e.up = !(sec == 3 || hasFlag(fl)); // Talker present
		if (hasFlag("oshiro_clutter_finished")) { e.removed = true; e.collidable = false; }
		break;
	}
	case E_OSHIRODOOR: oshiroDoorLoad(e); break; // cutscenes/ch3_ch4.cpp
	case E_TALKNPC: e.w = e.h = 0; break;
	case E_CSNPC: e.w = e.h = 0; /* theo_06_plateau (CS_CAMPFIRE): NPC06_Theo_Plateau + CS06_Campfire start with the room load (campfire.cpp cfRoomLoad) */ break; // (NPC03_Theo_Escaping.Added's walk to the wall: cutscenes/ch3_ch4.cpp)
	case E_SWITCHGATE: e.co3 = coroAlloc(); if (getenv("GATEDBG")) fprintf(stderr, "gspawn f%d i=%d co3=%d\n", frameCounter + 59, (int)ents.size(), e.co3); coros[e.co3].start(gateSequence((int)ents.size())); break; // Awake: Add(new Coroutine(Sequence(node)))
	case E_BARRIER: e.collidable = false; break; // Collidable = false until its first Update
	case E_SINKING: e.startY = d.y; break;
	case E_MOVINGPLAT: e.cx = 0; e.pct = 0; { // ctor: tween = Create(YoyoLooping, SineInOut, 2f); OnUpdate/OnStart; Add(tween); Start(false)
		int idx = (int)ents.size();
		e.tw = tweenAlloc();
		Tween &tw = tweens[e.tw];
		tw.init(TW_YOYO_LOOPING, easeSineInOut, 2.0f, false);
		tw.onUpdate = [idx](Tween &t) {
			platMoveToX(idx, ents[idx].startX + (ents[idx].d.nx - ents[idx].startX) * t.eased);
			platMoveToY(idx, ents[idx].startY + (ents[idx].d.ny - ents[idx].startY) * t.eased + ents[idx].cx); // + addY
		};
		float spx = (float)e.x, spy = (float)e.y;
		tw.onStart = [idx, spx, spy](Tween &) { // OnStart (also run by the ctor's Start, before the entity is in the list): alternate platform_horiz_left / right on its SoundSource
			bool in = idx < (int)ents.size();
			SoundSource &s = Audio::EntSource(idx * 8, in ? (float)ents[idx].x : spx, in ? (float)ents[idx].y : spy);
			s.Play(s.EventName == "event:/game/03_resort/platform_horiz_left" ? "event:/game/03_resort/platform_horiz_right" : "event:/game/03_resort/platform_horiz_left");
		};
		tw.add(idx);
		tw.start(false);
		break; }
	case E_CLOUD: { // Cloud.Added: outside Normal mode the collider is 26 wide at Position.X - 14 (32-6, +2)
		bool remix = mapNames[mapIndex][1] != '-';
		e.x = d.x - (remix ? 14 : 16); e.w = remix ? 26 : 32; e.h = 5; e.startY = d.y; e.flag = true; break; }
	case E_CLUTTER: e.x = d.x / 8 * 8; e.y = d.y / 8 * 8; if (hasFlag(d.flags == 0 ? "oshiro_clutter_cleared_0" : d.flags == 1 ? "oshiro_clutter_cleared_1" : "oshiro_clutter_cleared_2")) e.collidable = false; break;
	case E_KILLBOX: e.h = 32; e.collidable = false; break;
	case E_FEATHER: e.w = e.h = 0; break;
	case E_STARJUMP: e.startY = d.y; break;
	case E_DREAMBLOCK: {
		e.flag = invDreamDash; // Added: if (playerHasDreamDash && node.HasValue) Add(tween): ActivateNoRoutine (the mirror cutscene) does not add it, the blocks start moving when the room is loaded again
		float dur = sqrtf((float)((d.nx - d.x) * (d.nx - d.x) + (d.ny - d.y) * (d.ny - d.y))) / 12.0f;
		if (d.flags & 1) dur /= 3;
		e.timer = dur; e.up = true;
		break;
	}
	case E_GOLDBERRYTRIG: e.collidable = false; e.w = d.w; e.h = d.h; break;
	}
}

void drawNewEntity(const Ent &e, float cx, float cy, bool front) {
	float x = floorf(e.x - cx), y = floorf(e.y - cy);
	float fx = floorf(e.fx - cx), fy = floorf(e.fy - cy);
	switch (e.type) {
	case E_TRIGSPIKEU: case E_TRIGSPIKED: case E_TRIGSPIKEL: case E_TRIGSPIKER: if (front) trigSpikesDraw(e, cx, cy); break; // Depth -50
	case E_SNOWBALL: if (front) snowballDraw(e, cx, cy); break; // Depth -12500
	case E_ANGRYOSHIRO: if (front) oshiroDraw(e, cx, cy); break; // Depth -12500
	case E_TEMPLEGATE: if (front) templeGateDraw(e, cx, cy); break; // Depth -9000 (in front of the player)
	case E_WALLBOOSTER: if (!front) wallBoosterDraw(e, cx, cy); break; // Depth 1999
	case E_COREMODETOGGLE: if (!front) coreToggleDraw(e, cx, cy); break; // Depth 2000
	case E_CLUTTERSWITCH: if (!front) clutterSwitchDraw(e, cx, cy); break; // Solid, Depth 0
	case E_ICEBLOCK: case E_FIREBARRIER: lavaBlockDraw(e, cx, cy, front); break; // Depth -8500
	case E_FIREBALL: if (!front) fireBallDraw(e, cx, cy); break; // default depth
	case E_PORTAL: if (!front) portalDraw(e, cx, cy, 0); break; // part 1: mirrorDeferredDraw (after the MirrorSurfaces reflection)
	case E_CURTAIN: curtainDraw(e, cx, cy, front); break;
	case E_SWAPBLOCK: swapBlockDraw(e, cx, cy, front); break; // PathRenderer depth 8999 (back), block depth -9999 (front)
	case E_MOVEBLOCK: moveBlockDraw(e, cx, cy, front); break; // Border depth 1 (back), block depth -1 (front)
	case E_WATER: if (front) waterDraw(e, cx, cy); break; // Depth -9999
	case E_SPINNER: case E_ROTSPIN: case E_TRACKSPIN: {
		if (!front || !e.visible || fx < -16 - drawCullPad || fy < -16 - drawCullPad || fx > VIEW_W + 16 + drawCullPad || fy > VIEW_H + 16 + drawCullPad) return;
		if (e.type == E_SPINNER) { if (spinnerIsDust(e)) dustRender(e, cx, cy); break; } // CrystalStaticSpinner: crystalSpinnersRender; DustStaticSpinner: DustGraphic (spinners.cpp)
		if (spinnerIsDust(e)) { dustRender(e, cx, cy); break; } // DustRotateSpinner / DustTrackSpinner (Area 3, Area 7 "d-" rooms)
		bladeDraw(e, cx, cy); // BladeRotateSpinner / BladeTrackSpinner (entities/render_special_blocks.cpp)
		break;
	}
	case E_CLOUD: {
		if (front) return;
		cloudDraw(e, cx, cy); // entities/render_pickups.cpp
		break;
	}
	case E_CLUTTER: clutterDrawBlock(e, cx, cy, front); break; // entities/render_special_blocks.cpp
	case E_MEMORIAL: memorialDraw(e, cx, cy); break; // Depth 100: back pass (the text draws from the HUD pass)
	case E_CABINET: if (front) cabinetDraw(e, cx, cy); break; // Depth -10001: front pass
	case E_RIDGEGATE: if (front && e.visible && !e.removed && texSub[T_RIDGEGATE] >= 0) drawSub(texSub[T_RIDGEGATE], x, y, 0, 0); break; // Depth 0 Solid: front
	case E_BIRD: birdDraw(e, cx, cy); break; // front pass (Sprite "bird", Origin 16,24)
	case E_BIRDGEM: satelliteDraw(e, cx, cy, front); break; // console back / code birds front
	case E_DARKCHASER: break; // drawn by dsRenderAll (after the TrailManager snapshots of its depth + 1)
	case E_FINALBOSS: {
		if (front) return;
		FbData &f3 = fbs[(size_t)e.aux];
		if (f3.inactive || !e.visible) return;
		{ const Sprite &ls = f3.normal ? f3.nspr : f3.spr; lightingAdd(e.fx + ls.px, e.fy + ls.py - 10.f, 0xFFFFFFFFu, 1.f, 32.f, 64.f); } // VertexLight(White, 1, 32, 64) at (Sprite ?? NormalSprite).Position + (0, -10)
		if (f3.normal) { // NormalSprite (PlayerSprite Badeline, Scale.X -1; +1 while Sitting); normalHair is added before it, so it renders first
			f3.nspr.scx = f3.sitting ? 1.0f : -1.0f; f3.nspr.scy = 1;
			f3.nhair.render(f3.nspr, -cx, -cy, f3.nspr.scx, 1.f);
			f3.nspr.render(e.fx, e.fy, cx, cy);
			break;
		}
		const float fbw = 1.f + f3.scaleWiggler.Value * 0.2f;
		f3.spr.scx = (float)f3.facing * fbw; f3.spr.scy = fbw; // Render(): Sprite.Scale = (facing, 1) * (1 + scaleWiggler.Value * 0.2)
		f3.spr.render(e.fx, e.fy, cx, cy); // base.Render(): the sprite rides Position (Justify 0.5, 0.64) + the bob offsets
		break;
	}
	case E_BOSSSHOT: { // depth -1000000, front pass: the sprites wait at PowerUpShot, then FollowCenter point for its 0.1s AppearTime
		if (!front || e.removed) return;
		BossShot &s2 = fpsd[(size_t)e.aux];
		int ss = s2.spr.shown;
		if (ss < 0 || !s2.spr.data) return;
		const Sub &u = subs[ss];
		float sx3 = floorf(e.fx - cx), sy3 = floorf(e.fy - cy);
		float oxu = u.w * 0.5f, oyu = u.h * 0.5f;                 // Justify (0.5, 0.5)
		uint32_t blk = 0xFF000000;                                 // Sprite.Render: black, at every outline point
		drawSub(ss, sx3 - 1, sy3, oxu, oyu, 1, 1, blk); drawSub(ss, sx3 + 1, sy3, oxu, oyu, 1, 1, blk);
		drawSub(ss, sx3, sy3 - 1, oxu, oyu, 1, 1, blk); drawSub(ss, sx3, sy3 + 1, oxu, oyu, 1, 1, blk);
		drawSub(ss, sx3, sy3, oxu, oyu, 1, 1, 0);
		break;
	}
	case E_BOSSBEAM: { // 15 rotated tiles along the angle (Justify (0, 0.5), pivot = BeamOrigin); the start burst draws during 'shoot'
		if (!front || e.removed) return;
		BossBeam &b2 = fpbd[(size_t)e.aux];
		int ss = b2.spr.shown;
		if (ss < 0 || !b2.spr.data) return;
		const Sub &u = subs[ss];
		uint32_t ta = (int)(e.pct * 255.0f) << 24 | 0xFFFFFF;    // Render(): Color.White * beamAlpha
		float wx = cosf(b2.angle), wy = sinf(b2.angle);
		float px2 = floorf(e.fx - cx), py2 = floorf(e.fy - cy);
		if (b2.spr.currentId == "shoot") { px2 += wx * 8.0f; py2 += wy * 8.0f; } // 'shoot' starts eight pixels along the beam
		for (int k = 0; k < 15; k++) {
			drawSubRot(ss, px2, py2, 0, u.h * b2.spr.data->jy, 1, 1, b2.angle, ta);
			px2 += wx * (float)u.w; py2 += wy * (float)u.w;      // val += AngleToVector(angle, beamSprite.Width)
		}
		if (b2.spr.currentId == "shoot" && b2.spr2.data && b2.spr2.shown >= 0) {
			const Sub &u2 = subs[b2.spr2.shown];
			drawSubRot(b2.spr2.shown, floorf(e.fx - cx), floorf(e.fy - cy), 0, u2.h * b2.spr2.data->jy, 1, 1, b2.angle, ta);
		}
		break;
	}
	case E_SWITCHGATE: switchGateDraw(e, cx, cy, front); break; // entities/render_blocks.cpp
	case E_TOUCHSWITCH: touchSwitchDraw(e, cx, cy, front); break;
	case E_KEY: keyDraw(e, cx, cy, front); break; // entities/render_sprites.cpp
	case E_OSHIRODOOR: oshiroDoorDraw(e, cx, cy, front); break; // cutscenes/ch3_ch4.cpp
	case E_HEARTGEMDOOR: hgdDraw(e, cx, cy, front); break; // heartdoor.cpp
	case E_DOOR: doorDraw(e, cx, cy, front); break;
	case E_WHITEBLOCK: wbDraw(e, cx, cy, front); break;
	case E_TOWERVIEWER: lookoutDraw(e, cx, cy, front); break;
	case E_CHECKPOINT: checkpointDraw(e, cx, cy, front); break;
	case E_LOCKBLOCK: if (!front && !e.removed && e.cy >= 0.f && e.cy < (float)entSprs.size() && (e.collidable || e.counter == 1)) entSprs[(size_t)e.cy].render((float)e.x, (float)e.y, cx, cy); break;
	case E_CASSITEM: if (!front && !e.removed && e.cy >= 0.f && e.cy < (float)entSprs.size()) { float hy = (float)e.y + entSprs[(size_t)e.cy].py; if (e.visible) lightingAdd((float)e.x, hy, 0xFFFFFFFFu, 0.4f, 32.f, 64.f); bloomAdd((float)e.x, hy, 0.25f, 16.f); } // Cassette light / bloom on the hover
		if (!front && !e.removed && e.cy >= 0.f && e.cy < (float)entSprs.size()) entSprs[(size_t)e.cy].render((float)e.x, (float)e.y, cx, cy, 0, areaSave().cassette ? 0.8f : 1.f); break;
	case E_DASHSWITCH: if (!front && !e.removed && e.cy >= 0.f && e.cy < (float)entSprs.size()) entSprs[(size_t)e.cy].render((float)e.x, (float)e.y, cx, cy); break;
	case E_DREAMBLOCK: dreamDraw(e, cx, cy, front); break; // entities/render_special_blocks.cpp
	case E_EXITBLOCK: if (front && e.collidable) drawEntTiles(e, cx, cy); break;
	case E_SEEKER: seekerDraw(e, cx, cy, front); break; // entities/render_sprites.cpp
	case E_PLAYERSEEKER: case E_SEEKERSTATUE: templeDraw(e, cx, cy, front); break;
	case E_TORCH: decoTorchDraw(e, cx, cy, front); break;
	case E_HANGINGLAMP: decoHangingLampDraw(e, cx, cy, front); break;
	case E_LANTERN: decoResortLanternDraw(e, cx, cy, front); break;
	case E_TEMPLEEYE: decoTempleEyeDraw(e, cx, cy, front); break;
	case E_LIGHTBEAM: decoLightBeamDraw(e, cx, cy, front); break;
	case E_HEARTSTATUE: decoHeartStatueDraw(e, cx, cy, front); break;
	case E_COBWEB: decoCobwebDraw(e, cx, cy, front); break;
	case E_CLOTHESLINE: case E_CLIFFFLAG: decoFlaglineDraw(e, cx, cy, front); break;
	case E_CLIFFSIDEFLAG: decoCliffsideFlagDraw(e, cx, cy, front); break;
	case E_WIRE: decoWireDraw(e, cx, cy, front); break;
	case E_SUMMITCLOUD: summitCloudDraw(e, cx, cy, front); break;
	case E_SUMMITGEM: summitGemDraw(e, cx, cy, front); break;
	case E_SUMMITGEMMGR: summitGemMgrDraw(e, cx, cy, front); break; // no gem nodes converted
	case E_SUMMITCHECKPOINT: summitCheckpointDraw(e, cx, cy, front); break;
	case E_TRAPDOOR: trapdoorDraw(e, cx, cy, front); break;
	case E_COVERUPWALL: coverupWallDraw(e, cx, cy, front); break;
	case E_PICOCONSOLE: pcDraw(e, cx, cy, front); break;
	case E_PAYPHONE: payphoneDraw(e, cx, cy, front); break;
	case E_MIRROR: mirrorDraw(e, cx, cy, front); break; // cutscenes/ch0_ch2.cpp
	case E_CLUTTERDOOR: clutterDoorDraw(e, cx, cy, front); break; // cutscenes/ch3_ch4.cpp
	case E_RESORTMIRROR: resortMirrorDraw(e, cx, cy, front); break; // cutscenes/ch3_ch4.cpp
	case E_BRIDGEFIXED: bridgeFixedDraw(e, cx, cy, front); break;
	case E_BRIDGETILE: bridgeTileDraw(e, cx, cy, front); break;
	case E_INTROCAR: introCarDraw(e, cx, cy, front); break;
	case E_PAVEMENT: pavementDraw(e, cx, cy, front); break;
	case E_INTROCRUSHER: if (front) drawEntTiles(e, cx - e.fx, cy - e.fy); break; // Depth -10501, the tilegrid carries the Shaker offset
	case E_WATERFALL: decoWaterfallDraw(e, cx, cy, front); break;
	case E_BIGWATERFALL: decoBigWaterfallDraw(e, cx, cy, front); break;
	case E_FLUTTERBIRD: decoFlutterBirdDraw(e, cx, cy, front); break;
	case E_FLOATING_DEBRIS: decoFloatingDebrisDraw(e, cx, cy, front); break;
	case E_BREAKERBOX: if (!front) breakerDraw(e, cx, cy); break;
	case E_FLOATY: if (front) drawEntTiles(e, cx, cy); break; // Depth -9000: the tiles of the group grid (this block's cells)
	case E_GLIDER: gliderDraw(e, cx, cy, front); break; // glider.cpp
	case E_PUFFER: pufferDraw(e, cx, cy, front); break; // puffer.cpp
	case E_MOONCREATURE: moonDraw(e, cx, cy, front); break; // mooncreature.cpp
	case E_POWERNUM: powerNumDraw(e, cx, cy, front); break;
	case E_PBBILLBOARD: pbDraw(e, cx, cy, front); break; // playback.cpp
	case E_KEVINSPC: kpcDraw(e, cx, cy, front); break;
	case E_WAVEDASHMACHINE: wdmDraw(e, cx, cy, front); break;
	case E_PBTUTORIAL: pgDraw(e, cx, cy, front); break; // playbackghost.cpp
	case E_FLINGBIRD: flingBirdDraw(e, cx, cy, front); break; // flingbird.cpp
	case E_BIRDPATH: birdPathDraw(e, cx, cy, front); break;
	case E_FLINGBIRDINTRO: flingIntroDraw(e, cx, cy, front); break;
	// E_FOREGROUND_DEBRIS draws in its own pass after the fg tiles/decals (game_render), depth -999900
	case E_LAMP: decoLampDraw(e, cx, cy, front); break;
	case E_PLATEAU: if (!front) plateauRender(e, cx, cy); break; // campfire.cpp
	case E_BONFIRE: if (front) bonfireRender(e, cx, cy); break; // Depth -5
	case E_HEART: heartDraw(e, cx, cy, front); break; // entities/render_sprites.cpp
	case E_THEO: theoDraw(e, cx, cy, front); break; // entities/render_sprites.cpp
	case E_CRACKED: crackedBlockDraw(e, cx, cy, front); break;
	case E_THEOPEDESTAL: pedestalDraw(e, cx, cy, front); break;
	case E_BIGEYEBALL: eyeballDraw(e, cx, cy, front); break;
	case E_SEEKERBARRIER: seekerBarrierDraw(e, cx, cy, front); break;
	case E_THEOHOLDINGBARRIER: if (!front) rect(x, y, (float)e.w, (float)e.h, 0x50FF70FF); break; // debug only: the real entity renders a TheoCrystal-shaped sprite (M4)
	case E_CASSETTE: cassetteBlockDraw(e, cx, cy, front); break;
	case E_STARJUMP: if (front) sjBlockRender(e, cx, cy); break; // Depth -10000 (starjump.cpp)
	case E_TEMPLEMIRROR: if (!front) templeMirrorDraw(e, cx, cy, 0); break; // entities/render_pickups.cpp; the frame (8995) is part 1: mirrorDeferredDraw
	case E_BOOSTER: {
		if (front) return;
		boosterDraw(e, cx, cy); // entities/render_pickups.cpp
		break;
	}
	case E_FEATHER: {
		if (front) return;
		featherDraw(e, cx, cy); // entities/render_pickups.cpp
		break;
	}
	case E_BUMPER: {
		if (front) return;
		if (e.timer <= 0) { // light / bloom .Visible = false while respawnTimer runs
			if (e.visible) lightingAdd(e.fx, e.fy, 0x008080FFu, 1.f, 16.f, 32.f); // VertexLight(Color.Teal, 1, 16, 32)
			bloomAdd(e.fx, e.fy, 0.5f, 16.f);                                      // BloomPoint(0.5, 16)
		}
		if (e.sg >= 0 && entSprs[(size_t)e.sg].data) { entSprs[(size_t)e.sg + (e.flag ? 1 : 0)].render(e.fx, e.fy, cx, cy, 0, 1.f); break; } // fireMode: the evil sprite
		int s = texSub[T_BUMPER];
		if (s >= 0) drawSub(s, fx, fy, subs[s].w / 2.0f, subs[s].h / 2.0f);
		break;
	}
	}
}
