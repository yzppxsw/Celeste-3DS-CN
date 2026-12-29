// fileselect.cpp - OuiFileSelect, OuiFileSelectSlot, OuiFileNaming, StrawberriesCounter, DeathsCounter, CurtainWipe (Celeste/*.cs), plus the
// FileSelect-atlas sprites they use (Monocle Sprite: AddLoop / Add / Play / Update).
// Save data is the port's Profile (profile.cpp) instead of SaveData; its fields map as: Name, Time, TotalDeaths, TotalStrawberries,
// TotalGoldenStrawberries, UnlockedAreas = mapUnlocked, per-area heart gem / cassette / completed = areaSave(map).
// OuiAssistMode lives in assistoui.cpp (included from game.cpp after levelenter.cpp: it needs the FancyText page layout); the Assist Mode / Variant Mode buttons of a slot are here.
// Not ported (nothing stands in for them):
// mid-chapter session resume (SaveData.CurrentSession / LevelEnter.Go(session, fromSaveData)), LevelEnter's chapter title card, the file load
// error overlay (loading cannot fail as a whole here), Settings.DefaultFileName (set only by a keyboard shortcut), Audio, the Japanese
// hiragana/katakana pages of OuiFileNaming.
// The chapter select that follows is in chapterselect.cpp.
#include "game_internal.h"

std::string fileTimeString(uint64_t ticks) { // Dialog.FileTime
	uint64_t ms = ticks / 10000, s = ms / 1000; ms %= 1000;
	uint64_t h = s / 3600, m = (s / 60) % 60; s %= 60;
	char b[48];
	if (h >= 1) snprintf(b, sizeof b, "%d:%02d:%02d.%03d", (int)h, (int)m, (int)s, (int)ms);
	else snprintf(b, sizeof b, "%02d:%02d.%03d", (int)m, (int)s, (int)ms);
	return b;
}
std::string dialogCleanAll(const char *key) { // every page of a dialog entry, joined with newlines (NAME_LETTERS)
	std::string k = key; for (char &c : k) c = (char)toupper((unsigned char)c);
	dialogClean(key); // loads dialog.txt
	std::string tag = "\n=" + k + "\n", out;
	size_t p = dialogFile.find(tag);
	if (p == std::string::npos) return "";
	p += tag.size();
	while (p < dialogFile.size() && dialogFile[p] != '=') {
		size_t e = dialogFile.find('\n', p); if (e == std::string::npos) e = dialogFile.size();
		std::string line = dialogFile.substr(p, e - p); p = e + 1;
		size_t b1 = line.find('|'), b2 = b1 == std::string::npos ? b1 : line.find('|', b1 + 1), b3 = b2 == std::string::npos ? b2 : line.find('|', b2 + 1);
		if (b3 == std::string::npos) continue;
		if (!out.empty()) out += '\n';
		out += line.substr(b3 + 1);
	}
	return out;
}

// ------------------------------------------------------------------ Monocle Sprite (the part the file select uses)
 // go: "" = none, otherwise a Chooser "a:4,b" (weights default 1)
// MTexture.DrawCentered for a FileSelect atlas texture
static void fsDrawCentered(const char *name, float x, float y, float alpha = 1.f) {
	static std::map<std::string, int> cache;
	auto it = cache.find(name); int s;
	if (it == cache.end()) { s = findSub((std::string("fs/") + name).c_str()); cache[name] = s; } else s = it->second;
	if (s < 0) return;
	const Sub &u = subs[s];
	drawCalls++; plat_alpha = alpha;
	plat_draw(u.page, u.x, u.y, u.w, u.h, x * HS, y * HS, u.w / 2.0f, u.h / 2.0f, 1.f, 1.f, 0);
	plat_alpha = 1.f;
}

// ------------------------------------------------------------------ StrawberriesCounter / DeathsCounter (Components of their owner: update() each frame, render at the owner's position)
int newWigglerFree(float duration, float frequency, bool startZero, bool useRaw) { // Wiggler.Create without adding it to an entity
	wigglers.emplace_back(); int i = (int)wigglers.size() - 1; wigglers[i].init(duration, frequency); wigglers[i].StartZero = startZero; wigglers[i].useRaw = useRaw; return i;
}
 // StrawberriesCounter.FlashColor

// ------------------------------------------------------------------ CurtainWipe (AreaData 0's wipe)

// ------------------------------------------------------------------ OuiFileSelect / OuiFileSelectSlot
 // OuiAssistMode::Kind (assistoui.cpp)
 // Overworld.Goto<OuiAssistMode>().FileSlot = slot (assistoui.cpp)

// ------------------------------------------------------------------ OuiFileNaming (English: the Japanese kana pages are not ported)

// OuiChapterSelect, OuiChapterSelectIcon, OuiChapterPanel, OuiJournal (bridge): chapterselect.cpp

// ------------------------------------------------------------------ implementations
static int profileSlotState(int slot, Profile *out) { // 0 no file, 1 a valid file, 2 a file that fails the load checks (corrupted)
	size_t n = 0; uint8_t *d = plat_save_read(slot, &n);
	if (!d) { if (plat_save_exists(slot)) { profBadSet(slot, true); return 2; } profBadSet(slot, false); return 0; } // a file that cannot be read is corrupted, not empty
	static Profile p; // not a local: 12 KB, the main thread stack is 32 KB (see kProfDefault)
	bool ok = profileParse(d, n, p);
	free(d);
	profBadSet(slot, !ok);
	if (!ok) return 2;
	if (out) *out = p;
	return 1;
}
bool FsSlot::highlighted() const { return fileSelect->SlotIndex == FileSlot; }
bool FsSlot::selected() const { return fileSelect->SlotSelected && highlighted(); }

OuiFileSelect::~OuiFileSelect() { for (FsSlot *s : Slots) delete s; }
Coro OuiFileSelect::loadSlots() { // LoadThread: if (UserIO.Open(Read)) { UserIO.Load for the three files; loadedSuccess = true } Loaded = true
#ifdef CELESTE_DEBUG
	double all0 = plat_prof_us(), openMs = 0, readMs[3] = {0, 0, 0}, initMs[3] = {0, 0, 0};
#endif
	loadedSuccess = plat_save_open();
#ifdef CELESTE_DEBUG
	openMs = (plat_prof_us() - all0) / 1000.0;
#endif
	for (int i = 0; i < 3; i++) {
		FsSlot *slot = new FsSlot(i, this);
#ifdef CELESTE_DEBUG
		double t0 = plat_prof_us();
#endif
		static Profile p; int st = loadedSuccess ? profileSlotState(i, &p) : 0; // static: a 12 KB local plus the inlined profileSlotState one was a 24 KB frame
#ifdef CELESTE_DEBUG
		double t1 = plat_prof_us(); readMs[i] = (t1 - t0) / 1000.0;
#endif
		if (st == 0) slot->initCorrupted(false); // Open failed: the original leaves Slots[] unset (its Continue Without Saving path would dereference them); here they are empty slots
		else if (st == 1) slot->initData(p);
		else slot->initCorrupted(true);
#ifdef CELESTE_DEBUG
		initMs[i] = (plat_prof_us() - t1) / 1000.0;
#endif
		Slots[i] = slot;
		if (i < 2) co_await waitFrame();
	}
#ifdef CELESTE_DEBUG
	plat_log("file: loadSlots %.1f ms (open %.1f; read %.1f/%.1f/%.1f; init %.1f/%.1f/%.1f)\n", (plat_prof_us() - all0) / 1000.0, openMs,
	         readMs[0], readMs[1], readMs[2], initMs[0], initMs[1], initMs[2]);
#endif
	Loaded = true;
}
   // fileerror.cpp (included after overworld.cpp)
Coro OuiFileSelect::enter(Oui *from) {
	SlotSelected = false;
	if (!Loaded) {
		for (int i = 0; i < 3; i++) if (Slots[i]) { Slots[i]->deleteOnRemove = true; ow->removeEntity(Slots[i]); Slots[i] = nullptr; }
		plat_slot_timer(true);
		co_await sub(loadSlots());
		plat_warm_shared_pages();
		// Include the slot reads in the transition instead of waiting another half second.
		float elapsed = plat_slot_timer(false);
		while (elapsed < 0.5f) { elapsed += DT; co_await waitFrame(); }
		for (int j = 0; j < 3; j++) if (Slots[j]) ow->addEntity(Slots[j]);
		if (!loadedSuccess) {
			fileErrorLoadFailed(); // new FileErrorOverlay(FileErrorOverlay.Error.Load)
			while (fileErrorOpen()) co_await waitFrame(); // the scene is frozen while it is open (game.cpp), so this resumes once it closed
			if (!fileErrorLoadIgnored()) { ow->gotoUI<OuiMainMenu>(); co_return; } // !error.Ignore: Overworld.Goto<OuiMainMenu>(); yield break
		}
	} else if (!(from && (from->kind == OuiFileNaming::Kind || from->kind == OUI_ASSISTMODE_KIND))) {
		co_await waitSeconds(0.2f);
	}
	HasSlots = false;
	for (int k = 0; k < 3; k++) if (Slots[k]->Exists) HasSlots = true;
	Audio::Play("event:/ui/main/whoosh_savefile_in", 0.f, 0.f); // Audio.Play
	if (from && (from->kind == OuiFileNaming::Kind || from->kind == OUI_ASSISTMODE_KIND)) {
		if (!SlotSelected) SelectSlot(false);
	} else if (!HasSlots) {
		SlotIndex = 0;
		Slots[SlotIndex]->px = Slots[SlotIndex]->HiddenX(1); Slots[SlotIndex]->py = Slots[SlotIndex]->SelectedY();
		SelectSlot(true);
	} else if (!SlotSelected) {
		Audio::PlayDelayed("event:/ui/main/savefile_rollover_first", 0.4f, 0.f, 0.f); // Alarm 0.4 s
		for (int i2 = 0; i2 < 3; i2++) {
			Slots[i2]->px = Slots[i2]->HiddenX(1); Slots[i2]->py = Slots[i2]->IdleY();
			Slots[i2]->Show();
			co_await waitSeconds(0.02f);
		}
	}
}
Coro OuiFileSelect::leave(Oui *next) {
	Audio::Play("event:/ui/main/whoosh_savefile_out", 0.f, 0.f); // Audio.Play
	int slideTo = 1;
	if (next == nullptr || next->kind == OuiChapterSelect::Kind || next->kind == OuiFileNaming::Kind || next->kind == OUI_ASSISTMODE_KIND) slideTo = -1;
	for (int i = 0; i < 3; i++) {
		if (next && next->kind == OuiFileNaming::Kind && SlotIndex == i) Slots[i]->MoveTo(Slots[i]->IdleX(), Slots[0]->IdleY());
		else if (next && next->kind == OUI_ASSISTMODE_KIND && SlotIndex == i) Slots[i]->MoveTo(Slots[i]->IdleX(), -400.f);
		else Slots[i]->Hide(slideTo, 0);
		co_await waitSeconds(0.02f);
	}
}
void OuiFileSelect::UnselectHighlighted() {
	SlotSelected = false;
	Slots[SlotIndex]->Unselect();
	for (int i = 0; i < 3; i++) if (SlotIndex != i) Slots[i]->Show();
}
void OuiFileSelect::SelectSlot(bool reset) {
	if (!Slots[SlotIndex]->Exists && reset) { Slots[SlotIndex]->Name = dialogClean("FILE_DEFAULT"); /* Settings.DefaultFileName: not ported */ Slots[SlotIndex]->AssistModeEnabled = false; Slots[SlotIndex]->VariantModeEnabled = false; }
	SlotSelected = true;
	Slots[SlotIndex]->Select(reset);
	for (int i = 0; i < 3; i++) if (SlotIndex != i) Slots[i]->Hide(0, i >= SlotIndex ? 1 : -1);
}
void OuiFileSelect::update() {
	OwEntity::update();
	if (!Focused) return;
	if (!SlotSelected) {
		if (owIn.up && SlotIndex > 0) { Audio::Play("event:/ui/main/savefile_rollover_up", 0.f, 0.f); SlotIndex--; }
		else if (owIn.down && SlotIndex < 2) { Audio::Play("event:/ui/main/savefile_rollover_down", 0.f, 0.f); SlotIndex++; }
		else if (owIn.confirm) { Audio::Play("event:/ui/main/button_select", 0.f, 0.f); Audio::Play("event:/ui/main/whoosh_savefile_out", 0.f, 0.f); SelectSlot(true); }
		else if (owIn.cancel) { Audio::Play("event:/ui/main/button_back", 0.f, 0.f); ow->gotoUI<OuiMainMenu>(); }
	} else if (owIn.cancel && !HasSlots && !Slots[SlotIndex]->StartingGame) {
		Audio::Play("event:/ui/main/button_back", 0.f, 0.f); ow->gotoUI<OuiMainMenu>();
	}
}

// ---- OuiFileSelectSlot actions
void FsSlot::OnContinueSelected() {
	StartingGame = true;
	Audio::Play("event:/ui/main/savefile_begin", 0.f, 0.f);
	profileLoad(FileSlot); // SaveData.Start(SaveData, FileSlot)
	prof.assistMode = AssistModeEnabled; prof.variantMode = VariantModeEnabled; assistModeChecks(); saveDirtyMark(); // SaveData.Instance.AssistMode / VariantMode = the slot's choice; AssistModeChecks()
	{ ResumeSnap rs; // SaveData.CurrentSession.InArea: LevelEnter.Go(CurrentSession, fromSaveData: true)
	  if (resumeRead(FileSlot, rs)) {
		pendingResume = rs; hasPendingResume = true; int c = chapterOfMap(rs.mapIdx), sd = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[c].side[s2] == rs.mapIdx) sd = s2;
		fileSelect->ow->Maddy->Disabled = true; fileSelect->ow->ShowInputUI = false;
		addCoro(EnterResumeRoutine(c, sd)); return;
	  } }
	if (data.area[0].completed) { // Areas[0].Modes[0].Completed (|| CheatMode)
		// CurrentSession.ShouldAdvance: LastArea.ID = UnlockedAreas; CurrentSession = null
		ow->gotoUI<OuiChapterSelect>();
	} else {
		// Audio.SetMusic(null); Audio.SetAmbience(null)
		EnterFirstArea();
	}
}
void FsSlot::OnNewGameSelected() {
	// Audio.SetMusic(null) / SetAmbience(null)
	Audio::Play("event:/ui/main/savefile_begin", 0.f, 0.f);
	profileReset(); profSlot = FileSlot; profLoaded = true; // SaveData.Start(new SaveData { Name, AssistMode, VariantMode }, FileSlot)
	snprintf(prof.name, sizeof prof.name, "%.15s", Name.c_str());
	prof.assistMode = AssistModeEnabled; prof.variantMode = VariantModeEnabled; assistModeChecks();
	profileSave();
	StartingGame = true;
	EnterFirstArea();
}
void FsSlot::EnterFirstArea() {
	fileSelect->ow->Maddy->Disabled = true;
	fileSelect->ow->ShowInputUI = false;
	addCoro(EnterFirstAreaRoutine());
}
Coro FsSlot::EnterResumeRoutine(int chapter, int side) {
	if (chapter >= 0 && chapter < chapterCount && side >= 0 && side < 3) {
		const int idx = chapters[chapter].side[side];
		if (idx >= 0 && idx < 27) {
			prepareAmbience(idx);
			plat_prepare_chapter(chapter, mapNames[idx]);
		}
	}
	Overworld *overworld = fileSelect->ow;
	co_await sub(fileSelect->leave(nullptr));
	co_await waitSeconds(0.3f);
	overworld->addWipe(new CurtainWipe(false));
	co_await waitSeconds(0.5f);
	overworld->pendingChapter = chapter; overworld->pendingSide = side; overworld->pendingMode = PENDING_START_CHAPTER;
}
Coro FsSlot::EnterFirstAreaRoutine() {
	prepareAmbience(0);
	plat_prepare_chapter(0, mapNames[0]);
	Overworld *overworld = fileSelect->ow;
	co_await sub(fileSelect->leave(nullptr));
	{ float d = overworld->Mountain->EaseCamera(0, areaViews[0].idle); co_await waitSeconds(d); } // yield return EaseCamera(..): waits its duration
	co_await waitSeconds(0.3f);
	overworld->Mountain->EaseCamera(0, areaViews[0].zoom, 1.f);
	co_await waitSeconds(0.4f);
	overworld->addWipe(new CurtainWipe(false)); // AreaData.Areas[0].Wipe(overworld, false, null)
	co_await waitSeconds(0.5f);
	overworld->pendingMode = PENDING_START_PROLOGUE; // LevelEnter.Go(new Session(new AreaKey(0)), fromSaveData: false)
}
// INTENTIONAL DEVIATION (Henrique): the file name is typed with the 3DS system software keyboard (touch, bottom screen) instead of OuiFileNaming's letter grid.
// Max 15 characters, not empty, pre-filled with the current name; Cancel leaves the slot unchanged. The OuiFileNaming screen below is kept but no longer entered.
void FsSlot::OnRenameSelected() {
	std::string cur = Name == dialogClean("FILE_DEFAULT") ? std::string() : Name; // (|| Name == Settings.DefaultFileName): start from an empty box
	char buf[64] = {};
	if (plat_text_input(dialogClean("file_rename").c_str(), cur.c_str(), buf, 15)) {
		Name = std::string(buf).substr(0, 15);
		Audio::Play("event:/ui/main/savefile_rename_start", 0.f, 0.f);
	}
}

void FsSlot::update() {
	inputDelay -= DT;
	Ticket().update(); Card().update();
	if (selected() && fileSelect->selected() && fileSelect->Focused && !StartingGame && tween < 0 && inputDelay <= 0.f && !StartingGame) {
		if (deleting) {
			if (owIn.cancel) { deleting = false; wigglers[wiggler].start(); Audio::Play("event:/ui/main/button_back", 0.f, 0.f); }
			else if (owIn.up && deleteIndex > 0) { deleteIndex = 0; wigglers[wiggler].start(); Audio::Play("event:/ui/main/rollover_up", 0.f, 0.f); }
			else if (owIn.down && deleteIndex < 1) { deleteIndex = 1; wigglers[wiggler].start(); Audio::Play("event:/ui/main/rollover_down", 0.f, 0.f); }
			else if (owIn.confirm) {
				if (deleteIndex == 1) { deleting = false; wigglers[wiggler].start(); Audio::Play("event:/ui/main/button_back", 0.f, 0.f); }
				else { // SaveData.TryDelete(FileSlot): removing the file cannot fail here
					profileDelete(FileSlot);
					Exists = false; Corrupted = false; deleting = false; deletingEase = 0.f;
					fileSelect->UnselectHighlighted();
					Audio::Play("event:/ui/main/savefile_delete", 0.f, 0.f);
					if (!settings.DisableFlashes) screenFlash = 1.f;
					CreateButtons();
				}
			}
		} else if (owIn.cancel) {
			if (fileSelect->HasSlots) { fileSelect->UnselectHighlighted(); Audio::Play("event:/ui/main/whoosh_savefile_in", 0.f, 0.f); Audio::Play("event:/ui/main/button_back", 0.f, 0.f); }
		} else if (owIn.up && buttonIndex > 0) { buttonIndex--; wigglers[wiggler].start(); Audio::Play("event:/ui/main/rollover_up", 0.f, 0.f); }
		else if (owIn.down && buttonIndex < (int)buttons.size() - 1) { buttonIndex++; wigglers[wiggler].start(); Audio::Play("event:/ui/main/rollover_down", 0.f, 0.f); }
		else if (owIn.confirm) buttons[buttonIndex].Action();
	}
	if (highlightEaseDelay <= 0.f) highlightEase = approach(highlightEase, (highlighted() && (Exists || !selected())) ? 1.f : 0.f, DT * 4.f);
	else highlightEaseDelay -= DT;
	depth = highlighted() ? -10 : 0;
	if (Renaming || Assisting) selectedEase = approach(selectedEase, 0.f, DT * 4.f);
	deletingEase = approach(deletingEase, deleting ? 1.f : 0.f, DT * 4.f);
	failedToDeleteEase = approach(failedToDeleteEase, failedToDeleteTimer > 0.f ? 1.f : 0.f, DT * 4.f);
	failedToDeleteTimer -= DT;
	screenFlash = approach(screenFlash, 0.f, DT * 4.f);
	OwEntity::update(); // base.Update: the wiggler, the tween (the portrait Sprite is a component too)
	portraitSprite.update();
}

void FsSlot::render() {
	float num = easeCubeInOut(highlightEase);
	float num2 = wigglers[wiggler].Value * 8.f;
	if (selectedEase > 0.f) {
		float vx = px, vy = py + (-150.f + 350.f * selectedEase);
		float lineHeight = activeLineHeight();
		for (size_t i = 0; i < buttons.size(); i++) {
			Button &button = buttons[i];
			float v2x = (buttonIndex == (int)i && !deleting) ? num2 : 0.f;
			uint32_t color = SelectionColor(buttonIndex == (int)i && !deleting);
			activeDraw(button.Label.c_str(), vx + v2x, vy, 0.5f, 0.f, button.Scale, color, 2.f, 0x000000FFu);
			vy += lineHeight * button.Scale + 15.f;
		}
	}
	float v3x = px + num * 360.f, v3y = py;
	Ticket().render(v3x, v3y);
	if (highlightEase > 0.f && Exists && !Corrupted) {
		int num3 = -280, num4 = 600;
		for (size_t j = 0; j < Cassettes.size(); j++) {
			fsDrawCentered(Cassettes[j] ? "cassette" : "dot", v3x + (float)num3 + ((float)j + 0.5f) * 75.f, v3y - 75.f);
			const std::array<bool, 3> &array = HeartGems[j];
			int num5 = 0; for (bool b : array) if (b) num5++;
			float v4x = v3x + (float)num3 + ((float)j + 0.5f) * 75.f, v4y = v3y - 12.f;
			if (num5 == 0) { fsDrawCentered("dot", v4x, v4y); continue; }
			v4y -= (float)(num5 - 1) * 0.5f * 14.f;
			int num6 = 0;
			for (int l = 0; l < 3; l++) if (array[l]) { char nm[16]; snprintf(nm, sizeof nm, "heartgem%d", l); fsDrawCentered(nm, v4x, v4y + (float)(num6 * 14)); num6++; }
		}
		Deaths->render(v3x + (float)num3, v3y + 68.f);
		activeDraw(Time.c_str(), v3x + (float)(num3 + num4), v3y + 68.f, 1.f, 0.5f, timeScale, owRGBA(0x000000, 0.6f));
	} else if (Corrupted) {
		activeDraw(dialogClean("file_corrupted").c_str(), v3x, v3y, 0.5f, 0.5f, 1.f, owRGBA(0x000000, 0.8f));
	} else if (!Exists) {
		activeDraw(dialogClean("file_newgame").c_str(), v3x, v3y, 0.5f, 0.5f, 1.f, owRGBA(0x000000, 0.8f));
	}
	float v5x = px - num * 360.f, v5y = py;
	int num7 = 64, num8 = 16;
	float num9 = cardWidth() - (float)(num7 * 2) - 200.f - (float)num8;
	float num10 = (0.f - cardWidth()) / 2.f + (float)num7 + 200.f + (float)num8 + num9 / 2.f;
	float num11 = Exists ? 1.f : newgameFade;
	if (!Corrupted) {
		if (newgameFade > 0.f || Exists) { // the "assist" / "variants" stamps (the "cheatmode" stamp: SaveData.CheatMode is not ported)
			if (AssistModeEnabled) fsDrawCentered("assist", v5x, v5y, num11);
			else if (VariantModeEnabled) fsDrawCentered("variants", v5x, v5y, num11);
		}
	}
	Card().render(v5x, v5y);
	if (!Corrupted) {
		if (Exists) {
			if (data.totalBerries >= 175) fsDrawCentered("strawberry", v5x, v5y, num11);
			if (chapterCompleted(7)) fsDrawCentered("flag", v5x, v5y, num11);         // Areas[7].Modes[0].Completed
			if (totalCassettes() >= 8) fsDrawCentered("cassettes", v5x, v5y, num11);
			if (totalHearts() >= 16) fsDrawCentered("heart", v5x, v5y, num11);
			if (data.totalGolden >= 25) fsDrawCentered("goldberry", v5x, v5y, num11);
			if (totalHearts() >= 24) fsDrawCentered("goldheart", v5x, v5y, num11);
			// Areas[10] (Farewell) completed: "farewell" - the Farewell chapter is out of scope for this asset set
		}
		if (Exists || Renaming || newgameFade > 0.f) {
			float prx = v5x + (0.f - cardWidth()) / 2.f + (float)num7 + 100.f, pry = v5y;
			portraitSprite.render(prx, pry, num11, 1.f); // Portrait.Scale = 200 / size is baked into the packed frames
			fsDrawCentered(!Golden() ? "portraitOverlay" : "portraitOverlayGold", prx, pry, num11);
			float v6x = v5x + num10, v6y = v5y + (float)(-32 + (!Exists ? 64 : 0));
			float mw, mh; activeMeasure(Name.c_str(), mw, mh);
			float num12 = fminf(1.f, 440.f / mw);
			activeDraw(Name.c_str(), v6x, v6y, 0.5f, 1.f, num12, owRGBA(0x000000, 0.8f * num11));
			if (Renaming && fmodf(ow->TimeActive, 0.6f) > 0.3f) activeDraw("|", v6x + mw * num12 * 0.5f, v6y, 0.f, 1.f, num12, owRGBA(0x000000, 0.8f * num11));
		}
		if (Exists) {
			if (FurthestArea < 11) { char key[16]; snprintf(key, sizeof key, "AREA_%d", FurthestArea); activeDraw(dialogClean(key).c_str(), v5x + num10, v5y - 10.f, 0.5f, 0.5f, 0.8f, owRGBA(0x000000, 0.6f)); }
			Strawberries->render(v5x + num10, v5y + 55.f);
		}
	} else {
		activeDraw(dialogClean("file_failedtoload").c_str(), v5x, v5y, 0.5f, 0.5f, 1.f, owRGBA(0x000000, 0.8f));
	}
	if (deletingEase > 0.f) {
		float num13 = easeCubeOut(deletingEase);
		float cx = 960.f, cy = 540.f, lineHeight2 = activeLineHeight();
		rect(-10 * HS, -10 * HS, 1940 * HS, 1100 * HS, owRGBA(0x000000, num13 * 0.9f));
		activeDraw(dialogClean("file_delete_really").c_str(), cx, cy + (-16.f - 64.f * (1.f - num13)), 0.5f, 1.f, 1.f, owRGBA(0xFFFFFF, num13));
		activeDraw(dialogClean("file_delete_yes").c_str(), cx + ((deleting && deleteIndex == 0) ? num2 : 0.f) * 1.2f * num13, cy + 16.f + 64.f * (1.f - num13), 0.5f, 0.f, 0.8f,
		           deleting ? SelectionColor(deleteIndex == 0) : 0x808080FFu, 2.f, owRGBA(0x000000, num13));
		activeDraw(dialogClean("file_delete_no").c_str(), cx + ((deleting && deleteIndex == 1) ? num2 : 0.f) * 1.2f * num13, cy + 16.f + lineHeight2 + 64.f * (1.f - num13), 0.5f, 0.f, 0.8f,
		           deleting ? SelectionColor(deleteIndex == 1) : 0x808080FFu, 2.f, owRGBA(0x000000, num13));
		if (failedToDeleteEase > 0.f) {
			float v8x = 960.f, v8y = 980.f - 100.f * deletingEase, scale = 0.8f;
			if (failedToDeleteEase < 1.f && failedToDeleteTimer > 0.f) {
				v8x += (float)(-5 + (int)owRandFloat(10.f)); v8y += (float)(-5 + (int)owRandFloat(10.f));
				scale = 0.8f + 0.2f * (1.f - failedToDeleteEase);
			}
			activeDraw(dialogClean("file_delete_failed").c_str(), v8x, v8y, 0.5f, 0.f, scale, owRGBA(0xDB7093, deletingEase), 2.f, owRGBA(0x000000, deletingEase));
		}
	}
	if (screenFlash > 0.f) rect(-10 * HS, -10 * HS, 1940 * HS, 1100 * HS, owRGBA(0xFFFFFF, easeCubeOut(screenFlash)));
}

// ---- OuiFileNaming
void OuiFileNaming::Finish() {
	if ((int)Name().size() >= 1) {
		// the controller shortcut that makes the name the default (Settings.DefaultFileName) is not ported
		Focused = false;
		ow->gotoUI<OuiFileSelect>();
	}
}
void OuiFileNaming::Cancel() {
	FileSlot->Name = StartingName;
	Focused = false;
	ow->gotoUI<OuiFileSelect>();
}
void OuiFileNaming::update() {
	OwEntity::update();
	if (selected() && Focused) {
		// Ctrl+S (ResetDefaultName) and the Japanese kana swap are keyboard / language specific: not ported
		if (owIn.right && (optionsIndex < 3 || !selectingOptions) && (Name().size() > 0 || !selectingOptions)) {
			if (selectingOptions) optionsIndex = optionsIndex + 1 < 3 ? optionsIndex + 1 : 3;
			else { do { index = (index + 1) % (int)letters[line].size(); } while (letters[line][index] == ' '); }
			wigglers[wiggler].start();
		} else if (owIn.left && (optionsIndex > 0 || !selectingOptions)) {
			if (selectingOptions) optionsIndex = optionsIndex - 1 > 0 ? optionsIndex - 1 : 0;
			else { do { index = (index + (int)letters[line].size() - 1) % (int)letters[line].size(); } while (letters[line][index] == ' '); }
			wigglers[wiggler].start();
		} else if (owIn.down && !selectingOptions) {
			int num = line + 1;
			while (true) {
				if (num >= (int)letters.size()) { selectingOptions = true; break; }
				if (index < (int)letters[num].size() && letters[num][index] != ' ') { line = num; break; }
				num++;
			}
			if (selectingOptions) {
				float num2 = (float)index * widestLetter, num3 = boxWidth - boxPadding * 2.f;
				if (Name().size() == 0 || num2 < cancelWidth + (num3 - cancelWidth - beginWidth - backspaceWidth - spaceWidth - widestLetter * 3.f) / 2.f) optionsIndex = 0;
				else if (num2 < num3 - beginWidth - backspaceWidth - widestLetter * 2.f) optionsIndex = 1;
				else if (num2 < num3 - beginWidth - widestLetter) optionsIndex = 2;
				else optionsIndex = 3;
			}
			wigglers[wiggler].start();
		} else if ((owIn.up || (selectingOptions && Name().size() <= 0 && optionsIndex > 0)) && (line > 0 || selectingOptions)) {
			if (selectingOptions) {
				line = (int)letters.size();
				selectingOptions = false;
				float num4 = boxWidth - boxPadding * 2.f;
				if (optionsIndex == 0) index = (int)(cancelWidth / 2.f / widestLetter);
				else if (optionsIndex == 1) index = (int)((num4 - beginWidth - backspaceWidth - spaceWidth / 2.f - widestLetter * 2.f) / widestLetter);
				else if (optionsIndex == 2) index = (int)((num4 - beginWidth - backspaceWidth / 2.f - widestLetter) / widestLetter);
				else if (optionsIndex == 3) index = (int)((num4 - beginWidth / 2.f) / widestLetter);
			}
			line--;
			while (line > 0 && (index >= (int)letters[line].size() || letters[line][index] == ' ')) line--;
			while (index >= (int)letters[line].size() || letters[line][index] == ' ') index--;
			wigglers[wiggler].start();
		} else if (owIn.confirm) {
			if (selectingOptions) {
				if (optionsIndex == 0) Cancel();
				else if (optionsIndex == 1 && Name().size() > 0) Space();
				else if (optionsIndex == 2) Backspace();
				else if (optionsIndex == 3) Finish();
			} else if ((int)Name().size() < MaxNameLength()) { Name() += letters[line][index]; wigglers[wiggler].start(); }
			// else Audio button_invalid
		} else if (owIn.cancel) {
			if (Name().size() > 0) Backspace(); else Cancel();
		} else if (owIn.pause) Finish();
	}
	pressedTimer -= DT;
	timer += DT;
	if (wigglers[wiggler].Active) wigglers[wiggler].update();
}
void OuiFileNaming::render() {
	rect(-10 * HS, -10 * HS, 1940 * HS, 1100 * HS, owRGBA(0x000000, 0.8f * ease));
	float vx = boxTopLeftX() + boxPadding, vy = boxTopLeftY() + boxPadding;
	int num = 0;
	for (auto &text : letters) {
		for (size_t j = 0; j < text.size(); j++) {
			bool flag = num == line && (int)j == index && !selectingOptions;
			float scale = flag ? 1.2f : 1.f;
			float v2x = vx + widestLetter / 2.f, v2y = vy + lineHeight / 2.f;
			if (flag) v2y += wigglers[wiggler].Value * 8.f;
			char s[2] = {text[j], 0};
			DrawOptionText(s, v2x, v2y, 0.5f, 0.5f, scale, flag);
			vx += widestLetter;
		}
		vx = boxTopLeftX() + boxPadding;
		vy += lineHeight + lineSpacing;
		num++;
	}
	float num2 = wigglers[wiggler].Value * 8.f;
	vy = boxTopLeftY() + boxHeight - lineHeight - boxPadding;
	rect(vx * HS, (vy - boxPadding * 0.5f) * HS, (boxWidth - boxPadding * 2.f) * HS, 4.f * HS, 0xFFFFFFFFu);
	DrawOptionText(cancelS, vx, vy + lineHeight + ((selectingOptions && optionsIndex == 0) ? num2 : 0.f), 0.f, 1.f, optionsScale, selectingOptions && optionsIndex == 0);
	vx = boxTopLeftX() + boxWidth - backspaceWidth - widestLetter - spaceWidth - widestLetter - beginWidth - boxPadding;
	DrawOptionText(spaceS, vx, vy + lineHeight + ((selectingOptions && optionsIndex == 1) ? num2 : 0.f), 0.f, 1.f, optionsScale, selectingOptions && optionsIndex == 1, Name().size() == 0 || !Focused);
	vx += spaceWidth + widestLetter;
	DrawOptionText(backspaceS, vx, vy + lineHeight + ((selectingOptions && optionsIndex == 2) ? num2 : 0.f), 0.f, 1.f, optionsScale, selectingOptions && optionsIndex == 2, Name().size() <= 0 || !Focused);
	vx += backspaceWidth + widestLetter;
	DrawOptionText(acceptS, vx, vy + lineHeight + ((selectingOptions && optionsIndex == 3) ? num2 : 0.f), 0.f, 1.f, optionsScale * 1.25f, selectingOptions && optionsIndex == 3, Name().size() < 1 || !Focused);
}
