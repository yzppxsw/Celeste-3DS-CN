// cutscenes/grannies.cpp - NPC07X_Granny_Ending (7X lvl_03, kind 22) and NPC09_Granny_Inside (9A lvl_02, kind 24) with their TalkRoutines (Celeste/NPC07X_Granny_Ending.cs, NPC09_Granny_Inside.cs).
// Ported with the same pattern as NPC06_Granny (cutscenes/ch6.cpp): an Actor "granny" + Hahaha follower + TalkComponent; the TalkRoutine is the cutscene, EndTalking its OnEnd.
// Not modelled: the CH10 debug-mode easter egg of NPC07X.
// ------------------------------------------------------------------ NPC07X_Granny_Ending
#include "game_internal.h"
static int g7xConv = 0;
static Coro g7xStartLaughing() { if (Actor *g = actorFind("granny07x")) g->spr.play("laugh"); co_await waitFrame(); }
static Coro g7xStopLaughing() { if (Actor *g = actorFind("granny07x")) g->spr.play("idle"); co_await waitFrame(); }
static Coro cs07xGranny() { // TalkRoutine
	Actor *g = actorFind("granny07x"); if (!g) co_return;
	player.setState(StDummy); player.forceCameraUpdate = true;
	while (!player.onGroundAt(player.x, player.y)) co_await waitFrame();
	co_await sub(csPlayerWalkToExact((int)g->x - 16));
	player.facing = 1;
	if (g7xConv == 0 || g7xConv == 1) {
		co_await waitSeconds(0.5f);
		co_await sub(csZoomTo(g->x - camX, g->y - camY - 32.f, 2.f, 0.5f)); // ZoomTo(Position - Camera.Position + (0, -32), 2, 0.5)
		std::vector<std::function<Coro()>> ev; ev.push_back(g7xStartLaughing); ev.push_back(g7xStopLaughing);
		co_await sub(csSay(g7xConv == 0 ? "CH7_CSIDE_OLDLADY" : "CH7_CSIDE_OLDLADY_B", ev));
	}
	co_await sub(csZoomBack(0.5f));
}
static void cs07xGrannyEnd(bool) { // EndTalking
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false;
	g7xConv++;
	if (Actor *g = actorFind("granny07x")) g->spr.play("idle");
}
void g7xRoomLoad() { // ctor + Added
	int n = firstEnt(E_CSNPC, 22); if (n < 0) return;
	Actor &g = actorAdd("granny", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, "granny07x"); g.facing = -1; g.depth = 1000; g.spr.play("idle"); // Sprite.Scale.X = -1
	Haha &h = hahaAdd((float)ents[(size_t)n].x + 8.f, (float)ents[(size_t)n].y - 4.f, "", false, 0.f, 0.f); h.setEnabled(false); hahaFollow.push_back({(int)hahas.size() - 1, "granny07x"});
	g7xConv = 0;
	Talker &t = talkerAdd("granny07x", -20, -8, 40, 8, [] { csStart("NPC07X_Granny_Ending", cs07xGranny(), cs07xGrannyEnd); });
	t.enabledFn = [] { return g7xConv < 2; }; // talker.Enabled = false after the second conversation
}

// ------------------------------------------------------------------ NPC09_Granny_Inside
static int g9iConv = 0; static bool g9iTalking = false;
static bool g9iHasDoorConv() { return csHasFlag("granny_door") && !csHasFlag("granny_door_done"); }
static bool g9iTalkerEnabled() { if (g9iConv <= 0 || g9iConv >= 4) return g9iHasDoorConv(); return true; }
static Coro g9iStartLaughing() { if (Actor *g = actorFind("granny09in")) g->spr.play("laugh"); co_await waitFrame(); }
static Coro g9iStopLaughing() { if (Actor *g = actorFind("granny09in")) g->spr.play("idle"); co_await waitFrame(); }
static Coro cs09iGranny() { // TalkRoutine
	Actor *g = actorFind("granny09in"); if (!g) co_return;
	player.setState(StDummy); player.dashes = 1; player.forceCameraUpdate = true;
	while (!player.onGroundAt(player.x, player.y)) co_await waitFrame();
	co_await sub(csPlayerWalkToExact((int)g->x - 16));
	player.facing = 1; player.forceCameraUpdate = false;
	float zx = g->x - 8.f - camX, zy = 110.f;
	std::vector<std::function<Coro()>> ev; ev.push_back(g9iStartLaughing); ev.push_back(g9iStopLaughing);
	if (g9iHasDoorConv()) { g->facing = -1; co_await sub(csZoomTo(zx, zy, 2.f, 0.5f)); co_await sub(csSay("APP_OLDLADY_LOCKED")); }
	else if (g9iConv == 0) { co_await waitSeconds(0.5f); g->facing = -1; co_await waitSeconds(0.25f); co_await sub(csZoomTo(zx, zy, 2.f, 0.5f)); co_await sub(csSay("APP_OLDLADY_B", ev)); }
	else if (g9iConv >= 1 && g9iConv <= 3) { g->facing = -1; co_await sub(csZoomTo(zx, zy, 2.f, 0.5f)); co_await sub(csSay(g9iConv == 1 ? "APP_OLDLADY_C" : g9iConv == 2 ? "APP_OLDLADY_D" : "APP_OLDLADY_E", ev)); }
	co_await sub(csZoomBack(0.5f));
}
static void cs09iGrannyEnd(bool) { // EndTalking
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false;
	if (g9iHasDoorConv()) csSetFlag("granny_door_done");
	else { sessIncCounter("granny"); g9iConv++; }
	if (Actor *g = actorFind("granny09in")) g->spr.play("idle");
	g9iTalking = false;
}
static void g9iOnTalk() { g9iTalking = true; csStart("NPC09_Granny_Inside", cs09iGranny(), cs09iGrannyEnd); }
bool g9iPreTick() { // Update: the first conversation starts when the player comes within 48 px
	Actor *g = actorFind("granny09in"); if (!g || player.dead) return false;
	if (!g9iTalking && g9iConv == 0 && fabsf((float)player.x - g->x) < 48.f) { g9iOnTalk(); return true; }
	return false;
}
void g9iRoomLoad() { // ctor + Added
	int n = firstEnt(E_CSNPC, 24); if (n < 0) return;
	Actor &g = actorAdd("granny", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, "granny09in"); g.depth = 1000; g.spr.play("idle");
	Haha &h = hahaAdd((float)ents[(size_t)n].x + 8.f, (float)ents[(size_t)n].y - 4.f, "", false, 0.f, 0.f); h.setEnabled(false); hahaFollow.push_back({(int)hahas.size() - 1, "granny09in"});
	g9iConv = sessGetCounter("granny"); g9iTalking = false; // conversation = Session.GetCounter("granny")
	Talker &t = talkerAdd("granny09in", -20, -8, 40, 8, [] { g9iOnTalk(); });
	t.enabledFn = [] { return g9iTalkerEnabled(); };
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerGranniesHooks() {
	csAddRoomHook(g7xRoomLoad);
	csAddPreHook(g9iPreTick);
	csAddRoomHook(g9iRoomLoad);
}
