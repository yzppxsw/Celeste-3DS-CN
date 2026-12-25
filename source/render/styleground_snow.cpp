// styleground_snow.cpp - Snow (snowFg / snowBg) and WindSnowFG (windsnow), ported from Celeste/Snow.cs and Celeste/WindSnowFG.cs.
// Randomness comes from the private decoRnd stream (display only), not from the game's Calc.Random.
#include "game_internal.h"

static StyReg regSnowFg("snowfg", [](const StyAttrs &) -> Backdrop * { return new Snow(true); });
static StyReg regSnowBg("snowbg", [](const StyAttrs &) -> Backdrop * { return new Snow(false); });

static StyReg regWindSnow("windsnow", [](const StyAttrs &) -> Backdrop * { return new WindSnowFG; });
