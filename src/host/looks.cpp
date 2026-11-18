// Game > Customize's saved looks (looks.h)
#include "looks.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace looks {

Book::Book()
{
	for (int p = 0; p < PROFILES; p++) profiles[size_t(p)].name = "PLAYER " + std::to_string(p + 1);
}

namespace {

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
	char line[512];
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
		else if (k == "look") {   // fighter, slot, head, 8 parts, the moves' count, 3 sources, dealing, 13 groups, voice, 5 colours, name
			constexpr int N = 2 + 1 + PARTS + 1 + 3 + 1 + MOVE_GROUPS + 1 + COLOURS;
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
			lk.count = uint8_t(std::clamp<long>(x[i++], 0, 3));
			for (uint8_t &m : lk.src) m = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS - 1));
			lk.dealt = uint8_t(std::clamp<long>(x[i++], 0, DEALT_CUSTOM));
			for (uint8_t &g : lk.group) g = uint8_t(std::clamp<long>(x[i++], 0, 2));
			lk.voice = uint8_t(std::clamp<long>(x[i++], 0, FIGHTERS));
			for (uint8_t &c : lk.colour) c = uint8_t(std::clamp<long>(x[i++], 0, VALUES - 1));
			moves_tidy(lk);
			s.name = trim(q).substr(0, MAX_NAME);
		}
		else if (k == "slot") {   // (the layout before moves by groups) fighter, slot, head, 8 parts, moves, 3 mixed, deal, voice, 5 colours, name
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
			// (one fighter's moves: one source; Mixed's three: three, dealt in turn)
			if (moves >= 1 && moves <= FIGHTERS) lk.count = 1, lk.src[0] = uint8_t(moves - 1);
			if (moves == FIGHTERS + 1 && mix[0] != mix[1] && mix[0] != mix[2] && mix[1] != mix[2]) lk.count = 3, lk.src = mix;
			moves_tidy(lk);
			s.name = trim(q).substr(0, MAX_NAME);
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

void Book::save(const std::string &path) const
{
	const std::string tmp = path + ".new";
	FILE *f = fopen(tmp.c_str(), "w");
	if (!f) return;
	fprintf(f, "# Game > Customize's looks: each profile, its look worn by each fighter (active: Akira, Pai, Lau, Wolf, Jeffry,\n");
	fprintf(f, "# Kage, Sarah, Jacky), and its looks (slot = fighter, slot, head, 8 parts (torso, upper arms, forearms, hands,\n");
	fprintf(f, "# hips, thighs, shins, feet), the moves (from 0 own or 1-3 fighters, those 3, dealt 0 in turn 1 shuffled 2 custom,\n");
	fprintf(f, "# 13 groups' sources), voice, 5 colours (skin, hair, top, bottoms, shoes), name; rgb = fighter, slot, each colour's\n");
	fprintf(f, "# own: RRGGBB or -; online = the fighter whose look goes online; random = 0 everything, 1 looks, 2 moves)\n");
	fprintf(f, "player1 = %d\nplayer2 = %d\n", player[0], player[1]);
	for (const Profile &p : profiles) {
		fprintf(f, "\nprofile = %s\nactive =", p.name.c_str());
		for (uint8_t a : p.active) fprintf(f, " %d", a);
		fprintf(f, "\n");
		if (p.online >= 0) fprintf(f, "online = %d\n", p.online);
		if (p.random_lock) fprintf(f, "random = %d\n", p.random_lock);
		for (int fi = 0; fi < FIGHTERS; fi++)
			for (int si = 0; si < SLOTS; si++)
				if (const Slot &s = p.slots[size_t(fi)][size_t(si)]; !(s == Slot{})) {
					const Look &l = s.look;
					fprintf(f, "look = %d %d %d", fi, si, l.head);
					for (uint8_t x : l.part) fprintf(f, " %d", x);
					fprintf(f, " %d %d %d %d %d", l.count, l.src[0], l.src[1], l.src[2], l.dealt);
					for (uint8_t g : l.group) fprintf(f, " %d", g);
					fprintf(f, " %d", l.voice);
					for (uint8_t c : l.colour) fprintf(f, " %d", c);
					fprintf(f, " %s\n", s.name.c_str());
					if (std::any_of(l.rgb.begin(), l.rgb.end(), [](uint32_t c) { return c != 0; })) {
						fprintf(f, "rgb = %d %d", fi, si);
						for (uint32_t c : l.rgb) c ? fprintf(f, " %06X", unsigned(c & 0xFFFFFF)) : fprintf(f, " -");
						fprintf(f, "\n");
					}
				}
	}
	fclose(f);
	std::rename(tmp.c_str(), path.c_str());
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

std::array<uint8_t, MOVE_GROUPS> in_turn(int count)
{
	std::array<uint8_t, MOVE_GROUPS> g{};
	if (count >= 2)
		for (int i = 0; i < MOVE_GROUPS; i++) g[size_t(i)] = uint8_t(i % count);
	return g;
}

void deal_in_turn(Look &l)
{
	l.dealt = DEALT_IN_TURN;
	l.group = in_turn(l.count);
}

void deal_shuffled(Look &l, uint32_t seed)
{
	// (in turn's groups to each source, in a random order: each one's style comes through as much as the others')
	l.group = in_turn(l.count);
	if (l.count >= 2) {
		uint32_t x = seed * 2654435761u ^ 0x9e3779b9u;
		auto next = [&](uint32_t n) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x % n; };
		for (int i = MOVE_GROUPS - 1; i > 0; i--) std::swap(l.group[size_t(i)], l.group[next(uint32_t(i + 1))]);
		l.dealt = DEALT_SHUFFLED;
	}
	else l.dealt = DEALT_IN_TURN;
}

void moves_tidy(Look &l)
{
	if (l.count > 3) l.count = 3;
	for (int k = l.count; k < 3; k++) l.src[size_t(k)] = 0;
	if (l.count < 2) { l.dealt = DEALT_IN_TURN; l.group = {}; return; }
	if (l.dealt > DEALT_CUSTOM) l.dealt = DEALT_CUSTOM;
	for (uint8_t &g : l.group) if (g >= l.count) g = 0;
	if (l.dealt == DEALT_IN_TURN) l.group = in_turn(l.count);
}

uint32_t moves_seed(const Look &l)
{
	uint32_t h = 2166136261u;
	auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
	mix(l.count);
	for (uint8_t m : l.src) mix(m);
	for (uint8_t g : l.group) mix(g);
	return h ? h : 1;
}

// ---- share codes ----

namespace {
const char *const DIGITS = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // (Crockford's: no I, L, O, U)
constexpr uint32_t SEED = 0x1F1;   // (VF1's: VF2 0x2F2, VF3 0x3F3, VF4 0x2F3, so a code pasted into the wrong game fails)
// 24 letters: 110 bits, then the check (10). The most significant bit first: the letters read from the top. Version 1
// (the first build's): version (2 bits), head (5), the 8 parts (5 each), moves (4: 0 own, 1-8 a fighter's, 9 Mixed),
// Mixed's three (3 each), its deal (16), voice (4), the 5 colours (4 each): 100 bits, 10 spare (0). Version 2: version
// (2), head (5), the 8 parts (5 each), voice (4), the 5 colours (4 each), then the moves: the count (2), the 3 sources
// (3 each), the dealing (2), the 13 groups' sources as one number in base 3 (21 bits: 3^13 is under 2^21): 105 bits,
// 5 spare (0). C + tag + the 24 letters, 27, online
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
uint32_t groups_base3(const Look &l)
{
	uint32_t g = 0;
	for (int i = MOVE_GROUPS - 1; i >= 0; i--) g = g * 3 + l.group[size_t(i)];
	return g;
}
u128 pack(const Look &l)
{
	u128 v = 2;   // (the version)
	auto put = [&](uint64_t x, int bits) { v = v << bits | (x & ((uint64_t(1) << bits) - 1)); };
	put(l.head, 5);
	for (uint8_t p : l.part) put(p, 5);
	put(l.voice, 4);
	for (uint8_t c : l.colour) put(c, 4);
	put(l.count, 2);
	for (uint8_t m : l.src) put(m, 3);
	put(l.dealt, 2);
	put(groups_base3(l), 21);
	return v << 5;   // (spare)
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

std::string share_code_seeded(int fighter, const Look &look, uint32_t seed)
{
	if (fighter < 0 || fighter >= FIGHTERS) return "";
	Look l = look;
	moves_tidy(l);
	const u128 bits = pack(l);
	const u128 all = bits << 10 | check(fighter, bits, seed);
	std::string body;
	for (int i = CODE_LETTERS - 1; i >= 0; i--) body += DIGITS[int(all >> (5 * i) & 31)];
	std::string code = TAGS[fighter];
	for (size_t i = 0; i < body.size(); i += 4) code += "-" + body.substr(i, 4);
	return code;
}

std::string share_code(int fighter, const Look &look) { return share_code_seeded(fighter, look, SEED); }

std::string online_extra(int fighter, const Look &look)
{
	if (fighter < 0 || fighter >= FIGHTERS || look.as_made()) return "C";
	std::string x = "C";
	for (char c : share_code(fighter, look)) if (c != '-') x += c;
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
	if (version == 1) {   // (the first build's: its moves as one fighter's, or Mixed's three dealt in turn)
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
		if (moves >= 1 && moves <= FIGHTERS) l.count = 1, l.src[0] = uint8_t(moves - 1);
		if (moves == FIGHTERS + 1) l.count = 3, l.src = mix;
		moves_tidy(l);
	} else if (version == 2) {
		if ((bits & 0x1F) != 0) return false;
		l.head = uint8_t(get(5));
		for (uint8_t &p : l.part) p = uint8_t(get(5));
		l.voice = uint8_t(get(4));
		for (uint8_t &c : l.colour) c = uint8_t(get(4));
		l.count = uint8_t(get(2));
		for (uint8_t &m : l.src) m = uint8_t(get(3));
		l.dealt = uint8_t(get(2));
		uint32_t g = uint32_t(get(21));
		for (uint8_t &x : l.group) { x = uint8_t(g % 3); g /= 3; }
		if (g) return false;   // (past 3^13)
		if (l.head > CAST || l.voice > FIGHTERS || l.dealt > DEALT_CUSTOM) return false;
		for (uint8_t p : l.part) if (p > CAST) return false;
		// (only what a look can be: each look has exactly one code)
		Look tidy = l;
		moves_tidy(tidy);
		if (!(tidy == l)) return false;
		for (int a = 0; a < l.count; a++)
			for (int b = a + 1; b < l.count; b++) if (l.src[size_t(a)] == l.src[size_t(b)]) return false;
	} else return false;
	fighter = f;
	look = l;
	return true;
}

} // namespace looks
