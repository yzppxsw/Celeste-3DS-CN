// pico8.h - declarations from ui/pico8.cpp that other modules use.
#pragma once

struct P8Data { bool ok = false, hasMap = false; int sw = 0, sh = 0, fw = 0, fh = 0, lw = 0, lh = 0; std::vector<uint8_t> sheet, font, logo, map; };
extern P8Data p8d;
struct P8Classic;
struct P8Emu {
	uint8_t buf[128 * 128]; int offX = 0, offY = 0; uint8_t palmap[16]; bool palOn = false;
	int rt = -1; uint32_t rgba[128 * 128];
	P8Classic *game = nullptr; int gameFrame = 0; bool gameActive = true, leaving = false, skipFrame = true; float gameDelay = 0.f;
	bool pauseOpen = false; int pauseSel = 0; float pauseFade = 0.f; bool prevStart = true, prevA = true, prevB = true, prevU = false, prevD = false;
	EventInstance *bgSfx = nullptr; uint32_t rng = 12345u; int bootX = 0, bootY = 0; ScreenWipe *wipe = nullptr; int exitState = 0; // exitState: 1 = quit wipe running
	int bg = -1; bool active = false, fromLevel = false; // fromLevel: entered at the PicoConsole of 3A (ReturnTo = the level)
};
extern P8Emu p8e;
extern Input p8in;
void p8LevelReturn();
void p8Update(const Input &in);
