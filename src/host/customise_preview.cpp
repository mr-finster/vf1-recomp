// Game > Customize's preview (customise_preview.h)
#include "customise_preview.h"
#include "looks_model.h"
#include "customise_demo.h"
#include "../machine/parallel.h"

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

namespace customise_preview {

namespace {
using clk = std::chrono::steady_clock;
// (VF1's boards: work RAM 501138 the scene (7 the select, 9 a fight), 501285 the round's clock (900 as a round starts,
// counted down from its first move: vf1_netplay.h, model1.cpp's fight_cheats), 501160 the next fight's stage; the
// backup RAM's 40749c each player's cursor at the select (0x80 on for player 2's), 407483 their being in)
constexpr uint32_t SCENE = 0x1138, CLOCK = 0x1285, NEXT_STAGE = 0x1160, CURSOR = 0x749c, IN = 0x7483;
constexpr int SELECT = 7, FIGHT = 9, ROUND_START = 900;
constexpr int GAVE_UP = 900;          // (frames from the pick with no round: not this game's way)
constexpr double FRAME_HZ = 57.524;   // (the board's: model1.h)
constexpr float PI = 3.14159265f;
constexpr double STILL_REACH = 0.3;   // (the fighter further than this from their place at the round's start, VF4's units: the camera's taken again)
constexpr double MIDDLE = 0.85;       // (the point looked at: a fighter's whole body's middle, up from their floor, VF4's units)
constexpr int DEMO_REST = 50;         // (a demonstration's rest after its inputs, before it starts again)
// (a demonstration's view: a throw's from the fighter's left, a little in front, looking down a little; the box round
// what the fighters do (their models' places over its first run, the row's safe box meanwhile), these margins round it
// in VF4's units, all of it kept inside the picture's box)
constexpr double DEMO_SIDE_YAW = 160, DEMO_SIDE_PITCH = -12, DEMO_PITCH = -4;
constexpr double DEMO_SIDE_M = 0.3, DEMO_TOP_M = 0.35;
} // namespace

struct Preview::Impl
{
	Preview &p;
	explicit Impl(Preview &pp) : p(pp) {}
	std::unique_ptr<model1> board;
	std::thread th;
	mutable std::mutex m;
	std::condition_variable cv;
	bool quit = false, held = false;
	// asked for
	int want_fighter = 0, want_costume = 0, want_stage = 7;
	looks::Look want_look;
	uint64_t want_gen = 1, done_gen = 0;
	clk::time_point want_at = clk::now();
	// shown
	std::vector<uint32_t> pic, first, taken;
	int pw = 0, ph = 0, fw = 0, fh = 0;
	float pic_zoom = 1;   // (the newest picture's enlargement: view()'s, as it was drawn)
	bool pic_given = false;   // (the newest picture's buffer handed to the screen, picture(): given once)
	uint64_t pic_seq = 0, first_gen = 0;
	double change_ms = 0;
	int change_frames = 0;
	std::atomic<float> yaw{ 135 }, dist{ 2.8f }, side{ 0 }, down{ 0 }, want_aspect{ 0 };
	std::atomic<bool> hide_all{ false };
	uint64_t smooth_next = 0;   // (the board's thread: the frame number the next picture's frame starts at, no state loaded between)
	std::atomic<bool> smooth_on{ true };   // (Display > Smooth motion: a picture between the game's 30 lists a second)
	// (the picture's drawing, quality(): asked for under m, put on the board between its frames)
	struct Quality { int scale = 2, aa = 1; bool edge_aa = false, sky_filter = false, shadows = false;
	                 bool operator==(const Quality &) const = default; };
	Quality q_want, q_on;
	bool q_asked = false;
	std::atomic<int> q_drawn{ 0 };
	// (what a picture takes, picture_ms(): its frame, drawing and taking, eased over the pictures drawn as q_drawn says;
	// 0 till a few are)
	std::atomic<float> pic_ms{ 0 };
	double ms_eased = 0;
	int ms_n = 0;
	// (the part of the picture drawn, view(): asked for under m, put on the board between its frames)
	float v_want[3] = { 1, 0.5f, 0.5f }, v_on[3] = { 1, 0.5f, 0.5f };
	void view_now()
	{
		float v[3];
		{
			std::lock_guard<std::mutex> g(m);
			if (!memcmp(v_want, v_on, sizeof v_on)) return;
			memcpy(v, v_want, sizeof v);
		}
		memcpy(v_on, v, sizeof v);
		board->set_free_cam_crop(v[0], v[1], v[2]);
	}
	void quality_now()   // (the board's thread: the asked-for drawing put on, if it's another)
	{
		Quality q;
		{
			std::lock_guard<std::mutex> g(m);
			if (!q_asked || q_want == q_on) return;
			q = q_want;
		}
		board->set_render_scale(q.scale * q.aa);
		board->set_edge_aa(q.edge_aa);
		board->set_sky_filter(q.sky_filter);
		board->set_arcade_shadows(q.shadows);
		q_on = q;
		pic_ms = 0, ms_n = 0;   // (the time's another drawing's: before q_drawn says so)
		q_drawn = q.scale * q.aa;
	}
	// (the board's picture, averaged down by its antialiasing: aa x aa of its pixels to one)
	void take_picture(std::vector<uint32_t> &out, int &w, int &h)
	{
		const int k = std::max(1, q_on.aa), sw = board->frame_w(), sh = board->frame_h();
		const uint32_t *src = board->frame().data();
		w = sw / k, h = sh / k;
		out.resize(size_t(w) * size_t(h));
		uint32_t *dst = out.data();
		const int ow = w;
		// (on every core, the board's own pool: one thread's copy was a fifth of a 4x picture's time, its averaging half
		// of a 2x picture's with 2x antialiasing)
		if (k == 1) {
			parallel_rows(h, [&](int a, int b) { memcpy(dst + size_t(a) * size_t(ow), src + size_t(a) * size_t(sw), size_t(b - a) * size_t(ow) * 4); });
			return;
		}
		const uint32_t n = uint32_t(k * k);
		parallel_rows(h, [&](int ya, int yb) {
			for (int y = ya; y < yb; y++)
				for (int x = 0; x < ow; x++) {
					uint32_t r = 0, g = 0, b = 0;
					for (int j = 0; j < k; j++) {
						const uint32_t *row = src + size_t(y * k + j) * size_t(sw) + size_t(x * k);
						for (int i = 0; i < k; i++) r += row[i] >> 16 & 0xff, g += row[i] >> 8 & 0xff, b += row[i] & 0xff;
					}
					dst[size_t(y) * size_t(ow) + size_t(x)] = (r / n) << 16 | (g / n) << 8 | b / n;
				}
		});
	}
	std::vector<Preview::Step> demo_steps;   // (asked for: under m)
	bool demo_opponent = false;
	int demo_prelude = 0;
	uint8_t demo_other = 0;     // (the other's input held all through: a crouching other's)
	unsigned demo_expect = 0;   // (the move the fighter must come out with, checked unseen first: 0 none)
	std::atomic<int> demo_state{ 0 };   // (demo_status: 0 none asked, 1 checking, 2 shown, 3 not shown)
	float demo_safe[6] = {};
	uint64_t demo_gen = 0;
	std::atomic<bool> demo_on{ false }, demo_side{ false };   // (a demonstration running; side: a throw's, from the side, both fighters framed)
	double fwd[2] = { 0, 1 };   // (the camera keeps the fighter's forward as the round started)
	bool fwd_known = false;
	double still_at[3] = { 0, 0, 0 };   // (and the fighter's place as it started: looked at while no demonstration plays)
	// (a demonstration's framing: the box round the fighters' models seen this run and in the runs before (the world's,
	// lo and hi), the camera's point and distance eased toward the box's fit; snap: the first picture's taken at once)
	struct Box { double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }; bool any = false;
	             void add(const double *a, const double *b) { for (int j = 0; j < 3; j++) lo[j] = std::min(lo[j], a[j]), hi[j] = std::max(hi[j], b[j]); any = true; } };
	Box env_now, env_seen;
	bool measured = false;   // (env_seen the look's own, measured over a run; else the row's safe box)
	float told[6] = {};      // (tests: the last measured box, VF4's units; under m)
	clk::time_point demo_asked = clk::now();   // (tests: when the demonstration was asked for, under m; its first move logged)
	int first_move_logged = 1;
	bool told_any = false;
	std::atomic<bool> fast{ false };   // (tests: unpaced)
	std::atomic<bool> lock_on{ false };   // (a recording: in step with the host's pictures, ticks under m)
	uint64_t ticks_given = 0, ticks_used = 0;
	struct Measured { Box box; std::vector<uint8_t> start; };
	std::map<uint64_t, Measured> boxes;   // (each demonstration's measured box and start, for the look shown: a row come back to at once)
	std::vector<uint8_t> s_demo;   // (where a demonstration starts each run: the round's start, or after its prelude (a throw's walk in))
	double cam_at[3] = { 0, 0, 0 }, cam_r = 0;
	bool cam_snap = true;
	std::atomic<float> half_w{ 0.45f }, half_h{ 0.8f };
	int log_left = 0;         // (tests: the camera's numbers logged for a change's first pictures)
	std::vector<uint8_t> s_select, s_ready;
	int shown = 0;            // (the player shown: 0 costume A's, 1 B's)
	float units = 1;          // (VF1's world units in VF4's: half the fighters' distance apart as a round starts)
	bool units_known = false;

	uint8_t *work() { return board->work_ram().data(); }
	uint8_t *backup() { return board->nvram().data(); }
	int scene() { return work()[SCENE]; }
	int clock() { return int16_t(work()[CLOCK] | work()[CLOCK + 1] << 8); }
	void frames(int n, uint8_t in0 = 0xff, uint8_t in1 = 0xff, uint8_t in2 = 0xff)
	{
		for (int i = 0; i < n; i++) {
			board->m_inputs[0] = in0, board->m_inputs[1] = in1, board->m_inputs[2] = in2;
			board->run_frame();
		}
		board->m_inputs[0] = board->m_inputs[1] = board->m_inputs[2] = 0xff;
	}
	bool boot();
	void loop();
	// A demonstration's camera: the box round what's done in it (the fighter shown, a throw's both), with margins, its
	// middle looked at from the view's angle (the player's turn; a throw's from the side, higher), as near as keeps every
	// corner inside the picture's box (half_w, half_h round where across and down put it); eased there from the last
	void demo_aim(model1::free_cam_pose &pose, const model1::free_cam_scene &sc, double fx, double fz, double bx, double bz, double sd)
	{
		// (followed: the fighter's middle (a throw's, the two's), the floor's height; the box round their models' places
		// from there in the fighter's own frame (forward, up, their right), over the demonstration: framed the same however
		// far a move takes them, either side)
		const bool both = demo_side;
		if (!sc.have_pl[shown] || (both && !sc.have_pl[shown ^ 1])) return;
		double c[3] = { sc.pl[shown][0], 0, sc.pl[shown][2] };
		if (both) c[0] = (c[0] + sc.pl[shown ^ 1][0]) / 2, c[2] = (c[2] + sc.pl[shown ^ 1][2]) / 2;
		auto frame = [&](const double *w, double *q) {   // (a place in the world: the fighter's frame's)
			const double dx = w[0] - c[0], dz = w[2] - c[2];
			q[0] = dx * fx + dz * fz, q[1] = w[1], q[2] = dx * bx + dz * bz;
		};
		auto world = [&](const double *q, double *w) {
			w[0] = c[0] + q[0] * fx + q[2] * bx, w[1] = q[1], w[2] = c[2] + q[0] * fz + q[2] * bz;
		};
		for (int k = 0; k < 2; k++)
			if (k == shown || both)
				for (int n = 0; n < 8; n++) {   // (their box's corners)
					const double wc[3] = { n & 1 ? sc.pl_max[k][0] : sc.pl_min[k][0], n & 2 ? sc.pl_max[k][1] : sc.pl_min[k][1], n & 4 ? sc.pl_max[k][2] : sc.pl_min[k][2] };
					double q[3];
					frame(wc, q);
					env_now.add(q, q);
				}
		Box box = env_seen;   // (the measured box; till it is, the row's safe one)
		box.add(env_now.lo, env_now.hi);
		for (int j : { 0, 2 }) box.lo[j] -= DEMO_SIDE_M * units, box.hi[j] += DEMO_SIDE_M * units;
		box.lo[1] = std::min(box.lo[1], 0.0);
		box.hi[1] += DEMO_TOP_M * units;
		const double mid[3] = { (box.lo[0] + box.hi[0]) / 2, (box.lo[1] + box.hi[1]) / 2, (box.lo[2] + box.hi[2]) / 2 };
		double P[3];
		world(mid, P);
		double corner[8][3];
		for (int n = 0; n < 8; n++) {
			const double q[3] = { n & 1 ? box.hi[0] : box.lo[0], n & 2 ? box.hi[1] : box.lo[1], n & 4 ? box.hi[2] : box.lo[2] };
			world(q, corner[n]);
		}
		const double a = (both ? DEMO_SIDE_YAW : yaw.load()) * PI / 180, p = (both ? DEMO_SIDE_PITCH : DEMO_PITCH) * PI / 180;
		const double vx = -(std::sin(a) * fx + std::cos(a) * bx), vz = -(std::sin(a) * fz + std::cos(a) * bz);   // (the look, level)
		const double f[3] = { vx * std::cos(p), std::sin(p), vz * std::cos(p) }, rt[3] = { sd * vz, 0, -sd * vx }, up[3] = { -vx * std::sin(p), std::cos(p), -vz * std::sin(p) };
		const double zx = board->free_cam_zoom(0), zy = board->free_cam_zoom(1);
		if (zx <= 0 || zy <= 0) return;
		const double ax = board->free_cam_axis(0), ay = board->free_cam_axis(1);
		const double tx = side.load() * board->arcade_width() / 2.0, ty = down.load() * model1::SCREEN_H / 2.0;
		const double HX = half_w.load() * board->arcade_width() / 2.0, HY = half_h.load() * model1::SCREEN_H / 2.0;
		auto eye_of = [&](const double *at, double r, double *e) {
			const double sx = (ax - tx) * r / zx, sy = (ay - ty) * r / zy;
			for (int j = 0; j < 3; j++) e[j] = at[j] - r * f[j] + rt[j] * sx - up[j] * sy;
		};
		auto fits = [&](double r) {
			double e[3];
			eye_of(P, r, e);
			for (const double *X : corner) {
				const double d[3] = { X[0] - e[0], X[1] - e[1], X[2] - e[2] };
				const double zf = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
				if (zf < 0.2 * units) return false;
				const double px = ax + zx * (d[0] * rt[0] + d[2] * rt[2]) / zf, py = ay - zy * (d[0] * up[0] + d[1] * up[1] + d[2] * up[2]) / zf;
				if (std::fabs(px - tx) > HX || std::fabs(py - ty) > HY) return false;
			}
			return true;
		};
		double lo = 1.0 * units, hi = 14.0 * units;
		for (int i = 0; i < 28; i++) { const double m = (lo + hi) / 2; (fits(m) ? hi : lo) = m; }
		const double r = hi;
		if (cam_snap) { for (int j = 0; j < 3; j++) cam_at[j] = P[j]; cam_r = r; cam_snap = false; }
		else {
			for (int j = 0; j < 3; j++) cam_at[j] += (P[j] - cam_at[j]) * 0.4;   // (following them, a little smoothed)
			cam_r += (r - cam_r) * (r > cam_r ? 0.35 : 0.1);   // (out quickly; in over about half a second: the safe box to the measured)
		}
		double e[3];
		eye_of(cam_at, cam_r, e);
		for (int j = 0; j < 3; j++) pose.pos[j] = e[j];
		pose.yaw = std::atan2(vx, vz);
		pose.pitch = p;
		if (log_left > 0 && getenv("VF_TEST_LOG")) {
			log_left--;
			fprintf(stderr, "(test) preview demo: box %.2f..%.2f %.2f..%.2f %.2f..%.2f (%s), distance %.2f, the box %.2f x %.2f\n", box.lo[0], box.hi[0], box.lo[1], box.hi[1],
			        box.lo[2], box.hi[2], measured ? "measured" : "safe", r / units, half_w.load(), half_h.load());
		}
	}
	// the free camera's pose each picture, round the player shown (the game's own camera's sweep left out)
	void aim(model1::free_cam_pose &pose, const model1::free_cam_scene &sc)
	{
		const int a_pl = shown, b_pl = shown ^ 1;
		if (!sc.have_pl[a_pl] || !sc.have_pl[b_pl]) return;
		const double *at = sc.pl[a_pl], *other = sc.pl[b_pl];
		double fx = other[0] - at[0], fz = other[2] - at[2];
		const double apart = std::sqrt(fx * fx + fz * fz);
		// (the forward and the place looked at as the round started, kept: the models' middles sway with the stance's
		// breathing, each picture's, and the camera went with them, the stage behind it moving to and fro (the owner); VF4's
		// looks at the fighter's own place, which stands still. Taken again if the fighter's moved off it)
		const double off = std::sqrt((at[0] - still_at[0]) * (at[0] - still_at[0]) + (at[2] - still_at[2]) * (at[2] - still_at[2]));
		if (fwd_known && (demo_on || off < STILL_REACH * units)) fx = fwd[0], fz = fwd[1];   // (a demonstration's: the forward it began with, the two close or crossed)
		else {
			if (apart < 1e-3) return;
			fx /= apart, fz /= apart;
			fwd[0] = fx, fwd[1] = fz, fwd_known = true;
			still_at[0] = at[0], still_at[1] = at[1], still_at[2] = at[2];
		}
		if (!units_known) { units = float(apart / 2); units_known = true; }   // (VF4's fighters start 2 apart)
		if (!demo_on) at = still_at;
		// The fighter's own frame, measured: forward toward the other (every fighter faces them at a round's start), and
		// beside it their right as the picture shows it ((fz, -fx) in the stage's world; the other way if the game drew
		// that world mirrored, its axes left-handed: free_cam_mirrored, never so on its eight stages). VF1's fighters
		// stand the other way round from VF4's, on either side of the stage (player 2 not mirrored): their chest turned
		// to their left, so the arcade's camera shows player 1's back and player 2's chest. VF4's yaw is from their
		// left (0), in front (90), their right (180); VF1's the mirror of it, from their right (0), so its 135 shows
		// what VF4's does: the face and the chest, three-quarters from the front
		const double sd = board->free_cam_mirrored() ? -1 : 1, bx = fz * sd, bz = -fx * sd;
		if (demo_on) { demo_aim(pose, sc, fx, fz, bx, bz, sd); return; }
		const double a = yaw.load() * PI / 180, r = dist.load() * units;
		const double ex = r * (std::sin(a) * fx + std::cos(a) * bx), ez = r * (std::sin(a) * fz + std::cos(a) * bz);
		const double vx = -ex / r, vz = -ez / r;      // (the look, level: the eye at the height it looks at)
		const double rx = sd * vz, rz = -sd * vx;     // (the picture's right in the world: free_cam_move's)
		// Where they're put: the point looked at, their whole body's middle (their floor 0 in the stage's world, their
		// head's top about 1.7 above: VF4's 1 above the floor is lower in VF1's smaller frame), placed where the screen
		// wants it (across, down) as a lens is shifted: eye and point moved together across the picture and up or down,
		// by where the game's axis falls on its screen (VF1's fight isn't drawn round the screen's middle) and where the
		// fighter's wanted, in arcade pixels, at the fighter's distance
		const double mid = MIDDLE * units;
		const double zx = board->free_cam_zoom(0), zy = board->free_cam_zoom(1);
		const double tx = side.load() * board->arcade_width() / 2.0, ty = down.load() * model1::SCREEN_H / 2.0;
		const double s = zx > 0 ? (board->free_cam_axis(0) - tx) * r / zx : 0;
		const double eye_y = mid - (zy > 0 ? (board->free_cam_axis(1) - ty) * r / zy : 0);
		pose.pos[0] = at[0] + ex + s * rx;
		pose.pos[1] = eye_y;
		pose.pos[2] = at[2] + ez + s * rz;
		pose.yaw = std::atan2(vx, vz);
		pose.pitch = 0;
		if (log_left > 0 && getenv("VF_TEST_LOG")) {
			log_left--;
			fprintf(stderr, "(test) preview: apart %.3f, middle %.3f %.3f %.3f, models from %.3f to %.3f up, the game's zoom %.1f %.1f, the axis %.1f %.1f px off the middle%s; camera yaw %.0f distance %.2f, the fighter at %.2f %.2f\n",
			        apart, at[0], at[1], at[2], sc.pl_lo[a_pl], sc.pl_hi[a_pl], board->free_cam_game_zoom(0), board->free_cam_game_zoom(1),
			        board->free_cam_axis(0), board->free_cam_axis(1), sd < 0 ? ", mirrored" : "", yaw.load(), dist.load(), side.load(), down.load());
		}
	}
};

Preview::Preview() : d(std::make_unique<Impl>(*this)) {}

Preview::~Preview()
{
	{
		std::lock_guard<std::mutex> g(d->m);
		d->quit = true;
	}
	d->cv.notify_all();
	if (d->th.joinable()) d->th.join();
}

// The board started as a match's would be (free play, the FREE PLAY notices hidden, Random fighter's machinery on: its
// code patches, the interpreter's to run), booted unseen, then both players in to the select, and a save there
bool Preview::Impl::boot()
{
	model1 &b = *board;
	b.hide_free_play_text();
	b.set_strands_moved(true);
	b.set_random_seed(1);
	b.set_random_player(0, "");
	b.set_random_player(1, "");
	b.set_random_fighter(true, true, false);
	b.set_smooth(false);   // (till the loop: the boot's frames drawn or not as they are)
	b.set_render_scale(p.scale);
	q_on.scale = p.scale, q_drawn = p.scale;
	b.set_aspect(p.aspect);
	b.set_hud_hidden(true);
	b.set_free_cam_view(std::tan(22.5f * PI / 180));   // (VF4's preview's view: 45 degrees tall)
	b.set_free_cam_relight(true);   // (lit as the match lights what its camera sees: the colours as they are in a fight)
	b.m_fc_pilot = [this](model1::free_cam_pose &pose, const model1::free_cam_scene &sc) { aim(pose, sc); };
	// (the screen closed meanwhile, the game quitting: the boot given up at once, not after its 1,800 frames; checked
	// between frames, the frames run outside the lock, so the screen's picture() and want() never wait on them)
	auto quitting = [this] { std::lock_guard<std::mutex> g(m); return quit; };
	for (int pass = 0; pass < 2; pass++) {
		b.reset();
		std::fill_n(&b.work_ram()[0x17f0], 4, 0);
		b.set_drawing(false);
		for (int i = 0; i < 900 && !b.past_boot(); i++) {
			if (i % 30 == 0 && quitting()) return false;
			b.run_frame();
		}
		if (!b.force_free_play()) break;
	}
	if (quitting()) return false;
	// (both in, so neither is the computer's: no one moves once the round's begun)
	frames(60);
	frames(5, uint8_t(~0x10));
	frames(8);
	frames(5, uint8_t(~0x20));
	for (int i = 0; i < 600 && !(scene() == SELECT && (backup()[IN] & 0x08) && (backup()[IN + 0x80] & 0x08)); i++) {
		if (quitting()) return false;
		frames(1);
	}
	if (scene() != SELECT) return false;
	frames(30);
	b.save_state(s_select);
	return true;
}

void Preview::open(model1::regions regions)
{
	state_ = State::booting;
	auto r = std::make_shared<model1::regions>(std::move(regions));
	d->th = std::thread([this, r] {
		Impl &x = *d;
		x.board = std::make_unique<model1>(std::move(*r));
		if (!x.boot()) {
			bool quit_asked;
			{ std::lock_guard<std::mutex> g(x.m); quit_asked = x.quit; }
			if (!quit_asked) fprintf(stderr, "customize: no preview (the board didn't reach the select)\n");
			state_ = State::failed;
			return;
		}
		x.loop();
	});
}

uint64_t Preview::want(int fighter, int costume, const looks::Look &look)
{
	uint64_t gen;
	{
		std::lock_guard<std::mutex> g(d->m);
		if (fighter == d->want_fighter && costume == d->want_costume && look == d->want_look && d->done_gen) return d->want_gen;
		d->want_fighter = fighter;
		d->want_costume = costume;
		d->want_look = look;
		d->want_at = clk::now();
		gen = ++d->want_gen;
	}
	d->cv.notify_all();
	return gen;
}

uint64_t Preview::stage(int number)
{
	uint64_t gen;
	{
		std::lock_guard<std::mutex> g(d->m);
		if (number == d->want_stage) return d->want_gen;
		d->want_stage = number;
		d->want_at = clk::now();
		gen = ++d->want_gen;
	}
	d->cv.notify_all();
	return gen;
}

void Preview::camera(float yaw, float distance, float) { d->yaw = yaw; d->dist = distance; }
void Preview::across(float x, float down, float half_w, float half_h)
{
	d->side = x, d->down = down;
	if (half_w > 0) d->half_w = half_w;
	if (half_h > 0) d->half_h = half_h;
}
void Preview::shape(float aspect) { d->want_aspect = aspect; }
void Preview::quality(int scale, int aa, bool edge_aa, bool sky_filter, bool arcade_shadows)
{
	std::lock_guard<std::mutex> g(d->m);
	d->q_want = { std::clamp(scale, 1, 8), std::clamp(aa, 1, 8), edge_aa, sky_filter, arcade_shadows };
	d->q_asked = true;
}
void Preview::view(float zoom, float u, float v)
{
	if (!std::isfinite(zoom) || !std::isfinite(u) || !std::isfinite(v)) return;   // (a window of no size, minimised: 0 / 0)
	std::lock_guard<std::mutex> g(d->m);
	d->v_want[0] = std::max(1.0f, zoom), d->v_want[1] = u, d->v_want[2] = v;
}
int Preview::drawn_scale() const { return d->q_drawn.load(); }
void Preview::smooth(bool on) { d->smooth_on = on; }
double Preview::picture_ms() const { return d->pic_ms.load(); }
void Preview::hide_both(bool on) { d->hide_all = on; }
void Preview::unpaced(bool on) { d->fast = on; }
void Preview::lockstep(bool on) { d->lock_on = on; d->cv.notify_all(); }
uint64_t Preview::latest_seq() const { std::lock_guard<std::mutex> g(d->m); return d->pic_seq; }
void Preview::tick()
{
	{
		std::lock_guard<std::mutex> g(d->m);
		d->ticks_given = std::max(d->ticks_given, d->ticks_used) + 1;
	}
	d->cv.notify_all();
}

bool Preview::demo_measured(float out[6])
{
	std::lock_guard<std::mutex> g(d->m);
	if (!d->told_any) return false;
	for (int j = 0; j < 6; j++) out[j] = d->told[j];
	return true;
}

void Preview::demo(const std::vector<Step> &steps, bool opponent, int prelude, const float *safe, uint8_t other, unsigned expect)
{
	std::lock_guard<std::mutex> g(d->m);
	const bool same = steps.size() == d->demo_steps.size() && opponent == d->demo_opponent && prelude == d->demo_prelude && other == d->demo_other &&
	                  expect == d->demo_expect &&
	                  std::equal(steps.begin(), steps.end(), d->demo_steps.begin(), [](const Step &a, const Step &b) { return a.in == b.in && a.frames == b.frames; });
	if (same) return;
	d->demo_steps = steps;
	d->demo_opponent = opponent;
	d->demo_prelude = prelude;
	d->demo_other = other;
	d->demo_expect = expect;
	d->demo_state = steps.empty() ? 0 : expect ? 1 : 2;
	d->told_any = false;
	d->demo_asked = clk::now();
	for (int j = 0; j < 6; j++) d->demo_safe[j] = safe ? safe[j] : (j < 3 ? -1.5f : 1.5f) + (j == 1 ? 1.5f : j == 4 ? 1.2f : 0.0f);
	d->demo_gen++;
}

int Preview::demo_status() const { return d->demo_state.load(); }

void Preview::hold(bool on)
{
	{
		std::lock_guard<std::mutex> g(d->m);
		if (d->held == on) return;
		d->held = on;
	}
	d->cv.notify_all();
}

bool Preview::picture(std::vector<uint32_t> &px, int &w, int &h, uint64_t &seq, float *zoom)
{
	std::lock_guard<std::mutex> g(d->m);
	if (d->pic_seq == seq || d->pic.empty() || d->pic_given) return false;
	if (zoom) *zoom = d->pic_zoom;
	// (the buffers changed over, none copied: the caller's last one goes round to the board's thread for its next
	// picture. A copy here was 32 MB a picture at the largest size, on the screen's thread, the board's waiting on it)
	px.swap(d->pic);
	d->pic_given = true;
	w = d->pw;
	h = d->ph;
	seq = d->pic_seq;
	return true;
}

bool Preview::first_picture_of(uint64_t gen, std::vector<uint32_t> &px, int &w, int &h)
{
	std::lock_guard<std::mutex> g(d->m);
	if (d->first_gen != gen || d->want_gen != gen || d->first.empty()) return false;
	px = d->first;
	w = d->fw;
	h = d->fh;
	return true;
}

double Preview::last_change_ms() const { std::lock_guard<std::mutex> g(d->m); return d->change_ms; }
int Preview::last_change_frames() const { std::lock_guard<std::mutex> g(d->m); return d->change_frames; }

void Preview::Impl::loop()
{
	model1 &b = *board;
	int ready_fighter = -1, ready_costume = -1, ready_stage = -1;   // (what the Ready save, s_ready, was made for)
	looks::Look ready_look;
	static const bool verify = getenv("VF_PREVIEW_VERIFY") != nullptr, no_fast = getenv("VF_PREVIEW_NO_FAST") != nullptr;
	// (a new look for the fighter, costume and stage the Ready save holds: put on there, through the pick's own path
	// (the player's Akira record made again by custom_akira_record, Random fighter's, the strands' and specials' lists
	// after it), no replay from the select)
	auto put_on_ready = [&](const std::array<model1::Look, model1::SELECT_FIGHTERS> &built) {
		if (!b.load_state(s_ready.data(), s_ready.size())) return false;
		b.set_custom_looks(shown, built);
		return b.custom_look_at_ready(shown);
	};
	for (;;) {
		int fighter, costume, stage;
		looks::Look look;
		uint64_t gen;
		{
			std::unique_lock<std::mutex> g(m);
			cv.wait(g, [&] { return quit || want_gen != done_gen; });
			if (quit) return;
			fighter = std::clamp(want_fighter, 0, looks::FIGHTERS - 1);
			costume = want_costume & 1;
			stage = std::clamp(want_stage, 0, 7);
			look = want_look;
			gen = done_gen = want_gen;
		}
		p.state_ = State::loading;
		b.set_free_cam(false);
		b.m_hide_pl = -1;
		b.set_drawing(false);
		const int other = costume ^ 1, other_fighter = fighter == 7 ? 6 : 7;
		std::array<looks::Look, looks::FIGHTERS> worn{};
		worn[size_t(fighter)] = look;
		auto built = looks::to_model(worn);
		built[size_t(fighter)] = looks::to_model(look, fighter);
		built[size_t(fighter)].custom = true;   // (as made too: the fighter made in Akira's record, one way for every look)
		// From the select's save: the look put on the player shown (player 1 for costume A, player 2 for B: VF1 gives
		// each side its own), made at their pick by the game's own way (as a match: the fighter picked wears their
		// look, built in their Akira record); the other player picks someone else; the stage the one asked for; then
		// unseen and as fast as it goes to the round's start. -1: asked for something else meanwhile, 0 failed
		auto replay = [&]() -> int {
			if (!b.load_state(s_select.data(), s_select.size())) return 0;
			shown = costume;
			b.set_custom_looks(shown, built);
			b.set_custom_looks(other, looks::to_model(std::array<looks::Look, looks::FIGHTERS>{}));
			work()[NEXT_STAGE] = uint8_t(stage);
			backup()[CURSOR + 0x80 * shown] = uint8_t(fighter);
			backup()[CURSOR + 0x80 * other] = uint8_t(other_fighter);
			frames(2);
			frames(5, 0xff, uint8_t(~0x01), uint8_t(~0x01));   // (P: both pick)
			int n = 7;
			while (!(scene() == FIGHT && clock() == ROUND_START) && n < GAVE_UP) {
				{
					std::lock_guard<std::mutex> g(m);
					if (quit || want_gen != gen) return -1;
				}
				frames(1);
				n++;
			}
			return n >= GAVE_UP ? 0 : n;
		};
		const auto t_load = clk::now();
		int ran = 0;
		// (at the Ready save: the same fighter, costume and stage, and the same head and stance (the frame the animation's
		// made for: its loading sets the skeleton up, the head's neck and strands too), the same throws and specials (their
		// special commands' list is the round's own from its start: put on at the Ready save, a throw or special of the
		// list before didn't come out (previewtest VF_MOVE_CHECK=borrow); else the replay)
		const bool fast_path = !no_fast && !s_ready.empty() && fighter == ready_fighter && costume == ready_costume && stage == ready_stage
		                       && look.head == ready_look.head
		                       && looks::row_fighter(look, fighter, looks::R_STANCE) == looks::row_fighter(ready_look, fighter, looks::R_STANCE)
		                       && looks::row_fighter(look, fighter, looks::R_THROWS) == looks::row_fighter(ready_look, fighter, looks::R_THROWS)
		                       && looks::row_fighter(look, fighter, looks::R_SPECIALS) == looks::row_fighter(ready_look, fighter, looks::R_SPECIALS)
		                       && look.slot == ready_look.slot   // (the same Moves slots: a slot's commands and special commands come out only replayed)
		                       && put_on_ready(built);
		if (!fast_path) {
			ran = replay();
			{
				std::lock_guard<std::mutex> g(m);
				if (quit) return;
			}
			if (ran < 0) continue;
			if (ran == 0) { p.state_ = State::failed; ready_fighter = -1; continue; }
		}
		b.save_state(s_ready);
		ready_fighter = fighter, ready_costume = costume, ready_stage = stage, ready_look = look;
		if (getenv("VF_TEST_LOG"))
			fprintf(stderr, "(test) preview: the look put on %s in %.1f ms (player %d)\n", fast_path ? "at the Ready save" : "by a replay from the select",
			        std::chrono::duration<double, std::milli>(clk::now() - t_load).count(), shown + 1);
		if (verify && fast_path) {   // (tests: the replay's Ready save beside it, byte for byte)
			std::vector<uint8_t> fast_s, full_s;
			std::vector<m1::StateSection> sec;
			b.save_state(fast_s, &sec);
			const int n = replay();
			if (n > 0) {
				b.save_state(full_s);
				size_t diff = 0;
				std::map<std::string, std::pair<size_t, size_t>> where;   // (section: count, first offset in it)
				for (size_t i = model1::STATE_HEADER; i < std::min(fast_s.size(), full_s.size()); i++)
					if (fast_s[i] != full_s[i]) {
						diff++;
						size_t si = 0;
						for (size_t k = 0; k < sec.size(); k++) if (sec[k].offset <= i) si = k;
						auto &w = where[sec.empty() ? std::string("?") : std::string(sec[si].name)];
						if (!w.first) w.second = i - (sec.empty() ? 0 : sec[si].offset);
						w.first++;
						if (diff <= 24) fprintf(stderr, "(test)   at %s+%zx: %02x put on, %02x replayed\n", sec.empty() ? "?" : sec[si].name, i - (sec.empty() ? 0 : sec[si].offset), fast_s[i], full_s[i]);
					}
				fprintf(stderr, "(test) preview verify: the Ready save put on %s the replay's (%zu and %zu bytes, %zu differ)\n",
				        diff == 0 && fast_s.size() == full_s.size() ? "is" : "is NOT", fast_s.size(), full_s.size(), diff);
				for (const auto &[name, w] : where) fprintf(stderr, "(test)   %s: %zu bytes, the first at +%zx\n", name.c_str(), w.first, w.second);
				// (then both run on the same: idle, a kick, P+G, idle; the frames whose states differ said)
				auto run_hashes = [&](const std::vector<uint8_t> &from) {
					std::vector<uint64_t> hs;
					b.load_state(from.data(), from.size());
					std::vector<uint8_t> st;
					for (int t = 0; t < 120; t++) {
						const uint8_t in = t >= 3 && t < 8 ? uint8_t(customise_demo::K) : t >= 60 && t < 65 ? uint8_t(customise_demo::P | customise_demo::G) : 0;
						frames(1, 0xff, shown == 0 ? uint8_t(~in) : 0xff, shown == 1 ? uint8_t(~in) : 0xff);
						b.save_state(st);
						hs.push_back(m1::state_hash(st.data() + model1::STATE_HEADER, st.size() - model1::STATE_HEADER));
					}
					return hs;
				};
				const auto ha = run_hashes(fast_s), hb = run_hashes(full_s);
				int first_same = -1, differ_after = 0;
				for (size_t t = 0; t < ha.size(); t++) {
					if (ha[t] == hb[t] && first_same < 0) first_same = int(t);
					if (ha[t] != hb[t] && first_same >= 0) differ_after++;
				}
				fprintf(stderr, "(test) preview verify: run on, the states the same from frame %d of 120 (%d frames differing after)\n", first_same, differ_after);
			}
			b.load_state(s_ready.data(), s_ready.size());
		}
		fwd_known = false;
		boxes.clear();
		env_now = env_seen = Box{};
		cam_snap = true;
		// The showroom: the round held at its start (its clock kept from running: neither moves), drawn through the
		// preview's own camera, the other fighter and its shadow not, the HUD off; over and over till something changes
		b.set_drawing(true);
		b.set_free_cam(true);
		log_left = 3;
		b.m_hide_pl = other;
		int shown_frames = 0;
		auto next = clk::now();
		// (a demonstration: from the round's start, the inputs, a rest, again; its own generation, so a new one starts over)
		std::vector<Preview::Step> steps;
		bool opponent = false;
		int prelude = 0;
		uint8_t other_in = 0;
		unsigned expect = 0;
		std::map<uint64_t, bool> checked;   // (each move's demonstration checked once for this look: it came out or not)
		uint64_t demo_seen = 0;
		bool measure = false;
		clk::time_point demo_shown_at = clk::now();
		int demo_t = 0, demo_len = 0;
		for (;;) {
			{
				std::unique_lock<std::mutex> g(m);
				if (held) {
					cv.wait(g, [&] { return quit || !held || want_gen != gen; });
					next = clk::now();
				}
				if (quit) return;
				if (want_gen != gen) break;
			}
			{
				std::lock_guard<std::mutex> g(m);
				if (demo_gen != demo_seen) {
					demo_seen = demo_gen;
					const bool was = !steps.empty();
					steps = demo_steps;
					opponent = demo_opponent;
					prelude = demo_prelude;
					other_in = demo_other;
					expect = demo_expect;
					demo_len = 0;
					for (const Preview::Step &st : steps) demo_len += st.frames;
					if (!steps.empty()) demo_len += DEMO_REST;
					demo_t = 0;
					if (!steps.empty() && expect) {   // (a move of a list: its first run unseen, as fast as it goes; shown only if it came out)
						// (and the look shown: a move tried on by its Moves slot is the look's, checked again on each look)
						uint64_t key = uint64_t(expect) * 0x9e3779b97f4a7c15ull ^ uint64_t(other_in) << 40 ^ uint64_t(prelude) << 20 ^ uint64_t(gen) * 0xd6e8feb86659fd93ull;
						for (const Preview::Step &st : steps) key = (key ^ (uint64_t(st.in) << 16 | uint64_t(st.frames))) * 1099511628211ull;
						auto c = checked.find(key);
						if (c == checked.end()) {
							b.load_state(s_ready.data(), s_ready.size());
							b.set_drawing(false);
							bool out = false;
							for (int t = 0, at = 0; t < demo_len && !out; t++) {
								uint8_t in = 0;
								at = t;
								for (const Preview::Step &st : steps) { if (at < st.frames) { in = st.in; break; } at -= st.frames; }
								if (shown == 1 && (in & 0xc0) && (in & 0xc0) != 0xc0) in ^= 0xc0;
								frames(1, 0xff, shown == 0 ? uint8_t(~in) : uint8_t(~other_in), shown == 1 ? uint8_t(~in) : uint8_t(~other_in));
								const uint32_t o = 0x6c8 + 0x1800 * uint32_t(shown);
								out = unsigned(backup()[o] | backup()[o + 1] << 8) == expect;
							}
							b.set_drawing(true);
							c = checked.emplace(key, out).first;
							if (getenv("VF_TEST_LOG")) fprintf(stderr, "(test) preview demo: move %03x checked unseen: %s\n", expect, out ? "it came out" : "it didn't: not shown");
						}
						demo_state = c->second ? 2 : 3;
						if (!c->second) steps.clear(), demo_len = 0;
					}
					if (was || !steps.empty()) b.load_state(s_ready.data(), s_ready.size()), fwd_known = false;   // (from the round's start, or back to it)
					env_now = env_seen = Box{};
					cam_snap = true;
					measure = !steps.empty();
				}
			}
			auto input_at = [&](int t) {   // (the demonstration's input at its frame t, the shown player's way round)
				uint8_t in = 0;
				for (int i = 0; i < int(steps.size()); t -= steps[size_t(i)].frames, i++)
					if (t < steps[size_t(i)].frames) { in = steps[size_t(i)].in; break; }
				if (shown == 1 && (in & 0xc0) && (in & 0xc0) != 0xc0) in ^= 0xc0;   // (player 2 faces the other way)
				return in;
			};
			uint64_t demo_key = 1469598103934665603ull;   // (the demonstration's: its steps, whether both are drawn)
			for (const Preview::Step &st : steps) demo_key = (demo_key ^ (uint64_t(st.in) << 16 | uint64_t(st.frames))) * 1099511628211ull;
			demo_key ^= uint64_t(opponent) | uint64_t(prelude) << 1;
			if (measure) {   // (a new demonstration: shown at once, framed by its row's safe box till its first run's measured)
				measure = false;
				if (boxes.count(demo_key)) {   // (come back to: its box and start as measured)
					env_seen = boxes[demo_key].box;
					s_demo = boxes[demo_key].start;
					b.load_state(s_demo.data(), s_demo.size());
					demo_t = prelude;
					measured = true;
				} else {
					env_seen = Box{};
					const double lo[3] = { demo_safe[0] * units, demo_safe[1] * units, demo_safe[2] * units }, hi[3] = { demo_safe[3] * units, demo_safe[4] * units, demo_safe[5] * units };
					env_seen.add(lo, hi);
					s_demo.clear();
					measured = false;
					if (prelude > 0) {   // (its set-up (a walk in, the other knocked down or turned) run unseen: the move shown from its start)
						b.set_drawing(false);
						for (int t = 0; t < prelude; t++) {
							work()[CLOCK] = uint8_t(ROUND_START & 0xff);
							work()[CLOCK + 1] = uint8_t(ROUND_START >> 8);
							const uint8_t pin = input_at(t);
							frames(1, 0xff, shown == 0 ? uint8_t(~pin) : uint8_t(~other_in), shown == 1 ? uint8_t(~pin) : uint8_t(~other_in));
						}
						b.set_drawing(true);
						b.save_state(s_demo);
						demo_t = prelude;
						fwd_known = false;
					}
				}
				env_now = Box{};
				cam_snap = true;
				demo_shown_at = clk::now();
				first_move_logged = -1;
				std::lock_guard<std::mutex> g(m);
				told_any = false;
			}
			if (!steps.empty() && prelude && demo_t == prelude && s_demo.empty()) {   // (the first run past its walk in: each run after from here)
				b.save_state(s_demo);
				env_now = Box{};
			}
			if (!steps.empty() && demo_t >= demo_len) {
				const bool from_prelude = !s_demo.empty() && prelude;
				b.load_state(from_prelude ? s_demo.data() : s_ready.data(), from_prelude ? s_demo.size() : s_ready.size());
				demo_t = from_prelude ? prelude : 0;
				fwd_known = false;
				if (env_now.any) {   // (the run's box: the next runs framed by it, the camera easing in from the safe one)
					if (!measured) env_seen = env_now, measured = true;
					else env_seen.add(env_now.lo, env_now.hi);
					boxes[demo_key] = { env_seen, s_demo.empty() ? s_ready : s_demo };
					{
						std::lock_guard<std::mutex> g(m);
						for (int j = 0; j < 3; j++) told[j] = float(env_seen.lo[j] / units), told[3 + j] = float(env_seen.hi[j] / units);
						told_any = true;
					}
					if (getenv("VF_TEST_LOG"))
						fprintf(stderr, "(test) preview demo measured after %.0f ms: %.2f..%.2f %.2f..%.2f %.2f..%.2f (VF4 units, forward up right)\n",
						        std::chrono::duration<double, std::milli>(clk::now() - demo_shown_at).count(), env_seen.lo[0] / units, env_seen.hi[0] / units,
						        env_seen.lo[1] / units, env_seen.hi[1] / units, env_seen.lo[2] / units, env_seen.hi[2] / units);
				}
				env_now = Box{};
			}
			demo_on = !steps.empty();
			demo_side = !steps.empty() && opponent;
			if (scene() != FIGHT) b.load_state(s_ready.data(), s_ready.size());   // (should the round go on after all)
			if (const float wa = want_aspect.load(); wa > 0 && std::fabs(wa - b.aspect()) > 0.001f) b.set_aspect(wa);   // (the window's shape changed)
			quality_now();   // (the match's drawing, the size it's shown at: changed)
			view_now();      // (the part of the picture drawn: changed)
			b.m_hide_pl = steps.empty() || !opponent || hide_all ? other | (hide_all ? 2 : 0) : -1;   // (a throw's: both drawn)
			work()[CLOCK] = uint8_t(ROUND_START & 0xff);
			work()[CLOCK + 1] = uint8_t(ROUND_START >> 8);
			const uint8_t in = steps.empty() ? 0 : input_at(demo_t);
			if (static const bool tl = getenv("VF_TEST_LOG") != nullptr; tl && !steps.empty()) {   // (tests: how soon the fighter's first move shows)
				const uint32_t o = 0x6c8 + 0x1800 * uint32_t(shown);
				const int mv = backup()[o] | backup()[o + 1] << 8;
				static int stance = -1;
				if (demo_t == 0 && first_move_logged == -1) stance = mv, first_move_logged = 0;
				if (!first_move_logged && demo_t > 0 && mv != stance) {
					first_move_logged = 1;
					std::lock_guard<std::mutex> g(m);
					fprintf(stderr, "(test) preview demo: the fighter's first move %.0f ms after the demonstration, or the look it's on, was asked for (frame %d of it)\n",
					        std::chrono::duration<double, std::milli>(clk::now() - std::max(demo_asked, want_at)).count(), demo_t);
				}
			}
			if (!steps.empty()) demo_t++;
			const uint8_t held_other = steps.empty() ? 0 : other_in;
			const auto t_pic = clk::now();
			// (Smooth motion, as the match's: the game makes its 3D 30 times a second, each list shown for two of these
			// pictures; the picture between two lists drawn too, so a move, a throw above all, goes 57.5 a second. The
			// newest frame's moment: a list straight after a state's load is behind the one kept, and shown as it is)
			if (const bool sm = smooth_on.load(); sm != b.smooth()) b.set_smooth(sm);
			// (a state loaded since the last picture, the demonstration's start again or another look: the lists kept are
			// the run before's, the board's frame number back before theirs; a first frame with no new list then drew the
			// older of them, the end of the last run, and the camera's aim and the demonstration's box were taken from
			// it. Forgotten: the picture is the state's own till two lists of this run are in)
			if (b.smooth() && b.frame_number() != smooth_next) { b.set_smooth(false); b.set_smooth(true); }
			frames(1, 0xff, shown == 0 ? uint8_t(~in) : uint8_t(~held_other), shown == 1 ? uint8_t(~in) : uint8_t(~held_other));
			smooth_next = b.frame_number();
			if (b.smooth()) b.render_smooth(double(b.frame_number()));
			// (the first two: the free camera's anchor found, its pose then the preview's)
			if (++shown_frames < 3 || !b.free_cam_shown()) { next = clk::now(); continue; }
			{
				int tw = 0, th = 0;
				take_picture(taken, tw, th);   // (outside the lock: the screen's picture() never waits on it)
				{
					const double took = std::chrono::duration<double, std::milli>(clk::now() - t_pic).count();
					// (a new size's first few left out: their buffers made, slower than the rest)
					if (++ms_n > 4) ms_eased = ms_n > 5 ? ms_eased + (took - ms_eased) * 0.08 : took;
					if (ms_n >= 16) pic_ms = float(ms_eased);
				}
				if (static const bool tl = getenv("VF_TEST_LOG") != nullptr; tl) {   // (tests: pictures a second, at what size)
					static clk::time_point since = clk::now();
					static int n = 0;
					if (++n == 240) {
						fprintf(stderr, "(test) preview: %.1f pictures a second, %dx%d drawn at %dx\n", n / std::chrono::duration<double>(clk::now() - since).count(), tw, th, q_drawn.load());
						n = 0, since = clk::now();
					}
				}
				std::lock_guard<std::mutex> g(m);
				pic.swap(taken);
				pic_given = false;
				pw = tw, ph = th;
				pic_zoom = board->m_fc_crop_now ? board->m_fc_crop_z : 1;
				pic_seq++;
				if (first_gen != gen) {
					first = pic, fw = pw, fh = ph, first_gen = gen;
					change_ms = std::chrono::duration<double, std::milli>(clk::now() - want_at).count();
					change_frames = ran + shown_frames;
					p.state_ = State::showing;
					if (getenv("VF_TEST_LOG")) fprintf(stderr, "(test) customize preview: change shown in %.0f ms (%d frames run)\n", change_ms, change_frames);
				}
			}
			next += std::chrono::nanoseconds((long long)(1e9 / FRAME_HZ));
			if (fast) next = clk::now();
			if (lock_on) {   // (a recording's: a picture a tick of the host's, not the clock's)
				std::unique_lock<std::mutex> g(m);
				cv.wait(g, [&] { return quit || want_gen != gen || ticks_given > ticks_used; });
				if (ticks_given > ticks_used) ticks_used++;
				next = clk::now();
				continue;
			}
			std::this_thread::sleep_until(next);
			if (clk::now() - next > std::chrono::milliseconds(100)) next = clk::now();
		}
	}
}

} // namespace customise_preview
