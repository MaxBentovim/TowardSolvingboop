#!/usr/bin/env bash
# Checks what the layered solver src/retro.c found about boop(5,4), under both rule sets, with src/second.c, which
# shares no code with it. retro_playbook writes a strategy for each claim out of the solved tables, and second.c plays
# every move and every answer of it. Eight strategies of four to eight million positions; ten minutes, 3 GB of memory.
# Stops if a strategy is refused, or if what was checked is not the claim given here: these rules, from every one of
# these positions, within this number of plies.
#
# Usage: bash scripts/check_5x5_4pieces.sh WORK_DIR    with the solved tables in WORK_DIR/w54_bga and WORK_DIR/w54_rulebook
set -euo pipefail
cd "$(dirname "$0")/.."
W="$1"
CFLAGS="-O3 -march=native"
gcc $CFLAGS -w -pthread -o "$W/playbook_bga" src/retro_playbook.c
gcc $CFLAGS -w -pthread -DRULEBOOK -o "$W/playbook_rulebook" src/retro_playbook.c
gcc $CFLAGS -o "$W/second" src/second.c
sha() { if command -v sha256sum > /dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

# the empty board; the five openings off the centre, up to symmetry, seen by the second player; and every reply to them
python3 -I scripts/make_benchmark.py starts54 results "$W"
rm -f "$W/proofs_54.tmp"
part() {    # RULES win|hold|PLIES ROOTS CLAIM TITLE
    "$W/playbook_$1" 5 4 "$W/w54_$1" "$2" < "$W/$3.keys" > "$W/playbook.tmp" 2> /dev/null
    local starts start
    mapfile -t starts < "$W/$3.txt"
    "$W/second" 5 4 check "$1" "$2" "${starts[@]}" < "$W/playbook.tmp" > "$W/verdict.tmp" || { cat "$W/verdict.tmp"; exit 1; }
    for start in "${starts[@]}"; do
        grep -qxF "$start: $4" "$W/verdict.tmp" || { echo "not checked: $start: $4"; exit 1; }
    done
    tail -n 1 "$W/verdict.tmp" | grep -q "^PROVED under $1, " || { echo "not proved under $1"; exit 1; }
    { echo "== $5"
      if [ "${#starts[@]}" -gt 5 ]; then echo "each of the ${#starts[@]} positions: $4"; else sed '$d' "$W/verdict.tmp"; fi
      tail -n 1 "$W/verdict.tmp"
      echo "the strategy: $(wc -l < "$W/playbook.tmp" | tr -d ' ') moves, SHA-256 $(sha "$W/playbook.tmp")"; } | tee -a "$W/proofs_54.tmp"
    rm "$W/playbook.tmp" "$W/verdict.tmp"
}
part bga win empty "the player to move wins within 47 plies" "The line first: the first player wins, by opening in the centre"
part bga 46 empty "the player to move cannot win within 46 plies" "The line first: and not faster"
part bga hold openings "the player to move never loses" "The line first: after each of the five other openings the second player, to move, never loses"
part bga hold replies "the player to move never loses" "The line first: nor does the first player, whatever the second replies"
part rulebook win empty "the player to move wins within 47 plies" "The choice: the first player wins, by opening in the centre"
part rulebook 46 empty "the player to move cannot win within 46 plies" "The choice: and not faster"
part rulebook win openings "the player to move wins within 61 plies" "The choice: after each of the five other openings the second player, to move, wins"
part rulebook 60 openings "the player to move cannot win within 60 plies" "The choice: and not faster"
mv "$W/proofs_54.tmp" "$W/proofs_54.txt"
