// Game > Customize's screen (customise.h): VF4 Recomp's customise.cpp, ported to VF1's looks (looks.h). The layout,
// the look, the controls, the try-on by resting, the profiles and their looks, the options and Random are VF4's; the
// categories are VF1's: the head, the upper body and the lower body (tabs over a list of the cast), the colours
// (skin, hair, top, bottoms, shoes: chips of each row's palette, and a colour of one's own), the moves (two tabs: the
// fighters they come from, one to three, and how the groups are dealt; each group's fighter) and the voice.
#include "customise.h"
#include "looks_model.h"
#include "online.h"
#include "text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

namespace customise {

namespace {

const char *const NAMES[looks::FIGHTERS] = { "Akira Yuki", "Pai Chan", "Lau Chan", "Wolf Hawkfield", "Jeffry McWild", "Kage-Maru", "Sarah Bryant", "Jacky Bryant" };

// The items: the costume's two tabs, the six categories, the fighter's arrows, the profile, the fighter's saved looks
// and their options, the body's four tabs, then the panel's tiles (as many as the most a panel has: the colours' five
// rows, ROW apart, of 16 values and Custom; a panel shows only its own, the rest have no element), then the stage
constexpr int ROW = 18, LIST = looks::CAST + 1;
enum : int { TYPE_A = 0, TYPE_B = 1, CAT = 2, CATS = 6, PREV = CAT + CATS, NEXT, PROFILE, SLOT, OPTIONS = SLOT + looks::SLOTS, TAB, TABS = 4,
             TILE = TAB + TABS, TILES = looks::COLOURS * ROW, STAGE = TILE + TILES, COUNT };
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
int mtab = 0;                       // (the moves' tab: 0 the fighters, 1 the groups)
// The moves' panel's tiles: the fighters' tab, "Moves from" (own, one, two, three: chips), the sources' rows, the
// dealing; the groups' tab, a row each
enum : int { MV_FROM = 0, MV_SRC = 4, MV_DEALT = 7 };
const tr::text GROUP_NAME[looks::MOVE_GROUPS] = { tr::CU_G_KICKS, tr::CU_G_LOW, tr::CU_G_EXTRAS, tr::CU_G_JUMP_PUNCH, tr::CU_G_JUMP_KICK, tr::CU_G_WALK,
                                                  tr::CU_G_DASH, tr::CU_G_RISING, tr::CU_G_DASH_ATTACK, tr::CU_G_POUNCE, tr::CU_G_LUNGE, tr::CU_G_FLIP, tr::CU_G_DOWN };
const tr::text FROM_NAME[4] = { tr::CU_OWN, tr::CU_MV_ONE, tr::CU_MV_TWO, tr::CU_MV_THREE };
std::string test_clip;              // (the clipboard of a hidden test run: the user's left alone)
void clip_set(const std::string &t) { if (getenv("VF_HIDDEN")) test_clip = t; else SDL_SetClipboardText(t.c_str()); }
std::string clip_get()
{
	if (getenv("VF_HIDDEN")) return test_clip;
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
std::string hint(const char *key, tr::text what) { return "<div class=\"hint\"><div class=\"key\">" + E(key) + "</div><div>" + E(what) + "</div></div>"; }

bool is_list(int c) { return c != C_COLOURS && c != C_MOVES; }
bool is_body(int c) { return c == C_UPPER || c == C_LOWER; }
int list_size(int c) { return c == C_MOVES ? looks::MOVE_GROUPS + 1 : c == C_VOICE ? looks::FIGHTERS + 1 : LIST; }
// (a moves tile there now: the fighters' tab's chips always, a source's row up to the count, the dealing with two or
// more; the groups' tab's rows)
bool moves_tile(const looks::Look &l, int t)
{
	if (mtab == 1) return t >= 0 && t < looks::MOVE_GROUPS;
	if (t >= MV_FROM && t < MV_SRC) return true;
	if (t >= MV_SRC && t < MV_DEALT) return t - MV_SRC < l.count;
	return t == MV_DEALT && l.count >= 2;
}
bool moves_turns(int t) { return mtab == 1 || (t >= MV_SRC && t <= MV_DEALT); }   // (Left / Right change it)
int list_cols(int n) { return n > 28 ? 3 : 2; }
const std::vector<int> &places(int c) { return PLACES[c == C_LOWER][tab[c == C_LOWER]]; }

// The picture's camera round the fighter (customise_preview.h's camera()), VF4's: turned with the right stick, J and
// L or the mouse dragged over the picture, nearer and further with the triggers, I and K or the wheel (past the nearest,
// enlarged: the face, the hands), that close view moved up and down with the stick, U and M or a drag, back with R3 or Home
struct Cam
{
	float yaw = 135, dist = 2.8f, height = 0;
	void clamp()
	{
		yaw = std::fmod(std::fmod(yaw, 360.0f) + 360.0f, 360.0f);
		dist = std::clamp(dist, 0.6f, 4.2f);
		height = std::clamp(height, -1.0f, 1.0f);
	}
	bool operator!=(const Cam &o) const { return yaw != o.yaw || dist != o.dist || height != o.height; }
};
Cam cam, cam_sent{ -1, -1, -1 };
SDL_FRect cam_box{};
bool dragging = false;
bool held_j = false, held_l = false, held_i = false, held_k = false, held_u = false, held_m = false;

// Trying on: the tile under the cursor is shown on the fighter once the cursor has rested on it a moment (a sweep across
// the list starts nothing); A keeps it, leaving it goes back to the look kept
constexpr uint64_t SETTLE_NS = 150'000'000;
int hover = -1;
uint64_t hover_since = 0;
looks::Look sent{};
int sent_fighter = -1, sent_costume = -1;
uint64_t cam_last = 0;

void steer(float dt)
{
	float turn = 0, zoom = 0, rise = 0;
	if (held_j) turn -= 1;
	if (held_l) turn += 1;
	if (held_i) zoom -= 1;
	if (held_k) zoom += 1;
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
				zoom += axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) - axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
			}
		SDL_free(ids);
	}
	cam.yaw -= turn * 120 * dt;   // (VF1's yaw VF4's mirrored, customise_preview.h: turned the other way, so they turn on the screen as VF4's)
	cam.dist += zoom * 1.6f * dt;
	cam.height += rise * 0.9f * dt;
	cam.clamp();
}

// Mixed's three for a look: the fighter (their stance leading), then the two others it's most made of (the head 4, the
// torso 2, every other part 1), then the next in the select's order
std::array<uint8_t, 3> mixed_three(const looks::Look &l, int f)
{
	int w[looks::FIGHTERS] = {};
	auto add = [&](int src, int k) {
		if (!src) return;
		const std::string ch = looks::cast_character(src);
		for (int i = 0; i < looks::FIGHTERS; i++) if (ch == looks::fighter_character(i)) w[i] += k;
	};
	add(l.head, 4);
	add(l.part[looks::P_TORSO], 2);
	for (int p = 1; p < looks::PARTS; p++) add(l.part[size_t(p)], 1);
	std::array<uint8_t, 3> out{ uint8_t(f), uint8_t(f), uint8_t(f) };
	for (int k = 1; k < 3; k++) {
		int best = -1;
		for (int i = 0; i < looks::FIGHTERS; i++)
			if (i != out[0] && (k < 2 || i != out[1]) && w[i] > 0 && (best < 0 || w[i] > w[best])) best = i;
		for (int d = 1; best < 0 && d < looks::FIGHTERS; d++) {
			const int i = (f + d) % looks::FIGHTERS;
			if (i != out[0] && (k < 2 || i != out[1])) best = i;
		}
		out[size_t(k)] = uint8_t(best);
	}
	return out;
}

// A look's moves from `count` fighters: those it has kept, the rest the fighter and those it's most made of (Mixed's
// three as before), dealt in turn
looks::Look with_count(looks::Look l, int count, int f)
{
	if (count == l.count) return l;
	const std::array<uint8_t, 3> m = mixed_three(l, f);
	const int had = l.count;
	if (had == 0) l.src = m;
	for (int k = had; k < count && had > 0; k++) {
		for (uint8_t c : m) {
			bool used = false;
			for (int j = 0; j < k; j++) used = used || l.src[size_t(j)] == c;
			if (!used) { l.src[size_t(k)] = c; break; }
		}
	}
	l.count = uint8_t(count);
	looks::deal_in_turn(l);
	looks::moves_tidy(l);
	return l;
}

} // namespace

void test_show(int f, int c, int t)
{
	at = wrap(f, looks::FIGHTERS);
	cat = std::clamp(c, 0, CATS - 1);
	if (is_body(cat)) tab[cat == C_LOWER] = std::clamp(t, 0, TABS - 1);
	if (cat == C_MOVES) mtab = std::clamp(t, 0, 1);
}

menu_page page(Host &h)
{
	prof = std::clamp(h.book.player[0], 0, looks::PROFILES - 1);
	auto profile = [&h]() -> looks::Profile & { return h.book.profiles[size_t(prof)]; };
	auto look = [profile]() -> looks::Look & { return profile().worn(fighter()); };
	auto slot = [profile]() -> looks::Slot & { looks::Profile &p = profile(); return p.slots[size_t(fighter())][p.active[size_t(fighter())]]; };
	auto exists = [look](int c, int t) {
		if (c == C_COLOURS) return t >= 0 && t < TILES && t % ROW <= looks::VALUES;   // (16 values, then Custom)
		if (c == C_MOVES) return moves_tile(look(), t);
		return t >= 0 && t < list_size(c);
	};
	auto is_on = [look](int c, int t) {
		const looks::Look &l = look();
		switch (c) {
		case C_HEAD: return l.head == t;
		case C_UPPER: case C_LOWER: return std::all_of(places(c).begin(), places(c).end(), [&](int p) { return l.part[size_t(p)] == t; });
		case C_COLOURS: return t % ROW == looks::VALUES ? l.rgb[size_t(t / ROW)] != 0 : l.rgb[size_t(t / ROW)] == 0 && l.colour[size_t(t / ROW)] == t % ROW;
		case C_MOVES: return mtab == 0 && t < MV_SRC && l.count == t;
		default: return l.voice == t;
		}
	};
	// a look with one tile of a category on (Mixed: the fighter and the two they're most made of, its dealing kept)
	auto with = [](looks::Look l, int c, int t) {
		switch (c) {
		case C_HEAD: l.head = uint8_t(t); break;
		case C_UPPER: case C_LOWER: for (int p : places(c)) l.part[size_t(p)] = uint8_t(t); break;
		case C_COLOURS: if (t % ROW != looks::VALUES) l.colour[size_t(t / ROW)] = uint8_t(t % ROW), l.rgb[size_t(t / ROW)] = 0; break;
		case C_MOVES:   // (a count's chip: tried on with that many; the rows change it when they're turned)
			if (mtab == 0 && t < MV_SRC) l = with_count(l, t, fighter());
			break;
		default: l.voice = uint8_t(t);
		}
		return l;
	};
	// the size guard: a tile that would put a torso on a frame it doesn't fit (looks_model.h), 0 none, 1 too big, 2 small
	auto guard = [look, with](int c, int t) {
		if (c != C_UPPER && c != C_MOVES) return 0;
		if (c == C_MOVES && (mtab != 0 || t >= MV_SRC)) return 0;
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
	auto show = [look, send] { hover = -1; send(look()); };
	auto put_on = [&h, look, with, send](int c, int t) {
		look() = with(look(), c, t);
		h.changed();
		send(look());
	};
	auto random = [&h, look, show, profile] {
		static std::mt19937 rng{ std::random_device{}() };
		looks::Look &l = look();
		const int f = fighter();
		const int lock = profile().random_lock;   // (Options: everything, the looks only, the moves only)
		// (the moves first, as they choose the frame: the fighter's own a third of the time, else one, two or three
		// fighters' as likely, none twice, dealt in turn)
		auto deal_moves = [&] {
			l.count = uint8_t(rng() % 3 == 0 ? 0 : 1 + rng() % 3);
			l.src = {};
			for (int k = 0; k < l.count; k++) {
				uint8_t c;
				bool used;
				do {
					c = uint8_t(rng() % looks::FIGHTERS);
					used = false;
					for (int j = 0; j < k; j++) used = used || l.src[size_t(j)] == c;
				} while (used);
				l.src[size_t(k)] = c;
			}
			looks::deal_in_turn(l);
			looks::moves_tidy(l);
		};
		if (lock == 2) {   // (the moves only: another dealing till the frame takes the torso worn)
			deal_moves();
			for (int tries = 0; looks::size_guard(l, f) && tries < 50; tries++) deal_moves();
			if (looks::size_guard(l, f)) l.count = 0, looks::moves_tidy(l);
			h.changed();
			show();
			return;
		}
		if (lock == 0) deal_moves();
		// (each place: the fighter's own a third of the time, else any of the cast's, all equally likely; the arms one
		// place, the legs one)
		auto pick = [&] { return uint8_t(rng() % 3 == 0 ? 0 : 1 + rng() % looks::CAST); };
		l.head = pick();
		for (const auto &tabs : PLACES)
			for (int k = 1; k < TABS; k++) {
				const uint8_t src = pick();
				for (int p : tabs[k]) l.part[size_t(p)] = src;
			}
		for (int tries = 0; looks::size_guard(l, f) && tries < 50; tries++) l.part[looks::P_TORSO] = pick();   // (a torso its frame takes)
		if (looks::size_guard(l, f)) l.part[looks::P_TORSO] = 0;
		if (looks::size_guard(l, f)) l.count = 0, looks::moves_tidy(l);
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
		at = f;
		profile().worn(f) = l;
		h.changed();
		show();
		h.menu.toast(tr::fill(tr::CU_CODE_PASTED, { { "fighter", NAMES[f] } }), 3);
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
		o.items.push_back({ tr::CU_RANDOM_LOCK, tr::CU_RANDOM_LOCK_HELP, [profile, LOCK] { return std::string(LOCK[std::min<int>(profile().random_lock, 2)]); },
		                    [&h, profile](int d) { profile().random_lock = uint8_t(wrap(profile().random_lock + d, 3)); h.changed(); },
		                    [&h, profile] { profile().random_lock = uint8_t(wrap(profile().random_lock + 1, 3)); h.changed(); } });
		o.items.push_back({ tr::CU_ONLINE, tr::CU_ONLINE_HELP,
		                    [profile] { const int f = profile().online_fighter(); return f < 0 ? std::string(tr::CU_ONLINE_NONE) : std::string(NAMES[f]); },
		                    [online](int d) { online(d); }, [online] { online(0); } });
		o.items.push_back({ tr::CU_RENAME, tr::CU_RENAME_HELP, {}, {}, then(rename_look) });
		o.items.push_back({ tr::CU_COPY_NEXT, tr::CU_COPY_HELP, {}, {}, then(copy_next) });
		o.items.push_back({ tr::CU_SHARE, tr::CU_SHARE_HELP, {}, {}, then(share) });
		o.items.push_back({ tr::CU_PASTE, tr::CU_PASTE_HELP, {}, {}, then(paste) });
		o.items.push_back({ tr::CU_CLEAR, tr::CU_CLEAR_HELP, {}, {}, then(clear_look) });
		o.items.push_back({ tr::BACK, tr::BACK_HELP, {}, {}, [&h] { h.menu.pop(); } });
		h.menu.push(o);
	};
	// Custom on a colour's row: a colour of the player's own, typed as hex (begun from the one set, or the value worn's)
	auto custom = [&h, look, send](int k) {
		std::string from;
		if (const uint32_t c = looks::colour_of(look(), k)) from = hex6(c);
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
	auto remove = [&h, put_on, look](int t) {
		if (cat == C_COLOURS) { look().rgb[size_t(t / ROW)] = 0; put_on(cat, t / ROW * ROW); }
		else put_on(cat, 0);
	};
	// The moves' rows turned (Left / Right; A: a step on, the dealing dealt again): a source's fighter (none twice; the
	// first, whose stance it is, only one whose frame takes the torso worn), the dealing (in turn, or shuffled: a random
	// order, dealt again by A), a group's source (the dealing then Custom)
	auto moves_turn = [&h, look, show](int t, int d) {
		looks::Look &l = look();
		if (mtab == 1) {
			if (t < 0 || t >= looks::MOVE_GROUPS || l.count < 2) return;
			l.group[size_t(t)] = uint8_t(wrap(l.group[size_t(t)] + (d ? d : 1), l.count));
			l.dealt = looks::DEALT_CUSTOM;
		} else if (t >= MV_SRC && t < MV_DEALT) {
			const int k = t - MV_SRC;
			if (k >= l.count) return;
			int c = l.src[size_t(k)];
			for (int n = 0; n < looks::FIGHTERS; n++) {
				c = wrap(c + (d ? d : 1), looks::FIGHTERS);
				bool used = false;
				for (int j = 0; j < l.count; j++) used = used || (j != k && l.src[size_t(j)] == c);
				looks::Look x = l;
				x.src[size_t(k)] = uint8_t(c);
				if (used || (k == 0 && looks::size_guard(x, fighter()))) continue;
				l.src[size_t(k)] = uint8_t(c);
				break;
			}
		} else if (t == MV_DEALT && l.count >= 2) {
			static std::mt19937 rng{ std::random_device{}() };
			if (d == 0 || l.dealt == looks::DEALT_IN_TURN) looks::deal_shuffled(l, uint32_t(rng()));
			else looks::deal_in_turn(l);
		} else return;
		looks::moves_tidy(l);
		h.changed();
		show();
	};

	menu_page p{ tr::G_CUSTOMISE, "", {} };
	p.items.resize(COUNT);
	p.items[TYPE_A].activate = [&h, show] { costume = 0; show(); h.menu.refresh(); };
	p.items[TYPE_B].activate = [&h, show] { costume = 1; show(); h.menu.refresh(); };
	for (int c = 0; c < CATS; c++) p.items[CAT + c].activate = [&h, c] { cat = c; h.menu.refresh(); };
	for (int k = 0; k < TABS; k++)
		p.items[TAB + k].activate = [&h, k] {
			if (is_body(cat)) tab[cat == C_LOWER] = k;
			if (cat == C_MOVES && k < 2) mtab = k;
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
		p.items[TILE + t].activate = [&h, put_on, custom, guard, guard_why, look, moves_turn, t] {
			if (cat == C_MOVES && moves_turns(t)) { moves_turn(t, t == MV_DEALT && mtab == 0 ? 0 : +1); h.menu.refresh(); return; }
			if (cat == C_COLOURS && t % ROW == looks::VALUES) { custom(t / ROW); return; }
			if (const int g = guard(cat, t)) { h.menu.toast(guard_why(cat, t, g), 2); return; }
			put_on(cat, t);
			h.menu.refresh();
		};
		p.items[TILE + t].clear = [&h, remove, t] { remove(t); h.menu.refresh(); };
	}
	p.start = CAT + cat;
	// the panel follows the category selected; from the list, Left comes back to the category shown (not the nearest)
	p.on_select = [&h](int i) {
		static int last = -1;
		const int was = last;
		last = i;
		hover = i >= TILE && i < TILE + TILES ? i - TILE : -1;
		hover_since = SDL_GetTicksNS();
		if (i >= CAT && i < CAT + CATS && i - CAT != cat) {
			if (was >= TAB && was < TILE + TILES) { h.menu.select_row(CAT + cat); return; }
			cat = i - CAT;
		}
		h.menu.refresh();
	};
	p.on_event = [&h, random, step_fighter, step_stage, remove, exists, share, paste, profile, moves_turn](const SDL_Event &e) {
		{
			const int sel = h.menu.selected();
			const bool on_cat = sel >= CAT && sel < CAT + CATS;
			int across = 0;
			if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_LEFT || e.key.key == SDLK_RIGHT)) across = e.key.key == SDLK_LEFT ? -1 : 1;
			if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT || e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
				across = e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? -1 : 1;
			// (the moves' rows: Left / Right turn them)
			if (cat == C_MOVES && across && sel >= TILE && sel < TILE + TILES && exists(cat, sel - TILE) && moves_turns(sel - TILE)) {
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
			if (along < 0 && cat == C_MOVES && sel >= TILE && sel < TILE + TILES) {   // (the moves' top row: Up to its tabs)
				const int t = sel - TILE;
				if ((mtab == 0 && t < MV_SRC) || (mtab == 1 && t == 0)) { h.menu.select_row(TAB + mtab); return true; }
			}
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
		auto in_box = [&h](float x, float y) {
			SDL_Window *w = h.menu.window();
			int ww = 0, wh = 0, pw = 0, ph = 0;
			if (!w || !SDL_GetWindowSize(w, &ww, &wh) || !SDL_GetWindowSizeInPixels(w, &pw, &ph) || ww <= 0) return false;
			const float sx = x * pw / ww, sy = y * ph / wh;
			return sx >= cam_box.x && sx < cam_box.x + cam_box.w && sy >= cam_box.y && sy < cam_box.y + cam_box.h;
		};
		switch (e.type) {
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			if (e.button.button == SDL_BUTTON_LEFT && in_box(e.button.x, e.button.y)) { dragging = true; return true; }
			break;
		case SDL_EVENT_MOUSE_BUTTON_UP:
			if (dragging) { dragging = false; return true; }
			break;
		case SDL_EVENT_MOUSE_MOTION:
			if (dragging) {
				cam.yaw -= e.motion.xrel * 0.4f;
				cam.height += e.motion.yrel * 0.006f;
				cam.clamp();
				return true;
			}
			break;
		case SDL_EVENT_MOUSE_WHEEL: {
			float mx = 0, my = 0;
			SDL_GetMouseState(&mx, &my);
			if (in_box(mx, my)) { cam.dist -= e.wheel.y * 0.25f; cam.clamp(); return true; }
			break;
		}
		case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
			bool *k = e.key.scancode == SDL_SCANCODE_J ? &held_j : e.key.scancode == SDL_SCANCODE_L ? &held_l
			        : e.key.scancode == SDL_SCANCODE_I ? &held_i : e.key.scancode == SDL_SCANCODE_K ? &held_k
			        : e.key.scancode == SDL_SCANCODE_U ? &held_u : e.key.scancode == SDL_SCANCODE_M ? &held_m : nullptr;
			if (k) { *k = e.type == SDL_EVENT_KEY_DOWN; return true; }
			break;
		}
		default: break;
		}
		if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
			switch (e.gbutton.button) {
			case SDL_GAMEPAD_BUTTON_RIGHT_STICK: cam = Cam{}; return true;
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
				if (const int sel = h.menu.selected(); sel >= TILE && sel < TILE + TILES) { remove(sel - TILE); h.menu.refresh(); return true; }
				return false;
			case SDLK_HOME: cam = Cam{}; return true;
			case SDLK_TAB: step_stage(e.key.mod & SDL_KMOD_SHIFT ? -1 : +1); return true;
			default: return false;
			}
		}
		return false;
	};
	p.picture = [&h, look, with, send, exists, guard](SDL_Renderer *r, const SDL_FRect &box) {
		const uint64_t now = SDL_GetTicksNS();
		// what's tried on, once the cursor has rested (else the kept look, after the same rest); never a guarded one
		if (now - hover_since >= SETTLE_NS)
			send(hover >= 0 && exists(cat, hover) && !guard(cat, hover) ? with(look(), cat, hover) : look());
		if (cam_last && now > cam_last) steer(std::min(0.1f, float(now - cam_last) / 1e9f));
		cam_last = now;
		cam_box = box;
		if (cam != cam_sent && h.camera) { h.camera(cam.yaw, cam.dist, cam.height); cam_sent = cam; }
		if (h.picture) h.picture(r, box);
	};

	p.screen = [&h, look, exists, is_on, profile, slot_name, guard, guard_why](int sel, bool pad) {
		const int f = fighter();
		std::string r = "<div class=\"cu\">";
		const int pic = h.status ? h.status() : 3;
		r += "<div class=\"cu-pic\" id=\"picture\">";
		if (pic == 0 || pic == 3) r += "<div class=\"cu-wait\">" + E(pic == 3 ? std::string(tr::CU_NO_PREVIEW) : std::string(tr::CU_GETTING_READY)) + "</div>";
		r += "</div>";
		r += "<div class=\"cu-fade\"></div>";
		if (!h.stages.empty()) {
			const auto it = std::find(h.stages.begin(), h.stages.end(), h.stage);
			r += "<div class=\"cu-stage\"><div class=\"key\">" + std::string(pad ? "View" : "Tab") + "</div><div class=\"cu-label\">" + E(tr::CU_STAGE) + "</div>";
			r += "<div " + menu_row(STAGE, sel, "cu-tab stage") + "><span class=\"tri back\"></span>" + E(h.stage_name ? h.stage_name(it == h.stages.end() ? -1 : h.stage) : std::string(tr::CU_STAGE)) + "<span class=\"tri\"></span></div></div>";
		}
		r += "<div class=\"cu-shade\"></div><div class=\"cu-shade low\"></div>";
		r += "<div class=\"cu-camhints\">" + (pad ? hint("RS", tr::HINT_ROTATE) + hint("LT/RT", tr::HINT_ZOOM) + hint("R3", tr::HINT_RESET)
		                                       : hint("J/L", tr::HINT_ROTATE) + hint("I/K", tr::HINT_ZOOM) + hint("U/M", tr::HINT_PAN) + hint("Home", tr::HINT_RESET)) + "</div>";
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
		r += "<div class=\"cu-cats\">";
		for (int c = 0; c < CATS; c++) {
			const std::string n = c == C_COLOURS ? std::to_string(looks::COLOURS) : std::to_string(list_size(c) - 1);
			r += "<div " + menu_row(CAT + c, sel, "cu-cat" + std::string(c == cat ? " on" : "")) + "><div class=\"cu-catname\">" + E(CAT_NAME[c]) +
			     "</div><div class=\"cu-count\">" + n + "</div></div>";
		}
		r += "</div>";
		// the panel: the category's name (and the body's tabs, or its size), then its list or chips
		r += "<div class=\"cu-panel\"><div class=\"cu-head\"><div class=\"cu-headname\">" + E(CAT_NAME[cat]) + "</div>";
		if (is_body(cat)) {
			r += "<div class=\"cu-headtabs\">";
			for (int k = 0; k < TABS; k++)
				r += "<div " + menu_row(TAB + k, sel, "cu-tab ptab" + std::string(k == tab[cat == C_LOWER] ? " on" : "")) + ">" + E(TAB_NAME[cat == C_LOWER][k]) + "</div>";
			r += "</div>";
		}
		else if (cat == C_MOVES) {
			r += "<div class=\"cu-headtabs\">";
			for (int k = 0; k < 2; k++)
				r += "<div " + menu_row(TAB + k, sel, "cu-tab ptab" + std::string(k == mtab ? " on" : "")) + ">" + E(k ? tr::CU_MV_GROUPS : tr::CU_MV_FIGHTERS) + "</div>";
			r += "</div>";
		}
		else r += "<div class=\"cu-headcount\">" + (cat == C_COLOURS ? std::to_string(looks::COLOURS) : std::to_string(list_size(cat) - 1)) + "</div>";
		r += "</div>";
		auto row_name = [](int c, int t) -> std::string {
			if (t == 0) return tr::CU_OWN;
			if (c == C_MOVES || c == C_VOICE) return looks::fighter_name(t - 1);
			return looks::cast_name(t);
		};
		const looks::Look &lm = look();
		// (a group's row dimmed: one fighter (every group theirs), or its moves the same for every fighter chosen)
		auto group_dim = [&h, &lm](int g) -> std::string {
			if (lm.count < 2) return tr::CU_MV_ONE_ONLY;
			if (!h.group_same) return "";
			for (int a = 0; a < lm.count; a++)
				for (int b = a + 1; b < lm.count; b++)
					if (!h.group_same(lm.src[size_t(a)], lm.src[size_t(b)], g)) return "";
			if (lm.count == 2) return tr::fill(tr::CU_MV_SAME_TWO, { { "a", looks::fighter_name(lm.src[0]) }, { "b", looks::fighter_name(lm.src[1]) } });
			return tr::CU_MV_SAME_ALL;
		};
		// (a source's part of the moves, in words: the first's stance and base, then the groups it gives)
		auto source_words = [&lm, f](int k) -> std::string {
			if (lm.count == 0) return tr::fill(tr::CU_MV_OWN_ALL, { { "fighter", NAMES[f] } });
			if (lm.count == 1) return tr::fill(tr::CU_MV_ONE_ALL, { { "fighter", looks::fighter_name(lm.src[0]) } });
			std::string g;
			if (k == 0) g = tr::CU_MV_STANCE;
			for (int i = 0; i < looks::MOVE_GROUPS; i++)
				if (lm.group[size_t(i)] == k) g += (g.empty() ? "" : ", ") + std::string(GROUP_NAME[i]);
			return std::string(looks::fighter_name(lm.src[size_t(k)])) + ": " + g;
		};
		const tr::text DEALT_NAME[3] = { tr::CU_MV_IN_TURN, tr::CU_MV_SHUFFLED, tr::CU_CUSTOM };
		if (cat == C_MOVES && mtab == 0) {
			// the fighters: Moves from (own, one, two, three), each source's row (the first's the stance and base), the
			// dealing, then what's on, a line a source
			r += "<div class=\"cu-mv\"><div class=\"cu-mvline\"><div class=\"cu-mvn\"></div><div class=\"cu-mvlab\">" + E(tr::CU_MV_FROM) + "</div><div class=\"cu-mvchips\">";
			for (int t = MV_FROM; t < MV_SRC; t++)
				r += "<div " + menu_row(TILE + t, sel, "cu-tab ptab mvchip" + std::string(lm.count == t ? " on" : "") + (guard(cat, t) ? " locked" : "")) + ">" + E(FROM_NAME[t]) + "</div>";
			r += "</div></div>";
			for (int k = 0; k < lm.count; k++) {
				r += "<div class=\"cu-mvline\"><div class=\"cu-mvn\">" + std::to_string(k + 1) + "</div><div class=\"cu-mvlab src\">" + (k == 0 ? E(tr::CU_MV_STANCE) : std::string()) + "</div>";
				r += "<div " + menu_row(TILE + MV_SRC + k, sel, "cu-tab mvval") + "><span class=\"tri back\"></span>" + E(looks::fighter_name(lm.src[size_t(k)])) + "<span class=\"tri\"></span></div></div>";
			}
			if (lm.count >= 2) {
				r += "<div class=\"cu-mvline\"><div class=\"cu-mvn\"></div><div class=\"cu-mvlab\">" + E(tr::CU_MV_DEALT) + "</div>";
				r += "<div " + menu_row(TILE + MV_DEALT, sel, "cu-tab mvval") + "><span class=\"tri back\"></span>" + E(DEALT_NAME[std::min<int>(lm.dealt, 2)]) + "<span class=\"tri\"></span></div></div>";
			}
			r += "<div class=\"cu-mvsum\">";
			for (int k = 0; k < std::max<int>(1, lm.count); k++) r += "<div class=\"cu-mvsline\">" + E(source_words(k)) + "</div>";
			r += "</div></div>";
		}
		else if (cat == C_MOVES) {
			// the groups: a row each, its name and its fighter (Left / Right to another of the chosen), dimmed with nothing
			// to choose
			r += "<div class=\"cu-glist\">";
			for (int g = 0; g < looks::MOVE_GROUPS; g++) {
				const bool dim = !group_dim(g).empty();
				const int k = lm.count >= 2 ? lm.group[size_t(g)] : 0;
				const std::string who = lm.count ? std::to_string(k + 1) + "  " + looks::fighter_name(lm.src[size_t(k)]) : std::string(NAMES[f]);
				r += "<div " + menu_row(TILE + g, sel, "cu-grow" + std::string(dim ? " locked" : "")) + "><div class=\"cu-gname\">" + E(GROUP_NAME[g]) + "</div>";
				r += "<div class=\"cu-gsrc\">" + (dim ? std::string() : "<span class=\"tri back\"></span>") + E(who) + (dim ? std::string() : "<span class=\"tri\"></span>") + "</div></div>";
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
		// the bar under it: what's selected, and where it is in its row (a guarded one: why it can't be worn)
		std::string what, where;
		const looks::Look &l = look();
		if (cat == C_MOVES && sel >= TILE && sel < TILE + TILES && exists(cat, sel - TILE)) {
			const int t = sel - TILE;
			if (mtab == 1) {   // (a group: its fighter, or why there's nothing to choose)
				const std::string dim = group_dim(t);
				const int k = l.count >= 2 ? l.group[size_t(t)] : 0;
				what = E(GROUP_NAME[t]) + " · " + E(l.count ? looks::fighter_name(l.src[size_t(k)]) : NAMES[f]);
				if (!dim.empty()) what += " <span class=\"cu-guard\">" + E(dim) + "</span>";
				where = std::to_string(t + 1) + " / " + std::to_string(looks::MOVE_GROUPS);
			}
			else if (t < MV_SRC) {   // (Moves from: tried on, or on)
				what = E(tr::CU_MV_FROM) + " · " + E(FROM_NAME[t]);
				if (const int g = guard(cat, t)) what += " <span class=\"cu-guard\">" + E(guard_why(cat, t, g)) + "</span>";
				else what += is_on(cat, t) ? " <span class=\"cu-onword\">" + E(tr::CU_ON) + "</span>" : " <span class=\"cu-trying\">" + E(tr::CU_TRYING) + "</span>";
				where = std::to_string(t) + " / 3";
			}
			else if (t < MV_DEALT) {   // (a source: what it gives, in words)
				what = std::to_string(t - MV_SRC + 1) + " · " + E(source_words(t - MV_SRC));
				where = std::to_string(t - MV_SRC + 1) + " / " + std::to_string(l.count);
			}
			else {
				what = E(tr::CU_MV_DEALT) + " · " + E(DEALT_NAME[std::min<int>(l.dealt, 2)]);
				if (l.dealt != looks::DEALT_IN_TURN) what += " <span class=\"cu-trying\">" + E(tr::CU_MV_DEAL_AGAIN) + "</span>";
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
		else if (sel >= TAB && sel < TAB + TABS && is_body(cat))
			what = E(CAT_NAME[cat]) + " · " + E(TAB_NAME[cat == C_LOWER][sel - TAB]);
		else if (sel >= TAB && sel < TAB + 2 && cat == C_MOVES)
			what = E(CAT_NAME[cat]) + " · " + E(sel > TAB ? tr::CU_MV_GROUPS : tr::CU_MV_FIGHTERS);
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
			int set = (l.head != 0) + (l.count != 0) + (l.voice != 0);
			for (uint8_t x : l.part) set += x != 0;
			where = std::to_string(set) + " / " + std::to_string(looks::PARTS + 3);
		}
		r += "<div class=\"cu-info\"><div class=\"cu-what\">" + what + "</div><div class=\"cu-where\">" + where + "</div></div>";
		const tr::text help = sel == TYPE_A || sel == TYPE_B ? tr::CU_HELP_COSTUME
		                      : sel == PROFILE ? tr::CU_HELP_PROFILE
		                      : sel == STAGE ? tr::CU_HELP_STAGE
		                      : sel >= SLOT && sel < OPTIONS ? tr::CU_HELP_SLOT
		                      : sel == OPTIONS ? tr::CU_HELP_OPTIONS
		                      : cat == C_HEAD ? tr::CU_HELP_HEAD
		                      : is_body(cat) ? tr::CU_HELP_PART
		                      : cat == C_COLOURS ? (sel >= TILE && sel < TILE + TILES && (sel - TILE) % ROW == looks::VALUES ? tr::CU_HELP_CUSTOM : tr::CU_HELP_COLOUR)
		                      : cat == C_MOVES ? (mtab == 1 ? tr::CU_HELP_MV_GROUPS : sel >= TILE + MV_SRC && sel < TILE + MV_DEALT ? tr::CU_HELP_MV_SOURCE
		                                         : sel == TILE + MV_DEALT ? tr::CU_HELP_MV_DEALT : tr::CU_HELP_MOVES) : tr::CU_HELP_VOICE;
		r += "<div class=\"cu-foot\"><div class=\"cu-help\">" + E(help) + "</div><div class=\"cu-hints\">";
		if (pad) r += hint("Y", tr::HINT_RANDOM) + hint("X", tr::HINT_REMOVE) + hint("B", tr::HINT_BACK) + hint("A", tr::HINT_PUT_ON);
		else r += hint("R", tr::HINT_RANDOM) + hint("Del", tr::HINT_REMOVE) + hint("Esc", tr::HINT_BACK) + hint("Enter", tr::HINT_PUT_ON);
		r += "</div></div></div>";
		return r;
	};
	sent_fighter = -1;
	show();
	cam_sent = Cam{ -1, -1, -1 };
	cam_last = 0;
	dragging = false;
	held_j = held_l = held_i = held_k = held_u = held_m = false;
	return p;
}

const char *fighter_name(int fighter) { return fighter >= 0 && fighter < looks::FIGHTERS ? NAMES[fighter] : ""; }

} // namespace customise
