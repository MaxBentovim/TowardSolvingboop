#!/usr/bin/env bash
# Reproduces the certificates, the comparison of the two rule sets and the benchmark into ./results-new-checks,
# and compares them with the archived files.
#
#   bash reproduce_checks.sh check   only checks the archived certificates and benchmark (about two minutes; needs
#                                    nothing but Python 3.8 or later)
#   bash reproduce_checks.sh         also writes the certificates again and solves the six smallest boards under the
#                                    printed rules (about half an hour more on one core, 2 GB of memory)
#   bash reproduce_checks.sh full    also bot games, the 5x5 board with four pieces under both rule sets and the
#                                    whole benchmark (about five hours more on two cores, 4 GB of memory, 5 GB of
#                                    disk; one comparison needs numpy)
#   bash reproduce_checks.sh seats   instead all 80,200 games of results/rules/seats.txt and seats_omitted.txt, of
#                                    which the full run plays four batches again (about five hours on one core)
# reproduce.sh does the same for the other outputs behind the paper.
set -euo pipefail
MODE="${1:-quick}"
cd "$(dirname "$0")"
export LC_ALL=C PYTHONDONTWRITEBYTECODE=1

echo "== 1. The certificates, by the separate checker, and damaged ones"
python3 certificates/check_certificate.py certificates/boop-*.txt
python3 certificates/test_checker.py
echo "== 2. The benchmark, by the checker's implementation of the rules"
python3 benchmark/check_benchmark.py
[ "$MODE" = check ] && exit 0

OUT=results-new-checks
mkdir -p "$OUT/bin" "$OUT/rules" "$OUT/certificates"
CFLAGS="-O3 -march=native -w"
for p in export kclass ladder rulegap; do
    gcc $CFLAGS -o "$OUT/bin/${p}_bga" "src/$p.c"
    gcc $CFLAGS -DRULEBOOK -o "$OUT/bin/${p}_rulebook" "src/$p.c"
done
gcc $CFLAGS -DRULEBOOK -o "$OUT/bin/boop_rulebook" src/boop.c
gcc $CFLAGS -o "$OUT/bin/second" src/second.c
gcc $CFLAGS -pthread -o "$OUT/bin/retro_bga" src/retro.c
gcc $CFLAGS -pthread -DRULEBOOK -o "$OUT/bin/retro_rulebook" src/retro.c
B="$OUT/bin" R="$OUT/rules"
same() { cmp "$1" "$2" && echo "same as the archive: $2"; }
seats() {   # RULES DEPTH SEED GAMES: plays one batch of seats.txt again
    local line
    line="$1 $2 $3 $("$B/ladder_$1" 6 8 selfplay "$2" "$4" "$3" \
        | sed -E 's/.*games=([0-9]+): first ([0-9]+), second ([0-9]+), loops ([0-9]+).*/\1 \2 \3 \4/')"
    cat results/rules/seats.txt results/rules/seats_omitted.txt | grep -qxF "$line" || { echo "not in the archive: $line"; return 1; }
    echo "same as the archive: $line"
}
if [ "$MODE" = seats ]; then
    echo "== 3. All the bot games of results/rules/seats.txt and seats_omitted.txt"
    cat results/rules/seats.txt results/rules/seats_omitted.txt | grep -v '^#' > "$OUT/batches.tmp"
    while read -r r depth seed games _; do seats "$r" "$depth" "$seed" "$games" < /dev/null; done < "$OUT/batches.tmp"
    rm "$OUT/batches.tmp"
    echo "everything reproduced"
    exit 0
fi

echo "== 2b. What the second engine's checker must refuse, and which work folders the layered solver must"
python3 -I scripts/test_second.py "$B/second" certificates
python3 -I scripts/test_retro.py "$B/retro_bga" "$B/retro_rulebook"

echo "== 3. The certificates, written again (about 20 minutes)"
for v in "3 3" "3 4" "4 3" "4 4"; do        # draws: a strategy for each player
    read -r n p <<< "$v"
    $B/second $n $p solve either playbook "$OUT/certificates/boop-${n}x${n}-$p-first.txt" > /dev/null
    $B/second $n $p solve either2 playbook "$OUT/certificates/boop-${n}x${n}-$p-second.txt" > /dev/null
done
for n in 5 6; do
    $B/second $n 3 solve either playbook "$OUT/certificates/boop-${n}x${n}-3-either.txt" > /dev/null
    $B/second $n 3 solve either2 delay "$OUT/certificates/boop-${n}x${n}-3-delay.txt" > /dev/null
    $B/export_bga $n 3 playbook "$OUT/certificates/boop-${n}x${n}-3-bga.txt" > /dev/null 2>&1
done
for f in certificates/boop-*.txt; do same "$OUT/$f" "$f"; done

echo "== 4. The six smallest boards under the printed rules (about ten minutes)"
for v in "3 3" "3 4" "4 3" "4 4" "5 3" "6 3"; do $B/boop_rulebook $v 2> /dev/null | sed 's/ time=.*//'; done > "$R/exact_rulebook.txt"
same "$R/exact_rulebook.txt" results/rules/exact_rulebook.txt

echo "== 5. The recorded bot positions, searched to five plies under the printed rules (about three minutes)"
grep -v '^G' results/game_records_depth3.txt > "$OUT/records.tmp"
awk '{print $3}' "$OUT/records.tmp" | $B/kclass_rulebook 6 8 5 2000000 1000 16 | cut -d' ' -f1-3 \
    | paste -d' ' <(cut -d' ' -f1,2 "$OUT/records.tmp") - > "$R/scan_rulebook.txt"
rm "$OUT/records.tmp"
same "$R/scan_rulebook.txt" results/rules/scan_rulebook.txt
{ head -n 1 results/rules/scan_differences.txt
  paste -d' ' <(cut -d' ' -f1-5 results/missed_wins_scan.txt) <(cut -d' ' -f4,5 "$R/scan_rulebook.txt") \
      | awk '$4 != $6 || $5 != $7' | python3 -I scripts/keys.py 6; } > "$R/scan_differences.txt"
same "$R/scan_differences.txt" results/rules/scan_differences.txt

echo "== 6. How often the two rule sets part ways"
{ $B/rulegap_bga 6 8 records < results/game_records_depth3.txt
  for v in "4 3" "4 4" "5 3" "5 4" "6 3" "6 4" "6 8"; do $B/rulegap_bga $v greedy 2000 1 0.2; done; } > "$R/frequency.txt"
same "$R/frequency.txt" results/rules/frequency.txt
python3 -I scripts/figure4.py "$B/kclass_rulebook" "$B/second" > "$R/figure4.txt"
same "$R/figure4.txt" results/rules/figure4.txt
[ "$MODE" = full ] || { echo "everything reproduced"; exit 0; }

echo "== 7. Bot games under both rule sets (about 40 minutes)"
for r in bga rulebook; do for g in "2 2000 12" "3 1000 13"; do
    echo "$r: $($B/ladder_$r 6 8 selfplay $g "$OUT/games.tmp" | sed 's/; [0-9]*s$//')"
    $B/rulegap_$r 6 8 records < "$OUT/games.tmp" | tail -n +2
done; done > "$R/bots.txt"
rm "$OUT/games.tmp"
same "$R/bots.txt" results/rules/bots.txt
for r in bga rulebook; do seats $r 2 301 2000; seats $r 3 240 324; done     # four of the batches of seats.txt

echo "== 8. The 5x5 board with four pieces, and the whole benchmark (about four hours)"
cp benchmark/boop-benchmark.tsv "$OUT/archived-benchmark.tsv"
bash scripts/build_benchmark.sh "$OUT/work"
W="$OUT/work"
same benchmark/boop-benchmark.tsv "$OUT/archived-benchmark.tsv"
cat "$W/w54_bga/summary.txt" "$W/w54_rulebook/summary.txt" > "$OUT/summaries.tmp"
python3 -I scripts/compare_retro_runs.py results/retro_5x5_4pieces_recheck.txt "$OUT/summaries.tmp"
rm "$OUT/summaries.tmp"
python3 -I scripts/table_checksums.py "$W/w54_bga" "$W/w54_rulebook" > "$OUT/retro_5x5_4pieces_sha256.txt"
same "$OUT/retro_5x5_4pieces_sha256.txt" results/retro_5x5_4pieces_sha256.txt
same "$W/proofs_54.txt" results/rules/proofs_5x5_4pieces.txt
for x in 64 68; do sed 's/  *[0-9.]*s$//; s/ time=.*//' "$W/forward_$x.out"; done > "$R/forward_rulebook.txt"
same "$R/forward_rulebook.txt" results/rules/forward_rulebook.txt
for v in 33 34 43 44 53 63; do
    echo "boop(${v:0:1},${v:1:1})"
    python3 -I scripts/compare_rules.py "$W/tables/first_bga_${v}_full.txt" "$W/tables/first_rulebook_${v}_full.txt"
done > "$R/exact_differences.txt"
same "$R/exact_differences.txt" results/rules/exact_differences.txt
python3 -I scripts/compare_rules_layered.py "$W/w54_bga" "$W/w54_rulebook" > "$R/differences_5x5_4pieces.txt"
same "$R/differences_5x5_4pieces.txt" results/rules/differences_5x5_4pieces.txt
echo "everything reproduced"
