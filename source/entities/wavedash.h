// wavedash.h - declarations from entities/wavedash.cpp that other modules use.
#pragma once

struct WdTrail { int sub = -1; float x = 0, y = 0, px = 0, py = 0, ox = 0, oy = 0, sx = 1, sy = 1, percent = 0; uint32_t col = 0xFFFFFFFFu; TrailHair hair; };
struct WdSlash { float x = 0, y = 0, dx = 0, dy = 0, rot = 0, t = 0; int frame = 0; };
struct WdRing { float x = 0, y = 0, nx = 1, ny = 0, lerp = 0; };
struct WdPb { // WaveDashPlaybackTutorial + its PlayerPlayback (never added to a scene: SetFrame skips its sounds, Update restarts as soon as the timeline ended)
	PgData d; bool ok = false, hasUpdated = false, dashing = false, firstDash = true, launched = false; float dashTrailTimer = 0, launchedDelay = 0, launchedTimer = 0; int dashTrailCounter = 0;
	float dir0 = 0, dir1 = 0; std::vector<WdTrail> trails; std::vector<WdSlash> slashes; std::vector<WdRing> rings; int slashSub[4] = {-1, -1, -1, -1};
	int frameIndex() const { return d.index; } int frameCount() const { return d.tl ? (int)d.tl->size() : 0; }
};
struct WdTitleText { std::string text; float x, y, width, ease = 0; };
struct WdDisplay { float x, y; PageText info; WdPb pb; float xEase = 0, time = 0; int step = 0; Coro co; bool coOn = false; };
struct WdState {
	int rtRing = -2, rtTrail = -2; bool active = false, viewing = false, loaded = false; float ease = 0, waitInputT = 0, pageEase = 0, scaleInX = 960.f, scaleInY = 540.f, time = 0;
	int pageIndex = 0; bool pageTurning = false, pageUpdating = false, waitingForPageTurn = false, confirm = false, prevConfirmKey = false;
	Coro co, turnCo; int rtPrev = -2, rtCurr = -2, rtScreen = -2; EventInstance *usingSfx = nullptr; bool inCutscene = false; float startZoom = 1.f; int machine = -1;
	// per page
	std::unique_ptr<AreaCompleteTitle> title[3]; float subtitleEase = 0; std::vector<WdTitleText> p2title; PageText list; int listIndex = 0, listLines = 0; float impossibleEase = 0;
	std::string p3title, p3shown; float clipEase = 0; PageText p3info; bool p3infoOn = false; WdPb pb4; float p4time = 0; WdDisplay disp[2]; bool dispInit = false;
	float p0cx = 1000, p0cy = 700; bool p0sel = false; std::string clockText; bool waitingInput = false;
};
extern WdState wd;
void drawThickLine(float x0, float y0, float x1, float y1, float thick, uint32_t rgba);
void wdTick(const Input &live);
