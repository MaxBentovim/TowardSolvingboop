"""Builds the paper's tables and the numbers it quotes from the raw outputs.

Usage: python3 scripts/make_tables.py RESULTS_DIR OUT_DIR
Writes OUT_DIR/tab_*.tex (table bodies) and OUT_DIR/numbers.tex (one \\newcommand per number that the
text quotes by name), and prints every derived number with its source.
"""
import collections
import math
import os
import re
import statistics as st
import sys

RES, OUT = sys.argv[1], sys.argv[2]
NUM = {}  # macro name -> (text, source)


def path(name):
    return os.path.join(RES, name)


def lines(name):
    with open(path(name)) as f:
        return [ln.rstrip('\n') for ln in f]


def num(name, value, source):
    NUM[name] = (value, source)
    return value


def grp(n):
    """Thousands separators."""
    return f'{n:,}'


def sig(x, digits=2):
    return f'{x:.{digits}f}'


def mag(x):
    """1.4 million style for the text."""
    if x >= 1e6:
        return f'{x / 1e6:.1f} million'
    return grp(int(x))


# ---------------------------------------------------------------- exhaustive solver outputs
def parse_solver(name):
    out, cur = [], None
    for ln in lines(name):
        if ln.startswith('N='):
            cur = dict(x.split('=', 1) for x in ln.split() if '=' in x)
            cur['dtm_win'], cur['dtm_loss'] = {}, {}
            out.append(cur)
        elif ln.startswith('DTM win:'):
            cur['dtm_win'] = {int(a): int(b) for a, b in (t.split(':') for t in ln.split()[2:])}
        elif ln.startswith('DTM loss:'):
            cur['dtm_loss'] = {int(a): int(b) for a, b in (t.split(':') for t in ln.split()[2:])}
    return out


def firstmoves(s):
    m = re.match(r'(\d+)\(w(\d+)/l(\d+)/d(\d+)\)', s)
    return m.group(2), m.group(3), m.group(4)


def value_text(r):
    if r['result'] == 'DRAW':
        return 'draw'
    who = 'first' if r['result'] == 'FIRST' else 'second'
    return f'{who} wins in {r["plies"]}'


def pct(a, b, digits=1):
    return f'{100 * a / b:.{digits}f}'


def wilson(a, n):
    """The 95% Wilson interval of the share a/n, in percent."""
    z, p = 1.959964, a / n
    centre = (p + z * z / (2 * n)) / (1 + z * z / n)
    half = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / (1 + z * z / n)
    return 100 * (centre - half), 100 * (centre + half)


full = parse_solver('exact_full.txt')
rows = []
for r in full:
    pos, draw = int(r['positions']), int(r['draw'])
    w, l, d = firstmoves(r['firstmoves'])
    proof = grp(int(r['proof'])) if r['result'] != 'DRAW' else '--'
    d_pct = pct(draw, pos) if draw else '0'
    rows.append((int(r['N']), int(r['P']), f'${r["N"]}\\times{r["N"]}$ & {r["P"]} & {grp(pos)} & SHARE & {d_pct}\\% & '
                f'{value_text(r)} & {w}/{l}/{d} & {proof}\\\\'))
tab_small_rows = rows                            # Table 1 is written once the candidate counts are read
byNP = {(int(r['N']), int(r['P'])): r for r in full}
num('ExactTimeFiveThree', f'{float(byNP[(5, 3)]["time"]):.0f}', 'exact_full.txt, boop 5 3 time')
num('ExactTimeSixThree', f'{float(byNP[(6, 3)]["time"]):.0f}', 'exact_full.txt, boop 6 3 time')
r63 = byNP[(6, 3)]
eps = int(r63['edges']) / float(r63['time'])
num('EdgeRate', f'{eps:.1e}'.replace('e+0', '\\times10^{').replace('e+', '\\times10^{') + '}',
    'exact_full.txt, boop 6 3 edges/time')

stage = parse_solver('exact_final_stage.txt')
rows, four = [], []
for r in sorted(stage, key=lambda r: (int(r['N']), int(r['P']))):
    pos, draw = int(r['positions']), int(r['draw'])
    w, l, d = firstmoves(r['firstmoves'])
    if r['N'] == '4':
        four.append(100 * draw / pos)
    share = 100 * draw / pos
    dtxt = '0' if draw == 0 else f'{share:.3f}' if share < 0.1 else f'{share:.2f}' if share < 1 else f'{share:.1f}'
    val = value_text(r).replace('first wins', 'win').replace('second wins', 'loss')
    rows.append(f'${r["N"]}\\times{r["N"]}$ & {r["P"]} & {grp(pos)} & {dtxt}\\% & {val} & {w}/{l}/{d}\\\\')
with open(os.path.join(OUT, 'tab_stage.tex'), 'w') as f:
    f.write('\n'.join(rows) + '\n')
num('FourDrawMin', f'{min(four):.1f}', 'exact_final_stage.txt, 4x4 draw shares')
num('FourDrawMax', f'{max(four):.1f}', 'exact_final_stage.txt, 4x4 draw shares')
sbyNP = {(int(r['N']), int(r['P'])): r for r in stage}


def unsettled_share(r, horizon):
    """Share of positions that are draws or need more than `horizon` plies (wins at odd, losses at
    even distances; a search to `horizon` plies finds wins up to horizon and losses up to horizon-1)."""
    pos = int(r['positions'])
    far = int(r['draw'])
    far += sum(c for d, c in r['dtm_win'].items() if d > horizon)
    far += sum(c for d, c in r['dtm_loss'].items() if d > horizon - 1)
    return 100 * far / pos


# ---------------------------------------------------------------- forward search outputs (wsolve)
def parse_wsolve(name):
    runs, cur = [], None
    for ln in lines(name):
        m = re.match(r'N=(\d+) P=(\d+) depth +(\d+) \((first|second) win\?\): (no|YES)  nodes (\d+) '
                     r'\(\+(\d+)\)  ([\d.]+)s', ln)
        if m:
            key = (int(m.group(1)), int(m.group(2)))
            if cur is None or cur['key'] != key:
                cur = {'key': key, 'depths': {}}
                runs.append(cur)
            cur['depths'][int(m.group(3))] = dict(found=m.group(5) == 'YES', cum=int(m.group(6)),
                                                  inc=int(m.group(7)), t=float(m.group(8)))
        m = re.match(r'RESULT N=(\d+) P=(\d+) (\w+) plies=(\d+) nodes=(\d+) ttstores=\d+ time=([\d.]+)', ln)
        if m and cur is not None:
            cur['result'] = dict(verdict=m.group(3), plies=int(m.group(4)), nodes=int(m.group(5)),
                                 t=float(m.group(6)))
    return runs


small = {r['key']: r for r in parse_wsolve('forward_small.txt')}
small_tb = {r['key']: r for r in parse_wsolve('forward_small_turnbound.txt')}
for (n, p), tag in (((5, 3), 'FiveThree'), ((6, 3), 'SixThree')):
    res = small_tb[(n, p)]['result']
    assert res['plies'] == small[(n, p)]['result']['plies']
    num(f'FwdBoundNodes{tag}', grp(res['nodes']), f'forward_small_turnbound.txt, boop {n} {p}')
for (n, p), tag in (((4, 3), 'FourThree'), ((4, 4), 'FourFour')):
    ds = small_tb[(n, p)]['depths']
    assert not any(v['found'] for v in ds.values())
    num(f'FwdBoundDepth{tag}', str(max(ds)), f'forward_small_turnbound.txt, boop {n} {p}, deepest depth')
for (n, p), tag in (((5, 3), 'FiveThree'), ((6, 3), 'SixThree')):
    res = small[(n, p)]['result']
    num(f'FwdNodes{tag}', f'{res["nodes"] / 1e6:.1f} million', f'forward_small.txt, boop {n} {p}')
    num(f'FwdTime{tag}', f'{res["t"]:.1f}', f'forward_small.txt, boop {n} {p}')
    num(f'FwdPlies{tag}', str(res['plies']), f'forward_small.txt, boop {n} {p}')



def four_stats(name):
    """Per variant: deepest odd and even depth without a forced win, and the unfinished depth if any."""
    out = {}
    for r in parse_wsolve(name):
        ds = r['depths']
        assert not any(v['found'] for v in ds.values())
        last = max(ds)
        assert sorted(ds) == list(range(1, last + 1))
        out[r['key']] = dict(odd=max(d for d in ds if d % 2), even=max(d for d in ds if d % 2 == 0),
                             cum=ds[last]['cum'], t=ds[last]['t'], ds=ds, stop=None)
    for ln in lines(name):
        m = re.match(r'N=(\d+) P=(\d+) depth (\d+): timed out \(nodes (\d+), (\d+)s\)', ln)
        if m:
            out[(int(m.group(1)), int(m.group(2)))]['stop'] = (int(m.group(3)), int(m.group(4)), int(m.group(5)))
    return out


plain4, bound4 = four_stats('forward_four_pieces.txt'), four_stats('forward_four_pieces_turnbound.txt')
for (n, p), tag in (((5, 4), 'FiveFour'), ((6, 4), 'SixFour')):
    a, b = plain4[(n, p)], bound4.get((n, p))
    best = b if b and (b['odd'], b['even']) >= (a['odd'], a['even']) else a
    src = 'forward_four_pieces_turnbound.txt' if best is b else 'forward_four_pieces.txt'
    num(f'{tag}Odd', str(best['odd']), f'{src}, boop {n} {p}, deepest odd depth without a win')
    num(f'{tag}Even', str(best['even']), f'{src}, boop {n} {p}, deepest even depth')
    num(f'{tag}Nodes', mag(best['cum']), f'{src}, boop {n} {p}, all iterations')
    t = best['t']
    num(f'{tag}Time', f'{t:.0f} seconds' if t < 120 else f'{t / 60:.0f} minutes', f'{src}, boop {n} {p}')
    num(f'{tag}Bounded', 'with' if best is b else 'without', f'{src}: whether the deeper result used the bound')
    if best['stop']:
        d_, nn, secs = best['stop']
        num(f'{tag}StopDepth', str(d_), f'{src}, boop {n} {p}, unfinished depth')
        num(f'{tag}StopNodes', mag(nn), 'same')
        num(f'{tag}StopMin', f'{secs / 60:.0f}', 'same, minutes')
    if b:
        common = [d for d in (19, 17, 15, 13) if d in a["ds"] and d in b["ds"]]
        d_ = common[0]
        num(f'{tag}SaveDepth', str(d_), 'deepest odd depth both four-piece searches completed')
        num(f'{tag}Save', f'{a["ds"][d_]["inc"] / b["ds"][d_]["inc"]:.1f}', 'unbounded / bounded nodes at that depth')

# ---------------------------------------------------------------- greedy self-play
rows = []
for ln in lines('greedy.txt'):
    m = re.match(r'N=(\d+) P=(\d+) games=(\d+) noise=[\d.]+: avg legal placements/turn ([\d.]+), '
                 r'games decided (\d+).*avg length of decided games ([\d.]+) plies', ln)
    if m:
        cur = list(m.groups())
        continue
    m = re.match(r'\s+per game \(all games\): lines removed ([\d.]+), all-pieces-on-bed kitten graduations ([\d.]+)', ln)
    if m:
        n, p, games, plc, dec, length = cur
        rows.append(f'${n}\\times{n}$ & {p} & {plc} & {length} & {m.group(1)} & {m.group(2)}\\\\')
        if (n, p) == ('6', '8'):
            num('GreedyPlacements', plc, 'greedy.txt, 6x6 P=8 placements per turn')
        if (n, p) == ('4', '4'):
            num('GreedyFourFourDecided', grp(int(dec)), 'greedy.txt, 4x4 P=4 decided games')
            num('GreedyFourFourCapped', str(int(games) - int(dec)), 'greedy.txt, 4x4 P=4 games at the cap')
with open(os.path.join(OUT, 'tab_greedy.tex'), 'w') as f:
    f.write('\n'.join(rows) + '\n')

# ---------------------------------------------------------------- final-stage samples
def samples(name):
    return [ln.split() for ln in lines(name) if ln.strip()]


uni = samples('final_stage_uniform_6x6.txt')
num('UniformN', str(len(uni)), 'final_stage_uniform_6x6.txt')
assert all(s[2] in ('WIN', 'LOSS') for s in uni)
num('UniformImmediate', str(sum(1 for s in uni if s[2] == 'WIN' and s[3] == '1')),
    'final_stage_uniform_6x6.txt, wins in 1')
num('UniformMaxDepth', str(max(int(s[3]) for s in uni)), 'final_stage_uniform_6x6.txt')

strata = collections.defaultdict(list)
for s in samples('final_stage_strata_6x6.txt'):
    t = int(s[0]) + int(s[1])
    strata['0--1' if t <= 1 else str(t)].append(s)
rows = []
for k in ['0--1'] + [str(t) for t in range(2, 15)]:
    ss = strata[k]
    w = sum(1 for s in ss if s[2] == 'WIN')
    lo = sum(1 for s in ss if s[2] == 'LOSS')
    op = [int(s[4]) for s in ss if s[2] not in ('WIN', 'LOSS')]
    if op:
        md = st.median(op)
        mtxt = f'{md:g}' + (f' ({min(op)}--{max(op)})' if min(op) != max(op) else '')
    else:
        mtxt = '--'
    rows.append(f'{k} & {len(ss)} & {w} & {lo} & {len(op)} & {mtxt}\\\\')
with open(os.path.join(OUT, 'tab_strata.tex'), 'w') as f:
    f.write('\n'.join(rows) + '\n')
allstrata = [s for ss in strata.values() for s in ss]
hi = [s for s in allstrata if int(s[0]) + int(s[1]) >= 8]
lo5 = [s for s in allstrata if int(s[0]) + int(s[1]) <= 5]
num('StrataHighN', str(len(hi)), 'final_stage_strata_6x6.txt, 8+ cats on board')
num('StrataHighSettled', str(sum(1 for s in hi if s[2] in ('WIN', 'LOSS'))), 'same')
num('StrataLowN', str(len(lo5)), 'final_stage_strata_6x6.txt, 0-5 cats on board')
num('StrataLowSettled', str(sum(1 for s in lo5 if s[2] in ('WIN', 'LOSS'))), 'same')
lo_open = [int(s[4]) for s in lo5 if s[2] not in ('WIN', 'LOSS')]
num('StrataLowDepthMin', str(min(lo_open)), 'same, depth searched in full')
num('StrataLowDepthMax', str(max(lo_open)), 'same, depth searched in full')
num('StrataTotal', str(len(allstrata)), 'final_stage_strata_6x6.txt')

for cats, tag in ((4, 'Four'), (5, 'Five')):
    ss = samples(f'final_stage_uniform_5x5_{cats}cats.txt')
    op = sum(1 for s in ss if s[2] not in ('WIN', 'LOSS'))
    num(f'Samp{tag}Open', f'{100 * op / len(ss):.1f}', f'final_stage_uniform_5x5_{cats}cats.txt')
    num(f'Samp{tag}N', str(len(ss)), 'same')
    num(f'Samp{tag}Exp', f'{unsettled_share(sbyNP[(5, cats)], 15):.1f}',
        'exact_final_stage.txt, draws or distance > 15 plies')

# ---------------------------------------------------------------- bot ladder
self_runs, matches = collections.defaultdict(list), {}
for ln in lines('ladder.txt'):
    m = re.match(r'selfplay depth=(\d+) games=(\d+): first (\d+), second (\d+), loops (\d+), unfinished (\d+); '
                 r'first-player share of decided [\d.]+%; avg length ([\d.]+) plies', ln)
    if m:
        d, g, a, b, lp, un, length = m.groups()
        self_runs[int(d)].append((int(g), int(a), int(b), int(lp), int(un), float(length)))
        continue
    m = re.match(r'match depth (\d) vs depth (\d), (\d+) games: (\d+)-(\d+) \(others (\d+)\)', ln)
    if m:
        matches[(int(m.group(1)), int(m.group(2)))] = (int(m.group(4)), int(m.group(5)), int(m.group(6)))
# the depth-2 run of 1,500 games is the loop study (seed 77), not part of the ladder
loop_run = [r for r in self_runs[2] if r[0] == 1500]
self_runs[2] = [r for r in self_runs[2] if r[0] != 1500]
rows, shares, loopshare = [], [], {}
for d in (1, 2, 3, 4):
    rs = self_runs[d]
    g = sum(r[0] for r in rs)
    a = sum(r[1] for r in rs)
    b = sum(r[2] for r in rs)
    lp = sum(r[3] for r in rs)
    dec = a + b
    length = sum((r[1] + r[2]) * r[5] for r in rs) / dec
    share = 100 * a / dec
    z = (a - dec / 2) / math.sqrt(dec / 4)
    shares.append(share)
    loopshare[d] = 100 * lp / g
    lo_w, hi_w = wilson(a, dec)
    rows.append(f'{d} & {grp(g)} & {grp(a)} & {grp(b)} & {lp} & {share:.1f}\\% & {lo_w:.1f}--{hi_w:.1f}\\% & {length:.1f}\\\\')
    num('Wilson' + ['One', 'Two', 'Three', 'Four'][d - 1], f'{lo_w:.1f}\\%--{hi_w:.1f}\\%', 'ladder.txt, 95% Wilson interval')
    num('LadderZ' + ['One', 'Two', 'Three', 'Four'][d - 1], f'{abs(z):.2f}', 'ladder.txt')
with open(os.path.join(OUT, 'tab_ladder.tex'), 'w') as f:
    f.write('\n'.join(rows) + '\n')
num('ShareMin', f'{min(shares):.1f}', 'ladder.txt')
num('ShareMax', f'{max(shares):.1f}', 'ladder.txt')
# the larger samples, with the line first (bga) and with the choice of the printed rules (rulebook)
# seats_omitted.txt has the four seeds that version 1.5 had left out, played for version 1.6
seats = collections.defaultdict(lambda: [0, 0, 0, 0])
for ln in lines('rules/seats.txt') + lines('rules/seats_omitted.txt'):
    if not ln.startswith('#'):
        rules, d, seed, *counts = ln.split()
        g, a, b, lp = map(int, counts)
        assert g == a + b + lp
        seats[rules, int(d)] = [x + y for x, y in zip(seats[rules, int(d)], (g, a, b, lp))]
rows = []
for rules, title, tag in (('bga', 'Larger samples, with the line first', 'Line'), ('rulebook', 'Larger samples, with the choice of the printed rules', 'Choice')):
    rows.append(f'\\midrule\n\\multicolumn{{8}}{{l}}{{\\emph{{{title}}}}}\\\\')
    for d, dtag in ((2, 'Two'), (3, 'Three')):
        g, a, b, lp = seats[rules, d]
        lo_w, hi_w = wilson(a, a + b)
        loopshare[rules, d] = 100 * lp / g
        rows.append(f'{d} & {grp(g)} & {grp(a)} & {grp(b)} & {grp(lp)} & {pct(a, a + b)}\\% & {lo_w:.1f}--{hi_w:.1f}\\% & --\\\\')
        num(f'Seat{tag}{dtag}', pct(a, a + b), f'rules/seats.txt and seats_omitted.txt, {rules}, depth {d}: first player\'s share of decided games')
        num(f'SeatGames{dtag}', grp(g), f'same files, games at depth {d} under each rule set')
        num(f'SeatDecided{tag}{dtag}', grp(a + b), 'same, decided games')
        assert (lo_w > 50) == (rules == 'bga' or d == 3), 'the text says which intervals leave out one half'
assert all(seats['bga', d][0] == seats['rulebook', d][0] for d in (2, 3))
with open(os.path.join(OUT, 'tab_seats.tex'), 'w') as f:
    f.write('\n'.join(rows) + '\n')
for d, dtag in ((2, 'Two'), (3, 'Three')):
    (_, a1, b1, _), (_, a2, b2, _) = seats['bga', d], seats['rulebook', d]
    p1, p2 = a1 / (a1 + b1), a2 / (a2 + b2)
    se = math.sqrt(p1 * (1 - p1) / (a1 + b1) + p2 * (1 - p2) / (a2 + b2))
    num(f'SeatGap{dtag}', f'{100 * abs(p2 - p1):.1f}', f'rules/seats.txt, depth {d}: difference of the shares, points')
    num(f'SeatGap{dtag}Err', f'{100 * se:.1f}', 'its standard error')
# the depth-3 games played after their number was fixed (seeds above 222), and the seeds that had been left out
def share(name, test):
    """{rules: [games, first wins, second wins]} at depth 3, over the seeds that pass the test"""
    out = {'bga': [0, 0, 0], 'rulebook': [0, 0, 0]}
    for ln in lines(name):
        if not ln.startswith('#'):
            rules, d, seed, *counts = ln.split()
            if d == '3' and test(int(seed)):
                out[rules] = [x + int(y) for x, y in zip(out[rules], counts)]
    assert out['bga'][0] == out['rulebook'][0]
    return out


def gap(x):
    """The first player's share with the choice less that with the line first, in points, and its standard error."""
    p1, p2 = (x[r][1] / (x[r][1] + x[r][2]) for r in ('bga', 'rulebook'))
    return 100 * (p2 - p1), 100 * math.sqrt(sum(p * (1 - p) / (x[r][1] + x[r][2]) for p, r in ((p1, 'bga'), (p2, 'rulebook'))))


def paired(test):
    """The same gap over the seeds that pass the test, with the standard error from the spread between batches of equal seed."""
    batches = collections.defaultdict(dict)
    for ln in lines('rules/seats.txt'):
        if not ln.startswith('#'):
            rules, d, seed, _, a, b, _ = ln.split()
            if d == '3' and test(int(seed)):
                batches[seed][rules] = int(a), int(a) + int(b)
    total = {r: [sum(x[r][i] for x in batches.values()) for i in (0, 1)] for r in ('bga', 'rulebook')}
    part = {r: [len(batches) * (x[r][0] - total[r][0] / total[r][1] * x[r][1]) / total[r][1] for x in batches.values()] for r in total}
    diffs = [y - x for x, y in zip(part['bga'], part['rulebook'])]
    return (100 * (total['rulebook'][0] / total['rulebook'][1] - total['bga'][0] / total['bga'][1]),
            100 * math.sqrt(sum(x * x for x in diffs) / (len(diffs) - 1) / len(diffs)), len(diffs))


archive = share('rules/seats.txt', lambda seed: True)
later = share('rules/seats.txt', lambda seed: seed > 222)
omitted = share('rules/seats_omitted.txt', lambda seed: True)
diff, se = gap(later)
num('SeatFirstGames', grp(archive['bga'][0] - later['bga'][0]), 'rules/seats.txt, depth-3 games under each rule set before their number was fixed')
num('SeatLaterGames', grp(later['bga'][0]), 'rules/seats.txt, those after (seeds above 222)')
num('SeatLaterGap', f'{diff:.1f}', 'same, difference of the shares, points')
num('SeatLaterLow', f'{diff - 1.959964 * se:.1f}', 'same, lower end of the nominal 95 per cent interval')
num('SeatLaterHigh', f'{diff + 1.959964 * se:.1f}', 'same, upper end')
diff, se, batches = paired(lambda seed: seed > 222)
assert batches == 30    # Student's t with 29 degrees of freedom: 2.04523
num('SeatPairedLow', f'{diff - 2.04523 * se:.1f}', 'same, batches paired by seed, lower end of the 95 per cent interval')
num('SeatPairedHigh', f'{diff + 2.04523 * se:.1f}', 'same, upper end')
num('SeatOldGap', f'{gap(archive)[0]:.1f}', 'rules/seats.txt alone: the difference that version 1.5 gave')
num('SeatOmitGames', grp(omitted['bga'][0]), 'rules/seats_omitted.txt, games under each rule set')
num('SeatOmitLine', pct(omitted['bga'][1], sum(omitted['bga'][1:])), 'same, the first share with the line first')
num('SeatOmitChoice', pct(omitted['rulebook'][1], sum(omitted['rulebook'][1:])), 'same, with the choice')
num('SeatHalfLoops', f'{max(abs(100 * a / (a + b) - 100 * (a + lp / 2) / g) for g, a, b, lp in seats.values()):.1f}',
    'both files, the most that a share changes if a loop counts as half a win, points')
num('SeatGamesReplayed', grp(sum(int(ln.split()[3]) for ln in lines('rules/seats.txt') if not ln.startswith('#'))), 'rules/seats.txt, all games')
num('LoopShareOne', f'{loopshare[1]:.1f}', 'ladder.txt')
num('LoopShareMin', f'{min(v for d, v in loopshare.items() if d != 1):.1f}', 'ladder.txt and rules/seats.txt, depths 2-4')
num('LoopShareMax', f'{max(v for d, v in loopshare.items() if d != 1):.1f}', 'ladder.txt and rules/seats.txt, depths 2-4')
for (a, b), tag in (((2, 1), 'TwoOne'), ((3, 2), 'ThreeTwo'), ((4, 3), 'FourThree')):
    w, l_, o = matches[(a, b)]
    num(f'Match{tag}', f'{w}--{l_}', 'ladder.txt')
num('LoopRunGames', grp(loop_run[0][0]), 'ladder.txt, loop study')
num('LoopRunLoops', str(loop_run[0][3]), 'ladder.txt, loop study')

# ---------------------------------------------------------------- loops
recs = []
for ln in lines('loops.txt'):
    m = re.match(r'LOOP ply (\d+) moverCats (\d+) oppCats (\d+) moverOn (\d+) oppOn (\d+) key (\w+)', ln)
    if m:
        recs.append(tuple(int(x) for x in m.groups()[:5]))
assert len(recs) == loop_run[0][3]
num('LoopsN', str(len(recs)), 'loops.txt')
low = sum(1 for r in recs if min(r[1], r[2]) <= 3)
num('LoopsLowCats', str(low), 'loops.txt, trailing player at most 3 cats')
num('LoopsLowCatsPct', f'{100 * low / len(recs):.0f}', 'loops.txt')
num('LoopsNoCats', str(sum(1 for r in recs if r[1] == 0 and r[2] == 0)), 'loops.txt')
assert not any(r[1] == 8 or r[2] == 8 for r in recs)
plies = sorted(r[0] for r in recs)
num('LoopsMedianPly', f'{st.median(plies):g}', 'loops.txt')
num('LoopsMinPly', str(plies[0]), 'loops.txt')
num('LoopsMaxPly', str(plies[-1]), 'loops.txt')

keys = [ln.split()[0] for ln in lines('loop_positions.txt') if ln.strip()]
quick = {}
for ln in lines('loop_positions_quick.txt'):
    p = ln.split()
    quick.setdefault(p[0], (p[1], int(p[2]), int(p[3])))
deep = {}
for ln in lines('loop_positions_deep.txt'):
    p = ln.split()
    deep.setdefault(p[0], (p[1], int(p[2]), int(p[3])))
dist = sorted(set(keys))
num('LoopPosRecords', str(len(keys)), 'loop_positions.txt')
num('LoopPosDistinct', str(len(dist)), 'loop_positions.txt')
qwin = sum(1 for k in dist if quick[k][0] == 'WIN')
qloss = sum(1 for k in dist if quick[k][0] == 'LOSS')
num('LoopQuickWin', str(qwin), 'loop_positions_quick.txt')
num('LoopQuickLoss', str(qloss), 'loop_positions_quick.txt')
rest = [k for k in dist if quick[k][0] not in ('WIN', 'LOSS')]
dwin = [k for k in rest if deep[k][0] == 'WIN']
num('LoopDeepWin', str(len(dwin)), 'loop_positions_deep.txt')
num('LoopDeepWinDepth', '/'.join(sorted({str(deep[k][1]) for k in dwin})), 'loop_positions_deep.txt')
openk = [k for k in rest if deep[k][0] not in ('WIN', 'LOSS')]
od = [deep[k][2] for k in openk]
num('LoopOpen', str(len(openk)), 'loop_positions_deep.txt')
num('LoopOpenDepthMin', str(min(od)), 'same')
num('LoopOpenDepthMax', str(max(od)), 'same')
num('LoopOpenDepthMedian', f'{st.median(od):g}', 'same')

# ---------------------------------------------------------------- game records and backward search
games, res = collections.defaultdict(dict), {}
for ln in lines('game_records_depth3.txt'):
    p = ln.split()
    if p[0] == 'G':
        res[int(p[1])] = (int(p[2]), int(p[3]))
        continue
    g, r, k = int(p[0]), int(p[1]), int(p[2], 16)
    games[g][r] = ((k >> 108) & 15, (k >> 112) & 15)
num('RecGames', str(len(games)), 'game_records_depth3.txt')
num('RecFinalStage', str(sum(1 for d in games.values() if any(a == 8 and b == 8 for a, b in d.values()))),
    'game_records_depth3.txt')
endc = [d[1] for d in games.values()]
num('RecWinnerCats', f'{st.median(a for a, b in endc):g}', 'game_records_depth3.txt')
num('RecLoserCats', f'{st.median(b for a, b in endc):g}', 'game_records_depth3.txt')
num('RecBothSix', str(sum(1 for a, b in endc if min(a, b) >= 6)), 'game_records_depth3.txt')
num('RecMedianLength', f'{st.median(L for _, L in res.values()):g}', 'game_records_depth3.txt')
first6 = []
for g, d in games.items():
    L = res[g][1]
    pl = sorted(L - r for r, (a, b) in d.items() if min(a, b) >= 6)
    if pl:
        first6.append(pl[0])
num('RecSixGames', str(len(first6)), 'game_records_depth3.txt')
num('RecSixPly', f'{st.median(first6):g}', 'game_records_depth3.txt')

bw = collections.defaultdict(list)
for ln in lines('backward.txt'):
    p = ln.split()
    if len(p) == 8:
        bw[int(p[0])].append((int(p[1]), p[2], int(p[3]), int(p[4]), int(p[5])))
onset = []
for g, rows_ in bw.items():
    k = 0
    for r, s, D, dl, nodes in sorted(rows_):
        if s == 'PROVED' and r == k + 1:
            k = r
        elif r == k + 1:
            break
    onset.append(k)
num('BackGames', str(len(bw)), 'backward.txt')
fails = [st_ for rows_ in bw.values() for r, st_, D, dl, nodes in rows_ if st_ != 'PROVED']
num('BackFailN', str(len(fails)), 'backward.txt, positions not proved')
num('BackFailBudget', str(sum(1 for x in fails if x == 'BUDGET')), 'same, stopped by the time or node limit')
far_proved = [max(r for r, st_, D, dl, nodes in rows_ if st_ == 'PROVED') for rows_ in bw.values()]
num('BackFarMin', str(min(far_proved)), 'backward.txt, furthest proved position per game')
num('BackFarMax', str(max(far_proved)), 'same')
num('BackFarMedian', f'{st.median(far_proved):g}', 'same')
num('BackOnsetMin', str(min(onset)), 'backward.txt')
num('BackOnsetMax', str(max(onset)), 'backward.txt')
num('BackOnsetMedian', f'{st.median(onset):g}', 'backward.txt')
unproved = [dl for rows_ in bw.values() for r, s, D, dl, nodes in rows_ if s != 'PROVED']
num('BackUnprovedDepth', f'{st.median(unproved):g}', 'backward.txt')
byD = collections.defaultdict(list)
for rows_ in bw.values():
    for r, s, D, dl, nodes in rows_:
        if s == 'PROVED':
            byD[D].append(nodes)
for D, tag in ((7, 'Seven'), (9, 'Nine'), (10, 'Ten')):
    num(f'Proof{tag}', grp(int(st.median(byD[D]))), f'backward.txt, median nodes of proofs of depth {D}')

# ---------------------------------------------------------------- short forced wins in the game records
scan = [ln.split() for ln in lines('missed_wins_scan.txt') if ln.strip()]
num('ScanPositions', grp(len(scan)), 'missed_wins_scan.txt')
num('ScanGames', str(len({int(x[0]) for x in scan})), 'missed_wins_scan.txt')
won_at, lost_at = collections.defaultdict(list), collections.defaultdict(list)
for gid, r, key, status, D, dl, nodes, secs in scan:
    if status not in ('WIN', 'LOSS'):
        continue
    gid, r = int(gid), int(r)
    winner_moves = r % 2 == 1                      # the eventual winner makes the last ply
    (won_at if (status == 'WIN') == winner_moves else lost_at)[gid].append(r)
far_short = {g: max(v) for g, v in won_at.items()}
early = [(g, r) for g, v in won_at.items() for r in v if r > 12]
num('MissedPositions', str(len(early)), 'missed_wins_scan.txt, eventual winner, more than 12 plies left')
num('MissedGames', str(len({g for g, r in early})), 'same')
gfar = max(far_short, key=far_short.get)
num('MissedFar', str(far_short[gfar]), 'missed_wins_scan.txt, furthest short win for the eventual winner')
num('MissedFarGame', str(gfar), 'same')
num('MissedFarLength', str(res[gfar][1]), 'game_records_depth3.txt, length of that game')
num('MissedFarPly', str(res[gfar][1] - far_short[gfar]), 'plies played before that position')
loser = [(g, r) for g, v in lost_at.items() for r in v]
num('LoserPositions', str(len(loser)), 'missed_wins_scan.txt, eventual loser had a forced win')
num('LoserGames', str(len({g for g, r in loser})), 'same')
gl = max({g for g, r in loser}, key=lambda g: len(lost_at[g]))
run = sorted(lost_at[gl])
assert all(b - a == 2 for a, b in zip(run, run[1:])), 'the loser\'s wins in that game are not on consecutive turns'
num('LoserMostGame', str(gl), 'same, game with the most')
num('LoserMostCount', str(len(lost_at[gl])), 'same')
num('LoserMostFirst', str(max(lost_at[gl])), 'same, plies left at the first')

# missed wins in five: the move played gave up the win (scripts/missed_after.py), and the positions
# after those moves searched to eight plies (after_missed_wins.txt)
dist5 = collections.Counter((x[3], int(x[4])) for x in scan if x[3] in ('WIN', 'LOSS'))
for d_ in (1, 2, 3, 4):
    assert dist5[('WIN' if d_ % 2 else 'LOSS', d_)] == len(res), 'every game ends with its final run 5, 4, 3, 2, 1'
after = [ln.split() for ln in lines('after_missed_wins.txt') if ln.strip()]
num('MissedChances', str(len(after)), 'after_missed_wins.txt, missed wins in five')
assert dist5[('WIN', 5)] == len(res) + len(after)
chance_games = {int(x[0]) for x in after}
num('MissedChanceGames', str(len(chance_games)), 'same, games')
num('MissedChanceShare', f'{100 * len(chance_games) / len(res):.1f}', 'same, share of decided games')
# the move was made at plies left r + 1; the eventual winner moves when that is odd
by_winner = [x for x in after if (int(x[1]) + 1) % 2 == 1]
by_loser = [x for x in after if (int(x[1]) + 1) % 2 == 0]
num('MissedWinnerN', str(len(by_winner)), 'same, missed by the eventual winner')
num('MissedWinnerGames', str(len({x[0] for x in by_winner})), 'same, games')
num('MissedLoserN', str(len(by_loser)), 'same, missed by the eventual loser')
num('MissedLoserGames', str(len({x[0] for x in by_loser})), 'same, games')
outcome = collections.Counter((x[3], int(x[4])) for x in after)
assert sum(outcome.values()) == len(after) and not any(x[3] == 'BUDGET' for x in after)
num('AfterSix', str(outcome[('LOSS', 6)]), 'after_missed_wins.txt, the missing player still wins, six more plies')
num('AfterEight', str(outcome[('LOSS', 8)]), 'same, eight more plies')
num('AfterKept', str(outcome[('LOSS', 6)] + outcome[('LOSS', 8)]), 'same, kept a forced win')
num('AfterReversed', str(sum(v for (st_, d_), v in outcome.items() if st_ == 'WIN')), 'same, opponent now wins')
num('AfterOpen', str(outcome[('OPEN', 0)]), 'same, open through eight plies')
assert outcome[('LOSS', 6)] + outcome[('LOSS', 8)] + outcome[('WIN', 7)] + outcome[('OPEN', 0)] == len(after)

# the positions still open after eight plies, searched to ten (after_missed_wins_10.txt)
ten = [ln.split() for ln in lines('after_missed_wins_10.txt') if ln.strip()]
open8 = [x for x in after if x[3] == 'OPEN']
assert sorted(x[:3] for x in ten) == sorted(x[:3] for x in open8), 'the ten-ply file covers the open positions'
assert all(x[3] in ('WIN', 'LOSS') or (x[3] == 'OPEN' and int(x[5]) >= 10) for x in ten), 'every position done to ten'
t_wins = sum(1 for x in ten if x[3] == 'LOSS')
t_rev = sum(1 for x in ten if x[3] == 'WIN')
num('TenSettled', ['zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight'][t_wins + t_rev], 'after_missed_wins_10.txt')
num('TenWins', ['zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven'][t_wins], 'same, the missing player still wins')
assert t_rev == 1
num('TenKept', str(outcome[('LOSS', 6)] + outcome[('LOSS', 8)] + t_wins), 'after both follow-ups, kept a forced win')
num('TenReversed', ['zero', 'one', 'two', 'three'][sum(v for (st_, d_), v in outcome.items() if st_ == 'WIN') + t_rev], 'same, reversals')
num('TenOpen', str(sum(1 for x in ten if x[3] == 'OPEN')), 'same, open at ten plies')

# move ordering: the defender's history scores changed before the iteration at depth 14
oh = [int(m.group(1)) for m in (re.search(r'\(\+(\d+)\)', ln) for ln in lines('ordering_history.txt')) if m]
num('OrderBase', grp(oh[0]), 'ordering_history.txt, history unchanged, nodes of the depth-14 iteration')
num('OrderClear', grp(oh[1]), 'same, defender history cleared')
num('OrderSwap', grp(oh[2]), 'same, two pairs of defender kitten scores exchanged')
num('OrderRatio', f'{oh[2] / oh[0]:.1f}', 'same, ratio')

# ---------------------------------------------------------------- opening searches
ab = parse_wsolve('opening_alphabeta.txt')[0]['depths']


def parse_ws2(name):
    out, cut = {}, {}
    cur = None
    for ln in lines(name):
        m = re.match(r'depth +(\d+) \((first|second) win\?\): (no|YES)  nodes (\d+)  ([\d.]+)s', ln)
        if m:
            cur = int(m.group(1))
            out[cur] = int(m.group(4))
            assert m.group(3) == 'no'
            continue
        m = re.match(r'\s+defender refutation cutoffs: (\d+), first move ([\d.]+)%', ln)
        if m and cur is not None:
            cut[cur] = (int(m.group(1)), float(m.group(2)))
    return out, cut


ref, refcut = parse_ws2('opening_refined.txt')
rnd, rndcut = parse_ws2('opening_random_order.txt')
dfpn, dfpn_to = {}, {}
for ln in lines('opening_dfpn.txt'):
    m = re.match(r'N=6 P=8 depth +(\d+) \(\w+ win\?\): no  nodes (\d+)  stored \d+  ([\d.]+)s', ln)
    if m:
        dfpn[int(m.group(1))] = int(m.group(2))
    m = re.match(r'N=6 P=8 depth (\d+) \(\w+ win\?\): timed out, nodes (\d+), ([\d.]+)s', ln)
    if m:
        dfpn_to[int(m.group(1))] = (int(m.group(2)), float(m.group(3)))
tbr = parse_wsolve('opening_turnbound.txt')[0]
tb = tbr['depths']
assert not any(v['found'] for v in tb.values())
dmax_all = max(max(ab), max(ref), max(tb))
rows = []
for d in range(1, dmax_all + 1):
    def cell(dct, dd):
        return grp(dct[dd]) if dd in dct else '--'
    dcell = cell(dfpn, d) if d in dfpn else (f'$>${grp(dfpn_to[d][0])}' if d in dfpn_to else '--')
    rows.append(f'{d} & {grp(ab[d]["inc"]) if d in ab else "--"} & {grp(tb[d]["inc"]) if d in tb else "--"} & '
                f'{cell(ref, d)} & {cell(rnd, d)} & {dcell}\\\\')
with open(os.path.join(OUT, 'tab_opening.tex'), 'w') as f:
    f.write('\n'.join(rows) + '\n')
num('DeepestNoWin', str(max(max(ref), max(tb))), 'opening_refined.txt, opening_turnbound.txt')
num('DeepestNoWinRefined', str(max(ref)), 'opening_refined.txt')
g = (ab[15]['inc'] / ab[9]['inc']) ** (1 / 6)
num('GrowthProto', sig(g), 'opening_alphabeta.txt, depth 9 to 15')
num('GrowthProtoEven', sig((ab[14]['inc'] / ab[8]['inc']) ** (1 / 6)), 'opening_alphabeta.txt, depth 8 to 14')
num('GrowthSharp', sig((ref[15] / ref[9]) ** (1 / 6)), 'opening_refined.txt, depth 9 to 15')
num('GrowthSharpEven', sig((ref[14] / ref[8]) ** (1 / 6)), 'opening_refined.txt, depth 8 to 14')
num('GrowthRand', sig((rnd[11] / rnd[9]) ** (1 / 2)), 'opening_random_order.txt, depth 9 to 11')
num('GrowthDfpnOdd', sig((dfpn[9] / dfpn[7]) ** (1 / 2), 1), 'opening_dfpn.txt, depth 7 to 9')
num('GrowthDfpnEven', sig((dfpn[10] / dfpn[8]) ** (1 / 2), 1), 'opening_dfpn.txt, depth 8 to 10')
num('RefuteFirst', f'{min(v[1] for d, v in refcut.items() if v[0] > 0):.1f}', 'opening_refined.txt')
num('RefuteFirstRand', f'{min(v[1] for d, v in rndcut.items() if v[0] > 0):.1f}', 'opening_random_order.txt')
num('RefuteFirstBoth', f'{min(min(v[1] for d, v in refcut.items() if v[0] > 0), min(v[1] for d, v in rndcut.items() if v[0] > 0)):.1f}',
    'opening_refined.txt and opening_random_order.txt, least share of cutoffs by the first move')
num('ProtoFifteen', mag(ab[15]['inc']), 'opening_alphabeta.txt, depth 15 iteration')
num('SharpFifteen', mag(ref[15]), 'opening_refined.txt, depth 15')
rate = ab[15]['inc'] / (ab[15]['t'] - ab[14]['t'])
num('NodeRate', f'{rate:.1e}'.replace('e+0', '\\times10^{') + '}', 'opening_alphabeta.txt, depth 15 iteration')
ratios = [dfpn[d] / ref[d] for d in (7, 8, 9, 10)]
num('DfpnRatioMin', f'{min(ratios):.0f}', 'opening_dfpn.txt / opening_refined.txt, depths 7-10')
num('DfpnRatioMax', f'{max(ratios):.0f}', 'same')
num('DfpnElevenNodes', mag(dfpn_to[11][0]), 'opening_dfpn.txt, depth 11 timed out')

# the bounded search (alpha-beta with the turn bound)
tbo = max(d for d in tb if d % 2)                 # deepest odd depth completed
tbe = max(d for d in tb if d % 2 == 0)
num('BoundDeepestOdd', str(tbo), 'opening_turnbound.txt')
num('BoundDeepestEven', str(tbe), 'opening_turnbound.txt')
num('BoundFirstNonzero', str(min(d for d in tb if tb[d]['inc'] > 1)), 'opening_turnbound.txt, first depth above one node')
num('BoundFifteen', mag(tb[15]['inc']), 'opening_turnbound.txt, depth 15 iteration')
num('BoundSixteenTotal', mag(tb[16]['cum']), 'opening_turnbound.txt, all iterations to depth 16')
num('BoundSixteenTime', f'{tb[16]["t"]:.0f}', 'opening_turnbound.txt, seconds to depth 16')
num('BoundSpeedFifteen', f'{ab[15]["inc"] / tb[15]["inc"]:.0f}', 'alpha-beta / bounded nodes at depth 15')
num('BoundSpeedSixteen', f'{ref[16] / tb[16]["inc"]:.0f}', 'refined / bounded nodes at depth 16')
num('BoundDeepNodes', mag(tb[tbo]['inc']), f'opening_turnbound.txt, depth {tbo} iteration')
num('BoundDeepTime', f'{(tb[tbo]["t"] - tb[tbo - 1]["t"]) / 60:.0f}', f'opening_turnbound.txt, minutes at depth {tbo}')
num('BoundTotalTime', f'{tb[max(tb)]["t"] / 60:.0f}', 'opening_turnbound.txt, minutes to the deepest depth')
gb = (tb[tbo]['inc'] / tb[tbo - 4]['inc']) ** (1 / 4)
num('GrowthBound', sig(gb, 1), f'opening_turnbound.txt, depth {tbo - 4} to {tbo}')
num('GrowthBoundFrom', str(tbo - 4), 'same')
gbe = (tb[tbe]['inc'] / tb[tbe - 4]['inc']) ** (1 / 4)
num('GrowthBoundEven', sig(gbe, 1), f'opening_turnbound.txt, depth {tbe - 4} to {tbe}')
num('GrowthBoundEvenFrom', str(tbe - 4), 'same')
rate_tb = tb[tbo]['inc'] / (tb[tbo]['t'] - tb[tbo - 1]['t'])
num('BoundRate', f'{rate_tb:.1e}'.replace('e+0', '\\times10^{') + '}', 'opening_turnbound.txt, nodes per second at its deepest odd depth')


def sci(x):
    e = int(math.floor(math.log10(x)))
    m = x / 10 ** e
    if round(m) == 10:
        m, e = 1, e + 1
    return f'{round(m)}\\times10^{{{e}}}' if round(m) != 1 else f'10^{{{e}}}'


# scenarios for the forward search (Sect. 7): the bounded search's deepest odd iteration, grown by
# 2.5, 3 or 3.5 per ply, at depths 25 and 31, in nodes and in core-years at its own speed
yr = 365.25 * 24 * 3600
for G, gtag in ((3.0, 'Three'), (4.0, 'Four'), (5.0, 'Five')):
    for D, dtag in ((25, 'TwentyFive'), (31, 'ThirtyOne')):
        nodes_ = tb[tbo]['inc'] * G ** (D - tbo)
        num(f'Scen{gtag}{dtag}', sci(nodes_), f'scenario: growth {G} per ply to depth {D}')
        yrs = nodes_ / rate_tb / yr
        num(f'Scen{gtag}{dtag}Years', (f'{yrs:.1g}' if yrs < 1 else f'{yrs:.2g}' if yrs < 10 else
                                         grp(int(float(f'{yrs:.2g}')))), 'scenario: core-years at BoundRate')

# ---------------------------------------------------------------- df-pn: small variants, settings, late positions
sm = {}
for ln in lines('dfpn_small.txt'):
    m = re.match(r'N=(\d) P=(\d) depth +(\d+) \(\w+ win\?\): (no|YES)  nodes (\d+)', ln)
    if m:
        sm.setdefault((int(m.group(1)), int(m.group(2))), []).append((int(m.group(3)), m.group(4), int(m.group(5))))
for (n, p), tag in (((5, 3), 'FiveThree'), ((6, 3), 'SixThree')):
    runs = sorted(sm[(n, p)])
    assert runs[-1][1] == 'YES' and all(x[1] == 'no' for x in runs[:-1])
    num(f'Dfpn{tag}', grp(runs[-1][2]), f'dfpn_small.txt, boop {n} {p}')
    num(f'DfpnDepth{tag}', str(runs[-1][0]), f'dfpn_small.txt, boop {n} {p}')
sett = collections.defaultdict(list)
for ln in lines('dfpn_settings.txt'):
    m = re.match(r'N=6 P=8 depth +(\d+) .*nodes (\d+)', ln)
    if m:
        sett[int(m.group(1))].append(int(m.group(2)))
num('DfpnSettingsRuns', str(sum(len(v) for v in sett.values())), 'dfpn_settings.txt')
spread = max(max(v) / min(v) for v in sett.values())
num('DfpnSettingsSpread', f'{spread:.1f}', 'dfpn_settings.txt, largest max/min at one depth')
best9 = min(sett[9])
num('DfpnBestNineRatio', f'{best9 / ref[9]:.0f}', 'dfpn_settings.txt / opening_refined.txt, depth 9')
pc, pc_games = [], set()
for ln in lines('dfpn_vs_alphabeta.txt'):
    p = ln.split()
    if len(p) == 5 and p[0].isdigit():
        a = int(p[3])
        dfv = int(p[4].split('(')[0].lstrip('>'))
        pc.append((a, dfv, p[4].startswith('>')))
        pc_games.add(int(p[0]))
better = [a / d for a, d, to in pc if d < a]
worse = [d / a for a, d, to in pc if d >= a]
num('PcN', str(len(pc)), 'dfpn_vs_alphabeta.txt')
num('PcGames', ['zero', 'one', 'two', 'three', 'four', 'five', 'six'][len(pc_games)], 'dfpn_vs_alphabeta.txt, games')
num('PcBetter', str(len(better)), 'dfpn_vs_alphabeta.txt')
num('PcBetterMin', f'{min(better):.1f}', 'same')
num('PcBetterMax', f'{max(better):.1f}', 'same')
num('PcWorse', str(len(worse)), 'same')
num('PcWorseMin', f'{min(worse):.1f}', 'same')
num('PcWorseMax', f'{int(max(worse))}', 'same (lower bound where df-pn timed out)')
num('PcTimeouts', str(sum(1 for a, d, to in pc if to)), 'same')

# ---------------------------------------------------------------- cross-check
cpos = csucc = cplay = crand = 0
variants = set()
for ln in lines('crosscheck.txt'):
    m = re.match(r'boop\((\d),(\d)\) (playout positions|random placements): (\d+) positions, (\d+) successors', ln)
    if m:
        variants.add((m.group(1), m.group(2)))
        cpos += int(m.group(4))
        csucc += int(m.group(5))
        if m.group(3).startswith('playout'):
            cplay += int(m.group(4))
        else:
            crand += int(m.group(4))
assert lines('crosscheck.txt')[-1] == 'all checks passed'
num('CrossPositions', grp(cpos), 'crosscheck.txt')
num('CrossSuccessors', grp(csucc), 'crosscheck.txt')
num('CrossPlayout', grp(cplay), 'crosscheck.txt')
num('CrossRandom', grp(crand), 'crosscheck.txt')
num('CrossVariants', ['zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten',
                      'eleven', 'twelve', 'thirteen'][len(variants)], 'crosscheck.txt')

# ---------------------------------------------------------------- exact counts of candidate positions
cnt, layer = {}, {}
for ln in lines('count_positions.txt'):
    m = re.match(r'boop\((\d),(\d)\) (inventory|filtered) ?: classes ([\d,]+)  final stage ([\d,]+)  '
                 r'mean placements ([\d.]+)  placements ([\d,]+)', ln)
    if m:
        cnt[(int(m.group(1)), int(m.group(2)), m.group(3))] = dict(
            classes=int(m.group(4).replace(',', '')), stage=int(m.group(5).replace(',', '')),
            mean=float(m.group(6)), placements=int(m.group(7).replace(',', '')))
        continue
    m = re.match(r'boop\(6,8\) (inventory|filtered) ?: largest ordered layer \((\d), (\d)\) ([\d,]+); '
                 r'largest coupled pair \((\d), (\d)\) ([\d,]+) .*pairs (\d+); both >= 6 cats ([\d,]+); '
                 r'both >= 7 cats ([\d,]+)', ln)
    if m:
        layer[m.group(1)] = dict(ordered=int(m.group(4).replace(',', '')), pair=(int(m.group(5)), int(m.group(6))),
                                 paircount=int(m.group(7).replace(',', '')), npairs=int(m.group(8)),
                                 six=int(m.group(9).replace(',', '')), seven=int(m.group(10).replace(',', '')))
# the counts must reproduce the solver's exact final-stage sizes
for r in stage:
    n, p = int(r['N']), int(r['P'])
    if (n, p, 'filtered') in cnt and p in (3, 4):
        assert cnt[(n, p, 'filtered')]['stage'] == int(r['positions']), (n, p)


def sci2(x, digits=3):
    e = int(math.floor(math.log10(x)))
    m = x / 10 ** e
    return f'{m:.{digits - 1}f}\\times10^{{{e}}}'


inv, fil = cnt[(6, 8, 'inventory')], cnt[(6, 8, 'filtered')]
num('CandInv', sci2(inv['classes']), 'count_positions.txt, boop(6,8) inventory classes')
num('CandFilt', sci2(fil['classes']), 'count_positions.txt, boop(6,8) classes after the Lemma 2 filter')
num('CandFiltShort', sci2(fil['classes'], 2), 'same, two figures')
num('StageInv', sci2(inv['stage']), 'count_positions.txt, final stage, inventory')
num('StageFilt', sci2(fil['stage']), 'count_positions.txt, final stage, filtered')
num('StageGB', f'{fil["stage"] / 4 / 1e9:.0f}', 'filtered final stage at two bits a position, GB')
num('MeanPlacements', f'{fil["mean"]:.1f}', 'count_positions.txt, mean placements over filtered classes')
num('PlacementsTotal', sci2(fil['placements'], 2), 'count_positions.txt, placements over filtered classes')
PENTAGO = 3009081623421558  # states with symmetries removed, Irving (2014)
num('PentagoRatio', f'{fil["classes"] / PENTAGO:.0f}', 'filtered classes / Pentago')
L = layer['filtered']
num('LayerPairs', str(L['npairs']), 'count_positions.txt, coupled layer pairs')
num('LayerOrdered', sci2(L['ordered']), 'count_positions.txt, largest ordered layer, filtered')
num('LayerPair', sci2(L['paircount']), 'count_positions.txt, largest coupled pair, filtered')
num('LayerPairA', str(L['pair'][0]), 'same, cats of the pair')
num('LayerPairB', str(L['pair'][1]), 'same')
num('LayerPairPB', f'{L["paircount"] / 4 / 1e15:.2f}', 'largest coupled pair at two bits a position, PB')
num('LayerPairInvPB', f'{layer["inventory"]["paircount"] / 4 / 1e15:.2f}', 'same, inventory')
num('BothSix', sci2(L['six'], 2), 'count_positions.txt, both players at least 6 cats, filtered')
num('BothSeven', sci2(L['seven'], 2), 'count_positions.txt, both players at least 7 cats, filtered')
num('BothSevenTB', f'{L["seven"] / 4 / 1e12:.0f}', 'same at two bits a position, TB')
num('AllPB', f'{fil["classes"] / 4 / 1e15:.0f}', 'all filtered classes at two bits a position, PB')
by_cats = {}
for ln in lines('count_positions.txt'):
    if ln.startswith("boop(6,8) filtered final stage by the mover's cats on the board:"):
        for part in ln.split(':', 1)[1].split(', '):
            k, v = part.split(': ')
            by_cats[int(k)] = int(v.replace(',', ''))
assert sum(by_cats.values()) == fil['stage']
num('SevenCount', grp(by_cats[7]), "count_positions.txt, final stage, seven cats of the mover on the board")
num('SevenShare', f'{100 * by_cats[7] / fil["stage"]:.2f}', 'same, share of the final stage')
num('SevenRestGB', f'{(fil["stage"] - by_cats[7]) / 4 / 1e9:.0f}', 'the rest of the final stage at two bits, GB')
seven = [ln for ln in lines('seven_cats_check.txt') if ln.strip()]
for ln in seven:
    m = re.match(r'boop\((\d),(\d)\) final stage, mover with (\d) cats on the board: (\d+) of (\d+) sampled', ln)
    n_, p_, c_, w_, t_ = map(int, m.groups())
    if n_ * n_ > 5 * (p_ - 1):
        assert w_ == t_ == 1000000, ln
    else:
        num('SevenFailN', grp(t_ - w_), 'seven_cats_check.txt, 4x4 with five cats: samples with no immediate win')
uni = [ln.split() for ln in lines('final_stage_uniform_6x6.txt') if ln.strip()]
seven_rows = [x for x in uni if x[0] == '7']
assert all(x[2] == 'WIN' and x[3] == '1' for x in seven_rows)
num('UniformSeven', str(len(seven_rows)), 'final_stage_uniform_6x6.txt, samples with seven cats of the mover')
num('CandFiveFour', sci2(cnt[(5, 4, 'filtered')]['classes'], 2), 'count_positions.txt, boop(5,4) filtered')
num('CandSixFour', sci2(cnt[(6, 4, 'filtered')]['classes'], 2), 'count_positions.txt, boop(6,4) filtered')
# ---------------------------------------------------------------- the layered solution of boop(5,4)
def parse_retro(name):
    """Summary of retro: layers, pairs, totals, and the final-stage and reachable records."""
    R = {'layers': {}, 'pairs': [], 'records': {}}
    L = lines(name)
    for i, ln in enumerate(L):
        m = re.match(r'retro N=(\d+) P=(\d+): (\d+) candidate positions in (\d+) layers, (\d+) coupled pairs; '
                     r'index built in ([\d.]+)s', ln)
        if m:
            R['cand'], R['nlayers'], R['npairs'], R['build'] = int(m.group(3)), int(m.group(4)), int(m.group(5)), float(m.group(6))
        m = re.match(r'  layer \((\d),(\d)\): raw ranks (\d+), candidates (\d+), win (\d+) loss (\d+) draw (\d+), '
                     r'longest win (\d+) loss (\d+)', ln)
        if m:
            R['layers'][(int(m.group(1)), int(m.group(2)))] = tuple(int(x) for x in m.groups()[2:])
        m = re.match(r'  pair \{(\d),(\d)\}: candidates (\d+), passes (\d+) \(last pass (\d+)\), evaluations (\d+) '
                     r'\(([\d.]+) per candidate\), successor lookups (\d+), ([\d.]+)s; win (\d+) loss (\d+) draw (\d+), '
                     r'longest win (\d+) loss (\d+)', ln)
        if m:
            g = m.groups()
            R['pairs'].append(dict(a=int(g[0]), b=int(g[1]), cand=int(g[2]), passes=int(g[3]), last=int(g[4]),
                                   evals=int(g[5]), lookups=int(g[7]), secs=float(g[8]), w=int(g[9]), l=int(g[10]),
                                   d=int(g[11]), maxw=int(g[12]), maxl=int(g[13])))
        m = re.match(r'solve: (\d+) evaluations, (\d+) successor lookups, ([\d.]+)s with (\d+) threads', ln)
        if m:
            R['evals'], R['lookups'], R['secs'], R['threads'] = int(m.group(1)), int(m.group(2)), float(m.group(3)), int(m.group(4))
        m = re.match(r'all candidates: win (\d+) loss (\d+) draw (\d+)', ln)
        if m:
            R['w'], R['l'], R['d'] = (int(x) for x in m.groups())
        m = re.match(r'check: (\d+) positions, (\d+) successor lookups, bad=(\d+), ([\d.]+)s', ln)
        if m:
            R['checked'], R['clookups'], R['bad'], R['csecs'] = int(m.group(1)), int(m.group(2)), int(m.group(3)), float(m.group(4))
        m = re.match(r'reachable from the empty board \(([\d.]+)s\):', ln)
        if m:
            R['rsecs'] = float(m.group(1))
        if ln.startswith('final stage (layer') or ln.startswith('reachable from'):
            rec = dict(x.split('=', 1) for x in L[i + 1].split() if '=' in x)
            rec['dtm_win'] = {int(a): int(b) for a, b in (t.split(':') for t in L[i + 2].split()[2:])}
            rec['dtm_loss'] = {int(a): int(b) for a, b in (t.split(':') for t in L[i + 3].split()[2:])}
            R['records']['stage' if ln.startswith('final') else 'reach'] = rec
        m = re.match(r'all candidates DTM (win|loss):(.*)', ln)
        if m:
            R['hist_' + m.group(1)] = {int(a): int(b) for a, b in (t.split(':') for t in m.group(2).split())}
        m = re.match(r'runs (\d+)', ln)
        if m:
            R['runs'] = int(m.group(1))
    return R


R54 = parse_retro('retro_5x5_4pieces.txt')
rr = R54['records']['reach']
assert R54['cand'] == cnt[(5, 4, 'filtered')]['classes'] and R54['bad'] == 0
assert sum(p['cand'] for p in R54['pairs']) == R54['cand']
num('FFCand', grp(R54['cand']), 'retro_5x5_4pieces.txt, candidates (equal to the Burnside count)')
num('FFLayers', str(R54['nlayers']), 'same, layers')
num('FFPairs', str(R54['npairs']), 'same, coupled pairs')
num('FFBuild', f'{R54["build"]:.1f}', 'same, seconds to build the index')
assert rr['result'] == 'FIRST'
num('FFPlies', rr['plies'], 'retro_5x5_4pieces.txt, reachable record, start value: first player wins in this many plies')
fw, fl, fd = firstmoves(rr['firstmoves'])
num('FFFirstWin', fw, 'same, first moves that win'); num('FFFirstDraw', fd, 'same, first moves that draw')
num('FFFirstLoss', fl, 'same, first moves that lose')
num('FFReach', grp(int(rr['positions'])), 'same, reachable positions')
num('FFReachPct', pct(int(rr['positions']), R54['cand']), 'reachable share of the candidates')
num('FFReachDrawPct', pct(int(rr['draw']), int(rr['positions']), 2), 'draws among reachable positions, percent')
# the finished tables, checked again by version 1.6 of the solver, which also counts the turns that decline a win
def recheck():
    """{rules: (summary line of the reachable positions, distinct successors without and with a win in one, in all)}"""
    out, rules = {}, None
    L = lines('retro_5x5_4pieces_recheck.txt')
    for i, ln in enumerate(L):
        if ln.startswith('rules: '):
            rules = 'bga' if '(bga)' in ln else 'rulebook'
        elif ln.startswith('check: '):
            assert re.match(r'check: 141902811 positions, \d+ successor lookups, bad=0,', ln)
        elif ln.startswith('reachable from'):
            reach = dict(x.split('=', 1) for x in L[i + 1].split() if '=' in x), L[i + 2], L[i + 3]
        m = re.match(r'distinct successors: (\d+) of positions without a win in one \(edges above\), (\d+) of positions with one, (\d+) in all', ln)
        if m:
            out[rules] = (reach, *map(int, m.groups()))
    return out


CHECKED = recheck()
assert sorted(CHECKED) == ['bga', 'rulebook']
assert all(CHECKED['bga'][0][0][k] == rr[k] for k in ('positions', 'edges', 'win', 'loss', 'draw', 'result', 'plies', 'firstmoves'))
assert int(rr['edges']) == CHECKED['bga'][1] and CHECKED['bga'][1] + CHECKED['bga'][2] == CHECKED['bga'][3]
num('FFEdges', sci2(int(rr['edges']), 2), 'distinct successors of reachable positions without an immediate win')
num('FFEdgesAll', sci2(CHECKED['bga'][3], 2), 'retro_5x5_4pieces_recheck.txt, the same with the successors of the others, where a win is declined')
num('FFWin', grp(R54['w']), 'all candidates, wins for the player to move'); num('FFLoss', grp(R54['l']), 'same, losses')
num('FFDraw', grp(R54['d']), 'same, draws'); num('FFDrawPct', pct(R54['d'], R54['cand'], 2), 'same, draw share')
num('FFLongest', str(max(max(R54['hist_win']), max(R54['hist_loss']))), 'longest distance to the end among all candidates')
num('FFLongestReach', str(max(max(rr['dtm_win']), max(rr['dtm_loss']))), 'same among reachable positions')
num('FFSolveMin', f'{R54["secs"] / 60:.0f}', 'solve wall time, minutes, with the threads below')
num('FFThreads', str(R54['threads']), 'threads of the solve')
num('FFCheckMin', f'{R54["csecs"] / 60:.1f}', 'check pass, minutes'); num('FFReachMin', f'{R54["rsecs"] / 60:.1f}', 'reach pass, minutes')
num('FFTotalMin', f'{(R54["build"] + R54["secs"] + R54["csecs"] + R54["rsecs"]) / 60:.0f}', 'build+solve+check+reach, minutes')
num('FFEvals', sci2(R54['evals'], 2), 'positions evaluated by generating their moves, over all passes')
num('FFEvalsPer', f'{R54["evals"] / R54["cand"]:.1f}', 'same per candidate')
num('FFLookups', sci2(R54['lookups'], 2), 'successor lookups in the solve')
num('FFLookupsPer', f'{R54["lookups"] / R54["cand"]:.0f}', 'same per candidate')
pl54 = cnt[(5, 4, 'filtered')]['placements']
num('FFLookupsPerPlacement', f'{R54["lookups"] / pl54:.1f}', 'lookups per legal placement of the candidates (count_positions.txt)')
rate = R54['lookups'] / (R54['secs'] * R54['threads'])
num('FFRate', sci2(rate, 2), 'lookups per core-second (solve wall time times threads)')
num('FFPassMax', str(max(p['passes'] for p in R54['pairs'])), 'most passes in a pair')
num('FFPassMin', str(min(p['passes'] for p in R54['pairs'])), 'fewest passes in a pair')
num('FFPassMaxPair', '\\{%d,%d\\}' % next((p['a'], p['b']) for p in R54['pairs'] if p['passes'] == max(q['passes'] for q in R54['pairs'])), 'pair with the most passes')
raw = sum(v[0] for v in R54['layers'].values())
index_bytes = sum(((v[0] + 447) // 448) * 64 for v in R54['layers'].values())
num('FFRaw', sci2(raw, 2), 'raw ranks over all layers')
num('FFIndexMB', f'{index_bytes / 1e6:.0f}', 'index (bitmap with counts), MB')
num('FFValueMB', f'{2 * R54["cand"] / 1e6:.0f}', 'two-byte values, MB')
num('FFMarkMB', f'{2 * R54["cand"] / 8 / 1e6:.0f}', 'two bits a candidate for marking the reachable positions, MB')
num('FFRuns', str(R54['runs']), 'runs of at most 140 seconds, resumed from the work folder')
big = max(R54['pairs'], key=lambda p: p['cand'])
num('FFBigPair', '\\{%d,%d\\}' % (big['a'], big['b']), 'largest pair'); num('FFBigPairCand', grp(big['cand']), 'its candidates')
num('FFBigPairMin', f'{big["secs"] / 60:.1f}', 'its solve time, minutes')
stg = R54['records']['stage']
r54s = [r for r in stage if r['N'] == '5' and r['P'] == '4'][0]
assert all(stg[k] == r54s[k] for k in ('positions', 'edges', 'win', 'loss', 'draw', 'result', 'plies', 'firstmoves'))
# proofs
proofs = {}
for ln in lines('retro_proofs.txt'):
    m = re.match(r"proof of the empty board's value \(first player wins in (\d+) plies\): (\d+) positions, (\d+) with the "
                 r"winner to move \((\d+) of them immediate wins\), (\d+) with the loser to move", ln)
    proofs[int(m.group(1))] = tuple(int(x) for x in m.groups()[1:])
p54 = proofs[int(rr['plies'])]
num('FFProof', grp(p54[0]), 'retro_proofs.txt, proof graph of the win in 47 (index order)')
num('FFProofPct', pct(p54[0], int(rr['positions'])), 'its share of the reachable positions')
num('FFProofLoser', grp(p54[3]), 'positions of the proof with the loser to move')
num('FFProofFiveThree', grp(proofs[15][0]), 'retro_proofs.txt, the same measure for boop(5,3)')
num('FFProofSixThree', grp(proofs[11][0]), 'retro_proofs.txt, the same measure for boop(6,3)')
# forward check
fc = open(path('retro_5x5_4pieces_forward_check.txt')).read()
m = re.search(r'positions compared: (\d+); kclass found a forced result in (\d+), open through its depth in (\d+), out of budget in (\d+)', fc)
num('FFFwdN', grp(int(m.group(1))), 'retro_5x5_4pieces_forward_check.txt, positions compared')
num('FFFwdFound', m.group(2), 'same, forced results found by forward search'); num('FFFwdOpen', m.group(3), 'same, open')
num('FFFwdBudget', m.group(4), 'same, out of budget')
assert re.search(r'disagreements: 0', fc)
# the line of play
pv = lines('retro_5x5_4pieces_pv.txt')
for ln in lines('greedy.txt'):
    m = re.match(r'N=5 P=4 .*avg length of decided games ([\d.]+) plies', ln)
    if m:
        num('GreedyFiveFourPlies', m.group(1), 'greedy.txt, boop 5 4, mean length of decided games')
assert sum('(a line graduates)' in x for x in pv) == 0, 'the text says that no line is removed in the line of play'
num('FFPvKittenGrad', str(sum('(a kitten graduates)' in x for x in pv)), 'retro_5x5_4pieces_pv.txt, graduations under the all-pieces rule')
num('FFPvLineGrad', str(sum('(a line graduates)' in x for x in pv)), 'same, lines removed')
num('FFPvCatReturn', str(sum('(a cat returns)' in x for x in pv)), 'same, cats returned')
# extrapolations at the measured rates (scenarios, not predictions)
yr = 365.25 * 86400
full_lookups = fil['placements'] * R54['lookups'] / pl54
num('FullLookups', sci2(full_lookups, 2), 'placements of boop(6,8) times lookups per placement of boop(5,4)')
num('FullCoreYears', sci2(full_lookups / rate / yr, 2), 'same at the measured rate, core-years')
c64 = cnt[(6, 4, 'filtered')]
sf_lookups = c64['placements'] * R54['lookups'] / pl54
num('SixFourLookups', sci2(sf_lookups, 2), 'boop(6,4) placements times lookups per placement of boop(5,4)')
num('SixFourCoreHours', f'{sf_lookups / rate / 3600:.0f}', 'same at the measured rate, core-hours')
num('SixFourGB', f'{(2 * c64["classes"] + raw / R54["cand"] * c64["classes"] / 7) / 1e9:.1f}',
    'two-byte values plus an index of the same density as boop(5,4)\'s, GB')
num('SixFourMarkGB', f'{2 * c64["classes"] / 8 / 1e9:.1f}', 'two bits a candidate for marking the reachable positions of boop(6,4), GB')
# forward search on the same board, for comparison: the bounded search's iterations at odd depths
it = {}
for ln in lines('forward_four_pieces_turnbound.txt'):
    m = re.match(r'N=5 P=4 depth +(\d+) \((first|second) win\?\): no  nodes (\d+) \(\+(\d+)\)  ([\d.]+)s', ln)
    if m:
        it[int(m.group(1))] = (int(m.group(3)), int(m.group(4)), float(m.group(5)))
d_hi = max(d for d in it if d % 2)
d_lo = d_hi - 4
g = (it[d_hi][1] / it[d_lo][1]) ** 0.25
speed = it[d_hi][0] / it[d_hi][2]
n45 = it[d_hi][1] * g ** (int(rr['plies']) - 2 - d_hi)
num('FFFwdDeep', str(max(it)), 'forward_four_pieces_turnbound.txt, deepest completed depth on 5x5')
num('FFFwdDeepMin', f'{it[max(it)][2] / 60:.0f}', 'same, minutes for all iterations to that depth')
num('FFFwdFrom', str(d_lo), 'odd depths used for the growth'); num('FFFwdTo', str(d_hi), 'same')
num('FFFwdGrowth', f'{g:.1f}', 'growth per ply of the bounded iterations between those odd depths')
num('FFFwdShorter', str(int(rr['plies']) - 2), 'the depth of the last iteration that finds no win')
num('FFFwdNodes', f'10^{{{round(math.log10(n45))}}}', 'nodes of that iteration at that growth, order of magnitude')
num('FFFwdYears', f'{n45 / speed / yr:.0f}', 'same at the bounded search\'s speed on this board, years on one core')

with open(os.path.join(OUT, 'tab_fivefour.tex'), 'w') as f:
    for p in R54['pairs']:
        dpct = 100 * p['d'] / p['cand']
        f.write(f"$\\{{{p['a']},{p['b']}\\}}$ & {grp(p['cand'])} & {dpct:.2f}\\% & {max(p['maxw'], p['maxl'])} & "
                f"{p['passes']} & {p['evals'] / p['cand']:.1f} & {p['secs']:.0f}\\\\\n")
    f.write('\\midrule\n')
    f.write(f"All & {grp(R54['cand'])} & {100 * R54['d'] / R54['cand']:.2f}\\% & {max(max(R54['hist_win']), max(R54['hist_loss']))} & "
            f"{sum(p['passes'] for p in R54['pairs'])} & {R54['evals'] / R54['cand']:.1f} & {R54['secs']:.0f}\\\\\n")

shares = {}
for (n, p) in ((4, 3), (4, 4), (5, 3), (6, 3)):
    shares[(n, p)] = 100 * int(byNP[(n, p)]['positions']) / cnt[(n, p, 'filtered')]['classes']
shares[(5, 4)] = 100 * int(rr['positions']) / R54['cand']
num('ReachMin', f'{min(shares.values()):.1f}', 'exact_full.txt against count_positions.txt (filtered)')
num('ReachMax', f'{max(shares.values()):.1f}', 'same')
num('PassSuccessors', sci(fil['placements']), 'placements over all filtered classes')
num('PassYears', sci2(fil['placements'] / eps / yr, 2), 'that many successors at EdgeRate, core-years')
with open(os.path.join(OUT, 'tab_small.tex'), 'w') as f:
    for n, p, row in tab_small_rows:
        share = 100 * int(byNP[(n, p)]['positions']) / cnt[(n, p, 'filtered')]['classes']
        f.write(row.replace('SHARE', (f'{share:.1f}\\%' if share >= 0.1 else f'{share:.2f}\\%')) + '\n')
    # boop(5,4), solved by the layered solver; its proof graph uses that solver's order of moves
    w, l, d = firstmoves(rr['firstmoves'])
    f.write(f"$5\\times5$ & 4 & {grp(int(rr['positions']))} & {shares[(5, 4)]:.1f}\\% & "
            f"{pct(int(rr['draw']), int(rr['positions']), 2)}\\% & {value_text(rr)} & {w}/{l}/{d} & {grp(p54[0])}$^*$\\\\\n")

# ---------------------------------------------------------------- the printed rules (results/rules/)
printed = {(int(r['N']), int(r['P'])): r for r in parse_solver('rules/exact_rulebook.txt')}
assert printed.keys() == byNP.keys()
assert all(printed[k][f] == byNP[k][f] for k in printed for f in ('result', 'plies', 'firstmoves')), 'same values'
P54 = parse_retro('rules/retro_5x5_4pieces_rulebook.txt')
pr = P54['records']['reach']
assert P54['bad'] == 0 and P54['cand'] == R54['cand']
assert (pr['result'], pr['plies'], pr['firstmoves']) == ('FIRST', rr['plies'], '6(w1/l5/d0)')
diffs, kind, block = {}, {}, None
for ln in lines('rules/exact_differences.txt') + ['boop(5,4)'] + lines('rules/differences_5x5_4pieces.txt'):
    m = re.match(r'boop\((\d),(\d)\)$', ln)
    if m:
        block = int(m.group(1)), int(m.group(2))
    m = re.match(r'([\d,]+) positions reachable under both(?:, ([\d,]+) only under the printed rules)?', ln)
    if m:
        kind = {}
        diffs[block] = {'both': int(m.group(1).replace(',', '')), 'kinds': kind}
        if m.group(2):
            diffs[block]['only'] = int(m.group(2).replace(',', ''))
    m = re.match(r'  the result changes in ([\d,]+) .*; same result, faster in ([\d,]+), slower in ([\d,]+)', ln)
    if m and block in diffs:
        diffs[block]['changed'], fast, slow = (int(x.replace(',', '')) for x in m.groups())
        diffs[block]['length'] = fast + slow
    m = re.match(r'    (\w+) -> (\w+): ([\d,]+)', ln)
    if m and block in diffs:
        diffs[block]['kinds'][m.group(1), m.group(2)] = int(m.group(3).replace(',', ''))
    m = re.match(r"reachable only under the printed rules: ([\d,]+); only under Board Game Arena's: 0", ln)
    if m:
        diffs[5, 4]['only'] = int(m.group(1).replace(',', ''))
with open(os.path.join(OUT, 'tab_printed.tex'), 'w') as f:
    for (n, p), x in diffs.items():
        reach_line, reach_choice = (rr, pr) if (n, p) == (5, 4) else (byNP[n, p], printed[n, p])
        assert x['both'] == int(reach_line['positions']) and x['both'] + x['only'] == int(reach_choice['positions'])
        assert sum(x['kinds'].values()) == x['changed']
        f.write(f"${n}\\times{n}$ & {p} & {grp(x['both'])} & {grp(x['only'])} & {grp(x['changed'])} & "
                f"{pct(x['changed'], x['both'], 2) if x['changed'] else 0}\\% & {pct(x['length'], x['both'], 2) if x['length'] else 0}\\%\\\\\n")
three = [100 * x['changed'] / x['both'] for (n, p), x in diffs.items() if p == 3]
num('PrintedThreeMin', f'{min(three):.1f}', 'rules/exact_differences.txt, share of positions whose result differs, three pieces')
num('PrintedThreeMax', f'{max(three):.1f}', 'same')
num('PrintedFourFour', pct(diffs[4, 4]['changed'], diffs[4, 4]['both'], 1), 'same, boop(4,4)')
num('PrintedFiveFour', pct(diffs[5, 4]['changed'], diffs[5, 4]['both'], 1), 'rules/differences_5x5_4pieces.txt, boop(5,4)')
num('PrintedLossWin', grp(diffs[5, 4]['kinds']['loss', 'win']), 'same, losses that become wins for the player to move')
num('PrintedWinLoss', grp(diffs[5, 4]['kinds']['win', 'loss']), 'same, wins that become losses')
# the strategies that the second engine checked for boop(5,4)
sizes, claims, title = [], [], ''
for ln in lines('rules/proofs_5x5_4pieces.txt'):
    m = re.match(r'(?:[.o/]+ 0 0|each of the 65 positions): the player to move (.*)', ln)
    if ln.startswith('=='):
        title = ln
    elif m:
        claims.append((title.split(':')[0], m.group(1)))
    m = re.match(r'PROVED under (\w+), from the starts above: (\d+) positions with that player to move, (\d+) with the opponent', ln)
    if m:
        assert m.group(1) == {'== The line first': 'bga', '== The choice': 'rulebook'}[title.split(':')[0]]
        sizes.append(int(m.group(2)) + int(m.group(3)))
L, C = '== The line first', '== The choice'
want = [(L, f'wins within {rr["plies"]} plies'), (L, f'cannot win within {int(rr["plies"]) - 1} plies')] + 6 * [(L, 'never loses')] + [
    (C, f'wins within {rr["plies"]} plies'), (C, f'cannot win within {int(rr["plies"]) - 1} plies')] + 5 * [(C, 'wins within 61 plies')] + 5 * [(C, 'cannot win within 60 plies')]
assert claims == want and len(sizes) == 8
num('PrintedSecondPlies', '61', 'rules/proofs_5x5_4pieces.txt, the second player\'s win after an opening off the centre')
num('StratMin', f'{min(sizes) / 1e6:.1f}', 'same, positions of the smallest strategy, millions')
num('StratMax', f'{max(sizes) / 1e6:.1f}', 'same, of the largest')
# how often a turn ends with a line of three and all eight pieces on the board
gap = [ln for ln in lines('rules/frequency.txt') + lines('rules/bots.txt')]
def after(start):
    i = next(i for i, ln in enumerate(gap) if ln.startswith(start))
    t = re.match(r'  turns ending with both a line and all \d pieces on the board: (\d+) .*, in (\d+) games', gap[i + 1])
    s = re.match(r'  of these, turns that took back one piece: (\d+), of which a line of three stayed on the board after (\d+)$', gap[i + 2])
    return gap[i], int(t.group(1)), int(t.group(2)), int(s.group(1)), int(s.group(2))
head, turns, games_, single, kept = after('boop(6,8) records')
m = re.match(r'boop\(6,8\) records: (\d+) games, (\d+) turns that did not win; lines removed (\d+), single pieces removed (\d+)', head)
assert m.group(1) == NUM['RecGames'][0] and single == kept == 0
num('GapTurns', str(turns), 'rules/frequency.txt, recorded games: turns ending with a line and all eight pieces')
num('GapTurnsOf', grp(int(m.group(2))), 'same, turns that did not win'); num('GapGames', str(games_), 'same, games with such a turn')
num('RecLines', m.group(3), 'same, lines removed'); num('RecSingles', m.group(4), 'same, single pieces removed')
num('GapGreedyGames', str(after('boop(6,8) greedy')[2]), 'rules/frequency.txt, games of the greedy bot (of 2,000) with such a turn')
for start, tag in (('bga: selfplay depth=3', 'Line'), ('rulebook: selfplay depth=3', 'Choice')):
    head, turns, games_, single, kept = after(start)
    a, b = map(int, re.search(r'first (\d+), second (\d+)', head).groups())
    num(f'Gap{tag}Turns', str(turns), f'rules/bots.txt, {start}'); num(f'Gap{tag}Games', str(games_), 'same, games with such a turn')
    num(f'Gap{tag}Decided', str(a + b), 'same, decided games')
    if tag == 'Choice':
        num('GapChoiceSingle', str(single), 'same, such turns on which the bot took back one piece')
        num('GapChoiceKept', str(kept), 'same, those after which a line of three stayed on the board')
    else:
        assert single == kept == 0
# the recorded positions, searched to five plies with the choice
differ = [ln.split() for ln in lines('rules/scan_differences.txt') if not ln.startswith('#')]
num('ScanDiffer', str(len(differ)), 'rules/scan_differences.txt, positions with another verdict')
num('ScanDifferGames', str(len({x[0] for x in differ})), 'same, games')
scan_line = {tuple(x[:2]): (x[3], int(x[4])) for x in map(str.split, lines('missed_wins_scan.txt'))}
scan_choice = {tuple(x[:2]): (x[3], int(x[4])) for x in map(str.split, lines('rules/scan_rulebook.txt'))}
assert scan_line.keys() == scan_choice.keys() and sum(scan_line[k] != scan_choice[k] for k in scan_line) == len(differ)
missed_keys = [(g, r) for (g, r), v in scan_line.items() if v == ('WIN', 5) and (g, str(int(r) - 1)) in scan_line
               and not (scan_line[g, str(int(r) - 1)][0] == 'LOSS' and scan_line[g, str(int(r) - 1)][1] <= 4)]
assert str(len(missed_keys)) == NUM['MissedChances'][0]
assert sorted(scan_choice[k] for k in missed_keys if scan_choice[k] != ('WIN', 5)) == [('OPEN', 0), ('WIN', 3)]
# the bounded search visits the same nodes with the choice, at every depth
same_nodes = [re.sub(r'\s+[\d.]+s$', '', ln) for ln in lines('opening_turnbound.txt') if re.match(r'N=6 P=8 depth +\d+ ', ln)]
with_choice = [ln for ln in lines('rules/forward_rulebook.txt') if ln.startswith('N=6 P=8 depth')]
assert len(with_choice) == 18 and with_choice == same_nodes[:18]

# ---------------------------------------------------------------- the second engine, the certificates and the benchmark
ROOT = os.path.join(RES, '..')
with open(os.path.join(ROOT, 'benchmark', 'boop-benchmark.tsv')) as f:
    bench = [ln.rstrip('\n') for ln in f]
prints = [int(m.group(1).replace(',', '')) for m in (re.match(r'#   \dx\d, \d pieces, .*?([\d,]+)  [0-9a-f]{64}$', ln) for ln in bench) if m]
names, *rows = [ln.split('\t') for ln in bench if not ln.startswith('#')]
rows = [dict(zip(names, x)) for x in rows]
num('SecondSolutions', str(len(prints)), 'benchmark/boop-benchmark.tsv, complete solutions by both engines')
num('SecondValues', grp(sum(prints)), 'same, positions in them')
real = [x for x in rows if (x['n'], x['p']) == ('6', '8') and x['set'] != 'start']
settled = [x for x in real if not x['bga'].startswith('open')]
assert all(x['checked'] == 'both' for x in settled) and all(x['checked'].startswith('both') for x in real)
num('BenchRows', grp(len(rows)), 'same, positions'); num('BenchReal', grp(len(real)), 'same, positions of the real game after the opening')
num('SecondSettled', grp(len(settled)), 'same, forced results confirmed by the second engine')
choice_settled = [x for x in real if not x['rulebook'].startswith('open')]
num('SecondSettledChoice', grp(len(choice_settled)), 'same, with the choice')
assert all(x['bga'] == x['rulebook'] or not (x['bga'].startswith('open') and x['rulebook'].startswith('open')) for x in real), 'equal depths'
num('BenchExact', grp(sum(not x['bga'].startswith('open') and (x['n'], x['p']) != ('6', '8') for x in rows)), 'same, positions with exact values')
num('BenchDiffer', str(sum(x['bga'] != x['rulebook'] for x in real)), 'same, positions of the real game with different values under the two rule sets')
num('SecondDeepest', str(max(int(x['bga'].split()[1]) for x in settled)), 'same, the longest, in plies')
certs = {}
for name in sorted(os.listdir(os.path.join(ROOT, 'certificates'))):
    if name.startswith('boop-'):
        with open(os.path.join(ROOT, 'certificates', name)) as f:
            certs[name] = sum(not ln.startswith('#') for ln in f)
num('CertFiles', str(len(certs)), 'certificates/, playbooks'); num('CertMost', grp(max(certs.values())), 'same, positions listed in the largest')

# ---------------------------------------------------------------- write numbers.tex
with open(os.path.join(OUT, 'numbers.tex'), 'w') as f:
    f.write('% Generated by scripts/make_tables.py from the raw outputs in results/. Do not edit.\n')
    for k in sorted(NUM):
        f.write(f'\\newcommand{{\\{k}}}{{{NUM[k][0]}}}\n')
for k in sorted(NUM):
    print(f'{k:22s} {NUM[k][0]:28s} {NUM[k][1]}')
