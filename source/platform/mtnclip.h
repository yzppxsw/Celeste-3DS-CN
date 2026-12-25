// mtnclip.h - CPU clipping for the Overworld 3D (3DS backend), tested on the host (tests/mtnclip_test.cpp).
//
// The PICA200 has no guard-band clipping: a triangle that crosses the near plane or extends far outside the screen is rasterized with wrapped
// / overflowing coordinates, which shatters the large terrain triangles of the mountain into shards (hardware photo, build 233). So before a
// triangle reaches the GPU it is clipped here against the near plane and a +-MTN_GUARD x/y band (clip space, so the clip is linear in the
// model-space position and every vertex attribute: uv, colour). Static meshes are reordered into spatial chunks once; per frame a chunk
// whose bounding box is wholly inside the band is drawn as is from the GPU buffer, a chunk wholly outside one plane is skipped, and only the
// remaining chunks are clipped triangle by triangle into a small dynamic buffer.
#ifndef CELESTE_MTNCLIP_H
#define CELESTE_MTNCLIP_H
#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <vector>

#define MTN_GUARD 1.25f      // x / y band, in multiples of w
#ifndef MTN_CHUNK_TRIS
#define MTN_CHUNK_TRIS 16
#endif

struct MtnChunk { float mn[3], mx[3]; int first, count; }; // first / count in vertices (3 per triangle)

// m: row-major 4x4, clip_i = m[i*4+0]*x + m[i*4+1]*y + m[i*4+2]*z + m[i*4+3]
static inline void mtnClipPos(const float *m, const float *p, float c[4]) {
	for (int i = 0; i < 4; i++) c[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
}
static inline float mtnPlane(int pl, const float c[4], float nearW) { // >= 0: inside
	switch (pl) {
	case 0: return c[3] - nearW;
	case 1: return MTN_GUARD * c[3] - c[0];
	case 2: return MTN_GUARD * c[3] + c[0];
	case 3: return MTN_GUARD * c[3] - c[1];
	default: return MTN_GUARD * c[3] + c[1];
	}
}

// Clips one triangle (N floats per vertex, position first) and appends the result as triangles (a fan) to out; returns the vertices written.
// A triangle already inside is copied unchanged. A triangle wholly outside writes nothing.
template <int N> static int mtnClipTri(const float *m, const float *t, float nearW, float *out, int maxVerts) {
	float buf[2][10][N + 4]; // attributes + clip x y z w (the clip coordinates are linear too, so they interpolate like an attribute)
	int cnt = 3, cur = 0;
	for (int i = 0; i < 3; i++) { memcpy(buf[0][i], t + i * N, sizeof(float) * N); mtnClipPos(m, t + i * N, buf[0][i] + N); }
	bool inside = true;
	for (int i = 0; i < 3 && inside; i++) for (int pl = 0; pl < 5; pl++) if (mtnPlane(pl, buf[0][i] + N, nearW) < 0.f) { inside = false; break; }
	if (inside) { if (maxVerts < 3) return 0; memcpy(out, t, sizeof(float) * N * 3); return 3; }
	for (int pl = 0; pl < 5; pl++) {
		int nxt = cur ^ 1, nc = 0;
		for (int i = 0; i < cnt; i++) {
			float *a = buf[cur][i], *b = buf[cur][(i + 1) % cnt];
			float da = mtnPlane(pl, a + N, nearW), db = mtnPlane(pl, b + N, nearW);
			if (da >= 0.f) memcpy(buf[nxt][nc++], a, sizeof(float) * (N + 4));
			if ((da >= 0.f) != (db >= 0.f)) {
				float s = da / (da - db); float *o = buf[nxt][nc++];
				for (int k = 0; k < N + 4; k++) o[k] = a[k] + (b[k] - a[k]) * s;
			}
		}
		cnt = nc; cur = nxt;
		if (cnt < 3) return 0;
	}
	int n = 0;
	for (int i = 1; i + 1 < cnt; i++) {
		if (n + 3 > maxVerts) break;
		memcpy(out + n * N, buf[cur][0], sizeof(float) * N); memcpy(out + (n + 1) * N, buf[cur][i], sizeof(float) * N); memcpy(out + (n + 2) * N, buf[cur][i + 1], sizeof(float) * N);
		n += 3;
	}
	return n;
}

// Reorders a static mesh (5 floats per vertex: x y z u v, non-indexed triangles) into spatially coherent chunks and returns their bounds.
static void mtnChunkBuild(float *v, int nv, std::vector<MtnChunk> &chunks) {
	chunks.clear();
	int nt = nv / 3; if (nt <= 0) return;
	float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
	for (int i = 0; i < nt * 3; i++) for (int k = 0; k < 3; k++) { mn[k] = fminf(mn[k], v[i * 5 + k]); mx[k] = fmaxf(mx[k], v[i * 5 + k]); }
	auto spread = [](uint32_t x) { x &= 1023; x = (x | (x << 16)) & 0x030000FF; x = (x | (x << 8)) & 0x0300F00F; x = (x | (x << 4)) & 0x030C30C3; x = (x | (x << 2)) & 0x09249249; return x; };
	std::vector<std::pair<uint32_t, int>> key((size_t)nt);
	for (int t = 0; t < nt; t++) {
		uint32_t q[3];
		for (int k = 0; k < 3; k++) {
			float c = (v[(t * 3) * 5 + k] + v[(t * 3 + 1) * 5 + k] + v[(t * 3 + 2) * 5 + k]) / 3.f;
			float r = mx[k] > mn[k] ? (c - mn[k]) / (mx[k] - mn[k]) : 0.f;
			q[k] = (uint32_t)(fminf(fmaxf(r, 0.f), 1.f) * 1023.f);
		}
		key[(size_t)t] = {spread(q[0]) | (spread(q[1]) << 1) | (spread(q[2]) << 2), t};
	}
	std::sort(key.begin(), key.end());
	{ // apply the order in place (no second copy of the mesh: the heap is tight): position i takes the triangle key[i].second, following the cycles
		std::vector<bool> done((size_t)nt, false); float save[15];
		for (int i = 0; i < nt; i++) {
			if (done[(size_t)i]) continue;
			memcpy(save, v + (size_t)i * 15, sizeof save);
			int j = i;
			for (;;) {
				int k = key[(size_t)j].second; done[(size_t)j] = true;
				if (k == i) { memcpy(v + (size_t)j * 15, save, sizeof save); break; }
				memcpy(v + (size_t)j * 15, v + (size_t)k * 15, sizeof save); j = k;
			}
		}
	}
	for (int t0 = 0; t0 < nt; t0 += MTN_CHUNK_TRIS) {
		MtnChunk c; int t1 = std::min(nt, t0 + MTN_CHUNK_TRIS);
		for (int k = 0; k < 3; k++) { c.mn[k] = 1e30f; c.mx[k] = -1e30f; }
		for (int i = t0 * 3; i < t1 * 3; i++) for (int k = 0; k < 3; k++) { c.mn[k] = fminf(c.mn[k], v[i * 5 + k]); c.mx[k] = fmaxf(c.mx[k], v[i * 5 + k]); }
		c.first = t0 * 3; c.count = (t1 - t0) * 3;
		chunks.push_back(c);
	}
}

// 0: wholly inside (draw from the GPU buffer), 1: needs per-triangle clipping, 2: wholly outside one plane (skip)
static int mtnChunkClass(const float *m, const MtnChunk &c, float nearW) {
	int allOut = 0x1F, anyOut = 0;
	for (int i = 0; i < 8; i++) {
		float p[3] = {i & 1 ? c.mx[0] : c.mn[0], i & 2 ? c.mx[1] : c.mn[1], i & 4 ? c.mx[2] : c.mn[2]}, cl[4];
		mtnClipPos(m, p, cl);
		int out = 0;
		for (int pl = 0; pl < 5; pl++) if (mtnPlane(pl, cl, nearW) < 0.f) out |= 1 << pl;
		allOut &= out; anyOut |= out;
	}
	return allOut ? 2 : anyOut ? 1 : 0;
}
#endif
