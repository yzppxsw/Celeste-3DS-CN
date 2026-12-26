// level.h - declarations from core/level.cpp that other modules use.
#pragma once

int nearestSpawn(const Room &r, int px, int py, int *ox, int *oy);
extern float lvCamOffX , lvCamOffY;
extern float camAnchorX , camAnchorY , camAnchorLerpX , camAnchorLerpY;
extern bool camAnchorIgnoreX , camAnchorIgnoreY;
float f32FromTiles(const EntData &d, size_t i);
float clampedMap01(float v, float mn, float mx);
float triggerPositionLerp(const EntData &d, int mode, float cx, float cy);
void camTargetTriggerStay(const EntData &d, float cx, float cy);
void camAdvanceTriggerStay(const EntData &d, float cx, float cy);
void camOffsetTriggerEnter(const EntData &d);
void levelCameraLoad(const Room &r, bool freshPlayer);
void cameraTargetAt(int px, int py, float *tx, float *ty, bool freshRoom = false);
void cameraFullTargetAt(int px, int py, float *tx, float *ty, bool freshRoom = false);
void enterRoom(int idx, bool placeAtSpawn, int spawnNearX = INT_MIN, int spawnNearY = INT_MIN);
void levelScenePersistClear();
void startMap(int idx, const char *room = nullptr);
void game_set_start(int mapIdx, const char *room);
struct LevelTransition {
	bool active = false; int oldDashBlocks = 0, blockedFrames = 0;
	int toX, toY; float camFromX, camFromY, camToX, camToY, at; bool started; int dx, dy; bool needTarget;
	float lightStart, lightEnd; bool lightWait, preWait, postWait;
};
extern LevelTransition trans;
void updateNewEntity(int i);
void updateTransition();
void enforceBounds();
void loadFont();
extern bool prevDbg[3];
