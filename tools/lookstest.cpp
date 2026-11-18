// lookstest: Game > Customize's looks (src/host/looks.h), no ROM, no window: share codes made and read back (every
// field, a mixed moveset's dealing, the 8 fighters), a typo or a swapped pair caught, a code from another game of the
// family refused (VF2's, VF3's, VF4's check seeds, VF4's shorter codes), a look's code only on its own fighter, the
// online extra's room (C + the code within src/net's 32 letters), and looks.ini written and read back.
#include "../src/host/looks.h"
#include <cstdio>
#include <random>
#include <string>

namespace {

int fails = 0;
void check(bool ok, const std::string &what)
{
	if (!ok) { fprintf(stderr, "lookstest: FAIL %s\n", what.c_str()); fails++; }
	else printf("ok   %s\n", what.c_str());
}

looks::Look random_look(std::mt19937 &rng)
{
	looks::Look l;
	l.head = uint8_t(rng() % (looks::CAST + 1));
	for (uint8_t &p : l.part) p = uint8_t(rng() % (looks::CAST + 1));
	// (the moves: from none to three fighters, none twice; dealt in turn, shuffled, or each group chosen)
	l.count = uint8_t(rng() % 4);
	for (int k = 0; k < l.count; k++) {
		bool used;
		do {
			l.src[size_t(k)] = uint8_t(rng() % 8);
			used = false;
			for (int j = 0; j < k; j++) used = used || l.src[size_t(j)] == l.src[size_t(k)];
		} while (used);
	}
	if (l.count >= 2) {
		const unsigned how = rng() % 3;
		if (how == 0) looks::deal_in_turn(l);
		else if (how == 1) looks::deal_shuffled(l, uint32_t(rng()));
		else { l.dealt = looks::DEALT_CUSTOM; for (uint8_t &g : l.group) g = uint8_t(rng() % l.count); }
	}
	l.voice = uint8_t(rng() % (looks::FIGHTERS + 1));
	for (uint8_t &c : l.colour) c = uint8_t(rng() % looks::VALUES);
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
				const looks::Look l = random_look(rng);
				const std::string code = looks::share_code(f, l);
				int f2 = -1;
				looks::Look l2;
				n++;
				if (!looks::read_code(code, f2, l2) || f2 != f || !(l2 == l)) { if (bad++ < 3) fprintf(stderr, "  %s didn't come back\n", code.c_str()); }
			}
		check(bad == 0, "share codes read back as made: " + std::to_string(n) + " looks, every fighter, every field");
		// (the moves, version 2: every count, every dealing, every custom mix of two sources' 13 groups (2^13), and 30,000
		// of three's; each code read back as made, 24 letters)
		{
			int bad_moves = 0, n_moves = 0;
			auto trip = [&](const looks::Look &l, int f) {
				n_moves++;
				const std::string code = looks::share_code(f, l);
				int f2 = -1;
				looks::Look l2;
				if (code.size() != 2 + 24 + 6 || !looks::read_code(code, f2, l2) || f2 != f || !(l2 == l)) { if (bad_moves++ < 3) fprintf(stderr, "  %s didn't come back\n", code.c_str()); }
			};
			for (int count = 0; count <= 3; count++)
				for (int dealt = 0; dealt < 3; dealt++) {
					looks::Look l = random_look(rng);
					l.count = uint8_t(count);
					l.src = { 2, 5, 7 };
					if (dealt == 0) looks::deal_in_turn(l);
					else if (dealt == 1) looks::deal_shuffled(l, uint32_t(rng()));
					else if (count >= 2) { l.dealt = looks::DEALT_CUSTOM; for (uint8_t &g : l.group) g = uint8_t(rng() % count); }
					looks::moves_tidy(l);
					trip(l, int(rng() % 8));
				}
			for (uint32_t mask = 0; mask < (1u << looks::MOVE_GROUPS); mask++) {
				looks::Look l = random_look(rng);
				l.count = 2, l.src = { 3, 0, 0 };
				l.src[1] = uint8_t(4 + rng() % 4);
				l.dealt = looks::DEALT_CUSTOM;
				for (int g = 0; g < looks::MOVE_GROUPS; g++) l.group[size_t(g)] = uint8_t(mask >> g & 1);
				trip(l, int(mask % 8));
			}
			for (int i = 0; i < 30000; i++) {
				looks::Look l = random_look(rng);
				l.count = 3, l.src = { 1, 6, 4 };
				l.dealt = looks::DEALT_CUSTOM;
				for (uint8_t &g : l.group) g = uint8_t(rng() % 3);
				trip(l, i % 8);
			}
			check(bad_moves == 0, "the moves read back: every count (own, 1-3), dealt in turn, shuffled or custom, every custom mix of two (8,192), 30,000 of three: " + std::to_string(n_moves) + " codes, 24 letters each");
			// (one code a look: the same groups dealt in turn and set by hand are two looks, two codes; in turn's groups
			// never another's)
			looks::Look a = random_look(rng);
			a.count = 3, a.src = { 0, 1, 2 };
			looks::deal_in_turn(a);
			looks::Look b = a;
			b.dealt = looks::DEALT_CUSTOM;
			check(looks::share_code(5, a) != looks::share_code(5, b), "in turn's groups set by hand: Custom, another code");
		}
		// (version 1's codes, the first build's: read as they were made, one fighter's moves, or Mixed's three in turn)
		{
			looks::Look base = random_look(rng);
			base.count = 0;
			looks::moves_tidy(base);
			int f = -1, bad1 = 0;
			looks::Look l;
			for (unsigned mv = 0; mv <= 8; mv++) {
				const std::string c1 = looks::share_code_v1(2, base, mv, {}, 0);
				looks::Look want = base;
				if (mv) want.count = 1, want.src[0] = uint8_t(mv - 1);
				if (!looks::read_code(c1, f, l) || f != 2 || !(l == want)) bad1++;
			}
			const std::string mixed = looks::share_code_v1(6, base, 9, { 3, 0, 7 }, 4321);
			looks::Look want = base;
			want.count = 3, want.src = { 3, 0, 7 };
			looks::deal_in_turn(want);
			const bool mixed_ok = looks::read_code(mixed, f, l) && f == 6 && l == want;
			const bool lau = looks::read_code("LA-8R1S-TTBV-RCGZ-0K97-167C-001T", f, l) && f == 2 && l.count == 3 && l.src == std::array<uint8_t, 3>{ 0, 3, 7 } && l.dealt == looks::DEALT_IN_TURN && l.head == 3;
			check(bad1 == 0 && mixed_ok && lau, "version 1's codes read: own, each fighter's, Mixed's three dealt in turn (the first build's Lau, LA-8R1S-...-001T)");
		}
		// (online, the handshake's extra: "C" + tag + 24, 27 letters; read back; a release's extras, none of them)
		int bad_online = 0;
		for (int f = 0; f < looks::FIGHTERS; f++)
			for (int i = 0; i < 500; i++) {
				looks::Look l = random_look(rng);
				l.rgb = {};
				const std::string x = looks::online_extra(f, l);
				int f2 = -1;
				looks::Look l2;
				if (x.size() != (l.as_made() ? 1u : 27u) || !looks::read_online_extra(x, f2, l2) || (l.as_made() ? f2 != -1 : (f2 != f || !(l2 == l)))) bad_online++;
			}
		int f3 = 0;
		looks::Look l3;
		const bool refused = !looks::read_online_extra("", f3, l3) && !looks::read_online_extra("R", f3, l3) && !looks::read_online_extra("S1234", f3, l3) && !looks::read_online_extra("X3", f3, l3) &&
		                     !looks::read_online_extra("C=R", f3, l3) && looks::read_online_extra("C", f3, l3) && f3 == -1 && looks::online_extra(2, looks::Look{}) == "C";
		check(bad_online == 0 && refused, "online extras (C + tag + code, 27 letters) read back; a look as made \"C\"; a release's extras aren't one");
		const std::string c = looks::share_code(2, looks::Look{});
		int f = -1;
		looks::Look l;
		check(looks::read_code(c, f, l) && f == 2 && l.as_made(), "a look as made has a code too (" + c + ")");
		// (any case, I L O for 1 1 0, spaces and no dashes)
		std::string low;
		for (char ch : looks::share_code(5, random_look(rng))) low += char(tolower(uint8_t(ch)));
		check(looks::read_code(low, f, l), "a code in lower case reads (" + low + ")");
		std::string spaced = looks::share_code(6, random_look(rng));
		for (char &ch : spaced) if (ch == '-') ch = ' ';
		check(looks::read_code(spaced, f, l), "spaces for dashes read");
		looks::Look one;
		one.part[0] = 1;   // (an Akira torso: "0"s and "1"s in the code to type as O and I or L)
		std::string typed = looks::share_code(0, one);
		for (size_t i = 3; i < typed.size(); i++) if (typed[i] == '0') typed[i] = 'O'; else if (typed[i] == '1') typed[i] = 'l';
		looks::Look back;
		check(looks::read_code(typed, f, back) && back == one, "O read as 0 and I/L as 1 (" + typed + ")");
		const std::string sample = looks::share_code(2, random_look(rng));
		check(looks::CODE_LETTERS == 24 && body_of(sample).size() == 24 && sample.size() == 2 + 24 + 6, "24 letters in 6 groups of 4 after the tag (" + sample + ")");
		check(1 + 2 + looks::CODE_LETTERS <= 32, "online, C + the tag + the code fits the handshake's 32 letters (src/net MAX_EXTRA)");
	}
	// ---- typos caught ----
	{
		const char *digits = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
		long tries = 0, passed = 0, swaps = 0, swaps_passed = 0;
		for (int k = 0; k < 1500; k++) {
			const int f = int(rng() % looks::FIGHTERS);
			const std::string code = looks::share_code(f, random_look(rng));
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
			const looks::Look l = random_look(rng);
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
						sl.look = random_look(rng);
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
		c.profiles[0].worn(5) = random_look(rng);
		c.profiles[1].worn(3) = random_look(rng);
		c.save(path);
		looks::Book d;
		d.load(path);
		check(d.profiles[0].online == 5 && d.profiles[0].online_fighter() == 5 && d.profiles[1].online == -1 && d.profiles[1].online_fighter() == 3 && d.profiles[2].online_fighter() == -1,
		      "looks.ini's online fighter kept; none chosen, the first wearing a look; none worn, none");
		std::remove(path.c_str());
		looks::Book none;
		check(!none.load("build/no-such-looks.ini") && !none.any(), "no looks.ini: nothing worn, every fighter as made");
	}
	if (fails) { fprintf(stderr, "lookstest: %d failed\n", fails); return 1; }
	printf("lookstest: all passed\n");
	return 0;
}
