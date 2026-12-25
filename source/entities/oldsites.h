// oldsites.h - declarations from entities/oldsites.cpp that other modules use.
#pragma once

struct DsData {
	Sprite spr;                            // "badeline" bank = PlayerSprite Badeline mode (same anim ids as the player)
	bool hover = false; float hoverT = 0;  // Hovering + hoveringTimer
	float sc = 1, alpha = 1, face = 1;     // Sprite.Scale.X (pop-in tween + chase facing flips)
	float popLeft = 0;                     // PopIntoExistance(0.5) countdown
	float mvFromX = 0, mvFromY = 0;        // TweenToPlayer start (the routine's Position when the tween began)
	int toX = 0, toY = 0;                  // the Player.Position captured at the routine's first step
	float endX = 0, endY = 0;              // CS02_BadelineIntro.badelineEndPosition (the load position + (8, -24))
	bool ignoreAnim = false;               // StopChasing: ignorePlayerAnim
	int depth = 0;                         // Entity.Depth: -1 (TweenToPlayer), ChaserState.Depth (chasing), -12500 (laughing at the replay)
	BHair hair; bool hairVis = true;       // Hair = new PlayerHair(Sprite): Color = Lerp(HairColor, White, index / 6), Border black; Hair.Visible (false while pretendDead), Alpha follows the pop-in
};
extern std::deque<DsData> dsd;
struct ChaseRec { float ts; int x, y; int facing; uint8_t anim; int depth = 0; };
extern std::deque<ChaseRec> chaseRecs;
extern const char *chaseAnimName[A_COUNT];
bool chaseStateAt(float timeAgo, ChaseRec &out);
void dsLoad(Ent &e);
void dsUpdate(int i);
extern bool oiOn;
extern float oiTarget , oiFade;
extern std::u32string mmMsg;
void memorialLoad(Ent &e);
void memorialUpdate(int i);
void memorialDraw(const Ent &e, float cx, float cy);
void cabinetLoad(Ent &e);
void cabinetUpdate(int i);
void cabinetDraw(const Ent &e, float cx, float cy);
void ridgeGateLoad(Ent &e);
void ridgeGateUpdate(int i);
void cabOpen(int i);  // ClutterCabinet.Open
void cabClose(int i); // ClutterCabinet.Close
