"""Compares the layered solver's two solutions of one variant, one under each rule set, value by value.

Usage: python3 compare_rules_layered.py BGA_WORK_DIR RULEBOOK_WORK_DIR     (needs numpy; about 1 GB for boop(5,4))

The rule sets have the same candidate positions, so the tables of values (two bytes a position: odd for a win,
even for a loss in that many plies, 65535 for a draw) and the marks of reachable positions line up.
"""
import glob
import re
import sys

import numpy as np

NAMES = 'win', 'loss', 'draw'


def newest(folder, kind):
    """{layer: file}: retro.c numbers the files of a layer; the highest number is the finished one."""
    files = {}
    for path in glob.glob(f'{folder}/{kind}_*.bin'):
        a, b, version = map(int, re.findall(r'\d+', path.rsplit('/', 1)[1]))
        files[a, b] = max(files.get((a, b), (0, '')), (version, path))
    return {layer: path for layer, (_, path) in files.items()}


def reached(path, size):
    """The first half of a file of marks: one bit a position, reachable from the empty board."""
    words = np.fromfile(path, dtype='<u8')
    return np.unpackbits(words[:len(words) // 2].view(np.uint8), bitorder='little')[:size].astype(bool)


def main():
    first, second = sys.argv[1:3]
    values, marks = (newest(first, 'val'), newest(second, 'val')), (newest(first, 'reach'), newest(second, 'reach'))
    assert values[0].keys() == values[1].keys() == marks[0].keys() == marks[1].keys()
    totals = {'candidate positions': [0, 0, 0, np.zeros((3, 3), int)],
              'positions reachable under both': [0, 0, 0, np.zeros((3, 3), int)]}
    only = [0, 0]
    for layer in sorted(values[0]):
        x, y = (np.fromfile(v[layer], dtype='<u2') for v in values)
        assert len(x) == len(y) and x.all() and y.all()
        p, q = (np.where(v == 65535, 2, 1 - v % 2) for v in (x, y))
        r, s = (reached(m[layer], len(x)) for m in marks)
        only[0] += int((r & ~s).sum())
        only[1] += int((s & ~r).sum())
        for total, use in zip(totals.values(), (np.ones(len(x), bool), r & s)):
            total[0] += int(use.sum())
            total[1] += int((use & (p == q) & (y < x)).sum())
            total[2] += int((use & (p == q) & (y > x)).sum())
            total[3] += np.bincount((3 * p + q)[use], minlength=9).reshape(3, 3)
    for name, (n, faster, slower, moved) in totals.items():
        changed = int(moved.sum() - np.trace(moved))
        print(f'{n:,} {name}')
        print(f'  the result changes in {changed:,} ({100 * changed / n:.2f}%); same result, faster in {faster:,}, slower in {slower:,}'
              f' ({100 * (faster + slower) / n:.2f}%)')
        for m, i, j in sorted(((int(moved[i, j]), i, j) for i in range(3) for j in range(3) if i != j), reverse=True):
            if m:
                print(f'    {NAMES[i]} -> {NAMES[j]}: {m:,}')
    print(f'reachable only under the printed rules: {only[1]:,}; only under Board Game Arena\'s: {only[0]:,}')


main()
