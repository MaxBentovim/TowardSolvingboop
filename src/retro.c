// retro.c - strong solution of a boop. variant by retrograde analysis over all its candidate positions,
// one coupled pair of layers of cat totals at a time (the method the paper proposes for the full game),
// with the distance to the end of every position.
//
// Positions: the candidate positions of Proposition 1, seen from the player to move and reduced by the
// board's 8 symmetries: each player has at most P-1 pieces on the board and no more kittens or cats than
// the inventory allows, and the player who has just moved has no three cats in a row. The canonical image
// is the one boop.c uses (the smallest packed key), so values can be compared with boop.c's.
//
// Index: no hash table. Within a layer (a,b) (cat totals of the player to move and of the opponent), a
// position's raw rank is the offset of its count tuple (kittens and cats of each player on the board),
// plus the colex rank of its occupied squares times the number of ways to assign the pieces to them, plus
// the rank of that assignment. A bitmap over raw ranks marks the canonical candidates, and a count stored
// every 448 bits turns a raw rank into the position's index in the layer's table of values.
//
// Solving: pairs {(a,b),(b,a)} in decreasing order of a+b. A move either keeps the pair (no kitten
// graduates) or leads to a pair with more cats, already solved (Lemma 1). Within a pair, pass t resolves a
// position
//   - as a win in L+1 plies if a successor is a known loss in L <= t-1 plies (the shortest such L), or
//   - once every successor is known: a win in L+1 plies if one is a loss (the shortest L), else a draw if
//     one is a draw, else a loss in W+1 plies (W the longest win among them).
// Every position at distance d is resolved by the end of pass d, so values and distances are those of
// optimal play: the winner wins as fast as possible, the loser loses as slowly as possible. A pass that
// resolves nothing jumps to the next pass at which a known loss can resolve a position, or ends the pair;
// the positions left are draws (endless play). A check pass then goes through every candidate: its value must
// follow from its successors' by those conditions, and looking the position up must lead back to its own entry.
// If one is wrong the run says which, reports nothing and ends with exit code 3. A forward pass from the empty
// board then marks the positions reachable in play and prints their statistics in boop.c's format, for comparison.
//
// The run keeps its tables in a work folder, stops after a time budget and resumes from there: run it
// again with the same arguments until it prints DONE (exit code 0; exit code 2 means run it again). The folder
// records the variant and the rules, and a program built for other rules refuses it.
//
// Usage: ./retro N P workdir [seconds [threads]]     solve, check, reach, report (default 1e9 s, 1 thread);
//                                                    with 0 seconds one pass a run
//        ./retro N P workdir query < keys            value of each position (hex keys as in boop.c)
//        ./retro N P workdir pv                      a line of optimal play from the empty board
//        ./retro N P workdir sample a b count seed   random candidates of layer (a,b) with their values
//        ./retro N P workdir proof                   size of a proof graph of the empty board's value
//        ./retro N P workdir adopt [threads]         take over a finished folder of version 1.5 or earlier, which did
//                                                    not record its rules: checks all of it under this program's rules
//                                                    first, and leaves it as it was if one value is wrong
// Build with -DRULEBOOK for the rules that let the player choose between a line of three and any one piece.

#define NO_MAIN
#include "boop.c"
#include "moves.h"
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>

#define DRAWV 0xFFFFu
#define INFV 0xFFFFFFFFu
#define HB 1024                    // distance histogram bins; longer distances go to the last bin
#define MAXT 512                   // count tuples per layer
#define MAXSUCC 4096

#ifdef RULEBOOK
enum { RULES = 2 };
#else
enum { RULES = 1 };
#endif
static const char *RULES_NAME[] = {"unknown rules", "the line first (bga)", "the player's choice (rulebook)"};

static void die(const char *m) { fprintf(stderr, "retro: %s\n", m); exit(1); }

static double number(const char *s, double least, double most, const char *what) {
    char *end;
    double x = strtod(s, &end);
    if (end != s && !*end && x >= least && x <= most) return x;
    fprintf(stderr, "retro: %s must be a number from %g to %g, not \"%s\"\n", what, least, most, s);
    exit(1);
}
static int whole(const char *s, int least, int most, const char *what) {
    double x = number(s, least, most, what);
    if (x != (int)x) { fprintf(stderr, "retro: %s must be a whole number\n", what); exit(1); }
    return (int)x;
}

static u64 binom[40][40];
static uint16_t *seqrank[17];      // seqrank[k][code]: rank of a type sequence among those with its counts
static u32 *seqlist[8][8][8][8];   // the codes of a count class, in rank order
static u32 seqcnt[8][8][8][8];

typedef struct {
    int a, b, ntup;
    int tc[MAXT][4], tk[MAXT];
    u64 toff[MAXT], tM[MAXT], tS[MAXT];
    short tidx[8][8][8][8];
    u64 R, nblk, n;
    u64 *bm;                       // per block of 448 raw ranks: count of candidates before it, 7 words of bits
    uint16_t *v;                   // 0 unknown, odd d: win in d plies, even d: loss in d plies, DRAWV: draw
    u64 *rb, *eb;                  // reach phase: reached, expanded (one bit per candidate)
    int dirty, rdirty;
} Layer;
static Layer LY[8][8];

static inline u64 gosper(u64 c) {
    u64 t = c | (c - 1);
    return (t + 1) | (((~t & -~t) - 1) >> (__builtin_ctzll(c) + 1));
}

static u64 colex_unrank(u64 r, int k) {
    u64 m = 0;
    for (int i = k; i >= 1; i--) {
        int p = i - 1;
        while (p + 1 < 40 && binom[p + 1][i] <= r) p++;
        m |= 1ULL << p;
        r -= binom[p][i];
    }
    return m;
}

static void init_comb(void) {
    for (int n = 0; n < 40; n++) {
        binom[n][0] = 1;
        for (int k = 1; k <= n; k++) binom[n][k] = binom[n - 1][k - 1] + binom[n - 1][k];
    }
    int KMAX = 2 * (P - 1);
    if (KMAX > 16) die("too many pieces for the sequence tables");
    for (int pass = 0; pass < 2; pass++) {
        static u32 fill[8][8][8][8];
        memset(fill, 0, sizeof fill);
        for (int k = 0; k <= KMAX; k++) {
            u32 ncode = 1u << (2 * k);
            if (pass == 0) seqrank[k] = malloc((size_t)ncode * 2);
            for (u32 code = 0; code < ncode; code++) {
                int c[4] = {0, 0, 0, 0};
                for (int i = 0; i < k; i++) c[(code >> (2 * i)) & 3]++;
                if (c[0] > 7 || c[1] > 7 || c[2] > 7 || c[3] > 7) { if (pass == 0) seqrank[k][code] = 0xFFFF; continue; }
                if (pass == 0) seqrank[k][code] = (uint16_t)seqcnt[c[0]][c[1]][c[2]][c[3]]++;
                else seqlist[c[0]][c[1]][c[2]][c[3]][fill[c[0]][c[1]][c[2]][c[3]]++] = code;
            }
        }
        if (pass == 0)
            for (int a = 0; a < 8; a++) for (int b = 0; b < 8; b++) for (int c = 0; c < 8; c++) for (int d = 0; d < 8; d++)
                if (seqcnt[a][b][c][d]) seqlist[a][b][c][d] = malloc(seqcnt[a][b][c][d] * 4);
    }
}

static void init_layers(void) {
    for (int a = 0; a <= P; a++)
        for (int b = 0; b <= P; b++) {
            Layer *L = &LY[a][b];
            memset(L->tidx, -1, sizeof L->tidx);
            L->a = a; L->b = b; L->ntup = 0; L->R = 0;
            for (int mk = 0; mk < P; mk++) for (int mc = 0; mc < P; mc++) {
                if (mk + mc > P - 1 || mk > P - a || mc > a) continue;
                for (int ok = 0; ok < P; ok++) for (int oc = 0; oc < P; oc++) {
                    if (ok + oc > P - 1 || ok > P - b || oc > b) continue;
                    int k = mk + mc + ok + oc;
                    if (k > S) continue;
                    if (L->ntup == MAXT) die("too many count tuples");
                    int t = L->ntup++;
                    L->tc[t][0] = mk; L->tc[t][1] = mc; L->tc[t][2] = ok; L->tc[t][3] = oc;
                    L->tk[t] = k;
                    L->tM[t] = seqcnt[mk][mc][ok][oc];
                    L->tS[t] = binom[S][k];
                    L->toff[t] = L->R;
                    L->R += L->tS[t] * L->tM[t];
                    L->tidx[mk][mc][ok][oc] = (short)t;
                }
            }
            L->nblk = (L->R + 447) / 448;
        }
}

static inline u64 rawrank(const Layer *L, u64 mk, u64 mc, u64 ok, u64 oc) {
    int c0 = __builtin_popcountll(mk), c1 = __builtin_popcountll(mc);
    int c2 = __builtin_popcountll(ok), c3 = __builtin_popcountll(oc);
    if ((c0 | c1 | c2 | c3) > 7) die("count out of range");
    int t = L->tidx[c0][c1][c2][c3];
    if (t < 0) die("position outside its layer's count tuples");
    u64 occ = mk | mc | ok | oc, hi = ok | oc, lo = mc | oc, r = 0;
    u32 code = 0;
    int i = 0;
    while (occ) {
        int p = __builtin_ctzll(occ);
        occ &= occ - 1;
        r += binom[p][i + 1];
        code |= (u32)((((hi >> p) & 1) << 1) | ((lo >> p) & 1)) << (2 * i);
        i++;
    }
    return L->toff[t] + r * L->tM[t] + seqrank[i][code];
}

static inline int bit_get(const Layer *L, u64 r) {
    u64 b = r / 448, o = r % 448;
    return (int)((L->bm[8 * b + 1 + (o >> 6)] >> (o & 63)) & 1);
}

static inline u64 bit_rank(const Layer *L, u64 r) {      // candidates before raw rank r
    u64 b = r / 448, o = r % 448;
    const u64 *w = L->bm + 8 * b;
    u64 x = w[0];
    int j = (int)(o >> 6);
    for (int i = 0; i < j; i++) x += __builtin_popcountll(w[1 + i]);
    return x + __builtin_popcountll(w[1 + j] & ((1ULL << (o & 63)) - 1));
}

static inline int is_canonical(u64 mine, u64 opp, u64 cat) {
    for (int t = 1; t < 8; t++) {
        u64 c = xf(t, cat);
        if (c != cat) { if (c < cat) return 0; continue; }
        u64 o = xf(t, opp);
        if (o != opp) { if (o < opp) return 0; continue; }
        if (xf(t, mine) < mine) return 0;
    }
    return 1;
}

static inline void canon3(u64 *mine, u64 *opp, u64 *cat) {
    u64 bm = *mine, bo = *opp, bc = *cat;
    for (int t = 1; t < 8; t++) {
        u64 c = xf(t, *cat);
        if (c > bc) continue;
        if (c < bc) { bc = c; bo = xf(t, *opp); bm = xf(t, *mine); continue; }
        u64 o = xf(t, *opp);
        if (o > bo) continue;
        if (o < bo) { bo = o; bm = xf(t, *mine); continue; }
        u64 m = xf(t, *mine);
        if (m < bm) bm = m;
    }
    *mine = bm; *opp = bo; *cat = bc;
}

// ---------------- chunks and threads ----------------
typedef struct { unsigned char a, b; short tup; u32 s0, s1; } Chunk;
static Chunk *CH;
static u32 nch, chcap;

static void add_layer_chunks(int a, int b) {
    Layer *L = &LY[a][b];
    for (int t = 0; t < L->ntup; t++) {
        u64 per = (1ULL << 18) / L->tM[t];
        if (per < 1) per = 1;
        for (u64 s0 = 0; s0 < L->tS[t]; s0 += per) {
            if (nch == chcap) { chcap = chcap ? 2 * chcap : 4096; CH = realloc(CH, (size_t)chcap * sizeof(Chunk)); }
            u64 s1 = s0 + per < L->tS[t] ? s0 + per : L->tS[t];
            CH[nch++] = (Chunk){(unsigned char)a, (unsigned char)b, (short)t, (u32)s0, (u32)s1};
        }
    }
}

typedef struct {
    // per thread
    Succ succ[MAXSUCC];
    Layer *lay[MAXSUCC];
    u64 raw[MAXSUCC], idx[MAXSUCC], key[MAXSUCC];
    uint16_t vals[MAXSUCC];
    // per chunk, merged at the end of each chunk
    u64 count, resolved, evals, lookups, bad, edges, wedges, w, l, d, expanded;
    u32 nextEvent, maxw, maxl;
    u64 hw[HB], hl[HB];
    int hmax;
} Tls;

typedef void (*PosFn)(Layer *L, u64 idx, u64 mk, u64 mc, u64 ok, u64 oc, Tls *tl);

static void iterate_chunk(const Chunk *c, int all, PosFn fn, Tls *tl) {
    Layer *L = &LY[c->a][c->b];
    int t = c->tup, k = L->tk[t];
    u64 M = L->tM[t];
    const int *cc = L->tc[t];
    const u32 *list = seqlist[cc[0]][cc[1]][cc[2]][cc[3]];
    u64 sub = colex_unrank(c->s0, k);
    u64 raw = L->toff[t] + (u64)c->s0 * M;
    u64 idx = all ? 0 : bit_rank(L, raw);
    u64 sq[16];
    for (u64 si = c->s0; si < c->s1; si++) {
        u64 x = sub;
        for (int i = 0; i < k; i++) { sq[i] = x & -x; x &= x - 1; }
        for (u64 q = 0; q < M; q++, raw++) {
            if (!all && !bit_get(L, raw)) continue;
            u32 code = list[q];
            u64 m4[4] = {0, 0, 0, 0};
            for (int i = 0; i < k; i++) m4[(code >> (2 * i)) & 3] |= sq[i];
            fn(L, all ? raw : idx, m4[0], m4[1], m4[2], m4[3], tl);
            if (!all) idx++;
        }
        if (k) sub = gosper(sub);
    }
}

static double deadline;
static int nthreads = 1;
static PosFn job_fn;
static int job_all;
static u32 job_next, job_end;
static pthread_mutex_t job_mu = PTHREAD_MUTEX_INITIALIZER;
static void (*job_merge)(Tls *tl, const Chunk *c);

static void tls_clear(Tls *tl) {
    tl->count = tl->resolved = tl->evals = tl->lookups = tl->bad = tl->edges = tl->wedges = 0;
    tl->w = tl->l = tl->d = tl->expanded = 0;
    tl->nextEvent = INFV; tl->maxw = tl->maxl = 0;
    for (int i = 0; i <= tl->hmax; i++) tl->hw[i] = tl->hl[i] = 0;
    tl->hmax = 0;
}

static void *worker(void *arg) {
    Tls *tl = arg;
    for (;;) {
        if (now() > deadline) break;
        u32 i = __atomic_fetch_add(&job_next, 1, __ATOMIC_RELAXED);
        if (i >= job_end) break;
        tls_clear(tl);
        iterate_chunk(&CH[i], job_all, job_fn, tl);
        pthread_mutex_lock(&job_mu);
        job_merge(tl, &CH[i]);
        pthread_mutex_unlock(&job_mu);
    }
    return NULL;
}

static Tls *TL;
// Runs chunks [start, nch) until done or the deadline; returns the first chunk not done.
static u32 run_chunks(u32 start, int all, PosFn fn, void (*merge)(Tls *, const Chunk *)) {
    job_fn = fn; job_all = all; job_next = start; job_end = nch; job_merge = merge;
    pthread_t th[64];
    for (int i = 0; i < nthreads; i++) if (pthread_create(&th[i], NULL, worker, &TL[i])) die("cannot start a thread");
    for (int i = 0; i < nthreads; i++) if (pthread_join(th[i], NULL)) die("cannot wait for a thread");
    return job_next < nch ? job_next : nch;
}

// ---------------- successor lookups ----------------
static inline void lookup_index(Tls *tl, int n) {
    for (int j = 0; j < n; j++) {
        Succ *x = &tl->succ[j];
        Layer *M = &LY[x->mC][x->oC];
        u64 mine = x->mine, opp = x->opp, cat = x->cat;
        canon3(&mine, &opp, &cat);
        u64 r = rawrank(M, mine & ~cat, mine & cat, opp & ~cat, opp & cat);
        tl->lay[j] = M; tl->raw[j] = r;
        __builtin_prefetch(&M->bm[8 * (r / 448)]);
    }
    for (int j = 0; j < n; j++) {
        Layer *M = tl->lay[j];
        u64 r = tl->raw[j];
        if (!bit_get(M, r)) die("a successor is not a candidate position");
        tl->idx[j] = bit_rank(M, r);
    }
}

static inline void lookup_values(Tls *tl, int n) {
    lookup_index(tl, n);
    for (int j = 0; j < n; j++) __builtin_prefetch(&tl->lay[j]->v[tl->idx[j]]);
    for (int j = 0; j < n; j++) tl->vals[j] = __atomic_load_n(&tl->lay[j]->v[tl->idx[j]], __ATOMIC_RELAXED);
}

static int cmp_u64(const void *a, const void *b) {
    u64 x = *(const u64 *)a, y = *(const u64 *)b;
    return x < y ? -1 : x > y;
}

static int distinct_successors(Tls *tl, int n) {      // after lookup_index
    for (int j = 0; j < n; j++) {
        Layer *M = tl->lay[j];
        tl->key[j] = ((u64)(M->a * 8 + M->b) << 48) | tl->idx[j];
    }
    qsort(tl->key, n, sizeof(u64), cmp_u64);
    int m = 0;
    for (int j = 0; j < n; j++) if (j == 0 || tl->key[j] != tl->key[j - 1]) m++;
    return m;
}

static inline void hist_add(Tls *tl, uint16_t v) {
    int d = v < HB ? v : HB - 1;
    if (v & 1) tl->hw[d]++; else tl->hl[d]++;
    if (d > tl->hmax) tl->hmax = d;
}

// ---------------- state ----------------
enum { PH_BUILD, PH_SOLVE, PH_CHECK, PH_REACH, PH_DONE };
typedef struct {
    u64 cand, evals, lookups, w, l, d;
    u32 passes, lastpass, maxw, maxl;
    double secs;
    u64 cevals, clookups;              // evaluations and lookups in passes over cached successor lists
    u32 gpasses, cpasses;              // passes that generated moves, passes over cached lists
    u64 spare[4];
} PairStat;

typedef struct {
    u32 magic, version, N, P;
    u32 phase, pairk, t, nextchunk, nextEvent, split, G, runs;
    u64 resolved;
    u32 vgen[8][8], rgen[8][8];
    PairStat ps[64];
    u64 cbad, cchecked, clookups, cedges[8][8], cw[8][8], cl[8][8], cd[8][8];
    u32 cmaxw[8][8], cmaxl[8][8];
    u64 hw_all[HB], hl_all[HB], hw_fin[HB], hl_fin[HB];
    double bsecs, csecs, rsecs, tsecs;
    u32 rpairk, rpass, rsplit;
    u64 rcount, redges, rw, rl, rd, rexp;
    u64 hw_r[HB], hl_r[HB];
    u32 rules, threads;                // from version 2 on: RULES of the program that checked the tables; threads of the solve
    u64 rwedges;                       // distinct successors of reachable positions with a win in one
    u64 spare[62];
} State;                               // the size and the older fields are those of version 1
#define MAGIC 0x504f4f42u
static State st;
static char WD[900];
static int npairs, pairA[64], pairB[64];

static void path(char *buf, const char *what, int a, int b, u32 g) {
    if (a < 0) snprintf(buf, 1024, "%s/%s", WD, what);
    else snprintf(buf, 1024, "%s/%s_%d_%d_%u.bin", WD, what, a, b, g);
}

static void save_blob(const char *p, const void *data, size_t bytes) {
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *f = fopen(tmp, "wb");
    if (!f) die("cannot write to the work folder");
    if (bytes && fwrite(data, 1, bytes, f) != bytes) die("short write");
    if (fflush(f) || fsync(fileno(f))) die("cannot flush");
    fclose(f);
    if (rename(tmp, p)) die("cannot rename");
}

static int load_blob(const char *p, void *data, size_t bytes) {
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    if (bytes && fread(data, 1, bytes, f) != bytes) die("short read");
    fclose(f);
    return 1;
}

static size_t rwords(const Layer *L) { return (size_t)((L->n + 63) / 64); }

static void checkpoint(void) {
    u32 G = st.G + 1;
    char p[1024];
    u32 oldv[8][8], oldr[8][8];
    memcpy(oldv, st.vgen, sizeof oldv);
    memcpy(oldr, st.rgen, sizeof oldr);
    for (int a = 0; a <= P; a++)
        for (int b = 0; b <= P; b++) {
            Layer *L = &LY[a][b];
            if (L->dirty) { path(p, "val", a, b, G); save_blob(p, L->v, L->n * 2); st.vgen[a][b] = G; }
            if (L->rdirty && L->rb) {
                path(p, "reach", a, b, G);
                size_t w = rwords(L);
                u64 *buf = malloc(w * 16);
                memcpy(buf, L->rb, w * 8); memcpy(buf + w, L->eb, w * 8);
                save_blob(p, buf, w * 16);
                free(buf);
                st.rgen[a][b] = G;
            }
        }
    st.G = G;
    path(p, "state.bin", -1, -1, 0);
    save_blob(p, &st, sizeof st);
    for (int a = 0; a <= P; a++)
        for (int b = 0; b <= P; b++) {
            Layer *L = &LY[a][b];
            if (L->dirty && oldv[a][b]) { path(p, "val", a, b, oldv[a][b]); unlink(p); }
            if (L->rdirty && oldr[a][b]) { path(p, "reach", a, b, oldr[a][b]); unlink(p); }
            L->dirty = L->rdirty = 0;
        }
}

// ---------------- build ----------------
static void build_fn(Layer *L, u64 raw, u64 mk, u64 mc, u64 ok, u64 oc, Tls *tl) {
    if (__builtin_popcountll(oc) >= 3)
        for (int i = 0; i < ntrip; i++) if ((oc & triples[i]) == triples[i]) return;
    if (!is_canonical(mk | mc, ok | oc, mc | oc)) return;
    u64 b = raw / 448, o = raw % 448;
    __atomic_fetch_or(&L->bm[8 * b + 1 + (o >> 6)], 1ULL << (o & 63), __ATOMIC_RELAXED);
    tl->count++;
}
static void merge_nothing(Tls *tl, const Chunk *c) { (void)tl; (void)c; }

static void build(void) {
    double t0 = now();
    nch = 0;
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        Layer *L = &LY[a][b];
        L->bm = calloc(L->nblk * 8 + 8, 8);
        if (!L->bm) die("out of memory (bitmap)");
        add_layer_chunks(a, b);
    }
    double save = deadline; deadline = 1e300;
    run_chunks(0, 1, build_fn, merge_nothing);
    deadline = save;
    u64 total = 0;
    char p[1024];
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        Layer *L = &LY[a][b];
        u64 cum = 0;
        for (u64 k = 0; k < L->nblk; k++) {
            L->bm[8 * k] = cum;
            for (int j = 1; j < 8; j++) cum += __builtin_popcountll(L->bm[8 * k + j]);
        }
        L->n = cum; total += cum;
        path(p, "bits", a, b, 0);
        save_blob(p, L->bm, L->nblk * 64);
    }
    st.bsecs = now() - t0;
    fprintf(stderr, "built the index: %llu candidates in %.1fs\n", (unsigned long long)total, st.bsecs);
}

static void load_tables(void) {
    char p[1024];
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        Layer *L = &LY[a][b];
        L->bm = malloc((L->nblk * 8 + 8) * 8);
        if (!L->bm) die("out of memory (bitmap)");
        path(p, "bits", a, b, 0);
        if (!load_blob(p, L->bm, L->nblk * 64)) die("missing index file");
        L->n = L->nblk ? L->bm[8 * (L->nblk - 1)] : 0;
        if (L->nblk) for (int j = 1; j < 8; j++) L->n += __builtin_popcountll(L->bm[8 * (L->nblk - 1) + j]);
    }
}

static void alloc_values(void) {
    char p[1024];
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        Layer *L = &LY[a][b];
        L->v = calloc(L->n + 1, 2);
        if (!L->v) die("out of memory (values)");
        if (st.vgen[a][b]) { path(p, "val", a, b, st.vgen[a][b]); if (!load_blob(p, L->v, L->n * 2)) die("missing value file"); }
    }
}

static void alloc_reach(void) {
    char p[1024];
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        Layer *L = &LY[a][b];
        if (L->rb) continue;
        size_t w = rwords(L);
        L->rb = calloc(w + 1, 8); L->eb = calloc(w + 1, 8);
        if (!L->rb || !L->eb) die("out of memory (reach)");
        if (st.rgen[a][b]) {
            u64 *buf = malloc(w * 16 + 16);
            path(p, "reach", a, b, st.rgen[a][b]);
            if (!load_blob(p, buf, w * 16)) die("missing reach file");
            memcpy(L->rb, buf, w * 8); memcpy(L->eb, buf + w, w * 8);
            free(buf);
        }
    }
}

// ---------------- solve ----------------
static u32 cur_t;
static void solve_fn(Layer *L, u64 idx, u64 mk, u64 mc, u64 ok, u64 oc, Tls *tl) {
    if (__atomic_load_n(&L->v[idx], __ATOMIC_RELAXED)) return;
    St s = {mk, mc, ok, oc, L->a, L->b};
    int w, n = gen(&s, tl->succ, &w, 1);
    tl->evals++;
    u32 res = 0;
    if (w) res = 1;
    else {
        if (n <= 0) die("a position without moves");
        lookup_values(tl, n);
        tl->lookups += n;
        u32 minL = INFV, maxW = 0;
        int unk = 0, drw = 0;
        for (int j = 0; j < n; j++) {
            u32 v = tl->vals[j];
            if (!v) unk = 1;
            else if (v == DRAWV) drw = 1;
            else if (v & 1) { if (v > maxW) maxW = v; }
            else if (v < minL) minL = v;
        }
        if (minL < cur_t) res = minL + 1;
        else if (!unk) res = minL != INFV ? minL + 1 : drw ? DRAWV : maxW + 1;
        else if (minL != INFV && minL + 1 < tl->nextEvent) tl->nextEvent = minL + 1;
    }
    if (res) {
        if (res != DRAWV && res >= 0xFFF0) die("distance overflow");
        __atomic_store_n(&L->v[idx], (uint16_t)res, __ATOMIC_RELAXED);
        tl->resolved++;
    }
}

static void merge_solve(Tls *tl, const Chunk *c) {
    st.resolved += tl->resolved;
    PairStat *ps = &st.ps[st.pairk];
    ps->evals += tl->evals; ps->lookups += tl->lookups;
    if (tl->nextEvent < st.nextEvent) st.nextEvent = tl->nextEvent;
    if (tl->resolved) LY[c->a][c->b].dirty = 1;
}

static void finish_pair(int k) {
    PairStat *ps = &st.ps[k];
    int A = pairA[k], B = pairB[k];
    for (int s = 0; s < 2; s++) {
        Layer *L = s ? &LY[B][A] : &LY[A][B];
        if (s && A == B) break;
        for (u64 i = 0; i < L->n; i++) {
            uint16_t v = L->v[i];
            if (!v) { L->v[i] = DRAWV; v = DRAWV; L->dirty = 1; }
            if (v == DRAWV) ps->d++;
            else if (v & 1) { ps->w++; if (v > ps->maxw) ps->maxw = v; }
            else { ps->l++; if (v > ps->maxl) ps->maxl = v; }
        }
        ps->cand += L->n;
        L->dirty = 1;
    }
}

static int solve_step(void) {               // one pass, or what is left of it; 0 if out of time
    int k = st.pairk, A = pairA[k], B = pairB[k];
    nch = 0;
    add_layer_chunks(A, B);
    if (A != B) add_layer_chunks(B, A);
    cur_t = st.t;
    st.threads = nthreads;
    double t0 = now();
    u32 done = run_chunks(st.nextchunk, 0, solve_fn, merge_solve);
    st.ps[k].secs += now() - t0;
    if (done < nch) { st.nextchunk = done; st.split = 1; return 0; }
    PairStat *ps = &st.ps[k];
    ps->passes++; ps->lastpass = st.t;
    fprintf(stderr, "pair {%d,%d} pass %u: %llu resolved%s\n", A, B, st.t, (unsigned long long)st.resolved,
            st.split ? " (pass split across runs)" : "");
    int finished = 0;
    if (st.resolved || st.split) st.t++;
    else if (st.nextEvent != INFV) st.t = st.nextEvent;
    else finished = 1;
    st.nextchunk = 0; st.resolved = 0; st.split = 0; st.nextEvent = INFV;
    if (finished) {
        finish_pair(k);
        fprintf(stderr, "pair {%d,%d} done: %llu candidates, win %llu loss %llu draw %llu, %u passes, %.1fs\n", A, B,
                (unsigned long long)ps->cand, (unsigned long long)ps->w, (unsigned long long)ps->l,
                (unsigned long long)ps->d, ps->passes, ps->secs);
        st.pairk++; st.t = 1;
        if (st.pairk == (u32)npairs) st.phase = PH_CHECK;
        checkpoint();
    }
    return 1;
}

// ---------------- check ----------------
static int value_of(u64 mine, u64 opp, u64 cat, int mC, int oC, Layer **lo, u64 *io);
static void print_value(FILE *f, int v);
static u32 shown;
static void check_fn(Layer *L, u64 idx, u64 mk, u64 mc, u64 ok, u64 oc, Tls *tl) {
    uint16_t val = L->v[idx];
    St s = {mk, mc, ok, oc, L->a, L->b};
    int w, n = gen(&s, tl->succ, &w, 1);
    u32 want = 0;                                            // the value that follows from the successors; 0: none does
    if (w) want = 1;
    else {
        lookup_values(tl, n);
        tl->lookups += n;
        tl->edges += distinct_successors(tl, n);
        u32 minL = INFV, maxW = 0;
        int unk = 0, drw = 0;
        for (int j = 0; j < n; j++) {
            u32 v = tl->vals[j];
            if (!v) unk = 1;
            else if (v == DRAWV) drw = 1;
            else if (v & 1) { if (v > maxW) maxW = v; }
            else if (v < minL) minL = v;
        }
        if (n > 0 && !unk) want = minL != INFV ? minL + 1 : drw ? DRAWV : maxW + 1;
    }
    Layer *own; u64 at = 0;                                  // the position must be found where it is stored
    int found = value_of(mk | mc, ok | oc, mc | oc, L->a, L->b, &own, &at) >= 0 && own == L && at == idx;
    if (!want || val != want || !found) {
        tl->bad++;
        if (__atomic_fetch_add(&shown, 1, __ATOMIC_RELAXED) < 10) {
            char key[40];
            hexkey(pack(mk | mc, ok | oc, mc | oc, L->a, L->b), key);
            pthread_mutex_lock(&job_mu);
            fprintf(stderr, "WRONG %s in layer (%d,%d): the table has ", key, L->a, L->b);
            print_value(stderr, val);
            fprintf(stderr, ", its successors give ");
            print_value(stderr, (int)want);
            fprintf(stderr, found ? "\n" : "; it is not found at its own entry\n");
            pthread_mutex_unlock(&job_mu);
        }
    }
    tl->count++;
    if (val == DRAWV) tl->d++;
    else if (val & 1) { tl->w++; if (val > tl->maxw) tl->maxw = val; hist_add(tl, val); }
    else { tl->l++; if (val > tl->maxl) tl->maxl = val; hist_add(tl, val); }
}

static void merge_check(Tls *tl, const Chunk *c) {
    int a = c->a, b = c->b;
    st.cbad += tl->bad; st.cchecked += tl->count; st.clookups += tl->lookups; st.cedges[a][b] += tl->edges;
    st.cw[a][b] += tl->w; st.cl[a][b] += tl->l; st.cd[a][b] += tl->d;
    if (tl->maxw > st.cmaxw[a][b]) st.cmaxw[a][b] = tl->maxw;
    if (tl->maxl > st.cmaxl[a][b]) st.cmaxl[a][b] = tl->maxl;
    for (int i = 0; i <= tl->hmax; i++) {
        st.hw_all[i] += tl->hw[i]; st.hl_all[i] += tl->hl[i];
        if (a == P && b == P) { st.hw_fin[i] += tl->hw[i]; st.hl_fin[i] += tl->hl[i]; }
    }
}

static int check_step(void) {
    nch = 0;
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) add_layer_chunks(a, b);
    double t0 = now();
    u32 done = run_chunks(st.nextchunk, 0, check_fn, merge_check);
    st.csecs += now() - t0;
    if (done < nch) { st.nextchunk = done; return 0; }
    fprintf(stderr, "check: %llu positions, %llu bad, %.1fs\n", (unsigned long long)st.cchecked,
            (unsigned long long)st.cbad, st.csecs);
    u64 candidates = 0;
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) candidates += LY[a][b].n;
    if (st.cchecked != candidates) die("the check did not go through every candidate");
    if (st.cbad) {
        fprintf(stderr, "retro: the tables are WRONG under these rules: %s. Nothing is reported or saved.\n", RULES_NAME[RULES]);
        exit(3);
    }
    st.nextchunk = 0; st.phase = PH_REACH; st.rpairk = 0; st.rpass = 0; st.rsplit = 0; st.rexp = 0;
    alloc_reach();
    // the empty board, first player to move
    Layer *L = &LY[0][0];
    u64 r = rawrank(L, 0, 0, 0, 0);
    if (!bit_get(L, r)) die("the empty board is not a candidate");
    u64 i = bit_rank(L, r);
    L->rb[i >> 6] |= 1ULL << (i & 63);
    L->rdirty = 1;
    checkpoint();
    return 1;
}

// ---------------- reach ----------------
static void reach_fn(Layer *L, u64 idx, u64 mk, u64 mc, u64 ok, u64 oc, Tls *tl) {
    u64 bit = 1ULL << (idx & 63);
    if (!(__atomic_load_n(&L->rb[idx >> 6], __ATOMIC_RELAXED) & bit)) return;
    if (__atomic_load_n(&L->eb[idx >> 6], __ATOMIC_RELAXED) & bit) return;
    St s = {mk, mc, ok, oc, L->a, L->b};
    int w, n = gen(&s, tl->succ, &w, 0);
    lookup_index(tl, n);
    for (int j = 0; j < n; j++) {
        Layer *M = tl->lay[j];
        u64 i = tl->idx[j], b2 = 1ULL << (i & 63);
        if (!(__atomic_load_n(&M->rb[i >> 6], __ATOMIC_RELAXED) & b2)) {
            __atomic_fetch_or(&M->rb[i >> 6], b2, __ATOMIC_RELAXED);
            __atomic_store_n(&M->rdirty, 1, __ATOMIC_RELAXED);
        }
    }
    if (w) tl->wedges += distinct_successors(tl, n); else tl->edges += distinct_successors(tl, n);
    __atomic_fetch_or(&L->eb[idx >> 6], bit, __ATOMIC_RELAXED);
    tl->expanded++;
    tl->count++;
    uint16_t val = L->v[idx];
    if (val == DRAWV) tl->d++;
    else if (val & 1) { tl->w++; hist_add(tl, val); }
    else { tl->l++; hist_add(tl, val); }
}

static void merge_reach(Tls *tl, const Chunk *c) {
    st.rcount += tl->count; st.redges += tl->edges; st.rwedges += tl->wedges; st.rw += tl->w; st.rl += tl->l; st.rd += tl->d;
    st.rexp += tl->expanded;
    for (int i = 0; i <= tl->hmax; i++) { st.hw_r[i] += tl->hw[i]; st.hl_r[i] += tl->hl[i]; }
    if (tl->expanded) __atomic_store_n(&LY[c->a][c->b].rdirty, 1, __ATOMIC_RELAXED);
}

static int reach_step(void) {
    int k = npairs - 1 - (int)st.rpairk, A = pairA[k], B = pairB[k];     // increasing total of cats
    nch = 0;
    add_layer_chunks(A, B);
    if (A != B) add_layer_chunks(B, A);
    double t0 = now();
    u32 done = run_chunks(st.nextchunk, 0, reach_fn, merge_reach);
    st.rsecs += now() - t0;
    if (done < nch) { st.nextchunk = done; st.rsplit = 1; return 0; }
    st.rpass++;
    int finished = !st.rexp && !st.rsplit;
    st.nextchunk = 0; st.rexp = 0; st.rsplit = 0;
    if (finished) {
        st.rpairk++; st.rpass = 0;
        if (st.rpairk == (u32)npairs) st.phase = PH_DONE;
        checkpoint();
    }
    return 1;
}

// ---------------- report ----------------
static int value_of(u64 mine, u64 opp, u64 cat, int mC, int oC, Layer **lo, u64 *io) {
    Layer *M = &LY[mC][oC];
    canon3(&mine, &opp, &cat);
    u64 r = rawrank(M, mine & ~cat, mine & cat, opp & ~cat, opp & cat);
    if (!bit_get(M, r)) return -1;
    u64 i = bit_rank(M, r);
    if (lo) *lo = M;
    if (io) *io = i;
    return M->v[i];
}

static void start_report(FILE *f, int C, u64 npos, u64 nedges, u64 w, u64 l, u64 d, const u64 *hw, const u64 *hl) {
    static Succ sb[MAXSUCC];
    static u64 keys[MAXSUCC];
    int v0 = value_of(0, 0, 0, C, C, NULL, NULL);
    St s = {0, 0, 0, 0, C, C};
    int win, n = gen(&s, sb, &win, 0), m = 0;
    for (int j = 0; j < n; j++) {
        Layer *M = NULL; u64 i = 0;
        if (value_of(sb[j].mine, sb[j].opp, sb[j].cat, sb[j].mC, sb[j].oC, &M, &i) < 0) die("a first move is not a candidate");
        keys[j] = ((u64)(M->a * 8 + M->b) << 48) | i;
    }
    qsort(keys, n, sizeof(u64), cmp_u64);
    int fw = 0, fl = 0, fd = 0;
    for (int j = 0; j < n; j++) {
        if (j && keys[j] == keys[j - 1]) continue;
        m++;
        Layer *M = &LY[(keys[j] >> 48) / 8][(keys[j] >> 48) % 8];
        uint16_t v = M->v[keys[j] & ((1ULL << 48) - 1)];
        if (v == DRAWV) fd++; else if (v & 1) fl++; else fw++;
    }
    const char *res = v0 == (int)DRAWV ? "DRAW" : (v0 & 1) ? "FIRST" : "SECOND";
    fprintf(f, "N=%d P=%d positions=%llu edges=%llu win=%llu loss=%llu draw=%llu result=%s plies=%d "
               "firstmoves=%d(w%d/l%d/d%d)\n", N, P, (unsigned long long)npos, (unsigned long long)nedges,
            (unsigned long long)w, (unsigned long long)l, (unsigned long long)d, res,
            v0 == (int)DRAWV ? 0 : v0, m, fw, fl, fd);
    fprintf(f, "DTM win:");
    for (int i = 0; i < HB; i++) if (hw[i]) fprintf(f, " %d:%llu", i, (unsigned long long)hw[i]);
    fprintf(f, "\nDTM loss:");
    for (int i = 0; i < HB; i++) if (hl[i]) fprintf(f, " %d:%llu", i, (unsigned long long)hl[i]);
    fprintf(f, "\n");
}

static void report(FILE *f) {
    u64 tot = 0, tw = 0, tl = 0, td = 0;
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) {
        tot += LY[a][b].n; tw += st.cw[a][b]; tl += st.cl[a][b]; td += st.cd[a][b];
    }
    fprintf(f, "retro N=%d P=%d: %llu candidate positions in %d layers, %d coupled pairs; index built in %.1fs\n",
            N, P, (unsigned long long)tot, (P + 1) * (P + 1), npairs, st.bsecs);
    fprintf(f, "rules: %s\n", RULES_NAME[RULES]);
    fprintf(f, "layers (a,b) = cat totals of the player to move and of the opponent:\n");
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++)
        fprintf(f, "  layer (%d,%d): raw ranks %llu, candidates %llu, win %llu loss %llu draw %llu, longest win %u loss %u\n",
                a, b, (unsigned long long)LY[a][b].R, (unsigned long long)LY[a][b].n,
                (unsigned long long)st.cw[a][b], (unsigned long long)st.cl[a][b], (unsigned long long)st.cd[a][b],
                st.cmaxw[a][b], st.cmaxl[a][b]);
    double ssum = 0;
    u64 esum = 0, lsum = 0;
    fprintf(f, "pairs, in the order solved:\n");
    for (int k = 0; k < npairs; k++) {
        PairStat *ps = &st.ps[k];
        ssum += ps->secs; esum += ps->evals; lsum += ps->lookups;
        fprintf(f, "  pair {%d,%d}: candidates %llu, passes %u (last pass %u), evaluations %llu (%.2f per candidate), "
                   "successor lookups %llu, %.1fs; win %llu loss %llu draw %llu, longest win %u loss %u\n",
                pairA[k], pairB[k], (unsigned long long)ps->cand, ps->passes, ps->lastpass,
                (unsigned long long)ps->evals, ps->cand ? (double)ps->evals / ps->cand : 0.0,
                (unsigned long long)ps->lookups, ps->secs, (unsigned long long)ps->w, (unsigned long long)ps->l,
                (unsigned long long)ps->d, ps->maxw, ps->maxl);
    }
    fprintf(f, "solve: %llu evaluations, %llu successor lookups, %.1fs", (unsigned long long)esum, (unsigned long long)lsum, ssum);
    if (st.threads) fprintf(f, " with %u threads\n", st.threads); else fprintf(f, ", threads not recorded\n");
    fprintf(f, "all candidates: win %llu loss %llu draw %llu\n", (unsigned long long)tw, (unsigned long long)tl,
            (unsigned long long)td);
    fprintf(f, "all candidates DTM win:");
    for (int i = 0; i < HB; i++) if (st.hw_all[i]) fprintf(f, " %d:%llu", i, (unsigned long long)st.hw_all[i]);
    fprintf(f, "\nall candidates DTM loss:");
    for (int i = 0; i < HB; i++) if (st.hl_all[i]) fprintf(f, " %d:%llu", i, (unsigned long long)st.hl_all[i]);
    fprintf(f, "\ncheck: %llu positions, %llu successor lookups, bad=%llu, %.1fs\n", (unsigned long long)st.cchecked,
            (unsigned long long)st.clookups, (unsigned long long)st.cbad, st.csecs);
    fprintf(f, "final stage (layer (%d,%d), every position):\n", P, P);
    start_report(f, P, LY[P][P].n, st.cedges[P][P], st.cw[P][P], st.cl[P][P], st.cd[P][P], st.hw_fin, st.hl_fin);
    fprintf(f, "reachable from the empty board (%.1fs):\n", st.rsecs);
    start_report(f, 0, st.rcount, st.redges, st.rw, st.rl, st.rd, st.hw_r, st.hl_r);
    fprintf(f, "distinct successors: %llu of positions without a win in one (edges above), %llu of positions with one, "
               "%llu in all\n", (unsigned long long)st.redges, (unsigned long long)st.rwedges,
            (unsigned long long)(st.redges + st.rwedges));
    fprintf(f, "runs %u\n", st.runs);
}

// ---------------- query and pv ----------------
static void print_value(FILE *f, int v) {
    if (v < 0) fprintf(f, "NOT-A-CANDIDATE");
    else if (v == (int)DRAWV) fprintf(f, "DRAW");
    else if (v == 0) fprintf(f, "UNKNOWN");
    else fprintf(f, "%s %d", (v & 1) ? "WIN" : "LOSS", v);
}

static void query_mode(void) {
    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        char hx[64];
        if (sscanf(line, "%63s", hx) != 1) continue;
        St s;
        decode(parse_hex(hx), &s);
        int v = value_of(s.mk | s.mc, s.ok | s.oc, s.mc | s.oc, s.mC, s.oC, NULL, NULL);
        printf("%s ", hx);
        print_value(stdout, v);
        printf("\n");
    }
}

// A uniformly random candidate of a layer: random raw ranks until one is a candidate (each candidate is
// one canonical image, so this is uniform over the layer's symmetry classes).
static void sample_mode(int a, int b, long count, u64 seed) {
    Layer *L = &LY[a][b];
    u64 x = 88172645463325252ULL ^ (seed * 0x9E3779B97F4A7C15ULL);
    char hb[40];
    for (long i = 0; i < count; ) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        u64 raw = x % L->R;
        if (!bit_get(L, raw)) continue;
        int t = 0;
        while (t + 1 < L->ntup && L->toff[t + 1] <= raw) t++;
        u64 off = raw - L->toff[t], r = off / L->tM[t], q = off % L->tM[t];
        int k = L->tk[t];
        const int *cc = L->tc[t];
        u32 code = seqlist[cc[0]][cc[1]][cc[2]][cc[3]][q];
        u64 sub = colex_unrank(r, k), m4[4] = {0, 0, 0, 0};
        for (int j = 0; j < k; j++) { u64 bit = sub & -sub; sub &= sub - 1; m4[(code >> (2 * j)) & 3] |= bit; }
        if (rawrank(L, m4[0], m4[1], m4[2], m4[3]) != raw) die("sample: rank does not invert");
        u64 mine = m4[0] | m4[1], opp = m4[2] | m4[3], cat = m4[1] | m4[3];
        hexkey(pack(mine, opp, cat, a, b), hb);
        printf("%s ", hb);
        print_value(stdout, L->v[bit_rank(L, raw)]);
        printf("\n");
        i++;
    }
}

// Size of a proof of the start's value, as boop.c measures it: from the empty board, the winner plays a
// fastest win (the first in the order of the positions' indices, layer by layer) and every reply of the loser
// is included; positions are counted once however often they recur.
typedef struct { u64 mine, opp, cat; unsigned char mC, oC; } PNode;
static void proof_mode(void) {
    static Succ sb[MAXSUCC];
    u64 *vis[8][8];
    for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) vis[a][b] = calloc(rwords(&LY[a][b]) + 1, 8);
    size_t cap = 1 << 20, sp = 0;
    PNode *stk = malloc(cap * sizeof(PNode));
    u64 count = 0, nwin = 0, nloss = 0, leaves = 0;
    Layer *M; u64 i;
    int v0 = value_of(0, 0, 0, 0, 0, &M, &i);
    if (v0 == (int)DRAWV) { printf("the empty board is a draw: no proof of a win\n"); return; }
    vis[0][0][i >> 6] |= 1ULL << (i & 63);
    stk[sp++] = (PNode){0, 0, 0, 0, 0};
    while (sp) {
        PNode x = stk[--sp];
        count++;
        int v = value_of(x.mine, x.opp, x.cat, x.mC, x.oC, NULL, NULL);
        St s = {x.mine & ~x.cat, x.mine & x.cat, x.opp & ~x.cat, x.opp & x.cat, x.mC, x.oC};
        int w, n = gen(&s, sb, &w, 0);
        int win = v != (int)DRAWV && (v & 1);
        if (v == (int)DRAWV) die("a draw inside the proof");
        if (win) nwin++; else nloss++;
        if (win && w) { leaves++; continue; }
        u64 bestkey = ~0ULL; int bestd = 1 << 30; PNode best = {0, 0, 0, 0, 0};
        for (int j = 0; j < n; j++) {
            u64 mine = sb[j].mine, opp = sb[j].opp, cat = sb[j].cat;
            canon3(&mine, &opp, &cat);
            int u = value_of(mine, opp, cat, sb[j].mC, sb[j].oC, &M, &i);
            u64 key = ((u64)(M->a * 8 + M->b) << 48) | i;
            PNode y = {mine, opp, cat, (unsigned char)sb[j].mC, (unsigned char)sb[j].oC};
            if (win) {
                if (u == (int)DRAWV || (u & 1)) continue;
                if (u < bestd || (u == bestd && key < bestkey)) { bestd = u; bestkey = key; best = y; }
            } else {
                u64 *vw = &vis[M->a][M->b][i >> 6], bit = 1ULL << (i & 63);
                if (*vw & bit) continue;
                *vw |= bit;
                if (sp == cap) { cap *= 2; stk = realloc(stk, cap * sizeof(PNode)); }
                stk[sp++] = y;
            }
        }
        if (win) {
            if (bestkey == ~0ULL) die("a win without a losing successor");
            u64 *vw = &vis[(bestkey >> 48) / 8][(bestkey >> 48) % 8][(bestkey & 0xFFFFFFFFFFFFULL) >> 6];
            u64 bit = 1ULL << (bestkey & 63);
            if (!(*vw & bit)) {
                *vw |= bit;
                if (sp == cap) { cap *= 2; stk = realloc(stk, cap * sizeof(PNode)); }
                stk[sp++] = best;
            }
        }
    }
    printf("proof of the empty board's value (%s in %d plies): %llu positions, %llu with the winner to move "
           "(%llu of them immediate wins), %llu with the loser to move\n", (v0 & 1) ? "first player wins" : "second player wins",
           v0, (unsigned long long)count, (unsigned long long)nwin, (unsigned long long)leaves, (unsigned long long)nloss);
}

static void pv_mode(void) {
    static Succ sb[MAXSUCC];
    u64 mine = 0, opp = 0, cat = 0;
    int mC = 0, oC = 0, first = 1;
    int v = value_of(0, 0, 0, 0, 0, NULL, NULL);
    printf("empty board: "); print_value(stdout, v); printf(" for the first player; rules: %s\n", RULES_NAME[RULES]);
    printf("x is the player to move, o the other; the numbers after a board are their cats; a move is written as in certificates/\n");
    for (int ply = 1; ply <= 400; ply++) {
        St s = {mine & ~cat, mine & cat, opp & ~cat, opp & cat, mC, oC};
        int w, n = gen(&s, sb, &w, 0);
        char at[80], move[40] = "";
        write_position(&s, at);
        v = value_of(mine, opp, cat, mC, oC, NULL, NULL);
        if (w) {
            winning_move(&s, sb, n, move);
            printf("ply %d: %s, %s to move, plays %s and wins\n", ply, at, first ? "first" : "second", move);
            break;
        }
        int bi = -1;
        long best = -1;
        for (int j = 0; j < n; j++) {
            int u = value_of(sb[j].mine, sb[j].opp, sb[j].cat, sb[j].mC, sb[j].oC, NULL, NULL);
            long score;
            if (v != (int)DRAWV && (v & 1)) score = (u != (int)DRAWV && !(u & 1)) ? 100000 - u : -1;   // fastest win
            else if (v != (int)DRAWV) score = u;                                                       // slowest loss
            else score = u == (int)DRAWV ? 1 : 0;
            if (score > best) { best = score; bi = j; }
        }
        Succ *x = &sb[bi];
        write_move(&s, x, move);
        int u = value_of(x->mine, x->opp, x->cat, x->mC, x->oC, NULL, NULL);
        printf("ply %d: %s, %s to move, plays %s%s -> ", ply, at, first ? "first" : "second", move,
               x->how == 1 ? " (a line graduates)" : x->how == 2 ? " (a kitten graduates)" : x->how == 3 ? " (a cat returns)" : "");
        print_value(stdout, u);
        printf(" for the next player\n");
        mine = x->mine; opp = x->opp; cat = x->cat; mC = x->mC; oC = x->oC;
        first = !first;
        if (v == (int)DRAWV && ply >= 40) { printf("(draw: line cut after 40 plies)\n"); break; }
    }
}

// ---------------- main ----------------
static int read_state(void) {                               // 0 if the folder has none
    char p[1024];
    path(p, "state.bin", -1, -1, 0);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    size_t got = fread(&st, 1, sizeof st, f);
    int more = fgetc(f) != EOF;
    fclose(f);
    if (got != sizeof st || more || st.magic != MAGIC || st.version < 1 || st.version > 2)
        die("state.bin in the work folder is not a state of this program; nothing was changed");
    if (st.N != (u32)N || st.P != (u32)P) die("the work folder holds another variant");
    return 1;
}

int main(int argc, char **argv) {
    const char *mode = argc > 4 ? argv[4] : "";
    int adopt = !strcmp(mode, "adopt"), sample = !strcmp(mode, "sample");
    int looks = sample || !strcmp(mode, "query") || !strcmp(mode, "pv") || !strcmp(mode, "proof");   // changes nothing
    if (argc < 4 || argc != (sample ? 9 : looks ? 5 : argc > 6 ? 6 : argc)) {
        fprintf(stderr, "usage: %s N P workdir [seconds [threads]] | adopt [threads] | query | pv | proof | sample a b count seed\n", argv[0]);
        return 1;
    }
    N = whole(argv[1], 3, 6, "the side of the board"); P = whole(argv[2], 1, 6, "the pieces a player");
    if (2 * P > N * N) die("the board is too small for that many pieces");
    snprintf(WD, sizeof WD, "%s", argv[3]);
    double budget = argc > 4 && !looks && !adopt ? number(argv[4], 0, 1e12, "the seconds") : 1e9;
    if (argc > 5 && !looks) nthreads = whole(argv[5], 1, 64, "the threads");
    double tstart = now();
    deadline = adopt || budget == 0 ? 1e300 : tstart + budget;
    init_tables();
    init_comb();
    init_layers();
    // pairs in decreasing order of total cats
    npairs = 0;
    for (int tot = 2 * P; tot >= 0; tot--)
        for (int a = P; a >= 0; a--) {
            int b = tot - a;
            if (b < a || b > P) continue;
            pairA[npairs] = a; pairB[npairs] = b; npairs++;
        }
    TL = calloc(nthreads, sizeof(Tls));
    if (!TL) die("out of memory (threads)");
    for (int i = 0; i < nthreads; i++) TL[i].hmax = HB - 1;
    char p[1024];
    u32 oldreach[8][8] = {{0}};
    if (!read_state()) {
        if (looks || adopt) die("no tables in the work folder");
        mkdir(WD, 0755);
        memset(&st, 0, sizeof st);
        st.magic = MAGIC; st.version = 2; st.N = N; st.P = P; st.rules = RULES;
        st.phase = PH_BUILD; st.t = 1; st.nextEvent = INFV;
    }
    if (st.version == 1 && !adopt)
        die("the work folder was made by version 1.5 or earlier, which did not record its rules; see adopt at the top of retro.c");
    if (st.version == 2 && st.rules != RULES) {
        fprintf(stderr, "retro: the work folder holds tables for other rules, %s; this program plays by %s\n",
                RULES_NAME[st.rules <= 2 ? st.rules : 0], RULES_NAME[RULES]);
        return 1;
    }
    if (adopt) {
        if (st.version != 1) die("the work folder records its rules already");
        if (st.phase != PH_DONE) die("the work folder is not finished");
        // start the check and the count of reachable positions again; nothing is saved until the check has passed
        st.version = 2; st.rules = RULES; st.phase = PH_CHECK; st.nextchunk = 0;
        memset(&st.cbad, 0, (char *)&st.bsecs - (char *)&st.cbad);
        memset(&st.rpairk, 0, (char *)&st.rules - (char *)&st.rpairk);
        st.csecs = st.rsecs = 0; st.rwedges = 0;
        for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++) { oldreach[a][b] = st.rgen[a][b]; st.rgen[a][b] = 0; }
    }
    if (looks && st.phase < PH_REACH) die("not solved and checked yet");
    if (!looks) st.runs++;
    if (st.phase == PH_BUILD) {
        build();
        st.phase = PH_SOLVE; st.pairk = 0; st.t = 1; st.nextEvent = INFV;
        path(p, "state.bin", -1, -1, 0);
        save_blob(p, &st, sizeof st);
    } else load_tables();
    alloc_values();
    if (st.phase >= PH_REACH) alloc_reach();
    if (!strcmp(mode, "query")) { query_mode(); return 0; }
    if (sample) {
        sample_mode(whole(argv[5], 0, P, "the cats of a layer"), whole(argv[6], 0, P, "the cats of a layer"),
                    (long)number(argv[7], 0, 1e12, "the count"), strtoull(argv[8], 0, 10));
        return 0;
    }
    if (looks && st.phase != PH_DONE) die("not finished yet");
    if (adopt) {
        check_step();
        for (int a = 0; a <= P; a++) for (int b = 0; b <= P; b++)
            if (oldreach[a][b]) { path(p, "reach", a, b, oldreach[a][b]); unlink(p); }
    }
    if (!strcmp(mode, "pv")) { pv_mode(); return 0; }
    if (!strcmp(mode, "proof")) { proof_mode(); return 0; }
    for (;;) {
        int ok = 1;
        if (st.phase == PH_SOLVE) ok = solve_step();
        else if (st.phase == PH_CHECK) ok = check_step();
        else if (st.phase == PH_REACH) ok = reach_step();
        else break;
        if (!ok || budget == 0 || now() > deadline) break;
    }
    st.tsecs += now() - tstart;
    checkpoint();
    if (st.phase != PH_DONE) {
        fprintf(stderr, "stopped for now (phase %u, pair %u, pass %u); run again to resume\n", st.phase, st.pairk, st.t);
        return 2;
    }
    path(p, "summary.txt", -1, -1, 0);
    FILE *f = fopen(p, "w");
    if (!f) die("cannot write the summary");
    report(f);
    if (fclose(f)) die("cannot write the summary");
    report(stdout);
    printf("DONE\n");
    return 0;
}
