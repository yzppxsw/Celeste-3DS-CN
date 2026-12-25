// update.cpp - the per-frame update (Level.Update order).
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"
bool csForceInputOn = false; Input csForceInput = {}; // cutscene-forced input (cutscenes/ch5.cpp)
void game_update(const Input &live) {
	frameCounter++;
	DT = RAW_DT * timeRate * timeRateB;
	Input in = tas.active ? tasInput() : live;
	if (csForceInputOn) in = csForceInput; // MInput.Disabled + scripted Input values (CS05_SaveTheo)
	input.update(in); // VirtualButtons keep updating while paused or frozen
	if (fe.open && !tas.active) { saveIconUpdate(); fileErrorUpdate(live); return; } // FileErrorOverlay: the scene is frozen behind it
	if (uiMode != UI_PLAY || tas.active) engDashAssistFreeze = false; // Engine.Scene = ...: DashAssistFreeze = false
	else if (assistFreezeStep()) return; // Engine.Update: DashAssistFreeze stops the scene update
	if (wipeInLeft > 0) wipeInLeft = fmaxf(wipeInLeft - RAW_DT / 0.5f, 0);
	if (csWipeLeft > 0) csWipeLeft = fmaxf(csWipeLeft - RAW_DT, 0);
	deathVisualsUpdate(); saveIconUpdate();
	bool confirmEdge = in.jump && !deathPrevA; deathPrevA = in.jump; // Input.MenuConfirm.Pressed: MInput updates every engine frame, frozen ones included
#ifdef TEST_SHORTCUTS
	if (live.levelSelect && !tas.active) { testLevelSelect(); return; }
#endif
	if ((!tas.active || pauseOptionsOpen()) && uiMode != UI_PLAY) { if (getenv("UPDBG")) fprintf(stderr, "updbg uiMode=%d f%d\n", uiMode, frameCounter); if (pauseOptionsOpen()) sessionTick(); /* Options opened from the pause menu: the level is still the scene, paused */ uiUpdate(tas.active ? in : live); return; }
	if (uiMode == UI_PLAY) { hudUpdate(); pcWipeTick(); csOverlayUpdate(); levelShakeTick(); completeFlowUpdate(); if (uiMode != UI_PLAY) return; }
	if (!tas.active) touchUpdate(live); // the bottom-screen Retry button
	if (handlePause(in)) { if (uiMode == UI_PLAY || pauseOptionsOpen()) sessionTick(); /* Level.Update: UpdateTime runs while Paused and during the unpause */ if (getenv("UPDBG")) fprintf(stderr, "updbg pause f%d skip=%d\n", frameCounter, pauseMenu.skipCount); return; }
	if (pcLevelPaused()) { sessionTick(); pcPausedUpdate(); return; } // UnlockedPico8Message: Level.Paused, only the message updates (Level.UpdateTime still runs)
	talkUiTick(); // TalkComponentUI.Update (entities update while a textbox is open)
	if (!tas.active && dialogTick(live)) { if (getenv("UPDBG")) fprintf(stderr, "updbg dialog f%d tb=%d phase=%d anim=%s canSkip=%d ease=%.2f pi=%d/%d chars=%d ci=%d\n", frameCounter, (int)tb.active, (int)tb.phase, tb.animName.c_str(), (int)tb.canSkip, tb.ease, tb.pi, (int)tb.pages.size(), tb.pages.empty() ? -1 : (int)tb.pages[tb.pi].chars.size(), tb.ci); return; }
	sessionTick(); cheatListenerTick(live); wdTick(live); // WaveDashPresentation (wavedash.cpp)
	if (freezeTimer <= 0) assistSpeedTick(); // Level.Update: Engine.TimeRateB = GameSpeed / 10
	dashAssistUpdate(); // PlayerDashAssist.Update (the un-pause once the freeze is over)
	backgroundFadeInUpdate();
	saveTickTelemetry(); // savefile: debounced save (flushes every 2 s while the profile is dirty)
	if (live.nextMap && !prevDbg[2]) { trans.active = false; tas.active = false; startMap((mapIndex + 1) % mapCount); }
	if (live.nextRoom && !prevDbg[1]) { trans.active = false; tas.active = false; enterRoom((curRoom + 1) % (int)map.rooms.size(), true); }
	if (live.prevRoom && !prevDbg[0]) { trans.active = false; tas.active = false; enterRoom((curRoom + (int)map.rooms.size() - 1) % (int)map.rooms.size(), true); }
	prevDbg[0] = live.prevRoom; prevDbg[1] = live.nextRoom; prevDbg[2] = live.nextMap;

	if (snowPending && !trans.active) { snowPending = false; spawnSnowball(); } // the Snowball is added at the start of the next frame
	if (oshiroPending && !trans.active) { oshiroPending = false; oshiroSpawn(); } // ditto for the boss OshiroTrigger adds
	if (trans.active && freezeTimer > 0) { freezeTimer = fmaxf(freezeTimer - RAW_DT, 0); return; } // Engine.FreezeTimer pauses the TransitionRoutine too (DashBlock removed while the new room loads)
	tentaclesUpdate(); // ReflectionTentacles (TransitionUpdate)
	miniTextboxUpdate(); // MiniTextbox (HUD | TransitionUpdate)
	styleUpdate(); // BackdropRenderer.Update (Scene.Update: the renderers run on every unfrozen frame, transitions included)
	if (awakePending > 0 && --awakePending == 0) awakeBlocks();
	if (trans.active) { areaMusicUpdate(); clutterAbsorbUpdate(); popupsUpdate(); moonTransitionUpdate(); updateTransition(); return; } // the area music handlers are TransitionUpdate entities
	if (cassHold > 0) { // Cassette.CollectRoutine (cassettecollect.cpp): the level stays frozen until the routine ends, then the fly state starts (304 updates under the TAS)
		cassHold++;
		if (freezeTimer > 0) { freezeTimer = fmaxf(freezeTimer - RAW_DT, 0); return; } // Celeste.Freeze(0.1) of the pickup: the routine has not started yet
		if (cassCollectUpdate(live)) {
			game_log("cassette fly");
			if (cassNodes) { // Cassette.CollectRoutine: Session.RespawnPoint = GetSpawnPoint(nodes[1]), Player.StartCassetteFly(nodes[1], nodes[0]), Level.Frozen = false
				nearestSpawn(map.rooms[curRoom], cassTgtX, cassTgtY, &respawnX, &respawnY);
				player.startCassetteFly((float)cassTgtX, (float)cassTgtY, (float)cassCtlX, (float)cassCtlY);
			} else { player.setState(21); player.spdX = player.spdY = 0; }
			cassHold = 0; return;
		}
		return;
	}
	if (freezeTimer > 0) { freezeTimer = fmaxf(freezeTimer - RAW_DT, 0); return; }
	if (levelFrozen) { birdsFrozenUpdate(); seedsFrozenUpdate(); fhFrozenTick(); return; } // only the FrozenUpdate entities run (the satellite UnlockGem sequence)
	decoWindTick();
	if (cfReapply) { cfReapply = false; cs06CampfireEnd(true); } // CS06_Campfire.Awake of the (re)loaded room: OnBegin -> EndCutscene -> OnEnd (WasSkipped)
	if (pendingRemovalFreeze) { pendingRemovalFreeze = false; celesteFreeze(0.05f); }
	if (player.dead) { // PlayerDeadBody.DeathRoutine (no bounce), then the screen wipe and Level.Reload
		Player &d = player;
		d.deathGone = true; // EntityList.UpdateLists removes the dead Player at the start of the first unfrozen Scene.Update
		bool end = false;
		if (d.csAnimOn) d.csSpr.update(DT); // the body's Sprite keeps animating
		if (d.deathFx) d.deathFxT += DT;      // DeathEffect.Update
		else d.updateHair();                  // the PlayerHair component of the dead body keeps following the sprite
		if (d.deathPhase == 0) { // first tick of DeathRoutine
			if (d.deathBounce) { Audio::Play("event:/char/madeline/predeath", (float)d.x, (float)d.y); celesteFreeze(0.05f); d.deathPhase = 10; } // bounce != Zero: Celeste.Freeze(0.05), yield null, tween, yield tween.Duration * 0.75
			else { d.bodyWait = 0.834f * 0.65f; d.deathPhase = 1; Audio::Play("event:/char/madeline/death", (float)d.x, (float)d.y); d.deathFx = true; d.deathFxT = 0.f; levelShake(0.3f); } // DeathEffect started (PlayerDeadBody: Level.Shake + the death sfx), yield Duration * 0.65
		}
		else if (d.deathPhase == 10) { d.bodyWait = 0.5f * 0.75f; d.deathPhase = 11; }
		else if (d.deathPhase == 11) { if (d.bodyWait > 0) d.bodyWait -= DT; else { d.bodyWait = 0.834f * 0.65f; d.deathPhase = 1; Audio::Play("event:/char/madeline/death", (float)d.x, (float)d.y - 5); d.deathFx = true; d.deathFxT = 0.f; levelShake(0.3f); } }
		else if (d.deathPhase == 1) { if (d.bodyWait > 0) d.bodyWait -= DT; else if (deathActionDelay > 0.f && !deathActionWaited) { deathActionWaited = true; d.bodyWait = deathActionDelay; } else end = true; } // if (ActionDelay > 0) yield return ActionDelay
		if ((d.deathPhase == 1 || d.deathPhase == 10 || d.deathPhase == 11) && !end && confirmEdge) end = true; // Input.MenuConfirm.Pressed skips the wait
		if (end) { d.deathPhase = 2; d.wipeN = 0; deathWipeStart(false); } // End(): level.DoScreenWipe(false, Reload)
		else if (d.deathPhase == 2) {
			if (++d.wipeN == 32 && deathActionFn) { void (*fn)() = deathActionFn; deathActionFn = nullptr; deathActionDelay = 0.f; deathActionWaited = false; fn(); } // the wipe's 32nd update runs DeathAction
			else if (d.wipeN == 32) { // the wipe's 32nd update runs Level.Reload
				{ bool blocks = false; for (const Ent &e : ents) if (e.type == E_DASHBLOCK && !e.removed) blocks = true; if (blocks) celesteFreeze(0.05f); } // UnloadLevel: DashBlock.Removed
				sessReloadHook(); // Level.Reload: the FirstLevel timer reset, Session.Dashes = Session.DashesAtLevelStart
				player.spawn(respawnX, respawnY); coreMode = sessCoreMode; windFirst = true; loadRoomEntities(); playerUpdatesFirst = false; wipeInLeft = 1.0f; applySpawnFacing(false);
				player.setState(StIntroRespawn); player.respawnLeft = 0.6f; player.justRespawned = true; respawnFlagSet(); deathWipeStart(true); // LoadLevel(Respawn): DoScreenWipe(wipeIn: true)
				levelCameraLoad(map.rooms[curRoom], true);
				cameraFullTargetAt(player.x, player.y, &camX, &camY, true);
				camUpwardMaxY = camY + 180.f;
			}
		}
		return;
	}
	grabbyUpdate(); // GrabbyIcon.Update
	ascUpdate(); // AscendManager.Streaks.Update
	skBlastUpdate(); // RecoverBlast sprites
	speedRingsUpdate(); // SpeedRing.Update
	if (hubTransitionRoom >= 0 && curRoom != hubTransitionRoom) { // Booster.Removed with Ch9HubTransition: the 'bright' backdrops stop being forced visible, Level.Bloom.Base = BloomBase + 0.25, Session.BloomBaseAdd = 0.25
		hubTransitionRoom = -1; levelSetBloom(0.25f);
		for (auto &bd : styBg.backdrops) if (bd->tags.count("bright")) { bd->forceVisible = false; bd->fadeAlphaMultiplier = 1.f; }
	}
	if (hubBoosting && player.state != StDash && player.state != StRedDash) hubBoosting = false; // Booster.BoostRoutine ends: PlayerReleased
	if (hubBubbleAlarm > 0.f) { hubBubbleAlarm -= DT; if (hubBubbleAlarm <= 0.f) { hubBubbleAlarm = 0.f; Audio::Play("event:/new_content/timeline_bubble_to_remembered", 0.f, 0.f); } } // Booster Ch9HubTransition alarm
	decoTimeTick(); // Scene.Update: TimeActive += DeltaTime right before the entity passes (only on full-update frames)
	updateEntities(true);
	assistSolidsUpdate(); // Solid.Update: SolidOnInvinciblePlayer
	lightningRendererUpdate(); // LightningRenderer (Global, Depth -1000100: the last entity of the frame)
	csPreTick(); // the NPC entities (depth > 0) of the cs_<x>.inc ports: TalkComponent / proximity triggers run before the player
	updateTheos(true);
	seekerEffectsUpdate();
	areaMusicUpdate(); // OldSiteChaseMusicHandler / TempleEndingMusicHandler (added by OnLevelBegin before the Player: they update first)
	playerFrame();
	leaderUpdate(); seedsUpdate(); popupsUpdate();
	actorsUpdate();
	fxUpdate(); fhUpdate(); lsUpdate();
	csStep(); hahaUpdateAll();
	actorsHairAfterUpdate(); dsHairAfterUpdate(); fbHairAfterUpdate(); // Level.Update: PlayerHair.AfterUpdate
	if (!trans.active) csPollStarters();
	if (dwState == 1) dwState = 2; // DummyWalkTo is a nested enumerator: its first step comes a frame after the cutscene's
	else if (dwState == 2) {}
	if (dwState >= 2) {
		Player &p = player;
		p.dummyMoving = true;
		if (fabsf((float)(p.x - dwTarget)) > 4 && !p.collideAt(p.x + sgn((float)(dwTarget - p.x)), p.y)) p.spdX = approach(p.spdX, sgn((float)(dwTarget - p.x)) * 64.0f, 1000 * DT);
		else { p.dummyMoving = false; dwState = 0; }
	}
	if (csPending == 2) { csPending = 0; player.setState(StDummy); game_log("cutscene"); if (dwNext) { dwState = 1; dwNext = false; } }
	else if (csPending == 1) csPending = 2;
	if (!trans.active && !player.dead && !csCamFree && (player.inControl() || player.forceCameraUpdate)) { // Player.Update: if (InControl || ForceCameraUpdate), before the lower-depth entities update
		float tx, ty; cameraTargetAt(player.x, player.y, &tx, &ty);
		if (player.state == StReflectionFall) { camX = tx; camY = ty; } // State 18: Camera.Position = CameraTarget
		else {
			float k = 1 - powf(0.01f / (player.state == StTempleFall ? 8.f : 1.f), DT); // 0.01 / (State == 20 ? 8 : 1)
			camX += (tx - camX) * k; camY += (ty - camY) * k;
		}
	}
	if (!trans.active) { particlesUpdate(); crystalDebrisUpdate(); debrisUpdate(); mbDebrisUpdate(); bbDebrisUpdate(); cassetteManagerUpdate(); updateTheos(false); updateEntities(false); clutterBlocksUpdate(); clutterAbsorbUpdate(); sandwichUpdate(false); fbSpawnPending(); birdsPostUpdate(); templePostUpdate(); } // entities/final_boss.cpp: the boss's shots/beams merge at the end of the update (EntityList.Add during an update)
	else updateHeldKeys(); // the carried key (depth -1000000) still updates after the player in the frame the transition starts
}
