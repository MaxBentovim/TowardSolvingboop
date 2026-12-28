# First-pass outputs

The first run of each output that the clean rerun reproduced (paper, Sect. 8), under its original name,
and the first four-piece searches.

| File | Corresponds to | Rerun |
|---|---|---|
| `results.txt` | `../v1.0/exact_full.txt` (version 1.0's exact solutions, superseded) | identical, apart from times; the rerun prints histograms of the distance to the end too |
| `stage_all.txt`, `stage_all2.txt` | `../exact_final_stage.txt` | identical, apart from times |
| `open_6_8.txt` | `../opening_alphabeta.txt` | identical to depth 15, apart from times |
| `dfpn_open.txt` | `../opening_dfpn.txt` | identical at depths 7 to 10, apart from times |
| `ladder_results.txt`, `ladder_d4_extra.txt` | `../ladder.txt` | identical, apart from times |
| `loops_d2_log.txt` | `../loops.txt` | identical; the rerun also logs each position |
| `samp_6_8.txt`, `samp_5_4.txt`, `samp_5_5.txt` | `../final_stage_uniform_*.txt` | identical, apart from times |
| `w_5_4.txt`, `w_6_4.txt` | `../forward_four_pieces.txt` | an older version of the searcher: same verdicts, other node counts |
| `proof_compare.txt` | `../dfpn_vs_alphabeta.txt` | identical, except the node count at which one df-pn search ran out of time |
