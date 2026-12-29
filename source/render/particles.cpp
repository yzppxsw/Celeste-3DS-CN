// particles.cpp - Monocle's ParticleSystem / Particle / ParticleType (decompiled 1.4.0.0) and the three Level systems.
//   Level.ParticlesBG  (ParticleSystem(8000, 400))    drawn behind the entities, above the background tiles
//   Level.Particles    (ParticleSystem(-8000, 400))   drawn above the player
//   Level.ParticlesFG  (ParticleSystem(-50000, 800))  drawn above the foreground tiles
// Fixed pools (the original's maxParticles), no allocation per frame, nextSlot ring exactly as ParticleSystem.Add / Emit. The particle RNG is display-only and separate from the
// simulation (Calc.Random is time-seeded in the original and never read by the movie-exact simulation): a fixed-seed xorshift.
// Rendering: Particle.Render draws Source (default Draw.Particle: a 1x1 white texel) at (int)Position, origin = Source.Center, scale Size, rotation, colour (premultiplied XNA colour ->
// straight tint + alpha). Flat-colour particles are drawn first (plat_tint_mode false), textured ones second (multiply mode): two mode switches per frame.
// The ParticleType table is generated from Celeste/ParticleTypes.cs (tools/gen_particles.py -> particletypes.cpp).
#include "game_internal.h"

 // Color * float scales every channel (premultiplied)
 // Calc.HexToColor
 // Color.Lerp
const PColor pcC_White(1.f, 1.f, 1.f, 1.f), pcC_LightGray(211 / 255.f, 211 / 255.f, 211 / 255.f, 1.f), pcC_Black(0.f, 0.f, 0.f, 1.f), pcC_Aqua(0.f, 1.f, 1.f, 1.f), pcC_Red(1.f, 0.f, 0.f, 1.f), pcC_Transparent(0.f, 0.f, 0.f, 0.f);
const PColor pcExt_Player_TwoDashesHairColor = pcHex(0xff6def), pcExt_Player_FlyPowerHairColor = pcHex(0xF2EB6D); // Player.TwoDashesHairColor / FlyPowerHairColor
const PColor pcExt_Water_SurfaceColor = PColor(135 / 255.f, 206 / 255.f, 250 / 255.f, 1.f) * 0.8f; // Color.LightSkyBlue * 0.8
const PColor pcHot[3] = {pcHex(0xff8933), pcHex(0xf25e29), pcHex(0xd01c01)}, pcCold[3] = {pcHex(0x33ffe7), pcHex(0x4ca2eb), pcHex(0x0151d0)}; // RisingLava.Hot / Cold
PChooser pcChooser(std::initializer_list<int> l) { PChooser c; for (int s : l) if (c.n < 8) c.subs[c.n++] = s; return c; } // Chooser<MTexture> (uniform weights)
int pcTex(const char *name) { return findSub(name); }
Particle psBg[400], psMid[400], psFg[800];
// One bit per ring slot. Iterate in slot order to preserve alpha blending.
static uint32_t psLive[3][25] = {};
static int psNext[3] = {0, 0, 0};
static Particle *psPool(int sys) { return sys == PS_BG ? psBg : sys == PS_MID ? psMid : psFg; }
static int psSize(int sys) { return sys == PS_FG ? 800 : 400; }
uint32_t prState = 0x9E3779B9u; // display-only RNG
            // NextFloat()
                                      // NextFloat(max)
                   // Random.Range(float, float)
static float pcApproach(float v, float t, float m) { return v > t ? fmaxf(v - m, t) : fminf(v + m, t); }

static void psMake(Particle &p, const PType &t, float px, float py, float dir, PColor col) { // ParticleType.Create(ref particle, null, position, direction, color)
	p.type = &t; p.active = true; p.x = px; p.y = py;
	p.tex = t.chooser.n > 0 ? t.chooser.subs[prNext() % (unsigned)t.chooser.n] : t.tex;
	p.startSize = p.size = t.sizeRange != 0.f ? t.size - t.sizeRange * 0.5f + prFloat(t.sizeRange) : t.size;
	p.startColor = p.color = t.colorMode == PCM_Choose ? (prChoose2() ? col : t.color2) : col;
	float num = dir - t.directionRange / 2.f + prFloat() * t.directionRange;
	float sp = prRange(t.speedMin, t.speedMax);
	p.sx = cosf(num) * sp; p.sy = sinf(num) * sp;
	p.startLife = p.life = prRange(t.lifeMin, t.lifeMax);
	p.rot = t.rotationMode == PRM_Random ? prFloat() * (PC_PI * 2.f) : t.rotationMode == PRM_SameAsDirection ? num : 0.f;
	p.spin = prRange(t.spinMin, t.spinMax);
	if (t.spinFlippedChance) p.spin *= prChoose2() ? 1.f : -1.f;
}
static Particle &psAllocate(int sys) {
	int i = psNext[sys];
	psNext[sys] = (i + 1) % psSize(sys);
	psLive[sys][i >> 5] |= 1u << (i & 31);
	return psPool(sys)[i];
}
static void psCreate(int sys, const PType &t, float px, float py, float dir, PColor col) { // ParticleSystem.Emit: the particle is created in the next slot of the ring
	Particle &p = psAllocate(sys);
	psMake(p, t, px, py, dir, col);
}
void pEmit(int sys, const PType &t, float x, float y) { psCreate(sys, t, x, y, t.direction, t.color); }                                   // Emit(type, position)
void pEmitDir(int sys, const PType &t, float x, float y, float dir) { psCreate(sys, t, x, y, dir, t.color); }                              // Emit(type, position, direction)
void pEmitCol(int sys, const PType &t, float x, float y, PColor c) { psCreate(sys, t, x, y, t.direction, c); }                             // Emit(type, position, color)
void pEmitColDir(int sys, const PType &t, float x, float y, PColor c, float dir) { psCreate(sys, t, x, y, dir, c); }                       // Emit(type, position, color, direction)
void pEmitN(int sys, const PType &t, int n, float x, float y, float rx, float ry) { for (int i = 0; i < n; i++) pEmit(sys, t, prRange(x - rx, x + rx), prRange(y - ry, y + ry)); } // Emit(type, amount, position, range): per-axis Calc.Random.Range(Vector2, Vector2)
void pEmitNDir(int sys, const PType &t, int n, float x, float y, float rx, float ry, float dir) { for (int i = 0; i < n; i++) pEmitDir(sys, t, prRange(x - rx, x + rx), prRange(y - ry, y + ry), dir); }
static void pEmitNCol(int sys, const PType &t, int n, float x, float y, float rx, float ry, PColor c) { for (int i = 0; i < n; i++) pEmitCol(sys, t, prRange(x - rx, x + rx), prRange(y - ry, y + ry), c); }
void pEmitNColDir(int sys, const PType &t, int n, float x, float y, float rx, float ry, PColor c, float dir) { for (int i = 0; i < n; i++) pEmitColDir(sys, t, prRange(x - rx, x + rx), prRange(y - ry, y + ry), c, dir); }
static void psClear(int sys) { for (auto &bits : psLive[sys]) bits = 0; Particle *p = psPool(sys); for (int i = 0; i < psSize(sys); i++) p[i].active = false; }                                // ParticleSystem.Clear
void psClearRect(int sys, float l, float t, float r, float b, bool inside) { // ClearRect: clears the particles that are (not) strictly inside the rectangle
	Particle *p = psPool(sys);
	for (int i = 0; i < psSize(sys); i++) { bool in = p[i].x > l && p[i].y > t && p[i].x < r && p[i].y < b; if (in == inside) { p[i].active = false; psLive[sys][i >> 5] &= ~(1u << (i & 31)); } }
}
void particlesClearAll() { for (int s = 0; s < 3; s++) psClear(s); }
static void particleUpdate(Particle &p, float dt) { // Particle.Update(delta)
	const PType &t = *p.type;
	float num2 = p.life / p.startLife;
	p.life -= dt;
	if (p.life <= 0.f) { p.active = false; return; }
	if (t.rotationMode == PRM_SameAsDirection) { if (p.sx != 0.f || p.sy != 0.f) p.rot = atan2f(p.sy, p.sx); }
	else p.rot += p.spin * dt;
	float num3 = t.fadeMode == PFM_Linear ? num2 : t.fadeMode == PFM_Late ? fminf(1.f, num2 / 0.25f) : t.fadeMode != PFM_InAndOut ? 1.f : (num2 > 0.75f ? 1.f - (num2 - 0.75f) / 0.25f : (!(num2 < 0.25f) ? 1.f : num2 / 0.25f));
	if (num3 == 0.f) p.color = pcC_Transparent;
	else {
		if (t.colorMode == PCM_Static) p.color = p.startColor;
		else if (t.colorMode == PCM_Fade) p.color = pcLerp(t.color2, p.startColor, num2);
		else if (t.colorMode == PCM_Blink) p.color = fmodf(p.life, 0.1f * 2.f) > 0.1f ? p.startColor : t.color2; // Calc.BetweenInterval(Life, 0.1)
		else p.color = p.startColor;
		if (num3 < 1.f) p.color = p.color * num3;
	}
	p.x += p.sx * dt; p.y += p.sy * dt;
	p.sx += t.accel.x * dt; p.sy += t.accel.y * dt;
	if (t.friction != 0.f) { float len = sqrtf(p.sx * p.sx + p.sy * p.sy), m = t.friction * dt; if (len <= m) { p.sx = p.sy = 0.f; } else if (len > 0.f) { p.sx -= p.sx / len * m; p.sy -= p.sy / len * m; } } // Calc.Approach(Speed, Zero, Friction * dt)
	if (t.speedMultiplier != 1.f) { if (t.powDt != dt || t.powMul != t.speedMultiplier) { t.powK = (float)pow((double)t.speedMultiplier, (double)dt); t.powDt = dt; t.powMul = t.speedMultiplier; } float k = t.powK; p.sx *= k; p.sy *= k; } // same value as recomputing pow per particle
	if (t.scaleOut) p.size = p.startSize * easeCubeOut(num2);
}
static bool particleSimulateFor(Particle &p, float duration) { // Particle.SimulateFor
	if (duration > p.life) { p.life = 0.f; p.active = false; return false; }
	float num = timeRate * (16 / 1000.f); // Engine.TimeRate * TargetElapsedTime.Milliseconds (166667 ticks: 16) / 1000
	if (num > 0.f) for (float num2 = 0.f; num2 < duration; num2 += num) particleUpdate(p, num);
	return true;
}
void pEmitterSimulate(int sys, const PType &t, float x, float y, float rx, float ry, float dir, int amount, float interval, float duration) { // ParticleEmitter.Simulate (Direction set)
	float num = duration / interval;
	for (int i = 0; (float)i < num; i++) {
		for (int j = 0; j < amount; j++) {
			float px = prRange(x - rx, x + rx), py = prRange(y - ry, y + ry); // Entity.Position + Position + Calc.Random.Range(-Range, Range)
			Particle p; psMake(p, t, px, py, dir, t.color);
			float duration2 = duration - interval * (float)i;
			if (particleSimulateFor(p, duration2)) { psAllocate(sys) = p; } // ParticleSystem.Add
		}
	}
}
void particlesUpdate() { // ParticleSystem.Update of the three systems (they are entities: they run on the level's update frames, not during the freeze)
	for (int s = 0; s < 3; ++s) {
		Particle *pool = psPool(s);
		for (int base = 0; base < psSize(s); base += 32) {
			auto &live = psLive[s][base >> 5];
			for (uint32_t bits = live; bits; bits &= bits - 1) {
				int bit = __builtin_ctz(bits);
				Particle &p = pool[base + bit];
				if (p.active) particleUpdate(p, p.type->useActualDeltaTime ? RAW_DT : DT);
				if (!p.active) live &= ~(1u << bit);
			}
		}
	}
}
static int psWhiteSub = -2;
void particlesRender(int sys, float cx, float cy) { // Particle.Render for every active particle
	if (psWhiteSub == -2) psWhiteSub = findSub("jn/px");
	Particle *ps = psPool(sys); int n = psSize(sys);
#ifndef __3DS__
	static const bool psOff = getenv("PS_OFF") != nullptr; if (psOff) return; // host-only: measure the draws the particles add
#endif
	for (int pass = 0; pass < 2; pass++) {
		bool textured = pass == 1;
		for (int base = 0; base < n; base += 32)
		for (uint32_t bits = psLive[sys][base >> 5]; bits; bits &= bits - 1) {
			const Particle &p = ps[base + __builtin_ctz(bits)];
			if (!p.active || (p.tex >= 0) != textured || p.color.a <= 0.f) continue;
			float x = (float)(int)p.x - cx, y = (float)(int)p.y - cy;
			if (x < -16.f || y < -16.f || x > VIEW_W + 16.f || y > VIEW_H + 16.f) continue;
			float a = p.color.a;
			uint32_t tint = ((uint32_t)(fminf(fmaxf(p.color.r / a, 0.f), 1.f) * 255.f + 0.5f) << 24) | ((uint32_t)(fminf(fmaxf(p.color.g / a, 0.f), 1.f) * 255.f + 0.5f) << 16) | ((uint32_t)(fminf(fmaxf(p.color.b / a, 0.f), 1.f) * 255.f + 0.5f) << 8) | (uint32_t)(fminf(a, 1.f) * 255.f + 0.5f);
			if (textured) { drawSubRot(p.tex, x, y, subs[p.tex].w * 0.5f, subs[p.tex].h * 0.5f, p.size, p.size, p.rot, tint); continue; } // Source.Center origin, Size scale
			if (psWhiteSub < 0) continue;
			if (p.rot == 0.f) { // an unrotated square covers the pixels whose centres fall inside [x - size / 2, x + size / 2)
				float l = ceilf(x - p.size * 0.5f - 0.5f), r = ceilf(x + p.size * 0.5f - 0.5f), t = ceilf(y - p.size * 0.5f - 0.5f), b = ceilf(y + p.size * 0.5f - 0.5f);
				if (r > l && b > t) rect(l, t, r - l, b - t, tint);
			} else drawSubRot(psWhiteSub, x, y, subs[psWhiteSub].w * 0.5f, subs[psWhiteSub].h * 0.5f, p.size / (float)subs[psWhiteSub].w, p.size / (float)subs[psWhiteSub].h, p.rot, tint);
		}
	}
}
 // deco.cpp
const PType &dustFromSurface(int index) { return index == 40 ? PT_SparkyDust : PT_Dust; } // Player.DustParticleFromSurfaceIndex
void dustBurst(float px, float py, float dir, int count, const PType *t) { // Dust.Burst: Level.Particles.Emit(type, position + Random.Range(-val, val), direction)
	if (!t) t = &PT_Dust;
	float vx = fabsf(cosf(dir - PC_PI / 2.f) * 4.f), vy = fabsf(sinf(dir - PC_PI / 2.f) * 4.f);
	for (int i = 0; i < count; i++) pEmitDir(PS_MID, *t, px + prRange(-vx, vx), py + prRange(-vy, vy), dir);
}
void dustBurstFG(float px, float py, float dir, int count, float range, const PType *t) { // Dust.BurstFG: Level.ParticlesFG
	if (!t) t = &PT_Dust;
	float vx = fabsf(cosf(dir - PC_PI / 2.f) * range), vy = fabsf(sinf(dir - PC_PI / 2.f) * range);
	for (int i = 0; i < count; i++) pEmitDir(PS_FG, *t, px + prRange(-vx, vx), py + prRange(-vy, vy), dir);
}
