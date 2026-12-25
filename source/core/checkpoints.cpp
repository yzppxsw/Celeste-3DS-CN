// checkpoints.cpp - SaveData.SetCheckpoint / HasCheckpoint / FoundAnyCheckpoints / GetCheckpoints, the AreaData checkpoint table and the Session start at a checkpoint.
// The table is AreaData.Areas[].Mode[].Checkpoints (Celeste/AreaData.cs): level name, Dialog name key, and the per-checkpoint Session overrides the port models:
// Dreaming (Session.Dreaming), CoreMode Cold, Flags, Inventory (Default: dream dash on in the Old Site; CH6End: 2 dashes). The AudioState / ColorGrade overrides are not
// ported (the Level audio starts from the room's own attributes). Farewell (LostLevels, area 10) lists only level names. AreaModeStats.Checkpoints persists in Profile::ckpt (insertion ordered,
// like the .NET HashSet the panel enumerates); an older save file reads an empty list.
#include "game_internal.h"
const std::vector<CkptArea> ckptTable = {
	{"1-ForsakenCity", {{"6", "checkpoint_1_0", false, false, false, nullptr}, {"9b", "checkpoint_1_1", false, false, false, nullptr}}},
	{"1H-ForsakenCity", {{"04", "checkpoint_1h_0", false, false, false, nullptr}, {"08", "checkpoint_1h_1", false, false, false, nullptr}}},
	{"2-OldSite", {{"3", "checkpoint_2_0", true, false, false, nullptr, true}, {"end_3", "checkpoint_2_1", false, false, false, nullptr}}},
	{"2H-OldSite", {{"03", "checkpoint_2h_0", true, false, false, nullptr}, {"08b", "checkpoint_2h_1", true, false, false, nullptr}}},
	{"3-CelestialResort", {{"08-a", "checkpoint_3_0", false, false, false, nullptr}, {"09-d", "checkpoint_3_1", false, false, false, nullptr}, {"00-d", "checkpoint_3_2", false, false, false, nullptr}}},
	{"3H-CelestialResort", {{"06", "checkpoint_3h_0", false, false, false, nullptr}, {"11", "checkpoint_3h_1", false, false, false, nullptr}, {"16", "checkpoint_3h_2", false, false, false, nullptr}}},
	{"4-GoldenRidge", {{"b-00", "checkpoint_4_0", false, false, false, nullptr}, {"c-00", "checkpoint_4_1", false, false, false, nullptr}, {"d-00", "checkpoint_4_2", false, false, false, nullptr}}},
	{"4H-GoldenRidge", {{"b-00", "checkpoint_4h_0", false, false, false, nullptr}, {"c-00", "checkpoint_4h_1", false, false, false, nullptr}, {"d-00", "checkpoint_4h_2", false, false, false, nullptr}}},
	{"5-MirrorTemple", {{"b-00", "checkpoint_5_0", false, false, false, nullptr}, {"c-00", "checkpoint_5_1", true, false, false, nullptr}, {"d-00", "checkpoint_5_2", true, false, false, nullptr}, {"e-00", "checkpoint_5_3", true, false, false, nullptr}}},
	{"5H-MirrorTemple", {{"b-00", "checkpoint_5h_0", false, false, false, nullptr}, {"c-00", "checkpoint_5h_1", false, false, false, nullptr}, {"d-00", "checkpoint_5h_2", false, false, false, nullptr}}},
	{"6-Reflection", {{"00", "checkpoint_6_0", false, false, false, nullptr}, {"04", "checkpoint_6_1", false, false, false, nullptr}, {"b-00", "checkpoint_6_2", false, false, false, nullptr}, {"boss-00", "checkpoint_6_3", false, false, false, nullptr}, {"after-00", "checkpoint_6_4", false, true, false, "badeline_connection"}}},
	{"6H-Reflection", {{"b-00", "checkpoint_6h_0", false, false, false, nullptr}, {"c-00", "checkpoint_6h_1", false, false, false, nullptr}, {"d-00", "checkpoint_6h_2", false, false, false, nullptr}}},
	{"7-Summit", {{"b-00", "checkpoint_7_0", false, false, false, nullptr}, {"c-00", "checkpoint_7_1", false, false, false, nullptr}, {"d-00", "checkpoint_7_2", false, false, false, nullptr}, {"e-00b", "checkpoint_7_3", false, false, false, nullptr}, {"f-00", "checkpoint_7_4", false, false, false, nullptr}, {"g-00", "checkpoint_7_5", false, false, false, nullptr}}},
	{"7H-Summit", {{"b-00", "checkpoint_7H_0", false, false, false, nullptr}, {"c-01", "checkpoint_7H_1", false, false, false, nullptr}, {"d-00", "checkpoint_7H_2", false, false, false, nullptr}, {"e-00", "checkpoint_7H_3", false, false, false, nullptr}, {"f-00", "checkpoint_7H_4", false, false, false, nullptr}, {"g-00", "checkpoint_7H_5", false, false, false, nullptr}}},
	{"9-Core", {{"a-00", "checkpoint_8_0", false, false, false, nullptr}, {"c-00", "checkpoint_8_1", false, false, true, nullptr}, {"d-00", "checkpoint_8_2", false, false, false, nullptr}}},
	{"9H-Core", {{"a-00", "checkpoint_8H_0", false, false, false, nullptr}, {"b-00", "checkpoint_8H_1", false, false, false, nullptr}, {"c-01", "checkpoint_8H_2", false, false, false, nullptr}}},
};
const std::vector<CkptDef> *ckptList(int mapIdx) { for (const CkptArea &a : ckptTable) if (!strcmp(a.map, mapNames[mapIdx])) return &a.list; return nullptr; }
int ckptIndex(int mapIdx, const char *level) { const std::vector<CkptDef> *l = ckptList(mapIdx); if (l) for (size_t i = 0; i < l->size(); i++) if (!strcmp((*l)[i].level, level)) return (int)i; return -1; }
static const CkptDef *ckptDef(int mapIdx, const char *level) { int i = ckptIndex(mapIdx, level); return i < 0 ? nullptr : &(*ckptList(mapIdx))[(size_t)i]; } // AreaData.GetCheckpoint
bool hasCheckpoint(int mapIdx, const char *level) { int i = ckptIndex(mapIdx, level); if (i < 0) return false; for (int k = 0; k < PROF_CKPTS; k++) if (prof.ckpt[mapIdx % PROF_AREAS][k] == i + 1) return true; return false; }
bool setCheckpoint(int mapIdx, const char *level) { // SaveData.SetCheckpoint: true when the level was not in the set (levels outside the table never persist: CleanCheckpoints drops them on load)
	int i = ckptIndex(mapIdx, level); if (i < 0) return false;
	if (hasCheckpoint(mapIdx, level)) return false;
	for (int k = 0; k < PROF_CKPTS; k++) if (!prof.ckpt[mapIdx % PROF_AREAS][k]) { prof.ckpt[mapIdx % PROF_AREAS][k] = (uint8_t)(i + 1); return true; }
	return false;
}
bool foundAnyCheckpoints(int mapIdx) { // SaveData.FoundAnyCheckpoints (CheatMode: every table entry counts)
	if (testUnlockAll) { const std::vector<CkptDef> *l = ckptList(mapIdx); return l && !l->empty(); }
	return prof.ckpt[mapIdx % PROF_AREAS][0] != 0;
}
std::vector<std::string> getCheckpoints(int mapIdx) { // SaveData.GetCheckpoints: the reached levels in the order they were reached (CheatMode: all)
	std::vector<std::string> r; const std::vector<CkptDef> *l = ckptList(mapIdx); if (!l) return r;
	if (testUnlockAll) { for (const CkptDef &c : *l) r.push_back(c.level); return r; }
	for (int k = 0; k < PROF_CKPTS && prof.ckpt[mapIdx % PROF_AREAS][k]; k++) { int i = prof.ckpt[mapIdx % PROF_AREAS][k] - 1; if (i < (int)l->size()) r.push_back((*l)[(size_t)i].level); }
	return r;
}
const char *checkpointNameKey(int mapIdx, const char *level) { const CkptDef *c = ckptDef(mapIdx, level); return c ? c->name : nullptr; } // AreaData.GetCheckpointName (Dialog key)
// Session(area, checkpoint): StartedFromBeginning is false for a checkpoint start
std::string nextStartCheckpoint; // set by OuiChapterPanel.Start(checkpoint), consumed by the next chapter start (LevelEnter.Go(new Session(Area, checkpoint)))
bool sessStartedFromBeginning = true; // Session.StartedFromBeginning / StartCheckpoint
void checkpointSessionApply(int mapIdx) { // the Session constructor's checkpoint branch (called by startMap before the first room loads)
	const CkptDef *c = startCheckpoint.empty() ? nullptr : ckptDef(mapIdx, startCheckpoint.c_str());
	sessStartedFromBeginning = startCheckpoint.empty();
	if (!c) return;
	sessDreaming = c->dreaming;                                  // GetCheckpointDreaming: the checkpoint's own Dreaming
	if (c->cold) coreMode = sessCoreMode = 2;                    // GetCheckpointCoreMode
	if (c->invDefault) invDreamDash = true;                      // PlayerInventory.Default
	if (c->ch6end) invDashes = 2;                                // PlayerInventory.CH6End
	if (c->flag) sessFlags.insert(c->flag);                      // Session.SetFlag for the checkpoint's Flags
}
