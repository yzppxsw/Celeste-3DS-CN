// entity.cpp - live entities (Ent), held keys and the shared entity helpers.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ live entities
#include "game_internal.h"
 // Monocle Coroutine: pc + waitTimer
std::vector<Ent> ents;
// Keys the player carries (Leader/Follower); a key being used by a lock block keeps updating until its routine ends
std::vector<HeldKey> heldKeys;
#ifdef FX_SELFTEST
#endif
                      // entities/render_special_blocks.cpp
      // seeds.cpp
             bool playerUpdatesFirst = false; bool windFirst = false; // WindController is added before the Player by a fresh LoadLevel (start/respawn), after it by a transition
bool csBadeline = false, badelineSeen = false; // Old Site room 3 intro cutscene
std::set<std::string> sessFlags; // Session flags (CH3 NPC cutscenes)
std::map<std::string, int> sessCounters; // Session.Counters (Session.GetCounter / IncrementCounter / SetCounter; cutscenes/npc.cpp)
std::set<std::string> lvlVisited; // Session.LevelFlags: the rooms visited this session (the Old Site chaser's gates)
 // CS_CLUTTERB: the optional chat
const char *csFlag[CS_KINDS] = {"", "oshiro_resort_talked_1", "oshiro_resort_talked_2", "oshiro_resort_talked_3", "", "", "", "", "", "resort_theo", "oshiro_breakdown", "oshiro_resort_suite", "oshiro_resort_roof", "granny_1", "theoInMirror", "", "campfire_chat", "", "", "", "", "", "", "", "", "granny_outside"}; // session flag each NPC cutscene sets
 // the level-entry SpotlightWipe (Level.Begin: intro != Respawn/Fall): 1.8 s + the removal frame, its clock paused during engine freezes; blocks Level.CanPause through bin cursor 117 of a fresh Core A load (oracle dump: Wipe non-null 0-117, Start at 102 ignored, pause works at 120)
float wipeInLeft = 0; // Level.Wipe != null: blocks pausing (SpotlightWipe on entry, the 0.5 s wipe-in after a death reload)
bool levelPauseLock = false; // Level.PauseLock (CS00 / CS08 / CS10_Ending, Cassette.CollectRoutine, PicoConsole, UnlockedPico8Message, UnlockEverythingThingy; CompleteArea is sess.completed)
bool hubBoosting = false;     // Player.LastBooster.Ch9HubTransition && BoostingPlayer: Level.CanPause is false
bool levelSaveQuitDisabled = false; // Level.SaveQuitDisabled (CS08_Ending, CS10_Farewell, CS10_Ending)
bool levelCanRetry = true; // Level.CanRetry (AscendManager turns it off during the launch)
int ascendCs = 0; std::string ascendKey; int ascendOx = 0, ascendOy = 0; // CS07_Ascend running (AscendManager); dialogue key; Player.Position at its start
int talkOwner = -1; int csNpc = 0; bool hasFlag(const char *f) { return sessFlags.count(f) > 0; }
int dwState = 0; int dwTarget = 0; bool dwNext = false; // Player.DummyWalkTo of the running cutscene (0 idle, 1 starts next frame, 2 walking)
int goutStage = 0, goutTarget = 0, goutFacing = 0; float goutTimer = 0; // NPC09_Granny_Outside (CS_GRANNY09OUT) TalkRoutine: 0 first MoveNext pending, 1 waiting for OnGround, 2/3 DummyWalkToExact (pushed / first step of the nested enumerator), 4 the 0.5s wait + ZoomTo (presentation only), 5 the textbox can open
// Level.Zoom / ZoomTarget / ZoomFocusPoint / ScreenPadding (Level.cs): the final blit of the 320x180 gameplay buffer is scaled about a focus-derived origin.
float lvZoom = 1.f, lvZoomTarget = 1.f, lvZoomFx = 160.f, lvZoomFy = 90.f, lvScreenPadding = 0.f;
void zoomResetState() { lvZoom = lvZoomTarget = 1.f; lvZoomFx = 160.f; lvZoomFy = 90.f; } // Level.ResetZoom
void zoomBegin() { // Level.Render: val3 = (320, 180) / ZoomTarget; val4 = ZoomTarget != 1 ? (Focus - val3 / 2) / (val2 - val3) * val2 : 0; scale = Zoom * ((320 - 2 pad) / 320); offset (pad, pad * 0.5625)
	float num = lvZoom * ((320.f - lvScreenPadding * 2.f) / 320.f);
	if (num == 1.f && lvScreenPadding == 0.f) { plat_zoomOn = false; return; }
	float cx = 0.f, cy = 0.f;
	if (lvZoomTarget != 1.f) { float w3 = 320.f / lvZoomTarget, h3 = 180.f / lvZoomTarget; cx = (lvZoomFx - w3 / 2.f) / (320.f - w3) * 320.f; cy = (lvZoomFy - h3 / 2.f) / (180.f - h3) * 180.f; }
	plat_zoomOn = true; plat_zoomS = num; plat_zoomCx = cx; plat_zoomCy = cy; plat_zoomOx = lvScreenPadding; plat_zoomOy = lvScreenPadding * 0.5625f;
}
void zoomEnd() { plat_zoomOn = false; }
// ------------------------------------------------------------------ Level.ZoomTo / ZoomAcross / ZoomBack / ResetZoom / ZoomSnap (Level.cs; applied in game_render through plat_view)
static float csLerp(float a, float b, float t) { return a + (b - a) * t; }
Coro csZoomTo(float fx, float fy, float zoom, float dur) { // Level.ZoomTo(screenSpaceFocusPoint, zoom, duration)
	lvZoomFx = fx; lvZoomFy = fy; lvZoomTarget = zoom;
	float from = lvZoom;
	for (float p = 0.f; p < 1.f; p += DT / dur) { lvZoom = csLerp(from, lvZoomTarget, easeSineInOut(fminf(fmaxf(p, 0.f), 1.f))); co_await waitFrame(); }
	lvZoom = lvZoomTarget;
}
Coro csZoomAcross(float fx, float fy, float zoom, float dur) { // Level.ZoomAcross
	float fromZoom = lvZoom, fromFx = lvZoomFx, fromFy = lvZoomFy;
	for (float p = 0.f; p < 1.f; p += DT / dur) {
		float n = easeSineInOut(fminf(fmaxf(p, 0.f), 1.f));
		lvZoom = lvZoomTarget = csLerp(fromZoom, zoom, n); lvZoomFx = csLerp(fromFx, fx, n); lvZoomFy = csLerp(fromFy, fy, n);
		co_await waitFrame();
	}
	lvZoom = lvZoomTarget; lvZoomFx = fx; lvZoomFy = fy;
}
Coro csZoomBack(float dur) { // Level.ZoomBack: Zoom eases to 1 while ZoomTarget / the focus stay, then ResetZoom
	float from = lvZoom;
	for (float p = 0.f; p < 1.f; p += DT / dur) { lvZoom = csLerp(from, 1.f, easeSineInOut(fminf(fmaxf(p, 0.f), 1.f))); co_await waitFrame(); }
	zoomResetState();
}
void csZoomSnap(float fx, float fy, float zoom) { lvZoomFx = fx; lvZoomFy = fy; lvZoomTarget = lvZoom = zoom; } // Level.ZoomSnap
void csResetZoom() { zoomResetState(); } // Level.ResetZoom

float darkRoomAlpha = 0.75f; // Session.DarkRoomAlpha (CS05_SeeTheo lowers it to 0.3)
float lightAlpha = 0.05f; float lightAdd = 0; // Level.Lighting.Alpha, Session.LightingAlphaAdd
 // centre (world), Color 0xRRGGBBAA, Alpha * InSolidAlphaMultiplier, StartRadius, EndRadius
std::vector<LgLight> lgLights;                                      // the lights of this frame (entities add them while they draw)
  std::string sessColorGrade; // fxlevel.cpp (Session.ColorGrade)
float glitchValue = 0.f, glitchTimer = 0.f, glitchSeed = 0.f, glTwT = -1.f, glTwFrom = 0.f; // Glitch.Value; Level.glitchTimer / glitchSeed (bloom.cpp applies it); glTw* = the TempleBigEyeball.Burst tween (0.5 s, from -> 0)
float distortAnxiety = 0.f, distortAnxietyOriginX = 0.f, distortAnxietyOriginY = 0.f, distortGameRate = 1.f; // Distort.Anxiety / AnxietyOrigin / GameRate (distort.cpp runs the pass)
std::vector<DisplacementBurst> dispBursts;
DisplacementBurst &displacementAddBurst(float x, float y, float duration, float radiusFrom, float radiusTo, float alpha) { // AddBurst: the circle texture is 2 * radius wide
	dispBursts.push_back({x, y, duration, 0.f, radiusFrom, radiusTo, alpha, 0.f}); // scale = radius / (Width / 2): kept as the radius itself (texture size not packed)
	return dispBursts.back();
}
 // fxlevel.cpp
 // entities/render_special_blocks.cpp: Player -> (platformByPriority as DreamBlock).FootstepRipple(position)
   // decalfx.cpp
bool mrSuppress = false; // mirror.cpp: while the MirrorSources target is drawn, entities do not register lights / bloom points
bool lgInSpotlight = false; float lgNonSpotMul = 1.f; // LightingRenderer.inSpotlight / nonSpotlightAlphaMultiplier (SetSpotlight / UnsetSpotlight)
void lightingAdd(float x, float y, uint32_t color, float alpha, float startR, float endR, bool spot) { if (mrSuppress) return; lgLights.push_back({x, y, color, alpha, startR, endR, spot}); }
 // bloom.cpp: a BloomPoint of this frame
    int windRoom = -1; // room whose bounds Level.Bounds still reports while a transition begins
int windPending = -2; // pattern the new room's controller will get when its TransitionRoutine runs (-1: only the start pattern)
      // talkui.cpp // TalkComponent.PlayerOver; NPC cutscene running (CS_*)
bool csSuite = false; // CS03_OshiroMasterSuite runs (the pause menu's skip fade is 3 frames longer, measured)
bool csEnd2 = false; // Old Site room 13: end_oldsite_dream event trigger entered
int csPending = 0; // a cutscene entity was added: it takes control of the player one frame later
bool skipDreamBlocks = false; // CollideCheck<Solid, DreamBlock>: solids that are not dream blocks
        // grabby.cpp
  // seeker.cpp: RecoverBlast
int hubTransitionRoom = -1; float hubBubbleAlarm = 0.f; // Booster.Ch9HubTransition: the 2 s alarm before the timeline_bubble_to_remembered sfx
   // SpeedRing (below movingPlatformLineDraw)
    // ascend_fx.cpp (included by objects.cpp)
        // cutscenes/runtime.cpp / cutscenes/ch5.cpp
   // cutscenes/ch3_ch4.cpp: MrOshiroDoor
   // cutscenes/ch3_ch4.cpp: ResortMirror
   // cutscenes/ch3_ch4.cpp: ClutterDoor
    // cutscenes/ch0_ch2.cpp: DreamMirror
 // summit.cpp (included from objects.cpp)
       // oldsites.cpp (included from objects.cpp)
    // birds.cpp (included from objects.cpp)
          // entities/render_sprites.cpp

bool grabToggle = false, grabPrev = false; // Input.grabToggle
 // defined in settings.cpp (Settings.GrabMode)
  // settings.cpp: the binding table
bool plIgnoreJT = false; // Player.IgnoreJumpThrus (ReflectionFall)
                                                     // entities/final_boss.cpp: 6A room-clear + post-update shot/beam spawner (entities/final_boss.cpp defines them; see objects.cpp)
 bool noRefills = false;    int sessCoreMode = 0; /* Level.CoreMode (declared early, see surfaceIndexAt) / Session.CoreMode: 0 none, 1 hot, 2 cold */ bool pendingSpawnFacing = false, roomIntroTypeAllowsFlip = true;  // First solid overlapping the rect: -2 = tiles, >=0 entity index, -1 none. `skip` excludes a moving solid.
int solidFirst(int l, int t, int r, int b, int skip) {
	if (tilesRect(l, t, r, b)) return -2;
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if ((int)i == skip || e.removed || !e.collidable || !e.isSolid()) continue;
		if (skipDreamBlocks && e.type == E_DREAMBLOCK) continue;
		if (overlap(l, t, r, b, e.l(), e.t(), e.r(), e.b())) return (int)i;
	}
	return -1;
}
bool solidAny(int l, int t, int r, int b, int skip) { return solidFirst(l, t, r, b, skip) != -1; }
bool solidPoint(int x, int y) { return solidAny(x, y, x + 1, y + 1); }
int jumpThruOutside(int l, int t, int r, int b, int curT, int curB) {
	// CollideFirstOutside<JumpThru>: overlaps at target but not at the current position (same x-span)
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if (e.removed || !e.collidable || !e.isJumpThru() || plIgnoreJT) continue;
		if (overlap(l, t, r, b, e.l(), e.t(), e.r(), e.b()) && !overlap(l, curT, r, curB, e.l(), e.t(), e.r(), e.b()))
			return (int)i;
	}
	return -1;
}
int dreamBlockAt(int l, int t, int r, int b) {
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if (!e.removed && e.collidable && e.type == E_DREAMBLOCK && overlap(l, t, r, b, e.l(), e.t(), e.r(), e.b())) return (int)i;
	}
	return -1;
}
// Monocle Collide.RectToCircle: circle overlaps rect [l,r) x [t,b)
bool rectCircle(float l, float t, float r, float b, float cx, float cy, float rad) {
	if (cx >= l && cx < r && cy >= t && cy < b) return true;
	float nx = fmaxf(l, fminf(cx, r)), ny = fmaxf(t, fminf(cy, b));
	float dx = cx - nx, dy = cy - ny;
	return dx * dx + dy * dy < rad * rad;
}
float angleApproach(float val, float target, float maxMove) {
	float d = target - val;
	while (d > (float)M_PI) d -= (float)(M_PI * 2);
	while (d <= -(float)M_PI) d += (float)(M_PI * 2);
	if (fabsf(d) < maxMove) return target;
	return val + fmaxf(-maxMove, fminf(d, maxMove));
}
bool jumpThruAt(int l, int t, int r, int b) {
	for (const Ent &e : ents)
		if (!e.removed && e.collidable && e.isJumpThru() && !plIgnoreJT && overlap(l, t, r, b, e.l(), e.t(), e.r(), e.b())) return true;
	return false;
}
