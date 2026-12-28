"""Compares df-pn with alpha-beta on positions near the end of bot games (paper, Sect. 6.5).

Takes, in file order, the first 12 positions of results/backward.txt that the backward search proved
with a proof depth of 7 to 10 plies. The alpha-beta count is the backward search's (all iterations of
its iterative deepening); df-pn runs once at the proof depth, with initial numbers from the
evaluation's ranking (rank 16), 60 seconds at most.

Usage: python3 -I scripts/dfpn_vs_alphabeta.py DFPN_BINARY RESULTS_DIR [tt_log2] > dfpn_vs_alphabeta.txt
"""
import os
import re
import subprocess
import sys

dfpn, res = sys.argv[1], sys.argv[2]
tt = sys.argv[3] if len(sys.argv) > 3 else '24'

keys = {}
with open(os.path.join(res, 'game_records_depth3.txt')) as f:
    for ln in f:
        p = ln.split()
        if p[0] != 'G':
            keys[(int(p[0]), int(p[1]))] = p[2]
rows = []
with open(os.path.join(res, 'backward.txt')) as f:
    for ln in f:
        p = ln.split()
        if len(p) == 8 and p[2] == 'PROVED' and 7 <= int(p[3]) <= 10:
            rows.append((int(p[0]), int(p[1]), int(p[3]), int(p[5])))
rows = rows[:12]

print('Positions from depth-3 bot games with a forced win, proof depth 7-10.')
print('Alpha-beta: total positions over iterative deepening (retreat.c, 20 s budget).')
print('df-pn: single run at the proof depth (dfpn2.c, rank initialization 16, 60 s budget).')
print('game plies_left proof_depth alpha_beta df_pn')
for g, r, d, ab in rows:
    out = subprocess.run([dfpn, '6', '8', str(d), '60', tt, '25', '8', '16', keys[(g, r)]],
                         capture_output=True, text=True, check=True).stdout
    m = re.search(r': (YES|no)  nodes (\d+)', out)
    if m:
        if m.group(1) != 'YES':
            sys.exit(f'df-pn found no win at game {g}, {r} plies left, depth {d}: {out.strip()}')
        cell = m.group(2)
    else:
        cell = '>' + re.search(r'nodes (\d+)', out).group(1) + '(timeout)'
    print(g, r, d, ab, cell, flush=True)
