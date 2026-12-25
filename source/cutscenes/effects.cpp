// cutscenes/effects.cpp - per-frame effect state of the scenes that the port keeps as plain values: Distort.Anxiety / AnxietyOrigin (the CPU pass is distort.cpp).
// CS03_OshiroRooftop.Update: Distort.Anxiety = anxiety + anxiety * anxietyFlicker (anxietyFlicker = -0.2 + Random(0.4) every 0.05 s); at its end Anxiety = anxiety = flicker = 0.
// CS04_Gondola.Update / GondolaDarkness.Update: AnxietyOrigin (0.5, 0.5); Distort.Anxiety = anxiety * 0.2 + anxietyStutter * anxiety (anxietyStutter = Random(0.1) every 0.05 s); GondolaDarkness resets it to 0.
// BadelineAutoAnimator (BadelineDummy.AutoAnimator): while a Textbox shows the "badeline" portrait, scoff -> sprite "laugh"; yell / freakA / freakB / freakC -> "angry" (+ a pop wiggle (0.5, 4): scale 1 + 0.25 * f);
// afterwards the sprite returns to the animation it had (null or "spin" -> "fallSlow"); leaving "angry" pops again.
#include "game_internal.h"
std::map<const Actor *, AaSt> aaMap;
static void csFxAutoAnimate() {
	for (Actor &a : actors) {
		if (!a.autoAnim || a.dead || a.img >= 0) continue;
		AaSt &s = aaMap[&a];
		if (!s.inited) { s.inited = true; s.pop.init(0.5f, 4.f); const Actor *ap = &a; s.pop.onChange = [ap](float f) { const_cast<Actor *>(ap)->scale = 1.f + 0.25f * f; }; }
		s.pop.update();
		bool flag = false;
		if (tb.active && !strcasecmp(tb.cur.sprite.c_str(), "badeline")) {   // Textbox.PortraitName: the portrait shown now (a mid-line tag changes it)
			const std::string &an = tb.cur.anim;
			if (!strcasecmp(an.c_str(), "scoff")) { if (!s.syncing) s.last = a.spr.currentId; a.spr.play("laugh"); flag = s.syncing = true; }
			else if (!strcasecmp(an.c_str(), "yell") || !strcasecmp(an.c_str(), "freakA") || !strcasecmp(an.c_str(), "freakB") || !strcasecmp(an.c_str(), "freakC")) {
				if (!s.syncing) { s.pop.start(); s.last = a.spr.currentId; } a.spr.play("angry"); flag = s.syncing = true; }
		}
		if (s.syncing && !flag) {
			s.syncing = false;
			if (s.last.empty() || s.last == "spin") s.last = "fallSlow";
			if (a.spr.currentId == "angry") s.pop.start();
			a.spr.play(s.last);
		}
	}
	for (auto it = aaMap.begin(); it != aaMap.end();) { bool live = false; for (const Actor &a : actors) if (&a == it->first && !a.dead) live = true; if (!live) it = aaMap.erase(it); else ++it; }
}
void csFxTick() {
	csFxAutoAnimate();
	if (sceneOnInterval(0.5f)) for (Actor &a : actors) if (!a.dead && a.tag == "theoPhone") a.lgA = a.lgA > 0.f ? 0.f : 1.f; // TheoPhone.Update: light.Visible toggles every 0.5 s
	{ // CS02_BadelineIntro.Update: anxietyFade -> target at 2.5 / s; jitter Range(-0.1, 0.1) every 0.1 s; anxietySine = SineWave(0.3); Distort.Anxiety = fade * Max(0, jitter + sine * 0.3)
		static float jit = 0.f, cnt = 0.f;
		if (oiOn) {
			oiFade = approach(oiFade, oiTarget, 2.5f * DT); cnt = fmodf(cnt + 6.2831855f * 0.3f * DT + 25.132742f, 25.132742f);
			if (sceneOnInterval(0.1f)) jit = -0.1f + prFloat() * 0.2f;
			distortAnxiety = oiFade * fmaxf(0.f, 0.f + jit + sinf(cnt) * 0.3f);
		}
	}
	static bool roofOn = false, gdlOn = false; static float roofFlicker = 0.f, gdlStutter = 0.f;
	if (roofAnxiety > 0.f || roofOn) {
		distortAnxiety = roofAnxiety + roofAnxiety * roofFlicker; roofOn = roofAnxiety > 0.f;
		if (sceneOnInterval(0.05f)) roofFlicker = -0.2f + prFloat() * 0.4f;
		if (!roofOn) { distortAnxiety = 0.f; roofFlicker = 0.f; }
	}
	if (gdl.anxiety > 0.f || gdlOn) {
		if (sceneOnInterval(0.05f)) gdlStutter = prFloat() * 0.1f;
		distortAnxietyOriginX = distortAnxietyOriginY = 0.5f;
		distortAnxiety = gdl.anxiety * 0.2f + gdlStutter * gdl.anxiety; gdlOn = gdl.anxiety > 0.f;
		if (!gdlOn) distortAnxiety = 0.f;
	}
}
// EventTrigger "ch9_golden_snapshot": Audio.CreateSnapshot("snapshot:/game_10_golden_room_flavour") + Level.SnapColorGrade("golden"); the trigger releases the snapshot when it is removed
// (room load: goldenSnapshotEnd) or the scene ends (levelSoundsEnd)
// EventTrigger "ch9_ding_ding_ding": Audio.Play("event:/new_content/game/10_farewell/pico8_flag", Center) + decal.FinalFlagTrigger() (wiggle + ConfettiRenderer, decalfx.cpp)
EventInstance *goldenSnap = nullptr;
void goldenSnapshotEnd() { if (goldenSnap) { Audio::EndSnapshot(goldenSnap); goldenSnap = nullptr; } }
void csTrail(Actor &a, uint32_t color, float duration) { trailAddActor(a, color, duration); }
// EventTrigger "ch9_goto_the_future" / "ch9_goto_the_past" (OnEndOfFrame): the player and the camera keep their offset from the room origin, Session.Dreaming = true, Session.Level = intro-01-future / intro-00-past,
// the respawn point = GetSpawnPoint(old room's top left), Inventory.Dashes = 1 (player.Dashes = Min(Dashes, 1)), Level.Flash(White), Level.Shake(), lightning_strike sfx.
// NOT ported: Hair.MoveHairBy is applied as the same offset, Level.Wipe.Cancel.
Coro csFxGotoTimeline(bool future) {
	co_await waitFrame(); // Level.OnEndOfFrame
	const Room &from = map.rooms[curRoom]; const char *name = future ? "intro-01-future" : "intro-00-past";
	int to = -1; for (size_t k = 0; k < map.rooms.size(); k++) if (map.rooms[k].name == name) to = (int)k;
	if (to < 0) { game_log("%s: room missing", name); co_return; }
	int ox = from.left(), oy = from.top(); float vx = (float)player.x - (float)ox, vy = (float)player.y - (float)oy, cvx = camX - (float)ox, cvy = camY - (float)oy; int facing = player.facing;
	sessDreaming = true; // before the load: the dreaming backdrops / lighting follow
	enterRoom(to, true, ox, oy);
	const Room &r = map.rooms[curRoom];
	camX = (float)r.left() + cvx; camY = (float)r.top() + cvy;
	invDashes = 1; player.dashes = std::min(player.dashes, 1);
	float dx = (float)r.left() - (float)ox, dy = (float)r.top() - (float)oy;
	player.x = r.left() + (int)vx; player.y = r.top() + (int)vy; player.facing = facing;
	for (int i = 0; i < 8; i++) { player.hairX[i] += dx; player.hairY[i] += dy; } // Hair.MoveHairBy(LevelOffset delta)
	csFlash(); levelShake();
	lsAdd((float)player.x + 60.f, (float)(r.bottom() - 180), 10, 200.f, 0.f); lsAdd((float)player.x + 220.f, (float)(r.bottom() - 180), 40, 200.f, 0.25f); // two LightningStrikes (Level.Bounds.Bottom - 180)
	Audio::Play("event:/new_content/game/10_farewell/lightning_strike", (float)player.x, (float)player.y);
}

// Language change (Settings.Language setter -> the menus reload): every module that cached dialog.txt reads the new file the next time it needs a key.
void dialogReloadCaches() { dialogFile.clear(); dialogFileTried = false; hmDialog.clear(); hmDialogTried = false; mmMsg.clear(); miniDlgFile.clear(); miniDlgTried = false; }

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerEffectsHooks() {
	csTickHooks.push_back(csFxTick);
	csAddEvent("ch9_golden_snapshot", [](Ent &) { goldenSnapshotEnd(); goldenSnap = Audio::CreateSnapshot("snapshot:/game_10_golden_room_flavour"); levelSnapColorGrade("golden"); });
	csAddEvent("ch9_ding_ding_ding", [](Ent &e) { Audio::Play("event:/new_content/game/10_farewell/pico8_flag", (float)e.x + (float)e.w * 0.5f, (float)e.y + (float)e.h * 0.5f); decalFinalFlagTrigger(); });
	csAddEvent("ch9_goto_the_future", [](Ent &) { csSideStart(csFxGotoTimeline(true)); });
	csAddEvent("ch9_goto_the_past", [](Ent &) { csSideStart(csFxGotoTimeline(false)); });
}
