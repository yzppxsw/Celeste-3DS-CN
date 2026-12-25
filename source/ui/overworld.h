// overworld.h - declarations from ui/overworld.cpp that other modules use.
#pragma once

static const float HS = 400.0f / 1920.0f;
enum StartMode { SM_TITLESCREEN, SM_RETURN_FROM_OPTIONS, SM_AREA_COMPLETE, SM_AREA_QUIT, SM_RETURN_FROM_PICO8, SM_MAINMENU,
	SM_CHAPTER_SELECT = 100 };
uint32_t owRGBA(uint32_t rgb, float alpha);
float owLerp(float a, float b, float t);
float owRandFloat(float max = 1.f);
float owRandRange(int min, int max);
struct OuiInput { bool confirm, cancel, up, down, left, right, journal, upRepeating, downRepeating, pause, confirmHeld; float aimX, aimY; };
extern OuiInput owIn;
struct Wiggler {
	bool Active = false, StartZero = false, useRaw = false;
	float sineCounter = 0, increment = 0, sineAdd = 0, Counter = 0, Value = 0;
	std::function<void(float)> onChange;
	void init(float duration, float frequency) { Counter = sineCounter = 0; increment = 1.f / duration; sineAdd = (float)M_PI * 2.f * frequency; Active = false; }
	void start() {
		Counter = 1.f;
		if (StartZero) { sineCounter = (float)M_PI / 2.f; Value = 0.f; if (onChange) onChange(0.f); }
		else { sineCounter = 0.f; Value = 1.f; if (onChange) onChange(1.f); }
		Active = true;
	}
	void update() {
		float dt = useRaw ? RAW_DT : DT; // UseRawDeltaTime
		sineCounter += sineAdd * dt;
		Counter -= increment * dt;
		if (Counter <= 0.f) { Counter = 0.f; Active = false; }
		Value = cosf(sineCounter) * Counter;
		if (onChange) onChange(Value);
	}
};
extern std::deque<Wiggler> wigglers;
#include "ui/mountain.h"
float activeLineHeight();
void activeMeasure(const char *s, float &w, float &h);
void activeDraw(const char *s, float x, float y, float jx, float jy, float scale, uint32_t rgba, float stroke = 0, uint32_t strokeRgba = 0);
extern std::unordered_map<std::string, std::string, SubNameHash, SubNameEq> dialogCleanCache;
struct GuiTex {
	int sub = -1; float fw = 0, fh = 0;
	void load(const char *name, int w, int h) { sub = findSub(name); fw = (float)w; fh = (float)h; }
};
void guiDraw(const GuiTex &t, float x, float y, float jx, float jy, float alpha, float scale, float rot = 0, uint32_t tint = 0);
void guiDrawOutline(const GuiTex &t, float x, float y, float jx, float jy, float alpha, float scale, float rot = 0);
enum { BTN_CONFIRM, BTN_CANCEL };
const GuiTex &guiButton(int b);
void guiButtonsLoad();
struct ScreenWipe {
	bool WipeIn; float Percent = 0, Duration = 0.5f, EndTimer = 0; bool Completed = false, ending = false, removed = false;
	std::function<void()> OnComplete;
	ScreenWipe(bool wipeIn, std::function<void()> onComplete = nullptr): WipeIn(wipeIn), OnComplete(onComplete) {}
	virtual ~ScreenWipe() {}
	virtual void render() = 0;
	void renderFit() { plat_wipe_fit(true); render(); plat_wipe_fit(false); } // render over the whole 400x240 screen
	virtual void update() { // ScreenWipe.Update (RawDeltaTime)
		if (removed) return;
		if (!Completed) {
			if (Percent < 1.f) Percent = approach(Percent, 1.f, RAW_DT / Duration);
			else if (EndTimer > 0.f) EndTimer -= RAW_DT;
			else Completed = true;
		} else if (!ending) {
			ending = true; removed = true;
			if (OnComplete) OnComplete();
		}
	}
};
struct FadeWipe : ScreenWipe {
	FadeWipe(bool wipeIn, std::function<void()> onComplete = nullptr): ScreenWipe(wipeIn, onComplete) {}
	void render() override { // FadeWipe.Render: ScreenWipe.WipeColor (black) * (WipeIn ? 1 - CubeIn(p) : CubeOut(p))
		if (removed) return;
		rect(0, 0, UI_W, UI_H, owRGBA(0x000000, WipeIn ? 1.f - easeCubeIn(Percent) : easeCubeOut(Percent)));
	}
};
void owFillTri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba);
struct MountainWipe : ScreenWipe {
	MountainWipe(bool wipeIn, std::function<void()> onComplete = nullptr): ScreenWipe(wipeIn, onComplete) {}
	void render() override {
		if (removed) return;
		float percent = Percent, num = 1080.f;
		float vx = 960.f, vy = num - num * 2.f * percent;
		float ax = -10.f, ay = num * 2.f * (1.f - percent), bx = 1930.f, by = ay; // val2, val3
		uint32_t c = 0x000000FF;
		auto tri = [&](float x0, float y0, float x1, float y1, float x2, float y2) { owFillTri(x0 * HS, y0 * HS, x1 * HS, y1 * HS, x2 * HS, y2 * HS, c); };
		if (!WipeIn) {
			tri(vx, vy, ax, ay, bx, by);
			tri(ax, ay, bx, by, ax, ay + num + 10.f);
			tri(bx, by, bx, by + num + 10.f, ax, ay + num + 10.f);
		} else {
			tri(ax, vy - num - 10.f, bx, vy - num - 10.f, vx, vy);
			tri(ax, vy - num - 10.f, vx, vy, ax, ay);
			tri(bx, vy - num - 10.f, bx, by, vx, vy);
		}
	}
};
struct HiresSnow {
	struct Particle {
		float Scale, Speed, Sin, Rotation, color; float x, y;
		void reset(float dirX, float dirY) {
			float num = owRandFloat(); num = num * num * num * num;
			Scale = 0.05f + (num - 0.f) / (1.f - 0.f) * (0.8f - 0.05f); // Calc.Map(num, 0, 1, 0.05, 0.8)
			Speed = Scale * owRandRange(2500, 5000);
			if (dirX < 0.f) { x = 1920.f + 128.f; y = owRandFloat(1080.f); }
			else if (dirX > 0.f) { x = -128.f; y = owRandFloat(1080.f); }
			else if (dirY > 0.f) { x = owRandFloat(1920.f); y = -128.f; }
			else if (dirY < 0.f) { x = owRandFloat(1920.f); y = 1080.f + 128.f; }
			Sin = owRandFloat((float)M_PI * 2.f);
			Rotation = owRandFloat((float)M_PI * 2.f);
			color = 1.f - num * 0.8f; // Color.Lerp(White, Transparent, num * 0.8)
		}
	};
	float Alpha = 1.f, ParticleAlpha = 1.f, DirX = -1.f, DirY = 0.f, timer = 0, overlayAlpha;
	ScreenWipe *AttachAlphaTo = nullptr;
	Particle particles[50];
	int snow = -1, overlay = -1;
	HiresSnow(float overlayAlpha_ = 0.45f): overlayAlpha(overlayAlpha_) {
		overlay = findSub("ovr/overlay"); snow = findSub("ovr/snow");
		reset();
	}
	void reset() {
		for (Particle &p : particles) { p.reset(DirX, DirY); p.x = owRandFloat(1920.f); p.y = owRandFloat(1080.f); }
	}
	void update() {
		if (AttachAlphaTo) Alpha = AttachAlphaTo->Percent;
		for (Particle &p : particles) {
			p.x += DirX * p.Speed * DT; p.y += DirY * p.Speed * DT;
			p.y += sinf(p.Sin) * 100.f * DT;
			p.Sin += DT;
			if (p.x < -128.f || p.x > 1920.f + 128.f || p.y < -128.f || p.y > 1080.f + 128.f) p.reset(DirX, DirY);
		}
		timer += DT;
	}
	void render() {
		float num = fminf(fmaxf(sqrtf(DirX * DirX + DirY * DirY), 0.f), 20.f), num2 = 0.f, sx = 1.f, sy = 1.f;
		bool flag = num > 1.f;
		if (flag) { num2 = atan2f(DirY, DirX); sx = num; sy = 0.2f + (1.f - num / 20.f) * 0.8f; }
		plat_additive(true);
		float num3 = Alpha * ParticleAlpha;
		if (snow >= 0) {
			const Sub &u = subs[snow];
			for (const Particle &p : particles) {
				float a = p.color * (num3 < 1.f ? num3 : 1.f), rot = flag ? num2 : p.Rotation;
				if (a <= 0.f) continue;
				drawCalls++; plat_alpha = a * a; // XNA: the premultiplied colour (a, a, a, a) multiplies the texture and BlendState.Additive then weights by the alpha again: tex * a * a
				plat_draw_rot(u.page, u.x, u.y, u.w, u.h, p.x * HS, p.y * HS, u.w / 2.0f, u.h / 2.0f, sx * p.Scale, sy * p.Scale, rot, 0);
			}
		}
		if (overlay >= 0) { // the 1920x1080 overlay scrolls with wrap: four tiles cover the screen
			const Sub &u = subs[overlay];
			int shiftX = (int)fmodf(timer * 32.f, 1920.f), shiftY = (int)fmodf(timer * 20.f, 1080.f);
			float px = shiftX * HS, py = shiftY * HS; // Rectangle(-(int)num4, -(int)num5, ...) moves the picture by (+num4, +num5)
			float oc = Alpha * overlayAlpha; plat_alpha = oc * oc; // Color.White * oc, additive: tex * oc * oc (the tint colour and the blend alpha both apply)
			for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) { drawCalls++; plat_draw(u.page, u.x, u.y, u.w, u.h, px - i * (float)u.w, py - j * (float)u.h, 0, 0, 1, 1, 0); }
		}
		plat_alpha = 1.f;
		plat_additive(false);
	}
};
struct Overworld;
extern int owEntityCounter;
enum { COMP_CORO, COMP_TWEEN, COMP_WIGGLER };
struct OwEntity {
	Overworld *ow = nullptr;
	float px = 0, py = 0; // Position (HUD space)
	bool Visible = true; int depth = 0; // Entity.Visible / Depth (rendered back to front: larger depth first)
	bool sceneRender = false, deleteOnRemove = false; // rendered by the HudRenderer itself (MenuButtons are rendered by their Oui); owned by the scene
	virtual void added() {} // Entity.Added(scene)
	int entId = -20 - owEntityCounter++; // updatingEnt while this entity's components run
	std::vector<std::pair<int, int>> comps; // (kind, pool index) in the order Added

	virtual ~OwEntity() { cancelComps(); }
	virtual void update() { componentsUpdate(); }
	virtual void render() {}
	void addCoro(Coro &&c) { int i = coroAlloc(); coros[i].start(std::move(c)); comps.push_back({COMP_CORO, i}); } // Add(new Coroutine(..))
	int createTween(int mode, EaseFn e, float dur, std::function<void(Tween &)> onUpd) { // Tween.Create(mode, ease, dur, start: true) + Add
		int i = tweenAlloc(); tweens[i].init(mode, e, dur, true); tweens[i].onUpdate = onUpd; tweens[i].add(entId); comps.push_back({COMP_TWEEN, i}); return i;
	}
	int addWiggler(float duration, float frequency) { // Add(Wiggler.Create(duration, frequency))
		wigglers.emplace_back(); wigglers.back().init(duration, frequency); int i = (int)wigglers.size() - 1; comps.push_back({COMP_WIGGLER, i}); return i;
	}
	void removeTween(int i) { for (size_t k = 0; k < comps.size(); k++) if (comps[k].first == COMP_TWEEN && comps[k].second == i) { tweens[i].active = false; tweens[i].inList = false; comps.erase(comps.begin() + k); return; } }
	bool hasTween(int i) const { for (auto &c : comps) if (c.first == COMP_TWEEN && c.second == i) return true; return false; }
	void componentsUpdate() { // Entity.Update -> Components.Update
		int saved = updatingEnt; updatingEnt = entId;
		for (size_t k = 0; k < comps.size(); k++) {
			auto c = comps[k];
			if (c.first == COMP_TWEEN) tweens[c.second].update();
			else if (c.first == COMP_CORO) coros[c.second].update();
			else if (wigglers[c.second].Active) wigglers[c.second].update();
		}
		for (size_t k = 0; k < comps.size();) { // finished coroutines / oneshot tweens remove themselves
			auto c = comps[k];
			bool dead = c.first == COMP_TWEEN ? !tweens[c.second].inList : c.first == COMP_CORO ? (coros[c.second].finished || !coros[c.second].active) : false;
			if (dead) comps.erase(comps.begin() + k); else k++;
		}
		updatingEnt = saved;
	}
	void cancelComps() {
		for (auto &c : comps) {
			if (c.first == COMP_TWEEN) { if (c.second < (int)tweens.size()) { tweens[c.second].active = false; tweens[c.second].inList = false; } }
			else if (c.first == COMP_CORO && c.second < (int)coros.size()) coros[c.second].cancel();
		}
		comps.clear();
	}
};
struct Oui : OwEntity {
	int kind = 0; // -fno-rtti: the decompile "x is T" is kind == T::Kind
	bool Focused = false;

	virtual bool isStart(Overworld &overworld, int start) { return false; }
	virtual void added() {}
	virtual Coro enter(Oui *from) = 0;
	virtual Coro leave(Oui *next) = 0;
	bool selected() const;
};
#include "ui/textmenu.h"
struct MenuButton : OwEntity {
	float TargetX, TargetY, FromX, FromY;
	MenuButton *LeftButton = nullptr, *RightButton = nullptr, *UpButton = nullptr, *DownButton = nullptr;
	std::function<void()> OnConfirm;
	bool canAcceptInput = false, selected = false;
	Oui *oui;
	int tween = -1;

	MenuButton(Oui *o, float tx, float ty, float fx, float fy, std::function<void()> onConfirm): TargetX(tx), TargetY(ty), FromX(fx), FromY(fy), OnConfirm(onConfirm), oui(o) { px = fx; py = fy; }
	virtual float buttonHeight() = 0;
	virtual void onSelect() {}
	virtual void onDeselect() {}
	virtual void confirm() { OnConfirm(); }
	void startSelected() { selected = true; }
	uint32_t selectionColor(); // needs the scene clock
	bool isSelected() const { return selected; }
	void setSelected(bool v);
	static MenuButton *getSelection(Overworld &ow);
	static void clearSelection(Overworld &ow) { if (MenuButton *s = getSelection(ow)) s->setSelected(false); }
	void update() override {
		OwEntity::update();
		if (!canAcceptInput) canAcceptInput = true;
		else if (oui->selected() && oui->Focused && selected) {
			if (owIn.confirm) confirm();
			else if (owIn.left && LeftButton) { Audio::Play("event:/ui/main/rollover_up", 0.f, 0.f); LeftButton->setSelected(true); }
			else if (owIn.right && RightButton) { Audio::Play("event:/ui/main/rollover_down", 0.f, 0.f); RightButton->setSelected(true); }
			else if (owIn.up && UpButton) { Audio::Play("event:/ui/main/rollover_up", 0.f, 0.f); UpButton->setSelected(true); }
			else if (owIn.down && DownButton) { Audio::Play("event:/ui/main/rollover_down", 0.f, 0.f); DownButton->setSelected(true); }
		}
	}
	void tweenIn(float time) {
		if (tween >= 0 && hasTween(tween)) removeTween(tween);
		float fx = px, fy = py;
		tween = createTween(TW_ONESHOT, easeCubeOut, time, [this, fx, fy](Tween &t) { px = owLerp(fx, TargetX, t.eased); py = owLerp(fy, TargetY, t.eased); });
	}
	void tweenOut(float time) {
		if (tween >= 0 && hasTween(tween)) removeTween(tween);
		float fx = px, fy = py;
		tween = createTween(TW_ONESHOT, easeCubeIn, time, [this, fx, fy](Tween &t) { px = owLerp(fx, FromX, t.eased); py = owLerp(fy, FromY, t.eased); });
	}
};
struct MainMenuClimb : MenuButton {
	std::string label; GuiTex icon; float labelScale = 1.f;
	int bounceWiggler, rotateWiggler, bigBounceWiggler; bool confirmed = false;
	MainMenuClimb(Oui *o, float tx, float ty, float fx, float fy, std::function<void()> onConfirm): MenuButton(o, tx, ty, fx, fy, onConfirm) {
		label = dialogClean("menu_begin");
		icon.load("gui/menu/start", 256, 223);
		float w, h; activeMeasure(label.c_str(), w, h);
		float num = w * 1.5f;
		if (num > 256.f) labelScale = 256.f / num;
		bounceWiggler = addWiggler(0.25f, 4.f); rotateWiggler = addWiggler(0.3f, 6.f); bigBounceWiggler = addWiggler(0.4f, 2.f);
	}
	float buttonHeight() override { return icon.fh + activeLineHeight() + 48.f; }
	void onSelect() override { confirmed = false; wigglers[bounceWiggler].start(); }
	void confirm() override {
		MenuButton::confirm();
		confirmed = true;
		wigglers[bounceWiggler].start(); wigglers[bigBounceWiggler].start(); wigglers[rotateWiggler].start();
		// Input.Rumble(Medium, Medium): the 3DS has no rumble
	}
	void render() override {
		float vx = 0, vy = wigglers[bounceWiggler].Value * 8.f;
		float v2x = 0, v2y = icon.fh - fabsf(wigglers[bigBounceWiggler].Value * 40.f);
		if (!confirmed) { v2x += vx; v2y += vy; }
		guiDrawOutline(icon, px + v2x, py + v2y, 0.5f, 1.f, 1.f, 1.f, wigglers[rotateWiggler].Value * 10.f * ((float)M_PI / 180.f));
		activeDraw(label.c_str(), px + vx, py + vy + 48.f + icon.fh, 0.5f, 0.5f, 1.5f * labelScale, selectionColor(), 2.f, 0x000000FF);
	}
};
struct MainMenuSmallButton : MenuButton {
	std::string label; GuiTex icon; float labelScale = 1.f, ease = 0; int wiggler;
	MainMenuSmallButton(const char *labelName, const char *iconName, int iconW, int iconH, Oui *o, float tx, float ty, float fx, float fy, std::function<void()> onConfirm)
		: MenuButton(o, tx, ty, fx, fy, onConfirm) {
		label = dialogClean(labelName);
		icon.load(iconName, iconW, iconH);
		float w, h; activeMeasure(label.c_str(), w, h);
		if (w > 400.f) labelScale = 400.f / w;
		wiggler = addWiggler(0.25f, 4.f);
	}
	float buttonHeight() override { return activeLineHeight() * 1.25f; }
	void update() override {
		MenuButton::update();
		ease = approach(ease, isSelected() ? 1.f : 0.f, 6.f * DT);
	}
	void render() override {
		float scale = 64.f / icon.fw;
		float vx = easeCubeInOut(ease) * 32.f, vy = activeLineHeight() / 2.f + wigglers[wiggler].Value * 8.f;
		guiDrawOutline(icon, px + vx, py + vy, 0.f, 0.5f, 1.f, scale);
		activeDraw(label.c_str(), px + vx + 84.f, py + vy, 0.f, 0.5f, labelScale, selectionColor(), 2.f, 0x000000FF);
	}
	void onSelect() override { wigglers[wiggler].start(); }
};
struct InputEntity : OwEntity {
	int confirmWiggle, cancelWiggle; float confirmWiggleDelay = 0, cancelWiggleDelay = 0;
	InputEntity(Overworld *o) { ow = o; confirmWiggle = addWiggler(0.4f, 4.f); cancelWiggle = addWiggler(0.4f, 4.f); }
	void update() override {
		if (owIn.confirm && confirmWiggleDelay <= 0.f) { wigglers[confirmWiggle].start(); confirmWiggleDelay = 0.5f; }
		if (owIn.cancel && cancelWiggleDelay <= 0.f) { wigglers[cancelWiggle].start(); cancelWiggleDelay = 0.5f; }
		confirmWiggleDelay -= DT; cancelWiggleDelay -= DT;
		OwEntity::update();
	}
	void render() override;
};
enum { PENDING_START_PROLOGUE = -2, PENDING_START_CHAPTER = -3 };
struct Overworld {
	std::vector<Oui *> UIs;
	std::vector<MenuButton *> buttons; // entities added by the Ouis (Tracker: MenuButton)
	Oui *Current = nullptr, *Last = nullptr, *Next = nullptr;
	bool EnteringPico8 = false, ShowInputUI = true, ShowConfirmUI = true;
	float inputEase = 0, TimeActive = 0, RawTimeActive = 0;
	std::vector<OwEntity *> later, pendingAdd, pendingRemove; // entities added after the Ouis (MenuButtons, TextMenus), EntityList toAdd / toRemove
	void SetNormalMusic() { Audio::SetMusic("event:/music/menu/level_select"); Audio::SetAmbience("event:/env/amb/worldmap"); } // Overworld.SetNormalMusic
	bool transitioning = false;
	std::vector<int> routineComps; // routineEntity's coroutines
	std::vector<ScreenWipe *> wipes;  // RendererList: ScreenWipe renderers
	HiresSnow *Snow = nullptr;
	InputEntity *inputEntity = nullptr;
	MountainRenderer *Mountain = nullptr;
	Snow3D *Snow3D_ = nullptr; MoonParticle3D *Moon = nullptr; Maddy3D *Maddy = nullptr;
	std::vector<Billboard *> billboards; // Tracker.GetComponents<Billboard>() in the order the entities were added
	int lastArea = -1;
	int pendingMode = -1;           // bridge hand-off to an old screen, or PENDING_START_PROLOGUE (applied after the frame)
	int vignette = -1;
	int pendingChapter = 0, pendingSide = 0; // PENDING_START_CHAPTER: the chapter panel started this chapter / side
	int startMode;

	Overworld(int startMode_, HiresSnow *snow);
	~Overworld();
	void begin();
	void end() {}
	void reloadMenus(int sm);
	void update();
	void render();
	template <class T> T *getUI() { Oui *o = nullptr; for (Oui *u : UIs) if (u->kind == T::Kind) o = u; return static_cast<T *>(o); }
	template <class T> T *gotoUI() { T *u = getUI<T>(); if (u) addRoutine(gotoRoutine(u)); return u; }
	template <class T> bool isCurrent() { return Current ? Current->kind == T::Kind : (Last && Last->kind == T::Kind); }
	void addRoutine(Coro &&c) { int i = coroAlloc(); coros[i].start(std::move(c)); routineComps.push_back(i); }
	FadeWipe *newWipe(bool wipeIn, std::function<void()> onComplete = nullptr) { FadeWipe *w = new FadeWipe(wipeIn, onComplete); wipes.push_back(w); return w; }
	MountainWipe *newMountainWipe(bool wipeIn, std::function<void()> onComplete = nullptr) { MountainWipe *w = new MountainWipe(wipeIn, onComplete); wipes.push_back(w); return w; }
	void addEntity(OwEntity *e) { e->ow = this; pendingAdd.push_back(e); }      // Scene.Add: processed by UpdateLists at the start of the next frame
	void removeEntity(OwEntity *e) { pendingRemove.push_back(e); }              // Entity.RemoveSelf (the owner deletes it after the removal)
	void addWipe(ScreenWipe *w) { wipes.push_back(w); } // new SomeWipe(scene, ...): ScreenWipe's constructor adds the renderer
	void addButton(MenuButton *b) { b->ow = this; buttons.push_back(b); addEntity(b); } // Scene.Add(button)
	bool onRawInterval(float interval) { return (int)((RawTimeActive - RAW_DT) / interval) < (int)(RawTimeActive / interval); } // Scene.OnRawInterval
	static Coro gotoRoutine(Oui *next);
};
void menuEffectsAdd(TextMenu *menu);
struct OuiMainMenu : Oui {
	static const int Kind = 2;
	// TargetPosition (160,160), TweenFrom (-500,160)
	float ease = 0;
	MainMenuClimb *climbButton = nullptr;
	std::vector<MenuButton *> mbuttons;
	bool startOnOptions = false, mountainStartFront = false;

	OuiMainMenu() { kind = Kind; px = -500.f; py = 160.f; /* Added: Position = TweenFrom */ }
	void added() override { createButtons(); }
	void createButtons() {
		for (MenuButton *b : mbuttons) { b->cancelComps(); }
		mbuttons.clear(); ow->buttons.clear();
		float vx = 320.f, vy = 160.f, v2x = -640.f, v2y = 0.f;
		climbButton = new MainMenuClimb(this, vx, vy, vx + v2x, vy + v2y, [this]() { onBegin(); });
		if (!startOnOptions) climbButton->startSelected();
		mbuttons.push_back(climbButton);
		vy += climbButton->buttonHeight();
		vx -= 140.f;
		// menu_debug (PlayMode.Debug) is not part of a normal build; menu_pico8: Settings.Pico8OnMainMenu (unlocked at the console of 3A, or by the cheat) and the PICO-8 data present
		if (pico8OnMainMenu() && p8Available()) {
			MainMenuSmallButton *pico = new MainMenuSmallButton("menu_pico8", "gui/menu/pico8", 164, 164, this, vx, vy, vx + v2x, vy + v2y, [this]() { onPico8(); });
			mbuttons.push_back(pico);
			vy += pico->buttonHeight();
		}
		MainMenuSmallButton *options = new MainMenuSmallButton("menu_options", "gui/menu/options", 164, 164, this, vx, vy, vx + v2x, vy + v2y, [this]() { onOptions(); });
		if (startOnOptions) options->startSelected();
		mbuttons.push_back(options);
		vy += options->buttonHeight();
		MainMenuSmallButton *credits = new MainMenuSmallButton("menu_credits", "gui/menu/credits", 164, 164, this, vx, vy, vx + v2x, vy + v2y, [this]() { onCredits(); });
		mbuttons.push_back(credits);
		vy += credits->buttonHeight();
		MainMenuSmallButton *exitB = new MainMenuSmallButton("menu_exit", "gui/menu/exit", 164, 164, this, vx, vy, vx + v2x, vy + v2y, [this]() { onExit(); });
		mbuttons.push_back(exitB);
		for (size_t i = 0; i < mbuttons.size(); i++) {
			if (i > 0) mbuttons[i]->UpButton = mbuttons[i - 1];
			if (i < mbuttons.size() - 1) mbuttons[i]->DownButton = mbuttons[i + 1];
			ow->addButton(mbuttons[i]);
		}
		if (!Visible || !Focused) return;
		for (MenuButton *b : mbuttons) { b->px = b->TargetX; b->py = b->TargetY; }
	}
	~OuiMainMenu() { for (MenuButton *b : mbuttons) delete b; }
	bool isStart(Overworld &overworld, int start) override {
		switch (start) {
		case SM_RETURN_FROM_OPTIONS: startOnOptions = true; addCoro(enter(nullptr)); return true;
		case SM_MAINMENU: mountainStartFront = true; addCoro(enter(nullptr)); return true;
		default: return start == SM_RETURN_FROM_PICO8;
		}
	}
	Coro enter(Oui *from) override;
	Coro leave(Oui *next) override;
	Coro slideClimbOutLate() {
		co_await waitSeconds(0.2f);
		climbButton->tweenOut(0.2f);
		co_await waitSeconds(0.2f);
		Visible = false;
	}
	void update() override;
	void render() override {
		for (MenuButton *b : mbuttons) if (b->ow == ow) b->render();
	}
	void onBegin();
	void onOptions();
	void onCredits();
	void onPico8();
	void onExit();
};
#include "ui/fileselect.h"
#include "ui/credits.h"
#include "ui/pico8.h"
extern Overworld *overworld;
Oui *newOuiAssistMode();
struct PostcardScreen;
PostcardScreen *postcardNew(const char *key, const char *sfxIn, const char *sfxOut);
Coro postcardDisplay(PostcardScreen *p);
void postcardRender(PostcardScreen *p);
void postcardTick(PostcardScreen *p);
void postcardFree(PostcardScreen *p);
int totalHeartGems();
void refreshSlots();
void settingsSave();
void overworldUpdate();
void overworldRender();
