// decalfx.cpp - the behaviours of Decal.cs (decompile) beyond a static image: the frame animation (Update: frame += AnimationSpeed 12 * dt, frame %= textures.Count), Banner
// (MakeBanner: the texture cut into SliceSize rows, each shifted by sin(sineTimer * WaveSpeed + i * SliceSinIncrement) * ease * Amplitude + ease * Offset; flowers only move with the
// wind: WindMultiplier approaches min(3, |Wind.X| * 0.004)), MakeParallax (summit clouds: Position += (Position - (Camera + (160, 90))) * amount, scale * 1.15) and
// CoreSwapImage (9-core ball_a / rock_e: hot or cold art by Level.CoreMode). tools/convert.py (decal_fx) writes <map>.dcl for exactly those decals.
// MakeMirror / MirrorSurface (5-temple bg_mirror*, 6-reflection crystal_reflection): kind 6, mirror.cpp. CreateSmoke (house, vent): kind 8. BloomPoint (5-temple-dark/mosaic_b): kind 9.
// Farewell: creature_* floaty + parallax (kind 10, the Depth 10001 is not modelled: drawn in the decal's list), coral_* MakeScaredAnimation (kind 11).
// Not ported: the Solid decals (already entities), Decal depth changes (clouds -13001 draw in their list pass here). Deviation: the banner's start phase
// (Calc.Random.NextFloat) is a position hash, Calc.Random is time-seeded in the game.
#include "game_internal.h"

std::vector<DecalFx> decalFxs;

void decalFxLoad(const char *name) { // <map>.dcl; a missing file just means no behaviours
	decalFxs.clear();
	char fn[64]; snprintf(fn, sizeof fn, "%s.dcl", name); size_t n; uint8_t *d = plat_load(fn, &n);
	if (!d) return;
	if (n < 8 || memcmp(d, "CDL1", 4)) { free(d); return; }
	Reader r(d, n); r.p = 4;
	uint32_t cnt = r.get<uint32_t>();
	for (uint32_t i = 0; i < cnt; i++) {
		int room = r.get<uint16_t>(), layer = r.get<uint8_t>(), idx = r.get<uint16_t>();
		DecalFx f; f.kind = r.get<uint8_t>(); for (float &v : f.p) v = r.get<float>();
		int nf = r.get<uint8_t>(); for (int k = 0; k < nf; k++) f.frames.push_back(r.get<uint16_t>());
		if (room < 0 || room >= (int)map.rooms.size()) continue;
		std::vector<Decal> &ds = layer == 0 ? map.rooms[(size_t)room].bgDecals : map.rooms[(size_t)room].fgDecals;
		if (idx < 0 || idx >= (int)ds.size()) continue;
		Decal &dc = ds[(size_t)idx];
		f.offset = f.p[5];
		uint32_t h = ((uint32_t)(int)dc.x * 73856093u) ^ ((uint32_t)(int)dc.y * 19349663u); f.sineTimer = (float)(h % 1000u) / 1000.f; // Banner.sineTimer = Calc.Random.NextFloat()
		if (f.kind == 10) { f.p[1] = 0.1f + (float)((h >> 10) % 1000u) / 1000.f * 0.3f; f.sineTimer = (float)((h >> 20) % 1000u) / 1000.f * 6.2831855f; } // SineWave(Range(0.1, 0.4), NextFloat() * 2 PI): frequency, counter
		if (f.kind == 4 && f.p[0] != 0.f && !f.frames.empty()) f.frame = (float)(h % 1000u) / 1000.f * (float)f.frames.size(); // glitch decals: frame = Random.NextFloat(textures.Count)
		dc.fx = (int)decalFxs.size(); decalFxs.push_back(f);
	}
	free(d);
}
// Decal.CreateSmoke ("0-prologue/house", "3-resort/vent"; kind 8, p = offset x / y, in BG): a ParticleEmitter(ParticlesBG or FG, ParticleTypes.Chimney, offset, Range (4, 1),
// direction -PI/2, amount 1, interval 0.2) on the decal, which runs SimulateCycle when the decal is added. Decals are entities of the loaded level: the current room's.
static const float SMOKE_DIR = -(float)M_PI / 2.f;
void decalSmokeRoomLoaded() { // the room's decals are added: SimulateCycle = Simulate(Type.LifeMax); the emitter's timer starts at 0
	if (decalFxs.empty() || curRoom < 0) return;
	Room &rm = map.rooms[(size_t)curRoom];
	for (int layer = 0; layer < 2; layer++) for (Decal &dc : layer == 0 ? rm.bgDecals : rm.fgDecals) {
		if (dc.fx < 0) continue;
		DecalFx &f = decalFxs[(size_t)dc.fx];
		if (f.kind != 8) continue;
		f.smokeTimer = 0.f;
		pEmitterSimulate(f.p[2] != 0.f ? PS_BG : PS_FG, PT_Chimney, dc.x + f.p[0], dc.y + f.p[1], 4.f, 1.f, SMOKE_DIR, 1, 0.2f, PT_Chimney.lifeMax);
	}
}
static void decalSmokeUpdate() { // ParticleEmitter.Update of the current room's smoke decals
	Room &rm = map.rooms[(size_t)curRoom];
	for (int layer = 0; layer < 2; layer++) for (Decal &dc : layer == 0 ? rm.bgDecals : rm.fgDecals) {
		if (dc.fx < 0) continue;
		DecalFx &f = decalFxs[(size_t)dc.fx];
		if (f.kind != 8) continue;
		f.smokeTimer -= DT;
		if (f.smokeTimer <= 0.f) { f.smokeTimer = 0.2f; pEmitNDir(f.p[2] != 0.f ? PS_BG : PS_FG, PT_Chimney, 1, dc.x + f.p[0], dc.y + f.p[1], 4.f, 1.f, SMOKE_DIR); } // Emit()
	}
}
void decalFxUpdate(float cx, float cy) { // Decal.Update + Banner.Update of the decals of the rooms in view
	if (decalFxs.empty()) return;
	if (curRoom >= 0) decalSmokeUpdate();
	for (Room &rm : map.rooms) {
		if (!(rm.right() > cx && rm.left() < cx + VIEW_W && rm.bottom() > cy && rm.top() < cy + VIEW_H)) continue;
		for (int layer = 0; layer < 2; layer++) for (Decal &dc : layer == 0 ? rm.bgDecals : rm.fgDecals) {
			if (dc.fx < 0) continue;
			DecalFx &f = decalFxs[(size_t)dc.fx];
			if (f.kind == 10) f.sineTimer += 6.2831855f * f.p[1] * DT; // MakeFloaty: SineWave.Update
			if (f.kind == 11 && &rm == &map.rooms[(size_t)curRoom]) { // MakeScaredAnimation: Decal.Update, then the Sprite (0.1 s frames)
				float dx = (float)player.x - dc.x, dy = (float)player.y - dc.y, dist = sqrtf(dx * dx + dy * dy);
				if (!player.dead && f.scared == 2 && dist < 32.f) { f.scared = 3; f.scaredFrame = 0; f.scaredT = 0.f; } // Play("hide")
				if (!player.dead && f.scared == 0 && dist > 48.f) { f.scared = 1; f.scaredFrame = 0; f.scaredT = 0.f; } // Play("return")
				static const int LEN[4] = {1, 1, 6, 5};
				f.scaredT += DT;
				while (f.scaredT >= 0.1f) {
					f.scaredT -= 0.1f;
					if (++f.scaredFrame < LEN[f.scared]) continue;
					if (f.scared == 1) f.scared = 2; else if (f.scared == 3) f.scared = 0; // "return" -> idle, "hide" -> hidden; hidden / idle loop
					f.scaredFrame = 0;
				}
			}
			if (f.kind == 4 || f.kind == 1 || f.kind == 8) { // animated && textures.Count > 1
				if (f.frames.size() > 1) { f.frame += 12.f * DT; f.frame = fmodf(f.frame, (float)f.frames.size()); }
			}
			if (f.kind == 7) { // AnimationSpeed 6; the FinalFlagTrigger wiggle
				if (f.frames.size() > 1) { f.frame += f.p[0] * DT; f.frame = fmodf(f.frame, (float)f.frames.size()); }
				f.wig.update();
			}
			if (f.kind == 1) { // Banner.Update
				if (f.p[6] != 0.f) { // OnlyIfWindy
					float target = fminf(3.f, fabsf(windX) * 0.004f);
					f.windMult = approach(f.windMult, target, DT * 4.f);
					if (windX != 0.f) f.offset = (windX > 0.f ? 1.f : -1.f) * fabsf(f.offset);
				}
				f.sineTimer += DT * f.windMult;
			}
		}
	}
}
// draws the rows (0, qy, w, qh) of the sub's virtual frame with the frame's point (ox, oy) at (x, y), scaled about it
static void decalStrip(int s, int qy, int qh, float x, float y, float ox, float oy, float scx, float scy) {
	const Sub &u = subs[(size_t)s];
	int l = std::max(0, u.tx), t = std::max(qy, u.ty), r = std::min(u.w, u.tx + u.tw), b = std::min(std::min(qy + qh, u.h), u.ty + u.th);
	if (r <= l || b <= t) return;
	drawCalls++;
	plat_draw(u.page, u.x + l - u.tx, u.y + t - u.ty, r - l, b - t, x, y, ox - (float)l, oy - (float)(t - qy), scx, scy, 0);
}
bool decalFxDraw(const Decal &d, float cx, float cy) { // false: not a behaviour decal, draw as a static image
	if (d.fx < 0) return false;
	const DecalFx &f = decalFxs[(size_t)d.fx];
	if (f.frames.empty()) return false;
	float px = d.x, py = d.y, scx = d.sx, scy = d.sy;
	int fr = f.frames[(size_t)(int)f.frame % f.frames.size()];
	switch (f.kind) {
	case 2: { // MakeParallax(0.1), scale *= 1.15
		float vx = cx + 160.f, vy = cy + 90.f; px += (px - vx) * f.p[0]; py += (py - vy) * f.p[0]; scx *= f.p[1]; scy *= f.p[1]; break; }
	case 3: fr = f.frames[coreMode == 2 ? 1 : 0]; break;           // CoreSwapImage: Cold -> the ice art
	case 5: scx = scy = 1.f; fr = f.frames[0]; break;               // heart_bevel: scale = (1, 1)
	case 9: bloomAdd(px + f.p[0], py + f.p[1], f.p[2], f.p[3]); break; // BloomPoint(offset, alpha, radius): 5-temple-dark/mosaic_b
	case 10: { float vx = cx + 160.f, vy = cy + 90.f; px += (px - vx) * f.p[0]; py += (py - vy) * f.p[0]; py += sinf(f.sineTimer) * 4.f; break; } // MakeParallax(-0.1) + wave.Value * 4
	case 11: { static const int FIRST[4] = {0, 1, 2, 8}; fr = f.frames[(size_t)(FIRST[f.scared] + f.scaredFrame)]; break; } // hidden 0, return 1, idle 2-7, hide 8-12
	case 7: { // FinalFlagDecalImage.Render: DrawJustified(Position + (0, h / 2), (0.5, 1), White, scale, Rotation)
		const Sub &u = subs[(size_t)fr]; float x = px - cx, y = py + (float)(u.h / 2) - cy;
		if (x + u.w < 0 || y + u.h < 0 || x - u.w > VIEW_W || y - u.h > VIEW_H * 2) return true;
		drawSubRot(fr, floorf(x), floorf(y), u.w * 0.5f, (float)u.h, scx, scy, f.rot); return true; }
	case 6: { // Decal.MakeMirror: the decal itself is a plain image (shards: scale.Y = 1); the masks are drawn by mirror.cpp
		const Sub &u = subs[(size_t)d.sub]; float x = d.x - cx, y = d.y - cy;
		if (x + u.w < 0 || y + u.h < 0 || x - u.w > VIEW_W || y - u.h > VIEW_H) return true;
		drawSub(d.sub, floorf(x), floorf(y), u.w / 2.0f, u.h / 2.0f, d.sx, f.p[1] != 0.f ? 1.f : d.sy); return true; }
	case 1: { // Banner
		const Sub &u = subs[(size_t)fr]; int slice = (int)f.p[2]; if (slice < 1) slice = 1;
		int nseg = (u.h + slice - 1) / slice;
		float bx = floorf(px - cx), by = floorf(py - cy);
		if (bx + u.w < 0 || by + u.h < 0 || bx - u.w > VIEW_W || by - u.h > VIEW_H) return true;
		for (int i = 0; i < nseg; i++) {
			float num = (f.p[4] != 0.f ? (float)i / (float)nseg : 1.f - (float)i / (float)nseg) * f.windMult;
			float num2 = (float)(sin((double)(f.sineTimer * f.p[0] + (float)i * f.p[3])) * (double)num * (double)f.p[1] + (double)(num * f.offset));
			decalStrip(fr, i * slice, slice, bx + num2, by, u.w * 0.5f, u.h * 0.5f - (float)(i * slice) , scx, scy);
		}
		return true; }
	}
	const Sub &s = subs[(size_t)fr];
	float x = px - cx, y = py - cy;
	if (x + s.w < 0 || y + s.h < 0 || x - s.w > VIEW_W || y - s.h > VIEW_H) return true;
	drawSub(fr, floorf(x), floorf(y), s.w / 2.0f, s.h / 2.0f, scx, scy);
	return true;
}

// Decal.FinalFlagTrigger (EventTrigger "ch9_ding_ding_ding"): Wiggler(1, 4) -> Rotation = PI / 15 * v, and a ConfettiRenderer at (Snap(X, 8) - 8, Y + 6)
// SummitCheckpoint.ConfettiRenderer (Depth -10010): 30 particles, Speed 140-220 up, Approach / sine flutter, drawn with a 1 px black shadow at alpha * 0.5.
static inline int prRangeI(int a, int b) { return (int)floorf(prRange((float)a, (float)b)); } // Calc.Random.Range(int, int)
std::vector<std::vector<ConfettiP>> confettiSets;
static void confettiAdd(float px, float py) {
	static const uint32_t cols[3] = {0xFE2074FFu, 0x205EFEFFu, 0xCEFE20FFu};
	std::vector<ConfettiP> v(30);
	for (ConfettiP &p : v) {
		p.x = px + (float)(prRangeI(-3, 3)); p.y = py + (float)(prRangeI(-3, 3)); p.color = cols[prRangeI(0, 3)];
		p.timer = prFloat(); p.duration = (float)prRangeI(2, 4); p.alpha = 1.f; p.percent = 0.f; p.approach = 0.f;
		float ang = -1.5707964f + (-0.5f + prFloat()); float sp = (float)prRangeI(140, 220); p.sx = cosf(ang) * sp; p.sy = sinf(ang) * sp;
	}
	confettiSets.push_back(std::move(v));
}
void confettiUpdate() {
	for (size_t k = 0; k < confettiSets.size();) {
		bool alive = false;
		for (ConfettiP &p : confettiSets[k]) {
			p.x += p.sx * DT; p.y += p.sy * DT; p.sx = approach(p.sx, 0.f, 80.f * DT); p.sy = approach(p.sy, 20.f, 500.f * DT);
			p.timer += DT; p.percent += DT / p.duration;
			p.alpha = 1.f - fmaxf(0.f, fminf((p.percent - 0.9f) / 0.1f, 1.f));
			if (p.sy > 0.f) p.approach = approach(p.approach, 5.f, DT * 16.f);
			if (p.percent < 1.f) alive = true;
		}
		if (!alive) confettiSets.erase(confettiSets.begin() + (long)k); else k++;
	}
}
void confettiRender(float cx, float cy) {
	static int sub = -2; if (sub == -2) sub = findSub("particles/confetti"); if (sub < 0) return;
	const Sub &u = subs[(size_t)sub];
	for (const auto &set : confettiSets) for (const ConfettiP &p : set) {
		float rot = 0.f, x = p.x, y = p.y;
		if (p.sy < 0.f) rot = atan2f(p.sy, p.sx); else { rot = sinf(p.timer * 4.f) * 1.f; x += cosf(1.5707964f + rot) * p.approach; y += sinf(1.5707964f + rot) * p.approach; }
		float a = fmaxf(0.f, p.alpha);
		plat_alpha = a * 0.5f; drawSubRot(sub, floorf(x - cx), floorf(y + 1.f - cy), u.w * 0.5f, u.h * 0.5f, 1.f, 1.f, rot, 0x000000FFu); // Color.Black * (Alpha * 0.5)
		plat_alpha = a; drawSubRot(sub, floorf(x - cx), floorf(y - cy), u.w * 0.5f, u.h * 0.5f, 1.f, 1.f, rot, p.color);
		plat_alpha = 1.f;
	}
}
void decalFinalFlagTrigger() { // Decal.FinalFlagTrigger on the finalflag decal(s) of the scene
	for (Room &rm : map.rooms) for (int layer = 0; layer < 2; layer++) for (Decal &dc : layer == 0 ? rm.bgDecals : rm.fgDecals) {
		if (dc.fx < 0) continue; DecalFx &f = decalFxs[(size_t)dc.fx]; if (f.kind != 7) continue;
		f.wig.init(1.f, 4.f); DecalFx *fp = &f; f.wig.onChange = [fp](float v) { fp->rot = 3.14159265f / 15.f * v; }; f.wig.start();
		confettiAdd(floorf(dc.x / 8.f + 0.5f) * 8.f - 8.f, dc.y + 6.f); // Calc.Snap(X, 8) - 8, Y + 6
		return; // the first finalflag decal
	}
}
