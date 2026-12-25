// tentacles.h - declarations from entities/tentacles.cpp that other modules use.
#pragma once

struct ReflTent {
	struct Tentacle { float x = 0, y = 0, width = 0, length = 0, approach = 0, waveOffset = 0; int texIndex = 0, fillerIndex = 0; float fromX = 0, fromY = 0, lerpPercent = 0, lerpDuration = 0; };
	int index = 0, layer = 0, slideUntilIndex = 0, count = 0; bool createdFromLevel = false, removed = false;
	std::vector<std::pair<float, float>> nodes;
	float posX = 0, posY = 0, outX = 0, outY = 0, lastOutX = 0, lastOutY = 0, ease = 0, fearDistance = 0, offset = 0, soundDelay = 0.25f;
	uint32_t color = 0x800080FF; float colorScale = 1.f; // Color.Purple until Create picks the layer's; scaled when the last node is reached
	Tentacle t[100];
	std::vector<PVtx> verts; int vertexCount = 0;

	static const int NodesPerTentacle = 10;
	static float perpX(float x, float y) { (void)x; return -y; }
	static void closestOnLine(float ax, float ay, float bx, float by, float px, float py, float *ox, float *oy) { // Calc.ClosestPointOnLine
		float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
		float tt = (wx * vx + wy * vy) / (vx * vx + vy * vy); tt = tt < 0.f ? 0.f : tt > 1.f ? 1.f : tt;
		*ox = ax + vx * tt; *oy = ay + vy * tt;
	}
	static void normalize(float *x, float *y) { float l = sqrtf(*x * *x + *y * *y); if (l > 0.f) { *x /= l; *y /= l; } else { *x = *y = 0.f; } } // SafeNormalize
	static float angleLerp(float a, float b, float t) { // Calc.AngleLerp(a, b, t) = a + AngleDiff(a, b) * t
		float d = fmodf(b - a, 6.2831855f); if (d > 3.1415927f) d -= 6.2831855f; else if (d < -3.1415927f) d += 6.2831855f;
		return a + d * t;
	}

	void targetPosition(const Tentacle &tt, float pX, float pY, float along, float *ox, float *oy) const { // TargetTentaclePosition
		float bx = pX - outX * offset, by = pY - outY * offset, tx = bx, ty = by;
		float perpx = perpX(outX, outY), perpy = outX;
		if (hasPlayer) { closestOnLine(tx - perpx * 200.f, ty - perpy * 200.f, tx + perpx * 200.f, ty + perpy * 200.f, (float)player.x, (float)player.y, &tx, &ty); }
		float v4x = bx + perpx * (-220.f + along + tt.width * 0.5f), v4y = by + perpy * (-220.f + along + tt.width * 0.5f);
		float v5x = tx - v4x, v5y = ty - v4y, num = sqrtf(v5x * v5x + v5y * v5y);
		*ox = v4x + outX * num * 0.6f; *oy = v4y + outY * num * 0.6f;
	}
	bool hasPlayer = false; // the `player` field: assigned by Update (null before the first Update and while the player is gone)

	void create(float fear, int slideUntil, int lyr, const std::vector<std::pair<float, float>> &startNodes) { // Create
		nodes.clear();
		for (auto &n : startNodes) nodes.push_back({n.first + (float)(decoRandI(16) - 8), n.second + (float)(decoRandI(16) - 8)}); // Calc.Random.Range(-8, 8)
		posX = nodes[0].first; posY = nodes[0].second;
		outX = nodes[0].first - nodes[1].first; outY = nodes[0].second - nodes[1].second; normalize(&outX, &outY);
		fearDistance = fear; slideUntilIndex = slideUntil; layer = lyr;
		switch (lyr) {
		case 0: color = 0x3F2A4FFF; offset = 110.f; break;
		case 1: color = 0x7B3555FF; offset = 80.f; break;
		case 2: color = 0x662847FF; offset = 50.f; break;
		case 3: color = 0x492632FF; offset = 20.f; break;
		}
		float num2 = 0.f; int n3 = 0; count = 0;
		while (n3 < 100 && num2 < 440.f) {
			Tentacle &tt = t[n3];
			tt.approach = 0.25f + decoRandF() * 0.75f;
			tt.length = 32.f + decoRandFM(64.f);
			tt.width = 4.f + decoRandFM(16.f);
			targetPosition(tt, nodes[0].first, nodes[0].second, num2, &tt.x, &tt.y);
			tt.waveOffset = decoRandF();
			tt.texIndex = decoRandI(3); tt.fillerIndex = decoRandI(3); // arms.Count / fillers.Count (three each)
			tt.lerpDuration = 0.5f + decoRandFM(0.25f);
			num2 += tt.width; n3++; count++;
		}
		verts.assign((size_t)count * 12 * 6, PVtx());
	}
	void awake() { // Awake: tentacles whose first node the player already passed start retreated
		bool flag = false;
		while (index < (int)nodes.size() - 1) {
			float cx, cy; closestOnLine(nodes[(size_t)index].first, nodes[(size_t)index].second, nodes[(size_t)index].first + outX * 10000.f, nodes[(size_t)index].second + outY * 10000.f, csPcx(), csPcy(), &cx, &cy);
			float dx = nodes[(size_t)index].first - cx, dy = nodes[(size_t)index].second - cy;
			if (!(sqrtf(dx * dx + dy * dy) < fearDistance)) break;
			flag = true; retreat();
		}
		if (flag) { ease = 1.f; snap(); }
	}
	void retreat() {
		if (index < (int)nodes.size() - 1) {
			lastOutX = outX; lastOutY = outY; ease = 0.f; index++;
			if (layer == 0 && soundDelay <= 0.f) {
				float dx = nodes[(size_t)index - 1].first - nodes[(size_t)index].first, dy = nodes[(size_t)index - 1].second - nodes[(size_t)index].second;
				Audio::Play(sqrtf(dx * dx + dy * dy) > 180.f ? "event:/game/06_reflection/scaryhair_whoosh" : "event:/game/06_reflection/scaryhair_move");
			}
			for (int i = 0; i < count; i++) { t[i].lerpPercent = 0.f; t[i].fromX = t[i].x; t[i].fromY = t[i].y; }
		}
	}
	void moveTentacles(float px, float py) {
		float num = 0.f;
		for (int i = 0; i < count; i++) {
			float vx, vy; targetPosition(t[i], px, py, num, &vx, &vy);
			float k = 1.f - powf(0.1f * t[i].approach, DT);
			t[i].x += (vx - t[i].x) * k; t[i].y += (vy - t[i].y) * k;
			num += t[i].width;
		}
	}
	void snap() { // SnapTentacles
		float num = 0.f;
		for (int i = 0; i < count; i++) { t[i].lerpPercent = 1.f; targetPosition(t[i], nodes[(size_t)index].first, nodes[(size_t)index].second, num, &t[i].x, &t[i].y); num += t[i].width; }
	}
	void update() {
		soundDelay -= DT;
		float px, py;
		hasPlayer = !player.dead; // player = Scene.Tracker.GetEntity<Player>()
		if (slideUntilIndex > index) {
			closestOnLine(nodes[(size_t)index].first - outX * 10000.f, nodes[(size_t)index].second - outY * 10000.f, nodes[(size_t)index].first + outX * 10000.f, nodes[(size_t)index].second + outY * 10000.f, csPcx(), csPcy(), &px, &py);
			float dx = px - nodes[(size_t)index].first, dy = py - nodes[(size_t)index].second;
			if (sqrtf(dx * dx + dy * dy) < 32.f) {
				retreat();
				outX = nodes[(size_t)index - 1].first - nodes[(size_t)index].first; outY = nodes[(size_t)index - 1].second - nodes[(size_t)index].second; normalize(&outX, &outY);
			} else moveTentacles(px - outX * 190.f, py - outY * 190.f);
		} else {
			bool boss = false; for (const Ent &e : ents) if (e.type == E_FINALBOSS && !e.removed) boss = true; // Tracker.GetEntity<FinalBoss>() != null
			if (!boss && index < (int)nodes.size() - 1) {
				closestOnLine(nodes[(size_t)index].first, nodes[(size_t)index].second, nodes[(size_t)index].first + outX * 10000.f, nodes[(size_t)index].second + outY * 10000.f, csPcx(), csPcy(), &px, &py);
				float dx = nodes[(size_t)index].first - px, dy = nodes[(size_t)index].second - py;
				if (sqrtf(dx * dx + dy * dy) < fearDistance) retreat();
			}
			if (index > 0) {
				ease = approach(ease, 1.f, (float)(index != (int)nodes.size() - 1 ? 1 : 2) * DT);
				float a0 = atan2f(lastOutY, lastOutX), a1 = atan2f(nodes[(size_t)index - 1].second - nodes[(size_t)index].second, nodes[(size_t)index - 1].first - nodes[(size_t)index].first);
				float qe = 1.f - (1.f - ease) * (1.f - ease); // Ease.QuadOut
				float ang = angleLerp(a0, a1, qe); outX = cosf(ang); outY = sinf(ang);
				float num = 0.f;
				for (int i = 0; i < count; i++) {
					float vx, vy; targetPosition(t[i], nodes[(size_t)index].first, nodes[(size_t)index].second, num, &vx, &vy);
					if (t[i].lerpPercent < 1.f) {
						t[i].lerpPercent += DT / t[i].lerpDuration;
						float e3 = easeCubeInOut(fminf(t[i].lerpPercent, 1.f));
						t[i].x = t[i].fromX + (vx - t[i].fromX) * e3; t[i].y = t[i].fromY + (vy - t[i].fromY) * e3; // Vector2.Lerp(from, target, Ease.CubeInOut(percent))
					} else {
						float k = 1.f - powf(0.1f * t[i].approach, DT);
						t[i].x += (vx - t[i].x) * k; t[i].y += (vy - t[i].y) * k;
					}
					num += t[i].width;
				}
			} else moveTentacles(nodes[(size_t)index].first, nodes[(size_t)index].second);
		}
		colorScale = index == (int)nodes.size() - 1 ? 1.f - ease : 1.f;
		updateVertices();
	}

	void quad(int &n, float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy, int sub, int sx, int sw) { // Quad(a, b, c, d, subtexture): sx, sw = the slice of the sub (texels)
		if (sub < 0) return;
		const Sub &u = subs[sub];
		float l = (float)(u.x + sx), r = (float)(u.x + sx + sw), tp = (float)u.y, bt = (float)(u.y + u.h);
		float cr = (float)((color >> 24) & 255) / 255.f, cg = (float)((color >> 16) & 255) / 255.f, cb = (float)((color >> 8) & 255) / 255.f, ca = 1.f;
		float k = colorScale; cr *= k; cg *= k; cb *= k; ca *= k; // Color * (1 - ease)
		auto V = [&](float x, float y, float uu, float vv) { PVtx p; p.x = x; p.y = y; p.u = uu; p.v = vv; p.r = cr; p.g = cg; p.b = cb; p.a = ca; return p; };
		if ((size_t)n + 6 > verts.size()) return;
		verts[(size_t)n++] = V(ax, ay, l, tp); verts[(size_t)n++] = V(bx, by, r, tp); verts[(size_t)n++] = V(dx, dy, l, bt);
		verts[(size_t)n++] = V(dx, dy, l, bt); verts[(size_t)n++] = V(bx, by, r, tp); verts[(size_t)n++] = V(cx, cy, r, bt);
	}
	void updateVertices() {
		float vx = outY, vy = -outX; // -outwards.Perpendicular() with Perpendicular = (-y, x)
		int n = 0;
		static int armSub[3] = {-2, -2, -2}, fillSub[3] = {-2, -2, -2};
		if (armSub[0] == -2) for (int k = 0; k < 3; k++) { char nm[64]; snprintf(nm, sizeof nm, "scenery/tentacles/arms%02d", k); armSub[k] = findSub(nm); snprintf(nm, sizeof nm, "scenery/tentacles/filler%02d", k); fillSub[k] = findSub(nm); }
		for (int i = 0; i < count; i++) {
			float x = t[i].x, y = t[i].y;
			float v2x = vx * (t[i].width * 0.5f + 2.f), v2y = vy * (t[i].width * 0.5f + 2.f);
			int arm = armSub[t[i].texIndex], fill = fillSub[t[i].fillerIndex];
			if (fill >= 0) quad(n, x + v2x, y + v2y, x + v2x * 1.5f - outX * 240.f, y + v2y * 1.5f - outY * 240.f, x - v2x * 1.5f - outX * 240.f, y - v2y * 1.5f - outY * 240.f, x - v2x, y - v2y, fill, 0, subs[fill].w);
			float v3x = x, v3y = y, v4x = v2x, v4y = v2y;
			float num = t[i].length / 10.f;
			num += (t[i].lerpPercent <= 0.5f ? t[i].lerpPercent * 2.f : 1.f - (t[i].lerpPercent - 0.5f) * 2.f) * 6.f; // Calc.YoYo(LerpPercent) * 6
			int sliceW = arm >= 0 ? subs[arm].w / 10 : 0;
			for (int j = 1; j <= NodesPerTentacle; j++) {
				float num2 = (float)j / 10.f;
				float num3 = sceneTime * t[i].waveOffset * powf(1.1f, (float)j) * 2.f;
				float num4 = t[i].waveOffset * 3.f + (float)j * 0.05f;
				float num5 = 2.f + 4.f * num2;
				float s5 = sinf(num3 + num4) * num5;
				float v6x = v3x + outX * num + vx * s5, v6y = v3y + outY * num + vy * s5;
				float v7x = v2x * (1.f - num2), v7y = v2y * (1.f - num2);
				quad(n, v6x - v7x, v6y - v7y, v3x - v4x, v3y - v4y, v3x + v4x, v3y + v4y, v6x + v7x, v6y + v7y, arm, sliceW * (10 - (j - 1) - 1), sliceW);
				v3x = v6x; v3y = v6y; v4x = v7x; v4y = v7y;
			}
		}
		vertexCount = n;
	}
	void render(float cx, float cy) {
		if (vertexCount <= 0) return;
		int arm = findSub("scenery/tentacles/arms00"); if (arm < 0) return;
		std::vector<PVtx> out(verts.begin(), verts.begin() + vertexCount);
		for (PVtx &p : out) { p.x -= cx; p.y -= cy; }
		plat_tris(subs[arm].page, out.data(), (int)out.size());
	}
};
extern std::vector<std::unique_ptr<ReflTent>> tentacleSets;
ReflTent *tentacleCreate(float fear, int slideUntil, int layer, const std::vector<std::pair<float, float>> &nodes);
void tentacleRoomLoad();
