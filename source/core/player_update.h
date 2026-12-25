// player_update.h - declarations from core/player_update.cpp that other modules use.
#pragma once

extern int respawnX, respawnY;
extern float camX, camY;
extern bool sessDreaming;
extern bool pendingRemovalFreeze;
extern std::vector<std::pair<int,int>> goneEnts;
void debrisBreakTiles(float px, float py, float w, float h, char tileType, bool playSound, float fromX, float fromY);
void breakDashBlock(Ent &e);
void theoPedestalDash(int i);
bool csHairMeta(const Player &p, HairMeta *out);
int curFrameIndex(const Player &p);
