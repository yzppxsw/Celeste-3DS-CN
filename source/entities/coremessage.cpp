// CoreMessage (Celeste/CoreMessage.cs): the Core "space" text, a HUD-layer Entity: one line of Dialog "app_ending" (d.flags = the `line` attribute) drawn at the entity's position pushed
// 20% away from the screen centre, fading with the player's horizontal distance (CubeInOut(ClampedMap(|X - player.X|, 0, 128, 1, 0))), 1.25x the dialog font, white.
#include "game_internal.h"
void coreMessageUpdate(int i) {
	Ent &e = ents[i];
	if (!player.dead) { float t = fminf(fmaxf(fabsf(e.fx - (float)player.x) / 128.f, 0.f), 1.f); e.pct = easeCubeInOut(1.f - t); }
}
void coreMessageHud() {
	static const float S = 1.0f / 6.0f;
	for (const Ent &e : ents) {
		if (e.type != E_COREMESSAGE || e.removed || e.pct <= 0.f) continue;
		std::string all = dialogCleanAll("APP_ENDING"); // Dialog.Clean split on newlines, empty entries removed
		std::vector<std::string> lines; { size_t p = 0; while (p <= all.size()) { size_t q = all.find_first_of("\r\n", p); if (q == std::string::npos) q = all.size(); if (q > p) lines.push_back(all.substr(p, q - p)); p = q + 1; } }
		if (e.d.flags < 0 || e.d.flags >= (int)lines.size()) continue;
		const std::string &text = lines[(size_t)e.d.flags];
		float vx = (e.fx - camX + (e.fx - (camX + 160.f)) * 0.2f) * 6.f, vy = (e.fy - camY + (e.fy - (camY + 90.f)) * 0.2f) * 6.f; // (Position - cam + (Position - centre) * 0.2) * 6
		if (assists().MirrorMode) vx = 1920.f - vx; // CoreMessage.Render: val2.X = 1920 - val2.X
		const float sc = 1.25f; float w = 0.f;
		for (const char *q = text.c_str(); *q;) { uint32_t c = utf8Next(q); if (const Glyph *g = glyphFor(c)) w += (float)g->xadv * sc; }
		float x = vx - w * 0.5f, top = vy - (float)fontLine * sc * 0.5f; // justify (0.5, 0.5)
		uint32_t col = 0xFFFFFF00u | (uint32_t)(fminf(e.pct, 1.f) * 255.f);
		for (const char *q = text.c_str(); *q;) {
			uint32_t c = utf8Next(q); const Glyph *g = glyphFor(c); if (!g) continue;
			if (g->w && g->h) { drawCalls++; drawGlyph(g, floorf(x + (float)g->xo * sc) * S, floorf(top + (float)g->yo * sc) * S, sc * S, sc * S, 0, col); }
			x += (float)g->xadv * sc;
		}
	}
}
