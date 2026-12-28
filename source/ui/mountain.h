// mountain.h - declarations from ui/mountain.cpp that other modules use.
#pragma once

struct V3 { float x = 0, y = 0, z = 0; V3() {} V3(float x_, float y_, float z_): x(x_), y(y_), z(z_) {} };
V3 operator+(V3 a, V3 b);
V3 operator-(V3 a, V3 b);
V3 operator-(V3 a);
V3 operator*(V3 a, float s);
V3 operator*(float s, V3 a);
bool operator==(V3 a, V3 b);
bool operator!=(V3 a, V3 b);
float v3Len(V3 a);
V3 v3SafeNormalize(V3 a);
V3 v3Lerp(V3 a, V3 b, float t);
extern const V3 V3_FORWARD, V3_LEFT, V3_UP, V3_DOWN;
struct Quat { float x = 0, y = 0, z = 0, w = 0; };
Quat qConj(Quat q);
V3 v3TransformQ(V3 v, Quat q);
V3 qForward(Quat q);
V3 qLeft(Quat q);
V3 qUp(Quat q);
Quat qSlerp(Quat a, Quat b, float t);
struct Mat { float m[16]; };
Mat matIdentity();
Mat matMul(const Mat &a, const Mat &b);
Mat matTranslation(V3 t);
Mat matScale(float s);
Mat matRotX(float a);
Mat matRotY(float a);
Mat matRotZ(float a);
Mat matFromQuat(Quat q);
Quat qLookAt(V3 from, V3 to, V3 up);
Quat qLookDir(V3 dir, V3 up);
float calcAngleDiff(float a, float b);
float calcAngleLerp(float a, float b, float t);
float calcLerpClamp(float a, float b, float t);
float calcClampedMap(float v, float mn, float mx, float nmn = 0.f, float nmx = 1.f);
float calcMap(float v, float mn, float mx, float nmn = 0.f, float nmx = 1.f);
float calcYoYo(float v);
float mvRange(float lo, float hi);
struct Col { float r = 0, g = 0, b = 0, a = 0; };
Col colHex(uint32_t rgb);
Col colScale(Col c, float s);
Col colLerp(Col a, Col b, float t);
extern const Col COL_WHITE , COL_TRANSPARENT;
struct MountainCamera {
	V3 Position, Target; Quat Rotation;
	MountainCamera() {}
	MountainCamera(V3 pos, V3 target): Position(pos), Target(target), Rotation(qLookAt(pos, target, V3_UP)) {}
	void LookAt(V3 pos) { Target = pos; Rotation = qLookAt(Position, Target, V3_UP); }
};
struct AreaView { int state = 0; MountainCamera idle, select, zoom; V3 cursor; };
extern std::vector<AreaView> areaViews;
void areaViewsLoad();
struct MtnAssets {
	bool loaded = false;
	int terrain[3], buildings[3], skybox[3], moonTex = -1, fogTex = -1;
	int starSky = -1, stars = -1, starStream = -1; bool starsLoaded = false;
	int meshTerrain = -1, meshBuildings = -1, meshWall = -1, meshMoon = -1, meshBird = -1;
	std::map<std::string, int> shared; // MTN / OVR atlas textures: loaded once and shared by every MountainModel, Maddy3D, Snow3D and MoonParticle3D (atlas.Dispose is never called)
	int sharedTex(const char *name) { auto it = shared.find(name); if (it != shared.end()) return it->second; return shared[name] = plat3d_texture(name); }
	void load();
	void loadStars() { if (starsLoaded) return; starsLoaded = true; starSky = plat3d_texture("mtn_space"); stars = plat3d_texture("mtn_stars"); starStream = plat3d_texture("mtn_starstream"); }
};
extern MtnAssets mtn;
void mtnRelease();
struct BTex { int tex = -1; float l = 0, t = 0, r = 1, b = 1; };
struct Billboard {
	BTex Texture; V3 Position; Col Color = COL_WHITE; float SizeX = 1, SizeY = 1, ScaleX = 1, ScaleY = 1;
	std::function<void()> BeforeRender; bool Visible = true; const bool *entityVisible = nullptr;
	virtual ~Billboard() {}
	virtual void update() {}
};
struct Skybox {
	Vtx3 Verts[30]; int tex = -1;
	static void addFace(Vtx3 *verts, int face, float l, float t, float r, float b, V3 a, V3 bb, V3 c, V3 d) {
		auto mk = [](V3 p, float u, float v) { return Vtx3{p.x, p.y, p.z, u, v, 1, 1, 1, 1}; };
		int n = face * 6;
		verts[n++] = mk(a, l, t); verts[n++] = mk(bb, r, t); verts[n++] = mk(c, r, b);
		verts[n++] = mk(a, l, t); verts[n++] = mk(c, r, b); verts[n++] = mk(d, l, b);
	}
	Skybox(int texture, float size = 25.f): tex(texture) {
		V3 v1(-size, size, -size), v2(size, size, -size), v3(size, size, size), v4(-size, size, size);
		V3 v5(-size, -size, -size), v6(size, -size, -size), v7(size, -size, size), v8(-size, -size, size);
		// the 4096x820 strip: subtextures at x = 0, 820, 2460, 1640, 3280 (the last is clipped to 816 wide); AddFace insets the UVs by one pixel
		const float W = 4096.f, H = 820.f;
		auto uvs = [&](int x, int w, float &l, float &t, float &r, float &b) { l = (x + 1) / W; t = 1.f / H; r = (x + w - 1) / W; b = (H - 1.f) / H; };
		float l, t, r, b;
		uvs(0, 820, l, t, r, b); addFace(Verts, 0, l, t, r, b, v1, v2, v3, v4);
		uvs(2460, 820, l, t, r, b); addFace(Verts, 1, l, t, r, b, v2, v1, v5, v6);
		uvs(820, 820, l, t, r, b); addFace(Verts, 2, l, t, r, b, v4, v3, v7, v8);
		uvs(3280, 816, l, t, r, b); addFace(Verts, 3, l, t, r, b, v3, v2, v6, v7);
		uvs(1640, 820, l, t, r, b); addFace(Verts, 4, l, t, r, b, v1, v4, v8, v5);
	}
	void draw(const Mat &view, Col color, bool depthOff) { // Skybox.Draw: cull none, linear clamp, alpha blend
		for (Vtx3 &v : Verts) { v.r = color.r; v.g = color.g; v.b = color.b; v.a = color.a; }
		P3State st; st.mode = P3_TEXTURE; st.cull = P3_CULL_NONE; st.blend = true; st.depthTest = !depthOff; st.depthWrite = !depthOff;
		plat3d_draw_dyn(view.m, Verts, 30, st, tex, -1);
	}
};
struct Ring {
	std::vector<Vtx3> Verts; int tex = -1; Col TopColor, BotColor;
	Ring(float top, float bottom, float distance, float wavy, int steps, Col topColor, Col botColor, int texture, float texScale = 1.f): tex(texture), TopColor(topColor), BotColor(botColor) {
		Verts.resize(steps * 6);
		float num = (1.f - texScale) * 0.5f + 0.01f, num2 = 1.f - (1.f - texScale) * 0.5f;
		for (int i = 0; i < steps; i++) {
			float num3 = (float)(i - 1) / (float)steps, num4 = (float)i / (float)steps;
			float ax = cosf(num3 * ((float)M_PI * 2.f)) * distance, ay = sinf(num3 * ((float)M_PI * 2.f)) * distance;
			float bx = cosf(num4 * ((float)M_PI * 2.f)) * distance, by = sinf(num4 * ((float)M_PI * 2.f)) * distance;
			float num5 = 0.f, num6 = 0.f;
			if (wavy > 0.f) {
				num5 = sinf(num3 * ((float)M_PI * 2.f) * 3.f + wavy) * fabsf(top - bottom) * 0.4f;
				num6 = sinf(num4 * ((float)M_PI * 2.f) * 3.f + wavy) * fabsf(top - bottom) * 0.4f;
			}
			Vtx3 *v = &Verts[i * 6];
			auto mk = [](float x, float y, float z, float u, float vv, Col c) { return Vtx3{x, y, z, u, vv, c.r, c.g, c.b, c.a}; };
			v[0] = mk(ax, top + num5, ay, num3 * texScale, num, topColor);
			v[1] = mk(bx, top + num6, by, num4 * texScale, num, topColor);
			v[2] = mk(bx, bottom + num6, by, num4 * texScale, num2, botColor);
			v[3] = mk(ax, top + num5, ay, num3 * texScale, num, topColor);
			v[4] = mk(bx, bottom + num6, by, num4 * texScale, num2, botColor);
			v[5] = mk(ax, bottom + num5, ay, num3 * texScale, num2, botColor);
		}
	}
	void Rotate(float amount) { for (Vtx3 &v : Verts) v.u += amount; }
	void Draw(const Mat &view, int cull, float alpha = 1.f) { // DepthStencilState.Default, linear wrap, alpha blend
		Col c = colScale(TopColor, alpha), c2 = colScale(BotColor, alpha);
		for (size_t i = 0; i < Verts.size(); i += 6) {
			Col cs[6] = {c, c, c2, c, c2, c2};
			for (int k = 0; k < 6; k++) { Verts[i + k].r = cs[k].r; Verts[i + k].g = cs[k].g; Verts[i + k].b = cs[k].b; Verts[i + k].a = cs[k].a; }
		}
		P3State st; st.mode = P3_TEXTURE; st.cull = cull; st.blend = true; st.wrap = true;
		plat3d_draw_dyn(view.m, Verts.data(), (int)Verts.size(), st, tex, -1);
	}
};
struct MountainState { int terrain, buildings; Skybox *skybox; Col FogColor; };
struct MountainModel {
	MountainCamera Camera;
	V3 Forward;
	float SkyboxOffset = 0;
	int currState = 0, nextState = 0, targetState = 0;
	float easeState = 1.f;
	MountainState mountainStates[4];
	V3 CoreWallPosition;
	Ring *fog = nullptr, *fog2 = nullptr;
	float NearFogAlpha = 0, StarEase = 0, SnowStretch = 0, SnowSpeedAddition = 1.f, SnowForceFloat = 0;
	Ring *starsky = nullptr, *starfog = nullptr, *stardots0 = nullptr, *starstream0 = nullptr, *starstream1 = nullptr, *starstream2 = nullptr;
	bool ignoreCameraRotation = false; Quat lastCameraRotation;
	V3 starCenter = V3(0, 32, 0);
	float birdTimer = 0;

	MountainModel() {
		mtn.load();
		auto st = [&](int i, int tex, uint32_t fogHex) { mountainStates[i] = {mtn.terrain[tex], mtn.buildings[tex], new Skybox(mtn.skybox[tex]), colHex(fogHex)}; };
		st(0, 0, 0x010817); st(1, 1, 0x13203E); st(2, 2, 0x281A35); st(3, 0, 0x010817);
		fog = new Ring(6.f, -1.f, 20.f, 0.f, 24, COL_WHITE, COL_WHITE, mtn.fogTex);
		fog2 = new Ring(6.f, -4.f, 10.f, 0.f, 24, COL_WHITE, COL_WHITE, mtn.fogTex);
		// the star layers (MTN.MountainStarSky / Stars / StarStream) are created in loadStars(): they only show in mountain state 3
	}
	~MountainModel() {
		for (MountainState &s : mountainStates) delete s.skybox;
		delete fog; delete fog2; delete starsky; delete starfog; delete stardots0; delete starstream0; delete starstream1; delete starstream2;
	}
	void ensureStars() {
		if (starsky) return;
		mtn.loadStars();
		starsky = new Ring(18.f, -18.f, 20.f, 0.f, 24, COL_WHITE, COL_TRANSPARENT, mtn.starSky);
		starfog = new Ring(10.f, -18.f, 19.5f, 0.f, 24, colHex(0x020915), COL_TRANSPARENT, mtn.fogTex);
		stardots0 = new Ring(16.f, -18.f, 19.f, 0.f, 24, COL_WHITE, COL_TRANSPARENT, mtn.stars, 4.f);
		starstream0 = new Ring(5.f, -8.f, 18.5f, 0.2f, 80, colHex(0x000000), colHex(0x000000), mtn.starStream);
		starstream1 = new Ring(4.f, -6.f, 18.f, 1.f, 80, colScale(colHex(0x9228e2), 0.5f), colScale(colHex(0x9228e2), 0.5f), mtn.starStream);
		starstream2 = new Ring(3.f, -4.f, 17.9f, 1.4f, 80, colScale(colHex(0x30ffff), 0.5f), colScale(colHex(0x30ffff), 0.5f), mtn.starStream);
	}
	void SnapState(int state) {
		currState = nextState = targetState = state % 4;
		easeState = 1.f;
		if (state == 3) StarEase = 1.f;
	}
	void EaseState(int state) { targetState = state % 4; lastCameraRotation = Camera.Rotation; }
	void Update() {
		if (currState != nextState) {
			easeState = approach(easeState, 1.f, (float)(nextState == targetState ? 1 : 4) * DT);
			if (easeState >= 1.f) currState = nextState;
		} else if (nextState != targetState) {
			nextState = targetState;
			easeState = 0.f;
		}
		StarEase = approach(StarEase, nextState == 3 ? 1.f : 0.f, (nextState == 3 ? 1.5f : 1.f) * DT);
		SnowForceFloat = calcClampedMap(StarEase, 0.95f, 1.f);
		ignoreCameraRotation = (nextState == 3 && currState != 3 && StarEase < 0.5f) || (nextState != 3 && currState == 3 && StarEase > 0.5f);
		if (nextState == 3) {
			SnowStretch = calcClampedMap(StarEase, 0.f, 0.25f) * 50.f;
			SnowSpeedAddition = SnowStretch * 4.f;
		} else {
			SnowStretch = calcClampedMap(StarEase, 0.25f, 1.f) * 50.f;
			SnowSpeedAddition = -SnowStretch * 4.f;
		}
		if (starfog) starfog->Rotate(-DT * 0.01f);
		fog->Rotate(-DT * 0.01f);
		fog->TopColor = fog->BotColor = colLerp(mountainStates[currState].FogColor, mountainStates[nextState].FogColor, easeState);
		fog2->Rotate(-DT * 0.01f);
		fog2->TopColor = fog2->BotColor = colScale(colScale(COL_WHITE, 0.3f), NearFogAlpha);
		if (starstream1) starstream1->Rotate(DT * 0.01f);
		if (starstream2) starstream2->Rotate(DT * 0.02f);
		birdTimer += DT;
	}
	void DrawBillboards(const Mat &view, const std::vector<Billboard *> &billboards);
	// BeforeRender + Render: the whole mountain into the view
	void Render(const std::vector<Billboard *> &billboards) {
		if (StarEase > 0.f) ensureStars();
		Quat rotation = ignoreCameraRotation ? lastCameraRotation : Camera.Rotation;
		Mat val2 = matMul(matTranslation(-Camera.Position), matFromQuat(rotation)); // the view; the projection is plat3d_begin's
		Forward = v3TransformQ(V3_FORWARD, qConj(Camera.Rotation));
		plat3d_begin((float)M_PI / 4.f, 1920.f / 1080.f, 0.25f, 50.f);
		float fogv[3] = {fog->TopColor.r, fog->TopColor.g, fog->TopColor.b};
		if (StarEase < 1.f) {
			Mat sky = matMul(matTranslation(V3(0.f, 5.f - Camera.Position.y * 1.1f, 0.f)), matFromQuat(rotation));
			if (currState == nextState) mountainStates[currState].skybox->draw(sky, COL_WHITE, true);
			else {
				mountainStates[currState].skybox->draw(sky, COL_WHITE, true);
				mountainStates[nextState].skybox->draw(sky, colScale(COL_WHITE, easeState), true);
			}
			P3State ms; ms.mode = currState != nextState ? P3_MOUNTAIN_EASE : P3_MOUNTAIN; ms.cull = P3_CULL_CW; ms.ease = easeState;
			for (int i = 0; i < 3; i++) ms.fog[i] = fogv[i];
			int t0 = mountainStates[currState].terrain, t1 = currState != nextState ? mountainStates[nextState].terrain : -1;
			plat3d_draw(val2.m, mtn.meshTerrain, ms, t0, t1);
			Mat wall = matMul(matTranslation(CoreWallPosition), val2);
			plat3d_draw(wall.m, mtn.meshWall, ms, t0, t1);
			plat3d_draw(val2.m, mtn.meshBuildings, ms, mountainStates[currState].buildings, currState != nextState ? mountainStates[nextState].buildings : -1);
			fog->Draw(val2, P3_CULL_CCW);
		}
		if (StarEase > 0.f) {
			plat3d_fill(0.f, 0.f, 0.f, easeCubeInOut(calcClampedMap(StarEase, 0.f, 0.6f))); // Draw.Rect(0, 0, w, h, Black * CubeInOut(..))
			Mat matrix2 = matMul(matTranslation(starCenter - Camera.Position), matFromQuat(rotation));
			float alpha = calcClampedMap(StarEase, 0.8f, 1.f);
			starsky->Draw(matrix2, P3_CULL_CCW, alpha);
			starfog->Draw(matrix2, P3_CULL_CCW, alpha);
			stardots0->Draw(matrix2, P3_CULL_CCW, alpha);
			starstream0->Draw(matrix2, P3_CULL_CCW, alpha);
			starstream1->Draw(matrix2, P3_CULL_CCW, alpha);
			starstream2->Draw(matrix2, P3_CULL_CCW, alpha);
			P3State ms; ms.mode = P3_MOUNTAIN; ms.cull = P3_CULL_CW;
			for (int i = 0; i < 3; i++) ms.fog[i] = fogv[i];
			plat3d_draw(val2.m, mtn.meshMoon, ms, mtn.moonTex, -1);
			float num = birdTimer * 0.2f;
			Mat val4 = matMul(matMul(matMul(matMul(matScale(0.25f), matRotZ(cosf(num * 2.f) * 0.5f)), matRotX(0.4f + sinf(num) * 0.05f)), matRotY(-num - (float)M_PI / 2.f)),
			                  matTranslation(V3(cosf(num) * 2.2f, 31.f + sinf(num * 2.f) * 0.8f, sinf(num) * 2.2f)));
			Mat bird = matMul(val4, val2);
			plat3d_draw(bird.m, mtn.meshBird, ms, mtn.moonTex, -1); // the bird is drawn with the moon texture still bound
		}
		DrawBillboards(val2, billboards);
		if (StarEase < 1.f) fog2->Draw(val2, P3_CULL_CW);
		// GaussianBlur.Blur(buffer, blurA, blurB, 0.75f, clear: true, Five): not ported (see the header)
		plat3d_end();
	}
};
struct MountainRenderer {
	bool ForceNearFog = false;
	std::function<void()> OnEaseEnd;
	static V3 RotateLookAt() { return V3(0.f, 7.f, 0.f); }
	static constexpr float rotateDistance = 15.f, rotateYPosition = 3.f;
	bool rotateAroundCenter = false, rotateAroundTarget = false;
	float rotateAroundTargetDistance = 0, rotateTimer = (float)M_PI / 2.f;
	MountainCamera UntiltedCamera;
	MountainModel *Model;
	bool AllowUserRotation = true;
	float userOffsetX = 0, userOffsetY = 0;
	float percent = 1.f, duration = 1.f;
	MountainCamera easeCameraFrom, easeCameraTo;
	float easeCameraRotationAngleTo = 0, timer = 0, door = 0;
	bool Animating = false; int Area = 0;

	MountainCamera &Camera() { return Model->Camera; }
	MountainRenderer() { Model = new MountainModel(); GotoRotationMode(); }
	~MountainRenderer() { delete Model; }
	static V3 getBetween(V3 from, V3 to, float ease) {
		float fx = from.x, fy = from.z, tx = to.x, ty = to.z;
		float startAngle = atan2f(0.f - fy, 0.f - fx), endAngle = atan2f(0.f - ty, 0.f - tx); // Calc.Angle(v, Vector2.Zero)
		float angleRadians = calcAngleLerp(startAngle, endAngle, ease);
		float num = sqrtf(fx * fx + fy * fy), num2 = sqrtf(tx * tx + ty * ty);
		float length = num + (num2 - num) * ease;
		float num3 = from.y + (to.y - from.y) * ease;
		float vx = -(cosf(angleRadians) * length), vy = -(sinf(angleRadians) * length);
		return V3(vx, num3, vy);
	}
	void Update() { // Renderer.Update(scene)
		timer += DT;
		Model->Update();
		float aimX = 0.f, aimY = 0.f; // Input.MountainAim: no 3DS binding
		float tx = AllowUserRotation ? -aimX * 0.8f : 0.f, ty = AllowUserRotation ? -aimY * 0.8f : 0.f;
		float k = 1.f - (float)pow(0.009999999776482582, (double)DT);
		userOffsetX += (tx - userOffsetX) * k; userOffsetY += (ty - userOffsetY) * k;
		if (!rotateAroundCenter) {
			if (Area == 8) userOffsetY = fmaxf(0.f, userOffsetY);
			if (Area == 7) userOffsetX = fminf(fmaxf(userOffsetX, -0.4f), 0.4f);
		}
		MountainCamera &cam = Model->Camera;
		if (rotateAroundCenter) {
			rotateTimer -= DT * 0.1f;
			V3 val2((float)cos(rotateTimer) * rotateDistance, rotateYPosition, (float)sin(rotateTimer) * rotateDistance);
			float kk = 1.f - (float)pow(0.10000000149011612, (double)DT);
			cam.Position = cam.Position + (val2 - cam.Position) * kk;
			cam.Target = RotateLookAt() + V3_UP * userOffsetY;
			Quat val3 = qLookAt(cam.Position, cam.Target, V3_UP);
			cam.Rotation = qSlerp(cam.Rotation, val3, DT * 4.f);
			UntiltedCamera = cam;
		} else {
			if (Animating) {
				percent = approach(percent, 1.f, DT / duration);
				float num = easeSineOut(percent);
				cam.Position = getBetween(easeCameraFrom.Position, easeCameraTo.Position, num);
				cam.Target = getBetween(easeCameraFrom.Target, easeCameraTo.Target, num);
				V3 val4 = qForward(easeCameraFrom.Rotation), val5 = qForward(easeCameraTo.Rotation);
				float value = sqrtf(val4.x * val4.x + val4.z * val4.z);
				float value2 = sqrtf(val5.x * val5.x + val5.z * val5.z);
				float len = calcLerpClamp(value, value2, num);
				float ang = owLerp(atan2f(val4.z, val4.x), easeCameraRotationAngleTo, num);
				float num2 = calcLerpClamp(val4.y, val5.y, num);
				cam.Rotation = qLookDir(V3(cosf(ang) * len, num2, sinf(ang) * len), V3_UP);
				if (percent >= 1.f) {
					rotateTimer = atan2f(cam.Position.z, cam.Position.x);
					Animating = false;
					if (OnEaseEnd) OnEaseEnd();
				}
			} else if (rotateAroundTarget) {
				rotateTimer -= DT * 0.1f;
				float dx = easeCameraTo.Target.x - easeCameraTo.Position.x, dz = easeCameraTo.Target.z - easeCameraTo.Position.z;
				float num3 = sqrtf(dx * dx + dz * dz);
				V3 val8(easeCameraTo.Target.x + (float)cos(rotateTimer) * num3, easeCameraTo.Position.y, easeCameraTo.Target.z + (float)sin(rotateTimer) * num3);
				float kk = 1.f - (float)pow(0.10000000149011612, (double)DT);
				cam.Position = cam.Position + (val8 - cam.Position) * kk;
				cam.Target = easeCameraTo.Target + V3_UP * userOffsetY * 2.f + V3_LEFT * userOffsetX * 2.f;
				Quat val9 = qLookAt(cam.Position, cam.Target, V3_UP);
				cam.Rotation = qSlerp(cam.Rotation, val9, DT * 4.f);
				UntiltedCamera = cam;
			} else {
				cam.Rotation = easeCameraTo.Rotation;
				cam.Target = easeCameraTo.Target;
			}
			UntiltedCamera = cam;
			if ((userOffsetX != 0.f || userOffsetY != 0.f) && !rotateAroundTarget) {
				V3 val10 = qLeft(cam.Rotation) * userOffsetX * 0.25f, val11 = qUp(cam.Rotation) * userOffsetY * 0.25f;
				cam.LookAt(cam.Position + qForward(cam.Rotation) + val10 + val11);
			}
		}
		door = approach(door, (Area == 9 && !rotateAroundCenter) ? 1.f : 0.f, DT * 1.f);
		Model->CoreWallPosition = v3Lerp(V3(), -V3(-1.5f, 1.5f, 1.f), easeCubeInOut(door));
		Model->NearFogAlpha = approach(Model->NearFogAlpha, (ForceNearFog || rotateAroundCenter) ? 1.f : 0.f, (float)(rotateAroundCenter ? 1 : 4) * DT);
	}
	static void PlayWhoosh(int from, int to) { // MountainRenderer.PlayWhoosh
		const char *t = "";
		if (from == 0 && to == 1) t = "400ms_forward"; else if (from == 1 && to == 0) t = "400ms_back";
		else if (from == 1 && to == 2) t = "600ms_forward"; else if (from == 2 && to == 1) t = "600ms_back";
		else if (from < to && from > 1 && from < 7) t = "700ms_forward"; else if (from > to && from > 2 && from < 8) t = "700ms_back";
		else if (from == 7 && to == 8) t = "1000ms_forward"; else if (from == 8 && to == 7) t = "1000ms_back";
		else if (from == 8 && to == 9) t = "600ms_forward"; else if (from == 9 && to == 8) t = "600ms_back";
		else if (from == 9 && to == 10) t = "1000ms_forward"; else if (from == 10 && to == 9) t = "1000ms_back";
		if (*t) { char p[80]; snprintf(p, sizeof p, "event:/ui/world_map/whoosh/%s", t); Audio::Play(p, 0.f, 0.f); }
	}
	void SnapCamera(int area, MountainCamera transform, bool targetRotate = false) {
		Area = area; Animating = false; rotateAroundCenter = false; rotateAroundTarget = targetRotate;
		Model->Camera = transform; percent = 1.f;
	}
	void SnapState(int state) { Model->SnapState(state); }
	float EaseCamera(int area, MountainCamera transform, float dur = -1.f, bool nearTarget = true, bool targetRotate = false) {
		if (Area != area && area >= 0) PlayWhoosh(Area, area);
		Area = area; percent = 0.f; Animating = true; rotateAroundCenter = false; rotateAroundTarget = targetRotate;
		userOffsetX = userOffsetY = 0.f;
		easeCameraFrom = Model->Camera;
		if (nearTarget) easeCameraFrom.Target = easeCameraFrom.Position + v3SafeNormalize(easeCameraFrom.Target - easeCameraFrom.Position) * 0.5f;
		easeCameraTo = transform;
		V3 f0 = qForward(easeCameraFrom.Rotation), f1 = qForward(easeCameraTo.Rotation);
		float num = atan2f(f0.z, f0.x), radiansB = atan2f(f1.z, f1.x);
		float num2 = calcAngleDiff(num, radiansB);
		float sgn = num2 > 0.f ? 1.f : num2 < 0.f ? -1.f : 0.f;
		float num3 = -sgn * ((float)M_PI * 2.f - fabsf(num2));
		V3 between = getBetween(easeCameraFrom.Position, easeCameraTo.Position, 0.5f);
		float v1x = cosf(owLerp(num, num + num2, 0.5f)), v1y = sinf(owLerp(num, num + num2, 0.5f));
		float v2x = cosf(owLerp(num, num + num3, 0.5f)), v2y = sinf(owLerp(num, num + num3, 0.5f));
		float n4 = v3Len(between + V3(v1x, 0.f, v1y));
		if (n4 < v3Len(between + V3(v2x, 0.f, v2y))) easeCameraRotationAngleTo = num + num2;
		else easeCameraRotationAngleTo = num + num3;
		duration = dur >= 0.f ? dur : GetDuration(easeCameraFrom, easeCameraTo);
		return duration;
	}
	void EaseState(int state) { Model->EaseState(state); }
	void GotoRotationMode() {
		if (!rotateAroundCenter) {
			rotateAroundCenter = true;
			rotateTimer = atan2f(Model->Camera.Position.z, Model->Camera.Position.x);
			Model->EaseState(0);
		}
	}
	float GetDuration(const MountainCamera &from, const MountainCamera &to) {
		float a1 = atan2f(from.Target.z - from.Position.z, from.Target.x - from.Position.x), a2 = atan2f(to.Target.z - to.Position.z, to.Target.x - to.Position.x);
		float value = calcAngleDiff(a1, a2);
		float len = v3Len(from.Position - to.Position);
		return fminf(fmaxf((float)(fmax((double)(sqrtf(len)) / 3.0, (double)(fabsf(value) * 0.5f)) * 0.699999988079071), 0.3f), 1.1f);
	}
	void Render(const std::vector<Billboard *> &billboards) { Model->Render(billboards); }
};
MountainCamera mountainTarget();
struct Maddy3D : Billboard {
	MountainRenderer *Renderer; int wiggler = -1; // Wiggler pool index
	float ScaleVX = 1, ScaleVY = 1; V3 Pos; bool Show = true, Disabled = false;
	std::vector<std::array<float, 6>> frames; // sheet rect (l, t, r, b) + clip size (w, h)
	float frame = 0, frameSpeed = 0, alpha = 1.f; int hideDown = 0; bool running = false;
	bool entityVisibleFlag = true;
	int sheet = -1;
	std::vector<std::pair<std::string, std::array<float, 6>>> allFrames;

	Maddy3D(MountainRenderer *renderer): Renderer(renderer) {
		entityVisible = &entityVisibleFlag;
		sheet = mtn.sharedTex("mtn_marker");
		size_t n; uint8_t *d = plat_load("mtn_marker.txt", &n);
		if (d) {
			std::string txt((const char *)d, n); free(d);
			size_t p = 0;
			while (p < txt.size()) {
				size_t e = txt.find('\n', p); if (e == std::string::npos) e = txt.size();
				char nm[64]; int x, y, w, h, ow, oh;
				if (sscanf(txt.substr(p, e - p).c_str(), "%63s %d %d %d %d %d %d", nm, &x, &y, &w, &h, &ow, &oh) == 7)
					allFrames.push_back({nm, {x / 1024.f, y / 512.f, (x + w) / 1024.f, (y + h) / 512.f, (float)ow, (float)oh}});
				p = e + 1;
			}
		}
		Texture.tex = sheet;
		BeforeRender = [this]() {
			if (Disabled) { Color = COL_TRANSPARENT; return; }
			Position = Pos + V3_UP * (float)hideDown * (1.f - easeCubeOut(alpha)) * 0.25f;
			float wv = wigglers[wiggler].Value;
			ScaleX = ScaleVX + wv * ScaleVX * 0.2f; ScaleY = ScaleVY + wv * ScaleVY * 0.2f;
			float dist = v3Len(Renderer->Model->Camera.Position - Pos);
			ScaleX *= dist / 20.f; ScaleY *= dist / 20.f;
			Color = colScale(COL_WHITE, alpha);
		};
		wigglers.emplace_back(); wiggler = (int)wigglers.size() - 1; wigglers[wiggler].init(0.5f, 3.f);
		Running(renderer->Area < 7);
	}
	std::vector<std::array<float, 6>> getSubtextures(const char *prefix) {
		std::vector<std::array<float, 6>> r;
		for (auto &f : allFrames) if (!f.first.compare(0, strlen(prefix), prefix)) r.push_back(f.second);
		return r; // names sort in frame order (zero padded)
	}
	void setSize() { if (!frames.empty()) { SizeX = 1.f; SizeY = frames[0][5] / frames[0][4]; } } // Vector2(ClipRect.Width, ClipRect.Height) / ClipRect.Width
	void Running(bool backpack = true) {
		running = true; Show = true; hideDown = -1;
		SetRunAnim();
		frameSpeed = 8.f; frame = 0.f;
		setSize();
	}
	void Falling() {
		running = false; Show = true; hideDown = -1;
		frames = getSubtextures("marker/Fall");
		frameSpeed = 2.f; frame = 0.f;
		setSize();
	}
	void Hide(bool down = true) { running = false; Show = false; hideDown = down ? -1 : 1; }
	void SetRunAnim() { frames = getSubtextures(Renderer->Area < 7 ? "marker/runBackpack" : "marker/runNoBackpack"); }
	void update() override { // Maddy3D.Update: components (the Wiggler) first, then the frame
		if (wigglers[wiggler].Active) wigglers[wiggler].update();
		if (running) SetRunAnim();
		if (!frames.empty()) {
			frame += DT * frameSpeed;
			if (frame >= (float)frames.size()) frame -= (float)frames.size();
			const auto &f = frames[(int)frame];
			Texture.l = f[0]; Texture.t = f[1]; Texture.r = f[2]; Texture.b = f[3];
		}
		alpha = approach(alpha, Show ? 1.f : 0.f, DT * 4.f);
	}
};
struct Snow3D {
	struct Particle : Billboard {
		Snow3D *Manager; float FloatX = 0, FloatY = 0, Percent = 0, Duration = 0, Speed = 0, size;
		Particle(Snow3D *manager, float size_): Manager(manager), size(size_) {
			Texture = manager->snowTex; entityVisible = &manager->visible;
			SizeX = SizeY = size;
			Reset(owRandFloat());
			ResetPosition();
		}
		void ResetPosition() {
			float range = Manager->Range;
			Position = Manager->Model->Camera.Position + Manager->Model->Forward * range * 0.5f + V3(mvRange(-range, range), mvRange(-range, range), mvRange(-range, range));
		}
		void Reset(float percent = 0.f) {
			float num = Manager->Range / 30.f;
			Speed = mvRange(1.f, 6.f) * num;
			Percent = percent;
			Duration = mvRange(1.f, 5.f);
			float fx = floorf(mvRange(-1, 1)), fy = floorf(mvRange(-1, 1)); // Calc.Random.Range(-1, 1) is an int in [-1, 1)
			float l = sqrtf(fx * fx + fy * fy);
			FloatX = l > 0.f ? fx / l * 0.25f : 0.f; FloatY = l > 0.f ? fy / l * 0.25f : 0.f;
			ScaleX = ScaleY = 0.05f * num;
		}
		bool InView() const { return Manager->contains(Manager->frustum, Position) && Position.y > 0.f; }
		bool InLastView() const { return Manager->contains(Manager->lastFrustum, Position); }
		void update() override {
			if (Percent > 1.f || !InView()) {
				ResetPosition();
				int num = 0;
				while (!InView() && num++ < 10) ResetPosition();
				if (num > 10) { Color = COL_TRANSPARENT; return; }
				Reset(!InLastView() ? owRandFloat() : 0.f);
			}
			Percent += DT / Duration;
			float num2 = calcYoYo(Percent);
			if (Manager->Model->SnowForceFloat > 0.f) num2 *= Manager->Model->SnowForceFloat;
			else if (Manager->Model->StarEase > 0.f) num2 *= calcMap(Manager->Model->StarEase, 0.f, 1.f, 1.f, 0.f);
			Color = colScale(COL_WHITE, num2);
			SizeY = size + Manager->Model->SnowStretch * (1.f - Manager->Model->SnowForceFloat);
			Position.y -= (Speed + Manager->Model->SnowSpeedAddition) * (1.f - Manager->Model->SnowForceFloat) * DT;
			Position.x += FloatX * DT;
			Position.z += FloatY * DT;
		}
	};
	std::vector<Particle *> particles;
	Mat frustum = matIdentity(), lastFrustum = matIdentity(); // BoundingFrustum(view * projection)
	MountainModel *Model; float Range = 30.f; BTex snowTex; bool visible = true; float timeActive = 0;
	Snow3D(MountainModel *model): Model(model) {
		snowTex.tex = mtn.sharedTex("mtn_snow"); // OVR.Atlas["snow"]: the trimmed 134x126 image
		for (int j = 0; j < (plat_low_power() ? 120 : 400); j++) particles.push_back(new Particle(this, 1.f));
	}
	~Snow3D() { for (Particle *p : particles) delete p; }
	// BoundingFrustum.Contains(point) == Contains: strictly inside all six planes of view * perspective
	bool contains(const Mat &m, V3 p) const {
		float x = p.x * m.m[0] + p.y * m.m[4] + p.z * m.m[8] + m.m[12], y = p.x * m.m[1] + p.y * m.m[5] + p.z * m.m[9] + m.m[13];
		float z = p.x * m.m[2] + p.y * m.m[6] + p.z * m.m[10] + m.m[14], w = p.x * m.m[3] + p.y * m.m[7] + p.z * m.m[11] + m.m[15];
		return x > -w && x < w && y > -w && y < w && z > 0.f && z < w;
	}
	static Mat perspective(float fov, float aspect, float zn, float zf) { // Matrix.CreatePerspectiveFieldOfView
		float f = 1.f / tanf(fov / 2.f);
		Mat r = {}; r.m[0] = f / aspect; r.m[5] = f; r.m[10] = zf / (zn - zf); r.m[11] = -1.f; r.m[14] = zn * zf / (zn - zf);
		return r;
	}
	void update(float sceneTime) {
		timeActive = sceneTime;
		Range = 20.f; // the chapter select / panel overrides need OuiChapterSelect / OuiChapterPanel (not ported)
		Mat val = perspective((float)M_PI * 5.f / 16.f, 1920.f / 1080.f, 0.1f, Range);
		Mat matrix = matMul(matMul(matTranslation(-Model->Camera.Position), matFromQuat(Model->Camera.Rotation)), val);
		if ((int)((timeActive - DT) / 0.05f) < (int)(timeActive / 0.05f)) lastFrustum = matrix; // Scene.OnInterval(0.05)
		frustum = matrix;
		for (Particle *p : particles) p->update();
	}
};
struct MoonParticle3D {
	struct Particle : Billboard {
		V3 Center; Mat matrix; float Rotation, Distance, YOff, Spd;
		Particle(BTex tex, Col color, V3 center, float size, Mat m, const bool *vis): Center(center), matrix(m) {
			Texture = tex; Color = color; entityVisible = vis;
			SizeX = SizeY = mvRange(0.05f, 0.15f) * size;
			Distance = mvRange(1.8f, 1.9f);
			Rotation = owRandFloat((float)M_PI * 2.f);
			YOff = mvRange(-0.1f, 0.1f);
			Spd = mvRange(0.8f, 1.2f);
		}
		void update() override {
			Rotation += DT * 0.4f * Spd;
			V3 v(cosf(Rotation) * Distance, sinf(Rotation * 3.f) * 0.25f + YOff, sinf(Rotation) * Distance);
			V3 t(v.x * matrix.m[0] + v.y * matrix.m[4] + v.z * matrix.m[8] + matrix.m[12], v.x * matrix.m[1] + v.y * matrix.m[5] + v.z * matrix.m[9] + matrix.m[13],
			     v.x * matrix.m[2] + v.y * matrix.m[6] + v.z * matrix.m[10] + matrix.m[14]);
			Position = Center + t;
		}
	};
	MountainModel *model; std::vector<Particle *> particles; bool Visible = false;
	MoonParticle3D(MountainModel *m, V3 center): model(m) {
		BTex star, snow; star.tex = mtn.sharedTex("mtn_star"); snow.tex = mtn.sharedTex("mtn_snow");
		Mat matrix = matRotZ(0.4f);
		Col choices[2] = {colHex(0x53f3dd), colHex(0x53c9f3)};
		for (int i = 0; i < 20; i++) particles.push_back(new Particle(star, choices[(int)owRandFloat(2.f)], center, 1.f, matrix, &Visible));
		for (int j = 0; j < 30; j++) particles.push_back(new Particle(snow, choices[(int)owRandFloat(2.f)], center, 0.3f, matrix, &Visible));
		Mat matrix2 = matMul(matRotZ(0.8f), matRotX(0.4f));
		Col choices2[2] = {colHex(0xab6ffa), colHex(0xfa70ea)};
		for (int k = 0; k < 20; k++) particles.push_back(new Particle(star, choices2[(int)owRandFloat(2.f)], center, 1.f, matrix2, &Visible));
		for (int l = 0; l < 30; l++) particles.push_back(new Particle(snow, choices2[(int)owRandFloat(2.f)], center, 0.3f, matrix2, &Visible));
	}
	~MoonParticle3D() { for (Particle *p : particles) delete p; }
	void update() { for (Particle *p : particles) p->update(); Visible = model->StarEase > 0.f; }
};
