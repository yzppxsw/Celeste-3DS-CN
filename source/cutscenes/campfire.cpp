// campfire.cpp - Bonfire, Plateau, NPC06_Theo_Plateau and CS06_Campfire (Celeste/Bonfire.cs, Plateau.cs, NPC06_Theo_Plateau.cs, CS06_Campfire.cs): the start of Reflection.
// Madeline carries Theo to the plateau, they sleep by the fire and talk (the question menu), then CS06_StarJumpEnd waits at the top of the star jump (starjump.cpp).
// State only (fxlevel.cpp, nothing is drawn: no render targets / shaders yet): Madeline's VertexLight (PlayerLightApproach), Level.Bloom.Base (SetBloom), SnapColorGrade.
// Bonfire light / bloom: ported. Not modelled: the Theo VertexLight and BloomPoint, Input.Rumble, Theo's footstep sounds.
#include "game_internal.h"

// the room-load hooks of starjump.cpp run before the Campfire's (its OnEnd adds the StarJumpController, which the room load must not remove again)
 
// ------------------------------------------------------------------ Bonfire (Celeste/Bonfire.cs; data.Enum("mode") flags: 0 Unlit, 1 Lit, 2 Smoking)
 // light / bloom Alpha (VertexLight(0, -6, PaleVioletRed, 1, 32, 64), BloomPoint(0, -6, 1, 32))
BonfireSt bonfire;
void bonfireSetMode(int mode) { // SetMode
	bonfire.mode = mode;
	if (mode != 1 && mode != 2) bonfire.lightAlpha = bonfire.brightness = 0.f; // default: bloom.Alpha = light.Alpha = brightness = 0
	if (mode == 1) {
		float x = bonfire.ent >= 0 ? (float)ents[(size_t)bonfire.ent].x : 0.f, y = bonfire.ent >= 0 ? (float)ents[(size_t)bonfire.ent].y : 0.f;
		bonfire.loopSfx.ownX = x; bonfire.loopSfx.ownY = y;
		if (bonfire.activated) { Audio::Play("event:/env/local/campfire_start", x, y); bonfire.loopSfx.Play("event:/env/local/campfire_loop"); bonfire.spr.play(sessDreaming ? "startDream" : "start"); }
		else { bonfire.loopSfx.Play("event:/env/local/campfire_loop"); bonfire.spr.play(sessDreaming ? "burnDream" : "burn"); }
	} else if (mode == 2) bonfire.spr.play("smoking");
	else bonfire.spr.play("idle");
	bonfire.activated = true;
}
void bonfireRoomLoad() { // Bonfire ctor + Added
	bonfire.loopSfx.Stop(); bonfire = BonfireSt();
	bonfire.ent = firstEnt(E_BONFIRE); if (bonfire.ent < 0) return;
	bonfire.spr.create("campfire"); bonfire.spr.play("idle");
	bonfire.wig.init(0.2f, 4.f); bonfire.wig.onChange = [](float f) { bonfire.lightAlpha = fminf(1.f, bonfire.brightness + f * 0.25f) * bonfire.multiplier; };
	bonfireSetMode(ents[(size_t)bonfire.ent].d.flags & 3);
}
void bonfireUpdate() { // Update: the sprite animates, the loop sound follows
	if (bonfire.ent < 0) return;
	bonfire.spr.update(DT); bonfire.loopSfx.Update();
	if (bonfire.mode == 1) { // Bonfire.Update: Lit
		bonfire.multiplier = approach(bonfire.multiplier, 1.f, DT * 2.f);
		if (sceneOnInterval(0.25f)) { bonfire.brightness = 0.5f + prFloat() * 0.5f; bonfire.wig.start(); }
	}
	bonfire.wig.update();
}
void bonfireRender(const Ent &e, float cx, float cy) { // depth -5: in front of the player
	if ((int)(&e - &ents[0]) != bonfire.ent || e.removed) return;
	int s = bonfire.spr.curSub(); if (s < 0) return;
	drawSub(s, floorf((float)e.x - cx), floorf((float)e.y - cy), subs[s].w * 0.5f, (float)subs[s].h); // Justify (0.5, 1)
	if (bonfire.lightAlpha > 0.f) { lightingAdd((float)e.x, (float)e.y - 6.f, 0xDB7093FFu, bonfire.lightAlpha, 32.f, 64.f); bloomAdd((float)e.x, (float)e.y - 6.f, bonfire.lightAlpha, 32.f); }
}
void plateauRender(const Ent &e, float cx, float cy) { // the Image 'scenery/fallplateau' at the entity Position (the hitbox starts 8 px right of it)
	static int sub = -2; if (sub == -2) sub = findSub("scenery/fallplateau");
	if (sub >= 0 && !e.removed) drawSub(sub, floorf((float)(e.x - 8) - cx), floorf((float)e.y - cy), 0.f, 0.f);
}

// ------------------------------------------------------------------ the question menu of CS06_Campfire
std::vector<CfQuestion> cfQs; static std::map<std::string, std::vector<CfOption>> cfNodes; static std::set<int> cfAsked;
std::vector<int> cfCurrent; static bool cfHasOptions = false; static int cfIndex = 0; static float cfEase = 0.f;
std::vector<CfOption> cfOptData; // the live options (highlight state) of the current node, parallel to cfCurrent
static const char *cfQuestionIds[16] = {"outfor", "temple", "explain", "thankyou", "why", "depression", "defense", "vacation", "trust", "family", "grandpa", "tips", "selfie", "sleep", "sleep_confirm", "sleep_cancel"};

static bool cfDialogEntry(const char *key, std::string &spec, char &anchor, std::string &trig, std::string &text) { // the first line of a dialog.txt entry
	if (!portraitsLoaded) loadPortraits();
	if (!dialogFileTried) { dialogFileTried = true; size_t n; uint8_t *d = plat_load(dialogPath(), &n); if (d) { dialogFile = "\n"; dialogFile.append((const char *)d, n); free(d); } }
	std::string uk = key; for (char &c : uk) c = (char)toupper((unsigned char)c);
	std::string tag = "\n=" + uk + "\n"; size_t p = dialogFile.find(tag); if (p == std::string::npos) return false;
	p += tag.size();
	size_t e = dialogFile.find('\n', p); if (e == std::string::npos) e = dialogFile.size();
	std::string line = dialogFile.substr(p, e - p);
	size_t b1 = line.find('|'), b2 = b1 == std::string::npos ? b1 : line.find('|', b1 + 1), b3 = b2 == std::string::npos ? b2 : line.find('|', b2 + 1);
	if (b3 == std::string::npos) return false;
	spec = line.substr(0, b1); anchor = b2 > b1 + 1 ? line[b1 + 1] : 't'; trig = line.substr(b2 + 1, b3 - b2 - 1); text = line.substr(b3 + 1);
	return true;
}
static void cfBuildQuestions() { // new Question(id) for every id: the ask text and its portrait node
	cfQs.clear();
	for (int i = 0; i < 16; i++) {
		CfQuestion q; q.id = cfQuestionIds[i]; q.ask = "ch6_theo_ask_" + q.id; q.answer = "CH6_THEO_SAY_" + q.id; for (char &c : q.answer) c = (char)toupper((unsigned char)c);
		std::string spec, trig, text; char anchor = 't';
		if (cfDialogEntry(q.ask.c_str(), spec, anchor, trig, text)) {
			std::vector<LPage> pages; float sw = lfMaxW; int sl = lfLines; lfMaxW = 1828.f; lfLines = -1; // FancyText.Parse(text, maxLineWidth 1828, -1)
			layoutLine(pages, spec, anchor, trig, text); lfMaxW = sw; lfLines = sl;
			if (!pages.empty()) q.page = pages[0];
			if (!q.page.sprite.empty()) {
				q.hasPortrait = true; q.side = q.page.side == 0 ? -1 : q.page.side;
				q.ps = findPSprite("portrait_" + q.page.sprite); q.boxName = "textbox/" + q.page.sprite + "_ask";
				if (q.ps) { q.size = q.ps->size; q.anim = findPAnim(q.ps, "idle_" + q.page.anim); }
			}
		}
		cfQs.push_back(q);
	}
}
static int cfQ(const char *id) { for (size_t i = 0; i < cfQs.size(); i++) if (cfQs[i].id == id) return (int)i; return -1; }
static CfOption cfOpt(const char *q, const char *go) { CfOption o; o.q = cfQ(q); o.go = go; return o; }
static CfOption &cfRequire(CfOption &o, std::initializer_list<const char *> l) { for (const char *s : l) o.onlyIfAsked.push_back(cfQ(s)); return o; }
static CfOption &cfExcluded(CfOption &o, std::initializer_list<const char *> l) { for (const char *s : l) o.notIfAsked.push_back(cfQ(s)); return o; }
static void cfBuildNodes() { // the constructor's "start" and "sleep" node tables
	cfNodes.clear(); std::vector<CfOption> st, sl;
	{ CfOption o = cfOpt("outfor", "start"); cfExcluded(o, {"why"}); st.push_back(o); }
	{ CfOption o = cfOpt("temple", "start"); cfRequire(o, {"trust"}); st.push_back(o); }
	{ CfOption o = cfOpt("trust", "start"); cfRequire(o, {"explain"}); st.push_back(o); }
	{ CfOption o = cfOpt("family", "start"); cfRequire(o, {"trust", "why"}); st.push_back(o); }
	{ CfOption o = cfOpt("grandpa", "start"); cfRequire(o, {"family", "defense"}); st.push_back(o); }
	{ CfOption o = cfOpt("tips", "start"); cfRequire(o, {"grandpa"}); st.push_back(o); }
	{ CfOption o = cfOpt("explain", "start"); st.push_back(o); }
	{ CfOption o = cfOpt("thankyou", "start"); cfRequire(o, {"explain"}); st.push_back(o); }
	{ CfOption o = cfOpt("why", "start"); cfRequire(o, {"explain", "trust"}); st.push_back(o); }
	{ CfOption o = cfOpt("depression", "start"); cfRequire(o, {"why"}); st.push_back(o); }
	{ CfOption o = cfOpt("defense", "start"); cfRequire(o, {"depression"}); st.push_back(o); }
	{ CfOption o = cfOpt("vacation", "start"); cfRequire(o, {"depression"}); st.push_back(o); }
	{ CfOption o = cfOpt("selfie", ""); cfRequire(o, {"defense", "grandpa"}); st.push_back(o); }
	{ CfOption o = cfOpt("sleep", "sleep"); cfRequire(o, {"why"}); cfExcluded(o, {"defense", "grandpa"}); o.canRepeat = true; st.push_back(o); }
	{ CfOption o = cfOpt("sleep_cancel", "start"); o.canRepeat = true; sl.push_back(o); }
	{ CfOption o = cfOpt("sleep_confirm", ""); sl.push_back(o); }
	cfNodes["start"] = st; cfNodes["sleep"] = sl;
}
static bool cfCanAsk(const CfOption &o) { // Option.CanAsk
	if (!o.canRepeat && cfAsked.count(o.q)) return false;
	for (int q : o.onlyIfAsked) if (!cfAsked.count(q)) return false;
	if (!o.notIfAsked.empty()) { bool all = true; for (int q : o.notIfAsked) if (!cfAsked.count(q)) { all = false; break; } if (all) return false; }
	return true;
}
static void cfPlayPortrait(CfQuestion &q, float dt) { // Portrait.Update
	if (!q.anim || q.anim->frames.empty()) return;
	q.timer += dt;
	while (q.timer >= q.anim->delay) { q.timer -= q.anim->delay; q.frame++; if (q.frame >= (int)q.anim->frames.size()) { if (q.anim->loop || !q.anim->go.empty()) q.frame = 0; else q.frame = (int)q.anim->frames.size() - 1; } }
}
// FancyText.Text.Draw(position, justify, scale, alpha) of one page, in the 1920x1080 space drawn at 1/6
static void cfDrawText(const LPage &pg, float x, float y, float jx, float jy, float scale, float alpha) {
	const float S = 1.f / 6.f;
	float totalH = 0.f; for (float ls : pg.lineScale) totalH += ls;
	float ox = x - jx * pg.width * scale, oy = y - jy * totalH * fontLine * scale;
	std::vector<float> lineY((size_t)pg.lines, 0.f);
	for (int i = 1; i < pg.lines; i++) lineY[(size_t)i] = lineY[(size_t)i - 1] + fontLine * pg.lineScale[(size_t)i - 1] * scale;
	for (const TChar &c : pg.chars) {
		if (c.kind != TChar::CHAR) continue;
		const Glyph *g = glyphFor(c.c); if (!g || !g->w || !g->h) continue;
		float cs = c.scale, vxs = scale * cs, vys = scale * cs;
		float gx = ox + c.x * scale + (float)g->xo * vxs, gy = oy + lineY[(size_t)(c.line < pg.lines ? c.line : pg.lines - 1)] + ((float)g->yo + c.yoff) * vys;
		uint32_t col = (c.color & 0xFFFFFF00u) | (uint32_t)(((c.color & 0xFF) / 255.0f) * alpha * 255);
		drawCalls++; drawGlyph(g, gx * S, gy * S, vxs * S, vys * S, c.rot, col);
	}
}
static void cfOptionRender(const CfOption &o, float px, float py, float ease) { // Option.Render(position, ease)
	const float S = 1.f / 6.f; CfQuestion &q = cfQs[(size_t)o.q];
	float num = easeCubeOut(fminf(ease, 1.f)), num2 = easeCubeInOut(fminf(o.highlight, 1.f));
	py += -32.f * (1.f - num); px += num2 * 32.f;
	float m = 0.5019608f + (1.f - 0.5019608f) * num2;       // Color.Lerp(Gray, White, highlight)
	float alpha = (0.6f + 0.4f * num2) * num;
	float w = 0.5f + num2 * 0.5f;                            // White * (0.5 + highlight * 0.5)
	plat_tint_mode(true);
	int box = findSub(("cs/" + q.boxName).c_str());
	if (box >= 0) drawSub(box, px * S, py * S, 0.f, 0.f, 1.f, 1.f, ((uint32_t)(m * 255) << 24) | ((uint32_t)(m * 255) << 16) | ((uint32_t)(m * 255) << 8) | (uint32_t)(num * 255));
	float num3 = 100.f; bool right = (assists().MirrorMode ? -q.side : q.side) > 0; // MirrorMode: facings = -facings
	if (q.hasPortrait && q.anim && !q.anim->frames.empty()) {
		int fr = q.anim->frames[(size_t)q.frame % q.anim->frames.size()];
		float cxp = right ? px + 1380.f - num3 * 0.5f : px + 20.f + num3 * 0.5f, cyp = py + 70.f;
		float k = (num3 / 240.f) * (right ? -1.f : 1.f), ky = num3 / 240.f; // the frames are packed at 240 / size / 6 per texel
		uint32_t tint = ((uint32_t)(w * 255) << 24) | ((uint32_t)(w * 255) << 16) | ((uint32_t)(w * 255) << 8) | (uint32_t)(w * num * 255);
		drawSub(fr, cxp * S, cyp * S, subs[fr].w * 0.5f, subs[fr].h * 0.5f, k, ky, tint);
	}
	plat_tint_mode(false);
	float num4 = (140.f - activeLineHeight() * 0.7f) / 2.f, tx, jx = 0.f;
	if (right) { jx = 1.f; tx = px + 1400.f - 20.f - num4 - num3; } else tx = px + 20.f + num4 + num3;
	cfDrawText(q.page, tx, py + 70.f, jx, 0.5f, 0.7f, alpha);
}
void cfHud() { // CS06_Campfire.Render (HUD layer)
	if (!cfHasOptions || pauseMenu.on) return;
	int n = 0;
	for (size_t i = 0; i < cfOptData.size(); i++) { cfOptionRender(cfOptData[i], 260.f, 120.f + 160.f * (float)n, cfEase); n++; }
}
void cfTick() { // CS06_Campfire.Update: the options' portraits animate, their highlight eases
	if (!cfHasOptions) return;
	for (size_t i = 0; i < cfOptData.size(); i++) {
		cfPlayPortrait(cfQs[(size_t)cfOptData[i].q], DT);
		cfOptData[i].highlight = approach(cfOptData[i].highlight, (cfIndex == (int)i) ? 1.f : 0.f, DT * 4.f);
	}
}

// ------------------------------------------------------------------ Level.Wipe: ScreenWipe / FadeWipe (overworld.cpp) drawn in the gameplay view instead of the UI view
std::list<LvlWipePtr> lvlWipes;
LvlWipePtr lvlWipeNew(bool wipeIn, std::function<void()> onComplete) { lvlWipes.push_back(std::make_shared<LevelFadeWipe>(wipeIn, onComplete)); return lvlWipes.back(); }
void lvlWipeTick() {
	std::vector<LvlWipePtr> run(lvlWipes.begin(), lvlWipes.end()); // OnComplete may add wipes or end the scene
	for (LvlWipePtr &w : run) w->update();
	lvlWipes.remove_if([](const LvlWipePtr &w) { return w->removed; });
}
void lvlWipeRender() { for (LvlWipePtr &w : lvlWipes) w->render(); }
Coro lvlWipeWait(LvlWipePtr w) { while (w->Percent < 1.f) co_await waitFrame(); } // ScreenWipe.Wait
static void lvlWipeClear() { lvlWipes.clear(); }

// ------------------------------------------------------------------ NPC06_Theo_Plateau + CS06_Campfire
static bool cfCamCancel = false; static float cfCamTargetX = 0.f;
static float cfCamX = 0.f, cfCamY = 0.f; // cameraStart
float cfTheoCampX = 0.f, cfTheoCampY = 0.f, cfPlayerCampX = 0.f, cfPlayerCampY = 0.f; int cfBonfireEnt = -1, cfPlateauEnt = -1;
static void spriteSetLastFrame(Sprite &s) { if (s.cur && !s.cur->frames.empty()) { s.frame = (int)s.cur->frames.size() - 1; s.shown = s.cur->frames[(size_t)s.frame]; s.timer = 0.f; } } // Sprite.SetAnimationFrame(total - 1)
Actor *cfTheo() { Actor *t = actorFind("theo06"); if (t && !t->lgC) { t->lgC = 0xFFFFFFFFu; t->lgY = -6.f; t->lgS = 16.f; t->lgE = 48.f; } return t; } // NPC06_Theo_Plateau: VertexLight((0, -6), White, 1, 16, 48)
void theoGravity(Actor &a) { // NPC06_Theo_Plateau.Update / NPC06_Theo_Ending.Update: fall until a Solid is below
	int l = (int)floorf(a.x) - 4, t = (int)floorf(a.y) + 1 - 8, r = (int)floorf(a.x) + 4, b = (int)floorf(a.y) + 1;
	if (!solidAny(l, t, r, b)) { a.spd += 400.f * DT; a.y += a.spd * DT; } else a.spd = 0.f;
}
static Coro cfCameraTo(float tx, float ty, float dur) { // CutsceneEntity.CameraTo(target, duration, Ease.CubeIn), cancelled by cfCamCancel
	csCamFree = true; float fx = camX, fy = camY;
	for (float p = 0.f; p < 1.f; p += DT / dur) { if (cfCamCancel) co_return; float e = easeCubeIn(p); camX = fx + (tx - fx) * e; camY = fy + (ty - fy) * e; co_await waitFrame(); }
	if (!cfCamCancel) { camX = tx; camY = ty; }
}
static Coro cfPlayerLight() { // PlayerLightApproach: player.Light.Alpha -> 1 at 2 / s (the light itself is not rendered)
	while (playerLight.alpha < 1.f) { playerLight.alpha = approach(playerLight.alpha, 1.f, DT * 2.f); co_await waitFrame(); }
}
static Coro cfQuestionAnswerWait() { co_await waitSeconds(0.8f); }
static Coro cfSelfieSequence() {
	csSideStart(csZoomTo(160.f, 105.f, 2.f, 0.5f));
	co_await waitSeconds(0.1f);
	if (Actor *t = cfTheo()) t->spr.play("idle");
	csSideStart([]() -> Coro { co_await waitSeconds(0.25f); if (Actor *t = cfTheo()) t->facing = -1; }()); // Alarm(0.25): Scale.X = -1
	player.csAuto(); // DummyAutoAnimate = true
	if (Actor *t = cfTheo()) co_await sub(csPlayerWalkToExact((int)(t->x + 5.f), false, 0.7f));
	co_await waitSeconds(0.2f);
	if (Actor *t = cfTheo()) { Audio::Play("event:/game/02_old_site/theoselfie_foley", t->x, t->y); t->spr.play("takeSelfie"); }
	co_await waitSeconds(1.f);
	co_await sub(selfiePicture("cs/selfieCampfire"));
	co_await waitSeconds(0.5f);
	co_await sub(csZoomBack(0.5f));
	co_await waitSeconds(0.2f);
	if (Actor *t = cfTheo()) t->facing = 1;
	co_await sub(csPlayerWalkToExact((int)cfPlayerCampX, false, 0.7f));
	if (Actor *t = cfTheo()) t->spr.play("wakeup");
	co_await waitSeconds(0.1f);
	player.csPlay("sleep"); player.facing = -1; // DummyAutoAnimate = false; Facing = Left; Sprite.Play("sleep")
	co_await waitSeconds(2.f);
	player.csPlay("halfWakeUp");
}
static Coro cfBeerSequence() { co_await waitSeconds(0.5f); }
std::vector<std::function<Coro()>> cfAnswerEvents() { std::vector<std::function<Coro()>> v; v.push_back(cfQuestionAnswerWait); v.push_back(cfSelfieSequence); v.push_back(cfBeerSequence); return v; }
static Coro cs06Campfire() {
	co_await waitSeconds(0.1f);
	csSideStart(cfPlayerLight());
	cfCamCancel = false; csSideStart(cfCameraTo(camX + 90.f, camY, 6.f));
	player.csPlay("carryTheoWalk"); // DummyAutoAnimate = false; Sprite.Play("carryTheoWalk")
	for (float p = 0.f; p < 3.5f; p += DT) {
		SpotlightWipe::FocusX = 40.f; SpotlightWipe::FocusY = 120.f; // SpotlightWipe.FocusPoint
		player.remX += 32.f * DT; int n = roundEven(player.remX); player.x += n; player.remX -= (float)n; // Player.NaiveMove(32 * dt, 0)
		co_await waitFrame();
	}
	player.csPlay("carryTheoCollapse");
	Audio::Play("event:/char/madeline/theo_collapse", (float)player.x, (float)player.y);
	co_await waitSeconds(0.3f);
	pEmitN(PS_FG, PT_Payphone_P_Snow, 2, (float)player.x + 16.f, (float)player.y + 1.f, 4.f, 0.f);
	pEmitN(PS_FG, PT_Payphone_P_SnowB, 12, (float)player.x + 16.f, (float)player.y + 1.f, 10.f, 0.f);
	co_await waitSeconds(0.7f);
	LvlWipePtr fade = lvlWipeNew(false); fade->Duration = 1.5f; fade->EndTimer = 2.5f; // FadeWipe(level, wipeIn: false) { Duration = 1.5, EndTimer = 2.5 }
	co_await sub(lvlWipeWait(fade));
	bonfireSetMode(1);
	co_await waitSeconds(2.45f);
	cfCamCancel = true;
	if (Actor *t = cfTheo()) { t->x = cfTheoCampX; t->y = cfTheoCampY; t->spr.play("sleep"); spriteSetLastFrame(t->spr); }
	player.x = (int)cfPlayerCampX; player.y = (int)cfPlayerCampY; player.facing = -1; player.csPlay("asleep");
	csSetFlag("starsbg"); sessFlags.erase("duskbg");
	fade->EndTimer = 0.f;
	lvlWipeNew(true); // new FadeWipe(level, wipeIn: true)
	co_await waitFrame();
	csResetZoom();
	camX = (float)ents[(size_t)cfBonfireEnt].x - 160.f; camY = (float)ents[(size_t)cfBonfireEnt].y - 140.f;
	co_await waitSeconds(3.f);
	Audio::SetMusic("event:/music/lvl6/madeline_and_theo");
	co_await waitSeconds(1.5f);
	csSideStart([]() -> Coro { // Wiggler(0.6, 3): Theo's sprite scale 1 + 0.1 * v
		for (float t = 0.f; t < 0.6f; t += DT) { float v = cosf(t / 0.6f * 3.f * 6.2831855f) * (1.f - t / 0.6f); if (Actor *a = cfTheo()) a->scale = 1.f + 0.1f * v; co_await waitFrame(); }
		if (Actor *a = cfTheo()) a->scale = 1.f;
	}());
	if (Actor *t = cfTheo()) pEmitN(PS_MID, PT_NPC01_Theo_P_YOLO, 4, t->x - 4.f, t->y - 14.f, 3.f, 3.f);
	co_await waitSeconds(0.5f);
	if (Actor *t = cfTheo()) t->spr.play("wakeup");
	co_await waitSeconds(1.f);
	player.csPlay("halfWakeUp");
	co_await waitSeconds(0.25f);
	co_await sub(csSay("CH6_THEO_INTRO"));
	std::string text = "start";
	while (!text.empty() && cfNodes.count(text)) {
		cfIndex = 0; cfOptData.clear(); cfCurrent.clear();
		for (const CfOption &o : cfNodes[text]) if (cfCanAsk(o)) { cfOptData.push_back(o); }
		if (cfOptData.empty()) break;
		cfHasOptions = true;
		Audio::Play("event:/ui/game/chatoptions_appear");
		while ((cfEase += DT * 4.f) < 1.f) co_await waitFrame();
		cfEase = 1.f;
		co_await waitSeconds(0.25f);
		while (!csMenuIn.confirm) {
			if (csMenuIn.up && cfIndex > 0) { Audio::Play("event:/ui/game/chatoptions_roll_up"); cfIndex--; }
			else if (csMenuIn.down && cfIndex < (int)cfOptData.size() - 1) { Audio::Play("event:/ui/game/chatoptions_roll_down"); cfIndex++; }
			co_await waitFrame();
		}
		Audio::Play("event:/ui/game/chatoptions_select");
		while ((cfEase -= DT * 4.f) > 0.f) co_await waitFrame();
		CfOption selected = cfOptData[(size_t)cfIndex];
		cfAsked.insert(selected.q); cfHasOptions = false; cfOptData.clear();
		co_await sub(csSay(cfQs[(size_t)selected.q].answer.c_str(), cfAnswerEvents()));
		text = selected.go;
		if (text.empty()) break;
	}
	LvlWipePtr fw = lvlWipeNew(false); fw->Duration = 3.f; // FadeWipe(level, wipeIn: false) { Duration = 3 }
	co_await sub(lvlWipeWait(fw));
}
 // starjump.cpp
void cs06CampfireEnd(bool skipped) { // CS06_Campfire.OnEnd
	cfHasOptions = false; cfOptData.clear(); cfCamCancel = true;
	if (!skipped) { // ZoomSnap((160, 120), 2) + a 3 s wipe-in with ZoomBack(3) on its updates
		csZoomSnap(160.f, 120.f, 2.f);
		LvlWipePtr w = lvlWipeNew(true); w->Duration = 3.f;
		std::shared_ptr<Coro> zoom = std::make_shared<Coro>(); zoom->start(csZoomBack(w->Duration)); // Coroutine zoom = new Coroutine(level.ZoomBack(fadeWipe.Duration)); fadeWipe.OnUpdate = zoom.Update
		w->OnUpdate = [zoom]() { zoom->update(); };
	}
	selfieRemove();
	csSetFlag("campfire_chat"); sessFlags.erase("starsbg"); sessFlags.erase("duskbg");
	sessDreaming = true; // level.Session.Dreaming = true
	starJumpBegin(cfTheo(), cfPlayerCampX, cfPlayerCampY, cfCamX, cfCamY);
	{ // level.Add(new FlyFeather(level.LevelOffset + (272, 2616), shielded: false, singleUse: false))
		Ent f; f.type = E_FEATHER; f.d.type = E_FEATHER; f.d.x = map.rooms[curRoom].left() + 272; f.d.y = map.rooms[curRoom].top() + 2616; f.d.flags = 0;
		f.x = f.d.x; f.y = f.d.y; f.w = f.h = 0; f.fx = (float)f.x; f.fy = (float)f.y; f.roomIdx = curRoom; f.entIdx = (int)ents.size();
		ents.push_back(f);
	}
	levelSetBloom(1.f); // SetBloom(1)
	bonfire.activated = false; bonfireSetMode(1); // bonfire.Activated = false; SetMode(Lit)
	if (Actor *t = cfTheo()) { t->spr.play("sleep"); spriteSetLastFrame(t->spr); t->facing = 1; t->x = cfTheoCampX; t->y = cfTheoCampY; }
	player.csPlay("asleep");
	player.x = (int)cfPlayerCampX; player.y = (int)cfPlayerCampY;
	csPlayerRelease();
	player.setState(StIntroWake); player.introTimer = 188; player.spdX = player.spdY = 0; player.facing = -1;
	cameraTargetAt(player.x, player.y, &camX, &camY);
	csCamRelease();
	if (skipped) { player.csAuto(); player.setState(StNormal); }
}
void cfRoomLoad() { // NPC06_Theo_Plateau ctor + Awake (the CS06_Campfire is added by Awake)
	cfHasOptions = false; cfOptData.clear(); cfAsked.clear(); lvlWipeClear(); cfCamCancel = false; sjEndReset();
	int n = firstEnt(E_CSNPC, 16); if (n < 0) return; // theo_06_plateau
	cfBuildQuestions(); cfBuildNodes();
	cfBonfireEnt = firstEnt(E_BONFIRE); cfPlateauEnt = firstEnt(E_PLATEAU);
	if (cfBonfireEnt < 0) return;
	Actor &t = actorAdd("theo", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, "theo06"); t.depth = 1000; t.spr.play("idle");
	t.onUpdate = [](Actor &a) { theoGravity(a); };
	const Room &r = map.rooms[curRoom]; const Ent &bf = ents[(size_t)cfBonfireEnt];
	// CS06_Campfire.OnBegin
	Audio::SetMusic(nullptr, false, false); // Audio.SetMusic(null, startPlaying: false, allowFadeOut: false)
	levelSnapColorGrade(nullptr); lvBloomBase = 0.f; // level.SnapColorGrade(null); level.Bloom.Base = 0
	cfTheoCampX = (float)bf.x - 16.f; cfTheoCampY = (float)bf.y;
	cfPlayerCampX = (float)bf.x + 20.f; cfPlayerCampY = (float)bf.y;
	if (csHasFlag("campfire_chat")) { // WasSkipped = true: the cutscene ends at once. game_update runs OnEnd after a respawn has set the player up (the camera, zoom and player are left alone until then)
		cfCamX = (float)r.left(); cfCamY = (float)bf.y - 144.f; // cameraStart = (Bounds.Left, bonfire.Y - 144)
		cfReapply = true; return;
	}
	camX = (float)r.left(); camY = (float)bf.y - 144.f; csCamFree = true; // Camera.Position = (Bounds.Left, bonfire.Y - 144)
	csZoomSnap(80.f, 120.f, 2.f);
	cfCamX = camX; cfCamY = camY; // cameraStart = level.Camera.Position
	t.x = camX - 48.f; // theo.X = Camera.X - 48
	playerLight.alpha = 0.f; // player.Light.Alpha = 0
	player.x = r.left() - 40; player.setState(StDummy);
	sessFlags.insert("duskbg"); // level.Session.SetFlag("duskbg")
	csStart("CS06_Campfire", cs06Campfire(), cs06CampfireEnd);
	csStartFrame = -1; csCo.update(); // added by the room load (Awake): the Coroutine already ran its first step (yield return 0.1) before the first frame of the movie (as the old campfireBegin did; ch6a TAS)
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCampfireHooks() {
	csAddRoomHook(sjRoomLoad);
	csAddRoomHook(bonfireRoomLoad);
	csHudHooks.push_back(cfHud);
	csTickHooks.push_back(lvlWipeTick); csHudHooks.push_back(lvlWipeRender); csTickHooks.push_back(cfTick);
	csAddRoomHook(cfRoomLoad);
}
