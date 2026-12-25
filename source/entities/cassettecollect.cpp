// cassettecollect.cpp - Cassette.CollectRoutine and Cassette.UnlockedBSide (Celeste/Cassette.cs).
//
// The pickup (objects.cpp, E_CASSITEM) freezes the level (cassHold) and starts cassCollectStart; game_update runs the routine until the player's cassette-fly state starts.
// The routine follows the decompile: Shake + white Flash, ZoomSnap, the cassette spins up for 1.5 s, wiggles, flies up and squashes (0.4 s), the black
// "UnlockedBSide" overlay eases in (0.5 s), waits 1.5 s, then waits for the confirm button (A); ease out, zoom back and camera return (0.25 s), bubble-return sfx and StartCassetteFly.
// Under TAS playback the confirm is pressed on the first frame it can be, so recorded timing stays as measured (304 updates).
// Audio: the preview takes the "remix" area parameter and ends with the "end" parameter, the bubble-return sfx plays, StopBlocks / Finish silence the cassette song and the blocks. Not ported: SandwichLava.Leave.
#include "game_internal.h"

CassCollect cass;
static bool cassConfirmPressed() { return cass.confirm; }
static Coro cassUnlockPause() { co_await waitSeconds(0.25f); levelPauseLock = false; } // after Level.Frozen = false: yield 0.25, cbm.Finish, PauseLock = false

static Coro cassCollectRoutine() {
	CassCollect &c = cass;
	Sprite *sp = (c.spr >= 0 && c.spr < (int)entSprs.size()) ? &entSprs[(size_t)c.spr] : nullptr;
	cassetteStopBlocks(); // cbm?.StopBlocks()
	levelShake(0.3f); csFlash(0xFFFFFFFF); // level.Shake(); level.Flash(Color.White)
	c.camWasX = camX; c.camWasY = camY;
	{ // camTo = (Position - (160, 90)).Clamp(Left - 64, Top - 32, Right + 64 - 320, Bottom + 32 - 180); ZoomSnap((Position - Camera).Clamp(60, 60, 260, 120), 2)
		const Room &rm = map.rooms[curRoom];
		float tx = c.x - 160.f, ty = c.y - 90.f;
		tx = fminf(fmaxf(tx, (float)rm.left() - 64.f), (float)rm.right() + 64.f - 320.f); ty = fminf(fmaxf(ty, (float)rm.top() - 32.f), (float)rm.bottom() + 32.f - 180.f);
		c.camToX = tx; c.camToY = ty; camX = tx; camY = ty;
		csZoomSnap(fminf(fmaxf(c.x - tx, 60.f), 260.f), fminf(fmaxf(c.y - ty, 60.f), 120.f), 2.f);
	}
	if (sp) { sp->play("spin", true); sp->rate = 2.f; }
	for (float p = 0.f; p < 1.5f; p += DT) { if (sp) sp->rate += DT * 4.f; co_await waitFrame(); }
	if (sp) { sp->rate = 0.f; sp->frame = 0; if (sp->cur && !sp->cur->frames.empty()) sp->shown = sp->cur->frames[0]; }
	c.wig.start(); // scaleWiggler.Start()
	co_await waitSeconds(0.25f);
	{
		float fx = c.x, fy = c.y, tx = c.x, ty = camY - 16.f; const float duration = 0.4f;
		for (float p = 0.f; p < 1.f; p += DT / duration) {
			if (sp) { sp->scx = 1.f + (0.1f - 1.f) * p; sp->scy = 1.f + (3.f - 1.f) * p; }
			float e = easeCubeIn(p); c.x = fx + (tx - fx) * e; c.y = fy + (ty - fy) * e;
			co_await waitFrame();
		}
	}
	c.visible = false;
	c.remix = Audio::Play("event:/game/general/cassette_preview", camX + 160.f, camY + 90.f, "remix", (float)areaOfMap(mapIndex)); // remixSfx = Audio.Play(.., "remix", Area.ID)
	c.alpha = 0.f; c.waitKey = false; c.timer = 0.f; // UnlockedBSide.EaseIn
	co_await waitFrame(); // yield return message.EaseIn(): the pushed enumerator's first step comes the frame after the yield (coroutine.cpp)
	while ((c.alpha += DT / 0.5f) < 1.f) co_await waitFrame();
	c.alpha = 1.f;
	co_await waitSeconds(1.5f);
	c.waitKey = true;
	while (!cassConfirmPressed()) co_await waitFrame(); // while (!Input.MenuConfirm.Pressed)
	Audio::SetParameter(c.remix, "end", 1.f); // the preview's ending (audio.cpp)
	c.waitKey = false; // UnlockedBSide.EaseOut
	co_await waitFrame(); // yield return message.EaseOut(): same
	while ((c.alpha -= DT / 0.5f) > 0.f) co_await waitFrame();
	c.alpha = 0.f;
	{
		const float duration = 0.25f; // ZoomBack(duration - 0.05) runs alongside the camera move
		float zFrom = lvZoom; float zt = 0.f; const float zdur = duration - 0.05f;
		for (float p = 0.f; p < 1.f; p += DT / duration) {
			float e = easeSineInOut(fminf(p, 1.f)); camX = c.camToX + (c.camWasX - c.camToX) * e; camY = c.camToY + (c.camWasY - c.camToY) * e;
			zt += DT; lvZoom = zFrom + (1.f - zFrom) * easeSineInOut(fminf(zt / zdur, 1.f));
			co_await waitFrame();
		}
		zoomResetState();
	}
	camX = c.camWasX; camY = c.camWasY;
	if (!player.dead) Audio::Play("event:/game/general/cassette_bubblereturn", camX + 160.f, camY + 90.f);
	cassetteFinish(); // cbm?.Finish() (the original waits 0.25 s after StartCassetteFly)
	csSideStart(cassUnlockPause(), true); csSides.back().co.update(); // the wait starts in this very step, as the original's `yield return 0.25f` after StartCassetteFly
}

void cassCollectStart(const Ent &e) {
	levelPauseLock = true; // Cassette.CollectRoutine
	cass.active = true; cass.spr = (int)e.cy; cass.x = (float)e.x; cass.y = (float)e.y; cass.visible = true; cass.alpha = 0; cass.waitKey = false; cass.timer = 0; cass.confirm = false;
	cass.wig = Wiggler(); cass.wig.init(0.25f, 4.f); cass.wig.onChange = [](float f) { if (cass.spr >= 0 && cass.spr < (int)entSprs.size()) entSprs[(size_t)cass.spr].scx = entSprs[(size_t)cass.spr].scy = 1.f + f * 0.25f; };
	cass.co.start(cassCollectRoutine());
}
// one frozen update; true once the routine has ended (the caller then starts the player's fly state)
bool cassCollectUpdate(const Input &live) {
	static bool prevConfirm = false;
	bool now = live.jump || live.jump2; cass.confirm = tas.active ? cass.waitKey : (now && !prevConfirm); prevConfirm = now;
	cass.timer += DT;
	if (cass.spr >= 0 && cass.spr < (int)entSprs.size()) entSprs[(size_t)cass.spr].update(DT);
	cass.wig.update();
	cass.co.update();
	if (cass.co.finished) { cass.active = false; return true; }
	return false;
}
void cassCollectRenderItem(float cx, float cy) { // Cassette (Depth -1000000) while it flies
	if (!cass.active || !cass.visible || cass.spr < 0 || cass.spr >= (int)entSprs.size()) return;
	entSprs[(size_t)cass.spr].render(cass.x, cass.y, cx, cy, 0, 1.f);
}
// Cassette.UnlockedBSide.Render (HUD): black 0.8 veil, the cassette image, the wrapped text and the confirm prompt
void cassCollectHud() {
	if (!cass.active || cass.alpha <= 0.f) return;
	CassCollect &c = cass;
	if (!c.guiLoaded) { c.guiLoaded = true; c.gcas.load("gui/collectables/cassette", 0, 0); if (c.gcas.sub >= 0) { c.gcas.fw = subs[c.gcas.sub].w * 6.f; c.gcas.fh = subs[c.gcas.sub].h * 6.f; } c.gbtn.load("gui/textboxbutton", 40, 40); }
	float num = easeCubeOut(fminf(c.alpha, 1.f));
	plat_ui(true);
	screenCover(0x00000000u | (uint32_t)(num * 0.8f * 255.f));
	float vx = 960.f, vy = 540.f + 64.f, off = 64.f * (1.f - num);
	if (c.gcas.sub >= 0) guiDraw(c.gcas, vx, vy - off + 32.f, 0.5f, 1.f, num, 1.f);
	// text = ActiveFont.FontSize.AutoNewline(Dialog.Clean("UI_REMIX_UNLOCKED"), 900)
	std::string src = dialogClean("UI_REMIX_UNLOCKED"), text, line;
	{ size_t p = 0; while (p <= src.size()) { size_t q = src.find(' ', p); if (q == std::string::npos) q = src.size(); std::string w = src.substr(p, q - p); std::string trial = line.empty() ? w : line + " " + w; float tw, th; activeMeasure(trial.c_str(), tw, th); if (!line.empty() && tw > 900.f) { text += line + "\n"; line = w; } else line = trial; p = q + 1; } text += line; }
	activeDraw(text.c_str(), vx, vy + off, 0.5f, 0.f, 1.f, 0xFFFFFF00u | (uint32_t)(num * 255.f));
	if (c.waitKey && c.gbtn.sub >= 0) guiDraw(c.gbtn, 1824.f, (float)(984 + (fmodf(c.timer, 1.f) < 0.25f ? 6 : 0)), 0.5f, 0.5f, 1.f, 1.f);
	plat_ui(false);
}
