// Game > Customize's Moves as slots (docs/MOVES-UI-PROPOSAL.md in the private repo; VF2 Recomp's, the same screen): your
// moveset an input a slot, every one the eight have (customise_slots.inc: each slot the game's commands one input
// reaches: VF1's command reader is the game's own for everyone, so a command is an input); A on a slot: one list beside
// the slots of every move that goes in it, fighter by fighter (a move stays on its own input, so only those: a
// fighter's whole list, the rest dimmed and the fighters turned through to find one with a move for it, was fiddly);
// "Fill from < X >": X's whole moveset (every row X's), the look never touched. A look's slots: looks::Look::slot, by
// command (0 its row's, 1-8 a fighter's), made by model1's rows build
#include "customise_slots.inc"

int sl_line = 0, sl_top = 0, picking = -1, pk_line = 0, pk_top = 0;
// the picker's lines: each fighter's moves for the slot (the fighter, the move's index in customise_moves::MOVES), the
// look's own fighter first, then the cast's order
std::vector<std::pair<int, int>> pk_fit;
int pk_who_at(int i) { return i >= 0 && i < int(pk_fit.size()) ? pk_fit[size_t(i)].first : -1; }
int pk_who() { return pk_who_at(pk_line); }
int pk_idx() { return pk_line >= 0 && pk_line < int(pk_fit.size()) ? pk_fit[size_t(pk_line)].second : -1; }
constexpr int SLOT_LINES = 11, PICK_LINES = 9;
looks::Book *slots_book = nullptr;
looks::Look &cur_look() { return slots_book->profiles[size_t(prof)].worn(fighter()); }

int slot_count() { return UI_SLOTS; }
// a fighter's listed moves (their indices in customise_moves::MOVES) for a slot
std::vector<int> unit_of(int who, int s)
{
	std::vector<int> v;
	if (who < 0 || who >= looks::FIGHTERS) return v;
	for (size_t i = 0; i < ENTRY_SLOT[who].size(); i++) if (ENTRY_SLOT[who][i] == s) v.push_back(int(i));
	return v;
}
void pick_list(int s, int f)
{
	pk_fit.clear();
	for (int k = 0; k < looks::FIGHTERS; k++) {
		const int who = (f + k) % looks::FIGHTERS;
		for (int i : unit_of(who, s)) pk_fit.push_back({ who, i });
	}
}
// (a fighter's first line in the picker, -1 none)
int pick_first(int who)
{
	for (size_t i = 0; i < pk_fit.size(); i++) if (pk_fit[i].first == who) return int(i);
	return -1;
}
// a slot's fighter: its commands' given fighter (all one), else its row's
int slot_owner(const looks::Look &l, int f, int s)
{
	const ui_slot &u = UI_SLOT[s];
	for (int i = 0; i < u.count; i++) if (const uint8_t v = l.slot[SLOT_COMMANDS[u.first + i]]; v) return v - 1;
	return looks::row_fighter(l, f, u.row);
}
bool slot_given(const looks::Look &l, int s)
{
	const ui_slot &u = UI_SLOT[s];
	for (int i = 0; i < u.count; i++) if (l.slot[SLOT_COMMANDS[u.first + i]]) return true;
	return false;
}
// a slot given a fighter's move(s): their own commands of it theirs (the rest of the slot's the row's); the row's own
// fighter: nothing given
void give(looks::Look &l, int f, int s, int who)
{
	const ui_slot &u = UI_SLOT[s];
	for (int i = 0; i < u.count; i++) l.slot[SLOT_COMMANDS[u.first + i]] = 0;
	if (who == looks::row_fighter(l, f, u.row)) return;
	for (int i : unit_of(who, s))
		for (uint16_t c : ENTRY_COMMANDS[who][size_t(i)]) l.slot[c] = uint8_t(who + 1);
}
// a slot's input as the lists write it (its first listed move's, the fighter's own first)
std::string slot_keys(int s, int f)
{
	for (int k = 0; k < looks::FIGHTERS; k++) {
		const int who = (f + k) % looks::FIGHTERS;
		for (int i : unit_of(who, s)) if (customise_moves::MOVES[who][size_t(i)].move.script >= 0) return move_keys(customise_moves::MOVES[who][size_t(i)]);
	}
	return "–";
}
// "Fill from": a fighter's whole moveset (every row theirs), no slot anyone else's; the base's own: as made
void fill_from(looks::Look &l, int f, int who)
{
	l.row.fill(who == f ? 0 : uint8_t(who + 1));
	l.slot = {};
}
int filled_from(const looks::Look &l, int f)
{
	if (looks::slots_set(l.slot)) return -1;
	for (uint8_t r : l.row) if (r != l.row[0]) return -1;
	return l.row[0] ? l.row[0] - 1 : f;
}
