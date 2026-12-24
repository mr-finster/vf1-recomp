// Practice mode (Main menu > Practice): a versus against a dummy that never ends (both energies kept full, the
// clock held, no ring outs), with each hit's damage and both players' inputs on screen. The game's own pieces do the
// fight (Cheats > Fight switches, the select); this is what practice adds: the dummy's inputs, the damage read off the
// energies before they're refilled, and the inputs' history. No board here: the host feeds it each frame.
#pragma once
#include <random>
#include <cstdio>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace practice {

// The players' inputs as the host has them (pressed = 1; main.cpp's PL_*)
constexpr int GUARDED = 0x44;   // (next's stun: the host saw a strike guarded)
constexpr uint8_t P = 0x01, K = 0x02, G = 0x04, DOWN = 0x10, UP = 0x20, RIGHT = 0x40, LEFT = 0x80;
inline uint8_t mirror(uint8_t v) { return uint8_t((v & ~(RIGHT | LEFT)) | ((v & RIGHT) ? LEFT : 0) | ((v & LEFT) ? RIGHT : 0)); }   // (left and right swapped)

// The dummy's fighter (Practice's setting 0-7): the select's eight, by their place in its row (the cursor's column,
// backup RAM 40749c, player 2's 0x80 on)
constexpr int N_FIGHTERS = 8;
// The dummy's fighters: the select's eight. (Not Dural: made from player 2's Akira, the secret character's way, she
// came out bronze, not chrome, with a part of Akira's left on: the arcade's own Dural fight sets her look up in ways
// not found yet)
constexpr int N_DUMMY_FIGHTERS = N_FIGHTERS;
constexpr const char *FIGHTER_NAME[N_DUMMY_FIGHTERS] = { "Akira", "Pai", "Lau", "Wolf", "Jeffry", "Kage", "Sarah", "Jacky" };
// Each fighter's stage (by the select's column, as FIGHTER_NAME): the game's stage number (501161, the stage loaded),
// found in 1P fights (the stage is the fight's number less one, its opponent the stage's owner): 0 Jacky's (the beach,
// clouds), 1 Jeffry's (the canyon), 2 Sarah's (the city at night), 3 Kage's (the lake), 4 Pai's (the karst mountains),
// 5 Wolf's (the sunset), 6 Lau's (the desert), 7 Akira's (the dusk clouds). A versus takes the stage after 501160's
// (it's stepped on, and 7 round to 0, as the fight's set up): that's set one before
constexpr int STAGE_OF[N_FIGHTERS] = { 7, 4, 6, 5, 1, 3, 2, 0 };

// The dummy: what player 2 does. Guard is VF's own button: standing it guards highs and mids, crouching (Down) lows
enum Dummy { STAND, CROUCH, GUARD, GUARD_CROUCH, GUARD_RANDOM, COUNTER, PLAYBACK, N_DUMMY };   // (COUNTER: guards, then counters; PLAYBACK: a recording, on a loop. No CPU: VF2's, taken out there too)

// COUNTER's moves (Practice's Counter): the buttons, and a direction as the dummy faces (f toward the other fighter)
enum Dir { NONE, FWD, BACK, DOWN_, DOWN_FWD, DOWN_BACK, UP_, UP_FWD, UP_BACK };
struct CounterMove { const char *name; Dir dir; uint8_t buttons; };
constexpr CounterMove COUNTERS[] = {   // (every direction with every button; 18: d+P, the default)
	{ "P", NONE, 0x01 }, { "K", NONE, 0x02 }, { "P+K", NONE, 0x03 }, { "P+G", NONE, 0x05 }, { "K+G", NONE, 0x06 }, { "P+K+G", NONE, 0x07 },
	{ "f+P", FWD, 0x01 }, { "f+K", FWD, 0x02 }, { "f+P+K", FWD, 0x03 }, { "f+P+G", FWD, 0x05 }, { "f+K+G", FWD, 0x06 }, { "f+P+K+G", FWD, 0x07 },
	{ "b+P", BACK, 0x01 }, { "b+K", BACK, 0x02 }, { "b+P+K", BACK, 0x03 }, { "b+P+G", BACK, 0x05 }, { "b+K+G", BACK, 0x06 }, { "b+P+K+G", BACK, 0x07 },
	{ "d+P", DOWN_, 0x01 }, { "d+K", DOWN_, 0x02 }, { "d+P+K", DOWN_, 0x03 }, { "d+P+G", DOWN_, 0x05 }, { "d+K+G", DOWN_, 0x06 }, { "d+P+K+G", DOWN_, 0x07 },
	{ "df+P", DOWN_FWD, 0x01 }, { "df+K", DOWN_FWD, 0x02 }, { "df+P+K", DOWN_FWD, 0x03 }, { "df+P+G", DOWN_FWD, 0x05 }, { "df+K+G", DOWN_FWD, 0x06 }, { "df+P+K+G", DOWN_FWD, 0x07 },
	{ "db+P", DOWN_BACK, 0x01 }, { "db+K", DOWN_BACK, 0x02 }, { "db+P+K", DOWN_BACK, 0x03 }, { "db+P+G", DOWN_BACK, 0x05 }, { "db+K+G", DOWN_BACK, 0x06 }, { "db+P+K+G", DOWN_BACK, 0x07 },
	{ "u+P", UP_, 0x01 }, { "u+K", UP_, 0x02 }, { "u+P+K", UP_, 0x03 }, { "u+P+G", UP_, 0x05 }, { "u+K+G", UP_, 0x06 }, { "u+P+K+G", UP_, 0x07 },
	{ "uf+P", UP_FWD, 0x01 }, { "uf+K", UP_FWD, 0x02 }, { "uf+P+K", UP_FWD, 0x03 }, { "uf+P+G", UP_FWD, 0x05 }, { "uf+K+G", UP_FWD, 0x06 }, { "uf+P+K+G", UP_FWD, 0x07 },
	{ "ub+P", UP_BACK, 0x01 }, { "ub+K", UP_BACK, 0x02 }, { "ub+P+K", UP_BACK, 0x03 }, { "ub+P+G", UP_BACK, 0x05 }, { "ub+K+G", UP_BACK, 0x06 }, { "ub+P+K+G", UP_BACK, 0x07 },
};
constexpr int N_COUNTERS = int(sizeof COUNTERS / sizeof COUNTERS[0]);
constexpr size_t RECORD_MAX = 600;   // (a recording's frames: 10 s)
constexpr int N_SLOTS = 3, SLOT_RANDOM = N_SLOTS;   // (recordings kept; Practice > Recording's choices: one of them, or Random)

struct DummyInput {
	int kind = GUARD;
	uint32_t rng = 0x9e3779b9u;
	bool low = false;           // (GUARD_RANDOM: crouching now)
	std::vector<uint8_t> recs[N_SLOTS];   // (PLAYBACK: the inputs recorded, a frame each; none: it stands)
	uint64_t made[N_SLOTS] = {};   // (each recording's order made, 0 none: Random records over the oldest once all are made)
	uint64_t n_made = 0;
	int slot = 0;               // (PLAYBACK: the recording played, or SLOT_RANDOM: a recorded one picked at random each time round)
	int playing = -1;           // (the recording playing now, -1 none yet)
	size_t at = 0;
	int hold = 0;               // (GUARD_RANDOM: frames left before it may switch)
	int counter = 3;            // (COUNTER: its move, COUNTERS')
	bool guarded = false, hit = false;   // (COUNTER: a strike guarded and not answered yet; hit or thrown, not over it yet)
	int last = 0, since = 0;    // (COUNTER: the stun a frame ago; frames since the guard)
	uint8_t p1_last = 0;        // (COUNTER: player 1's buttons a frame ago)
	int coming = 0;             // (COUNTER: frames left of waiting for the strike player 1 pressed)
	int rest = 0;               // (COUNTER: frames left with nothing held after its move)
	int fire = 0;               // (COUNTER: frames left of the move held)
	// The dummy's input for the next frame (pressed = 1). COUNTER's, from the game: stun, the dummy's stun now (its
	// record's move word, -0x36's low four bits with its attack bit 0x2000 clear: 0 free, 4 then 2 a guard's, 1, 5 and 4
	// a hit's); hurt, it lost energy this frame; facing_right, which way it faces; attacked, player 1's strike is on its
	// way; left, its stun's own countdown (its record's -0x20, 2 frames a step). The move is pressed as that runs out, down
	// as it gets to 0, so it starts the first frame the game lets it (free again and then pressed, it came up to 19 frames
	// late). While player 1's next strike is coming (a string) it guards on, from its button's press (p1, player 1's
	// buttons now: the strike itself shows a frame or two later), the counter let go if it hasn't started
	uint8_t next(int stun = 0, bool hurt = false, bool facing_right = false, bool attacked = false, int left = 0, uint8_t p1 = 0)
	{
		switch (kind) {
		case COUNTER: {
			// (only a strike guarded: holding guard (2), a hit, a throw, its own move's recovery never)
			if (stun == GUARDED && last != GUARDED && !hit) { guarded = true; since = fire = rest = 0; } else since++;
			last = stun;
			const bool pressed = p1 & ~p1_last & 0x03;   // (P or K)
			p1_last = p1;
			if (pressed) coming = 6; else if (coming > 0) coming--;
			const bool string = attacked || coming > 0;
			if (string && fire > 0 && stun == GUARDED) { fire = 0; guarded = true; }
			if (hurt) { hit = true; guarded = false; fire = rest = 0; }   // (a hit, a throw: guard on)
			if (hit && stun == 0) hit = false;
			if (rest > 0) { rest--; return 0; }   // (after the move: no guard till it's over, else G cancels it)
			if (guarded && !string && since >= 3 && left <= 1) { fire = 4; guarded = false; }
			if (fire > 0) {   // (the move, held a few frames)
				if (--fire == 0) rest = 40;
				const CounterMove &c = COUNTERS[counter];
				const uint8_t f = facing_right ? RIGHT : LEFT, b = facing_right ? LEFT : RIGHT;
				const uint8_t v = c.dir == DOWN_ || c.dir == DOWN_FWD || c.dir == DOWN_BACK ? DOWN : c.dir == UP_ || c.dir == UP_FWD || c.dir == UP_BACK ? UP : 0;
				const uint8_t h = c.dir == FWD || c.dir == DOWN_FWD || c.dir == UP_FWD ? f : c.dir == BACK || c.dir == DOWN_BACK || c.dir == UP_BACK ? b : 0;
				const uint8_t d = uint8_t(v | h);
				return uint8_t(c.buttons | d);
			}
			return G;
		}
		case CROUCH: return DOWN;
		case GUARD: return G;
		case GUARD_CROUCH: return uint8_t(DOWN | G);
		case GUARD_RANDOM:
			if (--hold <= 0) {   // (a new stance every 0.3 to 1.3 s, either at random)
				rng = rng * 1664525u + 1013904223u;
				low = (rng >> 16) & 1;
				hold = 20 + int((rng >> 8) % 60);
			}
			return uint8_t(G | (low ? DOWN : 0));
		case PLAYBACK: {   // (kept as if facing left: turned round when it faces right, so forward stays forward after a switch of sides)
			if (playing < 0 || at >= recs[playing].size()) { playing = pick(); at = 0; }   // (each time round: Random's pick again)
			if (playing < 0) return 0;
			const uint8_t v = recs[playing][at++];
			return facing_right ? mirror(v) : v;
		}
		default: return 0;
		}
	}
	void restart() { at = 0; playing = -1; }   // (Playback from a recording's top, Random's pick made again)
	bool any() const { for (const auto &r : recs) if (!r.empty()) return true; return false; }
	// The recording Playback plays next: the one chosen, or Random's pick of those made (-1 none)
	int pick()
	{
		if (slot < N_SLOTS) return recs[slot].empty() ? -1 : slot;
		int have[N_SLOTS], n = 0;
		for (int i = 0; i < N_SLOTS; i++) if (!recs[i].empty()) have[n++] = i;
		if (n == 0) return -1;
		rng = rng * 1664525u + 1013904223u;
		return have[(rng >> 16) % unsigned(n)];
	}
	// The recording Record dummy makes: the one chosen; on Random the first not made yet, or else the oldest
	int record_slot() const
	{
		if (slot < N_SLOTS) return slot;
		int old = 0;
		for (int i = 0; i < N_SLOTS; i++) {
			if (recs[i].empty()) return i;
			if (made[i] < made[old]) old = i;
		}
		return old;
	}
};

// Practice's Random stage: 1 to n, never the last one's again (the game's own first stage came every time: its counter
// starts over with each Start)
inline int random_stage(int n)
{
	static int last = 0;
	static std::mt19937 rng{ std::random_device{}() };
	int s = std::uniform_int_distribution<int>(1, last ? n - 1 : n)(rng);
	if (last && s >= last) s++;
	return last = s;
}

// Each hit's damage and a combo's total, read off a fighter's energy each frame before it's refilled. Hits on one
// fighter less than COMBO_GAP frames apart are one combo. Kept too: the damage taken since practice started, and the
// best combo's
struct Damage {
	static constexpr int COMBO_GAP = 24, SHOW = 150;   // (frames: a combo's hits with the state not known, 0.4 s apart at most; shown 2.5 s after the last)
	static constexpr int REFILL_WAIT = 60;   // (frames able to act before a bar under two thirds is put back, about a second)
	int last = -1;              // (the energy last frame; -1 not known yet)
	int hit = 0, hits = 0, total = 0, all = 0, best = 0;
	uint64_t at = 0;            // (the frame of the last hit)
	bool any = false;
	int free_for = 0;           // (frames the fighter's been able to act since the last hit)
	// a frame's energy: a fall is a hit. state: the fighter able to act this frame (1: standing free, guarding,
	// attacking; 0: in a hit's stun, launched, down or getting up; -1 not known). A hit carries the combo on only if the
	// fighter hasn't been able to act since the last (a frame's grace: the game's word clears the frame a stun ends):
	// however long a juggle or a knockdown's, a hit after it's got up, or a jab after a jab it's recovered from, starts
	// a new one. Not known: the old way, hits 0.4 s apart at most
	void frame(int energy, uint64_t now, int state = -1)
	{
		if (state == 1) free_for++;
		if (last >= 0 && energy < last) {
			const int d = last - energy;
			const bool on = state < 0 ? now - at <= uint64_t(COMBO_GAP) : free_for < 2;
			free_for = 0;
			if (any && on) { hits++; total += d; }
			else { hits = 1; total = d; }
			hit = d; at = now; any = true; all += d;
			if (total > best) best = total;
		}
		last = energy;
	}
	void refilled(int energy) { last = energy; }   // (Infinite energy put it back: not a hit)
	// What the energy's to be this frame, of `full` (the note at its use)
	int bar(int e, int full, uint64_t now) const
	{
		const int low = (full * 2 + 4) / 5;
		if (any && free_for < 2) return e < low ? low : e;
		return e <= low || (e * 3 < full * 2 && free_for >= REFILL_WAIT) || !shown(now) ? full : e;
	}
	void reset() { *this = Damage(); }
	bool shown(uint64_t now) const { return any && now - at <= uint64_t(SHOW); }
	std::string text() const
	{
		if (!any) return "";
		if (hits > 1) return std::to_string(hits) + " hits " + std::to_string(total);
		return std::to_string(hit);
	}
	// The overlay's, as slanted ribbons (overlay.rml's .rb): the combo's hits (over 1), its damage, and a line of the
	// totals under them. Labels: the menu language's "Hit Combo", "Damage", "Total Damage", "Max Combo Damage" (escaped)
	std::string rml(bool combo_on, const std::string &l_combo, const std::string &l_damage, const std::string &l_total, const std::string &l_best) const
	{
		// Rows like the input list's, the number first: the last combo's damage always on top, its hits under it (over 1),
		// then the best combo's damage
		(void)combo_on; (void)l_total;
		std::string out;
		auto row = [&](int n, const std::string &label) { out += "<div class=\"dr\"><span class=\"dv\">" + std::to_string(n) + "</span><span class=\"dl\">" + label + "</span></div>"; };
		row(total, l_damage);
		if (hits > 1) row(hits, l_combo);
		(void)l_best;   // (Max Combo Damage: left out for now)
		return out;
	}
};

// A player's inputs as lines: one a change, its frames held counted on it, the newest first
struct InputLog {
	static constexpr size_t LINES = 13;   // (above the damage's block at the bottom)
	struct line { uint8_t bits; int frames; };
	std::deque<line> lines;
	void frame(uint8_t bits)
	{
		bits &= uint8_t(P | K | G | DOWN | UP | RIGHT | LEFT);
		if (!lines.empty() && lines.front().bits == bits) { if (lines.front().frames < 999) lines.front().frames++; return; }
		// (buttons pressed together by hand land a frame or two apart: P then P+K within 2 frames is one P+K line, as
		// fighting games' input displays show it; the direction the same, only buttons added)
		constexpr uint8_t BTN = P | K | G;
		if (!lines.empty() && lines.front().frames <= 2 && (bits & ~BTN) == (lines.front().bits & ~BTN) &&
		    (bits & BTN) != (lines.front().bits & BTN) && (bits & lines.front().bits & BTN) == (lines.front().bits & BTN) && (lines.front().bits & BTN)) {
			lines.front().bits = bits; lines.front().frames++; return;
		}
		lines.push_front({ bits, 1 });
		while (lines.size() > LINES) lines.pop_back();
	}
	void reset() { lines.clear(); }
	// a line's direction as an arrow ("" neutral)
	static std::string arrow(uint8_t b)
	{
		const bool u = b & UP, d = b & DOWN, l = b & LEFT, r = b & RIGHT;
		if (u && l) return "\xe2\x86\x96";   // ↖
		if (u && r) return "\xe2\x86\x97";   // ↗
		if (d && l) return "\xe2\x86\x99";   // ↙
		if (d && r) return "\xe2\x86\x98";   // ↘
		if (u) return "\xe2\x86\x91";
		if (d) return "\xe2\x86\x93";
		if (l) return "\xe2\x86\x90";
		if (r) return "\xe2\x86\x92";
		return "";
	}
	// the lines as RML, each: the direction's arrow (neutral: none), the buttons pressed as badges, its frames
	std::string rml() const
	{
		std::string out;
		bool any = false;
		for (const line &l : lines) any |= l.bits != 0;
		if (!any) return out;   // (nothing pressed in it: no lone count of frames)
		for (const line &l : lines) {
			out += "<div class=\"l\"><span class=\"n\">" + std::to_string(l.frames) + "</span><span class=\"a\">" + arrow(l.bits) + "</span><span class=\"pad\">";
			// (the pressed buttons only, as VF's own badges: P blue, K red, G green)
			if (l.bits & P) out += "<span class=\"sp\"></span><span class=\"d p\">P</span>";
			if (l.bits & K) out += "<span class=\"sp\"></span><span class=\"d k\">K</span>";
			if (l.bits & G) out += "<span class=\"sp\"></span><span class=\"d g\">G</span>";
			out += "</span></div>";
		}
		return out;
	}
};

} // namespace practice
