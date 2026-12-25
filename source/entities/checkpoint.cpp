// ------------------------------------------------------------------ Checkpoint / CheckpointBlockerTrigger (Celeste/Checkpoint.cs, CheckpointBlockerTrigger.cs)
// Checkpoint (Depth 9990): on its first update with the player present (and no transition running) it records the room with SaveData.SetCheckpoint unless the player stands in a
// CheckpointBlockerTrigger (the trigger has no behaviour of its own: it is only this collision test), then plays the turn-on animation. d.tiles = the `bg` attribute chars.
// SetCheckpoint persists through checkpoints.cpp (Profile::ckpt) and Level.AutoSave is profileSave; ckptSeen only covers a room outside the AreaData table.
#include "game_internal.h"
std::set<std::string> ckptSeen[32]; // SaveData.Checkpoints per mapIndex
std::deque<CkData> ckpts;
static void ckptTurnOn(CkData &c, bool animate) { // TurnOn
	c.flashOn = true; c.flash.play("flash", true);
	c.lit = true; c.lightA = 0.f; c.bloomA = 0.f; c.lightS = 16.f; c.lightE = 32.f; // Add(light = VertexLight(White, 0, 16, 32)), Add(bloom = BloomPoint(0, 16)), both at (0, -8)
	if (animate) { c.sp.play("turnOn"); c.easeState = 1; c.fade = 1.f; } // Add(new Coroutine(EaseLightsOn())): first step on the next update
	else { c.fade = 0.5f; c.sp.play("on"); c.lightA = 0.8f; c.bloomA = 0.5f; }
}
void checkpointLoad(Ent &e) { // Added
	e.w = e.h = 0; e.collidable = false; e.fx = (float)e.d.x; e.fy = (float)e.d.y; e.counter = 0;
	ckpts.emplace_back(); CkData &c = ckpts.back(); e.aux = (int)ckpts.size() - 1;
	std::string bgName = entString(e.d);
	char nm[96]; snprintf(nm, sizeof nm, "objects/checkpoint/bg/%s", bgName.empty() ? std::to_string(atoi(mapNames[mapIndex])).c_str() : bgName.c_str());
	c.bg = findSub(nm); // GFX.Game.Has(...): no image when the atlas lacks it
	c.sp.create("checkpoint_highlight"); c.sp.play("off");
	c.flash.create("checkpoint_flash");
	if (hasCheckpoint(mapIndex, map.rooms[curRoom].name.c_str()) || ckptSeen[mapIndex & 31].count(map.rooms[curRoom].name)) { e.counter = 1; ckptTurnOn(c, false); } // SaveData.HasCheckpoint -> TurnOn(animate: false) (sets triggered)
}
void checkpointUpdate(int i) {
	Ent &e = ents[i]; if (e.aux < 0 || e.aux >= (int)ckpts.size()) return;
	CkData &c = ckpts[(size_t)e.aux];
	if (!e.counter && !player.dead && !trans.active) {
		bool blocked = false; // entity.CollideCheck<CheckpointBlockerTrigger>()
		for (const Ent &b : ents) if (b.type == E_CPBLOCKTRIG && !b.removed && overlap(player.left(), player.top(), player.right(), player.bottom(), b.d.x, b.d.y, b.d.x + b.d.w, b.d.y + b.d.h)) { blocked = true; break; }
		if (!blocked && (setCheckpoint(mapIndex, map.rooms[curRoom].name.c_str()) || (ckptIndex(mapIndex, map.rooms[curRoom].name.c_str()) < 0 && ckptSeen[mapIndex & 31].insert(map.rooms[curRoom].name).second))) { profileSave(); /* Level.AutoSave */ ckptTurnOn(c, true); game_log("checkpoint %s", map.rooms[curRoom].name.c_str()); }
		e.counter = 1; // triggered = true
	}
	if (c.easeState == 1) { c.easeState = 2; c.easeP = 0.f; } else if (c.easeState == 2) c.easeP += DT * 0.5f; // EaseLightsOn: for (p = 0; p < 1; p += DeltaTime * 0.5)
	if (c.easeState == 2) {
		if (c.easeP < 1.f) {
			float num = easeBigBackOut(c.easeP), yoyo = c.easeP <= 0.5f ? c.easeP * 2.f : 1.f - (c.easeP - 0.5f) * 2.f; // Calc.YoYo
			c.lightA = 0.8f * num; c.lightS = (float)(int)(16.f + yoyo * 8.f); c.lightE = (float)(int)(32.f + yoyo * 16.f); c.bloomA = 0.5f * num;
		} else c.easeState = 0;
	}
	if (e.counter && c.sp.currentId == "on") { c.sine += DT * 2.f; c.fade = approach(c.fade, 0.5f, DT); }
	c.sp.update(DT); if (c.flashOn) c.flash.update(DT);
}
void checkpointDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || e.aux < 0 || e.aux >= (int)ckpts.size()) return;
	CkData &c = ckpts[(size_t)e.aux];
	if (c.bg >= 0) drawSub(c.bg, floorf(e.fx - cx), floorf(e.fy - cy), subs[c.bg].w * 0.5f, (float)subs[c.bg].h); // image.JustifyOrigin(0.5, 1)
	float a = 1.f;
	if (e.counter && c.sp.currentId == "on") a = (0.5f + ((float)(1.0 + sin((double)c.sine)) / 2.f) * 0.5f) * c.fade; // Update: sprite.Color = White * (0.5 + num * 0.5) * fade
	else if (c.sp.currentId == "on") a = 0.5f;
	if (c.lit) { if (e.visible) lightingAdd(e.fx, e.fy - 8.f, 0xFFFFFFFFu, c.lightA, c.lightS, c.lightE); bloomAdd(e.fx, e.fy - 8.f, c.bloomA, 16.f); }
	c.sp.render(e.fx, e.fy, cx, cy, 0, a);
	if (c.flashOn) c.flash.render(e.fx, e.fy, cx, cy, 0, 0.6f); // flash.Color = White * 0.6
}

void roomObjectsClear() { doors.clear(); ckpts.clear(); } // called by loadRoomEntities (the entities' sprite pools belong to the room)
