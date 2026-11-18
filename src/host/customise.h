// Game > Customize: a screen of its own (VF4 Recomp's customise.h, ported: one family, docs/CUSTOMIZE-FAMILY.md in the
// private repo), the fighter's look on the left (the fighter, the profile and its looks, a category, its list or colour
// chips) and the fighter on the right, live (customise_preview.h, drawn by the host into the box with id "picture").
// assets/ui/customise.rcss lays it out. VF1's looks are parts from the cast (looks.h): head, upper body (torso, arms,
// hands), lower body (hips, legs, feet), colours (skin, hair, top, bottoms, shoes), moves (from one to three fighters,
// each group of moves from one of them) and voice.
#pragma once
#include "menu.h"
#include "looks.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace customise {

struct Host
{
	game_menu &menu;
	looks::Book &book;                                             // (the profiles' looks: the one edited, chosen on the screen)
	std::function<void()> changed;                                // a look changed: saved, and the game's
	std::function<void(int fighter, int costume, const looks::Look &look)> show;   // what the picture's to show
	std::function<int()> status;                                  // the picture: 0 none yet, 1 loading, 2 showing, 3 none to be had
	std::function<void(SDL_Renderer *, const SDL_FRect &)> picture;
	std::function<void(float yaw, float distance, float height)> camera;   // the picture's camera (customise_preview.h)
	// the stage behind the fighter (the game's stage numbers; empty: none to choose), the one shown, and a change to it
	std::vector<int> stages;
	int stage = 0;
	std::function<void(int stage)> stage_changed;
	std::function<std::string(int stage)> stage_name;
	// (the moves' groups (looks.h's 0-12): whether two fighters' (the select's 0-7) moves are the same in one, so a
	// group whose sources are alike shows as nothing to choose; none: never)
	std::function<bool(int a, int b, int group)> group_same;
};

// The screen (a page to push: menu.push(customise::page(host)))
menu_page page(Host &host);

// A fighter's name as the game's own screens print it ("Akira Yuki"), by the select's order (looks.h)
const char *fighter_name(int fighter);

// (tests: the category and tab shown, the fighter, so a screen can be pictured at each)
void test_show(int fighter, int category, int tab);

} // namespace customise
