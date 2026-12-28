"""What follows in the position of Fig. 4 if the player to move puts a kitten on f3 and, as the printed rules allow, takes
back each of the pieces in turn: searched to seven plies by both engines, which must agree.

Usage: python3 -I scripts/figure4.py KCLASS SECOND > results/rules/figure4.txt
with src/kclass.c built with -DRULEBOOK, and src/second.c.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path[:0] = [HERE]
from keys import text                              # noqa: E402
from make_benchmark import WORD, records, to_key, turns  # noqa: E402

kclass, second = sys.argv[1:3]
position = text(records(os.path.join(HERE, '..', 'results'))[77, 2], 6)
after = [(move, q) for move, q in turns(position, 6, 8, 'rulebook') if move.startswith('x:f3-')]
one = subprocess.run([kclass, '6', '8', '7', '100000000000', '100000', '20'], input=''.join(to_key(q, 6) + '\n' for _, q in after),
                     capture_output=True, text=True, check=True).stdout.splitlines()
two = subprocess.run([second, '6', '8', 'search', 'rulebook', '7', '20'], input=''.join(q + '\n' for _, q in after),
                     capture_output=True, text=True, check=True).stdout.splitlines()
print(f'''# Fig. 4: {position}, the player to move (x) puts a kitten on f3.
# Columns: move, position from the opponent's side, value for the opponent, who moves next: win D or loss D if a player
# can force a win within seven plies, else open 7. Found by src/kclass.c and src/second.c alike.''')
for (move, q), a, b in zip(after, one, two):
    verdict, depth, full = a.split()[1:4]
    value = (WORD[verdict], depth if verdict in ('WIN', 'LOSS') else full)
    if value != tuple(b.split()[3:5]):
        sys.exit(f'the engines differ after {move}: {value}, {b}')
    print(move, q, *value)
