// Game > Customize's saved looks (VF4 Recomp's looks.h, one family with it: docs/CUSTOMIZE-FAMILY.md in the private
// repo): profiles (one each for the players at this machine, more to choose from), each with 6 named looks per fighter,
// one of them worn; and share codes, a look as a short code to type or paste. Kept in looks.ini in the data folder.
// A VF1 look is a fighter (the base: whose look it is, worn when they're picked at the select) with parts taken from
// the cast (the head, each part of the body, the hands), a moveset (row by row, each from any of the eight: their
// stance, punches, kicks, throws, specials...), a voice and colours. A look as made changes nothing: the fighter as the
// game has them.
// Nothing here knows the game's board: looks_model.h makes a look a model1::Look, the build the board makes.
#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace looks {

// The one switch for Game > Customize. Off: none of it is in the game, for this player or the other's: no Customize row
// or preview fighter (main.cpp), looks.ini neither read nor written (looks saved by a build with it on stay in the
// file, and wear again once this is on), and online this game is a release's without it on the wire (online.cpp,
// vf1_netplay: the lobby's version without "+looks1", no "pool" or "accepts", no look sent, read or worn, a match
// with looks not watched). All its code is kept: true brings it back as it was.
inline constexpr bool CUSTOMIZE_ON = false;

constexpr int FIGHTERS = 8;       // the select's own: Akira, Pai, Lau, Wolf, Jeffry, Kage, Sarah, Jacky (its order)
constexpr int SLOTS = 6;          // looks per fighter in a profile
constexpr int PROFILES = 4;
constexpr size_t MAX_NAME = 12;   // (a look's or a profile's name: online_menu's name letters)
// A part's (or the head's) source, by number: 0 the fighter's own, 1-26 the cast's records (cast_name), each
// character's costume A (player 1's at the select) then B, the select's eight in its order, then the cut and secret
// characters (Siba, Jeff, Takeru, then Dural, Rekka, Score, Aeon: their looks only, never their moves)
constexpr int CAST = 26;
constexpr int PARTS = 8;          // torso, upper arms, forearms, hands, hips, thighs, shins, feet
enum { P_TORSO, P_UPPER_ARMS, P_FOREARMS, P_HANDS, P_HIPS, P_THIGHS, P_SHINS, P_FEET };
constexpr int COLOURS = 5;        // skin, hair, top, bottoms, shoes
enum { C_SKIN, C_HAIR, C_TOP, C_BOTTOMS, C_SHOES };
constexpr int VALUES = 16;        // a colour's values: 0 as made, 1-15 (palette)
// The moves, row by row (model1's MOVE_ROWS, in its order): each row from the fighter's own (0) or any of the eight's
// (1-8: the select's, + 1). A row is a part of the moveset as the game holds it: the stance (and the walks), the
// punches, the kicks, the low attacks, the throws (the special commands' that grab), the specials (the rest of them),
// the jumping attacks, the dashes, the dash attacks, the rising attacks, the lunges, the back flips, the pounces and
// down attacks
constexpr int MOVE_ROWS = 13;
constexpr int CMD_SLOTS = 187 + 50;   // (model1's MOVE_COUNT commands, then the special commands' 50)
inline bool slots_set(const std::array<uint8_t, CMD_SLOTS> &s) { for (uint8_t v : s) if (v) return true; return false; }
enum { R_STANCE, R_PUNCHES, R_KICKS, R_LOW, R_THROWS, R_SPECIALS, R_JUMP, R_DASH, R_DASH_ATTACK, R_RISING, R_LUNGE, R_FLIP, R_DOWN };

struct Look
{
	uint8_t head = 0;                          // 0 own, else the cast's 1-26
	std::array<uint8_t, PARTS> part{};         // 0 own, else the cast's 1-26
	std::array<uint8_t, MOVE_ROWS> row{};      // the moves, each row: 0 the fighter's own, 1-8 a fighter's (the select's + 1)
	// the Moves slots, by the game's commands (model1::Look::slot: the moves table's 0-186, then the special commands'
	// 187 + their number): 0 the row's, 1-8 a fighter's (the select's + 1). customise_slots.inc groups them as inputs
	std::array<uint8_t, CMD_SLOTS> slot{};
	uint8_t voice = 0;                         // 0 own, 1-8 a fighter's
	std::array<uint8_t, COLOURS> colour{};     // 0 as made, 1-15 the palette's
	std::array<uint32_t, COLOURS> rgb{};       // a colour of the player's own (0x01RRGGBB, else 0): local only, as VF4's
	bool operator==(const Look &) const = default;
	bool as_made() const { return *this == Look{}; }
	// (anything seen or heard: the head, a part, a colour, the voice; not the moves alone)
	bool visible() const
	{
		Look m;
		m.row = row;
		m.slot = slot;
		return !(*this == m);
	}
};

// (the moves: a row of the fighter's own fighter's made 0, as a code reads it (each look one code); the one fighter whose
// moves a look has in every row (the fighter's own as made), -1 a mix; a row's fighter (0-7); the look's moves from
// the old codes' and looks.ini's: one fighter's (count 1), two or three's (the stance, punches, throws and specials
// the first's, each old group's row its source's)
void moves_tidy(Look &l, int fighter);
int moves_from(const Look &l, int fighter);
inline int row_fighter(const Look &l, int fighter, int row) { return l.row[size_t(row)] ? l.row[size_t(row)] - 1 : fighter; }
void moves_from_groups(Look &l, int count, const std::array<uint8_t, 3> &src, const std::array<uint8_t, 13> &group);
// (a random mix: `n` fighters drawn (the select's eight, none twice), each row from one of them, each at least once:
// from a seed, the same mix for the same seed)
void random_mix(Look &l, int fighter, int n, uint32_t seed);

struct Slot
{
	std::string name;   // (empty: unnamed, shown by its number)
	Look look;
	bool operator==(const Slot &) const = default;
};

struct Profile
{
	std::string name;
	std::array<std::array<Slot, SLOTS>, FIGHTERS> slots{};
	std::array<uint8_t, FIGHTERS> active{};   // (the look each fighter wears: an index into slots)
	// Online: one look a side (VF1's handshake holds one), the one this fighter wears (Customize's Options: Take
	// online); -1 the first fighter, in the select's order, whose look shows (its looks, colours or voice; else the first wearing
	// one, its moves only)
	int online = -1;
	uint8_t random_lock = 0;   // Random (Y / R) changes: 0 everything, 1 the looks only, 2 the moves only (Options)
	Look &worn(int fighter) { return slots[size_t(fighter)][active[size_t(fighter)]].look; }
	const Look &worn(int fighter) const { return slots[size_t(fighter)][active[size_t(fighter)]].look; }
	int online_fighter() const;   // (the fighter whose look goes online, -1 none: every one as made)
};

struct Book
{
	std::array<Profile, PROFILES> profiles;
	std::array<int, 2> player{0, 1};   // (each player's profile)
	Book();
	bool load(const std::string &path);          // looks.ini; false if there was none
	bool save(const std::string &path) const;    // (to looks.ini.new, through to the disk, then put in its place; false:
	                                             // not saved, the old file as it was)
	std::array<Look, FIGHTERS> worn_by(int player) const;   // what player 0 or 1 wears, by fighter
	bool any() const;                            // anything not as made worn by either player
};

// The cast's records (1-26), names as the menus show them ("Pai", "Pai 2P"), their characters as the game's records
// name them ("PAI"), whether one is a cut or secret character's (looks only)
uint32_t cast_record(int n);
std::string cast_name(int n);
const char *cast_character(int n);
// A fighter of the select's (0-7): their name ("Akira"), the game's ("AKIRA"), their character number (+0c: their
// voice, specials), the share code's tag ("AK")
const char *fighter_name(int fighter);
const char *fighter_character(int fighter);
int fighter_id(int fighter);
const char *fighter_tag(int fighter);
// A colour's value as it's drawn (0xRRGGBB; -1 for 0, as made): each row its own palette (skin tones, hair, clothes)
int32_t palette(int row, int value);
// The colour a part has: its own (custom), else its palette value's, else 0 (as made)
uint32_t colour_of(const Look &look, int row);

// A look as a share code, e.g. "LA-4K7Q-9M2P-X3D0-...": the base fighter's two letters, then 24 letters of
// Crockford's base 32 in groups of 4 (version 3, the look's 110 bits, a 10-bit check seeded for VF1, 0x1F1, so a code
// for another game of the family fails here). Typed in any case; I and L read as 1, O as 0; dashes and
// spaces ignored. Custom colours aren't carried (a part with one goes as the palette's value nearest it)
std::string share_code(int fighter, const Look &look);
bool read_code(const std::string &code, int &fighter, Look &look);   // (version 3's; versions 1's and 2's as rows)
// (tests: codes of the old layouts: version 1's (moves 0 own, 1-8 a fighter's, 9 Mixed's three, its deal), version 2's
// (moves from 0-3 fighters, those three, the dealing, the 13 groups' sources); read back as rows)
std::string share_code_v1(int fighter, const Look &look, unsigned moves, std::array<uint8_t, 3> mix, uint16_t deal);
std::string share_code_v2(int fighter, const Look &look, int count, std::array<uint8_t, 3> src, int dealt, std::array<uint8_t, 13> group);
// Online (vf1_netplay's extra, src/net's 32 letters at most): a look as "C" + tag + the code's 24 letters, 27 in all
// ("C" alone: none, as made); read back, false for anything else (a release's extras, "", "R", "S..", "X..", too)
std::string online_extra(int fighter, const Look &look);
bool read_online_extra(const std::string &x, int &fighter, Look &look);
constexpr int CODE_LETTERS = 24;   // (the body, without dashes: online, "C" + tag + body, within src/net's 32)
// (tests: a code made with another game's check seed, which read_code must refuse)
std::string share_code_seeded(int fighter, const Look &look, uint32_t seed);

} // namespace looks
