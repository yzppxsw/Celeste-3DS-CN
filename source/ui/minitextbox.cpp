// ------------------------------------------------------------------ MiniTextbox + MiniTextboxTrigger (Celeste/MiniTextbox.cs, MiniTextboxTrigger.cs)
// A one-line HUD caption (5A's Theo rescue commentary, 5H's B-side lines): a 1688x144 box at the top of the screen with a 112 px portrait and the dialog text at 0.75, opened by a MiniTextboxTrigger
// (mode OnPlayerEnter / OnLevelStart / OnTheoEnter; only_once -> Session.DoNotLoad, death_count -> DeathsInCurrentLevel). d.flags = mode | only_once << 2 | (death_count + 1) << 3, d.tiles = dialog_id chars
// (several ids separated by ',': Calc.Random.Choose). Routine: ease in (0.3 s extra when another mini textbox is open, which closes), portrait begin_/talk_ animation, typewriter by char delay, idle_,
// 3 s, close. Closing also on a transition (OnOutBegin) and on the player's death. Raw delta time like the decompile.
// Talker voice: miniTalker (MiniTextbox.talkerSfx; the variant is picked when it starts, see textbox.cpp). Not ported: the dialogue snapshot (music ducking), FancyText page breaks beyond the first page (every shipped line is one page), the per-char fade-in (typed chars appear whole).
#include "game_internal.h"
MiniTb mini;
SoundSource miniTalker;
static bool miniSnap = false;
void miniAudioTick() { if (!mini.active) { if (miniTalker.Playing) miniTalker.Stop(); if (miniSnap) { miniSnap = false; Audio::DialogSnapshotEnd(); } } } // Removed: EndSnapshot // the entity (and its talkerSfx component) is gone
static void miniPlay(const std::string &name) { PAnim *a = findPAnim(mini.ps, name); if (!a) return; mini.pa = a; mini.animName = name; mini.pf = 0; mini.pt = 0.f; }
static bool miniAnimPlaying(const std::string &name) { return mini.animName == name && mini.pa && !mini.pa->frames.empty() && !(mini.pa->go.empty() && !mini.pa->loop && mini.pf + 1 >= (int)mini.pa->frames.size() && mini.pt <= 0.f); }
static void miniAnimUpdate() { // Sprite.Update with RawDeltaTime (the same goto / loop rules as the textbox portraits)
	if (!mini.pa || mini.pa->frames.empty()) return;
	mini.pt += RAW_DT;
	while (mini.pt >= mini.pa->delay) {
		mini.pt -= mini.pa->delay;
		if (mini.pf + 1 < (int)mini.pa->frames.size()) { mini.pf++; continue; }
		if (mini.pa->loop) { mini.pf = 0; continue; }
		if (mini.pa->go.empty()) { mini.pt = 0.f; mini.animName.clear(); break; } // an animation without goto stops on its last frame: "not animating"
		std::vector<std::pair<std::string, int>> opts; int total = 0; size_t q = 0; const std::string &g = mini.pa->go;
		while (q <= g.size()) { size_t w = g.find(',', q); if (w == std::string::npos) w = g.size(); std::string o = g.substr(q, w - q); size_t c = o.find(':'); int wt = 1; if (c != std::string::npos) { wt = atoi(o.c_str() + c + 1); o = o.substr(0, c); } opts.push_back({o, wt}); total += wt; q = w + 1; }
		int r = (int)(prFloat() * (float)(total ? total : 1)), pick = 0; for (size_t i = 0; i < opts.size(); i++) { if (r < opts[i].second) { pick = (int)i; break; } r -= opts[i].second; }
		PAnim *n = findPAnim(mini.ps, opts[(size_t)pick].first); if (!n) break;
		mini.pa = n; mini.animName = n->id; mini.pf = 0;
	}
}
static Coro miniClose() { // Close(): ease out, RemoveSelf
	if (mini.closing) co_return;
	mini.closing = true;
	for (;;) { mini.ease -= RAW_DT * 4.f; if (!(mini.ease > 0.f)) break; co_await waitFrame(); }
	mini.ease = 0.f; mini.active = false;
}
static Coro miniRoutine(bool otherOpen) {
	if (otherOpen) co_await waitSeconds(0.3f);
	for (;;) { mini.ease += RAW_DT * 4.f; if (!(mini.ease < 1.f)) break; co_await waitFrame(); }
	mini.ease = 1.f;
	std::string anim = mini.page.anim;
	if (mini.ps) {
		if (findPAnim(mini.ps, "begin_" + anim)) { miniPlay("begin_" + anim); while (miniAnimPlaying("begin_" + anim)) co_await waitFrame(); }
		miniPlay("talk_" + anim);
		std::string ev; int expr; // talkerSfx = new SoundSource().Play(portraitData.SfxEvent); dialogue_portrait = SfxExpression, dialogue_end = 0
		if (portraitSfxFor(mini.page, ev, expr)) miniTalker.Play(ev.c_str(), "dialogue_portrait", (float)expr);
	}
	float num = 0.f;
	while (mini.index < (int)mini.page.chars.size()) {
		const TChar &c = mini.page.chars[(size_t)mini.index];
		if (c.kind == TChar::CHAR) num += c.delay;
		mini.index++;
		if (num > 0.016f) { co_await waitSeconds(num); num = 0.f; }
	}
	if (mini.ps) miniPlay("idle_" + anim);
	miniTalker.Stop(); // dialogue_portrait 0, dialogue_end 1
	Audio::DialogSnapshotEnd(); miniSnap = false; // Audio.EndSnapshot(Level.DialogSnapshot) after the text
	co_await waitSeconds(3.f);
	co_await sub(miniClose());
}
static bool miniDisplayed() { return mini.active && !mini.closing && mini.ease > 0.25f; } // MiniTextbox.Displayed
static void miniOpen(const std::string &dialogId) { // new MiniTextbox(dialogId)
	if (!portraitsLoaded) loadPortraits();
	std::string &file = miniDlgFile; bool &tried = miniDlgTried;
	if (!tried) { tried = true; size_t n; if (uint8_t *d = plat_load(dialogPath(), &n)) { file = "\n"; file.append((const char *)d, n); free(d); } }
	std::string id = dialogId; while (!id.empty() && id.back() == ' ') id.pop_back(); while (!id.empty() && id[0] == ' ') id.erase(0, 1);
	for (char &c : id) c = (char)toupper((unsigned char)c);
	size_t p = file.find("\n=" + id + "\n"); if (p == std::string::npos) { game_log("minitextbox %s: no dialog", id.c_str()); return; }
	p += id.size() + 3;
	float oldW = lfMaxW; int oldL = lfLines; lfMaxW = 1688.f - 112.f - 32.f; lfLines = 2; // FancyText.Parse(text, 1688 - portraitSize - 32, 2)
	std::vector<LPage> pages;
	while (p < file.size() && file[p] != '=') {
		size_t e = file.find('\n', p); if (e == std::string::npos) e = file.size();
		std::string line = file.substr(p, e - p); p = e + 1;
		size_t b1 = line.find('|'); if (b1 == std::string::npos) continue; size_t b2 = line.find('|', b1 + 1); if (b2 == std::string::npos) continue; size_t b3 = line.find('|', b2 + 1); if (b3 == std::string::npos) continue;
		layoutLine(pages, line.substr(0, b1), b2 > b1 + 1 ? line[b1 + 1] : 't', line.substr(b2 + 1, b3 - b2 - 1), line.substr(b3 + 1));
	}
	lfMaxW = oldW; lfLines = oldL;
	if (pages.empty()) return;
	bool other = mini.active && !mini.closing;
	MiniTb n; n.active = true; n.page = pages[0]; for (TChar &c : n.page.chars) c.fade = 1.f;
	n.ps = n.page.sprite.empty() ? nullptr : findPSprite("portrait_" + n.page.sprite);
	if (n.ps) { n.portraitScale = 112.f / (float)n.ps->size; n.boxName = n.ps->box; }
	miniTalker.Stop(); mini = std::move(n);
	miniSnap = true; Audio::DialogSnapshotBegin(); // the MiniTextbox constructor: ResumeSnapshot(Level.DialogSnapshot)
	if (mini.ps) miniPlay("idle_" + mini.page.anim);
	mini.routine.start(miniRoutine(other));
}
void miniTrigger(int i) { // MiniTextboxTrigger.Trigger
	Ent &e = ents[i]; int mode = e.d.flags & 3, deathCount = ((e.d.flags >> 3) & 15) - 1;
	if (e.flag || !(deathCount < 0 || deathsInLevel == deathCount)) return;
	e.flag = true;
	std::string all = entString(e.d); std::vector<std::string> opts; size_t p = 0;
	while (p <= all.size()) { size_t q = all.find(',', p); if (q == std::string::npos) q = all.size(); opts.push_back(all.substr(p, q - p)); p = q + 1; }
	miniOpen(opts[(size_t)(prFloat() * (float)opts.size()) % opts.size()]);
	if ((e.d.flags >> 2) & 1) goneEnts.push_back({e.roomIdx, e.entIdx}); // Session.DoNotLoad.Add(id)
	(void)mode;
}
void miniRoomLoaded() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_MINITEXTBOXTRIG && !ents[i].removed && (ents[i].d.flags & 3) == 1) miniTrigger((int)i); } // OnLevelStart: Awake
void miniTextboxUpdate() {
	if (!mini.active) return;
	if (player.dead && !mini.closing) mini.routine.replace(miniClose()); // RetryPlayerCorpse != null: Close()
	if (trans.active && trans.at <= 0.f && !mini.closing) mini.routine.replace(miniClose()); // TransitionListener.OnOutBegin
	mini.routine.update();
	miniAnimUpdate();
}
void miniTextboxRender() {
	if (!mini.active || mini.ease <= 0.f || pauseMenu.on || player.dead) return;
	const float S = 1.0f / 6.0f; float ease = mini.ease;
	float vx = 960.f, vy = 72.f + (1920.f - 1688.f) / 4.f;
	int box = findSub(("tb/" + mini.boxName + "_mini").c_str()); if (box < 0) box = findSub("tb/default_mini");
	if (box >= 0) drawSub(box, vx * S, vy * S, subs[box].w / 2.0f, subs[box].h / 2.0f, 1.f, ease);
	float v2x = vx - 828.f, v2y = vy - 56.f;
	if (mini.ps && mini.pa && !mini.pa->frames.empty()) {
		int fr = mini.pa->frames[(size_t)mini.pf % mini.pa->frames.size()];
		float k = 112.f / 240.f; // the frames are packed for the 240 px textbox portrait
		drawSub(fr, (v2x + 56.f) * S, (v2y + 56.f) * S, subs[fr].w / 2.0f, subs[fr].h / 2.0f, k, k * ease);
	}
	const LPage &pg = mini.page; float sxs = 0.75f, sys = ease * 0.75f;
	float totalH = 0.f; for (float ls : pg.lineScale) totalH += ls;
	float ox = v2x + 112.f + 32.f, oy = vy - 0.5f * totalH * (float)fontLine * sys; // justify (0, 0.5)
	std::vector<float> lineY((size_t)pg.lines, 0.f);
	for (int i = 1; i < pg.lines; i++) lineY[(size_t)i] = lineY[(size_t)i - 1] + (float)fontLine * pg.lineScale[(size_t)i - 1] * sys;
	for (int i = 0; i < mini.index && i < (int)pg.chars.size(); i++) {
		const TChar &c = pg.chars[(size_t)i]; if (c.kind != TChar::CHAR) continue;
		const Glyph *g = glyphFor(c.c); if (!g || !g->w || !g->h) continue;
		float vxs = sxs * c.scale, vys = sys * c.scale;
		float gx = ox + c.x * sxs + (float)g->xo * vxs, gy = oy + lineY[(size_t)(c.line < pg.lines ? c.line : pg.lines - 1)] + (float)g->yo * vys;
		drawCalls++; drawGlyph(g, gx * S, gy * S, vxs * S, vys * S, 0.f, c.color);
	}
}
