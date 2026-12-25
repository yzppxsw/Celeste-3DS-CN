// final_boss.h - declarations from entities/final_boss.cpp that other modules use.
#pragma once

enum { E_BOSSSHOT = 200, E_BOSSBEAM = 201 };
struct FbData {
	bool sitting = false, lastHit = false;
	bool b19 = false; float b19Timer = 0; // boss-19: the final hit pops the room's crystal spinners on a 0.25s Alarm
	int facing = 1;
	float gl1T = -1; bool gl1Last = false; // MoveSequence's first tween (0.3 s): Glitch.Value = 0.6 * t (lastHit) or 0.5 * (1 - t)
	float restoreFrom = 0, restoreT = 0; // Engine.TimeRate 0.75/0.5 -> 1 restore tween (0.35s raw dt)
	Sprite spr; float sine = 0;          // badeline_boss (CreateBossSprite) + the floatSine(0.6) SineWave counter
	Sprite nspr; bool normal = false;    // pattern 0 starts with NormalSprite (PlayerSprite Badeline) until the first hit: CreateBossSprite
	BHair nhair;                         // normalHair = new PlayerHair(NormalSprite): Color BadelineOldsite.HairColor, Border black, Facing Left (never Start()ed: Nodes begin at 0,0)
	float avx = 0, avy = 0;              // avoidPos
	bool viaNull = false, inactive = false; // OnPlayer(null) from the startHit Alarm; Active = false once outside Level bounds + 24
	Wiggler scaleWiggler;                // Wiggler.Create(0.6f, 3f): the facing-flip pulse of the badeline_boss sprite
	FbData() { scaleWiggler.init(0.6f, 3.f); }
};
struct BossShot { float vx = 0, vy = 0, px = 0, py = 0; bool inCam = false; Sprite spr;
	float ax = 0, ay = 0, sine = 0, mult = 0, px2 = 0, py2 = 0; bool dead = false; };
struct BossBeam { float angle = 0; Sprite spr, spr2; };
extern std::deque<FbData> fbs;
extern std::deque<BossShot> fpsd;
extern std::deque<BossBeam> fpbd;
struct PendShot { int boss; float ox, oy, tx, ty, bcx, bcy, ang; };
struct PendBeam { int boss; float ox, oy, tx, ty, bx, by; };
extern std::vector<PendShot> pendShots;
extern std::vector<PendBeam> pendBeams;
void fbShotUpdate(int i);
void fbBeamUpdate(int i);
void fbMovingUpdate(int i);
void tentaclesRetreatAll();
void fbOnPlayer(int i, bool viaPlayer);
void fbUpdate(int i);
std::vector<std::function<Coro()>> bi6Events();
void fbHairAfterUpdate();
