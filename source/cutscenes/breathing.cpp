// breathing.cpp - BreathingRumbler + BreathingMinigame (Celeste/BreathingRumbler.cs, BreathingMinigame.cs): the feather-in-a-box panic-attack game of the gondola scene
// (CS04_Gondola, winnable) and the Reflection ending (CS06_StarJumpEnd, not winnable). A HUD-layer entity (1920x1080 space).
// The feather buffer and its smoke: the feather is drawn into a 320 x 180 target (the 1920 x 1080 buffer at 1 / 6), MagicGlow.fx runs on the CPU over its
// read-back into the half-size smoke target, which gets the nine-tap blur and is drawn at White * 0.3 under the feather. MagicGlow (decoded from Effects/MagicGlow.xnb,
// ps_2_0 + its preshader): n = noise(uv * (1, 0.5) + (0, timer * 0.05)) (128 x 128 random RGB, linear wrap); uv' = uv + (n.g - 0.5, n.b - 0.5) * pixel * 2;
// sum = tex(uv') + sum over k = 0..15 of w_k * tex(uv' + (0, (k + 1) * pixel.y * direction)), w = 0.94, 0.88, ... 0.04; out = sum * n.r * 0.5
// (pixel = 3 / the buffer size, in the original 1920 x 1080 uv units; direction = trailSpeed / 100). Input.Rumble does not apply (no rumble on the 3DS).
#include "game_internal.h"

 // Strength is read by the minigame (the rumble itself has no output)

BreathingMg bmg;
static GuiTex bmFeather[4], bmBorder, bmBox, bmSlice, bmHalf0, bmHalf1, bmButton; static bool bmLoaded = false;

static void bmgParticleReset(BreathingMg::Particle &p) { // Particle.Reset
	float num = decoRandF(); num *= num * num * num;
	p.x = decoRandF() * 1920.f; p.y = decoRandF() * 1080.f;
	p.scale = 0.05f + num * (0.8f - 0.05f);
	p.speed = p.scale * decoRandRange(2.f, 8.f);
	p.sine = decoRandFM((float)M_PI * 2.f);
}
static void bmLoad() {
	if (bmLoaded) return; bmLoaded = true;
	for (int i = 0; i < 4; i++) { char n[48]; snprintf(n, sizeof n, "gui/feather/feather%d", i); bmFeather[i].load(n, 256, 256); }
	bmBorder.load("gui/feather/border", 207, 123); bmBox.load("gui/feather/box", 300, 300); bmSlice.load("gui/feather/slice", 512, 128);
	bmHalf0.load("gui/feather/feather_half0", 256, 256); bmHalf1.load("gui/feather/feather_half1", 256, 256); bmButton.load("gui/textboxbutton", 40, 40);
}
// MTexture.Draw(position, origin = justify * size, color = White * alpha, scale, rotation): the gui art is pre-scaled to the 400-unit UI, positions are 1920x1080
static float bmK = 1.f; // 0.8 while drawing into the 320-wide feather target (UI units -> target units)
static void bmDraw(const GuiTex &t, float x, float y, float jx, float jy, float alpha, float sx, float sy, float rot = 0.f) {
	if (t.sub < 0 || alpha <= 0.f) return;
	const Sub &u = subs[t.sub]; drawCalls++; plat_alpha = fminf(alpha, 1.f);
	if (rot != 0.f) plat_draw_rot(u.page, u.x, u.y, u.w, u.h, x * HS * bmK, y * HS * bmK, jx * u.w, jy * u.h, sx * bmK, sy * bmK, rot, 0);
	else plat_draw(u.page, u.x, u.y, u.w, u.h, x * HS * bmK, y * HS * bmK, jx * u.w, jy * u.h, sx * bmK, sy * bmK, 0);
	plat_alpha = 1.f;
}

static Coro bmgFadeTextTo(float v) {
	BreathingMg &m = bmg;
	if (m.textAlpha != v) {
		float from = m.textAlpha;
		for (float p = 0.f; p < 1.f; p += DT * 4.f) { co_await waitFrame(); m.textAlpha = from + (v - from) * p; }
		m.textAlpha = v;
	}
}
static Coro bmgShowText(int num) {
	BreathingMg &m = bmg;
	co_await sub(bmgFadeTextTo(0.f));
	char k[48]; snprintf(k, sizeof k, "CH4_GONDOLA_FEATHER_%d", num); m.text = dialogClean(k);
	co_await waitSeconds(0.1f);
	co_await sub(bmgFadeTextTo(1.f));
	while (!csMenuIn.confirm) co_await waitFrame(); // Input.MenuConfirm.Pressed
	co_await sub(bmgFadeTextTo(0.f));
}
static Coro bmgFadeGameIn() {
	BreathingMg &m = bmg;
	while (m.featherAlpha < 1.f) { m.featherAlpha += DT; co_await waitFrame(); }
	m.featherAlpha = 1.f;
}
static Coro bmgFadeBoxIn() {
	BreathingMg &m = bmg;
	co_await waitSeconds(m.winnable ? 5.f : 2.f);
	while (fabsf(m.feather) > 300.f) co_await waitFrame();
	m.boxEnabled = true; m.sineOn = true; m.sine = StySine(); m.sine.frequency = 0.12f; // Add(sine = new SineWave(0.12f))
	while (m.boxAlpha < 1.f) { m.boxAlpha += DT; co_await waitFrame(); }
	m.boxAlpha = 1.f;
}
static Coro bmgPopFeather() {
	BreathingMg &m = bmg;
	Audio::Play("event:/game/06_reflection/badeline_feather_slice");
	if (m.rumbler) { m.rumbler->removed = true; m.rumbler = nullptr; }
	m.frot = 0.f; m.fluttering = false; // Play("hover"); CenterOrigin(); Y += Height / 2 (the 256x256 frame)
	float cx = m.fx, cy = m.fy + 128.f; // the sprite's origin moves from (128, 0) to its centre
	co_await waitSeconds(0.25f);
	m.sliceVisible = true; // featherSlice: Rotation = Angle((96, 165), (140, 112))
	for (float p = 0.f; p < 1.f; p += DT * 8.f) {
		float yoyo = p <= 0.5f ? p * 2.f : 1.f - (p - 0.5f) * 2.f;
		m.sliceSx = (0.25f + yoyo * 0.75f) * 8.f; m.sliceSy = (0.5f + (1.f - yoyo) * 0.5f) * 8.f;
		m.sliceX = cx + (128.f + (-128.f - 128.f) * p); m.sliceY = cy + (-128.f + (128.f + 128.f) * p);
		co_await waitFrame();
	}
	m.sliceVisible = false;
	levelShake(); csFlash(); // Level.Shake(); Level.Flash(White)
	m.fVisible = false; m.halvesVisible = true;
	for (float p = 0.f; p < 1.f; p += DT) {
		m.halfLX = cx + (-128.f) * p; m.halfLY = cy + (-32.f) * p; m.halfRX = cx + 128.f * p; m.halfRY = cy + 32.f * p;
		m.featherAlpha = 1.f - p;
		co_await waitFrame();
	}
}
static Coro bmgRoutine() {
	BreathingMg &m = bmg;
	m.insideTargetTimer = 1.f;
	for (float p = 0.f; p < 1.f; p += DT) { co_await waitFrame(); if (p > 1.f) p = 1.f; m.bgAlpha = p * 0.65f; }
	if (m.winnable) {
		co_await sub(bmgShowText(1));
		co_await sub(bmgFadeGameIn());
		co_await sub(bmgShowText(2)); co_await sub(bmgShowText(3)); co_await sub(bmgShowText(4)); co_await sub(bmgShowText(5));
	} else co_await sub(bmgFadeGameIn());
	csSideStart(bmgFadeBoxIn());
	float activeBounds = 450.f;
	while (m.stablizedTimer < 30.f) {
		float num = m.stablizedTimer / 30.f;
		bool flag = input.jumpCheck || input.dashHeld || input.moveY < 0; // Input.Jump.Check || Input.Dash.Check || Input.Aim.Value.Y < 0
		if (m.winnable) { Audio::SetMusicParam("calm", num); Audio::SetMusicParam("gondola_idle", num); }
		else if (!m.losing) { float n2 = num / 0.4f; sessAudio.Music.Layer(1, n2); sessAudio.Music.Layer(3, 1.f - n2); sessAudio.Apply(); }
		else { sessAudio.Music.Layer(1, 1.f - m.losingTimer); sessAudio.Music.Layer(3, m.losingTimer); sessAudio.Apply(); }
		if (!m.winnable && m.losing) {
			float iv = m.losingTimer * 10.f; if (fmodf(iv, 0.5f * 2.f) > 0.5f) flag = !flag; // Calc.BetweenInterval(losingTimer * 10, 0.5)
			float ci = m.losingTimer * m.losingTimer * m.losingTimer; activeBounds = 450.f - ci * 200.f;
		}
		if (flag) { if (m.feather > -activeBounds) m.speed -= 280.f * DT; m.particleSpeed -= 2800.f * DT; }
		else { if (m.feather < activeBounds) m.speed += 280.f * DT; m.particleSpeed += 2800.f * DT; }
		m.speed = fmaxf(-200.f, fminf(200.f, m.speed));
		if (m.feather > activeBounds && m.speedMultiplier == 0.f && m.speed > 0.f) m.speed = 0.f;
		if (m.feather < activeBounds && m.speedMultiplier == 0.f && m.speed < 0.f) m.speed = 0.f;
		m.particleSpeed = fmaxf(-1600.f, fminf(120.f, m.particleSpeed));
		m.speedMultiplier = approach(m.speedMultiplier, (((!(m.feather < -activeBounds) || !(m.speed < 0.f)) && (!(m.feather > activeBounds) || !(m.speed > 0.f))) ? 1.f : 0.f), DT * 4.f);
		m.currentTargetBounds = approach(m.currentTargetBounds, 160.f + -60.f * num, DT * 16.f);
		m.feather += m.speed * m.speedMultiplier * DT;
		if (m.boxEnabled) {
			float ci = num * num * num; // Ease.CubeIn(num)
			m.currentTargetCenter = (0.f - m.sine.value) * 300.f * (1.f + (0.f - 1.f) * ci);
			float num3 = m.currentTargetCenter - m.currentTargetBounds, num4 = m.currentTargetCenter + m.currentTargetBounds;
			if (m.feather > num3 && m.feather < num4) {
				m.insideTargetTimer += DT;
				if (m.insideTargetTimer > 0.2f) m.stablizedTimer += DT;
				if (m.rumbler) m.rumbler->strength = 0.3f * (1.f - num);
			} else {
				if (m.insideTargetTimer > 0.2f) m.stablizedTimer = fmaxf(0.f, m.stablizedTimer - 0.5f);
				if (m.stablizedTimer > 0.f) m.stablizedTimer -= 0.5f * DT;
				m.insideTargetTimer = 0.f;
				if (m.rumbler) m.rumbler->strength = 0.5f * (1.f - num);
			}
		} else if (m.rumbler) m.rumbler->strength = 0.2f;
		float target = 0.65f + fminf(1.f, num / 0.8f) * 0.35000002f;
		m.bgAlpha = approach(m.bgAlpha, target, DT);
		m.fx = 960.f; m.fy = 540.f + (m.feather + -128.f);
		bool hover = m.insideTargetTimer > 0.f || !m.boxEnabled;
		if (m.fluttering == hover) { m.fluttering = !hover; m.flutterT = 0.f; } // Play("hover" / "flutter"): restarts only when the animation changes
		m.particleAlpha = approach(m.particleAlpha, 1.f, DT);
		if (!m.winnable && m.stablizedTimer > 12.f) m.losing = true;
		if (m.losing) { m.losingTimer += DT / 5.f; if (m.losingTimer > 1.f) break; }
		co_await waitFrame();
	}
	if (!m.winnable) {
		m.pausing = true;
		while (m.pausing) {
			if (m.rumbler) m.rumbler->strength = approach(m.rumbler->strength, 1.f, 2.f * DT);
			float k = 1.f - powf(0.01f, DT);
			m.fx += (960.f - m.fx) * k; m.fy += (540.f - m.fy) * k;
			m.boxAlpha -= DT * 10.f; m.particleAlpha = m.boxAlpha;
			co_await waitFrame();
		}
		m.losing = false; m.losingTimer = 0.f;
		co_await sub(bmgPopFeather());
	} else {
		m.bgAlpha = 1.f;
		if (m.rumbler) { m.rumbler->removed = true; m.rumbler = nullptr; }
		while (m.boxAlpha > 0.f) { co_await waitFrame(); m.boxAlpha -= DT; m.particleAlpha = m.boxAlpha; }
		m.particleAlpha = 0.f;
		co_await waitSeconds(2.f);
		while (m.featherAlpha > 0.f) { co_await waitFrame(); m.featherAlpha -= DT; }
		co_await waitSeconds(1.f);
	}
	for (m.completed = true; m.bgAlpha > 0.f; m.bgAlpha -= DT * (m.winnable ? 1.f : 10.f)) co_await waitFrame();
	m.active = false; // RemoveSelf
}
static Coro bmgUpdateLoop() { // BreathingMinigame.Update (+ the featherSprite's animation, the first component)
	BreathingMg &m = bmg;
	while (m.active) {
		m.timer += DT;
		m.trailSpeed = approach(m.trailSpeed, m.speed, DT * 200.f * 8.f);
		m.frot = m.waveValue * 0.25f + 0.1f;
		for (BreathingMg::Particle &p : m.particles) {
			p.y += p.speed * m.particleSpeed * DT;
			if (m.particleSpeed > -400.f) p.x += (m.particleSpeed + 400.f) * sinf(p.sine) * 0.1f * DT;
			p.sine += DT;
			if (p.y < -128.f || p.y > 1208.f) { bmgParticleReset(p); p.y = m.particleSpeed < 0.f ? 1208.f : -128.f; }
		}
		if (m.fluttering) m.flutterT += DT;
		co_await waitFrame();
	}
}
static Coro bmgWaveLoop() { // the SineWave components (after the Coroutine in the component list)
	BreathingMg &m = bmg;
	while (m.active) {
		m.waveCounter = fmodf(m.waveCounter + (float)M_PI * 2.f * 0.25f * DT + (float)M_PI * 8.f, (float)M_PI * 8.f); m.waveValue = sinf(m.waveCounter);
		if (m.sineOn) m.sine.update();
		co_await waitFrame();
	}
}
// ---- the feather buffer and the smoke (BreathingMinigame.BeforeRender + the two draws of Render)
static int bmFeatherRt = -2, bmSmokeRt = -2, bmTempRt = -2, bmNoiseTex = -2;
static std::vector<uint32_t> bmFeatherPx, bmSmokePx;
static uint8_t bmNoise[128 * 128][3]; static bool bmNoiseMade = false; // GFX.MagicGlowNoise: Color(NextFloat(), NextFloat(), NextFloat(), 0)
static void bmNoiseAt(float u, float v, float out[3]) { // linear wrap
	float x = u * 128.f - 0.5f, y = v * 128.f - 0.5f; int x0 = (int)floorf(x), y0 = (int)floorf(y); float fx = x - (float)x0, fy = y - (float)y0;
	for (int c = 0; c < 3; c++) {
		auto t = [&](int a, int b) { a &= 127; b &= 127; return (float)bmNoise[b * 128 + a][c] / 255.f; };
		out[c] = (t(x0, y0) * (1 - fx) + t(x0 + 1, y0) * fx) * (1 - fy) + (t(x0, y0 + 1) * (1 - fx) + t(x0 + 1, y0 + 1) * fx) * fy;
	}
}
static void bmFeatherAt(float u, float v, float out[4]) { // the feather target, linear clamp, premultiplied
	const int W = 320, H = 180; float x = u * W - 0.5f, y = v * H - 0.5f; int x0 = (int)floorf(x), y0 = (int)floorf(y); float fx = x - (float)x0, fy = y - (float)y0;
	out[0] = out[1] = out[2] = out[3] = 0.f;
	for (int k = 0; k < 4; k++) {
		int xx = std::min(std::max(x0 + (k & 1), 0), W - 1), yy = std::min(std::max(y0 + (k >> 1), 0), H - 1);
		float w = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy); uint32_t p = bmFeatherPx[(size_t)yy * W + xx];
		out[0] += w * (float)(p >> 24); out[1] += w * (float)((p >> 16) & 255); out[2] += w * (float)((p >> 8) & 255); out[3] += w * (float)(p & 255);
	}
}
static bool bmFeatherPass(const std::function<void()> &drawFeather) {
	if (bmFeatherRt == -2) { bmFeatherRt = plat_rt_create(320, 180); bmSmokeRt = plat_rt_create(160, 90); bmTempRt = plat_rt_create(160, 90); }
	if (bmFeatherRt < 0 || bmSmokeRt < 0 || bmTempRt < 0) return false;
	if (!bmNoiseMade) { bmNoiseMade = true; for (auto &n : bmNoise) for (int c = 0; c < 3; c++) n[c] = (uint8_t)(prFloat() * 255.f); }
	BreathingMg &m = bmg;
	plat_ui(false); plat_rt_set(bmFeatherRt); plat_rt_clear(0x00000000); bmK = 320.f / 400.f; // featherBuffer: Clear(Transparent), the feather pieces
	drawFeather();
	bmK = 1.f;
	static const float Wt[16] = {0.94f, 0.88f, 0.82f, 0.76f, 0.7f, 0.64f, 0.58f, 0.52f, 0.46f, 0.4f, 0.34f, 0.28f, 0.22f, 0.16f, 0.1f, 0.04f};
	// MagicGlow.Render(featherBuffer, timer, -trailSpeed / 200 * 2, Scale(0.5)) into the smoke buffer. GPU gather (plat_rt_glow). Deviation: the per-pixel noise offset of the sample point (about half a
	// texel of the feather buffer, then blurred) is left out.
	bool gpu = false;
	if (glowGpuOn) {
		if (bmNoiseTex == -2) bmNoiseTex = magicGlowNoiseTex(&bmNoise[0][0]);
		if (bmNoiseTex >= 0) {
			const float py = 3.f / 1080.f, dir = m.trailSpeed / 100.f; float off[17], w[17]; off[0] = 0.f; w[0] = 0.5f * 0.3f; // noise.r * alpha (0.5); * 0.3: Render's White * 0.3
			for (int k = 0; k < 16; k++) { off[k + 1] = (float)(k + 1) * py * dir; w[k + 1] = Wt[k] * 0.5f * 0.3f; }
			plat_rt_set(bmSmokeRt); gpu = plat_rt_glow(bmFeatherRt, bmNoiseTex, fmodf(m.timer * 0.05f, 1.f), 17, off, w);
		}
	}
	bool ok = false;
	if (!gpu && plat_rt_read_current()) { bmFeatherPx.resize(320 * 180); bmSmokePx.assign(160 * 90, 0u); ok = plat_rt_read(bmFeatherRt, bmFeatherPx.data()); }
	if (ok) { // the same on the CPU over a read-back
		const float px = 3.f / 1920.f, py = 3.f / 1080.f, dir = m.trailSpeed / 100.f, ease = m.timer * 0.05f;
		// Exact skip: a smoke pixel whose 17 feather samples can only touch empty (all-zero) texels stays 0. sat = summed-area table of the
		// non-empty feather texels; the footprint is widened by the largest noise offset (one px / py either way) and one texel for the filter.
		static std::vector<int> sat; sat.assign(321 * 181, 0);
		for (int y = 0; y < 180; y++) for (int x = 0; x < 320; x++)
			sat[(size_t)(y + 1) * 321 + x + 1] = sat[(size_t)y * 321 + x + 1] + sat[(size_t)(y + 1) * 321 + x] - sat[(size_t)y * 321 + x] + (bmFeatherPx[(size_t)y * 320 + x] != 0);
		auto anyIn = [&](int x0, int y0, int x1, int y1) { // texels [x0, x1] x [y0, y1], clamped like LinearClamp
			x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, 319); y1 = std::min(y1, 179);
			if (x0 > x1 || y0 > y1) return false;
			return sat[(size_t)(y1 + 1) * 321 + x1 + 1] - sat[(size_t)y0 * 321 + x1 + 1] - sat[(size_t)(y1 + 1) * 321 + x0] + sat[(size_t)y0 * 321 + x0] != 0;
		};
		const float span = 16.f * py * dir;
		for (int y = 0; y < 90; y++) for (int x = 0; x < 160; x++) {
			float u = ((float)x + 0.5f) / 160.f, v = ((float)y + 0.5f) / 90.f;
			{
				float ulo = (u - px) * 320.f - 0.5f, uhi = (u + px) * 320.f - 0.5f;
				float vlo = (v - py + fminf(span, 0.f)) * 180.f - 0.5f, vhi = (v + py + fmaxf(span, 0.f)) * 180.f - 0.5f;
				if (!anyIn((int)floorf(ulo), (int)floorf(vlo), (int)floorf(uhi) + 1, (int)floorf(vhi) + 1)) continue; // bmSmokePx is already 0 there
			}
			float n[3]; bmNoiseAt(u, v * 0.5f + ease, n);
			float uu = u + (n[1] - 0.5f) * px * 2.f, vv = v + (n[2] - 0.5f) * py * 2.f;
			float acc[4], t[4]; bmFeatherAt(uu, vv, acc);
			for (int k = 0; k < 16; k++) { bmFeatherAt(uu, vv + (float)(k + 1) * py * dir, t); for (int c = 0; c < 4; c++) acc[c] += t[c] * Wt[k]; }
			float f = n[0] * 0.5f * 0.3f; // * noise.r * alpha (0.5); * 0.3: Render's White * 0.3 (linear: it commutes with the blur)
			auto b8 = [](float v) { return (uint32_t)fminf(fmaxf(v, 0.f), 255.f); };
			bmSmokePx[(size_t)y * 160 + x] = b8(acc[0] * f) << 24 | b8(acc[1] * f) << 16 | b8(acc[2] * f) << 8 | b8(acc[3] * f);
		}
		ok = plat_rt_write(bmSmokeRt, bmSmokePx.data());
	}
	ok = ok || gpu;
	if (ok) {
		plat_rt_set(bmTempRt); plat_rt_clear(0x00000000); plat_rt_blur(bmSmokeRt, true, 1.f); // GaussianBlur.Blur(smoke, temp, smoke)
		plat_rt_set(bmSmokeRt); plat_rt_clear(0x00000000); plat_rt_blur(bmTempRt, false, 1.f);
	}
	plat_rt_set(-1); plat_ui(true);
	if (ok) plat_rt_blit(bmSmokeRt, RT_BLIT_OVER, 0.f, 0.f, 1920.f * HS, 1080.f * HS);
	plat_rt_blit(bmFeatherRt, RT_BLIT_OVER, 0.f, 0.f, 1920.f * HS, 1080.f * HS);
	return true;
}
void bmgHud() { // BreathingMinigame.Render (HUD layer)
	BreathingMg &m = bmg;
	if (!m.active) return;
	uiHires = true; plat_ui(true);
	rect(-10.f * HS, -10.f * HS, 1940.f * HS, 1100.f * HS, (uint32_t)(fminf(fmaxf(m.bgAlpha, 0.f), 1.f) * 255.f));
	if (!pauseMenu.on) { // !FrozenOrPaused && RetryPlayerCorpse == null && !SkippingCutscene
		float val = m.insideTargetTimer > 0.2f ? 1.f : 0.6f;
		float sx = (bmBorder.fw * 2.f - 32.f) / bmBox.fw, sy = (m.currentTargetBounds * 2.f - 32.f) / bmBox.fh;
		bmDraw(bmBox, 960.f, 540.f + m.currentTargetCenter, 0.5f, 0.5f, m.boxAlpha * 0.25f, sx, sy);
		bmDraw(bmBorder, 960.f - bmBorder.fw, 540.f + m.currentTargetCenter - m.currentTargetBounds, 0.f, 0.f, val * m.boxAlpha, 1.f, 1.f);
		bmDraw(bmBorder, 960.f + bmBorder.fw, 540.f + m.currentTargetCenter + m.currentTargetBounds, 0.f, 0.f, val * m.boxAlpha, -1.f, -1.f);
		// the feather buffer: the sprite (Justify (0.5, 0)), the slice and the two halves
		float jx = 0.f, jy = 0.f;
		if (m.losing) { // Position += SafeNormalize((Random.Range(-1, 1), Random.Range(-1, 1))) * losingTimer * 10; Rotation += Range(-1, 1) * losingTimer * 0.1
			float rx = (float)(decoRandI(2) - 1), ry = (float)(decoRandI(2) - 1), l = sqrtf(rx * rx + ry * ry);
			if (l > 0.f) { jx = rx / l * m.losingTimer * 10.f; jy = ry / l * m.losingTimer * 10.f; }
		}
		float fa = m.featherAlpha;
		auto drawFeather = [&]() {
			if (m.fVisible) {
				int fr = m.fluttering ? ((int)(m.flutterT / 0.1f)) & 3 : 0;
				bmDraw(bmFeather[fr], m.fx + jx, m.fy + jy, 0.5f, 0.f, fa, 1.f, 1.f, m.frot);
			}
			if (m.sliceVisible) bmDraw(bmSlice, m.sliceX, m.sliceY, 0.5f, 0.5f, 1.f, m.sliceSx, m.sliceSy, atan2f(112.f - 165.f, 140.f - 96.f));
			if (m.halvesVisible) { bmDraw(bmHalf0, m.halfLX, m.halfLY, 0.5f, 0.5f, fa, 1.f, 1.f); bmDraw(bmHalf1, m.halfRX, m.halfRY, 0.5f, 0.5f, fa, 1.f, 1.f); }
		};
		if (!bmFeatherPass(drawFeather)) drawFeather(); // no targets: the feather alone
		// the snow particles (OVR snow, centred, White * 0.5 * particleAlpha), stretched while the speed is negative
		float pvx = 1.f, pvy = 1.f; if (m.particleSpeed < 0.f) { pvx = fminf(1.f, 1.f / (-m.particleSpeed * 0.004f)); pvy = fmaxf(1.f, 1.f * -m.particleSpeed * 0.004f); }
		static GuiTex snowTex; static bool snowInit = false; if (!snowInit) { snowInit = true; snowTex.load("ovr/snow", 254, 254); }
		for (const BreathingMg::Particle &p : m.particles) bmDraw(snowTex, p.x, p.y, 0.5f, 0.5f, 0.5f * m.particleAlpha, p.scale * pvx, p.scale * pvy);
		if (!m.text.empty() && m.textAlpha > 0.f) activeDraw(m.text.c_str(), 960.f, 920.f, 0.5f, 0.5f, 1.f, 0xFFFFFF00u | (uint32_t)(fminf(m.textAlpha, 1.f) * 255.f));
		if (!m.text.empty() && m.textAlpha >= 1.f) {
			float w, h; activeMeasure(m.text.c_str(), w, h);
			bmDraw(bmButton, (1920.f + w) / 2.f + 40.f, 920.f + h / 2.f - 16.f + (fmodf(m.timer, 1.f) < 0.25f ? 6.f : 0.f), 0.5f, 0.5f, 1.f, 1.f, 1.f);
		}
	}
	plat_ui(false); uiHires = false;
}

void bmgStart(bool winnable, BreathingRumbler *rumbler) { // Scene.Add(new BreathingMinigame(winnable, rumbler))
	bmLoad();
	bmg = BreathingMg(); bmg.winnable = winnable; bmg.rumbler = rumbler; bmg.active = true;
	for (BreathingMg::Particle &p : bmg.particles) bmgParticleReset(p);
	bmg.particleSpeed = 120.f;
	csSideStart(bmgUpdateLoop());
	csSideStart(bmgRoutine());
	csSideStart(bmgWaveLoop());
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerBreathingHooks() {
	csHudHooks.push_back(bmgHud);
}
