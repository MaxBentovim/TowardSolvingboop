"""Lists the missed short wins in the recorded bot games (paper, Sect. 6.5).

Reads the five-ply scan of every recorded position (missed_wins_scan.txt: game, plies left, position,
verdict, depth of the verdict, ...). A position whose shortest forced win takes five plies is a missed
chance if the move played from it did not keep a win within four more plies, that is, if the next
recorded position is not a forced loss within four plies for the player to move there. Prints, for
each missed chance, the game, the plies left and the key of that next position, for a deeper search.

Usage: python3 -I scripts/missed_after.py results/missed_wins_scan.txt > after.txt
"""
import sys

scan = {}
with open(sys.argv[1]) as f:
    for ln in f:
        g, r, key, status, depth = ln.split()[:5]
        scan[(int(g), int(r))] = (key, status, int(depth))
for (g, r) in sorted(scan, key=lambda x: (x[0], -x[1])):
    key, status, depth = scan[(g, r)]
    if status != 'WIN' or depth != 5 or (g, r - 1) not in scan:
        continue
    nkey, nstatus, ndepth = scan[(g, r - 1)]
    if nstatus == 'LOSS' and ndepth <= 4:
        continue                       # the move kept the win
    print(g, r - 1, nkey)
