// mountain.cpp - the Overworld mountain, ported from the decompile: MountainCamera, MountainState, Skybox, Ring, Billboard, MountainModel,
// MountainRenderer, MountainWipe, Maddy3D, Snow3D, MoonParticle3D (Celeste/*.cs) plus the XNA Vector3/Quaternion/Matrix operations they use.
// Rendering goes through the plat3d_* backend (citro3d on the 3DS, a software rasterizer on the host); matrices are XNA row-vector matrices.
//
// Differences from the decompile, all forced by the target:
//  - the mountain draws straight into the view instead of the 1920x1080 "mountain-a" render target; the GaussianBlur composite over it
//    (MountainModel.blurA/blurB) is done on the CPU from the read-back view (mountainBlur in overworld.cpp, option FXP_MOUNTAINBLUR);
//  - Input.MountainAim (right stick) has no 3DS binding: the user camera offset stays zero;
//  - the debug free camera / debug points (PlayMode.Debug) are not part of a normal build;
//  - textures are resized to power-of-two <= 1024 (tools/mountain_assets.py); UVs are unchanged;
//  - Audio: the camera whoosh sfx (MountainRenderer.PlayWhoosh) plays.
#include "game_internal.h"

// ------------------------------------------------------------------ XNA math
V3 operator+(V3 a, V3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
V3 operator-(V3 a, V3 b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
V3 operator-(V3 a) { return V3(-a.x, -a.y, -a.z); }
V3 operator*(V3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
V3 operator*(float s, V3 a) { return a * s; }
bool operator==(V3 a, V3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool operator!=(V3 a, V3 b) { return !(a == b); }
float v3Len(V3 a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }
static float v3Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 v3Cross(V3 a, V3 b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static V3 v3Norm(V3 a) { float l = v3Len(a); return V3(a.x / l, a.y / l, a.z / l); }
V3 v3SafeNormalize(V3 a) { return a == V3() ? V3() : v3Norm(a); } // Calc.SafeNormalize(Vector3)
V3 v3Lerp(V3 a, V3 b, float t) { return V3(owLerp(a.x, b.x, t), owLerp(a.y, b.y, t), owLerp(a.z, b.z, t)); }
const V3 V3_FORWARD(0, 0, -1), V3_LEFT(-1, 0, 0), V3_UP(0, 1, 0), V3_DOWN(0, -1, 0);

 // default(Quaternion) is all zero
Quat qConj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
V3 v3TransformQ(V3 v, Quat q) { // Vector3.Transform(Vector3, Quaternion)
	float x2 = q.x + q.x, y2 = q.y + q.y, z2 = q.z + q.z;
	float wx2 = q.w * x2, wy2 = q.w * y2, wz2 = q.w * z2, xx2 = q.x * x2, xy2 = q.x * y2, xz2 = q.x * z2, yy2 = q.y * y2, yz2 = q.y * z2, zz2 = q.z * z2;
	return V3(v.x * (1.f - yy2 - zz2) + v.y * (xy2 - wz2) + v.z * (xz2 + wy2), v.x * (xy2 + wz2) + v.y * (1.f - xx2 - zz2) + v.z * (yz2 - wx2),
	          v.x * (xz2 - wy2) + v.y * (yz2 + wx2) + v.z * (1.f - xx2 - yy2));
}
V3 qForward(Quat q) { return v3TransformQ(V3_FORWARD, qConj(q)); } // QuaternionExt.Forward / Left / Up
V3 qLeft(Quat q) { return v3TransformQ(V3_LEFT, qConj(q)); }
V3 qUp(Quat q) { return v3TransformQ(V3_UP, qConj(q)); }
Quat qSlerp(Quat a, Quat b, float t) { // Quaternion.Slerp
	float num2 = t, num = 1.f - t, num4 = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, num3;
	bool flag = false;
	if (num4 < 0.f) { flag = true; num4 = -num4; }
	if (num4 > 0.999999f) { num3 = num; num2 = flag ? -t : t; }
	else {
		float num5 = acosf(num4), num6 = 1.f / sinf(num5);
		num3 = sinf(num * num5) * num6;
		num2 = flag ? -sinf(t * num5) * num6 : sinf(t * num5) * num6;
	}
	return {num3 * a.x + num2 * b.x, num3 * a.y + num2 * b.y, num3 * a.z + num2 * b.z, num3 * a.w + num2 * b.w};
}

 // XNA Matrix, row-major M11..M44
Mat matIdentity() { Mat r = {}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f; return r; }
Mat matMul(const Mat &a, const Mat &b) { // a * b (a is applied first to row vectors)
	Mat r;
	for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i * 4 + j] = a.m[i * 4] * b.m[j] + a.m[i * 4 + 1] * b.m[4 + j] + a.m[i * 4 + 2] * b.m[8 + j] + a.m[i * 4 + 3] * b.m[12 + j];
	return r;
}
Mat matTranslation(V3 t) { Mat r = matIdentity(); r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
Mat matScale(float s) { Mat r = matIdentity(); r.m[0] = r.m[5] = r.m[10] = s; return r; }
Mat matRotX(float a) { Mat r = matIdentity(); float c = cosf(a), s = sinf(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
Mat matRotY(float a) { Mat r = matIdentity(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
Mat matRotZ(float a) { Mat r = matIdentity(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
Mat matFromQuat(Quat q) { // Matrix.CreateFromQuaternion
	float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, zw = q.z * q.w, zx = q.z * q.x, yw = q.y * q.w, yz = q.y * q.z, xw = q.x * q.w;
	Mat r = matIdentity();
	r.m[0] = 1.f - 2.f * (yy + zz); r.m[1] = 2.f * (xy + zw); r.m[2] = 2.f * (zx - yw);
	r.m[4] = 2.f * (xy - zw); r.m[5] = 1.f - 2.f * (zz + xx); r.m[6] = 2.f * (yz + xw);
	r.m[8] = 2.f * (zx + yw); r.m[9] = 2.f * (yz - xw); r.m[10] = 1.f - 2.f * (yy + xx);
	return r;
}
static Mat matLookAt(V3 pos, V3 target, V3 up) { // Matrix.CreateLookAt (right handed)
	V3 z = v3Norm(pos - target), x = v3Norm(v3Cross(up, z)), y = v3Cross(z, x);
	Mat r = matIdentity();
	r.m[0] = x.x; r.m[1] = y.x; r.m[2] = z.x; r.m[4] = x.y; r.m[5] = y.y; r.m[6] = z.y; r.m[8] = x.z; r.m[9] = y.z; r.m[10] = z.z;
	r.m[12] = -v3Dot(x, pos); r.m[13] = -v3Dot(y, pos); r.m[14] = -v3Dot(z, pos);
	return r;
}
static Quat qFromMatrix(const Mat &m) { // Quaternion.CreateFromRotationMatrix
	float m11 = m.m[0], m12 = m.m[1], m13 = m.m[2], m21 = m.m[4], m22 = m.m[5], m23 = m.m[6], m31 = m.m[8], m32 = m.m[9], m33 = m.m[10];
	Quat q; float num8 = m11 + m22 + m33;
	if (num8 > 0.f) { float n = sqrtf(num8 + 1.f); q.w = n * 0.5f; n = 0.5f / n; q.x = (m23 - m32) * n; q.y = (m31 - m13) * n; q.z = (m12 - m21) * n; }
	else if (m11 >= m22 && m11 >= m33) { float n7 = sqrtf(1.f + m11 - m22 - m33), n4 = 0.5f / n7; q.x = 0.5f * n7; q.y = (m12 + m21) * n4; q.z = (m13 + m31) * n4; q.w = (m23 - m32) * n4; }
	else if (m22 > m33) { float n6 = sqrtf(1.f + m22 - m11 - m33), n3 = 0.5f / n6; q.x = (m21 + m12) * n3; q.y = 0.5f * n6; q.z = (m32 + m23) * n3; q.w = (m31 - m13) * n3; }
	else { float n5 = sqrtf(1.f + m33 - m11 - m22), n2 = 0.5f / n5; q.x = (m31 + m13) * n2; q.y = (m32 + m23) * n2; q.z = 0.5f * n5; q.w = (m12 - m21) * n2; }
	return q;
}
Quat qLookAt(V3 from, V3 to, V3 up) { return qFromMatrix(matLookAt(from, to, up)); }   // QuaternionExt.LookAt(from, to, up)
Quat qLookDir(V3 dir, V3 up) { return qFromMatrix(matLookAt(V3(), dir, up)); }        // QuaternionExt.LookAt(direction, up)

// Calc helpers used by the mountain
float calcAngleDiff(float a, float b) {
	float n = b - a;
	while (n > (float)M_PI) n -= (float)M_PI * 2.f;
	while (n <= -(float)M_PI) n += (float)M_PI * 2.f;
	return n;
}
float calcAngleLerp(float a, float b, float t) { return a + calcAngleDiff(a, b) * t; }
float calcLerpClamp(float a, float b, float t) { return owLerp(a, b, fminf(fmaxf(t, 0.f), 1.f)); }
float calcClampedMap(float v, float mn, float mx, float nmn, float nmx) { return fminf(fmaxf((v - mn) / (mx - mn), 0.f), 1.f) * (nmx - nmn) + nmn; }
float calcMap(float v, float mn, float mx, float nmn, float nmx) { return (v - mn) / (mx - mn) * (nmx - nmn) + nmn; }
float calcYoYo(float v) { return v <= 0.5f ? v * 2.f : 1.f - (v - 0.5f) * 2.f; }
float mvRange(float lo, float hi) { return lo + owRandFloat(hi - lo); }

 // XNA Color (premultiplied components 0..1)
Col colHex(uint32_t rgb) { return {((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1.f}; }
Col colScale(Col c, float s) { return {c.r * s, c.g * s, c.b * s, c.a * s}; }
Col colLerp(Col a, Col b, float t) { return {owLerp(a.r, b.r, t), owLerp(a.g, b.g, t), owLerp(a.b, b.b, t), owLerp(a.a, b.a, t)}; }
const Col COL_WHITE = {1, 1, 1, 1}, COL_TRANSPARENT = {0, 0, 0, 0};

// ------------------------------------------------------------------ MountainCamera

// ------------------------------------------------------------------ AreaData views (Overworld/AreaViews.xml, converted to mtn_views.txt)
std::vector<AreaView> areaViews;
void areaViewsLoad() {
	if (!areaViews.empty()) return;
	size_t n; uint8_t *d = plat_load("mtn_views.txt", &n);
	if (!d) return;
	std::string txt((const char *)d, n); free(d);
	size_t p = 0;
	while (p < txt.size()) {
		size_t e = txt.find('\n', p); if (e == std::string::npos) e = txt.size();
		float f[24]; int id, state;
		if (sscanf(txt.substr(p, e - p).c_str(), "%d %d %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", &id, &state, f, f + 1, f + 2, f + 3, f + 4, f + 5, f + 6, f + 7, f + 8,
		           f + 9, f + 10, f + 11, f + 12, f + 13, f + 14, f + 15, f + 16, f + 17, f + 18) == 21) {
			if ((int)areaViews.size() <= id) areaViews.resize(id + 1);
			AreaView &a = areaViews[id];
			a.state = state;
			a.idle = MountainCamera(V3(f[0], f[1], f[2]), V3(f[3], f[4], f[5]));
			a.select = MountainCamera(V3(f[6], f[7], f[8]), V3(f[9], f[10], f[11]));
			a.zoom = MountainCamera(V3(f[12], f[13], f[14]), V3(f[15], f[16], f[17]));
			a.cursor = V3(f[18], f[19], f[20]);
		}
		p = e + 1;
	}
}

// ------------------------------------------------------------------ MTN (mountain assets)
MtnAssets mtn;
void mtnRelease() { plat3d_release(); mtn = MtnAssets(); } // overworldEnd: the mountain textures / meshes leave the linear heap with the Overworld
void MtnAssets::load() { // MTN.Load + MTN.LoadData (ObjModel.Create on the converted .obj.export data)
	if (loaded) return;
	loaded = true;
	for (int i = 0; i < 3; i++) {
		char nm[32];
		snprintf(nm, sizeof nm, "mtn_terrain%d", i); terrain[i] = plat3d_texture(nm);
		snprintf(nm, sizeof nm, "mtn_buildings%d", i); buildings[i] = plat3d_texture(nm);
		snprintf(nm, sizeof nm, "mtn_skybox%d", i); skybox[i] = plat3d_texture(nm);
	}
	moonTex = plat3d_texture("mtn_moon"); fogTex = plat3d_texture("mtn_fog");
	size_t n; uint8_t *d = plat_load("mtn_models.bin", &n);
	if (!d || n < 8 || memcmp(d, "MMDL", 4)) { free(d); return; }
	uint32_t count; memcpy(&count, d + 4, 4);
	size_t p = 8;
	for (uint32_t i = 0; i < count; i++) {
		char name[17] = {}; memcpy(name, d + p, 16); uint32_t nv; memcpy(&nv, d + p + 16, 4); p += 20;
		std::vector<float> v(nv * 5); memcpy(v.data(), d + p, nv * 20); p += nv * 20;
		for (uint32_t k = 0; k < nv; k++) v[k * 5 + 4] = 1.f - v[k * 5 + 4]; // MountainRender.fx samples (u, 1 - v)
		int m = plat3d_mesh(v.data(), (int)nv);
		if (!strcmp(name, "mountain")) meshTerrain = m; else if (!strcmp(name, "buildings")) meshBuildings = m;
		else if (!strcmp(name, "mountain_wall")) meshWall = m; else if (!strcmp(name, "moon")) meshMoon = m; else if (!strcmp(name, "bird")) meshBird = m;
	}
	free(d);
}

// ------------------------------------------------------------------ Billboard
 // MTexture on a 3D texture: LeftUV / TopUV / RightUV / BottomUV

// ------------------------------------------------------------------ Skybox

// ------------------------------------------------------------------ Ring

// ------------------------------------------------------------------ MountainState

// ------------------------------------------------------------------ MountainModel

void MountainModel::DrawBillboards(const Mat &view, const std::vector<Billboard *> &billboards) {
	Quat q = qLookAt(V3(), Forward, V3_UP);
	V3 left = v3TransformQ(V3_LEFT, qConj(q)), up = v3TransformQ(V3_UP, qConj(q));
	static std::vector<Vtx3> batch; batch.clear();
	if (batch.capacity() < 6 * billboards.size()) batch.reserve(6 * billboards.size());
	int batchTex = -1;
	auto flush = [&]() {
		if (batchTex >= 0 && !batch.empty()) {
			P3State st; st.mode = P3_TEXTURE; st.cull = P3_CULL_NONE; st.blend = true; st.depthWrite = false; // DepthStencilState.DepthRead
			plat3d_draw_dyn(view.m, batch.data(), (int)batch.size(), st, batchTex, -1);
		}
		batch.clear();
	};
	for (Billboard *bb : billboards) {
		if ((bb->entityVisible && !*bb->entityVisible) || !bb->Visible) continue;
		if (bb->BeforeRender) bb->BeforeRender();
		if (bb->SizeX == 0.f || bb->SizeY == 0.f || bb->ScaleX == 0.f || bb->ScaleY == 0.f || bb->Texture.tex < 0) continue;
		V3 pos = bb->Position, v3 = left * (bb->SizeX * bb->ScaleX), v4 = up * (bb->SizeY * bb->ScaleY), v5 = -v3, v6 = -v4;
		if (bb->Texture.tex != batchTex) { flush(); batchTex = bb->Texture.tex; }
		const BTex &t = bb->Texture; const Col &c = bb->Color;
		auto mk = [&](V3 p, float u, float v) { return Vtx3{p.x, p.y, p.z, u, v, c.r, c.g, c.b, c.a}; };
		Vtx3 a = mk(pos + v3 + v6, t.l, t.b), b = mk(pos + v3 + v4, t.l, t.t), cc = mk(pos + v5 + v4, t.r, t.t), d = mk(pos + v5 + v6, t.r, t.b);
		batch.push_back(a); batch.push_back(b); batch.push_back(cc);
		batch.push_back(a); batch.push_back(cc); batch.push_back(d);
	}
	flush();
}

// ------------------------------------------------------------------ MountainRenderer
MountainCamera mountainTarget() { return MountainCamera(V3(0.f, 12.f, 24.f), MountainRenderer::RotateLookAt()); } // OuiTitleScreen.MountainTarget

// ------------------------------------------------------------------ Maddy3D

// ------------------------------------------------------------------ Snow3D

// ------------------------------------------------------------------ MoonParticle3D
