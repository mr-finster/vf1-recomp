#!/bin/bash
# Game > Customize's checks that need the ROM (run from the tree, after `make regions`; nothing they write goes in git):
#   tools/customize_check.sh [seeds FILE]
# 1. Determinism: a scripted versus fight, both players wearing a look (player 1 Lau's with parts of four others and
#    Pai's moves, player 2 Jacky's with Takeru's head and three fighters' moves row by row), its state hash every frame
#    (tools/customtest: the native code, as the game's) the same in two runs.
# 4. The moves by rows: Lau's look with one fighter's moves, two fighters' rows, three's, and seven others' (every
#    fighter but Lau, a different one row to row): each a versus fight twice (player 1 wearing it, the same hashes, its
#    moves table built), and the computer playing it (a game alone, every computer's costume made with that look's
#    moves: twice, the same hashes).
# 5. Throws from another body: Pai's body with Wolf's throws (his P+G, f+P) and Wolf's with Pai's (her P+G, f,d+P),
#    each against Jacky and against the other size: the throw comes out (the thrower's move, the thrown its partner's,
#    the energy taken); the computer with Wolf's throws throws with them.
# 2. The look is in the save state: saved mid-fight, played on elsewhere, the looks then forgotten on the board
#    (both players Normal), the save loaded: the players are Customize's again and the next 600 frames hash as the
#    straight run's.
# 3. With `seeds FILE` (tools/seedtest --record made before a change to how fighters are made): every seed's Random
#    fighter and the names' book as they were.
set -euo pipefail
cd "$(dirname "$0")/.."
make -s build/bin/customtest >/dev/null
T=$(mktemp -d)
trap 'rm -rf -- "$T"' EXIT
head='wait 60
press 0 10 5
press 0 20 5
wait 40
wear 0 2 head=3 torso=11 uarms=9 farms=9 hands=11 hips=13 thighs=15 shins=15 feet=1 moves=1 voice=7 colours=0,9,8,14,12
wear 1 7 head=21 torso=5 rows=8,3,5,3,5,8,3,5,8,5,3,8,5 colours=3,0,1,2,12 slots=3,2,11,7,13,4,192,4,196,4
press 1 40 4
wait 6
press 1 40 4
wait 10
press 1 01 5
press 2 01 5
wait 200
rec 0
rec 1'
printf '%s\nhashes %s/a1\nfight 900 7\nsave\nfight 600 9\n' "$head" "$T" > "$T/a.txt"
printf '%s\nhashes %s/a2\nfight 900 7\nsave\nfight 600 9\n' "$head" "$T" > "$T/a2.txt"
printf '%s\nhashes %s/b1\nfight 900 7\nsave\nhashes off\nfight 300 3\nforget\nload\nsections\nhashes %s/b2\nfight 600 9\n' "$head" "$T" "$T" > "$T/b.txt"
for s in a a2 b; do build/bin/customtest build/vf "$T/$s.txt" "$T" > "$T/$s.log"; done
grep "record" "$T/a.log"
fail=0
if cmp -s "$T/a1" "$T/a2"; then echo "ok   the same fight twice: $(wc -l < "$T/a1") frames' state hashes the same"; else echo "FAIL the two runs' hashes differ"; fail=1; fi
grep -q "\[customize\]" "$T/b.log" && grep -q "loaded: yes, modes 4 4" "$T/b.log" || { echo "FAIL the looks weren't in the save state"; fail=1; }
if cmp -s <(tail -600 "$T/a1" | awk '{print $2}') <(awk '{print $2}' "$T/b2"); then
	echo "ok   saved, played on, the looks forgotten on the board, loaded: Customize's again, the next 600 frames as the straight run's"
else echo "FAIL after the load the hashes differ from the straight run's"; fail=1; fi
# 4. each moves set-up: a versus fight twice wearing it, and the computer playing it twice
MOVES=(one:LA-RTTA-AVBV-RBGK-3P29-4J94-J9V4 two:LA-RTTA-AVBV-RBGK-3P39-PJD6-KD6H three:LA-RTTA-AVBV-RBGK-3P0Z-CFRC-7R9J seven:LA-RTTA-AVBV-RBGK-3P0B-JXR5-SESF)
for mv in "${MOVES[@]}"; do
	name=${mv%%:*}; code=${mv#*:}
	vs="wait 60
press 0 10 5
press 0 20 5
wait 40
look 0 $code
press 1 40 4
wait 6
press 1 40 4
wait 10
press 1 01 5
press 2 01 5
wait 200
rec 0"
	cpu="wait 60
press 0 10 5
wait 40
press 1 40 4
wait 6
press 1 40 4
wait 10
press 1 01 5
wait 60
cpu $code
wait 140
rec 1"
	for k in 1 2; do
		printf '%s
hashes %s/v%s%s
fight 1500 11
' "$vs" "$T" "$name" "$k" > "$T/v$name$k.txt"
		printf '%s
hashes %s/c%s%s
fight 1500 13 1
rec 1
' "$cpu" "$T" "$name" "$k" > "$T/c$name$k.txt"
		build/bin/customtest build/vf "$T/v$name$k.txt" "$T" > "$T/v$name$k.log"
		build/bin/customtest build/vf "$T/c$name$k.txt" "$T" > "$T/c$name$k.log"
	done
	vrec=$(grep "player 1 record" "$T/v${name}1.log" | tail -1); crec=$(grep "player 2 record" "$T/c${name}1.log" | tail -1)
	if cmp -s "$T/v${name}1" "$T/v${name}2"; then echo "ok   moves from $name ($code): a versus fight twice, $(wc -l < "$T/v${name}1") frames' hashes the same; ${vrec#*: }"
	else echo "FAIL moves from $name: the versus fight's two runs differ"; fail=1; fi
	if cmp -s "$T/c${name}1" "$T/c${name}2"; then echo "ok   moves from $name: the computer playing it, $(wc -l < "$T/c${name}1") frames twice the same; its fighter ${crec#*: }"
	else echo "FAIL moves from $name: the computer's two runs differ"; fail=1; fi
done
# 5. throws from another body (player 2 Jacky, or moved on to the other size), and the computer throwing with them
throw() {   # name, player 1's cursor, player 2's steps, the look, the input (port 1 masks, each "MASK:N"), want "p1 p2"
	local s="wait 60
press 0 10 5
press 0 20 5
wait 40
$4"
	for i in $(seq 1 "$2"); do s="$s
press 1 40 4
wait 6"; done
	for i in $(seq 1 "$3"); do s="$s
press 2 40 4
wait 6"; done
	s="$s
press 1 01 5
press 2 01 5
wait 300
hold 1 40 90
hold 1 00 2"
	for st in $5; do s="$s
hold 1 ${st%%:*} ${st#*:}"; done
	printf '%s\ntrace 150\n' "$s" > "$T/t$1.txt"
	build/bin/customtest build/vf "$T/t$1.txt" "$T" > "$T/t$1.log"
	local p1=${6% *} p2=${6#* }
	local e0 e1
	e0=$(grep -m1 "energy" "$T/t$1.log" | awk '{print $NF}'); e1=$(grep "energy" "$T/t$1.log" | tail -1 | awk '{print $NF}')
	if grep -q "moves $p1 $p2 " "$T/t$1.log" && [ "$e1" -lt "$e0" ]; then echo "ok   throws, $1: the thrower's move $p1, the thrown's $p2, energy $e0 to $e1"
	else echo "FAIL throws, $1: no $p1 / $p2 (energy $e0 to $e1)"; fail=1; fi
}
throw pai-wolf-pg 1 0 "wear 0 1 row=4,3" "05:3" "1c1 1c2"
throw pai-wolf-fp-on-wolf 1 4 "wear 0 1 row=4,3" "40:4 41:3" "183 184"
throw wolf-pai-pg 3 0 "wear 0 3 row=4,1" "05:3" "0f8 0f9"
throw wolf-pai-fdp-on-pai 3 2 "wear 0 3 row=4,1" "40:3 10:3 11:3" "11c 11d"
WOLF_THROWS=AK-R000-0000-0000-0000-1G00-00WR   # (Akira's look with Wolf's throws: made in every computer's costume)
printf 'wait 60\npress 0 10 5\nwait 40\npress 1 40 4\nwait 6\npress 1 40 4\nwait 10\npress 1 01 5\nwait 60\ncpu %s\nwait 140\nmoves on\nfight 8000 21 1\nmoves\n' "$WOLF_THROWS" > "$T/tcpu.txt"
build/bin/customtest build/vf "$T/tcpu.txt" "$T" > "$T/tcpu.log"
if grep "player 2's moves" "$T/tcpu.log" | grep -q " 1c1" && grep "player 1's moves" "$T/tcpu.log" | grep -q " 1c2"; then echo "ok   throws, the computer with Wolf's: it throws with his P+G (its 1c1, Lau's 1c2) in 8,000 frames"
else echo "FAIL throws, the computer with Wolf's never threw with them"; fail=1; fi
if [ "${1:-}" = seeds ]; then
	make -s build/bin/seedtest >/dev/null
	build/bin/seedtest build/vf --check "$2" || fail=1
fi
exit $fail
