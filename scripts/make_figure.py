"""Draws Fig. 2 of the paper: the cost of showing that no forced win for the first player exists within
d plies of the opening, by search algorithm, as measured (no extrapolation). Depths below 11, where
Lemma 3 rules out any win, are shaded.

Usage: python3 scripts/make_figure.py RESULTS_DIR OUTPUT_PDF
Needs matplotlib.
"""
import os
import re
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.ticker import FixedLocator, NullLocator  # noqa: E402


def read(res, name):
    with open(os.path.join(res, name)) as f:
        return f.read().splitlines()


def iterations(res, name):
    """Nodes of each iteration of an iterative-deepening run of wsolve (the '(+n)' field)."""
    out = {}
    for ln in read(res, name):
        m = re.match(r'N=6 P=8 depth +(\d+) .*nodes \d+ \(\+(\d+)\)', ln)
        if m:
            out[int(m.group(1))] = int(m.group(2))
    return out


def refined(res, name):
    out = {}
    for ln in read(res, name):
        m = re.match(r'depth +(\d+) .*nodes (\d+)  ', ln)
        if m:
            out[int(m.group(1))] = int(m.group(2))
    return out


def dfpn(res):
    out, unfinished = {}, {}
    for ln in read(res, 'opening_dfpn.txt'):
        m = re.match(r'N=6 P=8 depth +(\d+) .*nodes (\d+)  stored', ln)
        if m:
            out[int(m.group(1))] = int(m.group(2))
        m = re.match(r'N=6 P=8 depth (\d+) .*timed out, nodes (\d+)', ln)
        if m:
            unfinished[int(m.group(1))] = int(m.group(2))
    return out, unfinished


def draw(res):
    ab, tb = iterations(res, 'opening_alphabeta.txt'), iterations(res, 'opening_turnbound.txt')
    rf, rnd = refined(res, 'opening_refined.txt'), refined(res, 'opening_random_order.txt')
    dp, dp_open = dfpn(res)
    odd = lambda d: sorted(k for k in d if k % 2 == 1 and k >= 3)  # noqa: E731
    dmax = max(odd(tb) + odd(ab) + odd(rf))

    plt.rcParams.update({'font.size': 8, 'axes.labelsize': 8, 'xtick.labelsize': 7, 'ytick.labelsize': 7,
                         'legend.fontsize': 7, 'axes.spines.top': False, 'axes.spines.right': False,
                         'pdf.fonttype': 42, 'ps.fonttype': 42})
    fig, ax = plt.subplots(figsize=(4.8, 2.6))
    blue, green, orange, grey, purple = '#1f5a96', '#1b7a3a', '#c25a00', '#6b6b6b', '#7b3fa0'

    ax.axvspan(2, 10.5, color='#e6e6e6', lw=0, zorder=0)
    ax.text(6.2, 2e8, 'no win possible\nbefore ply 11', ha='center', va='center', fontsize=7, color='#4d4d4d')

    series = [(ab, 'alpha-beta', blue, 'o', '-'), (rf, 'refined', orange, 's', '-'),
              (rnd, 'random order', grey, '^', '-'), (dp, 'df-pn', purple, 'D', '-'),
              (tb, 'bounded', green, 'v', '-')]
    for data, label, color, marker, ls in series:
        xs = odd(data)
        ax.plot(xs, [data[x] for x in xs], marker=marker, ms=3.5, lw=1.1 if label != 'bounded' else 1.6,
                ls=ls, color=color, label=label, zorder=3)
    for d, n in dp_open.items():
        ax.plot([d], [n], marker='D', ms=3.5, mfc='white', color=purple, ls='none', zorder=3)

    ax.set_yscale('log')
    ax.set_xlim(2, dmax + 1)
    ax.set_ylim(0.5, 3e9)
    ax.yaxis.set_major_locator(FixedLocator([1e0, 1e3, 1e6, 1e9]))
    ax.yaxis.set_minor_locator(NullLocator())
    ax.set_yticklabels(['1', r'$10^{3}$', r'$10^{6}$', r'$10^{9}$'])
    ax.xaxis.set_major_locator(FixedLocator(list(range(3, dmax + 1, 2))))
    ax.set_xlabel('Depth $d$ of the search (plies, odd)')
    ax.set_ylabel('Nodes searched at depth $d$')
    ax.legend(loc='lower right', frameon=False, ncol=1, handlelength=2.0, borderaxespad=0.2)
    fig.tight_layout()
    return fig


def main():
    res, out = sys.argv[1], sys.argv[2]
    fig = draw(res)
    fig.savefig(out, bbox_inches='tight')
    print('wrote', out)


if __name__ == '__main__':
    main()
