// hooks.cpp - registers every module's cutscene starters, room / tick / HUD hooks and events.
// These used to be static constructors; they now run from game_init() in the old include order, which is also
// the order the hooks are called in (update and draw order).
#include "game_internal.h"

void registerTheoHooks(); // entities/theo.cpp
void registerFinalBossHooks(); // entities/final_boss.cpp
void registerNpcHooks(); // cutscenes/npc.cpp
void registerCh0Ch2Hooks(); // cutscenes/ch0_ch2.cpp
void registerCh3Ch4Hooks(); // cutscenes/ch3_ch4.cpp
void registerCh5Hooks(); // cutscenes/ch5.cpp
void registerCh6Hooks(); // cutscenes/ch6.cpp
void registerGranniesHooks(); // cutscenes/grannies.cpp
void registerGondolaHooks(); // entities/gondola.cpp
void registerTentaclesHooks(); // entities/tentacles.cpp
void registerBreathingHooks(); // cutscenes/breathing.cpp
void registerCh4GondolaHooks(); // cutscenes/ch4_gondola.cpp
void registerCampfireHooks(); // cutscenes/campfire.cpp
void registerStarjumpHooks(); // entities/starjump.cpp
void registerEndingsHooks(); // cutscenes/endings.cpp
void registerCreditsFlightHooks(); // cutscenes/credits_flight.cpp
void registerFarewellHooks(); // cutscenes/farewell.cpp
void registerEffectsHooks(); // cutscenes/effects.cpp

void registerGameHooks() {
	static bool done = false; if (done) return; done = true;
	registerTheoHooks();
	registerFinalBossHooks();
	registerNpcHooks();
	registerCh0Ch2Hooks();
	registerCh3Ch4Hooks();
	registerCh5Hooks();
	registerCh6Hooks();
	registerGranniesHooks();
	registerGondolaHooks();
	registerTentaclesHooks();
	registerBreathingHooks();
	registerCh4GondolaHooks();
	registerCampfireHooks();
	registerStarjumpHooks();
	registerEndingsHooks();
	registerCreditsFlightHooks();
	registerFarewellHooks();
	registerEffectsHooks();
}
