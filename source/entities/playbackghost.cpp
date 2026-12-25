// playbackghost.cpp - Celeste/PlayerPlayback.cs + PlaybackData.cs (Farewell tutorial ghosts, entity "playbackTutorial").
// PlaybackData.Tutorials: tools/playback_assets.py packs Content/Tutorials/*.bin into romfs/tutorials.bin (PlaybackData.Import, loaded on first use).
// The ghost is PlayerSprite(Playback) = Sprites.xml "player_playback" (copy of "player", path characters/player_playback/) + a PlayerHair (4 nodes, the hair sim of
// PlayerHair.AfterUpdate, run once per level update like Level.Update's PlayerHair loop), Depth 9008, Hitbox(8, 4, -4, -4), tinted with the recorded hair colour.
// Entity data (convert.py): tiles = tutorial name chars, 0, then x of the entity and of every node as int32 (2 x u16) -> rangeMinX / rangeMaxX.
// PlayerPlayback(Vector2, mode, timeline) of WaveDashPlaybackTutorial is entities/wavedash.cpp (wdPbInit); PlaybackBillboard is entities/playback.cpp.
#include "game_internal.h"

 // Player.ChaserState (Position relative to the first frame)
std::vector<std::pair<std::string, std::vector<PgFrame>>> pgTutorials; static bool pgLoaded = false;
static void pgLoadTutorials() { // PlaybackData.Load
	if (pgLoaded) return; pgLoaded = true;
	size_t n; uint8_t *d = plat_load("tutorials.bin", &n);
	if (!d) { plat_log("tutorials.bin missing\n"); return; }
	Reader r(d, n); int cnt = r.get<int32_t>();
	for (int t = 0; t < cnt; t++) {
		pgTutorials.emplace_back(); auto &tu = pgTutorials.back(); tu.first = r.str(); int nf = r.get<int32_t>(); tu.second.resize((size_t)nf);
		for (PgFrame &f : tu.second) {
			f.x = r.get<float>(); f.y = r.get<float>(); f.ts = r.get<float>(); f.anim = r.str(); f.facing = r.get<int32_t>();
			uint32_t cr = r.get<uint8_t>(), cg = r.get<uint8_t>(), cb = r.get<uint8_t>(); f.hair = (cr << 24) | (cg << 16) | (cb << 8) | 0xFFu;
			f.sx = r.get<float>(); f.sy = r.get<float>(); f.ddx = r.get<float>(); f.ddy = r.get<float>();
		}
	}
	free(d);
}
const std::vector<PgFrame> *pgTutorial(const std::string &name) { pgLoadTutorials(); for (auto &t : pgTutorials) if (t.first == name) return &t.second; return nullptr; }

std::deque<PgData> pgd;
void pgClear() { pgd.clear(); }

bool pgHairMeta(const Sprite &sp, HairMeta *out) { // PlayerSprite FrameMetadata of the shown frame ("characters/player_playback/<anim><NN>" carries the player's metadata)
	if (!sp.data || sp.shown < 0) return false;
	std::string n = subs[(size_t)sp.shown].name; const std::string pre = "characters/player_playback/";
	if (n.compare(0, pre.size(), pre) != 0) return false;
	n = n.substr(pre.size());
	size_t e = n.size(); while (e > 0 && isdigit((unsigned char)n[e - 1])) e--;
	if (e == n.size()) return false;
	int idx = atoi(n.c_str() + e); PathFrames *pf = findPath(n.substr(0, e).c_str());
	if (!pf || idx >= (int)pf->hair.size()) return false;
	*out = pf->hair[(size_t)idx]; return true;
}
void pgHairAfterUpdate(PgData &d) { // PlayerHair.AfterUpdate (StepPerSegment (0, 2), StepInFacingPerSegment 0.5, StepApproach 64, no sine)
	HairMeta hm; float ox = 0, oy = 0;
	if (pgHairMeta(d.spr, &hm)) { ox = (float)hm.x; oy = (float)hm.y; }
	float fc = (float)d.hfacing;
	d.hx[0] = d.px + 0.f + ox * fc; d.hy[0] = d.py + -9.f * d.spr.scy + oy; // Sprite.RenderPosition + (0, -9 * Scale.Y) + HairOffset * (Facing, 1)
	float tx = d.hx[0] + (0.f - fc) * 0.5f * 2.f, ty = d.hy[0] + 2.f, px = d.hx[0], py = d.hy[0];
	for (int i = 1; i < 4; i++) {
		float m = (1.f - (float)i / 4.f * 0.5f) * 64.f * DT;
		float dx = tx - d.hx[i], dy = ty - d.hy[i], len = sqrtf(dx * dx + dy * dy);
		if (len <= m || len == 0) { d.hx[i] = tx; d.hy[i] = ty; } else { d.hx[i] += dx / len * m; d.hy[i] += dy / len * m; } // Calc.Approach
		dx = d.hx[i] - px; dy = d.hy[i] - py; len = sqrtf(dx * dx + dy * dy);
		if (len > 3.f) { d.hx[i] = px + dx / len * 3.f; d.hy[i] = py + dy / len * 3.f; }
		tx = d.hx[i] + (0.f - fc) * 0.5f; ty = d.hy[i] + 2.f; px = d.hx[i]; py = d.hy[i];
	}
}
static bool pgOnSolid(const PgData &d) { return solidAny((int)floorf(d.px) - 4, (int)floorf(d.py) - 4 + 1, (int)floorf(d.px) + 4, (int)floorf(d.py) + 1); } // CollideCheck<Solid>(Position + (0, 1)), Hitbox(8, 4, -4, -4)
void pgSetFrame(PgData &d, int index, bool inScene) { // PlayerPlayback.SetFrame
	const PgFrame &f = (*d.tl)[(size_t)index];
	std::string prevAnim = d.spr.currentId;
	bool onGround = inScene && pgOnSolid(d);
	d.px = d.sx0 + f.x; d.py = d.sy0 + f.y;
	if (f.anim != d.spr.currentId && !f.anim.empty() && d.spr.has(f.anim)) d.spr.play(f.anim, true);
	d.spr.scx = f.sx; d.spr.scy = f.sy;
	if (d.spr.scx != 0.f) d.hfacing = d.spr.scx > 0.f ? 1 : -1;
	d.hairCol = f.hair;
	d.ddx = f.ddx; d.ddy = f.ddy;
	if (!inScene) return;
	if (!onGround && pgOnSolid(d)) Audio::Play("event:/new_content/char/tutorial_ghost/land", d.px, d.py);
	if (prevAnim == d.spr.currentId) return;
	const std::string &a = d.spr.currentId; int fr = d.spr.frame;
	if (a == "jumpFast" || a == "jumpSlow") Audio::Play("event:/new_content/char/tutorial_ghost/jump", d.px, d.py);
	else if (a == "dreamDashIn") Audio::Play("event:/new_content/char/tutorial_ghost/dreamblock_sequence", d.px, d.py);
	else if (a == "dash") {
		if (d.ddy != 0.f) Audio::Play("event:/new_content/char/tutorial_ghost/jump_super", d.px, d.py);
		else if (f.sx > 0.f) Audio::Play("event:/new_content/char/tutorial_ghost/dash_red_right", d.px, d.py);
		else Audio::Play("event:/new_content/char/tutorial_ghost/dash_red_left", d.px, d.py);
	} else if (a == "climbUp" || a == "climbDown" || a == "wallslide") Audio::Play("event:/new_content/char/tutorial_ghost/grab", d.px, d.py);
	else if (((a == "runSlow_carry" || a == "runFast" || a == "runSlow" || a == "walk" || a == "runWind" || a == "carryTheoWalk") && (fr == 0 || fr == 6)) ||
	         (a == "runStumble" && fr == 6) || (a == "flip" && fr == 4) || (a == "push" && (fr == 8 || fr == 15)))
		Audio::Play("event:/new_content/char/tutorial_ghost/footstep", d.px, d.py);
}
static void pgRestart(PgData &d) { // PlayerPlayback.Restart
	Audio::Play("event:/new_content/char/tutorial_ghost/appear", d.px, d.py);
	d.visible = true; d.time = d.trimStart; d.index = 0; d.loopDelay = 0.25f;
	while (d.index < (int)d.tl->size() - 1 && d.time > (*d.tl)[(size_t)d.index].ts) d.index++;
	pgSetFrame(d, d.index, true);
}
void pgLoad(Ent &e) { // PlayerPlayback(EntityData, offset) -> PlayerPlayback(start, Playback, timeline)
	e.w = e.h = 0; e.collidable = false; e.aux = (int)pgd.size(); pgd.emplace_back(); PgData &d = pgd.back();
	std::string name; size_t k = 0; for (; k < e.d.tiles.size() && e.d.tiles[k]; k++) name.push_back((char)e.d.tiles[k]);
	d.tl = pgTutorial(name);
	if (!d.tl || d.tl->empty()) { e.removed = true; return; } // PlaybackData.Tutorials[name] would throw
	std::vector<int> xs; for (k++; k + 1 < e.d.tiles.size(); k += 2) xs.push_back((int)((uint32_t)e.d.tiles[k] | ((uint32_t)e.d.tiles[k + 1] << 16)));
	if (xs.size() > 1) { d.rangeMinX = d.rangeMaxX = (float)xs[0]; for (int v : xs) { d.rangeMinX = fminf(d.rangeMinX, (float)v); d.rangeMaxX = fmaxf(d.rangeMaxX, (float)v); } }
	d.startDelay = 1.f;
	d.sx0 = d.px = d.lastX = (float)e.d.x; d.sy0 = d.py = d.lastY = (float)e.d.y;
	d.duration = d.tl->back().ts; d.trimStart = 0; d.trimEnd = d.duration;
	d.spr.create("player_playback"); d.showTrail = true;
	pgSetFrame(d, 0, false);
	for (int i = 0; i < 10; i++) pgHairAfterUpdate(d);
	d.visible = false; d.index = (int)d.tl->size();
}
void pgUpdate(int i) { // PlayerPlayback.Update
	Ent &e = ents[(size_t)i]; if (e.removed || e.aux < 0) return; PgData &d = pgd[(size_t)e.aux]; if (!d.tl) return;
	if (d.startDelay > 0.f) d.startDelay -= DT;
	d.lastX = d.px; d.lastY = d.py;
	d.spr.update(DT); // base.Update(): the Sprite component
	if (d.index >= (int)d.tl->size() - 1 || d.time >= d.trimEnd) {
		if (d.visible) Audio::Play("event:/new_content/char/tutorial_ghost/disappear", d.px, d.py);
		d.visible = false; d.px = d.sx0; d.py = d.sy0;
		d.loopDelay -= DT;
		if (d.loopDelay <= 0.f && (player.dead || ((float)player.x > d.rangeMinX && (float)player.x < d.rangeMaxX))) pgRestart(d);
	} else if (d.startDelay <= 0.f) {
		pgSetFrame(d, d.index, true);
		d.time += DT;
		while (d.index < (int)d.tl->size() - 1 && d.time >= (*d.tl)[(size_t)d.index + 1].ts) d.index++;
	}
	if (d.visible && d.showTrail && sceneOnInterval(0.1f)) { TrailHair th; th.n = 4; th.facing = d.hfacing; th.sx = fabsf(d.spr.scx); { HairMeta hm; th.frame = pgHairMeta(d.spr, &hm) ? hm.frame : 0; } for (int k = 0; k < 4; k++) { th.hx[k] = d.hx[k]; th.hy[k] = d.hy[k]; } trailAdd(d.spr, d.px, d.py, d.spr.scx, d.spr.scy, d.hairCol, 9008 + 1, 1.f, false, &th); } // TrailManager.Add(Position, Sprite, Hair, Sprite.Scale, Hair.Color, Depth + 1)
	pgHairAfterUpdate(d); // Level.Update: PlayerHair.AfterUpdate for every active PlayerHair
}
void pgDraw(const Ent &e, float cx, float cy, bool front) { // Depth 9008: the back pass. Components: Hair (PlayerHair.Render), then the Sprite
	if (front || e.aux < 0 || e.removed) return;
	const PgData &d = pgd[(size_t)e.aux]; if (!d.tl || !d.visible) return;
	HairMeta hm; bool hairVis = false; int hairFrame = 0;
	if (pgHairMeta(d.spr, &hm)) { hairVis = hm.vis != 0; hairFrame = hm.frame; }
	if (hairVis && hairSub >= 0) {
		const int off[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
		for (int pass = 0; pass < 2; pass++) { // outlines in node order, then the coloured nodes back to front (PlayerHair.Render)
			for (int k = 0; k < 4; k++) {
				int n = pass == 0 ? k : 3 - k;
				int s = (n == 0 && hairFrame < (int)bangs.size()) ? bangs[(size_t)hairFrame] : hairSub;
				float num = 0.25f + (1.f - (float)n / 4.f) * 0.75f;
				float hsx = (n == 0 ? (float)d.hfacing : num) * fabsf(d.spr.scx), hsy = num;
				float hx = n == 0 ? floorf(d.hx[0]) : d.hx[n], hy = n == 0 ? floorf(d.hy[0]) : d.hy[n];
				if (pass == 0) { for (auto &o : off) drawSub(s, floorf(hx - cx) + (float)o[0], floorf(hy - cy) + (float)o[1], 5, 5, hsx, hsy, 0x000000FF); }
				else drawSub(s, floorf(hx - cx), floorf(hy - cy), 5, 5, hsx, hsy, d.hairCol);
			}
		}
	}
	const_cast<Sprite &>(d.spr).render(d.px, d.py, cx, cy, d.hairCol, 1.f); // Sprite.Color = Hair.Color (Playback mode)
}
