"""Builds benchmark/boop-benchmark.tsv. Run by scripts/build_benchmark.sh, in steps:

  python3 make_benchmark.py starts54 RESULTS WORK   writes the first positions of boop(5,4), as text and as keys
  python3 make_benchmark.py pick54 RESULTS WORK     picks positions of boop(5,4) from random ones, and lists the
                                                    positions that can follow, whose values are needed too
  python3 make_benchmark.py lists RESULTS WORK      writes the positions of the real board to be searched
  python3 make_benchmark.py found RESULTS WORK      writes the positions that the deeper searches settled, for the
                                                    second engine
  python3 make_benchmark.py assemble RESULTS WORK   merges the archived outputs in RESULTS with the engines'
                                                    outputs in WORK and prints the benchmark

It stops at any disagreement between the two engines, between a search and an exact solution, or between an
engine and the third implementation of the rules in certificates/check_certificate.py.
"""
import collections
import glob
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'certificates')]
from check_certificate import Boop  # noqa: E402
from keys import canonical, images, text  # noqa: E402

RULES = ('bga', 'rulebook')
FULL = [(3, 3), (3, 4), (4, 3), (4, 4), (5, 3), (6, 3)]
STAGE = [(4, 3), (4, 4), (4, 5), (4, 6), (4, 7), (4, 8), (5, 3), (5, 4), (5, 5), (6, 3), (6, 4)]
WORD = {'WIN': 'win', 'LOSS': 'loss', 'OPEN': 'open', 'BUDGET': 'open'}


def lines(*path):
    with open(os.path.join(*path)) as f:
        return f.read().splitlines()


def to_key(position, n):
    """The solver's key of a position in text form (the inverse of keys.text)."""
    board, mine, theirs = position.split()
    k, s = 0, n * n
    for i, c in enumerate(board.replace('/', '')):
        k |= (c in 'xX') << i | (c in 'oO') << s + i | (c in 'XO') << 2 * s + i
    return f'{k | int(mine) << 3 * s | int(theirs) << 3 * s + 4:032x}'


# ---- what the archived outputs hold

def records(results):
    """The recorded bot games: {(game, plies left): key}."""
    out = {}
    for ln in lines(results, 'game_records_depth3.txt'):
        if not ln.startswith('G'):
            g, r, k, _ = ln.split()
            out[int(g), int(r)] = k
    return out


def archived(results):
    """Every search result of boop.c's tools on the real board: {canonical position: [(verdict, plies)]}."""
    out = collections.defaultdict(list)

    def add(key, verdict, depth, searched):
        v = WORD[verdict]
        out[canonical(text(key, 6))].append((v, int(depth) if v != 'open' else int(searched)))
    for name in ('missed_wins_scan', 'after_missed_wins', 'after_missed_wins_10'):
        for ln in lines(results, name + '.txt'):
            f = ln.split()
            add(f[2], *f[3:6])
    for name in ('loop_positions_quick', 'loop_positions_deep'):
        for ln in lines(results, name + '.txt'):
            add(*ln.split()[:4])
    for ln in lines(results, 'final_stage_cycle.txt')[-2:]:
        add(*ln.split()[:4])
    rec = records(results)
    for ln in lines(results, 'backward.txt'):
        g, r, verdict, depth = ln.split()[:4]
        if verdict == 'PROVED':
            add(rec[int(g), int(r)], 'WIN' if int(r) % 2 else 'LOSS', depth, 0)
    for name in ('final_stage_uniform_6x6', 'final_stage_strata_6x6'):
        for k, ln in zip(lines(results, name + '_keys.txt'), lines(results, name + '.txt')):
            add(k.split()[2], *ln.split()[2:5])
    return out


def missed(results):
    """The missed wins in five (scripts/missed_after.py): [(game, plies left)]."""
    scan = {}
    for ln in lines(results, 'missed_wins_scan.txt'):
        g, r, _, verdict, depth = ln.split()[:5]
        scan[int(g), int(r)] = verdict, int(depth)
    out = [(g, r) for (g, r), v in scan.items() if v == ('WIN', 5) and (g, r - 1) in scan
           and not (scan[g, r - 1][0] == 'LOSS' and scan[g, r - 1][1] <= 4)]
    return sorted(out, key=lambda x: (x[0], -x[1]))


def make_lists(results, work):
    """Positions to search again: by the plies at which boop.c settled them, or searched them in full."""
    known, groups = archived(results), collections.defaultdict(set)
    rec, loop = records(results), {canonical(text(k, 6)) for k in lines(results, 'loop_positions.txt')}
    sample = {canonical(text(ln.split()[2], 6)) for name in ('uniform', 'strata')
              for ln in lines(results, f'final_stage_{name}_6x6_keys.txt')}
    bot = {canonical(text(k, 6)) for k in rec.values()}
    cycle = {canonical(text(ln.split()[0], 6)) for ln in lines(results, 'final_stage_cycle.txt')[-2:]}
    deeper = collections.defaultdict(set)
    for position in bot | loop | sample | cycle:
        settled = [d for v, d in known[position] if v != 'open']
        deepest = settled[0] if settled else max(d for _, d in known[position])
        # where nothing is known to be forced, both engines search side by side to 8 plies at most
        groups[max(5, deepest) if settled else min(8, deepest)].add(position)
        # boop.c looked further than that with the line first: it must look as far with the choice, or the two
        # values say nothing about whether the rules matter
        if not settled and deepest > 8:
            deeper[deepest].add(position)
    for depth, group in groups.items():
        write_list(work, f'search_{depth}', sorted(group), 6)
    for depth, group in deeper.items():
        write_list(work, f'deeper_{depth}', sorted(group), 6)


def found(results, work):
    """The positions that boop.c settled only when it searched as deep with the choice as with the line first."""
    groups = collections.defaultdict(set)
    for position, (verdict, plies) in searched(work, 'rulebook')[1].items():
        if verdict != 'open':
            groups[plies].add(position)
    for depth, group in groups.items():
        write_list(work, f'found_{depth}', sorted(group), 6)


def write_list(work, name, positions, n):
    with open(os.path.join(work, name + '.txt'), 'w') as f, open(os.path.join(work, name + '.keys'), 'w') as g:
        for position in positions:
            f.write(position + '\n')
            g.write(to_key(position, n) + '\n')


def starts54(results, work):
    """The empty 5x5 board, the five openings off the centre and every position after a reply to them."""
    empty = '/'.join(['.' * 5] * 5) + ' 0 0'
    openings = sorted({canonical(q) for _, q in turns(empty, 5, 4, 'bga')} - {canonical('...../...../..o../...../..... 0 0')})
    replies = sorted({canonical(q) for o in openings for _, q in turns(o, 5, 4, 'bga')})
    for name, positions in (('empty', [empty]), ('openings', openings), ('replies', replies)):
        write_list(work, name, positions, 5)


def pick54(results, work):
    """Positions of boop(5,4) by result and length, and where the rule sets disagree; and all that can follow."""
    value = {}
    for rules in RULES:
        for ln in lines(work, f'sample_54_{rules}.txt'):
            k, *v = ln.split()
            value.setdefault(k, {})[rules] = (v[0].lower(), int(v[1]) if len(v) > 1 else 0)
    groups = collections.defaultdict(list)
    for k, v in value.items():
        groups[v['bga']].append(k)
        if v['bga'][0] != v['rulebook'][0]:
            groups[v['bga'][0], v['rulebook'][0]].append(k)
    picked = {}
    for group in sorted(groups, key=str):
        size = 12 if isinstance(group[1], str) else 20 if group[0] == 'draw' else 5
        for position in sorted((canonical(text(k, 5)) for k in groups[group]), key=rank)[:size]:
            picked.setdefault(position, 'rules-differ' if isinstance(group[1], str) else 'exact')
    with open(os.path.join(work, 'picked_54.txt'), 'w') as f:
        for position, group in picked.items():
            f.write(f'{group} {position}\n')
    empty = '/'.join(['.' * 5] * 5) + ' 0 0'
    first = [q for _, q in turns(empty, 5, 4, 'bga')]
    ask = {canonical(q) for q in list(picked) + [empty] + first}
    ask |= {canonical(q) for q0 in sorted(ask) for rules in RULES for _, q in turns(q0, 5, 4, rules) if q}
    write_list(work, 'ask_54', sorted(ask), 5)


# ---- reading the engines' outputs

def searched(work, rules):
    """Results of both engines on the lists: ({position: result of boop.c}, the same where it looked deeper alone,
    {position: (result, fastest moves)} of second.c, its results on what the deeper search settled)."""
    first, further, second, again = {}, {}, {}, {}
    for kind, found in (('search', first), ('deeper', further)):
        for path in glob.glob(os.path.join(work, f'first_{rules}_{kind}_*.out')):
            for ln in lines(path):
                k, verdict, depth, full = ln.split()[:4]
                v = WORD[verdict]
                found[canonical(text(k, 6))] = v, int(depth) if v != 'open' else int(full)
    for path in glob.glob(os.path.join(work, f'second_{rules}_search_*.out')):
        for ln in lines(path):
            f = ln.split()
            second[canonical(' '.join(f[:3]))] = (f[3], int(f[4])), ' '.join(f[:3]), f[6:]
    for path in glob.glob(os.path.join(work, f'second_{rules}_found_*.out')):
        for ln in lines(path):
            f = ln.split()
            again[canonical(' '.join(f[:3]))] = f[3], int(f[4])
    return first, further, second, again


def merge(position, results):
    """One value from several searches of a position; stops if they contradict each other."""
    settled = {r for r in results if r[0] != 'open'}
    deepest = max((d for v, d in results if v == 'open'), default=0)
    if len(settled) > 1 or (settled and min(settled)[1] <= deepest):
        sys.exit(f'searches disagree on {position}: {results}')
    return settled.pop() if settled else ('open', deepest)


def show(value):
    return 'draw' if value[0] == 'draw' else f'{value[0]} {value[1]}'


# ---- the exact solutions

def table(work, rules, n, p, kind='full'):
    return os.path.join(work, 'tables', f'first_{rules}_{n}{p}_{kind}.txt')


def rows_of(path):
    with open(path) as f:
        for ln in f:
            position, result, plies = ln.rstrip('\n').rsplit(' ', 2)
            yield position, (result, int(plies))


def rank(position):
    """A fixed random-looking order, so that a sample does not depend on how a table was made."""
    return hashlib.sha256(position.encode()).hexdigest()


def strata(path, each, draws):
    """For every result and length, the first `each` positions in rank order (`draws` for draws)."""
    groups = collections.defaultdict(list)
    for position, value in rows_of(path):
        group, size = groups[value], draws if value[0] == 'draw' else each
        r = rank(position)
        if len(group) < size:
            group.append((r, position))
            group.sort()
        elif r < group[-1][0]:
            group[-1] = r, position
            group.sort()
    return [(position, value) for value in sorted(groups) for _, position in groups[value]]


def disagreements(work, n, p, each):
    """Positions whose result (not just its length) differs between the two rule sets."""
    a, b = rows_of(table(work, 'bga', n, p)), rows_of(table(work, 'rulebook', n, p))
    found = collections.defaultdict(list)
    y = next(b)
    for position, value in a:
        while y[0] != position:
            y = next(b)
        if value[0] != y[1][0]:
            found[value[0], y[1][0]].append((rank(position), position))
    return [position for pair in sorted(found) for _, position in sorted(found[pair])[:each]]


# ---- the third implementation

GAMES = {}
FLIP = str.maketrans('xXoO', 'oOxX')


def turns(position, n, p, rules):
    """[(move, None or next position)] by check_certificate.py; the next position from its mover's side."""
    game = GAMES.setdefault((n, p), Boop(n, p))
    board, mine, theirs = position.split()
    out = []
    for move, after in game.turns(board.replace('/', ''), (int(mine), int(theirs)), 'x', rules == 'rulebook'):
        if after:
            b = after[0].translate(FLIP)
            after = '/'.join(b[i:i + n] for i in range(0, n * n, n)) + f' {after[1][1]} {after[1][0]}'
        out.append((move, after))
    return out


def counts(position, n, p, rules):
    """Legal placements, how many win at once, distinct next positions, and those up to symmetry."""
    all_turns = turns(position, n, p, rules)
    after = {q for _, q in all_turns if q}
    return (len({m.split('-')[0] for m, _ in all_turns}), sum(q is None for _, q in all_turns), len(after),
            len({canonical(q) for q in after}))


def in_image(move, position, listed, n):
    """`move`, given for the image `listed` of `position`, turned back to `position`."""
    if position == listed:
        return move
    names = ['abcdef'[c] + str(n - r) for r in range(n) for c in range(n)]
    # follow every square through the same turn: number the squares and apply images() to the numbering
    marks = '/'.join(''.join(chr(0x100 + r * n + c) for c in range(n)) for r in range(n)) + ' 0 0'
    for shape, marked in zip(images(position), images(marks)):
        if shape == listed:
            source = [ord(c) - 0x100 for c in marked.split()[0].replace('/', '')]
            piece, rest = move.split(':')
            put, *gone = rest.replace('-', ',').split(',')
            back = [names[source[names.index(s)]] for s in [put] + gone]
            order = sorted(back[1:], key=names.index)
            return piece + ':' + back[0] + ('-' + ','.join(order) if order else '')
    sys.exit(f'{listed} is no image of {position}')


# ---- the benchmark

class Row:
    def __init__(self, name, group, n, p, position, note=''):
        self.name, self.group, self.n, self.p, self.position, self.note = name, group, n, p, position, note
        self.value, self.best, self.count, self.checked = {}, {'bga': [], 'rulebook': []}, {}, ''


def assemble(results, work):
    rec, known = records(results), archived(results)
    first, further, second, again = {}, {}, {}, {}
    for rules in RULES:
        first[rules], further[rules], second[rules], again[rules] = searched(work, rules)
    rows, seen = [], {}

    def add(row, *others):
        """Adds a row unless its position, up to symmetry, has one already; returns the row that has it."""
        c = row.n, row.p, canonical(row.position)
        if c in seen:
            return seen[c]
        seen[c] = row
        rows.append(row)
        return row

    # 1. starting positions
    for n, p in FULL + [(5, 4), (6, 4), (6, 8)]:
        empty = '/'.join(['.' * n] * n) + ' 0 0'
        add(Row(f'start-{n}{p}', 'start', n, p, empty, f'the empty {n}x{n} board, {p} pieces a player'))
    # 2. every distinct first placement on the solved boards, for the second player
    for n, p in FULL + [(5, 4)]:
        empty = '/'.join(['.' * n] * n) + ' 0 0'
        for move, q in turns(empty, n, p, 'bga'):
            add(Row(f'first-{n}{p}-{move[2:]}', 'first-move', n, p, q, f'after a first kitten on {move[2:]}'))
    # 3. the missed wins, and the positions after them
    played = {}
    for g, r in missed(results):
        before, after = text(rec[g, r], 6), text(rec[g, r - 1], 6)
        played[g, r] = next(m for m, q in turns(before, 6, 8, 'bga') if q == after)
        note = f'game {g}, {r} plies before the end; the bot played {played[g, r]} and gave up the win in 5'
        note += {(20, 41): ' (Fig. 3 of the paper)', (8, 8): ' and the game (Sect. 6.5)',
                 (27, 10): ' and the game (Sect. 6.5)'}.get((g, r), '')
        add(Row(f'missed-{g}-{r}', 'missed-win', 6, 8, before, note))
    for g, r in played:
        add(Row(f'after-{g}-{r - 1}', 'after-missed-win', 6, 8, text(rec[g, r - 1], 6), f'game {g}, after {played[g, r]} in missed-{g}-{r}'))
    # 4. the cycle of Sect. 6.4: X:b6 leads from the first position to the second, X:a5 back again
    one = text(rec[8, 5], 6)
    two = dict(turns(one, 6, 8, 'bga'))['X:b6']
    if dict(turns(two, 6, 8, 'bga'))['X:a5'] != one:
        sys.exit('the cycle does not close')
    add(Row('cycle-1', 'cycle', 6, 8, one, 'game 8, 5 plies before the end; X:b6 leads to cycle-2'))
    add(Row('cycle-2', 'cycle', 6, 8, two, 'X:a5 leads back to cycle-1 exactly'))
    # 5. positions that bots repeated three times
    for i, k in enumerate(dict.fromkeys(lines(results, 'loop_positions.txt'))):
        add(Row(f'loop-{i + 1}', 'loop', 6, 8, text(k, 6), 'repeated three times in a game of depth-2 bots'))
    # 6. every other recorded position of the depth-3 games
    times = collections.Counter(canonical(text(k, 6)) for k in rec.values())
    for (g, r), k in rec.items():
        position = text(k, 6)
        c = times[canonical(position)]
        add(Row(f'bot-{g}-{r}', 'bot-game', 6, 8, position, f'game {g}, {r} plies before the end' + (f'; recorded {c} times' if c > 1 else '')))
    # 7. the sampled positions of the final stage of the real game
    for name in ('uniform', 'strata'):
        for i, ln in enumerate(lines(results, f'final_stage_{name}_6x6_keys.txt')):
            add(Row(f'stage-{name}-{i + 1}', 'final-stage', 6, 8, text(ln.split()[2], 6), 'random position with every piece a cat'))

    for row in rows:
        if row.n != 6 or row.p != 8 or row.group == 'start':
            continue
        c = canonical(row.position)
        for rules in RULES:
            (two_value, listed, best), one_value = second[rules][c], first[rules].get(c)
            both = [two_value] + ([one_value] if one_value else [])
            if rules == 'bga':
                row.value[rules] = merge(row.position, both + known[c])
                row.checked = 'both'
                if row.value[rules][0] == 'open' and two_value[1] < row.value[rules][1]:
                    # a reviewer's program confirmed the deeper searches, too (paper, Sect. 8)
                    row.checked = f'both to {two_value[1]}, first and review to {row.value[rules][1]}'
                elif two_value != row.value[rules]:
                    row.checked = 'first'
            else:
                if one_value != two_value:
                    sys.exit(f'the engines differ under the printed rules on {row.position}: {one_value}, {two_value}')
                more = further[rules].get(c)
                if more and more[0] != 'open' and again[rules].get(c) != more:
                    sys.exit(f'the second engine does not confirm {more} on {row.position}')
                row.value[rules] = merge(row.position, both + ([more] if more else []))
                line = row.value['bga']
                if 'open' == line[0] == row.value[rules][0] and line[1] != row.value[rules][1]:
                    sys.exit(f'searched to different depths under the two rule sets: {row.position}')
                if line[0] == 'open' != row.value[rules][0]:
                    row.note += f'; with the choice a {row.value[rules][0]} in {row.value[rules][1]}'
            if row.value[rules] == two_value:
                row.best[rules] = [in_image(m, row.position, listed, 6) for m in best]

    # 8. exact values: samples by result and length, positions on which the rule sets disagree
    exact = []
    for n, p in FULL:
        for position, _ in strata(table(work, 'bga', n, p), 10, 40):
            exact.append(Row('', 'exact', n, p, position))
        for position in disagreements(work, n, p, 12):
            exact.append(Row('', 'rules-differ', n, p, position))
    for ln in lines(work, 'picked_54.txt'):
        group, position = ln.split(' ', 1)
        exact.append(Row('', group, 5, 4, position))
    for n, p in STAGE:
        for position, _ in strata(table(work, 'bga', n, p, 'stage'), 5, 10):
            exact.append(Row('', 'exact-final-stage', n, p, position, 'every piece a cat'))
    number = collections.Counter()
    for row in exact:
        if add(row) is row:
            number[row.group, row.n, row.p] += 1
            row.name = f'{row.group}-{row.n}{row.p}-{number[row.group, row.n, row.p]}'

    def source(row, rules):
        """Where the exact values of a row and of the positions after it are."""
        if row.group == 'exact-final-stage':
            return 'bga', row.n, row.p, 'stage'
        return rules, row.n, row.p, 'layered' if (row.n, row.p) == (5, 4) else 'full'
    exact = [row for row in rows if (row.n, row.p) not in ((6, 8), (6, 4)) or row.group == 'exact-final-stage']
    for rules in RULES:
        wanted, after = {}, {}
        for row in exact:
            after[row] = [(m, q and canonical(q)) for m, q in turns(row.position, row.n, row.p, rules)]
            wanted.setdefault(source(row, rules), {}).update(
                dict.fromkeys([canonical(row.position)] + [q for _, q in after[row] if q]))
        for place, need in wanted.items():
            if place[3] == 'layered':
                found = ((canonical(text(k, 5)), (v[0].lower(), int(v[1]) if len(v) > 1 else 0))
                         for k, *v in map(str.split, lines(work, f'value_54_{rules}.txt')))
            else:
                found = rows_of(table(work, *place))
            for position, value in found:
                if position in need:
                    need[position] = value
        for row in exact:
            need = wanted[source(row, rules)]
            value = need[canonical(row.position)]
            nexts = [need[q] for _, q in after[row] if q]
            # the value must follow from the next positions, by the third implementation's moves
            if any(q is None for _, q in after[row]):
                right = 'win', 1
            elif any(v[0] == 'loss' for v in nexts):
                right = 'win', 1 + min(v[1] for v in nexts if v[0] == 'loss')
            elif all(v[0] == 'win' for v in nexts):
                right = 'loss', 1 + max(v[1] for v in nexts)
            else:
                right = 'draw', 0
            if value != right:
                sys.exit(f'{row.position}: {value} in the table, {right} from the next positions ({rules})')
            row.value[rules] = value
            layered = source(row, rules)[3] == 'layered' and row.group not in ('start', 'first-move')
            row.checked = 'layered, follows' if layered else 'both'
            if value[0] == 'win' and value[1] > 1:
                row.best[rules] = [m for m, q in after[row] if q and need[q] == ('loss', value[1] - 1)]
    # the starting positions that are only searched: no forced win at any depth completed
    for name, bga, book, checked in (
            ('start-64', (results, 'forward_four_pieces.txt'), (work, 'forward_64.out'), 'first'),
            ('start-68', (results, 'opening_turnbound.txt'), (work, 'forward_68.out'), 'first, review')):
        row = next(r for r in rows if r.name == name)
        row.value, row.checked = {'bga': completed(bga, row), 'rulebook': completed(book, row)}, checked

    count_moves(rows, work)
    print_benchmark(rows, work)


def completed(path, row):
    """The depth to which src/wsolve.c showed that neither player can force a win from the empty board."""
    depth = 0
    for ln in lines(*path):
        m = re.match(rf'N={row.n} P={row.p} depth +(\d+) .*: (no|YES) ', ln)
        if m:
            if m[2] == 'YES' or int(m[1]) != depth + 1:
                sys.exit(f'unexpected line in {path}: {ln}')
            depth = int(m[1])
    return 'open', depth


def count_moves(rows, work):
    """Placements, wins at once and next positions of every row: both engines and the third implementation."""
    for rules in RULES:
        for n, p in sorted({(r.n, r.p) for r in rows}):
            group = [r for r in rows if (r.n, r.p) == (n, p)]
            text_in = ''.join(r.position + '\n' for r in group)
            two = subprocess.run([os.path.join(work, 'second'), str(n), str(p), 'moves', rules], input=text_in,
                                 capture_output=True, text=True, check=True).stdout.splitlines()
            one = subprocess.run([os.path.join(work, 'boop_' + rules), str(n), str(p), 'test'],
                                 input=''.join(to_key(r.position, n) + '\n' for r in group),
                                 capture_output=True, text=True, check=True).stdout.splitlines()
            for row, a, b in zip(group, one, two):
                flag, distinct = map(int, a.split()[:2])
                got = counts(row.position, n, p, rules)
                if tuple(map(int, b.split())) != got or (flag, distinct) != (int(got[1] > 0), got[3]):
                    sys.exit(f'move counts differ on {row.position} ({rules}): {a.split()[:2]}, {b}, {got}')
                row.count[rules] = got


def incompatible(a, b):
    """Whether two values cannot both be true. A forced end and a search that found none are at odds only if the
    search looked that far."""
    if 'open' not in (a[0], b[0]):
        return a != b
    return a[0] != b[0] and (a[1] <= b[1] if b[0] == 'open' else b[1] <= a[1])


def print_benchmark(rows, work):
    with open(os.path.join(HERE, '..', 'benchmark', 'header.txt')) as f:
        head = f.read()
    groups = collections.Counter(r.group for r in rows)
    fields = {f'N_{g.replace("-", "_")}': f'{c:,}' for g, c in groups.items()}
    fields['ROWS'] = f'{len(rows):,}'
    fields['DIFFER'] = f'{sum(r.n == 6 and r.p == 8 and incompatible(r.value["bga"], r.value["rulebook"]) for r in rows):,}'
    prints = []
    for kind, variants in (('full', FULL), ('stage', STAGE)):
        for n, p in variants:
            for rules in RULES if kind == 'full' else RULES[:1]:
                size, digest = lines(work, 'tables', f'first_{rules}_{n}{p}_{kind}.sha')[::-1]
                prints.append(f'#   {n}x{n}, {p} pieces, {"final stage" if kind == "stage" else rules:11} {int(size):>10,}  {digest}')
    fields['FINGERPRINTS'] = '\n'.join(prints)
    for name, value in fields.items():
        head = head.replace('{' + name + '}', value)
    if '{' in head:
        sys.exit('header field not filled: ' + head[head.index('{'):][:40])
    sys.stdout.write(head)
    print('\t'.join(['id', 'set', 'n', 'p', 'position', 'placements', 'wins_now', 'bga', 'bga_next', 'bga_best',
                     'rulebook', 'rulebook_next', 'rulebook_best', 'checked', 'note']))
    for r in rows:
        a, b = r.count['bga'], r.count['rulebook']
        if a[:2] != b[:2]:
            sys.exit('placements or wins at once depend on the rules')
        print('\t'.join(map(str, [r.name, r.group, r.n, r.p, r.position, a[0], a[1], show(r.value['bga']), a[2],
                                  ' '.join(r.best['bga']), show(r.value['rulebook']), b[2], ' '.join(r.best['rulebook']),
                                  r.checked, r.note])))


if __name__ == '__main__':
    {'starts54': starts54, 'pick54': pick54, 'lists': make_lists, 'found': found, 'assemble': assemble}[sys.argv[1]](*sys.argv[2:4])
