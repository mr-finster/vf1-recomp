// Game > Customize's preview (VF4 Recomp's vf4_preview.h, for VF1): a second board of the game, run unseen on a thread
// of its own (the interpreter: the native code is the player's board's), taken to a versus fight's first round with the
// fighter, costume and look being customised, both players standing in their stance, and drawn over and over through
// a camera of its own round that fighter, the other fighter and its shadow not drawn, the HUD off. Every change loads a
// save made at the select and picks again: the look made at the pick through the game's own way (Random fighter's
// state path: model1::set_custom_looks, the pick, random_fighter_apply), the round then held at its start (its clock
// kept from running: no one moves). The player's own board is never touched; this one is only ever looked at.
#pragma once
#include "looks.h"
#include "../machine/model1.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace customise_preview {

class Preview
{
public:
	Preview();
	~Preview();
	// Starts the board (from the ROM's regions, its own copy) on the preview's own thread and returns at once: state()
	// booting meanwhile (a few seconds), failed if it can't be had
	void open(model1::regions regions);
	// What to show (the select's fighter 0-7, costume 0 A / 1 B, the look): returns the request's number
	uint64_t want(int fighter, int costume, const looks::Look &look);
	// The stage behind them (0-7: the fight's own numbers, NEXT_STAGE's); a change loads and picks again
	uint64_t stage(int number);
	// The camera, round the fighter: yaw in degrees (0 from their right side, 90 from in front, 180 their left, VF4's
	// mirrored, as VF1's fighters stand: 135, VF4's first view, their face and chest three-quarters from the front; the
	// other fighter left out of the picture), distance (2.8 shows them whole; VF4's units, scaled to VF1's), height
	// (unused: the host's)
	void camera(float yaw, float distance, float height);
	// Where in the picture the fighter stands, their whole body's middle: across, -1 the left edge, 0 the middle, 1 the
	// right; down, -1 the top, 1 the bottom (the camera moved with them, as a lens is shifted: the picture's still full,
	// the fighter seen from the same angle; Customize's screen puts them in its picture box, beside its panel)
	// (half_w, half_h: the picture's box, half its width and height in the same measure: a demonstration framed inside it)
	void across(float x, float down = 0, float half_w = 0, float half_h = 0);
	// The picture's shape (the window's, 4:3 to 21:9): a change draws the next picture so
	void shape(float aspect);
	// The picture drawn as the match is (Display's settings): its render scale (the host's, for the picture's size on the
	// screen: as many of its pixels to a pixel shown as the match's), antialiasing (aa > 1: drawn aa times larger and
	// averaged down; Low: the edges smoothed), the background's filter and the shadows. A change: the next picture so
	void quality(int scale, int aa, bool edge_aa, bool sky_filter, bool arcade_shadows);
	// The part of the picture drawn: the picture enlarged `zoom` times (1 or more), the point of it (u across, v down:
	// 0 its left and top, 1 its right and foot) put at its middle. Only that part is drawn, at the picture's own size:
	// a close view as sharp as a whole one, whatever the enlargement (VF3's preview's view; model1's
	// set_free_cam_crop). The camera, across() and a demonstration's framing are the whole picture's. A change: the
	// next picture so. 1: the whole picture
	void view(float zoom, float u, float v);
	// Display > Smooth motion: the pictures between the game's 3D lists (30 a second) drawn too, as the match's
	void smooth(bool on);
	int drawn_scale() const;   // (the render scale the last picture was drawn at, its antialiasing's included)
	// What a picture takes on this machine at drawn_scale(), in ms (the board's frame, its drawing, the picture taken;
	// eased over the last few): 0 till a few are drawn so. Read drawn_scale() first, then this: the two then agree
	double picture_ms() const;
	// (tests: the fighter shown not drawn, their shadow still, to find where they were, comparing two pictures)
	void hide_both(bool on);
	// A demonstration, over and over: the fighter shown let go from the round's start and given these inputs (each held
	// for its frames: 0x40 forward, 0x80 back, 0x20 up, 0x10 down, 1 P, 2 K, 4 G; the picture's side turned for player
	// 2's), then a moment's rest, then the start again; `opponent`: the other fighter drawn meanwhile (a throw's); the
	// first `prelude` frames of it shown only the first time (a throw's walk in: each run after starts close). The camera
	// follows the fighter (a throw's, the two), as near as keeps everything the demonstration does in the picture's box:
	// shown at once, framed by `safe` (the row's box, customise_demo.h's SAFE: VF4's units, the fighter's frame), then
	// eased to the look's own as its first run measures it. None: the round held at its start, as ever
	// One move of a row's list (Customize's every move): `other` the other's input held all through (0x10: crouching),
	// `expect` the move number the fighter shown must come out with: its first run played unseen first, and shown only if
	// that move came out (demo_status: 1 checking, 2 shown, 3 it didn't: none shown, the round held at its start)
	struct Step { uint8_t in; int frames; };
	void demo(const std::vector<Step> &steps, bool opponent, int prelude = 0, const float *safe = nullptr, uint8_t other = 0, unsigned expect = 0);
	int demo_status() const;
	// (tests: the demonstration's measured box, VF4's units in the fighter's frame (lo forward, up, right, hi ...): false
	// till its first run's done; run unpaced, as fast as it goes)
	bool demo_measured(float out[6]);
	void unpaced(bool on);
	// (a recording, VF_RECORD: a picture each tick() of the host's, the host's pictures a recording's own time, not the
	// clock's)
	void lockstep(bool on);
	void tick();
	uint64_t latest_seq() const;   // (the newest picture's number, picture()'s seq)
	// The newest picture, if newer than `seq` (which it updates): 0x00RRGGBB; `zoom`: the enlargement it was drawn at
	// (view()'s: 1 the whole picture). Handed over, not copied: `px` takes the picture's buffer and its own goes back
	// to the preview for a picture to come, so each picture's given once (false till the next, whatever `seq`)
	bool picture(std::vector<uint32_t> &px, int &w, int &h, uint64_t &seq, float *zoom = nullptr);
	// Held, it stops between pictures (the screen closed)
	void hold(bool on);
	// The first picture of request `gen` (the same moment of the loop for every change), for comparing two looks and
	// timing a change: false till it's made
	bool first_picture_of(uint64_t gen, std::vector<uint32_t> &px, int &w, int &h);
	enum class State { off, booting, loading, showing, failed };
	State state() const { return state_.load(); }
	// (tests: how long the last change took, from want to its first picture, and the frames it ran unseen)
	double last_change_ms() const;
	int last_change_frames() const;
	int scale = 2;              // (drawing resolution, set before open)
	float aspect = 16.0f / 9;   // (the picture's shape, the window's; set before open)

private:
	struct Impl;
	std::unique_ptr<Impl> d;
	std::atomic<State> state_{ State::off };
};

} // namespace customise_preview
