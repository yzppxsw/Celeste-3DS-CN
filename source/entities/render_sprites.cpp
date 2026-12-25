// entities/render_sprites.cpp - sprite Render halves that replace the flat placeholder rectangles (audit 2026-10-30, batch 2). Included from objects.cpp after entities/render_misc.cpp.
// Same conventions as entities/render_misc.cpp: one AdState per entity, Sprites advance once per unfrozen game frame (adTick).
#include "game_internal.h"

// ---- HeartGem (Depth -2000000): sprite heartgem<mode> ("heartGemGhost" once the heart was collected in an earlier session), "spin" loop, bobbing 2*sin(timer*2).
// counter: 0 idle, 1/2 collecting (the Collect routine's white flash + scale are not drawn; the sprite fast-spins), >= 3 gone. Not ported: BloomPoint, the ScaleWiggler pulse on the loop event, the white overlay.
 // heartgem.cpp: the full HeartGem (pulse, wigglers, white overlay)
void heartDraw(const Ent &e, float cx, float cy, bool front) { hgDraw(e, cx, cy, front); }

// ---- TheoCrystal (Depth 100): sprite theo_crystal (origin 32,42 at Position = bottom centre). The Shatter coroutine plays "shatter" then holds "shattered".
void theoDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || e.removed) return;
	const TheoData &t = thd[e.aux];
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("theo_crystal", "idle"));
	Sprite &s = a.spr[0];
	if (adTick(a)) { if (t.shattering && s.currentId != "shatter" && s.currentId != "shattered" && !s.finished) s.play("shatter"); if (s.finished && s.onFinishId == "shatter") { s.play("shattered", true); s.finished = false; } s.update(); }
	if (e.visible) lightingAdd(t.px, t.py - 5.f, 0xFFFFFFFFu, 1.f, 32.f, 64.f); // VertexLight(Collider.Center, White, 1, 32, 64)
	s.render(floorf(t.px), floorf(t.py), cx, cy);
}

// ---- Seeker.Render: sprite "seeker" at Position, scale.x * facing, scale 1 - 0.3 * scaleWiggler. The animation is chosen from the state (Seeker.cs begin callbacks):
// Idle "idle", Patrol "search", Spotted "spot" -> "spotted", Attack "windUp" -> "attacking", Stunned "takeHit" -> "stunned", Skidding "skid", Regenerate "pulse" then "recover".
// Not ported: the shaker offset, the shockwave child sprite.
void seekerDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || e.removed) return;
	const SeekerData &sd = skd[e.aux];
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("seeker", "idle")); a.mark = -1; }
	Sprite &s = a.spr[0];
	if (adTick(a)) {
		if (sd.state != a.mark) {
			a.mark = sd.state;
			switch (sd.state) {
			case SkIdle: case SkReturned: s.play("idle"); break;
			case SkPatrol: s.play("search"); break;
			case SkSpotted: s.play("spot"); break;
			case SkAttack: s.play("windUp"); break;
			case SkStunned: s.play("takeHit"); break;
			case SkSkidding: s.play("skid"); break;
			case SkRegenerate: s.play("pulse"); break;
			}
		}
		if (sd.state == SkRegenerate && s.currentId == "pulse" && s.lastFrameEv == "pulse") s.play("recover");
		s.lastFrameEv.clear();
		s.update();
	}
	const float sq = 1.f - 0.3f * sd.scaleWiggler.Value;
	s.scx = sd.sclX * sq * (float)sd.facing; s.scy = sd.sclY * sq;
	if (e.visible) lightingAdd((float)e.x, (float)e.y, 0xFFFFFFFFu, 1.f, sd.state == SkRegenerate ? 16.f : 32.f, sd.state == SkRegenerate ? 32.f : 64.f); // Light = VertexLight(White, 1, 32, 64); 16 / 32 between RegenerateBegin and RegenerateEnd
	s.render((float)e.x, (float)e.y, cx, cy);
}

// Seeker.CreateTrail: TrailManager.Add(this, Seeker.TrailColor 99e550, 0.5): Position, the sprite frame, Scale = Sprite.Scale * (1 - 0.3 * scaleWiggler) with X * spriteFacing, depth -200 + 1
void seekerCreateTrail(int i) {
	const Ent &e = ents[(size_t)i]; const SeekerData &sd = skd[(size_t)e.aux];
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("seeker", "idle")); a.mark = -1; }
	const float sq = 1.f - 0.3f * sd.scaleWiggler.Value;
	trailAddSprite(a.spr[0], (float)e.x, (float)e.y, sd.sclX * sq * (float)sd.facing, sd.sclY * sq, 0x99E550FFu, -200 + 1, 0.5f);
}

// ---- Key (Depth -1000000 once held, sprite "key" Justify 0.5): the frame is the port's own keySpriteUpdate counter (e.counter), not a free-running Sprite
// Not ported: the Leader/Follower carry of the key (a held key has no draw), the shimmer / ambience particles.
void keyDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("key", "idle"));
	Sprite &s = a.spr[0];
	if (s.cur && !s.cur->frames.empty()) { s.frame = e.counter % (int)s.cur->frames.size(); s.shown = s.cur->frames[(size_t)s.frame]; }
	if (e.visible) lightingAdd((float)e.x, (float)e.y, 0xFFFFFFFFu, 1.f, 32.f, 48.f); // Key: VertexLight(White, 1, 32, 48)
	s.render((float)e.x, (float)e.y, cx, cy);
}

// ---- BadelineBoost (Depth -1000000): sprite "badelineBoost" (idle / flash / blink), shifted toward the player by ClampedMap(dist, 16, 64, 12, 0) while waiting; hidden while the boost travels (e.flag).
// Not ported: the "stretch" image drawn while travelling, the wiggle pulse, the ambience particles.
void badelineBoostDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || e.flag) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("badelineBoost", "idle"));
	Sprite &s = a.spr[0];
	if (adTick(a)) {
		s.update();
		if (!player.dead) { // Position = Approach(Position, Normalize(player.Center - Position) * ClampedMap(...), 32 * dt)
			V2 pc = playerCenter(); float dx = pc.x - e.fx, dy = pc.y - e.fy, d = sqrtf(dx * dx + dy * dy);
			float want = wcm(d, 16.f, 64.f, 12.f, 0.f), tx = d > 0.f ? dx / d * want : 0.f, ty = d > 0.f ? dy / d * want : 0.f;
			float mx = tx - s.px, my = ty - s.py, md = sqrtf(mx * mx + my * my), step = 32.f * DT;
			if (md <= step) { s.px = tx; s.py = ty; } else { s.px += mx / md * step; s.py += my / md * step; }
		}
	}
	if (e.visible) lightingAdd(e.fx, e.fy, 0xFFFFFFFFu, 0.7f, 12.f, 20.f); bloomAdd(e.fx, e.fy, 0.5f, 12.f); // BadelineBoost light / bloom (visible with the sprite)
	s.render(e.fx, e.fy, cx, cy);
}

// BadelineBoost.BoostRoutine / Skip tween: if (t.Eased < 0.9f && OnInterval(0.03f)) TrailManager.Add(this, Player.TwoDashesHairColor ff6def, 0.5): Position (e.fx, e.fy), the "badelineBoost" sprite frame, depth -1000000 + 1
void badelineBoostTrail(int i) {
	const Ent &e = ents[(size_t)i];
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) a.spr.push_back(adMake("badelineBoost", "idle"));
	trailAddSprite(a.spr[0], e.fx, e.fy, 1.f, 1.f, 0xFF6DEFFFu, -1000000 + 1, 0.5f);
}
