// export.c - writes out what boop.c computes: the proof behind a first player's win, as a playbook that
// certificates/check_certificate.py can check, or the value of every position, as text.
//
// It runs the exhaustive solver of boop.c unchanged and reads its result. The playbook holds exactly the
// proof graph whose size the solver reports (paper, Table 1): the winner plays a fastest win, the first in
// the engine's move order, and every reply of the loser is followed. Build with -DRULEBOOK for the printed
// rules (see boop.c).
//
// Usage: ./export N P playbook FILE     the first player's move in every position the proof reaches
//        ./export N P table FILE        "BOARD CATS CATS RESULT PLIES" for every reachable position, each
//                                       board the first of its eight images in ASCII order
//        ./export N P stagetable FILE   the same for every position of the final stage
#define main solver_main
#include "boop.c"
#undef main

static void text_of(const St *s, int t, char *out) {        // the board under symmetry t, rows from the top
    char cell[37];
    for (int i = 0; i < S; i++) {
        u64 b = 1ULL << i;
        cell[symmap[t][i]] = s->mk & b ? 'x' : s->mc & b ? 'X' : s->ok & b ? 'o' : s->oc & b ? 'O' : '.';
    }
    for (int r = 0; r < N; r++) { memcpy(out, cell + r * N, N); out += N; *out++ = '/'; }
    out[-1] = 0;
}

static void square(int sq, char *out) { sprintf(out, "%c%d", 'a' + sq % N, N - sq / N); }

// The mover's pieces after placing and booping but before anything is removed: what a move takes off the
// board is the difference between these and the pieces that the successor still has.
static u64 after_boops(const St *s, int sq, int t) {
    u64 occ = s->mk | s->mc | s->ok | s->oc, cats = s->mc | s->oc, mine = s->mk | s->mc, out = mine | 1ULL << sq;
    for (int d = 0; d < 8; d++) {
        int a = nb1[sq][d], b = nb2[sq][d];
        if (a < 0 || !(occ >> a & 1) || (t == 0 && cats >> a & 1) || (b >= 0 && occ >> b & 1)) continue;
        if (mine >> a & 1) { out &= ~(1ULL << a); if (b >= 0) out |= 1ULL << b; }
    }
    return out;
}

static void write_playbook(FILE *f) {
    u32 s0 = find(canon(0, 0, 0, startC, startC));
    if (val[s0] != 1) { fprintf(stderr, "the first player does not win: no playbook\n"); exit(1); }
#ifdef RULEBOOK
    const char *rules = "rulebook";
#else
    const char *rules = "bga";
#endif
    fprintf(f, "# boop playbook\n# board: %dx%d\n# pieces: %d\n# rules: %s\n# player: first\n# claim: win in %d\n"
            "# x and X are this player's kittens and cats, o and O the opponent's; rows from the top\n"
            "# a move is PIECE:SQUARE, then -SQUARES for the pieces it removes; a1 is the bottom left square\n"
            "# columns are plies left at most (0: no limit), board, cats of x, cats of o, move of x\n", N, N, P, rules, dist[s0]);
    // the same walk over the proof graph as at the end of boop.c's main()
    uint8_t *seen = calloc(cnt, 1);
    u32 *stk = malloc((size_t)cnt * 4), *row = malloc((size_t)cnt * 4), *pick = malloc((size_t)cnt * 4);
    u32 sp = 0, rows = 0, total = 0;
    if (!seen || !stk || !row || !pick) { fprintf(stderr, "out of memory\n"); exit(1); }
    stk[sp++] = s0; seen[s0] = 1;
    while (sp) {
        u32 i = stk[--sp];
        total++;
        if (val[i] == 1) { pick[rows] = UINT32_MAX; row[rows++] = i; }
        if (winf[i]) continue;
        int m = succ_indices(i, 0);
        if (val[i] == 1) {
            u32 best = UINT32_MAX; int bd = 1 << 30;
            for (int j = 0; j < m; j++) if (val[ibuf[j]] == 2 && dist[ibuf[j]] < bd) { bd = dist[ibuf[j]]; best = ibuf[j]; }
            pick[rows - 1] = best;
            if (!seen[best]) { seen[best] = 1; stk[sp++] = best; }
        } else
            for (int j = 0; j < m; j++) if (!seen[ibuf[j]]) { seen[ibuf[j]] = 1; stk[sp++] = ibuf[j]; }
    }
    for (int d = dist[s0]; d > 0; d -= 2)                    // longest first
        for (u32 r = 0; r < rows; r++) {
            u32 i = row[r];
            if (dist[i] != d) continue;
            St s; int w; char board[48], move[64] = "", q[8];
            decode(key_of(i), &s);
            text_of(&s, 0, board);
            int n = gen(&s, sbuf, &w, 0);
            if (winf[i]) {                                   // a legal placement with no other outcome wins at once
                u64 occ = s.mk | s.mc | s.ok | s.oc;
                int pool[2] = {P - s.mC - __builtin_popcountll(s.mk), s.mC - __builtin_popcountll(s.mc)};
                for (int sq = 0; sq < S && !*move; sq++)
                    for (int t = 1; t >= 0 && !*move; t--) {
                        int other = (occ >> sq & 1) || pool[t] <= 0;
                        for (int j = 0; j < n; j++) other |= sbuf[j].sq == sq && sbuf[j].type == t;
                        if (!other) { square(sq, q); sprintf(move, "%c:%s", t ? 'X' : 'x', q); }
                    }
            }
            for (int j = 0; j < n && !*move; j++) {
                if (find(succ_key(&sbuf[j])) != pick[r]) continue;
                square(sbuf[j].sq, q);
                char *c = move + sprintf(move, "%c:%s", sbuf[j].type ? 'X' : 'x', q);
                u64 gone = after_boops(&s, sbuf[j].sq, sbuf[j].type) & ~sbuf[j].opp;
                for (int sq = 0, k = 0; sq < S; sq++)
                    if (gone >> sq & 1) { square(sq, q); c += sprintf(c, "%c%s", k++ ? ',' : '-', q); }
            }
            fprintf(f, "%d %s %d %d %s\n", d, board, s.mC, s.oC, move);
        }
    fprintf(stderr, "playbook: %u positions with the first player to move, %u in all\n", rows, total);
}

static void write_table(FILE *f) {
    static const char *word[] = {"draw", "win", "loss"};
    for (u32 i = 0; i < cnt; i++) {
        St s; char best[48], b[48];
        decode(key_of(i), &s);
        text_of(&s, 0, best);
        for (int t = 1; t < 8; t++) { text_of(&s, t, b); if (strcmp(b, best) < 0) strcpy(best, b); }
        fprintf(f, "%s %d %d %s %d\n", best, s.mC, s.oC, word[val[i]], dist[i]);
    }
}

int main(int argc, char **argv) {
    if (argc != 5) { fprintf(stderr, "usage: %s N P playbook|table|stagetable FILE\n", argv[0]); return 1; }
    int stage = !strcmp(argv[3], "stagetable");
    char *solver_args[] = {argv[0], argv[1], argv[2], stage ? "stageall" : "solve"};
    int rc = solver_main(4, solver_args);
    if (rc) return rc;
    FILE *f = fopen(argv[4], "w");
    if (!f) { perror(argv[4]); return 1; }
    if (!strcmp(argv[3], "playbook")) write_playbook(f); else write_table(f);
    return fclose(f) ? 1 : 0;
}
