// pico8_console.cpp - Celeste/PicoConsole.cs (the console of 3A: TalkComponent -> unlocks Settings.Pico8OnMainMenu, SpotlightWipe, Emulator(Level), back to the level) and UnlockedPico8Message.
// The Emulator scene itself is pico8.cpp (uiMode UI_PICO8 while it runs: the level is frozen behind it and resumes when it quits). The ambient machine loop
// (event:/env/local/03_resort/pico8_machine, a SoundSource added once the player is above the console, stopped by SceneEnd) is an Audio::EntSource.
#include "game_internal.h"
static SpotlightWipe *pcWipe = nullptr; static bool pcWipeDone = false;
static float pcFade = 0.f, pcMsgAlpha = 0.f, pcMsgT = 0.f; static bool pcMsgOn = false, pcMsgWait = false;
static int pcMsgEnt = -1;
static GuiTex pcMsgTex; static bool pcMsgTried = false;
void pcLoad(Ent &e) { e.w = e.h = 0; e.collidable = false; e.active = true; e.counter = 0; e.co3 = -1; }
static Coro pcRoutine(int ei) {
	levelPauseLock = true; // PicoConsole.OnInteract
	Player &p = player; const float ex = (float)ents[(size_t)ei].x;
	p.setState(StDummy);
	co_await sub(csPlayerWalkToExact((int)ex - 6));
	p.facing = 1; // Facings.Right
	const bool was = pico8OnMainMenu();
	pico8Unlock();
	if (!was) settingsSave(); else co_await waitSeconds(0.5f);
	SpotlightWipe::FocusX = (float)p.x - floorf(camX); SpotlightWipe::FocusY = (float)p.y - floorf(camY) - 8.f;
	pcWipeDone = false; delete pcWipe; pcWipe = new SpotlightWipe(false, []() { pcWipeDone = true; });
	while (!pcWipeDone) { pcWipe->update(); co_await waitFrame(); }
	Audio::EntSource(ei * 8, (float)ents[(size_t)ei].x, (float)ents[(size_t)ei].y).Stop(false); // SceneEnd: sfx.Stop()
	p8e.fromLevel = true; p8Begin();
	if (!p8e.active) { p8e.fromLevel = false; delete pcWipe; pcWipe = nullptr; p.setState(StNormal); ents[(size_t)ei].counter = 0; levelPauseLock = false; co_return; } // no PICO-8 data
	while (p8e.active) co_await waitFrame(); // the level is frozen while the Emulator runs (UI_PICO8); p8LevelReturn() leaves it
	delete pcWipe; pcWipe = nullptr;
	if (!was) { // UnlockedPico8Message: Level.Paused from here (pcLevelPaused / pcPausedUpdate), over the returning FadeWipe
		pcMsgEnt = ei; pcMsgOn = true; pcMsgAlpha = 0.f; pcMsgWait = false; pcMsgT = 0.f;
		while ((pcMsgAlpha += RAW_DT / 0.5f) < 1.f) co_await waitFrame();
		pcMsgAlpha = 1.f; pcMsgWait = true;
		while (!input.jumpPressed()) co_await waitFrame();
		pcMsgWait = false;
		while ((pcMsgAlpha -= RAW_DT / 0.5f) > 0.f) co_await waitFrame();
		pcMsgAlpha = 0.f; pcMsgOn = false;
		levelPauseLock = false; // UnlockedPico8Message
		co_await waitFrame(); // PicoConsole's own coroutine was paused with the level: it sees `done` in the next update
	}
	co_await waitSeconds(0.25f);
	levelPauseLock = false;
	p.setState(StNormal);
	ents[(size_t)ei].counter = 0;
}
bool pcLevelPaused() { return pcMsgOn; }
void pcPausedUpdate() { // the one entity that still updates (Tags.PauseUpdate)
	if (pcMsgOn && pcMsgEnt >= 0 && pcMsgEnt < (int)ents.size() && ents[(size_t)pcMsgEnt].co3 >= 0) coros[(size_t)ents[(size_t)pcMsgEnt].co3].update();
}
void pcWipeTick() { if (pcFade > 0.f) pcFade = approach(pcFade, 0.f, RAW_DT / 0.5f); } // FadeWipe(ReturnTo, wipeIn: true): a ScreenWipe runs while the level is paused too
void pcReset() { pcMsgOn = false; pcMsgEnt = -1; pcFade = 0.f; }
void pcUpdate(int i) {
	Ent &e = ents[(size_t)i];
	if (e.co3 >= 0) coros[(size_t)e.co3].update();
	{ SoundSource &s = Audio::EntSource(i * 8, (float)e.x, (float)e.y); if (!s.Playing && uiMode == UI_PLAY && player.y < e.y + 16) s.Play("event:/env/local/03_resort/pico8_machine"); } // PicoConsole.Update: Player.Y < Y + 16
	if (e.counter == 0 && !player.dead && talkUpdate(e, (float)e.x, (float)e.y, -12, -8, 24, 8, false, 0.f, -24.f)) { // TalkComponent(Rectangle(-12, -8, 24, 8), (0, -24), OnInteract)
		e.counter = 1; e.co3 = coroAlloc(); coros[(size_t)e.co3].start(pcRoutine(i));
	}
}
void pcDraw(const Ent &e, float cx, float cy, bool front) { // Depth 1000: behind the player; Image JustifyOrigin(0.5, 1)
	if (front || e.removed) return;
	static int sub = -2; if (sub == -2) sub = findSub("objects/pico8Console");
	if (sub >= 0) { const Sub &u = subs[sub]; drawSub(sub, floorf((float)e.x - cx), floorf((float)e.y - cy), (float)u.w * 0.5f, (float)u.h); }
}
void p8LevelReturn() { // Emulator quit with ReturnTo = the level: Session.Audio.Apply(), the level resumes behind a FadeWipe in
	uiMode = UI_PLAY; p8e.fromLevel = false; pcFade = 1.f; csWipeHold(0.5f); sessAudio.Apply();
}
void p8LevelWipeRender() { // the level-side SpotlightWipe / FadeWipe (Level.Wipe renders over the HUD)
	if (pcWipe && uiMode == UI_PLAY) { plat_ui(true); pcWipe->renderFit(); plat_ui(false); }
	if (pcFade > 0.f && uiMode == UI_PLAY) { plat_ui(true); plat_wipe_fit(true); rect(0, 0, UI_W, UI_H, (uint32_t)(easeCubeOut(pcFade) * 255.f + 0.5f)); plat_wipe_fit(false); plat_ui(false); }
}
void p8LevelOverlayRender() { // UnlockedPico8Message (a HUD entity: over the paused darkening)
	if (pcMsgOn && uiMode == UI_PLAY) {
		if (!pcMsgTried) { pcMsgTried = true; pcMsgTex.load("ex/gui/pico8", 0, 0); }
		pcMsgT += RAW_DT; float n = easeCubeOut(fminf(pcMsgAlpha, 1.f));
		bool hires = uiHires; uiHires = true; plat_ui(true); plat_wipe_fit(true);
		rect(0, 0, UI_W, UI_H, (uint32_t)(n * 0.8f * 255.f + 0.5f));
		plat_wipe_fit(false);
		guiDraw(pcMsgTex, 960.f, 540.f - 64.f * (1.f - n) - 16.f, 0.5f, 1.f, n, 1.25f);
		std::string text = dialogClean("PICO8_UNLOCKED");
		activeDraw(text.c_str(), 960.f, 540.f + 64.f * (1.f - n) + 16.f, 0.5f, 0.f, 1.f, owRGBA(0xFFFFFF, n));
		plat_ui(false); uiHires = hires;
	}
}
