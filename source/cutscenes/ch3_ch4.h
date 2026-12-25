// ch3_ch4.h - declarations from cutscenes/ch3_ch4.cpp that other modules use.
#pragma once

Coro cs03Diary();
void cs03DiaryEnd(bool);
Coro cs03Guestbook();
void cs03GuestbookEnd(bool);
Coro cs03Memo();
void cs03MemoEnd(bool);
struct OshiroSt { bool allowChanges = true, allowInvisible = true, talked = false; Wiggler w; };
extern std::map<std::string, std::shared_ptr<OshiroSt>> oshiroSts;
Coro npcMoveTo(const char *tag, float tx, float ty, bool fadeIn = false, int turnAtEnd = 0, bool removeAtEnd = false, bool moveY = true, float maxspeed = 80.f, const char *moveAnim = "move", const char *idleAnim = "idle");
struct OshiroDoorData { Sprite sp; Wiggler w; };
extern std::deque<OshiroDoorData> oshiroDoors;
void lobbyRoom();
bool hallwayTick();
void hallwayRoom();
bool theoEscTick();
void theoEscRoom();
struct VentsSt { bool appeared = false, talkerOn = false; float particleDelay = 0.f; float syOff = -24.f; };
extern std::shared_ptr<VentsSt> ventsSt;
bool ventsTick();
void ventsRoom();
struct BreakdownSt { std::vector<int> creatures; std::vector<float> homeX, homeY; float originX = 0, originY = 0; float anxiety = 0.f; bool talked = false; DotNetRandom rnd; };
extern std::shared_ptr<BreakdownSt> bdSt;
bool breakdownTick();
void breakdownRoom();
struct RMirror { Sprite glass; bool smashed = false, shardReflection = false, hasGlass = false; float shineAlpha = 0.7f, mirrorAlpha = 0.7f; };
extern std::deque<RMirror> rmirrors;
static const float RM_W = 30.f, RM_H = 27.f;
RMirror *rmOf(const Ent &e);
void suiteRoom();
extern float roofBossX , roofBossY , roofBossOffset , roofAnxiety;
void roofRoom();
struct ClutterSt {
	int sections = 0; bool talked = false, inRoutine = false, finishedTalk = false; float paceTimer = 0.f, homeX = 0.f, homeY = 0.f;
	std::vector<std::pair<float, float>> nodes; Coro paceCo, talkCo; bool paceOn = false;
};
extern std::shared_ptr<ClutterSt> clSt;
bool clutterTick();
void clutterRoom();
bool granny04Tick();
void granny04Room();
