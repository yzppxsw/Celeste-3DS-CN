// rumble.cpp - Celeste/RumbleTrigger.cs and Celeste/CrumbleWallOnRumble.cs (Farewell).
// CrumbleWallOnRumble: a Solid (tile box tiletype 'm' by default, or the blend-in overlay) that Break()s when a RumbleTrigger quakes: sfx, Collidable off,
// a Debris per 8x8 cell that is not overlapping another Solid (BlastFrom TopCenter), Session.DoNotLoad when persistent, RemoveSelf. It removes itself at Awake when it overlaps the Player.
// RumbleTrigger: a Trigger with the x range of its two nodes (d.tiles = the nodes as int16 pairs). Awake gathers the crumble walls whose X is inside [left, right] (removing them when a
// persistent trigger already ran: Session flag), hides the crack decals of that range; OnEnter (or ManuallyTrigger) runs RumbleRoutine: wait `delay`, rumble = 1, quake_onset, show the cracks,
// Break() every wall 0.05 s apart. rumble decays 0.7 / s.
// Not ported: the DisplacementRenderHook (RenderDisplacement: the sine ripple of the displacement buffer while `rumble` > 0) and Input.Rumble; the wall order is a random shuffle
// (Calc.Random.Chance sort: the original comparator is not a stable order either).
// d.flags: CrumbleWallOnRumble persistent | blendin << 1; RumbleTrigger manualTrigger | persistent << 1.
#include "game_internal.h"

std::deque<RumbleData> rumbleData;
void clearRumble() { rumbleData.clear(); }

void rumbleLoad(Ent &e) {
	const EntData &d = e.d; e.w = d.w; e.h = d.h; e.fx = (float)d.x; e.fy = (float)d.y;
	if (e.type == E_CRUMBLEWALL) { e.collidable = true; return; }
	RumbleData r; r.manual = d.flags & 1; r.persistent = (d.flags >> 1) & 1;
	if (d.tiles.size() >= 8) { float a = (float)(int32_t)((uint32_t)d.tiles[0] | ((uint32_t)d.tiles[1] << 16)), b = (float)(int32_t)((uint32_t)d.tiles[4] | ((uint32_t)d.tiles[5] << 16)); r.left = fminf(a, b); r.right = fmaxf(a, b); } // nodes[0].X / nodes[1].X (int32 pairs)
	char k[48]; snprintf(k, sizeof k, "rumble_%d_%d", e.roomIdx, e.entIdx); r.flagKey = k; // EntityID.ToString()
	e.aux = (int)rumbleData.size(); rumbleData.push_back(r); e.collidable = false;
}

static void crumbleWallBreak(Ent &e) { // CrumbleWallOnRumble.Break
	if (!e.collidable || e.removed) return;
	Audio::Play("event:/new_content/game/10_farewell/quake_rockbreak", (float)e.x, (float)e.y);
	e.collidable = false;
	char tt = tileBoxType(e.d.x, e.d.y, 'm');
	for (int i = 0; (float)i < (float)e.w / 8.f; i++)
		for (int j = 0; (float)j < (float)e.h / 8.f; j++)
			if (!solidAny(e.x + i * 8, e.y + j * 8, e.x + i * 8 + 8, e.y + j * 8 + 8)) { DebrisPiece &d = debrisInit((float)(e.x + 4 + i * 8), (float)(e.y + 4 + j * 8), tt); debrisBlastFrom(d, (float)e.x + (float)e.w / 2.f, (float)e.y); }
	if (e.d.flags & 1) goneEnts.push_back({e.roomIdx, e.entIdx}); // Session.DoNotLoad.Add(id)
	e.removed = true;
}

static void rumbleAwake(int i) { // RumbleTrigger.Awake (the room's entities exist now)
	Ent &e = ents[i]; RumbleData &r = rumbleData[e.aux]; r.awake = true;
	bool flag = r.persistent && sessFlags.count(r.flagKey) > 0;
	for (size_t k = 0; k < ents.size(); k++) {
		Ent &c = ents[k]; if (c.type != E_CRUMBLEWALL || c.removed) continue;
		if ((float)c.x >= r.left && (float)c.x <= r.right) { if (flag) { c.removed = true; c.collidable = false; } else r.crumbles.push_back((int)k); }
	}
	if (!flag) {
		for (int lst = 0; lst < 2; lst++) {
			std::vector<Decal> &ds = lst == 0 ? map.rooms[e.roomIdx].bgDecals : map.rooms[e.roomIdx].fgDecals;
			for (size_t k = 0; k < ds.size(); k++) if (subs[ds[k].sub].name.find("crack") != std::string::npos && ds[k].x >= r.left && ds[k].x <= r.right) { ds[k].hide = true; r.decals.push_back({lst, (int)k}); } // Decal.IsCrack
		}
		for (size_t k = r.crumbles.size(); k > 1; k--) std::swap(r.crumbles[k - 1], r.crumbles[(size_t)(prFloat() * (float)k)]); // Sort(Random.Chance(0.5) ? -1 : 1)
	} else { e.removed = true; }
}
static void rumbleInvoke(RumbleData &r, float delay) {
	if (r.started) return;
	r.started = true; if (r.persistent) sessFlags.insert(r.flagKey);
	r.phase = 1; r.wait = delay;
}
void rumbleTriggerEnter(int i) { Ent &e = ents[i]; RumbleData &r = rumbleData[e.aux]; if (!r.manual) rumbleInvoke(r, 0.f); }
void rumbleManual(float x, float delay) { // RumbleTrigger.ManuallyTrigger (LightningBreakerBox.Break)
	for (Ent &e : ents) if (e.type == E_RUMBLETRIG && !e.removed) { RumbleData &r = rumbleData[e.aux]; if (r.manual && x >= r.left && x <= r.right) rumbleInvoke(r, delay); }
}
void rumbleUpdate(int i) {
	Ent &e = ents[i]; RumbleData &r = rumbleData[e.aux];
	if (!r.awake) { rumbleAwake(i); if (e.removed) return; }
	if (r.phase == 1) { // RumbleRoutine: yield return delay (a wait of t is counted down, the code after it runs the frame after it reaches 0)
		if (r.wait > 0.f) r.wait -= DT;
		else {
			r.rumble = 1.f; Audio::Play("event:/new_content/game/10_farewell/quake_onset", (float)e.d.x, (float)e.d.y);
			for (auto &dc : r.decals) (dc.first == 0 ? map.rooms[e.roomIdx].bgDecals : map.rooms[e.roomIdx].fgDecals)[(size_t)dc.second].hide = false;
			r.phase = 2; r.next = 0; r.wait = 0.f;
		}
	} else if (r.phase == 2) {
		if (r.wait > 0.f) r.wait -= DT;
		else if (r.next < (int)r.crumbles.size()) { crumbleWallBreak(ents[r.crumbles[(size_t)r.next++]]); r.wait = 0.05f; }
		else r.phase = 3;
	}
	r.rumble = approach(r.rumble, 0.f, DT * 0.7f);
}
