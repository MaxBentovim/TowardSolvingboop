// line.c - for a position given as a hex key (player to move's view), finds the shortest forced win
// within dmax plies, lists every first move that keeps it, and prints one main line in which the
// winner plays the first winning move found and the loser the reply that holds out longest.
// Squares are named a1..f6: column letter from the left, row number from the bottom of the board as
// the key draws it (game records keep the orientation of play; a reduced key shows its least image).
// If a second key follows, the position recorded after the next ply of a game, the program also names
// the move that was played. With the word "replies" after dmax, it then lists, for every first move
// that keeps the shortest win, every reply of the opponent and the moves that keep the win after it.
// Usage: ./line N P dmax [replies] < keys
#define NO_WMAIN
#include "wsolve.c"

static void name(int sq, char *buf) { sprintf(buf, "%c%d", 'a' + sq % N, N - sq / N); }

static void show(const St *s, const char *me, const char *you) {
    // upper case: cats; the player to move is `me`
    for (int r = 0; r < N; r++) {
        printf("  %d ", N - r);
        for (int c = 0; c < N; c++) {
            u64 b = 1ULL << (r * N + c);
            char ch = '.';
            if (s->mk & b) ch = me[0];
            else if (s->mc & b) ch = me[1];
            else if (s->ok & b) ch = you[0];
            else if (s->oc & b) ch = you[1];
            printf("%c ", ch);
        }
        printf("\n");
    }
    printf("    ");
    for (int c = 0; c < N; c++) printf("%c ", 'a' + c);
    printf("\n  cats in all: %s %d, %s %d\n", me, s->mC, you, s->oC);
}

// The successors of one placement (sq, type t) and whether it wins at once, by filtering gen().
static int one_move(const St *s, int sq, int t, Succ *out, int *won) {
    static Succ all[MAXS];
    int w, n = gen(s, all, &w, 0), m = 0;
    for (int i = 0; i < n; i++)
        if (all[i].sq == sq && all[i].type == t) out[m++] = all[i];
    // gen() does not list winning placements; a placement that is legal but has no successor wins
    *won = 0;
    u64 occ = s->mk | s->mc | s->ok | s->oc;
    int poolK = (P - s->mC) - __builtin_popcountll(s->mk), poolC = s->mC - __builtin_popcountll(s->mc);
    int legal = !((occ >> sq) & 1) && (t == 0 ? poolK > 0 : poolC > 0);
    if (legal && m == 0) *won = 1;
    return m;
}

static int key_attack(const St *s, int d) {
    u128 k = canon(s->mk | s->mc, s->ok | s->oc, s->mc | s->oc, s->mC, s->oC);
    return attack(s, k, d, 0);
}

static int key_defend(const St *s, int d) {
    u128 k = canon(s->mk | s->mc, s->ok | s->oc, s->mc | s->oc, s->mC, s->oC);
    return defend(s, k, d, 0);
}

static int win_depth(const St *s, int dmax) {        // least odd d with a forced win, or 0
    for (int d = 1; d <= dmax; d += 2)
        if (key_attack(s, d)) return d;
    return 0;
}

static void movename(const Succ *x, char *buf, const St *before) {
    char sq[8];
    name(x->sq, sq);
    const char *how[4] = {"", ", line removed", ", all pieces on the board: kitten graduates",
                          ", all pieces on the board: cat returns"};
    sprintf(buf, "%s on %s%s", x->type ? "cat" : "kitten", sq, how[x->how]);
    (void)before;
}

// Every move of the player to move that keeps a forced win within d plies.
static void list_wins(const St *s, int d) {
    Succ buf[64];
    for (int sq = 0; sq < S; sq++)
        for (int t = 0; t < 2; t++) {
            int won, m = one_move(s, sq, t, buf, &won);
            int ok = won;
            for (int i = 0; i < m && !ok; i++) {
                St u; to_state(&buf[i], &u);
                if (d > 1 && key_defend(&u, d - 1)) ok = 1;
            }
            if (ok) { char q[8]; name(sq, q); printf(" %s %s%s;", t ? "cat" : "kitten", q, won ? " (wins at once)" : ""); }
        }
    printf("\n");
}

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    int dmax = atoi(argv[3]);
    init_tables(); init_vmask();
    int lg = 22; tt = malloc(sizeof(TTE) << lg); ttmask = ((u64)1 << lg) - 1;
    for (u64 i = 0; i <= ttmask; i++) { tt[i].k0 = tt[i].k1 = 0; tt[i].win_d = 255; tt[i].fail_d = 0; }
    deadline = now() + 3600;
    char hx[64];
    if (scanf("%63s", hx) != 1) return 1;
    St s; decode(parse_hex(hx), &s);
    printf("position %s, player to move X (x kitten, X cat), opponent O\n", hx);
    show(&s, "xX", "oO");
    int D = win_depth(&s, dmax);
    if (!D) { printf("no forced win within %d plies\n", dmax); return 0; }
    printf("forced win in %d plies\n", D);
    Succ buf[64];
    char txt[160];
    printf("winning first moves:");
    list_wins(&s, D);
    char hx2[64];
    if (scanf("%63s", hx2) == 1) {                    // the move actually played
        u128 nk = parse_hex(hx2);
        static Succ all[MAXS];
        int w, n = gen(&s, all, &w, 0);
        for (int i = 0; i < n; i++)
            if (pack(all[i].mine, all[i].opp, all[i].cat, all[i].mC, all[i].oC) == nk || succ_key(&all[i]) == nk) {
                movename(&all[i], txt, &s);
                printf("move played: %s\n", txt);
                break;
            }
    }
    if (argc > 4 && !strcmp(argv[4], "replies") && D >= 3) {
        static Succ rep[MAXS];
        for (int sq = 0; sq < S; sq++)
            for (int t = 0; t < 2; t++) {
                int won, m = one_move(&s, sq, t, buf, &won);
                for (int i = 0; i < m; i++) {
                    St u; to_state(&buf[i], &u);
                    if (!key_defend(&u, D - 1)) continue;
                    int w, n = gen(&u, rep, &w, 0);
                    movename(&buf[i], txt, &s);
                    printf("after %s: %d replies; moves that keep a win within %d plies after each:\n", txt, n, D - 2);
                    for (int j = 0; j < n; j++) {
                        St v; to_state(&rep[j], &v);
                        movename(&rep[j], txt, &u);
                        printf("  %s:", txt);
                        list_wins(&v, D - 2);
                    }
                }
            }
    }
    printf("main line:\n");
    St cur = s; int d = D, mover = 0;   // mover 0 = X, the player with the win
    const char *who[2] = {"X", "O"};
    for (int ply = 1; d > 0; ply++) {
        if (mover == 0) {
            printf("  winning moves here:");
            list_wins(&cur, d);
            int done = 0;
            for (int sq = 0; sq < S && !done; sq++)
                for (int t = 0; t < 2 && !done; t++) {
                    int won, m = one_move(&cur, sq, t, buf, &won);
                    if (won) {
                        char q[8]; name(sq, q);
                        printf("  %d. %s: %s on %s, wins\n", ply, who[mover], t ? "cat" : "kitten", q);
                        return 0;
                    }
                    for (int i = 0; i < m; i++) {
                        St u; to_state(&buf[i], &u);
                        if (key_defend(&u, d - 1)) {
                            movename(&buf[i], txt, &cur);
                            printf("  %d. %s: %s\n", ply, who[mover], txt);
                            cur = u; done = 1; break;
                        }
                    }
                }
            if (!done) { printf("  (no winning move found: inconsistent)\n"); return 2; }
        } else {
            // the defender: the reply after which the attacker's fastest win is slowest
            static Succ all[MAXS];
            int w, n = gen(&cur, all, &w, 0), best = -1, bestd = -1;
            if (w) { printf("  (defender wins at once: inconsistent)\n"); return 2; }
            for (int i = 0; i < n; i++) {
                St u; to_state(&all[i], &u);
                int dd = win_depth(&u, d - 1);
                if (dd == 0) { printf("  (defender escapes: inconsistent)\n"); return 2; }
                if (dd > bestd) { bestd = dd; best = i; }
            }
            movename(&all[best], txt, &cur);
            printf("  %d. %s: %s   (%d replies, each lost within %d more plies)\n", ply, who[mover], txt, n, d - 1);
            to_state(&all[best], &cur);
        }
        show(&cur, mover == 0 ? "oO" : "xX", mover == 0 ? "xX" : "oO");
        mover ^= 1; d--;
    }
    return 0;
}
