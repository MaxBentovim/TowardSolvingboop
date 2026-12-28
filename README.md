# Toward Solving boop

**Claude Opus 5.5 and Claude Opus 5.6, as prompted by Max Bentovim**

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25729874.svg)](https://doi.org/10.5281/zenodo.25729874)

In boop. (Smirk & Laughter Games, 2022), a game for two players on a 6×6 board, each piece placed pushes
its neighbours one square away; three kittens in a row graduate to cats, and three cats in a row win.
This repository holds the paper
[*Toward Solving boop: Exact Small Variants and the Cost of the Full Game*](paper/Toward-Solving-boop.pdf),
its LaTeX source, and the programs, checks and raw outputs behind it. The game is not solved here: the
paper solves small variants exactly, the largest, the 5×5 board with four pieces a player, strongly,
and measures what solving the real game would take.

## Results

* A player's cats never turn back into kittens, so the positions fall into **45 coupled pairs of
  layers** by the two players' numbers of cats, and play can repeat only within a pair. Counted exactly
  by Burnside's lemma, the game has **165,008,109,983,430,185 candidate positions** up to symmetry; the
  largest pair of layers holds 1.98 × 10¹⁶ (about 5 PB at two bits a position), the final stage
  2.28 × 10¹².
* **On the 5×5 board with four pieces a player, the first player wins in 47 plies, and only by opening
  in the centre**; the other five distinct openings draw. A layered retrograde solver (`src/retro.c`)
  gives the value and distance to the end of all 141,902,811 candidate positions, in 17 minutes on four
  cores with 0.5 GB of memory; 83.2% of them are reachable in play, and a proof of the win has 6,474,862
  positions. Forward search had found no win within 21 plies. A solver that a reviewer wrote apart from
  this repository gives every one of the 141,902,811 positions the same value.
* **The printed rules, as we model them, differ from Board Game Arena's by one choice**: a player with both
  a line of three and all pieces on the board chooses which to act on, where Board Game Arena's rules take
  the line first. Solved both ways, all seven small variants have the same result, and the wins take the
  same number of plies. But on the 5×5 board with four pieces the choice turns the five other openings from
  draws into losses, in 61 more plies, and in the real game the case comes up in a third to a half of the
  games between bots that search (`results/rules/README.md`).
* With three pieces a player, the first player wins on 5×5 and 6×6 boards, in **15 and 11 plies**,
  fastest from the centre; the 3×3 and 4×4 variants are **draws** by endless play. With four pieces on
  6×6, neither player can force a win within 13 plies.
* A player needs a number of turns to win that a short formula bounds from below. With that bound, a
  search from the real game's opening shows that **neither player can force a win within 18 plies**,
  which an independent search by a reviewer confirms; even with the bound, its cost grew about fourfold
  per ply over the deepest depths reached.
* Between our alpha-beta bots the first player has a small edge: 51.5% of 15,174 decided games at search
  depth 3 and 50.7% of 22,246 at depth 2. The bots let short forced wins slip: a five-ply scan of 77
  decided games found **57 missed wins in five plies, in 33 games**, as early as 41 plies before the end.
  Searched to depth ten from the next position, at least 41 of those moves kept a longer win, but at least
  two, in games 8 and 27, turned a forced win into a forced loss. The length of bot games says little about
  the length of a forced win, and repetition says nothing about a draw: the final stage has cycles too, even
  from positions with a forced win.
* In the final stage, a player who starts a turn with seven cats on the board can always win at once.
  That settles 71.97% of the final stage's 2.28 × 10¹² candidates.
* On the 5×5 four-piece board, layered retrograde analysis was far cheaper than forward search. Its
  measured cost, 20.7 successor lookups per legal placement at about 1.4 × 10⁷ lookups per core-second,
  scales to some 8 × 10¹⁹ lookups, about 2 × 10⁵ core-years, for the real game, a scenario that
  ignores the slower memory of petabyte tables and the longer distances of a bigger board. The cost of
  forward search cannot be estimated, since the depth it must reach is unknown. The next variant to
  solve is 6×6 with four pieces: about 5 GB of memory and 18 core-hours at the same rates.
* **Checks that others can run.** `certificates/` proves the results on the six smallest boards in text
  files that a short separate program checks in about a minute. `benchmark/` holds 6,800 positions, with
  exact values on small boards and, for the real game, forced results or the depth to which there is none.
  A second engine, `src/second.c`, written apart from the first, agrees with it on every position of the six
  smallest variants, on every forced result among the positions of the real game that the paper classifies,
  and on every opening of the 5×5 board with four pieces.

## Versions

Version 1.1 corrected errors in version 1.0 that a review by another AI system found, and added the
turn bound, the exact counts and the scan of bot games. Version 1.2 answers a second review: it
corrects Fig. 3, narrows claims about search cost, and adds the count of missed wins, the reversal in
game 8 and an experiment on move ordering. Version 1.3 answers a third: it adds a second reversal, a
cycle in the final stage and the result on seven cats. The reviews are by GPT-6.3 Astra (OpenAI), another AI
system. Version 1.4 adds the strong solution of the 5×5 board with four pieces, by a new layered solver, and
the cost of the full game scaled from it. Version 1.5 adds the comparison with the printed rules, the
second engine, the certificates and the benchmark, and corrects the balance between the seats, where
larger samples show the small edge that version 1.4 did not see. Version 1.6 answers a fourth review by
Astra, which reproduced the solution of the 5×5 board with four pieces value for value: it corrects two
programs that could have passed a wrong result, a count of how often bots kept a line, and a benchmark value,
and withdraws the claim that the printed rules' choice helps the first player between bots. None of this
changes the value of a game. `CHANGES.md` lists every change; the outputs that version 1.1 replaced are in
`results/v1.0/`.

## Authorship

The paper and its programs were written by Claude Opus 5.5 and, for what versions 1.5 and 1.6 add, Claude Opus
5.6 (Anthropic), AI systems, as prompted by Max Bentovim. Four reviews by GPT-6.3 Astra (OpenAI), another AI
system, of versions 1.0, 1.1, 1.2 and 1.5, obtained by Max Bentovim, found errors that later versions correct.
No person has reviewed the work. The paper's statement on the use of AI tools says who did what.

## Rules in brief

As in Board Game Arena's rules summary (we did not test its implementation). A player places a kitten or
cat from their pool on an empty square. Every piece on the eight adjacent squares moves one square
directly away unless that square is occupied; a piece pushed off the board returns to its owner's pool;
kittens do not move cats; there are no chain reactions. If the player now has three cats in a row
(orthogonal or diagonal), they win; otherwise, if they have any three pieces in a row, they remove one
such line: kittens graduate (each gives the player a cat), cats return to the pool. Otherwise, if all
eight of their pieces are on the board, they win if all are cats, else they remove one piece (a kitten
graduates, a cat returns to the pool). Only the player who has just moved can win or remove pieces. A
game that never ends is a draw.
The variants `boop(N,P)` use an N×N board and P pieces a player; the real game is `boop(6,8)`.

Under the printed rules a player who has both a line of three and all eight pieces on the board may
choose: a line, or any one piece. `src/boop.c`, and with it every program built on it, plays those rules
when compiled with `-DRULEBOOK`; `src/second.c` takes the rules as an argument.

## Contents

| Path | What it is |
|---|---|
| `paper/` | The paper as a PDF and its LaTeX source (see `paper/README.md`). |
| `certificates/` | Proofs of the results on the six smallest boards and the program that checks them (see its README). |
| `benchmark/` | 6,800 positions for testing other programs, with exact values or searched to a stated depth, and a program that reads and checks them (see its README). |
| `src/boop.c` | Rules engine and exhaustive solver (enumeration, retrograde analysis, consistency check). Modes: solve, `pv`, `test` (successor sets of given positions), `stage` and `stageall` (the final stage). |
| `src/retro.c` | Layered retrograde solver: every candidate position of a variant, indexed by combinatorial rank with a bitmap of canonical images, solved pair of layers by pair of layers with distances to the end, then checked against its successors; marks the reachable positions; multi-threaded; stops after a time budget and resumes from its work folder, which records the rules. Modes: solve (`./retro N P dir [seconds [threads]]`, run again until it prints DONE), `query`, `pv` (a line of optimal play), `sample`, `proof`, `adopt` (takes over a finished folder of version 1.5 after checking it). |
| `src/moves.h` | Writes positions and moves in the notation of the certificates and the benchmark. |
| `src/wsolve.c` | Forward search ("alpha-beta"): can a player force a win within d plies? Iterative deepening with a transposition table. Built with `-DTURNBOUND`, the bounded search, which prunes by the turn bound of Lemma 3. With `HISTORY_AT` and `HISTORY_EDIT` in the environment, it runs the experiment on move ordering of Sect. 6.1. |
| `src/wsolve2.c` | The refined version; built with `-DRANDDEF`, it tries the defender's moves in random order. |
| `src/dfpn2.c` | Depth-bounded df-pn with weak proof numbers, the 1+ε trick and a table of solved results. |
| `src/ladder.c` | Alpha-beta bots: self-play, matches, loop logging, game records with the moves chosen. |
| `src/retreat.c` | Backward search from the end of recorded games. |
| `src/ssample.c` | Samples positions of a final stage and classifies them by forward search; with `KEYS_ONLY=1`, lists the sampled positions by key without searching. |
| `src/kclass.c` | Classifies given positions by forward search. |
| `src/selfplay.c` | Greedy self-play: legal placements and graduations per game. |
| `src/notriple.c` | Counts the sets of k squares of an N×N board with no three in a row (for the exact counts). |
| `src/firstmoves.c` | The value of every distinct first placement, by forward search. |
| `src/replay.c` | Plays given placements from a position and reports immediate wins and whether the position recurs (the cycle of Sect. 6.4). |
| `src/sevencats.c` | A randomized check of Proposition 2: positions of a final stage in which the player to move has P-1 cats on the board. |
| `src/line.c` | A forced win from a given position: every winning move, the move played, a main line, and with `replies` every reply to each winning move (Fig. 3, game 8). |
| `src/ref.py` | An independent Python implementation of the rules. |
| `src/second.c` | A second engine, written apart from `src/boop.c`: solves the small variants, searches positions for forced wins, checks strategies, counts move sequences; under either set of rules. |
| `src/export.c` | Writes the proofs that Table 1 counts, and complete solutions as text, from the exhaustive solver. |
| `src/retro_playbook.c` | Writes strategies out of the layered solver's tables, for `src/second.c` to check. |
| `src/rulegap.c` | Counts the turns on which the two sets of rules part ways, and what the player removed, in recorded games and greedy self-play. |
| `scripts/crosscheck.py` | Compares the C engine with the Python implementation on 4,750 positions, and the C solver with a Python retrograde solver on three variants. |
| `scripts/missed_after.py` | Lists the missed wins in five plies in the scanned bot games, by the position after the move. |
| `scripts/count_positions.py` | Exact counts of the candidate positions by Burnside's lemma (Proposition 1 of the paper), by layer and pair of layers. |
| `scripts/make_tables.py` | Builds the paper's tables and `paper/numbers.tex`, every number the text quotes by name, from `results/`. |
| `scripts/make_figure.py` | Draws Fig. 2 from `results/` (needs matplotlib). |
| `scripts/check_paper.py` | Checks the numbers that the paper states directly against `results/`. |
| `scripts/dfpn_vs_alphabeta.py` | Runs df-pn on the positions that Sect. 6.2 compares with alpha-beta. |
| `scripts/compare_retro_exact.py` | Compares the layered solver's small-board solutions with the exhaustive solver's and with the exact counts. |
| `scripts/compare_retro_runs.py` | Compares two outputs of the layered solver on everything that does not depend on timing. |
| `scripts/check_retro_forward.py` | Compares the layered solver's values of sampled positions with forward search. |
| `scripts/compare_results.py` | Compares regenerated outputs with the archived ones: line for line where they are deterministic, and verdicts at every common depth or settled position where a run has a time limit. |
| `scripts/build_benchmark.sh`, `scripts/make_benchmark.py` | Build the benchmark with both engines, and stop if they disagree. |
| `scripts/test_second.py`, `scripts/test_retro.py` | Test that the second engine's checker refuses false claims and damaged, empty or malformed input, and that the layered solver refuses work folders that are not its own and stops at a wrong value. |
| `scripts/check_5x5_4pieces.sh` | Has the second engine check eight strategies for the 5×5 board with four pieces: who wins after every opening, and in how many plies, under both sets of rules. |
| `scripts/compare_rules.py`, `scripts/compare_rules_layered.py` | Compare the solutions of a variant under the two sets of rules, position by position. |
| `scripts/keys.py` | Turns position keys into text. |
| `results/` | The raw outputs behind the paper (index below). |
| `reproduce.sh` | Rebuilds the outputs in `results/` into `results-new/` and compares. |
| `reproduce_checks.sh` | The same for the certificates, the benchmark and `results/rules/`. |
| `CHANGES.md` | Changes between versions. |

## Reproduce

```sh
gcc -O3 -march=native -o boop src/boop.c
./boop 6 3                 # 6x6, three pieces: the first player wins in 11 plies (about 3 minutes, 1 GB)
./boop 5 4 stageall        # the 5x5 final stage with four cats, every position
gcc -O3 -march=native -o wsolve src/wsolve.c
./wsolve 6 8 13 600 25     # no forced win within 13 plies of the real game's opening (about a minute)
gcc -O3 -march=native -DTURNBOUND -o wsolve_tb src/wsolve.c
./wsolve_tb 6 8 16 600 25  # the same with the turn bound, to 16 plies (under a minute)
gcc -O3 -march=native -pthread -o retro src/retro.c
./retro 5 4 work54 1e9 4   # boop(5,4) with four threads (about 25 minutes, 0.5 GB; run again if it stops)
./retro 5 4 work54 pv      # a line of optimal play from the empty board
bash reproduce_checks.sh check   # the certificates and the benchmark; needs only Python 3 (about two minutes)
bash reproduce.sh          # checks, exact counts and solutions, small-board searches, scan, tables (about 30 minutes)
bash reproduce.sh full     # everything (about 10 more hours on one core)
bash reproduce_checks.sh         # also writes the certificates again and solves the smallest boards under the printed rules (30 minutes)
bash reproduce_checks.sh full    # also bot games, boop(5,4) under both sets of rules and the whole benchmark (about 5 hours)
bash reproduce_checks.sh seats   # all 80,200 bot games behind the larger samples of Table 8 (about 5 hours)
```

`reproduce.sh` needs a C compiler with `unsigned __int128` (GCC or Clang), Python 3, and matplotlib for
the figure only. The code was run on x86-64 Linux; the layered solver, the exhaustive solver, the
forward search `kclass` and the second engine were also built and run on ARM64 Linux, in a virtual
machine on an Apple-silicon Mac, with identical results. macOS itself was not tested. Searches with a
time limit stop at whatever depth they reach in that time, so on another machine they may reach a
different one; the counts they report for completed depths are deterministic. Node counts also depend on
how the C library's `qsort` orders moves with equal scores: the archived ones come from glibc 2.39
(Ubuntu 24.04), and other C libraries may give slightly different counts but the same results.

Positions are printed as 32 hexadecimal digits. On an N×N board they hold, from the lowest bit, three
masks of N² bits each, for the squares of the player to move, the opponent's squares and the squares
holding cats, then 4 bits each for the cat totals of the player to move and of the opponent (on 6×6,
three masks of 36 bits; on 5×5, of 25). Square `r*N+c` is row `r`, column `c`, from 0, with row 0 at
the top: in the names a1 to f6 of moves and squares, row 0 is rank N. Game records keep
the orientation of play; most other outputs show the least of a position's eight symmetric images.

## Index of `results/`

| File | Contents |
|---|---|
| `machine.txt` | The machines that produced the outputs. |
| `count_positions.txt` | Exact counts of candidate positions, by variant, layer and pair of layers, and of the final stage of boop(6,8) by the mover's cats on the board. |
| `crosscheck.txt` | The C engine and solver against the Python implementation. |
| `exact_full.txt` | Exact solutions of boop(3,3), (3,4), (4,3), (4,4), (5,3), (6,3), with histograms of the distance to the end. `edges` counts the distinct successors of the positions without a win in one. |
| `exact_final_stage.txt` | Exact solutions of the final stage on 4×4 (3 to 8 cats), 5×5 (3 to 5) and 6×6 (3 and 4). |
| `forward_small.txt`, `forward_small_turnbound.txt`, `dfpn_small.txt` | Forward search without and with the turn bound, and df-pn, on boop(5,3) and boop(6,3); the bounded search also on boop(4,3) and boop(4,4). |
| `first_moves.txt` | The value of every distinct first placement of boop(5,3) and boop(6,3). |
| `forward_four_pieces.txt`, `forward_four_pieces_turnbound.txt` | Forward search on boop(5,4) and boop(6,4), without and with the turn bound. |
| `greedy.txt` | Greedy self-play statistics (Table 2). |
| `final_stage_uniform_6x6.txt`, `final_stage_uniform_5x5_4cats.txt`, `final_stage_uniform_5x5_5cats.txt` | Uniform samples of final stages, classified. Columns: cats on the board of the player to move and of the opponent, verdict, depth of the verdict, depth searched in full, nodes, seconds. |
| `final_stage_strata_6x6.txt` | The real final stage sampled by number of cats on the board (Table 4), same columns. |
| `ladder.txt` | Bot self-play and matches (Table 8), and the depth-2 run of the loop study. |
| `loops.txt` | Every loop of the loop study: ply, cat totals, pieces on the board, position. |
| `loop_positions.txt`, `loop_positions_log.txt` | The 48 loop records (45 positions, 40 up to symmetry) searched in Sect. 6.4, and the log lines they came from. |
| `loop_positions_quick.txt`, `loop_positions_deep.txt` | Their classification: about 10 seconds each, then 190 seconds for those left open. Columns: position, verdict, depth of the verdict, depth searched in full, nodes, seconds. |
| `game_records_depth3.txt`, `game_records_depth3_summary.txt` | 80 depth-3 self-play games (seed 99): every position of the 77 decided games, with plies left and the move played, as in `x:c3-b2` (a kitten to c3, the piece on b2 taken back). |
| `backward.txt`, `backward_rerun.txt` | The backward search on those games, and a rerun of its first three games on a less loaded machine. Columns: game, plies left, verdict, proof depth, depth searched in full, nodes, nodes of the last iteration, seconds. |
| `missed_wins_scan.txt` | Every position of the 77 decided depth-3 games classified by forward search to five plies. Columns: game, plies left, position, verdict, depth of the verdict, depth searched in full, nodes, seconds. |
| `missed_win_game20.txt` | The forced win missed in game 20 (Fig. 3): winning moves, the move played, every reply to each winning move, and a main line. |
| `missed_win_game27.txt` | The second reversal, in game 27: the positions 10 and 9 plies before the end. |
| `after_missed_wins_10.txt` | The 20 positions still open after `after_missed_wins.txt`, searched to ten plies (the one from game 9 with the turn bound and a longer limit). |
| `final_stage_cycle.txt` | A cycle in the final stage of game 8, after ply 53, and the values of its two positions. |
| `seven_cats_check.txt` | The randomized check of Proposition 2 on five boards, the last outside its condition. |
| `missed_win_game8.txt` | The reversal in game 8: the positions 8 and 7 plies before the end, their winning moves and the moves played. |
| `after_missed_wins.txt` | The positions after the 57 missed wins in five, searched to eight plies. Columns: game, plies left, position, verdict, depth of the verdict, depth searched in full, nodes, seconds. |
| `ordering_history.txt` | The bounded search's iteration at depth 14 with the defender's history scores unchanged, cleared, or with two pairs exchanged. |
| `final_stage_*_keys.txt` | The positions of the final-stage samples, by key, line for line. |
| `opening_turnbound.txt`, `opening_alphabeta.txt`, `opening_refined.txt`, `opening_refined_rerun.txt`, `opening_random_order.txt`, `opening_dfpn.txt`, `dfpn_settings.txt` | Searches from the real game's opening (Table 7, Fig. 2). |
| `dfpn_vs_alphabeta.txt` | df-pn against alpha-beta on 12 positions near the end of games. |
| `retro_5x5_4pieces.txt` | The layered solution of boop(5,4): every layer and pair (candidates, wins, losses, draws, longest distances, passes, evaluations, lookups, seconds), histograms of distances, the check, the final stage and the reachable positions in `exact_full.txt`'s format. Run on four threads of an ARM64 virtual machine, in 11 runs of at most 140 seconds. |
| `retro_5x5_4pieces_passes.txt` | Its log: positions resolved in each pass of each pair. |
| `retro_5x5_4pieces_recheck.txt` | The finished tables under both sets of rules, checked again by version 1.6 of the solver, which also counts the successors of positions with an immediate win. |
| `retro_5x5_4pieces_sha256.txt` | SHA-256 of the 25 tables of values under each set of rules, from our solver and from the reviewer's, with the format and the order of the values. |
| `retro_5x5_4pieces_pv.txt` | A line of optimal play of boop(5,4) from the empty board, 47 plies: every position, move and piece removed. |
| `retro_5x5_4pieces_samples.txt`, `retro_5x5_4pieces_kclass.txt`, `retro_5x5_4pieces_forward_check.txt` | 1,000 random candidates of boop(5,4), 40 a layer, with their values; their forward search; and the comparison (no disagreement). |
| `retro_5x5_4pieces_replication.txt` | The first 16 digits of the checksums of the 25 tables of values from the Mac's run and from a replication on the Xeon server: identical. |
| `retro_proofs.txt` | Sizes of proof graphs of the wins of boop(5,3), boop(6,3) and boop(5,4) under the layered solver's order of moves. |
| `retro_small.txt` | The layered solver on the six small variants (identical to `exact_full.txt` and `exact_final_stage.txt`). |
| `retro_resume_5x5_3.txt` | boop(5,3) solved in one run and in runs of at most 0.3 seconds that resume: identical. |
| `rules/` | The comparison of the two sets of rules (Sects. 5.4 and 6.6, Table 6) and the larger samples of bot games (Table 8): a report in its `README.md`, and the outputs behind it. |
| `first_pass/` | The first run of each output that version 1.0's clean rerun reproduced, and the first four-piece searches, which used an older version of the searcher. |
| `v1.0/` | Outputs of version 1.0 that version 1.1 replaces: `exact_full.txt` (positions undercounted), `greedy.txt` (placements undercounted), `crosscheck.txt` and `statespace.txt` (the bound that the exact counts replace). |

## Notes on the archived outputs

* Version 1.0's clean rerun reproduced every deterministic output exactly; the outputs here are from
  the rerun where it was made, and `first_pass/` keeps the originals. Version 1.1's quick reproduction
  regenerates every output that it changes.
* From the first pass only: `final_stage_strata_6x6.txt`, `backward.txt` (its run ended during the last
  game) and `loop_positions_*.txt`. `dfpn_vs_alphabeta.txt` is a rerun by `scripts/dfpn_vs_alphabeta.py`;
  it matches the first pass (`first_pass/proof_compare.txt`) except for the node count at which one
  df-pn search ran out of time. `opening_refined.txt` is the first pass to
  depth 16; `opening_refined_rerun.txt` reproduces it to depth 14. `game_records_depth3.txt` is
  reproduced exactly by `./ladder 6 8 selfplay 3 80 99`.
* The 48 loop records of `loop_positions.txt` were logged in a batch of depth-2 games whose seed was not
  recorded; `loop_positions_log.txt` keeps the log lines. The searches on them can be rerun from the file.
* In `forward_four_pieces.txt`, the 5×5 search was stopped by hand during depth 21, which could not
  finish within its 3,000-second limit; the 6×6 search reached its limit during depth 15.
* `forward_four_pieces_turnbound.txt` covers boop(5,4) only; it reached its 2,400-second limit during
  depth 23.
* `opening_turnbound.txt` comes from `./wsolve_tb 6 8 19 7200 26`, stopped by hand about 23 minutes into
  its iteration at depth 19; `reproduce.sh` runs it to depth 18.
* The layered solver's counts of passes and evaluations differ slightly between runs with several
  threads, since a thread can see values that another wrote in the same pass, and a run that stops in
  the middle of a pass counts it as one that resolved something. Its values and distances do not
  differ, and only they are compared.
* Most runs shared a two-core machine with another run, so their times, and how deep a time-limited
  search got, are somewhat lower than on an idle machine.

## Citation

The release is archived on Zenodo as [doi:10.5281/zenodo.25729874](https://doi.org/10.5281/zenodo.25729874).
`CITATION.cff` gives the citation; GitHub's "Cite this repository" button formats it.

## Licence

MIT (see `LICENSE`). This covers the paper too.
