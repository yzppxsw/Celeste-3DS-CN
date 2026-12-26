// levelenter.cpp - LevelEnter (Celeste/LevelEnter.cs): the scene between "start chapter" and the level, with the first-visit Postcard (Celeste/Postcard.cs), the B-side
// title card (LevelEnter.BSideTitle), and the Prologue / Core vignettes (Celeste/IntroVignette.cs, Celeste/CoreVignette.cs). The Summit vignette lives in complete.cpp.
// Included from game.cpp after cutscenes/npc.cpp (PageText / pageLayout / PageXf) once ui.cpp, overworld.cpp (HiresSnow, FadeWipe, TextMenu) and the Gui art helpers exist.
// All layout is in the decompile's 1920x1080 HUD space (HS maps it to the 400x225 UI units). Coroutines are written as timer state machines with Monocle's Coroutine
// semantics (a wait is counted down in the following Updates, the routine resumes in the Update after it reached zero).
// Not ported: IntroVignette's sfx pause/resume are Audio::Pause/Resume on the one event instance (done); the Overworld snow that survives into the vignette is a fresh HiresSnow
// (the chapter panel start does not hand its snow over); Input.SetLightbarColor; the Postcard render target (its page is drawn straight to the screen through the same rotation,
// like the poem pages in cutscenes/npc.cpp); the postcard player name is SaveData.Instance.Name (the file name) when it can be displayed.
#include "game_internal.h"

// ---- FancyText.Text.Draw for the hi-res UI font: page space (HUD px) -> screen through PageXf (rotation about the glyph's own top-left). The layout (pageLayout) is in font units
// (UI_TEXT_K converts them to HUD px); fadeChars multiplies each glyph's alpha by its Char.Fade.
void hiPageText(const PageText &t, const PageXf &f, float lx, float ly, float jx, float jy, float scale, bool perLine, float alpha, bool fadeChars) {
	const float k = UI_TEXT_K; float widest = t.widest() * k, total = 0.f;
	for (float ls : t.lineScale) total += ls;
	std::vector<float> lineY((size_t)t.lines, 0.f);
	for (int i = 1; i < t.lines; i++) lineY[(size_t)i] = lineY[(size_t)i - 1] + (float)fontLine * k * t.lineScale[(size_t)i - 1] * scale;
	for (const TChar &c : t.chars) {
		if (c.kind != TChar::CHAR) continue;
		const Glyph *g = glyphFor(c.c); if (!g || !g->w || !g->h) continue;
		float val = scale * c.scale;
		float bx = perLine ? lx - jx * t.lineW[(size_t)c.line] * k * scale : lx - jx * widest * scale, by = ly - jy * total * (float)fontLine * k * scale + lineY[(size_t)c.line];
		float gx, gy; pageMap(f, bx + c.x * k * scale + (float)g->xo * k * val, by + ((float)g->yo + c.yoff) * k * val, gx, gy);
		float a = alpha * (fadeChars ? c.fade : 1.f);
		uint32_t col = (c.color & 0xFFFFFF00u) | (uint32_t)(((c.color & 0xFF) / 255.0f) * a * 255);
		drawCalls++;
		if (!glyphsHi.empty()) { const Glyph &h = glyphsHi[(size_t)(g - glyphs.data())]; if (h.w && h.h) plat_glyph_hi(h.x, h.y, h.w, h.h, gx * HS, gy * HS, g->w * val * k * f.scale * HS, g->h * val * k * f.scale * HS, col, f.rot); }
		else drawGlyph(g, gx * HS, gy * HS, val * k * f.scale * HS, val * k * f.scale * HS, f.rot, col);
	}
}
static uint32_t leWhite(float a) { if (a < 0.f) a = 0.f; if (a > 1.f) a = 1.f; return 0xFFFFFF00u | (uint32_t)(a * 255.f + 0.5f); }
// Dialog.Get(key): the pages (each non-empty dialog.txt line) of an entry, as text
std::vector<std::string> lePages(const char *key) {
	std::vector<std::string> out; std::string u = key; for (char &c : u) c = (char)toupper((unsigned char)c);
	(void)dialogClean(key); // loads dialog.txt
	std::string tag = "\n=" + u + "\n"; size_t p = dialogFile.find(tag); if (p == std::string::npos) return out; p += tag.size();
	while (p < dialogFile.size() && dialogFile[p] != '=') {
		size_t e = dialogFile.find('\n', p); if (e == std::string::npos) e = dialogFile.size();
		std::string line = dialogFile.substr(p, e - p); p = e + 1;
		size_t b1 = line.find('|'), b2 = b1 == std::string::npos ? b1 : line.find('|', b1 + 1), b3 = b2 == std::string::npos ? b2 : line.find('|', b2 + 1);
		if (b3 != std::string::npos) out.push_back(line.substr(b3 + 1));
	}
	return out;
}
std::string leName() { // SaveData.Instance.Name when the font can display it, else Dialog.Clean("FILE_DEFAULT")
	std::string n = prof.name; if (n.empty()) n = dialogClean("FILE_DEFAULT"); return n;
}
static float leApproach(float v, float t, float m) { return v < t ? fminf(v + m, t) : fmaxf(v - m, t); }

// ---- the scene
struct LevelEnterScene {
	enum Kind { LEVEL, INTRO, CORE } kind = LEVEL;
	int mapIdx = 0, area = 0, side = 0; bool done = false;
	// LevelEnter.Routine
	enum Phase { P_POST_WAIT, P_POST_IN, P_POST_HOLD, P_POST_CONFIRM, P_POST_OUT, P_POST_END, P_BS_IN, P_BS_HOLD1, P_BS_OUT, P_BS_HOLD2, P_END } phase = P_END;
	float wait = 0, ptimer = 0;
	// Postcard
	GuiTex postTex; float postW = 0, postH = 0, pAlpha = 1, pRot = 0, pX = 960, pY = 540, buttonEase = 0; bool pButton = false; int area_ = 0; PageText pText, pName; bool pVisible = false;
	// BSideTitle
	std::string bsTitle, bsMusicBy, bsArtist, bsAlbum; bool bsImage = false; GuiTex bsImg; float bsMusicByW = 0, bsFade[3] = {0, 0, 0}, bsOff[3] = {0, 0, 0}, bsOffset = 0;
	int bsFading[3] = {0, 0, 0}; float bsTarget[3] = {0, 0, 0}; bool bsShown = false;
	// IntroVignette / CoreVignette
	std::vector<PageText> vPages; int textPage = 0, textChar = 0; float textAlpha = 0, vfade = 0, pauseFade = 0, hudBg = 0, vtimer = 0, seqWait = 0; int seqPhase = 0;
	bool started = false, exiting = false, textDone = false; TextMenu *menu = nullptr; HiresSnow *snow = nullptr; ScreenWipe *wipe = nullptr; EventInstance *sfx = nullptr; bool startLevel = false, goMap = false;

	~LevelEnterScene() { delete menu; delete wipe; delete snow; }
	bool stepWait() { if (wait > 0.f) { wait -= RAW_DT; return false; } return true; } // Coroutine: waitTimer > 0 -> count down, resume the following Update
	void begin(int mapIdx_, int area_in, int side_in, Kind k, bool postcard, bool bside) {
		mapIdx = mapIdx_; area = area_in; side = side_in; kind = k;
		if (k == LEVEL) {
			if (postcard) { phase = P_POST_WAIT; wait = 1.f; area_ = area; }
			else if (bside) bsBegin();
			else phase = P_END;
			if (!postcard) return;
			postTex.load("ovr/postcard", 0, 0);
			if (postTex.sub >= 0) { postW = std::round(subs[postTex.sub].w / HS); postH = std::round(subs[postTex.sub].h / HS); }
			char key[40]; snprintf(key, sizeof key, "postcard_area_%d", area);
			std::string msg = dialogClean(key); // FancyText.Parse(msg, (Width - 120) / 0.7, -1, 1, Black * 0.6)
			pText = pageLayout(msg, ((postW - 120.f) / 0.7f) / UI_TEXT_K); for (TChar &c : pText.chars) c.fade = 1.f;
			pName = pageLayout(leName(), 100000.f); for (TChar &c : pName.chars) { c.fade = 1.f; c.color = 0x000000B3u; } // Black * 0.7
			return;
		}
		// Intro / Core: HudRenderer + HiresSnow, the text
		snow = new HiresSnow(); vfade = 0.f; // the Overworld's snow is not handed over: no black fade-in (Intro: snow != null)
		vPages.clear();
		for (const std::string &pg : lePages(k == INTRO ? "CH0_INTRO" : "APP_INTRO")) { PageText t = pageLayout(pg, 960.f / UI_TEXT_K); for (TChar &c : t.chars) { c.fade = 0.f; c.color = 0xD3D3D3FFu; } vPages.push_back(t); }
		if (k == INTRO) sfx = Audio::Play("event:/game/00_prologue/intro_vignette");
		seqWait = k == INTRO ? 3.f : 1.f; seqPhase = 0;
	}
	void bsBegin() {
		static const int remix[10] = {0, 0, 1, 2, 3, 4, 5, 6, 0, 7}; // Credits.Remixers[area - 1], Core (9) = 7
		static const char *rm[8] = {"Maxo", "Ben Prunty", "Christa Lee", "in love with a ghost", "2 Mello", "Jukio Kallio", "Kuraine", "image:matthewseiji"};
		bsArtist = rm[remix[area >= 0 && area < 10 ? area : 1]];
		if (bsArtist.compare(0, 6, "image:") == 0) { bsImage = true; bsImg.load(("gui/" + bsArtist.substr(6)).c_str(), 0, 0); }
		char k1[24], k2[32]; snprintf(k1, sizeof k1, "area_%d", area); snprintf(k2, sizeof k2, "area_%d_remix", area);
		bsTitle = dialogClean(k1) + " " + dialogClean(k2); bsMusicBy = dialogClean("remix_by") + " "; bsAlbum = dialogClean("remix_album");
		float w, h; uiHires = true; activeMeasure(bsMusicBy.c_str(), w, h); uiHires = false; bsMusicByW = w;
		phase = P_BS_IN; wait = 0.f; ptimer = 0.f; bsShown = true; bsStep = 0;
		Audio::Play("event:/ui/main/bside_intro_text");
		bsLaunch(0, 1.f);
	}
	int bsStep = 0;
	void bsLaunch(int i, float target) { bsFading[i] = 1; bsTarget[i] = target; } // Add(new Coroutine(FadeTo(i, target, 1)))
	void bsFadeUpdate() { // FadeTo: fade = Approach(fade, target, dt / duration); offsets by CubeIn
		for (int i = 0; i < 3; i++) if (bsFading[i]) {
			bsFade[i] = leApproach(bsFade[i], bsTarget[i], RAW_DT / 1.f);
			if (bsTarget[i] == 0.f) bsOff[i] = easeCubeIn(1.f - bsFade[i]) * 32.f; else bsOff[i] = -easeCubeIn(1.f - bsFade[i]) * 32.f;
			if (bsFade[i] == bsTarget[i]) bsFading[i] = 0;
		}
	}
	// ---- update
	void update() {
		uiHires = true;
		if (kind == LEVEL) updateLevel(); else updateVignette();
		uiHires = false;
	}
	void updateLevel() {
		if (bsShown) { bsOffset += RAW_DT * 32.f; bsFadeUpdate(); }
		if (pVisible) postcardUpdate();
		switch (phase) {
		case P_POST_WAIT: if (stepWait()) { pVisible = true; Audio::Play(postSfx(true).c_str()); postBegin(); phase = P_POST_IN; } break;
		case P_POST_IN: break; // postcardUpdate drives the ease
		case P_POST_HOLD: if (stepWait()) phase = P_POST_CONFIRM; break;
		case P_POST_CONFIRM: if (owIn.confirm) { Audio::Play("event:/ui/main/button_lowkey"); postOutBegin(); phase = P_POST_OUT; } break;
		case P_POST_OUT: break;
		case P_POST_END: if (stepWait()) { phase = P_END; if (side == 1) bsBegin(); } break;
		case P_BS_IN: // EaseIn: 0 at t0, 1 after 0.2, 2 after 0.4, total 2.4 s
			ptimer += RAW_DT;
			if (bsStep == 0 && ptimer > 0.2f) { bsLaunch(1, 1.f); bsStep = 1; }
			if (bsStep == 1 && ptimer > 0.4f) { bsLaunch(2, 1.f); bsStep = 2; }
			if (ptimer > 2.2f) { phase = P_BS_HOLD1; wait = 0.25f; }
			break;
		case P_BS_HOLD1: if (stepWait()) { // EaseOut
			phase = P_BS_OUT; ptimer = 0.f; bsStep = 0; bsLaunch(0, 0.f); } break;
		case P_BS_OUT:
			ptimer += RAW_DT;
			if (bsStep == 0 && ptimer > 0.2f) { bsLaunch(1, 0.f); bsStep = 1; }
			if (bsStep == 1 && ptimer > 0.4f) { bsLaunch(2, 0.f); bsStep = 2; }
			if (ptimer > 1.4f) { phase = P_BS_HOLD2; wait = 0.25f; }
			break;
		case P_BS_HOLD2: if (stepWait()) phase = P_END; break;
		case P_END: done = true; break; // Engine.Scene = new LevelLoader(session)
		}
	}
	// ---- Postcard
	std::string postSfx(bool in) { char b[64]; snprintf(b, sizeof b, "event:/ui/main/postcard_ch%d_%s", area_, in ? "in" : "out"); return b; }
	float pFrom[2], pTo[2], pRFrom = 0, pRTo = 0, pP = 0; float pOutFrom[2], pOutTo[2];
	void postBegin() { pFrom[0] = 960.f; pFrom[1] = 540.f + 200.f; pTo[0] = 960.f; pTo[1] = 540.f; pRFrom = -0.1f; pRTo = 0.05f; pP = 0.f; }
	void postOutBegin() { pOutFrom[0] = pX; pOutFrom[1] = pY; pOutTo[0] = 960.f; pOutTo[1] = 540.f - 200.f; pRFrom = pRot; pRTo = pRot + 0.1f; pP = 0.f; pButton = false; Audio::Play(postSfx(false).c_str()); }
	bool pOutDone = false, pEaseBtn = false; float pBtnWait = 0;
	void postcardUpdate() {
		if (phase == P_POST_IN) {
			pP += RAW_DT * 0.8f;
			if (pP < 1.f) { float e = easeCubeOut(pP); pX = pFrom[0] + (pTo[0] - pFrom[0]) * e; pY = pFrom[1] + (pTo[1] - pFrom[1]) * e; pAlpha = e; pRot = pRFrom + (pRTo - pRFrom) * e; }
			else { phase = P_POST_HOLD; wait = 0.75f; pEaseBtn = true; pBtnWait = 0.75f; } // Add(easeButtonIn); yield return 0.75
		} else if (phase == P_POST_OUT) {
			pP += RAW_DT;
			buttonEase = fmaxf(buttonEase - RAW_DT * 8.f, 0.f);
			if (pP < 1.f) { float e = easeCubeIn(pP); pX = pOutFrom[0] + (pOutTo[0] - pOutFrom[0]) * e; pY = pOutFrom[1] + (pOutTo[1] - pOutFrom[1]) * e; pAlpha = 1.f - e; pRot = pRFrom + (pRTo - pRFrom) * e; }
			else { pAlpha = 0.f; pVisible = false; phase = P_POST_END; wait = 1.2f; }
		}
		if (pEaseBtn && phase != P_POST_OUT) { // EaseButtinIn: wait 0.75, then buttonEase += dt * 2 up to 1
			if (pBtnWait > 0.f) pBtnWait -= RAW_DT; else if (buttonEase < 1.f) buttonEase += RAW_DT * 2.f;
		}
	}
	// ---- Intro / Core vignette
	void startGame() { // StartGame: stop the sfx, the fade wipe loads the level
		started = true; exiting = true; stopSfx();
		delete menu; menu = nullptr;
		wipe = new FadeWipe(false, [this]() { startLevel = true; });
	}
	void stopSfx() { if (sfx) { Audio::Stop(sfx, false); sfx = nullptr; } }
	void returnToMapStart() {
		stopSfx(); delete menu; menu = nullptr; exiting = true;
		wipe = new FadeWipe(false, [this]() { goMap = true; });
	}
	void openMenu() {
		Audio::Play("event:/ui/game/pause"); if (kind == INTRO && sfx) Audio::Pause(sfx);
		menu = new TextMenu();
		auto close = [this]() { pendingAct = 1; };
		menu->Add((new TextMenu::Button(dialogClean("intro_vignette_resume")))->Pressed(close));
		menu->Add((new TextMenu::Button(dialogClean("intro_vignette_skip")))->Pressed([this]() { pendingAct = 2; }));
		menu->Add((new TextMenu::Button(dialogClean("intro_vignette_quit")))->Pressed([this]() { pendingAct = 3; }));
		menu->OnCancel = menu->OnESC = menu->OnPause = close;
	}
	void textSequence() { // TextSequence: 0 wait, 1 next page / end, 2 typing the page, 3 hold 2.5, 4 fade out, 5 gap 0.5, 9 finished
		for (int guard = 0; guard < 8; guard++) {
			switch (seqPhase) {
			case 0: if (!stepWaitSeq()) return; seqPhase = 1; break;
			case 1:
				if (textPage >= (int)vPages.size()) { if (kind == CORE && !started) pendingAct = 2; textDone = true; seqPhase = 9; return; } // CoreVignette: if (!started) StartGame()
				textAlpha = 1.f; textChar = 0; seqPhase = 2; break;
			case 2: {
				PageText &pg = vPages[(size_t)textPage]; int n = 0; for (const TChar &c : pg.chars) if (c.kind == TChar::CHAR) n++;
				float ft = 1.f / (float)(n > 0 ? n : 1);
				for (;;) { // while ((c.Fade += dt / fadeTimePerCharacter) < 1) yield; c.Fade = 1
					int idx = 0; TChar *cur = nullptr; for (TChar &c : pg.chars) if (c.kind == TChar::CHAR) { if (idx++ == textChar) { cur = &c; break; } }
					if (!cur) { seqPhase = 3; seqWait = 2.5f; return; }
					cur->fade += RAW_DT / ft;
					if (cur->fade < 1.f) return;
					cur->fade = 1.f; textChar++;
				}
			}
			case 3: if (!stepWaitSeq()) return; seqPhase = 4; break;
			case 4: textAlpha -= RAW_DT; if (textAlpha > 0.f) return; textAlpha = 0.f; textPage++; seqPhase = 5; seqWait = 0.5f; return;
			case 5: if (!stepWaitSeq()) return; seqPhase = 1; break;
			default: return;
			}
		}
	}
	int pendingAct = 0; // 1 close the menu, 2 StartGame, 3 ReturnToMap: run after the menu's Update (the menu is removed at the end of the frame)
	bool stepWaitSeq() { if (seqWait > 0.f) { seqWait -= RAW_DT; return false; } return true; }
	void updateVignette() {
		if (!menu) {
			snow->update(); if (wipe) wipe->update();
			if (!exiting) {
				if (seqPhase != 9) textSequence();
				vtimer += RAW_DT;
				if (kind == INTRO && vtimer >= 18.683f && !started) startGame();
				if (!menu && !exiting && (kind == CORE || vtimer < 16.683f) && owIn.pause) openMenu();
			}
		} else if (!exiting) menu->update();
		if (pendingAct) { // the deferred menu actions
			int act = pendingAct; pendingAct = 0;
			if (act == 1) { Audio::Play("event:/ui/game/unpause"); if (kind == INTRO && sfx) Audio::Resume(sfx); delete menu; menu = nullptr; }
			else if (act == 2) { if (!started) startGame(); }
			else if (act == 3) returnToMapStart();
		}
		pauseFade = leApproach(pauseFade, menu ? 1.f : 0.f, RAW_DT * 8.f);
		hudBg = leApproach(hudBg, menu ? 0.6f : 0.f, RAW_DT * 3.f);
		vfade = leApproach(vfade, 0.f, RAW_DT);
		if (wipe && wipe->removed) { delete wipe; wipe = nullptr; }
		if (wipe) textAlpha = fminf(textAlpha, 1.f - wipe->Percent); // FadeWipe.OnUpdate: textAlpha = min(textAlpha, 1 - f)
	}
	// ---- render
	void render() {
		uiHires = true; plat_ui(true);
		rect(0, 0, UI_W, UI_H, 0x000000FF);
		if (kind == LEVEL) { renderLevel(); plat_stereo_layer(STEREO_CARD); } else renderVignette();
		plat_ui(false); uiHires = false;
	}
	void renderLevel() {
		if (bsShown && phase >= P_BS_IN) { // BSideTitle.Render
			float x = 60.f + bsOffset, y = 800.f;
			activeDraw(bsTitle.c_str(), x + bsOff[0], y, 0.f, 0.f, 1.f, leWhite(bsFade[0]));
			activeDraw(bsMusicBy.c_str(), x + bsOff[1], y + 60.f, 0.f, 0.f, 1.f, leWhite(bsFade[1]));
			if (bsImage) guiDraw(bsImg, x + bsMusicByW + bsOff[1], y + 68.f, 0.f, 0.f, bsFade[1], 1.f);
			else activeDraw(bsArtist.c_str(), x + bsMusicByW + bsOff[1], y + 60.f, 0.f, 0.f, 1.f, leWhite(bsFade[1]));
			activeDraw(bsAlbum.c_str(), x + bsOff[2], y + 120.f, 0.f, 0.f, 1.f, leWhite(bsFade[2]));
		}
		if (!pVisible || postTex.sub < 0) return;
		guiDraw(postTex, pX, pY, 0.5f, 0.5f, pAlpha, 1.f, pRot); // the page target, drawn centred with the rotation
		PageXf f; f.px = pX; f.py = pY; f.rot = pRot; f.scale = 1.f; f.ox = postW / 2.f; f.oy = postH / 2.f;
		hiPageText(pName, f, 115.f, 30.f, 0.f, 0.f, 0.9f, false, pAlpha, false);
		hiPageText(pText, f, postW / 2.f, postH / 2.f + 40.f, 0.5f, 0.5f, 0.7f, true, pAlpha, false); // DrawJustifyPerLine
		if (buttonEase > 0.f) { guiButtonsLoad(); float e = easeCubeOut(buttonEase > 1.f ? 1.f : buttonEase); guiDraw(guiButton(BTN_CONFIRM), 1920.f - 120.f, 1080.f - 100.f - 20.f * e, 0.5f, 0.5f, e, 1.f); }
	}
	void renderVignette() {
		if (hudBg > 0.f) rect(0, 0, UI_W, UI_H, owRGBA(0x000000, hudBg));
		if (menu) menu->render();
		snow->render();
		plat_stereo_layer(STEREO_SCENERY);
		if (vfade > 0.f) rect(0, 0, UI_W, UI_H, owRGBA(0x000000, vfade));
		if (textPage < (int)vPages.size() && textAlpha > 0.f && textPage >= 0) { PageXf f; hiPageText(vPages[(size_t)textPage], f, 960.f, 540.f, 0.5f, 0.5f, 1.f, false, textAlpha * (1.f - pauseFade), true); }
		if (wipe) wipe->renderFit();
	}
};
// ------------------------------------------------------------------ Postcard (Celeste/Postcard.cs): the entity of OverworldLoader (CSIDES / VARIANTS cards); LevelEnterScene above carries its own copy of the same logic for the chapter cards
PostcardScreen *postcardNew(const char *key, const char *sfxIn, const char *sfxOut) { PostcardScreen *p = new PostcardScreen(); p->ctor(key, sfxIn, sfxOut); return p; }
Coro postcardDisplay(PostcardScreen *p) { return p->displayRoutine(); }
void postcardRender(PostcardScreen *p) { if (p) p->render(); }
void postcardTick(PostcardScreen *p) { if (p) p->tick(); }
void postcardFree(PostcardScreen *p) { delete p; }
static LevelEnterScene *levelEnter = nullptr;
void levelEnterRender() { if (levelEnter) levelEnter->render(); }
void levelEnterUpdate() {
	if (!levelEnter) return;
	LevelEnterScene &le = *levelEnter;
	le.update();
	if (le.done || le.startLevel || le.goMap) {
		bool map = le.goMap; bool toQuit = prof.area[0].completed != 0; HiresSnow *snow = le.snow; le.snow = nullptr;
		delete levelEnter; levelEnter = nullptr;
		if (map) { if (toQuit) { delete snow; returnToMap(); } else overworldBegin(0 /* SM_TITLESCREEN */, false, snow); }
		else { delete snow; beginChapterNow(); }
	}
}
// LevelEnter.Go: true when a scene was started (the caller waits for it), false to start the level at once
bool levelEnterBegin(int mapIdx, int side, bool fresh) {
	int area = mapAreaNumber(mapIdx);
	LevelEnterScene::Kind kind = LevelEnterScene::LEVEL;
	if (fresh && area == 0) kind = LevelEnterScene::INTRO;
	else if (fresh && area == 9 && side == 0) kind = LevelEnterScene::CORE;
	bool postcard = fresh && side == 0 && area >= 1 && area <= 6 && areaSave(mapIdx).completed == 0; // !Areas[id].Modes[0].Completed
	bool bside = fresh && side == 1;
	if (kind == LevelEnterScene::LEVEL && !postcard && !bside) return false;
	delete levelEnter; levelEnter = new LevelEnterScene(); levelEnter->begin(mapIdx, area, side, kind, postcard, bside);
	uiMode = UI_LEVELENTER;
	return true;
}

// ---- SaveLoadIcon (Celeste/SaveLoadIcon.cs): Tags HUD | FrozenUpdate | PauseUpdate | Global, Depth -1000000, Position (1760, 920), Sprite "save" (SpritesGui.xml: start 0-11 @0.04 -> idle 11, end 11-20 @0.08),
// raw delta time. The port's saves are synchronous, so Show and Hide come in the same frame: Routine plays "start", waits 0.25 s, sees display == false, plays "end", waits 0.5 s and goes
// (no wiggle: the 1 s wiggle timer only runs while the icon is displayed). Not ported: the GameLoader / FileErrorOverlay uses of the icon.
static struct { int phase = 0; float t = 0; } sli; // 0 off, 1 start, 2 end
void saveIconShow() { sli.phase = 1; sli.t = 0.f; } // SaveLoadIcon.Show replaces a showing one
void saveIconUpdate() {
	if (sli.phase == 0) return;
	sli.t += RAW_DT;
	if (sli.phase == 1 && sli.t >= 0.25f) { sli.phase = 2; sli.t = 0.f; }
	else if (sli.phase == 2 && sli.t >= 0.5f) { sli.phase = 0; sli.t = 0.f; }
}
void saveIconRender() {
	if (sli.phase == 0) return;
	int frame = sli.phase == 1 ? (int)fminf(sli.t / 0.04f, 11.f) : 11 + (int)fminf(sli.t / 0.08f, 9.f);
	char nm[32]; snprintf(nm, sizeof nm, "gui/save/%02d", frame);
	GuiTex g; g.load(nm, 0, 0); if (g.sub < 0) return;
	bool hires = uiHires; uiHires = true; plat_ui(true);
	guiDraw(g, 1760.f, 920.f, 0.5f, 0.5f, 1.f, 1.f);
	plat_ui(false); uiHires = hires;
}
