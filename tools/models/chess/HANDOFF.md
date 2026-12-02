# Handoff brief: 3D-print projects (chess set, VF statues, stage floor)

For an agent picking this up. The user prints on a **Bambu Lab A1, 0.4 nozzle, Textured PEI plate,
Bambu PLA Matte** (white + charcoal), sliced in **Bambu Studio**. They review renders before printing
and want a render with every change ("show me, always"). Keep replies short and practical.

## 1. Pocket chess set (active)

Original low-poly design. Everything is generated in code (manifold3d + numpy), never hand-edited.

**Design (current, "160" = 160% of the first draft):**
- Box 134 x 134 x ~30 mm, faceted edges. Split into **LID** (board, prints face up, ironed) and
  **BASE** (walls + drawer opening). 6 pegs on the base press into the lid (same tested fit).
- **DRAWER** slides out the front, clicks shut (2 small side bumps/dimples), shaped **storage tray**
  with one hollow per piece (32), pieces lie in them; verified the drawer closes every time.
- **Squares** (64, 14.14 mm, 5.8 mm thick) **print face up**: 8-sided **seat** on top (1.4 mm deep,
  ~0.13 mm clearance + 0.35 mm lead-in chamfer), **hole underneath** (r 3.00, 24-sided, 3.5 deep, 0.4 mm
  entry chamfer). The **lid has a tube** per square (r 3.025, 1.75 bore, 3.19 tall) that presses into it.
  Tube/hole sizes were **tested on the user's printer** (largest test hole = right; tube +0.05 mm across
  was "a hair" tighter, approved). Don't change them without a new physical test.
- **Pieces**: stepped 8-sided plinth + faceted lofted body, every piece one continuous solid (user
  explicitly wanted no intersecting shapes). King: flared head + proper flat-armed cross. Queen: flared
  notched crown + finial, 22.6 mm. Bishop: long slim neck, tall mitre. Knight: chest grows out of the stem,
  arched neck, head pitched forward, 45-degree jaw, ears as one V-split wedge, no eyes/mouth. Pawn: short
  round head. Rook: crenellated crown (user likes it, leave it). Knights' muzzles face the opponent.

**Physical status (as of 2026-12-02):**
- White pieces: printed, good. White squares: being reprinted at the deeper-seat version.
- Not yet printed: black pieces + squares, LID, BASE, DRAWER. User starts a fresh 1 kg charcoal spool.
- Planned order: BLACK_full_plate (or BLACK_pieces then BLACK_tiles) -> case_LID (test a few squares
  click in) -> case_BASE (test lid snaps on) -> DRAWER (test slide/click).
- Maybe later: a spare white set and a wood-PLA version (wood can clog a 0.4 nozzle on small details).

**Lessons learned (don't repeat):**
- Anything thinner than ~3 nozzle lines (1.26 mm) may not print; a 0.37 mm tube wall vanished.
- No pegs to stand pieces on (pivoted and got knocked over); flat 8-sided bases only.
- No raft on flat parts (fused, tore off as strands).
- Never put a recess on a face that prints face down (seat floor had to bridge air = strands).
- Overhangs <= 45 degrees; check with `islands.py` (no floating layers) and the ledge-area check.
- Space parts on a plate; verify with `len(m.decompose())` = expected part count.
- Scaling in the slicer also scales fit clearances; rebuild in code instead.
- The renderer is simple (`render_multi.py`, per-pixel z-buffer + shadow map). Don't trust a render
  over the audit's measurements.

**Code (tools/models/chess/):**
- `chessbox160.py`: all geometry + STL output (`build/exports/chess/160/`, gitignored).
- `make3mf160.py`: builds Bambu Studio projects by **re-using the user's own saved project as a
  template** (printer/plate/filament profiles exactly as their Bambu Studio wrote them) and only
  changing process values. `TPL` points at the user's uploaded `kage_stage_rect_hollow_border.3mf`
  (a session upload, not in the repo). Ask the user for a fresh saved .3mf if it's gone.
  Quality settings: 0.08 mm, Arachne, outer wall 30 mm/s, slow accel, seam back + scarf,
  210 C, 700 travel, 1.0 retraction + wipe, ironing on top surfaces of squares/lid/drawer, no supports, no raft.
- `audit.py`: ~65 measured checks (fits, clearances, flushness, drawer, tray, plates, project settings).
  One known "fail": the hole entry chamfer lowers the measured squeeze vs the old reference.
- `islands.py`, `showcase*.py`, `render_*.py`: checks and renders.
- Scripts were moved from a scratchpad; internal paths now resolve relative to this folder but
  `chessbox160.py` still writes to `/home/user/vf1-recomp/build/exports/chess/160/` (O80). Run from the repo root.

## 2. Virtua Fighter statues (done)

Extracted from the user's own ROM via the headless engine (`VF_DUMP_FIGHTER`/`VF_DUMP_ALL`), built
by `tools/models/statue.py` (see `tools/models/README.md`, which has the tested print settings).
Printed at 70%: Pai, Sarah, Kage (Kage needed 4 walls/25% infill + chest supports). Don't render the
characters yourself; the user can render their own files.

## 3. Stage floor (done)

`tools/models/stage_base.py` (VF_DUMP_STAGES log -> `--vector --terrace --flush` floor) for Kage's stage,
cropped to 230 x 131 mm, hollow with a 7 mm border, flush pockets for the 70% bases. Printed, perfect.
Settings in `tools/models/README.md`.

## Other context
- Also printed: a Frenchie key tray (MakerWorld model, "PARIS" text 0.4 mm emboss) for the user's daughter.
- User likes: matte, smooth, minimal visible layer lines, premium feel; asks for triple-checks before long prints.
