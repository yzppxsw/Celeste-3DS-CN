// ------------------------------------------------------------------ HeartGemDoor / Door / ConditionBlock
// Ports of Celeste/HeartGemDoor.cs (the heart counter, the unlock + open routine, the two solids), Celeste/Door.cs (the hotel / summit doors: not solid, an Actor
// whose PlayerCollider only plays the open / close animation) and Level.cs "conditionBlock" (an ExitBlock that exists only while its condition holds).
// The HeartGemDoor entity is its TopSolid (E_HEARTGEMDOOR: x..x+Width, level top - 32 .. Y); the BotSolid is spawned after the room load (E_HEARTDOORBOT: Y .. level bottom + 32).
// ent.aux = index into hgd. Data: d.flags = Requires | startHidden << 7, d.nx / d.ny = the first node (OpenDistance = |node.Y - Y|, 32 when the door has no node, i.e. nx/ny == x/y).
// Not ported: the WhiteLine entity + P_Slice, CustomBloom, the Input.Rumble calls, Level.Flash's 0.5 colour alpha.
#include "game_internal.h"

static Coro hgdRoutine(int hi);
void hgdRoomLoaded() { // HeartGemDoor.Added / Awake
	for (size_t i = 0, n = ents.size(); i < n; i++) {
		if (ents[i].type != E_HEARTGEMDOOR) continue;
		const EntData d = ents[i].d; const Room &rm = map.rooms[curRoom];
		HgdData h; h.req = d.flags & 0x7F; h.size = d.w;
		h.openDistance = (d.nx != d.x || d.ny != d.y) ? fabsf((float)(d.ny - d.y)) : 32.f; // FirstNodeNullable
		for (int k = 0; k < 50; k++) { h.px[k] = prFloat() * (float)h.size; h.py[k] = prFloat() * (float)rm.h; h.pspeed[k] = prRange(4.f, 12.f); h.pa[k] = prRange(0.2f, 0.6f); }
		h.top = (int)i;
		Ent b{}; b.type = E_HEARTDOORBOT; b.d = d; b.d.type = E_HEARTDOORBOT;
		b.x = d.x; b.y = d.y; b.w = d.w; b.h = rm.y + rm.h - d.y + 32; b.startX = b.x; b.startY = b.y; b.roomIdx = curRoom; b.entIdx = 100000 + (int)i; b.collidable = true; // BotSolid = (X, Y) .. bounds.Bottom + 32
		h.bot = (int)ents.size();
		char fl[48]; snprintf(fl, sizeof fl, "opened_heartgem_door_%d", h.req);
		int hi = (int)hgd.size();
		ents[i].aux = hi; b.aux = hi;
		ents.push_back(b);
		Ent &top = ents[i]; Ent &bot = ents[(size_t)h.bot];
		top.fx = (float)d.x; top.fy = (float)d.y; // Entity.Position (the solids are children of the scene, not of the entity)
		top.co3 = -1;
		if (sessFlags.count(fl)) { // Added: already opened
			h.opened = true; h.openPercent = 1.f; h.counter = (float)h.req;
			top.y -= (int)h.openDistance; bot.y += (int)h.openDistance;
			for (Ent &db : ents) if (db.type == E_DASHBLOCK && !db.removed && overlap(db.l(), db.t(), db.r(), db.b(), bot.l(), bot.t(), bot.r(), bot.b())) { db.removed = true; db.collidable = false; } // Awake: CollideFirst<DashBlock>(BotSolid.Bounds)?.RemoveSelf()
			hgd.push_back(h);
		} else {
			h.startHidden = (d.flags & 0x80) != 0;
			if (h.startHidden) { // Awake: a player already right of the door -> not hidden any more (the DashBlock under the bottom solid goes); else Visible = false
				if (!player.dead && player.x > d.x) { h.startHidden = false; for (Ent &db : ents) if (db.type == E_DASHBLOCK && !db.removed && overlap(db.l(), db.t(), db.r(), db.b(), bot.l(), bot.t(), bot.r(), bot.b())) { db.removed = true; db.collidable = false; } }
				else h.hidden = true;
			}
			hgd.push_back(h);
			top.co3 = coroAlloc(); coros[top.co3].start(hgdRoutine(hi));
		}
	}
}

static Coro hgdRoutine(int hi) {
	int ti = hgd[hi].top, bi = hgd[hi].bot;
	if (hgd[hi].startHidden) { // Routine: wait for the player within 100 px, then the door slides in from 240 px above / below (CubeIn, 1.2 / s), breaking a DashBlock under the bottom solid
		while (player.dead || fabsf((float)player.x - ents[ti].fx) >= 100.f) co_await waitFrame();
		Audio::Play("event:/new_content/game/10_farewell/heart_door", ents[ti].fx, ents[ti].fy);
		hgd[hi].hidden = false; hgd[hi].heartAlpha = 0.f;
		float topTo = (float)ents[ti].y, botTo = (float)ents[bi].y, topFrom = topTo - 240.f, botFrom = botTo - 240.f;
		ents[ti].y -= 240; ents[bi].y -= 240; // TopSolid.Y -= 240 / BotSolid.Y -= 240: set, not moved (no riders, no push)
		for (float p = 0.f; p < 1.f; p += DT * 1.2f) {
			float num = easeCubeIn(p);
			solidMoveV(ti, (topFrom + (topTo - topFrom) * num) - ((float)ents[ti].y + ents[ti].remY));
			solidMoveV(bi, (botFrom + (botTo - botFrom) * num) - ((float)ents[bi].y + ents[bi].remY));
			for (Ent &db : ents) if (db.type == E_DASHBLOCK && !db.removed && overlap(db.l(), db.t(), db.r(), db.b(), ents[bi].l(), ents[bi].t(), ents[bi].r(), ents[bi].b())) { levelShake(0.5f); celesteFreeze(0.1f); breakDashBlock(db);
				if (!player.dead && fabsf((float)player.x - (ents[ti].fx + (float)hgd[hi].size / 2.f)) < 40.f) player.pointBounce((float)player.x + 8.f, (float)player.y); // PointBounce(player.Position + UnitX * 8)
				break; }
			co_await waitFrame();
		}
		levelShake(0.5f); celesteFreeze(0.1f);
		ents[ti].y = (int)topTo; ents[bi].y = (int)botTo; // TopSolid.Y = topTo; BotSolid.Y = botTo (set)
		while (hgd[hi].heartAlpha < 1.f) { hgd[hi].heartAlpha = approach(hgd[hi].heartAlpha, 1.f, DT * 2.f); co_await waitFrame(); }
		co_await waitSeconds(0.6f);
		hgd[hi].startHidden = false;
	}
	while (!hgd[hi].opened && hgd[hi].counter < (float)hgd[hi].req) {
		HgdData &h = hgd[hi]; float cx = ents[ti].fx, cy = ents[ti].fy; // Entity.Center = Position (no collider)
		if (!player.dead && fabsf((float)player.x - cx) < 80.f && (float)player.x < cx) {
			int hearts, cass; hudTotal(&hearts, &cass); if (prof.meta.cheatMode) hearts = h.req; // HeartGems = CheatMode ? Requires : SaveData.TotalHeartGems
			if (h.counter == 0.f && hearts > 0) Audio::Play("event:/game/09_core/frontdoor_heartfill", cx, cy);
			if (hearts < h.req) sessFlags.insert("granny_door");
			int num2 = (int)h.counter, target = hearts < h.req ? hearts : h.req;
			h.counter = approach(h.counter, (float)target, DT * (float)h.req * 0.8f);
			if (num2 != (int)h.counter) {
				co_await waitSeconds(0.1f);
				if (hgd[hi].counter < (float)target) Audio::Play("event:/game/09_core/frontdoor_heartfill", cx, cy);
			}
		} else h.counter = approach(h.counter, 0.f, DT * (float)h.req * 4.f);
		co_await waitFrame();
	}
	co_await waitSeconds(0.5f);
	{ HgdData &h = hgd[hi]; Audio::Play("event:/game/09_core/frontdoor_unlock", ents[ti].fx, ents[ti].fy);
	  h.wlFade = 1.f; levelShake(0.3f); csFlash(0xFFFFFF7Fu); // new WhiteLine(Position, Size); Level.Shake(); Level.Flash(White * 0.5) (Color.White * 0.5 = 127 / 255)
	  h.opened = true; char fl[48]; snprintf(fl, sizeof fl, "opened_heartgem_door_%d", h.req); sessFlags.insert(fl); h.offset = 0.f; }
	co_await waitSeconds(0.6f);
	float botFrom = (float)ents[ti].y, topFrom = botFrom - hgd[hi].openDistance, botTo = (float)ents[bi].y, topTo = botTo + hgd[hi].openDistance;
	for (float p = 0.f; p < 1.f; p += DT) {
		levelShake(0.3f);
		hgd[hi].openPercent = easeCubeIn(p);
		float op = hgd[hi].openPercent;
		solidMoveV(ti, (botFrom + (topFrom - botFrom) * op) - ((float)ents[ti].y + ents[ti].remY)); // TopSolid.MoveToY(Lerp(botFrom, topFrom, openPercent))
		solidMoveV(bi, (botTo + (topTo - botTo) * op) - ((float)ents[bi].y + ents[bi].remY));       // BotSolid.MoveToY(Lerp(botTo, topTo, openPercent))
		if (p >= 0.4f && sceneOnInterval(0.1f)) {
			const Ent &t = ents[ti], &b = ents[bi];
			for (int i = 4; i < hgd[hi].size; i += 4) {
				pEmitNDir(PS_BG, PT_HeartGemDoor_P_Shimmer, 1, (float)(t.l() + i) + 1.f, (float)t.b() - 2.f, 2.f, 2.f, -PC_PI / 2.f);
				pEmitNDir(PS_BG, PT_HeartGemDoor_P_Shimmer, 1, (float)(b.l() + i) + 1.f, (float)b.t() + 2.f, 2.f, 2.f, PC_PI / 2.f);
			}
		}
		co_await waitFrame();
	}
	solidMoveV(ti, topFrom - ((float)ents[ti].y + ents[ti].remY));
	solidMoveV(bi, topTo - ((float)ents[bi].y + ents[bi].remY)); // the decompile moves BotSolid to topTo (= BotSolid.Y + OpenDistance) here
	hgd[hi].openPercent = 1.f;
}

void hgdUpdate(int i) { // HeartGemDoor.Update (the coroutine component first, then the body)
	Ent &e = ents[i];
	if (e.co3 >= 0) coros[e.co3].update();
	if (e.aux < 0 || e.aux >= (int)hgd.size()) return;
	HgdData &h = hgd[(size_t)e.aux];
	if (h.wlFade >= 0.f) { // WhiteLine.Update: fade -> 0, then RemoveSelf and P_Slice along every camera column outside the door
		h.wlFade = approach(h.wlFade, 0.f, DT);
		if (h.wlFade <= 0.f) {
			h.wlFade = -1.f;
			for (float num = (float)(int)floorf(camX); num < floorf(camX) + 320.f; num += 1.f) if (num < e.fx || num >= e.fx + (float)h.size) pEmit(PS_MID, PT_HeartGemDoor_P_Slice, num, e.fy);
		}
	}
	if (!h.opened) {
		h.offset += 12.f * DT; h.mistX -= 4.f * DT; h.mistY -= 24.f * DT;
		for (int k = 0; k < 50; k++) h.py[k] += h.pspeed[k] * DT;
	}
}

static float hgdMod(float x, float m) { return fmodf(fmodf(x, m) + m, m); } // HeartGemDoor.Mod
static void hgdDrawMist(int mist, float bx, float by, int bw, int bh, float mx, float my) { // DrawMist: White * 0.6, the mist texture scrolled by (mx, my)
	if (mist < 0) return;
	int w2 = subs[mist].w / 2, h2 = subs[mist].h / 2;
	if (w2 <= 0 || h2 <= 0) return;
	plat_alpha = 0.6f;
	for (int i = 0; i < bw; i += w2)
		for (int j = 0; j < bh; j += h2) {
			int sx = (int)hgdMod(mx, (float)w2), sy = (int)hgdMod(my, (float)h2);
			drawSubRect(mist, sx, sy, std::min(w2, bw - i), std::min(h2, bh - j), bx + (float)i, by + (float)j);
		}
	plat_alpha = 1.f;
}
static void hgdDrawBox(const HgdData &h, float bx, float by, int bw, int bh, float cx, float cy, bool opened) { // DrawInterior + DrawEdges
	static int mist = -2, edge = -2, topc = -2;
	if (mist == -2) { mist = findSub("objects/heartdoor/mist"); edge = findSub("objects/heartdoor/edge"); topc = findSub("objects/heartdoor/top"); }
	float x = bx - cx, y = by - cy;
	rect(x, y, (float)bw, (float)bh, 0x18668FFF);
	hgdDrawMist(mist, x, y, bw, bh, h.mistX, h.mistY);
	hgdDrawMist(mist, x, y, bw, bh, h.mistY * 1.5f, h.mistX * 1.5f);
	float px = opened ? 0.f : cx, py = opened ? 0.f : cy;
	for (int k = 0; k < 50; k++) {
		float qx = hgdMod(h.px[k] + px * 0.2f, (float)bw), qy = hgdMod(h.py[k] + py * 0.2f, (float)bh);
		rect(floorf(x + qx), floorf(y + qy), 1, 1, 0xFFFFFF00u | (uint32_t)(h.pa[k] * 255.f));
	}
	if (edge >= 0) { // DrawEdges: the 8x8 edge tile down both sides (mirrored on the left), the top cap along the top and bottom
		int num = (int)fmodf(h.offset, 8.f);
		const Sub &eu = subs[edge];
		auto strip = [&](int sy, int sw, int sh, float ex, float ey, float scx) { // MTexture.GetSubtexture(0, sy, sw, sh).DrawJustified(pos, (0.5, 0), color, (scx, 1))
			drawCalls++; plat_draw(eu.page, eu.x, eu.y + sy, sw, sh, ex, ey, (float)sw * 0.5f, 0.f, scx, 1.f, 0);
		};
		if (num > 0) { strip(8 - num, 7, num, x + 4.f, y, -1.f); strip(8 - num, 7, num, x + (float)bw - 4.f, y, 1.f); } // the partial strip at the top: 7 wide, left mirrored, right not
		for (int i = num; i < bh; i += 8) {
			int sh = std::min(8, bh - i); // GetSubtexture(0, 0, 8, Min(8, bounds.Height - i))
			strip(0, 8, sh, x + 4.f, y + (float)i, -1.f); strip(0, 8, sh, x + (float)bw - 4.f, y + (float)i, 1.f);
		}
		if (topc >= 0) for (int j = 0; j < bw; j += 8) { drawSub(topc, x + 4.f + (float)j, y + 4.f, subs[topc].w * 0.5f, subs[topc].h * 0.5f); drawSub(topc, x + 4.f + (float)j, y + (float)bh - 4.f, subs[topc].w * 0.5f, subs[topc].h * 0.5f, 1.f, -1.f); }
	}
}
void hgdDraw(const Ent &e, float cx, float cy, bool front) { // HeartGemDoor.Render (depth 0: the back pass)
	if (e.aux >= 0 && e.aux < (int)hgd.size() && front && hgd[(size_t)e.aux].wlFade >= 0.f) { // WhiteLine.Render (Depth -1000000): Draw.Rect(Camera.X - 10, Y - n / 2, 340, n, White), n = max(1, 4 * fade)
		float n = fmaxf(1.f, 4.f * hgd[(size_t)e.aux].wlFade); rect(-10.f, e.fy - cy - n / 2.f, 340.f, n, 0xFFFFFFFFu);
	}
	if (front || e.aux < 0 || e.aux >= (int)hgd.size()) return;
	const HgdData &h = hgd[(size_t)e.aux]; const Ent &t = ents[(size_t)h.top], &b = ents[(size_t)h.bot];
	if (h.hidden) return; // startHidden: Visible = false until the door slides in
	if (!h.opened) hgdDrawBox(h, (float)t.x, (float)t.y, h.size, t.h + b.h, cx, cy, false);
	else { hgdDrawBox(h, (float)t.x, (float)t.y, h.size, t.h, cx, cy, true); hgdDrawBox(h, (float)b.x, (float)b.y, h.size, b.h, cx, cy, true); }
	// the heart icons: rows of (Size - 8) / 12 gems centred on (X + Size / 2, Y)
	static int icon0 = -2, iconN = 0;
	if (icon0 == -2) { icon0 = findSub("objects/heartdoor/icon00"); char nm[48]; for (iconN = 0; iconN < 16; iconN++) { snprintf(nm, sizeof nm, "objects/heartdoor/icon%02d", iconN); if (findSub(nm) < 0) break; } }
	if (icon0 < 0 || iconN <= 0) return;
	float num = 12.f; int per = (int)((float)(h.size - 8) / num); if (per <= 0) return;
	int rows = (int)ceilf((float)h.req / (float)per);
	float openAmount = h.openPercent * h.openDistance;
	for (int i = 0; i < rows; i++) {
		int cnt = ((i + 1) * per < h.req) ? per : h.req - i * per;
		float vx = e.fx + (float)h.size * 0.5f + ((float)(-cnt) / 2.f + 0.5f) * num, vy = e.fy + ((float)(-rows) / 2.f + (float)i + 0.5f) * num;
		if (h.opened) vy += (i < rows / 2) ? -(openAmount + 8.f) : (openAmount + 8.f);
		for (int j = 0; j < cnt; j++) {
			int idx = i * per + j; float m = h.counter - (float)idx; m = fmaxf(0.f, fminf(m, 1.f));
			int fr = (int)(easeCubeIn(m) * (float)(iconN - 1));
			char nm[48]; snprintf(nm, sizeof nm, "objects/heartdoor/icon%02d", fr); int s = findSub(nm);
			if (s >= 0) { plat_alpha = (h.opened ? 0.25f : 1.f) * h.heartAlpha; drawSub(s, floorf(vx + (float)j * num - cx), floorf(vy - cy), subs[s].w * 0.5f, subs[s].h * 0.5f); plat_alpha = 1.f; }
		}
	}
}

// ------------------------------------------------------------------ Door (Celeste/Door.cs): Actor, Hitbox(12, 22, -6, -23), Depth 8998; ent.aux = door sprite index
std::deque<DoorData> doors;
void doorLoad(Ent &e) {
	e.w = 12; e.h = 22; e.x = e.d.x - 6; e.y = e.d.y - 23; e.fx = (float)e.d.x; e.fy = (float)e.d.y; // Position is the hitbox's bottom centre + 1
	doors.emplace_back(); DoorData &dd = doors.back();
	dd.sp.create((e.d.flags & 1) ? "metaldoor" : "door"); dd.sp.play("idle");
	e.aux = (int)doors.size() - 1;
}
void doorUpdate(int i) {
	Ent &e = ents[i]; if (e.aux < 0 || e.aux >= (int)doors.size()) return;
	DoorData &dd = doors[(size_t)e.aux];
	std::string was = dd.sp.currentId;
	dd.sp.update(DT);
	if (!dd.disabled && !e.removed) { // CollideCheck<Solid>() with the door's own hitbox
		for (const Ent &s : ents) if (&s != &e && !s.removed && s.collidable && s.isSolid() && overlap(e.l(), e.t(), e.r(), e.b(), s.l(), s.t(), s.r(), s.b())) { dd.disabled = true; break; }
	}
	if (was == "close" && dd.sp.currentId == "idle") Audio::Play((e.d.flags & 1) ? "event:/game/03_resort/door_metal_close" : "event:/game/03_resort/door_wood_close", e.fx, e.fy);
}
void doorPlayerCollider(int i) { // Door.HitPlayer -> Open(player.X)
	Ent &e = ents[i]; if (e.aux < 0 || e.aux >= (int)doors.size()) return;
	DoorData &dd = doors[(size_t)e.aux];
	if (dd.disabled) return;
	if (dd.sp.currentId == "idle") {
		Audio::Play((e.d.flags & 1) ? "event:/game/03_resort/door_metal_open" : "event:/game/03_resort/door_wood_open", e.fx, e.fy);
		dd.sp.play("open"); game_log("door open");
		if ((float)player.x != e.fx) dd.sp.scx = (float)sgn((float)player.x - e.fx);
	} else if (dd.sp.currentId == "close") dd.sp.play("close", true);
}
void doorDraw(const Ent &e, float cx, float cy, bool front) { // Depth 8998: behind the tiles-on-top, in front of the backdrop
	if (front || e.removed || e.aux < 0 || e.aux >= (int)doors.size()) return;
	doors[(size_t)e.aux].sp.render(e.fx, e.fy, cx, cy);
}

// ------------------------------------------------------------------ ConditionBlock (Level.cs): an ExitBlock when the condition holds, nothing otherwise
// d.flags = Key / Button / Strawberry, d.tiles = the block's tile box followed by the chars of conditionID ("level:id").
bool conditionBlockHolds(const Ent &e) {
	std::string id; size_t cells = (size_t)(e.d.w / 8) * (size_t)(e.d.h / 8);
	for (size_t k = cells; k < e.d.tiles.size(); k++) id.push_back((char)e.d.tiles[k]);
	size_t c = id.find(':'); if (c == std::string::npos) return false;
	std::string lvl = id.substr(0, c); int gid = atoi(id.c_str() + c + 1);
	for (size_t r = 0; r < map.rooms.size(); r++) {
		if (map.rooms[r].name != lvl) continue;
		for (size_t k = 0; k < map.rooms[r].ents.size(); k++) {
			if (map.rooms[r].ents[k].id != gid) continue;
			if (e.d.flags == 1) { char fl[64]; snprintf(fl, sizeof fl, "dashSwitch_%d_%d", (int)r, (int)k); return sessFlags.count(fl) > 0; } // Session.GetFlag(DashSwitch.GetFlagName(id))
			for (auto &g : goneEnts) if (g.first == (int)r && g.second == (int)k) return true; // Key: Session.DoNotLoad / Strawberry: Session.Strawberries (a collected berry is DoNotLoad too)
			return false;
		}
	}
	return false;
}
