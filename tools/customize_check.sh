#!/bin/bash
# Game > Customize's checks that need the ROM (run from the tree, after `make regions`; nothing they write goes in git):
#   tools/customize_check.sh [seeds FILE]
# 1. Determinism: a scripted versus fight, both players wearing a look (player 1 Lau's with parts of four others and
#    Pai's moves, player 2 Jacky's with Takeru's head and Mixed moves), its state hash every frame (tools/customtest:
#    the native code, as the game's) the same in two runs.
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
wear 0 2 head=3 torso=11 uarms=9 farms=9 hands=11 hips=13 thighs=15 shins=15 feet=1 moves=2 voice=7 colours=0,9,8,14,12
wear 1 7 head=21 torso=5 moves=9 mix=7,2,4 deal=777 colours=3,0,1,2,12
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
if [ "${1:-}" = seeds ]; then
	make -s build/bin/seedtest >/dev/null
	build/bin/seedtest build/vf --check "$2" || fail=1
fi
exit $fail
