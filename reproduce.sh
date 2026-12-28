#!/usr/bin/env bash
# Reproduces the results of the paper "Toward Solving boop" into ./results-new, for comparison with the
# archived outputs in ./results (scripts/compare_results.py compares them at the end).
#
#   bash reproduce.sh       checks, exact counts and solutions, small-board searches, the scan of the
#                           archived game records, and the paper's tables and figure
#                           (about 20 minutes on one core, 1 GB of memory)
#   bash reproduce.sh full  also the long runs: four-piece searches, opening searches, bot ladder, loops,
#                           final-stage samples, game records, backward search and loop positions
#                           (about 9 more hours on one core, 2 GB of memory), and the layered solution of
#                           boop(5,4) (about 25 minutes on four cores, 0.5 GB of memory)
#
# reproduce_checks.sh does the same for the certificates, the benchmark and results/rules/.
#
# The layered solver (retro) uses RETRO_THREADS threads, by default all cores. Its counts of passes and
# evaluations depend on the threads' timing; its values and distances do not, and only they are compared.
#
# Needs a C compiler with unsigned __int128 (GCC or Clang), Python 3, and matplotlib for the figure only.
# Searches with a time limit stop at the depth they reach in that time, so on another machine they can
# reach a different depth; every count they report for a completed depth is deterministic. Node counts
# also depend on how the C library's qsort orders moves with equal scores: the archived ones come from
# glibc 2.39 (Ubuntu 24.04). Each step stops the script if a program or check fails.
set -euo pipefail
MODE="${1:-}"
cd "$(dirname "$0")"
OUT=results-new
mkdir -p "$OUT"
CFLAGS="-O3 -march=native"
for p in boop wsolve wsolve2 dfpn2 ladder retreat selfplay ssample kclass notriple firstmoves line replay sevencats; do
    gcc $CFLAGS -o "$p" "src/$p.c"
done
gcc $CFLAGS -DRANDDEF -o wsolve2_rand src/wsolve2.c
gcc $CFLAGS -DTURNBOUND -o wsolve_tb src/wsolve.c
gcc $CFLAGS -DTURNBOUND -o kclass_tb src/kclass.c
gcc $CFLAGS -pthread -o retro src/retro.c
RETRO_THREADS="${RETRO_THREADS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1)}"

echo "== 1. The C engine and solver against the independent Python implementation"
python3 -I scripts/crosscheck.py ./boop src | tee "$OUT/crosscheck.txt"

echo "== 2. Exact counts of candidate positions, by Burnside's lemma (about a minute)"
python3 -I scripts/count_positions.py ./notriple | tee "$OUT/count_positions.txt"

echo "== 3. Exact solutions of the full game on small boards (about 5 minutes)"
for v in "3 3" "3 4" "4 3" "4 4" "5 3" "6 3"; do ./boop $v 2>/dev/null; done \
    | tee "$OUT/exact_full.txt"

echo "== 4. Exact solutions of the final stage on small boards (about 2 minutes)"
for v in "4 3" "4 4" "4 5" "4 6" "4 7" "4 8" "5 3" "5 4" "6 3" "6 4" "5 5"; do
    ./boop $v stageall 2>/dev/null
done | tee "$OUT/exact_final_stage.txt"

echo "== 4b. The layered solver on the same small boards, against the exhaustive solver (about 10 minutes on one core)"
mkdir -p "$OUT/retro_work"
for v in "3 3" "3 4" "4 3" "4 4" "5 3" "6 3"; do
    set -- $v
    ./retro "$1" "$2" "$OUT/retro_work/w$1$2" 1e9 "$RETRO_THREADS" 2>/dev/null | grep -v '^DONE$' | grep -v '^runs '
done > "$OUT/retro_small.txt"
python3 -I scripts/compare_retro_exact.py "$OUT/retro_small.txt" results/exact_full.txt results/exact_final_stage.txt \
    results/count_positions.txt
# the same solution of boop(5,3), in runs of at most 0.3 seconds that each resume from the work folder
rm -rf "$OUT/retro_work/r53a" "$OUT/retro_work/r53b"
./retro 5 3 "$OUT/retro_work/r53a" 1e9 "$RETRO_THREADS" > "$OUT/retro_work/r53_one.txt" 2>/dev/null
n=0
while :; do
    n=$((n + 1)); s=0
    ./retro 5 3 "$OUT/retro_work/r53b" 0.3 "$RETRO_THREADS" > "$OUT/retro_work/r53_resumed.txt" 2>/dev/null || s=$?
    [ "$s" -eq 2 ] || break
done
[ "$s" -eq 0 ]
{ echo "runs: $n"
  echo "test: boop(5,3) solved in one run, and again in runs of at most 0.3 seconds, each resuming from the work folder"
  python3 -I scripts/compare_retro_runs.py "$OUT/retro_work/r53_one.txt" "$OUT/retro_work/r53_resumed.txt"; } \
    | tee "$OUT/retro_resume_5x5_3.txt"

echo "== 5. Forward search on the small boards that retrograde analysis solved"
{ ./wsolve 5 3 19 120 22; ./wsolve 6 3 15 120 22; } | tee "$OUT/forward_small.txt"
{ ./wsolve_tb 5 3 19 120 22; ./wsolve_tb 6 3 15 120 22; ./wsolve_tb 4 3 30 120 22; ./wsolve_tb 4 4 24 300 22; } \
    | tee "$OUT/forward_small_turnbound.txt"
{ ./firstmoves 5 3 25; ./firstmoves 6 3 25; } | tee "$OUT/first_moves.txt"
{ for d in 9 10 11; do ./dfpn2 6 3 "$d" 300 24; done
  for d in 13 14 15; do ./dfpn2 5 3 "$d" 300 24; done; } | tee "$OUT/dfpn_small.txt"

echo "== 6. Greedy self-play: legal placements and graduations"
for v in "4 3" "4 4" "5 3" "5 4" "6 3" "6 4" "6 8"; do ./selfplay $v 2000 1 0.2; done \
    | tee "$OUT/greedy.txt"

echo "== 6b. Forced wins within 5 plies at every position of the archived depth-3 game records, and the missed ones (about 3 minutes)"
grep -v '^G' results/game_records_depth3.txt | awk '{print $3}' | ./kclass 6 8 5 2000000 10 16 > "$OUT/scan.tmp"
grep -v '^G' results/game_records_depth3.txt | awk '{print $1, $2}' | paste -d' ' - "$OUT/scan.tmp" \
    > "$OUT/missed_wins_scan.txt"
rm "$OUT/scan.tmp"
# the positions after the missed wins in five, searched to eight plies
python3 -I scripts/missed_after.py "$OUT/missed_wins_scan.txt" > "$OUT/after.tmp"
awk '{print $3}' "$OUT/after.tmp" | ./kclass 6 8 8 50000000 20 22 > "$OUT/after_kclass.tmp"
awk '{print $1, $2}' "$OUT/after.tmp" | paste -d' ' - "$OUT/after_kclass.tmp" > "$OUT/after_missed_wins.txt"
rm "$OUT/after.tmp" "$OUT/after_kclass.tmp"
# Fig. 3: the position 41 plies before the end of game 20, the one after it, and every reply
awk '$1 == 20 && ($2 == 41 || $2 == 40) {print $2, $3}' results/game_records_depth3.txt | sort -k1,1nr \
    | awk '{print $2}' | ./line 6 8 7 replies > "$OUT/missed_win_game20.txt"
# the reversal in game 8: 8 and 7 plies before the end
for r in 8 7; do
    awk -v r=$r '$1 == 8 && ($2 == r || $2 == r - 1) {print $2, $3}' results/game_records_depth3.txt \
        | sort -k1,1nr | awk '{print $2}' | ./line 6 8 7
done > "$OUT/missed_win_game8.txt"
# the second reversal, in game 27: 10 and 9 plies before the end
for r in 10 9; do
    awk -v r=$r '$1 == 27 && ($2 == r || $2 == r - 1) {print $2, $3}' results/game_records_depth3.txt \
        | sort -k1,1nr | awk '{print $2}' | ./line 6 8 9
done > "$OUT/missed_win_game27.txt"
# a cycle in the final stage of game 8, after ply 53, and the values of its two positions
K5=$(awk '$1 == 8 && $2 == 5 {print $3}' results/game_records_depth3.txt)
{ printf "%s\nC b6\nC a5\nC b6\nC a5\n" "$K5" | ./replay 6 8
  echo "the two positions of the cycle, searched to eight plies:"
  printf "%s\n%s\n" "$K5" "$(printf "%s\nC b6\n" "$K5" | ./replay 6 8 | awk '/cat on b6/ && !k {k = $NF} END {print k}')" \
      | ./kclass 6 8 8 50000000 20 22
} > "$OUT/final_stage_cycle.txt"

echo "== 6b'. Proposition 2: a million random final-stage positions on each of five boards (seconds)"
{ ./sevencats 6 8 1000000 1; ./sevencats 5 5 1000000 2; ./sevencats 5 4 1000000 3; ./sevencats 4 4 1000000 4
  ./sevencats 4 5 1000000 5 || true; } | tee "$OUT/seven_cats_check.txt"

echo "== 6c. The positions of the final-stage samples, by key (a few seconds)"
KEYS_ONLY=1 ./ssample 6 8 400 7 15 3000000 20 > "$OUT/final_stage_uniform_6x6_keys.txt"
KEYS_ONLY=1 ./ssample 5 4 300 1 15 3000000 20 > "$OUT/final_stage_uniform_5x5_4cats_keys.txt"
KEYS_ONLY=1 ./ssample 5 5 300 3 15 3000000 20 > "$OUT/final_stage_uniform_5x5_5cats_keys.txt"
for t in $(seq 0 14); do a=$((t / 2)); b=$((t - a)); n=12; [ "$t" -le 1 ] && n=1
    KEYS_ONLY=1 ./ssample 6 8 "$n" $((100 + t)) 13 2000000 10 "$a" "$b"; done > "$OUT/final_stage_strata_6x6_keys.txt"

echo "== 6d. Move ordering: the defender's history scores changed before the iteration at depth 14"
{ echo "history unchanged"; ./wsolve_tb 6 8 14 150 26 | tail -2
  echo "HISTORY_EDIT=clear before depth 14"; HISTORY_AT=14 HISTORY_EDIT=clear ./wsolve_tb 6 8 14 150 26 | tail -2
  echo "HISTORY_EDIT=swap before depth 14"; HISTORY_AT=14 HISTORY_EDIT=swap ./wsolve_tb 6 8 14 150 26 | tail -2
} | tee "$OUT/ordering_history.txt"

if [ "$MODE" = "full" ]; then
    echo "== 6e. The positions still open after the eight-ply follow-up, searched to ten plies (about 2 hours)"
    awk '$4 == "OPEN"' results/after_missed_wins.txt > "$OUT/open.tmp"
    awk '!($1 == 9 && $2 == 14)' "$OUT/open.tmp" > "$OUT/open19.tmp"
    awk '$1 == 9 && $2 == 14' "$OUT/open.tmp" > "$OUT/open1.tmp"
    { awk '{print $3}' "$OUT/open19.tmp" | ./kclass 6 8 10 2000000000 600 24 | paste -d' ' <(awk '{print $1, $2}' "$OUT/open19.tmp") -
      awk '{print $3}' "$OUT/open1.tmp" | ./kclass_tb 6 8 10 20000000000 5400 25 | paste -d' ' <(awk '{print $1, $2}' "$OUT/open1.tmp") -
    } > "$OUT/after_missed_wins_10.txt"
    rm "$OUT/open.tmp" "$OUT/open19.tmp" "$OUT/open1.tmp"

    echo "== 7. Four pieces a player: forced-win searches (about 2 hours)"
    { ./wsolve 5 4 22 3000 26; ./wsolve 6 4 19 1500 26; } | tee "$OUT/forward_four_pieces.txt"
    ./wsolve_tb 5 4 25 2400 26 | tee "$OUT/forward_four_pieces_turnbound.txt"

    echo "== 8. Search from the opening of the real game (about 80 minutes)"
    ./wsolve_tb 6 8 18 7200 26 | tee "$OUT/opening_turnbound.txt"
    ./wsolve 6 8 15 1500 25 | tee "$OUT/opening_alphabeta.txt"
    ./wsolve2 6 8 16 2400 26 99 | tee "$OUT/opening_refined.txt"
    ./wsolve2_rand 6 8 11 300 25 99 | tee "$OUT/opening_random_order.txt"
    { for d in 7 8 9 10 11; do ./dfpn2 6 8 "$d" 300 26; done; } | tee "$OUT/opening_dfpn.txt"
    { for e in 0 25 50 100; do for d in 9 10; do echo "eps=$e init_div=8 rank=0"; ./dfpn2 6 8 "$d" 120 26 "$e" 8 0; done; done
      for i in 4 16; do for d in 9 10; do echo "eps=25 init_div=$i rank=0"; ./dfpn2 6 8 "$d" 120 26 25 "$i" 0; done; done
      for r in 4 16 64; do for d in 9 10; do echo "eps=25 init_div=8 rank=$r"; ./dfpn2 6 8 "$d" 120 26 25 8 "$r"; done; done; } \
        | tee "$OUT/dfpn_settings.txt"

    echo "== 9. Bot ladder and loops (about 40 minutes)"
    { ./ladder 6 8 selfplay 1 2000 11
      ./ladder 6 8 selfplay 2 2000 12
      ./ladder 6 8 selfplay 3 1000 13
      ./ladder 6 8 match 2 1 400 21
      ./ladder 6 8 match 3 2 300 22
      ./ladder 6 8 selfplay 4 200 14
      ./ladder 6 8 match 4 3 60 23
      ./ladder 6 8 selfplay 4 60 41
      LOOPLOG=1 ./ladder 6 8 selfplay 2 1500 77 2> "$OUT/loops.txt"; } | tee "$OUT/ladder.txt"

    echo "== 10. The final stage of the real game, sampled (about 30 minutes)"
    ./ssample 6 8 400 7 15 3000000 20 > "$OUT/final_stage_uniform_6x6.txt"
    ./ssample 5 4 300 1 15 3000000 20 > "$OUT/final_stage_uniform_5x5_4cats.txt"
    ./ssample 5 5 300 3 15 3000000 20 > "$OUT/final_stage_uniform_5x5_5cats.txt"
    for t in $(seq 0 14); do a=$((t / 2)); b=$((t - a)); n=12; [ "$t" -le 1 ] && n=1
        ./ssample 6 8 "$n" $((100 + t)) 13 2000000 10 "$a" "$b"; done > "$OUT/final_stage_strata_6x6.txt"

    echo "== 11. Game records, backward search and df-pn near the end of games (about an hour)"
    ./ladder 6 8 selfplay 3 80 99 "$OUT/game_records_depth3.txt" > "$OUT/game_records_depth3_summary.txt"
    grep -v '^G' "$OUT/game_records_depth3.txt" | sort -k1,1n -k2,2n | awk '$1 < 15' \
        | ./retreat 6 8 100000000 20 21 > "$OUT/backward.txt"
    python3 -I scripts/dfpn_vs_alphabeta.py ./dfpn2 results > "$OUT/dfpn_vs_alphabeta.txt"

    echo "== 12. Loop positions: a short search, then a long one for those left open (about 2.5 hours)"
    ./kclass 6 8 15 100000000000 10 < results/loop_positions.txt > "$OUT/loop_positions_quick.txt"
    awk '$2 != "WIN" && $2 != "LOSS" {print $1}' "$OUT/loop_positions_quick.txt" > "$OUT/loop_positions_open.txt"
    ./kclass 6 8 17 100000000000 190 25 < "$OUT/loop_positions_open.txt" > "$OUT/loop_positions_deep.txt"

    echo "== 13. The layered solution of boop(5,4) (about 25 minutes on four cores, 0.5 GB of memory)"
    W="$OUT/retro_work/w54"
    ./retro 5 4 "$W" 1e9 "$RETRO_THREADS" 2> "$OUT/retro_5x5_4pieces_passes.log" > /dev/null
    cp "$W/summary.txt" "$OUT/retro_5x5_4pieces.txt"
    tail -n 6 "$OUT/retro_5x5_4pieces.txt"
    ./retro 5 4 "$W" pv > "$OUT/retro_5x5_4pieces_pv.txt"
    { ./retro 5 3 "$OUT/retro_work/w53" proof; ./retro 6 3 "$OUT/retro_work/w63" proof; ./retro 5 4 "$W" proof; } \
        | tee "$OUT/retro_proofs.txt"
    # 40 random candidates of each layer, searched forward: in each quarter of the list, the first 50 to
    # nine plies (2 million nodes, 3 seconds), the others to seven (400,000 nodes, 1 second)
    for a in 0 1 2 3 4; do for b in 0 1 2 3 4; do
        ./retro 5 4 "$W" sample "$a" "$b" 40 $((a * 10 + b + 1)); done; done > "$OUT/retro_5x5_4pieces_samples.txt"
    awk '{print $1}' "$OUT/retro_5x5_4pieces_samples.txt" > "$OUT/retro_work/keys.txt"
    { awk '(NR - 1) % 250 < 50' "$OUT/retro_work/keys.txt" | ./kclass 5 4 9 2000000 3 20
      awk '(NR - 1) % 250 >= 50' "$OUT/retro_work/keys.txt" | ./kclass 5 4 7 400000 1 20; } \
        > "$OUT/retro_5x5_4pieces_kclass.txt"
    python3 -I scripts/check_retro_forward.py "$OUT/retro_5x5_4pieces_samples.txt" "$OUT/retro_5x5_4pieces_kclass.txt" \
        | tee "$OUT/retro_5x5_4pieces_forward_check.txt"
fi

echo "== Tables, numbers and figure of the paper, from the archived outputs"
mkdir -p "$OUT/paper"
python3 -I scripts/make_tables.py results "$OUT/paper" > "$OUT/paper/numbers.txt"
for f in paper/tab_*.tex paper/numbers.tex; do cmp -s "$f" "$OUT/paper/$(basename "$f")" \
    || { echo "differs from the paper: $f"; exit 1; }; done
echo "tables and numbers.tex match paper/"
python3 -I scripts/check_paper.py results paper/boop.tex | tee "$OUT/check_paper.txt"
if python3 -c 'import matplotlib' 2>/dev/null; then
    python3 scripts/make_figure.py results "$OUT/paper/figure2.pdf"
fi
python3 -I scripts/compare_results.py results "$OUT" "${MODE:-quick}"
