// Pause menu and skipped cutscenes. The TAS skips cutscenes from the pause menu ("Skip Cutscene" is the
// second entry while a cutscene can be skipped); Level.SkipCutsceneRoutine then fades out and in
// (0.25s each) while the game is frozen, and the cutscene's OnEnd puts the player where the scene leaves
// them. We key each cutscene's OnEnd by chapter and room.
#include "game_internal.h"
 // frames after selecting Skip Cutscene (measured on the real game)
PauseMenuState pauseMenu;

bool csRunning = false, csSkippable = true;  // cutscenes/runtime.cpp: the generic cutscene runner (Level.InCutscene)
bool roomIs(int mapIdx, const char *room) { return mapIndex == mapIdx && map.rooms[curRoom].name == room; }

bool cutsceneAvailable() {
	if (csRunning) return csSkippable;
	if (ascendCs) return true;                                       // CS07_Ascend
	if (csEnd2 && roomIs(2, "13")) return true;                      // CS02_Ending
	if (csNpc) return true;                                          // an NPC cutscene is running (CS03_OshiroLobby, ...)
	return csBadeline;                                                // CS02_BadelineIntro: InCutscene from the moment room 3 loads
}

static void applyCutsceneEnd() {
	if (csRunning) { csSkip(); return; }
	Player &p = player;
	if (ascendCs) { // CS07_Ascend.OnEnd (skipped): Dashes = 2, back to the origin; badeline removed, HeightDisplay (M4)
		p.dashes = 2; p.x = ascendOx; p.y = ascendOy;
		ascendCs = 0;
	} else if (csEnd2 && roomIs(2, "13")) { // CS02_Ending skipped: the chapter continues in the end_* rooms, waking up
		for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == "end_0") { enterRoom((int)i, true); break; }
		player.setState(StIntroWake); player.introTimer = 189;
		csEnd2 = false;
		game_log("chapter end: skipped to end_0");
	} else if (csNpc) { // NPC cutscene OnEnd, skipped: the player gets control back, the NPC is removed and the session flag is set
		csPending = 0; dwState = 0; dwNext = false; goutStage = 0; goutTimer = 0; p.dummyMoving = false; // the cutscene coroutine may not even have started
		if (p.state != StNormal) p.setState(StNormal);
		if (csNpc == CS_LOBBY) { // the doors open instantly too
			sessFlags.insert("oshiro_resort_talked_1");
			for (Ent &e : ents) if (e.type == E_OSHIRODOOR || e.type == E_TALKNPC) { e.removed = true; e.collidable = false; }
		} else if (csNpc >= CS_CLUTTER0 && csNpc <= CS_CLUTTER2) { // CS03_OshiroClutter.OnEnd (index 0-2): the doors that are not locked open instantly
			char fl[40]; snprintf(fl, sizeof fl, "oshiro_clutter_%d", csNpc - CS_CLUTTER0);
			sessFlags.insert("oshiro_clutter_door_open"); sessFlags.insert(fl);
			for (Ent &e : ents) if (e.type == E_CLUTTERDOOR && !clutterDoorLocked(e.d.flags)) e.collidable = false;
		} else if (csNpc == CS_CLUTTERB) { // EndTalkRoutine only hands control back
		} else if (csNpc == CS_CLUTTER3) { // ending: the flag is set and Oshiro leaves
			sessFlags.insert("oshiro_clutter_finished");
			for (Ent &e : ents) if (e.type == E_CLUTTERNPC) { e.removed = true; e.collidable = false; }
		} else {
			sessFlags.insert(csFlag[csNpc]);
			if (csNpc != CS_GRANNY) for (Ent &e : ents) if (e.type == E_CSNPC && e.d.flags == csNpc) { e.removed = true; e.collidable = false; }
		}
		csNpc = 0;
		game_log("npc cutscene skipped");
	} else if (csBadeline && roomIs(2, "3")) { // CS02_BadelineIntro.OnEnd: player turns left and gets control
		p.setState(StNormal); p.facing = -1;
		csBadeline = false;
		game_log("badeline intro skipped");
	}
}

 // Returns true when the game must not update this frame (paused or fading after a skip).
static bool handlePauseInner(const Input &in);
static bool pauseFx = false;
static void clearPauseAudio() {
	pauseFx = false;
	Audio::PauseSnapshotEnd();
	Audio::SetPauseMusic(false);
	Audio::SetPauseGameplaySfx(false);
}
bool handlePause(const Input &in) {
	bool ret = handlePauseInner(in);
	const bool menuOpen = pauseMenu.on || pauseOptionsOpen() || pauseMenu.giveUp;
	if (menuOpen && !pauseFx) {
		pauseFx = true;
		Audio::PauseSnapshotBegin();
		if (!strcmp(Audio::CurrentMusic.c_str(), "event:/music/lvl0/bridge")) Audio::SetPauseMusic(true);
		Audio::SetPauseGameplaySfx(true);
		Audio::Play("event:/ui/game/pause");
	} else if (!menuOpen && pauseFx) {
		clearPauseAudio();
		Audio::Play("event:/ui/game/unpause");
	}
	return ret;
}
static bool handlePauseInner(const Input &in) {
	auto &pm = pauseMenu;
	bool sNew = in.start && !pm.prevS, aNew = (in.jump || in.jump2) && !pm.prevA;
	bool dNew = in.down && !pm.prevD, uNew = in.up && !pm.prevU;
	bool lNew = in.left && !pm.prevL, rNew = in.right && !pm.prevR, bNew = (in.dash || in.dash2) && !pm.prevB;
	pm.prevS = in.start; pm.prevA = in.jump || in.jump2; pm.prevD = in.down; pm.prevU = in.up; pm.prevL = in.left; pm.prevR = in.right; pm.prevB = in.dash || in.dash2;
	if (pm.giveUp) return true; // GiveUp -> Continue: Level.Paused stays true while DoScreenWipe plays
	if (pm.skipCount >= 0) {
		pm.skipCount++;
		if (pm.skipCount == SKIP_END_AT) applyCutsceneEnd();
		if (pm.skipCount < pm.resumeAt) return true;
		pm.skipCount = -1;
		return false;
	}
	if (pm.resumeLeft > 0) { pm.resumeLeft--; return true; } // unpause transition (see resumeLeft)
	if (!pm.on) {
		if (!sNew || wipeInLeft > 0 || !lvlWipes.empty() || csWipeLeft > 0 || trans.active || player.dead || sess.completed || levelPauseLock) return false; // Level.CanPause: !PauseLock (also set by CompleteArea), Wipe == null, !Transitioning, !entity.Dead (pausing is ignored while the death routine plays)
		if (hubBoosting && (player.state == StDash || player.state == StRedDash)) return false; // CanPause: LastBooster.Ch9HubTransition && BoostingPlayer
		pm.on = true; pm.index = 0;
		return true;
	}
	if (pm.sub >= 3) { // Level.AssistMode / VariantMode: the TextMenu (OnCancel: back to the pause menu, OnPause: unpause)
		if (dNew) assistMenuMove(1); else if (uNew) assistMenuMove(-1);
		else if (lNew) assistMenuChange(-1, false); else if (rNew) assistMenuChange(1, false); else if (aNew) assistMenuChange(0, true);
		else if (bNew) { Audio::Play("event:/ui/main/button_back"); pm.sub = 0; }
		else if (sNew) { Audio::Play("event:/ui/main/button_back"); pm.sub = 0; pm.on = false; pm.resumeLeft = 9; saveDirtyMark(); }
		return true;
	}
	if (pm.sub) { // Level.GiveUp confirm menu
		if (dNew || uNew) { pm.subIndex ^= 1; Audio::Play(dNew ? "event:/ui/main/rollover_down" : "event:/ui/main/rollover_up"); }
		else if (aNew) { Audio::Play(pm.subIndex == 0 ? "event:/ui/main/message_confirm" : "event:/ui/main/button_back"); if (pm.subIndex == 0) pauseGiveUpHook(pm.sub == 1); else pm.sub = 0; }
		else if (sNew) { pm.sub = 0; pm.on = false; pm.resumeLeft = 9; } // OnPause: unpause
		return true;
	}
	if (dNew) { pm.index++; Audio::Play("event:/ui/main/rollover_down"); } // TextMenu.MoveSelection
	if (uNew) { pm.index--; Audio::Play("event:/ui/main/rollover_up"); }
	{ int cnt = pauseEntryCount(), d = uNew && !dNew ? -1 : 1; pm.index = ((pm.index % cnt) + cnt) % cnt; while (pauseEntryDisabled(pm.index)) pm.index = (pm.index + d + cnt) % cnt; } // TextMenu.MoveSelection wraps and skips disabled items
	if (aNew) {
		pm.on = false;
		Audio::Play("event:/ui/main/button_select"); // Button.ConfirmSfx
		if (!tas.active || !(pm.index == 1 && cutsceneAvailable())) { pauseSelect(); return true; }
		// Skip Cutscene under TAS: the resume frame is measured on the real game
		{ game_log("skip cutscene"); pm.skipCount = 0; pm.resumeAt = (csEnd2 && roomIs(2, "13")) ? SKIP_END_AT + 1 : (csSuite ? SKIP_RESUME_AT + 3 : SKIP_RESUME_AT); } // the suite cutscene fades back in 3 frames later (measured)
	} else if (sNew) { pm.on = false; pm.resumeLeft = 9; } // the pause button closes the menu; the real unpause transition keeps the world frozen for 10 frames total (press frame + 9)
	return true;
}
