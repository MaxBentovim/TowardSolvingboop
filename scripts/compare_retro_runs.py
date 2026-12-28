"""Compares two outputs of retro (the layered solver) on everything that does not depend on timing.

Values and distances are deterministic; so are the counts by layer, the histograms, the check and the
reachable and final-stage statistics. The numbers of passes and evaluations are not: with several threads a
thread can see values that another wrote in the same pass, and a run that stops in the middle of a pass and
resumes counts that pass as one that resolved something. Times differ too. Those lines are skipped.

Usage: python3 -I scripts/compare_retro_runs.py OUTPUT_A OUTPUT_B
Prints the lines compared and whether they are identical; exits with status 1 if they differ.
"""
import re
import sys


def keep(path):
    out = []
    for ln in open(path).read().splitlines():
        if ln.startswith(('  pair {', 'solve:', 'runs ', 'DONE', 'pairs, in the order', '#')):
            continue
        ln = re.sub(r'; index built in [\d.]+s', '', ln)
        ln = re.sub(r', [\d.]+s$', '', ln)
        ln = re.sub(r' \([\d.]+s\):', ':', ln)
        out.append(ln)
    return out


a, b = keep(sys.argv[1]), keep(sys.argv[2])
print(f'lines compared: {len(a)} and {len(b)}')
same = a == b
if not same:
    for x, y in zip(a, b):
        if x != y:
            print('  A: ' + x[:200]); print('  B: ' + y[:200])
print('identical: ' + ('yes' if same else 'no'))
sys.exit(0 if same else 1)
