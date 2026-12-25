// solids.h - declarations from core/solids.cpp that other modules use.
#pragma once

void moveStatic(int si, int dx, int dy);
std::vector<char> theoRiders(int si);
void theoCarryH(int si, int move, int left, int right, const std::vector<char> &r);
void theoCarryV(int si, int move, int top, int bottom, const std::vector<char> &r);
void solidMoveHExact(int si, int move);
void solidMoveVExact(int si, int move);
void solidMoveH(int si, float amt);
void solidMoveV(int si, float amt);
void solidMoveTo(int si, float tx, float ty);
bool playerOnTop(const Ent &s);
bool playerClimbing(const Ent &s);
#define CO_BEGIN(co) if ((co).wait > 0) { (co).wait -= DT; return; } switch ((co).pc) { case 0:
#define YIELD(co, n) do { (co).pc = n; return; case n:; } while (0)
#define WAIT(co, n, t) do { (co).wait = (t); (co).pc = n; return; case n:; } while (0)
#define CO_END(co) }
struct CrumbleImg { float x = 0, y = 4, sc = 1, a = 1, gray = 0; bool vis = true; int tw = 0; float delay = 0, t = 0; int kind = 0; };
struct CrumbleG { std::vector<CrumbleImg> im; std::vector<int> order; std::vector<float> shx, shy; bool shakeOn = false; float shakeT = 0; float outA = 0, outFrom = 0, outTo = 0, outT = 1; bool outOn = false; };
extern std::vector<CrumbleG> crumbleGs;
void crumbleRender(Ent &e, float x, float y);
void updateEntities(bool pre);
void cassetteRoomLoaded();
extern bool cmFromTransition;
extern int awakePending;
void awakeBlocks(bool exitOnly = false);
void audioLoadLevel();
void audioTriggers(const Player &p);
void audioNewSession();
enum { CLM_None = 0, CLM_BoostSequence, CLM_FinalBoss, CLM_FinalBossNoY, CLM_Lava };
extern int camLockMode;
extern float camUpwardMaxY;
extern bool plEnforceLevelBounds;
struct CamLocker { bool on = false; float x = 0, y = 0, maxX = 0, maxY = 0; };
CamLocker camLockerNow();
struct HgdData { float wlFade = -1.f; /* WhiteLine.fade (-1: none) */ int req = 0, size = 0, top = -1, bot = -1; float openDistance = 32.f, openPercent = 0.f, counter = 0.f, offset = 0.f, mistX = 0.f, mistY = 0.f; bool opened = false, startHidden = false, hidden = false; float heartAlpha = 1.f; float px[50] = {}, py[50] = {}, pspeed[50] = {}, pa[50] = {}; };
extern std::vector<HgdData> hgd;
void wbLoad(struct Ent &e);
void wbUpdate(int i);
void wbDraw(const struct Ent &e, float cx, float cy, bool front);
void miniTrigger(int i);
void miniRoomLoaded();
void miniTextboxUpdate();
void miniTextboxRender();
void lookoutHud();
void lookoutClear();
void lookoutLoad(struct Ent &e);
void lookoutUpdate(int i);
void lookoutDraw(const struct Ent &e, float cx, float cy, bool front);
void coreMessageHud();
void coreMessageUpdate(int i);
void sandwichClear();
void sandwichRoomLoaded();
void sandwichRespawned();
void sandwichOnOutBegin();
void sandwichOnOut(float f);
void sandwichUpdate(bool onlyLeaving);
void sandwichPlayerColliders(int hl, int ht, int hr, int hb);
void sandwichRender(float cx, float cy);
void hgdRoomLoaded();
bool conditionBlockHolds(const struct Ent &e);
void roomObjectsClear();
struct CamLockState { int mode; float upMax; CamLocker locker; };
extern const CamLockState *camLockOverride;
extern CamLockState camLockOverrideStore;
void loadRoomEntities();
