// OuiJournal and its pages (OuiJournalCover / Progress / Speedrun / Deaths / Poem), ported from the decompile.
// Mapping: SaveData.Areas -> areaInfo[] / modeSave(area, mode); SaveData.UnlockedAreas -> unlockedAreas(); UnlockedModes -> unlockedModes().
// Differences from the decompile (nothing stands in for them):
//  - The page buffers (VirtualRenderTarget 1610x1000) are not used: every page element is drawn straight to the screen through the same transform the
//    SpriteBatch applies to the buffer (origin = page corner, x scale = turningScale, rotation = the journal tilt). Same geometry, but text is
//    rasterised with the transform instead of being resampled from a texture, so it is not pixel identical.
//  - OuiJournalGlobal shows Stats.Local: the Steam GLOBAL tally (all players) has no source on the 3DS, so the counters are this console's own.
//  - Audio.Play calls are not ported (no audio).
#include "game_internal.h"

// ------------------------------------------------------------------ page transform (SpriteBatch with origin/rotation/scale of the page buffer)
struct JournalXf { float ox = 0, oy = 0, rot = 0, sx = 1; };
static JournalXf jxf;
static void jPoint(float lx, float ly, float &x, float &y) { // local page point -> HUD point: rotate(scale(l)) + origin
	float a = lx * jxf.sx, b = ly, c = cosf(jxf.rot), s = sinf(jxf.rot);
	x = jxf.ox + a * c - b * s; y = jxf.oy + a * s + b * c;
}
struct JournalTex { GuiTex t; };
static GuiTex jnTex(const char *name, int w, int h) { GuiTex g; std::string n = std::string("jn/") + name; g.load(n.c_str(), w, h); return g; }
static GuiTex jnPx; // an opaque block, for Draw.Rect
std::map<std::string, GuiTex> jnIcons;
static const GuiTex &jnIcon(const std::string &name) { // MTN.Journal[name]
	auto it = jnIcons.find(name);
	if (it != jnIcons.end()) return it->second;
	int w = 64, h = 64;
	if (name == "heartgem0" || name == "heartgem1" || name == "heartgem2") w = h = 56;
	else if (name == "skullblue" || name == "skullred" || name == "skullgold") { w = 66; h = 72; }
	else if (name == "strawberry") w = h = 56;
	else if (name == "time") w = h = 50;
	else if (name == "page" || name == "cover") { w = 1800; h = 1010; }
	else if (name == "edge") { w = 27; h = 1010; }
	return jnIcons.emplace(name, jnTex(name.c_str(), w, h)).first->second;
}
static void jSprite(const GuiTex &t, float lx, float ly, float jx, float jy, float scale, uint32_t tint = 0, float alpha = 1.f) { // MTexture.Draw / DrawJustified in page space
	if (t.sub < 0 || jxf.sx == 0.f) return;
	const Sub &u = subs[t.sub]; float x, y; jPoint(lx, ly, x, y);
	drawCalls++; plat_alpha = alpha;
	plat_draw_rot(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, jx * u.w, jy * u.h, scale * jxf.sx, scale, jxf.rot, tint);
	plat_alpha = 1.f;
}
static void jRect(float lx, float ly, float w, float h, uint32_t rgba) { // Draw.Rect in page space
	if (jnPx.sub < 0 || jxf.sx == 0.f) return;
	const Sub &u = subs[jnPx.sub]; float x, y; jPoint(lx, ly, x, y);
	drawCalls++;
	plat_draw_rot(u.page, u.x + 3, u.y + 3, 4, 4, x * HS, y * HS, 0.f, 0.f, w * jxf.sx * HS / 4.f, h * HS / 4.f, jxf.rot, rgba);
}
static float jTextWidth(const char *s, int lineStart) { // PixelFont.WidthToNextLine
	const char *e = s + lineStart; while (*e && *e != '\n') e++;
	std::string line(s + lineStart, e); float w, h; activeMeasure(line.c_str(), w, h); return w;
}
// ActiveFont.Draw(text, position, justify, scale, color) in page space (each line is justified separately)
static void jText(const char *s, float lx, float ly, float jx, float jy, float scale, uint32_t rgba) {
	if (jxf.sx == 0.f) return;
	float k = UI_TEXT_K, lh = (float)fontLine * k * scale;
	int lines = 1; for (const char *c = s; *c; c++) if (*c == '\n') lines++;
	float y0 = ly - jy * lines * lh, cx = lx - jx * jTextWidth(s, 0) * scale, cy = y0;
	const char *p = s;
	while (*p) {
		uint32_t c = utf8Next(p);
		if (c == '\n') { cx = lx - jx * jTextWidth(s, (int)(p - s)) * scale; cy += lh; continue; }
		const Glyph *g = glyphFor(c); if (!g) continue;
		if (g->w && g->h) {
			float x, y; jPoint(cx + g->xo * scale * k, cy + g->yo * scale * k, x, y); drawCalls++;
			if (!glyphsHi.empty()) { const Glyph &h = glyphsHi[g - glyphs.data()]; if (h.w && h.h) plat_glyph_hi(h.x, h.y, h.w, h.h, x * HS, y * HS, g->w * scale * k * jxf.sx * HS, g->h * scale * k * HS, rgba, jxf.rot); }
			else drawGlyph(g, x * HS, y * HS, scale * k * jxf.sx * HS, scale * k * HS, jxf.rot, rgba);
		}
		cx += g->xadv * scale * k;
	}
}
static std::string journalDialog(const char *key) { // Dialog.Clean: {n} is a line break
	std::string s = dialogClean(key);
	for (size_t p; (p = s.find("{n}")) != std::string::npos;) s.replace(p, 3, "\n");
	return s;
}
std::string journalDeaths(int deaths) { // Dialog.Deaths
	char b[32];
	if (deaths > 999999) snprintf(b, sizeof b, "%.2fm", deaths / 1000000.f);
	else if (deaths > 9999) snprintf(b, sizeof b, "%.1fk", deaths / 1000.f);
	else snprintf(b, sizeof b, "%d", deaths);
	return b;
}
static std::string journalTime(uint64_t ticks) { // Dialog.Time
	uint64_t ms = ticks / 10000, secs = ms / 1000; char b[48];
	int hours = (int)(secs / 3600), mins = (int)((secs / 60) % 60);
	if (hours > 0) snprintf(b, sizeof b, "%d:%02d:%02d.%03d", hours, mins, (int)(secs % 60), (int)(ms % 1000));
	else snprintf(b, sizeof b, "%d:%02d.%03d", mins, (int)(secs % 60), (int)(ms % 1000));
	return b;
}

// ------------------------------------------------------------------ OuiJournalPage: Table / Row / Cell
struct JournalCell {
	int SpreadOverColumns = 1;
	virtual ~JournalCell() {}
	virtual float Width() { return 0.f; }
	virtual void Render(float cx, float cy, float columnWidth) {}
};
struct JournalEmptyCell : JournalCell {
	float width; JournalEmptyCell(float w) : width(w) {}
	float Width() override { return width; }
};
struct JournalTextCell : JournalCell {
	std::string text; float jx, jy, scale; uint32_t color; float width; bool forceWidth;
	JournalTextCell(const std::string &t, float jx_, float jy_, float sc, uint32_t col, float w = 0.f, bool fw = false) : text(t), jx(jx_), jy(jy_), scale(sc), color(col), width(w), forceWidth(fw) {}
	float Width() override { if (forceWidth) return width; float w, h; activeMeasure(text.c_str(), w, h); return fmaxf(width, w * scale); }
	void Render(float cx, float cy, float columnWidth) override {
		float w, h; activeMeasure(text.c_str(), w, h); float num = w * scale, num2 = 1.f;
		if (!forceWidth && num > columnWidth) num2 = columnWidth / num;
		jText(text.c_str(), cx + (-columnWidth / 2.f + columnWidth * jx), cy, jx, jy, scale * num2, color);
	}
};
struct JournalIconCell : JournalCell {
	std::string icon; float width;
	JournalIconCell(const std::string &i, float w = 0.f) : icon(i), width(w) {}
	float Width() override { return fmaxf(jnIcon(icon).fw, width); }
	void Render(float cx, float cy, float columnWidth) override { jSprite(jnIcon(icon), cx, cy, 0.5f, 0.5f, 1.f); }
};
struct JournalIconsCell : JournalCell {
	float iconSpacing = 4.f; std::vector<std::string> icons;
	JournalIconsCell(float spacing, std::vector<std::string> i) : iconSpacing(spacing), icons(std::move(i)) {}
	JournalIconsCell(const std::string &i) : icons{i} {}
	float Width() override { float num = 0.f; for (auto &i : icons) num += jnIcon(i).fw; return num + (float)(icons.size() - 1) * iconSpacing; }
	void Render(float cx, float cy, float columnWidth) override {
		float x = cx + (-Width()) * 0.5f;
		for (auto &i : icons) { const GuiTex &t = jnIcon(i); jSprite(t, x, cy, 0.f, 0.5f, 1.f); x += t.fw + iconSpacing; }
	}
};
struct JournalRow { std::vector<JournalCell *> Entries; JournalRow &Add(JournalCell *c) { Entries.push_back(c); return *this; } int Count() const { return (int)Entries.size(); } };
struct JournalTable {
	std::deque<JournalRow> rows;
	~JournalTable() { for (auto &r : rows) for (JournalCell *c : r.Entries) delete c; }
	JournalRow &Header() { return rows[0]; }
	JournalTable &AddColumn(JournalCell *label) { if (rows.empty()) AddRow(); rows[0].Add(label); return *this; }
	JournalRow &AddRow() { rows.emplace_back(); return rows.back(); }
	int Rows() const { return (int)rows.size(); }
	void Render(float px_, float py_) {
		if (rows.empty()) return;
		JournalRow &hd = Header(); float num = 0.f;
		for (int j = 0; j < hd.Count(); j++) {
			float num3 = hd.Entries[j]->Width();
			hd.Entries[j]->Render(px_ + num + num3 * 0.5f, py_ + 40.f, num3);
			int num4 = 1; float num5 = 130.f;
			for (int k = 1; k < Rows(); k++) {
				float vx = px_ + num + num3 * 0.5f, vy = py_ + num5;
				if (rows[k].Count() > 0) {
					if (num4 % 2 == 0) jRect(vx - num3 * 0.5f, vy - 27.f, num3 + 20.f, 54.f, owRGBA(0x000000, 0.08f));
					if (j < rows[k].Count() && rows[k].Entries[j]) {
						JournalCell *cell = rows[k].Entries[j];
						if (cell->SpreadOverColumns > 1) {
							for (int l = j + 1; l < j + cell->SpreadOverColumns; l++) vx += hd.Entries[l]->Width() * 0.5f;
							vx += (float)(cell->SpreadOverColumns - 1) * 20.f * 0.5f;
						}
						cell->Render(vx, vy, num3);
					}
					num4++; num5 += 60.f;
				} else {
					jRect(vx - num3 * 0.5f, vy - 25.5f, num3 + 20.f, 6.f, owRGBA(0x000000, 0.3f));
					num5 += 15.f;
				}
			}
			num += num3 + 20.f;
		}
	}
};

static JournalCell *jTc(const std::string &t, float jx, float sc, uint32_t col, float w = 0.f) { return new JournalTextCell(t, jx, 0.5f, sc, col, w); }

struct JournalCover : JournalPage {
	JournalCover(OuiJournal *j) : JournalPage(j) { PageTexture = "cover"; }
	void Redraw() override {
		std::string text = journalDialog("journal_of");
		if (!text.empty()) text += "\n";
		text += prof.name[0] ? std::string(prof.name) : dialogClean("FILE_DEFAULT");
		jText(text.c_str(), 805.f, 400.f, 0.5f, 0.5f, 2.f, owRGBA(0x000000, 0.5f));
	}
};
struct JournalProgress : JournalPage {
	JournalTable table;
	static const char *CompletionIcon(int a) {
		if (!areaInfo[a].fullClear && modeSave(a, 0).completed) return "beat";
		if (prof.extra[chapters[a].side[0] % PROF_AREAS].fullClear) return "fullclear";
		if (modeSave(a, 0).completed) return "clear";
		return "dot";
	}
	JournalProgress(OuiJournal *j) : JournalPage(j) {
		int modes = unlockedModes();
		table.AddColumn(jTc(journalDialog("journal_progress"), 0.f, 1.f, owRGBA(0x000000, 0.7f))).AddColumn(new JournalEmptyCell(20.f)).AddColumn(new JournalEmptyCell(64.f)).AddColumn(new JournalEmptyCell(64.f))
			.AddColumn(new JournalEmptyCell(100.f)).AddColumn(new JournalIconCell("strawberry", 150.f)).AddColumn(new JournalIconCell("skullblue", 100.f));
		if (modes >= 2) table.AddColumn(new JournalIconCell("skullred", 100.f));
		if (modes >= 3) table.AddColumn(new JournalIconCell("skullgold", 100.f));
		table.AddColumn(new JournalIconCell("time", 220.f));
		for (int a = 0; a < AREA_COUNT; a++) {
			if (areaInfo[a].interlude) continue;
			if (a > unlockedAreas()) break;
			int total = 0; uint64_t timePlayed = 0;
			for (int m = 0; m < 3; m++) if (hasMode(a, m)) { total += modeSave(a, m).nBerries; timePlayed += modeSave(a, m).time; }
			std::string text; int mt = modeTotalStrawberries(a, 0);
			if (mt > 0 || total > 0) { text = std::to_string(total); if (modeSave(a, 0).completed) text += "/" + std::to_string(mt); } else text = "-";
			std::vector<std::string> list;
			for (int i = 0; i < 3; i++) if (hasMode(a, i) && modeSave(a, i).heart) list.push_back("heartgem" + std::to_string(i));
			if (list.empty()) list.push_back("dot");
			char key[16]; snprintf(key, sizeof key, "AREA_%d", a);
			JournalIconsCell *icons = new JournalIconsCell(CompletionIcon(a));
			JournalRow &row = table.AddRow().Add(jTc(journalDialog(key), 1.f, 0.6f, TextColor)).Add(nullptr).Add(icons);
			if (areaInfo[a].fullClear) {
				row.Add(new JournalIconsCell(modeSave(a, 0).cassette ? "cassette" : "dot"));
				row.Add(new JournalIconsCell(-32.f, list));
			} else { icons->SpreadOverColumns = 3; row.Add(nullptr).Add(nullptr); }
			row.Add(jTc(text, 0.5f, 0.5f, TextColor));
			for (int k = 0; k < modes; k++) {
				if (hasMode(a, k)) row.Add(jTc(journalDeaths((int)modeSave(a, k).deaths), 0.5f, 0.5f, TextColor));
				else row.Add(jTc("-", 0.5f, 0.5f, TextColor));
			}
			if (timePlayed > 0) row.Add(jTc(journalTime(timePlayed), 0.5f, 0.5f, TextColor));
			else row.Add(new JournalIconCell("dot"));
		}
		if (table.Rows() > 1) {
			table.AddRow();
			JournalRow &row2 = table.AddRow().Add(jTc(journalDialog("journal_totals"), 1.f, 0.7f, TextColor)).Add(nullptr).Add(nullptr).Add(nullptr).Add(nullptr).Add(jTc(std::to_string(prof.totalBerries), 0.5f, 0.6f, TextColor));
			JournalTextCell *d = (JournalTextCell *)jTc(journalDeaths((int)prof.totalDeaths), 0.5f, 0.6f, TextColor); d->SpreadOverColumns = modes; row2.Add(d);
			for (int l = 1; l < modes; l++) row2.Add(nullptr);
			row2.Add(jTc(journalTime(prof.time), 0.5f, 0.6f, TextColor));
			table.AddRow();
		}
	}
	void Redraw() override { table.Render(60.f, 20.f); }
};
struct JournalSpeedrun : JournalPage {
	JournalTable table;
	static uint64_t bestFull(int a) { return prof.extra[chapters[a].side[0] % PROF_AREAS].bestFullClearTime; } // AreaModeStats.BestFullClearTime
	static JournalCell *timeOrDot(uint64_t t, float sc, uint32_t col) { return t > 0 ? jTc(journalTime(t), 0.5f, sc, col) : (JournalCell *)new JournalIconCell("dot"); }
	JournalSpeedrun(OuiJournal *j) : JournalPage(j) {
		int modes = unlockedModes(); float num = 0.5f; uint32_t color = owRGBA(0x000000, 0.6f);
		table.AddColumn(jTc(journalDialog("journal_speedruns"), 1.f, 0.7f, owRGBA(0x000000, 0.7f))).AddColumn(new JournalTextCell(journalDialog("journal_mode_normal"), 0.5f, 0.5f, num + 0.1f, color, 240.f))
			.AddColumn(new JournalTextCell(journalDialog("journal_mode_normal_fullclear"), 0.5f, 0.5f, num + 0.1f, color, 240.f));
		if (modes >= 2) table.AddColumn(new JournalTextCell(journalDialog("journal_mode_bside"), 0.5f, 0.5f, num + 0.1f, color, 240.f));
		if (modes >= 3) table.AddColumn(new JournalTextCell(journalDialog("journal_mode_cside"), 0.5f, 0.5f, num + 0.1f, color, 240.f));
		for (int a = 0; a < AREA_COUNT; a++) {
			if (areaInfo[a].interlude) continue;
			if (a > unlockedAreas()) break;
			char key[16]; snprintf(key, sizeof key, "AREA_%d", a);
			JournalRow &row = table.AddRow().Add(jTc(journalDialog(key), 1.f, num + 0.1f, color));
			row.Add(timeOrDot(modeSave(a, 0).bestTime, num, color));
			if (areaInfo[a].fullClear) row.Add(timeOrDot(bestFull(a), num, color));
			else row.Add(jTc("-", 0.5f, 0.5f, TextColor));
			for (int m = 1; m < modes; m++) {
				if (hasMode(a, m)) row.Add(timeOrDot(modeSave(a, m).bestTime, num, color));
				else row.Add(jTc("-", 0.5f, 0.5f, TextColor));
			}
		}
		bool flag = true, flag2 = true, flag3 = true, flag4 = true;
		uint64_t num2 = 0, num3 = 0, num4 = 0, num5 = 0;
		for (int a = 0; a < AREA_COUNT; a++) {
			if (areaInfo[a].interlude) continue;
			if (a > unlockedAreas()) { flag = flag2 = flag3 = flag4 = false; break; }
			num2 += modeSave(a, 0).bestTime;
			if (hasMode(a, 1)) num4 += modeSave(a, 1).bestTime;
			if (hasMode(a, 2)) num5 += modeSave(a, 2).bestTime;
			if (modeSave(a, 0).bestTime == 0) flag = false;
			num3 += bestFull(a);
			if (areaInfo[a].fullClear && bestFull(a) == 0) flag2 = false;
			if (hasMode(a, 1) && modeSave(a, 1).bestTime == 0) flag3 = false;
			if (hasMode(a, 2) && modeSave(a, 2).bestTime == 0) flag4 = false;
		}
		if (flag || flag2 || flag3 || flag4) {
			table.AddRow();
			JournalRow &row2 = table.AddRow().Add(jTc(journalDialog("journal_totals"), 1.f, num + 0.2f, color));
			row2.Add(flag ? jTc(journalTime(num2), 0.5f, num + 0.1f, color) : (JournalCell *)new JournalIconCell("dot"));
			row2.Add(flag2 ? jTc(journalTime(num3), 0.5f, num + 0.1f, color) : (JournalCell *)new JournalIconCell("dot"));
			if (modes >= 2) row2.Add(flag3 ? jTc(journalTime(num4), 0.5f, num + 0.1f, color) : (JournalCell *)new JournalIconCell("dot"));
			if (modes >= 3) row2.Add(flag4 ? jTc(journalTime(num5), 0.5f, num + 0.1f, color) : (JournalCell *)new JournalIconCell("dot"));
			table.AddRow();
		}
		// the IsFinal (Farewell) row: the port's asset set has no Farewell
		if (flag && flag2 && flag3 && flag4) {
			JournalTextCell *entry = (JournalTextCell *)jTc(journalTime(num2 + num3 + num4 + num5), 0.5f, num + 0.2f, color); entry->SpreadOverColumns = 1 + modes;
			table.AddRow().Add(jTc(journalDialog("journal_grandtotal"), 1.f, num + 0.3f, color)).Add(entry);
		}
	}
	void Redraw() override { table.Render(60.f, 20.f); }
};
struct JournalDeaths : JournalPage {
	JournalTable table;
	// BestDeaths, zeroed when the mode's goldenberry was collected (Goldenberries ∩ Strawberries)
	static int bestDeaths(int a, int m) { const AreaSave &s = modeSave(a, m); return (s.bestDeaths > 0 && s.nGolden > 0) ? 0 : (int)s.bestDeaths; }
	JournalDeaths(OuiJournal *j) : JournalPage(j) {
		int modes = unlockedModes();
		table.AddColumn(new JournalTextCell(journalDialog("journal_deaths"), 1.f, 0.5f, 0.7f, TextColor, 300.f));
		static const char *modeKeys[3] = {"journal_mode_normal", "journal_mode_bside", "journal_mode_cside"};
		for (int i = 0; i < modes; i++) table.AddColumn(new JournalTextCell(journalDialog(modeKeys[i]), 0.5f, 0.5f, 0.6f, TextColor, 240.f));
		bool array[3] = {true, modes >= 2, modes >= 3}; int array2[3] = {0, 0, 0};
		for (int a = 0; a < AREA_COUNT; a++) {
			if (areaInfo[a].interlude) continue;
			if (a > unlockedAreas()) { array[0] = array[1] = array[2] = false; break; }
			char key[16]; snprintf(key, sizeof key, "AREA_%d", a);
			JournalRow &row = table.AddRow(); row.Add(jTc(journalDialog(key), 1.f, 0.6f, TextColor));
			for (int m = 0; m < modes; m++) {
				if (hasMode(a, m)) {
					if (prof.extra[chapters[a].side[m] % PROF_AREAS].singleRunCompleted) { // SingleRunCompleted
						int n = bestDeaths(a, m);
						row.Add(jTc(journalDeaths(n), 0.5f, 0.5f, TextColor)); array2[m] += n;
					} else { row.Add(new JournalIconCell("dot")); array[m] = false; }
				} else row.Add(jTc("-", 0.5f, 0.5f, TextColor));
			}
		}
		if (array[0] || array[1] || array[2]) {
			table.AddRow();
			JournalRow &row2 = table.AddRow(); row2.Add(jTc(journalDialog("journal_totals"), 1.f, 0.7f, TextColor));
			for (int k = 0; k < modes; k++) row2.Add(jTc(journalDeaths(array2[k]), 0.5f, 0.6f, TextColor));
			table.AddRow();
		}
		// the IsFinal (Farewell) row: the port's asset set has no Farewell
		if (array[0] && array[1] && array[2]) {
			JournalTextCell *entry = (JournalTextCell *)jTc(journalDeaths(array2[0] + array2[1] + array2[2]), 0.5f, 0.6f, TextColor); entry->SpreadOverColumns = 3;
			table.AddRow().Add(jTc(journalDialog("journal_grandtotal"), 1.f, 0.7f, TextColor)).Add(entry);
		}
	}
	void Redraw() override { table.Render(60.f, 20.f); }
};
struct JournalGlobal : JournalPage { // OuiJournalGlobal
	JournalTable table;
	JournalGlobal(OuiJournal *j) : JournalPage(j) {
		table.AddColumn(new JournalTextCell("", 1.f, 0.5f, 1.f, TextColor, 700.f)).AddColumn(new JournalTextCell(journalDialog("stats_title"), 0.5f, 0.5f, 1.f, TextColor, 48.f, true)).AddColumn(new JournalTextCell("", 1.f, 0.5f, 0.7f, TextColor, 700.f));
		for (int v = 0; v < STAT_COUNT; v++) {
			bool pico = v == STAT_PICO_BERRIES || v == STAT_PICO_COMPLETES || v == STAT_PICO_DEATHS;
			if (prof.meta.cheatMode || testUnlockAll || ((v != STAT_GOLDBERRIES || totalHeartGems() >= 16) && (!pico || pico8OnMainMenu()))) { // CheatMode || DebugMode || (GOLDBERRIES needs 16 hearts, PICO_* need Pico8OnMainMenu)
				std::string text = std::to_string(statsLocal((Stat)v)), text2 = journalDialog((std::string("stat_") + statNames[v]).c_str()), text3;
				int num = (int)text.size() - 1, num2 = 0;
				while (num >= 0) { text3 = std::string(1, text[(size_t)num]) + ((num2 > 0 && num2 % 3 == 0) ? "," : "") + text3; num--; num2++; }
				JournalRow &row = table.AddRow();
				row.Add(new JournalTextCell(text2, 1.f, 0.5f, 0.7f, TextColor)); row.Add(nullptr); row.Add(new JournalTextCell(text3, 0.f, 0.5f, 0.8f, TextColor));
			}
		}
	}
	void Redraw() override { table.Render(60.f, 20.f); }
};
struct JournalPoem : JournalPage { // OuiJournalPoem
	struct PoemLine {
		float Index = 0, HoveringEase = 0, HoldingEase = 0; std::string Text; bool Remix = false;
		void Render() const {
			float num = 100.f + easeCubeInOut(HoveringEase) * 20.f, y = GetY(Index);
			jRect(num, y - 22.f, 810.f, 44.f, owRGBA(0xFFFFFF, 0.25f));
			float sc = 0.6f + HoldingEase * 0.4f; jSprite(jnIcon(Remix ? "heartgem1" : "heartgem0"), num + 20.f, y, 0.5f, 0.5f, sc);
			jText(Text.c_str(), num + 60.f, y, 0.f, 0.5f, 0.5f + HoldingEase * 0.1f, owRGBA(0x000000, 0.7f + HoveringEase * 0.3f));
		}
	};
	std::vector<PoemLine> lines; int index = 0; float slider = 0.f; bool dragging = false, swapping = false;
	int swapStage = 0, swapA = 0, swapB = 0; float swapT = 0.f; bool tweenActive = false; // swapRoutine / tween
	Wiggler wiggler;
	JournalPoem(OuiJournal *j) : JournalPage(j) {
		wiggler.init(0.4f, 4.f);
		float num = 0.f;
		for (int i = 0; i < PROF_POEMS && prof.poem[i]; i++) {
			std::string id = poemIds[prof.poem[i] - 1], key = "poem_" + id;
			std::string text = dialogClean(key.c_str()); for (size_t p; (p = text.find("{n}")) != std::string::npos;) text.replace(p, 3, " - ");
			PoemLine l; l.Text = text; l.Index = num; l.Remix = (prof.poem[i] - 1) % 2 == 1; // AreaData.IsPoemRemix: the id is a B-side PoemID
			lines.push_back(l); num += 1.f;
		}
	}
	static float GetY(float index) { return 120.f + 44.f * (index + 0.5f) + 4.f * index + (float)((int)index / 4) * 16.f; }
	void Redraw() override {
		jText(journalDialog("journal_poem").c_str(), 60.f, 60.f, 0.f, 0.5f, 1.f, owRGBA(0x000000, 0.6f));
		for (const PoemLine &l : lines) l.Render();
		if (!lines.empty()) jSprite(jnIcon(dragging ? "poemslider" : "poemarrow"), 50.f, GetY(slider), 0.5f, 0.5f, 1.f + 0.25f * wiggler.Value);
	}
	void Update() override;
};

// ------------------------------------------------------------------ OuiJournal
void JournalPoem::Update() {
	if (lines.empty()) return;
	if (tweenActive) { // Tween.Update (0.125 s CubeInOut)
		swapT += DT / 0.125f; float e = easeCubeInOut(fminf(swapT, 1.f));
		lines[swapB].Index = owLerp((float)swapA, (float)swapB, e); lines[swapA].Index = owLerp((float)swapB, (float)swapA, e); // poemA (now at b) a -> b, poemB (now at a) b -> a
		if (swapT >= 1.f) tweenActive = false;
	}
	if (owIn.down && index + 1 < (int)lines.size() && !swapping) {
		if (dragging) { Audio::Play("event:/ui/world_map/journal/heart_shift_down", 0.f, 0.f); swapStage = 1; swapA = index; swapB = index + 1; swapping = true; }
		else Audio::Play("event:/ui/world_map/journal/heart_roll", 0.f, 0.f);
		index++;
	} else if (owIn.up && index > 0 && !swapping) {
		if (dragging) { Audio::Play("event:/ui/world_map/journal/heart_shift_up", 0.f, 0.f); swapStage = 1; swapA = index; swapB = index - 1; swapping = true; }
		else Audio::Play("event:/ui/world_map/journal/heart_roll", 0.f, 0.f);
		index--;
	} else if (owIn.confirm) {
		Journal->PageTurningLocked = true; Audio::Play("event:/ui/world_map/journal/heart_grab", 0.f, 0.f); dragging = true; wiggler.start();
	} else if (!owIn.confirmHeld && dragging) {
		Journal->PageTurningLocked = false; Audio::Play("event:/ui/world_map/journal/heart_release", 0.f, 0.f); dragging = false; wiggler.start();
	}
	for (int i = 0; i < (int)lines.size(); i++) {
		PoemLine &l = lines[i];
		l.HoveringEase = approach(l.HoveringEase, index == i ? 1.f : 0.f, 8.f * DT);
		l.HoldingEase = approach(l.HoldingEase, (index == i && dragging) ? 1.f : 0.f, 8.f * DT);
	}
	slider = approach(slider, (float)index, 16.f * DT);
	if (swapStage == 1) { // swapRoutine: Swap(a, b) runs its first step at the end of this Update
		std::swap(prof.poem[swapA], prof.poem[swapB]); std::swap(lines[swapA], lines[swapB]); // SaveData.Poem and lines swap (the lines keep their Index, tweened below)
		swapT = 0.f; tweenActive = true; swapStage = 2;
	} else if (swapStage == 2 && !tweenActive) { swapping = false; swapStage = 0; }
	wiggler.update();
}
Coro OuiJournal::enter(Oui *from) {
	if (jnPx.sub < 0) jnPx = jnTex("px", 10, 10);
	if (dotOutline.sub < 0) { dotOutline.load("gui/dot_outline", 64, 64); dotArrow.load("gui/dotarrow_outline", 64, 64); fsCheat.load("fs/cheatmode", 0, 0); fsAssist.load("fs/assist", 0, 0); }
	ow->ShowConfirmUI = false;
	fromAreaInspect = from && from->kind == OuiChapterPanel::Kind;
	PageIndex = 0; Visible = true; px = -1920.f; turningPage = false; turningScale = 1.f; rotation = 0.f; dot = dotTarget = dotEase = leftArrowEase = rightArrowEase = 0.f;
	for (JournalPage *p : Pages) delete p;
	Pages.clear();
	Pages.push_back(new JournalCover(this)); Pages.push_back(new JournalProgress(this)); Pages.push_back(new JournalSpeedrun(this));
	Pages.push_back(new JournalDeaths(this)); Pages.push_back(new JournalPoem(this));
	statsLoad(); Pages.push_back(new JournalGlobal(this)); // Stats.MakeRequest; Stats.Has(): the local counters are always available
	int num = 0; for (JournalPage *p : Pages) p->PageIndex = num++;
	cameraStart = ow->Mountain->UntiltedCamera; cameraEnd = cameraStart;
	cameraEnd.Position = cameraEnd.Position + (-qForward(cameraStart.Rotation)) * 1.f;
	ow->Mountain->EaseCamera(ow->Mountain->Area, cameraEnd, 2.f);
	ow->Mountain->AllowUserRotation = false;
	for (float p = 0.f; p < 1.f; p += DT / 0.4f) {
		rotation = -0.025f * easeBackOut(p);
		px = -1920.f + 1920.f * easeCubeInOut(p);
		dotEase = p;
		co_await waitFrame();
	}
	dotEase = 1.f;
}
Coro OuiJournal::TurnPage(int direction) {
	turningPage = true;
	if (direction < 0) {
		PageIndex--; turningScale = -1.f; dotTarget -= 1.f;
		while ((turningScale = approach(turningScale, 1.f, DT * 8.f)) < 1.f) co_await waitFrame();
	} else {
		turningScale = 1.f; dotTarget += 1.f;
		while ((turningScale = approach(turningScale, -1.f, DT * 8.f)) > -1.f) co_await waitFrame();
		PageIndex++;
	}
	turningScale = 1.f; turningPage = false;
}
Coro OuiJournal::leave(Oui *next) {
	Audio::Play("event:/ui/world_map/journal/back", 0.f, 0.f);
	ow->Mountain->EaseCamera(ow->Mountain->Area, cameraStart, 0.4f);
	settingsSave(); // UserIO.SaveHandler(file: false, settings: true)
	co_await sub(EaseOut(0.4f));
	ow->ShowConfirmUI = true;
	for (JournalPage *p : Pages) delete p;
	Pages.clear();
	Visible = false;
	ow->Mountain->AllowUserRotation = true;
}
Coro OuiJournal::EaseOut(float duration) {
	float rotFrom = rotation;
	for (float p = 0.f; p < 1.f; p += DT / duration) {
		rotation = rotFrom * (1.f - easeBackOut(p));
		px = 0.f + -1920.f * easeCubeInOut(p);
		dotEase = 1.f - p;
		co_await waitFrame();
	}
	dotEase = 0.f;
}
void OuiJournal::update() {
	OwEntity::update();
	dot = approach(dot, dotTarget, DT * 8.f);
	leftArrowEase = approach(leftArrowEase, dotTarget > 0.f ? 1.f : 0.f, DT * 5.f) * dotEase;
	rightArrowEase = approach(rightArrowEase, dotTarget < (float)(Pages.size() - 1) ? 1.f : 0.f, DT * 5.f) * dotEase;
	if (!Focused || turningPage) return;
	Page()->Update();
	if (!PageTurningLocked) {
		if (owIn.left && PageIndex > 0) { Audio::Play(PageIndex == 1 ? "event:/ui/world_map/journal/page_cover_back" : "event:/ui/world_map/journal/page_main_back", 0.f, 0.f); addCoro(TurnPage(-1)); }
		else if (owIn.right && PageIndex < (int)Pages.size() - 1) { Audio::Play(PageIndex == 0 ? "event:/ui/world_map/journal/page_cover_forward" : "event:/ui/world_map/journal/page_main_forward", 0.f, 0.f); addCoro(TurnPage(1)); }
	}
	if (!PageTurningLocked && (owIn.journal || owIn.cancel)) Close();
}
void OuiJournal::Close() {
	if (fromAreaInspect) ow->gotoUI<OuiChapterPanel>();
	else ow->gotoUI<OuiChapterSelect>();
}
void OuiJournal::render() {
	if (Pages.empty()) return;
	float vx = px + 128.f, vy = py + 120.f;
	float num = easeCubeInOut(fmaxf(0.f, turningScale)), num2 = easeCubeInOut(fabsf(fminf(0.f, turningScale)));
	plat_tint_mode(true);
	if (testUnlockAll) guiDrawXY(fsCheat, vx + 80.f, vy + 360.f, 0xFFFFFFFFu, 1.f, 1.f, (float)M_PI / 2.f); // SaveData.CheatMode (the Start+L test shortcut)
	if (prof.assistMode) guiDrawXY(fsAssist, vx + 100.f, vy + 370.f, 0xFFFFFFFFu, 1.f, 1.f, (float)M_PI / 2.f);
	const uint32_t backColor = 0xCCCCCCFFu; // Color.Lerp(White, Black, 0.2)
	const GuiTex &edge = jnIcon("edge");
	jxf = {vx - edge.fw, vy, rotation, 1.f}; jSprite(edge, 0.f, 0.f, 0.f, 0.f, 1.f); // Draw(val - (Width, 0), origin 0, rotation): rotates around its own corner
	jxf = {vx, vy, rotation, -1.f};
	if (PageIndex > 0) jSprite(jnIcon(Pages[PageIndex - 1]->PageTexture), 0.f, 0.f, 0.f, 0.f, 1.f, backColor);
	if (turningPage) {
		jxf = {vx, vy, rotation, 1.f};
		jSprite(jnIcon(Pages[PageIndex + 1]->PageTexture), 0.f, 0.f, 0.f, 0.f, 1.f);
		Pages[PageIndex + 1]->Redraw();
	}
	if (turningPage && num2 > 0.f) { jxf = {vx, vy, rotation, -num2}; jSprite(jnIcon(Page()->PageTexture), 0.f, 0.f, 0.f, 0.f, 1.f, backColor); }
	if (num > 0.f) {
		jxf = {vx, vy, rotation, num};
		jSprite(jnIcon(Page()->PageTexture), 0.f, 0.f, 0.f, 0.f, 1.f);
		Page()->Redraw();
	}
	jxf = JournalXf();
	int count = (int)Pages.size();
	float w = dotOutline.fw, total = w * count, cx = 960.f, cy = 1040.f - 40.f * easeCubeOut(dotEase);
	for (int i = 0; i < count; i++) guiDrawXY(dotOutline, cx + (float)(int)(-total / 2.f) + w * ((float)i + 0.5f), cy, 0xFFFFFFFFu, 1.f, 1.f, 0.f, 0.25f);
	float yo = dot - floorf(dot), num4 = 1.f + (yo <= 0.5f ? yo * 2.f : 1.f - (yo - 0.5f) * 2.f) * 4.f; // Calc.YoYo(dot % 1)
	guiDrawXY(dotOutline, cx + (float)(int)(-total / 2.f) + w * (dot + 0.5f), cy, 0xFFFFFFFFu, num4, 1.f);
	guiDrawXY(dotArrow, cx + (float)(int)(-total / 2.f - 50.f), cy + 32.f * (1.f - easeCubeOut(leftArrowEase)), 0xFFFFFFFFu, -1.f, 1.f, 0.f, leftArrowEase);
	guiDrawXY(dotArrow, cx + (float)(int)(total / 2.f + 50.f), cy + 32.f * (1.f - easeCubeOut(rightArrowEase)), 0xFFFFFFFFu, 1.f, 1.f, 0.f, rightArrowEase);
	plat_tint_mode(false);
}
