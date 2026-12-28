# A benchmark for programs that play or solve boop

`boop-benchmark.tsv` holds 6,800 positions. The 2,800 from small boards have exact values, but for one that is only
searched. The 4,000 from the real game have a forced win or loss with its length, or `open`: neither player can force
a win within the number of plies given, and what lies beyond is not known. The file explains itself: the comment
lines at its top give the rules, the notation, the columns, what each set of positions is and which programs checked
each value.

```sh
grep -v '^#' boop-benchmark.tsv | head -3     # the column names and the first positions
python3 check_benchmark.py                    # checks what needs no search, and shows how to read the file (two minutes)
```

What to test with it, in the order in which a new program is likely to need it:

1. **The move generator.** The counts of move sequences from the empty board, in the file's header, and the
   placements, immediate wins and next positions of every position.
2. **A search.** The shortest forced wins and losses on the real board, up to 12 plies, with every fastest move for
   wins up to seven, and positions where nothing is forced within a given depth.
3. **A solver.** Exact values on seven small boards, and the SHA-256 of 23 complete solutions.
4. **The rules.** Every value is given twice, for the line first and for the player's choice (see `../results/rules/`),
   searched equally deep. The set `rules-differ` shows which of the two a program plays.

The recorded bot games hold 3,721 positions. Turned or mirrored copies are merged, so they make 3,401 rows; the
note of a position that came up more than once says how often.

`scripts/build_benchmark.sh` rebuilds the file from the archived results with two engines, and stops if they
disagree anywhere.
