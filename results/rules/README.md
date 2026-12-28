# Does the ambiguity in the rules change who wins?

A player can end a turn with both a line of three and all eight pieces on the board. The printed rules let that
player choose: take the line, or any one piece. Board Game Arena's rules take the line first, and so does the
paper unless it says otherwise. Here everything small enough to solve is solved under both readings, and searches
and bots on the real board are run under both. Sections 5.4 and 6.6 of the paper sum this up.

## Answer

**On the seven boards that we can solve, no. The same player wins, or nobody does, in the same number of plies.**
But the choice is not harmless:

* **It changes what a bad opening costs.** On the 5×5 board with four pieces the first player must open in the
  centre to win, under either reading. Any other opening is a draw if the line comes first, but loses if the
  player may choose: the second player then wins in 61 more plies.
* **It comes up often in the real game**, in a third to a half of the games between our search bots.
* **It can decide a game.** At 39 of the 3,721 recorded bot positions, in 22 of the 77 games, a five-ply search
  gives a different verdict.

So two players should settle the point before they start, and a program should say which rule it plays. Who wins
the real game is not known under either.

| Board | Pieces | From the empty board, both readings | Positions compared | Different result |
|---|---|---|---|---|
| 3×3 | 3 | draw | 4,463 | 15 (0.34%) |
| 3×3 | 4 | draw | 24 | 0 |
| 4×4 | 3 | draw | 83,594 | 166 (0.20%) |
| 4×4 | 4 | draw | 5,478,914 | 46,958 (0.86%) |
| 5×5 | 3 | first player wins in 15 | 585,981 | 2,521 (0.43%) |
| 6×6 | 3 | first player wins in 11 | 2,723,461 | 7,049 (0.26%) |
| 5×5 | 4 | first player wins in 47 | 118,096,994 | 1,352,408 (1.15%) |

*Positions that can be reached from the empty board under both readings, up to symmetry. On the first six boards
every first move has the same value, too.*

## The real board

**Forced wins.** Neither player can force a win within 18 plies of the opening, under either reading. The choice has
hardly any room to matter that early, since the eighth piece comes down on ply 15 at the soonest: both searches
visit exactly 73,306,228 nodes.

**How often it comes up.** Turns that end with a line of three, not all cats, and all eight pieces on the board:

| Decided games | Rules played | Turns | Games with one | One piece taken back | A line stayed on the board |
|---|---|---|---|---|---|
| 77 recorded, depth 3 | line first | 42 (1.2%) | 35 (45%) | | |
| 1,862, depth 2 | line first | 1,060 (1.1%) | 845 (45%) | | |
| 1,838, depth 2 | choice | 1,180 (1.3%) | 867 (47%) | 259 | 64 |
| 937, depth 3 | line first | 384 (0.9%) | 317 (34%) | | |
| 948, depth 3 | choice | 830 (1.9%) | 490 (52%) | 558 | 413 |
| 2,000, greedy bot | line first | 58 (0.1%) | 57 (3%) | | |

Given the choice, the deeper bot took back one piece on 558 of 830 such turns. On 413 it left a line of three on the
board; on the others the piece was one of the line's own. (Version 1.5 counted all of them as lines kept.)

**Why take back one piece?** In game 77, two plies before the end, the player to move (x, cats as X) loses at once
whatever they do if the line comes first:

```
6  . . X . . O
5  . . . . . .
4  . . X . . X
3  . . . . . .
2  X . . . O X
1  . . x O X .
   a b c d e f
```

The opponent threatens a cat on f3, next to e2 and d1. A kitten there blocks it, but completes the line f2, f3, f4
with all eight pieces on the board. If the line must go, f3 is free again and the opponent wins there. If not, x
takes back another piece, such as the cat on c6, and the kitten stays in the way. Neither player can then force a
win within seven plies, and the same holds after five other pieces, two of them from the line. What counts is that
f3 stays occupied (`figure4.txt`).

**The balance between the seats.** Depth-3 bots that moved first won 51.5% of 15,174 decided games with the line
first, and 52.8% of 15,218 with the choice; depth-2 bots 50.7% and 50.2% of some 22,200 decided games each. So the
first seat is worth a little to these bots. Whether the choice adds to that these games do not settle:

* At depth 3 the difference is 1.3 points, with a standard error of 0.6. But a smaller sample had suggested it, and
  the number of games was fixed only after 5,520 under each rule set. The 8,980 after those give 1.4 points, with a
  nominal 95% interval from -0.1 to 2.9, or from 0.0 to 2.8 if the 30 batches of games are paired by seed.
* Version 1.5, which gave 1.7 points in all, had left out four seeds whose games ran into a time limit. Played again,
  400 games from each under both rule sets, they went the other way: 51.6% with the line first, 49.1% with the choice
  (`seats_omitted.txt`). They are counted in the shares above.
* At depth 2 we did not detect a difference, with a standard error of 0.5.
* A reviewer's bot, with another evaluation, shows the advantage of the first seat too, but its 1,260 games under
  each rule set are too few to show a small effect of the choice.

## What this does not show

* Small boards say little about the real one, and they probably understate this. With three pieces a player, a
  line is all of that player's pieces, so it can never be kept whole. The 4×4 and 5×5 boards with four pieces
  differ most, and the real game has eight.
* We did not test Board Game Arena's program, only its rules summary.
* Bots are not perfect players. What helps one kind of bot need not help another, or a person.
* The printed rules say that a player with all eight pieces down and no line *may* take one back. We make it
  compulsory under both readings, as Board Game Arena does and as the FAQ of the holiday edition, Boop the Halls,
  says. A player who declined could be left with no piece to place.

## Files

| File | Contents |
|---|---|
| `exact_rulebook.txt` | The six smallest boards under the printed rules, in the format of `../exact_full.txt`. |
| `retro_5x5_4pieces_rulebook.txt` | The 5×5 board with four pieces under the printed rules, by `src/retro.c`, in the format of `../retro_5x5_4pieces.txt`. |
| `exact_differences.txt`, `differences_5x5_4pieces.txt` | The solutions compared position by position. |
| `proofs_5x5_4pieces.txt` | Eight complete strategies for the 5×5 board with four pieces, checked by `src/second.c`, which was written apart from the solver that found them. They prove who wins from the empty board and after every opening, and in how many plies, under both readings. The strategies themselves are 1.7 GB of text; `scripts/check_5x5_4pieces.sh` writes them again, and the file gives their checksums. |
| `scan_rulebook.txt`, `scan_differences.txt` | The 3,721 recorded bot positions searched to five plies under the printed rules, and the 39 with a different verdict. |
| `forward_rulebook.txt` | Searches from the opening under the printed rules: 6×6 with four pieces to 14 plies, the real game to 18. |
| `frequency.txt`, `bots.txt` | How often the case comes up: in the recorded games and the greedy bot's, and in new games of search bots. |
| `seats.txt`, `seats_omitted.txt` | 77,000 bot games that measure the balance between the seats, and 3,200 more from the four seeds that had been left out. |
| `figure4.txt` | What follows if the player to move in the position above takes back each of the pieces, by both engines, to seven plies. |

`src/boop.c` and every program built on it play the printed rules when compiled with `-DRULEBOOK`. The complete
solutions of the first six boards were made by two engines written apart, under both readings, and agree on every
position; the 5×5 board with four pieces was solved by `src/retro.c` and by a reviewer's own program, with the same
values under both readings.
