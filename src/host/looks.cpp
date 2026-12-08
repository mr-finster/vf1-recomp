// Game > Customize's saved looks (looks.h)
#include "looks.h"
#include "safe_file.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace looks {

Book::Book()
{
	for (int p = 0; p < PROFILES; p++) profiles[size_t(p)].name = "PLAYER " + std::to_string(p + 1);
}

namespace {

// (how many numbers a line's value starts with: a slot line's layout by its length)
int count_numbers(const std::string &v)
{
	int n = 0;
	for (const char *q = v.c_str();; n++) {
		char *e;
		strtol(q, &e, 10);
		if (e == q) break;
		q = e;
	}
	return n;
}

std::string trim(const std::string &s)
{
	const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// The cast, by number - 1 (looks.h): each character's costume A (player 1's at the select, the select's table fd2f1b)
// then B (player 2's, fd2f24); then the cut characters' two, then Dural and the Koskol brothers (one record each)
struct Member { uint32_t rec; const char *name; const char *character; bool b; };
const Member CAST_LIST[CAST] = {
	{ 0xfd4f99, "Akira", "AKIRA", false }, { 0xfd3f6f, "Akira", "AKIRA", true }, { 0xfd3987, "Pai", "PAI", false }, { 0xfd40e5, "Pai", "PAI", true },
	{ 0xfd2f45, "Lau", "LAU", false }, { 0xfd46cd, "Lau", "LAU", true }, { 0xfd3525, "Wolf", "WOLF", false }, { 0xfd4b2f, "Wolf", "WOLF", true },
	{ 0xfd3b05, "Jeffry", "JEFFRY", false }, { 0xfd4263, "Jeffry", "JEFFRY", true }, { 0xfd3231, "Kage", "KAGE", false }, { 0xfd454f, "Kage", "KAGE", true },
	{ 0xfd3811, "Sarah", "SARAH", false }, { 0xfd43d9, "Sarah", "SARAH", true }, { 0xfd49b9, "Jacky", "JACKY", false }, { 0xfd30bb, "Jacky", "JACKY", true },
	{ 0xfd33af, "Siba", "SIBA", false }, { 0xfd4843, "Siba", "SIBA", true }, { 0xfd3c7b, "Jeff", "JEFF", false }, { 0xfd4ca5, "Jeff", "JEFF", true },
	{ 0xfd3df9, "Takeru", "TAKERU", false }, { 0xfd4e23, "Takeru", "TAKERU", true },
	{ 0xfd369b, "Dural", "DURAL", false }, { 0xfd510f, "Rekka", "REKKA", false }, { 0xfd5285, "Score", "SCORE", false }, { 0xfd53fb, "Aeon", "AEON", false } };

// The select's eight: their names, the game's, their numbers (+0c) and the share codes' tags (VF4's where the same)
const char *const NAMES[FIGHTERS] = { "Akira", "Pai", "Lau", "Wolf", "Jeffry", "Kage", "Sarah", "Jacky" };
const char *const CHARACTERS[FIGHTERS] = { "AKIRA", "PAI", "LAU", "WOLF", "JEFFRY", "KAGE", "SARAH", "JACKY" };
const int IDS[FIGHTERS] = { 11, 7, 0, 4, 8, 2, 6, 1 };
const char *const TAGS[FIGHTERS] = { "AK", "PA", "LA", "WO", "JE", "KA", "SR", "JA" };

// Each colour row's 15 values (1-15; 0 is as made): skin tones then a few fantasy ones; hair's natural colours then
// bright ones; the clothes' (top, bottoms, shoes) a wheel, then white, grey, black and brown
const int32_t PALETTES[3][VALUES - 1] = {
	{ 0xf6d7c3, 0xeec1a0, 0xe0a882, 0xc98e64, 0xa96f48, 0x8a5636, 0x6a3e26, 0x4a2a1a, 0x9ec9e8, 0x7fbf7f, 0xb0b0b8, 0xb48ad8, 0xd86a6a, 0xe8c050, 0xf4f4f4 },
	{ 0x141414, 0x3a2416, 0x6a4426, 0x8a3c1e, 0xc8963c, 0xe8d27a, 0xf0ead8, 0x8c8c8c, 0xd02424, 0xe86a1a, 0xe85aa8, 0x8a3ad0, 0x2a58d8, 0x1ea0a0, 0x3ab83a },
	{ 0xd02020, 0xe87a1a, 0xe8c81a, 0x7cc828, 0x1f8f3a, 0x1aa0a0, 0x3aa0e8, 0x2040c8, 0x1a2a68, 0x7a2ac8, 0xe85aa8, 0xf0f0f0, 0x8a8a8a, 0x202020, 0x7a4a22 } };

} // namespace

uint32_t cast_record(int n) { return n >= 1 && n <= CAST ? CAST_LIST[n - 1].rec : 0; }
std::string cast_name(int n) { return n >= 1 && n <= CAST ? std::string(CAST_LIST[n - 1].name) + (CAST_LIST[n - 1].b ? " 2P" : "") : std::string(); }
const char *cast_character(int n) { return n >= 1 && n <= CAST ? CAST_LIST[n - 1].character : ""; }
const char *fighter_name(int f) { return f >= 0 && f < FIGHTERS ? NAMES[f] : ""; }
const char *fighter_character(int f) { return f >= 0 && f < FIGHTERS ? CHARACTERS[f] : ""; }
int fighter_id(int f) { return f >= 0 && f < FIGHTERS ? IDS[f] : -1; }
const char *fighter_tag(int f) { return f >= 0 && f < FIGHTERS ? TAGS[f] : ""; }
int32_t palette(int row, int value)
{
	if (row < 0 || row >= COLOURS || value < 1 || value >= VALUES) return -1;
	return PALETTES[std::min(row, 2)][value - 1];
}
uint32_t colour_of(const Look &l, int row)
{
	if (row < 0 || row >= COLOURS) return 0;
	if (l.rgb[size_t(row)]) return 0x01000000u | (l.rgb[size_t(row)] & 0xffffff);
	const int32_t c = palette(row, l.colour[size_t(row)]);
	return c < 0 ? 0 : 0x01000000u | uint32_t(c);
}

bool Book::load(const std::string &path)
{
	FILE *f = fopen(path.c_str(), "r");
	if (!f) return false;
	char line[2048];
	int at = -1;   // (the profile being read)
	while (fgets(line, sizeof line, f)) {
		const std::string l = line;
		const size_t eq = l.find('=');
		if (eq == std::string::npos || l[0] == '#') continue;
		const std::string k = trim(l.substr(0, eq)), v = trim(l.substr(eq + 1));
		if (k == "player1" || k == "player2") player[k == "player2"] = std::clamp(atoi(v.c_str()), 0, PROFILES - 1);
		else if (k == "profile") { if (++at < PROFILES) profiles[size_t(at)].name = v.substr(0, MAX_NAME); }
		else if (at < 0 || at >= PROFILES) continue;
		else if (k == "online") profiles[size_t(at)].online = std::clamp(atoi(v.c_str()), -1, FIGHTERS - 1);
		else if (k == "active") {
			const char *q = v.c_str();
			for (int i = 0; i < FIGHTERS; i++) {
				char *e;
				const long n = strtol(q, &e, 10);
				if (e == q) break;
				profiles[size_t(at)].active[size_t(i)] = uint8_t(std::clamp<long>(n, 0, SLOTS - 1));
				q = e;
			}
		}
		else if (k == "random") profiles[size_t(at)].random_lock = uint8_t(std::clamp(atoi(v.c_str()), 0, 2));
		else if (k == "build" || k == "look" || (k == "slot" && count_numbers(v) >= 2 + 1 + PARTS + MOVE_ROWS + 1 + COLOURS)) {
			// slot (VF4's shape; build, 0010's): fighter, slot, head, 8 parts, 13 rows of moves, voice, 5 colours, name.
			// (look, the layout before the rows: fighter, slot, head, 8 parts, the moves' count, 3 sources, dealing, 13
			// groups, voice, 5 colours, name; a slot line of the first layout's has fewer numbers: below)
			const bool rows = k != "look";
			const int N = rows ? 2 + 1 + PARTS + MOVE_ROWS + 1 + COLOURS : 2 + 1 + PARTS + 1 + 3 + 1 + 13 + 1 + COLOURS;
			long x[64];
			const char *q = v.c_str();
			int n = 0;
			for (; n < N; n++) {
				char *e;
				x[n] = strtol(q, &e, 10);
				if (e == q) break;
				q = e;
			}
			if (n < N || x[0] < 0 || x[0] >= FIGHTERS || x[1] < 0 || x[1] >= SLOTS) continue;
			Slot &s = profiles[size_t(at)].slots[size_t(x[0])][size_t(x[1])];
			Look &lk = s.look;
			int i = 2;
			lk.head = uint8_t(std::clamp<long>(x[i++], 0, CAST));
			for (uint8_t &p : lk.part) p = uint8_t(std::clamp<long>(x[i++], 0, CAST));
			if (rows) for (uint8_t &r : lk.row) r = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS));
			else {
				const int count = int(std::clamp<long>(x[i++], 0, 3));
				std::array<uint8_t, 3> src{};
				for (uint8_t &m : src) m = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS - 1));
				i++;   // (the dealing: its groups below)
				std::array<uint8_t, 13> group{};
				for (uint8_t &g : group) g = uint8_t(std::clamp<long>(x[i++], 0, 2));
				moves_from_groups(lk, count, src, group);
			}
			lk.voice = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS));
			for (uint8_t &c : lk.colour) c = uint8_t(std::clamp<long>(x[i++], 0, VALUES - 1));
			moves_tidy(lk, int(x[0]));
			s.name = trim(q).substr(0, MAX_NAME);
		}
		else if (k == "slot") {   // (the first layout's, before moves by groups: 22 numbers) fighter, slot, head, 8 parts, moves, 3 mixed, deal, voice, 5 colours, name
			constexpr int N = 2 + 1 + PARTS + 1 + 3 + 1 + 1 + COLOURS;
			long x[N];
			const char *q = v.c_str();
			int n = 0;
			for (; n < N; n++) {
				char *e;
				x[n] = strtol(q, &e, 10);
				if (e == q) break;
				q = e;
			}
			if (n < N || x[0] < 0 || x[0] >= FIGHTERS || x[1] < 0 || x[1] >= SLOTS) continue;
			Slot &s = profiles[size_t(at)].slots[size_t(x[0])][size_t(x[1])];
			Look &lk = s.look;
			int i = 2;
			lk.head = uint8_t(std::clamp<long>(x[i++], 0, CAST));
			for (uint8_t &p : lk.part) p = uint8_t(std::clamp<long>(x[i++], 0, CAST));
			const long moves = std::clamp<long>(x[i++], 0, FIGHTERS + 1);
			std::array<uint8_t, 3> mix{};
			for (uint8_t &m : mix) m = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS - 1));
			i++;   // (its deal: none now)
			lk.voice = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS));
			for (uint8_t &c : lk.colour) c = uint8_t(std::clamp<long>(x[i++], 0, VALUES - 1));
			// (one fighter's moves: theirs in every row; Mixed's three: three, as dealt in turn)
			if (moves >= 1 && moves <= FIGHTERS) moves_from_groups(lk, 1, { uint8_t(moves - 1), 0, 0 }, {});
			if (moves == FIGHTERS + 1 && mix[0] != mix[1] && mix[0] != mix[2] && mix[1] != mix[2]) {
				std::array<uint8_t, 13> g{};
				for (int j = 0; j < 13; j++) g[size_t(j)] = uint8_t(j % 3);
				moves_from_groups(lk, 3, mix, g);
			}
			moves_tidy(lk, int(x[0]));
			s.name = trim(q).substr(0, MAX_NAME);
		}
		else if (k == "moves") {   // fighter, slot, then each Moves slot given: command:fighter (model1's commands, 0-236; the select's + 1)
			int fi = -1, si = -1, n = 0;
			if (sscanf(v.c_str(), "%d %d %n", &fi, &si, &n) < 2 || fi < 0 || fi >= FIGHTERS || si < 0 || si >= SLOTS) continue;
			Look &lk = profiles[size_t(at)].slots[size_t(fi)][size_t(si)].look;
			for (const char *q = v.c_str() + n; *q;) {
				int c = -1, w = -1, used = 0;
				if (sscanf(q, " %d:%d%n", &c, &w, &used) != 2) break;
				if (c >= 0 && c < CMD_SLOTS && w >= 1 && w <= FIGHTERS) lk.slot[size_t(c)] = uint8_t(w);
				q += used;
			}
		}
		else if (k == "rgb") {   // fighter, slot, each colour of the player's own: RRGGBB, or - for none
			int fi = -1, si = -1, n = 0;
			if (sscanf(v.c_str(), "%d %d %n", &fi, &si, &n) < 2 || fi < 0 || fi >= FIGHTERS || si < 0 || si >= SLOTS) continue;
			Look &lk = profiles[size_t(at)].slots[size_t(fi)][size_t(si)].look;
			const char *q = v.c_str() + n;
			for (int i = 0; i < COLOURS && *q; i++) {
				while (*q == ' ') q++;
				char *e;
				const unsigned long c = strtoul(q, &e, 16);
				lk.rgb[size_t(i)] = e - q == 6 ? 0x01000000u | uint32_t(c & 0xFFFFFF) : 0;
				q = e == q ? q + 1 : e;
			}
		}
	}
	fclose(f);
	return true;
}

bool Book::save(const std::string &path) const
{
	// (the whole file made first, then written once beside the old one, through to the disk, and swapped in: every
	// step checked; on any failure the old file's left as it was and false said, the caller tells the player)
	std::string text;
	auto put = [&text](const char *fmt, auto... a) {
		if constexpr (sizeof...(a) == 0) text += fmt;
		else {
			char buf[512];
			const int n = snprintf(buf, sizeof buf, fmt, a...);
			if (n > 0) text.append(buf, size_t(std::min(n, int(sizeof buf) - 1)));
		}
	};
	put("# Game > Customize's looks: each profile, its look worn by each fighter (active: Akira, Pai, Lau, Wolf, Jeffry,\n");
	put("# Kage, Sarah, Jacky), and its looks (slot = fighter, slot, head, 8 parts (torso, upper arms, forearms, hands,\n");
	put("# hips, thighs, shins, feet), 13 rows of moves (stance, punches, kicks, low attacks, throws, specials, jumping\n");
	put("# attacks, dashes, dash attacks, rising attacks, lunges, back flips, pounces and down attacks: 0 own, 1-8 a\n");
	put("# fighter's), voice, 5 colours (skin, hair, top, bottoms, shoes), name; rgb = fighter, slot, each colour's own:\n");
	put("# RRGGBB or -; online = the fighter whose look goes online; random = 0 everything, 1 looks, 2 moves; moves =\n");
	put("# fighter, slot, each Moves slot given another's move: command:fighter (the game's commands, 0-236; 1-8))\n");
	put("player1 = %d\nplayer2 = %d\n", player[0], player[1]);
	for (const Profile &p : profiles) {
		put("\nprofile = %s\nactive =", p.name.c_str());
		for (uint8_t a : p.active) put(" %d", a);
		put("\n");
		if (p.online >= 0) put("online = %d\n", p.online);
		if (p.random_lock) put("random = %d\n", p.random_lock);
		for (int fi = 0; fi < FIGHTERS; fi++)
			for (int si = 0; si < SLOTS; si++)
				if (const Slot &s = p.slots[size_t(fi)][size_t(si)]; !(s == Slot{})) {
					const Look &l = s.look;
					put("slot = %d %d %d", fi, si, l.head);
					for (uint8_t x : l.part) put(" %d", x);
					for (uint8_t r : l.row) put(" %d", r);
					put(" %d", l.voice);
					for (uint8_t c : l.colour) put(" %d", c);
					put(" %s\n", s.name.c_str());
					if (slots_set(l.slot)) {
						put("moves = %d %d", fi, si);
						for (int c = 0; c < CMD_SLOTS; c++) if (l.slot[size_t(c)]) put(" %d:%d", c, l.slot[size_t(c)]);
						put("\n");
					}
					if (std::any_of(l.rgb.begin(), l.rgb.end(), [](uint32_t c) { return c != 0; })) {
						put("rgb = %d %d", fi, si);
						for (uint32_t c : l.rgb) c ? put(" %06X", unsigned(c & 0xFFFFFF)) : put(" -");
						put("\n");
					}
				}
	}
	const std::string tmp = path + ".new";
	FILE *f = fopen(tmp.c_str(), "w");
	if (!f) return false;
	const bool written = fwrite(text.data(), 1, text.size(), f) == text.size();
	const bool flushed = written && flush_to_disk(f);
	if (fclose(f) != 0 || !flushed) { std::error_code ec; std::filesystem::remove(tmp, ec); return false; }
	return replace_file(path, tmp);
}

std::array<Look, FIGHTERS> Book::worn_by(int pl) const
{
	std::array<Look, FIGHTERS> out{};
	const Profile &p = profiles[size_t(std::clamp(player[size_t(pl & 1)], 0, PROFILES - 1))];
	for (int f = 0; f < FIGHTERS; f++) out[size_t(f)] = p.worn(f);
	return out;
}

int Profile::online_fighter() const
{
	if (online >= 0 && online < FIGHTERS && !worn(online).as_made()) return online;
	// (not chosen: the first whose look shows (its head, a part, a colour or the voice), else the first wearing one at
	// all (only its moves))
	for (int f = 0; f < FIGHTERS; f++) if (worn(f).visible()) return f;
	for (int f = 0; f < FIGHTERS; f++) if (!worn(f).as_made()) return f;
	return -1;
}

bool Book::any() const
{
	for (int pl = 0; pl < 2; pl++)
		for (const Look &l : worn_by(pl))
			if (!l.as_made()) return true;
	return false;
}

// ---- the moves ----

void moves_tidy(Look &l, int fighter)
{
	for (uint8_t &r : l.row)
		if (r > FIGHTERS || r == fighter + 1) r = 0;
	for (uint8_t &v : l.slot)
		if (v > FIGHTERS) v = 0;
}

int moves_from(const Look &l, int fighter)
{
	if (slots_set(l.slot)) return -1;   // (a slot given: a mix)
	const int first = row_fighter(l, fighter, 0);
	for (int r = 1; r < MOVE_ROWS; r++)
		if (row_fighter(l, fighter, r) != first) return -1;
	return first;
}

void moves_from_groups(Look &l, int count, const std::array<uint8_t, 3> &src, const std::array<uint8_t, 13> &group)
{
	l.row = {};
	if (count < 1) return;
	auto of = [&](int k) { return uint8_t(src[size_t(std::clamp(k, 0, count - 1))] % FIGHTERS + 1); };
	l.row.fill(of(0));   // (the stance and base, the punches, the throws and specials: the first's)
	if (count < 2) return;
	// (the old groups: kicks, low attacks, the extras, jumping punches, jumping kicks, walk, dashes, rising kicks, dash
	// attacks, pounces, lunges, back flips, down attacks; each to its row, the jumping kicks' and down attacks' rows
	// shared, the punches' first, the walk the stance's)
	static const int ROW_OF[13] = { R_KICKS, R_LOW, -1, R_JUMP, -1, -1, R_DASH, R_RISING, R_DASH_ATTACK, R_DOWN, R_LUNGE, R_FLIP, -1 };
	for (int g = 0; g < 13; g++)
		if (ROW_OF[g] >= 0) l.row[size_t(ROW_OF[g])] = of(group[size_t(g)]);
}

void random_mix(Look &l, int fighter, int n, uint32_t seed)
{
	uint32_t x = seed * 2654435761u ^ 0x9e3779b9u;
	if (!x) x = 1;   // (xorshift's one stuck state: seed 0x74597a89 made it 0, and the draws below never ended)
	auto next = [&](uint32_t k) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return int(x % k); };
	n = std::clamp(n, 1, 3);
	int who[3];
	for (int i = 0; i < n; i++) {
		bool used;
		do {
			who[i] = next(FIGHTERS);
			used = false;
			for (int j = 0; j < i; j++) used = used || who[j] == who[i];
		} while (used);
	}
	for (uint8_t &r : l.row) r = uint8_t(who[next(uint32_t(n))] + 1);
	for (int i = 0; i < n; i++)   // (each at least once: in place of a row of one who has more than one)
		if (std::find(l.row.begin(), l.row.end(), uint8_t(who[i] + 1)) == l.row.end()) {
			int r;
			do r = next(MOVE_ROWS); while (std::count(l.row.begin(), l.row.end(), l.row[size_t(r)]) < 2);
			l.row[size_t(r)] = uint8_t(who[i] + 1);
		}
	moves_tidy(l, fighter);
}

// ---- share codes ----

namespace {
const char *const DIGITS = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // (Crockford's: no I, L, O, U)
constexpr uint32_t SEED = 0x1F1;   // (VF1's: VF2 0x2F2, VF3 0x3F3, VF4 0x2F3, so a code pasted into the wrong game fails)
// 24 letters: 110 bits, then the check (10). The most significant bit first: the letters read from the top. Version 1
// (the first build's): version (2 bits), head (5), the 8 parts (5 each), moves (4: 0 own, 1-8 a fighter's, 9 Mixed),
// Mixed's three (3 each), its deal (16), voice (4), the 5 colours (4 each): 100 bits, 10 spare (0). Version 2 (moves
// by groups): version (2), head (5), the 8 parts (5 each), voice (4), the 5 colours (4 each), then the moves: the
// count (2), the 3 sources (3 each), the dealing (2), the 13 groups' sources as one number in base 3 (21 bits): 105
// bits, 5 spare (0). Version 3 (rows): version (2), head (5), the 8 parts (5 each), voice (4), the 5 colours (4 each),
// then each of the 13 rows' fighter (3 each: the select's 0-7, the fighter's own their own number): 110 bits, none
// spare. C + tag + the 24 letters, 27, online
constexpr int NBITS = 110;
using u128 = unsigned __int128;
u128 pack_v1(const Look &l, unsigned moves, const std::array<uint8_t, 3> &mix, uint16_t deal)
{
	u128 v = 1;
	auto put = [&](unsigned x, int bits) { v = v << bits | (x & ((1u << bits) - 1)); };
	put(l.head, 5);
	for (uint8_t p : l.part) put(p, 5);
	put(moves, 4);
	for (uint8_t m : mix) put(m, 3);
	put(deal, 16);
	put(l.voice, 4);
	for (uint8_t c : l.colour) put(c, 4);
	return v << 10;
}
u128 pack_v2(const Look &l, int count, const std::array<uint8_t, 3> &src, int dealt, const std::array<uint8_t, 13> &group)
{
	u128 v = 2;
	auto put = [&](uint64_t x, int bits) { v = v << bits | (x & ((uint64_t(1) << bits) - 1)); };
	put(l.head, 5);
	for (uint8_t p : l.part) put(p, 5);
	put(l.voice, 4);
	for (uint8_t c : l.colour) put(c, 4);
	put(uint64_t(count), 2);
	for (uint8_t m : src) put(m, 3);
	put(uint64_t(dealt), 2);
	uint32_t g = 0;
	for (int i = 12; i >= 0; i--) g = g * 3 + group[size_t(i)];
	put(g, 21);
	return v << 5;
}
u128 pack(int fighter, const Look &l)
{
	u128 v = 3;   // (the version)
	auto put = [&](uint64_t x, int bits) { v = v << bits | (x & ((uint64_t(1) << bits) - 1)); };
	put(l.head, 5);
	for (uint8_t p : l.part) put(p, 5);
	put(l.voice, 4);
	for (uint8_t c : l.colour) put(c, 4);
	for (int r = 0; r < MOVE_ROWS; r++) put(uint64_t(row_fighter(l, fighter, r)), 3);
	return v;
}
// (a 10-bit check of the fighter and the look: a typo, a swapped pair, a code for another fighter or game caught)
uint32_t check(int fighter, u128 bits, uint32_t seed)
{
	uint32_t h = seed ^ uint32_t(fighter) * 0x9E37u;
	for (int i = 0; i < NBITS; i += 5) h = (h * 31 + uint32_t(bits >> i & 31) + 7) & 0xFFFFF;
	return (h ^ h >> 10) & 0x3FF;
}
} // namespace

namespace {
std::string code_of(int fighter, u128 bits, uint32_t seed)
{
	const u128 all = bits << 10 | check(fighter, bits, seed);
	std::string body;
	for (int i = CODE_LETTERS - 1; i >= 0; i--) body += DIGITS[int(all >> (5 * i) & 31)];
	std::string code = TAGS[fighter];
	for (size_t i = 0; i < body.size(); i += 4) code += "-" + body.substr(i, 4);
	return code;
}
} // namespace

std::string share_code_v1(int fighter, const Look &look, unsigned moves, std::array<uint8_t, 3> mix, uint16_t deal)
{
	if (fighter < 0 || fighter >= FIGHTERS) return "";
	return code_of(fighter, pack_v1(look, moves, mix, deal), SEED);
}

std::string share_code_v2(int fighter, const Look &look, int count, std::array<uint8_t, 3> src, int dealt, std::array<uint8_t, 13> group)
{
	if (fighter < 0 || fighter >= FIGHTERS) return "";
	return code_of(fighter, pack_v2(look, count, src, dealt, group), SEED);
}

namespace { std::string slots_ext(int fighter, const Look &l, uint32_t seed, uint32_t base); bool read_ext(int fighter, const std::string &letters, uint32_t seed, uint32_t base, Look &l); }

std::string share_code_seeded(int fighter, const Look &look, uint32_t seed)
{
	if (fighter < 0 || fighter >= FIGHTERS) return "";
	Look l = look;
	moves_tidy(l, fighter);
	// (a colour of the player's own goes as the palette's value nearest it, by hue (as much as both are coloured),
	// saturation and brightness: the other side's screen as near as it can)
	auto hsv = [](uint32_t c, float &h, float &sat, float &v) {
		const float r = (c >> 16 & 255) / 255.f, g = (c >> 8 & 255) / 255.f, b = (c & 255) / 255.f;
		const float mx = std::max({ r, g, b }), d = mx - std::min({ r, g, b });
		h = d <= 0 ? 0 : mx == r ? (g - b) / d : mx == g ? 2 + (b - r) / d : 4 + (r - g) / d;
		h /= 6;
		if (h < 0) h += 1;
		sat = mx > 0 ? d / mx : 0, v = mx;
	};
	for (int k = 0; k < COLOURS; k++)
		if (const uint32_t own = l.rgb[size_t(k)]) {
			float h0, s0, v0;
			hsv(own, h0, s0, v0);
			float far = -1;
			for (int v = 1; v < VALUES; v++) {
				float h1, s1, v1;
				hsv(uint32_t(palette(k, v)), h1, s1, v1);
				float dh = std::fabs(h1 - h0);
				dh = std::min(dh, 1 - dh) * 2 * std::min(s0, s1);
				const float d = dh * dh + (s1 - s0) * (s1 - s0) + (v1 - v0) * (v1 - v0);
				if (far < 0 || d < far) far = d, l.colour[size_t(k)] = uint8_t(v);
			}
		}
	const u128 bits = pack(fighter, l);
	const u128 all = bits << 10 | check(fighter, bits, seed);
	std::string body;
	for (int i = CODE_LETTERS - 1; i >= 0; i--) body += DIGITS[int(all >> (5 * i) & 31)];
	std::string code = TAGS[fighter];
	for (size_t i = 0; i < body.size(); i += 4) code += "-" + body.substr(i, 4);
	return code + slots_ext(fighter, l, seed, uint32_t(all & 0x3FF));
}

namespace {
// The Moves slots after a code's 24 letters (a look with none: its code as ever): how many (8 bits, less one), then
// each slot given, by command (8 bits) and its fighter (3 bits, the select's), in the commands' order; groups of 4
// letters, a 10-bit check of its own last (seeded per game and fighter, as the code's, and by the code's own check)
uint32_t ext_check(int fighter, const std::vector<uint8_t> &b, uint32_t seed, uint32_t base)
{
	uint32_t h = (seed ^ uint32_t(fighter) * 0x9E37u ^ base * 0x2545u) & 0xFFFFF;
	for (size_t i = 0; i + 5 <= b.size(); i += 5) {
		uint32_t v = 0;
		for (size_t k = 0; k < 5; k++) v = v << 1 | b[i + k];
		h = (h * 31 + v + 7) & 0xFFFFF;
	}
	return (h ^ h >> 10) & 0x3FF;
}
std::string slots_ext(int fighter, const Look &l, uint32_t seed, uint32_t base)
{
	std::vector<uint8_t> b;
	auto put = [&](uint32_t v, int n) { for (int i = n - 1; i >= 0; i--) b.push_back(uint8_t(v >> i & 1)); };
	int n = 0;
	for (uint8_t v : l.slot) n += v != 0;
	if (!n) return "";
	put(uint32_t(n - 1), 8);
	for (int c = 0; c < CMD_SLOTS; c++) if (l.slot[size_t(c)]) { put(uint32_t(c), 8); put(uint32_t(l.slot[size_t(c)] - 1), 3); }
	while ((b.size() + 10) % 20) b.push_back(0);
	put(ext_check(fighter, b, seed, base), 10);
	std::string out;
	for (size_t i = 0; i < b.size(); i += 5) {
		uint32_t v = 0;
		for (size_t k = 0; k < 5; k++) v = v << 1 | b[i + k];
		out += DIGITS[v];
		if (out.size() % 5 == 4) out += '-';
	}
	if (!out.empty() && out.back() == '-') out.pop_back();
	return "-" + out;
}
bool read_ext(int fighter, const std::string &letters, uint32_t seed, uint32_t base, Look &l)
{
	std::vector<uint8_t> b;
	for (char c : letters) {
		const char *d = strchr(DIGITS, c);
		if (!d || !*d) return false;
		for (int i = 4; i >= 0; i--) b.push_back(uint8_t((d - DIGITS) >> i & 1));
	}
	if (b.size() < 20 || b.size() % 20) return false;
	uint32_t ck = 0;
	for (size_t i = b.size() - 10; i < b.size(); i++) ck = ck << 1 | b[i];
	const std::vector<uint8_t> body(b.begin(), b.end() - 10);
	if (ck != ext_check(fighter, body, seed, base)) return false;
	size_t at = 0;
	auto get = [&](int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v = v << 1 | (at < body.size() ? body[at++] : 0); return v; };
	const int n = int(get(8)) + 1;
	if (8 + 11 * size_t(n) > body.size()) return false;
	int last = -1;
	for (int i = 0; i < n; i++) {
		const int c = int(get(8)), w = int(get(3));
		if (c <= last || c >= CMD_SLOTS) return false;
		l.slot[size_t(c)] = uint8_t(w + 1);
		last = c;
	}
	for (; at < body.size(); at++) if (body[at]) return false;
	return slots_ext(fighter, l, seed, base).substr(1) == [&] { std::string t; for (size_t i = 0; i < letters.size(); i++) { if (i && i % 4 == 0) t += '-'; t += letters[i]; } return t; }();
}
} // namespace

std::string share_code(int fighter, const Look &look) { return share_code_seeded(fighter, look, SEED); }

std::string online_extra(int fighter, const Look &look)
{
	// (the Moves slots stay offline for now: online, a look plays without them)
	Look plain = look;
	plain.slot = {};
	if (fighter < 0 || fighter >= FIGHTERS || plain.as_made()) return "C";
	std::string x = "C";
	for (char c : share_code(fighter, plain)) if (c != '-') x += c;
	return x;
}

bool read_online_extra(const std::string &x, int &fighter, Look &look)
{
	fighter = -1;
	look = Look{};
	if (x == "C") return true;
	if (x.size() != size_t(1 + 2 + CODE_LETTERS) || x[0] != 'C') return false;
	for (char c : x) if (!isupper(uint8_t(c)) && !isdigit(uint8_t(c))) return false;
	if (!read_code(x.substr(1), fighter, look)) { fighter = -1; look = Look{}; return false; }
	look.rgb = {};   // (a code's look: no colours of the player's own)
	return true;
}

bool read_code(const std::string &code, int &fighter, Look &look)
{
	std::string s;
	for (char c : code) {
		c = char(toupper(uint8_t(c)));
		if (c == 'I' || c == 'L') c = '1';
		if (c == 'O') c = '0';
		if (isalnum(uint8_t(c))) s += c;
	}
	// (the Moves slots after the code's own letters: read once the code is)
	std::string ext;
	if (s.size() > size_t(2 + CODE_LETTERS)) { ext = s.substr(size_t(2 + CODE_LETTERS)); s.resize(size_t(2 + CODE_LETTERS)); }
	if (s.size() != size_t(2 + CODE_LETTERS)) return false;
	// (the tag's letters as typed: read before I, L and O were changed)
	std::string tag;
	for (char c : code)
		if (isalpha(uint8_t(c)) && tag.size() < 2) tag += char(toupper(uint8_t(c)));
	int f = -1;
	for (int i = 0; i < FIGHTERS; i++)
		if (tag == TAGS[i]) f = i;
	if (f < 0) return false;
	u128 all = 0;
	for (size_t i = 2; i < s.size(); i++) {
		const char *d = strchr(DIGITS, s[i]);
		if (!d || !*d) return false;
		all = all << 5 | unsigned(d - DIGITS);
	}
	const u128 bits = all >> 10;
	if (uint32_t(all & 0x3FF) != check(f, bits, SEED)) return false;
	const unsigned version = unsigned(bits >> (NBITS - 2));
	int at = NBITS - 2;
	auto get = [&](int n) { at -= n; return uint64_t(bits >> at & ((u128(1) << n) - 1)); };
	Look l;
	if (version == 1) {   // (the first build's: its moves as one fighter's, or Mixed's three as dealt in turn)
		if ((bits & 0x3FF) != 0) return false;
		l.head = uint8_t(get(5));
		for (uint8_t &p : l.part) p = uint8_t(get(5));
		const unsigned moves = unsigned(get(4));
		std::array<uint8_t, 3> mix{};
		for (uint8_t &m : mix) m = uint8_t(get(3));
		const unsigned deal = unsigned(get(16));
		l.voice = uint8_t(get(4));
		for (uint8_t &c : l.colour) c = uint8_t(get(4));
		// (only what a look could be then: each look had exactly one code)
		if (l.head > CAST || moves > FIGHTERS + 1 || l.voice > FIGHTERS) return false;
		for (uint8_t p : l.part) if (p > CAST) return false;
		if (moves != FIGHTERS + 1 && (deal || mix != std::array<uint8_t, 3>{})) return false;
		if (moves == FIGHTERS + 1 && (mix[0] == mix[1] || mix[0] == mix[2] || mix[1] == mix[2])) return false;
		if (moves >= 1 && moves <= FIGHTERS) moves_from_groups(l, 1, { uint8_t(moves - 1), 0, 0 }, {});
		if (moves == FIGHTERS + 1) {
			std::array<uint8_t, 13> g{};
			for (int j = 0; j < 13; j++) g[size_t(j)] = uint8_t(j % 3);
			moves_from_groups(l, 3, mix, g);
		}
	} else if (version == 2) {   // (moves by groups: the stance's, punches', throws' and specials' rows the first's, each group's row its source's)
		if ((bits & 0x1F) != 0) return false;
		l.head = uint8_t(get(5));
		for (uint8_t &p : l.part) p = uint8_t(get(5));
		l.voice = uint8_t(get(4));
		for (uint8_t &c : l.colour) c = uint8_t(get(4));
		const int count = int(get(2));
		std::array<uint8_t, 3> src{};
		for (uint8_t &m : src) m = uint8_t(get(3));
		const int dealt = int(get(2));
		uint32_t g = uint32_t(get(21));
		std::array<uint8_t, 13> group{};
		for (uint8_t &x : group) { x = uint8_t(g % 3); g /= 3; }
		if (g || l.head > CAST || l.voice > FIGHTERS || dealt > 2) return false;
		for (uint8_t p : l.part) if (p > CAST) return false;
		for (int a = 0; a < count; a++)
			for (int b = a + 1; b < count; b++) if (src[size_t(a)] == src[size_t(b)]) return false;
		for (int k = count; k < 3; k++) if (src[size_t(k)]) return false;
		for (uint8_t x : group) if (x >= std::max(count, 1)) return false;
		moves_from_groups(l, count, src, group);
	} else if (version == 3) {
		l.head = uint8_t(get(5));
		for (uint8_t &p : l.part) p = uint8_t(get(5));
		l.voice = uint8_t(get(4));
		for (uint8_t &c : l.colour) c = uint8_t(get(4));
		for (uint8_t &r : l.row) r = uint8_t(get(3) + 1);
		if (l.head > CAST || l.voice > FIGHTERS) return false;
		for (uint8_t p : l.part) if (p > CAST) return false;
	} else return false;
	moves_tidy(l, f);
	if (!ext.empty() && (version != 3 || !read_ext(f, ext, SEED, uint32_t(all & 0x3FF), l))) return false;
	fighter = f;
	look = l;
	return true;
}

} // namespace looks
