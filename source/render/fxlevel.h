// fxlevel.h - declarations from render/fxlevel.cpp that other modules use.
#pragma once

struct VertexLight { // VertexLight(Vector2 position, Color color, float alpha, int startFade, int endFade)
	float x = 0, y = 0; uint32_t color = 0xFFFFFFFF; float alpha = 1.f, startRadius = 16.f, endRadius = 32.f; // Color (RRGGBBAA), Alpha, StartRadius, EndRadius
	float inSolidAlphaMultiplier = 1.f; bool inSolid = false, visible = true;
	VertexLight() {}
	VertexLight(float x_, float y_, uint32_t c, float a, int startFade, int endFade): x(x_), y(y_), color(c), alpha(a), startRadius((float)startFade), endRadius((float)endFade) {}
	void update() { inSolidAlphaMultiplier = approach(inSolidAlphaMultiplier, inSolid ? 0.f : 1.f, DT * 4.f); } // VertexLight.Update
};
static inline int fxDivisor() {
#ifdef FX_FORCE_ON
	if (getenv("FXQ")) return atoi(getenv("FXQ")) >= 1 ? 2 : 1;
#endif
	return (stereoRequested || settings.FxQuality >= 1) ? 2 : 1; }
extern VertexLight playerLight;
extern float lvBloomBase , lvBloomStrength;
extern std::string cgLast;
extern float cgEase , cgEaseSpeed;
int fxArea();
float fxAreaBloomBase(int a);
const char *fxAreaColorGrade(int a);
void backgroundFadeInAdd(uint32_t color, float delay, float duration);
struct TrailHair { int n = 0, facing = 1, frame = 0; float hx[8] = {0}, hy[8] = {0}, sx = 1.f; };
void trailReleaseTarget();
void trailDrawHair(const TrailHair &h, float ox, float oy, float k);
struct TrailSnapshot { // TrailManager.Snapshot, the Image part frozen at Add: the frame, its origin, the sprite offset and the Scale
	bool hasHair = false; TrailHair hair; // PlayerHair: baked into the shared buffer (cell = the slot index), drawn tinted
	bool used = false, drawn = false, rawDT = false;
	int sub = -1; float x = 0, y = 0, px = 0, py = 0, ox = 0, oy = 0, scx = 1, scy = 1; // Position (entity), Sprite.Position, texture origin, SpriteScale
	uint32_t color = 0xFFFFFFFF; float percent = 0.f, duration = 1.f; int depth = 0;
};
TrailSnapshot *trailAdd(const Sprite &spr, float x, float y, float scx, float scy, uint32_t color, int depth, float duration = 1.f, bool useRawDeltaTime = false, const TrailHair *hair = nullptr);
TrailSnapshot *trailAddActor(Actor &a, uint32_t color, float duration = 1.f);
void trailAddSprite(const Sprite &spr, float x, float y, float sx, float sy, uint32_t color, int depth, float duration, const BHair *bh);
extern float dsTimer;
