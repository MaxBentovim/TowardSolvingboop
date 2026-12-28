#!/usr/bin/env python3
"""Reads boop-benchmark.tsv and checks, for every position and under both rule sets,

  * the number of legal placements, of wins at once and of different next positions;
  * wins in 1 and losses in 2, and that no other position is one;
  * every move listed as fastest for a win in 3, and that no other move wins as fast;
  * the counts of move sequences in the file's header, below 400,000 or on the 3x3 board.

It uses the rules in ../certificates/check_certificate.py, the third implementation of the game in this
repository, and no search, so it also shows how little a program needs in order to use the file. To test an
engine of your own, replace `turns` below by your move generator and compare your search with the values.

Usage: python3 check_benchmark.py [boop-benchmark.tsv]      (about two minutes)
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'certificates'))
from check_certificate import Boop  # noqa: E402

games = {}
FLIP = str.maketrans('xXoO', 'oOxX')


def turns(n, p, position, rules):
    """Every turn of the player to move: [(move, None if it wins, else the position its opponent then faces)]."""
    game = games.setdefault((n, p), Boop(n, p))
    board, mine, theirs = position
    return [(move, after and (after[0].translate(FLIP), after[1][1], after[1][0]))
            for move, after in game.turns(board, (mine, theirs), 'x', rules == 'rulebook')]


def wins_at_once(n, p, position, rules):
    board, cats, _ = position
    if board.count('X') < 2 or cats < 3:             # three cats must be on the board after the move
        return False
    game = games[n, p]
    return any(after is None for _, after in game.turns(board, position[1:], 'x', rules == 'rulebook'))


def lost_in_two(n, p, all_turns, rules):
    """No win at once, and every turn lets the opponent win at once."""
    return all(after is not None and wins_at_once(n, p, after, rules) for _, after in all_turns)


def sequences(n, p, rules, plies):
    """The number of sequences of `plies` turns from the empty board."""
    level, total = {('.' * (n * n), 0, 0): 1}, 0
    for ply in range(plies):
        nexts, total = collections.Counter(), 0
        for position, times in level.items():
            for _, after in turns(n, p, position, rules):
                total += times
                if after:
                    nexts[after] += times
        level = nexts
    return total


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'boop-benchmark.tsv')
    with open(path) as f:
        lines = f.read().splitlines()
    header = [ln for ln in lines if ln.startswith('#')]
    names, *rows = [ln.split('\t') for ln in lines if not ln.startswith('#')]
    wrong = 0

    def expect(what, listed, found, where):
        nonlocal wrong
        if listed != found:
            wrong += 1
            print(f'{where}: {what} is {listed} in the file, {found} here')

    tally = collections.Counter()
    for fields in rows:
        row = dict(zip(names, fields))
        n, p = int(row['n']), int(row['p'])
        board, mine, theirs = row['position'].split()
        position = board.replace('/', ''), int(mine), int(theirs)
        for rules in ('bga', 'rulebook'):
            where = f'{row["id"]} ({rules})'
            all_turns = turns(n, p, position, rules)
            win = [move for move, after in all_turns if after is None]
            placements = {move.split('-')[0] for move, _ in all_turns}
            expect('placements', row['placements'], str(len(placements)), where)
            expect('wins_now', row['wins_now'], str(len(win)), where)
            expect('next', row[rules + '_next'], str(len({after for _, after in all_turns if after})), where)
            value = row[rules]
            expect('a win in 1', value == 'win 1', bool(win), where)
            expect('a loss in 2', value == 'loss 2', lost_in_two(n, p, all_turns, rules), where)
            if value == 'win 3':
                best = [move for move, after in all_turns if lost_in_two(n, p, turns(n, p, after, rules), rules)]
                expect('the list of fastest moves', sorted(row[rules + '_best'].split()), sorted(best), where)
            tally[value.split()[0]] += rules == 'bga'
    print(f'{len(rows):,} positions read: ' + ', '.join(f'{c:,} {v}' for v, c in tally.most_common()) + ' under bga')
    checked = 0
    for ln in header:
        m = re.match(r'#\s+(\d)x\d, (\d) pieces, (bga|rulebook|both): +([\d, ]+)$', ln)
        for rules in ('bga', 'rulebook') if m and m[3] == 'both' else [m[3]] if m else []:
            for plies, listed in enumerate(m[4].split(', '), 1):
                if int(listed) < 400000 or m[1] == '3':
                    checked += 1
                    expect(f'sequences of {plies} plies', int(listed), sequences(int(m[1]), int(m[2]), rules, plies), f'{m[1]}x{m[1]}, {m[2]} pieces, {rules}')
    print(f'{checked} counts of move sequences checked')
    print('everything agrees' if not wrong else f'{wrong} disagreements')
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    main()
