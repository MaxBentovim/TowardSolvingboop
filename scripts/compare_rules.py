"""Compares the exact values of one variant under the two rule sets, position by position.

Usage: python3 compare_rules.py BGA_TABLE RULEBOOK_TABLE     (tables from ./export or ./second, sorted)
"""
import collections
import sys


def rows(path):
    with open(path) as f:
        for line in f:
            position, result, plies = line.rstrip('\n').rsplit(' ', 2)
            yield position, (result, int(plies))


def main():
    a, b = rows(sys.argv[1]), rows(sys.argv[2])
    only = shared = longer = shorter = 0
    changed = collections.Counter()
    x, y = next(a, None), next(b, None)
    while x or y:                                    # both files are sorted by position (LC_ALL=C)
        if x is None or (y is not None and y[0] < x[0]):
            only += 1                                # reachable only through the choice
            y = next(b, None)
            continue
        assert y is not None and x[0] == y[0], f'reachable under BGA rules only: {x[0]}'
        shared += 1
        if x[1][0] != y[1][0]:
            changed[x[1][0], y[1][0]] += 1
        elif x[1] != y[1]:
            longer += y[1][1] > x[1][1]
            shorter += y[1][1] < x[1][1]
        x, y = next(a, None), next(b, None)
    total = sum(changed.values())
    print(f'{shared:,} positions reachable under both, {only:,} only under the printed rules')
    print(f'  the result changes in {total:,} ({100 * total / shared:.2f}%); same result, faster in {shorter:,}, slower in {longer:,}'
          f' ({100 * (longer + shorter) / shared:.2f}%)')
    for (p, q), n in changed.most_common():
        print(f'    {p} -> {q}: {n:,}')


main()
