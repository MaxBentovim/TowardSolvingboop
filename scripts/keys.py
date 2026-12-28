"""Turns the solver's hexadecimal position keys into the text form used by the certificates and the benchmark.

A key holds three masks of n*n bits each from the lowest bit (squares of the player to move, of the opponent,
and squares holding cats), then two groups of 4 bits, the cat totals of the player to move and of the opponent.
The text is the rows from the top separated by "/", x and X for the kittens and cats of the player to move, o
and O for the opponent's, "." for an empty square, then the two cat totals: "..x/.O./... 0 1".

As a program: python3 keys.py N < lines   replaces every 32-digit key in the lines by the text.
"""
import re
import sys


def text(key, n):
    k, s = int(key, 16), n * n
    mine, theirs, cats = k & (1 << s) - 1, k >> s & (1 << s) - 1, k >> 2 * s & (1 << s) - 1
    cell = ['X' if mine & cats & 1 << i else 'x' if mine >> i & 1 else
            'O' if theirs & cats & 1 << i else 'o' if theirs >> i & 1 else '.' for i in range(s)]
    rows = '/'.join(''.join(cell[r * n:r * n + n]) for r in range(n))
    return f'{rows} {k >> 3 * s & 15} {k >> 3 * s + 4 & 15}'


def images(position):
    """The eight images of a position in text form."""
    board, *cats = position.split()
    rows = board.split('/')
    out = []
    for _ in range(4):
        rows = [''.join(col) for col in zip(*rows[::-1])]              # a quarter turn
        out += [rows, rows[::-1]]
    return [' '.join(['/'.join(r)] + cats) for r in out]


def canonical(position):
    """The first of the eight images in ASCII order: the same text for positions equal up to symmetry."""
    return min(images(position))


if __name__ == '__main__':
    size = int(sys.argv[1])
    for line in sys.stdin:
        sys.stdout.write(re.sub(r'\b[0-9a-f]{32}\b', lambda m: text(m[0], size), line))
