// effects.h - declarations from cutscenes/effects.cpp that other modules use.
#pragma once

struct AaSt { bool syncing = false, inited = false; std::string last; Wiggler pop; };
extern std::map<const Actor *, AaSt> aaMap;
void csFxTick();
Coro csFxGotoTimeline(bool future);
void goldenSnapshotEnd(); // the ch9_golden_snapshot EventTrigger is removed
