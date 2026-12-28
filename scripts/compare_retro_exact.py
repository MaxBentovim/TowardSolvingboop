"""Compares retro's solutions of the small boards with boop.c's (results/exact_full.txt and
results/exact_final_stage.txt).

retro solves every candidate position, layer pair by layer pair, then marks the positions reachable from
the empty board; boop.c enumerates the reachable positions by breadth-first search and solves those. For
each variant this checks that retro's reachable statistics (positions, edges, wins, losses, draws, the
start's result and length, the first moves' values and both distance histograms) are identical to boop.c's,
and the same for the final stage, where both solve every position. Also checks retro's count of candidate
positions against the exact Burnside count (results/count_positions.txt).

Usage: python3 -I scripts/compare_retro_exact.py RETRO_OUTPUT EXACT_FULL EXACT_FINAL_STAGE COUNT_POSITIONS
"""
import re
import sys

retro_out, exact_full, exact_stage, counts = sys.argv[1:5]


def records(path, tag_lines=False):
    """{(N, P): [summary up to firstmoves, DTM win line, DTM loss line]} from boop.c or retro output."""
    out, lines = {}, open(path).read().splitlines()
    for i, ln in enumerate(lines):
        m = re.match(r'N=(\d+) P=(\d+) (positions=.*?firstmoves=\S+)', ln)
        if m and i + 2 < len(lines) and lines[i + 1].startswith('DTM win:'):
            out.setdefault((int(m.group(1)), int(m.group(2))), []).append(
                [m.group(3), lines[i + 1].strip(), lines[i + 2].strip()])
    return out


full, stage = records(exact_full), records(exact_stage)
bur = {}
for ln in open(counts):
    m = re.match(r'boop\((\d+),(\d+)\) filtered : classes ([\d,]+)', ln)
    if m:
        bur[(int(m.group(1)), int(m.group(2)))] = int(m.group(3).replace(',', ''))

text = open(retro_out).read()
blocks = re.split(r'(?=^retro N=)', text, flags=re.M)
bad = 0
for blk in blocks:
    m = re.match(r'retro N=(\d+) P=(\d+): (\d+) candidate positions', blk)
    if not m:
        continue
    v = (int(m.group(1)), int(m.group(2)))
    cand = int(m.group(3))
    lines = blk.splitlines()
    got = {}
    for i, ln in enumerate(lines):
        mm = re.match(r'N=\d+ P=\d+ (positions=.*?firstmoves=\S+)', ln)
        if mm:
            which = 'stage' if 'final stage' in lines[i - 1] else 'reach'
            got[which] = [mm.group(1), lines[i + 1].strip(), lines[i + 2].strip()]
    checks = [('candidates', cand == bur.get(v)),
              ('reachable vs exact_full', v in full and got.get('reach') == full[v][0])]
    if v in stage:
        checks.append(('final stage vs exact_final_stage', got.get('stage') == stage[v][0]))
    bad_v = [name for name, ok in checks if not ok]
    bad += len(bad_v)
    print(f'boop({v[0]},{v[1]}): candidates {cand:,} (Burnside {bur.get(v, 0):,}); ' +
          '; '.join(f'{name}: {"identical" if ok else "DIFFERENT"}' for name, ok in checks))
print('all identical' if not bad else f'{bad} differences')
sys.exit(1 if bad else 0)
