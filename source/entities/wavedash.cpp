// wavedash.cpp - the Farewell cafe computer: WaveDashTutorialMachine's TalkComponent / InteractRoutine / SkipInteraction, WaveDashPresentation, WaveDashPage00..06 and
// WaveDashPlaybackTutorial (Celeste/WaveDash*.cs). The building itself is playback.cpp (wdmUpdate calls wdTalk).
//
// Rendering: like the original every page is drawn into its own target (here 400x225 = the 1920x1080 page space * HS) and the presentation composes prev / curr into a screen
// target that is drawn in a window that opens with `ease`. All art / text is drawn in the original's 1920x1080 page coordinates through the UI helpers (guiDraw, activeDraw, plat rects).
// Atlas "WaveDashing": tools/ui_assets.py packs its 11 images as wd/<name> (HSF scaled; the playback platform strips at 4 * HSF because the original draws them at 4x).
// Translation notes (nothing is substituted): Transitions.Rotate3D is the original's RenderQuad maths (RotationY, T(0,0,-dist), perspective FOV pi/4, near 1, far 10) with the quad cut into 64
// vertical strips (the 3DS rasteriser interpolates affinely, the original's GPU perspective-correct: 64 strips converge to the same picture), far quad first (the original's depth test);
// Transitions.Spiral is the original's rotated (num3 = (1 - ease) * 12) + scaled draw about Celeste.TargetCenter as one textured quad (plat_rt_tris). Draw.Line thick lines are quads (drawThickLine).
// SpeedRing draws its rings into a 256 x 256 sheet at 1x (Draw.Line, 1 px) and the sheet cells are drawn point-sampled at 4x like the original. Dash trail snapshots show the sprite frame only
// (trail snapshots bake hair + sprite into the 512 x 512 cell buffer like TrailManager.BeforeRender).
#include "game_internal.h"

// ---- the presentation
enum { WD_SCALEIN, WD_FADEIN, WD_ROTATE3D, WD_BLOCKY, WD_SPIRAL };
WdState wd;
static int wdCurRt = -1;
 // moonglitch.cpp
static void wdPbInit(WdPb &w, const char *name, float ox, float oy, float d0x, float d0y, float d1x, float d1y) { // PlayerPlayback(offset, MadelineNoBackpack, PlaybackData.Tutorials[name])
	w = WdPb(); PgData &d = w.d; d.tl = pgTutorial(name); if (!d.tl || d.tl->empty()) return;
	d.sx0 = d.px = d.lastX = ox; d.sy0 = d.py = d.lastY = oy; d.duration = d.tl->back().ts; d.trimStart = 0; d.trimEnd = d.duration;
	d.spr.create("player_no_backpack"); d.showTrail = false;
	pgSetFrame(d, 0, false);
	for (int i = 0; i < 10; i++) pgHairAfterUpdate(d);
	d.visible = false; d.index = (int)d.tl->size(); d.loopDelay = 0.f; d.startDelay = 0.f;
	w.dir0 = atan2f(d0y, d0x); w.dir1 = atan2f(d1y, d1x); w.ok = true;
	for (int k = 0; k < 4; k++) { char n[40]; snprintf(n, sizeof n, "effects/slash/%02d", k); w.slashSub[k] = findSub(n); }
}
static void wdPbTrail(WdPb &w) { // CreateTrail: TrailManager.Add(Position, Sprite, Hair, Scale, Player.UsedHairColor, 0)
	PgData &d = w.d; int s = d.spr.curSub(); if (s < 0 || !d.spr.data) return;
	WdTrail t; t.sub = s; t.x = d.px; t.y = d.py; t.px = d.spr.px; t.py = d.spr.py; t.sx = d.spr.scx; t.sy = d.spr.scy; t.col = 0xAC3232FFu; // Player.UsedHairColor (the default hair colour; Player.NormalHair)
	t.hair.n = 4; t.hair.facing = d.hfacing; t.hair.sx = fabsf(d.spr.scx); { HairMeta hm; t.hair.frame = pgHairMeta(d.spr, &hm) ? hm.frame : 0; } for (int k = 0; k < 4; k++) { t.hair.hx[k] = d.hx[k]; t.hair.hy[k] = d.hy[k]; }
	const Sub &u = subs[s]; t.ox = d.spr.data->hasOrigin ? d.spr.data->ox : u.w * d.spr.data->jx; t.oy = d.spr.data->hasOrigin ? d.spr.data->oy : u.h * d.spr.data->jy;
	w.trails.push_back(t);
}
static void wdPbUpdate(WdPb &w) { // WaveDashPlaybackTutorial.Update (PlayerPlayback.Update first)
	if (!w.ok) return; PgData &d = w.d;
	if (d.startDelay > 0.f) d.startDelay -= DT;
	d.lastX = d.px; d.lastY = d.py; d.spr.update(DT);
	if (d.index >= (int)d.tl->size() - 1 || d.time >= d.trimEnd) {
		if (d.visible) Audio::Play("event:/new_content/char/tutorial_ghost/disappear");
		d.visible = false; d.px = d.sx0; d.py = d.sy0; d.loopDelay -= DT;
		if (d.loopDelay <= 0.f) { Audio::Play("event:/new_content/char/tutorial_ghost/appear"); d.visible = true; d.time = d.trimStart; d.index = 0; d.loopDelay = 0.25f; while (d.index < (int)d.tl->size() - 1 && d.time > (*d.tl)[(size_t)d.index].ts) d.index++; pgSetFrame(d, d.index, false); } // Restart
	} else if (d.startDelay <= 0.f) {
		pgSetFrame(d, d.index, false); d.time += DT;
		while (d.index < (int)d.tl->size() - 1 && d.time >= (*d.tl)[(size_t)d.index + 1].ts) d.index++;
	}
	pgHairAfterUpdate(d);
	if (d.spr.currentId == "dash" && d.spr.frame == 0) {
		if (!w.dashing) {
			w.dashing = true; celesteFreeze(0.05f);
			WdSlash s; s.x = d.px; s.y = d.py - 2.f; float a = w.firstDash ? w.dir0 : w.dir1; s.dx = cosf(a); s.dy = sinf(a); s.rot = fabsf(a - (float)M_PI) > 0.01f ? a : 0.f; w.slashes.push_back(s); // SlashFx.Burst(Playback.Center, ...)
			w.dashTrailTimer = 0.1f; w.dashTrailCounter = 2; wdPbTrail(w);
			if (w.firstDash) w.launchedDelay = 0.15f;
			w.firstDash = !w.firstDash;
		}
	} else w.dashing = false;
	if (w.dashTrailTimer > 0.f) { w.dashTrailTimer -= DT; if (w.dashTrailTimer <= 0.f) { wdPbTrail(w); w.dashTrailCounter--; if (w.dashTrailCounter > 0) w.dashTrailTimer = 0.1f; } }
	if (w.launchedDelay > 0.f) { w.launchedDelay -= DT; if (w.launchedDelay <= 0.f) { w.launched = true; w.launchedTimer = 0.f; } }
	if (w.launched) {
		float prev = w.launchedTimer; w.launchedTimer += DT;
		if (w.launchedTimer >= 0.5f) { w.launched = false; w.launchedTimer = 0.f; }
		else if (floorf(w.launchedTimer / 0.15f) != floorf(prev / 0.15f)) { WdRing r; r.x = d.px; r.y = d.py - 2.f; float a = atan2f(d.py - d.lastY, d.px - d.lastX); r.nx = cosf(a); r.ny = sinf(a); w.rings.push_back(r); } // Calc.OnInterval(timer, prev, 0.15)
	}
	// Snapshot / SlashFx / SpeedRing updates
	for (WdTrail &t : w.trails) t.percent += DT / 1.f;
	for (size_t k = 0; k < w.trails.size();) { if (w.trails[k].percent >= 1.f) w.trails.erase(w.trails.begin() + (long)k); else k++; }
	for (WdSlash &s : w.slashes) { s.x += s.dx * 8.f * DT; s.y += s.dy * 8.f * DT; s.t += DT; s.frame = (int)(s.t / 0.1f); }
	for (size_t k = 0; k < w.slashes.size();) { if (w.slashes[k].frame >= 4) w.slashes.erase(w.slashes.begin() + (long)k); else k++; }
	for (WdRing &r : w.rings) { r.lerp += 3.f * DT; r.x += r.nx * 10.f * DT; r.y += r.ny * 10.f * DT; }
	for (size_t k = 0; k < w.rings.size();) { if (w.rings[k].lerp >= 1.f) w.rings.erase(w.rings.begin() + (long)k); else k++; }
	w.hasUpdated = true;
}
// WaveDashPlaybackTutorial.Render(position, 4): world units * 4 about `position` (page space), drawn into the current target (1:1 with the page * HS)
static void wdPbRender(WdPb &w, float px, float py, const std::function<void()> &onRender) {
	if (!w.ok) return; PgData &d = w.d; const float K = 4.f * HS;
	auto mx = [&](float wx) { return (px + wx * 4.f) * HS; }; auto my = [&](float wy) { return (py + wy * 4.f) * HS; };
	if (!w.trails.empty()) { // TrailManager: the hair + sprite silhouettes into the 8 x 8 cell buffer, each cell drawn tinted (Color * 0.75 * (1 - CubeOut(percent))) at 4x, point sampled
		if (wd.rtTrail == -2) { wd.rtTrail = plat_rt_create(512, 512); plat_rt_unit(wd.rtTrail); } // cell coordinates are texels
		if (wd.rtTrail >= 0) {
			plat_rt_base(wdCurRt); plat_rt_set(wd.rtTrail); plat_rt_clear(0x00000000u);
			for (size_t i = 0; i < w.trails.size() && i < 64; i++) { const WdTrail &t = w.trails[i]; float ccx = ((float)(i % 8) + 0.5f) * 64.f, ccy = ((float)(i / 8) + 0.5f) * 64.f;
				TrailHair h = t.hair; for (int k = 0; k < h.n; k++) { h.hx[k] += ccx - t.x; h.hy[k] += ccy - t.y; }
				trailDrawHair(h, 0.f, 0.f, 1.f); drawSub(t.sub, floorf(ccx + t.px), floorf(ccy + t.py), t.ox, t.oy, t.sx, t.sy, 0xFFFFFFFFu); }
			plat_rt_set(-1);
			for (size_t i = 0; i < w.trails.size() && i < 64; i++) { const WdTrail &t = w.trails[i]; float num = 0.75f * (1.f - easeCubeOut(t.percent)); if (num <= 0.f) continue;
				float sx = (float)(i % 8 * 64), sy = (float)(i / 8 * 64), x0 = mx(t.x) - 32.f * K, y0 = my(t.y) - 32.f * K, x1 = x0 + 64.f * K, y1 = y0 + 64.f * K;
				float r = (float)(t.col >> 24) / 255.f * num, g = (float)((t.col >> 16) & 255) / 255.f * num, b = (float)((t.col >> 8) & 255) / 255.f * num, a = (float)(t.col & 255) / 255.f * num;
				PVtx q[6] = {{x0, y0, sx, sy, r, g, b, a}, {x1, y0, sx + 64.f, sy, r, g, b, a}, {x1, y1, sx + 64.f, sy + 64.f, r, g, b, a}, {x0, y0, sx, sy, r, g, b, a}, {x1, y1, sx + 64.f, sy + 64.f, r, g, b, a}, {x0, y1, sx, sy + 64.f, r, g, b, a}};
				drawCalls++; plat_rt_tris(wd.rtTrail, q, 6, false); }
		}
	}
	for (const WdSlash &s : w.slashes) if (s.frame >= 0 && s.frame < 4 && w.slashSub[s.frame] >= 0) { const Sub &u = subs[w.slashSub[s.frame]]; drawSubRot(w.slashSub[s.frame], mx(s.x), my(s.y), (float)u.w / 2.f, (float)u.h / 2.f, K, K, s.rot, 0); }
	if (!w.rings.empty()) { // SpeedRing.DrawToBuffer: the rings into the 4 x 4 sheet of 64 x 64 cells (1 px white lines), then each cell point-sampled at 4x with White * Lerp(0.6, 0, lerp)
		if (wd.rtRing == -2) { wd.rtRing = plat_rt_create(256, 256); plat_rt_unit(wd.rtRing); }
		if (wd.rtRing >= 0) {
			plat_rt_base(wdCurRt); plat_rt_set(wd.rtRing); plat_rt_clear(0x00000000u);
			for (size_t k = 0; k < w.rings.size() && k < 16; k++) {
				const WdRing &r = w.rings[k]; float cx = (float)(k % 4 * 64 + 32), cy = (float)(k / 4 * 64 + 32), maxR = 4.f + 10.f * r.lerp;
				auto vec = [&](float rad, float &vx, float &vy) { float c = cosf(rad), s2 = sinf(rad); float len = maxR + (maxR * 0.5f - maxR) * fabsf(c * r.nx + s2 * r.ny); vx = c * len; vy = s2 * len; };
				float v0x, v0y; vec(0.f, v0x, v0y);
				for (int i = 1; i <= 8; i++) { float v1x, v1y; vec((float)i * ((float)M_PI / 8.f), v1x, v1y);
					drawThickLine(cx + v0x, cy + v0y, cx + v1x, cy + v1y, 1.f, 0xFFFFFFFFu); drawThickLine(cx - v0x, cy - v0y, cx - v1x, cy - v1y, 1.f, 0xFFFFFFFFu); v0x = v1x; v0y = v1y; }
			}
			plat_rt_set(-1);
			for (size_t k = 0; k < w.rings.size() && k < 16; k++) {
				const WdRing &r = w.rings[k]; float a = 0.6f * (1.f - r.lerp); if ((int)(a * 255.f) <= 0) continue;
				float sx = (float)(k % 4 * 64), sy = (float)(k / 4 * 64), x0 = mx(r.x - 32.f), y0 = my(r.y - 32.f), x1 = mx(r.x + 32.f), y1 = my(r.y + 32.f);
				PVtx q[6] = {{x0, y0, sx, sy, a, a, a, a}, {x1, y0, sx + 64.f, sy, a, a, a, a}, {x1, y1, sx + 64.f, sy + 64.f, a, a, a, a}, {x0, y0, sx, sy, a, a, a, a}, {x1, y1, sx + 64.f, sy + 64.f, a, a, a, a}, {x0, y1, sx, sy + 64.f, a, a, a, a}};
				drawCalls++; plat_rt_tris(wd.rtRing, q, 6, false);
			}
		}
	}
	if (d.visible && w.hasUpdated) { // Playback.Render: the hair, then the sprite (Depth 9008)
		HairMeta hm; bool hairVis = false; int hairFrame = 0;
		if (pgHairMeta(d.spr, &hm)) { hairVis = hm.vis != 0; hairFrame = hm.frame; }
		if (hairVis && hairSub >= 0) {
			const int off[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
			for (int pass = 0; pass < 2; pass++) for (int k = 0; k < 4; k++) {
				int n = pass == 0 ? k : 3 - k; int s = (n == 0 && hairFrame < (int)bangs.size()) ? bangs[(size_t)hairFrame] : hairSub;
				float num = 0.25f + (1.f - (float)n / 4.f) * 0.75f, hsx = (n == 0 ? (float)d.hfacing : num) * fabsf(d.spr.scx), hsy = num;
				float hx = n == 0 ? floorf(d.hx[0]) : d.hx[n], hy = n == 0 ? floorf(d.hy[0]) : d.hy[n];
				if (pass == 0) { for (auto &o : off) drawSub(s, floorf(mx(hx)) + (float)o[0] * K, floorf(my(hy)) + (float)o[1] * K, 5, 5, hsx * K, hsy * K, 0x000000FF); }
				else drawSub(s, floorf(mx(hx)), floorf(my(hy)), 5, 5, hsx * K, hsy * K, d.hairCol);
			}
		}
		float sx = d.spr.scx, sy = d.spr.scy; d.spr.scx = sx * K; d.spr.scy = sy * K;
		d.spr.render(mx(d.px), my(d.py), 0.f, 0.f, 0, 1.f);
		d.spr.scx = sx; d.spr.scy = sy;
	}
	if (onRender) onRender();
}

static const uint32_t WD_PAGECOL[7] = {0x118475FFu, 0x9FC5E8FFu, 0xFFF2CCFFu, 0xD9EAD3FFu, 0xF4CCCCFFu, 0xFFF2CCFFu, 0xD9D2E9FFu};
static const int WD_TRANS[7] = {WD_SCALEIN, WD_SCALEIN, WD_ROTATE3D, WD_BLOCKY, WD_FADEIN, WD_SPIRAL, WD_ROTATE3D};

static std::string wdDialogRaw(const char *key) { // Dialog.Get: the lines of the entry joined (the lists carry explicit {n})
	dialogClean(key); // loads dialogFile
	std::string k = key; for (char &c : k) c = (char)toupper((unsigned char)c);
	std::string tag = "\n=" + k + "\n"; size_t p = dialogFile.find(tag); std::string out; if (p == std::string::npos) return out; p += tag.size();
	while (p < dialogFile.size() && dialogFile[p] != '=') {
		size_t e = dialogFile.find('\n', p); if (e == std::string::npos) e = dialogFile.size();
		std::string line = dialogFile.substr(p, e - p); p = e + 1;
		size_t b1 = line.find('|'), b2 = b1 == std::string::npos ? b1 : line.find('|', b1 + 1), b3 = b2 == std::string::npos ? b2 : line.find('|', b2 + 1);
		if (b3 != std::string::npos) out += line.substr(b3 + 1);
	}
	return out;
}
static uint32_t wdHsv(float h, float s, float v) { // Calc.HsvToColor
	float r = v, g = v, b = v; if (s > 0.f) { h = (h - floorf(h)) * 6.f; int i = (int)h; float f = h - (float)i, p = v * (1.f - s), q = v * (1.f - s * f), t = v * (1.f - s * (1.f - f));
		switch (i % 6) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break; case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; break; } }
	return ((uint32_t)(r * 255.f + 0.5f) << 24) | ((uint32_t)(g * 255.f + 0.5f) << 16) | ((uint32_t)(b * 255.f + 0.5f) << 8) | 0xFFu;
}
static std::unique_ptr<AreaCompleteTitle> wdTitle(float x, float y, const std::string &text, float scale) { // AreaCompleteTitle(origin, text, scale, rainbow: true)
	std::unique_ptr<AreaCompleteTitle> t(new AreaCompleteTitle(x, y, text, scale)); t->px = 0; t->py = 0;
	for (AreaCompleteTitle::Letter &l : t->letters) { int i = (int)floorf((l.delay - 0.2f) / 0.02f + 0.5f); l.Color = wdHsv((float)i / (float)text.size(), 0.8f, 0.9f); l.Shadow = colLerpRgb(l.Color >> 8, 0x000000u, 0.7f); }
	return t;
}
static GuiTex wdTex(const char *name) { GuiTex t; std::string n = std::string("wd/") + name; t.load(n.c_str(), 0, 0); return t; }
static void wdRect(float x, float y, float w, float h, uint32_t rgba) { rect(x * HS, y * HS, w * HS, h * HS, rgba); }
static uint32_t wdMulA(uint32_t c, float a) { return owMulAlpha(c, a); }
static void wdHeading(const char *key) { activeDraw(dialogClean(key).c_str(), 128.f, 100.f, 0.f, 0.f, 1.5f, 0xFFFFFFFFu, 2.f, 0x000000FFu); } // ActiveFont.DrawOutline(.., (128, 100), 0, 1.5, White, 2, Black)
static void wdListDraw(const PageText &t, float lx, float ly, float jx, float jy, float scale, bool perLine, int upTo) { // FancyText.Text.Draw(..., start 0, end upTo) in page space
	float widest = t.widest(), total = 0.f; for (float ls : t.lineScale) total += ls;
	std::vector<float> lineY((size_t)t.lines, 0.f); for (int i = 1; i < t.lines; i++) lineY[(size_t)i] = lineY[(size_t)i - 1] + fontLine * t.lineScale[(size_t)i - 1] * scale;
	int n = 0;
	for (const TChar &c : t.chars) {
		if (c.kind != TChar::CHAR) continue; if (upTo >= 0 && n++ >= upTo) break;
		const Glyph *g = glyphFor(c.c); if (!g || !g->w || !g->h) continue;
		float val = scale * c.scale, bx = perLine ? lx - jx * t.lineW[(size_t)c.line] * scale : lx - jx * widest * scale, by = ly - jy * total * fontLine * scale + lineY[(size_t)c.line];
		float gx = (bx + c.x * scale + (float)g->xo * val) * HS, gy = (by + ((float)g->yo + c.yoff) * val + (c.wave ? sinf(wd.time * 8.f + (float)c.index * 0.5f) * 4.f * val : 0.f)) * HS;
		drawCalls++; drawGlyph(g, gx, gy, val * HS, val * HS, 0.f, c.color);
	}
}
static int wdCharCount(const PageText &t) { int n = 0; for (const TChar &c : t.chars) if (c.kind == TChar::CHAR) n++; return n; }

// ---- pages: Routine (coroutine), Update, Render
// ActiveFont.Draw under a rotation + translation matrix: every glyph is placed in the rotated frame (justify (0.5, 0.5), scale), drawn with plat_glyph's rotation about the glyph top-left
static void wdTextRot(const char *str, float ox, float oy, float rot, float scale, uint32_t rgba) {
	float w, h; activeMeasure(str, w, h); float lx = -0.5f * w * scale, ly = -0.5f * h * scale, c = cosf(rot), sn = sinf(rot), pen = 0.f; const char *p = str;
	while (*p) {
		uint32_t ch = utf8Next(p); if (ch == '\n') continue; const Glyph *g = glyphFor(ch); if (!g) continue;
		if (g->w && g->h) { float gx = lx + pen + (float)g->xo * scale, gy = ly + (float)g->yo * scale, X = ox + gx * c - gy * sn, Y = oy + gx * sn + gy * c; drawCalls++; drawGlyph(g, X * HS, Y * HS, scale * HS, scale * HS, rot, rgba); }
		pen += (float)g->xadv * scale;
	}
}
static Coro wdPress() { wd.waitingInput = true; while (!wd.confirm) co_await waitFrame(); wd.waitingInput = false; Audio::Play("event:/new_content/game/10_farewell/ppt_mouseclick"); }
static Coro wdTypeList(const char *key, float maxW, uint32_t col) { // the FancyText list reveal: one node per loop, 0.016 s per two nodes, a NewLine node waits for the button
	wd.list = assistLayout(wdDialogRaw(key), maxW, col); wd.listIndex = 0; int total = wdCharCount(wd.list); float delay = 0.f; int prevLine = 0;
	std::vector<int> lineOf; for (const TChar &c : wd.list.chars) if (c.kind == TChar::CHAR) lineOf.push_back(c.line);
	while (wd.listIndex < total) {
		if (wd.listIndex > 0 && lineOf[(size_t)wd.listIndex] != prevLine) { prevLine = lineOf[(size_t)wd.listIndex]; co_await sub(wdPress()); }
		else { delay += 0.008f; if (delay >= 0.016f) { delay -= 0.016f; co_await waitSeconds(0.016f); } }
		wd.listIndex++;
	}
}
static Coro wdPageRoutine(int p) {
	switch (p) {
	case 0: { // WaveDashPage00 (AutoProgress)
		wd.clockText.clear(); { time_t tt = time(nullptr); struct tm *lt = localtime(&tt); int h = lt ? lt->tm_hour : 12, m = lt ? lt->tm_min : 0; char b[24]; snprintf(b, sizeof b, "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, m, h >= 12 ? "PM" : "AM"); wd.clockText = b; }
		auto move = [&](float tx, float ty, float tm) -> Coro { float fx = wd.p0cx, fy = wd.p0cy; for (float t = 0.f; t < 1.f; t += DT / tm) { float e = easeSineOut(t); wd.p0cx = fx + (tx - fx) * e; wd.p0cy = fy + (ty - fy) * e; co_await waitFrame(); } };
		co_await waitSeconds(1.f); co_await sub(move(wd.p0cx, wd.p0cy - 80.f, 0.3f)); co_await waitSeconds(0.2f); co_await sub(move(600.f, 500.f, 0.8f)); co_await waitSeconds(0.7f);
		wd.p0sel = true; Audio::Play("event:/new_content/game/10_farewell/ppt_doubleclick"); co_await waitSeconds(0.1f); wd.p0sel = false; co_await waitSeconds(0.1f); wd.p0sel = true; co_await waitSeconds(0.08f); wd.p0sel = false; co_await waitSeconds(0.5f);
		wd.scaleInX = 600.f; wd.scaleInY = 500.f; break; }
	case 1: // WaveDashPage01
		Audio::SetAltMusic("event:/new_content/music/lvl10/intermission_powerpoint");
		co_await waitSeconds(1.f); wd.title[0] = wdTitle(960.f, 440.f, dialogClean("WAVEDASH_PAGE1_TITLE"), 2.f); co_await waitSeconds(1.f);
		while (wd.subtitleEase < 1.f) { wd.subtitleEase = approach(wd.subtitleEase, 1.f, DT); co_await waitFrame(); }
		co_await waitSeconds(0.1f); break;
	case 2: { // WaveDashPage02
		std::string src = dialogClean("WAVEDASH_PAGE2_TITLE"); std::vector<std::string> words; { size_t q = 0; while (q <= src.size()) { size_t e = src.find('|', q); if (e == std::string::npos) e = src.size(); words.push_back(src.substr(q, e - q)); q = e + 1; } }
		float px = 128.f, py = 128.f; float sp = 0.f; { float w, h; activeMeasure(" ", w, h); sp = w * 1.5f; }
		for (const std::string &wt : words) { float w, h; activeMeasure(wt.c_str(), w, h); WdTitleText tt; tt.text = wt; tt.x = px; tt.y = py; tt.width = w * 1.5f; wd.p2title.push_back(tt); size_t k = wd.p2title.size() - 1;
			while (wd.p2title[k].ease < 1.f) { wd.p2title[k].ease = approach(wd.p2title[k].ease, 1.f, DT * 4.f); co_await waitFrame(); } co_await waitSeconds(0.2f); px += tt.width + sp; }
		co_await sub(wdPress());
		co_await sub(wdTypeList("WAVEDASH_PAGE2_LIST", 1920.f, 0x000000B3u));
		co_await sub(wdPress());
		Audio::Play("event:/new_content/game/10_farewell/ppt_impossible");
		while (wd.impossibleEase < 1.f) { wd.impossibleEase = approach(wd.impossibleEase, 1.f, DT); co_await waitFrame(); }
		break; }
	case 3: { // WaveDashPage03
		wd.p3title = dialogClean("WAVEDASH_PAGE3_TITLE"); wd.p3shown.clear();
		while (wd.p3shown.size() < wd.p3title.size()) { wd.p3shown += wd.p3title[wd.p3shown.size()]; co_await waitSeconds(0.05f); }
		co_await sub(wdPress());
		Audio::Play("event:/new_content/game/10_farewell/ppt_wavedash_whoosh");
		while (wd.clipEase < 1.f) { wd.clipEase = approach(wd.clipEase, 1.f, DT); co_await waitFrame(); }
		co_await waitSeconds(0.25f);
		wd.p3info = assistLayout(wdDialogRaw("WAVEDASH_PAGE3_INFO"), 1920.f - 240.f, 0x000000B3u); wd.p3infoOn = true;
		co_await sub(wdPress());
		Audio::Play("event:/new_content/game/10_farewell/ppt_its_easy");
		wd.title[0] = wdTitle(960.f, 930.f, dialogClean("WAVEDASH_PAGE3_EASY"), 2.f);
		co_await waitSeconds(1.f); break; }
	case 4: // WaveDashPage04
		co_await waitSeconds(0.5f);
		co_await sub(wdTypeList("WAVEDASH_PAGE4_LIST", 1920.f, 0x000000B3u));
		break;
	case 5: co_await waitSeconds(0.5f); break; // WaveDashPage05
	case 6: // WaveDashPage06
		co_await waitSeconds(1.f); Audio::Play("event:/new_content/game/10_farewell/ppt_happy_wavedashing");
		wd.title[0] = wdTitle(960.f, 150.f, dialogClean("WAVEDASH_PAGE6_TITLE"), 2.f); co_await waitSeconds(1.5f); break;
	}
}
static Coro wdDisplayRoutine(WdDisplay &d) { // WaveDashPage05.Display.Routine
	int step = 0;
	for (;;) {
		int fi = d.pb.frameIndex();
		if (step % 2 == 0) wdPbUpdate(d.pb);
		if (fi != d.pb.frameIndex() && d.pb.frameIndex() == d.pb.frameCount() - 1) {
			while (d.time < 3.f) co_await waitFrame();
			co_await waitSeconds(0.1f);
			while (d.xEase < 1.f) { d.xEase = approach(d.xEase, 1.f, DT * 4.f); co_await waitFrame(); }
			d.xEase = 1.f; co_await waitSeconds(0.5f); d.xEase = 0.f; d.time = 0.f;
		}
		step++; co_await waitFrame();
	}
}
static void wdPageUpdate(int p) {
	if (p == 0 || p == 6 || p == 1 || p == 3) { for (auto &t : wd.title) if (t) t->update(); }
	if (p == 4) { wd.p4time += DT * 4.f; wdPbUpdate(wd.pb4); }
	if (p == 5) { for (WdDisplay &d : wd.disp) { d.time += DT; if (d.coOn) d.co.update(); } }
}
static void wdPageRender(int p) {
	const GuiTex none; (void)none;
	switch (p) {
	case 0: { // desktop
		auto icon = [&](float x, float y, const char *img, const char *key) {
			bool hov = wd.p0cx > x - 64 && wd.p0cy > y - 64 && wd.p0cx < x + 64 && wd.p0cy < y + 80;
			if (wd.p0sel && hov) wdRect(x - 80, y - 80, 160, 200, 0xFFFFFF40u);
			if (hov) { const float t = 4.f; float X = x - 80, Y = y - 80, W = 160, H = 200; wdRect(X, Y, W, t, 0xFFFFFFFFu); wdRect(X + W - t, Y, t, H, 0xFFFFFFFFu); wdRect(X, Y, t, H, 0xFFFFFFFFu); wdRect(X, Y + H - t, W, t, 0xFFFFFFFFu);
				if (!wd.p0sel) { for (float o = 4.f; o < W; o += t * 2.f) { wdRect(X + o, Y, t, t, WD_PAGECOL[0]); wdRect(X + W - o, Y + H - t, t, t, WD_PAGECOL[0]); } for (float o = 4.f; o < H; o += t * 2.f) { wdRect(X, Y + o, t, t, WD_PAGECOL[0]); wdRect(X + W - t, Y + H - o, t, t, WD_PAGECOL[0]); } } }
			GuiTex g = wdTex(img); if (g.sub >= 0) guiDraw(g, x, y, 0.5f, 0.5f, 1.f, 1.f);
			activeDraw(dialogClean(key).c_str(), x, y + 80.f, 0.5f, 0.f, 0.6f, (wd.p0sel && hov) ? 0x000000FFu : 0xFFFFFFFFu);
		};
		icon(160.f, 120.f, "desktop/mymountain_icon", "WAVEDASH_DESKTOP_MYPC"); icon(160.f, 320.f, "desktop/recyclebin_icon", "WAVEDASH_DESKTOP_RECYCLEBIN"); icon(600.f, 500.f, "desktop/wavedashing_icon", "WAVEDASH_DESKTOP_POWERPOINT");
		wdRect(0, 1080.f - 80.f, 1920.f, 80.f, 0xD9D3B1FFu); wdRect(0, 1080.f - 80.f, 1920.f, 4.f, 0xFFFFFF80u);
		{ GuiTex b = wdTex("desktop/startberry"); float num = 64.f; float sc = b.sub >= 0 ? num / (subs[b.sub].h / HS) * 0.7f : 0.f; (void)sc;
		  std::string txt = dialogClean("WAVEDASH_DESKTOP_STARTBUTTON"); float tw, th; activeMeasure(txt.c_str(), tw, th); float bw = b.sub >= 0 ? subs[b.sub].w / HS : 0.f, bh = b.sub >= 0 ? subs[b.sub].h / HS : 1.f; float s2 = num / bh * 0.7f;
		  float width = bw * s2 + tw * 0.6f + 32.f, x0 = 8.f, y0 = 1080.f - 80.f + 8.f; wdRect(x0, y0, width, num, 0xFFFFFF80u);
		  if (b.sub >= 0) guiDraw(b, x0 + 8.f, y0 + num / 2.f, 0.f, 0.5f, 1.f, s2);
		  activeDraw(txt.c_str(), x0 + bw * s2 + 16.f, y0 + num / 2.f, 0.f, 0.5f, 0.6f, 0x000000CCu); }
		activeDraw(wd.clockText.c_str(), 1920.f - 24.f, 1080.f - 40.f, 1.f, 0.5f, 0.6f, 0x000000CCu);
		{ GuiTex c = wdTex("desktop/cursor"); if (c.sub >= 0) guiDraw(c, wd.p0cx, wd.p0cy, 0.5f, 0.5f, 1.f, 1.f); }
		break; }
	case 1:
		if (wd.title[0]) wd.title[0]->render();
		if (wd.subtitleEase > 0.f) { float num = 1.f + easeBigBackIn(1.f - wd.subtitleEase) * 2.f, num2 = 0.25f + easeBigBackIn(wd.subtitleEase) * 0.75f;
			std::string s = dialogClean("WAVEDASH_PAGE1_SUBTITLE"); float w, h; activeMeasure(s.c_str(), w, h);
			float gx = 960.f - w * num * 0.5f, gy = 620.f - h * num2 * 0.5f; (void)gx; (void)gy;
			activeDraw(s.c_str(), 960.f, 620.f, 0.5f, 0.5f, num2 < num ? num : num2, 0x000000CCu); }
		break;
	case 2:
		for (const WdTitleText &t : wd.p2title) if (t.ease > 0.f) { float sc = (1.f + (1.f - easeCubeOut(t.ease))) * 1.5f; activeDraw(t.text.c_str(), t.x + t.width / 2.f, t.y + fontLine * 0.5f * 1.5f, 0.5f, 0.5f, sc, 0xFFFFFFFFu, 2.f, 0x000000FFu); }
		if (!wd.list.chars.empty()) wdListDraw(wd.list, 160.f, 260.f, 0.f, 0.f, 1.f, false, wd.listIndex);
		if (wd.impossibleEase > 0.f) {
			GuiTex g = wdTex("Guy Clip Art"); if (g.sub >= 0) { float w = subs[g.sub].w / HS; guiDraw(g, 1920.f - w * 0.75f, 1080.f - 640.f * wd.impossibleEase, 0.f, 0.f, 1.f, 0.75f); }
			wdTextRot(dialogClean("WAVEDASH_PAGE2_IMPOSSIBLE").c_str(), 1920.f - 500.f, 1080.f - 600.f, -0.5f + easeCubeIn(1.f - wd.impossibleEase) * 8.f, 2.f + (1.f - wd.impossibleEase) * 0.5f, wdMulA(0x000000FFu, wd.impossibleEase)); // Matrix.CreateRotationZ * CreateTranslation(W - 500, H - 600), ActiveFont.Draw(.., justify (0.5, 0.5), scale, Black * ease)
		}
		break;
	case 3:
		activeDraw(wd.p3shown.c_str(), 128.f, 100.f, 0.f, 0.f, 1.5f, 0xFFFFFFFFu, 2.f, 0x000000FFu);
		if (wd.clipEase > 0.f) { GuiTex g = wdTex("moveset"); float sc = (1.f + (1.f - wd.clipEase) * 3.f) * 0.8f; if (g.sub >= 0) guiDraw(g, 960.f, 540.f - 90.f, 0.5f, 0.5f, wd.clipEase, sc, (1.f - wd.clipEase) * 8.f); }
		if (wd.p3infoOn) wdListDraw(wd.p3info, 960.f, 1080.f - 350.f, 0.5f, 0.f, 1.f, false, -1);
		if (wd.title[0]) wd.title[0]->render();
		break;
	case 4:
		wdHeading("WAVEDASH_PAGE4_TITLE");
		wdPbRender(wd.pb4, 960.f, 440.f, [&]() { char n[40]; snprintf(n, sizeof n, "wd/playback/platforms%02d", (int)fmodf(wd.p4time, 3.f)); GuiTex g; g.load(n, 0, 0); if (g.sub >= 0) guiDraw(g, 960.f, 440.f, 0.5f, 0.5f, 1.f, 1.f); });
		if (!wd.list.chars.empty()) wdListDraw(wd.list, 160.f, 1080.f - 400.f, 0.f, 0.f, 1.f, false, wd.listIndex);
		break;
	case 5:
		wdHeading("WAVEDASH_PAGE5_TITLE");
		for (WdDisplay &d : wd.disp) {
			wdPbRender(d.pb, d.x, d.y, [&]() { drawThickLine((d.x - 256.f) * HS, (d.y + 80.f) * HS, (d.x + 256.f) * HS, (d.y + 80.f) * HS, 4.f * HS, 0x000000FFu); }); // Draw.Line(-64, 20, 64, 20, Black) under the 4x matrix
			wdListDraw(d.info, d.x, d.y + 200.f, 0.5f, 0.f, 0.8f, true, -1);
			if (d.xEase > 0.f) { float a0 = (1.f - d.xEase) * 0.1f + (float)M_PI / 4.f, num = 0.5f + (1.f - d.xEase) * 0.5f, th = 64.f * num, len = 300.f * num;
				for (int ax = 0; ax < 2; ax++) { float a = a0 + (float)ax * (float)M_PI / 2.f, dx = cosf(a), dy = sinf(a); // val, val2 = val.Perpendicular(): Draw.Line(P - v * len, P + v * len, Red, thickness)
					if (ax) { float t = dx; dx = -dy; dy = t; a = a; } // Vector2.Perpendicular() = (-Y, X) in Monocle
					drawThickLine((d.x - dx * len) * HS, (d.y - dy * len) * HS, (d.x + dx * len) * HS, (d.y + dy * len) * HS, th * HS, 0xFF0000FFu); } }
		}
		break;
	case 6: {
		GuiTex g = wdTex("Bird Clip Art"); if (g.sub >= 0) guiDraw(g, 960.f, 540.f, 0.5f, 0.5f, 1.f, 1.5f);
		if (wd.title[0]) wd.title[0]->render();
		break; }
	}
}
static void wdRenderPageInto(int rt, int p) {
	plat_rt_base(-1); plat_rt_set(rt); plat_rt_clear(WD_PAGECOL[p]); wdCurRt = rt;
	wdPageRender(p);
	plat_rt_set(-1);
}
// compose prev / curr into the screen target (WaveDashPresentation.BeforeRender)
static void wdBeforeRender() {
	if (wd.rtScreen == -2) { wd.rtPrev = plat_rt_create(400, 225); wd.rtCurr = plat_rt_create(400, 225); wd.rtScreen = plat_rt_create(400, 225); for (int r : {wd.rtPrev, wd.rtCurr, wd.rtScreen}) plat_rt_unit(r); } // page units (HS) are texels
	if (wd.rtScreen < 0 || wd.rtPrev < 0 || wd.rtCurr < 0) return;
	int cur = wd.pageIndex < 7 ? wd.pageIndex : -1, prev = wd.pageIndex > 0 ? wd.pageIndex - 1 : -1;
	if (wd.pageTurning && prev >= 0) wdRenderPageInto(wd.rtPrev, prev);
	if (cur >= 0) wdRenderPageInto(wd.rtCurr, cur);
	plat_rt_base(-1); plat_rt_set(wd.rtScreen); plat_rt_clear(0x000000FFu);
	if (wd.pageTurning && cur >= 0) {
		int tr = WD_TRANS[cur]; float e = wd.pageEase;
		if (tr == WD_SCALEIN) {
			plat_rt_blit(wd.rtPrev, RT_BLIT_OVER, 0, 0, 400, 225);
			float cx = wd.scaleInX * HS, cy = wd.scaleInY * HS;
			plat_rt_blit(wd.rtCurr, RT_BLIT_OVER, cx - cx * e, cy - cy * e, 400.f * e, 225.f * e); // Draw(curr, ScaleInPoint, bounds, White, 0, origin ScaleInPoint, Vector2.One * ease)
		} else if (tr == WD_SPIRAL) { // Draw(curr, TargetCenter, bounds, White, (1 - ease) * 12, origin TargetCenter, Vector2.One * ease)
			plat_rt_blit(wd.rtPrev, RT_BLIT_OVER, 0, 0, 400, 225);
			float rot = (1.f - e) * 12.f, c = cosf(rot), sn = sinf(rot); const float tx[4] = {0.f, 400.f, 400.f, 0.f}, ty[4] = {0.f, 0.f, 225.f, 225.f}; float X[4], Y[4];
			for (int k = 0; k < 4; k++) { float px = tx[k] / HS - 960.f, py = ty[k] / HS - 540.f; px *= e; py *= e; X[k] = (960.f + px * c - py * sn) * HS; Y[k] = (540.f + px * sn + py * c) * HS; } // XNA: origin at the texture position, scaled, then rotated about it
			PVtx q[6]; const int ix[6] = {0, 1, 2, 0, 2, 3}; for (int k = 0; k < 6; k++) { int i = ix[k]; q[k] = {X[i], Y[i], tx[i], ty[i], 1.f, 1.f, 1.f, 1.f}; }
			drawCalls++; plat_rt_tris(wd.rtCurr, q, 6);
		} else if (tr == WD_FADEIN) { plat_rt_blit(wd.rtPrev, RT_BLIT_OVER, 0, 0, 400, 225); plat_rt_blit(wd.rtCurr, RT_BLIT_OVER, 0, 0, 400, 225, e); }
		else if (tr == WD_ROTATE3D) { // RenderQuad(texture, ease, rotation): World = T(0, 0, A) * RotY(rot) * T(0, 0, -dist) * Perspective(pi/4, A, 1, 10); the quad (+-A, +-1, 0), uv (0..1)
			const float A = 1920.f / 1080.f, th = tanf((float)M_PI / 8.f), dist = 4.15f + calcYoYo(e) * 1.7f, rot0 = -(float)M_PI / 2.f * e; const int N = 64;
			struct Face { int rt; float rot, depth; } faces[2] = {{wd.rtPrev, rot0, 0.f}, {wd.rtCurr, (float)M_PI / 2.f + rot0, 0.f}};
			for (Face &fc : faces) { float zc = (-0.f * sinf(fc.rot) + A * cosf(fc.rot)) - dist; fc.depth = -zc; } // the quad centre's distance (the original depth-tests: the far one first here)
			if (faces[0].depth < faces[1].depth) std::swap(faces[0], faces[1]);
			auto proj = [&](float rot, float x, float y, float &sx, float &sy) { float xr = x * cosf(rot) + A * sinf(rot), zr = -x * sinf(rot) + A * cosf(rot) - dist, w = -zr; sx = (xr / (th * A) / w + 1.f) * 0.5f * 400.f; sy = (1.f - (y / th) / w) * 0.5f * 225.f; };
			for (const Face &fc : faces) {
				std::vector<PVtx> v; v.reserve((size_t)N * 6);
				for (int k = 0; k < N; k++) {
					float xa = -A + 2.f * A * (float)k / (float)N, xb = -A + 2.f * A * (float)(k + 1) / (float)N, ua = 400.f * (float)k / (float)N, ub = 400.f * (float)(k + 1) / (float)N;
					float ax, ay, bx, by, cx2, cy2, dx2, dy2; proj(fc.rot, xa, 1.f, ax, ay); proj(fc.rot, xb, 1.f, bx, by); proj(fc.rot, xb, -1.f, cx2, cy2); proj(fc.rot, xa, -1.f, dx2, dy2);
					v.push_back({ax, ay, ua, 0.f, 1.f, 1.f, 1.f, 1.f}); v.push_back({bx, by, ub, 0.f, 1.f, 1.f, 1.f, 1.f}); v.push_back({cx2, cy2, ub, 225.f, 1.f, 1.f, 1.f, 1.f});
					v.push_back({ax, ay, ua, 0.f, 1.f, 1.f, 1.f, 1.f}); v.push_back({cx2, cy2, ub, 225.f, 1.f, 1.f, 1.f, 1.f}); v.push_back({dx2, dy2, ua, 225.f, 1.f, 1.f, 1.f, 1.f});
				}
				drawCalls++; plat_rt_tris(fc.rt, v.data(), (int)v.size());
			}
		} else if (tr == WD_BLOCKY) {
			plat_rt_blit(wd.rtPrev, RT_BLIT_OVER, 0, 0, 400, 225);
			uint32_t seed = 1u; const int cell = 1920 / 60;
			plat_rt_draw_sub_begin();
			for (int i = 0; i < 1920; i += cell) for (int j = 0; j < 1080; j += cell) {
				seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; float rv = (float)(seed % 1000u) / 1000.f;
				if (rv <= e) { int x0 = (int)floorf((float)i * HS), y0 = (int)floorf((float)j * HS), x1 = (int)floorf((float)(i + cell) * HS), y1 = (int)floorf((float)(j + cell) * HS); if (x1 > x0 && y1 > y0) plat_rt_draw_sub(wd.rtCurr, x0, y0, x1 - x0, y1 - y0, (float)x0, (float)y0); }
			}
			plat_rt_draw_sub_end();
		}
	} else if (cur >= 0) plat_rt_blit(wd.rtCurr, RT_BLIT_OVER, 0, 0, 400, 225);
	plat_rt_set(-1);
}
static GuiTex wdPrompt; static bool wdPromptLoaded = false;
void wdHud() { // WaveDashPresentation.Render (HUD)
	if (!wd.active || !wd.loaded) return;
	wdBeforeRender();
	if (wd.rtScreen < 0) return;
	plat_ui(true);
	float num = 1920.f * easeCubeOut(calcClampedMap(wd.ease, 0.f, 0.5f)), num2 = 1080.f * easeCubeInOut(calcClampedMap(wd.ease, 0.5f, 1.f, 0.2f));
	float x = floorf((1920.f - num) / 2.f) * HS, y = floorf((1080.f - num2) / 2.f) * HS;
	if (num > 0.f && num2 > 0.f) plat_rt_blit(wd.rtScreen, RT_BLIT_OVER, x, y, floorf(num) * HS, floorf(num2) * HS);
	bool showInput = wd.waitingForPageTurn || wd.waitingInput;
	if (showInput && wd.waitInputT > 0.2f) { if (!wdPromptLoaded) { wdPromptLoaded = true; wdPrompt.load("gui/textboxbutton", 0, 0); } if (wdPrompt.sub >= 0) guiDraw(wdPrompt, 1856.f, (float)(1016 + (fmodf(wd.time, 1.f) < 0.25f ? 6 : 0)), 0.5f, 0.5f, 1.f, 1.f, 0.f, 0x000000FFu); }
	plat_ui(false);
}
static Coro wdTurnPage(float duration) {
	int cur = wd.pageIndex < 7 ? wd.pageIndex : 0; int tr = WD_TRANS[cur];
	if (tr == WD_ROTATE3D) Audio::Play("event:/new_content/game/10_farewell/ppt_cube_transition");
	else if (tr == WD_BLOCKY) Audio::Play("event:/new_content/game/10_farewell/ppt_dissolve_transition");
	else if (tr == WD_SPIRAL) Audio::Play("event:/new_content/game/10_farewell/ppt_spinning_transition");
	while (wd.pageEase < 1.f) { wd.pageEase += DT / duration; co_await waitFrame(); }
	wd.pageTurning = false;
}
static Coro wdRoutine() { // WaveDashPresentation.Routine
	if (!wd.dispInit) { wd.dispInit = true; }
	wdPbInit(wd.pb4, "wavedashppt", -126.f, 0.f, 1.f, 1.f, 1.f, -1.f);
	{ const float xs[2] = {1920.f * 0.28f, 1920.f * 0.72f}; const char *keys[2] = {"WAVEDASH_PAGE5_INFO1", "WAVEDASH_PAGE5_INFO2"}; const char *tut[2] = {"too_close", "too_far"}; const float off[2][2] = {{-50.f, 20.f}, {-50.f, -35.f}};
	  for (int k = 0; k < 2; k++) { WdDisplay &d = wd.disp[k]; d.x = xs[k]; d.y = 1080.f - 600.f; d.info = assistLayout(wdDialogRaw(keys[k]), 896.f, 0x00000099u); wdPbInit(d.pb, tut[k], off[k][0], off[k][1], 1.f, 1.f, 1.f, 1.f); d.coOn = true; d.co.start(wdDisplayRoutine(d)); } }
	wd.loaded = true;
	while (wd.ease < 1.f) { wd.ease = approach(wd.ease, 1.f, DT * 2.f); co_await waitFrame(); }
	while (wd.pageIndex < 7) {
		wd.pageUpdating = true;
		co_await sub(wdPageRoutine(wd.pageIndex));
		if (wd.pageIndex != 0) { // !AutoProgress: pages 1-6 wait for the button (page 0 is AutoProgress)
			wd.waitingForPageTurn = true; while (!wd.confirm) co_await waitFrame(); wd.waitingForPageTurn = false; Audio::Play("event:/new_content/game/10_farewell/ppt_mouseclick");
		}
		wd.pageUpdating = false; wd.pageIndex++;
		if (wd.pageIndex < 7) {
			int tr = WD_TRANS[wd.pageIndex]; float num = tr == WD_ROTATE3D ? 1.5f : tr == WD_BLOCKY ? 1.f : 0.5f;
			wd.pageTurning = true; wd.pageEase = 0.f; wd.turnCo.start(wdTurnPage(num));
			co_await waitSeconds(num * 0.8f);
		}
	}
	if (wd.usingSfx) { Audio::SetParameter(wd.usingSfx, "end", 1.f); }
	Audio::Play("event:/new_content/game/10_farewell/cafe_computer_off");
	while (wd.ease > 0.f) { wd.ease = approach(wd.ease, 0.f, DT * 2.f); co_await waitFrame(); }
	wd.viewing = false;
}
static void wdFree() {
	if (wd.rtPrev >= 0) plat_rt_free(wd.rtPrev); if (wd.rtCurr >= 0) plat_rt_free(wd.rtCurr); if (wd.rtScreen >= 0 && wd.rtScreen != wd.rtPrev) plat_rt_free(wd.rtScreen);
	if (wd.rtRing >= 0) plat_rt_free(wd.rtRing); wd.rtRing = -2; if (wd.rtTrail >= 0) plat_rt_free(wd.rtTrail); wd.rtTrail = -2;
	wd.rtPrev = wd.rtCurr = wd.rtScreen = -2;
}
void wdClear() { wdFree(); wd = WdState(); }
// one level frame of the presentation (the level is held while it runs: the player is in the dummy state under the cutscene)
void wdTick(const Input &live) {
	if (!wd.active) return;
	bool now = live.jump || live.jump2; wd.confirm = tas.active ? false : (now && !wd.prevConfirmKey); wd.prevConfirmKey = now; wd.time += DT;
	bool showInput = wd.waitingForPageTurn || wd.waitingInput; wd.waitInputT = showInput ? wd.waitInputT + DT : 0.f;
	if (wd.viewing) {
		wd.co.update(); if (wd.turnCo.active) wd.turnCo.update();
		if (wd.loaded && wd.pageUpdating && wd.pageIndex < 7) wdPageUpdate(wd.pageIndex);
	}
}
static bool wdBlocking() { return wd.active && wd.viewing; }

// WaveDashTutorialMachine.OnInteract / InteractRoutine / SkipInteraction
static void wdEndPresentation() { wd.active = false; wd.viewing = false; Audio::SetAltMusic(nullptr); wdFree(); }
static Coro wdInteractRoutine() {
	Player &p = player; const Ent &m = ents[(size_t)wd.machine];
	p.setState(StDummy);
	co_await sub(csCamTo((float)m.d.x - 160.f, (float)m.d.y - 30.f - 90.f, 0.25f, easeCubeOut)); // CutsceneEntity.CameraTo(Position - (0, 30) - (160, 90), 0.25, CubeOut)
	co_await sub(csZoomTo(160.f, 90.f, 10.f, 1.f));
	wd.usingSfx = Audio::Play("event:/state/cafe_computer_active", (float)p.x, (float)p.y);
	Audio::Play("event:/new_content/game/10_farewell/cafe_computer_on", (float)p.x, (float)p.y);
	Audio::Play("event:/new_content/game/10_farewell/cafe_computer_startupsfx", (float)p.x, (float)p.y);
	wd.active = true; wd.viewing = true; wd.ease = 0.f; wd.pageIndex = 0; wd.loaded = false; wd.co.start(wdRoutine()); // new WaveDashPresentation(usingSfx)
	while (wd.viewing) co_await waitFrame();
	co_await sub(csZoomTo(160.f, 90.f, wd.startZoom, 1.f));
	p.setState(StNormal);
	wdEndPresentation(); wd.inCutscene = false;
}
static void wdSkip(bool skipped) { // SkipInteraction (the normal end only releases the loop)
	if (!skipped) return;
	Audio::SetAltMusic(nullptr); wd.inCutscene = false; csZoomSnap(160.f, 90.f, wd.startZoom);
	if (wd.usingSfx) { Audio::SetParameter(wd.usingSfx, "end", 1.f); wd.usingSfx = nullptr; }
	wdEndPresentation(); if (!player.dead) player.setState(StNormal);
}
void wdStart(int machineEnt) { // OnInteract
	if (wd.inCutscene) return;
	if (wd.usingSfx) { Audio::SetParameter(wd.usingSfx, "end", 1.f); Audio::Stop(wd.usingSfx); wd.usingSfx = nullptr; }
	wd = WdState();
	wd.inCutscene = true; wd.machine = machineEnt; wd.startZoom = lvZoomTarget;
	csStart("WaveDash", wdInteractRoutine(), wdSkip); // Level.StartCutscene(SkipInteraction, fadeInOnSkip: true, endingChapterAfterCutscene: false, resetZoomOnSkip: false)
}
bool wdInCutscene() { return wd.inCutscene; }
