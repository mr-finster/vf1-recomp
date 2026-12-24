#include "model1.h"
#include <set>
#include <mutex>
#include "parallel.h"
#include <array>
// license:BSD-3-Clause
// copyright-holders:Olivier Galibert




#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>

#define LOG_TGP (1U << 1)

#define VERBOSE (0)


// Model 1 geometrizer TGP and rasterizer simulation
enum { FRAC_SHIFT = 16 };

// The scan conversion's fixed-point sums, as the machines this runs on always made them (two's complement, wrapping):
// a polygon's corners at the int's ends (a display list from a state from elsewhere, a watcher's snapshot) overflowed,
// undefined in C++, and a slope of INT_MIN / -1 stopped the process. The same values for every polygon that didn't
static inline int32_t wadd(int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); }
static inline int32_t wsub(int32_t a, int32_t b) { return int32_t(uint32_t(a) - uint32_t(b)); }
static inline int32_t wmul(int32_t a, int32_t b) { return int32_t(uint32_t(a) * uint32_t(b)); }
static inline int32_t wdiv(int32_t a, int32_t b) { return b == 0 ? 0 : int32_t(int64_t(a) / int64_t(b)); }
// A display list from a state from elsewhere (a watcher's snapshot) is walked safely too: its walk ends at the list's end
// (0x8000 words) or a command that doesn't go forward, an upload writes only what lands in its table, and an object's
// polygons stop at their data's end and before the points and polygons kept for a view run out. The game's own lists
// end with their 0xf well within, upload within their tables and draw far fewer: the same for every one of them
enum { LIST_WORDS = 0x8000, POINT_DB = 1000000 * 2, QUAD_DB = 1000000 };
// (a command's end, words on from off: the next command's place, or -1 past the list's end or not forward)
static inline int list_next(int off, int64_t words)
{
	const int64_t n = int64_t(off) + words;
	return n > off && n < LIST_WORDS ? int(n) : -1;
}
// (an upload of len entries to a table of n from its entry at: the i from i0 to i1 that land within it)
static inline void upload_range(int64_t at, int len, int64_t n, int &i0, int &i1)
{
	const int64_t most = std::max(len, 0);
	i0 = int(std::clamp<int64_t>(-at, 0, most));
	i1 = int(std::clamp<int64_t>(n - at, i0, most));
}
enum { MOIRE = 0x01000000 };
constexpr uint32_t MOIRE_MARK = 0x01000000;   // in a drawn pixel's unused top byte: already shaded
bool model1::s_moire_blend = false;
int model1::s_checker = 1;
int model1::s_mark_y1 = 1 << 30, model1::s_mark_y2 = -1;
bool model1::s_hd_raster = false;
std::vector<int32_t> model1::s_owner;
int32_t model1::s_owner_base = 0;
static int s_last_count = 0;           // the polygons in the last pass that noted owners
int model1::s_depth_w = 0;
int model1::s_depth_pass = 0;
thread_local int model1::s_cur_quad = 0;
thread_local bool model1::s_cur_fshadow = false;
// The polygons are drawn in row bands, several at once (draw_quads): each band notes its own
// shaded rows (merged after) and only plots its own rows of a wireframe line, which is clipped
// against the whole view as before so its pixels don't change.
static thread_local int t_mark_y1 = 1 << 30, t_mark_y2 = -1;
static thread_local int t_band_y1 = -(1 << 30), t_band_y2 = 1 << 30;
static thread_local rectangle t_full_clip;
static thread_local bool t_banded = false;
std::vector<uint8_t> model1::s_qstage;
// Recording for the GPU at 1x: the rasterizer's own spans, kept instead of drawn
static thread_local std::vector<gpu3d_span> *t_sink = nullptr;
static thread_local uint32_t t_sink_poly = 0;

// Crack-free filling for scales above 1: the edges are evaluated at each pixel row's centre from
// the vertices' unrounded positions, and a pixel is filled when its centre lies inside (left
// edge inclusive, right edge exclusive; rows half-open the same way). Two polygons that share an
// edge compute the same crossing on every row, so the pixels along it go to exactly one of them:
// no backdrop showing through between neighbours, nothing drawn twice.
void model1::fill_quad_hd(bitmap_rgb32 &bitmap, view_t *view, const quad_t &q, int color)
{
	float vx[4], vy[4];
	for (int i = 0; i < 4; i++) { vx[i] = q.p[i]->fx; vy[i] = q.p[i]->fy; }
	float ymin = std::min({vy[0], vy[1], vy[2], vy[3]}), ymax = std::max({vy[0], vy[1], vy[2], vy[3]});
	int y0 = std::max(view->y1, int(std::ceil(ymin - 0.5f)));
	int y1 = std::min(view->y2, int(std::ceil(ymax - 0.5f)) - 1);
	// The edges, set up once: each oriented top to bottom so both polygons sharing it compute it the
	// same way, horizontal ones dropped. The crossing below is the same expression as when this was
	// worked out on every row, so every pixel is the same.
	struct edge { float ax, ay, by, dx, dy; } e[4];
	int ne = 0;
	for (int i = 0; i < 4; i++) {
		int j = (i + 1) & 3;
		float ax = vx[i], ay = vy[i], bx = vx[j], by = vy[j];
		if (ay > by || (ay == by && ax > bx)) { std::swap(ax, bx); std::swap(ay, by); }
		if (ay == by) continue;
		e[ne++] = { ax, ay, by, bx - ax, by - ay };
	}
	for (int y = y0; y <= y1; y++) {
		float yc = y + 0.5f;
		float xs[4];
		int n = 0;
		for (int k = 0; k < ne; k++) {
			const edge &g = e[k];
			if (yc < g.ay || yc >= g.by) continue;
			xs[n++] = g.ax + (yc - g.ay) * g.dx / g.dy;
		}
		if (n < 2) continue;
		for (int a = 1; a < n; a++)        // (insertion sort: at most four)
			for (int b = a; b > 0 && xs[b] < xs[b - 1]; b--) std::swap(xs[b], xs[b - 1]);
		for (int k = 0; k + 1 < n; k += 2) {
			int xa = std::max(view->x1, int(std::ceil(xs[k] - 0.5f)));
			int xb = std::min(view->x2, int(std::ceil(xs[k + 1] - 0.5f)) - 1);
			if (xa > xb) continue;
			if (s_depth_pass && s_cur_fshadow) {   // a fighter's shadow
				uint32_t *pix = &bitmap.pix(y);
				const int32_t *own = &s_owner[size_t(y) * s_depth_w];
				for (int x = xa; x <= xb; x++) {
					if (pix[x] == KEY) {                   // over the 2D (in the GPU's parts): its half, for later
						t_mark_y1 = std::min(t_mark_y1, y);
						t_mark_y2 = std::max(t_mark_y2, y);
						pix[x] = SHADOW_KEY | ((uint32_t(color) >> 1) & 0x7f7f7f);
						continue;
					}
					const int o = own[x] - s_owner_base - 1;     // the polygon that painted it (< 0: none)
					if ((pix[x] & MOIRE_MARK) || (o >= 0 && !s_qstage[o])) continue;   // not on a fighter
					t_mark_y1 = std::min(t_mark_y1, y);
					t_mark_y2 = std::max(t_mark_y2, y);
					pix[x] = MOIRE_MARK | (((pix[x] >> 1) & 0x7f7f7f) + ((uint32_t(color) >> 1) & 0x7f7f7f));
				}
				continue;
			}
			if (s_depth_pass == 1 && !(color & MOIRE)) {   // who painted each pixel
				int32_t *own = &s_owner[size_t(y) * s_depth_w];
				std::fill(own + xa, own + xb + 1, s_owner_base + s_cur_quad + 1);
			}
			if (color & MOIRE) draw_hline_moired(bitmap, xa, xb, y, color);
			else draw_hline(bitmap, xa, xb, y, color);
		}
	}
}

uint32_t model1::readi(int adr) const
{
	return m_display_list_current[(adr + 0)&0x7fff] | (m_display_list_current[(adr + 1)&0x7fff] << 16);
}

int16_t model1::readi16(int adr) const
{
	return m_display_list_current[(adr + 0)&0x7fff];
}

float model1::readf(int adr) const
{
	return u2f(readi(adr));
}

// (room for another polygon in the view's points and polygons, with all its clipping's: 5 planes, at most 32 pieces)
bool model1::db_full() const
{
	return m_pointpt - &m_pointdb[0] > POINT_DB - 256 || m_quadpt - &m_quaddb[0] > QUAD_DB - 64;
}

// (a polygon's colour word, its address from the list; 0 outside the TGP RAM, which the game's never are)
uint16_t model1::tgp_word(uint32_t tex_adr) const
{
	const uint32_t i = tex_adr - 0x40000;
	return i < 0x100000 - 0x40000 ? m_tgp_ram[i] : 0;
}

void model1::view_t::transform_point(point_t *p) const
{
	point_t q = *p;
	float xx = translation[0] * q.x + translation[3] * q.y + translation[6] * q.z + translation[ 9] + vxx;
		p->y = translation[1] * q.x + translation[4] * q.y + translation[7] * q.z + translation[10] + vyy;
	float zz = translation[2] * q.x + translation[5] * q.y + translation[8] * q.z + translation[11] + vzz;
	p->x = ayyc * xx - ayys * zz;
	p->z = ayys * xx + ayyc * zz;
}

void model1::view_t::transform_vector(glm::vec3& p) const
{
	glm::vec3 q(p);
	glm::vec3 row1(translation[0], translation[3], translation[6]);
	glm::vec3 row2(translation[1], translation[4], translation[7]);
	glm::vec3 row3(translation[2], translation[5], translation[8]);
	p = glm::vec3(glm::dot(q, row1), glm::dot(q, row2), glm::dot(q, row3));
	//p->set_x(translation[0] * q.x() + translation[3] * q.y() + translation[6] * q.z());
	//p->set_y(translation[1] * q.x() + translation[4] * q.y() + translation[7] * q.z());
	//p->set_z(translation[2] * q.x() + translation[5] * q.y() + translation[8] * q.z());
}

void model1::cross_product(point_t* o, const point_t* p, const point_t* q) const
{
	o->x = (p->y * q->z) - (q->y * p->z);
	o->y = (p->z * q->x) - (q->z * p->x);
	o->z = (p->x * q->y) - (q->x * p->y);
}

float model1::view_determinant(const point_t *p1, const point_t *p2, const point_t *p3) const
{
	float x1 = p2->x - p1->x;
	float y1 = p2->y - p1->y;
	float z1 = p2->z - p1->z;
	float x2 = p3->x - p1->x;
	float y2 = p3->y - p1->y;
	float z2 = p3->z - p1->z;

	return p1->x * (y1 * z2 - y2 * z1) + p1->y * (z1 * x2 - z2 * x1) + p1->z * (x1 * y2 - x2 * y1);
}

void model1::view_t::project_point(point_t *p) const
{
	p->xx = p->x / p->z;
	p->yy = p->y / p->z;
	p->fx = ((xc + (p->xx * zoomx + viewx) + ext) * cz + cox) * scale;
	p->fy = ((yc - (p->yy * zoomy + viewy)) * cz + coy) * scale;
	p->s.x = int32_t(p->fx);
	p->s.y = int32_t(p->fy);
}

void model1::view_t::project_point_direct(point_t *p) const
{
	p->xx = p->x /*/ p->z*/;
	p->yy = p->y /*/ p->z*/;
	p->fx = (xc + p->xx + ext) * scale;
	p->fy = (yc - p->yy) * scale;
	p->s.x = int32_t(p->fx);
	p->s.y = int32_t(p->fy);
}

void model1::draw_hline(bitmap_rgb32 &bitmap, int x1, int x2, int y, int color)
{
	if (t_sink) { t_sink->push_back({ t_sink_poly, y, x1, x2 }); return; }
	uint32_t *const base = &bitmap.pix(y);
	while(x1 <= x2)
	{
		base[x1] = color;
		x1++;
	}
}

// Shadows: Arcade above 1x: the pixels x1..x2 of row y on the board's checkered mesh, scaled (squares of s_checker
// pixels, solid where the arcade pixel's (x ^ y) is even), each run handed to f(a, b)
template <class F>
static void checker_runs(int x1, int x2, int y, F f)
{
	const int n = model1::s_checker, odd = (y / n) & 1;
	for (int x = x1; x <= x2;) {
		const int cell = x / n, end = std::min(x2, cell * n + n - 1);
		if (((cell & 1) ^ odd) == 0) f(x, end);
		x = end + 1;
	}
}

void model1::draw_hline_moired(bitmap_rgb32 &bitmap, int x1, int x2, int y, int color)
{
	if (t_sink) {
		if (s_checker > 1) checker_runs(x1, x2, y, [&](int a, int b) { t_sink->push_back({ t_sink_poly, y, a, b }); });   // (the mesh's pixels: solid, G3_LINE)
		else t_sink->push_back({ t_sink_poly, y, x1, x2 });
		return;
	}
	uint32_t *const base = &bitmap.pix(y);
	if (s_moire_blend) {
		// The arcade's checkerboard shades a pixel once however many shadows overlap (they
		// all hit the same half of the pixels), so blend once: a marked pixel is already
		// shaded. Opaque polygons drawn later overwrite the mark; screen_update clears the rest.
		t_mark_y1 = std::min(t_mark_y1, y);
		t_mark_y2 = std::max(t_mark_y2, y);
		for (; x1 <= x2; x1++)
			if (base[x1] == KEY) base[x1] = SHADOW_KEY | ((uint32_t(color) >> 1) & 0x7f7f7f);   // over the 2D (GPU's parts): its half, for later
			else if (!(base[x1] & MOIRE_MARK))
				base[x1] = MOIRE_MARK | (((base[x1] >> 1) & 0x7f7f7f) + ((uint32_t(color) >> 1) & 0x7f7f7f));
		return;
	}
	const uint32_t c = uint32_t(color) & 0xffffff;   // (not the MOIRE flag: the top byte says "drawn" to the GPU)
	if (s_checker > 1) {   // (Shadows: Arcade above 1x: the board's mesh, an arcade pixel a square)
		checker_runs(x1, x2, y, [&](int a, int b) { std::fill(base + a, base + b + 1, c); });
		return;
	}
	while(x1 <= x2)
	{
		if(!((x1^y) & 1))
		{
			base[x1] = c;
		}
		x1++;
	}
}

void model1::fill_slope(bitmap_rgb32 &bitmap, view_t *view, int color, int32_t x1, int32_t x2, int32_t sl1, int32_t sl2, int32_t y1, int32_t y2, int32_t *nx1, int32_t *nx2)
{
	if(y1 > view->y2)
	{
		return;
	}

	if (y2 <= view->y1)
	{
		int delta = wsub(y2, y1);
		*nx1 = wadd(x1, wmul(delta, sl1));
		*nx2 = wadd(x2, wmul(delta, sl2));
		return;
	}

	if (y2 > view->y2)
	{
		y2 = view->y2 + 1;
	}

	if (y1 < view->y1)
	{
		int delta = wsub(view->y1, y1);
		x1 = wadd(x1, wmul(delta, sl1));
		x2 = wadd(x2, wmul(delta, sl2));
		y1 = view->y1;
	}

	if (x1 > x2 || (x1 == x2 && sl1 > sl2))
	{
		int32_t t = x1;
		x1 = x2;
		x2 = t;

		t = sl1;
		sl1 = sl2;
		sl2 = t;

		int32_t *tp = nx1;
		nx1 = nx2;
		nx2 = tp;
	}

	while(y1 < y2)
	{
		if(y1 >= view->y1)
		{
			int xx1 = x1>>FRAC_SHIFT;
			int xx2 = x2>>FRAC_SHIFT;
			if(xx1 <= view->x2 || xx2 >= view->x1)
			{
				if(xx1 < view->x1)
				{
					xx1 = view->x1;
				}
				if(xx2 > view->x2)
				{
					xx2 = view->x2;
				}

				if(color & MOIRE)
				{
					draw_hline_moired(bitmap, xx1, xx2, y1, color);
				}
				else
				{
					draw_hline(bitmap, xx1, xx2, y1, color);
				}
			}
		}

		x1 = wadd(x1, sl1);
		x2 = wadd(x2, sl2);
		y1++;
	}
	*nx1 = x1;
	*nx2 = x2;
}

void model1::fill_line(bitmap_rgb32 &bitmap, view_t *view, int color, int32_t y, int32_t x1, int32_t x2)
{
	int xx1 = x1>>FRAC_SHIFT;
	int xx2 = x2>>FRAC_SHIFT;

	if(y > view->y2 || y < view->y1)
		return;

	if(xx1 <= view->x2 || xx2 >= view->x1) {
		if(xx1 < view->x1)
			xx1 = view->x1;
		if(xx2 > view->x2)
			xx2 = view->x2;

		if(color & MOIRE)
			draw_hline_moired(bitmap, xx1, xx2, y, color);
		else
			draw_hline(bitmap, xx1, xx2, y, color);
	}
}

// Draw a solid line between two screen points (integer Bresenham).  Wireframe
// primitives reach the rasterizer as a degenerate quad with two coincident
// vertex pairs (A,A,B,B); the scanline filler only touches one pixel per row,
// collapsing near-horizontal wires to dots (e.g. the Star Wars Arcade target
// box).  The endpoints come from the unclipped projection and can be garbage
// (a degenerate projection yields inf/NaN, which float->int conversion turns
// into INT32_MIN on x86 hosts), so clip the segment to the viewport first,
// like fill_slope() does for the filler - unclipped, wingwar hung during boot
// walking a ~2^31-pixel line.
// A wireframe line's pixels (clipped, then Bresenham), each handed to plot(x, y): the CPU draws
// them, the GPU's recording keeps them
template <class F>
static void line_pixels(const rectangle &clip, int bw, int bh, int x1, int y1, int x2, int y2, bool moire, F plot)
{
	// Liang-Barsky clip against the viewport rectangle (doubles hold every
	// int32 exactly, so in-range endpoints pass through unchanged)
	const double lx1 = x1, ly1 = y1;
	const double cdx = double(x2) - lx1, cdy = double(y2) - ly1;
	const double p[4] = { -cdx, cdx, -cdy, cdy };
	const double q[4] = { lx1 - clip.min_x, clip.max_x - lx1, ly1 - clip.min_y, clip.max_y - ly1 };
	double t0 = 0.0, t1 = 1.0;
	for (int i = 0; i < 4; i++)
	{
		if (p[i] == 0.0)
		{
			if (q[i] < 0.0)
				return; // parallel to this edge and outside it
		}
		else
		{
			const double t = q[i] / p[i];
			if (p[i] < 0.0)
				t0 = std::max(t0, t);
			else
				t1 = std::min(t1, t);
		}
	}
	if (t0 > t1)
		return; // entirely outside the viewport

	if (t1 < 1.0)
	{
		x2 = int(std::lround(lx1 + t1 * cdx));
		y2 = int(std::lround(ly1 + t1 * cdy));
	}
	if (t0 > 0.0)
	{
		x1 = int(std::lround(lx1 + t0 * cdx));
		y1 = int(std::lround(ly1 + t0 * cdy));
	}

	int dx = std::abs(x2 - x1), dy = std::abs(y2 - y1);
	int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
	int err = dx - dy;
	for (;;)
	{
		if (x1 >= 0 && x1 < bw && y1 >= 0 && y1 < bh && y1 >= t_band_y1 && y1 <= t_band_y2)
			if (!moire || !(((x1 / model1::s_checker) ^ (y1 / model1::s_checker)) & 1))
				plot(x1, y1);
		if (x1 == x2 && y1 == y2)
			break;
		int e2 = 2 * err;
		if (e2 > -dy) { err -= dy; x1 += sx; }
		if (e2 < dx)  { err += dx; y1 += sy; }
	}
}


static void draw_wireframe_line(bitmap_rgb32 &bitmap, const rectangle &clip, int x1, int y1, int x2, int y2, uint32_t color, bool moire)
{
	line_pixels(clip, bitmap.width(), bitmap.height(), x1, y1, x2, y2, moire, [&](int x, int y) { bitmap.pix(y, x) = color; });
}

void model1::fill_quad(bitmap_rgb32 &bitmap, view_t *view, const quad_t& q) const
{
	spoint_t p[8];
	int color = q.col;
	// TESTONLY (VF_WIREFRAME=rrggbb, the trailer's): the fighters' polygons as their edges in one
	// colour, nothing else drawn (no stage, no shadows)
	if (static const char *wf = getenv("VF_WIREFRAME"); wf) {
		static const uint32_t wcol = uint32_t(strtoul(wf, nullptr, 16)) | 0xff000000u;
		if (stage_model(q.obj) || (q.col >= 0 && (q.col & 0x01000000))) return;
		const rectangle clip = t_banded ? t_full_clip : rectangle(view->x1, view->x2, view->y1, view->y2);
		for (int i = 0; i < 4; i++) {
			const point_t *a = q.p[i], *b = q.p[(i + 1) & 3];
			if (a->s.x != b->s.x || a->s.y != b->s.y) draw_wireframe_line(bitmap, clip, a->s.x, a->s.y, b->s.x, b->s.y, wcol, false);
		}
		return;
	}

	if (color < 0)
	{
		color = -1 - color;
		M1_LOG(LOG_TGP, "VIDEOD: Q (%d, %d)-(%d, %d)-(%d, %d)-(%d, %d)\n",
					q.p[0]->s.x, q.p[0]->s.y,
					q.p[1]->s.x, q.p[1]->s.y,
					q.p[2]->s.x, q.p[2]->s.y,
					q.p[3]->s.x, q.p[3]->s.y);
	}

	// A wireframe primitive arrives as a degenerate quad with only two distinct
	// screen vertices (A,A,B,B); rasterize it as a line so near-horizontal wires
	// keep their full span instead of collapsing to one pixel per row.
	{
		int ax = q.p[0]->s.x, ay = q.p[0]->s.y;
		int bx = ax, by = ay, ndist = 1;
		for (int i = 1; i < 4; i++)
		{
			int vx = q.p[i]->s.x, vy = q.p[i]->s.y;
			if (vx == ax && vy == ay)
				continue;
			if (ndist == 1)
			{
				bx = vx;
				by = vy;
				ndist = 2;
			}
			else if (vx != bx || vy != by)
			{
				ndist = 3;
				break;
			}
		}
		if (ndist == 2)
		{
			// clip to the viewport, exactly like the scanline filler below does
			draw_wireframe_line(bitmap, t_banded ? t_full_clip : rectangle(view->x1, view->x2, view->y1, view->y2), ax, ay, bx, by, color & ~MOIRE, (color & MOIRE) != 0);
			return;
		}
	}

	if (s_hd_raster)
	{
		fill_quad_hd(bitmap, view, q, color);
		return;
	}

	for (int i = 0; i < 4; i++)
	{
		p[i].x = p[i+4].x = q.p[i]->s.x << FRAC_SHIFT;
		p[i].y = p[i+4].y = q.p[i]->s.y;
	}

	int pmin = 0;
	int pmax = 0;
	for (int i = 1; i < 4; i++)
	{
		if(p[i].y < p[pmin].y)
		{
			pmin = i;
		}
		if(p[i].y > p[pmax].y)
		{
			pmax = i;
		}
	}

	int32_t cury = p[pmin].y;
	int32_t limy = p[pmax].y;

	int32_t x1, x2;
	if (cury == limy)
	{
		x1 = p[0].x;
		x2 = p[0].x;
		for (int i = 1; i < 4; i++)
		{
			if (p[i].x < x1)
			{
				x1 = p[i].x;
			}
			if (p[i].x > x2)
			{
				x2 = p[i].x;
			}
		}
		fill_line(bitmap, view, color, cury, x1, x2);
		return;
	}

	if(cury > view->y2)
	{
		return;
	}
	if(limy <= view->y1)
	{
		return;
	}

	if(limy > view->y2)
	{
		limy = view->y2;
	}

	int ps1 = pmin+4;
	int ps2 = pmin;

	goto startup;

	int32_t sl1, sl2;
	for(;;)
	{
		if (p[ps1 - 1].y == p[ps2 + 1].y)
		{
			fill_slope(bitmap, view, color, x1, x2, sl1, sl2, cury, p[ps1 - 1].y, &x1, &x2);
			cury = p[ps1 - 1].y;
			if(cury >= limy)
			{
				break;
			}
			ps1--;
			ps2++;

		startup:
			while(p[ps1-1].y == cury)
			{
				ps1--;
			}
			while(p[ps2+1].y == cury)
			{
				ps2++;
			}
			x1 = p[ps1].x;
			x2 = p[ps2].x;
			sl1 = wdiv(wsub(x1, p[ps1 - 1].x), wsub(cury, p[ps1 - 1].y));
			sl2 = wdiv(wsub(x2, p[ps2 + 1].x), wsub(cury, p[ps2 + 1].y));
		}
		else if (p[ps1 - 1].y < p[ps2 + 1].y)
		{
			fill_slope(bitmap, view, color, x1, x2, sl1, sl2, cury, p[ps1 - 1].y, &x1, &x2);
			cury = p[ps1 - 1].y;
			if(cury >= limy)
			{
				break;
			}
			ps1--;
			while(p[ps1 - 1].y == cury)
			{
				ps1--;
			}
			x1 = p[ps1].x;
			sl1 = wdiv(wsub(x1, p[ps1 - 1].x), wsub(cury, p[ps1 - 1].y));
		}
		else
		{
			fill_slope(bitmap, view, color, x1, x2, sl1, sl2, cury, p[ps2 + 1].y, &x1, &x2);
			cury = p[ps2 + 1].y;
			if(cury >= limy)
			{
				break;
			}
			ps2++;
			while(p[ps2 + 1].y == cury)
			{
				ps2++;
			}
			x2 = p[ps2].x;
			sl2 = wdiv(wsub(x2, p[ps2 + 1].x), wsub(cury, p[ps2 + 1].y));
		}
	}
	if(cury == limy)
	{
		fill_line(bitmap, view, color, cury, x1, x2);
	}
}

#if 0
void model1::draw_line(bitmap_rgb32 &bitmap, model1::view_t *view, int color, int x1, int y1, int x2, int y2) const
{
	if ((x1 < view->x1 && x2 < view->x1) ||
		(x1 > view->x2 && x2 > view->x2) ||
		(y1 < view->y1 && y2 < view->y1) ||
		(y1 > view->y2 && y2 > view->y2))
		return;

	int x = x1;
	int y = y1;
	int s1x = 1;
	int s1y = 0;
	int s2x = 0;
	int s2y = 1;

	int d1 = x2-x1;
	int d2 = y2-y1;
	if (d1 < 0)
	{
		s1x = -s1x;
		d1 = -d1;
	}
	if (d2 < 0)
	{
		s2y = -s2y;
		d2 = -d2;
	}
	if (d1 < d2)
	{
		int t = s1x;
		s1x = s2x;
		s2x = t;
		t = s1y;
		s1y = s2y;
		s2y = t;
		t = d1;
		d1 = d2;
		d2 = t;
	}

	if(d1 > 600)
	{
		return;
	}

	int cur = 0;
	while (x != x2 || y != y2)
	{
		if (x >= view->x1 && x <= view->x2 && y >= view->y1 && y <= view->y2)
		{
			bitmap.pix(y, x) = color;
		}
		x += s1x;
		y += s1y;
		cur += d2;
		if (cur >= d1)
		{
			cur -= d1;
			x += s2x;
			y += s2y;
		}
	}
	if (x >= view->x1 && x <= view->x2 && y >= view->y1 && y <= view->y2)
	{
		bitmap.pix(y, x) = color;
	}
}
#endif

static int comp_quads(const void *q1, const void *q2)
{
	model1::quad_t* const* c1 = static_cast<model1::quad_t* const*>(q1);
	model1::quad_t* const* c2 = static_cast<model1::quad_t* const*>(q2);

	return (*c1)->compare(*c2);
}

int model1::quad_t::compare(const model1::quad_t* other) const
{
	float z2 = other->z;

	if (z < z2)
		return +1;
	if (z > z2)
		return -1;

	if (this - other < 0)
		return -1;

	return +1;
}

void model1::sort_quads() const
{
	static const bool timed = getenv("VF_TIME_QUAD_SORT") != nullptr;   // (tests: its time, now and then)
	struct timer {
		bool on; uint64_t t0;
		~timer()
		{
			if (!on) return;
			static uint64_t ns = 0, n = 0;
			ns += trace_ns() - t0;
			if (++n % 1000 == 0) fprintf(stderr, "quad sort: %.1f us a list (%llu lists)\n", ns / 1e3 / double(n), (unsigned long long)n);
		}
	} tm{ timed, timed ? trace_ns() : 0 };
	const int count = m_quadpt - &m_quaddb[0];
	for (int i = 0; i < count; i++)
	{
		m_quadind[i] = &m_quaddb[i];
	}
	// (the order comp_quads gives, the farthest first and ties in list order, in three radix passes of 11 bits over
	// the depths' bits, as VF4's sort_by_zkey: qsort's calls through comp_quads cost several times as much. -0 and +0,
	// equal to it, one key here. A NaN depth, which compares equal to everything, leaves the order qsort's)
	static const bool old_sort = getenv("VF_QSORT_QUADS") != nullptr;   // (tests: qsort, as before)
	struct keyed { uint32_t k; quad_t *q; };
	static thread_local std::vector<keyed> a, b;
	a.resize(size_t(count));
	b.resize(size_t(count));
	bool nan = old_sort;
	for (int i = 0; i < count && !nan; i++) {
		uint32_t u;
		memcpy(&u, &m_quaddb[i].z, 4);
		if ((u & 0x7fffffffu) > 0x7f800000u) nan = true;
		if ((u & 0x7fffffffu) == 0) u = 0;
		u = (u & 0x80000000u) ? ~u : u | 0x80000000u;   // (ascending as the floats)
		a[size_t(i)] = { ~u, &m_quaddb[i] };   // (descending: the farthest first)
	}
	if (nan || count < 2) {
		qsort(&m_quadind[0], count, sizeof(model1::quad_t*), comp_quads);
		return;
	}
	uint32_t cnt[3][2048] = {};
	for (int i = 0; i < count; i++) {
		const uint32_t k = a[size_t(i)].k;
		cnt[0][k & 2047]++; cnt[1][(k >> 11) & 2047]++; cnt[2][k >> 22]++;
	}
	keyed *src = a.data(), *dst = b.data();
	for (int p = 0; p < 3; p++) {
		const int sh = p * 11;
		uint32_t *c = cnt[p];
		if (c[(src[0].k >> sh) & 2047] == uint32_t(count)) continue;   // (one bucket: nothing moves)
		uint32_t sum = 0;
		for (int k = 0; k < 2048; k++) { const uint32_t x = c[k]; c[k] = sum; sum += x; }
		for (int i = 0; i < count; i++) dst[c[(src[i].k >> sh) & 2047]++] = src[i];
		std::swap(src, dst);
	}
	for (int i = 0; i < count; i++) m_quadind[i] = src[i].q;
	if (static const bool check = getenv("VF_CHECK_QUAD_SORT") != nullptr; check) {   // (tests: the same order as qsort's)
		std::vector<quad_t *> q(static_cast<size_t>(count));
		for (int i = 0; i < count; i++) q[size_t(i)] = &m_quaddb[i];
		qsort(q.data(), count, sizeof(model1::quad_t*), comp_quads);
		static uint64_t lists = 0, wrong = 0;
		lists++;
		if (!std::equal(q.begin(), q.end(), &m_quadind[0])) wrong++;
		if (lists % 500 == 0 || (wrong && wrong < 5)) fprintf(stderr, "quad sort check: %llu lists, %llu differ (this one %d quads)\n", (unsigned long long)lists, (unsigned long long)wrong, count);
	}
}

void model1::unsort_quads() const
{
	const int count = m_quadpt - &m_quaddb[0];
	for (int i = 0; i < count; i++)
	{
		m_quadind[i] = &m_quaddb[i];
	}
}


void model1::draw_quads(bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	view_t *view = m_view.get();
	int count = m_quadpt - &m_quaddb[0];
	m_frame_quads += count;
	if (count > 0) {                                 // the rows the 3D may draw in (the GPU's parts)
		m_d3_y0 = std::min(m_d3_y0, std::max(view->y1, cliprect.min_y));
		m_d3_y1 = std::max(m_d3_y1, std::min(view->y2, cliprect.max_y));
	}

	/* clip to the cliprect */
	int save_x1 = view->x1;
	int save_x2 = view->x2;
	int save_y1 = view->y1;
	int save_y2 = view->y2;
	view->x1 = std::max(view->x1, cliprect.min_x);
	view->x2 = std::min(view->x2, cliprect.max_x);
	view->y1 = std::max(view->y1, cliprect.min_y);
	view->y2 = std::min(view->y2, cliprect.max_y);

	if (m_rec) { if (count > 0) record_quads(view, count); }
	else {
		const uint64_t t0 = trace_ns();
		raster_quads(bitmap, view, count);
		m_raster_ms += (trace_ns() - t0) / 1e6;
	}

	view->x1 = save_x1;
	view->x2 = save_x2;
	view->y1 = save_y1;
	view->y2 = save_y2;
}

// The CPU's drawing of the list (m_quadind's first `count`) within the view's clip
void model1::raster_quads(bitmap_rgb32 &bitmap, view_t *view, int count)
{
	// debug: VF_PICK=x,y,frame prints every polygon that writes that pixel on that frame
	static int pick_x = -1, pick_y = -1, pick_f = -1;
	static const char *pick_env = getenv("VF_PICK");
	if (pick_x < 0 && pick_env) sscanf(pick_env, "%d,%d,%d", &pick_x, &pick_y, &pick_f);
	const bool picking = pick_x >= 0 && int(m_frame) == pick_f && pick_x < bitmap.width() && pick_y < bitmap.height();
	// Above 1x (with the blended shadows): the polygons paint in the arcade's order, noting which
	// painted each pixel, and a fighter's shadow doesn't shade a fighter (the arcade's
	// one-depth-per-polygon sort let it paint over one lying on the floor). VF's shadows sit off
	// the floor, so depth can't tell floor from fighter; the model can: the stages' come first in
	// the polygon data, the fighters' from 80000 on.
	static const bool no_depth = getenv("VF_NO_SHADOW_DEPTH") != nullptr;   // testing: the arcade's order
	const bool depth = s_hd_raster && s_moire_blend && !no_depth;
	if (depth) {
		// the owners: numbered above every earlier pass's (and the buffer cleared when they run out),
		// instead of clearing the picture's worth each time
		const size_t n = size_t(bitmap.width()) * bitmap.height();
		if (bitmap.width() != s_depth_w || s_owner.size() < n || int64_t(s_owner_base) + s_last_count + count + 2 >= INT32_MAX) {
			s_depth_w = bitmap.width();
			s_owner.assign(std::max(n, s_owner.size()), 0);
			s_owner_base = 0;
		} else
			s_owner_base += s_last_count + 1;
		s_last_count = count;
		s_qstage.resize(count);
		for (int i = 0; i < count; i++) s_qstage[i] = stage_model(m_quadind[i]->obj);
		s_depth_pass = 1;
	}
	struct pass_end { ~pass_end() { s_depth_pass = 0; s_cur_fshadow = false; } } pass_end_;
	// Above 1x: the rows in bands, a thread each, every band drawing all the polygons in order
	// within its rows: the same picture, several times faster. (Picking prints, so stays serial.)
	static const bool serial = getenv("VF_SERIAL_POLYS") != nullptr;   // testing: the one-thread path
	if (s_hd_raster && !picking && !serial && count > 0 && view->y2 >= view->y1) {
		const rectangle full(view->x1, view->x2, view->y1, view->y2);
		const view_t vbase = *view;
		std::mutex marks;
		parallel_rows(view->y2 - view->y1 + 1, [&](int r0, int r1) {
			view_t v = vbase;
			v.y1 = vbase.y1 + r0;
			v.y2 = vbase.y1 + r1 - 1;
			t_banded = true; t_full_clip = full; t_band_y1 = v.y1; t_band_y2 = v.y2;
			t_mark_y1 = 1 << 30; t_mark_y2 = -1;
			s_cur_fshadow = false;
			for (int i = 0; i < count; i++) {
				s_cur_quad = i;
				s_cur_fshadow = depth && fighter_shadow(*m_quadind[i]);
				fill_quad(bitmap, &v, *m_quadind[i]);
			}
			s_cur_fshadow = false;
			t_banded = false; t_band_y1 = -(1 << 30); t_band_y2 = 1 << 30;
			std::lock_guard<std::mutex> lk(marks);
			s_mark_y1 = std::min(s_mark_y1, t_mark_y1);
			s_mark_y2 = std::max(s_mark_y2, t_mark_y2);
		}, 4);                        // 4 bands a thread, taken as threads free up: the floor rows are heavy
		count = 0;                    // drawn: skip the serial loop below
	}
	t_mark_y1 = 1 << 30; t_mark_y2 = -1;
	struct merge_marks { ~merge_marks() { s_mark_y1 = std::min(s_mark_y1, t_mark_y1); s_mark_y2 = std::max(s_mark_y2, t_mark_y2); } } merge_marks_;
	for (int i = 0; i < count; i++)
	{
		s_cur_quad = i;
		s_cur_fshadow = depth && fighter_shadow(*m_quadind[i]);
		uint32_t before = picking ? bitmap.pix(pick_y, pick_x) : 0;
		fill_quad(bitmap, view, *m_quadind[i]);
		if (picking && bitmap.pix(pick_y, pick_x) != before) {
			const quad_t &q = *m_quadind[i];
			fprintf(stderr, "pick: quad %d/%d obj %06x col %06x z %.2f:", i, count, q.obj, q.col & 0xffffff, q.z);
			for (int k = 0; k < 4; k++)
				fprintf(stderr, " (%d,%d z%.2f)", q.p[k]->s.x, q.p[k]->s.y, q.p[k]->z);
			fprintf(stderr, "\n");
		}
#if 0
		quad_t *q = m_quadind[i];
		draw_line(bitmap, m_palette->black_pen(), q.p[0]->s.x, q.p[0]->s.y, q.p[1]->s.x, q.p[1]->s.y);
		draw_line(bitmap, m_palette->black_pen(), q.p[1]->s.x, q.p[1]->s.y, q.p[2]->s.x, q.p[2]->s.y);
		draw_line(bitmap, m_palette->black_pen(), q.p[2]->s.x, q.p[2]->s.y, q.p[3]->s.x, q.p[3]->s.y);
		draw_line(bitmap, m_palette->black_pen(), q.p[3]->s.x, q.p[3]->s.y, q.p[0]->s.x, q.p[0]->s.y);
#endif
	}

}
#if 0
uint16_t model1::scale_color(uint16_t color, float level) const
{
	int r = ((color >> 10) & 31) * level;
	int g = ((color >>  5) & 31) * level;
	int b =         (color & 31) * level;
	return (r << 10) | (g << 5) | b;
}
#endif
// xe = xc + (x/z * zm + tx)
// xe < x1 => xc + (x/z * zm + tx) < x1
//         => x/z < (x1-xc-tx)/zm
//         => x < z*(x1-xc-tx)/zm

// ye = yc - (y/z * zm + ty)
// ye < y1 => yc - (y/z * zm + ty) < y1
//         => -y/z < (y1-yc+ty)/zm
//         => y > -z*(y1-yc+ty)/zm

// xf = zf*a
// xx = x1*t+x2(1-t); zz = z1*t+z2(1-t)
// => x1*t+x2(1-t) = z1*t*a+z2*(1-t)*a
// => t*(x1-x2+a*(z2-z1) = -x2+a*z2
// => t = (z2*a-x2)/((z2-z1)*a-(x2-x1))

void model1::view_t::recompute_frustum()
{
	// MAME's frustum runs through the last pixel's corner; the crack-free filler samples pixel
	// centres, so above 1x it reaches the far edge of the last row and column
	const float edge = s_hd_raster ? 1.0f : 0.0f;
	if (cz != 1 || cox != 0 || coy != 0) {   // (set_crop: the part of the view the clip then shows)
		const float l = (lx1 + ext - cox) / cz - ext, r = (lx2 + edge + ext - cox) / cz - ext;
		const float b = (ly1 - coy) / cz, t = (ly2 + edge - coy) / cz;
		a_left   = ( l - xc - viewx) / zoomx;
		a_right  = ( r - xc - viewx) / zoomx;
		a_bottom = (-b + yc - viewy) / zoomy;
		a_top    = (-t + yc - viewy) / zoomy;
		return;
	}
	a_left   = ( lx1 - xc - viewx) / zoomx;
	a_right  = ( lx2 + edge - xc - viewx) / zoomx;
	a_bottom = (-ly1 + yc - viewy) / zoomy;
	a_top    = (-(ly2 + edge) + yc - viewy) / zoomy;
}

bool model1::fclip_isc_bottom(view_t *view, point_t *p)
{
	return p->y > (p->z * view->a_bottom);
}

void model1::fclip_clip_bottom(view_t *view, point_t *pt, point_t *p1, point_t *p2)
{
	float t = (p2->z * view->a_bottom-p2->y) / ((p2->z - p1->z) * view->a_bottom - (p2->y - p1->y));
	pt->x = p1->x * t + p2->x * (1 - t);
	pt->y = p1->y * t + p2->y * (1 - t);
	pt->z = p1->z * t + p2->z * (1 - t);
	view->project_point(pt);
}

bool model1::fclip_isc_top(view_t *view, point_t *p)
{
	return p->y < (p->z * view->a_top);
}

void model1::fclip_clip_top(view_t *view, point_t *pt, point_t *p1, point_t *p2)
{
	float t = (p2->z * view->a_top - p2->y) / ((p2->z - p1->z) * view->a_top - (p2->y - p1->y));
	pt->x = p1->x * t + p2->x * (1 - t);
	pt->y = p1->y * t + p2->y * (1 - t);
	pt->z = p1->z * t + p2->z * (1 - t);
	view->project_point(pt);
}

bool model1::fclip_isc_left(view_t *view, point_t *p)
{
	return p->x < (p->z * view->a_left);
}

void model1::fclip_clip_left(view_t *view, point_t *pt, point_t *p1, point_t *p2)
{
	float t = (p2->z * view->a_left - p2->x) / ((p2->z - p1->z) * view->a_left - (p2->x - p1->x));
	pt->x = p1->x * t + p2->x * (1 - t);
	pt->y = p1->y * t + p2->y * (1 - t);
	pt->z = p1->z * t + p2->z * (1 - t);
	view->project_point(pt);
}

bool model1::fclip_isc_right(view_t *view, point_t *p)
{
	return p->x > (p->z * view->a_right);
}

void model1::fclip_clip_right(view_t *view, point_t *pt, point_t *p1, point_t *p2)
{
	float t = (p2->z * view->a_right - p2->x) / ((p2->z - p1->z) * view->a_right - (p2->x - p1->x));
	pt->x = p1->x * t + p2->x * (1 - t);
	pt->y = p1->y * t + p2->y * (1 - t);
	pt->z = p1->z * t + p2->z * (1 - t);
	view->project_point(pt);
}

// The free camera's near plane: z = FC_NEAR (a point behind the eye can't be projected, and the game's camera never
// had one there: its four planes alone)
void model1::fclip_clip_near(view_t *view, point_t *pt, point_t *p1, point_t *p2)
{
	const float t = (p2->z - FC_NEAR) / (p2->z - p1->z);
	pt->x = p1->x * t + p2->x * (1 - t);
	pt->y = p1->y * t + p2->y * (1 - t);
	pt->z = FC_NEAR;
	view->project_point(pt);
}

void model1::fclip_push_quad_next(int level, quad_t& q, point_t *p1, point_t *p2, point_t *p3, point_t *p4)
{
	quad_t cquad(q.col, q.z, p1, p2, p3, p4);
	fclip_push_quad(level+1, cquad);
}

void model1::fclip_push_quad(int level, quad_t& q)
{
	view_t *view = m_view.get();

	if (level == 5)
	{
		M1_LOG(LOG_TGP, "VIDEOCQ %d", level);
		for (int i = 0; i < 4; i++)
			M1_LOG(LOG_TGP, " (%f, %f, %f)", q.p[i]->x, q.p[i]->y, q.p[i]->z);
		M1_LOG(LOG_TGP, "\n");
		*m_quadpt = q;
		m_quadpt++;
		return;
	}

	bool is_out[4];
	for (int i = 0; i < 4; i++)
	{
		is_out[i] = m_clipfn[level].m_isclipped(view, q.p[i]);
	}

	M1_LOG(LOG_TGP, "VIDEOCQ %d", level);
	for (int i = 0; i < 4; i++)
		M1_LOG(LOG_TGP, " (%f, %f, %f, %d)", q.p[i]->x, q.p[i]->y, q.p[i]->z, is_out[i]);
	M1_LOG(LOG_TGP, "\n");

	// No clipping
	if(!is_out[0] && !is_out[1] && !is_out[2] && !is_out[3])
	{
		fclip_push_quad(level+1, q);
		return;
	}

	// Full clipping
	if(is_out[0] && is_out[1] && is_out[2] && is_out[3])
		return;

	// Find n so that point n is clipped and n-1 isn't
	int i;
	for (i = 0; i < 4; i++)
		if(is_out[i] && !is_out[(i-1)&3])
			break;

	point_t* pt[4];
	bool is_out2[4];
	for (int j = 0; j < 4; j++)
	{
		pt[j] = q.p[(i + j) & 3];
		is_out2[j] = is_out[(i + j) & 3];
	}

	// At this point, pt[0] is clipped out and pt[3] isn't.  Test for the 4 possible cases
	if (is_out2[1])
	{
		if (is_out2[2])
		{
			// pt 0,1,2 clipped out, one triangle left
			m_clipfn[level].m_clip(view, m_pointpt, pt[2], pt[3]);
			point_t* pi1 = m_pointpt++;
			m_clipfn[level].m_clip(view, m_pointpt, pt[3], pt[0]);
			point_t* pi2 = m_pointpt++;
			fclip_push_quad_next(level, q, pi1, pt[3], pi2, pi2);
		}
		else
		{
			// pt 0,1 clipped out, one quad left
			m_clipfn[level].m_clip(view, m_pointpt, pt[1], pt[2]);
			point_t* pi1 = m_pointpt++;
			m_clipfn[level].m_clip(view, m_pointpt, pt[3], pt[0]);
			point_t* pi2 = m_pointpt++;
			fclip_push_quad_next(level, q, pi1, pt[2], pt[3], pi2);
		}
	}
	else
	{
		if (is_out2[2])
		{
			// pt 0,2 clipped out, shouldn't happen, two triangles
			m_clipfn[level].m_clip(view, m_pointpt, pt[0], pt[1]);
			point_t* pi1 = m_pointpt++;
			m_clipfn[level].m_clip(view, m_pointpt, pt[1], pt[2]);
			point_t* pi2 = m_pointpt++;
			fclip_push_quad_next(level, q, pi1, pt[1], pi2, pi2);
			m_clipfn[level].m_clip(view, m_pointpt, pt[2], pt[3]);
			pi1 = m_pointpt++;
			m_clipfn[level].m_clip(view, m_pointpt, pt[3], pt[0]);
			pi2 = m_pointpt++;
			fclip_push_quad_next(level, q, pi1, pt[3], pi2, pi2);
		}
		else
		{
			// pt 0 clipped out, one decagon left, split in quad+tri
			m_clipfn[level].m_clip(view, m_pointpt, pt[0], pt[1]);
			point_t* pi1 = m_pointpt++;
			m_clipfn[level].m_clip(view, m_pointpt, pt[3], pt[0]);
			point_t* pi2 = m_pointpt++;
			fclip_push_quad_next(level, q, pi1, pt[1], pt[2], pt[3]);
			fclip_push_quad_next(level, q, pt[3], pi2, pi1, pi1);
		}
	}
}

float model1::min4f(float a, float b, float c, float d)
{
	float m = a;
	if(b<m)
		m = b;
	if(c<m)
		m = c;
	if(d<m)
		m = d;
	return m;
}

float model1::max4f(float a, float b, float c, float d)
{
	float m = a;
	if (b > m)
		m = b;
	if (c > m)
		m = c;
	if (d > m)
		m = d;
	return m;
}

#ifdef UNUSED_DEFINITION
static const uint8_t num_of_times[]={1,1,1,1,2,2,2,3};
#endif
float model1::compute_specular(glm::vec3& normal, glm::vec3& light, float diffuse, int lmode)
{
	if (!m_view->spec_enable)
		return 0.0f;

	const lightparam_t &lp = m_view->lightparams[lmode];
	if (lp.p == 0 || lp.s <= 0.0f)
		return 0.0f;

	// z component of the reflected light vector, as computed by the Model 2
	// GEO program: R.z = 2*(N.L)*N.z - L.z, raised to a power of two selected
	// by the power field and scaled by the specular scale.
	float s = (2.0f * diffuse * normal.z) - light.z;
	if (s <= 0.0f)
		return 0.0f;
	if (lp.p >= 2)
		s *= s;
	if (lp.p >= 4)
		s *= s;
	if (lp.p >= 7)
		s *= s;
	return std::min(s * lp.s, 1.0f);
}

// old_z is the flat-z "reuse" register (poly zmode 0 = keep previous poly's
// sort z). It persists ACROSS objects within a display-list walk: NetMerc's
// garage door wings (all-zmode-0 dynamic objects) must inherit the ~325k z of
// the preceding object so the z~40k wall occludes them (real-hardware
// capture); resetting per object made them sort at z=0 (nearest) and paint
// through the wall.
// A model's own points (its first two, then two a polygon, 10 words each), kept by address
const std::vector<std::array<float, 3>> &model1::model_points(const float *poly_data, uint32_t poly_adr)
{
	auto [it, fresh] = m_model_points.try_emplace(poly_adr);
	if (fresh) {
		auto &v = it->second;
		v.push_back({ poly_data[poly_adr], poly_data[poly_adr + 1], poly_data[poly_adr + 2] });
		v.push_back({ poly_data[poly_adr + 3], poly_data[poly_adr + 4], poly_data[poly_adr + 5] });
		// (to a type 0, within its region: the polygon RAM's 0x400000 words or the ROM's)
		const size_t words = poly_data == reinterpret_cast<const float *>(m_poly_rom) ? m_regions.polygons.size() / 4 : 0x400000;
		for (uint32_t a = poly_adr + 6, n = 0; n < 4096 && a + 10 <= words && (*reinterpret_cast<const uint32_t *>(poly_data + a) & 3); a += 10, n++) {
			v.push_back({ poly_data[a + 4], poly_data[a + 5], poly_data[a + 6] });
			v.push_back({ poly_data[a + 7], poly_data[a + 8], poly_data[a + 9] });
		}
	}
	return it->second;
}

// A Customize look's strand: the part its chain is, once every strand of the player has been placed against the torso
// (the list in its order: a model near one before it is that one's chain; one that isn't starts a chain, a belt's when it
// starts below the chest, else hair's: Akira's and Kage's belt ends, their bands' and hoods' tails and the braids up
// above). Kept while the models are the same; till then the hair's
int model1::custom_strand_part(int pl, uint32_t poly)
{
	custom_notes &cn = m_custom_notes[pl];
	if (const auto it = cn.strand_part.find(poly); it != cn.strand_part.end()) return it->second;
	const auto &list = m_custom_strands[pl];
	for (uint32_t p : list) if (!cn.strand_at.count(p)) return 0;
	const float chest = 0.5f * m_neck[pl].hi[0];
	for (size_t k = 0; k < list.size(); k++) {
		const auto &a = cn.strand_at.at(list[k]);
		float best = 0.15f * 0.15f;
		int part = a[0] < chest ? 2 : 0;
		for (size_t j = 0; j < k; j++) {
			const auto &b = cn.strand_at.at(list[j]);
			const float d = (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
			if (d < best) best = d, part = cn.strand_part.at(list[j]);
		}
		cn.strand_part[list[k]] = part;
	}
	const auto it = cn.strand_part.find(poly);
	return it != cn.strand_part.end() ? it->second : 0;
}

// A random fighter's neck: a head made for another's skeleton and torso can sit with its neck's
// foot above this torso's top, a gap at the throat (Sarah's head over Jacky's shoulders). Each
// picture the torso's matrix is kept (neck_torso) and the head's lowest point near the neck
// measured in the torso's own frame (neck_head); the gap, if any, brings the head and its strands
// down along the torso's axis toward the head in the next (neck_settle). A head that sits into its
// torso is left as it is.
void model1::neck_torso(int pl, const float *poly_data, uint32_t poly_adr)
{
	neck_fit &n = m_neck[pl];
	const float *T = m_view->translation;
	const glm::mat3 a(T[0], T[1], T[2], T[3], T[4], T[5], T[6], T[7], T[8]);
	if (std::fabs(glm::determinant(a)) < 1e-12f) return;
	const glm::mat3 inv = glm::inverse(a);
	for (int k = 0; k < 9; k++) { n.a[k] = a[k / 3][k % 3]; n.inv[k] = inv[k / 3][k % 3]; }
	n.t[0] = T[9], n.t[1] = T[10], n.t[2] = T[11];
	const auto &pts = model_points(poly_data, poly_adr);
	for (int k = 0; k < 3; k++) { n.lo[k] = 1e30f; n.hi[k] = -1e30f; }
	for (const auto &q : pts)
		for (int k = 0; k < 3; k++) { n.lo[k] = std::min(n.lo[k], q[k]); n.hi[k] = std::max(n.hi[k], q[k]); }
	n.torso = !pts.empty();
	n.torso_poly = poly_adr;
}

bool model1::neck_head(int pl, bool strand, const float *poly_data, uint32_t poly_adr, float tc, float ts, float *off)
{
	neck_fit &n = m_neck[pl];
	if (!n.torso) return false;
	const float *T = m_view->translation;
	const glm::mat3 a(T[0], T[1], T[2], T[3], T[4], T[5], T[6], T[7], T[8]);
	const glm::mat3 ta(n.a[0], n.a[1], n.a[2], n.a[3], n.a[4], n.a[5], n.a[6], n.a[7], n.a[8]);
	const glm::mat3 tinv(n.inv[0], n.inv[1], n.inv[2], n.inv[3], n.inv[4], n.inv[5], n.inv[6], n.inv[7], n.inv[8]);
	const glm::vec3 tt(n.t[0], n.t[1], n.t[2]), ht(T[9], T[10], T[11]);
	if (!strand && n.pitch_seen == 0) {   // TESTONLY (VF_HEADLOG): the head's tilt against its torso
		glm::mat3 r = tinv * a;   // (the head's turn in the torso's frame, scales out)
		for (int c = 0; c < 3; c++) r[c] = glm::normalize(r[c]);
		for (int k = 0; k < 9; k++) n.rel[k] = r[k / 3][k % 3];
		glm::mat3 v = a;
		for (int c = 0; c < 3; c++) v[c] = glm::normalize(v[c]);
		for (int k = 0; k < 9; k++) n.view[k] = v[k / 3][k % 3];
		n.pitch_seen = 1;
	}
	if (!strand) {
		// (the axis toward the head: the torso's own axis the head's place lies most along)
		const glm::vec3 h = tinv * (ht - tt);
		int k = 0;
		for (int j = 1; j < 3; j++) if (std::fabs(h[j]) > std::fabs(h[k])) k = j;
		const float sg = h[k] < 0 ? -1.0f : 1.0f;
		const int u = (k + 1) % 3, w = (k + 2) % 3;
		// (near the neck: within a third of the torso's half width of the head's line)
		const float r = 0.33f * 0.5f * std::max(n.hi[u] - n.lo[u], n.hi[w] - n.lo[w]);
		float low = 1e30f;
		for (const auto &q : model_points(poly_data, poly_adr)) {
			glm::vec3 v(q[0], q[1], q[2]);
			if (ts != 0) { const float x = tc * v.x + ts * v.z; v.z = tc * v.z - ts * v.x; v.x = x; }
			const glm::vec3 p = tinv * (a * v + ht - tt);
			if ((p[u] - h[u]) * (p[u] - h[u]) + (p[w] - h[w]) * (p[w] - h[w]) > r * r) continue;
			low = std::min(low, sg * p[k]);
		}
		if (low < 1e29f) {
			if (!n.head_seen || n.axis != k || n.sign != sg) n.head_low = low;
			else n.head_low = std::min(n.head_low, low);
			n.head_seen = true;
			n.axis = k;
			n.sign = sg;
		}
	}
	if (n.drop <= 0 || std::fabs(glm::determinant(a)) < 1e-12f) return false;
	// (down the torso's axis, in this model's own frame)
	const glm::vec3 d = glm::inverse(a) * (ta * (glm::vec3(n.axis == 0, n.axis == 1, n.axis == 2) * (-n.sign * n.drop)));
	off[0] = d.x, off[1] = d.y, off[2] = d.z;
	return true;
}

void model1::neck_settle()
{
	static const bool off = getenv("VF_NO_NECK_FIT") != nullptr;   // TESTONLY
	static const bool log = getenv("VF_NECKLOG") != nullptr;      // TESTONLY
	m_torso_seen = 0;
	for (int pl = 0; pl < 2; pl++) {
		neck_fit &n = m_neck[pl];
		float gap = 0;
		if (n.torso && n.head_seen && m_torso_poly[pl]) {
			// (the torso's top near the neck: its points within the same reach of its axis)
			const int k = n.axis, u = (k + 1) % 3, w = (k + 2) % 3;
			const float r = 0.33f * 0.5f * std::max(n.hi[u] - n.lo[u], n.hi[w] - n.lo[w]);
			const float cu = 0.5f * (n.lo[u] + n.hi[u]), cw = 0.5f * (n.lo[w] + n.hi[w]);
			float top = -1e30f;
			if (auto it = m_model_points.find(n.torso_poly); it != m_model_points.end())
				for (const auto &q : it->second)
					if ((q[u] - cu) * (q[u] - cu) + (q[w] - cw) * (q[w] - cw) <= r * r) top = std::max(top, n.sign * q[k]);
			// (tucked a little in: the top measured is the back's, the front's sits lower)
			const float tuck = 0.05f * (n.hi[k] - n.lo[k]);
			// (a neck's gap is a few hundredths of the torso: more, and that head isn't on this torso,
			// another picture's or the select's: left alone)
			if (top > -1e29f && k == 0 && n.sign > 0) top *= m_torso_fit[pl][0];   // (a torso drawn taller or shorter: its top there)
			if (top > -1e29f) gap = std::max(0.0f, n.head_low - (top - tuck));
			if (gap > 0.25f * (n.hi[k] - n.lo[k])) gap = 0;
			if (log && gap > 0) fprintf(stderr, "NECK pl%d gap %.3f (head %.3f top %.3f axis %d%c, torso height %.3f)\n", pl, gap, n.head_low, top, k, n.sign > 0 ? '+' : '-', n.hi[k] - n.lo[k]);
		}
		// (eased: the gap changes with the pose; a jump bobbed the head. Once a shown picture: a
		// redraw of it (a screenshot, the GPU's check) doesn't step it again. Settled to 0: no
		// denormal tail kept on every head's points)
		if (!m_redrawing) n.drop = off ? 0 : n.drop + (gap - n.drop) * 0.35f;
		if (n.drop < 1e-6f) n.drop = 0;
		static const bool hlog = getenv("VF_HEADLOG") != nullptr;   // TESTONLY
		if (hlog && n.pitch_seen) {
			const uint16_t move = uint16_t(m_ram_a[0x6c8 + 0x1800 * pl] | m_ram_a[0x6c9 + 0x1800 * pl] << 8);
			fprintf(stderr, "HEAD f%llu pl%d move %04x lean %.1f r", (unsigned long long)m_frame, pl, move, m_lean_turn[pl]);
			for (int k = 0; k < 9; k++) fprintf(stderr, " %.4f", n.rel[k]);
			fprintf(stderr, " v");
			for (int k = 0; k < 9; k++) fprintf(stderr, " %.4f", n.view[k]);
			fprintf(stderr, "\n");
		}
		n.pitch_seen = 0;
		n.head_seen = false;
		if (!m_torso_poly[pl]) n.torso = false;
	}
}

// TESTONLY (VF_DUMP_FIGHTER=frame[:file], the trailer's): at that frame, each body part player 1's
// record draws, once: its tag (the record's offset, h for the head's models, k for the hands'), its
// matrix as drawn, its own points and its quads (point indices, BGR555 colour), one JSON line each
void model1::dump_part(uint32_t tex_adr, uint32_t poly_adr, uint32_t size)
{
	static const char *spec = getenv("VF_DUMP_FIGHTER");
	if (!spec || m_ram_a.size() < 0x1f00 || m_frame != strtoull(spec, nullptr, 10)) return;
	static FILE *out = [] { const char *c = strchr(spec, ':'); return c ? fopen(c + 1, "w") : stderr; }();
	static std::set<uint32_t> done;
	auto rd = [&](const uint8_t *p) { return uint32_t(p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24); };
	const auto &rom = m_regions.maincpu;
	const uint32_t rec = rd(&m_ram_a[0x700 - 0x50]);
	if ((rec >> 16) != 0xfd || rec + RECORD_SIZE > rom.size()) return;
	auto poly_of = [&](uint32_t m) -> uint32_t { return (m >> 16) == 0x2d && m + 12 <= rom.size() ? rd(&rom[m + 8]) & 0x7fffff : 0; };
	std::string tag;
	for (uint32_t o = 0x12; o < 0x4e && tag.empty(); o += 4)
		if (poly_of(rd(&rom[rec + o])) == (poly_adr & 0x7fffff)) tag = std::to_string(o);
	if (const uint32_t head = rd(&rom[rec + 0x72]); tag.empty() && (head >> 16) == 0xfd)
		for (uint32_t k = 0; k < 121 && tag.empty(); k++) { const uint32_t m = poly_of(rd(&rom[head + 0x40 + 4 * k])); if (!m) break; if (m == (poly_adr & 0x7fffff)) tag = "h" + std::to_string(k); }
	if (tag.empty() && poly_of(rd(&rom[rec + 0x16])) == (poly_adr & 0x7fffff)) tag = "h16";
	for (uint32_t t : { 0x5eu, 0x62u })
		for (uint32_t k = 0, tb = rd(&rom[rec + t]); k < 32 && tag.empty() && (tb >> 16) == 0xfd && tb + 4 * k + 4 <= rom.size(); k++)
			if (poly_of(rd(&rom[tb + 4 * k])) == (poly_adr & 0x7fffff)) tag = "k" + std::to_string(t) + "_" + std::to_string(k);
	if (tag.empty() || !done.insert(poly_adr).second) return;
	const float *pd = (poly_adr & 0x800000) ? (const float *)m_poly_ram.get() : (const float *)m_poly_rom;
	uint32_t a = poly_adr & 0x7fffff;
	std::vector<std::array<float, 3>> pts{ { pd[a], pd[a + 1], pd[a + 2] }, { pd[a + 3], pd[a + 4], pd[a + 5] } };
	int o0 = 0, o1 = 1;
	std::string quads;
	a += 6;
	for (uint32_t i = 0; i < std::min<uint32_t>(size ? size : 0xffffffffu, 4096); i++, a += 10) {
		const uint32_t flags = *reinterpret_cast<const uint32_t *>(pd + a);
		const int type = flags & 3;
		if (!type) break;
		if (flags & 0x1000) tex_adr++;
		const int n0 = int(pts.size());
		pts.push_back({ pd[a + 4], pd[a + 5], pd[a + 6] });
		if (type == 2) pts.push_back(pts.back()); else pts.push_back({ pd[a + 7], pd[a + 8], pd[a + 9] });
		const int link = (flags >> 8) & 3;
		if (link) {
			const int col = tex_adr >= 0x40000 && tex_adr < 0x100000 ? m_paletteram16[0x1000 | (m_tgp_ram[tex_adr - 0x40000] & 0x3ff)] : 0x7fff;
			char b[64];
			snprintf(b, sizeof b, "%s[%d,%d,%d,%d,%d]", quads.empty() ? "" : ",", o1, o0, n0, n0 + 1, col);
			quads += b;
		}
		switch (link) { case 0: case 2: o0 = n0; o1 = n0 + 1; break; case 1: o1 = n0; break; case 3: o0 = n0 + 1; break; }
	}
	const float *T = m_view->translation;
	fprintf(out, "{\"rec\":\"%06x\",\"tag\":\"%s\",\"poly\":%u,\"m\":[", rec, tag.c_str(), poly_adr);
	for (int k = 0; k < 12; k++) fprintf(out, "%s%g", k ? "," : "", T[k]);
	fprintf(out, "],\"p\":[");
	for (size_t k = 0; k < pts.size(); k++) fprintf(out, "%s[%g,%g,%g]", k ? "," : "", pts[k][0], pts[k][1], pts[k][2]);
	fprintf(out, "],\"q\":[%s]}\n", quads.c_str());
	fflush(out);
}

// The 2P outfit (m_outfit_up): a model of a fighter's record drawn as the other outfit's. A record's models by place: its
// parts (+0e to +4a, +16, +22 and +2e among them), what's knocked off it (+76 to +7e: Pai's hat, Kage's hood; its strands,
// Kage's belt and headband ends, are in a list by slot: STRANDS below), its two tables of 32 hands (+5e, +62) and its
// head list's (+72: from +40, to a 0); the other outfit's record has the same places. At the select the record is the one
// of the fighter under the cursor (the head), then the one in the player's block. The same fighter on both sides, in one
// outfit by a player's Up: the other side's the other one. Not Dural (one record), nor a random fighter or a look worn.
// 1P Pai's hat and 2P Kage's hood are made ten times smaller than the other outfit's, and the game draws those two ten
// times bigger as they fly (ffda6c, ffda99). Returned: what the model's matrix is to be scaled by, so a hat drawn for
// one of them isn't ten times too big, nor one of them drawn for a hat a speck (issue #53)
float model1::outfit_swap(uint32_t &tex_adr, uint32_t &poly_adr, uint32_t &size)
{
	const auto &rom = m_regions.maincpu;
	if (m_ram_a.size() < 0x7600 || m_ram_b.size() <= 0x1138) return 1;
	auto rd = [&](uint32_t a) { return a + 4 <= rom.size() ? uint32_t(rom[a] | rom[a + 1] << 8 | rom[a + 2] << 16 | uint32_t(rom[a + 3]) << 24) : 0u; };
	auto desc = [&](uint32_t m) { return (m >> 16) == 0x2d && m + 12 <= rom.size(); };
	static constexpr uint32_t SLOTS = 0xfd2e8f, SIDE[2] = { 0xfd2f1b, 0xfd2f24 };   // (the records; each outfit's, by fighter)
	// (the size the game draws a model at: ten times for the two made small; a tenth for 1P Kage's 2d04f8, made ten times
	// bigger than 2P's (ffc7e6: by his strands' data))
	auto drawn_at = [](uint32_t m) { return m == 0x2d09d8 || m == 0x2d0fcc ? 10.0f : m == 0x2d04f8 ? 0.1f : 1.0f; };
	static constexpr uint32_t STRANDS[5][2] = { { 0x2d0528, 0x2d1098 }, { 0x2d0534, 0x2d10a4 }, { 0x2d0540, 0x2d10b0 }, { 0x2d054c, 0x2d10bc }, { 0x2d04f8, 0x2d1080 } };   // (Kage's, 1P's and 2P's: the lists at fdac50 and fdaee2; everyone else's are one list for both)
	const bool select = m_ram_b[0x1138] == 7;
	std::array<uint32_t, 5> key{ select, m_outfit_up[0], m_outfit_up[1], 0, 0 };
	for (uint32_t pl = 0; pl < 2; pl++) {
		const uint32_t o = select ? 0x7480 + 0x80 * pl : 0x6b0 + 0x1800 * pl;
		key[3 + pl] = select ? uint32_t(m_ram_a[o + 0x1c] | (m_ram_a[o + 3] & 0x0a) << 8) : uint32_t(m_ram_a[o] | m_ram_a[o + 1] << 8 | m_ram_a[o + 2] << 16 | uint32_t(m_ram_a[o + 3]) << 24);
	}
	if (key != m_outfit_key) {
		m_outfit_key = key;
		m_outfit_map.clear();
		uint32_t pair[2][2] = {};
		int ch[2] = { -1, -1 }, native[2] = { 0, 0 }, want[2];
		for (int pl = 0; pl < 2; pl++) {
			for (int c = 0; c < 9 && ch[pl] < 0; c++) {
				if (SIDE[1] + 9 > rom.size()) break;
				const uint32_t a = rd(SLOTS + 4 * rom[SIDE[0] + c]), b = rd(SLOTS + 4 * rom[SIDE[1] + c]);
				if (a == b) continue;
				if (select ? (key[3 + pl] & 0x800) && int(key[3 + pl] & 0xff) == c : key[3 + pl] == a || key[3 + pl] == b) {
					ch[pl] = c; pair[pl][0] = a; pair[pl][1] = b;
					native[pl] = select ? (key[3 + pl] & 0x200 ? 1 : 0) : key[3 + pl] == b;
				}
			}
			if (ch[pl] >= 0 && (m_custom_fighter[pl] || (m_player_mode[pl] && m_random_fighter) ||
			                    (m_random_fighter && (pair[pl][0] == 0xfd4f99 || pair[pl][1] == 0xfd4f99)))) ch[pl] = -1;
			want[pl] = native[pl] ^ int(m_outfit_up[pl]);
		}
		if (ch[0] >= 0 && ch[0] == ch[1] && want[0] == want[1] && m_outfit_up[0] != m_outfit_up[1]) want[m_outfit_up[0] ? 1 : 0] ^= 1;
		for (int pl = 0; pl < 2; pl++) {
			if (ch[pl] < 0 || want[pl] == native[pl]) continue;
			const uint32_t from = pair[pl][native[pl]], to = pair[pl][want[pl]];
			auto put = [&](uint32_t a, uint32_t b) {
				if (desc(a) && desc(b) && a != b) { const uint32_t q = rd(a + 8) & 0x7fffff; if (q != (rd(b + 8) & 0x7fffff)) m_outfit_map[q] = { b, drawn_at(b) / drawn_at(a) }; }
			};
			for (uint32_t k = 0x0e; k <= 0x4a; k += 4) put(rd(from + k), rd(to + k));
			for (uint32_t k : { 0x76u, 0x7au, 0x7eu }) put(rd(from + k), rd(to + k));
			if (ch[pl] == 5) for (const auto &st : STRANDS) put(st[native[pl]], st[want[pl]]);
			for (uint32_t t : { 0x5eu, 0x62u }) {
				const uint32_t ta = rd(from + t), tb = rd(to + t);
				for (uint32_t k = 0; k < 32 && (ta >> 16) == 0xfd && (tb >> 16) == 0xfd; k++) put(rd(ta + 4 * k), rd(tb + 4 * k));
			}
			const uint32_t ha = rd(from + 0x72), hb = rd(to + 0x72);
			for (uint32_t k = 0; k < 121 && (ha >> 16) == 0xfd && (hb >> 16) == 0xfd; k++) {
				const uint32_t a = rd(ha + 0x40 + 4 * k), b = rd(hb + 0x40 + 4 * k);
				if (!desc(a) || !desc(b)) break;
				put(a, b);
			}
		}
	}
	const auto it = m_outfit_map.find(poly_adr & 0x7fffff);
	if (it == m_outfit_map.end()) return 1;
	const uint32_t to = it->second.model;
	tex_adr = rd(to + 4);
	poly_adr = (poly_adr & ~0x7fffffu) | (rd(to + 8) & 0x7fffff);
	size = rd(to);
	return it->second.scale;
}

void model1::push_object(uint32_t tex_adr, uint32_t poly_adr, uint32_t size, float &old_z)
{
	struct sized { float *T; float kept[9]; ~sized() { if (T) memcpy(T, kept, sizeof kept); } } sized_{ nullptr, {} };
	if (m_outfit_up[0] || m_outfit_up[1])
		if (const float s = outfit_swap(tex_adr, poly_adr, size); s != 1) {   // (drawn at that size: its matrix's axes, put back after)
			sized_.T = m_view->translation;
			memcpy(sized_.kept, m_view->translation, sizeof sized_.kept);
			for (int k = 0; k < 9; k++) m_view->translation[k] *= s;
		}
	static const bool fighters_only = getenv("VF_FIGHTERS_ONLY") != nullptr;   // TESTONLY (the trailer's cut-outs: no stage)
	if (fighters_only && stage_model(poly_adr)) return;
	static const bool stage_only = getenv("VF_STAGE_ONLY") != nullptr;   // TESTONLY (the stage alone: a still's background)
	if (stage_only && !stage_model(poly_adr)) return;
	// (Customize's preview: a player's models and their shadow not drawn: what's nearer their middle than the other's)
	if (m_hide_pl >= 0 && m_pl_seen[0] && m_pl_seen[1] && m_fc_obj && !stage_model(poly_adr)) {
		const float *T = m_view->translation;
		auto d2 = [&](const float *p) { float s = 0; for (int k = 0; k < 3; k++) s += (T[9 + k] - p[k]) * (T[9 + k] - p[k]); return s; };
		if (d2(m_pl_view[m_hide_pl & 1]) < d2(m_pl_view[(m_hide_pl & 1) ^ 1])) return;
		if (m_hide_pl > 1 && (m_build_models[0].count(poly_adr) || m_build_models[1].count(poly_adr))) return;
	}
	if (m_chamber_now && m_fc_vp_full && stage_model(poly_adr)) return;   // (Practice's Unlimited ring: its floor instead, chamber_floor)
	dump_part(tex_adr, poly_adr, size);
	// Protect against bad data when attacking a super destroyer
	if(tex_adr == 0xffffffff || size >= 0x1000000)
		return;
	// VF's name entry: the wheel's letters N-Z, the symbols and BACK take their colours from the
	// block at 94000, END from 94040, which the game fills with FFFF at boot and never sets: MAME
	// (and we, before) drew them black. Cabinet captures (the user's, 2026-10-13: "Congratulations!"
	// 26 and 24) show them blue and END red, front and back alike; the palette's pens 0x372 (blue)
	// and 0x373 (red) are those colours and nothing else uses them. Only these two blocks, only
	// with FFFF in them, and only the wheel's letter models (380a36-381c2d), which no other scene
	// draws.
	const int ne_pen = (poly_adr >= 0x380a36 && poly_adr <= 0x381c2d) ? tex_adr == 0x94000 ? 0x372 : tex_adr == 0x94040 ? 0x373 : 0 : 0;

#if 0
	int dump;
#endif

	float *poly_data;
	if (poly_adr & 0x800000)
		poly_data = (float *)m_poly_ram.get();
	else
		poly_data = (float *)m_poly_rom;

	poly_adr &= 0x7fffff;
	// (the data's end: the polygon RAM's 0x400000 words or the ROM's; an object past it, or none left of the view's points
	// and polygons, is a snapshot's list's, at the top)
	const uint32_t poly_words = poly_data == reinterpret_cast<const float *>(m_poly_rom) ? uint32_t(m_regions.polygons.size() / 4) : 0x400000u;
	if (poly_adr + 6 > poly_words || db_full()) return;
	// (Random fighter's round-1 build: model1::random_fighter_build)
	build_at bat;
	const bool built = (m_build[0].start >= 0 || m_build[1].start >= 0) && build_info(poly_adr, bat);
	// (a random fighter's clothes: their turn round the colour wheel, below)
	float outfit = -1;
	int outfit_theme = 0;
	outfit_tones *tones = nullptr;   // (black and white's, black and gold's split)
	int chrome_lm = -1;              // (>= 0: Dural's chrome, her light mode)
	bool gold = false;               // (Cheats' Dural's colour: her chrome in gold)
	uint32_t skin_rec = 0;           // (the random fighter whose model this is: its one skin, below)
	const skin_sum *skin_ref = nullptr;
	bool skin_prev = false;          // (the skin of a record just gone (build_prev): not measured further)
	skin_sum scratch_skin;
	static const char *outfit_test = getenv("VF_OUTFIT");   // TESTONLY (VF_OUTFIT=x: every fighter's turn x; VF_OUTFIT=off: none)
	static const char *theme_test = getenv("VF_OUTFIT_THEME");   // TESTONLY (VF_OUTFIT_THEME=n: every fighter's theme n)
	// (none at a select: its portraits are heads, the last match's records' models in them (a challenger's
	// select) not those fighters')
	// (the old scene's last pictures, up to 3 frames after a record changes: the old fighters' models as
	// they were, those a new random fighter shares too (made of the cast's parts), so no part takes the
	// new fighter's colours for the old scene's last frames before the cut)
	build_prev *old_scene = nullptr;
	if (m_random_fighter && !m_select_seen)
		for (build_prev &p : m_build_prev)
			if (p.rec && int64_t(m_frame) < p.until - BUILD_PREV_FRAMES + BUILD_SCENE_LAG && p.models.count(poly_adr)) { old_scene = &p; break; }
	if (m_random_fighter && !m_random_outfit.empty() && !m_select_seen && !old_scene) {
		const int pl = model_owner(poly_adr);
		const uint32_t rec = pl >= 0 ? m_build[pl].rec : 0;
		static const bool skin_off = getenv("VF_SKIN_MATCH") && !strcmp(getenv("VF_SKIN_MATCH"), "off");   // TESTONLY
		if (rec && m_random_names.count(rec) && !m_custom_base.count(rec) && !skin_off) { skin_rec = rec; const auto it = m_skin_ref.find(rec); if (it != m_skin_ref.end()) skin_ref = &it->second; }
		// (Random opponents' last fight, a random fighter in Dural's record: all of it in her chrome, with her shine)
		if (rec == 0xfd369b && m_random_cpu && m_random_names.count(rec)) chrome_lm = dural_lightmode();
		if (chrome_lm >= 0) gold = m_dural_colour == DURAL_GOLD || (m_dural_colour == DURAL_GOLD_P2 && pl == 1 && (m_dural_sides & 1));   // (on player 2: only against a Dural)
		if (chrome_lm < 0 && rec && m_random_names.count(rec) && !(outfit_test && !strcmp(outfit_test, "off")))
			if (const auto it = m_random_outfit.find(rec); it != m_random_outfit.end()) {
				outfit = outfit_test && *outfit_test ? float(atof(outfit_test)) : it->second;
				const auto th = m_random_theme.find(rec);
				outfit_theme = theme_test ? atoi(theme_test) : th != m_random_theme.end() ? th->second : 0;
				tones = &m_outfit_tones[rec];
			}
	}
	// (not a player's record's now: one just gone, as it was (build_prev), for the old scene's pictures)
	if (m_random_fighter && outfit < 0 && !skin_rec && !m_select_seen)
		for (build_prev &p : m_build_prev)
			if (old_scene ? &p == old_scene : p.until >= int64_t(m_frame) && p.models.count(poly_adr)) {
				static const bool skin_off = getenv("VF_SKIN_MATCH") && !strcmp(getenv("VF_SKIN_MATCH"), "off");   // TESTONLY
				if (!(outfit_test && !strcmp(outfit_test, "off")) && p.outfit >= 0) {
					outfit = outfit_test && *outfit_test ? float(atof(outfit_test)) : p.outfit;
					outfit_theme = theme_test ? atoi(theme_test) : p.theme;
					tones = &p.tones;
				}
				if (!skin_off && p.has_skin) { skin_rec = p.rec; skin_ref = &p.skin; skin_prev = true; }
				break;
			}
	// Game > Customize's colours (model1::Look::colour): a player's look's, by the part of them a model is (its hair on
	// the head, the top, the bottoms, the feet; skin anywhere: model1::random_fighter_heads' m_custom_parts). Drawn only:
	// nothing of the board's
	const std::array<uint32_t, LOOK_COLOURS> *custom = nullptr;
	int custom_part = -1;
	custom_notes *notes = nullptr;
	float collar_m[3] = { 0, 0, 0 };   // (a head model's: a point's height against its own place, along its torso's up)
	bool collar = false;
	if (m_random_fighter && !m_custom_colour.empty() && !m_select_seen && !old_scene) {
		const int pl = model_owner(poly_adr);
		const uint32_t rec = pl >= 0 ? m_build[pl].rec : 0;
		if (const auto it = m_custom_colour.find(rec); it != m_custom_colour.end())
			if (const auto pt = m_custom_parts[pl].find(poly_adr); pt != m_custom_parts[pl].end()) { custom = &it->second; custom_part = pt->second; }
		if (custom) {
			// (where this model is against its player's torso (that picture's, or the last): the torso's x is its up, 0
			// its waist, its neck at the top of its extent)
			notes = &m_custom_notes[pl];
			const neck_fit &n = m_neck[pl];
			const float *T = m_view->translation;
			if (custom_part == 4) {
				if (n.torso) {
					const float d[3] = { T[9] - n.t[0], T[10] - n.t[1], T[11] - n.t[2] };
					std::array<float, 3> l;
					for (int k = 0; k < 3; k++) l[size_t(k)] = n.inv[k] * d[0] + n.inv[3 + k] * d[1] + n.inv[6 + k] * d[2];
					notes->strand_at[poly_adr] = l;
				}
				custom_part = custom_strand_part(pl, poly_adr);
			} else if (custom_part == 0 && n.torso)
				for (int c = 0; c < 3; c++) collar_m[c] = n.inv[0] * T[3 * c] + n.inv[3] * T[3 * c + 1] + n.inv[6] * T[3 * c + 2], collar = true;
		}
	}
	// Cheats' random fighter: a head on another's body, turned about its own side axis (y) to sit
	// as on its own (model1::random_fighter_heads)
	float turn_c = 1, turn_s = 0, head_hue = -1, head_metal = -1, head_bright = 1;
	const head_style *st = nullptr;
	if (!m_head_turn.empty())
		if (auto t = m_head_turn.find(poly_adr); t != m_head_turn.end()) {
			st = &t->second;
			if (auto t2 = m_head_turn2.find(poly_adr); t2 != m_head_turn2.end()) {
				// (a model both players wear: whose it is by the nearer torso, both seen; else by order,
				// player 1's drawn first. By order alone, some of a computer's face models took the
				// random fighter's neck fit and left a hole in its jaw)
				const int n = m_head_seen[poly_adr]++;
				bool second = n == 1;
				// (the select's portraits: whose by its side of the screen, player 1's the left (the game draws each more
				// than once a picture: by order, player 2's Jacky took a random fighter's hair and eyes))
				if (m_select_seen) second = (m_view->lx1 + m_view->lx2) * 0.5f >= SCREEN_W * 0.5f;
				else if (m_neck[0].torso && m_neck[1].torso) {
					const float *T = m_view->translation;
					auto d2 = [&](const neck_fit &f) { float s = 0; for (int k = 0; k < 3; k++) s += (T[9 + k] - f.t[k]) * (T[9 + k] - f.t[k]); return s; };
					second = d2(m_neck[1]) < d2(m_neck[0]);
				}
				if (second) st = &t2->second;
			}
			// (the select: a portrait's style on its own side only. A model one portrait's list has and the other's
			// doesn't, the other's drawn in a costume its list isn't (player 2's portrait is the second costume's):
			// as VF has it there, not in the random fighter's colours)
			if (m_select_seen && st->side >= 0 && st->side != ((m_view->lx1 + m_view->lx2) * 0.5f >= SCREEN_W * 0.5f ? 1 : 0)) st = nullptr;
			if (st) turn_c = st->c, turn_s = st->s, head_hue = st->hue, head_metal = st->metal, head_bright = st->bright;
		}
	// Cheats' Dural's colour: Dural's own models, by whose fighter she is. Both sides': player 1's all drawn first,
	// so player 2's from the first model drawn again (a model each never told it: a punching hand is another model,
	// so the other's hand, drawn once, was taken for player 1's and was chrome on the gold one); likewise her head on
	// a random fighter (Random fighter's Dural head, a head style) against her, which stays as Random fighter has it.
	// Gold on player 2 only when both are Dural (a mirror match: one told from the other), never a lone Dural there
	// (the computer's at the end of a one-player game)
	if (m_dural_sides && chrome_lm < 0 && dural_model(poly_adr)) {
		const bool shared = m_dural_sides == 3 || (st && st->pl >= 0);
		if (shared && !m_dural_seen.emplace(poly_adr, 1).second) m_dural_second = true;
		const int pl = shared ? (m_dural_second ? 1 : 0) : m_dural_sides >> 1;
		gold = (m_dural_sides >> pl & 1) && (m_dural_colour == DURAL_GOLD || (pl == 1 && m_dural_sides == 3));
	}
	auto turn = [&](float &x, float &z) { const float tx = turn_c * x + turn_s * z; z = turn_c * z - turn_s * x; x = tx; };
	// a random fighter's torso noted, its head brought down onto it (neck_torso, neck_head)
	float neck_off[3] = { 0, 0, 0 };
	bool neck_move = false;
	const float *tfit = nullptr;   // (this model a torso fitted to its skeleton's shoulders: m_torso_fit)
	if (m_torso_poly[0] || m_torso_poly[1]) {
		int tp = -1;
		if (poly_adr == m_torso_poly[0] && poly_adr == m_torso_poly[1]) tp = m_torso_seen++ == 0 ? 0 : 1;   // (the same torso on both: player 1's drawn first)
		else if (poly_adr == m_torso_poly[0]) tp = 0;
		else if (poly_adr == m_torso_poly[1]) tp = 1;
		if (tp >= 0) neck_torso(tp, poly_data, poly_adr);
		if (tp >= 0 && (m_torso_fit[tp][0] != 1 || m_torso_fit[tp][1] != 1)) tfit = m_torso_fit[tp];
	}
	if (static const bool shl = getenv("VF_SHOULDERLOG") != nullptr; shl)   // TESTONLY: each upper arm's place in its torso's own frame
		for (int pl = 0; pl < 2; pl++)
			for (int k = 0; k < 2; k++)
				if (poly_adr == m_arm_poly[pl][k] && m_neck[pl].torso) {
					const neck_fit &n = m_neck[pl];
					const float *T = m_view->translation;
					const float d[3] = { T[9] - n.t[0], T[10] - n.t[1], T[11] - n.t[2] };
					float l[3];
					for (int j = 0; j < 3; j++) l[j] = n.inv[j] * d[0] + n.inv[3 + j] * d[1] + n.inv[6 + j] * d[2];
					fprintf(stderr, "SHOULDER f%llu pl%d arm%d %.4f %.4f %.4f\n", (unsigned long long)m_frame, pl, k, l[0], l[1], l[2]);
				}
	if (st && st->pl >= 0) neck_move = neck_head(st->pl, st->strand, poly_data, poly_adr, turn_c, turn_s, neck_off);
	if (built && bat.e < bat.appear) return;   // (none on yet: after its torso's place and its neck's fit are noted (the shared models' judge; the head lands where it sits))
	// (the fit: nothing at the waist (x 0, where the hips meet it), all of it from the shoulders' height up; the depth
	// half as much as the width)
	auto lower = [&](point_t *q) {
		if (tfit && q->x > 0) {
			float w = std::min(q->x / tfit[2], 1.0f);
			w = w * w * (3 - 2 * w);
			q->z *= 1 + (tfit[1] - 1) * w;
			q->y *= 1 + 0.5f * (tfit[1] - 1) * w;
			q->x *= tfit[0];
		}
		if (neck_move) { q->x += neck_off[0]; q->y += neck_off[1]; q->z += neck_off[2]; }
	};
#if 0
	dump = poly_adr == 0x944ea;
	dump = 0;
#endif

#if 0
	if (poly_adr < 0x10000 || poly_adr >= 0x80000)
		return;

	if (poly_adr < 0x40000 || poly_adr >= 0x50000)
		return;

	if (poly_adr == 0x4c7db || poly_adr == 0x4cdaa || poly_adr == 0x4d3e7)
		return;

	if (poly_adr != 0x483e5)
		return;
#endif

	if (true) {
		M1_LOG(LOG_TGP, "XVIDEO:   draw object (%x, %x, %x)\n", tex_adr, poly_adr, size);
	}

	if (!size)
		size = 0xffffffff;

	point_t *old_p0 = m_pointpt++;
	point_t *old_p1 = m_pointpt++;

	old_p0->x = poly_data[poly_adr + 0];
	old_p0->y = poly_data[poly_adr + 1];
	old_p0->z = poly_data[poly_adr + 2];
	old_p1->x = poly_data[poly_adr + 3];
	old_p1->y = poly_data[poly_adr + 4];
	old_p1->z = poly_data[poly_adr + 5];
	if (turn_s) { turn(old_p0->x, old_p0->z); turn(old_p1->x, old_p1->z); }
	lower(old_p0);
	lower(old_p1);
	m_view->transform_point(old_p0);
	m_view->transform_point(old_p1);
	if (m_fc_obj) { free_cam_point(old_p0); free_cam_point(old_p1); }   // (the free camera's view: the picture only)

	if (old_p0->z > 0)
	{
		m_view->project_point(old_p0);
	}
	else
	{
		old_p0->s.x = old_p0->s.y = 0; old_p0->fx = old_p0->fy = 0;
	}

	if (old_p1->z > 0)
	{
		m_view->project_point(old_p1);
	}
	else
	{
		old_p1->s.x = old_p1->s.y = 0; old_p1->fx = old_p1->fy = 0;
	}

	poly_adr += 6;

	int build = 0;   // (this polygon's in the build: 0 as ever, 2 white, 3 grey)
	for (int i = 0; i < size; i++)
	{
		if (poly_adr >= poly_words) break;
#if 0
		M1_LOG(LOG_TGP, "VIDEO:     %08x (%f, %f, %f) (%f, %f, %f) (%f, %f, %f)\n",
			*(uint32_t *)(poly_data + poly_adr) & ~(0x01800303),
			poly_data[poly_adr + 1], poly_data[poly_adr + 2], poly_data[poly_adr + 3],
			poly_data[poly_adr + 4], poly_data[poly_adr + 5], poly_data[poly_adr + 6],
			poly_data[poly_adr + 7], poly_data[poly_adr + 8], poly_data[poly_adr + 9]);
#endif
		uint32_t flags = *reinterpret_cast<uint32_t*>(poly_data + poly_adr);

		int type = flags & 3;
		if (!type)
			break;
		if (poly_adr + 10 > poly_words || db_full()) break;

		if (flags & 0x00001000)
			tex_adr++;
		// Flags bit 22 selects the second light parameter bank. netmerc uploads
		// two banks (0x00-0x0c organic/terrain, 0x80-0x9e metal) and mixes
		// polygons from both within a single display list; the other games
		// never set the bit. In the Model 2 GEO attribute word this same bit
		// is the top bit of the texture parameter index.
		int lightmode = ((flags >> 17) & 15) | ((flags & 0x00400000) ? 0x80 : 0);
		if (chrome_lm >= 0) lightmode = chrome_lm;

		point_t *p0 = m_pointpt++;
		point_t *p1 = m_pointpt++;

		glm::vec3 vn(poly_data[poly_adr + 1], poly_data[poly_adr + 2], poly_data[poly_adr + 3]);
		p0->x = poly_data[poly_adr + 4];
		p0->y = poly_data[poly_adr + 5];
		p0->z = poly_data[poly_adr + 6];
		p1->x = poly_data[poly_adr + 7];
		p1->y = poly_data[poly_adr + 8];
		p1->z = poly_data[poly_adr + 9];
		if (turn_s) { turn(vn.x, vn.z); turn(p0->x, p0->z); turn(p1->x, p1->z); }
		lower(p0);
		lower(p1);
		const glm::vec3 vn_model = vn;
		const float model_x = collar ? collar_m[0] * (p0->x + p1->x) + collar_m[1] * (p0->y + p1->y) + collar_m[2] * (p0->z + p1->z) : 0;   // (x 2)

		if (type == 2)
		{
			p1->x = p0->x;
			p1->y = p0->y;
			p1->z = p0->z;
		}

		int link = (flags >> 8) & 3;

		m_view->transform_vector(vn);

		m_view->transform_point(p0);
		m_view->transform_point(p1);
		if (m_fc_obj) { free_cam_point(p0); free_cam_point(p1); }   // (its normal stays the game's view's: lit as the game lights it)
		if (m_fc_obj && m_fc_relight) {   // (Customize's preview: lit as the game lights its own camera's view, set_free_cam_relight)
			const float *F = m_fc_view;
			vn = glm::vec3(F[0] * vn.x + F[1] * vn.y + F[2] * vn.z, F[3] * vn.x + F[4] * vn.y + F[5] * vn.z, F[6] * vn.x + F[7] * vn.y + F[8] * vn.z);
		}
		if (p0->z > 0)
		{
			m_view->project_point(p0);
		}
		else
		{
			p0->s.x = p0->s.y = 0; p0->fx = p0->fy = 0;
		}

		if (p1->z > 0)
		{
			m_view->project_point(p1);
		}
		else
		{
			p1->s.x = p1->s.y = 0; p1->fx = p1->fy = 0;
		}

#if 0
		if (dump) {
			M1_LOG(LOG_TGP, "VIDEO:     %08x (%f, %f, %f) (%f, %f, %f)\n",
				*(uint32_t *)(poly_data + poly_adr),
				p0->x, p0->y, p0->z,
				p1->x, p1->y, p1->z);

			M1_LOG(LOG_TGP, "VIDEO:     %08x (%d, %d) (%d, %d) (%d, %d) (%d, %d)\n",
				*(uint32_t *)(poly_data + poly_adr),
				old_p0->s.x, old_p0->s.y,
				old_p1->s.x, old_p1->s.y,
				p0->s.x, p0->s.y,
				p1->s.x, p1->s.y);
		}
#endif

		quad_t cquad;

		if (!link)
			goto next;

		if (!(flags & 0x00004000) && view_determinant(old_p1, old_p0, p0) > 0)
			goto next;

		vn = glm::normalize(vn);

		cquad.p[0] = old_p1;
		cquad.p[1] = old_p0;
		cquad.p[2] = p0;
		cquad.p[3] = p1;

		switch ((flags >> 10) & 3)
		{
			case 0:
				cquad.z = old_z;
				break;
			case 1:
				cquad.z = old_z = min4f(old_p1->z, old_p0->z, p0->z, p1->z);
				break;
			case 2:
				cquad.z = old_z = max4f(old_p1->z, old_p0->z, p0->z, p1->z);
				break;
			case 3:
			default:
				cquad.z = 0.0;
				break;
		}

		// the build: this polygon on yet (in the strip's order), landing (white), grey, or coloured
		// (one not on yet still carries its depth on above, as the game's own, for the next)
		build = 0;
		if (built) {
			if (i >= build_front(bat.e, bat.appear, BUILD_SPAN, bat.polys))
				goto next;
			if (i >= build_front(bat.e - BUILD_FLASH, bat.appear, BUILD_SPAN, bat.polys)) build = 2;
			else if (i >= build_front(bat.e, bat.colour, BUILD_COLOUR_SPAN, bat.polys)) build = 3;
			else if (i >= build_front(bat.e - BUILD_FLASH, bat.colour, BUILD_COLOUR_SPAN, bat.polys)) build = 2;
		}

		{
#if 0
			float dif = mult_vector(&vn, &view->light);
			float ln = view->lightparams[lightmode].a + view->lightparams[lightmode].d*MAX(0.0, dif);
			cquad.col = scale_color(m_pens[0x1000 | (m_tgp_ram[tex_adr - 0x40000] & 0x3ff)], MIN(1.0, ln));
			cquad.col = scale_color(m_pens[0x1000 | (m_tgp_ram[tex_adr - 0x40000] & 0x3ff)], MIN(1.0, ln));
#endif

			// the shade: from the normal turned by the object's matrix and the light
			auto lum_of = [&](glm::vec3 n, glm::vec3 light) {
				float dif = glm::dot(n, light);
				float spec = compute_specular(n, light, dif, lightmode);
				float ln = m_view->lightparams[lightmode].a + m_view->lightparams[lightmode].d * std::max(0.0f, dif) + spec;
				return int(255.0f * std::min(1.0f, ln));
			};
			int lumval = lum_of(vn, m_view->light);
			// Smooth motion, an object blended between two frames: its shade too. Lit as at each frame
			// (that frame's matrix and light) and the two colours mixed, so a turning model's shades
			// glide instead of stepping from one frame's to the next's partway, exact at each frame.
			int lum_from = -1, lum_to = -1;
			if (m_shade_from && m_alpha < 1) {
				auto turned = [&](const float *t) {
					const glm::vec3 r1(t[0], t[3], t[6]), r2(t[1], t[4], t[7]), r3(t[2], t[5], t[8]);
					return glm::normalize(glm::vec3(glm::dot(vn_model, r1), glm::dot(vn_model, r2), glm::dot(vn_model, r3)));
				};
				const glm::vec3 light_from = m_shade_light[3] > 0 ? glm::vec3(m_shade_light[0], m_shade_light[1], m_shade_light[2]) : m_view->light;
				lum_from = lum_of(turned(m_shade_from), light_from);
				lum_to = lum_of(turned(m_shade_to), m_view->light);
			}
			// bits [11:10] of the tile word select a colour mode: bit 10 marks a
			// flat UI element (radar blips, HUD text) drawn unlit, and mode 01
			// additionally blinks by rotating the BGR channels on alternate frames.
			uint16_t tex_data = tgp_word(tex_adr);
			if (ne_pen && tex_data == 0xffff) tex_data = uint16_t(0xfc00 | ne_pen);   // (see above; still unlit)
			int color = m_paletteram16[0x1000 | (tex_data & 0x3ff)];
			int r = (color >> 0x0) & 0x1f;
			int g = (color >> 0x5) & 0x1f;
			int b = (color >> 0xA) & 0x1f;
			if (((tex_data >> 10) & 3) == 1 && (m_screen->frame_number() & 1))
			{
				// rotate b -> g -> r -> b
				int tmp = b;
				b = r;
				r = g;
				g = tmp;
			}
			// (Cheats' random fighter: its head's hair, hat and bands in its own hue, skin, eyes and mouth kept;
			// dark hair lightened enough to show it)
			bool recoloured = false;   // (by its hair's hue or its clothes' theme: not skin, whatever it's become)
			// (a Customize look's colours: each pen of a part in the colour chosen for it, its own brightness kept against
			// the others' (dark trim still dark, a light stripe light), skin as skin wherever it is, the eyes and the mouth
			// as they are)
			if (custom && build == 0) {
				const float fr = r / 31.f, fg = g / 31.f, fb = b / 31.f;
				const float mx = std::max({ fr, fg, fb }), mn = std::min({ fr, fg, fb }), dl = mx - mn;
				float hh = 0, ss = mx > 0 ? dl / mx : 0, vv = mx;
				if (dl > 0) { hh = mx == fr ? (fg - fb) / dl : mx == fg ? 2 + (fb - fr) / dl : 4 + (fr - fg) / dl; hh /= 6; if (hh < 0) hh += 1; }
				const bool skin = hh > 0.015f && hh < 0.13f && ss > 0.15f && ss < 0.75f && vv > 0.45f;
				// (eyes, teeth, lips: a full red's, or a pink's (Pai's), not the hair's)
				const bool face = custom_part == 0 && ((ss < 0.2f && vv > 0.55f) || (ss > 0.9f && hh < 0.04f) || (ss > 0.5f && hh > 0.9f));
				// (the colours of the top and of the head counted (the head's most its hair's); a head model's below its chin in
				// a colour of the top's own (or one near it), not the hair's, is a collar: the top's (Pai's, Sarah's))
				const int pen = r << 10 | g << 5 | b;
				if (custom_part == 1 && notes->top_total < 20000) notes->top_pens[pen]++, notes->top_total++;
				if (custom_part == 0 && !skin && !face && notes->head_total < 4000) {
					notes->head_total++;
					if (++notes->head_pens[pen] > (notes->hair_pen < 0 ? 0 : notes->head_pens[notes->hair_pen])) notes->hair_pen = pen;
				}
				int part = custom_part;
				if (part == 0 && collar && model_x < 2 * 0.07f && notes->top_total >= 500 && notes->head_total >= 500 && pen != notes->hair_pen)
					for (const auto &[c, count] : notes->top_pens)
						if (count * 20 >= notes->top_total && std::abs((c >> 10) - r) <= 3 && std::abs((c >> 5 & 31) - g) <= 3 && std::abs((c & 31) - b) <= 3) { part = 1; break; }
				const int row = skin ? 0 : face ? -1 : part + 1;
				if (const uint32_t want = row >= 0 && row < LOOK_COLOURS ? (*custom)[size_t(row)] : 0) {
					recoloured = true;
					const float tr = ((want >> 16) & 255) / 255.f, tg = ((want >> 8) & 255) / 255.f, tb = (want & 255) / 255.f;
					const float tx = std::max({ tr, tg, tb }), tn = std::min({ tr, tg, tb }), td = tx - tn;
					float th = 0;
					const float ts = tx > 0 ? td / tx : 0;
					if (td > 0) { th = tx == tr ? (tg - tb) / td : tx == tg ? 2 + (tb - tr) / td : 4 + (tr - tg) / td; th /= 6; if (th < 0) th += 1; }
					// (its brightness: the colour's, scaled by the pen's own, a black pen a third as bright, a white one as the
					// colour; skin keeps more of its own, its shades all near one another)
					const float v2 = std::clamp(row == 0 ? tx * (0.25f + 0.85f * vv) : tx * (0.35f + 0.7f * vv), 0.03f, 1.0f);
					const float cc = v2 * ts, x = cc * (1 - std::fabs(std::fmod(th * 6, 2.f) - 1)), m = v2 - cc;
					float rr = 0, gg = 0, bb = 0; const int sx = int(th * 6) % 6;
					if (sx == 0) rr = cc, gg = x; else if (sx == 1) rr = x, gg = cc; else if (sx == 2) gg = cc, bb = x; else if (sx == 3) gg = x, bb = cc; else if (sx == 4) rr = x, bb = cc; else rr = cc, bb = x;
					r = std::clamp(int(std::lround((rr + m) * 31)), 0, 31); g = std::clamp(int(std::lround((gg + m) * 31)), 0, 31); b = std::clamp(int(std::lround((bb + m) * 31)), 0, 31);
				}
			}
			if (head_hue >= 0) {
				const float fr = r / 31.f, fg = g / 31.f, fb = b / 31.f;
				const float mx = std::max({ fr, fg, fb }), mn = std::min({ fr, fg, fb }), dl = mx - mn;
				float hh = 0, ss = mx > 0 ? dl / mx : 0, vv = mx;
				if (dl > 0) { hh = mx == fr ? (fg - fb) / dl : mx == fg ? 2 + (fb - fr) / dl : 4 + (fr - fg) / dl; hh /= 6; if (hh < 0) hh += 1; }
				const bool skin = hh > 0.015f && hh < 0.13f && ss > 0.15f && ss < 0.75f && vv > 0.45f;
				const bool eyes = ss < 0.2f && vv > 0.55f;                       // (eyes and teeth, white or light grey: Jeffry's are grey)
				// (mouths: a full red, Sarah's lips too. A browner red (Wolf's hair, Kage's band) is hair or a band, and
				// Pai's pink lips take the hue as well: counted as a mouth, Wolf's hair kept its orange in every hue)
				const bool mouth = ss > 0.9f && hh < 0.04f;
				if (head_metal >= 0) {   // (Dural's head: all of it in the metal's tint, its shading kept)
					hh = head_hue;
					ss = head_metal;
					vv *= head_bright;
				}
				if (head_metal >= 0 || (!skin && !eyes && !mouth)) {
					recoloured = true;
					if (head_metal < 0) {
						hh = head_hue;
						ss = std::max(ss, 0.6f);
						vv = std::max(vv, 0.3f);
					}
					const float c = vv * ss, x = c * (1 - std::fabs(std::fmod(hh * 6, 2.f) - 1)), m = vv - c;
					float rr = 0, gg = 0, bb = 0; const int sx = int(hh * 6) % 6;
					if (sx == 0) rr = c, gg = x; else if (sx == 1) rr = x, gg = c; else if (sx == 2) gg = c, bb = x; else if (sx == 3) gg = x, bb = c; else if (sx == 4) rr = x, bb = c; else rr = c, bb = x;
					r = std::clamp(int(std::lround((rr + m) * 31)), 0, 31); g = std::clamp(int(std::lround((gg + m) * 31)), 0, 31); b = std::clamp(int(std::lround((bb + m) * 31)), 0, 31);
				}
			}

			// (a random fighter's clothes in its theme (model1::random_fighter_colour): turned round the colour
			// wheel, one turn a fighter (its colours together, two-tone still two-tone); or into cool or warm
			// colours, two opposite colours, neon, pastel; or black and white, black and gold, split at the
			// middle of its own clothes' tones (its darkest and lightest seen), so two-tone whatever they were.
			// Its skin, greys, black and white as they are; a dark yellow or brown a turn makes (olive, khaki:
			// muddy) lifted to a clean gold or orange)
			if (outfit >= 0 && head_hue < 0) {
				const float fr = r / 31.f, fg = g / 31.f, fb = b / 31.f;
				const float mx = std::max({ fr, fg, fb }), mn = std::min({ fr, fg, fb }), dl = mx - mn;
				float hh = 0, ss = mx > 0 ? dl / mx : 0, vv = mx;
				if (dl > 0) { hh = mx == fr ? (fg - fb) / dl : mx == fg ? 2 + (fb - fr) / dl : 4 + (fr - fg) / dl; hh /= 6; if (hh < 0) hh += 1; }
				const bool skin = hh > 0.015f && hh < 0.13f && ss > 0.15f && ss < 0.75f && vv > 0.45f;
				if (!skin && ss > 0.28f && vv > 0.12f) {
					recoloured = true;
					const float h0 = hh;
					// (light or dark: by the median of its clothes' polygons, ordered by brightness and then hue (two
					// colours as bright as each other, Jacky's blue top and pink trousers, still split), so about
					// half of them each way; not the middle of the extremes, which a bright stripe pulled up)
					bool light = true;
					if (outfit_theme == THEME_BW || outfit_theme == THEME_BLACK_GOLD) {
						const int key = std::clamp(int(std::lround(vv * 31)), 0, 31) * 16 + std::clamp(int(h0 * 16), 0, 15);
						auto split = [&](uint64_t &total, uint64_t &below, int &med) {
							total = below = 0;
							for (uint32_t c : tones->n) total += c;
							for (med = 0; med < 32 * 16 - 1 && (below + tones->n[med]) * 2 < total; med++) below += tones->n[med];
						};
						// (the split once a frame from what's been seen (512 counts summed twice a polygon was
						// most of a two-tone fighter's cost); its first frame's polygons, nothing seen, as they come)
						if (tones->at != m_frame) { split(tones->total, tones->below, tones->med); tones->at = m_frame; }
						if (!m_fc_obj) tones->n[key]++;   // (what the game's camera shows: not the free camera's)
						uint64_t total = tones->total, below = tones->below; int med = tones->med;
						if (!total) split(total, below, med);
						light = key > med || (key == med && below * 2 >= total / 2);
					}
					switch (outfit_theme) {
					case THEME_BW: ss = 0; vv = light ? 0.95f : 0.12f; break;
					case THEME_BLACK_GOLD: if (!light) { ss = 0; vv = 0.12f; } else { hh = 0.125f; ss = 0.75f; vv = 0.92f; } break;
					case 3: hh = 0.47f + 0.3f * h0; ss = std::max(ss, 0.6f); break;                          // cool: teal, blue, violet
					case 4: hh = std::fmod(0.97f + 0.17f * h0, 1.0f); ss = std::max(ss, 0.65f); vv = std::max(vv, 0.45f); break;   // warm: red, orange, gold
					case 5: hh = std::fmod(outfit + (h0 < 0.5f ? 0 : 0.5f), 1.0f); ss = std::max(ss, 0.65f); break;   // two opposite colours
					case 6: hh = std::fmod(h0 + outfit, 1.0f); ss = 1; vv = std::max(vv, 0.9f); break;         // neon
					case 7: hh = std::fmod(h0 + outfit, 1.0f); ss = 0.32f; vv = std::max(vv, 0.85f); break;    // pastel
					default:
						hh = std::fmod(hh + outfit, 1.0f);
						if (hh > 0.07f && hh < 0.28f && vv < 0.7f) { vv = std::min(1.0f, vv * 0.4f + 0.6f); ss = std::max(ss, 0.7f); }
					}
					const float c = vv * ss, x = c * (1 - std::fabs(std::fmod(hh * 6, 2.f) - 1)), m = vv - c;
					float rr = 0, gg = 0, bb = 0; const int sx = int(hh * 6) % 6;
					if (sx == 0) rr = c, gg = x; else if (sx == 1) rr = x, gg = c; else if (sx == 2) gg = c, bb = x; else if (sx == 3) gg = x, bb = c; else if (sx == 4) rr = x, bb = c; else rr = c, bb = x;
					r = std::clamp(int(std::lround((rr + m) * 31)), 0, 31); g = std::clamp(int(std::lround((gg + m) * 31)), 0, 31); b = std::clamp(int(std::lround((bb + m) * 31)), 0, 31);
				}
			}

			// (one skin a fighter, its face's: a head from one character on another's body had a dark face
			// on light arms, or the other way. The face's skin measured as it's drawn (lips not), and the
			// body's skin given its hue and saturation, each part's own shading kept (its brightness moved
			// by the difference between its skin's average and the face's). Dural's head, metal: the body's
			// own skin; hair and clothes it recoloured never skin, though their new colour may look it: a warm
			// theme's, black and gold's gold, orange hair, made skin and measured as the face)
			if (skin_rec && head_metal < 0 && !recoloured) {
				const float fr = r / 31.f, fg = g / 31.f, fb = b / 31.f;
				const float mx = std::max({ fr, fg, fb }), mn = std::min({ fr, fg, fb }), dl = mx - mn;
				float hh = 0, ss = mx > 0 ? dl / mx : 0, vv = mx;
				if (dl > 0) { hh = mx == fr ? (fg - fb) / dl : mx == fg ? 2 + (fb - fr) / dl : 4 + (fr - fg) / dl; hh /= 6; if (hh < 0) hh += 1; }
				const bool lips = head_hue >= 0 && ss > 0.6f && hh < 0.04f;
				if (hh > 0.015f && hh < 0.13f && ss > 0.15f && ss < 0.8f && vv > 0.28f && !lips) {
					if (head_hue >= 0) {
						skin_sum &ref = skin_prev ? scratch_skin : m_skin_ref[skin_rec];
						if (ref.n < 100000 && !m_fc_obj) { ref.h += hh; ref.s += ss; ref.v += vv; ref.n++; }
					} else if (skin_ref && skin_ref->n) {
						skin_sum &part = m_skin_part[poly_adr];
						if (part.n < 100000 && !m_fc_obj) { part.h += hh; part.s += ss; part.v += vv; part.n++; }
						const skin_sum &ref = *skin_ref;
						hh = float(ref.h / ref.n); ss = float(ref.s / ref.n);
						vv = std::clamp(vv + float(ref.v / ref.n - part.v / part.n), 0.05f, 1.0f);
						const float c = vv * ss, x = c * (1 - std::fabs(std::fmod(hh * 6, 2.f) - 1)), m = vv - c;
						float rr = 0, gg = 0, bb = 0; const int sx = int(hh * 6) % 6;
						if (sx == 0) rr = c, gg = x; else if (sx == 1) rr = x, gg = c; else if (sx == 2) gg = c, bb = x; else if (sx == 3) gg = x, bb = c; else if (sx == 4) rr = x, bb = c; else rr = c, bb = x;
						r = std::clamp(int(std::lround((rr + m) * 31)), 0, 31); g = std::clamp(int(std::lround((gg + m) * 31)), 0, 31); b = std::clamp(int(std::lround((bb + m) * 31)), 0, 31);
					}
				}
			}

			if (chrome_lm >= 0) {   // (Dural's chrome: grey, a little blue, its shading kept and lifted)
				const float v = std::max({ r, g, b }) / 31.f, vv = 0.8f + 0.2f * v;
				r = std::clamp(int(std::lround(vv * 0.93f * 31)), 0, 31);
				g = std::clamp(int(std::lround(vv * 0.96f * 31)), 0, 31);
				b = std::clamp(int(std::lround(vv * 31)), 0, 31);
			}
			const bool in_gold = gold && !(flags & 0x00002000) && build == 0;   // (not her shadow, nor Random fighter's build's flash and grey)
			if (in_gold) {   // (Dural in gold: her grey lifted as the chrome's, shaded as ever, then made gold below)
				const float v = std::max({ r, g, b }) / 31.f, vv = 0.8f + 0.2f * v;
				r = g = b = std::clamp(int(std::lround(vv * 31)), 0, 31);
			}
			if (build == 2) r = g = b = 31;   // (the build: a flash as a part goes on)
			else if (build == 3) { const int v = (r * 30 + g * 59 + b * 11) / 100; r = g = b = std::clamp(v / 2 + 9, 0, 31); }   // (grey till all are on)

			auto colour_of = [&](int lum) {
				lum >>= 2; //there must be a luma translation table somewhere
				if (lum > 0x3f)
					lum = 0x3f;
				else if (lum < 0)
					lum = 0;

				// flat UI element: draw unlit at full intensity instead of shading it
				if (tex_data & 0x400)
					lum = 0x3f;

				const int rr = (m_color_xlat[(r << 8) | lum | 0x0] >> 3) & 0x1f;
				const int gg = (m_color_xlat[(g << 8) | lum | 0x2000] >> 3) & 0x1f;
				const int bb = (m_color_xlat[(b << 8) | lum | 0x4000] >> 3) & 0x1f;
				return uint32_t(pal5bit(rr) << 16) | (pal5bit(gg) << 8) | (pal5bit(bb) << 0);
			};
			if (lum_from >= 0) {
				const uint32_t c0 = colour_of(lum_from), c1 = colour_of(lum_to);
				uint32_t c = 0;
				for (int sh = 0; sh <= 16; sh += 8) {
					const float v0 = float((c0 >> sh) & 0xff), v1 = float((c1 >> sh) & 0xff);
					c |= uint32_t(std::lround(v0 + (v1 - v0) * m_alpha)) << sh;
				}
				cquad.col = c;
			} else
				cquad.col = colour_of(lumval);
			if (in_gold) {
				// the Saturn's gold: its shade (the grey drawn), its contrast raised so the facets glint, along a
				// gold ramp: warm amber darks, a rich saturated gold in the middle, pale gold to near white at
				// the top (her light mode's specular)
				static constexpr float RAMP[][4] = { { 0.00f, 0.20f, 0.09f, 0.01f }, { 0.30f, 0.55f, 0.30f, 0.04f }, { 0.58f, 0.91f, 0.72f, 0.19f },
					{ 0.80f, 1.00f, 0.88f, 0.42f }, { 0.93f, 1.00f, 0.96f, 0.74f }, { 1.00f, 1.00f, 0.99f, 0.93f } };
				const float l0 = float(cquad.col & 0xff) / 255.f;
				const float l = std::clamp((l0 - 0.5f) * 1.6f + 0.55f, 0.0f, 1.0f);
				int k = 0;
				while (k < 4 && l > RAMP[k + 1][0]) k++;
				const float t = (l - RAMP[k][0]) / (RAMP[k + 1][0] - RAMP[k][0]);
				auto ch = [&](int c) { return uint32_t(std::lround(std::clamp(RAMP[k][c] + (RAMP[k + 1][c] - RAMP[k][c]) * t, 0.0f, 1.0f) * 255)); };
				cquad.col = (cquad.col & 0xff000000) | ch(1) << 16 | ch(2) << 8 | ch(3);
			}
		}

		if (flags & 0x00002000)
			cquad.col |= MOIRE;
		if (fighters_only && (cquad.col & MOIRE)) goto next;   // (and no shadows; the strip's points still move on)

		fclip_push_quad(m_fc_obj ? 0 : 1, cquad);   // (the near plane: the free camera's only)

	next:
		poly_adr += 10;
		switch (link) {
			case 0:
			case 2:
				old_p0 = p0;
				old_p1 = p1;
				break;
			case 1:
				old_p1 = p0;
				break;
			case 3:
				old_p0 = p1;
				break;
		}
	}
}


int model1::push_direct(int list_offset) {
	uint32_t tex_adr = readi(list_offset + 2);
	//  v1      = readi(list_offset+2+2);
	//  v2      = readi(list_offset+2+10);
	if (db_full()) return skip_direct(list_offset);   // (no room left: a snapshot's list, at the top)

	point_t *old_p0 = m_pointpt++;
	point_t *old_p1 = m_pointpt++;

	old_p0->x = readf(list_offset + 2 + 4);
	old_p0->y = readf(list_offset + 2 + 6);
	old_p0->z = readf(list_offset + 2 + 8);
	old_p1->x = readf(list_offset + 2 + 12);
	old_p1->y = readf(list_offset + 2 + 14);
	old_p1->z = readf(list_offset + 2 + 16);

	M1_LOG(LOG_TGP, "VIDEOD start direct\n");
	M1_LOG(LOG_TGP, "VIDEOD (%f, %f, %f) (%f, %f, %f)\n",
		old_p0->x, old_p0->y, old_p0->z,
		old_p1->x, old_p1->y, old_p1->z);

	// Direct (2D-projected) polys are screen-space: project_point_direct only
	// offsets x/y by the viewport centre and ignores z, so project every vertex
	// unconditionally.  Guarding on z > 0 and snapping behind-"camera" vertices
	// to (0,0) spawns huge spurious triangles radiating from the screen origin
	// (the bogus red cross over the SWA cockpit once direct polys draw on top).
	m_view->project_point_direct(old_p0);
	m_view->project_point_direct(old_p1);

	list_offset += 18;

	for (;;) {
		if (list_offset >= LIST_WORDS) return list_offset;   // (past the list's end: a snapshot's, at the top)
		uint32_t flags = readi(list_offset + 2);

		int type = flags & 3;
		if (!type)
			break;
		if (db_full()) return skip_direct(list_offset - 18);   // (from here: skip_direct steps over 18 first)

		if (flags & 0x00001000)
			tex_adr++;

		// list+2+2 is luminosity
		// list+2+4 is 0?
		// list+2+12 is z?

		point_t *p0 = m_pointpt++;
		point_t *p1 = m_pointpt++;

		uint32_t lum = readi(list_offset + 2 + 2);
		//      v1    = readi(list_offset+2+4);

		float z = 0;
		if (type == 2)
		{
			p0->x = readf(list_offset + 2 + 6);
			p0->y = readf(list_offset + 2 + 8);
			p0->z = readf(list_offset + 2 + 10);
			z = p0->z;
			M1_LOG(LOG_TGP, "VIDEOD %08x %08x (%f, %f, %f)\n",
				flags, lum,
				p0->x, p0->y, p0->z);
			*p1 = *p0;
			list_offset += 12;
		}
		else
		{
			p0->x = readf(list_offset + 2 + 6);
			p0->y = readf(list_offset + 2 + 8);
			p0->z = readf(list_offset + 2 + 10);
			p1->x = readf(list_offset + 2 + 14);
			p1->y = readf(list_offset + 2 + 16);
			p1->z = readf(list_offset + 2 + 18);
			z = readf(list_offset + 2 + 12);
			M1_LOG(LOG_TGP, "VIDEOD %08x %08x (%f, %f, %f) (%f, %f, %f)\n",
				flags, lum,
				p0->x, p0->y, p0->z,
				p1->x, p1->y, p1->z);
			list_offset += 20;
		}

		int link = (flags >> 8) & 3;

		//m_view->transform_point(p0);
		//m_view->transform_point(p1);
		m_view->project_point_direct(p0);
		m_view->project_point_direct(p1);

		if (old_p0 && old_p1)
			M1_LOG(LOG_TGP, "VIDEOD:     %08x (%d, %d) (%d, %d) (%d, %d) (%d, %d)\n",
				flags,
				old_p0->s.x, old_p0->s.y,
				old_p1->s.x, old_p1->s.y,
				p0->s.x, p0->s.y,
				p1->s.x, p1->s.y);
		else
			M1_LOG(LOG_TGP, "VIDEOD:     %08x (%d, %d) (%d, %d)\n",
				flags,
				p0->s.x, p0->s.y,
				p1->s.x, p1->s.y);

		quad_t cquad;
		if (!link)
			goto next;

		cquad.p[0] = old_p1;
		cquad.p[1] = old_p0;
		cquad.p[2] = p0;
		cquad.p[3] = p1;
		cquad.z = z;
		{
			int lumval = ((float)(lum >> 24)) * 2.0f;
			int color = m_paletteram16[0x1000 | (tgp_word(tex_adr) & 0x3ff)];
			int r = (color >> 0x0) & 0x1f;
			int g = (color >> 0x5) & 0x1f;
			int b = (color >> 0xA) & 0x1f;
			lumval >>= 2; //there must be a luma translation table somewhere
			if (lumval > 0x3f) lumval = 0x3f;
			else if (lumval < 0) lumval = 0;
			r = (m_color_xlat[(r << 8) | lumval | 0x0] >> 3) & 0x1f;
			g = (m_color_xlat[(g << 8) | lumval | 0x2000] >> 3) & 0x1f;
			b = (m_color_xlat[(b << 8) | lumval | 0x4000] >> 3) & 0x1f;
			cquad.col = (pal5bit(r) << 16) | (pal5bit(g) << 8) | (pal5bit(b) << 0);
		}
		//cquad.col  = scale_color(m_pens[0x1000|(m_tgp_ram[tex_adr-0x40000] & 0x3ff)],((float) (lum>>24)) / 128.0);
		if (flags & 0x00002000)
		{
			cquad.col |= MOIRE;
			// A moiré (stipple-translucent) direct poly whose flat colour resolves
			// to the transparent texture pen (index 0x1000 -> black) is a "fade
			// toward backdrop" overlay, not a black fill.  Painting the pen
			// literally gives a black/scene checkerboard (the Star Wars Arcade
			// gunner 2nd-viewport overlay); the arcade alternates backdrop/scene.
			// Paint the backdrop pen (palette[0]) so the stipple reads
			// backdrop/scene.
			if ((tgp_word(tex_adr) & 0x3ff) == 0)
				cquad.col = MOIRE | (m_palette->pen(0) & 0xffffff);

			// wingwar's display list carries a constant degenerate moiré record
			// (all four vertices on one point) that the flat-quad filler would
			// paint as a stray dot at the viewport centre; not seen on hardware.
			if (cquad.p[0]->s.x == cquad.p[1]->s.x && cquad.p[1]->s.x == cquad.p[2]->s.x && cquad.p[2]->s.x == cquad.p[3]->s.x &&
				cquad.p[0]->s.y == cquad.p[1]->s.y && cquad.p[1]->s.y == cquad.p[2]->s.y && cquad.p[2]->s.y == cquad.p[3]->s.y)
				goto next;
		}

		// Direct polys are screen-space - project_point_direct only offsets x/y by
		// the viewport centre and ignores z.  fclip_push_quad's frustum clip tests
		// vertices against z-scaled planes (y > z*a_bottom, ...), which for a direct
		// poly with small/zero z collapses every plane onto the origin and culls the
		// whole poly (e.g. the SWA FIGHTER CONTROL console moiré rect, all z = 0).
		// Skip the frustum clip and queue the quad directly; fill_quad still scissors
		// it to the viewport rectangle.
		*m_quadpt++ = cquad;

	next:
		switch (link) {
		case 0:
		case 2:
			old_p0 = p0;
			old_p1 = p1;
			break;
		case 1:
			old_p1 = p0;
			break;
		case 3:
			old_p0 = p1;
			break;
		}
	}
	list_offset += 4;
	return list_offset;
}

int model1::skip_direct(int list_offset) const
{
	list_offset += 18;

	while (list_offset < LIST_WORDS) {   // (past the list's end: a snapshot's, at the top)
		uint32_t flags = readi(list_offset + 2);

		int type = flags & 3;
		if (!type)
			break;

		if (type == 2)
			list_offset += 12;
		else
			list_offset += 20;
	}
	list_offset += 4;
	return list_offset;
}

void model1::draw_objects(bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	if (m_quadpt != &m_quaddb[0])
	{
		M1_LOG(LOG_TGP, "VIDEO: sort&draw\n");
		sort_quads();
		draw_quads(bitmap, cliprect);
	}

	m_quadpt = &m_quaddb[0];
	m_pointpt = &m_pointdb[0];
}


int model1::draw_direct(bitmap_rgb32 &bitmap, const rectangle &cliprect, int list_offset)
{
	M1_LOG(LOG_TGP, "VIDEO:   draw direct %x\n", readi(list_offset + 2));

	draw_objects(bitmap, cliprect);

	list_offset = push_direct(list_offset);

	unsort_quads();
	draw_quads(bitmap, cliprect);

	m_quadpt = &m_quaddb[0];
	m_pointpt = &m_pointdb[0];

	return list_offset;
}


// The list selected: bit 0x40 of the control, which follows bit 8 unless bit 4 holds it (MAME's
// set_current_render_list). Only read here: the game reads the control back, so its bit is brought up
// to date in one place, at the frame's end (list_select_settle, run_frame) whether the frame is drawn
// or not; drawing (and the scan's uploads, which only an undrawn frame makes) updated it at different
// moments, so a frame drawn and the same frame run again unseen (netplay's rollback) came apart.
uint16_t model1::listctl_now() const
{
	if (m_listctl[0] & 4) return m_listctl[0];
	return uint16_t((m_listctl[0] & ~0x40) | (m_listctl[0] & 8 ? 0x40 : 0));
}

void model1::list_select_settle() { m_listctl[0] = listctl_now(); }

void model1::set_current_render_list()
{
	m_display_list_current = listctl_now() & 0x40 ? m_display_list1 : m_display_list0;
}

// The list to show (smooth motion keeps a copy of it to draw from). The name entry flips the
// selection every frame but only ever writes list 1, so every other frame showed list 0's
// long-gone picture: the ring and the fighter flashing. A selected list the game hasn't touched in
// a while, when the other was just written: the other is the picture. (In play the two are written
// in turn and neither is ever more than a few frames old.) Only the picture: the lists' uploads,
// which the game's own maths goes on, are still made from the selected one (tgp_scan).
const uint16_t *model1::picture_list()
{
	set_current_render_list();
	int cur = m_display_list_current == m_display_list1 ? 1 : 0;
	auto age = [&](int b) { return m_list_written[b] == ~0ull ? ~0ull : m_frame - m_list_written[b]; };
	static const bool as_selected = getenv("VF_LIST_AS_SELECTED") != nullptr;   // testing: the old way
	if (!as_selected && age(cur) > 8 && age(cur ^ 1) <= 2) cur ^= 1;
	return cur ? m_display_list1 : m_display_list0;
}

int model1::get_list_number()
{
	return listctl_now() & 0x40 ? 0 : 1;
}

void model1::end_frame()
{
	// (by the frames since the reset, not the board's whole run: two machines' boards had run different lengths
	// before an online match's cold start, and the toggle came out of step)
	if((m_listctl[0] & 4) && ((m_frame - m_boot_at) & 1))
		m_listctl[0] ^= 0x40;
}

u16 model1::model1_listctl_r(offs_t offset)
{
	if(!offset)
		return m_listctl[0] | 0x30;
	else
		return m_listctl[1];
}

void model1::model1_listctl_w(offs_t offset, u16 data, u16 mem_mask)
{
	COMBINE_DATA(m_listctl + offset);
	M1_LOG(LOG_TGP, "VIDEO: control=%08x\n", (m_listctl[1] << 16) | m_listctl[0]);
}

void model1::model1_paletteram_w(offs_t offset, u16 data, u16 mem_mask)
{
	COMBINE_DATA(&m_paletteram16[offset]);
	u16 const v = m_paletteram16[offset];
	int r = pal5bit((v >> 0) & 0x1f);
	int g = pal5bit((v >> 5) & 0x1f);
	int b = pal5bit((v >> 10) & 0x1f);
	// Bit 15 is an intensity/shade bit, not unused as the plain xBGR_555 decode
	// assumes.  Almost every entry has it set (full brightness); a handful clear
	// it to render dimmed (e.g. Star Wars Arcade's grey menu backdrop pen 0x7777).
	// Halve the channels when it is clear so those pens stop reading too bright.
	if (!BIT(v, 15))
	{
		r >>= 1;
		g >>= 1;
		b >>= 1;
	}
	m_palette->set_pen_color(offset, r, g, b);
}

void model1::view_t::init_translation_matrix()
{
	memset(translation, 0, sizeof(translation));
	translation[0] = 1.0;
	translation[4] = 1.0;
	translation[8] = 1.0;
}

void model1::view_t::set_viewport(float xcenter, float ycenter, float xl, float xr, float yb, float yt)
{
	static const bool log_viewport = getenv("VF_LOG_VIEWPORT") != nullptr;
	if (log_viewport) {
		static std::set<std::array<int, 6>> seen;
		std::array<int, 6> k{int(xcenter), int(ycenter), int(xl), int(xr), int(yb), int(yt)};
		if (seen.insert(k).second)
			fprintf(stderr, "viewport c=(%g,%g) x=%g..%g y=%g..%g\n", xcenter, ycenter, xl, xr, yb, yt);
	}
	xc = xcenter;
	yc = ycenter;
	lx1 = xl;
	lx2 = xr;
	ly1 = yb;
	ly2 = yt;
	// widescreen: a full-width view (the fight) opens out to the sides; smaller windows stay put
	if (ext > 0 && xl <= 1 && xr >= SCREEN_W - 2) {
		lx1 -= ext;
		lx2 += ext;
	}
	// the clip rectangle in render pixels: logical pixel n covers n*scale .. (n+1)*scale-1
	x1 = int((lx1 + ext) * scale);
	x2 = int((lx2 + ext + 1) * scale) - 1;
	y1 = int(ly1 * scale);
	y2 = int((ly2 + 1) * scale) - 1;

	recompute_frustum();
}

void model1::view_t::set_lightparam(int index, float diffuse, float ambient, float specular, int power)
{
	lightparams[index].d = diffuse;
	lightparams[index].a = ambient;
	lightparams[index].s = specular;
	lightparams[index].p = power;
}

void model1::view_t::set_zoom(float x, float y)
{
	zoomx = x;
	zoomy = y;

	recompute_frustum();
}

// MAME normalizes the light vector. Sarah's stage lights the fighters from below (y > 0, the only
// light from below in the game) and pulses it by its length, 0.5 to 1.7 and back every 256 frames,
// with the floor; normalized, that pulse is lost and the undersides stay at one shade. The cabinet
// shows them brighter: kept at its length there (as the Model 2 GEO uses its light vector).
glm::vec3 model1::view_t::light_vector(float x, float y, float z)
{
	const glm::vec3 v(x, y, z);
	return y > 0 ? v : glm::normalize(v);
}

void model1::view_t::set_light_direction(float x, float y, float z)
{
	light = light_vector(x, y, z);
}

void model1::view_t::set_translation_matrix(float* mat)
{
	for (int i = 0; i < 12; i++)
	{
		translation[i] = mat[i];
	}
}

void model1::view_t::set_view_translation(float x, float y)
{
	viewx = x;
	viewy = y;

	recompute_frustum();
}



// The fight's full-screen view (the free camera's): the game's viewport over the whole 4:3 screen
static bool fc_full_view(float xl, float xr, float yb, float yt)
{
	return xl <= 1 && xr >= model1::SCREEN_W - 2 && std::min(yb, yt) <= 1 && std::max(yb, yt) >= model1::SCREEN_H - 2;
}

// The free camera for the picture about to be drawn: the game's camera found from the list (the anchor: a stage
// model's matrix, in the fight's full-screen view, as it will be drawn, smooth motion's blend too), and F, the turn
// and move from the game's view space to the free camera's. The anchor's matrix is the game's camera C times the
// model's own place W (VF's world is scaled 1.75 across x and z, W's columns: the view space itself is the game's
// camera's, rigid), so its columns, normalised, are C's turn in a world fixed to the stage, and its last column C's
// move: the world point of a view point is R^T (p - t). The free camera, a turn Rf (heading, pitch) and an eye e:
// p' = Rf (R^T (p - t) - e). Not anchored (no fight's view, a title, the select): the game's camera, as ever.
void model1::free_cam_frame()
{
	m_fc_live = false;
	m_fc_sky_dx = m_fc_sky_dy = 0;
	if ((!m_fc_on && !m_sc_on) || !m_fight_cam) { m_sc.have = false; return; }
	uint16_t *const list_was = m_display_list_current;
	struct put_back { model1 &m; uint16_t *l; int slot; ~put_back() { m.m_display_list_current = l; m.m_replay_slot = slot; m.m_shade_from = m.m_shade_to = m.m_shade_light = nullptr; } } pb{ *this, list_was, m_replay_slot };
	if (m_replaying) { if (m_logic[m_replay_older ? 0 : 1].list.empty()) return; m_display_list_current = m_logic[m_replay_older ? 0 : 1].list.data(); }
	else if ((m_listctl[1] & 0x1f) == 0x1f) set_current_render_list();
	else return;
	float mat[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 }, found[12];
	bool full = false;
	int slot = 0, off = 0;
	uint32_t first = 0, kept = 0;
	float first_m[12];
	// (the fighters' models' places in the view, for a path's "fighters' middle": every model in the fight's view that
	// isn't the stage's, the fighters' and their shadows', drawn before the stage)
	std::vector<std::array<float, 3>> bodies, own[2];   // (own: each player's models alone, for a path and Customize's preview)
	m_pl_seen[0] = m_pl_seen[1] = false;
	float vp_c[2] = { SCREEN_W / 2.0f, SCREEN_H / 2.0f }, vp_t[2] = { m_view->viewx, m_view->viewy };   // (the axis's place: free_cam_axis)
	for (int n = 0; n < 0x8000 && unsigned(off) < LIST_WORDS; n++) {   // (to the list's end: a snapshot's, at the top)
		const int type = readi(off);
		if (type == 0) off += 2;
		else if (type == 1 || type == 0x41) {
			const uint32_t poly = readi(off + 4) & 0x7fffff;
			if (type == 1 && full && !stage_model(poly)) {
				m_fc_axis[0] = vp_c[0] + vp_t[0] - SCREEN_W / 2.0f, m_fc_axis[1] = vp_c[1] - vp_t[1] - SCREEN_H / 2.0f;
				float blended[12];
				m_replay_slot = slot;
				const float *use = m_replaying && smooth_matrix(poly, blended) ? blended : mat;
				bodies.push_back({ use[9], use[10], use[11] });
				for (int k = 0; k < 2; k++)
					if (m_build_models[k].count(poly) && !m_build_models[k ^ 1].count(poly)) own[k].push_back({ use[9], use[10], use[11] });
			}
			if (type == 1 && full && stage_model(poly) && (!first || poly == m_fc_anchor)) {
				float blended[12];
				m_replay_slot = slot;
				const float *use = m_replaying && smooth_matrix(poly, blended) ? blended : mat;
				if (!first) { first = poly; memcpy(first_m, use, sizeof first_m); }
				if (poly == m_fc_anchor) { kept = poly; memcpy(found, use, sizeof found); break; }
			}
			off += 8;
		}
		else if (type == 2) off = skip_direct(off);
		else if (type == 3) {
			full = fc_full_view(readi16(off + 8), readi16(off + 12), 383 - (readi16(off + 14) - 39), 383 - (readi16(off + 10) - 39));
			vp_c[0] = readi16(off + 4), vp_c[1] = float(383 - (readi16(off + 6) - 39));
			off += 16;
		}
		else if (type == 4) off += 6 + (readi(off + 4) + 1) * 2;
		else if (type == 5 || type == 6) off += 6 + readi(off + 4) * 2;
		else if (type == 7 || type == 8) off += 4;
		else if (type == 0xc) { vp_t[0] = readf(off + 2), vp_t[1] = readf(off + 4); off += 6; }
		else if (type == 9) off += 6;
		else if (type == 0xa) off += 8;
		else if (type == 0xb) { for (int i = 0; i < 12; i++) mat[i] = readf(off + 2 + 2 * i); slot++; off += 26; }
		else break;   // (0xf: the end)
	}
	// the anchor kept while it's drawn; gone for a few pictures (or none yet), the stage's first model instead
	if (!kept) {
		if (!first || (m_fc_anchor && ++m_fc_anchor_lost < 8)) { m_sc.have = false; return; }
		m_fc_anchor = first;
		memcpy(found, first_m, sizeof found);
		m_fc_reset = true;   // (another model's place: the free camera's pose in its world starts again)
		m_sc.have = false;   // (and the smooth camera's: its last view was in another world)
	}
	m_fc_anchor_lost = 0;
	for (int k = 0; k < 2; k++)   // (each player's middle in the game's view: push_object's m_hide_pl)
		if ((m_pl_seen[k] = own[k].size() >= 4)) {
			for (int j = 0; j < 3; j++) { double s = 0; for (const auto &b : own[k]) s += b[size_t(j)]; m_pl_view[k][j] = float(s / double(own[k].size())); }
		}
	double R[3][3], t[3];
	for (int j = 0; j < 3; j++) {
		const double len = std::sqrt(double(found[3 * j]) * found[3 * j] + double(found[3 * j + 1]) * found[3 * j + 1] + double(found[3 * j + 2]) * found[3 * j + 2]);
		if (len < 1e-6) return;
		for (int i = 0; i < 3; i++) R[i][j] = found[3 * j + i] / len;
		t[j] = found[9 + j];
	}
	// the game's eye in the world (-R^T t), its heading and pitch (its forward: R's last row)
	double eye[3];
	for (int j = 0; j < 3; j++) eye[j] = -(R[0][j] * t[0] + R[1][j] * t[1] + R[2][j] * t[2]);
	const double game_yaw = std::atan2(R[2][0], R[2][2]), game_pitch = std::asin(std::clamp(R[2][1], -1.0, 1.0));
	for (int k = 0; k < 3; k++) m_fc_game.pos[k] = eye[k];
	m_fc_game.yaw = game_yaw;
	m_fc_game.pitch = std::clamp(game_pitch, -89 * M_PI / 180, 89 * M_PI / 180);
	m_fc_mirror = R[0][0] * std::cos(game_yaw) - R[0][2] * std::sin(game_yaw) < 0;   // (the game's right: the world's other way)
	m_fc_have_game = true;
	{
		// the smooth camera (and, the free camera on, the game's camera's snaps alone, for its sky: smooth_cam_sky): the
		// fighters' depth in the game's view (the pivot its eases turn round)
		double depth = 0;
		if (bodies.size() >= 8) {
			for (const auto &b : bodies) depth += b[2];
			depth /= double(bodies.size());
		}
		const bool eased = smooth_cam_frame(eye, game_yaw, std::clamp(game_pitch, -89 * M_PI / 180, 89 * M_PI / 180), depth, !m_fc_on && m_sc_on);
		if (!m_fc_on && !eased) return;
	}
	const bool was_reset = m_fc_reset && m_fc_on;
	if (m_fc_reset && m_fc_on) { m_fc_reset = false; m_fc = m_fc_game; m_fc_zoom[0] = m_fc_game_zoom[0]; m_fc_zoom[1] = m_fc_game_zoom[1]; }
	if (m_fc_view_tan > 0 && m_fc_game_zoom[1] > 0) {   // (Customize's preview: a view this tall, the game's own pixels' shape)
		m_fc_zoom[1] = float(SCREEN_H / 2) / m_fc_view_tan;
		m_fc_zoom[0] = m_fc_zoom[1] * m_fc_game_zoom[0] / m_fc_game_zoom[1];
	}
	// (tests: a path flies it, free_cam_path.h: the fighters' middle in the world, the mean of their models' places)
	if (m_fc_pilot && m_fc_on) {
		free_cam_scene sc;
		sc.game = m_fc_game;
		if (bodies.size() >= 8) {
			double sum[3] = { 0, 0, 0 };
			for (const auto &b : bodies)
				for (int j = 0; j < 3; j++) sum[j] += R[0][j] * (b[0] - t[0]) + R[1][j] * (b[1] - t[1]) + R[2][j] * (b[2] - t[2]);
			for (int j = 0; j < 3; j++) sc.mid[j] = sum[j] / double(bodies.size());
			sc.have_mid = true;
		}
		for (int k = 0; k < 2; k++)
			if ((sc.have_pl[k] = m_pl_seen[k])) {
				for (int j = 0; j < 3; j++) sc.pl[k][j] = R[0][j] * (m_pl_view[k][0] - t[0]) + R[1][j] * (m_pl_view[k][1] - t[1]) + R[2][j] * (m_pl_view[k][2] - t[2]);
				sc.pl_lo[k] = 1e30, sc.pl_hi[k] = -1e30;
				for (int j = 0; j < 3; j++) sc.pl_min[k][j] = 1e30, sc.pl_max[k][j] = -1e30;
				for (const auto &b : own[k]) {
					for (int j = 0; j < 3; j++) {
						const double v = R[0][j] * (b[0] - t[0]) + R[1][j] * (b[1] - t[1]) + R[2][j] * (b[2] - t[2]);
						sc.pl_min[k][j] = std::min(sc.pl_min[k][j], v), sc.pl_max[k][j] = std::max(sc.pl_max[k][j], v);
					}
					sc.pl_lo[k] = sc.pl_min[k][1], sc.pl_hi[k] = sc.pl_max[k][1];
				}
			}
		sc.reset = was_reset;
		m_fc_pilot(m_fc, sc);
	}
	static const bool log = getenv("VF_LOG_FREECAM") != nullptr;   // (tests: the anchor and both cameras, each picture)
	if (log)
		fprintf(stderr, "freecam: frame %llu anchor %06x game eye %.3f %.3f %.3f yaw %.2f pitch %.2f, free eye %.3f %.3f %.3f yaw %.2f pitch %.2f, zoom %.0f, free %.0f\n",
				(unsigned long long)m_frame, m_fc_anchor, eye[0], eye[1], eye[2], game_yaw * 180 / M_PI, game_pitch * 180 / M_PI,
				m_fc.pos[0], m_fc.pos[1], m_fc.pos[2], m_fc.yaw * 180 / M_PI, m_fc.pitch * 180 / M_PI, m_fc_game_zoom[0], m_fc_zoom[0]);
	// Rf by rows: right, up, forward (y up)
	const double cy = std::cos(m_fc.yaw), sy = std::sin(m_fc.yaw), cp = std::cos(m_fc.pitch), sp = std::sin(m_fc.pitch);
	const double side = m_fc_mirror ? -1 : 1;
	const double Rf[3][3] = { { side * cy, 0, -side * sy }, { -sp * sy, cp, -sp * cy }, { cp * sy, sp, cp * cy } };
	double G[3][3], d[3];
	for (int a = 0; a < 3; a++)
		for (int i = 0; i < 3; i++) G[a][i] = Rf[a][0] * R[i][0] + Rf[a][1] * R[i][1] + Rf[a][2] * R[i][2];
	for (int k = 0; k < 3; k++) d[k] = m_fc.pos[k] - eye[k];
	for (int a = 0; a < 3; a++) {
		for (int i = 0; i < 3; i++) m_fc_view[3 * a + i] = float(G[a][i]);
		m_fc_view[9 + a] = float(-(Rf[a][0] * d[0] + Rf[a][1] * d[1] + Rf[a][2] * d[2]));
	}
	// the sky (a panorama 2048 arcade pixels round, as the game scrolls it by its heading): moved by the turn from the
	// game's camera; up and down at the same rate, its plain top and bottom colours beyond it (draw_sky)
	constexpr double PX = 2048 / (2 * M_PI);
	const double dyaw = std::remainder(m_fc.yaw - game_yaw, 2 * M_PI);
	m_fc_sky_dx = float(side * dyaw * PX);
	// (up and down: as the 3D's horizon moves, from the game's camera's (its pitch, its zoom) to the free camera's)
	auto horizon = [](double pitch, float zoom) { return std::tan(std::clamp(pitch, -80 * M_PI / 180, 80 * M_PI / 180)) * zoom; };
	const float zoom_y = m_fc_on ? m_fc_zoom[1] : m_fc_game_zoom[1];   // (the smooth camera: the game's zoom)
	if (zoom_y > 0 && m_fc_game_zoom[1] > 0) m_fc_sky_dy = float(horizon(game_pitch, m_fc_game_zoom[1]) - horizon(m_fc.pitch, zoom_y));
	m_fc_live = true;
}

// Practice's Unlimited ring: the ground's horizon in the picture about to be drawn, from the stage's first model in the
// fight's full view (its matrix's y column: the world's up in the view, VF's ground level). A direction along the ground
// straight ahead (x 0) goes to y/z = -Nz/Ny on screen: the horizon's row. Looking straight down (Ny about 0): the floor
// everywhere (row 0); a row past the screen's ends clamped (0..383). No such model (a title, the select, another
// window) or the free camera on: the game's own picture
void model1::chamber_frame()
{
	constexpr float DUNES_ROWS = 34;   // (arcade rows from the horizon to under the dunes in Lau's stage's sky)
	m_chamber_now = false;
	const bool chamber = m_test_chamber.load(std::memory_order_relaxed), side = m_track_side.load(std::memory_order_relaxed);
	if (!chamber) m_chamber_fresh = true;
	if ((!chamber && !side) || !m_fight_cam) return;
	uint16_t *const list_was = m_display_list_current;
	struct put_back { model1 &m; uint16_t *l; ~put_back() { m.m_display_list_current = l; } } pb{ *this, list_was };
	if (m_replaying) { if (m_logic[m_replay_older ? 0 : 1].list.empty()) return; m_display_list_current = m_logic[m_replay_older ? 0 : 1].list.data(); }
	else if ((m_listctl[1] & 0x1f) == 0x1f) set_current_render_list();
	else return;
	const view_t *v = m_view.get();
	float mat[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 }, yc = v->yc, zoomy = v->zoomy, viewy = v->viewy;
	bool full = false;
	int off = 0;
	for (int n = 0; n < 0x8000 && unsigned(off) < LIST_WORDS; n++) {   // (to the list's end: a snapshot's, at the top)
		const int type = readi(off);
		if (type == 0) off += 2;
		else if (type == 1 || type == 0x41) {
			if (type == 1 && full && stage_model(readi(off + 4) & 0x7fffff)) {
				if (side) {   // (the screen's right in the world: the view's x row, for the host's which side each fighter's on)
					std::lock_guard<std::mutex> lk(m_side_mx);
					m_view_right[0] = mat[0]; m_view_right[1] = mat[3]; m_view_right[2] = mat[6];
					m_view_right_n++;
				}
				// (the free camera: the game's own picture, as ever; the smooth camera's ease, live without it: the horizon
				// of the view eased to, its F turning the ground's up as it turns the points)
				if (!chamber || (m_fc_live && m_fc_on)) return;
				float N[3] = { mat[3], mat[4], mat[5] };
				const float nx = v->ayyc * N[0] - v->ayys * N[2], nz = v->ayys * N[0] + v->ayyc * N[2];
				N[0] = nx; N[2] = nz;
				if (m_fc_live) {
					const float *F = m_fc_view, x = N[0], y = N[1], z = N[2];
					N[0] = F[0] * x + F[1] * y + F[2] * z; N[1] = F[3] * x + F[4] * y + F[5] * z; N[2] = F[6] * x + F[7] * y + F[8] * z;
				}
				if (N[1] < 0) for (float &c : N) c = -c;
				const float len = std::sqrt(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
				if (len < 1e-6f || zoomy <= 0) return;
				float hy = 0;
				if (N[1] > 1e-3f * len) hy = yc - (-N[2] / N[1] * zoomy + viewy);
				// (Lau's stage: its sky's dunes are painted under the horizon (seen from the ring's height, the sand below
				// it): the floor from under them, or it covered them and the stage alone had no scenery. The sky last
				// found too: while its picture's still being made, the game's own layer shows, the dunes at the same rows)
				if (const sky_art *sk = m_sky_now ? m_sky_now : m_sky_last; N[1] > 1e-3f * len && sk && sk->name == "desert_dunes") hy += DUNES_ROWS;
				m_chamber_hy = std::isfinite(hy) ? std::clamp(hy, 0.0f, float(SCREEN_H - 1)) : 0.0f;
				m_chamber_now = true;
				return;
			}
			off += 8;
		}
		else if (type == 2) off = skip_direct(off);
		else if (type == 3) {
			yc = 383 - (readi16(off + 6) - 39);
			full = fc_full_view(readi16(off + 8), readi16(off + 12), 383 - (readi16(off + 14) - 39), 383 - (readi16(off + 10) - 39));
			off += 16;
		}
		else if (type == 4) off += 6 + (readi(off + 4) + 1) * 2;
		else if (type == 5 || type == 6) off += 6 + readi(off + 4) * 2;
		else if (type == 7 || type == 8) off += 4;
		else if (type == 9) { zoomy = readf(off + 4) * 4; off += 6; }
		else if (type == 0xc) { viewy = readf(off + 4); off += 6; }
		else if (type == 0xa) off += 8;
		else if (type == 0xb) { for (int i = 0; i < 12; i++) mat[i] = readf(off + 2 + 2 * i); off += 26; }
		else break;   // (0xf: the end)
	}
}

// Practice's Unlimited ring's floor, under the horizon (chamber_frame) in the backdrop just drawn (the sky's layer, 4):
// the stage's sky's own colour (its average over the horizon, kept from a tall sky and eased toward each new one, so a
// sweep from above, the sky a few rows of the screen's top, never jumps it), toward a light grey far, darker near,
// and the sky mirrored over the horizon in it, fainter as it comes near (VF2's Practice's floor). Into the picture,
// or drawn in parts: an image of its own over the backdrop (KEY over the horizon)
void model1::chamber_floor(bitmap_rgb32 &bitmap)
{
	constexpr uint32_t KEY = 0xff000000;
	const int s = m_scale, W = bitmap.width(), H = bitmap.height(), aw = SCREEN_W + 2 * m_ext;
	const float hy = m_chamber_hy;
	// the sky as it's drawn (the picture's pixel X, Y: the hi-res panorama, its smooth motion's and the widescreen's
	// moves and stretch all in it): the picture so far, or in parts what the ops so far put together. A mirror of the
	// layer's own tiles was off from it (shifted and stretched against the sky seen)
	(void)aw;
	auto sky_at = [&](int X, int Y) -> uint32_t {
		if (Y < 0 || Y >= H) return KEY;
		return m_parts ? (compose_pixel(*m_parts, X, Y) & 0xffffff) : (bitmap.pix(Y, X) & 0xffffff);
	};
	{
		double sum[3] = {}; int n = 0;
		for (int y = 0; y < int(hy); y += 3)
			for (int X = 0; X < W; X += 7 * s) {
				const uint32_t c = sky_at(X, y * s);
				if (c == KEY) continue;
				sum[0] += (c >> 16) & 0xff; sum[1] += (c >> 8) & 0xff; sum[2] += c & 0xff; n++;
			}
		// (the first picture of a fight's: its own sky's at once, not eased from the last fight's)
		if (n && hy >= 60) for (int k = 0; k < 3; k++) m_chamber_kept[k] += (float(sum[k] / n) - m_chamber_kept[k]) * (m_chamber_fresh ? 1.0f : 0.15f);
		if (n && hy >= 60) m_chamber_fresh = false;
	}
	float top[3], bot[3];
	for (int k = 0; k < 3; k++) {
		top[k] = m_chamber_kept[k] * 0.7f + 0xb8 * 0.3f;   // (the horizon: the sky's colour, toward a light grey)
		bot[k] = top[k] * 0.42f;                          // (near: darker)
	}
	bitmap_rgb32 *out = &bitmap;
	if (m_parts) {
		if (m_floor.width() != W || m_floor.height() != H) m_floor.allocate(W, H);
		out = &m_floor;
	}
	const int Y0 = int(std::ceil(hy * s));
	// (a row of the sky as it's drawn, a row at a time: sky_at's pixels, each op's span copied in turn. A pixel at a
	// time, every op's tests and scaling for each, the floor took longer than the rest of a large picture: the fight's
	// opening sweep, the horizon low, dropped pictures)
	auto sky_row = [&](int Y, uint32_t *dst) {
		if (!m_parts) { memcpy(dst, &bitmap.pix(Y), size_t(W) * 4); return; }
		std::fill(dst, dst + W, 0u);
		for (const gpu_op &o : m_parts->ops) {
			if (Y < o.dy || Y >= o.dy + o.dh) continue;
			const int x0 = std::max({ 0, o.clip_x0, int(std::ceil(o.dx)) }), x1 = std::min({ W, o.clip_x1, int(std::ceil(o.dx + o.dw)) });
			if (x0 >= x1) continue;
			if (o.tex < 0) { std::fill(dst + x0, dst + x1, o.colour & 0xffffff); continue; }
			const gpu_image &im = m_parts->img[o.tex];
			if (!im.px) continue;
			const int v = int(std::floor(o.sy + (Y + 0.5f - o.dy) * (o.sh / o.dh)));
			if (v < 0 || v >= im.h) continue;
			const uint32_t *src = im.px + size_t(v) * im.stride;
			const float k = o.sw / o.dw;
			if (o.sw == o.dw && o.sx == std::floor(o.sx) && o.dx == std::floor(o.dx)) {   // (not scaled: texel for pixel)
				const int du = int(o.sx) - int(o.dx), a0 = std::max(x0, -du), a1 = std::min(x1, im.w - du);
				for (int X = a0; X < a1; X++) { const uint32_t t = src[X + du]; if (t != KEY) dst[X] = t; }
				continue;
			}
			for (int X = x0; X < x1; X++) {
				const int u = int(std::floor(o.sx + (X + 0.5f - o.dx) * k));
				if (u < 0 || u >= im.w) continue;
				const uint32_t t = src[u];
				if (t != KEY) dst[X] = t;
			}
		}
	};
	parallel_rows(H, [&](int ya, int yb) {
		std::vector<uint32_t> sky(W);
		for (int Y = ya; Y < yb; Y++) {
			uint32_t *row = &out->pix(Y);
			if (Y < Y0) { if (out != &bitmap) std::fill(row, row + W, KEY); continue; }
			const float y = (Y + 0.5f) / s, t = std::clamp((y - hy) / std::max(float(SCREEN_H) - hy, 1.0f), 0.0f, 1.0f);
			float g[3];
			for (int k = 0; k < 3; k++) g[k] = top[k] + t * (bot[k] - top[k]);
			const int my = int(std::floor(2 * hy * s - Y - 1));   // (the picture's row mirrored over the horizon: d below, d above)
			const float a = my >= 0 && my < H ? 0.22f * (1.0f - t) : 0.0f;
			if (!(a > 0)) {
				std::fill(row, row + W, uint32_t(std::clamp(int(g[0]), 0, 255)) << 16 | uint32_t(std::clamp(int(g[1]), 0, 255)) << 8 | uint32_t(std::clamp(int(g[2]), 0, 255)));
				continue;
			}
			sky_row(my, sky.data());
			// (the row's colour and the sky's, a of the sky: red and blue together, green apart, in 256ths)
			const uint32_t ai = uint32_t(a * 256 + 0.5f), gi = 256 - ai;
			const uint32_t grb = (uint32_t(std::clamp(int(g[0]), 0, 255)) << 16 | uint32_t(std::clamp(int(g[2]), 0, 255))) * gi, gg = uint32_t(std::clamp(int(g[1]), 0, 255)) * gi;
			for (int X = 0; X < W; X++) {
				const uint32_t c = sky[X];
				row[X] = (((c & 0xff00ff) * ai + grb) >> 8 & 0xff00ff) | ((((c >> 8) & 0xff) * ai + gg) & 0xff00);
			}
		}
	});
	if (m_parts) {
		m_parts->img[TEX_FLOOR] = { &m_floor.pix(0), W, H, size_t(W), ++m_floor_gen };
		gpu_op o; o.tex = TEX_FLOOR; o.sw = o.dw = float(W); o.sh = o.dh = float(H);
		m_parts->ops.push_back(o);
	}
}

// The smooth camera (Display > Smooth camera; set_smooth_cam): VF1's fight camera holds its heading while the
// fighters drift, then snaps to a new one (2-7 degrees in a game frame, every second or two), and swings round at once
// as one is knocked down (40-90 degrees in a frame). Its sequels ease. The picture only, as the free camera:
// the game's camera is read from the list to be drawn (free_cam_frame) and, while an ease is on, the picture is drawn
// from a view between the one it was showing and the game's (m_fc, through the free camera's F and its sky); the
// game's matrices and RAM are left alone. A snap: the game's camera turning (or moving) much faster in a picture than
// it was just before (its own swings speed up over many frames). The ease: an offset from the game's camera that
// a critically damped spring takes back to nothing (a snap during one adds to it: the picture never jumps), so the
// game's own tracking carries on under it. Its pose: the point it turns round (the fighters' depth along the look),
// heading, pitch and distance, so a turn round the fighters eases as a swing round them (a big one a little longer).
// A cut to a new shot (a K.O.'s close-up, a replay's, the next round's: it moves in, tilts or turns over 100 degrees)
// stays a cut. False: the game's own camera as it is (nothing to ease).
bool model1::smooth_cam_frame(const double eye[3], double yaw, double pitch, double depth, bool ease)
{
	const double now = m_replaying ? m_draw_time : double(m_frame);
	smooth_cam_state &s = m_sc;
	// (time gone back, a state loaded: Customize's preview's demonstration starting over; or a new scene, or the camera
	// lost a while: started again, no ease carried into it)
	if (s.have && !m_redrawing && now < s.last_t - 0.5) s.have = false;
	if (!s.have) s = smooth_cam_state{};
	if (!ease && s.active) { s.active = false; for (int k = 0; k < 6; k++) s.off[k] = s.vel[k] = 0; }   // (the free camera's: its snaps watched, never eased)
	if (depth <= 0.5) depth = s.have ? s.game[5] : 5;
	// the game's camera as a pivot (depth along its look), heading, pitch and distance
	auto fwd = [](double yw, double pt, double f[3]) { f[0] = std::cos(pt) * std::sin(yw); f[1] = std::sin(pt); f[2] = std::cos(pt) * std::cos(yw); };
	double f[3];
	fwd(yaw, pitch, f);
	double pv[3];
	for (int k = 0; k < 3; k++) pv[k] = eye[k] + f[k] * depth;
	const double game[6] = { pv[0], pv[1], pv[2], yaw, pitch, depth };
	static const bool log = getenv("VF_LOG_SMOOTHCAM") != nullptr;
	const double dt = s.have ? now - s.last_t : 0;
	if (s.have && dt > 0 && !m_redrawing) {
		double step[6];
		for (int k = 0; k < 6; k++) step[k] = game[k] - s.game[k];
		step[3] = std::remainder(step[3], 2 * M_PI);
		const double ref = std::max(std::min(depth, s.game[5]), 1.0);
		const double turn = std::sqrt(step[3] * step[3] + step[4] * step[4]) * 180 / M_PI;
		const double move = std::sqrt(step[0] * step[0] + step[1] * step[1] + step[2] * step[2]) / ref, dd = std::fabs(step[5]) / ref;
		// (as a rate, a video frame's: Smooth motion off moves it a game frame's step every other refresh)
		const double rt = turn / std::max(dt, 1.0), rm = std::max(move, dd) / std::max(dt, 1.0);
		bool snap = s.rate_turn >= 0 && ((rt > m_sc_turn && rt > 3 * s.rate_turn + 0.4) || (rm > m_sc_move && rm > 3 * s.rate_move + 0.01));
		// (the ends of one: Smooth motion spreads it over its in-betweens, and its first or last bit in a picture, too little to be one by
		// itself, went by uneased: up to a degree in a picture as the camera set off or stopped)
		if (!snap && s.rate_turn >= 0 && rt > 2 * s.rate_turn + 0.05) {
			if (s.snap_t0 >= 0) snap = now - s.snap_t0 <= 3 && step[3] * s.snap_step > 0;
			else snap = m_replaying && m_camera_whip;
		}
		if (snap) s.snap_step = step[3];
		// (a snap is the game's step of a game frame or so: faster for longer, it's a swing the game makes, eased into)
		// (one straight back the other way, as a pounce's attacker rolls off, is a new snap: it jumped, the first's time up)
		const int dir = turn > 1 ? (step[3] > 0 ? 1 : -1) : 0;
		if (!snap) s.snap_t0 = -1;
		else if (s.snap_t0 < 0 || (dir && s.snap_dir && dir != s.snap_dir)) { s.snap_t0 = s.last_t; s.snap_dir = dir; for (double &v : s.snap_sum) v = 0; }
		else if (now - s.snap_t0 > 3) snap = false;
		// A cut that stays a cut: a new shot, not the fight's camera turning round the fighters (the most a fight's makes,
		// as one is knocked down: 90 degrees, its place and depth within 15%; a K.O.'s and a replay's close-ups move
		// in or tilt, round starts and replays' far views turn 110-170). Over the whole snap (Smooth motion spreads
		// one over its in-betweens)
		if (snap) { s.snap_sum[0] += turn; s.snap_sum[1] += std::fabs(step[4]) * 180 / M_PI; s.snap_sum[2] += move; s.snap_sum[3] += dd; }
		const double *sum = s.snap_sum;
		// (the attract (scene 3): its intro cuts between shots of pairs of fighters, some only 40 or 80 degrees apart at the same
		// distance (Kage and Sarah's to Jeffry and Jacky's): eased, the camera swung across the cut. Its demo fight's own
		// snaps turn under 20 and hardly move)
		const bool attract = m_ram_b.size() > 0x1138 && m_ram_b[0x1138] == 3;
		const double most_turn = attract ? 20 : m_sc_far, most_move = attract ? 0.03 : 0.25;
		const bool far = snap ? sum[0] > most_turn || sum[1] > 8 || sum[2] > most_move || sum[3] > most_move : turn > m_sc_far || dd > 0.25 || move > 0.25;
		// (the round's intro swinging in (the round's phase, 50127c, 2) is no snap: it sets off at full speed and goes on. Taken
		// for one, the picture was held 3 frames, then went at up to three times the pace, held again and again (a round's
		// sideways swing 16 degrees behind, up and down 3). The win pose's nudge as it starts is one: eased. Smooth motion off:
		// eased still, the game's swing being 30 steps a second)
		if (!m_arcade_frames && m_ram_b.size() > 0x127c && m_ram_b[0x1138] == 9 && m_ram_b[0x127c] == 2) snap = false;
		// (a snap, a cut, or just faster than its pace: the game's sky may be behind it a picture or two)
		s.snap_now = snap || far || (rt > m_sc_turn && rt > 3 * std::max(s.rate_turn, 0.0) + 0.4);
		if (s.snap_now || rt > 0.25) s.snap_last = now;   // (the sky learnt only from a camera at rest or crawling: smooth_cam_sky)
		if (far) {
			for (int k = 0; k < 6; k++) s.off[k] = s.vel[k] = 0;   // (a new shot: as the game cuts)
			s.active = false;
			s.rate_turn = s.rate_move = -1;   // (its pace there not known yet: the next picture's)
			s.snap_t0 = -1;
		} else if (s.rate_turn < 0) {
			s.rate_turn = rt; s.rate_move = rm;
		} else if (snap && ease) {
			// the picture stays where it was: the offset takes the game's step back
			for (int k = 0; k < 6; k++) s.off[k] -= step[k];
			s.active = true;
			// (a big turn eased a little longer, up to half again: not whipped round)
			const double size = std::sqrt(s.off[3] * s.off[3] + s.off[4] * s.off[4]) * 180 / M_PI;
			s.ease = m_sc_frames * std::clamp(1 + (size - 20) / 120, 1.0, 1.5);
		} else if (!snap) {
			const double a = 1 - std::exp(-dt / 3);   // (its usual pace, over the last few frames)
			s.rate_turn += (rt - s.rate_turn) * a;
			s.rate_move += (rm - s.rate_move) * a;
		}
		if (s.active) {
			// the spring, solved exactly over dt (critically damped: back to the game's camera with no overshoot)
			const double w = 4.8 / s.ease, e = std::exp(-w * dt);
			double big = 0;
			for (int k = 0; k < 6; k++) {
				const double o = s.off[k], v = s.vel[k];
				s.off[k] = (o + (v + w * o) * dt) * e;
				s.vel[k] = (v - w * (v + w * o) * dt) * e;
				big = std::max(big, std::fabs(s.off[k]) * (k == 3 || k == 4 ? 180 / M_PI : 1 / ref));
			}
			if (big < 0.01) { s.active = false; for (int k = 0; k < 6; k++) s.off[k] = s.vel[k] = 0; }
		}
		if (log)
			fprintf(stderr, "smoothcam: t %.2f frame %llu scene %d phase %d yaw %.2f pitch %.2f depth %.3f pivot %.3f %.3f %.3f | turn %.2f move %.3f dd %.3f rate %.2f usual %.2f %s off %.2f %.2f %.3f\n",
					now, (unsigned long long)m_frame, m_ram_b.size() > 0x1138 ? m_ram_b[0x1138] : -1, m_ram_b.size() > 0x127c ? m_ram_b[0x127c] : -1, yaw * 180 / M_PI, pitch * 180 / M_PI, depth,
					pv[0], pv[1], pv[2], turn, move, dd, rt, s.rate_turn, far ? "FAR" : snap ? "SNAP" : "-", s.off[3] * 180 / M_PI, s.off[4] * 180 / M_PI, s.off[5]);
	}
	if (!m_redrawing && (dt > 0 || !s.have)) {
		s.have = true; s.last_t = now;
		for (int k = 0; k < 6; k++) s.game[k] = game[k];
	}
	if (!s.active) return false;
	const double y = yaw + s.off[3], p = std::clamp(pitch + s.off[4], -89 * M_PI / 180, 89 * M_PI / 180), d = std::max(depth + s.off[5], 0.5);
	fwd(y, p, f);
	for (int k = 0; k < 3; k++) m_fc.pos[k] = pv[k] + s.off[k] - f[k] * d;
	m_fc.yaw = y;
	m_fc.pitch = p;
	return true;
}

// The sky with the smooth camera, or the free camera (Customize's preview's too): the game's sky follows its camera a
// picture or two late at a snap or cut (the scroll it writes lags the 3D's list, mixed with the old view's: VF1's own
// picture has the sky a step behind there), so turning it by the view's offset from the game's heading alone
// (free_cam_frame's m_fc_sky_dx) left it out of line with the 3D, jumping, for those pictures. The panorama's place as
// drawn (find_sky's base, the picture's left edge in its 2048 arcade pixels a turn, smooth motion's shift in it, as
// draw_sky places it) is learnt against the game's heading while its camera's calm (turning under a quarter of a degree a
// frame for 3 frames, the sky not settling after a cut); whenever it's moved on faster since (a snap, or just a quick turn the game makes itself), the
// game's sky behind its heading by that is taken back (returned: draw_tiles adds it, to the view's offset if any), so
// the sky goes exactly with the view's heading on every picture, eased or not. Without a panorama (open sky with
// nothing to place it by) or before one's learnt, nothing.
float model1::smooth_cam_sky(float sdx)
{
	if ((!m_sc_on && !m_fc_on) || !m_sc.have || !m_sky_now) { m_sc.sky_known = false; m_sc.sky_left = m_sc.sky_lag = 0; return 0; }
	constexpr double PX = 2048 / (2 * M_PI), W = 2048;
	const double side = m_fc_mirror ? -1 : 1;
	auto wrap = [&](double d) { return d - W * std::round(d / W); };
	const double now = m_replaying ? m_draw_time : double(m_frame);
	const double drawn = double(m_sky_base) + sdx;   // (the panorama's place as drawn, smooth motion's shift in it: draw_sky's)
	const bool calm = !m_sky_settling_now && now - m_sc.snap_last > 3;
	double lag = 0;   // (the game's sky behind its heading)
	if (calm) { if (!m_redrawing) { m_sc.sky_at = std::fmod(drawn - side * m_sc.game[3] * PX + 4 * W, W); m_sc.sky_known = true; } }
	else if (m_sc.sky_known) lag = wrap(m_sc.sky_at + side * m_sc.game[3] * PX - drawn);
	// (the camera settled: the last few pixels of it eased out, not dropped at once: the backdrop hopped a pixel or three)
	double left = m_sc.sky_left;
	if (calm && std::fabs(m_sc.sky_lag - left) > 0.01) left = std::fabs(m_sc.sky_lag) < 8 ? m_sc.sky_lag : 0;
	left *= std::exp(-std::clamp(now - m_sc.sky_t, 0.0, 100.0) / 8);
	lag += left;
	if (!m_redrawing) { m_sc.sky_left = left; m_sc.sky_lag = lag; m_sc.sky_t = now; }
	static const bool log = getenv("VF_LOG_SMOOTHCAM") != nullptr;
	if (log && !m_redrawing)
		fprintf(stderr, "smoothsky: t %.2f base %d sdx %.2f drawn %.2f at %.2f gyaw %.3f shown %.3f lag %.2f live %d settling %d\n", now,
				m_sky_base, sdx, drawn, m_sc.sky_at, m_sc.game[3] * 180 / M_PI, m_fc.yaw * 180 / M_PI, lag, int(m_fc_live), int(m_sky_settling_now));
	return float(lag);
}

void model1::free_cam_move(double fwd, double right, double up, double dyaw, double dpitch)
{
	// (moved along the look it has, then turned)
	const double side = m_fc_mirror ? -1 : 1;
	const double cy = std::cos(m_fc.yaw), sy = std::sin(m_fc.yaw), cp = std::cos(m_fc.pitch), sp = std::sin(m_fc.pitch);
	const double f[3] = { cp * sy, sp, cp * cy }, r[3] = { side * cy, 0, -side * sy };
	for (int k = 0; k < 3; k++) m_fc.pos[k] += f[k] * fwd + r[k] * right;
	m_fc.pos[1] += up;
	m_fc.yaw = std::remainder(m_fc.yaw + side * dyaw, 2 * M_PI);
	m_fc.pitch = std::clamp(m_fc.pitch + dpitch, -89 * M_PI / 180, 89 * M_PI / 180);
}

void model1::tgp_render(bitmap_rgb32 &bitmap, const rectangle &cliprect, render_pass pass)
{
	m_render_done = 1;
	if (m_replaying || (m_listctl[1] & 0x1f) == 0x1f)
	{
		// smooth motion draws the kept list (model1_interp.cpp)
		if (m_replaying) { m_display_list_current = m_logic[m_replay_older ? 0 : 1].list.data(); m_replay_slot = 0; }
		else set_current_render_list();
		M1_LOG(LOG_TGP, "VIDEO: render list %d\n", get_list_number());

		m_view->init_translation_matrix();
		m_fc_vp_full = false;
		m_view->set_crop(1, 0, 0);
		m_hit_cam_taken = false;
		float old_z = 0;
		m_head_seen.clear();
		neck_settle();
		dural_sides();

		int list_offset = 0;
		for (;;) {
			if (list_offset < 0 || list_offset >= LIST_WORDS) goto end;   // (past the list's end: a snapshot's, above)
			int type = readi(list_offset + 0);

			switch (type)
			{
			case 0:
				list_offset += 2;
				break;
			case 1:
				// command 0x01 = object drawn below the cat1 HUD tilemaps
				if (pass == RENDER_BELOW_HUD) {
					m_fc_obj = m_fc_live && m_fc_vp_full;   // (the free camera: the fight's full-screen view only)
					struct fc_off { bool &b; ~fc_off() { b = false; } } fc_off_{ m_fc_obj };
					quad_t *const first_quad = m_quadpt;
					struct stamp_t { model1 *m; quad_t *from; uint32_t adr; ~stamp_t() { for (quad_t *q = from; q < m->m_quadpt; q++) q->obj = adr; } }
						stamp{ this, first_quad, readi(list_offset + 4) };
					float blended[12], current[12];
					bool was_blended = false;
					if (m_replaying && smooth_matrix(readi(list_offset + 4), blended)) {
						was_blended = true;
						memcpy(current, m_view->translation, sizeof current);
						m_view->set_translation_matrix(blended);
						push_object(readi(list_offset + 2), readi(list_offset + 4), readi(list_offset + 6), old_z);
						m_view->set_translation_matrix(current);
						m_shade_from = m_shade_to = m_shade_light = nullptr;
					} else
						push_object(readi(list_offset + 2), readi(list_offset + 4), readi(list_offset + 6), old_z);
					// (Practice's Hitboxes: the fight's camera, from its full view's first stage model, drawn at the world's
					// origin: its matrix is the world to the view. Not the free camera's; the smooth camera's ease's, as drawn)
					if (!m_hit_cam_taken && m_fc_vp_full && !(m_fc_live && m_fc_on) && stage_model(readi(list_offset + 4) & 0x7fffff) && m_hit_cam_on.load(std::memory_order_relaxed)) {
						m_hit_cam_taken = true;
						const view_t *v = m_view.get();
						hit_cam_t c;
						if (was_blended) memcpy(c.mat, blended, sizeof c.mat);
						else memcpy(c.mat, v->translation, sizeof c.mat);
						// (the stage's models are made at their own scale: VF1's floor 1.875 times the fighters' world across, 1
						// up (the matrix's columns' lengths). Each column made a unit: the camera's turn alone, the world's)
						for (int k = 0; k < 3; k++) {
							const float l = std::sqrt(c.mat[3 * k] * c.mat[3 * k] + c.mat[3 * k + 1] * c.mat[3 * k + 1] + c.mat[3 * k + 2] * c.mat[3 * k + 2]);
							if (l > 1e-6f) for (int j = 0; j < 3; j++) c.mat[3 * k + j] /= l;
						}
						c.zoomx = v->zoomx; c.zoomy = v->zoomy; c.viewx = v->viewx; c.viewy = v->viewy; c.xc = float(v->xc); c.yc = float(v->yc);
						c.ext = v->ext; c.vxx = v->vxx; c.vyy = v->vyy; c.vzz = v->vzz; c.ayyc = v->ayyc; c.ayys = v->ayys;
						c.eased = m_fc_obj;
						if (c.eased) memcpy(c.F, m_fc_view, sizeof c.F);
						if (m_replaying) {   // (which of the game's frames this picture shows: render_smooth's)
							const logic_frame &la = m_logic[0], &lb = m_logic[1];
							if (m_replay_extra) { c.f0 = m_logic_prev.frame; c.f1 = la.frame; c.t = m_replay_extra_t; }
							else if (m_replay_older) c.f0 = c.f1 = la.frame;
							else if (m_alpha < 1 && !la.list.empty()) { c.f0 = la.frame; c.f1 = lb.frame; c.t = m_alpha; }
							else c.f0 = c.f1 = lb.frame;
						}
						std::lock_guard<std::mutex> lk(m_side_mx);
						m_hit_cam = c; m_hit_cam_n++;
					}
				}
				list_offset += 8;
				break;
			case 0x41:
				// command 0x41 = object drawn above the HUD (e.g. SWA radar blips)
				m_above_hud_seen = true;
				if (pass == RENDER_ABOVE_HUD)
					push_object(readi(list_offset + 2), readi(list_offset + 4), readi(list_offset + 6), old_z);
				list_offset += 8;
				break;
			case 2:
			{
				// direct (2D-projected) polys; push them in the below-HUD pass so
				// they share the per-viewport z-sort with the 0x01 objects
				if (pass == RENDER_BELOW_HUD)
					list_offset = push_direct(list_offset);
				else
					list_offset = skip_direct(list_offset);
				break;
			}
			case 3:
			{
				M1_LOG(LOG_TGP, "VIDEO:   viewport (%d, %d, %d, %d, %d, %d, %d)\n",
					readi(list_offset + 2),
					readi16(list_offset + 4), readi16(list_offset + 6), readi16(list_offset + 8),
					readi16(list_offset + 10), readi16(list_offset + 12), readi16(list_offset + 14));

				draw_objects(bitmap, cliprect);

				float xc = readi16(list_offset + 4);
				float yc = 383 - (readi16(list_offset + 6) - 39);
				float x1 = readi16(list_offset + 8);
				float y2 = 383 - (readi16(list_offset + 10) - 39);
				float x2 = readi16(list_offset + 12);
				float y1 = 383 - (readi16(list_offset + 14) - 39);

				m_view->set_viewport(xc, yc, x1, x2, y1, y2);
				m_fc_vp_full = fc_full_view(x1, x2, y1, y2);
				// (the free camera's picture enlarged, Customize's preview's: the fight's full-screen view, as m_fc_obj)
				if (m_fc_crop_now && m_fc_live && m_fc_vp_full && pass == RENDER_BELOW_HUD) m_view->set_crop(m_fc_crop_z, m_fc_crop_o[0], m_fc_crop_o[1]);
				else m_view->set_crop(1, 0, 0);

				list_offset += 16;
				break;
			}
			case 4:
			{
				int adr = readi(list_offset + 2);
				int len = readi(list_offset + 4) + 1;
				M1_LOG(LOG_TGP, "ZVIDEO:   color write, adr=%x, len=%x\n", adr, len);
				const int64_t at = int64_t(adr) - 0x40000;
				int i0, i1;
				upload_range(at, len, 0x100000 - 0x40000, i0, i1);
				for (int i = i0; i < i1 && !m_replaying; i++)   // (a kept copy's: made already, at its vblank)
				{
					m_tgp_ram[size_t(at + i)] = readi16(list_offset + 6 + 2 * i);
				}
				list_offset = list_next(list_offset, 6 + int64_t(len) * 2);
				break;
			}
			case 5:
			{
				int adr = readi(list_offset + 2);
				int len = readi(list_offset + 4);
				const int64_t at = int64_t(adr) - 0x800000;
				int i0, i1;
				upload_range(at, len, 0x400000, i0, i1);
				for (int i = i0; i < i1 && !m_replaying; i++)   // (a kept copy's: made already, at its vblank)
				{
					m_poly_ram[size_t(at + i)] = readi(list_offset + 2 * i + 6);
				}
				list_offset = list_next(list_offset, 6 + int64_t(len) * 2);
				break;
			}
			case 6:
			{
				int adr = readi(list_offset + 2);
				int len = readi(list_offset + 4);
				M1_LOG(LOG_TGP, "VIDEO:   upload data, adr=%x, len=%x\n", adr, len);
				int i0, i1;
				upload_range(adr, len, 256, i0, i1);   // (view_t::lightparams)
				for (int i = i0; i < i1; i++)
				{
					int v = readi(list_offset + 6 + i * 2);
					float diffuse = (float(v & 0xff)) / 255.0f;
					float ambient = (float((v >> 8) & 0xff)) / 255.0f;
					float specular = (float((v >> 16) & 0xff)) / 255.0f;
					int power = (v >> 24) & 0xff;
					m_view->set_lightparam(i + adr, diffuse, ambient, specular, power);
				}
				list_offset = list_next(list_offset, 6 + int64_t(len) * 2);
				break;
			}
			case 7:
				// Mode word, as in the Model 2 GEO command 7: bit 0 enables the
				// specular term (netmerc toggles it mid-list, on for the enemy
				// mechs and off for terrain/cockpit); bit 1 tracks the display
				// list double buffer parity.
				M1_LOG(LOG_TGP, "VIDEO:   mode word (%d)\n", readi(list_offset + 2));
				m_view->spec_enable = BIT(readi(list_offset + 2), 0);
				list_offset += 4;
				break;
			case 8:
				M1_LOG(LOG_TGP, "VIDEO:   select mode %08x\n", readi(list_offset + 2));
				list_offset += 4;
				break;
			case 9:
				M1_LOG(LOG_TGP, "VIDEO:   zoom (%f, %f)\n", readf(list_offset + 2), readf(list_offset + 4));
				m_fc_game_zoom[0] = readf(list_offset + 2) * 4;
				m_fc_game_zoom[1] = readf(list_offset + 4) * 4;
				// (the free camera keeps the zoom it started with: the game's zooms in and out with its cuts)
				if (m_fc_live && m_fc_on && m_fc_zoom[0] > 0) m_view->set_zoom(m_fc_zoom[0], m_fc_zoom[1]);
				else m_view->set_zoom(m_fc_game_zoom[0], m_fc_game_zoom[1]);
				list_offset += 6;
				break;
			case 0xa:
				M1_LOG(LOG_TGP, "VIDEO:   light vector (%f, %f, %f)\n", readf(list_offset + 2), readf(list_offset + 4), readf(list_offset + 6));
				m_view->set_light_direction(readf(list_offset + 2), readf(list_offset + 4), readf(list_offset + 6));
				list_offset += 8;
				break;
			case 0xb:
			{
				M1_LOG(LOG_TGP, "VIDEO:   matrix (%f, %f, %f, %f, %f, %f, %f, %f, %f, %f, %f, %f)\n",
					readf(list_offset + 2), readf(list_offset + 4), readf(list_offset + 6),
					readf(list_offset + 8), readf(list_offset + 10), readf(list_offset + 12),
					readf(list_offset + 14), readf(list_offset + 16), readf(list_offset + 18),
					readf(list_offset + 20), readf(list_offset + 22), readf(list_offset + 24));
				float mat[12];
				for (int i = 0; i < 12; i++)
				{
					mat[i] = readf(list_offset + 2 + 2 * i);
				}
				m_view->set_translation_matrix(mat);
				if (m_replaying) m_replay_slot++;
				list_offset += 26;
				break;
			}
			case 0xc:
				M1_LOG(LOG_TGP, "VIDEO:   trans (%f, %f)\n", readf(list_offset + 2), readf(list_offset + 4));
				m_view->set_view_translation(readf(list_offset + 2), readf(list_offset + 4));
				list_offset += 6;
				break;
			case 0xf:
				//case -1:
				goto end;
			default:
				M1_LOG(LOG_TGP, "VIDEO:   unknown type %d\n", type);
				goto end;
			}
		}
	end:
		draw_objects(bitmap, cliprect);
	}
}


void model1::tgp_scan()
{
#if 0
	if (machine().input().code_pressed_once(KEYCODE_F)) {
		FILE *fp;
		fp = fopen("tgp-ram.bin", "w+b");
		if (fp) {
			fwrite(m_tgp_ram, (0x100000 - 0x40000) * 2, 1, fp);
			fclose(fp);
		}
		exit(0);
	}
#endif
	if (!m_render_done && (m_listctl[1] & 0x1f) == 0x1f)
	{
		set_current_render_list();
		// Skip everything but the data uploads
		M1_LOG(LOG_TGP, "VIDEO: scan list %d\n", get_list_number());

		int list_offset = 0;
		for (;;)
		{
			if (list_offset < 0 || list_offset >= LIST_WORDS) goto end;   // (past the list's end: a snapshot's, above)
			int type = readi(list_offset + 0);
			switch (type) {
				case 0:
					list_offset += 2;
					break;
				case 1:
				case 0x41:
					list_offset += 8;
					break;
				case 2:
					list_offset = skip_direct(list_offset);

					break;
				case 3:
					list_offset += 16;
					break;
				case 4:
				{
					int adr = readi(list_offset + 2);
					int len = readi(list_offset + 4) + 1;
					M1_LOG(LOG_TGP, "ZVIDEO:   scan color write, adr=%x, len=%x\n", adr, len);
					const int64_t at = int64_t(adr) - 0x40000;
					int i0, i1;
					upload_range(at, len, 0x100000 - 0x40000, i0, i1);
					for (int i = i0; i < i1; i++)
					{
						m_tgp_ram[size_t(at + i)] = readi16(list_offset + 6 + 2 * i);
					}
					list_offset = list_next(list_offset, 6 + int64_t(len) * 2);
					break;
				}
				case 5:
				{
					int adr = readi(list_offset + 2);
					int len = readi(list_offset + 4);
					const int64_t at = int64_t(adr) - 0x800000;
					int i0, i1;
					upload_range(at, len, 0x400000, i0, i1);
					for (int i = i0; i < i1; i++)
					{
						m_poly_ram[size_t(at + i)] = readi(list_offset + 2 * i + 6);
					}
					list_offset = list_next(list_offset, 6 + int64_t(len) * 2);
					break;
				}
				case 6:
				{
					int adr = readi(list_offset + 2);
					int len = readi(list_offset + 4);
					//M1_LOG(LOG_TGP, "VIDEO:   upload data, adr=%x, len=%x\n", adr, len);
					int i0, i1;
					upload_range(adr, len, 256, i0, i1);   // (view_t::lightparams)
					for (int i = i0; i < i1; i++)
					{
						int v = readi(list_offset + 6 + i * 2);
						m_view->lightparams[i + adr].d = (float(v & 0xff)) / 255.0f;
						m_view->lightparams[i + adr].a = (float((v >> 8) & 0xff)) / 255.0f;
						m_view->lightparams[i + adr].s = (float((v >> 16) & 0xff)) / 255.0f;
						m_view->lightparams[i + adr].p = (v >> 24) & 0xff;
						//M1_LOG(LOG_TGP, "         %02X\n",v);
					}
					list_offset = list_next(list_offset, 6 + int64_t(len) * 2);
					break;
				}
				case 7:
					list_offset += 4;
					break;
				case 8:
					list_offset += 4;
					break;
				case 9:
					list_offset += 6;
					break;
				case 0xa:
					list_offset += 8;
					break;
				case 0xb:
					list_offset += 26;
					break;
				case 0xc:
					list_offset += 6;
					break;
				case 0xf:
				case -1:
					goto end;
				default:
					M1_LOG(LOG_TGP, "VIDEO:   unknown type %d\n", type);
					goto end;
			}
		}
	end:
		;
	}
	m_render_done = 0;
}

void model1::video_start()
{
	m_view = std::make_unique<view_t>();

	m_poly_ram = make_unique_clear<uint32_t[]>(0x400000);
	m_tgp_ram = make_unique_clear<uint16_t[]>(0x100000-0x40000);
	m_pointdb = std::make_unique<point_t[]>(POINT_DB);
	m_quaddb  = std::make_unique<quad_t[]>(QUAD_DB);
	m_quadind = make_unique_clear<quad_t *[]>(QUAD_DB);
	m_overlay_stride = m_bitmap.width();   // the overlay buffers: made when first needed

	m_pointpt = &m_pointdb[0];
	m_quadpt = &m_quaddb[0];
	m_listctl[0] = m_listctl[1] = 0;

	m_clipfn[0].m_isclipped = &model1::fclip_isc_near;   // (the free camera's alone: fclip_push_quad from 1 otherwise)
	m_clipfn[0].m_clip = &model1::fclip_clip_near;
	m_clipfn[1].m_isclipped = &model1::fclip_isc_bottom;
	m_clipfn[1].m_clip = &model1::fclip_clip_bottom;
	m_clipfn[2].m_isclipped = &model1::fclip_isc_top;
	m_clipfn[2].m_clip = &model1::fclip_clip_top;
	m_clipfn[3].m_isclipped = &model1::fclip_isc_left;
	m_clipfn[3].m_clip = &model1::fclip_clip_left;
	m_clipfn[4].m_isclipped = &model1::fclip_isc_right;
	m_clipfn[4].m_clip = &model1::fclip_clip_right;

}

// Snapshot the HUD after the cat1 tilemaps are composited: a pixel is a bright
// "feature" (grid lines, struts) when any channel rises above near-black,
// otherwise it is transparent/screen background where the above-HUD blips show.
void model1::build_overlay_mask(bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	constexpr int feature_level = 8; // anything darker counts as HUD background
	if (!m_overlay_block) {
		m_overlay_block = std::make_unique<uint8_t[]>(size_t(bitmap.width()) * bitmap.height());
		m_overlay_hud_snapshot = std::make_unique<uint32_t[]>(size_t(bitmap.width()) * bitmap.height());
	}
	for (int y = cliprect.min_y; y <= cliprect.max_y; y++)
	{
		uint32_t const *const src = &bitmap.pix(y);
		for (int x = cliprect.min_x; x <= cliprect.max_x; x++)
		{
			uint32_t argb = src[x];
			int r = (argb >> 16) & 0xff, g = (argb >> 8) & 0xff, b = argb & 0xff;
			int i = y * m_overlay_stride + x;
			m_overlay_block[i] = (r > feature_level || g > feature_level || b > feature_level);
			m_overlay_hud_snapshot[i] = argb;
		}
	}
}

// Restore the bright HUD features over the above-HUD blip pass, so blips only
// remain where the HUD pixel was transparent / near-black.
void model1::apply_overlay_stencil(bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	for (int y = cliprect.min_y; y <= cliprect.max_y; y++)
	{
		uint32_t *const dst = &bitmap.pix(y);
		for (int x = cliprect.min_x; x <= cliprect.max_x; x++)
		{
			int i = y * m_overlay_stride + x;
			if (m_overlay_block[i])
				dst[x] = m_overlay_hud_snapshot[i];
		}
	}
}

void model1::screen_vblank_model1(int state)
{
	// on rising edge
	if (state)
	{
		tgp_scan();
		end_frame();
		M1_LOG(LOG_TGP, "TGP: vsync\n");
	}
}

// ---- the 3D on the GPU (src/gpu/gpu3d.h) ----

// draw_quads in GPU mode: the list as it would be drawn, recorded (and kept, to be drawn by the CPU
// if the GPU can't)
void model1::record_quads(view_t *view, int count)
{
	const uint64_t t0 = trace_ns();
	static const bool no_depth = getenv("VF_NO_SHADOW_DEPTH") != nullptr;
	const bool depth = s_hd_raster && s_moire_blend && !no_depth;
	const uint32_t batch = uint32_t(m_rec_batches.size());
	m_rec_batches.push_back({ view->x1, view->x2, view->y1, view->y2, m_rec_quads.size(), size_t(count) });
	for (int i = 0; i < count; i++) {
		const quad_t &q = *m_quadind[i];
		m_rec_quads.push_back(q);
		for (int k = 0; k < 4; k++) m_rec_points.push_back(*q.p[k]);
		if (m_rec_bad || view->y2 < view->y1) continue;
		int color = q.col;
		if (color < 0) color = -1 - color;
		// a wireframe line (two distinct vertices, as fill_quad tells): its pixels worked out here, as
		// draw_wireframe_line plots them, each a span
		{
			const int ax = q.p[0]->s.x, ay = q.p[0]->s.y;
			int bx = ax, by = ay, ndist = 1;
			for (int k = 1; k < 4 && ndist < 3; k++) {
				const int vx = q.p[k]->s.x, vy = q.p[k]->s.y;
				if (vx == ax && vy == ay) continue;
				if (ndist == 1) { bx = vx; by = vy; ndist = 2; }
				else if (vx != bx || vy != by) ndist = 3;
			}
			if (ndist == 2) {
				gpu3d_poly g;
				g.flags = G3_LINE | ((color & MOIRE) && s_checker == 1 ? G3_CHECKER : 0);   // (Arcade above 1x: line_pixels kept the mesh's alone)
				g.colour = uint32_t(color & ~MOIRE);
				g.batch = batch;
				const uint32_t idx = uint32_t(m_rec_polys.size());
				const size_t from = m_rec_spans.size();
				line_pixels(rectangle(view->x1, view->x2, view->y1, view->y2), m_bitmap_rec_w, m_bitmap_rec_h, ax, ay, bx, by, (color & MOIRE) != 0,
							[&](int x, int y) { m_rec_spans.push_back({ idx, y, x, x }); });
				if (m_rec_spans.size() == from) continue;
				for (size_t k = from; k < m_rec_spans.size(); k++) { m_rec_y0 = std::min(m_rec_y0, m_rec_spans[k].y); m_rec_y1 = std::max(m_rec_y1, m_rec_spans[k].y); }
				m_rec_polys.push_back(g);
				continue;
			}
		}
		gpu3d_poly g;
		g.cx0 = view->x1; g.cx1 = view->x2; g.cy0 = view->y1; g.cy1 = view->y2;
		g.batch = batch;
		const bool fighter = depth && fighter_shadow(q);
		if (fighter) g.flags |= G3_FIGHTER | G3_SHADOW;
		else if (color & MOIRE) g.flags |= s_moire_blend ? G3_SHADOW : s_checker > 1 ? G3_LINE : G3_CHECKER;   // (Arcade above 1x: the mesh's own pixels, solid)
		if (stage_model(q.obj)) g.flags |= G3_STAGE;
		const bool mesh = (g.flags & G3_LINE) != 0;   // (Shadows: Arcade above 1x: its spans worked out here, as the CPU draws it)
		g.colour = (g.flags & (G3_CHECKER | G3_LINE)) ? uint32_t(color) & 0xffffff : uint32_t(color);
		const uint32_t idx = uint32_t(m_rec_polys.size());
		int ya, yb;
		if (s_hd_raster && !mesh) {
			bool ok = true;
			for (int k = 0; k < 4; k++) {
				g.x[k] = q.p[k]->fx; g.y[k] = q.p[k]->fy;
				ok = ok && std::fabs(g.x[k]) < 1e7f && std::fabs(g.y[k]) < 1e7f;   // (NaN fails too)
			}
			if (!ok) { if (!m_rec_bad && getenv("VF_LOG_GPU3D")) fprintf(stderr, "gpu3d: a vertex out of range (frame %llu, obj %06x: %g,%g %g,%g %g,%g %g,%g)\n", (unsigned long long)m_frame, q.obj, g.x[0], g.y[0], g.x[1], g.y[1], g.x[2], g.y[2], g.x[3], g.y[3]); m_rec_bad = true; continue; }
			const float ymin = std::min({ g.y[0], g.y[1], g.y[2], g.y[3] }), ymax = std::max({ g.y[0], g.y[1], g.y[2], g.y[3] });
			ya = std::max(view->y1, int(std::ceil(ymin - 0.5f)));
			yb = std::min(view->y2, int(std::ceil(ymax - 0.5f)) - 1);
			if (yb < ya) continue;
			g.flags |= G3_ROWS;
			g.y0 = ya; g.rows = yb - ya + 1;
			g.span0 = 2 * m_rec_rows;
			m_rec_rows += uint32_t(g.rows);
		} else {
			// 1x: the rasterizer's spans (fill_quad), kept
			const size_t from = m_rec_spans.size();
			static bitmap_rgb32 none;
			t_sink = &m_rec_spans; t_sink_poly = idx;
			fill_quad(none, view, q);
			t_sink = nullptr;
			if (m_rec_spans.size() == from) continue;
			ya = 1 << 30; yb = -1;
			for (size_t k = from; k < m_rec_spans.size(); k++) { ya = std::min(ya, m_rec_spans[k].y); yb = std::max(yb, m_rec_spans[k].y); }
		}
		m_rec_y0 = std::min(m_rec_y0, ya); m_rec_y1 = std::max(m_rec_y1, yb);
		if (g.flags & G3_SHADOW) { m_rec_m0 = std::min(m_rec_m0, ya); m_rec_m1 = std::max(m_rec_m1, yb); }
		m_rec_polys.push_back(g);
	}
	m_rec_ms += (trace_ns() - t0) / 1e6;
}

void model1::gpu3d_begin(const bitmap_rgb32 &bitmap)
{
	m_bitmap_rec_w = bitmap.width(); m_bitmap_rec_h = bitmap.height();
	m_rec = true;
	m_rec_bad = false;
	m_rec_batches.clear(); m_rec_quads.clear(); m_rec_points.clear(); m_rec_polys.clear(); m_rec_spans.clear();
	m_rec_rows = 0;
	m_rec_y0 = m_rec_m0 = 1 << 30;
	m_rec_y1 = m_rec_m1 = -1;
	m_rec_ms = 0;
}

// The recording drawn by the CPU, as draw_quads would have
void model1::rec_replay(bitmap_rgb32 &bitmap)
{
	view_t *view = m_view.get();
	const int sx1 = view->x1, sx2 = view->x2, sy1 = view->y1, sy2 = view->y2;
	for (const rec_batch &b : m_rec_batches) {
		view->x1 = b.x1; view->x2 = b.x2; view->y1 = b.y1; view->y2 = b.y2;
		for (size_t i = 0; i < b.count; i++) {
			quad_t &q = m_rec_quads[b.first + i];
			for (int k = 0; k < 4; k++) q.p[k] = &m_rec_points[(b.first + i) * 4 + k];
			m_quadind[i] = &q;
		}
		raster_quads(bitmap, view, int(b.count));
	}
	view->x1 = sx1; view->x2 = sx2; view->y1 = sy1; view->y2 = sy2;
}

void model1::gpu3d_end(bitmap_rgb32 &bitmap)
{
	m_rec = false;
	const uint64_t t0 = trace_ns();
	bool ok = true;
	double gms = 0;
	const bool verify = m_gpu3d_verify > 0 && !m_rec_bad && m_rec_polys.size() >= 200 && (m_g3.pictures % 60) == 0;
	const bool check = verify || (m_gpu3d_check > 0 && !m_rec_bad && (m_g3.pictures % uint64_t(m_gpu3d_check)) == 0);
	if (check) {   // (tests: the picture before the 3D, for the CPU's)
		if (m_check_cpu.width() != bitmap.width() || m_check_cpu.height() != bitmap.height()) m_check_cpu.allocate(bitmap.width(), bitmap.height());
		memcpy(m_check_cpu.data(), bitmap.data(), size_t(bitmap.width()) * bitmap.height() * 4);
	}
	// Put together in parts on the 3D's own device: straight into the host's texture, nothing back
	// (but a picture checked against the CPU's, or Low's smoothing done by the CPU, which reads the
	// 3D's pixels, as before; the host's GPU does it after: set_gpu_edge). A failure there: the
	// usual way from now on.
	if (m_g3_target && m_parts && !check && !m_rec_bad && (!m_edge_aa || m_gpu_edge) && !m_rec_polys.empty()) {
		const int t = m_g3_next;
		if (m_gpu3d->make_targets(bitmap.width(), bitmap.height(), G3_TARGETS) &&
			m_gpu3d->draw_target(m_rec_polys.data(), m_rec_polys.size(), m_rec_spans.data(), m_rec_spans.size(), size_t(m_rec_rows) * 2,
								 bitmap.width(), bitmap.height(), m_rec_y0, m_rec_y1, t)) {
			m_g3_next = (t + 1) % G3_TARGETS;
			m_parts->d3_target = t;
			m_g3.pictures++;
			m_g3.gpu = true;
			m_g3.gpu_ms = 0;
			m_g3.rec_ms = m_rec_ms;
			m_g3.polys = int(m_rec_polys.size());
			m_g3.ms = m_rec_ms + (trace_ns() - t0) / 1e6;
			m_g3.handed++;
			m_rec_quads.clear();
			return;
		}
		fprintf(stderr, "the 3D on the GPU: drawing into the renderer's texture failed: the pictures come back to the CPU from now on\n");
		m_g3_target = false;
	}
	if (m_rec_bad) ok = false;
	else if (!m_rec_polys.empty()) {
		ok = m_gpu3d->draw(m_rec_polys.data(), m_rec_polys.size(), m_rec_spans.data(), m_rec_spans.size(), size_t(m_rec_rows) * 2,
						   bitmap.data(), bitmap.bytes(),
						   bitmap.width(), bitmap.height(), m_rec_y0, m_rec_y1, &gms);
		if (!ok) { m_g3.failed++; fprintf(stderr, "the 3D on the GPU: a picture failed: drawn by the CPU\n"); }
	}
	double ms = m_rec_ms + (trace_ns() - t0) / 1e6;
	if (!ok) {
		m_g3.cpu_fallback++;
		rec_replay(bitmap);
		ms = m_rec_ms + (trace_ns() - t0) / 1e6;
	} else {
		m_g3.pictures++;
		// the rows a shadow may have marked (more than the CPU's own is no matter: elsewhere the
		// marks' clearing changes nothing)
		if (s_moire_blend && m_rec_m0 <= m_rec_m1) { s_mark_y1 = std::min(s_mark_y1, m_rec_m0); s_mark_y2 = std::max(s_mark_y2, m_rec_m1); }
		if (check) {
			rec_replay(m_check_cpu);
			const size_t n = size_t(bitmap.width()) * bitmap.height();
			const uint32_t *a = m_check_cpu.data(), *g = bitmap.data();
			gpu_diff dd = gpu_compare(a, g, n);
			if (verify) { const long long k = gpu_test_diff(dd.all, (long long)n) - dd.all; dd.all += k; dd.cover += k; }   // (tests: as drawn on one only)
			size_t diff = size_t(dd.all), first = dd.first;
			m_g3.checked++;
			if (diff) {
				m_g3.differ++;
				fprintf(stderr, "gpu3d check: frame %llu %dx%d: %zu pixels differ (first at %zu,%zu: cpu %08x gpu %08x)\n",
						(unsigned long long)m_frame, bitmap.width(), bitmap.height(), diff, first % bitmap.width(), first / bitmap.width(), a[first], g[first]);
			}
			if (verify) {
				if (diff && gpu_diff_ok(dd, (long long)n)) {   // (rounding: the GPU's kept)
					fprintf(stderr, "the 3D on the GPU: %zu of %d x %d pixels differ by rounding (%lld drawn on one only, %lld by more than %d, colours by %d at most): keeping the GPU\n",
							diff, bitmap.width(), bitmap.height(), dd.cover, dd.big, GPU_ROUNDING_COLOUR, dd.most);
					if (--m_gpu3d_verify == 0) { fprintf(stderr, "the 3D on the GPU: the game's pictures checked against the CPU's\n"); cpu_3d_let_go(); }
				} else if (diff) {   // (not the CPU's: the CPU's picture shown, and the CPU's from now on)
					memcpy(bitmap.data(), m_check_cpu.data(), n * 4);
					m_g3.failed++; m_g3.wrong++;
					m_gpu3d_verify = 0;
					fprintf(stderr, "the 3D on the GPU: its picture isn't the CPU's (%zu pixels differ, %lld drawn on one only, %lld by more than %d): the CPU's 3D from now on\n",
							diff, dd.cover, dd.big, GPU_ROUNDING_COLOUR);
				} else if (--m_gpu3d_verify == 0) {
					fprintf(stderr, "the 3D on the GPU: the game's pictures checked against the CPU's, pixel for pixel\n");
					cpu_3d_let_go();
				}
			}
		}
	}
	m_g3.gpu = ok;
	m_g3.gpu_ms = gms;
	m_g3.rec_ms = m_rec_ms;
	m_g3.polys = int(m_rec_polys.size());
	m_g3.ms = ms;
	m_rec_quads.clear();   // (the points' copies stay allocated)
}

// The GPU's pictures checked: the CPU's drawing buffers at the render scale let go (at 4x with 3x
// antialiasing, 110 MB each, kept for nothing while the GPU draws); made again if the CPU ever
// draws (a GPU error), as they're made when the size changes. (Tests checking every n-th picture
// keep them.)
void model1::cpu_3d_let_go()
{
	if (m_gpu3d_check > 0) return;
	const size_t bytes = m_check_cpu.bytes() + s_owner.capacity() * sizeof(int32_t);
	m_check_cpu = bitmap_rgb32();
	std::vector<int32_t>().swap(s_owner);
	fprintf(stderr, "the 3D on the GPU: the CPU's drawing buffers let go (%.1f MB; made again if it draws)\n", bytes / 1e6);
}

// Auto's measure (the host's Display > 3D renderer: Auto): a made-up picture the size of a fight's
// (a floor of large polygons, the backdrop's, two fighters' worth of small ones, their shadows)
// drawn unseen at the render scale by the CPU and by the GPU, `reps` times each; the median times
// (ms, the GPU's wall time: recorded, drawn and back). False: the GPU couldn't.
bool model1::bench3d(int reps, double &cpu_ms, double &gpu_ms, long long *differ)
{
	if (!m_gpu3d) return false;
	const int W = m_bitmap.width(), H = m_bitmap.height();
	bitmap_rgb32 scratch;   // (not kept: once at the start, the GPU's then or the CPU's into the frame)
	scratch.allocate(W, H);
	std::vector<point_t> pts;
	std::vector<quad_t> qs;
	uint32_t seed = 0x1234567;
	auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / float(1 << 24); };
	auto quad = [&](float x, float y, float w, float h, float skew, uint32_t col, uint32_t obj) {
		const float xs[4] = { x, x + w, x + w + skew, x + skew }, ys[4] = { y, y, y + h, y + h };
		for (int k = 0; k < 4; k++) {
			point_t p;
			p.fx = xs[k]; p.fy = ys[k];
			p.s.x = int(xs[k]); p.s.y = int(ys[k]);
			pts.push_back(p);
		}
		qs.push_back(quad_t(int(col), 0, nullptr, nullptr, nullptr, nullptr));
		qs.back().obj = obj;
	};
	// the backdrop's and the floor's, far to near (a stage's model)
	for (int i = 0; i < 60; i++) quad(rnd() * W, H * 0.2f + rnd() * H * 0.2f, W * (0.05f + 0.1f * rnd()), H * 0.1f * rnd() + 4, 0, (seed & 0xffffff) & 0x7f7f7f, 0x10000);
	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 8; c++) quad(-W * 0.2f + c * W * 0.18f, H * 0.4f + r * H * 0.075f, W * 0.18f, H * 0.075f, W * 0.02f * (c - 4), 0x405060 + r * 0x010101 + c, 0x10000);
	// the fighters' shadows, then the fighters (small polygons, about a thousand)
	for (int i = 0; i < 16; i++) quad(W * 0.3f + rnd() * W * 0.4f, H * 0.78f + rnd() * H * 0.05f, W * 0.03f, H * 0.02f, 0, 0x01000000 | 0x202020, 0x90000);
	for (int i = 0; i < 1000; i++) {
		const float cx = (i & 1) ? W * 0.4f : W * 0.6f;
		quad(cx + (rnd() - 0.5f) * W * 0.12f, H * 0.25f + rnd() * H * 0.55f, W * (0.004f + 0.012f * rnd()), H * (0.006f + 0.02f * rnd()), (rnd() - 0.5f) * 6, seed & 0x7f7f7f, 0x90000);
	}
	for (size_t i = 0; i < qs.size(); i++)
		for (int k = 0; k < 4; k++) qs[i].p[k] = &pts[i * 4 + k];
	view_t *view = m_view.get();
	const int sx1 = view->x1, sx2 = view->x2, sy1 = view->y1, sy2 = view->y2;
	const int mk1 = s_mark_y1, mk2 = s_mark_y2;
	view->x1 = 0; view->x2 = W - 1; view->y1 = 0; view->y2 = H - 1;
	auto setind = [&] { for (size_t i = 0; i < qs.size(); i++) m_quadind[i] = &qs[i]; };
	auto run_cpu = [&] {
		scratch.fill(KEY);
		setind();
		const uint64_t t0 = trace_ns();
		raster_quads(scratch, view, int(qs.size()));
		return (trace_ns() - t0) / 1e6;
	};
	auto run_gpu = [&]() -> double {
		scratch.fill(KEY);
		setind();
		const bool on = m_gpu3d_on;
		const uint64_t t0 = trace_ns();
		gpu3d_begin(scratch);
		record_quads(view, int(qs.size()));
		const uint64_t was = m_g3.failed;
		const int chk = m_gpu3d_check, ver = m_gpu3d_verify;
		m_gpu3d_check = m_gpu3d_verify = 0;
		gpu3d_end(scratch);
		m_gpu3d_check = chk; m_gpu3d_verify = ver;
		m_gpu3d_on = on;
		if (m_g3.gpu) m_g3.pictures--;
		return m_g3.failed != was || !m_g3.gpu ? -1.0 : (trace_ns() - t0) / 1e6;
	};
	std::vector<double> c, g;
	bool ok = run_gpu() >= 0;   // (its warm-up)
	for (int i = 0; i < reps && ok; i++) {
		c.push_back(run_cpu());
		const double t = run_gpu();
		if (t < 0) ok = false;
		g.push_back(t);
	}
	if (differ && ok) {   // (the picture each way, compared)
		run_cpu();
		std::vector<uint32_t> cpu(scratch.data(), scratch.data() + size_t(W) * H);
		ok = run_gpu() >= 0;
		m_bench_diff = gpu_compare(cpu.data(), scratch.data(), cpu.size());
		const long long k = gpu_test_diff(m_bench_diff.all, (long long)cpu.size()) - m_bench_diff.all;   // (tests: as drawn on one only)
		m_bench_diff.all += k; m_bench_diff.cover += k;
		*differ = m_bench_diff.all;
	}
	view->x1 = sx1; view->x2 = sx2; view->y1 = sy1; view->y2 = sy2;
	s_mark_y1 = mk1; s_mark_y2 = mk2;
	m_g3 = gpu3d_stats{ 0, 0, 0, false, 0, m_g3.failed, m_g3.cpu_fallback, m_g3.checked, m_g3.differ, m_g3.pictures, 0, m_g3.wrong };
	if (!ok) return false;
	std::sort(c.begin(), c.end()); std::sort(g.begin(), g.end());
	cpu_ms = c[c.size() / 2]; gpu_ms = g[g.size() / 2];
	return true;
}
