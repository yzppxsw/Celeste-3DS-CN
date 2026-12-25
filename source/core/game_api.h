// game_api.h - declarations from core/game_api.cpp that other modules use.
#pragma once

static_assert(PROF_SLOTS == 3 && SETTINGS_SLOT >= PROF_SLOTS && BINDS_SLOT != SETTINGS_SLOT && LANG_SLOT != SETTINGS_SLOT && LANG_SLOT != BINDS_SLOT && LANG_SLOT < RES_SLOT_BASE && BINDS_SLOT < RES_SLOT_BASE && STATS_SLOT < RES_SLOT_BASE && STATS_SLOT > LANG_SLOT && STATS_SLOT > BINDS_SLOT && STATS_SLOT > SETTINGS_SLOT, "save slots must not overlap");
void game_reset();
void levelSoundsEnd();
