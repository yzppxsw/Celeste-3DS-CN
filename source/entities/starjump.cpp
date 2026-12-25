// starjump.cpp - StarJumpController, StarJumpBlock, FallEffects and CS06_StarJumpEnd (Celeste/StarJumpController.cs, StarJumpBlock.cs, FallEffects.cs, CS06_StarJumpEnd.cs):
// the star jump at the end of the Reflection start, and the panic attack at its top.
// Ported in fxlevel.cpp / reflfall.cpp: TrailManager (Badeline circling), BackgroundFadeIn, OverworldReflectionsFall; Level.Bloom.Base (SetBloom) and SnapColorGrade as state only.
// Distort.Anxiety is set in cs06StarJumpEndPost. Not modelled: Displacement bursts, VertexLight, the tentacle sprites' light, Input.Rumble,
// BadelineDummy.AutoAnimator / light fade.
#include "game_internal.h"

// ------------------------------------------------------------------ StarJumpController (the rays behind the star blocks; `starClimbController` in the map, also added by CS06_Campfire.OnEnd)
SjController sjc;
// lvCamOffYSet / lvCamOffYOn (game.cpp): Level.CameraOffset.Y while the controller drives it (-12.8 / -38.4); cameraTargetAt adds it instead of the room's offset
static void sjRayReset(SjRay &r) { r.percent = 0.f; r.x = decoRandFM(320.f); r.y = decoRandFM(580.f); r.duration = 4.f + decoRandF() * 8.f; r.width = (float)(8 + decoRandI(72)); r.length = (float)(20 + decoRandI(180)); }
static void sjControllerAdd() { // StarJumpController ctor + Added
	if (sjc.on) return;
	sjc = SjController(); sjc.on = true;
	for (SjRay &r : sjc.rays) { sjRayReset(r); r.percent = decoRandF(); }
	const Room &r = map.rooms[curRoom];
	sjc.minY = (float)(r.top() + 80); sjc.maxY = (float)(r.top() + 1800);
	sessAudio.Music.SetEvent("event:/music/lvl6/starjump");
	sessAudio.Music.Layer(1, 1.f); sessAudio.Music.Layer(2, 0.f); sessAudio.Music.Layer(3, 0.f); sessAudio.Music.Layer(4, 0.f); sessAudio.Apply();
	lvCamOffYOn = true; lvCamOffYSet = -12.8f; // the room's CameraOffset (levelData.CameraOffset * 32)
}
static void sjControllerRemove() { sjc.on = false; lvCamOffYOn = false; }
void sjControllerUpdate() { // Update + UpdateBlockFill
	if (!sjc.on) return;
	if (!player.dead) {
		float centerY = csPcy();
		sessAudio.Music.Layer(1, styClampedMap(centerY, sjc.maxY, sjc.minY, 1.f, 0.f));
		sessAudio.Music.Layer(2, styClampedMap(centerY, sjc.maxY, sjc.minY));
		sessAudio.Apply();
		if (lvCamOffYSet == -38.4f) {
			if (player.state != StStarFly) { sjc.camOffTimer += DT; if (sjc.camOffTimer >= 0.5f) { sjc.camOffTimer = 0.f; lvCamOffYSet = -12.8f; } }
			else sjc.camOffTimer = 0.f;
		} else if (player.state == StStarFly) {
			sjc.camOffTimer += DT; if (sjc.camOffTimer >= 0.1f) { sjc.camOffTimer = 0.f; lvCamOffYSet = -38.4f; }
		} else sjc.camOffTimer = 0.f;
	} else { sessAudio.Music.Layer(1, 1.f); sessAudio.Music.Layer(2, 0.f); sessAudio.Apply(); }
	float vx = cosf(-1.6707964f), vy = sinf(-1.6707964f), v2x = -vy, v2y = vx; int num = 0;
	for (SjRay &r : sjc.rays) {
		if (r.percent >= 1.f) sjRayReset(r);
		r.percent += DT / r.duration; r.y += 8.f * DT;
		float num2 = styMod(r.x - camX * 0.9f, 320.f), num3 = -200.f + styMod(r.y - camY * 0.7f, 580.f);
		float x = (float)(int)num2, y = (float)(int)num3;
		float yoyo = r.percent <= 0.5f ? r.percent * 2.f : 1.f - (r.percent - 0.5f) * 2.f, k = easeCubeInOut(yoyo) * 0.25f;
		float px[4] = {x + v2x * r.width + vx * r.length, x - v2x * r.width, x + v2x * r.width, x - v2x * r.width - vx * r.length}, py[4] = {y + v2y * r.width + vy * r.length, y - v2y * r.width, y + v2y * r.width, y - v2y * r.width - vy * r.length};
		static const int idx[6] = {0, 1, 2, 1, 2, 3};
		for (int q = 0; q < 6; q++) { sjc.vx[num] = px[idx[q]]; sjc.vy[num] = py[idx[q]]; sjc.va[num] = k; num++; }
	}
	sjc.vcount = num;
}
// Sutherland-Hodgman clip of a triangle against the block rectangle, emitted as a fan
static void sjClipTri(const float *xs, const float *ys, float k, float L, float T, float R, float B, std::vector<PVtx> &out) {
	float px[12], py[12]; int n = 3; for (int i = 0; i < 3; i++) { px[i] = xs[i]; py[i] = ys[i]; }
	for (int edge = 0; edge < 4 && n > 0; edge++) {
		float nx[12], ny[12]; int m = 0;
		for (int i = 0; i < n; i++) {
			int j = (i + 1) % n; float ax = px[i], ay = py[i], bx = px[j], by = py[j];
			float da = edge == 0 ? ax - L : edge == 1 ? R - ax : edge == 2 ? ay - T : B - ay, db = edge == 0 ? bx - L : edge == 1 ? R - bx : edge == 2 ? by - T : B - by;
			if (da >= 0.f) { nx[m] = ax; ny[m] = ay; m++; }
			if ((da >= 0.f) != (db >= 0.f)) { float t = da / (da - db); nx[m] = ax + (bx - ax) * t; ny[m] = ay + (by - ay) * t; m++; }
		}
		n = m; for (int i = 0; i < n; i++) { px[i] = nx[i]; py[i] = ny[i]; }
	}
	for (int i = 1; i + 1 < n; i++) {
		float cr = 0xa3 / 255.f * k, cg = 1.f * k, cb = 1.f * k; // a3ffff * 0.25 * ease
		out.push_back(styVtx(px[0], py[0], cr, cg, cb, k)); out.push_back(styVtx(px[i], py[i], cr, cg, cb, k)); out.push_back(styVtx(px[i + 1], py[i + 1], cr, cg, cb, k));
	}
}

// ------------------------------------------------------------------ StarJumpBlock (E_STARJUMP): the fill = the controller's block-fill buffer, then the railing / edge images
std::vector<SjBlock> sjBlocks; // by ent index
static bool sjOpen(const Ent &self, float x, float y) { // !Scene.CollideCheck<StarJumpBlock>(Position + (x + 4, y + 4))
	float px = (float)self.x + x + 4.f, py = (float)self.y + y + 4.f;
	for (const Ent &o : ents) if (o.type == E_STARJUMP && !o.removed && px >= (float)o.x && px < (float)(o.x + o.w) && py >= (float)o.y && py < (float)(o.y + o.h)) return false;
	return true;
}
static int sjFrame(const char *prefix, int count, int pick) { char n[64]; snprintf(n, sizeof n, "objects/starjumpBlock/%s%02d", prefix, pick % count); return findSub(n); }
static int sjChoose(const char *prefix, int count) { return sjFrame(prefix, count, decoRandI(count)); } // Calc.Random.Choose(list)
static int sjMod(int x, int m) { return ((x % m) + m) % m; }
static void sjBlockBuild(size_t ei) { // StarJumpBlock.Awake: the images
	const Ent &e = ents[ei]; SjBlock &b = sjBlocks[ei]; b.imgs.clear();
	float W = (float)e.w, H = (float)e.h; float X = (float)e.x;
	auto add = [&](int sub, float x, float y, bool center, float sx = 1.f, float sy = 1.f) { SjImg im; im.sub = sub; im.x = x; im.y = y; im.center = center; im.sx = sx; im.sy = sy; b.imgs.push_back(im); };
	for (int i = 8; (float)i < W - 8.f; i += 8) {
		if (sjOpen(e, (float)i, -8.f)) { add(sjChoose("edgeH", 4), (float)(i + 4), 4.f, true); add(sjFrame("railing", 7, sjMod((int)(X + (float)i) / 8, 7)), (float)i, -8.f, false); }
		if (sjOpen(e, (float)i, H)) add(sjChoose("edgeH", 4), (float)(i + 4), H - 4.f, true, 1.f, -1.f);
	}
	for (int j = 8; (float)j < H - 8.f; j += 8) {
		if (sjOpen(e, -8.f, (float)j)) add(sjChoose("edgeV", 4), 4.f, (float)(j + 4), true, -1.f, 1.f);
		if (sjOpen(e, W, (float)j)) add(sjChoose("edgeV", 4), W - 4.f, (float)(j + 4), true);
	}
	{ // top-left corner
		int s6 = -1; float sx = 1.f;
		if (sjOpen(e, -8.f, 0.f) && sjOpen(e, 0.f, -8.f)) { s6 = sjChoose("corner", 4); sx = -1.f; add(sjFrame("leftrailing", 7, sjMod((int)X / 8, 7)), 0.f, -8.f, false); }
		else if (sjOpen(e, -8.f, 0.f)) { s6 = sjChoose("edgeV", 4); sx = -1.f; }
		else if (sjOpen(e, 0.f, -8.f)) { s6 = sjChoose("edgeH", 4); add(sjFrame("railing", 7, sjMod((int)X / 8, 7)), 0.f, -8.f, false); }
		add(s6, 4.f, 4.f, true, sx, 1.f);
	}
	{ // top-right corner
		int s9 = -1;
		if (sjOpen(e, W, 0.f) && sjOpen(e, W - 8.f, -8.f)) { s9 = sjChoose("corner", 4); add(sjFrame("rightrailing", 7, sjMod((int)(X + W) / 8 - 1, 7)), W - 8.f, -8.f, false); }
		else if (sjOpen(e, W, 0.f)) s9 = sjChoose("edgeV", 4);
		else if (sjOpen(e, W - 8.f, -8.f)) { s9 = sjChoose("edgeH", 4); add(sjFrame("railing", 7, sjMod((int)(X + W) / 8 - 1, 7)), W - 8.f, -8.f, false); }
		add(s9, W - 4.f, 4.f, true);
	}
	{ // bottom-left corner
		int s12 = -1; float sx = 1.f;
		if (sjOpen(e, -8.f, H - 8.f) && sjOpen(e, 0.f, H)) { s12 = sjChoose("corner", 4); sx = -1.f; }
		else if (sjOpen(e, -8.f, H - 8.f)) { s12 = sjChoose("edgeV", 4); sx = -1.f; }
		else if (sjOpen(e, 0.f, H)) s12 = sjChoose("edgeH", 4);
		add(s12, 4.f, H - 4.f, true, sx, -1.f);
	}
	{ // bottom-right corner
		int s13 = -1;
		if (sjOpen(e, W, H - 8.f) && sjOpen(e, W - 8.f, H)) s13 = sjChoose("corner", 4);
		else if (sjOpen(e, W, H - 8.f)) s13 = sjChoose("edgeV", 4);
		else if (sjOpen(e, W - 8.f, H)) s13 = sjChoose("edgeH", 4);
		add(s13, W - 4.f, H - 4.f, true, 1.f, -1.f);
	}
}
void sjRoomLoad() { // StarJumpBlock.Awake of every block, after they all exist (Open() looks at the other blocks)
	sjControllerRemove(); sjBlocks.clear(); sjBlocks.resize(ents.size());
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_STARJUMP) sjBlockBuild(i);
}
void sjBlockRender(const Ent &e, float cx, float cy) { // depth -10000
	size_t ei = (size_t)(&e - &ents[0]); if (e.removed) return;
	float bx = (float)e.x - cx, by = (float)e.y - cy, w = (float)e.w, h = (float)e.h;
	if (bx + w < 0 || by + h < 0 || bx > (float)VIEW_W || by > (float)VIEW_H) { /* the images (rails) hang 8px outside */ }
	if (sjc.on) { // the block-fill buffer: Color.Lerp(Black, LightSkyBlue, 0.3), then the controller's rays
		rect(bx, by, w, h, 0x293E4BFFu);
		if (sjc.vcount > 0) {
			std::vector<PVtx> out;
			for (int t = 0; t + 2 < sjc.vcount; t += 3) {
				float xs[3] = {sjc.vx[t], sjc.vx[t + 1], sjc.vx[t + 2]}, ys[3] = {sjc.vy[t], sjc.vy[t + 1], sjc.vy[t + 2]};
				float mnx = fminf(xs[0], fminf(xs[1], xs[2])), mxx = fmaxf(xs[0], fmaxf(xs[1], xs[2])), mny = fminf(ys[0], fminf(ys[1], ys[2])), mxy = fmaxf(ys[0], fmaxf(ys[1], ys[2]));
				if (mxx < bx || mnx > bx + w || mxy < by || mny > by + h) continue;
				sjClipTri(xs, ys, sjc.va[t], bx, by, bx + w, by + h, out);
			}
			if (!out.empty()) styTris(out.data(), (int)out.size());
		}
	}
	if (ei < sjBlocks.size()) for (const SjImg &im : sjBlocks[ei].imgs) {
		if (im.sub < 0) continue; const Sub &u = subs[im.sub];
		if (im.center) drawSub(im.sub, floorf(bx + im.x), floorf(by + im.y), u.w * 0.5f, u.h * 0.5f, im.sx, im.sy);
		else drawSub(im.sub, floorf(bx + im.x), floorf(by + im.y), 0.f, 0.f, im.sx, im.sy);
	}
}

// ------------------------------------------------------------------ FallEffects (the streaks while Madeline falls)
FallFx fallFx;
void fallEffectsShow(bool visible) { // FallEffects.Show
	if (!fallFx.exists && visible) {
		fallFx = FallFx(); fallFx.exists = true;
		for (int i = 0; i < 50; i++) { fallFx.x[i] = (float)decoRandI(320); fallFx.y[i] = (float)decoRandI(180); fallFx.speed[i] = (float)(120 + decoRandI(120)); fallFx.color[i] = decoRandI(2); }
	}
	if (fallFx.exists) fallFx.enabled = visible;
	fallFx.speedMultiplier = 1.f;
}
void fallEffectsUpdate() {
	if (!fallFx.exists) return;
	for (int i = 0; i < 50; i++) fallFx.y[i] -= fallFx.speed[i] * fallFx.speedMultiplier * DT;
	fallFx.fade = approach(fallFx.fade, fallFx.enabled ? 1.f : 0.f, (fallFx.enabled ? 1.f : 4.f) * DT);
}
void fallEffectsRender(float cx, float cy) { // depth -1000000
	if (!fallFx.exists || fallFx.fade <= 0.f) return;
	for (int j = 0; j < 50; j++) {
		float num = 8.f * fallFx.speedMultiplier;
		float x = styMod(fallFx.x[j] - cx, 320.f), y = styMod(fallFx.y[j] - cy - 16.f, 212.f);
		uint32_t col = fallFx.color[j] ? 0xD3D3D300u : 0xFFFFFF00u; // White / LightGray
		rect(x - 0.f, y - num / 2.f, 1.f, num, col | (uint32_t)(fallFx.fade * 255.f));
	}
}

// ------------------------------------------------------------------ per-frame entity logic of this file (Update of Bonfire / StarJumpController / FallEffects) and their render hooks
static void sjSpriteSetFrame(Sprite &s, int f) { // Sprite.SetAnimationFrame
	if (!s.cur || s.cur->frames.empty()) return;
	s.frame = f % (int)s.cur->frames.size(); s.shown = s.cur->frames[(size_t)s.frame]; s.timer = 0.f;
}

// ------------------------------------------------------------------ CS06_StarJumpEnd (the panic attack at the top of the star jump, then the pull into the fall)
SjEnd sje; static BreathingRumbler sjRumbler;
void sjEndReset() { sje.shakingLoopSfx.Stop(); sje = SjEnd(); }
static float sjPX() { return (float)player.x + player.remX; }
static float sjPY() { return (float)player.y + player.remY; }
static void sjPlayerSet(float x, float y) { player.x = (int)floorf(x); player.remX = x - (float)player.x; player.y = (int)floorf(y); player.remY = y - (float)player.y; }
static int sjCenterX() { const Room &r = map.rooms[curRoom]; return r.left() + r.w / 2; } // Level.Bounds.Center.X
static NorthernLights *sjNorthernLights() { for (auto &b : styBg.backdrops) if (NorthernLights *n = dynamic_cast<NorthernLights *>(b.get())) return n; return nullptr; }
static void sjSetMusicLayer(int index) { for (int i = 1; i <= 3; i++) sessAudio.Music.Layer(i, index == i ? 1.f : 0.f); sessAudio.Apply(); }

void starJumpBegin(Actor *theo, float playerStartX, float playerStartY, float camStartX, float camStartY) { // new StarJumpController(); new CS06_StarJumpEnd(theo, player, playerStart, cameraStart)
	(void)theo;
	sjControllerAdd();
	sje.active = true; sje.waiting = true;
	sje.playerStartX = playerStartX; sje.playerStartY = playerStartY; sje.cameraStartX = camStartX; sje.cameraStartY = camStartY;
}

static Coro sjTentaclesAppear() { // TentaclesAppear
	switch (sje.tentacleIndex) {
	case 0: Audio::Play("event:/game/06_reflection/badeline_freakout_1"); break;
	case 1: Audio::Play("event:/game/06_reflection/badeline_freakout_2"); break;
	case 2: Audio::Play("event:/game/06_reflection/badeline_freakout_3"); break;
	default: Audio::Play("event:/game/06_reflection/badeline_freakout_4"); break;
	}
	if (!sje.hidingNorthernLights) { csSideStart([]() -> Coro { // NothernLightsDown
		NorthernLights *bg = sjNorthernLights();
		if (bg) while (bg->alphaMul > 0.f) { bg->alphaMul -= DT * 0.5f; co_await waitFrame(); }
	}()); sje.hidingNorthernLights = true; }
	levelShake();
	sje.anxietyFade += 0.1f;
	if (sje.tentacleIndex == 0) sjSetMusicLayer(3);
	int num = 400, num2 = 140;
	std::vector<std::pair<float, float>> list;
	list.push_back({camX + 160.f, camY + (float)num});
	list.push_back({camX + 160.f, camY + (float)num + 200.f});
	ReflTent *rt = tentacleCreate(0.f, 0, (int)sje.tentacles.size(), list); // Create(0, 0, tentacles.Count, list)
	rt->nodes[0] = {rt->nodes[0].first, camY + (float)num2};
	sje.tentacles.push_back(rt);
	sje.charactersSpinning = false;
	sje.tentacleIndex++;
	if (Actor *b = bdActor()) b->spr.play("angry");
	sje.maddySineTarget = 1.f;
	co_await waitFrame();
}
static Coro sjTentaclesGrab() {
	sje.maddySineTarget = 0.f;
	Audio::Play("event:/game/06_reflection/badeline_freakout_5");
	player.csPlay("tentacle_grab");
	co_await waitSeconds(0.1f);
	levelShake();
	sjRumbler = BreathingRumbler(); sje.hasRumbler = true; // Level.Add(rumbler = new BreathingRumbler())
}
static Coro sjBadelineCirclePlayer() {
	float offset = 0.f, dist = 0.f;
	if (Actor *b = bdActor()) { float dx = b->x - sjPX(), dy = b->y - sjPY(); dist = sqrtf(dx * dx + dy * dy); }
	sje.baddyCircling = true;
	while (sje.baddyCircling) {
		offset -= DT * 4.f;
		dist = approach(dist, 24.f, DT * 32.f);
		Actor *b = bdActor(); if (!b) co_return;
		b->x = sjPX() + cosf(offset) * dist; b->y = sjPY() + sinf(offset) * dist; // player.Position + Calc.AngleToVector(offset, dist)
		int num = (int)sgn(sjPX() - b->x);
		if (num != 0) b->facing = num;
		if (sceneOnInterval(0.1f)) trailAddActor(*b, 0xAC3232FF); // if (Level.OnInterval(0.1f)) TrailManager.Add(badeline, Player.NormalHairColor)
		co_await waitFrame();
	}
	if (Actor *b = bdActor()) {
		b->facing = -1;
		co_await sub(bdFloatTo(sjPX() + 40.f, sjPY() - 16.f, -1, false)); // badeline.FloatTo(player.Position + (40, -16), -1, faceDirection: false)
	}
}
static Coro sjCirclePlayerMove(float fx, float fy, float tx, float ty) { // Tween.Set(this, Oneshot, 0.5, CubeOut): player.Position = Lerp(from, to, t.Eased)
	for (float t = 0.f;;) { co_await waitFrame(); t += DT; float p = fminf(t / 0.5f, 1.f), e = easeCubeOut(p); sjPlayerSet(fx + (tx - fx) * e, fy + (ty - fy) * e); if (p >= 1.f) break; }
}
static Coro sjStartCirclingPlayer() {
	csSideStart(sjBadelineCirclePlayer());
	float fx = sjPX(), fy = sjPY();
	csSideStart(sjCirclePlayerMove(fx, fy, (float)sjCenterX(), fy));
	co_await waitFrame();
}
static Coro sjFeatherMinigame() {
	bmgStart(false, sje.hasRumbler ? &sjRumbler : nullptr); // breathing = new BreathingMinigame(winnable: false, rumbler)
	while (!bmg.pausing) co_await waitFrame();
}
static Coro sjEndFeatherMinigame() {
	sje.baddyCircling = false;
	bmg.pausing = false;
	while (!bmg.completed) co_await waitFrame();
}
static Coro sjBadelineFlyDown() {
	Actor *b = bdActor(); if (!b) co_return;
	b->spr.play("fallFast");
	bdf.speed = 600.f; bdf.accel = 1200.f; // FloatSpeed, FloatAccel
	co_await sub(bdFloatTo(b->x, camY + 200.f, 0, true)); // FloatTo(new Vector2(X, Camera.Y + 200), null, faceDirection: true, fadeLight: true)
	if (Actor *b2 = bdActor()) b2->dead = true; // badeline.RemoveSelf()
}
static Coro sjSpinCharacters() {
	Actor *b = bdActor(); if (!b) co_return;
	float maddyStartX = sjPX(), maddyStartY = sjPY(), baddyStartX = b->x, baddyStartY = b->y;
	float cx = (maddyStartX + baddyStartX) / 2.f, cy = (maddyStartY + baddyStartY) / 2.f;
	float dist = fabsf(maddyStartX - cx), timer = (float)M_PI / 2.f;
	player.csPlay("spin"); b->spr.play("spin"); b->facing = 1;
	while (sje.charactersSpinning) {
		int num = (int)(timer / ((float)M_PI * 2.f) * 14.f + 10.f);
		sjSpriteSetFrame(player.csSpr, num);
		if (!(b = bdActor())) co_return;
		sjSpriteSetFrame(b->spr, num + 7);
		float s = sinf(timer), c = cosf(timer);
		sjPlayerSet(cx - s * dist, cy - c * 8.f);
		b->x = cx + s * dist; b->y = cy + c * 8.f;
		timer += DT * 2.f;
		co_await waitFrame();
	}
	player.facing = 1;
	player.csPlay("fallSlow");
	if (!(b = bdActor())) co_return;
	b->facing = -1; b->spr.play("angry"); // AutoAnimator.Enabled = false
	float mfx = sjPX(), mfy = sjPY(), bfx = b->x, bfy = b->y;
	for (float p = 0.f; p < 1.f; p += DT * 3.f) {
		float e = easeCubeOut(p);
		sjPlayerSet(mfx + (maddyStartX - mfx) * e, mfy + (maddyStartY - mfy) * e);
		if (!(b = bdActor())) co_return;
		b->x = bfx + (baddyStartX - bfx) * e; b->y = bfy + (baddyStartY - bfy) * e;
		co_await waitFrame();
	}
}
static Coro sjNorthernLightsOffset(NorthernLights *bg) { // Tween.Set(this, Oneshot, 3, CubeInOut): bg.OffsetY = t.Eased * 32
	for (float t = 0.f;;) { co_await waitFrame(); t += DT; float p = fminf(t / 3.f, 1.f); if (bg) bg->offsetY = easeCubeInOut(p) * 32.f; if (p >= 1.f) break; }
}
static void sjTentacleNodes(float y0, float y1) { const float x = (float)sjCenterX(); for (ReflTent *t : sje.tentacles) { t->nodes[0] = {x, sjPY() + y0}; t->nodes[1] = {x, sjPY() + y1}; } }

std::vector<std::function<Coro()>> sjDreamingEvents() { return {sjTentaclesAppear, sjTentaclesGrab, sjFeatherMinigame, sjEndFeatherMinigame, sjStartCirclingPlayer}; } // Textbox.Say("ch6_dreaming", events)
static LvlWipePtr sjFinalWipe() { LvlWipePtr w = lvlWipeNew(false, []() { csEnd(false); }); w->Duration = 3.f; return w; } // new FadeWipe(level, wipeIn: false, EndCutscene) { Duration = 3 }
static Coro cs06StarJumpEnd() { // CS06_StarJumpEnd.Cutscene
	const Room &room = map.rooms[curRoom];
	sjControllerRemove(); // FindFirst<StarJumpController>()?.RemoveSelf()
	for (Ent &e : ents) if (e.type == E_STARJUMP && !e.removed) e.collidable = false;
	int center = room.left() + 160;
	float ccx = (float)center, ccy = (float)(room.top() + 150); // cutsceneCenter
	lvCamOffYOn = true; lvCamOffYSet = -30.f; // level.CameraOffset.Y = -30
	csSideStart(csCamTo(ccx - 160.f, ccy - 70.f, 1.5f, easeCubeOut));
	csSideStart(csCamToDelayed(ccx - 160.f, ccy - 120.f, 2.f, 1.5f)); // CameraTo(..., Ease.CubeInOut, delay 1.5)
	csSideStart(sjNorthernLightsOffset(sjNorthernLights()));
	player.dashes = 0;
	player.setState(StDummy);
	player.dummyGravity = false; player.dummyAutoAnimate = false;
	player.csPlay("fallSlow");
	player.dashes = 1;
	player.spdX = 0.f; player.spdY = -80.f;
	player.facing = 1; player.forceCameraUpdate = false;
	while (sqrtf(player.spdX * player.spdX + player.spdY * player.spdY) > 0.f || sjPX() != ccx || sjPY() != ccy) {
		csApproachV(&player.spdX, &player.spdY, 0.f, 0.f, 200.f * DT);
		float px = sjPX(), py = sjPY(); csApproachV(&px, &py, ccx, ccy, 64.f * DT); sjPlayerSet(px, py);
		co_await waitFrame();
	}
	player.csPlay("spin");
	co_await waitSeconds(3.5f);
	player.facing = 1;
	bdCreate(sjPX(), sjPY()); displacementAddBurst(sjPX(), sjPY(), 0.5f, 8.f, 48.f, 0.5f); // level.Add(badeline = new BadelineDummy(player.Position)); Displacement.AddBurst(player.Position, 0.5, 8, 48, 0.5)
	// level.Displacement.AddBurst(player.Position, 0.5f, 8f, 48f, 0.5f): the displacement shockwave is not modelled
	playerSplitParticles();
	Audio::Play("event:/char/badeline/maddy_split");
	if (Actor *b = bdActor()) b->facing = -1;
	{
		float sx = sjPX(), sy = sjPY(), tx = ccx - 30.f, ty = ccy;
		sje.maddySineAnchorY = ccy;
		for (float p = 0.f; p <= 1.f; p += 2.f * DT) {
			co_await waitFrame();
			if (p > 1.f) p = 1.f;
			float e = easeCubeOut(p);
			sjPlayerSet(sx + (tx - sx) * e, sy + (ty - sy) * e);
			if (Actor *b = bdActor()) { b->x = (float)center + ((float)center - (float)player.x); b->y = (float)player.y; } // badeline.Position = (center + (center - player.X), player.Y)
		}
	}
	sje.charactersSpinning = true;
	csSideStart(sjSpinCharacters());
	sjSetMusicLayer(2);
	co_await waitSeconds(1.f);
	co_await sub(csSay("CH6_DREAMING", sjDreamingEvents()));
	Audio::Play("event:/game/06_reflection/badeline_pull_whooshdown");
	csSideStart(sjBadelineFlyDown());
	co_await waitSeconds(0.7f);
	for (Ent &e : ents) if (!e.removed && (e.type == E_FEATHER || e.type == E_STARJUMP || e.type == E_JUMPTHRU)) { e.removed = true; e.collidable = false; } // FlyFeather / StarJumpBlock / JumpThru .RemoveSelf()
	levelShake();
	lvCamOffYSet = 0.f; // level.CameraOffset.Y = 0
	player.csPlay("tentacle_pull");
	player.spdY = 160.f;
	fallEffectsShow(true);
	for (float p = 0.f; p < 1.f; p += DT / 3.f) {
		player.spdY += DT * 100.f;
		if (player.x < room.left() + 32) player.x = room.left() + 32;
		if (player.x > room.right() - 32) player.x = room.right() - 32;
		if (p > 0.7f) lvCamOffYSet -= 100.f * DT;
		sjTentacleNodes(300.f, 600.f);
		fallFx.speedMultiplier += DT * 0.75f; // FallEffects.SpeedMultiplier
		co_await waitFrame();
	}
	Audio::Play("event:/game/06_reflection/badeline_pull_impact");
	fallEffectsShow(false);
	csFlash(); // level.Flash(Color.White)
	sessDreaming = false;
	lvCamOffYSet = 0.f;
	camX = sje.cameraStartX; camY = sje.cameraStartY; // level.Camera.Position = cameraStart
	levelSetBloom(0.f); // SetBloom(0)
	bonfireSetMode(2); // Bonfire.Mode.Smoking
	if (cfPlateauEnt >= 0) ents[(size_t)cfPlateauEnt].flag = true; // plateau.Remove(plateau.Occluder); (plateau.Depth = player.Depth + 10: it already draws behind the player)
	sjPlayerSet(sje.playerStartX, sje.playerStartY + 8.f); player.spdX = player.spdY = 0.f;
	player.csPlay("tentacle_dangling");
	player.facing = -1;
	if (Actor *t = cfTheo()) { t->x -= 24.f; t->spr.play("alert"); }
	for (ReflTent *t : sje.tentacles) { t->index = 0; t->nodes[0] = {(float)sjCenterX(), sjPY() + 32.f}; t->nodes[1] = {(float)sjCenterX(), sjPY() + 400.f}; t->snap(); }
	sje.shaking = true;
	sje.shakingLoopSfx.Play("event:/game/06_reflection/badeline_pull_rumble_loop");
	co_await sub(csSay("CH6_THEO_WATCHOUT"));
	Audio::Play("event:/game/06_reflection/badeline_pull_cliffbreak");
	sje.shakingLoopSfx.Stop();
	sje.shaking = false;
	if (cfPlateauEnt >= 0) {
		Ent &pl = ents[(size_t)cfPlateauEnt]; float posX = (float)(pl.x - 8), posY = (float)pl.y; // Plateau.Position (the hitbox starts 8 px right of it)
		float cxp = posX + 8.f + (float)pl.w * 0.5f, cyp = posY + (float)pl.h * 0.5f; // Plateau.Center
		for (int num2 = 0; (float)num2 < (float)pl.w; num2 += 8) {
			for (int k = 0; k < 2; k++) { float dx = (float)num2 + decoRandFM(8.f), dy = decoRandFM(8.f); DebrisPiece &d = debrisInit(posX + dx, posY + dy, '3'); debrisBlastFrom(d, cxp, cyp + 8.f); } // Debris.Init(.., '3').BlastFrom(Center + (0, 8))
		}
		pl.removed = true; pl.collidable = false; // plateau.RemoveSelf()
	}
	if (bonfire.ent >= 0) { ents[(size_t)bonfire.ent].removed = true; bonfire.loopSfx.Stop(); } // bonfire.RemoveSelf()
	levelShake();
	player.spdY = 160.f;
	player.csPlay("tentacle_pull"); player.forceCameraUpdate = false;
	LvlWipePtr wipe = sjFinalWipe();
	float tgtX = camX, tgtY = camY, stX = camX, stY = camY + 400.f;
	while (wipe->Percent < 1.f) {
		float e = easeCubeIn(wipe->Percent);
		camX = tgtX + (stX - tgtX) * e; camY = tgtY + (stY - tgtY) * e;
		player.spdY += 400.f * DT;
		sjTentacleNodes(300.f, 600.f);
		co_await waitFrame();
	}
}
static void cs06StarJumpEndPost() { // CS06_StarJumpEnd.Update (after its Coroutine component)
	if (sje.shaking) levelShake(0.2f);
	{ // CS06_StarJumpEnd.Update: anxietyJitter every 0.1 s, anxietySine = SineWave(0.3); Distort.Anxiety = anxietyFade * Max(0, jitter + sine * 0.6)
		static float jit = 0.f, cnt = 0.f; cnt = fmodf(cnt + 6.2831855f * 0.3f * DT + 25.132742f, 25.132742f);
		if (sceneOnInterval(0.1f)) jit = -0.1f + prFloat() * 0.2f;
		distortAnxiety = sje.anxietyFade * fmaxf(0.f, 0.f + jit + sinf(cnt) * 0.6f);
	}
	sje.maddySine = approach(sje.maddySine, sje.maddySineTarget, 12.f * DT);
	if (sje.maddySine > 0.f) sjPlayerSet(sjPX(), sje.maddySineAnchorY + sinf(sceneTime * 2.f) * 3.f * sje.maddySine);
}
static void cs06StarJumpEndEnd(bool skipped) { // CS06_StarJumpEnd.OnEnd
	if (sje.hasRumbler) { sjRumbler.removed = true; sje.hasRumbler = false; } // rumbler.RemoveSelf()
	bmg.active = false; // breathing?.RemoveSelf()
	levelSetBloom(0.f); // SetBloom(0)
	sessAudio.Music.Event = ""; sessAudio.Apply(); // Music.Event = null
	sje.shakingLoopSfx.Stop(); sje.shaking = false;
	sjControllerRemove(); csCamRelease();
	for (ReflTent *t : sje.tentacles) t->removed = true; sje.tentacles.clear(); // the scene's entities go with Level.UnloadLevel
	csSetFlag("plateau_2");
	levelSnapColorGrade(fxAreaColorGrade(fxArea())); // level.SnapColorGrade(AreaData.ColorGrade) (state only: no colour grading)
	sessDreaming = false; sess.firstLevel = false; // Session.Dreaming = false; Session.FirstLevel = false
	sje.active = false; sje.pendingLoad = skipped ? 1 : 2; // the room swap runs at the end of this frame (sjEndStarter)
}
static int sjRoomIndex(const char *name) { for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == name) return (int)i; return -1; }
bool sjEndStarter() { // CsReg: the waiting CS06_StarJumpEnd.Update (y <= Bounds.Top + 160 -> Start()), and the room swap OnEnd asked for
	if (sje.pendingLoad) {
		int mode = sje.pendingLoad; sje.pendingLoad = 0;
		if (mode == 1) { // WasSkipped: Session.Level = "00", RespawnPoint = GetSpawnPoint((Left, Bottom)), LoadLevel(None), FallEffects.Show(false), Music = lvl6/main
			int idx = sjRoomIndex("00"); if (idx < 0) return false;
			enterRoom(idx, true);
			fallEffectsShow(false);
			sessAudio.Music.Event = "event:/music/lvl6/main"; sessAudio.Apply();
		} else { // Engine.Scene = new OverworldReflectionsFall(level, callback)
			reflFallBegin([] {
				Audio::SetAmbience(nullptr);
				int idx = sjRoomIndex("04"); if (idx < 0) return;
				const Room &r = map.rooms[(size_t)idx];
				enterRoom(idx, true, r.left() + r.w / 2, r.top()); // GetSpawnPoint((Bounds.Center.X, Bounds.Top))
				player.setState(StReflectionFall); // LoadLevel(Player.IntroTypes.Fall)
				backgroundFadeInAdd(0x000000FF, 2.f, 30.f); // level.Add(new BackgroundFadeIn(Color.Black, 2, 30))
			});
		}
		return true;
	}
	if (!sje.active || !sje.waiting || player.dead) return false;
	if (player.y > map.rooms[curRoom].top() + 160) return false;
	sje.waiting = false;
	csStart("CS06_StarJumpEnd", cs06StarJumpEnd(), cs06StarJumpEndEnd);
	csPostStep = cs06StarJumpEndPost;
	return true;
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerStarjumpHooks() {
	csTickHooks.push_back(bonfireUpdate); csTickHooks.push_back(sjControllerUpdate); csTickHooks.push_back(fallEffectsUpdate);
		csHudHooks.insert(csHudHooks.begin(), []() { fallEffectsRender(camX, camY); }); // FallEffects (depth -1000000): under the screen wipes
	csAddStarter(sjEndStarter);
}
