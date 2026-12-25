// credits.cpp - Credits (Celeste/Credits.cs) and OuiCredits (Celeste/OuiCredits.cs): the main menu's scrolling credits.
// All layout is in the decompile's 1920x1080 HUD space (activeDraw / guiDraw scale it by HS). The polaroid portraits (credits/a..d) belong to the
// CS07_Credits flight (Credits(polaroids: true)) (packed as pt/credits/*); this is the menu variant: alignment 0.5, scale 1, title on, polaroids off.
#include "game_internal.h"

void crText(const std::string &s, float x, float y, float jx, float scale, uint32_t col) { // Font.DrawOutline(FontSize, text, position.Floor(), (alignment, 0), Vector2.One * scale, color, 2, BorderColor)
	activeDraw(s.c_str(), floorf(x), floorf(y), jx, 0.f, scale, col, 2.f, CR_BORDER);
}
float crLine() { return activeLineHeight(); } // LineHeight

void OuiMainMenu::onCredits() { ow->gotoUI<OuiCredits>(); } // Audio.Play("event:/ui/main/whoosh_large_in")
