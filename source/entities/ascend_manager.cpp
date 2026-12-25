// ascend_manager.cpp - AscendManager glue: wipes, parallax fade, snow alpha.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"
void ascWipeIn(int index, bool intro, bool dark) { // AscendManager.Removed (after the launch out of the top): ScreenWipe.WipeColor = Dark ? Black : White; introLaunch -> MountainWipe(wipeIn), else AreaData(1..5, 7, 10).DoScreenWipe(wipeIn) by index; WipeColor back to black
	int area = intro ? 7 : index == 0 ? 1 : index == 1 ? 2 : index == 2 ? 3 : index == 3 ? 4 : index == 4 ? 5 : index == 5 ? 7 : index >= 9 ? 10 : -1;
	if (area < 0) return;
	wipeColor = dark ? 0x000000FF : 0xFFFFFFFF; delete deathWipe; deathWipe = makeAreaWipe(area, true, nullptr);
	if (deathWipe) csWipeHold(deathWipe->Duration);
}
void ascFadeSnapDark(float target, float fade) { // AscendManager.FadeSnapTo, Dark: every Background Parallax .CameraOffset.Y -= 25 * target (applied on every call, as in the original), every Foreground Parallax .Alpha = 1 - fade
	for (auto &bd : styBg.backdrops) if (bd->isParallax()) static_cast<Parallax *>(bd.get())->camOffY -= 25.f * target;
	for (auto &bd : styFg.backdrops) if (bd->isParallax()) static_cast<Parallax *>(bd.get())->alpha = 1.f - fade;
}
void ascSnowAlpha(float v) { // ascend_fx.cpp: SetSnowAlpha on the first Snow / RainFG / WindSnowFG of the Foreground, and SetBloom(fade * 0.1): Level.Bloom.Base = AreaData.BloomBase + add
	lvBloomBase = fxAreaBloomBase(fxArea()) + (1.f - v) * 0.1f;
	bool snow = false, rain = false, wind = false;
	for (auto &bd : styFg.backdrops) {
		if (!snow && bd->styType == "snowfg") { static_cast<Snow *>(bd.get())->alpha = v; snow = true; }
		else if (!rain && bd->styType == "rain") { static_cast<RainFG *>(bd.get())->alpha = v; rain = true; }
		else if (!wind && bd->styType == "windsnow") { static_cast<WindSnowFG *>(bd.get())->alpha = v; wind = true; }
	}
}
