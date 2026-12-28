"""Checks numbers that the paper's text states directly (not through numbers.tex) against the raw outputs.

Each check recomputes a number from results/ and requires its printed form to appear in the LaTeX
source. Numbers that come from other papers (Richoux's results, Pentago's size) and the review's own
results are not checked here.

Usage: python3 -I scripts/check_paper.py RESULTS_DIR paper/boop.tex
Exits with status 1 if any check fails.
"""
import collections
import os
import re
import statistics as st
import sys

RES, TEX = sys.argv[1], sys.argv[2]
tex = open(TEX).read()
failed = 0


def lines(name):
    with open(os.path.join(RES, name)) as f:
        return f.read().splitlines()


def check(text, what):
    global failed
    ok = text in tex
    failed += not ok
    print(('ok      ' if ok else 'MISSING ') + f'{text!r:48s} {what}')


def require(cond, what):
    global failed
    failed += not cond
    print(('ok      ' if cond else 'FAILS   ') + f'{"":48s} {what}')


# exact counts (scripts/count_positions.py output)
for ln in lines('count_positions.txt'):
    m = re.match(r'boop\(6,8\) (inventory|filtered) ?: classes ([\d,]+)  final stage ([\d,]+)', ln)
    if m:
        check(m.group(2), f'boop(6,8) {m.group(1)} classes, Proposition 1')
        if m.group(1) == 'filtered':
            check(m.group(3), 'final stage candidates, Proposition 1')

# exact solutions of the full game
full = {}
for ln in lines('exact_full.txt'):
    if ln.startswith('N='):
        f = dict(x.split('=', 1) for x in ln.split() if '=' in x)
        full[(int(f['N']), int(f['P']))] = f
check(f"in {full[(5, 3)]['plies']} and {full[(6, 3)]['plies']} plies", 'boop(5,3), boop(6,3) values, abstract')
check(f"on the $5\\times5$ board in {full[(5, 3)]['plies']} plies", 'boop(5,3) value')
check(f"on the $6\\times6$ board in {full[(6, 3)]['plies']}", 'boop(6,3) value')
require(full[(5, 3)]['result'] == full[(6, 3)]['result'] == 'FIRST', 'both three-piece wins are first-player wins')
require(all(full[k]['result'] == 'DRAW' for k in ((3, 3), (3, 4), (4, 3), (4, 4))), 'the 3x3 and 4x4 variants are draws')
require(full[(5, 3)]['firstmoves'] == full[(6, 3)]['firstmoves'] == '6(w2/l4/d0)', 'first moves 2 win, 4 lose')
check('two of the six distinct first placements win and four lose', 'first moves of boop(5,3), boop(6,3)')
p53, p63 = int(full[(5, 3)]['proof']), int(full[(6, 3)]['proof'])
check(f'{p53:,} and {p63:,} positions', 'proof sizes')
check(f"{100 * p53 / int(full[(5, 3)]['positions']):.1f}\\% and {100 * p63 / int(full[(6, 3)]['positions']):.1f}\\%",
      'proof sizes as shares')
require(all(f['bad'] == '0' for f in full.values()), 'no label failed the check against its successors')
check('first player cannot win before ply 11 nor the second before ply 12', 'Lemma 3 from the opening')
check(f"the first player wins in exactly {full[(6, 3)]['plies']}", 'boop(6,3) meets the bound')

# first placements (firstmoves.c)
fm = {}
for ln in lines('first_moves.txt'):
    m = re.match(r'N=(\d) P=3 first placement kitten on (\w\d): first player (wins|loses) in (\d+)', ln)
    if m:
        fm[(int(m.group(1)), m.group(2))] = (m.group(3), int(m.group(4)))
require(fm[(6, 'c4')] == ('wins', 11) and fm[(6, 'b5')] == ('wins', 13), '6x6: centre wins in 11, b5 (= b2) in 13')
require(fm[(5, 'c3')] == ('wins', 15) and fm[(5, 'b4')] == ('wins', 17), '5x5: centre wins in 15, b4 (= b2) in 17')
require(sum(1 for (n, sq), v in fm.items() if v[0] == 'wins') == 4, 'exactly two winning placements per board')
check('on the $6\\times6$ board a kitten on one of the four central squares wins in 11 plies and one on b2, or a square symmetric to it, in 13; on the $5\\times5$ board the center wins in 15 and b2 in 17', 'first placements, text')

# final stage
stage = {}
for ln in lines('exact_final_stage.txt'):
    if ln.startswith('N='):
        f = dict(x.split('=', 1) for x in ln.split() if '=' in x)
        stage[(int(f['N']), int(f['P']))] = f
require(all(f['bad'] == '0' for f in stage.values()), 'final stages passed the label check')


def share(f):
    return 100 * int(f['draw']) / int(f['positions'])


check(f'{share(stage[(5, 4)]):.2f}\\% with four and {share(stage[(5, 5)]):.1f}\\% with five', '5x5 stage draws')
require(stage[(5, 3)]['draw'] == '0' and stage[(6, 3)]['draw'] == '0', 'no draws with three cats on 5x5 and 6x6')
check(f"none of {int(stage[(6, 3)]['positions']):,} positions with three cats", '6x6 three cats')
check(f"{int(stage[(6, 4)]['draw'])} of {int(stage[(6, 4)]['positions']):,} with four", '6x6 four cats')
check(f"in {stage[(6, 3)]['plies']} and {stage[(6, 4)]['plies']} plies", '6x6 stage, empty board')
require(stage[(6, 3)]['result'] == stage[(6, 4)]['result'] == 'FIRST', '6x6 stages are wins for the player to move')

# opening: the bounded search needs one node to depth 10
tb = {}
for ln in lines('opening_turnbound.txt'):
    m = re.match(r'N=6 P=8 depth +(\d+) \(\w+ win\?\): no  nodes \d+ \(\+(\d+)\)', ln)
    if m:
        tb[int(m.group(1))] = int(m.group(2))
require(all(tb[d] == 1 for d in range(1, 11)) and tb[11] > 1, 'bounded search: one node at every depth to 10')
check('the bounded search needs a single node at every depth to 10', 'text')
ab = {}
for ln in lines('opening_alphabeta.txt'):
    m = re.match(r'N=6 P=8 depth +(\d+) .*\(\+(\d+)\)', ln)
    if m:
        ab[int(m.group(1))] = int(m.group(2))
require(10000 <= ab[9] < 100000, 'alpha-beta: tens of thousands of nodes at depth 9')
check('tens of thousands of nodes at depth 9 alone', 'text')

# four pieces: the bounded search went two plies deeper in about the same time
def deepest(name):
    out = {}
    for ln in lines(name):
        m = re.match(r'N=5 P=4 depth +(\d+) \(\w+ win\?\): no  nodes \d+ \(\+\d+\)  ([\d.]+)s', ln)
        if m:
            out[int(m.group(1))] = float(m.group(2))
    return out


plain5, bound5 = deepest('forward_four_pieces.txt'), deepest('forward_four_pieces_turnbound.txt')
require(max(bound5) - max(plain5) == 2 and abs(bound5[max(bound5)] / plain5[max(plain5)] - 1) < 0.15,
        'boop(5,4): bounded search two plies deeper in about the same time')
check('which let the search go two plies deeper in about the same time', 'text')

# bot game lengths
lengths = []
for ln in lines('ladder.txt'):
    m = re.search(r'avg length ([\d.]+) plies', ln)
    if m and 'games=1500' not in ln:
        lengths.append(float(m.group(1)))
for ln in lines('greedy.txt'):
    m = re.match(r'N=6 P=8 .*avg length of decided games ([\d.]+) plies', ln)
    if m:
        lengths.append(float(m.group(1)))
check(f'{round(min(lengths))} to {round(max(lengths))} plies on average', 'bot game lengths, greedy and ladder')

# game records and backward search
summ = lines('game_records_depth3_summary.txt')[0]
m = re.match(r'selfplay depth=3 games=(\d+): first (\d+), second (\d+), loops (\d+)', summ)
played, decided = int(m.group(1)), int(m.group(2)) + int(m.group(3))
check(f'Of {played} self-play games at depth 3', 'records: games played')
g6 = {}
for ln in lines('backward.txt'):
    p = ln.split()
    if len(p) == 8 and p[0] == '6':
        g6[int(p[1])] = (p[2], int(p[3]))
run = 0
while g6.get(run + 1, ('',))[0] == 'PROVED':
    run += 1
require(run == 5 and g6[6][0] == 'BUDGET' and g6[15] == ('PROVED', 7), 'game 6: run of 5, limit at 6, win in 7 at 15')
check('In game 6, for instance, the final run is 5 plies long, the search ran out of time at 6 plies from the end, '
      'and it proved a win in 7 plies at 15', 'text')

# Fig. 3 (line.c output for game 20)
fig = '\n'.join(lines('missed_win_game20.txt'))
require('winning first moves: cat b3; cat c2;' in fig, 'game 20: a cat on b3 or c2 wins')
require('forced win in 5 plies' in fig, 'game 20: win in five')
require('move played: kitten on c2' in fig, 'game 20: the bot played a kitten on c2')
require('1. X: cat on b3' in fig and '2. O: kitten on c6' in fig and '3. X: cat on a3' in fig, 'game 20: main line')
require('winning moves here: cat b4 (wins at once); cat e1 (wins at once);' in fig, 'game 20: double threat b4, e1')
require('cats in all: xX 4, oO 0' in fig, 'game 20: light has no cats')
check('wins in five plies with a cat on the ringed square, b3, or on c2', 'Fig. 3 caption')
check('The bot played a kitten on c2', 'Fig. 3 caption')
check('at either end, b4 or e1', 'Fig. 3 caption')
# Fig. 3: every reply to the cat on b3, and the moves that keep the win after it
replies = {}
block = False
for ln in lines('missed_win_game20.txt'):
    if ln.startswith('after cat on b3:'):
        block = True
        n_replies = int(re.search(r': (\d+) replies', ln).group(1))
        continue
    if block and ln.startswith('  ') and ':' in ln:
        mv, wins = ln.strip().split(':', 1)
        replies[mv] = {w.strip() for w in wins.split(';') if w.strip()}
    elif block:
        block = False
require(n_replies == 27 and len(replies) == 27, 'Fig. 3: light has 27 replies to the cat on b3')
fails = sorted(mv for mv, w in replies.items() if 'cat a3' not in w)
require(fails == ['kitten on a3', 'kitten on c3', 'kitten on e1', 'kitten on e5'], 'Fig. 3: a cat on a3 fails against four replies')
require(all('cat a4' in replies[mv] for mv in fails), 'Fig. 3: a cat on a4 wins against those four')
require('cat a3' in replies['kitten on c6'], 'Fig. 3: a cat on a3 wins after a kitten on c6')
check('Against 23 of light\'s 27 replies to the cat on b3, a cat on a3 keeps the win; against a kitten on a3, c3, e1 or e5, a cat on a4 does', 'Fig. 3 caption')
# game 8: the reversal
g8 = '\n'.join(lines('missed_win_game8.txt'))
parts = g8.split('position ')[1:]
require(len(parts) == 2, 'game 8: two positions')
require('forced win in 5 plies' in parts[0] and 'winning first moves: cat b2;' in parts[0]
        and 'move played: kitten on a3, line removed' in parts[0] and 'cats in all: xX 6, oO 8' in parts[0],
        'game 8, 8 plies left: win in five only with a cat on b2; the bot placed a kitten on a3, removing a line')
require('forced win in 7 plies' in parts[1] and 'winning first moves: cat d4;' in parts[1]
        and 'move played: cat on d4' in parts[1] and 'cats in all: xX 8, oO 8' in parts[1],
        'game 8, 7 plies left: final stage, win in seven only with a cat on d4, which was played')
require([ln.split()[3] for ln in lines('game_records_depth3.txt') if ln.startswith('G 8 ')] == ['58'], 'game 8 lasted 58 plies')
check('Game 8 shows such a reversal: with eight plies left, the first player could force a win in five plies only with a cat on b2, '
      'but the bot placed a kitten on a3, completing a line that gave it its last two cats and took the game into the final '
      'stage, after which the second player had a forced win in seven plies, beginning only with a cat on d4, which it played',
      'game 8 text')
after = [ln.split() for ln in lines('after_missed_wins.txt')]
require(sum(1 for x in after if x[3] == 'WIN') == 1, 'one missed win handed the opponent a forced win')
check('one handed the opponent a forced win', 'text')
# game 27: the second reversal
g27 = '\n'.join(lines('missed_win_game27.txt')).split('position ')[1:]
require(len(g27) == 2, 'game 27: two positions')
require('forced win in 5 plies' in g27[0] and 'winning first moves: cat b5;' in g27[0] and 'move played: cat on b2' in g27[0],
        'game 27, 10 plies left: win in five only with a cat on b5; the bot placed a cat on b2')
require('forced win in 9 plies' in g27[1] and 'winning first moves: cat b3;' in g27[1] and 'move played: cat on b3' in g27[1],
        'game 27, 9 plies left: win in nine only with a cat on b3, which was played')
require([ln.split()[3] for ln in lines('game_records_depth3.txt') if ln.startswith('G 27 ')] == ['62'], 'game 27 lasted 62 plies')
check('Game 27 shows another: after ply 52 of 62, the first player could force a win in five plies only with a cat on b5, '
      'but the bot placed a cat on b2, after which the second player had a forced win in nine plies, beginning only with a '
      'cat on b3, which it played', 'game 27 text')
ten = [ln.split() for ln in lines('after_missed_wins_10.txt')]
require(sum(1 for x in ten if x[3] == 'WIN') == 1 and [x[0] for x in ten if x[3] == 'WIN'] == ['27'],
        'the ten-ply follow-up finds one new reversal, in game 27')
check('and in one the opponent now has a forced win in nine', 'text')
# the cycle in the final stage of game 8
cyc = '\n'.join(lines('final_stage_cycle.txt'))
k5 = [ln.split()[2] for ln in lines('game_records_depth3.txt') if ln.startswith('8 5 ')][0]
require(cyc.count('immediate win available: no') == 4 and 'position equals the first exactly: yes' in cyc,
        'cycle: no immediate win on the way, and the position recurs exactly')
require(f'{k5} WIN 5 ' in cyc and ' LOSS 8 ' in cyc, 'cycle: a win in five for the player to move, a loss in eight after b6')
require(int([ln.split()[3] for ln in lines('game_records_depth3.txt') if ln.startswith('G 8 ')][0]) - 5 == 53,
        'cycle: the position after ply 53 of game 8')
cats_line = [ln for ln in lines('missed_win_game8.txt') if 'cats in all: xX 8, oO 8' in ln]
require(len(cats_line) > 0, 'game 8 is in the final stage after ply 51')
check('the second player could place a cat on b6, pushing the first player\'s cat on a5 off the board, and the first '
      'player could answer with a cat on a5, pushing the cat on b6 off in turn', 'cycle text')
check('Yet the second player had a forced win in five plies there, and after the cat on b6 the first player faced a '
      'forced loss within eight', 'cycle text')
# Proposition 2: the condition N^2 > 5(P-1) holds for boop(6,8) and fails for the 4x4 board with five cats
require(6 * 6 > 5 * 7 and not 4 * 4 > 5 * 4, 'the condition of Proposition 2')
check('on the $4\\times4$ board with five cats a player, where $16<20$', 'Proposition 2 text')
check('Every game ends with a final run of positions won in 5, 4, 3, 2 and 1 plies', 'final runs (asserted by make_tables.py)')
P8 = 8
check(f'{(P8 + 1) * (P8 + 2) // 2 - (P8 + 1)} with $a\\ne b$ and {P8 + 1} with $a=b$', 'pairs of layers')
L20 = [int(ln.split()[3]) for ln in lines('game_records_depth3.txt') if ln.startswith('G 20 ')][0]
key41 = [ln.split()[2] for ln in lines('game_records_depth3.txt') if ln.startswith('20 41 ')][0]
require(key41 == fig.split()[1].rstrip(','), 'Fig. 3 shows the position 41 plies before the end of game 20')
check(f'after ply {L20 - 41}', 'Fig. 3: plies played before the position')
# the layered solution of boop(5,4)
summ = lines('retro_5x5_4pieces.txt')
reach = summ[[i for i, ln in enumerate(summ) if ln.startswith('reachable from')][0] + 1]
rf = dict(x.split('=', 1) for x in reach.split() if '=' in x)
require(rf['result'] == 'FIRST' and rf['firstmoves'] == '6(w1/l0/d5)', 'boop(5,4): first player wins; 1 first move wins, 5 draw')
check('each of the other five distinct first placements leads to a draw, and none loses', 'boop(5,4) first moves')
pv = lines('retro_5x5_4pieces_pv.txt')
pv = [pv[0]] + [re.sub(r'^(ply \d+:) \S+ \d \d, (\w+) to move, plays ', r'\1 \2 plays ', ln) for ln in pv[2:]]   # without the positions
require(pv[0] == f"empty board: WIN {rf['plies']} for the first player; rules: the line first (bga)" and pv[1].startswith('ply 1: first plays x:c3 '),
        'the line of play opens with a kitten in the centre, c3')
check('and only by placing the first kitten in the center', 'boop(5,4): the winning first move')
ret = [x for x in pv if '(a cat returns)' in x]
require(len(ret) == 1 and ret[0].split()[2] == 'second', 'the loser (second player) returns a cat once')
grads = [x for x in pv if '(a kitten graduates)' in x]
last = grads[-1].split()
require(last[2] == 'second' and sum(x.split()[2] == 'second' for x in grads) == 4
        and sum(x.split()[2] == 'first' for x in grads) == 4, 'each player graduates four kittens in the line of play')
require(int(pv[-1].split()[1].rstrip(':')) - int(last[1].rstrip(':')) == 3 and re.search(r': first plays \S+ and wins$', pv[-1]),
        'the first player wins three plies after the second graduates its last kitten')
check('the first player wins three plies after the second graduates its last kitten', 'line of play text')
check('the loser once returns a cat rather than graduate a kitten', 'line of play text')
samp = [ln.split()[0] for ln in lines('retro_5x5_4pieces_samples.txt')]
by_layer = collections.Counter(int(k, 16) >> 75 for k in samp)
require(len(samp) == 1000 and len(by_layer) == 25 and set(by_layer.values()) == {40}, '1,000 samples, 40 from each layer')
check('40 from each layer', 'forward check text')
chk = [ln for ln in summ if ln.startswith('check:')][0]
require('bad=0' in chk, 'boop(5,4) check pass: no position inconsistent with its successors')
rep = lines('retro_5x5_4pieces_replication.txt')
require(rep[-1] == 'identical: yes' and len([x for x in rep if re.match(r'\(\d,\d\) [0-9a-f]{16} [0-9a-f]{16}$', x)]) == 25
        and all(x.split()[1] == x.split()[2] for x in rep if re.match(r'\(\d,\d\) ', x)), 'replication: 25 identical tables')
check('all 25 checksums, of which we recorded the first 64 bits, agree', 'replication text')
sums = {tuple(ln.split()[:2]): ln.split()[2:] for ln in lines('retro_5x5_4pieces_sha256.txt') if not ln.startswith('#')}
require(len(sums) == 50 and all(len(v) == 2 and re.fullmatch('[0-9a-f]{64}', v[1]) for v in sums.values()), '50 full checksums')
require(all(sums['bga', x.split()[0]][1].startswith(x.split()[1]) for x in rep if re.match(r'\(\d,\d\) ', x)), 'which begin as the replication\'s')
require(all(sum(int(v[0]) for (r, _), v in sums.items() if r == rules) == 141902811 for rules in ('bga', 'rulebook')), 'and cover every candidate')
check('All 50 tables, 25 for the line first and 25 for the choice', 'independent solution text')
rs = lines('retro_resume_5x5_3.txt')
require(rs[0].startswith('runs: ') and rs[-1] == 'identical: yes', 'boop(5,3) stopped and resumed gives the same values')
check(f'A solution of \\bp{{5}}{{3}} that stopped and resumed {int(rs[0].split()[1]) - 1} times', 'resume test text')
# the printed rules, by the certificate checker's statement of the rules (certificates/check_certificate.py)
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'certificates')]
from check_certificate import Boop  # noqa: E402
from keys import canonical, text    # noqa: E402
FLIP = str.maketrans('xXoO', 'oOxX')
real = Boop(6, 8)


def turns(board, cats, may_choose):
    """Every turn of x: (move, None if it wins, else the position from the opponent's side)."""
    return [(mv, q and (q[0].translate(FLIP), q[1][::-1])) for mv, q in real.turns(board, cats, 'x', may_choose)]


def wins_at_once(board, cats):
    return [mv for mv, q in turns(board, cats, False) if q is None]


L77 = [int(ln.split()[3]) for ln in lines('game_records_depth3.txt') if ln.startswith('G 77 ')][0]
key77 = [ln.split()[2] for ln in lines('game_records_depth3.txt') if ln.startswith('77 2 ')][0]
board77, mine, theirs = text(key77, 6).split()
board77, cats77 = board77.replace('/', ''), (int(mine), int(theirs))
require(text(key77, 6) == '..X..O/....../..X..X/....../X...OX/..xOX. 6 7', 'Fig. 4 shows the position two plies before the end of game 77')
check(f'after ply {L77 - 2}, dark to move', 'Fig. 4: plies played before the position')
check('game 77 of the depth-3 records, two plies before its end', 'Fig. 4 caption')
require(wins_at_once(board77.translate(FLIP), cats77[::-1]) == ['X:f3'], 'Fig. 4: light threatens a cat on f3, its only win')
require(all(q is not None and wins_at_once(*q) for _, q in turns(board77, cats77, False)),
        'Fig. 4: with the line first, every turn of dark\'s loses at once')
require([mv for mv, _ in turns(board77, cats77, False) if mv.startswith('x:f3')] == ['x:f3-f4,f3,f2'],
        'Fig. 4: with the line first, a kitten on f3 costs the line f2, f3, f4')
held = [mv for mv, q in turns(board77, cats77, True) if q is not None and not wins_at_once(*q)]
require(held and all(mv.startswith('x:f3-') for mv in held) and 'x:f3-c6' in held,
        'Fig. 4: with the choice, only a kitten on f3 holds, for instance taking back the cat on c6')
fig4 = {ln.split()[0]: ' '.join(ln.split()[4:]) for ln in lines('rules/figure4.txt') if not ln.startswith('#')}
require(fig4.pop('x:f3-f4,f3,f2') == fig4.pop('x:f3-f3') == 'win 1' and fig4.pop('x:f3-c4') == 'win 7', 'Fig. 4: what loses')
require(len(fig4) == 6 and set(fig4.values()) == {'open 7'} and sum(mv in ('x:f3-f4', 'x:f3-f2') for mv in fig4) == 2,
        'Fig. 4: after the cat on c6 and five other pieces, two of them from the line, no win within seven plies')
check('The same holds if dark takes back any of five other pieces, two of them from the line; if it takes back the cat on c4 light wins in seven plies, and if it takes back the kitten light wins at once', 'Fig. 4 caption')
check('Only a dark kitten there prevents it', 'Fig. 4 caption')
loops = [ln.strip() for ln in lines('loop_positions.txt')]
check(f'distinct positions, {len({canonical(text(k, 6)) for k in loops})} up to symmetry', 'loop positions up to symmetry')
seats = [ln.split() for ln in lines('rules/seats.txt') if not ln.startswith('#')]
check('In 1,000 other games between bots of depth 3', 'rules/bots.txt')
bots = [ln for ln in lines('rules/bots.txt') if 'selfplay depth=3' in ln]
require(len(bots) == 2 and all('games=1000:' in ln for ln in bots), 'rules/bots.txt: 1,000 games at depth 3 under each rule set')
check('in 2,000 games of the greedy bot', 'rules/frequency.txt')
require(any(ln.startswith('boop(6,8) greedy: 2000 games') for ln in lines('rules/frequency.txt')), 'rules/frequency.txt: 2,000 games')
check(f'before ply {2 * 8 - 1}, when a player\'s eighth piece can first come down', 'the first player\'s eighth turn')
check('one is a win in three plies with the choice, the other no longer a win in five', 'missed wins with the choice (asserted by make_tables.py)')
share = {}
for ln in lines('rules/bots.txt'):
    m = re.search(r'of turns\), in \d+ games \(([\d.]+)%\)', ln)
    if m and 'turns ending with both' in ln:
        share[len(share)] = float(m.group(1))
require(len(share) == 4 and 33 <= min(share.values()) and max(share.values()) <= 52, 'the case arises in a third to a half of the games of depths 2 and 3')
check('in a third to a half of the games between bots that search two or three plies', 'conclusion')
rules_lines = open(os.path.join(HERE, '..', 'certificates', 'check_certificate.py')).read()
n_lines = len(rules_lines[rules_lines.index('class Boop:'):rules_lines.index('def read(path)')].rstrip().splitlines())
check(f'{n_lines} lines of Python', 'the statement of the rules in the certificate checker')
print(f'{failed} check(s) failed' if failed else 'all checks passed')
sys.exit(1 if failed else 0)
