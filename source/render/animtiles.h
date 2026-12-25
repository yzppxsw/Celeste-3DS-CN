// animtiles.h - declarations from render/animtiles.cpp that other modules use.
#pragma once

struct AniAnim { float delay = 0.f, px = 0.f, py = 0.f, ox = 0.f, oy = 0.f; std::vector<int> frames; };
extern std::vector<AniAnim> aniBank;
