"""Independent reference implementation of boop. move generation (slow, simple).

Board: list of S cells, 0 empty, 1 mover kitten, 2 mover cat, 3 opp kitten, 4 opp cat.
Boops are resolved simultaneously from the post-placement board (the C engine
resolves them one direction at a time; the two must agree).
Keys use the same packing as boop.c so successor sets can be compared.
"""
import random
import sys

DIRS = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]


class Game:
    def __init__(self, n, p):
        self.n, self.p, self.s = n, p, n * n
        self.lines = []
        for r in range(n):
            for c in range(n):
                for dr, dc in [(0, 1), (1, 0), (1, 1), (1, -1)]:
                    cells = [(r + i * dr, c + i * dc) for i in range(3)]
                    if all(0 <= a < n and 0 <= b < n for a, b in cells):
                        self.lines.append([a * n + b for a, b in cells])
        m = n - 1
        fs = [lambda r, c: (r, c), lambda r, c: (c, m - r), lambda r, c: (m - r, m - c),
              lambda r, c: (m - c, r), lambda r, c: (r, m - c), lambda r, c: (m - r, c),
              lambda r, c: (c, r), lambda r, c: (m - c, m - r)]
        self.syms = [[f(i // n, i % n)[0] * n + f(i // n, i % n)[1] for i in range(self.s)] for f in fs]

    def pack(self, board, mC, oC):
        S = self.s
        mine = sum(1 << i for i, v in enumerate(board) if v in (1, 2))
        opp = sum(1 << i for i, v in enumerate(board) if v in (3, 4))
        cat = sum(1 << i for i, v in enumerate(board) if v in (2, 4))
        return mine | (opp << S) | (cat << 2 * S) | (mC << 3 * S) | (oC << (3 * S + 4))

    def key(self, board, mC, oC):
        best = None
        for sym in self.syms:
            b2 = [0] * self.s
            for i, v in enumerate(board):
                b2[sym[i]] = v
            k = self.pack(b2, mC, oC)
            if best is None or k < best:
                best = k
        return best

    def unpack(self, k):
        S = self.s
        mine = k & ((1 << S) - 1)
        opp = (k >> S) & ((1 << S) - 1)
        cat = (k >> 2 * S) & ((1 << S) - 1)
        mC = (k >> 3 * S) & 15
        oC = (k >> (3 * S + 4)) & 15
        board = []
        for i in range(S):
            if mine >> i & 1:
                board.append(2 if cat >> i & 1 else 1)
            elif opp >> i & 1:
                board.append(4 if cat >> i & 1 else 3)
            else:
                board.append(0)
        return board, mC, oC

    @staticmethod
    def flip(board):
        return [{0: 0, 1: 3, 2: 4, 3: 1, 4: 2}[v] for v in board]

    def moves(self, board, mC, oC):
        """Yield ('win', None) or ('pos', (board, mC, oC)) for every move/choice,
        successors already from the opponent's point of view."""
        n, P = self.n, self.p
        kittens_on = board.count(1)
        cats_on = board.count(2)
        poolK = (P - mC) - kittens_on
        poolC = mC - cats_on
        for sq in range(self.s):
            if board[sq] != 0:
                continue
            for piece in (1, 2):
                if piece == 1 and poolK <= 0:
                    continue
                if piece == 2 and poolC <= 0:
                    continue
                b = list(board)
                b[sq] = piece
                r, c = divmod(sq, n)
                moves = []
                for dr, dc in DIRS:
                    r1, c1 = r + dr, c + dc
                    if not (0 <= r1 < n and 0 <= c1 < n):
                        continue
                    v = b[r1 * n + c1]
                    if v == 0:
                        continue
                    if piece == 1 and v in (2, 4):
                        continue
                    r2, c2 = r + 2 * dr, c + 2 * dc
                    if 0 <= r2 < n and 0 <= c2 < n:
                        if b[r2 * n + c2] != 0:
                            continue
                        moves.append((r1 * n + c1, r2 * n + c2))
                    else:
                        moves.append((r1 * n + c1, None))
                b2 = list(b)
                for src, dst in moves:
                    b2[src] = 0
                for src, dst in moves:
                    if dst is not None:
                        b2[dst] = b[src]
                b = b2
                lines = [L for L in self.lines if all(b[x] in (1, 2) for x in L)]
                if any(all(b[x] == 2 for x in L) for L in lines):
                    yield ('win', None)
                    continue
                if lines:
                    for L in lines:
                        g = sum(1 for x in L if b[x] == 1)
                        b3 = list(b)
                        for x in L:
                            b3[x] = 0
                        yield ('pos', (self.flip(b3), oC, mC + g))
                    continue
                mine = [i for i, v in enumerate(b) if v in (1, 2)]
                if len(mine) == P:
                    if all(b[i] == 2 for i in mine):
                        yield ('win', None)
                        continue
                    for i in mine:
                        b3 = list(b)
                        add = 1 if b[i] == 1 else 0
                        b3[i] = 0
                        yield ('pos', (self.flip(b3), oC, mC + add))
                    continue
                yield ('pos', (self.flip(b), oC, mC))

    def successors(self, k):
        board, mC, oC = self.unpack(k)
        win = 0
        keys = set()
        for kind, x in self.moves(board, mC, oC):
            if kind == 'win':
                win = 1
            else:
                keys.add(self.key(*x))
        return win, sorted(keys)


def sample_states(g, count, seed):
    """Random playouts from the start; collect positions (as raw packed keys)."""
    rng = random.Random(seed)
    out = []
    while len(out) < count:
        board, mC, oC = [0] * g.s, 0, 0
        for _ in range(rng.randint(1, 80)):
            out.append(g.pack(board, mC, oC))
            opts = [x for kind, x in g.moves(board, mC, oC) if kind == 'pos']
            if not opts:
                break
            board, mC, oC = rng.choice(opts)
    return out[:count]


if __name__ == '__main__':
    n, p, count, seed = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
    g = Game(n, p)
    mode = sys.argv[5] if len(sys.argv) > 5 else 'gen'
    if mode == 'gen':
        for k in sample_states(g, count, seed):
            print('%032x' % k)
    elif mode == 'expect':
        for line in sys.stdin:
            line = line.strip()
            if not line:
                continue
            w, keys = g.successors(int(line, 16))
            print(w, len(keys), ' '.join('%032x' % k for k in keys))
