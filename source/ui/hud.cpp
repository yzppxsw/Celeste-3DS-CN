// In-level HUD: chapter death counter (skull-icon + x N), chapter timer (H:MM:SS.fff), heart/cassette
// totals cluster and the Summit height meter (HeightDisplay / CS07_Ascend M4).
// Presentation only — reads the existing Profile/Session getters, never mutates simulation state.
// Included after cutscenes/runtime.cpp (game.cpp): drawText/drawTextShadow/drawTextC/textWidth/rect/findSub/drawCalls/subs/
// texSub/T_BERRY/plat_draw/plat_alpha/sess/prof/areaSave/ascendCs/ascendKey/pauseMenu are declared in
// game.cpp, profile.cpp, ui/pause.cpp or ui.cpp (which already ships the TotalStrawberriesDisplay
// berry counter: hudUpdate/hudRender). The hook is the hudDraw() call added next to hudRender().
// TAS runs never render this (game_render skips the HUD block while tas.active), so the
// frame-exact verification logs are unaffected.
#include "game_internal.h"

// ------------------------------------------------------------------ shared HUD bits
void hudFmtTime(uint64_t ticks, char *out, size_t n) { // always H:MM:SS.fff (Session.Time 100ns ticks)
	uint64_t ms = ticks / 10000, s = ms / 1000; ms %= 1000;
	uint64_t h = s / 3600; s %= 3600;
	uint64_t m = s / 60; s %= 60;
	snprintf(out, n, "%02llu:%02llu:%02llu.%03llu", (unsigned long long)h, (unsigned long long)m, (unsigned long long)s, (unsigned long long)ms);
}
void hudTotal(int *hearts, int *cass) { // SaveData.TotalHeartGems / TotalCassettes
	*hearts = 0; *cass = 0;
	for (int i = 0; i < PROF_AREAS; i++) {
		*hearts += (int)prof.area[i].heart;
		*cass += (int)prof.area[i].cassette;
	}
}
int hudSkullSide() { // DeathsCounter icon follows the area mode; areaSave()'s modulo applies like the profile
	int i = mapIndex % PROF_AREAS;
	return (i >= 15 && i <= 21) || i == 25 ? 2 : (i >= 10 && i <= 14) || i == 24 ? 1 : 0;
}

// ------------------------------------------------------------------ death counter (DeathsCounter)
static int hudDPrev = -1; static float hudDFlash = 0; // flash 0.5s when the amount changes
static void hudDrawDeaths(float yTop) {
	int deaths = (int)areaSave().deaths; // AreaModeStats.Deaths: chapter cumulative (prefills at chapter start; sessionDied() ticks it)
	if (hudDPrev < 0) hudDPrev = deaths;
	if (deaths != hudDPrev) { hudDFlash = 0.5f; hudDPrev = deaths; }
	float s = 0.2f, xEnd = VIEW_W - 5;
	char buf[16]; snprintf(buf, sizeof buf, "%d", deaths);
	float wd = textWidth(buf, s), wx = textWidth("x", s);
	const Sub *berry = texSub[T_BERRY] >= 0 ? &subs[texSub[T_BERRY]] : nullptr;
	float iconW = berry ? berry->w * 0.5f : 10, iconH = berry ? berry->h * 0.5f : 8; // the gameplay atlas has no skull sprite: the strawberry silhouette stands in
	float xdx = xEnd - wd, xx = xdx - wx - 1, icx = xx - 2 - iconW, icy = yTop + 11;
	// flash color toggles every 0.05s (Scene.BetweenRawInterval) -> every 3 frames
	uint32_t col = (hudDFlash > 0 && (frameCounter / 3) % 2 == 0) ? 0xFF5E76FF : 0xFFFFFFFFu;
	drawTextShadow("x", xx + 1, yTop + 1, s, col);
	float wy = 0; // amount wiggler bounce on change
	if (hudDFlash > 0) {
		hudDFlash -= RAW_DT;
		float t = 1 - fmaxf(hudDFlash, 0.f) / 0.5f;
		wy = -sinf(t * 6.2832f) * 4.f * (1 - t);
	}
	drawTextShadow(buf, xdx + 1, yTop + 1 + wy, s, col);
	if (berry) {
		drawCalls++;
		// silhouette tint: skullBlue / skullRed / skullGold per side (tint == flat color in plat_draw)
		uint32_t tint = (hudSkullSide() == 0 ? 0x94C0E0FFu : hudSkullSide() == 1 ? 0xFF6A7BFFu : 0xFFD040FFu);
		plat_draw(berry->page, berry->x, berry->y, berry->w, berry->h, icx + iconW / 2, icy, iconW / 2, iconH / 2, 1, 1, tint);
	}
}

// ------------------------------------------------------------------ chapter timer
static void hudDrawTimer(float y) { // Session.Time keeps ticking only while the level updates (sessionTick is paused with pause)
	char tm[40]; hudFmtTime(sess.time, tm, sizeof tm);
	float s = 0.18f, w = textWidth(tm, s) + 5;
	rect(VIEW_W - 5 - w, y - 3, w, 11, 0x000000A0);
	drawTextShadow(tm, VIEW_W - 5 - w + 2, y, s, 0xFFFFFFFFu);
}

// ------------------------------------------------------------------ heart gem + cassette totals cluster
void hudDrawCas(float x, float cy) { // no cassette in the gameplay atlas: small drawn shapes
	rect(x, cy - 5, 13, 9, 0x15101EFF);
	rect(x + 1.5f, cy - 3.5f, 10, 4, 0x8A4A4AFF);
	rect(x + 2.5f, cy - 2.5f, 8, 2, 0x2A2640FF);
	rect(x + 4.0f, cy - 2.0f, 1.5f, 1.5f, 0xE0E0F0FF);
	rect(x + 7.5f, cy - 2.0f, 1.5f, 1.5f, 0xE0E0F0FF);
}
static int hudHeartSub = -2; // cached findSub result: findSub() scans ~2490 subs, never per frame
void hudDrawHeart(float x, float cy, bool owned) { // closest sprite: the reflectionHeart gem
	if (hudHeartSub == -2) hudHeartSub = findSub("objects/reflectionHeart/gem");
	int sg = hudHeartSub;
	if (sg >= 0) {
		const Sub &u = subs[sg];
		if (!owned) plat_alpha = 0.30f;
		drawCalls++;
		plat_draw(u.page, u.x, u.y, u.w, u.h, x + 6, cy, 6, 5, 1, 1, 0);
		plat_alpha = 1.0f;
	} else rect(x, cy - 5, 10, 10, owned ? 0xFF3060FF : 0x333344FF);
}
static void hudDrawStatsRow(float y, float cy) {
	int hearts = 0, cass = 0; hudTotal(&hearts, &cass);
	bool chHeart = sess.heart || areaSave().heart != 0;
	char buf[16]; float s = 0.2f, xEnd = VIEW_W - 5;
	int n = snprintf(buf, sizeof buf, "x %d", hearts);
	float wTxt = textWidth(buf, s), xr0 = xEnd - wTxt;
	drawTextShadow(buf, xr0 + 1, y + 1, s, chHeart ? 0xFF3060FF : 0xFFFFFFFFu); // count lights up when this chapter's heart is owned
	hudDrawHeart(xr0 - 15, cy, chHeart);
	if (cass > 0) {
		snprintf(buf, sizeof buf, "x %d", cass);
		wTxt = textWidth(buf, s);
		float xr1 = xr0 - 28 - wTxt;
		drawTextShadow(buf, xr1 + 1, y + 1, s, 0xFFFFFFFFu);
		hudDrawCas(xr1 - 15, cy);
	}
}

// ------------------------------------------------------------------ Summit height meter (HeightDisplay)
// "CH7_HEIGHT_n" dialogs ("{X} M"); the ported ascend coroutine already does the camera rise,
// so this is the count-up / pulse / ease-out presentation only (Key per CS07_Ascend.OnEnd).
HmState hm;
std::map<std::string, std::string> hmDialog; bool hmDialogTried = false;
static std::string hmHeightText(const std::string &key) { // "=KEY" lookup in dialog.txt (dialogLoad field layout: p|t|trigger|text)
	if (!hmDialogTried) {
		hmDialogTried = true;
		size_t n; uint8_t *d = plat_load(dialogPath(), &n);
		std::string cur;
		if (d) {
			std::string s((const char *)d, n); free(d);
			size_t p = 0;
			while (p < s.size()) {
				size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
				std::string l = s.substr(p, e - p); p = e + 1;
				while (!l.empty() && l.back() == '\r') l.pop_back();
				if (!l.empty() && l[0] == '=') { cur = l.substr(1); }
				else if (!cur.empty()) {
					size_t b1 = l.find('|'), b2 = b1 == std::string::npos ? b1 : l.find('|', b1 + 1), b3 = b2 == std::string::npos ? b2 : l.find('|', b2 + 1);
					if (b3 != std::string::npos) { // body field of a "|t||text" line
						std::string &dst = hmDialog[cur];
						dst = dst.empty() ? l.substr(b3 + 1) : dst + "\n" + l.substr(b3 + 1);
					}
				}
			}
		}
	}
	auto it = hmDialog.find(key);
	return it == hmDialog.end() ? std::string() : it->second;
}
void hudHeightWarm() { hmHeightText("CH7_HEIGHT_START"); } // reads and splits the dialog file once
static void hudHeightStart(int idx) { // CS07_Ascend.OnEnd: Level.Add(new HeightDisplay(index)) (skipped when dark, which the port cannot see)
	std::string text = hmHeightText(idx < 0 ? "CH7_HEIGHT_START" : "CH7_HEIGHT_" + std::to_string(idx));
	for (char &c : text) c = (char)toupper((int)(unsigned char)c);
	if (text.empty()) return;
	hm = HmState(); hm.on = true; hm.idx = idx;
	size_t jx = text.find("{X}");
	if (idx >= 0 && jx != std::string::npos) {
		hm.left = text.substr(0, jx); hm.right = text.substr(jx + 3);
		hm.height = (idx + 1) * 500.f; hm.approach = idx * 500.f;
	}
}
static void hudHeightTick() { // HeightDisplay.Update: approach rates 1000/200/50/10 per second, Routine: pulse 0.25s, hold 1s, ease-away 0.15s
	if (hm.idx >= 0 && hm.approach < hm.height) {
		float gap = hm.height - hm.approach;
		hm.approach += gap > 100 ? 1000 * RAW_DT : gap > 25 ? 200 * RAW_DT : gap > 5 ? 50 * RAW_DT : 10 * RAW_DT;
		if (hm.approach > hm.height) { hm.approach = hm.height; hm.pulse = 1; }
	} else if (hm.idx >= 0) {
		if (hm.pulse > 0) hm.pulse -= RAW_DT * 4;
		else hm.t += RAW_DT;
		if (hm.t >= 1) { hm.ease -= RAW_DT / 0.15f; if (hm.ease <= 0) hm.on = false; }
	}
}
static void hudDrawHeight() {
	if (!hm.on) return;
	hudHeightTick();
	if (!hm.on || pauseMenu.on || hm.right.empty()) return;
	bool first = hm.ease == 0 && hm.t == 0; // ease-in in progress (starts at 0)
	if (first) hm.ease += RAW_DT / 0.15f;
	float pulse = fmaxf(hm.pulse, 0.f);
	float k0 = (1.2f + pulse * 0.2f) * 0.2f; // 1080p scale 1.2 -> the HUD's 0.2 unit
	char num[24]; snprintf(num, sizeof num, "%d", (int)hm.approach);
	float wl = textWidth(hm.left.c_str(), k0), wn = textWidth(num, k0), wr = textWidth(hm.right.c_str(), k0), w = wl + wn + wr;
	float easeK = sinf((float)M_PI / 2 * fminf(hm.ease, 1)); // Ease.SineInOut over the reveal (approximation, no per-axis font scale)
	float k = k0 * easeK;
	float cx = VIEW_W / 2, cy = VIEW_H / 2, pw = w + 11, ph = 15 + 5;
	rect(cx - pw * k / 2, cy - ph * k / 2 - 4, pw * k, ph * k, 0x000000FFu); // black plate
	float ty = cy + easeK * 3 - 8;
	drawText(hm.left.c_str(), cx - pw * k / 2 + 2, ty, k, 0xFFFFFFFFu);
	drawTextC(num, cx - pw * k / 2 + 2 + wl + wn / 2, ty, k, 0xFFFFFFFFu);
	drawText(hm.right.c_str(), cx - pw * k / 2 + 2 + wl + wn + 0.5f, ty, k, 0xFFFFFFFFu);
}

// ------------------------------------------------------------------ master hook
void hudDraw() {
	if (uiMode != UI_PLAY) return;
	// CS07_Ascend end -> start the checkpoint's HeightDisplay (presentation side of the ascend routine:
	// ascendCs toggles inside objects.cpp/ui/pause.cpp; ascendKey is the uppercased cutscene value)
	static int prevAscend = 0;
	if (prevAscend && !ascendCs && !ascendKey.empty()) {
		char c = ascendKey[ascendKey.size() - 1];
		if (c >= '0' && c <= '9') hudHeightStart(c - '0');
	}
	prevAscend = (int)ascendCs;
	if (!hudBottom) { hudDrawDeaths(11); hudDrawTimer(33); hudDrawStatsRow(50, 58); } // the counters live on the bottom screen when there is one
	hudDrawHeight();
}

// ------------------------------------------------------------------ bottom screen: the gameplay counters (320x240 units, the game's own font)
// Contents are the counters the top-screen HUD used to draw (TotalStrawberriesDisplay, SpeedrunTimerDisplay's chapter/file time, the DeathsCounter, the
// heart / cassette totals), plus the retries: Session.DeathsInCurrentLevel (this room), Session.Deaths (this run of the chapter) and AreaModeStats.Deaths
// (the chapter total). Display only: nothing here touches the simulation.
static int btSub(const char *name) { static std::map<std::string, int> c; auto it = c.find(name); if (it != c.end()) return it->second; int s = findSub(name); c[name] = s; return s; }
void btIcon(const char *name, float x, float y, float scale) { // untrimmed Gui frames packed at 1/6: drawn 1:1 with the 1080p layout / 6 * scale
	int sIdx = btSub(name); if (sIdx < 0) return;
	const Sub &u = subs[sIdx]; drawCalls++;
	plat_draw(u.page, u.x, u.y, u.w, u.h, x, y, 0, 0, scale, scale, 0);
}
static void btRetryRow(float y, const char *skull, int n, const std::string &label) {
	btIcon(skull, 14, y - 1, 1.5f);
	char buf[24]; snprintf(buf, sizeof buf, "x %s", journalDeaths(n).c_str());
	drawTextShadow(buf, 40, y, 0.3f, 0xFFFFFFFFu);
	drawTextShadow(label.c_str(), 120, y, 0.26f, 0xB8B8D8FFu);
}
// Background: the overworld's night purple (MountainModel.mountainStates[2]: Calc.HexToColor("281A35")); snow: HiresSnow's particle law (Scale = Map(NextFloat^4, 0.05, 0.8),
// Speed = Scale * Range(2500, 5000), colour = White -> Transparent by 0.8 * the same power, Sin/Rotation random, the cross-axis drift of 100 * sin(Sin)), 50 flakes,
// laid out for the 320x240 screen (speeds / 50, falling) and drawn with the same additive "ovr/snow" sprite.
// The lower display keeps its own night sky and snow, including outside a level.
static void btSky(bool playing) {
	static const uint32_t sky[] = {0x101530FF, 0x151D42FF, 0x1D2855FF, 0x263267FF, 0x353D79FF, 0x514989FF, 0x765396FF, 0xA66599FF, 0xD37E9CFF, 0xFFAB9FFF};
	for (int i = 0; i < 10; i++) rect(0, i * 24, 320, 24, sky[i]);
	if (!playing) {
		// Crescent above the snowy ridge.
		for (int i = -17; i <= 17; i++) {
			int r = (int)sqrtf(306.f - i * i);
			int cut = (int)sqrtf(fmaxf(0, 256.f - (i + 5) * (i + 5)));
			int w = cut > 0 ? std::min(2 * r, r + 8 - cut) : 2 * r;
			if (w > 0) rect(231 - r, 56 + i, w, 1, 0xFFF0CBFF);
		}
		for (int i = 0; i < 37; i++) {
			int x = (i * 71 + 12) % 320, y = (i * i * 17 + 3) % 107;
			if (x > 207 && x < 254 && y > 35 && y < 79) continue;
			rect(x, y, 1, 1, 0xE8F5FFFF);
			if (i % 7 == 0) { rect(x - 2, y, 5, 1, 0xFFE5AFFF); rect(x, y - 3, 1, 7, 0xFFE5AFFF); }
		}
	}
	// Stepped, two-tone peaks. Keep them low around the touch button during gameplay.
	auto peak = [](int x, int y, int step, uint32_t lit, uint32_t shade, uint32_t snow) {
		for (int i = 0; y + i * step < 240; i++) {
			int w = step * (i + 1);
			int h = std::min(step, 240 - y - i * step);
			int ridge = x + i * step / 3;
			rect(x - w, y + i * step, w + ridge - x, h, i < 5 ? snow : lit);
			rect(ridge, y + i * step, w - ridge + x, h, i < 3 ? lit : shade);
		}
	};
	int y = playing ? 178 : 114;
	peak(42, y + 10, 5, 0x796BADFF, 0x424278FF, 0xDDBBDEFF);
	peak(268, y + 2, 5, 0x8278B8FF, 0x4A427DFF, 0xFFCFDEFF);
	if (!playing) peak(143, 79, 4, 0x666BB0FF, 0x393D78FF, 0xE1E9FFFF);
	peak(84, y + 39, 5, 0x373D70FF, 0x232948FF, 0x929BD4FF);
	peak(213, y + 50, 5, 0x353763FF, 0x212443FF, 0x818AC2FF);
	for (int x : {0, 320}) for (int i = 0; i < 13; i++) rect(x - 7 * i, 188 + 4 * i, 14 * i, 4, 0x111A36FFu);
}
struct BtFlake { float x = 0, y = 0, scale = 0.1f, speed = 10, sin = 0, rot = 0, alpha = 1; };
static BtFlake btFlakes[50]; static bool btFlakesInit = false; static uint32_t btSeed = 20211022u; static int btSnowSub = -2;
static float btRand() { btSeed = btSeed * 1664525u + 1013904223u; return (float)(btSeed >> 8) / 16777216.f; } // display-only random: the simulation never reads it
static void btFlakeReset(BtFlake &f, bool anywhere) {
	float num = btRand(); num = num * num * num * num;
	f.scale = 0.05f + num * (0.8f - 0.05f);
	f.speed = f.scale * (2500.f + btRand() * 2500.f) / 50.f;
	f.x = btRand() * 320.f; f.y = anywhere ? btRand() * 240.f : -14.f;
	f.sin = btRand() * 6.2831853f; f.rot = btRand() * 6.2831853f; f.alpha = 1.f - num * 0.8f;
}
ScreenWipe *deathWipe = nullptr; // the screen wipe of a death: AreaData.DoScreenWipe(false) at End(), the wipe-in after Level.Reload (display only: the sim counts its own 32 frames)
void deathWipeStart(bool wipeIn) { wipeColor = 0x000000FF; delete deathWipe; deathWipe = makeAreaWipe(mapAreaNumber(mapIndex), wipeIn, nullptr); }
void entryWipeStart() { // Level.LoadLevel: SpotlightWipe.FocusPoint = Session.RespawnPoint - Camera.Position; new SpotlightWipe(this, wipeIn: true) (shown through the shared screen-wipe slot)
	delete deathWipe; SpotlightWipe::FocusX = (float)player.x - camX; SpotlightWipe::FocusY = (float)player.y - camY;
	deathWipe = new SpotlightWipe(true);
}
static HiresSnow *giveSnow = nullptr;
void giveUpStart(bool restart) { // Level.GiveUp -> Continue: DoScreenWipe(false, onComplete); the return also adds a HiresSnow attached to the wipe
	Audio::SetMusic(nullptr); Audio::BusStopAll("bus:/gameplay_sfx", true); // Audio.SetMusic(null); Audio.BusStopAll("bus:/gameplay_sfx", immediate: true)
	delete deathWipe; delete giveSnow; giveSnow = nullptr;
	deathWipe = makeAreaWipe(mapAreaNumber(mapIndex), false, [restart]() { giveUpFinish(restart); });
	if (!restart) { giveSnow = new HiresSnow(); giveSnow->Alpha = 0.f; giveSnow->AttachAlphaTo = deathWipe; }
}
static void rmhFree();
void deathVisualsUpdate() { if (giveSnow) giveSnow->update(); if (deathWipe) { deathWipe->update(); if (deathWipe->removed) { delete deathWipe; deathWipe = nullptr; wipeColor = 0x000000FF; delete giveSnow; giveSnow = nullptr; rmhFree(); } } }
// ReturnMapHint (Level.GiveUp "Return to Map"): the MENU_RETURN_INFO text, the checkpoint icon and, when the reached checkpoint (or the area start) has a preview, the polaroid with it.
// The polaroid + preview pair is baked rotated into romfs gfx/hint_ckpt (tools/complete_assets.py: the Overworld atlas pages are not resident in a level and plat_img_draw has no rotation);
// the sheet is loaded with plat_img_load when the hint first renders and freed when the wipe ends (rmhFree).
static GuiTex rmhIcon; static bool rmhLoaded = false;
std::map<std::string, RmhCell> rmhCells; static bool rmhCellsRead = false, rmhPrepared = false; static int rmhImg = -1; static RmhCell rmhCell = {0, 0, 0, 0}; static bool rmhHasPreview = false;
static void rmhFree() { if (rmhImg >= 0) { plat_img_free(rmhImg); rmhImg = -1; } rmhPrepared = false; rmhHasPreview = false; }
static void rmhPrepare() { // ReturnMapHint.Added: the last checkpoint of the area that the session has passed (LevelFlags) and the save has found; AreaKey.ToString() (+ "_" + level) names the preview
	rmhPrepared = true; rmhHasPreview = false;
	if (!rmhCellsRead) {
		rmhCellsRead = true;
		size_t n; uint8_t *d = plat_load("hint_ckpt.txt", &n);
		if (d) { std::string t((const char *)d, n); free(d); size_t p = 0; while (p < t.size()) { size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size(); char nm[96]; RmhCell c; if (sscanf(t.substr(p, e - p).c_str(), "cell %95s %d %d %d %d", nm, &c.x, &c.y, &c.w, &c.h) == 5) rmhCells[nm] = c; p = e + 1; } }
	}
	std::string key; for (const char *q = mapNames[mapIndex]; *q && *q != '-'; q++) key += *q;
	if (mapNames[mapIndex][0] == 'L') key = "10";
	std::string name = key;
	if (const std::vector<CkptDef> *l = ckptList(mapIndex)) { const CkptDef *last = nullptr; for (const CkptDef &c : *l) if (lvlVisited.count(c.level) && hasCheckpoint(mapIndex, c.level)) last = &c; if (last) name += std::string("_") + last->level; }
	auto f = rmhCells.find(name); if (f == rmhCells.end()) return; // MTN.Checkpoints.Has(text)
	rmhImg = plat_img_load("hint_ckpt"); if (rmhImg < 0) return;
	rmhCell = f->second; rmhHasPreview = true;
}
void returnMapHintRender() {
	if (!rmhLoaded) { rmhLoaded = true; rmhIcon.load("gui/checkpoint", 0, 0); if (rmhIcon.sub >= 0) { rmhIcon.fw = subs[rmhIcon.sub].w * 6.f; rmhIcon.fh = subs[rmhIcon.sub].h * 6.f; } }
	if (!rmhPrepared) rmhPrepare();
	std::string text = dialogClean("MENU_RETURN_INFO"); float tw, th; activeMeasure(text.c_str(), tw, th); float num = tw * 0.75f;
	plat_ui(true);
	if (rmhHasPreview) { // polaroid 900 x 760 at scale 0.25
		float num2 = 900.f * 0.25f, x = (1920.f - num - num2 - 64.f) / 2.f, y = 730.f;
		activeDraw(text.c_str(), x + num / 2.f, y, 0.5f, 0.5f, 0.75f, 0xD3D3D3FFu, 2.f, 0x000000FFu);
		x += num + 64.f; float pcx = (x + num2 / 2.f) * HS, pcy = y * HS;
		plat_img_draw(rmhImg, (float)rmhCell.x, (float)rmhCell.y, (float)rmhCell.w, (float)rmhCell.h, pcx - rmhCell.w / 2.f, pcy - rmhCell.h / 2.f, (float)rmhCell.w, (float)rmhCell.h, 1.f);
		if (rmhIcon.sub >= 0) guiDraw(rmhIcon, x + num2 * 0.8f, y + 760.f * 0.25f * 0.5f * 0.8f, 0.5f, 0.5f, 1.f, 0.75f); // checkpoint icon on the polaroid's corner
	} else {
		float num4 = rmhIcon.fw * 0.75f, x = (1920.f - num - num4 - 64.f) / 2.f, y = 730.f;
		activeDraw(text.c_str(), x + num / 2.f, y, 0.5f, 0.5f, 0.75f, 0xD3D3D3FFu, 2.f, 0x000000FFu);
		if (rmhIcon.sub >= 0) guiDraw(rmhIcon, x + num + 64.f + num4 * 0.5f, y, 0.5f, 0.5f, 1.f, 0.75f);
	}
	plat_ui(false);
}
// Level.GiveUp: TextMenu (AutoScroll = false, Position = (Engine.Width / 2, Engine.Height / 2 - 100) = (960, 440)), Header (LineHeight * 2, scale 2) + Continue + Cancel Buttons, ItemSpacing 4, justify (0.5, 0.5); rendered in 1920x1080 HUD space.
static TextMenu *giveMenu = nullptr; static int giveMenuKind = -1;
void giveUpMenuReset() { delete giveMenu; giveMenu = nullptr; giveMenuKind = -1; }
void giveUpMenuRender(bool restart, int sel) {
	if (giveMenu && giveMenuKind != (restart ? 1 : 2)) giveUpMenuReset();
	if (!giveMenu) {
		giveMenu = new TextMenu(); giveMenuKind = restart ? 1 : 2;
		giveMenu->AutoScroll = false; giveMenu->px = 1920.f / 2.f; giveMenu->py = 1080.f / 2.f - 100.f;
		giveMenu->Add(new TextMenu::Header(dialogClean(restart ? "menu_restart_title" : "menu_return_title")));
		giveMenu->Add(new TextMenu::Button(dialogClean(restart ? "menu_restart_continue" : "menu_return_continue")));
		giveMenu->Add(new TextMenu::Button(dialogClean(restart ? "menu_restart_cancel" : "menu_return_cancel")));
	}
	bool hires = uiHires; uiHires = true; plat_ui(true);
	int want = 1 + sel; // item 0 = header
	while (giveMenu->Selection != want) giveMenu->MoveSelection(want > giveMenu->Selection ? 1 : -1, true);
	owIn = {}; giveMenu->update(); // item wigglers + the 0.1 s highlight flash (84FF54 / FCFF59)
	giveMenu->render();
	plat_ui(false); uiHires = hires;
}
void deathWipeRender() { if (!deathWipe) return; if (giveSnow) giveSnow->render(); uiHires = true; plat_ui(true); deathWipe->renderFit(); plat_ui(false); uiHires = false; }
static int btSteps = 1; // frames covered by this render call (the bottom screen is drawn at 30 Hz)
void game_bottom_steps(int n) { btSteps = n < 1 ? 1 : n > 4 ? 4 : n; }
static void btSnow() {
	if (!btFlakesInit) { btFlakesInit = true; for (BtFlake &f : btFlakes) btFlakeReset(f, true); }
	if (btSnowSub == -2) btSnowSub = findSub("ovr/snow");
	for (BtFlake &f : btFlakes) { // update (display only: its own clock, nothing of the game reads it)
		const float bdt = RAW_DT * (float)btSteps; f.y += f.speed * bdt; f.x += sinf(f.sin) * 100.f / 6.f * bdt; f.sin += bdt;
		if (f.y > 254.f || f.x < -14.f || f.x > 334.f) btFlakeReset(f, false);
	}
	if (btSnowSub < 0) return;
	const Sub &u = subs[btSnowSub];
	plat_additive(true);
	for (int i = 0; i < (g_reduceDecor ? 24 : 50); ++i) { const BtFlake &f = btFlakes[i]; drawCalls++; plat_alpha = f.alpha * f.alpha * (uiMode == UI_PLAY ? 0.18f : 0.65f); float sc = f.scale * 0.36f; plat_draw_rot(u.page, u.x, u.y, u.w, u.h, f.x, f.y, u.w * 0.5f, u.h * 0.5f, sc, sc, f.rot, 0); } // premultiplied (a, a, a, a) x additive alpha: tex * a * a
	plat_alpha = 1.f;
	plat_additive(false);
}
// The Retry button: the pause menu's "Retry" entry (Level.Pause: !minimal && !InCutscene && !SkippingCutscene, Disabled = !CanRetry || !Player.CanRetry || Frozen || Completed)
// The visual button retains the original touch bounds.
static const float BT_X = 50, BT_Y = 196, BT_W = 220, BT_H = 36;
static bool btTouching = false;
static bool touchRetryAllowed() {
	return !tas.active && uiMode == UI_PLAY && !pauseMenu.on && pauseMenu.skipCount < 0 && pauseMenu.resumeLeft <= 0 && !player.dead && !sess.completed && wipeInLeft <= 0 && lvlWipes.empty() && csWipeLeft <= 0 && !trans.active &&
	       !cutsceneAvailable() && levelCanRetry && !levelPauseLock && player.canRetry() && !levelFrozen && cassHold == 0 && !completeWipe;
}
void touchUpdate(const Input &live) {
	bool inside = live.touchX >= BT_X && live.touchX < BT_X + BT_W && live.touchY >= BT_Y && live.touchY < BT_Y + BT_H;
	btTouching = live.touchHeld && inside;
	// Dash hit-stop blocks input briefly, but should not dim the button or invalidate the whole HUD.
	if (live.touchDown && inside && freezeTimer <= 0 && touchRetryAllowed()) { // the pause menu's Retry: Engine.TimeRate = 1 ... Die(Vector2.Zero, evenIfInvincible: true)
		Audio::Play("event:/ui/main/button_select", 0.f, 0.f);
		game_log("retry (touch)"); player.die("retry", false, 0.f, 0.f, true, true);
	}
}
static uint32_t btRetryColor(bool ok) { return !ok ? 0x34405FFFu : btTouching ? 0xFFCE76FFu : 0x77EDD9FFu; }
static void btRetryButton() {
	bool ok = touchRetryAllowed();
	uint32_t face = btRetryColor(ok), ink = ok ? 0x142343FFu : 0xA7B7D4FFu;
	float y = BT_Y + (ok && btTouching ? 2 : 0);
	rect(BT_X + 4, BT_Y + 5, BT_W - 8, BT_H - 5, 0x10203FFFu);
	rect(BT_X + 3, y, BT_W - 6, 33, face); rect(BT_X, y + 3, BT_W, 27, face);
	if (ok) rect(BT_X + 4, y + 1, BT_W - 8, 1, 0xFFFFFF80u);
	std::string label = dialogClean("MENU_PAUSE_RETRY");
	float sc = 0.32f, x = 160 - (textWidth(label.c_str(), sc) + 22) / 2;
	// Pixel return arrow, aligned with the translated label.
	rect(x + 3, y + 12, 11, 2, ink); rect(x + 12, y + 14, 2, 7, ink);
	rect(x + 4, y + 20, 9, 2, ink);
	for (int i = 0; i < 4; i++) rect(x + i, y + 12 - i, 2, 2 + i * 2, ink);
	drawText(label.c_str(), x + 22, y + 6, sc, ink);
}
// The static part of the panel (title, route ladder, minimap, counters, Retry button) is kept in a render target and drawn as one quad over the snow: it is redrawn
// only when something it shows changes (rbLayerKey and the button's colour). The premultiplied target rounds the translucent pixels twice (a level or two in 255).
// The target is a spare one (platform.h): without it the panel is drawn directly.
static int btLayerRt = -1, btLayerDirty = 0, btLayerAge = 0, btLayerNoMap = -1; static uint64_t btLayerKey = 0;
static void btLayerFree() { if (btLayerRt >= 0 && plat_rt_spare_alive(btLayerRt)) plat_rt_free(btLayerRt); btLayerRt = -1; btLayerNoMap = -1; }
static bool btLayerUpdate() {
	if (btLayerRt >= 0 && !plat_rt_spare_alive(btLayerRt)) { btLayerRt = -1; btLayerNoMap = mapIndex; } // given up to an effect that needed the video memory: draw directly until the map changes
	if (btLayerNoMap == mapIndex) return false;
	bool fresh = false;
	if (btLayerRt < 0) { btLayerRt = plat_rt_create_spare(320, 240); if (btLayerRt < 0) { btLayerNoMap = mapIndex; return false; } fresh = true; }
	uint64_t key = rbLayerKey() ^ ((uint64_t)btRetryColor(touchRetryAllowed()) << 17);
	if (fresh || key != btLayerKey) { btLayerKey = key; btLayerDirty = 2; } // twice: an atlas page that was not loaded on the first pass is there on the next one
	else if (btLayerDirty == 0 && ++btLayerAge >= 60) btLayerDirty = 1; // and every two seconds regardless
	if (btLayerDirty > 0) {
		btLayerDirty--; btLayerAge = 0;
		plat_rt_set(btLayerRt); plat_rt_clear_texels(0, 0, 320, 240); // a replace quad, no GPU queue entry
		rbRenderStatic(306.f); btRetryButton();
	}
	return true;
}
void game_render_bottom() {
	plat_bottom(true);
	bool layer = false;
	if (uiMode == UI_PLAY) { layer = btLayerUpdate(); plat_bottom(true); } // back from the layer to the bottom screen
	else btLayerFree();
	btSky(uiMode == UI_PLAY);
	btSnow();
	if (uiMode == UI_PLAY) {
		if (layer) {
			rbRenderLive(306.f);
			plat_rt_draw_sub_begin(); plat_rt_draw_sub(btLayerRt, 0, 0, 320, 240, 0.f, 0.f); plat_rt_draw_sub_end();
			rbRenderOverlay();
		} else {
			rbRender(306.f); // routebar.cpp: route ladder + minimap + counters (title row, deaths, berries, hearts, cassettes, time)
			btRetryButton();
		}
	}
	plat_bottom(false);
}
