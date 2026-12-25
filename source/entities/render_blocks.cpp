// entities/render_blocks.cpp - sprite/texture Render halves for the block-type placeholder rects (audit 2026-10-30, batch 2b). Included from objects.cpp after entities/render_sprites.cpp.
// Calc.Random.Choose / Next calls of the original constructors are replaced by a position hash (the visual variation is the same kind, not the same pick).
#include "game_internal.h"

void e3Tile(int sub, int tx, int ty, float dx, float dy, uint32_t tint) { spPart(sub, tx * 8, ty * 8, 8, 8, dx, dy, tint); } // GetSubtexture(tx * 8, ty * 8, 8, 8) drawn at (dx, dy)

// ---- CrushBlock.Render (Kevin): fill rect (62222b) inset 2, the 3x4 tile frame from objects/crushblock/block0<axes> (corners + random edges) with a black 1 px border copy on the outer sides,
// the lit_* edge strips on the side it moves toward while crushDir != 0, and the "crushblock_face" / "giant_crushblock_face" sprite at the centre (idle / hit -> direction / hurt on stopping).
// Not ported: the Shaker offset, SoundSources, water interaction.
void crushDraw(const Ent &e, float cx, float cy, bool front) {
	if (front) return;
	const CrushData &c = crd[e.aux];
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake(c.giant ? "giant_crushblock_face" : "crushblock_face", "idle")); a.mark = 0; }
	Sprite &f = a.spr[0];
	int dcode = c.dirx < 0 ? 1 : c.dirx > 0 ? 2 : c.diry < 0 ? 3 : c.diry > 0 ? 4 : 0;
	if (adTick(a)) {
		if (dcode != a.mark) { if (dcode) { f.play("hit", true); f.finished = false; } else f.play("hurt", true); a.mark = dcode; }
		f.update();
		if (f.finished && f.onFinishId == "hit") { f.finished = false; static const char *dn[5] = {"idle", "left", "right", "up", "down"}; f.play(dn[dcode], true); }
	}
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy), w = (float)e.w, h = (float)e.h;
	rect(x + 2, y + 2, w - 4, h - 4, 0x62222BFF);
	int ax = (c.canH && c.canV) ? 3 : c.canH ? 1 : 2;
	static int cbBlk[4] = {-2, -2, -2, -2}, cbLit[4] = {-2, -2, -2, -2}; // atlas sub ids never change while the game runs: resolved once, not formatted + hashed per block per frame
	if (cbBlk[ax] == -2) { char nm[48]; snprintf(nm, sizeof nm, "objects/crushblock/block%02d", ax); cbBlk[ax] = findSub(nm); }
	if (cbLit[0] == -2) { cbLit[0] = findSub("objects/crushblock/lit_left"); cbLit[1] = findSub("objects/crushblock/lit_right"); cbLit[2] = findSub("objects/crushblock/lit_top"); cbLit[3] = findSub("objects/crushblock/lit_bottom"); }
	int blk = cbBlk[ax], litL = cbLit[0], litR = cbLit[1], litT = cbLit[2], litB = cbLit[3];
	if (blk >= 0) {
		int nx = (int)(w / 8.f) - 1, ny = (int)(h / 8.f) - 1;
		auto img = [&](int ix, int iy, int tx, int ty, int bx, int by) {
			float px = x + (float)(ix * 8), py = y + (float)(iy * 8);
			if (bx) e3Tile(blk, tx, ty, px + (float)bx, py, 0x000000FFu);
			if (by) e3Tile(blk, tx, ty, px, py + (float)by, 0x000000FFu);
			e3Tile(blk, tx, ty, px, py);
			if (bx || by) {
				if (bx < 0 && dcode == 1) e3Tile(litL, 0, ty, px, py); else if (bx > 0 && dcode == 2) e3Tile(litR, 0, ty, px, py);
				if (by < 0 && dcode == 3) e3Tile(litT, tx, 0, px, py); else if (by > 0 && dcode == 4) e3Tile(litB, tx, 0, px, py);
			}
		};
		auto pick = [&](int i, int j) { return 1 + e3Hash(i, j, e.x * 31 + e.y) % 2; };
		img(0, 0, 0, 0, -1, -1); img(nx, 0, 3, 0, 1, -1); img(0, ny, 0, 3, -1, 1); img(nx, ny, 3, 3, 1, 1);
		for (int i = 1; i < nx; i++) { img(i, 0, pick(i, 0), 0, 0, -1); img(i, ny, pick(i, 1), 3, 0, 1); }
		for (int j = 1; j < ny; j++) { img(0, j, 0, pick(0, j), -1, 0); img(nx, j, 3, pick(1, j), 1, 0); }
	}
	f.px = w / 2.f; f.py = h / 2.f;
	if (dcode == 0 && !player.dead) { // face leans toward a touching player
		auto touch = [&](int dx, int dy) { return overlap(player.left(), player.top(), player.right(), player.bottom(), e.x + dx, e.y + dy, e.x + e.w + dx, e.y + e.h + dy); };
		if (touch(-1, 0)) f.px -= 1.f; else if (touch(1, 0)) f.px += 1.f; else if (touch(0, -1)) f.py -= 1.f;
	}
	f.render((float)e.x, (float)e.y, cx, cy);
}

// ---- BounceBlock.Render: a 8x8 tile grid from objects/bumpblocknew/fire00 (hot) or ice00 (cold) - first/last row+column are the edge tiles, inner ones random - plus the animated centre sprite.
// Hidden while broken and until the reform alarm (reformed); then the white reappear flash. The debris is objects.cpp (bbDebris*). Not ported: the shake.
void bounceDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || !e.collidable) return;
	const BounceData &b = bbd[e.aux];
	if (b.reformTimer > 0.f) return; // !reformed
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("bumpBlockCenterFire", "idle")); a.spr.push_back(adMake("bumpBlockCenterIce", "idle")); }
	if (adTick(a)) { a.spr[0].update(); a.spr[1].update(); }
	int src = findSub(b.ice ? "objects/BumpBlockNew/ice00" : "objects/BumpBlockNew/fire00");
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	if (src >= 0) {
		int n1 = subs[(size_t)src].w / 8, n2 = subs[(size_t)src].h / 8;
		for (int i = 0; i < e.w; i += 8) for (int j = 0; j < e.h; j += 8) {
			int tx = i == 0 ? 0 : (i >= e.w - 8 ? n1 - 1 : 1 + e3Hash(i, j, e.x) % (n1 > 2 ? n1 - 2 : 1));
			int ty = j == 0 ? 0 : (j >= e.h - 8 ? n2 - 1 : 1 + e3Hash(j, i, e.y) % (n2 > 2 ? n2 - 2 : 1));
			e3Tile(src, tx, ty, x + (float)i, y + (float)j);
		}
	}
	Sprite &s = a.spr[b.ice ? 1 : 0]; s.px = (float)e.w / 2.f; s.py = (float)e.h / 2.f;
	s.render((float)e.x, (float)e.y, cx, cy);
	if (b.reappearFlash > 0.f) { // Draw.Rect(X - n2, Y - n2, Width + n2 * 2, Height + n2 * 2, White * n), n = CubeOut(reappearFlash), n2 = n * 2
		float n = easeCubeOut(b.reappearFlash), n2 = n * 2.f;
		rect(x - n2, y - n2, (float)e.w + n2 * 2.f, (float)e.h + n2 * 2.f, 0xFFFFFF00u | (uint32_t)(n * 255.f));
	}
}

// ---- TouchSwitch (Depth 2000): Update's ease / colour / pulse and Render. The border (objects/touchswitch/container) is drawn black one pixel up, then in icon.Color scaled by the pulse; the icon is the "spin" animation
// (objects/touchswitch/icon00-05, 0.1 s / Rate, Rate = 4 after activation (e.timer2) easing down to 0.1 once Finished) or "idle" (icon00). icon.Color = Lerp(5fcde4, Finished ? f141df : white, ease) * (0.5 + (sin(timer) + 1) / 2 *
// (1 - ease) * 0.5 + 0.5 * ease), alpha included (plat_alpha). The pulse is Wiggler(0.5 s, 4 Hz) * 0.25, started by OnActivate and when the finished icon settles. e.flag = Switch.Activated, allSwitchesOn() = Finished.
// Not ported: the displacement burst.
static uint32_t tsLerp(uint32_t a, uint32_t b, float t) { uint32_t r = 0; for (int s = 24; s >= 8; s -= 8) { float ca = (float)((a >> s) & 255u), cb = (float)((b >> s) & 255u); r |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << s; } return r | 0xFFu; }
void touchSwitchDraw(const Ent &e, float cx, float cy, bool front) {
	if (front) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	bool finished = e.flag && allSwitchesOn();
	if (fresh) { a.v[0] = (finished && e.timer2 <= 0.f) ? 1.f : 0.f; a.mark = e.flag ? 1 : 0; a.mark2 = 0; a.v[5] = e.timer2; }
	if (adTick(a)) {
		a.v[1] += DT * 8.f; // timer
		float target = e.flag ? 1.f : 0.f; a.v[0] = approach(a.v[0], target, DT * 2.f); // ease
		if ((e.flag ? 1 : 0) != a.mark) { a.mark = e.flag ? 1 : 0; if (e.flag) { a.v[3] = 1.f; a.v[4] = 0.f; } } // OnActivate: wiggler.Start
		if (finished && a.v[5] > 0.1f && e.timer2 <= 0.1f && e.timer2 > 0.f) { a.v[3] = 1.f; a.v[4] = 0.f; a.mark2 = 1; } // the icon settles: wiggler.Start, Play("idle")
		a.v[5] = e.timer2;
		if (finished && e.timer2 <= 0.1f) a.mark2 = 1; // idle (also the start-finished switch: icon.Rate 0.1, Play("idle"))
		if (!(finished && a.mark2)) a.v[2] += DT * (e.timer2 > 0.f ? e.timer2 : 1.f); // the "spin" animation clock (Rate)
		if (a.v[3] > 0.f) { a.v[4] += (float)M_PI * 2.f * 4.f * DT; a.v[3] -= DT / 0.5f; if (a.v[3] < 0.f) a.v[3] = 0.f; }
	}
	float ease = a.v[0], wig = a.v[3] > 0.f ? cosf(a.v[4]) * a.v[3] : 0.f, pulse = 1.f + wig * 0.25f;
	if (e.visible) lightingAdd((float)e.x, (float)e.y, 0xFFFFFFFFu, 0.8f, 16.f, 32.f); // VertexLight(White, 0.8, 16, 32)
	bloomAdd((float)e.x, (float)e.y, ease, 16.f);                                         // BloomPoint(0, 16): Alpha = ease
	uint32_t col = tsLerp(0x5FCDE4FFu, finished ? 0xF141DFFFu : 0xFFFFFFFFu, ease);
	float mul = 0.5f + (sinf(a.v[1]) + 1.f) / 2.f * (1.f - ease) * 0.5f + 0.5f * ease;
	int fr = (finished && a.mark2) ? 0 : (int)(a.v[2] / 0.1f) % 6;
	static int tsIcon[6] = {-2, -2, -2, -2, -2, -2}, tsCont = -2; // resolved once per frame index
	if (tsCont == -2) tsCont = findSub("objects/touchswitch/container");
	if (fr >= 0 && fr <= 5 && tsIcon[fr] == -2) { char nm[48]; snprintf(nm, sizeof nm, "objects/touchswitch/icon%02d", fr); tsIcon[fr] = findSub(nm); }
	int cont = tsCont, icon = (fr >= 0 && fr <= 5) ? tsIcon[fr] : -1;
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	// icon.Color multiplies the texture (the tint is a multiply colour, its alpha the pulse): the tint mode is set here, not inherited (a leaked Solid mode drew the container as a flat pale disc and the icon as a flat colour)
	const uint32_t colA = (col & 0xFFFFFF00u) | (uint32_t)(fminf(fmaxf(mul, 0.f), 1.f) * 255.f + 0.5f);
	plat_tint_mode(true);
	if (cont >= 0) { const Sub &u = subs[(size_t)cont]; drawSub(cont, x, y - 1, u.w / 2.f, u.h / 2.f, 1, 1, 0x000000FFu); drawSub(cont, x, y, u.w / 2.f, u.h / 2.f, pulse, pulse, colA); }
	if (icon >= 0) { const Sub &u = subs[(size_t)icon]; drawSub(icon, x, y, u.w / 2.f, u.h / 2.f, 1, 1, colA); }
	plat_tint_mode(false);
}

// ---- SwitchGate.Render: 3x3 nine-slice of objects/switchgate/<block|mirror|temple> over the whole rect, then the icon (objects/switchgate/icon00, centred, black outline).
// Not ported: the Shaker offset, the icon spin / wiggle on activation, the persistent flag's styling.
void switchGateDraw(const Ent &e, float cx, float cy, bool front) {
	if (front) return;
	static std::vector<std::pair<std::vector<uint16_t>, int>> blkIds; int blk = -1; bool known = false; // the sprite name is the entity's string attribute (d.tiles): looked up once per name
	for (const auto &c : blkIds) if (c.first == e.d.tiles) { blk = c.second; known = true; break; }
	if (!known) {
		std::string sn = entString(e.d); for (char &ch : sn) ch = (char)tolower((unsigned char)ch);
		char nm[64]; snprintf(nm, sizeof nm, "objects/switchgate/%s", sn.empty() ? "block" : sn.c_str()); blk = findSub(nm); if (blk < 0) blk = findSub("objects/switchgate/block"); // GFX.Game["objects/switchgate/" + spriteName]: block / mirror / temple / stars
		blkIds.push_back({e.d.tiles, blk});
	}
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	if (blk >= 0) {
		int nx = e.w / 8, ny = e.h / 8;
		for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) e3Tile(blk, i == 0 ? 0 : i == nx - 1 ? 2 : 1, j == 0 ? 0 : j == ny - 1 ? 2 : 1, x + (float)(i * 8), y + (float)(j * 8));
	} else { rect(x, y, (float)e.w, (float)e.h, 0x5FCDE4FF); rect(x + 1, y + 1, (float)e.w - 2, (float)e.h - 2, 0x101830FF); }
	// the icon (Sprite "spin", Rate = e.timer: 0 before the switches are on, 0 -> 1 as the gate wakes (colour 5fcde4 -> white), 1+ while it slides, then draining back to 0 (colour white -> f141df, frame 0) and a Wiggler(0.5, 4) scale pulse)
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.v[0] = 0.f; a.mark = 0; }
	if (adTick(a)) {
		if (e.timer > 0.f) { a.mark = 1; a.v[0] += DT * e.timer; } // spinning at Rate (0.1 s per frame / Rate)
		else if (a.mark == 1) { a.mark = 2; a.v[0] = 0.f; a.v[3] = 1.f; a.v[4] = 0.f; } // Rate drained: SetAnimationFrame(0), wiggler.Start
		if (a.v[3] > 0.f) { a.v[4] += (float)M_PI * 2.f * 4.f * DT; a.v[3] -= DT / 0.5f; if (a.v[3] < 0.f) a.v[3] = 0.f; }
	}
	float rate = fminf(fmaxf(e.timer, 0.f), 1.f);
	if (e.timer >= 1.f) a.v[5] = 1.f; // the wake-up ramp (Rate 0 -> 1) is over: from now on the colour is the drain Lerp(active, finish, 1 - Rate)
	uint32_t col = a.mark == 0 ? 0x5FCDE4FFu : a.mark == 2 ? 0xF141DFFFu : a.v[5] < 1.f ? tsLerp(0x5FCDE4FFu, 0xFFFFFFFFu, rate) : tsLerp(0xF141DFFFu, 0xFFFFFFFFu, rate);
	float wig = a.v[3] > 0.f ? cosf(a.v[4]) * a.v[3] : 0.f, sc = 1.f + wig;
	int fr = a.mark == 1 ? (int)(a.v[0] / 0.1f) % 6 : 0;
	static int sgIcon[6] = {-2, -2, -2, -2, -2, -2};
	if (fr >= 0 && fr <= 5 && sgIcon[fr] == -2) { char inm[48]; snprintf(inm, sizeof inm, "objects/switchgate/icon%02d", fr); sgIcon[fr] = findSub(inm); }
	int icon = (fr >= 0 && fr <= 5) ? sgIcon[fr] : -1;
	if (icon >= 0) {
		const Sub &u = subs[(size_t)icon]; float ix = x + e.w / 2.f, iy = y + e.h / 2.f;
		plat_tint_mode(true); // Sprite.Color multiplies the texture; the black outline is the same in either mode. Set explicitly: the mode is global state
		for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) drawSub(icon, ix + (float)dx, iy + (float)dy, u.w / 2.f, u.h / 2.f, sc, sc, 0x000000FFu); // Sprite.DrawOutline
		drawSub(icon, ix, iy, u.w / 2.f, u.h / 2.f, sc, sc, col);
		plat_tint_mode(false);
	}
}

// ---- TempleCrackedBlock.Render: one objects/temple/breakBlock<NN> tile (random pick per cell) per 8x8 cell.
void crackedBlockDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || !e.collidable) return;
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	for (int i = 0; i < e.w / 8; i++) for (int j = 0; j < e.h / 8; j++) {
		static int bbSub[10] = {-2, -2, -2, -2, -2, -2, -2, -2, -2, -2}; int bk = e3Hash(i, j, e.x * 17 + e.y) % 10;
		if (bk >= 0 && bk < 10 && bbSub[bk] == -2) { char nm[48]; snprintf(nm, sizeof nm, "objects/temple/breakBlock%02d", bk); bbSub[bk] = findSub(nm); }
		int s = (bk >= 0 && bk < 10) ? bbSub[bk] : -1; if (s >= 0) drawSub(s, x + (float)(i * 8), y + (float)(j * 8), 0, 0);
	}
}

// ---- TheoCrystalPedestal (Depth 8998): Image characters/theoCrystal/pedestal, Justify (0.5, 1) at Position = collider (-16,-64) + (16, 64).
void pedestalDraw(const Ent &e, float cx, float cy, bool front) {
	if (front) return;
	int s = findSub("characters/theoCrystal/pedestal"); if (s < 0) return;
	const Sub &u = subs[(size_t)s];
	drawSub(s, floorf((float)e.x + 16.f - cx), floorf((float)e.y + 64.f - cy), u.w / 2.f, (float)u.h);
}

// ---- TempleBigEyeball: sprite "temple_eyeball" at Position (the 48x64 hitbox is (-24,-32)) plus the pupil (danger/templeeye/pupil) offset 12 px toward the player.
// Not ported: the bounce / pupil wigglers and the pupil's approach speed (the pupil snaps to its target).
void eyeballDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || !e.visible) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("temple_eyeball", "idle"));
	Sprite &s = a.spr[0];
	if (adTick(a)) { if (e.up && s.currentId != "burst" && !s.finished) s.play("burst"); s.update(); } // e.up: burst started (co2 after the crystal hit)
	float px = (float)e.x + 24.f, py = (float)e.y + 32.f;
	s.render(px, py, cx, cy);
	if (e.up && s.finished) return;
	int pu = findSub("danger/templeeye/pupil");
	if (pu >= 0) {
		float ox = 0.f, oy = 0.f;
		if (!player.dead) { V2 pc = playerCenter(); float dx = pc.x - px, dy = pc.y - py, d = sqrtf(dx * dx + dy * dy); if (d > 0.f) { ox = dx / d * 12.f; oy = dy / d * 12.f; } }
		const Sub &u = subs[(size_t)pu];
		drawSub(pu, floorf(px + ox - cx), floorf(py + oy - cy), u.w / 2.f, u.h / 2.f);
	}
}
