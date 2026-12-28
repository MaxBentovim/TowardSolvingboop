"""Checks the C engine and the C exhaustive solver against the independent Python reference.

1. Successor sets. For positions reached by random playouts of the Python reference, and for random
   placements of pieces that need not be reachable, the C engine's test mode (boop N P test) and the
   Python reference must report the same immediate-win flag and the same set of canonical successors.
2. Whole solutions. A retrograde solver written here on top of the Python reference enumerates every
   position reachable from the start of boop(3,3), boop(3,4) and boop(4,3), including positions reached
   by declining a win at once, and labels wins, losses and draws. Its counts and the start's value must equal those of the C solver (boop N P).

Usage: python3 -I scripts/crosscheck.py BOOP_BINARY SRC_DIR
Exits with status 1 at the first disagreement.
"""
import collections
import random
import subprocess
import sys

BOOP, SRC = sys.argv[1], sys.argv[2]
sys.path.insert(0, SRC)
from ref import Game, sample_states  # noqa: E402

PLAYOUT = [(3, 3), (3, 4), (4, 4), (4, 6), (4, 8), (5, 4), (5, 6), (6, 5), (6, 8)]
RANDOM = [(4, 4, 400), (4, 8, 150), (5, 5, 150), (5, 8, 150), (6, 6, 150), (6, 8, 150)]
SOLVE = [(3, 3), (3, 4), (4, 3)]


def random_states(g, count, seed):
    """Random placements: cat totals, then pieces on the board up to those totals, anywhere."""
    rng = random.Random(seed)
    p, out = g.p, []
    for _ in range(count):
        mC, oC = rng.randint(0, p), rng.randint(0, p)
        mk, mc = rng.randint(0, p - mC), rng.randint(0, mC)
        ok, oc = rng.randint(0, p - oC), rng.randint(0, oC)
        while mk + mc + ok + oc > g.s - 1:
            if mk:
                mk -= 1
            elif ok:
                ok -= 1
            elif mc:
                mc -= 1
            else:
                oc -= 1
        cells = rng.sample(range(g.s), mk + mc + ok + oc)
        b = [0] * g.s
        for i, c in enumerate(cells):
            b[c] = 1 if i < mk else 2 if i < mk + mc else 3 if i < mk + mc + ok else 4
        out.append(g.pack(b, mC, oC))
    return out


def compare(n, p, keys, label):
    g = Game(n, p)
    inp = ''.join('%032x\n' % k for k in keys)
    c_out = subprocess.run([BOOP, str(n), str(p), 'test'], input=inp, capture_output=True,
                           text=True, check=True).stdout.splitlines()
    if len(c_out) != len(keys):
        sys.exit(f'boop({n},{p}) {label}: C returned {len(c_out)} lines for {len(keys)} positions')
    succ = wins = 0
    for k, line in zip(keys, c_out):
        w, ks = g.successors(k)
        py = ' '.join([str(w), str(len(ks))] + ['%032x' % x for x in ks])
        if py != line.strip():
            sys.exit(f'MISMATCH boop({n},{p}) {label} at position {k:032x}')
        succ += len(ks)
        wins += w
    print(f'boop({n},{p}) {label}: {len(keys)} positions, {succ} successors, '
          f'{wins} with a winning move: all match')
    return len(keys)


def py_solve(n, p):
    """Breadth-first enumeration and retrograde analysis with the Python reference."""
    g = Game(n, p)
    start = g.key([0] * g.s, 0, 0)
    index, keys, succs, winf = {start: 0}, [start], [], []
    i = 0
    while i < len(keys):
        w, ks = g.successors(keys[i])
        winf.append(w)
        lst = []
        for k in ks:   # a win at once needs no edges, but declining it reaches these positions
            j = index.get(k)
            if j is None:
                j = index[k] = len(keys)
                keys.append(k)
            lst.append(j)
        succs.append([] if w else lst)
        i += 1
    V = len(keys)
    preds = [[] for _ in range(V)]
    for a, lst in enumerate(succs):
        for b in lst:
            preds[b].append(a)
    val, dist, left = [0] * V, [0] * V, [len(s) for s in succs]
    q = collections.deque()
    for a in range(V):
        if winf[a]:
            val[a], dist[a] = 1, 1
            q.append(a)
    while q:
        b = q.popleft()
        for a in preds[b]:
            if val[a]:
                continue
            if val[b] == 2:
                val[a], dist[a] = 1, dist[b] + 1
                q.append(a)
            else:
                left[a] -= 1
                if left[a] == 0:
                    val[a], dist[a] = 2, dist[b] + 1
                    q.append(a)
    res = {0: 'DRAW', 1: 'FIRST', 2: 'SECOND'}[val[0]]
    return V, val.count(1), val.count(2), val.count(0), res, dist[0]


def main():
    total = 0
    for n, p in PLAYOUT:
        total += compare(n, p, sample_states(Game(n, p), 400, 10 * n + p), 'playout positions')
    for n, p, cnt in RANDOM:
        total += compare(n, p, random_states(Game(n, p), cnt, 100 + 10 * n + p), 'random placements')
    print(f'successor sets: {total} positions compared, all match')
    for n, p in SOLVE:
        out = subprocess.run([BOOP, str(n), str(p)], capture_output=True, text=True,
                             check=True).stdout.splitlines()[0]
        f = dict(x.split('=', 1) for x in out.split() if '=' in x)
        c = (int(f['positions']), int(f['win']), int(f['loss']), int(f['draw']), f['result'],
             int(f['plies']))
        py = py_solve(n, p)
        tag = 'match' if c == py else 'MISMATCH'
        print(f'boop({n},{p}) solved by the Python reference: positions {py[0]}, wins {py[1]}, '
              f'losses {py[2]}, draws {py[3]}, start {py[4]} plies {py[5]}; C solver: {tag}')
        if c != py:
            sys.exit(1)
    print('all checks passed')


if __name__ == '__main__':
    main()
