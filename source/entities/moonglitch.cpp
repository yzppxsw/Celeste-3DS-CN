// moonglitch.cpp - Celeste/MoonGlitchBackgroundTrigger.cs (Farewell): a Trigger that flashes the "blackhole" stylegrounds on with a Glitch.Value burst.
// d.flags (convert.py): duration (0 Short / 1 Medium / 2 Long) | stay << 2 | glitch << 3 (data.Bool("glitch", true)). e.flag = triggered.
// Toggle / Fade walk the Background and Foreground backdrops tagged "blackhole" (Backdrop.ForceVisible / FadeAlphaMultiplier). GlitchRoutine is public static in the original and is also
// run by CS10_MissTheBird (cutscenes/farewell.cpp). Glitch.Value drives the Glitch.Apply pass (bloom.cpp).
// Not ported: Input.Rumble (no rumble hardware on the 3DS), Tag.Persistent while running (the port's coroutine pool is cleared with the room, which ends the routine through Removed: the
// cleanup of Removed (Glitch.Value = 0, Fade(1), Toggle(false) unless stayOn) is run by mgRoomCleared).
#include "game_internal.h"

void bhNextStrength(int s) { if (BlackholeBG *bh = styBg.get<BlackholeBG>()) bh->nextStrength(s); } // BlackholeStrengthTrigger.OnEnter
static bool mgRunning = false, mgRunningStay = false;
static void mgToggle(bool on) { for (BackdropRenderer *r : {&styBg, &styFg}) for (auto &b : r->backdrops) if (b->tags.count("blackhole")) b->forceVisible = on; }
static void mgFade(float alpha, bool mx = false) { for (BackdropRenderer *r : {&styBg, &styFg}) for (auto &b : r->backdrops) if (b->tags.count("blackhole")) b->fadeAlphaMultiplier = mx ? fmaxf(b->fadeAlphaMultiplier, alpha) : alpha; }

Coro mgGlitchRoutine(float duration, bool stayOn) { // public static IEnumerator GlitchRoutine
	mgToggle(true);
	if (settings.DisableFlashes) {
		for (float a = 0.f; a < 1.f; a += DT / 0.1f) { mgFade(a, true); co_await waitFrame(); }
		mgFade(1.f);
		co_await waitSeconds(duration);
		if (!stayOn) {
			for (float a = 0.f; a < 1.f; a += DT / 0.1f) { mgFade(1.f - a); co_await waitFrame(); }
			mgFade(1.f);
		}
	} else if (duration > 0.4f) {
		glitchValue = 0.3f;
		co_await waitSeconds(0.2f);
		glitchValue = 0.f;
		co_await waitSeconds(duration - 0.4f);
		if (!stayOn) glitchValue = 0.3f;
		co_await waitSeconds(0.2f);
		glitchValue = 0.f;
	} else {
		glitchValue = 0.3f;
		co_await waitSeconds(duration);
		glitchValue = 0.f;
	}
	if (!stayOn) mgToggle(false);
}
static Coro mgInternalRoutine(int duration, bool stayOn) { // InternalGlitchRoutine
	mgRunning = true; mgRunningStay = stayOn;
	float num;
	if (duration == 0) { num = 0.2f; Audio::Play("event:/new_content/game/10_farewell/glitch_short"); }
	else if (duration == 1) { num = 0.5f; Audio::Play("event:/new_content/game/10_farewell/glitch_medium"); }
	else { num = 1.25f; Audio::Play("event:/new_content/game/10_farewell/glitch_long"); }
	co_await sub(mgGlitchRoutine(num, stayOn));
	mgRunning = false;
}
void mgLoad(Ent &e) { e.flag = false; }
static void mgInvoke(int i) { // Invoke()
	Ent &e = ents[(size_t)i]; if (e.flag) return;
	e.flag = true;
	bool stay = (e.d.flags >> 2) & 1, doGlitch = (e.d.flags >> 3) & 1;
	if (doGlitch) { int s = coroAlloc(); coros[(size_t)s].replace(mgInternalRoutine(e.d.flags & 3, stay)); }
	else if (!stay) mgToggle(false);
}
void mgTriggerEnter(int i) { mgInvoke(i); } // OnEnter
void mgInvokeFirst() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_MOONGLITCH && !ents[i].removed) { mgInvoke((int)i); return; } } // Entities.FindFirst<MoonGlitchBackgroundTrigger>()?.Invoke()
bool csNodeFind(const char *name, int *x, int *y) { // CutsceneNode.Find (case-insensitive name)
	for (const Ent &e : ents) if (e.type == E_CUTSCENENODE && !e.removed) { std::string s = entString(e.d); if (strcasecmp(s.c_str(), name) == 0) { *x = e.d.x; *y = e.d.y; return true; } }
	return false;
}
void mgRoomCleared() { // Removed(): while running: Glitch.Value = 0, Fade(1), Toggle(false) unless stayOn
	if (mgRunning) { glitchValue = 0.f; mgFade(1.f); if (!mgRunningStay) mgToggle(false); mgRunning = false; }
}

// Draw.Line(start, end, color, thickness): the 1 x 1 pixel texture drawn with origin (0, 0.5), scale (length, thickness) = a quad `thickness` wide centred on the line. The white texel of util/pixel
// through plat_tris (vertex colour = the premultiplied colour); coordinates in the units of the current target.
static int tlPixelSub = -2;
void drawThickLine(float x0, float y0, float x1, float y1, float thick, uint32_t rgba) {
	if (tlPixelSub == -2) tlPixelSub = findSub("util/pixel"); if (tlPixelSub < 0) return;
	float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy); if (len <= 0.f) return;
	float nx = -dy / len * thick * 0.5f, ny = dx / len * thick * 0.5f; const Sub &px = subs[tlPixelSub]; float u = (float)px.x + 1.5f, v = (float)px.y + 1.5f;
	float al = (float)(rgba & 255) / 255.f, r = (float)(rgba >> 24) / 255.f * al, g = (float)((rgba >> 16) & 255) / 255.f * al, b = (float)((rgba >> 8) & 255) / 255.f * al;
	PVtx q[6] = {{x0 + nx, y0 + ny, u, v, r, g, b, al}, {x1 + nx, y1 + ny, u, v, r, g, b, al}, {x1 - nx, y1 - ny, u, v, r, g, b, al}, {x0 + nx, y0 + ny, u, v, r, g, b, al}, {x1 - nx, y1 - ny, u, v, r, g, b, al}, {x0 - nx, y0 - ny, u, v, r, g, b, al}};
	drawCalls++; plat_tris(px.page, q, 6);
}

// ---- LightningStrike (Celeste/LightningStrike.cs, Depth 10010): a branching bolt generated from a System.Random(seed) (DotNetRandom, same sequence), shown five times with shrinking size.
// Draw.Line(.., White, size) = drawThickLine (a quad `size` wide). Added by CS10_MissTheBird / the ch9_goto_the_* events (cutscenes/effects.cpp); cleared with the room load.
std::deque<LsStrike> lsList;
static int lsGen(LsStrike &s, int direction, float size, int parent) {
	if (parent < 0) { s.nodes.push_back({0.f, 0.f, size, {}}); parent = (int)s.nodes.size() - 1; }
	if (!(s.nodes[(size_t)parent].y >= s.height)) {
		float num = (float)(direction * s.rnd.rangeI(-8, 20)), num2 = (float)s.rnd.rangeI(8, 16);
		float size2 = (0.25f + (1.f - (s.nodes[(size_t)parent].y + num2) / s.height) * 0.75f) * size;
		s.nodes.push_back({s.nodes[(size_t)parent].x + num, s.nodes[(size_t)parent].y + num2, size2, {}}); int node = (int)s.nodes.size() - 1;
		s.nodes[(size_t)parent].kids.push_back(node);
		lsGen(s, direction, size, node);
		if (s.rnd.nextFloat() < 0.1f) { s.nodes.push_back({s.nodes[(size_t)parent].x - num, s.nodes[(size_t)parent].y + num2 * 1.5f, size2, {}}); int n2 = (int)s.nodes.size() - 1; s.nodes[(size_t)parent].kids.push_back(n2); lsGen(s, -direction, size, n2); }
	}
	return parent;
}
static void lsWiggle(LsStrike &s) { for (LsNode &n : s.nodes) { n.x += (float)s.rnd.rangeI(-2, 2); if (n.y != 0.f) n.y += (float)s.rnd.rangeI(-1, 1); } } // Node.Wiggle: parent first, then its children = creation order here
static Coro lsRoutine(LsStrike &s, float delay) {
	if (delay > 0.f) co_await waitSeconds(delay);
	s.scale = 1.f; lsGen(s, -1, 10.f, -1);
	for (int j = 0; j < 5; j++) { s.on = true; co_await waitSeconds((1.f - (float)j / 5.f) * 0.1f); s.scale -= 0.2f; s.on = false; lsWiggle(s); co_await waitSeconds(0.01f); }
	s.done = true;
}
void lsAdd(float x, float y, int seed, float height, float delay) { lsList.emplace_back(); LsStrike &s = lsList.back(); s.x = x; s.y = y; s.height = height; s.rnd.init(seed); s.co.start(lsRoutine(s, delay)); }
void lsUpdate() { for (LsStrike &s : lsList) if (!s.done) s.co.update(); while (!lsList.empty() && lsList.front().done) lsList.pop_front(); }
void lsClear() { lsList.clear(); }
void lsRender(float cx, float cy) {
	for (const LsStrike &s : lsList) {
		if (!s.on || s.done) continue; float sc = s.scale;
		for (const LsNode &n : s.nodes) for (int k : n.kids) {
			const LsNode &c = s.nodes[(size_t)k]; float num = n.size * sc, dx = c.x - n.x, dy = c.y - n.y, len = sqrtf(dx * dx + dy * dy), nx = len > 0.f ? dx / len : 0.f, ny = len > 0.f ? dy / len : 0.f;
			float x0 = s.x + n.x - cx, y0 = s.y + n.y - cy, x1 = s.x + c.x + nx * num * 0.5f - cx, y1 = s.y + c.y + ny * num * 0.5f - cy, px = -ny, py = nx;
			drawThickLine(x0, y0, x1, y1, num, 0xFFFFFFFFu); // Draw.Line(offset + Position, offset + child.Position + dir * size * 0.5, White, size)
		}
	}
}
