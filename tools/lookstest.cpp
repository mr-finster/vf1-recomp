// lookstest: Game > Customize's looks (src/host/looks.h), no ROM, no window: share codes made and read back (every
// field, every row of the moves from every fighter, the 8 fighters; the old versions' codes as rows), a typo or a swapped pair caught, a code from another game of the
// family refused (VF2's, VF3's, VF4's check seeds, VF4's shorter codes), a look's code only on its own fighter, the
// online extra's room (C + the code within src/net's 32 letters), and looks.ini written and read back.
#include "../src/host/looks.h"
#include "../src/host/looks_model.h"
#include <cstdio>
#include <filesystem>
#include <random>
#include <string>

namespace {

int fails = 0;
void check(bool ok, const std::string &what)
{
	if (!ok) { fprintf(stderr, "lookstest: FAIL %s\n", what.c_str()); fails++; }
	else printf("ok   %s\n", what.c_str());
}

// (a look for fighter f: the moves the fighter's own, one fighter's in every row, a random mix, or any fighter in any
// row; tidy, as a code reads it)
looks::Look random_look(std::mt19937 &rng, int f)
{
	looks::Look l;
	l.head = uint8_t(rng() % (looks::CAST + 1));
	for (uint8_t &p : l.part) p = uint8_t(rng() % (looks::CAST + 1));
	switch (rng() % 4) {
	case 0: break;
	case 1: l.row.fill(uint8_t(1 + rng() % looks::FIGHTERS)); break;
	case 2: looks::random_mix(l, f, 1 + int(rng() % 3), uint32_t(rng())); break;
	default: for (uint8_t &r : l.row) r = uint8_t(rng() % (looks::FIGHTERS + 1));
	}
	l.voice = uint8_t(rng() % (looks::FIGHTERS + 1));
	for (uint8_t &c : l.colour) c = uint8_t(rng() % looks::VALUES);
	// (the Moves slots, by command: none, a few or many; the code carries them, online not)
	if (rng() % 3 == 0) { const int n = rng() % 4 == 0 ? int(rng() % looks::CMD_SLOTS) + 1 : int(rng() % 8) + 1; for (int i = 0; i < n; i++) l.slot[rng() % looks::CMD_SLOTS] = uint8_t(1 + rng() % looks::FIGHTERS); }
	looks::moves_tidy(l, f);
	return l;
}

std::string body_of(const std::string &code)
{
	std::string b;
	for (size_t i = 2; i < code.size(); i++) if (code[i] != '-') b += code[i];
	return b;
}

} // namespace

int main()
{
	std::mt19937 rng(1234);
	// ---- round trips ----
	{
		int bad = 0, n = 0;
		for (int f = 0; f < looks::FIGHTERS; f++)
			for (int i = 0; i < 2000; i++) {
				const looks::Look l = random_look(rng, f);
				const std::string code = looks::share_code(f, l);
				int f2 = -1;
				looks::Look l2;
				n++;
				if (!looks::read_code(code, f2, l2) || f2 != f || !(l2 == l)) { if (bad++ < 3) fprintf(stderr, "  %s didn't come back\n", code.c_str()); }
			}
		check(bad == 0, "share codes read back as made: " + std::to_string(n) + " looks, every fighter, every field");
		// (the moves, version 3: every row from every fighter, on every fighter (13 x 8 x 8), every fighter's whole
		// moveset, 30,000 of any fighter in any row; each code read back as made, 24 letters; a row of the fighter's own
		// named by number the same look, one code)
		{
			int bad_moves = 0, n_moves = 0;
			auto trip = [&](looks::Look l, int f) {
				l.slot = {};   // (the rows alone here: a look with Moves slots has a longer code, below)
				looks::moves_tidy(l, f);
				n_moves++;
				const std::string code = looks::share_code(f, l);
				int f2 = -1;
				looks::Look l2;
				if (code.size() != 2 + 24 + 6 || !looks::read_code(code, f2, l2) || f2 != f || !(l2 == l)) { if (bad_moves++ < 3) fprintf(stderr, "  %s didn't come back\n", code.c_str()); }
			};
			for (int f = 0; f < looks::FIGHTERS; f++)
				for (int r = 0; r < looks::MOVE_ROWS; r++)
					for (int c = 0; c < looks::FIGHTERS; c++) {
						looks::Look l = random_look(rng, f);
						l.row[size_t(r)] = uint8_t(c + 1);
						trip(l, f);
					}
			for (int f = 0; f < looks::FIGHTERS; f++)
				for (int c = 0; c < looks::FIGHTERS; c++) {
					looks::Look l = random_look(rng, f);
					l.row.fill(uint8_t(c + 1));
					trip(l, f);
				}
			for (int i = 0; i < 30000; i++) {
				const int f = i % 8;
				looks::Look l = random_look(rng, f);
				for (uint8_t &r : l.row) r = uint8_t(rng() % (looks::FIGHTERS + 1));
				trip(l, f);
			}
			check(bad_moves == 0, "the moves read back: every row from every fighter on every fighter (832), every whole moveset (64), 30,000 of any fighter in any row: " + std::to_string(n_moves) + " codes, 24 letters each");
			looks::Look a;
			a.row[looks::R_KICKS] = 6;   // (Kage's kicks on Lau)
			looks::Look b = a;
			b.row[looks::R_THROWS] = 3;   // (Lau's own throws, by number: the same look)
			int f2 = -1;
			looks::Look back;
			check(looks::share_code(2, a) == looks::share_code(2, b) && looks::read_code(looks::share_code(2, b), f2, back) && back == a && looks::moves_from(back, 2) == -1,
			      "a row of the fighter's own by number: the same look, one code, read back as their own");
		}
		// (the old versions' codes, as rows: version 1's (the first build's: own, each fighter's, Mixed's three dealt in
		// turn), version 2's (moves by groups: one fighter's, two's or three's, in turn, shuffled or set by hand)
		{
			const int f0 = 2;
			looks::Look base = random_look(rng, f0);
			base.row = {};
			int f = -1, bad1 = 0;
			looks::Look l;
			for (unsigned mv = 0; mv <= 8; mv++) {
				const std::string c1 = looks::share_code_v1(2, base, mv, {}, 0);
				looks::Look want = base;
				if (mv) looks::moves_from_groups(want, 1, { uint8_t(mv - 1), 0, 0 }, {});
				looks::moves_tidy(want, 2);
				if (!looks::read_code(c1, f, l) || f != 2 || !(l == want)) bad1++;
			}
			std::array<uint8_t, 13> turn3{};
			for (int g = 0; g < 13; g++) turn3[size_t(g)] = uint8_t(g % 3);
			const std::string mixed = looks::share_code_v1(6, base, 9, { 3, 0, 7 }, 4321);
			looks::Look want = base;
			looks::moves_from_groups(want, 3, { 3, 0, 7 }, turn3);
			looks::moves_tidy(want, 6);
			const bool mixed_ok = looks::read_code(mixed, f, l) && f == 6 && l == want && l.row[looks::R_STANCE] == 4 && l.row[looks::R_KICKS] == 4 && l.row[looks::R_LOW] == 1;
			looks::Look lw;
			looks::moves_from_groups(lw, 3, { 0, 3, 7 }, turn3);
			looks::moves_tidy(lw, 2);
			const bool lau = looks::read_code("LA-8R1S-TTBV-RCGZ-0K97-167C-001T", f, l) && f == 2 && l.row == lw.row && l.head == 3;
			check(bad1 == 0 && mixed_ok && lau, "version 1's codes read as rows: own, each fighter's in every row, Mixed's three as in turn (the first build's Lau, LA-8R1S-...-001T)");
			int bad2 = 0, n2 = 0;
			for (int count = 0; count <= 3; count++)
				for (int i = 0; i < 200; i++) {
					const int fv = i % 8;
					std::array<uint8_t, 3> src{};
					for (int k = 0; k < count; k++) {
						bool used;
						do { src[size_t(k)] = uint8_t(rng() % 8); used = false; for (int j = 0; j < k; j++) used = used || src[size_t(j)] == src[size_t(k)]; } while (used);
					}
					std::array<uint8_t, 13> g{};
					if (count >= 2) for (uint8_t &x : g) x = uint8_t(rng() % count);
					looks::Look b2 = base;
					const std::string c2 = looks::share_code_v2(fv, b2, count, src, count >= 2 ? 2 : 0, g);
					looks::Look w2 = b2;
					looks::moves_from_groups(w2, count, src, g);
					looks::moves_tidy(w2, fv);
					n2++;
					if (!looks::read_code(c2, f, l) || f != fv || !(l == w2)) bad2++;
				}
			// (the last build's own, from tools/customize_check.sh: Lau's with one fighter's, two's, three's, three by hand)
			int real = 0;
			for (const char *c : { "LA-GTTT-TR00-0022-69MG-0000-00EK", "LA-GTTT-TR00-0022-69RT-062K-T0QF", "LA-GTTT-TR00-0022-69WT-GD35-R0WQ", "LA-GTTT-TR00-0022-69WT-MSAZ-F0HV" })
				real += looks::read_code(c, f, l) && f == 2 && !l.as_made() && looks::moves_from(l, 2) != 2;
			check(bad2 == 0 && real == 4, "version 2's codes read as rows (" + std::to_string(n2) + ": one fighter's, two's, three's, groups set by hand), and the last build's four");
		}
		// (online, the handshake's extra: "C" + tag + 24, 27 letters; read back; a release's extras, none of them)
		int bad_online = 0;
		for (int f = 0; f < looks::FIGHTERS; f++)
			for (int i = 0; i < 500; i++) {
				looks::Look l = random_look(rng, f);
				l.rgb = {};
				const std::string x = looks::online_extra(f, l);
				l.slot = {};   // (online: a look plays without its Moves slots, for now: online_extra drops them)
				int f2 = -1;
				looks::Look l2;
				if (x.size() != (l.as_made() ? 1u : 27u) || !looks::read_online_extra(x, f2, l2) || (l.as_made() ? f2 != -1 : (f2 != f || !(l2 == l)))) bad_online++;
			}
		int f3 = 0;
		looks::Look l3;
		const bool refused = !looks::read_online_extra("", f3, l3) && !looks::read_online_extra("R", f3, l3) && !looks::read_online_extra("S1234", f3, l3) && !looks::read_online_extra("X3", f3, l3) &&
		                     !looks::read_online_extra("C=R", f3, l3) && looks::read_online_extra("C", f3, l3) && f3 == -1 && looks::online_extra(2, looks::Look{}) == "C";
		check(bad_online == 0 && refused, "online extras (C + tag + code, 27 letters) read back; a look as made \"C\"; a release's extras aren't one");
		{   // (a colour of the player's own: in a code (and online) the palette's value nearest it, not the one kept with it)
			looks::Look own;
			own.colour = { 0, 0, 1, 1, 0 };
			own.rgb = { 0, 0, 0x01D4A017u, 0x01FF00FFu, 0 };   // (a gold top, magenta bottoms)
			int fo = -1;
			looks::Look back;
			const bool read = looks::read_online_extra(looks::online_extra(1, own), fo, back);
			check(read && fo == 1 && back.colour[2] == 3 && (back.colour[3] == 11 || back.colour[3] == 10) && back.rgb == decltype(back.rgb){},
			      "a colour of one's own goes online as the palette's nearest (gold: " + std::to_string(back.colour[2]) + ", magenta: " + std::to_string(back.colour[3]) + ")");
		}
		const std::string c = looks::share_code(2, looks::Look{});
		int f = -1;
		looks::Look l;
		check(looks::read_code(c, f, l) && f == 2 && l.as_made(), "a look as made has a code too (" + c + ")");
		// (any case, I L O for 1 1 0, spaces and no dashes)
		std::string low;
		for (char ch : looks::share_code(5, random_look(rng, 5))) low += char(tolower(uint8_t(ch)));
		check(looks::read_code(low, f, l), "a code in lower case reads (" + low + ")");
		std::string spaced = looks::share_code(6, random_look(rng, 6));
		for (char &ch : spaced) if (ch == '-') ch = ' ';
		check(looks::read_code(spaced, f, l), "spaces for dashes read");
		looks::Look one;
		one.part[0] = 1;   // (an Akira torso: "0"s and "1"s in the code to type as O and I or L)
		std::string typed = looks::share_code(0, one);
		for (size_t i = 3; i < typed.size(); i++) if (typed[i] == '0') typed[i] = 'O'; else if (typed[i] == '1') typed[i] = 'l';
		looks::Look back;
		check(looks::read_code(typed, f, back) && back == one, "O read as 0 and I/L as 1 (" + typed + ")");
		looks::Look plain = random_look(rng, 2);
		plain.slot = {};
		const std::string sample = looks::share_code(2, plain);
		check(looks::CODE_LETTERS == 24 && body_of(sample).size() == 24 && sample.size() == 2 + 24 + 6, "24 letters in 6 groups of 4 after the tag (" + sample + ")");
		check(1 + 2 + looks::CODE_LETTERS <= 32, "online, C + the tag + the code fits the handshake's 32 letters (src/net MAX_EXTRA)");
		// (the Moves slots: after the 24 letters, groups of 4 with a check of their own; every one given, the longest)
		looks::Look all;
		for (int c = 0; c < looks::CMD_SLOTS; c++) all.slot[size_t(c)] = uint8_t(1 + c % looks::FIGHTERS);
		const std::string longest = looks::share_code(3, all);
		looks::Look back2;
		int f4 = -1;
		check(looks::read_code(longest, f4, back2) && f4 == 3 && back2 == all && looks::online_extra(3, all) == "C",
		      "every Moves slot given: its code read back (" + std::to_string(body_of(longest).size()) + " letters), online none (\"C\": the slots stay offline)");
	}
	// ---- typos caught ----
	{
		const char *digits = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
		long tries = 0, passed = 0, swaps = 0, swaps_passed = 0;
		for (int k = 0; k < 1500; k++) {
			const int f = int(rng() % looks::FIGHTERS);
			const std::string code = looks::share_code(f, random_look(rng, f));
			for (size_t i = 3; i < code.size(); i++) {
				if (code[i] == '-') continue;
				for (const char *d = digits; *d; d++) {
					if (*d == code[i]) continue;
					std::string t = code;
					t[i] = *d;
					int f2;
					looks::Look l2;
					tries++;
					passed += looks::read_code(t, f2, l2);
				}
				size_t j = i + 1;
				while (j < code.size() && code[j] == '-') j++;
				if (j < code.size() && code[j] != code[i]) {
					std::string t = code;
					std::swap(t[i], t[j]);
					int f2;
					looks::Look l2;
					swaps++;
					swaps_passed += looks::read_code(t, f2, l2);
				}
			}
		}
		char b[200];
		snprintf(b, sizeof b, "a wrong letter caught: %ld of %ld read as another look (%.3f%%: the 10-bit check, about 1 in 1024)", passed, tries, 100.0 * passed / tries);
		check(passed * 512 <= tries, b);   // (a 10-bit check: about 1 in 1024; twice that allowed for the sample)
		snprintf(b, sizeof b, "two letters swapped caught: %ld of %ld read as another look (%.3f%%)", swaps_passed, swaps, 100.0 * swaps_passed / swaps);
		check(swaps_passed * 512 <= swaps, b);
	}
	// ---- another fighter's, another game's ----
	{
		int f2;
		looks::Look l2;
		int other_fighter = 0, other_game = 0, n = 0;
		for (int k = 0; k < 2000; k++) {
			const int f = int(rng() % looks::FIGHTERS), g = (f + 1 + int(rng() % 7)) % looks::FIGHTERS;
			const looks::Look l = random_look(rng, f);
			std::string code = looks::share_code(f, l);
			code.replace(0, 2, looks::fighter_tag(g));
			other_fighter += looks::read_code(code, f2, l2);
			for (uint32_t seed : { 0x2F2u, 0x3F3u, 0x2F3u })   // (VF2's, VF3's, VF4's)
				other_game += looks::read_code(looks::share_code_seeded(f, l, seed), f2, l2);
			n++;
		}
		check(other_fighter <= n / 200, "a code on another fighter's tag refused (" + std::to_string(other_fighter) + " of " + std::to_string(n) + " read)");
		check(other_game <= 3 * n / 200, "a code seeded for VF2, VF3 or VF4 refused (" + std::to_string(other_game) + " of " + std::to_string(3 * n) + " read)");
		check(!looks::read_code("SR-4K7Q-9M2P-X3D0", f2, l2) && !looks::read_code("AK-4K7Q-9M2P-X3D0-7AQ2", f2, l2), "VF4's codes (12 and 16 letters) refused");
		check(!looks::read_code("", f2, l2) && !looks::read_code("LA", f2, l2) && !looks::read_code("ZZ-0000-0000-0000-0000-0000-0000", f2, l2), "nothing, a tag alone, an unknown tag refused");
	}
	// ---- looks.ini ----
	{
		looks::Book a;
		a.player = { 2, 3 };
		a.profiles[1].name = "PLAYER1";
		for (int p = 0; p < looks::PROFILES; p++)
			for (int f = 0; f < looks::FIGHTERS; f++) {
				a.profiles[size_t(p)].active[size_t(f)] = uint8_t(rng() % looks::SLOTS);
				for (int s = 0; s < looks::SLOTS; s++)
					if (rng() % 3 == 0) {
						looks::Slot &sl = a.profiles[size_t(p)].slots[size_t(f)][size_t(s)];
						sl.look = random_look(rng, f);
						if (rng() % 4 == 0) sl.look.rgb[rng() % looks::COLOURS] = 0x01000000u | (rng() & 0xffffff);
						if (rng() % 2) sl.name = "LOOK " + std::to_string(s);
					}
			}
		const std::string path = "build/lookstest.ini";
		a.save(path);
		looks::Book b;
		const bool loaded = b.load(path);
		bool same = loaded && a.player == b.player;
		for (int p = 0; p < looks::PROFILES && same; p++)
			same = a.profiles[size_t(p)].name == b.profiles[size_t(p)].name && a.profiles[size_t(p)].active == b.profiles[size_t(p)].active && a.profiles[size_t(p)].slots == b.profiles[size_t(p)].slots;
		check(same, "looks.ini written and read back: 4 profiles, each fighter's 6 looks, names, custom colours, the players' profiles");
		// (each profile's online fighter: kept; none chosen, the first wearing a look)
		looks::Book c;
		c.profiles[0].online = 5;
		c.profiles[0].worn(5) = random_look(rng, 5);
		c.profiles[1].worn(3) = random_look(rng, 3);
		c.save(path);
		looks::Book d;
		d.load(path);
		check(d.profiles[0].online == 5 && d.profiles[0].online_fighter() == 5 && d.profiles[1].online == -1 && d.profiles[1].online_fighter() == 3 && d.profiles[2].online_fighter() == -1,
		      "looks.ini's online fighter kept; none chosen, the first wearing a look; none worn, none");
		{   // (none chosen: the first whose look shows; a look of moves only passed by, unless none shows)
			looks::Profile p;
			p.worn(1).row[looks::R_KICKS] = 4;
			p.worn(4).voice = 2;
			const bool shows = p.online_fighter() == 4;
			p.worn(4) = looks::Look{};
			p.worn(6).colour[looks::C_HAIR] = 3;
			const bool colour = p.online_fighter() == 6;
			p.worn(6) = looks::Look{};
			const bool moves_only = p.online_fighter() == 1;
			p.worn(1) = looks::Look{};
			p.worn(2).slot[10] = 5;
			const bool slot_only = p.online_fighter() == 2 && !p.worn(2).visible();
			check(shows && colour && moves_only && slot_only, "online, none chosen: the first fighter whose look shows (voice, colours), passing one of moves only; moves only when none shows");
		}
		{   // (what this build refuses, from a code or looks.ini: a torso its frame can't carry, left out; then the stance)
			looks::Look l;
			l.part[looks::P_TORSO] = uint8_t(2 * 3 + 1);   // (Wolf's torso, on Pai: too big)
			l.part[looks::P_HANDS] = 5;
			const bool big = looks::size_guard(l, 1) == 1 && looks::fit(l, 1) == 1 && l.part[looks::P_TORSO] == 0 && l.part[looks::P_HANDS] == 5 && !looks::size_guard(l, 1);
			looks::Look k;
			k.row[looks::R_STANCE] = 4;   // (Pai on Wolf's stance: her own torso too small for it)
			k.part[looks::P_TORSO] = uint8_t(2 * 4 + 1);   // (Jeffry's: fits Wolf's frame, kept)
			const bool kept = looks::fit(k, 1) == 0 && k.part[looks::P_TORSO] == 9;
			k.part[looks::P_TORSO] = 0;
			const bool stance = looks::fit(k, 1) == 1 && k.row[looks::R_STANCE] == 0 && !looks::size_guard(k, 1);
			looks::Look both;
			both.row[looks::R_STANCE] = 4;
			both.part[looks::P_TORSO] = uint8_t(2 * 1 + 1);   // (Pai's own, chosen: too small, and her own too)
			const bool two = looks::fit(both, 1) == 2 && !looks::size_guard(both, 1);
			looks::Book b;
			b.profiles[2].slots[1][3].look.part[looks::P_TORSO] = uint8_t(2 * 3 + 1);
			b.profiles[0].worn(3).part[looks::P_TORSO] = uint8_t(2 * 1 + 1);
			const bool book = looks::fit(b) == 2 && looks::fit(b) == 0;
			check(big && kept && stance && two && book, "parts this build refuses left out (a torso too big or small for the frame, then the stance), counted; the rest kept");
		}
		{   // (saved again and again over the file that's there (Windows' std::rename wouldn't replace it), each read back;
			// a save that can't be written (its .new a folder; a disk full: .new to /dev/full) false, the file as it was)
			auto same_as = [&](const looks::Book &x) {
				looks::Book y;
				if (!y.load(path)) return false;
				for (int p = 0; p < looks::PROFILES; p++)
					if (x.profiles[size_t(p)].slots != y.profiles[size_t(p)].slots || x.profiles[size_t(p)].active != y.profiles[size_t(p)].active) return false;
				return true;
			};
			looks::Book e1, e2;
			e1.profiles[0].worn(2) = random_look(rng, 2);
			e2.profiles[0].worn(2) = random_look(rng, 2);
			e2.profiles[1].worn(6) = random_look(rng, 6);
			const bool s1 = e1.save(path), r1 = same_as(e1), s2 = e2.save(path), r2 = same_as(e2);
			std::error_code ec;
			const bool no_new = !std::filesystem::exists(path + ".new", ec);
			check(s1 && r1 && s2 && r2 && no_new, "looks.ini saved twice over itself: each save true, each read back as saved, no .new left");
			std::filesystem::create_directory(path + ".new", ec);
			looks::Book e3;
			e3.profiles[0].worn(4) = random_look(rng, 4);
			const bool s3 = e3.save(path);
			std::filesystem::remove(path + ".new", ec);
			check(!s3 && same_as(e2), "looks.ini not writable (its .new a folder): the save false, the file the last save's");
#ifndef _WIN32
			if (std::filesystem::exists("/dev/full", ec)) {
				std::filesystem::create_symlink("/dev/full", path + ".new", ec);
				const bool s4 = !ec && e3.save(path);
				const bool gone = !std::filesystem::is_symlink(path + ".new", ec);
				std::filesystem::remove(path + ".new", ec);
				check(!ec && !s4 && same_as(e2) && gone, "looks.ini on a full disk (.new to /dev/full: the write's flush fails): the save false, the file the last save's, the .new removed");
			}
#endif
		}
		// (the last build's lines, "look" with the moves by groups: read as rows; and the first's, "slot")
		{
			FILE *o = fopen(path.c_str(), "w");
			fprintf(o, "player1 = 0\nplayer2 = 1\n\nprofile = OLD\nactive = 0 0 1 0 0 0 0 0\n");
			fprintf(o, "look = 2 1 3 11 11 11 11 0 0 0 0 3 1 5 7 2 1 0 2 1 0 2 1 0 2 1 0 2 1 2 1 1 9 3 0 AKIRA-LAU\n");
			fprintf(o, "slot = 6 0 0 0 0 0 0 0 0 0 0 9 3 0 7 4321 0 0 0 0 0 0 MIXED\n");
			fprintf(o, "build = 5 2 0 0 0 0 0 0 0 0 0 0 0 3 0 4 1 0 0 0 0 0 0 0 2 0 0 0 0 0 ROWS\n");   // (0010's lines)
			fclose(o);
			looks::Book e;
			e.load(path);
			looks::Look w1, w2;
			std::array<uint8_t, 13> g1{};
			const uint8_t gv[13] = { 1, 0, 2, 1, 0, 2, 1, 0, 2, 1, 0, 2, 1 };
			for (int i = 0; i < 13; i++) g1[size_t(i)] = gv[i];
			looks::moves_from_groups(w1, 3, { 1, 5, 7 }, g1);
			looks::moves_tidy(w1, 2);
			std::array<uint8_t, 13> t3{};
			for (int i = 0; i < 13; i++) t3[size_t(i)] = uint8_t(i % 3);
			looks::moves_from_groups(w2, 3, { 3, 0, 7 }, t3);
			looks::moves_tidy(w2, 6);
			const looks::Look &o1 = e.profiles[0].slots[2][1].look, &o2 = e.profiles[0].slots[6][0].look;
			const looks::Look &o3 = e.profiles[0].slots[5][2].look;
			check(o1.row == w1.row && o1.head == 3 && o1.voice == 2 && e.profiles[0].slots[2][1].name == "AKIRA-LAU" && o2.row == w2.row && e.profiles[0].slots[6][0].name == "MIXED" &&
			      o3.row[looks::R_KICKS] == 3 && o3.row[looks::R_THROWS] == 4 && o3.row[looks::R_SPECIALS] == 1 && o3.voice == 2 && e.profiles[0].slots[5][2].name == "ROWS",
			      "looks.ini's old lines read as rows: \"look\" (moves by groups), the first layout's \"slot\" (Mixed), 0010's \"build\"");
		}
		std::remove(path.c_str());
		looks::Book none;
		check(!none.load("build/no-such-looks.ini") && !none.any(), "no looks.ini: nothing worn, every fighter as made");
	}
	{   // (random_mix's xorshift once stuck at 0: seed 0x74597a89 drew forever; now a mix like any, every row one of n)
		looks::Look l;
		looks::random_mix(l, 2, 2, 0x74597a89u);
		int givers = 0;
		bool seen[looks::FIGHTERS + 1] = {};
		for (uint8_t r : l.row) if (r && !seen[r]) seen[r] = true, givers++;
		check(givers >= 1 && givers <= 2, "random_mix with seed 0x74597a89 (its stream was stuck at 0): made, two fighters' rows at most");
	}
	if (fails) { fprintf(stderr, "lookstest: %d failed\n", fails); return 1; }
	printf("lookstest: all passed\n");
	return 0;
}
