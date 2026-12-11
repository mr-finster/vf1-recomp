// previewtest: Game > Customize's preview (src/host/customise_preview.h) on its own, headless: the hidden board booted,
// looks asked for one after another as the screen asks for them, each one's first picture written and how long it
// took to show (from the ask to that picture), the camera turned round one; and the player's own board never there.
//   previewtest <regions dir> <out dir> [code ...]   (looks' share codes: each shown in turn; default a few)
#include "../src/host/customise_preview.h"
#include "../src/host/customise_demo.h"
#include "../src/host/customise_moves.h"
#include "../src/host/regions.h"
#include "../src/host/png.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <memory>
#include <vector>

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: previewtest regions outdir [code ...]\n"); return 2; }
	const std::string out = argv[2];
	std::vector<std::string> codes;
	for (int i = 3; i < argc; i++) codes.push_back(argv[i]);
	// VF_QUIT_EARLY=MS: the preview opened, then closed MS ms later, during its boot: how long the close waits for its
	// thread, and the longest the screen's picture() waited on the board meanwhile (the boot checks for a close between
	// frames, its frames run outside the lock)
	if (const char *qe = getenv("VF_QUIT_EARLY")) {
		using sc = std::chrono::steady_clock;
		double close_ms = 0, longest_ms = 0;
		int asked = 0;
		{
			auto early = std::make_unique<customise_preview::Preview>();
			early->open(load_regions(argv[1]));
			const auto until = sc::now() + std::chrono::milliseconds(atoi(qe));
			std::vector<uint32_t> px;
			int w = 0, h = 0;
			uint64_t seq = 0;
			while (sc::now() < until) {
				const auto a = sc::now();
				early->picture(px, w, h, seq);
				longest_ms = std::max(longest_ms, std::chrono::duration<double, std::milli>(sc::now() - a).count());
				asked++;
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
			const auto c0 = sc::now();
			early.reset();
			close_ms = std::chrono::duration<double, std::milli>(sc::now() - c0).count();
		}
		printf("the preview closed %.1f ms after it was asked to, %d ms into its boot; picture() asked %d times meanwhile, the longest wait %.2f ms\n",
		       close_ms, atoi(qe), asked, longest_ms);
		return 0;
	}
	customise_preview::Preview pv;
	if (const char *s = getenv("VF_SCALE")) pv.scale = atoi(s);
	const auto t0 = std::chrono::steady_clock::now();
	pv.open(load_regions(argv[1]));
	if (const char *a = getenv("VF_ACROSS")) pv.across(float(atof(a)), getenv("VF_DOWN") ? float(atof(getenv("VF_DOWN"))) : 0);   // (where the screen's box puts them at 16:9: 0.5, -0.128)
	auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
	auto wait_for = [&](uint64_t gen, std::vector<uint32_t> &px, int &w, int &h) {
		for (int i = 0; i < 6000; i++) {
			if (pv.first_picture_of(gen, px, w, h)) return true;
			if (pv.state() == customise_preview::Preview::State::failed) return false;
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		return false;
	};
	// VF_CAMCHECK=fighter:costume:stage,... : each one shown as made, at the yaws VF_YAWS (135 if none), its picture
	// kept and where the fighter is in it (the picture without them compared, their shadow drawn in both)
	if (const char *cc = getenv("VF_CAMCHECK")) {
		std::vector<float> yaws;
		for (const char *y = getenv("VF_YAWS") ? getenv("VF_YAWS") : "135"; *y;) {
			char *e = nullptr;
			yaws.push_back(strtof(y, &e));
			y = *e ? e + 1 : e;
		}
		const float dist = getenv("VF_DIST") ? float(atof(getenv("VF_DIST"))) : 2.8f;
		auto fresh = [&](std::vector<uint32_t> &px, int &w, int &h) {
			uint64_t seq = 0;
			std::this_thread::sleep_for(std::chrono::milliseconds(200));
			for (int i = 0; i < 500; i++) {
				if (pv.picture(px, w, h, seq)) { std::this_thread::sleep_for(std::chrono::milliseconds(60)); pv.picture(px, w, h, seq); return true; }
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
			}
			return false;
		};
		int bad = 0;
		for (const char *q = cc; *q;) {
			int f = 0, c = 0, st = 7, used = 0;
			if (sscanf(q, "%d:%d:%d%n", &f, &c, &st, &used) < 3) break;
			q += used;
			if (*q == ',') q++;
			pv.stage(st);
			pv.camera(yaws[0], dist, 0);
			std::vector<uint32_t> a, b;
			int w = 0, h = 0;
			if (!wait_for(pv.want(f, c, looks::Look{}), a, w, h)) { fprintf(stderr, "previewtest: %d:%d:%d never showed\n", f, c, st); bad++; continue; }
			for (float yaw : yaws) {
				pv.camera(yaw, dist, 0);
				// (four pictures in a row each way: the stage's dither and its rows' changes, frame by frame, in both)
				auto run_of = [&](std::vector<std::vector<uint32_t>> &v) {
					v.assign(4, {});
					if (!fresh(v[0], w, h)) return false;
					uint64_t seq = 0;
					pv.picture(v[0], w, h, seq);
					for (size_t k = 1; k < v.size(); k++)
						for (int i = 0; !pv.picture(v[k], w, h, seq); i++) {
							if (i > 1000) return false;
							std::this_thread::sleep_for(std::chrono::milliseconds(1));
						}
					return true;
				};
				std::vector<std::vector<uint32_t>> as, bs;
				if (!run_of(as)) { bad++; continue; }
				pv.hide_both(true);
				if (!run_of(bs)) { bad++; continue; }
				pv.hide_both(false);
				a = as[0], b = bs[0];
				const std::vector<uint32_t> &b2 = bs[1];
				// (the fighter's pixels: in every picture with them different from every one without, the whole round
				// them too (an edge's dither); then the largest piece)
				auto in = [&](size_t j) {
					for (const auto &x : as)
						for (const auto &y : bs)
							if (x[j] == y[j]) return false;
					return true;
				};
				std::vector<int> part(a.size(), 0);
				for (int y = 1; y + 1 < h; y++)
					for (int x = 1; x + 1 < w; x++) {
						const size_t i = size_t(y) * w + x;
						if (in(i) && in(i - 1) && in(i + 1) && in(i - size_t(w)) && in(i + size_t(w))) part[i] = -1;
					}
				int x0 = w, x1 = -1, y0 = h, y1 = -1;
				size_t best = 0;
				std::vector<size_t> todo;
				for (size_t i0 = 0; i0 < part.size(); i0++) {
					if (part[i0] != -1) continue;
					int bx0 = w, bx1 = -1, by0 = h, by1 = -1;
					size_t n = 0;
					todo.assign(1, i0);
					part[i0] = 1;
					while (!todo.empty()) {
						const size_t i = todo.back();
						todo.pop_back();
						n++;
						const int x = int(i % size_t(w)), y = int(i / size_t(w));
						bx0 = std::min(bx0, x), bx1 = std::max(bx1, x), by0 = std::min(by0, y), by1 = std::max(by1, y);
						for (int dy = -2; dy <= 2; dy++)   // (pieces 2 apart one: a thin wrist's or a weapon's gap)
							for (int dx = -2; dx <= 2; dx++) {
								const int xx = x + dx, yy = y + dy;
								if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
								const size_t j = size_t(yy) * w + xx;
								if (part[j] == -1) { part[j] = 1; todo.push_back(j); }
							}
					}
					if (n > best) best = n, x0 = bx0, x1 = bx1, y0 = by0, y1 = by1;
				}
				char name[64];
				snprintf(name, sizeof name, "f%d_c%d_s%d_y%03d", f, c, st, int(yaw));
				write_png((out + "/" + name + ".png").c_str(), a.data(), w, h);
				if (getenv("VF_MASKS")) {   // (the pixels counted as the fighter's, white)
					std::vector<uint32_t> mk(a.size());
					for (size_t i = 0; i < a.size(); i++) mk[i] = a[i] != b[i] && b[i] == b2[i] ? 0xffffff : a[i] != b[i] ? 0xff0000 : 0;
					write_png((out + "/" + name + "_mask.png").c_str(), mk.data(), w, h);
				}
				if (x1 < 0) { printf("%s: no fighter seen\n", name); bad++; continue; }
				printf("%s: %d x %d, the fighter from %.3f to %.3f across, %.3f to %.3f down (middle %.3f, %.3f)\n", name, w, h, double(x0) / w, double(x1 + 1) / w,
				       double(y0) / h, double(y1 + 1) / h, (x0 + x1 + 1) / 2.0 / w, (y0 + y1 + 1) / 2.0 / h);
			}
		}
		return bad ? 1 : 0;
	}
	// VF_MOVE_CHECK=1: every move of every fighter's lists (customise_moves.h) as the screen asks for it (customise_demo::
	// move_demo, the move's number expected): checked unseen by the preview, shown or not, counted a fighter at a time;
	// =borrow: each fighter wearing each other's throws and specials too (a list of a row from another fighter)
	if (const char *mc = getenv("VF_MOVE_CHECK")) {
		pv.unpaced(true);
		const bool borrow = std::string(mc) == "borrow";
		std::vector<uint32_t> px;
		int w = 0, h = 0, total_ok = 0, total = 0;
		for (int f = 0; f < looks::FIGHTERS; f++)
			for (int src = 0; src < looks::FIGHTERS; src++) {
				if (src != f && !borrow) continue;
				looks::Look l;
				if (src != f) l.row[looks::R_THROWS] = l.row[looks::R_SPECIALS] = uint8_t(src + 1);
				const uint64_t gen = pv.want(f, 0, l);
				if (!wait_for(gen, px, w, h)) { fprintf(stderr, "previewtest: fighter %d never showed\n", f); return 1; }
				int ok = 0, n = 0, none = 0;
				std::string failed;
				for (const customise_moves::Entry &e : customise_moves::MOVES[src]) {
					if (src != f && e.move.row != looks::R_THROWS && e.move.row != looks::R_SPECIALS) continue;
					bool opp = false;
					int prelude = 0;
					uint8_t other = 0;
					const customise_demo::Steps st = customise_demo::move_demo(e.move, customise_moves::DOWN_PRELUDE[src], customise_moves::BEHIND_PRELUDE[src], opp, prelude, other);
					if (st.empty()) { none++; continue; }
					std::vector<customise_preview::Preview::Step> ps;
					for (const auto &x : st) ps.push_back({ x.in, x.frames });
					pv.demo(ps, opp, prelude, nullptr, other, e.number);
					int stt = 1;
					for (int i = 0; i < 60000 && (stt = pv.demo_status()) == 1; i++) std::this_thread::sleep_for(std::chrono::milliseconds(2));
					n++;
					if (stt == 2) ok++;
					else {
						char t[24];
						snprintf(t, sizeof t, " %d:%03x", e.move.row, unsigned(e.number));
						failed += t;
					}
					pv.demo({}, false, 0, nullptr);
				}
				printf("%s%s%s: %d of %d demonstrated, the check passed (%d with no inputs: no demo)%s%s\n", looks::fighter_name(f), src != f ? " wearing " : "",
				       src != f ? looks::fighter_name(src) : "", ok, n, none, failed.empty() ? "" : "; failed (row:move):", failed.c_str());
				total_ok += ok, total += n;
			}
		printf("all: %d of %d passed the check\n", total_ok, total);
		return total_ok == total ? 0 : 1;
	}
	// VF_DEMO_TABLE=1: every row's demonstration on each of the eight as made, unpaced, its measured box (customise_demo.h's
	// SAFE: the most of the eight's, a margin round it, printed as its table); VF_DEMO_COSTUME=1 player 2's side
	if (getenv("VF_DEMO_TABLE")) {
		static const std::vector<int> TH[8] = { { 34, 46, 47 }, { 10, 39, 42, 48 }, { 10, 34, 39 }, { 5, 16, 27, 39, 40, 41 }, { 5, 8, 15, 20, 26, 30, 34, 39, 40, 41 },
		                                        { 10, 19, 34, 39, 40, 41, 49 }, { 9, 39, 40, 41 }, { 9, 39, 40 } };   // (model1::row_specials, the ROM's)
		static const std::vector<int> SP[8] = { { 6, 7, 9, 22, 28, 31 }, { 2, 4, 6, 7, 18, 22 }, { 2, 4, 6, 7, 18 }, { 6, 7, 9, 10 }, { 6, 7, 9, 36, 38 },
		                                        { 6, 7, 14, 18, 23, 24, 31, 32, 35 }, { 6, 7, 18, 31, 36, 37 }, { 2, 6, 7, 18, 31, 36 } };
		pv.unpaced(true);
		const int costume = getenv("VF_DEMO_COSTUME") ? atoi(getenv("VF_DEMO_COSTUME")) : 0;
		float most[looks::MOVE_ROWS][6];
		for (auto &m : most) for (int j = 0; j < 6; j++) m[j] = j < 3 ? 1e9f : -1e9f;
		std::vector<uint32_t> px;
		int w = 0, h = 0;
		for (int f = 0; f < looks::FIGHTERS; f++) {
			const uint64_t gen = pv.want(f, costume, looks::Look{});
			if (!wait_for(gen, px, w, h)) { fprintf(stderr, "previewtest: fighter %d never showed\n", f); return 1; }
			for (int r = 0; r < looks::MOVE_ROWS; r++) {
				bool opp = false;
				int prelude = 0;
				const customise_demo::Steps st = customise_demo::row_demo(r, r == looks::R_THROWS ? TH[f] : r == looks::R_SPECIALS ? SP[f] : std::vector<int>{}, opp, prelude);
				if (st.empty()) continue;
				std::vector<customise_preview::Preview::Step> ps;
				for (const auto &x : st) ps.push_back({ x.in, x.frames });
				pv.demo(ps, opp, prelude, nullptr);
				float b[6];
				bool got = false;
				const double at = ms();
				for (int i = 0; i < 30000 && !(got = pv.demo_measured(b)); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
				if (!got) { fprintf(stderr, "previewtest: row %d on fighter %d never measured\n", r, f); continue; }
				printf("row %2d fighter %d: %6.2f..%5.2f forward, %5.2f..%5.2f up, %5.2f..%5.2f right (%.0f ms)\n", r, f, b[0], b[3], b[1], b[4], b[2], b[5], ms() - at);
				for (int j = 0; j < 3; j++) most[r][j] = std::min(most[r][j], b[j]), most[r][3 + j] = std::max(most[r][3 + j], b[3 + j]);
				pv.demo({}, false, 0, nullptr);
			}
		}
		printf("SAFE (the most of the eight's, 0.15 round, the right side both ways):\n");
		for (int r = 0; r < looks::MOVE_ROWS; r++) {
			if (most[r][0] > most[r][3]) { printf("\t{ -1.2f, 0.0f, -0.8f, 1.2f, 2.3f, 0.8f },   // (row %d: no demonstration)\n", r); continue; }
			const float side = std::max(-most[r][2], most[r][5]) + 0.15f;
			printf("\t{ %.2ff, 0.0f, %.2ff, %.2ff, %.2ff, %.2ff },   // (row %d)\n", most[r][0] - 0.15f, -side, most[r][3] + 0.15f, most[r][4] + 0.15f, side, r);
		}
		return 0;
	}
	// VF_SMOOTH_CHECK=fighter: its throws demonstrated at the clock's pace, Smooth motion on then off: the pictures a
	// second that differ from the one before (on: each of the 57.5; off: the game's own 3D, half of them)
	if (const char *sc = getenv("VF_SMOOTH_CHECK")) {
		const int f = atoi(sc);
		std::vector<uint32_t> px, last;
		int w = 0, h = 0;
		const uint64_t gen = pv.want(f, 0, looks::Look{});
		if (!wait_for(gen, px, w, h)) { fprintf(stderr, "previewtest: fighter %d never showed\n", f); return 1; }
		bool opp = false;
		int prelude = 0;
		const customise_demo::Steps st = customise_demo::row_demo(looks::R_THROWS, { 39 }, opp, prelude);
		std::vector<customise_preview::Preview::Step> ps;
		for (const auto &x : st) ps.push_back({ x.in, x.frames });
		pv.demo(ps, opp, prelude, nullptr);
		for (int on = 1; on >= 0; on--) {
			pv.smooth(on);
			std::this_thread::sleep_for(std::chrono::milliseconds(1500));
			uint64_t seq = 0;
			int given = 0, moved = 0;
			const auto from = std::chrono::steady_clock::now();
			while (std::chrono::steady_clock::now() - from < std::chrono::seconds(6)) {
				if (pv.picture(px, w, h, seq)) {
					given++;
					if (px != last) moved++;
					last = px;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
			printf("Smooth motion %s: %.1f pictures a second, %.1f of them another than the one before\n", on ? "on" : "off", given / 6.0, moved / 6.0);
		}
		return 0;
	}
	struct Ask { int fighter, costume; looks::Look look; std::string name; };
	std::vector<Ask> asks;
	if (codes.empty() && !getenv("VF_PARTSWEEP")) {
		looks::Look mix;   // (Lau: Pai's head, Wolf's arms, Jeffry's hips, Jacky's legs, Akira's feet, Pai's moves, colours)
		mix.head = 3; mix.part[looks::P_UPPER_ARMS] = mix.part[looks::P_FOREARMS] = 7; mix.part[looks::P_HANDS] = 11;
		mix.part[looks::P_HIPS] = 9; mix.part[looks::P_THIGHS] = mix.part[looks::P_SHINS] = 15; mix.part[looks::P_FEET] = 1;
		mix.row.fill(2); mix.voice = 7; mix.colour = { 0, 9, 8, 14, 12 };
		asks.push_back({ 2, 0, looks::Look{}, "lau" });
		// (changes the Ready save takes (customise_preview's put_on_ready): rows of moves, body parts, colours, the voice;
		// a new head or stance replays from the select)
		looks::Look l = looks::Look{};
		l.row[looks::R_KICKS] = 6;
		asks.push_back({ 2, 0, l, "lau_kicks" });
		l.row[looks::R_THROWS] = 4, l.row[looks::R_SPECIALS] = 1, l.row[looks::R_JUMP] = 8;
		asks.push_back({ 2, 0, l, "lau_moves" });
		l.part[looks::P_TORSO] = 7, l.part[looks::P_UPPER_ARMS] = l.part[looks::P_FOREARMS] = 13, l.part[looks::P_HIPS] = 9, l.part[looks::P_SHINS] = 15;
		asks.push_back({ 2, 0, l, "lau_body" });
		l.colour = { 4, 9, 8, 14, 12 };
		asks.push_back({ 2, 0, l, "lau_body_colours" });
		l.voice = 7;
		asks.push_back({ 2, 0, l, "lau_voice" });
		asks.push_back({ 2, 0, mix, "lau_mixed" });
		looks::Look head = mix; head.head = 15;   // (Jacky's head instead: only the head changed)
		asks.push_back({ 2, 0, head, "lau_head" });
		looks::Look col = head; col.colour = { 3, 12, 1, 9, 14 };   // (only the colours changed)
		asks.push_back({ 2, 0, col, "lau_colours" });
		asks.push_back({ 1, 1, looks::Look{}, "pai_b" });
		looks::Look pb = looks::Look{};   // (player 2's side: costume B)
		pb.row[looks::R_KICKS] = 3, pb.row[looks::R_THROWS] = 8;
		asks.push_back({ 1, 1, pb, "pai_b_moves" });
		pb.part[looks::P_TORSO] = 19, pb.part[looks::P_HANDS] = 11, pb.part[looks::P_THIGHS] = 5, pb.colour = { 0, 3, 5, 7, 9 };
		asks.push_back({ 1, 1, pb, "pai_b_body" });
		looks::Look dural; dural.head = 23; dural.part[looks::P_TORSO] = 5;
		asks.push_back({ 6, 0, dural, "sarah_dural_head" });
	} else if (getenv("VF_PARTSWEEP")) {
		// VF_PARTSWEEP=1: each of the eight with every cast member's torso (their own arms), then every cast member's arms
		// (their own torso): a picture each, tNN and aNN, for the shoulders' joins (the owner: "arms floating off torsos")
		const int only = atoi(getenv("VF_PARTSWEEP")) - 1;   // (VF_PARTSWEEP=n: that cast member's parts alone; 1: every one's)
		for (int f = 0; f < looks::FIGHTERS; f++)
			for (int c = 1; c <= looks::CAST; c++) {
				if (only > 0 && c != only) continue;
				char nm[32];
				looks::Look t; t.part[looks::P_TORSO] = uint8_t(c);
				snprintf(nm, sizeof nm, "f%d_t%02d", f, c); asks.push_back({ f, 0, t, nm });
				looks::Look a; a.part[looks::P_UPPER_ARMS] = a.part[looks::P_FOREARMS] = a.part[looks::P_HANDS] = uint8_t(c);
				snprintf(nm, sizeof nm, "f%d_a%02d", f, c); asks.push_back({ f, 0, a, nm });
			}
	} else
		for (const std::string &c : codes) {
			int f = 0; looks::Look l;
			if (!looks::read_code(c, f, l)) { fprintf(stderr, "previewtest: not a code: %s\n", c.c_str()); return 2; }
			asks.push_back({ f, 0, l, c });
		}
	std::vector<uint32_t> px;
	int w = 0, h = 0, fails = 0;
	double total = 0;
	int n = 0;
	for (const Ask &a : asks) {
		const double at = ms();
		const uint64_t gen = pv.want(a.fighter, a.costume, a.look);
		if (!wait_for(gen, px, w, h)) { fprintf(stderr, "previewtest: %s never showed\n", a.name.c_str()); fails++; continue; }
		write_png((out + "/" + a.name + ".png").c_str(), px.data(), w, h);
		printf("%-18s shown %.0f ms after it was asked for (%d frames run; the board's own count %.0f ms), %d x %d%s\n", a.name.c_str(), ms() - at,
		       pv.last_change_frames(), pv.last_change_ms(), w, h, n ? "" : " (the first: the boot's too)");
		if (n++) total += pv.last_change_ms();
	}
	if (n > 1) printf("a change: %.0f ms on average (after the first)\n", total / (n - 1));
	// the camera round the last one: yaw 0 (beside), 90 (in front), 180, 270, near (1.0) and far (4.2)
	struct View { float yaw, dist; const char *name; };
	for (const View &v : { View{ 0, 2.8f, "cam_000" }, View{ 90, 2.8f, "cam_090" }, View{ 180, 2.8f, "cam_180" }, View{ 270, 2.8f, "cam_270" }, View{ 135, 1.6f, "cam_near" }, View{ 135, 4.2f, "cam_far" } }) {
		pv.camera(v.yaw, v.dist, 0);
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
		uint64_t seq = 0;
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		if (pv.picture(px, w, h, seq)) write_png((out + "/" + v.name + ".png").c_str(), px.data(), w, h);
	}
	printf("booted and shown %zu looks in %.1f s; %d failed\n", asks.size(), ms() / 1000, fails);
	return fails ? 1 : 0;
}
