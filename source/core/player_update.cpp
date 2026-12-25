// player_update.cpp - Player.Update, collisions, sprite and hair, Player.Render.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"
int respawnX, respawnY;
float camX, camY;
bool sessDreaming = false; // Session.Dreaming: AreaData.Dreaming at session start (Old Site), cleared by CS02_DreamingPhonecall.OnEnd

bool pendingRemovalFreeze = false; // DashBlock.Removed runs in the next frame's BeforeUpdate
std::vector<std::pair<int,int>> goneEnts; // Session.DoNotLoad: (room, entity index) of permanently broken dash blocks
 // debris.cpp
void breakDashBlock(Ent &e) {
	{ char tt = tileBoxType(e.startX, e.startY, '3'); // DashBlock.Break
	  Audio::Play(tt == '1' ? "event:/game/general/wall_break_dirt" : tt == '3' ? "event:/game/general/wall_break_ice" : tt == '9' ? "event:/game/general/wall_break_wood" : "event:/game/general/wall_break_stone", (float)e.x, (float)e.y);
	  debrisBreakTiles((float)e.x, (float)e.y, (float)e.w, (float)e.h, tt, true, (float)(player.left() + player.right()) * 0.5f, (float)(player.top() + player.bottom()) * 0.5f); } // one Debris per 8x8 cell, blasted away from Player.Center
	e.collidable = false; e.removed = true; pendingRemovalFreeze = true; game_log("dash block broken");
	if (e.d.flags & 1) goneEnts.push_back({e.roomIdx, e.entIdx});
}
 // theo.cpp (TheoCrystalPedestal.OnDashCollide)

void Player::onCollideH(int hit) {
	canCurveDash = false;
	if (state == StStarFly) { if (starTimer < 0.2f) spdX = 0; else { sfx("event:/game/06_reflection/feather_state_bump"); spdX *= -0.5f; } return; }
	if (state == StDreamDash) return;
	Ent *he = hit >= 0 ? &ents[hit] : nullptr;
	if (he && he->type == E_DASHSWITCH && dashAttacking() && sgn(spdX) != 0 && sgn(spdX) == sgn(dashDirX)) dashSwitchDashed(*he, sgn(spdX), 0);
	if (he && he->type == E_FLOATY && dashAttacking() && sgn(spdX) != 0 && sgn(spdX) == sgn(dashDirX)) floatyDash(*he, sgn(spdX), 0); // FloatySpaceBlock.OnDash (NormalOverride)
	if (he && he->type == E_BREAKERBOX && dashAttacking() && sgn(spdX) != 0 && sgn(spdX) == sgn(dashDirX)) { // LightningBreakerBox.Dashed
		bool reb = breakerDashed(hit, sgn(spdX), 0);
		if (state == StRedDash) return;
		if (reb) { rebound(-sgn(spdX)); return; }
	}
	if (he && he->type == E_CRUSHBLOCK && dashAttacking() && sgn(spdX) != 0 && sgn(spdX) == sgn(dashDirX)) { // Solid.OnDashCollide
		bool reb = crushDashed(hit, sgn(spdX), 0);
		if (state == StRedDash) return;
		if (reb) { rebound(-sgn(spdX)); return; }
	}
	if (dashAttacking() && he && he->type == E_DASHBLOCK && sgn(spdX) != 0 && sgn(spdX) == sgn(dashDirX) && (he->d.flags & 2)) {
		breakDashBlock(*he); rebound(-sgn(spdX)); return;
	}
	if (dashAttacking() && he && he->type == E_THEOPEDESTAL && sgn(spdX) != 0 && sgn(spdX) == sgn(dashDirX)) { // Solid.OnDashCollide -> Rebound
		theoPedestalDash(hit); rebound(-sgn(spdX)); return;
	}
	if (state == StDash || state == StRedDash) {
		if (onGround && !ducking) { // DuckFreeAt
			ducking = true; bool fits = !collideAt(x + sgn(spdX), y); ducking = false;
			if (fits) { ducking = true; return; }
		}
		if (spdY == 0 && spdX != 0) {
			for (int i = 1; i <= 4; i++)
				for (int s = 1; s >= -1; s -= 2) {
					int ax = sgn(spdX), ay = i * s;
					if (!collideAt(x + ax, y + ay) && collideAt(x + ax, y + ay - s) && !ledgeBlocked(2, ax, ay)) {
						moveVExact(ay, false); moveHExact(ax, false); return;
					}
				}
		}
	}
	if (dreamDashCheck(sgn(spdX), 0)) { setState(StDreamDash); dashAttackTimer = 0; gliderBoostTimer = 0; return; }
	if (wallSpeedRetentionTimer <= 0) { wallSpeedRetained = spdX; wallSpeedRetentionTimer = 0.06f; }
	spdX = 0; dashAttackTimer = 0; gliderBoostTimer = 0;
	if (state == StRedDash) setState(StHitSquash);
}

void Player::onCollideV(int hit) {
	canCurveDash = false;
	if (state == StStarFly) { if (starTimer < 0.2f) spdY = 0; else { sfx("event:/game/06_reflection/feather_state_bump"); spdY *= -0.5f; } return; }
	if (state == StSwim) { spdY = 0; return; }
	if (state == StDreamDash) return;
	Ent *he = hit >= 0 ? &ents[hit] : nullptr;
	if (he && he->type == E_CLUTTERSWITCH && dashAttacking() && sgn(spdY) == 1 && sgn(dashDirY) == 1) clutterSwitchDashed(*he); // OnDashCollide returns NormalCollision
	if (he && he->type == E_DASHSWITCH && dashAttacking() && sgn(spdY) != 0 && sgn(spdY) == sgn(dashDirY)) dashSwitchDashed(*he, 0, sgn(spdY));
	if (he && he->type == E_FLOATY && dashAttacking() && sgn(spdY) != 0 && sgn(spdY) == sgn(dashDirY)) floatyDash(*he, 0, sgn(spdY)); // FloatySpaceBlock.OnDash
	if (he && he->type == E_BREAKERBOX && dashAttacking() && sgn(spdY) != 0 && sgn(spdY) == sgn(dashDirY)) { // LightningBreakerBox.Dashed
		bool reb = breakerDashed(hit, 0, sgn(spdY));
		if (state == StRedDash) return;
		if (reb) { rebound(0); return; }
	}
	if (he && he->type == E_CRUSHBLOCK && dashAttacking() && sgn(spdY) != 0 && sgn(spdY) == sgn(dashDirY)) {
		bool reb = crushDashed(hit, 0, sgn(spdY));
		if (state == StRedDash) return;
		if (reb) { rebound(0); return; }
	}
	if (he && he->type == E_DASHBLOCK && dashAttacking() && sgn(spdY) != 0 && sgn(spdY) == sgn(dashDirY) && (he->d.flags & 2)) {
		breakDashBlock(*he); rebound(0); return;
	}
	if (he && he->type == E_THEOPEDESTAL && dashAttacking() && sgn(spdY) != 0 && sgn(spdY) == sgn(dashDirY)) { // Solid.OnDashCollide -> Rebound()
		theoPedestalDash(hit); rebound(0); return;
	}
	if (spdY > 0) {
		if ((state == StDash || state == StRedDash) && !dashStartedOnGround) {
			if (spdX <= 0.01f)
				for (int n = -1; n >= -4; n--) if (!onGroundAt(x + n, y)) { moveHExact(n, false); moveVExact(1, false); return; }
			if (spdX >= -0.01f)
				for (int i = 1; i <= 4; i++) if (!onGroundAt(x + i, y)) { moveHExact(i, false); moveVExact(1, false); return; }
		}
		if (dreamDashCheck(0, sgn(spdY))) { setState(StDreamDash); dashAttackTimer = 0; gliderBoostTimer = 0; return; }
		if (dashDirX != 0 && dashDirY > 0 && spdY > 0) {
			dashDirX = (float)sgn(dashDirX); dashDirY = 0; spdY = 0; spdX *= 1.2f; ducking = true;
		}
		if (state != StClimb) {
			if (spdY >= 80.f) dustBurst((float)x, (float)y, -PC_PI / 2.f, 8, &dustFromSurface(stepSurface())); // Dust.Burst(Position, Calc.Angle((0, -1)), 8, ...)
			float amt = fminf(spdY / 240.0f, 1);
			scaleX = lerpf(1, 1.6f, amt); scaleY = lerpf(1, 0.4f, amt);
			{ int si = stepSurface(); if (si >= 0) { if (!muffleLanding) sfx(playFootstepOnLand > 0.f ? "event:/char/madeline/footstep" : "event:/char/madeline/landing", "surface_index", (float)si); muffleLanding = false; } } // Platform.GetLandSoundIndex; MuffleLanding / playFootstepOnLand
			dreamFootstepRipple(x - 4, y + 1 + hbT(), x + 4, y + 1 + hbB(), (float)x, (float)y); // CollideAll<Platform>(Position + (0, 1)) is a DreamBlock -> FootstepRipple(Position)
		}
	} else if (spdY < 0) {
		int num = (dashAttacking() && fabsf(spdX) < 0.01f) ? 5 : 4;
		if (spdX <= 0.01f)
			for (int j = 1; j <= num; j++) if (!collideAt(x - j, y - 1)) { x -= j; y -= 1; return; }
		if (spdX >= -0.01f)
			for (int k = 1; k <= num; k++) if (!collideAt(x + k, y - 1)) { x += k; y -= 1; return; }
		if (varJumpTimer < 0.15f) varJumpTimer = 0;
		if (dreamDashCheck(0, sgn(spdY))) { setState(StDreamDash); dashAttackTimer = 0; gliderBoostTimer = 0; return; }
	}
	dashAttackTimer = 0; gliderBoostTimer = 0; spdY = 0;
	if (state == StRedDash) setState(StHitSquash);
}

void Player::update() {
	if (sweatSpr.data) sweatSpr.update(DT); // Component.Update
	if (plBdPending) { plBdPending = false; resetSprite(plBdNext); } // Player.Update: if (nextSpriteMode.HasValue) { ResetSprite(nextSpriteMode.Value); nextSpriteMode = null; }
	if (assists().InfiniteStamina) stamina = 110;
	climbTriggerDir = 0;
	if (assists().Hiccups) { // Player.Update: a hiccup every 1.2 - 1.8 s (half speed while ducking)
		if (hiccupTimer <= 0) hiccupTimer = hiccupRange(1.2f, 1.8f);
		hiccupTimer -= ducking ? DT * 0.5f : DT;
		if (hiccupTimer <= 0) hiccupJump();
	}
	if (lowFrictionStopTimer > 0) lowFrictionStopTimer -= DT;
	if (noWindTimer > 0) noWindTimer -= DT;
	if (explodeBoostTimer > 0) {
		if (input.moveX == sgn(explodeBoostSpeed)) { spdX = explodeBoostSpeed; explodeBoostTimer = 0; }
		else explodeBoostTimer -= DT;
	}
	if (state == StDreamDash) onGround = false;
	else if (spdY >= 0) onGround = onGroundAt(x, y); else onGround = false;
	if (wallSlideDir != 0) { wallSlideTimer = fmaxf(wallSlideTimer - DT, 0); wallSlideDir = 0; }
	if (wallBoostTimer > 0) {
		wallBoostTimer -= DT;
		if (moveX == wallBoostDir) { spdX = 130.0f * moveX; stamina += 27.5f; wallBoostTimer = 0; sweatPlay("idle"); }
	}
	if (onGround && state != StClimb) { autoJump = false; stamina = 110; wallSlideTimer = 1.2f; }
	if (dashAttackTimer > 0) dashAttackTimer -= DT;
	if (gliderBoostTimer > 0) gliderBoostTimer -= DT;
	if (onGround) jumpGraceTimer = 0.1f; else if (jumpGraceTimer > 0) jumpGraceTimer -= DT;
	if (dashCooldownTimer > 0) dashCooldownTimer -= DT;
	if (dashRefillCooldownTimer > 0) dashRefillCooldownTimer -= DT;
	else if (assists().DashMode == 2 && !levelInCutscene()) refillDash(); // DashModes.Infinite
	else if (!noRefills) {
		if (state == StSwim) refillDash();
		else if (onGround && (!spikeCollide(x, y) || assists().Invincible)) refillDash(); // Player.Update: grounded refill skips spikes (not while Invincible)
	}
	if (varJumpTimer > 0) varJumpTimer -= DT;
	if (autoJumpTimer > 0) { if (autoJump) { autoJumpTimer -= DT; if (autoJumpTimer <= 0) autoJump = false; } else autoJumpTimer = 0; }

	if (forceMoveXTimer > 0) { forceMoveXTimer -= DT; moveX = forceMoveX; }
	else { moveX = input.moveX; climbHopSolid = -1; }
	if (climbHopSolid >= 0) {
		Ent &s = ents[climbHopSolid];
		if (!s.collidable || s.removed) climbHopSolid = -1;
		else if (s.x != climbHopSolidX || s.y != climbHopSolidY) {
			int dx = s.x - climbHopSolidX, dy = s.y - climbHopSolidY;
			climbHopSolidX = s.x; climbHopSolidY = s.y;
			moveHExact(dx, false); moveVExact(dy, false);
		}
	}
	if (moveX != 0 && state != StClimb && state != StRedDash && state != StHitSquash && state != StDummy) facing = moveX;
	{
		getAimVector(facing, &lastAimX, &lastAimY); // lastAim = Input.GetAimVector(Facing)
	}
	if (wallSpeedRetentionTimer > 0) {
		if (sgn(spdX) == -sgn(wallSpeedRetained)) wallSpeedRetentionTimer = 0;
		else if (!collideAt(x + sgn(wallSpeedRetained), y)) { spdX = wallSpeedRetained; wallSpeedRetentionTimer = 0; }
		else wallSpeedRetentionTimer -= DT;
	}
	if (hopWaitX != 0) {
		if (sgn(spdX) == -hopWaitX || spdY > 0) hopWaitX = 0;
		else if (!collideAt(x + hopWaitX, y)) { lowFrictionStopTimer = 0.15f; spdX = hopWaitXSpeed; hopWaitX = 0; }
	}
	jrWindBlock = justRespawned; // WindController updates before the Player: it still sees JustRespawned
	if (justRespawned && (spdX != 0 || spdY != 0)) justRespawned = false;
	{ // Sprite.HairCount: 1 in a red dash, 7 flying (StarFlyBegin), else 5 with two dashes / startHairCount 4; a new node starts on the previous one (Nodes.Add(Nodes[i - 1]))
		int want = state == StRedDash ? 1 : state == StStarFly ? 7 : dashes > 1 ? 5 : 4;
		for (int i = hairCount; i < want; i++) { hairX[i] = hairX[i - 1]; hairY[i] = hairY[i - 1]; }
		hairCount = want;
	}

	if (minHoldTimer > 0) minHoldTimer -= DT;
	carryAnimStep();
	// base.Update(): state machine, then Actor's LiftSpeed reset
	int next = state;
	switch (state) {
	case StNormal: next = normalUpdate(); break;
	case StClimb: next = climbUpdate(); break;
	case StDash: next = dashUpdate(); break;
	case StSwim: next = swimUpdate(); break;
	case StDummy: next = dummyUpdate(); break;
	case StSummitLaunch: next = summitLaunchUpdate(); break;
	case StIntroJump: next = StIntroJump; break;
	case StIntroWalk: next = StIntroWalk; break;
	case StIntroWake: if (introTimer > 0) { introTimer--; next = StIntroWake; } else next = StNormal; break;
	case StBoost: next = boostUpdate(); break;
	case StRedDash: next = redDashUpdate(); break;
	case StHitSquash: next = hitSquashUpdate(); break;
	case StLaunch: next = launchUpdate(); break;
	case StAttract: next = attractUpdate(); break;
	case StFlingBird: next = flingBirdPlayerUpdate(); break; // FlingBirdUpdate
	case StDreamDash: next = dreamDashUpdate(); break;
	case StStarFly: next = starFlyUpdate(); break;
	case StPickup: next = StPickup; break;
	case StBirdDash: next = StBirdDash; break; // BirdDashTutorialUpdate: return 16
	case StTempleFall: next = templeFallUpdate(); break;
	case StReflectionFall: next = reflectionFallUpdate(); break;
	case StCassetteFly: next = StCassetteFly; break; // CassetteFlyUpdate: return 21
	case StFrozen: next = StFrozen; break; // FrozenUpdate: return 17
	case StIntroRespawn: next = StIntroRespawn; break;
	}
	int stateBeforeCo = state;
	setState(next);
	// the current state's coroutine; a state entered from a coroutine starts its own coroutine next frame
	if (state == StDash) setState(dashCoroutine());
	else if (state == StBoost) boostCoroutine();
	else if (state == StRedDash) redDashCoroutine();
	else if (state == StStarFly) starFlyCoroutine();
	updatingEnt = -2; // the player's component list: the StateMachine, then the pickup Tween added below it
	if (stateCo.active) stateCo.update();
	if (pickTw >= 0) tweens[pickTw].update();
	updatingEnt = -1;
	if (state == StIntroRespawn) { respawnLeft -= DT; if (respawnLeft <= 0) { setState(StNormal); scaleX = 1.5f; scaleY = 0.5f; } } // respawnTween.OnComplete
	(void)stateBeforeCo;
	curLiftX = curLiftY = 0;
	if (liftTimer > 0) { liftTimer -= DT; if (liftTimer <= 0) { lastLiftX = lastLiftY = 0; } }

	// jumpthru boost, dash floor snap, un-duck in air
	if (!onGround && spdY <= 0 && (state != StClimb || lastClimbMove == -1) && jumpThruAt(left(), top(), right(), bottom()) && !ledgeBlocked(1, 0, -2))
		moveV(-40 * DT);
	if (!onGround && dashAttacking() && dashDirY == 0 &&
	    (collideAt(x, y + 3) || jumpThruOutside(left(), top() + 3, right(), bottom() + 3, top(), bottom()) >= 0) && !ledgeBlocked(2, 0, 3))
		moveVExact(3, false);
	if (spdY > 0 && canUnDuck() && !onGround && jumpGraceTimer <= 0) ducking = false;

	if (state != StDreamDash) moveH(spdX * DT);
	if (state != StDreamDash) moveV(spdY * DT); // re-checked: MoveH may just have entered a dream block

	if (state == StSwim) {
		if (spdY < 0 && spdY >= -60)
			while (!swimCheck()) { spdY = 0; if (moveVExact(1, false)) break; }
	} else if (state == StNormal && swimCheck()) setState(StSwim);
	else if (state == StClimb && swimCheck()) {
		int w = waterFirstAt(x - 4, y + hbT(), x + 4, y + hbB());
		if (w >= 0 && centerY() < ents[w].y + ents[w].h / 2.0f) {
			while (swimCheck() && !moveVExact(-1, false)) {}
			if (swimCheck()) setState(StSwim);
		} else setState(StSwim);
	}
	scaleX = approach(scaleX, 1, 1.75f * DT);
	scaleY = approach(scaleY, 1, 1.75f * DT);
	playFootstepOnLand -= DT;
	if (onGround) fastJump = false; else if (fabsf(spdX) > 90) fastJump = true;
	{ // Player.Update audio: wall slide loop, duck / stand, source positions
		if (anim == A_WALLSLIDE && spdY > 0) {
			if (!wallSlideSfx.Playing) { wallSlideSfx.ownX = (float)x; wallSlideSfx.ownY = (float)y; wallSlideSfx.Play("event:/char/madeline/wallslide"); }
			wallSlideSfx.Param("surface_index", (float)wallSurface(facing));
		} else if (wallSlideSfx.Playing) wallSlideSfx.Stop();
		if (wasDuckingSfx != ducking) {
			wasDuckingSfx = ducking;
			if (ducking) sfx("event:/char/madeline/duck"); else if (onGround) sfx("event:/char/madeline/stand");
		}
		if (spdX != 0 && (state == StSwim && !swimUnderwater())) { if (!swimSurfaceLoopSfx.Playing) { swimSurfaceLoopSfx.ownX = (float)x; swimSurfaceLoopSfx.ownY = (float)y; swimSurfaceLoopSfx.Play("event:/char/madeline/water_move_shallow"); } }
		else if (swimSurfaceLoopSfx.Playing) swimSurfaceLoopSfx.Stop();
		SoundSource *srcs[5] = {&wallSlideSfx, &swimSurfaceLoopSfx, &dreamSfxLoop, &starFlyLoopSfx, &starFlyWarningSfx};
		for (SoundSource *s : srcs) { s->ownX = (float)x; s->ownY = (float)y; s->Update(); }
	}
	updateSprite();
	carryAnimDecide(); playerCarry();
	if (state != 18) { playerTriggers(); audioTriggers(*this); }
	wasOnGround = onGround;
	windMovedUp = false;
}

// PlayerCollider checks with the hurtbox: spikes, springs, refills
void Player::playerColliders() {
	if (getenv("BDBG") && frameCounter + 67 >= 1533 && frameCounter + 67 <= 1536) fprintf(stderr, "PC %d y=%d duck=%d state=%d%c", frameCounter + 67, y, ducking, state, 10);
	int hl = starHitbox ? x - 3 : x - 4, hr = starHitbox ? x + 3 : x + 4, ht = starHitbox ? y - 9 : ducking ? y - 6 : y - 11, hb = starHitbox ? y - 3 : y - 2;
	for (Ent &e : ents) {
		if (e.removed || !e.collidable || dead) continue;
		switch (e.type) {
		case E_SPIKEU:
			if (overlap(hl, ht, hr, hb, e.x, e.y - 3, e.x + e.w, e.y) && spdY >= 0 && hb <= e.y) die("spikes", true, 0.f, -1.f); // Spikes.OnCollide: player.Bottom with the hurtbox as collider
			break;
		case E_SPIKED:
			if (overlap(hl, ht, hr, hb, e.x, e.y, e.x + e.w, e.y + 3) && spdY <= 0) die("spikes", true, 0.f, 1.f);
			break;
		case E_SPIKEL:
			if (overlap(hl, ht, hr, hb, e.x - 3, e.y, e.x, e.y + e.h) && spdX >= 0) die("spikes", true, -1.f, 0.f);
			break;
		case E_SPIKER:
			if (overlap(hl, ht, hr, hb, e.x, e.y, e.x + 3, e.y + e.h) && spdX <= 0) die("spikes", true, 1.f, 0.f);
			break;
		case E_SPRING:
			if ((e.d.flags & 1) && overlap(hl, ht, hr, hb, e.x - 8, e.y - 6, e.x + 8, e.y) && spdY >= 0) {
				Audio::Play("event:/game/general/spring", (float)e.x, (float)e.y); springBounceAnim(e);
				superBounce((float)(e.y - 6));
				if (e.attached >= 0) ents[e.attached].triggered = true;
			}
			break;
		case E_SPRINGL:
			if ((e.d.flags & 1) && overlap(hl, ht, hr, hb, e.x, e.y - 8, e.x + 6, e.y + 8) && sideBounce(1, (float)(e.x + 6), (float)e.y)) { Audio::Play("event:/game/general/spring", (float)e.x, (float)(e.y + 8)); springBounceAnim(e); }
			break;
		case E_SPRINGR:
			if ((e.d.flags & 1) && overlap(hl, ht, hr, hb, e.x - 6, e.y - 8, e.x, e.y + 8) && sideBounce(-1, (float)(e.x - 6), (float)e.y)) { Audio::Play("event:/game/general/spring", (float)e.x, (float)(e.y + 8)); springBounceAnim(e); }
			break;
		case E_PUFFER: pufferOnPlayer((int)(&e - &ents[0]), hl, ht, hr, hb); break; // puffer.cpp
		case E_MOONCREATURE: moonOnPlayer((int)(&e - &ents[0]), hl, ht, hr, hb); break; // mooncreature.cpp
		case E_FLINGBIRD: flingBirdOnPlayer((int)(&e - &ents[0]), hl, ht, hr, hb); break; // flingbird.cpp
		case E_FLINGBIRDINTRO: flingIntroOnPlayer((int)(&e - &ents[0]), hl, ht, hr, hb); break;
		case E_REFILL:
			if (overlap(hl, ht, hr, hb, e.x - 8, e.y - 8, e.x + 8, e.y + 8) && useRefill(e.d.flags & 1)) {
				e.collidable = false; e.timer = 2.5f; e.flag = true; game_log("refill");
				Audio::Play((e.d.flags & 1) ? "event:/new_content/game/10_farewell/pinkdiamond_touch" : "event:/game/general/diamond_touch", (float)e.x, (float)e.y);
			}
			break;
		}
	}
	hl = starHitbox ? x - 3 : x - 4; hr = starHitbox ? x + 3 : x + 4; ht = starHitbox ? y - 9 : ducking ? y - 6 : y - 11; hb = starHitbox ? y - 3 : y - 2; // a bounce may have moved the player
	newPlayerColliders(hl, ht, hr, hb);
}

// Hair metadata (Sprites.xml <Frames hair=...>) of the frame the cutscene sprite shows: "characters/player/<path><NN>" -> path + frame number
bool csHairMeta(const Player &p, HairMeta *out) {
	if (!p.csSpr.data || p.csSpr.shown < 0) return false;
	std::string n = subs[p.csSpr.shown].name; const std::string pre = "characters/player/", preNB = "characters/player_no_backpack/", preBD = "characters/player_badeline/";
	if (n.compare(0, preBD.size(), preBD) == 0) n = "bd/" + n.substr(preBD.size());
	else if (n.compare(0, preNB.size(), preNB) == 0) n = "nb/" + n.substr(preNB.size());
	else if (n.compare(0, pre.size(), pre) == 0) n = n.substr(pre.size());
	else return false;
	size_t e = n.size(); while (e > 0 && isdigit((unsigned char)n[e - 1])) e--;
	if (e == n.size()) return false;
	int idx = atoi(n.c_str() + e); PathFrames *pf = findPath(n.substr(0, e).c_str());
	if (!pf || idx >= (int)pf->hair.size()) return false;
	*out = pf->hair[idx]; return true;
}
void Player::updateSprite() {
	if (csAnimOn) { csSpr.update(DT); return; }
	if (dashAttacking() && onGround && dashDirY == 0.f && !ducking && spdX != 0.f && moveX == -(int)sgn(spdX) && sceneOnInterval(0.02f)) dustBurst((float)x, (float)y, -PC_PI / 2.f); // UpdateSprite: the skid out of a dash
	int want;
	if (state == StStarFly) want = A_STARFLY;
	else if (state == StSwim) want = A_IDLE;
	else if (state == StClimb) want = lastClimbMove < 0 ? A_CLIMBUP : A_WALLSLIDE;
	else if (state == StDash || state == StRedDash || state == StBoost || state == StDreamDash) want = A_DASH;
	else if (ducking) want = apath(A_DUCK) && !apath(A_DUCK)->frames.empty() ? A_DUCK : A_IDLE;
	else if (onGround) {
		if (moveX != 0 && collideAt(x + facing, y)) want = A_PUSH;
		else if (fabsf(spdX) <= 25 && moveX == 0) want = input.moveY == -1 ? A_LOOKUP : (isTired() ? A_TIRED : A_IDLE);
		else if (spdX * moveX < 0) want = A_SKID;
		else want = A_RUN;
	} else if (wallSlideDir != 0) want = A_WALLSLIDE;
	else if (spdY < 0) want = fastJump ? A_JUMPFAST : A_JUMPSLOW;
	else if (fastJump || spdY >= 160.f || levelInSpace) { fastJump = true; want = A_FALLFAST; } else want = A_FALLSLOW; // Player.UpdateSprite: fastJump || Speed.Y >= 160 || Level.InSpace
	int prevAnim = anim, prevFrame = animFrame;
	if (want != anim) { anim = want; animFrame = 0; animTimer = 0; }
	if (state != StDummy) animRate = levelInSpace ? 0.5f : 1.f; // end of UpdateSprite: Sprite.Rate (not touched in state 11)
	const AnimDef &d = animDefs[anim];
	PathFrames *pf = apath(anim);
	int count = pf ? (d.to < 0 ? (int)pf->frames.size() : d.to - d.from + 1) : 1;
	if (d.delay > 0) {
		animTimer += DT * animRate;
		while (animTimer >= d.delay) {
			animTimer -= d.delay;
			if (animFrame + 1 < count) animFrame++;
			else if (d.loop) animFrame = 0;
		}
	}
	if (anim != prevAnim || animFrame != prevFrame) frameSfx();
}

int curFrameIndex(const Player &p) { return animDefs[p.anim].from + p.animFrame; }

void Player::deathOffset(float &ex, float &ey) { // the bounce tween: from + bounce * 24 * CubeOut(t), stopped at 0.75 of its 0.5 s; scale 1.5 -> 1
	ex = ey = 0.f;
	if (deathDX != 0.f || deathDY != 0.f) { float tt = deathPhase == 11 ? 0.375f - bodyWait : deathPhase >= 1 ? 0.375f : 0.f; float e = easeCubeOut(fminf(tt / 0.5f, 1.f)); ex = deathDX * 24.f * e; ey = deathDY * 24.f * e; deathScaleNow = 1.5f - e * 0.5f; }
}
void Player::updateHair() {
	float bpx = (float)x, bpy = (float)y, bsy = scaleY; int bfc = facing;
	if (dead) { float ex, ey; deathOffset(ex, ey); bpx = deathPX + ex; bpy = deathPY + ey; bsy = deathScaleNow; bfc = deathFace; } // PlayerHair keeps updating on the PlayerDeadBody: it follows Sprite.RenderPosition and Sprite.Scale
	if (!dead) { // Player.UpdateHair(applyGravity): the hair colour (NormalHairColor AC3232 / UsedHairColor 44B7FF / TwoDashesHairColor ff6def / FlashHairColor white)
		float tr, tg, tb;
		if (state == StStarFly) { // Hair.Color = Sprite.Color: starFlyColor ffd65c, blinking back to NormalHairColor in the last 0.5 s
			if (starTimer < 0.5f && sceneOnInterval(0.05f)) starBlink = !starBlink;
			if (starTimer >= 0.5f) starBlink = false;
			hcR = starBlink ? 172.f : 255.f; hcG = starBlink ? 50.f : 214.f; hcB = starBlink ? 50.f : 92.f;
		} else if (dashes == 0 && dashes < maxD()) {
			float k = fminf(1.f, 6.f * DT); // Color.Lerp(Hair.Color, UsedHairColor, 6 * dt)
			hcR += (68.f - hcR) * k; hcG += (183.f - hcG) * k; hcB += (255.f - hcB) * k; // UsedBadelineHairColor == UsedHairColor
		} else {
			if (lastDashes != dashes) { tr = tg = tb = 255.f; hairFlash = 0.12f; }
			else if (!(hairFlash > 0.f)) { if (dashes == 2) { tr = 255.f; tg = 109.f; tb = 239.f; } else if (plBd) { tr = 155.f; tg = 63.f; tb = 181.f; } else { tr = 172.f; tg = 50.f; tb = 50.f; } } // NormalBadelineHairColor 9B3FB5 / TwoDashesBadelineHairColor == TwoDashesHairColor
			else { tr = tg = tb = 255.f; hairFlash -= DT; }
			hcR = tr; hcG = tg; hcB = tb;
		}
		lastDashes = dashes;
	}
	PathFrames *pf = apath(anim);
	int fi = curFrameIndex(*this);
	float ox = 0, oy = 0;
	HairMeta cm;
	if (csAnimOn) { if (csHairMeta(*this, &cm)) { ox = (float)cm.x; oy = (float)cm.y; } }
	else if (pf && fi < (int)pf->hair.size()) { ox = (float)pf->hair[fi].x; oy = (float)pf->hair[fi].y; }
	hairX[0] = bpx + ox * bfc;
	hairY[0] = bpy - 9 * bsy + oy;
	float tx = hairX[0] - bfc * 0.5f * 2, ty = hairY[0] + 2;
	float px = hairX[0], py = hairY[0];
	for (int i = 1; i < hairCount; i++) {
		float m = (1 - (float)i / hairCount * 0.5f) * 64 * DT;
		float dx = tx - hairX[i], dy = ty - hairY[i], len = sqrtf(dx * dx + dy * dy);
		if (len <= m || len == 0) { hairX[i] = tx; hairY[i] = ty; }
		else { hairX[i] += dx / len * m; hairY[i] += dy / len * m; }
		dx = hairX[i] - px; dy = hairY[i] - py; len = sqrtf(dx * dx + dy * dy);
		if (len > 3) { hairX[i] = px + dx / len * 3; hairY[i] = py + dy / len * 3; }
		tx = hairX[i] - bfc * 0.5f; ty = hairY[i] + 2;
		px = hairX[i]; py = hairY[i];
	}
}

static void deathEffectDraw(float px, float py, uint32_t color, float ease, float cx, float cy) { // DeathEffect.Draw: eight hair sprites flying out and spinning, blinking between the hair colour and white
	if (hairSub < 0) return;
	uint32_t c2 = fmodf(floorf(ease * 10.f), 2.f) == 0.f ? color : 0xFFFFFFFFu;
	float num = ease < 0.5f ? 0.5f + ease : easeCubeOut(1.f - (ease - 0.5f) * 2.f);
	const Sub &u = subs[hairSub]; float ox = (float)u.w * 0.5f, oy = (float)u.h * 0.5f, len = easeCubeOut(ease) * 24.f;
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < 8; i++) {
			float a = ((float)i / 8.f + ease * 0.25f) * 2.f * PC_PI, vx = cosf(a) * len, vy = sinf(a) * len;
			float X = floorf(px + vx + 0.5f - cx), Y = floorf(py + vy + 0.5f - cy);
			if (pass == 0) { drawSub(hairSub, X - 1.f, Y, ox, oy, num, num, 0x000000FF); drawSub(hairSub, X + 1.f, Y, ox, oy, num, num, 0x000000FF); drawSub(hairSub, X, Y - 1.f, ox, oy, num, num, 0x000000FF); drawSub(hairSub, X, Y + 1.f, ox, oy, num, num, 0x000000FF); }
			else drawSub(hairSub, X, Y, ox, oy, num, num, c2);
		}
}
void Player::render(float cx, float cy) {
	if (starBloomOn) bloomAdd((float)x, (float)y - 6.f, starBloomA, 16.f); // starFlyBloom (a component: drawn by BloomRenderer whatever the player's visibility)
	if (!dead && assists().InvisibleMotion && inControl() && ((!onGround && state != StClimb && state != StSwim) || spdX * spdX + spdY * spdY > 800.f)) return; // Player.Render: Assists.InvisibleMotion
	float bodyX = (float)x, bodyY = (float)y;
	if (dead) {
		float ex = 0.f, ey = 0.f; deathOffset(ex, ey);
		if (deathFx) { deathEffectDraw(deathPX + ex, deathPY - 5.f + ey, ((uint32_t)(deathHR + 0.5f) << 24) | ((uint32_t)(deathHG + 0.5f) << 16) | ((uint32_t)(deathHB + 0.5f) << 8) | 0xFFu, fminf(deathFxT / 0.834f, 1.f), cx, cy); return; }
		if (!csAnimOn || csSpr.shown < 0) return;
		bodyX = deathPX + ex; bodyY = deathPY + ey; // the body (dead sprite + the hair nodes, which stay where they were)
	} else if (state == StIntroRespawn) { // IntroRespawn: the DeathEffect played backwards (introEase 1 -> 0) from the spawn point clamped into the room
		const Room &rm = map.rooms[curRoom]; float fx = fminf(fmaxf((float)x, (float)rm.left() + 40.f), (float)rm.right() - 40.f) - (float)x, fy = fminf(fmaxf((float)y, (float)rm.top() + 40.f), (float)rm.bottom() - 40.f) - (float)y;
		float ease = fmaxf(0.f, fminf(1.f, respawnLeft / 0.6f));
		deathEffectDraw((float)x + fx * ease, centerY() + fy * ease, ((uint32_t)(hcR + 0.5f) << 24) | ((uint32_t)(hcG + 0.5f) << 16) | ((uint32_t)(hcB + 0.5f) << 8) | 0xFFu, ease, cx, cy);
		return;
	}
	if (!visible) return;
	PathFrames *pf = apath(anim);
	int body = -1; bool hairVis = true; int hairFrame = 0;
	if (csAnimOn && csSpr.shown >= 0) {
		body = csSpr.shown; HairMeta cm;
		if (csHairMeta(*this, &cm)) { hairVis = cm.vis != 0; hairFrame = cm.frame; }
	} else {
		if (!pf || pf->frames.empty()) return;
		int fi = curFrameIndex(*this);
		if (fi >= (int)pf->frames.size()) fi = (int)pf->frames.size() - 1;
		body = pf->frames[fi];
		if (fi < (int)pf->hair.size()) { hairVis = pf->hair[fi].vis != 0; hairFrame = pf->hair[fi].frame; }
	}
	float bx = floorf(bodyX - cx), by = floorf(bodyY - cy);
	float sx = scaleX * facing, sy = scaleY;
	if (dead) { sx = deathScaleNow * deathFace; sy = deathScaleNow; hcR = (csSpr.frame == 0) ? 255.f : deathHR; hcG = (csSpr.frame == 0) ? 255.f : deathHG; hcB = (csSpr.frame == 0) ? 255.f : deathHB; } // PlayerDeadBody.Update: the hair is white on the first frame of the death animation
	uint32_t hairCol = ((uint32_t)(hcR + 0.5f) << 24) | ((uint32_t)(hcG + 0.5f) << 16) | ((uint32_t)(hcB + 0.5f) << 8) | 0xFFu;
	const int off[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
	const int hfc = dead ? deathFace : facing; const float hsc = dead ? deathScaleNow : fabsf(scaleX); // PlayerHair: Facing and |Sprite.Scale.X| (the dead body: its Facing and 1.5 -> 1 scale)
	for (auto &o : off) drawSub(body, bx + o[0], by + o[1], 16, 32, sx, sy, 0x000000FF);
	if (hairVis && hairSub >= 0) {
		for (int i = 0; i < hairCount; i++) {
			int s = (i == 0 && hairFrame < (int)bangs.size()) ? bangs[hairFrame] : hairSub;
			float num = 0.25f + (1 - (float)i / hairCount) * 0.75f;
			float hsx = (i == 0 ? (float)hfc : num) * hsc, hsy = num;
			float hx = i == 0 ? floorf(hairX[0]) : hairX[i], hy = i == 0 ? floorf(hairY[0]) : hairY[i];
			for (auto &o : off) drawSub(s, floorf(hx - cx) + o[0], floorf(hy - cy) + o[1], 5, 5, hsx, hsy, 0x000000FF);
		}
		for (int i = hairCount - 1; i >= 0; i--) {
			int s = (i == 0 && hairFrame < (int)bangs.size()) ? bangs[hairFrame] : hairSub;
			float num = 0.25f + (1 - (float)i / hairCount) * 0.75f;
			float hsx = (i == 0 ? (float)hfc : num) * hsc, hsy = num;
			float hx = i == 0 ? floorf(hairX[0]) : hairX[i], hy = i == 0 ? floorf(hairY[0]) : hairY[i];
			drawSub(s, floorf(hx - cx), floorf(hy - cy), 5, 5, hsx, hsy, hairCol);
		}
	}
	drawSub(body, bx, by, 16, 32, sx, sy);
	if (!dead && state == StStarFly && starAnim > 0.f && startStarFlyAnim && !startStarFlyAnim->frames.empty()) { // Player.Render: the white overlay of the "startStarFly" frames, tinted starFlyColor ffd65c * (frame / total frames)
		int nf = (int)startStarFlyAnim->frames.size(); float tot = (float)nf * 0.08f;
		int fr = (int)((tot - starAnim) / 0.08f); if (fr < 0) fr = 0; if (fr >= nf) fr = nf - 1;
		static int wh[8]; static bool whInit = false;
		if (!whInit) { whInit = true; for (int i = 0; i < 8; i++) { char nm[64]; snprintf(nm, sizeof nm, "characters/player/startStarFlyWhite%02d", i); wh[i] = findSub(nm); } }
		if (fr < 8 && wh[fr] >= 0) { plat_alpha = (float)fr / (float)nf; drawSub(wh[fr], bx, by, 16, 32, sx, sy, 0xFFD65CFFu); plat_alpha = 1.f; }
	}
	if (!dead && sweatSpr.data && sweatSpr.shown >= 0) { // sweatSprite (added after the Sprite, drawn on top): Scale = Sprite.Scale while idle, otherwise only the Y scale / the |X| follow it
		sweatSpr.scy = sy; sweatSpr.scx = sweatSpr.lastId == "idle" ? sx : fabsf(sx) * (sweatSpr.scx < 0.f ? -1.f : 1.f);
		sweatSpr.render((float)x, (float)y, cx, cy);
	}
}
