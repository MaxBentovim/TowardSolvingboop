#!/usr/bin/env bash
# Rebuilds benchmark/boop-benchmark.tsv. Solves the small versions with both engines under both rule sets and
# stops unless they agree on every position; searches the archived positions again with both; and merges
# everything (scripts/make_benchmark.py). The 5x5 board with four pieces is solved by the layered solver, src/retro.c,
# whose strategies the second engine then checks. About four hours on two cores, 4 GB of memory, 5 GB of disk.
# A step whose output is there already is skipped, so an interrupted run can be resumed. The work folder records a
# checksum of the programs and archived results that it was made from; with others the script refuses it.
#
# Usage: [JOBS=2] bash scripts/build_benchmark.sh [WORK_DIR]
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C W="${1:-benchmark-work}"
sha() { if command -v sha256sum > /dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
made_from=$(for f in src/*.c src/*.h scripts/build_benchmark.sh scripts/check_5x5_4pieces.sh scripts/make_benchmark.py scripts/keys.py \
    certificates/check_certificate.py results/*.txt; do sha "$f"; done | sha /dev/stdin)
if [ -f "$W/made-from.sha" ]; then
    [ "$(cat "$W/made-from.sha")" = "$made_from" ] || { echo "$W was made from other versions of the programs or results: use a new folder"; exit 1; }
elif [ -n "$(ls -A "$W" 2> /dev/null)" ]; then
    echo "$W is not empty, and not a work folder of this script: use a new folder"; exit 1
fi
mkdir -p "$W/tables"
echo "$made_from" > "$W/made-from.sha"
CFLAGS="-O3 -march=native"
gcc $CFLAGS -o "$W/boop_bga" src/boop.c
gcc $CFLAGS -DRULEBOOK -o "$W/boop_rulebook" src/boop.c
gcc $CFLAGS -o "$W/export_bga" src/export.c
gcc $CFLAGS -DRULEBOOK -o "$W/export_rulebook" src/export.c
gcc $CFLAGS -DRULEBOOK -o "$W/kclass_rulebook" src/kclass.c
gcc $CFLAGS -DRULEBOOK -DTURNBOUND -o "$W/wsolve_tb_rulebook" src/wsolve.c
gcc $CFLAGS -o "$W/second" src/second.c
gcc $CFLAGS -pthread -o "$W/retro_bga" src/retro.c
gcc $CFLAGS -pthread -DRULEBOOK -o "$W/retro_rulebook" src/retro.c

solve() {   # ENGINE RULES N P full|stage: every position with its value, sorted, and the fingerprint
    local out="$W/tables/$1_$2_$3$4_$5"
    [ -f "$out.sha" ] && return
    if [ "$1" = first ]; then
        "$W/export_$2" "$3" "$4" "$([ "$5" = stage ] && echo stagetable || echo table)" "$out.raw" > "$out.log" 2>&1
    else
        "$W/second" "$3" "$4" "$([ "$5" = stage ] && echo stage || echo solve)" "$2" table "$out.raw" > "$out.log" 2>&1
    fi
    sort -S 600M -o "$out.txt" "$out.raw" && rm "$out.raw"
    { sha "$out.txt"; wc -l < "$out.txt" | tr -d ' '; } > "$out.tmp" && mv "$out.tmp" "$out.sha"
}

run() {     # OUTPUT COMMAND...: runs a command into a file, once
    local out="$1"; shift
    [ -f "$out" ] || { "$@" > "$out.tmp" && mv "$out.tmp" "$out"; }
}

look() {    # ENGINE RULES DEPTH [search|deeper]: searches the positions listed for that depth
    local bits=24 kind="${4:-search}"
    local list="$W/${kind}_$3"
    [ "$3" -le 7 ] && bits=20
    [ "$3" -le 5 ] && bits=16
    if [ "$1" = first ]; then
        run "$W/first_$2_${kind}_$3.out" "$W/kclass_$2" 6 8 "$3" 100000000000 100000 $bits < "$list.keys"
    else
        run "$W/second_$2_${kind}_$3.out" "$W/second" 6 8 search "$2" "$3" $bits < "$list.txt"
    fi
}
export -f sha solve run look

{
    for v in "3 3" "3 4" "4 3" "4 4" "5 3" "6 3"; do for r in bga rulebook; do for e in first second; do echo "solve $e $r $v full"; done; done; done
    for v in "4 3" "4 4" "4 5" "4 6" "4 7" "4 8" "5 3" "5 4" "5 5" "6 3" "6 4"; do for e in first second; do echo "solve $e bga $v stage"; done; done
} | xargs -P "${JOBS:-2}" -I{} bash -euo pipefail -c '{}'
for f in "$W"/tables/first_*.sha; do
    cmp "$f" "${f/first_/second_}" || { echo "the engines disagree: $f"; exit 1; }
done
echo "both engines agree on every position of $(ls "$W"/tables/first_*.sha | wc -l) complete solutions"

for r in bga rulebook; do               # boop(5,4): retro resumes, checks its tables, and refuses those of other rules
    "$W/retro_$r" 5 4 "$W/w54_$r" 1e9 "${JOBS:-2}" > "$W/w54_$r.log" 2>&1 || { tail -n 3 "$W/w54_$r.log"; exit 1; }
done
if [ ! -f "$W/ask_54.keys" ]; then      # random positions of every layer, most from the first, which has the longest games
    for a in 0 1 2 3 4; do for b in 0 1 2 3 4; do
        "$W/retro_bga" 5 4 "$W/w54_bga" sample $a $b $((a + b == 0 ? 200000 : 2000)) $((a * 10 + b + 101))
    done; done > "$W/sample_54_bga.txt"
    "$W/retro_rulebook" 5 4 "$W/w54_rulebook" query < "$W/sample_54_bga.txt" > "$W/sample_54_rulebook.txt"
    python3 -I scripts/make_benchmark.py pick54 results "$W"
fi
for r in bga rulebook; do run "$W/value_54_$r.txt" "$W/retro_$r" 5 4 "$W/w54_$r" query < "$W/ask_54.keys"; done
[ -f "$W/proofs_54.txt" ] || bash scripts/check_5x5_4pieces.sh "$W"

[ -f "$W/search_5.txt" ] || python3 -I scripts/make_benchmark.py lists results "$W"
{
    for d in $(ls "$W" | sed -n 's/^search_\([0-9]*\)\.txt$/\1/p' | sort -n); do
        echo "look second bga $d"; echo "look second rulebook $d"; echo "look first rulebook $d"
    done
    for d in $(ls "$W" | sed -n 's/^deeper_\([0-9]*\)\.txt$/\1/p' | sort -n); do echo "look first rulebook $d deeper"; done
    echo 'run $W/forward_64.out $W/wsolve_tb_rulebook 6 4 14 100000 25'
    echo 'run $W/forward_68.out $W/wsolve_tb_rulebook 6 8 18 100000 26'
} | xargs -P "${JOBS:-2}" -I{} bash -euo pipefail -c '{}'
python3 -I scripts/make_benchmark.py found results "$W"
for d in $(ls "$W" | sed -n 's/^found_\([0-9]*\)\.txt$/\1/p' | sort -n); do look second rulebook $d found; done
python3 -I scripts/make_benchmark.py assemble results "$W" > "$W/boop-benchmark.tsv"
mv "$W/boop-benchmark.tsv" benchmark/boop-benchmark.tsv
echo "benchmark/boop-benchmark.tsv: $(grep -vc '^#' benchmark/boop-benchmark.tsv) lines"
