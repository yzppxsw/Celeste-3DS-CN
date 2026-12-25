// breakerbox.cpp - Celeste/LightningBreakerBox.cs and the Lightning.PulseRoutine / RemoveRoutine / SetPulseValue / SetBreakValue / Shatter statics of Lightning.cs (Farewell).
// The box is a 32x32 Solid ("lightningBlock" entity) hit twice with a dash: the first hit shakes it, pulses the lightning (PulseRoutine) and later opens it; the second
// Breaks it: rumble (RumbleTrigger.ManuallyTrigger(center x, 1.2)), disable_lightning flag, music, RemoveRoutine (every block in view shatters, the off-screen ones vanish) and RemoveSelf.
// d.flags: flipX | flag << 1 | music_session << 2 | (music_progress + 1) << 3; d.tiles = the `music` handle chars.
// Not ported: the ambience stop, Input.Rumble, the exact SoundSource of the first-hit sfx
// (the sfx plays once and cannot be stopped by the second hit), CustomBloom.
#include "game_internal.h"

// ---- Lightning.PulseRoutine / RemoveRoutine as step functions: one call per coroutine resume (a `yield return null` ends the step)
static void lgSetPulse(float t) { lvBloomStrength = 1.f + (1.2f - 1.f) * t; lr.fade = t * 0.2f; glitchValue = 0.075f * t; }  // SetPulseValue (Glitch.Value = Lerp(0, 0.075, t))
static void lgSetBreak(float t) { lvBloomStrength = 1.f + (1.5f - 1.f) * t; lr.fade = t * 0.6f; glitchValue = 0.15f * t; }  // SetBreakValue (Glitch.Value = Lerp(0, 0.15, t))
static void lgPulseStep(LgPulse &p) {
	if (p.done) return;
	if (p.phase == 0) { if (p.t < 1.f) { lgSetPulse(p.t); p.t += DT * 8.f; return; } p.phase = 1; p.t = 1.f; }
	if (p.t > 0.f) { lgSetPulse(p.t); p.t -= DT * 8.f; return; }
	lgSetPulse(0.f); p.done = true;
}
static void lgShatter(const Ent &e) { // Lightning.Shatter
	for (int i = 4; (float)i < lgW(e); i += 8) for (int j = 4; (float)j < lgH(e); j += 8) pEmitN(PS_FG, PT_Lightning_P_Shatter, 1, e.fx + 1.f + (float)i, e.fy + 1.f + (float)j, 3.f, 3.f);
}
static void lgRemoveStep(LgRemove &r) {
	if (r.done) return;
	if (r.phase == 0) { // the part before the first yield: disappearing = true; the blocks outside the camera go now
		for (size_t k = 0; k < ents.size(); k++) {
			Ent &e = ents[k]; if (e.type != E_LIGHTNING || e.removed) continue;
			lgd[e.aux].disappearing = true;
			if (lgRight(e) < camX || lgBottom(e) < camY || e.fx + 1.f > camX + 320.f || e.fy + 1.f > camY + 180.f) { e.removed = true; e.collidable = false; }
			else r.blocks.push_back((int)k);
		}
		lightningAmbienceStop(); lr.updateSeeds = false; r.phase = 1; r.t = 0.f; // LightningRenderer.StopAmbience(); UpdateSeeds = false
	}
	if (r.phase == 1) { if (r.t < 1.f) { lgSetBreak(r.t); r.t += DT * 4.f; return; } lgSetBreak(1.f); levelShake(); for (int k = (int)r.blocks.size() - 1; k >= 0; k--) lgShatter(ents[(size_t)r.blocks[(size_t)k]]); r.phase = 2; r.t = 0.f; }
	if (r.phase == 2) { if (r.t < 1.f) { lgSetBreak(1.f - r.t); r.t += DT * 8.f; return; } lgSetBreak(0.f); for (int b : r.blocks) { ents[(size_t)b].removed = true; ents[(size_t)b].collidable = false; } r.done = true; }
}

// ---- LightningBreakerBox
std::deque<BreakerData> breakerData;
void clearBreaker() { breakerData.clear(); }
void breakerLoad(Ent &e) {
	const EntData &d = e.d; BreakerData b;
	b.flip = d.flags & 1; b.flag = (d.flags >> 1) & 1; b.musicSession = (d.flags >> 2) & 1; b.musicProgress = (int)(d.flags >> 3) - 1; b.music = entString(d);
	if (b.flag && hasFlag("disable_lightning")) { e.removed = true; return; } // Added: RemoveSelf
	e.w = e.h = 32; e.fx = (float)d.x; e.fy = (float)d.y; e.x = d.x; e.y = d.y; e.collidable = true;
	b.startX = (float)d.x; b.startY = (float)d.y;
	b.sprite.create("breakerBox"); b.sprite.px = 16.f; b.sprite.py = 16.f;
	b.bounce.init(1.f, 0.5f); b.bounce.StartZero = false; // Wiggler.Create(1, 0.5), StartZero = false
	auto spikeAt = [&](int dx, int dy) { for (const Ent &s : ents) if (!s.removed && (s.type == E_SPIKEU || s.type == E_SPIKED || s.type == E_SPIKEL || s.type == E_SPIKER) && overlap(e.x + dx, e.y + dy, e.x + 32 + dx, e.y + 32 + dy, s.x, s.y, s.x + s.w, s.y + s.h)) return true; return false; }; // Awake: CollideCheck<Spikes>(Position -/+ 1)
	b.spikesU = spikeAt(0, -1); b.spikesD = spikeAt(0, 1); b.spikesL = spikeAt(-1, 0); b.spikesR = spikeAt(1, 0);
	e.aux = (int)breakerData.size(); breakerData.push_back(b);
}
static void breakerSmash(const Ent &e, float dx, float dy) { // SmashParticles(dir)
	float dir, px, py, rx, ry; int num;
	if (dx == 1.f) { dir = 0.f; px = (float)e.x + 32.f - 12.f; py = (float)e.y + 16.f; rx = 0.f; ry = (32.f - 6.f) * 0.5f; num = (int)(32.f / 8.f) * 4; }
	else if (dx == -1.f) { dir = PC_PI; px = (float)e.x + 12.f; py = (float)e.y + 16.f; rx = 0.f; ry = (32.f - 6.f) * 0.5f; num = (int)(32.f / 8.f) * 4; }
	else if (dy == 1.f) { dir = PC_PI / 2.f; px = (float)e.x + 16.f; py = (float)e.y + 32.f - 12.f; rx = (32.f - 6.f) * 0.5f; ry = 0.f; num = (int)(32.f / 8.f) * 4; }
	else { dir = -PC_PI / 2.f; px = (float)e.x + 16.f; py = (float)e.y + 12.f; rx = (32.f - 6.f) * 0.5f; ry = 0.f; num = (int)(32.f / 8.f) * 4; }
	pEmitNDir(PS_MID, PT_LightningBreakerBox_P_Smash, num + 2, px, py, rx, ry, dir);
}
static void breakerBreak(Ent &e) { // LightningBreakerBox.Break
	BreakerData &b = breakerData[e.aux];
	rumbleManual((float)e.x + 16.f, 1.2f); // RumbleTrigger.ManuallyTrigger(Center.X, 1.2)
	b.shakeCounter = 0.f; b.shakerOn = false; b.shakeX = b.shakeY = 0.f;
	b.sprite.play("break"); e.collidable = false;
	for (Ent &s : ents) if (s.attached == (int)(&e - &ents[0]) && !s.removed) s.collidable = false; // DestroyStaticMovers
	if (b.flag) sessFlags.insert("disable_lightning");
	flingBirdLightningRemoved(); // FlingBird.LightningRemoved
	if (b.musicSession) {
		if (!b.music.empty()) sessAudio.Music.SetEvent(sfxEventByHandle(b.music.c_str()));
		if (b.musicProgress >= 0) sessAudio.Music.SetProgress(b.musicProgress);
		sessAudio.Apply();
	} else {
		if (!b.music.empty()) Audio::SetMusic(sfxEventByHandle(b.music.c_str()), false);
		if (b.musicProgress >= 0) Audio::SetMusicParam("progress", (float)b.musicProgress);
	}
	b.pulseOn = false; b.removeOn = true; b.remove = LgRemove(); b.breaking = true; // pulseRoutine.Active = false; Add(new Coroutine(Lightning.RemoveRoutine(level, RemoveSelf)))
}
// OnDashCollide = Dashed: true = DashCollisionResults.Rebound, false = NormalCollision
bool breakerDashed(int i, int dx, int dy) {
	Ent &e = ents[i]; BreakerData &b = breakerData[e.aux];
	if (dx == 1 && b.spikesL) return false;
	if (dx == -1 && b.spikesR) return false;
	if (dy == 1 && b.spikesU) return false;
	if (dy == -1 && b.spikesD) return false;
	levelDirectionalShake((float)dx, (float)dy);
	b.sprite.scx = 1.f + fabsf((float)dy) * 0.4f - fabsf((float)dx) * 0.4f; b.sprite.scy = 1.f + fabsf((float)dx) * 0.4f - fabsf((float)dy) * 0.4f;
	b.health--;
	if (b.health > 0) {
		Audio::Play("event:/new_content/game/10_farewell/fusebox_hit_1", (float)e.x, (float)e.y);
		celesteFreeze(0.1f); b.shakeCounter = 0.2f; b.shakerOn = true; b.bdx = (float)dx; b.bdy = (float)dy;
		b.bounce.start(); b.smashParticles = true;
		b.pulse = LgPulse(); b.pulseOn = true; // Pulse()
	} else {
		Audio::Play("event:/new_content/game/10_farewell/fusebox_hit_2", (float)e.x, (float)e.y);
		celesteFreeze(0.2f); player.refillDash(); breakerBreak(e);
		breakerSmash(e, -(float)dy, (float)dx); breakerSmash(e, (float)dy, -(float)dx); // SmashParticles(dir.Perpendicular()), SmashParticles(-dir.Perpendicular())
	}
	return true;
}
void breakerUpdate(int i) {
	Ent &e = ents[i]; BreakerData &b = breakerData[e.aux];
	// Solid.Update: components run after Update (the bounce Wiggler, the SineWave, the Shaker, the Sprite and the coroutines)
	if (b.makeSparks && sceneOnInterval(0.03f)) pEmitN(PS_FG, PT_LightningBreakerBox_P_Sparks, 1, (float)e.x + 16.f, (float)e.y + 16.f, 12.f, 12.f);
	if (b.shakeCounter > 0.f) {
		b.shakeCounter -= DT;
		if (b.shakeCounter <= 0.f) { b.shakerOn = false; b.shakeX = b.shakeY = 0.f; b.sprite.scx = b.sprite.scy = 1.2f; b.sprite.play("open"); }
	}
	if (e.collidable) {
		bool rider = bbPlayerAt(e, 0, -1) && player.onGround;
		b.sink = approach(b.sink, rider ? 1.f : 0.f, 2.f * DT);
		b.sineRate = 1.f + (0.5f - 1.f) * b.sink;
		float sine = sinf(b.sineCounter);
		float vx = b.startX, vy = b.startY + b.sink * 6.f + sine * (4.f + (2.f - 4.f) * b.sink);
		vx += b.bounce.Value * b.bdx * 12.f; vy += b.bounce.Value * b.bdy * 12.f;
		bbMoveTo(i, vx, vy, 0.f, 0.f); // MoveToX, MoveToY
		if (b.smashParticles) { b.smashParticles = false; breakerSmash(e, -b.bdy, b.bdx); breakerSmash(e, b.bdy, -b.bdx); }
	}
	b.sprite.scx = approach(b.sprite.scx, 1.f, DT * 4.f); b.sprite.scy = approach(b.sprite.scy, 1.f, DT * 4.f);
	// components
	if (b.bounce.Active) b.bounce.update();
	b.sineCounter = fmodf(b.sineCounter + PC_PI * 2.f * 0.5f * b.sineRate * DT, PC_PI * 8.f); // SineWave(0.5f).Update
	if (b.shakerOn && sceneOnInterval(0.05f)) { b.shakeX = (float)(lgRandInt(0, 3) - 1); b.shakeY = (float)(lgRandInt(0, 3) - 1); }
	b.sprite.update();
	if (!b.sprite.lastFrameEv.empty()) { // OnLastFrame
		if (b.sprite.lastFrameEv == "break") b.visible = false; else if (b.sprite.lastFrameEv == "open") b.makeSparks = true;
		b.sprite.lastFrameEv.clear();
	}
	if (b.pulseOn) { lgPulseStep(b.pulse); if (b.pulse.done) b.pulseOn = false; }
	if (b.removeOn) { lgRemoveStep(b.remove); if (b.remove.done) { b.removeOn = false; e.removed = true; e.collidable = false; } }
}
void breakerDraw(const Ent &e, float cx, float cy) {
	const BreakerData &b = breakerData[e.aux]; if (!b.visible) return;
	Sprite s = b.sprite; s.px += b.shakeX; s.py += b.shakeY; if (b.flip) s.scx = -s.scx; // Render: sprite.Position += shaker.Value; FlipX
	s.render((float)e.x, (float)e.y, cx, cy);
}
