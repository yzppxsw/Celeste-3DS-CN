// Front end and on-screen text: title screen, chapter select, pause menu and cutscene dialogue boxes.
// Text uses the real Renogare font (tools/ui_assets.py). Cutscene dialogue is shown in the ported textbox (ui/textbox.cpp); the
// cutscene scripts run in cutscenes/, and a scene with no port is resolved through the "Skip Cutscene" path after its dialogue.
// The default mode is UI_PLAY (straight into the map) so the TAS harness is unaffected; the 3DS build calls game_ui_begin().
#include "game_internal.h"
static int journalPage = 0;
static bool pauseFromGame = false;
static struct TextMenu *pauseFxMenu = nullptr; // UI_FX: the in-level Options > Effects screen (a TextMenu outside the Overworld scene, as FileErrorOverlay)
static void pauseFxOpen();
int uiMode = UI_PLAY, uiIndex = 0;
bool uiQuit = false;
static struct { bool a = false, b = false, u = false, d = false, l = false, r = false, g = false; } uiPrev;

// ------------------------------------------------------------------ text
std::vector<Glyph> glyphs, glyphsHi; // glyphsHi: the same glyphs (same order) in the 1/4 scale menu font page (rect only)
bool uiHires = false;     // the Overworld UI draws in 400x225 units with the hi-res font
static const Glyph *asciiGlyph[128];
static std::unordered_map<uint32_t, const Glyph *> otherGlyph; // the glyphs from 128 up
static std::vector<uint16_t> glyphLut; // direct BMP lookup: menus resolve thousands of glyphs per frame
static const uint16_t GLYPH_NONE = 0xFFFFu;
int fontLine = 64;
void loadFont() {
	size_t n; uint8_t *d = plat_load("font.bin", &n);
	if (!d) return;
	Reader r(d, n);
	int cnt = r.get<uint16_t>(); fontLine = r.get<uint16_t>(); r.get<uint16_t>(); r.get<uint16_t>(); r.get<uint16_t>();
	glyphs.resize(cnt);
	for (Glyph &g : glyphs) {
		g.id = r.get<uint32_t>(); g.x = r.get<uint16_t>(); g.y = r.get<uint16_t>(); g.w = r.get<uint16_t>(); g.h = r.get<uint16_t>();
		g.xo = r.get<int16_t>(); g.yo = r.get<int16_t>(); g.xadv = r.get<int16_t>();
	}
	free(d);
	for (const Glyph &g : glyphs) if (g.id < 128) asciiGlyph[g.id] = &g;
	otherGlyph.clear();
	if (glyphs.size() < GLYPH_NONE) {
		glyphLut.assign(0x10000u, GLYPH_NONE);
		for (size_t i = 0; i < glyphs.size(); i++) {
			uint32_t id = glyphs[i].id;
			if (id < 128) continue;
			if (id < glyphLut.size()) { if (glyphLut[id] == GLYPH_NONE) glyphLut[id] = (uint16_t)i; }
			else otherGlyph.emplace(id, &glyphs[i]); // (keeps the first of a repeated id)
		}
	} else {
		glyphLut.clear();
		for (const Glyph &g : glyphs) if (g.id >= 128) otherGlyph.emplace(g.id, &g);
	}
	if (uint8_t *h = plat_load("font_hi.bin", &n)) { // u16 count, pageW, pageH; per glyph u32 id, u16 x, y, w, h
		Reader hr(h, n); int hc = hr.get<uint16_t>(); hr.get<uint16_t>(); hr.get<uint16_t>();
		if (hc == cnt) { glyphsHi.resize(hc); for (Glyph &g : glyphsHi) { g.id = hr.get<uint32_t>(); g.x = hr.get<uint16_t>(); g.y = hr.get<uint16_t>(); g.w = hr.get<uint16_t>(); g.h = hr.get<uint16_t>(); g.xo = g.yo = g.xadv = 0; } }
		free(h);
	}
}
const Glyph *glyphFor(uint32_t c) {
	if (c < 128) return asciiGlyph[c];
	if (!glyphLut.empty() && c < glyphLut.size()) { uint16_t i = glyphLut[c]; return i == GLYPH_NONE ? nullptr : &glyphs[i]; }
	auto it = otherGlyph.find(c); // accented and other non-ASCII letters: every one of them in a translated line, each frame
	return it == otherGlyph.end() ? nullptr : it->second;
}
uint32_t utf8Next(const char *&s) {
	uint8_t c = (uint8_t)*s++;
	if (c < 0x80) return c;
	int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
	uint32_t v = c & (0x3F >> n);
	while (n-- && ((uint8_t)*s & 0xC0) == 0x80) v = (v << 6) | ((uint8_t)*s++ & 0x3F);
	return v;
}
std::u32string textCodepoints(const std::string &s) {
	std::u32string out;
	for (const char *p = s.c_str(); *p;) out.push_back(utf8Next(p));
	return out;
}
void drawGlyph(const Glyph *g, float x, float y, float sx, float sy, float rotation, uint32_t color) {
	if (g->x != 0xffff) {
		plat_glyph(g->x, g->y, g->w, g->h, x, y, sx, sy, rotation, color);
		return;
	}
	// CJK only has a compact atlas. Preserve the full layout metrics even for rotated dialogue.
	if (glyphsHi.empty()) return;
	const Glyph &h = glyphsHi[g - glyphs.data()];
	plat_glyph_hi(h.x, h.y, h.w, h.h, x, y, g->w * sx, g->h * sy, color, rotation);
}
 // the Overworld UI draws its text 1.25x larger (uiHires)
float textWidth(const char *s, float scale, const char *end) { // widest line
	if (uiHires) scale *= UI_TEXT_K;
	float w = 0, best = 0;
	while (*s && (!end || s < end)) {
		uint32_t c = utf8Next(s);
		if (c == '\n') { best = fmaxf(best, w); w = 0; continue; }
		if (const Glyph *g = glyphFor(c)) w += g->xadv * scale;
	}
	return fmaxf(best, w);
}
// y is the top of the first line; `chars` limits how many characters are drawn (typewriter), -1 = all
void drawText(const char *s, float x, float y, float scale, uint32_t rgba, int chars) {
	if (uiHires) scale *= UI_TEXT_K;
	float cx = x, cy = y; int n = 0;
	while (*s && (chars < 0 || n < chars)) {
		uint32_t c = utf8Next(s); n++;
		if (c == '\n') { cx = x; cy += fontLine * scale; continue; }
		const Glyph *g = glyphFor(c);
		if (!g) continue;
		if (g->w && g->h) {
			drawCalls++;
			if (uiHires && !glyphsHi.empty() && scale <= 0.4f) { const Glyph &h = glyphsHi[g - glyphs.data()]; if (h.w && h.h) plat_glyph_hi(h.x, h.y, h.w, h.h, cx + g->xo * scale, cy + g->yo * scale, g->w * scale, g->h * scale, rgba); }
			else drawGlyph(g, cx + g->xo * scale, cy + g->yo * scale, scale, scale, 0, rgba);
		}
		cx += g->xadv * scale;
	}
}
void drawTextC(const char *s, float cx, float y, float scale, uint32_t rgba) { drawText(s, cx - textWidth(s, scale) / 2, y, scale, rgba); }
void drawTextShadow(const char *s, float x, float y, float scale, uint32_t rgba, int chars) {
	drawText(s, x + 1, y + 1, scale, 0x000000FF, chars); drawText(s, x, y, scale, rgba, chars);
}

// ------------------------------------------------------------------ dialogue
std::string dialogFile; bool dialogFileTried = false;
// Settings.Language (Language.cs / Dialog.Language): the languages tools/ui_assets.py converts alongside dialog.txt (dialog_<id>.txt, id = the LANGUAGE= header).
// The choice lives in its own save slot (a 3 byte record) so settings files from older builds stay valid. Not ported on purpose: Russian, Korean, Japanese.
const LangDef LANGS[] = {{"english", "English", "dialog.txt"}, {"brazilian", "Portugues (Brasil)", "dialog_brazilian.txt"}, {"french", "Francais", "dialog_french.txt"},
                                {"italian", "Italiano", "dialog_italian.txt"}, {"german", "Deutsch", "dialog_german.txt"}, {"spanish", "Espanol", "dialog_spanish.txt"},
                         {"schinese", "简体中文", "dialog_schinese.txt"}};
// Slot 11 (save11.bin). Builds before 2026-11-13 used slot 10, which is BINDS_SLOT (settings.cpp), so a language change wiped the button bindings and a rebind reset the language;
// a 3 byte LG record still found in slot 10 is taken over once and written to slot 11 (the binds loader already ignores it). Save slot map: game.cpp saveRedo.
int langIndex = 0; static bool langLoaded = false;
static void langLoad() {
	if (langLoaded) return; langLoaded = true;
	size_t n = 0; uint8_t *d = plat_save_read(LANG_SLOT, &n);
	bool migrate = false;
	if (!d && (d = plat_save_read(LANG_SLOT_OLD, &n)) != nullptr) { if (n == 3 && d[0] == 'L' && d[1] == 'G') migrate = true; else { free(d); d = nullptr; } }
	bool saved = d && n == 3 && d[0] == 'L' && d[1] == 'G' && d[2] < LANG_COUNT;
	if (saved) langIndex = d[2];
	free(d);
	if (!saved || langIndex == LANG_ZH) langIndex = langAvailable(LANG_ZH) ? LANG_ZH : 0;
	if (migrate) { uint8_t b[3] = {'L', 'G', (uint8_t)langIndex}; plat_save_write(LANG_SLOT, b, 3); } // quietly: this runs while the dialog loads; a failure only means slot 10 is read again next boot
}
void langSave() { uint8_t b[3] = {'L', 'G', (uint8_t)langIndex}; saveWrite(LANG_SLOT, b, 3); }
const char *dialogPath() { langLoad(); return LANGS[langIndex].file; }
bool langAvailable(int i) {
	if (i == 0) return true;
	if (i < 0 || i >= LANG_COUNT) return false;
	if (i == LANG_ZH && glyphsHi.empty()) return false; // font not loaded yet: do not cache a false answer
	static int8_t cached[LANG_COUNT] = {}; // 0 unknown, 1 available, -1 missing
	if (cached[i]) return cached[i] > 0;
	bool ok = true;
	if (i == LANG_ZH) ok = glyphFor(U'中') != nullptr;
	else ok = plat_asset_exists(LANGS[i].file);
	cached[i] = ok ? 1 : -1;
	return ok;
}
const char *fitLabel(int i) {
	static const char *const en[] = {"Fill backdrop", "Stretch", "As is", "Crop"};
	static const char *const zh[] = {"背景", "全屏", "原大小", "等比放大"};
	return langIndex == LANG_ZH ? zh[i] : en[i];
}
const char *gradeOptionLabel() { // port option: the colour grade row
	static const char *const l[LANG_COUNT] = {"Colour grade", "Gradação de cor", "Étalonnage", "Colore", "Farbkorrektur", "Color", "色彩调整"};
	langLoad(); return l[langIndex];
}
const char *ambientOptionLabel() { // port option: the ambient light row
	static const char *const l[LANG_COUNT] = {"Ambient light", "Luz ambiente", "Lumière ambiante", "Luce ambientale", "Umgebungslicht", "Luz ambiental", "环境光"};
	langLoad(); return l[langIndex];
}
const char *bloomOptionLabel() { // port option: the bloom row
	static const char *const l[LANG_COUNT] = {"Bloom glow", "Brilho (bloom)", "Halo (bloom)", "Bagliore (bloom)", "Bloom-Leuchten", "Resplandor (bloom)", "发光"};
	langLoad(); return l[langIndex];
}
const char *distortOptionLabel() { // port option: the distortion row
	static const char *const l[LANG_COUNT] = {"Distortion / shockwaves", "Distorção / ondas de choque", "Distorsion / ondes de choc", "Distorsione / onde d'urto", "Verzerrung / Schockwellen", "Distorsión / ondas de choque", "扭曲与冲击波"};
	langLoad(); return l[langIndex];
}
const char *dustOptionLabel() { // port option: the dust outline row
	static const char *const l[LANG_COUNT] = {"Dust outlines", "Contorno da poeira", "Contours de poussière", "Contorni della polvere", "Staubränder", "Contornos de polvo", "灰尘边缘"};
	langLoad(); return l[langIndex];
}
const char *mountainBlurOptionLabel() { // port option: the mountain blur row
	static const char *const l[LANG_COUNT] = {"Mountain blur", "Desfoque da montanha", "Flou de la montagne", "Sfocatura della montagna", "Berg-Weichzeichner", "Desenfoque de montaña", "远山虚化"};
	langLoad(); return l[langIndex];
}
const char *shadowsOptionLabel() { // port option: the light shadow row
	static const char *const l[LANG_COUNT] = {"Light shadows", "Sombras das luzes", "Ombres des lumières", "Ombre delle luci", "Lichtschatten", "Sombras de las luces", "光线阴影"};
	langLoad(); return l[langIndex];
}
const char *fxModeLabel(int mode) { // port option values of a pass with an Approximate mode (0 Off is the original "options_off")
	static const char *const a[LANG_COUNT] = {"Approximate", "Aproximada", "Approximatif", "Approssimato", "Angenähert", "Aproximado", "简化"};
	static const char *const o[LANG_COUNT] = {"Original", "Original", "Original", "Originale", "Original", "Original", "原始"};
	langLoad(); return mode == 1 ? a[langIndex] : o[langIndex];
}
const char *minimapOptionLabel() { // port option, no original dialog key: one label per entry of LANGS
	static const char *const l[LANG_COUNT] = {"Bottom screen map", "Mapa na tela inferior", "Carte sur l'écran inférieur", "Mappa sullo schermo inferiore", "Karte auf unterem Bildschirm", "Mapa en la pantalla inferior", "下屏地图"};
	langLoad(); return l[langIndex];
}
std::string miniDlgFile; bool miniDlgTried = false;
 // cutscenes/effects.cpp: drops every cached dialog file after the language changed (Settings.Language -> ReloadMenus)
const char *dlgShownKey = nullptr; // cutscene whose dialogue already ran (cleared once the cutscene is over)

static const char *cutsceneDialogKey() {
	if (ascendCs) return ascendKey.c_str();
	if (csBadeline && roomIs(2, "3")) return "CH2_BADELINE_INTRO";
	switch (csNpc) {
	case CS_LOBBY: return "CH3_OSHIRO_FRONT_DESK";
	case CS_HALL1: return "CH3_OSHIRO_HALLWAY_A";
	case CS_HALL2: return "CH3_OSHIRO_HALLWAY_B";
	case CS_CLUTTER0: return "CH3_OSHIRO_CLUTTER0";
	case CS_CLUTTER1: return "CH3_OSHIRO_CLUTTER1";
	case CS_CLUTTER2: return "CH3_OSHIRO_CLUTTER2";
	case CS_CLUTTER3: return "CH3_OSHIRO_CLUTTER_ENDING";
	case CS_THEOESC: return "CH3_THEO_ESCAPING";
	case CS_BREAKDOWN: return "CH3_OSHIRO_BREAKDOWN";
	case CS_SUITE: return "CH3_OSHIRO_SUITE";
	case CS_ROOF: return "CH3_OSHIRO_START_CHASE";
	case CS_GRANNY: return "CH4_GRANNY_1";
	case CS_THEOMIRROR: return "CH5_THEO_MIRROR";
	case CS_GRANNY09OUT: return goutStage >= 5 ? "APP_OLDLADY_A" : nullptr;
	}
	return nullptr;
}
static void startCutsceneSkip() { // same as choosing "Skip Cutscene" in the pause menu
	auto &pm = pauseMenu;
	// Level.SkipCutscene: every Textbox is removed at once (its coroutine, pending {trigger} events and the dialogue sounds go with it); only the OnEnd runs afterwards
	tb.active = false; tbCsOwned = false; tbTrig = -1; tbEventDone = false; tbEvents.clear(); tbTrigSilent = false;
	game_log("skip cutscene"); pm.skipCount = 0;
	pm.resumeAt = (csEnd2 && roomIs(2, "13")) ? SKIP_END_AT + 1 : (csSuite ? SKIP_RESUME_AT + 3 : SKIP_RESUME_AT);
}
// Input.MenuConfirm / MenuCancel / MenuUp / MenuDown .Pressed for the cutscene pages (Selfie, poem, memo): edges of the live input, updated once per frame in dialogTick
CsMenuIn csMenuIn;
// Returns true while a textbox owns the frame.
bool dialogTick(const Input &live) {
	csMenuIn.update(live);
	if (tb.active) {
		if (tb.phase == Textbox::EVENT) { if (tbEventDone) { tbEventDone = false; tb.phase = Textbox::TYPE; } else return false; } // a script event runs with the box closed
		if (textboxUpdate(live) && !tbCsOwned) startCutsceneSkip();
		return true;
	}
	if (!cutsceneAvailable()) { dlgShownKey = nullptr; return false; }
	const char *key = cutsceneDialogKey();
	if (key && key != dlgShownKey && !trans.active && freezeTimer <= 0 && csPending == 0 && !player.dead && pauseMenu.skipCount < 0) {
		dlgShownKey = key;
		if (dialogLoad(key)) return true;
	}
	return false;
}

// ------------------------------------------------------------------ pause menu
         static void openOptionsFromPause();
// Level.Pause: Resume, Skip Cutscene (InCutscene) or Retry, Options, Save & Quit, a gap, Restart Chapter, Return to Map (only once the Prologue is completed), labelled from menu_pause_*.
// The first entries keep the indices the TAS playback relies on (1 = Skip Cutscene / Retry).
enum { PE_RESUME, PE_SKIP, PE_RETRY, PE_OPTIONS, PE_SAVEQUIT, PE_RESTART, PE_RETURN, PE_ASSIST, PE_VARIANT };
static bool pauseReturnAvailable() { return prof.area[0].completed != 0; } // SaveData.Areas[0].Modes[0].Completed (|| DebugMode || CheatMode)
static int pauseEntryId(int i) { // Level.Pause: Skip Cutscene while InCutscene / SkippingCutscene, Retry only otherwise
	int ids[10], n = 0;
	ids[n++] = PE_RESUME; ids[n++] = cutsceneAvailable() ? PE_SKIP : PE_RETRY; if (prof.assistMode) ids[n++] = PE_ASSIST; if (prof.variantMode) ids[n++] = PE_VARIANT; ids[n++] = PE_OPTIONS; ids[n++] = PE_SAVEQUIT; ids[n++] = PE_RESTART; if (pauseReturnAvailable()) ids[n++] = PE_RETURN;
	return i >= 0 && i < n ? ids[i] : PE_RESUME;
}
int pauseEntryCount() { return 5 + (pauseReturnAvailable() ? 1 : 0) + (prof.assistMode ? 1 : 0) + (prof.variantMode ? 1 : 0); } // Level.Pause: menu_pause_assist / menu_pause_variant (!minimal)
bool pauseEntryDisabled(int i) { // Level.Pause item.Disabled: TextMenu.MoveSelection skips it and it is drawn DarkSlateGray
	switch (pauseEntryId(i)) {
	case PE_RETRY: return !levelCanRetry || (!player.dead && !player.canRetry()) || levelFrozen || cassHold != 0 || sess.completed; // cassHold: Cassette.CollectRoutine's Level.Frozen
	case PE_SAVEQUIT: return levelSaveQuitDisabled || (!player.dead && player.state == StReflectionFall); // State 18
	default: return false;
	}
}
static std::string pauseLabel(int i) {
	static const char *keys[] = {"menu_pause_resume", "menu_pause_skip_cutscene", "menu_pause_retry", "menu_pause_options", "menu_pause_savequit", "menu_pause_restartarea", "menu_pause_return", "menu_pause_assist", "menu_pause_variant"};
	return dialogClean(keys[pauseEntryId(i)]);
}
static void pauseGiveUp(bool restart) { // GiveUp -> Continue: Session.InArea = false, then LevelExit Restart (a new Session of the area) / GiveUp (the Overworld)
	pauseMenu.sub = 0; pauseMenu.on = false; pauseMenu.giveUp = restart ? 1 : 2;
	giveUpStart(restart); // Session.InArea = false; Audio.SetMusic(null); DoScreenWipe(false, ...) (+ HiresSnow for the return): hud.cpp
}
void giveUpFinish(bool restart) { // LevelExit(Restart) -> LevelLoader(Session.Restart()) / LevelExit(GiveUp) -> the Overworld
	pauseMenu.giveUp = 0;
	if (restart) { resumeClear(); profileSave(); OldStatsSnap keepOld = sess.oldStats; bool keepC = sess.unlockedCSide; game_set_start(mapIndex, nullptr); game_reset(); sess.oldStats = keepOld; sess.unlockedCSide = keepC; game_debug_play(); } // Session.Restart keeps OldStats and UnlockedCSide
	else returnToMap();
}
void pauseGiveUpHook(bool restart) { pauseGiveUp(restart); }
void pauseSelect() {
	switch (pauseEntryId(pauseMenu.index)) {
	case PE_SKIP: startCutsceneSkip(); break;
	case PE_RETRY: if (!player.dead) { game_log("retry"); player.die("retry", false, 0.f, 0.f, true, true); } break; // Die, evenIfInvincible
	case PE_OPTIONS: openOptionsFromPause(); break;
	case PE_ASSIST: pauseMenu.on = true; assistMenuOpen(false); break;
	case PE_VARIANT: pauseMenu.on = true; assistMenuOpen(true); break;
	case PE_SAVEQUIT: if (!player.dead) { pauseMenu.on = false; tas.active = false; resumeSaveAndQuit(); } break; // a TAS ends here: the replay leaves the level
	case PE_RESTART: pauseMenu.sub = 1; pauseMenu.subIndex = 0; pauseMenu.on = true; break;
	case PE_RETURN: pauseMenu.sub = 2; pauseMenu.subIndex = 0; pauseMenu.on = true; break;
	default: break;
	}
}

// ------------------------------------------------------------------ title / file select / chapter select / options / complete
// OuiTitleScreen -> OuiMainMenu (Climb, Options, Exit) -> OuiFileSelect (3 slots, OuiFileNaming) -> OuiChapterSelect (chapter panel with
// the A/B/C sides, per-side progress from the profile) -> level. LevelExit.Complete shows the AreaComplete stats screen.
float uiTime = 0;
 // map index per side (A, B, C), -1 = none
const ChapterInfo chapters[] = {
	{"Prologue", {0, -1, -1}}, {"Forsaken City", {1, 10, 15}}, {"Old Site", {2, 11, 16}}, {"Celestial Resort", {3, 12, 17}},
	{"Golden Ridge", {4, 13, 18}}, {"Mirror Temple", {5, 8, 19}}, {"Reflection", {6, 9, 20}}, {"The Summit", {7, 14, 21}},
	{"Epilogue", {22, -1, -1}}, {"Core", {23, 24, 25}}, {"Farewell", {26, -1, -1}}};
static int bindIndex = 0, bindCapture = 0; // UI_BINDS cursor / waiting for a button
int selChap = 1, selSide = 0, nameCursor = 0, nameCol = 0, nameRow = 0, optIndex = 0, delConfirm = -1, filesIndex = 0;
static char nameBuf[17] = "MADELINE";
Profile slotPreview[PROF_SLOTS]; bool slotUsed[PROF_SLOTS];
AreaSave completeStats; static SessionStats completeSess; static int completeMap = 0; static float completeT = 0; static bool completeNewBest = false;
int chapterOfMap(int mapIdx) { for (int c = 0; c < chapterCount; c++) for (int s = 0; s < 3; s++) if (chapters[c].side[s] == mapIdx) return c; return 1; }
void registerPoemEntryForMap() { // HeartGem.RegisterAsCollected -> SaveData.RegisterPoemEntry(PoemID)
	int c = chapterOfMap(mapIndex), side = -1; for (int s2 = 0; s2 < 3; s2++) if (chapters[c].side[s2] == mapIndex) side = s2;
	if (side < 0 || side > 1 || c < 1 || c > 9 || c == 8) return;
	int id = (c - 1 - (c == 9 ? 1 : 0)) * 2 + side; // 1..7 -> 0..13, Core (9) -> 14/15
	for (int i = 0; i < PROF_POEMS; i++) { if (prof.poem[i] == id + 1) return; if (!prof.poem[i]) { prof.poem[i] = (uint8_t)(id + 1); return; } }
}
bool testUnlockAll = false; // PlayMode.Debug / SaveData.CheatMode stand-in: the Start+L test shortcut OR the saved CheatMode
bool testShortcutUnlock = false; // Start+L test shortcut
void cheatRefresh() { testUnlockAll = testShortcutUnlock || prof.meta.cheatMode; }
bool completeAdvance = false; // Session.ShouldAdvance: the completed chapter unlocked the next one
static bool chapterUnlocked(int c) { return testUnlockAll || c <= prof.mapUnlocked || c == 0; } // sequential unlock by completion (LevelSetStats.UnlockedAreas)
static const char *sideLetter(int s) { return s == 0 ? "A" : s == 1 ? "B" : "C"; }
static bool sideAvailable(int c, int s) { // B-Sides need the crystal heart of the A-side, C-Sides the B-side heart (Overworld.OuiChapterPanel)
	if (chapters[c].side[s] < 0) return false;
	if (s == 0 || testUnlockAll) return true;
	return areaSave(chapters[c].side[s - 1]).heart != 0 || areaSave(chapters[c].side[s - 1]).completed >= 2;
}
void refreshSlots() { for (int i = 0; i < PROF_SLOTS; i++) slotUsed[i] = profileSlotExists(i, &slotPreview[i]); }

bool hudBottom = false; // the gameplay counters are drawn on the bottom screen (hud.cpp game_render_bottom)
  HiresSnow *lvlSnow = nullptr; bool completeNoSpotlight = false; // Level.HiresSnow; Level.CompleteArea(spotlightWipe: false)
// LEGACY_MENUS keeps the old flat title menu (UI_TITLE below, from before the Overworld port) reachable: build with EXTRA=-DLEGACY_MENUS
void backToTitle(int startMode) {
#ifdef LEGACY_MENUS
	uiMode = UI_TITLE; uiIndex = 0;
#else
	overworldBegin(startMode, false);
#endif
}
   // splash.cpp
     // pico8.cpp
void game_ui_begin() {
	settingsLoad();
	uiPrev.a = uiPrev.b = uiPrev.u = uiPrev.d = true;
#ifdef LEGACY_MENUS
	uiMode = UI_TITLE; uiIndex = 0;
#else
	static bool splashShown = false;
#ifndef NO_BOOT_SPLASH   // GameLoader.IntroRoutine; build with EXTRA=-DNO_BOOT_SPLASH to skip it (the confirm button skips it at run time)
	if (!splashShown) { splashShown = true; splashBegin(); } else // GameLoader.IntroRoutine: the intro screens, first boot only
#endif
	overworldBegin(0 /*SM_TITLESCREEN*/, false);
#endif
}
bool game_quit_requested() { return uiQuit; }
static void resumeDebug(int mode);
void game_debug_ui(int mode, const char *key) {
	uiMode = mode == 2 ? UI_SELECT : UI_PLAY; uiIndex = 0; if (mode == 1) overworldBegin(0 /*SM_TITLESCREEN*/, false);
	if (mode == 3 && key) dialogLoad(key);
	if (mode == 7 || mode == 8) resumeDebug(mode); // test hooks: the pause menu's Save & Quit / the file select's Continue (resume.cpp)
	if (mode == 6) { prof.lastArea = (uint8_t)(key ? atoi(key) : 1); prof.lastMode = 0; overworldBegin(100 /* SM_CHAPTER_SELECT */, true); } // test hook: the chapter select with everything unlocked, on the given area
	if (mode == 9) { int idx = key ? atoi(key) : 1; selChap = chapterOfMap(idx); selSide = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[selChap].side[s2] == idx) selSide = s2; levelEnterBegin(idx, selSide, true); } // test hook: the LevelEnter scene (levelenter.cpp) of a map index
	if (mode == 10) { pico8Unlock(); p8Begin(); } // test hook: the PICO-8 Emulator scene (pico8.cpp)
	if (mode == 4) { refreshSlots(); uiMode = UI_FILES; filesIndex = profSlot; delConfirm = -1; } // test hook: the file select (after `ui 1`)
}
     // levelenter.cpp
void beginChapterNow() {
	int idx = chapters[selChap].side[selSide];
	startCheckpoint = nextStartCheckpoint; nextStartCheckpoint.clear();
	startMapIdx = idx; startRoom = !startCheckpoint.empty() ? startCheckpoint : idx == 7 ? "a-00" : "";
	if (hasPendingResume) { startMapIdx = pendingResume.mapIdx; startCheckpoint = pendingResume.startCheckpoint; startRoom = pendingResume.level; resumeSpawnValid = true; resumeSpawnX = pendingResume.respawnX; resumeSpawnY = pendingResume.respawnY; } // LevelEnter.Go(CurrentSession, fromSaveData: true) // a checkpoint start loads the checkpoint's level (Session.Level) // the Summit intro room (a-00-intro) is a fall into nothing here; start on the first ledge
	game_reset();
	pauseMenu.on = false; pauseMenu.skipCount = -1; tb.active = false; dlgShownKey = nullptr;
	uiMode = UI_PLAY;
	resumeChapterRunning = true; // StartSession: CurrentSession is live until the chapter completes or is given up
}
static void resumeDebug(int mode) {
	if (mode == 7) resumeSaveAndQuit();
	else { ResumeSnap rs; if (resumeRead(profSlot, rs)) { pendingResume = rs; hasPendingResume = true; selChap = chapterOfMap(rs.mapIdx); selSide = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[selChap].side[s2] == rs.mapIdx) selSide = s2; beginChapterNow(); } }
}
void beginChapter() {
	bool fresh = nextStartCheckpoint.empty() && !hasPendingResume; // !fromSaveData && session.StartedFromBeginning
	if (chapters[selChap].side[selSide] == 7 && selSide == 0 && fresh) { summitVignetteBegin(); return; } // LevelEnter: StartedFromBeginning + Area 7 Normal -> SummitVignette
	if (levelEnterBegin(chapters[selChap].side[selSide], selSide, fresh)) return; // IntroVignette / CoreVignette / Postcard / BSideTitle (levelenter.cpp)
	beginChapterNow();
}
 // chapterselect.cpp
static void completeAreaBegin(bool fullClear, int chapter, int side); // complete.cpp (glue below)
 // credits_flight.cpp
// Level.CompleteArea: commits the session to the profile and shows the AreaComplete screen (exits to the chapter select).
static bool completeFullClearPending = false; static int completeChapterPending = 0, completeSidePending = 0;
void levelRegisterCompletion() { // Level.RegisterAreaComplete (the following berries are collected by the caller): SaveData.RegisterCompletion
	if (tas.active || uiMode != UI_PLAY || sess.completed) return;
	sess.completed = true;
	AreaSave &a = areaSave(); AreaExtra &x = prof.extra[mapIndex % PROF_AREAS];
	int c = chapterOfMap(mapIndex), side = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[c].side[s2] == mapIndex) side = s2;
	completeNewBest = a.completed == 0 || sess.time < a.bestTime;
	// SaveData.RegisterCompletion: the best stats only count a run StartedFromBeginning
	if (sess.grabbedGolden) a.bestDeaths = 0;
	if (sessStartedFromBeginning) {
	x.singleRunCompleted = 1;
	if (a.bestTime == 0 || (uint32_t)sess.deaths < a.bestDeaths) a.bestDeaths = sess.deaths;
	{ uint16_t &bd = prof.totals.bestDashes[mapIndex % PROF_AREAS]; if (a.bestTime == 0 || sess.dashes < (int)bd) bd = (uint16_t)std::min(sess.dashes, 65535); } // AreaModeStats.BestDashes
	if (a.bestTime == 0 || sess.time < a.bestTime) { if (a.bestTime > 0) sess.beatBestTime = true; a.bestTime = sess.time; } // BeatBestTime
	}
	// Session.FullClear: Normal mode, cassette, heart and every (non golden) strawberry; chapter 7 also needs all summit gems
	int found = 0; for (uint32_t b : sess.berries) { bool gold = false; for (int g = 0; g < a.nGolden; g++) if (a.goldens[g] == b) gold = true; if (!gold) found++; }
	bool fullClear = side == 0 && sess.cassette && sess.heart && found >= modeTotalStrawberries(c, 0) && (c != 7 || sess.summitGems == 0x3F); // Session.FullClear: Session.HasAllSummitGems (this run's gems)
	if (fullClear && sessStartedFromBeginning) { x.fullClear = 1; if (x.bestFullClearTime == 0 || sess.time < x.bestFullClearTime) x.bestFullClearTime = sess.time; }
	if (a.completed < 1) a.completed = 1;
	if (sess.heart) a.heart = 1;
	resumeClear(); // RegisterCompletion: Session.InArea = false
	completeAdvance = false;
	if (c + 1 > prof.mapUnlocked && c + 1 < chapterCount) { prof.mapUnlocked = c + 1; completeAdvance = true; }
	profileSave();
	completeStats = a; completeSess = sess; completeMap = mapIndex; completeT = 0;
	completeFullClearPending = fullClear; completeChapterPending = c; completeSidePending = side;
}
 ScreenWipe *completeWipe = nullptr; // Level.Wipe while the spotlight closes
void levelComplete() { // Level.CompleteArea: RegisterAreaComplete (no-op when a HeartGem already did it), then the wipe / LevelExit
	if (tas.active || uiMode != UI_PLAY || completeWipe) return;
	levelRegisterCompletion();
	bool fullClear = completeFullClearPending; int c = completeChapterPending, side = completeSidePending;
#ifdef LEGACY_MENUS
	uiMode = UI_COMPLETE; uiIndex = 0; uiPrev.a = true;
#else
	completeAreaBegin(fullClear, c, side); // CompleteArea: SpotlightWipe -> LevelExit(Completed) -> AreaComplete
#endif
	game_log("chapter complete");
}
void returnToMap() { // Pause menu "Return to Map": the Overworld opens on the chapter panel of this chapter (StartMode.AreaQuit)
	selChap = chapterOfMap(mapIndex); selSide = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[selChap].side[s2] == mapIndex) selSide = s2;
	prof.lastArea = (uint8_t)selChap; prof.lastMode = (uint8_t)selSide;
	resumeClear(); // the chapter is given up: Session.InArea = false
	profileSave();
#ifdef LEGACY_MENUS
	uiMode = UI_SELECT;
#else
	overworldBegin(3 /* SM_AREA_QUIT */, false);
#endif
}
bool pauseOptionsOpen() { return pauseFromGame; } // a TAS drives the options screens it opened from the pause menu (update.cpp)
static void openOptionsFromPause() { pauseFromGame = true; pauseMenu.on = false; uiMode = UI_OPTIONS; optIndex = 0; }
static const char nameRows[5][14] = {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789.-_"};

static void pauseFxOpen() { // the Effects rows of MenuOptions.Create (menuEffectsAdd) in a menu of their own; B leaves it (settings already applied), saved on leaving
	delete pauseFxMenu; pauseFxMenu = new TextMenu();
	pauseFxMenu->Add(new TextMenu::Header(langIndex == LANG_ZH ? "特效" : "Effects"));
	menuEffectsAdd(pauseFxMenu);
	pauseFxMenu->OnCancel = []() { Audio::Play("event:/ui/main/button_back", 0.f, 0.f); settingsSave(); uiMode = UI_OPTIONS; };
}
static void completeSceneUpdate(); static void completeSceneRender(); static void completeWipeRender();  void uiUpdate(const Input &in) {
	bool a = in.jump || in.jump2, b = in.dash || in.dash2;
	bool aN = a && !uiPrev.a, bN = b && !uiPrev.b, uN = in.up && !uiPrev.u, dN = in.down && !uiPrev.d;
	bool lN = in.left && !uiPrev.l, rN = in.right && !uiPrev.r, gN = in.grab && !uiPrev.g;
	uiPrev.a = a; uiPrev.b = b; uiPrev.u = in.up; uiPrev.d = in.down; uiPrev.l = in.left; uiPrev.r = in.right; uiPrev.g = in.grab;
	uiTime += RAW_DT;
	// VirtualButton repeat for the menu directions (SetRepeat(0.4, 0.1)): Pressed = the edge, or Repeating
	static struct { float counter = 0; bool rep = false; } rep[4];
	bool heldDir[4] = {in.up, in.down, in.left, in.right}, edgeDir[4] = {uN, dN, lN, rN}, pressedDir[4];
	for (int i = 0; i < 4; i++) {
		if (!heldDir[i] && !edgeDir[i]) { rep[i].rep = false; rep[i].counter = 0; }
		else {
			rep[i].rep = false;
			if (rep[i].counter == 0) rep[i].counter = 0.4f;
			else if ((rep[i].counter -= RAW_DT) <= 0) { rep[i].rep = true; rep[i].counter = 0.1f; }
		}
		pressedDir[i] = edgeDir[i] || rep[i].rep;
	}
	switch (uiMode) {
	case UI_OVERWORLD: { static bool prevStart = false; bool startN = in.start && !prevStart; prevStart = in.start; owIn = {aN, bN, pressedDir[0], pressedDir[1], pressedDir[2], pressedDir[3], gN, rep[0].rep, rep[1].rep, startN, a, (float)((int)in.right - (int)in.left), (float)((int)in.down - (int)in.up)}; } overworldUpdate(); break;
	case UI_LEVELENTER: { static bool prevStartLe = false; bool startN = in.start && !prevStartLe; prevStartLe = in.start; owIn = {aN, bN, pressedDir[0], pressedDir[1], pressedDir[2], pressedDir[3], gN, rep[0].rep, rep[1].rep, startN, a, (float)((int)in.right - (int)in.left), (float)((int)in.down - (int)in.up)}; levelEnterUpdate(); break; }
	case UI_SUMMITVIGNETTE: owIn = {aN, bN, pressedDir[0], pressedDir[1], pressedDir[2], pressedDir[3], gN, rep[0].rep, rep[1].rep, false, a, (float)((int)in.right - (int)in.left), (float)((int)in.down - (int)in.up)}; summitVignetteUpdate(); break;
	case UI_REFLFALL: reflFallUpdate(); break; // OverworldReflectionsFall scene (reflfall.cpp)
	case UI_SPLASH: splashUpdate(aN); break; // GameLoader intro (splash.cpp)
	case UI_PICO8: p8Update(in); break; // Celeste.Pico8.Emulator (pico8.cpp)
	case UI_AREACOMPLETE: { // AreaComplete scene
		owIn = {aN, bN, pressedDir[0], pressedDir[1], pressedDir[2], pressedDir[3], gN, rep[0].rep, rep[1].rep, false, a, (float)((int)in.right - (int)in.left), (float)((int)in.down - (int)in.up)};
		completeSceneUpdate();
	} break;
	case UI_TITLE: {
		int n = 3;
		if (dN) uiIndex = (uiIndex + 1) % n;
		if (uN) uiIndex = (uiIndex + n - 1) % n;
		if (aN) {
			if (uiIndex == 0) { refreshSlots(); uiMode = UI_FILES; filesIndex = profSlot; delConfirm = -1; }
			else if (uiIndex == 1) { if (!profLoaded) profileLoad(0); uiMode = UI_OPTIONS; optIndex = 0; }
			else uiQuit = true;
		}
		break;
	}
	case UI_FILES: {
		if (delConfirm >= 0) { // delete confirmation (OuiFileSelectSlot: "Delete this file?")
			if (lN || rN || uN || dN) uiIndex = !uiIndex;
			if (bN) delConfirm = -1;
			else if (aN) { if (uiIndex == 1) { profileDelete(delConfirm); refreshSlots(); } delConfirm = -1; }
			break;
		}
		if (dN) filesIndex = (filesIndex + 1) % PROF_SLOTS;
		if (uN) filesIndex = (filesIndex + PROF_SLOTS - 1) % PROF_SLOTS;
		if (bN) backToTitle(SM_MAINMENU); // OuiFileSelect cancel -> OuiMainMenu
		else if (gN && slotUsed[filesIndex]) { delConfirm = filesIndex; uiIndex = 0; }
		else if (aN) {
			if (slotUsed[filesIndex]) { profileLoad(filesIndex); uiMode = UI_SELECT; selChap = 1; selSide = 0; if (!chapterUnlocked(selChap)) selChap = 0; }
			else { snprintf(nameBuf, sizeof nameBuf, "MADELINE"); nameCursor = (int)strlen(nameBuf); nameRow = nameCol = 0; uiMode = UI_NAMING; }
		}
		break;
	}
	case UI_NAMING: { // OuiFileNaming: letter grid
		if (rN) nameCol = (nameCol + 1) % 14;
		if (lN) nameCol = (nameCol + 13) % 14;
		if (dN) nameRow = (nameRow + 1) % 6;
		if (uN) nameRow = (nameRow + 5) % 6;
		if (bN) { if (nameCursor > 0) nameBuf[--nameCursor] = 0; else uiMode = UI_FILES; }
		else if (aN) {
			if (nameRow < 5) { if (nameCol < 13 && nameCursor < 12) { nameBuf[nameCursor++] = nameRows[nameRow][nameCol]; nameBuf[nameCursor] = 0; } }
			else if (nameCol < 7) { if (nameCursor > 0) nameBuf[--nameCursor] = 0; } // backspace
			else if (nameCursor > 0) { // confirm: a fresh profile in the slot, then the chapter select
				profileReset(); profSlot = filesIndex; profLoaded = true; snprintf(prof.name, sizeof prof.name, "%.15s", nameBuf);
				profileSave(); refreshSlots(); selChap = 0; selSide = 0; uiMode = UI_SELECT;
			}
		}
		break;
	}
	case UI_OPTIONS: { // MenuOptions.Create (the entries that apply to the 3DS): Disable Flashes, Screenshake, Music / Sounds volume, Speedrun Clock, Grab Mode, Crouch Dash Mode, Controller Config, plus the port's top-screen fit and bottom-screen map
		const int n = 13;
		if (dN) optIndex = (optIndex + 1) % n;
		if (uN) optIndex = (optIndex + n - 1) % n;
		if (bN || (optIndex == 12 && aN)) { profileSave(); settingsSave(); uiIndex = 0; if (pauseFromGame) { pauseFromGame = false; uiMode = UI_PLAY; pauseMenu.on = true; } else backToTitle(SM_RETURN_FROM_OPTIONS); }
		else if (optIndex == 9 && aN) { uiMode = UI_BINDS; bindIndex = 0; bindCapture = 0; }
		else if (optIndex == 10 && aN) { uiMode = UI_FX; pauseFxOpen(); } // port-added Effects switches, the same TextMenu rows as Options > Video > Effects
		else if (lN || rN || aN) {
			int step = lN ? -1 : 1;
			if (optIndex == 0) settings.DisableFlashes = !settings.DisableFlashes;
			else if (optIndex == 1) settings.ScreenShake = (uint8_t)((settings.ScreenShake + 3 + step) % 3);
			else if (optIndex == 2) { int v = (int)settings.MusicVolume + (aN ? 1 : step); if (aN && v > 10) v = 0; settings.MusicVolume = (uint8_t)(v < 0 ? 0 : v > 10 ? 10 : v); settingsApplyVolumes(); } // Slider 0..10
			else if (optIndex == 3) { int v = (int)settings.SFXVolume + (aN ? 1 : step); if (aN && v > 10) v = 0; settings.SFXVolume = (uint8_t)(v < 0 ? 0 : v > 10 ? 10 : v); settingsApplyVolumes(); Audio::Play("event:/ui/main/button_select"); }
			else if (optIndex == 4) settings.SpeedrunClock = (uint8_t)((settings.SpeedrunClock + 3 + step) % 3);
			else if (optIndex == 5) { settings.GrabMode = (uint8_t)((settings.GrabMode + 3 + step) % 3); grabToggle = false; } // Input.ResetGrab
			else if (optIndex == 6) settings.CrouchDashMode = (uint8_t)(!settings.CrouchDashMode);
			else if (optIndex == 7) settings.ScreenFit = (uint8_t)((settings.ScreenFit + 4 + step) % 4); // Backdrop -> Stretch -> As is -> Crop
			else if (optIndex == 8) settings.HideMinimap = !settings.HideMinimap;
			else if (optIndex == 11) game_set_render_60fps(aN ? !game_render_60fps() : rN);
		}
		break;
	}
	case UI_FX: { // owIn from this frame edges, as fileErrorUpdate; the settings change live (fxPassOn is read every frame)
		owIn = {aN, bN, pressedDir[0], pressedDir[1], pressedDir[2], pressedDir[3], false, rep[0].rep, rep[1].rep, false, a, 0.f, 0.f};
		if (pauseFxMenu) pauseFxMenu->update();
		break;
	}
	case UI_BINDS: { // ButtonConfigUI: A adds a button to the selected action, Y clears its buttons (then adds one), B / Start cancels a capture; Reset restores the defaults
		bindsLoad();
		const int n = BA_COUNT + 2; // actions, Reset All to Defaults, Back
		if (bindCapture) {
			uint32_t d = in.rawDown & ~(uint32_t)(BTN_START | BTN_SELECT);
			if (in.rawDown & BTN_START) { bindCapture = 0; bindsSave(); }
			else if (d) { // add the first pressed button: it leaves every other action (a button maps to one action)
				uint32_t one = d & (~d + 1); for (int k = 0; k < BA_COUNT; k++) if (k != bindIndex) { uint32_t m = bindMask[k] & ~one; if (m) bindMask[k] = m; }
				bindMask[bindIndex] |= one; bindCapture = 0; bindsSave();
			}
			break;
		}
		if (dN) bindIndex = (bindIndex + 1) % n;
		if (uN) bindIndex = (bindIndex + n - 1) % n;
		if (bN || (bindIndex == BA_COUNT + 1 && aN)) { uiMode = UI_OPTIONS; }
		else if (bindIndex == BA_COUNT && aN) { bindsReset(); bindsSave(); }
		else if (bindIndex < BA_COUNT && aN) bindCapture = 1;
		else if (bindIndex < BA_COUNT && (in.rawDown & BTN_Y)) { bindMask[bindIndex] = 0; bindCapture = 1; } // clear, then add one (each action requires 1 bind)
		break;
	}
	case UI_SELECT: { // OuiChapterSelect + OuiChapterPanel
		if (dN) { do selChap = (selChap + 1) % chapterCount; while (!chapterUnlocked(selChap)); selSide = 0; }
		if (uN) { do selChap = (selChap + chapterCount - 1) % chapterCount; while (!chapterUnlocked(selChap)); selSide = 0; }
		if (rN) for (int s = selSide + 1; s < 3; s++) if (sideAvailable(selChap, s)) { selSide = s; break; }
		if (lN) for (int s = selSide - 1; s >= 0; s--) if (sideAvailable(selChap, s)) { selSide = s; break; }
		if (bN) { // OuiChapterSelect cancel -> OuiMainMenu
#ifdef LEGACY_MENUS
			uiMode = UI_FILES; refreshSlots(); filesIndex = profSlot;
#else
			overworldBegin(SM_MAINMENU);
#endif
		} else if (gN) { uiMode = UI_JOURNAL; journalPage = 0; }
		else if (aN && chapterUnlocked(selChap)) beginChapter();
		break;
	}
	case UI_JOURNAL: { // OuiJournal: Progress / Deaths / Speedrun pages
		if (rN) journalPage = (journalPage + 1) % 3;
		if (lN) journalPage = (journalPage + 2) % 3;
		if (bN) {
#ifdef LEGACY_MENUS
			uiMode = UI_SELECT;
#else
			overworldBegin(100 /* SM_CHAPTER_SELECT */, false);
#endif
		}
		break;
	}
	case UI_COMPLETE: {
		completeT += RAW_DT;
		if (aN && completeT > 1.5f) {
			{ // AreaComplete: Area 7 A-side confirm loads Level "credits-summit" (CS07_Credits) - not ported (ROADMAP.md), so chapter 7 returns to the chapter select like the others
				selChap = chapterOfMap(completeMap); selSide = 0; for (int s = 0; s < 3; s++) if (chapters[selChap].side[s] == completeMap) selSide = s;
				prof.lastArea = (uint8_t)selChap; prof.lastMode = (uint8_t)selSide;
#ifdef LEGACY_MENUS
				uiMode = UI_SELECT;
#else
				overworldBegin(2 /* SM_AREA_COMPLETE */, false);
#endif
			}
		}
		break;
	}
	}
}

static void drawPanel(float x, float y, float w, float h) { rect(x - 1, y - 1, w + 2, h + 2, 0x000000FF); rect(x, y, w, h, 0x1E1A30FF); }
static void statLine(float x, float y, const char *label, const char *val, uint32_t col = 0xFFFFFFFF) {
	drawText(label, x, y, 0.18f, 0xB8B8C8FF); drawText(val, x + 74, y, 0.18f, col);
}
void uiRender() {
	if (uiMode == UI_OVERWORLD) { overworldRender(); return; }
	if (uiMode == UI_AREACOMPLETE) { rect(0, 0, VIEW_W, VIEW_H, 0x000000FF); completeSceneRender(); return; }
	if (uiMode == UI_SUMMITVIGNETTE) { rect(0, 0, VIEW_W, VIEW_H, 0x000000FF); summitVignetteRender(); return; }
	if (uiMode == UI_LEVELENTER) { rect(0, 0, VIEW_W, VIEW_H, 0x000000FF); levelEnterRender(); return; }
	if (uiMode == UI_REFLFALL) { reflFallRender(); return; }
	if (uiMode == UI_SPLASH) { rect(0, 0, VIEW_W, VIEW_H, 0x000000FF); splashRender(); plat_stereo_layer(STEREO_CARD); return; }
	if (uiMode == UI_PICO8) { p8Render(); return; }
	rect(0, 0, VIEW_W, VIEW_H, 0x0F0B1EFF);
	char buf[96];
	switch (uiMode) {
	case UI_TITLE: {
		drawTextC("CELESTE", VIEW_W / 2.0f + 1, 31, 0.62f, 0x000000FF);
		drawTextC("CELESTE", VIEW_W / 2.0f, 30, 0.62f, 0xFFFFFFFF);
		const char *items[3] = {"Climb", "Options", "Exit"};
		for (int i = 0; i < 3; i++) {
			uint32_t col = i == uiIndex ? 0xFFD34AFF : 0xB8B8C8FF;
			drawTextC(items[i], VIEW_W / 2.0f, 92 + i * 22, 0.3f, col);
			if (i == uiIndex) drawText(">", VIEW_W / 2.0f - textWidth(items[i], 0.3f) / 2 - 14, 92 + i * 22, 0.3f, col);
		}
		drawTextC("A select", VIEW_W / 2.0f, 160, 0.17f, 0x9090A8FF);
		break;
	}
	case UI_FILES: {
		drawTextC("Select a file", VIEW_W / 2.0f, 6, 0.26f, 0xFFFFFFFF);
		for (int i = 0; i < PROF_SLOTS; i++) {
			float y = 30 + i * 46; bool sel = i == filesIndex;
			drawPanel(30, y, 260, 40);
			if (sel) rect(30, y, 3, 40, 0xFFD34AFF);
			if (slotUsed[i]) {
				const Profile &p = slotPreview[i]; char t[32]; fmtTime(p.time, t, sizeof t);
				drawText(p.name, 42, y + 4, 0.26f, sel ? 0xFFD34AFF : 0xFFFFFFFF);
				snprintf(buf, sizeof buf, "%d berries   %d deaths", (int)p.totalBerries, (int)p.totalDeaths);
				drawText(buf, 42, y + 22, 0.16f, 0xB8B8C8FF);
				drawText(t, 224, y + 6, 0.18f, 0xD8D8E8FF);
			} else drawText("New Game", 42, y + 12, 0.24f, sel ? 0xFFD34AFF : 0xB8B8C8FF);
		}
		drawTextC("A select   L/R delete   B back", VIEW_W / 2.0f, 168, 0.13f, 0x9090A8FF);
		if (delConfirm >= 0) {
			rect(0, 0, VIEW_W, VIEW_H, 0x000000C0); drawPanel(70, 62, 180, 52);
			drawTextC("Delete this file?", VIEW_W / 2.0f, 68, 0.22f, 0xFFFFFFFF);
			drawTextC("No", 125, 92, 0.22f, uiIndex == 0 ? 0xFFD34AFF : 0xB8B8C8FF); drawTextC("Yes", 195, 92, 0.22f, uiIndex == 1 ? 0xFF5E76FF : 0xB8B8C8FF);
		}
		break;
	}
	case UI_NAMING: {
		drawTextC("Name your file", VIEW_W / 2.0f, 6, 0.26f, 0xFFFFFFFF);
		drawTextC(nameBuf, VIEW_W / 2.0f, 30, 0.34f, 0xFFD34AFF);
		for (int r = 0; r < 5; r++) for (int c = 0; c < 13; c++) {
			char s[2] = {nameRows[r][c], 0}; bool sel = r == nameRow && c == nameCol;
			float x = 44 + c * 17.5f, y = 62 + r * 18;
			if (sel) rect(x - 3, y - 1, 15, 17, 0x3A3260FF);
			drawText(s, x, y, 0.22f, sel ? 0xFFD34AFF : 0xE0E0F0FF);
		}
		bool selB = nameRow == 5 && nameCol < 7, selO = nameRow == 5 && nameCol >= 7;
		drawTextC("Backspace", 100, 158, 0.2f, selB ? 0xFFD34AFF : 0xB8B8C8FF); drawTextC("Start", 220, 158, 0.2f, selO ? 0xFFD34AFF : 0xB8B8C8FF);
		break;
	}
	case UI_OPTIONS: {
		drawTextC(dialogClean("options_title").c_str(), VIEW_W / 2.0f, 4, 0.26f, 0xFFFFFFFF);
		std::string on = dialogClean("options_on"), off = dialogClean("options_off"); if (on.empty()) on = "ON"; if (off.empty()) off = "OFF";
		std::string shake[3] = {dialogClean("OPTIONS_RUMBLE_OFF"), dialogClean("OPTIONS_RUMBLE_HALF"), dialogClean("OPTIONS_RUMBLE_ON")};
		std::string clk[3] = {dialogClean("OPTIONS_SPEEDRUN_OFF"), dialogClean("OPTIONS_SPEEDRUN_CHAPTER"), dialogClean("OPTIONS_SPEEDRUN_FILE")}; if (clk[0].empty()) clk[0] = "OFF";
		std::string grab[3] = {dialogClean("OPTIONS_BUTTON_HOLD"), dialogClean("OPTIONS_BUTTON_INVERT"), dialogClean("OPTIONS_BUTTON_TOGGLE")};
		std::string crouch[2] = {dialogClean("OPTIONS_BUTTON_PRESS"), dialogClean("OPTIONS_BUTTON_HOLD")};
		bool zh = langIndex == LANG_ZH;
		std::string rows[13] = {dialogClean("OPTIONS_DISABLE_FLASH") + "    " + (settings.DisableFlashes ? on : off), dialogClean("OPTIONS_DISABLE_SHAKE") + "    " + shake[settings.ScreenShake % 3],
			dialogClean("options_music") + "    " + std::to_string(settings.MusicVolume), dialogClean("options_sounds") + "    " + std::to_string(settings.SFXVolume),
			dialogClean("options_speedrun") + "    " + clk[settings.SpeedrunClock % 3], dialogClean("OPTIONS_GRAB_MODE") + "    " + grab[settings.GrabMode % 3],
			dialogClean("OPTIONS_CROUCH_DASH_MODE") + "    " + crouch[settings.CrouchDashMode % 2], std::string(zh ? "上屏    " : "Top screen    ") + fitLabel(settings.ScreenFit % 4),
			std::string(minimapOptionLabel()) + "    " + (settings.HideMinimap ? off : on), dialogClean("OPTIONS_BTNCONFIG"), zh ? "特效" : "Effects",
			std::string(zh ? "FPS 目标    " : "Target FPS    ") + (game_render_60fps() ? "60" : "30"), zh ? "返回" : "Back"};
		for (int i = 0; i < 13; i++) {
			uint32_t col = i == optIndex ? 0xFFD34AFF : 0xC8C8D8FF;
			drawTextC(rows[i].c_str(), VIEW_W / 2.0f, 17 + i * 12, 0.18f, col);
		}
		drawTextC(zh ? "左右调整   B 返回" : "Left/Right change   B back", VIEW_W / 2.0f, 173, zh ? 0.16f : 0.13f, 0x9090A8FF);
		break;
	}
	case UI_FX: {
		plat_ui(true);
		bool hires = uiHires; uiHires = true;
		if (pauseFxMenu) pauseFxMenu->render();
		uiHires = hires; plat_ui(false);
		break;
	}
	case UI_BINDS: {
		bindsLoad();
		drawTextC(dialogClean("BTN_CONFIG_TITLE").c_str(), VIEW_W / 2.0f, 4, 0.26f, 0xFFFFFFFF);
		static const char *keys[BA_COUNT] = {"KEY_CONFIG_LEFT", "KEY_CONFIG_RIGHT", "KEY_CONFIG_UP", "KEY_CONFIG_DOWN", "KEY_CONFIG_JUMP", "KEY_CONFIG_DASH", "KEY_CONFIG_GRAB", "KEY_CONFIG_TALK", "KEY_CONFIG_DEMO"};
		for (int i = 0; i < BA_COUNT + 2; i++) {
			uint32_t col = i == bindIndex ? 0xFFD34AFF : 0xC8C8D8FF; float y = 20 + i * 14.5f;
			if (i < BA_COUNT) {
				drawText(dialogClean(keys[i]).c_str(), 40, y, 0.17f, col);
				std::string b = bindCapture && i == bindIndex ? dialogClean("BTN_CONFIG_CHANGING") + " ..." : bindNames(bindMask[i]);
				drawText(b.c_str(), 150, y, 0.15f, col);
			} else drawTextC(i == BA_COUNT ? dialogClean("KEY_CONFIG_RESET").c_str() : (langIndex == LANG_ZH ? "返回" : "Back"), VIEW_W / 2.0f, y, 0.17f, col);
		}
		drawTextC(langIndex == LANG_ZH ? "A 加入按键   Y 清空   B 返回" : "A add button   Y clear   B back", VIEW_W / 2.0f, 171, langIndex == LANG_ZH ? 0.16f : 0.13f, 0x9090A8FF);
		break;
	}
	case UI_SELECT: {
		drawText(prof.name, 8, 4, 0.2f, 0x9090A8FF);
		snprintf(buf, sizeof buf, "%d berries", (int)prof.totalBerries); drawText(buf, 248, 4, 0.2f, 0xFF8FA0FF);
		for (int i = 0; i < chapterCount; i++) {
			bool un = chapterUnlocked(i), sel = i == selChap;
			uint32_t col = !un ? 0x5A5A70FF : sel ? 0xFFD34AFF : 0xB8B8C8FF;
			if (i == 0 || i >= 8) snprintf(buf, sizeof buf, "%s", chapters[i].name); else snprintf(buf, sizeof buf, "%d  %s", i, chapters[i].name);
			drawText(buf, 22, 20 + i * 14, 0.2f, col);
			if (sel) drawText(">", 10, 20 + i * 14, 0.2f, col);
			if (un && areaSave(chapters[i].side[0]).heart) rect(146, 24 + i * 14, 4, 4, 0xFF3060FF);
		}
		drawPanel(156, 20, 156, 140);
		drawText(chapters[selChap].name, 164, 24, 0.26f, 0xFFFFFFFF);
		for (int s = 0; s < 3; s++) {
			if (chapters[selChap].side[s] < 0) continue;
			bool avail = sideAvailable(selChap, s), sel = s == selSide;
			rect(164 + s * 30, 52, 24, 16, sel ? 0xFFD34AFF : avail ? 0x3A3260FF : 0x2A2640FF);
			drawText(sideLetter(s), 170 + s * 30, 52, 0.2f, sel ? 0x000000FF : avail ? 0xFFFFFFFF : 0x5A5A70FF);
		}
		int mi = chapters[selChap].side[selSide]; const AreaSave &a = areaSave(mi);
		char t[32]; fmtTime(a.bestTime ? a.bestTime : a.time, t, sizeof t);
		snprintf(buf, sizeof buf, "%d", a.nBerries); statLine(164, 80, "Strawberries", buf, 0xFF8FA0FF);
		snprintf(buf, sizeof buf, "%u", (unsigned)a.deaths); statLine(164, 98, "Deaths", buf);
		statLine(164, 116, a.bestTime ? "Best time" : "Time", t);
		statLine(164, 134, "Crystal Heart", a.heart ? "collected" : "-", a.heart ? 0xFF3060FF : 0x7A7A90FF);
		if (a.cassette) drawText("Cassette", 164, 148, 0.16f, 0x6AC8FFFF);
		drawTextC("A start  B back  L/R side  Grab journal", VIEW_W / 2.0f, 168, 0.13f, 0x9090A8FF);
		break;
	}
	case UI_JOURNAL: {
		static const char *titles[3] = {"Progress", "Deaths", "Speedrun"};
		drawTextC(titles[journalPage], VIEW_W / 2.0f, 6, 0.28f, 0xFFFFFFFF);
		drawText("Chapter", 20, 24, 0.15f, 0x9090A8FF);
		const char *cols[3][3] = {{"Berries", "Heart", "Cassette"}, {"A", "B", "C"}, {"A", "B", "C"}};
		for (int c = 0; c < 3; c++) drawText(cols[journalPage][c], 150 + c * 54, 24, 0.15f, 0x9090A8FF);
		for (int i = 0; i < chapterCount; i++) {
			if (!chapterUnlocked(i)) continue;
			float y = 38 + i * 12.5f; drawText(chapters[i].name, 20, y, 0.15f, 0xE0E0F0FF);
			for (int c = 0; c < 3; c++) {
				int mi = journalPage == 0 ? chapters[i].side[0] : chapters[i].side[c]; if (mi < 0) continue;
				const AreaSave &a = areaSave(mi); char v[40];
				if (journalPage == 0) { if (c == 0) snprintf(v, sizeof v, "%d", a.nBerries); else if (c == 1) snprintf(v, sizeof v, "%s", a.heart ? "yes" : "-"); else snprintf(v, sizeof v, "%s", a.cassette ? "yes" : "-"); }
				else if (journalPage == 1) snprintf(v, sizeof v, "%u", (unsigned)a.deaths);
				else if (a.bestTime) fmtTime(a.bestTime, v, sizeof v); else snprintf(v, sizeof v, "-");
				drawText(v, 150 + c * 54, y, 0.15f, 0xFFFFFFFF);
			}
		}
		snprintf(buf, sizeof buf, "Total: %d berries   %d deaths", (int)prof.totalBerries, (int)prof.totalDeaths);
		drawTextC(buf, VIEW_W / 2.0f, 164, 0.15f, 0xFF8FA0FF);
		break;
	}
	case UI_COMPLETE: { // AreaComplete
		float t = completeT; int mi = completeMap;
		drawTextC("Chapter Complete", VIEW_W / 2.0f, 8, 0.3f, 0xFFFFFFFF);
		drawTextC(chapters[chapterOfMap(mi)].name, VIEW_W / 2.0f, 34, 0.22f, 0xFFD34AFF);
		char tm[32]; fmtTime(completeSess.time, tm, sizeof tm);
		if (t > 0.3f) statLine(90, 66, "Time", tm);
		if (t > 0.6f) { snprintf(buf, sizeof buf, "%d", completeSess.deaths); statLine(90, 84, "Deaths", buf); }
		if (t > 0.9f) { snprintf(buf, sizeof buf, "%d", (int)completeSess.berries.size()); statLine(90, 102, "Strawberries", buf, 0xFF8FA0FF); }
		if (t > 1.2f) statLine(90, 120, "Crystal Heart", completeSess.heart ? "collected" : "-", completeSess.heart ? 0xFF3060FF : 0x7A7A90FF);
		if (completeNewBest && t > 1.2f) drawTextC("New best time!", VIEW_W / 2.0f, 142, 0.2f, 0x6AFF9AFF);
		if (t > 1.5f) drawTextC("A continue", VIEW_W / 2.0f, 164, 0.16f, 0x9090A8FF);
		break;
	}
	}
	plat_stereo_layer(STEREO_CARD); // flat lists, bindings and settings
}

void uiOverlay() {
	completeWipeRender(); // Level.Wipe: the CompleteArea spotlight
	{ // HudRenderer.RenderContent: Draw.Rect(-1, -1, 1922, 1082, Black * BackgroundFade * 0.7); Level.Update: BackgroundFade = Approach(BackgroundFade, Paused ? 1 : 0, 8 * RawDeltaTime)
		static float bgFade = 0.f; float target = (pauseMenu.on || pauseMenu.giveUp || pcLevelPaused()) ? 1.f : 0.f; // Level.Paused
		bgFade = bgFade < target ? fminf(bgFade + 8.f * RAW_DT, target) : fmaxf(bgFade - 8.f * RAW_DT, target);
		if (bgFade > 0.f && !fwEndingCovers()) { plat_ui(true); plat_wipe_fit(true); rect(0, 0, UI_W, UI_H, (uint32_t)(bgFade * 0.7f * 255.f + 0.5f)); plat_wipe_fit(false); plat_ui(false); } // the whole 400x240 top screen, not the 320x180 game view (which leaves the bottom 15 of 240 rows undimmed)
	}
	p8LevelOverlayRender(); // PicoConsole: UnlockedPico8Message
	p8LevelWipeRender();    // PicoConsole: its spotlight / fade-in
	if (pauseMenu.on) {
		if (pauseMenu.sub >= 3) assistMenuRender(); // Level.AssistMode / VariantMode
		else if (pauseMenu.sub) { // Level.GiveUp: header + Continue / Cancel
			bool restart = pauseMenu.sub == 1;
			giveUpMenuRender(restart, pauseMenu.subIndex); // Level.GiveUp: TextMenu at (960, 440)
			if (!restart) returnMapHintRender(); // Level.GiveUp adds a ReturnMapHint for Return to Map
		} else {
			const int n = pauseEntryCount(), titleHeight = 26, rowHeight = 17, restartGap = 8;
			const int top = (VIEW_H - titleHeight - n * rowHeight - restartGap) / 2;
			drawTextC(dialogClean("menu_pause_title").c_str(), VIEW_W / 2.0f, top, 0.34f, 0xFFFFFFFF);
			int gap = 0;
			for (int i = 0; i < n; i++) {
				if (pauseEntryId(i) == PE_RESTART) gap = restartGap; // the empty SubHeader before Restart Chapter
				const int y = top + titleHeight + i * rowHeight + gap;
				std::string l = pauseLabel(i); uint32_t col = pauseEntryDisabled(i) ? 0x2F4F4FFF : i == pauseMenu.index ? 0xFFD34AFF : 0xC8C8D8FF;
				drawTextC(l.c_str(), VIEW_W / 2.0f, y, 0.26f, col);
				if (i == pauseMenu.index) drawText(">", VIEW_W / 2.0f - textWidth(l.c_str(), 0.26f) / 2 - 14, y, 0.26f, col);
			}
		}
	}
	textboxRender();
}

// ------------------------------------------------------------------ strawberries + HUD counter
static void drawBerrySprite(float x, float y, float scale, bool ghost, bool golden) {
	if (texSub[T_BERRY] < 0) return;
	const Sub &u = subs[texSub[T_BERRY]];
	drawCalls++;
	uint32_t tint = golden ? 0xFFD040FF : 0;
	if (ghost) plat_alpha = 0.8f;
	plat_draw(u.page, u.x, u.y, u.w, u.h, x, y, u.w / 2.0f, u.h / 2.0f, scale, scale, tint);
	plat_alpha = 1.0f;
}
// Strawberry.Added: SpriteBank "strawberry" / "goldberry" / "ghostberry" / "goldghostberry", "flap" while winged, "collect" once picked up. One Sprite per slot (following berry index or room entity), advanced once per frame.
std::map<int, BerrySlot> berrySlots;
// The berry sprite (Strawberry.sprite) of a slot, ticked once per frame by whichever of update / render reaches it first
static BerrySlot *berryTickSlot(int slot, bool ghost, bool golden, bool winged, bool collected, float wx, float wy, bool moon) {
	const char *id = moon ? (ghost ? "moonghostberry" : "moonberry") : golden ? (ghost ? "goldghostberry" : "goldberry") : (ghost ? "ghostberry" : "strawberry"); // Strawberry.Added: Moon wins over Golden
	BerrySlot &b = berrySlots[slot];
	if (b.id != id) { b.s.create(id); b.id = id; b.stamp = -1; }
	if (!b.s.data) return nullptr;
	if (b.stamp != frameCounter) {
		b.stamp = frameCounter; const char *an = collected ? "collect" : winged ? "flap" : "idle";
		if (!(collected && b.s.finished)) b.s.play(an); // "collect" plays once (CollectRoutine waits for it to end)
		b.s.update(); b.pulseT += DT; // the pulse Tween (Persist, 0.5 s)
		if (b.lastAnim != an || b.lastFrame != b.s.frame) { // Strawberry.OnAnimate (OnFrameChange): wing flap on frame 4 of every 9 of "flap", the pulse on its last-glow frame
			b.lastAnim = an; b.lastFrame = b.s.frame;
			if (!strcmp(an, "flap") && b.s.frame % 9 == 4) Audio::Play("event:/game/general/strawberry_wingflap", wx, wy);
			if (b.s.frame == (!strcmp(an, "flap") ? 25 : (golden ? 30 : (!moon ? 35 : 30)))) { Audio::Play("event:/game/general/strawberry_pulse", wx, wy); b.pulseT = 0.f; } // + lightTween.Start()
		}
	}
	return &b;
}
bool berrySpriteTick(const FBerry &b) {
	BerrySlot *s = berryTickSlot(berrySlotKey(b), b.ghost, b.golden, b.winged && !b.flyingAway, b.collected, b.x, b.y, b.moon);
	return !s || s->s.finished;
}
bool drawBerryWorld(int slot, float x, float y, float scale, bool ghost, bool golden, bool winged, bool collected, float wx, float wy, bool moon) {
	BerrySlot *b = berryTickSlot(slot, ghost, golden, winged, collected, wx, wy, moon);
	if (!b) return false;
	b->s.scx = b->s.scy = scale;
	b->s.render(x, y, 0.f, 0.f);
	return true;
}
void berryLight(int slot, float wx, float wy, bool dim) { // VertexLight(White, 1, 16, 24) with CreatePulseTween (16 + 6 / 24 + 12 -> 16 / 24, linear); BloomPoint(0.5 or 1, 12), halved when Session.BloomBaseAdd > 0.1
	const BerrySlot &b = berrySlots[slot];
	float t = fminf(b.pulseT / 0.5f, 1.f);
	lightingAdd(wx, wy, 0xFFFFFFFFu, 1.f, (float)(int)(22.f + (16.f - 22.f) * t), (float)(int)(36.f + (24.f - 36.f) * t));
	bloomAdd(wx, wy, (dim ? 0.5f : 1.f) * (sessBloomAddGet() > 0.1f ? 0.5f : 1.f), 12.f);
}
void berriesRender(float cx, float cy) { // following / collecting / returning berries and the points popups
	for (const FBerry &b : berries) {
		if (b.kind) continue; // seeds: seeds.cpp
		float x = floorf(b.x - cx), y = floorf(b.y - cy + (b.winged ? 0 : sinf(b.wobble) * 2));
		float sc = berryScale(b); // wiggler: 1 + v * 0.35
		if (!drawBerryWorld(berrySlotKey(b), x, y, sc, b.ghost, b.golden, b.winged && !b.flyingAway, b.collected, b.x, b.y, b.moon)) drawBerrySprite(x, y, sc, b.ghost, b.golden);
		berryLight(berrySlotKey(b), b.x, b.y + (b.winged ? 0 : sinf(b.wobble) * 2), b.golden || b.moon || b.ghost); // light.Y = bloom.Y = sin(wobble) * 2
	}
	popupsRender(cx, cy); // StrawberryPoints
}
void hudUpdate() { // TotalStrawberriesDisplay (RawDeltaTime)
	if ((int)prof.totalBerries > hudAmount && hudBerryUpdate <= 0) hudBerryUpdate = 0.4f;
	bool show = (int)prof.totalBerries > hudAmount || hudBerryUpdate > 0 || hudBerryWait > 0 || pauseMenu.on;
	hudLerp = show ? fminf(hudLerp + 1.2f * RAW_DT, 1.f) : fmaxf(hudLerp - 2.0f * RAW_DT, 0.f);
	if (hudBerryWait > 0) hudBerryWait -= RAW_DT;
	if (hudBerryUpdate > 0 && hudLerp == 1.f) {
		hudBerryUpdate -= RAW_DT;
		if (hudBerryUpdate <= 0) {
			if (hudAmount < (int)prof.totalBerries) { hudAmount++; hudFlash = 0.5f; hudWiggle = 0.5f; }
			hudBerryWait = 2.f;
			if (hudAmount < (int)prof.totalBerries) hudBerryUpdate = 0.3f;
		}
	}
	if (hudFlash > 0) hudFlash -= RAW_DT;
	if (hudWiggle > 0) hudWiggle -= RAW_DT;
}
void hudRender() {
	if (hudBottom) return; // TotalStrawberriesDisplay / SpeedrunTimerDisplay: bottom screen
	if (settings.SpeedrunClock && uiMode == UI_PLAY) { // SpeedrunTimerDisplay: chapter or file time
		char tm[32]; fmtTime(settings.SpeedrunClock == 2 ? prof.time : sess.time, tm, sizeof tm);
		float w = textWidth(tm, 0.2f) + 8;
		rect(0, 4, w, 11, 0x000000B0); drawTextShadow(tm, 3, 3, 0.2f, 0xFFFFFFFF);
	}
	if (hudLerp <= 0) return;
	float t = 1 - powf(1 - hudLerp, 3); // Ease.CubeOut
	float x = floorf(-60 + (6 + 60) * t), y = 16.f; // 1080p HUD -> 320x180: x32/6, y96/6
	rect(x - 4, y - 4, 54, 16, 0x000000A0);
	drawBerrySprite(x + 6, y + 4, 1.f, false, false);
	char buf[16]; snprintf(buf, sizeof buf, "x %d", hudAmount);
	uint32_t col = (hudFlash > 0 && ((int)(uiTime * 20)) % 2) ? 0xFF5E76FF : 0xFFFFFFFF;
	float wob = hudWiggle > 0 ? sinf(hudWiggle * 20.f) * 2.f * hudWiggle : 0.f;
	drawTextShadow(buf, x + 16, y - 3 - wob, 0.2f, col);
}

// Brief confirmation text (hardware screenshot): top left of the view
void game_draw_toast(const char *msg) {
	float s = 0.13f;
	drawText(msg, 3 + 1, 3 + 1, s, 0x000000A0);
	drawText(msg, 3, 3, s, 0xFFFFFFC0);
}
// FPS readout: top right of the view, small and translucent
void game_draw_fps(double fps) {
	extern unsigned g_mtnDbg; char b[24]; if (g_mtnDbg) snprintf(b, sizeof b, "%.0f M%x", fps, g_mtnDbg); else snprintf(b, sizeof b, "%.0f", fps);
	float s = 0.13f, w = textWidth(b, s);
	drawText(b, VIEW_W - 3 - w + 1, 3 + 1, s, 0x000000A0);
	drawText(b, VIEW_W - 3 - w, 3, s, 0xFFFFFFC0);
}
#ifdef TEST_SHORTCUTS
// Start+L: the chapter select with every chapter and side unlocked, from anywhere (title, menus, a running level)
void testLevelSelect() {
	if (!profLoaded) profileLoad(0);
	profileSave();
	pauseMenu.on = false; tb.active = false; dlgShownKey = nullptr;
	if (prof.lastArea == 0) prof.lastArea = 1;
	overworldBegin(100 /* SM_CHAPTER_SELECT */, true);
	uiPrev.a = true;
}
#endif

// ------------------------------------------------------------------ Level.CompleteArea glue (complete.cpp)
static bool completeWipeDone = false; // Level.Wipe while the spotlight closes (the level keeps running underneath)
int completeChapter = 0, completeSide = 0; static bool completeFull = false; bool completeSkipScreen = false; // CompleteArea(skipCompleteScreen: true): LevelExit(CompletedInterlude)
static void completeAreaBegin(bool fullClear, int chapter, int side) {
	completeChapter = chapter; completeSide = side; completeFull = fullClear;
	SpotlightWipe::FocusX = (float)player.x - floorf(camX); SpotlightWipe::FocusY = (float)player.y - floorf(camY) - 8.f; // Player.Position - Camera.Position - (0, 8)
	delete completeWipe; completeWipeDone = false;
	completeWipe = new SpotlightWipe(false, [] { completeWipeDone = true; });
	if (completeNoSpotlight) { completeWipeDone = true; completeNoSpotlight = false; } // no SpotlightWipe: the LevelExit starts at once
}
void completeFlowUpdate() { // runs in the level's update while the spotlight closes; true once the scene changed
	if (!completeWipe) return;
	completeWipe->update();
	if (!completeWipeDone) return;
	delete completeWipe; completeWipe = nullptr; completeWipeDone = false;
	timeRate = 1.f; levelFrozen = false;
	delete areaComplete;
	peTextClear(); areaComplete = new AreaCompleteScene(completeChapter, completeSide, areaInfo[completeChapter].interlude || completeSkipScreen, lvlSnow); completeSkipScreen = false; lvlSnow = nullptr; // Engine.Scene = new LevelExit(Completed / CompletedInterlude): the Level.HiresSnow carries over
	areaComplete->completeFullClear = completeFull;
	uiMode = UI_AREACOMPLETE; uiHires = false;
}
static void completeWipeRender() { if (completeWipe) { plat_ui(true); completeWipe->renderFit(); plat_ui(false); } }
static void completeSceneRender() { if (areaComplete) areaComplete->render(); }
static void completeSceneUpdate() {
	if (!areaComplete) { overworldBegin(2 /* SM_AREA_COMPLETE */, false); return; }
	areaComplete->update();
	if (areaComplete->wantCredits) { delete areaComplete; areaComplete = nullptr; ccStart(); return; } // Engine.Scene = new LevelLoader(...) with the CS07_Credits cutscene
	if (areaComplete->wantOverworld) { // Engine.Scene = new OverworldLoader(StartMode.AreaComplete, snow)
		HiresSnow *s = areaComplete->handoff; areaComplete->handoff = nullptr;
		delete areaComplete; areaComplete = nullptr;
		overworldBegin(2 /* SM_AREA_COMPLETE */, false, s);
	}
}
void game_debug_complete(int flags) { sess.cassette = flags & 1; sess.heart = (flags & 2) != 0; levelComplete(); } // host script: finish the running chapter

 // credits_flight.cpp: Level.InCredits (CS07_Credits.Instance != null)
void sessionTick() { // Level.UpdateTime
	if (creditsActiveGet() || mapNames[mapIndex][0] == '8' || lvTimerStopped) return;       // InCredits || Session.Area.ID == 8 || TimerStopped
	prof.time += TICKS_PER_FRAME; areaSave().time += TICKS_PER_FRAME;                       // SaveData.AddTime(area, ticks)
	if (!lvTimerStarted && !csRunning) {                                                    // !TimerStarted && !InCutscene: the first frame the player is not TimePaused
		const Player &p = player; int st = p.state;
		bool timePaused = p.dead || st == 10 || (st >= 12 && st <= 15) || st == 25;         // Player.TimePaused
		if (!timePaused) lvTimerStarted = true;
	}
	if (!sess.completed && lvTimerStarted) sess.time += TICKS_PER_FRAME;                    // !Completed && TimerStarted
}
