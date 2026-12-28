"""Tests the playbook checker of src/second.c: it must accept the certificates and refuse every damaged one, false
claim, empty file and malformed argument, with a message and never by crashing.

Usage: python3 -I scripts/test_second.py ./second certificates
"""
import subprocess
import sys

program, folder = sys.argv[1:3]
failures = 0


def run(args, text):
    r = subprocess.run([program, *args], input=text, capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr).strip().split('\n')[-1]


def accepts(what, args, text):
    global failures
    code, last = run(args, text)
    ok = code == 0 and last.startswith('PROVED')
    failures += not ok
    print('accepts ' if ok else 'WRONGLY REFUSES', what, '' if ok else last)


def refuses(what, args, text):
    global failures
    code, last = run(args, text)
    ok = code == 1 and 'PROVED' not in last              # a crash ends with a negative code
    failures += not ok
    print('refuses ' if ok else 'WRONG', f'{what}: {last}' if ok else f'{what}: exit {code}, {last}')


def file(name):
    return open(f'{folder}/{name}.txt').read()


def rows(text):
    lines = text.split('\n')
    k = next(i for i, l in enumerate(lines) if l and l[0] != '#')
    return lines[:k], [l for l in lines[k:] if l]


def join(head, body):
    return '\n'.join(head + body) + '\n'


win, hold, delay = file('boop-5x5-3-either'), file('boop-3x3-3-first'), file('boop-5x5-3-delay')
WIN, HOLD, DELAY = (['5', '3', 'check', 'either'], ['3', '3', 'check', 'either', 'hold'], ['5', '3', 'check', 'either'])
accepts('the win of boop(5,3)', WIN + ['win'], win)
accepts('the draw of boop(3,3) for the first player', HOLD, hold)
accepts('the draw of boop(3,3) for the second player', HOLD[:3] + ['either2', 'hold'], file('boop-3x3-3-second'))
accepts('no win of boop(5,3) within 14 plies', DELAY + ['14'], delay)
accepts('no win of boop(5,3) within 1 ply', DELAY + ['1'], delay)

# false claims, bounds at the edge of what a byte holds, and words that are no claim
for d in ('15', '16', '250', '254', '255', '256', '257', '300', '1000', '1001', '65536', '4294967310', '0', '-1', '14x', '1e3', ' 14', '', 'wins', 'Win'):
    refuses(f'"{d}" for the 14 plies of boop(5,3)', DELAY + [d], delay)
# nothing to check
for d in ('win', 'hold', '1', '14', '250', '254', '255', '256', '1000'):
    refuses(f'an empty file, asked for {d}', DELAY + [d], '')
head, body = rows(delay)
refuses('a file with a header only', DELAY + ['14'], join(head, []))
refuses('a header only that names the second player', HOLD, '# player: second\n')
# rows that are missing, repeated or changed
refuses('a missing row of a delay', DELAY + ['14'], join(head, body[:7] + body[8:]))
refuses('a row for too few plies', DELAY + ['14'], join(head, [body[0].replace('13 ', '11 ', 1)] + body[1:]))
head, body = rows(win)
refuses('a missing first row, the start', WIN + ['win'], join(head, body[1:]))
refuses('a missing row', WIN + ['win'], join(head, body[:-1]))
refuses('a row given twice', WIN + ['win'], join(head, body + body[-1:]))
refuses('a start that is not listed', WIN + ['win', '...../...../..O../...../..... 0 1'], win)
refuses('a start that is no position', WIN + ['win', '...../...../...../..... 0 0'], win)
refuses('plies that do not fall', WIN + ['win'], join(head, [body[0].replace('15 ', '13 ', 1)] + body[1:]))
refuses('a file for another board', ['6', '3', 'check', 'either', 'win'], win)
refuses('a file for another number of pieces', ['5', '4', 'check', 'either', 'win'], win)
# things not written as they should be
f = body[0].split()
for what, k, new in (('a move with another letter', 4, '?' + f[4][1:]), ('a move without its colon', 4, f[4].replace(':', '.')),
                     ('a column off the board', 4, f[4][:2] + 'f' + f[4][3:]), ('a row off the board', 4, f[4][:3] + '6'),
                     ('row 0', 4, f[4][:3] + '0'), ('half a square', 4, f[4][:3]), ('text after the move', 4, f[4] + '!'),
                     ('two pieces removed', 4, f[4] + '-a1,b1'), ('an unfinished removal', 4, f[4] + '-'),
                     ('four pieces removed', 4, f[4] + '-a1,b1,c1,d1'), ('a sixth field', 4, f[4] + ' x'),
                     ('plies below zero', 0, '-15'), ('plies that are no number', 0, '15a'), ('too many plies', 0, '1001'),
                     ('too many cats', 2, '4'), ('cats that are no number', 3, 'o'),
                     ('a board with a square too many', 1, f[1] + '.'), ('a board with a slash moved', 1, f[1][:4] + '/' + f[1][4] + f[1][6:]),
                     ('a board with another letter', 1, 'z' + f[1][1:]), ('more kittens than a player has', 1, 'xxxx.' + f[1][5:])):
    g = list(f)
    g[k] = new
    refuses(what, WIN + ['win'], join(head, [' '.join(g)] + body[1:]))
refuses('an overlong line', WIN + ['win'], join(head, [body[0] + ' ' * 300] + body[1:]))
text = hold.replace(' x:', ' ?:')
refuses('kittens written with a question mark', HOLD, text)
for what, args in (('a board of 7', ['7', '3', 'check', 'bga', 'win']), ('a board of 5x', ['5x', '3', 'check', 'bga', 'win']),
                   ('two pieces', ['5', '2', 'check', 'bga', 'win']), ('unknown rules', ['5', '3', 'check', 'both', 'win']),
                   ('an unknown mode', ['5', '3', 'prove', 'bga', 'win']), ('no claim', ['5', '3', 'check', 'bga']),
                   ('a search of 0 plies', ['5', '3', 'search', 'bga', '0']), ('a search of 64 plies', ['5', '3', 'search', 'bga', '64'])):
    refuses(what, args, win)
print('the second engine\'s checker passes' if not failures else f'{failures} WRONG')
sys.exit(1 if failures else 0)
