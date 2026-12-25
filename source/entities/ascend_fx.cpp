// ascend_fx.cpp - the presentation entities of AscendManager.cs: the manager's own Render (a Draw.Rect of `background * fade` over the view, depth 8900), AscendManager.Streaks (80 "scenery/launch/slice" streaks falling
// at 600-2000 px/s plus two 26 px edge strips, depth 20, colours white / e69ecb, or 041b44 / 011230 when dark) and the Fader (white / black rect, depth -1000010). AscendManager.Clouds is not drawn: its Alpha field is never
// assigned anywhere in the game (0), so it renders nothing. CS10_FinalLaunch adds Streaks(null) too (no manager: fade 1, Alpha ramps 0 -> 1).
// Not modelled: SetSnowAlpha / SetBloom / the Parallax offsets of FadeSnapTo, the SpeedRing burst, the 1.5 s MountainWipe. Calc.Random is time-seeded in the game: a fixed DotNetRandom seed here.
#include "game_internal.h"
struct AscStreak { float x = 0, y = 0, speed = 0; int index = 0, color = 0; };
bool ascOn = false, ascDark = false, ascUseMgr = true, ascIntro = false; int ascRoom = -1, ascIndex = 0;
float ascFade = 0.f, ascFader = 0.f, ascStreakAlpha = 1.f; static AscStreak ascP[80];
static float ascMap(float v, float lo, float hi, float a, float b) { float t = fminf(fmaxf((v - lo) / (hi - lo), 0.f), 1.f); return a + (b - a) * t; } // Calc.ClampedMap
static float ascMod(float x, float m) { return fmodf(fmodf(x, m) + m, m); }
void ascStreaksCreate(bool dark, bool useMgr, float alpha) { // Streaks(manager)
	ascOn = true; ascDark = dark; ascUseMgr = useMgr; ascStreakAlpha = alpha; ascRoom = curRoom;
	DotNetRandom r; r.init(4711);
	for (AscStreak &p : ascP) {
		float num = 160.f + (24.f + r.nextFloat() * 120.f) * (r.next(2) ? 1.f : -1.f), num2 = r.nextFloat() * 436.f;
		p.x = num; p.y = num2; p.speed = ascMap(fabsf(num - 160.f), 0.f, 160.f, 0.25f, 1.f) * (600.f + r.nextFloat() * 1400.f); p.index = r.next(3); p.color = r.next(2);
	}
}
// AscendManager.FadeSnapTo -> SetSnowAlpha(1 - fade): the first Snow / RainFG / WindSnowFG of the Foreground (Level.Foreground.Get<T>()) fades out with the white / dark cover. Applied from ascUpdate every frame while the manager is
// active and once more (1) when it goes away (Removed: FadeSnapTo(0)). SetBloom(fade * 0.1) is applied in game.cpp (ascSnowAlpha), the dark variant's Parallax offsets / alpha in ascFadeSnapDark.
 // game.cpp (needs the Snow structs)
 // game.cpp: FadeSnapTo's dark branch (Parallax CameraOffset.Y -= 25 * target on the Background, Alpha = 1 - fade on the Foreground)
 // game.cpp: AscendManager.Removed's wipe-in
void ascUpdate() { if (!ascOn) return; if (ascRoom != curRoom) { ascOn = false; ascFade = ascFader = 0.f; ascSnowAlpha(1.f); if (ascDark) ascFadeSnapDark(0.f, 0.f); ascWipeIn(ascIndex, ascIntro, ascDark); return; /* Removed: FadeSnapTo(0) */ } for (AscStreak &p : ascP) p.y += p.speed * DT; if (ascUseMgr) ascSnowAlpha(1.f - ascFade); }
static uint32_t ascRgba(uint32_t rgb, float a) { int al = (int)(fminf(fmaxf(a, 0.f), 1.f) * 255.f + 0.5f); return (rgb << 8) | (uint32_t)al; }
void ascBackRender(float cx, float cy) { // AscendManager.Render
	(void)cx; (void)cy; if (!ascOn || !ascUseMgr || ascFade <= 0.f) return;
	rect(-10.f, -10.f, 340.f, 200.f, ascRgba(ascDark ? 0x000000u : 0x75A0ABu, ascFade));
}
void ascStreaksRender(float cx, float cy) { // Streaks.Render
	(void)cx; (void)cy; if (!ascOn) return;
	float a = (ascUseMgr ? ascFade : 1.f) * ascStreakAlpha; a = -(cosf((float)M_PI * a) - 1.f) / 2.f; // Ease.SineInOut
	if (a <= 0.f) return;
	static const uint32_t lite[2] = {0xFFFFFFu, 0xE69ECBu}, dark[2] = {0x041B44u, 0x011230u};
	const uint32_t *col = ascDark ? dark : lite;
	static int sl[3]; static bool init = false; if (!init) { init = true; for (int i = 0; i < 3; i++) { char n[48]; snprintf(n, sizeof n, "scenery/launch/slice%02d", i); sl[i] = findSub(n); } }
	for (const AscStreak &p : ascP) {
		int s = sl[p.index]; if (s < 0) continue;
		float px = ascMod(p.x, 320.f), py = -128.f + ascMod(p.y, 436.f);
		float sx = ascMap(p.speed, 600.f, 2000.f, 1.f, 0.25f) * ascMap(p.speed, 600.f, 2000.f, 1.f, 4.f), sy = ascMap(p.speed, 600.f, 2000.f, 1.f, 2.f) * ascMap(p.speed, 600.f, 2000.f, 1.f, 4.f);
		const Sub &u = subs[(size_t)s]; plat_alpha = a; drawSub(s, floorf(px), floorf(py), u.w / 2.f, u.h / 2.f, sx, sy, ascRgba(col[p.color], 1.f)); plat_alpha = 1.f;
	}
	rect(-10.f, -10.f, 26.f, 200.f, ascRgba(col[0], a)); rect(320.f - 16.f, -10.f, 26.f, 200.f, ascRgba(col[0], a));
}
void ascFaderRender() { if (ascOn && ascFader > 0.f) rect(-10.f, -10.f, 340.f, 200.f, ascRgba(ascDark ? 0x000000u : 0xFFFFFFu, ascFader)); } // Fader.Render
