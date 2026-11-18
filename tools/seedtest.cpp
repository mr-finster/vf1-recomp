// seedtest: Random fighter's seeds made, every one, and digested: what each builds (the ROM's part Random fighter
// writes, f80000 on: the record, its moves table, its special commands, the portraits' heads) and what it knows of
// it on the host's side (its name, hue, stance, voice, special commands' list, the checks' numbers, its looks' share,
// the stream's state after it), so a change to how a fighter is made (model1.cpp's random_fighter_choose and
// random_fighter_apply, Customize's) can be checked to make every seed's fighter byte for byte as before. No ROM
// data in what it writes: a hash a seed and record, and the names' book (each name and its first seed).
//   seedtest [regions dir] --record FILE     the digests of this build
//   seedtest [regions dir] --check FILE      this build's against FILE's: the first that differs said, exit 1
// Each seed 1-32768 made in player 1's Akira record (fd4f99), player 2's (fd3f6f), a computer's (Lau's, fd2f45) and
// Dural's (fd369b), with Random fighter's moves (a moves table of its own, the specials) and without; then the
// names' book (random_fighter_names: the 339 names a player can type).
#include "../src/host/regions.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct fnv
{
	uint64_t h = 1469598103934665603ull;
	void bytes(const void *p, size_t n) { const uint8_t *b = static_cast<const uint8_t *>(p); for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull; }
	template <class T> void pod(const T &v) { bytes(&v, sizeof v); }
	void str(const std::string &s) { pod(s.size()); bytes(s.data(), s.size()); }
};

} // namespace

int main(int argc, char **argv)
{
	std::string dir = "build/vf", out, against;
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "--record" && i + 1 < argc) out = argv[++i];
		else if (a == "--check" && i + 1 < argc) against = argv[++i];
		else dir = a;
	}
	if (out.empty() == against.empty()) { fprintf(stderr, "usage: seedtest [regions dir] --record FILE | --check FILE\n"); return 2; }
	model1 m(load_regions(dir));
	m.random_fighter_cast();
	auto &rom = const_cast<std::vector<uint8_t> &>(m.maincpu_rom());
	constexpr uint32_t AT = model1::RANDOM_ROM_AT, END = model1::RANDOM_ROM_END;
	const std::vector<uint8_t> pristine(rom.begin() + AT, rom.begin() + END);
	std::vector<std::string> lines;
	static const uint32_t RECS[] = { 0xfd4f99, 0xfd3f6f, 0xfd2f45, 0xfd369b };
	for (int moves = 1; moves >= 0; moves--)
		for (uint32_t rec : RECS)
			for (uint32_t seed = 1; seed <= model1::RANDOM_SEEDS; seed++) {
				m.m_random_moves = moves;
				m.m_random_state = seed;
				m.random_fighter_make(rec);
				fnv h;
				// (what it wrote in the ROM: each byte that differs from the ROM as loaded, by its place)
				for (uint32_t a = AT; a < END; a += 4096) {
					if (!memcmp(&rom[a], &pristine[a - AT], 4096)) continue;
					for (uint32_t i = a; i < a + 4096; i++)
						if (rom[i] != pristine[i - AT]) { h.pod(i); h.pod(rom[i]); }
				}
				h.pod(m.m_random_state);
				h.str(m.m_random_names.count(rec) ? m.m_random_names[rec] : "-");
				if (m.m_random_hue.count(rec)) h.pod(m.m_random_hue[rec]);
				if (m.m_stance_from.count(rec)) h.pod(m.m_stance_from[rec]);
				if (m.m_voice_of.count(rec)) h.pod(m.m_voice_of[rec]);
				if (m.m_special_list.count(rec)) h.pod(m.m_special_list[rec]);
				if (m.m_move_ids.count(rec)) h.pod(m.m_move_ids[rec]);
				h.pod(m.m_look_share);
				h.pod(m.m_look_same_body);
				char b[96];
				snprintf(b, sizeof b, "%d %06x %u %016llx", moves, rec, seed, (unsigned long long)h.h);
				lines.push_back(b);
				// (back as loaded, and nothing known of it: each seed made as the first)
				std::copy(pristine.begin(), pristine.end(), rom.begin() + AT);
				m.m_random_names.clear(); m.m_random_hue.clear(); m.m_stance_from.clear(); m.m_voice_of.clear();
				m.m_special_list.clear(); m.m_move_ids.clear();
			}
	m.m_random_moves = false;
	for (const auto &[name, seed] : m.random_fighter_names()) lines.push_back("name " + name + " " + std::to_string(seed));
	lines.push_back("names " + std::to_string(m.random_fighter_names().size()));
	if (!out.empty()) {
		FILE *f = fopen(out.c_str(), "w");
		if (!f) { fprintf(stderr, "seedtest: can't write %s\n", out.c_str()); return 2; }
		for (const std::string &l : lines) fprintf(f, "%s\n", l.c_str());
		fclose(f);
		printf("seedtest: %zu digests and %zu names written to %s\n", lines.size() - m.random_fighter_names().size() - 1, m.random_fighter_names().size(), out.c_str());
		return 0;
	}
	FILE *f = fopen(against.c_str(), "r");
	if (!f) { fprintf(stderr, "seedtest: can't read %s\n", against.c_str()); return 2; }
	std::vector<std::string> want;
	char buf[256];
	while (fgets(buf, sizeof buf, f)) { std::string l = buf; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back(); want.push_back(l); }
	fclose(f);
	for (size_t i = 0; i < std::max(want.size(), lines.size()); i++) {
		const std::string a = i < want.size() ? want[i] : "(none)", b = i < lines.size() ? lines[i] : "(none)";
		if (a != b) { fprintf(stderr, "seedtest: FAIL at line %zu: %s, wanted %s\n", i + 1, b.c_str(), a.c_str()); return 1; }
	}
	printf("seedtest: ok, %zu seeds' fighters (4 records, moves on and off) and the %zu names as %s's\n", lines.size() - m.random_fighter_names().size() - 1,
	       m.random_fighter_names().size(), against.c_str());
	return 0;
}
