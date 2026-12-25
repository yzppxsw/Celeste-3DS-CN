// seeds.h - declarations from entities/seeds.cpp that other modules use.
#pragma once

struct Seed {
	int room = 0, entIdx = 0, idx = 0, total = 1; float sx = 0, sy = 0, x = 0, y = 0;
	bool following = false, finished = false, vis = true, col = true, losing = false, ghost = false, cside = false, attached = false;
	float canLose = 0, loseTimer = 0.15f, shake = 0, shakeX = 0, shakeY = 0, scale = 1, wigCounter = 0, wigSine = 0, sine = 0, retT = 0; int ret = 0;
	Sprite spr; int lastFrame = -1; bool sprInit = false;
	int attachSolid = -1; // StaticMover: the ents index of the moving Solid it rides (-1: none / the tiles)
	float lightA = 1.f, pulseT = 1e9f; // VertexLight(White, 1, 16, 24).Alpha and its CreatePulseTween clock (started on the idle pulse frame)
};
struct SeedGroup { int room = 0, entIdx = 0; uint32_t id = 0; std::string flag; std::vector<int> seeds; bool csStarted = false; float bx = 0, by = 0; };
extern std::deque<Seed> seedsV;
void seedsAttachSolids();                 // Solid.Awake: StaticMover attachment of the room's seeds
void seedsSolidMoved(int si, int dx, int dy); // Platform.MoveStaticMovers: Position += amount (start is relative to the Solid)
extern std::vector<SeedGroup> seedGroups;
extern Coro seedCs;
void seedsLoad(Ent &e);
extern std::map<int, std::pair<uint32_t, Sprite>> keySprs;
