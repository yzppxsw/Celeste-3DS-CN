// styleground_fw.cpp - the stylegrounds only Farewell (LostLevels) uses, ported 1:1 from Celeste/Planets.cs, Starfield.cs, RainFG.cs, StardustFG.cs and BlackholeBG.cs.
// Display only; randomness comes from the private decoRnd stream (the originals draw from Calc.Random). Included after cutscenes/npc.cpp (Session counters).
//
// Port notes (each is a deviation from the decompile, none invents behaviour):
//  - BlackholeBG.BeforeRender draws into its VirtualRenderTarget; the port's BackdropRenderer never calls beforeRender, so the same drawing runs at the start of render()
//    (plat_rt_set / plat_rt_set(-1)). Render targets exist on the 3DS only: the host build has none, so the black hole shows nothing there (the other four draw on both).
//  - Level.Raining (set by RainFG.Update, read by Player.Play's "raining" sfx parameter) is lvRaining (game.cpp).
//  - Color maths on premultiplied XNA bytes (Color * float truncates, Color.Lerp via colorLerp); vertex colours go to plat_tris premultiplied, Draw.Rect colours are un-premultiplied.
//  - RainFG.Alpha is set by AscendManager (entities/ascend_manager.cpp); StarfieldWipe (AreaData.cs wipe) is not part of this file.
#include "game_internal.h"

// Draw.Rect(position, w, h, color): the quad covers the pixels whose centres it contains (Draw.Rect floats -> the same rule as styPixel, for any size)
void styRectF(float x, float y, float w, float h, uint32_t rgb00, int a) {
	if (a <= 0) return;
	float x0 = ceilf(x - 0.5f), y0 = ceilf(y - 0.5f), x1 = ceilf(x + w - 0.5f), y1 = ceilf(y + h - 0.5f);
	if (x1 <= x0 || y1 <= y0) return;
	rect(x0, y0, x1 - x0, y1 - y0, rgb00 | (uint32_t)(a > 255 ? 255 : a));
}
uint32_t styHexRGB(const char *h) { unsigned v = 0; sscanf(h, "%x", &v); return (v & 0xFFFFFF) << 8; } // Calc.HexToColor("rrggbb") as 0xRRGGBB00
// the frames GFX.Game.GetAtlasSubtextures(prefix) returns: prefix + 2-digit index, from 00 up, packed into the map's style pages
std::vector<int> styFrames(const char *prefix) {
	std::vector<int> r;
	for (int i = 0; i < 100; i++) { char n[96]; snprintf(n, sizeof n, "%s%02d", prefix, i); int s = findSub(n); if (s < 0) break; r.push_back(s); }
	return r;
}
float styLerpClamp(float a, float b, float t) { t = t < 0.f ? 0.f : t > 1.f ? 1.f : t; return a + (b - a) * t; } // Calc.LerpClamp / MathHelper.Lerp

// ------------------------------------------------------------------ Planets
static StyReg regPlanets("planets", [](const StyAttrs &a) -> Backdrop * { return new Planets((int)styF(a, "count", 32.f), styS(a, "size", "small")); });

// ------------------------------------------------------------------ Starfield
static StyReg regStarfield("starfield", [](const StyAttrs &a) -> Backdrop * { return new Starfield(styHex(styS(a, "color")), styF(a, "speed", 1.f)); });

// ------------------------------------------------------------------ RainFG
static StyReg regRain("rain", [](const StyAttrs &) -> Backdrop * { return new RainFG; });

// ------------------------------------------------------------------ StardustFG
static StyReg regStardust("stardust", [](const StyAttrs &) -> Backdrop * { return new StardustFG; });

// ------------------------------------------------------------------ BlackholeBG
static StyReg regBlackhole("blackhole", [](const StyAttrs &) -> Backdrop * { return new BlackholeBG; });
