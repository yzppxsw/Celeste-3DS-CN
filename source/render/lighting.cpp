// lighting.cpp - LightingRenderer.cs (Celeste 1.4.0.0): Level.Lighting, the darkness of dark rooms (E_DARKROOM, Session.DarkRoomAlpha) and the ambient light.
//
// Original (Level.Render): Gameplay buffer (everything but Background / Foreground / HUD) <- GameplayRenderer; LightingRenderer.Render subtracts the dithered
// (1 - Light) * Alpha from the buffer's premultiplied RGB (GFX.DestinationTransparencySubtract: dst.rgb -= src.rgb, alpha kept); the buffer is then drawn over the
// Background. The Light buffer is cleared to BaseColor (Black) and every VertexLight adds its gradient (white at the centre up to StartRadius, linear to 0 at
// EndRadius; both clamped to 120) times Color * Alpha * InSolidAlphaMultiplier, clamped to 1, then blurred.
// Port: the same buffers as plat_rt targets. The Light buffer is built INVERTED, which is the same arithmetic: it is cleared to Alpha (grey) and each light SUBTRACTS its
// gradient * Alpha (dst - src clamps at 0, = Alpha * (1 - min(1, sum))); it is then subtracted from the gameplay target with RT_BLIT_DARKEN and the gameplay target is drawn over
// the screen (backgrounds already there). A 4-channel 1024x1024 shadow buffer (LightOcclude / solids) is NOT ported: lights shine through walls (clearly missing).
// NOT ported: the Gaussian blur of the Light buffer (nothing sharp to soften without the shadows; the half-resolution buffer is bilinear), the InvertDither
// ordered dither (bands of 1/255 steps instead), VertexLight.InSolid (Solid.DisableLightsInside), LightingRenderer.SetSpotlight. Lights that exist: Player.Light
// (fxlevel.cpp) and the ones entities register each frame through lightingAdd().
//
// Classes (EFFECTS.md): dark rooms / darkness that is darker than the room's ambient level = GAMEPLAY ESSENTIAL (always drawn, cannot be switched off); the ambient
// Lighting.Alpha of ordinary rooms (BaseLightingAlpha, 5-20 %) = COSMETIC (FXP_AMBIENT, default off).
// Memory: two targets (gameplay 320x194 = 512x256 VRAM, light 320x194 or 160x97), freed after 2 s without lighting.
#include "game_internal.h"

// LgLight / lgLights / lightingAdd(): declared in game.cpp next to Lighting.Alpha (entities add their VertexLight to the frame while they draw)

  static bool lgLit = false; // distort.cpp
int fxBaseRt = -1; // what plat_rt_set(-1) means outside a pass: the Level target while bloom is on (bloom.cpp), else the screen
static int lgGp = -2, lgLight = -2, lgLightDiv = 0, lgIdle = 0; static bool lgFailed = false;
static int lgCell = -2, lgTemp = -2; // the shadow cell (256 x 256, Approximate shadows 128 x 128) and the blur temp of the light buffer
static int lgCellDiv = 1; // cell pixels per cell texel (EFFECTS.md "Light shadows, Approximate mode")
static int lgCellWant() { return fxPassApprox(FXP_SHADOWS) ? 2 : 1; }
 // the gameplay target covers the 180 view rows + the screen-fit spare rows (6 above, 7 below, 1 spare); world row 0 is target row 6
static bool lgEssential() { return roomDark(curRoom) || lightAlpha > baseLight() + lightAdd + 0.001f; } // DarkRoom, or darker than the ambient level (cutscene darkness, a transition into a dark room)
void lightingFree() {
	if (lgGp >= 0) plat_rt_free(lgGp);
	if (lgLight >= 0) plat_rt_free(lgLight);
	if (lgCell >= 0) plat_rt_free(lgCell);
	if (lgTemp >= 0) plat_rt_free(lgTemp);
	lgGp = lgLight = lgCell = lgTemp = -2; lgLightDiv = 0; lgFailed = false;
}
// ---- Ambient light, Approximate mode (port option, EFFECTS.md "Ambient light, Approximate mode"): only the cosmetic ambient level; the essential darkness always takes the Original path.
// The Gameplay target and the composite are the Original's. The light buffer, its gradients and the 18-draw Gaussian blur are replaced by the same darkness
// d = max(0, Alpha - sum(light * gradient * Alpha)) per channel, evaluated on the CPU at the corners of a world-aligned 8 px grid and subtracted from the target as
// vertex-coloured triangles (runs of one value merged). No shadows (the Light shadows switch has no effect on it).
static const int AM_CELL = 8, AM_NX = 320 / AM_CELL + 2, AM_NY = LG_H / AM_CELL + 3;
static bool lgApprox = false;
static void ambientDarken(float cx, float cy, float A) { // the current target is the Gameplay target
	static float sum[AM_NY][AM_NX][3]; float xs[AM_NX], ys[AM_NY];
	const float gx = floorf(cx / AM_CELL) * AM_CELL - cx, gy = floorf((cy - (float)LG_TOP) / AM_CELL) * AM_CELL - cy;
	for (int i = 0; i < AM_NX; i++) xs[i] = fminf(fmaxf(gx + (float)(i * AM_CELL), 0.f), (float)VIEW_W);
	for (int j = 0; j < AM_NY; j++) ys[j] = fminf(fmaxf(gy + (float)(j * AM_CELL), -(float)LG_TOP), (float)(LG_H - LG_TOP));
	memset(sum, 0, sizeof sum);
	for (const LgLight &L : lgLights) { // as lightingDrawLight: 1 up to StartRadius, linear to 0 at EndRadius, times Color * Alpha
		float num = L.alpha; if (!L.spot && lgNonSpotMul < 1.f) num *= lgNonSpotMul;
		if (num <= 0.f || (L.color & 0xFFu) == 0 || L.endR < 2.f) continue;
		const float r0 = fminf(fmaxf(L.startR, 0.f), 120.f), r1 = fminf(fmaxf(L.endR, 0.f), 120.f), px = L.x - cx, py = L.y - cy, k = num / 255.f;
		const float col[3] = {(float)(L.color >> 24) * k, (float)((L.color >> 16) & 0xFF) * k, (float)((L.color >> 8) & 0xFF) * k};
		for (int j = 0; j < AM_NY; j++) {
			const float dy = ys[j] - py; if (dy >= r1 || dy <= -r1) continue;
			for (int i = 0; i < AM_NX; i++) {
				const float dx = xs[i] - px; if (dx >= r1 || dx <= -r1) continue;
				const float d2 = dx * dx + dy * dy; if (d2 >= r1 * r1) continue;
				const float g = d2 <= r0 * r0 ? 1.f : (r1 - sqrtf(d2)) / fmaxf(r1 - r0, 0.001f);
				for (int c = 0; c < 3; c++) sum[j][i][c] += col[c] * g;
			}
		}
	}
	static uint32_t q[AM_NY][AM_NX]; // the darkness in 8 bits per channel
	for (int j = 0; j < AM_NY; j++) for (int i = 0; i < AM_NX; i++) {
		uint32_t v = 0; for (int c = 0; c < 3; c++) v = (v << 8) | (uint32_t)(A * fmaxf(1.f - sum[j][i][c], 0.f) * 255.f + 0.5f);
		q[j][i] = v;
	}
	static std::vector<CVtx> tris; tris.clear();
	auto vtx = [&](int i, int j) { const uint32_t v = q[j][i]; return CVtx{xs[i], ys[j], (float)(v >> 16) / 255.f, (float)((v >> 8) & 0xFF) / 255.f, (float)(v & 0xFF) / 255.f, 1.f}; };
	auto flat = [&](int i, int j) { const uint32_t v = q[j][i]; return q[j][i + 1] == v && q[j + 1][i] == v && q[j + 1][i + 1] == v; };
	for (int j = 0; j + 1 < AM_NY; j++) {
		if (ys[j + 1] <= ys[j]) continue;
		for (int i = 0; i + 1 < AM_NX;) {
			int e = i + 1;
			if (flat(i, j)) { while (e + 1 < AM_NX && flat(e, j) && q[j][e] == q[j][i]) e++; if (q[j][i] == 0) { i = e; continue; } } // a run of cells of one value is one quad, fully lit cells none
			if (xs[e] > xs[i]) { const CVtx a = vtx(i, j), b = vtx(e, j), c = vtx(e, j + 1), d = vtx(i, j + 1); tris.insert(tris.end(), {a, b, c, a, c, d}); }
			i = e;
		}
	}
	if (!tris.empty()) plat_color_tris(tris.data(), (int)tris.size(), CT_SUBTRACT);
}
// Level.Render, before the Gameplay buffer is drawn: returns true when the gameplay below goes into the target (call lightingEnd after it)
bool lightingBegin() {
	lgLights.clear();
	lgLit = lightAlpha > 0.f && (lgEssential() || fxPassOn(FXP_AMBIENT));
	lgApprox = lgLit && !lgEssential() && fxPassApprox(FXP_AMBIENT);
	bool want = lgLit || distortWanted(); // the Gameplay target also serves Distort.Render
	if (!want) { if (lgGp != -2 && ++lgIdle > 120) lightingFree(); return false; }
	lgIdle = 0;
	if (lgGp >= 0 && lgLightDiv != fxDivisor()) { lightingFree(); return false; } // the quality changed: inside a frame the old targets are only released at its end, so the new ones wait for the next
	if (lgCell >= 0 && lgCellDiv != lgCellWant()) { lightingFree(); return false; } // the shadow mode changed: as above
	if (lgGp == -2 && !lgFailed) {
		lgLightDiv = fxDivisor();
		lgGp = plat_rt_create(VIEW_W, LG_H); lgLight = plat_rt_create(VIEW_W / lgLightDiv, (LG_H + lgLightDiv - 1) / lgLightDiv);
		if (lgGp < 0 || lgLight < 0) { lightingFree(); lgFailed = true; game_log("lighting: no render target (out of VRAM)"); }
		else { plat_rt_origin(lgGp, 0.f, (float)LG_TOP); plat_rt_origin(lgLight, 0.f, (float)LG_TOP); }
	}
	if (lgGp < 0 || lgLight < 0) return false;
	plat_rt_set(lgGp); plat_rt_clear(0x00000000); plat_rt_base(lgGp); // Clear(Color.Transparent); nested targets (tile cache) return here
	return true;
}
static void lightingDrawLight(std::vector<CVtx> &out, const LgLight &L, float cx, float cy, float A) { // SetGradient: centre + 20 segments (start ring = Color, end ring = transparent)
	float num = L.alpha; if (!L.spot && lgNonSpotMul < 1.f) num *= lgNonSpotMul; // LightingRenderer.BeforeRender: lights other than the spotlight * nonSpotlightAlphaMultiplier
	if (num <= 0.f || (L.color & 0xFFu) == 0 || L.endR < 2.f) return;
	float r0 = fminf(fmaxf(L.startR, 0.f), 120.f), r1 = fminf(fmaxf(L.endR, 0.f), 120.f);
	float px = L.x - cx, py = L.y - cy;
	if (px + r1 < 0.f || py + r1 < -(float)LG_TOP || px - r1 > (float)VIEW_W || py - r1 > (float)VIEW_H + 8.f) return; // outside the view (BeforeRender culls on camera + 320 x 180)
	float k = num * A / 255.f; CVtx c{px, py, (float)(L.color >> 24) * k, (float)((L.color >> 16) & 0xFF) * k, (float)((L.color >> 8) & 0xFF) * k, 1.f};
	CVtx z = c; z.r = z.g = z.b = 0.f;
	const int N = 20; const float TAU = 6.2831853f;
	static float cs[N + 1], sn[N + 1]; static bool csInit = false; // the 21 gradient angles do not depend on the light: segment i's end angle is segment i + 1's start angle (the same expression), so each cos / sin is computed once
	if (!csInit) { csInit = true; for (int i = 0; i <= N; i++) { float a = (float)i / (float)N * TAU; cs[i] = cosf(a); sn[i] = sinf(a); } }
	for (int i = 0; i < N; i++) {
		CVtx i0 = c, i1 = c, o0 = z, o1 = z;
		i0.x = px + cs[i] * r0; i0.y = py + sn[i] * r0; i1.x = px + cs[i + 1] * r0; i1.y = py + sn[i + 1] * r0;
		o0.x = px + cs[i] * r1; o0.y = py + sn[i] * r1; o1.x = px + cs[i + 1] * r1; o1.y = py + sn[i + 1] * r1;
		out.push_back(c); out.push_back(i0); out.push_back(i1);   // inner fan
		out.push_back(i0); out.push_back(o0); out.push_back(o1);  // ring: Color -> transparent
		out.push_back(i0); out.push_back(o1); out.push_back(i1);
	}
}
// ---- shadows (LightingRenderer.ClearDirtyLights / DrawLightGradients / DrawLightOccluders / DrawLight)
// The original keeps one 256x256 cell per light (16 cells x 4 channels of a 1024x1024 buffer): the gradient is drawn with Max, every occluder's
// shadow with Min (0, or 1 - LightOcclude.Alpha), then DrawLight samples the cell times the light's colour. Here one 256x256 cell target is reused
// light after light (the same picture, drawn every frame instead of cached): gradient, shadows, then the cell is subtracted from the inverted light buffer.
static float CELL_U = 1.f; // the cell target is laid out in texels (plat_rt_unit): 1 / lgCellDiv per cell pixel
static std::vector<CVtx> lgTris;
static void lgTri(float ax, float ay, float bx, float by, float qx, float qy, float va, float vb, float vc) { // cell-pixel coordinates, grey values
	lgTris.push_back({ax * CELL_U, ay * CELL_U, va, va, va, 1.f}); lgTris.push_back({bx * CELL_U, by * CELL_U, vb, vb, vb, 1.f}); lgTris.push_back({qx * CELL_U, qy * CELL_U, vc, vc, vc, 1.f});
}
static float lgAngleApproach(float val, float target, float maxMove) { // Calc.AngleApproach
	float d = target - val; while (d > PC_PI) d -= PC_PI * 2.f; while (d < -PC_PI) d += PC_PI * 2.f; // Calc.AngleDiff
	if (fabsf(d) < maxMove) return target;
	return val + fminf(fmaxf(d, -maxMove), maxMove);
}
static void lgOccluder(float lx, float ly, float ax, float ay, float bx, float by, float m) { // SetOccluder: a fan from the edge's first end over an arc of radius 128 to its second end
	float vx = floorf(ax - lx), vy = floorf(ay - ly), wx = floorf(bx - lx), wy = floorf(by - ly); // (edge - light).Floor()
	float num = atan2f(vy, vx), num2 = atan2f(wy, wx);
	float px = 128.f + vx, py = 128.f + vy, curx = 128.f + cosf(num) * 128.f, cury = 128.f + sinf(num) * 128.f;
	while (num != num2) { // the arc in steps of at most PI / 4
		num = lgAngleApproach(num, num2, PC_PI / 4.f);
		float nx = 128.f + cosf(num) * 128.f, ny = 128.f + sinf(num) * 128.f;
		lgTri(px, py, curx, cury, nx, ny, m, m, m);
		curx = nx; cury = ny;
	}
	lgTri(px, py, curx, cury, 128.f + wx, 128.f + wy, m, m, m);
}
static void lgCutout(float lx, float ly, float x, float y, float w, float h, float m) { // SetCutout: the rect, relative to the light
	float x0 = 128.f + x - lx, y0 = 128.f + y - ly, x1 = x0 + w, y1 = y0 + h;
	lgTri(x0, y0, x1, y0, x1, y1, m, m, m); lgTri(x0, y0, x1, y1, x0, y1, m, m, m);
}
// LightOcclude components: (Alpha, bounds) of the entities that have one, when it is visible
static bool lgOccludeOf(const Ent &e, float &alpha, int &l, int &t, int &r, int &b) {
	if (e.removed || !e.visible) return false;
	alpha = 1.f; l = e.l(); t = e.t(); r = e.r(); b = e.b();
	switch (e.type) {
	case E_ZIPMOVER: case E_FALLING: case E_BOSSFALLINGBLOCK: case E_BOSSMOVINGBLOCK: case E_STARJUMP: case E_FLOATY: case E_CRUMBLEWALL: return true;
	case E_PLATEAU: return !e.flag; // CS06_StarJumpEnd: plateau.Remove(plateau.Occluder)
	case E_CLUTTER: case E_CASSETTE: case E_CRUMBLE: if (!e.collidable) return false; if (e.type == E_CRUMBLE) alpha = 0.2f; return true; // ClutterBlockBase enabled; CassetteBlock: Visible = Collidable; CrumblePlatform 0.2
	case E_DASHBLOCK: return !(e.d.flags & 4); // !blendIn (the blend-in kind has an EffectCutout)
	case E_DREAMBLOCK: return !invDreamDash; // only added while the player has no dream dash
	case E_CLOUD: case E_CRUSHBLOCK: case E_MOVINGPLAT: case E_SINKING: case E_SWAPBLOCK: alpha = 0.2f; return true;
	case E_MOVEBLOCK: case E_SWITCHGATE: case E_CRACKED: alpha = 0.5f; return e.collidable || e.type != E_MOVEBLOCK;
	case E_DOOR: { // Rectangle(-1, -24, 2, 24); Visible while the sprite is idle
		if (e.aux < 0 || e.aux >= (int)doors.size() || doors[(size_t)e.aux].sp.currentId != "idle") return false;
		l = (int)e.fx - 1; t = (int)e.fy - 24; r = l + 2; b = t + 24; return true; }
	case E_TRAPDOOR: if (!e.collidable) return false; l = e.startX; t = e.startY + 6; r = l + 24; b = t + 2; return true; // Rectangle(0, 6, 24, 2), hidden once opened
	default: return false;
	}
}
bool lgCutoutOf(const Ent &e, float &alpha) { // EffectCutout components
	if (e.removed || !e.visible) return false;
	alpha = 1.f;
	switch (e.type) {
	case E_COVERUPWALL: return true;
	case E_DASHBLOCK: return (e.d.flags & 4) != 0;
	case E_EXITBLOCK: return e.collidable; // cutout.Alpha = tiles.Alpha (the port draws the tiles only while solid)
	case E_FAKEWALL: return e.collidable;
	default: return false;
	}
}
static bool lgSolid(int tx, int ty) { return solidTile(tx, ty); } // Level.SolidsData.SafeCheck(...) != '0' (outside the map: '0')
static void lgCellShadows(const LgLight &L) { // the occluders of one light into lgTris (cell pixels, the light at (128, 128))
	float lx = L.x, ly = L.y, endR = fminf(fmaxf(L.endR, 0.f), 120.f);
	int rl = (int)(lx - L.endR), rt = (int)(ly - L.endR), rw = (int)L.endR * 2, rh = rw, rr = rl + rw, rb = rt + rh; (void)endR;
	int rcx = rl + rw / 2, rcy = rt + rh / 2; // Rectangle.Center
	for (const Ent &e : ents) {
		float a; int l, t, r, b;
		if (!lgOccludeOf(e, a, l, t, r, b) || a <= 0.f) continue;
		if (!(l < rr && r > rl && t < rb && b > rt)) continue; // Intersects
		l = std::max(l, rl); t = std::max(t, rt); r = std::min(r, rr); b = std::min(b, rb); // ClampTo
		float m = 1.f - a;
		if (b > rt && b < rcy) lgOccluder(lx, ly, (float)l, (float)b, (float)r, (float)b, m);
		if (t < rb && t > rcy) lgOccluder(lx, ly, (float)l, (float)t, (float)r, (float)t, m);
		if (r > rl && r < rcx) lgOccluder(lx, ly, (float)r, (float)t, (float)r, (float)b, m);
		if (l < rr && l > rcx) lgOccluder(lx, ly, (float)l, (float)t, (float)l, (float)b, m);
	}
	int x0 = rl / 8, y0 = rt / 8, nh = rh / 8, nw = rw / 8, x1 = x0 + nw, y1 = y0 + nh; // tile coordinates (C# int division)
	for (int j = y0; j < y0 + nh / 2; j++) for (int k = x0; k < x1; k++) // bottom edges in the upper half
		if (lgSolid(k, j) && !lgSolid(k, j + 1)) { int s = k; do k++; while (k < x1 && lgSolid(k, j) && !lgSolid(k, j + 1)); lgOccluder(lx, ly, (float)(s * 8), (float)((j + 1) * 8), (float)(k * 8), (float)((j + 1) * 8), 0.f); }
	for (int l = x0; l < x0 + nw / 2; l++) for (int m = y0; m < y1; m++) // right edges in the left half
		if (lgSolid(l, m) && !lgSolid(l + 1, m)) { int s = m; do m++; while (m < y1 && lgSolid(l, m) && !lgSolid(l + 1, m)); lgOccluder(lx, ly, (float)((l + 1) * 8), (float)(s * 8), (float)((l + 1) * 8), (float)(m * 8), 0.f); }
	for (int n = y0 + nh / 2; n < y1; n++) for (int k = x0; k < x1; k++) // top edges in the lower half
		if (lgSolid(k, n) && !lgSolid(k, n - 1)) { int s = k; do k++; while (k < x1 && lgSolid(k, n) && !lgSolid(k, n - 1)); lgOccluder(lx, ly, (float)(s * 8), (float)(n * 8), (float)(k * 8), (float)(n * 8), 0.f); }
	for (int l = x0 + nw / 2; l < x1; l++) for (int m = y0; m < y1; m++) // left edges in the right half
		if (lgSolid(l, m) && !lgSolid(l - 1, m)) { int s = m; do m++; while (m < y1 && lgSolid(l, m) && !lgSolid(l - 1, m)); lgOccluder(lx, ly, (float)(l * 8), (float)(s * 8), (float)(l * 8), (float)(m * 8), 0.f); }
	for (const Ent &e : ents) { // EffectCutout
		float a; if (!lgCutoutOf(e, a) || a <= 0.f) continue;
		int l = e.l(), t = e.t(), r = e.r(), b = e.b();
		if (!(l < rr && r > rl && t < rb && b > rt)) continue;
		l = std::max(l, rl); t = std::max(t, rt); r = std::min(r, rr); b = std::min(b, rb);
		lgCutout(lx, ly, (float)l, (float)t, (float)(r - l), (float)(b - t), 1.f - a);
	}
	for (int k = x0; k < x1; k++) for (int n = y0; n < y1; n++) { // FgTilesLightMask: the fg scenery tiles (the fg layer outside the solid cells)
		int mx = k - map.TX, my = n - map.TY;
		if (mx < 0 || my < 0 || mx >= map.W || my >= map.H || map.solid(mx, my)) continue;
		uint16_t v = map.layer(mx, my, 0);
		if (v != 0 && v != 0xFFFF) lgCutout(lx, ly, (float)(k * 8), (float)(n * 8), 8.f, 8.f, 0.f);
	}
}
// one light through the cell: true when it was drawn (false: no cell target, the caller draws the plain gradient)
static bool lightingDrawShadowed(const LgLight &L, float cx, float cy, float A) {
	if (!fxPassOn(FXP_SHADOWS)) return false; // the option is off: the plain gradient
	if (lgCell == -2) { lgCellDiv = lgCellWant(); CELL_U = 1.f / (float)lgCellDiv; lgCell = plat_rt_create(256 / lgCellDiv, 256 / lgCellDiv); if (lgCell < 0) { game_log("lighting: no shadow cell target"); lgCell = -1; } else plat_rt_unit(lgCell); } // laid out in texels (centre 128 cell pixels)
	if (lgCell < 0) return false;
	float num = L.alpha; if (!L.spot && lgNonSpotMul < 1.f) num *= lgNonSpotMul;
	if (num <= 0.f || (L.color & 0xFFu) == 0 || L.endR < 2.f) return true;
	float px = L.x - cx, py = L.y - cy;
	if (px + L.endR < 0.f || py + L.endR < -(float)LG_TOP || px - L.endR > (float)VIEW_W || py - L.endR > (float)VIEW_H + 8.f) return true;
	plat_rt_set(lgCell); plat_rt_clear(0x000000FFu); // ClearDirtyLights: the cell's channel = 0
	lgTris.clear(); // DrawLightGradients: centre and start ring 1, end ring 0, Max
	float r0 = fminf(fmaxf(L.startR, 0.f), 120.f), r1 = fminf(fmaxf(L.endR, 0.f), 120.f);
	const int N = 20;
	static float cs[N + 1], sn[N + 1]; static bool csInit = false; // cos / sin of the 21 angles (i / N * PI * 2, the same for every light): segment i ends where segment i + 1 starts, by the same expression
	if (!csInit) { csInit = true; for (int i = 0; i <= N; i++) { float a = (float)i / (float)N * PC_PI * 2.f; cs[i] = cosf(a); sn[i] = sinf(a); } }
	for (int i = 0; i < N; i++) {
		float s0x = 128.f + cs[i] * r0, s0y = 128.f + sn[i] * r0, s1x = 128.f + cs[i + 1] * r0, s1y = 128.f + sn[i + 1] * r0;
		float e0x = 128.f + cs[i] * r1, e0y = 128.f + sn[i] * r1, e1x = 128.f + cs[i + 1] * r1, e1y = 128.f + sn[i + 1] * r1;
		lgTri(128.f, 128.f, s0x, s0y, s1x, s1y, 1.f, 1.f, 1.f);
		lgTri(s0x, s0y, e0x, e0y, e1x, e1y, 1.f, 0.f, 0.f);
		lgTri(s0x, s0y, e1x, e1y, s1x, s1y, 1.f, 0.f, 1.f);
	}
	plat_color_tris(lgTris.data(), (int)lgTris.size(), CT_MAX);
	lgTris.clear(); lgCellShadows(L); // DrawLightOccluders: Min
	if (!lgTris.empty()) plat_color_tris(lgTris.data(), (int)lgTris.size(), CT_MIN);
	int num2 = 128; while (L.endR <= (float)(num2 / 2)) num2 /= 2; // DrawLight's quad: the smallest power of two half-size that holds EndRadius
	plat_rt_set(lgLight);
	float k = num * A / 255.f;
	plat_rt_blit_sub_tint(lgCell, (float)(128 - num2) * CELL_U, (float)(128 - num2) * CELL_U, (float)(num2 * 2) * CELL_U, (float)(num2 * 2) * CELL_U, px - (float)num2, py - (float)num2, (float)(num2 * 2), (float)(num2 * 2),
	                      (float)(L.color >> 24) * k, (float)((L.color >> 16) & 0xFF) * k, (float)((L.color >> 8) & 0xFF) * k);
	return true;
}
// Level.Render after the Gameplay buffer: Lighting.BeforeRender (Light buffer) + Lighting.Render (darken) + the buffer over the Background (Distort.Render's plain branch)
void lightingEnd(float cx, float cy) {
	float A = fminf(fmaxf(lightAlpha, 0.f), 1.f); // MathHelper.Clamp(Alpha, 0, 1)
	if (lgLit) {
	if (!player.dead) lightingAdd((float)player.x + playerLight.x, (float)player.y + playerLight.y, playerLight.color, playerLight.alpha * playerLight.inSolidAlphaMultiplier, playerLight.startRadius, playerLight.endRadius); // Player.Light
	if (lgApprox) { plat_rt_set(lgGp); ambientDarken(cx, cy, A); }
	else {
	static std::vector<CVtx> v; v.clear();
	plat_rt_set(lgLight); // the Light buffer, inverted: cleared to Alpha, the lights are subtracted
	uint32_t g = (uint32_t)(A * 255.f + 0.5f); plat_rt_clear((g << 24) | (g << 16) | (g << 8) | 0xFFu);
	for (const LgLight &L : lgLights) if (!lightingDrawShadowed(L, cx, cy, A)) lightingDrawLight(v, L, cx, cy, A); // a cell per light (shadows); without the cell target the plain gradient
	plat_rt_set(lgLight);
	if (!v.empty()) plat_color_tris(v.data(), (int)v.size(), CT_SUBTRACT);
	if (lgTemp == -2) { lgTemp = plat_rt_create(VIEW_W / lgLightDiv, (LG_H + lgLightDiv - 1) / lgLightDiv); if (lgTemp < 0) lgTemp = -1; else plat_rt_origin(lgTemp, 0.f, (float)LG_TOP); }
	if (lgTemp >= 0) { // GaussianBlur.Blur(Light, TempA, Light): nine taps across, then down (blurring the inverted buffer is the same: the weights sum to 1)
		plat_rt_set(lgTemp); plat_rt_clear(0x00000000); plat_rt_blur(lgLight, true, 1.f);
		plat_rt_set(lgLight); plat_rt_clear(0x00000000); plat_rt_blur(lgTemp, false, 1.f);
	}
	plat_rt_set(lgGp);
	plat_rt_blit(lgLight, RT_BLIT_DARKEN, 0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H);
	}
	}
	if (distortWanted()) distortApply(lgGp, cx, cy);
	plat_rt_base(fxBaseRt); plat_rt_set(-1);
	plat_rt_blit(lgGp, RT_BLIT_OVER, 0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H);
	lgLights.clear();
}
