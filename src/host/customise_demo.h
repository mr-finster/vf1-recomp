// Game > Customize's picture's demonstrations (customise.cpp asks for them, customise_preview.h runs them): a row of the
// moves shown by the fighter, the inputs that show its moves given to the fighter shown from the round's start (0x40
// forward, 0x80 back, 0x20 up, 0x10 down, 1 P, 2 K, 4 G), each held its frames. The throws' and the specials' rows by
// the commands that fighter has (their numbers in the game's special commands' lists: model1::row_specials)
#pragma once
#include "looks.h"

#include <algorithm>
#include <cstdint>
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
