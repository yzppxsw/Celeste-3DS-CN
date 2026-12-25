// Textbox, ported from Celeste.Textbox and FancyText (decompiled 1.4.0.0). Layout is in the game's 1920x1080 GUI space and drawn at 1/6 scale.
// FancyText: tokens split at whitespace and braces, word wrap at maxLineWidth, 4 lines per page (the 4th line draws at 0.75), commands
//   {n} {break} {#colour} {>> x} {/>>} {0.5} {~} {*} {!} {%} {big} {s n} {trigger n} {silent_trigger n}, per-character delay and fade-in.
// Textbox: ease open/close (0.4s, cube in-out) when the portrait, side, anchor or a trigger asks for it, portrait + textbox art + animations
//   (begin/idle/talk with goto chains), pop wiggle, glitchy portraits, the continue button, typewriter skip.
// Triggers close the box and then run the cutscene event; an event no cutscene module registered only logs.
#include "game_internal.h"
#include <string_view>
std::map<int, std::pair<float, float>> pOff; // frame sub -> centre shift in source px from the sprite's Center origin (trimmed frames)
std::vector<PSprite> psprites; static std::vector<int> noiseFrames; bool portraitsLoaded = false;
void loadPortraits() {
	portraitsLoaded = true;
	size_t n; uint8_t *d = plat_load("portraits.txt", &n);
	if (!d) return;
	std::string s((const char *)d, n); free(d);
	size_t p = 0; PAnim *cur = nullptr;
	while (p < s.size()) {
		size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
		std::string l = s.substr(p, e - p); p = e + 1;
		std::vector<std::string> t; { size_t q = 0; while (q < l.size()) { size_t w = l.find(' ', q); if (w == std::string::npos) w = l.size(); t.push_back(l.substr(q, w - q)); q = w + 1; } }
		if (t.empty()) continue;
		if (t[0] == "P" && t.size() >= 5) { psprites.push_back(PSprite()); PSprite &ps = psprites.back(); ps.id = t[1]; ps.size = atoi(t[2].c_str()); ps.box = t[3]; ps.glitchy = t[4] == "1"; cur = nullptr; }
		else if (t[0] == "A" && t.size() >= 6 && !psprites.empty()) {
			psprites.back().anims.push_back(PAnim()); cur = &psprites.back().anims.back();
			cur->id = t[2]; cur->delay = (float)atof(t[3].c_str()); cur->loop = t[4] == "1"; cur->go = t[5] == "-" ? "" : t[5];
		} else if (t[0] == "N") { for (size_t i = 1; i < t.size(); i++) { int si = findSub(t[i].c_str()); if (si >= 0) noiseFrames.push_back(si); } }
		else if (t[0] == "O" && t.size() >= 4) { int si = findSub(t[1].c_str()); if (si >= 0) pOff[si] = {(float)atof(t[2].c_str()), (float)atof(t[3].c_str())}; }
		else if (cur) { for (auto &nm : t) { int si = findSub(nm.c_str()); if (si >= 0) cur->frames.push_back(si); } cur = nullptr; }
	}
}
PSprite *findPSprite(const std::string &id) { for (auto &p : psprites) if (p.id == id) return &p; return nullptr; }
static bool pEqNoCase(const std::string &a, const std::string &b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false; return true; }
static bool tbPortraitPages = false; // a textbox opened since the last release: its portrait pages (group 3) may be resident
PAnim *findPAnim(PSprite *p, const std::string &id) { if (p) for (auto &a : p->anims) if (pEqNoCase(a.id, id)) return &a; return nullptr; } // the dialogue's anim names are lower-cased, Portraits.xml ids are mixed-case (idle_worriedAlt)

// One FancyText node on a page: a character, a Wait, or a Trigger.
// PORTRAIT / ANCHOR are the FancyText.Portrait / FancyText.Anchor nodes that sit inside a page (a mid-line [PORTRAIT ..] tag, an {anchor ..} after text):
// Textbox.RunRoutine runs them in order (trigIndex = index into LPage::pnodes for a PORTRAIT, c = 't'/'m'/'b' for an ANCHOR).
// A FancyText.Portrait (sprite "" = no portrait: none, or a sprite the Portraits bank does not have) and the Textbox's displayed state (+ anchor).
static const int TB_W = 1688, TB_H = 272;
static const float TB_LINE = 63.0f;      // Dialog.Language.FontSize.LineHeight - 1
static const int TB_LINES = 3;           // linesPerPage = (int)(240 / lineHeight)
static const float TB_PAD = (TB_H - TB_LINE * TB_LINES) / 2;
static const float TB_MAXW_NOPORT = TB_W - TB_PAD * 2, TB_MAXW = TB_MAXW_NOPORT - 240 - 32;

static float glyphAdvance(uint32_t c) { const Glyph *g = glyphFor(c); return g ? (float)g->xadv : 0; }
static uint32_t hexColor(const std::string &h) {
	auto hx = [](const std::string &s) { return (uint32_t)strtoul(s.c_str(), nullptr, 16); };
	if (h == "red") return 0xFF0000FF; if (h == "green") return 0x008000FF; if (h == "blue") return 0x0000FFFF;
	if (h.size() >= 6) return (hx(h.substr(0, 6)) << 8) | 0xFF;
	return 0xFFFFFFFF;
}

// Overrides for FancyText.Parse callers other than Textbox.Say (CS02_Journal / CS03_Memo pages): line width, lines per page (-1 = no paging), default colour; 0 / -1 = the textbox's own
float lfMaxW = -1; int lfLines = -1; uint32_t lfColor = 0;
// FancyText.Parse for one source line (= one page break unit); pages are appended to `out`.
void layoutLine(std::vector<LPage> &out, const std::string &spec, char anchor, const std::string &trig, const std::string &text) {
	LPage base; base.anchor = anchor;
	{
		size_t q = 0; std::vector<std::string> t;
		while (q < spec.size()) { size_t w = spec.find(' ', q); if (w == std::string::npos) w = spec.size(); t.push_back(spec.substr(q, w - q)); q = w + 1; }
		for (auto &k : t) {
			if (k == "left") base.side = -1; else if (k == "right") base.side = 1; else if (k == "flip") base.flip = true;
			else if (k == "upsidedown") base.upside = true; else if (k == "pop") base.pop = true;
			else if (base.sprite.empty()) base.sprite = k; else base.anim = k;
		}
	}
	// FancyText.Parse keeps the last Portrait of each side ({left} / {right}); the page's own portrait is the one in effect when it started
	PState lastP[2]; { PState b0; b0.sprite = base.sprite; b0.anim = base.anim; b0.side = base.side; b0.flip = base.flip; b0.upside = base.upside; b0.pop = base.pop; if (!b0.sprite.empty()) lastP[base.side > 0 ? 1 : 0] = b0; }
	bool hasPortrait = !base.sprite.empty() && findPSprite("portrait_" + base.sprite);
	if (!hasPortrait) { base.sprite.clear(); base.anim.clear(); base.side = 0; }
	float maxW = lfMaxW > 0 ? lfMaxW : (hasPortrait ? TB_MAXW : TB_MAXW_NOPORT);

	LPage pg = base; int line = 0, charIndex = 0; float pos = 0;
	const uint32_t defColor = lfColor ? lfColor : 0xD3D3D3FF; uint32_t color = defColor; std::vector<uint32_t> colorStack; float scale = 1, delay = 0.01f;
	bool shake = false, wave = false, impact = false, messy = false;
	auto lineScaleOf = [&](int ln) { float m = 0; for (auto &c : pg.chars) if (c.kind == TChar::CHAR && c.line == ln) m = fmaxf(m, c.scale); return m == 0 ? 1.0f : m; };
	auto calcLineWidth = [&]() { pg.width = fmaxf(pg.width, pos); };
	auto finishPage = [&]() { calcLineWidth(); pg.lines = line + 1; pg.lineScale.clear(); for (int i = 0; i <= line; i++) pg.lineScale.push_back(lineScaleOf(i)); out.push_back(pg); pg = base; line = 0; pos = 0; };
	auto addNewLine = [&]() { calcLineWidth(); line++; pos = 0; if (line > (lfLines >= 0 ? lfLines : TB_LINES)) finishPage(); };
	auto addTrigger = [&](int idx, bool silent) { TChar t; t.kind = TChar::TRIGGER; t.trigIndex = idx; t.silent = silent; t.line = line; pg.chars.push_back(t); };
	auto addWord = [&](const std::vector<uint32_t> &w) {
		float ww = 0; for (uint32_t c : w) ww += glyphAdvance(c); ww *= scale;
		if (pos > 0 && pos + ww > maxW) addNewLine();
		for (size_t i = 0; i < w.size(); i++) {
			if ((pos == 0 && w[i] == ' ') || w[i] == '\\') continue;
			const Glyph *g = glyphFor(w[i]); if (!g) continue;
			float extra = 0;
			if (i == w.size() - 1 && (i == 0 || w[i - 1] != '\\')) { if (w[i] == ',' || w[i] == U'，' || w[i] == U'、') extra = 0.15f; else if (w[i] == '.' || w[i] == '!' || w[i] == '?' || w[i] == U'。' || w[i] == U'！' || w[i] == U'？') extra = 0.3f; }
			TChar ch; ch.c = w[i]; ch.index = charIndex++; ch.x = pos; ch.line = line; ch.delay = impact ? 0.0035f : delay + extra; ch.color = color; ch.scale = scale;
			ch.shake = shake; ch.wave = wave; ch.impact = impact; ch.fade = 0;
			if (messy) { ch.rot = ((rand() & 1) ? 1 : -1) * ((rand() & 1) ? 0.17453292f : 0.34906584f); static const float yo[4] = {-3, -6, 3, 6}; ch.yoff = yo[rand() & 3]; }
			ch.punct = w[i] == U'。' || w[i] == U'！' || w[i] == U'？' || w[i] == U'，' || w[i] == U'、' || w[i] == ',' || w[i] == '.' || w[i] == '!' || w[i] == '?';
			pg.chars.push_back(ch); pos += g->xadv * scale;
		}
	};
	if (!trig.empty()) { bool sl = trig[0] == 's'; addTrigger(atoi(trig.c_str() + (sl ? 1 : 0)), sl); }
	// tokens: whitespace chars, braces, and runs of other characters (Regex.Split "(\s|\{|\})")
	const char *s = text.c_str();
	while (*s) {
		if (*s == '{') {
			s++; std::string body; while (*s && *s != '}') body += *s++; if (*s == '}') s++;
			std::vector<std::string> t; { size_t q = 0; while (q < body.size()) { while (q < body.size() && body[q] == ' ') q++; size_t w = body.find(' ', q); if (w == std::string::npos) w = body.size(); if (w > q) t.push_back(body.substr(q, w - q)); q = w + 1; } }
			if (t.empty()) continue;
			const std::string &cmd = t[0];
			char *endp = nullptr; double wv = strtod(cmd.c_str(), &endp);
			if (endp && *endp == 0 && endp != cmd.c_str()) { TChar w; w.kind = TChar::WAIT; w.delay = (float)wv; w.line = line; pg.chars.push_back(w); }
			else if (cmd[0] == '#') {
				std::string c2 = cmd.size() > 1 ? cmd.substr(1) : (t.size() > 1 ? t[1] : "");
				if (c2.empty()) { if (!colorStack.empty()) { color = colorStack.back(); colorStack.pop_back(); } else color = defColor; }
				else { colorStack.push_back(color); color = hexColor(c2); }
			}
			else if (cmd == "portrait" || cmd == "left" || cmd == "right") { // FancyText.Parse: a Portrait node (the words are compared case-insensitively, as the converter lower-cases the page spec)
				PState n;
				if (cmd == "portrait" && t.size() > 1 && t[1] == "none") { /* new Portrait(): no sprite */ }
				else if (cmd == "left") n = lastP[0];
				else if (cmd == "right") n = lastP[1];
				else {
					bool haveSprite = false;
					for (size_t i = 1; i < t.size(); i++) {
						std::string w = t[i]; for (char &ch : w) ch = (char)tolower((unsigned char)ch);
						if (w == "upsidedown") n.upside = true; else if (w == "flip") n.flip = true; else if (w == "left") n.side = -1; else if (w == "right") n.side = 1; else if (w == "pop") n.pop = true;
						else if (!haveSprite) { n.sprite = w; haveSprite = true; } else n.anim = w;
					}
				}
				if (!n.sprite.empty()) lastP[n.side > 0 ? 1 : 0] = n;        // array3[(Side > 0) ? 1 : 0] = item (also for a sprite the bank lacks)
				if (!n.sprite.empty() && !findPSprite("portrait_" + n.sprite)) { n.sprite.clear(); n.anim.clear(); n.side = 0; n.flip = n.upside = n.pop = false; } // GFX.PortraitsSpriteBank.Has(SpriteId) is false: no portrait
				TChar pn; pn.kind = TChar::PORTRAIT; pn.line = line; pn.trigIndex = (int)pg.pnodes.size(); pg.pnodes.push_back(n); pg.chars.push_back(pn);
				base.sprite = n.sprite; base.anim = n.anim; base.side = n.side; base.flip = n.flip; base.upside = n.upside; base.pop = n.pop; // the template of the next page (overflow / {break}): the portrait now in effect
			}
			else if (cmd == "anchor") { // Enum.TryParse<Anchors>(list[0], ignoreCase): Top / Middle / Bottom; anything else adds no node
				std::string a = t.size() > 1 ? t[1] : ""; for (char &ch : a) ch = (char)tolower((unsigned char)ch);
				if (a == "top" || a == "middle" || a == "bottom") { TChar an; an.kind = TChar::ANCHOR; an.c = (uint32_t)(a == "top" ? 't' : a == "middle" ? 'm' : 'b'); an.line = line; pg.chars.push_back(an); base.anchor = (char)an.c; }
			}
			else if (cmd == "break") { finishPage(); }
			else if (cmd == "n") addNewLine();
			else if (cmd == ">>") delay = t.size() > 1 ? 0.01f / (float)atof(t[1].c_str()) : 0.01f;
			else if (cmd == "/>>") delay = 0.01f;
			else if (cmd == "trigger" || cmd == "silent_trigger") { if (t.size() > 1) addTrigger(atoi(t[1].c_str()), cmd[0] == 's'); }
			else if (cmd == "*") shake = true; else if (cmd == "/*") shake = false;
			else if (cmd == "~") wave = true; else if (cmd == "/~") wave = false;
			else if (cmd == "!") impact = true; else if (cmd == "/!") impact = false;
			else if (cmd == "%") messy = true; else if (cmd == "/%") messy = false;
			else if (cmd == "big") scale = 1.5f; else if (cmd == "/big") scale = 1;
			else if (cmd == "s") pos += 5 * (t.size() > 1 ? atoi(t[1].c_str()) : 1);
			else if (cmd == "savedata" && t.size() > 1) { // FancyText: {savedata name} = SaveData.Instance.Name ("Madeline" without a save)
				bool isName = strcasecmp(t[1].c_str(), "name") == 0; std::string nm = isName ? std::string(prof.name[0] ? prof.name : "Madeline") : "[SD:" + t[1] + "]";
				std::vector<uint32_t> w; const char *q = nm.c_str(); while (*q) w.push_back(utf8Next(q)); if (!w.empty()) addWord(w);
			}
			continue;
		}
		std::vector<uint32_t> w;
		if (*s == ' ' || *s == '\t') { w.push_back(' '); s++; }
		else while (*s && *s != '{' && *s != '}' && *s != ' ' && *s != '\t') {
			const char *next = s;
			uint32_t c = utf8Next(next);
			// Chinese has no spaces between words. Keep closing punctuation with the preceding
			// character and opening quotes with the next, without splitting Latin words.
			if (!w.empty() && (c >= 0x3000 || w.back() >= 0x3000 || c == U'“') &&
			    std::u32string_view(U"、，。？！：；）】》」』…’”").find(c) == std::u32string_view::npos &&
			    std::u32string_view(U"（【《「『‘“").find(w.back()) == std::u32string_view::npos) break;
			w.push_back(c); s = next;
		}
		if (*s == '}') s++;
		if (!w.empty()) addWord(w);
	}
	calcLineWidth(); pg.lines = line + 1; pg.lineScale.clear(); for (int i = 0; i <= line; i++) pg.lineScale.push_back(lineScaleOf(i));
	if (!pg.chars.empty()) out.push_back(pg);
}

// Cutscene events (cutscenes/runtime.cpp csSay): {trigger n} closes the box and hands n to the running script; {silent_trigger n} keeps typing.
std::vector<std::function<Coro()>> tbEvents; int tbTrig = -1; bool tbTrigSilent = false, tbEventDone = false, tbCsOwned = false;
Textbox tb;

// ---- Textbox audio (Textbox.cs): the talker voice event:/char/dialogue/<sfx> (StartTalker / StopTalker), textbox in/out, phone static.
// The pack holds one pre-rendered loop per (voice, dialogue_portrait) pair (tools/audio/make_voices_list.py); the variant is picked when the voice starts,
// so a changed SfxExpression restarts the loop instead of switching the live parameter (FMOD's dialogue_portrait / dialogue_end).
SoundSource tbTalker, tbPhone; static bool tbTalkerOn = false; static int tbTalkerExpr = -1; static std::string tbTalkEvent; static int tbTalkExpr = 1;
static bool tbOpenSfx = false, tbCloseSfx = false, tbSnap = false;
static bool tbIsMadeline(const std::string &sprite) { // portrait.Sprite.IndexOf("madeline", InvariantCultureIgnoreCase) >= 0
	std::string l = sprite; for (char &c : l) c = (char)tolower((unsigned char)c);
	return l.find("madeline") != std::string::npos;
}
static void tbStopTalker() { // Textbox.StopTalker: dialogue_portrait 0, dialogue_end 1 = silence
	if (tbTalkerOn) { tbTalker.Stop(); tbTalkerOn = false; tbTalkerExpr = -1; }
}
static void tbStartTalker() { // Textbox.StartTalker (a no-op without an activeTalker)
	if (tbTalkEvent.empty()) return;
	if (tbTalkerOn && tbTalkerExpr == tbTalkExpr && tbTalker.Playing) return;
	tbTalker.Play(tbTalkEvent.c_str(), "dialogue_portrait", (float)tbTalkExpr);
	tbTalker.Param("dialogue_end", 0.f);
	tbTalkerOn = true; tbTalkerExpr = tbTalkExpr;
}
bool portraitSfxFor(const std::string &sprite, const std::string &anim, std::string &ev, int &expr, const char **phone) { // FancyText.Parse: SfxEvent + SfxExpression of a portrait line
	ev.clear(); expr = 1; if (phone) *phone = "";
	if (sprite.empty()) return false;
	for (const PortraitSfx &ps : portraitSfxTable) {
		if (sprite != ps.id) continue;
		ev = std::string("event:/char/dialogue/") + ps.sfx;
		for (int i = 0; i < ps.n; i++) if (strcasecmp(ps.expr[i].anim, anim.c_str()) == 0) { expr = ps.expr[i].index; break; }
		if (phone) *phone = ps.phonestatic;
		return true;
	}
	return false;
}
bool portraitSfxFor(const LPage &p, std::string &ev, int &expr, const char **phone) { return portraitSfxFor(p.sprite, p.anim, ev, expr, phone); }
static void tbPortraitSfx(const PState &p) { // the FancyText.Portrait node: SfxEvent / SfxExpression, then Textbox.phonestatic for the portrait's `phonestatic`
	tbPhone.Stop(); tbStopTalker(); tbTalkEvent.clear(); tbTalkExpr = 1;
	const char *phone = ""; if (!portraitSfxFor(p.sprite, p.anim, tbTalkEvent, tbTalkExpr, &phone)) return;
	if (!strcmp(phone, "ex")) tbPhone.Play("event:/char/dialogue/sfx_support/phone_static_ex");
	else if (!strcmp(phone, "mom")) tbPhone.Play("event:/char/dialogue/sfx_support/phone_static_mom");
}
void tbAudioTick() { // the box was removed (cutscene end, pause, scene change): its SoundSources go with it
	if (!tb.active) { if (tbPortraitPages) { tbPortraitPages = false; plat_pages_portraits_release(); } tbStopTalker(); if (tbPhone.Playing) tbPhone.Stop(); tbOpenSfx = tbCloseSfx = false; if (tbSnap) { tbSnap = false; Audio::DialogSnapshotEnd(); } } // Removed / SceneEnd: EndSnapshot
	else { tbPhone.Update(); if (!tbSnap) { tbSnap = true; Audio::DialogSnapshotBegin(); } } // the Textbox constructor: ResumeSnapshot
}

static void tbPlay(const std::string &name, bool restart = false) {
	if (!tb.ps) return;
	PAnim *a = findPAnim(tb.ps, name);
	if (!a) return;
	if (!restart && tb.animName == name) return;
	tb.pa = a; tb.animName = name; tb.pf = 0; tb.pt = 0;
}
static void tbApplyPortrait(const PState &p) { // Textbox.RunRoutine, the Portrait node (after its EaseClose, if it asked for one): sprite, animations, pop, voice
	const PState prev = tb.cur; const bool hadPortrait = tb.ps != nullptr;
	tb.ps = p.sprite.empty() ? nullptr : findPSprite("portrait_" + p.sprite);
	tb.canSkip = true;
	if (tb.ps) {
		if (!hadPortrait || p.sprite != prev.sprite) { tb.pa = nullptr; tb.animName.clear(); tb.idling = true; }   // GFX.PortraitsSpriteBank.CreateOn(portraitSprite, ..)
		if (p.pop) { tb.wigCounter = 1; tb.wigSine = 0; }
		if (!hadPortrait || p.sprite != prev.sprite || p.anim != prev.anim) {   // portrait == null || Sprite / Animation changed: begin_ (EaseOpen waits for it), then idle_
			tb.idling = true;
			if (findPAnim(tb.ps, "begin_" + p.anim)) { tbPlay("begin_" + p.anim, true); tb.canSkip = false; } else tbPlay("idle_" + p.anim, true);
		}
	} else { tb.pa = nullptr; tb.animName.clear(); tb.idling = true; }
	tb.cur = p;
	tbPortraitSfx(p);
}
static void tbAnimUpdate() {
	if (!tb.pa || tb.pa->frames.empty()) return;
	tb.pt += RAW_DT;
	while (tb.pt >= tb.pa->delay) {
		tb.pt -= tb.pa->delay;
		if (tb.pf + 1 < (int)tb.pa->frames.size()) { tb.pf++; continue; }
		if (tb.pa->loop) { tb.pf = 0; continue; }
		if (tb.pa->go.empty()) {
			tb.pt = 0;
			if (tb.animName.compare(0, 6, "begin_") == 0) { tb.canSkip = true; tbPlay("idle_" + tb.cur.anim, true); } // begin finished: idle
			break;
		}
		// goto "a:4,b": weighted choice, default weight 1 (Monocle Chooser)
		std::vector<std::pair<std::string, int>> opts; int total = 0; size_t q = 0; const std::string &g = tb.pa->go;
		while (q <= g.size()) { size_t w = g.find(',', q); if (w == std::string::npos) w = g.size(); std::string o = g.substr(q, w - q); size_t c = o.find(':'); int wt = 1; if (c != std::string::npos) { wt = atoi(o.c_str() + c + 1); o = o.substr(0, c); } opts.push_back({o, wt}); total += wt; q = w + 1; }
		int r = rand() % (total ? total : 1), pick = 0; for (size_t i = 0; i < opts.size(); i++) { if (r < opts[i].second) { pick = (int)i; break; } r -= opts[i].second; }
		PAnim *n = findPAnim(tb.ps, opts[pick].first);
		if (!n) break;
		tb.pa = n; tb.animName = n->id; tb.pf = 0;
	}
}
static void tbIdle() { tbStopTalker(); if (tb.ps && !tb.idling) { tbPlay("idle_" + tb.cur.anim); tb.idling = true; } }

static void tbNextPage() { // the NewPage node: Start = index + 1 (the old text is gone at once); the leading Portrait / Anchor / Trigger nodes of the next page run next
	tb.pi++; tb.ci = 0; tb.build = 0; tb.wait = 0; tb.afterBreak = true; tb.phase = Textbox::TYPE;
}

// Returns true when the textbox has just finished.
bool textboxUpdate(const Input &live) {
	bool conf = live.jump || live.jump2 || live.dash || live.dash2, confNew = conf && !tb.prevConfirm; tb.prevConfirm = conf;
	tb.timer += RAW_DT; tb.shakeTimer += RAW_DT; if (tb.shakeTimer >= 0.05f) { tb.shakeTimer = 0; tb.shakeSeed = tb.shakeSeed * 1664525u + 1013904223u; }
	LPage &pg = tb.pages[tb.pi];
	if (tb.ease >= 1) {
		tbAnimUpdate();
		if (tb.ps && tb.ps->glitchy && !noiseFrames.empty()) { tb.noiseT += RAW_DT; if (tb.noiseT >= 0.1f) { tb.noiseT = 0; tb.noiseF = (tb.noiseF + 1) % (int)noiseFrames.size(); } }
	}
	if (tb.wigCounter > 0) { tb.wigSine += 6.2831853f * 4 * RAW_DT; tb.wigCounter = fmaxf(tb.wigCounter - RAW_DT / 0.4f, 0); }
	for (int i = 0; i < tb.ci && i < (int)pg.chars.size(); i++) if (pg.chars[i].kind == TChar::CHAR && pg.chars[i].fade < 1) pg.chars[i].fade = fminf(pg.chars[i].fade + 8 * RAW_DT, 1);
	switch (tb.phase) {
	case Textbox::OPEN:
		if (tb.ease <= 0 && !tbOpenSfx) { tbOpenSfx = true; tbCloseSfx = false; Audio::Play(tbIsMadeline(tb.cur.sprite) ? "event:/ui/game/textbox_madeline_in" : "event:/ui/game/textbox_other_in"); } // EaseOpen
		tb.ease += RAW_DT / 0.4f;
		if (tb.ease >= 1) { // a begin_ animation plays out first (tbAnimUpdate switches to idle_ when it ends)
			tb.ease = tb.gradientFade = 1;
			if (tb.animName.compare(0, 6, "begin_") != 0) { tb.phase = Textbox::TYPE; tb.wait = 0; tb.build = 0; }
		} else tb.gradientFade = fmaxf(tb.gradientFade, tb.ease);
		break;
		case Textbox::TYPE: {
		bool skipNow = confNew && tb.canSkip;
		if (skipNow) tbStopTalker(); // SkipDialog: StopTalker
		if (!skipNow && tb.wait > 0) { tb.wait -= RAW_DT; if (tb.wait > 0) break; }
		while (tb.ci < (int)pg.chars.size()) {
			const TChar &c = pg.chars[tb.ci];
			if (c.kind != TChar::CHAR) tb.afterBreak = false; // last = current
			if (c.kind == TChar::TRIGGER) {
				tb.ci++;
				if (!c.silent) { tb.resumeTyping = true; tb.closeFinal = false; tb.phase = Textbox::CLOSE; tbIdle(); }
				if (tbCsOwned) { tbTrig = c.trigIndex; tbTrigSilent = c.silent; } else game_log("dialog trigger %d (no running cutscene)", c.trigIndex);
				if (!c.silent) return false;
				continue;
			}
			if (c.kind == TChar::ANCHOR) { // Anchor node: a different anchor closes the open box first
				tb.ci++;
				if (tb.ease >= 1 && (char)c.c != tb.cur.anchor) { tb.pend.kind = 2; tb.pend.anchor = (char)c.c; tb.closeFinal = false; tb.resumeTyping = false; tb.phase = Textbox::CLOSE; return false; }
				tb.cur.anchor = (char)c.c;
				continue;
			}
			if (c.kind == TChar::PORTRAIT) { // Portrait node: phonestatic.Stop(); a different sprite / side (or no portrait yet) closes the open box, then the portrait is set up and the box (re)opens
				tb.ci++;
				PState n = pg.pnodes[(size_t)c.trigIndex]; n.anchor = tb.cur.anchor;
				tbPhone.Stop();
				if (tb.ease >= 1 && (!tb.ps || n.sprite != tb.cur.sprite || n.side != tb.cur.side)) { tb.pend.kind = 1; tb.pend.p = n; tb.closeFinal = false; tb.resumeTyping = false; tb.phase = Textbox::CLOSE; return false; }
				tbApplyPortrait(n);
				if (tb.ease < 1 || tb.animName.compare(0, 6, "begin_") == 0) { tb.phase = Textbox::OPEN; return false; } // EaseOpen, then the begin_ animation plays out
				continue;
			}
			if (c.kind == TChar::CHAR && tb.ease < 1) { tb.phase = Textbox::OPEN; break; } // Char: if (ease < 1) EaseOpen
			if (c.kind == TChar::CHAR && tb.afterBreak) { tb.afterBreak = false; tb.wait = 0.2f; if (!skipNow) break; } // the first Char of a page yields 0.2s
			tb.ci++;
			if (c.kind == TChar::WAIT) { tbIdle(); if (skipNow) continue; tb.wait = c.delay; break; }
			if (!c.punct && tb.ps) { tbStartTalker(); PAnim *ta = findPAnim(tb.ps, "talk_" + tb.cur.anim); if (ta && tb.idling) { tbPlay("talk_" + tb.cur.anim); tb.idling = false; } }
			if (skipNow) continue;
			float d = c.delay + tb.build;
			if (d < 0.016f) { tb.build = d; continue; }
			tb.build = 0; if (d > 0.5f) tbIdle(); tb.wait = d; break;
		}
		if (tb.phase == Textbox::TYPE && tb.ci >= (int)pg.chars.size()) {
			bool last = tb.pi + 1 >= (int)tb.pages.size();
			tbIdle();
			if (last ? tb.ease > 0 : tb.ease >= 1) { tb.phase = Textbox::WAIT; tb.waitIn = last ? 0 : 0.1f; } // `if (ease >= 1)` (NewPage) / `if (ease > 0)` (the end): wait for the confirm
			else if (last) { tb.active = false; return true; }                   // a closed box at the end (a trailing {trigger}): Close()
			else tbNextPage();                                                   // a closed box at a NewPage: no wait
		}
		break;
	}
	case Textbox::WAIT: {
		tb.waitIn -= RAW_DT;
		if (tb.waitIn > 0 || !confNew) break;
		bool last = tb.pi + 1 >= (int)tb.pages.size();
		if (last) { tb.closeFinal = true; tb.resumeTyping = false; tb.phase = Textbox::CLOSE; break; }
		tbNextPage();
		break;
	}
	case Textbox::EVENT: break; // the script owns the frame (dialogTick): see cutscenes/runtime.cpp
		case Textbox::CLOSE:
		if (!tbCloseSfx) { tbCloseSfx = true; tbOpenSfx = false; Audio::Play(tbIsMadeline(tb.cur.sprite) ? "event:/ui/game/textbox_madeline_out" : "event:/ui/game/textbox_other_out"); } // EaseClose
		tb.ease -= RAW_DT / 0.4f;
		if (tb.closeFinal) tb.gradientFade = fmaxf(tb.ease, 0);
		if (tb.ease <= 0) {
			tb.ease = 0;
			if (tb.closeFinal) { tb.active = false; return true; }
			if (tb.resumeTyping) { tb.resumeTyping = false; tb.wait = 0; if (tbCsOwned) { tbEventDone = false; tb.phase = Textbox::EVENT; } else tb.phase = Textbox::TYPE; break; } // a {trigger}: the script event runs, then the next node
			tb.wait = 0;
			if (tb.pend.kind == 2) tb.cur.anchor = tb.pend.anchor;                 // the Anchor node, then the next node (a Char reopens the box)
			else if (tb.pend.kind == 1) tbApplyPortrait(tb.pend.p);                // the Portrait node, then EaseOpen
			tb.phase = tb.pend.kind == 1 ? Textbox::OPEN : Textbox::TYPE;
			tb.pend.kind = 0;
		}
		break;
	}
	return false;
}

float cubeInOut(float t) { return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }
static float shakeRand(unsigned seed, int idx, int salt) { unsigned h = seed * 2654435761u + idx * 40503u + salt * 9973u; h ^= h >> 13; h *= 1274126177u; h ^= h >> 16; return (float)(h % 3) - 1; }

void textboxRender() {
	if (!tb.active) return;
	const LPage &pg = tb.pages[tb.pi];
	float num = cubeInOut(tb.ease);
	if (num < 0.05f) return;
	const float S = 1.0f / 6.0f, PADG = 116;
	float vx = PADG, vy = PADG / 2;
	char anc = tb.cur.anchor;
	if (anc == 'b') vy = 1080 - PADG / 2 - TB_H; else if (anc == 'm') vy = 404;
	vy += (int)(136 * (1 - num));
	int side = assists().MirrorMode ? -tb.cur.side : tb.cur.side; // Textbox.PortraitSide: -Side under MirrorMode
	auto sub = [](const std::string &n) { return findSub(n.c_str()); };
	std::string box = tb.ps ? tb.ps->box : "default";
	int art = sub("tb/" + box); if (art < 0) art = sub("tb/default");
	if (art >= 0) drawSub(art, (vx + TB_W / 2.0f) * S, (vy + TB_H * num / 2) * S, subs[art].w / 2.0f, subs[art].h / 2.0f, 1, num);
	if (tb.phase == Textbox::WAIT && tb.waitIn <= 0) { // waitingForInput: the bobbing continue button
		float bx = vx + ((!tb.ps || side < 0) ? TB_W : 1432) - 48, by = vy + TB_H - 40 + (fmodf(tb.timer, 1.0f) < 0.25f ? 6 : 0);
		int bt = sub("tb/button"); if (bt >= 0) drawSub(bt, bx * S, by * S, subs[bt].w / 2.0f, subs[bt].h / 2.0f);
	}
	if (tb.ps && tb.pa && !tb.pa->frames.empty()) {
		int fr = tb.pa->frames[tb.pf % tb.pa->frames.size()];
		float px = side > 0 ? vx + TB_W - 240 - 16 : vx + 16;
		float wig = 0.9f + sinf(tb.wigSine) * tb.wigCounter * 0.1f;
		float sx = (side > 0 ? -1.0f : 1.0f) * (tb.cur.flip ? -1.0f : 1.0f) * wig;
		float sy = ((TB_H * num - 32) / 240.0f) * (tb.cur.upside ? -1.0f : 1.0f) * wig;
		float cx = (px + 120) * S, cy = (vy + TB_H * num * 0.5f) * S;
		{ auto po = pOff.find(fr); if (po != pOff.end()) { float bsc = 240.0f / tb.ps->size; cx += po->second.first * bsc * sx * S; cy += po->second.second * bsc * sy * S; } } // trimmed frame: Sprite.Render draws it at Origin = Center of the virtual canvas
		if (fabsf(sy) > 0.05f) {
			plat_alpha = num; drawSub(fr, cx, cy, subs[fr].w / 2.0f, subs[fr].h / 2.0f, sx, sy);
			if (tb.ps->glitchy && !noiseFrames.empty()) {
				int nf = noiseFrames[tb.noiseF % noiseFrames.size()];
				float k = ((240.0f / tb.ps->size) / 6.0f) / 0.25f; // noise frames are packed at 0.25
				plat_alpha = 0.2f * num; drawSub(nf, cx, cy, subs[nf].w / 2.0f, subs[nf].h / 2.0f, sx * k, sy * k);
			}
			plat_alpha = 1;
		}
	}
	int ov = sub("tb/" + box + "_overlay");
	if (ov >= 0) drawSub(ov, (vx + TB_W / 2.0f) * S, (vy + TB_H * num / 2) * S, subs[ov].w / 2.0f, subs[ov].h / 2.0f, side > 0 ? -1.0f : 1.0f, num);
	// FancyText.Draw: block centred on the box's text area, lines left-aligned, per-line height = LineHeight * tallest char
	float padX = TB_PAD + (tb.ps && side < 0 ? 256 : 0), bw = tb.ps ? TB_MAXW : TB_MAXW_NOPORT;
	float cx = vx + padX + bw / 2, cy = vy + TB_PAD + TB_LINES * TB_LINE * num / 2;
	float pscale = pg.lines >= 4 ? 0.75f : 1.0f, sxs = pscale, sys = num * pscale;
	float totalH = 0; for (float ls : pg.lineScale) totalH += ls;
	float ox = cx - 0.5f * pg.width * sxs, oy = cy - 0.5f * totalH * fontLine * sys;
	std::vector<float> lineY(pg.lines, 0);
	for (int i = 1; i < pg.lines; i++) lineY[i] = lineY[i - 1] + fontLine * pg.lineScale[i - 1] * sys;
	for (int i = 0; i < tb.ci && i < (int)pg.chars.size(); i++) {
		const TChar &c = pg.chars[i];
		if (c.kind != TChar::CHAR) continue;
		const Glyph *g = glyphFor(c.c);
		if (!g || !g->w || !g->h) continue;
		float cs = (c.impact ? 2 - c.fade : 1) * c.scale;
		float vxs = sxs * cs, vys = sys * cs;
		float zx = (float)g->xo, zy = (float)g->yo + (-8 * (1 - c.fade) + c.yoff * c.fade);
		if (c.shake) { zx += shakeRand(tb.shakeSeed, c.index, 1) * 2; zy += shakeRand(tb.shakeSeed, c.index, 2) * 2; }
		if (c.wave) zy += sinf(c.index * 0.25f + tb.timer * 8) * 4;
		float gx = ox + c.x * sxs + zx * vxs, gy = oy + lineY[c.line < pg.lines ? c.line : pg.lines - 1] + zy * vys;
		float a = c.fade * num; // Color * Fade * alpha
		uint32_t col = (c.color & 0xFFFFFF00u) | (uint32_t)(((c.color & 0xFF) / 255.0f) * a * 255);
		drawCalls++; drawGlyph(g, gx * S, gy * S, vxs * S, vys * S, c.rot, col);
	}
}

bool dialogLoad(const char *key) {
	if (!portraitsLoaded) loadPortraits();
	if (!dialogFileTried) {
		dialogFileTried = true;
		size_t n; uint8_t *d = plat_load(dialogPath(), &n);
		if (d) { dialogFile = "\n"; dialogFile.append((const char *)d, n); free(d); }
	}
	std::string ukey = key; for (char &c : ukey) c = (char)toupper((unsigned char)c); /* Dialog ids are case-insensitive */
	std::string tag = "\n=" + ukey + "\n";
	size_t p = dialogFile.find(tag);
	if (p == std::string::npos) return false;
	p += tag.size();
	tb.pages.clear();
	float swMaxW = lfMaxW; lfMaxW = TB_MAXW;   // FancyText.Parse(Dialog.Get(dialog), (int)maxLineWidth, ..): the Textbox always wraps at the with-portrait width
	while (p < dialogFile.size() && dialogFile[p] != '=') {
		size_t e = dialogFile.find('\n', p); if (e == std::string::npos) e = dialogFile.size();
		std::string line = dialogFile.substr(p, e - p); p = e + 1;
		size_t b1 = line.find('|'); if (b1 == std::string::npos) continue;
		size_t b2 = line.find('|', b1 + 1); if (b2 == std::string::npos) continue;
		size_t b3 = line.find('|', b2 + 1); if (b3 == std::string::npos) continue;
		layoutLine(tb.pages, line.substr(0, b1), b2 > b1 + 1 ? line[b1 + 1] : 't', line.substr(b2 + 1, b3 - b2 - 1), line.substr(b3 + 1));
	}
	lfMaxW = swMaxW;
	if (tb.pages.empty()) return false;
	tb.cur = PState(); tb.ps = nullptr; tb.pa = nullptr; tb.animName.clear(); tb.pend.kind = 0; tb.afterBreak = false; tbPhone.Stop(); tbStopTalker(); tbTalkEvent.clear(); tbTalkExpr = 1;   // a new Textbox: no portrait, anchor Top
	{ // background load of the portrait pages (group 3) the dialogue shows, before the box opens: the first draw of a portrait never loads synchronously (main_3ds.cpp pagesDemand)
		// in order of first appearance: the pages load one after another (about 2 s each on the console), so the first speaker's page must come first
		std::vector<std::string> used; auto add = [&](const std::string &sp) { if (!sp.empty() && std::find(used.begin(), used.end(), sp) == used.end()) used.push_back(sp); };
		for (const LPage &lp : tb.pages) { add(lp.sprite); for (const PState &ps : lp.pnodes) add(ps.sprite); }
		for (const std::string &sp : used) if (PSprite *ps = findPSprite("portrait_" + sp)) for (const PAnim &a : ps->anims) for (int fr : a.frames) if (fr >= 0 && fr < (int)subs.size()) plat_pages_prefetch(subs[fr].page);
	}
	tbPortraitPages = true; tb.active = true; tb.pi = 0; tb.ci = 0; tb.ease = 0; tb.gradientFade = 0; tb.phase = Textbox::OPEN; tb.closeFinal = false; tb.resumeTyping = false;
	tb.prevConfirm = true; tb.wait = 0; tb.build = 0; tb.timer = 0; tb.wigCounter = 0;
	tb.phase = Textbox::TYPE; tb.idling = true; tb.canSkip = true;   // the nodes drive everything: a Portrait node opens the box, else the first Char does
	return true;
}
