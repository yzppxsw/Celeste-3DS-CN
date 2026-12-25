// pause.h - declarations from ui/pause.cpp that other modules use.
#pragma once

static const int SKIP_END_AT = 18, SKIP_RESUME_AT = 35;
struct PauseMenuState {
	bool on = false; int index = 0;
	int giveUp = 0; // Level.GiveUp Continue: the screen wipe plays with the level paused (1 = restart chapter, 2 = return to map)
	int sub = 0, subIndex = 0; // Level.GiveUp confirm menu: 1 = Restart Chapter, 2 = Return to Map (Continue / Cancel)
	bool prevS = false, prevA = false, prevD = false, prevU = false, prevL = false, prevR = false, prevB = false;
	int skipCount = -1, resumeAt = SKIP_RESUME_AT;
	int resumeLeft = 0; // the unpause transition still to play (measured: the world freezes 10 frames total after the closing Start, oracle Core B cursors 761-770)
};
extern PauseMenuState pauseMenu;
extern bool csRunning , csSkippable;
void csSkip();
bool roomIs(int mapIdx, const char *room);
bool cutsceneAvailable();
int pauseEntryCount();
bool pauseEntryDisabled(int i);
bool pauseOptionsOpen();
void pauseSelect();
void pauseGiveUpHook(bool restart);
bool handlePause(const Input &in);
