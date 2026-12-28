# The paper

* `Toward-Solving-boop.pdf`: the paper.
* `boop.tex`: its LaTeX source, in the Springer LNCS format, with `references.bib` (BibTeX, style
  `splncs04`) and `boop.bbl`, the compiled bibliography.
* `numbers.tex` and `tab_*.tex`: every number that the text quotes by name, and the bodies of the
  tables. From the repository's root, `python3 scripts/make_tables.py results paper` writes them from
  the raw outputs; `python3 scripts/check_paper.py results paper/boop.tex` checks the numbers that the
  text states directly.
* `figure2.pdf`: Fig. 2. From the repository's root,
  `python3 scripts/make_figure.py results paper/figure2.pdf` draws it (needs matplotlib). Figs. 1, 3 and 4 are drawn
  with TikZ in `boop.tex`; `results/missed_win_game20.txt` gives the position and moves of Fig. 3,
  `results/game_records_depth3.txt` the position of Fig. 4 (game 77, two plies before its end), and
  `results/rules/figure4.txt` what follows from it.

To build the PDF you need `llncs.cls` and `splncs04.bst`, which Springer distributes and TeX Live
includes in its texlive-publishers collection:

```sh
cd paper
pdflatex boop && bibtex boop && pdflatex boop && pdflatex boop
```

This writes `boop.pdf`; the copy in this folder is that file under the paper's title.
