// splash.cpp - GameLoader.IntroRoutine: "presentedby" then "gameby" (Opening atlas, 1920x1080), each CubeOut-faded in over 1 s, held until 4.5 s, then faded out at 1 / s; the confirm button skips
// (the rest of the fade runs at 8x and the second image is dropped). Then the Overworld title starts (OverworldLoader). Not ported: AutoSavingNotice (no autosave notice on 3DS) and the loading icon
// (the port loads synchronously before the first frame). Boot only: backToTitle does not show it again.
#include "game_internal.h"
static int spStage = 0; static float spT = 0.f, spAlpha = 0.f; static bool spSkipped = false, spOut = false; static GuiTex spTex[2];
void splashBegin() {
	plat_pages_phase(0); // the Overworld page group (ovr/ images) is released by the map start in game_init: bring it back before the first frame
	uiMode = UI_SPLASH; spStage = 0; spT = 0.f; spAlpha = 0.f; spSkipped = false; spOut = false;
	spTex[0].load("ovr/presentedby", 0, 0); spTex[1].load("ovr/gameby", 0, 0);
	if (spTex[0].sub < 0 && spTex[1].sub < 0) overworldBegin(0, false); // the images are not in this asset set: straight to the title
}
void splashUpdate(bool confirm) { // FadeInOut: alpha = CubeOut(min(i, 1)) until 4.5 s, then alpha -= dt * (skipped ? 8 : 1)
	if (uiMode != UI_SPLASH) return;
	if (confirm) spSkipped = true;
	const float dt = RAW_DT;
	if (!spOut) { if (spSkipped) spOut = true; else { spT += dt; spAlpha = easeCubeOut(fminf(spT, 1.f)); if (spT >= 4.5f) spOut = true; } }
	if (spOut) {
		spAlpha -= dt * (spSkipped ? 8.f : 1.f);
		if (spAlpha <= 0.f) { spAlpha = 0.f; if (spSkipped || spStage == 1) overworldBegin(0, false); else { spStage = 1; spT = 0.f; spOut = false; } }
	}
}
void splashRender() { bool hires = uiHires; uiHires = true; plat_ui(true); guiDraw(spTex[spStage], 960.f, 540.f, 0.5f, 0.5f, fmaxf(spAlpha, 0.f), 0.5f); /* packed at 2x (ui_assets.py) */ plat_ui(false); uiHires = hires; } // the 400x225 UI space (like every Overworld-style scene)
