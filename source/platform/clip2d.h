// clip2d.h - one 2D triangle clipped to an axis-aligned band around the screen (plat_tri, both platforms). The ScreenWipe triangles reach thousands of pixels past the screen; the PICA200 has no
// guard-band clipping (mtnclip.h), so they are cut before they reach the GPU. The band lies outside the screen: the pixels covered on it are those of the unclipped triangle.
#ifndef CELESTE_CLIP2D_H
#define CELESTE_CLIP2D_H

// tri: x, y of the three corners. out: up to 7 corners (x, y) of the part inside [l, r] x [t, b], in order (draw it as a fan from the first). Returns the corner count, 0 when nothing is left.
static inline int clipTri2D(const float tri[6], float l, float t, float r, float b, float out[14]) {
	float buf[2][14]; int n = 3, cur = 0;
	for (int i = 0; i < 6; i++) buf[0][i] = tri[i];
	const float lim[4] = {l, r, t, b};
	for (int pl = 0; pl < 4 && n; pl++) { // Sutherland-Hodgman, one band edge at a time
		const int ax = pl >> 1; const float sgn = (pl & 1) ? -1.f : 1.f, v = lim[pl];
		const float *in = buf[cur]; float *o = buf[cur ^ 1]; int m = 0;
		for (int i = 0; i < n; i++) {
			const float *p = &in[i * 2], *q = &in[((i + 1) % n) * 2];
			const float dp = sgn * (p[ax] - v), dq = sgn * (q[ax] - v); // >= 0: inside
			if (dp >= 0.f && m < 7) { o[m * 2] = p[0]; o[m * 2 + 1] = p[1]; m++; }
			if ((dp >= 0.f) != (dq >= 0.f) && m < 7) { const float k = dp / (dp - dq); o[m * 2] = p[0] + (q[0] - p[0]) * k; o[m * 2 + 1] = p[1] + (q[1] - p[1]) * k; o[m * 2 + ax] = v; m++; }
		}
		n = m; cur ^= 1;
	}
	if (n < 3) return 0;
	for (int i = 0; i < n * 2; i++) out[i] = buf[cur][i];
	return n;
}
#endif
