// routebar.h - declarations from ui/routebar.cpp that other modules use.
#pragma once

struct RouteData { int mapIdx = -1; size_t nRooms = 0; bool has = false; int nSeg = 0; std::vector<int8_t> seg, mainFlag; std::vector<int> mainTot, ownTot; };
extern RouteData rbRoute;
void rbRender(float timeRight);
void rbWarm(); // read the panel's files for the current map
// the same panel in parts, for a cached static layer (hud.cpp): live (every frame), static (into the cache), overlay (over the cache)
void rbRenderLive(float timeRight);
void rbRenderStatic(float timeRight);
void rbRenderOverlay();
uint64_t rbLayerKey();
