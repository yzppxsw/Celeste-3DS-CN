// fileerror.h - declarations from ui/fileerror.cpp that other modules use.
#pragma once

enum { FE_LOAD, FE_SAVE };
void saveRedo(const std::vector<int> &slots);
struct FileErrState { bool open = false; int phase = 0; float fade = 0.f; TextMenu *menu = nullptr; int mode = FE_SAVE; std::vector<int> slots, pendingSave; int option = 0; bool chosen = false, ignore = false, tryAgain = false, loadIgnore = false; };
extern FileErrState fe;
void fileErrorUpdate(const Input &in);
void fileErrorRender();
