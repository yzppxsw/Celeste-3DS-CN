// cutscenes/ch5.cpp - cutscenes: Mirror Temple (CS05_*, NPC05_*, CS04_MirrorPortal).
// See CUTSCENES.md for the framework (cutscenes/runtime.cpp). Included after objects.cpp.
#include "game_internal.h"

// ------------------------------------------------------------------ NPC05_Theo_Entrance + CS05_Entrance (theo waits at the temple entrance; kind theo_05_entrance = 30)
// Not modelled: SpotlightWipe.FocusPoint (the level-entry wipe is not drawn), nothing else (the Theo sprite sounds and the VertexLight are on the actor: runtime.cpp).
static float entPlayerMoveX = 0.f, entPlayerMoveY = 0.f;
static Coro entMaddyTurnsRight() { player.facing = 1; co_return; }
static Coro entTheoTurns() { if (Actor *t = actorFind("theoEntrance")) t->facing = -t->facing; co_return; }
static Coro entTheoLeaves() { if (Actor *t = actorFind("theoEntrance")) co_await sub(npcMoveTo("theoEntrance", (float)map.rooms[curRoom].right() + 32.f, t->y, false, 0, false, true, 48.f, "walk", "idle")); }
std::vector<std::function<Coro()>> entEvents() { std::vector<std::function<Coro()>> v; v.push_back(entMaddyTurnsRight); v.push_back(entTheoTurns); v.push_back(entTheoLeaves); return v; }
static Coro cs05Entrance() {
	Player &p = player; Actor *t = actorFind("theoEntrance");
	p.setState(StDummy);
	if (t) p.x = (int)(t->x - 32.f);
	entPlayerMoveX = t ? t->x - 32.f : (float)p.x; entPlayerMoveY = (float)p.y;
	p.facing = -1;
	co_await waitSeconds(2.f);
	p.facing = 1;
	co_await waitSeconds(0.3f);
	if (t) co_await sub(npcMoveTo("theoEntrance", t->x + 48.f, t->y, false, 0, false, true, 48.f, "walk", "idle"));
	co_await sub(csSay("ch5_entrance", entEvents()));
}
static void cs05EntranceEnd(bool) {
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false;
	player.x = (int)entPlayerMoveX; player.y = (int)entPlayerMoveY; player.facing = 1;
	if (Actor *t = actorFind("theoEntrance")) t->dead = true; // Scene.Remove(theo)
	csSetFlag("entrance");
}
void theoEntranceRoom() { // NPC05_Theo_Entrance ctor + Added
	int n = firstEnt(E_CSNPC, 30); if (n < 0) return;
	if (csHasFlag("entrance")) return; // RemoveSelf
	Actor &t = actorAdd("theo", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, "theoEntrance"); t.spr.play("idle"); t.depth = 1000;
	csStart("CS05_Entrance", cs05Entrance(), cs05EntranceEnd);
}

// ------------------------------------------------------------------ NPC05_Theo_Mirror + CS05_TheoInMirror (theo seen in the mirror; kind theo_05_inmirror = 14)
// Theo is Visible = false (only his MirrorReflection shows him): nothing is drawn, the scene's logic and timings are the original.
static bool theoMirrorStarted = false; static int theoMirrorFinalX = 0;
static Coro cs05TheoInMirror() {
	Player &p = player; Actor *t = actorFind("theoMirror");
	p.setState(StDummy);
	co_await sub(csPlayerWalkTo((t ? t->x : (float)p.x) - 16.f));
	co_await waitSeconds(0.5f);
	if ((t = actorFind("theoMirror"))) t->facing = -1;
	co_await waitSeconds(0.25f);
	co_await sub(csSay("ch5_theo_mirror"));
	if ((t = actorFind("theoMirror"))) csSideStart(npcMoveTo("theoMirror", t->x + 64.f, t->y, false, 0, false, true, 48.f, "walk", "idle"));
	co_await waitSeconds(0.4f);
	co_await sub(csPlayerWalkToExact(theoMirrorFinalX));
}
static void cs05TheoInMirrorEnd(bool) {
	csPlayerRelease(); player.setState(StNormal);
	player.x = theoMirrorFinalX; player.moveV(200.f, false); player.spdX = player.spdY = 0.f;
	if (Actor *t = actorFind("theoMirror")) t->dead = true;
	csSetFlag("theoInMirror");
}
bool theoMirrorTick() { // NPC05_Theo_Mirror.Update
	Actor *t = actorFind("theoMirror"); if (!t || theoMirrorStarted || player.dead) return false;
	if ((float)player.x > t->x - 64.f) { theoMirrorStarted = true; theoMirrorFinalX = (int)t->x + 24; csStart("CS05_TheoInMirror", cs05TheoInMirror(), cs05TheoInMirrorEnd); return true; }
	return false;
}
void theoMirrorRoom() {
	theoMirrorStarted = false;
	int n = firstEnt(E_CSNPC, 14); if (n < 0) return;
	if (csHasFlag("theoInMirror")) return;
	Actor &t = actorAdd("theo", (float)ents[(size_t)n].x, (float)ents[(size_t)n].y, "theoMirror"); t.spr.play("idle"); t.visible = false; t.facing = 1;
}

// ------------------------------------------------------------------ TheoPhone + CS05_TheoPhone (InteractTrigger "ch5_theo_phone")
float phonePlayerTarget = 0.f;
static Coro tpWalkToPhone() {
	co_await waitSeconds(0.25f);
	co_await sub(csPlayerWalkToExact((int)phonePlayerTarget));
	player.facing = -1;
	co_await waitSeconds(0.5f);
	player.csPlay("duck");
	co_await waitSeconds(0.5f);
}
static Coro tpStandBackUp() {
	if (Actor *p = actorFind("theoPhone")) p->dead = true; // RemovePhone
	co_await waitSeconds(0.6f);
	player.csPlay("idle");
	co_await waitSeconds(0.2f);
}
static Coro cs05TheoPhone() {
	Player &p = player;
	p.setState(StDummy);
	if ((float)p.x != phonePlayerTarget) p.facing = (int)sgn(phonePlayerTarget - (float)p.x);
	co_await waitSeconds(0.5f);
	co_await sub(csZoomTo(80.f, 60.f, 2.f, 0.5f)); // Level.ZoomTo
	std::vector<std::function<Coro()>> ev; ev.push_back(tpWalkToPhone); ev.push_back(tpStandBackUp);
	co_await sub(csSay("CH5_PHONE", ev));
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void cs05TheoPhoneEnd(bool) { if (Actor *p = actorFind("theoPhone")) p->dead = true; player.csAuto(); player.setState(StNormal); }

// ------------------------------------------------------------------ NPC05_Badeline + CS05_Badeline (the shadow that keeps its distance; kind evil_05 = 18, rooms c-00 / c-01)
// TempleFall (state 20) and the TransitionListener fade are ported.
std::shared_ptr<EvilSt> evilSt;
static Coro evilMoveToNodeRoutine(int index, bool chatMove) { // MoveToNode: a 0.5 s CubeInOut tween of the shadow
	Actor *s = bdActor(); if (!s || !evilSt || index >= (int)evilSt->nodes.size()) co_return;
	if (chatMove) Audio::Play("event:/char/badeline/temple_move_chats", s->x, s->y); else Audio::Play("event:/char/badeline/temple_move_first", s->x, s->y);
	float sx = s->x, sy = s->y, ex = evilSt->nodes[(size_t)index].first, ey = evilSt->nodes[(size_t)index].second;
	for (float t = 0.f; t < 0.5f;) { t += DT; float e = easeCubeInOut(fminf(t / 0.5f, 1.f)); if (!(s = bdActor())) co_return; s->x = sx + (ex - sx) * e; s->y = sy + (ey - sy) * e;
		if (sceneOnInterval(0.03f)) pEmitN(PS_FG, PT_BadelineOldsite_P_Vanish, 2, s->x, s->y - 6.f, 2.f, 2.f); // ParticlesFG.Emit(P_Vanish, 2, shadow.Position + (0, -6), One * 2)
		if (e >= 0.1f && e <= 0.9f && sceneOnInterval(0.05f)) csTrail(*s, 0xFF0000FFu, 0.5f); // TrailManager.Add(shadow, Color.Red, 0.5)
		co_await waitFrame(); }
}
static void evilMoveToNode(int index, bool chatMove) { csSideStart(evilMoveToNodeRoutine(index, chatMove), true); }
static int evilIndex = 0; static bool evilCsMoved = false;
static Coro evilBadelineLeaves() {
	co_await waitSeconds(0.1f);
	evilCsMoved = true;
	evilMoveToNode(evilIndex, true);
	co_await waitSeconds(0.5f);
	player.csPlay("tiredStill");
	co_await waitSeconds(0.5f);
	player.csPlay("idle");
	co_await waitSeconds(0.6f);
}
static Coro cs05Badeline() {
	Player &p = player; int index = evilIndex; evilCsMoved = false;
	p.setState(StDummy);
	co_await waitSeconds(0.25f);
	if (index == 3) { p.csPlay("tired"); co_await waitSeconds(0.2f); }
	while (!p.onGroundAt(p.x, p.y)) co_await waitFrame();
	{ Actor *bz = bdActor(); float bcx = bz ? bz->x : 0.f, bcy = bz ? bz->y - 4.f : 0.f, pcx = (float)(p.left() + p.right()) * 0.5f, pcy = (float)(p.top() + p.bottom()) * 0.5f; co_await sub(csZoomTo((bcx + pcx) * 0.5f - camX, (bcy + pcy) * 0.5f - camY - 12.f, 2.f, 0.5f)); } // Level.ZoomTo(((badeline.Center + player.Center) / 2 - Camera.Position + (0, -12)), 2, 0.5)
	char key[40]; snprintf(key, sizeof key, "ch5_shadow_maddy_%d", index);
	std::vector<std::function<Coro()>> ev; ev.push_back(evilBadelineLeaves);
	co_await sub(csSay(key, ev));
	if (!evilCsMoved) evilMoveToNode(index, true);
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void cs05BadelineEnd(bool) {
	if (Actor *s = bdActor()) if (evilSt && evilIndex < (int)evilSt->nodes.size()) { s->x = evilSt->nodes[(size_t)evilIndex].first; s->y = evilSt->nodes[(size_t)evilIndex].second; } // SnapToNode
	player.csAuto(); csPlayerRelease(); player.setState(StNormal);
	char fl[24]; snprintf(fl, sizeof fl, "badeline_%d", evilIndex); csSetFlag(fl);
}
void evilOnOut(float f) { // NPC05_Badeline TransitionListener.OnOut: shadow.Hair.Alpha = 1 - Min(1, f * 2); Sprite.Color = White * Alpha; Light.Alpha = Alpha
	if (!evilSt) return; Actor *s = bdActor(); if (!s) return;
	s->alpha = 1.f - fminf(1.f, f * 2.f); s->lgA = s->alpha;
}
static Coro evilFirstScene() { // NPC05_Badeline.FirstScene (room c-00)
	if (Actor *s = bdActor()) { s->facing = -1; }
	bdf.speed = 150.f;
	const Room &r = map.rooms[curRoom]; float ex = 0.f, ey = 0.f; int en = firstEnt(E_CSNPC, 18); if (en >= 0) { ex = (float)ents[(size_t)en].x; ey = (float)ents[(size_t)en].y; }
	bool fallen = false, music = false;
	for (;;) {
		if (!bdActor()) co_return;
		if (!player.dead) {
			if ((float)player.y > (float)(r.top() + 180) && !player.onGroundAt(player.x, player.y) && !fallen) { fallen = true; player.setState(StTempleFall); } // StateMachine.State = 20
			if (fallen && !music && player.onGroundAt(player.x, player.y)) { sessAudio.Music.SetEvent("event:/music/lvl5/middle_temple"); sessAudio.Apply(); music = true; }
			if ((float)player.x > ex - 64.f && (float)player.y > ey - 32.f) break;
		}
		co_await waitFrame();
	}
	evilMoveToNode(0, false);
	for (;;) {
		Actor *s = bdActor(); if (!s) co_return;
		if (!(s->x < (float)(r.right() + 8))) break;
		co_await waitFrame();
		if (!(s = bdActor())) co_return;
		if ((float)player.x > s->x - 24.f) s->x = (float)player.x + 24.f;
	}
	if (Actor *s = bdActor()) s->dead = true;
}
static Coro evilSecondScene(int startIndex) { // NPC05_Badeline.SecondScene (room c-01)
	if (Actor *s = bdActor()) s->facing = -1;
	bdf.speed = 300.f; bdf.accel = 400.f;
	co_await waitSeconds(0.1f);
	int index = startIndex;
	while (index < (int)evilSt->nodes.size()) {
		for (;;) {
			Actor *s = bdActor(); if (!s) co_return;
			float dx = (float)player.x - s->x, dy = (float)player.y - s->y;
			if (!player.dead && sqrtf(dx * dx + dy * dy) <= 70.f) break; // (the original loops while the distance exceeds 70)
			co_await waitFrame();
		}
		char fl[24]; snprintf(fl, sizeof fl, "badeline_%d", index);
		if (index < 4 && !csHasFlag(fl)) {
			while (csRunning) co_await waitFrame();
			evilIndex = index; csStart("CS05_Badeline", cs05Badeline(), cs05BadelineEnd);
			co_await waitFrame();
			while (csRunning) co_await waitFrame();
			index++;
		}
	}
	if (Actor *s = bdActor()) s->dead = true;
}
void evilRoom() { // NPC05_Badeline ctor + Awake
	evilSt.reset();
	int n = firstEnt(E_CSNPC, 18); if (n < 0) return;
	const Ent &e = ents[(size_t)n]; const std::string &rn = map.rooms[curRoom].name;
	evilSt = std::make_shared<EvilSt>();
	for (size_t k = 0; k + 1 < e.d.tiles.size(); k += 2) evilSt->nodes.push_back({(float)(int16_t)e.d.tiles[k], (float)(int16_t)e.d.tiles[k + 1]});
	float x = (float)e.x, y = (float)e.y;
	if (rn == "c-00") {
		if (lvlVisited.count("c-01")) return; // GetLevelFlag("c-01"): RemoveSelf
		bdCreate(x, y); if (Actor *s = bdActor()) s->depth = -1000000;
		csSideStart(evilFirstScene(), true);
	} else if (rn == "c-01") {
		if (lvlVisited.count("c-01b")) return;
		int i = 0; for (; i < 4; i++) { char fl[24]; snprintf(fl, sizeof fl, "badeline_%d", i); if (!csHasFlag(fl)) break; }
		if (i >= 4) return;
		if (i > 0 && (size_t)i <= evilSt->nodes.size()) { x = evilSt->nodes[(size_t)i - 1].first; y = evilSt->nodes[(size_t)i - 1].second; }
		bdCreate(x, y); if (Actor *s = bdActor()) s->depth = -1000000;
		csSideStart(evilSecondScene(i), true);
	}
}

// ------------------------------------------------------------------ CS05_SeeTheo (EventTrigger / InteractTrigger "ch5_see_theo", "ch5_see_theo_b": Theo in the crystal)
// Not modelled: Level.ZoomTo's view zoom (durations kept).
int seeTheoIndex = 0; static bool seeTheoBrightenOn = false, seeTheoBrightenDone = true;
static Coro seeTheoZoomIn() { int ci = firstCrystal(); float tx = 0.f, ty = 0.f; if (ci >= 0) { tx = thd[(size_t)ents[(size_t)ci].aux].px; ty = thd[(size_t)ents[(size_t)ci].aux].py; } co_await sub(csZoomTo(((float)player.x + tx) * 0.5f - camX, ((float)player.y + ty) * 0.5f - camY - 20.f, 2.f, 0.5f)); }
static Coro seeTheoTurnsAround() { co_await waitSeconds(0.3f); player.facing = -1; co_await waitSeconds(0.1f); }
static Coro seeTheoWaitABit() { co_await waitSeconds(1.f); }
static Coro seeTheoBrighten() { // Brighten: zoom back, then the room's darkness eases to DarkRoomAlpha 0.3
	co_await sub(csZoomBack(0.5f));
	co_await waitSeconds(0.3f);
	darkRoomAlpha = 0.3f; float darkness = darkRoomAlpha;
	while (lightAlpha != darkness) { lightAlpha = approach(lightAlpha, darkness, DT * 0.5f); co_await waitFrame(); }
	seeTheoBrightenDone = true;
}
static Coro seeTheoBackAndBrighten() {
	co_await waitSeconds(0.1f);
	seeTheoBrightenDone = false; csSideStart(seeTheoBrighten(), true); seeTheoBrightenOn = true; // Add(coroutine)
	co_await waitSeconds(0.2f);
	player.facing = 1;
	co_await waitSeconds(0.1f);
	while (!seeTheoBrightenDone) co_await waitFrame(); // while (coroutine.Active) yield
}
static Coro cs05SeeTheo() {
	Player &p = player; int index = seeTheoIndex;
	while (!p.onGroundAt(p.x, p.y)) co_await waitFrame();
	p.setState(StDummy);
	co_await waitSeconds(0.25f);
	int ci = firstCrystal();
	if (ci >= 0) { float tx = thd[(size_t)ents[(size_t)ci].aux].px; if (sgn((float)p.x - tx) != 0) p.facing = (int)sgn(tx - (float)p.x); }
	co_await waitSeconds(0.25f);
	if (index == 0) {
		std::vector<std::function<Coro()>> ev; ev.push_back(seeTheoZoomIn); ev.push_back(seeTheoTurnsAround); ev.push_back(seeTheoWaitABit); ev.push_back(seeTheoBackAndBrighten);
		co_await sub(csSay("ch5_see_theo", ev));
	} else if (index == 1) co_await sub(csSay("ch5_see_theo_b"));
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void cs05SeeTheoEnd(bool) {
	csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false; player.csAuto();
	darkRoomAlpha = 0.3f; lightAlpha = darkRoomAlpha;
	csSetFlag("seeTheoInCrystal");
}

// ------------------------------------------------------------------ CS05_Reflection1 (the first mirror reflection: Madeline falls to her knees)
static Coro refl1FallsToKnees() { co_await waitSeconds(0.2f); player.csPlay("tired"); co_await waitSeconds(0.2f); co_await sub(csZoomTo(90.f, 116.f, 2.f, 0.5f)); co_await waitSeconds(0.2f); }
static Coro refl1StopsPanicking() { co_await waitSeconds(0.8f); player.csPlay("tiredStill"); co_await waitSeconds(0.4f); }
static Coro refl1GetsUp() { player.csAuto(); player.csPlay("idle"); co_return; }
Coro cs05Reflection1() {
	Player &p = player;
	p.setState(StDummy); p.forceCameraUpdate = true;
	float mx = (float)p.x; for (const Ent &e : ents) if (e.type == E_TEMPLEMIRROR && !e.removed) { mx = (float)e.x + (float)e.w / 2.f; break; }
	co_await sub(csPlayerWalkTo(mx + 8.f));
	co_await waitSeconds(0.2f);
	p.facing = -1;
	co_await waitSeconds(0.3f);
	if (!p.dead) { std::vector<std::function<Coro()>> ev; ev.push_back(refl1FallsToKnees); ev.push_back(refl1StopsPanicking); ev.push_back(refl1GetsUp); co_await sub(csSay("ch5_reflection", ev)); }
	else co_await waitSeconds(100.f);
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
void cs05Reflection1End(bool) { player.csAuto(); csPlayerRelease(); player.setState(StNormal); player.forceCameraUpdate = false; csSetFlag("reflection"); }

// ------------------------------------------------------------------ CS05_SaveTheo (EventTrigger "ch5_found_theo": Madeline dashes up into the frozen crystal)
// The dash is scripted through the forced input (MInput.Disabled + Input.MoveY = -1 / OverrideDashDirection up). Not modelled: Level.ZoomTo's view zoom, rumble, the Player re-add at OnEnd.
static float saveTheoEndX = 0.f, saveTheoEndY = 0.f;
static Coro saveTheoTryToBreak() {
	Player &p = player; int ci = firstCrystal(), pi = firstPedestal();
	if (pi >= 0) ents[(size_t)pi].collidable = true; // TheoCrystalPedestal.Collidable = true
	float tx = ci >= 0 ? thd[(size_t)ents[(size_t)ci].aux].px : (float)p.x;
	co_await sub(csPlayerWalkTo(tx));
	co_await waitSeconds(0.1f);
	co_await sub(csZoomTo(160.f, 90.f, 2.f, 0.5f)); // Level.ZoomTo
	p.csPlay("lookUp");
	co_await waitSeconds(1.f);
	bool wasDashAssistOn = assists().DashAssist != 0; assists().DashAssist = 0; // wasDashAssistOn = Assists.DashAssist; Assists.DashAssist = false
	csForceInputOn = true; csForceInput = Input(); csForceInput.up = true; // MInput.Disabled; OverrideDashDirection = (0, -1)
	p.setState(StNormal); p.dashes = 1;
	{ int st = p.startDash(); p.setState(st); }
	p.dashes = 0;
	co_await waitSeconds(0.1f);
	while (!p.onGroundAt(p.x, p.y) || p.spdY < 0.f) { p.dashes = 0; co_await waitFrame(); }
	csForceInputOn = false;
	assists().DashAssist = wasDashAssistOn ? 1 : 0; // OnEnd: Assists.DashAssist = wasDashAssistOn
	p.setState(StDummy);
	p.csAuto();
	co_await sub(csPlayerWalkToExact((int)saveTheoEndX, true));
	co_await waitSeconds(1.5f);
}
static Coro cs05SaveTheo() {
	Player &p = player;
	p.setState(StDummy); p.forceCameraUpdate = true;
	sessAudio.Music.Layer(6, 0.f); sessAudio.Apply();
	int ci = firstCrystal(); float tx = ci >= 0 ? thd[(size_t)ents[(size_t)ci].aux].px : (float)p.x;
	co_await sub(csPlayerWalkTo(tx - 18.f));
	p.facing = 1;
	std::vector<std::function<Coro()>> ev; ev.push_back(saveTheoTryToBreak);
	co_await sub(csSay("ch5_found_theo", ev));
	co_await waitSeconds(0.25f);
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
}
static void cs05SaveTheoEnd(bool) {
	Player &p = player; csForceInputOn = false; csResetZoom(); // level.ResetZoom()
	p.x = (int)saveTheoEndX; p.y = (int)saveTheoEndY; p.remX = p.remY = 0.f; p.spdX = p.spdY = 0.f;
	csPlayerRelease(); p.setState(StNormal); p.csAuto();
	while (!p.onGroundAt(p.x, p.y)) p.moveV(1.f, true);
	cameraTargetAt(p.x, p.y, &camX, &camY); csCamRelease();
	csSetFlag("foundTheoInCrystal");
	sessAudio.Music.Layer(6, 1.f); sessAudio.Apply();
	p.facing = 1;
	int pi = firstPedestal(), ci = firstCrystal();
	if (pi >= 0) { ents[(size_t)pi].collidable = false; ents[(size_t)pi].flag = true; } // Collidable = false; DroppedTheo = true
	if (ci >= 0) { TheoData &t = thd[(size_t)ents[(size_t)ci].aux]; t.pedestal = false; t.speed = v2(0.f, 0.f); while (!theoOnGroundAt(t.px, t.py)) theoMoveV(ci, 1.f, false); }
}

// ------------------------------------------------------------------ CS04_MirrorPortal (the temple mirror: Madeline steps into the portal)
// Not modelled: Level.ZoomTo(3, 12 s) / ZoomBack (view zoom), ForceStrongWindHair, the portal's debris / distortion render, Glitch / ScreenPadding, ColorGrade "templevoid", Leader strawberries.
static float mpFade = 0.f, mpTarget = 0.f; static bool mpOn = false, mpEnded = false;
void mpTick() { if (!mpOn) return; mpFade = approach(mpFade, mpTarget, DT * 0.5f); if (mpTarget <= 0.f && mpFade <= 0.f && mpEnded) mpOn = false; } // Fader.Update
void mpHud() { // Fader.Render: a black rectangle over the screen with the player drawn above it while airborne
	if (!mpOn) return;
	if (mpFade > 0.f) rect(0.f, 0.f, (float)VIEW_W, (float)VIEW_H, 0x00000000u | (uint32_t)(fminf(mpFade, 1.f) * 255.f));
	if (!player.dead && !player.onGroundAt(player.x, player.y + 1)) player.render(floorf(camX), floorf(camY));
}
static int mpPortal = -1;
static Coro mpCenterCamera() {
	float tx = (float)ents[(size_t)mpPortal].x - 160.f, ty = (float)ents[(size_t)mpPortal].y - 90.f; csCamFree = true;
	for (;;) { float dx = camX - tx, dy = camY - ty; if (sqrtf(dx * dx + dy * dy) <= 1.f) break; float k = 1.f - (float)pow(0.009999999776482582, (double)DT); camX += (tx - camX) * k; camY += (ty - camY) * k; co_await waitFrame(); }
}
static Coro mpMusicFadeOutBSide() { for (float p = 1.f; p > 0.f; p -= DT) { Audio::SetMusicParam("fade", p); co_await waitFrame(); } Audio::SetMusicParam("fade", 0.f); }
  // entities/render_special_blocks.cpp
static Coro mpActivateRoutine() { for (;;) { mpSwirlStep(); lightAlpha = approach(lightAlpha, 0.2f, DT * 0.25f); co_await waitFrame(); } } // TempleMirrorPortal.ActivateRoutine (the lighting fall; its debris / distortion render is not drawn)
float mpDistortionFade = 1.f;
static Coro cs04MirrorPortal() {
	Player &p = player; float px = (float)ents[(size_t)mpPortal].x, py = (float)ents[(size_t)mpPortal].y;
	p.setState(StDummy); p.dashes = 1;
	bool aSide = mapNames[mapIndex][1] == '-';
	mpOn = true; mpFade = 0.f; mpTarget = 0.f; mpEnded = false; mpDistortionFade = 1.f; mpSwirlReset();
	if (aSide) Audio::SetMusic(nullptr); else csSideStart(mpMusicFadeOutBSide());
	Audio::Play("event:/music/lvl5/mirror_cutscene", px, py);
	csSideStart(mpCenterCamera());
	co_await sub(csPlayerWalkToExact((int)px));
	co_await waitSeconds(0.25f);
	co_await sub(csPlayerWalkToExact((int)px - 16));
	co_await waitSeconds(0.5f);
	co_await sub(csPlayerWalkToExact((int)px + 16));
	co_await waitSeconds(0.25f);
	p.facing = -1;
	co_await waitSeconds(0.25f);
	co_await sub(csPlayerWalkToExact((int)px));
	co_await waitSeconds(0.1f);
	p.csPlay("lookUp");
	co_await waitSeconds(1.f);
	p.csAuto();
	csSideStart(mpActivateRoutine(), true); // portal.Activate()
	csSideStart(csZoomTo(160.f, 90.f, 3.f, 12.f)); // Add(new Coroutine(level.ZoomTo((160, 90), 3, 12)))
	co_await waitSeconds(0.25f);
	co_await sub(csPlayerWalkToExact(p.x + 12, true));
	co_await waitSeconds(0.5f);
	p.facing = 1; p.csPlay("runWind"); p.dummyGravity = false;
	p.csSpr.rate = 1.f;
	while (p.csSpr.rate > 0.f) { p.moveH(p.csSpr.rate * 10.f * DT); p.moveV((0.f - (1.f - p.csSpr.rate)) * 6.f * DT, true); p.csSpr.rate -= DT * 0.15f; co_await waitFrame(); }
	co_await waitSeconds(0.5f);
	p.csPlay("fallFast"); p.csSpr.rate = 1.f;
	float tx = px, ty = py + 8.f, fx = (float)p.x + p.remX, fy = (float)p.y + p.remY;
	for (float t = 0.f; t < 1.f; t += DT * 2.f) { float e = easeSineInOut(t); float nx = fx + (tx - fx) * e, ny = fy + (ty - fy) * e; p.x = (int)lrintf(nx); p.remX = nx - (float)p.x; p.y = (int)lrintf(ny); p.remY = ny - (float)p.y; co_await waitFrame(); }
	mpTarget = 1.f;
	co_await waitSeconds(2.f);
	p.csPlay("sleep");
	co_await waitSeconds(1.f);
	co_await sub(csZoomBack(1.f)); // level.ZoomBack(1)
	if (aSide) { sessColorGrade = "templevoid"; for (float t = 0.f; t < 1.f; t += DT) { glitchValue = t * 0.05f; co_await waitFrame(); } } // Session.ColorGrade = "templevoid" (the grade fades in through Level.Update), Glitch.Value = p * 0.05; ScreenPadding = 32 * p: not modelled
	while ((mpDistortionFade -= DT * 2.f) > 0.f) co_await waitFrame();
}
static void cs04MirrorPortalEnd(bool skipped) { // CS04_MirrorPortal.OnEnd (the original runs it at the end of the frame)
	if (!skipped) { mpTarget = 0.f; mpEnded = true; } else { mpOn = false; mpFade = 0.f; }
	heldKeys.clear();
	bool aSide = mapNames[mapIndex][1] == '-';
	const char *target = aSide ? "void" : "c-00";
	int from = curRoom, to = -1;
	for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == target) to = (int)i;
	if (to >= 0) {
		int px = map.rooms[from].left(), py = map.rooms[from].top();
		curRoom = to;
		int sx = 0, sy = 0; nearestSpawn(map.rooms[to], px, py, &sx, &sy);
		enterRoom(to, true);
		player.spawn(sx, sy); respawnX = sx; respawnY = sy;
		sessDreaming = true;
		if (aSide) { player.setState(StDummy); player.csPlay("asleep"); player.facing = 1; player.dummyGravity = false; player.dummyAutoAnimate = false; } // IntroTypes.TempleMirrorVoid: StartTempleMirrorVoidSleep
		else { player.setState(StIntroWake); player.introTimer = 189; Audio::SetMusicParam("fade", 1.f); }
		cameraTargetAt(player.x, player.y, &camX, &camY);
		camY -= 8;
	}
	csCamRelease();
}
void mirrorPortalStart(int i) { mpPortal = i; csStart("CS04_MirrorPortal", cs04MirrorPortal(), cs04MirrorPortalEnd); } // TempleMirrorPortal.OnPlayer: Scene.Add(new CS04_MirrorPortal(player, this))

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCh5Hooks() {
	csAddRoomHook(theoEntranceRoom);
	csAddPreHook(theoMirrorTick);
	csAddRoomHook(theoMirrorRoom);
	csAddInteract("ch5_theo_phone", [](Ent &e) { phonePlayerTarget = (float)e.x + (float)e.w / 2.f; csStart("CS05_TheoPhone", cs05TheoPhone(), cs05TheoPhoneEnd); }, true,
	[](Ent &e) { // InteractTrigger.Added: scene.Add(new TheoPhone(Position + (Width / 2 - 8, Height - 1)))
		static int ph = -2; if (ph == -2) ph = findSub("characters/theo/phone");
		Actor &a = actorAdd("", (float)e.x + (float)e.w / 2.f - 8.f, (float)e.y + (float)e.h - 1.f, "theoPhone"); a.lgC = 0x7CFC00FFu; a.lgY = 0.f; a.lgS = 8.f; a.lgE = 16.f; /* TheoPhone: VertexLight(LawnGreen, 1, 8, 16), blinking */ a.img = ph; a.imgJx = 0.5f; a.imgJy = 1.f; a.depth = 0;
	});
	csAddRoomHook(evilRoom);
	csAddEvent("ch5_see_theo", [](Ent &) { if (csRunning || csHasFlag("seeTheoInCrystal")) return; seeTheoIndex = 0; csStart("CS05_SeeTheo", cs05SeeTheo(), cs05SeeTheoEnd); });
	csAddInteract("ch5_see_theo", [](Ent &) { seeTheoIndex = 0; csStart("CS05_SeeTheo", cs05SeeTheo(), cs05SeeTheoEnd); }, true);
	csAddInteract("ch5_see_theo_b", [](Ent &) { seeTheoIndex = 1; csStart("CS05_SeeTheo", cs05SeeTheo(), cs05SeeTheoEnd); }, true);
	csAddEvent("ch5_mirror_reflection", [](Ent &) { if (csRunning || csHasFlag("reflection")) return; csStart("CS05_Reflection1", cs05Reflection1(), cs05Reflection1End); });
	csAddInteract("ch5_mirror_reflection", [](Ent &) { csStart("CS05_Reflection1", cs05Reflection1(), cs05Reflection1End); }, true);
	csAddEvent("ch5_found_theo", [](Ent &) {
	if (csRunning || csHasFlag("foundTheoInCrystal")) return;
	int ci = firstCrystal();
	if (ci >= 0) { TheoData &t = thd[(size_t)ents[(size_t)ci].aux]; saveTheoEndX = t.px - 24.f; saveTheoEndY = t.py; } // playerEndPosition = theo.Position + (-24, 0)
	csStart("CS05_SaveTheo", cs05SaveTheo(), cs05SaveTheoEnd);
	});
	csHudHooks.push_back(mpHud); csTickHooks.push_back(mpTick);
}
