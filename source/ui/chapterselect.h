// chapterselect.h - declarations from ui/chapterselect.cpp that other modules use.
#pragma once

struct AreaInfo { const char *icon; bool interlude, fullClear; int cassetteCheckpoint; uint32_t titleBase, titleAccent, titleText; };
extern const AreaInfo areaInfo[11];
static const int AREA_COUNT = 11, MAX_AREA = AREA_COUNT - 1;
int unlockedAreas();
bool hasMode(int area, int mode);
AreaSave &modeSave(int area, int mode);
extern std::map<std::string, int> areaStatTotals;
struct StrawSlot { int cp, order, room, ent; };
extern std::map<int, std::vector<StrawSlot>> strawSlots;
const std::vector<StrawSlot> &modeStrawSlots(int mapIdx);
struct ModeView { int deaths = 0, berries = 0; bool heart = false, completed = false; };
struct AreaView2 { ModeView m[3]; bool cassette = false; };
AreaView2 currentView(int area);
extern AreaView2 oldViews;
extern int oldViewArea;
uint32_t owMulAlpha(uint32_t rgba, float a);
void guiDrawXY(const GuiTex &t, float x, float y, uint32_t colorRgba, float sx, float sy, float rot = 0.f, float alpha = 1.f);
uint32_t colLerpRgb(uint32_t a, uint32_t b, float t);
void activeDrawGlyphXY(uint32_t c, float x, float y, float jx, float jy, float sx, float sy, uint32_t rgba, float stroke = 0.f, uint32_t strokeRgba = 0);
void owDrawSpotlight(float cx, float cy, float radius, float alpha);
struct HeartGemDisplay {
	USprite sprites[3]; bool vis[3]; float sx[3], sy[3]; bool Visible = true;
	float posX = 0, posY = 0, bounceX = 0, bounceY = 0, alpha = 1.f; int rotateWiggler, tween = -1, routine = -1;
	HeartGemDisplay(int heartgem, bool hasGem) {
		for (int i = 0; i < 3; i++) {
			sprites[i].prefix = "hg/" + std::to_string(i) + "/";
			sprites[i].addLoop("idle", "spin", 0.1f, {0});
			sprites[i].addLoop("spin", "spin", 0.08f, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}); // frames="0*10,1-10"
			sprites[i].addLoop("fastspin", "spin", 0.08f, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
			vis[i] = heartgem == i && hasGem; sx[i] = sy[i] = 1.f;
			sprites[i].play("spin");
		}
		rotateWiggler = newWigglerFree(0.4f, 6.f, false, true);
	}
	void Wiggle() {
		wigglers[rotateWiggler].start();
		for (int i = 0; i < 3; i++) if (vis[i]) { sprites[i].play("spin", true); sprites[i].setAnimationFrame(19); }
	}
	Coro appearSequence(int mode) {
		sprites[mode].play("idle");
		vis[mode] = true;
		sx[mode] = 0.8f; sy[mode] = 1.4f;
		co_await tweenWait(tween);
		sx[mode] = 1.4f; sy[mode] = 0.8f;
		co_await waitSeconds(0.4f);
		wigglers[rotateWiggler].start();
		sprites[mode].play("spin");
		routine = -1;
	}
	void Appear(int mode) {
		if (tween < 0) { tween = tweenAlloc(); }
		tweens[tween].init(TW_PERSIST, easeLinear, 0.4f, false);
		tweens[tween].onStart = [this](Tween &) { alpha = 0.f; };
		tweens[tween].onUpdate = [this](Tween &t) { // SimpleCurve((0, 80), (0, 0), control (0, -160))
			float n = 1.f - t.eased; bounceX = 0.f; bounceY = n * n * 80.f + 2.f * n * t.eased * -160.f;
			alpha = calcLerpClamp(0.f, 1.f, t.percent * 1.5f);
		};
		tweens[tween].start();
		routine = coroAlloc(); coros[routine].start(appearSequence(mode));
		if (coros[routine].h) coros[routine].h.promise().useRawDT = true;
	}
	void SetCurrentMode(int mode, bool has) {
		for (int i = 0; i < 3; i++) vis[i] = i == mode && has;
		if (!has) routine = -1;
	}
	void update() {
		if (routine >= 0 && coros[routine].active) coros[routine].update();
		if (wigglers[rotateWiggler].Active) wigglers[rotateWiggler].update();
		for (int i = 0; i < 3; i++) sprites[i].update();
		if (tween >= 0 && tweens[tween].active) tweens[tween].update();
		for (int i = 0; i < 3; i++) { sx[i] = approach(sx[i], 1.f, 2.f * DT); sy[i] = approach(sy[i], 1.f, 2.f * DT); }
	}
	void render(float ex, float ey) const {
		for (int i = 0; i < 3; i++) if (vis[i] && sprites[i].sub >= 0) {
			const Sub &u = subs[sprites[i].sub];
			float rot = wigglers[rotateWiggler].Value * 30.f * ((float)M_PI / 180.f);
			float x = ex + posX + bounceX, y = ey + posY + bounceY;
			drawCalls++; plat_alpha = alpha;
			plat_draw_rot(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, u.w / 2.0f, u.h / 2.0f, sx[i], sy[i], rot, 0);
			plat_alpha = 1.f;
		}
	}
};
struct AreaCompleteTitle : OwEntity {
	struct Letter {
		uint32_t Value; float x, y, delay, ease = 0, scaleX = 0.75f, scaleY = 1.5f; SimpleCurve curve; uint32_t Color = 0xFFFFFFFFu, Shadow = 0x000000FFu;
		Letter(int index, uint32_t v, float px_, float py_): Value(v), x(px_), y(py_), delay(0.2f + (float)index * 0.02f) { curve = {px_, py_ + 60.f, px_, py_, px_, py_ - 100.f}; }
		void update() {
			scaleX = approach(scaleX, 1.f, 3.f * DT); scaleY = approach(scaleY, 1.f, 3.f * DT);
			if (delay > 0.f) delay -= DT;
			else if (ease < 1.f) { ease += 4.f * DT; if (ease >= 1.f) { ease = 1.f; scaleX = 1.5f; scaleY = 0.75f; } }
		}
		void render(float ox, float oy, float scale, float alphaMul) const {
			if (ease <= 0.f) return;
			float cx, cy; curve.point(ease, cx, cy); cx += ox; cy += oy;
			float num = calcLerpClamp(0.f, 1.f, ease * 3.f) * alphaMul;
			float sx = scaleX * scale, sy = scaleY * scale;
			if (num < 1.f) { activeDrawGlyphXY(Value, cx, cy, 0.5f, 1.f, sx, sy, owMulAlpha(Color, num)); return; }
			activeDrawGlyphXY(Value, cx, cy + 3.5f * scale, 0.5f, 1.f, sx, sy, Shadow);
			activeDrawGlyphXY(Value, cx, cy, 0.5f, 1.f, sx, sy, Color, 2.f, Shadow);
		}
	};
	float Alpha = 1.f, scale, rectangleEase = 0, timer = 0, originY = 0; bool alarm = false;
	std::vector<Letter> letters;
	AreaCompleteTitle(float originX, float originY_, const std::string &text, float scale_): scale(scale_), originY(originY_) {
		float originY = originY_;
		sceneRender = true; deleteOnRemove = true;
		float tw, th; activeMeasure(text.c_str(), tw, th); tw *= scale; th *= scale;
		float vx = originX + tw * -0.5f, vy = originY + th * 0.5f;
		int index = 0;
		for (uint32_t c : textCodepoints(text)) {
			const Glyph *g = glyphFor(c);
			float w = g ? g->xadv * (uiHires ? UI_TEXT_K : 1.f) * scale : 0.f;
			if (c != ' ') letters.emplace_back(index, c, vx + w * 0.5f, vy);
			index++;
			vx += w;
		}
	}
	void update() override {
		OwEntity::update();
		for (Letter &l : letters) l.update();
		timer += DT;
		if (!alarm && timer >= 2.6f) { // Alarm.Set(this, 2.6, ...): the rectangle tween
			alarm = true;
			createTween(TW_ONESHOT, easeSineOut, 0.5f, [this](Tween &t) { rectangleEase = t.eased; });
		}
	}
	void render() override { for (const Letter &l : letters) l.render(px, py, scale, Alpha); }
	void drawLineUI() { rect(px * HS, (py + originY - 40.f) * HS, 1920.f * rectangleEase * HS, 80.f * HS, owRGBA(0x000000, 0.65f)); } // Draw.Rect(X, Y + origin.Y - 40, 1920 * rectangleEase, 80, Black * 0.65)
};
#include "render/wipes.h"
ScreenWipe *makeAreaWipe(int area, bool wipeIn, std::function<void()> onComplete);
struct OuiChapterPanel;
struct OuiChapterSelectIcon : OwEntity {
	int Area; bool New = false; float scaleX = 1.f, scaleY = 1.f, Rotation = 0, sizeEase = 1.f; bool HideIcon = false;
	int newWiggle, wiggler; bool hidden = true, selected = false; int tween = -1; bool wiggleLeft = false; int rotateDir = -1;
	float shakeX = 0, shakeY = 0, spotlightAlpha = 0, spotlightRadius = 0; bool AssistModeUnlockable = false;
	GuiTex front, back, lockTex, newTex; bool hasBack = false;
	static float iconW(int a) { return a == 5 ? 144.f : 180.f; }
	static float iconH(int a) { return a == 5 ? 173.f : 180.f; }
	float IdlePositionX() const {
		float num = 960.f + (float)(Area - prof.lastArea) * 132.f;
		if (Area < prof.lastArea) num -= 80.f; else if (Area > prof.lastArea) num += 80.f;
		return num;
	}
	float IdlePositionY() const { return Area == prof.lastArea ? 140.f : 130.f; }
	float HiddenX() const { return IdlePositionX(); } float HiddenY() const { return -100.f; }
	OuiChapterSelectIcon(int area): Area(area) {
		sceneRender = true; px = 0.f; py = -100.f;
		std::string name = std::string("gui/") + areaInfo[area].icon;
		front.load(name.c_str(), (int)iconW(area), (int)iconH(area));
		back.load((name + "_back").c_str(), (int)iconW(area), (int)iconH(area)); hasBack = back.sub >= 0; if (!hasBack) back = front;
		lockTex.load("gui/areas/lock", 200, 200); newTex.load("gui/areas/new", 50, 50);
		wiggler = addWiggler(0.35f, 2.f);
		wigglers[wiggler].onChange = [this](float f) { Rotation = (wiggleLeft ? -f : f) * 0.4f; scaleX = scaleY = 1.f + f * 0.5f; };
		newWiggle = addWiggler(0.8f, 2.f); wigglers[newWiggle].StartZero = true;
	}
	void Hovered(int dir) { wiggleLeft = dir < 0; wigglers[wiggler].start(); }
	void StopTween() { if (tween >= 0 && hasTween(tween)) removeTween(tween); tween = -1; }
	void StartTween(float duration, std::function<void(Tween &)> cb) {
		StopTween();
		int i = tweenAlloc(); tweens[i].init(TW_ONESHOT, nullptr, duration, true); tweens[i].onUpdate = cb;
		tweens[i].onComplete = [this](Tween &) { tween = -1; };
		tweens[i].add(entId); comps.push_back({COMP_TWEEN, i}); tween = i;
	}
	void SetSelectedPercent(float fromX, float fromY, float p);
	void Select();
	void Unselect();
	void SnapToSelected() { selected = true; hidden = false; StopTween(); }
	void Hide() {
		scaleX = scaleY = 1.f; hidden = true; selected = false;
		float fx = px, fy = py;
		StartTween(0.25f, [this, fx, fy](Tween &t) { px = owLerp(fx, HiddenX(), t.eased); py = owLerp(fy, HiddenY(), t.eased); });
	}
	void Show() {
		New = modeSave(Area, 0).time <= 0; // SaveData.Areas[Area].Modes[0].TimePlayed <= 0
		scaleX = scaleY = 1.f; hidden = false; selected = false;
		float fx = px, fy = py;
		StartTween(0.25f, [this, fx, fy](Tween &t) { px = owLerp(fx, IdlePositionX(), t.eased); py = owLerp(fy, IdlePositionY(), t.eased); });
	}
	Coro highlightUnlockRoutine(std::function<void()> onComplete) {
		for (float p = 0.f; p < 1.f; p += DT * 2.f) {
			spotlightRadius = 128.f + (1.f - easeCubeOut(p)) * 128.f; spotlightAlpha = easeCubeOut(p) * 0.8f;
			co_await waitFrame();
		}
		HideIcon = false;
		wigglers[wiggler].start();
		co_await waitSeconds(2.f);
		for (float p = 1.f; p > 0.f; p -= DT * 2.f) {
			spotlightRadius = 128.f + (1.f - easeCubeOut(p)) * 128.f; spotlightAlpha = easeCubeOut(p) * 0.8f;
			co_await waitFrame();
		}
		spotlightAlpha = 0.f;
		if (onComplete) onComplete();
	}
	void HighlightUnlock(std::function<void()> onComplete) { HideIcon = true; addCoro(highlightUnlockRoutine(onComplete)); }
	Coro assistModeUnlockRoutine(std::function<void()> onComplete) { // OuiChapterSelectIcon.AssistModeUnlockRoutine
		for (float p = 0.f; p < 1.f; p += DT * 4.f) { spotlightRadius = easeCubeOut(p) * 128.f; spotlightAlpha = easeCubeOut(p) * 0.8f; co_await waitFrame(); }
		shakeX = 6.f;
		for (int i = 0; i < 10; i++) { shakeX = -shakeX; co_await waitSeconds(0.01f); }
		shakeX = shakeY = 0.f;
		for (float p = 0.f; p < 1.f; p += DT * 4.f) { float num = easeCubeIn(p); shakeX = 0.f; shakeY = -160.f * num; scaleX = 1.f - p; scaleY = 1.f + p * 0.25f; co_await waitFrame(); }
		shakeX = shakeY = 0.f; scaleX = scaleY = 1.f;
		AssistModeUnlockable = false;
		prof.mapUnlocked++; // SaveData.Instance.UnlockedAreas++
		wigglers[wiggler].start();
		co_await waitSeconds(1.f);
		for (float p = 1.f; p > 0.f; p -= DT * 4.f) { spotlightRadius = 128.f + (1.f - easeCubeOut(p)) * 128.f; spotlightAlpha = easeCubeOut(p) * 0.8f; co_await waitFrame(); }
		spotlightAlpha = 0.f;
		if (onComplete) onComplete();
	}
	void AssistModeUnlock(std::function<void()> onComplete) { addCoro(assistModeUnlockRoutine(onComplete)); }
	void update() override;
	void render() override;
};
struct OuiChapterPanel : Oui {
	static const int Kind = 7;
	struct Option {
		std::string Label, ID; GuiTex Icon; GuiTex Bg; uint32_t BgColor = 0x3c6180; float Pop = 0, Slide = 0, Appear = 1.f, IconEase = 1.f, Faded = 0; bool Large = true, Appeared = false; int Siblings = 0; std::string CheckpointLevelName; float CheckpointRotation = 0, CheckpointOffX = 0, CheckpointOffY = 0, CheckpointSlideOut = 0;
		float Scale() const { return Siblings < 5 ? 1.f : 0.8f; }
		bool OnTopOfUI() const { return Pop > 0.5f; }
		void SlideTowards(int i, int count, bool snap) {
			float num = (float)count / 2.f - 0.5f, num2 = (float)i - num;
			if (snap) Slide = num2; else Slide = approach(Slide, num2, DT * 4.f);
		}
		void GetRenderPosition(float cx, float cy, float &rx, float &ry) const {
			float num = (float)(Large ? 170 : 130) * Scale();
			if (Siblings > 0 && num * (float)Siblings > 750.f) num = (float)(750 / Siblings);
			rx = cx + Slide * num; ry = cy + sinf(Pop * (float)M_PI) * 70.f - Pop * 12.f;
			ry += (1.f - easeCubeOut(Appear)) * -200.f;
			ry -= (1.f - Scale()) * 80.f;
		}
		void render(float cx, float cy, bool sel, int wiggler, int appearWiggler) const {
			float num = Scale() + (sel ? wigglers[wiggler].Value * 0.25f : 0.f) + (Appeared ? wigglers[appearWiggler].Value * 0.25f : 0.f);
			float rx, ry; GetRenderPosition(cx, cy, rx, ry);
			uint32_t color = colLerpRgb(BgColor, 0x000000, (1.f - Pop) * 0.6f);
			float bs = Appeared ? Scale() : num;
			guiDrawXY(Bg, rx, ry + 10.f, color, bs * (Large ? 1.f : 0.9f), bs);
			if (IconEase > 0.f) {
				float num2 = easeCubeIn(IconEase);
				uint32_t color2 = owMulAlpha(colLerpRgb(0xFFFFFF, 0x000000, Faded * 0.6f), num2);
				float s = (Bg.fw - 50.f) / Icon.fw * num * (2.5f - num2 * 1.5f);
				guiDrawXY(Icon, rx, ry, color2, s, s);
			}
		}
	};
	int AreaID = 0, AreaMode_ = 0; AreaView2 DisplayedStats, RealStats; int OverworldStartMode = SM_TITLESCREEN; bool EnteringChapter = false;
	static const int ContentOffsetX = 440;
	bool initialized = false; std::string chapter; float height = 0; bool resizing = false; int wiggler, modeAppearWiggler;
	float contentOffsetX = 440.f, contentOffsetY = 120.f, spotlightRadius = 0, spotlightAlpha = 0, spotlightX = 0, spotlightY = 0;
	StrawberriesCounter strawberries{true, 0, 0, true}; float strawberriesOX = 0, strawberriesOY = 0;
	DeathsCounter deaths{0, true, 0}; float deathsOX = 0, deathsOY = 0;
	HeartGemDisplay heart{0, false}; float heartOX = 0, heartOY = 0;
	std::vector<Option> modes; AreaCompleteTitle *remixUnlockText = nullptr;
	std::vector<Option> ckpts; bool selectingMode = true; int ckptOption = 0; GuiTex polaroid, berryTex, cassetteTex, cassetteOutTex; // the checkpoint tab: Option list, the `selectingMode` flag, `option` while it is off
	std::vector<Option> &opts() { return selectingMode ? modes : ckpts; }
	int optIdx() const { return selectingMode ? AreaMode_ : ckptOption; }
	GuiTex cardTop, card, cardTopG, cardG, titleTex, accentTex;
	float OpenX() const { return 1070.f; } float OpenY() const { return 100.f; } float CloseX() const { return 2220.f; }
	float IconOffsetX() const { return 690.f; } float IconOffsetY() const { return 86.f; }
	float optionsRenderX() const { return px + contentOffsetX; } float optionsRenderY() const { return py + 128.f + height; }
	int option() const { return AreaMode_; }
	std::vector<Option> &options() { return modes; }

	OuiChapterPanel() {
		kind = Kind;
		deaths.CanWiggle = false; strawberries.CanWiggle = false; strawberries.OverworldSfx = true;
		wiggler = addWiggler(0.4f, 4.f); modeAppearWiggler = addWiggler(0.4f, 4.f);
		cardTop.load("gui/areaselect/cardtop", 855, 105); card.load("gui/areaselect/card", 855, 900);
		cardTopG.load("gui/areaselect/cardtop_golden", 855, 105); cardG.load("gui/areaselect/card_golden", 855, 900);
		titleTex.load("gui/areaselect/title", 916, 173); accentTex.load("gui/areaselect/accent", 916, 173);
		polaroid.load("ckpt/polaroid", 900, 760); berryTex.load("gui/collectables/strawberry", 96, 96); cassetteTex.load("jn/cassette", 64, 64); cassetteOutTex.load("jn/cassette_outline", 64, 64);
		px = CloseX(); py = OpenY();
	}
	bool isStart(Overworld &overworld, int start) override;
	void Reset();
	EventInstance *bSideUnlockSfx = nullptr;
	void PlayExpandSfx(int nh = -1) { // PlayExpandSfx(height, nextHeight); default nextHeight = GetModeHeight()
		if (nh < 0) nh = GetModeHeight();
		if ((float)nh > height) { Audio::Play("event:/ui/world_map/chapter/pane_expand", 0.f, 0.f); }
		else if ((float)nh < height) { Audio::Play("event:/ui/world_map/chapter/pane_contract", 0.f, 0.f); }
	}
	int GetModeHeight() {
		const ModeView &m = RealStats.m[AreaMode_];
		bool flag = m.berries <= 0;
		if (!areaInfo[AreaID].interlude && ((m.deaths > 0 && AreaMode_ != 0) || m.completed || m.heart)) flag = false;
		return flag ? 300 : 540;
	}
	Option makeRemix() { Option o; o.Label = dialogClean("overworld_remix"); o.Icon.load("gui/menu/remix", 120, 120); o.ID = "B"; o.Bg.load("gui/areaselect/tab", 173, 244); return o; }
	void AddRemixButton() { modes.insert(modes.begin() + 1, makeRemix()); }
	Coro enter(Oui *from) override;
	Coro leave(Oui *next) override;
	Coro EaseOut();
	void Start(const std::string &checkpoint = std::string());
	Coro StartRoutine(std::string checkpoint);
	void Swap();
	Coro SwapRoutine();
	void DrawCheckpoint(float cx, float cy, const Option &o, int idx);
	void update() override;
	void render() override;
	void UpdateStats(bool wiggle = true, int overrideStrawberry = -1, int overrideDeath = -1, int overrideHeart = -1);
	void SetStatsPosition(bool approachIt);
	Coro IncrementStatsDisplay(ModeView *modeStats, ModeView newModeStats, bool doHeartGem, bool doStrawberries, bool doDeaths, bool doRemixUnlock);
	Coro IncrementStats(bool shouldAdvance);
	static float approachV(float from, float to, bool snap) { if (snap) return to; return from + (to - from) * (1.f - (float)pow(0.0010000000474974513, (double)DT)); }
	static float HandleDeathTick(int oldDeaths, int newDeaths, int &add) {
		int num = newDeaths - oldDeaths;
		if (num < 3) { add = 1; return 0.3f; }
		if (num < 8) { add = 2; return 0.2f; }
		if (num < 30) { add = 5; return 0.1f; }
		if (num < 100) { add = 10; return 0.1f; }
		if (num < 1000) { add = 25; return 0.1f; }
		add = 100; return 0.1f;
	}
};
struct OuiChapterSelect : Oui {
	static const int Kind = 6;
	std::vector<OuiChapterSelectIcon *> icons; int indexToSnap = -1; GuiTex scarf, journalIcon, journalButton; float ease = 0, journalEase = 0, inputDelay = 0;
	bool journalEnabled = false, disableInput = false, display = false, autoAdvancing = false;
	int scarfRows = 0, scarfSub = -1;
	int area() const { return prof.lastArea; }
	void setArea(int v) { prof.lastArea = (uint8_t)v; }
	OuiChapterSelect() {
		kind = Kind;
		scarf.load("gui/areas/hover", 234, 306); journalIcon.load("gui/menu/journal", 128, 128); journalButton.load("gui/controls/ns/lefttrigger", 64, 64);
		depth = -20;
	}
	bool isStart(Overworld &overworld, int start) override;
	void added() override;
	Coro enter(Oui *from) override;
	Coro startEnter() { co_await sub(enter(nullptr)); Focused = true; } // port-internal start modes: no Goto sets Focused afterwards
	Coro leave(Oui *next) override;
	Coro EaseOutRoutine(Oui *next);
	void AdvanceToNext();
	Coro AutoAdvanceRoutine();
	void update() override;
	void render() override;
	void EaseCamera();
	Coro PerformCh8Unlock();
	Coro SetupCh9Unlock();
	Coro PerformCh9Unlock(bool easeCamera = true);
};
#include "ui/journal.h"
