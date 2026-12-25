// clutter.h - declarations from entities/clutter.cpp that other modules use.
#pragma once

struct ClBlock { // a ClutterBlock
	int x = 0, y = 0, sub = -1, color = 0, w = 0, h = 0;
	bool onGround = false, topOpen = false, leftOpen = false, rightOpen = false, removed = false;
	std::vector<int> below, above;                       // Below / Above (indices into clBlocks)
	float floatTarget = 0.f, floatDelay = 0.f, floatTimer = 0.f;
};
extern std::vector<ClBlock> clBlocks;
extern std::unordered_map<long long, int> clGrid;
void clutterGenerate();        // ClutterBlockGenerator (Level.LoadLevel)
void clutterBlocksUpdate();    // ClutterBlock.Update
void clutterDrawBlock(const Ent &e, float cx, float cy, bool front);
void clutterAbsorbStart(int color, float tx, float ty); // ClutterSwitch.AbsorbRoutine: the absorb and its tail
void clutterSwitchTick();      // the AbsorbRoutine coroutine (the switch's update)
void clutterAbsorbUpdate();    // ClutterAbsorbEffect.Update (TransitionUpdate)
void clutterAbsorbRender(float cx, float cy);
void clutterRoomCleared();
