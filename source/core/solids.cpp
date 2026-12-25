// solids.cpp - moving solids (Solid.MoveH/V), crumble blocks, camera locks.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ moving solids (Solid.MoveHExact/MoveVExact)
#include "game_internal.h"
void moveStatic(int si, int dx, int dy) {
	for (Ent &e : ents) if (e.attached == si && !e.removed) { e.x += dx; e.y += dy; e.fx += dx; e.fy += dy; }
	seedsSolidMoved(si, dx, dy);
}
  void solidMoveHExact(int si, int move) {
	Ent &s = ents[si];
	Player &p = player;
	bool riding = !p.dead && p.isRidingSolid(s);
	int left = s.l(), right = s.r();
	std::vector<char> tRiders = theoRiders(si);
	birdsRideSolid(si, move, 0);
	if (!p.dead && input.moveX == sgn((float)move) && sgn(p.spdX) == sgn((float)move) && !riding &&
	    overlap(p.left(), p.top(), p.right(), p.bottom(), s.x + move, s.y - 1, s.x + move + s.w, s.y - 1 + s.h))
		p.moveV(1, false);
	s.x += move;
	moveStatic(si, move, 0);
	theoCarryH(si, move, left, right, tRiders);
	if (!s.collidable || p.dead) return;
	p.ignoreSolid = si;
	bool naive = p.state == StDreamDash; // Actor.TreatNaive (DreamDashBegin..End): never pushed out of the block, a rider is moved with NaiveMove
	if (!naive && overlap(p.left(), p.top(), p.right(), p.bottom(), s.l(), s.t(), s.r(), s.b())) {
		int mv = move <= 0 ? move - (p.right() - left) : move - (p.left() - right);
		if (p.moveHExact(mv, false)) { p.ignoreSolid = -1; p.squish(); }
		p.liftSet(s.liftX, s.liftY);
	} else if (riding) {
		if (naive) p.naiveMove((float)move, 0.f); else p.moveHExact(move, false);
		p.liftSet(s.liftX, s.liftY);
	}
	p.ignoreSolid = -1;
}
void solidMoveVExact(int si, int move) {
	Ent &s = ents[si];
	Player &p = player;
	bool riding = !p.dead && p.isRidingSolid(s);
	int top = s.t(), bottom = s.b();
	std::vector<char> tRiders = theoRiders(si);
	birdsRideSolid(si, 0, move);
	s.y += move;
	moveStatic(si, 0, move);
	theoCarryV(si, move, top, bottom, tRiders);
	if (!s.collidable || p.dead) return;
	p.ignoreSolid = si;
	bool naive = p.state == StDreamDash; // Actor.TreatNaive (see solidMoveHExact)
	if (!naive && overlap(p.left(), p.top(), p.right(), p.bottom(), s.l(), s.t(), s.r(), s.b())) {
		int mv = move <= 0 ? move - (p.bottom() - top) : move - (p.top() - bottom);
		if (p.moveVExact(mv, false)) { p.ignoreSolid = -1; p.squish(); }
		p.liftSet(s.liftX, s.liftY);
	} else if (riding) {
		if (naive) p.naiveMove(0.f, (float)move); else p.moveVExact(move, false);
		p.liftSet(s.liftX, s.liftY);
	}
	p.ignoreSolid = -1;
}
// Platform.MoveH / MoveV (LiftSpeed = move / DeltaTime)
void solidMoveH(int si, float amt) {
	Ent &s = ents[si];
	s.liftX = amt / DT; s.remX += amt;
	int n = roundEven(s.remX);
	if (n) { s.remX -= n; solidMoveHExact(si, n); }
}
void solidMoveV(int si, float amt) {
	Ent &s = ents[si];
	s.liftY = amt / DT; s.remY += amt;
	int n = roundEven(s.remY);
	if (n) { s.remY -= n; solidMoveVExact(si, n); }
}
void solidMoveTo(int si, float tx, float ty) {
	solidMoveH(si, tx - (ents[si].x + ents[si].remX));
	solidMoveV(si, ty - (ents[si].y + ents[si].remY));
}
bool playerOnTop(const Ent &s) {
	const Player &p = player;
	return !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), s.l(), s.t() - 1, s.r(), s.b() - 1);
}
bool playerClimbing(const Ent &s) {
	const Player &p = player;
	if (p.dead || p.state != StClimb) return false;
	if (p.facing == -1) return overlap(p.left(), p.top(), p.right(), p.bottom(), s.l() + 1, s.t(), s.r() + 1, s.b());
	return overlap(p.left(), p.top(), p.right(), p.bottom(), s.l() - 1, s.t(), s.r() - 1, s.b());
}

// Coroutines as resumable switch statements: WAIT = `yield return t`, YIELD = `yield return null`

static void zipSparks(const Ent &z) { // ZipMover.ZipMoverPathRenderer.CreateSparks
	float fx = (float)z.startX + (float)z.w * 0.5f, fy = (float)z.startY + (float)z.h * 0.5f, tx = (float)z.d.nx + (float)z.w * 0.5f, ty = (float)z.d.ny + (float)z.h * 0.5f;
	float dx = fx - tx, dy = fy - ty, l = sqrtf(dx * dx + dy * dy);
	if (l > 0.f) { dx = dx / l * 5.f; dy = dy / l * 5.f; }
	float ax = -dy, ay = dx; // Perpendicular()
	float num = atan2f(fy - ty, fx - tx);
	float dFromA = num + PC_PI / 8.f, dFromB = num - PC_PI / 8.f, dToA = num + PC_PI - PC_PI / 8.f, dToB = num + PC_PI + PC_PI / 8.f;
	pEmitDir(PS_BG, PT_ZipMover_P_Sparks, fx + ax + prRange(-1.f, 1.f), fy + ay + prRange(-1.f, 1.f), dFromA);
	pEmitDir(PS_BG, PT_ZipMover_P_Sparks, fx - ax + prRange(-1.f, 1.f), fy - ay + prRange(-1.f, 1.f), dFromB);
	pEmitDir(PS_BG, PT_ZipMover_P_Sparks, tx + ax + prRange(-1.f, 1.f), ty + ay + prRange(-1.f, 1.f), dToA);
	pEmitDir(PS_BG, PT_ZipMover_P_Sparks, tx - ax + prRange(-1.f, 1.f), ty - ay + prRange(-1.f, 1.f), dToB);
}
static void zipScrape(const Ent &z, float toX, float toY) { // ZipMover.ScrapeParticlesCheck(to)
	if (!sceneOnInterval(0.03f)) return;
	float exX = (float)z.x + z.remX, exY = (float)z.y + z.remY;
	bool flag = toY != exY, flag2 = toX != exX;
	float L = (float)z.x, T = (float)z.y, W = (float)z.w, H = (float)z.h;
	auto cs = [](float px, float py) { return solidPoint((int)floorf(px), (int)floorf(py)); };
	if (flag && !flag2) {
		int num = toY - exY > 0.f ? 1 : -1;
		float vx = L, vy = num != 1 ? T : T + H;
		int num2 = 4; if (num == 1) num2 = std::min((int)H - 12, 20);
		int num3 = (int)H; if (num == -1) num3 = std::max(16, (int)H - 16);
		if (cs(vx - 2.f, vy + (float)(num * -2))) for (int i = num2; i < num3; i += 8) pEmitDir(PS_FG, PT_ZipMover_P_Scrape, L, T + (float)i + (float)num * 2.f, num == 1 ? -PC_PI / 4.f : PC_PI / 4.f);
		if (cs(vx + W + 2.f, vy + (float)(num * -2))) for (int j = num2; j < num3; j += 8) pEmitDir(PS_FG, PT_ZipMover_P_Scrape, L + W - 1.f, T + (float)j + (float)num * 2.f, num == 1 ? PC_PI * -3.f / 4.f : PC_PI * 3.f / 4.f);
	} else if (flag2 && !flag) {
		int num4 = toX - exX > 0.f ? 1 : -1;
		float vx = num4 != 1 ? L : L + W, vy = T;
		int num5 = 4; if (num4 == 1) num5 = std::min((int)W - 12, 20);
		int num6 = (int)W; if (num4 == -1) num6 = std::max(16, (int)W - 16);
		if (cs(vx + (float)(num4 * -2), vy - 2.f)) for (int k = num5; k < num6; k += 8) pEmitDir(PS_FG, PT_ZipMover_P_Scrape, L + (float)k + (float)num4 * 2.f, T - 1.f, num4 == 1 ? PC_PI * 3.f / 4.f : PC_PI / 4.f);
		if (cs(vx + (float)(num4 * -2), vy + H + 2.f)) for (int l = num5; l < num6; l += 8) pEmitDir(PS_FG, PT_ZipMover_P_Scrape, L + (float)l + (float)num4 * 2.f, T + H, num4 == 1 ? PC_PI * -3.f / 4.f : -PC_PI / 4.f);
	}
}
static void updateZipMover(int i) {
	CO_BEGIN(ents[i].co)
	for (;;) {
		while (!(!player.dead && player.isRidingSolid(ents[i]))) YIELD(ents[i].co, 1);
		game_log("zip mover");
		Audio::EntSource(i * 8, ents[i].x + ents[i].w * 0.5f, ents[i].y + ents[i].h * 0.5f).Play((ents[i].d.flags & 1) ? "event:/new_content/game/10_farewell/zip_mover" : "event:/game/01_forsaken_city/zip_mover"); // sfx.Play: Themes.Normal / Moon
		WAIT(ents[i].co, 2, 0.1f);
		ents[i].counter = 3; // streetlight.SetAnimationFrame(3)
		ents[i].at = 0;
		while (ents[i].at < 1) {
			YIELD(ents[i].co, 3);
			{
				Ent &z = ents[i];
				z.at = approach(z.at, 1, 2 * DT);
				float pc = sineIn(z.at);
				z.pct = pc; // ZipMover.percent
				float tgx = z.startX + (z.d.nx - z.startX) * pc, tgy = z.startY + (z.d.ny - z.startY) * pc;
				zipScrape(z, tgx, tgy);
				if (sceneOnInterval(0.1f)) zipSparks(z);
				solidMoveTo(i, tgx, tgy);
			}
		}
		WAIT(ents[i].co, 4, 0.5f);
		ents[i].counter = 2; // streetlight.SetAnimationFrame(2)
		ents[i].at = 0;
		while (ents[i].at < 1) {
			YIELD(ents[i].co, 5);
			{
				Ent &z = ents[i];
				z.at = approach(z.at, 1, 0.5f * DT);
				float pc = sineIn(z.at);
				z.pct = 1.f - pc; // ZipMover.percent = 1 - Ease.SineIn(at)
				solidMoveTo(i, z.d.nx + (z.startX - z.d.nx) * pc, z.d.ny + (z.startY - z.d.ny) * pc);
			}
		}
		ents[i].counter = 1; // streetlight.SetAnimationFrame(1)
		WAIT(ents[i].co, 6, 0.5f);
	}
	CO_END(ents[i].co)
}

// CrumblePlatform (Added / Sequence visuals): per-tile images that shake (ShakerList, Interval 0.05), an outline that fades in while the block is gone, tiles that fall out
// gray (TileOut) and bounce back in (TileIn). The collision logic stays in updateCrumble; it calls these at the decompile's moments.
static uint32_t crumbleSeed = 2463534242u; static int crumbleRand(int m) { crumbleSeed ^= crumbleSeed << 13; crumbleSeed ^= crumbleSeed >> 17; crumbleSeed ^= crumbleSeed << 5; return (int)(crumbleSeed % (uint32_t)m); } // display-only randomness (Calc.Random is time-seeded in the game)
std::vector<CrumbleG> crumbleGs;
void clearCrumbleG() { crumbleGs.clear(); }
static CrumbleG &crumbleGet(Ent &e) {
	if (e.sg < 0 || e.sg >= (int)crumbleGs.size()) {
		crumbleGs.emplace_back(); e.sg = (int)crumbleGs.size() - 1; CrumbleG &g = crumbleGs.back();
		int n = e.w / 8; g.im.resize((size_t)n); g.shx.assign((size_t)n, 0.f); g.shy.assign((size_t)n, 0.f);
		for (int j = 0; j < n; j++) { g.im[(size_t)j].x = (float)(4 + j * 8); g.im[(size_t)j].tw = (abs(e.x) + j * 8) / 8 % 4; g.order.push_back(j); }
		for (int k = n - 1; k > 0; k--) std::swap(g.order[(size_t)k], g.order[(size_t)crumbleRand(k + 1)]); // fallOrder.Shuffle()
	}
	return crumbleGs[(size_t)e.sg];
}
static void crumbleShake(Ent &e, float seconds) { CrumbleG &g = crumbleGet(e); g.shakeOn = true; g.shakeT = seconds; }
static void crumbleOutline(Ent &e, float to) { CrumbleG &g = crumbleGet(e); g.outFrom = 1.f - to; g.outTo = to; g.outT = 0; g.outOn = true; } // outlineFader.Replace(OutlineFade(to))
static void crumbleTiles(Ent &e, bool out) { // falls[k].Replace(TileOut / TileIn(images[fallOrder[k]], 0.05 * (k % 4)))
	CrumbleG &g = crumbleGet(e);
	for (size_t k = 0; k < g.im.size(); k++) {
		CrumbleImg &m = g.im[(size_t)g.order[k]]; m.kind = out ? 1 : 2; m.delay = 0.05f * (float)(k % 4); m.t = 0;
		if (out) m.gray = 1; // TileOut: img.Color = Color.Gray at once
	}
}
static void crumbleUpdate(Ent &e) {
	CrumbleG &g = crumbleGet(e);
	if (g.shakeOn) { // ShakerList.Update
		g.shakeT -= DT;
		if (g.shakeT <= 0) { g.shakeOn = false; std::fill(g.shx.begin(), g.shx.end(), 0.f); std::fill(g.shy.begin(), g.shy.end(), 0.f); }
		else if (sceneOnInterval(0.05f)) for (size_t k = 0; k < g.shx.size(); k++) { g.shx[k] = (float)(crumbleRand(3) - 1); g.shy[k] = (float)(crumbleRand(3) - 1); } // Calc.Random.ShakeVector
	}
	if (g.outOn) { // OutlineFade: t += dt * 2
		g.outA = g.outFrom + (g.outTo - g.outFrom) * easeCubeInOut(fminf(g.outT, 1.f));
		g.outT += DT * 2.f; if (g.outT >= 1.f) { g.outOn = false; g.outA = g.outTo; }
	}
	for (size_t j = 0; j < g.im.size(); j++) {
		CrumbleImg &m = g.im[j];
		if (m.kind == 1) { // TileOut
			if (m.delay > 0) { m.delay -= DT; if (m.delay > 0) continue; m.delay = 0; }
			m.t += DT / 0.4f;
			float dist = (fmodf(m.x * 7.f, 3.f) + 1.f) * 12.f, t = fminf(m.t, 1.f);
			m.y = 4.f + t * t * t * dist; m.a = 1.f - t; m.sc = 1.f - t * 0.5f;
			if (m.t >= 1.f) { m.vis = false; m.kind = 0; }
		} else if (m.kind == 2) { // TileIn
			if (m.delay > 0) { m.delay -= DT; if (m.delay > 0) continue; m.delay = 0; m.vis = true; m.gray = 0; m.a = 1; m.y = 4; m.x = (float)(4 + (int)j * 8); m.t = 0; }
			m.t += DT / 0.25f;
			if (m.t >= 1.f) { m.sc = 1; m.kind = 0; } else m.sc = 1.f + easeBounceOut(1.f - m.t) * 0.2f;
		}
	}
}
void crumbleRender(Ent &e, float x, float y) {
	CrumbleG &g = crumbleGet(e);
	static int outl = -2, sheetD = -2, sheetC = -2;
	if (outl == -2) { outl = findSub("objects/crumbleBlock/outline"); sheetD = findSub("objects/crumbleBlock/default"); sheetC = findSub("objects/crumbleBlock/cliffside"); }
	int sheet = mapNames[mapIndex][0] == '4' && sheetC >= 0 ? sheetC : sheetD; // AreaData.CrumbleBlock
	int n = (int)g.im.size();
	if (g.outA > 0.f && outl >= 0) {
		plat_tint_mode(true);
		for (int i = 0; i < n; i++) {
			int num = n == 1 ? 3 : (i == 0 ? 0 : (i < n - 1 ? 1 : 2));
			plat_alpha = 1.f; drawCalls++; { const Sub &u = subs[outl]; plat_draw(u.page, u.x + num * 8, u.y, 8, 8, x + (float)(n == 1 ? 0 : i * 8), y, 0, 0, 1, 1, 0xFFFFFF00u | (uint32_t)(g.outA * 255.f)); }
		}
		plat_tint_mode(false);
	}
	if (sheet < 0) return;
	const Sub &u = subs[sheet];
	plat_tint_mode(true);
	for (int j = 0; j < n; j++) {
		const CrumbleImg &m = g.im[(size_t)j]; if (!m.vis) continue;
		float px = m.x + g.shx[(size_t)j], py = m.y + g.shy[(size_t)j];
		uint32_t tint = m.gray > 0.f ? (0x80808000u | (uint32_t)(m.a * 255.f)) : (0xFFFFFF00u | (uint32_t)(m.a * 255.f));
		drawCalls++;
		plat_draw(u.page, u.x + m.tw * 8, u.y, 8, 8, x + px, y + py, 4.f, 4.f, m.sc, m.sc, tint);
	}
	plat_tint_mode(false);
}
static void crumbleDust(const Ent &e) { for (int m = 0; m < e.w / 8; m++) pEmitN(PS_MID, PT_CrumblePlatform_P_Crumble, 2, (float)(e.x + 4 + m * 8), (float)(e.y + 4 + 2), 3.f, 3.f); }
static void updateCrumble(int i) {
	crumbleUpdate(ents[i]);
	CO_BEGIN(ents[i].co)
	for (;;) {
		for (;;) {
			if (playerOnTop(ents[i])) { ents[i].flag = true; break; }
			if (playerClimbing(ents[i])) { ents[i].flag = false; break; }
			YIELD(ents[i].co, 1);
		}
		Audio::Play("event:/game/general/platform_disintegrate", (ents[i].l() + ents[i].r()) * 0.5f, (ents[i].t() + ents[i].b()) * 0.5f);
		crumbleShake(ents[i], ents[i].flag ? 0.6f : 1.f); // shaker.ShakeFor(onTop ? 0.6f : 1f)
		crumbleDust(ents[i]); // foreach image: Particles.Emit(P_Crumble, 2, Position + image.Position + (0, 2), One * 3)
		for (ents[i].counter = 0; ents[i].counter < (ents[i].flag ? 1 : 3); ents[i].counter++) { WAIT(ents[i].co, 2, 0.2f); crumbleDust(ents[i]); }
		ents[i].timer = 0.4f;
		if (ents[i].flag) {
			while (ents[i].timer > 0 && playerOnTop(ents[i])) { YIELD(ents[i].co, 3); ents[i].timer -= DT; }
		} else {
			while (ents[i].timer > 0) { YIELD(ents[i].co, 4); ents[i].timer -= DT; }
		}
		crumbleOutline(ents[i], 1.f); crumbleTiles(ents[i], true); // outlineFader.Replace(OutlineFade(1)); TileOut for every image
		ents[i].collidable = false; game_log("crumble");
		WAIT(ents[i].co, 5, 2.0f);
		while (!player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(),
		                               ents[i].l(), ents[i].t(), ents[i].r(), ents[i].b())) YIELD(ents[i].co, 6);
		ents[i].collidable = true;
		crumbleOutline(ents[i], 0.f); crumbleTiles(ents[i], false); // outlineFader.Replace(OutlineFade(0)); TileIn
		for (int m = 0; m < ents[i].w / 8; m++) Audio::PlayDelayed("event:/game/general/platform_return", 0.05f * (m % 4), (ents[i].l() + ents[i].r()) * 0.5f, (ents[i].t() + ents[i].b()) * 0.5f); // TileIn
	}
	CO_END(ents[i].co)
}

static bool fallingPlayerFallCheck(const Ent &e) {
	if (e.d.flags & 1) return !player.dead && player.isRidingSolid(e); // climbFall: HasPlayerRider
	return playerOnTop(e);
}
static bool fallingPlayerWaitCheck(const Ent &e) {
	if (e.triggered || fallingPlayerFallCheck(e)) return true;
	if (e.d.flags & 1) {
		const Player &p = player;
		if (p.dead) return false;
		return overlap(p.left(), p.top(), p.right(), p.bottom(), e.l() - 1, e.t(), e.r() - 1, e.b()) ||
		       overlap(p.left(), p.top(), p.right(), p.bottom(), e.l() + 1, e.t(), e.r() + 1, e.b());
	}
	return false;
}
// Platform.MoveVCollideSolids(thruDashBlocks: true); returns true when it hit something
static bool fallingMove(int i, float amt) {
	Ent &e = ents[i];
	e.liftY = amt / DT; e.remY += amt;
	int n = roundEven(e.remY);
	if (!n) return false;
	e.remY -= n;
	int s = sgn((float)n), moved = 0; bool hit = false;
	int oy = e.y;
	while (n) {
		for (size_t k = 0; k < ents.size(); k++) {
			Ent &d = ents[k];
			if ((int)k != i && !d.removed && d.collidable && d.type == E_DASHBLOCK && overlap(e.l(), e.t() + s, e.r(), e.b() + s, d.l(), d.t(), d.r(), d.b()))
				breakDashBlock(d);
		}
		if (solidAny(e.l(), e.t() + s, e.r(), e.b() + s, i)) { hit = true; break; }
		if (n > 0) {
			for (const Ent &j : ents)
				if (!j.removed && j.collidable && j.isJumpThru() && overlap(e.l(), e.t() + s, e.r(), e.b() + s, j.l(), j.t(), j.r(), j.b()) &&
				    !overlap(e.l(), e.t(), e.r(), e.b(), j.l(), j.t(), j.r(), j.b())) { hit = true; break; }
			if (hit) break;
		}
		moved += s; n -= s; e.y += s;
	}
	e.y = oy;
	solidMoveVExact(i, moved);
	return hit;
}
static void updateFalling(int i) {
	bool boss = ents[i].type == E_BOSSFALLINGBLOCK;
	float fd = 0;
	CO_BEGIN(ents[i].co)
	if (boss) { // finalBoss blocks: fall only on the boss's Triggered, after their FallDelay
		while (!ents[i].triggered) YIELD(ents[i].co, 7);
		fd = ents[i].len;
		while (fd > 0) { fd -= DT; YIELD(ents[i].co, 8); } // FallDelay countdown
	}
	while (!ents[i].triggered && !fallingPlayerFallCheck(ents[i])) YIELD(ents[i].co, 1);
	game_log("falling block");
	for (;;) {
		{ char tt = ents[i].type == E_BOSSFALLINGBLOCK ? 'g' : tileBoxType(ents[i].startX, ents[i].startY, '3'); // FallingBlock.ShakeSfx
		  Audio::Play(tt == '3' ? "event:/game/01_forsaken_city/fallblock_ice_shake" : tt == '9' ? "event:/game/03_resort/fallblock_wood_shake" : tt == 'g' ? "event:/game/06_reflection/fallblock_boss_shake" : "event:/game/general/fallblock_shake",
		              (ents[i].l() + ents[i].r()) * 0.5f, (ents[i].t() + ents[i].b()) * 0.5f); }
		WAIT(ents[i].co, 2, 0.2f);
		ents[i].timer = boss ? 0.2f : 0.4f; // finalBoss blocks wait 0.2 instead of 0.4
		while (ents[i].timer > 0 && fallingPlayerWaitCheck(ents[i])) { YIELD(ents[i].co, 3); ents[i].timer -= DT; }
		ents[i].speed = 0;
		for (int dx = 2; dx < ents[i].w; dx += 4) { // StopShaking: dust along the top edge
			Ent &fe = ents[i];
			if (tilesRect(fe.x + dx, fe.y - 2, fe.x + dx + 1, fe.y - 1)) pEmitNDir(PS_MID, PT_FallingBlock_P_FallDustA, 2, (float)(fe.x + dx), (float)fe.y, 4.f, 4.f, PC_PI / 2.f);
			pEmitN(PS_MID, PT_FallingBlock_P_FallDustB, 2, (float)(fe.x + dx), (float)fe.y, 4.f, 4.f);
		}
		for (;;) {
			{
				Ent &e = ents[i];
				const Room &r = map.rooms[curRoom];
				e.speed = approach(e.speed, 160, 500 * DT);
				if (fallingMove(i, e.speed * DT)) break;
				if (e.t() > r.bottom() + 16 || (e.t() > r.bottom() - 1 && solidAny(e.l(), e.t() + 1, e.r(), e.b() + 1, i))) {
					e.collidable = false; e.visible = false; e.removed = true; ents[i].co.pc = 99; return;
				}
			}
			YIELD(ents[i].co, 4);
		}
		{ char tt = ents[i].type == E_BOSSFALLINGBLOCK ? 'g' : tileBoxType(ents[i].startX, ents[i].startY, '3'); // FallingBlock.ImpactSfx
		  Audio::Play(tt == '3' ? "event:/game/01_forsaken_city/fallblock_ice_impact" : tt == '9' ? "event:/game/03_resort/fallblock_wood_impact" : tt == 'g' ? "event:/game/06_reflection/fallblock_boss_impact" : "event:/game/general/fallblock_impact",
		              (ents[i].l() + ents[i].r()) * 0.5f, (float)ents[i].b()); }
		for (int dx = 2; dx <= ents[i].w; dx += 4) { // LandParticles
			Ent &fe = ents[i];
			if (tilesRect(fe.x + dx, fe.b() + 3, fe.x + dx + 1, fe.b() + 4)) {
				pEmitNDir(PS_FG, PT_FallingBlock_P_FallDustA, 1, (float)(fe.x + dx), (float)fe.b(), 4.f, 4.f, -PC_PI / 2.f);
				pEmitNDir(PS_FG, PT_FallingBlock_P_LandDust, 1, (float)(fe.x + dx), (float)fe.b(), 4.f, 4.f, (float)dx < (float)fe.w / 2.f ? PC_PI : 0.f);
			}
		}
		WAIT(ents[i].co, 5, 0.2f);
		if (tilesRect(ents[i].l(), ents[i].t() + 1, ents[i].r(), ents[i].b() + 1)) { ents[i].co.pc = 99; return; }
		while (solidAny(ents[i].l(), ents[i].t() + 1, ents[i].r(), ents[i].b() + 1, i)) WAIT(ents[i].co, 6, 0.1f);
	}
	case 99:;
	CO_END(ents[i].co)
}

// Entities update in descending Depth order: depth > 0 (only the dream mirror for now) before the player (depth 0),
// everything else (solids -9000, spinners -8500, ...) after it.
#ifdef CELESTE_REMOTE
extern double g_epUs[2][256]; extern long g_epN[2][256];
#endif
void updateEntities(bool pre) {
	for (size_t i = 0; i < ents.size(); i++) {
		Ent &e = ents[i];
		if (e.removed) continue;
		if ((e.type == E_MIRROR || e.type == E_TOUCHSWITCH || e.type == E_TALKNPC || e.type == E_SINKING || e.type == E_CSNPC || e.type == E_CLUTTERNPC || e.type == E_PORTAL || e.type == E_SUMMITBG || (e.type == E_CASSETTE && e.triggered) || decoPre(e) || e.type == E_SUMMITCHECKPOINT || e.type == E_TRAPDOOR || e.type == E_PAYPHONE || e.type == E_BIRDGEM) != pre) continue; // summit.cpp: checkpoint/trapdoor/payphone depths 8999/8999/1
		updatingEnt = (int)i; // ComponentList: components added during this entity's update first run next frame
#ifdef CELESTE_REMOTE
		const int hsType = e.type & 255; const double hsA = plat_prof_us();
#endif
		switch (e.type) {
		case E_ZIPMOVER: updateZipMover((int)i); break;
		case E_CRUMBLE: updateCrumble((int)i); break;
		case E_FALLING: case E_BOSSFALLINGBLOCK: updateFalling((int)i); break; // 6A: the boss-triggered falling blocks fall only on Triggered
		case E_SPRING: case E_SPRINGL: case E_SPRINGR: springSpriteUpdate(e); break; // Spring: sprite + the bounce Wiggler
		case E_REFILL:
			refillSpriteUpdate(e);
			if (e.flag) { e.flag = false; celesteFreeze(0.05f); e.timer2 = 0.05f; } // RefillRoutine: Celeste.Freeze(0.05); yield return 0.05f
			if (e.timer2 > 0.f) { // ... then the shatter burst along / across the player's speed (Player.Speed.Angle())
				e.timer2 -= DT;
				if (e.timer2 <= 0.f) { float num = atan2f(player.spdY, player.spdX); const PType &sh = (e.d.flags & 1) ? PT_Refill_P_ShatterTwo : PT_Refill_P_Shatter; pEmitNDir(PS_FG, sh, 5, (float)e.x, (float)e.y, 4.f, 4.f, num - PC_PI / 2.f); pEmitNDir(PS_FG, sh, 5, (float)e.x, (float)e.y, 4.f, 4.f, num + PC_PI / 2.f); }
			}
			if (e.timer > 0) {
				e.timer -= DT;
				if (e.timer <= 0 && !e.collidable) { e.collidable = true; e.len = 1.f; e.pct = 0.f; Audio::Play((e.d.flags & 1) ? "event:/new_content/game/10_farewell/pinkdiamond_return" : "event:/game/general/diamond_return", (float)e.x, (float)e.y); pEmitN(PS_FG, (e.d.flags & 1) ? PT_Refill_P_RegenTwo : PT_Refill_P_Regen, 16, (float)e.x, (float)e.y, 2.f, 2.f); }
			} else if (sceneOnInterval(0.1f)) pEmitN(PS_FG, (e.d.flags & 1) ? PT_Refill_P_GlowTwo : PT_Refill_P_Glow, 1, (float)e.x, (float)e.y, 5.f, 5.f); // Update: the glow while not respawning
			break;
		default: updateNewEntity((int)i); break;
		}
		updatingEnt = -1;
#ifdef CELESTE_REMOTE
		g_epUs[0][hsType] += plat_prof_us() - hsA; g_epN[0][hsType]++;
#endif
		ents[i].liftX = ents[i].liftY = 0; // Platform.Update: LiftSpeed = 0 after its components ran
	}
	if (!pre) updateHeldKeys();
}

bool cmFromTransition = false;
int awakePending = 0; // updates until the DashBlock.RemoveSelf queued by Awake is processed (next EntityList.UpdateLists)
void awakeBlocks(bool exitOnly) {
	// ExitBlock.Awake: Collidable = false at once. DashBlock.Awake: RemoveSelf() only queues the removal, so the block stays solid until the next
	// UpdateLists, where Removed() runs Celeste.Freeze(0.05). The room a transition loads is added by the first TransitionRoutine step (one update
	// after the player crossed the border), so the removal lands two updates after the load.
	if (exitOnly) awakePending = 0;
	for (Ent &e : ents) {
		if (e.removed || player.dead || !overlap(player.left(), player.top(), player.right(), player.bottom(), e.l(), e.t(), e.r(), e.b())) continue;
		if (e.type == E_EXITBLOCK && exitOnly) { e.removed = true; e.collidable = false; }
		else if (e.type == E_DASHBLOCK && !exitOnly) { e.removed = true; celesteFreeze(0.05f); }
	}
}
static void tsRectForLoad(const Ent &e, int *l, int *t, int *r, int *b) { int sz = (e.type == E_TRIGSPIKEU || e.type == E_TRIGSPIKED) ? e.d.w : e.d.h; switch (e.type) { case E_TRIGSPIKEU: *l = e.x; *t = e.y - 4; *r = e.x + sz; *b = e.y; break; case E_TRIGSPIKED: *l = e.x; *t = e.y; *r = e.x + sz; *b = e.y + 4; break; case E_TRIGSPIKEL: *l = e.x - 4; *t = e.y; *r = e.x; *b = e.y + sz; break; default: *l = e.x; *t = e.y; *r = e.x + 4; *b = e.y + sz; break; } }
// Level.CameraLockMode / Level.CameraUpwardMaxY / Player.EnforceLevelBounds and the CameraLocker component (Celeste/CameraLocker.cs, Level.cs, Player.cs)
int camLockMode = CLM_None;
float camUpwardMaxY = 0.f;
bool plEnforceLevelBounds = true; // Player.EnforceLevelBounds (only CS10_FinalLaunch clears it: Farewell is out of scope)
 // Tracker.GetComponent<CameraLocker>(): LockMode lives in camLockMode, Entity.X/Y and MaxX/YOffset here
CamLocker camLockerNow() { // first live CameraLocker: FinalBoss (140, CameraYPastMax) / BadelineBoost(lockCamera) (0, 160), in entity order
	CamLocker c;
	for (const Ent &e : ents) {
		if (e.removed) continue;
		if (e.type == E_FINALBOSS) { c.on = true; c.x = e.fx; c.y = e.fy; c.maxX = 140.f; c.maxY = e.d.w / 10.0f; break; }
		if (e.type == E_BADELINEBOOST && (e.d.flags & 1)) { c.on = true; c.x = e.fx; c.y = e.fy; c.maxX = 0.f; c.maxY = 160.f; break; }
	}
	return c;
}
static void camLockersAdded() { // CameraLocker.EntityAdded for every locker of the freshly loaded room (Level.LoadLevel reset the mode to None first)
	camLockMode = CLM_None;
	for (const Ent &e : ents) {
		if (e.removed) continue;
		if (e.type == E_FINALBOSS) camLockMode = (e.d.flags & 64) ? CLM_FinalBoss : CLM_FinalBossNoY;
		else if (e.type == E_BADELINEBOOST && (e.d.flags & 1)) camLockMode = CLM_BoostSequence;
	}
}
 // HeartGemDoor state (startHidden: the Farewell door that slides in when the player nears) (heartdoor.cpp)
std::vector<HgdData> hgd;
   // whiteblock.cpp
    // minitextbox.cpp
     // lookout.cpp
          // sandwich.cpp
   // heartdoor.cpp / checkpoint.cpp
const CamLockState *camLockOverride = nullptr; CamLockState camLockOverrideStore;

void loadRoomEntities() {
	cheatListenerOnRoom(); // Level.LoadLevel: the Prologue's room -1 adds UnlockEverythingThingy while !CheatMode
	sessLevelLoadHook(cmFromTransition); // TimerStopped = false, FirstLevel (transition), FurthestSeenLevel: before LevelFlags gets the room
	lvlVisited.insert(map.rooms[curRoom].name); // Session.LevelFlags.Add (Level.Begin): before the room's entities read the flags
	sessUpdateLevelStartDashes(); // LoadLevel: Session.UpdateLevelStartDashes()
	decoBeforeClear();
	templeBeforeClear(); cassetteBeforeClear(); summitClear(); clearSeekers(); clearCrush(); clearFire(); clearBounce(); clearLightning(); clearRumble(); mgRoomCleared(); fhClear(); hgClear(); wdClear(); lsClear(); clearBreaker(); clearCrumbleG(); clearFloaty(); pufferClear(); fwFlingClear(); moonClear(); playbackClear(); pgClear(); clearCrumbleG(); mbDebrisClear(); seedsClear(); clearEntSprites(); clearTrigSpikes(); theoBeforeClear(); clearTheos(); clearFb(); chaseClear(); clearDs(); birdsClear();
	actorsClearIfIdle();
	clutterRoomCleared(); // the old level's ClutterBlocks and ClutterAbsorbEffect
	goldenSnapshotEnd(); // the old room's EventTriggers are removed
	bridgeStopCollapseLoop(); // the Bridge (and its SoundSource) goes with the room
	Audio::RoomSourcesClear();
	audioLoadLevel();
	ents.clear(); spinnersClear(); hgd.clear(); lookoutClear(); roomObjectsClear(); if (!cmFromTransition) sandwichClear(); componentsClear(); talkOwner = -1; talkUiClear(); // the room owns entity components (the player keeps its own slots)
	for (const EntData &d : map.rooms[curRoom].ents) {
		Ent e; e.d = d; e.type = d.type; e.x = d.x; e.y = d.y; e.w = d.w; e.h = d.h;
		e.startX = d.x; e.startY = d.y;
		if (d.type == E_JUMPTHRU || d.type == E_SINKING || d.type == E_MOVINGPLAT) e.h = 5;
		if (d.type == E_CRUMBLE) e.h = 8;
		if (d.type == E_FAKEWALL || d.type == E_BERRY || d.type == E_GOLDBERRY) e.collidable = false;
		if (d.type == E_FAKEWALL && (d.flags & 1) && !player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), d.x, d.y, d.x + d.w, d.y + d.h)) Audio::Play("event:/game/general/secret_revealed", (float)d.x + (float)d.w * 0.5f, (float)d.y + (float)d.h * 0.5f); // FakeWall.Awake: the player already inside + playTransitionReveal -> the reveal sfx
		if (d.type == E_CONDITIONBLOCK) { if (conditionBlockHolds(e)) e.type = E_EXITBLOCK; else { e.removed = true; e.collidable = false; } } // Level.cs conditionBlock: an ExitBlock when the condition holds
		if ((d.type == E_OSHIRODOOR || d.type == E_TALKNPC) && sessFlags.count("oshiro_resort_talked_1")) { e.removed = true; e.collidable = false; }
		if (d.type == E_CSNPC && d.flags < CS_KINDS && d.flags != CS_GRANNY && d.flags != CS_SUITE && d.flags != CS_CAMPFIRE && sessFlags.count(csFlag[d.flags])) { e.removed = true; e.collidable = false; }
		e.roomIdx = curRoom; e.entIdx = (int)ents.size();
		for (auto &g : goneEnts) if (g.first == e.roomIdx && g.second == e.entIdx) { e.removed = true; e.collidable = false; }
		loadNewEntity(e); berryOnRoomLoad(e); seedsLoad(e);
		if (e.type == E_SOUNDSOURCE) Audio::RoomSourceAdd(sfxEventByHandle(entString(d).c_str()), (float)e.x, (float)e.y); // SoundSourceEntity.Awake
		ents.push_back(e);
	}
	for (size_t i = 0, n = ents.size(); i < n; i++) { // an inactive Gondola.Added: JumpThru(Position + (-Width/2, -36), Width, safe) - the ride's boarding deck
		const Ent &g = ents[i];
		if (g.type != E_GONDOLA || !(g.d.flags & 1)) continue;
		Ent jt{}; jt.d.type = E_JUMPTHRU; jt.type = E_JUMPTHRU; jt.d.x = jt.x = g.x; jt.d.y = jt.y = g.y - 36; jt.w = 64; jt.d.w = 64; jt.h = 5; jt.d.h = 5;
		jt.d.nx = jt.x; jt.d.ny = jt.y; jt.d.flags = 0; jt.collidable = true; jt.roomIdx = g.roomIdx; jt.entIdx = g.entIdx + 50000;
		loadNewEntity(jt);
		ents.push_back(jt);
	}
	bridgeSpawn(); // Bridge.Added: the BridgeTiles
	// StaticMover attachment (Solid.Awake): spikes and springs ride the first solid they touch
	for (Ent &e : ents) {
		bool mover = (e.type >= E_SPRING && e.type <= E_SPRINGR) || (e.type >= E_SPIKEU && e.type <= E_SPIKER) || (e.type == E_SPINNER && (e.d.flags & 1)) || e.type == E_TRIGSPIKEU || e.type == E_TRIGSPIKED || e.type == E_TRIGSPIKEL || e.type == E_TRIGSPIKER;
		if (!mover) continue;
		for (size_t i = 0; i < ents.size(); i++) {
			const Ent &s = ents[i];
			bool jt = s.isJumpThru();
			if (!s.isSolid() && !jt) continue;
			if (jt && (e.type == E_SPIKED || e.type == E_SPIKEL || e.type == E_SPIKER)) continue; // only upward spikes ride jumpthrus
			if (jt && (e.type == E_TRIGSPIKED || e.type == E_TRIGSPIKEL || e.type == E_TRIGSPIKER)) continue;
			bool ride = false;
			switch (e.type) {
			case E_SPIKEU: ride = overlap(e.x, e.y - 2, e.x + e.w, e.y + 1, s.l(), s.t(), s.r(), s.b()); break;
			case E_SPIKED: ride = overlap(e.x, e.y - 1, e.x + e.w, e.y + 2, s.l(), s.t(), s.r(), s.b()); break;
			case E_SPIKEL: ride = overlap(e.x - 2, e.y, e.x + 1, e.y + e.h, s.l(), s.t(), s.r(), s.b()); break;
			case E_SPIKER: ride = overlap(e.x - 1, e.y, e.x + 2, e.y + e.h, s.l(), s.t(), s.r(), s.b()); break;
			case E_SPRING: ride = overlap(e.x - 8, e.y - 5, e.x + 8, e.y + 1, s.l(), s.t(), s.r(), s.b()); break;
			case E_SPRINGL: ride = overlap(e.x - 1, e.y - 8, e.x + 5, e.y + 8, s.l(), s.t(), s.r(), s.b()); break;
			case E_SPRINGR: ride = overlap(e.x - 5, e.y - 8, e.x + 1, e.y + 8, s.l(), s.t(), s.r(), s.b()); break;
			case E_TRIGSPIKEU: case E_TRIGSPIKED: case E_TRIGSPIKEL: case E_TRIGSPIKER: { // StaticMover: CollideCheckOutside(solid, Position + step) / CollideCheck(jumpThru, Position + UnitY)
				int l, t, r, b; tsRectForLoad(e, &l, &t, &r, &b);
				int sx = e.type == E_TRIGSPIKEL ? 1 : e.type == E_TRIGSPIKER ? -1 : 0, sy = e.type == E_TRIGSPIKEU ? 1 : e.type == E_TRIGSPIKED ? -1 : 0;
				bool at = overlap(l + sx, t + sy, r + sx, b + sy, s.l(), s.t(), s.r(), s.b());
				ride = jt ? at : (at && !overlap(l, t, r, b, s.l(), s.t(), s.r(), s.b()));
				break;
			}
			case E_SPINNER: ride = rectCircle((float)s.l(), (float)s.t(), (float)s.r(), (float)s.b(), e.fx, e.fy, 6) || overlap((int)floorf(e.fx - 8), (int)floorf(e.fy - 3), (int)floorf(e.fx + 8), (int)floorf(e.fy + 1), s.l(), s.t(), s.r(), s.b()); break; // CollideCheck(solid)
			}
			if (ride) { e.attached = (int)i; break; }
		}
	}
	seedsAttachSolids();
	lightningAmbienceRoomLoaded();
	// DashSwitch.Awake: persistent switches that were pressed before stay pressed and open their gates
	for (Ent &e : ents) {
		if (e.type != E_DASHSWITCH || !((e.d.flags >> 2) & 1)) continue;
		char fl[64]; snprintf(fl, sizeof fl, "dashSwitch_%d_%d", e.roomIdx, e.entIdx);
		if (!sessFlags.count(fl)) continue;
		int side = e.d.flags & 3;
		e.x += (side == 2 ? -6 : side == 3 ? 6 : 0); e.y += (side == 0 ? -6 : side == 1 ? 6 : 0);
		e.flag = true; e.collidable = false;
		if ((e.d.flags >> 3) & 1) { for (Ent &g : ents) if (g.type == E_TEMPLEGATE && g.d.flags == 0 && g.roomIdx == e.roomIdx) gateStartOpen(g); }
		else {
			int best = -1; float bd = 0;
			for (size_t k = 0; k < ents.size(); k++) {
				Ent &g = ents[k];
				if (g.type != E_TEMPLEGATE || g.d.flags != 0 || g.roomIdx != e.roomIdx || g.aux) continue;
				float dx = (float)(e.x - g.x), dy = (float)(e.y - g.y), d2 = dx * dx + dy * dy;
				if (best < 0 || d2 < bd) { best = (int)k; bd = d2; }
			}
			if (best >= 0) { ents[best].aux = 1; gateStartOpen(ents[best]); }
		}
	}
	for (size_t i = 0, n = ents.size(); i < n; i++) if (ents[i].type == E_PORTAL) { // TempleMirrorPortal.Added: the Curtain solid
		Ent c{}; c.type = E_CURTAIN; c.d.type = E_CURTAIN; c.x = ents[i].x - 70; c.y = ents[i].y + 33; c.w = 140; c.h = 12; c.d.x = c.x; c.d.y = c.y; c.d.w = c.w; c.d.h = c.h; c.d.nx = c.d.ny = c.d.flags = 0; c.collidable = false;
		c.roomIdx = curRoom; c.entIdx = 100000 + (int)i;
		ents[i].aux = (int)ents.size(); ents.push_back(c);
	}
	hgdRoomLoaded();
	sandwichRoomLoaded();
	miniRoomLoaded();
	camLockersAdded();
	csRoomLoaded();
	cassetteRoomLoaded(); seekerRoomLoaded(); crackedRoomLoaded(); theoRoomLoaded(); fwFlingRoomLoaded(); moonRoomLoaded(); playbackRoomLoaded(); theoGateAwake(); coreRoomLoaded(); fireBallRoomLoaded(); decoRoomLoaded();
	clutterGenerate(); // Level.LoadLevel: ClutterBlockGenerator.Generate after the entities
	decalSmokeRoomLoaded(); // LoadLevel adds the decals last: the smoke emitters' SimulateCycle (Decal.CreateSmoke)
	for (Ent &e : ents) if (e.type == E_TEMPLEEYE) e.counter = e.flag ? 1 : 0; // shadow isBG for the Burst() toggle (theo.cpp reuses flag at burst)
	// Awake runs in EntityList.UpdateLists at the start of the next Scene.Update: a room loaded by a transition keeps its blocks solid for one more frame
	awakeBlocks(true); // ExitBlock
	if (cmFromTransition) awakePending = 2; else awakeBlocks(); // DashBlock
}
