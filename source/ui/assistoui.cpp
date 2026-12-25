// assistoui.cpp - OuiAssistMode (Celeste/OuiAssistMode.cs): the Assist Mode explanation pages and the "turn it on?" question opened from a file slot's Assist button.
// Included from game.cpp after levelenter.cpp (hiPageText / PageText). Class by class from the decompile; the FancyText pages use the textbox layout (layoutLine).
// Not ported: the FMOD parameter "assist_progress" of the whistle sfx is set (Audio::SetParameter) but the pre-rendered event has no such parameter, so it has no effect.
#include "game_internal.h"

PageText assistLayout(const std::string &text, float maxW, uint32_t color) { // FancyText.Parse(text, maxW, linesPerPage -1, startFade 1, color)
	std::vector<LPage> pages; lfMaxW = maxW; lfLines = 100000; lfColor = color;
	layoutLine(pages, "", 't', "", text);
	lfMaxW = -1; lfLines = -1; lfColor = 0;
	PageText t; if (pages.empty()) return t;
	LPage &p = pages[0]; t.chars = p.chars; t.lineScale = p.lineScale; t.lines = p.lines; t.lineW.assign((size_t)p.lines, 0.f);
	for (const TChar &c : t.chars) if (c.kind == TChar::CHAR) { const Glyph *g = glyphFor(c.c); if (g) t.lineW[(size_t)c.line] = fmaxf(t.lineW[(size_t)c.line], c.x + (float)g->xadv * c.scale); }
	return t;
}

struct OuiAssistMode : Oui {
	static const int Kind = OUI_ASSISTMODE_KIND;
	struct Page { PageText Text; float Ease = 0.f, Direction = 0.f; };
	FsSlot *FileSlot = nullptr;
	float fade = 0.f;
	std::vector<Page> pages;
	int pageIndex = 0, questionIndex = 1; float questionEase = 0.f; int wiggler; float dot = 0.f;
	PageText questionText;
	uint32_t iconColor = 0x44adf7FFu; // Calc.HexToColor("44adf7")
	float leftArrowEase = 0.f, rightArrowEase = 0.f;
	EventInstance *mainSfx = nullptr;
	GuiTex dotTex, dotArrowTex, assistModeTex;
	static constexpr float textScale = 0.8f;

	OuiAssistMode() {
		kind = Kind; Visible = false; wiggler = addWiggler(0.4f, 4.f);
		dotTex.load("gui/dot", 64, 64); dotArrowTex.load("gui/dotarrow", 64, 64); assistModeTex.load("gui/assistmode", 380, 380);
	}
	Coro enter(Oui *from) override {
		Focused = false; Visible = true; pageIndex = 0; questionIndex = 1; questionEase = 0.f; dot = 0.f;
		{ std::vector<std::string> ask = lePages("ASSIST_ASK"); questionText = assistLayout(ask.empty() ? std::string() : ask[0], 1600.f, 0xFFFFFFFFu); }
		if (!FileSlot->AssistModeEnabled) {
			for (int i = 0;; i++) {
				char key[32]; snprintf(key, sizeof key, "ASSIST_MODE_%d", i);
				std::vector<std::string> pg = lePages(key); if (pg.empty()) break; // Dialog.Has
				Page page; page.Text = assistLayout(pg[0], 2000.f, 0xFFFFFFE6u); page.Ease = 0.f; pages.push_back(page); // Color.White * 0.9
			}
			if (!pages.empty()) pages[0].Ease = 1.f;
			mainSfx = Audio::CreateInstance("event:/ui/main/assist_info_whistle"); if (mainSfx) Audio::start(mainSfx);
		} else questionEase = 1.f;
		while (fade < 1.f) { fade += DT * 4.f; co_await waitFrame(); }
		Focused = true;
		addCoro(inputRoutine());
	}
	Coro leave(Oui *next) override {
		Focused = false;
		while (fade > 0.f) { fade -= DT * 4.f; co_await waitFrame(); }
		if (mainSfx) { Audio::release(mainSfx); mainSfx = nullptr; }
		pages.clear();
		Visible = false;
	}
	void sfxProgress(float v) { if (mainSfx) Audio::SetParameter(mainSfx, "assist_progress", v); }
	Coro inputRoutine() {
		while (true) {
			if (owIn.cancel) {
				Focused = false; ow->gotoUI<OuiFileSelect>(); Audio::Play("event:/ui/main/button_back", 0.f, 0.f); sfxProgress(6.f);
				co_return;
			}
			int was = pageIndex;
			if ((owIn.confirm || owIn.right) && pageIndex < (int)pages.size()) { pageIndex++; Audio::Play("event:/ui/main/rollover_down", 0.f, 0.f); sfxProgress((float)pageIndex); }
			else if (owIn.left && pageIndex > 0) { Audio::Play("event:/ui/main/rollover_up", 0.f, 0.f); pageIndex--; }
			if (was != pageIndex) {
				if (was < (int)pages.size()) {
					pages[(size_t)was].Direction = (float)sgn((float)(was - pageIndex));
					while ((pages[(size_t)was].Ease = approach(pages[(size_t)was].Ease, 0.f, DT * 8.f)) != 0.f) co_await waitFrame();
				} else {
					while ((questionEase = approach(questionEase, 0.f, DT * 8.f)) != 0.f) co_await waitFrame();
				}
				if (pageIndex < (int)pages.size()) {
					pages[(size_t)pageIndex].Direction = (float)sgn((float)(pageIndex - was));
					while ((pages[(size_t)pageIndex].Ease = approach(pages[(size_t)pageIndex].Ease, 1.f, DT * 8.f)) != 1.f) co_await waitFrame();
				} else {
					while ((questionEase = approach(questionEase, 1.f, DT * 8.f)) != 1.f) co_await waitFrame();
				}
			}
			if (pageIndex >= (int)pages.size()) {
				if (owIn.confirm) break;
				if (owIn.up && questionIndex > 0) { Audio::Play("event:/ui/main/rollover_up", 0.f, 0.f); questionIndex--; wigglers[wiggler].start(); }
				else if (owIn.down && questionIndex < 1) { Audio::Play("event:/ui/main/rollover_down", 0.f, 0.f); questionIndex++; wigglers[wiggler].start(); }
			}
			co_await waitFrame();
		}
		FileSlot->AssistModeEnabled = questionIndex == 0;
		if (FileSlot->AssistModeEnabled) FileSlot->VariantModeEnabled = false;
		FileSlot->CreateButtons();
		Focused = false;
		ow->gotoUI<OuiFileSelect>();
		Audio::Play(questionIndex == 0 ? "event:/ui/main/assist_button_yes" : "event:/ui/main/assist_button_no", 0.f, 0.f);
		sfxProgress(questionIndex == 0 ? 4.f : 5.f);
	}
	void update() override {
		dot = approach(dot, (float)pageIndex, DT * 8.f);
		leftArrowEase = approach(leftArrowEase, pageIndex > 0 ? 1.f : 0.f, DT * 4.f);
		rightArrowEase = approach(rightArrowEase, pageIndex < (int)pages.size() ? 1.f : 0.f, DT * 4.f);
		OwEntity::update();
	}
	uint32_t SelectionColor(bool selected) { // TextMenu.HighlightColorA / B * fade, White * fade
		if (selected) { bool between = fmodf(ow->TimeActive, 0.2f) > 0.1f; return owRGBA((settings.DisableFlashes || between) ? 0x84FF54u : 0xFCFF59u, fade); }
		return owRGBA(0xFFFFFFu, fade);
	}
	static void drawTexCentered(const GuiTex &t, float x, float y, float alpha, uint32_t tint, float scx, float scy) { // MTexture.DrawCentered(position, color, scale)
		if (t.sub < 0 || alpha <= 0.f) return;
		const Sub &u = subs[t.sub]; drawCalls++; plat_alpha = alpha;
		plat_draw(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, u.w / 2.0f, u.h / 2.0f, scx, scy, tint);
		plat_alpha = 1.f;
	}
	void render() override {
		if (!Visible) return;
		rect(-10.f * HS, -10.f * HS, 1940.f * HS, 1100.f * HS, owRGBA(0x000000, fade * 0.9f)); // Draw.Rect(-10, -10, 1940, 1100, Black * fade * 0.9)
		PageXf id;
		for (size_t i = 0; i < pages.size(); i++) {
			Page &page = pages[i]; float num = easeCubeOut(page.Ease);
			if (num > 0.f) hiPageText(page.Text, id, 960.f + page.Direction * (1.f - num) * 256.f, 620.f, 0.5f, 0.f, textScale, true, num * fade, false); // DrawJustifyPerLine
		}
		if (questionEase > 0.f) {
			float num2 = easeCubeOut(questionEase), num3 = wigglers[wiggler].Value * 8.f;
			float vx = 960.f + (1.f - num2) * 256.f, vy = 620.f, lineHeight = activeLineHeight();
			hiPageText(questionText, id, vx, vy, 0.5f, 0.f, 1.f, true, num2 * fade, false);
			uint32_t stroke = owRGBA(0x000000, num2 * fade);
			activeDraw(dialogClean("ASSIST_YES").c_str(), vx + (questionIndex == 0 ? num3 : 0.f) * 1.2f * num2, vy + lineHeight * 1.4f + 10.f, 0.5f, 0.f, 0.8f, SelectionColor(questionIndex == 0), 2.f, stroke);
			activeDraw(dialogClean("ASSIST_NO").c_str(), vx + (questionIndex == 1 ? num3 : 0.f) * 1.2f * num2, vy + lineHeight * 2.2f + 20.f, 0.5f, 0.f, 0.8f, SelectionColor(questionIndex == 1), 2.f, stroke);
		}
		if (!pages.empty()) {
			int num4 = (int)pages.size() + 1, dotW = 64, num5 = dotW * num4; // GFX.Gui["dot"].Width
			float v2x = 960.f, v2y = 960.f - 40.f * easeCubeOut(fade), half = (float)(-num5 / 2);
			for (int j = 0; j < num4; j++) drawTexCentered(dotTex, v2x + half + (float)dotW * ((float)j + 0.5f), v2y, 0.25f, 0, 1.f, 1.f);
			float yy = fmodf(dot, 1.f) <= 0.5f ? fmodf(dot, 1.f) * 2.f : 1.f - (fmodf(dot, 1.f) - 0.5f) * 2.f; // Calc.YoYo
			drawTexCentered(dotTex, v2x + half + (float)dotW * (dot + 0.5f), v2y, 1.f, iconColor, 1.f + yy * 4.f, 1.f);
			drawTexCentered(dotArrowTex, v2x + (float)(-num5 / 2 - 50), v2y + 32.f * (1.f - easeCubeOut(leftArrowEase)), leftArrowEase, iconColor, -1.f, 1.f);
			drawTexCentered(dotArrowTex, v2x + (float)(num5 / 2 + 50), v2y + 32.f * (1.f - easeCubeOut(rightArrowEase)), rightArrowEase, iconColor, 1.f, 1.f);
		}
		guiDraw(assistModeTex, 960.f, 540.f + 64.f * easeCubeOut(fade), 0.5f, 1.f, fade, 1.f, 0.f, iconColor); // GFX.Gui["assistmode"].DrawJustified((960, 540 + 64 * CubeOut(fade)), (0.5, 1), iconColor * fade)
	}
};
Oui *newOuiAssistMode() { return new OuiAssistMode(); }
void gotoAssistMode(FsSlot *slot) { OuiAssistMode *u = overworld->getUI<OuiAssistMode>(); if (u) { u->FileSlot = slot; overworld->addRoutine(Overworld::gotoRoutine(u)); } } // Goto<OuiAssistMode>().FileSlot = this (FileSlot is set before the Oui starts to enter)
