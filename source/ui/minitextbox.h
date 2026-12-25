// minitextbox.h - declarations from ui/minitextbox.cpp that other modules use.
#pragma once

struct MiniTb {
	bool active = false, closing = false; float ease = 0.f; int index = 0; LPage page; PSprite *ps = nullptr; PAnim *pa = nullptr; std::string animName; int pf = 0; float pt = 0.f; float portraitScale = 1.f;
	Coro routine; std::string boxName = "default";
};
extern MiniTb mini;
extern SoundSource miniTalker;
