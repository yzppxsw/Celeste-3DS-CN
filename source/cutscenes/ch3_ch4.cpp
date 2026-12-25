// cutscenes/ch3_ch4.cpp - cutscenes: Celestial Resort, Golden Ridge (CS03_*, CS04_*, NPC03_Theo_Vents, NPC04_*).
// See CUTSCENES.md for the framework (cutscenes/runtime.cpp). Included after objects.cpp.
#include "game_internal.h"

// ------------------------------------------------------------------ CS03_Diary / CS03_Guestbook (Celestial Resort: InteractTriggers "ch3_diary", "ch3_guestbook")
Coro cs03Diary() { player.setState(StDummy); co_await sub(csSay("CH3_DIARY")); co_await waitSeconds(0.1f); }
void cs03DiaryEnd(bool) { csPlayerRelease(); player.setState(StNormal); } // OnEnd: Locked = false; State = 0
Coro cs03Guestbook() { player.setState(StDummy); co_await sub(csSay("ch3_guestbook")); co_await waitSeconds(0.1f); }
void cs03GuestbookEnd(bool) { csPlayerRelease(); player.setState(StNormal); }

// ------------------------------------------------------------------ CS03_Memo (the resort memo, InteractTrigger "ch3_memo") + MemoPage
// Art: Memo atlas "memo" / "title_english" at 1.5x the HUD layout (tools/cs_images.d/cs_a.txt -> subs "cs/memo", "cs/memo_title").
static Coro memoEaseIn() { // MemoPage.EaseIn: from (center, bottom + 100) to (center, middle - 150)
	HudPage &p = hudPage; Audio::Play("event:/game/03_resort/memo_in");
	float fy = 1080.f + 100.f, ty = 540.f - 150.f;
	for (float t = 0.f; t < 1.f; t += DT) {
		float e = easeCubeOut(t); p.x = 960.f; p.y = fy + (ty - fy) * e; p.alpha = e; p.rot = -0.1f + (0.05f - -0.1f) * e; p.timer += DT;
		co_await waitFrame();
	}
}
static Coro memoWait() { // MemoPage.Wait: Down/Confirm scroll the page up by 400 per step (3 stops), Cancel (or Confirm on the last) closes
	HudPage &p = hudPage; float start = p.y; int index = 0;
	while (!csMenuIn.cancel) {
		float num = start - (float)(index * 400);
		p.y += (num - p.y) * (1.f - (float)pow(0.009999999776482582, (double)DT));
		if (csMenuIn.up && index > 0) index--;
		else if (index < 2) { if (csMenuIn.down || csMenuIn.confirm) index++; }
		else if (csMenuIn.confirm) break;
		p.timer += DT;
		co_await waitFrame();
	}
	Audio::Play("event:/ui/main/button_lowkey");
}
static Coro memoEaseOut() { // MemoPage.EaseOut: up off the top, fading
	HudPage &p = hudPage; Audio::Play("event:/game/03_resort/memo_out"); p.easingOut = true;
	float fy = p.y, ty = -p.h, rf = p.rot, rt = p.rot + 0.1f;
	for (float t = 0.f; t < 1.f; t += DT * 1.5f) {
		float e = easeCubeIn(t); p.y = fy + (ty - fy) * e; p.alpha = 1.f - e; p.rot = rf + (rt - rf) * e; p.timer += DT;
		co_await waitFrame();
	}
	hudPageRemove();
}
Coro cs03Memo() { // CS03_Memo.Routine
	player.setState(StDummy);
	if (!csHasFlag("memo_read")) { co_await sub(csSay("ch3_memo_opening")); co_await waitSeconds(0.1f); }
	hudPage = HudPage(); HudPage &p = hudPage; p.on = true; p.memo = true; p.paper = findSub("cs/memo"); p.title = findSub("cs/memo_title"); // MemoPage ctor
	if (p.paper >= 0) { p.w = subs[p.paper].w * 6.f; p.h = subs[p.paper].h * 6.f; }                                                         // target = paper * 1.5
	float num = p.w - 120.f;
	p.text = pageLayout(dialogClean("CH3_MEMO"), (float)(int)(num / 0.75f));
	float num2 = p.text.widest() * 0.75f; if (num2 > num) p.textDown = num / num2;
	co_await sub(memoEaseIn());
	co_await sub(memoWait());
	co_await sub(memoEaseOut());
}
void cs03MemoEnd(bool) { csPlayerRelease(); player.setState(StNormal); csSetFlag("memo_read"); hudPageRemove(); }

// ------------------------------------------------------------------ OshiroSprite (Celeste/OshiroSprite.cs) on an Actor + NPC.MoveTo / MoveToAndRemove
// Actor: spr = "oshiro", facing = Sprite.Scale.X sign, scale / scaleY = |Scale.X| / Scale.Y (the wiggler), alpha = Sprite.Color alpha, visible = Sprite.Visible.
std::map<std::string, std::shared_ptr<OshiroSt>> oshiroSts;
static OshiroSt *oshiroOf(const char *tag) { auto it = oshiroSts.find(tag); return it == oshiroSts.end() ? nullptr : it->second.get(); }
static void oshiroPop(Actor &a, OshiroSt &st, const char *name, bool flip) { // OshiroSprite.Pop
	if (a.spr.currentId == name) return;
	a.spr.play(name);
	if (flip) {
		a.facing = -a.facing;
		Audio::Play(a.facing < 0 ? "event:/char/oshiro/chat_turn_left" : "event:/char/oshiro/chat_turn_right", a.x, a.y);
	}
	st.w.start();
}
static Actor &oshiroAdd(const char *tag, float x, float y, int facing, bool allowInvisible = true) { // new OshiroSprite(facing)
	Actor &a = actorAdd("oshiro", x, y, tag); a.facing = facing;
	std::shared_ptr<OshiroSt> st = std::make_shared<OshiroSt>(); st->allowInvisible = allowInvisible; oshiroSts[tag] = st;
	Actor *ap = &a;
	st->w.init(0.3f, 2.f);
	st->w.onChange = [ap](float f) { ap->scale = 1.f + f * 0.2f; ap->scaleY = 1.f - f * 0.2f; }; // Scale.X = sign * (1 + f * 0.2); Scale.Y = 1 - f * 0.2
	a.onUpdate = [ap, st](Actor &) {
		if (st->w.Active) st->w.update();
		if (st->allowChanges && tb.active) { // a textbox shows the oshiro portrait with a "side" animation: turn to the side; otherwise back
			bool side = !strcasecmp(tb.cur.sprite.c_str(), "oshiro") && !strncasecmp(tb.cur.anim.c_str(), "side", 4); // Textbox.PortraitName / PortraitAnimation: the portrait shown now
			if (side) { if (ap->spr.currentId == "idle") oshiroPop(*ap, *st, "side", true); }
			else if (ap->spr.currentId == "side") oshiroPop(*ap, *st, "idle", true);
		}
		if (st->allowInvisible && ap->visible) { // Visible = RenderPosition inside the room bounds (+8 / +16)
			const Room &r = map.rooms[curRoom];
			ap->visible = ap->x > (float)(r.left() - 8) && ap->y > (float)(r.top() - 8) && ap->x < (float)(r.right() + 8) && ap->y < (float)(r.bottom() + 16);
		}
	};
	return a;
}
Coro npcMoveTo(const char *tag, float tx, float ty, bool fadeIn, int turnAtEnd, bool removeAtEnd, bool moveY, float maxspeed, const char *moveAnim, const char *idleAnim) { // NPC.MoveTo(target, fadeIn, turnAtEndTo, removeAtEnd)
	Actor *a = actorFind(tag); if (!a) co_return;
	if (sgn(tx - a->x) != 0) a->facing = (int)sgn(tx - a->x);
	float alpha = fadeIn ? 0.f : 1.f, speed = 0.f;
	if (a->spr.has(moveAnim)) a->spr.play(moveAnim);
	while ((moveY && (a->x != tx || a->y != ty)) || (!moveY && a->x != tx)) {
		speed = approach(speed, maxspeed, 160.f * DT);
		if (moveY) csApproachV(&a->x, &a->y, tx, ty, speed * DT); else a->x = approach(a->x, tx, speed * DT);
		a->alpha = alpha;
		alpha = approach(alpha, 1.f, DT);
		co_await waitFrame();
		if (!(a = actorFind(tag))) co_return;
	}
	if (a->spr.has(idleAnim)) a->spr.play(idleAnim);
	while (alpha < 1.f) { a->alpha = alpha; alpha = approach(alpha, 1.f, DT); co_await waitFrame(); if (!(a = actorFind(tag))) co_return; }
	if (turnAtEnd != 0) a->facing = turnAtEnd;
	if (removeAtEnd) a->dead = true; // Scene.Remove(this)
	co_await waitFrame();
}
static void npcMoveToAndRemove(const char *tag, float tx, float ty) { csSideStart(npcMoveTo(tag, tx, ty, false, 0, true)); } // NPC.MoveToAndRemove

// ------------------------------------------------------------------ MrOshiroDoor (Celeste/MrOshiroDoor.cs): Sprites.xml "ghost_door" (idle / open), a Solid until Open()
std::deque<OshiroDoorData> oshiroDoors;
void oshiroDoorLoad(Ent &e) { // Added: Visible = Collidable = !Session.GetFlag("oshiro_resort_talked_1") (the room load drops the entity when the flag is set)
	e.w = e.h = 32;
	oshiroDoors.emplace_back(); OshiroDoorData &d = oshiroDoors.back(); e.aux = (int)oshiroDoors.size() - 1;
	d.sp.create("ghost_door"); d.sp.play("idle"); d.w.init(0.6f, 3.f);
	d.w.onChange = [&d](float f) { d.sp.scx = d.sp.scy = 1.f - f * 0.2f; };
}
void oshiroDoorUpdate(int i) { Ent &e = ents[(size_t)i]; if (e.aux < 0 || e.aux >= (int)oshiroDoors.size()) return; OshiroDoorData &d = oshiroDoors[(size_t)e.aux]; d.sp.update(); if (d.w.Active) d.w.update(); }
void oshiroDoorDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || !e.visible || e.removed || e.aux < 0 || e.aux >= (int)oshiroDoors.size()) return;
	oshiroDoors[(size_t)e.aux].sp.render((float)e.x + 16.f, (float)e.y + 16.f, cx, cy); // sprite.Position = (Width, Height) / 2
}
static void oshiroDoorOpen() { // Open(): the collidable doors play "open" and stop blocking
	for (Ent &e : ents) if (e.type == E_OSHIRODOOR && e.collidable && !e.removed && e.aux >= 0 && e.aux < (int)oshiroDoors.size()) {
		Audio::Play("event:/game/03_resort/forcefield_vanish", (float)e.x + 16.f, (float)e.y + 16.f);
		oshiroDoors[(size_t)e.aux].sp.play("open"); e.collidable = false;
	}
}
static void oshiroDoorInstantOpen() { for (Ent &e : ents) if (e.type == E_OSHIRODOOR) { e.collidable = false; e.visible = false; } } // InstantOpen(): Collidable = Visible = false

// ------------------------------------------------------------------ NPC03_Oshiro_Lobby + CS03_OshiroLobby (the front desk)
// Not modelled: (the Oshiro light / bloom point / SetSpotlight are done; lightAlpha keeps its timeline), the hover bubble of the talker.
static float lobbyStartLight = 0.f; static bool lobbyTween2Done = true;
static Coro lobbyTween2(float endLight) { for (float t = 0.f; t < 0.5f;) { t += DT; float pc = fminf(t / 0.5f, 1.f); lightAlpha = endLight + (lobbyStartLight - endLight) * pc; co_await waitFrame(); } lobbyTween2Done = true; }
static Coro lobbyZoomOut() { co_await waitSeconds(0.2f); co_await sub(csZoomBack(0.5f)); co_await waitSeconds(0.2f); } // ZoomOut
std::vector<std::function<Coro()>> lobbyEvents() { std::vector<std::function<Coro()>> v; v.push_back(lobbyZoomOut); return v; }
static Coro cs03OshiroLobby() {
	Player &p = player; Actor *o = actorFind("oshiroLobby");
	lobbyStartLight = lightAlpha; float endLight = 1.f, from = o ? o->y : 0.f;
	p.setState(StDummy);
	co_await waitSeconds(0.5f);
	co_await sub(csPlayerWalkTo((o ? o->x : (float)p.x) - 16.f));
	p.facing = 1;
	Audio::Play("event:/game/03_resort/sequence_oshiro_intro", o ? o->x : 0.f, o ? o->y : 0.f);
	co_await waitSeconds(1.4f);
	levelShake();
	lightAlpha += 0.5f;
	while (lightAlpha > lobbyStartLight) { lightAlpha -= DT * 4.f; co_await waitFrame(); }
	if ((o = actorFind("oshiroLobby"))) o->y -= 16.f;
	if (o) { o->lgC = 0xFFFFFFFFu; o->lgS = 32.f; o->lgE = 64.f; o->bmR = 16.f; o->lgSpot = true; lgInSpotlight = true; } // + Level.Lighting.SetSpotlight(light) // oshiro.Add(VertexLight((0, -8), White, 1, 32, 64)), Add(BloomPoint((0, -8), 1, 16))
	for (float t = 0.f; t < 0.5f;) { t += DT; float pc = fminf(t / 0.5f, 1.f); lightAlpha = lobbyStartLight + (endLight - lobbyStartLight) * easeCubeOut(pc);
		if ((o = actorFind("oshiroLobby"))) { o->lgA = o->bmA = pc; o->lgY = -8.f - 48.f * (1.f - pc); } // light.Alpha = bloom.Alpha = Percent; light.Position = Lerp(target - (0, 48), target, Percent)
		co_await waitFrame(); } // tween (CubeOut, 0.5 s)
	if ((o = actorFind("oshiroLobby"))) { o->lgA = o->bmA = 1.f; o->lgY = -8.f; }
	co_await waitSeconds(0.2f);
	co_await sub(csZoomTo(170.f, 126.f, 2.f, 0.5f)); // Level.ZoomTo
	co_await waitSeconds(0.6f);
	levelShake();
	if ((o = actorFind("oshiroLobby"))) { o->visible = true; o->spr.play("appear"); }
	co_await sub(csPlayerWalkToExact((int)((float)p.x - 12.f), true));
	p.csPlay("shaking");
	co_await waitSeconds(0.6f);
	for (float t = 0.f; t < 0.4f; t += DT) { // createSparks: every 0.025 s P_AppearSpark at Oshiro + (0, -12) + (+-Range(4, 12), +-Range(4, 12)), direction = (spark - Oshiro).Angle()
		if ((o = actorFind("oshiroLobby")) && sceneOnInterval(0.025f)) { float sx = o->x + (prRange(4.f, 12.f)) * (prFloat() < 0.5f ? 1.f : -1.f), sy = o->y - 12.f + prRange(4.f, 12.f) * (prFloat() < 0.5f ? 1.f : -1.f); pEmitDir(PS_MID, PT_NPC03_Oshiro_Lobby_P_AppearSpark, sx, sy, atan2f(sy - o->y, sx - o->x)); }
		co_await waitFrame(); }
	co_await waitSeconds(0.2f);
	levelShake();
	co_await waitSeconds(1.4f);
	lgInSpotlight = false; // Level.Lighting.UnsetSpotlight()
	lobbyTween2Done = false; csSideStart(lobbyTween2(endLight)); // tween2 (CubeIn, 0.5 s, OnUpdate uses Percent): beside the Oshiro rise below
	if ((o = actorFind("oshiroLobby"))) { while (o->y != from) { o->y = approach(o->y, from, DT * 40.f); co_await waitFrame(); if (!(o = actorFind("oshiroLobby"))) break; } }
	while (!lobbyTween2Done) co_await waitFrame(); // yield return tween2.Wait()
	Audio::SetMusic("event:/music/lvl3/oshiro_theme");
	p.csAuto();
	co_await sub(csSay("CH3_OSHIRO_FRONT_DESK", lobbyEvents()));
	oshiroDoorOpen();
	npcMoveToAndRemove("oshiroLobby", (float)map.rooms[curRoom].right() + 64.f, actorFind("oshiroLobby") ? actorFind("oshiroLobby")->y : 0.f);
	co_await waitSeconds(1.5f);
}
static void cs03OshiroLobbyEnd(bool skipped) { // CS03_OshiroLobby.OnEnd
	lgInSpotlight = false; // Level.Lighting.UnsetSpotlight()
	csPlayerRelease(); player.setState(StNormal); player.csAuto();
	if (skipped) oshiroDoorInstantOpen();
	lightAlpha = lobbyStartLight;
	csSetFlag("oshiro_resort_talked_1");
	sessAudio.Music.SetEvent("event:/music/lvl3/explore"); sessAudio.Music.SetProgress(1); sessAudio.Apply();
	if (skipped) if (Actor *o = actorFind("oshiroLobby")) o->dead = true; // level.Remove(oshiro)
}
void lobbyRoom() { // NPC03_Oshiro_Lobby ctor + Added (OshiroLobbyBell: a deskbell hotspot enabled once the NPC is gone)
	int n = -1; for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_TALKNPC) { n = (int)i; break; } // (the room load already dropped it when the flag is set)
	if (n < 0) return;
	float x = (float)ents[(size_t)n].x, y = (float)ents[(size_t)n].y;
	if (csHasFlag("oshiro_resort_talked_1")) { sessAudio.Music.SetEvent("event:/music/lvl3/explore"); sessAudio.Music.SetProgress(1); sessAudio.Apply(); }
	else {
		Actor &o = oshiroAdd("oshiroLobby", x, y, -1); o.visible = false; o.depth = 9001; o.spr.play("idle");
		sessAudio.Music.Event.clear(); sessAudio.Apply();  // Session.Audio.Music.Event = null
		Talker &t = talkerAdd("oshiroLobby", -30, -16, 42, 32, [] { for (Talker &q : talkers) if (q.tag == "oshiroLobby") q.st.active = false; csStart("CS03_OshiroLobby", cs03OshiroLobby(), cs03OshiroLobbyEnd); });
		t.mustFace = false; t.dax = -12.f; t.day = -24.f; t.hover = 1; // HoverDisplay: hover/resort, hotspot_note, DrawAt (-12, -24)
	}
	Talker &bt = talkerAdd("oshiroLobbyBell", -8, -8, 16, 16, [x, y] { Audio::Play("event:/game/03_resort/deskbell_again", x - 14.f, y); });
	bt.fixed = true; bt.fx = x - 14.f; bt.fy = y;
	bt.enabledFn = [] { return actorFind("oshiroLobby") == nullptr; }; // OshiroLobbyBell.Update: enabled once no NPC03_Oshiro_Lobby remains
}

// ------------------------------------------------------------------ NPC03_Oshiro_Hallway1 / Hallway2 + CS03_OshiroHallway1 / 2 (the corridor scares)
static Coro cs03OshiroHallwayA() {
	sessAudio.Music.Layer(1, 0.f); sessAudio.Music.Layer(2, 1.f); sessAudio.Apply();
	player.setState(StDummy);
	co_await sub(csSay("CH3_OSHIRO_HALLWAY_A"));
	npcMoveToAndRemove("oshiroHall1", (float)map.rooms[curRoom].right() + 64.f, actorFind("oshiroHall1") ? actorFind("oshiroHall1")->y : 0.f);
	co_await waitSeconds(1.f);
}
static void cs03OshiroHallwayAEnd(bool skipped) {
	sessAudio.Music.Layer(1, 1.f); sessAudio.Music.Layer(2, 0.f); sessAudio.Apply();
	csPlayerRelease(); player.setState(StNormal);
	csSetFlag("oshiro_resort_talked_2");
	if (skipped) if (Actor *o = actorFind("oshiroHall1")) o->dead = true;
}
static Coro cs03OshiroHallwayB() {
	sessAudio.Music.Layer(1, 0.f); sessAudio.Music.Layer(2, 1.f); sessAudio.Apply();
	player.setState(StDummy);
	co_await sub(csSay("CH3_OSHIRO_HALLWAY_B"));
	npcMoveToAndRemove("oshiroHall2", (float)map.rooms[curRoom].right() + 64.f, actorFind("oshiroHall2") ? actorFind("oshiroHall2")->y : 0.f);
	co_await waitSeconds(1.f);
}
static void cs03OshiroHallwayBEnd(bool skipped) {
	sessAudio.Music.Layer(1, 1.f); sessAudio.Music.Layer(2, 0.f); sessAudio.Apply();
	csPlayerRelease(); player.setState(StNormal);
	csSetFlag("oshiro_resort_talked_3");
	if (skipped) if (Actor *o = actorFind("oshiroHall2")) o->dead = true;
}
bool hallwayTick() { // NPC03_Oshiro_Hallway1/2.Update: the player passes x - 60 -> Scene.Add(new CS03_OshiroHallway(player, this))
	if (player.dead) return false;
	for (int k = 0; k < 2; k++) {
		const char *tag = k == 0 ? "oshiroHall1" : "oshiroHall2";
		Actor *o = actorFind(tag); OshiroSt *st = oshiroOf(tag);
		if (!o || !st || st->talked || !((float)player.x > o->x - 60.f)) continue;
		st->talked = true;
		if (k == 0) csStart("CS03_OshiroHallway1", cs03OshiroHallwayA(), cs03OshiroHallwayAEnd); else csStart("CS03_OshiroHallway2", cs03OshiroHallwayB(), cs03OshiroHallwayBEnd);
		return true;
	}
	return false;
}
void hallwayRoom() { // NPC03_Oshiro_Hallway1 / 2 ctor + Added
	int a = firstEnt(E_CSNPC, 2), b = firstEnt(E_CSNPC, 3); // oshiro_03_hallway, oshiro_03_hallway2
	if (a >= 0 && !csHasFlag("oshiro_resort_talked_2")) { Actor &o = oshiroAdd("oshiroHall1", (float)ents[(size_t)a].x, (float)ents[(size_t)a].y, -1); o.spr.play("idle"); }
	if (b >= 0) { if (!csHasFlag("oshiro_resort_talked_3")) { Actor &o = oshiroAdd("oshiroHall2", (float)ents[(size_t)b].x, (float)ents[(size_t)b].y, -1); o.spr.play("idle"); lightAdd = 0.15f; } } // Session.LightingAlphaAdd = 0.15
}

// ------------------------------------------------------------------ NPC03_Theo_Escaping + Grate + CS03_TheoEscape (the vent in the resort basement)
// Not modelled: Level.ZoomTo's view zoom.
static int theoEscStartX = 0, theoEscStartY = 0;
struct GrateSt { float sx = 0.f, sy = 0.f, shake = 0.f; bool falling = false; };
static Actor &grateAdd(const char *tag, float x, float y, float rot, float jy) { // Image(GFX.Game["scenery/grate"]).JustifyOrigin(0.5, jy)
	static int gs = -2; if (gs == -2) gs = findSub("scenery/grate");
	Actor &a = actorAdd("", x, y, tag); a.img = gs; a.imgJx = 0.5f; a.imgJy = jy; a.imgRot = rot; a.depth = 0; return a;
}
static Actor *theoEscActor() { return actorFind("theoEsc"); }
static void theoCrawlUntilOut(const char *tag) { // NPC03_Theo_Escaping.CrawlUntilOut: Scale.X = 1, "crawl", then X -> Bounds.Right + 280 at 20 px/s, Global tag, Scene.Remove
	Actor *t = actorFind(tag); if (!t) return;
	t->facing = 1; t->spr.play("crawl");
	std::string tg = tag; int target = map.rooms[curRoom].right() + 280;
	csSideStart([](std::string tg2, int target2) -> Coro {
		for (;;) { Actor *a = actorFind(tg2.c_str()); if (!a) co_return; if (a->x == (float)target2) break; a->x = approach(a->x, (float)target2, 20.f * DT); co_await waitFrame(); }
		if (Actor *a = actorFind(tg2.c_str())) a->dead = true;
	}(tg, target), true);
}
static Coro theoEscStopRemovingVent() { if (Actor *t = theoEscActor()) t->spr.play("idle"); co_await waitSeconds(0.1f); if (Actor *t = theoEscActor()) t->facing = -1; }
static Coro theoEscStartRemoveVent() {
	if (Actor *t = theoEscActor()) t->facing = 1;
	co_await waitSeconds(0.1f);
	if (Actor *t = theoEscActor()) { Audio::Play("event:/char/theo/resort_vent_grab", t->x, t->y); t->spr.play("goToVent"); }
	co_await waitSeconds(0.25f);
}
static Coro theoEscRemoveVent() {
	co_await waitSeconds(0.8f);
	if (Actor *t = theoEscActor()) { Audio::Play("event:/char/theo/resort_vent_rip", t->x, t->y); t->spr.play("fallVent"); }
	co_await waitSeconds(0.8f);
	if (Actor *g = actorFind("theoEscGrate")) { // Grate.Fall
		Audio::Play("event:/char/theo/resort_vent_tumble", g->x, g->y);
		if (auto *st = static_cast<GrateSt *>(g->user.get())) { st->falling = true; st->sx = -120.f; st->sy = -120.f; }
	}
	co_await waitSeconds(0.8f);
	if (Actor *t = theoEscActor()) t->facing = -1;
	co_await waitSeconds(0.25f);
}
static Coro theoEscGivePhone() {
	if (Actor *t = theoEscActor()) {
		t->spr.play("walk"); t->facing = -1;
		while (t->x > (float)player.x + 24.f) { t->x -= 48.f * DT; co_await waitFrame(); if (!(t = theoEscActor())) break; }
	}
	if (Actor *t = theoEscActor()) t->spr.play("idle");
	co_await waitSeconds(1.f);
}
std::vector<std::function<Coro()>> theoEscEvents() { std::vector<std::function<Coro()>> v; v.push_back(theoEscStopRemovingVent); v.push_back(theoEscStartRemoveVent); v.push_back(theoEscRemoveVent); v.push_back(theoEscGivePhone); return v; }
static Coro cs03TheoEscape() {
	Player &p = player; Actor *t = theoEscActor();
	p.setState(StDummy);
	co_await sub(csPlayerWalkTo((t ? t->x : (float)p.x) - 64.f));
	p.facing = 1;
	co_await sub(csZoomTo(240.f, 135.f, 2.f, 0.5f)); // Level.ZoomTo
	const char *dialog = "CH3_THEO_INTRO";
	if (!saveHasFlag("MetTheo")) dialog = "CH3_THEO_NEVER_MET"; else if (!saveHasFlag("TheoKnowsName")) dialog = "CH3_THEO_NEVER_INTRODUCED";
	co_await sub(csSay(dialog, theoEscEvents()));
	if ((t = theoEscActor())) t->facing = 1;
	co_await waitSeconds(0.2f);
	if ((t = theoEscActor())) t->spr.play("walk");
	for (;;) { // while (!theo.CollideCheck<Solid>(theo.Position + (2, 0))) { yield; theo.X += 48 * dt }
		t = theoEscActor(); if (!t) break;
		int x = (int)floorf(t->x), y = (int)floorf(t->y);
		if (tilesRect(x + 2 - 4, y - 8, x + 2 + 4, y)) break;
		co_await waitFrame();
		if ((t = theoEscActor())) t->x += 48.f * DT;
	}
	if ((t = theoEscActor())) { t->spr.play("idle"); }
	co_await waitSeconds(0.2f);
	if ((t = theoEscActor())) { Audio::Play("event:/char/theo/resort_standtocrawl", t->x, t->y); t->spr.play("duck"); }
	co_await waitSeconds(0.5f);
	talkerRemove("theoEsc"); // theo.Talker.Active = false (no talker is added by this NPC)
	csSetFlag("resort_theo");
	csPlayerRelease(); p.setState(StNormal);
	theoCrawlUntilOut("theoEsc");
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void cs03TheoEscapeEnd(bool skipped) { // CS03_TheoEscape.OnEnd
	csPlayerRelease(); player.setState(StNormal);
	csSetFlag("resort_theo"); saveSetFlag("MetTheo"); saveSetFlag("TheoKnowsName");
	if (skipped) if (Actor *t = theoEscActor()) { t->x = (float)theoEscStartX; t->y = (float)theoEscStartY; theoCrawlUntilOut("theoEsc"); if (Actor *g = actorFind("theoEscGrate")) g->dead = true; }
}
bool theoEscTick() { // NPC03_Theo_Escaping.Update: player.X > X - 100 -> Talk -> Scene.Add(new CS03_TheoEscape)
	Actor *t = theoEscActor(); if (!t || player.dead || t->spd != 0.f) return false;
	if ((float)player.x > t->x - 100.f) { t->spd = 1.f; theoEscStartX = (int)t->x; theoEscStartY = (int)t->y; csStart("CS03_TheoEscape", cs03TheoEscape(), cs03TheoEscapeEnd); return true; }
	return false;
}
void theoEscRoom() { // NPC03_Theo_Escaping ctor + Added
	int n = firstEnt(E_CSNPC, 9); if (n < 0) return; // theo_03_escaping (dropped by the room load once resort_theo is set)
	float x = (float)ents[(size_t)n].x, y = (float)ents[(size_t)n].y;
	while (!tilesRect((int)x + 1 - 4, (int)y - 8, (int)x + 1 + 4, (int)y)) x++; // while (!CollideCheck<Solid>(Position + (1, 0))) X++
	Actor &t = actorAdd("theo", x, y, "theoEsc"); t.spr.px = -4.f; t.depth = 1000; t.spd = 0.f;
	Actor &g = grateAdd("theoEscGrate", x + 4.f, y - 8.f, 1.5707964f, 0.f); // Position + (Width / 2, -8), rotated 90 degrees
	g.user = std::make_shared<GrateSt>();
	Actor *gp = &g;
	g.onUpdate = [gp](Actor &) { // Grate.Update
		GrateSt *st = static_cast<GrateSt *>(gp->user.get());
		if (!st->falling) return;
		st->sx = approach(st->sx, 0.f, DT * 120.f); st->sy += 400.f * DT;
		gp->x += st->sx * DT; gp->y += st->sy * DT;
		int gx = (int)floorf(gp->x), gy = (int)floorf(gp->y);
		if (tilesRect(gx - 2, gy + 2 - 1, gx, gy + 2 + 1) && st->sy > 0.f) st->sy = -st->sy * 0.25f; // Hitbox(2, 2, -2, -1) at Position + (0, 2)
		gp->alpha -= DT;
		gp->imgRot += DT * sqrtf(st->sx * st->sx + st->sy * st->sy) * 0.05f;
		if (gp->alpha <= 0.f) gp->dead = true;
	};
	t.spr.play("goToVent");
	Actor *tp = &t;
	t.onUpdate = [tp, gp](Actor &) { // NPC03_Theo_Escaping.Update: grate.Sprite.X follows the pull animation
		gp->imgX = (tp->spr.currentId == "pullVent" && tp->spr.frame > 0) ? 0.f : 1.f;
	};
}

// ------------------------------------------------------------------ NPC03_Theo_Vents (the voice from the ceiling vent; kind theo_03_vents = 28)
// VentDust is emitted. Not modelled: VertexLight.
static void ventsStartTalk();
std::shared_ptr<VentsSt> ventsSt;
static Coro ventsAppear(float x, float y) {
	Actor *theo = actorFind("theoVents"); if (!theo) co_return;
	if (!csHasFlag("theoVentsAppeared")) {
		Actor &g = grateAdd("theoVentsGrate", x, y, 0.f, 0.f);
		g.user = std::make_shared<GrateSt>();
		Actor *gp = &g; static DotNetRandom dummy; (void)dummy;
		g.onUpdate = [gp](Actor &) { // Grate.Update (shake: sprite.X toggles every 0.05 s; falling: pushed away, spinning, fading)
			GrateSt *st = static_cast<GrateSt *>(gp->user.get());
			if (st->shake > 0.f) { st->shake -= DT; if (sceneOnInterval(0.05f)) gp->imgX = 1.f - gp->imgX; }
			if (st->falling) {
				st->sx = approach(st->sx, 0.f, DT * 80.f); st->sy += 200.f * DT;
				gp->x += st->sx * DT; gp->y += st->sy * DT;
				int gx = (int)floorf(gp->x), gy = (int)floorf(gp->y);
				if (tilesRect(gx, gy + 2 - 1, gx + 2, gy + 2 + 1) && st->sy > 0.f) st->sy = -st->sy * 0.25f; // Hitbox(2, 2, -1) at Position + (0, 2)
				gp->alpha -= DT; gp->imgRot += DT;
				if (gp->alpha <= 0.f) gp->dead = true;
			}
		};
		for (;;) { co_await waitFrame(); if (!(theo = actorFind("theoVents"))) co_return; if (!player.dead && (float)player.x > theo->x - 32.f) break; }
		Audio::Play("event:/char/theo/resort_ceilingvent_hey", theo->x, theo->y); pEmitN(PS_FG, PT_VentDust, 24, theo->x, theo->y, 6.f, 0.f); // ParticlesFG.Emit(VentDust, 24, Position, (6, 0))
		if (Actor *gg = actorFind("theoVentsGrate")) { // Grate.Fall
			Audio::Play("event:/char/theo/resort_ceilingvent_popoff", gg->x, gg->y);
			if (auto *st = static_cast<GrateSt *>(gg->user.get())) { st->falling = true; st->sx = 40.f; st->sy = 200.f; }
		}
		for (float pc = 0.f; pc < 1.f; pc += DT * 2.f) {
			co_await waitFrame(); if (!(theo = actorFind("theoVents"))) co_return;
			theo->visible = true; theo->spr.py = -24.f + (-8.f - -24.f) * easeCubeOut(pc);
		}
		csSetFlag("theoVentsAppeared");
	}
	ventsSt->appeared = true;
	if ((theo = actorFind("theoVents"))) { theo->spr.py = -8.f; theo->visible = true; }
	{ Talker &tv = talkerAdd("theoVents", -16, 0, 32, 100, [] { ventsStartTalk(); }); tv.dax = 0.f; tv.day = -8.f; } // OnTalk: StartCutscene(OnTalkEnd) + Talk
}
static Coro ventsDisappear() { // Disappear: back up into the vent
	Actor *t = actorFind("theoVents"); if (!t) co_return;
	Audio::Play("event:/char/theo/resort_ceilingvent_seeya", t->x, t->y);
	float from = t->spr.py;
	for (float pc = 0.f; pc < 1.f; pc += DT * 2.f) { co_await waitFrame(); if (!(t = actorFind("theoVents"))) co_return; pEmitN(PS_FG, PT_VentDust, 1, t->x, t->y, 6.f, 0.f); t->spr.py = from + (-24.f - from) * easeBackIn(pc); }
}
static Coro ventsTalk() {
	Player &p = player;
	co_await sub(npcPlayerApproach("theoVents", true, 10.f, -1));
	p.csPlay("lookUp");
	const Room &r = map.rooms[curRoom];
	co_await sub(csCamTo((float)(r.right() - 320), (float)r.top(), 0.5f));
	co_await sub(csZoomTo(240.f, 70.f, 2.f, 0.5f)); // Level.ZoomTo
	co_await sub(csSay("CH3_THEO_VENTS"));
	co_await sub(ventsDisappear());
	co_await waitSeconds(0.25f);
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void ventsTalkEnd(bool) { // OnTalkEnd: the player is released, the NPC removed for good
	player.csAuto(); csPlayerRelease(); player.setState(StNormal);
	csSetFlag("theoVentsTalked");
	talkerRemove("theoVents");
	if (Actor *t = actorFind("theoVents")) t->dead = true;
	csCamRelease();
}
static void ventsStartTalk() { csStart("NPC03_Theo_Vents", ventsTalk(), ventsTalkEnd); }
bool ventsTick() { // NPC03_Theo_Vents.Update while not appeared: vent dust + grate shake every 1-3 s
	if (!ventsSt || ventsSt->appeared) return false;
	Actor *t = actorFind("theoVents"); if (!t) return false;
	ventsSt->particleDelay -= DT;
	if (ventsSt->particleDelay <= 0.f) {
		pEmitN(PS_FG, PT_VentDust, 8, t->x, t->y, 6.f, 0.f); // Level.ParticlesFG.Emit(VentDust, 8, Position, (6, 0))
		if (Actor *g = actorFind("theoVentsGrate")) if (auto *st = static_cast<GrateSt *>(g->user.get())) if (!st->falling) { Audio::Play("event:/char/theo/resort_ceilingvent_shake", g->x, g->y); st->shake = 0.5f; }
		static const float c3[3] = {1.f, 2.f, 3.f}; static DotNetRandom rnd; static bool init = false; if (!init) { rnd.init(4711); init = true; }
		ventsSt->particleDelay = c3[rnd.next(3)]; // Calc.Random.Choose(1f, 2f, 3f)
	}
	return false;
}
void ventsRoom() { // NPC03_Theo_Vents ctor + Added
	ventsSt.reset();
	int n = firstEnt(E_CSNPC, 28); if (n < 0) return; // theo_03_vents
	if (csHasFlag("theoVentsTalked")) return;
	float x = (float)ents[(size_t)n].x, y = (float)ents[(size_t)n].y;
	Actor &t = actorAdd("theo", x, y, "theoVents"); t.facing = -1; t.flipY = true; t.visible = false; t.depth = 1000; t.spr.play("idle");
	ventsSt = std::make_shared<VentsSt>();
	csSideStart(ventsAppear(x, y), true);
}

// ------------------------------------------------------------------ NPC03_Oshiro_Breakdown + CS03_OshiroBreakdown (the dust bunnies pour out of Oshiro)
// Dust creatures = the room's E_SPINNER ents within 128 px of Oshiro (DustStaticSpinner: the port draws its base texture only: no eyes/sprite scale/particles).
// Distort.Anxiety is set (distortAnxiety). Not modelled: P_Move particles, VertexLight.
std::shared_ptr<BreakdownSt> bdSt;
static Coro bdPanCamera(float to) { // PanCamera: Level.Camera.X from the current to `to`, CubeInOut over 1 s
	csCamFree = true; float from = camX;
	for (float p = 0.f; p < 1.f; p += DT) { camX = from + (to - from) * easeCubeInOut(p); co_await waitFrame(); }
}
static Coro bdMoveDust(int ent, float hx, float hy) { // MoveDust: a quadratic curve from Oshiro's chest to its home, scaling 0.5 -> 1
	Actor *o = actorFind("oshiroBd"); if (!o) co_return;
	float fx = o->x, fy = o->y - 12.f, cx = (hx + fx) / 2.f, cy = (hy + fy) / 2.f + (-30.f + bdSt->rnd.nextFloat(60.f));
	for (float p = 0.f; p < 1.f; p += DT) {
		co_await waitFrame();
		float e = easeCubeOut(p), u = 1.f - e;
		Ent &c = ents[(size_t)ent];
		c.fx = u * u * fx + 2.f * u * e * cx + e * e * hx; c.fy = u * u * fy + 2.f * u * e * cy + e * e * hy; c.visible = true;
		if (sceneOnInterval(0.02f)) pEmitN(PS_BG, PT_DustStaticSpinner_P_Move, 1, c.fx, c.fy, 4.f, 4.f); // ParticlesBG.Emit(DustStaticSpinner.P_Move, 1, creature.Position, One * 4)
		c.x = (int)floorf(c.fx); c.y = (int)floorf(c.fy);
	}
}
static Coro bdWalkLeft() { if (OshiroSt *st = oshiroOf("oshiroBd")) st->allowChanges = false; co_await sub(npcMoveTo("oshiroBd", bdSt->originX - 24.f, bdSt->originY)); if (OshiroSt *st = oshiroOf("oshiroBd")) st->allowChanges = true; }
static Coro bdWalkRight() { if (OshiroSt *st = oshiroOf("oshiroBd")) st->allowChanges = false; co_await sub(npcMoveTo("oshiroBd", bdSt->originX, bdSt->originY)); if (OshiroSt *st = oshiroOf("oshiroBd")) st->allowChanges = true; }
static Coro bdCreateDustA() {
	Actor *o = actorFind("oshiroBd"); if (!o) co_return;
	Audio::Play("event:/game/03_resort/sequence_oshirofluff_pt1", o->x, o->y);
	if (OshiroSt *st = oshiroOf("oshiroBd")) st->allowChanges = false;
	o->spr.play("fall");
	Audio::Play("event:/char/oshiro/chat_collapse", o->x, o->y);
	for (int i = 0; i < 4 && i < (int)bdSt->creatures.size(); i++) {
		csSideStart(bdMoveDust(bdSt->creatures[(size_t)i], bdSt->homeX[(size_t)i], bdSt->homeY[(size_t)i]));
		distortAnxiety = bdSt->anxiety = 0.1f + bdSt->rnd.nextFloat(0.1f); distortAnxietyOriginX = distortAnxietyOriginY = 0.5f; /* Distort.Anxiety / AnxietyOrigin (0.5, 0.5) */
		if (i % 4 == 0) { distortAnxiety = bdSt->anxiety = 0.1f + bdSt->rnd.nextFloat(0.1f); distortAnxietyOriginX = distortAnxietyOriginY = 0.5f; /* Distort.Anxiety / AnxietyOrigin (0.5, 0.5) */ levelShake(); co_await waitSeconds(0.4f); }
		else co_await waitSeconds(0.1f);
	}
	co_await waitSeconds(0.5f);
}
static Coro bdCreateDustB() {
	if (Actor *o = actorFind("oshiroBd")) Audio::Play("event:/game/03_resort/sequence_oshirofluff_pt2", o->x, o->y);
	for (int i = 4; i < (int)bdSt->creatures.size(); i++) {
		csSideStart(bdMoveDust(bdSt->creatures[(size_t)i], bdSt->homeX[(size_t)i], bdSt->homeY[(size_t)i]));
		distortAnxiety = bdSt->anxiety = 0.1f + bdSt->rnd.nextFloat(0.1f); distortAnxietyOriginX = distortAnxietyOriginY = 0.5f; /* Distort.Anxiety / AnxietyOrigin (0.5, 0.5) */
		levelShake();
		if ((i - 4) % 4 == 0) { distortAnxiety = bdSt->anxiety = 0.1f + bdSt->rnd.nextFloat(0.1f); distortAnxietyOriginX = distortAnxietyOriginY = 0.5f; /* Distort.Anxiety / AnxietyOrigin (0.5, 0.5) */ co_await waitSeconds(0.4f); }
		else co_await waitSeconds(0.1f);
	}
	co_await waitSeconds(1.f);
	while (bdSt->anxiety > 0.f) { distortAnxiety = bdSt->anxiety -= DT; co_await waitFrame(); }
	distortAnxiety = fmaxf(distortAnxiety, 0.f);
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
	co_await sub(csPlayerWalkToExact(map.rooms[curRoom].left() + 200));
	co_await waitSeconds(1.f);
	if (Actor *o = actorFind("oshiroBd")) { Audio::Play("event:/char/oshiro/chat_get_up", o->x, o->y); o->spr.play("recover"); }
	co_await waitSeconds(0.7f);
	if (Actor *o = actorFind("oshiroBd")) o->facing = 1;
	co_await waitSeconds(0.5f);
}
std::vector<std::function<Coro()>> bdEvents() { std::vector<std::function<Coro()>> v; v.push_back(bdWalkLeft); v.push_back(bdWalkRight); v.push_back(bdCreateDustA); v.push_back(bdCreateDustB); return v; }
static Coro cs03OshiroBreakdown() {
	Player &p = player; Actor *o = actorFind("oshiroBd");
	p.setState(StDummy);
	csSideStart(csPlayerWalkTo((float)p.x - 64.f)); // Add(new Coroutine(player.DummyWalkTo(player.X - 64)))
	std::vector<int> list; // FindAll<DustStaticSpinner>, Shuffle
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_SPINNER && !ents[i].removed) list.push_back((int)i);
	for (int i = (int)list.size() - 1; i > 0; i--) std::swap(list[(size_t)i], list[(size_t)bdSt->rnd.next(i + 1)]);
	for (int i : list) {
		float dx = ents[(size_t)i].fx - (o ? o->x : 0.f), dy = ents[(size_t)i].fy - (o ? o->y : 0.f);
		if (sqrtf(dx * dx + dy * dy) < 128.f) { bdSt->creatures.push_back(i); bdSt->homeX.push_back(ents[(size_t)i].fx); bdSt->homeY.push_back(ents[(size_t)i].fy); ents[(size_t)i].visible = false; }
	}
	co_await sub(bdPanCamera((float)map.rooms[curRoom].left()));
	co_await waitSeconds(0.2f);
	co_await sub(csZoomTo(100.f, 120.f, 2.f, 0.5f)); // Level.ZoomTo
	co_await sub(csSay("CH3_OSHIRO_BREAKDOWN", bdEvents()));
	if ((o = actorFind("oshiroBd"))) { csSideStart(npcMoveTo("oshiroBd", (float)map.rooms[curRoom].left() - 64.f, o->y)); Audio::Play("event:/char/oshiro/move_06_04d_exit", o->x, o->y); }
	co_await waitSeconds(0.25f);
	{ float tx, ty; cameraTargetAt(player.x, player.y, &tx, &ty); co_await sub(bdPanCamera(tx)); }
}
static void cs03OshiroBreakdownEnd(bool skipped) { // CS03_OshiroBreakdown.OnEnd
	csPlayerRelease(); player.setState(StNormal);
	if (skipped) {
		player.x = map.rooms[curRoom].left() + 200;
		while (!player.onGroundAt(player.x, player.y)) player.y++;
		for (size_t i = 0; i < bdSt->creatures.size(); i++) { Ent &c = ents[(size_t)bdSt->creatures[i]]; c.visible = true; c.fx = bdSt->homeX[i]; c.fy = bdSt->homeY[i]; c.x = (int)floorf(c.fx); c.y = (int)floorf(c.fy); }
	}
	{ float tx, ty; cameraTargetAt(player.x, player.y, &tx, &ty); camX = tx; camY = ty; } // level.Camera.Position = player.CameraTarget
	csCamRelease();
	if (Actor *o = actorFind("oshiroBd")) o->dead = true; // level.Remove(oshiro)
	csSetFlag("oshiro_breakdown");
}
bool breakdownTick() { // NPC03_Oshiro_Breakdown.Update: X <= Bounds.Left + 320 -> Scene.Add(new CS03_OshiroBreakdown)
	Actor *o = actorFind("oshiroBd"); if (!o || !bdSt || bdSt->talked || player.dead) return false;
	if ((float)player.x <= (float)(map.rooms[curRoom].left() + 320)) {
		bdSt->talked = true; bdSt->originX = o->x; bdSt->originY = o->y; bdSt->creatures.clear(); bdSt->homeX.clear(); bdSt->homeY.clear();
		csStart("CS03_OshiroBreakdown", cs03OshiroBreakdown(), cs03OshiroBreakdownEnd);
		return true;
	}
	return false;
}
void breakdownRoom() { // NPC03_Oshiro_Breakdown ctor + Added (RemoveSelf when oshiro_breakdown is set: the room load drops the ent)
	bdSt.reset();
	int n = firstEnt(E_CSNPC, 10); if (n < 0) return; // oshiro_03_breakdown
	Actor &o = oshiroAdd("oshiroBd", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, 1); o.spr.play("idle");
	bdSt = std::make_shared<BreakdownSt>(); bdSt->rnd.init(31337);
}

// ------------------------------------------------------------------ ResortMirror (Celeste/ResortMirror.cs): the master suite mirror
// Ent E_RESORTMIRROR: x/y = Position (bottom center of the frame), aux = index into `rmirrors`. Art: objects/mirror/resortframe (32x39), glassbg (54x29) cut to the glass area, glassbreak09 once broken.
// The reflection buffer (VirtualRenderTarget 30x27, drawn at mirrorAlpha) is drawn through a clip window with each element at that alpha: the player is the player's own render shifted
// by (+8, 0), the NPC by (+8, -4), the in-mirror Badeline is an Actor of the buffer's local coordinates. (The shine copies are drawn above the buffer by the original, so they never show.)
// Not modelled: P_Shatter particles, the player's reflection hair shift is the player's own hair (drawn as is).
std::deque<RMirror> rmirrors;
RMirror *rmOf(const Ent &e) { return e.aux >= 0 && e.aux < (int)rmirrors.size() ? &rmirrors[(size_t)e.aux] : nullptr; }
void resortMirrorLoad(Ent &e) { // ctor + Added
	e.collidable = false; e.w = e.h = 0;
	rmirrors.emplace_back(); RMirror &m = rmirrors.back(); e.aux = (int)rmirrors.size() - 1;
	m.smashed = csHasFlag("oshiro_resort_suite");
	if (m.smashed) m.shardReflection = false;
}
void resortMirrorUpdate(int i) { Ent &e = ents[(size_t)i]; RMirror *m = rmOf(e); if (m && m->hasGlass) m->glass.update(); }
static int rmMirrorEnt() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_RESORTMIRROR && !ents[i].removed) return (int)i; return -1; }
void resortMirrorDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || !e.visible) return;
	RMirror *m = rmOf(e); if (!m) return;
	static int bg = -2, bk = -2, fr = -2; if (bg == -2) { bg = findSub("objects/mirror/glassbg"); bk = findSub("objects/mirror/glassbreak09"); fr = findSub("objects/mirror/resortframe"); }
	float wx = floorf((float)e.x - cx), wy = floorf((float)e.y - cy), bx = wx - RM_W / 2.f, by = wy - RM_H;
	int src = m->smashed ? bk : bg;
	if (src >= 0) { const Sub &u = subs[src]; int sx = (u.w - (int)RM_W) / 2, sy = u.h - (int)RM_H; drawSubRect(src, sx, sy, (int)RM_W, (int)RM_H, bx, by); } // bg: glassbg.GetSubtexture((W - w) / 2, H - h, w, h)
	if (!m->smashed) {
		clipSet(bx, by, bx + RM_W, by + RM_H);
		float a = m->mirrorAlpha;
		if (Actor *n = actorFind("oshiroSuite")) n->spr.render(n->x + 8.f - 0.f, n->y - 4.f, cx, cy, 0, a); // NPC: renderPosition + (8, -4) (same screen offset as the buffer's origin shift)
		plat_alpha = a; { float pcx = cx - 8.f; player.render(pcx, cy); } plat_alpha = 1.f; // the player drawn at Position + (8, 0)
		if (Actor *ev = actorFind("badeline")) if (!ev->visible) ev->spr.render(bx + ev->x, by + ev->y, 0.f, 0.f, 0, a); // evil: buffer-local coordinates
		if (m->hasGlass) m->glass.render((float)e.x, (float)e.y, cx, cy, 0, m->shineAlpha * a);
		clipOff();
	}
	if (fr >= 0) drawSub(fr, wx, wy, subs[fr].w * 0.5f, (float)subs[fr].h); // frame: JustifyOrigin(0.5, 1)
}
static Coro rmEvilAppearRoutine() { // EvilAppearRoutine: evil = new BadelineDummy((W + 8, H)) in the buffer, walks to W / 2
	bdCreate(RM_W + 8.f, RM_H);
	if (Actor *a = bdActor()) a->visible = false;
	co_await sub(bdWalkTo(RM_W / 2.f));
}
static Coro rmFadeLights() { float target = 0.35f; while (lightAlpha != target) { lightAlpha = approach(lightAlpha, target, DT * 0.1f); co_await waitFrame(); } } // FadeLights
static void resortMirrorEvilAppear() { csSideStart(rmEvilAppearRoutine(), true); csSideStart(rmFadeLights(), true); } // EvilAppear
static Coro resortMirrorSmash(int mi) { // SmashRoutine
	co_await sub(bdFloatTo(RM_W / 2.f, RM_H - 8.f, 0, true));
	RMirror &m = *rmOf(ents[(size_t)mi]);
	m.glass.create("glass"); m.glass.play("break"); m.hasGlass = true;
	while (m.glass.currentId == "break") {
		if (m.glass.frame == 7) levelShake();
		m.shineAlpha = approach(m.shineAlpha, 1.f, DT * 2.f); m.mirrorAlpha = approach(m.mirrorAlpha, 1.f, DT * 2.f);
		co_await waitFrame();
	}
	levelShake();
	mirrorShatterFx((float)ents[(size_t)mi].x, (float)ents[(size_t)mi].y, m.glass);
	m.shardReflection = true;
	if (Actor *a = bdActor()) a->dead = true; // evil = null
}
static void resortMirrorBroken(int mi) { // Broken()
	RMirror &m = *rmOf(ents[(size_t)mi]);
	if (Actor *a = bdActor()) if (!a->visible) a->dead = true;
	m.smashed = true; m.shardReflection = true; m.hasGlass = false;
}

// ------------------------------------------------------------------ NPC03_Oshiro_Suite + CS03_OshiroMasterSuite (the shadow in the master suite mirror)
// Not modelled: Level.ZoomTo / ZoomFocusPoint (durations kept), the Lighting overlay itself (lightAlpha keeps its timeline).
static int suiteMirror = -1; static bool suiteEvilScene = false;
static void suiteSetMusic() { if (mapNames[mapIndex][1] == '-') { sessAudio.Music.SetEvent("event:/music/lvl2/evil_madeline"); sessAudio.Apply(); } } // Area.Mode == Normal
static float suiteBaseLight() { return baseLight() + lightAdd; }
static Coro suiteShadowAppear() {
	if (suiteMirror >= 0) {
		resortMirrorEvilAppear(); suiteSetMusic();
		Audio::Play("event:/game/03_resort/suite_bad_intro", (float)ents[(size_t)suiteMirror].x, (float)ents[(size_t)suiteMirror].y);
		{ float fx0 = lvZoomFx, fy0 = lvZoomFy; for (float p = 0.f; p < 1.f; p += DT * 2.f) { float n = easeSineInOut(fminf(fmaxf(p, 0.f), 1.f)); lvZoomFx = fx0 + (216.f - fx0) * n; lvZoomFy = fy0 + (110.f - fy0) * n; co_await waitFrame(); } } // Level.ZoomFocusPoint lerp to (216, 110)
		co_await waitFrame();
	}
}
static Coro suiteShadowDisrupt() {
	if (suiteMirror < 0) co_return;
	Ent &me = ents[(size_t)suiteMirror];
	Audio::Play("event:/game/03_resort/suite_bad_mirrorbreak", (float)me.x, (float)me.y);
	co_await sub(resortMirrorSmash(suiteMirror));
	bdCreate((float)me.x, (float)me.y - 8.f); suiteEvilScene = true; // evil = new BadelineDummy(mirror.Position + (0, -8))
	co_await waitSeconds(1.2f);
	if (Actor *o = actorFind("oshiroSuite")) o->facing = 1;
	if (Actor *o = actorFind("oshiroSuite")) co_await sub(bdFloatTo(o->x + 32.f, o->y - 24.f, 0, true));
}
static Coro suiteCollapse() { if (Actor *o = actorFind("oshiroSuite")) { o->spr.play("fall"); Audio::Play("event:/char/oshiro/chat_collapse", o->x, o->y); } co_await waitFrame(); }
static Coro suiteConsole() { if (Actor *o = actorFind("oshiroSuite")) co_await sub(csPlayerWalkToExact((int)o->x - 16)); }
static Coro suiteJumpBack() { if (Actor *o = actorFind("oshiroSuite")) co_await sub(csPlayerWalkToExact((int)o->x - 24, true)); co_await waitSeconds(0.8f); }
static Coro suiteAwkwardPause() { co_await waitSeconds(2.f); }
static Coro suiteWander() {
	Player &p = player; Actor *o = actorFind("oshiroSuite"); if (!o) co_return;
	co_await waitSeconds(0.5f);
	p.facing = 1;
	co_await waitSeconds(0.1f);
	co_await sub(csPlayerWalkToExact((int)o->x + 48));
	co_await waitSeconds(1.f);
	p.facing = -1;
	co_await waitSeconds(0.2f);
	co_await sub(csPlayerWalkToExact((int)o->x - 32));
	co_await waitSeconds(0.1f);
	if ((o = actorFind("oshiroSuite"))) o->facing = -1;
	co_await waitSeconds(0.2f);
	p.csPlay("lookUp");
	co_await waitSeconds(1.f);
	p.csAuto();
	co_await waitSeconds(0.4f);
	p.facing = 1;
	co_await waitSeconds(0.2f);
	if ((o = actorFind("oshiroSuite"))) co_await sub(csPlayerWalkToExact((int)o->x - 24));
	co_await waitSeconds(0.5f);
	co_await sub(csZoomTo(190.f, 110.f, 2.f, 0.5f)); // Level.ZoomTo
}
static Coro suiteShadowCeiling() {
	co_await sub(csZoomBack(0.5f)); // ZoomBack
	if (Actor *e = bdActor()) { Audio::Play("event:/game/03_resort/suite_bad_movestageleft", e->x, e->y); co_await sub(bdFloatTo((float)(map.rooms[curRoom].left() + 96), e->y - 16.f, 1, true)); }
	player.facing = -1;
	co_await waitSeconds(0.25f);
	if (Actor *e = bdActor()) { Audio::Play("event:/game/03_resort/suite_bad_ceilingbreak", e->x, e->y); levelDirectionalShake(0.f, -1.f); co_await sub(bdSmashBlock(e->x, e->y - 32.f)); }
	co_await waitSeconds(0.8f);
}
std::vector<std::function<Coro()>> suiteEvents() {
	std::vector<std::function<Coro()>> v; v.push_back(suiteShadowAppear); v.push_back(suiteShadowDisrupt); v.push_back(suiteShadowCeiling); v.push_back(suiteWander);
	v.push_back(suiteConsole); v.push_back(suiteJumpBack); v.push_back(suiteCollapse); v.push_back(suiteAwkwardPause); return v;
}
static Coro cs03OshiroMasterSuite() {
	Player &p = player; Actor *o = actorFind("oshiroSuite");
	Audio::SetMusic(nullptr);
	co_await waitSeconds(0.4f);
	p.setState(StDummy);
	csSideStart(csPlayerWalkTo((o ? o->x : (float)p.x) + 32.f));
	co_await waitSeconds(1.f);
	Audio::SetMusic("event:/music/lvl3/oshiro_theme");
	co_await sub(csSay("CH3_OSHIRO_SUITE", suiteEvents()));
	if (Actor *e = bdActor()) {
		Audio::Play("event:/game/03_resort/suite_bad_exittop", e->x, e->y);
		co_await sub(bdFloatTo(e->x, (float)map.rooms[curRoom].top() - 32.f, 0, true));
		if (Actor *e2 = bdActor()) e2->dead = true; // Scene.Remove(evil)
	}
	while (lightAlpha != suiteBaseLight()) { lightAlpha = approach(lightAlpha, suiteBaseLight(), DT * 0.5f); co_await waitFrame(); }
}
static void cs03OshiroMasterSuiteEnd(bool skipped) {
	if (skipped) {
		if (suiteEvilScene) if (Actor *e = bdActor()) e->dead = true;
		if (suiteMirror >= 0) resortMirrorBroken(suiteMirror);
		for (Ent &b : ents) if (b.type == E_DASHBLOCK && !b.removed) { b.removed = true; b.collidable = false; goneEnts.push_back({b.roomIdx, b.entIdx}); break; } // RemoveAndFlagAsGone
		if (Actor *o = actorFind("oshiroSuite")) o->spr.play("idle_ground");
	}
	for (Talker &t : talkers) if (t.tag == "oshiroSuite") t.st.active = true; // oshiro.Talker.Enabled = true
	csPlayerRelease(); player.setState(StNormal);
	lightAlpha = suiteBaseLight();
	csSetFlag("oshiro_resort_suite");
	suiteSetMusic();
	csSuite = false;
}
static Coro suiteTalk() { // NPC03_Oshiro_Suite.Talk
	int conversation = sessGetCounter("oshiroSuiteSadConversation");
	co_await sub(npcPlayerApproach("oshiroSuite", false, 12.f));
	char key[40]; snprintf(key, sizeof key, "CH3_OSHIRO_SUITE_SAD%d", conversation);
	co_await sub(csSay(key));
	co_await sub(npcPlayerLeave());
}
static bool suiteFinishedTalking = false;
static void suiteEndTalking(bool) { // EndTalking
	csPlayerRelease(); player.setState(StNormal);
	if (!suiteFinishedTalking) { int c = sessGetCounter("oshiroSuiteSadConversation"); c++; c %= 7; if (c == 0) c++; sessSetCounter("oshiroSuiteSadConversation", c); suiteFinishedTalking = true; }
}
void suiteRoom() { // NPC03_Oshiro_Suite ctor + Added
	suiteMirror = rmMirrorEnt(); suiteEvilScene = false;
	int n = firstEnt(E_CSNPC, 11); if (n < 0) return; // oshiro_03_suite
	Actor &o = oshiroAdd("oshiroSuite", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, 1); o.spr.play("idle");
	Talker &t = talkerAdd("oshiroSuite", -16, -8, 32, 8, [] { suiteFinishedTalking = false; csStart("NPC03_Oshiro_Suite", suiteTalk(), suiteEndTalking); });
	t.st.active = false; // Talker.Enabled = false
	if (!csHasFlag("oshiro_resort_suite")) { csSuite = true; csStart("CS03_OshiroMasterSuite", cs03OshiroMasterSuite(), cs03OshiroMasterSuiteEnd); }
	else { o.spr.play("idle_ground"); t.st.active = true; }
}

// ------------------------------------------------------------------ NPC03_Oshiro_Rooftop + CS03_OshiroRooftop (the roof: Oshiro turns into the boss; kind oshiro_03_rooftop = 12)
// Distort.Anxiety: cutscenes/effects.cpp (csFxTick). Appear / Vanish burst and particles: bdVanishFx (npc.cpp). Not modelled: Input.Rumble (no rumble on the 3DS).
float roofBossX = 0.f, roofBossY = 0.f, roofBossOffset = 0.f, roofAnxiety = 0.f; static bool roofEvil = false;
static void roofSetChaseMusic() { sessAudio.Music.SetEvent("event:/music/lvl3/oshiro_chase"); sessAudio.Apply(); }
static Coro roofMaddyWalkAway() {
	const Room &r = map.rooms[curRoom];
	csSideStart(csPlayerWalkTo((float)r.left() + 170.f));
	co_await waitSeconds(0.2f);
	if (Actor *e = bdActor()) { Audio::Play("event:/game/03_resort/suite_bad_moveroof", e->x, e->y); csSideStart(bdFloatToRoutine(e->x + 80.f, e->y + 30.f, 0)); }
	co_await waitFrame();
}
static Coro roofMaddyTurnAround() {
	co_await waitSeconds(0.25f);
	player.facing = -1;
	co_await waitSeconds(0.1f);
	co_await sub(csZoomTo(150.f, roofBossY - (float)map.rooms[curRoom].top() - 8.f, 2.f, 0.5f)); // level.ZoomTo((150, bossSpawnPosition.Y - Bounds.Y - 8), 2, 0.5)
}
static Coro roofEnterOshiro() {
	co_await waitSeconds(0.3f);
	if (Actor *o = actorFind("oshiroRoof")) {
		SData *bd = spriteData("oshiro_boss"); float jy = o->spr.data ? o->spr.data->jy : 1.f, bh = 0.f;
		if (bd && !bd->anims.empty() && !bd->anims[0].frames.empty()) bh = (float)subs[bd->anims[0].frames[0]].h; // bossSprite.Height: the frame of its start animation
		if (bd) { for (auto &a : bd->anims) if (a.id == bd->start && !a.frames.empty()) bh = (float)subs[a.frames[0]].h; }
		roofBossOffset = ((bd ? bd->jy : 0.5f) - jy) * bh;
		o->visible = true; o->facing = 1;
		csSideStart(npcMoveTo("oshiroRoof", roofBossX, roofBossY - roofBossOffset));
		Audio::Play("event:/char/oshiro/move_07_roof00_enter", o->x, o->y);
	}
	{ float fx0 = lvZoomFx; for (float p = 0.f; p < 1.f; p += DT / 0.7f) { lvZoomFx = fx0 + (126.f - fx0) * easeCubeInOut(fminf(fmaxf(p, 0.f), 1.f)); co_await waitFrame(); } } // Level.ZoomFocusPoint.X lerp to 126
	co_await waitSeconds(0.3f);
	player.facing = -1;
	co_await waitSeconds(0.1f);
	if (Actor *e = bdActor()) e->facing = -1;
}
static Coro roofOshiroGetsAngry() {
	co_await waitSeconds(0.1f);
	if (Actor *e = bdActor()) { Audio::Play("event:/char/badeline/disappear", e->x, e->y); bdVanishFx(e->x, e->y); e->dead = true; } roofEvil = false; // evil.Vanish(); evil = null
	co_await waitSeconds(0.8f);
	if (Actor *o = actorFind("oshiroRoof")) {
		Audio::Play("event:/char/oshiro/boss_transform_begin", o->x, o->y);
		o->spr.create("oshiro_boss"); o->spr.play("transformStart"); // oshiro.Sprite = bossSprite
		o->y += roofBossOffset; o->depth = -12500;
	}
	co_await waitSeconds(1.f);
}
static Coro roofOshiroTransform() {
	co_await waitSeconds(0.2f);
	if (Actor *o = actorFind("oshiroRoof")) { Audio::Play("event:/char/oshiro/boss_transform_burst", o->x, o->y); o->spr.play("transformFinish"); }
	levelShake(0.5f);
	roofSetChaseMusic();
	while (roofAnxiety < 0.5f) { roofAnxiety = approach(roofAnxiety, 0.5f, DT * 0.5f); co_await waitFrame(); }
	co_await waitSeconds(0.25f);
}
static Coro roofAnxietyAndCameraOut() {
	float fx = camX, fy = camY, tx, ty; cameraTargetAt(player.x, player.y, &tx, &ty);
	for (float t = 0.f; t < 1.f; t += DT * 2.f) {
		roofAnxiety = approach(roofAnxiety, 0.f, DT * 4.f);
		camX = fx + (tx - fx) * easeCubeInOut(t); camY = fy + (ty - fy) * easeCubeInOut(t);
		co_await waitFrame();
	}
}
std::vector<std::function<Coro()>> roofEvents() { std::vector<std::function<Coro()>> v; v.push_back(roofMaddyWalkAway); v.push_back(roofMaddyTurnAround); v.push_back(roofEnterOshiro); v.push_back(roofOshiroGetsAngry); return v; }
static Coro cs03OshiroRooftop() {
	Player &p = player; const Room &r = map.rooms[curRoom];
	csCamFree = false;
	p.setState(StDummy);
	while (!p.onGroundAt(p.x, p.y) || p.spdY < 0.f) co_await waitFrame();
	co_await waitSeconds(0.6f);
	Actor *o = actorFind("oshiroRoof");
	bdCreate((o ? o->x : 0.f) - 40.f, (float)r.bottom() - 60.f); roofEvil = true; // evil = new BadelineDummy((oshiro.X - 40, Bounds.Bottom - 60)); Scale.X = 1; Appear
	if (Actor *e = bdActor()) { e->facing = 1; Audio::Play("event:/char/badeline/appear", e->x, e->y); bdVanishFx(e->x, e->y); }
	co_await waitSeconds(0.1f);
	p.facing = -1;
	co_await sub(csSay("CH3_OSHIRO_START_CHASE", roofEvents()));
	co_await sub(roofOshiroTransform());
	csSideStart(roofAnxietyAndCameraOut());
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
	co_await waitSeconds(0.25f);
}
static void cs03OshiroRooftopEnd(bool skipped) { // CS03_OshiroRooftop.OnEnd
	const Room &r = map.rooms[curRoom]; Player &p = player;
	roofAnxiety = 0.f;
	if (roofEvil) if (Actor *e = bdActor()) e->dead = true;
	csPlayerRelease(); p.setState(StNormal);
	p.x = r.left() + 170; p.spdY = 0;
	while (p.collideAt(p.x, p.y)) p.y--;
	cameraTargetAt(p.x, p.y, &camX, &camY); csCamRelease(); // level.Camera.Position = player.CameraTarget
	if (skipped) roofSetChaseMusic();
	if (Actor *o = actorFind("oshiroRoof")) o->dead = true; // oshiro.RemoveSelf()
	{ // base.Scene.Add(new AngryOshiro(bossSpawnPosition, fromCutscene: true))
		Ent b{}; b.type = E_ANGRYOSHIRO; b.d.type = E_ANGRYOSHIRO; b.d.x = b.d.y = b.d.w = b.d.h = b.d.nx = b.d.ny = b.d.flags = 0; b.x = b.y = 0; b.w = b.h = 0; b.roomIdx = curRoom; b.entIdx = (int)ents.size();
		b.counter = 0; b.aux = 0; b.timer2 = 3; b.fx = roofBossX; b.cx = roofBossX - floorf(camX); b.len = 0; b.fy = (float)(r.bottom() - 40);
		ents.push_back(b);
	}
	respawnX = r.left() + 170; respawnY = r.top() + 160; // Session.RespawnPoint
	csSetFlag("oshiro_resort_roof");
}
void roofRoom() { // NPC03_Oshiro_Rooftop ctor + Added
	roofEvil = false; roofAnxiety = 0.f;
	int n = firstEnt(E_CSNPC, 12); if (n < 0) return; // oshiro_03_rooftop
	if (csHasFlag("oshiro_resort_roof")) return;
	const Room &r = map.rooms[curRoom];
	Actor &o = oshiroAdd("oshiroRoof", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, 1, false); o.spr.play("idle"); o.visible = false; // AllowTurnInvisible = false; Visible = false
	roofBossX = o.x; roofBossY = (float)(r.bottom() - 40);
	csStart("CS03_OshiroRooftop", cs03OshiroRooftop(), cs03OshiroRooftopEnd);
}

// ------------------------------------------------------------------ ClutterDoor (Celeste/ClutterDoor.cs): the "ghost_door" force fields of the clutter rooms
// Ent E_CLUTTERDOOR: collidable = locked; aux = index into oshiroDoors (the sprite + wiggler shared with MrOshiroDoor).
void clutterDoorLoad(Ent &e) {
	e.collidable = clutterDoorLocked(e.d.flags); e.visible = e.collidable;
	oshiroDoors.emplace_back(); OshiroDoorData &d = oshiroDoors.back(); e.aux = (int)oshiroDoors.size() - 1;
	d.sp.create("ghost_door"); d.sp.play("idle"); d.w.init(0.6f, 3.f);
	d.w.onChange = [&d](float f) { d.sp.scx = d.sp.scy = 1.f - f * 0.2f; };
}
void clutterDoorUpdate(int i) { // Update: a door that is locked again reappears (with a wiggle) once the player is out of it
	Ent &e = ents[(size_t)i]; const Player &p = player;
	bool inside = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.l(), e.t(), e.r(), e.b());
	if (e.aux >= 0 && e.aux < (int)oshiroDoors.size()) { OshiroDoorData &d = oshiroDoors[(size_t)e.aux]; d.sp.update(); if (d.w.Active) d.w.update(); }
	if (!e.collidable && clutterDoorLocked(e.d.flags) && !inside) {
		e.visible = true; e.collidable = true;
		if (e.aux >= 0 && e.aux < (int)oshiroDoors.size()) { oshiroDoors[(size_t)e.aux].sp.play("idle"); oshiroDoors[(size_t)e.aux].w.start(); }
		Audio::Play("event:/game/03_resort/forcefield_bump", (float)e.x, (float)e.y);
	}
}
void clutterDoorDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || !e.visible || e.removed || e.aux < 0 || e.aux >= (int)oshiroDoors.size()) return;
	oshiroDoors[(size_t)e.aux].sp.render((float)e.x + (float)e.w / 2.f, (float)e.y + (float)e.h / 2.f, cx, cy);
}
static void clutterCameraTarget(const Ent &e, float *tx, float *ty) { // ClutterDoor.CameraTarget
	const Room &r = map.rooms[curRoom];
	*tx = fminf(fmaxf((float)e.x - 160.f, (float)r.left()), (float)(r.right() - 320));
	*ty = fminf(fmaxf((float)e.y - 90.f, (float)r.top()), (float)(r.bottom() - 180));
}
static Coro clutterDoorUnlockRoutine(int i) { // UnlockRoutine
	Ent &e = ents[(size_t)i]; float tx, ty; clutterCameraTarget(e, &tx, &ty);
	float fx = camX, fy = camY;
	csCamFree = true;
	if (sqrtf((fx - tx) * (fx - tx) + (fy - ty) * (fy - ty)) > 8.f) { for (float p = 0.f; p < 1.f; p += DT) { camX = fx + (tx - fx) * easeCubeInOut(p); camY = fy + (ty - fy) * easeCubeInOut(p); co_await waitFrame(); } }
	else co_await waitSeconds(0.2f);
	Audio::Play("event:/game/03_resort/forcefield_vanish", (float)ents[(size_t)i].x, (float)ents[(size_t)i].y);
	if (ents[(size_t)i].aux >= 0 && ents[(size_t)i].aux < (int)oshiroDoors.size()) oshiroDoors[(size_t)ents[(size_t)i].aux].sp.play("open");
	ents[(size_t)i].collidable = false;
	for (float p = 0.f; p < 0.4f; p += DT) { clutterCameraTarget(ents[(size_t)i], &camX, &camY); co_await waitFrame(); }
}
static void clutterDoorInstantUnlock(Ent &e) { e.visible = false; e.collidable = false; }

// ------------------------------------------------------------------ NPC03_Oshiro_Cluttter + CS03_OshiroClutter (the clutter rooms; actor "oshiroClutter", entity "clutterNpc")
// Not modelled: Level.ZoomTo's view zoom (durations kept), VertexLight. Pace() keeps the frame cost of every nested enumerator through sub().
std::shared_ptr<ClutterSt> clSt; static int clEnt = -1;
static Actor *clActor() { return actorFind("oshiroClutter"); }
static Coro clMoveTo(float tx, float ty) { co_await sub(npcMoveTo("oshiroClutter", tx, ty)); }
static Coro clPaceRight() { // PaceRight
	if (Actor *a = clActor()) { float dx = a->x - clSt->homeX, dy = a->y - clSt->homeY; if (sqrtf(dx * dx + dy * dy) > 8.f) Audio::Play("event:/char/oshiro/move_04_pace_right", a->x, a->y); }
	co_await sub(clMoveTo(clSt->homeX, clSt->homeY));
}
static Coro clPaceLeft() { // PaceLeft
	float lx = clSt->homeX - 20.f, ly = clSt->homeY;
	if (Actor *a = clActor()) { float dx = a->x - lx, dy = a->y - ly; if (sqrtf(dx * dx + dy * dy) > 8.f) Audio::Play("event:/char/oshiro/move_04_pace_left", a->x, a->y); }
	co_await sub(clMoveTo(lx, ly));
}
static Coro clPace() {
	for (;;) {
		if (clActor()) if (OshiroSt *s = oshiroOf("oshiroClutter")) s->w.start(); // Sprite.Wiggle()
		co_await sub(clPaceLeft());
		while (clSt->paceTimer < 2.266f) co_await waitFrame();
		clSt->paceTimer = 0.f;
		if (OshiroSt *s = oshiroOf("oshiroClutter")) s->w.start();
		co_await sub(clPaceRight());
		while (clSt->paceTimer < 2.266f) co_await waitFrame();
		clSt->paceTimer = 0.f;
	}
}
static void clSetMusic() { sessAudio.Music.SetEvent("event:/music/lvl3/clean"); sessAudio.Music.SetProgress(1); sessAudio.Apply(); }
static int clIndex = 0;
static Coro clCollapse() { if (Actor *a = clActor()) { Audio::Play("event:/char/oshiro/chat_collapse", a->x, a->y); a->spr.play("fall"); } co_await waitSeconds(0.5f); }
std::vector<std::function<Coro()>> clEvents() { std::vector<std::function<Coro()>> v; v.push_back(clCollapse); v.push_back(clPaceLeft); v.push_back(clPaceRight); return v; }
static Coro cs03OshiroClutter() {
	Player &p = player; int index = clIndex;
	p.setState(StDummy);
	int num = (index != 1 && index != 2) ? 1 : -1;
	Actor *o = clActor();
	if (num == -1) { co_await sub(csPlayerWalkToExact((int)(o ? o->x : (float)p.x) - 24)); p.facing = 1; if ((o = clActor())) o->facing = -1; }
	else { csSideStart(clPaceRight()); co_await sub(csPlayerWalkToExact((int)clSt->homeX + 24)); p.facing = -1; if ((o = clActor())) o->facing = 1; }
	if (index < 3) {
		{ Actor *oz = clActor(); co_await sub(csZoomTo((oz ? oz->x : 0.f) - camX, (oz ? oz->y : 0.f) + (clSt->sections < 2 ? -30.f : -15.f) - camY, 2.f, 0.5f)); } // Level.ZoomTo(oshiro.ZoomPoint, 2, 0.5)
		char key[40]; snprintf(key, sizeof key, "CH3_OSHIRO_CLUTTER%d", index);
		co_await sub(csSay(key, clEvents()));
		co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
		csSetFlag("oshiro_clutter_door_open");
		if (index == 0) clSetMusic();
		std::vector<int> doors; for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_CLUTTERDOOR && !ents[i].removed) doors.push_back((int)i);
		std::stable_sort(doors.begin(), doors.end(), [](int a, int b) { return ents[(size_t)a].y < ents[(size_t)b].y; }); // doors.Sort((a, b) => (int)(a.Y - b.Y))
		for (int d : doors) if (!clutterDoorLocked(ents[(size_t)d].d.flags)) co_await sub(clutterDoorUnlockRoutine(d));
	} else {
		const Room &r = map.rooms[curRoom];
		co_await sub(csCamTo((float)r.left(), (float)r.top(), 0.5f));
		co_await sub(csZoomTo(90.f, 60.f, 2.f, 0.5f)); // Level.ZoomTo
		co_await sub(csSay("CH3_OSHIRO_CLUTTER_ENDING"));
		if ((o = clActor())) { float x = o->x; co_await sub(clMoveTo(x, (float)r.top() - 32.f)); if ((o = clActor())) Audio::Play("event:/char/oshiro/move_05_09b_exit", o->x, o->y); }
		co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
	}
}
static void cs03OshiroClutterEnd(bool skipped) { // CS03_OshiroClutter.OnEnd
	int index = clIndex;
	csPlayerRelease(); player.setState(StNormal);
	if (Actor *o = clActor()) if (o->spr.currentId == "side") if (OshiroSt *s = oshiroOf("oshiroClutter")) oshiroPop(*o, *s, "idle", true);
	if (index < 3) {
		csSetFlag("oshiro_clutter_door_open");
		char fl[40]; snprintf(fl, sizeof fl, "oshiro_clutter_%d", index); csSetFlag(fl);
		if (index == 0 && skipped) clSetMusic();
		for (Ent &d : ents) if (d.type == E_CLUTTERDOOR && !d.removed && !clutterDoorLocked(d.d.flags)) clutterDoorInstantUnlock(d);
		if (skipped && index == 0) if (Actor *o = clActor()) o->spr.play("idle_ground");
	} else {
		csSetFlag("oshiro_clutter_finished");
		if (Actor *o = clActor()) o->dead = true; // Scene.Remove(oshiro)
		talkerRemove("oshiroClutter");
	}
	csCamRelease();
}
static Coro clTalkRoutine() { // TalkRoutine (the optional chat)
	int sec = clSt->sections;
	co_await sub(npcPlayerApproach("oshiroClutter", true, 24.f, (sec != 1 && sec != 2) ? 1 : -1));
	{ Actor *oz = clActor(); co_await sub(csZoomTo((oz ? oz->x : 0.f) - camX, (oz ? oz->y : 0.f) + (sec < 2 ? -30.f : -15.f) - camY, 2.f, 0.5f)); } // Level.ZoomTo(ZoomPoint, 2, 0.5)
	char key[40]; snprintf(key, sizeof key, "CH3_OSHIRO_CLUTTER%d_B", sec);
	std::vector<std::function<Coro()>> ev; ev.push_back([]() -> Coro { if (Actor *a = clActor()) { Audio::Play("event:/char/oshiro/chat_get_up", a->x, a->y); if (OshiroSt *s = oshiroOf("oshiroClutter")) oshiroPop(*a, *s, "idle", false); } co_await waitSeconds(0.25f); });
	co_await sub(csSay(key, ev));
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void clEndTalk(bool) { // EndTalkRoutine
	if (Actor *a = clActor()) if (OshiroSt *s = oshiroOf("oshiroClutter")) oshiroPop(*a, *s, "idle", false);
	csPlayerRelease(); player.setState(StNormal);
}
static void clOnTalk() { // NPC03_Oshiro_Cluttter.OnTalk
	clSt->talked = true;
	if (clSt->paceOn) { clSt->paceCo.cancel(); clSt->paceOn = false; } // paceRoutine.RemoveSelf()
	char fl[40]; snprintf(fl, sizeof fl, "oshiro_clutter_%d", clSt->sections);
	if (!csHasFlag(fl)) { clIndex = clSt->sections; csStart("CS03_OshiroClutter", cs03OshiroClutter(), cs03OshiroClutterEnd); return; }
	snprintf(fl, sizeof fl, "oshiro_clutter_optional_%d", clSt->sections); csSetFlag(fl);
	csStart("NPC03_Oshiro_Cluttter", clTalkRoutine(), clEndTalk);
	for (Talker &t : talkers) if (t.tag == "oshiroClutter") t.st.active = false; // Talker.Enabled = false
}
bool clutterTick() { // NPC03_Oshiro_Cluttter.Update (the Talker component ran first, in talkersUpdate)
	Actor *a = clActor(); if (!a || !clSt) return false;
	if (clSt->paceOn) { clSt->paceCo.update(); if (clSt->paceCo.finished) clSt->paceOn = false; }
	clSt->paceTimer += DT;
	if (clSt->sections == 3 && !clSt->inRoutine && !player.dead && (float)player.x < a->x + 32.f && (float)player.y <= a->y) { clSt->inRoutine = true; clOnTalk(); return true; } // OnTalk(entity); inRoutine = true
	if (clSt->sections == 0 && !clSt->talked) { // the music layers follow the distance to Oshiro
		if (!player.dead) {
			float dx = a->x - (float)(player.left() + player.right()) * 0.5f, dy = (a->y - 4.f) - (float)(player.top() + player.bottom()) * 0.5f, dist = sqrtf(dx * dx + dy * dy);
			float num = fminf(fmaxf((dist - 40.f) / (128.f - 40.f), 0.f), 1.f); // Calc.ClampedMap(distance, 40, 128)
			sessAudio.Music.Layer(1, num); sessAudio.Music.Layer(2, 1.f - num); sessAudio.Apply();
		} else { sessAudio.Music.Layer(1, 1.f); sessAudio.Music.Layer(2, 0.f); sessAudio.Apply(); }
	}
	return false;
}
void clutterRoom() { // NPC03_Oshiro_Cluttter ctor + Added
	clSt.reset(); clEnt = -1;
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_CLUTTERNPC) { clEnt = (int)i; break; }
	if (clEnt < 0) return;
	Ent &e = ents[(size_t)clEnt];
	if (csHasFlag("oshiro_clutter_finished")) return; // RemoveSelf
	clSt = std::make_shared<ClutterSt>();
	for (size_t k = 0; k + 1 < e.d.tiles.size(); k += 2) clSt->nodes.push_back({(float)(int16_t)e.d.tiles[k], (float)(int16_t)e.d.tiles[k + 1]});
	int sec = (csHasFlag("oshiro_clutter_cleared_0") ? 1 : 0) + (csHasFlag("oshiro_clutter_cleared_1") ? 1 : 0) + (csHasFlag("oshiro_clutter_cleared_2") ? 1 : 0);
	clSt->sections = sec;
	float x = (float)e.d.x, y = (float)e.d.y;
	if (sec > 0 && (size_t)sec <= clSt->nodes.size()) { x = clSt->nodes[(size_t)sec - 1].first; y = clSt->nodes[(size_t)sec - 1].second; }
	Actor &a = oshiroAdd("oshiroClutter", x, y, (sec == 0 || sec == 3) ? 1 : -1); a.spr.play("idle");
	clSt->homeX = x; clSt->homeY = y;
	if (sec == 0 && !csHasFlag("oshiro_clutter_0")) { clSt->paceCo.start(clPace()); clSt->paceOn = true; }
	if (sec == 0 && csHasFlag("oshiro_clutter_0") && !csHasFlag("oshiro_clutter_optional_0")) a.spr.play("idle_ground");
	char fl[40]; snprintf(fl, sizeof fl, "oshiro_clutter_optional_%d", sec);
	if (!(sec == 3 || csHasFlag(fl))) talkerAdd("oshiroClutter", -24, -8, 48, 8, clOnTalk);
}

// ------------------------------------------------------------------ NPC04_Granny + CS04_Granny (Golden Ridge: the old lady on the cliff; kind granny_04_cliffside = 13)
// Not modelled: Level.ZoomTo's view zoom (durations kept).
static bool g4Cutscene = false;
static Coro g4Laughs() { if (Actor *g = actorFind("granny04")) g->spr.play("laugh"); co_await waitSeconds(1.f); }
static Coro g4StopLaughing() { if (Actor *g = actorFind("granny04")) g->spr.play("idle"); co_await waitSeconds(0.25f); }
static Coro g4WaitABeat() { co_await waitSeconds(1.2f); }
static Coro g4ZoomIn() { co_await sub(csZoomTo(123.f, 116.f, 2.f, 0.5f)); } // Level.ZoomTo((123, 116), 2, 0.5)
static Coro g4MaddyTurnsAround() { co_await waitSeconds(0.2f); player.facing = -1; co_await waitSeconds(0.1f); }
static Coro g4MaddyApproaches() { if (Actor *g = actorFind("granny04")) co_await sub(csPlayerWalkTo(g->x - 20.f)); }
static Coro g4MaddyWalksPastGranny() { if (Actor *g = actorFind("granny04")) co_await sub(csPlayerWalkToExact((int)g->x + 30)); }
std::vector<std::function<Coro()>> g4Events() {
	std::vector<std::function<Coro()>> v; v.push_back(g4Laughs); v.push_back(g4StopLaughing); v.push_back(g4WaitABeat); v.push_back(g4ZoomIn);
	v.push_back(g4MaddyTurnsAround); v.push_back(g4MaddyApproaches); v.push_back(g4MaddyWalksPastGranny); return v;
}
static Coro cs04Granny() {
	Actor *g = actorFind("granny04"); player.setState(StDummy); player.forceCameraUpdate = true;
	co_await sub(csPlayerWalkTo((g ? g->x : (float)player.x) - 30.f));
	player.facing = 1;
	co_await sub(csSay("CH4_GRANNY_1", g4Events()));
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void cs04GrannyEnd(bool skipped) {
	Actor *g = actorFind("granny04");
	if (g) player.x = (int)g->x + 30; // player.X = granny.X + 30 (float: the port's X is integral)
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false;
	if (skipped) cameraTargetAt(player.x, player.y, &camX, &camY); // level.Camera.Position = player.CameraTarget
	if (g) g->spr.play("laugh");
	csSetFlag("granny_1");
}
static Coro g4Talk() { // NPC04_Granny.TalkRoutine
	if (Actor *g = actorFind("granny04")) g->spr.play("idle");
	player.forceCameraUpdate = true;
	co_await sub(npcPlayerApproachLeftSide("granny04", true, 20.f));
	{ Actor *gz = actorFind("granny04"); co_await sub(csZoomTo(((float)player.x + (gz ? gz->x : 0.f)) / 2.f - camX, 116.f, 2.f, 0.5f)); } // Level.ZoomTo(((player.X + X) / 2 - Camera.X, 116), 2, 0.5)
	co_await sub(csSay(csHasFlag("granny_2") ? "CH4_GRANNY_3" : "CH4_GRANNY_2"));
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void g4TalkEnd(bool) {
	if (!csHasFlag("granny_2")) csSetFlag("granny_2");
	else if (!csHasFlag("granny_3")) { csSetFlag("granny_3"); talkerRemove("granny04"); }
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false;
}
bool granny04Tick() { // NPC04_Granny.Update: the player passes X - 40 -> Scene.Add(new CS04_Granny); Hahaha.Enabled follows the laugh animation
	Actor *g = actorFind("granny04"); if (!g || player.dead) return false;
	if (!csHasFlag("granny_1") && !g4Cutscene && (float)player.x > g->x - 40.f) {
		g4Cutscene = true;
		csStart("CS04_Granny", cs04Granny(), cs04GrannyEnd);
		for (Talker &t : talkers) if (t.tag == "granny04") t.st.active = true; // Talker.Enabled = true
		return true;
	}
	return false;
}
void granny04Room() { // NPC04_Granny ctor + Added
	g4Cutscene = false;
	int n = firstEnt(E_CSNPC, 13); if (n < 0) return;
	float x = (float)ents[(size_t)n].x, y = (float)ents[(size_t)n].y;
	Actor &g = actorAdd("granny", x, y, "granny04"); g.facing = -1; g.depth = 1000; g.spr.play("idle");
	Haha &h = hahaAdd(x + 8.f, y - 4.f, "", false, 0.f, 0.f); h.setEnabled(false); hahaFollow.push_back({(int)hahas.size() - 1, "granny04"});
	if (csHasFlag("granny_1") && !csHasFlag("granny_2")) g.spr.play("laugh");
	if (!csHasFlag("granny_3")) {
		Talker &t = talkerAdd("granny04", -20, -16, 40, 16, [] { csStart("NPC04_Granny", g4Talk(), g4TalkEnd); });
		if (!csHasFlag("granny_1")) t.st.active = false;
	}
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCh3Ch4Hooks() {
	csAddInteract("ch3_diary", [](Ent &) { csStart("CS03_Diary", cs03Diary(), cs03DiaryEnd); }, false);
	csAddInteract("ch3_guestbook", [](Ent &) { csStart("CS03_Guestbook", cs03Guestbook(), cs03GuestbookEnd); }, false);
	csAddInteract("ch3_memo", [](Ent &) { csStart("CS03_Memo", cs03Memo(), cs03MemoEnd); }, false);
	csAddRoomHook(lobbyRoom);
	csAddPreHook(hallwayTick);
	csAddRoomHook(hallwayRoom);
	csAddPreHook(theoEscTick);
	csAddRoomHook(theoEscRoom);
	csAddPreHook(ventsTick);
	csAddRoomHook(ventsRoom);
	csAddPreHook(breakdownTick);
	csAddRoomHook(breakdownRoom);
	csAddRoomHook(suiteRoom);
	csAddRoomHook(roofRoom);
	csAddPreHook(clutterTick);
	csAddRoomHook(clutterRoom);
	csAddPreHook(granny04Tick);
	csAddRoomHook(granny04Room);
}
