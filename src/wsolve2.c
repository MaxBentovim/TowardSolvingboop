// wsolve2.c - sharper forward proof search for boop. (engine: boop.c).
// Depth-bounded AND/OR search with iterative deepening, as wsolve.c, plus:
//  * the transposition table remembers the move that proved or refuted a
//    position, and tries it first next time;
//  * killer moves per ply and a history table;
//  * two-way buckets that keep the more valuable entry;
//  * instrumentation: how many moves are tried before a cutoff;
//  * an "oracle" re-search: after depth d is searched, forget all results but
//    keep the remembered moves, and search depth d again. That re-search runs
//    with near-perfect move ordering, so its size estimates the smallest
//    search this framework could need at depth d.
//
// Usage: ./wsolve2 N P maxdepth seconds tt_log2 oracle_from
//   oracle_from: first depth of the oracle re-search (a depth beyond maxdepth turns it off).
//   Built with -DRANDDEF, the defender's moves are tried in random order.

#define _GNU_SOURCE
#define NO_MAIN
#include "boop.c"

#define MAXPLY 64
#define MAXS 8192

typedef struct { u64 k0, k1, best; uint8_t win_d, fail_d; } TTE;
static TTE *tt;
static u64 ttmask, nodes, ttstores;
static double deadline;
static int timed_out;
static Succ arena[MAXPLY][MAXS];
static u128 akeys[MAXPLY][MAXS];
static int aorder[MAXPLY][MAXS], ascore[MAXPLY][MAXS];
static int hist[2][36][2];
static int killer[MAXPLY][2];           // sq*2+type, -1 none
static u64 triesDef[65], triesAtt[65];  // cutoff position histograms

#define ROLE_ATT ((u128)1 << 126)
#define ROLE_DEF ((u128)1 << 125)

static inline TTE *probe(u128 k) {
    u64 h = hash128(k) & ttmask & ~1ULL;
    for (int i = 0; i < 2; i++) {
        TTE *e = &tt[h + i];
        if (e->k0 == (u64)k && e->k1 == (u64)(k >> 64)) return e;
    }
    return NULL;
}

static inline int worth(const TTE *e) { return (e->win_d != 255 ? 100 : 0) + e->fail_d; }

static inline void store(u128 k, int win_d, int fail_d, u64 best) {
    u64 h = hash128(k) & ttmask & ~1ULL;
    TTE *a = &tt[h], *b = &tt[h + 1], *e = NULL;
    if (a->k0 == (u64)k && a->k1 == (u64)(k >> 64)) e = a;
    else if (b->k0 == (u64)k && b->k1 == (u64)(k >> 64)) e = b;
    if (e) {
        if (win_d < e->win_d) e->win_d = win_d;
        if (fail_d > e->fail_d) e->fail_d = fail_d;
        if (best) e->best = best;
        return;
    }
    e = worth(a) <= worth(b) ? a : b;
    e->k0 = (u64)k; e->k1 = (u64)(k >> 64);
    e->win_d = win_d; e->fail_d = fail_d; e->best = best;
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
static inline int threats(u64 me, u64 occ) {
    u64 E = ~occ & FULL; int t = 0;
    for (int k = 0; k < 4; k++) {
        int o = VOFF[k];
        u64 a1 = me >> o, a2 = me >> (2 * o), e1 = E >> o, e2 = E >> (2 * o);
        t += __builtin_popcountll(((me & a1 & e2) | (me & e1 & a2) | (E & a1 & a2)) & VMASK[k]);
    }
    return t;
}
static inline int eval_after(const Succ *x) {
    int justC = x->oC, nextC = x->mC;
    int justCatsOn = __builtin_popcountll(x->opp & x->cat);
    int nextCatsOn = __builtin_popcountll(x->mine & x->cat);
    u64 occ = x->mine | x->opp;
    return 1000 * justC - 1000 * nextC + 60 * justCatsOn - 60 * nextCatsOn
         + 40 * threats(x->opp, occ) - 40 * threats(x->mine, occ)
         + 3 * __builtin_popcountll(x->opp) - 3 * __builtin_popcountll(x->mine);
}

static inline void to_state(const Succ *x, St *t) {
    t->mk = x->mine & ~x->cat; t->mc = x->mine & x->cat;
    t->ok = x->opp & ~x->cat;  t->oc = x->opp & x->cat;
    t->mC = x->mC; t->oC = x->oC;
}

static int cmp_desc(const void *a, const void *b, void *sc) {
    const int *s = sc; int x = *(const int *)a, y = *(const int *)b;
    return (s[y] > s[x]) - (s[y] < s[x]);
}

// glibc's qsort_r; BSD and macOS take the context first. Moves with equal scores may be ordered
// differently by other C libraries, which changes node counts but not results.
#ifdef __APPLE__
static int cmp_desc_bsd(void *sc, const void *a, const void *b) { return cmp_desc(a, b, sc); }
#define QSORT_R(base, n, sz, cmp, ctx) qsort_r((base), (n), (sz), (ctx), cmp_desc_bsd)
#else
#define QSORT_R(base, n, sz, cmp, ctx) qsort_r((base), (n), (sz), (cmp), (ctx))
#endif

static int prepare(const St *s, int ply, int role, int *win, int d, u64 bestHint) {
    Succ *buf = arena[ply];
    int n = gen(s, buf, win, 1);
    if (*win) return 0;
    u128 *ks = akeys[ply];
    int *sc = ascore[ply], *ord = aorder[ply];
    for (int j = 0; j < n; j++) {
        u128 k = succ_key(&buf[j]);
        ks[j] = k;
        int mv = buf[j].sq * 2 + buf[j].type;
        int v = eval_after(&buf[j]) + hist[role][buf[j].sq][buf[j].type];
        if (bestHint && (u64)k == bestHint) v += 1 << 26;
        if (killer[ply][0] == mv) v += 1 << 22; else if (killer[ply][1] == mv) v += 1 << 21;
        TTE *e = probe(k | (role == 0 ? ROLE_DEF : ROLE_ATT));
        if (e) {
            if (role == 0) { if (e->win_d <= d - 1) v += 1 << 28; else if (e->fail_d >= d - 1) v -= 1 << 28; }
            else           { if (e->fail_d >= d - 1) v += 1 << 28; else if (e->win_d <= d - 1) v -= 1 << 28; }
        }
        sc[j] = v; ord[j] = j;
    }
    QSORT_R(ord, n, sizeof(int), cmp_desc, sc);
#ifdef RANDDEF
    if (role == 1) {   // test: defender moves in random order
        static u64 r = 0x9E3779B97F4A7C15ULL;
        for (int i = n - 1; i > 0; i--) { r ^= r << 13; r ^= r >> 7; r ^= r << 17; int j = r % (i + 1); int t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
    }
#endif
    return n;
}

static inline void add_killer(int ply, int mv) {
    if (killer[ply][0] != mv) { killer[ply][1] = killer[ply][0]; killer[ply][0] = mv; }
}

static int defend(const St *s, u128 key, int d, int ply);

static int attack(const St *s, u128 key, int d, int ply) {
    nodes++;
    if (d < 1) return 0;
    u128 tk = key | ROLE_ATT;
    TTE *e = probe(tk);
    if (e) { if (e->win_d <= d) return 1; if (e->fail_d >= d) return 0; }
    if ((nodes & 0xFFFF) == 0 && now() > deadline) timed_out = 1;
    if (timed_out) return 0;
    int w;
    int m = prepare(s, ply, 0, &w, d, e ? e->best : 0);
    if (w) { store(tk, 1, 0, 0); return 1; }
    if (d < 3) { store(tk, 255, d, 0); return 0; }
    for (int i = 0; i < m; i++) {
        int j = aorder[ply][i];
        St t; to_state(&arena[ply][j], &t);
        if (defend(&t, akeys[ply][j], d - 1, ply + 1)) {
            triesAtt[i < 64 ? i : 64]++;
            hist[0][arena[ply][j].sq][arena[ply][j].type] += d * d;
            add_killer(ply, arena[ply][j].sq * 2 + arena[ply][j].type);
            store(tk, d, 0, (u64)akeys[ply][j]);
            return 1;
        }
        if (timed_out) return 0;
    }
    store(tk, 255, d, 0);
    return 0;
}

static int defend(const St *s, u128 key, int d, int ply) {
    nodes++;
    if (d < 2) return 0;
    u128 tk = key | ROLE_DEF;
    TTE *e = probe(tk);
    if (e) { if (e->win_d <= d) return 1; if (e->fail_d >= d) return 0; }
    if ((nodes & 0xFFFF) == 0 && now() > deadline) timed_out = 1;
    if (timed_out) return 0;
    int w;
    int m = prepare(s, ply, 1, &w, d, e ? e->best : 0);
    if (w) { store(tk, 255, 254, 0); return 0; }
    for (int i = 0; i < m; i++) {
        int j = aorder[ply][i];
        St t; to_state(&arena[ply][j], &t);
        if (!attack(&t, akeys[ply][j], d - 1, ply + 1)) {
            if (timed_out) return 0;
            triesDef[i < 64 ? i : 64]++;
            hist[1][arena[ply][j].sq][arena[ply][j].type] += d * d;
            add_killer(ply, arena[ply][j].sq * 2 + arena[ply][j].type);
            store(tk, 255, d, (u64)akeys[ply][j]);
            return 0;
        }
    }
    store(tk, d, 0, 0);
    return 1;
}

static void stats_line(const char *label, u64 *h) {
    u64 n = 0, s = 0, first = h[0];
    for (int i = 0; i <= 64; i++) { n += h[i]; s += h[i] * (u64)(i + 1); }
    printf("    %s cutoffs: %llu, first move %.1f%%, mean moves tried %.2f\n", label,
           (unsigned long long)n, n ? 100.0 * first / n : 0, n ? (double)s / n : 0);
}

int main(int argc, char **argv) {
    if (argc < 7) { fprintf(stderr, "usage: %s N P maxdepth seconds tt_log2 oracle_from\n", argv[0]); return 1; }
    N = atoi(argv[1]); P = atoi(argv[2]);
    int maxd = atoi(argv[3]); double secs = atof(argv[4]);
    int lg = atoi(argv[5]), oracle_from = atoi(argv[6]);
    init_tables(); init_vmask();
    tt = calloc((size_t)1 << lg, sizeof(TTE));
    if (!tt) { fprintf(stderr, "no memory for TT\n"); return 1; }
    ttmask = ((u64)1 << lg) - 1;
    for (u64 i = 0; i <= ttmask; i++) tt[i].win_d = 255;
    memset(killer, -1, sizeof killer);
    double t0 = now(); deadline = t0 + secs;
    St s0 = {0, 0, 0, 0, 0, 0};
    u128 k0 = canon(0, 0, 0, 0, 0);
    for (int d = 1; d <= maxd && !timed_out; d++) {
        memset(triesDef, 0, sizeof triesDef); memset(triesAtt, 0, sizeof triesAtt);
        u64 n0 = nodes; double ts = now();
        int r = (d & 1) ? attack(&s0, k0, d, 0) : defend(&s0, k0, d, 0);
        if (timed_out) { printf("depth %d: timed out after %.0fs\n", d, now() - t0); break; }
        printf("depth %2d (%s win?): %s  nodes %llu  %.1fs\n", d, (d & 1) ? "first" : "second", r ? "YES" : "no",
               (unsigned long long)(nodes - n0), now() - ts);
        stats_line("defender refutation", triesDef);
        stats_line("attacker win", triesAtt);
        fflush(stdout);
        if (d >= oracle_from) {
            // forget results, keep remembered moves, search the same depth again
            for (u64 i = 0; i <= ttmask; i++) { tt[i].win_d = 255; tt[i].fail_d = 0; }
            memset(triesDef, 0, sizeof triesDef);
            u64 n1 = nodes; double to = now();
            int r2 = (d & 1) ? attack(&s0, k0, d, 0) : defend(&s0, k0, d, 0);
            if (timed_out) { printf("  oracle depth %d: timed out\n", d); break; }
            printf("  oracle re-search depth %2d: %s nodes %llu  %.1fs\n", d, r2 ? "YES" : "no",
                   (unsigned long long)(nodes - n1), now() - to);
            stats_line("defender refutation (oracle)", triesDef);
            fflush(stdout);
        }
        if (r) { printf("RESULT %s wins within %d plies\n", (d & 1) ? "first" : "second", d); break; }
    }
    printf("total nodes %llu, %.0fs\n", (unsigned long long)nodes, now() - t0);
    return 0;
}
