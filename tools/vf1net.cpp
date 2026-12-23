// vf1net: VF1 netplay, two boards in one process: a host and a guest, each with its own netplay session (src/net),
// talking through a simulated network (latency, jitter, loss), each playing its own side of the inputs. The host's
// board runs the native code made at start-up, its coroutine's stack in its save states; the guest's the
// interpreter (the recompiled code is one board's to a process): so it's also a check that the two agree. The
// sessions compare their states every 30 frames as netplay does (a desync ends the run); at the end a third board
// (the interpreter) runs the same inputs straight through, and both players' boards must have been in its state at
// every checkpoint. Reports the rollbacks and what a frame cost each side. VF3's vf3net, for VF1.
//   vf1net [regions dir] [--random SEED] [--frames N] [--latency MS] [--jitter MS] [--loss PERCENT] [--delay D]
//          [--interp] [--soft] [--map FILE] [--p1 F] [--p2 F] [--no-random h|g|hg] [--hashes FILE] [--wear CODE]
// --no-random: that side (host, guest) in a Rooms 2 room with Random fighters off (Adapter::no_random): a fighter in
// either player's word refused at the start, both sessions ended, nothing played
// --p1 / --p2 take Game > Customize's looks too ("C" + tag + code: vf1_netplay.h's look_form), the host's in its
// welcome (the blob its release form, as the game's): each VS screen's fighters printed, a look's when it's worn.
// --wear CODE: that look worn offline on both players' boards (Random fighter's machinery on) before the match,
// sending nothing: the match must be a release's (compat's matches' hashes with it)
// --hashes FILE: the straight board's state hash every 30 frames ("frame hash", hex): a release's file against the
// last online release's says whether the two play each other (docs: the online version); the same every run
// --vs-rounds N: the host's own Rounds to win (vs player), set before the match, as the menu does (the match plays the
// blob's). --blob-out FILE: the host's start blob written to FILE; --blob-in FILE: the match started from FILE's blob
// instead of this build's (a cross-version test: another build's host, this build's guest and straight board)
// --watchers N: N more boards watching the match (src/net/watch.h), as the game's watchers do (the interpreter: the
// native code is one board's to a process): the host's uploads ten times a second to a stand-in for the lobby
// (--watch-ms each way), its start the game's (vf1net::watch_blob: the session's blob and the guest's fighter), each
// watcher asking it for the frames and running them a few frames behind; the first from the start, the others joining at
// --watch-late F (catching up from the start, unseen). Each watcher's fighters must be the players', its board the
// straight run's at every checkpoint, its own checks of the players' hashes all good; the players' rollbacks and waits
// are printed as ever, to be compared with a run without watchers.
// --watch-snap: the late watchers come in from the host's snapshot (watch.h's Snapper: the host's native state, its
// stack left out, taken by a watcher's interpreter), asked for a little before they come, as the lobby asks when one
// does; its sound bytes (the host's frames before it) checked against the straight run's. --snap-out DIR: the last
// snapshot, the match's start (the watchers') and both players' inputs written to DIR (snap.bin, blob.bin,
// inputs.bin); --replay DIR: none of the above, but a watcher in this process, on the native code as the game runs,
// loading DIR's snapshot as the game does (the interpreter from there) and running the inputs after it, its state hash
// every 30 frames to --hashes: another process's run against the first's --hashes from the snapshot's frame on.
#include "../src/host/regions.h"
#include "../src/host/vf1_netplay.h"
#include "../src/host/looks.h"
#include "../src/host/looks_model.h"
#include "../src/rt/native.h"
#include "../src/net/session.h"
#include "../src/net/watch.h"
#include "watch_pace.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

// --pace old|new (with --replay): a watcher come late timed as the game runs one (watch_pace.h), --behind S seconds
// behind the match as it comes (from the snapshot's frame; --from-start: from the match's start, no snapshot), for
// --cap S seconds at most
const char *g_pace = nullptr;
double g_behind = 60, g_cap = 120;
bool g_from_start = false;

using Clock = std::chrono::steady_clock;

struct Ports { uint8_t in0 = 0, in1 = 0, in2 = 0; };   // (active high)

// Two random players: the stick and buttons held for a few frames at a time, Start pressed now and then
struct Random
{
	std::mt19937 rng;
	uint8_t held[2] = {};
	int left[2] = {};
	explicit Random(uint32_t seed) : rng(seed) {}
	Ports next(uint64_t f)
	{
		Ports p;
		for (int k = 0; k < 2; k++) {
			if (left[k]-- <= 0) {
				const uint32_t r = rng();
				static const uint8_t STICK[9] = { 0, 0x10, 0x20, 0x40, 0x80, 0x50, 0x90, 0x60, 0xa0 };
				held[k] = uint8_t(STICK[r % 9] | ((r >> 4) & 7));
				left[k] = 2 + int((r >> 8) % 18);
			}
			const bool start = (f + uint64_t(k) * 90) % 400 < 6;
			if (k == 0) { p.in1 = held[0]; if (start) p.in0 |= 0x10; }
			else { p.in2 = held[1]; if (start) p.in0 |= 0x20; }
		}
		return p;
	}
};

struct Board
{
	std::unique_ptr<model1> m;
	std::unique_ptr<vf1net::Adapter> adapter;
	// native: the native code (made once, by the first board that asks)
	bool open(const std::string &dir, bool native, const std::string &map_path, std::string &error)
	{
		m = std::make_unique<model1>(load_regions(dir));
		m->set_drawing(false);
		if (native) {
			m->hide_free_play_text();   // (before the code is made from the ROM)
			rec::attach(m->cpu());
			rec::hints map;
			if (!map.read(map_path)) { error = "no address map " + map_path; return false; }
			std::vector<uint8_t> mem = m->maincpu_rom();
			mem.resize(0x2000000);
			if (!rec::build_native(mem, map)) { error = "the native recompile failed"; return false; }
			m->run_cpu = [](int n) { rec::run(n); };
		}
		adapter = std::make_unique<vf1net::Adapter>(*m, native);
		if (native)   // (the match's patches: the native code made again, as the game does)
			adapter->program_changed = [this, map_path] {
				rec::hints map;
				std::vector<uint8_t> mem = m->maincpu_rom();
				mem.resize(0x2000000);
				if (!map.read(map_path) || !rec::build_native(mem, map)) fprintf(stderr, "vf1net: the native recompile failed\n");
			};
		return true;
	}
};

struct Timing
{
	double total = 0, worst = 0;
	uint64_t n = 0;
	void add(double ms) { total += ms; worst = std::max(worst, ms); n++; }
};

// A player's input word from a frame's ports (active high)
uint16_t word(const Ports &p, int player) { return vf1net::pack(uint8_t(~p.in0), uint8_t(~(player ? p.in2 : p.in1)), player); }

bool read_file(const std::string &path, std::vector<uint8_t> &out)
{
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	out.clear();
	for (int ch; (ch = fgetc(f)) != EOF;) out.push_back(uint8_t(ch));
	fclose(f);
	return true;
}

bool write_file(const std::string &path, const std::vector<uint8_t> &v)
{
	FILE *f = fopen(path.c_str(), "wb");
	if (!f) return false;
	const bool ok = fwrite(v.data(), 1, v.size(), f) == v.size();
	return fclose(f) == 0 && ok;
}

// (a snapshot's extra, VF1's: the host's frames' sound bytes before it, each frame's)
bool tail_frames(const std::vector<uint8_t> &x, uint32_t &first, std::vector<std::vector<uint8_t>> &out)
{
	if (x.size() < 12) return false;
	auto u32 = [&](size_t at) { return uint32_t(x[at]) | uint32_t(x[at + 1]) << 8 | uint32_t(x[at + 2]) << 16 | uint32_t(x[at + 3]) << 24; };
	if (u32(0) != vf1net::TAIL_MAGIC) return false;
	first = u32(4);
	const uint32_t n = u32(8);
	size_t at = 12;
	out.clear();
	for (uint32_t i = 0; i < n; i++) {
		if (x.size() - at < 2) return false;
		const size_t len = x[at] | size_t(x[at + 1]) << 8;
		at += 2;
		if (x.size() - at < len) return false;
		out.emplace_back(x.begin() + ptrdiff_t(at), x.begin() + ptrdiff_t(at + len));
		at += len;
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	std::string dir = "build/vf", map_path = "assets/vf_map.txt", p1, p2, no_random;
	long frames = 3000;
	uint32_t seed = 1;
	vfnet::SimWire::Params p{ 40, 8, 0 };
	int delay = 2;
	bool interp = false, soft = false, names_host = false;
	std::string wear;   // (--wear CODE: Game > Customize's look on both players' own boards, as offline, before the match)
	int vs_rounds = 0, watchers = 0;
	long watch_late = 1500;
	double watch_ms = 60;
	const char *blob_out = nullptr, *blob_in = nullptr, *snap_out = nullptr, *replay_dir = nullptr;
	bool watch_snap = false;
	const char *hashes_path = nullptr;   // soft: each side's clock a little slower while ahead, as the game's
	const char *usage = "usage: vf1net [regions dir] [--random SEED] [--frames N] [--latency MS] [--jitter MS] [--loss PERCENT] [--delay D] [--interp] [--soft] [--map FILE] [--p1 F] [--p2 F] [--watchers N] [--watch-late F] [--watch-ms MS]\n";
	for (int i = 1; i < argc; i++) {
		std::string a = argv[i];
		if (a == "--frames" && i + 1 < argc) frames = strtol(argv[++i], nullptr, 10);
		else if (a == "--map" && i + 1 < argc) map_path = argv[++i];
		else if (a == "--p1" && i + 1 < argc) p1 = argv[++i];   // (each player's fighter, as the handshake has it: R, S<seed>, X<k>)
		else if (a == "--p2" && i + 1 < argc) p2 = argv[++i];
		else if (a == "--no-random" && i + 1 < argc) no_random = argv[++i];   // (h, g or hg: that side's adapter in a Rooms 2 room with Random fighters off)
		else if (a == "--hashes" && i + 1 < argc) hashes_path = argv[++i];
		else if (a == "--vs-rounds" && i + 1 < argc) vs_rounds = atoi(argv[++i]);
		else if (a == "--blob-out" && i + 1 < argc) blob_out = argv[++i];
		else if (a == "--blob-in" && i + 1 < argc) blob_in = argv[++i];
		else if (a == "--watchers" && i + 1 < argc) watchers = std::clamp(atoi(argv[++i]), 0, 4);
		else if (a == "--watch-late" && i + 1 < argc) watch_late = strtol(argv[++i], nullptr, 10);
		else if (a == "--watch-ms" && i + 1 < argc) watch_ms = atof(argv[++i]);
		else if (a == "--watch-snap") watch_snap = true;
		else if (a == "--snap-out" && i + 1 < argc) snap_out = argv[++i];
		else if (a == "--replay" && i + 1 < argc) replay_dir = argv[++i];
		else if (a == "--pace" && i + 1 < argc) g_pace = argv[++i];
		else if (a == "--behind" && i + 1 < argc) g_behind = atof(argv[++i]);
		else if (a == "--cap" && i + 1 < argc) g_cap = atof(argv[++i]);
		else if (a == "--from-start") g_from_start = true;
		else if (a == "--names-host") names_host = true;
		else if (a == "--wear" && i + 1 < argc) wear = argv[++i];   // (the host has looked up the seeds' names before: Random fighter's history on one side only)
		else if (a == "--random" && i + 1 < argc) seed = uint32_t(strtoul(argv[++i], nullptr, 10));
		else if (a == "--latency" && i + 1 < argc) p.latency_ms = atof(argv[++i]);
		else if (a == "--jitter" && i + 1 < argc) p.jitter_ms = atof(argv[++i]);
		else if (a == "--loss" && i + 1 < argc) p.loss = atof(argv[++i]) / 100;
		else if (a == "--delay" && i + 1 < argc) delay = atoi(argv[++i]);
		else if (a == "--interp") interp = true;
		else if (a == "--soft") soft = true;
		else if (a[0] != '-') dir = a;
		else { fprintf(stderr, "vf1net: unknown argument %s\n%s", a.c_str(), usage); return 2; }
	}

	std::string error;
	if (replay_dir) {   // (a watcher in a process of its own, from another's snapshot, through the game's own way)
		namespace vw = vfnet::watch;
		const std::string rd = replay_dir;
		std::vector<uint8_t> blob, snap_bytes, in_bytes;
		if (!read_file(rd + "/blob.bin", blob) || !read_file(rd + "/snap.bin", snap_bytes) || !read_file(rd + "/inputs.bin", in_bytes)) { fprintf(stderr, "vf1net: --replay: %s/blob.bin, snap.bin, inputs.bin\n", rd.c_str()); return 1; }
		vw::Snap sn;
		const auto d0 = Clock::now();
		if (!vw::decode_snap(snap_bytes, sn)) { fprintf(stderr, "vf1net: --replay: the snapshot can't be read\n"); return 1; }
		const double decode_ms = std::chrono::duration<double, std::milli>(Clock::now() - d0).count();
		Board W;
		if (!W.open(dir, !interp, map_path, error)) { fprintf(stderr, "vf1net: %s\n", error.c_str()); return 1; }
		W.adapter->watching = true;
		W.adapter->checkpoint_every = 30;
		bool interpreted = false;
		W.adapter->interpret = [&] { rec::detach(W.m->cpu()); W.m->run_cpu = nullptr; interpreted = true; };   // (as the game does: main.cpp)
		std::vector<uint8_t> unheard;
		W.adapter->sound_unheard = [&](const std::vector<uint8_t> &b) { unheard.insert(unheard.end(), b.begin(), b.end()); };
		vw::Spectator sp(*W.adapter, vw::Spectator::Config{});
		vw::Start st;
		st.match = sn.match;
		st.meta.game = "vf1";
		st.blob = blob;
		const auto b0 = Clock::now();
		if (!sp.start(st)) { fprintf(stderr, "vf1net: --replay: the start didn't start\n"); return 1; }
		const double begin_ms = std::chrono::duration<double, std::milli>(Clock::now() - b0).count();
		if (g_pace) {   // (timed as the game runs a late watcher: from the match's start, or from the snapshot)
			const uint32_t total_in = uint32_t(in_bytes.size() / 4);
			std::vector<uint16_t> pin(size_t(total_in) * 2);
			memcpy(pin.data(), in_bytes.data(), size_t(total_in) * 4);
			const bool old_way = std::string(g_pace) == "old";
			double snap_ms = 0;
			uint32_t from = 0;
			if (!g_from_start) {
				const auto l1 = Clock::now();
				if (!sp.snapshot(sn)) { fprintf(stderr, "--pace: the snapshot wasn't taken: %s\n", sp.why.c_str()); return 1; }
				snap_ms = std::chrono::duration<double, std::milli>(Clock::now() - l1).count();
				from = sn.frame;
			}
			const watch_pace::Result r = watch_pace::run(sp, pin, from + uint32_t(g_behind * 57.524160), sn.match, old_way, g_cap);
			char what[200];
			snprintf(what, sizeof what, "%s, %s (its start %.1f s before; the snapshot read in %.0f ms, loaded and checked in %.0f ms)", old_way ? "the old way" : "the new way",
			         g_from_start ? "from the match's start" : "from the snapshot", begin_ms / 1000, g_from_start ? 0.0 : decode_ms, snap_ms);
			watch_pace::say(what, r, g_behind);
			return 0;
		}
		const auto l0 = Clock::now();
		if (!sp.snapshot(sn)) { fprintf(stderr, "vf1net: --replay: the snapshot wasn't taken: %s\n", sp.why.c_str()); return 1; }
		const double load_ms = std::chrono::duration<double, std::milli>(Clock::now() - l0).count();
		const uint32_t total = uint32_t(in_bytes.size() / 4);
		std::vector<uint16_t> in(size_t(total) * 2);
		memcpy(in.data(), in_bytes.data(), size_t(total) * 4);
		sp.on_catch_up = [&](bool on) { W.adapter->mute = on; };
		double t = 1000;
		const auto r0 = Clock::now();
		while (sp.frame() < total && sp.state() != vw::Spectator::State::out_of_step && sp.state() != vw::Spectator::State::failed) {
			if (sp.want(t) == "frames") {
				sp.asked(t);
				vw::Reply r;
				r.match = sn.match;
				r.state = 2;
				r.total = total;
				r.frames.first = sp.ask_from();
				const uint32_t nn = std::min<uint32_t>(total - r.frames.first, vw::MAX_REPLY);
				r.frames.in.assign(in.begin() + ptrdiff_t(r.frames.first) * 2, in.begin() + ptrdiff_t(r.frames.first + nn) * 2);
				sp.reply(r, t);
				sp.answered(t);
			}
			sp.run(t);
			t += 1;
		}
		const double run_ms = std::chrono::duration<double, std::milli>(Clock::now() - r0).count();
		uint32_t tf = 0;
		std::vector<std::vector<uint8_t>> tfr;
		size_t tb = 0;
		const bool tail = tail_frames(sn.extra, tf, tfr);
		for (const auto &x : tfr) tb += x.size();
		printf("replay: the snapshot at frame %u (%zu bytes packed, %zu its state, %zu its extra: %zu frames' sound bytes, %zu of them), read in %.0f ms; the match's start %.0f ms, "
		       "the snapshot loaded and checked in %.0f ms (%s); %u frames after it in %.0f ms (%.2f ms a frame); the sound board given %zu bytes unheard\n",
		       sn.frame, snap_bytes.size(), sn.state.size(), sn.extra.size(), tfr.size(), tb, decode_ms, begin_ms, load_ms, interpreted ? "the interpreter from there" : "on the interpreter already",
		       sp.frame() - sn.frame, run_ms, run_ms / std::max(1u, sp.frame() - sn.frame), unheard.size());
		if (sp.state() == vw::Spectator::State::out_of_step) { printf("replay: FAILED: %s\n", sp.why.c_str()); return 1; }
		if (!tail || unheard.size() < tb) { printf("replay: FAILED: the snapshot's sound bytes didn't reach the sound board\n"); return 1; }
		if (hashes_path) {
			FILE *hf = fopen(hashes_path, "w");
			if (!hf) return 1;
			for (auto &[f, h] : W.adapter->checkpoints) fprintf(hf, "%u %016llx\n", f, (unsigned long long)h);
			fclose(hf);
		}
		return 0;
	}
	auto pa = std::make_unique<Board>(), pb = std::make_unique<Board>();
	Board &A = *pa, &B = *pb;
	if (!A.open(dir, !interp, map_path, error) || !B.open(dir, false, map_path, error)) { fprintf(stderr, "vf1net: %s\n", error.c_str()); return 1; }

	// the inputs for every frame (each side plays its own player's)
	std::vector<Ports> real;
	Random rnd(seed);
	for (long f = 0; f < frames + 200; f++) real.push_back(rnd.next(uint64_t(f)));

	// (the host's NVRAM: a fresh board's, as on a first run)
	if (names_host) A.m->random_fighter_names();
	if (!wear.empty()) {   // (the players' boards as Game > Customize leaves them offline: the machinery on, the look worn by both)
		int f = -1;
		looks::Look l;
		if (!looks::read_code(wear, f, l)) { fprintf(stderr, "vf1net: --wear: not a look's code: %s\n", wear.c_str()); return 2; }
		std::array<looks::Look, looks::FIGHTERS> worn{};
		worn[size_t(f)] = l;
		for (Board *b : { &A, &B }) {
			b->m->set_strands_moved(true);
			b->m->set_random_fighter(true, true, false);
			for (int pl = 0; pl < 2; pl++) b->m->set_custom_looks(pl, looks::to_model(worn));
		}
		printf("both players' boards wear %s's look %s offline (Random fighter's machinery on)\n", looks::fighter_name(f), wear.c_str());
	}
	A.adapter->hosting = true;
	A.adapter->own_extra = p1;
	B.adapter->own_extra = p2;
	A.adapter->no_random = no_random.find('h') != std::string::npos;
	B.adapter->no_random = no_random.find('g') != std::string::npos;
	if (vs_rounds) {   // (the host's settings as its own game wrote them, then the round count changed, as the menu does)
		if (!A.adapter->begin(vf1net::start_blob(*A.m, vf1net::release_form(p1), 1))) { fprintf(stderr, "vf1net: the host's board didn't start\n"); return 1; }
		A.m->set_assignment(model1::game_assignment::match_vs, vs_rounds);
		printf("the host's Rounds to win (vs player): %d\n", A.m->assignment(model1::game_assignment::match_vs));
	}
	std::vector<uint8_t> blob = vf1net::start_blob(*A.m, vf1net::release_form(p1), seed * 2654435761u + 1);   // (as host_blob: a look's form never in it)
	if (blob_in) {
		FILE *f = fopen(blob_in, "rb");
		if (!f) { fprintf(stderr, "vf1net: can't read %s\n", blob_in); return 1; }
		blob.clear();
		for (int ch; (ch = fgetc(f)) != EOF;) blob.push_back(uint8_t(ch));
		fclose(f);
		printf("the start blob from %s (%zu bytes)\n", blob_in, blob.size());
	}
	if (blob_out) {
		FILE *f = fopen(blob_out, "wb");
		if (!f || fwrite(blob.data(), 1, blob.size(), f) != blob.size()) { fprintf(stderr, "vf1net: can't write %s\n", blob_out); return 1; }
		fclose(f);
	}
	if (const size_t at = 4 + A.m->nvram().size() + 2; blob.size() > at + 1)   // (the assignments after the backup RAM: match_vs the second)
		printf("the blob's Rounds to win (vs player): %d\n", int(int16_t(blob[at] | blob[at + 1] << 8)));
	const uint64_t content = vf1net::content_hash(*A.m);
	if (content != vf1net::content_hash(*B.m)) { fprintf(stderr, "vf1net: the two boards' ROM hashes differ\n"); return 1; }

	vfnet::SimWire wire(p, p, 7);
	vfnet::Config cfg;
	cfg.delay = delay;
	cfg.soft_sync = soft;
	cfg.handshake_ms = 300000;   // (both boots run here one after the other, on the one clock)
	const vfnet::Identity ia{ "vf1", "test", content, "HOST", p1 }, ib{ "vf1", "test", content, "GUEST", p2 };
	A.adapter->checkpoint_every = B.adapter->checkpoint_every = 300;
	A.adapter->keep_states = B.adapter->keep_states = true;
	std::vector<uint8_t> sound[2];   // (the bytes each side sent its sound board)
	// VF1NET_MIDI=dir: the bytes each board's sound board was sent, as they went (host.mid, guest.mid, straight.mid: records
	// of the live frame then (the frame the side's next step runs; the straight run's own), the frame running, their
	// length and the bytes, u32 u32 u32 then the bytes): tools/midicmp.py compares them
	const char *midi_dir = getenv("VF1NET_MIDI");
	FILE *midi_f[3] = {};
	uint32_t midi_live[3] = {};
	if (midi_dir) {
		std::filesystem::create_directories(midi_dir);
		const char *names[3] = { "host.mid", "guest.mid", "straight.mid" };
		for (int i = 0; i < 3; i++) midi_f[i] = fopen((std::string(midi_dir) + "/" + names[i]).c_str(), "wb");
	}
	auto midi_log = [&](int i, uint32_t made, const std::vector<uint8_t> &b) {
		if (!midi_f[i] || b.empty()) return;
		const uint32_t h[3] = { midi_live[i], made, uint32_t(b.size()) };
		fwrite(h, 4, 3, midi_f[i]);
		fwrite(b.data(), 1, b.size(), midi_f[i]);
	};
	A.adapter->sound_out = [&](const std::vector<uint8_t> &b) { sound[0].insert(sound[0].end(), b.begin(), b.end()); midi_log(0, A.adapter->frame_now(), b); };
	B.adapter->sound_out = [&](const std::vector<uint8_t> &b) { sound[1].insert(sound[1].end(), b.begin(), b.end()); midi_log(1, B.adapter->frame_now(), b); };
	vfnet::Session sa(wire.a(), *A.adapter, ia, cfg, true, blob);
	vfnet::Session sb(wire.b(), *B.adapter, ib, cfg, false);
	// (each side's frames run for good as the game has them: the other player's inputs come so far)
	A.adapter->known = [&] { return uint32_t(sa.inputs(1).size()); };
	B.adapter->known = [&] { return uint32_t(sb.inputs(0).size()); };

	// watching: the host's feed (the same whether anyone watches), a stand-in lobby, the watchers' boards
	namespace vw = vfnet::watch;
	vw::Feed feed;
	bool feed_on = false;
	struct Lobby { std::vector<uint8_t> start; std::vector<uint16_t> in; std::map<uint32_t, uint64_t> hashes; vw::Info info; uint64_t match = 0; std::vector<uint8_t> snap, snap_in; } lobby;
	vw::Snapper snapper;   // (--watch-snap: the host's snapshots, as the game makes them)
	struct Due { double at; std::function<void()> fn; };
	std::deque<Due> dues;   // (the uploads and answers on their way, in the order sent: the same delay for all)
	struct Watcher { std::unique_ptr<Board> b; std::unique_ptr<vw::Spectator> sp; long join = 0; bool on = false; std::vector<double> ran_at; double on_at = 0; uint32_t snapped = 0, was_at = 0; std::vector<uint8_t> unheard; };   // (ran_at: when it ran each frame)
	std::map<const vw::Spectator *, std::map<uint32_t, double>> hash_got;   // (when each of the players' hashes reached each watcher)
	std::vector<Watcher> ws;
	ws.reserve(size_t(watchers));   // (each watcher's own callbacks keep its place)
	for (int i = 0; i < watchers; i++) {
		Watcher w;
		w.b = std::make_unique<Board>();
		if (!w.b->open(dir, false, map_path, error)) { fprintf(stderr, "vf1net: a watcher's board: %s\n", error.c_str()); return 1; }
		w.b->adapter->watching = true;   // (its start: the session's blob and the guest's fighter, as the game's watchers get it)
		w.b->adapter->mute = true;
		w.b->adapter->checkpoint_every = 300;
		w.sp = std::make_unique<vw::Spectator>(*w.b->adapter, vw::Spectator::Config{});
		w.join = i == 0 ? 0 : watch_late;
		ws.push_back(std::move(w));
		Watcher &wb = ws.back();
		wb.b->adapter->sound_unheard = [&wb](const std::vector<uint8_t> &b) { wb.unheard.insert(wb.unheard.end(), b.begin(), b.end()); };
	}
	auto serve = [&](vw::Spectator &sp, const std::string &want) -> std::function<void(double)> {
		if (want == "start") { std::vector<uint8_t> b = lobby.start; return [&sp, b](double) { vw::Start st; if (vw::decode(b, st)) sp.start(st); }; }
		vw::Reply r;
		r.match = lobby.match;
		r.state = 1;
		const uint32_t total = uint32_t(lobby.in.size() / 2), from = std::min(sp.ask_from() / 256 * 256, total), n = std::min<uint32_t>(total - from, 2048);
		r.total = total;
		r.frames.first = from;
		r.frames.in.assign(lobby.in.begin() + ptrdiff_t(from) * 2, lobby.in.begin() + ptrdiff_t(from + n) * 2);
		for (auto &[f, h] : lobby.hashes) if (f + 120 >= from && f <= from + n) r.frames.hashes.push_back({ f, h });   // (and those made late, as the lobby's)
		r.frames.info = lobby.info;
		return [&sp, r, &hash_got](double at) { if (sp.reply(r, at)) for (auto &[f, h] : r.frames.hashes) hash_got[&sp].emplace(f, at); };
	};
	auto watchers_pass = [&](double t) {   // (the uploads and answers due, the watchers asking and running theirs)
		while (!dues.empty() && dues.front().at <= t) { auto fn = dues.front().fn; dues.pop_front(); fn(); }
		for (Watcher &w : ws) {
			if (!w.on && long(sa.frame()) >= w.join && !lobby.start.empty()) { w.on = true; w.on_at = t; }
			if (!w.on) continue;
			const bool snap_wait = watch_snap && w.join && !w.snapped && t - w.on_at < 20000;   // (the frames from the snapshot's, as the game holds them)
			if (snap_wait && !lobby.snap.empty() && w.sp->state() != vw::Spectator::State::waiting) {
				vw::Snap sn;
				w.was_at = w.sp->frame();
				if (vw::decode_snap(lobby.snap, sn) && w.sp->snapshot(sn)) w.snapped = sn.frame;
				else printf("watcher: the snapshot wasn't taken: %s\n", w.sp->why.c_str());
			}
			const std::string want = w.sp->want(t);
			if (!want.empty() && !(want == "frames" && snap_wait)) {
				w.sp->asked(t);
				dues.push_back({ t + watch_ms, [&, sp = w.sp.get(), want, at = t + watch_ms] {
					auto answer = serve(*sp, want);
					dues.push_back({ at + watch_ms, [sp, answer, done = at + watch_ms] { answer(done); sp->answered(done); } });
				} });
			}
			w.sp->run(t);
			while (w.ran_at.size() < w.sp->frame()) w.ran_at.push_back(t);
		}
	};
	Timing ta, tb;
	size_t na = 0, nb = 0;   // each side's frames run (its next frame's inputs)
	double t = 1000, next_a = 1000, next_b = 1000 + 23;
	const double fa = cfg.frame_ms, fb = cfg.frame_ms * 1.002;
	const auto t0 = Clock::now();
	bool connected = false;
	vf1net::Score score_a, score_b, score_c;   // (the detector on each side, as the game runs it: after each step, guesses and all)
	std::map<uint32_t, vf1net::Score> score_a_at, score_b_at;   // (each side's after each frame it ran: compared at the frames confirmed, not past them)
	while (sa.state() != vfnet::Session::State::ended && sb.state() != vfnet::Session::State::ended &&
	       (long(sa.frame()) < frames || long(sb.frame()) < frames)) {
		wire.now = t;
		sa.poll(t);
		sb.poll(t);
		if (!connected && sa.state() == vfnet::Session::State::running && sb.state() == vfnet::Session::State::running) {
			connected = true;
			printf("connected (both boots run) after %.1f s\n", std::chrono::duration<double>(Clock::now() - t0).count());
		}
		if (t >= next_a) {
			const auto s0 = Clock::now();
			snapper.before_step(sa);
			midi_live[0] = sa.frame();
			if (sa.step(word(real[std::min(na, real.size() - 1)], 0))) { na++; score_a.frame(*A.m); score_a_at[sa.frame()] = score_a; }
			if (!feed_on && sa.state() == vfnet::Session::State::running) {   // (the host's match to the lobby, as the game sends it: Online::feed_begin)
				vw::Start st;
				st.match = 0x5eed;
				st.meta = { "vf1", "test", vw::hex(content), "test", { "HOST", "GUEST" }, { "", "" } };
				st.blob = vf1net::watch_start(*A.adapter, sa.blob(), sa.opponent_extra());
				feed.begin(st, t);
				feed_on = true;
				A.adapter->sound_log = watch_snap;
			}
			feed.take(sa);
			if (watch_snap) {
				for (const Watcher &w : ws)   // (a late watcher about to come: asked for, as the lobby asks)
					if (w.join && long(sa.frame()) == w.join - 240) snapper.want(t);
				snapper.step(sa, *A.adapter, feed.match(), t);
			}
			vw::Info info;
			for (int q = 0; q < 2; q++) { info.wins[q] = uint8_t(score_a.matches[q]); info.rounds[q] = uint8_t(score_a.rounds[q]); }
			feed.set_info(info);
			if (connected) ta.add(std::chrono::duration<double, std::milli>(Clock::now() - s0).count());
			next_a += fa / (1 - (soft ? std::clamp(sa.stats().lead * 0.02, 0.0, 0.04) : 0.0));
		}
		if (t >= next_b) {
			const auto s0 = Clock::now();
			midi_live[1] = sb.frame();
			if (sb.step(word(real[std::min(nb, real.size() - 1)], 1))) { nb++; score_b.frame(*B.m); score_b_at[sb.frame()] = score_b; }
			if (connected) tb.add(std::chrono::duration<double, std::milli>(Clock::now() - s0).count());
			next_b += fb / (1 - (soft ? std::clamp(sb.stats().lead * 0.02, 0.0, 0.04) : 0.0));
		}
		// the host's upload, the lobby's keeping it, the watchers asking and running theirs
		vw::Feed::Upload up;
		if (feed.next(t, up))
			dues.push_back({ t + watch_ms, [&, up, at = t + watch_ms] {
				uint32_t has = 0;
				if (up.start) { vw::Start st; if (vw::decode(up.body, st)) { lobby.start = up.body; lobby.match = st.match; } }
				else {
					vw::Frames f;
					if (vw::decode_push(up.body, f)) {
						const uint32_t had = uint32_t(lobby.in.size() / 2);
						if (f.first <= had && f.first + f.count() > had) lobby.in.insert(lobby.in.end(), f.in.begin() + ptrdiff_t(had - f.first) * 2, f.in.end());
						for (auto &[fr, h] : f.hashes) lobby.hashes[fr] = h;
						lobby.info = f.info;
					}
					has = uint32_t(lobby.in.size() / 2);
				}
				dues.push_back({ at + watch_ms, [&feed, &snapper, up, has, done = at + watch_ms] { feed.done(up, true, has, int(0), done); snapper.heard(2 * 60.0, done); } });   // (the lobby's round trip heard, as the game hears it)
			} });
		vw::Snapper::Part part;
		if (snapper.next(t, part))
			dues.push_back({ t + watch_ms, [&, part, at = t + watch_ms] {
				if (part.index == 0) lobby.snap_in.clear();
				if (part.match == lobby.match && size_t(part.index) * snapper.part_bytes == lobby.snap_in.size()) lobby.snap_in.insert(lobby.snap_in.end(), part.body.begin(), part.body.end());
				if (part.index + 1 == part.count) lobby.snap = lobby.snap_in;
				dues.push_back({ at + watch_ms, [&snapper, part, done = at + watch_ms] { snapper.done(part, true, 2 * 60.0, done); } });
			} });
		watchers_pass(t);
		t += 1;
	}
	// (the watchers to the end of what the lobby has: the players are done)
	for (double end = t + 60000; t < end && !ws.empty(); t += 1) {
		watchers_pass(t);
		bool all = true;
		for (Watcher &w : ws) all = all && w.on && w.sp->frame() >= lobby.in.size() / 2;
		if (all) break;
	}
	// (--no-random: a side that ended, the other's end within 40 s too, no match half started on either)
	if (!no_random.empty() && (sa.state() == vfnet::Session::State::ended) != (sb.state() == vfnet::Session::State::ended)) {
		const double until = t + 40000;
		for (; t < until && (sa.state() != vfnet::Session::State::ended || sb.state() != vfnet::Session::State::ended); t += 1) { wire.now = t; sa.poll(t); sb.poll(t); }
	}
	if (!no_random.empty())
		printf("no-random: host %s (frame %u, refused %d), guest %s (frame %u, refused %d), %.1f s simulated\n", sa.state() == vfnet::Session::State::ended ? "ended" : "on",
		       sa.frame(), int(A.adapter->refused_random), sb.state() == vfnet::Session::State::ended ? "ended" : "on", sb.frame(), int(B.adapter->refused_random), (t - 1000) / 1000);
	vfnet::Session::Event e;
	bool failed = false;
	while (sa.next_event(e)) if (e.kind == e.ended) { printf("host: %s\n", e.text.c_str()); failed = true; }
	while (sb.next_event(e)) if (e.kind == e.ended) { printf("guest: %s\n", e.text.c_str()); failed = true; }

	// the same inputs straight through, on a third board, against both players' checkpoints
	const uint32_t n = std::min(sa.confirmed(), sb.confirmed());
	// (the players' scores as they were at frame n: a round ending in a frame past it, a guess run on the live board
	// that the straight run never reaches, counted only when it's confirmed)
	for (auto *h : { &score_a_at, &score_b_at }) {
		const auto it = h->upper_bound(n);
		(h == &score_a_at ? score_a : score_b) = it == h->begin() ? decltype(score_a){} : std::prev(it)->second;
	}
	uint32_t checked = 0;
	std::vector<uint8_t> straight_sound;
	if (!failed) {
		auto pc = std::make_unique<Board>();
		Board &C = *pc;
		if (!C.open(dir, false, map_path, error) || (C.adapter->own_extra = p2, C.adapter->peer_extra(p1), !C.adapter->begin(blob))) { fprintf(stderr, "vf1net: the straight board didn't start\n"); return 1; }
		C.adapter->checkpoint_every = hashes_path ? 30 : 300;
		C.adapter->keep_states = true;
		C.adapter->sound_out = [&](const std::vector<uint8_t> &b) { straight_sound.insert(straight_sound.end(), b.begin(), b.end()); midi_live[2] = C.adapter->frame_now(); midi_log(2, midi_live[2], b); };
		int won[2] = {}, by[2] = {};   // (each versus match as it ends: its rounds)
		std::vector<size_t> sound_at;   // (where each frame's bytes start in straight_sound)
		for (uint32_t f = 0; f < n; f++) {
			const uint16_t in[2] = { sa.inputs(0)[f], sa.inputs(1)[f] };
			if (in[0] != sb.inputs(0)[f] || in[1] != sb.inputs(1)[f]) { printf("the two sides' inputs differ at frame %u\n", f); failed = true; break; }
			sound_at.push_back(straight_sound.size());
			C.adapter->advance(in, false);
			score_c.frame(*C.m);
			{   // (the fighters each player picked, at each VS screen; a Customize look's worn then: its fighter's record made)
				static int scene_was = -1;
				const int sc = C.m->work_ram()[0x1138];
				if (sc == 8 && scene_was != 8) {
					std::string who;
					for (int pl = 0; pl < 2; pl++) {
						const int ch = C.m->work_ram()[0x6b5 + 0x1800 * pl];
						const bool look = C.m->m_player_mode[pl] == model1::MODE_CUSTOM && C.m->m_custom_picked[pl] && C.m->custom_look_of(pl).custom;
						char b[96];
						const bool custom = C.m->m_player_mode[pl] == model1::MODE_CUSTOM;
						snprintf(b, sizeof b, "%s player %d character %d%s%s", pl ? "," : "", pl + 1, ch, custom ? (std::string(" (") + looks::fighter_name(C.m->m_custom_fighter[pl]) + ")").c_str() : "",
						         look ? " wearing their look" : custom ? " as made" : "");
						who += b;
					}
					printf("frame %u, the VS screen:%s\n", f, who.c_str());
				}
				scene_was = sc;
			}
			if (score_c.matches[0] + score_c.matches[1] != won[0] + won[1]) {
				printf("a versus match over at frame %u: player %d won it, rounds %d-%d\n", f, score_c.matches[0] != won[0] ? 1 : 2,
				       score_c.rounds[0] - by[0], score_c.rounds[1] - by[1]);
				for (int q = 0; q < 2; q++) won[q] = score_c.matches[q], by[q] = score_c.rounds[q];
			}
		}
		// (the 2P outfits: drawing only, not in the state, so each side finds them from the inputs, frames run again included)
		{
			const auto o = [](const Board &b) { return int(b.m->m_outfit_up[0]) | int(b.m->m_outfit_up[1]) << 1; };
			printf("the 2P outfits: host %d, guest %d, straight %d\n", o(A), o(B), o(C));
			if (o(A) != o(C) || o(B) != o(C)) { printf("the 2P outfits differ\n"); failed = true; }
		}
		printf("the score: host %d-%d, guest %d-%d, straight %d-%d (rounds %d-%d)\n", score_a.matches[0], score_a.matches[1], score_b.matches[0],
		       score_b.matches[1], score_c.matches[0], score_c.matches[1], score_c.rounds[0], score_c.rounds[1]);
		for (int q = 0; q < 2; q++)
			if (score_a.matches[q] != score_c.matches[q] || score_b.matches[q] != score_c.matches[q] || score_a.rounds[q] != score_c.rounds[q] || score_b.rounds[q] != score_c.rounds[q]) {
				printf("the score differs from the straight run's\n");
				failed = true;
				break;
			}
		if (hashes_path) {
			FILE *hf = fopen(hashes_path, "w");
			if (!hf) { fprintf(stderr, "vf1net: can't write %s\n", hashes_path); return 1; }
			for (auto &[f, h] : C.adapter->checkpoints) if (f <= n) fprintf(hf, "%u %016llx\n", f, (unsigned long long)h);
			fclose(hf);
		}
		for (auto &[f, h] : C.adapter->checkpoints) {
			if (f > n || f % 300) continue;
			const bool ha = A.adapter->checkpoints[f] == h, hb = B.adapter->checkpoints[f] == h;
			if (!ha || !hb) {
				printf("after frame %u: the host's board %s a straight run, the guest's %s; host and guest %s\n", f, ha ? "is" : "differs from", hb ? "is" : "differs from",
				       A.adapter->checkpoints[f] == B.adapter->checkpoints[f] ? "the same" : "differ");
				// where, by the board's sections (past the stack's room)
				std::vector<uint8_t> st;
				std::vector<m1::StateSection> sec;
				C.m->save_state(st, &sec);
				const std::vector<uint8_t> &c = C.adapter->checkpoint_states[f];
				for (int w = 0; w < 2; w++) {
					const std::vector<uint8_t> &x = (w ? B : A).adapter->checkpoint_states[f];
					if (x.size() != c.size()) { printf("  %s: sizes %zu, %zu\n", w ? "guest" : "host", x.size(), c.size()); continue; }
					for (size_t i = 0; i < sec.size(); i++) {
						const size_t from = vf1net::STACK_ROOM + sec[i].offset, to = i + 1 < sec.size() ? vf1net::STACK_ROOM + sec[i + 1].offset : c.size() - 4;
						size_t cnt = 0, first = 0;
						for (size_t k = from; k < to; k++) if (x[k] != c[k]) { if (!cnt) first = k - from; cnt++; }
						if (cnt && i) printf("  %s: %s, %zu bytes, the first %zu in\n", w ? "guest" : "host", sec[i].name, cnt, first);
					}
				}
				FILE *fo;
				if ((fo = fopen("net_host.bin", "wb"))) { fwrite(A.adapter->checkpoint_states[f].data(), 1, c.size(), fo); fclose(fo); }
				if ((fo = fopen("net_straight.bin", "wb"))) { fwrite(c.data(), 1, c.size(), fo); fclose(fo); }
				failed = true;
				break;
			}
			checked++;
		}
		for (size_t i = 0; i < ws.size(); i++) {   // (each watcher: the players' fighters, the straight run's board at every checkpoint it ran past, the players' hashes matched)
			Watcher &w = ws[i];
			uint32_t same = 0;
			for (auto &[f, h] : w.b->adapter->checkpoints) {
				if (f > n || f % 300) continue;
				if (C.adapter->checkpoints[f] != h) { printf("watcher %zu's board differs from a straight run after frame %u\n", i + 1, f); failed = true; break; }
				same++;
			}
			// (and Customize's looks: the players' as they are when one's worn; else the watcher's start a release's, the
			// extras' release forms the players')
			auto same_extra = [&](int p) {
				return C.adapter->looks_worn ? w.b->adapter->extras[p] == C.adapter->extras[p]
				                             : vf1net::release_form(w.b->adapter->extras[p]) == vf1net::release_form(C.adapter->extras[p]);
			};
			const bool fighters = w.b->adapter->fighters[0] == C.adapter->fighters[0] && w.b->adapter->fighters[1] == C.adapter->fighters[1] &&
			                      same_extra(0) && same_extra(1) && w.b->adapter->looks_worn == C.adapter->looks_worn;
			const bool whole = w.sp->frame() + 60 >= n;
			// (one come late ran the match from its start: every one of the players' hashes in it checked, none skipped; and
			// every watcher, at the live edge, every one that reached it before it ran the hash's frame: one made a few
			// frames after its frame and come just after the watcher ran that frame can't be checked)
			uint32_t there = 0;
			const std::map<uint32_t, double> &got = hash_got[w.sp.get()];
			for (auto &[f, h] : lobby.hashes) {
				const auto at = got.find(f);
				there += f >= w.snapped && f + vw::HASH_PARTS < w.sp->frame() && at != got.end() && f < w.ran_at.size() && at->second <= w.ran_at[f];
			}
			if (w.snapped) {   // (its sound board given the host's frames' bytes before the snapshot first: the straight run's, frame for frame)
				vw::Snap sn;
				uint32_t tf = 0;
				std::vector<std::vector<uint8_t>> fr;
				bool same = vw::decode_snap(lobby.snap, sn) && tail_frames(sn.extra, tf, fr) && tf + fr.size() == w.snapped && w.snapped < sound_at.size();
				size_t tb = 0;
				for (uint32_t k = 0; same && k < fr.size(); k++) {
					const uint32_t f = tf + k;
					const size_t a = sound_at[f], b = f + 1 < sound_at.size() ? sound_at[f + 1] : straight_sound.size();
					if (f == 0) continue;   // (frame 0's carries the boot's set-up too: sent apart)
					same = fr[k].size() == b - a && std::equal(fr[k].begin(), fr[k].end(), straight_sound.begin() + ptrdiff_t(a));
					tb += fr[k].size();
				}
				printf("watcher %zu came in from the host's snapshot at frame %u (it had run %u from the start): %u frames run after it; its sound board given the %zu frames before it first (%zu bytes)%s\n",
				       i + 1, w.snapped, w.was_at, w.sp->frame() - w.snapped, fr.size(), tb, same ? ", the straight run's" : ": NOT the straight run's");
				if (!same) failed = true;
			} else if (watch_snap && w.join) { printf("watcher %zu: no snapshot taken\n", i + 1); failed = true; }
			const bool all = w.sp->hashes_checked >= there;
			printf("watcher %zu (from frame %ld): fighters %s/%s%s, ran %u frames (%llu unseen, catching up), the straight run's board at %u checkpoints, %u of the players' hashes matched%s%s\n",
			       i + 1, w.join, w.b->adapter->extras[0].empty() ? "-" : w.b->adapter->extras[0].c_str(), w.b->adapter->extras[1].empty() ? "-" : w.b->adapter->extras[1].c_str(),
			       fighters ? " (the players')" : " (NOT the players')", w.sp->frame(), (unsigned long long)w.sp->frames_unseen, same, w.sp->hashes_checked,
			       w.join ? (" (all " + std::to_string(there) + " that reached it before it ran their frames: from the match's start)").c_str() : "", whole ? "" : " (NOT to the end)");
			if (!fighters || !whole || !same || !w.sp->hashes_checked || !all || w.sp->state() == vw::Spectator::State::out_of_step) failed = true;
		}
		if (!ws.empty()) printf("the host's uploads: %llu, %llu bytes (the start %zu)\n", (unsigned long long)feed.uploads, (unsigned long long)feed.bytes, lobby.start.size());
		if (watch_snap)
			printf("the host's snapshots: %u made, %u sent; the last at frame %u: %.2f MB, %.2f MB packed, copied in %.0f ms and packed in %.0f ms on its own thread; the steps held for it %.2f ms in all\n",
			       snapper.made, snapper.sent, snapper.last_frame, double(snapper.last_raw) / 1e6, double(snapper.last_packed) / 1e6, snapper.last_copy_ms, snapper.last_pack_ms, snapper.stall_ms);
		if (snap_out) {
			std::filesystem::create_directories(snap_out);
			std::vector<uint8_t> ib(size_t(n) * 4);
			for (uint32_t f = 0; f < n; f++) {
				const uint16_t a = sa.inputs(0)[f], b = sa.inputs(1)[f];
				memcpy(ib.data() + size_t(f) * 4, &a, 2);
				memcpy(ib.data() + size_t(f) * 4 + 2, &b, 2);
			}
			vw::Start st;
			if (lobby.snap.empty() || !vw::decode(lobby.start, st) || !write_file(std::string(snap_out) + "/snap.bin", lobby.snap) || !write_file(std::string(snap_out) + "/blob.bin", st.blob) ||
			    !write_file(std::string(snap_out) + "/inputs.bin", ib)) {
				printf("--snap-out: nothing written (no snapshot)\n");
				failed = true;
			}
		}
		// the sound board's bytes: each side sent each frame's once, guessed or not; a wrong guess's can differ
		printf("bytes to the sound board: host %zu, guest %zu, straight %zu (to frame %u; a wrong guess's stay)\n", sound[0].size(), sound[1].size(), straight_sound.size(), n);
	}
	for (FILE *f : midi_f) if (f) fclose(f);
	for (int s = 0; s < 2; s++) {   // (what each side's sound under rollback did: Adapter::take_sound)
		const auto &x = (s ? B : A).adapter->sound_stats;
		printf("  %s's sound: %llu effects sent once their frame was run for good (none with its guess), %llu a guess sent that the game never made, "
		       "%llu frames' music held for their inputs (%u frames at most), %llu frames' effects behind them\n", s ? "guest" : "host",
		       (unsigned long long)x.late, (unsigned long long)x.stray, (unsigned long long)x.held, x.held_most, (unsigned long long)x.waited);
	}
	const auto &xa = sa.stats(), &xb = sb.stats();
	printf("Customize's looks: %s (as the host's board plays them: \"%s\", \"%s\"; the guest's: \"%s\", \"%s\")\n", A.adapter->looks_match ? "in this match" : "none",
	       A.adapter->extras[0].c_str(), A.adapter->extras[1].c_str(), B.adapter->extras[0].c_str(), B.adapter->extras[1].c_str());
	if (A.adapter->looks_match != B.adapter->looks_match || A.adapter->extras[0] != B.adapter->extras[0] || A.adapter->extras[1] != B.adapter->extras[1]) failed = true;
	printf("%s: %u frames confirmed, %u checkpoints against a straight run; %.0f ms each way, jitter %.0f, %.0f%% lost; delay %d\n",
	       failed ? "FAILED" : "in step", n, checked, p.latency_ms, p.jitter_ms, p.loss * 100, delay);
	for (int s = 0; s < 2; s++) {
		const auto &x = s ? xb : xa;
		const Timing &tm = s ? tb : ta;
		printf("  %s: ping %.0f ms, %llu rollbacks (%.1f frames on average), %llu waits for the other side, %llu to keep in time; a step %.2f ms on average, %.2f the worst (a frame has %.1f)\n",
		       s ? "guest" : "host ", x.rtt_ms, (unsigned long long)x.rollbacks, x.rollbacks ? double(x.resim_frames) / double(x.rollbacks) : 0.0,
		       (unsigned long long)x.stalls, (unsigned long long)x.waits, tm.n ? tm.total / double(tm.n) : 0.0, tm.worst, cfg.frame_ms);
	}
	return failed ? 1 : 0;
}
