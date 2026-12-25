// cassettecollect.h - declarations from entities/cassettecollect.cpp that other modules use.
#pragma once

struct CassCollect {
	bool active = false; Coro co; int spr = -1;
	float x = 0, y = 0; bool visible = true;
	float camWasX = 0, camWasY = 0, camToX = 0, camToY = 0;
	float alpha = 0, timer = 0; bool waitKey = false; bool confirm = false;
	Wiggler wig; int dashes = 0;
	GuiTex gcas, gbtn; bool guiLoaded = false;
	EventInstance *remix = nullptr; // remixSfx (cassette_preview, parameter remix = the area ID)
};
extern CassCollect cass;
void cassCollectStart(const Ent &e);
