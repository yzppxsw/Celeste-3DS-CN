// debris.cpp - Debris (Celeste/Debris.cs): the tile fragments of broken DashBlocks / the Reflection plateau. A pooled Actor (hitbox 4x4) at depth 2000.
// Display only: the randomness comes from the private decoRnd stream (the original draws from Calc.Random).
#include "game_internal.h"

std::vector<DebrisPiece> debrisList;
static bool debrisSolid(int x, int y) { return solidAny(x - 2, y - 2, x + 2, y + 2); } // Hitbox(4, 4, -2, -2)
static void debrisImpactSfx(const DebrisPiece &d, float spd) {
	if (!d.playSound) return;
	const char *path = "event:/game/general/debris_dirt"; char t = d.tileset;
	if (t == '4' || t == '5' || t == '6' || t == '7' || t == 'a' || t == 'c' || t == 'd' || t == 'e' || t == 'f' || t == 'g') path = "event:/game/general/debris_stone";
	else if (t == '9') path = "event:/game/general/debris_wood";
	Audio::Play(path, d.x, d.y, "debris_velocity", styClampedMap(spd, 0.f, 150.f));
}
DebrisPiece &debrisInit(float x, float y, char tileset, bool playSound) { // Init
	debrisList.emplace_back(); DebrisPiece &d = debrisList.back();
	d.x = x; d.y = y; d.tileset = tileset; d.playSound = playSound;
	d.lifeTimer = decoRandRange(0.6f, 2.6f); d.alpha = 1.f;
	d.rotateSign = decoRandI(2) ? 1 : -1;
	char n[24]; snprintf(n, sizeof n, "debris/%c", tileset); d.sub = findSub(n); if (d.sub < 0) d.sub = findSub("debris/1");
	d.rot = decoRandF() * ((float)M_PI * 2.f); d.scaleX = decoRandRange(0.5f, 1.f); d.scaleY = decoRandRange(0.5f, 1.f);
	d.flipX = decoRandF() < 0.5f; d.flipY = decoRandF() < 0.5f;
	d.dreaming = sessDreaming; d.dreamSine = decoRandF() * ((float)M_PI * 2.f) * 2.f;
	return d;
}
void debrisBlastFrom(DebrisPiece &d, float fx, float fy) { // BlastFrom
	float length = (float)(30 + decoRandI(10)), dx = d.x - fx, dy = d.y - fy, l = sqrtf(dx * dx + dy * dy);
	if (l > 0.f) { dx = dx / l * length; dy = dy / l * length; } else { dx = dy = 0.f; }
	float ang = atan2f(dy, dx) + decoRandRange(-(float)M_PI / 12.f, (float)M_PI / 12.f); // speed.Rotate(Range(-PI/12, PI/12)): Calc.Rotate returns the rotated vector (assigned here)
	d.sx = cosf(ang) * length; d.sy = sinf(ang) * length;
}
void debrisBreakTiles(float px, float py, float w, float h, char tileType, bool playSound, float fromX, float fromY) { // DashBlock.Break: a Debris per 8x8 cell
	for (int i = 0; (float)i < w / 8.f; i++) for (int j = 0; (float)j < h / 8.f; j++) { DebrisPiece &d = debrisInit(px + (float)(4 + i * 8), py + (float)(4 + j * 8), tileType, playSound); debrisBlastFrom(d, fromX, fromY); }
}
void debrisUpdate() {
	for (size_t i = 0; i < debrisList.size();) {
		DebrisPiece &d = debrisList[i];
		d.rot += fabsf(d.sx) * (float)d.rotateSign * DT;
		if (d.fadeLerp < 1.f) d.fadeLerp = approach(d.fadeLerp, 1.f, 2.f * DT);
		// MoveH / MoveV with the Actor movement counter
		d.remX += d.sx * DT; int mx = (int)roundEven(d.remX); d.remX -= (float)mx;
		for (int s = sgn((float)mx), k = abs(mx); k > 0; k--) { if (debrisSolid((int)floorf(d.x) + s, (int)floorf(d.y))) { d.sx *= -0.8f; d.remX = 0.f; break; } d.x += (float)s; }
		d.remY += d.sy * DT; int my = (int)roundEven(d.remY); d.remY -= (float)my;
		for (int s = sgn((float)my), k = abs(my); k > 0; k--) {
			if (debrisSolid((int)floorf(d.x), (int)floorf(d.y) + s)) {
				if (d.sy > 0.f) d.hasHitGround = true;
				d.sy *= -0.6f; if (d.sy < 0.f && d.sy > -50.f) d.sy = 0.f;
				if (d.sy != 0.f || !d.hasHitGround) debrisImpactSfx(d, fabsf(d.sy));
				d.remY = 0.f; break;
			}
			d.y += (float)s;
		}
		d.dreamSine = fmodf(d.dreamSine + (float)M_PI * 2.f * 0.6f * DT + (float)M_PI * 8.f, (float)M_PI * 8.f);
		if (d.dreaming) { d.sx = approach(d.sx, 0.f, 50.f * DT); d.sy = approach(d.sy, 6.f * sinf(d.dreamSine), 100.f * DT); }
		else {
			bool onGround = debrisSolid((int)floorf(d.x), (int)floorf(d.y) + 1);
			d.sx = approach(d.sx, 0.f, (onGround ? 50.f : 20.f) * DT);
			if (!onGround) d.sy = approach(d.sy, 100.f, 400.f * DT);
		}
		if (d.lifeTimer > 0.f) d.lifeTimer -= DT;
		else if (d.alpha > 0.f) { d.alpha -= 4.f * DT; if (d.alpha <= 0.f) d.dead = true; }
		if (d.dead) { debrisList.erase(debrisList.begin() + (long)i); continue; }
		i++;
	}
}
void debrisRender(float cx, float cy) { // depth 2000 (behind the tiles' entities, in front of the background)
	if (debrisList.empty()) return;
	plat_tint_mode(true);
	for (const DebrisPiece &d : debrisList) {
		if (d.sub < 0) continue;
		const Sub &u = subs[d.sub];
		float m = 1.f + (0.5019608f - 1.f) * d.fadeLerp; // Color.Lerp(White, Gray, fadeLerp) * alpha
		uint32_t g = (uint32_t)(m * 255.f), tint = (g << 24) | (g << 16) | (g << 8) | (uint32_t)(d.alpha * 255.f);
		drawSubRot(d.sub, floorf(d.x - cx), floorf(d.y - cy), u.w * 0.5f, u.h * 0.5f, d.flipX ? -d.scaleX : d.scaleX, d.flipY ? -d.scaleY : d.scaleY, d.rot, tint);
	}
	plat_tint_mode(false);
}
