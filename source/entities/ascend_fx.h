// ascend_fx.h - declarations from entities/ascend_fx.cpp that other modules use.
#pragma once

extern bool ascOn , ascDark , ascUseMgr , ascIntro;
extern int ascRoom , ascIndex;
extern float ascFade , ascFader , ascStreakAlpha;
void ascStreaksCreate(bool dark, bool useMgr, float alpha);
void ascSnowAlpha(float v);
void ascFadeSnapDark(float target, float fade);
void ascWipeIn(int index, bool intro, bool dark);
