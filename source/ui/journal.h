// journal.h - declarations from ui/journal.cpp that other modules use.
#pragma once

extern std::map<std::string, GuiTex> jnIcons;
std::string journalDeaths(int deaths);
struct OuiJournal;
struct JournalPage {
	static constexpr float TextScale = 0.5f;
	int PageIndex = 0; const char *PageTexture = "page"; OuiJournal *Journal;
	uint32_t TextColor = 0x00000099; // Color.Black * 0.6f
	JournalPage(OuiJournal *j) : Journal(j) {}
	virtual ~JournalPage() {}
	virtual void Redraw() {} // draws the page content through jxf
	virtual void Update() {}
};
struct OuiJournal : Oui {
	static const int Kind = 8;
	bool PageTurningLocked = false;
	std::vector<JournalPage *> Pages; int PageIndex = 0;
	bool turningPage = false; float turningScale = 1.f, rotation = 0.f, dot = 0.f, dotTarget = 0.f, dotEase = 0.f, leftArrowEase = 0.f, rightArrowEase = 0.f;
	bool fromAreaInspect = false;
	MountainCamera cameraStart, cameraEnd;
	GuiTex dotOutline, dotArrow, fsCheat, fsAssist;
	OuiJournal() { kind = Kind; }
	~OuiJournal() { for (JournalPage *p : Pages) delete p; }
	JournalPage *Page() { return Pages[PageIndex]; }
	Coro enter(Oui *from) override;
	Coro leave(Oui *next) override;
	Coro TurnPage(int direction);
	Coro EaseOut(float duration);
	void update() override;
	void Close();
	void render() override;
};
