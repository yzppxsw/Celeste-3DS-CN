// rectunion.h - the exact union of integer pixel rects as the fewest disjoint rects (used by plat_rects, tests/rectunion_test.cpp).
//
// Draw.Line / Cobweb / Wire / Rope are drawn as one 1px column (or row) rect per step. Every one of those rects is already snapped to whole screen pixels, so the set of pixels they
// cover is exactly their union; drawing that union as horizontal slabs, or as vertical slabs, whichever is fewer, produces the same pixels with a fraction of the quads.
// Only valid for one opaque colour (overlaps are then invisible); the callers fall back to one draw per rect otherwise.
#pragma once
#include <algorithm>
#include <vector>

struct IRect { int l, t, r, b; }; // pixels [l, r) x [t, b), r > l and b > t

namespace rectunion_detail {
struct Span { int a, b; };
// slabs along y: out gets (l, t, r, b) rects; `swap` transposes the in / out coordinates (vertical slabs)
inline void slabs(const IRect *in, int n, bool swap, std::vector<IRect> &out) {
	static std::vector<int> ys; static std::vector<Span> cur, prev; static std::vector<int> prevStart; static std::vector<IRect> open;
	ys.clear();
	auto L = [&](const IRect &q) { return swap ? q.t : q.l; }; auto R = [&](const IRect &q) { return swap ? q.b : q.r; };
	auto T = [&](const IRect &q) { return swap ? q.l : q.t; }; auto B = [&](const IRect &q) { return swap ? q.r : q.b; };
	for (int i = 0; i < n; i++) { ys.push_back(T(in[i])); ys.push_back(B(in[i])); }
	std::sort(ys.begin(), ys.end()); ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
	out.clear(); open.clear(); prev.clear(); // open: the rects growing downwards (one per span of the previous slab)
	auto emit = [&](const IRect &q) { out.push_back(swap ? IRect{q.t, q.l, q.b, q.r} : q); };
	for (size_t s = 0; s + 1 < ys.size(); s++) {
		int y0 = ys[s], y1 = ys[s + 1]; cur.clear();
		for (int i = 0; i < n; i++) if (T(in[i]) <= y0 && B(in[i]) >= y1) cur.push_back({L(in[i]), R(in[i])});
		std::sort(cur.begin(), cur.end(), [](const Span &p, const Span &q) { return p.a < q.a; });
		size_t w = 0; // merge overlapping / touching spans
		for (size_t i = 0; i < cur.size(); i++) { if (w && cur[i].a <= cur[w - 1].b) cur[w - 1].b = std::max(cur[w - 1].b, cur[i].b); else cur[w++] = cur[i]; }
		cur.resize(w);
		bool same = cur.size() == prev.size() && !cur.empty() && (open.empty() ? false : open.back().b == y0);
		for (size_t i = 0; same && i < cur.size(); i++) same = cur[i].a == prev[i].a && cur[i].b == prev[i].b;
		if (same) { for (IRect &q : open) q.b = y1; }
		else {
			for (const IRect &q : open) emit(q);
			open.clear();
			for (const Span &sp : cur) open.push_back({sp.a, y0, sp.b, y1});
			prev = cur;
		}
	}
	for (const IRect &q : open) emit(q);
}
// Linear-time path for what a 1px line produces (a monotone staircase whose pixels in every row are one contiguous run): per-row spans over the smaller extent of the bounding box,
// identical consecutive rows merged. Returns false when the input is not of that shape (a row with a gap or an overlap, an extent over 256), the general path then runs.
inline bool fastRows(const IRect *in, int n, std::vector<IRect> &out) {
	int minL = in[0].l, maxR = in[0].r, minT = in[0].t, maxB = in[0].b;
	for (int i = 1; i < n; i++) { minL = std::min(minL, in[i].l); maxR = std::max(maxR, in[i].r); minT = std::min(minT, in[i].t); maxB = std::max(maxB, in[i].b); }
	const bool swap = (maxR - minL) < (maxB - minT); // few columns, many rows: run the same code on the transposed rects
	const int lo = swap ? minL : minT, dim = swap ? maxR - minL : maxB - minT;
	if (dim > 256) return false;
	int rl[256], rr[256], cnt[256];
	for (int i = 0; i < dim; i++) { rl[i] = 0x7FFFFFFF; rr[i] = -0x7FFFFFFF; cnt[i] = 0; }
	for (int i = 0; i < n; i++) {
		int a = swap ? in[i].t : in[i].l, b = swap ? in[i].b : in[i].r, t = (swap ? in[i].l : in[i].t) - lo, e = (swap ? in[i].r : in[i].b) - lo;
		for (int y = t; y < e; y++) { if (a < rl[y]) rl[y] = a; if (b > rr[y]) rr[y] = b; cnt[y] += b - a; }
	}
	out.clear();
	for (int y = 0; y < dim; y++) {
		if (!cnt[y]) continue;
		if (cnt[y] != rr[y] - rl[y]) { out.clear(); return false; }
		IRect q = swap ? IRect{lo + y, rl[y], lo + y + 1, rr[y]} : IRect{rl[y], lo + y, rr[y], lo + y + 1};
		if (!out.empty()) { IRect &p = out.back(); // same span in the row above, directly adjacent: grow it
			if (swap ? (p.t == q.t && p.b == q.b && p.r == q.l) : (p.l == q.l && p.r == q.r && p.b == q.t)) { if (swap) p.r = q.r; else p.b = q.b; continue; } }
		out.push_back(q);
	}
	return true;
}
} // namespace rectunion_detail

// out = disjoint rects whose union equals the union of in[0..n); returns their count
inline int rectUnion(const IRect *in, int n, std::vector<IRect> &out) {
	if (n <= 0) { out.clear(); return 0; }
	if (n >= 3 && rectunion_detail::fastRows(in, n, out) && (int)out.size() < n) return (int)out.size();
	static std::vector<IRect> alt;
	rectunion_detail::slabs(in, n, false, out);
	if ((int)out.size() > 1) { rectunion_detail::slabs(in, n, true, alt); if (alt.size() < out.size()) out.swap(alt); }
	if ((int)out.size() >= n) out.assign(in, in + n); // never more quads than the input (overlapping inputs are fine for one opaque colour)
	return (int)out.size();
}
