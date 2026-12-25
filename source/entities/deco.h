// deco.h - declarations from entities/deco.cpp that other modules use.
#pragma once

extern DotNetRandom decoRnd;
int decoRandI(int maxV);
float decoRandF();
float decoRandRange(float mn, float mx);
float decoRandFM(float mx);
uint32_t colorLerp(uint32_t a, uint32_t b, float t);
extern std::vector<float> decoLineBuf;
void decoLine(float x0, float y0, float x1, float y1, uint32_t c);
struct DecoSubs {
	int lamp = -1, hanginglamp = -1, lightbeam = -1, lightbeamV = -1, debris = -1;
	int rockA[3] = {-1, -1, -1}, rockB[2] = {-1, -1};
	int flag[11], flagW[11];
	int lanternHolder = -1, lantern[3] = {-1, -1, -1};
	int eyeBG = -1, eyeFG = -1, pupilBG = -1, pupilFG = -1;
	int lidBG[4] = {-1, -1, -1, -1}, lidFG[4] = {-1, -1, -1, -1};
	int rhStatue = -1, rhGem = -1, rhHint[4] = {-1, -1, -1, -1}, rhTorch[7] = {-1, -1, -1, -1, -1, -1, -1};
	DecoSubs() { for (int i = 0; i < 11; i++) { flag[i] = -1; flagW[i] = 0; } }
};
extern DecoSubs dsub;
extern float sceneTime;
struct TorchData { Sprite sp; bool lit = false; bool startLit = false; };
extern std::deque<TorchData> torchd;
void decoLoadTorch(Ent &e);
void decoTorchUpdate(int i);
void decoTorchDraw(const Ent &e, float cx, float cy, bool front);
void decoLampDraw(const Ent &e, float cx, float cy, bool front);
struct HangLampData { float speed = 0, rotation = 0; };
extern std::deque<HangLampData> hangd;
void decoLoadHangingLamp(Ent &e);
void decoHangingLampUpdate(int i);
void drawSubRectRot(int s, int sx, int sy, int sw, int sh, float x, float y, float ox, float oy, float rot, uint32_t tint);
void decoHangingLampDraw(const Ent &e, float cx, float cy, bool front);
struct LanternData { int frame = 0; float timer = 0, alphaTimer = 0, alpha = 0.95f, bloomA = 0.8f; bool flip = false; float collideTimer = 0, wCounter = 0, wSine = 0, wValue = 0; bool wActive = false; int mult = 1; DotNetRandom rnd; };
extern std::deque<LanternData> lanternd;
void decoLoadResortLantern(Ent &e);
void decoResortLanternUpdate(int i);
void decoResortLanternDraw(const Ent &e, float cx, float cy, bool front);
struct EyeData { float px = 0, py = 0, tx = 0, ty = 0, blinkTimer = 0, lidTime = 0; int lidFrame = 0; bool blinking = false; };
extern std::deque<EyeData> eyed;
void decoLoadTempleEye(Ent &e);
void decoTempleEyeUpdate(int i);
void decoTempleEyeDraw(const Ent &e, float cx, float cy, bool front);
struct BeamData { float timer = 0, alpha = 0; };
extern std::deque<BeamData> beamd;
void decoLoadLightBeam(Ent &e);
void decoLightBeamUpdate(int i);
void decoLightBeamDraw(const Ent &e, float cx, float cy, bool front);
struct WebData {
	float wave = 0;
	uint32_t col = 0x696A6AFF, edge = 0x696A6AFF;
	float ax = 0, ay = 0, bx = 0, by = 0;
	std::vector<V2> shoots;
	std::vector<float> endings;
};
extern std::deque<WebData> webd;
void decoLoadCobweb(Ent &e);
void decoCobwebUpdate(int i);
void decoCobwebDraw(const Ent &e, float cx, float cy, bool front);
struct ClothData { int color = 0, height = 0, length = 0, step = 0; };
struct FlaglineData {
	uint32_t cols[4], high[4], lineCol = 0x606082FF, pinCol = 0x808080FF;
	float droop = 0.6f, wave = 0;
	ClothData clothes[10];
};
extern std::deque<FlaglineData> fld;
void decoLoadFlagline(Ent &e, int kind);
void decoFlaglineUpdate(int i);
void decoFlaglineDraw(const Ent &e, float cx, float cy, bool front);
struct ClfData {
	int sub = -1, n = 0, sign = 1;
	float sine = 0, random = 0;
	float ox[48], oy[48];
};
extern std::deque<ClfData> clfd;
void decoLoadCliffsideFlag(Ent &e);
void decoCliffsideFlagUpdate(int i);
void decoCliffsideFlagDraw(const Ent &e, float cx, float cy, bool front);
struct WireData { DotNetRandom rnd; float s1 = 0, s2 = 0, bx = 0, by = 0; };
extern std::deque<WireData> wired;
void decoLoadWire(Ent &e);
void decoWireDraw(const Ent &e, float cx, float cy, bool front);
struct WaterfallData { float height = 8.0f; bool endHit = false; };
extern std::deque<WaterfallData> wfd;
void decoLoadWaterfall(Ent &e);
void decoWaterfallUpdate(int i);
void decoWaterfallDraw(const Ent &e, float cx, float cy, bool front);
struct BigWaterfallData { float sine = 0, parallax = 1; std::vector<float> lines; };
extern std::deque<BigWaterfallData> bwfd;
void decoLoadBigWaterfall(Ent &e);
void decoBigWaterfallUpdate(int i);
void decoBigWaterfallDraw(const Ent &e, float cx, float cy, bool front);
struct BirdData {
	Sprite sp;
	int color = 0;
	float px = 0, py = 0;      // Position (e.x/e.y keep the load position; the draw uses px/py)
	float sx = 1, sy = 1;      // sprite.Scale
	int phase = 0;             // 0 wait/alert, 1 hop, 2 flyaway delay, 3 rise, 4 fly up, 5 gone
	float t = -1, delay = 0;   // t < 0: the first IdleRoutine step has not run yet
	float hx = 0, hy = 0;      // curve start (hop/rise)
	float ax = 0, ay = 0;      // curve end
	float cx2 = 0, cy2 = 0;    // quadratic control point
	int dir = 1;               // flyaway direction (-1 left / 1 right)
	float vx = 0, vy = 0;      // flyaway velocity vector (`to`)
	bool flying = false;
};
extern std::deque<BirdData> birdd;
void decoLoadFlutterBird(Ent &e);
void decoFlutterBirdUpdate(int i);
void decoFlutterBirdDraw(const Ent &e, float cx, float cy, bool front);
struct FloatDebrisData {
	float x = 0, y = 0, startX = 0, startY = 0, px = 0, py = 0; // Position / start / pushOut
	float accel = 1, sineOff = 0, sineT = 0, rotSpeed = 0; int tile = 0;
};
extern std::deque<FloatDebrisData> dbd;
void decoLoadFloatingDebris(Ent &e);
void decoFloatingDebrisUpdate(int i);
void decoFloatingDebrisDraw(const Ent &e, float cx, float cy, bool front);
struct FgDebrisData {
	int n = 0; int sub[3] = {-1, -1, -1}; float sineOff[3] = {0, 0, 0}; float sineT = 0, parallax = 0.05f;
};
extern std::deque<FgDebrisData> fgd;
void decoLoadForegroundDebris(Ent &e);
void decoForegroundDebrisUpdate(int i);
void decoForegroundDebrisDraw(const Ent &e, float cx, float cy, bool front);
struct FhOrb; // entities/fakeheart.h (AbsorbOrb); complete wherever HeartStatueData is built or destroyed
struct HeartStatueTorch { bool shown = false; float alarm = -1.f, animT = 0.f; int frame = 0; }; // the lit sprite (PlayLit), the 0.2 s Alarm of Activate
struct HeartStatueData {
	bool enabled = true;
	std::vector<std::string> inputs;   // currentInputs (the last 6 dash directions)
	HeartStatueTorch torch[4];
	Coro activate;                     // ActivateRoutine
	bool dummyOn = false; float whiteScale = 0.f, glow = 0.f; // the dummy entity (Depth 1): heartgem white00 image + BloomPoint(0, 16)
	std::vector<FhOrb> orbs;           // the 20 AbsorbOrbs into the dummy
};
void heartStatueOnDash();          // DashListener.OnDash
extern std::deque<HeartStatueData> hsd;
void decoLoadHeartStatue(Ent &e);
void decoHeartStatueUpdate(int i);
void decoHeartStatueDraw(const Ent &e, float cx, float cy, bool front);
