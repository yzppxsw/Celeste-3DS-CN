// cutscenes/npc.cpp - the NPC base (Celeste/NPC.cs) + TalkComponent wiring + SaveData flags / Session counters used by the NPC cutscenes.
// See CUTSCENES.md for the framework (cutscenes/runtime.cpp). Included after objects.cpp, before the cs_<x>.inc port files.
// TalkComponentUI (the hover bubble over the NPC) is talkui.cpp. Not modelled: MirrorReflection, VertexLight,
// the NPC footstep/phone sounds (Sprite.OnFrameChange sounds), Level.ZoomTo's view zoom (the tween's duration is kept, see csZoomWait).
#include "game_internal.h"

// ------------------------------------------------------------------ SaveData.Flags (profile.cpp `sflags`) and Session counters
static const char *SAVE_FLAGS[] = {"MetTheo", "TheoKnowsName"}; // bit i of prof.sflags; append new names at the end
static int saveFlagBit(const char *f) { for (int i = 0; i < (int)(sizeof SAVE_FLAGS / sizeof *SAVE_FLAGS); i++) if (!strcmp(SAVE_FLAGS[i], f)) return i; return -1; }
bool saveHasFlag(const char *f) { int b = saveFlagBit(f); return b >= 0 && ((prof.sflags >> b) & 1u); } // SaveData.Instance.HasFlag
void saveSetFlag(const char *f) { int b = saveFlagBit(f); if (b < 0) { game_log("save flag %s has no bit", f); return; } if (!((prof.sflags >> b) & 1u)) { prof.sflags |= 1u << b; saveDirtyMark(); } } // SetFlag
int sessGetCounter(const char *k) { auto it = sessCounters.find(k); return it == sessCounters.end() ? 0 : it->second; }
void sessSetCounter(const char *k, int v) { sessCounters[k] = v; }
void sessIncCounter(const char *k) { sessCounters[k] = sessGetCounter(k) + 1; }

// (Level.ZoomTo / ZoomAcross / ZoomBack / ResetZoom / ZoomSnap live in game.cpp next to the zoom state: the earlier ports use them too)

// ------------------------------------------------------------------ TalkComponent (Entity + Rectangle bounds relative to it, PlayerMustBeFacing)
 // fixed: an entity without an Actor (position fx, fy)
std::deque<Talker> talkers;
Talker &talkerAdd(const char *tag, int bx, int by, int bw, int bh, std::function<void()> onTalk) { // Add(Talker = new TalkComponent(new Rectangle(bx, by, bw, bh), drawAt, onTalk))
	talkers.emplace_back(); Talker &t = talkers.back(); t.tag = tag; t.bx = bx; t.by = by; t.bw = bw; t.bh = bh; t.onTalk = std::move(onTalk);
	t.st.entIdx = 1000000 + (int)talkers.size(); t.st.active = true; t.st.timer2 = 0; t.st.len = 0;
	return t;
}
void talkerRemove(const char *tag) { for (size_t i = 0; i < talkers.size(); i++) if (talkers[i].tag == tag) { if (talkOwner == talkers[i].st.entIdx) talkOwner = -1; talkUiDrop(talkers[i].st.entIdx); talkers.erase(talkers.begin() + i); return; } } // Remove(Talker)
bool talkersUpdate() { // TalkComponent.Update of every talker (the NPC entities); the first to fire starts its cutscene
	for (size_t i = 0; i < talkers.size(); i++) {
		Talker &t = talkers[i]; Actor *a = t.fixed ? nullptr : actorFind(t.tag.c_str());
		if (!a && !t.fixed) continue;
		if (t.enabledFn) t.st.active = t.enabledFn(); // TalkComponent.Enabled
		if (talkUpdate(t.st, t.fixed ? t.fx : a->x, t.fixed ? t.fy : a->y, t.bx, t.by, t.bw, t.bh, t.mustFace, t.dax, t.day, t.hover)) { auto f = t.onTalk; f(); return true; }
	}
	return false;
}
void talkersRoomHook() { if (!csRunning) talkers.clear(); } // before the NPCs of the new room add theirs

// ------------------------------------------------------------------ NPC.PlayerApproach & co (Actor `tag` = the NPC; the Sprite.Scale.X flip is Actor::facing)
Coro npcPlayerApproach(const char *tag, bool turnToFace, float spacing, int side) { // NPC.PlayerApproach(player, turnToFace, spacing, side)
	Actor *a = actorFind(tag); Player &p = player;
	if (!a) co_return;
	if (side == 0) side = sgn((float)p.x - a->x);
	if (side == 0) side = 1;
	p.setState(StDummy);
	if (!isnan(spacing)) co_await sub(csPlayerWalkToExact((int)(a->x + (float)side * spacing)));
	else if (fabsf(a->x - (float)p.x) < 12.f || sgn((float)p.x - a->x) != side) co_await sub(csPlayerWalkToExact((int)(a->x + (float)(side * 12))));
	p.facing = -side;
	if (turnToFace && a->spr.data) a->facing = side;
	co_await waitFrame();
}
Coro npcPlayerApproachRightSide(const char *tag, bool turnToFace, float spacing) { co_await sub(npcPlayerApproach(tag, turnToFace, spacing, 1)); }
Coro npcPlayerApproachLeftSide(const char *tag, bool turnToFace, float spacing) { co_await sub(npcPlayerApproach(tag, turnToFace, spacing, -1)); }
Coro npcPlayerApproach48px(const char *tag) { co_await sub(npcPlayerApproach(tag, true, 48.f)); } // NPC.PlayerApproach48px (as a textbox event)
Coro npcPlayerLeave(float to) { // NPC.PlayerLeave(player, to)
	if (!isnan(to)) co_await sub(csPlayerWalkToExact((int)to));
	player.setState(StNormal); player.dummyMoving = false;
	co_await waitFrame();
}

// ------------------------------------------------------------------ Selfie (Celeste/Selfie.cs): the photo that slides in over the level (Portraits selfie / selfieFilter, HUD layer, 1920x1080 coordinates)
// Art: tools/cs_images.d/cs_a.txt -> sub "cs/selfie", "cs/selfieFilter". The button hint is the textbox's continue arrow (tb/button).
struct SelfieEnt {
	bool on = false, waitKey = false, overOn = false; int sub = -1, overSub = -1, atWidth = 0; float x = 0, y = 0, rot = 0, timer = 0, w = 0, h = 0;
};
static SelfieEnt selfieEnt;
void selfieHud() { // Selfie.Render
	SelfieEnt &s = selfieEnt;
	if (!s.on || s.sub < 0) return;
	if (pauseMenu.on || freezeTimer > 0.f || player.dead) return; // Selfie.Render: FrozenOrPaused || RetryPlayerCorpse != null (SkippingCutscene: the skip removes the photo)
	drawSubRot(s.sub, s.x / 6.f, s.y / 6.f, subs[s.sub].w / 2.f, subs[s.sub].h / 2.f, 1.f, 1.f, s.rot);
	if (s.overOn && s.overSub >= 0 && s.atWidth > 0) { // overImage: the right `atWidth` columns of the filter, Origin.X = atWidth - width / 2, same position and rotation
		const Sub &o = subs[s.overSub]; float ow = o.w * 6.f;
		int sx = (int)floorf((ow - (float)s.atWidth) / 6.f), sw = o.w - sx;
		drawSubRectRot(s.overSub, sx, 0, sw, o.h, s.x / 6.f, s.y / 6.f, ((float)s.atWidth - ow / 2.f) / 6.f, o.h / 2.f, s.rot, 0);
	}
	if (s.waitKey) { int bt = findSub("tb/button"); if (bt >= 0) drawSub(bt, (s.x + s.w / 2.f + 40.f) / 6.f, (s.y + s.h / 2.f + (fmodf(s.timer, 1.f) < 0.25f ? 6.f : 0.f)) / 6.f, subs[bt].w / 2.f, subs[bt].h / 2.f); }
}
void selfieRemove() { selfieEnt = SelfieEnt(); }                       // Selfie.RemoveSelf
Coro selfieOpen(const char *sub) {                       // Selfie.OpenRoutine
	SelfieEnt &s = selfieEnt; s.on = true; s.sub = findSub(sub);
	Audio::Play("event:/game/02_old_site/theoselfie_photo_in");
	s.w = s.sub >= 0 ? subs[s.sub].w * 6.f : 0.f; s.h = s.sub >= 0 ? subs[s.sub].h * 6.f : 0.f;
	float percent = 0.f;
	while (percent < 1.f) {
		percent += DT;
		float e = easeCubeOut(percent);
		s.x = 992.f + (960.f - 992.f) * e; s.y = (1080.f + s.h / 2.f) + (540.f - (1080.f + s.h / 2.f)) * e;
		s.rot = 0.5f + (0.f - 0.5f) * easeBackOut(percent);
		co_await waitFrame();
	}
}
Coro selfieWaitForInput() {                                            // Selfie.WaitForInput
	selfieEnt.waitKey = true;
	while (!csMenuIn.cancel && !csMenuIn.confirm) { selfieEnt.timer += DT; co_await waitFrame(); }
	Audio::Play("event:/ui/main/button_lowkey");
	selfieEnt.waitKey = false;
}
static Coro selfieEnd() {                                                     // Selfie.EndRoutine
	SelfieEnt &s = selfieEnt;
	Audio::Play("event:/game/02_old_site/theoselfie_photo_out");
	float percent = 0.f;
	while (percent < 1.f) {
		percent += DT * 2.f;
		float e = easeBackIn(percent);
		s.x = 960.f + (928.f - 960.f) * e; s.y = 540.f + ((0.f - s.h / 2.f) - 540.f) * e;
		s.rot = 0.f + (-0.15f - 0.f) * e;
		co_await waitFrame();
	}
	co_await waitFrame();
	selfieRemove();                                                           // level.Remove(this)
}
Coro selfiePicture(const char *photo) {                  // Selfie.PictureRoutine(photo)
	csFlash();                                                                // level.Flash(Color.White)
	co_await waitSeconds(0.5f);
	co_await sub(selfieOpen(photo));
	co_await sub(selfieWaitForInput());
	co_await sub(selfieEnd());
}
Coro selfieFilter() {                                                  // Selfie.FilterRoutine
	co_await sub(selfieOpen());
	co_await waitSeconds(0.5f);
	SelfieEnt &s = selfieEnt;
	s.overSub = findSub("cs/selfieFilter"); s.overOn = false; s.atWidth = 0;
	float texW = s.overSub >= 0 ? subs[s.overSub].w * 6.f : 0.f;
	Audio::Play("event:/game/02_old_site/theoselfie_photo_filter");
	for (float t = 0.f; t < 0.4f;) {                                          // Tween.Create(Oneshot, SineInOut, 0.4, start: true), Wait()
		t += DT; float eased = easeSineInOut(fminf(t / 0.4f, 1.f));
		int num = (int)floorf(texW * eased + 0.5f);
		if (num != s.atWidth) { s.atWidth = num; s.overOn = true; }
		co_await waitFrame();
	}
	co_await sub(selfieWaitForInput());
	co_await sub(selfieEnd());
}

// ------------------------------------------------------------------ HUD pages (CS02_Journal.PoemPage, CS03_Memo.MemoPage): paper + FancyText drawn through a rotated page transform
// The decompile renders the page into a VirtualRenderTarget and draws that rotated; here the paper and every glyph are drawn straight to the screen through the
// same transform (like journal.cpp), so glyph edges are rasterised under rotation instead of resampled. PixelFont.Get(size) picks a per-size font in the game; the port has one font size.
PageText pageLayout(const std::string &text, float maxW) { // FancyText.Parse(text, maxW, linesPerPage -1, startFade 1, Color.Black * 0.6): the textbox's layoutLine without paging
	std::vector<LPage> pages; lfMaxW = maxW; lfLines = 100000; lfColor = 0x00000099u;
	layoutLine(pages, "", 't', "", text);
	lfMaxW = -1; lfLines = -1; lfColor = 0;
	PageText t; if (pages.empty()) return t;
	LPage &p = pages[0]; t.chars = p.chars; t.lineScale = p.lineScale; t.lines = p.lines; t.lineW.assign((size_t)p.lines, 0.f);
	for (const TChar &c : t.chars) if (c.kind == TChar::CHAR) { const Glyph *g = glyphFor(c.c); if (g) t.lineW[(size_t)c.line] = fmaxf(t.lineW[(size_t)c.line], c.x + (float)g->xadv * c.scale); } // Char.LineWidth
	return t;
}
 // page-local point -> HUD: pos + R(rot) * ((l - origin) * scale)
void pageMap(const PageXf &f, float lx, float ly, float &x, float &y) {
	float a = (lx - f.ox) * f.scale, b = (ly - f.oy) * f.scale, c = cosf(f.rot), s = sinf(f.rot);
	x = f.px + a * c - b * s; y = f.py + a * s + b * c;
}
// FancyText.Text.Draw(position, justify, scale, alpha) (perLine false: the block is justified, lines left aligned) / DrawJustifyPerLine (perLine true), in page space
static void pageDrawText(const PageText &t, const PageXf &f, float lx, float ly, float jx, float jy, float scale, bool perLine, float alpha) {
	const float S = 1.0f / 6.0f; float widest = t.widest(), total = 0.f;
	for (float ls : t.lineScale) total += ls;
	std::vector<float> lineY((size_t)t.lines, 0.f);
	for (int i = 1; i < t.lines; i++) lineY[(size_t)i] = lineY[(size_t)i - 1] + fontLine * t.lineScale[(size_t)i - 1] * scale;
	for (const TChar &c : t.chars) {
		if (c.kind != TChar::CHAR) continue;
		const Glyph *g = glyphFor(c.c); if (!g || !g->w || !g->h) continue;
		float val = scale * c.scale;
		float bx = perLine ? lx - jx * t.lineW[(size_t)c.line] * scale : lx - jx * widest * scale, by = ly - jy * total * fontLine * scale + lineY[(size_t)c.line];
		float gx, gy; pageMap(f, bx + c.x * scale + (float)g->xo * val, by + ((float)g->yo + c.yoff) * val, gx, gy);
		uint32_t col = (c.color & 0xFFFFFF00u) | (uint32_t)(((c.color & 0xFF) / 255.0f) * alpha * 255);
		drawCalls++; drawGlyph(g, gx * S, gy * S, val * f.scale * S, val * f.scale * S, f.rot, col);
	}
}
HudPage hudPage;
void hudPageRender() { // PoemPage.Render / MemoPage.Render (the target drawn at Position, origin = its center / top-center, Color.White * alpha)
	HudPage &p = hudPage;
	if (!p.on || p.paper < 0) return;
	const float S = 1.0f / 6.0f; PageXf f; f.px = p.x; f.py = p.y; f.rot = p.rot; f.ox = p.w / 2.f; f.oy = p.memo ? 0.f : p.h / 2.f;
	float tx, ty; pageMap(f, 0.f, 0.f, tx, ty);                      // the page's top-left corner
	plat_alpha = p.alpha;
	drawSubRot(p.paper, tx * S, ty * S, 0.f, 0.f, 1.f, 1.f, p.rot);
	if (p.title >= 0) drawSubRot(p.title, tx * S, ty * S, 0.f, 0.f, 1.f, 1.f, p.rot);
	plat_alpha = 1.f;
	if (p.memo) pageDrawText(p.text, f, p.w / 2.f, 210.f, 0.5f, 0.f, 0.75f * p.textDown, false, p.alpha);
	else pageDrawText(p.text, f, p.w / 2.f, p.h / 2.f, 0.5f, 0.5f, 0.7f, true, p.alpha);
	if (!p.easingOut) { int bt = findSub("tb/button"); if (bt >= 0) { // GFX.Gui["textboxbutton"].DrawCentered(Position + (width / 2 + 40, ...)): memo: height + bob, poem: height / 2 + bob
		float bob = fmodf(p.timer, 1.f) < 0.25f ? 6.f : 0.f, bx = p.x + p.w / 2.f + 40.f, by = p.y + (p.memo ? p.h : p.h / 2.f) + bob;
		drawSub(bt, bx * S, by * S, subs[bt].w / 2.f, subs[bt].h / 2.f); } }
}
void hudPageRemove() { hudPage = HudPage(); }

// ------------------------------------------------------------------ InteractTrigger (Celeste/InteractTrigger.cs): a TalkComponent over a rectangle; the first unflagged event runs when the player talks
// Events: CsInteractReg("name", fn, setsFlag): fn(trigger Ent) starts the cutscene; setsFlag = the `flag` bool of OnTalk (false for the CS02/CS03 reading scenes, which are re-readable).
// Session flag "it_<event>" marks a used event. Not modelled: TalkComponentUI (the hover bubble, drawAt = node 0 or (width / 2, 0)).
std::map<std::string, CsInteractDef> csInteractEvents;
std::deque<InteractTrig> interacts;
static void interactOnTalk(size_t i) {
	InteractTrig &it = interacts[i];
	if (it.used) return;
	bool flag = true; auto d = csInteractEvents.find(it.event);
	if (d != csInteractEvents.end()) { flag = d->second.setsFlag; d->second.fn(ents[(size_t)it.entIdx]); }
	if (flag) { csSetFlag(("it_" + it.event).c_str()); it.used = true; it.timeout = 0.25f; } // eventIndex++ past the single event
}
void interactRoomHook() { // InteractTrigger ctor + Added
	if (!csRunning) interacts.clear();
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if (e.type != E_INTERACTTRIG || e.removed) continue;
		std::string ev = entString(e.d);
		if (csHasFlag(("it_" + ev).c_str())) continue; // eventIndex >= Events.Count: RemoveSelf
		{ auto d = csInteractEvents.find(ev); if (d != csInteractEvents.end() && d->second.added) d->second.added(ents[i]); } // InteractTrigger.Added's per-event entities (TheoPhone)
		interacts.emplace_back(); InteractTrig &it = interacts.back(); it.entIdx = (int)i; it.event = ev; it.tag = "interact" + std::to_string(i);
		size_t idx = interacts.size() - 1;
		Talker &t = talkerAdd(it.tag.c_str(), 0, 0, e.w, e.h, [idx] { interactOnTalk(idx); });
		t.mustFace = false; t.fixed = true; t.fx = (float)e.x; t.fy = (float)e.y;
		if (e.d.nx != e.d.x || e.d.ny != e.d.y) { t.dax = (float)(e.d.nx - e.d.x); t.day = (float)(e.d.ny - e.d.y); } else { t.dax = (float)(e.w / 2); t.day = 0.f; } // InteractTrigger: drawAt = (Width / 2, 0), or nodes[0] - Position
	}
}
bool interactTick() { // InteractTrigger.Update: the used trigger removes itself after 0.25 s
	for (size_t i = 0; i < interacts.size(); i++) {
		InteractTrig &it = interacts[i];
		if (it.used && it.timeout > 0.f) { it.timeout -= DT; if (it.timeout <= 0.f) talkerRemove(it.tag.c_str()); }
	}
	return false;
}

// ------------------------------------------------------------------ shared helpers (moved here from endings.cpp: the cs_<x>.inc ports are compiled before endings.cpp)
int firstEnt(int type, int flags) {
	for (Ent &e : ents) if (e.type == type && !e.removed && (flags < 0 || e.d.flags == flags)) return (int)(&e - ents.data());
	return -1;
}
void endingDone() { // CutsceneEntity(endingChapterAfter).OnEnd path tail: EndCutscene -> CompleteArea
	levelFrozen = true;
	levelComplete();
}
float csPcx() { return (float)(player.left() + player.right()) * 0.5f; }  // Player.Center
float csPcy() { return (float)(player.top() + player.bottom()) * 0.5f; }

// BadelineDummy (Celeste/BadelineDummy.cs): an Actor "badeline" (PlayerSprite Badeline) with the FloatTo motion and the SineWave bob
BdFloat bdf;
Actor *bdActor() { return actorFind("badeline"); }
static Coro bdWaveRoutine() { // Wave = SineWave(0.25): Sprite.Position = floatNormal * Value * Floatness
	for (;;) {
		bdf.wave = fmodf(bdf.wave + 6.2831855f * 0.25f * DT, 25.132742f);
		if (Actor *a = bdActor()) { float f = sinf(bdf.wave); a->spr.px = bdf.nx * f * bdf.floatness; a->spr.py = bdf.ny * f * bdf.floatness; }
		co_await waitFrame();
	}
}
void bdVanishFx(float x, float y) { // BadelineDummy.Appear / Vanish: Particles.Emit(BadelineOldsite.P_Vanish, 12, Center, One * 6) (Center = Position + (0, -4))
	pEmitN(PS_MID, PT_BadelineOldsite_P_Vanish, 12, x, y - 4.f, 6.f, 6.f);
	displacementAddBurst(x, y - 4.f, 0.5f, 24.f, 96.f, 0.4f); // Level.Displacement.AddBurst(Center, 0.5, 24, 96, 0.4)
}
void playerSplitParticles() { pEmitN(PS_MID, PT_Player_P_Split, 16, csPcx(), csPcy(), 6.f, 6.f); } // Player.CreateSplitParticles
void bdCreate(float x, float y) { // new BadelineDummy(position): Sprite.Play("fallSlow"), Scale.X = -1
	bdf = BdFloat();
	Actor &a = actorAdd("badeline", x, y, "badeline");
	a.spr.play("fallSlow"); a.facing = -1; a.depth = -1;
	a.hair = std::make_shared<BHair>(); a.hair->facing = -1; // Hair.Color = BadelineOldsite.HairColor, Border black, Facing Left; the Nodes start at (0, 0)
	csSideStart(bdWaveRoutine());
}
Coro bdFloatTo(float tx, float ty, int turnAtEndTo, bool faceDirection) { // BadelineDummy.FloatTo
	Actor *a = bdActor(); if (!a) co_return;
	a->spr.play("fallSlow");
	if (faceDirection && sgn(tx - a->x) != 0) a->facing = (int)sgn(tx - a->x);
	float vx = tx - a->x, vy = ty - a->y, vl = sqrtf(vx * vx + vy * vy);
	if (vl > 0) { vx /= vl; vy /= vl; }
	float perpx = -vy, perpy = vx;
	float speed = 0.0f;
	while (a->x != tx || a->y != ty) {
		speed = approach(speed, bdf.speed, bdf.accel * DT);
		csApproachV(&a->x, &a->y, tx, ty, speed * DT);
		bdf.floatness = approach(bdf.floatness, 4.0f, 8.0f * DT);
		csApproachV(&bdf.nx, &bdf.ny, perpx, perpy, DT * 12.0f);
		co_await waitFrame();
	}
	while (bdf.floatness != 2.0f) { bdf.floatness = approach(bdf.floatness, 2.0f, 8.0f * DT); co_await waitFrame(); }
	if (turnAtEndTo != 0) a->facing = turnAtEndTo;
}
Coro bdFloatToRoutine(float tx, float ty, int turn) { co_await sub(bdFloatTo(tx, ty, turn, false)); }
Coro csCamToDelayed(float tx, float ty, float dur, float delay) { // CutsceneEntity.CameraTo(target, duration, ease, delay)
	if (delay > 0) co_await waitSeconds(delay);
	co_await sub(csCamTo(tx, ty, dur));
}
static Coro csWaitRaw(float t) { for (float s = 0.f; s < t; s += RAW_DT) co_await waitFrame(); } // WaitFor(time) with RawDeltaTime

Coro bdWalkTo(float x, float speed) { // BadelineDummy.WalkTo
	Actor *a = bdActor(); if (!a) co_return;
	bdf.floatness = 0.f; a->spr.play("walk");
	if (sgn(x - a->x) != 0) a->facing = (int)sgn(x - a->x);
	while (a->x != x) { a->x = approach(a->x, x, DT * speed); co_await waitFrame(); if (!(a = bdActor())) co_return; }
	a->spr.play("idle");
}
static void breakFirstDashBlock(); // game.cpp breakDashBlock on the room's first DashBlock (Scene.Entities.FindFirst<DashBlock>().Break)
Coro bdSmashBlock(float tx, float ty) { // BadelineDummy.SmashBlock(target): dash up into the block, break it, come back
	Actor *a = bdActor(); if (!a) co_return;
	a->spr.play("dreamDashLoop");
	float fx = a->x, fy = a->y;
	for (float p = 0.f; p < 1.f; p += DT * 6.f) { a->x = fx + (tx - fx) * easeCubeOut(p); a->y = fy + (ty - fy) * easeCubeOut(p); co_await waitFrame(); if (!(a = bdActor())) co_return; }
	breakFirstDashBlock();
	a->spr.play("idle");
	for (float p = 0.f; p < 1.f; p += DT * 4.f) { a->x = tx + (fx - tx) * easeCubeOut(p); a->y = ty + (fy - ty) * easeCubeOut(p); co_await waitFrame(); if (!(a = bdActor())) co_return; }
	a->spr.play("fallSlow");
}
static void breakFirstDashBlock() { for (Ent &e : ents) if (e.type == E_DASHBLOCK && !e.removed) { breakDashBlock(e); return; } }

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerNpcHooks() {
	csAddPreHook(talkersUpdate);
	csAddRoomHook(talkersRoomHook);
	csHudHooks.push_back(selfieHud);
	csHudHooks.push_back(hudPageRender);
	csAddRoomHook(interactRoomHook);
	csAddStarter(interactTick);
}
