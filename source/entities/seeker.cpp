// ---------------------------------------------------------------- Seeker, SeekerBarrier, Pathfinder, SeekerEffectsController
// Ported from Celeste.Seeker / Celeste.Pathfinder; vectors are float pairs and use the same operation order as FNA's Vector2.
#include "game_internal.h"
static inline float v2dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
static inline float skAngleApproach(float val, float target, float maxMove) {
	float n = angleDiff(val, target);
	if (fabsf(n) < maxMove) return target;
	return val + fmaxf(-maxMove, fminf(maxMove, n));
}
static inline V2 rotateTowards(V2 v, float target, float maxMove) { return angleToVec(skAngleApproach(v2angle(v), target, maxMove), v2len(v)); }

// System.Random (Knuth subtractive generator), seeded like the game does with the level's LoadSeed

 // entities/render_sprites.cpp
std::vector<SeekerData> skd;

// ---- Pathfinder
struct PfTile { bool solid; int cost; int px, py; bool hasParent; };
static bool pathFind(std::vector<V2> &path, V2 from, V2 to) {
	const Room &rm = map.rooms[curRoom];
	int num = rm.x / 8, num2 = rm.y / 8, num3 = rm.w / 8, num4 = rm.h / 8;
	if (num3 > 200 || num4 > 200) return false;
	static PfTile mp[200][200];
	for (int i = 0; i < num3; i++)
		for (int j = 0; j < num4; j++) { mp[i][j].solid = solidTile(num + i, num2 + j); mp[i][j].cost = INT_MAX; mp[i][j].hasParent = false; mp[i][j].px = mp[i][j].py = 0; }
	for (const Ent &e : ents) {
		if (e.removed || !e.collidable || !e.isSolid()) continue;
		int k = (int)floorf((float)e.l() / 8.0f), kend = (int)ceilf((float)e.r() / 8.0f);
		for (; k < kend; k++) {
			int l = (int)floorf((float)e.t() / 8.0f), lend = (int)ceilf((float)e.b() / 8.0f);
			for (; l < lend; l++) {
				int a = k - num, b = l - num2;
				if (a >= 0 && b >= 0 && a < num3 && b < num4) mp[a][b].solid = true;
			}
		}
	}
	int sx = (int)floorf(from.x / 8.0f) - num, sy = (int)floorf(from.y / 8.0f) - num2;
	int ex = (int)floorf(to.x / 8.0f) - num, ey = (int)floorf(to.y / 8.0f) - num2;
	if (sx < 0 || sy < 0 || sx >= num3 || sy >= num4 || ex < 0 || ey < 0 || ex >= num3 || ey >= num4) return false;
	if (mp[sx][sy].solid || mp[ex][ey].solid) return false;
	static const int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
	std::vector<std::pair<int, int>> active;
	active.push_back({sx, sy});
	mp[sx][sy].cost = 0;
	bool found = false;
	while (!active.empty() && !found) {
		std::pair<int, int> cur = active.back(); active.pop_back();
		for (int m = 0; m < 4; m++) {
			int dx = dirs[m][0], dy = dirs[m][1];
			int nx = cur.first + dx, ny = cur.second + dy, c = 1;
			if (nx < 0 || ny < 0 || nx >= num3 || ny >= num4 || mp[nx][ny].solid) continue;
			for (int n = 0; n < 4; n++) {
				int qx = nx + dirs[n][0], qy = ny + dirs[n][1];
				if (qx >= 0 && qy >= 0 && qx < num3 && qy < num4 && mp[qx][qy].solid) { c = 7; break; }
			}
			PfTile &ct = mp[cur.first][cur.second];
			if (ct.hasParent && nx != ct.px && ny != ct.py) c += 4;
			int cost = ct.cost;
			if (dy != 0) c += (int)((float)cost * 0.5f);
			int nc = cost + c;
			if (mp[nx][ny].cost > nc) {
				mp[nx][ny].cost = nc; mp[nx][ny].px = cur.first; mp[nx][ny].py = cur.second; mp[nx][ny].hasParent = true;
				// List<Point>.BinarySearch with the descending-cost comparer
				int lo = 0, hi = (int)active.size() - 1, idx;
				for (;;) {
					if (lo > hi) { idx = lo; break; }
					int mid = lo + ((hi - lo) >> 1);
					int order = mp[nx][ny].cost - mp[active[mid].first][active[mid].second].cost; // Compare(active[mid], value) = cost[value] - cost[mid]
					if (order == 0) { idx = mid; break; }
					if (order < 0) lo = mid + 1; else hi = mid - 1;
				}
				active.insert(active.begin() + idx, {nx, ny});
				if (nx == ex && ny == ey) { found = true; break; }
			}
		}
	}
	if (!found) return false;
	path.clear();
	int cx = ex, cy = ey, guard = 0;
	while (!(cx == sx && cy == sy) && guard++ < 1000) {
		path.push_back(v2(((float)cx + 0.5f) * 8.0f + (float)rm.x, ((float)cy + 0.5f) * 8.0f + (float)rm.y));
		int px = mp[cx][cy].px, py = mp[cx][cy].py; cx = px; cy = py;
	}
	if (guard >= 1000) return false;
	for (int i = 1; i < (int)path.size() - 1; i++) {
		if (path.size() <= 2) break;
		if ((path[i].x == path[i - 1].x && path[i].x == path[i + 1].x) || (path[i].y == path[i - 1].y && path[i].y == path[i + 1].y)) { path.erase(path.begin() + i); i--; }
	}
	std::reverse(path.begin(), path.end());
	return true;
}

// ---- Seeker helpers
static inline bool solidAnyPoint(float px, float py) { int ix = (int)floorf(px), iy = (int)floorf(py); return solidAny(ix, iy, ix + 1, iy + 1); }
void crackedBreak(Ent &b) { // TempleCrackedBlock.Break: collision off, removed once its frames have played
	if (b.d.flags & 1) goneEnts.push_back({b.roomIdx, b.entIdx});
	b.collidable = false; b.removed = true;
}
static void templeCrackedBreakAt(V2, int sx, int px, int py) { // breakWallsHitbox (6x14 at -3,-7) at Position + (sign(Speed.X), 0)
	for (Ent &b : ents) if (b.type == E_CRACKED && !b.removed && b.collidable && overlap(px - 3 + sx, py - 7, px + 3 + sx, py + 7, b.l(), b.t(), b.r(), b.b())) crackedBreak(b);
}
void templeCrackedBreakRadius(float cx, float cy) { // pushRadius (Circle 40)
	for (Ent &b : ents) if (b.type == E_CRACKED && !b.removed && b.collidable && rectCircle((float)b.l(), (float)b.t(), (float)b.r(), (float)b.b(), cx, cy, 40.0f)) crackedBreak(b);
}
 // Player.Center while PlayerColliders run (hurtbox)
static inline bool skInsideCamera(V2 p) { return p.x >= camX && p.x < camX + 320.0f && p.y >= camY && p.y < camY + 180.0f; }
static bool skSolidAt(const Ent &e, int dx, int dy) { return solidAny(e.x - 3 + dx, e.y - 3 + dy, e.x + 3 + dx, e.y + 3 + dy); }
// RecoverBlast (Seeker.cs): a pooled Entity at the seeker's Position (depth -199) playing the sprite "seekerShockWave" / "shockwave" (Shockwave00-18, 0.05 s) once, then RemoveSelf.
std::vector<SkBlast> skBlasts;
static void skBlastSpawn(float x, float y) { SkBlast b; b.x = x; b.y = y; b.s.create("seekerShockWave"); if (!b.s.data) return; b.s.play("shockwave", true); skBlasts.push_back(b); }
void skBlastUpdate() { for (size_t i = 0; i < skBlasts.size();) { SkBlast &b = skBlasts[i]; b.s.update(DT); if (b.s.finished) { skBlasts.erase(skBlasts.begin() + (long)i); continue; } i++; } }
void skBlastRender(float cx, float cy) { for (SkBlast &b : skBlasts) b.s.render(b.x, b.y, cx, cy); }
static V2 skFollowTarget(const SeekerData &s) { return s.lastSpottedAt - v2(0, 2); }
static bool skCanSeePlayer(int i) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux];
	if (player.dead) return false;
	V2 c = skPos(e), pc = playerCenter();
	if (s.state != SkSpotted && !skInsideCamera(c) && v2distsq(c, pc) > 25600.0f) return false;
	V2 perp = v2(-(pc.y - c.y), pc.x - c.x);
	perp = safeNorm(perp, 2.0f);
	if (lineClear(c.x + perp.x, c.y + perp.y, pc.x + perp.x, pc.y + perp.y)) return lineClear(c.x - perp.x, c.y - perp.y, pc.x - perp.x, pc.y - perp.y);
	return false;
}
static void skTurnFacing(SeekerData &s, float dir) { if (dir != 0) s.facing = dir > 0 ? 1 : -1; }
static float skSpeedMagnitude(const Ent &e, float base) {
	if (!player.dead) { if (v2distsq(skPos(e), playerCenter()) > 12544.0f) return base * 3.0f; return base * 1.5f; }
	return base;
}
static V2 skPathSpeed(const Ent &e, SeekerData &s, float magnitude) {
	for (;;) {
		if (s.pathIndex >= (int)s.path.size()) return v2(0, 0);
		if (v2distsq(skPos(e), s.path[s.pathIndex]) < 36.0f) { s.pathIndex++; continue; }
		return safeNorm(s.path[s.pathIndex] - skPos(e), magnitude);
	}
}
static int skChoosePatrolTarget(int i) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux];
	if (player.dead) return 0;
	struct PP { V2 pt; float dist; } ch[3];
	for (int k = 0; k < 3; k++) ch[k].dist = 0;
	int num = 0; V2 pc = playerCenter();
	for (const V2 &v : s.patrol) {
		if (v2distsq(skPos(e), v) < 576.0f) continue;
		float d = v2distsq(v, pc);
		for (int k = 0; k < 3; k++) {
			if (d < ch[k].dist || ch[k].dist <= 0) {
				num++;
				for (int n = 2; n > k; n--) ch[n] = ch[n - 1];
				ch[k].dist = d; ch[k].pt = v;
				break;
			}
		}
	}
	if (num <= 0) return 0;
	s.lastSpottedAt = ch[s.rnd.next(num < 3 ? num : 3)].pt;
	s.lastPathTo = s.lastSpottedAt; s.pathIndex = 0;
	s.lastPathFound = pathFind(s.path, skPos(e), skFollowTarget(s));
	return 1;
}
static bool skCanAttack(const Ent &e, const SeekerData &s) {
	if (fabsf((float)e.y - s.lastSpottedAt.y) > 24.0f) return false;
	if (fabsf((float)e.x - s.lastSpottedAt.x) < 16.0f) return false;
	V2 v = safeNorm(skFollowTarget(s) - skPos(e));
	if (v2dot(v2(0, -1), v) > 0.5f || v2dot(v2(0, 1), v) > 0.5f) return false;
	float sg = s.lastSpottedAt.x - (float)e.x; int sgn_ = sg > 0 ? 1 : sg < 0 ? -1 : 0;
	if (skSolidAt(e, sgn_ * 24, 0)) return false;
	return true;
}

// ---- Actor movement with the Seeker's callbacks
struct SkHit { int hit; bool empty; int dirx; };
static void skOnCollideH(int i, SkHit d);
static void skOnCollideV(int i, SkHit d);
static bool skMoveHExact(int i, int move, bool callback) {
	Ent &e = ents[i]; int sgnm = move > 0 ? 1 : -1;
	while (move != 0) {
		int hit = solidFirst(e.x - 3 + sgnm, e.y - 3, e.x + 3 + sgnm, e.y + 3);
		if (hit != -1) { ents[i].remX = 0; if (callback) skOnCollideH(i, {hit, false, sgnm}); return true; }
		ents[i].x += sgnm; move -= sgnm;
	}
	return false;
}
static bool skMoveVExact(int i, int move, bool callback) {
	Ent &e = ents[i]; int sgnm = move > 0 ? 1 : -1;
	while (move != 0) {
		int hit = solidFirst(e.x - 3, e.y - 3 + sgnm, e.x + 3, e.y + 3 + sgnm);
		if (hit != -1) { ents[i].remY = 0; if (callback) skOnCollideV(i, {hit, false, sgnm}); return true; }
		ents[i].y += sgnm; move -= sgnm;
	}
	return false;
}
static void skMoveH(int i, float amt, bool cb) { ents[i].remX += amt; int n = roundEven(ents[i].remX); if (n) { ents[i].remX -= n; skMoveHExact(i, n, cb); } }
static void skMoveV(int i, float amt, bool cb) { ents[i].remY += amt; int n = roundEven(ents[i].remY); if (n) { ents[i].remY -= n; skMoveVExact(i, n, cb); } }

static void skSlammedIntoWall(int i, SkHit d) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux];
	int sx = s.speed.x > 0 ? 1 : s.speed.x < 0 ? -1 : 0;
	if (d.hit >= 0 && ents[d.hit].type == E_DASHSWITCH) dashSwitchDashed(ents[d.hit], sx, 0);
	templeCrackedBreakAt(skPos(e), sx, e.x, e.y); // breakWallsHitbox vs TempleCrackedBlock
	s.speed.x = (float)sx * -100.0f;
	s.speed.y *= 0.4f;
	Audio::Play(d.hit >= 0 && ents[d.hit].type == E_SEEKERBARRIER ? "event:/game/05_mirror_temple/seeker_hit_lightwall" : "event:/game/05_mirror_temple/seeker_hit_normal", (float)e.x, (float)e.y);
	skSetState(i, SkStunned);
	skd[ents[i].aux].sclX = 0.6f; skd[ents[i].aux].sclY = 1.4f;
	skd[ents[i].aux].scaleWiggler.start();
}
static void skOnCollideH(int i, SkHit d) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux];
	if (s.state == SkAttack && !d.empty && d.hit != -1) {
		int num = s.speed.x > 0 ? 1 : s.speed.x < 0 ? -1 : 0;
		if ((!skSolidAt(e, num, 4) && !skMoveVExact(i, 4, false)) || (!skSolidAt(ents[i], num, -4) && !skMoveVExact(i, -4, false))) return;
	}
	SeekerData &s2 = skd[ents[i].aux];
	if ((s2.state == SkAttack || s2.state == SkSkidding) && fabsf(s2.speed.x) >= 100.0f) skSlammedIntoWall(i, d);
	else s2.speed.x *= -0.2f;
}
static void skOnCollideV(int i, SkHit d) {
	SeekerData &s = skd[ents[i].aux];
	if (s.state == SkAttack) s.speed.y *= -0.6f; else s.speed.y *= -0.2f;
	(void)d;
}

// ---- state machine
static void skBegin(int i, int st) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux];
	switch (st) {
	case SkPatrol: { int r = skChoosePatrolTarget(i); skSetState(i, r); skd[ents[i].aux].patrolWaitTimer = 0; break; }
	case SkSpotted: {
		Audio::Play("event:/game/05_mirror_temple/seeker_aggro", (float)e.x, (float)e.y); // aggroSfx
		if (!player.dead) skTurnFacing(s, (float)player.x - (float)e.x);
		s.spottedLosePlayerTimer = 0.6f; s.spottedTurnDelay = 1.0f;
		break;
	}
	case SkAttack: {
		Audio::Play("event:/game/05_mirror_temple/seeker_dash", (float)e.x, (float)e.y);
		s.attackWindUp = true; s.attackSpeed = -60.0f;
		s.speed = safeNorm(skFollowTarget(s) - skPos(e), -60.0f);
		break;
	}
	case SkSkidding: Audio::Play("event:/game/05_mirror_temple/seeker_dash_turn", (float)e.x, (float)e.y); s.strongSkid = false; skTurnFacing(s, (float)-s.facing); break;
	case SkRegenerate: Audio::Play("event:/game/general/thing_booped", (float)e.x, (float)e.y); Audio::Play("event:/game/05_mirror_temple/seeker_booped", (float)e.x, (float)e.y); e.collidable = false; s.locked = true; break;
	}
}
static void skEnd(int i, int st) {
	Ent &e = ents[i];
	if (st == SkRegenerate) { Audio::Play("event:/game/05_mirror_temple/seeker_revive", (float)e.x, (float)e.y); e.collidable = true; }
}
void skSetState(int i, int ns) {
	SeekerData &s = skd[ents[i].aux];
	if (s.locked || s.state == ns) return;
	int prev = s.state;
	s.state = ns;
	if (prev != -1) skEnd(i, prev);
	skBegin(i, ns);
	SeekerData &s2 = skd[ents[i].aux];
	int cur = s2.state; // Begin may have changed the state again (Patrol picks its target)
	// states with a coroutine: 0 idle, 2 spotted, 3 attack, 4 stunned, 5 skidding, 6 regenerate, 7 returned
	bool hasCo = (cur == SkIdle || cur == SkSpotted || cur == SkAttack || cur == SkStunned || cur == SkSkidding || cur == SkRegenerate || cur == SkReturned);
	s2.co = Co(); s2.coActive = hasCo; s2.coEnded = true; s2.coDone = false;
}
static int skUpdateState(int i) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux]; V2 c = skPos(e);
	switch (s.state) {
	case SkIdle: {
		if (s.canSeePlayer) return SkSpotted;
		V2 val = v2(0, 0);
		if (s.spotted && v2distsq(c, skFollowTarget(s)) > 64.0f) {
			float mag = skSpeedMagnitude(e, 50.0f);
			val = !s.lastPathFound ? safeNorm(skFollowTarget(s) - c, mag) : skPathSpeed(e, s, mag);
		}
		if (val.x == 0 && val.y == 0) { val.x = s.idleSineXv * 6.0f; val.y = s.idleSineYv * 6.0f; }
		s.speed = v2approach(s.speed, val, 200.0f * DT);
		if (v2lensq(s.speed) > 400.0f) skTurnFacing(s, s.speed.x);
		return SkIdle;
	}
	case SkPatrol: {
		if (s.canSeePlayer) return SkSpotted;
		if (s.patrolWaitTimer > 0) {
			s.patrolWaitTimer -= DT;
			if (s.patrolWaitTimer <= 0) return skChoosePatrolTarget(i);
		} else if (v2distsq(c, s.lastSpottedAt) < 144.0f) s.patrolWaitTimer = 0.4f;
		float mag = skSpeedMagnitude(e, 25.0f);
		V2 target = !s.lastPathFound ? safeNorm(skFollowTarget(s) - c, mag) : skPathSpeed(e, s, mag);
		s.speed = v2approach(s.speed, target, 600.0f * DT);
		if (v2lensq(s.speed) > 100.0f) skTurnFacing(s, s.speed.x);
		return SkPatrol;
	}
	case SkSpotted: {
		if (!s.canSeePlayer) { s.spottedLosePlayerTimer -= DT; if (s.spottedLosePlayerTimer < 0) return SkIdle; }
		else s.spottedLosePlayerTimer = 0.6f;
		float mag = skSpeedMagnitude(e, 60.0f);
		V2 val = !s.lastPathFound ? safeNorm(skFollowTarget(s) - c, mag) : skPathSpeed(e, s, mag);
		V2 ft = skFollowTarget(s);
		if (v2distsq(c, ft) < 2500.0f && c.y < ft.y) {
			float num = v2angle(val);
			if (c.y < ft.y - 2.0f) num = angleLerp(num, (float)M_PI / 2.0f, 0.5f);
			else if (c.y > ft.y + 2.0f) num = angleLerp(num, -(float)M_PI / 2.0f, 0.5f);
			val = angleToVec(num, 60.0f);
			float dxs = c.x - s.lastSpottedAt.x; int sg = dxs > 0 ? 1 : dxs < 0 ? -1 : 0;
			float off = (float)sg * 48.0f;
			if (fabsf(c.x - s.lastSpottedAt.x) < 36.0f && !solidAny(e.x - 3 + (int)off, e.y - 3, e.x + 3 + (int)off, e.y + 3) && !solidAnyPoint(s.lastSpottedAt.x + off, s.lastSpottedAt.y))
				val.x = (float)(sg * 60);
		}
		s.speed = v2approach(s.speed, val, 600.0f * DT);
		s.spottedTurnDelay -= DT;
		if (s.spottedTurnDelay <= 0) skTurnFacing(s, s.speed.x);
		return SkSpotted;
	}
	case SkAttack: {
		if (!s.attackWindUp) {
			V2 val = safeNorm(skFollowTarget(s) - c);
			if (v2dot(safeNorm(s.speed), val) < 0.4f) return SkSkidding;
			s.attackSpeed = approach(s.attackSpeed, 260.0f, 300.0f * DT);
			s.speed = safeNorm(rotateTowards(s.speed, v2angle(val), 0.61086524f * DT), s.attackSpeed);
			if (sceneOnInterval(0.06f)) seekerCreateTrail(i); // Scene.OnInterval(0.06f) -> CreateTrail()
		}
		return SkAttack;
	}
	case SkStunned: s.speed = v2approach(s.speed, v2(0, 0), 150.0f * DT); return SkStunned;
	case SkSkidding: {
		s.speed = v2approach(s.speed, v2(0, 0), (s.strongSkid ? 400.0f : 200.0f) * DT);
		if (v2lensq(s.speed) < 400.0f) { if (s.canSeePlayer) return SkSpotted; return SkIdle; }
		return SkSkidding;
	}
	case SkRegenerate: s.speed.x = approach(s.speed.x, 0, 150.0f * DT); s.speed = v2approach(s.speed, v2(0, 0), 150.0f * DT); return SkRegenerate;
	}
	return s.state;
}
static void skCoroutine(int i) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux]; Co &co = s.co;
	switch (s.state) {
	case SkIdle: {
		CO_BEGIN(co)
		if (!s.patrol.empty() && s.spotted) {
			while (v2distsq(skPos(ents[i]), skFollowTarget(skd[ents[i].aux])) > 64.0f) YIELD(co, 1);
			WAIT(co, 2, 0.3f);
			skSetState(i, SkPatrol);
		}
		skd[ents[i].aux].coDone = true;
		CO_END(co)
		break;
	}
	case SkSpotted: {
		CO_BEGIN(co)
		WAIT(co, 1, 0.2f);
		while (!skCanAttack(ents[i], skd[ents[i].aux])) YIELD(co, 2);
		skSetState(i, SkAttack);
		skd[ents[i].aux].coDone = true;
		CO_END(co)
		break;
	}
	case SkAttack: {
		CO_BEGIN(co)
		skTurnFacing(s, s.lastSpottedAt.x - (float)e.x);
		WAIT(co, 1, 0.3f);
		{
			SeekerData &t = skd[ents[i].aux];
			t.attackWindUp = false; t.attackSpeed = 180.0f;
			t.speed = safeNorm(t.lastSpottedAt - v2(0, 2) - skPos(ents[i]), 180.0f);
			if (t.speed.x != 0) t.facing = t.speed.x > 0 ? 1 : -1; // SnapFacing
			t.coDone = true;
		}
		CO_END(co)
		break;
	}
	case SkStunned: {
		CO_BEGIN(co)
		WAIT(co, 1, 0.8f);
		skSetState(i, SkIdle);
		skd[ents[i].aux].coDone = true;
		CO_END(co)
		break;
	}
	case SkSkidding: {
		CO_BEGIN(co)
		WAIT(co, 1, 0.08f);
		skd[ents[i].aux].strongSkid = true; skd[ents[i].aux].coDone = true;
		CO_END(co)
		break;
	}
	case SkRegenerate: {
		CO_BEGIN(co)
		WAIT(co, 1, 1.0f);
		WAIT(co, 2, 0.2f);
		WAIT(co, 3, 0.5f);
		WAIT(co, 4, 0.15f);
		{ // RecoverBlast: Collider = pushRadius (Circle 40)
			Ent &k = ents[i]; Player &p = player;
			float cx = (float)k.x, cy = (float)k.y;
			skBlastSpawn(cx, cy); // RecoverBlast.Spawn: the "seekerShockWave" sprite (depth -199)
			if (!p.dead && rectCircle((float)p.left(), (float)p.top(), (float)p.right(), (float)p.bottom(), cx, cy, 40.0f) && lineClear(cx, cy, playerCenter().x, playerCenter().y))
				p.explodeLaunch(cx, cy);
			templeCrackedBreakRadius(cx, cy);
			for (Ent &t : ents) if (t.type == E_TOUCHSWITCH && !t.removed && rectCircle((float)t.x - 7, (float)t.y - 7, (float)t.x + 7, (float)t.y + 7, cx, cy, 40.0f)) t.flag = true;
		}
		skd[ents[i].aux].locked = false;
		skSetState(i, SkReturned);
		CO_END(co)
		break;
	}
	case SkReturned: {
		CO_BEGIN(co)
		WAIT(co, 1, 0.3f);
		skSetState(i, SkIdle);
		skd[ents[i].aux].coDone = true;
		CO_END(co)
		break;
	}
	}
}
static void skStateMachineUpdate(int i) {
	SeekerData &s = skd[ents[i].aux];
	int ns = skUpdateState(i);
	skSetState(i, ns);
	SeekerData &t = skd[ents[i].aux];
	if (t.coActive) {
		t.coEnded = false; t.coDone = false;
		skCoroutine(i);
		SeekerData &u = skd[ents[i].aux];
		if (!u.coEnded && u.coDone) u.coActive = false;
	}
	(void)s;
}

static void updateSeekerBarrier(int) {}
void updateSeeker(int i) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux];
	for (Ent &b : ents) if (b.type == E_SEEKERBARRIER) b.collidable = true;
	s.sclX = approach(s.sclX, 1.f, 2.f * DT); s.sclY = approach(s.sclY, 1.f, 2.f * DT);
	if (s.state == SkRegenerate) s.canSeePlayer = false;
	else {
		s.canSeePlayer = skCanSeePlayer(i);
		if (s.canSeePlayer) { s.spotted = true; s.lastSpottedAt = playerCenter(); }
	}
	if (s.lastPathTo != s.lastSpottedAt) {
		s.lastPathTo = s.lastSpottedAt; s.pathIndex = 0;
		s.lastPathFound = pathFind(s.path, skPos(e), skFollowTarget(s));
	}
	skStateMachineUpdate(i);
	{ // SineWave components update after the state machine
		SeekerData &t = skd[ents[i].aux];
		const float twoPi = (float)M_PI * 2.0f, wrap = (float)M_PI * 8.0f;
		t.idleSineXc = fmodf(t.idleSineXc + twoPi * 0.5f * 1.0f * DT + wrap, wrap); t.idleSineXv = (float)sin((double)t.idleSineXc);
		t.idleSineYc = fmodf(t.idleSineYc + twoPi * 0.7f * 1.0f * DT + wrap, wrap); t.idleSineYv = (float)sin((double)t.idleSineYc);
		if (t.scaleWiggler.Active) t.scaleWiggler.update();
	}
	if (getenv("SKDBG") && frameCounter >= atoi(getenv("SKDBG")) && frameCounter < atoi(getenv("SKDBG")) + 12) fprintf(stderr, "SK %d i=%d pos=%d,%d st=%d see=%d spd=%.3f,%.3f lsa=%.1f,%.1f%c", frameCounter, i, ents[i].x, ents[i].y, skd[ents[i].aux].state, (int)skd[ents[i].aux].canSeePlayer, skd[ents[i].aux].speed.x, skd[ents[i].aux].speed.y, skd[ents[i].aux].lastSpottedAt.x, skd[ents[i].aux].lastSpottedAt.y, 10);
	SeekerData &u = skd[ents[i].aux];
	skMoveH(i, u.speed.x * DT, true);
	skMoveV(i, skd[ents[i].aux].speed.y * DT, true);
	const Room &rm = map.rooms[curRoom];
	SeekerData &w = skd[ents[i].aux];
	if (ents[i].x - 3 < rm.left() && w.speed.x < 0) { ents[i].x = rm.left() + 3; skOnCollideH(i, {-1, true, 0}); }
	else if (ents[i].x + 3 > rm.right() && skd[ents[i].aux].speed.x > 0) { ents[i].x = rm.right() - 3; skOnCollideH(i, {-1, true, 0}); }
	if (ents[i].y - 3 < rm.top() - 8 && skd[ents[i].aux].speed.y < 0) { ents[i].y = rm.top() - 8 + 3; skOnCollideV(i, {-1, true, 0}); }
	else if (ents[i].y + 3 > rm.bottom() && skd[ents[i].aux].speed.y > 0) { ents[i].y = rm.bottom() - 3; skOnCollideV(i, {-1, true, 0}); }
	for (Ent &t : ents) { // SeekerCollider components: TouchSwitch.OnSeeker (physics hitbox vs the switch's 16x16 hitbox)
		if (t.type != E_TOUCHSWITCH || t.removed || t.flag) continue;
		if (overlap(ents[i].x - 3, ents[i].y - 3, ents[i].x + 3, ents[i].y + 3, t.x - 8, t.y - 8, t.x + 8, t.y + 8) &&
		    (float)t.x >= camX - 10.0f && (float)t.x < camX + 330.0f && (float)t.y >= camY - 10.0f && (float)t.y < camY + 190.0f) { t.flag = true; game_log("touch switch (seeker) %d,%d", t.x, t.y); touchSwitchSfx(t); }
	}
	SeekerData &z = skd[ents[i].aux];
	if (z.state == SkAttack && z.speed.x > 0) { z.bounceW = 16; z.bounceX = -10; }
	else if (z.state == SkAttack && z.speed.y < 0) { z.bounceW = 16; z.bounceX = -6; }
	else { z.bounceW = 12; z.bounceX = -6; }
	for (Ent &b : ents) if (b.type == E_SEEKERBARRIER) b.collidable = false;
}

// PlayerColliders: attack hitbox (12x8 at -6,-2) kills / bounces, bounce hitbox (-8,-8 16x6)
void seekerPlayerColliders(int i, int hl, int ht, int hr, int hb) {
	Ent &e = ents[i]; SeekerData &s = skd[e.aux]; Player &p = player;
	auto attackHit = [&]() { return overlap(hl, ht, hr, hb, e.x - 6, e.y - 2, e.x + 6, e.y + 6); };
	auto onAttack = [&]() {
		if (s.state != SkStunned) { p.die("seeker"); return; }
		// Collider = bounceHitbox
		V2 bc = v2((float)e.x + s.bounceX + s.bounceW / 2.0f, (float)e.y - 5.0f);
		p.pointBounce(bc.x, bc.y);
		s.speed = safeNorm(bc - playerHurtCenter(), 100.0f);
		s.scaleWiggler.start();
	};
	if (attackHit()) { onAttack(); if (p.dead) return; }
	if (overlap(hl, ht, hr, hb, e.x + (int)s.bounceX, e.y - 8, e.x + (int)s.bounceX + (int)s.bounceW, e.y - 2)) {
		if (attackHit()) onAttack();
		else {
			p.bounce((float)(e.y - 2)); // Collider = attackHitbox: Top = Y - 2
			celesteFreeze(0.15f);
			V2 c = v2((float)e.x, (float)e.y + 2.0f);
			s.speed = safeNorm(c - playerHurtCenter(), 200.0f);
			skSetState(i, SkRegenerate);
			skd[ents[i].aux].sclX = 1.4f; skd[ents[i].aux].sclY = 0.6f; // GotBouncedOn
		}
	}
}

// SeekerEffectsController (SeekerEffectsController.cs): slows time while a Seeker attacks nearby and drives Distort.GameRate / Anxiety / AnxietyOrigin
static bool seEnabled = true; // SeekerEffectsController.enabled
void seekerEffectsUpdate() {
	static float randomAnxietyOffset = 0.f;
	bool any = false; for (const Ent &e : ents) if (e.type == E_SEEKER && !e.removed) any = true;
	if (!seEnabled) { if (any) seEnabled = true; return; }
	if (sceneOnInterval(0.05f)) randomAnxietyOffset = -0.2f + prFloat() * 0.4f;
	float target = 1.0f, num4 = 0.f;
	if (!player.dead) {
		float num = -1, num2 = -1;
		V2 pc = playerCenter();
		for (const Ent &e : ents) {
			if (e.type != E_SEEKER || e.removed) continue;
			const SeekerData &s = skd[e.aux];
			float d = v2distsq(pc, skPos(e));
			if (s.state != SkRegenerate) num = num < 0 ? d : fminf(num, d);          // !Regenerating
			if (s.state == SkAttack && !s.attackWindUp) num2 = num2 < 0 ? d : fminf(num2, d); // Attacking
		}
		if (num2 >= 0) { float t = fmaxf(0.0f, fminf(1.0f, (num2 - 256.0f) / (4096.0f - 256.0f))); target = 0.5f + t * 0.5f; }
		distortAnxietyOriginX = ((float)(player.left() + player.right()) * 0.5f - camX) / 320.f; distortAnxietyOriginY = (playerCenter().y - camY) / 180.f;
		if (num >= 0) num4 = 1.f - fmaxf(0.0f, fminf(1.0f, (num - 256.0f) / (16384.0f - 256.0f)));
	}
	timeRate = approach(timeRate, target, 4.0f * DT);
	distortGameRate = approach(distortGameRate, (timeRate - 0.5f) / 0.5f, DT * 2.f); // Calc.Map(TimeRate, 0.5, 1)
	distortAnxiety = approach(distortAnxiety, (0.5f + randomAnxietyOffset) * num4, 8.f * DT);
	if (timeRate == 1.0f && distortGameRate == 1.f && distortAnxiety == 0.f && !any) seEnabled = false;
}

void seekerRoomLoaded() { // Added: StateMachine state 0; Awake: SnapFacing toward the player
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_SEEKER) {
		SeekerData &s = skd[ents[i].aux];
		skSetState((int)i, SkIdle);
		SeekerData &t = skd[ents[i].aux];
		float dx = (float)player.x - (float)ents[i].x;
		if (player.dead || dx == 0) t.facing = 1; else t.facing = dx > 0 ? 1 : -1;
		(void)s;
	}
}

void crackedRoomLoaded() { // TempleCrackedBlock.Added
	for (Ent &b : ents) if (b.type == E_CRACKED && !b.removed) {
		if (!player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), b.l(), b.t(), b.r(), b.b())) { if (b.d.flags & 1) goneEnts.push_back({b.roomIdx, b.entIdx}); b.removed = true; b.collidable = false; }
		else b.collidable = true;
	}
}
