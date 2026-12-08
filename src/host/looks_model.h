// A Customize look (looks.h) as the build the board makes (model1::Look, random_fighter_apply): its parts' records,
// its head (a head list, or a single head model: Dural's, a Koskol's), its moves, voice and colours. The base (the
// costume the player has) is the board's to know: the fighter's record at their pick (model1::custom_akira_record).
// One place for the game, the preview and the tests, so all three make the same fighter from a look.
#pragma once
#include "looks.h"
#include "../machine/model1.h"

namespace looks {

inline model1::Look to_model(const Look &l, int fighter)
{
	model1::Look m;
	m.custom = !l.as_made();
	if (!m.custom || fighter < 0 || fighter >= FIGHTERS) { m.custom = false; return m; }
	m.base = cast_record(2 * fighter + 1);   // (costume A's; the board makes it from the one the player has)
	// (the board's groups: torso, hips, upper arms, forearms, thighs, shins, feet; the hands apart)
	static const int GROUP_OF[model1::LOOK_GROUPS] = { P_TORSO, P_HIPS, P_UPPER_ARMS, P_FOREARMS, P_THIGHS, P_SHINS, P_FEET };
	for (int g = 0; g < model1::LOOK_GROUPS; g++) m.part[g] = cast_record(l.part[size_t(GROUP_OF[g])]);
	m.hands = cast_record(l.part[P_HANDS]);
	if (l.head) {
		const uint32_t h = cast_record(l.head);
		const std::string who = cast_character(l.head);
		if (who == "DURAL" || who == "REKKA" || who == "SCORE" || who == "AEON") m.single_head = h;   // (no head list: their single model)
		else m.head = h;
	}
	// (the moves: one fighter's whole (every row theirs: the fighter's own as made, another's their moveset whole); else
	// row by row, each its fighter's, as they have it)
	static_assert(MOVE_ROWS == int(model1::MOVE_ROWS) && int(R_THROWS) == int(model1::ROW_THROWS) && int(R_DOWN) == int(model1::ROW_DOWN), "the rows, in the board's order");
	if (const int one = moves_from(l, fighter); one >= 0) {
		if (one != fighter) { m.moves = model1::MOVES_ONE; m.who[0] = fighter_character(one); }
	} else {
		m.moves = model1::MOVES_ROWS;
		for (int r = 0; r < MOVE_ROWS; r++) m.rows[size_t(r)] = int8_t(row_fighter(l, fighter, r));
		static_assert(CMD_SLOTS == int(model1::MOVE_COUNT) + 50, "the slots, the board's commands");
		for (int k = 0; k < CMD_SLOTS; k++) m.slot[size_t(k)] = l.slot[size_t(k)] <= FIGHTERS ? l.slot[size_t(k)] : 0;
	}
	if (l.voice >= 1 && l.voice <= FIGHTERS) m.voice = fighter_id(l.voice - 1);
	for (int k = 0; k < COLOURS && k < model1::LOOK_COLOURS; k++) m.colour[size_t(k)] = colour_of(l, k);
	return m;
}

// A player's looks for the board (model1::set_custom_looks), by the select's fighters (Dural's, the ninth: as made)
inline std::array<model1::Look, model1::SELECT_FIGHTERS> to_model(const std::array<Look, FIGHTERS> &worn)
{
	std::array<model1::Look, model1::SELECT_FIGHTERS> out{};
	for (int f = 0; f < FIGHTERS; f++) out[size_t(f)] = to_model(worn[size_t(f)], f);
	return out;
}

// Customize's size guard for a row (model1::size_guard): the torso's character against the frame's (the stance's
// row's fighter), 0 fine, 1 too big for it, 2 too small
inline int size_guard(const Look &l, int fighter)
{
	const std::string torso = l.part[P_TORSO] ? cast_character(l.part[P_TORSO]) : fighter_character(fighter);
	return model1::size_guard(torso, fighter_character(row_fighter(l, fighter, R_STANCE)));
}
inline std::string frame_of(const Look &l, int fighter) { return fighter_name(row_fighter(l, fighter, R_STANCE)); }

// What this build refuses in a look from elsewhere (a share code pasted, looks.ini): a torso its frame can't carry (the
// size guard, as the editor's tiles refuse it). The torso goes back to the fighter's own; if their own still doesn't
// fit the stance's frame, the stance goes back to theirs too. The number of parts left out (0: it all fits)
inline int fit(Look &l, int fighter)
{
	if (fighter < 0 || fighter >= FIGHTERS || !size_guard(l, fighter)) return 0;
	int out = 0;
	if (l.part[P_TORSO]) { l.part[P_TORSO] = 0; out++; }
	if (size_guard(l, fighter)) { l.row[R_STANCE] = 0; moves_tidy(l, fighter); out++; }
	return out;
}
inline int fit(Book &b)
{
	int out = 0;
	for (Profile &p : b.profiles)
		for (int f = 0; f < FIGHTERS; f++)
			for (Slot &s : p.slots[size_t(f)]) out += fit(s.look, f);
	return out;
}

} // namespace looks
