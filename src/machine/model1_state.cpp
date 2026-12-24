#include <cstdio>
// Save states (model1.h's save_state): the field list, run both ways (state_io.h).
#include "model1.h"

namespace {
constexpr uint32_t STATE_MAGIC = 0x53314656;   // "VF1S"
constexpr uint32_t STATE_VERSION = 1;

// The host-side containers Random fighter keeps (its fighters' names, colours, moves' sources...): written in key
// order (the same bytes for the same contents on any machine) and read back whole
template <class IO> void field(IO &io, std::string &v)
{
	uint64_t n = v.size();
	io.pod(n);
	if (IO::loading) { if (n > (1u << 20)) n = 0; v.resize(size_t(n)); }
	io.bytes(v.data(), v.size());
}
template <class IO, class T> std::enable_if_t<std::is_arithmetic_v<T>> field(IO &io, T &v) { io.raw(v); }
template <class IO, class T, size_t N> void field(IO &io, std::array<T, N> &v) { for (T &x : v) field(io, x); }
template <class IO, class A, class B> void field(IO &io, std::pair<A, B> &v) { field(io, v.first); field(io, v.second); }
template <class IO, class T> void field(IO &io, std::vector<T> &v)
{
	uint64_t n = v.size();
	io.pod(n);
	if (IO::loading) { if (n > (1u << 24)) n = 0; v.resize(size_t(n)); }
	for (T &x : v) field(io, x);
}
template <class IO, class K, class V> void field(IO &io, std::map<K, V> &m)
{
	uint64_t n = m.size();
	io.pod(n);
	if (!IO::loading) { for (auto &[k, v] : m) { K kk = k; field(io, kk); field(io, v); } return; }
	m.clear();
	for (uint64_t i = 0; i < n && i < (1u << 20); i++) { K k{}; V v{}; field(io, k); field(io, v); m.emplace(k, std::move(v)); }
}
template <class IO, class K> void field(IO &io, std::set<K> &m)
{
	uint64_t n = m.size();
	io.pod(n);
	if (!IO::loading) { for (K k : m) field(io, k); return; }
	m.clear();
	for (uint64_t i = 0; i < n && i < (1u << 20); i++) { K k{}; field(io, k); m.insert(k); }
}
// (a Customize look, field by field)
template <class IO> void field(IO &io, model1::Look &l)
{
	io.pod(l.base); io.pod(l.custom);
	for (std::string &w : l.who) field(io, w);
	io.pod(l.part); io.pod(l.part_of); io.pod(l.hands); io.pod(l.head); io.pod(l.single_head); io.pod(l.head_of); io.pod(l.funny);
	io.pod(l.moves); io.pod(l.rows); io.pod(l.slot); io.pod(l.deal); io.pod(l.voice); io.raw(l.hue);
	field(io, l.colour);
	field(io, l.name);
}
// (a frame number, as frames before the board's own: the frame number is the header's)
template <class IO> void frame_ago(IO &io, int64_t &at, uint64_t now)
{
	int64_t ago = at < 0 ? -1 : int64_t(now) - at;
	io.pod(ago);
	if (IO::loading) at = ago < 0 ? -1 : int64_t(now) - ago;
}
}

template <class IO> void model1::state(IO &io)
{
	m_maincpu.state(io);

	io.section("ram");
	io.vec(m_ram_a);
	io.vec(m_ram_b);

	io.section("display lists");
	io.vec(m_display_list0_ram);
	io.vec(m_display_list1_ram);
	io.pod(m_listctl);
	// (the frames they were written in: kept as frames ago, as the frame number is the header's)
	for (uint64_t &w : m_list_written) {
		uint64_t ago = w == ~0ull ? ~0ull : m_frame - w;
		io.pod(ago);
		if (IO::loading) w = ago == ~0ull ? ~0ull : m_frame - ago;
	}

	io.section("palette");
	io.vec(m_paletteram16_ram);
	io.vec(m_color_xlat_ram);

	io.section("tiles");
	m_tiles.state(io);

	io.section("machine");
	io.pod(m_bank_base);
	io.pod(m_dpram);
	io.pod(m_inputs);
	io.pod(m_lamps);
	io.pod(m_io_command);
	io.pod(m_io_ack);
	io.pod(m_timer_period);
	io.pod(m_timer_val);
	io.pod(m_timer_remain);
	io.pod(m_timer_mode);
	io.pod(m_irq_status);
	io.pod(m_irq_mask);
	io.pod(m_last_irq);
	io.pod(m_uart_txbuf); io.pod(m_uart_shift); io.pod(m_uart_rx);
	io.pod(m_uart_shift_left); io.pod(m_uart_rx_left);

	io.section("tgp glue");
	io.pod(m_v60_copro_ram_adr);
	io.pod(m_v60_copro_ram_latch);
	io.pod(m_v60_copro_fifo_r);
	io.pod(m_v60_copro_fifo_w);
	if (m_lle) lle_state(io);
	else {
		// MAME 0.210's simulation (VF_TGP_SIM, or a set without the TGP's program)
		io.section("tgp simulation");
		io.pod(m_copro_sincos_base); io.pod(m_copro_inv_base); io.pod(m_copro_isqrt_base);
		io.pod(m_copro_atan_base); io.pod(m_copro_data_base); io.pod(m_copro_ram_adr);
		io.deq(m_copro_fifo_in_q.queue());
		io.deq(m_copro_fifo_out_q.queue());
		io.pod(m_pushpc);
		io.pod(m_rng);
		io.pod(m_copro_hle_active_list_pos); io.pod(m_copro_hle_active_list_length); io.pod(m_copro_hle_list_length);
		io.raw(m_cmat); io.raw(m_mat_stack); io.raw(m_mat_vector); io.pod(m_mat_stack_pos); io.raw(m_acc);
		io.raw(m_tgp_vf_xmin); io.raw(m_tgp_vf_xmax); io.raw(m_tgp_vf_zmin); io.raw(m_tgp_vf_zmax);
		io.raw(m_tgp_vf_ygnd); io.raw(m_tgp_vf_yflr); io.raw(m_tgp_vf_yjmp);
		io.raw(m_tgp_vr_circx); io.raw(m_tgp_vr_circy); io.raw(m_tgp_vr_circrad); io.raw(m_tgp_vr_cbox);
		io.pod(m_tgp_vr_select);
		io.raw(m_tgp_int_px); io.raw(m_tgp_int_py); io.raw(m_tgp_int_pz); io.pod(m_tgp_int_adr);
		io.pod(m_copro_hle_ram_scan_adr);
		io.bytes(m_copro_ram_data.get(), 0x8000 * sizeof(uint32_t));
		io.raw(m_tgp_vr_base);
		io.pod(m_ccount);
	}

	// Random fighter (netplay's random fighters: the same setting on both sides): its fighters as they're made, in
	// the ROM's last 512 KB (Akira's records, the moves tables, specials and strands lists it builds, the code it
	// patches there), and what it knows of them on the host's side. Only what the game's run reads or writes from:
	// the heads' turns, the poses' easing, the build's flashes (m_build, m_build_select, m_built_run) are the picture's.
	if (m_random_fighter) {
		io.section("random fighter: rom");
		auto &rom = m_regions.maincpu;
		if (rom.size() >= RANDOM_ROM_END) io.bytes(&rom[RANDOM_ROM_AT], RANDOM_ROM_END - RANDOM_ROM_AT);
		io.section("random fighter");
		io.pod(m_random_state);
		io.pod(m_player_mode);
		io.pod(m_player_seed);
		io.pod(m_select_seen);
		io.pod(m_random_applied);
		io.pod(m_cpu_pending);
		io.pod(m_rolling_at_select);
		io.pod(m_akira_held);
		io.pod(m_random_seen);
		io.pod(m_cpu_human);
		io.pod(m_secret_recs);
		io.pod(m_akira_ribbon);
		io.pod(m_akira_which);
		io.pod(m_akira_track);
		io.pod(m_akira_cam_now);
		// (not m_dural_lm: the picture's, from the ROM, worked out the first time it's drawn: one side that had drawn a
		// random Dural offline before the match, the other not, and the hashes differed from the first frame)
		io.pod(m_run_on);
		io.pod(m_run_idle);
		io.raw(m_look_share);
		io.pod(m_look_same_body);
		frame_ago(io, m_pick_at, m_frame);
		field(io, m_random_names);
		field(io, m_secret_names);
		field(io, m_random_hue);
		field(io, m_random_outfit);
		field(io, m_random_theme);
		field(io, m_stance_from);
		field(io, m_special_list);
		field(io, m_voice_of);
		field(io, m_move_ids);
		field(io, m_akira_made);
		field(io, m_moves_held);
		field(io, m_portrait_strand_models);
		field(io, m_fought);
		field(io, m_strands_orig);
		field(io, m_strand_roots);   // (the strands' first points last frame: random_fighter_strands_settle writes the game's from them)
		// Game > Customize's looks (a player's: mode 4), and what's known of the records made from them: only when a
		// player wears one or a record's made from one (both read above), so a state without is as before, byte for byte
		bool custom = m_player_mode[0] == MODE_CUSTOM || m_player_mode[1] == MODE_CUSTOM;
		for (const auto &[r, made] : m_akira_made) custom = custom || made.first == MODE_CUSTOM;
		if (custom) {
			io.section("customize");
			for (auto &looks : m_player_looks)
				for (Look &l : looks) field(io, l);
			io.pod(m_custom_fighter);
			io.pod(m_custom_from);
			io.pod(m_custom_picked);
			for (Look &l : m_custom_worn) field(io, l);
			field(io, m_custom_base);
			field(io, m_custom_id);
			field(io, m_custom_colour);
		} else if constexpr (IO::loading) {   // (none in it: none known, whatever this board had)
			m_custom_base.clear();
			m_custom_id.clear();
			m_custom_colour.clear();
			for (int pl = 0; pl < 2; pl++) { m_custom_fighter[pl] = 0; m_custom_from[pl] = 0; m_custom_picked[pl] = false; m_custom_worn[pl] = model1::Look(); }
		}
	}

	io.section("host");
	// (the stances' table's wait after a reset, and the ranking's names' bookkeeping: both read the board)
	uint64_t since_boot = m_frame - m_boot_at;
	io.pod(since_boot);
	if (IO::loading) m_boot_at = m_frame - since_boot;
	io.pod(m_rank_prev);
	io.pod(m_rank_seen);
	io.pod(m_clock_held);
	if constexpr (IO::loading) io.check(state_sane());
}

// A state from another process (a watcher's snapshot, from any match's host) may hold anything: what's used as an
// index, an offset into the ROM, a shift or a count to run down is as the board makes it, else the state's refused.
// The board's own states always are (a few comparisons a load)
bool model1::state_sane() const
{
	const auto out_of_range = [](int line) { fprintf(stderr, "model1: a state's value out of range (line %d)\n", line); return false; };
	if (m_bank_base < 0x1000000 || m_bank_base > 0x1700000 || (m_bank_base & 0xfffff) || m_bank_base + 0x100000 > m_regions.maincpu.size()) return out_of_range(__LINE__);
	if (m_last_irq < 0 || m_last_irq > 7) return out_of_range(__LINE__);
	for (const int b : { m_uart_txbuf, m_uart_shift, m_uart_rx }) if (b < -1 || b > 255) return out_of_range(__LINE__);
	for (const int c : { m_uart_shift_left, m_uart_rx_left }) if (c < -(1 << 24) || c > (1 << 24)) return out_of_range(__LINE__);
	constexpr int64_t most = int64_t(1) << 32;   // (the timers' 0x800 x 65535 cycles; the I/O board's acknowledgement 1.6M)
	for (const int64_t r : m_timer_remain) if (r < -most || r > most) return out_of_range(__LINE__);
	if (m_io_ack < -most || m_io_ack > most) return out_of_range(__LINE__);
	if (m_mat_stack_pos < 0 || m_mat_stack_pos > MAT_STACK_SIZE) return out_of_range(__LINE__);
	// (Random fighter's and Customize's, what indexes, addresses or sizes anything: a look's three it's made of (its
	// name's parts and head counted by who[0-2]), the players' modes and Akira records, the records whose moves table is
	// held back (written at +4), the strands' list (written over the ROM's), the secret character)
	for (const int mode : m_player_mode) if (mode < 0 || mode > MODE_CUSTOM) return out_of_range(__LINE__);
	for (const uint32_t r : m_akira_held) if (r != 0 && r != 0xfd4f99 && r != 0xfd3f6f) return out_of_range(__LINE__);
	for (const auto &[r, t] : m_moves_held) if (uint64_t(r) + 8 > m_regions.maincpu.size()) return out_of_range(__LINE__);
	if (m_strands_orig.size() > 76 || (!m_strands_orig.empty() && m_strands_orig.size() % 5 != 1)) return out_of_range(__LINE__);
	if (m_akira_which < 0 || m_akira_which >= int(std::size(UNUSED_CHARACTERS))) return out_of_range(__LINE__);
	for (const int f : m_custom_fighter) if (f < 0 || f >= SELECT_FIGHTERS) return out_of_range(__LINE__);
	auto look_sane = [](const Look &l) {
		if (l.moves < MOVES_OWN || l.moves > MOVES_ROWS) return false;
		for (int8_t r : l.rows) if (r < 0 || r > 7) return false;
		for (uint8_t v : l.slot) if (v > 8) return false;
		for (int8_t w : l.part_of) if (w < -1 || w > 2) return false;
		return l.head_of >= -1 && l.head_of <= 2;
	};
	for (const auto &looks : m_player_looks)
		for (const Look &l : looks) if (!look_sane(l)) return out_of_range(__LINE__);
	for (const Look &l : m_custom_worn) if (!look_sane(l)) return out_of_range(__LINE__);
	return true;
}

void model1::save_state(std::vector<uint8_t> &out, std::vector<m1::StateSection> *sections, bool append)
{
	if (sections) sections->clear();
	m1::StateWriter w(out, sections, append);
	w.section("header");
	uint32_t magic = STATE_MAGIC, version = STATE_VERSION;
	w.pod(magic);
	w.pod(version);
	w.pod(m_frame);
	state(w);
}

bool model1::load_state(const uint8_t *p, size_t n)
{
	m1::StateReader r(p, n);
	uint32_t magic = 0, version = 0;
	uint64_t frame = 0;
	r.pod(magic);
	r.pod(version);
	r.pod(frame);
	if (!r.ok || magic != STATE_MAGIC || version != STATE_VERSION) return false;
	m_frame = frame;
	state(r);
	if (!r.done()) { fprintf(stderr, "model1: a state not taken (%s, %s)\n", r.ok ? "bytes left over" : "refused", r.at); return false; }
	// what's made from the board: the pens from the palette, and the 2D decoded again
	for (int i = 0; i < 0x2000; i++) model1_paletteram_w(offs_t(i), m_paletteram16[i], 0xffff);
	for (auto &c : m_layer_cache) c.frame = ~0ull;
	m_l4_frame = ~0ull;                             // (the sky's layer too: the state's frame number may be the last one drawn's)
	m_tiles_updated = ~0ull;
	return true;
}

// Practice's ring out: the main board's UART to the sound board kept as it is now (the byte on its way, the one
// waiting, a reply in): the sound board isn't in a state and went on, so a byte cut off or sent twice would leave a
// note held or a command half heard
bool model1::load_state_keep_sound(const uint8_t *p, size_t n)
{
	const int txbuf = m_uart_txbuf, shift = m_uart_shift, rx = m_uart_rx, shift_left = m_uart_shift_left, rx_left = m_uart_rx_left;
	if (!load_state(p, n)) return false;
	m_uart_txbuf = txbuf; m_uart_shift = shift; m_uart_rx = rx; m_uart_shift_left = shift_left; m_uart_rx_left = rx_left;
	return true;
}
