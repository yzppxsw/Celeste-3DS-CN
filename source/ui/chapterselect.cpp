// chapterselect.cpp - OuiChapterSelect, OuiChapterSelectIcon, OuiChapterPanel, HeartGemDisplay, AreaCompleteTitle, SpotlightWipe.DrawSpotlight
// (Celeste/*.cs). Included from fileselect.cpp (it needs OuiMainMenu, the counters and the file select atlas helpers).
// Mapping to the port's data: AreaData.Areas -> areaInfo[] (the asset set has areas 0..9, Farewell is out of scope), the area stats ->
// areaSave(chapters[c].side[mode]), SaveData.LastArea -> prof.lastArea / prof.lastMode, UnlockedAreas -> prof.mapUnlocked, cheat mode -> the
// Start+L test shortcut (testUnlockAll: everything unlocked, journal enabled).
// The checkpoint tab (Swap / SwapRoutine / DrawCheckpoint: polaroid, preview, per-part strawberries, cassette) and the start at a checkpoint are ported (checkpoints.cpp).
// Not ported (nothing stands in for them): the journal pages that need data the port does not store (see journal.cpp).
#include "game_internal.h"

// ------------------------------------------------------------------ area data
const AreaInfo areaInfo[11] = {
	{"areas/intro", true, false, -1, 0x383838, 0x50AFAE, 0xFFFFFF},
	{"areas/city", false, true, 2, 0x6c7c81, 0x2f344b, 0xFFFFFF},
	{"areas/oldsite", false, true, 0, 0x247F35, 0xE4EF69, 0xFFFFFF},
	{"areas/resort", false, true, 2, 0xb93c27, 0xffdd42, 0xFFFFFF},
	{"areas/cliffside", false, true, 0, 0xFF7F83, 0x6D54B7, 0xFFFFFF},
	{"areas/temple", false, true, 1, 0x8314bc, 0xdf72f9, 0xFFFFFF},
	{"areas/reflection", false, true, 2, 0x359FE0, 0x3C5CBC, 0xFFFFFF},
	{"areas/Summit", false, true, 3, 0xFFD819, 0x197DB7, 0x000000},
	{"areas/intro", true, false, 1, 0x383838, 0x50AFAE, 0xFFFFFF},
	{"areas/core", false, true, 3, 0x761008, 0xE0201D, 0xFFFFFF},
	{"areas/farewell", false, false, -1, 0x240d7c, 0xFF6AA9, 0xFFFFFF}, // AreaData area_10 (Farewell): CanFullClear false, IsFinal
};
 // AreaData.Areas.Count, SaveData.MaxArea
int unlockedAreas() { return testUnlockAll ? MAX_AREA : (int)prof.mapUnlocked; } // SaveData.UnlockedAreas (CheatMode: MaxArea)
bool hasMode(int area, int mode) { return chapters[area].side[mode] >= 0; }        // AreaData.HasMode
AreaSave &modeSave(int area, int mode) { return areaSave(chapters[area].side[mode]); }
static int chapterIndexOf(int area) { if (areaInfo[area].interlude) return -1; int n = 0; for (int i = 0; i <= area; i++) if (!areaInfo[i].interlude) n++; return n; } // AreaKey.ChapterIndex
std::map<std::string, int> areaStatTotals; static bool areaStatsLoaded = false;
int modeTotalStrawberries(int area, int mode) { // MapData.ModeData.TotalStrawberries
	if (!areaStatsLoaded) {
		areaStatsLoaded = true;
		size_t n; if (uint8_t *d = plat_load("areastats.txt", &n)) {
			std::string t((const char *)d, n); free(d); size_t p = 0;
			while (p < t.size()) { size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size(); char nm[64]; int c; if (sscanf(t.substr(p, e - p).c_str(), "%63s %d", nm, &c) == 2) areaStatTotals[nm] = c; p = e + 1; }
		}
	}
	if (!hasMode(area, mode)) return 0;
	auto it = areaStatTotals.find(mapNames[chapters[area].side[mode]]); return it == areaStatTotals.end() ? 0 : it->second;
}
std::map<int, std::vector<StrawSlot>> strawSlots; // map index -> MapData.ModeData.StrawberriesByCheckpoint (<map>.sb)
const std::vector<StrawSlot> &modeStrawSlots(int mapIdx) {
	auto it = strawSlots.find(mapIdx); if (it != strawSlots.end()) return it->second;
	std::vector<StrawSlot> &v = strawSlots[mapIdx];
	char nm[96]; snprintf(nm, sizeof nm, "%s.sb", mapNames[mapIdx]); size_t n;
	if (uint8_t *d = plat_load(nm, &n)) {
		std::string t((const char *)d, n); free(d); size_t p = 0;
		while (p < t.size()) { size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size(); StrawSlot s; if (sscanf(t.substr(p, e - p).c_str(), "S %d %d %d %d", &s.cp, &s.order, &s.room, &s.ent) == 4) v.push_back(s); p = e + 1; }
	}
	return v;
}
int totalHeartGems() { int n = 0; for (int a = 0; a < AREA_COUNT; a++) for (int m = 0; m < 3; m++) if (hasMode(a, m) && modeSave(a, m).heart) n++; return n; }
int unlockedModes() { // SaveData.UnlockedModes
	if (testUnlockAll || totalHeartGems() >= 16) return 3;
	for (int i = 1; i <= MAX_AREA; i++) if (hasMode(i, 0) && modeSave(i, 0).cassette) return 2;
	return 1;
}
// the stats the panel shows: AreaModeStats (deaths, strawberries, heart gem, completed) for the three modes + the cassette
AreaView2 currentView(int area) {
	AreaView2 v;
	for (int m = 0; m < 3; m++) if (hasMode(area, m)) { const AreaSave &s = modeSave(area, m); v.m[m] = {(int)s.deaths, (int)s.nBerries, s.heart != 0, s.completed != 0}; }
	v.cassette = hasMode(area, 0) && modeSave(area, 0).cassette != 0;
	return v;
}
AreaView2 oldViews; int oldViewArea = -1; // Session.OldStats: the stats when the chapter was entered (completeAdvance: ui.cpp)

// ------------------------------------------------------------------ drawing helpers
uint32_t owMulAlpha(uint32_t rgba, float a) { return (rgba & 0xFFFFFF00u) | (uint32_t)((rgba & 0xFF) * fminf(fmaxf(a, 0.f), 1.f) + 0.5f); }
// MTexture.DrawCentered(position, color, scale (x, y), rotation); color multiplies the texture (plat_tint_mode)
void guiDrawXY(const GuiTex &t, float x, float y, uint32_t colorRgba, float sx, float sy, float rot, float alpha) {
	if (t.sub < 0) return;
	const Sub &u = subs[t.sub];
	drawCalls++; plat_alpha = alpha;
	uint32_t tint = colorRgba == 0xFFFFFFFFu ? 0 : colorRgba;
	if (rot != 0.f || sx < 0.f) plat_draw_rot(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, u.w / 2.0f, u.h / 2.0f, sx, sy, rot, tint);
	else plat_draw(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, u.w / 2.0f, u.h / 2.0f, sx, sy, tint);
	plat_alpha = 1.f;
}
uint32_t colLerpRgb(uint32_t a, uint32_t b, float t) { // Color.Lerp(a, b, t) on 0xRRGGBB, as an opaque 0xRRGGBBFF
	auto ch = [&](int s) { return (uint32_t)(owLerp((float)((a >> s) & 255), (float)((b >> s) & 255), t) + 0.5f); };
	return (ch(16) << 24) | (ch(8) << 16) | (ch(0) << 8) | 0xFF;
}
// ActiveFont.Draw / DrawOutline for one character with a non-uniform scale (AreaCompleteTitle.Letter)
void activeDrawGlyphXY(uint32_t c, float x, float y, float jx, float jy, float sx, float sy, uint32_t rgba, float stroke, uint32_t strokeRgba) {
	const Glyph *g = glyphFor(c); if (!g) return;
	float k = uiHires ? UI_TEXT_K : 1.f;
	float x0 = x - jx * g->xadv * sx * k, y0 = y - jy * fontLine * sy * k;
	auto at = [&](float dx, float dy, uint32_t col) {
		if (!g->w || !g->h) return;
		float gx = (x0 + dx + g->xo * sx * k) * HS, gy = (y0 + dy + g->yo * sy * k) * HS; drawCalls++;
		if (uiHires && !glyphsHi.empty() && fmaxf(sx, sy) * k * HS <= 0.4f) { const Glyph &h = glyphsHi[g - glyphs.data()]; if (h.w && h.h) plat_glyph_hi(h.x, h.y, h.w, h.h, gx, gy, g->w * sx * k * HS, g->h * sy * k * HS, col); }
		else drawGlyph(g, gx, gy, sx * k * HS, sy * k * HS, 0, col); // big text (the chapter complete title is up to 3x): the full-size font, the 1/4 scale hi page would be upscaled and blurry
	};
	if (stroke > 0.f) for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (i || j) at(i * stroke, j * stroke, strokeRgba);
	at(0.f, 0.f, rgba);
}
// SpotlightWipe.DrawSpotlight(position, radius, Black * alpha): everything outside the circle is darkened
void owDrawSpotlight(float cx, float cy, float radius, float alpha) {
	uint32_t c = owRGBA(0x000000, alpha);
	float ccx = cx * HS, ccy = cy * HS, rr = radius * HS;
	for (int y = 0; y < UI_H; y++) {
		float dy = y + 0.5f - ccy;
		if (fabsf(dy) >= rr) { rect(0, (float)y, UI_W, 1, c); continue; }
		float half = sqrtf(rr * rr - dy * dy);
		if (ccx - half > 0) rect(0, (float)y, ccx - half, 1, c);
		if (ccx + half < UI_W) rect(ccx + half, (float)y, UI_W - (ccx + half), 1, c);
	}
}

void StrawberriesCounter::render(float ex, float ey, Overworld *ow) const {
	float vx = roundf(ex + posX), vy = roundf(ey + posY);
	char sAmount[16]; snprintf(sAmount, sizeof sAmount, "%d", amount);
	char sOutOf[16] = ""; if (showOutOf && outOf > -1) snprintf(sOutOf, sizeof sOutOf, "/%d", outOf);
	float num, h, num2, h2; activeMeasure(sAmount, num, h); activeMeasure(sOutOf, num2, h2);
	float num3 = 62.f + x.fw + 2.f + num + num2;
	uint32_t color = Color;
	if (flashTimer > 0.f && ow && fmodf(ow->RawTimeActive, 0.1f) > 0.05f) color = COUNTER_FLASH;
	if (CenteredX) vx -= (num3 / 2.f) * Scale;
	guiDraw(Golden ? golden : strawberry, vx + 60.f * 0.5f * Scale, vy, 0.5f, 0.5f, 1.f, Scale);
	guiDraw(x, vx + (62.f + x.fw * 0.5f) * Scale, vy + 2.f * Scale, 0.5f, 0.5f, 1.f, Scale, 0.f, color == 0xFFFFFFFFu ? 0u : color);
	activeDraw(sAmount, vx + (num3 - num2 - num * 0.5f) * Scale, vy + wigglers[wiggler].Value * 18.f * Scale, 0.5f, 0.5f, Scale, color, Stroke, 0x000000FFu);
	if (sOutOf[0]) activeDraw(sOutOf, vx + (num3 - num2 / 2.f) * Scale, vy, 0.5f, 0.5f, Scale, OutOfColor, Stroke, 0x000000FFu);
}
void DeathsCounter::render(float ex, float ey, Overworld *ow) const {
	float vx = roundf(ex + posX), vy = roundf(ey + posY);
	char sAmount[16]; snprintf(sAmount, sizeof sAmount, "%d", amount);
	float num, h; activeMeasure(sAmount, num, h);
	float num2 = 62.f + x.fw + 2.f + num;
	uint32_t val2 = Color, val3 = 0x000000FFu;
	if (flashTimer > 0.f && ow && fmodf(ow->RawTimeActive, 0.1f) > 0.05f) val2 = COUNTER_FLASH;
	if (Alpha < 1.f) { val2 = owMulAlpha(val2, Alpha); val3 = owMulAlpha(val3, Alpha); }
	if (CenteredX) vx -= (num2 / 2.f) * Scale;
	guiDraw(icon, vx + 30.f * Scale, vy, 0.5f, 0.5f, Alpha, Scale * (1.f + wigglers[iconWiggler].Value * 0.2f));
	guiDraw(x, vx + (62.f + (float)((int)x.fw / 2)) * Scale, vy + 2.f * Scale, 0.5f, 0.5f, Alpha, Scale, 0.f, val2 == 0xFFFFFFFFu ? 0u : val2);
	activeDraw(sAmount, vx + (num2 - num / 2.f) * Scale, vy + (0.f - wigglers[wiggler].Value) * 18.f * Scale, 0.5f, 0.5f, Scale, val2, Stroke, val3);
}

// ------------------------------------------------------------------ HeartGemDisplay

// ------------------------------------------------------------------ AreaCompleteTitle

// ------------------------------------------------------------------ area wipes (AreaData.Wipe)

// ------------------------------------------------------------------ OuiChapterSelectIcon

// ------------------------------------------------------------------ OuiChapterPanel

// ------------------------------------------------------------------ OuiChapterSelect

// ------------------------------------------------------------------ implementations
ScreenWipe *makeAreaWipe(int area, bool wipeIn, std::function<void()> onComplete) {
	switch (area) {
	case 0: case 8: return new CurtainWipe(wipeIn, onComplete);
	case 7: return new MountainWipe(wipeIn, onComplete);
	case 1: return new AngledWipe(wipeIn, onComplete);
	case 2: return new DreamWipe(wipeIn, onComplete);
	case 3: return new KeyDoorWipe(wipeIn, onComplete);
	case 4: return new WindWipe(wipeIn, onComplete);
	case 5: return new DropWipe(wipeIn, onComplete);
	case 6: return new FallWipe(wipeIn, onComplete);
	case 9: return new HeartWipe(wipeIn, onComplete);
	case 10: return new StarfieldWipe(wipeIn, onComplete); // Farewell
	default: return nullptr;
	}
}

// ---- OuiChapterSelectIcon
void OuiChapterSelectIcon::SetSelectedPercent(float fromX, float fromY, float p) {
	OuiChapterPanel *uI = ow->getUI<OuiChapterPanel>();
	float vx = uI->OpenX() + uI->IconOffsetX(), vy = uI->OpenY() + uI->IconOffsetY();
	SimpleCurve curve{fromX, fromY, vx, vy, (fromX + vx) / 2.f, (fromY + vy) / 2.f + 30.f};
	float num = 1.f + ((p < 0.5f) ? (p * 2.f) : ((1.f - p) * 2.f));
	scaleX = cosf(easeSineInOut(p) * ((float)M_PI * 2.f)) * num; scaleY = num;
	curve.point(1.f - easeCubeInOut(1.f - p), px, py); // Ease.Invert(Ease.CubeInOut)(p)
	float s = easeSineInOut(p); float updown = s <= 0.5f ? s * 2.f : 1.f - (s - 0.5f) * 2.f; // Ease.UpDown
	Rotation = updown * ((float)M_PI / 180.f) * 15.f * (float)rotateDir;
	if (p <= 0.f) rotateDir = -1; else if (p >= 1.f) rotateDir = 1;
}
void OuiChapterSelectIcon::Select() {
	Audio::Play("event:/ui/world_map/icon/flip_right", 0.f, 0.f);
	selected = true; hidden = false;
	float fx = px, fy = py;
	StartTween(0.6f, [this, fx, fy](Tween &t) { SetSelectedPercent(fx, fy, t.percent); });
}
void OuiChapterSelectIcon::Unselect() {
	Audio::Play("event:/ui/world_map/icon/flip_left", 0.f, 0.f);
	hidden = false; selected = false;
	float tx = IdlePositionX(), ty = IdlePositionY();
	StartTween(0.6f, [this, tx, ty](Tween &t) { SetSelectedPercent(tx, ty, 1.f - t.percent); });
}
void OuiChapterSelectIcon::update() {
	sizeEase = approach(sizeEase, prof.lastArea == Area ? 1.f : 0.f, DT * 4.f);
	depth = prof.lastArea == Area ? -50 : -45;
	if (tween < 0) {
		if (selected) {
			OuiChapterPanel *uI = ow->getUI<OuiChapterPanel>();
			px = (!uI->EnteringChapter ? uI->OpenX() : uI->px) + uI->IconOffsetX(); py = (!uI->EnteringChapter ? uI->OpenY() : uI->py) + uI->IconOffsetY();
		} else if (!hidden) { // Position = Calc.Approach(Position, IdlePosition, 2400 * DeltaTime)
			float tx = IdlePositionX(), ty = IdlePositionY(), dx = tx - px, dy = ty - py, d = sqrtf(dx * dx + dy * dy), m = 2400.f * DT;
			if (d <= m) { px = tx; py = ty; } else { px += dx / d * m; py += dy / d * m; }
		}
	}
	if (New && (int)((ow->TimeActive - DT) / 1.5f) < (int)(ow->TimeActive / 1.5f)) wigglers[newWiggle].start(); // Scene.OnInterval(1.5)
	OwEntity::update();
}
void OuiChapterSelectIcon::render() {
	const GuiTex *tex = &front; float sx = scaleX, sy = scaleY; float num = iconW(Area);
	if (sx < 0.f) tex = &back;
	if (AssistModeUnlockable) { tex = &lockTex; num -= 32.f; }
	if (!HideIcon) {
		float k = (100.f + 44.f * easeCubeInOut(sizeEase)) / num; sx *= k; sy *= k;
		if (assists().MirrorMode) sx = -sx; // OuiChapterSelectIcon.Render: scale.X = -scale.X
		guiDrawXY(*tex, px + shakeX, py + shakeY, 0xFFFFFFFFu, sx, sy, Rotation);
		if (New && !testUnlockAll && Area == unlockedAreas() && !selected && tween < 0 && !AssistModeUnlockable) { // && PlayMode != Event
			float vx = px + num * 0.25f, vy = py + (-iconH(Area)) * 0.25f - fabsf(wigglers[newWiggle].Value * 30.f);
			guiDrawXY(newTex, vx, vy, 0xFFFFFFFFu, 1.f, 1.f);
		}
	}
	if (spotlightAlpha > 0.f) owDrawSpotlight(px, IdlePositionY(), spotlightRadius, spotlightAlpha);
	else if (AssistModeUnlockable && prof.lastArea == Area && !hidden) { std::string sk = dialogClean("ASSIST_SKIP"); for (size_t q; (q = sk.find("{n}")) != std::string::npos;) sk.replace(q, 3, "\n"); activeDraw(sk.c_str(), px, py + 100.f, 0.5f, 0.f, 0.7f, 0xFFFFFFFFu, 2.f, 0x000000FFu); } // ASSIST_SKIP (Dialog.Clean turns {n} into a line break)
}

// ---- OuiChapterSelect
bool OuiChapterSelect::isStart(Overworld &overworld, int start) {
	if (start == SM_AREA_COMPLETE || start == SM_AREA_QUIT) indexToSnap = area();
	if (start == SM_CHAPTER_SELECT) { addCoro(startEnter()); return true; } // port-internal: back from the old journal screen, Start+L
	return false;
}
void OuiChapterSelect::added() {
	for (int i = 0; i < AREA_COUNT; i++) { icons.push_back(new OuiChapterSelectIcon(i)); ow->addEntity(icons[i]); }
	scarfSub = scarf.sub;
	if (indexToSnap >= 0) { setArea(indexToSnap); icons[indexToSnap]->SnapToSelected(); }
}
Coro OuiChapterSelect::enter(Oui *from) {
	Visible = true;
	EaseCamera();
	display = true;
	journalEnabled = testUnlockAll; // PlayMode.Debug || SaveData.CheatMode
	for (int i = 0; i <= unlockedAreas(); i++) {
		if (journalEnabled) break;
		if (modeSave(i, 0).time > 0 && !areaInfo[i].interlude) journalEnabled = true; // Modes[0].TimePlayed > 0
	}
	OuiChapterSelectIcon *unselected = nullptr;
	if (from && from->kind == OuiChapterPanel::Kind) { unselected = icons[area()]; unselected->Unselect(); }
	for (OuiChapterSelectIcon *icon : icons) {
		if (icon->Area <= unlockedAreas() && icon != unselected) { icon->px = icon->HiddenX(); icon->py = icon->HiddenY(); icon->Show(); icon->AssistModeUnlockable = false; }
		else if (prof.assistMode && icon->Area == unlockedAreas() + 1 && icon->Area <= chapterCount - 1) { icon->px = icon->HiddenX(); icon->py = icon->HiddenY(); icon->Show(); icon->AssistModeUnlockable = true; } // SaveData.MaxAssistArea = AreaData.Areas.Count - 1
		co_await waitSeconds(0.01f);
	}
	if (!autoAdvancing && unlockedAreas() == 10 && !prof.totals.revealed9) { // the Farewell unlock, once
		int ch = area();
		co_await sub(SetupCh9Unlock());
		co_await sub(PerformCh9Unlock(ch != 10));
	}
	if (from && from->kind == OuiChapterPanel::Kind) co_await waitSeconds(0.25f);
}
Coro OuiChapterSelect::leave(Oui *next) {
	display = false;
	if (next && next->kind == OuiMainMenu::Kind) {
		while (area() > unlockedAreas()) setArea(area() - 1);
		profileSave(); // UserIO.SaveHandler(file: true, settings: false)
		co_await sub(EaseOutRoutine(next));
	} else co_await sub(EaseOutRoutine(next));
}
Coro OuiChapterSelect::EaseOutRoutine(Oui *next) {
	OuiChapterSelectIcon *selectedIcon = nullptr;
	if (next && next->kind == OuiChapterPanel::Kind) { selectedIcon = icons[area()]; selectedIcon->Select(); }
	for (OuiChapterSelectIcon *icon : icons) {
		if (selectedIcon != icon) icon->Hide();
		co_await waitSeconds(0.01f);
	}
	Visible = false;
}
void OuiChapterSelect::EaseCamera() {
	ow->Mountain->EaseCamera(area(), areaViews[area()].idle, -1.f, true, false);
	ow->Mountain->Model->EaseState(areaViews[area()].state);
}
void OuiChapterSelect::AdvanceToNext() {
	autoAdvancing = true;
	ow->ShowInputUI = false;
	Focused = false;
	disableInput = true;
	addCoro(AutoAdvanceRoutine());
}
Coro OuiChapterSelect::PerformCh8Unlock() {
	Audio::Play("event:/ui/postgame/unlock_newchapter", 0.f, 0.f); Audio::Play("event:/ui/world_map/icon/roll_right", 0.f, 0.f);
	setArea(9);
	EaseCamera();
	ow->Maddy->Hide();
	bool ready = false;
	icons[9]->HighlightUnlock([&ready]() { ready = true; });
	while (!ready) co_await waitFrame();
}
Coro OuiChapterSelect::SetupCh9Unlock() {
	icons[10]->HideIcon = true;
	co_await waitSeconds(0.25f);
	while (area() < 9) { setArea(area() + 1); co_await waitSeconds(0.1f); }
}
Coro OuiChapterSelect::PerformCh9Unlock(bool easeCamera) {
	Audio::Play("event:/ui/postgame/unlock_newchapter", 0.f, 0.f); Audio::Play("event:/ui/world_map/icon/roll_right", 0.f, 0.f);
	setArea(10);
	co_await waitSeconds(0.25f);
	bool ready = false;
	icons[10]->HighlightUnlock([&ready]() { ready = true; });
	while (!ready) co_await waitFrame();
	if (easeCamera) EaseCamera();
	ow->Maddy->Hide();
	prof.totals.revealed9 = 1; // SaveData.Instance.RevealedChapter9 = true
}
Coro OuiChapterSelect::AutoAdvanceRoutine() {
	if (area() < MAX_AREA) {
		int nextArea = area() + 1;
		if (nextArea == 9 || nextArea == 10) icons[nextArea]->HideIcon = true;
		while (!selected()) co_await waitFrame();
		co_await waitSeconds(1.f);
		switch (nextArea) {
		case 10: co_await sub(PerformCh9Unlock()); break;
		case 9: co_await sub(PerformCh8Unlock()); break;
		default:
			Audio::Play("event:/ui/postgame/unlock_newchapter", 0.f, 0.f); Audio::Play("event:/ui/world_map/icon/roll_right", 0.f, 0.f);
			setArea(nextArea);
			EaseCamera();
			ow->Maddy->Hide();
			break;
		}
		co_await waitSeconds(0.25f);
	}
	autoAdvancing = false;
	disableInput = false;
	Focused = true;
	ow->ShowInputUI = true;
}
void OuiChapterSelect::update() {
	if (Focused && !disableInput) {
		inputDelay -= DT;
		if (owIn.cancel) {
			Audio::Play("event:/ui/main/button_back", 0.f, 0.f);
			ow->gotoUI<OuiMainMenu>();
			ow->Maddy->Hide();
		} else if (owIn.journal && journalEnabled) {
			Audio::Play("event:/ui/world_map/journal/select", 0.f, 0.f);
			ow->gotoUI<OuiJournal>();
		} else if (inputDelay <= 0.f) {
			if (area() > 0 && owIn.left) {
				inputDelay = 0.15f; setArea(area() - 1);
				icons[area()]->Hovered(-1);
				EaseCamera();
				ow->Maddy->Hide();
			} else if (owIn.right) {
				bool flag = prof.assistMode && area() == unlockedAreas() && area() < chapterCount - 1; // SaveData.AssistMode && area == UnlockedAreas && area < MaxAssistArea
				if (area() < unlockedAreas() || flag) {
					inputDelay = 0.15f; setArea(area() + 1);
					icons[area()]->Hovered(1);
					if (area() <= unlockedAreas()) EaseCamera();
					ow->Maddy->Hide();
				}
			} else if (owIn.confirm) {
				if (icons[area()]->AssistModeUnlockable) {
					Audio::Play("event:/ui/world_map/icon/assist_skip", 0.f, 0.f);
					Focused = false; ow->ShowInputUI = false;
					icons[area()]->AssistModeUnlock([this]() {
						Focused = true; ow->ShowInputUI = true;
						EaseCamera();
						if (area() == 10) prof.totals.revealed9 = 1; // SaveData.RevealedChapter9 = true
						if (area() < chapterCount - 1) { OuiChapterSelectIcon *next = icons[area() + 1]; next->AssistModeUnlockable = true; next->px = next->HiddenX(); next->py = next->HiddenY(); next->Show(); }
					});
				} else {
				prof.lastMode = 0; // SaveData.LastArea.Mode = Normal
				ow->gotoUI<OuiChapterPanel>();
				}
			}
		}
	}
	ease = approach(ease, display ? 1.f : 0.f, DT * 3.f);
	journalEase = approach(journalEase, (display && !disableInput && Focused && journalEnabled) ? 1.f : 0.f, DT * 4.f);
	OwEntity::update();
}
void OuiChapterSelect::render() {
	if (scarfSub >= 0) { // the scarf: the hover banner in 2px segments, each swaying more towards the bottom
		const Sub &u = subs[scarfSub];
		float vx = 960.f, vy = (-306.f) * easeCubeInOut(1.f - ease);
		int rows = u.h; float segs = 153.f; // original: 153 segments of 2 source px
		float rowH = 306.f / (float)rows;
		for (int i = 0; i < rows; i++) {
			float si = (float)i * segs / (float)rows;
			float num = easeCubeIn(si / segs);
			float num2 = num * sinf(ow->RawTimeActive * 4.f + si * 0.05f) * 4.f - num * 16.f;
			drawCalls++;
			plat_draw(u.page, u.x, u.y + i, u.w, 1, (vx + num2) * HS, (vy + (float)i * rowH) * HS, u.w / 2.0f, 0.f, 1.f, rowH * HS, 0);
		}
	}
	if (journalEase > 0.f) {
		float jx = 128.f * easeCubeOut(journalEase), jy = 952.f, a = easeCubeOut(journalEase);
		guiDraw(journalIcon, jx, jy, 0.5f, 0.5f, a, 1.f);
		guiDraw(journalButton, jx, jy, 0.f, 0.f, a, 1.f); // Input.GuiButton(MenuJournal): the Switch ZL glyph (the default binding), L on the 3DS
	}
}

// ---- OuiChapterPanel
bool OuiChapterPanel::isStart(Overworld &overworld, int start) {
	if (start == SM_AREA_COMPLETE || start == SM_AREA_QUIT) {
		bool shouldAdvance = start == SM_AREA_COMPLETE && completeAdvance;
		px = OpenX(); py = OpenY();
		Reset();
		addCoro(IncrementStats(shouldAdvance));
		overworld.ShowInputUI = false;
		overworld.Mountain->SnapState(areaViews[AreaID].state);
		overworld.Mountain->SnapCamera(AreaID, areaViews[AreaID].zoom);
		overworld.Mountain->EaseCamera(AreaID, areaViews[AreaID].select, 1.f);
		OverworldStartMode = start;
		return true;
	}
	px = CloseX(); py = OpenY();
	return false;
}
void OuiChapterPanel::Reset() {
	AreaID = prof.lastArea; AreaMode_ = prof.lastMode;
	selectingMode = true; ckptOption = 0; ckpts.clear();
	RealStats = currentView(AreaID);
	if (oldViewArea == AreaID) { DisplayedStats = oldViews; oldViewArea = -1; } // Session.OldStats of this area
	else DisplayedStats = RealStats;
	height = (float)GetModeHeight();
	modes.clear();
	bool flag = false;
	if (!areaInfo[AreaID].interlude && hasMode(AreaID, 1) && (DisplayedStats.cassette || (testUnlockAll && DisplayedStats.cassette == RealStats.cassette))) flag = true;
	bool num = !areaInfo[AreaID].interlude && hasMode(AreaID, 2) && unlockedModes() >= 3;
	{
		Option o; o.Label = dialogClean(areaInfo[AreaID].interlude ? "FILE_BEGIN" : "overworld_normal"); for (char &c : o.Label) c = (char)toupper((unsigned char)c);
		o.Icon.load("gui/menu/play", 318, 318); o.ID = "A"; o.Bg.load("gui/areaselect/tab", 173, 244);
		modes.push_back(o);
	}
	if (flag) AddRemixButton();
	if (num) {
		Option o; o.Label = dialogClean("overworld_remix2"); o.Icon.load("gui/menu/rmx2", 120, 120); o.ID = "C"; o.Bg.load("gui/areaselect/tab", 173, 244);
		modes.push_back(o);
	}
	UpdateStats(false);
	SetStatsPosition(false);
	for (size_t i = 0; i < modes.size(); i++) modes[i].SlideTowards((int)i, (int)modes.size(), true);
	char x[8]; snprintf(x, sizeof x, "%2d", chapterIndexOf(AreaID)); // ChapterIndex.ToString().PadLeft(2)
	chapter = dialogClean("area_chapter"); size_t p = chapter.find("{x}"); if (p != std::string::npos) chapter.replace(p, 3, x);
	contentOffsetX = 440.f; contentOffsetY = 120.f;
	initialized = true;
}
Coro OuiChapterPanel::enter(Oui *from) {
	Visible = true;
	AreaMode_ = 0;
	Reset();
	ow->Mountain->EaseCamera(AreaID, areaViews[AreaID].select);
	for (float p = 0.f; p < 1.f; p += DT * 4.f) {
		co_await waitFrame();
		px = CloseX() + (OpenX() - CloseX()) * easeCubeOut(p);
	}
	px = OpenX();
}
Coro OuiChapterPanel::leave(Oui *next) {
	ow->Mountain->EaseCamera(AreaID, areaViews[AreaID].idle);
	addCoro(EaseOut());
	co_return;
}
Coro OuiChapterPanel::EaseOut() {
	for (float p = 0.f; p < 1.f; p += DT * 4.f) {
		px = OpenX() + (CloseX() - OpenX()) * easeCubeIn(p);
		co_await waitFrame();
	}
	if (!selected()) Visible = false;
}
void OuiChapterPanel::Start(const std::string &checkpoint) {
	Focused = false;
	Audio::Play("event:/ui/world_map/chapter/checkpoint_start", 0.f, 0.f);
	addCoro(StartRoutine(checkpoint));
}
// OuiChapterPanel.Swap / SwapRoutine: between the mode tabs and the checkpoint polaroids
void OuiChapterPanel::Swap() {
	Focused = false;
	ow->ShowInputUI = !selectingMode;
	addCoro(SwapRoutine());
}
Coro OuiChapterPanel::SwapRoutine() {
	float fromHeight = height; int toHeight = selectingMode ? 730 : GetModeHeight();
	resizing = true;
	PlayExpandSfx(toHeight);
	float offset = 800.f;
	for (float p = 0.f; p < 1.f; p += DT * 4.f) {
		co_await waitFrame();
		contentOffsetX = 440.f + offset * easeCubeIn(p);
		height = fromHeight + ((float)toHeight - fromHeight) * easeCubeOut(p * 0.5f);
	}
	selectingMode = !selectingMode;
	if (!selectingMode) {
		std::vector<std::string> set = getCheckpoints(chapters[AreaID].side[AreaMode_]); // SaveData.GetCheckpoints(Area)
		int siblings = (int)set.size() + 1;
		ckpts.clear();
		{
			Option o; o.Label = dialogClean("overworld_start"); o.BgColor = 0xeabe26; o.Icon.load("gui/areaselect/startpoint", 150, 150); o.Bg.load("gui/areaselect/tab", 173, 244);
			o.CheckpointRotation = (prChoose2() ? -1.f : 1.f) * prRange(0.05f, 0.2f); o.CheckpointOffX = floorf(prRange(-16.f, 16.f)); o.CheckpointOffY = floorf(prRange(-16.f, 16.f));
			o.Large = false; o.Siblings = siblings; ckpts.push_back(o);
		}
		for (const std::string &lvl : set) {
			Option o; const char *key = checkpointNameKey(chapters[AreaID].side[AreaMode_], lvl.c_str()); o.Label = key ? dialogClean(key) : lvl;
			o.Icon.load("gui/areaselect/checkpoint", 150, 150); o.Bg.load("gui/areaselect/tab", 173, 244); o.CheckpointLevelName = lvl;
			o.CheckpointRotation = (prChoose2() ? -1.f : 1.f) * prRange(0.05f, 0.2f); o.CheckpointOffX = floorf(prRange(-16.f, 16.f)); o.CheckpointOffY = floorf(prRange(-16.f, 16.f));
			o.Large = false; o.Siblings = siblings; ckpts.push_back(o);
		}
		if (!RealStats.m[AreaMode_].completed && !testUnlockAll) { // !Completed && !DebugMode && !CheatMode: the newest checkpoint is preselected
			ckptOption = (int)ckpts.size() - 1;
			for (size_t i = 0; i + 1 < ckpts.size(); i++) ckpts[i].CheckpointSlideOut = 1.f;
		} else ckptOption = 0;
		for (size_t j = 0; j < ckpts.size(); j++) ckpts[j].SlideTowards((int)j, (int)ckpts.size(), true);
	}
	opts()[(size_t)optIdx()].Pop = 1.f;
	for (float p = 0.f; p < 1.f; p += DT * 4.f) {
		co_await waitFrame();
		height = fromHeight + ((float)toHeight - fromHeight) * easeCubeOut(fminf(1.f, 0.5f + p * 0.5f));
		contentOffsetX = 440.f + offset * (1.f - easeCubeOut(p));
	}
	contentOffsetX = 440.f; height = (float)toHeight; Focused = true; resizing = false;
}
Coro OuiChapterPanel::StartRoutine(std::string checkpoint) {
	EnteringChapter = true;
	prepareAmbience(chapters[AreaID].side[AreaMode_]);
	plat_prepare_chapter(AreaID, mapNames[chapters[AreaID].side[AreaMode_]]);
	ow->Maddy->Hide(false);
	ow->Mountain->EaseCamera(AreaID, areaViews[AreaID].zoom, 1.f);
	addCoro(EaseOut());
	co_await waitSeconds(0.2f);
	if (ScreenWipe *w = makeAreaWipe(AreaID, false, nullptr)) ow->addWipe(w); // ScreenWipe.WipeColor = Black; AreaData.Get(Area).Wipe(overworld, false, null)
	// Audio.SetMusic(null); Audio.SetAmbience(null); RendererList.MoveToFront(Snow) (the snow already renders last)
	co_await waitSeconds(0.5f);
	nextStartCheckpoint = checkpoint; // Session(Area, checkpoint): empty = a start from the beginning
	ow->pendingChapter = AreaID; ow->pendingSide = AreaMode_;
	ow->pendingMode = PENDING_START_CHAPTER; // LevelEnter.Go(new Session(Area, checkpoint), fromSaveData: false)
}
void OuiChapterPanel::UpdateStats(bool wiggle, int overrideStrawberry, int overrideDeath, int overrideHeart) {
	const ModeView &ms = DisplayedStats.m[AreaMode_]; const AreaInfo &ai = areaInfo[AreaID];
	deaths.Visible = ms.deaths > 0 && (AreaMode_ != 0 || RealStats.m[AreaMode_].completed) && !ai.interlude;
	deaths.setAmount(ms.deaths);
	deaths.SetMode(AreaID == 10 ? 2 : AreaMode_); // AreaData.IsFinal (Farewell) is not part of this asset set
	heart.Visible = ms.heart && !ai.interlude && ai.fullClear;
	heart.SetCurrentMode(AreaMode_, ms.heart);
	int total0 = modeTotalStrawberries(AreaID, 0);
	strawberries.Visible = (ms.berries > 0 || (ms.completed && AreaMode_ == 0 && total0 > 0)) && !ai.interlude;
	strawberries.setAmount(ms.berries);
	strawberries.outOf = total0;
	strawberries.showOutOf = ms.completed && AreaMode_ == 0;
	strawberries.Golden = AreaMode_ != 0;
	if (wiggle) {
		if (strawberries.Visible && (overrideStrawberry != 0)) strawberries.Wiggle();
		if (heart.Visible && (overrideHeart != 0)) heart.Wiggle();
		if (deaths.Visible && (overrideDeath != 0)) deaths.Wiggle();
	}
}
void OuiChapterPanel::SetStatsPosition(bool approachIt) {
	bool snap = !approachIt;
	if (heart.Visible && (strawberries.Visible || deaths.Visible)) {
		heartOX = approachV(heartOX, -120.f, snap); heartOY = approachV(heartOY, 0.f, snap);
		strawberriesOX = approachV(strawberriesOX, 120.f, snap); strawberriesOY = approachV(strawberriesOY, deaths.Visible ? -40.f : 0.f, snap);
		deathsOX = approachV(deathsOX, 120.f, snap); deathsOY = approachV(deathsOY, strawberries.Visible ? 40.f : 0.f, snap);
	} else if (heart.Visible) {
		heartOX = approachV(heartOX, 0.f, snap); heartOY = approachV(heartOY, 0.f, snap);
	} else {
		strawberriesOX = approachV(strawberriesOX, 0.f, snap); strawberriesOY = approachV(strawberriesOY, deaths.Visible ? -40.f : 0.f, snap);
		deathsOX = approachV(deathsOX, 0.f, snap); deathsOY = approachV(deathsOY, strawberries.Visible ? 40.f : 0.f, snap);
	}
}
void OuiChapterPanel::update() {
	if (!initialized) return;
	OwEntity::update();
	strawberries.update(); deaths.update(); heart.update(); // the counters and the heart gem display are components of the panel
	{
		std::vector<Option> &os = opts(); int cur = optIdx();
		for (size_t i = 0; i < os.size(); i++) {
			Option &o = os[i];
			o.Pop = approach(o.Pop, cur == (int)i ? 1.f : 0.f, DT * 4.f);
			o.Appear = approach(o.Appear, 1.f, DT * 3.f);
			o.CheckpointSlideOut = approach(o.CheckpointSlideOut, cur > (int)i ? 1.f : 0.f, DT * 4.f);
			o.Faded = approach(o.Faded, (cur != (int)i && !o.Appeared) ? 1.f : 0.f, DT * 4.f);
			o.SlideTowards((int)i, (int)os.size(), false);
		}
	}
	if (selectingMode && !resizing) height = approach(height, (float)GetModeHeight(), DT * 1600.f);
	if (selected() && Focused) {
		int &cur = selectingMode ? AreaMode_ : ckptOption; int count = (int)opts().size();
		if (owIn.left && cur > 0) { Audio::Play("event:/ui/world_map/chapter/tab_roll_left", 0.f, 0.f); cur--; wigglers[wiggler].start(); if (selectingMode) { UpdateStats(); PlayExpandSfx(); } else Audio::Play("event:/ui/world_map/chapter/checkpoint_photo_add", 0.f, 0.f); }
		else if (owIn.right && cur + 1 < count) { Audio::Play("event:/ui/world_map/chapter/tab_roll_right", 0.f, 0.f); cur++; wigglers[wiggler].start(); if (selectingMode) { UpdateStats(); PlayExpandSfx(); } else Audio::Play("event:/ui/world_map/chapter/checkpoint_photo_remove", 0.f, 0.f); }
		else if (owIn.confirm) {
			if (selectingMode) { if (!foundAnyCheckpoints(chapters[AreaID].side[AreaMode_])) Start(); else { Audio::Play("event:/ui/world_map/chapter/level_select", 0.f, 0.f); Swap(); } } // SaveData.FoundAnyCheckpoints(Area)
			else Start(ckpts[(size_t)ckptOption].CheckpointLevelName);
		}
		else if (owIn.cancel) { if (selectingMode) { Audio::Play("event:/ui/world_map/chapter/back", 0.f, 0.f); ow->gotoUI<OuiChapterSelect>(); } else { Audio::Play("event:/ui/world_map/chapter/checkpoint_back", 0.f, 0.f); Swap(); } }
	}
	SetStatsPosition(true);
}
void OuiChapterPanel::render() {
	if (!initialized) return;
	float orx = optionsRenderX(), ory = optionsRenderY();
	plat_tint_mode(true);
	for (size_t i = 0; i < opts().size(); i++) if (!opts()[i].OnTopOfUI()) opts()[i].render(orx, ory, optIdx() == (int)i, wiggler, modeAppearWiggler);
	bool golden = RealStats.m[AreaMode_].completed && hasMode(AreaID, AreaMode_) && modeSave(AreaID, AreaMode_).nGolden > 0;
	guiDraw(golden ? cardTopG : cardTop, px, py - 32.f, 0.f, 0.f, 1.f, 1.f);
	{ // card.GetSubtexture(0, Height - height, Width, height).Draw(Position + (0, -32 + cardtop.Height))
		const GuiTex &ct = golden ? cardG : card;
		if (ct.sub >= 0) {
			const Sub &u = subs[ct.sub];
			int r0 = (int)(((900.f - height) / 900.f) * (float)u.h + 0.5f); if (r0 < 0) r0 = 0; if (r0 >= u.h) r0 = u.h - 1;
			drawCalls++;
			plat_draw(u.page, u.x, u.y + r0, u.w, u.h - r0, px * HS, (py - 32.f + 105.f) * HS, 0.f, 0.f, 1.f, 1.f, 0);
		}
	}
	for (size_t j = 0; j < opts().size(); j++) if (opts()[j].OnTopOfUI()) opts()[j].render(orx, ory, optIdx() == (int)j, wiggler, modeAppearWiggler);
	plat_tint_mode(false);
	activeDraw(opts()[optIdx() < (int)opts().size() ? (size_t)optIdx() : 0].Label.c_str(), orx, ory - 140.f, 0.5f, 0.5f, 1.f + wigglers[wiggler].Value * 0.1f, owRGBA(0x000000, 0.8f));
	if (!selectingMode) { // DrawCheckpoint for every polaroid, the last option underneath
		float ccx = px + contentOffsetX, ccy = py + 340.f;
		for (int k = (int)ckpts.size() - 1; k >= 0; k--) DrawCheckpoint(ccx, ccy, ckpts[(size_t)k], k);
	}
	if (selectingMode) { // selectingMode: the stats (Component.Render of strawberries, deaths, heart)
		// Position = contentOffset + (0, 170) + the stat's offset
		strawberries.posX = contentOffsetX + strawberriesOX; strawberries.posY = contentOffsetY + 170.f + strawberriesOY;
		deaths.posX = contentOffsetX + deathsOX; deaths.posY = contentOffsetY + 170.f + deathsOY;
		heart.posX = contentOffsetX + heartOX; heart.posY = contentOffsetY + 170.f + heartOY;
		if (strawberries.Visible) strawberries.render(px, py, ow);
		if (deaths.Visible) deaths.render(px, py, ow);
		if (heart.Visible) heart.render(px, py);
	}
	const AreaInfo &ai = areaInfo[AreaID];
	plat_tint_mode(true);
	guiDraw(titleTex, px - 60.f, py, 0.f, 0.f, 1.f, 1.f, 0.f, owRGBA(ai.titleBase, 1.f));
	guiDraw(accentTex, px - 60.f, py, 0.f, 0.f, 1.f, 1.f, 0.f, owRGBA(ai.titleAccent, 1.f));
	plat_tint_mode(false);
	char key[16]; snprintf(key, sizeof key, "AREA_%d", AreaID); std::string text = dialogClean(key);
	float ix = px + IconOffsetX(), iy = py + IconOffsetY();
	if (ai.interlude) activeDraw(text.c_str(), ix - 100.f, iy, 1.f, 0.5f, 1.f, owRGBA(ai.titleText, 0.8f));
	else {
		activeDraw(chapter.c_str(), ix - 100.f, iy - 2.f, 1.f, 1.f, 0.6f, owRGBA(ai.titleAccent, 0.8f));
		activeDraw(text.c_str(), ix - 100.f, iy - 18.f, 1.f, 0.f, 1.f, owRGBA(ai.titleText, 0.8f));
	}
	if (spotlightAlpha > 0.f) owDrawSpotlight(spotlightX, spotlightY, spotlightRadius, spotlightAlpha);
}
Coro OuiChapterPanel::IncrementStatsDisplay(ModeView *modeStats, ModeView newModeStats, bool doHeartGem, bool doStrawberries, bool doDeaths, bool doRemixUnlock) {
	if (doHeartGem) {
		Audio::Play("event:/ui/postgame/crystal_heart", 0.f, 0.f);
		heart.Visible = true;
		heart.SetCurrentMode(AreaMode_, true);
		heart.Appear(AreaMode_);
		co_await waitSeconds(1.8f);
	}
	if (doStrawberries) {
		strawberries.CanWiggle = true;
		strawberries.Visible = true;
		while (newModeStats.berries > modeStats->berries) {
			int num = newModeStats.berries - modeStats->berries;
			if (num < 3) co_await waitSeconds(0.3f);
			else if (num < 8) co_await waitSeconds(0.2f);
			else { co_await waitSeconds(0.1f); modeStats->berries++; }
			modeStats->berries++;
			strawberries.setAmount(modeStats->berries);
		}
		strawberries.CanWiggle = false;
		co_await waitSeconds(0.5f);
		if (newModeStats.completed && !modeStats->completed && AreaMode_ == 0) {
			co_await waitSeconds(0.25f);
			Audio::Play(strawberries.amount >= modeTotalStrawberries(AreaID, 0) ? "event:/ui/postgame/strawberry_total_all" : "event:/ui/postgame/strawberry_total", 0.f, 0.f);
			strawberries.outOf = modeTotalStrawberries(AreaID, 0);
			strawberries.showOutOf = true;
			strawberries.Wiggle();
			modeStats->completed = true;
			co_await waitSeconds(0.6f);
		}
	}
	if (doDeaths) {
		Audio::Play("event:/ui/postgame/death_appear", 0.f, 0.f);
		deaths.CanWiggle = true;
		deaths.Visible = true;
		while (newModeStats.deaths > modeStats->deaths) {
			int add; float w = HandleDeathTick(modeStats->deaths, newModeStats.deaths, add);
			co_await waitSeconds(w);
			modeStats->deaths += add;
			deaths.setAmount(modeStats->deaths);
			Audio::Play(modeStats->deaths >= newModeStats.deaths ? "event:/ui/postgame/death_final" : "event:/ui/postgame/death_count", 0.f, 0.f);
		}
		co_await waitSeconds(0.8f);
		deaths.CanWiggle = false;
	}
	if (doRemixUnlock) {
		bSideUnlockSfx = Audio::Play("event:/ui/postgame/unlock_bside", 0.f, 0.f);
		AddRemixButton();
		modes[1].Appear = 0.f; modes[1].IconEase = 0.f; modes[1].Appeared = true;
		co_await waitSeconds(0.5f);
		{ float rx, ry; modes[1].GetRenderPosition(optionsRenderX(), optionsRenderY(), rx, ry); spotlightX = rx; spotlightY = ry; }
		for (float t = 0.f; t < 1.f; t += DT / 0.5f) {
			spotlightAlpha = t * 0.9f; spotlightRadius = 128.f * easeCubeOut(t);
			co_await waitFrame();
		}
		co_await waitSeconds(0.3f);
		while ((modes[1].IconEase += DT * 2.f) < 1.f) co_await waitFrame();
		modes[1].IconEase = 1.f;
		wigglers[modeAppearWiggler].start();
		remixUnlockText = new AreaCompleteTitle(spotlightX, spotlightY + 80.f, dialogClean("OVERWORLD_REMIX_UNLOCKED"), 1.f);
		ow->addEntity(remixUnlockText);
		co_await waitSeconds(1.5f);
		for (float t = 0.f; t < 1.f; t += DT / 0.5f) {
			spotlightAlpha = (1.f - t) * 0.5f; spotlightRadius = 128.f + 128.f * easeCubeOut(t);
			remixUnlockText->Alpha = 1.f - easeCubeOut(t);
			co_await waitFrame();
		}
		ow->removeEntity(remixUnlockText); remixUnlockText = nullptr;
		modes[1].Appeared = false;
	}
}
Coro OuiChapterPanel::IncrementStats(bool shouldAdvance) {
	Focused = false;
	ow->ShowInputUI = false;
	if (areaInfo[AreaID].interlude) {
		if (shouldAdvance && OverworldStartMode == SM_AREA_COMPLETE) {
			co_await waitSeconds(1.2f);
			ow->gotoUI<OuiChapterSelect>()->AdvanceToNext();
		} else Focused = true;
		co_await waitFrame();
		co_return;
	}
	ModeView *modeStats = &DisplayedStats.m[AreaMode_];
	ModeView newModeStats = RealStats.m[AreaMode_];
	bool doStrawberries = newModeStats.berries > modeStats->berries;
	bool doHeartGem = newModeStats.heart && !modeStats->heart;
	bool doDeaths = newModeStats.deaths > modeStats->deaths && (AreaMode_ != 0 || newModeStats.completed);
	bool doRemixUnlock = AreaMode_ == 0 && hasMode(AreaID, 1) && RealStats.cassette && !DisplayedStats.cassette;
	if (doStrawberries || doHeartGem || doDeaths || doRemixUnlock) co_await waitSeconds(0.8f);
	bool skipped = false;
	int rid = coroAlloc(); coros[rid].start(IncrementStatsDisplay(modeStats, newModeStats, doHeartGem, doStrawberries, doDeaths, doRemixUnlock));
	comps.push_back({COMP_CORO, rid});
	co_await waitFrame();
	while (!coros[rid].finished) {
		if (owIn.confirm) { // MInput.GamePads[0].Pressed(A) / Keyboard Enter
			coros[rid].cancel();
			skipped = true;
			Audio::Stop(bSideUnlockSfx); bSideUnlockSfx = nullptr; // Audio.Play(new_content/ui/skip_all): the event is not in the banks used for the pack
			break;
		}
		co_await waitFrame();
	}
	if (skipped && doRemixUnlock) {
		spotlightAlpha = 0.f; spotlightRadius = 0.f;
		if (remixUnlockText) { ow->removeEntity(remixUnlockText); remixUnlockText = nullptr; }
		if (modes.size() <= 1 || modes[1].ID != "B") AddRemixButton();
		else { modes[1].IconEase = 1.f; modes[1].Appear = 1.f; modes[1].Appeared = false; }
	}
	ModeView snap = *modeStats; // the displayed (old) stats object stays what it was when DisplayedStats is re-pointed
	DisplayedStats = RealStats;
	if (skipped) {
		doStrawberries = doStrawberries && snap.berries != newModeStats.berries;
		doDeaths &= snap.deaths != newModeStats.deaths;
		doHeartGem = doHeartGem && !heart.Visible;
		UpdateStats(true, doStrawberries ? 1 : 0, doDeaths ? 1 : 0, doHeartGem ? 1 : 0);
	}
	co_await waitFrame();
	if (shouldAdvance && OverworldStartMode == SM_AREA_COMPLETE) {
		if ((!doDeaths && !doStrawberries && !doHeartGem) || settings.SpeedrunClock != 0) co_await waitSeconds(1.2f);
		ow->gotoUI<OuiChapterSelect>()->AdvanceToNext();
	} else {
		Focused = true;
		ow->ShowInputUI = true;
	}
}

// OuiChapterPanel.DrawCheckpoint: the polaroid with the checkpoint preview and, for a completed chapter (or the cheat), the strawberries of that part and the cassette
void OuiChapterPanel::DrawCheckpoint(float cx, float cy, const Option &o, int idx) {
	int mapIdx = chapters[AreaID].side[AreaMode_];
	char pn[96]; snprintf(pn, sizeof pn, "ckpt/%d%s%s%s", AreaID, AreaMode_ == 1 ? "H" : AreaMode_ == 2 ? "X" : "", o.CheckpointLevelName.empty() ? "" : "_", o.CheckpointLevelName.c_str());
	GuiTex prev; prev.load(pn, 120, 80); // GetCheckpointPreviewName: area key, then _level (the Start option uses the area key alone)
	float rot = o.CheckpointRotation, vx = cx + o.CheckpointOffX + 800.f * easeCubeIn(o.CheckpointSlideOut), vy = cy + o.CheckpointOffY;
	plat_tint_mode(false);
	guiDraw(polaroid, vx, vy, 0.5f, 0.5f, 1.f, 0.75f, rot);
	if (prev.sub >= 0) { float ps = 540.f * HS / 120.f; guiDrawXY(prev, vx, vy, 0xFFFFFFFFu, assists().MirrorMode ? -ps : ps, ps, rot); } // MirrorMode: val2.X = -val2.X // Scale 0.75 * 720 / width
	if (!RealStats.m[AreaMode_].completed && !testUnlockAll) return;
	float ax = cosf(rot), ay = sinf(rot); // Calc.AngleToVector(rotation, 1)
	float ox = 300.f, oy = 220.f; float sx = vx + (ox * ax - oy * ay), sy = vy + (ox * ay + oy * ax); // (300, 220).Rotate(rotation)
	const std::vector<StrawSlot> &slots = modeStrawSlots(mapIdx);
	int num = 0; for (const StrawSlot &s2 : slots) if (s2.cp == idx) num++; // StartStrawberries (idx 0) / Checkpoints[idx - 1].Strawberries
	std::vector<char> got((size_t)num, 0);
	const AreaSave &sv = areaSave(mapIdx);
	for (const StrawSlot &s2 : slots) if (s2.cp == idx && s2.order < num) for (int k = 0; k < sv.nBerries; k++) if (sv.berries[k] == (uint32_t)(s2.room << 16 | s2.ent)) got[(size_t)s2.order] = 1;
	float bx = sx - ax * (float)num * 44.f, by = sy - ay * (float)num * 44.f;
	if (AreaMode_ == 0 && areaInfo[AreaID].cassetteCheckpoint == idx) {
		float cxp = bx - ax * 60.f, cyp = by - ay * 60.f;
		if (RealStats.cassette) guiDraw(cassetteTex, cxp, cyp, 0.5f, 0.5f, 1.f, 1.f, rot);
		else guiDraw(cassetteOutTex, cxp, cyp, 0.5f, 0.5f, 1.f, 1.f, rot, 0xA9A9A9FFu); // Color.DarkGray
	}
	for (int j = 0; j < num; j++) {
		if (got[(size_t)j]) guiDraw(berryTex, bx, by, 0.5f, 0.5f, 1.f, 0.5f, rot);
		else guiDraw(berryTex, bx, by, 0.5f, 0.5f, 0.3f, 0.5f, rot, 0x000000FFu); // Color.Black * 0.3
		bx += ax * 44.f; by += ay * 44.f;
	}
}
