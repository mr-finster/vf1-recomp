// Game > Customize's picture's demonstrations (customise.cpp asks for them, customise_preview.h runs them): a row of the
// moves shown by the fighter, the inputs that show its moves given to the fighter shown from the round's start (0x40
// forward, 0x80 back, 0x20 up, 0x10 down, 1 P, 2 K, 4 G), each held its frames. The throws' and the specials' rows by
// the commands that fighter has (their numbers in the game's special commands' lists: model1::row_specials)
#pragma once
#include "looks.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace customise_demo {

struct Step { uint8_t in; int frames; };
using Steps = std::vector<Step>;
constexpr uint8_t F = 0x40, B = 0x80, U = 0x20, D = 0x10, P = 1, K = 2, G = 4;
inline const Steps ROW_DEMO[looks::MOVE_ROWS] = {
	{ { 0, 3 }, { F, 50 }, { 0, 12 }, { B, 50 } },                                                       // stance: a walk in, a walk back
	{ { 0, 3 }, { P, 3 }, { 0, 34 }, { F, 4 }, { F | P, 3 }, { 0, 40 }, { P, 3 }, { 0, 5 }, { P, 3 }, { 0, 5 }, { P, 3 }, { 0, 30 } },   // P, f+P, P P P
	{ { 0, 3 }, { K, 3 }, { 0, 40 }, { F, 4 }, { F | K, 3 }, { 0, 45 }, { B, 4 }, { B | K, 3 }, { 0, 30 } },   // K, f+K, b+K
	{ { 0, 3 }, { D, 6 }, { D | P, 3 }, { D, 28 }, { D | K, 3 }, { D, 30 }, { 0, 10 } },                  // d+P, d+K
	{},                                                                                                   // (throws: the fighter's)
	{},                                                                                                   // (specials: the fighter's)
	{ { 0, 3 }, { U, 3 }, { 0, 8 }, { P, 3 }, { 0, 50 }, { U, 3 }, { 0, 8 }, { K, 3 }, { 0, 50 } },       // u then P, u then K
	{ { 0, 3 }, { F, 3 }, { 0, 3 }, { F, 3 }, { 0, 36 }, { B, 3 }, { 0, 3 }, { B, 3 }, { 0, 36 } },       // f,f, b,b
	{ { 0, 3 }, { F, 3 }, { 0, 3 }, { F, 3 }, { F | P, 3 }, { 0, 55 }, { B, 30 }, { F, 3 }, { 0, 3 }, { F, 3 }, { F | K, 3 }, { 0, 45 } },   // f,f+P, f,f+K
	{ { 0, 3 }, { D, 20 }, { K, 3 }, { 0, 45 }, { D, 20 }, { P, 3 }, { 0, 40 } },                         // rising K, rising P
	{ { 0, 3 }, { B, 3 }, { 0, 2 }, { F, 3 }, { F | P, 3 }, { 0, 50 }, { B, 30 }, { B, 3 }, { 0, 2 }, { F, 3 }, { F | K, 3 }, { 0, 45 } },   // b,f+P, b,f+K
	{ { 0, 3 }, { U | B, 3 }, { U | B | K, 3 }, { 0, 60 } },                                              // ub+K
	{} };                                                                                                 // (pounces: no one down to pounce on)
// (each special command's input as steps: the numbers SPECIAL_KEYS names)
inline Steps special_steps(int c)
{
	switch (c) {
	case 1: return { { F, 2 }, { F | P | G, 3 } };
	case 2: return { { K | G, 3 } };
	case 4: case 18: return { { D, 3 }, { D | K | G, 3 } };
	case 5: return { { F, 4 }, { F | P, 3 } };
	case 8: return { { D, 20 }, { F, 3 }, { F | K, 3 } };
	case 9: return { { F, 3 }, { 0, 3 }, { F, 3 }, { F | P, 3 } };
	case 10: return { { B, 3 }, { 0, 2 }, { F, 3 }, { F | P, 3 } };
	case 11: return { { B, 3 }, { D, 3 }, { D | P, 3 } };
	case 12: return { { B, 3 }, { 0, 3 }, { B, 3 }, { B | P | G, 3 } };
	case 14: case 32: return { { F, 3 }, { 0, 3 }, { F, 3 }, { F | P | K | G, 3 } };
	case 16: return { { B, 3 }, { D, 3 }, { D | F, 2 }, { F, 3 }, { F | P, 3 } };
	case 17: return { { F, 2 }, { F | K | G, 3 } };
	case 19: case 49: return { { P | K | G, 3 } };
	case 20: return { { B, 3 }, { 0, 3 }, { B, 3 }, { B | P, 3 } };
	case 21: return { { D, 4 }, { D | P | K, 3 } };
	case 25: return { { F, 3 }, { 0, 3 }, { F, 3 }, { F | K | G, 3 } };
	case 26: return { { D | F, 3 }, { D | F | P | K | G, 3 } };
	case 27: return { { D | B, 3 }, { D | B | P | K | G, 3 } };
	case 29: case 34: case 43: return { { B, 4 }, { B | P, 3 } };
	case 30: return { { D, 4 }, { D | P, 3 } };
	case 31: return { { F, 3 }, { 0, 3 }, { F, 3 }, { F | K, 3 } };
	case 33: return { { D, 3 }, { D | B, 2 }, { B, 3 }, { B | P, 3 } };
	case 35: return { { B, 3 }, { 0, 3 }, { B, 3 }, { B | K, 3 } };
	case 36: return { { D, 4 }, { D | K, 3 } };
	case 37: return { { D | F, 4 }, { D | F | K, 3 } };
	case 38: return { { F, 3 }, { B, 3 }, { B | P, 3 } };
	case 39: return { { P | G, 3 } };
	case 42: return { { F, 3 }, { D, 3 }, { D | P, 3 } };
	case 46: return { { P | K, 3 } };
	case 48: return { { F, 3 }, { 0, 3 }, { F, 3 }, { F | P | K, 3 } };
	default: return {};
	}
}
// (a row's demonstration: the moves table's rows' own steps; the throws' (walked in close: the first `prelude` frames,
// the other fighter drawn) and the specials' the first of that fighter's commands whose inputs are known (P+G first),
// from the round's start; cs: the fighter's commands in the row)
inline Steps row_demo(int row, std::vector<int> cs, bool &opponent, int &prelude)
{
	opponent = row == looks::R_THROWS;
	prelude = 0;
	if (row != looks::R_THROWS && row != looks::R_SPECIALS) return ROW_DEMO[row];
	std::stable_partition(cs.begin(), cs.end(), [](int c) { return c == 39; });
	Steps out;
	if (row == looks::R_THROWS) out = { { 0, 3 }, { F, 80 }, { 0, 2 } }, prelude = 90;   // (walked in: each run after the first starts close)
	int n = 0;
	for (int c : cs) {
		Steps st = special_steps(c);
		if (st.empty() || n >= (row == looks::R_THROWS ? 1 : 2)) continue;   // (a throw: the first, P+G if they have it)
		if (row != looks::R_THROWS) out.push_back({ 0, n ? 8 : 3 });
		out.insert(out.end(), st.begin(), st.end());
		out.push_back({ 0, row == looks::R_THROWS ? 130 : 110 });
		n++;
	}
	return n ? out : Steps{};
}

// ---- Every move (the owner, CUSTOMIZE-FAMILY.md "Every move can be demonstrated"): a row's list of its moves, each shown
// alone. The inputs that can do a move: a library (each its steps and how it's written, the arrows as the rows'
// keys), searched by tools/movelist on the game for every move of every fighter's rows (customise_moves.h: which of
// these does each, from what set-up, what it does); the preview plays the one found.
enum Family : uint8_t { F_HOLD, F_SINGLE, F_MOTION, F_COMBO, F_RISING, F_JUMP, F_DASH, F_SPECIAL };
// (what the move needs the round set up as, before its inputs: as the round starts; nearer (a short walk in: a move
// that comes out only at that distance); close (a walk in: throws); the other crouching (held down throughout); the
// other lying down; the other turned away, close behind them)
enum Setup : uint8_t { S_READY, S_NEAR, S_CLOSE, S_CROUCHING, S_DOWN, S_BEHIND, SETUPS };
constexpr int NEAR_WALK = 30, CLOSE_WALK = 80, WALK_REST = 5;   // (the walks in: frames forward, then still)
struct Script { Family family; std::string keys; Steps steps; };
inline const std::vector<Script> &library()
{
	static const std::vector<Script> lib = [] {
		std::vector<Script> v;
		struct Dir { uint8_t in; const char *arrow; };
		static const Dir DIRS[] = { { 0, "" }, { F, "→" }, { B, "←" }, { U, "↑" }, { D, "↓" }, { U | F, "↗" }, { U | B, "↖" }, { D | F, "↘" }, { D | B, "↙" } };
		struct Btn { uint8_t in; const char *name; };
		static const Btn BTNS[] = { { P, "P" }, { K, "K" }, { G, "G" }, { P | K, "P+K" }, { P | G, "P+G" }, { K | G, "K+G" }, { P | K | G, "P+K+G" } };
		for (const Dir &d : DIRS)   // (a direction held: walking, crouching, jumping)
			if (d.in) v.push_back({ F_HOLD, d.arrow, { { d.in, 40 } } });
		for (const Dir &d : DIRS)   // (a button with a direction: the direction first, then both)
			for (const Btn &b : BTNS)
				v.push_back({ F_SINGLE, std::string(d.arrow) + b.name, d.in ? Steps{ { d.in, 4 }, { uint8_t(d.in | b.in), 3 } } : Steps{ { b.in, 3 } } });
		for (const Dir &d : DIRS)   // (... or both at once)
			if (d.in)
				for (const Btn &b : BTNS) v.push_back({ F_SINGLE, std::string(d.arrow) + b.name, Steps{ { uint8_t(d.in | b.in), 3 } } });
		struct Motion { const char *arrows; Steps before; uint8_t last; };
		static const Motion MOTIONS[] = {
			{ "→→", { { F, 3 }, { 0, 3 }, { F, 3 } }, F }, { "←←", { { B, 3 }, { 0, 3 }, { B, 3 } }, B },
			{ "←→", { { B, 3 }, { 0, 2 }, { F, 3 } }, F }, { "→←", { { F, 3 }, { B, 3 } }, B },
			{ "↓↘→", { { D, 3 }, { D | F, 2 }, { F, 3 } }, F }, { "↓↙←", { { D, 3 }, { D | B, 2 }, { B, 3 } }, B },
			{ "←↓→", { { B, 3 }, { D, 3 }, { D | F, 2 }, { F, 3 } }, F }, { "→↓", { { F, 3 }, { D, 3 } }, D },
			{ "←↓", { { B, 3 }, { D, 3 } }, D }, { "↓←", { { D, 3 }, { D | B, 2 }, { B, 3 } }, B },
			{ "↓ →", { { D, 20 }, { F, 3 } }, F }, { "↓↓", { { D, 3 }, { 0, 3 }, { D, 3 } }, D } };
		for (const Motion &mo : MOTIONS) {
			if (mo.arrows == std::string("→→") || mo.arrows == std::string("←←")) {   // (a dash: the taps alone)
				Steps s = mo.before;
				s.push_back({ mo.last, 6 });
				v.push_back({ F_MOTION, mo.arrows, s });
			}
			for (const Btn &b : BTNS) {
				Steps s = mo.before;
				s.push_back({ uint8_t(mo.last | b.in), 3 });
				v.push_back({ F_MOTION, std::string(mo.arrows) + b.name, s });
			}
		}
		struct Combo { const char *keys; std::vector<uint8_t> presses; };
		static const Combo COMBOS[] = { { "P P", { P, P } }, { "P P P", { P, P, P } }, { "P P P P", { P, P, P, P } }, { "P K", { P, K } },
		                                { "P P K", { P, P, K } }, { "P P P K", { P, P, P, K } }, { "K K", { K, K } }, { "→P P", { uint8_t(F | P), P } },
		                                { "↓P P", { uint8_t(D | P), P } }, { "P →P", { P, uint8_t(F | P) } }, { "P ↓K", { P, uint8_t(D | K) } },
		                                { "K P", { K, P } }, { "←P P", { uint8_t(B | P), P } }, { "→K K", { uint8_t(F | K), K } } };
		for (int gap : { 7, 14 })
			for (const Combo &c : COMBOS) {
				Steps s;
				for (size_t i = 0; i < c.presses.size(); i++) {
					if (i) s.push_back({ 0, gap });
					const uint8_t dir = c.presses[i] & 0xf0;
					if (dir) s.push_back({ dir, 3 });
					s.push_back({ c.presses[i], 3 });
				}
				v.push_back({ F_COMBO, c.keys, s });
			}
		for (const Btn &b : { BTNS[0], BTNS[1], BTNS[3] })   // (rising: out of a crouch, the stick let go)
			for (const Dir &d : { DIRS[0], DIRS[1], DIRS[2] })
				v.push_back({ F_RISING, std::string("↓…") + d.arrow + b.name, { { D, 20 }, { uint8_t(d.in | b.in), 3 } } });
		for (const Dir &d : { DIRS[3], DIRS[5], DIRS[6] })   // (jumps: the button early, later, late; the stick let go or held)
			for (int w : { 4, 10, 20 })
				for (const Btn &b : { BTNS[0], BTNS[1] }) {
					v.push_back({ F_JUMP, std::string(d.arrow) + (w == 4 ? "" : w == 10 ? " " : "…") + b.name, { { d.in, 3 }, { 0, w }, { b.in, 3 } } });
					v.push_back({ F_JUMP, std::string(d.arrow) + (w == 4 ? "" : w == 10 ? " " : "…") + b.name, { { d.in, 3 + w }, { uint8_t(d.in | b.in), 3 } } });
				}
		for (int w : { 6, 12 })   // (a dash's button later in it)
			for (const Btn &b : { BTNS[0], BTNS[1] })
				v.push_back({ F_DASH, std::string("→→") + (w == 6 ? "…" : "……") + b.name, { { F, 3 }, { 0, 3 }, { F, w }, { uint8_t(F | b.in), 3 } } });
		for (int c = 0; c < 50; c++)
			if (Steps st = special_steps(c); !st.empty()) v.push_back({ F_SPECIAL, "#" + std::to_string(c), st });
		return v;
	}();
	return lib;
}

// (a move's plain name, the game having none: what it is, by its row and inputs, and what it was seen to do; its tags:
// the height it hits at (it hit a guard standing: low; it missed a crouching opponent: high; else mid), knocks down,
// how many hits)
enum MoveName : uint8_t {
	MN_MOVE, MN_STANCE, MN_WALK_F, MN_WALK_B, MN_CROUCH, MN_DASH_F, MN_DASH_B, MN_JUMP, MN_JUMP_F, MN_JUMP_B, MN_BACK_FLIP,
	MN_PUNCH, MN_KICK, MN_STRIKE, MN_SWEEP, MN_THROW, MN_THROW_BEHIND, MN_JUMP_PUNCH, MN_JUMP_KICK, MN_RISE_PUNCH,
	MN_RISE_KICK, MN_DASH_PUNCH, MN_DASH_KICK, MN_LUNGE_PUNCH, MN_LUNGE_KICK, MN_FLIP_KICK, MN_POUNCE, MN_DOWN_ATTACK,
	MN_LOW_ATTACK, MN_JUMP_ATTACK, MN_RISE_ATTACK, MN_DASH_ATTACK, MN_LUNGE, MN_SPECIAL, MN_COUNT };
enum MoveTag : uint8_t { T_HIGH = 1, T_MID = 2, T_LOW = 4, T_KNOCKDOWN = 8 };   // (and the hits, 2 or more, in the top half: tags >> 4)
// One move of a fighter's row (customise_moves.h's table, tools/movelist's): the library's inputs that do it (-1 none
// found: listed dimmed, "no demo"), from what set-up, its name and tags
struct Move { uint8_t row; int16_t script; uint8_t setup; uint8_t name; uint8_t tags; };
// (the down and behind set-ups' prelude, a fighter's own: the library's inputs from close, then the frames from the walk
// in's end to the move's own; script -1: none, that set-up can't be made for them)
struct Prelude { int16_t script; int16_t frames; };

// A list's move demonstrated: the set-up it needs (a walk in, the other crouching, knocked down or turned away first),
// then its inputs, then a rest. The other drawn for any set-up but the round's start's and the walk to mid range;
// `prelude`: the frames before the move's own inputs (run unseen); `other`: what the other holds all along. Empty:
// no inputs found for it, or the set-up can't be made.
inline Steps move_demo(const Move &e, Prelude down, Prelude behind, bool &opponent, int &prelude, uint8_t &other)
{
	opponent = false, prelude = 0, other = 0;
	if (e.script < 0 || size_t(e.script) >= library().size()) return {};
	Steps out = { { 0, 3 } };
	const int su = e.setup;
	if (su != S_READY) {
		out.push_back({ F, su == S_NEAR ? NEAR_WALK : CLOSE_WALK });
		out.push_back({ 0, WALK_REST });
		opponent = su != S_NEAR;
		other = su == S_CROUCHING ? D : 0;
	}
	if (su == S_DOWN || su == S_BEHIND) {   // (the fighter's own knock down, or turn round, first: its inputs, then its wait)
		const Prelude pre = su == S_DOWN ? down : behind;
		if (pre.script < 0 || size_t(pre.script) >= library().size()) return {};
		int n = 0;
		for (const Step &x : library()[size_t(pre.script)].steps) out.push_back(x), n += x.frames;
		if (pre.frames > n) out.push_back({ 0, pre.frames - n });
	}
	for (const Step &x : out) prelude += x.frames;
	const Steps &st = library()[size_t(e.script)].steps;
	out.insert(out.end(), st.begin(), st.end());
	out.push_back({ 0, 100 });
	return out;
}

// Each row's demonstration's safe framing: the box round what any fighter's version of it does (their models' places
// from the fighter's middle, in their own frame: forward, up, their right; a throw's, both fighters' from their
// midpoint; VF4's units: lo forward, up, right, hi forward, up, right), the most of the eight's with a margin, measured
// (tools/previewtest VF_DEMO_TABLE): the picture's first run framed by it, eased to the look's own once measured
inline const float SAFE[looks::MOVE_ROWS][6] = {
	{ -1.01f, 0.0f, -0.49f, 0.72f, 1.88f, 0.49f },   // (stance)
	{ -1.07f, 0.0f, -0.60f, 0.94f, 1.89f, 0.60f },   // (punches)
	{ -0.94f, 0.0f, -0.94f, 1.11f, 2.21f, 0.94f },   // (kicks)
	{ -0.95f, 0.0f, -0.77f, 1.01f, 1.88f, 0.77f },   // (low attacks)
	{ -1.83f, 0.0f, -1.52f, 1.88f, 3.02f, 1.52f },   // (throws: from the two's midpoint)
	{ -1.11f, 0.0f, -1.13f, 1.34f, 2.28f, 1.13f },   // (specials)
	{ -1.18f, 0.0f, -0.62f, 0.84f, 2.56f, 0.62f },   // (jumping attacks)
	{ -1.19f, 0.0f, -0.48f, 0.70f, 1.88f, 0.48f },   // (dashes)
	{ -1.11f, 0.0f, -1.17f, 1.40f, 2.28f, 1.17f },   // (dash attacks)
	{ -0.91f, 0.0f, -0.92f, 1.34f, 2.09f, 0.92f },   // (rising attacks)
	{ -1.15f, 0.0f, -0.90f, 1.11f, 2.22f, 0.90f },   // (lunges)
	{ -1.14f, 0.0f, -0.60f, 1.39f, 3.31f, 0.60f },   // (back flips)
	{ -1.2f, 0.0f, -0.8f, 1.2f, 2.3f, 0.8f },   // (pounces: no demonstration)
};

} // namespace customise_demo
