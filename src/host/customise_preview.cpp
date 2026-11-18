// Game > Customize's preview (customise_preview.h)
#include "customise_preview.h"
#include "looks_model.h"

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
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
	std::vector<uint32_t> pic, first;
	int pw = 0, ph = 0, fw = 0, fh = 0;
	uint64_t pic_seq = 0, first_gen = 0;
	double change_ms = 0;
	int change_frames = 0;
	std::atomic<float> yaw{ 135 }, dist{ 2.8f }, side{ 0 };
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
	// the free camera's pose each picture, round the player shown (the game's own camera's sweep left out)
	void aim(model1::free_cam_pose &pose, const model1::free_cam_scene &sc)
	{
		const int a_pl = shown, b_pl = shown ^ 1;
		if (!sc.have_pl[a_pl] || !sc.have_pl[b_pl]) return;
		const double *at = sc.pl[a_pl], *other = sc.pl[b_pl];
		double fx = other[0] - at[0], fz = other[2] - at[2];
		const double apart = std::sqrt(fx * fx + fz * fz);
		if (apart < 1e-3) return;
		fx /= apart, fz /= apart;
		if (!units_known) { units = float(apart / 2); units_known = true; }   // (VF4's fighters start 2 apart)
		if (getenv("VF_TEST_LOG")) { static int n = 0; if (n++ < 3) fprintf(stderr, "(test) preview: apart %.3f, middle %.3f %.3f %.3f, models from %.3f to %.3f up, the game's zoom %.1f %.1f; camera yaw %.0f distance %.2f across %.2f\n", apart, at[0], at[1], at[2], sc.pl_lo[a_pl], sc.pl_hi[a_pl], board->free_cam_game_zoom(0), board->free_cam_game_zoom(1), yaw.load(), dist.load(), side.load()); }
		// (the player's frame: forward toward the other, (fx, fz); beside, (-fz, fx)); yaw 0 from beside, 90 from in front
		const double a = yaw.load() * PI / 180, r = dist.load() * units;
		auto wx = [&](double bx, double bz) { return at[0] + bx * fx - bz * fz; };
		auto wz = [&](double bx, double bz) { return at[2] + bx * fz + bz * fx; };
		// (the point looked at: 1 above their floor, as VF4's, whatever the look's parts make of their middle (the stage's
		// world has its floor at 0: every fighter's lowest model, the feet, at 0.14 in it))
		const double up = 1.0 * units;
		double look[3] = { at[0], up, at[2] };
		double eye[3] = { wx(r * std::sin(a), r * std::cos(a)), up, wz(r * std::sin(a), r * std::cos(a)) };
		const double yw = std::atan2(look[0] - eye[0], look[2] - eye[2]);
		// (the fighter off the middle, where the screen's picture box is: eye and aim moved together along the view's
		// right (free_cam_move's, the world's other way when it's mirrored) by that much of the half-width seen at their
		// distance (a 45 degree view, as wide as the picture))
		const double sd = board->free_cam_mirrored() ? -1 : 1, shift = -side.load() * r * std::tan(22.5 * PI / 180) * p.aspect;
		const double right[3] = { sd * std::cos(yw), 0, -sd * std::sin(yw) };
		for (int k = 0; k < 3; k++) look[k] += shift * right[k], eye[k] += shift * right[k];
		const double dx = look[0] - eye[0], dy = look[1] - eye[1], dz = look[2] - eye[2];
		for (int k = 0; k < 3; k++) pose.pos[k] = eye[k];
		pose.yaw = std::atan2(dx, dz);
		pose.pitch = std::atan2(dy, std::sqrt(dx * dx + dz * dz));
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
	b.set_smooth(false);
	b.set_render_scale(p.scale);
	b.set_aspect(p.aspect);
	b.set_hud_hidden(true);
	b.set_free_cam_view(std::tan(22.5f * PI / 180));   // (VF4's preview's view: 45 degrees tall)
	b.m_fc_pilot = [this](model1::free_cam_pose &pose, const model1::free_cam_scene &sc) { aim(pose, sc); };
	for (int pass = 0; pass < 2; pass++) {
		b.reset();
		std::fill_n(&b.work_ram()[0x17f0], 4, 0);
		b.set_drawing(false);
		for (int i = 0; i < 900 && !b.past_boot(); i++) b.run_frame();
		if (!b.force_free_play()) break;
	}
	// (both in, so neither is the computer's: no one moves once the round's begun)
	frames(60);
	frames(5, uint8_t(~0x10));
	frames(8);
	frames(5, uint8_t(~0x20));
	for (int i = 0; i < 600 && !(scene() == SELECT && (backup()[IN] & 0x08) && (backup()[IN + 0x80] & 0x08)); i++) {
		std::lock_guard<std::mutex> g(m);
		if (quit) return false;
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
			if (!x.quit) fprintf(stderr, "customize: no preview (the board didn't reach the select)\n");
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
void Preview::across(float x) { d->side = x; }

void Preview::hold(bool on)
{
	{
		std::lock_guard<std::mutex> g(d->m);
		if (d->held == on) return;
		d->held = on;
	}
	d->cv.notify_all();
}

bool Preview::picture(std::vector<uint32_t> &px, int &w, int &h, uint64_t &seq)
{
	std::lock_guard<std::mutex> g(d->m);
	if (d->pic_seq == seq || d->pic.empty()) return false;
	px = d->pic;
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
		// From the select's save: the look put on the player shown (player 1 for costume A, player 2 for B: VF1 gives
		// each side its own), made at their pick by the game's own way (as a match: the fighter picked wears their
		// look, built in their Akira record); the other player picks someone else; the stage the one asked for; then
		// unseen and as fast as it goes to the round's start
		b.set_free_cam(false);
		b.m_hide_pl = -1;
		b.set_drawing(false);
		if (!b.load_state(s_select.data(), s_select.size())) { p.state_ = State::failed; continue; }
		shown = costume;
		const int other = shown ^ 1, other_fighter = fighter == 7 ? 6 : 7;
		std::array<looks::Look, looks::FIGHTERS> worn{};
		worn[size_t(fighter)] = look;
		auto built = looks::to_model(worn);
		built[size_t(fighter)] = looks::to_model(look, fighter);
		built[size_t(fighter)].custom = true;   // (as made too: the fighter made in Akira's record, one way for every look)
		b.set_custom_looks(shown, built);
		b.set_custom_looks(other, looks::to_model(std::array<looks::Look, looks::FIGHTERS>{}));
		work()[NEXT_STAGE] = uint8_t(stage);
		backup()[CURSOR + 0x80 * shown] = uint8_t(fighter);
		backup()[CURSOR + 0x80 * other] = uint8_t(other_fighter);
		frames(2);
		frames(5, 0xff, uint8_t(~0x01), uint8_t(~0x01));   // (P: both pick)
		int ran = 7;
		bool changed = false;
		while (!(scene() == FIGHT && clock() == ROUND_START) && ran < GAVE_UP) {
			{
				std::lock_guard<std::mutex> g(m);
				if (quit) return;
				changed = want_gen != gen;
			}
			if (changed) break;
			frames(1);
			ran++;
		}
		if (changed) continue;
		if (ran >= GAVE_UP) { p.state_ = State::failed; continue; }
		b.save_state(s_ready);
		// The showroom: the round held at its start (its clock kept from running: neither moves), drawn through the
		// preview's own camera, the other fighter and its shadow not, the HUD off; over and over till something changes
		b.set_drawing(true);
		b.set_free_cam(true);
		b.m_hide_pl = other;
		int shown_frames = 0;
		auto next = clk::now();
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
			if (scene() != FIGHT) b.load_state(s_ready.data(), s_ready.size());   // (should the round go on after all)
			work()[CLOCK] = uint8_t(ROUND_START & 0xff);
			work()[CLOCK + 1] = uint8_t(ROUND_START >> 8);
			frames(1);
			// (the first two: the free camera's anchor found, its pose then the preview's)
			if (++shown_frames < 3 || !b.free_cam_shown()) { next = clk::now(); continue; }
			{
				std::lock_guard<std::mutex> g(m);
				pic.assign(b.frame().data(), b.frame().data() + size_t(b.frame_w()) * size_t(b.frame_h()));
				pw = b.frame_w();
				ph = b.frame_h();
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
			std::this_thread::sleep_until(next);
			if (clk::now() - next > std::chrono::milliseconds(100)) next = clk::now();
		}
	}
}

} // namespace customise_preview
