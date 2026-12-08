// Game > Customize: a screen of its own (VF4 Recomp's customise.h, ported: one family, docs/CUSTOMIZE-FAMILY.md in the
// private repo), the fighter's look on the left (the fighter, the profile and its looks, a category, its list or colour
// chips) and the fighter on the right, live (customise_preview.h, drawn by the host into the box with id "picture").
// assets/ui/customise.rcss lays it out. VF1's looks are parts from the cast (looks.h): head, upper body (torso, arms,
// hands), lower body (hips, legs, feet), colours (skin, hair, top, bottoms, shoes), moves (row by row, each from any
// fighter) and voice.
#pragma once
#include "menu.h"
#include "looks.h"
#include "customise_demo.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace customise {

// The picture's own camera distance (VF4's units, as customise_preview's): nearer than this, the 3D camera stays here
// and the picture's enlarged instead, so a close view keeps the head and the shoes there to be seen; from this far
// there's room over the tallest head for the head views to put every fighter's eyes at one height (VF4 Recomp's 3.6)
inline constexpr float PICTURE_AT = 3.6f;
// The point the preview's camera puts at the box's middle: a fighter's middle, this far over their floor (VF4's units:
// customise_preview.cpp's MIDDLE), and the view's height: 45 degrees, tan 22.5 either side
inline constexpr float MIDDLE = 0.85f, HALF_VIEW = 0.41421356f;

struct Host
{
	game_menu &menu;
	looks::Book &book;                                             // (the profiles' looks: the one edited, chosen on the screen)
	std::function<void()> changed;                                // a look changed: saved, and the game's
	std::function<void(int fighter, int costume, const looks::Look &look)> show;   // what the picture's to show
	std::function<int()> status;                                  // the picture: 0 none yet, 1 loading, 2 showing, 3 none to be had
	std::function<void(SDL_Renderer *, const SDL_FRect &)> picture;
	// the picture's camera (customise_preview.h): nearer than PICTURE_AT the 3D camera stays there and the picture's
	// enlarged PICTURE_AT / distance; height: the point of the picture at the box's middle, 0 its top, 1 its foot
	std::function<void(float yaw, float distance, float height)> camera;
	std::function<float()> shown;    // the part of the picture's height the box shows, unenlarged
	std::function<float()> middle;   // where the fighter's middle (MIDDLE over their floor) is in the picture, 0 its top, 1 its foot
	// the stage behind the fighter (the game's stage numbers; empty: none to choose), the one shown, and a change to it
	std::vector<int> stages;
	int stage = 0;
	std::function<void(int stage)> stage_changed;
	std::function<std::string(int stage)> stage_name;
	// (the moves' rows (looks.h's): whether two fighters' (the select's 0-7) moves are the same in one; a fighter's special
	// commands (their numbers in the game's list) that are throws, or the rest; none: never the same, no inputs shown)
	std::function<bool(int a, int b, int row)> row_same;
	std::function<std::vector<int>(int fighter, bool throws)> specials;
	// (the moves' row the cursor rests on: the picture shows its moves, these inputs given to the fighter shown, over and
	// over (customise_preview.h's demo: 0x40 forward, 0x80 back, 0x20 up, 0x10 down, 1 P, 2 K, 4 G, each for its
	// frames), the other fighter drawn for a throw; none: standing)
	using DemoStep = customise_demo::Step;
	std::function<void(const std::vector<DemoStep> &steps, bool opponent, int prelude, const float *safe)> demo;   // (prelude: the first run's alone; safe: customise_demo.h's SAFE)
	// (one move of a row's list: the other's input held all through, the move number that must come out (checked unseen
	// first); its status: 1 checking, 2 shown, 3 it didn't come out: none shown)
	std::function<void(const std::vector<DemoStep> &steps, bool opponent, int prelude, const float *safe, uint8_t other, unsigned expect)> demo_move;
	std::function<int()> demo_status;
	// (the restart the looks need (main.cpp's: the game's Random fighter machinery on for the first look worn, off when
	// the last's taken off), due: restart_due's; a quiet line under the info bar while one is, not the toast)
	std::function<int()> restart_due;
};

// The looks' restart: 0 none due, 1 to put them on as the menu closes, 2 to take them off as it closes, 3 and 4 the
// same once the game's back at its title (in a game). Its words (the toast's), and the toast to show for a change:
// once as one becomes due or a different one does (on / off, now / later), none for the changes after (`said`: the
// one last said, kept by the caller); empty: no toast
std::string restart_words(int due);
// (a share code's parts this build refuses, `n` of them left out: what the toast says)
std::string left_out(int n);
std::string restart_toast(int &said, int due);

// The screen (a page to push: menu.push(customise::page(host)))
menu_page page(Host &host);

// A fighter's name as the game's own screens print it ("Akira Yuki"), by the select's order (looks.h)
const char *fighter_name(int fighter);

// (tests: the category and tab shown, the fighter, so a screen can be pictured at each)
void test_show(int fighter, int category, int tab);
// (tests: a clipboard of the screen's own, set and read: Ctrl+C / Ctrl+V and Options' Copy / Paste use it)
void test_clipboard(const std::string &text);
std::string test_clipboard();
// (tests: the moves row whose list is open (A on the row), -1 the rows)
int test_list();
// Tests: the Moves slot whose picker is open (customise_slots.inc's), -1 none
int test_picking();
// Tests: the Moves slots (how many, each one's row) and the one selected
int test_slots();
int test_slot_row(int slot);
int test_slot_line();

} // namespace customise
