// player.h - declarations from core/player.cpp that other modules use.
#pragma once

enum { A_IDLE, A_LOOKUP, A_RUN, A_PUSH, A_DASH, A_JUMPSLOW, A_FALLSLOW, A_JUMPFAST, A_FALLFAST,
       A_DUCK, A_CLIMBUP, A_WALLSLIDE, A_SKID, A_TIRED, A_STARFLY, A_COUNT };
struct AnimDef { const char *path; int from, to; float delay; bool loop; };
extern const AnimDef animDefs[A_COUNT];
extern PathFrames *animPath[A_COUNT];
extern PathFrames *animPathBD[A_COUNT];
extern bool plBd , plBdPending , plBdNext;
extern PathFrames *animPathNB[A_COUNT];
extern bool invBackpack;
PathFrames *apath(int a);
enum { StNormal = 0, StClimb = 1, StDash = 2, StSwim = 3, StBoost = 4, StSummitLaunch = 10, StDummy = 11, StIntroWalk = 12, StIntroJump = 13, StIntroWake = 15, StRedDash = 5, StHitSquash = 6, StLaunch = 7, StPickup = 8, StDreamDash = 9, StIntroRespawn = 14, StFlingBird = 24, StBirdDash = 16, StReflectionFall = 18, StStarFly = 19, StTempleFall = 20, StCassetteFly = 21, StAttract = 22, StFrozen = 17 };
void levelShake(float time);
void levelDirectionalShake(float dx, float dy, float time);
void birdGuiRender(float cx, float cy);
void deathWipeStart(bool wipeIn);
void entryWipeStart();
void deathVisualsUpdate();
void deathWipeRender();
Coro templeFallRoutine();
Coro reflectionFallRoutine();
Coro cassetteFlyRoutine();
bool reflectionFallSpinnerSmash(int l, int t, int r, int b);
void crystalDebrisUpdate();
void crystalDebrisRender(float cx, float cy);
void clearEntSprites();
extern float freezeTimer;
extern bool deathPrevA;
extern bool levelFrozen;
extern bool cassDone;
void cassCollectStart(const struct Ent &e);
bool cassCollectUpdate(const Input &live);
void cassCollectRenderItem(float cx, float cy);
void cassCollectHud();
int flingBirdPlayerUpdate();
void fwFlingClear();
void fwFlingRoomLoaded();
void flingBirdLightningRemoved();
void flingBirdLoad(struct Ent &e);
void flingBirdUpdate(int i);
void flingBirdDraw(const struct Ent &e, float cx, float cy, bool front);
void flingBirdOnPlayer(int i, int hl, int ht, int hr, int hb);
void birdPathLoad(struct Ent &e);
void birdPathUpdate(int i);
void birdPathDraw(const struct Ent &e, float cx, float cy, bool front);
void birdPathTriggerEnter(int i);
void flingIntroLoad(struct Ent &e);
void flingIntroUpdate(int i);
void flingIntroDraw(const struct Ent &e, float cx, float cy, bool front);
void flingIntroOnPlayer(int i, int hl, int ht, int hr, int hb);
void pufferClear();
void pufferLoad(struct Ent &e);
void pufferUpdate(int i);
void pufferDraw(const struct Ent &e, float cx, float cy, bool front);
void pufferOnPlayer(int i, int hl, int ht, int hr, int hb);
void moonClear();
void moonRoomLoaded();
void moonLoad(struct Ent &e);
void moonUpdate(int i);
void moonDraw(const struct Ent &e, float cx, float cy, bool front);
void moonOnPlayer(int i, int hl, int ht, int hr, int hb);
void powerNumLoad(struct Ent &e);
void powerNumUpdate(int i);
void powerNumDraw(const struct Ent &e, float cx, float cy, bool front);
void pcLoad(struct Ent &e);
void pcUpdate(int i);
void pcDraw(const struct Ent &e, float cx, float cy, bool front);
void playbackClear();
void playbackRoomLoaded();
void pbLoad(struct Ent &e);
void kpcLoad(struct Ent &e);
void wdmLoad(struct Ent &e);
void pbUpdate(int i);
void kpcUpdate(int i);
void wdmUpdate(int i);
void detachUpdate(int i);
void pbDraw(const struct Ent &e, float cx, float cy, bool front);
void kpcDraw(const struct Ent &e, float cx, float cy, bool front);
void wdmDraw(const struct Ent &e, float cx, float cy, bool front);
void flingBirdOnOut(float t);
void evilOnOut(float f);
void pgLoad(struct Ent &e);
void pgUpdate(int i);
void pgDraw(const struct Ent &e, float cx, float cy, bool front);
void pgClear();
void gliderLoad(struct Ent &e);
void gliderUpdate(int i);
void gliderDraw(const struct Ent &e, float cx, float cy, bool front);
void floatyDash(struct Ent &e, int dx, int dy);
void clearFloaty();
void floatyUpdate(int i);
void floatyLoad(struct Ent &e);
void springSpriteUpdate(struct Ent &e);
void springBounceAnim(struct Ent &e);
bool springSpriteDraw(const struct Ent &e, float cx, float cy, uint32_t tint);
void refillSpriteUpdate(struct Ent &e);
bool refillSpriteDraw(const struct Ent &e, float cx, float cy);
extern int cassHold;
extern int cassCtlX , cassCtlY , cassTgtX , cassTgtY;
extern bool cassNodes;
void cassetteAdvance(float t);
void celesteFreeze(float t);
bool gliderSlowFall();
void gliderWindMove(float mx, float my);
bool gliderPickupBoost();
bool theoBlocksRightExit();
bool theoHolding();
bool theoTryPickup();
void playerThrow();
void playerDrop();
void playerCarry();
bool waterAt(int l, int t, int r, int b);
Coro pickupRoutine();
Coro introJumpRoutine();
Coro introWalkRoutine();
Coro birdDashRoutine();
void csCancelAll();
extern float nextTransitionDuration;
void carryAnimStep();
void carryAnimDecide();
struct Player;
void audioTriggers(const Player &p);
void cheatListenerOnRoom();
void cheatListenerTick(const struct Input &live);
void sessLevelLoadHook(bool fromTransition);
void sessReloadHook();
void oldStatsCapture(int mapIdx);
void countJump();
void countWallJump();
void countDash();
void sessUpdateLevelStartDashes();
float sessBloomAddGet();
void sessBloomAddSet(float v);
void trailAddSprite(const struct Sprite &spr, float x, float y, float sx, float sy, uint32_t color, int depth, float duration, const struct BHair *bh = nullptr);
struct Player;
void playerCreateTrail(const Player &p);
void trailClear();
int wdmWallSurface(int l, int r, int yb);
extern SoundSource wallSlideSfx, swimSurfaceLoopSfx, dreamSfxLoop, starFlyLoopSfx, starFlyWarningSfx;
extern bool wasDuckingSfx;
extern bool levelInSpace;
struct Player {
	int x = 0, y = 0; float remX = 0, remY = 0;
	float spdX = 0, spdY = 0;
	int state = StNormal;
	int facing = 1; bool ducking = false; bool visible = true; // Entity.Visible (CS02_Ending hides the player at the payphone)
	bool onGround = false, wasOnGround = false;
	float jumpGraceTimer = 0, varJumpTimer = 0, varJumpSpeed = 0, maxFall = 160;
	float dashCooldownTimer = 0, dashRefillCooldownTimer = 0, dashAttackTimer = 0;
	float wallSlideTimer = 1.2f; int wallSlideDir = 0;
	float forceMoveXTimer = 0; int forceMoveX = 0; int moveX = 0;
	float stamina = 110; float wallBoostTimer = 0; int wallBoostDir = 0;
	Sprite sweatSpr; bool sweatInit = false; // Player.sweatSprite (SpriteBank "player_sweat": idle / climb / climbLoop / still / jump / danger)
	void sweatPlay(const char *id, bool restart = false) { if (!sweatInit) { sweatInit = true; sweatSpr.create("player_sweat"); } if (sweatSpr.data) sweatSpr.play(id, restart); }
	void sweatDanger(const char *state) { if (stamina <= 20.f) sweatPlay("danger"); else sweatPlay(state); } // PlaySweatEffectDangerOverride
	float wallSpeedRetentionTimer = 0, wallSpeedRetained = 0;
	float climbNoMoveTimer = 0; int lastClimbMove = 0; int hopWaitX = 0; float hopWaitXSpeed = 0;
	bool muffleLanding = false; float playFootstepOnLand = 0.f; // Player.MuffleLanding (a teleport / the Farewell moon landing), playFootstepOnLand
	int climbHopSolid = -1, climbHopSolidX = 0, climbHopSolidY = 0; int climbTriggerDir = 0;
	int dashes = 1, maxDashes = 1;
	float dashDirX = 0, dashDirY = 0, beforeDashX = 0, beforeDashY = 0;
	int dashPhase = 0; float dashTimer = 0; bool dashStartedOnGround = false;
	bool autoJump = false; float autoJumpTimer = 0;
	float lastAimX = 1, lastAimY = 0;
	bool fastJump = false;
	// Actor.LiftSpeed with grace time
	float curLiftX = 0, curLiftY = 0, lastLiftX = 0, lastLiftY = 0, liftTimer = 0;
	float scaleX = 1, scaleY = 1;
	int anim = A_IDLE, animFrame = 0; float animTimer = 0;
	// Cutscene animation (Player.Sprite.Play(name) with DummyAutoAnimate = false): any animation of the "player" sprite bank entry.
	Sprite csSpr; bool csAnimOn = false;
	int csMode = 0; // the bank csSpr was made from: 0 player, 1 player_no_backpack, 2 player_badeline (PlayerSprite.Mode)
	static int csWantMode() { return plBd ? 2 : !invBackpack ? 1 : 0; }
	void csMake() { csMode = csWantMode(); csSpr.create(csMode == 2 ? "player_badeline" : csMode == 1 ? "player_no_backpack" : "player"); if (!csSpr.data) csSpr.create("player"); }
	void csPlay(const char *name) { if (!csSpr.data || csMode != csWantMode()) csMake(); if (!csSpr.data) return; csAnimOn = true; csSpr.play(name); }
	// Player.ResetSprite(mode): a new PlayerSprite that keeps the current animation id and frame
	void resetSprite(bool bd) {
		plBd = bd; plat_pages_badeline(bd);
		if (csSpr.data) { std::string id = csSpr.currentId; int fr = csSpr.frame; csMake(); if (!id.empty() && csSpr.has(id)) { csSpr.play(id); if (csSpr.cur && fr < (int)csSpr.cur->frames.size()) { csSpr.frame = fr; csSpr.shown = csSpr.cur->frames[(size_t)fr]; } } }
	}
	void csAuto() { csAnimOn = false; } // DummyAutoAnimate = true: the state machine picks the animation again
	float hairX[8], hairY[8]; int hairCount = 4;
	float deathScaleNow = 1.f;
	float hcR = 172.f, hcG = 50.f, hcB = 50.f, hairFlash = 0.f; int lastDashes = 1; bool starBlink = false; // Hair.Color (starts at NormalHairColor AC3232), hairFlashTimer, lastDashes
	bool dead = false; float deadTimer = 0;
	float deathDX = 0, deathDY = 0, deathPX = 0, deathPY = 0, deathHR = 172.f, deathHG = 50.f, deathHB = 50.f, deathFxT = 0; int deathFace = 1; bool deathFx = false; // PlayerDeadBody (display only): bounce vector, Position, initialHairColor, DeathEffect clock, Facing
	bool deathGone = false; /* the dead Player left the entity list (first Scene.Update after Die) */ bool deathBounce = false; int deathFrame = 0, preDeathState = 0, deathPhase = 0, wipeN = 0; float bodyWait = 0; float respawnLeft = 0; // PlayerDeadBody timeline, state 14 respawn tween
	// Holdable carrying (TheoCrystal)
	float minHoldTimer = 0, carryX = 0, carryY = 0; bool holdCannotDuck = false;
	float gliderBoostTimer = 0, gliderBoostX = 0, gliderBoostY = 0; bool windMovedUp = false; // Player.gliderBoostTimer / gliderBoostDir (Holdable.SlowFall boost on pickup), windMovedUp
	Coro stateCo; int pickTw = -1; // the StateMachine's persistent coroutine (StPickup) and its Tween component
	int cAnim = 0, cFrame = 0, cTexKind = 0, cTexFrame = 0; float cTimer = 0; bool cAnimating = false; // carry-animation tracker
	int ignoreSolid = -1; // solid currently pushing/carrying us (Collidable = false during its move)
	// boosters, red dash, dream dash, feathers, bumper launches
	float boostX = 0, boostY = 0, boostWait = 0; bool boostRed = false; int curBooster = -1, boostPhase = 0;
	bool calledDashEvents = false;
	int dreamBlk = -1; float dreamCanEnd = 0; bool dreamJump = false;
	float starTimer = 0, starLerp = 0, starLastX = 1, starLastY = 0, starWait = 0, starAnim = 0; bool starTransforming = false; int starPhase = 0;
	float starBloomA = 0; bool starBloomOn = false; // starFlyBloom: BloomPoint((0, -6), Alpha, 16), Visible while flying
	float squashTimer = 0, explodeBoostTimer = 0, explodeBoostSpeed = 0;
	int redPhase = 0;
	float centerY() const { return y + (hbT() + hbB()) / 2.0f; }
	void moveToX(float tx) { moveH(tx - (x + remX), false); }
	void moveToY(float ty) { moveV(ty - (y + remY), false); }
	float swapCancelX = 1, swapCancelY = 1; void callDashEvents(); void boostEnd(); int boostUpdate(); void boostCoroutine();
	void redDashBegin(); int redDashUpdate(); void redDashCoroutine();
	int hitSquashUpdate(); int launchUpdate(); int templeFallUpdate(); int reflectionFallUpdate();
	float cfT = 0, cfBx = 0, cfBy = 0, cfCx = 0, cfCy = 0, cfEx = 0, cfEy = 0; // Player.cassetteFlyCurve (SimpleCurve begin / control / end) and cassetteFlyLerp
	void startCassetteFly(float tx, float ty, float cx, float cy); // Player.StartCassetteFly(targetPosition, control)
	void startAttract(float ax, float ay); int attractUpdate(); bool atAttract() const; void finalBossPushLaunch(int dir); // 6A finalBoss
	bool dreamDashCheck(int dx, int dy); void dreamDashBegin(); void dreamDashEnd(); int dreamDashUpdate(); bool dreamDashedIntoSolid();
	bool startStarFly(); void starFlyBegin(); void starFlyEnd(); int starFlyUpdate(); void starFlyCoroutine();
	bool swimCheck() const; bool swimUnderwater() const; void swimBegin(); int swimUpdate(); int dummyUpdate(); int introTimer = 0; bool justRespawned = false, jrWindBlock = false; int summitLaunchUpdate(); bool hasLaunchApproach = false; float launchApproachX = 0; void badelineBoostLaunch(float atX); bool dummyGravity = true; float animRate = 1.f; /* Sprite.Rate */ float summitTargetX = 0, summitPT = 0; int prevState = 0; bool dummyAutoAnimate = true; int introWalkDir = 1;
	void boost(int booster, bool red); void pointBounce(float fx, float fy); void explodeLaunch(float fx, float fy, bool snapUp = true, bool sidesOnly = false); float lastLaunchX = 0, lastLaunchY = 0;

	bool starHitbox = false; // StarFly state uses an 8x8 hitbox
	float attractX = 0, attractY = 0; // Player.StartAttract (state 22, 6A): the reel-in target
	int hbT() const { return starHitbox ? -10 : ducking ? -6 : -11; }
	int hbB() const { return starHitbox ? -2 : 0; }
	int hitH() const { return hbB() - hbT(); }
	int left() const { return x - 4; } int right() const { return x + 4; }
	int top() const { return y + hbT(); } int bottom() const { return y + hbB(); }
	int solidAtPos(int px, int py) const { return solidFirst(px - 4, py + hbT(), px + 4, py + hbB(), ignoreSolid); }
	bool collideAt(int px, int py) const { return solidAtPos(px, py) != -1; }
	bool canUnDuckAt(int px, int py) const { return !solidAny(px - 4, py - 11, px + 4, py, ignoreSolid); }
	bool canUnDuck() const { return !ducking || canUnDuckAt(x, y); }
	bool isTired() const { return checkStamina() < 20; }
	float checkStamina() const { return wallBoostTimer > 0 ? stamina + 27.5f : stamina; }
	bool canDash() const { return input.dashPressed() && dashCooldownTimer <= 0 && dashes > 0 && !(talkOwner >= 0 && input.talkPressed()); }
	bool canRetry() const { return !(state >= 12 && state <= 15) && state != 18 && state != 25; } // Player.CanRetry
	bool inControl() const { return !(state == 11 || state == 12 || state == 13 || state == 14 || state == 15 || state == 16 || state == 17 || state == 23 || state == 25); }
	bool dashAttacking() const { return dashAttackTimer > 0 || state == StRedDash; }
	bool superWallJumpAngleCheck() const { return fabsf(dashDirX) <= 0.2f && dashDirY <= -0.75f; }
	bool onGroundAt(int px, int py) const {
		if (collideAt(px, py + 1)) return true;
		return jumpThruOutside(px - 4, py + 1 + hbT(), px + 4, py + 1 + hbB(), py + hbT(), py + hbB()) >= 0;
	}
	// Player.CollideCheck<Spikes>(Position): the current Collider against the Spikes colliders
	bool spikeCollide(int px, int py) const {
		for (const Ent &e : ents) {
			if (e.removed || !e.collidable) continue;
			int l2, t2, r2, b2;
			if (e.type == E_SPIKEU) { l2 = e.x; t2 = e.y - 3; r2 = e.x + e.w; b2 = e.y; }
			else if (e.type == E_SPIKED) { l2 = e.x; t2 = e.y; r2 = e.x + e.w; b2 = e.y + 3; }
			else if (e.type == E_SPIKEL) { l2 = e.x - 3; t2 = e.y; r2 = e.x; b2 = e.y + e.h; }
			else if (e.type == E_SPIKER) { l2 = e.x; t2 = e.y; r2 = e.x + 3; b2 = e.y + e.h; }
			else continue;
			if (overlap(px - 4, py + hbT(), px + 4, py + hbB(), l2, t2, r2, b2)) return true;
		}
		return false;
	}

	void liftGet(float *lx, float *ly) const {
		if (curLiftX == 0 && curLiftY == 0) { *lx = lastLiftX; *ly = lastLiftY; } else { *lx = curLiftX; *ly = curLiftY; }
	}
	void liftSet(float lx, float ly) {
		curLiftX = lx; curLiftY = ly;
		if (lx != 0 || ly != 0) { lastLiftX = lx; lastLiftY = ly; liftTimer = 0.16f; }
	}
	void liftBoost(float *bx, float *by) const {
		float lx, ly; liftGet(&lx, &ly);
		if (fabsf(lx) > 250) lx = 250.0f * sgn(lx);
		if (ly > 0) ly = 0; else if (ly < -130) ly = -130;
		*bx = lx; *by = ly;
	}
	void addLiftBoost() { float bx, by; liftBoost(&bx, &by); spdX += bx; spdY += by; }

	const Room &room() const { return map.rooms[curRoom]; }
	bool climbBoundsCheck(int dir) const {
		return left() + dir * 2 >= room().left() && right() + dir * 2 < room().right();
	}
	bool climbBlock(int dx, int dy) const { return climbBlockRect(left() + dx, top() + dy, right() + dx, bottom() + dy); } // ClimbBlocker.Check(Position + (dx, dy))
	bool climbEdge(int dx) const { return climbEdgeRect(left() + dx, top(), right() + dx, bottom()); } // ClimbBlocker.EdgeCheck(dir)
	bool wallBoosting = false;
	bool climbCheck(int dir, int yAdd = 0) const { return climbBoundsCheck(dir) && !climbBlock(facing * 2, yAdd) && collideAt(x + dir * 2, y + yAdd); }
	bool wallJumpCheck(int dir) const {
		int num = (dashAttacking() && dashDirX == 0 && dashDirY == -1) ? 5 : 3;
		return climbBoundsCheck(dir) && !climbEdge(dir * num) && collideAt(x + dir * num, y);
	}
	bool slipCheck(float addY = 0) const {
		int px = facing == 1 ? right() : left() - 1;
		int py = top() + (int)(4 + addY);
		return !solidPoint(px, py) && !solidPoint(px, top() + (int)(-4 + addY));
	}
	// LedgeBlocker components (spikes, static spinners): mode 0 = climb hop (player shifted facing*8), 1 = jumpthru boost (up 2), 2 = dash correction (hurtbox shifted by dx,dy)
	bool ledgeBlocked(int mode, int dx, int dy) const;
	bool climbHopBlocked() const { return ledgeBlocked(0, facing * 8, 0) || collideAt(x, y - 6); }
	bool isRidingSolid(const Ent &s) const {
		auto at = [&](int px, int py) { return overlap(px - 4, py + hbT(), px + 4, py + hbB(), s.l(), s.t(), s.r(), s.b()); };
		if (state == StDreamDash) return at(x, y); // Player.IsRiding(Solid): State 9 -> CollideCheck(solid) at Position
		if (state == StClimb || state == StHitSquash) return at(x + facing, y);
		if (climbTriggerDir != 0) return at(x + climbTriggerDir, y);
		return at(x, y + 1);
	}

	// Actor.NaiveMove (TreatNaive riders of a moving Solid: the dream-dashing player): movementCounter += amount, Position += Round(counter), no collision
	void naiveMove(float ax, float ay) {
		remX += ax; remY += ay;
		int mx = roundEven(remX), my = roundEven(remY);
		x += mx; y += my; remX -= (float)mx; remY -= (float)my;
	}
	void spawn(int sx, int sy) {
		Player fresh; *this = fresh;
		plBd = assists().PlayAsBadeline; plBdPending = false; plat_pages_badeline(plBd); // Player ctor: if (Assists.PlayAsBadeline) spriteMode = MadelineAsBadeline; Hair.Color = NormalBadelineHairColor
		if (plBd) { hcR = 155.f; hcG = 63.f; hcB = 181.f; } // BadelineOldsite.HairColor 9B3FB5
		x = sx; y = sy; maxDashes = invDashes; dashes = maxD(); lastDashes = dashes; hiccupReseed(); // Dashes = MaxDashes; a new Level re-creates Level.HiccupRandom
		for (int i = 0; i < 8; i++) { hairX[i] = (float)x; hairY[i] = (float)(y - 9); }
	}

	// ---------------------------------------------------------- collisions
	void onCollideH(int hit);
	void onCollideV(int hit);
	void rebound(int dir) {
		spdX = dir * 120.0f; spdY = -120; varJumpSpeed = spdY; varJumpTimer = 0.15f;
		autoJump = true; autoJumpTimer = 0; dashAttackTimer = 0; gliderBoostTimer = 0; wallSlideTimer = 1.2f; wallBoostTimer = 0;
		forceMoveXTimer = 0; lowFrictionStopTimer = 0.15f; setState(StNormal);
	}
	// Actor.MoveHExact / MoveVExact; collide=false for moves made without an OnCollide callback
	bool moveHExact(int move, bool collide = true) {
		int s = sgn((float)move);
		while (move) {
			int hit = solidAtPos(x + s, y);
			if (getenv("MVDBG") && frameCounter + 67 >= 1397 && frameCounter + 67 <= 1399) { fprintf(stderr, "f%d x=%d y=%d tryx=%d hit=%d type=%d", frameCounter + 67, x, y, x + s, hit, hit >= 0 ? ents[hit].type : -9); if (hit >= 0) fprintf(stderr, " ent %d,%d %dx%d", ents[hit].x, ents[hit].y, ents[hit].w, ents[hit].h); fprintf(stderr, "%c", 10); }
			if (hit != -1) { remX = 0; if (collide) onCollideH(hit); return true; }
			x += s; move -= s;
		}
		return false;
	}
	bool moveVExact(int move, bool collide = true) {
		int s = sgn((float)move);
		while (move) {
			int hit = solidAtPos(x, y + s);
			if (hit == -1 && move > 0) {
				int jt = jumpThruOutside(x - 4, y + s + hbT(), x + 4, y + s + hbB(), y + hbT(), y + hbB());
				if (jt >= 0) hit = jt;
			}
			if (hit != -1) { remY = 0; if (collide) onCollideV(hit); return true; }
			y += s; move -= s;
		}
		return false;
	}
	bool moveH(float amt, bool collide = true) {
		remX += amt; int move = roundEven(remX);
		if (!move) return false;
		remX -= move; return moveHExact(move, collide);
	}
	bool moveV(float amt, bool collide = true) {
		if (getenv("MVV")) fprintf(stderr, "mv f%d c%d amt=%.5f remY=%.5f y=%d spdY=%.3f\n", frameCounter + 59, game_tas_cursor(), amt, remY, y, spdY);
		remY += amt; int move = roundEven(remY);
		if (!move) return false;
		remY -= move; return moveVExact(move, collide);
	}

	// ---------------------------------------------------------- jumps
	// Player.Play: positioned at Entity.Center, with the raining parameter (Level.Raining = lvRaining, set by RainFG)
	// Platform.GetStepSoundIndex / GetLandSoundIndex under the feet (SolidTiles: BottomCenter, then BottomLeft, BottomRight, +4 px);
	// any other platform contributes its SurfaceSoundIndex (8 unless set). -1: nothing to stand on.
	int stepSurface() const {
		int by = y + hbB() + 4, v = surfaceIndexAt(x, by);
		if (v < 0) v = surfaceIndexAt(left(), by);
		if (v < 0) v = surfaceIndexAt(right(), by);
		if (v < 0) v = wdmWallSurface(left(), right(), y + hbB()); // the cafe's front wall Solid (SurfaceSoundIndex 42)
		return v >= 0 ? v : (onGround ? 8 : -1);
	}
	// Platform.GetWallSoundIndex: the tile at Center + (side * 8), then 6 px up / down
	int wallSurface(int side) const {
		int cy = y + (hbT() + hbB()) / 2, v = surfaceIndexAt(x + side * 8, cy);
		if (v < 0) v = surfaceIndexAt(x + side * 8, cy - 6);
		if (v < 0) v = surfaceIndexAt(x + side * 8, cy + 6);
		return v >= 0 ? v : 8;
	}
	void frameSfx() { // Sprite.OnFrameChange of the player sprite (footsteps and hand holds)
		if (dead) return;
		if ((anim == A_RUN && (animFrame == 0 || animFrame == 6)) || (anim == A_PUSH && (animFrame == 8 || animFrame == 15))) {
			int si = stepSurface();
			if (si >= 0 || onGround) sfx("event:/char/madeline/footstep", "surface_index", (float)(si < 0 ? 0 : si));
		} else if (anim == A_CLIMBUP && animFrame == 5) sfx("event:/char/madeline/handhold", "surface_index", (float)wallSurface(facing));
		if (anim == A_PUSH && (animFrame == 8 || animFrame == 15)) dustBurstFG((float)x + (float)((0 - facing) * 5), (float)y - 1.f, atan2f(-0.5f, (float)(0 - facing)), 1, 0.f); // Dust.BurstFG(Position + ((0 - Facing) * 5, -1), Angle((0 - Facing, -0.5)), 1, 0)
	}
	EventInstance *sfx(const char *path, const char *param = nullptr, float value = 0) {
		return Audio::Play(path, (float)x, (float)y + (hbT() + hbB()) * 0.5f, param, value, "raining", lvRaining ? 1.f : 0.f);
	}
	void createWallSlideParticles(int dir) { // Player.CreateWallSlideParticles
		if (!sceneOnInterval(0.01f)) return;
		const PType &pt = dustFromSurface(wallSurface(dir)); float num = (&pt == &PT_Dust) ? 5.f : 2.f;
		dustBurst((float)x + (dir != 1 ? -num : num), centerY() + 4.f, -PC_PI / 2.f, 1, &pt);
	}
	int pendingState = 0; // the state setState is switching to (read by the end callbacks)
	bool wasDashB = false; // Player.wasDashB: the dash started with two dashes
	float dashTrailTimer = 0.f; int dashTrailCounter = 0; // Player.dashTrailTimer / dashTrailCounter (the super-dash / second dash trail)
	void createTrail() const { playerCreateTrail(*this); } // Player.CreateTrail
	float lowFrictionStopTimer = 0, hiccupTimer = 0; bool canCurveDash = false; // Player.lowFrictionStopTimer / hiccupTimer / canCurveDash (assists)
	int maxD() const { return (assists().DashMode != 0 && !levelInCutscene()) ? 2 : maxDashes; } // Player.MaxDashes (maxDashes = Inventory.Dashes)
	void climbTrigger(int dir) { climbTriggerDir = dir; } // Player.ClimbTrigger
	void hiccupJump(); void dashAssistInit(); // assist.cpp
	void jump(bool playSfx = true, bool particles = true) {
		countJump();
		input.consumeJump(); jumpGraceTimer = 0; varJumpTimer = 0.2f; autoJump = false;
		dashAttackTimer = 0; gliderBoostTimer = 0; wallSlideTimer = 1.2f; wallBoostTimer = 0;
		spdX += 40.0f * moveX; spdY = -105; addLiftBoost(); varJumpSpeed = spdY;
		if (playSfx) { float lbx, lby; liftBoost(&lbx, &lby); if (lbx * lbx + lby * lby >= 10000.f && spdX * spdX + spdY * spdY >= 48400.f) sfx("event:/char/madeline/jump_assisted"); } // LaunchedBoostCheck: launched
		if (playSfx) { if (dreamJump) sfx("event:/char/madeline/jump_dreamblock"); else sfx("event:/char/madeline/jump"); }
		scaleX = 0.6f; scaleY = 1.4f;
		if (particles) dustBurst((float)x, (float)y, -PC_PI / 2.f, 4, &dustFromSurface(stepSurface())); // Dust.Burst(BottomCenter, -PI / 2, 4, DustParticleFromSurfaceIndex(index))
	}
	void superJump() {
		countJump();
		bool hyper = ducking;
		input.consumeJump(); jumpGraceTimer = 0; varJumpTimer = 0.2f; autoJump = false;
		dashAttackTimer = 0; gliderBoostTimer = 0; wallSlideTimer = 1.2f; wallBoostTimer = 0;
		spdX = 260.0f * facing; spdY = -105; addLiftBoost();
		sfx("event:/char/madeline/jump");
		gliderBoostTimer = 0.55f; // SuperJump: gliderBoostTimer = 0.55 and gliderBoostDir (3 PI / 16 up when ducking, PI / 4 otherwise)
		if (ducking) { ducking = false; spdX *= 1.25f; spdY *= 0.5f; sfx("event:/char/madeline/jump_superslide"); gliderBoostX = cosf(-PC_PI * 3.f / 16.f); gliderBoostY = sinf(-PC_PI * 3.f / 16.f); }
		else { gliderBoostX = cosf(-PC_PI / 4.f); gliderBoostY = sinf(-PC_PI / 4.f); sfx("event:/char/madeline/jump_super"); }
		varJumpSpeed = spdY; scaleX = 0.6f; scaleY = 1.4f;
		dustBurst((float)x, (float)y, -PC_PI / 2.f, 4, &dustFromSurface(stepSurface()));
		game_log(hyper ? "hyper" : "super");
	}
	void wallLift(int dir) {
		float lx, ly; liftGet(&lx, &ly);
		if (lx == 0 && ly == 0) {
			int s = solidFirst(x - 4 - 3 * dir, y + hbT(), x + 4 - 3 * dir, y + hbB());
			if (s >= 0) liftSet(ents[s].liftX, ents[s].liftY);
		}
	}
	void wallJumpDust(int dir, int surf) { // the Dust.Burst pair of WallJump / SuperWallJump: dir == -1 -> from the right wall
		if (dir == -1) dustBurst((float)x + 2.f, centerY(), PC_PI * -3.f / 4.f, 4, &dustFromSurface(surf));
		else dustBurst((float)x - 2.f, centerY(), -PC_PI / 4.f, 4, &dustFromSurface(surf));
	}
	void wallJump(int dir) {
		countWallJump();
		ducking = false; input.consumeJump(); jumpGraceTimer = 0; varJumpTimer = 0.2f; autoJump = false;
		dashAttackTimer = 0; gliderBoostTimer = 0; wallSlideTimer = 1.2f; wallBoostTimer = 0; lowFrictionStopTimer = 0.15f;
		if (gliderSlowFall()) { forceMoveX = dir; forceMoveXTimer = 0.26f; } // Holding.SlowFall: a longer forced move away from the wall
		else if (moveX != 0) { forceMoveX = dir; forceMoveXTimer = 0.16f; }
		wallLift(dir);
		spdX = 130.0f * dir; spdY = -105; addLiftBoost(); varJumpSpeed = spdY;
		sfx("event:/char/madeline/landing", "surface_index", (float)wallSurface(-dir));
		dreamFootstepRipple(x - dir * 4 - 4, y + hbT(), x - dir * 4 + 4, y + hbB(), (float)(x + dir * 3), (float)(y - 4)); // Jump: CollideAll<Platform>(Position - UnitX * dir * 4) is a DreamBlock -> FootstepRipple(Position + (dir * 3, -4))
		sfx(dir < 0 ? "event:/char/madeline/jump_wall_right" : "event:/char/madeline/jump_wall_left");
		scaleX = 0.6f; scaleY = 1.4f;
		wallJumpDust(dir, wallSurface(-dir));
	}
	void superWallJump(int dir) {
		countWallJump();
		ducking = false; input.consumeJump(); jumpGraceTimer = 0; varJumpTimer = 0.25f; autoJump = false;
		dashAttackTimer = 0; gliderBoostTimer = 0; wallSlideTimer = 1.2f; wallBoostTimer = 0;
		gliderBoostTimer = 0.55f; gliderBoostX = 0; gliderBoostY = -1; // SuperWallJump: gliderBoostDir = -UnitY
		spdX = 170.0f * dir; spdY = -160; addLiftBoost(); varJumpSpeed = spdY;
		sfx(dir < 0 ? "event:/char/madeline/jump_wall_right" : "event:/char/madeline/jump_wall_left");
		sfx("event:/char/madeline/jump_superwall");
		scaleX = 0.6f; scaleY = 1.4f;
		wallJumpDust(dir, wallSurface(-dir));
		game_log("wallbounce");
	}
	void climbJump() {
		if (!onGround) { stamina -= 27.5f; sweatPlay("jump", true); }
		jump(false, false);
		sfx(facing == 1 ? "event:/char/madeline/jump_climb_right" : "event:/char/madeline/jump_climb_left");
		{ int surf = wallSurface(facing); if (facing == 1) dustBurst((float)x + 2.f, centerY(), PC_PI * -3.f / 4.f, 4, &dustFromSurface(surf)); else dustBurst((float)x - 2.f, centerY(), -PC_PI / 4.f, 4, &dustFromSurface(surf)); }
		if (moveX == 0) { wallBoostDir = -facing; wallBoostTimer = 0.2f; }
	}
	void climbHop() {
		playFootstepOnLand = 0.5f; // ClimbHop: playFootstepOnLand = 0.5
		climbHopSolid = solidAtPos(x + facing, y);
		if (climbHopSolid >= 0) { climbHopSolidX = ents[climbHopSolid].x; climbHopSolidY = ents[climbHopSolid].y; }
		if (climbHopSolid != -1) { hopWaitX = facing; hopWaitXSpeed = facing * 100.0f; }
		else { hopWaitX = 0; spdX = facing * 100.0f; }
		lowFrictionStopTimer = 0.15f; spdY = fminf(spdY, -120); forceMoveX = 0; forceMoveXTimer = 0.2f; fastJump = false;
		sfx("event:/char/madeline/climb_ledge");
	}
	void refillDash() { if (dashes < maxD()) dashes = maxD(); }
	void refillDashChecked() { if (!noRefills) refillDash(); } // call sites guarded by Inventory.NoRefills

	// ---------------------------------------------------------- states
	void setState(int s) {
		if (s == state) return;
		prevState = state; // StateMachine.PreviousState
		if (state == StNormal) { wallBoostTimer = 0; wallSpeedRetentionTimer = 0; hopWaitX = 0; }
		if (state == StClimb) { wallSpeedRetentionTimer = 0; if (sweatSpr.data && sweatSpr.currentId != "jump") sweatPlay("idle"); } // ClimbEnd
		if (state == StDash || state == StRedDash) { callDashEvents(); if (state == StDash) demoDashed = false; } // DashEnd (demoDashed = false) / RedDashEnd
		if (state == StBoost) boostEnd();
		if (state == StDreamDash) dreamDashEnd();
		if (state == StStarFly) { pendingState = s; starFlyEnd(); }
		if (state == StReflectionFall) { plIgnoreJT = false; fallEffectsShow(false); } // ReflectionFallEnd
		state = s;
		if (s == StNormal) maxFall = 160;
		if (s == StClimb) climbBegin();
		if (s == StDash) dashBegin();
		if (s == StSwim) swimBegin();
		if (s == StDummy) { dummyMoving = false; dummyGravity = true; dummyAutoAnimate = true; } // Player.DummyBegin
		if (s == StAttract) { spdX = spdY = 0; }
		if (s == StFlingBird) { refillDash(); stamina = 110; } // FlingBirdBegin: RefillDash, RefillStamina
		if (s == StIntroRespawn) sfx("event:/char/madeline/revive"); // IntroRespawnBegin // AttractBegin: Speed = Vector2.Zero
		if (s == StBoost) { refillDash(); stamina = 110; boostPhase = 0; }
		if (s == StRedDash) redDashBegin();
		if (s == StHitSquash) squashTimer = 0.1f;
		if (s == StSummitLaunch) { wallBoostTimer = 0; spdX = 0; spdY = -240; summitPT = 0.4f; } // SummitLaunchBegin
		if (s == StIntroJump) stateCo.replace(introJumpRoutine());
		else if (s == StIntroWalk) stateCo.replace(introWalkRoutine());
		else if (s == StBirdDash) { dashBegin(); stateCo.replace(birdDashRoutine()); } // Player.BirdDashTutorialBegin: DashBegin() (+ the dash sfx / Sprite "dash")
		else if (s == StTempleFall) stateCo.replace(templeFallRoutine());
		else if (s == StReflectionFall) { plIgnoreJT = true; fallEffectsShow(true); stateCo.replace(reflectionFallRoutine()); } // ReflectionFallBegin: IgnoreJumpThrus = true, FallEffects.Show(true)
		else if (s == StCassetteFly) { csPlay("bubble"); stateCo.replace(cassetteFlyRoutine()); } // CassetteFlyBegin: Sprite.Play("bubble")
		else if (s == StPickup) stateCo.replace(pickupRoutine()); // StateMachine.State setter: Replace(coroutines[state]())
		else stateCo.cancel(); // no coroutine handler for the new state: Cancel()
		if (s == StDreamDash) dreamDashBegin();
		if (s == StStarFly) starFlyBegin();
	}
	bool demoDashed = false; // Player.demoDashed (a Crouch Dash press)
	int startDash() { countDash(); wasDashB = dashes == 2; dashes = dashes > 0 ? dashes - 1 : 0; demoDashed = input.demoPressed(); input.consumeDash(); berryOnDash(); return StDash; }

	int normalUpdate() {
		{ float bx, by; liftBoost(&bx, &by); if (getenv("LDBG") && frameCounter + 67 >= 4241 && frameCounter + 67 <= 4245) fprintf(stderr, "LB %d by=%.2f wog=%d og=%d spdY=%.2f cur=%.1f last=%.1f t=%.3f%c", frameCounter + 67, by, wasOnGround, onGround, spdY, curLiftY, lastLiftY, liftTimer, 10); if (by < 0 && wasOnGround && !onGround && spdY >= 0) spdY = by; }
		if (theoHolding() == false) {
		if (input.grabCheck && !isTired() && !ducking) {
			if (theoTryPickup()) return StPickup;
			if (spdY >= 0 && sgn(spdX) != -facing) {
				if (climbCheck(facing)) { ducking = false; if (!assists().NoGrabbing) return StClimb; climbTrigger(facing); }
				if (!assists().NoGrabbing && input.moveY < 1) {
					for (int i = 1; i <= 2; i++)
						if (!collideAt(x, y - i) && climbCheck(facing, -i)) { moveVExact(-i, false); ducking = false; return StClimb; }
				}
			}
		}
		if (canDash()) { addLiftBoost(); return startDash(); }
		if (ducking) {
			if (onGround && input.moveY != 1) {
				if (canUnDuck()) { ducking = false; scaleX = 0.8f; scaleY = 1.2f; }
				else if (spdX == 0) {
					for (int n = 4; n > 0; n--) {
						if (canUnDuckAt(x + n, y)) { moveH(50 * DT); break; }
						if (canUnDuckAt(x - n, y)) { moveH(-50 * DT); break; }
					}
				}
			}
		} else if (onGround && input.moveY == 1 && spdY >= 0) {
			ducking = true; scaleX = 1.4f; scaleY = 0.6f;
		}
		} else {
			if (!input.grabCheck && minHoldTimer <= 0) playerThrow();
			if (!ducking && onGround && input.moveY == 1 && spdY >= 0 && !holdCannotDuck) { playerDrop(); ducking = true; scaleX = 1.4f; scaleY = 0.6f; }
			else if (onGround && ducking && spdY >= 0) { if (canUnDuck()) ducking = false; else playerDrop(); }
			else if (onGround && input.moveY != 1 && holdCannotDuck) holdCannotDuck = false;
		}
		if (ducking && onGround) spdX = approach(spdX, 0, 500 * DT);
		else {
			float mult = onGround ? 1 : 0.65f; if (onGround && coreMode == 2) mult *= 0.3f; if (assists().LowFriction && lowFrictionStopTimer <= 0) mult *= onGround ? 0.35f : 0.5f; float maxRun = 90.0f; if (theoHolding() && !gliderSlowFall()) maxRun = 70.0f; else if (gliderSlowFall() && !onGround) { maxRun = 108.00001f; mult *= 0.5f; } // Holding.SlowRun / SlowFall (glider: GliderMaxRun, half acceleration in the air)
			if (levelInSpace) maxRun *= 0.6f; // Level.InSpace
			if (fabsf(spdX) > maxRun && sgn(spdX) == moveX) spdX = approach(spdX, maxRun * moveX, 400 * mult * DT);
			else spdX = approach(spdX, maxRun * moveX, 1000 * mult * DT);
		}
		float mf = 160, fmf = 240; if (levelInSpace) { mf *= 0.6f; fmf *= 0.6f; } // Level.InSpace
		if (gliderSlowFall() && forceMoveXTimer <= 0) { // Holding.SlowFall: maxFall chases the glide speed (GliderMoveY: down 120, up 24 / -32 in wind, 40 / 0 neutral)
			int gy = input.moveY;
			maxFall = approach(maxFall, gy == 1 ? 120.f : (windMovedUp && gy == -1) ? -32.f : gy == -1 ? 24.f : !windMovedUp ? 40.f : 0.f, 300 * DT);
		} else if (input.moveY == 1 && spdY >= mf) {
			maxFall = approach(maxFall, fmf, 300 * DT);
			float half = mf + (fmf - mf) * 0.5f;
			if (spdY >= half) {
				float t = fminf(1, (spdY - half) / (fmf - half));
				scaleX = lerpf(1, 0.5f, t); scaleY = lerpf(1, 1.5f, t);
			}
		} else maxFall = approach(maxFall, mf, 300 * DT);
		if (!onGround) {
			float target = maxFall;
			if (gliderSlowFall()) holdCannotDuck = input.moveY == 1;
			if ((moveX == facing || (moveX == 0 && input.grabCheck)) && input.moveY != 1) {
				if (spdY >= 0 && wallSlideTimer > 0 && !theoHolding() && climbBoundsCheck(facing) && collideAt(x + facing, y) && !climbEdge(facing) && canUnDuck()) {
					ducking = false; wallSlideDir = facing;
				}
				if (wallSlideDir != 0) {
					if (input.grabCheck) climbTriggerDir = wallSlideDir;
					if (wallSlideTimer > 0.6f && climbBlock(wallSlideDir, 0)) wallSlideTimer = 0.6f;
					target = lerpf(160, 20, wallSlideTimer / 1.2f);
					if (wallSlideTimer / 1.2f > 0.65f) createWallSlideParticles(wallSlideDir);
				}
			}
			float mult = (fabsf(spdY) < 40 && (input.jumpCheck || autoJump)) ? 0.5f : 1;
			if (gliderSlowFall() && forceMoveXTimer <= 0) mult *= 0.5f; // Holding.SlowFall: half gravity
			if (levelInSpace) mult *= 0.6f; // Level.InSpace
			spdY = approach(spdY, target, 900 * mult * DT);
		}
		if (varJumpTimer > 0) {
			if (autoJump || input.jumpCheck) spdY = fminf(spdY, varJumpSpeed);
			else varJumpTimer = 0;
		}
		if (input.jumpPressed() && !(talkOwner >= 0 && input.talkPressed())) {
			if (jumpGraceTimer > 0) jump();
			else if (canUnDuck()) {
				if (wallJumpCheck(1)) {
					if (facing == 1 && input.grabCheck && !assists().NoGrabbing && stamina > 0 && !theoHolding() && !climbBlock(3, 0)) climbJump();
					else if (dashAttacking() && superWallJumpAngleCheck()) superWallJump(-1);
					else wallJump(-1);
				} else if (wallJumpCheck(-1)) {
					if (facing == -1 && input.grabCheck && !assists().NoGrabbing && stamina > 0 && !theoHolding() && !climbBlock(-3, 0)) climbJump();
					else if (dashAttacking() && superWallJumpAngleCheck()) superWallJump(1);
					else wallJump(1);
				} else if (waterAt(x - 4, y + 2 + hbT(), x + 4, y + 2 + hbB())) jump(); // jumping off the water surface
			}
		}
		return StNormal;
	}

	void climbBegin() {
		autoJump = false; spdX = 0; spdY *= 0.2f; wallSlideTimer = 1.2f; climbNoMoveTimer = 0.1f;
		wallBoostTimer = 0; lastClimbMove = 0;
		for (int i = 0; i < 2; i++) { if (collideAt(x + facing, y)) break; x += facing; }
		if (collideAt(x + facing, y)) sfx("event:/char/madeline/grab", "surface_index", (float)wallSurface(facing)); // ClimbBegin: the Solid in front
		dreamFootstepRipple(x + facing - 4, y + hbT(), x + facing + 4, y + hbB(), (float)(x + facing * 3), (float)(y - 4)); // ... a DreamBlock -> FootstepRipple(Position + (Facing * 3, -4))
	}
	int climbUpdate() {
		climbNoMoveTimer -= DT;
		if (onGround) stamina = 110;
		if (input.jumpPressed() && (!ducking || canUnDuck())) {
			if (moveX == -facing) wallJump(-facing); else climbJump();
			return StNormal;
		}
		if (canDash()) { addLiftBoost(); return startDash(); }
		if (!input.grabCheck) { addLiftBoost(); sfx("event:/char/madeline/grab_letgo"); return StNormal; }
		if (!collideAt(x + facing, y)) {
			if (spdY < 0) { if (wallBoosting) { addLiftBoost(); sfx("event:/char/madeline/grab_letgo"); } else climbHop(); }
			return StNormal;
		}
		if (climbNoMoveTimer <= 0 && !climbBlock(facing, 0) && wallBoosterAtP(left(), top(), right(), bottom(), facing)) { // WallBoosterCheck
			wallBoosting = true;
			spdY = approach(spdY, -160.0f, 600.0f * DT);
			liftSet(0, fmaxf(spdY, -80.0f));
		} else {
			wallBoosting = false;
			float target = 0; bool trySlip = false;
			if (climbNoMoveTimer <= 0) {
				if (climbBlock(facing, 0)) trySlip = true;
				else if (input.moveY == -1) {
					target = -45;
					if (collideAt(x, y - 1) || (climbHopBlocked() && slipCheck(-1))) { if (spdY < 0) spdY = 0; target = 0; trySlip = true; }
					else if (slipCheck()) { climbHop(); return StNormal; }
				} else if (input.moveY == 1) {
					target = 80;
					if (onGround) { if (spdY > 0) spdY = 0; target = 0; }
					else createWallSlideParticles(facing);
				} else trySlip = true;
			} else trySlip = true;
			lastClimbMove = sgn(target);
			if (trySlip && slipCheck()) target = 30;
			spdY = approach(spdY, target, 900 * DT);
		}
		if (input.moveY != 1 && spdY > 0 && !collideAt(x + facing, y + 1)) spdY = 0;
		if (climbNoMoveTimer <= 0) {
			if (lastClimbMove == -1) {
				stamina -= 45.454544f * DT;
				if (stamina <= 20.f) sweatPlay("danger"); else if (sweatSpr.currentId != "climbLoop") sweatPlay("climb");
			} else {
				if (lastClimbMove == 0) stamina -= 10 * DT;
				sweatDanger(!onGround ? "still" : "idle");
			}
		} else sweatDanger("idle");
		if (stamina <= 0) { addLiftBoost(); return StNormal; }
		return StClimb;
	}

	void dashBegin() {
		dashStartedOnGround = onGround; canCurveDash = true;
		celesteFreeze(0.05f);
		dashCooldownTimer = 0.2f; dashRefillCooldownTimer = 0.1f; wallSlideTimer = 1.2f;
		dashAttackTimer = 0.3f; gliderBoostTimer = 0.55f;
		if (assists().SuperDashing) dashAttackTimer += 0.15f;
		beforeDashX = spdX; beforeDashY = spdY; spdX = spdY = 0; dashDirX = dashDirY = 0;
		dustBurst((float)x, (float)y, atan2f(-dashDirY, -dashDirX), 8); // Dust.Burst(Position, (-DashDir).Angle(), 8): DashDir is zero here
		if (!onGround && ducking && canUnDuck()) ducking = false;
		else if (!ducking && (demoDashed || input.moveY == 1)) ducking = true; // Ducking = true for a Crouch Dash
		dashAssistInit();
		dashPhase = 0; calledDashEvents = false;
		dashTrailTimer = 0.f; dashTrailCounter = 0; // DashBegin
	}
	void forceDash() { prevState = state; callDashEvents(); demoDashed = false; dashBegin(); } // StateMachine.ForceState(StDash) while already dashing: End, Begin, the coroutine restarts (dashPhase 0)
	int dashUpdate() {
		if (dashTrailTimer > 0.f) { // DashUpdate: the follow-up trails
			dashTrailTimer -= DT;
			if (dashTrailTimer <= 0.f) { createTrail(); dashTrailCounter--; if (dashTrailCounter > 0) dashTrailTimer = 0.1f; }
		}
		if (assists().SuperDashing && canCurveDash && (input.moveX != 0 || input.moveY != 0) && (spdX != 0.f || spdY != 0.f)) { // SuperDashing: the dash curves towards the aim
			float ax, ay; getAimVector(facing, &ax, &ay);
			if (ax != 0.f && fabsf(ax) < 0.001f) { ax = 0.f; ay = (float)sgn(ay); } else if (ay != 0.f && fabsf(ay) < 0.001f) { ay = 0.f; ax = (float)sgn(ax); } // CorrectDashPrecision
			float sl = sqrtf(spdX * spdX + spdY * spdY), nx = spdX / sl, ny = spdY / sl, dotp = ax * nx + ay * ny;
			if (dotp >= -0.1f && dotp < 0.99f) {
				float ang = angleApproach(atan2f(spdY, spdX), atan2f(ay, ax), 4.1887903f * DT); // Speed.RotateTowards(aim.Angle(), 4.1887903 * dt)
				spdX = cosf(ang) * sl; spdY = sinf(ang) * sl;
				sl = sqrtf(spdX * spdX + spdY * spdY); dashDirX = spdX / sl; dashDirY = spdY / sl;
				if (dashDirX != 0.f && fabsf(dashDirX) < 0.001f) { dashDirX = 0.f; dashDirY = (float)sgn(dashDirY); } else if (dashDirY != 0.f && fabsf(dashDirY) < 0.001f) { dashDirY = 0.f; dashDirX = (float)sgn(dashDirX); }
			}
		}
		if (assists().SuperDashing && canDash()) { startDash(); forceDash(); return StDash; }
		if (!theoHolding() && (dashDirX != 0 || dashDirY != 0) && input.grabCheck && !isTired() && canUnDuck()) { if (theoTryPickup()) return StPickup; }
		if (fabsf(dashDirY) < 0.1f) {
			for (const Ent &e : ents) // jumpthru nudge
				if (!e.removed && e.collidable && e.isJumpThru() &&
				    overlap(left(), top(), right(), bottom(), e.l(), e.t(), e.r(), e.b()) && bottom() - e.t() <= 6 && !ledgeBlocked(2, 0, e.t() - bottom()))
					moveVExact(e.t() - bottom(), false);
			if (canUnDuck() && input.jumpPressed() && jumpGraceTimer > 0) { superJump(); return StNormal; }
		}
		if (superWallJumpAngleCheck()) {
			if (input.jumpPressed() && canUnDuck()) {
				if (wallJumpCheck(1)) { superWallJump(-1); return StNormal; }
				if (wallJumpCheck(-1)) { superWallJump(1); return StNormal; }
			}
		} else if (input.jumpPressed() && canUnDuck()) {
			if (wallJumpCheck(1)) {
				if (facing == 1 && input.grabCheck && stamina > 0 && !theoHolding() && !climbBlock(3, 0)) climbJump(); else wallJump(-1);
				return StNormal;
			}
			if (wallJumpCheck(-1)) {
				if (facing == -1 && input.grabCheck && stamina > 0 && !theoHolding() && !climbBlock(-3, 0)) climbJump(); else wallJump(1);
				return StNormal;
			}
		}
		return StDash;
	}
	int dashCoroutine() {
		if (dashPhase == 0) { dashPhase = 1; return StDash; }
		if (dashPhase == 1) {
			float ax = lastAimX, ay = lastAimY;
			if (ax != 0.f && fabsf(ax) < 0.001f) { ax = 0.f; ay = (float)sgn(ay); } else if (ay != 0.f && fabsf(ay) < 0.001f) { ay = 0.f; ax = (float)sgn(ax); } // CorrectDashPrecision
			float vx = ax * 240, vy = ay * 240;
			if (sgn(beforeDashX) == sgn(vx) && fabsf(beforeDashX) > fabsf(vx)) vx = beforeDashX;
			spdX = vx; spdY = vy; dashDirX = ax; dashDirY = ay; gliderBoostX = ax; gliderBoostY = ay; // gliderBoostDir = DashDir
			if (waterAt(left(), top(), right(), bottom())) { spdX *= 0.75f; spdY *= 0.75f; } // CollideCheck<Water>(): Speed *= 0.75f
			if (dashDirX != 0) facing = sgn(dashDirX);
			callDashEvents();
			if (onGround && dashDirX != 0 && dashDirY > 0 && spdY > 0 &&
			    (!invDreamDash || dreamBlockAt(x - 4, y + 1 + hbT(), x + 4, y + 1 + hbB()) < 0)) {
				dashDirX = (float)sgn(dashDirX); dashDirY = 0; spdY = 0; spdX *= 1.2f; ducking = true;
			}
			createTrail(); // SlashFx.Burst, CreateTrail()
			if (assists().SuperDashing) { dashTrailTimer = 0.1f; dashTrailCounter = 2; } else { dashTrailTimer = 0.08f; dashTrailCounter = 1; }
			swapCancelX = swapCancelY = 1;
			for (Ent &sb : ents) if (sb.type == E_SWAPBLOCK && sb.up && isRidingSolid(sb)) { // Player.DashCoroutine: swapCancel
				int sdx = sgn(sb.d.nx - sb.d.x), sdy = sgn(sb.d.ny - sb.d.y);
				if (dashDirX != 0 && sdx == sgn(dashDirX)) { spdX = 0; swapCancelX = 0; }
				if (dashDirY != 0 && sdy == sgn(dashDirY)) { spdY = 0; swapCancelY = 0; }
			}
			game_log("dash %c%c", dashDirY < 0 ? 'U' : dashDirY > 0 ? 'D' : ' ', dashDirX < 0 ? 'L' : dashDirX > 0 ? 'R' : ' ');
			dashPhase = 2; dashTimer = assists().SuperDashing ? 0.3f : 0.15f;
			return StDash;
		}
		if (dashTimer > 0) {
			dashTimer -= DT;
			if ((spdX != 0.f || spdY != 0.f) && sceneOnInterval(0.02f)) pEmitDir(PS_FG, wasDashB ? (plBd ? PT_Player_P_DashBadB : PT_Player_P_DashB) : PT_Player_P_DashA, (float)x + prRange(-2.f, 2.f), centerY() + prRange(-2.f, 2.f), atan2f(dashDirY, dashDirX)); // DashUpdate: ParticlesFG.Emit(P_DashA / P_DashB, Center + Random.Range(-2, 2), DashDir.Angle())
			return StDash;
		}
		createTrail(); // after yield return 0.15f (0.3f with SuperDashing)
		autoJump = true; autoJumpTimer = 0;
		if (dashDirY <= 0) { spdX = dashDirX * 160 * swapCancelX; spdY = dashDirY * 160 * swapCancelY; }
		if (spdY < 0) spdY *= 0.75f;
		return StNormal;
	}

	void bounce(float fromY) { // Player.Bounce (boss head, bounce pads): normal hitbox, no side speed change
		bool d = ducking; ducking = false;
		moveVExact((int)(fromY - bottom()), false);
		ducking = d;
		refillDashChecked(); stamina = 110; setState(StNormal);
		jumpGraceTimer = 0; varJumpTimer = 0.2f; autoJump = true; autoJumpTimer = 0.1f; dashAttackTimer = 0; gliderBoostTimer = 0;
		wallSlideTimer = 1.2f; wallBoostTimer = 0; varJumpSpeed = spdY = -140;
		scaleX = 0.6f; scaleY = 1.4f;
	}
	void superBounce(float fromY) {
		bool d = ducking; ducking = false;
		moveV(fromY - bottom());
		ducking = d;
		refillDashChecked(); stamina = 110; setState(StNormal);
		jumpGraceTimer = 0; varJumpTimer = 0.2f; autoJump = true; autoJumpTimer = 0; dashAttackTimer = 0; gliderBoostTimer = 0;
		wallSlideTimer = 1.2f; wallBoostTimer = 0; spdX = 0; varJumpSpeed = spdY = -185;
		scaleX = 0.5f; scaleY = 1.5f;
		game_log("spring");
	}
	bool sideBounce(int dir, float fromX, float fromY) {
		if (fabsf(spdX) > 240 && sgn(spdX) == dir) return false;
		bool d = ducking; ducking = false;
		float dy = fromY - bottom(); if (dy < -4) dy = -4; if (dy > 4) dy = 4;
		moveV(dy);
		if (dir > 0) moveH(fromX - left()); else if (dir < 0) moveH(fromX - right());
		ducking = d;
		refillDashChecked(); stamina = 110; setState(StNormal);
		jumpGraceTimer = 0; varJumpTimer = 0.2f; autoJump = true; autoJumpTimer = 0; dashAttackTimer = 0; gliderBoostTimer = 0;
		wallSlideTimer = 1.2f; forceMoveX = dir; forceMoveXTimer = 0.3f; wallBoostTimer = 0;
		spdX = 240.0f * dir; varJumpSpeed = spdY = -140;
		scaleX = 1.5f; scaleY = 0.5f;
		game_log("side spring");
		return true;
	}
	bool useRefill(bool two) {
		int n = two ? 2 : maxD();
		if (dashes < n || stamina < 20) { dashes = n; stamina = 110; return true; }
		return false;
	}

	void die(const char *why, bool bounce = true, float ddx = 0.f, float ddy = 0.f, bool registerStats = true, bool evenIfInvincible = false) { // bounce: Die(direction) with a non-zero direction (spinners, spikes, ...); Die(Vector2.Zero) for retry/fell/squish. ddx/ddy: that direction (display only; (0, -1) when the caller does not pass it)
		if (dead || (!evenIfInvincible && assists().Invincible)) return; // Player.Die: !Dead && !(!evenIfInvincible && Assists.Invincible)
		wallSlideSfx.Stop(); // Player.Die: Stop(wallSlideSfx)
		deathPX = (float)x; deathPY = (float)y; deathHR = hcR; deathHG = hcG; deathHB = hcB; deathFace = facing; deathFx = false; deathFxT = 0.f; // PlayerDeadBody ctor
		if (bounce) { // PlayerDeadBody.Awake: the dead sprite for the bounce direction
			float dx = ddx, dy = ddy, l = sqrtf(dx * dx + dy * dy); if (l == 0.f) { dx = 0.f; dy = -1.f; l = 1.f; } dx /= l; dy /= l;
			if (fabsf(dx) > fabsf(dy)) { csPlay("deadside"); deathFace = -(int)sgn(dx); }
			else {
				float a = atan2f(dy, dx), tgt = facing == 1 ? PC_PI : 0.f, diff = tgt - a; while (diff > PC_PI) diff -= 2.f * PC_PI; while (diff <= -PC_PI) diff += 2.f * PC_PI; // Calc.AngleApproach(a, Angle((0 - Facing, 0)), 0.5)
				float na = fabsf(diff) < 0.5f ? tgt : a + fmaxf(-0.5f, fminf(0.5f, diff));
				dx = cosf(na); dy = sinf(na);
				csPlay(dy < 0.f ? "deadup" : "deaddown");
			}
			deathDX = dx; deathDY = dy;
		} else deathDX = deathDY = 0.f;
		deathScaleNow = bounce ? 1.5f : 1.f; // PlayerDeadBody.scale
		if (registerStats) { extern int deathCount; deathCount++; sessionDied(); } berryLoseFollowers(); // registerDeathInStats: Session.Deaths++ / DeathsInCurrentLevel++ / AddDeath // session first: the golden ledger reads the carried berries
		dead = true; deadTimer = 1.0f; spdX = spdY = 0; playerDrop();
		// Player.Die: Scene.Remove(this) -> SoundSource.EntityRemoved -> Stop() for every SoundSource component of the player (the dream dash travel loop, the feather loops, the swim loop):
		// the state callbacks never run again (StateMachine.Locked), so DreamDashEnd's Stop(dreamSfxLoop) is not reached when dying inside a dream block
		wallSlideSfx.Stop(); swimSurfaceLoopSfx.Stop(); dreamSfxLoop.Stop(); starFlyLoopSfx.Stop(); starFlyWarningSfx.Stop();
		deathFrame = frameCounter; preDeathState = state; deathPhase = 0; wipeN = 0; deathBounce = bounce; deathGone = false;
		game_log("DIED %s %s %d,%d", why, room().name.c_str(), x, y);
	}
	void squish() {
		// Player.OnSquish: try ducking, then wiggle a few pixels, else die
		if (!ducking && state != StClimb) {
			ducking = true;
			if (!collideAt(x, y)) return;
		}
		for (int i = 0; i <= 3; i++)
			for (int j = 0; j <= 5; j++) {
				if (!i && !j) continue;
				for (int a = 1; a >= -1; a -= 2)
					for (int b = 1; b >= -1; b -= 2)
						if (!collideAt(x + i * a, y + j * b)) { x += i * a; y += j * b; return; }
			}
		die("squished", false);
	}

	void update();
	bool dummyMoving = false;
	bool forceCameraUpdate = false; // Player.ForceCameraUpdate: the camera keeps following while not InControl (set by some cutscenes; a new Player clears it)
	float noWindTimer = 0;
	void windMove(float mx, float my);
	void playerColliders();
	void updateSprite();
	void updateHair(); void deathOffset(float &ex, float &ey);
	void render(float cx, float cy);
};
extern Player player;
