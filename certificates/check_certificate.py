#!/usr/bin/env python3
"""Checks proofs about small versions of boop: that a player can force a win within a number of plies, cannot be
beaten within a number of plies, or can never be beaten. (A ply is one player's turn.)

A proof is a playbook for one player: one move for every position that can arise with that player to move
and, for the first two claims, a number of plies: within how many the game will be won, or for how many more
it will not be lost. This program trusts none of it. Starting from the empty board it plays each move by the
rules below, tries every answer the opponent has, and accepts the playbook only if

  * every listed move is legal, and either wins at once or leaves the opponent no move that wins;
  * every answer leads to a position that is listed too, for a win with at least two plies fewer to go, and
    for a loss put off with at most two fewer. (With less than two to go there is nothing left to show.)

For a win, the number of plies left falls all the time, so no line of play goes on for ever, and a game can
only end in a win for the player who has the playbook. If the opponent can be kept from winning for one ply
less, no win is faster. Without a number, that player always has a move and never loses. Two playbooks that
never lose, one for each player, prove a draw.

The program needs only Python 3.8 or later. It shares no code with the solvers in ../src, and the rules of
the game are all in the class Boop, short enough to compare with the rulebook line by line.

Usage: python3 check_certificate.py FILE [FILE ...]
"""
import re
import sys
import time


class Boop:
    """boop on an n x n board with p kittens and p cats a player.

    A board is a string of n*n characters, the rows from the top: "." an empty square, "x" and "X" the
    kittens and cats of one player, "o" and "O" the other's. `cats` holds each player's number of cats, on
    the board and in the pool. A player's other pieces are kittens, p pieces in all."""

    def __init__(self, n, p):
        self.n, self.p = n, p
        squares = [(r, c) for r in range(n) for c in range(n)]
        number = {rc: i for i, rc in enumerate(squares)}
        self.name = ['abcdef'[c] + str(n - r) for r, c in squares]
        steps = [(dr, dc) for dr in (-1, 0, 1) for dc in (-1, 0, 1) if (dr, dc) != (0, 0)]
        # for each square: its neighbours, each with the square beyond it (None: off the board)
        self.around = [[(number[r + dr, c + dc], number.get((r + 2 * dr, c + 2 * dc)))
                        for dr, dc in steps if (r + dr, c + dc) in number] for r, c in squares]
        # every three squares in a row, column or diagonal
        self.lines = [tuple(number[r + i * dr, c + i * dc] for i in range(3)) for r, c in squares
                      for dr, dc in ((0, 1), (1, 0), (1, 1), (1, -1)) if (r + 2 * dr, c + 2 * dc) in number]
        # the eight rotations and reflections of the board
        m = n - 1
        self.images = [[number[f(r, c)] for r, c in squares] for f in (
            lambda r, c: (r, c), lambda r, c: (c, m - r), lambda r, c: (m - r, m - c), lambda r, c: (m - c, r),
            lambda r, c: (r, m - c), lambda r, c: (m - r, c), lambda r, c: (c, r), lambda r, c: (m - c, m - r))]

    def boop(self, board, square, piece):
        """The board after `piece` is placed on `square` and pushes its neighbours."""
        after = list(board)
        after[square] = piece
        for near, beyond in self.around[square]:
            pushed = board[near]
            if pushed == '.' or (piece in 'xo' and pushed in 'XO'):     # a kitten does not move a cat
                continue
            if beyond is None:                                          # off the board, back to its owner's pool
                after[near] = '.'
            elif board[beyond] == '.':                                  # one square away, if that square is free
                after[near], after[beyond] = '.', pushed
        return after

    def turns(self, board, cats, player, may_choose, placement=None):
        """Every way `player` ("x" or "o") can play a turn, or only those that begin with `placement`: yields
        (move, None) for a move that wins, and otherwise (move, (board, cats)). `may_choose`: with a line of
        three and all p pieces on the board, may the player act on either (the printed rules), or does the
        line come first (Board Game Arena)?"""
        kitten, cat, me = player, player.upper(), 'xo'.index(player)
        in_pool = {kitten: self.p - cats[me] - board.count(kitten), cat: cats[me] - board.count(cat)}
        for square in range(self.n * self.n):
            if board[square] != '.':
                continue
            for piece in (kitten, cat):
                move = piece + ':' + self.name[square]
                if in_pool[piece] < 1 or (placement and move != placement):
                    continue
                after = self.boop(board, square, piece)
                mine = [s for s, v in enumerate(after) if v == kitten or v == cat]
                all_on_board = len(mine) == self.p
                rows = [] if len(mine) < 3 else \
                    [row for row in self.lines if all(after[s] == kitten or after[s] == cat for s in row)]
                if any(after[a] == after[b] == after[c] == cat for a, b, c in rows) or \
                        (all_on_board and all(after[s] == cat for s in mine)):
                    yield move, None                                    # three cats in a row, or every piece a cat
                    continue
                to_remove = list(rows)                                  # one line of three, of the player's choice
                if all_on_board and (may_choose or not rows):
                    to_remove += [(s,) for s in mine]                   # or any one piece
                for gone in to_remove or [()]:
                    left, total = list(after), list(cats)
                    for s in gone:                                      # a kitten graduates: its owner gains a cat
                        total[me] += left[s] == kitten
                        left[s] = '.'
                    yield (move + '-' + ','.join(self.name[s] for s in gone) if gone else move,
                           (''.join(left), tuple(total)))


def read(path):
    """The header fields and the rows (plies left, board, cats, move) of a playbook."""
    head, rows = {}, []
    with open(path) as f:
        for number, line in enumerate(f, 1):
            if line.startswith('#'):
                key, _, value = line[1:].partition(':')
                head[key.strip()] = value.strip()
            elif line.strip():
                try:
                    plies, board, cats_x, cats_o, move = line.split()
                    rows.append((int(plies), board.replace('/', ''), (int(cats_x), int(cats_o)), move))
                except ValueError:
                    raise SystemExit(f'{path}: line {number} is not a row of a playbook')
    return head, rows


def check(path):
    """Returns (None, summary) if the playbook proves its claim, else (reason, None)."""
    head, rows = read(path)
    missing = [key for key in ('board', 'pieces', 'rules', 'player', 'claim') if key not in head]
    if missing:
        return 'the header does not give: ' + ', '.join(missing), None
    size = re.fullmatch(r'([3-9])x\1', head['board'])
    if not size or not re.fullmatch(r'[3-9]', head['pieces']) or head['rules'] not in ('bga', 'rulebook', 'either'):
        return 'the header is not that of a playbook', None
    n, p, player = int(size[1]), int(head['pieces']), head['player']
    win = re.fullmatch(r'win in (\d+)', head['claim'])
    delay = re.fullmatch(r'not beaten within (\d+) plies', head['claim'])
    if player not in ('first', 'second') or not (win or delay or head['claim'] == 'never loses'):
        return f'unknown claim: the {player} player, {head["claim"]}', None
    # In the file x is always the player who has the playbook. "either": x never uses the choice that the two
    # sets of rules disagree on and the opponent always has it, so the claim holds under both.
    x_may, o_may = {'bga': (False, False), 'rulebook': (True, True), 'either': (False, True)}[head['rules']]
    game = Boop(n, p)
    listed = {}                          # every image of every listed position -> its row
    for i, (plies, board, cats, move) in enumerate(rows):
        if len(board) != n * n:
            return f'row {i + 1}: the board does not have {n * n} squares', None
        for image in game.images:
            listed[''.join([board[s] for s in image]), cats] = i
    empty, claimed = ('.' * (n * n), (0, 0)), int((win or delay or [0, 0])[1])
    todo, reached, tried, answers = [], set(), {}, 0
    if player == 'first':
        if empty not in listed:
            return 'the empty board is not listed', None
        if win and rows[listed[empty]][0] > claimed or delay and rows[listed[empty]][0] < claimed:
            return f'the claim is {head["claim"]}, the playbook has {rows[listed[empty]][0]} plies', None
        todo.append(listed[empty])
        reached.add(listed[empty])
        opponents = None                 # the position the opponent faces, with the plies left
    else:
        opponents = empty, claimed + 1   # the opponent moves first
    while todo or opponents:
        if opponents:
            ((board, cats), plies), opponents = opponents, None
        else:
            plies, board, cats, move = rows[todo.pop()]
            outcomes = dict(game.turns(board, cats, 'x', x_may, move.split('-')[0]))
            if move not in outcomes:
                return f'{move} is not a legal move on {board} {cats}', None
            if outcomes[move] is None:                       # x wins here
                if win and plies < 1:
                    return f'no plies are left for the winning move on {board} {cats}', None
                continue
            board, cats = outcomes[move]
        same = min(''.join([board[s] for s in image]) for image in game.images), cats
        if same in tried and (tried[same] >= plies if delay else tried[same] <= plies):
            continue                                         # met before, with a number of plies as strict as now
        tried[same] = plies
        if delay and plies < 2:
            continue
        before = answers
        for answer, result in game.turns(board, cats, 'o', o_may):
            answers += 1
            if result is None:
                return f'the opponent wins with {answer} on {board} {cats}', None
            if delay and plies < 4:                          # one ply to hold at most, and x moves next
                continue
            row = listed.get(result)
            if row is None:
                return f'no move is listed after {answer} on {board} {cats}', None
            if win and rows[row][0] > plies - 2:
                return f'the plies left do not fall by two after {answer} on {board} {cats}', None
            if delay and rows[row][0] < plies - 2:
                return f'the plies held fall by more than two after {answer} on {board} {cats}', None
            if row not in reached:
                reached.add(row)
                todo.append(row)
        if answers == before:
            return f'the opponent has no move on {board} {cats}, which the rules do not cover', None
    under = {'bga': "with the line first, as on Board Game Arena", 'rulebook': 'under the printed rules',
             'either': 'under either reading of the rules'}[head['rules']]
    does = f'wins within {claimed} plies' if win else f'is {head["claim"]}' if delay else 'never loses'
    return None, (f'{n}x{n} board, {p} pieces: the {player} player {does}, {under}\n    {len(reached) + len(tried):,} '
                  f'positions, {len(reached):,} with that player to move; {answers:,} answers tried')


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    failed = 0
    for name in sys.argv[1:]:
        began = time.time()
        wrong, summary = check(name)
        failed += bool(wrong)
        print(f'{name}: ' + (f'REJECTED: {wrong}' if wrong else f'PROVED: {summary}, in {time.time() - began:.0f} s'))
    sys.exit(1 if failed else 0)
