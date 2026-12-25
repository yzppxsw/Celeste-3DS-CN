// ui.h - declarations from ui/ui.cpp that other modules use.
#pragma once

#include "core/settings.h"
enum { UI_PLAY, UI_OVERWORLD, UI_TITLE, UI_SELECT, UI_FILES, UI_NAMING, UI_OPTIONS, UI_COMPLETE, UI_JOURNAL, UI_AREACOMPLETE, UI_REFLFALL, UI_SUMMITVIGNETTE, UI_BINDS, UI_LEVELENTER, UI_FX, UI_SPLASH, UI_PICO8 };
extern int uiMode , uiIndex;
extern bool uiQuit;
struct Glyph { uint32_t id; uint16_t x, y, w, h; int16_t xo, yo, xadv; };
extern std::vector<Glyph> glyphs, glyphsHi;
extern bool uiHires;
extern int fontLine;
const Glyph *glyphFor(uint32_t c);
uint32_t utf8Next(const char *&s);
std::u32string textCodepoints(const std::string &s);
void drawGlyph(const Glyph *g, float x, float y, float sx, float sy, float rotation, uint32_t color);
static const float UI_TEXT_K = 1.25f;
float textWidth(const char *s, float scale, const char *end = nullptr);
void drawText(const char *s, float x, float y, float scale, uint32_t rgba, int chars = -1);
void drawTextC(const char *s, float cx, float y, float scale, uint32_t rgba);
void drawTextShadow(const char *s, float x, float y, float scale, uint32_t rgba, int chars = -1);
extern std::string dialogFile;
extern bool dialogFileTried;
struct LangDef { const char *id, *label, *file; };
static const int LANG_ZH = 6, LANG_COUNT = 7, LANG_SLOT = 11, LANG_SLOT_OLD = 10;
extern const LangDef LANGS[LANG_COUNT];
const char *gradeOptionLabel(); const char *ambientOptionLabel(); const char *bloomOptionLabel(); const char *fxModeLabel(int mode); const char *distortOptionLabel(); const char *dustOptionLabel(); const char *mountainBlurOptionLabel(); const char *shadowsOptionLabel(); // port option rows in the current language; mode 1 Approximate, 2 Original
const char *minimapOptionLabel(); // the port's "Bottom screen map" option row in the current language
extern int langIndex;
const char *fitLabel(int i);
void langSave();
const char *dialogPath();
bool langAvailable(int i);
extern std::string miniDlgFile;
extern bool miniDlgTried;
void dialogReloadCaches();
extern const char *dlgShownKey;
#include "ui/textbox.h"
struct CsMenuIn {
	bool confirm = false, cancel = false, up = false, down = false, pc = false, px = false, pu = false, pd = false;
	void update(const Input &l) {
		bool c = l.jump || l.jump2, x = l.dash || l.dash2, u = l.up, d = l.down;
		confirm = c && !pc; cancel = x && !px; up = u && !pu; down = d && !pd; pc = c; px = x; pu = u; pd = d;
	}
};
extern CsMenuIn csMenuIn;
bool dialogTick(const Input &live);
void returnMapHintRender();
void giveUpMenuRender(bool restart, int sel);
void giveUpMenuReset();
void giveUpStart(bool restart);
void giveUpFinish(bool restart);
void returnToMap();
void resumeSaveAndQuit();
std::string dialogClean(const char *key);
void resumeClear();
void game_debug_play();
extern float uiTime;
struct ChapterInfo { const char *name; int side[3]; };
extern const ChapterInfo chapters[11];
static const int chapterCount = 11;
extern int selChap , selSide , nameCursor , nameCol , nameRow , optIndex , delConfirm , filesIndex;
extern Profile slotPreview[PROF_SLOTS];
extern bool slotUsed[PROF_SLOTS];
extern AreaSave completeStats;
int chapterOfMap(int mapIdx);
extern bool testUnlockAll;
extern bool testShortcutUnlock;
#include "core/checkpoints.h"
extern bool completeAdvance;
extern bool hudBottom;
void peTextClear();
struct HiresSnow;
extern HiresSnow *lvlSnow;
extern bool completeNoSpotlight;
void overworldBegin(int startMode, bool unlockAll = false, HiresSnow *snow = nullptr);
void backToTitle(int startMode);
void splashBegin();
void splashUpdate(bool confirm);
void splashRender();
void p8Update(const struct Input &in);
void p8Render();
bool p8Available();
void p8Begin();
void p8LevelOverlayRender();
void p8LevelWipeRender();
bool pcLevelPaused();     // UnlockedPico8Message is up: Level.Paused
void pcPausedUpdate();
void pcWipeTick();
void pcReset();
bool levelEnterBegin(int mapIdx, int side, bool fresh);
void summitVignetteUpdate();
void summitVignetteRender();
void summitVignetteBegin();
bool levelEnterBegin(int mapIdx, int side, bool fresh);
void levelEnterUpdate();
void levelEnterRender();
#include "core/resume.h"
void beginChapterNow();
void beginChapter();
int modeTotalStrawberries(int area, int mode);
void ccStart();
void levelRegisterCompletion();
struct ScreenWipe;
extern ScreenWipe *completeWipe;
#include "ui/overworld.h"
#include "ui/fileerror.h"
void reflFallUpdate();
void reflFallRender();
void uiUpdate(const Input &in);
void uiRender();
void uiOverlay();
struct BerrySlot { Sprite s; std::string id; int stamp = -1; int lastFrame = -1; std::string lastAnim; float pulseT = 1e9f; /* light.CreatePulseTween: time since its last Start */ };
void berryLight(int slot, float wx, float wy, bool dim); // Strawberry light (VertexLight + pulse tween) and BloomPoint
extern std::map<int, BerrySlot> berrySlots;
bool berrySpriteTick(const FBerry &b); // ticks a carried berry's sprite (once per frame); true once its "collect" animation ended
bool drawBerryWorld(int slot, float x, float y, float scale, bool ghost, bool golden, bool winged, bool collected, float wx = 0.f, float wy = 0.f, bool moon = false);
void berriesRender(float cx, float cy);
void hudUpdate();
void hudRender();
#ifdef TEST_SHORTCUTS
void testLevelSelect();
#endif
#include "ui/complete.h"
extern int completeChapter , completeSide;
extern bool completeSkipScreen;
bool creditsActiveGet();
