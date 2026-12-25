// heartdoor.h - declarations from entities/heartdoor.cpp that other modules use.
#pragma once

void hgdUpdate(int i);
void hgdDraw(const Ent &e, float cx, float cy, bool front);
struct DoorData { Sprite sp; bool disabled = false; };
extern std::deque<DoorData> doors;
void doorLoad(Ent &e);
void doorUpdate(int i);
void doorPlayerCollider(int i);
void doorDraw(const Ent &e, float cx, float cy, bool front);
bool conditionBlockHolds(const Ent &e);
