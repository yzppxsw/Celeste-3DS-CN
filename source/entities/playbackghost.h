// playbackghost.h - declarations from entities/playbackghost.cpp that other modules use.
#pragma once

struct PgFrame { float x, y, ts, sx, sy, ddx, ddy; int facing; uint32_t hair; std::string anim; };
extern std::vector<std::pair<std::string, std::vector<PgFrame>>> pgTutorials;
const std::vector<PgFrame> *pgTutorial(const std::string &name);
struct PgData {
	Sprite spr; const std::vector<PgFrame> *tl = nullptr;
	float sx0 = 0, sy0 = 0, px = 0, py = 0, lastX = 0, lastY = 0;       // start, Position, LastPosition
	float time = 0, loopDelay = 0, startDelay = 0, trimStart = 0, trimEnd = 0, duration = 0, rangeMinX = -3.4e38f, rangeMaxX = 3.4e38f;
	int index = 0; bool visible = false, showTrail = false;
	int hfacing = 0; uint32_t hairCol = 0xAC3232FFu; float ddx = 0, ddy = 0; // Hair.Facing / Hair.Color / DashDirection
	float hx[4] = {0, 0, 0, 0}, hy[4] = {0, 0, 0, 0};                    // PlayerHair.Nodes (HairCount 4)
};
extern std::deque<PgData> pgd;
bool pgHairMeta(const Sprite &sp, HairMeta *out);
void pgHairAfterUpdate(PgData &d);
void pgSetFrame(PgData &d, int index, bool inScene);
void pgLoad(Ent &e);
void pgDraw(const Ent &e, float cx, float cy, bool front);
