// tentacles.cpp - ReflectionTentacles (Celeste/ReflectionTentacles.cs): the purple hair that rises behind the player in Reflection and in the Golden Ridge gondola scene.
// Every set is one Entity of the original (Create(fear, slideUntil, layer, nodes)); an E_TENTACLES map entity makes four of them (layers 0..3). Display only.
// The geometry is the original's vertex list (11 textured quads per tentacle) drawn with plat_tris (Texture.fx: texture * vertex colour).
#include "game_internal.h"

std::vector<std::unique_ptr<ReflTent>> tentacleSets; // the ReflectionTentacles entities of the scene
#ifdef CELESTE_REMOTE // hardware test build: time spent here, reported by `prof` (render/frame.cpp)
extern double g_tentUs[2]; extern int g_hwSkip;
namespace { struct TentTimer { int k; double t = plat_prof_us(); ~TentTimer() { g_tentUs[k] += plat_prof_us() - t; } }; }
#endif

ReflTent *tentacleCreate(float fear, int slideUntil, int layer, const std::vector<std::pair<float, float>> &nodes) { // new ReflectionTentacles().Create(...); Scene.Add
	tentacleSets.emplace_back(new ReflTent); ReflTent *r = tentacleSets.back().get(); r->create(fear, slideUntil, layer, nodes); return r;
}
void tentacleRoomLoad() { // Level.LoadLevel "tentacles": Add(new ReflectionTentacles(data, offset)); Added adds layers 1..3, then Awake
	tentacleSets.clear();
	for (const Ent &e : ents) {
		if (e.type != E_TENTACLES || e.removed) continue;
		std::vector<std::pair<float, float>> nodes; nodes.push_back({(float)e.d.x, (float)e.d.y});
		for (size_t k = 0; k + 1 < e.d.tiles.size(); k += 2) nodes.push_back({(float)(int16_t)e.d.tiles[k], (float)(int16_t)e.d.tiles[k + 1]});
		if (nodes.size() < 2) continue;
		int f = e.d.flags & 3; float fear = f == 1 ? 16.f : f == 2 ? 40.f : f == 3 ? 80.f : 0.f; int slide = (e.d.flags >> 2) & 0x3F;
		std::vector<ReflTent *> made;
		made.push_back(tentacleCreate(fear, slide, 0, nodes));
		for (int l = 1; l < 4; l++) made.push_back(tentacleCreate(fear, slide, l, nodes));
		for (ReflTent *r : made) r->createdFromLevel = true;
	}
	for (auto &r : tentacleSets) r->awake();
}
void tentaclesUpdate() {
#ifdef CELESTE_REMOTE
	TentTimer tm{0};
#endif
	for (size_t i = 0; i < tentacleSets.size();) { if (tentacleSets[i]->removed) { tentacleSets.erase(tentacleSets.begin() + (long)i); continue; } tentacleSets[i]->update(); i++; } }
void tentaclesRender(int phase, float cx, float cy) { // phase 0: layers 3, 2 (depth 10011 / 10010, behind the bg tiles), 1: layer 1 (8990), 2: layer 0 (-1000000)
#ifdef CELESTE_REMOTE
	if (g_hwSkip & 1) return;
	TentTimer tm{1};
#endif
	static const int order[3][2] = {{3, 2}, {1, -1}, {0, -1}};
	for (int k = 0; k < 2; k++) {
		int l = order[phase][k]; if (l < 0) continue;
		for (auto &r : tentacleSets) if (!r->removed && r->layer == l) r->render(cx, cy);
	}
}
void tentaclesRemoveAll() { for (auto &r : tentacleSets) r->removed = true; } // ReflectionTentacles.RemoveSelf of every set
void tentaclesRetreatAll() { for (auto &r : tentacleSets) r->retreat(); } // ReflectionTentacles.Retreat of every set (FinalBoss / NPC06_Badeline_Crying)

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerTentaclesHooks() {
	csAddRoomHook(tentacleRoomLoad);
}
