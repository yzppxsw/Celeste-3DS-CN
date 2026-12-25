// textmenu.cpp - TextMenu (Celeste/TextMenu.cs) with the items the ported menus use (Header, SubHeader, Option<int> / Slider / OnOff, Button),
// plus MenuOptions.Create (Celeste/MenuOptions.cs) restricted to the options this port can act on (see menuOptionsCreate).
// Not ported: TextMenu.Setting (key / button binding rows), TextMenu.LanguageButton, TextMenu.CloseAndRun (nothing uses them yet).
// Included from overworld.cpp after OwEntity / Overworld are declared.
#include "game_internal.h"

// ActiveFont.DrawEdgeOutline(text, position, justify, scale, color, edgeDepth, edgeColor, stroke, strokeColor)
void activeDrawEdge(const char *s, float x, float y, float jx, float jy, float scale, uint32_t rgba, float edgeDepth, uint32_t edgeRgba, float stroke, uint32_t strokeRgba) {
	float w, h; activeMeasure(s, w, h);
	float x0 = x - jx * w * scale, y0 = y - jy * h * scale, sc = scale * HS;
	auto at = [&](float dx, float dy, uint32_t c) { drawText(s, (x0 + dx) * HS, (y0 + dy) * HS, sc, c); };
	if (stroke > 0.f) {
		if (edgeDepth > 0.f) {
			at(0.f, -stroke, strokeRgba);
			for (float n = -stroke; n < edgeDepth + stroke; n += stroke) { at(-stroke, n, strokeRgba); at(stroke, n, strokeRgba); }
			at(-stroke, edgeDepth + stroke, strokeRgba); at(0.f, edgeDepth + stroke, strokeRgba); at(stroke, edgeDepth + stroke, strokeRgba);
		} else {
			for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (i || j) at(i * stroke, j * stroke, strokeRgba);
		}
	}
	if (edgeDepth > 0.f) at(0.f, edgeDepth, edgeRgba);
	at(0.f, 0.f, rgba);
}
