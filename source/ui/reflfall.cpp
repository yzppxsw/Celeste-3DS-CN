// OverworldReflectionsFall.cs: the mountain scene between CS06_StarJumpEnd and Reflection room 04 (Maddy3D falling through the fog).
// Built from the already ported MountainRenderer / Snow3D / Maddy3D / HiresSnow / FadeWipe (mountain.cpp, overworld.cpp).
// Engine.Scene = scene: the owner (uiUpdate/uiRender, UI_REFLFALL) updates and renders it; returnCallback runs after the FadeWipe, the Level
// (kept alive in the port while the scene runs) is the scene that is returned to.
// Not modelled: nothing of the class itself; MountainRenderer's audio (PlayWhoosh) and the rumble/audio of the level are outside it.
#include "game_internal.h"

struct OverworldReflectionsFall {
	std::function<void()> returnCallback;
	MountainRenderer *mountain = nullptr; HiresSnow *snow = nullptr; Snow3D *snow3d = nullptr; Maddy3D *maddy = nullptr;
	std::vector<Billboard *> billboards;
	MountainCamera startCamera = MountainCamera(V3(-8.f, 12.f, -0.4f), V3(-2.f, 9.f, -0.5f));
	MountainCamera fallCamera = MountainCamera(V3(-10.f, 6.f, -0.4f), V3(-4.25f, 1.5f, -1.25f));
	int routineCoro = -1, fallCoro = -1; FadeWipe *wipe = nullptr; float timeActive = 0.f; bool finished = false;

	OverworldReflectionsFall(std::function<void()> callback): returnCallback(callback) {
		mountain = new MountainRenderer(); // Add(mountain = new MountainRenderer())
		mountain->SnapCamera(-1, MountainCamera(startCamera.Position + v3SafeNormalize(startCamera.Target - startCamera.Position) * 2.f, startCamera.Target));
		snow = new HiresSnow(); snow->ParticleAlpha = 0.f; // Add(new HiresSnow { ParticleAlpha = 0 })
		snow3d = new Snow3D(mountain->Model); // Add(new Snow3D(mountain.Model))
		for (Snow3D::Particle *p : snow3d->particles) billboards.push_back(p);
		maddy = new Maddy3D(mountain); billboards.push_back(maddy); // Add(maddy = new Maddy3D(mountain))
		maddy->Falling();
		routineCoro = coroAlloc(); coros[(size_t)routineCoro].start(routine());
	}
	~OverworldReflectionsFall() {
		for (int c : {routineCoro, fallCoro}) if (c >= 0 && c < (int)coros.size()) coros[(size_t)c].cancel();
		delete wipe; delete snow; delete snow3d; delete maddy; delete mountain; // mountain.Dispose()
	}
	Coro routine() {
		mountain->EaseCamera(-1, startCamera, 0.4f);
		float duration = 4.f;
		maddy->Pos = startCamera.Target;
		for (int i = 0; i < 30; i++) {
			float rx = mvRange(-0.05f, 0.05f), ry = mvRange(-0.05f, 0.05f), rz = mvRange(-0.05f, 0.05f);
			maddy->Pos = startCamera.Target + V3(rx, ry, rz);
			co_await waitSeconds(0.01f);
		}
		co_await waitSeconds(0.1f);
		fallCoro = coroAlloc(); coros[(size_t)fallCoro].start(maddyFall(duration + 0.1f)); // maddy.Add(new Coroutine(MaddyFall(duration + 0.1f)))
		co_await waitSeconds(0.1f);
		mountain->EaseCamera(-1, fallCamera, duration);
		mountain->ForceNearFog = true;
		co_await waitSeconds(duration);
		co_await waitSeconds(0.25f);
		MountainCamera transform(fallCamera.Position + mountain->Model->Forward * 3.f, fallCamera.Target);
		mountain->EaseCamera(-1, transform, 0.5f);
		doReturn();
	}
	Coro maddyFall(float duration) {
		for (float p = 0.f; p < 1.f; p += DT / duration) {
			maddy->Pos = v3Lerp(startCamera.Target, fallCamera.Target, p);
			co_await waitFrame();
		}
	}
	void doReturn() { wipe = new FadeWipe(false, [this]() { finished = true; }); } // new FadeWipe(this, wipeIn: false, ...)
	void update() {
		timeActive += DT; // Scene.BeforeUpdate
		for (int c : {routineCoro, fallCoro}) if (c >= 0 && c < (int)coros.size() && coros[(size_t)c].active) coros[(size_t)c].update();
		snow3d->update(timeActive);
		maddy->update();
		mountain->Update();
		snow->update();
		if (wipe) wipe->update();
	}
	void render() {
		rect(0, 0, UI_W, UI_H, 0x000000FF); // Engine.ClearColor
		mountain->Render(billboards);
		plat_stereo_layer(STEREO_SKY);
		snow->render();
		if (wipe) wipe->renderFit(); // Scene.Wipe renders after the renderers
	}
};
static OverworldReflectionsFall *reflFall = nullptr;
void reflFallBegin(std::function<void()> callback) { delete reflFall; reflFall = new OverworldReflectionsFall(callback); uiMode = UI_REFLFALL; }
void reflFallUpdate() {
	if (!reflFall) { uiMode = UI_PLAY; return; }
	uiHires = true; reflFall->update(); uiHires = false;
	if (reflFall->finished) { // Engine.Scene = returnTo; returnCallback()
		std::function<void()> cb = reflFall->returnCallback;
		delete reflFall; reflFall = nullptr;
		uiMode = UI_PLAY;
		if (cb) cb();
	}
}
void reflFallRender() { uiHires = true; plat_ui(true); if (reflFall) reflFall->render(); plat_ui(false); uiHires = false; }
