// mooncreature.cpp - Celeste/MoonCreature.cs ("moonCreature", d.flags = number of creatures) and Celeste/PowerSourceNumber.cs ("powerSourceNumber"), Farewell scenery entities.
// MoonCreature: a floating orb with a 10-node trail that wanders around its start, follows the player for 6-12 s after being bumped (Depth -13010: front pass).
// Added() spawns `number - 1` extra creatures at Position + Random(-4, 4); here moonRoomLoaded() does it after the room's entities exist.
// PowerSourceNumber: image scenery/powersource_numbers/1 (the decompile always loads "1"; only 1 and 1_glow exist in the atlas) at Depth -10010, its glow fades in once the
// "disable_lightning" flag is set and the collectables are not all gotten. d.flags = number; d.tiles = keys chars, 0, strawberries chars.
// Not ported: GotCollectables' strawberry list (the Farewell numbers list none), WaterInteraction.
#include "game_internal.h"

std::deque<MoonD> moond;
std::deque<PowerNumD> pnd;
void moonClear() { moond.clear(); pnd.clear(); }
static uint32_t moonRgba(PColor c) { return ((uint32_t)(c.r * 255.f + 0.5f) << 24) | ((uint32_t)(c.g * 255.f + 0.5f) << 16) | ((uint32_t)(c.b * 255.f + 0.5f) << 8) | 0xFFu; }
static void moonRandomTarget(MoonD &m) { // GetRandomTarget
	float ox = m.tx, oy = m.ty, dx, dy;
	do {
		float length = prFloat(32.f), ang = prFloat(PC_PI * 2.f);
		m.tx = m.startX + cosf(ang) * length; m.ty = m.startY + sinf(ang) * length;
		dx = ox - m.tx; dy = oy - m.ty;
	} while (sqrtf(dx * dx + dy * dy) < 8.f);
}
static void moonFollowOffset(MoonD &m) { m.followOffX = (float)((prChoose2() ? 1 : -1) * (int)prRange(8.f, 16.f)); m.followOffY = prRange(-20.f, 0.f); }
static void moonInit(MoonD &m, float x, float y, const Room &rm) { // MoonCreature(Vector2 position)
	m.startX = x; m.startY = y; m.targetTimer = 0.f; m.tx = m.ty = 0.f; moonRandomTarget(m); m.px = m.tx; m.py = m.ty;
	static const uint32_t centers[3] = {0xc34fc7, 0x4f95c7, 0x53c74f};
	PColor center = pcHex(centers[prNext() % 3u]);
	PColor v = pcLerp(center, pcHex(0xbde4ee), 0.5f), v2c = pcLerp(center, pcHex(0x2f2941), 0.5f);
	for (int i = 0; i < 10; i++) { m.trail[i] = v2(m.px, m.py); m.trailCol[i] = moonRgba(pcLerp(v, v2c, (float)i / 9.f)); }
	m.spr.create("moonCreatureTiny");
	m.bl = (float)rm.left(); m.br = (float)rm.right(); m.bt = (float)rm.top(); m.bb = (float)rm.bottom();
}
void moonLoad(Ent &e) {
	MoonD m; moonInit(m, (float)e.d.x, (float)e.d.y, map.rooms[curRoom]); m.spawn = (e.d.flags > 0 ? e.d.flags : 1) - 1;
	e.w = e.h = 0; e.aux = (int)moond.size(); moond.push_back(std::move(m));
}
void moonRoomLoaded() { // Added(): the extra creatures
	size_t n = ents.size();
	for (size_t k = 0; k < n; k++) {
		if (ents[k].type != E_MOONCREATURE || ents[k].removed) continue;
		int spawn = moond[(size_t)ents[k].aux].spawn; moond[(size_t)ents[k].aux].spawn = 0;
		for (int i = 0; i < spawn; i++) {
			Ent q = ents[k]; MoonD m; float sx = moond[(size_t)ents[k].aux].px + floorf(prRange(-4.f, 4.f)), sy = moond[(size_t)ents[k].aux].py + floorf(prRange(-4.f, 4.f));
			moonInit(m, sx, sy, map.rooms[curRoom]);
			q.aux = (int)moond.size(); moond.push_back(std::move(m)); ents.push_back(q);
		}
	}
}
void moonUpdate(int i) {
	MoonD &m = moond[(size_t)ents[(size_t)i].aux]; Player &p = player;
	m.spr.update(DT);
	if (!m.following) {
		m.targetTimer -= DT;
		if (m.targetTimer <= 0.f) { m.targetTimer = prRange(0.8f, 4.f); moonRandomTarget(m); }
	} else {
		m.followingTime -= DT; m.targetTimer -= DT;
		if (m.targetTimer <= 0.f) { m.targetTimer = prRange(0.8f, 2.f); moonFollowOffset(m); }
		V2 pc = playerCenter(); m.tx = pc.x + m.followOffX; m.ty = pc.y + m.followOffY;
		float dx = m.px - m.startX, dy = m.py - m.startY;
		if (sqrtf(dx * dx + dy * dy) > 200.f || m.followingTime <= 0.f) { m.following = false; m.targetTimer = 0.f; }
	}
	(void)p;
	V2 d = safeNorm(v2(m.tx - m.px, m.ty - m.py));
	m.speed = m.speed + d * ((m.following ? 120.f : 90.f) * DT);
	m.speed = safeNorm(m.speed) * fminf(v2len(m.speed), m.following ? 70.f : 40.f);
	m.bump = safeNorm(m.bump) * approach(v2len(m.bump), 0.f, DT * 80.f);
	m.px += (m.speed.x + m.bump.x) * DT; m.py += (m.speed.y + m.bump.y) * DT;
	V2 position = v2(m.px, m.py);
	for (int k = 0; k < 10; k++) {
		V2 v3 = safeNorm(m.trail[k] - position);
		if (v3.x == 0.f && v3.y == 0.f) v3 = v2(0.f, 1.f);
		v3.y += 0.05f;
		m.trail[k] = v2approach(m.trail[k], position + v3 * 2.f, 128.f * DT);
		position = m.trail[k];
	}
	m.px = fminf(fmaxf(m.px, m.bl + 4.f), m.br - 4.f); m.py = fminf(fmaxf(m.py, m.bt + 4.f), m.bb - 4.f);
}
void moonTransitionUpdate() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_MOONCREATURE && !ents[i].removed) moonUpdate((int)i); } // Tag = TransitionUpdate
void moonOnPlayer(int i, int hl, int ht, int hr, int hb) { // PlayerCollider(OnPlayer), Hitbox(20, 20, -10, -10)
	MoonD &m = moond[(size_t)ents[(size_t)i].aux]; Player &p = player;
	if (!ovf((float)hl, (float)ht, (float)hr, (float)hb, m.px - 10, m.py - 10, m.px + 10, m.py + 10)) return;
	V2 pc = playerHurtCenter();
	V2 val = safeNorm(v2(m.px - pc.x, m.py - pc.y), sqrtf(p.spdX * p.spdX + p.spdY * p.spdY) * 0.3f);
	if (v2lensq(val) > v2lensq(m.bump)) {
		m.bump = val;
		float dx = pc.x - m.startX, dy = pc.y - m.startY;
		if (sqrtf(dx * dx + dy * dy) < 200.f) { m.following = true; m.followingTime = prRange(6.f, 12.f); moonFollowOffset(m); }
	}
}
void moonDraw(const Ent &e, float cx, float cy, bool front) { // Depth -13010
	if (!front || e.removed) return;
	MoonD &m = moond[(size_t)e.aux];
	float fx = floorf(m.px), fy = floorf(m.py); // Position = Position.Floor() while rendering
	for (int k = 9; k >= 0; k--) {
		float n2 = clampedMap((float)k, 0.f, 9.f, 3.f); // ClampedMap(num, 0, trail.Length - 1, 3)
		(void)n2;
		float sz = clampedMap((float)k, 0.f, 9.f, 0.f, 3.f); // Calc.ClampedMap(val, min, max, newMin = 0, newMax = 3)? decompile: ClampedMap(i, 0, 9, 3) -> newMin 3, newMax 1
		sz = clampedMap((float)k, 0.f, 9.f, 3.f, 1.f);
		rect(m.trail[k].x - sz / 2.f - cx, m.trail[k].y - sz / 2.f - cy, sz, sz, m.trailCol[k]);
	}
	m.spr.render(fx, fy, cx, cy);
}

void powerNumLoad(Ent &e) {
	PowerNumD d; std::string all = entString(e.d); size_t z = all.find('\0'); std::string keys = z == std::string::npos ? all : all.substr(0, z);
	d.gotKey = true; size_t p = 0;
	while (p < keys.size()) { // every listed key must be in Session.DoNotLoad
		size_t c = keys.find(',', p); if (c == std::string::npos) c = keys.size();
		std::string v = keys.substr(p, c - p); p = c + 1;
		size_t cl = v.find(':'); if (cl == std::string::npos) continue;
		std::string rn = v.substr(0, cl); int rid = atoi(v.c_str() + cl + 1); bool have = false;
		for (size_t j = 0; j < map.rooms.size() && !have; j++) {
			if (map.rooms[j].name != rn) continue;
			for (size_t k = 0; k < map.rooms[j].ents.size() && !have; k++) if (map.rooms[j].ents[k].id == rid) for (auto &g : goneEnts) if (g.first == (int)j && g.second == (int)k) have = true;
		}
		if (!have) { d.gotKey = false; break; }
	}
	e.w = e.h = 0; e.collidable = false; e.aux = (int)pnd.size(); pnd.push_back(d);
}
void powerNumUpdate(int i) {
	PowerNumD &d = pnd[(size_t)ents[(size_t)i].aux];
	if (sessFlags.count("disable_lightning") && !d.gotKey) { d.timer += DT; d.ease = approach(d.ease, 1.f, DT * 4.f); }
}
void powerNumDraw(const Ent &e, float cx, float cy, bool front) { // Depth -10010
	if (!front || e.removed) return;
	PowerNumD &d = pnd[(size_t)e.aux];
	int s = findSub("scenery/powersource_numbers/1"), g = findSub("scenery/powersource_numbers/1_glow");
	if (s >= 0) drawSub(s, floorf((float)e.d.x - cx), floorf((float)e.d.y - cy), 0.f, 0.f);
	if (g >= 0 && d.ease > 0.f) {
		float sine = -1.f + 2.f * (0.5f + 0.5f * sinf(d.timer * 2.f)); (void)sine;
		float a = d.ease * (0.5f + (0.9f - 0.5f) * (0.5f + 0.5f * sinf(d.timer * 2.f))); // Calc.SineMap(timer * 2, 0.5, 0.9)
		plat_alpha = a; drawSub(g, floorf((float)e.d.x - cx), floorf((float)e.d.y - cy), 0.f, 0.f); plat_alpha = 1.f;
	}
}
