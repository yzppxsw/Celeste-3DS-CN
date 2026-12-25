// entities/render_pickups.cpp - presentation of Booster, FlyFeather and Cloud through their Sprites.xml sprites (audit batch 2: "animated pickups", G3).
// Included from objects.cpp right after entities/render_special_blocks.cpp. The logic halves of the three classes live in objects.cpp / core/player_states.cpp (flags and timers only); everything here
// is the Render / Added / Update presentation code of Booster.cs, FlyFeather.cs and Cloud.cs, driven once per unfrozen frame by the entity's logic state
// (the class' own events are detected as transitions of that state: OnPlayer / PlayerBoosted / PlayerReleased / Respawn, Respawn / Collect, boost / return / fade / spawn).
// Not ported: the Booster/FlyFeather MirrorReflection component, rumble.
#include "game_internal.h"

 // game.cpp
static const float AD_PI = 3.14159265358979f;
// Monocle Wiggler as two floats {Counter, sineCounter} (Wiggler.Create(duration, frequency); Value = cos(sineCounter) * Counter)
static void awStart(float *w, bool startZero) { w[0] = 1.f; w[1] = startZero ? AD_PI / 2.f : 0.f; }
static float awUpdate(float *w, float dur, float freq) { if (w[0] <= 0.f) return 0.f; w[1] += AD_PI * 2.f * freq * DT; w[0] -= DT / dur; if (w[0] <= 0.f) w[0] = 0.f; return cosf(w[1]) * w[0]; }
// Calc.Approach(Vector2, Vector2, maxMove)
static void adVecApproach(float &x, float &y, float tx, float ty, float maxMove) {
	float dx = tx - x, dy = ty - y, len = sqrtf(dx * dx + dy * dy);
	if (len <= maxMove || len == 0.f) { x = tx; y = ty; return; }
	x += dx / len * maxMove; y += dy / len * maxMove;
}
static int adTexSub(const char *name, int &cache) { if (cache == -2) cache = findSub(name); return cache; }
static void adTexDraw(int s, float x, float y, float alpha) { if (s < 0) return; plat_alpha = alpha; drawSub(s, floorf(x), floorf(y), subs[(size_t)s].w / 2.0f, subs[(size_t)s].h / 2.0f); plat_alpha = 1; }

// ---- Booster (Depth -8500). v[0..1] sprite wiggler (0.5, 4), flags: mark = last BoostingPlayer, mark2 = last "respawning", f0 = last cannotUseTimer, flagA = sprite hidden, flagB = outline visible
void boosterDraw(const Ent &e, float cx, float cy) {
	bool red = e.d.flags & 1; int idx = (int)(&e - &ents[0]);
	if (e.visible) lightingAdd(e.fx, e.fy, 0xFFFFFFFFu, 1.f, 16.f, 32.f); // VertexLight(White, 1, 16, 32)
	bloomAdd(e.fx, e.fy, 0.1f, 16.f);                                   // BloomPoint(0.1, 16)
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake(red ? "boosterRed" : "booster", "loop")); a.mark = 0; a.mark2 = e.timer > 0 ? 1 : 0; a.f0 = e.timer2; a.flagA = false; a.flagB = false; }
	Sprite &s = a.spr[0];
	if (!s.data) { // an old romfs without the sprite ids: the single frame
		if (e.timer > 0) return;
		static int sb = -2, sr = -2; int t = (e.d.flags & 1) ? adTexSub("objects/booster/boosterRed00", sr) : adTexSub("objects/booster/booster00", sb);
		adTexDraw(t, e.fx - cx, e.fy - cy, 1.f); return;
	}
	if (adTick(a)) {
		bool flag = e.flag, resp = e.timer > 0;
		bool pOnLeft = player.facing == -1; // Facings.Left
		auto flip = [&](bool left) { s.scx = (left ? -1.f : 1.f) * fabsf(s.scx); };
		if (e.timer2 > a.f0 + 0.3f) { // OnPlayer: wiggler.Start(); sprite.Play("inside"); sprite.FlipX = player.Facing == Left
			awStart(&a.v[0], false); s.play("inside"); flip(pOnLeft);
		}
		a.f0 = e.timer2;
		if (flag && !a.mark) { // PlayerBoosted: sprite.Play("spin"); FlipX; outline.Visible = true; wiggler.Start()
			s.play("spin"); flip(pOnLeft); a.flagB = true; awStart(&a.v[0], false);
		}
		if (!flag && a.mark) { // PlayerReleased: sprite.Play("pop"); wiggler.Stop(); (and Visible = false when the player is entering the next booster, State == 4)
			s.play("pop"); a.v[0] = 0.f; if (player.state == StBoost) a.flagA = true;
		}
		if (!resp && a.mark2) { // Respawn: Position = 0, Play("loop", restart), wiggler.Start(), Visible, outline hidden
			s.px = s.py = 0; s.play("loop", true); awStart(&a.v[0], false); a.flagA = false; a.flagB = false;
		}
		a.mark = flag ? 1 : 0; a.mark2 = resp ? 1 : 0;
		float pcx = (float)player.x, pcy = player.centerY() - 2.f; // player.Center + playerOffset
		bool touching = !player.dead && rectCircle((float)player.left(), (float)player.top(), (float)player.right(), (float)player.bottom(), e.fx, e.fy + 2, 10);
		if (flag) { s.px = pcx - e.fx; s.py = pcy - e.fy; } // BoostRoutine: sprite.RenderPosition = player.Center + playerOffset
		else if (!resp) adVecApproach(s.px, s.py, touching ? pcx - e.fx : 0.f, touching ? pcy - e.fy : 0.f, 80.f * DT); // Update: the sprite is drawn towards a touching player
		if (s.currentId == "inside" && !flag && !touching) s.play("loop");
		float w = awUpdate(&a.v[0], 0.5f, 4.f); if (a.v[0] > 0.f || w != 0.f) s.scx = (s.scx < 0 ? -1.f : 1.f) * (1.f + w * 0.25f), s.scy = 1.f + w * 0.25f; // wiggler: sprite.Scale = One * (1 + f * 0.25)
		s.update();
	}
	if (a.flagB) { static int so = -2; adTexDraw(adTexSub("objects/booster/outline", so), e.fx - cx, e.fy - cy, 0.75f); } // the outline entity (Depth 8999), Color.White * 0.75
	if (a.flagA) return;
	float opx = s.px, opy = s.py; s.px = floorf(s.px); s.py = floorf(s.py); // Render: sprite.Position = position.Floor()
	if (s.currentId != "pop") adSprOutline(s, e.fx, e.fy, cx, cy); // sprite.DrawOutline() (not while popping)
	s.render(e.fx, e.fy, cx, cy);
	s.px = opx; s.py = opy;
}

// ---- FlyFeather (Depth 0). v[0..1] wiggler(1, 4), v[2..3] shield radius wiggler (0.5, 4), v[4..5] moveWiggle (0.8, 2, StartZero), v[6] SineWave counter (0.6 Hz), v[7..8] moveWiggleDir
// mark = last collidable (Respawn), flagB = bounced once (moveWiggleDir valid)
void featherBounceHook(int i, float pcx, float pcy) { // OnPlayer, shielded and not dash attacking: moveWiggle.Start(); shieldRadiusWiggle.Start(); moveWiggleDir = (Center - player.Center).SafeNormalize(UnitY)
	Ent &e = ents[(size_t)i]; AdState &a = adGet(e);
	awStart(&a.v[4], true); awStart(&a.v[2], false);
	float dx = (float)e.x - pcx, dy = (float)e.y - pcy, l = sqrtf(dx * dx + dy * dy);
	if (l > 0.f) { a.v[7] = dx / l; a.v[8] = dy / l; } else { a.v[7] = 0.f; a.v[8] = 1.f; }
}
void featherDraw(const Ent &e, float cx, float cy) {
	bool shielded = e.d.flags & 1; float x = (float)e.x, y = (float)e.y;
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { a.spr.push_back(adMake("flyFeather", "loop")); a.mark = e.collidable ? 1 : 0; a.v[6] = (float)((e.entIdx * 2654435761u) % 6283u) / 1000.f * 2.f; a.v[8] = 1.f; } // SineWave.Randomize (Counter = Random * 4 PI; the Calc.Random draw is not reproduced)
	Sprite &s = a.spr[0];
	if (!s.data) { // an old romfs without the sprite id: the single frame
		if (!e.collidable) return;
		static int sf = -2; int t = adTexSub("objects/flyFeather/idle00", sf); adTexDraw(t, x - cx, y - cy, 1.f); return;
	}
	if (adTick(a)) {
		bool col = e.collidable;
		if (col && !a.mark) awStart(&a.v[0], false); // Respawn: wiggler.Start()
		a.mark = col ? 1 : 0;
		float w = awUpdate(&a.v[0], 1.f, 4.f); s.scx = s.scy = 1.f + w * 0.2f; // sprite.Scale = One * (1 + v * 0.2)
		awUpdate(&a.v[2], 0.5f, 4.f); float mw = awUpdate(&a.v[4], 0.8f, 2.f);
		a.v[6] = fmodf(a.v[6] + AD_PI * 2.f * 0.6f * DT + AD_PI * 8.f, AD_PI * 8.f);
		s.px = a.v[7] * mw * -8.f; s.py = sinf(a.v[6]) * 2.f + a.v[8] * mw * -8.f; // UpdateY: X = 0, Y = sine * 2, += moveWiggleDir * moveWiggle * -8
		s.update();
	}
	if (e.visible) lightingAdd(x, y, 0xFFFFFFFFu, e.lightAlpha, 16.f, 48.f); // VertexLight(White, 1, 16, 48)
	bloomAdd(x, y + sinf(a.v[6]) * 2.f, e.lightAlpha * 0.8f, 20.f);           // BloomPoint(0.5, 20): Y = sine * 2, Alpha = light.Alpha * 0.8
	if (!e.collidable) { static int so = -2; if (!(e.d.flags & 2)) adTexDraw(adTexSub("objects/flyFeather/outline", so), x - cx, y - cy, 1.f); return; } // outline Image (visible until Respawn)
	s.render(x, y, cx, cy);
	if (shielded) { // Draw.Circle(Position + sprite.Position, 10 - shieldRadiusWiggle.Value * 2, White, 3): Monocle's quarter-arc polygon, 3 segments per quadrant
		float r = 10.f - cosf(a.v[3]) * a.v[2] * 2.f, px = x + s.px - cx, py = y + s.py - cy, ux = r, uy = 0.f, vx = 0.f, vy = r;
		for (int k = 1; k <= 3; k++) {
			float ang = (float)k * (AD_PI / 2.f) / 3.f, bx = cosf(ang) * r, by = sinf(ang) * r, wx = -by, wy = bx;
			drawLine(px + ux, py + uy, px + bx, py + by, 0xFFFFFFFFu); drawLine(px - ux, py - uy, px - bx, py - by, 0xFFFFFFFFu);
			drawLine(px + vx, py + vy, px + wx, py + wy, 0xFFFFFFFFu); drawLine(px - vx, py - vy, px - wx, py - wy, 0xFFFFFFFFu);
			ux = bx; uy = by; vx = wx; vy = wy;
		}
	}
}

// ---- Cloud (JumpThru, Depth -60). Sprite "cloud" / "cloudFragile" (+ "Remix" outside Normal mode), Origin = (Width / 2, 8). v[0..1] wiggler (0.3, 4), v[2..3] scale, v[4] timer
// mark = last waiting, mark2 = last returning, f0 = last collidable, f1 = last respawnTimer > 0, flagA = spawn wiggle done
void cloudDraw(const Ent &e, float cx, float cy) {
	bool fragile = e.d.flags & 1; bool remix = mapNames[mapIndex][1] != '-';
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) { char id[32]; snprintf(id, sizeof id, "%s%s", fragile ? "cloudFragile" : "cloud", remix ? "Remix" : ""); a.spr.push_back(adMake(id, "idle")); a.mark = 1; a.mark2 = 0; a.f0 = e.collidable ? 1.f : 0.f; a.f1 = e.timer > 0 ? 1.f : 0.f; a.v[2] = a.v[3] = 1.f; a.v[4] = (float)((e.entIdx * 2654435761u) % 4000u) / 1000.f; } // timer = Random * 4 (the draw is not reproduced)
	Sprite &s = a.spr[0];
	if (!s.data) { // an old romfs without the sprite ids
		if (!e.collidable) return;
		int t = texSub[fragile ? T_CLOUDFRAG : T_CLOUD];
		if (t >= 0) drawSub(t, (float)e.d.x - cx, (float)e.y - cy, subs[(size_t)t].w / 2.0f, 8);
		return;
	}
	if (adTick(a)) {
		bool waiting = e.flag, returning = e.counter == 1, col = e.collidable, resp = e.timer > 0;
		if (a.mark && !waiting) { a.v[2] = 1.3f; a.v[3] = 0.7f; } // boosted: scale = (1.3, 0.7)
		if (!a.mark2 && returning) { a.v[2] = 0.7f; a.v[3] = 1.3f; } // returning: scale = (0.7, 1.3)
		if (a.f1 > 0.5f && !resp) { a.v[2] = a.v[3] = 1.f; s.play("spawn"); a.flagA = false; } // respawn: scale = One, sprite.Play("spawn")
		if (a.f0 > 0.5f && !col) s.play("fade"); // Collidable = false; sprite.Play("fade")
		a.mark = waiting ? 1 : 0; a.mark2 = returning ? 1 : 0; a.f0 = col ? 1.f : 0.f; a.f1 = resp ? 1.f : 0.f;
		a.v[2] = approach(a.v[2], 1.f, DT); a.v[3] = approach(a.v[3], 1.f, DT);
		a.v[4] += DT;
		if (playerRidingJumpThru(e)) s.px = s.py = 0.f; else adVecApproach(s.px, s.py, 0.f, sinf(a.v[4] * 2.f), DT * 4.f);
		s.update();
		if (!a.flagA && s.currentId == "spawn" && s.frame == 6) { a.flagA = true; awStart(&a.v[0], false); } // OnFrameChange: spawn frame 6 -> wiggler.Start()
		awUpdate(&a.v[0], 0.3f, 4.f);
	}
	int sub = s.curSub(); if (sub < 0) return;
	float wig = 1.f + 0.1f * (a.v[0] > 0.f ? cosf(a.v[1]) * a.v[0] : 0.f);
	drawSub(sub, floorf((float)e.d.x + s.px - cx), floorf((float)e.y + s.py - cy), subs[(size_t)sub].w / 2.0f, 8.f, a.v[2] * wig, a.v[3] * wig);
}

// ---- TempleMirror (Depth 9500, TempleMirror.cs): the 05070e fill inset by 3, plus the Frame entity (Depth 8995): scenery/templemirror cut into 8x8 pieces (corners, edges).
// Not ported: the MirrorSurface component (surface.ReflectionOffset = reflectX / reflectY and its OnRender mask): the reflection render targets (MirrorSurfaces: GameplayBuffers.MirrorSources /
// MirrorMasks, 384x244) are not ported, so the glass shows the fill only (ROADMAP: MirrorSurface).
void templeMirrorDraw(const Ent &e, float cx, float cy, int part) { // part 0: the fill (Depth 9500); part 1: the Frame (8995, above the MirrorSurfaces reflection at 9490)
	static int tex = -2; if (tex == -2) tex = findSub("scenery/templemirror");
	float x = (float)e.x - cx, y = (float)e.y - cy, w = (float)e.w, h = (float)e.h;
	if (part != 1) rect(x + 3.f, y + 3.f, w - 6.f, h - 6.f, 0x05070EFFu);
	if (part == 0 || tex < 0) return;
	auto piece = [&](int qx, int qy, float dx, float dy) { spPart(tex, qx * 8, qy * 8, 8, 8, floorf(x + dx), floorf(y + dy), 0); };
	piece(0, 0, 0.f, 0.f); piece(2, 0, w - 8.f, 0.f); piece(0, 2, 0.f, h - 8.f); piece(2, 2, w - 8.f, h - 8.f);
	for (int i = 1; (float)i < w / 8.f - 1.f; i++) { piece(1, 0, (float)(i * 8), 0.f); piece(1, 2, (float)(i * 8), h - 8.f); }
	for (int j = 1; (float)j < h / 8.f - 1.f; j++) { piece(0, 1, 0.f, (float)(j * 8)); piece(2, 1, w - 8.f, (float)(j * 8)); }
}
