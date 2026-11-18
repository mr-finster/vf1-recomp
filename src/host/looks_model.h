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
	// (the moves: one fighter's whole; two or three, each group (the board's 1-13) from its source, the stance and base
	// (its group 0) the first's, the gaps and special commands drawn from the moves alone, the same wherever it's made)
	Look t = l;
	moves_tidy(t);
	if (t.count == 1) { m.moves = model1::MOVES_ONE; m.who[0] = fighter_character(t.src[0]); }
	else if (t.count >= 2) {
		m.moves = model1::MOVES_GROUPS;
		for (int i = 0; i < t.count; i++) m.who[i] = fighter_character(t.src[size_t(i)]);
		for (int g = 0; g < MOVE_GROUPS && g + 1 < model1::MOVE_GROUPS_MAX; g++) m.groups[size_t(g + 1)] = int8_t(t.group[size_t(g)]);
		m.deal = moves_seed(t);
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

// Customize's size guard for a row (model1::size_guard): the torso's character against the frame's (the stance's:
// the look's moves' first, else the fighter's own), 0 fine, 1 too big for it, 2 too small
inline int size_guard(const Look &l, int fighter)
{
	const std::string torso = l.part[P_TORSO] ? cast_character(l.part[P_TORSO]) : fighter_character(fighter);
	const std::string frame = l.count ? fighter_character(l.src[0]) : fighter_character(fighter);
	return model1::size_guard(torso, frame);
}
inline std::string frame_of(const Look &l, int fighter)
{
	return l.count ? fighter_name(l.src[0]) : fighter_name(fighter);
}

} // namespace looks
