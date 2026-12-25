// render_pickups.h - declarations from entities/render_pickups.cpp that other modules use.
#pragma once

void drawLine(float x0, float y0, float x1, float y1, uint32_t c);
void boosterDraw(const Ent &e, float cx, float cy);
void featherDraw(const Ent &e, float cx, float cy);
void cloudDraw(const Ent &e, float cx, float cy);
void templeMirrorDraw(const Ent &e, float cx, float cy, int part = -1);
