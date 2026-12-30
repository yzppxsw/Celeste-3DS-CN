// overworld.cpp - Overworld / Oui front end, ported class by class from the decompile (Celeste/Overworld.cs, OverworldLoader.cs, Oui.cs,
// OuiTitleScreen.cs, OuiMainMenu.cs, MenuButton.cs, MainMenuClimb.cs, MainMenuSmallButton.cs, HiresSnow.cs, ButtonUI.cs, ScreenWipe.cs,
// FadeWipe.cs, Monocle Wiggler). All HUD-space coordinates in the decompile are 1920x1080; the port draws them at 1/6 (HS).
//
// Entities: Oui, MenuButton and InputEntity share OwEntity, whose components (Coroutine / Tween / Wiggler) update in the order they were
// Added, like Entity.Update. Overworld.Update runs: routineEntity, InputEntity, the Ouis, then the entities the Ouis add (MenuButtons), then
// the renderers (wipes, HiresSnow).
// Bridges (the real class is not ported yet; each one only forwards to the pre-existing screen in ui.cpp and is listed in ROADMAP.md):
//   OuiOptions (Enter hands over to the old screen). OuiFileSelect is ported (ui/fileselect.cpp).
// Input glyphs: the 3DS reports as a controller (GuiInputController = true) with the Switch layout, so Input.GuiButton resolves to
//   GFX.Gui["controls/ns/b"] (MenuConfirm) and ["controls/ns/a"] (MenuCancel).
// The mountain scene (MountainRenderer/Model/Camera/State/Wipe, Maddy3D, Snow3D, MoonParticle3D) is in mountain.cpp.
// Missing on purpose (see ROADMAP.md): Postcards, Overlay (the Xbox / save overlays), every Oui not listed above.
#include "game_internal.h"

static const bool guiInputController = true; // Input.GuiInputController(): the 3DS reports as a controller (Switch glyphs)
 // 1920x1080 HUD space -> the 400x225 screen units of the UI (plat_ui)
 // port-internal: straight to the chapter select (back from the old journal screen, the Start+L test shortcut)

uint32_t owRGBA(uint32_t rgb, float alpha) { // Color * alpha for the rect/glyph tints (0xRRGGBB, straight alpha byte)
	int a = (int)(fminf(fmaxf(alpha, 0.f), 1.f) * 255.f + 0.5f);
	return (rgb << 8) | (uint32_t)a;
}
float owLerp(float a, float b, float t) { return a + (b - a) * t; }
static uint32_t owRng = 0x2545F491u; // Calc.Random stand-in (the decompile uses an unseeded System.Random here)
float owRandFloat(float max) { owRng ^= owRng << 13; owRng ^= owRng >> 17; owRng ^= owRng << 5; return (owRng & 0xFFFFFF) / 16777216.0f * max; }
float owRandRange(int min, int max) { return (float)min + owRandFloat((float)(max - min)); }

// ------------------------------------------------------------------ input (Input.MenuConfirm / MenuCancel / MenuUp / Down / Left / Right .Pressed)
OuiInput owIn; // up/down/left/right include the VirtualButton repeat (0.4 s, then every 0.1 s)

// ------------------------------------------------------------------ Monocle Wiggler
std::deque<Wiggler> wigglers;

// ------------------------------------------------------------------ ActiveFont / MTexture drawing in 1920x1080 HUD space
float activeLineHeight() { return (float)fontLine * UI_TEXT_K; }
void activeMeasure(const char *s, float &w, float &h) { // ActiveFont.Measure at scale 1
	int lines = 1; for (const char *c = s; *c; c++) if (*c == '\n') lines++;
	w = textWidth(s, 1.f); h = lines * activeLineHeight();
}
// ActiveFont.Draw / DrawOutline(text, position, justify, scale, color, stroke, strokeColor)
void activeDraw(const char *s, float x, float y, float jx, float jy, float scale, uint32_t rgba, float stroke, uint32_t strokeRgba) {
	// Left-justified labels do not use their width; avoid re-measuring them every
	// frame (the common case for option labels and buttons).
	float w = jx != 0.f ? textWidth(s, 1.f) : 0.f;
	int lines = 1; for (const char *p = s; *p; p++) if (*p == '\n') lines++;
	float h = (float)lines * activeLineHeight();
	float x0 = x - jx * w * scale, y0 = y - jy * h * scale, sc = scale * HS;
	if (stroke > 0.f) { // four-direction outline: the 3x3 ring cost 8 copies for a subpixel halo
		drawText(s, (x0 - stroke) * HS, y0 * HS, sc, strokeRgba);
		drawText(s, (x0 + stroke) * HS, y0 * HS, sc, strokeRgba);
		drawText(s, x0 * HS, (y0 - stroke) * HS, sc, strokeRgba);
		drawText(s, x0 * HS, (y0 + stroke) * HS, sc, strokeRgba);
	}
	drawText(s, x0 * HS, y0 * HS, sc, rgba);
}
// Dialog.Clean(key): the first page's text of a dialog.txt entry
std::unordered_map<std::string, std::string, SubNameHash, SubNameEq> dialogCleanCache; static const char *dialogCleanCacheFile = nullptr; // key -> text, per dialog file: the bottom screen asks for the same 3-5 strings every frame, each a search of the 167 KB file
static std::string dialogCleanSlow(const char *key);
std::string dialogClean(const char *key) {
	const char *file = dialogPath();
	if (!dialogFileTried || dialogCleanCacheFile != file || dialogFile.empty()) { dialogCleanCache.clear(); dialogCleanCacheFile = file; } // the file is (re)loaded / the language changed: start over
	char kbuf[96]; std::string kbig; std::string_view lookup;
	size_t kn = strlen(key);
	if (kn < sizeof kbuf) { for (size_t i = 0; i < kn; i++) kbuf[i] = (char)toupper((unsigned char)key[i]); lookup = std::string_view(kbuf, kn); }
	else { kbig = key; for (char &c : kbig) c = (char)toupper((unsigned char)c); lookup = kbig; }
	auto it = dialogCleanCache.find(lookup);
	if (it != dialogCleanCache.end()) return it->second;
	std::string r = dialogCleanSlow(key);
	if (dialogFileTried && !dialogFile.empty()) dialogCleanCache.emplace(std::string(lookup), r);
	return r;
}
static std::string dialogCleanSlow(const char *key) {
	if (!dialogFileTried) {
		dialogFileTried = true;
		size_t n; uint8_t *d = plat_load(dialogPath(), &n);
		if (d) { dialogFile = "\n"; dialogFile.append((const char *)d, n); free(d); }
		// Index the whole file once. Building the Options menu asks for ~50 keys;
		// scanning 167 KB per key stalled the first menu entry for hundreds of ms.
		size_t pos = 0; bool have = false; std::string cur;
		while (pos < dialogFile.size()) {
			size_t e = dialogFile.find('\n', pos); if (e == std::string::npos) e = dialogFile.size();
			std::string_view line(dialogFile.data() + pos, e - pos);
			if (!line.empty()) {
				if (line[0] == '=') { cur.assign(line.data() + 1, line.size() - 1); have = true; }
				else if (have) {
					size_t b1 = line.find('|'), b2 = b1 == std::string_view::npos ? b1 : line.find('|', b1 + 1), b3 = b2 == std::string_view::npos ? b2 : line.find('|', b2 + 1);
					if (b3 != std::string_view::npos) dialogCleanCache.emplace(cur, std::string(line.substr(b3 + 1)));
					have = false;
				}
			}
			pos = e + 1;
		}
	}
	std::string k = key; for (char &c : k) c = (char)toupper((unsigned char)c);
	auto it = dialogCleanCache.find(k);
	return it == dialogCleanCache.end() ? "" : it->second;
}

// A GFX.Gui texture packed at 1/6 of its (untrimmed) frame. fw/fh = the MTexture Width/Height of the frame.
// MTexture.DrawJustified(position, justify, color, scale, rotation) (alpha only: plat_draw cannot multiply a color); tint != 0 draws a flat color
void guiDraw(const GuiTex &t, float x, float y, float jx, float jy, float alpha, float scale, float rot, uint32_t tint) {
	if (t.sub < 0) return;
	const Sub &u = subs[t.sub];
	drawCalls++;
	plat_alpha = alpha;
	if (rot != 0.f) plat_draw_rot(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, jx * u.w, jy * u.h, scale, scale, rot, tint);
	else plat_draw(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, jx * u.w, jy * u.h, scale, scale, tint);
	plat_alpha = 1.f;
}
// MTexture.DrawOutlineJustified: eight black copies at +-1, then the texture
void guiDrawOutline(const GuiTex &t, float x, float y, float jx, float jy, float alpha, float scale, float rot) {
	for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (i || j) guiDraw(t, x + i, y + j, jx, jy, alpha, scale, rot, 0x000000FFu);
	guiDraw(t, x, y, jx, jy, alpha, scale, rot);
}

// ------------------------------------------------------------------ ButtonUI (Input.GuiButton -> the Switch glyph set)
// the atlas files are named by button position (ns/a draws the letter B, ns/b draws A), so the A glyph is loaded from ns/b and vice versa
static GuiTex guiNsA, guiNsB;
const GuiTex &guiButton(int b) { return b == BTN_CONFIRM ? guiNsA : guiNsB; }
void guiButtonsLoad() { if (guiNsA.fw == 0) { guiNsA.load("gui/controls/ns/b", 64, 64); guiNsB.load("gui/controls/ns/a", 64, 64); } }
static float buttonUIWidth(const std::string &label, int b) { float w, h; activeMeasure(label.c_str(), w, h); return w + 8.f + guiButton(b).fw; }
static void buttonUIRender(float px, float py, const std::string &label, int b, float scale, float justifyX = 0.5f, float wiggle = 0.f, float alpha = 1.f) {
	const GuiTex &g = guiButton(b);
	float num = buttonUIWidth(label, b);
	px -= scale * num * (justifyX - 0.5f);
	// mTexture.Draw(position, origin (Width - num/2, Height/2), White * alpha, scale + wiggle)
	if (g.sub >= 0) {
		const Sub &u = subs[g.sub]; float k = (g.fw - num / 2.f) / g.fw; // origin x as a fraction of the frame
		drawCalls++; plat_alpha = alpha;
		plat_draw(u.page, u.x, u.y, u.w, u.h, px * HS, py * HS, k * u.w, 0.5f * u.h, scale + wiggle, scale + wiggle, 0);
		plat_alpha = 1.f;
	}
	float wl, hl; activeMeasure(label.c_str(), wl, hl); // DrawText: justify (num/2 / width, 0.5), outline 2
	activeDraw(label.c_str(), px, py, (num / 2.f) / wl, 0.5f, scale + wiggle, owRGBA(0xFFFFFF, alpha), 2.f, owRGBA(0x000000, alpha));
}

// ------------------------------------------------------------------ ScreenWipe + FadeWipe
// 2D triangle fill for the wipes (ScreenWipe.DrawPrimitives): one GPU triangle in UI units
void owFillTri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba) {
	drawCalls++; plat_tri(x0, y0, x1, y1, x2, y2, rgba);
}
// MountainWipe: three triangles sweeping up (out) / away (in) in 1920x1080 space, ScreenWipe.WipeColor (black)

// ------------------------------------------------------------------ HiresSnow

// ------------------------------------------------------------------ entities
int owEntityCounter = 0;

// ------------------------------------------------------------------ Oui

// ------------------------------------------------------------------ MenuButton

// ------------------------------------------------------------------ InputEntity (Overworld.InputEntity: the Back / Confirm prompts)

// ------------------------------------------------------------------ Overworld

bool Oui::selected() const { return ow && ow->Current == this; }
uint32_t MenuButton::selectionColor() { // selected ? (!DisableFlashes && !BetweenInterval(0.1) ? B : A) : White
	if (!selected) return 0xFFFFFFFFu;
	bool between = fmodf(ow->TimeActive, 0.2f) > 0.1f;
	return (!settings.DisableFlashes && !between) ? 0xFCFF59FFu : 0x84FF54FFu;
}
void MenuButton::setSelected(bool v) {
	if (!selected && v) {
		if (MenuButton *s = getSelection(*ow)) s->setSelected(false);
		selected = true; canAcceptInput = false; onSelect();
	} else if (selected && !v) { selected = false; onDeselect(); }
}
MenuButton *MenuButton::getSelection(Overworld &ow) { for (MenuButton *b : ow.buttons) if (b->selected) return b; return nullptr; }

Coro Overworld::gotoRoutine(Oui *next) {
	Overworld *ow = next->ow;
	while (ow->Current == nullptr) co_await waitFrame();
	ow->transitioning = true;
	ow->Next = next;
	ow->Last = ow->Current;
	ow->Current = nullptr;
	ow->Last->Focused = false;
	co_await sub(ow->Last->leave(next));
	if (next->ow != nullptr) {
		co_await sub(next->enter(ow->Last));
		next->Focused = true;
		ow->Current = next;
		ow->transitioning = false;
	}
	ow->Next = nullptr;
}

// ------------------------------------------------------------------ OuiTitleScreen
struct OuiTitleScreen : Oui {
	static const int Kind = 1;
	// const float TextY = 1000, TextOutY = 1200
	float alpha = 0, fade = 0, textY = 0;
	bool hideConfirmButton = false;
	int title = -1;
	GuiTex logo;
	static const int ReflectionSliceSize = 4;
	static const int TitleW = 1468, TitleH = 311; // GFX.Gui["title"] frame
	int reflections = 0;
#ifdef PORT_STABLE
	#define PORT_STABLE_STR_(x) #x
	#define PORT_STABLE_STR(x) PORT_STABLE_STR_(x)
	const char *version = "stable " PORT_STABLE_STR(PORT_STABLE);
#else
	const char *version = "dev";
#endif

	OuiTitleScreen() {
		kind = Kind;
		logo.load("gui/logo", 1920, 1080);
		title = findSub("gui/title");
		guiButtonsLoad();
		for (int num = TitleH - ReflectionSliceSize; num > 0; num -= ReflectionSliceSize) reflections++;
	}
	bool isStart(Overworld &overworld, int start) override;
	Coro fadeBgTo(float to) {
		while (fade != to) {
			co_await waitFrame();
			fade = approach(fade, to, DT * 2.f);
		}
	}
	Coro enter(Oui *from) override;
	Coro leave(Oui *next) override;
	void update() override;
	void render() override;
};

// ------------------------------------------------------------------ OuiOptions
static TextMenu *menuOptionsCreate();
struct OuiOptions : Oui {
	static const int Kind = 4;
	TextMenu *menu = nullptr; float alpha = 0;
	OuiOptions() { kind = Kind; }
	~OuiOptions() { delete menu; }
	void reloadMenu();
	Coro enter(Oui *from) override;
	Coro leave(Oui *next) override;
	void update() override;
	void render() override;
};

// ------------------------------------------------------------------ OuiMainMenu

void InputEntity::render() {
	float inputEase = ow->inputEase;
	if (inputEase > 0.f) {
		float num = 0.5f; int num2 = 32;
		std::string label = dialogClean("ui_cancel"), label2 = dialogClean("ui_confirm");
		float num3 = buttonUIWidth(label, BTN_CANCEL), num4 = buttonUIWidth(label2, BTN_CONFIRM);
		float x = 1880.f, y = 1024.f;
		x += (40.f + (num4 + num3) * num + (float)num2) * (1.f - easeCubeOut(inputEase));
		buttonUIRender(x, y, label, BTN_CANCEL, num, 1.f, wigglers[cancelWiggle].Value * 0.05f);
		if (ow->ShowConfirmUI) {
			x -= num * num3 + (float)num2;
			buttonUIRender(x, y, label2, BTN_CONFIRM, num, 1.f, wigglers[confirmWiggle].Value * 0.05f);
		}
	}
}

// ------------------------------------------------------------------ Overworld scene
Overworld *overworld = nullptr;
struct OverworldLoader;
static OverworldLoader *owLoader = nullptr;
static int owPendingScene = 0; // Engine.Scene = ...: applied at the end of the frame (0 none, 1 overworld)

 // assistoui.cpp
Overworld::Overworld(int startMode_, HiresSnow *snow): Snow(snow), startMode(startMode_) {
	areaViewsLoad();
	vignette = findSub("ovr/vignette");
	Mountain = new MountainRenderer(); // Add(Mountain); Add(new HudRenderer()); Add(routineEntity)
	inputEntity = new InputEntity(this);
	if (!Snow) Snow = new HiresSnow();
	Snow3D_ = new Snow3D(Mountain->Model);
	for (Snow3D::Particle *p : Snow3D_->particles) billboards.push_back(p);
	Moon = new MoonParticle3D(Mountain->Model, V3(0.f, 31.f, 0.f));
	for (MoonParticle3D::Particle *p : Moon->particles) billboards.push_back(p);
	Maddy = new Maddy3D(Mountain);
	billboards.push_back(Maddy);
	reloadMenus(startMode);
	for (Oui *u : UIs) u->added(); // Entities.UpdateLists (OverworldLoader.LoadThread): Entity.Added
	Mountain->OnEaseEnd = [this]() {
		if (Mountain->Area >= 0 && (!Maddy->Show || lastArea != Mountain->Area)) {
			Maddy->Running(Mountain->Area < 7);
			wigglers[Maddy->wiggler].start();
		}
		lastArea = Mountain->Area;
	};
	lastArea = Mountain->Area;
	if (Mountain->Area < 0) Maddy->Hide();
	else Maddy->Pos = areaViews[Mountain->Area].cursor;
	settingsApplyVolumes(); // Settings.Instance.ApplyVolumes()
}
static void mountainBlurFree();
Overworld::~Overworld() {
	for (Oui *u : UIs) delete u;
	for (int i : routineComps) if (i < (int)coros.size()) coros[i].cancel();
	for (ScreenWipe *w : wipes) delete w;
	mountainBlurFree();
	delete inputEntity; delete Snow; delete Mountain; delete Snow3D_; delete Moon; delete Maddy;
}
void Overworld::reloadMenus(int sm) {
	for (Oui *u : UIs) delete u;
	UIs.clear();
	Current = Last = nullptr;
	Oui *list[] = {new OuiChapterSelect(), new OuiChapterPanel(), new OuiJournal(), new OuiFileNaming(), new OuiFileSelect(), new OuiMainMenu(), new OuiOptions(), new OuiTitleScreen(), new OuiCredits(), newOuiAssistMode()}; // Assembly.GetTypes() of the ported Oui classes
	for (Oui *oui : list) {
		oui->Visible = false;
		oui->ow = this; // Add(oui)
		UIs.push_back(oui);
		if (oui->isStart(*this, sm)) { oui->Visible = true; Last = Current = oui; }
	}
}
void Overworld::begin() {
	SetNormalMusic();
	newWipe(true); // ScreenWipe.WipeColor = Black; new FadeWipe(this, wipeIn: true)
	EnteringPico8 = false;
	// Snow.MoveToFront: the snow renders after the wipe (render()). ReloadMountainStuff() re-uploads the GPU vertex buffers of the models: nothing to do here
}
void Overworld::update() {
	TimeActive += DT; RawTimeActive += RAW_DT; // Scene.BeforeUpdate
	for (OwEntity *e : pendingAdd) { later.push_back(e); e->added(); } // Entities.UpdateLists
	pendingAdd.clear();
	for (OwEntity *e : pendingRemove) { for (size_t k = 0; k < later.size(); k++) if (later[k] == e) { later.erase(later.begin() + k); break; } if (e->deleteOnRemove) delete e; }
	pendingRemove.clear();
	if (Mountain->Area >= 0 && !Mountain->Animating && Mountain->Area < (int)areaViews.size()) {
		V3 mountainCursor = areaViews[Mountain->Area].cursor;
		if (mountainCursor != V3()) Maddy->Pos = mountainCursor + V3(0.f, sinf(TimeActive * 2.f) * 0.02f, 0.f);
	}
	// Overlay (the Xbox/save overlays): not ported
	if (!transitioning || !ShowInputUI) inputEase = approach(inputEase, (ShowInputUI && !guiInputController) ? 1.f : 0.f, DT * 4.f);
	{ // Entities.Update: routineEntity, InputEntity, then the Ouis in UIs order, then the entities they added
		int saved = updatingEnt; updatingEnt = -10;
		for (size_t k = 0; k < routineComps.size(); k++) coros[routineComps[k]].update();
		for (size_t k = 0; k < routineComps.size();) {
			if (coros[routineComps[k]].finished || !coros[routineComps[k]].active) routineComps.erase(routineComps.begin() + k); else k++;
		}
		updatingEnt = saved;
		Snow3D_->update(TimeActive);        // Snow3D, MoonParticle3D, Maddy3D were added before the Ouis
		Moon->update();
		Maddy->update();
		std::vector<Oui *> snapshot = UIs;
		for (Oui *u : snapshot) u->update();
		std::vector<OwEntity *> lsnap = later;
		for (OwEntity *e : lsnap) e->update();
		inputEntity->update(); // depth -100000: sorted after the depth-0 entities
	}
	Mountain->Update(); // RendererList.Update: Mountain, (HudRenderer), the wipes, Snow
	for (size_t k = 0; k < wipes.size(); k++) wipes[k]->update();
	Snow->update();
	Audio::SetMusicParam("moon", (prof.lastArea == 10 && prof.mapUnlocked >= 10 && !(Current && Current->kind == OuiMainMenu::Kind)) ? 1.f : 0.f); // LastArea Farewell, unlocked, not on the main menu
	float num = 1.f; bool flag = false;
	for (ScreenWipe *w : wipes) if (!w->removed) { flag = true; num = w->Duration; }
	bool flag2 = (Current && Current->kind == OuiTitleScreen::Kind && Next == nullptr) || (Next && Next->kind == OuiTitleScreen::Kind);
	Snow->ParticleAlpha = approach(Snow->ParticleAlpha, (flag2 || flag) ? 1.f : 0.f, DT / num);
}
// MountainModel's blur, on the GPU like the original (no read-back of the screen):
//  - BeforeRender draws the mountain into `buffer` (mbScene, 400x225 here with its own depth buffer), then GaussianBlur.Blur(buffer, blurA, blurB,
//    fade 0.75, clear, Samples.Five): buffer drawn into the half-size blurA (PointClamp), the horizontal pass into blurB, the vertical one back
//    (here the two half-size targets are 200x112, swapped the same way);
//  - Render draws buffer, then blurB scaled 2x with LinearClamp over it.
// GaussianBlur5 (Effects/GaussianBlur.xnb): taps at -4, -2, 0, +2, +4 texels of the 960x540 target weighted 0.15, 0.2, 0.3, 0.2, 0.15, i.e. uv
// offsets of 2 / 960 and 4 / 960 (0.417 and 0.833 texels at 200, bilinear), then the sum times (1 - fade * (1 - length(uv - 0.5))) in each pass:
// the fade is a mask texture multiplied into the target after each pass.
// Not like the original: the targets are 200x112 instead of 960x540 (the view is 400x225), and their last column / row sample the empty texel
// past the image instead of repeating the edge one (a 3DS texture is a power of two wide). Option FXP_MOUNTAINBLUR.
static const int MB_W = UI_W / 2, MB_H = UI_H / 2;
static int mbScene = -2, mbA = -2, mbB = -2, mbMask = -2;
static bool mbOn = false; // this frame draws the mountain into mbScene
static void mountainBlurBegin() {
	mbOn = false;
	if (stereoRequested || !fxPassOn(FXP_MOUNTAINBLUR)) return;
	if (mbScene == -2) { mbScene = plat_rt_create3d(UI_W, UI_H); mbA = plat_rt_create(MB_W, MB_H); mbB = plat_rt_create(MB_W, MB_H); }
	if (mbMask == -2) { // the fade factor per half-size pixel, grey in rgb and a; the texture is a power of two, the mask in its top-left corner
		std::vector<uint8_t> px((size_t)256 * 128 * 4, 255);
		for (int y = 0; y < MB_H; y++) for (int x = 0; x < MB_W; x++) {
			float dx = (x + 0.5f) / MB_W - 0.5f, dy = (y + 0.5f) / MB_H - 0.5f;
			uint8_t f = (uint8_t)((1.f - 0.75f * (1.f - sqrtf(dx * dx + dy * dy))) * 255.f + 0.5f);
			uint8_t *p = &px[((size_t)y * 256 + x) * 4]; p[0] = p[1] = p[2] = p[3] = f;
		}
		mbMask = plat_fxtex_create(256, 128, px.data());
	}
	if (mbScene < 0 || mbA < 0 || mbB < 0 || mbMask < 0) return;
	mbOn = true;
	plat_rt_set(mbScene); plat_ui(true); plat_rt_clear(0x000000FFu); // UI units 1:1 in the target (plat_rt_set picks the game scale)
}
static void mountainBlurEnd() {
	if (!mbOn) return;
	if (fxPassApprox(FXP_MOUNTAINBLUR)) { // Approximate (EFFECTS.md): the half-size copy averages 2 x 2 pixels (linear filter) instead of the two five-tap passes; the fade twice, as after them
		plat_rt_set(mbA); plat_ui(true); plat_rt_clear(0x00000000u);
		plat_rt_blit(mbScene, RT_BLIT_OVERLIN, 0.f, 0.f, (float)MB_W, (float)MB_H);
		for (int k = 0; k < 2; k++) plat_fxtex_mul(mbMask, 0.f, 0.f, (float)MB_W, (float)MB_H, MB_W, MB_H);
		plat_rt_set(-1); plat_ui(true);
		plat_rt_blit(mbScene, RT_BLIT_OVER, 0.f, 0.f, (float)UI_W, (float)UI_H);
		plat_rt_blit(mbA, RT_BLIT_OVERLIN, 0.f, 0.f, (float)UI_W, (float)UI_H);
		return;
	}
	static const float tw[5] = {0.15f, 0.2f, 0.3f, 0.2f, 0.15f};
	const float ox[5] = {-4.f * MB_W / 960.f, -2.f * MB_W / 960.f, 0.f, 2.f * MB_W / 960.f, 4.f * MB_W / 960.f};
	const float oy[5] = {-4.f * MB_H / 540.f, -2.f * MB_H / 540.f, 0.f, 2.f * MB_H / 540.f, 4.f * MB_H / 540.f};
	plat_rt_set(mbA); plat_ui(true); plat_rt_clear(0x00000000u);
	plat_rt_blit(mbScene, RT_BLIT_OVER, 0.f, 0.f, (float)MB_W, (float)MB_H);        // buffer -> blurA, nearest
	plat_rt_set(mbB); plat_ui(true); plat_rt_clear(0x00000000u);
	plat_rt_blur_taps(mbA, true, 5, ox, tw); plat_fxtex_mul(mbMask, 0.f, 0.f, (float)MB_W, (float)MB_H, MB_W, MB_H); // horizontal pass, times the fade
	plat_rt_set(mbA); plat_ui(true); plat_rt_clear(0x00000000u);
	plat_rt_blur_taps(mbB, false, 5, oy, tw); plat_fxtex_mul(mbMask, 0.f, 0.f, (float)MB_W, (float)MB_H, MB_W, MB_H); // vertical pass
	plat_rt_set(-1); plat_ui(true);
	plat_rt_blit(mbScene, RT_BLIT_OVER, 0.f, 0.f, (float)UI_W, (float)UI_H);       // Render: buffer
	plat_rt_blit(mbA, RT_BLIT_OVERLIN, 0.f, 0.f, (float)UI_W, (float)UI_H);        // then the blur, scaled 2x, linear
}
static void mountainBlurFree() {
	for (int *r : {&mbScene, &mbA, &mbB}) { if (*r >= 0) plat_rt_free(*r); *r = -2; }
	if (mbMask >= 0) plat_fxtex_free(mbMask); mbMask = -2;
}

static void releaseLevelTargets() {
	effectsTargetsReset();
	distortReleaseTargets();
	trailReleaseTarget();
}
void game_prepare_stereo(bool requested) {
	if (requested == stereoRequested) return;
	stereoRequested = requested;
	// Outside the GPU frame so a slider change can reclaim VRAM immediately.
	mountainBlurFree();
	releaseLevelTargets();
}

void Overworld::render() {
	mountainBlurBegin();           // with the blur on, the mountain goes into its own target (MountainModel.buffer)
	rect(0, 0, UI_W, UI_H, 0x000000FF); // Engine.ClearColor
	Mountain->Render(billboards); // MountainRenderer.BeforeRender + Render
	mountainBlurEnd();             // GaussianBlur.Blur and MountainModel.Render's buffer + blurB
	if (vignette >= 0) { const Sub &u = subs[vignette]; drawCalls++; plat_alpha = 0.2f; plat_draw(u.page, u.x, u.y, u.w, u.h, 0, 0, 0, 0, 1, 1, 0); plat_alpha = 1.f; } // OVR.Atlas["vignette"].Draw(.., White * 0.2)
	plat_stereo_layer(STEREO_SKY);
	{ // HudRenderer: the HUD-tagged entities, larger Depth first (Ouis 0, file slots 0 / -10, InputEntity -100000)
		std::vector<OwEntity *> list;
		for (Oui *u : UIs) if (u->Visible) list.push_back(u);
		for (OwEntity *e : later) if (e->sceneRender && e->Visible) list.push_back(e);
		std::stable_sort(list.begin(), list.end(), [](OwEntity *a, OwEntity *b) { return a->depth > b->depth; });
		for (OwEntity *e : list) e->render();
	}
	plat_stereo_layer(STEREO_CARD); // menus between the mountain and foreground snow / button prompts
	inputEntity->render();
	for (ScreenWipe *w : wipes) w->render();
	Snow->render(); // MoveToFront(Snow): rendered last
}

// ------------------------------------------------------------------ OverworldLoader
      // levelenter.cpp (Celeste/Postcard.cs)
   // chapterselect.cpp / ui.cpp / settings.cpp
struct OverworldLoader {
	PostcardScreen *postcard = nullptr; bool showVariantPostcard = false, showUnlockCSidePostcard = false; // OverworldLoader.postcard / showVariantPostcard / showUnlockCSidePostcard
	int StartMode;
	bool loaded = false, fadeIn = true;
	Overworld *ow = nullptr;
	HiresSnow *Snow = nullptr;
	int routineCoro = -1;
	FadeWipe *wipe = nullptr;
	OverworldLoader(int sm, HiresSnow *snow = nullptr): StartMode(sm) { Snow = snow ? snow : new HiresSnow(); }
	~OverworldLoader() { postcardFree(postcard); if (routineCoro >= 0 && routineCoro < (int)coros.size()) coros[routineCoro].cancel(); delete wipe; delete Snow; }
	void begin() {
		// Add(new HudRenderer()); Add(Snow)
		if (fadeIn) wipe = new FadeWipe(true);
		// Session session = SaveData.Instance.CurrentSession: the port keeps the finished run in `sess` (cleared below once the postcard is shown, as OuiChapterPanel nulls CurrentSession)
		if (StartMode == 0 /* SM_TITLESCREEN */ && !settings.VariantsUnlocked) { // LoadThread: CheckVariantsPostcardAtLaunch (Settings.LastVersion is never set here: only the 24-heart save check remains)
			refreshSlots();
			for (int i = 0; i < PROF_SLOTS; i++) if (slotUsed[i]) { int hearts = 0; for (int k = 0; k < PROF_AREAS; k++) hearts += slotPreview[i].area[k].heart; if (hearts >= 24) { showVariantPostcard = true; break; } }
		}
		routineCoro = coroAlloc(); coros[routineCoro].start(routine());
		// LoadThread runs synchronously (MTN.Load / LoadData are done by overworldBegin)
		ow = new Overworld(StartMode, Snow); Snow = nullptr;
		loaded = true;
	}
	Coro routine() {
		if (StartMode == 2 /* SM_AREA_COMPLETE */ || StartMode == 3 /* SM_AREA_QUIT */) { // session != null
			if (sess.unlockedCSide) showUnlockCSidePostcard = true;
			if (!settings.VariantsUnlocked && totalHeartGems() >= 24) showVariantPostcard = true;
		}
		if (showUnlockCSidePostcard) {
			co_await waitSeconds(3.f);
			postcard = postcardNew("POSTCARD_CSIDES", "event:/ui/main/postcard_csides_in", "event:/ui/main/postcard_csides_out");
			co_await sub(postcardDisplay(postcard));
			sess.unlockedCSide = false; // the CurrentSession is dropped once the chapter panel has used it
		}
		while (!loaded) co_await waitFrame();
		if (showVariantPostcard) {
			co_await waitSeconds(3.f);
			settings.VariantsUnlocked = 1;
			postcardFree(postcard); postcard = postcardNew("POSTCARD_VARIANTS", "event:/new_content/ui/postcard_variants_in", "event:/new_content/ui/postcard_variants_out");
			co_await sub(postcardDisplay(postcard));
			settingsSave(); // UserIO.SaveHandler(file: false, settings: true)
		}
		owPendingScene = 1; // Engine.Scene = overworld
	}
	void update() {
		int saved = updatingEnt; updatingEnt = -9;
		if (routineCoro >= 0) coros[routineCoro].update();
		postcardTick(postcard); // Postcard.Update (EaseButtinIn)
		updatingEnt = saved;
		if (wipe) wipe->update();
		if (Snow) Snow->update(); else if (ow && ow->Snow) ow->Snow->update(); // RendererList.Update
	}
	void render() {
		rect(0, 0, UI_W, UI_H, 0x000000FF);
		if (wipe) wipe->renderFit();
		HiresSnow *s = Snow ? Snow : (ow ? ow->Snow : nullptr);
		if (s) s->render();
		plat_stereo_layer(STEREO_SKY);
		postcardRender(postcard); // Postcard (Tags.HUD)
	}
};

static void overworldEnd() {
	if (overworld) { overworld->end(); delete overworld; overworld = nullptr; }
	if (owLoader) { delete owLoader; owLoader = nullptr; }
	wigglers.clear(); // every user (entities, items, Maddy3D) went with the scene
	mtnRelease();
}
void overworldBegin(int startMode, bool unlockAll, HiresSnow *snow) { // Engine.Scene = new OverworldLoader(startMode)
	uiHires = true; // text is measured with the UI text size while the scene is built and updated
	testShortcutUnlock = unlockAll; cheatRefresh();
#ifdef __3DS__
	const bool leavingLevel = perfScene().map >= 0;
	if (leavingLevel) Audio::LogLevelExitSources("before_cleanup");
#endif
	levelSoundsEnd();
	if (pauseFx) {
		Audio::StopPausedLevelSounds();
		clearPauseAudio();
	}
#ifdef __3DS__
	if (leavingLevel) Audio::LogLevelExitSources("after_cleanup");
#endif
	overworldEnd();
	releaseLevelTargets();
	tileCacheFree(); plat_pages_phase(0); // the Overworld-only atlas pages replace the gameplay ones (3DS linear heap), before the mountain loads
	uiMode = UI_OVERWORLD; uiIndex = 0;
	guiButtonsLoad();
	owLoader = new OverworldLoader(startMode, snow);
	owLoader->begin();
	uiHires = false;
}
void overworldUpdate() {
	uiHires = true;
	struct Off { ~Off() { uiHires = false; } } off;
	if (owLoader) owLoader->update();
	else if (overworld) overworld->update();
	if (owPendingScene == 1) { // Engine.Update: scene.End(); scene = nextScene; scene.Begin()
		owPendingScene = 0;
		overworld = owLoader->ow; owLoader->ow = nullptr;
		delete owLoader; owLoader = nullptr;
		overworld->begin();
	}
	if (overworld && overworld->pendingMode == PENDING_START_PROLOGUE) { // LevelEnter.Go(new Session(new AreaKey(0)))
		overworldEnd();
		selChap = 0; selSide = 0; prof.lastArea = 0; prof.lastMode = 0;
		oldViewArea = 0; oldViews = currentView(0); profileSave();
		beginChapter();
	} else if (overworld && overworld->pendingMode == PENDING_START_CHAPTER) { // LevelEnter.Go(new Session(Area), fromSaveData: false)
		int c = overworld->pendingChapter, sd = overworld->pendingSide;
		overworldEnd();
		selChap = c; selSide = sd; prof.lastArea = (uint8_t)c; prof.lastMode = (uint8_t)sd;
		oldViewArea = c; oldViews = currentView(c); profileSave();
		beginChapter();
	} else if (overworld && overworld->pendingMode >= 0) { // a bridge handed over to an old screen
		int m = overworld->pendingMode;
		overworldEnd();
		uiMode = m; uiIndex = 0;
	}
}
void overworldRender() {
	uiHires = true; plat_ui(true); // the Overworld draws at the real screen resolution with the hi-res font
	if (owLoader) owLoader->render();
	else if (overworld) overworld->render();
	plat_ui(false); uiHires = false;
}

// ------------------------------------------------------------------ OuiTitleScreen
bool OuiTitleScreen::isStart(Overworld &overworld, int start) {
	if (start == SM_TITLESCREEN) {
		overworld.ShowInputUI = false;
		overworld.Mountain->SnapCamera(-1, mountainTarget());
		textY = 1000.f; alpha = 1.f; fade = 1.f;
		return true;
	}
	textY = 1200.f;
	return false;
}
Coro OuiTitleScreen::enter(Oui *from) {
	co_await waitFrame();
	ow->ShowInputUI = false;
	MountainCamera camera = ow->Mountain->Camera();
	V3 rotateLookAt = MountainRenderer::RotateLookAt();
	V3 val = v3SafeNormalize(camera.Position - V3(rotateLookAt.x, camera.Position.y - 2.f, rotateLookAt.z));
	MountainCamera transform(rotateLookAt + val * 20.f, camera.Target);
	addCoro(fadeBgTo(1.f));
	hideConfirmButton = false;
	Visible = true;
	ow->Mountain->EaseCamera(-1, transform, 2.f, false);
	float start = textY;
	co_await waitSeconds(0.4f);
	int tw = createTween(TW_ONESHOT, easeCubeInOut, 0.6f, [this, start](Tween &t) { alpha = t.percent; textY = owLerp(start, 1000.f, t.eased); });
	co_await tweenWait(tw);
	ow->Mountain->SnapCamera(-1, mountainTarget());
}
Coro OuiTitleScreen::leave(Oui *next) {
	ow->ShowInputUI = true;
	ow->Mountain->GotoRotationMode();
	float start = textY;
	int tw = createTween(TW_ONESHOT, easeCubeInOut, 0.6f, [this, start](Tween &t) { alpha = 1.f - t.percent; textY = owLerp(start, 1200.f, t.eased); });
	co_await tweenWait(tw);
	co_await sub(fadeBgTo(0.f));
	Visible = false;
}
void OuiTitleScreen::update() {
	if (selected() && owIn.confirm && !hideConfirmButton) { // Input.AnyGamepadConfirmPressed
		Audio::Play("event:/ui/main/title_firstinput", 0.f, 0.f); // Audio.Play
		ow->gotoUI<OuiMainMenu>();
	}
	OwEntity::update();
}
void OuiTitleScreen::render() {
	rect(-10 * HS, -10 * HS, 1940 * HS, 1100 * HS, owRGBA(0x000000, fade)); // Draw.Rect(-10,-10,1940,1100, Black * fade)
	if (!hideConfirmButton) guiDraw(guiButton(BTN_CONFIRM), 1840.f, textY, 1.f, 1.f, alpha, 1.f); // Input.GuiButton(MenuConfirm).DrawJustified(...)
	{ // ActiveFont.Draw(version, (80, textY), justify (0,1), scale 0.5, DarkSlateBlue)
		activeDraw(version, 80.f, textY, 0.f, 1.f, 0.5f, 0x483D8BFF);
	}
	if (alpha > 0.f) {
		float num = 0.5f + (1.f - 0.5f) * easeSineOut(alpha);
		const float LogoH = 1080.f, LogoW = 1920.f; // Image(GFX.Gui["logo"]) is the full 1920x1080 frame, origin at its centre
		guiDraw(logo, 960.f, 540.f, 0.5f, 0.5f, alpha, num);
		float num2 = ow->TimeActive * 3.f;
		float num3 = 1.f / (float)reflections * ((float)M_PI * 2.f) * 2.f;
		float num4 = (float)TitleW / LogoW * num;
		if (title >= 0) {
			const Sub &u = subs[title];
			for (int i = 0, srcRow = TitleH - ReflectionSliceSize; i < reflections; i++, srcRow -= ReflectionSliceSize) {
				float num5 = (float)i / (float)reflections;
				float num6 = sinf(num2) * 32.f * num5;
				float px = 960.f + num6 * num4, py = 540.f + (LogoH * 0.5f + (float)(i * ReflectionSliceSize)) * num4;
				float num7 = easeCubeIn(1.f - num5) * alpha * 0.9f;
				// the slice is 4 source rows; the packed title is at the UI scale, so the slice is drawn from the packed row that covers its middle
				int row = (int)((srcRow + ReflectionSliceSize / 2) * HS); if (row >= u.h) row = u.h - 1;
				drawCalls++;
				plat_alpha = num7;
				plat_draw(u.page, u.x, u.y + row, u.w, 1, px * HS, py * HS, u.w / 2.0f, 0.5f, num4, (ReflectionSliceSize * HS) * num4, 0); // Scale (1, -1): each 4-row slice is one stretched packed row, so mirroring it changes nothing (the slice order does the flip)
				plat_alpha = 1.f;
				num2 += num3 * (sinf(ow->TimeActive + (float)i * ((float)M_PI * 2.f) * 0.04f) + 1.f);
			}
		}
	}
}

// ------------------------------------------------------------------ OuiMainMenu
Coro OuiMainMenu::enter(Oui *from) {
	plat_prefetch_ambience("event:/ui/main/button_climb");
	if ((from && from->kind == OuiTitleScreen::Kind) || (from && from->kind == OuiFileSelect::Kind)) {
		Audio::Play("event:/ui/main/whoosh_list_in", 0.f, 0.f); // Audio.Play
		co_await waitSeconds(0.1f);
	}
	if (from && from->kind == OuiTitleScreen::Kind) {
		MenuButton::clearSelection(*ow);
		climbButton->startSelected();
	}
	Visible = true;
	if (mountainStartFront) ow->Mountain->SnapCamera(-1, MountainCamera(V3(0.f, 6.f, 12.f), MountainRenderer::RotateLookAt()));
	ow->Mountain->GotoRotationMode();
	ow->Maddy->Hide();
	for (MenuButton *b : mbuttons) b->tweenIn(0.2f);
	co_await waitSeconds(0.2f);
	Focused = true;
	mountainStartFront = false;
	co_await waitFrame();
}
Coro OuiMainMenu::leave(Oui *next) {
	Focused = false;
	createTween(TW_ONESHOT, easeCubeInOut, 0.2f, [this](Tween &t) { ease = 1.f - t.eased; px = owLerp(160.f, -500.f, t.eased); py = 160.f; });
	bool keepClimb = climbButton->isSelected() && !(next && next->kind == OuiTitleScreen::Kind);
	for (MenuButton *b : mbuttons) if (!(b == climbButton && keepClimb)) b->tweenOut(0.2f);
	co_await waitSeconds(0.2f);
	if (keepClimb) addCoro(slideClimbOutLate());
	else Visible = false;
}
void OuiMainMenu::update() {
	if (selected() && Focused && owIn.cancel) {
		Focused = false;
		Audio::Play("event:/ui/main/whoosh_list_out", 0.f, 0.f); Audio::Play("event:/ui/main/button_back", 0.f, 0.f);
		ow->gotoUI<OuiTitleScreen>();
	}
	OwEntity::update();
}
void OuiMainMenu::onBegin() {
	Audio::Play("event:/ui/main/whoosh_list_out", 0.f, 0.f); Audio::Play("event:/ui/main/button_climb", 0.f, 0.f); // PlayMode.Event branch not applicable
	ow->gotoUI<OuiFileSelect>();
}
void OuiMainMenu::onOptions() {
	Audio::Play("event:/ui/main/button_select", 0.f, 0.f); Audio::Play("event:/ui/main/whoosh_large_in", 0.f, 0.f);
	ow->gotoUI<OuiOptions>();
}
void OuiMainMenu::onExit() {
	Audio::Play("event:/ui/main/button_select", 0.f, 0.f);
	Focused = false;
	ow->newWipe(false, []() { uiQuit = true; }); // Engine.Scene = new Scene(); Game.Exit()
}

// ------------------------------------------------------------------ TextMenu.Update
void TextMenu::update() {
	OwEntity::update(); // base.Update: the item wigglers
	if (OnUpdate) OnUpdate();
	if (Focused) {
		if (owIn.down) { if (!owIn.downRepeating || Selection != LastPossibleSelection()) MoveSelection(1, true); }
		else if (owIn.up && (!owIn.upRepeating || Selection != FirstPossibleSelection())) MoveSelection(-1, true);
		if (Current()) {
			if (owIn.left) Current()->LeftPressed();
			if (owIn.right) Current()->RightPressed();
			if (owIn.confirm) {
				Current()->ConfirmPressed();
				if (Current()->OnPressed) Current()->OnPressed();
			}
			if (owIn.journal && Current()->OnAltPressed) Current()->OnAltPressed();
		}
		if (!owIn.confirm) {
			if (owIn.cancel && OnCancel) OnCancel();
			// Input.ESC / Input.Pause: no 3DS binding
		}
	}
	for (Item *item : items) {
		if (item->OnUpdate) item->OnUpdate();
		item->Update();
	}
	if (!ow) ownRaw += RAW_DT; // a menu outside the Overworld scene (FileErrorOverlay): its own RawTimeActive for Scene.OnRawInterval
	if (settings.DisableFlashes) HighlightColor = 0x84FF54;
	else if (ow ? ow->onRawInterval(0.1f) : ((int)((ownRaw - RAW_DT) / 0.1f) < (int)(ownRaw / 0.1f))) HighlightColor = HighlightColor == 0x84FF54 ? 0xFCFF59 : 0x84FF54;
	if (AutoScroll) {
		if (Height > ScrollableMinSize()) py += (ScrollTargetY() - py) * (1.f - (float)pow(0.009999999776482582, (double)RAW_DT));
		else py = 540.f;
	}
}

// ------------------------------------------------------------------ MenuOptions.Create (Celeste/MenuOptions.cs) with the rows the 3DS has a counterpart for
// Left out (no counterpart, not stubs): Rumble (no rumble hardware), the keyboard config, the PC video rows (fullscreen, window scale, vsync, viewport).
// The language row is a slider of the installed languages (the original opens LanguageSelectUI). Not yet reachable from here: the button config
// (options_btnconfig: the port's ButtonConfigUI lives in the pause menu's Options).
// The port-added effects switches (EFFECTS.md), shared by Options > Video (OuiOptions) and the in-level pause Options > Effects screen (uiMode UI_FX).
void menuEffectsAdd(TextMenu *menu) {
	// port options, no original dialog keys: the effects passes (EFFECTS.md). Dark rooms (gameplay) cannot be turned off; the COSMETIC passes can.
	menu->Add(new TextMenu::SubHeader(langIndex == LANG_ZH ? "特效（暗处始终打开）" : "Effects (dark rooms: always on)"));
	menu->Add((new TextMenu::Slider(langIndex == LANG_ZH ? "光照精度" : "Light buffer", [](int i) -> std::string { if (langIndex == LANG_ZH) return i == 0 ? "完整" : "一半"; return i == 0 ? "Full" : "Half"; }, 0, 1, settings.FxQuality >= 1 ? 1 : 0))
	              ->Change([](int v) { settings.FxQuality = (uint8_t)v; effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(ambientOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_AMBIENT)))
	              ->Change([](int v) { fxPassSetMode(FXP_AMBIENT, v); effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(bloomOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_BLOOM)))
	              ->Change([](int v) { fxPassSetMode(FXP_BLOOM, v); effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(gradeOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_GRADE)))
	              ->Change([](int v) { fxPassSetMode(FXP_GRADE, v); effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(distortOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_DISTORT)))
	              ->Change([](int v) { fxPassSetMode(FXP_DISTORT, v); effectsTargetsReset(); }));
	menu->Add((new TextMenu::OnOff(langIndex == LANG_ZH ? "镜中倒影（较慢）" : "Mirror reflections (cosmetic, heavy)", fxPassOn(FXP_MIRROR)))->Change([](int b) { fxPassSet(FXP_MIRROR, b != 0); effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(dustOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_DUSTEDGES)))
	              ->Change([](int v) { fxPassSetMode(FXP_DUSTEDGES, v); effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(mountainBlurOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_MOUNTAINBLUR)))
	              ->Change([](int v) { fxPassSetMode(FXP_MOUNTAINBLUR, v); effectsTargetsReset(); }));
	menu->Add((new TextMenu::OnOff(langIndex == LANG_ZH ? "极光虚化（较慢）" : "Northern lights blur (heavy)", fxPassOn(FXP_NLBLUR)))->Change([](int b) { fxPassSet(FXP_NLBLUR, b != 0); effectsTargetsReset(); }));
	menu->Add((new TextMenu::Slider(shadowsOptionLabel(), [](int i) -> std::string { return i == 0 ? dialogClean("options_off") : std::string(fxModeLabel(i)); }, 0, 2, fxPassMode(FXP_SHADOWS)))
	              ->Change([](int v) { fxPassSetMode(FXP_SHADOWS, v); effectsTargetsReset(); })); // off: lights shine through walls (one gradient per light)
}

static TextMenu *menuOptionsCreate() {
	auto shakeName = [](int i) -> std::string { return dialogClean(i == 2 ? "OPTIONS_RUMBLE_ON" : i == 1 ? "OPTIONS_RUMBLE_HALF" : "OPTIONS_RUMBLE_OFF"); };
	TextMenu *menu = new TextMenu();
	menu->Add(new TextMenu::Header(dialogClean("options_title")));
	{ // OPTIONS_LANGUAGE (!inGame && Languages.Count > 1): SubHeader(""), then the language row
		std::vector<int> avail; for (int i = 0; i < LANG_COUNT; i++) if (langAvailable(i)) avail.push_back(i);
		if (avail.size() > 1) {
			menu->Add(new TextMenu::SubHeader(""));
			int cur = 0; for (size_t k = 0; k < avail.size(); k++) if (avail[k] == langIndex) cur = (int)k;
			menu->Add((new TextMenu::Slider(dialogClean("OPTIONS_LANGUAGE"), [avail](int i) -> std::string { return LANGS[avail[(size_t)i]].label; }, 0, (int)avail.size() - 1, cur))
			              ->Change([avail](int v) { langIndex = avail[(size_t)v]; langSave(); dialogReloadCaches(); }));
		}
	}
	menu->Add(new TextMenu::SubHeader(dialogClean("options_controls")));
	menu->Add((new TextMenu::Slider(dialogClean("OPTIONS_GRAB_MODE"), [](int i) { return dialogClean(i == 0 ? "OPTIONS_BUTTON_HOLD" : i == 1 ? "OPTIONS_BUTTON_INVERT" : "OPTIONS_BUTTON_TOGGLE"); }, 0, 2, settings.GrabMode))
	              ->Change([](int i) { settings.GrabMode = (uint8_t)i; grabToggle = false; })); // CreateGrabMode: Input.ResetGrab()
	{ // CreateCrouchDashMode: visible while Input.CrouchDash has a binding
		TextMenu::Item *cd = (new TextMenu::Slider(dialogClean("OPTIONS_CROUCH_DASH_MODE"), [](int i) { return dialogClean(i == 0 ? "OPTIONS_BUTTON_PRESS" : "OPTIONS_BUTTON_HOLD"); }, 0, 1, settings.CrouchDashMode))
		                          ->Change([](int i) { settings.CrouchDashMode = (uint8_t)i; });
		bindsLoad(); cd->Visible = bindMask[BA_CROUCH] != 0;
		menu->Add(cd);
	}
	menu->Add(new TextMenu::SubHeader(dialogClean("options_video")));
	menu->Add((new TextMenu::OnOff(dialogClean("OPTIONS_DISABLE_FLASH"), settings.DisableFlashes != 0))->Change([](int b) { settings.DisableFlashes = (uint8_t)b; }));
	menu->Add((new TextMenu::Slider(dialogClean("OPTIONS_DISABLE_SHAKE"), shakeName, 0, 2, settings.ScreenShake))->Change([](int i) { settings.ScreenShake = (uint8_t)i; }));
	// port option, no original dialog key: how the 400x225 view fills the 400x240 top screen
	menu->Add((new TextMenu::Slider(langIndex == LANG_ZH ? "上屏" : "Top screen", [](int i) -> std::string { return fitLabel(i); }, 0, 3, settings.ScreenFit))
	              ->Change([](int v) { settings.ScreenFit = (uint8_t)v; }));
	menu->Add((new TextMenu::Slider(langIndex == LANG_ZH ? "FPS 目标" : "Target FPS",
	              [](int i) -> std::string { return i ? "60 FPS" : "30 FPS"; }, 0, 1, game_render_60fps() ? 1 : 0))
	              ->Change([](int i) { game_set_render_60fps(i != 0); }));
	// port option: the room map on the bottom screen (routebar.cpp); off = not drawn at all
	menu->Add((new TextMenu::OnOff(minimapOptionLabel(), settings.HideMinimap == 0))->Change([](int b) { settings.HideMinimap = b ? 0 : 1; }));
	menuEffectsAdd(menu);
	menu->Add(new TextMenu::SubHeader(dialogClean("options_audio")));
	menu->Add((new TextMenu::Slider(dialogClean("options_music"), [](int i) { return std::to_string(i); }, 0, 10, settings.MusicVolume))
	              ->Change([](int v) { settings.MusicVolume = (uint8_t)v; settingsApplyVolumes(); })); // SetMusic: ApplyMusicVolume
	menu->Add((new TextMenu::Slider(dialogClean("options_sounds"), [](int i) { return std::to_string(i); }, 0, 10, settings.SFXVolume))
	              ->Change([](int v) { settings.SFXVolume = (uint8_t)v; settingsApplyVolumes(); })); // SetSfx: ApplySFXVolume
	menu->Add(new TextMenu::SubHeader(dialogClean("options_gameplay")));
	menu->Add((new TextMenu::Slider(dialogClean("options_speedrun"), [](int i) { return dialogClean(i == 0 ? "OPTIONS_OFF" : i == 1 ? "OPTIONS_SPEEDRUN_CHAPTER" : "OPTIONS_SPEEDRUN_FILE"); }, 0, 2, settings.SpeedrunClock))
	              ->Change([](int v) { settings.SpeedrunClock = (uint8_t)v; }));
	if (menu->Height > menu->ScrollableMinSize()) menu->py = menu->ScrollTargetY();
	return menu;
}

// ------------------------------------------------------------------ OuiOptions
void OuiOptions::reloadMenu() {
	float posX = 0, posY = 0; int num = -1;
	if (menu) { posX = menu->px; posY = menu->py; num = menu->Selection; ow->removeEntity(menu); menu = nullptr; /* the removed menu is deleted with the Oui's next menu */ }
	menu = menuOptionsCreate();
	if (num >= 0) { menu->Selection = num; menu->px = posX; menu->py = posY; }
	ow->addEntity(menu);
}
Coro OuiOptions::enter(Oui *from) {
	reloadMenu();
	menu->Visible = Visible = true;
	menu->Focused = false;
	for (float p = 0.f; p < 1.f; p += DT * 4.f) {
		menu->px = 2880.f + -1920.f * easeCubeOut(p);
		alpha = easeCubeOut(p);
		co_await waitFrame();
	}
	menu->Focused = true;
}
Coro OuiOptions::leave(Oui *next) {
	Audio::Play("event:/ui/main/whoosh_large_out", 0.f, 0.f); // Audio.Play
	menu->Focused = false;
	settingsSave(); // UserIO.SaveHandler(file: false, settings: true)
	for (float p = 0.f; p < 1.f; p += DT * 4.f) {
		menu->px = 960.f + 1920.f * easeCubeIn(p);
		alpha = 1.f - easeCubeIn(p);
		co_await waitFrame();
	}
	// startLanguage != Settings.Language: ReloadMenus(ReturnFromOptions): the language cannot change here
	menu->Visible = Visible = false;
	ow->removeEntity(menu); // menu.RemoveSelf()
	menu = nullptr;
}
void OuiOptions::update() {
	if (menu && menu->Focused && selected() && owIn.cancel) {
		Audio::Play("event:/ui/main/button_back", 0.f, 0.f); // Audio.Play
		ow->gotoUI<OuiMainMenu>();
	}
	OwEntity::update();
}
void OuiOptions::render() {
	if (alpha > 0.f) rect(-10 * HS, -10 * HS, 1940 * HS, 1100 * HS, owRGBA(0x000000, alpha * 0.4f)); // Draw.Rect(-10, -10, 1940, 1100, Black * alpha * 0.4)
}

// ------------------------------------------------------------------ bridges
