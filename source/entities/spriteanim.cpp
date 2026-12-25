// spriteanim.cpp - Spring / Refill sprites (see the comment below)
// Spring / Refill sprites (Sprites built in code, tools/sprite_bank.py CODE_SPRITES) with their Wigglers: Spring.Wiggler(1, 4) scales Y by 1 + v * 0.2 after a bounce,
// Refill.Wiggler(1, 4) scales both sprites by 1 + v * 0.2 after the respawn; the Refill hovers on SineWave(0.6) * 2 and flashes every 2 s while visible.
// The Wiggler counters live in Ent::len (Counter) / Ent::pct (sine counter); the Refill hover clock in Ent::at.
#include "game_internal.h"
static void wigUpdate(Ent &e, float duration, float freq) { if (e.len > 0.f) { e.pct += 2.f * PC_PI * freq * DT; e.len -= DT / duration; if (e.len < 0.f) e.len = 0.f; } }
static float wigValue(const Ent &e) { return e.len > 0.f ? cosf(e.pct) * e.len : 0.f; }
void springSpriteUpdate(Ent &e) {
	if (e.sg < 0) { e.sg = entSprNew("spring"); if (e.type == E_SPRINGL) entSprs[(size_t)e.sg].rot = PC_PI / 2.f; else if (e.type == E_SPRINGR) entSprs[(size_t)e.sg].rot = -PC_PI / 2.f; } // Rotation per Orientation
	entSprs[(size_t)e.sg].update(); wigUpdate(e, 1.f, 4.f); entSprs[(size_t)e.sg].scy = 1.f + wigValue(e) * 0.2f;
}
void springBounceAnim(Ent &e) { if (e.sg < 0) springSpriteUpdate(e); entSprs[(size_t)e.sg].play("bounce", true); e.len = 1.f; e.pct = 0.f; } // BounceAnimate: sprite.Play("bounce", restart); wiggler.Start()
// Spring.Render: while Collidable the sprite is first drawn black at the eight 1 px offsets (GraphicsComponent.DrawOutline). Wall springs are the same sprite rotated +-90 degrees.
// Before the spring's first update (a room that is still scrolling in) the idle frame stands in for the sprite.
bool springSpriteDraw(const Ent &e, float cx, float cy, uint32_t tint) {
	Sprite *sp = e.sg >= 0 && entSprs[(size_t)e.sg].data ? &entSprs[(size_t)e.sg] : nullptr;
	const int still = texSub[T_SPRING];
	if (!sp && still < 0) return false;
	auto draw = [&](int dx, int dy, uint32_t col) {
		if (sp) sp->render((float)(e.x + dx), (float)(e.y + dy), cx, cy, col, 1.f);
		else drawSubRot(still, floorf((float)(e.x + dx) - cx), floorf((float)(e.y + dy) - cy), subs[still].w / 2.f, (float)subs[still].h, 1.f, 1.f, e.type == E_SPRINGL ? PC_PI / 2.f : e.type == E_SPRINGR ? -PC_PI / 2.f : 0.f, col);
	};
	if (e.collidable) for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) draw(dx, dy, 0x000000FFu);
	if (tint) plat_tint_mode(true); // Sprite.Color multiplies
	draw(0, 0, tint);
	if (tint) plat_tint_mode(false);
	return true;
}
void refillSpriteUpdate(Ent &e) {
	if (e.sg < 0) { bool two = e.d.flags & 1; e.sg = entSprNew(two ? "refillTwo_idle" : "refill_idle"); entSprNew(two ? "refillTwo_flash" : "refill_flash"); entSprs[(size_t)e.sg + 1].play("flash"); entSprs[(size_t)e.sg + 1].finished = true; }
	Sprite &sp = entSprs[(size_t)e.sg], &fl = entSprs[(size_t)e.sg + 1];
	sp.update(); fl.update(); wigUpdate(e, 1.f, 4.f); e.at += 2.f * PC_PI * 0.6f * DT; // SineWave(0.6)
	float hover = sinf(e.at) * 2.f; sp.py = fl.py = hover; sp.scx = sp.scy = fl.scx = fl.scy = 1.f + wigValue(e) * 0.2f;
	e.lightAlpha = approach(e.lightAlpha, e.collidable ? 1.f : 0.f, 4.f * DT); // light.Alpha -> sprite.Visible (bloom.Alpha = light.Alpha * 0.8)
	if (sceneOnInterval(2.f) && e.collidable) { fl.play("flash", true); fl.finished = false; } // flash.Play("flash", restart); Visible = true
}
bool refillSpriteDraw(const Ent &e, float cx, float cy) {
	if (e.sg < 0 || !entSprs[(size_t)e.sg].data) return false;
	if (!e.collidable) return false; // the outline image (drawn by the caller)
	Sprite &sp = entSprs[(size_t)e.sg], &fl = entSprs[(size_t)e.sg + 1];
	static const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
	for (int k = 0; k < 4; k++) sp.render((float)(e.x + dx[k]), (float)(e.y + dy[k]), cx, cy, 0x000000FFu, 1.f); // sprite.DrawOutline()
	sp.render((float)e.x, (float)e.y, cx, cy, 0, 1.f);
	if (!fl.finished) fl.render((float)e.x, (float)e.y, cx, cy, 0, 1.f);
	return true;
}
