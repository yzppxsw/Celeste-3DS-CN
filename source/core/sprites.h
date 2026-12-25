// sprites.h - declarations from core/sprites.cpp that other modules use.
#pragma once

struct SAnim { std::string id, go; float delay = 0; bool loop = false; std::vector<int> frames; };
struct SData {
	std::string id, start; float jx = 0, jy = 0, ox = 0, oy = 0; bool hasOrigin = false;
	std::vector<SAnim> anims; std::vector<std::pair<std::string, std::string>> hair; // hair: frame path -> "x,y:frame|..."
};
extern std::vector<SData> spriteBank;
void loadSpriteBank();
SData *spriteData(const char *id);
struct Sprite {
	SData *data = nullptr; const SAnim *cur = nullptr;
	std::string currentId, lastId; int frame = 0; float timer = 0, rate = 1; bool animating = false;
	float px = 0, py = 0, scx = 1, scy = 1; // Sprite.Position (relative to the entity) and Scale
	float rot = 0;                                     // Sprite.Rotation (rad, drawn around the Justify pivot)
	int shown = -1;                                  // MTexture currently shown
	std::string onFinishId; bool finished = false;  // set when an animation without goto ran out (OnFinish)
	std::string lastFrameEv; // Sprite.OnLastFrame: the id of the animation that just ran out (set before its goto; the owner consumes and clears it)
	void create(const char *id) { data = spriteData(id); cur = nullptr; currentId.clear(); animating = false; frame = 0; timer = 0; rate = 1; scx = scy = 1; if (data && !data->start.empty()) play(data->start); }
	const SAnim *find(const std::string &id) const { if (data) for (auto &a : data->anims) if (a.id == id) return &a; return nullptr; }
	bool has(const std::string &id) const { return find(id) != nullptr; }
	void play(const std::string &id, bool restart = false) {
		if (currentId != id || restart) {
			const SAnim *a = find(id); if (!a) return;
			currentId = lastId = id; cur = a; animating = a->delay > 0; timer = 0; frame = 0; shown = a->frames.empty() ? -1 : a->frames[0];
		}
	}
	void update(float dt = RAW_DT) {
		if (!animating || !cur) return;
		timer += dt * rate;
		if (fabsf(timer) < cur->delay) return;
		int sg = timer > 0 ? 1 : -1;
		frame += sg; timer -= sg * cur->delay;
		if (frame < 0 || frame >= (int)cur->frames.size()) {
			std::string was = currentId; lastFrameEv = currentId;
			std::string go = cur->loop ? cur->id : cur->go;
			if (!go.empty()) { // Chooser.Choose over "a:4,b"
				std::vector<std::pair<std::string, int>> opts; int total = 0; size_t q = 0;
				while (q <= go.size()) { size_t w = go.find(',', q); if (w == std::string::npos) w = go.size(); std::string o = go.substr(q, w - q); size_t c = o.find(':'); int wt = 1; if (c != std::string::npos) { wt = atoi(o.c_str() + c + 1); o = o.substr(0, c); } opts.push_back({o, wt}); total += wt; q = w + 1; }
				int r = rand() % (total ? total : 1), pick = 0; for (size_t i = 0; i < opts.size(); i++) { if (r < opts[i].second) { pick = (int)i; break; } r -= opts[i].second; }
				const SAnim *n = find(opts[pick].first);
				if (n && !n->frames.empty()) { currentId = lastId = n->id; cur = n; frame = frame < 0 ? (int)n->frames.size() - 1 : 0; shown = n->frames[frame]; } // an animation whose frames are not in the atlas (the user's Gameplay atlas has only characters/bird/flyup00 for 'flyupIdle' frames 10-15) is never entered: the last frame stays
			} else {
				frame = frame < 0 ? 0 : (int)cur->frames.size() - 1;
				animating = false; onFinishId = currentId; finished = true; currentId.clear(); cur = nullptr; timer = 0;
			}
		} else shown = cur->frames[frame];
	}
	int curSub() const { // the frame being shown (also after an animation ended: its last frame)
		return shown;
	}
	// Draws at the entity position (ex, ey): origin = Origin, or Justify * frame size
	void render(float ex, float ey, float camx, float camy, uint32_t tint = 0, float alpha = 1) {
		int s = curSub(); if (s < 0 || !data) return;
		const Sub &u = subs[s];
		float ox = data->hasOrigin ? data->ox : u.w * data->jx, oy = data->hasOrigin ? data->oy : u.h * data->jy;
		plat_alpha = alpha;
		if (rot != 0) drawSubRot(s, floorf(ex + px - camx), floorf(ey + py - camy), ox, oy, scx, scy, rot, tint);
		else drawSub(s, floorf(ex + px - camx), floorf(ey + py - camy), ox, oy, scx, scy, tint);
		plat_alpha = 1;
	}
};
bool sprHairMeta(const Sprite &sp, HairMeta *out);
struct BHair {
	float nx[4] = {0, 0, 0, 0}, ny[4] = {0, 0, 0, 0}; int facing = 0; // Nodes, Facing (Facings.Left = -1 / Right = 1; the field default is 0)
	uint32_t color = 0x9B3FB5FFu; float alpha = 1.f;                  // BadelineOldsite.HairColor 9B3FB5
	void start(float ex, float ey) { for (int i = 0; i < 4; i++) { nx[i] = ex + (float)((0 - facing) * 200); ny[i] = ey + 200.f; } } // PlayerHair.Start (Entity.Position + ((0 - Facing) * 200, 200))
	// PlayerHair.AfterUpdate: rx / ry = Sprite.RenderPosition (Entity.Position + Sprite.Position), sy = Sprite.Scale.Y
	void after(const Sprite &sp, float rx, float ry, float sy) {
		HairMeta hm = {0, 0, 0, 0}; float ox = 0.f, oy = 0.f;
		if (sprHairMeta(sp, &hm) && hm.vis) { ox = (float)hm.x; oy = (float)hm.y; }
		float fc = (float)facing;
		nx[0] = rx + 0.f + ox * fc; ny[0] = ry + -9.f * sy + oy;
		float tx = nx[0] + (0.f - fc) * 0.5f * 2.f, ty = ny[0] + 2.f, px = nx[0], py = ny[0];
		for (int i = 1; i < 4; i++) {
			float m = (1.f - (float)i / 4.f * 0.5f) * 64.f * DT;
			float dx = tx - nx[i], dy = ty - ny[i], len = sqrtf(dx * dx + dy * dy);
			if (len <= m || len == 0.f) { nx[i] = tx; ny[i] = ty; } else { nx[i] += dx / len * m; ny[i] += dy / len * m; } // Calc.Approach
			dx = nx[i] - px; dy = ny[i] - py; len = sqrtf(dx * dx + dy * dy);
			if (len > 3.f) { nx[i] = px + dx / len * 3.f; ny[i] = py + dy / len * 3.f; }
			tx = nx[i] + (0.f - fc) * 0.5f; ty = ny[i] + 2.f; px = nx[i]; py = ny[i];
		}
	}
	// PlayerHair.Render at screen offset (ox, oy) (the Nodes are in the owner's world / buffer space); Nodes[0] is floored in place
	void render(const Sprite &sp, float ox, float oy, float scaleX, float amul) {
		HairMeta hm = {0, 0, 0, 0};
		if (!sprHairMeta(sp, &hm) || !hm.vis || hairSub < 0) return; // Sprite.HasHair
		nx[0] = floorf(nx[0]); ny[0] = floorf(ny[0]);
		const int off[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
		uint32_t fill = (color & 0xFFFFFF00u) | (uint32_t)((float)(color & 255u) * alpha + 0.5f);
		plat_alpha = amul;
		for (int i = 0; i < 4; i++) { // the outline: Border * Alpha at the four neighbours of every node
			int s = (i == 0 && hm.frame < (int)bangs.size()) ? bangs[(size_t)hm.frame] : hairSub;
			float num = 0.25f + (1.f - (float)i / 4.f) * 0.75f, sx = (i == 0 ? (float)facing : num) * fabsf(scaleX);
			for (auto &o : off) drawSub(s, ox + nx[i] + (float)o[0], oy + ny[i] + (float)o[1], 5.f, 5.f, sx, num, 0x000000FFu);
		}
		for (int i = 3; i >= 0; i--) {
			int s = (i == 0 && hm.frame < (int)bangs.size()) ? bangs[(size_t)hm.frame] : hairSub;
			float num = 0.25f + (1.f - (float)i / 4.f) * 0.75f, sx = (i == 0 ? (float)facing : num) * fabsf(scaleX);
			drawSub(s, ox + nx[i], oy + ny[i], 5.f, 5.f, sx, num, fill);
		}
		plat_alpha = 1.f;
	}
};
