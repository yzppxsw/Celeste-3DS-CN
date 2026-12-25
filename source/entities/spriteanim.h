// spriteanim.h - declarations from entities/spriteanim.cpp that other modules use.
#pragma once

void springSpriteUpdate(Ent &e);
void springBounceAnim(Ent &e);
bool springSpriteDraw(const Ent &e, float cx, float cy, uint32_t tint = 0);
void refillSpriteUpdate(Ent &e);
bool refillSpriteDraw(const Ent &e, float cx, float cy);
