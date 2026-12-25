// fileerror.cpp - FileErrorOverlay (Celeste/FileErrorOverlay.cs, Overlay.cs): the modal that UserIO.SaveRoutine / OuiFileSelect raise when a save or load fails.
// Overlay.FadeIn (Fade += dt * 4), then Audio "event:/ui/main/message_confirm" and a TextMenu: Header(savefailed_title) + two Buttons; Overlay.RenderFade = black * CubeInOut(Fade) * 0.95;
// Ignore = option == 1, TryAgain = option == 0, then FadeOut and Open = false.
//   Save: [Try Again = savefailed_retry, Continue Without Saving = savefailed_ignore]. UserIO.SaveRoutine loops while TryAgain: SaveData.BeforeSave + Serialize run again and the
//         write is retried (saveRedo below re-runs the slot's save function, which raises the overlay again when the write fails again).
//   Load: [Go Back = loadfailed_goback, Continue Without Saving = savefailed_ignore]. Raised by OuiFileSelect.Enter only when UserIO.Open(Read) fails (plat_save_open: the save
//         storage cannot be opened); a file that fails to load is a corrupted slot, never this overlay. Go Back (!Ignore) -> Overworld.Goto<OuiMainMenu> (fileselect.cpp).
// The header is savefailed_title in both modes, as in the original (loadfailed_title exists in Dialog but FileErrorOverlay never uses it).
// UserIO.SaveHandler starts nothing while Saving is set (the overlay belongs to the running SaveRoutine): a write that fails while a save overlay is open joins that overlay
// (Try Again retries it too, Continue Without Saving drops it). A save that fails while the Load overlay is open gets its own overlay afterwards.
// The game is frozen while the overlay is open (the scene is not updated); the SaveLoadIcon keeps running.
// The strings fall back to the English Dialog text when the dialog file lacks the keys (an SD set made before the converter carried them): the error screen must not depend on assets.
#include "game_internal.h"
 // game.cpp (after every save function): the SaveRoutine loop body again for these slots
FileErrState fe;
static std::string feText(const char *key, const char *fallback) { std::string s = dialogClean(key); return (s.empty() || s == key) ? std::string(fallback) : s; }
static void feAddUnique(std::vector<int> &v, int s) { for (int x : v) if (x == s) return; v.push_back(s); }
static void fileErrorStart(int mode, std::vector<int> slots) { // new FileErrorOverlay(mode)
	fe.mode = mode; fe.slots = std::move(slots); fe.open = true; fe.phase = 0; fe.fade = 0.f; fe.chosen = false; fe.option = 0; fe.ignore = false; fe.tryAgain = false;
}
void fileErrorSaveFailed(int slot) { // UserIO.SaveRoutine: SavingResult == false -> FileErrorOverlay(Save)
	plat_log("save slot %d: write FAILED\n", slot);
	if (fe.open) { feAddUnique(fe.mode == FE_SAVE ? fe.slots : fe.pendingSave, slot); return; }
	fileErrorStart(FE_SAVE, {slot});
}
void fileErrorLoadFailed() { // OuiFileSelect.Enter: loadedSuccess == false (UserIO.Open(Read) failed) -> FileErrorOverlay(Load)
	plat_log("save storage cannot be opened (UserIO.Open failed)\n");
	fileErrorStart(FE_LOAD, {});
}
bool fileErrorOpen() { return fe.open; }                 // FileErrorOverlay.Open
bool fileErrorLoadIgnored() { return fe.loadIgnore; }    // FileErrorOverlay.Ignore of the last Load overlay
static void fileErrorBuildMenu() {
	fe.menu = new TextMenu();
	fe.menu->Add(new TextMenu::Header(feText("savefailed_title", "UNABLE TO SAVE")));
	fe.menu->Add((new TextMenu::Button(fe.mode == FE_SAVE ? feText("savefailed_retry", "Try Again") : feText("loadfailed_goback", "Go Back")))->Pressed([]() { fe.option = 0; fe.chosen = true; }));
	fe.menu->Add((new TextMenu::Button(feText("savefailed_ignore", "Continue Without Saving")))->Pressed([]() { fe.option = 1; fe.chosen = true; }));
}
void fileErrorUpdate(const Input &in) { // Overlay.Update: the menu updates once the overlay is faded in
	static bool pa = false, pb = false, pu = false, pd = false; static float repU = 0.f, repD = 0.f;
	bool a = in.jump || in.jump2, b = in.dash || in.dash2;
	bool aN = a && !pa, bN = b && !pb, uN = in.up && !pu, dN = in.down && !pd; pa = a; pb = b; pu = in.up; pd = in.down;
	auto rep = [](bool held, bool edge, float &c) { if (!held) { c = 0.f; return false; } if (edge) { c = 0.4f; return true; } if (c > 0.f && (c -= RAW_DT) <= 0.f) { c = 0.1f; return true; } return false; }; // VirtualButton SetRepeat(0.4, 0.1)
	bool upP = rep(in.up, uN, repU), downP = rep(in.down, dN, repD);
	owIn = {aN, bN, upP, downP, false, false, false, false, false, false, a, 0.f, 0.f};
	if (fe.phase == 0) {
		if ((fe.fade += RAW_DT * 4.f) >= 1.f) { fe.fade = 1.f; fe.phase = 1; Audio::Play("event:/ui/main/message_confirm", 0.f, 0.f); fileErrorBuildMenu(); }
	} else if (fe.phase == 1) {
		fe.menu->update();
		if (fe.chosen) { delete fe.menu; fe.menu = nullptr; fe.phase = 2; fe.ignore = fe.option == 1; fe.tryAgain = fe.option == 0; }
	} else {
		if ((fe.fade -= RAW_DT * 4.f) > 0.f) return;
		bool retry = fe.mode == FE_SAVE && fe.tryAgain;
		std::vector<int> slots = std::move(fe.slots); fe.slots.clear();
		if (fe.mode == FE_LOAD) fe.loadIgnore = fe.ignore; // read by OuiFileSelect.Enter after the overlay closed (error.Ignore)
		fe.open = false; fe.fade = 0.f; fe.phase = 0; // Open = false; RemoveSelf
		if (retry) saveRedo(slots); // while (menu.TryAgain): a write that fails again opens a new overlay
		if (!fe.open && !fe.pendingSave.empty()) { std::vector<int> p = std::move(fe.pendingSave); fe.pendingSave.clear(); fileErrorStart(FE_SAVE, std::move(p)); }
	}
}
void fileErrorRender() { // Overlay.RenderFade + TextMenu.Render
	if (!fe.open) return;
	plat_ui(true); plat_wipe_fit(true); rect(0, 0, UI_W, UI_H, owRGBA(0x000000, easeCubeInOut(fe.fade) * 0.95f)); plat_wipe_fit(false);
	bool hires = uiHires; uiHires = true;
	if (fe.menu) fe.menu->render();
	uiHires = hires; plat_ui(false);
}
