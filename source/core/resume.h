// resume.h - declarations from core/resume.cpp that other modules use.
#pragma once

static const int RES_SLOT_BASE = 20;
struct ResumeSnap {
	int mapIdx = 0, respawnX = 0, respawnY = 0, deaths = 0, deathsInLevel = 0, coreMode = 0; uint64_t time = 0;
	bool cassette = false, heart = false, dreaming = false, grabbedGolden = false, startedFromBeginning = true, firstLevel = true;
	std::string level, startCheckpoint; std::set<std::string> flags, levelFlags; std::map<std::string, int> counters;
	std::vector<std::pair<int, int>> gone; std::vector<uint32_t> berries;
	bool hasV4 = false, unlockedCSide = false, beatBest = false; std::string furthest; uint8_t summitGems = 0; OldStatsSnap old; // format 4
	bool hasV3 = false; std::vector<std::pair<int, int>> keys; AudioState audio; bool hasAudio = false; std::string colorGrade; float lightAdd = 0.f, bloomAdd = 0.f, darkAlpha = 0.75f; int dashes = 0, dashesStart = 0; bool hitCheckpoint = false; // format 3
	bool hasInv = false; int invDashesV = 1; bool invDreamV = true, invBackpackV = true, invNoRefillsV = false; // Session.Inventory (PlayerInventory), format 2
};
extern ResumeSnap pendingResume;
extern bool hasPendingResume;
extern bool resumeChapterRunning;
bool resumeRead(int slot, ResumeSnap &s);
