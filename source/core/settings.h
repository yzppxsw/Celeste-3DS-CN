// settings.h - declarations from core/settings.cpp that other modules use.
#pragma once

struct SettingsData {
	char magic[4] = {'C', 'L', 'S', 'E'}; uint32_t version = 4; // 4: FxSet2 / FxVal2 (the passes 8..15); 3: before them, 24 bytes; 1: before ScreenShake / GrabMode (read as the defaults); 2: 20 bytes, before the volumes
	uint8_t SpeedrunClock = 0;        // SpeedrunType: 0 Off, 1 Chapter, 2 File
	uint8_t DisableFlashes = 0;
	uint8_t VariantsUnlocked = 0;
	uint8_t FxQuality = 0;            // port option (pause menu): full-screen effects 0 Full, 1 Half resolution, 2 Off (was padding: old files read 0 = Full)
	uint8_t ScreenFit = 0;            // port option (options menu): top-screen fill 0 Backdrop (320x180 world, bars filled with the backdrop), 1 Stretch, 2 As is (black bars), 3 Crop
	uint8_t ScreenShake = 1;      // ScreenshakeAmount: 0 Off, 1 Half (Settings default), 2 On
	uint8_t GrabMode = 0;         // GrabModes: 0 Hold, 1 Invert, 2 Toggle
	uint8_t CrouchDashMode = 0;   // CrouchDashModes: 0 Press, 1 Hold
	uint8_t MusicVolume = 10, SFXVolume = 10; // Settings.MusicVolume / SFXVolume 0..10 (version 3)
	uint8_t FxSet = 0, FxVal = 0;     // port option (EFFECTS.md): per cosmetic effect pass, FxSet bit = the user chose it, FxVal bit = its value; no bit = the pass default (the two former pad bytes: old files read 0 0 = all defaults)
	uint8_t FxSet2 = 0, FxVal2 = 0;   // the effect passes 8..15 (FxSet bit 7 is the Pico-8 unlock)
	uint8_t HideMinimap = 0;          // port option: the bottom screen's room map, 0 shown (default), 1 off = not drawn or prepared (was padding: old files read 0)
	uint8_t FxApprox = 0;             // port option: bit = pass index (0..7): the pass is on in its Approximate mode (cheaper, less accurate); FxSet / FxVal keep it "on", so older builds draw the Original (was padding: old files read 0)
	uint32_t crc = 0;
};
extern SettingsData settings;
static const int SETTINGS_SLOT = 9;
void settingsApplyVolumes();
void settingsLoad();
enum { FXP_AMBIENT, FXP_BLOOM, FXP_GRADE, FXP_DISTORT, FXP_MIRROR, FXP_SHADOWS, FXP_DUSTEDGES, FXP_RESERVED7 /* FxSet bit 7: Pico-8 */, FXP_MOUNTAINBLUR, FXP_NLBLUR, FXP_COUNT };
extern const bool fxPassDefault[FXP_COUNT];
#ifdef CELESTE_DEBUG
extern int fxDbgMask, fxDbgApprox;
#endif
static inline bool fxPassOn(int p) { /* FX_FORCE_ON: test builds only */
#ifdef CELESTE_DEBUG
	if (fxDbgMask >= 0) return ((fxDbgMask >> p) & 1) != 0;
#endif
#ifdef FX_FORCE_ON
	{ static int m = getenv("FXMASK") ? atoi(getenv("FXMASK")) : 31; return (m >> p) & 1; }
#endif
	if (p >= 8) return ((settings.FxSet2 >> (p - 8)) & 1) ? ((settings.FxVal2 >> (p - 8)) & 1) != 0 : fxPassDefault[p];
	return ((settings.FxSet >> p) & 1) ? ((settings.FxVal >> p) & 1) != 0 : fxPassDefault[p]; }
static inline bool pico8OnMainMenu() { return (settings.FxSet & 0x80) != 0; }
static inline void pico8Unlock() { settings.FxSet |= 0x80; }
static inline void fxPassSet(int p, bool on) {
	uint8_t &set = p >= 8 ? settings.FxSet2 : settings.FxSet, &val = p >= 8 ? settings.FxVal2 : settings.FxVal; int b = p >= 8 ? p - 8 : p;
	set |= (uint8_t)(1u << b); if (on) val |= (uint8_t)(1u << b); else val &= (uint8_t)~(1u << b);
	if (p < 8) settings.FxApprox &= (uint8_t)~(1u << p); else val &= (uint8_t)~(1u << (b + 4));
}
// Passes with an Approximate mode (FXP_AMBIENT, FXP_BLOOM, FXP_GRADE, FXP_DISTORT, FXP_SHADOWS, FXP_DUSTEDGES, FXP_MOUNTAINBLUR): three values, 0 Off, 1 Approximate,
// 2 Original. The Approximate bit is FxApprox bit p for the passes 0..7; for the passes 8..11 it is FxVal2 bit p - 8 + 4 (builds before it read only their own bits).
static inline bool fxPassApprox(int p) {
	if (!fxPassOn(p)) return false;
#ifdef CELESTE_DEBUG
	if (fxDbgApprox >= 0) return ((fxDbgApprox >> p) & 1) != 0;
#endif
	if (p >= 8) return ((settings.FxVal2 >> (p - 8 + 4)) & 1) != 0;
	return ((settings.FxApprox >> p) & 1) != 0;
}
static inline int fxPassMode(int p) { return !fxPassOn(p) ? 0 : fxPassApprox(p) ? 1 : 2; }
static inline void fxPassSetMode(int p, int m) {
	fxPassSet(p, m != 0);
	if (m != 1) return;
	if (p < 8) settings.FxApprox |= (uint8_t)(1u << p); else settings.FxVal2 |= (uint8_t)(1u << (p - 8 + 4));
}
enum { BA_LEFT, BA_RIGHT, BA_UP, BA_DOWN, BA_JUMP, BA_DASH, BA_GRAB, BA_TALK, BA_CROUCH, BA_COUNT };
extern uint32_t bindMask[BA_COUNT];
static const int BINDS_SLOT = 10;
void bindsReset();
void bindsLoad();
void bindsSave();
std::string bindNames(uint32_t m);
