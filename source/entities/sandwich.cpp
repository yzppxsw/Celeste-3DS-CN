// ------------------------------------------------------------------ LavaRect + SandwichLava (Celeste/LavaRect.cs, Celeste/SandwichLava.cs)
// LavaRect: the animated lava / ice slab (surface wave, edge gradient, bubbles), drawn as vertex-coloured triangles through plat_tris (the white texel of the `jn/px` block) and the bubble
// sprites. SandwichLava (Core, the squeeze in 9-Core d-08..d-11): two LavaRects (bottom rising, top hanging) that kill the player, Tags.Persistent across room transitions, Waiting
// until the player passes startX. An instance is not tied to the room entity that created it (the map entity only runs the constructor / Added / Awake logic), the instances live in `slv`.
// RisingLava keeps its (invisible) state-only port.
#include "game_internal.h"
static uint32_t lrRGBA(const float *c) { return ((uint32_t)(c[0] * 255.f + 0.5f) << 24) | ((uint32_t)(c[1] * 255.f + 0.5f) << 16) | ((uint32_t)(c[2] * 255.f + 0.5f) << 8) | 0xFFu; }
void lrRender(const LavaRectC &r, float ex, float ey, float cx, float cy) { // Entity.Position + Position, camera subtracted
	static int px = -2, bub = -2, sb[4] = {-1, -1, -1, -1};
	if (px == -2) { px = findSub("jn/px"); bub = findSub("particles/bubble"); for (int k = 0; k < 4; k++) { char nm[48]; snprintf(nm, sizeof nm, "danger/lava/bubble_a%02d", k); sb[k] = findSub(nm); } }
	float ox = ex + r.px - cx, oy = ey + r.py - cy;
	if (ox + r.width < 0 || ox > VIEW_W || oy + r.height < -64 || oy > VIEW_H + 64) return;
	if (px >= 0) {
		std::vector<PVtx> v; v.reserve(2400); const Sub &s = subs[px];
		r.build(v, (float)s.x + (float)s.w * 0.5f, (float)s.y + (float)s.h * 0.5f);
		for (PVtx &p : v) { p.x += ox; p.y += oy; }
		drawCalls++; plat_tris(s.page, v.data(), (int)v.size());
	}
	if (bub >= 0) {
		const Sub &s = subs[bub]; uint32_t col = lrRGBA(r.surf);
		for (const LavaRectC::Bubble &b : r.bubbles) {
			float x = ox + b.x, y = oy + b.y; if (x < -8 || x > VIEW_W + 8 || y < -8 || y > VIEW_H + 8) continue;
			plat_alpha = b.alpha; drawSub(bub, floorf(x), floorf(y), s.w * 0.5f, s.h * 0.5f, 1, 1, col); plat_alpha = 1.f;
		}
	}
	for (const LavaRectC::SBub &sbub : r.sbubs) {
		if (sbub.x < 0.f) continue;
		int fr = (int)sbub.frame; if (fr > 3 || sb[fr] < 0) continue;
		int num = (int)(sbub.x / (float)r.step); float y = 1.f - r.wave(num, r.width);
		const Sub &s = subs[sb[fr]]; drawSub(sb[fr], floorf(ox + (float)(num * r.step)), floorf(oy + y), s.w * 0.5f, (float)s.h, 1, 1, lrRGBA(r.surf));
	}
}

const float RL_HOT[3][3] = {{1.f, 0.5372549f, 0.2f}, {0.9490196f, 0.3686275f, 0.1607843f}, {0.8156863f, 0.1098039f, 0.0039216f}};   // RisingLava.Hot: ff8933, f25e29, d01c01
const float RL_COLD[3][3] = {{0.2f, 1.f, 0.9058824f}, {0.2980392f, 0.6352941f, 0.9215686f}, {0.0039216f, 0.3176471f, 0.8156863f}};  // RisingLava.Cold: 33ffe7, 4ca2eb, 0151d0

std::deque<SandLava> slv;
static float slCenterY() { return (float)map.rooms[curRoom].bottom() - 10.f; } // SandwichLava.centerY: Level.Bounds.Bottom - 10
void sandwichClear() { for (SandLava &s : slv) s.loopSfx.Stop(); slv.clear(); } // the entities (and their SoundSources) go
static int sandwichCount() { int n = 0; for (const SandLava &s : slv) if (!s.removed) n++; return n; }
void sandwichRoomLoaded() { // SandwichLava ctor + Added + Awake for each map entity of the room just loaded
	for (const Ent &e : ents) {
		if (e.type != E_SANDWICHLAVA || e.removed) continue;
		SandLava n;
		n.startX = (float)e.d.x; n.collidable = true; n.visible = false;
		n.bottom.resize(400.f, 200.f, 4); n.bottom.px = -40.f; n.bottom.py = 0.f; n.bottom.onlyMode = 1; n.bottom.smallWave = 2.f;
		n.top.resize(400.f, 200.f, 4); n.top.px = -40.f; n.top.py = -360.f; n.top.onlyMode = 2; n.top.smallWave = 2.f;
		n.top.bigWave = n.bottom.bigWave = 2.f; n.top.curveAmp = n.bottom.curveAmp = 4.f;
		n.x = (float)map.rooms[curRoom].left() - 10.f; n.y = slCenterY(); n.iceMode = sessCoreMode == 2; // Added
		n.waiting = player.justRespawned || (float)player.x < n.startX;                                        // Awake
		SandLava *other = nullptr; for (SandLava &s : slv) if (!s.removed) { other = &s; break; }
		if (!n.persistent && other) { // list.Count >= 2
			if (!other->leaving) { other->startX = n.startX; other->waiting = true; continue; } // this.RemoveSelf()
		}
		n.persistent = true;
		n.bottom.py += 60.f; n.top.py -= 60.f; // LastIntroType != Respawn (a respawn undoes it in sandwichRespawned)
		slv.push_back(n);
		SandLava &a = slv.back(); a.loopSfx.posX = 170.f; a.loopSfx.ownX = a.x; a.loopSfx.ownY = a.y; a.loopSfx.Play("event:/game/09_core/rising_threat", "room_state", a.iceMode ? 1.f : 0.f); // Awake
	}
}
void sandwichRespawned() { // Awake saw Player.JustRespawned / LastIntroType == Respawn: Waiting, Visible, the rects are not pushed away
	for (SandLava &s : slv) { s.waiting = true; s.visible = true; s.bottom.py -= 60.f; s.top.py += 60.f; }
}
static void sandwichLeave(SandLava &s) { s.leaving = true; s.collidable = false; s.leaveTimer = 2.f; } // Leave(): Collidable = false, Alarm(2) -> RemoveSelf
void sandwichOnOutBegin() { // TransitionListener.OnOutBegin of the persistent lava: remember Y, leave when it is the only one
	int count = sandwichCount();
	for (SandLava &s : slv) if (!s.removed) { s.transitionStartY = s.y; if (s.persistent && count <= 1) sandwichLeave(s); }
}
void sandwichOnOut(float f) { // TransitionListener.OnOut(f)
	for (SandLava &s : slv) {
		if (s.removed) continue;
		s.x = camX;
		if (!s.leaving) s.y = s.transitionStartY + (slCenterY() - s.transitionStartY) * f;
		if (f > 0.95f && s.leaving) { s.removed = true; s.loopSfx.Stop(); }
	}
}
void sandwichUpdate(bool onlyLeaving) { // onlyLeaving: during a transition only the instances tagged TransitionUpdate (Leave() adds the tag) update
	for (SandLava &s : slv) {
		if (s.removed || (onlyLeaving && !s.leaving)) continue;
		s.x = camX; s.delay -= DT;
		if (s.tweenT > 0.f) { s.tweenT = fmaxf(s.tweenT - DT, 0.f); s.y = lerpf(s.tweenFrom, s.tweenTo, easeCubeOut(1.f - s.tweenT / 0.4f)); }
		if (s.leaveTimer >= 0.f && (s.leaveTimer -= DT) <= 0.f) { s.removed = true; s.loopSfx.Stop(); continue; }
		{ bool ice = coreMode == 2; if (ice != s.iceMode) s.loopSfx.Param("room_state", ice ? 1.f : 0.f); s.iceMode = ice; } // CoreModeListener.OnChange -> iceMode, loopSfx room_state
		s.bottom.update(4); s.top.update(4); // components update before the entity body
		s.visible = true;
		if (s.waiting) {
			s.y = approach(s.y, slCenterY(), 128.f * DT);
			s.loopSfx.Param("rising", 0.f);
			if (!player.dead && (float)player.x >= s.startX && !player.justRespawned && player.state != StDummy) s.waiting = false;
		} else if (!s.leaving && s.delay <= 0.f) { s.loopSfx.Param("rising", 1.f); s.y += s.iceMode ? 20.f * DT : -20.f * DT; }
		s.loopSfx.ownX = s.x; s.loopSfx.ownY = s.y; s.loopSfx.UpdateSfxPosition();
		s.top.py = approach(s.top.py, -160.f - s.top.height + (s.leaving ? -512.f : 0.f), (s.leaving ? 256.f : 64.f) * DT);
		s.bottom.py = approach(s.bottom.py, s.leaving ? 512.f : 0.f, (s.leaving ? 256.f : 64.f) * DT);
		s.lerp = approach(s.lerp, s.iceMode ? 1.f : 0.f, DT * 4.f);
		for (int k = 0; k < 3; k++) { s.bottom.surf[k] = RL_HOT[0][k] + (RL_COLD[0][k] - RL_HOT[0][k]) * s.lerp; s.bottom.edge[k] = RL_HOT[1][k] + (RL_COLD[1][k] - RL_HOT[1][k]) * s.lerp; s.bottom.center[k] = RL_HOT[2][k] + (RL_COLD[2][k] - RL_HOT[2][k]) * s.lerp; }
		s.bottom.spikey = s.lerp * 5.f; s.bottom.updateMult = (1.f - s.lerp) * 2.f; s.bottom.fade = s.iceMode ? 128.f : 32.f;
		for (int k = 0; k < 3; k++) { s.top.surf[k] = s.bottom.surf[k]; s.top.edge[k] = s.bottom.edge[k]; s.top.center[k] = s.bottom.center[k]; }
		s.top.spikey = s.bottom.spikey; s.top.updateMult = s.bottom.updateMult; s.top.fade = s.bottom.fade;
	}
}
void sandwichPlayerColliders(int hl, int ht, int hr, int hb) { // PlayerCollider(OnPlayer) over the ColliderList (340x120 at (0,0) and (0,-280))
	for (const SandLava &s : slv) {
		if (s.removed || !s.collidable || s.waiting || player.dead) continue;
		bool hit = (float)hr > s.x && (float)hl < s.x + 340.f && (((float)hb > s.y && (float)ht < s.y + 120.f) || ((float)hb > s.y - 280.f && (float)ht < s.y - 160.f));
		if (hit && assists().Invincible) { // SandwichLava.OnPlayer: bounce away from the lava that was touched and move it 48 px
			SandLava &m = const_cast<SandLava &>(s);
			if (m.delay <= 0.f) {
				int num = (float)player.y > m.y + m.bottom.py - 32.f ? 1 : -1; // player.Y > Y + bottomRect.Position.Y - 32
				m.tweenFrom = m.y; m.tweenTo = m.y + (float)(num * 48); m.tweenT = 0.4f;
				player.spdY = (float)(-num * 200); if (num > 0) player.refillDash();
				m.delay = 0.5f; m.loopSfx.Param("rising", 0.f); Audio::Play("event:/game/general/assist_screenbottom", (float)player.x, (float)player.y);
			}
			return;
		}
		if (hit) { player.die("lava", true, 0.f, -1.f); return; } // Die(-UnitY)
	}
}
void sandwichRender(float cx, float cy) { // Depth -1000000: bottomRect then topRect
	for (const SandLava &s : slv) if (!s.removed && s.visible) { lrRender(s.bottom, s.x, s.y, cx, cy); lrRender(s.top, s.x, s.y, cx, cy); }
}
