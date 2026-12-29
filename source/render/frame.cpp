// frame.cpp - the frame: render phase profiler and game_render (draw order of a frame).
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"
void game_set_bottom_hud(bool on) { hudBottom = on; }
#if !defined(__3DS__) || defined(CELESTE_DEBUG)
// Render phase profiler (host bench, CELESTE_DEBUG 3DS builds): CPU time and draw calls per game_render phase, summed until game_rprof_report().
static const char *rpName[32]; static double rpUs[32]; static long rpDraws[32]; static int rpN = 0, rpIdx = 0, rpFrames = 0, rpD0 = 0; static double rpT0 = 0;
static void rpMark(const char *name) {
	double t = plat_prof_us();
	if (rpIdx > 0) { rpUs[rpIdx - 1] += t - rpT0; rpDraws[rpIdx - 1] += drawCalls - rpD0; }
	if (name && rpIdx < 32) { rpName[rpIdx] = name; rpIdx++; if (rpIdx > rpN) rpN = rpIdx; }
	rpT0 = t; rpD0 = drawCalls;
}
#define RP(name) rpMark(name)
#ifdef CELESTE_REMOTE // time per entity type: [0] update (updateEntities), [1] draw (both entity passes)
double g_epUs[2][256]; long g_epN[2][256]; static long epFrames = 0;
double g_tentUs[2]; // ReflectionTentacles: [0] update (vertex build), [1] render
int g_hwSkip = 0; // script `skip <mask>`: 1 tentacles, 2 stylegrounds, 4 crystal spinners are not drawn (A/B cost)
void game_eprof_report(char *buf, size_t n) {
	size_t o = 0; const long f = epFrames ? epFrames : 1;
	for (int k = 0; k < 2; k++) {
		o += snprintf(buf + o, n - o, "== entity %s, top types (type: us per frame / entities per frame):\n", k ? "draw" : "update");
		for (int r = 0; r < 14 && o + 64 < n; r++) { int best = -1; for (int t = 0; t < 256; t++) if (g_epUs[k][t] > 0 && (best < 0 || g_epUs[k][t] > g_epUs[k][best])) best = t; if (best < 0) break; o += snprintf(buf + o, n - o, "  %d: %.0f / %.1f\n", best, g_epUs[k][best] / f, (double)g_epN[k][best] / f); g_epUs[k][best] = -1; }
	}
	if (o + 96 < n) snprintf(buf + o, n - o, "== reflection tentacles: update %.0f us, render %.0f us per frame (skip mask %d)\n", g_tentUs[0] / f, g_tentUs[1] / f, g_hwSkip);
	g_tentUs[0] = g_tentUs[1] = 0;
	for (int k = 0; k < 2; k++) for (int t = 0; t < 256; t++) { g_epUs[k][t] = 0; g_epN[k][t] = 0; }
	epFrames = 0;
}
void game_eprof_frame() { epFrames++; }
#endif
void game_rprof_report(char *buf, size_t n) {
	size_t o = 0; int f = rpFrames ? rpFrames : 1;
	for (int i = 0; i < rpN && o < n; i++) if (rpDraws[i] || rpUs[i] / f >= 5) o += snprintf(buf + o, n - o, "%s %.0fus/%ld ", rpName[i], rpUs[i] / f, rpDraws[i] / f);
	if (o == 0 && n) buf[0] = 0;
	for (int i = 0; i < 32; i++) { rpUs[i] = 0; rpDraws[i] = 0; } rpFrames = 0;
}
#else
#define RP(name) ((void)0)
#endif

static void game_render_inner();
// Frame pipelining: once enough draws are recorded since the last hand-over, submit them to the GPU so it renders them while the CPU builds the rest of the frame
static int pipeLast = 0;
static void pipeSplit() { if (drawCalls - pipeLast >= 250) { pipeLast = drawCalls; plat_submit(); } }
#ifdef __3DS__
const char *game_perf_phase() {
	if (uiMode != UI_PLAY) return "menu";
	if (pauseMenu.on || pauseMenu.giveUp) return "pause";
	if (player.dead) return "death";
	if (trans.active) return "transition";
	return "play";
}
#endif
bool game_playing() { return uiMode == UI_PLAY && !tas.active; }
bool game_stereo_allowed() { return !tas.active; }
bool game_stereo_mountain() { return uiMode == UI_OVERWORLD || uiMode == UI_REFLFALL; }
void game_render() {
	game_render_inner(); saveIconRender(); fileErrorRender();
	plat_stereo_layer(STEREO_WORLD);
} // SaveLoadIcon: a HUD / Global entity drawn over every scene
static void game_render_inner() {
	drawCalls = 0; tcFrame++; clSerial++; pipeLast = 0;
#if !defined(__3DS__) || defined(CELESTE_DEBUG)
	rpIdx = 0; rpFrames++;
#endif
	if (!tas.active && uiMode != UI_PLAY) {
		plat_stereo_begin();
		uiRender();
		return;
	}
	float cx = floorf(camX) + (float)lvShakeX, cy = floorf(camY) + (float)lvShakeY; // Level.Render: Camera.Position += ShakeVector
	lightningBeforeRender(); // LightningRenderer: BeforeRenderHook (the bolts into GameplayBuffers.Lightning)
	mirrorBeforeRender(); // DreamMirror: BeforeRenderHook (the reflection buffer)
	zoomBegin(); // the world below is the gameplay buffer; the HUD / wipes / overlays after it are not zoomed
	styExtraTop = settings.ScreenFit == 0 ? 6.f : 0.f; styExtraBottom = settings.ScreenFit == 0 ? 7.f : 0.f; // screen-fit Backdrop: the 7 / 8 spare screen rows are 5.6 / 6.4 world rows
	// The stereo backdrop is resolved before the Level effects target opens. Never replay
	// entity draws or updates for the other eye: render-side timers and RNG must run once.
	bool stereo = plat_stereo_begin();
	bool bl = !stereo && bloomBegin();
	if (styBg.coverIndex(cx, cy) >= 0) { // an opaque image layer paints the whole screen: no background colour
	} else if (styBg.firstCoversView()) { // an opaque backdrop (the Old Site stars) paints the whole view: only the screen-fit rows outside it need the background colour
		if (styExtraTop > 0.f) rect(0, -styExtraTop, VIEW_W, styExtraTop, styBgColor);
		if (styExtraBottom > 0.f) rect(0, VIEW_H, VIEW_W, styExtraBottom, styBgColor);
	} else rect(0, -styExtraTop, VIEW_W, VIEW_H + styExtraTop + styExtraBottom, styBgColor); // Level.BackgroundColor
	RP("bgStyle");
#ifdef CELESTE_REMOTE
	if (!(g_hwSkip & 2))
#endif
	styBg.render(cx, cy); // Level.Background
	if (stereo) {
		plat_stereo_layer(STEREO_SKY, assists().MirrorMode != 0);
		bl = bloomBegin();
	}
	bool lgOn = lightingBegin(); // GameplayBuffers.Gameplay starts here (Background above stays on the screen): the world below goes into the target when lighting is on
	backgroundFadeInRender(); // BackgroundFadeIn (depth 10100)
	tentaclesRender(0, cx, cy); // ReflectionTentacles layers 3 / 2 (depth 10011 / 10010)
	if (wbPlayerBehind) player.render(cx, cy); // Player.Depth = 10001: behind the background tiles (WhiteBlock)
	lsRender(cx, cy); // LightningStrike (depth 10010)
	RP("bgTiles");
	drawTiles(1, cx, cy);
	movingPlatformLinesRender(cx, cy); // MovingPlatformLine (depth 9001)
	RP("bgDecals");
	for (const Room &r : map.rooms)
		if (r.right() > cx && r.left() < cx + VIEW_W && r.bottom() > cy && r.top() < cy + VIEW_H) drawDecals(r.bgDecals, cx, cy);
	tentaclesRender(1, cx, cy); // ReflectionTentacles layer 1 (depth 8990)
	ascBackRender(cx, cy); // AscendManager.Render (depth 8900)
	RP("partBG");
	particlesRender(PS_BG, cx, cy); // Level.ParticlesBG (depth 8000)
	ascStreaksRender(cx, cy); // AscendManager.Streaks (depth 20)
	pipeSplit();
	// Keep shared light/distortion buffers intact. WhiteBlock can place the player behind
	// the wall tiles, so in that case the entire wall pass also stays at screen depth.
	if (stereo && !lgOn && !bl && !wbPlayerBehind) plat_stereo_layer(STEREO_SCENERY);
	RP("entsBack");
	cassettePassDraw(cx, cy, false);
#ifdef CELESTE_REMOTE
	for (const Ent &e : ents) { const int t = e.type & 255; const double a = plat_prof_us(); drawEntity(e, cx, cy, false); g_epUs[1][t] += plat_prof_us() - a; g_epN[1][t]++; }
#else
	for (const Ent &e : ents) drawEntity(e, cx, cy, false);
#endif
	speedRingsRender(cx, cy); // SpeedRing (depth 0)
	mirrorRender(cx, cy); // MirrorSurfaces (depth 9490)
	for (const Ent &e : ents) { if (e.removed) continue; if (e.type == E_TEMPLEMIRROR) templeMirrorDraw(e, cx, cy, 1); else if (e.type == E_PORTAL) portalDraw(e, cx, cy, 1); } // the parts above the reflection
	RP("debrisBerryTrailActors");
	debrisRender(cx, cy); // Debris (depth 2000)
	mbDebrisRender(cx, cy); // MoveBlock.Debris (Actor, depth 0)
	bbDebrisRender(cx, cy); // BounceBlock.BreakDebris / RespawnDebris (depth 0)
	berriesRender(cx, cy);
	trailRender(cx, cy, false); // TrailManager.Snapshot (depth Entity.Depth + 1)
	dsRenderAll(cx, cy, false); // BadelineOldsite (depth >= 0)
	actorsRender(cx, cy, false);
	RP("player");
	if (!wbPlayerBehind) player.render(cx, cy);
	RP("partMid");
	particlesRender(PS_MID, cx, cy); // Level.Particles (depth -8000)
	RP("spinners");
#ifdef CELESTE_REMOTE
	if (!(g_hwSkip & 4))
#endif
	crystalSpinnersRender(cx, cy); // CrystalStaticSpinner Border / filler / images (depth -8498 / -8499 / -8500)
	crystalDebrisRender(cx, cy); // CrystalDebris (depth -9990)
	RP("trailActorsFront");
	trailRender(cx, cy, true);
	dsRenderAll(cx, cy, true); // BadelineOldsite (depth < 0)
	actorsRender(cx, cy, true);
	dustEdgesRender(cx, cy); // DustEdges (Depth -48)
	RP("entsFront");
	cassettePassDraw(cx, cy, true);
#ifdef CELESTE_REMOTE
	for (const Ent &e : ents) { const int t = e.type & 255; const double a = plat_prof_us(); drawEntity(e, cx, cy, true); g_epUs[1][t] += plat_prof_us() - a; }
	game_eprof_frame();
#else
	for (const Ent &e : ents) drawEntity(e, cx, cy, true);
#endif
	skBlastRender(cx, cy); // RecoverBlast (depth -199)
	pipeSplit();
	RP("fgTiles");
	drawTiles(0, cx, cy);
	RP("aniTiles");
	aniTilesRender(cx, cy); // AnimatedTiles of SolidTiles (grass tops)
	clutterAbsorbRender(cx, cy); // ClutterAbsorbEffect (depth -10001)
	iceTilesRender(cx, cy); // IceTileOverlay (depth -10010)
	confettiRender(cx, cy); // SummitCheckpoint.ConfettiRenderer (depth -10010)
	RP("fgDecals");
	for (const Room &r : map.rooms)
		if (r.right() > cx && r.left() < cx + VIEW_W && r.bottom() > cy && r.top() < cy + VIEW_H) drawDecals(r.fgDecals, cx, cy);
	gondolaDrawFront(cx, cy); // Gondola (depth -10500)
	RP("partFG");
	particlesRender(PS_FG, cx, cy); // Level.ParticlesFG (depth -50000)
	RP("fgDebris");
	// ForegroundDebris (depth -999900) sits above the stone tiles and the fg decals, just under Top
	for (const Ent &e : ents) {
		if (e.type != E_FOREGROUND_DEBRIS || e.removed || !e.visible) continue;
		float sx = (float)e.x - cx, sy = (float)e.y - cy;
		if (sx < -96 || sx > VIEW_W + 96 || sy < -96 || sy > VIEW_H + 96) continue;
		if (getenv("FGDBG")) { fprintf(stderr, "fgpass f%d e=%d,%d sx=%.0f sy=%.0f\n", frameCounter, e.x, e.y, sx, sy); rect(sx, sy, 12, 12, 0xFF0000FF); }
		decoForegroundDebrisDraw(e, cx, cy, true);
	}
	lightningRender(cx, cy); // LightningRenderer: Depth -1000100
	pipeSplit();
	RP("hahaTentSandwich");
	hahaRender(cx, cy); // Hahaha: Depth -10001
	assistSolidOutlineRender(cx, cy); // SolidOnInvinciblePlayer.Outline (depth -10)
	tentaclesRender(2, cx, cy); // ReflectionTentacles layer 0 (depth -1000000)
	sandwichRender(cx, cy);     // SandwichLava (depth -1000000)
	risingLavaRender(cx, cy);   // RisingLava (depth -1000000)
	cassCollectRenderItem(cx, cy); // Cassette while it flies (depth -1000000)
	fhRenderWorld(cx, cy); // FormationBackdrop / AbsorbOrbs / the bird of the fake heart cutscene
	if (lgOn) lightingEnd(cx, cy); // Level.Lighting: darkness subtracted, the Gameplay buffer over the Background
	if (bl) bloomApply(cx, cy); // Level.Bloom.Apply(Level), before the Foreground
	RP("fgStyle");
#ifdef CELESTE_REMOTE
	if (!(g_hwSkip & 2))
#endif
	styFg.render(cx, cy); // Level.Foreground
	seedsRender(cx, cy); // StrawberrySeed (Depth -100 / -1000000 / -2000002) + CSGEN FormationBackdrop
	if (bl) glitchApplyLevel(); // Glitch.Apply(Level) after the Foreground (Level.Render)
	dashAssistRender(cx, cy); // Level.Render: the PlayerDashAssist arrow while DashAssistFreeze
	if (bl) bloomEnd(); // the Level target over the screen (zoomed)
	gradeApproxApply(); // ColorGrade, Approximate mode (nothing to do otherwise)
	if (gradeTestMode) gradeTestDraw(); // debug autorun only
	grabbyRender(cx, cy); // GrabbyIcon (depth -1000001)
	ascFaderRender(); // Fader (depth -1000010)
	RP("hud");
	zoomEnd();
	if (stereo && (pauseMenu.on || pauseMenu.giveUp)) plat_stereo_layer(STEREO_SCENERY);
	if (lvlSnow) lvlSnow->render(); peTextRender(); // Level.Render: HiresSnow and the ending text are drawn after the zoomed level buffer (not zoomed)
#ifdef FX_SELFTEST
	fxSelfTest();
#endif
	if (!tas.active) { csOverlayRender(); uiOverlay(); hudRender(); hudDraw(); talkUiRender(cx, cy); memorialHud(); coreMessageHud(); cassCollectHud(); fhHud(); wdHud(); lookoutHud(); miniTextboxRender(); birdGuiRender(cx, cy); deathWipeRender(); }
	RP(nullptr);
}
