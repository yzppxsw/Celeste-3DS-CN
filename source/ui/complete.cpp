// Level.CompleteArea -> LevelExit(Completed) -> AreaComplete (CompleteRenderer, AreaCompleteTitle, SpeedrunTimerDisplay.DrawTime), ported from the decompile.
// Mapping: the CompleteScreens.xml layers and their art -> tools/complete_assets.py (romfs/complete.txt + gfx/cs_*.t3x, ETC1A4, packed at the real
// 400x225 screen resolution); Session -> sess / SessionStats; the stats the screen shows are the ones RegisterCompletion wrote (levelComplete, ui.cpp).
// Not ported (nothing stands in for them): SaveLoadIcon, Audio, Achievements.Register, Stats.Store (online), Session.Audio, 
// mirror mode. The wipe that starts the sequence is SpotlightWipe at the player; the level-entry SpotlightWipe is entryWipeStart.
#include "game_internal.h"

// ------------------------------------------------------------------ SpotlightWipe (Level.CompleteArea: FocusPoint = player.Position - Camera.Position - (0, 8))

// ------------------------------------------------------------------ the CompleteScreens.xml data
 // dx/dy: MTexture.DrawOffset (the art is trimmed)
std::map<std::string, CsScreenDef> csScreens; static bool csLoaded = false;
std::string csImageName(const std::string &screen, const std::string &id, float scale) { // the name tools/complete_assets.py gives the art
	char b[160]; snprintf(b, sizeof b, "cs_%s_%s_%g", screen.c_str(), id.c_str(), scale);
	std::string s = b; for (char &c : s) { c = (char)tolower((unsigned char)c); if (c == '.') c = 'p'; }
	return s;
}
void csLoadDefs() {
	if (csLoaded) return; csLoaded = true;
	size_t n; uint8_t *d = plat_load("complete.txt", &n); if (!d) return;
	std::string txt((const char *)d, n); free(d);
	CsScreenDef *cur = nullptr; size_t p = 0;
	while (p < txt.size()) {
		size_t e = txt.find('\n', p); if (e == std::string::npos) e = txt.size();
		std::string line = txt.substr(p, e - p); p = e + 1;
		char tag[16] = "", nm[160] = "", ids[2048] = "";
		sscanf(line.c_str(), "%15s", tag);
		if (!strcmp(tag, "screen")) {
			CsScreenDef def; sscanf(line.c_str(), "screen %159s %f %f %f %f %f %f", nm, &def.sx, &def.sy, &def.cx, &def.cy, &def.ox, &def.oy);
			cur = &(csScreens[nm] = def);
		} else if (!cur) continue;
		else if (!strcmp(tag, "ui")) { CsLayerDef l; l.ui = true; sscanf(line.c_str(), "ui %f %f %f %f", &l.x, &l.y, &l.scrollX, &l.scrollY); cur->layers.push_back(l); }
		else if (!strcmp(tag, "layer")) {
			CsLayerDef l; sscanf(line.c_str(), "layer %f %f %f %f %f %f %f %f %f %2047s", &l.x, &l.y, &l.scrollX, &l.scrollY, &l.alpha, &l.speedX, &l.speedY, &l.scale, &l.fps, ids);
			std::string s = ids; size_t q = 0; while (q <= s.size()) { size_t c = s.find(',', q); if (c == std::string::npos) c = s.size(); l.ids.push_back(s.substr(q, c - q)); q = c + 1; }
			cur->layers.push_back(l);
		} else if (!strcmp(tag, "img")) { CsImage im; sscanf(line.c_str(), "img %159s %d %d %d %d %d %d %d %d", nm, &im.origW, &im.origH, &im.w, &im.h, &im.texW, &im.texH, &im.dx, &im.dy); im.name = nm; cur->images[nm] = im; }
	}
}

// ------------------------------------------------------------------ CompleteRenderer

// ------------------------------------------------------------------ SpeedrunTimerDisplay.DrawTime / AreaComplete.Info
static float srNumberWidth = 0, srSpacerWidth = 0;
void speedrunCalculateBaseSizes() {
	srNumberWidth = 0; for (int i = 0; i < 10; i++) { char s[2] = {(char)('0' + i), 0}; float w, h; activeMeasure(s, w, h); if (w > srNumberWidth) srNumberWidth = w; }
	float h; activeMeasure(".", srSpacerWidth, h);
}
void versionNumberAndVariants(const std::string &version, float ease, float alpha) { // AreaComplete.VersionNumberAndVariants
	float vx = 1820.f + 300.f * (1.f - easeCubeOut(ease)), vy = 1020.f;
	uint32_t col = 0xFFFFFF00u | (uint32_t)(fminf(fmaxf(alpha, 0.f), 1.f) * 255.f + 0.5f);
	if (prof.assistMode || prof.variantMode) {
		static GuiTex badgeA, badgeV; if (badgeA.sub < 0) { badgeA.load("gui/cs_assistmode", 0, 0); badgeV.load("gui/cs_variantmode", 0, 0); }
		vy -= 32.f;
		guiDraw(prof.assistMode ? badgeA : badgeV, vx, vy - 8.f, 0.5f, 1.f, alpha, 0.6f);
		activeDraw(version.c_str(), vx, vy, 0.5f, 0.f, 0.5f, col, 2.f, 0x000000FFu);
	} else activeDraw(version.c_str(), vx, vy, 0.5f, 0.5f, 0.5f, col, 2.f, 0x000000FFu);
}
void speedrunDrawTime(float x, float y, const std::string &timeString, float scale, float alpha) {
	float num = scale, num2 = x, num3 = y;
	uint32_t val = owRGBA(0xFFFFFF, alpha), val2 = owRGBA(0xD3D3D3, alpha); // Color.White, Color.LightGray
	for (char c : timeString) {
		if (c == '.') { num = scale * 0.7f; num3 -= 5.f * scale; }
		uint32_t col = (c == ':' || c == '.' || num < scale) ? val2 : val;
		float num4 = (((c == ':' || c == '.') ? srSpacerWidth : srNumberWidth) + 4.f) * num;
		char s[2] = {c, 0};
		activeDraw(s, num2 + num4 / 2.f, num3, 0.5f, 1.f, num, col, 2.f, owRGBA(0x000000, alpha));
		num2 += num4;
	}
}
std::string completeFileTime(uint64_t ticks) { // Dialog.FileTime
	uint64_t ms = ticks / 10000, secs = ms / 1000; char b[48]; int hours = (int)(secs / 3600), mins = (int)((secs / 60) % 60);
	if (hours >= 1) snprintf(b, sizeof b, "%d:%02d:%02d.%03d", hours, mins, (int)(secs % 60), (int)(ms % 1000));
	else snprintf(b, sizeof b, "%02d:%02d.%03d", mins, (int)(secs % 60), (int)(ms % 1000));
	return b;
}
void areaCompleteInfo(float ease, const std::string &chapterStr, const std::string &fileStr, const std::string &chapterText, const std::string &version) {
	if (!(ease > 0.f && settings.SpeedrunClock != 0)) return;
	float vx = 80.f - 300.f * (1.f - easeCubeOut(ease)), vy = 1000.f;
	if (settings.SpeedrunClock == 1) speedrunDrawTime(vx, vy, chapterStr);
	else {
		vy -= 16.f;
		speedrunDrawTime(vx, vy, fileStr);
		activeDraw(chapterText.c_str(), vx, vy + 40.f, 0.f, 1.f, 0.6f, 0xFFFFFFFFu, 2.f, 0x000000FFu);
		float w, h; activeMeasure(chapterText.c_str(), w, h);
		speedrunDrawTime(vx + w * 0.6f + 8.f, vy + 40.f, chapterStr, 0.6f);
	}
	versionNumberAndVariants(version, ease, 1.f);
}

// ------------------------------------------------------------------ AreaComplete / LevelExit
AreaCompleteScene *areaComplete = nullptr;

// ------------------------------------------------------------------ SummitVignette (Celeste/SummitVignette.cs)
// LevelEnter shows it for a fresh Summit A start: CompleteRenderer(SummitIntro) with SlideDuration 7.5 s; Confirm or the finished slide
// starts a MountainWipe out, whose end loads the level. (Session.Audio.Apply: audio is not modelled here.)
struct SummitVignetteScene {
	CompleteRenderer *complete = nullptr; ScreenWipe *wipe = nullptr; bool slideFinished = false, ending = false, startLevel = false;
	SummitVignetteScene() { csLoadDefs(); complete = new CompleteRenderer("SummitIntro", 0.f, &slideFinished); complete->SlideDuration = 7.5f; }
	~SummitVignetteScene() { delete complete; delete wipe; }
	void update() {
		uiHires = true;
		complete->update();
		if (wipe) wipe->update();
		if ((owIn.confirm || slideFinished) && !ending) { ending = true; wipe = new MountainWipe(false, [this]() { startLevel = true; }); } // Engine.Scene = new LevelLoader(session)
		uiHires = false;
	}
	void render() {
		uiHires = true; plat_ui(true);
		complete->render();
		if (wipe) wipe->renderFit();
		plat_ui(false); uiHires = false;
	}
};
static SummitVignetteScene *summitVignette = nullptr;
void summitVignetteRender() { if (summitVignette) summitVignette->render(); }
void summitVignetteBegin() { delete summitVignette; summitVignette = new SummitVignetteScene(); uiMode = UI_SUMMITVIGNETTE; }
void summitVignetteUpdate() { // returns to beginChapterNow() once the wipe has covered the screen
	if (!summitVignette) return;
	summitVignette->update();
	if (summitVignette->startLevel) { delete summitVignette; summitVignette = nullptr; beginChapterNow(); }
}
