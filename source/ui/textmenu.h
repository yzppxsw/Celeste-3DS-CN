// textmenu.h - declarations from ui/textmenu.cpp that other modules use.
#pragma once

void activeDrawEdge(const char *s, float x, float y, float jx, float jy, float scale, uint32_t rgba, float edgeDepth, uint32_t edgeRgba, float stroke, uint32_t strokeRgba);
struct TextMenu : OwEntity {
	enum { OneColumn, TwoColumn };
	struct Item {
		bool Selectable = false, Visible = true, Disabled = false, IncludeWidthInMeasurement = true, AboveAll = false;
		TextMenu *Container = nullptr; int SelectWiggler = -1, ValueWiggler = -1;
		std::function<void()> OnEnter, OnLeave, OnPressed, OnAltPressed, OnUpdate;
		virtual ~Item() {}
		bool Hoverable() const { return Selectable && Visible && !Disabled; }
		float Width() { return LeftWidth() + RightWidth(); }
		Item *Enter(std::function<void()> f) { OnEnter = f; return this; }
		Item *Leave(std::function<void()> f) { OnLeave = f; return this; }
		Item *Pressed(std::function<void()> f) { OnPressed = f; return this; }
		Item *AltPressed(std::function<void()> f) { OnAltPressed = f; return this; }
		virtual void ConfirmPressed() {}
		virtual void LeftPressed() {}
		virtual void RightPressed() {}
		virtual void Added() {}
		virtual void Update() {}
		virtual float LeftWidth() { return 0.f; }
		virtual float RightWidth() { return 0.f; }
		virtual float Height() { return 0.f; }
		virtual void Render(float x, float y, bool highlighted) {}
		float alpha() const { return Container->Alpha; }
	};
	struct Header : Item {
		std::string Title;
		Header(const std::string &title): Title(title) { Selectable = false; IncludeWidthInMeasurement = false; }
		float LeftWidth() override { float w, h; activeMeasure(Title.c_str(), w, h); return w * 2.f; }
		float Height() override { return activeLineHeight() * 2.f; }
		void Render(float x, float y, bool) override {
			float a = alpha();
			activeDrawEdge(Title.c_str(), x + Container->Width * 0.5f, y, 0.5f, 0.5f, 2.f, owRGBA(0x808080, a), 4.f, owRGBA(0x483D8B, a), 2.f, owRGBA(0x000000, a * a * a));
		}
	};
	struct SubHeader : Item {
		std::string Title; bool TopPadding;
		SubHeader(const std::string &title, bool topPadding = true): Title(title), TopPadding(topPadding) { Selectable = false; }
		float LeftWidth() override { float w, h; activeMeasure(Title.c_str(), w, h); return w * 0.6f; }
		float Height() override { return (Title.size() > 0 ? activeLineHeight() * 0.6f : 0.f) + (TopPadding ? 48.f : 0.f); }
		void Render(float x, float y, bool) override {
			if (Title.size() == 0) return;
			float a = alpha(); int num = TopPadding ? 32 : 0;
			float px = x + (Container->InnerContent == TwoColumn ? 0.f : Container->Width * 0.5f), py = y + (float)num;
			activeDraw(Title.c_str(), px, py, Container->InnerContent == TwoColumn ? 0.f : 0.5f, 0.5f, 0.6f, owRGBA(0x808080, a), 2.f, owRGBA(0x000000, a * a * a));
		}
	};
	struct Option : Item { // Option<T> with int values (Slider, OnOff)
		std::string Label; int Index = 0, PreviousIndex = 0; std::function<void(int)> OnValueChange;
		std::vector<std::pair<std::string, int>> Values; float sine = 0; int lastDir = 0;
		Option(const std::string &label): Label(label) { Selectable = true; }
		Option *Add(const std::string &label, int value, bool selected = false) {
			Values.push_back({label, value});
			if (selected) PreviousIndex = Index = (int)Values.size() - 1;
			return this;
		}
		Option *Change(std::function<void(int)> f) { OnValueChange = f; return this; }
		void Added() override { Container->InnerContent = TwoColumn; }
		void change(int dir) { PreviousIndex = Index; Index += dir; lastDir = dir; wigglers[ValueWiggler].start(); Container->layoutDirty = true; if (OnValueChange) OnValueChange(Values[Index].second); }
		void LeftPressed() override { if (Index > 0) { /* Audio button_toggle_off */ change(-1); } }
		void RightPressed() override { if (Index < (int)Values.size() - 1) { /* Audio button_toggle_on */ change(1); } }
		void ConfirmPressed() override {
			if (Values.size() == 2) {
				PreviousIndex = Index; Index = 1 - Index; lastDir = Index == 1 ? 1 : -1; Container->layoutDirty = true;
				wigglers[ValueWiggler].start();
				if (OnValueChange) OnValueChange(Values[Index].second);
			}
		}
		void Update() override { sine += RAW_DT; }
		float LeftWidth() override { float w, h; activeMeasure(Label.c_str(), w, h); return w + 32.f; }
		float RightWidth() override { float num = 0.f; for (auto &v : Values) { float w, h; activeMeasure(v.first.c_str(), w, h); num = fmaxf(num, w); } return num + 120.f; }
		float Height() override { return activeLineHeight(); }
		void Render(float x, float y, bool highlighted) override {
			float a = alpha(); uint32_t stroke = owRGBA(0x000000, a * a * a);
			uint32_t val = Disabled ? 0x2F4F4FFFu : owRGBA(highlighted ? Container->HighlightColor : 0xFFFFFF, a);
			activeDraw(Label.c_str(), x, y, 0.f, 0.5f, 1.f, val, 2.f, stroke);
			if (Values.size() > 0) {
				float num = RightWidth(), vw = wigglers[ValueWiggler].Value;
				activeDraw(Values[Index].first.c_str(), x + Container->Width - num * 0.5f + (float)lastDir * vw * 8.f, y, 0.5f, 0.5f, 0.8f, val, 2.f, stroke);
				float v2 = highlighted ? sinf(sine * 4.f) * 4.f : 0.f;
				bool flag = Index > 0;
				uint32_t color = flag ? val : owRGBA(0x2F4F4F, a);
				activeDraw("<", x + Container->Width - num + 40.f + (lastDir < 0 ? -vw * 8.f : 0.f) - (flag ? v2 : 0.f), y, 0.5f, 0.5f, 1.f, color, 2.f, stroke);
				bool flag2 = Index < (int)Values.size() - 1;
				uint32_t color2 = flag2 ? val : owRGBA(0x2F4F4F, a);
				activeDraw(">", x + Container->Width - 40.f + (lastDir > 0 ? vw * 8.f : 0.f) + (flag2 ? v2 : 0.f), y, 0.5f, 0.5f, 1.f, color2, 2.f, stroke);
			}
		}
	};
	struct Slider : Option {
		Slider(const std::string &label, std::function<std::string(int)> values, int min, int max, int value = -1): Option(label) {
			for (int i = min; i <= max; i++) Add(values(i), i, value == i);
		}
	};
	struct OnOff : Option {
		OnOff(const std::string &label, bool on): Option(label) { Add(dialogClean("options_off"), 0, !on); Add(dialogClean("options_on"), 1, on); }
	};
	struct Button : Item {
		std::string Label; bool AlwaysCenter = false;
		Button(const std::string &label): Label(label) { Selectable = true; }
		float LeftWidth() override { float w, h; activeMeasure(Label.c_str(), w, h); return w; }
		float Height() override { return activeLineHeight(); }
		void Render(float x, float y, bool highlighted) override {
			float a = alpha();
			uint32_t color = Disabled ? 0x2F4F4FFFu : owRGBA(highlighted ? Container->HighlightColor : 0xFFFFFF, a);
			bool flag = Container->InnerContent == TwoColumn && !AlwaysCenter;
			activeDraw(Label.c_str(), flag ? x : x + Container->Width * 0.5f, y, flag ? 0.f : 0.5f, 0.5f, 1.f, color, 2.f, owRGBA(0x000000, a * a * a));
		}
	};

	bool Focused = true;
	int InnerContent = OneColumn;
	std::vector<Item *> items;
	int Selection = -1;
	float JustifyX = 0.5f, JustifyY = 0.5f, ItemSpacing = 4.f, MinWidth = 0, Alpha = 1.f;
	uint32_t HighlightColor = 0xFFFFFF; // HighlightColorA = 84FF54, B = FCFF59
	std::function<void()> OnESC, OnCancel, OnUpdate, OnPause, OnClose;
	bool AutoScroll = true; float ownRaw = 0.f;
	float Width = 0, Height = 0, LeftColumnWidth = 0, RightColumnWidth = 0;
	bool layoutDirty = true;

	Item *Current() { return (items.empty() || Selection < 0) ? nullptr : items[Selection]; }
	float ScrollableMinSize() { return 1080.f - 300.f; }
	int FirstPossibleSelection() { for (size_t i = 0; i < items.size(); i++) if (items[i] && items[i]->Hoverable()) return (int)i; return 0; }
	int LastPossibleSelection() { for (int n = (int)items.size() - 1; n >= 0; n--) if (items[n] && items[n]->Hoverable()) return n; return 0; }
	float ScrollTargetY() {
		float mn = (float)(1080 - 150) - Height * JustifyY, mx = 150.f + Height * JustifyY;
		return fminf(fmaxf((float)(1080 / 2) + Height * JustifyY - GetYOffsetOf(Current()), mn), mx);
	}
	TextMenu() { px = 1920.f / 2.f; py = 1080.f / 2.f; sceneRender = true; deleteOnRemove = true; }
	~TextMenu() { for (Item *i : items) delete i; }
	void added() override { // Entity.Added(scene)
		if (AutoScroll) { if (Height > ScrollableMinSize()) py = ScrollTargetY(); else py = 540.f; }
	}
	TextMenu *Add(Item *item) {
		items.push_back(item);
		item->Container = this;
		item->ValueWiggler = addWiggler(0.25f, 3.f);
		item->SelectWiggler = addWiggler(0.25f, 3.f);
		wigglers[item->ValueWiggler].useRaw = wigglers[item->SelectWiggler].useRaw = true;
		if (Selection == -1) FirstSelection();
		layoutDirty = true;
		RecalculateSize();
		item->Added();
		return this;
	}
	void FirstSelection() { Selection = -1; MoveSelection(1); }
	void MoveSelection(int direction, bool wiggle = false) {
		int selection = Selection;
		direction = direction > 0 ? 1 : direction < 0 ? -1 : 0;
		int num = 0;
		for (Item *i : items) if (i->Hoverable()) num++;
		bool flag = num > 2;
		do {
			Selection += direction;
			if (flag) {
				if (Selection < 0) Selection = (int)items.size() - 1;
				else if (Selection >= (int)items.size()) Selection = 0;
			} else if (Selection < 0 || Selection > (int)items.size() - 1) {
				Selection = (int)fminf(fmaxf((float)Selection, 0.f), (float)items.size() - 1);
				break;
			}
		} while (!Current()->Hoverable());
		if (!Current()->Hoverable()) Selection = selection;
		if (Selection != selection && Current()) {
			if (selection >= 0 && items[selection] && items[selection]->OnLeave) items[selection]->OnLeave();
			if (Current()->OnEnter) Current()->OnEnter();
			if (wiggle) {
				// Audio rollover_down / rollover_up
				wigglers[Current()->SelectWiggler].start();
			}
		}
	}
	void RecalculateSize() {
		Height = 0; LeftColumnWidth = RightColumnWidth = 0;
		for (Item *i : items) if (i->IncludeWidthInMeasurement) LeftColumnWidth = fmaxf(LeftColumnWidth, i->LeftWidth());
		for (Item *i : items) if (i->IncludeWidthInMeasurement) RightColumnWidth = fmaxf(RightColumnWidth, i->RightWidth());
		for (Item *i : items) if (i->Visible) Height += i->Height() + ItemSpacing;
		Height -= ItemSpacing;
		Width = fmaxf(MinWidth, LeftColumnWidth + RightColumnWidth);
		layoutDirty = false;
	}
	float GetYOffsetOf(Item *item) {
		if (!item) return 0.f;
		float num = 0.f;
		for (Item *i2 : items) {
			if (item->Visible) num += i2->Height() + ItemSpacing; // (sic: the decompile tests `item`, not `item2`)
			if (i2 == item) break;
		}
		return num - item->Height() * 0.5f - ItemSpacing;
	}
	void Close() { if (Current() && Current()->OnLeave) Current()->OnLeave(); if (OnClose) OnClose(); }
	void update() override;
	void render() override {
		if (!Visible) return;
		if (layoutDirty) RecalculateSize();
		float vx = px - JustifyX * Width, vy = py - JustifyY * Height, y2 = vy;
		bool flag = false;
		for (Item *i : items) if (i->Visible) {
			float num = i->Height();
			if (!i->AboveAll) i->Render(vx, y2 + num * 0.5f + wigglers[i->SelectWiggler].Value * 8.f, Focused && Current() == i); else flag = true;
			y2 += num + ItemSpacing;
		}
		if (!flag) return;
		y2 = vy;
		for (Item *i : items) if (i->Visible) {
			float num = i->Height();
			if (i->AboveAll) i->Render(vx, y2 + num * 0.5f + wigglers[i->SelectWiggler].Value * 8.f, Focused && Current() == i);
			y2 += num + ItemSpacing;
		}
	}
};
