// styleground.h - declarations from render/styleground.cpp that other modules use.
#pragma once

typedef std::map<std::string, std::string> StyAttrs;
float styF(const StyAttrs &a, const char *k, float d = 0.f);
std::string styS(const StyAttrs &a, const char *k, const char *d = "");
uint32_t styHex(const std::string &hex);
float styClampedMap(float val, float mn, float mx, float nmn = 0.f, float nmx = 1.f);
struct StyFader { // Backdrop.Fader
	struct Segment { float posFrom, posTo, from, to; };
	std::vector<Segment> segs;
	float value(float position) const { float n = 1.f; for (const Segment &s : segs) n *= styClampedMap(position, s.posFrom, s.posTo, s.from, s.to); return n; }
	void parse(const std::string &text) { // the fadex / fadey attribute: "n32-0,0-1:..." (ParseBackdrop)
		size_t i = 0;
		while (i <= text.size()) {
			size_t j = text.find(':', i); if (j == std::string::npos) j = text.size();
			std::string part = text.substr(i, j - i); i = j + 1;
			size_t c = part.find(','); if (c == std::string::npos || part.find(',', c + 1) != std::string::npos) continue;
			std::string a = part.substr(0, c), b = part.substr(c + 1);
			size_t d1 = a.find('-', 1), d2 = b.find('-', 1); if (d1 == std::string::npos || d2 == std::string::npos) continue;
			std::string a0 = a.substr(0, d1), a1 = a.substr(d1 + 1);
			int s0 = 1, s1 = 1; if (a0[0] == 'n') { s0 = -1; a0 = a0.substr(1); } if (a1[0] == 'n') { s1 = -1; a1 = a1.substr(1); }
			segs.push_back({(float)(s0 * atoi(a0.c_str())), (float)(s1 * atoi(a1.c_str())), (float)atof(b.substr(0, d2).c_str()), (float)atof(b.substr(d2 + 1).c_str())});
		}
	}
};
struct BackdropRenderer;
struct Backdrop {
	std::string name; std::set<std::string> tags; std::string styType; // styType: the lower-case backdrop type of the map (snowfg, windsnow, rain ...): no RTTI on 3DS
	float posX = 0, posY = 0, scrollX = 1, scrollY = 1, speedX = 0, speedY = 0;
	int colorA = 255; uint32_t colorRGB = 0xFFFFFF00; // Backdrop.Color: rgb (0xRRGGBB00) and the alpha byte (Color *= alpha truncates the bytes)
	bool loopX = true, loopY = true, flipX = false, flipY = false;
	std::unique_ptr<StyFader> fadeX, fadeY;
	float fadeAlphaMultiplier = 1.f, windMultiplier = 0.f;
	bool hasExclude = false, hasOnly = false; std::set<std::string> excludeFrom, onlyIn;
	std::string onlyIfFlag, onlyIfNotFlag, alsoIfFlag; int dreaming = -1; // -1: no condition
	bool visible = true, instantIn = true, instantOut = false, forceVisible = false;
	bool useSpritebatch = true;
	BackdropRenderer *renderer = nullptr;
	virtual ~Backdrop() {}
	virtual bool coversView() const { return false; } // draws an opaque rect over the whole 320x180 view first (the level background colour is then invisible there)
	bool isVisible() const { // Backdrop.IsVisible(level)
		if (forceVisible) return true;
		if (!onlyIfNotFlag.empty() && hasFlag(onlyIfNotFlag.c_str())) return false;
		if (!alsoIfFlag.empty() && hasFlag(alsoIfFlag.c_str())) return true;
		if (dreaming >= 0 && (dreaming != 0) != sessDreaming) return false;
		if (!onlyIfFlag.empty() && !hasFlag(onlyIfFlag.c_str())) return false;
		if (curRoom < 0 || curRoom >= (int)map.rooms.size()) return true;
		const std::string &lv = map.rooms[curRoom].name;
		if (hasExclude && excludeFrom.count(lv)) return false;
		if (hasOnly && !onlyIn.count(lv)) return false;
		return true;
	}
	virtual void update() {
		if (trans.active) { // Level.Transitioning
			if (instantIn && isVisible()) visible = true;
			if (instantOut && !isVisible()) visible = false;
		} else visible = isVisible();
	}
	virtual void beforeRender() {}
	virtual void render(float cx, float cy) { (void)cx; (void)cy; }
	virtual void ended() {}
	virtual bool additive() const { return false; } // Parallax.BlendState == Additive
	virtual bool isParallax() const { return false; }
	virtual bool coversScreen(float cx, float cy) const { (void)cx; (void)cy; return false; } // paints every pixel of the screen / Level target opaquely this frame
};
void styDrawTex(int sub, float x, float y, bool flipX, bool flipY, uint32_t tint = 0);
extern float styExtraTop , styExtraBottom;
struct Parallax : Backdrop { // Parallax.cs
	float camOffX = 0, camOffY = 0; // CameraOffset
	bool isAdditive = false, doFadeIn = false;
	uint32_t tintRGB = 0;   // a runtime colour (0xRRGGBB00; HeatWave's mist): drawn as a flat tint, the layer textures it is used on are white
	int sub = -1; // Texture
	float alpha = 1.f, fadeIn = 1.f;
	bool additive() const override { return isAdditive; }
	bool isParallax() const override { return true; }
	bool opaqueTex = false; // the converter's _opaque attribute: no pixel of the frame is transparent (false with older game files: nothing is left out)
	void place(float cx, float cy, float &px, float &py, int &a) const { // render's position (wrapped to the first repeat) and alpha byte
		const Sub &u = subs[sub]; float tw = (float)u.w, th = (float)u.h; // Texture.Width / Height: the frame size
		float vx = floorf(cx + camOffX), vy = floorf(cy + camOffY);
		px = floorf(posX - vx * scrollX); py = floorf(posY - vy * scrollY);
		float num = fadeIn * alpha * fadeAlphaMultiplier;
		if (fadeX) num *= fadeX->value(vx + 160.f);
		if (fadeY) num *= fadeY->value(vy + 90.f);
		a = colorA; if (num < 1.f) a = (int)((float)a * num); // Color *= num
		if (loopX) { while (px < 0.f) px += tw; while (px > 0.f) px -= tw; }
		if (loopY) { while (py < 0.f) py += th; while (py > 0.f) py -= th; while (py > -styExtraTop) py -= th; }
	}
	bool coversScreen(float cx, float cy) const override { // opaque texels, full alpha, normal blend, repeated both ways over rows -6 .. 188 (the screen is -5.6 .. 186.4, the Level target -6 .. 188)
		if (!opaqueTex || sub < 0 || isAdditive || tintRGB || !loopX || !loopY || plat_zoomOn) return false;
		const Sub &u = subs[sub]; if (u.w <= 0 || u.h <= 0 || u.tw != u.w || u.th != u.h) return false;
		float px, py; int a; place(cx, cy, px, py, a);
		if (a < 255 || py > -6.f) return false;
		float end = py; while (end < 180.f + styExtraBottom) end += (float)u.h; // the repeats render draws
		return end >= 188.f;
	}
	void update() override {
		Backdrop::update();
		posX += speedX * DT; posY += speedY * DT;
		posX += windMultiplier * windX * DT; posY += windMultiplier * windY * DT;
		if (doFadeIn) fadeIn = approach(fadeIn, visible ? 1.f : 0.f, DT); else fadeIn = visible ? 1.f : 0.f;
	}
	void render(float cx, float cy) override {
		if (sub < 0) return;
		const Sub &u = subs[sub]; float tw = (float)u.w, th = (float)u.h;
		float px, py; int a; place(cx, cy, px, py, a);
		if (a <= 1) return;
		float al = (float)a / 255.f;
		uint32_t tint = tintRGB ? (tintRGB | (uint32_t)(isAdditive ? 255.f * al * al + 0.5f : (float)a)) : 0; // additive: the alpha counts twice, as in the untinted path below
		plat_alpha = tint ? 1.f : isAdditive ? al * al : al; // XNA's additive blend is source alpha * premultiplied colour: the alpha counts twice
		for (float x = px; x < 320.f; x += tw) {
			for (float y = py; y < 180.f + styExtraBottom; y += th) {
				styDrawTex(sub, x, y, flipX, flipY, tint);
				if (!loopY) break;
			}
			if (!loopX) break;
		}
		plat_alpha = 1.f;
	}
};
struct BackdropRenderer {
	std::vector<std::unique_ptr<Backdrop>> backdrops;
	float fade = 0.f; uint32_t fadeColor = 0x000000FF;
	void clear() { backdrops.clear(); fade = 0.f; fadeColor = 0x000000FF; }
	void update() { for (auto &b : backdrops) b->update(); }
	void beforeRender() { for (auto &b : backdrops) b->beforeRender(); }
	void ended() { for (auto &b : backdrops) b->ended(); }
	template <class T> T *get() { for (auto &b : backdrops) if (T *t = dynamic_cast<T *>(b.get())) return t; return nullptr; }
	bool firstCoversView() const { for (auto &b : backdrops) if (b->visible) return b->coversView(); return false; }
	// The topmost visible layer that covers the screen, -1: none. The layers and the background colour under it cannot show.
	int coverIndex(float cx, float cy) const { for (int i = (int)backdrops.size() - 1; i >= 0; i--) if (backdrops[(size_t)i]->visible && backdrops[(size_t)i]->coversScreen(cx, cy)) return i; return -1; }
	void render(float cx, float cy) {
		bool add = false;
		const int cover = coverIndex(cx, cy);
		for (int i = 0; i < (int)backdrops.size(); i++) {
			Backdrop *b = backdrops[(size_t)i].get();
			if (!b->visible) continue;
			if (i < cover && b->isParallax()) continue; // hidden by the opaque layer above; only image layers are left out (drawing them changes no state)
			if (b->isParallax() && b->additive() != add) { add = b->additive(); plat_additive(add); }
			b->render(cx, cy);
		}
		if (add) plat_additive(false);
		if (fade > 0.f) rect(0.f, -styExtraTop, (float)VIEW_W, (float)VIEW_H + styExtraTop + styExtraBottom, (fadeColor & 0xFFFFFF00) | (uint32_t)(fminf(fade, 1.f) * 255.f));
	}
};
extern BackdropRenderer styBg, styFg;
extern uint32_t styBgColor;
typedef std::function<Backdrop *(const StyAttrs &)> StyFactory;
std::map<std::string, StyFactory> &styFactories();
struct StyReg { StyReg(const char *type, StyFactory f) { styFactories()[type] = f; } };
void styleUpdate();
