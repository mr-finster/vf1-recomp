// movelist: Game > Customize's move lists, found on the game itself (headless, the native code): for each of the
// select's eight, every move of its rows (the moves table's commands, +04, by model1::move_row; the throws and the
// specials from its special commands' list, fdb820) and the inputs that do it, from the library in customise_demo.h:
// each of its inputs played from the round's Ready, mid range, close (a walk in), close with the other crouching, the
// other lying down or turned away (each the state a move of the fighter's own leaves them in, found by trying), the
// fighter's move number (backup RAM 6c8) watched; an input counts for a move only when that move came out (a throw's
// only when the other was thrown, a down attack's only when it hit the other lying). What it does is measured (hits,
// how many, the height: against a guard standing, against a crouching other; knocks down), for its name.
// A move none of the inputs brings out is listed only if the game's data says it attacks (its descriptor, fc06e4 +
// fc0000's offset, bit 1) or throws (0x20): dimmed, "no demo".
//   movelist <regions dir> [--write FILE] [--fighter F] [--verbose]   (--write: customise_moves.h; with --fighter, that
//                                                                      one's part, for --merge)
//   movelist --merge OUT PART...                                      (the eight parts, each run on its own, as one)
#include "../src/host/regions.h"
#include "../src/host/customise_demo.h"
#include "../src/rt/native.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace customise_demo;
constexpr uint32_t SCENE = 0x1138, CLOCK = 0x1285, CURSOR = 0x749c, IN = 0x7483;
constexpr uint32_t MOVE = 0x6c8, ENERGY = 0xb4, BLOCK = 0x1800, FACING = 0x6b0 + 0x32;   // (backup RAM: each player's)
constexpr int SELECT = 7, FIGHT = 9, ROUND_START = 900, TAIL = 110;
constexpr uint32_t SPECIALS = 0xfdb820, MOVES = 0xfc0000, DESCRIPTORS = 0xfc06e4;
const char *const ROW_NAME[looks::MOVE_ROWS] = { "stance", "punches", "kicks", "low", "throws", "specials", "jump", "dash", "dash attacks",
                                                  "rising", "lunges", "back flips", "down" };
const char *const SETUP_NAME[SETUPS] = { "ready", "near", "close", "crouching", "down", "behind" };
const char *const NAME_ID[MN_COUNT] = { "MN_MOVE", "MN_STANCE", "MN_WALK_F", "MN_WALK_B", "MN_CROUCH", "MN_DASH_F", "MN_DASH_B", "MN_JUMP",
	"MN_JUMP_F", "MN_JUMP_B", "MN_BACK_FLIP", "MN_PUNCH", "MN_KICK", "MN_STRIKE", "MN_SWEEP", "MN_THROW", "MN_THROW_BEHIND", "MN_JUMP_PUNCH",
	"MN_JUMP_KICK", "MN_RISE_PUNCH", "MN_RISE_KICK", "MN_DASH_PUNCH", "MN_DASH_KICK", "MN_LUNGE_PUNCH", "MN_LUNGE_KICK", "MN_FLIP_KICK",
	"MN_POUNCE", "MN_DOWN_ATTACK", "MN_LOW_ATTACK", "MN_JUMP_ATTACK", "MN_RISE_ATTACK", "MN_DASH_ATTACK", "MN_LUNGE", "MN_SPECIAL" };
const char *const SETUP_ID[SETUPS] = { "S_READY", "S_NEAR", "S_CLOSE", "S_CROUCHING", "S_DOWN", "S_BEHIND" };

struct Seen { unsigned move; int at; };
struct Run { std::vector<Seen> moves, other; std::vector<int> hits; std::vector<unsigned> facing[2]; int end = 0; };

// (each row's inputs, best first: a move several bring out is shown by the row's own kind)
int family_rank(int row, Family f)
{
	static const std::vector<Family> ORDER[looks::MOVE_ROWS] = {
		{ F_HOLD, F_MOTION, F_SINGLE }, { F_SINGLE, F_COMBO, F_MOTION }, { F_SINGLE, F_COMBO, F_MOTION }, { F_SINGLE, F_HOLD, F_COMBO, F_RISING },
		{ F_SPECIAL, F_SINGLE, F_MOTION }, { F_SPECIAL, F_MOTION, F_SINGLE, F_COMBO }, { F_JUMP, F_HOLD, F_SINGLE }, { F_MOTION, F_HOLD },
		{ F_MOTION, F_DASH, F_SINGLE }, { F_RISING, F_SINGLE }, { F_MOTION, F_SINGLE, F_SPECIAL }, { F_SINGLE, F_HOLD, F_MOTION },
		{ F_SINGLE, F_MOTION, F_JUMP } };
	const auto &o = ORDER[row];
	const auto it = std::find(o.begin(), o.end(), f);
	return it == o.end() ? 9 : int(it - o.begin());
}

uint8_t last_buttons(const Steps &s)
{
	for (auto it = s.rbegin(); it != s.rend(); ++it) if (it->in & (P | K | G)) return it->in & (P | K | G);
	return 0;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: movelist regions [--write FILE] [--fighter F] [--verbose] | movelist --merge OUT PART...\n"); return 2; }
	setvbuf(stdout, nullptr, _IOLBF, 0);
	std::vector<std::vector<Move>> table(looks::FIGHTERS);
	std::vector<std::vector<unsigned>> table_moves(looks::FIGHTERS);
	std::vector<std::pair<int, int>> preludes(looks::FIGHTERS, { -1, 0 }), behind_preludes(looks::FIGHTERS, { -1, 0 });
	std::vector<std::pair<int, int>> counts(looks::FIGHTERS, { 0, 0 });
	// (the header: every fighter's moves, the preludes)
	auto write_header = [&](const char *to) {
		FILE *w = fopen(to, "w");
		if (!w) { fprintf(stderr, "movelist: can't write %s\n", to); return false; }
		fprintf(w, "// Game > Customize's move lists: each fighter's rows' moves, as tools/movelist found them on the game (made by it,\n");
		fprintf(w, "// not edited by hand). Each: its row, the library's inputs that do it (customise_demo::library(), -1 none found:\n");
		fprintf(w, "// \"no demo\"), from what set-up, its name and tags; the move number it was seen as (the preview checks it comes\n");
		fprintf(w, "// out). The down and behind set-ups' preludes: the library's inputs, from close, and the frames from the walk in's\n");
		fprintf(w, "// end before the move's own (-1 none: no such set-up for that fighter).\n");
		fprintf(w, "#pragma once\n#include \"customise_demo.h\"\n\nnamespace customise_moves {\n\nusing namespace customise_demo;\n");
		fprintf(w, "struct Entry { Move move; uint16_t number; };\n");
		fprintf(w, "\n");
		fprintf(w, "inline const std::vector<Entry> MOVES[looks::FIGHTERS] = {\n");
		for (int f = 0; f < looks::FIGHTERS; f++) {
			fprintf(w, "\t{   // %s: %d of %d demonstrated\n", looks::fighter_name(f), counts[size_t(f)].first, counts[size_t(f)].second);
			for (size_t i = 0; i < table[size_t(f)].size(); i++) {
				const Move &e = table[size_t(f)][i];
				fprintf(w, "\t\t{ { %d, %d, %s, %s, 0x%02x }, 0x%03x },\n", e.row, e.script, SETUP_ID[e.setup], NAME_ID[e.name], e.tags, table_moves[size_t(f)][i]);
			}
			fprintf(w, "\t},\n");
		}
		fprintf(w, "};\n\ninline const Prelude DOWN_PRELUDE[looks::FIGHTERS] = {");
		for (int f = 0; f < looks::FIGHTERS; f++) fprintf(w, " { %d, %d },", preludes[size_t(f)].first, preludes[size_t(f)].second);
		fprintf(w, " };\ninline const Prelude BEHIND_PRELUDE[looks::FIGHTERS] = {");
		for (int f = 0; f < looks::FIGHTERS; f++) fprintf(w, " { %d, %d },", behind_preludes[size_t(f)].first, behind_preludes[size_t(f)].second);
		fprintf(w, " };\n\n} // namespace customise_moves\n");
		fclose(w);
		printf("written %s\n", to);
		return true;
	};
	if (std::string(argv[1]) == "--merge") {   // (the parts: "F f shown all down down_at behind behind_at", then "E row script setup name tags number")
		if (argc < 4) return 2;
		for (int i = 3; i < argc; i++) {
			FILE *in = fopen(argv[i], "r");
			if (!in) { fprintf(stderr, "movelist: no part %s\n", argv[i]); return 1; }
			int f = -1, a, b, c, d, e, g, h;
			char kind;
			while (fscanf(in, " %c", &kind) == 1) {
				if (kind == 'F' && fscanf(in, "%d %d %d %d %d %d %d", &f, &a, &b, &c, &d, &e, &g) == 7) counts[size_t(f)] = { a, b }, preludes[size_t(f)] = { c, d }, behind_preludes[size_t(f)] = { e, g };
				else if (kind == 'E' && f >= 0 && fscanf(in, "%d %d %d %d %d %x", &a, &b, &c, &d, &e, &h) == 6) {
					table[size_t(f)].push_back(Move{ uint8_t(a), int16_t(b), uint8_t(c), uint8_t(d), uint8_t(e) });
					table_moves[size_t(f)].push_back(unsigned(h));
				}
			}
			fclose(in);
		}
		return write_header(argv[2]) ? 0 : 1;
	}
	const std::string dir = argv[1];
	const char *write_to = nullptr;
	int only = -1;
	bool verbose = false;
	for (int i = 2; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "--write" && i + 1 < argc) write_to = argv[++i];
		else if (a == "--fighter" && i + 1 < argc) only = atoi(argv[++i]);
		else if (a == "--verbose") verbose = true;
	}
	model1 m(load_regions(dir));
	m.hide_free_play_text();
	rec::attach(m.cpu());
	rec::hints map;
	if (!map.read("assets/vf_map.txt")) { fprintf(stderr, "movelist: no assets/vf_map.txt (run from the tree)\n"); return 2; }
	{
		std::vector<uint8_t> mem = m.maincpu_rom();
		mem.resize(0x2000000);
		if (!rec::build_native(mem, map, nullptr)) { fprintf(stderr, "movelist: the native recompile failed\n"); return 2; }
	}
	m.run_cpu = [](int n) { rec::run(n); };
	auto nv = [&](uint32_t a) { return m.nvram().data() + a; };
	auto nv16 = [&](uint32_t a) { return unsigned(m.nvram()[a] | m.nvram()[a + 1] << 8); };
	auto work = [&](uint32_t a) { return m.work_ram().data() + a; };
	auto scene = [&] { return int(*work(SCENE)); };
	auto clock = [&] { return int(int16_t(*work(CLOCK) | *work(CLOCK + 1) << 8)); };
	auto frames = [&](int n, uint8_t in0 = 0xff, uint8_t in1 = 0xff, uint8_t in2 = 0xff) {
		for (int i = 0; i < n; i++) {
			m.m_inputs[0] = in0, m.m_inputs[1] = in1, m.m_inputs[2] = in2;
			m.run_frame();
		}
		m.m_inputs[0] = m.m_inputs[1] = m.m_inputs[2] = 0xff;
	};
	// the boot, as the preview's: free play, both in, a save at the select
	for (int pass = 0; pass < 2; pass++) {
		m.reset();
		rec::attach(m.cpu());
		std::fill_n(&m.work_ram()[0x17f0], 4, 0);
		m.set_drawing(false);
		for (int i = 0; i < 900 && !m.past_boot(); i++) m.run_frame();
		if (!m.force_free_play()) break;
	}
	frames(60);
	frames(5, uint8_t(~0x10));
	frames(8);
	frames(5, uint8_t(~0x20));
	for (int i = 0; i < 600 && !(scene() == SELECT && (*nv(IN) & 0x08) && (*nv(IN + 0x80) & 0x08)); i++) frames(1);
	if (scene() != SELECT) { fprintf(stderr, "movelist: no select\n"); return 1; }
	frames(30);
	std::vector<uint8_t> s_select;
	m.save_state(s_select);
	const auto &rom = m.maincpu_rom();
	auto rd = [&](uint32_t a) { return uint32_t(rom[a] | rom[a + 1] << 8 | rom[a + 2] << 16 | uint32_t(rom[a + 3]) << 24); };
	auto flags = [&](unsigned mv) { return rom[DESCRIPTORS + unsigned(rom[MOVES + 2 * mv] | rom[MOVES + 2 * mv + 1] << 8)]; };
	const auto &lib = library();
	auto steps_frames = [](const Steps &s) { int n = 0; for (const Step &x : s) n += x.frames; return n; };
	for (int f = 0; f < looks::FIGHTERS; f++) {
		if (only >= 0 && f != only) continue;
		const int o = f == 7 ? 6 : 7;
		m.load_state(s_select.data(), s_select.size());
		*nv(CURSOR) = uint8_t(f);
		*nv(CURSOR + 0x80) = uint8_t(o);
		frames(2);
		frames(5, 0xff, uint8_t(~P), uint8_t(~P));
		int ran = 0;
		while (!(scene() == FIGHT && clock() == ROUND_START) && ran < 900) frames(1), ran++;
		if (ran >= 900) { fprintf(stderr, "movelist: %s: no round\n", looks::fighter_name(f)); continue; }
		std::vector<uint8_t> setup[SETUPS];
		m.save_state(setup[S_READY]);
		const unsigned stance[2] = { nv16(MOVE), nv16(MOVE + BLOCK) };
		const uint32_t rec = uint32_t(*nv(0x6b0) | *nv(0x6b1) << 8 | *nv(0x6b2) << 16 | uint32_t(*nv(0x6b3)) << 24);
		const uint32_t mtab = rd(rec + 4), list = rd(SPECIALS + 4 * rom[rec + 0x0c]);
		frames(NEAR_WALK, 0xff, uint8_t(~F));
		frames(WALK_REST);
		m.save_state(setup[S_NEAR]);
		m.load_state(setup[S_READY].data(), setup[S_READY].size());
		frames(CLOSE_WALK, 0xff, uint8_t(~F));
		frames(WALK_REST);
		m.save_state(setup[S_CLOSE]);
		setup[S_CROUCHING] = setup[S_CLOSE];
		// (each row's moves: the commands' (and for throws and specials the special list's), each move once, in order)
		std::vector<unsigned> row_moves[looks::MOVE_ROWS];
		auto add = [&](int row, unsigned mv) {
			if (row >= 0 && mv && std::find(row_moves[row].begin(), row_moves[row].end(), mv) == row_moves[row].end()) row_moves[row].push_back(mv);
		};
		for (uint32_t k = 0; k < 187; k++) if (const uint32_t e = rd(mtab + 4 * k)) add(model1::move_row(k), (e & 0xffff) & 0x7fff);
		for (uint32_t c = 1; c < 50; c++) {
			const uint32_t v = rd(list + 7 * c);
			if (v == 0 || v == 0xffffffff) continue;
			add(model1::special_throw(&rom[list + 7 * c]) ? looks::R_THROWS : looks::R_SPECIALS, v & 0x7fff);
		}
		// (a run: from a set-up, the inputs, then a while idle; the other holding `other` all the time)
		auto run = [&](int su, const Steps &s, uint8_t other, int tail = TAIL) {
			m.load_state(setup[su].data(), setup[su].size());
			Run r;
			unsigned last[2] = { nv16(MOVE), nv16(MOVE + BLOCK) }, energy = nv16(ENERGY + 2);
			int t = 0;
			auto watch = [&] {
				for (int pl = 0; pl < 2; pl++) {
					if (const unsigned mv = nv16(MOVE + BLOCK * uint32_t(pl)); mv != last[pl]) (pl ? r.other : r.moves).push_back({ mv, t }), last[pl] = mv;
					r.facing[pl].push_back(nv16(FACING + BLOCK * uint32_t(pl)));
				}
				if (const unsigned e = nv16(ENERGY + 2); e < energy) r.hits.push_back(t);
				energy = nv16(ENERGY + 2);
				t++;
			};
			for (const Step &x : s) for (int i = 0; i < x.frames; i++) { frames(1, 0xff, uint8_t(~x.in), uint8_t(~other)); watch(); }
			r.end = t;
			for (int i = 0; i < tail; i++) { frames(1, 0xff, 0xff, uint8_t(~other)); watch(); }
			return r;
		};
		unsigned settled = 0;   // (the other's stance once the round's going: what a hit leaves them in, its end)
		{
			const Run r = run(S_CLOSE, Steps{ { P, 3 } }, 0, 160);
			if (!r.other.empty()) settled = r.other.back().move;
		}
		if (const char *tk = getenv("MOVELIST_TRACE")) {   // (tests: the runs of the scripts with these keys, move by move)
			for (int sc = 0; sc < int(lib.size()); sc++) {
				if (lib[size_t(sc)].keys != tk) continue;
				for (int su : { S_READY, S_CLOSE }) {
					const Run r = run(su, lib[size_t(sc)].steps, 0, 160);
					printf("%s from %s (inputs end %d):\n  fighter:", tk, SETUP_NAME[su], r.end);
					for (const Seen &x : r.moves) printf(" %03x@%d", x.move, x.at);
					printf("\n  other:");
					for (const Seen &x : r.other) printf(" %03x@%d", x.move, x.at);
					printf("\n  hits:");
					for (int h : r.hits) printf(" %d", h);
					printf("\n");
				}
			}
			continue;
		}
		// (a move seen in a run: its hits, whether the other was thrown (their move this one's + 1), knocked down)
		struct Found { int script = -1, setup = 0, cost = 1 << 30; int hits = 0; bool thrown = false, down = false; };
		std::map<unsigned, std::vector<Found>> found;
		auto credit = [&](const Run &r, int script, int su) {
			for (size_t i = 0; i < r.moves.size(); i++) {
				const unsigned mv = r.moves[i].move;
				if (mv == stance[0] || mv == 0) continue;
				const int from = r.moves[i].at, to = i + 1 < r.moves.size() ? r.moves[i + 1].at : 1 << 30;
				Found x;
				x.script = script, x.setup = su, x.cost = steps_frames(lib[size_t(script)].steps);
				for (int h : r.hits) if (h >= from && h < to + 2) x.hits++;
				for (const Seen &s : r.other) if (s.at >= from && s.at < to + 4 && s.move == mv + 1) x.thrown = true;
				if (x.hits || x.thrown) {   // (down: the other not back in their stance within 60 frames of the first hit)
					const int hit = x.hits ? *std::find_if(r.hits.begin(), r.hits.end(), [&](int h) { return h >= from; }) : from;
					int back = -1;
					for (const Seen &s : r.other) if (s.at > hit && s.move == settled) { back = s.at; break; }
					x.down = back < 0 || back - hit > 60;
				}
				found[mv].push_back(x);
			}
		};
		auto attacks = [&](unsigned mv) {
			const auto it = found.find(mv);
			return it != found.end() && std::any_of(it->second.begin(), it->second.end(), [](const Found &x) { return x.hits > 0 || x.thrown; });
		};
		// the down and behind set-ups: the states a move of the fighter's own leaves the other in once the fighter's free
		// again (back in their stance, the other not yet: lying, getting up, turned away), each different state once;
		// each tried with short inputs (the down: a single direction and P or K; the behind: one with P+G), the down's
		// the state where the most of the row's down attacks hit (else the longest throw's), the behind's the one where
		// a throw of the row's comes out that never did from the front
		struct Cand { int script, at, room; unsigned other; bool thrown; };
		std::vector<Cand> cands;
		for (int pass = 0; pass < 2; pass++) {
			for (int sc = 0; sc < int(lib.size()); sc++) {
				const Steps &st = lib[size_t(sc)].steps;
				const bool attackish = last_buttons(st) != 0;
				if (pass == 0) {
					credit(run(S_READY, st, 0), sc, S_READY);
					if (attackish) credit(run(S_NEAR, st, 0), sc, S_NEAR);
					const Run rc = run(S_CLOSE, st, 0);
					credit(rc, sc, S_CLOSE);
					if (attackish) credit(run(S_CROUCHING, st, D), sc, S_CROUCHING);
					// (after the inputs: the fighter back in the stance, the other not yet: what they're in, how long)
					int free_at = -1;
					for (const Seen &s : rc.moves) if (s.at >= rc.end && s.move == stance[0]) { free_at = s.at; break; }
					if (free_at >= 0 && attackish) {
						int back = -1;
						for (const Seen &s : rc.other) if (s.at > free_at && s.move == settled) { back = s.at; break; }
						unsigned om = stance[1];
						for (const Seen &s : rc.other) if (s.at <= free_at) om = s.move;
						const bool thrown = std::any_of(rc.other.begin(), rc.other.end(), [&](const Seen &s) {
							return std::any_of(rc.moves.begin(), rc.moves.end(), [&](const Seen &p) { return p.move + 1 == s.move; }); });
						const int room = (back < 0 ? int(rc.facing[0].size()) : back) - free_at;
						if (back != free_at && om != settled && room > 4 && room < 400) {
							auto c = std::find_if(cands.begin(), cands.end(), [&](const Cand &x) { return x.other == om; });
							if (c == cands.end()) cands.push_back({ sc, free_at + 2, room, om, thrown });
							else if (room > c->room) *c = { sc, free_at + 2, room, om, thrown };
						}
					}
				} else {
					if (preludes[size_t(f)].first >= 0 && attackish) credit(run(S_DOWN, st, 0), sc, S_DOWN);
					if (behind_preludes[size_t(f)].first >= 0 && attackish) credit(run(S_BEHIND, st, 0), sc, S_BEHIND);
				}
			}
			if (pass == 0) {   // (the two set-ups tried and saved: from close, the prelude's inputs, then its wait)
				auto make = [&](int su, int sc, int at) {
					m.load_state(setup[S_CLOSE].data(), setup[S_CLOSE].size());
					int t = 0;
					for (const Step &x : lib[size_t(sc)].steps) for (int i = 0; i < x.frames; i++, t++) frames(1, 0xff, uint8_t(~x.in));
					frames(std::max(0, at - t));
					m.save_state(setup[su]);
				};
				std::sort(cands.begin(), cands.end(), [](const Cand &a, const Cand &b) { return a.thrown != b.thrown ? a.thrown : a.room > b.room; });
				if (cands.size() > 20) cands.resize(20);
				std::vector<int> down_tries, behind_tries;
				for (int sc = 0; sc < int(lib.size()); sc++) {
					if (lib[size_t(sc)].family != F_SINGLE) continue;
					const uint8_t b = last_buttons(lib[size_t(sc)].steps);
					if (b == P || b == K) down_tries.push_back(sc);
					if (b == (P | G)) behind_tries.push_back(sc);
				}
				auto front_thrown = [&](unsigned mv) {
					const auto it = found.find(mv);
					return it != found.end() && std::any_of(it->second.begin(), it->second.end(), [](const Found &x) { return x.thrown; });
				};
				int down_best = -1, down_score = 0, behind_best = -1, behind_score = 0;
				for (size_t ci = 0; ci < cands.size(); ci++) {
					make(S_DOWN, cands[ci].script, cands[ci].at);
					std::set<unsigned> hit, thrown;
					for (int sc : down_tries) {
						const Run r = run(S_DOWN, lib[size_t(sc)].steps, 0, 60);
						for (size_t i = 0; i < r.moves.size(); i++) {
							const unsigned mv = r.moves[i].move;
							if (std::find(row_moves[looks::R_DOWN].begin(), row_moves[looks::R_DOWN].end(), mv) == row_moves[looks::R_DOWN].end()) continue;
							const int from = r.moves[i].at, to = i + 1 < r.moves.size() ? r.moves[i + 1].at : 1 << 30;
							for (int h : r.hits) if (h >= from && h < to + 2) hit.insert(mv);
						}
					}
					for (int sc : behind_tries) {
						const Run r = run(S_DOWN, lib[size_t(sc)].steps, 0, 60);
						for (const Seen &x : r.moves)
							if (std::find(row_moves[looks::R_THROWS].begin(), row_moves[looks::R_THROWS].end(), x.move) != row_moves[looks::R_THROWS].end() &&
							    !front_thrown(x.move) && std::any_of(r.other.begin(), r.other.end(), [&](const Seen &o) { return o.move == x.move + 1; }))
								thrown.insert(x.move);
					}
					if (int(hit.size()) > down_score) down_score = int(hit.size()), down_best = int(ci);
					if (int(thrown.size()) > behind_score) behind_score = int(thrown.size()), behind_best = int(ci);
				}
				if (down_best < 0 && !cands.empty() && cands[0].thrown) down_best = 0;   // (none hit: the longest throw's, as before)
				if (down_best >= 0) make(S_DOWN, cands[size_t(down_best)].script, cands[size_t(down_best)].at), preludes[size_t(f)] = { cands[size_t(down_best)].script, cands[size_t(down_best)].at };
				if (behind_best >= 0) make(S_BEHIND, cands[size_t(behind_best)].script, cands[size_t(behind_best)].at), behind_preludes[size_t(f)] = { cands[size_t(behind_best)].script, cands[size_t(behind_best)].at };
				printf("%s: %zu states tried; down set-up %s (+%d frames, %d down attacks hit there), behind %s (+%d frames, %d throws only from there)\n", looks::fighter_name(f),
				       cands.size(), down_best >= 0 ? lib[size_t(cands[size_t(down_best)].script)].keys.c_str() : "none", down_best >= 0 ? cands[size_t(down_best)].at : 0, down_score,
				       behind_best >= 0 ? lib[size_t(cands[size_t(behind_best)].script)].keys.c_str() : "none", behind_best >= 0 ? cands[size_t(behind_best)].at : 0, behind_score);
			}
		}
		// each row's moves: the best input found (the row's own kind, the simplest set-up, the fewest frames)
		printf("%s (record %06x, moves %06x, specials %06x):\n", looks::fighter_name(f), rec, mtab, list);
		int shown = 0, all = 0;
		for (int row = 0; row < looks::MOVE_ROWS; row++) {
			std::vector<std::pair<Move, unsigned>> out;
			for (unsigned mv : row_moves[row]) {
				const auto it = found.find(mv);
				const Found *best = nullptr;
				int best_score = 1 << 30;
				if (it != found.end())
					for (const Found &x : it->second) {
						if (row == looks::R_THROWS && !x.thrown) continue;   // (a throw: only where the other was thrown)
						if (row == looks::R_DOWN && (x.setup != S_DOWN || !x.hits)) continue;   // (a down attack: hitting the other lying)
						if (x.setup == S_DOWN && !x.hits) continue;
						// (a move that doesn't attack: shown by inputs without buttons where some do it)
						const bool buttons = last_buttons(lib[size_t(x.script)].steps) != 0;
						const int score = family_rank(row, lib[size_t(x.script)].family) * 100000 + x.setup * 10000 + (buttons && !attacks(mv) ? 5000 : 0) + x.cost;
						if (score < best_score) best_score = score, best = &x;
					}
				const uint8_t fl = flags(mv);
				// (listed: a move the data says attacks or throws, or seen to hit or throw; in the stance and dash rows,
				// and the jumps, a movement found too; else a state (a crouch's start, a landing): not listed)
				const bool movement_row = row == looks::R_STANCE || row == looks::R_DASH || row == looks::R_JUMP;
				if (!attacks(mv) && !(fl & 0x02) && !(fl & 0x20) && !(movement_row && best)) continue;
				Move e{ uint8_t(row), int16_t(best ? best->script : -1), uint8_t(best ? best->setup : 0), MN_MOVE, 0 };
				// what it does: hits (as found), the height (close in, the other guarding standing, then crouching)
				int hits = 0;
				bool down = false;
				const Found *hit_run = nullptr;   // (a run where it hit, the plainest set-up: the height measured there)
				if (best) {
					for (const Found &x : it->second)
						if (x.hits && x.setup <= S_CLOSE && (!hit_run || x.setup < hit_run->setup || (x.setup == hit_run->setup && x.script == best->script))) hit_run = &x;
					for (const Found &x : it->second)
						if (x.script == (hit_run ? hit_run->script : best->script)) hits = std::max(hits, x.hits), down = down || (x.hits && x.down);
					if (best->thrown) down = true;
				}
				const Steps empty;
				const Steps &st = best ? lib[size_t(best->script)].steps : empty;
				const uint8_t btn = best ? last_buttons(st) : 0;
				uint8_t tags = 0;
				if (hit_run && row != looks::R_THROWS) {
					const Steps &hs = lib[size_t(hit_run->script)].steps;
					const int hsu = hit_run->setup;
					auto hit_in = [&](uint8_t other) {
						const Run r = run(hsu, hs, other);
						for (size_t i = 0; i < r.moves.size(); i++)
							if (r.moves[i].move == mv) {
								const int from = r.moves[i].at, to = i + 1 < r.moves.size() ? r.moves[i + 1].at : 1 << 30;
								for (int h : r.hits) if (h >= from && h < to + 2) return true;
							}
						return false;
					};
					tags |= hit_in(G) ? T_LOW : !hit_in(D) ? T_HIGH : T_MID;
				}
				if (best && down && row != looks::R_THROWS) tags |= T_KNOCKDOWN;
				if (hits >= 2) tags |= uint8_t(std::min(hits, 15) << 4);
				const bool punch = btn == P, kick = btn == K;
				const Family fam = best ? lib[size_t(best->script)].family : F_SINGLE;
				const std::string keys = best ? lib[size_t(best->script)].keys : std::string();
				MoveName n = MN_MOVE;
				switch (row) {
				case looks::R_THROWS: n = best && best->setup == S_BEHIND ? MN_THROW_BEHIND : MN_THROW; break;
				case looks::R_DOWN: n = keys.rfind("↑", 0) == 0 ? MN_POUNCE : MN_DOWN_ATTACK; break;
				case looks::R_SPECIALS: n = !hits ? MN_SPECIAL : punch ? MN_PUNCH : kick ? MN_KICK : MN_STRIKE; break;
				case looks::R_JUMP: n = !hits ? (keys == "↗" ? MN_JUMP_F : keys == "↖" ? MN_JUMP_B : fam == F_HOLD ? MN_JUMP : MN_JUMP_ATTACK)
				                              : punch ? MN_JUMP_PUNCH : kick ? MN_JUMP_KICK : MN_JUMP_ATTACK; break;
				case looks::R_RISING: n = !hits ? MN_RISE_ATTACK : punch ? MN_RISE_PUNCH : kick ? MN_RISE_KICK : MN_RISE_ATTACK; break;
				case looks::R_DASH_ATTACK: n = !hits ? MN_DASH_ATTACK : punch ? MN_DASH_PUNCH : kick ? MN_DASH_KICK : MN_DASH_ATTACK; break;
				case looks::R_LUNGE: n = !hits ? MN_LUNGE : punch ? MN_LUNGE_PUNCH : kick ? MN_LUNGE_KICK : MN_LUNGE; break;
				case looks::R_FLIP: n = !hits ? MN_BACK_FLIP : kick ? MN_FLIP_KICK : punch ? MN_PUNCH : MN_STRIKE; break;
				case looks::R_LOW: n = !hits ? (fam == F_HOLD ? MN_CROUCH : MN_LOW_ATTACK) : (kick && (tags & T_LOW) && (tags & T_KNOCKDOWN)) ? MN_SWEEP
				                                 : punch ? MN_PUNCH : kick ? MN_KICK : MN_STRIKE; break;
				case looks::R_STANCE: case looks::R_DASH:
					n = hits ? (punch ? MN_PUNCH : kick ? MN_KICK : MN_STRIKE)
					  : keys == "→" ? MN_WALK_F : keys == "←" ? MN_WALK_B : keys == "↓" ? MN_CROUCH : keys == "→→" ? MN_DASH_F : keys == "←←" ? MN_DASH_B
					  : keys == "↑" ? MN_JUMP : keys == "↗" ? MN_JUMP_F : keys == "↖" ? MN_JUMP_B : MN_MOVE; break;
				default: n = !best ? (row == looks::R_PUNCHES ? MN_PUNCH : MN_KICK) : !hits ? MN_MOVE : punch ? MN_PUNCH : kick ? MN_KICK : MN_STRIKE; break;
				}
				if (!best && row == looks::R_LOW) n = MN_LOW_ATTACK;
				e.name = n, e.tags = tags;
				// (the same inputs and name as a move already listed: a part of it, the crouch's start and its end: once)
				const bool dup = best && std::any_of(out.begin(), out.end(), [&](const std::pair<Move, unsigned> &x) {
					return x.first.script == e.script && x.first.setup == e.setup && x.first.name == e.name; });
				if (dup) continue;
				out.push_back({ e, mv });
				all++;
				if (best) shown++;
				if (verbose || !best)
					printf("  %-12s %03x: %-10s %-14s %s%s%s%s\n", ROW_NAME[row], mv, best ? keys.c_str() : "(none)", NAME_ID[n] + 3,
					       best ? SETUP_NAME[best->setup] : "", tags & T_HIGH ? " high" : tags & T_MID ? " mid" : tags & T_LOW ? " low" : "",
					       tags & T_KNOCKDOWN ? " down" : "", (tags >> 4) ? (" " + std::to_string(tags >> 4) + " hits").c_str() : "");
			}
			for (auto &x : out) table[size_t(f)].push_back(x.first), table_moves[size_t(f)].push_back(x.second);
		}
		printf("  %s: %d of %d moves demonstrated\n", looks::fighter_name(f), shown, all);
		counts[size_t(f)] = { shown, all };
	}
	int ts = 0, ta = 0;
	for (auto &c : counts) ts += c.first, ta += c.second;
	printf("all: %d of %d moves demonstrated\n", ts, ta);
	if (write_to && only >= 0) {   // (one fighter's part, for --merge)
		FILE *w = fopen(write_to, "w");
		if (!w) return 1;
		fprintf(w, "F %d %d %d %d %d %d %d\n", only, counts[size_t(only)].first, counts[size_t(only)].second, preludes[size_t(only)].first,
		        preludes[size_t(only)].second, behind_preludes[size_t(only)].first, behind_preludes[size_t(only)].second);
		for (size_t i = 0; i < table[size_t(only)].size(); i++) {
			const Move &e = table[size_t(only)][i];
			fprintf(w, "E %d %d %d %d %d %x\n", e.row, e.script, e.setup, e.name, e.tags, table_moves[size_t(only)][i]);
		}
		fclose(w);
	}
	else if (write_to && !write_header(write_to)) return 1;
	return 0;
}
