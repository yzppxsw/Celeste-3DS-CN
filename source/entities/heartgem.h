// heartgem.h - declarations from entities/heartgem.cpp that other modules use.
#pragma once

struct HgData {
	bool init = false, ghost = false, fake = false; int ent = -1, room = -1, entIdx = -1, mode = 0;
	Sprite spr, white; Wiggler scaleW, moveW; float timer = 0, bounceDelay = 0, mdx = 0, mdy = 0; bool whiteInit = false;
};
extern HgData hg;
