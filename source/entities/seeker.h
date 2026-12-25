// seeker.h - declarations from entities/seeker.cpp that other modules use.
#pragma once

struct V2 { float x = 0, y = 0; };
static inline V2 v2(float x, float y) { V2 v; v.x = x; v.y = y; return v; }
static inline V2 operator+(V2 a, V2 b) { return v2(a.x + b.x, a.y + b.y); }
static inline V2 operator-(V2 a, V2 b) { return v2(a.x - b.x, a.y - b.y); }
static inline V2 operator*(V2 a, float s) { return v2(a.x * s, a.y * s); }
static inline bool operator==(V2 a, V2 b) { return a.x == b.x && a.y == b.y; }
static inline bool operator!=(V2 a, V2 b) { return !(a == b); }
static inline float v2len(V2 a) { return (float)sqrt((double)(a.x * a.x + a.y * a.y)); }
static inline float v2lensq(V2 a) { return a.x * a.x + a.y * a.y; }
static inline float v2distsq(V2 a, V2 b) { float dx = a.x - b.x, dy = a.y - b.y; return dx * dx + dy * dy; }
static inline V2 v2norm(V2 a) { float val = 1.0f / (float)sqrt((double)(a.x * a.x + a.y * a.y)); return v2(a.x * val, a.y * val); }
static inline V2 safeNorm(V2 a, float len = 1.0f) { if (a.x == 0 && a.y == 0) return v2(0, 0); return v2norm(a) * len; }
static inline float v2angle(V2 a) { return (float)atan2((double)a.y, (double)a.x); }
static inline V2 angleToVec(float ang, float len) { return v2((float)cos((double)ang) * len, (float)sin((double)ang) * len); }
static inline float angleDiff(float a, float b) {
	float n = b - a;
	while (n > (float)M_PI) n -= (float)M_PI * 2.0f;
	while (n <= -(float)M_PI) n += (float)M_PI * 2.0f;
	return n;
}
static inline float angleLerp(float a, float b, float pct) { return a + angleDiff(a, b) * pct; }
static inline V2 v2approach(V2 val, V2 target, float maxMove) {
	if (maxMove == 0 || val == target) return val;
	V2 d = target - val;
	if (v2len(d) <= maxMove) return target;
	d = v2norm(d);
	return val + d * maxMove;
}
struct DotNetRandom {
	int seedArray[56]; int inext = 0, inextp = 21;
	void init(int seed) {
		int subtraction = seed == INT_MIN ? INT_MAX : abs(seed);
		int mj = 161803398 - subtraction;
		seedArray[55] = mj; int mk = 1;
		for (int i = 1; i < 55; i++) {
			int ii = (21 * i) % 55;
			seedArray[ii] = mk; mk = mj - mk; if (mk < 0) mk += INT_MAX;
			mj = seedArray[ii];
		}
		for (int k = 1; k < 5; k++)
			for (int i = 1; i < 56; i++) { seedArray[i] -= seedArray[1 + (i + 30) % 55]; if (seedArray[i] < 0) seedArray[i] += INT_MAX; }
		inext = 0; inextp = 21;
	}
	int internalSample() {
		if (++inext >= 56) inext = 1;
		if (++inextp >= 56) inextp = 1;
		int ret = seedArray[inext] - seedArray[inextp];
		if (ret == INT_MAX) ret--;
		if (ret < 0) ret += INT_MAX;
		seedArray[inext] = ret;
		return ret;
	}
	int next(int maxValue) { return (int)((double)internalSample() * (1.0 / 2147483647.0) * (double)maxValue); }
	double nextDouble() { return (double)internalSample() * (1.0 / 2147483647.0); } // System.Random.NextDouble == Sample()
	float nextFloat(float max = 1.0f) { return (float)(nextDouble() * (double)max); } // Calc.Random.NextFloat
	float range(float mn, float mx) { return mn + nextFloat(mx - mn); }              // Calc.Random.Range(float, float)
	int rangeI(int mn, int mx) { return mn + next(mx - mn); }                       // Calc.Random.Range(int, int)
};
enum { SkIdle = 0, SkPatrol, SkSpotted, SkAttack, SkStunned, SkSkidding, SkRegenerate, SkReturned };
void seekerCreateTrail(int i);
struct SeekerData {
	int state = -1; bool locked = false, coActive = false, coEnded = false, coDone = false; Co co;
	V2 speed, lastSpottedAt, lastPathTo; bool spotted = false, canSeePlayer = false, lastPathFound = false;
	std::vector<V2> path; int pathIndex = 0; std::vector<V2> patrol;
	DotNetRandom rnd;
	float idleSineXc = 0, idleSineYc = 0, idleSineXv = 0, idleSineYv = 0;
	int facing = 1;
	float patrolWaitTimer = 0, spottedLosePlayerTimer = 0, spottedTurnDelay = 0, attackSpeed = 0;
	bool attackWindUp = false, strongSkid = false;
	float bounceW = 16, bounceX = -8;
	Wiggler scaleWiggler; float sclX = 1, sclY = 1; // Wiggler.Create(0.8f, 2f); sprite.Scale (squash, eases back at 2/s)
	SeekerData() { scaleWiggler.init(0.8f, 2.f); }
};
extern std::vector<SeekerData> skd;
void crackedBreak(Ent &b);
void templeCrackedBreakRadius(float cx, float cy);
static inline V2 skPos(const Ent &e) { return v2((float)e.x, (float)e.y); }
static inline V2 playerCenter() { return v2((float)player.x, (float)player.y + (float)(player.hbT() + player.hbB()) / 2.0f); }
static inline V2 playerHurtCenter() { return v2((float)player.x, (float)player.y + (player.ducking ? -4.0f : -6.5f)); }
struct SkBlast { Sprite s; float x, y; };
extern std::vector<SkBlast> skBlasts;
void skSetState(int i, int s);
void updateSeeker(int i);
void seekerPlayerColliders(int i, int hl, int ht, int hr, int hb);
