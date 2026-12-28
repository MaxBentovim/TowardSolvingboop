# Certificates for the small boards

These files prove who wins and how fast, or that nobody does, on six small boards, in a form that anyone can check
without trusting the programs that found out.

```sh
python3 check_certificate.py boop-*.txt      # all of them, in about a minute; needs only Python 3.8 or later
python3 test_checker.py                      # shows that damaged files are rejected
```

| Board | Pieces | Result | Files | Moves listed |
|---|---|---|---|---|
| 3×3 | 3 | draw | `boop-3x3-3-first.txt`, `boop-3x3-3-second.txt` | 14 and 16 |
| 3×3 | 4 | draw | `boop-3x3-4-first.txt`, `boop-3x3-4-second.txt` | 14 and 19 |
| 4×4 | 3 | draw | `boop-4x4-3-first.txt`, `boop-4x4-3-second.txt` | 9,530 and 8,408 |
| 4×4 | 4 | draw | `boop-4x4-4-first.txt`, `boop-4x4-4-second.txt` | 120,612 and 202,256 |
| 5×5 | 3 | first player wins in 15 plies | `boop-5x5-3-either.txt`, `boop-5x5-3-delay.txt` | 24,207 and 49,595 |
| 6×6 | 3 | first player wins in 11 plies | `boop-6x6-3-either.txt`, `boop-6x6-3-delay.txt` | 63,012 and 28,146 |
| 5×5 | 3 | the win again, by the proof counted in Table 1 of the paper | `boop-5x5-3-bga.txt` | 33,506 |
| 6×6 | 3 | the win again, by the proof counted in Table 1 of the paper | `boop-6x6-3-bga.txt` | 90,018 |

Each result takes two files. For a draw, one shows that the first player never has to lose, the other that the
second player does not either. For a win, one shows that the first player wins within that many plies, the other
(`delay`) that the second player can hold out for one ply less, so that no win is faster. A file lists a move for
each position with its own player to move; with the opponent's positions between them there are more, and the
checker prints both numbers. For the two `bga` files the table gives all positions, as the paper does.

**All but the last two files hold under both readings of the rules.** The printed rules let a player who has both a
line of three and all pieces on the board choose which to act on; Board Game Arena's take the line first. In
these files the player whose playbook it is never uses that choice, and the opponent always may. What that
player can force on such terms, that player can force under either set of rules.

## What a file holds

A playbook for one player: one line for every position that can arise with that player to move.

```
11 .o.../...../..x../...../..... 0 0 x:b4
```

That is: the win is at most 11 plies away (in a `delay` file, the loss is more than so many plies away; in a draw
the number is 0); the board, rows from the top; the two players' numbers of cats; and the move, here a kitten on
b4. `x` and `X` are this player's kittens and cats, `o` and `O` the opponent's. `x:e1-c3,d2,e1` places a kitten on
e1 and removes the line c3, d2, e1. Rotations and mirror images of a listed position are not listed again.

## Why passing the check is a proof

The checker starts from the empty board, plays the listed move and tries **every** answer of the opponent. None may
win, and each must lead to a listed position. So a player who follows the playbook always has a move and is never
beaten. For a win, each answer must also bring the end at least two plies nearer, so the game does end, and only that
player can win it. For a delay, no answer may bring the loss more than two plies nearer.

What has to be trusted is `check_certificate.py`: the class `Boop`, 72 lines that state the rules, and the lines
around it that read a file, treat a position's eight images as one, and try every answer. It was written apart from
the solvers. Please compare the class with the rulebook: it was written by an AI system, as the solvers were, and a
misreading of the rules common to all of them is the one error that it cannot show. The playbooks of the 3×3 board
are short enough to check by hand.

The files were written by `src/export.c` (`bga`) and `src/second.c` (the others). `src/second.c` can also check
playbooks, more than ten times as fast; `scripts/test_second.py` tests that it refuses false and damaged ones. The
5×5 board with four pieces needs that, at four to eight million positions a playbook: see
`scripts/check_5x5_4pieces.sh`.
