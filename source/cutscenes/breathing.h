// breathing.h - declarations from cutscenes/breathing.cpp that other modules use.
#pragma once

struct BreathingRumbler { float strength = 0.2f; bool removed = false; };
struct BreathingMg {
	struct Particle { float x = 0, y = 0, speed = 0, scale = 0, sine = 0; };
	bool active = false, completed = false, pausing = false, winnable = true, removed = false;
	BreathingRumbler *rumbler = nullptr;
	float boxAlpha = 0, featherAlpha = 0, bgAlpha = 0, feather = 0, speed = 0, stablizedTimer = 0, currentTargetBounds = 160.f, currentTargetCenter = 0, speedMultiplier = 1.f, insideTargetTimer = 0;
	bool boxEnabled = false; float trailSpeed = 0; bool losing = false; float losingTimer = 0;
	float fx = 960.f, fy = 540.f - 128.f, frot = 0.f;          // featherSprite.Position / Rotation
	bool fluttering = false; float flutterT = 0.f; bool fVisible = true; // featherSprite: "hover" (frame 0) / "flutter" (frames 0-3 at 0.1 s)
	float waveCounter = 0.f, waveValue = 0.f;                   // featherWave = SineWave(0.25)
	bool sineOn = false; StySine sine;                          // sine = SineWave(0.12), added by FadeBoxIn
	std::string text; float textAlpha = 0, timer = 0;
	Particle particles[50]; float particleSpeed = 120.f, particleAlpha = 0;
	bool sliceVisible = false; float sliceX = 0, sliceY = 0, sliceSx = 0, sliceSy = 0; // featherSlice
	bool halvesVisible = false; float halfLX = 0, halfLY = 0, halfRX = 0, halfRY = 0;  // featherHalfLeft / Right
};
extern BreathingMg bmg;
void bmgHud();
void bmgStart(bool winnable, BreathingRumbler *rumbler);
