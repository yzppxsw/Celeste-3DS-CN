// ---------------------------------------------------------------- Mirror Temple (5A): PlayerSeeker, SeekerStatue, TempleBigEyeballShockwave
// Ported from Celeste/PlayerSeeker.cs, SeekerStatue.cs, TempleBigEyeballShockwave.cs and the shockwave timer / burst ending of TempleBigEyeball.cs.
// Needs the "seeker" sprite (tools/sprite_ids.d/temple.txt, run tools/regen.sh): the hatch / flip animations drive the logic.
// Not modelled (presentation / no counterpart yet): Level.ScreenPadding,
// the MirrorReflection / VertexLight components, Shaker offsets, rumble, Seeker.P_BreakOut / P_Attack / P_HitWall particles, TrailManager trails,
// Level.DirectionalShake, Displacement bursts and the shockwave's DisplacementRenderHook, Alarm-driven BreakOutParticles, Leader.StoreStrawberries /
// RestoreStrawberries (a berry carried into the void is dropped), Actor.MoveVExact's JumpThru check (IgnoreJumpThrus is false), the wipe that
// Level.LoadLevel(WakeUp) starts, the TempleBigEyeball burst cutscene's skip (StartCutscene / OnSkip), ZoomTo and the pupil.
#include "game_internal.h"

// ---- PlayerSeeker
PlayerSeekerData psk;
std::vector<EntData> tmplSeekerSpawns; // SeekerStatue: Seeker entities added at the end of the frame (Scene.Add queues until UpdateLists)
std::vector<ShockwaveSpawn> tmplShockSpawns; // TempleBigEyeball: Shockwave entities added at the end of the frame

void templeBeforeClear() { psk = PlayerSeekerData(); tmplSeekerSpawns.clear(); tmplShockSpawns.clear(); }

static V2 psCameraTarget() { // PlayerSeeker.CameraTarget: (Position + (-160, -90)).Clamp(Bounds.Left, Top, Right - 320, Bottom - 180)
	const Room &r = map.rooms[curRoom]; const Ent *e = nullptr;
	for (const Ent &o : ents) if (o.type == E_PLAYERSEEKER && !o.removed) { e = &o; break; }
	float x = (float)(e ? e->x : 0) - 160.f, y = (float)(e ? e->y : 0) - 90.f;
	x = fmaxf((float)r.left(), fminf(x, (float)(r.right() - 320))); y = fmaxf((float)r.top(), fminf(y, (float)(r.bottom() - 180)));
	return v2(x, y);
}
static V2 eightWayNormal(V2 vec) { // Calc.EightWayNormal
	if (vec.x == 0.f && vec.y == 0.f) return v2(0.f, 0.f);
	vec = angleToVec(floorf((v2angle(vec) + (float)M_PI / 8.f) / ((float)M_PI / 4.f)) * ((float)M_PI / 4.f), 1.f);
	if (fabsf(vec.x) < 0.5f) vec.x = 0.f; else if (fabsf(vec.y) < 0.5f) vec.y = 0.f;
	return vec;
}
static void psCreateTrail(int i) { trailAddSprite(psk.spr, (float)ents[(size_t)i].x, (float)ents[(size_t)i].y, psk.spr.scx * (float)psk.facing, psk.spr.scy, 0x99E550FFu, 0 + 1, 1.f); } // PlayerSeeker.CreateTrail: Scale.X *= facing; TrailManager.Add(this, Seeker.TrailColor)
static void psDash(int i, V2 dir) { // PlayerSeeker.Dash (DirectionalShake / rumble are presentation)
	if (psk.dashTimer <= 0.f) { psCreateTrail(i); psk.trailTimerA = 0.1f; psk.trailTimerB = 0.25f; }
	psk.dashTimer = 0.3f;
	psk.dashDirection = dir;
	if (psk.dashDirection.x == 0.f && psk.dashDirection.y == 0.f) psk.dashDirection.x = (float)psk.facing;
	if (psk.dashDirection.x != 0.f) psk.facing = psk.dashDirection.x > 0.f ? 1 : -1;
	psk.speed = psk.dashDirection * 400.f;
	psk.spr.play("attacking");
	Audio::Play("event:/game/05_mirror_temple/seeker_dash", (float)ents[i].x, (float)ents[i].y);
	if (psk.dashDirection.x == 0.f) { psk.spr.scx = 0.6f; psk.spr.scy = 1.4f; } else { psk.spr.scx = 1.4f; psk.spr.scy = 0.6f; }
}
static void psOnCollide(int i, int hit, int dx, int dy) { // PlayerSeeker.OnCollide(CollisionData)
	Ent &e = ents[i];
	if (psk.dashTimer <= 0.f) { // no dash: just stop
		if (dx != 0) psk.speed.x = 0.f;
		if (dy != 0) psk.speed.y = 0.f;
		return;
	}
	if (hit >= 0 && ents[hit].type == E_SEEKERBARRIER) Audio::Play("event:/game/05_mirror_temple/seeker_hit_lightwall", (float)e.x, (float)e.y); // OnReflectSeeker flash is presentation
	else Audio::Play("event:/game/05_mirror_temple/seeker_hit_normal", (float)e.x, (float)e.y);
	if (dx != 0) { psk.speed.x *= -0.8f; psk.spr.scx = 0.6f; psk.spr.scy = 1.4f; }
	else if (dy != 0) { psk.speed.y *= -0.8f; psk.spr.scx = 1.4f; psk.spr.scy = 0.6f; }
	if (hit >= 0 && ents[hit].type == E_CRACKED) { celesteFreeze(0.15f); crackedBreak(ents[hit]); } // TempleCrackedBlock.Break
}
static bool psMoveHExact(int i, int move) { // Actor.MoveHExact (Hitbox(10, 10, -5, -5))
	int sg = move > 0 ? 1 : -1;
	while (move != 0) {
		int hit = solidFirst(ents[i].x - 5 + sg, ents[i].y - 5, ents[i].x + 5 + sg, ents[i].y + 5);
		if (hit != -1) { ents[i].remX = 0; psOnCollide(i, hit, sg, 0); return true; }
		ents[i].x += sg; move -= sg;
	}
	return false;
}
static bool psMoveVExact(int i, int move) {
	int sg = move > 0 ? 1 : -1;
	while (move != 0) {
		int hit = solidFirst(ents[i].x - 5, ents[i].y - 5 + sg, ents[i].x + 5, ents[i].y + 5 + sg);
		if (hit != -1) { ents[i].remY = 0; psOnCollide(i, hit, 0, sg); return true; }
		ents[i].y += sg; move -= sg;
	}
	return false;
}
static void psMoveH(int i, float amt) { ents[i].remX += amt; int n = roundEven(ents[i].remX); if (n) { ents[i].remX -= n; psMoveHExact(i, n); } } // Actor.MoveH
static void psMoveV(int i, float amt) { ents[i].remY += amt; int n = roundEven(ents[i].remY); if (n) { ents[i].remY -= n; psMoveVExact(i, n); } }

static void psIntroSequence(int i) { // IEnumerator IntroSequence
	Co &c = psk.intro;
	CO_BEGIN(c)
	YIELD(c, 1);
	glitchValue = 0.05f; // Glitch.Value = 0.05
	if (player.state != StDummy) { player.setState(StDummy); player.csPlay("asleep"); player.facing = 1; player.dummyGravity = false; player.dummyAutoAnimate = false; } // Player.StartTempleMirrorVoidSleep
	WAIT(c, 2, 3.0f);
	psk.tween = true; psk.tweenNew = true; psk.tweenT = 0.f; psk.camFromX = camX; psk.camFromY = camY; // Tween.Create(Oneshot, SineInOut, 2f, start: true): updates from the next frame
	WAIT(c, 3, 2.0f);
	WAIT(c, 4, 1.0f); // shaker + BreakOutParticles + rumble
	WAIT(c, 5, 1.0f);
	Audio::Play("event:/game/05_mirror_temple/seeker_statue_break", (float)ents[i].x, (float)ents[i].y);
	psk.spr.play("hatch");
	psk.enabled = true;
	WAIT(c, 6, 0.8f);
	WAIT(c, 7, 0.7f);
	CO_END(c)
}

static void psEnd() { // PlayerSeeker.End -> Level.OnEndOfFrame: back to c-00 with the WakeUp intro
	timeRate = 1.f; levelCanRetry = true; csCamFree = false; distortAnxiety = 0.f; glitchValue = 0.f; glTwT = -1.f; sessColorGrade = ""; // Glitch.Value = 0, Distort.Anxiety = 0, Session.ColorGrade = null
	const Room &from = map.rooms[curRoom]; int to = -1;
	for (size_t k = 0; k < map.rooms.size(); k++) if (map.rooms[k].name == "c-00") to = (int)k;
	if (to < 0) { game_log("PlayerSeeker.End: room c-00 missing"); return; }
	int px = from.left(), py = from.top(); // GetSpawnPoint(new Vector2(Bounds.Left, Bounds.Top)) of the room being left
	enterRoom(to, true, px, py);
	player.setState(StIntroWake); player.introTimer = 189; Audio::SetMusicParam("fade", 1.f); // IntroTypes.WakeUp (as the C-side portal arrival in cutscenes/ch5.cpp)
	respawnX = player.x; respawnY = player.y;
	wipeInLeft = WIPE_ENTRY; entryWipeStart(); // LoadLevel(WakeUp) starts a SpotlightWipe in
	game_log("PlayerSeeker.End -> c-00");
}

void psOnPlayer(int i, int hl, int ht, int hr, int hb) { // PlayerSeeker.OnPlayer (PlayerCollider with the seeker's own 10x10 hitbox)
	Ent &e = ents[i];
	if (player.dead || !overlap(hl, ht, hr, hb, e.x - 5, e.y - 5, e.x + 5, e.y + 5)) return;
	deathActionFn = psEnd; deathActionDelay = 0.3f; deathActionWaited = false; // playerDeadBody.DeathAction = End; ActionDelay = 0.3
	player.die("playerseeker", true, (float)(player.x - e.x), (float)(player.y - e.y), false, true); // Die(direction, evenIfInvincible: true, registerDeathInStats: false)
	timeRate = 0.25f; // Engine.TimeRate = 0.25f
}

void updatePlayerSeeker(int i) {
	if (!psk.awake) { // Awake: ColorGrade / ScreenPadding are presentation; CanRetry = false. The camera belongs to the sequence (the Player is not InControl)
		psk.awake = true; levelCanRetry = false; csCamFree = true; sessColorGrade = "templevoid"; // Session.ColorGrade = "templevoid"; ScreenPadding = 32 is not modelled
		psk.spr.create("seeker"); psk.spr.play("statue");
		if (!psk.spr.data) game_log("PlayerSeeker: the 'seeker' sprite is missing from sprites.txt (run tools/regen.sh)");
	}
	for (Ent &b : ents) if (b.type == E_SEEKERBARRIER) b.collidable = true;
	// base.Update(): Sprite, ..., Coroutine, Tween (component order)
	psk.spr.update(DT);
	if (psk.spr.lastFrameEv == "flipMouth" || psk.spr.lastFrameEv == "flipEyes") psk.facing = -psk.facing; // OnLastFrame
	psk.spr.lastFrameEv.clear();
	psIntroSequence(i);
	if (psk.tween && psk.tweenNew) psk.tweenNew = false; // a component added during Components.Update first updates next frame
	else if (psk.tween) { // the tween's OnUpdate: Camera.Position = from + (CameraTarget - from) * Eased
		psk.tweenT += DT;
		float p = fminf(psk.tweenT / 2.0f, 1.f), eased = easeSineInOut(p); V2 t = psCameraTarget();
		camX = psk.camFromX + (t.x - psk.camFromX) * eased; camY = psk.camFromY + (t.y - psk.camFromY) * eased;
		if (p >= 1.f) psk.tween = false;
	}
	psk.spr.scx = approach(psk.spr.scx, 1.f, 2.f * DT); psk.spr.scy = approach(psk.spr.scy, 1.f, 2.f * DT);
	if (psk.enabled && psk.spr.currentId != "hatch") {
		if (psk.dashTimer > 0.f) {
			psk.speed = v2approach(psk.speed, v2(0.f, 0.f), 800.f * DT);
			psk.dashTimer -= DT;
			if (psk.dashTimer <= 0.f) psk.spr.play("spotted");
			if (psk.trailTimerA > 0.f) { psk.trailTimerA -= DT; if (psk.trailTimerA <= 0.f) psCreateTrail(i); }
			if (psk.trailTimerB > 0.f) { psk.trailTimerB -= DT; if (psk.trailTimerB <= 0.f) psCreateTrail(i); }
		} else {
			V2 aim = v2((float)input.moveX, (float)input.moveY); // Input.Aim.Value (VirtualJoystick normalized)
			V2 val2 = safeNorm(aim);
			psk.speed = psk.speed + val2 * (600.f * DT);
			float num = v2len(psk.speed);
			if (num > 120.f) { num = approach(num, 120.f, DT * 700.f); psk.speed = safeNorm(psk.speed, num); }
			if (val2.y == 0.f) psk.speed.y = approach(psk.speed.y, 0.f, 400.f * DT);
			if (val2.x == 0.f) psk.speed.x = approach(psk.speed.x, 0.f, 400.f * DT);
			if (v2len(val2) > 0.f && psk.spr.currentId == "idle") {
				psk.spr.play("spotted");
				Audio::Play("event:/game/05_mirror_temple/seeker_playercontrolstart");
			}
			int num2 = psk.facing > 0 ? 1 : -1, num3 = psk.speed.x > 0.f ? 1 : psk.speed.x < 0.f ? -1 : 0;
			int aimSx = aim.x > 0.f ? 1 : aim.x < 0.f ? -1 : 0;
			if (num3 != 0 && num2 != num3 && aimSx == num3 && fabsf(psk.speed.x) > 20.f && psk.spr.currentId != "flipMouth" && psk.spr.currentId != "flipEyes") psk.spr.play("flipMouth");
			if (input.dashPressed()) psDash(i, eightWayNormal(aim)); // Input.Dash.Pressed
		}
		psMoveH(i, psk.speed.x * DT);
		psMoveV(i, psk.speed.y * DT);
		{ const Room &r = map.rooms[curRoom]; Ent &t = ents[i]; // Position = Position.Clamp(Bounds.X, Y, Right, Bottom)
		  t.x = (int)fmaxf((float)r.left(), fminf((float)t.x, (float)r.right())); t.y = (int)fmaxf((float)r.top(), fminf((float)t.y, (float)r.bottom())); }
		if (!player.dead) {
			Ent &t = ents[i]; Player &p = player;
			float dx = (float)t.x - (float)p.x, dy = (float)t.y - (float)p.y, num4 = sqrtf(dx * dx + dy * dy);
			if (num4 < 200.f && p.csAnimOn && p.csSpr.currentId == "asleep") { p.csSpr.rate = 2.f; p.csPlay("wakeUp"); }
			else if (num4 < 100.f && !(p.csAnimOn && p.csSpr.currentId == "wakeUp")) {
				p.csSpr.rate = 1.f; p.csPlay("runFast");
				p.facing = !((float)t.x > (float)p.x) ? 1 : -1;
			}
			V2 pc = playerCenter();
			if (num4 < 50.f && psk.dashTimer <= 0.f) psDash(i, safeNorm(pc - skPos(t)));
			timeRate = 0.5f + fmaxf(0.f, fminf((num4 - 60.f) / (220.f - 60.f), 1.f)) * 0.5f; // Engine.TimeRate = Calc.ClampedMap(num4, 60, 220, 0.5)
			V2 ct = psCameraTarget();
			float k = 1.f - (float)pow(0.009999999776482582, (double)DT);
			camX += (ct.x - camX) * k; camY += (ct.y - camY) * k; // Camera.Position += (CameraTarget - Camera.Position) * (1 - 0.01^dt)
			distortAnxiety = (1.f - fmaxf(0.f, fminf(num4 / 200.f, 1.f))) * 0.25f + prFloat() * 0.05f; // Distort.Anxiety = ClampedMap(num4, 0, 200, 0.25, 0) + Random(0.05)
			distortAnxietyOriginX = ((float)p.x - camX) / 320.f; distortAnxietyOriginY = 0.f; // AnxietyOrigin = (player.X, Camera.Top) - Camera.Position over (320, 180)
		} else timeRate = approach(timeRate, 1.f, 1.f * DT);
	}
	for (Ent &b : ents) if (b.type == E_SEEKERBARRIER) b.collidable = false;
}

// ---- SeekerStatue (hatch: 0 Distance, 1 PlayerRightOfX; sprite "seeker" statue -> hatch)
void updateSeekerStatue(int i) {
	Ent &e = ents[i]; Sprite &sp = entSprs[(size_t)e.cy];
	sp.update(DT);
	if (sp.lastFrameEv == "hatch") { // OnLastFrame("hatch"): a Seeker(data, offset) with Light.Alpha = 0 is added and the statue removes itself
		sp.lastFrameEv.clear();
		tmplSeekerSpawns.push_back(e.d); e.removed = true;
		return;
	}
	sp.lastFrameEv.clear();
	if (player.dead || sp.currentId != "statue") return;
	bool flag = false;
	if ((e.d.flags & 1) == 0) { float dx = (float)player.x - (float)e.d.x, dy = (float)player.y - (float)e.d.y; if (sqrtf(dx * dx + dy * dy) < 220.f) flag = true; } // Hatch.Distance
	else if ((float)player.x > (float)e.d.x + 32.f) flag = true; // Hatch.PlayerRightOfX
	if (flag) { sp.play("hatch"); Audio::Play("event:/game/05_mirror_temple/seeker_statue_break", (float)e.d.x, (float)e.d.y); } // BreakOutParticles / Alarm are presentation
}

// ---- TempleBigEyeball: the periodic shockwave (Update before it is triggered)
float clampedMapRange(float val, float mn, float mx, float newMin, float newMax) { return fmaxf(0.f, fminf((val - mn) / (mx - mn), 1.f)) * (newMax - newMin) + newMin; } // Calc.ClampedMap
void eyeballShockwaveTick(int i) {
	Ent &e = ents[i]; // e.timer = shockwaveTimer (2 at construction), e.up = shockwaveFlag, e.flag = triggered
	if (e.flag || e.timer <= 0.f) return;
	e.timer -= DT;
	if (e.timer <= 0.f) {
		if (!player.dead) {
			e.timer = clampedMapRange(fabsf((float)e.d.x - (float)player.x), 100.f, 500.f, 2.f, 3.f);
			e.up = !e.up;
			if (e.up) e.timer -= 1.f;
		}
		tmplShockSpawns.push_back({(float)e.d.x + 50.f, (float)e.d.y}); // Scene.Add(Pooler.Create<TempleBigEyeballShockwave>().Init(Center + (50, 0)))
	}
}

// ---- TempleBigEyeballShockwave: fx / fy = Position, e.flag = hasHitPlayer
void updateEyeShockwave(int i) {
	Ent &e = ents[i];
	e.fx -= 300.f * DT; e.pct = approach(e.pct, 1.f, DT * 4.f); // distortionAlpha
	if (e.fx < (float)(map.rooms[curRoom].left() - 20)) e.removed = true; // RemoveSelf
}
void eyeShockwaveOnPlayer(int i, int hl, int ht, int hr, int hb) { // PlayerCollider: Hitbox(48, 200, -30, -100) against the hurtbox
	Ent &e = ents[i];
	if (!ovf((float)hl, (float)ht, (float)hr, (float)hb, e.fx - 30.f, e.fy - 100.f, e.fx + 18.f, e.fy + 100.f)) return;
	if (player.state != StDash) {
		player.spdX = -100.f;
		if (player.spdY > 30.f) player.spdY = 30.f;
		if (!e.flag) { Audio::Play("event:/game/05_mirror_temple/eye_pulse", (float)player.x, (float)player.y); e.flag = true; }
	}
}

// Scene.Add during the frame: the new entities exist from the end of the frame (called after updateEntities(false))
void templePostUpdate() {
	for (const ShockwaveSpawn &s : tmplShockSpawns) {
		Ent e; e.type = E_EYESHOCK; e.d.type = E_EYESHOCK; e.x = (int)s.x; e.y = (int)s.y; e.w = e.h = 0; e.fx = s.x; e.fy = s.y; e.flag = false; e.pct = 0.f; e.collidable = true;
		e.roomIdx = curRoom; e.entIdx = (int)ents.size();
		ents.push_back(e); // Init: Position, Collidable = true, hasHitPlayer = false
	}
	tmplShockSpawns.clear();
	std::vector<EntData> spawns; spawns.swap(tmplSeekerSpawns);
	for (const EntData &d : spawns) { // Seeker(EntityData, offset): Position = data.Position, patrol points = the statue's nodes
		Ent e; e.d = d; e.d.type = E_SEEKER; e.type = E_SEEKER; e.x = d.x; e.y = d.y; e.w = e.h = 0; e.startX = d.x; e.startY = d.y; e.roomIdx = curRoom; e.entIdx = (int)ents.size();
		SeekerData s; s.state = -1;
		for (size_t k = 0; k + 1 < d.tiles.size(); k += 2) s.patrol.push_back(v2((float)(int16_t)d.tiles[k], (float)(int16_t)d.tiles[k + 1]));
		int sum = 0; for (char ch : map.rooms[curRoom].name) sum += (unsigned char)ch;
		s.rnd.init(sum);
		e.aux = (int)skd.size(); skd.push_back(s);
		ents.push_back(e);
		int idx = (int)ents.size() - 1;
		skSetState(idx, SkIdle); // Added: state 0
		SeekerData &t = skd[ents[idx].aux]; float dx = (float)player.x - (float)ents[idx].x; // Awake: SnapFacing
		t.facing = (player.dead || dx == 0) ? 1 : dx > 0 ? 1 : -1;
	}
}

void templeDraw(const Ent &e, float cx, float cy, bool front) {
	if (e.type == E_SEEKERSTATUE && !front && !e.removed) entSprs[(size_t)e.cy].render((float)e.d.x, (float)e.d.y, cx, cy); // Depth 8999
	else if (e.type == E_PLAYERSEEKER && front && psk.spr.data) { // Render: Scale.X *= Facing
		Sprite &s = psk.spr; float sx = s.scx; s.scx = sx * (float)psk.facing; s.render((float)e.x, (float)e.y, cx, cy); s.scx = sx;
		if (e.visible) lightingAdd((float)e.x, (float)e.y, 0xFFFFFFFFu, 1.f, 32.f, 64.f); // VertexLight(White, 1, 32, 64)
	}
}

void eyeballComplete() { completeNoSpotlight = true; levelComplete(); } // TempleBigEyeball.Burst: level.CompleteArea(spotlightWipe: false)
