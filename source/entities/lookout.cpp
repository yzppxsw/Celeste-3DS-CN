// ------------------------------------------------------------------ Lookout (towerviewer) + LookoutBlocker + Lookout.Hud (Celeste/Lookout.cs, LookoutBlocker.cs)
// The binoculars: a TalkComponent(-24, -8, 48, 8); using it walks the player to the stand (DummyWalkToExact, cancelOnFall), hides the player, fades the frame in (ScreenPadding 16) and hands the
// camera to the player: free (acceleration 800, max 240, clamped to the room and stopped by LookoutBlocker boxes) or, with nodes, along the node path (TrackMode, up / down moves a percentage).
// Any of jump / dash / confirm / cancel ends it; a summit lookout ends at the last node with a 2x zoom; a camera farther than 600 px from where it started wipes through black.
// d.flags = summit | onlyY << 1, d.tiles = every node as int16 (x, y) pairs; LookoutBlocker = the box d.x/d.y/d.w/d.h (Tracked entity, only the Lookout / its Hud read it).
// Not ported: the lookout_use / lookout_on / lookout_off / lookout_move sfx (the Audio events are played), the `escape` music param of the summit zoom,
// mirror mode.
#include "game_internal.h"
static std::string lookPrefix() { return plBd ? "badeline_" : !invBackpack ? "nobackpack_" : ""; } // Lookout.Interact: animPrefix (player.DefaultSpriteMode == MadelineAsBadeline || Assists.PlayAsBadeline / MadelineNoBackpack)
std::deque<LookData> looks;
static LookData *lookActive() { for (LookData &l : looks) if (l.hudOn) return &l; return nullptr; }
static bool lookBlockerAt(float l, float t, float w, float h) { // Scene.CollideCheck<LookoutBlocker>(Rectangle): strict overlap
	int il = (int)l, it = (int)t;
	for (const Ent &e : ents) if (e.type == E_LOOKOUTBLOCKER && !e.removed && overlap(il, it, il + (int)w, it + (int)h, e.d.x, e.d.y, e.d.x + e.d.w, e.d.y + e.d.h)) return true;
	return false;
}
void lookoutLoad(Ent &e) {
	e.w = 4; e.h = 4; e.x = e.d.x - 2; e.y = e.d.y - 4; e.fx = (float)e.d.x; e.fy = (float)e.d.y; e.collidable = false; e.active = true; e.timer2 = 0; e.len = 0;
	looks.emplace_back(); LookData &l = looks.back(); e.aux = (int)looks.size() - 1; e.co3 = -1;
	l.sp.create("lookout"); l.sp.play("idle"); l.summit = e.d.flags & 1; l.onlyY = (e.d.flags >> 1) & 1;
	for (size_t k = 0; k + 1 < e.d.tiles.size(); k += 2) l.nodes.push_back({(float)(int16_t)e.d.tiles[k], (float)(int16_t)e.d.tiles[k + 1]});
}
static void lookoutRelease() { // the Lookout / Hud going away while in use (Removed: the player is released)
	if (lvScreenPadding != 0.f || csCamFree) { lvScreenPadding = 0.f; csCamFree = false; }
	if (player.state == StDummy) player.setState(StNormal);
	player.visible = true;
}
static Coro lookWalk(int x) { // Player.DummyWalkToExact(x, false, 1, cancelOnFall: true)
	Player &p = player; p.setState(StDummy);
	if (p.x == x) co_return;
	p.dummyMoving = true; p.facing = sgn((float)(x - p.x));
	int last = sgn((float)(p.x - x));
	while (!p.dead && p.x != x && !p.collideAt(p.x + p.facing, p.y) && p.onGroundAt(p.x, p.y)) {
		p.spdX = approach(p.spdX, (float)sgn((float)(x - p.x)) * 64.f, 1000.f * DT);
		int num = sgn((float)(p.x - x));
		if (num != last) { p.x = x; break; }
		last = num; co_await waitFrame();
	}
	p.spdX = 0; p.dummyMoving = false;
}
static void lookPlayAnim(LookData &L, float vx, float vy) { // the looking* animations unless a lookLeft / lookRight intro is still playing
	if (L.sp.currentId == L.pfx + "lookLeft" || L.sp.currentId == L.pfx + "lookRight") return;
	if (vx == 0.f) L.sp.play(L.pfx + (vy == 0.f ? "looking" : vy > 0.f ? "lookingDown" : "lookingUp"));
	else if (vx > 0.f) L.sp.play(L.pfx + (vy == 0.f ? "lookingRight" : vy > 0.f ? "lookingDownRight" : "lookingUpRight"));
	else L.sp.play(L.pfx + (vy == 0.f ? "lookingLeft" : vy > 0.f ? "lookingDownLeft" : "lookingUpLeft"));
}
static void lookCurve(float bx, float by, float ex, float ey, float cx, float cy, float t, float *ox, float *oy) { // SimpleCurve(begin, end, control).GetPoint(t)
	float u = 1.f - t; *ox = u * u * bx + 2.f * u * t * cx + t * t * ex; *oy = u * u * by + 2.f * u * t * cy + t * t * ey;
}
static Coro lookRoutine(int ei) {
	LookData &L = looks[(size_t)ents[(size_t)ei].aux]; Player &p = player; float px0 = ents[(size_t)ei].fx, py0 = ents[(size_t)ei].fy;
	const Room &rm = map.rooms[curRoom]; float bl = (float)rm.left(), bt = (float)rm.top(), br = (float)rm.right(), bb = (float)rm.bottom();
	for (SandLava &s : slv) if (!s.removed) { s.waiting = true; break; } // SandwichLava.Waiting
	if (theoHolding()) playerDrop();
	p.setState(StDummy);
	L.pfx = lookPrefix(); L.sp.play(L.pfx + "idle"); // Lookout.Interact: animPrefix, sprite.Play(animPrefix + "idle")
	co_await sub(lookWalk((int)px0));
	if (fabsf(px0 - (float)p.x) > 4.f || p.dead || !p.onGroundAt(p.x, p.y)) { if (!p.dead) p.setState(StNormal); co_return; } // yield break (interacting stays true, as in the decompile)
	Audio::Play("event:/game/general/lookout_use", px0, py0);
	L.pfx = lookPrefix(); L.sp.play(L.pfx + (p.facing == 1 ? "lookRight" : "lookLeft"));
	p.visible = false;
	co_await waitSeconds(0.2f);
	L.hudOn = true; L.trackMode = !L.nodes.empty(); L.nodePercent = 0.f; L.node = 0;
	Audio::Play("event:/ui/game/lookout_on", px0, py0);
	for (;;) { L.easer = approach(L.easer, 1.f, DT * 3.f); if (!(L.easer < 1.f)) break; lvScreenPadding = (float)(int)(easeCubeInOut(L.easer) * 16.f); co_await waitFrame(); }
	const float accel = 800.f, maxspd = 240.f;
	float camx = camX, camy = camY, spx = 0.f, spy = 0.f, ldx = 0.f, ldy = 0.f;
	float camStartX = camX, camStartY = camY, csx = camStartX + 160.f, csy = camStartY + 90.f;
	csCamFree = true;
	while (!input.jumpPressed() && !input.dashPressed() && !input.talkPressed() && L.interacting) {
		float vx = (float)input.moveX, vy = (float)input.moveY; // Input.Aim.Value
		if (L.onlyY) vx = 0.f;
		if (sgn(vx) != sgn(ldx) || sgn(vy) != sgn(ldy)) Audio::Play("event:/game/general/lookout_move", px0, py0);
		ldx = vx; ldy = vy;
		lookPlayAnim(L, vx, vy);
		if (L.nodes.empty()) { // free camera
			spx += accel * vx * DT; spy += accel * vy * DT;
			if (vx == 0.f) spx = approach(spx, 0.f, accel * 2.f * DT);
			if (vy == 0.f) spy = approach(spy, 0.f, accel * 2.f * DT);
			float len = sqrtf(spx * spx + spy * spy); if (len > maxspd) { spx = spx / len * maxspd; spy = spy / len * maxspd; }
			float wasx = camx, wasy = camy;
			camx += spx * DT;
			if (camx < bl || camx + 320.f > br) spx = 0.f;
			camx = fmaxf(bl, fminf(camx, br - 320.f));
			if (lookBlockerAt(camx, camy, 320.f, 180.f)) { camx = wasx; spx = 0.f; } // any blocker overlapping the view
			camy += spy * DT;
			if (camy < bt || camy + 180.f > bb) spy = 0.f;
			camy = fmaxf(bt, fminf(camy, bb - 180.f));
			if (lookBlockerAt(camx, camy, 320.f, 180.f)) { camy = wasy; spy = 0.f; }
			camX = camx; camY = camy;
		} else { // node path
			size_t n = L.nodes.size(); int nd = L.node;
			float ax = nd <= 0 ? csx : L.nodes[(size_t)nd - 1].first, ay = nd <= 0 ? csy : L.nodes[(size_t)nd - 1].second, bx = L.nodes[(size_t)nd].first, by = L.nodes[(size_t)nd].second;
			float num2 = sqrtf((ax - bx) * (ax - bx) + (ay - by) * (ay - by)), cx2, cy2;
			if (L.nodePercent < 0.25f && nd > 0) {
				float px1 = nd <= 1 ? csx : L.nodes[(size_t)nd - 2].first, py1 = nd <= 1 ? csy : L.nodes[(size_t)nd - 2].second;
				lookCurve(px1 + (ax - px1) * 0.75f, py1 + (ay - py1) * 0.75f, ax + (bx - ax) * 0.25f, ay + (by - ay) * 0.25f, ax, ay, 0.5f + L.nodePercent / 0.25f * 0.5f, &cx2, &cy2);
			} else if (L.nodePercent > 0.75f && (size_t)nd < n - 1) {
				float nx2 = L.nodes[(size_t)nd + 1].first, ny2 = L.nodes[(size_t)nd + 1].second;
				lookCurve(ax + (bx - ax) * 0.75f, ay + (by - ay) * 0.75f, bx + (nx2 - bx) * 0.25f, by + (ny2 - by) * 0.25f, bx, by, (L.nodePercent - 0.75f) / 0.25f * 0.5f, &cx2, &cy2);
			} else { cx2 = ax + (bx - ax) * L.nodePercent; cy2 = ay + (by - ay) * L.nodePercent; }
			camX = cx2 - 160.f; camY = cy2 - 90.f;
			L.nodePercent -= vy * (maxspd / num2) * DT;
			if (L.nodePercent < 0.f) { if (L.node > 0) { L.node--; L.nodePercent = 1.f; } else L.nodePercent = 0.f; }
			else if (L.nodePercent > 1.f) { if ((size_t)L.node < n - 1) { L.node++; L.nodePercent = 0.f; } else { L.nodePercent = 1.f; if (L.summit) break; } }
			float t3 = 0.f, t4 = 0.f;
			for (size_t i = 0; i < n; i++) {
				float qx = i == 0 ? csx : L.nodes[i - 1].first, qy = i == 0 ? csy : L.nodes[i - 1].second, l2 = sqrtf((qx - L.nodes[i].first) * (qx - L.nodes[i].first) + (qy - L.nodes[i].second) * (qy - L.nodes[i].second));
				t4 += l2; if ((int)i < L.node) t3 += l2; else if ((int)i == L.node) t3 += l2 * L.nodePercent;
			}
			L.trackPercent = t3 / t4;
		}
		co_await waitFrame();
	}
	p.visible = true;
	L.sp.play(L.pfx + "idle");
	Audio::Play("event:/ui/game/lookout_off", px0, py0);
	for (;;) { L.easer = approach(L.easer, 0.f, DT * 3.f); if (!(L.easer > 0.f)) break; lvScreenPadding = (float)(int)(easeCubeInOut(L.easer) * 16.f); co_await waitFrame(); }
	bool atSummitTop = L.summit && !L.nodes.empty() && (size_t)L.node >= L.nodes.size() - 1 && L.nodePercent >= 0.95f;
	if (atSummitTop) {
		co_await waitSeconds(0.5f);
		float duration = 3.f;
		L.zoomCo = coroAlloc(); coros[L.zoomCo].start(csZoomTo(160.f, 90.f, 2.f, duration)); // Add(new Coroutine(level.ZoomTo(...)))
		while (!input.jumpPressed() && !input.dashPressed() && !input.talkPressed() && L.interacting) co_await waitFrame(); // (the `escape` music param approaches 1 meanwhile)
	}
	{
		float dx = camStartX - camX, dy = camStartY - camY;
		if (sqrtf(dx * dx + dy * dy) > 600.f) {
			float wasx = camX, wasy = camY, dirx = wasx - camStartX, diry = wasy - camStartY, dl = sqrtf(dirx * dirx + diry * diry); if (dl > 0) { dirx /= dl; diry /= dl; }
			float dur = atSummitTop ? 1.f : 0.5f;
			csWipeHold(dur);
			for (float d2 = 0.f; d2 < 1.f; d2 += DT / dur) { csFadeAlpha = easeCubeOut(fminf(d2, 1.f)); csFadeColor = 0x000000FF; float k = 64.f * easeCubeIn(d2); camX = wasx - dirx * k; camY = wasy - diry * k; co_await waitFrame(); } // FadeWipe(out, Duration = dur)
			camX = camStartX + dirx * 32.f; camY = camStartY + diry * 32.f;
			L.fadeCo = coroAlloc(); coros[L.fadeCo].start(csFadeWipe(true, 0.5f)); // FadeWipe(in)
		}
	}
	lvScreenPadding = 0.f; zoomResetState(); csCamFree = false; // Level.ZoomSnap(Zero, 1)
	L.hudOn = false; L.interacting = false;
	p.setState(StNormal);
	co_await waitFrame();
}
void lookoutUpdate(int i) {
	Ent &e = ents[i]; if (e.aux < 0 || e.aux >= (int)looks.size()) return;
	LookData &L = looks[(size_t)e.aux];
	if (e.co3 >= 0) coros[e.co3].update();
	if (L.fadeCo >= 0) coros[L.fadeCo].update();
	if (L.zoomCo >= 0) coros[L.zoomCo].update();
	bool active = !player.dead && (L.interacting || player.state != StDummy);
	if (active || player.dead) L.sp.update(DT);
	else if (L.sp.cur && !L.sp.cur->frames.empty()) { L.sp.frame = 0; L.sp.shown = L.sp.cur->frames[0]; } // sprite.Active = false: SetAnimationFrame(0)
	if (L.talkOn) {
		for (const Ent &s : ents) if (&s != &e && !s.removed && s.collidable && s.isSolid() && overlap(e.x, e.y, e.x + e.w, e.y + e.h, s.l(), s.t(), s.r(), s.b())) { L.talkOn = false; break; } // CollideCheck<Solid>: Remove(talk)
		if (L.talkOn && !L.interacting && talkUpdate(e, e.fx, e.fy, -24, -8, 48, 8, false, -0.5f, -20.f)) { // TalkComponent.OnTalk -> Interact
			L.interacting = true; e.co3 = coroAlloc(); coros[e.co3].start(lookRoutine(i));
		}
	}
	if (L.hudOn) { // Lookout.Hud.Update
		float lx = camX, ly = camY, w = 320.f, h = 180.f;
		bool b1 = lookBlockerAt(lx - 8.f, ly, w, h), b2 = lookBlockerAt(lx + 8.f, ly, w, h);
		bool b3 = (L.trackMode && L.trackPercent >= 1.f) || lookBlockerAt(lx, ly - 8.f, w, h), b4 = (L.trackMode && L.trackPercent <= 0.f) || lookBlockerAt(lx, ly + 8.f, w, h);
		const Room &rm = map.rooms[curRoom];
		L.edge[0] = approach(L.edge[0], (!b1 && lx > (float)(rm.left() + 2)) ? 1.f : 0.f, DT * 8.f);
		L.edge[1] = approach(L.edge[1], (!b2 && lx + w < (float)(rm.right() - 2)) ? 1.f : 0.f, DT * 8.f);
		L.edge[2] = approach(L.edge[2], (!b3 && ly > (float)(rm.top() + 2)) ? 1.f : 0.f, DT * 8.f);
		L.edge[3] = approach(L.edge[3], (!b4 && ly + h < (float)(rm.bottom() - 2)) ? 1.f : 0.f, DT * 8.f);
		float aim[4] = {(float)input.moveX < 0 ? 1.f : 0.f, (float)input.moveX > 0 ? 1.f : 0.f, (float)input.moveY < 0 ? 1.f : 0.f, (float)input.moveY > 0 ? 1.f : 0.f};
		for (int k = 0; k < 4; k++) { if (aim[k] > 0.f) { L.mult[k] = approach(L.mult[k], 0.f, DT * 2.f); L.timer[k] += DT * 12.f; } else { L.mult[k] = approach(L.mult[k], 1.f, DT * 2.f); L.timer[k] += DT * 6.f; } }
	}
}
void lookoutDraw(const Ent &e, float cx, float cy, bool front) { // Depth -8500
	if (!front || e.removed || e.aux < 0 || e.aux >= (int)looks.size()) return;
	LookData &L = looks[(size_t)e.aux]; L.sp.render(e.fx, e.fy, cx, cy);
	if (L.lightTick != frameCounter) { // once per frame: the tween (Tween.Update) and Sprite.OnFrameChange
		L.lightTick = frameCounter;
		if (L.pulse < 1.f) L.pulse = fminf(1.f, L.pulse + DT / 0.5f);
		const std::string &id = L.sp.currentId;
		if ((id == "idle" || id == "badeline_idle" || id == "nobackpack_idle") && L.sp.cur && L.sp.frame == (int)L.sp.cur->frames.size() - 1 && (L.pulseFrame != L.sp.frame || L.pulseId != id)) L.pulse = 0.f; // lightTween.Start()
		L.pulseFrame = L.sp.frame; L.pulseId = id;
	}
	// Lookout: VertexLight((-1, -11), White, 0.8, 16, 24); the pulse: StartRadius = (int)Lerp(22, 16, t), EndRadius = (int)Lerp(36, 24, t)
	lightingAdd(e.fx - 1.f, e.fy - 11.f, 0xFFFFFFFFu, 0.8f, (float)(int)(22.f + (16.f - 22.f) * L.pulse), (float)(int)(36.f + (24.f - 36.f) * L.pulse));
}
void lookoutHud() { // Lookout.Hud.Render (Tags.HUD, 1920x1080 space at 1/6)
	static const float S = 1.0f / 6.0f;
	LookData *Lp = lookActive(); if (!Lp) return; LookData &L = *Lp;
	static int arrow = -2, dot = -2, cursor = -2, summit = -2;
	if (arrow == -2) { arrow = findSub("lookout/arrow"); dot = findSub("lookout/dot"); cursor = findSub("lookout/cursor"); summit = findSub("lookout/summit"); }
	float num = easeCubeInOut(L.easer); float a = num; bool dim = pauseMenu.on || player.dead; if (dim) a *= 0.25f;
	int num2 = (int)(80.f * num), num3 = (int)(80.f * num * 0.5625f), num4 = 8;
	uint32_t white = 0xFFFFFF00u | (uint32_t)(fminf(a, 1.f) * 255.f);
	rect((float)num2 * S, (float)num3 * S, (float)(1920 - num2 * 2 - num4) * S, (float)num4 * S, white);
	rect((float)num2 * S, (float)(num3 + num4) * S, (float)(num4 + 2) * S, (float)(1080 - num3 * 2 - num4) * S, white);
	rect((float)(1920 - num2 - num4 - 2) * S, (float)num3 * S, (float)(num4 + 2) * S, (float)(1080 - num3 * 2 - num4) * S, white);
	rect((float)(num2 + num4) * S, (float)(1080 - num3 - num4) * S, (float)(1920 - num2 * 2 - num4) * S, (float)num4 * S, white);
	if (dim) return;
	auto arrowAt = [&](float x, float y, float alpha, float rot) { if (arrow < 0) return; const Sub &u = subs[arrow]; plat_alpha = fminf(alpha, 1.f); drawSubRot(arrow, x * S, y * S, u.w * 0.5f, u.h * 0.5f, 1.f, 1.f, rot); plat_alpha = 1.f; };
	auto lerpf2 = [](float p, float q, float t) { return p + (q - p) * t; };
	float up = L.edge[2], down = L.edge[3];
	float n5 = (float)num3 * up - sinf(L.timer[2]) * 18.f * lerpf2(0.5f, 1.f, L.mult[2]) - (1.f - L.mult[2]) * 12.f;
	arrowAt(960.f, n5, num * up, (float)M_PI / 2.f);
	float n6 = 1080.f - (float)num3 * down + sinf(L.timer[3]) * 18.f * lerpf2(0.5f, 1.f, L.mult[3]) + (1.f - L.mult[3]) * 12.f;
	arrowAt(960.f, n6, num * down, 4.712389f);
	if (!L.trackMode && !L.onlyY) {
		int li = assists().MirrorMode ? 1 : 0, ri = 1 - li; // MirrorMode: the left arrow takes the right edge values and the other way round
		float n13 = (float)num2 * L.edge[li] - sinf(L.timer[li]) * 18.f * lerpf2(0.5f, 1.f, L.mult[li]) - (1.f - L.mult[li]) * 12.f;
		arrowAt(n13, 540.f, num * L.edge[li], 0.f);
		float n14 = 1920.f - (float)num2 * L.edge[ri] + sinf(L.timer[ri]) * 18.f * lerpf2(0.5f, 1.f, L.mult[ri]) + (1.f - L.mult[ri]) * 12.f;
		arrowAt(n14, 540.f, num * L.edge[ri], (float)M_PI);
	} else if (L.trackMode) {
		int n15 = 1080 - num3 * 2 - 128 - 64, n16 = 1920 - num2 - 64; float n17 = (float)(1080 - n15) / 2.f + 32.f;
		uint32_t black = 0x00000000u | (uint32_t)(fminf(num, 1.f) * 255.f);
		rect((float)(n16 - 7) * S, (n17 + 7.f) * S, 14.f * S, (float)(n15 - 14) * S, black);
		if (dot >= 0) { // the top half of the dot, hanging below / above the bar ends (DrawJustified (0.5, 1), the second mirrored vertically)
			const Sub &u = subs[dot]; int hh = u.h / 2; plat_alpha = fminf(num, 1.f);
			drawCalls++; plat_draw(u.page, u.x, u.y, u.w, hh, (float)n16 * S, (n17 + 7.f) * S, u.w * 0.5f, (float)hh, 1.f, 1.f, 0x000000FFu);
			drawCalls++; plat_draw(u.page, u.x, u.y, u.w, hh, (float)n16 * S, (n17 + (float)n15 - 7.f) * S, u.w * 0.5f, (float)hh, 1.f, -1.f, 0x000000FFu);
			plat_alpha = 1.f;
		}
		if (cursor >= 0) { const Sub &u = subs[cursor]; plat_alpha = fminf(num, 1.f); drawSub(cursor, (float)n16 * S, (n17 + (1.f - L.trackPercent) * (float)n15) * S, u.w * 0.5f, u.h * 0.5f); plat_alpha = 1.f; }
		if (summit >= 0) { const Sub &u = subs[summit]; plat_alpha = fminf(num, 1.f); drawSub(summit, (float)n16 * S, (n17 - 64.f) * S, u.w * 0.5f, u.h * 0.5f, 0.65f, 0.65f); plat_alpha = 1.f; }
	}
}

void lookoutClear() { for (LookData &l : looks) if (l.hudOn || l.interacting) { lookoutRelease(); break; } looks.clear(); } // the room (and with it the Lookout and its Hud) unloads
