// previewtest: Game > Customize's preview (src/host/customise_preview.h) on its own, headless: the hidden board booted,
// looks asked for one after another as the screen asks for them, each one's first picture written and how long it
// took to show (from the ask to that picture), the camera turned round one; and the player's own board never there.
//   previewtest <regions dir> <out dir> [code ...]   (looks' share codes: each shown in turn; default a few)
#include "../src/host/customise_preview.h"
#include "../src/host/regions.h"
#include "../src/host/png.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: previewtest regions outdir [code ...]\n"); return 2; }
	const std::string out = argv[2];
	std::vector<std::string> codes;
	for (int i = 3; i < argc; i++) codes.push_back(argv[i]);
	customise_preview::Preview pv;
	if (const char *s = getenv("VF_SCALE")) pv.scale = atoi(s);
	const auto t0 = std::chrono::steady_clock::now();
	pv.open(load_regions(argv[1]));
	if (const char *a = getenv("VF_ACROSS")) pv.across(float(atof(a)));   // (the fighter where the screen's box puts them: 0.5)
	auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
	auto wait_for = [&](uint64_t gen, std::vector<uint32_t> &px, int &w, int &h) {
		for (int i = 0; i < 6000; i++) {
			if (pv.first_picture_of(gen, px, w, h)) return true;
			if (pv.state() == customise_preview::Preview::State::failed) return false;
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		return false;
	};
	struct Ask { int fighter, costume; looks::Look look; std::string name; };
	std::vector<Ask> asks;
	if (codes.empty()) {
		looks::Look mix;   // (Lau: Pai's head, Wolf's arms, Jeffry's hips, Jacky's legs, Akira's feet, Pai's moves, colours)
		mix.head = 3; mix.part[looks::P_UPPER_ARMS] = mix.part[looks::P_FOREARMS] = 7; mix.part[looks::P_HANDS] = 11;
		mix.part[looks::P_HIPS] = 9; mix.part[looks::P_THIGHS] = mix.part[looks::P_SHINS] = 15; mix.part[looks::P_FEET] = 1;
		mix.moves = 2; mix.voice = 7; mix.colour = { 0, 9, 8, 14, 12 };
		asks.push_back({ 2, 0, looks::Look{}, "lau" });
		asks.push_back({ 2, 0, mix, "lau_mixed" });
		looks::Look head = mix; head.head = 15;   // (Jacky's head instead: only the head changed)
		asks.push_back({ 2, 0, head, "lau_head" });
		looks::Look col = head; col.colour = { 3, 12, 1, 9, 14 };   // (only the colours changed)
		asks.push_back({ 2, 0, col, "lau_colours" });
		asks.push_back({ 1, 1, looks::Look{}, "pai_b" });
		looks::Look dural; dural.head = 23; dural.part[looks::P_TORSO] = 5;
		asks.push_back({ 6, 0, dural, "sarah_dural_head" });
	} else
		for (const std::string &c : codes) {
			int f = 0; looks::Look l;
			if (!looks::read_code(c, f, l)) { fprintf(stderr, "previewtest: not a code: %s\n", c.c_str()); return 2; }
			asks.push_back({ f, 0, l, c });
		}
	std::vector<uint32_t> px;
	int w = 0, h = 0, fails = 0;
	double total = 0;
	int n = 0;
	for (const Ask &a : asks) {
		const double at = ms();
		const uint64_t gen = pv.want(a.fighter, a.costume, a.look);
		if (!wait_for(gen, px, w, h)) { fprintf(stderr, "previewtest: %s never showed\n", a.name.c_str()); fails++; continue; }
		write_png((out + "/" + a.name + ".png").c_str(), px.data(), w, h);
		printf("%-18s shown %.0f ms after it was asked for (%d frames run; the board's own count %.0f ms), %d x %d%s\n", a.name.c_str(), ms() - at,
		       pv.last_change_frames(), pv.last_change_ms(), w, h, n ? "" : " (the first: the boot's too)");
		if (n++) total += pv.last_change_ms();
	}
	if (n > 1) printf("a change: %.0f ms on average (after the first)\n", total / (n - 1));
	// the camera round the last one: yaw 0 (beside), 90 (in front), 180, 270, near (1.0) and far (4.2)
	struct View { float yaw, dist; const char *name; };
	for (const View &v : { View{ 0, 2.8f, "cam_000" }, View{ 90, 2.8f, "cam_090" }, View{ 180, 2.8f, "cam_180" }, View{ 270, 2.8f, "cam_270" }, View{ 135, 1.6f, "cam_near" }, View{ 135, 4.2f, "cam_far" } }) {
		pv.camera(v.yaw, v.dist, 0);
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
		uint64_t seq = 0;
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		if (pv.picture(px, w, h, seq)) write_png((out + "/" + v.name + ".png").c_str(), px.data(), w, h);
	}
	printf("booted and shown %zu looks in %.1f s; %d failed\n", asks.size(), ms() / 1000, fails);
	return fails ? 1 : 0;
}
