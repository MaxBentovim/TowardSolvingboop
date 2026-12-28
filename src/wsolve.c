// wsolve.c - forward "weak" solver for boop. variants: depth-bounded AND/OR
// proof search with a transposition table, iterative deepening on the number
// of plies. Proves a forced win for the first or second player within D plies
// without enumerating the state space. Uses the validated engine in boop.c.
//
// Usage: ./wsolve N P maxplies seconds [tt_log2]

#define _GNU_SOURCE
#define NO_MAIN
#include "boop.c"

#define MAXPLY 64
#define MAXS 8192

typedef struct { u64 k0, k1; uint8_t win_d, fail_d; } TTE;
static TTE *tt;
static u64 ttmask;
static u64 nodes, ttstores;
static double deadline;
static int timed_out;
static u64 node_limit = ~0ULL;
static Succ arena[MAXPLY][MAXS];
static u128 akeys[MAXPLY][MAXS];
static int aorder[MAXPLY][MAXS];
static int ascore[MAXPLY][MAXS];
static int hist[2][2][36][2];

#define ROLE_ATT ((u128)1 << 126)
#define ROLE_DEF ((u128)1 << 125)

static inline TTE *probe(u128 k) {
    TTE *e = &tt[hash128(k) & ttmask];
    if (e->k0 == (u64)k && e->k1 == (u64)(k >> 64)) return e;
    return NULL;
}

static inline void store(u128 k, int win_d, int fail_d) {
    TTE *e = &tt[hash128(k) & ttmask];
    if (e->k0 == (u64)k && e->k1 == (u64)(k >> 64)) {
        if (win_d < e->win_d) e->win_d = win_d;
        if (fail_d > e->fail_d) e->fail_d = fail_d;
        return;
    }
    e->k0 = (u64)k; e->k1 = (u64)(k >> 64);
    e->win_d = win_d; e->fail_d = fail_d;
    ttstores++;
}

static u64 VMASK[4]; static int VOFF[4];
static void init_vmask(void) {
    VOFF[0] = 1; VOFF[1] = N; VOFF[2] = N + 1; VOFF[3] = N - 1;
    for (int k = 0; k < 4; k++) VMASK[k] = 0;
    for (int r = 0; r < N; r++) for (int c = 0; c < N; c++) {
        u64 b = 1ULL << (r * N + c);
        if (c <= N - 3) VMASK[0] |= b;
        if (r <= N - 3) VMASK[1] |= b;
        if (r <= N - 3 && c <= N - 3) VMASK[2] |= b;
        if (r <= N - 3 && c >= 2) VMASK[3] |= b;
    }
}
// number of triples holding exactly two of `me` and one empty square
static inline int threats(u64 me, u64 occ) {
    u64 E = ~occ & FULL; int t = 0;
    for (int k = 0; k < 4; k++) {
        int o = VOFF[k];
        u64 a1 = me >> o, a2 = me >> (2 * o), e1 = E >> o, e2 = E >> (2 * o);
        t += __builtin_popcountll(((me & a1 & e2) | (me & e1 & a2) | (E & a1 & a2)) & VMASK[k]);
    }
    return t;
}

// Heuristic for the player who just moved, looking at successor x (x->mine is
// the next mover, x->opp is the player who just moved).
static inline int eval_after(const Succ *x) {
    int justC = x->oC, nextC = x->mC;
    int justCatsOn = __builtin_popcountll(x->opp & x->cat);
    int nextCatsOn = __builtin_popcountll(x->mine & x->cat);
    u64 occ = x->mine | x->opp;
    return 1000 * justC - 1000 * nextC + 60 * justCatsOn - 60 * nextCatsOn
         + 40 * threats(x->opp, occ) - 40 * threats(x->mine, occ)
         + 3 * __builtin_popcountll(x->opp) - 3 * __builtin_popcountll(x->mine);
}

static int defend(const St *s, u128 key, int d, int ply);

static inline void to_state(const Succ *x, St *t) {
    t->mk = x->mine & ~x->cat; t->mc = x->mine & x->cat;
    t->ok = x->opp & ~x->cat;  t->oc = x->opp & x->cat;
    t->mC = x->mC; t->oC = x->oC;
}

static int cmp_desc(const void *a, const void *b, void *sc) {
    const int *s = sc;
    int x = *(const int *)a, y = *(const int *)b;
    return s[y] - s[x];
}

// glibc's qsort_r; BSD and macOS take the context first. Moves with equal scores may be ordered
// differently by other C libraries, which changes node counts but not results.
#ifdef __APPLE__
static int cmp_desc_bsd(void *sc, const void *a, const void *b) { return cmp_desc(a, b, sc); }
#define QSORT_R(base, n, sz, cmp, ctx) qsort_r((base), (n), (sz), (ctx), cmp_desc_bsd)
#else
#define QSORT_R(base, n, sz, cmp, ctx) qsort_r((base), (n), (sz), (cmp), (ctx))
#endif

// Prepare ordered, de-duplicated successors at this ply. role: 0 attacker moving, 1 defender moving.
static int prepare(const St *s, int ply, int role, int *win, int d) {
    Succ *buf = arena[ply];
    int n = gen(s, buf, win, 1);
    if (*win) return 0;
    u128 *ks = akeys[ply];
    int *sc = ascore[ply], *ord = aorder[ply];
    int m = 0;
    for (int j = 0; j < n; j++) {
        u128 k = succ_key(&buf[j]);
        buf[m] = buf[j];
        ks[m] = k;
        int v = eval_after(&buf[m]) + hist[role][0][buf[m].sq][buf[m].type];
        // transposition knowledge
        if (role == 0) {
            TTE *e = probe(k | ROLE_DEF);
            if (e) { if (e->win_d <= d - 1) v += 1 << 24; else if (e->fail_d >= d - 1) v -= 1 << 24; }
        } else {
            TTE *e = probe(k | ROLE_ATT);
            if (e) { if (e->fail_d >= d - 1) v += 1 << 24; else if (e->win_d <= d - 1) v -= 1 << 24; }
        }
        sc[m] = v;
        ord[m] = m;
        m++;
    }
    QSORT_R(ord, m, sizeof(int), cmp_desc, sc);
    return m;
}

#ifdef TURNBOUND
// Built with -DTURNBOUND: a lower bound on the turns a player needs to win (paper, Sect. 4). A win
// needs three of the player's cats on the board, and a turn adds at most one; a player with fewer
// than three cats must first graduate kittens, which needs three own pieces in a line at the end of
// a turn, and the cats gained then go to the pool, so at most C stay on the board.
static inline int min_turns(u64 kit, u64 cat, int C) {
    int c_on = __builtin_popcountll(cat), on = c_on + __builtin_popcountll(kit);
    int t = 3 - c_on; if (t < 1) t = 1;
    if (C >= 3) return t;
    int tg = 3 - on; if (tg < 1) tg = 1;
    return tg + (3 - C);
}
#endif

// Attacker (the mover) can force a win within d plies?
static int attack(const St *s, u128 key, int d, int ply) {
    nodes++;
    if (d < 1) return 0;
#ifdef TURNBOUND
    if (min_turns(s->mk, s->mc, s->mC) > (d + 1) / 2) return 0;
#endif
    u128 tk = key | ROLE_ATT;
    TTE *e = probe(tk);
    if (e) { if (e->win_d <= d) return 1; if (e->fail_d >= d) return 0; }
    if ((nodes & 0xFFFF) == 0 && (now() > deadline || nodes > node_limit)) timed_out = 1;
    if (timed_out) return 0;
    int w;
    int m = prepare(s, ply, 0, &w, d);
    if (w) { store(tk, 1, 0); return 1; }
    if (d < 3) { store(tk, 255, d); return 0; }
    for (int i = 0; i < m; i++) {
        int j = aorder[ply][i];
        St t; to_state(&arena[ply][j], &t);
        if (defend(&t, akeys[ply][j], d - 1, ply + 1)) {
            hist[0][0][arena[ply][j].sq][arena[ply][j].type] += d * d;
            store(tk, d, 0);
            return 1;
        }
        if (timed_out) return 0;
    }
    store(tk, 255, d);
    return 0;
}

// Defender is the mover: does the attacker (the other player) force a win within d plies?
static int defend(const St *s, u128 key, int d, int ply) {
    nodes++;
    if (d < 2) return 0;
#ifdef TURNBOUND
    if (min_turns(s->ok, s->oc, s->oC) > d / 2) return 0;
#endif
    u128 tk = key | ROLE_DEF;
    TTE *e = probe(tk);
    if (e) { if (e->win_d <= d) return 1; if (e->fail_d >= d) return 0; }
    if ((nodes & 0xFFFF) == 0 && (now() > deadline || nodes > node_limit)) timed_out = 1;
    if (timed_out) return 0;
    int w;
    int m = prepare(s, ply, 1, &w, d);
    if (w) { store(tk, 255, 254); return 0; }   // defender wins at once: never a forced loss
    for (int i = 0; i < m; i++) {
        int j = aorder[ply][i];
        St t; to_state(&arena[ply][j], &t);
        if (!attack(&t, akeys[ply][j], d - 1, ply + 1)) {
            if (timed_out) return 0;
            hist[1][0][arena[ply][j].sq][arena[ply][j].type] += d * d;
            store(tk, 255, d);
            return 0;
        }
    }
    store(tk, d, 0);
    return 1;
}

#ifndef NO_WMAIN
int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: %s N P maxplies seconds [tt_log2]\n", argv[0]); return 1; }
    N = atoi(argv[1]); P = atoi(argv[2]);
    int maxd = atoi(argv[3]);
    double secs = atof(argv[4]);
    int lg = argc > 5 ? atoi(argv[5]) : 26;
    init_tables(); init_vmask();
    tt = calloc((size_t)1 << lg, sizeof(TTE));
    if (!tt) { fprintf(stderr, "no memory for TT\n"); return 1; }
    for (u64 i = 0; i < ((u64)1 << lg); i++) tt[i].win_d = 255;
    ttmask = ((u64)1 << lg) - 1;
    double t0 = now();
    deadline = t0 + secs;
    St s0 = {0, 0, 0, 0, 0, 0};
    u128 k0 = canon(0, 0, 0, 0, 0);
    const char *verdict = "unresolved";
    int vd = 0;
    for (int d = 1; d <= maxd && !timed_out; d++) {
        u64 n0 = nodes;
        // An experiment on move ordering (paper, Sect. 6.1): with HISTORY_AT=d and HISTORY_EDIT=clear or
        // swap in the environment, the defender's history scores are cleared, or two pairs of its kitten
        // scores (squares 1 and 14, 6 and 15) exchanged, just before the iteration at depth d.
        if (getenv("HISTORY_AT") && getenv("HISTORY_EDIT") && d == atoi(getenv("HISTORY_AT"))) {
            if (!strcmp(getenv("HISTORY_EDIT"), "clear")) memset(hist[1], 0, sizeof hist[1]);
            if (!strcmp(getenv("HISTORY_EDIT"), "swap")) {
                int x = hist[1][0][1][0]; hist[1][0][1][0] = hist[1][0][14][0]; hist[1][0][14][0] = x;
                x = hist[1][0][6][0]; hist[1][0][6][0] = hist[1][0][15][0]; hist[1][0][15][0] = x;
            }
        }
        int r = (d & 1) ? attack(&s0, k0, d, 0) : defend(&s0, k0, d, 0);
        double t = now() - t0;
        if (timed_out) { printf("N=%d P=%d depth %d: timed out (nodes %llu, %.0fs)\n", N, P, d, (unsigned long long)nodes, t); break; }
        printf("N=%d P=%d depth %2d (%s win?): %s  nodes %llu (+%llu)  %.1fs\n", N, P, d,
               (d & 1) ? "first" : "second", r ? "YES" : "no", (unsigned long long)nodes,
               (unsigned long long)(nodes - n0), t);
        fflush(stdout);
        if (r) { verdict = (d & 1) ? "FIRST" : "SECOND"; vd = d; break; }
    }
    printf("RESULT N=%d P=%d %s plies=%d nodes=%llu ttstores=%llu time=%.1f\n", N, P, verdict, vd,
           (unsigned long long)nodes, (unsigned long long)ttstores, now() - t0);
    return 0;
}
#endif
