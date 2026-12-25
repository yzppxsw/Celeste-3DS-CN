// area_music.h - declarations from audio/area_music.cpp that other modules use.
#pragma once

void areaMusicBegin(int mapIdx); // AreaData.OnLevelBegin: which music handler the level gets
void areaMusicUpdate();          // OldSiteChaseMusicHandler / TempleEndingMusicHandler.Update
