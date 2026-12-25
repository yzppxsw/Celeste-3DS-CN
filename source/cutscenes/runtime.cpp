// cutscenes/runtime.cpp - generic cutscene runtime: CutsceneEntity (one script at a time = Level.InCutscene), script actors (NPC sprites),
// dialogue with textbox events (Textbox.Say(dialog, events...)), screen fade, camera control and Player helpers.
//
// A cutscene is a C++20 coroutine (Coro) written like the decomp's IEnumerator:
//     static Coro csSomething() {            // CSxx_Name.Cutscene(Level)
//         co_await sub(csPlayerWalkTo(200));  // yield return Level.Player.DummyWalkTo(200)
//         co_await waitSeconds(0.5f);         // yield return 0.5f
//         co_await sub(csSay("CH1_FOO"));     // yield return Textbox.Say("CH1_FOO")
//     }
// Start it with csStart("name", csSomething(), onEnd). onEnd(wasSkipped) is CutsceneEntity.OnEnd; it also runs when the
// pause menu skips the scene (csSkip), so it must leave the world in the end state.
// Included after ui.cpp (needs the textbox) and before objects.cpp. Nothing here runs unless a script was started, so TAS
// playback is unaffected.
#include "game_internal.h"

// ------------------------------------------------------------------ cutscene runner
 // keep: an entity's own Coroutine that outlives the cutscene (NPC walks, falling grates)
std::deque<CsSide> csSides;              // detached coroutines (silent textbox triggers, background actor routines)
std::function<void()> csPostStep; // the entity's own Update() body after its Coroutine component (CS04_Gondola.Update)
Coro csCo; static std::function<void(bool)> csOnEnd; static std::string csNameRun; int csStartFrame = -1;
void csSideStart(Coro &&c, bool keep) { csSides.emplace_back(); csSides.back().keep = keep; csSides.back().co.start(std::move(c)); }

void csStart(const char *name, Coro &&c, std::function<void(bool)> onEnd, bool skippable) {
	csCo.start(std::move(c)); csOnEnd = onEnd; csNameRun = name; csRunning = true; csSkippable = skippable; csStartFrame = frameCounter;
	game_log("cutscene %s", name);
}
void csEnd(bool skipped) { // CutsceneEntity.EndCutscene: OnEnd, then the entity removes itself
	if (!csRunning) return;
	csRunning = false; csCo.cancel();
	auto f = csOnEnd; csOnEnd = nullptr; csPostStep = nullptr;
	if (skipped) zoomResetState(); // Level.SkipCutscene: resetZoomOnSkip
	if (f) f(skipped);
	for (size_t i = 0; i < csSides.size();) { if (csSides[i].keep) i++; else csSides.erase(csSides.begin() + (long)i); }
}
void csStep() { // CutsceneEntity.Update (the coroutine component): runs with the level
	for (size_t i = 0; i < csSides.size(); i++) { csSides[i].co.update(); if (csSides[i].co.finished) { csSides.erase(csSides.begin() + i); i--; } }
	if (!csRunning) return;
	if (csStartFrame == frameCounter) return; // Scene.Add during this frame's update: the entity's Coroutine first runs next frame
	csCo.update();
	if (csPostStep) csPostStep();
	if (csCo.finished || (!csCo.h && !csCo.active)) csEnd(false);
}
void csSkip() { if (csRunning) { game_log("skip cutscene %s", csNameRun.c_str()); csEnd(true); } }

// ------------------------------------------------------------------ screen fade / flash (FadeWipe, Level.Flash)
uint32_t csFadeColor = 0x000000FF; float csFadeAlpha = 0, csFlashAlpha = 0; static uint32_t csFlashColor = 0xFFFFFFFF;
Coro csFadeTo(float target, float dur, uint32_t color) { // FadeWipe-like: alpha tween
	csFadeColor = color; float from = csFadeAlpha, t = 0;
	if (dur <= 0) { csFadeAlpha = target; co_return; }
	while (t < dur) { t += RAW_DT; csFadeAlpha = from + (target - from) * fminf(t / dur, 1.f); co_await waitFrame(); }
	csFadeAlpha = target;
}
float csWipeLeft = 0;
void csWipeHold(float dur) { csWipeLeft = dur + 2.f * DT; } // ScreenWipe.Update: Percent reaches 1, then one update sets Completed and the next removes it. Level.Wipe is one slot: the newest wins
static Coro csWipeAlpha(bool wipeIn, float dur, uint32_t color) { // FadeWipe.Render: WipeColor * (WipeIn ? 1 - CubeIn(p) : CubeOut(p))
	csFadeColor = color;
	for (float t = 0.f; t < dur;) { t += RAW_DT; float p = fminf(t / dur, 1.f); csFadeAlpha = wipeIn ? 1.f - easeCubeIn(p) : easeCubeOut(p); co_await waitFrame(); }
	csFadeAlpha = wipeIn ? 0.f : 1.f;
}
Coro csFadeWipe(bool wipeIn, float dur, uint32_t color) { csWipeHold(dur); return csWipeAlpha(wipeIn, dur, color); } // not itself a coroutine: the wipe exists from this call on, also when started on the side
void csFlash(uint32_t color) { csFlashColor = color; csFlashAlpha = (float)(color & 255u) / 255.f; } // Level.Flash(color): the Color's alpha is the start alpha (Color.White * 0.5)
std::vector<void (*)()> csTickHooks; // per-frame entity logic of HUD-layer scene entities (the portal's Fader, ...)
void csOverlayUpdate() { if (csFlashAlpha > 0) csFlashAlpha = fmaxf(csFlashAlpha - RAW_DT * 3.f, 0.f); for (auto f : csTickHooks) f(); }
std::vector<std::function<void()>> csHudHooks;   // HUD-layer entities of the cutscenes (Selfie, memo pages, ...): drawn over the level, under the textbox
void csOverlayRender() {
	for (auto &f : csHudHooks) f();
	if (csFadeAlpha > 0) { uint32_t c = (csFadeColor & 0xFFFFFF00) | (uint32_t)(fminf(csFadeAlpha, 1.f) * 255); screenCover(c); }
	if (csFlashAlpha > 0) { uint32_t c = (csFlashColor & 0xFFFFFF00) | (uint32_t)(fminf(csFlashAlpha, 1.f) * 255); screenCover(c); }
}

// ------------------------------------------------------------------ camera
bool csCamFree = false;                  // Level.Camera driven by the script (the follow-player update is off)
Coro csCamTo(float tx, float ty, float dur, EaseFn ease) { // CutsceneEntity.CameraTo (default Ease.CubeInOut)
	csCamFree = true; float fx = camX, fy = camY;
	for (float p = 0.f; p < 1.f; p += DT / dur) { float e = ease(p); camX = fx + (tx - fx) * e; camY = fy + (ty - fy) * e; co_await waitFrame(); }
	camX = tx; camY = ty;
}
void csCamSnapToPlayer() { cameraTargetAt(player.x, player.y, &camX, &camY); }
void csCamRelease() { csCamFree = false; }

// ------------------------------------------------------------------ dialogue
// Textbox.Say(dialog, events): {trigger n} closes the box, runs events[n], then reopens it; {silent_trigger n} runs it on the side.
Coro csSay(const char *key, std::vector<std::function<Coro()>> events) {
	tbEvents = std::move(events); tbTrig = -1; tbEventDone = false;
	if (!dialogLoad(key)) { game_log("dialog %s missing", key); co_return; }
	tbCsOwned = true;
	while (tb.active) {
		if (tbTrig >= 0) {
			int idx = tbTrig; bool silent = tbTrigSilent; tbTrig = -1;
			if (idx < (int)tbEvents.size() && tbEvents[idx]) {
				if (silent) csSideStart(tbEvents[idx]());
				else co_await sub(tbEvents[idx]());
			}
			if (!silent) tbEventDone = true;
		}
		co_await waitFrame();
	}
	tbCsOwned = false;
}

// ------------------------------------------------------------------ session flags
void csSetFlag(const char *f) { sessFlags.insert(f); }
bool csHasFlag(const char *f) { return sessFlags.count(f) > 0; }

// ------------------------------------------------------------------ Player helpers (Player.Dummy*, StateMachine, Sprite)
Coro csPlayerWalkTo(float x, bool backwards, float speedMult, bool keepWalkingIntoWalls) { // Player.DummyWalkTo
	Player &p = player; p.setState(StDummy);
	if (fabsf((float)p.x - x) > 4 && !p.dead) {
		p.dummyMoving = true;
		if (backwards) p.facing = sgn((float)p.x - x); else p.facing = sgn(x - (float)p.x);
		while (fabsf(x - (float)p.x) > 4 && !p.dead && (keepWalkingIntoWalls || !p.collideAt(p.x + sgn(x - (float)p.x), p.y))) {
			p.spdX = approach(p.spdX, sgn(x - (float)p.x) * 64.f * speedMult, 1000.f * DT);
			co_await waitFrame();
		}
		p.dummyMoving = false;
	}
}
Coro csPlayerWalkToExact(int x, bool facingAway, float speedMult) { // Player.DummyWalkToExact
	Player &p = player; p.setState(StDummy);
	if (p.x == x) co_return;
	p.dummyMoving = true;
	int dir = sgn((float)(x - p.x));
	p.facing = facingAway ? -dir : dir;
	int last = sgn((float)(p.x - x));
	while (p.x != x && !p.dead && !p.collideAt(p.x + p.facing, p.y)) {
		p.spdX = approach(p.spdX, (float)sgn((float)(x - p.x)) * 64.f * speedMult, 1000.f * DT);
		int num = sgn((float)(p.x - x));
		if (num != last) { p.x = x; break; } // overshoot: snap onto the target
		last = num;
		co_await waitFrame();
	}
	p.spdX = 0; p.dummyMoving = false;
}
Coro csPlayerRunTo(float x, bool fastAnim) { // Player.DummyRunTo
	Player &p = player; p.setState(StDummy);
	if (fabsf((float)p.x - x) > 4) {
		p.dummyMoving = true; p.facing = sgn(x - (float)p.x);
		while (fabsf(x - (float)p.x) > 4 && !p.dead && !p.collideAt(p.x + p.facing, p.y)) {
			p.spdX = approach(p.spdX, sgn(x - (float)p.x) * (fastAnim ? 90.f : 64.f), 1000.f * DT);
			co_await waitFrame();
		}
		p.dummyMoving = false;
	}
}
void csPlayerFreeze() { player.setState(StDummy); player.spdX = player.spdY = 0; } // StateMachine.State = StDummy; Speed = Zero
void csPlayerRelease() { if (player.state == StDummy) player.setState(StNormal); player.dummyMoving = false; } // StateMachine.State = StNormal
Coro csWaitPlayerGround() { while (!player.dead && !player.onGroundAt(player.x, player.y)) co_await waitFrame(); }

// ------------------------------------------------------------------ script actors (NPC entities: Sprite + position)
// NPCs created by cutscenes / room load. Cleared with the room unless a cutscene is running.
std::deque<Actor> actors;
 // TrailManager.Add(entity, color, duration) (cutscenes/effects.cpp)
Actor &actorAdd(const char *spriteId, float x, float y, const char *tag) {
	actors.emplace_back(); Actor &a = actors.back(); a.spr.create(spriteId); a.x = x; a.y = y; a.tag = tag; a.mirror = !strcmp(spriteId, "theo") || !strcmp(spriteId, "granny") || !strcmp(spriteId, "oshiro");
	a.autoAnim = !strcmp(spriteId, "badeline");
	if (!strcmp(spriteId, "badeline")) { a.lgC = 0xDB7093FFu; a.lgY = -8.f; a.lgS = 20.f; a.lgE = 60.f; }                  // BadelineDummy: VertexLight((0, -8), PaleVioletRed, 1, 20, 60)
	else if (!strcmp(spriteId, "oshiro")) { a.lgC = 0xFFFFFFFFu; a.lgY = -16.f; a.lgS = 32.f; a.lgE = 64.f; }              // NPC03_Oshiro_*: VertexLight((0, -16), White, 1, 32, 64)
	else if (!strcmp(spriteId, "theo") && a.tag == "theoEntrance") { a.lgC = 0xFFFFFFFFu; a.lgY = -12.f; a.lgS = 32.f; a.lgE = 64.f; } // NPC05_Theo_Entrance: (0, -12), 32, 64
	else if (a.tag == "end6theo" || a.tag == "end6granny") { a.lgC = 0xFFFFFFFFu; a.lgY = -8.f; a.lgS = 16.f; a.lgE = 32.f; }  // NPC06_Theo_Ending / NPC06_Granny_Ending: (0, -8), 16, 32
	if (a.tag == "end3oshiro") { a.lgY = -8.f; a.lgS = 16.f; a.lgE = 32.f; }
	static const char *LAUGH[] = {"granny00", "granny04", "granny06", "granny07x", "granny09in", "granny09out", "fwgranny"}; // the NPCs that Add(new GrannyLaughSfx(Sprite))
	for (const char *t : LAUGH) if (a.tag == t) a.laughSfx = true;
	static const char *THEO[] = {"theoEsc", "theo04", "theoEntrance", "end6theo"}; // NPC03_Theo_Escaping, NPC04_Theo, NPC05_Theo_Entrance, NPC06_Theo_Ending: SetupTheoSpriteSounds
	for (const char *t : THEO) if (a.tag == t) a.theoSounds = true;                                              // CS03_Ending oshiro: VertexLight((0, -8), White, 1, 16, 32)
	return a;
}
Actor *actorFind(const char *tag) { for (Actor &a : actors) if (!a.dead && a.tag == tag) return &a; return nullptr; }
static void actorSounds(Actor &a) { // the components that listen to the sprite: GrannyLaughSfx.Update, the Theo OnFrameChange sounds
	if (a.laughSfx) {
		if (a.spr.currentId == "laugh" && a.spr.frame == 0 && a.laughReady) { Audio::Play(a.laughFirst ? "event:/char/granny/laugh_firstphrase" : "event:/char/granny/laugh_oneha", a.x, a.y); a.laughReady = false; }
		if (!a.laughFirst && (a.spr.currentId != "laugh" || a.spr.frame > 0)) a.laughReady = true;
	}
	if (a.theoSounds && (a.spr.currentId != a.sndAnim || a.spr.frame != a.sndFrame)) {
		a.sndAnim = a.spr.currentId; a.sndFrame = a.spr.frame; const std::string &an = a.sndAnim; int f = a.sndFrame;
		if ((an == "walk" && (f == 0 || f == 6)) || (an == "run" && (f == 0 || f == 4))) {
			int si = surfaceIndexAt((int)a.x, (int)a.y + 1); // GetPlatformByPriority(CollideAll<Platform>(Position + UnitY)).GetStepSoundIndex
			if (si >= 0) Audio::Play("event:/char/madeline/footstep", a.x, a.y - 8.f, "surface_index", (float)si);
		} else if (an == "crawl" && f == 0) { if (!trans.active) Audio::Play("event:/char/theo/resort_crawl", a.x, a.y); }
		else if (an == "pullVent" && f == 0) Audio::Play("event:/char/theo/resort_vent_tug", a.x, a.y);
	}
}
void actorsUpdate() { for (size_t i = 0; i < actors.size(); i++) { Actor &a = actors[i]; if (a.dead) continue; a.spr.update(DT); actorSounds(a); if (a.onUpdate) a.onUpdate(a); if (a.hair && a.spr.scx != 0.f) a.hair->facing = a.spr.scx > 0.f ? 1 : -1; } } // BadelineDummy.Update: Hair.Facing = Sign(Sprite.Scale.X)
void actorsHairAfterUpdate() { for (Actor &a : actors) if (!a.dead && a.hair) a.hair->after(a.spr, a.x + a.spr.px, a.y + a.spr.py, a.spr.scy); } // Level.Update: PlayerHair.AfterUpdate after the entities (and the cutscene coroutines) moved
std::vector<void (*)(float, float)> csWorldHooks; // world-layer scene entities drawn with the front actors (DisperseImage): they zoom with the level
void actorsRender(float cx, float cy, bool front, bool mirrorOnly) { // mirrorOnly: the MirrorSources pass (NPC.cs: MirrorReflection; NPC05_Theo_Mirror sets IgnoreEntityVisible)
	for (Actor &a : actors) {
		if (a.dead || (!a.visible && !(mirrorOnly && a.tag == "theoMirror")) || (a.depth < 0) != front || (mirrorOnly && !a.mirror)) continue;
		if (a.lgC && !mirrorOnly) lightingAdd(a.x, a.y + a.lgY, a.lgC, a.lgA, a.lgS, a.lgE, a.lgSpot); // VertexLight
		if (a.bmR > 0.f && a.bmA > 0.f && !mirrorOnly) bloomAdd(a.x, a.y + a.lgY, a.bmA, a.bmR); // BloomPoint
		if (a.img >= 0) { // Image: JustifyOrigin(imgJx, imgJy), rotated about its origin
			const Sub &u = subs[a.img]; plat_alpha = a.alpha;
			drawSubRot(a.img, floorf(a.x + a.imgX - cx), floorf(a.y - cy), u.w * a.imgJx, u.h * a.imgJy, a.scale, a.scale, a.imgRot, a.tint);
			plat_alpha = 1.f; continue;
		}
		a.spr.scx = a.facing * a.scale; a.spr.scy = (a.scaleY >= 0.f ? a.scaleY : a.scale) * (a.flipY ? -1.f : 1.f);
		if (a.hair) a.hair->render(a.spr, -cx, -cy, a.spr.scx, a.alpha); // the Hair component is added before the Sprite
		a.spr.render(a.x, a.y, cx, cy, a.tint, a.alpha);
	}
	if (front && !mirrorOnly) for (auto f : csWorldHooks) f(cx, cy);
}
static void actorsClear() { actors.clear(); }
void actorsClearIfIdle() { if (!csRunning) actors.clear(); }
void csApproachV(float *x, float *y, float tx, float ty, float m) { // Calc.Approach(Vector2, Vector2, maxMove)
	float dx = tx - *x, dy = ty - *y;
	if (m == 0.0f || (dx == 0.0f && dy == 0.0f)) return;
	float l = sqrtf(dx * dx + dy * dy);
	if (l < m) { *x = tx; *y = ty; return; }
	*x += dx / l * m; *y += dy / l * m;
}
Coro csActorMoveTo(Actor &a, float tx, float ty, bool moveY, float maxspeed, const char *moveAnim, const char *idleAnim, int turnAtEnd) { // NPC.MoveTo
	if (tx - a.x != 0.0f) a.facing = tx > a.x ? 1 : -1; // Sprite.Scale.X = Math.Sign(target.X - X)
	if (a.spr.has(moveAnim)) a.spr.play(moveAnim);
	float speed = 0.0f;
	while ((moveY && (a.x != tx || a.y != ty)) || (!moveY && a.x != tx)) {
		speed = approach(speed, maxspeed, 160.0f * DT);
		if (moveY) csApproachV(&a.x, &a.y, tx, ty, speed * DT); else a.x = approach(a.x, tx, speed * DT);
		co_await waitFrame();
	}
	if (a.spr.has(idleAnim)) a.spr.play(idleAnim);
	if (turnAtEnd != 0) a.facing = turnAtEnd;
	co_await waitFrame(); // yield return null
}

// ------------------------------------------------------------------ registry: cutscenes that start themselves (triggers / room load / Added)
// A starter is polled every frame while no cutscene runs and no transition is playing; it calls csStart when its condition holds.
std::vector<CsStarter> csStarters;
// Pre-player hooks: NPC.Update / TalkComponent.Update of entities that sort before the Player (depth > 0): the same frame's player movement is not seen yet.
std::vector<CsStarter> csPreHooks;
void csPreTick() { if (csRunning || player.dead || trans.active) return; for (CsStarter f : csPreHooks) if (f()) break; }
void csPollStarters() { if (csRunning || player.dead) return; for (CsStarter f : csStarters) if (f()) break; }

// ------------------------------------------------------------------ event triggers (EventTrigger.OnEnter switch) and mini textboxes
// A port file registers a handler: static CsEventReg reg_end_city("end_city", [](Ent &e) { ... csStart(...); });
// The handler runs once per entry into the trigger box (the framework re-arms the trigger when the player leaves it); a handler that
// must fire only once (the C#  field) clears e.active itself.
std::map<std::string, CsEventFn> csEvents;
void csEventTrigger(int i) {
	Ent &e = ents[i]; std::string ev = entString(e.d);
	auto it = csEvents.find(ev);
	if (it == csEvents.end()) { game_log("eventTrigger %s: not ported", ev.c_str()); return; }
	it->second(e);
}
void csMiniTextTrigger(int i) { if ((ents[i].d.flags & 3) == 0) miniTrigger(i); } // MiniTextboxTrigger.OnEnter (mode OnPlayerEnter): minitextbox.cpp

// Room-load hooks: Entity.Added/Awake of the NPCs and cutscene entities of a room (the actor list was cleared for the new room just before).
// Create actors here from the room's entities (look for E_CSNPC with d.flags == <kind>, E_EVENTTRIG, ...).
std::vector<CsRoomHook> csRoomHooks;
void csRoomLoaded() { for (CsRoomHook f : csRoomHooks) f(); }

// UnlockEverythingThingy (Level.LoadLevel: room "-1" of the Prologue while !CheatMode): CheatListener "lrLRuudlRA" over the menu buttons; EnteredCheat flashes, freezes the level, plays the sfx and fades out over 2 s,
// then UnlockEverything: RevealedChapter9, UnlockedAreas = MaxArea, CheatMode, VariantsUnlocked, Session.InArea = false, LevelExit(GiveUp). Buttons: u/d/l/r = the d-pad / circle pad, A = jump (MenuConfirm),
// L = the L button (MenuJournal), R = grab and not L. Pico8OnMainMenu: the port has no PICO-8 menu entry.
bool cheatListenActive = false; static std::string cheatBuf; static float cheatFireT = -1.f;
void cheatListenerOnRoom() { cheatListenActive = mapIndex == 0 && map.rooms[curRoom].name == "-1" && !prof.meta.cheatMode; cheatBuf.clear(); }
void cheatListenerTick(const Input &live) {
	static bool pu = false, pd = false, pl = false, pr = false, pa = false, pL = false, pR = false;
	bool u = live.up, d = live.down, l = live.left, r = live.right, a = live.jump, L = (live.rawDown & (1u << 9)) != 0, R = live.grab;
	if (cheatFireT >= 0.f) { // FadeWipe(2 s) then UnlockEverything
		cheatFireT += RAW_DT; csFadeColor = 0x000000FF; csFadeAlpha = fminf(cheatFireT / 2.f, 1.f);
		if (cheatFireT >= 2.f) { cheatFireT = -1.f; levelFrozen = false; prof.totals.revealed9 = 1; prof.mapUnlocked = (uint8_t)MAX_AREA; prof.meta.cheatMode = 1; settings.VariantsUnlocked = 1; pico8Unlock(); settingsSave(); cheatRefresh(); csFadeAlpha = 0.f; profileSave(); resumeClear(); returnToMap(); }
		return;
	}
	if (cheatListenActive) {
		if (u && !pu) cheatBuf += 'u'; if (d && !pd) cheatBuf += 'd'; if (r && !pr) cheatBuf += 'r'; if (l && !pl) cheatBuf += 'l';
		if (a && !pa) cheatBuf += 'A'; if (L && !pL) cheatBuf += 'L'; if (R && !pR && !L) cheatBuf += 'R';
		if (cheatBuf.size() > 32) cheatBuf.erase(0, cheatBuf.size() - 32);
		if (cheatBuf.size() >= 10 && cheatBuf.compare(cheatBuf.size() - 10, 10, "lrLRuudlRA") == 0) { // EnteredCheat
			cheatBuf.clear(); cheatListenActive = false; levelPauseLock = true; levelFrozen = true; csFlash(); cheatFireT = 0.f; Audio::Play("event:/game/06_reflection/feather_bubble_get", camX + 160.f, camY + 90.f);
		}
	}
	pu = u; pd = d; pl = l; pr = r; pa = a; pL = L; pR = R;
}
