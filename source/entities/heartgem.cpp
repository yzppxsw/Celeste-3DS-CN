// heartgem.cpp - HeartGem (Celeste/HeartGem.cs): Awake, Update, OnPlayer, OnHoldable and Render for the crystal hearts and the Farewell fake heart.
// The Collect / CollectRoutine / EndCutscene / RegisterAsCollected / Poem code lives in fakeheart.cpp (shared with the fake heart).
// Ent: counter 0 idle, 11 collected (white overlay frames), 12 gone. d.flags: fake | removeCameraTriggers << 1 (convert.py blackGem).
// One heart per room is modelled (the maps never hold two): HgData is re-initialised (Awake) when the entity changes.
// Not ported: MirrorReflection of the heart sprite beyond mirror.cpp's own list; AngryOshiro.StopControllingTime (the chase has no time control to stop here);
// Input.Rumble (no rumble on the 3DS for the heart's Medium pulse).
#include "game_internal.h"

HgData hg;
void hgClear() { hg = HgData(); }

static void hgInit(int i) { // HeartGem.Awake
	Ent &e = ents[(size_t)i]; HgData &g = hg; g = HgData(); e.collidable = true; // PlayerCollider + Hitbox(16, 16, -8, -8) exist from Awake (the spawners create the Ent with collidable = false)
	g.init = true; g.ent = i; g.room = curRoom; g.entIdx = e.entIdx; g.fake = e.d.flags & 1;
	int c = chapterOfMap(mapIndex); g.mode = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[c].side[s2] == mapIndex) g.mode = s2;
	g.ghost = !g.fake && areaSave().heart && !sess.heart; // IsGhost = !IsFake && SaveData Modes[mode].HeartGem
	char id[16]; if (g.fake) snprintf(id, sizeof id, "heartgem3"); else if (g.ghost) snprintf(id, sizeof id, "heartGemGhost"); else snprintf(id, sizeof id, "heartgem%d", g.mode);
	g.spr.create(id); g.spr.play("spin");
	g.scaleW.init(0.5f, 4.f);     // Wiggler.Create(0.5, 4): sprite.Scale = 1 + f * 0.25
	g.moveW.init(0.8f, 2.f); g.moveW.StartZero = true; // moveWiggler (StartZero)
	if (g.fake) {
		e.aux = -7;
		if ((player.x > e.x && !player.dead) || hasFlag("fake_heart")) { e.visible = false; e.collidable = false; fhRemoveCameraTrigger(e); e.removed = true; return; } // Alarm(0.0001): FakeRemoveCameraTrigger; RemoveSelf
		fhRightWall = fhAddBarrier((float)e.x + 160.f, (float)e.y - 200.f, 8.f, 400.f);
	}
}
void hgUpdate(int i) { // HeartGem.Update
	Ent &e = ents[(size_t)i];
	if (!hg.init || hg.ent != i || hg.room != curRoom || hg.entIdx != e.entIdx) { hgInit(i); if (e.removed) return; }
	HgData &g = hg;
	if (e.counter >= 12) return;
	g.bounceDelay -= DT; g.timer += DT;
	g.scaleW.update(); g.moveW.update();
	g.spr.px = g.mdx * g.moveW.Value * -8.f; g.spr.py = sinf(g.timer * 2.f) * 2.f + g.mdy * g.moveW.Value * -8.f; // sprite.Position
	g.spr.scx = g.spr.scy = 1.f + g.scaleW.Value * 0.25f;
	g.spr.update(DT);
	if (g.spr.lastFrameEv == "spin") { // sprite.OnLoop: Visible && anim == "spin" && autoPulse
		if (e.visible) {
			Audio::Play(g.fake ? "event:/new_content/game/10_farewell/fakeheart_pulse" : "event:/game/general/crystalheart_pulse", (float)e.x, (float)e.y);
			g.scaleW.start(); displacementAddBurst((float)e.x, (float)e.y, 0.35f, 8.f, 48.f, 0.25f); // Displacement.AddBurst(Position, 0.35, 8, 48, 0.25)
		}
	}
	g.spr.lastFrameEv.clear();
	if (e.counter == 11) { // white = heartGemWhite follows the sprite's animation and frame
		if (!g.whiteInit) { g.whiteInit = true; g.white.create("heartGemWhite"); }
		g.white.px = g.spr.px; g.white.py = g.spr.py; g.white.scx = g.spr.scx; g.white.scy = g.spr.scy;
		if (g.white.currentId != g.spr.currentId && !g.spr.currentId.empty()) g.white.play(g.spr.currentId);
		g.white.frame = g.spr.frame; if (g.white.cur && g.white.frame >= 0 && g.white.frame < (int)g.white.cur->frames.size()) g.white.shown = g.white.cur->frames[g.white.frame]; // SetAnimationFrame
	}
	if (!g.fake) { // BloomPoint(0.75, 16), VertexLight(Lerp(mode colour, White, 0.5), 1, 32, 64)
		bloomAdd((float)e.x, (float)e.y, 0.75f, 16.f);
		lightingAdd((float)e.x, (float)e.y, g.mode == 1 ? 0xFF8080FFu : g.mode == 2 ? 0xFFEB80FFu : 0x80FFFFFFu, 1.f, 32.f, 64.f);
	}
	if (e.counter == 0 && sceneOnInterval(0.1f)) // !collected: ParticlesFG.Emit(shineParticle, 1, Center, (8, 8))
		pEmitN(PS_MID, g.fake ? PT_HeartGem_P_FakeShine : g.mode == 1 ? PT_HeartGem_P_RedShine : g.mode == 2 ? PT_HeartGem_P_GoldShine : PT_HeartGem_P_BlueShine, 1, (float)e.x, (float)e.y, 8.f, 8.f);
}
void hgDraw(const Ent &e, float cx, float cy, bool front) { // Render: sprite (Color White * 0.8 for the ghost), then the white overlay while collecting
	if (front || e.counter >= 12 || !hg.init) return;
	HgData &g = hg;
	if (g.ent != (int)(&e - &ents[0]) || e.removed) return;
	g.spr.render((float)e.x, (float)e.y, cx, cy, 0, g.ghost ? 0.8f : 1.f);
	if (e.counter == 11 && g.whiteInit) g.white.render((float)e.x, (float)e.y, cx, cy, 0, 1.f);
}
void heartPlayerCollider(int i, int hl, int ht, int hr, int hb) { // OnPlayer
	Ent &h = ents[(size_t)i]; Player &p = player; if (!hg.init || hg.ent != i) return;
	if (h.counter != 0 || levelFrozen) return; // collected || Level.Frozen
	if (!overlap(hl, ht, hr, hb, h.x - 8, h.y - 8, h.x + 8, h.y + 8)) return; // Hitbox(16, 16, -8, -8)
	if (p.dashAttacking()) { fhCollect(i); return; }
	if (hg.bounceDelay <= 0.f) {
		Audio::Play(hg.fake ? "event:/new_content/game/10_farewell/fakeheart_bounce" : "event:/game/general/crystalheart_bounce", (float)h.x, (float)h.y);
		hg.bounceDelay = 0.1f;
	}
	p.pointBounce((float)h.x, (float)h.y);
	hg.moveW.start(); hg.scaleW.start();
	{ V2 pc = playerCenter(); float dx = (float)h.x - pc.x, dy = (float)h.y - pc.y, l = sqrtf(dx * dx + dy * dy); if (l > 0.f) { hg.mdx = dx / l; hg.mdy = dy / l; } else { hg.mdx = 0.f; hg.mdy = 1.f; } } // (Center - player.Center).SafeNormalize(UnitY)
}
void hgHoldable(int hi, float l, float t, float r, float b, bool dangerous) { // OnHoldable (Theo): Dangerous(holdableCollider) -> Collect(player)
	Ent &h = ents[(size_t)hi];
	if (h.counter != 0 || !dangerous || player.dead || !hg.init || hg.ent != hi) return;
	if (ovf(l, t, r, b, (float)h.x - 8, (float)h.y - 8, (float)h.x + 8, (float)h.y + 8)) fhCollect(hi);
}

// ---- AbsorbOrb (AbsorbOrb.cs): used by the fake heart (Farewell) and the ReflectionHeartStatue (6A)
void absorbOrbAdd(std::vector<FhOrb> &orbs, float x, float y, bool target, float tx, float ty) {
	FhOrb o; o.x = x; o.y = y; o.hasTarget = target; o.tx = tx; o.ty = ty;
	o.consumeDelay = 0.7f + prFloat() * 0.3f; o.burstSpeed = 80.f + prFloat() * 40.f; float a = prFloat() * 6.2831855f; o.bdx = cosf(a); o.bdy = sinf(a);
	orbs.push_back(o);
}
static float fhCurveLen(const SimpleCurve &c) { float x0 = c.bx, y0 = c.by, len = 0.f; for (int k = 1; k <= 10; k++) { float x, y; c.point((float)k / 10.f, x, y); len += sqrtf((x - x0) * (x - x0) + (y - y0) * (y - y0)); x0 = x; y0 = y; } return len; } // GetLengthParametric(10)
void absorbOrbUpdate(FhOrb &o) {
	float vx = 0, vy = 0; bool flag = false;
	if (o.hasTarget) { vx = o.tx; vy = o.ty; } else { V2 pc = playerCenter(); vx = pc.x; vy = pc.y; flag = player.dead; }
	if (flag) {
		o.x += o.bdx * o.burstSpeed * RAW_DT; o.y += o.bdy * o.burstSpeed * RAW_DT; o.burstSpeed = approach(o.burstSpeed, 800.f, RAW_DT * 200.f);
		o.rot = atan2f(o.bdy, o.bdx); o.sx = fminf(2.f, 0.5f + o.burstSpeed * 0.02f); o.sy = fmaxf(0.05f, 0.5f - o.burstSpeed * 0.004f);
		o.alpha = approach(o.alpha, 0.f, DT); if (o.alpha <= 0.f) o.dead = true;
	} else if (o.consumeDelay > 0.f) {
		o.x += o.bdx * o.burstSpeed * RAW_DT; o.y += o.bdy * o.burstSpeed * RAW_DT; o.burstSpeed = approach(o.burstSpeed, 0.f, RAW_DT * 120.f);
		o.rot = atan2f(o.bdy, o.bdx); o.sx = fminf(2.f, 0.5f + o.burstSpeed * 0.02f); o.sy = fmaxf(0.05f, 0.5f - o.burstSpeed * 0.004f);
		o.consumeDelay -= RAW_DT;
		if (o.consumeDelay <= 0.f) {
			float mx = (o.x + vx) / 2.f, my = (o.y + vy) / 2.f, dx = vx - o.x, dy = vy - o.y, dl = sqrtf(dx * dx + dy * dy);
			float nx = dl > 0.f ? dx / dl : 0.f, ny = dl > 0.f ? dy / dl : 0.f, px = -ny, py = nx; // SafeNormalize().Perpendicular() = (-Y, X) (Monocle Calc.Perpendicular)
			float k = dl * (0.05f + prFloat() * 0.45f), cx = px * k, cy = py * k;
			if (fabsf(dx) > fabsf(dy) && ((cx > 0.f) - (cx < 0.f)) != ((dx > 0.f) - (dx < 0.f))) { cx = -cx; cy = -cy; } // (the second clause of the original compares |dy| > |dy|: never true)
			o.curve = {o.x, o.y, vx, vy, mx + cx, my + cy}; o.curved = true; o.duration = 0.3f + prFloat() * 0.25f; o.percent = 0.f;
		}
	} else {
		o.curve.ex = vx; o.curve.ey = vy;
		if (o.percent >= 1.f) { o.dead = true; return; }
		o.percent = approach(o.percent, 1.f, RAW_DT / o.duration);
		float num = easeCubeIn(o.percent); o.curve.point(num, o.x, o.y);
		float num2 = calcYoYo(num) * fhCurveLen(o.curve);
		o.sx = fminf(2.f, 0.5f + num2 * 0.02f); o.sy = fmaxf(0.05f, 0.5f - num2 * 0.004f); o.alpha = 1.f - num;
		float nx, ny; o.curve.point(easeCubeIn(o.percent + 0.01f), nx, ny); o.rot = atan2f(ny - o.y, nx - o.x);
	}
}

void absorbOrbsUpdate(std::vector<FhOrb> &orbs) { // AbsorbOrb.Update of each orb (and its BloomPoint(1, 16)); finished orbs go
	for (FhOrb &o : orbs) { absorbOrbUpdate(o); bloomAdd(o.x, o.y, 1.f, 16.f); }
	for (size_t k = 0; k < orbs.size();) { if (orbs[k].dead) orbs.erase(orbs.begin() + (long)k); else k++; }
}
void absorbOrbsRender(const std::vector<FhOrb> &orbs, float cx, float cy, const char *tex) { // the orb image, sprite.Color = White * alpha
	// tex is always "collectables/heartGem/orb": each caller names it so tools/page_deps.py puts it on that caller's pages
	static int sub = -2; if (sub == -2) sub = findSub(tex);
	if (sub < 0) return;
	const Sub &u = subs[(size_t)sub];
	for (const FhOrb &o : orbs) { plat_alpha = o.alpha; drawSubRot(sub, floorf(o.x - cx), floorf(o.y - cy), (float)u.w / 2.f, (float)u.h / 2.f, o.sx, o.sy, o.rot, 0); }
	plat_alpha = 1.f;
}

