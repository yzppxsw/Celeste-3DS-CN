// levelenter.h - declarations from ui/levelenter.cpp that other modules use.
#pragma once

void hiPageText(const PageText &t, const PageXf &f, float lx, float ly, float jx, float jy, float scale, bool perLine, float alpha, bool fadeChars);
std::vector<std::string> lePages(const char *key);
std::string leName();
struct PostcardScreen {
	GuiTex tex; float W = 0, H = 0, alpha = 1.f, rot = 0.f, x = 960.f, y = 540.f, buttonEase = 0.f; bool visible = false, btnRun = false; float btnWait = 0.f;
	PageText text, name; std::string sfxIn, sfxOut;
	void ctor(const char *key, const char *in, const char *out) { // Postcard(string msg, sfxEventIn, sfxEventOut)
		sfxIn = in; sfxOut = out; tex.load("ovr/postcard", 0, 0);
		if (tex.sub >= 0) { W = std::round(subs[tex.sub].w / HS); H = std::round(subs[tex.sub].h / HS); }
		uiHires = true;
		text = pageLayout(dialogClean(key), ((W - 120.f) / 0.7f) / UI_TEXT_K); for (TChar &c : text.chars) c.fade = 1.f; // FancyText.Parse(msg, (Width - 120) / 0.7, -1, 1, Black * 0.6)
		name = pageLayout(leName(), 100000.f); for (TChar &c : name.chars) { c.fade = 1.f; c.color = 0x000000B3u; } // Black * 0.7
		uiHires = false;
	}
	void tick() { // Update: the EaseButtinIn Coroutine (waits 0.75 s, then buttonEase += dt * 2 until 1)
		if (btnRun) { if (btnWait > 0.f) btnWait -= DT; else if (buttonEase < 1.f) buttonEase += DT * 2.f; }
	}
	void render() { // Render: the page target at Position with alpha / rotation, then the confirm button
		if (!visible || tex.sub < 0) return;
		guiDraw(tex, x, y, 0.5f, 0.5f, alpha, 1.f, rot);
		PageXf f; f.px = x; f.py = y; f.rot = rot; f.scale = 1.f; f.ox = W / 2.f; f.oy = H / 2.f;
		hiPageText(name, f, 115.f, 30.f, 0.f, 0.f, 0.9f, false, alpha, false);
		hiPageText(text, f, W / 2.f, H / 2.f + 40.f, 0.5f, 0.5f, 0.7f, true, alpha, false); // DrawJustifyPerLine
		if (buttonEase > 0.f) { guiButtonsLoad(); float e = easeCubeOut(buttonEase > 1.f ? 1.f : buttonEase); guiDraw(guiButton(BTN_CONFIRM), 1920.f - 120.f, 1080.f - 100.f - 20.f * e, 0.5f, 0.5f, e, 1.f); }
	}
	Coro displayRoutine() { // DisplayRoutine: EaseIn, 0.75, wait MenuConfirm, button_lowkey, EaseOut, 1.2
		Audio::Play(sfxIn.c_str()); // EaseIn
		const float fx = 960.f, fy = 540.f + 200.f, tx = 960.f, ty = 540.f, rFrom = -0.1f, rTo = 0.05f;
		visible = true;
		for (float p = 0.f; p < 1.f; p += DT * 0.8f) { float e = easeCubeOut(p); x = fx + (tx - fx) * e; y = fy + (ty - fy) * e; alpha = e; rot = rFrom + (rTo - rFrom) * e; co_await waitFrame(); }
		btnRun = true; btnWait = 0.75f; // Add(easeButtonIn)
		co_await waitSeconds(0.75f);
		while (!owIn.confirm) co_await waitFrame();
		Audio::Play("event:/ui/main/button_lowkey");
		Audio::Play(sfxOut.c_str()); btnRun = false; // EaseOut (easeButtonIn.RemoveSelf)
		{ const float ofx = x, ofy = y, otx = 960.f, oty = 540.f - 200.f, r0 = rot, r1 = rot + 0.1f;
		  for (float p = 0.f; p < 1.f; p += DT) { float e = easeCubeIn(p); x = ofx + (otx - ofx) * e; y = ofy + (oty - ofy) * e; alpha = 1.f - e; rot = r0 + (r1 - r0) * e; buttonEase = approach(buttonEase, 0.f, DT * 8.f); co_await waitFrame(); } }
		alpha = 0.f; visible = false; // RemoveSelf
		co_await waitSeconds(1.2f);
	}
};
