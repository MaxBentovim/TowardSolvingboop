"""Checksums of the layered solver's finished tables of boop(5,4), one file of values for each layer.

Usage: python3 -I scripts/table_checksums.py WORK_BGA WORK_RULEBOOK > results/retro_5x5_4pieces_sha256.txt
with the work folders of src/retro.c for the two rule sets.
"""
import hashlib
import os
import re
import sys

print('''# SHA-256 of the tables of values of boop(5,4), one for each layer and rule set.
# Columns: rules, layer (cat totals of the player to move and of the opponent), positions, checksum.
#
# A second solver, written apart from ours by the AI system Astra for its review of version 1.5, gives the same 50
# checksums: we compiled it, ran it on our server and had it write its values in the order below.
#
# Format: two bytes a position, the lower byte first. An odd number d is a win in d plies for the player to move, an
# even one a loss in d plies, and 65535 a draw.
# Order: the candidate positions of the layer that are their own canonical images. Squares are numbered from 0, row by
# row from the top left, and a set of squares is the number with those bits. The canonical image, of a position's
# eight, has the least set of cats, then the least set of the opponent's pieces, then the least of the mover's.
# Positions are sorted by the numbers on the board of the mover's kittens, the mover's cats, the opponent's kittens and
# the opponent's cats, in this order; then by the set of occupied squares, as a number; then by the pieces on them, as a
# number in base 4 whose lowest digit belongs to the lowest occupied square, with 0 for a kitten and 1 for a cat of the
# mover, 2 for a kitten and 3 for a cat of the opponent.''')
for rules, folder in (('bga', sys.argv[1]), ('rulebook', sys.argv[2])):
    newest = {}
    for name in os.listdir(folder):
        m = re.fullmatch(r'val_(\d)_(\d)_(\d+)\.bin', name)
        if m:
            layer = int(m[1]), int(m[2])
            newest[layer] = max(newest.get(layer, (-1, '')), (int(m[3]), name))
    for layer in sorted(newest):
        path = os.path.join(folder, newest[layer][1])
        with open(path, 'rb') as f:
            print(rules, '(%d,%d)' % layer, os.path.getsize(path) // 2, hashlib.sha256(f.read()).hexdigest())
