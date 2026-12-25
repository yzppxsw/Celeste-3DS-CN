// summit.h - declarations from entities/summit.cpp that other modules use.
#pragma once

void summitCloudLoad(Ent &e);
void summitCloudUpdate(int i);
void summitCloudDraw(const Ent &e, float cx, float cy, bool front);
void summitGemLoad(Ent &e);
void summitGemUpdate(int i);
void summitGemPlayerCollider(int i, int hl, int ht, int hr, int hb);
void summitGemDraw(const Ent &e, float cx, float cy, bool front);
struct SgmGem { float x = 0, y = 0, sy = 0, scale = 1, bloom = 0, shx = 0, shy = 0, t = 0; int frame = 0; bool spin = false, gone = false; };
struct SgmData { std::vector<SgmGem> g; DotNetRandom rnd; };
extern std::deque<SgmData> sgmd;
void summitGemMgrLoad(Ent &e);
void summitGemMgrUpdate(int i);
void summitGemMgrDraw(const Ent &e, float cx, float cy, bool front);
void summitCheckpointLoad(Ent &e);
void summitCheckpointUpdate(int i);
void summitCheckpointDraw(const Ent &e, float cx, float cy, bool front);
struct TrapData { Sprite sp; };
extern std::deque<TrapData> trapd;
void trapdoorLoad(Ent &e);
void trapdoorPlayerCollider(int i, int hl, int ht, int hr, int hb);
void trapdoorUpdate(int i);
void trapdoorDraw(const Ent &e, float cx, float cy, bool front);
void coverupWallLoad(Ent &e);
void coverupWallDraw(const Ent &e, float cx, float cy, bool front);
struct PayData { Sprite sp; DotNetRandom rnd; float flickTimer = 0.0f, flickFor = 0.1f; bool blink = false; };
extern std::deque<PayData> payd;
void payphoneLoad(Ent &e);
void payphoneUpdate(int i);
void payphoneDraw(const Ent &e, float cx, float cy, bool front);
void bridgeFixedLoad(Ent &e);
void bridgeFixedDraw(const Ent &e, float cx, float cy, bool front);
