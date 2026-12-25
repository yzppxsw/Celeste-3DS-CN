// glider.h - declarations from entities/glider.cpp that other modules use.
#pragma once

struct SineW { float freq = 1.f, counter = 0.f, value = 0.f, valueOverTwo = 0.f; void set(float c) { counter = fmodf(c + PC_PI * 8.f, PC_PI * 8.f); value = sinf(counter); valueOverTwo = sinf(counter / 2.f); } void update() { set(counter + PC_PI * 2.f * freq * DT); } void randomize() { set(prFloat() * (PC_PI * 2.f) * 2.f); } };
struct GliderX {
	bool bubble = false, tutorial = false, destroyed = false, removePending = false;
	Sprite spr; SineW sine; SoundSource fallSfx;
	float startX = 0, startY = 0, noGravityTimer = 0, highFrictionTimer = 0, destroyT = 0; V2 prevLift;
	bool destroyStart = false;
	int gui = -1; // BirdTutorialGui (birds.cpp bgui slot) of a tutorial glider
};
void gliderLoad(Ent &e);
void gliderDraw(const Ent &e, float cx, float cy, bool front);
