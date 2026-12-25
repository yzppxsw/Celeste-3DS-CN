// WhiteBlock (Celeste/WhiteBlock.cs): the 4A secret-room trapdoor. A 48 px JumpThru (Depth 8990): ducking on it for 3 s drops the player through (the block turns non-collidable, drawn in front at
// Depth -9000) while the room's background tiles act as a Solid (a Grid over Bg != '0': solidTile) and the player is drawn behind them (Player.Depth = 10001); when the HeartGem entity is gone
// (collected) the block is disabled (alpha 0.25, non-collidable) and everything is restored. Disabled from the start when the heart was already taken in this session.
// e.flag = disabled, e.counter = activated, e.timer = the duck timer.
#include "game_internal.h"
static void wbDisable(Ent &e) { e.flag = true; e.collidable = false; }
void wbLoad(Ent &e) { e.w = 48; e.h = 5; e.collidable = true; e.flag = false; e.counter = 0; e.timer = 0.f; if (sess.heart) wbDisable(e); }
static bool wbHasHeart() { for (const Ent &h : ents) if (h.type == E_HEART && !h.removed) return true; return false; }
void wbUpdate(int i) {
	Ent &e = ents[i]; Player &p = player;
	if (e.flag) return; // !enabled
	if (!e.counter) {
		bool rider = !p.dead && e.collidable && overlap(p.left(), p.top() + 1, p.right(), p.bottom() + 1, e.l(), e.t(), e.r(), e.b()) && !overlap(p.left(), p.top(), p.right(), p.bottom(), e.l(), e.t(), e.r(), e.b()); // HasPlayerRider
		if (rider && p.ducking) {
			e.timer += DT;
			if (e.timer >= 3.f) { // Activate
				Audio::Play("event:/game/04_cliffside/whiteblock_fallthru", (float)(e.x + 24), (float)e.y);
				e.counter = 1; e.collidable = false; wbPlayerBehind = true; wbBgRoom = e.roomIdx;
			}
		} else e.timer = 0.f;
		if (sess.heart) wbDisable(e);
	} else if (!wbHasHeart() && !p.dead) { wbDisable(e); wbPlayerBehind = false; wbBgRoom = -1; }
}
void wbDraw(const Ent &e, float cx, float cy, bool front) { // Depth 8990, -9000 once activated
	if (e.removed || front != (e.counter != 0)) return;
	static int tex = -2; if (tex == -2) tex = findSub("objects/whiteblock");
	if (tex < 0) return;
	plat_alpha = e.flag ? 0.25f : 1.f; drawSub(tex, floorf((float)e.x - cx), floorf((float)e.y - cy), 0.f, 0.f); plat_alpha = 1.f;
}
