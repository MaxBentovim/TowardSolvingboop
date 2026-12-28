# Version 1.6

A fourth review, of version 1.5, by GPT-6.3 Astra (OpenAI), another AI system (obtained by Max Bentovim),
began blind: it wrote its own programs from the published rules, answered 576 sealed questions under both
readings of the rules, all 1,152 answers right, and only then opened the paper and this repository. It
confirmed every game value, count, certificate, strategy and benchmark value, and found the faults below.
Each was reproduced with this repository's own programs before it was corrected. None changes the value of a
game.

## Corrections to programs

* **The strategy checker of `src/second.c` could prove a false claim.** Asked whether an empty file shows
  that a win takes more than 255 plies, it said yes, because the number overflowed a byte; other empty files
  made it crash; and a move written with any letter but X passed as a kitten. It now reads numbers, positions
  and moves strictly, refuses a file without moves, holds up to 1,000 plies, and names the rules it checked
  under. `scripts/test_second.py` tries good, damaged, empty and mismatched input. All 14 certificates and
  the eight strategies for boop(5,4) pass again, with the same counts; `scripts/check_5x5_4pieces.sh` now stops
  unless the rules, the positions and the number of plies checked are the ones claimed, and records each
  strategy's checksum.
* **`src/retro.c` could present one rule set's tables as the other's,** if it was run for both in the same
  work folder, and carried on after a failed check. The folder now records the rules, a program built for others
  refuses it, and one wrong value ends the run with exit code 3 and no report. The check also looks every
  position up, which must lead back to its own entry, and counts them. A flag that two threads could write at
  once (GCC's thread sanitizer finds that race in version 1.5, and none now) is written atomically, and failures to
  start a thread are noticed. `scripts/test_retro.py` tests all this. A finished folder of version 1.5, which
  does not record its rules, can be taken over with `./retro N P folder adopt`, which checks all of it first.
  Both tables of boop(5,4) passed (`results/retro_5x5_4pieces_recheck.txt`).
* **`scripts/build_benchmark.sh`** refuses a work folder made from other versions of the programs or results.
* **`certificates/check_certificate.py`** says so when a file has no header, instead of failing with an error.

## Corrections to the paper and the data

* **How often a bot kept its line (Sect. 6.6, Fig. 4).** Version 1.5 counted every turn on which a bot took
  back a single piece as one that kept its line, 559 of 831. The piece can be one of the line's own. The bots
  now record the move they chose (`src/ladder.c`), since the next position does not always tell it, and
  `src/rulegap.c` counts from the record: of 830 such turns at depth 3 the bot took back one piece on 558, and a
  line stayed on the board after 413; at depth 2, 259 of 1,180, and 64. The numbers of games stand.
* **Successors of the reachable positions of boop(5,4) (Sect. 5.3).** The 5.5 billion left out those of
  positions with an immediate win, where a player may decline it. With them there are 5,786,232,027.
* **The benchmark** searched 93 positions of the real game deeper with the line first than with the choice.
  Searched equally deep, `loop-30` is a win in 9 plies with the choice, by a kitten on e3 only, and still open
  with the line first; so 45 positions differ, not 44. The other 92 stay open. Both engines made the new
  searches; the other rows were put together again from the engines' outputs for version 1.5, not computed anew.
* **The choice and the seats (abstract, Sects. 6.3 and 6.6, Table 8).** Version 1.5 said that the choice "seems
  to help the first player" between bots of depth 3, by 1.7 points. Our games do not settle that. Version 1.5
  had left out four seeds whose games ran into a time limit; played again, 400 games from each under both rule
  sets (`results/rules/seats_omitted.txt`), those went the other way, 51.6% with the line first and 49.1% with
  the choice. With them the difference is 1.3 points, with a standard error of 0.6; the 8,980 games under each
  rule set that were played after their number had been fixed give 1.4, with a nominal 95% interval from -0.1
  to 2.9. The small advantage of the first seat stands: 51.5% of 15,174 decided games with the line first.
* **Rules (Sect. 2).** The questions and answers for the base game are cited for wins on one's own turn only and
  for the choice among several lines; the revision of Board Game Arena's page is dated; and the text names the four
  points that are our decision.
* **Cost (Sects. 7 and 10).** Marking the reachable positions of boop(6,4) needs 0.4 GB beyond the 4.5 GB of
  values and index; the present solver could not hold the real game even on a machine of the right size; and an
  example shows how far the scenario moves if its assumptions do.
* **Claims narrowed.** That no solution was published before is now the result of a stated search; the program
  AlphaBoop is named; the ranking of Richoux's program and the preprint on Othello are dated; Sect. 8 gives a
  fuller list of what rests on one implementation, and what the check of the tables takes for granted.
* **Names.** The reviewing system is named in full, GPT-6.3 Astra, with its maker, OpenAI.
* **Wording.** The second player's win after a wrong opening takes 61 more plies, 62 from the empty board. The
  abstract leads with the result on the 5×5 board and leaves out running times.

## Additions

* **The table of boop(5,4) no longer rests on one program.** Astra's solver, which indexes positions
  in another way and works outward from the finished games, gives the same value and distance for all 141,902,811
  candidate positions under both readings. We ran it on our server; written in our order, its 50 tables are
  identical to ours, byte for byte. `results/retro_5x5_4pieces_sha256.txt` gives the full checksums and the
  format, in place of the 16 digits published before.
* `results/retro_5x5_4pieces_pv.txt` names every piece removed and the winning move, and shows every position.
* `results/rules/figure4.txt`: what follows if dark takes back each of its pieces in Fig. 4.
* `reproduce_checks.sh` runs both new tests.

# Version 1.5

Max Bentovim chose three further steps from a list: proofs that others can check, a set of positions to
test other programs against, and whether the printed rules, which leave the player a choice where Board
Game Arena's do not, change who wins. They led to the corrections below. Claude Opus 5.6 did this work,
and the paper, the README and `CITATION.cff` now name it beside Claude Opus 5.5. Version 1.6 answers the
review of this version.

## Corrections

* **Balance between the seats (abstract, Sect. 6.3, Sect. 10).** Version 1.4 said that bots of four
  strengths show no significant advantage for either seat. Its samples were too small to show a small
  one. In larger ones the first player won 51.5% of 13,660 decided games at depth 3 and 50.7% of 22,246
  at depth 2, and neither 95% interval includes one half (Table 8, `results/rules/seats.txt`). With them,
  the share of games that end in loops at depths 2 to 4 ranges from 5.5% to 7.5%, not 6.3% to 7.3%
  (Sects. 6.4 and 7).
* **The all-pieces rule in the real game (Sects. 2 and 5.1).** "The difference matters most on small
  boards" is gone, and "with eight pieces the all-pieces rule almost never applies" now speaks of the
  greedy bot. In the 77 recorded games between bots of depth 3 the rule removed 112 single pieces,
  against 412 lines.
* **The printed rules (Sect. 2).** They leave one real choice, not two. That a player with all eight
  pieces on the board "may" take one back reads as compulsory in the questions and answers for the
  holiday edition, Boop the Halls, now cited.
* **Loops (Sect. 6.4).** The 45 distinct loop positions are 40 up to symmetry.
* **Index of `results/` (README).** Two table numbers were those of version 1.3.

## Additions

* **The printed rules (new Sects. 5.4 and 6.6, Table 6, Fig. 4, `results/rules/`).** A player who has
  both a line of three and all pieces on the board may choose which to act on; Board Game Arena's rules,
  and the paper so far, take the line first. Solved again with the choice, all seven small variants keep
  their result and the length of the win. On the 5×5 board with four pieces the five openings off the
  centre, draws with the line first, lose with the choice, in 61 plies. At most 1.2% of a variant's
  reachable positions change their result. In the real game the choice arises in a third to a half of the
  games between bots that search, changes a five-ply verdict at 39 of the 3,721 recorded positions, and
  seems to help the first player between bots of depth 3.
* **A second engine, `src/second.c`,** which shares no code with `src/boop.c`. It agrees on all
  43,712,424 values of 23 complete solutions and confirms all 1,048 forced results among the 3,999
  positions of the real game that the paper classifies. For boop(5,4) it checked eight complete
  strategies of 4.2 to 8.7 million positions, which prove the win in 47 plies, that none is faster, and
  the value of every other opening, under both sets of rules (`results/rules/proofs_5x5_4pieces.txt`).
  Sect. 8 says what still rests on one engine.
* **Certificates (`certificates/`).** Fourteen strategies, as text, prove the results on the six smallest
  boards: the draws, and that the wins take 15 and 11 plies and no fewer. `check_certificate.py`, a
  separate program whose statement of the rules is 72 lines, checks them in about a minute;
  `test_checker.py` shows that it rejects fourteen kinds of damage. Two of the files are the proofs that
  Table 1 counts.
* **A benchmark (`benchmark/`).** 6,800 positions with their values under both sets of rules, in one
  documented file: the 3,721 recorded positions, the missed wins and what followed, the loops, the cycle,
  the final-stage samples, and samples of every solved variant; with counts for testing a move generator
  and checksums of the solutions.
* **Programs and reproduction.** `src/boop.c` has a switch, `-DRULEBOOK`; without it the program is as
  before, and the quick part of `reproduce.sh` gives the archived outputs. `src/export.c`,
  `src/retro_playbook.c` and `src/rulegap.c` are new, as are the scripts that build and check the
  additions. `reproduce_checks.sh` reproduces them, and `scripts/make_tables.py` and
  `scripts/check_paper.py` cover the paper's new numbers and Fig. 4.

# Version 1.4

Max Bentovim asked what further step would add most; the step chosen was to solve boop(5,4), the 5×5
board with four pieces a player, which both reviews of the cost section had named. No review of this
version exists yet.

## Additions

* **A layered retrograde solver, `src/retro.c`.** It solves a variant over all its candidate positions
  without a hash table: a position's raw rank within its layer comes from the colex rank of its occupied
  squares and the rank of its assignment of pieces, a bitmap over raw ranks marks the canonical
  candidates, and a count every 448 bits turns a raw rank into an index of a table of two-byte values
  (distance to the end, odd for a win, even for a loss, or draw). Pairs of layers are solved in
  decreasing order of the total number of cats, each by passes over its unresolved positions, with
  distances of optimal play; a check pass verifies every value against its successors; a forward pass
  marks the reachable positions. It runs in threads, keeps its tables in a work folder, stops after a
  time budget and resumes, and has modes for queries, a line of optimal play, samples and proof sizes.
* **boop(5,4) is a first-player win in 47 plies, only by opening in the centre** (new Sect. 5.3,
  Table 5, a row of Table 1). The other five distinct first placements draw. All 141,902,811 candidates
  were solved in 17 minutes of solving with four threads (24 minutes with the index, the check and the
  reachability pass), on an ARM64 Linux virtual machine with 3.9 GB on an Apple-silicon Mac, in 11 runs
  of at most 140 seconds; 284 MB of values, a 162 MB index. 83.2% of the candidates are reachable; the
  longest distance is 65 plies; a proof graph of the win has 6,474,862 positions. In the line of optimal
  play in `results/retro_5x5_4pieces_pv.txt`, every graduation comes through the all-pieces rule.
* **Checks of the new solution.** The layered solver reproduces the exhaustive solver's six small
  variants and their final stages exactly, every count and histogram (`results/retro_small.txt`,
  `scripts/compare_retro_exact.py`); its check pass finds all 141,902,811 values of boop(5,4)
  consistent with their successors, which proves the table exact given the move generator; forward
  search agrees on 1,000 random candidates, 40 a layer (`results/retro_5x5_4pieces_forward_check.txt`);
  a replication with two threads on the x86-64 server gave bit-identical tables
  (`results/retro_5x5_4pieces_replication.txt`); a solution of boop(5,3) stopped and resumed 59 times
  is identical to an uninterrupted one (`results/retro_resume_5x5_3.txt`).
* **Measured costs in Sect. 7.** The solve looked up 20.7 successors per legal placement, at about
  1.4 × 10⁷ lookups per core-second. Scaled to boop(6,8), that is some 8.3 × 10¹⁹ lookups, about
  1.9 × 10⁵ core-years, a scenario that the text qualifies; boop(6,4) would take about 4.5 GB and
  18 core-hours. On boop(5,4) the bounded forward search had reached depth 22 of a win that takes 47.
  The sentence of version 1.3 that named solving boop(5,4) as the next step, and the exhaustive
  solver's rate as the basis of the cost of a sweep, are replaced.
* **Reproduction.** `reproduce.sh` runs the layered solver on the six small boards and the resume test
  in its quick mode, and the solution of boop(5,4) with its proof, line of play, samples and forward
  check in full mode; `scripts/compare_results.py` compares their deterministic parts.

## Other changes

* The abstract, introduction, Sects. 3, 4, 5.1, 7, 8 and 10, the README and `CITATION.cff` describe the
  new result; the open question of the four-piece variants is narrowed to the 6×6 board.

# Version 1.3

A third review, of version 1.2, by Astra 6.3, the AI system that wrote the earlier reviews (obtained by
Max Bentovim), confirmed version 1.2's results with programs of its own, including all 45 loop positions
and all 1,158 final-stage samples, and found the points below. Each was checked, and each experiment
rerun, with this repository's own programs before it was adopted, except where noted.

## Corrections

* **Reversals (abstract, Sect. 6.5, Sect. 10).** Version 1.2 implied that only one of the 57 missed
  wins in five turned a win into a loss. Searched to ten plies, the 20 positions left open at eight
  plies give five more kept wins and a second reversal, in game 27; at least 41 moves kept a win, at
  least two handed the opponent one, and 14 remain open (`results/after_missed_wins_10.txt`,
  `results/missed_win_game27.txt`). Our search settled every one of the 20 at ten plies; the position
  from game 9 needed the turn bound and a longer limit.
* **Loops (Sect. 6.4).** "Loops thus belong to the early and middle game" generalized from a sample.
  The final stage has cycles too: after ply 53 of game 8, a cat on b6 and a cat on a5 restore the
  position exactly, although the player to move there has a forced win in five
  (`results/final_stage_cycle.txt`, `src/replay.c`).
* **Calibration (Sect. 5.2).** The exact shares count symmetry classes while the sampler draws
  placements; the review found that weighting by images changes them by less than 0.02 points. We did
  not repeat this check; the paper says so.
* **Names.** The paper and this repository name the reviewing system, Astra 6.3.

## Additions

* **Proposition 2 (the last cat).** In the final stage of boop(N,P) with N² > 5(P-1), as in boop(6,8),
  a player who starts a turn with P-1 cats on the board can win at once. `scripts/count_positions.py`
  now counts the final stage of boop(6,8) by the mover's cats on the board: 1,641,154,357,550 of its
  candidates, 71.97%, have seven, so a dense table of two-bit values for the rest would take 160 GB, not
  570. `src/sevencats.c` checks the proposition on a million random positions on each of four boards
  that meet the condition, and shows on the 4×4 board with five cats that the condition matters.
* **Checks.** `scripts/compare_results.py` matches positions by game and plies left, or by key, where
  every line names a different one, reports positions only one run has, and requires every run of the
  ordering experiment and full coverage of the follow-ups. The README describes the key format for
  any board size.

# Version 1.2

A second review by the same AI system, of version 1.1, obtained by Max Bentovim, confirmed the
corrections of version 1.1 and the 18-ply result with its own search, and found the problems below.
Each finding was checked, and each experiment rerun, with this repository's own programs before it was
adopted.

## Corrections

* **Fig. 3.** The caption claimed that a cat on a3 keeps the win after any reply to the cat on b3. It
  does against 23 of light's 27 replies; against a kitten on a3, c3, e1 or e5 a cat on a4 does instead.
  `src/line.c` now lists every reply and the moves that keep the win after it
  (`results/missed_win_game20.txt`), and `scripts/check_paper.py` checks the caption against that list.
* **Search growth (abstract, Sect. 6.1).** The paper no longer says that the growth of the searches
  without the bound was measured "largely below" the shortest possible win (only depths 9 and 10 are),
  or that the bounded search's growth is "past the bound's reach" (the bound goes on pruning inside the
  tree). The growth of 4.3 per ply is described as a geometric average over two steps, with growth at
  greater depths unknown.
* **Move ordering (Sect. 6.1).** The claim that better ordering is unlikely to help much is removed.
  Exchanging two pairs of the defender's history scores before the depth-14 iteration multiplies its
  cost by 16.8 (`results/ordering_history.txt`; `src/wsolve.c` runs the experiment when `HISTORY_AT` and
  `HISTORY_EDIT` are set, and is otherwise unchanged). "Every cutoff" becomes "99.9% or more", since the
  printed shares are rounded.
* **Storage (abstract, Sect. 3, Sect. 7).** Petabytes are described as the size of a dense table of
  two-bit values, a cost of representation; the final stage is no longer said to be small enough for
  one machine.
* **Methods.** The scan's transposition table had 2^16 entries; the range given is now 2^16 to 2^26. The
  bots' check for an immediate win at every node, leaves included, is described: a bot of depth d sees
  every win that ends within d + 1 plies.
* **Code.** The header of `src/boop.c` no longer says that positions with an immediate win are not
  expanded, or that it measures a proof tree; `src/firstmoves.c` reports a search that runs out of time.

## Additions

* **Missed wins (Sect. 6.5).** Outside the final run with which every game ends, 57 positions in 33 of
  the 77 decided games had a shortest forced win of five plies that the move played gave up. Searched to
  eight plies, 36 of those moves kept a longer forced win, one handed the opponent a forced win, and 20
  remain open (`scripts/missed_after.py`, `results/after_missed_wins.txt`).
* **Game 8.** With eight plies left, the first player could force a win in five only with a cat on b2;
  the bot completed a line instead, and the second player then had a forced win in seven, which it
  played (`results/missed_win_game8.txt`).
* **Checks.** `scripts/compare_results.py` now requires every output of the chosen mode, fails on a
  comparison with nothing in common, requires the opening search with the turn bound to have completed
  every depth from 1 to 18, and treats a position that one run settled at depth D and the other searched
  through D without settling as a disagreement. The final-stage samplers' positions are listed by key
  (`results/final_stage_*_keys.txt`, from `ssample` with `KEYS_ONLY=1`), so a rerun can check that it
  drew the same positions.
* **Verification (Sect. 8).** The paper describes both reviews, including the second's independent
  confirmation of the 18-ply result and of the five-ply scan, as computational replications by an AI
  system.

# Version 1.1

A review of version 1.0 by another AI system, obtained by Max Bentovim, found the errors below. Each
finding was checked with this repository's own programs before it was adopted; the outputs that
version 1.1 replaces are in `results/v1.0/`.

## Corrections

* **Reachable positions (Table 1).** The enumeration in `src/boop.c` did not list the successors of a
  position in which the player to move can win at once, so positions reachable only through such
  deviations were missing. It now enumerates every legal successor. The values, first-move splits and
  proof sizes are unchanged; the counts rise slightly (boop(4,4): 5,478,914 positions, not 5,336,963).
  `scripts/crosscheck.py`'s Python solver had the same shortcut and was changed the same way.
* **Proof sizes.** They count the distinct positions of a proof graph with transpositions merged, not
  the nodes of a tree, and the graph need not be the smallest proof. The paper now says so.
* **Legal placements (Table 2).** `src/selfplay.c` left winning placements out of its count. It now
  counts empty squares times the kinds of piece in the mover's pool. Game outcomes are unchanged; the
  means rise on the small boards (boop(6,3): 35.7, not 33.5). The table also labels its units: lines
  removed per game, and averages over all games, including the 17 games on boop(4,4) that reached the
  cap.
* **Layers.** Positions are stored from the point of view of the player to move, so a quiet ply takes
  layer (a,b) to (b,a): the two depend on each other. A retrograde analysis must solve the 45 unordered
  pairs {a,b} together, in decreasing order of total cats, each to a fixed point. The paper's claim that
  a layer has no further order to exploit is withdrawn.
* **Size.** Version 1.0 divided a count of positions by eight, which underestimates the number of
  symmetry classes. `scripts/count_positions.py` now counts them exactly by Burnside's lemma, also
  excluding positions in which the player who has just moved has three cats in a row:
  165,008,109,983,430,185 candidates for boop(6,8), 2,280,408,237,848 in its final stage. The counts
  reproduce the solver's eleven small final stages. `scripts/statespace.py` is removed.
* **Backward search (abstract, Sect. 6.5, Sect. 7).** The figure "a forced win could be proved only 5
  to 12 plies before the end" was the length of the final run of proved positions; the search went on
  past failures, and its furthest proof lay 5 to 15 plies from the end. A new scan of every position of
  the 77 decided games shows that the bots missed short forced wins as early as 41 plies before the end
  (Fig. 3), so bot game length is not a guide to the depth of a forced win.
* **Cost (Sect. 7).** The exhaustive sweep is estimated from the exact mean of 24.3 legal placements over
  all candidates, not the 48.6 of greedy games; the solver's rate is described as successors per second
  over a whole solve; extrapolations are scenarios; the statement that a depth-bounded search cannot
  show a draw is qualified; and the ratio to Pentago is no longer presented as a ratio of work. The
  conclusion that retrograde analysis is the likelier route is withdrawn: the relative costs remain
  open.
* **Seat balance (Sect. 6.3).** Table 6 gives 95% Wilson intervals in place of z-scores, and the claim is
  limited to these bots and openings. Richoux's 93-of-100 result is reported with his own attribution.
* **Final-stage strata (Table 4).** The caption says that the samples split the cats on the board as
  evenly as possible between the players.
* **df-pn (Sect. 6.2).** "Nine other settings" is now "eight": the nine include the default. The
  comparison with alpha-beta is described as one of implementations, on positions chosen because
  alpha-beta had proved them, from four games.
* **Rules.** The paper formalizes Board Game Arena's rules summary; it did not test Board Game Arena's
  implementation. An unsupported statement about Richoux's implementation is removed.

## Additions

* **Turn bound (Lemma 3).** A player with C cats in all, c on the board and k kittens on the board
  cannot win before their t-th turn, t = max(1, 3-c) if C >= 3 and max(1, 3-c-k) + 3 - C otherwise.
  `src/wsolve.c` built with `-DTURNBOUND` prunes by it; the default build is unchanged. It finds the
  wins of boop(5,3) and boop(6,3) at the exact depths and none on the 4x4 boards to depths 30 and 24.
* **Opening of the real game.** With the bound, the search shows that neither player can force a win
  within 18 plies (`results/opening_turnbound.txt`); version 1.0 reached 16.
* **Four pieces.** With the bound, the search on boop(5,4) shows that the first player cannot force a
  win within 21 plies, nor the second within 22 (version 1.0: 19 and 20;
  `results/forward_four_pieces_turnbound.txt`).
* **First placements.** `src/firstmoves.c` gives the value of every distinct first placement of
  boop(5,3) and boop(6,3).
* **Missed wins.** `results/missed_wins_scan.txt` classifies every position of the depth-3 game records
  to five plies; `src/line.c` prints the winning moves and a main line of the position of Fig. 3.
* **Checks.** `scripts/compare_results.py` now compares, for runs with a time limit, the verdict at
  every depth or position that both runs settled, and fails on any disagreement. `scripts/check_paper.py`
  checks the new text. `reproduce.sh` should be run as `bash reproduce.sh`.

# Version 1.0

The first public release: the paper "Toward Solving boop: Exact Small Variants and the Cost of the Full
Game", the programs, the checks, the raw outputs and a script that reproduces them.

Before the release, every program was rebuilt from a fresh copy of the sources and the main computations
were rerun; every deterministic output was reproduced exactly (paper, Sect. 8). The originals are in
`results/first_pass/`. Three changes were made to the sources after that rerun, none of which changes an
output on the machine that produced them, as checked on the final-stage tables, an exact solution and the
forward searches:

* `src/boop.c` computes the bit deposit that enumerates a final stage with BMI2's instruction where the
  compiler targets it and with a plain loop elsewhere, so that the code can build on ARM (the loop was
  tested here, on x86-64, and gives the same final-stage tables);
* `src/wsolve.c` and `src/wsolve2.c` call `qsort_r` with the argument order of BSD and macOS there
  (untested, since no Mac was at hand);
* comments document the programs' modes and arguments.

The four-piece searches of `results/forward_four_pieces.txt` were run again with the current searcher;
the first pass, in `results/first_pass/w_5_4.txt` and `w_6_4.txt`, used an older version.
