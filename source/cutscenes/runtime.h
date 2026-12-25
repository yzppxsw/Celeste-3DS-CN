// runtime.h - declarations from cutscenes/runtime.cpp that other modules use.
#pragma once

struct CsSide { Coro co; bool keep = false; };
extern std::deque<CsSide> csSides;
extern std::function<void()> csPostStep;
extern Coro csCo;
extern int csStartFrame;
void csSideStart(Coro &&c, bool keep = false);
void csStart(const char *name, Coro &&c, std::function<void(bool)> onEnd = nullptr, bool skippable = true);
void csEnd(bool skipped);
void csStep();
extern uint32_t csFadeColor;
extern float csFadeAlpha , csFlashAlpha;
Coro csFadeTo(float target, float dur, uint32_t color = 0x000000FF);
Coro csFadeWipe(bool wipeIn, float dur, uint32_t color = 0x000000FF); // new FadeWipe(level, wipeIn) { Duration = dur } drawn through csFadeAlpha: its curve, and it holds Level.Wipe
extern float csWipeLeft;       // seconds a Level.Wipe drawn outside lvlWipes still exists: Level.CanPause is false meanwhile
void csWipeHold(float dur);    // a ScreenWipe of Duration (+ EndTimer) `dur` was just created
void csFlash(uint32_t color = 0xFFFFFFFF);
extern std::vector<void (*)()> csTickHooks;
void csOverlayUpdate();
extern std::vector<std::function<void()>> csHudHooks;
void csOverlayRender();
extern bool csCamFree;
Coro csCamTo(float tx, float ty, float dur, EaseFn ease = easeCubeInOut);
void csCamSnapToPlayer();
void csCamRelease();
Coro csSay(const char *key, std::vector<std::function<Coro()>> events = {});
void csSetFlag(const char *f);
bool csHasFlag(const char *f);
Coro csPlayerWalkTo(float x, bool backwards = false, float speedMult = 1.f, bool keepWalkingIntoWalls = false);
Coro csPlayerWalkToExact(int x, bool facingAway = false, float speedMult = 1.f);
Coro csPlayerRunTo(float x, bool fastAnim = false);
void csPlayerFreeze();
void csPlayerRelease();
Coro csWaitPlayerGround();
struct Actor {
	Sprite spr; float x = 0, y = 0; int facing = 1; float scale = 1; bool visible = true; int depth = 0; float alpha = 1; uint32_t tint = 0;
	std::string tag; bool dead = false; float spd = 0;
	float scaleY = -1; bool flipY = false; std::function<void(Actor &)> onUpdate; // scaleY < 0: use scale; onUpdate: per-frame entity logic (OshiroSprite, ...)
	int img = -1; float imgJx = 0.5f, imgJy = 0.f, imgRot = 0.f, imgX = 0.f; // an Image entity instead of a Sprite (sub index, justify, rotation, Image.X offset)
	std::shared_ptr<void> user;                                    // per-entity state of the port file
	bool mirror = false;                                           // has a MirrorReflection component (NPC and its subclasses: Theo, Granny, Oshiro)
	bool autoAnim = false;                                         // BadelineDummy.AutoAnimator (cutscenes/effects.cpp)
	std::shared_ptr<BHair> hair;                                   // BadelineDummy.Hair (PlayerHair, depth of the Hair component below the Sprite)
	bool laughSfx = false, laughFirst = false, laughReady = true; // GrannyLaughSfx: FirstPlay, ready
	bool theoSounds = false; std::string sndAnim; int sndFrame = -1; // NPC.SetupTheoSpriteSounds (Sprite.OnFrameChange)
	float lgY = 0.f, lgS = 0.f, lgE = 0.f, lgA = 1.f, bmA = 0.f, bmR = 0.f; uint32_t lgC = 0; bool lgSpot = false;       // VertexLight(0, lgY, lgC, 1, lgS, lgE) of the entity (0 = none); registered while the actor is drawn
};
extern std::deque<Actor> actors;
void csTrail(Actor &a, uint32_t color, float duration);
Actor &actorAdd(const char *spriteId, float x, float y, const char *tag = "");
Actor *actorFind(const char *tag);
void actorsUpdate();
void actorsHairAfterUpdate();
extern std::vector<void (*)(float, float)> csWorldHooks;
void actorsRender(float cx, float cy, bool front, bool mirrorOnly = false);
void csApproachV(float *x, float *y, float tx, float ty, float m);
Coro csActorMoveTo(Actor &a, float tx, float ty, bool moveY, float maxspeed, const char *moveAnim, const char *idleAnim, int turnAtEnd = 0);
typedef bool (*CsStarter)();
extern std::vector<CsStarter> csStarters;
inline void csAddStarter(CsStarter f) { csStarters.push_back(f); }
extern std::vector<CsStarter> csPreHooks;
inline void csAddPreHook(CsStarter f) { csPreHooks.push_back(f); }
void csPollStarters();
typedef std::function<void(Ent &)> CsEventFn;
extern std::map<std::string, CsEventFn> csEvents;
inline void csAddEvent(const char *name, CsEventFn f) { csEvents[name] = f; }
void csEventTrigger(int i);
void miniTrigger(int i);
void csMiniTextTrigger(int i);
typedef void (*CsRoomHook)();
extern std::vector<CsRoomHook> csRoomHooks;
inline void csAddRoomHook(CsRoomHook f) { csRoomHooks.push_back(f); }
extern bool cheatListenActive;
void cheatListenerTick(const Input &live);
