// Game > Customize's screen (customise.h): VF4 Recomp's customise.cpp, ported to VF1's looks (looks.h). The layout,
// the look, the controls, the try-on by resting, the profiles and their looks, the options and Random are VF4's; the
// categories are VF1's: the head, the upper body and the lower body (tabs over a list of the cast), the colours
// (skin, hair, top, bottoms, shoes: chips of each row's palette, and a colour of one's own), the moves (a preset: the
// fighter's own, another's whole moveset, a random mix; then the moveset row by row, each from any fighter) and the
// voice.
#include "customise.h"
#include "customise_moves.h"
#include "customise_demo.h"
#include "looks_model.h"
#include "online.h"
#include "text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>
#include <string>

namespace customise {

namespace {

const char *const NAMES[looks::FIGHTERS] = { "Akira Yuki", "Pai Chan", "Lau Chan", "Wolf Hawkfield", "Jeffry McWild", "Kage-Maru", "Sarah Bryant", "Jacky Bryant" };

// The items: the costume's two tabs, the six categories, the fighter's arrows, the profile, the fighter's saved looks
// and their options, the body's four tabs, then the panel's tiles (as many as the most a panel has: the colours' five
// rows, ROW apart, of 16 values and Custom; a panel shows only its own, the rest have no element), then the stage
constexpr int ROW = 18, LIST = looks::CAST + 1;
enum : int { TYPE_A = 0, TYPE_B = 1, CAT = 2, CATS = 6, PREV = CAT + CATS, NEXT, PROFILE, SLOT, OPTIONS = SLOT + looks::SLOTS, TAB, TABS = 4,
             TILE = TAB + TABS, TILES = 128, STAGE = TILE + TILES, COUNT };
enum : int { C_HEAD, C_UPPER, C_LOWER, C_COLOURS, C_MOVES, C_VOICE };
const tr::text CAT_NAME[CATS] = { tr::CU_HEAD, tr::CU_UPPER, tr::CU_LOWER, tr::CU_COLOURS, tr::CU_MOVES, tr::CU_VOICE };
const tr::text TAB_NAME[2][TABS] = { { tr::CU_TAB_ALL, tr::CU_TAB_TORSO, tr::CU_TAB_ARMS, tr::CU_TAB_HANDS }, { tr::CU_TAB_ALL, tr::CU_TAB_HIPS, tr::CU_TAB_LEGS, tr::CU_TAB_FEET } };
const tr::text ROW_NAME[looks::COLOURS] = { tr::CU_SKIN, tr::CU_HAIR, tr::CU_TOP, tr::CU_BOTTOMS, tr::CU_SHOES };
// each body tab's places (looks.h's parts)
const std::vector<int> PLACES[2][TABS] = {
	{ { looks::P_TORSO, looks::P_UPPER_ARMS, looks::P_FOREARMS, looks::P_HANDS }, { looks::P_TORSO }, { looks::P_UPPER_ARMS, looks::P_FOREARMS }, { looks::P_HANDS } },
	{ { looks::P_HIPS, looks::P_THIGHS, looks::P_SHINS, looks::P_FEET }, { looks::P_HIPS }, { looks::P_THIGHS, looks::P_SHINS }, { looks::P_FEET } } };

int at = 0, costume = 0, cat = 0;   // (the fighter, the costume shown, the category shown)
int tab[2] = { 0, 0 };              // (the upper body's tab, the lower body's)
// The moves' panel's tiles: the preset (0: the fighter's own, another's whole moveset, a random mix), then the rows
// (1-13, looks.h's), each its name, its inputs and its fighter
const tr::text MOVE_ROW_NAME[looks::MOVE_ROWS] = { tr::CU_R_STANCE, tr::CU_R_PUNCHES, tr::CU_R_KICKS, tr::CU_R_LOW, tr::CU_R_THROWS, tr::CU_R_SPECIALS,
                                                   tr::CU_R_JUMP, tr::CU_R_DASH, tr::CU_R_DASH_ATTACK, tr::CU_R_RISING, tr::CU_R_LUNGE, tr::CU_R_FLIP, tr::CU_R_DOWN };
const tr::text MOVE_ROW_DESC[looks::MOVE_ROWS] = { tr::CU_D_STANCE, tr::CU_D_PUNCHES, tr::CU_D_KICKS, tr::CU_D_LOW, tr::CU_D_THROWS, tr::CU_D_SPECIALS,
                                                   tr::CU_D_JUMP, tr::CU_D_DASH, tr::CU_D_DASH_ATTACK, tr::CU_D_RISING, tr::CU_D_LUNGE, tr::CU_D_FLIP, tr::CU_D_DOWN };
// (each row's inputs, the player facing right, as the moves table has them for everyone: the commands that fire its
// moves, found by the fighter's move number in RAM. The throws' and the specials' are each fighter's own: SPECIAL_KEYS)
const char *const MOVE_ROW_KEYS[looks::MOVE_ROWS] = { "→ ←", "P →P ←P", "K →K ←K", "↓P ↓K", "", "", "↑P ↑K", "→→ ←←", "→→P →→K", "↓…P ↓…K",
                                                      "←→P ←→K ↘P", "↖K", "↑P" };
// The special commands' inputs (fdb820's lists, by their number: the code that looks them up, fe8a07 on, tests the
// buttons and the stick's last taps for each; found by a list of markers, one move each, and pressing every input).
// Some are only for states (behind the opponent: 40, 41) or not found (""): not shown
const char *const SPECIAL_KEYS[50] = {
	"", "→P+G", "K+G", "", "↓K+G", "→P", "", "", "↓ →K", "→→P",   // 0-9
	"←→P", "←↓P", "←←P+G", "", "→→P+K+G", "", "←↓→P", "→K+G", "↓K+G", "P+K+G",   // 10-19
	"←←P", "↓P+K", "", "", "", "→→K+G", "↘P+K+G", "↙P+K+G", "", "←P",   // 20-29
	"↓P", "→→K", "→→P+K+G", "↓←P", "←P", "←←K", "↓K", "↘K", "→←P", "P+G",   // 30-39
	"", "", "→↓P", "←P", "", "", "P+K", "", "→→P+K", "P+K+G" };   // 40-49
constexpr int BEHIND[2] = { 40, 41 };   // (P+G behind the opponent)
using Steps = customise_demo::Steps;
looks::Look random_mix_dealt;       // (the preset's last random mix: shown as Random mix while the rows are it)
int demo_row = -1, demo_who = -1;   // (the picture's demonstration asked for: the row and its fighter, -1 none)
std::string test_clip;              // (the clipboard of a hidden test run: the user's left alone)
bool test_clip_on = false;          // (tests: test_clipboard, the clipboard test_clip)
void clip_set(const std::string &t) { if (getenv("VF_HIDDEN") || test_clip_on) test_clip = t; else SDL_SetClipboardText(t.c_str()); }
std::string clip_get()
{
	if (getenv("VF_HIDDEN") || test_clip_on) return test_clip;
	char *c = SDL_GetClipboardText();
	std::string t = c ? c : "";
	SDL_free(c);
	return t;
}
int prof = 0;                       // (the profile whose looks are changed: player 1's as the screen opens)

int wrap(int i, int n) { return ((i % n) + n) % n; }
int fighter() { return at; }
std::string E(const std::string &s) { return menu_escape(s); }
std::string two(int n) { return (n < 10 ? "0" : "") + std::to_string(n); }
std::string hex6(uint32_t c) { char b[8]; snprintf(b, sizeof b, "%06X", unsigned(c) & 0xFFFFFF); return b; }

// The hints at the bottom: a pad's button or a keyboard's key, then what it does
// (act: a click on it does what the key does, menu_page::on_act's "key:NAME", SDL's key names: the mouse does what a key can)
std::string hint(const char *key, tr::text what, const char *act = nullptr)
{
	return "<div class=\"hint" + std::string(act ? " cu-act\" data-act=\"key:" + std::string(act) : "") + "\"><div class=\"key\">" + E(key) + "</div><div>" + E(what) + "</div></div>";
}

bool is_list(int c) { return c != C_COLOURS && c != C_MOVES; }
bool is_body(int c) { return c == C_UPPER || c == C_LOWER; }
int list_size(int c) { return c == C_MOVES ? looks::MOVE_ROWS + 1 : c == C_VOICE ? looks::FIGHTERS + 1 : LIST; }
bool moves_tile(int t) { return t >= 0 && t <= looks::MOVE_ROWS; }   // (the preset, then the rows: Left / Right turn each)
int list_cols(int n) { return n > 28 ? 3 : 2; }
const std::vector<int> &places(int c) { return PLACES[c == C_LOWER][tab[c == C_LOWER]]; }

// The picture's camera round the fighter (customise_preview.h's camera()), VF4's: turned with the right stick, J and
// L or the mouse dragged over the picture, nearer and further with the triggers, I and K or the wheel (nearer than
// PICTURE_AT, enlarged: the face, the hands), that close view moved up and down with the stick, U and M or a drag, back
// to the category's view with R3 or Home
struct Cam
{
	float yaw = 135, dist = 2.8f, height = 0.5f;   // (height: the point of the picture at the box's middle, 0 its top, 1 its foot)
	void clamp()
	{
		yaw = std::fmod(std::fmod(yaw, 360.0f) + 360.0f, 360.0f);
		dist = std::clamp(dist, 0.6f, 4.2f);
		height = std::clamp(height, 0.0f, 1.0f);
	}
	bool operator!=(const Cam &o) const { return yaw != o.yaw || dist != o.dist || height != o.height; }
};
Cam cam, cam_sent{ -1, -1, -1 };
// Each fighter's eyes over their floor, in the Ready stance (VF4's units: the preview's, half the fighters' distance
// apart as a round starts), the select's order: measured in the preview's own pictures, first from PICTURE_AT (the
// rows of their eyes, about 249 pixels a unit at 1280 x 720, their middle MIDDLE at the box's; their feet at 0), then
// put right by the Head view's (each one's eyes against the line 0.40 down the box). Jeffry's and Jacky's stances move
// their heads the most (Jeffry's by about 0.15). VF4's run from Lion's 1.30 to Jacky's 1.60
constexpr float EYES[looks::FIGHTERS] = { 1.57f, 1.46f, 1.46f, 1.49f, 1.64f, 1.53f, 1.50f, 1.55f };
float eyes_over_floor(int f) { return EYES[f >= 0 && f < looks::FIGHTERS ? f : 0]; }
float shown = 1, middle = 0.5f;   // (the host's: the part of the picture's height the box shows; the fighter's middle in it)
// A view of fighter f, VF4's: enlarged z28 times what's seen from 2.8 (dist 2.8 / z28), the point `over` the floor at
// `down` of the way down the box. The picture's made from PICTURE_AT, where that point's at v (the fighter's middle at
// `middle`, a unit 1 / (2 PICTURE_AT tan 22.5) of the picture), enlarged PICTURE_AT / dist; the point at the box's
// middle (the camera's height) is v less the way from the middle to `down`, in the picture shown
Cam view(float yaw, float z28, float over, float down)
{
	Cam c;
	c.yaw = yaw;
	c.dist = 2.8f / z28;
	const float z = std::max(1.0f, PICTURE_AT / c.dist);
	const float v = middle - (over - MIDDLE) / (2 * std::max(c.dist, PICTURE_AT) * HALF_VIEW);
	c.height = std::clamp(v - (down - 0.5f) * shown / z, 0.0f, 1.0f);
	return c;
}
// Each category's own view (VF4's table, CUSTOMIZE-SPEC.md's), the camera moved there quickly (eased, a quarter of a
// second) when the category or the fighter changes: the head close on the face, the eyes at the same place for every
// fighter; the upper body from the head; the lower body the legs and shoes, the floor at the same place; colors the
// whole fighter, and the voice. Each fighter fills the views alike: enlarged by 1.5 over their eyes' height, the head's
// by its square root (heads differ less than heights). Moves: the whole fighter from PICTURE_AT, nothing enlarged (a
// demonstration frames its move itself, and is never enlarged). The player's own turning or zoom takes over till the next change; Home and
// R3 go back to the category's view.
Cam framing(int c, int f)
{
	const float eyes = eyes_over_floor(f), g = 1.5f / eyes, gh = std::sqrt(g);
	switch (c) {
	case C_HEAD: return view(135, 1.93f * gh, eyes, 0.40f);
	case C_UPPER: return view(135, 1.81f * g, eyes, 0.17f);
	case C_LOWER: return view(115, 1.6f * g, 0, 0.90f);
	case C_MOVES: return view(135, 2.8f / PICTURE_AT, MIDDLE, 0.5f);
	default: return view(135, 1.0f * g, 0, 0.84f);   // (colors, voice)
	}
}
Cam cam_goal;
bool easing = false;
bool easing_reset = false;   // (the ease is Reset's, asked for: the player's held keys don't cancel it)
int cam_cat = -1, cam_fighter = -1;   // (the category and fighter whose view was last gone to)
float cam_shown = 0, cam_middle = 0;  // (and the host's measures then: the box's size changed, the view's worked out again)
void ease_to(const Cam &g, bool reset = false) { cam_goal = g; easing = true; easing_reset = reset; }
void steered() { if (!easing_reset) easing = false; }   // (the player's own move)
SDL_FRect cam_box{};
bool dragging = false;
bool held_j = false, held_l = false, held_i = false, held_k = false, held_u = false, held_m = false;
bool held_a = false, held_d = false, held_w = false, held_s = false;   // (W/A/S/D: the same as I/J/K/L)

// Trying on: the tile under the cursor is shown on the fighter once the cursor has rested on it a moment (a sweep across
// the list starts nothing); A keeps it, leaving it goes back to the look kept
constexpr uint64_t SETTLE_NS = 150'000'000;
int hover = -1;
uint64_t hover_since = 0;
looks::Look sent{};
int sent_fighter = -1, sent_costume = -1;
uint64_t cam_last = 0;

int list_row = -1;   // (the list open: its row; -1 the rows)
void steer(float dt)
{
	float turn = 0, zoom = 0, rise = 0;
	if (held_j || held_a) turn -= 1;
	if (held_l || held_d) turn += 1;
	if (held_i || held_w) zoom -= 1;
	if (held_k || held_s) zoom += 1;
	if (held_u) rise += 1;
	if (held_m) rise -= 1;
	int n = 0;
	if (SDL_JoystickID *ids = SDL_GetGamepads(&n)) {
		for (int i = 0; i < n; i++)
			if (SDL_Gamepad *g = SDL_GetGamepadFromID(ids[i])) {
				auto axis = [g](SDL_GamepadAxis a) {
					const float v = SDL_GetGamepadAxis(g, a) / 32767.0f;
					return std::fabs(v) < 0.2f ? 0.0f : v;
				};
				turn += axis(SDL_GAMEPAD_AXIS_RIGHTX);
				rise -= axis(SDL_GAMEPAD_AXIS_RIGHTY);
				if (list_row < 0 && cat != C_MOVES) zoom += axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) - axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);   // (Moves': its groups)
			}
		SDL_free(ids);
	}
	if (turn != 0 || zoom != 0 || rise != 0) steered();
	cam.yaw -= turn * 120 * dt;   // (VF1's yaw VF4's mirrored, customise_preview.h: turned the other way, so they turn on the screen as VF4's)
	cam.dist += zoom * 1.6f * dt;
	cam.height -= rise * 0.45f * dt;
	cam.clamp();
}

// The moves' preset, as Left / Right turn it: 0 the fighter's own, 1-7 the others' whole movesets (the select's order,
// the fighter left out), 8 a random mix (any mix: Random mix's, or the rows chosen one by one)
constexpr int PRESETS = looks::FIGHTERS + 1;
int preset_of(const looks::Look &l, int f)
{
	const int one = looks::moves_from(l, f);
	if (one < 0) return PRESETS - 1;
	return one == f ? 0 : one < f ? one + 1 : one;
}
int preset_fighter(int p, int f) { return p == 0 ? f : p - 1 < f ? p - 1 : p; }   // (presets 0-7)
// (the preset's words: "Lau's own", "All Pai's", "Random mix" (the rows the preset's last random one), "Your mix")
std::string preset_words(const looks::Look &l, int f)
{
	const int p = preset_of(l, f);
	if (p == 0) return tr::fill(tr::CU_MV_OWN_OF, { { "fighter", looks::fighter_name(f) } });
	if (p < PRESETS - 1) return tr::fill(tr::CU_MV_ALL_OF, { { "fighter", looks::fighter_name(preset_fighter(p, f)) } });
	return std::string(l.row == random_mix_dealt.row ? tr::CU_MV_RANDOM : tr::CU_MV_MIX);
}
// (a row's demonstration: customise_demo.h's, the throws' and specials' by that fighter's commands, the board's)
Steps row_demo(const Host &h, int row, int who, bool &opponent, int &prelude)
{
	return customise_demo::row_demo(row, h.specials ? h.specials(who, row == looks::R_THROWS) : std::vector<int>{}, opponent, prelude);
}
// (the throws' inputs the specials' fighter has a special on: the specials' wins, one command an input; "" none:
// "→→P: Akira's special", HTML)
std::string gives_way(const Host &h, const looks::Look &l, int f)
{
	if (!h.specials) return "";
	const int tw = looks::row_fighter(l, f, looks::R_THROWS), sw = looks::row_fighter(l, f, looks::R_SPECIALS);
	if (tw == sw) return "";
	const std::vector<int> th = h.specials(tw, true), sp = h.specials(sw, false);
	std::string keys;
	for (int c : th)
		if (*SPECIAL_KEYS[c] && std::find(sp.begin(), sp.end(), c) != sp.end()) keys += (keys.empty() ? "" : " ") + std::string(SPECIAL_KEYS[c]);
	if (keys.empty()) return "";
	std::string g = menu_escape(tr::fill(tr::CU_MV_GIVES_WAY, { { "fighter", looks::fighter_name(sw) } }));
	const size_t at = g.find("{keys}");
	if (at != std::string::npos) g.replace(at, 6, "<span class=\"cu-keys\">" + menu_escape(keys) + "</span>");
	return g;
}
// (a row's inputs: the moves table's rows' own; the throws' and specials' those of the fighter's list (the board's),
// up to `most`)
std::string row_keys(const Host &h, int row, int who, int most)
{
	if (row != looks::R_THROWS && row != looks::R_SPECIALS) return MOVE_ROW_KEYS[row];
	std::vector<std::string> keys;
	if (h.specials) {
		std::vector<int> cs = h.specials(who, row == looks::R_THROWS);
		std::stable_partition(cs.begin(), cs.end(), [](int c) { return c == 39; });   // (P+G first)
		for (int c : cs)
			if (c >= 0 && c < 50 && *SPECIAL_KEYS[c] && std::find(keys.begin(), keys.end(), SPECIAL_KEYS[c]) == keys.end() && int(keys.size()) < most) keys.push_back(SPECIAL_KEYS[c]);
	}
	std::string out;
	for (const std::string &k : keys) out += (out.empty() ? "" : " ") + k;
	return out;
}

} // namespace

// ---- every move (the owner, CUSTOMIZE-FAMILY.md): a row's list, A on the row; each move as tools/movelist found it ----
std::set<uint64_t> no_demo;   // (a move whose check, unseen, failed on a fighter: dimmed from then on (no_demo_key))
uint64_t no_demo_key(int wearer, int who, unsigned number) { return uint64_t(wearer) << 40 | uint64_t(who) << 32 | number; }
int demo_idx = -1;   // (the picture's demonstration asked for in the list: the move's place, -1 none)
const tr::text MOVE_NAME[customise_demo::MN_COUNT] = {
	tr::CU_MN_MOVE, tr::CU_MN_STANCE, tr::CU_MN_WALK_F, tr::CU_MN_WALK_B, tr::CU_MN_CROUCH, tr::CU_MN_DASH_F, tr::CU_MN_DASH_B, tr::CU_MN_JUMP,
	tr::CU_MN_JUMP_F, tr::CU_MN_JUMP_B, tr::CU_MN_BACK_FLIP, tr::CU_MN_PUNCH, tr::CU_MN_KICK, tr::CU_MN_STRIKE, tr::CU_MN_SWEEP, tr::CU_MN_THROW,
	tr::CU_MN_THROW_BEHIND, tr::CU_MN_JUMP_PUNCH, tr::CU_MN_JUMP_KICK, tr::CU_MN_RISE_PUNCH, tr::CU_MN_RISE_KICK, tr::CU_MN_DASH_PUNCH,
	tr::CU_MN_DASH_KICK, tr::CU_MN_LUNGE_PUNCH, tr::CU_MN_LUNGE_KICK, tr::CU_MN_FLIP_KICK, tr::CU_MN_POUNCE, tr::CU_MN_DOWN_ATTACK,
	tr::CU_MN_LOW_ATTACK, tr::CU_MN_JUMP_ATTACK, tr::CU_MN_RISE_ATTACK, tr::CU_MN_DASH_ATTACK, tr::CU_MN_LUNGE, tr::CU_MN_SPECIAL };
// (a row's moves for a fighter, in the table's order)
std::vector<const customise_moves::Entry *> list_moves(int who, int row)
{
	std::vector<const customise_moves::Entry *> out;
	if (who < 0 || who >= looks::FIGHTERS || row < 0) return out;
	for (const customise_moves::Entry &e : customise_moves::MOVES[who]) if (e.move.row == row) out.push_back(&e);
	return out;
}
// (a move's name: VF1's published one where it surely matches (the fighter, the input and the kind agree with the move
// list; docs/VF1-MOVE-NAMES.md in the private repo is the check sheet, its sources), the same in every language; else
// its plain kind from customise_moves.h. Keyed by the fighter and the move number the probe saw)
struct KnownName { int8_t fighter; uint16_t number; const char *name; };
const KnownName KNOWN_NAMES[] = {
	{ 0, 0x0f1, "Dashing Elbow" },   // (Akira's →→P, specials)
	{ 0, 0x2b8, "Jumping Kick" },   // (Akira's →→K, specials)
	{ 1, 0x2fd, "Crescent Kick" },   // (Pai's K+G, specials)
	{ 1, 0x2fe, "Sweep" },   // (Pai's ↓K+G, specials)
	{ 1, 0x0f8, "Wrist Twist" },   // (Pai's P+G, throws)
	{ 1, 0x11c, "Falling DDT" },   // (Pai's →↓P, throws)
	{ 1, 0x32c, "Reaping Throw" },   // (Pai's →→P+K, throws)
	{ 1, 0x302, "Kickflip" },   // (Pai's ↖K, back flips)
	{ 2, 0x338, "Crescent Kick" },   // (Lau's K+G, specials)
	{ 2, 0x1a6, "Sweep" },   // (Lau's ↓K+G, specials)
	{ 2, 0x1e9, "Flip" },   // (Lau's P+G, throws)
	{ 2, 0x150, "Piggyback Drop" },   // (Lau's ←P, throws)
	{ 2, 0x008, "Heel Kick" },   // (Lau's ↓K, low)
	{ 2, 0x302, "Kickflip" },   // (Lau's ↖K, back flips)
	{ 3, 0x183, "Body Slam" },   // (Wolf's →P, throws)
	{ 3, 0x1df, "Twirl & Hurl" },   // (Wolf's ←↓→P, throws)
	{ 3, 0x111, "Running Clothesline" },   // (Wolf's →→P, specials)
	{ 4, 0x120, "Power Slam" },   // (Jeffry's →P, throws)
	{ 4, 0x122, "Backbreaker" },   // (Jeffry's P+G, throws)
	{ 4, 0x2a3, "Dashing Uppercut" },   // (Jeffry's →→P, specials)
	{ 5, 0x206, "Double Footed Sweep" },   // (Kage's →→K, specials)
	{ 5, 0x336, "Heel Kick" },   // (Kage's ↓K+G, specials)
	{ 5, 0x302, "Backward Kickflip" },   // (Kage's ←←K, specials)
	{ 5, 0x025, "Hip Throw" },   // (Kage's P+G, throws)
	{ 5, 0x35b, "Forward Kickflip" },   // (Kage's ↖K, back flips)
	{ 6, 0x0ee, "Suplex" },   // (Sarah's P+G, throws)
	{ 6, 0x2c1, "Lunging Knee" },   // (Sarah's →→K, specials)
	{ 6, 0x202, "Crouching Side Kick" },   // (Sarah's ↓K+G, specials)
	{ 6, 0x303, "Toe Kick" },   // (Sarah's ↓K, specials)
	{ 6, 0x356, "Kickflip" },   // (Sarah's ↖K, back flips)
	{ 6, 0x0ff, "Jumping Clothesline" },   // (Sarah's →→P, throws)
	{ 7, 0x1a3, "Crescent Kick" },   // (Jacky's K+G, specials)
	{ 7, 0x113, "Brainbuster" },   // (Jacky's P+G, throws)
	{ 7, 0x366, "Punt Kick" },   // (Jacky's →→K, specials)
	{ 7, 0x202, "Sidekick" },   // (Jacky's ↓K+G, specials)
	{ 7, 0x138, "Snap Kick" },   // (Jacky's ↓K, specials)
	{ 7, 0x0ff, "Jumping Clothesline" },   // (Jacky's →→P, throws)
};
std::string move_name(int who, const customise_moves::Entry &e)
{
	for (const KnownName &k : KNOWN_NAMES) if (k.fighter == who && k.number == e.number) return k.name;
	return MOVE_NAME[e.move.name];
}
// (its inputs as the rows write them; none found: a dash)
std::string move_keys(const customise_moves::Entry &e)
{
	if (e.move.script < 0) return "–";
	const customise_demo::Script &sc = customise_demo::library()[size_t(e.move.script)];
	if (sc.family == customise_demo::F_SPECIAL) {
		const int c = atoi(sc.keys.c_str() + 1);
		return c > 0 && c < 50 && *SPECIAL_KEYS[c] ? SPECIAL_KEYS[c] : "–";
	}
	return sc.keys;
}
// (what it does: its height, knocks down, its hits; or "no demo")
std::string move_tags(const customise_moves::Entry &e)
{
	std::vector<std::string> t;
	const uint8_t g = e.move.tags;
	if (g & customise_demo::T_HIGH) t.push_back(tr::CU_MT_HIGH);
	if (g & customise_demo::T_MID) t.push_back(tr::CU_MT_MID);
	if (g & customise_demo::T_LOW) t.push_back(tr::CU_MT_LOW);
	// (knocks down: not said; the probe's test (the other not back in their stance within a second) also catches a
	// long stagger, so a jab could read "knocks down")
	if (g >> 4) t.push_back(tr::fill(tr::CU_MT_HITS, { { "n", std::to_string(g >> 4) } }));
	std::string out;
	for (const std::string &x : t) out += (out.empty() ? "" : " · ") + x;
	return out;
}
// (its demonstration: customise_demo::move_demo, with the fighter's own preludes)
customise_demo::Steps move_steps(const customise_moves::Entry &e, int who, bool &opponent, int &prelude, uint8_t &other)
{
	return customise_demo::move_demo(e.move, customise_moves::DOWN_PRELUDE[who], customise_moves::BEHIND_PRELUDE[who], opponent, prelude, other);
}

#include "customise_slots_ui.inc"

void test_clipboard(const std::string &text) { test_clip_on = true; test_clip = text; }
std::string test_clipboard() { return test_clip; }
int test_list() { return list_row; }
int test_picking() { return picking; }
int test_slots() { return slot_count(); }
int test_slot_row(int s) { return s >= 0 && s < slot_count() ? UI_SLOT[s].row : -1; }
int test_slot_line() { return sl_line; }

void test_show(int f, int c, int t)
{
	at = wrap(f, looks::FIGHTERS);
	cat = std::clamp(c, 0, CATS - 1);
	if (is_body(cat)) tab[cat == C_LOWER] = std::clamp(t, 0, TABS - 1);
	(void)t;
}

menu_page page(Host &h)
{
	prof = std::clamp(h.book.player[0], 0, looks::PROFILES - 1);
	auto profile = [&h]() -> looks::Profile & { return h.book.profiles[size_t(prof)]; };
	auto look = [profile]() -> looks::Look & { return profile().worn(fighter()); };
	auto slot = [profile]() -> looks::Slot & { looks::Profile &p = profile(); return p.slots[size_t(fighter())][p.active[size_t(fighter())]]; };
	auto exists = [look](int c, int t) {
		if (c == C_COLOURS) return t >= 0 && t < TILES && t % ROW <= looks::VALUES;   // (16 values, then Custom)
		if (c == C_MOVES && list_row >= 0)   // (a row's list: its fighter, then its moves)
			return t >= 1 && t <= int(list_moves(looks::row_fighter(look(), fighter(), list_row), list_row).size());
		if (c == C_MOVES) return moves_tile(t);
		return t >= 0 && t < list_size(c);
	};
	auto is_on = [look](int c, int t) {
		const looks::Look &l = look();
		switch (c) {
		case C_HEAD: return l.head == t;
		case C_UPPER: case C_LOWER: return std::all_of(places(c).begin(), places(c).end(), [&](int p) { return l.part[size_t(p)] == t; });
		case C_COLOURS: return t % ROW == looks::VALUES ? l.rgb[size_t(t / ROW)] != 0 : l.rgb[size_t(t / ROW)] == 0 && l.colour[size_t(t / ROW)] == t % ROW;
		case C_MOVES: return false;   // (the rows are values, turned: never tried on)
		default: return l.voice == t;
		}
	};
	// a look with one tile of a category on (the moves: turned, never tried on by resting)
	auto with = [](looks::Look l, int c, int t) {
		switch (c) {
		case C_HEAD: l.head = uint8_t(t); break;
		case C_UPPER: case C_LOWER: for (int p : places(c)) l.part[size_t(p)] = uint8_t(t); break;
		case C_COLOURS: if (t % ROW != looks::VALUES) l.colour[size_t(t / ROW)] = uint8_t(t % ROW), l.rgb[size_t(t / ROW)] = 0; break;
		case C_MOVES: break;
		default: l.voice = uint8_t(t);
		}
		return l;
	};
	// the size guard: a tile that would put a torso on a frame it doesn't fit (looks_model.h), 0 none, 1 too big, 2 small
	auto guard = [look, with](int c, int t) {
		if (c != C_UPPER) return 0;
		if (c == C_UPPER && std::find(places(c).begin(), places(c).end(), looks::P_TORSO) == places(c).end()) return 0;
		return looks::size_guard(with(look(), c, t), fighter());
	};
	auto guard_why = [look, with](int c, int t, int g) {
		return tr::fill(g == 1 ? tr::CU_TOO_BIG : tr::CU_TOO_SMALL, { { "fighter", looks::frame_of(with(look(), c, t), fighter()) } });
	};
	auto send = [&h](const looks::Look &l) {
		if (sent_fighter == fighter() && sent_costume == costume && sent == l) return;
		sent = l, sent_fighter = fighter(), sent_costume = costume;
		if (h.show) h.show(fighter(), costume, l);
	};
	// (the look as kept, nothing tried on; but in Moves, where nothing's tried on by resting, the row rested on still
	// demonstrated: a row turned, Random, another fighter, and the picture goes on showing it with the new moves)
	auto show = [look, send] { if (cat != C_MOVES) hover = -1; send(look()); };
	auto put_on = [&h, look, with, send](int c, int t) {
		look() = with(look(), c, t);
		h.changed();
		send(look());
	};
	auto random = [&h, look, show, profile] {
		static std::mt19937 rng{ std::random_device{}() };
		looks::Look &l = look();
		const int f = fighter();
		// (Options: everything, the looks only, the moves only; in the Moves category the moves only, whatever the lock:
		// anything done there changes the moves, never the look (the owner, 19 Nov; VF2 Recomp's 0023))
		const int lock = cat == C_MOVES ? 2 : profile().random_lock;
		// (the moves first, as they choose the frame: the fighter's own a third of the time, else one, two or three
		// fighters drawn, none twice, each row from one of them)
		auto deal_moves = [&] { l.row = {}; if (rng() % 3) looks::random_mix(l, f, 1 + int(rng() % 3), uint32_t(rng())); };
		if (lock == 2) {   // (the moves only: another mix till the frame takes the torso worn)
			deal_moves();
			for (int tries = 0; looks::size_guard(l, f) && tries < 50; tries++) deal_moves();
			if (looks::size_guard(l, f)) l.row = {};
			h.changed();
			show();
			return;
		}
		if (lock == 0) deal_moves();
		// (each place: the fighter's own a third of the time, else any of the cast's, all equally likely; the arms one
		// place, the legs one)
		auto pick = [&] { return uint8_t(rng() % 3 == 0 ? 0 : 1 + rng() % looks::CAST); };
		const uint8_t torso_was = l.part[looks::P_TORSO];
		l.head = pick();
		for (const auto &tabs : PLACES)
			for (int k = 1; k < TABS; k++) {
				const uint8_t src = pick();
				for (int p : tabs[k]) l.part[size_t(p)] = src;
			}
		for (int tries = 0; looks::size_guard(l, f) && tries < 50; tries++) l.part[looks::P_TORSO] = pick();   // (a torso its frame takes)
		if (looks::size_guard(l, f)) l.part[looks::P_TORSO] = 0;
		// (none taken: everything changing, the stance the fighter's own too; the looks only, the moves (the stance)
		// never changed: the torso it wore, which its frame took)
		if (looks::size_guard(l, f)) {
			if (lock == 1) l.part[looks::P_TORSO] = torso_was;
			else l.row[looks::R_STANCE] = 0;
		}
		l.voice = uint8_t(rng() % 3 == 0 ? 0 : 1 + rng() % looks::FIGHTERS);
		for (uint8_t &c : l.colour) c = uint8_t(rng() % looks::VALUES);
		l.rgb = {};
		h.changed();
		show();
	};
	auto slot_name = [profile](int i) {
		const std::string &n = profile().slots[size_t(fighter())][size_t(i)].name;
		return n.empty() ? tr::fill(tr::CU_LOOK_N, { { "n", std::to_string(i + 1) } }) : n;
	};
	// the look options: renamed (typed), copied into the next empty look, cleared, its share code copied, one pasted
	auto rename_look = [&h, slot] {
		h.menu.push(online_menu::text_page(h.menu, tr::CU_NAME_LOOK, tr::CU_NAME_SUB, slot().name, looks::MAX_NAME,
		                                   [&h, slot](const std::string &t, std::string &) { slot().name = t; h.changed(); return true; }));
	};
	auto rename_profile = [&h, profile] {
		h.menu.push(online_menu::text_page(h.menu, tr::CU_NAME_PROFILE, tr::CU_NAME_SUB, profile().name, looks::MAX_NAME,
		                                   [&h, profile](const std::string &t, std::string &problem) {
			                                   if (t.empty()) { problem = tr::NAME_NEEDS; return false; }
			                                   profile().name = t;
			                                   h.changed();
			                                   return true;
		                                   }));
	};
	auto copy_next = [&h, profile, show] {
		looks::Profile &p = profile();
		auto &slots = p.slots[size_t(fighter())];
		const int from = p.active[size_t(fighter())];
		for (int k = 1; k < looks::SLOTS; k++) {
			const int to = (from + k) % looks::SLOTS;
			if (!(slots[size_t(to)] == looks::Slot{})) continue;
			slots[size_t(to)] = slots[size_t(from)];
			p.active[size_t(fighter())] = uint8_t(to);
			h.changed();
			show();
			h.menu.toast(tr::fill(tr::CU_COPIED_TO, { { "n", std::to_string(to + 1) } }), 2);
			return;
		}
		h.menu.toast(tr::CU_LOOKS_FULL, 2);
	};
	auto clear_look = [&h, slot, show] { slot() = looks::Slot{}; h.changed(); show(); };
	auto share = [&h, look] {
		const std::string code = looks::share_code(fighter(), look());
		clip_set(code);
		h.menu.toast(tr::fill(tr::CU_CODE_COPIED, { { "code", code } }), 4);
	};
	auto paste = [&h, profile, show] {
		int f = -1;
		looks::Look l;
		if (!looks::read_code(clip_get(), f, l)) { h.menu.toast(tr::CU_CODE_BAD, 3); return; }
		const int out = looks::fit(l, f);   // (what this build refuses: left out, and said)
		at = f;
		profile().worn(f) = l;
		h.changed();
		show();
		std::string said = tr::fill(tr::CU_CODE_PASTED, { { "fighter", NAMES[f] } });
		if (out) said += " · " + left_out(out);
		h.menu.toast(said, out ? 5 : 3);
	};
	// (online: one look a side, the profile's online fighter's; shown, stepped through those wearing one, Enter this one's)
	auto online = [&h, profile](int d) {
		looks::Profile &p = profile();
		if (d == 0) { if (!p.worn(fighter()).as_made()) { p.online = fighter(); h.changed(); } return; }
		int f = p.online_fighter();
		for (int k = 0; k < looks::FIGHTERS; k++) {
			f = wrap(f + d, looks::FIGHTERS);
			if (!p.worn(f).as_made()) { p.online = f; h.changed(); return; }
		}
	};
	auto options = [&h, rename_look, copy_next, clear_look, share, paste, online, profile] {
		menu_page o{ tr::CU_OPTIONS, "", {} };
		auto then = [&h](std::function<void()> f) { return [&h, f] { h.menu.pop(); f(); }; };
		const tr::text LOCK[3] = { tr::CU_LOCK_ALL, tr::CU_LOCK_LOOKS, tr::CU_LOCK_MOVES };
		o.items.push_back({ tr::CU_RENAME, tr::CU_RENAME_HELP, {}, {}, then(rename_look) });
		o.items.push_back({ tr::CU_COPY_NEXT, tr::CU_COPY_HELP, {}, {}, then(copy_next) });
		o.items.push_back({ tr::CU_SHARE, tr::CU_SHARE_HELP, {}, {}, then(share) });
		o.items.push_back({ tr::CU_PASTE, tr::CU_PASTE_HELP, {}, {}, then(paste) });
		o.items.push_back({ tr::CU_CLEAR, tr::CU_CLEAR_HELP, {}, {}, then(clear_look) });
		// (VF1's own, after VF4's five: what Random changes, the look that goes online)
		o.items.push_back({ tr::CU_RANDOM_LOCK, tr::CU_RANDOM_LOCK_HELP, [profile, LOCK] { return std::string(LOCK[std::min<int>(profile().random_lock, 2)]); },
		                    [&h, profile](int d) { profile().random_lock = uint8_t(wrap(profile().random_lock + d, 3)); h.changed(); },
		                    [&h, profile] { profile().random_lock = uint8_t(wrap(profile().random_lock + 1, 3)); h.changed(); } });
		o.items.push_back({ tr::CU_ONLINE, tr::CU_ONLINE_HELP,
		                    [profile] { const int f = profile().online_fighter(); return f < 0 ? std::string(tr::CU_ONLINE_NONE) : std::string(NAMES[f]); },
		                    [online](int d) { online(d); }, [online] { online(0); } });
		o.items.push_back({ tr::BACK, tr::BACK_HELP, {}, {}, [&h] { h.menu.pop(); } });
		h.menu.push(o);
	};
	// Custom on a colour's row: a colour of the player's own, typed as hex (begun from the one set, else empty)
	auto custom = [&h, look, send](int k) {
		std::string from;   // (none of the player's own yet: empty, to be typed, not the value worn's (VF4 Recomp's))
		if (look().rgb[size_t(k)]) from = hex6(looks::colour_of(look(), k));
		h.menu.push(online_menu::hex_page(h.menu, tr::CU_CUSTOM_TITLE, tr::CU_CUSTOM_SUB, from,
		                                  [&h, look, send, k](const std::string &t, std::string &problem) {
			                                  if (t.size() != 6) { problem = tr::CU_HEX_SIX; return false; }
			                                  look().rgb[size_t(k)] = 0x01000000u | uint32_t(strtoul(t.c_str(), nullptr, 16) & 0xFFFFFF);
			                                  if (!look().colour[size_t(k)]) look().colour[size_t(k)] = 1;   // (a share code's, another player's: its place's value)
			                                  h.changed();
			                                  send(look());
			                                  return true;
		                                  }));
	};
	auto step_stage = [&h](int d) {
		if (h.stages.empty()) return;
		const auto it = std::find(h.stages.begin(), h.stages.end(), h.stage);
		const int i = it == h.stages.end() ? 0 : int(it - h.stages.begin());
		h.stage = h.stages[size_t(wrap(i + d, int(h.stages.size())))];
		if (h.stage_changed) h.stage_changed(h.stage);
		h.menu.refresh();
	};
	auto step_fighter = [&h, show](int d) {
		at = wrap(at + d, looks::FIGHTERS);
		show();
		h.menu.refresh();
	};
	// X / Delete on a tile: its place back to the fighter's own (the tab's parts, the colour's row as made, the moves,
	// the voice)
	auto remove = [&h, put_on, look, show](int t) {
		if (cat == C_COLOURS) { look().rgb[size_t(t / ROW)] = 0; put_on(cat, t / ROW * ROW); }
		else if (cat == C_MOVES) {   // (the preset: every row the fighter's own; a row: that one)
			looks::Look &l = look();
			if (t == 0) l.row = {};
			else if (t <= looks::MOVE_ROWS) {
				looks::Look x = l;
				x.row[size_t(t - 1)] = 0;
				if (t - 1 != looks::R_STANCE || !looks::size_guard(x, fighter())) l = x;
			}
			h.changed();
			show();
		}
		else put_on(cat, 0);
	};
	// The moves turned (Left / Right; A: a step on, or another random mix): the preset (the fighter's own, another's
	// whole moveset, a random mix: every row so; one whose stance's frame can't take the torso worn passed by), a row
	// (its fighter, any of the eight; the stance's, one whose frame takes the torso)
	auto moves_turn = [&h, look, show](int t, int d) {
		static std::mt19937 rng{ std::random_device{}() };
		looks::Look &l = look();
		const int f = fighter();
		if (t == 0) {
			int p = preset_of(l, f);
			if (d == 0 && p == PRESETS - 1) d = 0;   // (A on a mix: another)
			else p = wrap(p + (d ? d : 1), PRESETS);
			for (int n = 0; n < PRESETS; n++, p = wrap(p + (d < 0 ? -1 : 1), PRESETS)) {
				looks::Look x = l;
				if (p == PRESETS - 1) {
					for (int tries = 0; tries < 50; tries++) {
						looks::random_mix(x, f, 1 + int(rng() % 3), uint32_t(rng()));
						if (!looks::size_guard(x, f)) break;
					}
					if (looks::size_guard(x, f)) continue;
					random_mix_dealt = x;
				} else {
					x.row.fill(uint8_t(preset_fighter(p, f) + 1));
					looks::moves_tidy(x, f);
					if (looks::size_guard(x, f)) continue;
				}
				l = x;
				break;
			}
		} else if (t >= 1 && t <= looks::MOVE_ROWS) {
			const int r = t - 1;
			int c = looks::row_fighter(l, f, r);
			for (int n = 0; n < looks::FIGHTERS; n++) {
				c = wrap(c + (d ? d : 1), looks::FIGHTERS);
				looks::Look x = l;
				x.row[size_t(r)] = uint8_t(c + 1);
				looks::moves_tidy(x, f);
				if (r == looks::R_STANCE && looks::size_guard(x, f)) continue;
				l = x;
				break;
			}
		} else return;
		h.changed();
		show();
	};

	// (the Moves slots: a change saved and shown; Random in Moves deals the slots only, never the look: each slot the
	// fighter's own a third of the time, else from one of one to three fighters drawn who have it)
	slots_book = &h.book;
	sl_line = sl_top = 0, picking = -1;   // (the screen opened: the slots from the top)
	auto slots_changed = [&h, look, send] {
		looks::moves_tidy(look(), fighter());
		h.changed();
		send(look());
	};
	auto slots_random = [slots_changed, look] {
		static std::mt19937 rng{ std::random_device{}() };
		const int f = fighter();
		looks::Look &l = look();
		l.row = {};
		l.slot = {};
		std::vector<int> p{ 0, 1, 2, 3, 4, 5, 6, 7 };
		std::shuffle(p.begin(), p.end(), rng);
		p.resize(size_t(1 + rng() % 3));
		for (int s = 0; s < slot_count(); s++) {
			if (rng() % 3 == 0) continue;
			const int w = p[rng() % p.size()];
			if (w != f && !unit_of(w, s).empty()) give(l, f, s, w);
		}
		for (int tries = 0; looks::size_guard(l, f) && tries < 1; tries++) l.row = {};
		slots_changed();
	};

	// (a key pressed as by the keyboard: a click on a key's hint, an arrow, a slot or a move does what that key does there)
	auto press = [&h](SDL_Keycode k) {
		SDL_Event e{};
		e.type = SDL_EVENT_KEY_DOWN;
		e.key.key = k;
		e.key.scancode = SDL_GetScancodeFromKey(k, nullptr);
		e.key.down = true;
		h.menu.handle_event(e);
	};
	menu_page p{ tr::G_CUSTOMISE, "", {} };
	p.items.resize(COUNT);
	p.items[TYPE_A].activate = [&h, show] { costume = 0; show(); h.menu.refresh(); };
	p.items[TYPE_B].activate = [&h, show] { costume = 1; show(); h.menu.refresh(); };
	for (int c = 0; c < CATS; c++) p.items[CAT + c].activate = [&h, c] { cat = c; h.menu.refresh(); };
	for (int k = 0; k < TABS; k++)
		p.items[TAB + k].activate = [&h, k] {
			if (is_body(cat)) tab[cat == C_LOWER] = k;
			h.menu.refresh();
		};
	p.items[PREV].activate = [step_fighter] { step_fighter(-1); };
	p.items[NEXT].activate = [step_fighter] { step_fighter(+1); };
	p.items[PROFILE].change = [&h, show](int d) { prof = wrap(prof + d, looks::PROFILES); show(); h.menu.refresh(); };
	p.items[PROFILE].activate = rename_profile;
	for (int k = 0; k < looks::SLOTS; k++)
		p.items[SLOT + k].activate = [&h, profile, show, k] {
			profile().active[size_t(fighter())] = uint8_t(k);
			h.changed();
			show();
			h.menu.refresh();
		};
	p.items[OPTIONS].activate = options;
	p.items[STAGE].change = [step_stage](int d) { step_stage(d); };
	p.items[STAGE].activate = [step_stage] { step_stage(+1); };
	for (int t = 0; t < TILES; t++) {
		p.items[TILE + t].activate = [&h, put_on, custom, guard, guard_why, press, t] {
			// (Moves as slots: a click on the Fill chip turns it on, on a slot opens its moves, on a move puts it in: as the
			// keys do (on_event's), the row clicked selected first)
			if (cat == C_MOVES) { press(t == 0 && picking < 0 ? SDLK_RIGHT : SDLK_RETURN); return; }
			if (cat == C_COLOURS && t % ROW == looks::VALUES) { custom(t / ROW); return; }
			if (const int g = guard(cat, t)) { h.menu.toast(guard_why(cat, t, g), 2); return; }
			put_on(cat, t);
			h.menu.refresh();
		};
		p.items[TILE + t].clear = [&h, remove, t] { remove(cat == C_MOVES && list_row >= 0 ? 1 + list_row : t); h.menu.refresh(); };
	}
	p.start = CAT + cat;
	// the panel follows the category selected; from the list, Left comes back to the category shown (not the nearest)
	p.on_select = [&h](int i) {
		static int last = -1;
		const int was = last;
		last = i;
		hover = i >= TILE && i < TILE + TILES ? i - TILE : -1;
		hover_since = SDL_GetTicksNS();
		// (Moves as slots: a slot or a move selected another way than the keys' (the pointer over it) is the one the keys
		// go on from, and the one a click opens or puts in)
		if (cat == C_MOVES && i > TILE && i < TILE + TILES) {
			if (picking < 0 && i - TILE - 1 < slot_count()) sl_line = i - TILE - 1;
			else if (picking >= 0 && i - TILE - 1 < int(customise_moves::MOVES[pk_who].size())) pk_line = i - TILE - 1;
		}
		if (i >= CAT && i < CAT + CATS && i - CAT != cat) {
			if (was >= TAB && was < TILE + TILES) { h.menu.select_row(CAT + cat); return; }
			cat = i - CAT;
		}
		if (list_row >= 0 && !(i >= TILE && i < TILE + TILES)) list_row = -1;   // (out of the list: the rows again)
		h.menu.refresh();
	};
	// (a click on what isn't a row: a key's hint, a chip's arrow ("key:NAME", that key pressed); a pill (its group's first
	// slot or move); the Fill chip's arrows; the list's "…" (the next lines))
	p.on_act = [&h, press](const std::string &act) {
		if (act.rfind("key:", 0) == 0) {
			if (const SDL_Keycode k = SDL_GetKeyFromName(act.c_str() + 4); k != SDLK_UNKNOWN) press(k);
			return;
		}
		if (act.rfind("fill:", 0) == 0 && cat == C_MOVES && picking < 0) {
			h.menu.select_row(TILE);
			press(atoi(act.c_str() + 5) < 0 ? SDLK_LEFT : SDLK_RIGHT);
			return;
		}
		if (act.rfind("group:", 0) == 0 && cat == C_MOVES) {
			const int row = atoi(act.c_str() + 6);
			if (picking < 0) {
				for (int i = 0; i < slot_count(); i++)
					if (UI_SLOT[i].row == row) { sl_line = sl_top = i; h.menu.refresh(); h.menu.select_row(TILE + 1 + i); return; }
			} else {
				const auto &list = customise_moves::MOVES[pk_who];
				for (int i = 0; i < int(list.size()); i++)
					if (int(list[size_t(i)].move.row) == row) {
						pk_line = pk_top = i;
						h.menu.refresh();
						h.menu.select_row(TILE + 1 + i);
						return;
					}
			}
			return;
		}
		if (act == "more" && cat == C_MOVES) {   // (a page further down: as many Downs as lines shown)
			const int sel = h.menu.selected();
			if (sel < TILE + 1 || sel >= TILE + TILES) h.menu.select_row(TILE + 1 + (picking >= 0 ? pk_line : sl_line));
			for (int i = 0, n = picking >= 0 ? PICK_LINES : SLOT_LINES; i < n; i++) press(SDLK_DOWN);
		}
	};
	auto look_now = look;
	p.on_event = [&h, random, step_fighter, step_stage, remove, exists, share, paste, profile, moves_turn, look_now, slots_changed, slots_random](const SDL_Event &e) {
		auto in_box = [&h](float x, float y) {
			SDL_Window *w = h.menu.window();
			int ww = 0, wh = 0, pw = 0, ph = 0;
			if (!w || !SDL_GetWindowSize(w, &ww, &wh) || !SDL_GetWindowSizeInPixels(w, &pw, &ph) || ww <= 0) return false;
			const float sx = x * pw / ww, sy = y * ph / wh;
			return sx >= cam_box.x && sx < cam_box.x + cam_box.w && sy >= cam_box.y && sy < cam_box.y + cam_box.h;
		};
		{
			const int sel = h.menu.selected();
			const bool on_cat = sel >= CAT && sel < CAT + CATS;
			int across = 0;
			if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_LEFT || e.key.key == SDLK_RIGHT)) across = e.key.key == SDLK_LEFT ? -1 : 1;
			if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT || e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
				across = e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? -1 : 1;
			// (Moves as slots with the mouse: a right click in a slot's picker goes back to the slots wherever the pointer is
			// (over a row that isn't a move it left Customize); the wheel over the panel goes up and down its list, as the
			// keys (the menu's own wheel went past the rows shown))
			if (cat == C_MOVES && picking >= 0 && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT) {
				const int s = picking;
				picking = -1;
				sl_line = std::clamp(s, 0, slot_count() - 1);
				h.menu.refresh();
				h.menu.select_row(TILE + 1 + sl_line);
				return true;
			}
			if (cat == C_MOVES && e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y != 0 && !in_box(e.wheel.mouse_x, e.wheel.mouse_y)) {
				if (sel < TILE || sel >= TILE + TILES) h.menu.select_row(TILE + 1 + (picking >= 0 ? pk_line : sl_line));
				SDL_Event k{};
				k.type = SDL_EVENT_KEY_DOWN;
				k.key.key = e.wheel.y > 0 ? SDLK_UP : SDLK_DOWN;
				k.key.scancode = e.wheel.y > 0 ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN;
				k.key.down = true;
				h.menu.handle_event(k);
				return true;
			}
			// (Moves as slots, docs/MOVES-UI-PROPOSAL.md: the slots, the Fill chip, a slot's picker; VF2 Recomp's controls)
			if (cat == C_MOVES && (on_cat || (sel >= TILE && sel < TILE + TILES))) {
				auto key = [&e](SDL_Keycode k) { return e.type == SDL_EVENT_KEY_DOWN && e.key.key == k && !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)); };
				auto btn = [&e](int b) { return e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == b; };
				const int along = key(SDLK_UP) || btn(SDL_GAMEPAD_BUTTON_DPAD_UP) ? -1 : key(SDLK_DOWN) || btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN) ? 1 : 0;
				const bool enter = key(SDLK_RETURN) || key(SDLK_KP_ENTER) || btn(SDL_GAMEPAD_BUTTON_SOUTH);
				const bool back = key(SDLK_ESCAPE) || key(SDLK_BACKSPACE) || btn(SDL_GAMEPAD_BUTTON_EAST) || (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT);
				const bool del = key(SDLK_DELETE) || btn(SDL_GAMEPAD_BUTTON_WEST);
				const bool rnd = (key(SDLK_R) && !e.key.repeat) || btn(SDL_GAMEPAD_BUTTON_NORTH);
				int group = key(SDLK_Z) ? -1 : key(SDLK_C) ? 1 : 0;
				if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
					static bool pulled[2];
					const int k = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
					if (e.gaxis.value > 16000 && !pulled[k]) group = k ? 1 : -1;
					pulled[k] = e.gaxis.value > 8000;
				}
				const int f = fighter(), n = slot_count();
				if (getenv("VF_SLOTS_LOG") && e.type == SDL_EVENT_KEY_DOWN) fprintf(stderr, "slots: key %d sel %d (tile %d) on_cat %d picking %d line %d across %d along %d\n", int(e.key.key), sel, TILE, on_cat, picking, sl_line, across, along);   // TESTONLY
				auto go_slot = [&h, n](int i) {
					sl_line = std::clamp(i, 0, n - 1);
					if (sl_line < sl_top) sl_top = sl_line;
					if (sl_line >= sl_top + SLOT_LINES) sl_top = sl_line - SLOT_LINES + 1;
					h.menu.refresh();
					h.menu.select_row(TILE + 1 + sl_line);
				};
				auto go_pick = [&h](int i) {
					const int m = int(customise_moves::MOVES[pk_who].size());
					pk_line = std::clamp(i, 0, std::max(m - 1, 0));
					if (pk_line < pk_top) pk_top = pk_line;
					if (pk_line >= pk_top + PICK_LINES) pk_top = pk_line - PICK_LINES + 1;
					h.menu.refresh();
					h.menu.select_row(TILE + 1 + pk_line);
				};
				auto first_fit = [](int who) {
					for (size_t i = 0; i < ENTRY_SLOT[who].size(); i++) if (ENTRY_SLOT[who][i] == picking) return int(i);
					return 0;
				};
				auto slot_group = [&](int dir) {   // (Z / C: the slots' group before or after the one at the slot)
					const int g = UI_SLOT[sl_line].row;
					int i = sl_line;
					if (dir > 0) { while (i < n - 1 && UI_SLOT[i].row == g) i++; }
					else {
						while (i > 0 && UI_SLOT[i - 1].row == g) i--;
						if (i > 0) { i--; const int g2 = UI_SLOT[i].row; while (i > 0 && UI_SLOT[i - 1].row == g2) i--; }
					}
					sl_top = i;
					go_slot(i);
				};
				if (on_cat) {
					if (across > 0) { picking = -1; go_slot(sl_line); return true; }
					if (group) { picking = -1; slot_group(group); return true; }   // (the groups from the category too)
					if (rnd) { slots_random(); h.menu.refresh(); return true; }
				}
				else if (picking < 0 && sel == TILE) {   // (the Fill chip: Left / Right a fighter's whole moveset)
					if (across) {
						looks::Look &lw = look_now();
						// (a mix: on from the fighter's own; a fighter whose frame (stance) can't take the torso worn passed by)
						const int at = filled_from(lw, f);
						int next = at < 0 ? f : at;
						for (int k = 0; k < looks::FIGHTERS; k++) {
							next = (next + across + looks::FIGHTERS) % looks::FIGHTERS;
							looks::Look x = lw;
							fill_from(x, f, next);
							if (!looks::size_guard(x, f)) break;
						}
						fill_from(lw, f, next);
						slots_changed();
						h.menu.refresh();
						return true;
					}
					if (along > 0) { go_slot(sl_line); return true; }
					if (group) { slot_group(group); return true; }
					if (along < 0 || back) { h.menu.select_row(CAT + cat); return true; }
					if (rnd) { slots_random(); h.menu.refresh(); return true; }
					if (del) { fill_from(look_now(), f, f); slots_changed(); h.menu.refresh(); return true; }
					if (enter) return true;
				}
				else if (picking < 0) {
					if (along < 0 && sl_line == 0) { h.menu.refresh(); h.menu.select_row(TILE); return true; }
					if (along) { go_slot(sl_line + along); return true; }
					if (group) { slot_group(group); return true; }
					if (across < 0 || back) { h.menu.select_row(CAT + cat); return true; }
					if (across > 0) return true;
					if (enter) {
						picking = sl_line;
						pk_who = slot_owner(look_now(), f, picking);
						if (unit_of(pk_who, picking).empty())
							for (int w = 0; w < looks::FIGHTERS; w++) if (!unit_of(w, picking).empty()) { pk_who = w; break; }
						pk_top = 0;
						go_pick(first_fit(pk_who));
						return true;
					}
					if (del) { give(look_now(), f, sl_line, looks::row_fighter(look_now(), f, UI_SLOT[sl_line].row)); slots_changed(); h.menu.refresh(); return true; }
					if (rnd) { slots_random(); h.menu.refresh(); return true; }
				}
				else {
					const int m = int(customise_moves::MOVES[pk_who].size());
					if (along) { go_pick(pk_line + along); return true; }
					if (across) {
						pk_who = (pk_who + across + looks::FIGHTERS) % looks::FIGHTERS;
						pk_top = 0;
						go_pick(first_fit(pk_who));
						return true;
					}
					if (group && m) {
						int i = pk_line;
						const int g = customise_moves::MOVES[pk_who][size_t(i)].move.row;
						auto row_at = [](int k) { return int(customise_moves::MOVES[pk_who][size_t(k)].move.row); };
						if (group > 0) { while (i < m - 1 && row_at(i) == g) i++; }
						else {
							while (i > 0 && row_at(i - 1) == g) i--;
							if (i > 0) { i--; const int g2 = row_at(i); while (i > 0 && row_at(i - 1) == g2) i--; }
						}
						pk_top = i;
						go_pick(i);
						return true;
					}
					if (back) { const int s = picking; picking = -1; go_slot(s); return true; }
					if (enter && pk_line < m) {
						if (ENTRY_SLOT[pk_who][size_t(pk_line)] == picking) {
							give(look_now(), f, picking, pk_who);
							slots_changed();
							const int s = picking;
							picking = -1;
							go_slot(s);
						}
						return true;
					}
					if (del) return true;
					if (rnd) { slots_random(); h.menu.refresh(); return true; }
				}
			}
			// (a row's list, as VF2 Recomp's: B / Esc / a right click back to the row; Left / Right turn the row (its list
			// then the new fighter's, the place kept as far as it goes); Up / Down its moves; Z / C, LT / RT the groups (the
			// pills: the next row with moves); LB / RB (Q / E) stay the fighter's, Delete / X the row's own again)
			if (cat == C_MOVES && list_row >= 0) {
				const bool back = (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_BACKSPACE)) ||
				                  (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) ||
				                  (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT);
				if (back) {
					const int row = list_row;
					list_row = -1;
					h.menu.refresh();
					h.menu.select_row(TILE + 1 + row);
					return true;
				}
				if (across && sel >= TILE && sel < TILE + TILES) {
					moves_turn(1 + list_row, across);
					h.menu.refresh();
					int last = 0;
					while (exists(cat, last + 1)) last++;
					if (sel - TILE > last || sel == TILE) h.menu.select_row(TILE + std::max(last, 1));
					return true;
				}
				int group = 0;
				if (e.type == SDL_EVENT_KEY_DOWN && !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && (e.key.key == SDLK_Z || e.key.key == SDLK_C))
					group = e.key.key == SDLK_Z ? -1 : 1;
				if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
					static bool pulled[2];
					const int k = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
					if (e.gaxis.value > 16000 && !pulled[k]) group = k ? 1 : -1;
					pulled[k] = e.gaxis.value > 8000;
					if (!group) return true;
				}
				if (group) {
					for (int r = list_row, k = 0; k < looks::MOVE_ROWS; k++) {
						r = (r + group + looks::MOVE_ROWS) % looks::MOVE_ROWS;
						if (!list_moves(looks::row_fighter(look_now(), fighter(), r), r).empty()) { list_row = r; break; }
					}
					h.menu.refresh();
					h.menu.select_row(TILE + 1);
					return true;
				}
				int along_l = 0;
				if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_UP || e.key.key == SDLK_DOWN)) along_l = e.key.key == SDLK_UP ? -1 : 1;
				if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP || e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN))
					along_l = e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP ? -1 : 1;
				if (along_l && sel >= TILE && sel < TILE + TILES) {
					const int t = sel - TILE + along_l;
					if (t >= 1 && exists(cat, t)) h.menu.select_row(TILE + t);
					return true;
				}
			}
			// (the moves' rows: Left / Right turn them)
			if (cat == C_MOVES && across && sel >= TILE && sel < TILE + TILES && exists(cat, sel - TILE)) {
				moves_turn(sel - TILE, across);
				h.menu.refresh();
				return true;
			}
			// from a category, Right goes into its panel and Left stays
			if (on_cat && across) {
				if (across > 0 && exists(cat, 0)) h.menu.select_row(TILE);
				return true;
			}
			int along = 0;
			if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_UP || e.key.key == SDLK_DOWN)) along = e.key.key == SDLK_UP ? -1 : 1;
			if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP || e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN))
				along = e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP ? -1 : 1;
			// (Left from the panel's first column: back to the category shown, not the nearest thing that way)
			if (across < 0 && sel >= TILE && sel < TILE + TILES) {
				const int t = sel - TILE;
				const int n = list_size(cat), rows = (n + list_cols(n) - 1) / list_cols(n);
				const bool first = is_list(cat) ? t < rows : t % ROW == 0;
				if (first) { h.menu.select_row(CAT + cat); return true; }
			}
			if (across < 0 && sel == TAB) { h.menu.select_row(CAT + cat); return true; }
			// (the tabs: Down into the list; the list's top row: Up to the tabs)
			if (along > 0 && sel >= TAB && sel < TAB + TABS) { h.menu.select_row(TILE); return true; }
			if (along < 0 && is_body(cat) && sel >= TILE && sel < TILE + TILES) {
				const int t = sel - TILE, rows = (LIST + 1) / 2;
				if (t % rows == 0) { h.menu.select_row(TAB + tab[cat == C_LOWER]); return true; }
			}
			// (the moves: the preset in the panel's head, the rows under it, Up and Down between them)
			if (cat == C_MOVES && along < 0 && sel == TILE + 1) { h.menu.select_row(TILE); return true; }
			// (and Up from the preset back to the category shown: Left and Right turn the rows, so Left can't)
			if (cat == C_MOVES && along < 0 && sel == TILE) { h.menu.select_row(CAT + cat); return true; }
			if (cat == C_MOVES && along > 0 && sel == TILE) { h.menu.select_row(TILE + 1); return true; }
			if (cat == C_MOVES && along > 0 && sel == TILE + looks::MOVE_ROWS) return true;
			// (the looks' row: Up to the profile above it, and Down from the profile or costume back to the look worn)
			if (along < 0 && sel >= SLOT && sel <= OPTIONS) { h.menu.select_row(PROFILE); return true; }
			if (along > 0 && (sel == PROFILE || sel == TYPE_A || sel == TYPE_B)) { h.menu.select_row(SLOT + profile().active[size_t(fighter())]); return true; }
			if (on_cat && along) {
				const int next = sel - CAT + along;
				if (next >= 0 && next < CATS) h.menu.select_row(CAT + next);
				else if (next < 0) h.menu.select_row(SLOT + profile().active[size_t(fighter())]);
				return true;
			}
		}
		switch (e.type) {
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			// (not on a row over the picture, the stage's: a click there is the row's)
			if (e.button.button == SDL_BUTTON_LEFT && in_box(e.button.x, e.button.y) && !h.menu.over_row()) { dragging = true; return true; }
			break;
		case SDL_EVENT_MOUSE_BUTTON_UP:
			if (dragging) { dragging = false; return true; }
			break;
		case SDL_EVENT_MOUSE_MOTION:
			if (dragging) {
				steered();
				cam.yaw -= e.motion.xrel * 0.4f;
				cam.height -= e.motion.yrel * 0.003f;   // (dragged up: the picture goes up with the hand)
				cam.clamp();
				return true;
			}
			break;
		case SDL_EVENT_MOUSE_WHEEL:
			if (in_box(e.wheel.mouse_x, e.wheel.mouse_y)) { steered(); cam.dist -= e.wheel.y * 0.25f; cam.clamp(); return true; }
			break;
		case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
			// (W/A/S/D as VF4's: A and D turn as J and L, W and S zoom as I and K; each its own flag, so letting go of
			// one of a pair still held by the other key keeps the camera moving)
			const SDL_Scancode sc = e.key.scancode;
			bool *k = sc == SDL_SCANCODE_J ? &held_j : sc == SDL_SCANCODE_L ? &held_l
			        : sc == SDL_SCANCODE_I ? &held_i : sc == SDL_SCANCODE_K ? &held_k
			        : sc == SDL_SCANCODE_U ? &held_u : sc == SDL_SCANCODE_M ? &held_m
			        : sc == SDL_SCANCODE_A ? &held_a : sc == SDL_SCANCODE_D ? &held_d
			        : sc == SDL_SCANCODE_W ? &held_w : sc == SDL_SCANCODE_S ? &held_s : nullptr;
			if (k) { *k = e.type == SDL_EVENT_KEY_DOWN; return true; }
			break;
		}
		case SDL_EVENT_WINDOW_FOCUS_LOST:   // (a key let go in another window never comes here: none held now)
			held_j = held_l = held_i = held_k = held_u = held_m = held_a = held_d = held_w = held_s = false;
			dragging = false;
			return false;
		default: break;
		}
		if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
			switch (e.gbutton.button) {
			case SDL_GAMEPAD_BUTTON_RIGHT_STICK: ease_to(framing(cat, fighter()), true); return true;
			case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: step_fighter(-1); return true;
			case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: step_fighter(+1); return true;
			case SDL_GAMEPAD_BUTTON_BACK: step_stage(+1); return true;
			case SDL_GAMEPAD_BUTTON_NORTH: random(); h.menu.refresh(); return true;
			case SDL_GAMEPAD_BUTTON_WEST:
				if (const int sel = h.menu.selected(); sel >= TILE && sel < TILE + TILES) { remove(sel - TILE); h.menu.refresh(); }
				return true;
			default: return false;
			}
		}
		if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
			switch (e.key.key) {
			case SDLK_Q: case SDLK_PAGEUP: step_fighter(-1); return true;
			case SDLK_E: case SDLK_PAGEDOWN: step_fighter(+1); return true;
			case SDLK_R: random(); h.menu.refresh(); return true;
			case SDLK_C: if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) { share(); return true; } return false;
			case SDLK_V: if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) { paste(); h.menu.refresh(); return true; } return false;
			case SDLK_DELETE:
				if (const int sel = h.menu.selected(); sel >= TILE && sel < TILE + TILES) { remove(cat == C_MOVES && list_row >= 0 ? 1 + list_row : sel - TILE); h.menu.refresh(); return true; }
				return false;
			case SDLK_HOME: ease_to(framing(cat, fighter()), true); return true;
			case SDLK_TAB: step_stage(e.key.mod & SDL_KMOD_SHIFT ? -1 : +1); return true;
			default: return false;
			}
		}
		return false;
	};
	p.picture = [&h, look, with, send, exists, guard](SDL_Renderer *r, const SDL_FRect &box) {
		const uint64_t now = SDL_GetTicksNS();
		// what's tried on, once the cursor has rested (else the kept look, after the same rest); never a guarded one
		if (now - hover_since >= SETTLE_NS && cat == C_MOVES) {
			// (Moves as slots: a slot rested on shows its move as worn; a move of the picker tried on by its own slot, the
			// move demonstrated alone, the other set up as it needs)
			looks::Look l = look();
			int who = -1, idx = -1;
			if (picking >= 0 && hover >= 1) {
				who = pk_who, idx = pk_line;
				if (idx < int(customise_moves::MOVES[who].size()) && ENTRY_SLOT[who][size_t(idx)] >= 0) give(l, fighter(), ENTRY_SLOT[who][size_t(idx)], who);
			}
			else if (picking < 0 && hover >= 1) {
				const std::vector<int> u = unit_of(slot_owner(l, fighter(), sl_line), sl_line);
				if (!u.empty()) who = slot_owner(l, fighter(), sl_line), idx = u[0];
			}
			looks::moves_tidy(l, fighter());
			send(l);
			const int key = who < 0 ? -1 : who * 1000 + idx;
			if (key != demo_idx && h.demo) {
				bool opponent = false;
				int prelude = 0;
				uint8_t other = 0;
				if (who >= 0 && idx >= 0 && idx < int(customise_moves::MOVES[who].size()) && h.demo_move) {
					const customise_moves::Entry &e = customise_moves::MOVES[who][size_t(idx)];
					const Steps steps = move_steps(e, who, opponent, prelude, other);
					h.demo_move(steps, opponent, prelude, customise_demo::SAFE[opponent ? int(looks::R_THROWS) : e.move.row], other, steps.empty() ? 0u : e.number);
				}
				else h.demo({}, false, 0, nullptr);
				demo_idx = key, demo_row = -1, demo_who = -1;
			}
		}
		else if (now - hover_since >= SETTLE_NS) {
			send(hover >= 0 && exists(cat, hover) && !guard(cat, hover) ? with(look(), cat, hover) : look());
			// (the moves: the row rested on shown by the fighter, over and over; in a row's list, the move rested on, alone,
			// the other set up as it needs; the list's fighter rested on: the row's)
			const bool in_list = cat == C_MOVES && list_row >= 0;
			const int row = in_list ? list_row : cat == C_MOVES && hover >= 1 && hover <= looks::MOVE_ROWS ? hover - 1 : -1;
			const int who = row >= 0 ? looks::row_fighter(look(), fighter(), row) : -1;
			const int idx = in_list && hover >= 1 ? hover - 1 : -1;
			if ((row != demo_row || who != demo_who || idx != demo_idx) && h.demo) {
				bool opponent = false;
				int prelude = 0;
				const auto ms = idx >= 0 ? list_moves(who, row) : std::vector<const customise_moves::Entry *>{};
				if (idx >= 0 && idx < int(ms.size()) && h.demo_move) {
					uint8_t other = 0;
					const Steps steps = move_steps(*ms[size_t(idx)], who, opponent, prelude, other);
					h.demo_move(steps, opponent, prelude, customise_demo::SAFE[opponent ? int(looks::R_THROWS) : row], other, steps.empty() ? 0u : ms[size_t(idx)]->number);
				} else {
					const Steps steps = row >= 0 ? row_demo(h, row, who, opponent, prelude) : Steps{};
					h.demo(steps, opponent, prelude, row >= 0 ? customise_demo::SAFE[row] : nullptr);
				}
				demo_row = row, demo_who = who, demo_idx = idx;
			}
			static int status_was = -1;   // (a move checked unseen: the list said shown or not once it's known)
			if (h.demo_status) {
				const int st = h.demo_status();
				if (st != status_was) {
					status_was = st;
					if (st == 3 && in_list && idx >= 0) {
						const auto ms = list_moves(who, row);
						if (idx < int(ms.size())) no_demo.insert(no_demo_key(fighter(), who, ms[size_t(idx)]->number));
					}
					if (in_list) h.menu.refresh();
				}
			}
		}
		const float dt = cam_last && now > cam_last ? std::min(0.1f, float(now - cam_last) / 1e9f) : 0;
		if (h.shown) shown = h.shown();
		if (h.middle) middle = h.middle();
		// (a new category or fighter: its view; the box's measures changed while at a view (or on the way): worked out again)
		if (cat != cam_cat || fighter() != cam_fighter ||
		    ((std::fabs(shown - cam_shown) > 0.005f || std::fabs(middle - cam_middle) > 0.005f) && (easing || !(cam != cam_goal)))) {
			cam_cat = cat, cam_fighter = fighter(), cam_shown = shown, cam_middle = middle;
			ease_to(framing(cat, cam_fighter));
		}
		if (dt > 0) steer(dt);
		if (easing && dt > 0) {   // (most of the way in 0.25 s: 1 - e^-12t; the yaw the short way round)
			const float k = 1 - std::exp(-12 * dt);
			const float turn = std::fmod(std::fmod(cam_goal.yaw - cam.yaw, 360.0f) + 540.0f, 360.0f) - 180;
			cam.yaw += turn * k;
			cam.dist += (cam_goal.dist - cam.dist) * k;
			cam.height += (cam_goal.height - cam.height) * k;
			if (std::fabs(turn) < 0.2f && std::fabs(cam_goal.dist - cam.dist) < 0.002f && std::fabs(cam_goal.height - cam.height) < 0.002f)
				cam = cam_goal, easing = easing_reset = false;
			cam.clamp();
		}
		cam_last = now;
		cam_box = box;
		if (cam != cam_sent && h.camera) { h.camera(cam.yaw, cam.dist, cam.height); cam_sent = cam; }
		if (h.picture) h.picture(r, box);
	};

	p.timed_note = true;   // (its toasts for their 2-5 s, as VF4's, not up till the menu closes)
	p.screen = [&h, look, exists, is_on, profile, slot_name, guard, guard_why](int sel, bool pad) {
		const int f = fighter();
		std::string r = "<div class=\"cu\">";
		const int pic = h.status ? h.status() : 3;
		r += "<div class=\"cu-pic\" id=\"picture\">";
		if (pic == 0 || pic == 3) r += "<div class=\"cu-wait\">" + E(pic == 3 ? std::string(tr::CU_NO_PREVIEW) : std::string(tr::CU_GETTING_READY)) + "</div>";
		r += "</div>";
		// (the panel's dark over the picture's left: drawn by the host with the picture, main.cpp's cu.picture)
		if (!h.stages.empty()) {
			const auto it = std::find(h.stages.begin(), h.stages.end(), h.stage);
			r += "<div class=\"cu-stage\"><div class=\"key\">" + std::string(pad ? "View" : "Tab") + "</div><div class=\"cu-label\">" + E(tr::CU_STAGE) + "</div>";
			r += "<div " + menu_row(STAGE, sel, "cu-tab stage") + "><span class=\"tri back\"></span>" + E(h.stage_name ? h.stage_name(it == h.stages.end() ? -1 : h.stage) : std::string(tr::CU_STAGE)) + "<span class=\"tri\"></span></div></div>";
		}
		r += "<div class=\"cu-shade\"></div><div class=\"cu-shade low\"></div>";
		r += "<div class=\"cu-camhints\">" + (pad ? hint("RS", tr::HINT_ROTATE) + hint("LT/RT", tr::HINT_ZOOM) + hint("R3", tr::HINT_RESET, "home")
		                                       : hint("A/D", tr::HINT_ROTATE) + hint("W/S", tr::HINT_ZOOM) + hint("U/M", tr::HINT_PAN) + hint("Home", tr::HINT_RESET, "home")) + "</div>";
		r += "<div class=\"cu-title\">" + E(tr::G_CUSTOMISE) + "</div>";
		// the fighter: LB, an arrow, the name, an arrow, RB
		r += "<div class=\"cu-fighter\">";
		r += "<div class=\"key\">" + std::string(pad ? "LB" : "Q") + "</div>";
		r += "<div " + menu_row(PREV, sel, "cu-arrow back") + "></div>";
		r += "<div class=\"cu-name\">" + E(NAMES[f]) + "</div>";
		r += "<div " + menu_row(NEXT, sel, "cu-arrow") + "></div>";
		r += "<div class=\"key\">" + std::string(pad ? "RB" : "E") + "</div>";
		r += "</div>";
		r += "<div class=\"cu-prof\"><div class=\"cu-label\">" + E(tr::CU_PROFILE) + "</div>";
		r += "<div " + menu_row(PROFILE, sel, "cu-tab prof") + "><span class=\"tri back\"></span>" + E(profile().name) + "<span class=\"tri\"></span></div></div>";
		r += "<div class=\"cu-slots\"><div class=\"cu-label\">" + E(tr::CU_LOOK) + "</div>";
		const int act = profile().active[size_t(f)];
		for (int k = 0; k < looks::SLOTS; k++) {
			const bool used = !(profile().slots[size_t(f)][size_t(k)] == looks::Slot{});
			r += "<div " + menu_row(SLOT + k, sel, "cu-slot" + std::string(k == act ? " on" : "") + (used ? " used" : "")) + ">" + std::to_string(k + 1) + "</div>";
		}
		r += "<div " + menu_row(OPTIONS, sel, "cu-tab opts") + ">" + E(tr::CU_OPTIONS) + "</div>";
		r += "<div class=\"cu-slotname\">" + E(slot_name(act)) + "</div></div>";
		r += "<div class=\"cu-costume\"><div class=\"cu-label\">" + E(tr::CU_COSTUME) + "</div>";
		r += "<div " + menu_row(TYPE_A, sel, "cu-tab" + std::string(costume == 0 ? " on" : "")) + ">" + E(tr::CU_TYPE_A) + "</div>";
		r += "<div " + menu_row(TYPE_B, sel, "cu-tab" + std::string(costume == 1 ? " on" : "")) + ">" + E(tr::CU_TYPE_B) + "</div>";
		r += "</div>";
		// the categories, each with how many it has
		if (!(cat == C_MOVES && picking >= 0)) {   // (a slot open: the slots take the categories' place)
		r += "<div class=\"cu-cats\">";
		for (int c = 0; c < CATS; c++) {
			const std::string n = c == C_COLOURS ? std::to_string(looks::COLOURS) : std::to_string(list_size(c) - 1);
			r += "<div " + menu_row(CAT + c, sel, "cu-cat" + std::string(c == cat ? " on" : "")) + "><div class=\"cu-catname\">" + E(CAT_NAME[c]) +
			     "</div><div class=\"cu-count\">" + n + "</div></div>";
		}
		r += "</div>";
		}
		// the panel: the category's name (and the body's tabs, or its size), then its list or chips
		const bool in_list = cat == C_MOVES && list_row >= 0;
		const int list_who = in_list ? looks::row_fighter(look(), f, list_row) : -1;
		auto row_name = [](int c, int t) -> std::string {
			if (t == 0) return tr::CU_OWN;
			if (c == C_MOVES || c == C_VOICE) return looks::fighter_name(t - 1);
			return looks::cast_name(t);
		};		if (cat == C_MOVES) {
			// (Moves as slots: the moveset an input a slot; a slot open: the slots in a column on the left, the fighter's
			// whole move list beside it)
			const int n = slot_count();
			auto slot_line = [&](int i, bool compact) {
				const looks::Look &lm = look();
				const int who = slot_owner(lm, f, i);
				const std::vector<int> u = unit_of(who, i);
				const bool set = who != f, empty = u.empty();
				std::string c = "cu-mrow cu-sline" + std::string(set ? " set" : "") + (empty ? " empty" : "") + (i == picking ? " open" : "") + (compact ? " compact" : "");
				std::string in = "<div class=\"cu-slkeys\">" + E(slot_keys(i, f)) + "</div>";
				if (!compact) in += "<div class=\"cu-slname\">" + (empty ? std::string("–") : E(move_name(who, customise_moves::MOVES[who][size_t(u[0])]))) + "</div>";
				in += "<div class=\"cu-slwho\">" + (empty ? std::string() : E(looks::fighter_name(who))) + "</div>";
				return std::make_pair(c, in);
			};
			auto pills = [&](int lit, const std::vector<int> &groups, float strip = 340) {
				// (as many as fit, four at most, the open one always whole, as the move list's were: each pill's width
				// reckoned from its letters (13dp bold: a CJK or Hangul letter ~13.5dp, others ~6.2dp, a pill's padding and
				// gap 24dp), the one before the open one first, then those after, then the rest before; the strip 340dp
				// after its arrows (the picker's, its narrower panel's, 256dp). Four whatever their width ran past the strip in French and Russian, the arrow after
				// them out of sight, so a click couldn't find it)
				auto pill_w = [](const std::string &t) {
					float w = 24;
					for (size_t i = 0; i < t.size(); i++) {
						const uint8_t c = uint8_t(t[i]);
						if ((c & 0xc0) == 0x80) continue;
						w += c >= 0xe3 ? 13.5f : 6.2f;
					}
					return w;
				};
				const int ng = int(groups.size());
				const int at = std::clamp(int(std::find(groups.begin(), groups.end(), lit) - groups.begin()), 0, std::max(0, ng - 1));
				auto gw = [&](int k) { return pill_w(MOVE_ROW_NAME[groups[size_t(k)]]); };
				int from = at, to = std::min(at + 1, ng);
				float used = ng ? gw(at) : 0;
				if (from > 0 && used + gw(from - 1) <= strip) used += gw(--from);
				while (to < ng && to - from < 4 && used + gw(to) <= strip) used += gw(to++);
				while (from > 0 && to - from < 4 && used + gw(from - 1) <= strip) used += gw(--from);
				// (each takes a click: a pill its group, an arrow the group before or after, as Z / C)
				std::string q = "<div class=\"cu-pills\">" + std::string(from > 0 ? "<span class=\"tri back cu-pillmore\" data-act=\"key:z\"></span>" : "");
				for (int k = from; k < to; k++)
					q += "<span class=\"cu-pill" + std::string(groups[size_t(k)] == lit ? " on" : "") + "\" data-act=\"group:" + std::to_string(groups[size_t(k)]) + "\">" + E(MOVE_ROW_NAME[groups[size_t(k)]]) + "</span>";
				if (to < ng) q += "<span class=\"tri cu-pillmore\" data-act=\"key:c\"></span>";
				return q + "</div>";
			};
			std::vector<int> sgroups;
			for (int i = 0; i < n; i++) if (std::find(sgroups.begin(), sgroups.end(), int(UI_SLOT[i].row)) == sgroups.end()) sgroups.push_back(UI_SLOT[i].row);
			if (picking < 0) {
				const int fw = filled_from(look(), f);
				r += "<div class=\"cu-panel\"><div class=\"cu-head\"><div class=\"cu-headname\">" + E(tr::CU_MV_YOURS) + "</div>";
				r += "<div class=\"cu-headtabs\"><span class=\"cu-fillab\">" + E(tr::CU_SL_FILL) + "</span><div " + menu_row(TILE, sel, "cu-tab mvval preset") +
				     "><span class=\"tri back\" data-act=\"fill:-1\"></span>" + E(fw < 0 ? std::string(tr::CU_MV_MIX) : fw == f ? tr::fill(tr::CU_MV_OWN_OF, { { "fighter", looks::fighter_name(f) } }) : std::string(looks::fighter_name(fw))) +
				     "<span class=\"tri\" data-act=\"fill:1\"></span></div></div></div>";
				r += pills(UI_SLOT[sl_line].row, sgroups) + "<div class=\"cu-mv\">";
				for (int i = sl_top; i < n && i < sl_top + SLOT_LINES; i++) {
					const auto [c, in] = slot_line(i, false);
					r += "<div " + menu_row(TILE + 1 + i, sel, c) + ">" + in + "</div>";
				}
				if (sl_top + SLOT_LINES < n) r += "<div class=\"cu-mlmore cu-act\" data-act=\"more\">…</div>";
				r += "</div></div>";
			}
			else {
				r += "<div class=\"cu-slotcol\"><div class=\"cu-head\"><div class=\"cu-headname\">" + E(tr::CU_MV_YOURS) + "</div></div>";
				const int top = std::clamp(picking - 5, 0, std::max(0, n - 13));
				for (int i = top; i < n && i < top + 13; i++) {
					const auto [c, in] = slot_line(i, true);
					r += "<div class=\"" + c + "\">" + in + "</div>";
				}
				r += "</div>";
				const auto &list = customise_moves::MOVES[pk_who];
				int fits = 0;
				for (size_t i = 0; i < list.size(); i++) fits += ENTRY_SLOT[pk_who][i] == picking;
				r += "<div class=\"cu-panel pick\"><div class=\"cu-head\"><div class=\"cu-headname\">" + E(tr::CU_SL_FOR) + "<span class=\"cu-forkeys\">" + E(slot_keys(picking, f)) + "</span></div></div>";
				std::vector<int> pgroups;
				for (const auto &e : list) if (std::find(pgroups.begin(), pgroups.end(), int(e.move.row)) == pgroups.end()) pgroups.push_back(e.move.row);
				r += pills(list.empty() ? 0 : int(list[size_t(std::min(pk_line, int(list.size()) - 1))].move.row), pgroups, 256);
				r += "<div class=\"cu-mlwho\"><span class=\"cu-mllab\">" + E(tr::CU_SL_MOVES_OF) + "</span><span class=\"bigtri back\" data-act=\"key:left\"></span><span class=\"cu-mlchip" +
				     std::string(pk_who != f ? " set" : "") + "\" data-act=\"key:right\">" + E(looks::fighter_name(pk_who)) + "<span class=\"drop\"></span></span><span class=\"bigtri\" data-act=\"key:right\"></span>" +
				     "<span class=\"cu-fits" + std::string(fits ? "" : " none") + "\">" + E(fits > 1 ? tr::fill(tr::CU_SL_FITS_N, { { "n", std::to_string(fits) } }) : std::string(fits ? tr::CU_SL_FITS_ONE : tr::CU_SL_NONE_FIT)) + "</span></div>";
				const int cur_slot = pk_line < int(list.size()) ? ENTRY_SLOT[pk_who][size_t(pk_line)] : -1;
				for (int i = pk_top; i < int(list.size()) && i < pk_top + PICK_LINES; i++) {
					const customise_moves::Entry &e = list[size_t(i)];
					const int es = ENTRY_SLOT[pk_who][size_t(i)];
					const bool fit = es == picking;
					const bool in = fit && slot_owner(look(), f, picking) == pk_who;
					const bool comes = i != pk_line && cur_slot >= 0 && es == cur_slot;
					const bool none = e.move.script < 0;
					r += "<div " + menu_row(TILE + 1 + i, sel, "cu-mrow cu-mline cu-pline" + std::string(fit ? " fits" : " nofit") + (comes ? " comes" : "") + (none ? " nodemo" : "")) +
					     "><div class=\"cu-mlkeys\">" + E(move_keys(e)) + "</div><div class=\"cu-mlname\">" + E(move_name(pk_who, e)) + "</div>";
					if (in) r += "<div class=\"cu-ptag on\">" + E(tr::CU_ON) + "</div>";
					else if (fit) r += "<div class=\"cu-ptag\">" + E(tr::CU_SL_TAG_FITS) + "</div>";
					else if (comes) r += "<div class=\"cu-ptag comes\">" + E(tr::CU_SL_COMES_TAG) + "</div>";
					r += "</div>";
				}
				if (pk_top + PICK_LINES < int(list.size())) r += "<div class=\"cu-mlmore cu-act\" data-act=\"more\">…</div>";
				r += "</div>";
			}
		} else {
		r += "<div class=\"cu-panel\"><div class=\"cu-head\"><div class=\"cu-headname\">" + E(CAT_NAME[cat]) + "</div>";
		if (is_body(cat)) {
			r += "<div class=\"cu-headtabs\">";
			for (int k = 0; k < TABS; k++)
				r += "<div " + menu_row(TAB + k, sel, "cu-tab ptab" + std::string(k == tab[cat == C_LOWER] ? " on" : "")) + ">" + E(TAB_NAME[cat == C_LOWER][k]) + "</div>";
			r += "</div>";
		}
		else if (cat == C_MOVES && in_list) {}   // (a move list: its fighter under the pills)
		else if (cat == C_MOVES)   // (the preset: Left / Right)
			r += "<div class=\"cu-headtabs\"><div " + menu_row(TILE, sel, "cu-tab mvval preset") + "><span class=\"tri back\"></span>" + E(preset_words(look(), f)) +
			     "<span class=\"tri\"></span></div></div>";
		else r += "<div class=\"cu-headcount\">" + (cat == C_COLOURS ? std::to_string(looks::COLOURS) : std::to_string(list_size(cat) - 1)) + "</div>";
		r += "</div>";

		if (in_list) {
			// a row's every move: its inputs (grey), its name, what it does (grey); one with no demonstration dimmed
			const auto ms = list_moves(list_who, list_row);
			// (the groups as pills, VF2 Recomp's: the open one lit (VF4's selected yellow), four at a time round it: Z / C,
			// LT / RT; then the row's fighter as a choice, "Fighter ◀ [ Wolf ▾ ] ▶": Left / Right)
			std::vector<int> groups;
			for (int g = 0; g < looks::MOVE_ROWS; g++) if (!list_moves(looks::row_fighter(look(), f, g), g).empty()) groups.push_back(g);
			if (std::find(groups.begin(), groups.end(), list_row) == groups.end()) groups.insert(std::upper_bound(groups.begin(), groups.end(), list_row), list_row);
			const int at = int(std::find(groups.begin(), groups.end(), list_row) - groups.begin());
			// (as many as fit, four at most, the open one always whole: each pill's width reckoned from its letters (13dp
			// bold: a CJK or Hangul letter ~13.5dp, others ~6.2dp, a pill's padding and gap 24dp), the one before the open
			// one first, then those after, then the rest before; the strip 340dp after its arrows)
			auto pill_w = [](const std::string &t) {
				float w = 24;
				for (size_t i = 0; i < t.size(); i++) {
					const uint8_t c = uint8_t(t[i]);
					if ((c & 0xc0) == 0x80) continue;
					w += c >= 0xe3 ? 13.5f : 6.2f;
				}
				return w;
			};
			auto gw = [&](int k) { return pill_w(MOVE_ROW_NAME[groups[size_t(k)]]); };
			const int n = int(groups.size());
			int from = at, to = at + 1;
			float used = pill_w(MOVE_ROW_NAME[list_row]);
			if (from > 0 && used + gw(from - 1) <= 340) used += gw(--from);
			while (to < n && to - from < 4 && used + gw(to) <= 340) used += gw(to++);
			while (from > 0 && to - from < 4 && used + gw(from - 1) <= 340) used += gw(--from);
			r += "<div class=\"cu-mv\"><div class=\"cu-pills\">" + std::string(from > 0 ? "<span class=\"tri back cu-pillmore\"></span>" : "");
			for (int k = from; k < to; k++)
				r += "<span class=\"cu-pill" + std::string(groups[size_t(k)] == list_row ? " on" : "") + "\">" + E(MOVE_ROW_NAME[groups[size_t(k)]]) + "</span>";
			if (to < int(groups.size())) r += "<span class=\"tri cu-pillmore\"></span>";
			r += "</div><div class=\"cu-mlwho\"><span class=\"cu-mllab\">" + E(tr::CU_MV_FIGHTER) + "</span><span class=\"bigtri back\"></span><span class=\"cu-mlchip" +
			     std::string(list_who != f ? " set" : "") + "\">" + E(looks::fighter_name(list_who)) + "<span class=\"drop\"></span></span><span class=\"bigtri\"></span></div>";
			r += "<div class=\"cu-ml" + std::string(ms.size() > 11 ? " tight" : "") + "\">";
			for (size_t i = 0; i < ms.size(); i++) {
				const customise_moves::Entry &e = *ms[i];
				const bool none = e.move.script < 0 || no_demo.count(no_demo_key(f, list_who, e.number));
				std::string tags = move_tags(e);
				if (none) tags = std::string(tr::CU_MT_NO_DEMO);
				r += "<div " + menu_row(TILE + 1 + int(i), sel, "cu-mrow cu-mline" + std::string(none ? " nodemo" : "")) + "><div class=\"cu-mlkeys\">" + E(move_keys(e)) +
				     "</div><div class=\"cu-mlname\">" + E(move_name(list_who, e)) + "</div><div class=\"cu-mltags\">" + E(tags) + "</div></div>";
			}
			r += "</div></div>";
		}
		else if (cat == C_MOVES) {
			// the moveset: a row each, its name, its inputs (grey), its fighter (Left / Right: any of the eight)
			const looks::Look &lm = look();
			r += "<div class=\"cu-mv\"><div class=\"cu-mvhead\">" + E(tr::CU_MV_YOURS) + "</div>";
			for (int k = 0; k < looks::MOVE_ROWS; k++) {
				const int who = looks::row_fighter(lm, f, k);
				r += "<div " + menu_row(TILE + 1 + k, sel, "cu-mrow" + std::string(lm.row[size_t(k)] ? " set" : "")) + "><div class=\"cu-mrname\">" + E(MOVE_ROW_NAME[k]) + "</div>";
				r += "<div class=\"cu-mrkeys\">" + E(row_keys(h, k, who, 3)) + "</div>";
				r += "<div class=\"cu-mrsrc\"><span class=\"tri back\"></span>" + E(looks::fighter_name(who)) + "<span class=\"tri\"></span></div></div>";
				if (k == looks::R_THROWS)   // (a throw's input the specials' fighter has for a special: said under the row)
					if (const std::string note = gives_way(h, lm, f); !note.empty()) r += "<div class=\"cu-mrnote\">" + note + "</div>";
			}
			r += "</div>";
		}
		else if (is_list(cat)) {
			// a list by name in two columns (down the first, then the second): "03  Pai", the first row the fighter's own
			const int n = list_size(cat), cols = list_cols(n), cw = cols == 3 ? 124 : 188;
			const int rows = (n + cols - 1) / cols;
			const int rh = std::min(36, 300 / std::max(rows, 1));
			r += "<div class=\"cu-list" + std::string(rh < 26 ? " tight" : "") + (cols == 3 ? " three" : "") + "\">";
			for (int t = 0; t < n; t++) {
				const int col = t / rows, rw = t % rows;
				const bool lk = guard(cat, t) != 0;
				r += "<div " + menu_row(TILE + t, sel, "cu-item" + std::string(is_on(cat, t) ? " on" : "") + (lk ? " locked" : "")) + " style=\"left: " + std::to_string(col * cw) +
				     "dp; top: " + std::to_string(rw * rh) + "dp; height: " + std::to_string(rh - 3) + "dp; line-height: " + std::to_string(rh - 3) + "dp;\">";
				r += "<div class=\"cu-inum\">" + (t == 0 ? std::string("–") : two(t)) + "</div><div class=\"cu-iname\">" + E(row_name(cat, t)) + "</div>";
				if (is_on(cat, t)) r += "<div class=\"cu-ion\">" + E(tr::CU_ON) + "</div>";
				r += "</div>";
			}
			r += "</div>";
		}
		else {
			// rows of chips: a label, then the values in their colours (each row's palette, looks.h), a dash first: as
			// made; then Custom ("#"), on its colour once one's set
			for (int k = 0; k < looks::COLOURS; k++) {
				r += "<div class=\"cu-chiprow many five\"><div class=\"cu-chiplabel\"><div class=\"cu-chipname\">" + E(ROW_NAME[k]) + "</div></div><div class=\"cu-chips\">";
				for (int v = 0; v < looks::VALUES; v++) {
					const int t = ROW * k + v;
					const int32_t c = looks::palette(k, v);
					r += "<div " + menu_row(TILE + t, sel, "cu-chip" + std::string(is_on(cat, t) ? " on" : "") + (c >= 0 ? " sw" : "")) + ">";
					if (c >= 0) r += "<div class=\"cu-swatch\" style=\"background-color: #" + hex6(uint32_t(c)) + ";\"></div>";
					r += "<div class=\"cu-chipnum" + std::string(v == 0 ? " cu-asmade" : "") + "\">" + (v == 0 ? std::string("–") : std::to_string(v)) + "</div></div>";
				}
				const int t = ROW * k + looks::VALUES;
				const uint32_t own = look().rgb[size_t(k)];
				r += "<div " + menu_row(TILE + t, sel, "cu-chip cu-custom" + std::string(is_on(cat, t) ? " on" : "") + (own ? " sw" : "")) + ">";
				if (own) r += "<div class=\"cu-swatch\" style=\"background-color: #" + hex6(own) + ";\"></div>";
				r += "<div class=\"cu-chipnum\">#</div></div>";
				r += "</div></div>";
			}
		}
		r += "</div>";
		}
		// the bar under it: what's selected, and where it is in its row (a guarded one: why it can't be worn)
		std::string what, where;
		const looks::Look &l = look();
		bool two_sl = false;
		if (cat == C_MOVES && sel >= TILE && sel < TILE + TILES) {   // (the slots, the Fill chip, a slot's picker)
			auto F = [](tr::text t, tr::with w) { return tr::fill(E(std::string(t)), w); };
			auto keys = [](const std::string &k) { return "<span class=\"cu-keys\">" + E(k) + "</span>"; };
			const std::string offline = looks::slots_set(l.slot) ? " · <span class=\"cu-guard\">" + E(tr::CU_SL_OFFLINE) + "</span>" : std::string();
			two_sl = true;
			if (picking < 0 && sel == TILE) {
				int own = 0, chosen = 0;
				for (int i = 0; i < slot_count(); i++) { own += !unit_of(f, i).empty(); chosen += slot_given(l, i); }
				const int fw = filled_from(l, f);
				what = E(tr::CU_SL_FILL) + " · " + (fw >= 0 && fw != f ? F(tr::CU_SL_FILL_WHAT, { { "fighter", E(looks::fighter_name(fw)) } }) :
				       F(tr::CU_SL_COUNT, { { "own", std::to_string(own) }, { "fighter", E(looks::fighter_name(f)) }, { "chosen", std::to_string(chosen) }, { "slots", std::to_string(slot_count()) } })) + offline;
			}
			else if (picking < 0) {
				const int who = slot_owner(l, f, sl_line);
				const std::vector<int> u = unit_of(who, sl_line), mine = unit_of(f, sl_line);
				what = keys(slot_keys(sl_line, f)) + " · ";
				if (u.empty()) what += F(tr::CU_SL_EMPTY, { { "fighter", E(looks::fighter_name(f)) } });
				else what += F(tr::CU_SL_HIS, { { "fighter", E(looks::fighter_name(who)) }, { "move", E(move_name(who, customise_moves::MOVES[who][size_t(u[0])])) } });
				if (who != f)
					what += " · <span class=\"cu-onword\">" + F(tr::CU_SL_CHOSEN, { { "was", mine.empty() ? E(tr::CU_SL_NOTHING) : F(tr::CU_SL_HIS, { { "fighter", E(looks::fighter_name(f)) }, { "move", E(move_name(f, customise_moves::MOVES[f][size_t(mine[0])])) } }) } }) + "</span>" + offline;
				where = std::to_string(sl_line + 1) + " / " + std::to_string(slot_count());
			}
			else if (pk_line < int(customise_moves::MOVES[pk_who].size())) {
				const customise_moves::Entry &e = customise_moves::MOVES[pk_who][size_t(pk_line)];
				const int s = ENTRY_SLOT[pk_who][size_t(pk_line)];
				what = E(looks::fighter_name(pk_who)) + " · " + E(move_name(pk_who, e)) + " " + keys(move_keys(e));
				if (s == picking) {
					const int was = slot_owner(l, f, picking);
					const std::vector<int> u = unit_of(was, picking);
					if (was == pk_who) what += " · <span class=\"cu-onword\">" + E(tr::CU_SL_NOW) + "</span>";
					else what += " · <span class=\"cu-onword\">" + F(tr::CU_SL_REPLACES, { { "was", u.empty() ? F(tr::CU_SL_NEW, { { "fighter", E(looks::fighter_name(f)) } }) : F(tr::CU_SL_HIS, { { "fighter", E(looks::fighter_name(was)) }, { "move", E(move_name(was, customise_moves::MOVES[was][size_t(u[0])])) } }) } }) + "</span>";
					if (unit_of(pk_who, s).size() > 1) what += " · " + F(tr::CU_SL_COMES, { { "keys", keys(move_keys(e)) } });
				}
				else if (s >= 0) what += " · <span class=\"cu-guard\">" + F(tr::CU_SL_CANT, { { "slot", keys(slot_keys(picking, f)) }, { "own", keys(slot_keys(s, f)) } }) + "</span>";
				else what += " · <span class=\"cu-guard\">" + E(tr::CU_SL_NO_INPUT) + "</span>";
				if (e.move.script < 0) what += " · <span class=\"cu-guard\">" + E(tr::CU_MV_NO_DEMO_WHY) + "</span>";
				where = std::to_string(pk_line + 1) + " / " + std::to_string(customise_moves::MOVES[pk_who].size());
			}
		}
		else if (in_list && sel >= TILE && sel < TILE + TILES && exists(cat, sel - TILE)) {
			// (the list's fighter: the row from whom; a move: its inputs, its name, what it does, or why it isn't shown)
			const int t = sel - TILE;
			const auto ms = list_moves(list_who, list_row);
			if (t == 0) {
				what = E(MOVE_ROW_NAME[list_row]) + " · " + E(looks::fighter_name(list_who));
				where = std::to_string(ms.size());
			} else {
				const customise_moves::Entry &e = *ms[size_t(t - 1)];
				what = "<span class=\"cu-keys\">" + E(move_keys(e)) + "</span> " + E(move_name(list_who, e));
				if (e.move.script < 0 || no_demo.count(no_demo_key(f, list_who, e.number))) what += " <span class=\"cu-guard\">" + E(tr::CU_MV_NO_DEMO_WHY) + "</span>";
				else if (const std::string tg = move_tags(e); !tg.empty()) what += " <span class=\"cu-trying\">" + E(tg) + "</span>";
				where = std::to_string(t) + " / " + std::to_string(ms.size());
			}
		}
		else if (cat == C_MOVES && sel >= TILE && sel < TILE + TILES && exists(cat, sel - TILE)) {
			const int t = sel - TILE;
			if (t == 0) {   // (the preset: what it is; a mix, its fighters; the frames passed by)
				what = E(CAT_NAME[cat]) + " · " + E(preset_words(l, f));
				if (preset_of(l, f) == PRESETS - 1) {
					std::vector<int> in;
					for (int k = 0; k < looks::MOVE_ROWS; k++)
						if (const int w = looks::row_fighter(l, f, k); std::find(in.begin(), in.end(), w) == in.end()) in.push_back(w);
					std::string list;
					for (size_t i = 0; i < in.size(); i++) list += (i ? (i + 1 == in.size() ? " & " : ", ") : "") + std::string(looks::fighter_name(in[i]));
					what += " · " + E(tr::fill(tr::CU_MV_MIX_OF, { { "list", list } })) + " <span class=\"cu-trying\">" + E(tr::CU_MV_DEAL_AGAIN) + "</span>";
				}
				where = std::to_string(preset_of(l, f) + 1) + " / " + std::to_string(PRESETS);
			}
			else {   // (a row: from whom, what it holds in words with its inputs, the same as the fighter's own or not)
				const int k = t - 1, who = looks::row_fighter(l, f, k);
				const std::string keys = "<span class=\"cu-keys\">" + E(row_keys(h, k, who, 6)) + "</span>";
				std::string desc = E(tr::fill(MOVE_ROW_DESC[k], { { "fighter", looks::fighter_name(who) } }));
				const size_t at = desc.find("{keys}");
				if (at != std::string::npos) desc.replace(at, 6, keys);
				what = E(MOVE_ROW_NAME[k]) + " · " + desc;
				if (k == looks::R_THROWS && h.specials) {   // (behind the opponent too; a throw's input the specials' fighter has for a special)
					const std::vector<int> th = h.specials(who, true);
					if (std::any_of(th.begin(), th.end(), [](int c) { return c == BEHIND[0] || c == BEHIND[1]; })) what += " " + E(tr::CU_MV_BEHIND);
					if (const std::string note = gives_way(h, l, f); !note.empty()) what += " <span class=\"cu-guard\">(" + note + ")</span>";
				}
				if (who != f && h.row_same && h.row_same(who, f, k)) what += " <span class=\"cu-guard\">" + E(tr::fill(tr::CU_MV_SAME_AS, { { "fighter", looks::fighter_name(f) } })) + "</span>";
				if (k == looks::R_STANCE) {   // (the frames that can't take the torso worn: passed by)
					std::string no;
					for (int c = 0; c < looks::FIGHTERS; c++) {
						looks::Look x = l;
						x.row[size_t(k)] = uint8_t(c + 1);
						if (const int g = looks::size_guard(x, f)) no = tr::fill(g == 1 ? tr::CU_TOO_BIG : tr::CU_TOO_SMALL, { { "fighter", looks::fighter_name(c) } });
					}
					if (!no.empty()) what += " <span class=\"cu-guard\">· " + E(no) + "</span>";
				}
				where = std::to_string(t) + " / " + std::to_string(looks::MOVE_ROWS);
			}
		}
		else if (sel >= TILE && sel < TILE + TILES && exists(cat, sel - TILE)) {
			const int t = sel - TILE;
			if (is_list(cat)) {
				const std::string label = is_body(cat) ? std::string(TAB_NAME[cat == C_LOWER][tab[cat == C_LOWER]]) == std::string(tr::CU_TAB_ALL) ? std::string(CAT_NAME[cat]) : std::string(TAB_NAME[cat == C_LOWER][tab[cat == C_LOWER]]) : std::string(CAT_NAME[cat]);
				std::string name = row_name(cat, t);
				what = E(label) + " · " + (t == 0 ? E(name) : two(t) + "  " + E(name));
				where = std::to_string(t) + " / " + std::to_string(list_size(cat) - 1);
			}
			else {
				const bool own = t % ROW == looks::VALUES;
				what = E(ROW_NAME[t / ROW]) + " · " + (own ? E(tr::CU_CUSTOM) : t % ROW ? std::to_string(t % ROW) : E(tr::CU_AS_MADE));
				where = own ? (l.rgb[size_t(t / ROW)] ? "#" + hex6(l.rgb[size_t(t / ROW)]) : std::string()) : std::to_string(t % ROW) + " / " + std::to_string(looks::VALUES - 1);
			}
			if (const int g = guard(cat, t)) what += " <span class=\"cu-guard\">" + E(guard_why(cat, t, g)) + "</span>";
			else if (is_on(cat, t)) what += " <span class=\"cu-onword\">" + E(tr::CU_ON) + "</span>";
			else what += " <span class=\"cu-trying\">" + E(tr::CU_TRYING) + "</span>";
		}
		else if (sel >= CAT && sel < CAT + CATS) {
			// (a category: what of it is worn, counted as its column counts: the head or voice worn out of the cast; the body's
			// places, the colours or the moves' rows not the fighter's own out of how many there are)
			const int c = sel - CAT;
			what = E(CAT_NAME[c]);
			auto of = [](int n, int all) { return std::to_string(n) + " / " + std::to_string(all); };
			if (c == C_HEAD || c == C_VOICE) {
				const int t = c == C_HEAD ? l.head : l.voice;
				what += " · " + (t == 0 ? E(row_name(c, t)) : two(t) + "  " + E(row_name(c, t))) + " <span class=\"cu-onword\">" + E(tr::CU_ON) + "</span>";
				where = of(t, list_size(c) - 1);
			} else if (is_body(c)) {
				const std::vector<int> &all = PLACES[c == C_LOWER][0];
				int set = 0;
				for (int p : all) set += l.part[size_t(p)] != 0;
				const uint8_t first = l.part[size_t(all[0])];
				if (set && std::all_of(all.begin(), all.end(), [&](int p) { return l.part[size_t(p)] == first; }))
					what += " · " + two(first) + "  " + E(row_name(c, first));
				else if (!set) what += " · " + E(row_name(c, 0));
				where = of(set, int(all.size()));
			} else if (c == C_COLOURS) {
				int set = 0;
				for (int k = 0; k < looks::COLOURS; k++) set += l.colour[size_t(k)] != 0 || l.rgb[size_t(k)] != 0;
				where = of(set, looks::COLOURS);
			} else {
				int set = 0;
				for (int k = 0; k < looks::MOVE_ROWS; k++) set += looks::row_fighter(l, f, k) != f;
				what += " · " + E(preset_words(l, f));
				where = of(set, looks::MOVE_ROWS);
			}
		}
		else if (sel >= TAB && sel < TAB + TABS && is_body(cat))
			what = E(CAT_NAME[cat]) + " · " + E(TAB_NAME[cat == C_LOWER][sel - TAB]);
		else if (sel == TYPE_A || sel == TYPE_B)
			what = E(tr::CU_COSTUME) + " · " + E(sel == TYPE_A ? tr::CU_TYPE_A : tr::CU_TYPE_B);
		else if (sel == STAGE && !h.stages.empty()) {
			const auto it = std::find(h.stages.begin(), h.stages.end(), h.stage);
			what = E(tr::CU_STAGE) + " · " + E(h.stage_name ? h.stage_name(h.stage) : std::string());
			where = std::to_string(it == h.stages.end() ? 1 : int(it - h.stages.begin()) + 1) + " / " + std::to_string(h.stages.size());
		}
		else if (sel == PROFILE)
			what = E(tr::CU_PROFILE) + " · " + E(profile().name), where = std::to_string(prof + 1) + " / " + std::to_string(looks::PROFILES);
		else if (sel >= SLOT && sel < OPTIONS)
			what = E(NAMES[f]) + " · " + E(slot_name(sel - SLOT)), where = std::to_string(sel - SLOT + 1) + " / " + std::to_string(looks::SLOTS);
		else if (sel == OPTIONS)
			what = E(NAMES[f]) + " · " + E(slot_name(profile().active[size_t(f)])) + " · " + E(tr::CU_OPTIONS);
		else {
			what = E(NAMES[f]);
			int set = (l.head != 0) + (looks::moves_from(l, f) != f) + (l.voice != 0);
			for (uint8_t x : l.part) set += x != 0;
			where = std::to_string(set) + " / " + std::to_string(looks::PARTS + 3);
		}
		// (a moves row's words: two lines in the bar, a smaller font, never past it)
		const bool two = two_sl;
		// (the looks' restart while it's due: a quiet line under the bar; the toast said it once)
		const int due = h.restart_due ? h.restart_due() : 0;
		const std::string pending = due ? "<div class=\"cu-pending\">" + E(due <= 2 ? tr::CU_PENDING_NOW : tr::CU_PENDING_LATER) + "</div>" : std::string();
		r += "<div class=\"cu-info\"><div class=\"cu-what" + std::string(two ? " two" : "") + "\">" + what + "</div><div class=\"cu-where\">" + where + "</div>" + pending + "</div>";
		const tr::text help = sel == TYPE_A || sel == TYPE_B ? tr::CU_HELP_COSTUME
		                      : sel == PROFILE ? tr::CU_HELP_PROFILE
		                      : sel == STAGE ? tr::CU_HELP_STAGE
		                      : sel >= SLOT && sel < OPTIONS ? tr::CU_HELP_SLOT
		                      : sel == OPTIONS ? tr::CU_HELP_OPTIONS
		                      : cat == C_HEAD ? tr::CU_HELP_HEAD
		                      : is_body(cat) ? tr::CU_HELP_PART
		                      : cat == C_COLOURS ? (sel >= TILE && sel < TILE + TILES && (sel - TILE) % ROW == looks::VALUES ? tr::CU_HELP_CUSTOM : tr::CU_HELP_COLOUR)
		                      : in_list ? tr::CU_HELP_MV_LIST
		                      : cat == C_MOVES ? (sel == TILE ? tr::CU_HELP_MV_PRESET : sel > TILE && sel <= TILE + looks::MOVE_ROWS ? tr::CU_HELP_MV_ROW : tr::CU_HELP_MOVES)
		                      : tr::CU_HELP_VOICE;
		r += "<div class=\"cu-foot\"><div class=\"cu-help\">" + E(cat == C_MOVES && sel >= TILE && sel < TILE + TILES ? std::string(picking >= 0 ? tr::CU_HELP_PICK : sel == TILE ? tr::CU_HELP_FILL : tr::CU_HELP_SLOTS) : std::string(help)) + "</div><div class=\"cu-hints\">";
		if (cat == C_MOVES && sel >= TILE && sel < TILE + TILES) {   // (the slots, the Fill chip, a slot's picker)
			if (picking >= 0) r += pad ? hint("LT/RT", tr::CU_HINT_GROUP, "c") + hint("Left/Right", tr::CU_HINT_FIGHTER, "right") + hint("B", tr::HINT_BACK, "escape") + hint("A", tr::CU_HINT_PUT_IN, "return")
			                           : hint("Z/C", tr::CU_HINT_GROUP, "c") + hint("Left/Right", tr::CU_HINT_FIGHTER, "right") + hint("Esc", tr::HINT_BACK, "escape") + hint("Enter", tr::CU_HINT_PUT_IN, "return");
			else r += pad ? hint("LT/RT", tr::CU_HINT_GROUP, "c") + hint("Y", tr::CU_HINT_RANDOM_MOVES, "r") + hint("X", tr::CU_HINT_OWN, "delete") + hint("B", tr::HINT_BACK, "escape") + (sel == TILE ? std::string() : hint("A", tr::CU_HINT_CHOOSE, "return"))
			              : hint("Z/C", tr::CU_HINT_GROUP, "c") + hint("R", tr::CU_HINT_RANDOM_MOVES, "r") + hint("Del", tr::CU_HINT_OWN, "delete") + hint("Esc", tr::HINT_BACK, "escape") + (sel == TILE ? std::string() : hint("Enter", tr::CU_HINT_CHOOSE, "return"));
			r += "</div></div></div>";
			return r;
		}
		const bool put = !in_list;   // (a move list's line: nothing to put on, A does nothing there; its groups' keys instead)
		// (the Moves category selected: its groups' keys too, Z / C (LT / RT) into the slots at the next group)
		if (!put || cat == C_MOVES) r += pad ? hint("LT/RT", tr::CU_HINT_GROUP, "c") : hint("Z/C", tr::CU_HINT_GROUP, "c");
		if (pad) r += hint("Y", tr::HINT_RANDOM, "r") + hint("X", tr::HINT_REMOVE, "delete") + hint("B", tr::HINT_BACK, "escape") + (put ? hint("A", tr::HINT_PUT_ON, "return") : std::string());
		else r += hint("R", tr::HINT_RANDOM, "r") + hint("Del", tr::HINT_REMOVE, "delete") + hint("Esc", tr::HINT_BACK, "escape") + (put ? hint("Enter", tr::HINT_PUT_ON, "return") : std::string());
		r += "</div></div></div>";
		return r;
	};
	sent_fighter = -1;
	show();
	if (h.demo) h.demo({}, false, 0, nullptr);
	demo_row = demo_who = demo_idx = -1;
	list_row = -1;
	cam_sent = Cam{ -1, -1, -1 };
	if (h.shown) shown = h.shown();
	if (h.middle) middle = h.middle();
	cam = framing(cat, fighter()), cam_cat = cat, cam_fighter = fighter(), easing = easing_reset = false;   // (opened: straight to the category's view)
	cam_goal = cam, cam_shown = shown, cam_middle = middle;   // (that view the goal: worked out again as the box's real size comes)
	cam_last = 0;
	dragging = false;
	held_j = held_l = held_i = held_k = held_u = held_m = held_a = held_d = held_w = held_s = false;
	return p;
}

const char *fighter_name(int fighter) { return fighter >= 0 && fighter < looks::FIGHTERS ? NAMES[fighter] : ""; }

std::string left_out(int n)
{
	return n == 1 ? std::string(tr::CU_LEFT_OUT_ONE) : tr::fill(tr::CU_LEFT_OUT, { { "n", std::to_string(n) } });
}

std::string restart_words(int due)
{
	switch (due) {
	case 1: return tr::CU_RESTART_ON_NOW;
	case 2: return tr::CU_RESTART_OFF_NOW;
	case 3: return tr::CU_RESTART_ON_LATER;
	case 4: return tr::CU_RESTART_OFF_LATER;
	default: return std::string();
	}
}

std::string restart_toast(int &said, int due)
{
	if (due == said) return std::string();
	said = due;
	return restart_words(due);
}

} // namespace customise
