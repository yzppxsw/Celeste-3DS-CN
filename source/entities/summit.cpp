// summit.cpp - 7A summit sweep. Included from objects.cpp (after deco.cpp); the E_* dispatch cases
// live in objects.cpp.
//
// Every entity here draws only its real textures (found by name in atlas.bin; tools/convert.py packs the
// scenery/summit*, collectables/summitgems, scenery/bridge_fixed and trapdoor frames). Where a texture or a presentation
// system is not available the entity simply draws nothing - there are no stand-in shapes (see ROADMAP.md).
//
// Decomp depths: SummitCloud -10550 (post pass, drawn in front of the player like the other negative
// depths - see decoPre).
#include "game_internal.h"

// ------------------------------------------------------------------ SummitCloud (depth -10550)
// Summit/SummitCloud.cs: a parallax background cloud (Position + (Position + (64,32) - cameraCenter)
// * (0.1 + diff)) with an image that bobs on a random SineWave. Calc.Random is the game's time-seeded global RNG ->
// a private per-entity DotNetRandom drives the choices.
static int sumCloudSub[2] = {-2, -2};
void summitCloudLoad(Ent &e) {
	e.w = e.h = 0; e.collidable = false;
	if (sumCloudSub[0] == -2) { sumCloudSub[0] = findSub("scenery/summitclouds/cloud00"); sumCloudSub[1] = findSub("scenery/summitclouds/cloud01"); } // GetAtlasSubtextures stops at the first missing index
	DotNetRandom rnd; rnd.init(e.roomIdx * 100003 + e.entIdx * 31 + 7);
	e.fx = rnd.range(0.1f, 0.2f);      // diff = Calc.Random.Range(0.1f, 0.2f)
	e.counter = rnd.next(2);           // Calc.Random.Choose(atlasSubtextures)
	e.flag = rnd.next(2) == 0;         // image.Scale.X = Calc.Random.Choose(-1, 1)
	e.fy = rnd.range(0.05f, 0.15f);    // SineWave(Calc.Random.Range(0.05f, 0.15f))
	e.timer = rnd.nextFloat() * 6.2831855f * 2.0f; // SineWave.Randomize: Counter = NextFloat() * PI*2*2
	e.pct = sinf(e.timer) * 8.0f;
}
void summitCloudUpdate(int i) {
	Ent &e = ents[i];
	e.timer = fmodf(e.timer + 6.2831855f * e.fy * DT, 25.132742f); // SineWave.Counter wraps at 8 PI
	e.pct = sinf(e.timer) * 8.0f;      // OnUpdate: image.Y = Value * 8
}
void summitCloudDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front) return; // depth -10550: rendered after (in front of) the player
	int s = sumCloudSub[e.counter & 1];
	if (s < 0) return;
	// RenderPosition: Camera.Position + (160, 90) is the screen centre
	float rx = (float)e.x + ((float)e.x + 64.0f - (cx + 160.0f)) * (0.1f + e.fx) - cx;
	float ry = (float)e.y + ((float)e.y + 32.0f - (cy + 90.0f)) * (0.1f + e.fx) + e.pct - cy;
	if (rx < -128 || ry < -96 || rx > VIEW_W + 128 || ry > VIEW_H + 96) return;
	const Sub &u = subs[s];
	drawSub(s, floorf(rx), floorf(ry), (float)u.w / 2.0f, (float)u.h / 2.0f, e.flag ? -1.0f : 1.0f, 1.0f);
}

// ------------------------------------------------------------------ SummitGem (depth 0) / SummitGemManager (depth -10010)
static int sgSub[6][14], sgBg[6]; static bool sgTried = false;
static void sgEnsure() {
	if (sgTried) return;
	sgTried = true;
	for (int g = 0; g < 6; g++) {
		char nm[80]; snprintf(nm, sizeof nm, "collectables/summitgems/%d/bg", g); sgBg[g] = findSub(nm);
		for (int f = 0; f < 14; f++) { snprintf(nm, sizeof nm, "collectables/summitgems/%d/gem%02d", g, f); sgSub[g][f] = findSub(nm); }
	}
}
static bool summitGemSmashed(const Ent &e) { return sessFlags.count("summitgem_" + std::to_string(e.counter)) > 0; } // Session.SummitGems[GemID]
static PColor summitGemColor(int id) { // SummitGem.GemColors
	static const uint32_t c[6] = {0x9ee9ff, 0x54baff, 0x90ff2d, 0xffd300, 0xff609d, 0xc5e1ba};
	return pcHex(c[id >= 0 && id < 6 ? id : 0]);
}
static Coro summitGemSmashRoutine(int i) { // SmashRoutine: Visible/Collidable off -> Freeze(0.1) -> TimeRate 0.5->1 -> RemoveSelf
	ents[i].visible = false; ents[i].collidable = false;
	player.stamina = 110; // player.Stamina = 110f
	goneEnts.push_back({ents[i].roomIdx, ents[i].entIdx});            // Session.DoNotLoad.Add(GID)
	sessFlags.insert("summitgem_" + std::to_string(ents[i].counter)); // Session.SummitGems[GemID] = true
	sess.summitGems |= (uint8_t)(1u << ents[i].counter); prof.summitGems |= (uint8_t)(1u << ents[i].counter); // SummitGem.OnPlayer: Session.SummitGems[GemID] = true; SaveData.RegisterSummitGem saveDirtyMark(); // SaveData.RegisterSummitGem(GemID)
	celesteFreeze(0.1f); // Celeste.Freeze(0.1) (shake/SlashFx/AbsorbOrbs/Flash/BgFlash/audio are presentation)
	{ // P_Shatter.Color = GemColors[GemID]; two bursts across the player's speed
		float num = atan2f(player.spdY, player.spdX);
		PColor gc = summitGemColor(ents[i].counter);
		pEmitNColDir(PS_FG, PT_SummitGem_P_Shatter, 5, (float)ents[i].x, (float)ents[i].y, 4.f, 4.f, gc, num - PC_PI / 2.f);
		pEmitNColDir(PS_FG, PT_SummitGem_P_Shatter, 5, (float)ents[i].x, (float)ents[i].y, 4.f, 4.f, gc, num + PC_PI / 2.f);
	}
	timeRate = 0.5f;     // Engine.TimeRate = 0.5f
	while (timeRate < 1.0f) { timeRate += RAW_DT * 0.5f; co_await waitFrame(); } // while (TimeRate < 1) += RawDeltaTime * 0.5f
	timeRate = 1.0f;
	ents[i].removed = true; // RemoveSelf
}
void summitGemLoad(Ent &e) {
	e.w = e.h = 0;
	sgEnsure();
	e.counter = e.d.flags & 7; // GemID (data.Int("gem"))
	e.timer = 0;               // sprite loop clock
	e.co3 = -1;                // smash routine slot (allocated on first dash hit)
}
void summitGemUpdate(int i) {
	Ent &e = ents[i];
	e.timer += DT;                                  // Sprite "idle" loop, 14 frames @ 0.08
	if (e.co3 >= 0) coros[e.co3].update();
}
void summitGemPlayerCollider(int i, int hl, int ht, int hr, int hb) { // PlayerCollider(OnPlayer)
	Ent &e = ents[i];
	if (!e.visible || e.removed || summitGemSmashed(e)) return;
	if (!overlap(hl, ht, hr, hb, e.x - 6, e.y - 6, e.x + 6, e.y + 6)) return; // Hitbox(12,12,-6,-6)
	if (player.dashAttacking()) {
		if (e.co3 < 0 || !coros[e.co3].active) { e.co3 = coroAlloc(); coros[e.co3].start(summitGemSmashRoutine(i)); }
		return;
	}
	player.pointBounce((float)e.x, (float)e.y); // PointBounce(base.Center) (wiggle/sfx/rumble are presentation)
}
void summitGemDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || !e.visible || e.removed) return; // depth 0: drawn with the player's layer
	int g = e.counter & 7;
	if (g >= 6) return;
	int s = sgSub[g][(int)(e.timer / 0.08f) % 14];
	if (s < 0) return;
	const Sub &u = subs[s];
	bool saved = (prof.summitGems >> g) & 1; // SaveData.SummitGems[GemID]: Color.White * 0.5
	if (saved) plat_alpha = 0.5f;
	drawSub(s, floorf((float)e.x - cx), floorf((float)e.y - cy), (float)u.w / 2.0f, (float)u.h / 2.0f);
	plat_alpha = 1.0f;
}

// SummitGemManager.Gem: Bg + Sprite ("idle" loop / "spin" once, 14 frames @ 0.05) + BloomPoint, depth -10010
std::deque<SgmData> sgmd;
static Coro summitGemMgrRoutine(int slot, float mx, float my) { // SummitGemManager.Routine() (mx/my = the manager's Position)
	SgmData &m = sgmd[slot];
	if (sess.heart) { for (SgmGem &g : m.g) g.gone = true; co_return; } // Session.HeartGem: Sprite.RemoveSelf on every gem; yield break
	for (;;) { // wait until the player is within 64px of the manager (player.Position)
		if (!player.dead) {
			float dx = (float)player.x - mx, dy = (float)player.y - my;
			if (dx * dx + dy * dy < 64.0f * 64.0f) break;
		}
		co_await waitFrame();
	}
	co_await waitSeconds(0.5f);
	bool alreadyHasHeart = sess.oldStats.valid ? sess.oldStats.a[0].heart != 0 : areaSave().heart != 0; // Session.OldStats.Modes[0].HeartGem
	int broken = 0;
	for (int index = 0; index < (int)m.g.size(); index++) {
		bool flag = sessFlags.count("summitgem_" + std::to_string(index)) > 0; // Session.SummitGems[index]
		if (!alreadyHasHeart) flag = flag || ((prof.summitGems >> index) & 1);  // |= SaveData.Instance.SummitGems[index]
		if (!flag) continue;
		SgmGem &g = m.g[index];
		g.spin = true; g.frame = 0; g.t = 0; // Sprite.Play("spin") (audio gem_unlock_n is presentation)
		while (g.spin) { // while (CurrentAnimationID == "spin")
			g.bloom = approach(g.bloom, 1.0f, DT * 3.0f);
			if (g.bloom > 0.5f) { g.shx = (float)m.rnd.next(3) - 1.0f; g.shy = (float)m.rnd.next(3) - 1.0f; } // Calc.Random.ShakeVector()
			g.sy -= DT * 8.0f;
			g.scale = 1.0f + g.bloom * 0.1f;
			co_await waitFrame();
		}
		co_await waitSeconds(0.2f);
		for (int k = 0; k < 20; k++) { // level.Shake(); the 20 P_Shatter particles around the gem
			float ang = prFloat() * 6.2831855f;
			pEmitColDir(PS_FG, PT_SummitGem_P_Shatter, g.x + floorf(prRange(-8.f, 8.f)), g.y + floorf(prRange(-8.f, 8.f)), summitGemColor(index), ang);
		}
		broken++;
		g.gone = true; // Bloom.RemoveSelf(); Sprite.RemoveSelf()
		co_await waitSeconds(0.25f);
	}
	if (broken < 6) co_return; // all six session gems unlock the heart
	int h = -1;
	for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_HEART && !ents[k].removed) { h = (int)k; break; }
	if (h < 0) co_return; // FindFirst<HeartGem>() == null
	co_await waitSeconds(0.1f);
	float fx = (float)ents[h].x, fy = (float)ents[h].y, tx = mx, ty = my - 16.0f;
	for (float t = 0.0f; t < 1.0f; t += DT) { // heart.Position = Vector2.Lerp(from, Position + (0,-16), Ease.CubeOut(p))
		if (ents[h].removed) break; // heart.Scene == null
		ents[h].x = (int)nearbyintf(fx + (tx - fx) * cubeOut(t));
		ents[h].y = (int)nearbyintf(fy + (ty - fy) * cubeOut(t));
		co_await waitFrame();
	}
}
void summitGemMgrLoad(Ent &e) {
	e.w = e.h = 0; e.collidable = false;
	sgEnsure();
	e.aux = (int)sgmd.size(); sgmd.emplace_back();
	SgmData &m = sgmd.back();
	m.rnd.init(e.roomIdx * 100003 + e.entIdx * 31 + 13); // Calc.Random is the time-seeded global RNG
	for (size_t k = 0; k + 1 < e.d.tiles.size(); k += 2) { // Gem(index, nodes[k]): every node is a slot (convert.py keeps them as int16 pairs)
		SgmGem g; g.x = (float)(int16_t)e.d.tiles[k]; g.y = (float)(int16_t)e.d.tiles[k + 1]; m.g.push_back(g);
	}
	e.co3 = coroAlloc();
	coros[e.co3].start(summitGemMgrRoutine(e.aux, (float)e.x, (float)e.y)); // Add(new Coroutine(Routine()))
}
void summitGemMgrUpdate(int i) {
	Ent &e = ents[i];
	if (e.co3 >= 0) coros[e.co3].update(); // the manager's Coroutine runs before the Gem entities (Awake adds them after the manager)
	SgmData &m = sgmd[e.aux];
	for (SgmGem &g : m.g) { // Gem.Update: Sprite animation (the spin goes back to idle)
		if (g.gone) continue;
		g.t += DT;
		if (g.t >= 0.05f) {
			g.t -= 0.05f; g.frame++;
			if (g.frame >= 14) { g.frame = 0; g.spin = false; }
		}
	}
}
void summitGemMgrDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front) return; // depth -10010
	SgmData &m = sgmd[e.aux];
	for (size_t k = 0; k < m.g.size() && k < 6; k++) {
		const SgmGem &g = m.g[k];
		float x = floorf(g.x - cx), y = floorf(g.y - cy);
		if (sgBg[k] >= 0) { const Sub &u = subs[sgBg[k]]; drawSub(sgBg[k], x, y, (float)u.w / 2.0f, (float)u.h / 2.0f); } // Bg image
		if (g.gone) continue;
		bloomAdd(g.x, g.y + g.sy, g.bloom, 20.f); // BloomPoint(Alpha, 20) at Sprite.Position (Gem.Update copies it after the manager's coroutine moved the sprite)
		int s = sgSub[k][g.frame % 14];
		if (s < 0) continue;
		const Sub &u = subs[s];
		drawSub(s, floorf(g.x + g.shx - cx), floorf(g.y + g.sy + g.shy - cy), (float)u.w / 2.0f, (float)u.h / 2.0f, g.scale, g.scale);
	}
}

// ------------------------------------------------------------------ SummitCheckpoint (depth 8999)
static void summitCpKey(const Ent &e, char *fl, size_t n) { snprintf(fl, n, "summit_checkpoint_%d", e.d.flags); } // "summit_checkpoint_" + Number
static bool summitCpActivated(const Ent &e) {
	char fl[64]; summitCpKey(e, fl, sizeof fl);
	return sessFlags.count(fl) > 0;
}
static void summitCpActivate(Ent &e) { // SetFlag + Session.RespawnPoint = respawn
	char fl[64]; summitCpKey(e, fl, sizeof fl);
	sessFlags.insert(fl);
	e.flag = false; // Activated = true
	int r = roomAt(e.startX, e.startY); // respawn = Level.GetSpawnPoint(Position) (nearest spawn of the room at the position)
	int rx = e.startX, ry = e.startY;
	if (r >= 0) nearestSpawn(map.rooms[r], e.startX, e.startY, &rx, &ry);
	respawnX = rx; respawnY = ry; sess.hitCheckpoint = true; sessUpdateLevelStartDashes(); // SummitCheckpoint: RespawnPoint, UpdateLevelStartDashes, HitCheckpoint
	game_log("summit checkpoint");
	Audio::Play("event:/game/07_summit/checkpoint_confetti", (float)e.startX, (float)e.startY);
}
void summitCheckpointLoad(Ent &e) {
	e.w = 32; e.h = 32; e.x = e.startX - 16; e.y = e.startY - 8; // Collider(32,32,-16,-8)
	e.flag = !summitCpActivated(e); // Added: Activated = Session.GetFlag("summit_checkpoint_" + Number)
	// Awake: if (!Activated && CollideCheck<Player>()) { Activated = true; SetFlag; RespawnPoint = respawn }
	if (e.flag && !player.dead && overlap(player.left(), player.top(), player.right(), player.bottom(), e.l(), e.t(), e.r(), e.b()))
		summitCpActivate(e);
}
void summitCheckpointUpdate(int i) { // Update: player on the box, OnGround, Speed.Y >= 0 (displacement/confetti/audio are presentation)
	Ent &e = ents[i]; const Player &p = player;
	if (e.flag && !p.dead && p.onGround && p.spdY >= 0 &&
	    overlap(p.left(), p.top(), p.right(), p.bottom(), e.l(), e.t(), e.r(), e.b()))
		summitCpActivate(e);
}
void summitCheckpointDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || !e.visible) return;
	// Render: base texture at Position - (w/2 + 1, h/2) (Activated: base02; else base00/base01 toggling every 0.25 s),
	// then the two number digits justified (1,0) at Position + (-1, 1) and (0,0) at Position + (0, 1)
	bool activated = !e.flag;
	char nm[80];
	int bs;
	if (activated) bs = findSub("scenery/summitcheckpoints/base02");
	else bs = findSub(fmodf(sceneTime, 0.5f) > 0.25f ? "scenery/summitcheckpoints/base00" : "scenery/summitcheckpoints/base01"); // BetweenInterval(0.25) ? baseEmpty : baseToggle
	float px = floorf((float)e.startX - cx), py = floorf((float)e.startY - cy);
	if (bs >= 0) { const Sub &u = subs[bs]; drawSub(bs, px - (float)(u.w / 2 + 1), py - (float)(u.h / 2), 0, 0); }
	int num = e.d.flags;
	int d0 = (num / 10) % 10, d1 = num % 10; // Number.ToString("D2")
	snprintf(nm, sizeof nm, "scenery/summitcheckpoints/%s%02d", activated ? "number" : "numberbg", d0);
	int s0 = findSub(nm);
	snprintf(nm, sizeof nm, "scenery/summitcheckpoints/%s%02d", activated ? "number" : "numberbg", d1);
	int s1 = findSub(nm);
	if (s0 >= 0) { const Sub &u = subs[s0]; drawSub(s0, px - 1.0f - (float)u.w, py + 1.0f, 0, 0); }
	if (s1 >= 0) drawSub(s1, px, py + 1.0f, 0, 0);
}

// ------------------------------------------------------------------ Trapdoor (depth 8999, 3A + 7A d-03)
std::deque<TrapData> trapd;
void trapdoorLoad(Ent &e) {
	e.w = 24; e.h = 4; e.x = e.startX; e.y = e.startY + 6; // Collider(24,4,0,6)
	e.collidable = true; e.co3 = -1;
	TrapData td; td.sp.create("trapdoor"); // start = idle; sprite.Y = 6
	e.aux = (int)trapd.size(); trapd.push_back(td);
}
static Coro trapdoorOpenFromBottom(int slot) { // OpenFromBottom
	Sprite &sp = trapd[slot].sp;
	sp.scy = -1.0f;
	sp.play("open_partial");
	while (sp.animating) co_await waitFrame(); // PlayRoutine: while (Animating) yield return null
	co_await waitSeconds(0.1f);
	sp.rate = -1.0f;
	sp.play("open_partial", true);
	while (sp.animating) co_await waitFrame();
	sp.scy = 1.0f;
	sp.rate = 1.0f;
	sp.play("open", true);
}
void trapdoorPlayerCollider(int i, int hl, int ht, int hr, int hb) { // PlayerCollider(Open)
	Ent &e = ents[i];
	if (!e.collidable || e.removed) return;
	if (!overlap(hl, ht, hr, hb, e.l(), e.t(), e.r(), e.b())) return;
	e.collidable = false; // Open: Collidable = false (LightOcclude off)
	TrapData &td = trapd[e.aux];
	if (player.spdY >= 0) td.sp.play("open"); // from the top (audio trapdoor_fromtop)
	else { e.co3 = coroAlloc(); coros[e.co3].start(trapdoorOpenFromBottom(e.aux)); } // from the bottom (audio trapdoor_frombottom)
	game_log("trapdoor open");
	Audio::Play(player.spdY >= 0 ? "event:/game/03_resort/trapdoor_fromtop" : "event:/game/03_resort/trapdoor_frombottom", (float)e.startX, (float)e.startY);
}
void trapdoorUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)trapd.size()) return;
	trapd[e.aux].sp.update(DT);
	if (e.co3 >= 0) coros[e.co3].update();
}
void trapdoorDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || !e.visible || e.aux < 0 || e.aux >= (int)trapd.size()) return; // depth 8999: below the player
	Sprite &sp = trapd[e.aux].sp;
	sp.py = 6.0f; // sprite.Y = 6
	sp.render((float)e.startX, (float)e.startY, cx, cy);
}

// ------------------------------------------------------------------ CoverupWall (depth -13000, 1A/3A/7A b-03)
void coverupWallLoad(Ent &e) {
	e.w = e.d.w; e.h = e.d.h; // Collider(data.Width, data.Height) - an overlay over a hidden passage, never a Solid (no interaction at all)
	e.collidable = false;
}
void coverupWallDraw(const Ent &e, float cx, float cy, bool front) {
	if (!front || e.removed || !e.visible) return; // depth -13000: in front of the player, like the wall it imitates
	drawEntTiles(e, cx, cy); // Autotiler.GenerateOverlay tiles (converted into d.tiles by tools/convert.py)
}

// ------------------------------------------------------------------ Payphone (depth 1, 2A + 7A)
// Payphone.cs: sprite + lamp flicker; Broken/Sprite.Play("eat") belong to the credits cutscene (not ported).
// The flicker toggles the lamp VertexLight / BloomPoint and the "blink" overlay image (the light's Spotlight fields are never read by LightingRenderer).
std::deque<PayData> payd;
void summitClear() { payd.clear(); sgmd.clear(); trapd.clear(); } // room load (sprite component pool)
void payphoneLoad(Ent &e) {
	e.w = e.h = 0; e.collidable = false; // no collider at all
	PayData pd;
	pd.rnd.init(e.roomIdx * 100003 + e.entIdx * 31 + 11); // private RNG for the flicker (the global Calc.Random is time-seeded)
	pd.sp.create("payphone"); // GFX.SpriteBank.Create("payphone"): start = idle (0.5,1 origin; phone00 frame)
	e.aux = (int)payd.size();
	payd.push_back(pd);
}
void payphoneUpdate(int i) {
	Ent &e = ents[i];
	if (e.aux < 0 || e.aux >= (int)payd.size()) return;
	PayData &pd = payd[e.aux];
	pd.sp.update();
	pd.flickTimer -= DT; // while (!Broken)
	if (pd.flickTimer <= 0.0f) {
		if (sceneOnInterval(0.025f)) pd.blink = !(pd.rnd.nextFloat() > 0.5f); // flag = NextFloat() > 0.5: light/bloom visible = flag, Blink.Visible = !flag
		if (pd.flickTimer < -pd.flickFor) {
			static const float t4[4] = {0.4f, 0.6f, 0.8f, 1.0f}; // Calc.Random.Choose(0.4, 0.6, 0.8, 1)
			static const float f3[3] = {0.1f, 0.2f, 0.05f};      // Calc.Random.Choose(0.1, 0.2, 0.05)
			pd.flickTimer = t4[pd.rnd.next(4)];
			pd.flickFor = f3[pd.rnd.next(3)];
			pd.blink = false;
		}
	}
}
void payphoneDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || !e.visible || e.aux < 0 || e.aux >= (int)payd.size()) return; // depth 1: just behind the player
	PayData &pd = payd[e.aux];
	pd.sp.render((float)e.x, (float)e.y, cx, cy);
	if (!pd.blink) { lightingAdd((float)e.x - 6.f, (float)e.y - 45.f, 0xFFFFFFFFu, 1.f, 8.f, 96.f); bloomAdd((float)e.x - 6.f, (float)e.y - 45.f, 0.8f, 8.f); } // VertexLight((-6, -45), White, 1, 8, 96), BloomPoint((-6, -45), 0.8, 8)
	if (pd.blink) { // Blink image, Origin = Sprite.Origin
		static int blinkSub = -2;
		if (blinkSub == -2) blinkSub = findSub("cutscenes/payphone/blink");
		int ps = pd.sp.curSub();
		if (blinkSub >= 0 && ps >= 0) { const Sub &u = subs[ps]; drawSub(blinkSub, floorf((float)e.x - cx), floorf((float)e.y - cy), (float)u.w * 0.5f, (float)u.h); }
	}
}

// ------------------------------------------------------------------ BridgeFixed (7A / 8-Epilogue)
void bridgeFixedLoad(Ent &e) {
	e.w = e.d.w; e.h = 8; // Solid(data.Position, data.Width, 8, safe: true)
}
void bridgeFixedDraw(const Ent &e, float cx, float cy, bool front) {
	if (front || e.removed || !e.visible) return; // depth 0: drawn with the player's layer
	static int bridgeSub = -2;
	if (bridgeSub == -2) bridgeSub = findSub("scenery/bridge_fixed");
	if (bridgeSub < 0) return;
	const Sub &u = subs[bridgeSub];
	for (int i = 0; i < e.w; i += u.w) drawSub(bridgeSub, floorf((float)e.x + (float)i - cx), floorf((float)e.y - 8.0f - cy), 0, 0); // an Image per texture width at (i, -8)
}
