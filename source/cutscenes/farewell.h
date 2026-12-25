// farewell.h - declarations from cutscenes/farewell.cpp that other modules use.
#pragma once

void fwSpawnPoint(int *sx, int *sy);
extern std::vector<int> fwHubLocks;
extern int fwHubSpawnX , fwHubSpawnY;
extern int fwBhSpawnX , fwBhSpawnY;
Coro fwBadelineHelps();
void fwBadelineHelpsEnd(bool skipped);
struct FwDispPart { float x, y, dx, dy, speed, sine, percent, duration; int px, py; };
struct FwDisperse { std::vector<FwDispPart> parts; int sub = -1; float scale = 1.f; };
extern std::vector<FwDisperse> fwDisperses;
void fwDisperseUpdate();
void fwDisperseRender(float cx, float cy);
extern float fwFarewellFade;
void fwFarewellHud();
struct FwEImg { std::string nm; bool vis = false; float x = 0, y = 0, ox = 0, oy = 0, sx = 1, sy = 1, alpha = 1; };
struct FwEnding {
	bool on = false; int frame = 0; float fade = 1.f, zoom = 1.f, computerFade = 0.f; uint32_t fadeColor = 0xFFFFFFFF; float cx = 960.f, cy = 540.f;
	FwEImg attachment, picture, ok, cursor; bool pictureLive = false;
	bool talkingLoop = false;
	bool showTimer = false; float timerEase = 0.f; std::string chapterStr, fileStr, chapterText; // speedrunTimerEase / ...ChapterString / ...FileString / chapterSpeedrunText (AreaComplete.Info)
};
extern FwEnding fwE;
extern std::map<std::string, int> fwESlides;
void fwEndingHud();
bool fwEndingCovers(); // CS10_Ending draws an opaque black screen over the HudRenderer's background fade
extern int fwHubTransOutRoom;
Coro fwEndGolden();
void fwGravestoneRoomLoad();
void fwIntroStart(int ei, bool crashes);
void fwIntroPostSpawn(int ei);
