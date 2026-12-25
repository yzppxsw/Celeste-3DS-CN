// atlas.h - declarations from core/atlas.cpp that other modules use.
#pragma once

struct Sub { std::string name; int page, x, y, w, h; int tx = 0, ty = 0, tw = 0, th = 0; };
struct HairMeta { int x, y, frame, vis; };
struct PathFrames { std::string path; std::vector<int> frames; std::vector<HairMeta> hair; };
extern std::vector<Sub> subs;
extern std::vector<PathFrames> paths;
extern std::vector<int> bangs;
extern int hairSub;
extern int spikeSub[4];
enum { T_JUMPTHRU, T_ZIPBLOCK, T_ZIPCOG, T_ZIPLIGHT0, T_ZIPLIGHT1, T_CRUMBLE, T_SPRING, T_REFILL, T_REFILLOUT, T_BERRY,
       T_SPIN_BLUE, T_SPIN_RED, T_SPIN_PURPLE, T_DUST, T_CLOUD, T_CLOUDFRAG, T_BOOST, T_BOOSTRED, T_FEATHER, T_BUMPER, T_WOOD, T_WOODCLIFF,
       T_MEMORIAL, T_RIDGEGATE, T_COUNT };
extern int texSub[T_COUNT];
void decoLoadSubs();
void particleTypesLoad();
extern size_t atlasSubCount;
struct SubNameHash { using is_transparent = void; size_t operator()(std::string_view s) const { return std::hash<std::string_view>()(s); } };
struct SubNameEq { using is_transparent = void; bool operator()(std::string_view a, std::string_view b) const { return a == b; } };
extern std::unordered_map<std::string, int, SubNameHash, SubNameEq> subIdx;
int findSub(const char *name);
PathFrames *findPath(const char *p);
void styleLoad(const char *mapName);
void debrisUpdate();
void debrisRender(float cx, float cy);
void tentaclesUpdate();
void tentaclesRender(int phase, float cx, float cy);
extern float lvCamOffYSet;
extern bool lvCamOffYOn;
extern bool cfReapply;
void cs06CampfireEnd(bool skipped);
void bonfireRender(const struct Ent &e, float cx, float cy);
void plateauRender(const struct Ent &e, float cx, float cy);
void sjBlockRender(const struct Ent &e, float cx, float cy);
void fallEffectsShow(bool visible);
void gondolaUpdate(int i);
void gondolaDrawBack(const struct Ent &e, float cx, float cy);
void gondolaDrawFront(float cx, float cy);
bool loadAtlas();
extern bool clipOn;
extern float clipL , clipT , clipR , clipB;
void clipSet(float l, float t, float r, float b);
void clipOff();
void drawSub(int s, float x, float y, float ox, float oy, float scx = 1, float scy = 1, uint32_t tint = 0);
void drawSubRot(int s, float x, float y, float ox, float oy, float scx, float scy, float rot, uint32_t tint = 0);
void drawSubRect(int s, int sx, int sy, int sw, int sh, float x, float y);
void rect(float x, float y, float w, float h, uint32_t c);
void screenCover(uint32_t c);
