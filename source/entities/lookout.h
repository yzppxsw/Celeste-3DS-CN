// lookout.h - declarations from entities/lookout.cpp that other modules use.
#pragma once

struct LookData {
	std::string pfx; // animPrefix, chosen when the player uses the lookout
	Sprite sp; bool interacting = false, onlyY = false, summit = false, talkOn = true, hudOn = false, trackMode = false;
	std::vector<std::pair<float, float>> nodes; int node = 0; float nodePercent = 0.f, easer = 0.f, trackPercent = 0.f;
	float timer[4] = {}, mult[4] = {}, edge[4] = {}; // left, right, up, down arrows (Hud)
	int fadeCo = -1, zoomCo = -1;
	float pulse = 1.f; int pulseFrame = -1, lightTick = -1; std::string pulseId; // VertexLight.CreatePulseTween (0.5 s, no easer): started on the last frame of idle
};
extern std::deque<LookData> looks;
void lookoutLoad(Ent &e);
void lookoutDraw(const Ent &e, float cx, float cy, bool front);
