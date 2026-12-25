// talkui.h - declarations from ui/talkui.cpp that other modules use.
#pragma once

struct TalkUi {
	int id = -1; float x = 0, y = 0, dax = 0, day = -24; int hover = 0; // hover: 0 = HoverDisplay default (hover/highlight, hotspot_main), 1 = NPC03_Oshiro_Lobby (hover/resort, hotspot_note)
	bool enabled = true, seen = false, highlighted = false;
	float slide = 0, timer = 0, alpha = 1, hoverTimer = 0;
	Wiggler wig; // Wiggler.Create(0.25f, 4f)
};
extern std::vector<TalkUi> talkUis;
bool talkUiDisplay(const TalkUi &u);
TalkUi &talkUiReg(int id, float ex, float ey, float dax, float day, int hover, bool enabled);
void talkUiSetHighlighted(TalkUi &u, bool value);
struct GuiTex;
const GuiTex &bindingGlyph(int action);
