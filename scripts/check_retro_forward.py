"""Compares retro's values of sampled positions with an independent forward search (kclass).

kclass searches each position to a fixed number of plies by iterative deepening and reports the first depth
at which it finds a forced win (odd depth) or a forced loss (even depth) for the player to move, or OPEN when
there is none through its last depth, or BUDGET when it ran out of nodes or time (then its last completed
depth). retro's table gives the exact distance to the end. They agree when
  - kclass finds WIN or LOSS at depth D: retro has the same result at distance D exactly;
  - kclass reports OPEN or BUDGET after completing depth dl: retro has a draw or a distance above dl.

Usage: python3 -I scripts/check_retro_forward.py SAMPLES KCLASS_OUTPUT...
  SAMPLES: lines "key WIN d" / "key LOSS d" / "key DRAW" (retro N P dir sample ...)
  KCLASS_OUTPUT: lines "key RES D dl nodes seconds" (kclass N P dmax budget seconds < keys)
"""
import sys
from collections import Counter

retro = {}
for line in open(sys.argv[1]):
    f = line.split()
    retro[f[0]] = (f[1], int(f[2]) if len(f) > 2 else None)

tally, bad, exact = Counter(), [], Counter()
for path in sys.argv[2:]:
    for line in open(path):
        key, res, D, dl = line.split()[:4]
        D, dl = int(D), int(dl)
        kind, d = retro[key]
        if res in ('WIN', 'LOSS'):
            ok = kind == res and d == D
            if ok:
                exact[f'{res} {D}'] += 1
        else:
            ok = kind == 'DRAW' or d > dl
        tally[(res, ok)] += 1
        if not ok:
            bad.append(line.strip() + f'   retro: {kind} {d}')

n = sum(tally.values())
found = sum(v for (r, ok), v in tally.items() if r in ('WIN', 'LOSS'))
print(f'positions compared: {n}; kclass found a forced result in {found}, open through its depth in '
      f'{tally[("OPEN", True)] + tally[("OPEN", False)]}, out of budget in '
      f'{tally[("BUDGET", True)] + tally[("BUDGET", False)]}')
print('exact agreements by result and distance: ' +
      ', '.join(f'{k}: {v}' for k, v in sorted(exact.items(), key=lambda kv: (kv[0].split()[0], int(kv[0].split()[1])))))
print(f'disagreements: {len(bad)}')
for b in bad:
    print('  ' + b)
sys.exit(1 if bad else 0)
