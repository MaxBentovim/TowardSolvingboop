// retro_playbook.c - writes out strategies from a finished work folder of the layered solver retro.c, as
// playbooks that second.c, which shares no code with it, can check move by move.
//
// Usage: ./retro_playbook N P workdir win|hold|D < keys > playbook
//        ./retro_playbook 5 4 w54 win < roots | ./second 5 4 check bga win ROOT...
//   win    from each root, the player to move wins: a fastest win against every reply
//   hold   from each root, the player to move never loses: a move that keeps a draw or a win, for ever
//   D      a number: from each root, the player to move cannot win within D plies; the strategy is the other
//          player's, and shows that no win is faster
// The roots are hex keys as in boop.c. A line is "PLIES BOARD CATS CATS MOVE" as in certificates/, with x the
// player whose strategy it is; PLIES is 0 with hold, and with D the number of plies still to hold. Among equally
// good moves, one whose outcome is in the playbook already is preferred, which keeps it small. Build with
// -DRULEBOOK for tables made with it.
#define main retro_main
#include "retro.c"
#undef main

static void write_row(const St *s, int plies, const Succ *x, const char *winning) {
    char at[80], move[40];
    write_position(s, at);
    if (!winning) write_move(s, x, move);
    printf("%d %s %s\n", plies, at, winning ? winning : move);
}

// ---- putting a win off
static unsigned char *hold_for[8][8], *answered[8][8];       // plies to hold: with the strategy's player to move, with the opponent
static struct { PNode *node; size_t n, room; } level[256];   // positions to list, by plies to hold
static Succ out[MAXSUCC];

static void answers(const St *o, int d) {                    // every answer of the opponent must hold for d plies more
    int w, n = gen(o, out, &w, 0);
    if (w) die("the opponent can win");
    for (int j = 0; j < n && d >= 2; j++) {
        u64 mine = out[j].mine, opp = out[j].opp, cat = out[j].cat, i;
        Layer *M;
        canon3(&mine, &opp, &cat);
        value_of(mine, opp, cat, out[j].mC, out[j].oC, &M, &i);
        if (hold_for[M->a][M->b][i] >= d) continue;
        hold_for[M->a][M->b][i] = d;
        if (level[d].n == level[d].room) {
            level[d].room = level[d].room ? level[d].room * 2 : 1 << 16;
            level[d].node = realloc(level[d].node, level[d].room * sizeof(PNode));
            if (!level[d].node) die("out of memory");
        }
        level[d].node[level[d].n++] = (PNode){mine, opp, cat, (unsigned char)out[j].mC, (unsigned char)out[j].oC};
    }
}

static int put_off(int most, char (*lines)[64], int nroots) {
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        hold_for[a][b] = calloc(LY[a][b].n + 1, 1); answered[a][b] = calloc(LY[a][b].n + 1, 1);
        if (!hold_for[a][b] || !answered[a][b]) die("out of memory");
    }
    for (int r = 0; r < nroots; r++) { St s; decode(parse_hex(lines[r]), &s); answers(&s, most - 1); }
    u64 rows = 0;
    for (int d = most - 1; d >= 2; d--) {                    // the longest first, so that each position is listed once
        for (size_t at = 0; at < level[d].n; at++) {
            PNode x = level[d].node[at];
            St s = {x.mine & ~x.cat, x.mine & x.cat, x.opp & ~x.cat, x.opp & x.cat, x.mC, x.oC};
            Layer *M, *BM = NULL; u64 i, bi = 0;
            value_of(x.mine, x.opp, x.cat, x.mC, x.oC, &M, &i);
            if (hold_for[M->a][M->b][i] != d) continue;      // listed already, for more plies
            static Succ sb[MAXSUCC];
            int w, n = gen(&s, sb, &w, 0), best = -1, rank = -1, there = 0;
            rows++;
            if (w) { char move[16] = ""; winning_move(&s, sb, n, move); write_row(&s, d, NULL, move); continue; }
            for (int j = 0; j < n && !there; j++) {
                u64 mine = sb[j].mine, opp = sb[j].opp, cat = sb[j].cat;
                canon3(&mine, &opp, &cat);
                int u = value_of(mine, opp, cat, sb[j].mC, sb[j].oC, &M, &i), wins = u != (int)DRAWV && (u & 1);
                if (wins && u < d) continue;
                there = answered[M->a][M->b][i] >= d;
                // the fastest win of one's own, else a draw, else the slowest loss
                int v = there ? 1000 : wins ? u : u == (int)DRAWV ? 300 : 900 - u;
                if (v > rank) { best = j; rank = v; BM = M; bi = i; }
            }
            if (best < 0) die("no move holds that long");
            write_row(&s, d, &sb[best], NULL);
            if (there) continue;
            answered[BM->a][BM->b][bi] = d;
            Succ y = sb[best];
            St o = {y.mine & ~y.cat, y.mine & y.cat, y.opp & ~y.cat, y.opp & y.cat, y.mC, y.oC};
            answers(&o, d - 2);
        }
        free(level[d].node);
    }
    fprintf(stderr, "playbook: %llu positions of the player who puts the win off\n", (unsigned long long)rows);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 5) { fprintf(stderr, "usage: see the top of retro_playbook.c\n"); return 1; }
    int hold = !strcmp(argv[4], "hold"), most = hold || !strcmp(argv[4], "win") ? 0 : whole(argv[4], 1, 250, "win, hold or the plies: this");
    static char lines[1024][64]; int nroots = 0;
    while (nroots < 1024 && scanf("%63s", lines[nroots]) == 1) nroots++;
    char *args[] = {argv[0], argv[1], argv[2], argv[3], "query"};  // reads no more keys: only loads the tables
    if (retro_main(5, args)) return 1;
    if (most) return put_off(most, lines, nroots);
    static Succ sb[MAXSUCC];
    // positions met with the strategy's player to move, and with the opponent: in a draw one can be both
    u64 *vis[8][8], *visopp[8][8];
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        vis[a][b] = calloc(rwords(&LY[a][b]) + 1, 8); visopp[a][b] = calloc(rwords(&LY[a][b]) + 1, 8);
        if (!vis[a][b] || !visopp[a][b]) die("out of memory");
    }
    size_t cap = 1 << 20, sp = 0;
    PNode *stk = malloc(cap * sizeof(PNode));
    u64 rows = 0, others = 0;
    Layer *M; u64 i;
    for (int r = 0; r < nroots; r++) {
        St s; decode(parse_hex(lines[r]), &s);
        u64 mine = s.mk | s.mc, opp = s.ok | s.oc, cat = s.mc | s.oc;
        canon3(&mine, &opp, &cat);
        int v = value_of(mine, opp, cat, s.mC, s.oC, &M, &i);
        if (hold ? v != (int)DRAWV && !(v & 1) : v == (int)DRAWV || !(v & 1)) die("a root does not have the value claimed");
        if (vis[M->a][M->b][i >> 6] >> (i & 63) & 1) continue;
        vis[M->a][M->b][i >> 6] |= 1ULL << (i & 63);
        stk[sp++] = (PNode){mine, opp, cat, (unsigned char)s.mC, (unsigned char)s.oC};
    }
    while (sp) {                                             // every node on the stack has the strategy's player to move
        PNode x = stk[--sp];
        St s = {x.mine & ~x.cat, x.mine & x.cat, x.opp & ~x.cat, x.opp & x.cat, x.mC, x.oC};
        int v = value_of(x.mine, x.opp, x.cat, x.mC, x.oC, NULL, NULL), w, n = gen(&s, sb, &w, 0);
        rows++;
        if (w) { char move[16] = ""; winning_move(&s, sb, n, move); write_row(&s, hold ? 0 : 1, NULL, move); continue; }
        int best = -1, seen = 0, bestu = 0; Layer *BM = NULL; u64 bi = 0;
        for (int j = 0; j < n && !seen; j++) {
            u64 mine = sb[j].mine, opp = sb[j].opp, cat = sb[j].cat;
            canon3(&mine, &opp, &cat);
            int u = value_of(mine, opp, cat, sb[j].mC, sb[j].oC, &M, &i), lost = u != (int)DRAWV && !(u & 1);
            if (hold ? u != (int)DRAWV && (u & 1) : !lost || u != v - 1) continue;
            int there = visopp[M->a][M->b][i >> 6] >> (i & 63) & 1;
            // when a win is there, take the fastest; else any draw
            if (best < 0 || there || (hold && lost && (bestu == (int)DRAWV || u < bestu))) { best = j; bestu = u; BM = M; bi = i; seen = there; }
        }
        if (best < 0) die("no move keeps the value");
        write_row(&s, hold ? 0 : v, &sb[best], NULL);
        if (seen) continue;
        visopp[BM->a][BM->b][bi >> 6] |= 1ULL << (bi & 63);
        others++;
        St o; Succ y = sb[best];
        o = (St){y.mine & ~y.cat, y.mine & y.cat, y.opp & ~y.cat, y.opp & y.cat, y.mC, y.oC};
        n = gen(&o, sb, &w, 0);
        if (w) die("the opponent can win");
        for (int j = 0; j < n; j++) {
            u64 mine = sb[j].mine, opp = sb[j].opp, cat = sb[j].cat;
            canon3(&mine, &opp, &cat);
            value_of(mine, opp, cat, sb[j].mC, sb[j].oC, &M, &i);
            u64 *vw = &vis[M->a][M->b][i >> 6], bit = 1ULL << (i & 63);
            if (*vw & bit) continue;
            *vw |= bit;
            if (sp == cap) { cap *= 2; stk = realloc(stk, cap * sizeof(PNode)); if (!stk) die("out of memory"); }
            stk[sp++] = (PNode){mine, opp, cat, (unsigned char)sb[j].mC, (unsigned char)sb[j].oC};
        }
    }
    fprintf(stderr, "playbook: %llu positions of the player who has the strategy, %llu of the opponent\n",
            (unsigned long long)rows, (unsigned long long)others);
    return 0;
}
