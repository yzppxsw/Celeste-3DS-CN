// oldsites.cpp - the Old Site chaser ghosts (Celeste/BadelineOldsite.cs; convert.py ENT_TYPES
// "darkChaser", game.cpp E_DARKCHASER) plus the full CS02_BadelineIntro that kick-starts the chase in room 3.
//
// Ent fields: aux = dsd slot; fx/fy = Position; visible = Visible; collidable = Collidable (false until
// TweenToPlayer ends, then PlayerCollider(OnPlayer) kills on touch with Hitbox(6, 6, -3, -7)); counter = chase-routine
// stage (254 = pretendDead fixture, waiting for the intro's OnEnd to hand it over; 4 = StopChasing's laugh);
// e.d.flags = the room-order index (followBehindIndexDelay);
// timer/timer2 = per-stage clocks; flag = a room "2" chaser (StopChasing clamps to Bounds +148/+352, then vanishes).
//
// Presentation gaps (M3/M4): TrailManager afterimages, LightOcclude, looping chaser sfx, the lvl2/chase
// music (audio item), Displacement bursts, anxiety/Distort, camera ZoomTo in the intro.
#include "game_internal.h"
std::deque<DsData> dsd;
static int dsRoomCount = 0; // per-room darkChaser order (Level.cs 'num++' per room)
 void clearDs() { dsd.clear(); dsRoomCount = 0; }

// Player.ChaserStates: a record every Player.Update, pruned past 4 s (ChaserStateMaxTime), cleared on transitions.
 // depth = ChaserState.Depth (the player's Depth: -12000 in a dream block)
std::deque<ChaseRec> chaseRecs;
void chaseClear() { chaseRecs.clear(); }
const char *chaseAnimName[A_COUNT] = { "idle", "lookUp", "runFast", "push", "dash", "jumpSlow", "jumpSlow", "jumpFast", "jumpFast", "duck", "climbup", "wallslide", "skid", "tired", "starFly" };
void chaseRecord() { // Player.UpdateChaserStates (costs nothing unless a chaser is around)
	chaseRecs.push_back(ChaseRec{sceneTime, player.x, player.y, player.facing, (uint8_t)(player.anim < A_COUNT ? player.anim : A_IDLE), player.state == StDreamDash ? -12000 : 0});
	while (!chaseRecs.empty() && sceneTime - chaseRecs.front().ts > 4.0f) chaseRecs.pop_front();
}
// Player.GetChasePosition: only the record right at the window boundary counts (the loop walks oldest-first
// and demands an out-of-window record before it - barring the 0.02 s tolerance).
bool chaseStateAt(float timeAgo, ChaseRec &out) {
	bool flag = false;
	for (const ChaseRec &c : chaseRecs) {
		float num = sceneTime - c.ts;
		if (num <= timeAgo) {
			if (flag || timeAgo - num < 0.02f) { out = c; return true; }
			return false;
		}
		flag = true;
	}
	return false;
}

void dsLoad(Ent &e) {
	bool aSide = mapNames[mapIndex][1] == '-';
	e.w = e.h = 0; e.collidable = false; e.fx = (float)e.d.x; e.fy = (float)e.d.y;
	e.counter = 0; e.timer = 0; e.timer2 = 0; e.flag = false; e.visible = false;
	e.d.flags = dsRoomCount++; // followBehindIndexDelay = 0.4 * index
	e.aux = (int)dsd.size(); dsd.push_back(DsData()); DsData &d = dsd.back();
	d.spr.create("badeline");
	{ float k = (float)e.d.flags / 6.f; const float c0[3] = {0x9B / 255.f, 0x3F / 255.f, 0xB5 / 255.f}; uint32_t c = 0; for (int q = 0; q < 3; q++) c = (c << 8) | (uint32_t)((c0[q] + (1.f - c0[q]) * k) * 255.f + 0.5f); d.hair.color = (c << 8) | 0xFFu; d.hair.alpha = 1.f; }
	if (aSide && (lvlVisited.count("11") || !lvlVisited.count("3"))) { e.removed = true; return; } // Added: chase over (room "11" visited) or not started (room "3" unvisited)
	if (aSide && map.rooms[curRoom].name == "3" && !hasFlag("evil_maddy_intro")) {                                                // CS02_BadelineIntro fixture
		e.visible = true; d.hover = false; d.hairVis = false; d.spr.play("pretendDead"); e.counter = 254; // Hair.Visible = false
		d.endX = e.fx + 8.0f; d.endY = e.fy - 24.0f; // CS02_BadelineIntro ctor: badelineEndPosition = badeline.Position + (8, -24)
		sessAudio.Music.SetEvent(""); sessAudio.Apply(); // Added: Session.Audio.Music.Event = null; Session.Audio.Apply() (Mode == Normal)
	}
	// else: StartChasingRoutine (B-sides replay it like vanilla, whose mode-Normal gates only the removal)
}
static int dsRoomChaser() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_DARKCHASER && !ents[i].removed && ents[i].roomIdx == curRoom) return (int)i; return -1; }

static void dsTrail(const Ent &e, const DsData &d, int depth) { if (sceneOnInterval(0.1f)) trailAddSprite(d.spr, e.fx, e.fy, d.sc * d.face, d.sc, 0xAC3232FFu, depth + 1, 1.f, d.hairVis ? &d.hair : nullptr); } // BadelineOldsite.Trail: if (Scene.OnInterval(0.1f)) TrailManager.Add(this, Player.NormalHairColor)
void dsUpdate(int i) {
	Ent &e = ents[i]; DsData &d = dsd[e.aux]; Player &p = player;
	if (e.removed) return;
	d.spr.update(DT);
	if (p.dead && e.counter >= 1 && e.counter != 254) { // `player` is only set once the routine has found one: the ghosts laugh at the replay (Depth -12500, looping sfx/mumbles are M4)
		d.spr.play("laugh"); d.spr.px = sinf(d.hoverT) * 4.0f;
		d.hover = true; d.hoverT += DT * 2.0f;
		d.depth = -12500; dsTrail(e, d, -12500); // Depth = -12500; Trail()
	} else {
		switch (e.counter) {
		case 0: // StartChasingRoutine: hovering until the Player exists / stops being JustRespawned
			if (p.justRespawned) break;
			d.toX = p.x; d.toY = p.y; e.timer = 0; e.counter = 1; // to = player.Position
			break;
		case 1: { // yield return followBehindIndexDelay; then PopIntoExistance + fallSlow (+ music, M4)
			e.timer += DT;
			if (e.timer < 0.4f * (float)e.d.flags) break;
			d.hover = false; d.hairVis = true; d.spr.play("fallSlow"); // Hair.Visible = true
			if (mapNames[mapIndex][1] == '-') { sessAudio.Music.SetEvent("event:/music/lvl2/chase"); sessAudio.Apply(); } // Mode == Normal: Session.Audio.Music.Event = "event:/music/lvl2/chase"; Apply()
			if (!e.visible) { e.visible = true; d.sc = d.alpha = 0; d.popLeft = 0.5f; } // PopIntoExistance(0.5): Visible = true, Scale = 0, Alpha = 0
			d.mvFromX = e.fx; d.mvFromY = e.fy; e.timer = 0; e.counter = 2;
			Audio::Play("event:/char/badeline/level_entry", e.fx, e.fy, "chaser_count", (float)e.d.flags); // TweenToPlayer: Audio.Play(level_entry, Position, "chaser_count", index)
			break;
		}
		case 2: { // TweenToPlayer(to): Oneshot, Ease.CubeIn, 1.45 s; then Collidable = following = true
			e.timer += DT;
			float t = fminf(e.timer / 1.45f, 1.0f), k = easeCubeIn(t);
			e.fx = d.mvFromX + ((float)d.toX - d.mvFromX) * k;
			e.fy = d.mvFromY + ((float)d.toY - d.mvFromY) * k;
			if ((float)d.toX != d.mvFromX) d.face = (float)sgn((float)d.toX - d.mvFromX); // Sprite.Scale.X = |Scale.X| * Sign(to.X - from.X)
			d.depth = -1; dsTrail(e, d, -1); // the tween's Trail() (Depth -1)
			if (t >= 1.0f) {
				e.counter = 3; e.collidable = true; // Collidable = true; following = true
				if (map.rooms[curRoom].name == "2") e.flag = true; // Level.Session.Level == "2": Add(new Coroutine(StopChasing()))
			}
			break;
		}
		case 3: { // following: chase position (Approach 500/s), the chased anim and facing
			ChaseRec rec;
			if (chaseStateAt(1.55f + 0.4f * (float)e.d.flags, rec)) {
				e.fx = approach(e.fx, (float)rec.x, 500.0f * DT);
				e.fy = approach(e.fy, (float)rec.y, 500.0f * DT);
				if (!d.ignoreAnim) {
					if (rec.anim < A_COUNT) d.spr.play(chaseAnimName[rec.anim]); // Play(chaseState.Animation, restart) - play() no-ops on the same id
					d.face = (float)rec.facing;
				}
				d.depth = rec.depth; dsTrail(e, d, rec.depth); // Depth = chaseState.Depth; Trail()
			}
			break;
		}
		case 4: // StopChasing after the clamp landed: following = false; Sprite.Play("laugh"); yield return 1f
			e.timer += DT;
			if (e.timer > 1.0f) { Audio::Play("event:/char/badeline/disappear", e.fx, e.fy); e.removed = true; e.collidable = false; e.visible = false; return; } // disappear sfx / Displacement / P_Vanish are presentation; RemoveSelf
			break;
		default: break; // 254: the pretendDead fixture stands still
		}
		if (d.hover) { d.hoverT += DT; d.spr.py = sinf(d.hoverT * 2.0f) * 4.0f; } // Hovering bob
		else d.spr.py = approach(d.spr.py, 0.0f, DT * 4.0f); // fallSpeed setter
		if (e.flag && e.counter == 3) { // StopChasing: while (X != Bounds.X + 148 || Y != Bounds.Y + 168 + 184) { yield; clamp each axis down to it }
			const Room &r = map.rooms[curRoom];
			float bx = (float)(r.left() + 148), by = (float)(r.top() + 168 + 184);
			if (e.fx != bx || e.fy != by) {
				if (e.fx > bx) e.fx = bx;
				if (e.fy > by) e.fy = by;
			}
			if (e.fx == bx && e.fy == by) { // landed: following = false; ignorePlayerAnim; Sprite.Play("laugh"); Scale.X = 1
				e.counter = 4; e.timer = 0; d.ignoreAnim = true; d.spr.play("laugh"); d.face = 1.0f;
			}
		}
	}
	if (e.collidable && !p.dead && e.counter >= 3 && e.counter != 254) { // PlayerCollider(OnPlayer): Hitbox(6, 6, -3, -7) while Collidable
		if (e.fx - 3.0f < (float)p.right() && e.fx + 3.0f > (float)p.left() && e.fy - 7.0f < (float)p.bottom() && e.fy - 1.0f > (float)p.top())
			p.die("badeline"); // player.Die((player.Position - Position).SafeNormalize())
	}
	if (d.popLeft > 0) { // PopIntoExistance tween (runs alongside the move tween)
		d.popLeft -= DT;
		float k = easeCubeIn(fminf(fmaxf(1.0f - d.popLeft / 0.5f, 0.0f), 1.0f));
		d.sc = k; d.alpha = k;
	}
	d.spr.scx = d.sc * d.face; d.spr.scy = d.sc;
	if (d.spr.scx != 0.f) d.hair.facing = d.spr.scx > 0.f ? 1 : -1; // Update: Hair.Facing = Sign(Sprite.Scale.X)
	d.hair.alpha = d.alpha; // PopIntoExistance: Hair.Alpha = t.Eased
	e.x = (int)floorf(e.fx); e.y = (int)floorf(e.fy); // the draw pass culls against e.x/y + e.w/h
}
void dsHairAfterUpdate() { // Level.Update: PlayerHair.AfterUpdate after the entities moved
	for (Ent &e : ents) if (e.type == E_DARKCHASER && !e.removed) { DsData &d = dsd[(size_t)e.aux]; d.hair.after(d.spr, e.fx + d.spr.px, e.fy + d.spr.py, d.spr.scy); }
}
static void dsRender(const Ent &e, float cx, float cy, bool front) { // drawNewEntity hands a const Ent&; dsd is a separate global
	DsData &d = dsd[(size_t)e.aux];
	if ((d.depth < 0) != front || !e.visible || e.removed) return; // drawn in the pass of its depth, right after the TrailManager snapshots (depth + 1)
	if (d.hairVis && d.sc != 0.f) d.hair.render(d.spr, -cx, -cy, d.spr.scx, d.alpha); // the Hair component is added before the Sprite
	d.spr.render(e.fx, e.fy, cx, cy, 0, d.alpha);
}

// ------------------------------------------------------------------ CS02_BadelineIntro (the room "3" fixture talks)
static Coro evTurnAround() { // TurnAround: facing, then camera to the level's left edge (ZoomTo: M4)
	player.facing = -1;
	co_await waitSeconds(0.2f);
	const Room &r = map.rooms[curRoom];
	co_await sub(csCamTo((float)r.left(), camY, 0.5f));
	co_await sub(csZoomTo(84.f, 135.f, 2.f, 0.5f)); // Level.ZoomTo(new Vector2(84, 135), 2f, 0.5f)
	co_await waitSeconds(0.2f);
}
static Coro evRevealBadeline() { // RevealBadeline: hover on, fallSlow, a 1 s CubeInOut glide to Position + (8, -24), then the player faces it
	int bi = dsRoomChaser(); if (bi < 0) co_return;
	int fromX = (int)ents[(size_t)bi].fx, fromY = (int)ents[(size_t)bi].fy;
	int toX = (int)dsd[ents[(size_t)bi].aux].endX, toY = (int)dsd[ents[(size_t)bi].aux].endY; // badelineEndPosition (fixed by the CS02_BadelineIntro ctor from the load position)
	Audio::Play("event:/game/02_old_site/sequence_badeline_intro", (float)fromX, (float)fromY); // Audio.Play("event:/game/02_old_site/sequence_badeline_intro", badeline.Position)
	co_await waitSeconds(0.1f);
	displacementAddBurst((float)fromX, (float)fromY - 4.f, 0.8f, 8.f, 48.f, 0.5f); // Level.Displacement.AddBurst(badeline.Position + (0, -4), 0.8, 8, 48, 0.5)
	co_await waitSeconds(0.1f);
	{ Ent &e = ents[(size_t)bi]; DsData &d = dsd[e.aux]; d.hover = true; d.hairVis = true; d.spr.play("fallSlow"); } // Hair.Visible = true
	for (float t = 0; t < 1.0f; t += DT) { // the coroutine reveals over the popped-in chaser (Hovering bob rides under the glide)
		float k = cubeInOut(fminf(t, 1.0f));
		Ent &e = ents[(size_t)bi];
		e.fx = (float)fromX + (float)(toX - fromX) * k;
		e.fy = (float)fromY + (float)(toY - fromY) * k;
		co_await waitFrame();
	}
	{ Ent &e = ents[(size_t)bi]; e.fx = (float)toX; e.fy = (float)toY; }
	player.facing = sgn((float)toX - (float)player.x);
	co_await waitSeconds(1.0f);
}
static Coro evStartLaughing() { // StartLaughing: wait 0.2 then laugh
	co_await waitSeconds(0.2f);
	int bi = dsRoomChaser(); if (bi >= 0) dsd[ents[(size_t)bi].aux].spr.play("laugh");
}
static Coro evStopLaughing() { // StopLaughing
	int bi = dsRoomChaser(); if (bi >= 0) dsd[ents[(size_t)bi].aux].spr.play("fallSlow");
	co_await waitFrame();
}
std::vector<std::function<Coro()>> oldsiteEvents() { // built outside the coroutine (lambda-list avoidance)
	std::vector<std::function<Coro()>> v;
	v.push_back(evTurnAround); v.push_back(evRevealBadeline); v.push_back(evStartLaughing); v.push_back(evStopLaughing);
	return v;
}
bool oiOn = false; float oiTarget = 0.f, oiFade = 0.f; // CS02_BadelineIntro.anxietyFadeTarget / anxietyFade (csFxTick runs Update)
static Coro oldsiteIntro() {
	oiOn = true; oiTarget = 1.f; distortAnxietyOriginX = 0.5f; distortAnxietyOriginY = 0.75f; // anxietyFadeTarget = 1; Distort.AnxietyOrigin = (0.5, 0.75)
	co_await sub(csWaitPlayerGround());
	csPlayerFreeze(); // player.StateMachine.State = 11 (Locked)
	co_await waitSeconds(1.0f);
	if (mapNames[mapIndex][1] == '-') Audio::SetMusic("event:/music/lvl2/evil_madeline"); // Session.Area.Mode == Normal
	co_await sub(csSay("CH2_BADELINE_INTRO", oldsiteEvents()));
	oiTarget = 0.f; // anxietyFadeTarget = 0
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack(0.5f) (the camera re-centres in the OnEnd)
}
static void oldsiteIntroEnd(bool) { // CutsceneEntity.OnEnd (also runs on skip)
	Audio::SetMusic(nullptr); // CS02_BadelineIntro.OnEnd: Audio.SetMusic(null)
	oiOn = false; oiFade = 0.f; distortAnxiety = 0.f; // Distort.Anxiety = 0
	csPlayerRelease();
	player.facing = -1;
	player.justRespawned = true; // (vanilla OnEnd)
	int bi = dsRoomChaser();
	if (bi >= 0) {
		Ent &e = ents[(size_t)bi]; DsData &d = dsd[e.aux];
		e.fx = d.endX; e.fy = d.endY; // badeline.Position = badelineEndPosition
		e.visible = true; d.hairVis = true; d.hover = false; d.hoverT = 0;
		d.spr.play("fallSlow");
		d.sc = d.alpha = 1;
		e.counter = 0; e.timer = 0; // badeline.Add(Coroutine(StartChasingRoutine)): wait JustRespawned -> capture -> chase
	}
	if (csCamFree) { csCamFree = false; cameraTargetAt(player.x, player.y, &camX, &camY); } // ZoomBack
	sessFlags.insert("evil_maddy_intro");
	csBadeline = false;
}
void oldsiteIntroStart() {
	if (csRunning) csEnd(false); // a reload during the scene re-adds it (the chaser fixture is recreated by the load)
	csStart("CS02_BadelineIntro", oldsiteIntro(), oldsiteIntroEnd);
}

// ------------------------------------------------------------------ Memorial (Celeste/Memorial.cs + MemorialText.cs; 1A/1H lvl_end + 2A lvl_end/lvl_start)
// Ent fields: counter = Show (wasShowing); at = the text alpha; pct = the text index; timer = the dreamy clock;
// h = the message length (was 0). The reveal-cadence strip (Tiles?) draws in the HUD pass at 1/6 of vanilla's
// 1920x1080 MemorialText.Render layout. Gaps (M4): the looping memorial sfx, Audio.SetMusicParam("end", 1).
std::u32string mmMsg;
static void mmLoadMsg() { // Dialog.Clean("memorial"): the '=MEMORIAL' dialog.txt block's pages, newline-joined
	if (!mmMsg.empty()) return;
	size_t n; uint8_t *d = plat_load(dialogPath(), &n);
	if (!d) { mmMsg = U"-- CELESTE MOUNTAIN --"; return; }
	std::string s((const char *)d, n); free(d);
	size_t p = s.find("=MEMORIAL\n");
	if (p == std::string::npos) { mmMsg = U"-- CELESTE MOUNTAIN --"; return; }
	p += 10;
	size_t e = s.find("\n=", p);
	if (e == std::string::npos) e = s.size();
	while (p < e) {
		size_t le = s.find('\n', p);
		if (le == std::string::npos || le > e) le = e;
		std::string l = s.substr(p, le - p); p = le + 1;
		if (l.empty()) continue;
		size_t a = l.find('|'); if (a == std::string::npos) continue;              // spec|
		size_t b = l.find('|', a + 1); if (b == std::string::npos) continue;      // |anchor|
		size_t c = l.find('|', b + 1); if (c == std::string::npos) continue;      // |trig|
		if (!mmMsg.empty()) mmMsg += '\n';
		mmMsg += textCodepoints(l.substr(c + 1));
	}
}
static int mmFirstLine() { int k = 0; while (k < (int)mmMsg.size() && mmMsg[k] != '\n') k++; return k; }
static bool memorialDreamy() { return sessDreaming; } // Session.Dreaming
static int mmFloaty[3]; static int mmFloatyN = 0;
void memorialLoad(Ent &e) {
	e.w = 60; e.h = 80; e.collidable = false; // the Show hitbox lives in memorialUpdate
	e.x -= 30; e.y -= 60; // Collider(60, 80, -30, -60) -> the box is all the culling cares about
	e.counter = e.timer = 0; e.at = e.pct = 0;
	e.visible = findSub("scenery/memorial/memorial") >= 0;
	if (mmFloatyN == 0 && memorialDreamy()) { // dreamy floatytext frames (1 per 0.1s loop)
		for (int i = 0; i < 3; i++) { char nm[64]; snprintf(nm, sizeof nm, "scenery/memorial/floatytext%02d", i); mmFloaty[mmFloatyN] = findSub(nm); if (mmFloaty[mmFloatyN] >= 0) mmFloatyN++; }
	}
	mmLoadMsg(); e.d.flags = (int)mmMsg.size(); // MemorialText: message length
	e.d.ny = memorialDreamy() ? 1 : 0; // dreamy flag rides d.ny (the port keeps no Session.Dreaming field)
}
void memorialUpdate(int i) {
	Ent &e = ents[i]; Player &p = player;
	if (e.removed) return;
	e.timer += DT; // dreamy clock
	bool show = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), (float)e.x, (float)e.y, (float)(e.x + 60), (float)(e.y + 80));
	if (show) { // text.Show: MemorialText.Update
		e.at = approach(e.at, 1.0f, DT * 2.0f);                                 // alpha
		if (e.at >= 1.0f) e.pct = approach(e.pct, (float)e.d.flags, 32.0f * DT); // index, 32 chars/s
	} else {
		e.at = approach(e.at, 0.0f, DT);
		if (e.at <= 0) e.pct = (float)mmFirstLine();                            // index = CountToNewline(0)
	}
	e.counter = show; // wasShowing
}
// MemorialText.Render at Tags.HUD scale (1/6 of the 1920x1080 layout): pos = (Memorial - Camera)*6, -350 - LineHeight*3.3;
// per-line centred columns of widest*0.9, the dreamy variant scrambles chars through the message with a sine bob.
void memorialHud() {
	int bi = -1;
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_MEMORIAL && !ents[i].removed) { bi = (int)i; break; }
	if (bi < 0) return;
	Ent &e = ents[bi];
	if (e.pct <= 0 || e.at <= 0) return;
	const char32_t *m = mmMsg.c_str();
	float widest = 0.0f;
	for (uint32_t c : mmMsg) { const Glyph *g = glyphFor(c); if (g) widest = fmaxf(widest, (float)g->xadv); } // widestCharacter = max Measure(ch).X ...
	widest *= 0.9f;                                                                                                      // ... * 0.9
	const float S = 1.0f / 6.0f;
	float num = cubeInOut(e.at);
	int n2 = (int)fminf((float)e.d.flags, e.pct);
	float num4 = 64.0f * (1.0f - num); // the first-line slide-in offset; line step = LineHeight * 1.1
	int col = 0, len = 0;
	uint32_t white = 0xFFFFFF00u | (uint32_t)(fminf(fmaxf(num, 0.0f), 1.0f) * 255.0f); // Color.White * num
	for (int i = 0; i < n2; i++) {
		uint32_t c = m[i];
		if (c == '\n') { col = 0; num4 += (float)fontLine * 1.1f; continue; }
		if (col == 0) { int j = i; while (m[j] && m[j] != '\n') j++; len = j - i; } // CountToNewline
		uint32_t ch = c; float bob = 0, flip = 1;
		if (memorialDreamy() && c != ' ' && c != '-') { // Dreamy: the shown char comes from the sine offset into the message
			int k = (int)(sinf(e.timer * 2.0f + (float)i / 8.0f) * 4.0);
			ch = m[(i + k + (int)mmMsg.size()) % (int)mmMsg.size()];
			bob = sinf(e.timer * 2.0f + (float)i / 8.0f) * 8.0f;
			flip = sinf(e.timer * 4.0f + (float)i / 16.0f) < 0 ? 1 : -1;
		}
		const Glyph *g = glyphFor(ch);
		if (g && (i < (int)mmMsg.size())) {
			float num7 = -(float)len * widest / 2.0f + ((float)col + 0.5f) * widest; // the column's centred x
			float X = (assists().MirrorMode ? 1920.0f - ((float)e.x + 30.0f - camX) * 6.0f : ((float)e.x + 30.0f - camX) * 6.0f) + num7, // MemorialText.Render: val.X = 1920 - val.X

			      Y = ((float)e.y + 60.0f - camY) * 6.0f - 350.0f - (float)fontLine * 3.3f + num4 + bob;
			// ActiveFont.Draw(char, pos, justify (0.5, 1), scale (flip, 1)): PixelFontSize.Draw places the glyph at floor(pos + (offset - (xadvance * 0.5, LineHeight)) * scale)
			float gx = floorf(X + ((float)g->xo - (float)g->xadv * 0.5f) * flip), gy = floorf(Y + (float)g->yo - (float)fontLine);
			drawCalls++; drawGlyph(g, gx * S, gy * S, flip * S, S, 0, white);
		}
		col++;
	}
}
void memorialDraw(const Ent &e, float cx, float cy) { // Depth 100: the back pass
	int s = findSub("scenery/memorial/memorial");
	if (s < 0) return;
	{ // the statue: Image origin (Width/2, Height) at Position (e.x/y are the Collider's -30/-60-shifted box)
		const Sub &u = subs[s];
		drawSub(s, floorf((float)e.x + 30.0f - cx), floorf((float)e.y + 60.0f - cy), (float)u.w / 2.0f, (float)u.h); // world -> view (the draw passes get the camera, not a transform)
	}
	if (e.d.ny == 1 && mmFloatyN > 0) { // dreamyText (2A lvl_start): Position + (-Width/2, -33), 0.1s loop
		int fr = mmFloaty[(int)fmodf(e.timer / 0.1f, (float)mmFloatyN)];
		const Sub &u = subs[fr];
		drawSub(fr, floorf((float)e.x + 30.0f - (float)u.w / 2.0f - cx), floorf((float)e.y + 60.0f - 33.0f - cy), 0, 0);
	}
}

// ------------------------------------------------------------------ ClutterCabinet (3-A scenery; Celeste/ClutterCabinet.cs)
// Sprite 'clutterCabinet' (objects/resortclutter/cabinet00..15, Justify (0.5, 0.5), Position + (8,8), Depth -10001).
// Ent fields: counter = anim phase (0 idle, 1 open 0-2@0.08, 2 openLoop 2-7@0.09, 3 close 8-15@0.08), pct = frame,
// timer = frame clock, flag = Opened. ClutterAbsorbEffect (entities/clutter.cpp) opens and closes them.
static int cabSub[16]; static bool cabSubTried = false;
static void cabEnsureSubs() {
	if (cabSubTried) return;
	cabSubTried = true;
	for (int i = 0; i < 16; i++) { char nm[64]; snprintf(nm, sizeof nm, "objects/resortclutter/cabinet%02d", i); cabSub[i] = findSub(nm); }
}
void cabinetLoad(Ent &e) {
	e.w = e.h = 0; e.collidable = false; e.fx = (float)e.d.x; e.fy = (float)e.d.y;
	e.x = e.d.x - 48; e.y = e.d.y - 48; e.w = e.h = 96; // draw-culling bounds around Position + (8,8)
	e.counter = 0; e.pct = 0; e.timer = 0; e.flag = false; // idle
	e.visible = true;
	cabEnsureSubs();
	e.visible = cabSub[0] >= 0;
}
void cabinetUpdate(int i) {
	Ent &e = ents[i];
	if (e.removed) return;
	switch (e.counter) {
	case 1: // open: 0-2 @ 0.08 then goto opened (restarts at frame 2)
		e.timer += DT;
		while (e.timer >= 0.08f && e.counter == 1) { e.timer -= 0.08f; e.pct += 1.0f; if (e.pct >= 3) { e.counter = 2; e.pct = 2; } }
		break;
	case 2: // opened loop: 2-7 @ 0.09
		e.timer += DT;
		while (e.timer >= 0.09f) { e.timer -= 0.09f; e.pct += 1.0f; if (e.pct > 7) e.pct = 2; }
		break;
	case 3: // close: 8-15 @ 0.08 then goto idle
		e.timer += DT;
		while (e.timer >= 0.08f && e.counter == 3) { e.timer -= 0.08f; e.pct += 1.0f; if (e.pct >= 16) { e.counter = 0; e.pct = 0; } }
		break;
	default: break;
	}
}
void cabOpen(int i) { Ent &e = ents[i]; e.flag = true; e.counter = 1; e.pct = 0; e.timer = 0; }  // ClutterCabinet.Open: sprite.Play("open"); Opened = true
void cabClose(int i) { Ent &e = ents[i]; e.flag = false; e.counter = 3; e.pct = 8; e.timer = 0; } // ClutterCabinet.Close: sprite.Play("close"); Opened = false (plays even on a closed cabinet)
void cabinetDraw(const Ent &e, float cx, float cy) { // Depth -10001: front pass
	(void)cx; (void)cy;
	int s = cabSub[(int)fminf(fmaxf(e.pct, 0.0f), 15.0f)];
	if (s < 0) return;
	const Sub &u = subs[s];
	drawSub(s, e.fx - cx + 8.0f, e.fy - cy + 8.0f, (float)u.w / 2.0f, (float)u.h / 2.0f);
}

// ------------------------------------------------------------------ RidgeGate (4-A b-00; Celeste/RidgeGate.cs)
// Level.cs spawns the gate only when GotCollectables(e): every listed 'room:id' strawberry is in Session.Strawberries.
// The port resolves room:id through the room's EntDatas by the raw map id (EntData.id). 'keys' stays unparsed -
// none of vanilla's five gates uses it. Four of the five have a node (outside the room edge): when the player is inside
// the gate at load, it starts at the node and slides in after 0.5 s (EnterSequence); the 'ridge' image default holds
// (farewellGate is only given for the B/C variants).
void ridgeGateLoad(Ent &e) {
	std::string s = entString(e.d);
	bool got = true; size_t p = 0;
	while (p < s.size()) {
		size_t c = s.find(',', p);
		if (c == std::string::npos) c = s.size();
		std::string v = s.substr(p, c - p); p = c + 1;
		size_t cl = v.find(':');
		if (cl == std::string::npos) continue;
		std::string rn = v.substr(0, cl);
		int rid = atoi(v.c_str() + cl + 1);
		bool have = false;
		for (size_t j = 0; j < map.rooms.size() && !have; j++) {
			if (map.rooms[j].name != rn) continue;
			const Room &rr = map.rooms[j];
			for (size_t k = 0; k < rr.ents.size() && !have; k++) {
				if (rr.ents[k].type != E_BERRY || rr.ents[k].id != rid) continue;
				uint32_t id = (uint32_t)((j << 16) | (int)k);
				for (uint32_t b : sess.berries) if (b == id) { have = true; break; }
			}
		}
		if (!have) got = false;
	}
	if (!got) { e.removed = true; e.collidable = false; return; } // never Added
	e.w = e.d.w; e.h = e.d.h; e.collidable = true; e.visible = findSub("objects/ridgeGate") >= 0; // Solid(position, width, height, safe: true)
	e.co.pc = 99; e.co.wait = 0; e.remX = e.remY = 0;
	bool hasNode = e.d.nx != e.d.x || e.d.ny != e.d.y; // convert.py: nodes[0], else the entity position
	if (hasNode && !player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), e.l(), e.t(), e.r(), e.b())) {
		// Awake: node.HasValue && CollideCheck<Player>(): Visible = Collidable = false; Position = node; Add(Coroutine(EnterSequence(position)))
		e.x = e.d.nx; e.y = e.d.ny; e.collidable = false; e.visible = false;
		e.co.pc = 0;
	}
}
static void rgMoveH(int i, float amt) { Ent &e = ents[i]; e.liftX = 0; e.remX += amt; int n = roundEven(e.remX); if (n) { e.remX -= n; solidMoveHExact(i, n); } }
static void rgMoveV(int i, float amt) { Ent &e = ents[i]; e.liftY = 0; e.remY += amt; int n = roundEven(e.remY); if (n) { e.remY -= n; solidMoveVExact(i, n); } }
void ridgeGateUpdate(int i) { // RidgeGate.EnterSequence (the stone_blockade sfx is audio)
	Ent &e = ents[i];
	if (e.removed || e.co.pc == 99) return;
	CO_BEGIN(e.co)
		e.collidable = true; e.visible = findSub("objects/ridgeGate") >= 0; // Collidable = Visible = true
		WAIT(e.co, 1, 0.25f);
		WAIT(e.co, 2, 0.25f);
		e.startX = e.x; e.startY = e.y; e.pct = 0; // Tween (Oneshot, Ease.CubeOut, 1 s): MoveTo(Vector2.Lerp(start, moveTo, t.Eased))
		for (;;) {
			YIELD(e.co, 3);
			e.pct += DT;
			{
				float k = easeCubeOut(fminf(e.pct, 1.0f));
				float tx = (float)e.startX + ((float)e.d.x - (float)e.startX) * k, ty = (float)e.startY + ((float)e.d.y - (float)e.startY) * k;
				rgMoveH(i, tx - ((float)e.x + e.remX));
				rgMoveV(i, ty - ((float)e.y + e.remY));
			}
			if (e.pct >= 1.0f) break;
		}
		e.co.pc = 99; return;
	case 99:;
	CO_END(e.co)
}

void dsRenderAll(float cx, float cy, bool front) { for (const Ent &e : ents) if (e.type == E_DARKCHASER) dsRender(e, cx, cy, front); }
