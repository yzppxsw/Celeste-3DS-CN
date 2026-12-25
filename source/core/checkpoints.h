// checkpoints.h - declarations from core/checkpoints.cpp that other modules use.
#pragma once

struct CkptDef { const char *level, *name; bool dreaming, ch6end, cold; const char *flag; bool invDefault; };
struct CkptArea { const char *map; std::vector<CkptDef> list; };
extern const std::vector<CkptArea> ckptTable;
const std::vector<CkptDef> *ckptList(int mapIdx);
int ckptIndex(int mapIdx, const char *level);
bool hasCheckpoint(int mapIdx, const char *level);
bool setCheckpoint(int mapIdx, const char *level);
bool foundAnyCheckpoints(int mapIdx);
std::vector<std::string> getCheckpoints(int mapIdx);
const char *checkpointNameKey(int mapIdx, const char *level);
extern std::string nextStartCheckpoint;
extern bool sessStartedFromBeginning;
