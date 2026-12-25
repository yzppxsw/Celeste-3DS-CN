// assist.cpp - Assist Mode / Variant Mode (Celeste/Assists.cs, SaveData.Assists / AssistMode / VariantMode, PlayerDashAssist, Level.AssistMode / VariantMode pause screens).
// Included from game.cpp after objects.cpp (it uses DotNetRandom). The Assists struct itself sits in game.cpp (the Player reads it) and is stored in Profile::assists.
//
// Ported here: Assists / AssistModeChecks / EnfornceAssistMode, Engine.TimeRateB (Level.Update's GameSpeed), Engine.DashAssistFreeze + PlayerDashAssist (update / render),
// Player.HiccupJump + Level.HiccupRandom, Input.MoveX / Aim / Feather inversion (MirrorMode, in Buttons::update + aimValue), the Level.Render flip (bloom.cpp), the pause menu "Assist Mode" / "Variant Mode" screens.
// The Player hooks (Invincible, InfiniteStamina, DashMode, DashAssist, SuperDashing, NoGrabbing, LowFriction, InvisibleMotion, Hiccups, ThreeSixtyDashing) are in game.cpp / core/player_states.cpp.
//
// PlayAsBadeline: the menu row (AR_PLAYBD), PlayerSpriteMode.MadelineAsBadeline (game.cpp plBd: the "bd/" frames / the player_badeline bank converted by tools/convert.py into atlas page group 4),
// the 9B3FB5 hair, trail and P_DashBadB colours, the Lookout "badeline_" animations.
//
// Not ported (nothing stands in for them): the assist game-speed FMOD snapshot (Level.AssistSpeedSnapshot, audio), Input.Rumble (HiccupJump, DashAssist: the 3DS has no rumble).
// ThreeSixtyDashing aims with the analog circle pad (getAimVector in game.cpp; the digital pad keeps the 8-way aim). The hiccup sweat sprite is the player_sweat "jump" animation (sweatPlay). MirrorMode itself is complete: input, the flipped Level target, Audio pan, and every HUD placement the decompile mirrors.
#include "game_internal.h"

Assists &assists() { return prof.assists; }
bool levelInCutscene() { // Level.InCutscene: a CutsceneEntity is running
	return csRunning || ascendCs || (csEnd2 && roomIs(2, "13")) || csNpc || csBadeline;
}

// ------------------------------------------------------------------ SaveData.AssistModeChecks
static void assistsEnforceAssistMode(Assists &a) { // Assists.EnfornceAssistMode
	a.GameSpeed = (int16_t)std::min<int>(std::max<int>(a.GameSpeed, 5), 10);
	a.MirrorMode = a.ThreeSixtyDashing = a.InvisibleMotion = a.NoGrabbing = a.LowFriction = a.SuperDashing = a.Hiccups = a.PlayAsBadeline = 0;
}
void assistModeChecks() { // SaveData.AssistModeChecks (after a file is loaded / started); the MirrorMode input inversion is read live from Assists
	if (!prof.variantMode && !prof.assistMode) prof.assists = Assists();
	else if (!prof.variantMode) assistsEnforceAssistMode(prof.assists);
	if (prof.assists.GameSpeed < 5 || prof.assists.GameSpeed > 20) prof.assists.GameSpeed = 10;
	timeRateB = 1.f;
}

// ------------------------------------------------------------------ Solid.Update / SolidOnInvinciblePlayer (a Solid under an Invincible player turns non-solid until it is clear)
static int assistNSCount = 0;
static bool assistSolidChecks(const Ent &e) { // Solid.EnableAssistModeChecks (false: CrumblePlatform, Gondola, Plateau, ExitBlock, ClutterBlockBase, ResortRoofEnding, TheoCrystalPedestal, HeartGemDoor's solids; SolidTiles are not entities)
	return e.isSolid() && e.type != E_CRUMBLE && e.type != E_GONDOLA && e.type != E_PLATEAU && e.type != E_EXITBLOCK && e.type != E_CLUTTER && e.type != E_ROOFENDING && e.type != E_THEOPEDESTAL && e.type != E_HEARTGEMDOOR && e.type != E_HEARTDOORBOT;
}
static bool assistTheoOverlap(const Ent &e, bool onlyFree) { // CollideFirst<TheoCrystal>() (onlyFree: !Hold.IsHeld)
	for (const Ent &t : ents) {
		if (t.type != E_THEO || t.removed || t.aux < 0) continue;
		const TheoData &d = thd[(size_t)t.aux];
		if (d.dead || (onlyFree && d.held)) continue;
		if (overlap((int)(d.px - 4.f), (int)(d.py - 10.f), (int)(d.px + 4.f), (int)d.py, e.l(), e.t(), e.r(), e.b())) return true;
	}
	return false;
}
static bool assistPlayerOverlap(const Ent &e, int dy) { return !player.dead && overlap(player.left(), player.top() - dy, player.right(), player.bottom() - dy, e.l(), e.t(), e.r(), e.b()); }
void assistSolidsUpdate() {
	if (!assists().Invincible && assistNSCount == 0) return;
	for (Ent &e : ents) {
		if (e.removed || !assistSolidChecks(e)) continue;
		if (e.assistNS) { // SolidOnInvinciblePlayer.Update
			e.collidable = true;
			if (!assistPlayerOverlap(e, 0) && !assistTheoOverlap(e, false)) {
				Audio::Play("event:/game/general/assist_nonsolid_out", (float)e.x + (float)e.w / 2.f, (float)e.y + (float)e.h / 2.f); // Removed
				e.collidable = e.assistWasCol; e.visible = e.assistWasVis; e.assistNS = false; assistNSCount--;
			} else e.collidable = false;
			continue;
		}
		if (!assists().Invincible || !e.collidable) continue;
		bool addIt = assistPlayerOverlap(e, 0);
		if (!addIt && e.b() > map.rooms[curRoom].bottom()) addIt = assistPlayerOverlap(e, 1); // CollideFirst<Player>(Position + (0, 1))
		if (addIt && (player.state == 9 || player.state == 21)) addIt = false;
		if (!addIt) addIt = assistTheoOverlap(e, true);
		if (addIt) { // SolidOnInvinciblePlayer.Added
			Audio::Play("event:/game/general/assist_nonsolid_in", (float)e.x + (float)e.w / 2.f, (float)e.y + (float)e.h / 2.f);
			e.assistWasCol = e.collidable; e.assistWasVis = e.visible; e.collidable = false; e.visible = false; e.assistNS = true; assistNSCount++;
		}
	}
}
void assistSolidOutlineRender(float cx, float cy) { // SolidOnInvinciblePlayer.Outline.Render (Depth -10)
	if (assistNSCount == 0) return;
	for (const Ent &e : ents) {
		if (e.removed || !e.assistNS) continue;
		int l = e.l(), r = e.r(), t = e.t(), b = e.b(); const uint32_t W = 0xFFFFFFFFu;
		rect((float)(l + 4) - cx, (float)(t + 4) - cy, (float)e.w - 8.f, (float)e.h - 8.f, 0xFFFFFF40u);
		for (float x = (float)l; x < (float)(r - 3); x += 3.f) { rect(x - cx, (float)t - cy, 2.f, 1.f, W); rect(x - cx, (float)(b - 1) - cy, 2.f, 1.f, W); }
		for (float y = (float)t; y < (float)(b - 3); y += 3.f) { rect((float)(l + 1) - cx, y - cy, 1.f, 2.f, W); rect((float)r - cx, y - cy, 1.f, 2.f, W); }
		rect((float)(l + 1) - cx, (float)t - cy, 1.f, 2.f, W); rect((float)(r - 2) - cx, (float)t - cy, 2.f, 2.f, W);
		rect((float)l - cx, (float)(b - 2) - cy, 2.f, 2.f, W); rect((float)(r - 2) - cx, (float)(b - 2) - cy, 2.f, 2.f, W);
	}
}

// ------------------------------------------------------------------ Level.HiccupRandom
DotNetRandom hiccupRnd; static bool hiccupSeeded = false;
void hiccupReseed() { hiccupSeeded = false; } // a new Level (every respawn / chapter start) creates a new Random
float hiccupRange(float mn, float mx) { // Level.HiccupRandom.Range(min, max): seeded Session.Area.ID * 77 + (int)Session.Area.Mode * 999
	if (!hiccupSeeded) { int c = chapterOfMap(mapIndex), side = 0; for (int s = 0; s < 3; s++) if (chapters[c].side[s] == mapIndex) side = s; hiccupRnd.init(c * 77 + side * 999); hiccupSeeded = true; }
	return mn + (float)hiccupRnd.nextDouble() * (mx - mn);
}
static void rotateSpeed(float &sx, float &sy, float rad) { float a = atan2f(sy, sx) + rad, l = sqrtf(sx * sx + sy * sy); sx = cosf(a) * l; sy = sinf(a) * l; } // Calc.Rotate
void Player::hiccupJump() { // Player.HiccupJump (the rumble is not ported: the 3DS has none)
	switch (state) {
	case 1: // climb
		setState(StNormal); varJumpSpeed = spdY = -60.f; varJumpTimer = 0.15f; spdX = 130.f * (float)(0 - facing); autoJump = true; autoJumpTimer = 0.f; sweatPlay("jump", true); break;
	case 19: if (spdX > 0.f) rotateSpeed(spdX, spdY, 0.6981317f); else rotateSpeed(spdX, spdY, -0.6981317f); break;
	case 5: case 9: if (spdX < 0.f || (spdX == 0.f && spdY < 0.f)) rotateSpeed(spdX, spdY, 0.17453292f); else rotateSpeed(spdX, spdY, -0.17453292f); break;
	case 4: case 7: case 22: sweatPlay("jump", true); break; // sweatSprite.Play("jump", restart: true)
	case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18: case 21: case 24: return;
	default:
		setState(StNormal); spdX = approach(spdX, 0.f, 40.f);
		if (spdY > -60.f) { varJumpSpeed = spdY = -60.f; varJumpTimer = 0.15f; autoJump = true; autoJumpTimer = 0.f; if (jumpGraceTimer > 0.f) jumpGraceTimer = 0.6f; }
		sweatPlay("jump", true);
		break;
	}
	sfx(ducking ? "event:/new_content/char/madeline/hiccup_ducking" : "event:/new_content/char/madeline/hiccup_standing");
}

// ------------------------------------------------------------------ PlayerDashAssist (Tag Global, Depth -1000000) + Engine.DashAssistFreeze
static struct { bool exists = false, paused = false; float dir = 0.f, scale = 0.f, offX = 0.f, offY = 0.f, timer = 0.f; int lastIndex = 0; } dashAssist;
void Player::dashAssistInit() { // Player.DashAssistInit
	if (!assists().DashAssist || demoDashed) return;
	inLastAimX = (float)facing; inLastAimY = 0.f; // Input.LastAim = UnitX * Facing
	engDashAssistFreeze = true; engDashAssistFreezePress = false;
	float ax, ay; getAimVector(facing, &ax, &ay);
	dashAssist.exists = true; dashAssist.dir = atan2f(ay, ax); dashAssist.scale = 0.f;
	dashAssist.offX = 0.f; dashAssist.offY = (curBooster < 0 && prevState != 5) ? 0.f : -4.f; // Offset: (0, -4) from a booster / red booster
}
static float assistAngleDiff(float a, float b) { float d = b - a; while (d > (float)M_PI) d -= (float)(M_PI * 2.0); while (d <= -(float)M_PI) d += (float)(M_PI * 2.0); return d; }
void dashAssistUpdate() { // PlayerDashAssist.Update
	if (!dashAssist.exists) return;
	if (!engDashAssistFreeze) {
		if (dashAssist.paused) { if (!pauseMenu.on) Audio::SetPauseGameplaySfx(false); dashAssist.timer = 0.f; dashAssist.paused = false; Audio::DashAssistSnapshotEnd(); }
		return;
	}
	dashAssist.paused = true; Audio::SetPauseGameplaySfx(true); Audio::DashAssistSnapshotBegin();
	dashAssist.timer += RAW_DT;
	if (!player.dead) {
		float ax, ay; getAimVector(player.facing, &ax, &ay);
		float num = atan2f(ay, ax);
		if (fabsf(assistAngleDiff(num, dashAssist.dir)) >= 1.5807964f) { dashAssist.dir = num; dashAssist.scale = 0.f; }
		else dashAssist.dir = angleApproach(dashAssist.dir, num, (float)M_PI * 6.f * RAW_DT);
		dashAssist.scale = approach(dashAssist.scale, 1.f, DT * 4.f);
		int idx = 1 + (8 + (int)roundEven(num / ((float)M_PI / 4.f))) % 8;
		if (dashAssist.lastIndex != 0 && dashAssist.lastIndex != idx) Audio::Play("event:/game/general/assist_dash_aim", (float)player.x, player.centerY(), "dash_direction", (float)idx);
		dashAssist.lastIndex = idx;
	}
}
void dashAssistRender(float cx, float cy) { // PlayerDashAssist.Render (drawn by Level.Render while the freeze is on)
	if (!dashAssist.exists || !engDashAssistFreeze || player.dead) return;
	int best = -1; float bestD = 1e30f, num = 0.f;
	for (int i = 0; i < 8; i++) {
		float d = assistAngleDiff((float)(M_PI * 2.0) * ((float)i / 8.f), dashAssist.dir);
		if (fabsf(d) < fabsf(bestD)) { bestD = d; best = i; }
	}
	num = bestD; char nm[48]; snprintf(nm, sizeof nm, "util/dasharrow/dasharrow%02d", best);
	int s = best >= 0 ? findSub(nm) : -1; if (s < 0) return;
	if (fabsf(num) < 0.05f) num = 0.f;
	float vx = cosf(dashAssist.dir) * 20.f, vy = sinf(dashAssist.dir) * 20.f;
	float px = (float)roundEven((float)player.x + dashAssist.offX + vx) - cx, py = (float)roundEven(player.centerY() + dashAssist.offY + vy) - cy, sc = easeBounceOut(dashAssist.scale);
	const Sub &u = subs[s]; float ox = (float)u.w / 2.f, oy = (float)u.h / 2.f;
	for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) drawSubRot(s, px + (float)dx, py + (float)dy, ox, oy, sc, sc, num, 0x000000FFu); // DrawOutlineCentered: black, the 8 neighbours
	drawSubRot(s, px, py, ox, oy, sc, sc, num, 0);
}
bool assistFreezeStep() { // Engine.Update while DashAssistFreeze: only the PlayerDashAssist and Level.UpdateTime run; the dash button ends it (a press, held then released)
	if (!engDashAssistFreeze) return false;
	if (input.dashHeld || !engDashAssistFreezePress) {
		if (input.dashHeld) engDashAssistFreezePress = true;
		dashAssistUpdate(); sessionTick(); // Level.UpdateTime
		return true;
	}
	engDashAssistFreeze = false;
	return false;
}

// Level.Update: Engine.TimeRateB = GameSpeed / 10 while the player is in control of a running level (no cutscene, no wipe, not frozen)
void assistSpeedTick() {
	int num = 10;
	if (!levelInCutscene() && !player.dead && wipeInLeft <= 0.f && !levelFrozen) num = assists().GameSpeed;
	timeRateB = (float)num / 10.f;
	Audio::AssistSpeedSnapshotSet(num); // AssistSpeedSnapshot (measured constants in audio.cpp)
}

// ------------------------------------------------------------------ Level.AssistMode / Level.VariantMode (pause menu screens)
enum { AR_HEADER, AR_SUB_VARIANT, AR_SUB_ASSIST, AR_SPEED, AR_MIRROR, AR_360, AR_INVIS, AR_NOGRAB, AR_LOWFRIC, AR_SUPER, AR_HICCUP, AR_PLAYBD, AR_STAMINA, AR_DASHES, AR_DASHASSIST, AR_INVINCIBLE };
AssistMenu assistMenu;
void assistMenuOpen(bool variant) { // Level.AssistMode / VariantMode: Paused = true; a new TextMenu
	AssistMenu &m = assistMenu; m = AssistMenu(); int n = 0;
	m.rows[n++] = AR_HEADER;
	if (variant) { m.rows[n++] = AR_SUB_VARIANT; m.rows[n++] = AR_SPEED; m.rows[n++] = AR_MIRROR; m.rows[n++] = AR_360; m.rows[n++] = AR_INVIS; m.rows[n++] = AR_NOGRAB; m.rows[n++] = AR_LOWFRIC; m.rows[n++] = AR_SUPER; m.rows[n++] = AR_HICCUP; m.rows[n++] = AR_PLAYBD; m.rows[n++] = AR_SUB_ASSIST; m.rows[n++] = AR_STAMINA; }
	else { m.rows[n++] = AR_SPEED; m.rows[n++] = AR_STAMINA; }
	m.rows[n++] = AR_DASHES; m.rows[n++] = AR_DASHASSIST; m.rows[n++] = AR_INVINCIBLE;
	m.n = n; m.speedIdx = assists().GameSpeed - 5; m.sel = 1; while (m.rows[m.sel] == AR_SUB_VARIANT || m.rows[m.sel] == AR_SUB_ASSIST) m.sel++;
	pauseMenu.sub = variant ? 4 : 3;
}
static bool assistRowSelectable(int id) { return id != AR_HEADER && id != AR_SUB_VARIANT && id != AR_SUB_ASSIST; }
static bool assistRowDisabled(int id) { return id == AR_DASHES && mapIndex == 0; } // Session.Area.ID == 0: the Prologue
static uint8_t *assistFlag(int id) {
	Assists &a = assists();
	switch (id) { case AR_MIRROR: return &a.MirrorMode; case AR_360: return &a.ThreeSixtyDashing; case AR_INVIS: return &a.InvisibleMotion; case AR_NOGRAB: return &a.NoGrabbing;
	case AR_LOWFRIC: return &a.LowFriction; case AR_SUPER: return &a.SuperDashing; case AR_HICCUP: return &a.Hiccups; case AR_PLAYBD: return &a.PlayAsBadeline; case AR_STAMINA: return &a.InfiniteStamina;
	case AR_DASHASSIST: return &a.DashAssist; case AR_INVINCIBLE: return &a.Invincible; }
	return nullptr;
}
void assistMenuChange(int dir, bool confirm) { saveDirtyMark(); // the choice is stored with the file (Option<T>.LeftPressed / RightPressed / ConfirmPressed (OnOff toggles on confirm) and the Change delegates of Level.AssistMode / VariantMode
	AssistMenu &m = assistMenu; int id = m.rows[m.sel]; Assists &a = assists(); bool variant = pauseMenu.sub == 4;
	if (assistRowDisabled(id)) return;
	if (id == AR_SPEED) {
		if (confirm) return;
		int maxV = variant ? 16 : 10, idx = m.speedIdx, ni = idx + dir; if (ni < 0 || ni > maxV - 5) return;
		m.speedPrev = idx; int i = ni + 5;
		if (variant && i > 10) i = (m.speedPrev + 5 <= i) ? i + 1 : i - 1; // the VariantMode slider skips 11 (and every odd step above 100%)
		m.speedIdx = i - 5; a.GameSpeed = (int16_t)i; timeRateB = (float)a.GameSpeed / 10.f; // Engine.TimeRateB = GameSpeed / 10
		Audio::Play(dir > 0 ? "event:/ui/main/button_toggle_on" : "event:/ui/main/button_toggle_off");
	} else if (id == AR_DASHES) {
		if (confirm) return;
		int nv = (int)a.DashMode + dir; if (nv < 0 || nv > 2) return;
		a.DashMode = (uint8_t)nv; player.dashes = std::min(player.dashes, player.maxD()); // entity.Dashes = Math.Min(entity.Dashes, entity.MaxDashes)
		Audio::Play(dir > 0 ? "event:/ui/main/button_toggle_on" : "event:/ui/main/button_toggle_off");
	} else if (uint8_t *f = assistFlag(id)) {
		bool nv = confirm ? !*f : dir > 0; if (!confirm && (nv == (bool)*f)) return;
		*f = nv ? 1 : 0; Audio::Play(nv ? "event:/ui/main/button_toggle_on" : "event:/ui/main/button_toggle_off");
		if (id == AR_PLAYBD && !player.dead) { plBdNext = nv; plBdPending = true; } // Change delegate: player.ResetSpriteNextFrame(PlayAsBadeline ? MadelineAsBadeline : DefaultSpriteMode)
	}
}
static std::string assistRowLabel(int id) {
	switch (id) {
	case AR_HEADER: return dialogClean(pauseMenu.sub == 4 ? "MENU_VARIANT_TITLE" : "MENU_ASSIST_TITLE");
	case AR_SUB_VARIANT: return dialogClean("MENU_VARIANT_SUBTITLE"); case AR_SUB_ASSIST: return dialogClean("MENU_ASSIST_SUBTITLE");
	case AR_SPEED: return dialogClean("MENU_ASSIST_GAMESPEED"); case AR_MIRROR: return dialogClean("MENU_VARIANT_MIRROR"); case AR_360: return dialogClean("MENU_VARIANT_360DASHING");
	case AR_INVIS: return dialogClean("MENU_VARIANT_INVISMOTION"); case AR_NOGRAB: return dialogClean("MENU_VARIANT_NOGRABBING"); case AR_LOWFRIC: return dialogClean("MENU_VARIANT_LOWFRICTION");
	case AR_SUPER: return dialogClean("MENU_VARIANT_SUPERDASHING"); case AR_HICCUP: return dialogClean("MENU_VARIANT_HICCUPS"); case AR_PLAYBD: return dialogClean("MENU_VARIANT_PLAYASBADELINE"); case AR_STAMINA: return dialogClean("MENU_ASSIST_INFINITE_STAMINA");
	case AR_DASHES: return dialogClean("MENU_ASSIST_AIR_DASHES"); case AR_DASHASSIST: return dialogClean("MENU_ASSIST_DASH_ASSIST"); case AR_INVINCIBLE: return dialogClean("MENU_ASSIST_INVINCIBLE");
	}
	return "";
}
static std::string assistRowValue(int id) {
	Assists &a = assists();
	if (id == AR_SPEED) return std::to_string((int)a.GameSpeed * 10) + "%";
	if (id == AR_DASHES) return dialogClean(a.DashMode == 0 ? "MENU_ASSIST_AIR_DASHES_NORMAL" : a.DashMode == 1 ? "MENU_ASSIST_AIR_DASHES_TWO" : "MENU_ASSIST_AIR_DASHES_INFINITE");
	if (uint8_t *f = assistFlag(id)) return dialogClean(*f ? "options_on" : "options_off");
	return "";
}
// Returns true while the screen is open. Input edges are the caller's (handlePauseInner): up / down move, left / right / confirm change, cancel = back to the pause menu, Start = unpause.
void assistMenuMove(int d) {
	AssistMenu &m = assistMenu; int s = m.sel;
	do { s += d; if (s < 0) s = m.n - 1; else if (s >= m.n) s = 0; } while (!assistRowSelectable(m.rows[s]));
	if (s != m.sel) { m.sel = s; Audio::Play(d > 0 ? "event:/ui/main/rollover_down" : "event:/ui/main/rollover_up"); }
}
void assistMenuRender() {
	AssistMenu &m = assistMenu; float rowH = pauseMenu.sub == 4 ? 11.f : 17.f, y = pauseMenu.sub == 4 ? 6.f : 40.f, sc = pauseMenu.sub == 4 ? 0.14f : 0.2f;
	for (int i = 0; i < m.n; i++) {
		int id = m.rows[i]; std::string l = assistRowLabel(id);
		if (id == AR_HEADER) { drawTextC(l.c_str(), VIEW_W / 2.0f, y, sc * 1.5f, 0xFFFFFFFF); y += rowH * 1.3f; continue; }
		if (!assistRowSelectable(id)) { drawTextC(l.c_str(), VIEW_W / 2.0f, y + 2.f, sc * 0.75f, 0xA0A0A0FF); y += rowH * 0.9f; continue; }
		uint32_t col = assistRowDisabled(id) ? 0x2F4F4FFFu : i == m.sel ? 0xFFD34AFF : 0xC8C8D8FF;
		drawText(l.c_str(), 50.f, y, sc, col);
		std::string v = assistRowValue(id); drawText(v.c_str(), 270.f - textWidth(v.c_str(), sc), y, sc, col);
		if (i == m.sel) drawText(">", 40.f, y, sc, col);
		y += rowH;
	}
}
