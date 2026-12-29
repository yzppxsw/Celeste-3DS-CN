// fileselect.h - declarations from ui/fileselect.cpp that other modules use.
#pragma once

std::string fileTimeString(uint64_t ticks);
std::string dialogCleanAll(const char *key);
struct UAnim { float delay = 0; std::vector<int> frames; std::string go; };
struct USprite {
	std::string prefix = "fs/"; std::map<std::string, UAnim> anims; std::string cur; UAnim *curAnim = nullptr; int frame = 0; float timer = 0; bool animating = false; int sub = -1;
	float width = 0, height = 0; // Sprite.Width/Height (the frame size of the widest frame, in 1080 space)
	// atlas frames by name: GetAtlasSubtextures(key): key, or key + zero padded index
	int atlasAt(const std::string &key, int index) const { // Atlas.GetAtlasSubtextureFromAtlasAt
		if (index == 0) { int s = findSub((prefix + key).c_str()); if (s >= 0) return s; }
		std::string text = std::to_string(index); size_t len = text.size();
		while (text.size() < len + 6) {
			int s = findSub((prefix + key + text).c_str());
			if (s >= 0) return s;
			text = "0" + text;
		}
		return -1;
	}
	std::vector<int> atlasAll(const std::string &key) const { std::vector<int> r; for (int i = 0;; i++) { int s = atlasAt(key, i); if (s < 0) break; r.push_back(s); } return r; }
	void setSize(const std::vector<int> &f) { if (!f.empty()) { const Sub &u = subs[f[0]]; width = fmaxf(width, u.w * 6.f); height = fmaxf(height, u.h * 6.f); } }
	void addLoop(const std::string &id, const std::string &path, float delay, std::vector<int> idx = {}) {
		UAnim a; a.delay = delay; a.go = id;
		if (idx.empty()) a.frames = atlasAll(path); else for (int i : idx) a.frames.push_back(atlasAt(path, i));
		setSize(a.frames); anims[id] = a;
	}
	void add(const std::string &id, const std::string &path, float delay, const std::string &into, std::vector<int> idx = {}) {
		UAnim a; a.delay = delay; a.go = into;
		if (idx.empty()) a.frames = atlasAll(path); else for (int i : idx) a.frames.push_back(atlasAt(path, i));
		setSize(a.frames); anims[id] = a;
	}
	void setFrame(int s) { sub = s; }
	void setAnimationFrame(int f) { timer = 0.f; frame = f % (int)curAnim->frames.size(); setFrame(curAnim->frames[frame]); }
	void play(const std::string &id, bool restart = false) {
		if (cur != id || restart) {
			cur = id; curAnim = &anims[id];
			animating = curAnim->delay > 0.f;
			timer = 0.f; frame = 0;
			setFrame(curAnim->frames[0]);
		}
	}
	void update() { // Sprite.Update (DeltaTime)
		if (!animating) return;
		timer += DT;
		if (!(fabsf(timer) >= curAnim->delay)) return;
		frame += 1; timer -= curAnim->delay;
		if (frame >= (int)curAnim->frames.size()) {
			if (!curAnim->go.empty()) {
				// Chooser<string>.FromString: "a:4,b" -> weighted choice
				std::vector<std::pair<std::string, int>> opts; int total = 0; size_t q = 0; const std::string &g = curAnim->go;
				while (q <= g.size()) { size_t w = g.find(',', q); if (w == std::string::npos) w = g.size(); std::string o = g.substr(q, w - q); size_t c = o.find(':'); int wt = 1; if (c != std::string::npos) { wt = atoi(o.c_str() + c + 1); o = o.substr(0, c); } opts.push_back({o, wt}); total += wt; q = w + 1; }
				int r = (int)owRandFloat((float)(total ? total : 1)), pick = 0;
				for (size_t i = 0; i < opts.size(); i++) { if (r < opts[i].second) { pick = (int)i; break; } r -= opts[i].second; }
				cur = opts[pick].first; curAnim = &anims[cur]; frame = 0;
				setFrame(curAnim->frames[0]);
			} else {
				frame = (int)curAnim->frames.size() - 1; animating = false; cur = ""; curAnim = nullptr; timer = 0.f;
			}
		} else setFrame(curAnim->frames[frame]);
	}
	// Image.Render at RenderPosition with a centered origin: the frame is drawn centered on (x, y) (1080 space), at `scale` and alpha
	void render(float x, float y, float alpha = 1.f, float scale = 1.f) const {
		if (sub < 0) return;
		const Sub &u = subs[sub];
		drawCalls++; plat_alpha = alpha;
		plat_draw(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, u.w / 2.0f, u.h / 2.0f, scale, scale, 0);
		plat_alpha = 1.f;
	}
};
int newWigglerFree(float duration, float frequency, bool startZero = false, bool useRaw = false);
static const uint32_t COUNTER_FLASH = 0xFF5E76FFu;
struct StrawberriesCounter {
	GuiTex strawberry, golden, x;
	bool CenteredX, Golden = false, CanWiggle = true, Visible = true, OverworldSfx = false, showOutOf;
	float Scale = 1.f, Stroke = 2.f, flashTimer = 0, posX = 0, posY = 0; // Position (relative to the owner)
	int amount, outOf; int wiggler;
	uint32_t Color = 0xFFFFFFFFu, OutOfColor = 0xD3D3D3FFu;
	StrawberriesCounter(bool centeredX, int amt, int outOf_ = 0, bool showOutOf_ = false): CenteredX(centeredX), showOutOf(showOutOf_), amount(amt), outOf(outOf_) {
		strawberry.load("gui/collectables/strawberry", 96, 96); golden.load("gui/collectables/goldberry", 96, 96); x.load("gui/x", 48, 48);
		wiggler = newWigglerFree(0.5f, 3.f, true, true);
	}
	void setAmount(int v) {
		if (amount == v) return;
		amount = v;
		if (CanWiggle) {
			if (OverworldSfx) Audio::Play(Golden ? "event:/ui/postgame/goldberry_count" : "event:/ui/postgame/strawberry_count", 0.f, 0.f);
			else Audio::Play("event:/ui/game/increment_strawberry", 0.f, 0.f);
			wigglers[wiggler].start(); flashTimer = 0.5f;
		}
	}
	void Wiggle() { wigglers[wiggler].start(); flashTimer = 0.5f; }
	void update() { if (wigglers[wiggler].Active) wigglers[wiggler].update(); if (flashTimer > 0.f) flashTimer -= RAW_DT; }
	void render(float ex, float ey, Overworld *ow = nullptr) const; // Entity.Position + Position, rounded
};
struct DeathsCounter {
	GuiTex icon, x; bool CenteredX, CanWiggle = true, Visible = true; float Alpha = 1.f, Scale = 1.f, Stroke = 2.f, flashTimer = 0, posX = 0, posY = 0; int amount; int wiggler, iconWiggler;
	uint32_t Color = 0xFFFFFFFFu;
	DeathsCounter(int mode, bool centeredX, int amt): CenteredX(centeredX), amount(amt) {
		wiggler = newWigglerFree(0.5f, 3.f, true, true); iconWiggler = newWigglerFree(0.5f, 3.f, false, true);
		x.load("gui/x", 48, 48);
		SetMode(mode);
	}
	void SetMode(int mode) { // AreaMode: 0 Normal (skullBlue), 1 BSide (skullRed), else skullGold
		icon.load(mode == 0 ? "gui/collectables/skullBlue" : mode == 1 ? "gui/collectables/skullRed" : "gui/collectables/skullGold", 66, 72);
		wigglers[iconWiggler].start();
	}
	void setAmount(int v) { if (amount != v) { amount = v; if (CanWiggle) { wigglers[wiggler].start(); flashTimer = 0.5f; } } }
	void Wiggle() { wigglers[wiggler].start(); flashTimer = 0.5f; }
	void update() { if (wigglers[wiggler].Active) wigglers[wiggler].update(); if (wigglers[iconWiggler].Active) wigglers[iconWiggler].update(); if (flashTimer > 0.f) flashTimer -= RAW_DT; }
	void render(float ex, float ey, Overworld *ow = nullptr) const;
};
struct SimpleCurve { float bx, by, ex, ey, cx, cy; void point(float t, float &x, float &y) const { float n = 1.f - t; x = n * n * bx + 2.f * n * t * cx + t * t * ex; y = n * n * by + 2.f * n * t * cy + t * t * ey; } };
struct CurtainWipe : ScreenWipe {
	CurtainWipe(bool wipeIn, std::function<void()> onComplete = nullptr): ScreenWipe(wipeIn, onComplete) {}
	void render() override {
		if (removed) return;
		float num = easeCubeInOut(WipeIn ? (1.f - Percent) : Percent);
		float num2 = fminf(1.f, num / 0.3f);
		float num3 = fmaxf(0.f, fminf(1.f, (num - 0.1f) / 0.9f / 0.9f));
		float vx = 0.f, vy = 540.f * num2;                 // val
		float v2x = 1920.f / 2.f, v2y = 1592.f / 2.f;      // val2
		float cx = (vx + v2x) / 2.f, cy = (vy + v2y) / 2.f + 1080.f * 0.25f; // control
		float v3x = 896.f + 200.f * num, v3y = -350.f + 256.f * num2;
		float px, py; SimpleCurve{vx, vy, v2x, v2y, cx, cy}.point(num3, px, py);
		float v4x = px + 64.f * num, v4y = 1080.f;
		const uint32_t c = 0x000000FF;
		auto tri = [&](float x0, float y0, float x1, float y1, float x2, float y2) { // left half, then mirrored (X -> 1920 - X)
			owFillTri(x0 * HS, y0 * HS, x1 * HS, y1 * HS, x2 * HS, y2 * HS, c);
			owFillTri((1920.f - x0) * HS, y0 * HS, (1920.f - x1) * HS, y1 * HS, (1920.f - x2) * HS, y2 * HS, c);
		};
		tri(-10.f, -10.f, v3x, -10.f, v3x, v3y);
		tri(-10.f, -10.f, -10.f, py, px, py);
		tri(px, py, -10.f, py, -10.f, 1090.f);
		tri(px, py, -10.f, 1090.f, v4x, v4y + 10.f);
		// the curved fan: 192 vertices in all, 12 used above, then triangles (-10,-10), previous, next along a curve from val3 to point
		const int total = 192, num4 = 12;
		float p5x = v3x, p5y = v3y;
		for (int i = num4; i < total; i += 3) {
			float p2x, p2y; SimpleCurve{v3x, v3y, px, py, (v3x + px) / 2.f, (v3y + py) / 2.f + 384.f * num3}.point((float)(i - num4) / (float)(total - num4 - 3), p2x, p2y);
			tri(-10.f, -10.f, p5x, p5y, p2x, p2y);
			p5x = p2x; p5y = p2y;
		}
	}
};
struct FsSlot;
struct OuiFileNaming;
enum { OUI_ASSISTMODE_KIND = 10 };
void gotoAssistMode(FsSlot *slot);
struct OuiFileSelect : Oui {
	static const int Kind = 3;
	FsSlot *Slots[3] = {nullptr, nullptr, nullptr};
	int SlotIndex = 0; bool SlotSelected = false, HasSlots = false, loadedSuccess = false;
	bool Loaded = false; // static in the decompile, reset by the constructor: one load per OuiFileSelect
	OuiFileSelect() { kind = Kind; }
	~OuiFileSelect();
	Coro enter(Oui *from) override;
	Coro leave(Oui *next) override;
	void update() override;
	void UnselectHighlighted();
	void SelectSlot(bool reset);
	Coro loadSlots();
};
struct FsSlot : OwEntity {
	struct Button { std::string Label; std::function<void()> Action; float Scale = 1.f; };
	Profile data; bool hasData = false;
	int FileSlot; std::string Name; bool Exists = false, Corrupted = false;
	std::string Time; int FurthestArea = 0;
	std::vector<bool> Cassettes; std::vector<std::array<bool, 3>> HeartGems;
	StrawberriesCounter *Strawberries = nullptr; DeathsCounter *Deaths = nullptr;
	bool StartingGame = false, Renaming = false, Assisting = false, AssistModeEnabled = false, VariantModeEnabled = false; // OuiFileSelectSlot.Assisting / AssistModeEnabled / VariantModeEnabled
	int assistButton = -1, variantButton = -1; // indices into buttons
	OuiFileSelect *fileSelect;
	bool deleting = false;
	float highlightEase = 0, highlightEaseDelay = 0, selectedEase = 0, deletingEase = 0, failedToDeleteEase = 0, failedToDeleteTimer = 0, screenFlash = 0, inputDelay = 0, newgameFade = 0, timeScale = 1.f;
	int tween = -1; int buttonIndex = 0, deleteIndex = 0, wiggler;
	USprite normalCard, goldCard, normalTicket, goldTicket;
	USprite portraitSprite; // GFX.PortraitsSpriteBank.Create("portrait_madeline") playing idle_normal
	std::vector<Button> buttons;
	int fsDepth = 0;

	float IdleX() const { return 960.f; }
	float IdleY() const { return (float)(540 + 310 * (FileSlot - 1)); }
	float SelectedX() const { return 960.f; }
	float SelectedY() const { return 440.f; }
	bool highlighted() const;
	bool selected() const;
	bool Golden() const { return !Corrupted && Exists && data.totalBerries >= 202; }
	USprite &Card() { return Golden() ? goldCard : normalCard; }
	USprite &Ticket() { return Golden() ? goldTicket : normalTicket; }
	static float cardWidth() { return 800.f; }

	FsSlot(int index, OuiFileSelect *fs): FileSlot(index), fileSelect(fs) {
		sceneRender = true; deleteOnRemove = false; Visible = false;
		wiggler = addWiggler(0.4f, 4.f);
		normalTicket.addLoop("idle", "ticket", 0.1f); normalTicket.add("shine", "ticket", 0.1f, "idle"); normalTicket.play("idle");
		normalCard.addLoop("idle", "card", 0.1f); normalCard.add("shine", "card", 0.1f, "idle"); normalCard.play("idle");
		goldTicket.addLoop("idle", "ticketShine", 0.1f, {0}); goldTicket.add("shine", "ticketShine", 0.05f, "idle", {0, 0, 0, 0, 0, 1, 2, 3, 4, 5}); goldTicket.play("idle");
		goldCard.addLoop("idle", "cardShine", 0.1f, {5}); goldCard.add("shine", "cardShine", 0.05f, "idle"); goldCard.play("idle");
	}
	~FsSlot() { delete Strawberries; delete Deaths; }
	void initCorrupted(bool corrupted) { Corrupted = corrupted; Exists = corrupted; Setup(); }
	void initData(const Profile &p) {
		Exists = true; data = p; hasData = true;
		Name = p.name;
		{ int hearts = 0; for (int i = 0; i < PROF_AREAS; i++) if (p.area[i].heart) hearts++; if (!settings.VariantsUnlocked && hearts >= 24) settings.VariantsUnlocked = 1; } // Settings.VariantsUnlocked: TotalHeartGems >= 24
		AssistModeEnabled = p.assistMode != 0; VariantModeEnabled = p.variantMode != 0;
		Deaths = new DeathsCounter(0, false, (int)p.totalDeaths);
		Strawberries = new StrawberriesCounter(true, (int)p.totalBerries);
		Time = fileTimeString(p.time);
		if (p.time / 36000000000ull > 0) timeScale = 0.725f; // TimeSpan.FromTicks(Time).TotalHours > 0
		FurthestArea = p.mapUnlocked;
		for (int c = 0; c < chapterCount; c++) { // foreach AreaStats up to UnlockedAreas that is not an interlude and CanFullClear
			if (c > p.mapUnlocked) break;
			if (c == 0 || c == 8) continue; // Prologue and Epilogue are interludes
			std::array<bool, 3> hg = {false, false, false};
			for (int i = 0; i < 3; i++) hg[i] = chapters[c].side[i] >= 0 && p.area[chapters[c].side[i]].heart != 0;
			Cassettes.push_back(chapters[c].side[0] >= 0 && p.area[chapters[c].side[0]].cassette != 0);
			HeartGems.push_back(hg);
		}
		Setup();
	}
	void Setup() {
		if (!portraitsLoaded) loadPortraits();
		if (PSprite *ps = findPSprite("portrait_madeline")) // the 200 px frames packed for the slot (fsp/), not the textbox ones (pt/)
			for (auto &a : ps->anims) if (!a.frames.empty()) {
				UAnim u; u.delay = a.delay; u.go = a.loop ? a.id : a.go;
				for (int f : a.frames) { int s = findSub(("fsp/" + subs[f].name.substr(3)).c_str()); if (s >= 0) u.frames.push_back(s); }
				if (!u.frames.empty()) portraitSprite.anims[a.id] = u;
			}
		if (portraitSprite.anims.count("idle_normal")) portraitSprite.play("idle_normal");
	}
	int totalHearts() const { int n = 0; for (auto &h : HeartGems) for (bool b : h) if (b) n++; return n; }
	int totalCassettes() const { int n = 0; for (bool c : Cassettes) if (c) n++; return n; }
	bool chapterCompleted(int c) const { return chapters[c].side[0] >= 0 && data.area[chapters[c].side[0]].completed != 0; }

	void CreateButtons() {
		buttons.clear();
		if (Exists) {
			if (!Corrupted) {
				buttons.push_back({dialogClean("file_continue"), [this]() { OnContinueSelected(); }, 1.f});
				if (hasData) { // SaveData != null
					assistButton = (int)buttons.size(); buttons.push_back({dialogClean(AssistModeEnabled ? "FILE_ASSIST_ON" : "FILE_ASSIST_OFF"), [this]() { OnAssistSelected(); }, 0.7f});
					if (settings.VariantsUnlocked) { variantButton = (int)buttons.size(); buttons.push_back({dialogClean(VariantModeEnabled ? "FILE_VARIANT_ON" : "FILE_VARIANT_OFF"), [this]() { OnVariantSelected(); }, 0.7f}); } // || SaveData.CheatMode: not ported
				}
			}
			buttons.push_back({dialogClean("file_delete"), [this]() { OnDeleteSelected(); }, 0.7f});
		} else {
			buttons.push_back({dialogClean("file_begin"), [this]() { OnNewGameSelected(); }, 1.f});
			buttons.push_back({dialogClean("file_rename"), [this]() { OnRenameSelected(); }, 0.7f});
			assistButton = (int)buttons.size(); buttons.push_back({dialogClean(AssistModeEnabled ? "FILE_ASSIST_ON" : "FILE_ASSIST_OFF"), [this]() { OnAssistSelected(); }, 0.7f});
			if (settings.VariantsUnlocked) { variantButton = (int)buttons.size(); buttons.push_back({dialogClean(VariantModeEnabled ? "FILE_VARIANT_ON" : "FILE_VARIANT_OFF"), [this]() { OnVariantSelected(); }, 0.7f}); }
		}
	}
	void OnContinueSelected();
	void OnDeleteSelected() { deleting = true; wigglers[wiggler].start(); Audio::Play("event:/ui/main/message_confirm", 0.f, 0.f); }
	void OnNewGameSelected();
	void EnterFirstArea();
	Coro EnterFirstAreaRoutine();
	Coro EnterResumeRoutine(int chapter, int side);
	void OnRenameSelected();
	void OnAssistSelected() { Assisting = true; gotoAssistMode(this); Audio::Play("event:/ui/main/assist_button_info", 0.f, 0.f); }
	void OnVariantSelected() {
		if (!settings.VariantsUnlocked) return; // || (SaveData != null && SaveData.CheatMode): not ported
		VariantModeEnabled = !VariantModeEnabled;
		if (VariantModeEnabled) { AssistModeEnabled = false; Audio::Play("event:/ui/main/button_toggle_on", 0.f, 0.f); }
		else Audio::Play("event:/ui/main/button_toggle_off", 0.f, 0.f);
		if (assistButton >= 0) buttons[(size_t)assistButton].Label = dialogClean(AssistModeEnabled ? "FILE_ASSIST_ON" : "FILE_ASSIST_OFF");
		if (variantButton >= 0) buttons[(size_t)variantButton].Label = dialogClean(VariantModeEnabled ? "FILE_VARIANT_ON" : "FILE_VARIANT_OFF");
	}
	float HiddenX(int x) const { return 960.f + (float)x * 1920.f; } // HiddenPosition: (960, Y) or (960, 540) + (x, y) * (1920, 1080)
	float HiddenY(int y) const { return selected() ? 540.f + (float)y * 1080.f : py + (float)y * 1080.f; }
	void StartTween(float duration, std::function<void(Tween &)> callback, bool hide = false) {
		if (tween >= 0 && hasTween(tween)) removeTween(tween);
		int i = tweenAlloc(); tweens[i].init(TW_ONESHOT, easeCubeInOut, duration, false);
		tweens[i].onUpdate = callback;
		tweens[i].onComplete = [this, hide](Tween &) { if (hide) Visible = false; tween = -1; };
		tweens[i].add(entId); comps.push_back({COMP_TWEEN, i}); tweens[i].start();
		tween = i;
	}
	void Show() {
		Visible = true; deleting = false; StartingGame = false; Renaming = false; Assisting = false;
		selectedEase = 0.f; highlightEase = 0.f; highlightEaseDelay = 0.35f;
		float fx = px, fy = py;
		StartTween(0.25f, [this, fx, fy](Tween &f) { px = owLerp(fx, IdleX(), f.eased); py = owLerp(fy, IdleY(), f.eased); });
	}
	void Select(bool resetButtonIndex) {
		Visible = true; deleting = false; StartingGame = false; Renaming = false; Assisting = false;
		CreateButtons();
		Card().play("shine"); Ticket().play("shine");
		float fx = px, fy = py;
		wigglers[wiggler].start();
		if (resetButtonIndex) buttonIndex = 0;
		deleteIndex = 1;
		inputDelay = 0.1f;
		StartTween(0.25f, [this, fx, fy](Tween &f) { px = owLerp(fx, SelectedX(), f.eased); py = owLerp(fy, SelectedY(), f.eased); selectedEase = f.eased; newgameFade = fmaxf(newgameFade, f.eased); });
	}
	void Unselect() {
		float fx = px, fy = py;
		buttonIndex = 0;
		StartTween(0.25f, [this, fx, fy](Tween &f) { selectedEase = 1.f - f.eased; newgameFade = 1.f - f.eased; px = owLerp(fx, IdleX(), f.eased); py = owLerp(fy, IdleY(), f.eased); });
	}
	void MoveTo(float x, float y) {
		float fx = px, fy = py;
		StartTween(0.25f, [this, fx, fy, x, y](Tween &f) { px = owLerp(fx, x, f.eased); py = owLerp(fy, y, f.eased); });
	}
	void Hide(int x, int y) {
		float fx = px, fy = py, tx = HiddenX(x), ty = HiddenY(y);
		StartTween(0.25f, [this, fx, fy, tx, ty](Tween &f) { px = owLerp(fx, tx, f.eased); py = owLerp(fy, ty, f.eased); }, true);
	}
	uint32_t SelectionColor(bool sel) { // TextMenu.HighlightColorB / A, white when not selected
		if (!sel) return 0xFFFFFFFFu;
		bool between = fmodf(ow->TimeActive, 0.2f) > 0.1f;
		return (!settings.DisableFlashes && !between) ? 0xFCFF59FFu : 0x84FF54FFu;
	}
	void update() override;
	void render() override;
};
struct OuiFileNaming : Oui {
	static const int Kind = 5;
	std::string StartingName; FsSlot *FileSlot = nullptr;
	static const int MinNameLength = 1, MaxNameLengthNormal = 12;
	std::vector<std::string> letters;
	int index = 0, line = 0; float widestLetter = 0, widestLine = 0; int widestLineCount = 0;
	bool selectingOptions = true; int optionsIndex = 0;
	float lineHeight = 0, lineSpacing = 0, boxPadding = 0, optionsScale = 0;
	std::string cancelS, spaceS, backspaceS, acceptS;
	float cancelWidth = 0, spaceWidth = 0, backspaceWidth = 0, beginWidth = 0, optionsWidth = 0, boxWidth = 0, boxHeight = 0;
	float pressedTimer = 0, timer = 0, ease = 0; int wiggler;
	uint32_t unselectColor = 0xD3D3D3FF, selectColorA = 0x84FF54FF, selectColorB = 0xFCFF59FF, disableColor = 0x483D8BFF;

	OuiFileNaming() { kind = Kind; wigglers.emplace_back(); wiggler = (int)wigglers.size() - 1; wigglers[wiggler].init(0.25f, 4.f); px = 0.f; py = 1080.f; Visible = false; } // Wiggler.Create, updated by hand (not a component)
	std::string &Name() { return FileSlot->Name; }
	int MaxNameLength() const { return MaxNameLengthNormal; }
	float boxTopLeftX() const { return px + (1920.f - boxWidth) / 2.f; }
	float boxTopLeftY() const { return py + 360.f + (680.f - boxHeight) / 2.f; }
	void ReloadLetters(const std::string &chars) {
		letters.clear();
		size_t q = 0; while (q <= chars.size()) { size_t e = chars.find('\n', q); if (e == std::string::npos) e = chars.size(); letters.push_back(chars.substr(q, e - q)); q = e + 1; }
		widestLetter = 0.f;
		for (unsigned char ch : chars) { char s[2] = {(char)ch, 0}; float w, h; activeMeasure(s, w, h); if (w > widestLetter) widestLetter = w; }
		widestLineCount = 0;
		for (auto &t : letters) if ((int)t.size() > widestLineCount) widestLineCount = (int)t.size();
		widestLine = (float)widestLineCount * widestLetter;
		lineHeight = activeLineHeight(); lineSpacing = activeLineHeight() * 0.1f; boxPadding = widestLetter;
		boxWidth = fmaxf(widestLine, optionsWidth) + boxPadding * 2.f;
		boxHeight = (float)(letters.size() + 1) * lineHeight + (float)letters.size() * lineSpacing + boxPadding * 3.f;
	}
	Coro enter(Oui *from) override {
		if (Name() == dialogClean("FILE_DEFAULT")) Name() = ""; // (|| Name == Settings.DefaultFileName)
		ow->ShowInputUI = false;
		selectingOptions = false; optionsIndex = 0; index = 0; line = 0;
		ReloadLetters(dialogCleanAll("name_letters")); // boxWidth uses the optionsWidth of the previous visit (0 on the first)
		optionsScale = 0.75f;
		cancelS = dialogClean("name_back"); spaceS = dialogClean("name_space"); backspaceS = dialogClean("name_backspace"); acceptS = dialogClean("name_accept");
		auto w = [](const std::string &s) { float a, b; activeMeasure(s.c_str(), a, b); return a; };
		cancelWidth = w(cancelS) * optionsScale; spaceWidth = w(spaceS) * optionsScale; backspaceWidth = w(backspaceS) * optionsScale; beginWidth = w(acceptS) * optionsScale * 1.25f;
		optionsWidth = cancelWidth + spaceWidth + backspaceWidth + beginWidth + widestLetter * 3.f;
		Visible = true;
		float posFromX = px, posFromY = py;
		for (float t = 0.f; t < 1.f; t += DT * 3.f) {
			ease = easeCubeIn(t);
			float e = easeCubeInOut(t);
			px = posFromX + (0.f - posFromX) * e; py = posFromY + (0.f - posFromY) * e;
			co_await waitFrame();
		}
		ease = 1.f;
		co_await waitSeconds(0.05f);
		Focused = true;
		co_await waitSeconds(0.05f);
		wigglers[wiggler].start();
	}
	Coro leave(Oui *next) override {
		ow->ShowInputUI = true;
		Focused = false;
		float fromX = px, fromY = py;
		for (float t = 0.f; t < 1.f; t += DT * 2.f) {
			ease = 1.f - easeCubeIn(t);
			float e = easeCubeInOut(t);
			px = fromX + (0.f - fromX) * e; py = fromY + (1080.f - fromY) * e;
			co_await waitFrame();
		}
		Visible = false;
	}
	void Space() { if ((int)Name().size() < MaxNameLength() && Name().size() > 0) { Name() += " "; wigglers[wiggler].start(); } }
	void Backspace() { if (Name().size() > 0) Name().pop_back(); }
	void Finish();
	void Cancel();
	void update() override;
	void render() override;
	void DrawOptionText(const std::string &text, float x, float y, float jx, float jy, float scale, bool sel, bool disabled = false) {
		bool pressed = sel && pressedTimer > 0.f;
		uint32_t color = disabled ? disableColor : GetTextColor(sel);
		uint32_t edge = disabled ? 0x2A244DFFu /* Color.Lerp(DarkSlateBlue, Black, 0.7) */ : 0x808080FFu;
		if (pressed) activeDraw(text.c_str(), x, y + 1.f, jx, jy, scale, color);
		else activeDrawEdge(text.c_str(), x, y, jx, jy, scale, color, 4.f, edge, 0.f, 0);
	}
	uint32_t GetTextColor(bool sel) {
		if (!sel) return unselectColor;
		if (settings.DisableFlashes) return selectColorA;
		return !(fmodf(timer, 0.2f) > 0.1f) ? selectColorB : selectColorA; // Calc.BetweenInterval(timer, 0.1)
	}
};
#include "ui/chapterselect.h"
void fileErrorLoadFailed();
bool fileErrorOpen();
bool fileErrorLoadIgnored();
