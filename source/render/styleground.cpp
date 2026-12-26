// styleground.cpp - Backdrop / Parallax / BackdropRenderer (Level.Background and Level.Foreground) and the map's Style loader (MapData.CreateBackdrops /
// ParseBackdrop). Display only: nothing here touches the simulation, so TAS playback is unaffected.
//
// tools/convert.py (export_style) writes <map>.sty: the Style element resolved the way ParseBackdrop reads it (a child attribute wins over its <apply> parent)
// and the parallax textures packed into the map's own style pages (sty_<key>_<k>, loaded with plat_style_pages when the map starts). A parallax layer's rgb `color`
// is already baked into its packed copy (the 3DS tint is a flat colour), so only the alpha stays a runtime value.
//
// The concrete backdrops (Snow, WindSnowFG, StarsBG ...) register a factory with StyReg and live in styleground_<x>.inc.
#include "game_internal.h"

float styF(const StyAttrs &a, const char *k, float d) { auto it = a.find(k); return it == a.end() ? d : (float)atof(it->second.c_str()); }
static bool styB(const StyAttrs &a, const char *k, bool d = false) { auto it = a.find(k); if (it == a.end()) return d; return !strcasecmp(it->second.c_str(), "true"); }
std::string styS(const StyAttrs &a, const char *k, const char *d) { auto it = a.find(k); return it == a.end() ? std::string(d) : it->second; }
uint32_t styHex(const std::string &hex) { // Calc.HexToColor("rrggbb" / "#rrggbb"): 0xRRGGBBAA, alpha 255
	const std::string h = !hex.empty() && hex[0] == '#' ? hex.substr(1) : hex; // HexToColor skips a leading '#'
	unsigned v = 0; sscanf(h.c_str(), "%x", &v); return h.size() <= 6 ? ((v & 0xFFFFFF) << 8) | 0xFF : v;
}
float styClampedMap(float val, float mn, float mx, float nmn, float nmx) { // Calc.ClampedMap
	float t = (val - mn) / (mx - mn); t = t < 0.f ? 0.f : t > 1.f ? 1.f : t; return t * (nmx - nmn) + nmn;
}

// Applies the attributes ParseBackdrop reads for every backdrop type
static void styApplyCommon(Backdrop &b, const StyAttrs &a) {
	std::string t = styS(a, "tag"); if (!t.empty()) b.tags.insert(t);
	b.posX = styF(a, "x", 0.f); b.posY = styF(a, "y", 0.f);
	b.scrollX = styF(a, "scrollx", 1.f); b.scrollY = styF(a, "scrolly", 1.f);
	b.speedX = styF(a, "speedx", 0.f); b.speedY = styF(a, "speedy", 0.f);
	b.colorRGB = a.count("color") ? (styHex(styS(a, "color")) & 0xFFFFFF00) : 0xFFFFFF00;
	b.colorA = 255; if (a.count("alpha")) b.colorA = (int)(255.f * styF(a, "alpha", 1.f)); // Color *= alpha (bytes truncate)
	b.flipX = styB(a, "flipx"); b.flipY = styB(a, "flipy");
	b.loopX = styB(a, "loopx", true); b.loopY = styB(a, "loopy", true);
	b.windMultiplier = styF(a, "wind", 0.f);
	auto list = [](const std::string &text, std::set<std::string> &out) { size_t i = 0; while (i <= text.size()) { size_t j = text.find(',', i); if (j == std::string::npos) j = text.size(); out.insert(text.substr(i, j - i)); i = j + 1; } };
	if (a.count("exclude")) { b.hasExclude = true; list(a.at("exclude"), b.excludeFrom); }
	if (a.count("only")) { b.hasOnly = true; list(a.at("only"), b.onlyIn); }
	b.onlyIfFlag = styS(a, "flag"); b.onlyIfNotFlag = styS(a, "notflag"); b.alsoIfFlag = styS(a, "always");
	if (a.count("dreaming")) b.dreaming = styB(a, "dreaming") ? 1 : 0;
	b.instantIn = styB(a, "instantIn", true); b.instantOut = styB(a, "instantOut", false);
	if (a.count("fadex")) { b.fadeX.reset(new StyFader); b.fadeX->parse(a.at("fadex")); }
	if (a.count("fadey")) { b.fadeY.reset(new StyFader); b.fadeY->parse(a.at("fadey")); }
}

// MTexture.Draw(position, Vector2.Zero, color, 1, 0, flip) for a style sub (the packed copy is cropped to its opaque box; sub.w/h are the frame size)
void styDrawTex(int sub, float x, float y, bool flipX, bool flipY, uint32_t tint) {
	if (sub < 0) return;
	const Sub &u = subs[sub];
	// SpriteEffects flips inside the drawn rectangle, the frame offset (tx, ty) stays where it was
	float X = flipX ? x + 2.f * u.tx + u.tw : x, Y = flipY ? y + 2.f * u.ty + u.th : y;
	drawSub(sub, X, Y, 0.f, 0.f, flipX ? -1.f : 1.f, flipY ? -1.f : 1.f, tint);
}

float styExtraTop = 0.f, styExtraBottom = 0.f; // screen-fit Backdrop: extra world rows above / below the 320x180 view that the backdrops also cover

BackdropRenderer styBg, styFg; // Level.Background / Level.Foreground
uint32_t styBgColor = 0x000000FF; // Level.BackgroundColor

std::map<std::string, StyFactory> &styFactories() { static std::map<std::string, StyFactory> m; return m; }

struct BackdropMissing : Backdrop { // a backdrop type the port does not draw yet (named in the log)
	void update() override { Backdrop::update(); }
};

void styleLoad(const char *mapName) {
	styBg.clear(); styFg.clear(); styBgColor = 0x000000FF;
	if (atlasSubCount && subs.size() > atlasSubCount) subs.resize(atlasSubCount);
	size_t n = 0; char fn[96]; snprintf(fn, sizeof fn, "%s.sty", mapName);
	uint8_t *d = plat_load(fn, &n);
	if (!d) { plat_style_pages("none", 0); plat_log("style: %s missing\n", fn); return; }
	std::string text((const char *)d, n); free(d);
	std::vector<std::string> subName; int styBase = -1; bool hasPages = false;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t e = text.find('\n', pos); if (e == std::string::npos) e = text.size();
		std::string line = text.substr(pos, e - pos); pos = e + 1;
		std::vector<std::string> f; size_t i = 0;
		while (i <= line.size()) { size_t j = line.find('\t', i); if (j == std::string::npos) j = line.size(); f.push_back(line.substr(i, j - i)); i = j + 1; }
		if (f.empty() || f[0].empty()) continue;
		if (f[0] == "C" && f.size() > 1) styBgColor = styHex(f[1]);
		else if (f[0] == "P" && f.size() > 2) { hasPages = true; int pc = atoi(f[2].c_str()); styBase = plat_style_pages(f[1].c_str(), pc); }
		else if (f[0] == "T" && f.size() > 10) {
			Sub s; s.name = f[1]; s.page = (styBase >= 0 ? styBase : 1 << 20) + atoi(f[2].c_str());
			s.x = atoi(f[3].c_str()); s.y = atoi(f[4].c_str()); s.tw = atoi(f[5].c_str()); s.th = atoi(f[6].c_str());
			s.tx = atoi(f[7].c_str()); s.ty = atoi(f[8].c_str()); s.w = atoi(f[9].c_str()); s.h = atoi(f[10].c_str());
			subs.push_back(s);
		}
		else if ((f[0] == "B" || f[0] == "F") && f.size() > 1) {
			std::string type = f[1]; for (char &c : type) c = (char)tolower((unsigned char)c);
			StyAttrs a; for (size_t k = 2; k < f.size(); k++) { size_t q = f[k].find('='); if (q != std::string::npos) a[f[k].substr(0, q)] = f[k].substr(q + 1); }
			Backdrop *b = nullptr;
			if (type == "parallax") {
				Parallax *p = new Parallax; b = p;
				p->name = styS(a, "texture");
				p->sub = findSub(styS(a, "_sub").c_str());
				{ std::string tt = styS(a, "_tint"); if (!tt.empty()) p->tintRGB = (uint32_t)strtoul(tt.c_str(), nullptr, 16) << 8; } // a white texture with a flat colour (the converter keeps one copy: tools/convert.py export_style)
				p->isAdditive = styS(a, "blendmode") == "additive";
				p->doFadeIn = styB(a, "fadeIn", false);
				p->opaqueTex = styS(a, "_opaque") == "1";
			} else {
				auto it = styFactories().find(type);
				if (it != styFactories().end()) b = it->second(a);
				if (!b) { b = new BackdropMissing; b->name = type; plat_log("style: %s not ported (%s)\n", type.c_str(), mapName); }
			}
			if (b->styType.empty()) b->styType = type;
			styApplyCommon(*b, a);
			(f[0] == "B" ? styBg : styFg).backdrops.emplace_back(b);
			b->renderer = f[0] == "B" ? &styBg : &styFg;
		}
	}
	// Only commit the atlas after the large background textures have had first choice of contiguous memory.
	if (!hasPages) plat_style_pages("none", 0);
}
void styleUpdate() { styBg.update(); styFg.update(); }
