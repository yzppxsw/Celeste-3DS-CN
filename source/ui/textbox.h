// textbox.h - declarations from ui/textbox.cpp that other modules use.
#pragma once

#include "audio/portrait_sfx.h"
struct PAnim { std::string id, go; float delay = 0.1f; bool loop = false; std::vector<int> frames; };
struct PSprite { std::string id, box; int size = 160; bool glitchy = false; std::vector<PAnim> anims; };
extern std::map<int, std::pair<float, float>> pOff;
extern std::vector<PSprite> psprites;
extern bool portraitsLoaded;
void loadPortraits();
PSprite *findPSprite(const std::string &id);
PAnim *findPAnim(PSprite *p, const std::string &id);
struct TChar {
	enum { CHAR, WAIT, TRIGGER, PORTRAIT, ANCHOR } kind = CHAR;
	uint32_t c = 0; int line = 0, index = 0; float x = 0, delay = 0.01f, fade = 0, scale = 1, rot = 0, yoff = 0;
	uint32_t color = 0xD3D3D3FF; bool punct = false, shake = false, wave = false, impact = false;
	int trigIndex = 0; bool silent = false;
};
struct PState {
	std::string sprite, anim; int side = 0; bool flip = false, upside = false, pop = false; char anchor = 't';
};
struct LPage {
	std::string sprite, anim; int side = 0; bool flip = false, upside = false, pop = false; char anchor = 't';   // the portrait / anchor in effect at the page start
	std::vector<TChar> chars; int lines = 1; float width = 0; std::vector<float> lineScale; std::vector<PState> pnodes;
};
extern float lfMaxW;
extern int lfLines;
extern uint32_t lfColor;
void layoutLine(std::vector<LPage> &out, const std::string &spec, char anchor, const std::string &trig, const std::string &text);
extern std::vector<std::function<Coro()>> tbEvents;
extern int tbTrig;
extern bool tbTrigSilent , tbEventDone , tbCsOwned;
struct Textbox {
	bool active = false;
	std::vector<LPage> pages; int pi = 0, ci = 0;
	enum { OPEN, TYPE, WAIT, CLOSE, EVENT } phase = OPEN;
	bool closeFinal = false, prevConfirm = true, resumeTyping = false, canSkip = true;
	float ease = 0, gradientFade = 0, wait = 0, build = 0, waitIn = 0, timer = 0, shakeTimer = 0;
	unsigned shakeSeed = 1;
	PSprite *ps = nullptr; PAnim *pa = nullptr; std::string animName; int pf = 0; float pt = 0; bool idling = true;
	float wigSine = 0, wigCounter = 0; int noiseF = 0; float noiseT = 0;
	PState cur;   // Textbox.portrait + anchor: what the box shows now (sprite "" = portrait == null)
	struct { int kind = 0; PState p; char anchor = 't'; } pend;   // a Portrait (1) / Anchor (2) node waiting for the EaseClose it asked for
	bool afterBreak = false;   // the last node run was a NewPage: the next Char waits 0.2s first (`last is NewPage`)
};
extern Textbox tb;
extern SoundSource tbTalker, tbPhone;
bool portraitSfxFor(const std::string &sprite, const std::string &anim, std::string &ev, int &expr, const char **phone = nullptr);
bool portraitSfxFor(const LPage &p, std::string &ev, int &expr, const char **phone = nullptr);
bool textboxUpdate(const Input &live);
float cubeInOut(float t);
void textboxRender();
bool dialogLoad(const char *key);
