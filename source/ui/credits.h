// credits.h - declarations from ui/credits.cpp that other modules use.
#pragma once

static const uint32_t CR_WHITE = 0xFFFFFFFFu, CR_DIM = 0xFFFFFFCCu /* Color.White * 0.8 */, CR_SUB = 0xA8A694FFu /* Calc.HexToColor("a8a694") */, CR_BORDER = 0x000000FFu;
void crText(const std::string &s, float x, float y, float jx, float scale, uint32_t col);
float crLine();
struct CreditNode { virtual ~CreditNode() {} virtual void render(float x, float y, float alignment, float scale) = 0; virtual float height(float scale) = 0; };
struct CrRole : CreditNode { // Role
	std::string name, roles;
	CrRole(const char *n, std::initializer_list<const char *> r) : name(n) { for (const char *s : r) { if (!roles.empty()) roles += ", "; roles += s; } }
	void render(float x, float y, float al, float sc) override {
		crText(name, x, y, al, 1.8f * sc, CR_WHITE); y += (crLine() * 1.8f + 8.f) * sc;
		crText(roles, x, y, al, 1.f * sc, CR_DIM);
	}
	float height(float sc) override { return (crLine() * 2.8f + 8.f + 64.f) * sc; }
};
struct CrTeam : CreditNode { // Team
	std::string name, roles; std::vector<std::string> members;
	CrTeam(const char *n, std::initializer_list<const char *> m, const char *r) : name(n), roles(r) { for (const char *s : m) members.push_back(s); }
	void render(float x, float y, float al, float sc) override {
		crText(name, x, y, al, 1.8f * sc, CR_WHITE); y += (crLine() * 1.8f + 8.f) * sc;
		for (const std::string &m : members) { crText(m, x, y, al, 1.4f * sc, CR_WHITE); y += crLine() * 1.4f * sc; }
		crText(roles, x, y, al, 1.f * sc, CR_DIM);
	}
	float height(float sc) override { return (crLine() * (1.8f + (float)members.size() * 1.4f + 1.f) + 8.f + 64.f) * sc; }
};
struct CrThanks : CreditNode { // Thanks ("image:<gui name>" entries draw the Gui texture with a 2 px black outline)
	int topPadding = 0; std::string title; std::vector<std::string> credits; std::vector<GuiTex> imgs;
	CrThanks(const char *t, std::vector<std::string> to, int pad = 0) : topPadding(pad), title(t), credits(std::move(to)) {
		imgs.resize(credits.size());
		for (size_t i = 0; i < credits.size(); i++) if (credits[i].compare(0, 6, "image:") == 0) { int s = findSub(("gui/" + credits[i].substr(6)).c_str()); if (s >= 0) imgs[i].sub = s, imgs[i].fw = (float)subs[s].w * 6.f, imgs[i].fh = (float)subs[s].h * 6.f; }
	}
	void render(float x, float y, float al, float sc) override {
		y += (float)topPadding * sc;
		crText(title, x, y, al, 1.4f * sc, CR_WHITE); y += (crLine() * 1.4f + 8.f) * sc;
		for (size_t i = 0; i < credits.size(); i++) {
			if (imgs[i].sub >= 0) {
				const GuiTex &t = imgs[i]; float px = floorf(x), py = floorf(y);
				guiDraw(t, px, py - 2.f, al, 0.f, 1.f, 1.15f * sc, 0, CR_BORDER); guiDraw(t, px, py + 2.f, al, 0.f, 1.f, 1.15f * sc, 0, CR_BORDER);
				guiDraw(t, px - 2.f, py, al, 0.f, 1.f, 1.15f * sc, 0, CR_BORDER); guiDraw(t, px + 2.f, py, al, 0.f, 1.f, 1.15f * sc, 0, CR_BORDER);
				guiDraw(t, px, py, al, 0.f, 0.8f, 1.15f * sc);
				y += t.fh * 1.15f * sc;
			} else if (credits[i].compare(0, 6, "image:") != 0) { crText(credits[i], x, y, al, 1.15f * sc, CR_DIM); y += crLine() * 1.15f * sc; }
		}
	}
	float height(float sc) override {
		return (crLine() * (1.4f + (float)credits.size() * 1.15f) + (credits.empty() ? 0.f : 8.f) + (float)topPadding) * sc;
	}
};
struct CrMulti : CreditNode { // MultiCredit
	struct Section { std::string subtitle; int lines; std::vector<std::string> credits; };
	int topPadding = 0; std::string title; std::vector<Section> sections;
	CrMulti(const char *t, std::vector<std::pair<std::string, std::vector<std::string>>> s) : title(t) {
		for (auto &p : s) { Section sec; sec.subtitle = p.first; for (char &c : sec.subtitle) c = (char)toupper((unsigned char)c); sec.lines = 1; for (char c : p.first) if (c == '\n') sec.lines++; sec.credits = p.second; sections.push_back(sec); }
	}
	void render(float x, float y, float al, float sc) override {
		y += (float)topPadding * sc;
		crText(title, x, y, al, 1.4f * sc, CR_WHITE); y += (crLine() * 1.4f + 8.f) * sc;
		for (const Section &s : sections) {
			crText(s.subtitle, x, y, al, 0.7f * sc, CR_SUB); y += (float)s.lines * crLine() * 0.7f * sc;
			for (const std::string &c : s.credits) { crText(c, x, y, al, 1.15f * sc, CR_DIM); y += crLine() * 1.15f * sc; }
			y += 32.f * sc;
		}
	}
	float height(float sc) override {
		float n = (float)topPadding + crLine() * 1.4f + 8.f;
		for (const Section &s : sections) { n += (float)s.lines * crLine() * 0.7f; n += crLine() * 1.15f * (float)s.credits.size(); }
		n += 32.f * (float)(sections.size() - 1);
		return n * sc;
	}
};
struct CrEnding : CreditNode { // Ending
	std::string text; bool spacing;
	CrEnding(std::string t, bool sp) : text(std::move(t)), spacing(sp) {}
	void render(float x, float y, float al, float sc) override {
		if (spacing) y += 540.f; else y += activeLineHeight() * 1.5f * sc * 0.5f;
		activeDraw(text.c_str(), 960.f, floorf(y), 0.5f, 0.5f, 1.5f * sc, CR_WHITE, 2.f, CR_BORDER);
	}
	float height(float sc) override { return spacing ? 540.f : activeLineHeight() * 1.5f * sc; }
};
struct CrImage : CreditNode { // Image (the Gui "title" and the Misc logos; BottomPadding)
	GuiTex tex; float bottomPadding;
	CrImage(const char *subName, float pad = 0.f) : bottomPadding(pad) { int s = findSub(subName); if (s >= 0) { tex.sub = s; tex.fw = (float)subs[s].w * 6.f; tex.fh = (float)subs[s].h * 6.f; } }
	void render(float x, float y, float al, float sc) override { // DrawCentered at position + (W * (0.5 - alignment), H * 0.5) * scale
		if (tex.sub < 0) return;
		guiDraw(tex, x + tex.fw * (0.5f - al) * sc, y + tex.fh * 0.5f * sc, 0.5f, 0.5f, 1.f, sc);
	}
	float height(float sc) override { return (tex.fh + bottomPadding) * sc; }
};
struct CrPolaroid : CrImage { // Image(GFX.Portraits, path, bottomPadding, rotation, screenCenter): the CS07_Credits polaroids (the packed Portraits art, 1920x1080 layout)
	float rotation; bool screenCenter;
	CrPolaroid(const char *subName, float pad, float rot, bool center = false) : CrImage(subName, pad), rotation(rot), screenCenter(center) {
		if (tex.sub >= 0) { tex.fw = (float)subs[tex.sub].w / HS; tex.fh = (float)subs[tex.sub].h / HS; } // the art is packed at HS, not at the Gui's 1/6
	}
	void render(float x, float y, float al, float sc) override { // DrawCentered(position + (W * (0.5 - alignment), H * 0.5) * scale, White, scale, Rotation); ScreenCenter: X = 960
		if (tex.sub < 0) return;
		float px = x + tex.fw * (0.5f - al) * sc, py = y + tex.fh * 0.5f * sc;
		if (screenCenter) px = 960.f;
		guiDraw(tex, px, py, 0.5f, 0.5f, 1.f, sc, rotation);
	}
};
struct CrImageRow : CreditNode { // ImageRow
	std::vector<CrImage> images;
	CrImageRow(std::vector<CrImage> v) : images(std::move(v)) {}
	void render(float x, float y, float al, float sc) override {
		float num = height(sc), w = 0.f;
		for (CrImage &im : images) w += (im.tex.fw + 32.f) * sc;
		w -= 32.f * sc;
		float vx = x - al * w;
		for (CrImage &im : images) { im.render(vx, y + (num - im.height(sc)) / 2.f, 0.f, sc); vx += (im.tex.fw + 32.f) * sc; }
	}
	float height(float sc) override { float n = 0.f; for (CrImage &im : images) if (im.height(sc) > n) n = im.height(sc); return n; }
};
struct CrBreak : CreditNode { float size; CrBreak(float s = 64.f) : size(s) {} void render(float, float, float, float) override {} float height(float sc) override { return size * sc; } };
struct CreditsScroll { // Credits
	std::vector<CreditNode *> nodes; float alignment = 0.5f, scale = 1.f, scrollSpeed = 100.f, scroll = 0.f, height = 0.f, scrollDelay = 0.f, scrollbarAlpha = 0.f, BottomTimer = 0.f, AutoScrollSpeedMultiplier = 1.f;
	bool Enabled = true, AllowInput = true;
	CreditsScroll(float al = 0.5f, float sc = 1.f, bool haveTitle = true, bool polaroids = false) : alignment(al), scale(sc) {
		if (haveTitle) nodes.push_back(new CrImage("gui/title", 320.f));
		nodes.push_back(new CrRole("Maddy Thorson", {"Director", "Designer", "Writer", "Gameplay Coder"}));
		nodes.push_back(new CrRole("Noel Berry", {"Co-Creator", "Programmer", "Artist"}));
		nodes.push_back(new CrRole("Amora B.", {"Concept Artist", "High Res Artist"}));
		nodes.push_back(new CrRole("Pedro Medeiros", {"Pixel Artist", "UI Artist"}));
		nodes.push_back(new CrRole("Lena Raine", {"Composer"}));
		nodes.push_back(new CrTeam("Power Up Audio", {"Kevin Regamey", "Jeff Tangsoc", "Joey Godard", "Cole Verderber"}, "Sound Designers"));
		if (polaroids) nodes.push_back(new CrPolaroid("pt/credits/a", 64.f, -0.05f));
		nodes.push_back(new CrRole("Gabby DaRienzo", {"3D Artist"}));
		nodes.push_back(new CrRole("Sven Bergstr\xC3\xB6m", {"3D Lighting Artist"}));
		nodes.push_back(new CrThanks("Writing Assistance", {"Noel Berry", "Amora B.", "Greg Lobanov", "Lena Raine", "Nick Suttner"}));
		nodes.push_back(new CrThanks("Script Editor", {"Nick Suttner"}));
		nodes.push_back(new CrThanks("Narrative Consulting", {"Silverstring Media", "Claris Cyarron", "with Lucas JW Johnson", "and Tanya Kan"}));
		nodes.push_back(new CrThanks("Remixers", {"Maxo", "Ben Prunty", "Christa Lee", "in love with a ghost", "2 Mello", "Jukio Kallio", "Kuraine", "image:matthewseiji"}));
		nodes.push_back(new CrMulti("Musical Performances", {{"Violin, Viola", {"Michaela Nachtigall"}}, {"Cello", {"SungHa Hong"}}, {"Drums", {"Doug Perry"}}}));
		if (polaroids) nodes.push_back(new CrPolaroid("pt/credits/b", 64.f, 0.05f));
		nodes.push_back(new CrThanks("Operations Manager", {"Heidy Motta"}));
		nodes.push_back(new CrThanks("Porting", {"Sickhead Games, LLC", "Ethan Lee"}));
		nodes.push_back(new CrMulti("Localization", {{"French, Italian, Korean, Russian,\nSimplified Chinese, Spanish,\nBrazilian Portuguese, German", {"EDS Wordland, Ltd."}},
			{"Japanese", {"8-4, Ltd", "Keiko Fukuichi", "Graeme Howard", "John Ricciardi"}},
			{"German, Additional Brazilian Portuguese", {"Shloc, Ltd.", "Oli Chance", "Isabel Sterner", "Nadine Leonhardt"}},
			{"Additional Brazilian Portuguese", {"Amora B."}}}));
		nodes.push_back(new CrThanks("Contributors & Playtesters", {"Nels Anderson", "Liam & Graeme Berry", "Tamara Bruketta", "Allan Defensor", "Grayson Evans", "Jada Gibbs", "Em Halberstadt", "Justin Jaffray", "Chevy Ray Johnston", "Will Lacerda", "Myriame Lachapelle", "Greg Lobanov", "Rafinha Martinelli", "Shane Neville", "Kyle Pulver", "Murphy Pyan", "Garret Randell", "Kevin Regamey", "Atlas Regaudie", "Stefano Strapazzon", "Nick Suttner", "Ryan Thorson", "Greg Wohlwend", "Justin Yngelmo", "baldjared", "zep", "DevilSquirrel", "Covert_Muffin", "buhbai", "Chaikitty", "Msushi", "TGH"}));
		nodes.push_back(new CrThanks("Community", {"Speedrunners & Tool Assisted Speedrunners", "Everest Modding Community", "The Celeste Discord"}));
		nodes.push_back(new CrThanks("Special Thanks", {"Fe Angelo", "Bruce Berry & Marilyn Firth", "Josephine Baird", "Liliane Carpinski", "Yvonne Hanson", "Katherine Elaine Jones", "Clint 'halfcoordinated' Lexa", "Greg Lobanov", "Gabi 'Platy' Madureira", "Rodrigo Monteiro", "Fernando Piovesan", "Paulo Szyszko Pita", "Zoe Si", "Julie, Richard, & Ryan Thorson", "Davey Wreden"}));
		if (polaroids) nodes.push_back(new CrPolaroid("pt/credits/c", 64.f, -0.05f));
		nodes.push_back(new CrThanks("Production Kitties", {"Jiji, Mr Satan, Peridot", "Azzy, Phil, Furiosa", "Fred, Bastion, Meredith", "Bobbin, Finn"}));
		nodes.push_back(new CrImage("misc/fmod")); nodes.push_back(new CrImage("misc/monogame"));
		nodes.push_back(new CrImageRow({CrImage("misc/fna"), CrImage("misc/xna")}));
		nodes.push_back(new CrBreak(540.f));
		if (polaroids) nodes.push_back(new CrPolaroid("pt/credits/d", 0.f, 0.05f, true));
		nodes.push_back(new CrEnding(dialogClean("credits_thankyou"), !polaroids));
		height = 0.f;
		for (CreditNode *c : nodes) height += c->height(scale) + 64.f * scale;
		height += 476.f;
		if (polaroids) height -= 280.f;
	}
	~CreditsScroll() { for (CreditNode *c : nodes) delete c; }
	void update() {
		if (Enabled) {
			scroll += scrollSpeed * DT * scale;
			if (scrollDelay <= 0.f) scrollSpeed = approach(scrollSpeed, 100.f * AutoScrollSpeedMultiplier, 1800.f * DT);
			else scrollDelay -= DT;
			if (AllowInput) {
				if (owIn.aimY > 0.f) { scrollDelay = 1.f; scrollSpeed = approach(scrollSpeed, 600.f, 1800.f * DT); }        // Input.MenuDown.Check
				else if (owIn.aimY < 0.f) { scrollDelay = 1.f; scrollSpeed = approach(scrollSpeed, -600.f, 1800.f * DT); } // Input.MenuUp.Check
				else if (scrollDelay > 0.f) scrollSpeed = approach(scrollSpeed, 0.f, 1800.f * DT);
			}
			if (scroll < 0.f || scroll > height) scrollSpeed = 0.f;
			scroll = fminf(fmaxf(scroll, 0.f), height);
			if (scroll >= height) BottomTimer += DT; else BottomTimer = 0.f;
		}
		scrollbarAlpha = approach(scrollbarAlpha, (Enabled && scrollDelay > 0.f) ? 1.f : 0.f, DT * 2.f);
	}
	void render(float px, float py) {
		float y = py + floorf(1080.f - scroll);
		for (CreditNode *c : nodes) {
			float num = c->height(scale);
			if (y > -num && y < 1080.f) c->render(px, y, alignment, scale);
			y += num + 64.f * scale;
		}
		if (scrollbarAlpha > 0.f) {
			float num2 = 64.f, num3 = 1080.f - num2 * 2.f, num4 = num3 * (num3 / height), num5 = scroll / height * (num3 - num4);
			rect(1844.f * HS, num2 * HS, 12.f * HS, num3 * HS, owRGBA(0xFFFFFF, 0.2f * scrollbarAlpha));
			rect(1844.f * HS, (num2 + num5) * HS, 12.f * HS, num4 * HS, owRGBA(0xFFFFFF, 0.5f * scrollbarAlpha));
		}
	}
};
struct OuiCredits : Oui {
	static const int Kind = 9;
	CreditsScroll *credits = nullptr; float vignetteAlpha = 0; int vignette = -1;
	OuiCredits() { kind = Kind; px = 3840.f; py = 0.f; Visible = false; } // Added: Position = offScreen; Visible = false
	~OuiCredits() { delete credits; }
	Coro enter(Oui *from) override {
		Audio::SetMusic("event:/music/menu/credits");
		ow->ShowConfirmUI = false;
		delete credits; credits = new CreditsScroll(); credits->Enabled = false;
		Visible = true; vignetteAlpha = 0.f;
		for (float p = 0.f; p < 1.f; p += DT * 4.f) { px = 3840.f + (960.f - 3840.f) * easeCubeOut(p); co_await waitFrame(); }
	}
	Coro leave(Oui *next) override {
		Audio::Play("event:/ui/main/whoosh_large_out", 0.f, 0.f);
		ow->SetNormalMusic(); // Overworld.SetNormalMusic
		ow->ShowConfirmUI = true;
		for (float p = 0.f; p < 1.f; p += DT * 4.f) { px = 960.f + (3840.f - 960.f) * easeCubeIn(p); co_await waitFrame(); }
		Visible = false;
	}
	void update() override {
		if (Focused && (owIn.cancel || (credits && credits->BottomTimer > 3.f))) ow->gotoUI<OuiMainMenu>();
		if (credits) { credits->update(); credits->Enabled = Focused && selected(); }
		vignetteAlpha = approach(vignetteAlpha, selected() ? 1.f : 0.f, DT * (selected() ? 1.f : 4.f));
		OwEntity::update();
	}
	void render() override {
		if (vignetteAlpha > 0.f) {
			rect(-10 * HS, -10 * HS, 1940 * HS, 1100 * HS, owRGBA(0x000000, vignetteAlpha * 0.4f)); // Draw.Rect(-10, -10, 1940, 1100, Black * vignetteAlpha * 0.4)
			if (vignette < 0) vignette = findSub("ovr/vignette");
			if (vignette >= 0) { const Sub &u = subs[vignette]; plat_alpha = easeCubeInOut(vignetteAlpha); plat_draw(u.page, u.x, u.y, u.w, u.h, 0, 0, 0, 0, 1920.f * HS / (u.w), 1080.f * HS / (u.h), 0); plat_alpha = 1.f; } // OVR.Atlas["vignette"].Draw(Zero, Zero, White * CubeInOut(alpha))
		}
		if (credits) credits->render(px, py);
	}
};
