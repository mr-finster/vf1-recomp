#!/bin/bash
# Game > Customize's preview in every place a player's ROM can be (VF2's showed "No preview" unless the ROM came from
# the command line): the game started for each as a player's would be, Customize opened, and the preview's first
# picture waited for (VF_TEST_PREVIEW_QUIT). The preview boots its own board from the running game's ROM in memory
# (model1::pristine_regions), so it must show wherever the game itself found it:
#   1. the data folder (its roms/ folder, SDL's own place for the program's data: here under a home of the test's own)
#   2. a roms folder beside the program (the Steam Deck package's)
#   3. VF_ROMS
#   4. settings.ini's roms_folder (in the data folder)
#   5. portable.txt beside the program (everything in the program's folder, its roms/ too)
#   6. the --roms option
#   7. a regions folder (tools/romset.py's, build/vf; skipped when there's none)
# Run from the tree after a build:
#   tools/preview_layouts.sh <folder with vf.zip> [program, default build/bin/vf-native]
# Each run's log is kept in the temporary folder only; nothing is written in the tree or the player's own folders.
set -uo pipefail
cd "$(dirname "$0")/.."
ZIPS=${1:?usage: tools/preview_layouts.sh <folder with vf.zip> [program]}
ZIPS=$(cd "$ZIPS" && pwd)
PROG=$(cd "$(dirname "${2:-build/bin/vf-native}")" && pwd)/$(basename "${2:-build/bin/vf-native}")
ASSETS=$(pwd)/assets
REGIONS=$(pwd)/build/vf
[ -f "$ZIPS/vf.zip" ] || { echo "no vf.zip in $ZIPS"; exit 2; }
[ -x "$PROG" ] || { echo "no program $PROG (make it first)"; exit 2; }
T=$(mktemp -d)
trap 'rm -rf -- "$T"' EXIT
fail=0

# the program in a folder of its own, its assets beside it (as a release's), a hard link if it can be (else a copy)
place() {
	mkdir -p "$1"
	ln "$PROG" "$1/vf-native" 2>/dev/null || cp "$PROG" "$1/vf-native"
	ln -s "$ASSETS" "$1/assets"
}
# one run: a home of its own (so SDL's data folder is the test's), an empty folder to run in (no build/vf there), the
# picture offscreen; the log is the data folder's log.txt (stderr isn't a terminal) or, for a regions folder, stderr
run() {
	local name=$1 app=$2 log=$3
	shift 3
	mkdir -p "$T/$name/home" "$T/$name/cwd"
	(cd "$T/$name/cwd" && env -u VF_ROMS -u VF_DATA -u VF_KEEP HOME="$T/$name/home" XDG_DATA_HOME="$T/$name/home/.local/share" \
		XDG_CONFIG_HOME="$T/$name/home/.config" SDL_VIDEO_DRIVER="${SDL_VIDEO_DRIVER:-offscreen}" SDL_AUDIO_DRIVER=dummy VF_HIDDEN=1 \
		VF_WINDOW=640x360 VF_TEST_LOG=1 VF_TEST_CUSTOMIZE=60 VF_TEST_PREVIEW_QUIT=1 VF_QUIT_AFTER="${PREVIEW_WAIT:-14400}" "$@" \
		"$app/vf-native" ${EXTRA_ARGS:-} > "$T/$name/stderr.txt" 2>&1)
	local where
	where=$( { grep -h "the game from\|ROM folder\|portable (" "$log" "$T/$name/stderr.txt" 2>/dev/null || true; } | head -3 | sed 's/ *$//' | paste -sd ';' -)
	[ -z "$where" ] && where="no zip looked for: the regions folder's"
	local took
	took=$( { grep -ho "change shown in [0-9]* ms" "$log" "$T/$name/stderr.txt" 2>/dev/null || true; } | head -1)
	if grep -q "(test) customize preview: its first picture shown" "$log" "$T/$name/stderr.txt" 2>/dev/null; then
		echo "ok   $name: the preview showed, its first picture's ${took#change } ($where)"
	else
		echo "FAIL $name: no preview picture ($where)"
		{ grep -h "(test) customize preview\|No preview\|couldn't\|error" "$log" "$T/$name/stderr.txt" 2>/dev/null || true; } | head -5 | sed 's/^/       /'
		fail=1
	fi
}
DATA() { echo "$T/$1/home/.local/share/Virtua Fighter Recomp"; }

# 1. the data folder's roms/
place "$T/data/app"
mkdir -p "$(DATA data)/roms" && cp "$ZIPS/vf.zip" "$(DATA data)/roms/"
run data "$T/data/app" "$(DATA data)/log.txt"
# 2. a roms folder beside the program (the data folder is the program's then)
place "$T/beside/app"
mkdir -p "$T/beside/app/roms" && cp "$ZIPS/vf.zip" "$T/beside/app/roms/"
run beside "$T/beside/app" "$T/beside/app/log.txt"
# 3. VF_ROMS
place "$T/env/app"
run env "$T/env/app" "$(DATA env)/log.txt" VF_ROMS="$ZIPS"
# 4. settings.ini's roms_folder
place "$T/setting/app"
mkdir -p "$(DATA setting)" && printf 'roms_folder = %s\n' "$ZIPS" > "$(DATA setting)/settings.ini"
run setting "$T/setting/app" "$(DATA setting)/log.txt"
# 5. portable.txt beside the program, its roms/ there
place "$T/portable/app"
: > "$T/portable/app/portable.txt"
mkdir -p "$T/portable/app/roms" && cp "$ZIPS/vf.zip" "$T/portable/app/roms/"
run portable "$T/portable/app" "$T/portable/app/log.txt"
[ -d "$T/portable/home/.local/share/Virtua Fighter Recomp" ] && { echo "FAIL portable: a data folder was made in the home"; fail=1; }
# 6. --roms
place "$T/option/app"
EXTRA_ARGS="--roms $ZIPS" run option "$T/option/app" "$(DATA option)/log.txt"
# 7. a regions folder named on the command line (tools/romset.py's)
if [ -f "$REGIONS/maincpu.bin" ]; then
	place "$T/regions/app"
	cp -r "$REGIONS" "$T/regions/vf"
	rm -f "$T/regions/vf/looks.ini" "$T/regions/vf/settings.ini"
	EXTRA_ARGS="$T/regions/vf" run regions "$T/regions/app" "$T/regions/vf/log.txt"
else
	echo "--   regions: skipped (no build/vf: make regions)"
fi
[ $fail = 0 ] && echo "all: the preview shows wherever the game finds its ROM" || echo "FAIL: see above"
exit $fail
