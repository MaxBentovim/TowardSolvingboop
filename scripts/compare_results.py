"""Compares regenerated outputs with the archived ones, ignoring running times.

Every output that reproduce.sh writes in the chosen mode must exist in both folders. Deterministic
outputs must then agree line for line once times are removed.

Outputs of runs with a time or node limit can legitimately differ on another machine: a search stops at
another depth, or a sampled position is settled in one run and left open in the other. For these the
script compares what the two runs say about the same thing, and reports how much they share:
  - forward searches (wsolve, wsolve2, dfpn2): the verdict at every depth that both runs completed.
    The opening search with the turn bound, the paper's headline result, must have completed every
    depth from 1 to 18;
  - sampled or listed positions (ssample, kclass, retreat): each line must name the same position
    (the samplers' positions are listed by key in the *_keys.txt files, which must agree exactly);
    where both runs settled a position, the verdict and its depth must agree, and where one run
    settled it at depth D, the other must not have searched D plies in full without settling it.
A disagreement, a missing output or a comparison with nothing in common is a failure. Node counts at a
common depth are reported, not required to agree, since they depend on how the C library's qsort
orders moves with equal scores.

Usage: python3 -I scripts/compare_results.py results results-new [quick|full]
"""
import os
import re
import sys

OLD, NEW = sys.argv[1], sys.argv[2]
MODE = sys.argv[3] if len(sys.argv) > 3 else 'quick'
QUICK = ['crosscheck.txt', 'count_positions.txt', 'exact_full.txt', 'exact_final_stage.txt', 'forward_small.txt',
         'forward_small_turnbound.txt', 'first_moves.txt', 'dfpn_small.txt', 'greedy.txt', 'missed_wins_scan.txt',
         'missed_win_game20.txt', 'missed_win_game8.txt', 'missed_win_game27.txt', 'after_missed_wins.txt',
         'ordering_history.txt', 'final_stage_cycle.txt', 'seven_cats_check.txt',
         'final_stage_uniform_6x6_keys.txt', 'final_stage_uniform_5x5_4cats_keys.txt',
         'final_stage_uniform_5x5_5cats_keys.txt', 'final_stage_strata_6x6_keys.txt', 'retro_small.txt',
         'retro_resume_5x5_3.txt']
FULL = QUICK + ['forward_four_pieces.txt', 'forward_four_pieces_turnbound.txt', 'opening_turnbound.txt',
                'opening_alphabeta.txt', 'opening_refined.txt', 'opening_random_order.txt', 'opening_dfpn.txt',
                'dfpn_settings.txt', 'ladder.txt', 'loops.txt', 'final_stage_uniform_6x6.txt',
                'final_stage_uniform_5x5_4cats.txt', 'final_stage_uniform_5x5_5cats.txt',
                'final_stage_strata_6x6.txt', 'game_records_depth3.txt', 'game_records_depth3_summary.txt',
                'backward.txt', 'dfpn_vs_alphabeta.txt', 'loop_positions_quick.txt', 'loop_positions_deep.txt',
                'after_missed_wins_10.txt', 'retro_5x5_4pieces.txt', 'retro_5x5_4pieces_pv.txt', 'retro_proofs.txt',
                'retro_5x5_4pieces_samples.txt', 'retro_5x5_4pieces_kclass.txt', 'retro_5x5_4pieces_forward_check.txt']
REQUIRED_DEPTHS = {'opening_turnbound.txt': set(range(1, 19))}
# outputs that a release check requires in full: every run of the ordering experiment, and a verdict
# for every position of the follow-ups at least as deep as the archived one
REQUIRED_FULL = {'ordering_history.txt', 'after_missed_wins.txt', 'after_missed_wins_10.txt'}
DEPTH_FILES = {'forward_four_pieces.txt', 'forward_four_pieces_turnbound.txt', 'opening_alphabeta.txt',
               'opening_refined.txt', 'opening_random_order.txt', 'opening_dfpn.txt', 'opening_turnbound.txt',
               'dfpn_settings.txt', 'forward_small.txt', 'forward_small_turnbound.txt', 'dfpn_small.txt',
               'ordering_history.txt'}
POSITION_FILES = {'final_stage_strata_6x6.txt', 'final_stage_uniform_6x6.txt',
                  'final_stage_uniform_5x5_4cats.txt', 'final_stage_uniform_5x5_5cats.txt',
                  'backward.txt', 'loop_positions_quick.txt', 'loop_positions_deep.txt', 'after_missed_wins.txt',
                  'after_missed_wins_10.txt', 'retro_5x5_4pieces_kclass.txt'}
# outputs of the layered solver: values, distances and their statistics are deterministic; the numbers of
# passes and evaluations depend on the threads' timing and on where a run stopped, and are skipped
RETRO_FILES = {'retro_small.txt', 'retro_5x5_4pieces.txt', 'retro_resume_5x5_3.txt'}
# a comparison of sampled positions with a forward search under time limits: the new run must find no
# disagreement, though how many positions its searches settle can differ
ZERO_DISAGREEMENTS = {'retro_5x5_4pieces_forward_check.txt'}
LAST_FIELD_IS_TIME = POSITION_FILES | {'missed_wins_scan.txt'}
SETTLED = {'WIN', 'LOSS', 'PROVED'}
STATUS = re.compile(r'^[A-Z]{3,}$')
VERDICT = re.compile(r'^(?:(N=\d+ P=\d+) )?depth +(\d+) \((?:first|second) win\?\): (no|YES)\b(.*)$')


def norm(name, ln):
    if name in RETRO_FILES:
        if ln.startswith(('  pair {', 'solve:', 'runs', 'DONE', 'pairs, in the order')):
            return None
        # two lines that versions before 1.6 did not print, when boop(5,4) was solved; reproduce_checks.sh compares them
        if name == 'retro_5x5_4pieces.txt' and ln.startswith(('rules:', 'distinct successors:')):
            return None
        ln = re.sub(r'; index built in [\d.]+s', '', ln)
        ln = re.sub(r' \([\d.]+s\):', ':', ln)
    ln = re.sub(r' time=[\d.]+', '', ln)
    ln = re.sub(r'  [\d.]+s$', '', ln)
    ln = re.sub(r'[;,] [\d.]+s$', '', ln)
    ln = re.sub(r', [\d.]+s\)?$', '', ln)
    if name in LAST_FIELD_IS_TIME and ln.strip():
        ln = ln.rsplit(' ', 1)[0]
    elif re.match(r'^[0-9a-f]{32} [A-Z]+ \d+ \d+ \d+ [\d.]+$', ln):
        ln = ln.rsplit(' ', 1)[0]                     # a kclass line inside another output: drop its time
    return ln.rstrip()


def verdicts(lines):
    """{(settings header, variant, depth): (verdict, rest of line)} for every completed depth."""
    out, header = {}, ''
    for ln in lines:
        m = VERDICT.match(ln.strip())
        if m:
            out[(header, m.group(1) or '', int(m.group(2)))] = (m.group(3), m.group(4).strip())
        elif ln.strip() and not ln[0].isspace() and not ln.startswith(('RESULT', 'N=', 'depth')):
            header = ln.strip()                        # a settings line between runs (eps=..., HISTORY_EDIT=...)
    return out


def compare_depths(name, a, b):
    va, vb = verdicts(a), verdicts(b)
    common = sorted(set(va) & set(vb))
    wrong = [k for k in common if va[k][0] != vb[k][0]]
    counts = sum(1 for k in common if va[k][1] != vb[k][1])
    msg = f'{len(common)} of {len(va)} archived depths in common, verdicts agree at {len(common) - len(wrong)}'
    if counts:
        msg += f', node counts differ at {counts}'
    if wrong:
        return 'disagree', msg
    if not common:
        return 'no coverage', msg
    need = REQUIRED_DEPTHS.get(name)
    if need is not None:
        have = {k[2] for k in vb if vb[k][0] == 'no'}
        missing = sorted(need - have)
        if missing:
            return 'incomplete', msg + f'; required depths not completed: {missing}'
    return ('agree' if len(common) == len(va) else 'partial'), msg


def split_status(ln):
    """(identity fields, status, depth of the verdict, depth searched in full)."""
    t = ln.split()
    for i, x in enumerate(t):
        if STATUS.match(x):
            D = int(t[i + 1]) if i + 1 < len(t) and t[i + 1].isdigit() else 0
            dl = int(t[i + 2]) if i + 2 < len(t) and t[i + 2].isdigit() else 0
            return t[:i], x, D, dl
    return t, '', 0, 0


def compare_positions(a, b):
    """Lines are matched by the position they name where every line names a different one (game and
    plies left, or a key); otherwise, as for the samplers, line by line, and the counts must agree."""
    ra, rb = [split_status(x) for x in a], [split_status(y) for y in b]
    ida, idb = [tuple(r[0]) for r in ra], [tuple(r[0]) for r in rb]
    extra = ''
    if len(set(ida)) == len(ida) and len(set(idb)) == len(idb):
        da, db = dict(zip(ida, ra)), dict(zip(idb, rb))
        common = [k for k in ida if k in db]
        pairs = [(da[k], db[k]) for k in common]
        bad_id = 0
        only_a, only_b = len(ida) - len(common), len(idb) - len(common)
        if only_a or only_b:
            extra = f'; {only_a} archived positions not in the new run, {only_b} new ones not archived'
    else:
        if len(a) != len(b):
            return 'disagree', f'{len(a)} archived lines, {len(b)} new lines'
        pairs = list(zip(ra, rb))
        bad_id = sum(1 for x, y in pairs if x[0] != y[0])
        only_a = 0
    bad_v = both = 0
    for (ix, sx, dx, lx), (iy, sy, dy, ly) in pairs:
        if ix != iy:
            continue
        if sx in SETTLED and sy in SETTLED:
            both += 1
            bad_v += (sx, dx) != (sy, dy)
        elif sx in SETTLED and ly >= dx:          # the new run searched the proof's depth in full, found none
            bad_v += 1
        elif sy in SETTLED and lx >= dy:
            bad_v += 1
    sa = sum(1 for r in ra if r[1] in SETTLED)
    sb = sum(1 for r in rb if r[1] in SETTLED)
    shallower = sum(1 for (ix, sx, dx, lx), (iy, sy, dy, ly) in pairs
                    if sx not in SETTLED and sy not in SETTLED and ly < lx)
    msg = (f'{len(a)} positions; settled {sa} archived, {sb} new, {both} in both; {bad_v} verdicts disagree; '
           f'{bad_id} lines name another position; {shallower} open positions searched less deeply' + extra)
    if bad_id or bad_v:
        return 'disagree', msg
    full = both == sa and not shallower and not only_a
    return ('agree' if full else 'partial'), msg


tally = {}
expected = FULL if MODE == 'full' else QUICK
for name in expected:
    if not os.path.isfile(os.path.join(NEW, name)) or not os.path.isfile(os.path.join(OLD, name)):
        where = 'new' if not os.path.isfile(os.path.join(NEW, name)) else 'archived'
        print(f'{"MISSING":<16} {name}: no {where} output')
        tally['missing'] = tally.get('missing', 0) + 1
for name in sorted(os.listdir(NEW)):
    old, new = os.path.join(OLD, name), os.path.join(NEW, name)
    if not (os.path.isfile(new) and os.path.isfile(old)):
        continue
    a = [y for y in (norm(name, x) for x in open(old).read().splitlines()) if y is not None]
    b = [y for y in (norm(name, x) for x in open(new).read().splitlines()) if y is not None]
    if a == b and a:
        status, msg = 'identical', ''
    elif name in ZERO_DISAGREEMENTS:
        ok = 'disagreements: 0' in b
        status, msg = ('agree' if ok else 'disagree'), ('no disagreements' if ok else 'the new run reports disagreements')
    elif name in DEPTH_FILES:
        status, msg = compare_depths(name, a, b)
    elif name in POSITION_FILES:
        status, msg = compare_positions(a, b)
    else:
        same = sum(1 for x, y in zip(a, b) if x == y)
        status, msg = 'disagree', f'{same} of {len(a)} archived lines identical (new file: {len(b)} lines)'
    if status == 'partial' and name in REQUIRED_FULL:
        status = 'incomplete'
    tally[status] = tally.get(status, 0) + 1
    label = {'identical': 'identical', 'agree': 'agrees', 'partial': 'agrees in part', 'disagree': 'DISAGREES',
             'no coverage': 'NO COVERAGE', 'incomplete': 'INCOMPLETE'}[status]
    print(f'{label:<16} {name}' + (f': {msg}' if msg else ''))
failures = sum(tally.get(k, 0) for k in ('disagree', 'no coverage', 'incomplete', 'missing'))
print(', '.join(f'{k} {v}' for k, v in sorted(tally.items())))
print('all outputs agree where they should' if not failures else f'{failures} failure(s)')
sys.exit(1 if failures else 0)
