// npc.h - declarations from cutscenes/npc.cpp that other modules use.
#pragma once

bool saveHasFlag(const char *f);
void saveSetFlag(const char *f);
int sessGetCounter(const char *k);
void sessSetCounter(const char *k, int v);
void sessIncCounter(const char *k);
struct Talker { std::string tag; int bx = 0, by = 0, bw = 0, bh = 0; bool mustFace = true, fixed = false; float fx = 0, fy = 0, dax = 0, day = -24; int hover = 0; Ent st; /* dax/day: DrawAt, hover: talkui.cpp */ std::function<void()> onTalk; std::function<bool()> enabledFn; };
extern std::deque<Talker> talkers;
Talker &talkerAdd(const char *tag, int bx, int by, int bw, int bh, std::function<void()> onTalk);
void talkerRemove(const char *tag);
bool talkersUpdate();
void talkersRoomHook();
Coro npcPlayerApproach(const char *tag, bool turnToFace = true, float spacing = NAN, int side = 0);
Coro npcPlayerApproachRightSide(const char *tag, bool turnToFace = true, float spacing = NAN);
Coro npcPlayerApproachLeftSide(const char *tag, bool turnToFace = true, float spacing = NAN);
Coro npcPlayerApproach48px(const char *tag);
Coro npcPlayerLeave(float to = NAN);
void selfieHud();
void selfieRemove();
Coro selfieOpen(const char *sub = "cs/selfie");
Coro selfieWaitForInput();
Coro selfiePicture(const char *photo = "cs/selfie");
Coro selfieFilter();
struct PageText { std::vector<TChar> chars; std::vector<float> lineScale, lineW; int lines = 1; float widest() const { float m = 0; for (float w : lineW) m = fmaxf(m, w); return m; } };
PageText pageLayout(const std::string &text, float maxW);
struct PageXf { float px = 0, py = 0, rot = 0, scale = 1, ox = 0, oy = 0; };
void pageMap(const PageXf &f, float lx, float ly, float &x, float &y);
struct HudPage {
	bool on = false, easingOut = false, memo = false; int paper = -1, title = -1; float x = 0, y = 0, rot = 0, alpha = 1, timer = 0, textScale = 1, textDown = 1, w = 0, h = 0; PageText text;
};
extern HudPage hudPage;
void hudPageRender();
void hudPageRemove();
typedef std::function<void(Ent &)> CsInteractFn;
struct CsInteractDef { CsInteractFn fn; bool setsFlag; CsInteractFn added; };
extern std::map<std::string, CsInteractDef> csInteractEvents;
inline void csAddInteract(const char *name, CsInteractFn f, bool setsFlag, CsInteractFn added = nullptr) { csInteractEvents[name] = {f, setsFlag, added}; }
struct InteractTrig { int entIdx; std::string event, tag; bool used = false; float timeout = 0; };
extern std::deque<InteractTrig> interacts;
void interactRoomHook();
bool interactTick();
int firstEnt(int type, int flags = -1);
void endingDone();
float csPcx();
float csPcy();
struct BdFloat { float speed = 120.f, accel = 240.f, floatness = 2.f, nx = 0.f, ny = 1.f, wave = 0.f; };
extern BdFloat bdf;
Actor *bdActor();
void bdVanishFx(float x, float y);
void playerSplitParticles();
void bdCreate(float x, float y);
Coro bdFloatTo(float tx, float ty, int turnAtEndTo, bool faceDirection);
Coro bdFloatToRoutine(float tx, float ty, int turn);
Coro csCamToDelayed(float tx, float ty, float dur, float delay);
Coro bdWalkTo(float x, float speed = 64.f);
Coro bdSmashBlock(float tx, float ty);
