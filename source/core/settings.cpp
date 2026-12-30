// settings.cpp - Settings.Instance (Celeste/Settings.cs), the part that has an effect in this port, persisted to its own file like
// settings.celeste (sdmc:/3ds/celeste3ds/save9.bin through plat_save_read/plat_save_write, slot 9; the save slots are 0..2).
// Fields the 3DS port has no counterpart for are not modelled: Language, Fullscreen / WindowScale / VSync / Viewport, ScreenShake, Rumble,
// GrabMode, CrouchDashMode, MusicVolume / SFXVolume, the Pico-8 toggle, the key / button bindings.
#include "game_internal.h"
SettingsData settings;
static bool settingsLoaded = false;
static bool render60 = false;
static constexpr int FRAME_RATE_SLOT = 13;

bool game_render_60fps() { return render60; }
void game_set_render_60fps(bool enabled) {
	if (render60 == enabled) return;
	render60 = enabled;
	const uint8_t mode = enabled ? 60 : 30;
	saveWrite(FRAME_RATE_SLOT, &mode, sizeof mode);
}
static uint32_t settingsCrc(const SettingsData &s) {
	uint32_t h = 2166136261u; const uint8_t *d = (const uint8_t *)&s;
	for (size_t i = 0; i < offsetof(SettingsData, crc); i++) h = (h ^ d[i]) * 16777619u;
	return h;
}
void settingsLoad() { // Settings.Instance: defaults when the file is absent or damaged
	if (settingsLoaded) return;
	settingsLoaded = true;
	size_t rateSize = 0;
	uint8_t *rate = plat_save_read(FRAME_RATE_SLOT, &rateSize);
	render60 = rate && rateSize == 1 && *rate == 60;
	free(rate);
	if (plat_low_power()) settings.FxQuality = 1; // existing settings still take precedence
	size_t n = 0; uint8_t *d = plat_save_read(SETTINGS_SLOT, &n);
	if (!d) { settingsApplyVolumes(); return; }
	if (n == sizeof(SettingsData) - 4 && !memcmp(d, "CLSE", 4)) { // version 3: the same fields without FxSet2 / FxVal2 / FxApprox (then pad), then its crc
		SettingsData s; memcpy(&s, d, offsetof(SettingsData, FxSet2)); uint32_t crc; memcpy(&crc, d + offsetof(SettingsData, FxSet2), 4);
		uint32_t h = 2166136261u; for (size_t i = 0; i < offsetof(SettingsData, FxSet2); i++) h = (h ^ d[i]) * 16777619u;
		if (s.version == 3 && crc == h && s.ScreenFit < 4) { settings = s; settings.version = 4; settings.FxSet2 = settings.FxVal2 = 0; settings.HideMinimap = settings.FxApprox = 0; if (settings.ScreenShake > 2) settings.ScreenShake = 1; if (settings.GrabMode > 2) settings.GrabMode = 0; if (settings.CrouchDashMode > 1) settings.CrouchDashMode = 0; if (settings.MusicVolume > 10) settings.MusicVolume = 10; if (settings.SFXVolume > 10) settings.SFXVolume = 10; }
	} else if (n == sizeof(SettingsData) && !memcmp(d, "CLSE", 4)) {
		SettingsData s; memcpy(&s, d, sizeof s);
		if (s.version == 4 && s.crc == settingsCrc(s) && s.ScreenFit < 4) { settings = s; if (settings.ScreenShake > 2) settings.ScreenShake = 1; if (settings.GrabMode > 2) settings.GrabMode = 0; if (settings.CrouchDashMode > 1) settings.CrouchDashMode = 0; if (settings.MusicVolume > 10) settings.MusicVolume = 10; if (settings.SFXVolume > 10) settings.SFXVolume = 10; }
	} else if (n == 20 && !memcmp(d, "CLSE", 4)) { // versions 1-2: 16 bytes of fields + a crc over them
		uint32_t h = 2166136261u; for (size_t i = 0; i < 16; i++) h = (h ^ d[i]) * 16777619u;
		uint32_t ver, crc; memcpy(&ver, d + 4, 4); memcpy(&crc, d + 16, 4);
		SettingsData s; memcpy(&s, d, 16);
		if ((ver == 1 || ver == 2) && crc == h && s.ScreenFit < 4) { settings = s; settings.version = 4; if (ver == 1) { settings.ScreenShake = 1; settings.GrabMode = 0; settings.CrouchDashMode = 0; } if (settings.ScreenShake > 2) settings.ScreenShake = 1; if (settings.GrabMode > 2) settings.GrabMode = 0; if (settings.CrouchDashMode > 1) settings.CrouchDashMode = 0; settings.MusicVolume = settings.SFXVolume = 10; }
	} else if (n == 16 && !memcmp(d, "CLSE", 4)) { // the file layout before ScreenFit: magic, version, 4 bytes, crc over the first 12 bytes
		uint32_t h = 2166136261u; for (size_t i = 0; i < 12; i++) h = (h ^ d[i]) * 16777619u;
		uint32_t ver, crc; memcpy(&ver, d + 4, 4); memcpy(&crc, d + 12, 4);
		if (ver == 1 && crc == h) { settings.SpeedrunClock = d[8]; settings.DisableFlashes = d[9]; settings.VariantsUnlocked = d[10]; settings.FxQuality = d[11]; }
	}
	free(d);
	settingsApplyVolumes();
}
// Cosmetic effect passes (EFFECTS.md), one switch each. The default is what the pass costs at 60 fps on a New 2DS XL (not measured on hardware yet: off = the cheap choice).
 // FXP_AMBIENT: the ambient Level.Lighting (BaseLightingAlpha, player light) outside dark rooms
#ifdef FX_ALL_ON_TEST // test builds only (EXTRA=-DFX_ALL_ON_TEST): every effect starts on
const bool fxPassDefault[FXP_COUNT] = {true, true, true, true, true, true, true, false, true, true};
#else
const bool fxPassDefault[FXP_COUNT] = {}; // every effect pass is off until switched on in Options (Henrique: all effects off by default)
#endif
#ifdef CELESTE_DEBUG
int fxDbgMask = -1; // debug builds: the autorun script's `fx <mask>` command forces the passes (bit = FXP_*), -1 = the settings
int fxDbgApprox = -1; // the same for `fxa <mask>`: which of the passes that are on run in Approximate mode
#endif
 // Settings.Pico8OnMainMenu: FxSet bit 7 (the effect passes use bits 0..6)
void settingsApplyVolumes() { plat_set_volumes((float)settings.MusicVolume / 10.f, (float)settings.SFXVolume / 10.f); } // Settings.ApplyMusicVolume / ApplySFXVolume
void settingsSave() { // UserIO.SaveHandler(file: false, settings: true)
	settingsApplyVolumes();
	settings.crc = settingsCrc(settings);
	saveWrite(SETTINGS_SLOT, &settings, sizeof settings);
}
bool grabModeCheck(bool grab) { // Input.UpdateGrab (once per update) + Input.GrabCheck
	if (settings.GrabMode == 2 && grab && !grabPrev) grabToggle = !grabToggle;
	grabPrev = grab;
	return settings.GrabMode == 1 ? !grab : settings.GrabMode == 2 ? grabToggle : grab;
}

// ------------------------------------------------------------------ button bindings (Settings.Left ... Settings.DemoDash; the controller config, BTN_CONFIG_*)
// Every action has a set of console buttons (BTN_* bits, several per action). The circle pad always also moves. Menus keep their fixed A / B mapping (Input.MenuConfirm / MenuCancel).
uint32_t bindMask[BA_COUNT];
static const uint32_t bindDefault[BA_COUNT] = {BTN_DLEFT, BTN_DRIGHT, BTN_DUP, BTN_DDOWN, BTN_A | BTN_X, BTN_B | BTN_Y, BTN_R | BTN_L | BTN_ZR, BTN_Y, BTN_ZL};
static bool bindsLoaded = false;
struct BindFile { char magic[4] = {'C', 'L', 'K', 'B'}; uint32_t version = 1; uint32_t mask[BA_COUNT]; uint32_t crc = 0; };
static uint32_t bindsCrc(const BindFile &b) { uint32_t h = 2166136261u; const uint8_t *d = (const uint8_t *)&b; for (size_t i = 0; i < offsetof(BindFile, crc); i++) h = (h ^ d[i]) * 16777619u; return h; }
void bindsReset() { for (int i = 0; i < BA_COUNT; i++) bindMask[i] = bindDefault[i]; }
void bindsLoad() {
	if (bindsLoaded) return;
	bindsLoaded = true; bindsReset();
	size_t n = 0; uint8_t *d = plat_save_read(BINDS_SLOT, &n);
	if (!d) return;
	if (n == sizeof(BindFile)) { BindFile b; memcpy(&b, d, sizeof b); if (!memcmp(b.magic, "CLKB", 4) && b.version == 1 && b.crc == bindsCrc(b)) { bool ok = true; for (int i = 0; i < BA_COUNT; i++) if (!b.mask[i]) ok = false; if (ok) for (int i = 0; i < BA_COUNT; i++) bindMask[i] = b.mask[i]; } } // every action keeps at least 1 button
	free(d);
}
void bindsSave() { BindFile b; for (int i = 0; i < BA_COUNT; i++) b.mask[i] = bindMask[i]; b.crc = bindsCrc(b); saveWrite(BINDS_SLOT, &b, sizeof b); }
void bindsApply(Input &e) { // the gameplay actions from the raw console buttons
	bindsLoad();
	uint32_t h = e.rawHeld;
	e.left = (h & bindMask[BA_LEFT]) || e.padL; e.right = (h & bindMask[BA_RIGHT]) || e.padR; e.up = (h & bindMask[BA_UP]) || e.padU; e.down = (h & bindMask[BA_DOWN]) || e.padD;
	e.jump = (h & bindMask[BA_JUMP]) != 0; e.jump2 = false; e.dash = (h & bindMask[BA_DASH]) != 0; e.dash2 = false;
	e.grab = (h & bindMask[BA_GRAB]) != 0; e.talk = (h & bindMask[BA_TALK]) != 0; e.crouch = (h & bindMask[BA_CROUCH]) != 0;
}
int crouchDashModeSetting() { return settings.CrouchDashMode; }
std::string bindNames(uint32_t m) {
	static const char *nm[14] = {"A", "B", "X", "Y", "L", "R", "ZL", "ZR", "Start", "Select", "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right"};
	std::string s; for (int i = 0; i < 14; i++) if (m & (1u << i)) { if (!s.empty()) s += ", "; s += nm[i]; } return s.empty() ? "-" : s;
}
