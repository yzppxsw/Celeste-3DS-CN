// objects.h - declarations from entities/objects.cpp that other modules use.
#pragma once

extern std::deque<Sprite> entSprs;
bool hazardCircle(const Ent &e, int hl, int ht, int hr, int hb, float rad, bool withRect);
void introCrusherUpdate(int i);
void introCarUpdate(int i);
void introCarDraw(const Ent &e, float cx, float cy, bool front);
void pavementDraw(const Ent &e, float cx, float cy, bool front);
void updateLightning(int i);
void lightningColliders(int i, int hl, int ht, int hr, int hb);
void lightningLoad(Ent &e);
void bridgeUpdate(int i);
void bridgeTileUpdate(int i);
void bridgeTileDraw(const Ent &t, float cx, float cy, bool front);
bool playerRidingJumpThru(const Ent &j);
void jumpThruMoveVExact(int i, int move);
void featherBounceHook(int i, float pcx, float pcy);
float sineInOut(float t);
void platMoveToX(int i, float tx);
void platMoveToY(int i, float ty);
void dustTrackEnd(Ent &e);
void touchSwitchSfx(Ent &e);
bool allSwitchesOn();
float cubeOut(float t);
bool lineClear(float x0, float y0, float x1, float y1);
bool talkUpdate(Ent &e, float ex, float ey, int bx, int by, int bw, int bh, bool mustFace, float dax = 0.f, float day = -24.f, int hover = 0);
extern bool oshCanTime;
void oshiroTrail(int i);
struct CDeb { bool active = false; float x = 0, y = 0, remX = 0, remY = 0, sx = 0, sy = 0, percent = 0, duration = 1; PColor col; bool boss = false; };
extern CDeb cdebs[64];
void adClear();
void dbActivateReset();
int entSprNew(const char *id);
[[maybe_unused]] void lockBlockAppear(Ent &e);
[[maybe_unused]] void boosterAppear(Ent &e);
void mbDebrisSpawn(int i);
void mbDebrisStop(int i);
void mbDebrisShake(int i);
void mbDebrisReturn(int i, float dur);
void mbDebrisRemove(int i);
void cassetteStopBlocks();
void cassetteFinish();
void gateClose(Ent &g);
bool theoGateNearby(const Ent &g);
void gateCloseBehindTheo(int i);
#include "entities/seeker.h"
#include "entities/theo.h"
#include "entities/deco.h"
#include "entities/summit.h"
#include "entities/final_boss.h"
#include "entities/oldsites.h"
#include "entities/birds.h"
struct CrushMove { float fx, fy; int dx, dy; };
struct CrushData {
	int dirx = 0, diry = 0; // crushDir
	bool canActivate = true, canH = true, canV = true, chill = false, giant = false;
	std::vector<CrushMove> returnStack;
};
extern std::deque<CrushData> crd;
#include "entities/ascend_fx.h"
extern DotNetRandom ascendRnd;
void fwFreeBirdStart();
void badelineBoostTrail(int i);
void oshiroTrail(int i);
void fwFinalLaunchStart(bool sayDialog);
bool fwFlBoostReleased();
void ccTriggerEntered(const std::string &ev);
bool coreToggleUsable(const Ent &e);
struct FireData { std::vector<float> nx, ny, len; int amount = 1, index = 0; float offset = 0, mult = 1; bool notCore = false;
	Wiggler hitWiggler; float hitX = 0, hitY = 0; // Wiggler.Create(1.2f, 2f), StartZero: sprite.Position = hitDir * value * 8 after a kill
	FireData() { hitWiggler.init(1.2f, 2.f); hitWiggler.StartZero = true; } };
struct BumperHit { Wiggler wig; float dx = 0, dy = 0; BumperHit() { wig.init(1.2f, 2.f); } }; // fire mode: spriteEvil.Position = hitDir * value * 8
extern std::deque<BumperHit> bumperHits; // indexed by the bumper's aux
struct CasBlk { float lx = 0, ly = 0, wsx = 1, wsy = 1; Wiggler wig; int stamp = -1; }; // CassetteBlock: groupOrigin - Position, wigglerScaler, the leader's Wiggler(0.3f, 3f)
extern std::deque<CasBlk> casBlks; // indexed by the cassette block's aux
float casWiggle(const struct Ent &e);
extern std::deque<FireData> fbd;
struct BounceData { int state = 0; float bdx = 0, bdy = 0, moveSpeed = 0, windUpStartTimer = 0, windUpProgress = 0, respawnTimer = 0, bounceEndTimer = 0, liftX = 0, liftY = 0, debX = 0, debY = 0, reformTimer = 0, reappearFlash = 0; bool ice = false, iceNext = false; };
void bbDebrisUpdate();
void bbDebrisRender(float cx, float cy);
extern std::deque<BounceData> bbd;
void bbMoveTo(int i, float tx, float ty, float lx, float ly);
bool bbPlayerAt(const Ent &e, int dx, int dy);
struct TSpike { bool trig = false; float delay = 0, lerp = 0; float rot = 0, tFrame = 0; int texIdx = 0, dustOut = 3, color = 0; };
struct TSData { std::vector<TSpike> sp; int dir = 0, size = 0; };
extern std::deque<TSData> tsd;
#include "entities/render_misc.h"
#include "entities/render_sprites.h"
#include "entities/render_blocks.h"
#include "entities/render_special_blocks.h"
#include "entities/render_pickups.h"
