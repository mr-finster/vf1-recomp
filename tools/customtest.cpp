// customtest: Game > Customize's looks in the game, headless (a board on the native code made at start-up, as the
// game's; the boot unseen, free play), run by a script, for the tests and the pictures:
//   customtest <regions dir> <script> [out dir]
// Script lines (# a comment):
//   wait N                      N frames
//   press PORT MASK N           held N frames then let go 8 (port 0: coins/starts, 0x10 P1 start, 0x20 P2's; 1 and 2
//                               the players: 0x40 right, 0x80 left, 0x20 up, 0x10 down, 1 P, 2 K, 4 G)
//   look PL CODE                the player's worn look for the code's fighter (looks.h share code), as the game's
//                               Customize sets it (model1::set_custom_looks): worn when that fighter's picked
//   wear PL FIGHTER k=v ...     the same, the look by its fields (fighter 0-7, the select's order; head=, torso=,
//                               uarms=, farms=, hands=, hips=, thighs=, shins=, feet= the cast's 1-26; moves=F every row
//                               fighter F's (0-7); rows=r1,...,r13 each row's (0 own, 1-8 the select's + 1; after
//                               moves=, row by row), row=R,F one row's fighter F (0-7); voice=, colours=a,b,c,d,e), its
//                               share code said
//   hold PORT MASK N            held N frames (no letting go after)
//   player PL SETTING           the player's fighter as Cheats' (normal, *, a seed's name, #7 a secret character), offline
//   dural N                     Cheats' Dural's colour (0 chrome, 1 gold on player 2, 2 gold)
//   trace N                     N frames, each change of the players' move numbers and energy said (backup RAM 6c8
//                               and 1ec8, b4 and b6)
//   moves on | moves            the move numbers each player has had from now, every frame; said
//   fight N SEED [PL...]        N frames of a bot's play for those players (default both)
//   hashes FILE | hashes off    each frame's state hash from now (m1::state_hash over the save state)
//   hash                        this frame's
//   save | load                 a save state here (the native code's stack too) and back to it
//   forget                      the players' looks set as made (Normal) on the board: what a load must bring back
//   sections                    the save state's sections now (is "customize" in it?)
//   shot NAME                   the picture (out dir/NAME.png)
//   cam on|off | cam F R U YAW PITCH   the free camera, moved
//   rec PL                      the player's record: its address, moves table, character number, name
//   cpu CODE                    that look (its moves above all) made in every costume of the eight but player 1's own
//                               and the players' Akira records, through Random fighter's path: the computer plays it
// The board starts with Random fighter's machinery on (its code patches, as the game turns them on for looks) and
// both players Normal; `look` lines make them Customize's.
#include "../src/host/regions.h"
#include "../src/host/png.h"
#include "../src/host/looks_model.h"
#include "../src/rt/native.h"
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: customtest regions script [outdir]\n"); return 2; }
	const std::string dir = argv[1], out = argc > 3 ? argv[3] : ".";
	model1 m(load_regions(dir));
	m.hide_free_play_text();
	m.set_strands_moved(true);   // (the machinery's code patches, before the native code's made: as the game's start)
	const bool interp = getenv("VF_INTERP") != nullptr;   // (the interpreter: as Customize's preview board runs)
	if (!interp) {
		rec::attach(m.cpu());
		rec::hints map;
		if (!map.read("assets/vf_map.txt")) { fprintf(stderr, "customtest: no assets/vf_map.txt (run from the tree)\n"); return 2; }
		std::vector<uint8_t> mem = m.maincpu_rom();
		mem.resize(0x2000000);
		if (!rec::build_native(mem, map, nullptr)) { fprintf(stderr, "customtest: the native recompile failed\n"); return 2; }
		m.run_cpu = [](int n) { rec::run(n); };
	}
	if (const char *sc = getenv("VF_SCALE")) m.set_render_scale(atoi(sc));
	m.set_random_player(0, "");
	m.set_random_player(1, "");
	m.set_random_seed(12345);
	m.set_random_fighter(true, true, false);
	for (int pass = 0; pass < 2; pass++) {   // (vf1soak's boot: free play, unseen)
		m.reset();
		if (!interp) rec::attach(m.cpu());
		std::fill_n(&m.work_ram()[0x17f0], 4, 0);
		m.set_drawing(false);
		for (int i = 0; i < 900 && !m.past_boot(); i++) m.run_frame();
		if (!m.force_free_play()) break;
	}
	m.set_drawing(true);
	std::array<looks::Look, looks::FIGHTERS> worn[2]{};
	FILE *hashes = nullptr;
	std::vector<uint8_t> st, saved;
	size_t saved_board = 0;
	int fno = 0;
	auto hash_now = [&] { m.save_state(st); return (unsigned long long)m1::state_hash(st.data() + model1::STATE_HEADER, st.size() - model1::STATE_HEADER); };
	std::set<unsigned> had[2];
	bool watching = false;
	auto step = [&] {
		m.run_frame();
		fno++;
		if (watching)
			for (int pl = 0; pl < 2; pl++) had[pl].insert(unsigned(m.nvram()[0x6c8 + 0x1800 * pl] | m.nvram()[0x6c9 + 0x1800 * pl] << 8));
		if (hashes) fprintf(hashes, "%d %016llx\n", fno, hash_now());
	};
	auto frames = [&](int n) { for (int i = 0; i < n; i++) step(); };
	std::ifstream in(argv[2]);
	if (!in) { fprintf(stderr, "customtest: no script %s\n", argv[2]); return 2; }
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream ss(line);
		std::string cmd;
		ss >> cmd;
		if (cmd.empty() || cmd[0] == '#') continue;
		if (cmd == "wait") { int n = 0; ss >> n; frames(n); }
		else if (cmd == "player") { int pl = 0; std::string v; ss >> pl >> v; m.set_random_player(pl, v == "normal" ? std::string() : v); m.set_random_fighter(true, true, false); m.set_secret_dural_slots(true); }
		else if (cmd == "dural") { int c = 0; ss >> c; m.set_dural_colour(c); }
		else if (cmd == "press") {
			int port = 0, n = 0; unsigned mask = 0;
			ss >> port >> std::hex >> mask >> std::dec >> n;
			m.m_inputs[port] = uint8_t(~mask);
			frames(n);
			m.m_inputs[port] = 0xff;
			frames(8);
		}
		else if (cmd == "hold") {
			int port = 0, n = 0; unsigned mask = 0;
			ss >> port >> std::hex >> mask >> std::dec >> n;
			m.m_inputs[port] = uint8_t(~mask);
			frames(n);
			m.m_inputs[port] = 0xff;
		}
		else if (cmd == "moves") {
			std::string w; ss >> w;
			if (w == "on") { watching = true; had[0].clear(); had[1].clear(); }
			else for (int pl = 0; pl < 2; pl++) { printf("player %d's moves:", pl + 1); for (unsigned v : had[pl]) printf(" %03x", v); printf("\n"); }
		}
		else if (cmd == "trace") {
			int n = 0; ss >> n;
			auto nv16 = [&](uint32_t a) { return unsigned(m.nvram()[a] | m.nvram()[a + 1] << 8); };
			unsigned was[4] = { ~0u, ~0u, ~0u, ~0u };
			for (int i = 0; i < n; i++) {
				const unsigned now[4] = { nv16(0x6c8), nv16(0x1ec8), nv16(0xb4), nv16(0xb6) };
				if (memcmp(now, was, sizeof now)) printf("frame %d: moves %03x %03x energy %u %u\n", fno, now[0], now[1], now[2], now[3]);
				memcpy(was, now, sizeof now);
				step();
			}
		}
		else if (cmd == "look") {
			int pl = 0, f = -1; std::string code; looks::Look l;
			ss >> pl >> code;
			if (!looks::read_code(code, f, l)) { fprintf(stderr, "customtest: not a look's code: %s\n", code.c_str()); return 2; }
			worn[pl & 1][size_t(f)] = l;
			m.set_custom_looks(pl & 1, looks::to_model(worn[pl & 1]));
			printf("player %d wears %s's look %s (mode %d)\n", (pl & 1) + 1, looks::fighter_name(f), code.c_str(), m.m_player_mode[pl & 1]);
		}
		else if (cmd == "wear") {
			int pl = 0, f = 0; std::string kv; looks::Look l;
			ss >> pl >> f;
			static const char *const PART[] = { "torso", "uarms", "farms", "hands", "hips", "thighs", "shins", "feet" };
			while (ss >> kv) {
				const size_t eq = kv.find('=');
				if (eq == std::string::npos) continue;
				const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
				std::vector<int> n;
				for (std::istringstream vs(v); std::getline(vs, kv, ',');) n.push_back(atoi(kv.c_str()));
				if (k == "head") l.head = uint8_t(n[0]);
				for (int i = 0; i < looks::PARTS; i++) if (k == PART[i]) l.part[size_t(i)] = uint8_t(n[0]);
				if (k == "moves") l.row.fill(uint8_t(n[0] % looks::FIGHTERS + 1));
				if (k == "rows") for (size_t i = 0; i < size_t(looks::MOVE_ROWS) && i < n.size(); i++) l.row[i] = uint8_t(n[i]);
				if (k == "row" && n.size() >= 2 && n[0] >= 0 && n[0] < looks::MOVE_ROWS) l.row[size_t(n[0])] = uint8_t(n[1] % looks::FIGHTERS + 1);
				if (k == "voice") l.voice = uint8_t(n[0]);
				if (k == "slots") for (size_t i = 0; i + 1 < n.size(); i += 2) if (n[i] >= 0 && n[i] < looks::CMD_SLOTS) l.slot[size_t(n[i])] = uint8_t(n[i + 1]);   // (slots=c,f,c,f: each command its fighter, the select's + 1)
				if (k == "colours") for (size_t i = 0; i < looks::COLOURS && i < n.size(); i++) l.colour[i] = uint8_t(n[i]);
			}
			looks::moves_tidy(l, f & 7);
			worn[pl & 1][size_t(f & 7)] = l;
			m.set_custom_looks(pl & 1, looks::to_model(worn[pl & 1]));
			printf("player %d wears %s's look %s (mode %d)\n", (pl & 1) + 1, looks::fighter_name(f & 7), looks::share_code(f & 7, l).c_str(), m.m_player_mode[pl & 1]);
		}
		else if (cmd == "insane") {   // (a state from elsewhere, a watcher's snapshot, holding what indexes things out of range: each refused)
			std::vector<uint8_t> good, bad;
			m.save_state(good);
			struct Case { const char *what; std::function<void()> make; };
			const std::vector<Case> cases = {
				{ "a look's part_of 5", [&] { m.m_player_looks[0][2].part_of[0] = 5; } },
				{ "a look's head_of 3", [&] { m.m_player_looks[1][0].head_of = 3; } },
				{ "the picked look's part_of -2", [&] { m.m_custom_worn[0].part_of[3] = -2; } },
				{ "the picked look's head_of 9", [&] { m.m_custom_worn[0].head_of = 9; } },
				{ "an Akira record held that isn't one", [&] { m.m_akira_held[0] = 0x123456; } },
				{ "a held moves table's record past the ROM (and wrapping)", [&] { m.m_moves_held[0xfffffffcu] = 0; } },
				{ "a strands list longer than VF's", [&] { m.m_strands_orig.assign(200, 0); } },
				{ "a player's mode past Customize's", [&] { m.m_player_mode[0] = 9; } },
				{ "a secret character past the list", [&] { m.m_akira_which = 99; } },
			};
			int refused = 0;
			for (const Case &c : cases) {
				m.load_state(good.data(), good.size());
				c.make();
				m.save_state(bad);
				const bool loaded = m.load_state(bad.data(), bad.size());
				printf("insane: %s: %s\n", c.what, loaded ? "LOADED (not refused)" : "refused");
				refused += !loaded;
			}
			// (and Random fighter's apply given them anyway: the name's counts skip a who[] past 2, nothing read past it)
			m.load_state(good.data(), good.size());
			for (int8_t &w : m.m_custom_worn[0].part_of) w = 5;
			m.m_custom_worn[0].head_of = 7;
			if (const uint32_t r = m.akira_record_of(0)) m.custom_akira_record(r, 0);
			printf("insane: the picked look's part_of 5 and head_of 7 made into a record all the same: made, no crash\n");
			const bool back = m.load_state(good.data(), good.size());
			printf("insane: %d of %zu refused; the state as it was %s\n", refused, cases.size(), back ? "loads" : "FAILS to load");
		}
		else if (cmd == "forget") {
			for (int pl = 0; pl < 2; pl++) m.set_custom_looks(pl, looks::to_model(std::array<looks::Look, looks::FIGHTERS>{}));
			printf("looks forgotten: modes %d %d\n", m.m_player_mode[0], m.m_player_mode[1]);
		}
		else if (cmd == "hashes") {
			std::string f; ss >> f;
			if (hashes) fclose(hashes);
			hashes = f == "off" ? nullptr : fopen(f.c_str(), "w");
		}
		else if (cmd == "hash") printf("frame %d hash %016llx\n", fno, hash_now());
		else if (cmd == "save") {
			saved.clear(); m.save_state(saved); saved_board = saved.size(); if (!interp) rec::save_stack(saved);
			printf("saved at frame %d (%zu bytes)\n", fno, saved.size());
		}
		else if (cmd == "load") {
			const bool ok = m.load_state(saved.data(), saved_board) && (interp || rec::load_stack(saved.data() + saved_board, saved.size() - saved_board));
			printf("loaded: %s, modes %d %d\n", ok ? "yes" : "NO", m.m_player_mode[0], m.m_player_mode[1]);
			if (!ok) return 1;
		}
		else if (cmd == "sections") {
			std::vector<uint8_t> b;
			std::vector<m1::StateSection> sec;
			m.save_state(b, &sec);
			printf("sections:");
			for (const auto &s : sec) printf(" [%s]", s.name);
			printf("\n");
		}
		else if (cmd == "shot") { std::string n; ss >> n; write_png((out + "/" + n + ".png").c_str(), m.frame().data(), m.frame_w(), m.frame_h()); }
		else if (cmd == "cam") {
			std::string w; ss >> w;
			if (w == "on" || w == "off") m.set_free_cam(w == "on");
			else { double f = atof(w.c_str()), r = 0, u = 0, y = 0, p = 0; ss >> r >> u >> y >> p; m.free_cam_move(f, r, u, y, p); }
		}
		else if (cmd == "probe") {   // probe N EVERY: the select's cursors, the scene, the round's clock, every EVERY frames
			int n = 0, every = 10; ss >> n >> every;
			for (int i = 0; i < n; i++) {
				step();
				if (i % every) continue;
				const auto &w = m.work_ram(); const auto &a = m.nvram();
				printf("frame %d: scene %d clock %d cursors %d %d words %02x%02x %02x%02x ch %d %d stage %d\n", fno, w[0x1138], int16_t(w[0x1285] | w[0x1286] << 8),
				       a[0x749c], a[0x751c], a[0x7483], a[0x7482], a[0x7503], a[0x7502], a[0x6b5], a[0x6b5 + 0x1800], w[0x1160]);
			}
		}
		else if (cmd == "stage") { int k = 0; ss >> k; m.work_ram()[0x1160] = uint8_t(k); }   // stage K: the next fight's (vf1_netplay.h's NEXT_STAGE)
		else if (cmd == "sky") printf("frame %d: sky %d (%s)\n", fno, m.sky_identity(), m.sky_identity() >= 0 ? model1::sky_names()[size_t(m.sky_identity())].c_str() : "-");
		else if (cmd == "cpu") {   // cpu CODE: that look made, through the same path, in every costume of the eight but player 1's own
			std::string code;
			ss >> code;
			int f = -1;
			looks::Look l;
			if (!looks::read_code(code, f, l)) { fprintf(stderr, "customtest: not a look's code: %s\n", code.c_str()); return 2; }
			const uint32_t mine = uint32_t(m.nvram()[0x6b0] | m.nvram()[0x6b1] << 8 | m.nvram()[0x6b2] << 16 | uint32_t(m.nvram()[0x6b3]) << 24);
			int made = 0;
			for (int n = 1; n <= 2 * looks::FIGHTERS; n++) {
				const uint32_t r = looks::cast_record(n);
				if (r == mine || r == 0xfd4f99 || r == 0xfd3f6f) continue;   // (the players' Akira records: theirs)
				model1::Look ml = looks::to_model(l, (n - 1) / 2);
				ml.base = r;
				m.random_fighter_apply(r, ml);
				made++;
			}
			m.random_fighter_strands();
			m.random_fighter_specials();
			printf("the computer's fighters: %d records made with %s's look %s (moves from %d)\n", made, looks::fighter_name(f), code.c_str(), looks::moves_from(l, f));
		}
		else if (cmd == "rec") {
			int pl = 0; ss >> pl;
			const auto &rom = m.maincpu_rom();
			const uint32_t o = 0x6b0 + 0x1800 * uint32_t(pl);
			const uint32_t r = uint32_t(m.nvram()[o] | m.nvram()[o + 1] << 8 | m.nvram()[o + 2] << 16 | uint32_t(m.nvram()[o + 3]) << 24);
			const bool ok = (r >> 16) == 0xfd && r + 0x80 < rom.size();
			printf("frame %d: player %d record %06x moves %06x id %u name %s\n", fno, pl + 1, r, ok ? unsigned(rom[r + 4] | rom[r + 5] << 8 | rom[r + 6] << 16) : 0,
			       ok ? rom[r + 0xc] : 0, m.m_random_names.count(r) ? m.m_random_names[r].c_str() : "-");
		}
		else if (cmd == "fight") {   // (a bot's play: vfscript's)
			int n = 0; unsigned seed = 1; ss >> n >> seed;
			bool who[2] = { false, false };
			int p;
			bool any = false;
			while (ss >> p) { who[(p - 1) & 1] = true; any = true; }
			if (!any) who[0] = who[1] = true;
			uint32_t rng = seed * 2654435761u + 7;
			auto rnd = [&](int k) { rng = rng * 1103515245 + 12345; return int((rng >> 16) % unsigned(k)); };
			enum : uint8_t { P = 0x01, K = 0x02, G = 0x04, D = 0x10, U = 0x20, F = 0x40, B = 0x80 };
			struct step_t { uint8_t m; int frames; };
			static const std::vector<std::vector<step_t>> PLAYS = {
				{ { F, 14 } }, { { F, 2 }, { 0, 2 }, { F, 6 } },
				{ { P, 3 }, { 0, 4 }, { P, 3 }, { 0, 4 }, { P, 3 }, { 0, 4 }, { K, 3 }, { 0, 10 } },
				{ { P, 3 }, { 0, 4 }, { K, 3 }, { 0, 10 } }, { { F | P, 3 }, { 0, 10 } },
				{ { P | G, 4 }, { 0, 20 } }, { { F, 6 }, { P | G, 4 }, { 0, 20 } },
				{ { D | K, 3 }, { 0, 12 } }, { { D | B | K, 3 }, { 0, 16 } },
				{ { U | F, 3 }, { 0, 10 }, { K, 3 }, { 0, 24 } }, { { F | K, 3 }, { 0, 12 } },
				{ { K, 3 }, { 0, 4 }, { K, 3 }, { 0, 10 } }, { { G, 18 } }, { { B, 10 } } };
			static const int WEIGHTS[] = { 5, 3, 7, 5, 5, 3, 3, 3, 2, 2, 3, 2, 4, 2 };
			int total = 0;
			for (int w : WEIGHTS) total += w;
			struct bot { const std::vector<step_t> *play = nullptr; size_t i = 0; int left = 0; uint8_t cur = 0; } bots[2];
			for (int f = 0; f < n; f++) {
				for (int k = 0; k < 2; k++) {
					if (!who[k]) continue;
					bot &b = bots[k];
					if (b.left <= 0) {
						if (b.play && ++b.i < b.play->size()) { b.cur = (*b.play)[b.i].m; b.left = (*b.play)[b.i].frames; }
						else if (b.play) { b.play = nullptr; b.cur = 0; b.left = 2 + rnd(7); }
						else {
							int r = rnd(total), j = 0;
							while (r >= WEIGHTS[j]) r -= WEIGHTS[j++];
							b.play = &PLAYS[size_t(j)]; b.i = 0; b.cur = PLAYS[size_t(j)][0].m; b.left = PLAYS[size_t(j)][0].frames;
						}
					}
					b.left--;
					uint8_t i8 = b.cur & 0x37;
					if (b.cur & F) i8 |= k ? 0x80 : 0x40;
					if (b.cur & B) i8 |= k ? 0x40 : 0x80;
					m.m_inputs[1 + k] = uint8_t(~i8);
				}
				step();
			}
			m.m_inputs[1] = m.m_inputs[2] = 0xff;
		}
		else { fprintf(stderr, "customtest: unknown line: %s\n", line.c_str()); return 2; }
	}
	if (hashes) fclose(hashes);
	printf("done at frame %d\n", fno);
	return 0;
}
