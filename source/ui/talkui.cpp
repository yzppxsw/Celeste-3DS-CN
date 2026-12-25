// talkui.cpp - TalkComponent.TalkComponentUI (Celeste/TalkComponent.cs): the floating prompt over every talkable thing (a HUD entity, drawn in the 1920x1080 layout at 1/6).
// Included before objects.cpp (talkUpdate registers its component here). Art (tools/ui_assets.py, group 'tb/'): hover/idle, hover/highlight, hover/resort (NPC03_Oshiro_Lobby's note)
// and the Switch (ns) glyph of the Talk button: the decompile's Input.GuiButton(Input.Talk) picks the xb1 / ns glyph of the first bound controller button; the 3DS draws the glyph of
// the first button bound to Talk (default Y) in the Celeste (XInput position) naming: 3DS A/B/X/Y sit where the XInput B/A/Y/X buttons are. The keyboard branch (ActiveFont key letter)
// never applies here: GuiInputController() is always true on the 3DS.
// Not modelled: nothing; every TalkComponent in the port registers through talkUpdate (Ent callers) or the Talker table (cutscenes/npc.cpp).
#include "game_internal.h"

std::vector<TalkUi> talkUis;
static TalkUi *talkUiFind(int id) { for (TalkUi &u : talkUis) if (u.id == id) return &u; return nullptr; }
void talkUiClear() { talkUis.clear(); } // Dispose / Scene.Remove(UI): the room's TalkComponents are gone
void talkUiDrop(int id) { for (size_t i = 0; i < talkUis.size(); i++) if (talkUis[i].id == id) { talkUis.erase(talkUis.begin() + (long)i); return; } }
static bool talkUiInFakeWall(float x, float y) { // Scene.CollideCheck<FakeWall>(Handler.Entity.Position)
	for (const Ent &e : ents) if (e.type == E_FAKEWALL && !e.removed && x >= (float)e.x && x < (float)(e.x + e.w) && y >= (float)e.y && y < (float)(e.y + e.h)) return true;
	return false;
}
bool talkUiDisplay(const TalkUi &u) { // TalkComponentUI.Display
	if (!u.enabled || !u.seen) return false; // Handler.Enabled; a component that no longer updates is gone
	if (tb.active) return false; // Scene.Tracker.GetEntity<Textbox>() != null
	if (player.dead || player.state == StDummy) return false; // entity == null || State == 11
	if (pauseMenu.on || freezeTimer > 0.f) return false; // level.FrozenOrPaused
	return true; // RetryPlayerCorpse == null (the corpse state is player.dead)
}
// TalkComponent.Update: the UI is created on the first update; returns the UI so the caller can set Highlighted
TalkUi &talkUiReg(int id, float ex, float ey, float dax, float day, int hover, bool enabled) {
	TalkUi *p = talkUiFind(id);
	if (!p) {
		talkUis.emplace_back(); TalkUi &n = talkUis.back(); n.id = id; n.wig.init(0.25f, 4.f);
		n.alpha = talkUiInFakeWall(ex, ey) ? 0.f : 1.f; // TalkComponentUI.Awake: Handler.Entity == null || CollideCheck<FakeWall>(Handler.Entity.Position) -> alpha = 0
		p = &talkUis.back();
	}
	p->x = ex; p->y = ey; p->dax = dax; p->day = day; p->hover = hover; p->enabled = enabled; p->seen = true;
	return *p;
}
void talkUiSetHighlighted(TalkUi &u, bool value) { // TalkComponentUI.Highlighted setter: (highlighted != value) & Display
	if (u.highlighted != value && talkUiDisplay(u)) {
		u.highlighted = value;
		Audio::Play(u.hover == 1 ? (value ? "event:/ui/game/hotspot_note_in" : "event:/ui/game/hotspot_note_out") : (value ? "event:/ui/game/hotspot_main_in" : "event:/ui/game/hotspot_main_out"));
		u.wig.start();
	}
}
void talkUiTick() { // TalkComponentUI.Update of every UI (one frame after the component's own update: the UI is a later entity)
	for (TalkUi &u : talkUis) {
		u.timer += DT;
		u.slide = approach(u.slide, talkUiDisplay(u) ? 1.f : 0.f, DT * 4.f);
		if (u.alpha < 1.f && !talkUiInFakeWall(u.x, u.y)) u.alpha = approach(u.alpha, 1.f, 2.f * DT);
		if (u.wig.Active) u.wig.update(); // Component.Update only runs while the Wiggler is Active
		u.seen = false; // set again by this frame's TalkComponent.Update
	}
}
// Input.GuiButton: prefer the default prompt when several buttons are bound.
// Switch glyph names follow button position. The unscaled frame sizes come from Gui.meta.
const GuiTex &bindingGlyph(int action) {
	bindsLoad();
	static const struct { uint32_t b; const char *name; int size; } buttons[] = {
		{BTN_A, "b", 64}, {BTN_B, "a", 64}, {BTN_X, "y", 64}, {BTN_Y, "x", 64},
		{BTN_R, "rightshoulder", 65}, {BTN_L, "leftshoulder", 65}, {BTN_ZL, "lefttrigger", 65}, {BTN_ZR, "righttrigger", 65},
		{BTN_START, "start", 64}, {BTN_SELECT, "back", 64}, {BTN_DUP, "dpadup", 80}, {BTN_DDOWN, "dpaddown", 80},
		{BTN_DLEFT, "dpadleft", 80}, {BTN_DRIGHT, "dpadright", 80}
	};
	static GuiTex glyphs[sizeof(buttons) / sizeof(buttons[0])];
	for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++) {
		const auto &b = buttons[i];
		if (!(bindMask[action] & b.b)) continue;
		GuiTex &g = glyphs[i];
		if (!g.fw) g.load((std::string("tb/controls/ns/") + b.name).c_str(), b.size, b.size);
		return g;
	}
	static const GuiTex empty;
	return empty;
}
void talkUiRender(float cx, float cy) { // TalkComponentUI.Render (HUD layer; the 1080p layout drawn at 1/6)
	if (talkUis.empty() || pauseMenu.on || freezeTimer > 0.f) return; // level.FrozenOrPaused
	static int idle = -2, hl = -2, resort = -2;
	if (idle == -2) { idle = findSub("tb/hover/idle"); hl = findSub("tb/hover/highlight"); resort = findSub("tb/hover/resort"); }
	const float S = 1.0f / 6.0f;
	for (const TalkUi &u : talkUis) {
		if (!(u.slide > 0.f)) continue;
		float vx = u.x + u.dax - cx, vy = u.y + u.day - cy; // Handler.Entity.Position + DrawAt - Camera.Position.Floor()
		if (assists().MirrorMode) vx = 320.f - vx;
		float px = vx * 6.f, py = vy * 6.f + sinf(u.timer * 4.f) * 12.f + 64.f * (1.f - easeCubeOut(u.slide));
		float num = !u.highlighted ? 1.f + u.wig.Value * 0.5f : 1.f - u.wig.Value * 0.5f;
		float num2 = easeCubeInOut(u.slide) * u.alpha;
		float a = num2 * u.alpha; // lineColor * num2, then * alpha again in DrawJustified(val2, (0.5, 1), val3 * alpha, num)
		int s = u.highlighted ? (u.hover == 1 && resort >= 0 ? resort : hl) : idle;
		float keep = plat_alpha;
		if (s >= 0) { plat_alpha = keep * a; drawSub(s, px * S, py * S, subs[s].w * 0.5f, (float)subs[s].h, num, num); }
		if (u.highlighted) { // HoverUI.InputPosition (0, -75) * scale; Input.GuiButton(Input.Talk).DrawJustified(position, (0.5, 0.5), White * num2, num)
			int g = bindingGlyph(BA_TALK).sub;
			if (g >= 0) { plat_alpha = keep * num2; drawSub(g, px * S, (py - 75.f * num) * S, subs[g].w * 0.5f, subs[g].h * 0.5f, num, num); }
		}
		plat_alpha = keep;
	}
}
