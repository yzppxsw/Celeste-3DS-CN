// complete.h - declarations from ui/complete.cpp that other modules use.
#pragma once

struct SpotlightWipe : ScreenWipe {
	static inline float FocusX = 160.f, FocusY = 90.f, Modifier = 0.f; // game pixels
	SpotlightWipe(bool wipeIn, std::function<void()> onComplete = nullptr) : ScreenWipe(wipeIn, onComplete) { Duration = 1.8f; Modifier = 0.f; }
	void render() override {
		if (removed) return;
		float num = WipeIn ? Percent : 1.f - Percent, num3 = 288.f + Modifier;
		float radius = num < 0.2f ? easeCubeInOut(num / 0.2f) * num3 : (!(num < 0.8f) ? num3 + (num - 0.8f) / 0.2f * (1920.f - num3) : num3);
		owDrawSpotlight((assists().MirrorMode ? 320.f - FocusX : FocusX) * 6.f, FocusY * 6.f, radius, 1.f); // MirrorMode: focusPoint.X = 320 - X // DrawSpotlight(FocusPoint * 6, radius, WipeColor)
	}
};
struct CsImage { std::string name; int origW = 0, origH = 0, w = 0, h = 0, texW = 0, texH = 0, dx = 0, dy = 0, handle = -1; };
struct CsLayerDef { bool ui = false; float x = 0, y = 0, scrollX = 0, scrollY = 0, alpha = 1, speedX = 0, speedY = 0, scale = 1, fps = 6; std::vector<std::string> ids; };
struct CsScreenDef { float sx = 0, sy = 0, cx = 0, cy = 0, ox = 0, oy = 0; std::vector<CsLayerDef> layers; std::map<std::string, CsImage> images; };
extern std::map<std::string, CsScreenDef> csScreens;
std::string csImageName(const std::string &screen, const std::string &id, float scale);
void csLoadDefs();
struct CompleteRenderer : OwEntity {
	struct Layer { const CsLayerDef *def; std::vector<CsImage *> images; float frame = 0, offX = 0, offY = 0, posX = 0, posY = 0; };
	std::vector<Layer> layers; std::string screen;
	float fadeAlpha = 1.f, controlScrollX = 0, controlScrollY = 0, controlMult = 0, SlideDuration = 1.5f;
	float ScrollX = 0, ScrollY = 0, StartX = 0, StartY = 0, CenterX = 0, CenterY = 0, OffsetX = 0, OffsetY = 0;
	std::function<void()> RenderUI, RenderPostUI; bool HasUI = false; bool *finishedSlide;
	CompleteRenderer(const std::string &name, float delay, bool *done) : screen(name), finishedSlide(done) {
		csLoadDefs();
		auto it = csScreens.find(name);
		if (it != csScreens.end()) {
			CsScreenDef &d = it->second;
			StartX = d.sx; StartY = d.sy; CenterX = d.cx; CenterY = d.cy; OffsetX = d.ox; OffsetY = d.oy;
			for (const CsLayerDef &l : d.layers) {
				Layer ly; ly.def = &l; ly.posX = l.x + (l.ui ? 0.f : OffsetX); ly.posY = l.y + (l.ui ? 0.f : OffsetY); // ImageLayer: Position += offset
				if (l.ui) HasUI = true;
				else for (const std::string &id : l.ids) {
					CsImage *im = nullptr; auto f = d.images.find(csImageName(name, id, l.scale));
					if (f != d.images.end()) { im = &f->second; if (im->handle < 0) im->handle = plat_img_load(im->name.c_str()); if (im->handle < 0) im = nullptr; }
					ly.images.push_back(im);
				}
				layers.push_back(ly);
			}
		}
		ScrollX = StartX; ScrollY = StartY;
		addCoro(slideRoutine(delay));
	}
	~CompleteRenderer() { dispose(); }
	void dispose() { auto it = csScreens.find(screen); if (it == csScreens.end()) return; for (auto &kv : it->second.images) if (kv.second.handle >= 0) { plat_img_free(kv.second.handle); kv.second.handle = -1; } layers.clear(); }
	Coro slideRoutine(float delay) {
		co_await waitSeconds(delay);
		for (float p = 0.f; p < 1.f; p += DT / SlideDuration) {
			co_await waitFrame();
			ScrollX = owLerp(StartX, CenterX, easeSineOut(p)); ScrollY = owLerp(StartY, CenterY, easeSineOut(p));
			fadeAlpha = calcLerpClamp(1.f, 0.f, p * 2.f);
		}
		ScrollX = CenterX; ScrollY = CenterY; fadeAlpha = 0.f;
		co_await waitSeconds(0.2f);
		*finishedSlide = true;
		while (true) { controlMult = approach(controlMult, 1.f, 5.f * DT); co_await waitFrame(); }
	}
	void update() override {
		float vx = owIn.aimX, vy = owIn.aimY; // Input.Aim + Input.MountainAim (no right stick on the 3DS)
		float len = sqrtf(vx * vx + vy * vy); if (len > 1.f) { vx /= len; vy /= len; }
		vx *= 200.f; vy *= 200.f;
		controlScrollX = approach(controlScrollX, vx, 600.f * DT); controlScrollY = approach(controlScrollY, vy, 600.f * DT);
		for (Layer &l : layers) { l.frame += DT * l.def->fps; l.offX += l.def->speedX * DT; l.offY += l.def->speedY * DT; } // ImageLayer.Update
		OwEntity::update(); // routine.Update
	}
	// Draws the `clip` rect (original pixels, may wrap around the image: SamplerState.LinearWrap) at HUD position (x, y) at the layer scale
	static void drawWrapped(const CsImage &im, float scale, float clipX, float clipY, float clipW, float clipH, float x, float y, float alpha, bool flip = false) {
		float kx = (float)im.w / (float)im.origW, ky = (float)im.h / (float)im.origH, dk = scale * HS;
		float sx = clipX * kx, sy = clipY * ky, sw = clipW * kx, sh = clipH * ky;
		sx = fmodf(sx, (float)im.w); if (sx < 0) sx += (float)im.w;
		sy = fmodf(sy, (float)im.h); if (sy < 0) sy += (float)im.h;
		float dy = y * HS;
		float totalW = clipW / kx * dk; // flip: the whole clip rect mirrored inside its destination, so every chunk lands on the opposite side of it
		for (float remY = sh; remY > 0.001f;) {
			float chY = fminf(remY, (float)im.h - sy), dx = x * HS, cx = sx, off = 0.f;
			for (float remX = sw; remX > 0.001f;) {
				float chX = fminf(remX, (float)im.w - cx);
				plat_img_draw(im.handle, cx, sy, chX, chY, flip ? x * HS + totalW - off - chX / kx * dk : dx, dy, chX / kx * dk, chY / ky * dk, alpha, flip);
				dx += chX / kx * dk; off += chX / kx * dk; remX -= chX; cx = 0.f;
			}
			dy += chY / ky * dk; remY -= chY; sy = 0.f;
		}
	}
	void render() override { // RenderContent
		float scrollX = -ScrollX - controlScrollX * controlMult, scrollY = -ScrollY - controlScrollY * controlMult;
		for (Layer &l : layers) {
			if (l.def->ui) { plat_stereo_layer(STEREO_SKY); if (RenderUI) RenderUI(); continue; }
			float vx = l.posX, vy = l.posY;
			if (l.def->scrollX != 0.f || l.def->scrollY != 0.f) { vx = owLerp(l.posX, l.posX + scrollX, l.def->scrollX); vy = owLerp(l.posY, l.posY + scrollY, l.def->scrollY); }
			vx = floorf(vx); vy = floorf(vy);
			if (l.images.empty()) continue;
			CsImage *im = l.images[(int)fmodf(l.frame, (float)l.images.size())];
			if (!im) continue;
			float s = l.def->scale;
			const bool mir = assists().MirrorMode != 0;
			if (mir) { vx = 1920.f - vx - (float)im->dx * s - (float)im->origW * s; vy += (float)im->dy * s; } // MirrorMode: val.X = 1920 - val.X - DrawOffset.X * Scale - Texture.Width * Scale
			else { vx += (float)im->dx * s; vy += (float)im->dy * s; } // val += mTexture.DrawOffset * Scale
			drawCalls++;
			drawWrapped(*im, s, (float)(int)(-l.offX / s) + 1.f, (float)(int)(-l.offY / s) + 1.f, (float)im->origW - 2.f, (float)im->origH - 2.f, vx, vy, l.def->alpha, mir);
		}
		if (!HasUI) plat_stereo_layer(STEREO_SKY);
		if (RenderPostUI) RenderPostUI();
		if (fadeAlpha > 0.f) rect(0, 0, UI_W, UI_H, owRGBA(0x000000, fadeAlpha));
	}
};
void speedrunCalculateBaseSizes();
void versionNumberAndVariants(const std::string &version, float ease, float alpha);
void speedrunDrawTime(float x, float y, const std::string &timeString, float scale = 1.f, float alpha = 1.f);
std::string completeFileTime(uint64_t ticks);
void areaCompleteInfo(float ease, const std::string &chapterStr, const std::string &fileStr, const std::string &chapterText, const std::string &version);
struct AreaCompleteScene {
	enum { LEVELEXIT, SCREEN, EXIT_INTERLUDE };
	int phase = LEVELEXIT; bool interlude = false;
	int area = 0, mode = 0; float timer = 0.f;
	HiresSnow *snow = nullptr, *outSnow = nullptr; FadeWipe *inWipe = nullptr; ScreenWipe *outWipe = nullptr;
	bool finishedSlide = false, canConfirm = true; float speedrunTimerDelay = 1.1f, speedrunTimerEase = 0.f;
	std::string chapterStr, fileStr, chapterText, version = "1.4.0.0";
	CompleteRenderer *complete = nullptr; AreaCompleteTitle *title = nullptr;
	bool wantOverworld = false, wantCredits = false; HiresSnow *handoff = nullptr; // the owner starts the Overworld (OverworldLoader(AreaComplete, snow)) after update()
	AreaCompleteScene(int area_, int mode_, bool interlude_, HiresSnow *levelSnow) : interlude(interlude_), area(area_), mode(mode_) { // LevelExit.Begin
		bool own = levelSnow == nullptr;
		snow = own ? new HiresSnow() : levelSnow;
		if (!interlude) { snow->DirX = 0.f; snow->DirY = 16.f; if (own) snow->reset(); }
		inWipe = own ? new FadeWipe(true) : nullptr; // new FadeWipe(this, wipeIn: true)
		if (!interlude) { // LoadCompleteThread: CompleteScreenXml + the atlas
			csLoadDefs();
		}
	}
	~AreaCompleteScene() { delete complete; delete title; delete snow; delete outSnow; delete inWipe; delete outWipe; }
	void beginScreen() { // new AreaComplete(session, xml, atlas, snow)
		static const char *names[10] = {"", "ForsakenCity", "OldSite", "CelestialResort", "Cliffside", "MirrorTemple", "Fall", "Summit", "", "Core"};
		uiHires = true;
		if (area != 7) {
			char key[48]; snprintf(key, sizeof key, "areacomplete_%s%s", mode == 0 ? "normal" : mode == 1 ? "bside" : "cside", completeFullClear ? "_fullclear" : "");
			std::string text = dialogClean(key);
			float w, h; activeMeasure(text.c_str(), w, h);
			float scale = fminf(1600.f / w, 3.f);
			title = new AreaCompleteTitle(960.f, 200.f, text, scale);
		}
		complete = new CompleteRenderer(names[area], 1.f, &finishedSlide);
		if (title) complete->RenderUI = [this]() { title->drawLineUI(); };
		complete->RenderPostUI = [this]() { renderUI(); };
		chapterStr = fmtTimeStr(sess.time); fileStr = completeFileTime(prof.time); chapterText = dialogClean("OPTIONS_SPEEDRUN_CHAPTER") + ":";
		speedrunCalculateBaseSizes();
		phase = SCREEN; timer = 0.f;
		uiHires = false;
	}
	static std::string fmtTimeStr(uint64_t t) { char b[48]; fmtTime(t, b, sizeof b); return b; } // ShortGameplayFormat
	void renderUI() { // AreaComplete.RenderUI
		areaCompleteInfo(speedrunTimerEase, chapterStr, fileStr, chapterText, version);
		if (complete->HasUI && title) title->render();
	}
	void update() {
		uiHires = true;
		if (phase == LEVELEXIT) { // LevelExit.Update + Routine
			timer += DT;
			if (inWipe) inWipe->update();
			snow->update();
			if (interlude) { phase = EXIT_INTERLUDE; handoff = snow; snow = nullptr; wantOverworld = true; } // Engine.Scene = overworldLoader
			else if (timer >= 3.3f) beginScreen(); // MinTimeForCompleteScreen
		} else if (phase == SCREEN) {
			complete->update();
			snow->update();
			if (outSnow) outSnow->update();
			if (outWipe) outWipe->update();
			if (owIn.confirm && finishedSlide && canConfirm) {
				canConfirm = false;
				if (area == 7 && mode == 0) { outWipe = new FadeWipe(false, [this]() { wantCredits = true; }); } // Session.Level = "credits-summit", LevelLoader + CS07_Credits
				else {
				outSnow = new HiresSnow(); outSnow->Alpha = 0.f;
				outWipe = new FadeWipe(false, [this]() { handoff = outSnow; outSnow = nullptr; handoff->AttachAlphaTo = nullptr; handoff->Alpha = 1.f; wantOverworld = true; }); // Engine.Scene = new OverworldLoader(AreaComplete, outSnow)
				outSnow->AttachAlphaTo = outWipe;
				}
			}
			snow->Alpha = approach(snow->Alpha, 0.f, DT * 0.5f);
			snow->DirY = approach(snow->DirY, 1.f, DT * 24.f);
			speedrunTimerDelay -= DT;
			if (speedrunTimerDelay <= 0.f) speedrunTimerEase = approach(speedrunTimerEase, 1.f, DT * 2.f);
			if (title) title->update();
			timer += DT;
		}
		uiHires = false;
	}
	void render() {
		uiHires = true; plat_ui(true);
		if (phase == LEVELEXIT || !complete) { // LevelExit: black, the snow and the fade-in wipe
			rect(0, 0, UI_W, UI_H, 0x000000FF);
			if (snow) snow->render();
			plat_stereo_layer(STEREO_SCENERY);
			if (inWipe) inWipe->renderFit();
		} else {
			complete->render();
			snow->render();
			if (outWipe) outWipe->renderFit();
			if (outSnow) outSnow->render();
		}
		plat_ui(false); uiHires = false;
	}
	bool completeFullClear = false;
};
extern AreaCompleteScene *areaComplete;
