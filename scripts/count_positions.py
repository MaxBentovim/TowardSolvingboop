"""Exact counts of the candidate positions of boop(N,P), up to symmetry (paper, Sect. 3).

A candidate position is a board, the two cat totals and the player to move, seen from the player to
move, such that each player has at most P-1 pieces on the board and no more kittens or cats than their
inventory allows (Lemma 2's first condition). The filtered count also excludes positions in which the
player who has just moved has three cats in a row (Lemma 2's second condition). Symmetry classes are
counted exactly with Burnside's lemma: the average, over the board's eight symmetries, of the number of
positions that each symmetry leaves unchanged.

Also prints the classes by layer of cat totals, by coupled pair of layers ({a,b}: the ordered layers
(a,b) and (b,a), which depend on each other because the player to move alternates), and the mean
number of legal placements (empty squares times piece types in the mover's pool) over all classes.

Usage: python3 -I scripts/count_positions.py NOTRIPLE_BINARY
"""
import subprocess
import sys
from functools import lru_cache
from math import comb

NOTRIPLE = sys.argv[1]


def symmetries(N):
    def rc(s):
        return divmod(s, N)
    maps = [lambda r, c: (r, c), lambda r, c: (c, N - 1 - r), lambda r, c: (N - 1 - r, N - 1 - c),
            lambda r, c: (N - 1 - c, r), lambda r, c: (r, N - 1 - c), lambda r, c: (N - 1 - r, c),
            lambda r, c: (c, r), lambda r, c: (N - 1 - c, N - 1 - r)]
    out = []
    for f in maps:
        perm = [f(*rc(s))[0] * N + f(*rc(s))[1] for s in range(N * N)]
        seen, cycles = set(), []
        for s in range(N * N):
            if s in seen:
                continue
            cyc, x = [], s
            while x not in seen:
                seen.add(x)
                cyc.append(x)
                x = perm[x]
            cycles.append(cyc)
        out.append(cycles)
    return out


def triples(N):
    ts = []
    for r in range(N):
        for c in range(N):
            for dr, dc in ((0, 1), (1, 0), (1, 1), (1, -1)):
                r2, c2 = r + 2 * dr, c + 2 * dc
                if 0 <= r2 < N and 0 <= c2 < N:
                    ts.append((1 << (r * N + c)) | (1 << ((r + dr) * N + c + dc)) | (1 << (r2 * N + c2)))
    return ts


def notriple_identity(N, K):
    out = subprocess.run([NOTRIPLE, str(N), str(K)], capture_output=True, text=True, check=True).stdout
    return {int(a): int(b) for a, b in (ln.split() for ln in out.splitlines())}


def cat_sets(N, P, cycles, filtered, tri):
    """For one symmetry: {(cycle-length counts used): number of sets of at most P-1 squares that are
    unions of its cycles (with no three in a row if filtered)}. The identity is counted by notriple."""
    lengths = sorted({len(c) for c in cycles})
    res = {}
    if all(len(c) == 1 for c in cycles):
        S = N * N
        counts = notriple_identity(N, P - 1) if filtered else {k: comb(S, k) for k in range(P)}
        for k, v in counts.items():
            res[(k,)] = v
        return lengths, res
    masks = [sum(1 << s for s in c) for c in cycles]
    lens = [len(c) for c in cycles]

    def rec(i, mask, size, used):
        if i == len(cycles):
            if filtered and any(mask & t == t for t in tri):
                return
            key = tuple(used)
            res[key] = res.get(key, 0) + 1
            return
        rec(i + 1, mask, size, used)
        if size + lens[i] <= P - 1:
            used[lengths.index(lens[i])] += 1
            rec(i + 1, mask | masks[i], size + lens[i], used)
            used[lengths.index(lens[i])] -= 1
    rec(0, 0, 0, [0] * len(lengths))
    return lengths, res


def counts(N, P, filtered, stage_by_cats=None):
    """{(Cm, Co): (orbits, orbit-weighted sum of placements)} for every layer of boop(N,P). If a dict is
    given as stage_by_cats, it receives the final stage's classes by the mover's cats on the board."""
    S, tri = N * N, triples(N)
    total = {}
    syms = symmetries(N)
    per_sym = [cat_sets(N, P, cyc, filtered, tri) + (cyc,) for cyc in syms]
    layer_sum = {(a, b): [0, 0] for a in range(P + 1) for b in range(P + 1)}
    for lengths, sets, cyc in per_sym:
        avail = [sum(1 for c in cyc if len(c) == L) for L in lengths]

        @lru_cache(maxsize=None)
        def rest(remaining):
            """dp[(a1,a2,a3)]: labelings of the remaining cycles with mover kittens, mover cats and
            opponent kittens covering a1, a2, a3 squares (at most P-1 each)."""
            dp = {(0, 0, 0): 1}
            for L, n in zip(lengths, remaining):
                for _ in range(n):
                    nd = {}
                    for (a1, a2, a3), v in dp.items():
                        for d in ((0, 0, 0), (L, 0, 0), (0, L, 0), (0, 0, L)):
                            k = (a1 + d[0], a2 + d[1], a3 + d[2])
                            if max(k) <= P - 1:
                                nd[k] = nd.get(k, 0) + v
                    dp = nd
            return dp
        for used, nsets in sets.items():
            a4 = sum(L * u for L, u in zip(lengths, used))
            remaining = tuple(n - u for n, u in zip(avail, used))
            for (a1, a2, a3), ways in rest(remaining).items():
                if a1 + a2 > P - 1 or a3 + a4 > P - 1:
                    continue
                empty = S - a1 - a2 - a3 - a4
                for Cm in range(P + 1):
                    if a1 > P - Cm or a2 > Cm:
                        continue
                    types = (P - Cm - a1 > 0) + (Cm - a2 > 0)
                    for Co in range(P + 1):
                        if a3 > P - Co or a4 > Co:
                            continue
                        layer_sum[(Cm, Co)][0] += nsets * ways
                        layer_sum[(Cm, Co)][1] += nsets * ways * empty * types
                        if stage_by_cats is not None and Cm == Co == P:
                            stage_by_cats[a2] = stage_by_cats.get(a2, 0) + nsets * ways
    for k, (n, pl) in layer_sum.items():
        assert n % 8 == 0 and pl % 8 == 0
        total[k] = (n // 8, pl // 8)
    if stage_by_cats is not None:
        for a2 in stage_by_cats:
            assert stage_by_cats[a2] % 8 == 0
            stage_by_cats[a2] //= 8
        assert sum(stage_by_cats.values()) == total[(P, P)][0]
    return total


def report(N, P):
    out = {}
    for filtered in (False, True):
        L = counts(N, P, filtered)
        tag = 'filtered' if filtered else 'inventory'
        out[tag] = L
        allc = sum(v[0] for v in L.values())
        pl = sum(v[1] for v in L.values())
        print(f'boop({N},{P}) {tag:9s}: classes {allc:,}  final stage {L[(P, P)][0]:,}  '
              f'mean placements {pl / allc:.4f}  placements {pl:,}')
    return out


def main():
    for N, P in ((3, 3), (3, 4), (4, 3), (4, 4), (5, 3), (5, 4), (6, 3), (6, 4)):
        report(N, P)
    print('final stages of small boards, filtered (compare results/exact_final_stage.txt):')
    for N, K in ((4, 3), (4, 4), (4, 5), (4, 6), (4, 7), (4, 8), (5, 3), (5, 4), (5, 5), (6, 3), (6, 4)):
        L = counts(N, K, True)
        print(f'  stage {N}x{N}, {K} cats: {L[(K, K)][0]:,}')
    out = report(6, 8)
    by = {}
    counts(6, 8, True, by)
    print('boop(6,8) filtered final stage by the mover\'s cats on the board: ' +
          ', '.join(f'{a2}: {by.get(a2, 0):,}' for a2 in range(8)))
    for tag in ('inventory', 'filtered'):
        L = out[tag]
        big = max(L, key=lambda k: L[k][0])
        pairs = {}
        for (a, b), (n, _) in L.items():
            key = (min(a, b), max(a, b))
            pairs[key] = pairs.get(key, 0) + n
        bigp = max(pairs, key=pairs.get)
        ge6 = sum(n for (a, b), (n, _) in L.items() if min(a, b) >= 6)
        ge7 = sum(n for (a, b), (n, _) in L.items() if min(a, b) >= 7)
        print(f'boop(6,8) {tag:9s}: largest ordered layer {big} {L[big][0]:,}; largest coupled pair '
              f'{bigp} {pairs[bigp]:,} (= {pairs[bigp] * 2 / 8 / 1e15:.2f} PB at two bits a position); '
              f'pairs {len(pairs)}; both >= 6 cats {ge6:,}; both >= 7 cats {ge7:,}')


if __name__ == '__main__':
    main()
