"""Tests what src/retro.c does with its work folder: it must refuse tables made for other rules or another variant and
files that are not its own, stop with exit code 3 when its check finds a wrong value, and take over a folder of version
1.5, which did not record its rules, only after checking it. A folder that it refuses must stay as it was.

Usage: python3 -I scripts/test_retro.py ./retro_bga ./retro_rulebook        (the second built with -DRULEBOOK)
"""
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

line_first, choice = (os.path.abspath(p) for p in sys.argv[1:3])
top = tempfile.mkdtemp(prefix='test_retro_')
failures = 0


def run(program, folder, *args, variant=('4', '3'), text=''):
    r = subprocess.run([program, *variant, folder, *args], input=text, capture_output=True, text=True)
    return r.returncode, r.stdout, r.stderr


def digest(folder):
    return {name: hashlib.sha256(open(os.path.join(folder, name), 'rb').read()).hexdigest() for name in sorted(os.listdir(folder))}


def expect(what, ok, note=''):
    global failures
    failures += not ok
    print('ok   ' if ok else 'WRONG', what + (f': {note}' if note else ''))


def refuses(what, program, folder, *args, code=1, **more):
    before = digest(folder)
    got, out, err = run(program, folder, *args, **more)
    last = (err.strip() or out.strip()).split('\n')[-1]
    expect(what, got == code and not out and digest(folder) == before, last if got == code else f'exit {got}, {last}')


def numbers(report):
    """A report without the lines and parts that depend on timing or threads."""
    keep = [ln for ln in report.split('\n') if not re.match(r'  pair \{|solve:|runs |DONE', ln)]
    return re.sub(r'(; index built in|,|\() ?[\d.]+s\)?', '', '\n'.join(keep))


def change(folder, name, offset, data):
    with open(os.path.join(folder, name), 'r+b') as f:
        f.seek(offset, 0 if offset >= 0 else 2)
        f.write(data)


def copy(folder, name):
    return shutil.copytree(folder, os.path.join(top, name))


done = os.path.join(top, 'done')
code, report, err = run(line_first, done)
expect('boop(4,3) is solved', code == 0 and report.endswith('DONE\n') and ' bad=0,' in report)
code, other, err = run(choice, os.path.join(top, 'choice'))
expect('and with the choice, with another table', code == 0 and numbers(other) != numbers(report))
code, again, err = run(line_first, done)
expect('a finished folder gives its report again', code == 0 and numbers(again) == numbers(report))

refuses('a finished folder, other rules', choice, done)
refuses('a finished folder, other rules, a query', choice, done, 'query', text='0' * 32 + '\n')
refuses('a finished folder, another variant', line_first, done, variant=('4', '4'))
refuses('a folder that records its rules, to be adopted', line_first, done, 'adopt')

# one pass at a time, up to the check; then one value is changed
steps = os.path.join(top, 'steps')
code, out, err = run(line_first, steps, '0')
refuses('an unfinished folder, a query', line_first, steps, 'query', text='0' * 32 + '\n')
refuses('an unfinished folder, other rules', choice, steps, '0')
while code == 2 and '(phase 2,' not in err:
    code, out, err = run(line_first, steps, '0')
expect('one pass at a time, up to the check', code == 2 and '(phase 2,' in err)
wrong = copy(steps, 'wrong')
table = next(n for n in os.listdir(wrong) if n.startswith('val_1_1_'))
size = os.path.getsize(os.path.join(wrong, table)) // 2
value, = struct.unpack('<H', open(os.path.join(wrong, table), 'rb').read()[2 * (size // 2):][:2])
change(wrong, table, 2 * (size // 2), struct.pack('<H', value + 2))
refuses('a table with one wrong value', line_first, wrong, code=3)
expect('which leaves no summary', not os.path.exists(os.path.join(wrong, 'summary.txt')))
code, out, err = run(line_first, steps)
expect('without that change the check passes', code == 0 and numbers(out) == numbers(report))

# a folder as version 1.5 left it: version 1, and nothing where the rules are now
old = copy(done, 'old')
change(old, 'state.bin', 4, struct.pack('<I', 1))
change(old, 'state.bin', -512, bytes(16))
refuses('a folder of version 1.5', line_first, old)
refuses('a folder of version 1.5, a query', line_first, old, 'query', text='0' * 32 + '\n')
refuses('a folder of version 1.5, adopted under the other rules', choice, old, 'adopt', code=3)
code, out, err = run(line_first, old, 'adopt', '2')
expect('adopted under its own rules', code == 0 and numbers(out) == numbers(report))
code, out, err = run(line_first, old)
expect('and used from then on', code == 0 and numbers(out) == numbers(report))

alien = copy(done, 'alien')
change(alien, 'state.bin', 0, b'word')
refuses('a state.bin of another program', line_first, alien)
short = copy(done, 'short')
os.truncate(os.path.join(short, 'state.bin'), 1000)
refuses('a state.bin cut short', line_first, short)

new = os.path.join(top, 'new')
for args, variant in ((['abc'], ('4', '3')), (['10', '0'], ('4', '3')), (['10', '65'], ('4', '3')), (['10', '2x'], ('4', '3')), ([], ('7', '3')),
                      ([], ('4', '7')), ([], ('3', '5')), ([], ('4x', '3')), (['query'], ('4', '3')), (['adopt'], ('4', '3')), (['pv', '1'], ('4', '3'))):
    code, out, err = run(line_first, new, *args, variant=variant)
    expect(f'refuses {" ".join(variant)} FOLDER {" ".join(args)}'.rstrip(), code == 1 and not os.path.exists(new), err.strip().split('\n')[-1])
shutil.rmtree(top)
print('the layered solver\'s safeguards pass' if not failures else f'{failures} WRONG')
sys.exit(1 if failures else 0)
