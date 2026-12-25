// portrait_sfx.h - declarations from audio/portrait_sfx.cpp that other modules use.
#pragma once

struct PortraitSfxExpr { const char *anim; int index; };
struct PortraitSfx { const char *id, *sfx, *phonestatic; int n; const PortraitSfxExpr *expr; };
extern const PortraitSfx portraitSfxTable[11];
