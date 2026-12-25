// theo.h - declarations from entities/theo.cpp that other modules use.
#pragma once

void hgUpdate(int i);
void heartPlayerCollider(int i, int hl, int ht, int hr, int hb);
void hgHoldable(int hi, float l, float t, float r, float b, bool dangerous);
struct TheoData {
	float px = 0, py = 0, remX = 0, remY = 0;
	V2 speed, prevLift;
	float noGrav = 0, swat = 0, cannotHold = 0, gravT = 0;
	int hitSeeker = -1; // index of the Seeker whose HoldableCollider last swatted
	bool held = false, dead = false, pedestal = false;
	bool shattering = false; int shatterStage = 0; float shatterP = 0, shatterT = 0; // TheoCrystal.Shatter coroutine state
	float liftX = 0, liftY = 0, lastLiftX = 0, lastLiftY = 0, liftTimer = 0;
	float prevX = 0, prevY = 0; // previousPosition (ExactPosition before the move)
	std::shared_ptr<struct GliderX> gx; // glider.cpp: the Glider's own state (a Glider is a Holdable Actor with Theo's 8x10 hitbox: it shares this struct)
};
extern std::vector<TheoData> thd;
extern int theoHeld;
extern bool haveHeldSave;
static inline bool ovf(float l1, float t1, float r1, float b1, float l2, float t2, float r2, float b2) { return l1 < r2 && r1 > l2 && t1 < b2 && b1 > t2; }
bool theoOnGroundAt(float px, float py, int down = 1);
void theoMoveH(int i, float amt, bool cb);
void theoMoveV(int i, float amt, bool cb);
void gliderOnCollideH(int i, int hit);
void gliderOnCollideV(int i, int hit);
void gliderOnRelease(int i, V2 force);
void gliderOnPickup(int i);
void eyeballTrigger(int i);
const Ent *firstTheo();
void pufferRiders(int si, std::vector<char> &r);
bool pufferCarry(int si, bool horiz, int move, int a, int b, const std::vector<char> &riders);
int firstCrystal();
int firstPedestal();
void updateTheoPedestal(int i);
void eyeballPlayerCollider(int i, int hl, int ht, int hr, int hb);
void eyeballShockwaveTick(int i);
void eyeballComplete();
float clampedMapRange(float val, float mn, float mx, float newMin, float newMax);
void updateBigEyeball(int i);
