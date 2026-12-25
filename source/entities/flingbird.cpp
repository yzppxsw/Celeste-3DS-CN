// flingbird.cpp - Celeste/FlingBird.cs, FlingBirdIntro.cs, BirdPath.cs, BirdPathTrigger.cs and the Player's FlingBird state (24) (Farewell).
//
// FlingBird ("flingBird"): d.flags bit 0 = waiting (skippable), d.tiles = the nodes as (x, y) int32 pairs (4 x u16 each); Position = (d.x, d.y) and NodesWithPosition = [Position, nodes...].
// Awake (fwRoomLoaded) merges the other FlingBirds of the room, left to right, into the leftmost one's NodeSegments and removes the others / the bird when the player is already right of it.
// The player touches it (Circle 16) -> Player.DoFlingBird -> state 24 (MoveTowards the bird, Speed 0) -> DoFlingRoutine -> FinishFlingBird -> MoveRoutine along the node curves.
// BirdPath ("birdPath"): d.flags only_once | onlyIfLeft << 1, d.tiles[0] = speedMult * 1000, then the nodes (control, next) as int32 pairs; BirdPathTrigger waits it / releases it.
// FlingBirdIntro ("flingBirdIntro", d.flags bit 0 = crashes): hovering bird that starts CS10_MissTheBird / CS10_CatchTheBird when touched (the cutscene port installs
// fwIntroCutsceneStart; without it the entity stays inert) and carries the player along its nodes in DoGrabbingRoutine (flingBirdIntroGrab, awaited by those cutscenes).
// TransitionListener.OnOut (flingBirdOnOut, called from the transition update): sprite.Color = White * (1 - Calc.Map(t, 0, 0.4)).
// Not ported: BirdNPC.FlapSfxCheck (wing flap sfx per frame), the CassetteBlockManager.StopBlocks / Finish calls of the intro,
// Level.Session of the Player's Sprite.Play("jumpSlow_carry") animation id, Input.Rumble, BirdPath SoundSource follow / transition-time sfx position update.
#include "game_internal.h"

static float fwClampedMap(float v, float a, float b, float lo = 0, float hi = 1) { float t = a == b ? 1.0f : (v - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return lo + (hi - lo) * t; } // Calc.ClampedMap
static float fwCurveLen(const SimpleCurve &c, int n) { // SimpleCurve.GetLengthParametric(resolution)
	float len = 0.f, lx = c.bx, ly = c.by;
	for (int k = 1; k <= n; k++) { float x, y; c.point((float)k / (float)n, x, y); len += sqrtf((x - lx) * (x - lx) + (y - ly) * (y - ly)); lx = x; ly = y; }
	return len;
}
static void fwNodes32(const EntData &d, size_t from, std::vector<V2> &out) { // int32 (x, y) pairs
	for (size_t k = from; k + 3 < d.tiles.size(); k += 4)
		out.push_back(v2((float)(int32_t)((uint32_t)d.tiles[k] | ((uint32_t)d.tiles[k + 1] << 16)), (float)(int32_t)((uint32_t)d.tiles[k + 2] | ((uint32_t)d.tiles[k + 3] << 16))));
}

std::deque<FlingBirdD> flbd;
std::deque<BirdPathD> bpthd;
std::deque<FlingIntroD> flid;
static int flingBirdPlayerIdx = -1; // Player.flingBird (ents index)
void fwFlingClear() { flbd.clear(); bpthd.clear(); flid.clear(); flingBirdPlayerIdx = -1; }
void (*fwIntroCutsceneStart)(int entIdx, bool crashes) = nullptr;   // CS10_MissTheBird / CS10_CatchTheBird(player, intro): installed by the cutscene port
void (*fwIntroPostCutsceneSpawn)(int entIdx) = nullptr;             // CS10_CatchTheBird.HandlePostCutsceneSpawn(intro, level)

// ---------------------------------------------------------------- the Player's state 24
static bool playerDoFlingBird(int bi) { // Player.DoFlingBird
	Player &p = player;
	if (!p.dead && p.state != StFlingBird) {
		flingBirdPlayerIdx = bi; p.setState(StFlingBird);
		if (theoHolding()) playerDrop();
		return true;
	}
	return false;
}
int flingBirdPlayerUpdate() { // FlingBirdUpdate: MoveTowardsX(bird.X, 250 dt), MoveTowardsY(bird.Y + 8 + Collider.Height, 250 dt); return 24
	Player &p = player;
	if (flingBirdPlayerIdx >= 0 && flingBirdPlayerIdx < (int)ents.size() && !ents[(size_t)flingBirdPlayerIdx].removed) {
		const FlingBirdD &b = flbd[(size_t)ents[(size_t)flingBirdPlayerIdx].aux];
		p.moveToX(approach((float)p.x + p.remX, b.px, 250.f * DT));
		p.moveToY(approach((float)p.y + p.remY, b.py + 8.f + (float)p.hitH(), 250.f * DT));
	}
	return StFlingBird;
}
static void playerFinishFlingBird() { // Player.FinishFlingBird
	Player &p = player;
	p.setState(StNormal); p.autoJump = true; p.forceMoveX = 1; p.forceMoveXTimer = 0.2f;
	p.spdX = 380.f; p.spdY = -100.f; p.varJumpTimer = 0.2f; p.varJumpSpeed = p.spdY; // Speed = FlingBird.FlingSpeed; launched = true (hair / trail flag: not modelled)
}

// ---------------------------------------------------------------- FlingBird
void flingBirdLoad(Ent &e) {
	FlingBirdD b; b.px = (float)e.d.x; b.py = (float)e.d.y;
	std::vector<V2> nodes; nodes.push_back(v2(b.px, b.py)); fwNodes32(e.d, 0, nodes); // NodesWithPosition
	b.segs.push_back(nodes); b.waiting.push_back((char)(e.d.flags & 1));
	b.spr.create("bird"); b.spr.play("hover"); b.spr.scx = -1.f; b.sprX = 0.f; b.sprY = 8.f;
	e.w = e.h = 0; e.aux = (int)flbd.size(); flbd.push_back(std::move(b)); flbd.back().self = (int)(&e - &ents[0]);
}
static Coro flingBirdMoveOnCurve(int ei, float fx, float fy, float ax, float ay, float tx, float ty) {
	FlingBirdD &b = flbd[(size_t)ents[(size_t)ei].aux];
	SimpleCurve c; c.bx = fx; c.by = fy; c.ex = tx; c.ey = ty; c.cx = ax; c.cy = ay;
	float duration = fwCurveLen(c, 32) / 500.f, wasX = fx, wasY = fy;
	for (float t = 0.016f; t <= 1.f; t += DT / duration) {
		float x, y, x0, y0, x1, y1; c.point(t, x, y); b.px = floorf(x); b.py = floorf(y);
		c.point(fmaxf(0.f, t - 0.05f), x0, y0); c.point(fminf(1.f, t + 0.05f), x1, y1);
		b.spr.rot = atan2f(y1 - y0, x1 - x0); b.spr.scx = 1.25f; b.spr.scy = 0.7f;
		if (sqrtf((wasX - b.px) * (wasX - b.px) + (wasY - b.py) * (wasY - b.py)) > 32.f) { trailAdd(b.spr, b.px, b.py, b.spr.scx, b.spr.scy, 0x639BFFFFu, 0 + 1); wasX = b.px; wasY = b.py; }
		co_await waitFrame();
	}
	b.px = tx; b.py = ty;
}
static Coro flingBirdMoveRoutine(int ei) {
	FlingBirdD &b = flbd[(size_t)ents[(size_t)ei].aux];
	b.state = FbMove; b.spr.play("fly"); b.spr.scx = 1.f;
	Audio::Play("event:/new_content/game/10_farewell/bird_relocate", b.px, b.py);
	for (int ni = 1; ni < (int)b.segs[(size_t)b.segIdx].size() - 1; ni += 2) {
		V2 a = b.segs[(size_t)b.segIdx][(size_t)ni], to = b.segs[(size_t)b.segIdx][(size_t)ni + 1];
		co_await sub(flingBirdMoveOnCurve(ei, b.px, b.py, a.x, a.y, to.x, to.y));
	}
	b.segIdx++;
	bool atEnding = b.segIdx >= (int)b.segs.size();
	if (!atEnding) {
		const std::vector<V2> &prev = b.segs[(size_t)b.segIdx - 1];
		V2 a = prev[prev.size() - 1], to = b.segs[(size_t)b.segIdx][0];
		co_await sub(flingBirdMoveOnCurve(ei, b.px, b.py, a.x, a.y, to.x, to.y));
	}
	b.spr.rot = 0.f; b.spr.scx = b.spr.scy = 1.f;
	if (atEnding) { b.spr.play("hoverStressed"); b.spr.scx = 1.f; b.state = FbWaitLightning; co_return; }
	if (b.waiting[(size_t)b.segIdx]) b.spr.play("hoverStressed"); else b.spr.play("hover");
	b.spr.scx = -1.f; b.state = FbWait;
}
static Coro flingBirdLeaveRoutine(int ei) {
	FlingBirdD &b = flbd[(size_t)ents[(size_t)ei].aux];
	b.spr.scx = 1.f; b.spr.play("fly");
	const Room &rm = map.rooms[curRoom];
	float tx = (float)(rm.right() + 32), ty = b.py;
	co_await sub(flingBirdMoveOnCurve(ei, b.px, b.py, (b.px + tx) * 0.5f, b.py * 0.5f + ty * 0.5f - 12.f, tx, ty));
	ents[(size_t)ei].removed = true;
}
static Coro flingBirdDoFling(int ei) {
	FlingBirdD &b = flbd[(size_t)ents[(size_t)ei].aux]; Player &p = player;
	float vx = (float)p.x - camX, vy = (float)p.y - camY; // player.Position - Camera.Position
	vx = fminf(fmaxf(vx, 145.f), 215.f); vy = fminf(fmaxf(vy, 85.f), 95.f);
	csSideStart(csZoomTo(vx, vy, 1.1f, 0.2f));
	timeRate = 0.8f;
	while (b.flingSpeed.x != 0.f || b.flingSpeed.y != 0.f) co_await waitFrame();
	b.spr.play("throw"); b.spr.scx = 1.f;
	b.flingSpeed = v2(-140.f, 140.f); b.flingTarget = v2(0, 0); b.flingAccel = 1400.f;
	co_await waitSeconds(0.1f);
	celesteFreeze(0.05f);
	b.flingTarget = v2(380.f, -100.f); b.flingAccel = 6000.f;
	co_await waitSeconds(0.1f);
	timeRate = 1.f;
	levelShake(0.3f);
	csSideStart(csZoomBack(0.1f));
	playerFinishFlingBird();
	b.flingTarget = v2(0, 0); b.flingAccel = 4000.f;
	co_await waitSeconds(0.3f);
	b.co.start(flingBirdMoveRoutine(ei)); // Add(new Coroutine(MoveRoutine())): replaces this routine on its next step
}
static void flingBirdSkip(int ei) { FlingBirdD &b = flbd[(size_t)ents[(size_t)ei].aux]; b.state = FbMove; b.co.start(flingBirdMoveRoutine(ei)); }
void flingBirdUpdate(int i) {
	Ent &e = ents[(size_t)i]; FlingBirdD &b = flbd[(size_t)e.aux]; Player &p = player;
	b.spr.update(DT); b.co.update();
	if (e.removed) return;
	if (b.state != FbWait) { V2 s = v2approach(v2(b.sprX, b.sprY), v2(0.f, 8.f), 32.f * DT); b.sprX = s.x; b.sprY = s.y; }
	switch (b.state) {
	case FbWait:
		if (!p.dead && (float)p.x - b.px >= 100.f) flingBirdSkip(i);
		else if (b.waiting[(size_t)b.segIdx] && b.lightningRemoved) flingBirdSkip(i);
		else if (!p.dead) {
			V2 pc = playerCenter(); float dx = pc.x - b.px, dy = pc.y - b.py, len = sqrtf(dx * dx + dy * dy);
			float num = fwClampedMap(len, 16.f, 64.f, 12.f, 0.f);
			V2 n = safeNorm(v2(dx, dy));
			V2 s = v2approach(v2(b.sprX, b.sprY), v2(n.x * num, 8.f + n.y * num), 32.f * DT); b.sprX = s.x; b.sprY = s.y;
		}
		break;
	case FbFling:
		if (b.flingAccel > 0.f) b.flingSpeed = v2approach(b.flingSpeed, b.flingTarget, b.flingAccel * DT);
		b.px += b.flingSpeed.x * DT; b.py += b.flingSpeed.y * DT;
		break;
	case FbWaitLightning: {
		bool lightning = false;
		for (const Ent &o : ents) if (o.type == E_LIGHTNING && !o.removed) { lightning = true; break; }
		if (lightning && !(b.px > (float)map.rooms[curRoom].right())) break;
		b.spr.scx = 1.f; b.state = FbLeaving; b.co.start(flingBirdLeaveRoutine(i));
		break;
	}
	default: break;
	}
}
void flingBirdOnPlayer(int i, int hl, int ht, int hr, int hb) { // PlayerCollider(OnPlayer), Circle(16)
	Ent &e = ents[(size_t)i]; FlingBirdD &b = flbd[(size_t)e.aux]; Player &p = player;
	if (e.removed || !rectCircle((float)hl, (float)ht, (float)hr, (float)hb, b.px, b.py, 16.f)) return;
	if (b.state == FbWait && playerDoFlingBird(i)) {
		b.flingSpeed = v2(p.spdX * 0.4f, 120.f); b.flingTarget = v2(0, 0); b.flingAccel = 1000.f;
		p.spdX = p.spdY = 0.f; b.state = FbFling;
		b.co.start(flingBirdDoFling(i));
		Audio::Play("event:/new_content/game/10_farewell/bird_throw", b.px, b.py);
	}
}
static void flingBirdAwake() { // FlingBird.Awake for every bird of the room (entity order = Scene.Entities.FindAll order; sorted by X below)
	std::vector<int> list;
	for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_FLINGBIRD && !ents[k].removed) list.push_back((int)k);
	std::stable_sort(list.begin(), list.end(), [](int a, int b) { return flbd[(size_t)ents[(size_t)a].aux].px < flbd[(size_t)ents[(size_t)b].aux].px; });
	for (size_t k = 0; k < list.size(); k++) {
		FlingBirdD &b = flbd[(size_t)ents[(size_t)list[k]].aux];
		if (k == 0) for (size_t m = 1; m < list.size(); m++) { // the first bird takes over the others' node lists
			FlingBirdD &o = flbd[(size_t)ents[(size_t)list[m]].aux];
			b.segs.push_back(o.segs[0]); b.waiting.push_back(o.waiting[0]); ents[(size_t)list[m]].removed = true;
		}
		if (k == 0) {
			if (b.waiting[0]) { b.spr.play("hoverStressed"); b.spr.scx = 1.f; }
			if (!player.dead && (float)player.x > b.px) ents[(size_t)list[0]].removed = true;
		}
	}
}
void flingBirdLightningRemoved() { for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_FLINGBIRD && !ents[k].removed) flbd[(size_t)ents[k].aux].lightningRemoved = true; } // LightningBreakerBox: FlingBird.LightningRemoved
void flingBirdOnOut(float t) { for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_FLINGBIRD && !ents[k].removed) flbd[(size_t)ents[k].aux].alpha = fmaxf(0.f, 1.f - t / 0.4f); } // Calc.Map is unclamped; the colour clamps at 0
void flingBirdDraw(const Ent &e, float cx, float cy, bool front) { // depth -1
	if (!front || e.removed) return;
	FlingBirdD &b = flbd[(size_t)e.aux];
	b.spr.px = b.sprX; b.spr.py = b.sprY;
	b.spr.render(b.px, b.py, cx, cy, 0, b.alpha);
}

// ---------------------------------------------------------------- BirdPath
void birdPathLoad(Ent &e) {
	BirdPathD b; b.px = b.startX = (float)e.d.x; b.py = b.startY = (float)e.d.y; b.tx = b.ty = 0.f;
	b.speedMult = e.d.tiles.empty() ? 1.f : (float)e.d.tiles[0] / 1000.f; if (b.speedMult == 0.f) b.speedMult = 1.f;
	b.maxSpeed = 150.f * b.speedMult; fwNodes32(e.d, 1, b.nodes);
	b.spr.create("bird"); b.spr.play("flyupRoll");
	{ int s = b.spr.curSub(); if (s >= 0) { b.ox = subs[(size_t)s].w * 0.5f; b.oy = subs[(size_t)s].h * 0.75f; } } // JustifyOrigin(0.5, 0.75)
	e.w = e.h = 0; e.aux = (int)bpthd.size(); bpthd.push_back(std::move(b));
	if (e.d.flags & 1) goneEnts.push_back({e.roomIdx, e.entIdx}); // Added: Session.DoNotLoad.Add(ID) (only_once)
}
static Coro birdPathRoutine(int bi) {
	BirdPathD &b = bpthd[(size_t)bi]; V2 begin = v2(b.startX, b.startY);
	for (size_t i = 0; i + 1 < b.nodes.size() + 0 && i <= b.nodes.size() - 1; i += 2) {
		V2 control = b.nodes[i], next = b.nodes[i + 1];
		SimpleCurve c; c.bx = begin.x; c.by = begin.y; c.ex = next.x; c.ey = next.y; c.cx = control.x; c.cy = control.y;
		float duration = fwCurveLen(c, 32) / b.maxSpeed; bool playedSfx = false;
		for (float p = 0.f; p < 1.f; p += DT * b.speedMult / duration) {
			c.point(p, b.tx, b.ty);
			if (p > 0.9f) {
				if (!playedSfx && b.spr.currentId != "flyupRoll") { Audio::Play("event:/new_content/game/10_farewell/bird_flyuproll", b.px, b.py); playedSfx = true; }
				b.spr.play("flyupRoll");
			}
			co_await waitFrame();
		}
		begin = next;
	}
	b.visible = false; b.active = false; b.px = -100000.f; // RemoveSelf
}
void birdPathUpdate(int i) {
	Ent &e = ents[(size_t)i]; BirdPathD &b = bpthd[(size_t)e.aux];
	if (!b.active || e.removed) return;
	if (!b.co.active && !b.co.finished && b.co.h == nullptr) b.co.start(birdPathRoutine(e.aux)); // Add(new Coroutine(Routine())) in the constructor
	b.spr.update(DT); b.co.update();
	if (b.co.finished) { e.removed = true; return; }
	int num = (int)sgn(b.px - b.tx);
	V2 dir = safeNorm(v2(b.tx - b.px, b.ty - b.py));
	b.speed = b.speed + dir * (800.f * DT);
	if (v2len(b.speed) > b.maxSpeed) b.speed = safeNorm(b.speed, b.maxSpeed);
	b.px += b.speed.x * DT; b.py += b.speed.y * DT;
	if (num != (int)sgn(b.px - b.tx)) b.speed.x *= 0.75f;
	float startAngle = v2angle(b.speed), endAngle = atan2f(b.ty - b.py, b.tx - b.px);
	b.spr.rot = PC_PI / 2.f + angleLerp(startAngle, endAngle, 0.5f);
	if (sqrtf((b.lastTrailX - b.px) * (b.lastTrailX - b.px) + (b.lastTrailY - b.py) * (b.lastTrailY - b.py)) > 32.f) { trailAdd(b.spr, b.px, b.py, 1.f, 1.f, 0x639BFFFFu, 1); b.lastTrailX = b.px; b.lastTrailY = b.py; }
}
void birdPathDraw(const Ent &e, float cx, float cy, bool front) { // default depth: behind the player
	if (front || e.removed) return;
	BirdPathD &b = bpthd[(size_t)e.aux];
	if (!b.visible) return;
	int s = b.spr.curSub(); if (s < 0) return;
	drawSubRot(s, floorf(b.px - cx), floorf(b.py - cy), b.ox, b.oy, b.spr.scx, b.spr.scy, b.spr.rot);
}
static void birdPathAwake(int i) { // BirdPath.Awake: onlyIfLeft
	Ent &e = ents[(size_t)i]; BirdPathD &b = bpthd[(size_t)e.aux];
	if ((e.d.flags & 2) && !player.dead && (float)player.x > b.px) e.removed = true;
}
static void birdPathTriggerAwake(int i) { // BirdPathTrigger.Awake: FindFirst<BirdPath>().WaitForTrigger() or RemoveSelf
	for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_BIRDPATH && !ents[k].removed) { BirdPathD &b = bpthd[(size_t)ents[k].aux]; b.visible = b.active = false; ents[(size_t)i].aux = (int)k; return; }
	ents[(size_t)i].removed = true;
}
void birdPathTriggerEnter(int i) { // OnEnter: bird.Trigger() once
	Ent &e = ents[(size_t)i];
	if (e.counter) return;
	e.counter = 1;
	if (e.aux >= 0 && e.aux < (int)ents.size() && ents[(size_t)e.aux].type == E_BIRDPATH) { BirdPathD &b = bpthd[(size_t)ents[(size_t)e.aux].aux]; b.visible = b.active = true; }
}

// ---------------------------------------------------------------- FlingBirdIntro
void flingIntroLoad(Ent &e) {
	FlingIntroD b; b.px = (float)e.d.x; b.py = (float)e.d.y; b.crashes = e.d.flags & 1; fwNodes32(e.d, 0, b.nodes);
	if (!b.nodes.empty()) { b.endX = b.nodes.back().x; b.endY = b.nodes.back().y; }
	b.spr.create("bird"); b.spr.play(b.crashes ? "hoverStressed" : "hover"); b.spr.scx = b.crashes ? -1.f : 1.f;
	e.w = e.h = 0; e.aux = (int)flid.size(); flid.push_back(std::move(b));
}
static Coro flingIntroFlyTo(int ei, float tx, float ty) {
	FlingIntroD &b = flid[(size_t)ents[(size_t)ei].aux];
	Audio::Play("event:/new_content/game/10_farewell/bird_flappyscene_entry", b.px, b.py);
	b.spr.play("fly");
	float fx = b.px, fy = b.py;
	for (float p = 0.f; p < 1.f; p += DT * 0.3f) { float k = easeSineOut(p); b.px = fx + (tx - fx) * k; b.py = fy + (ty - fy) * k; co_await waitFrame(); }
	b.spr.play("hover");
	float sine = 0.f;
	for (;;) { b.px = tx; b.py = ty + sinf(sine) * 8.f; sine += DT * 2.f; co_await waitFrame(); }
}
static void flingIntroAwake(int i) {
	Ent &e = ents[(size_t)i]; FlingIntroD &b = flid[(size_t)e.aux];
	if (!b.crashes && sessFlags.count("MissTheBird")) { e.removed = true; return; }
	if (!player.dead && (float)player.x > b.px) {
		if (b.crashes && fwIntroPostCutsceneSpawn) fwIntroPostCutsceneSpawn(i);
		e.removed = true;
	} else {
		Ent w; w.d.type = w.type = E_BARRIER; w.d.x = w.x = (int)(b.px + 160.f); w.d.y = w.y = (int)(b.py - 200.f); w.d.w = w.w = 8; w.d.h = w.h = 400; // InvisibleBarrier
		w.d.nx = w.d.x; w.d.ny = w.d.y; w.d.flags = 0; w.d.id = 0; w.roomIdx = curRoom; w.entIdx = -1; w.collidable = true;
		ents.push_back(w); b.wall = (int)ents.size() - 1;
	}
	if (!b.crashes) {
		float tx = b.px, ty = b.py;
		b.px = b.px - 150.f; b.py = (float)(map.rooms[curRoom].top() - 8);
		b.co.start(flingIntroFlyTo(i, tx, ty));
	}
}
void flingIntroUpdate(int i) {
	Ent &e = ents[(size_t)i]; FlingIntroD &b = flid[(size_t)e.aux];
	if (!b.startedRoutine && b.wall >= 0 && !ents[(size_t)b.wall].removed) { // the camera may not pass the fake right wall
		float lim = (float)ents[(size_t)b.wall].x - 320.f - 16.f;
		if (camX > lim) camX = lim;
	}
	if (b.emitParticles && sceneOnInterval(0.1f)) pEmitN(PS_BG, PT_FlingBird_P_Feather, 1, b.px, b.py - 8.f, 6.f, 4.f);
	b.spr.update(DT); b.co.update();
}
void flingIntroOnPlayer(int i, int hl, int ht, int hr, int hb) { // PlayerCollider, Circle(16, 0, -8)
	Ent &e = ents[(size_t)i]; FlingIntroD &b = flid[(size_t)e.aux]; Player &p = player;
	if (e.removed || b.startedRoutine || p.dead || !rectCircle((float)hl, (float)ht, (float)hr, (float)hb, b.px, b.py - 8.f, 16.f)) return;
	if (!fwIntroCutsceneStart) return; // CS10_MissTheBird / CS10_CatchTheBird are owned by the cutscene port: without them the intro bird stays inert
	b.co.cancel(); b.startedRoutine = true;
	p.spdX = p.spdY = 0.f;
	b.spr.play("hoverStressed"); b.spr.scx = 1.f;
	if (b.wall >= 0) { ents[(size_t)b.wall].removed = true; ents[(size_t)b.wall].collidable = false; b.wall = -1; }
	fwIntroCutsceneStart(i, b.crashes);
}
Coro flingBirdIntroGrab(int ei) { // FlingBirdIntro.DoGrabbingRoutine(player)
	FlingIntroD &b = flid[(size_t)ents[(size_t)ei].aux]; Player &p = player;
	b.inCutscene = true;
	Audio::Play(b.crashes ? "event:/new_content/game/10_farewell/bird_crashscene_start" : "event:/new_content/game/10_farewell/bird_flappyscene", b.px, b.py);
	p.setState(StDummy); p.dummyGravity = false; p.forceCameraUpdate = true; p.csPlay("jumpSlow_carry"); p.spdX = p.spdY = 0.f; p.facing = 1;
	celesteFreeze(0.1f); levelShake(0.3f);
	b.emitParticles = true;
	csSideStart(csZoomTo(140.f, 120.f, 1.5f, 4.f));
	float sin = 0.f;
	for (int index = 0; index < (int)b.nodes.size() - 1; index++) {
		V2 position = v2(b.px, b.py), val = b.nodes[(size_t)index];
		SimpleCurve c; c.bx = position.x; c.by = position.y; c.ex = val.x; c.ey = val.y; c.cx = position.x + (val.x - position.x) * 0.5f; c.cy = position.y + (val.y - position.y) * 0.5f - 24.f;
		float duration = fwCurveLen(c, 32) / 100.f;
		if (val.y < position.y) { duration *= 1.1f; b.spr.rate = 2.f; } else { duration *= 0.8f; b.spr.rate = 1.f; }
		if (!b.crashes) { if (index == 0) duration = 0.7f; if (index == 1) duration += 0.191f; if (index == 2) duration += 0.191f; }
		for (float pp = 0.f; pp < 1.f; pp += DT / duration) {
			sin += DT * 10.f;
			float x, y; c.point(pp, x, y);
			b.px = floorf(x); b.py = floorf(y + sinf(sin) * 8.f);
			float ox = 2.f, oy = 10.f;
			switch (b.spr.frame) { case 1: ox += 1; oy += -1; break; case 2: ox += -1; break; case 3: ox += -1; oy += 1; break; case 4: ox += 1; oy += 3; break; case 5: ox += 2; oy += 5; break; default: break; }
			p.x = (int)floorf(b.px + ox); p.y = (int)floorf(b.py + oy); p.remX = p.remY = 0.f;
			co_await waitFrame();
		}
		levelShake(0.3f);
	}
	b.spr.rate = 1.f;
	celesteFreeze(0.05f);
	co_await waitFrame();
	levelShake(0.3f); csFlash();
	b.emitParticles = false; b.inCutscene = false;
}
void flingIntroDraw(const Ent &e, float cx, float cy, bool front) { // Depth 0 (player.Depth - 5 once touched)
	if (e.removed) return;
	FlingIntroD &b = flid[(size_t)e.aux];
	if (front != b.startedRoutine) return;
	b.spr.render(b.px, b.py, cx, cy);
}

void fwFlingRoomLoaded() {
	flingBirdAwake();
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].removed) continue;
		if (ents[i].type == E_BIRDPATH) birdPathAwake((int)i);
		else if (ents[i].type == E_FLINGBIRDINTRO) flingIntroAwake((int)i);
	}
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_BIRDPATHTRIG && !ents[i].removed) birdPathTriggerAwake((int)i);
}
