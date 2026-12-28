#!/usr/bin/env python3
"""Shows that check_certificate.py rejects wrong playbooks: it damages right ones in twenty ways and checks each.

Usage: python3 test_checker.py        (under a minute)
"""
import os
import random
import sys
import tempfile

from check_certificate import check

HERE = os.path.dirname(os.path.abspath(__file__))
rng = random.Random(1)


def load(name):
    with open(os.path.join(HERE, name)) as f:
        lines = f.read().splitlines()
    return [ln for ln in lines if ln.startswith('#')], [ln.split() for ln in lines if not ln.startswith('#')]


def pick(rows, test):
    """The index of a random row that passes the test."""
    return rng.choice([i for i, r in enumerate(rows) if test(r)])


def with_move(rows, i, move):
    return rows[:i] + [rows[i][:4] + [move]] + rows[i + 1:]


head, rows = load('boop-5x5-3-bga.txt')                       # plies, board, cats of x, cats of o, move
draw_head, draw_rows = load('boop-4x4-3-second.txt')
late_head, late_rows = load('boop-5x5-3-delay.txt')
sooner = [ln.replace('win in 15', 'win in 13') for ln in head]
deep = pick(rows, lambda r: 5 <= int(r[0]) <= 11)
line = pick(rows, lambda r: r[4].count(',') == 2)
single = pick(rows, lambda r: '-' in r[4] and ',' not in r[4])
kitten = pick(rows, lambda r: r[2] == '0' and r[4][0] == 'x' and '-' not in r[4])
last = pick(rows, lambda r: r[0] == '1')
taken = rows[deep][1].replace('/', '').find('o')
held = pick(late_rows, lambda r: 5 <= int(r[0]) <= 11)
cases = [
    ('a row is missing', head, rows[:deep] + rows[deep + 1:]),
    ('the opening move is missing', head, [r for r in rows if set(r[1]) != {'.', '/'}]),
    ('a piece is placed on an occupied square', head, with_move(rows, deep, 'x:' + 'abcde'[taken % 5] + str(5 - taken // 5))),
    ('a cat is placed that the player does not have', head, with_move(rows, kitten, rows[kitten][4].replace('x', 'X'))),
    ('a line is formed but not removed', head, with_move(rows, line, rows[line][4].split('-')[0])),
    ('all pieces are on the board and none is removed', head, with_move(rows, single, rows[single][4].split('-')[0])),
    ('a winning move is replaced by no move at all', head, with_move(rows, last, '-')),
    ('a win is claimed two plies sooner', sooner, rows),
    ('every row claims two plies fewer', sooner, [[str(int(r[0]) - 2)] + r[1:] for r in rows]),
    ('the opponent is given the choice that the printed rules allow', [ln.replace('bga', 'either') for ln in head], rows),
    ('a row of a draw is missing', draw_head, draw_rows[1:]),
    ('a way not to lose is passed off as a win', [ln.replace('never loses', 'win in 30') for ln in draw_head], draw_rows),
    ('a loss is said to be put off two plies longer', [ln.replace('within 14', 'within 16') for ln in late_head], late_rows),
    ('a row of a loss put off is missing', late_head, late_rows[:held] + late_rows[held + 1:]),
    ('the file is empty', [], []),
    ('the header is missing', [], rows),
    ('every row of a win is missing', head, []),
    ('every row of a draw is missing', draw_head, []),
    ('every row of a loss put off is missing', late_head, []),
    ('kittens are written with another letter', head, [r[:4] + [r[4].replace('x:', '?:')] for r in rows]),
]
bad = False
for name in ('boop-5x5-3-bga.txt', 'boop-4x4-3-second.txt', 'boop-5x5-3-delay.txt'):
    wrong = check(os.path.join(HERE, name))[0]
    bad |= bool(wrong)
    print(f'{"accepted" if not wrong else "REJECTED":9} {name} as it is')
for label, h, r in cases:
    with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f:
        f.write('\n'.join(h + [' '.join(x) for x in r]) + '\n')
    reason = check(f.name)[0]
    os.unlink(f.name)
    bad |= not reason
    print(f'{"rejected" if reason else "ACCEPTED":9} {label}' + (f': {reason}' if reason else ''))
print('the checker passes' if not bad else 'THE CHECKER FAILS')
sys.exit(1 if bad else 0)
