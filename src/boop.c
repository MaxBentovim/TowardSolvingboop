// boop.c - exhaustive solver for boop. variants (N x N board, P pieces per player)
//
// Rules follow Board Game Arena's rules summary of boop. (Smirk & Laughter):
//  * Place a kitten or cat from your pool on any empty square.
//  * The placed piece "boops" every adjacent piece (8 directions) one square
//    directly away, if that square is empty; pushed off the edge -> back to its
//    owner's pool. Kittens cannot boop cats. No chain reactions.
//  * Then check the active player's 3-in-a-rows (any orientation; with longer
//    lines each consecutive triple counts). An all-cat triple wins. Otherwise
//    the player chooses one triple: all three leave the board, kittens graduate
//    (each becomes a cat in the pool), cats return to the pool.
//  * Otherwise, if all P of the player's pieces are on the board: all cats ->
//    win; else the player removes one piece of their choice (a kitten
//    graduates to a cat, a cat returns to the pool).
//
// Built with -DRULEBOOK, the engine follows the printed rules on one point where they differ from that
// summary: a player with both a three-in-a-row and all P pieces on the board chooses which to act on.
//
// Positions are stored from the point of view of the player to move, reduced
// by the 8 symmetries of the board. Reachable positions are enumerated by BFS,
// including the successors of positions with an immediate win (such a position
// is a win in one ply), then solved exactly by retrograde analysis. Positions
// never resolved are draws (endless play).
//
// Usage:  ./boop N P            solve variant, print summary
//         ./boop N P test       read hex keys from stdin, print successors
//         ./boop N P pv         solve and print the principal variation
//         ./boop N P stage      solve the final stage (every piece a cat) from its empty board
//         ./boop N P stageall   solve every position of the final stage
// The summary line gives positions, edges, wins/losses/draws for the player to move, the start's
// value and length in plies, the first moves' values, the proof size (distinct positions of a proof
// graph in which the winner plays a fastest win and every reply of the loser is included) and the number of
// positions failing the consistency check (bad); the DTM lines are histograms of distance to the end.

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

typedef unsigned __int128 u128;
typedef uint64_t u64;
typedef uint32_t u32;

// Parallel bit deposit, used only to enumerate a final stage. BMI2's instruction where the compiler
// targets it (x86-64 with -march=native on Haswell or later), else a plain loop with the same result.
#if defined(__BMI2__)
#include <immintrin.h>
#define PDEP(a, m) _pdep_u64((a), (m))
#else
static inline u64 pdep_soft(u64 a, u64 m) {
    u64 r = 0;
    for (u64 bit = 1; m; bit <<= 1) { u64 low = m & -m; if (a & bit) r |= low; m ^= low; }
    return r;
}
#define PDEP(a, m) pdep_soft((a), (m))
#endif

static int N, S, P, NB;
static int startC = 0;   // cats each player starts with (P = final-stage mode)
static u64 FULL;
static int nb1[36][8], nb2[36][8];
static u64 triples[128];
static int ntrip;
static int symmap[8][36];
static u64 lut[8][5][256];

static const int DR[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
static const int DC[8] = {-1, 0, 1, -1, 1, -1, 0, 1};

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void init_tables(void) {
    S = N * N;
    FULL = (1ULL << S) - 1;
    NB = (S + 7) / 8;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            int s = r * N + c;
            for (int d = 0; d < 8; d++) {
                int r1 = r + DR[d], c1 = c + DC[d];
                nb1[s][d] = (r1 >= 0 && r1 < N && c1 >= 0 && c1 < N) ? r1 * N + c1 : -1;
                int r2 = r + 2 * DR[d], c2 = c + 2 * DC[d];
                nb2[s][d] = (r2 >= 0 && r2 < N && c2 >= 0 && c2 < N) ? r2 * N + c2 : -1;
            }
        }
    ntrip = 0;
    const int LD[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++)
            for (int k = 0; k < 4; k++) {
                int r2 = r + 2 * LD[k][0], c2 = c + 2 * LD[k][1];
                if (r2 < 0 || r2 >= N || c2 < 0 || c2 >= N) continue;
                u64 T = 0;
                for (int i = 0; i < 3; i++) T |= 1ULL << ((r + i * LD[k][0]) * N + (c + i * LD[k][1]));
                triples[ntrip++] = T;
            }
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            int s = r * N + c, m = N - 1;
            int img[8][2] = {{r, c}, {c, m - r}, {m - r, m - c}, {m - c, r},
                             {r, m - c}, {m - r, c}, {c, r}, {m - c, m - r}};
            for (int t = 0; t < 8; t++) symmap[t][s] = img[t][0] * N + img[t][1];
        }
    for (int t = 0; t < 8; t++)
        for (int b = 0; b < NB; b++)
            for (int v = 0; v < 256; v++) {
                u64 x = 0;
                for (int i = 0; i < 8; i++)
                    if ((v >> i) & 1 && 8 * b + i < S) x |= 1ULL << symmap[t][8 * b + i];
                lut[t][b][v] = x;
            }
}

static inline u64 xf(int t, u64 x) {
    u64 r = 0;
    for (int b = 0; b < NB; b++) r |= lut[t][b][(x >> (8 * b)) & 255];
    return r;
}

static inline u128 pack(u64 mine, u64 opp, u64 cat, int mC, int oC) {
    return (u128)mine | ((u128)opp << S) | ((u128)cat << (2 * S)) |
           ((u128)mC << (3 * S)) | ((u128)oC << (3 * S + 4));
}

static inline u128 canon(u64 mine, u64 opp, u64 cat, int mC, int oC) {
    u128 best = pack(mine, opp, cat, mC, oC);
    for (int t = 1; t < 8; t++) {
        u128 k = pack(xf(t, mine), xf(t, opp), xf(t, cat), mC, oC);
        if (k < best) best = k;
    }
    return best;
}

typedef struct { u64 mk, mc, ok, oc; int mC, oC; } St;

static inline void decode(u128 k, St *s) {
    u64 mine = (u64)k & FULL, opp = (u64)(k >> S) & FULL, cat = (u64)(k >> (2 * S)) & FULL;
    s->mC = (int)((k >> (3 * S)) & 15);
    s->oC = (int)((k >> (3 * S + 4)) & 15);
    s->mk = mine & ~cat; s->mc = mine & cat;
    s->ok = opp & ~cat;  s->oc = opp & cat;
}

// A successor, already from the next mover's point of view (not canonical).
typedef struct { u64 mine, opp, cat; int mC, oC; int sq, type; int how; } Succ;

// Generate successors. Returns count; *win = 1 if some move wins at once.
static int gen(const St *s, Succ *out, int *win, int stop_on_win) {
    int n = 0;
    *win = 0;
    u64 occ = s->mk | s->mc | s->ok | s->oc;
    int poolK = (P - s->mC) - __builtin_popcountll(s->mk);
    int poolC = s->mC - __builtin_popcountll(s->mc);
    for (int sq = 0; sq < S; sq++) {
        if ((occ >> sq) & 1) continue;
        for (int t = 0; t < 2; t++) {
            if (t == 0 && poolK <= 0) continue;
            if (t == 1 && poolC <= 0) continue;
            u64 mk = s->mk, mc = s->mc, ok = s->ok, oc = s->oc;
            u64 b = 1ULL << sq;
            if (t == 0) mk |= b; else mc |= b;
            u64 o2 = occ | b;
            for (int d = 0; d < 8; d++) {
                int ns = nb1[sq][d];
                if (ns < 0) continue;
                u64 nbit = 1ULL << ns;
                if (!(o2 & nbit)) continue;
                if (t == 0 && ((mc | oc) & nbit)) continue;   // kittens can't boop cats
                int ms = nb2[sq][d];
                u64 mv = nbit;
                if (ms >= 0) {
                    u64 mbit = 1ULL << ms;
                    if (o2 & mbit) continue;                    // blocked
                    mv |= mbit;
                }
                if (mk & nbit) mk ^= mv;
                else if (mc & nbit) mc ^= mv;
                else if (ok & nbit) ok ^= mv;
                else oc ^= mv;
                o2 ^= mv;
            }
            u64 mine = mk | mc;
            int nt = 0, won = 0;
            u64 tl[128];
            for (int i = 0; i < ntrip; i++) {
                u64 T = triples[i];
                if ((mine & T) == T) {
                    if ((mc & T) == T) { won = 1; break; }
                    tl[nt++] = T;
                }
            }
            if (!won && nt == 0 && __builtin_popcountll(mine) == P && mk == 0) won = 1;
            if (won) {
                *win = 1;
                if (stop_on_win) return n;
                continue;
            }
            if (nt > 0) {
                for (int i = 0; i < nt; i++) {
                    u64 T = tl[i];
                    int g = __builtin_popcountll(mk & T);
                    u64 mk2 = mk & ~T, mc2 = mc & ~T;
                    out[n++] = (Succ){ok | oc, mk2 | mc2, oc | mc2, s->oC, s->mC + g, sq, t, 1};
                }
            }
#ifdef RULEBOOK
            // The printed rules: with both a line and all P pieces on the board, the player may act on
            // either. The default is Board Game Arena's rules summary, which takes the line first.
            const int all_pieces_too = 1;
#else
            const int all_pieces_too = nt == 0;
#endif
            if (__builtin_popcountll(mine) == P && all_pieces_too) {
                u64 x = mine;
                while (x) {
                    u64 lb = x & -x;
                    x ^= lb;
                    if (mk & lb) out[n++] = (Succ){ok | oc, mine & ~lb, oc | mc, s->oC, s->mC + 1, sq, t, 2};
                    else         out[n++] = (Succ){ok | oc, mine & ~lb, oc | (mc & ~lb), s->oC, s->mC, sq, t, 3};
                }
            } else if (nt == 0) {
                out[n++] = (Succ){ok | oc, mine, oc | mc, s->oC, s->mC, sq, t, 0};
            }
        }
    }
    return n;
}

static inline u128 succ_key(const Succ *x) { return canon(x->mine, x->opp, x->cat, x->mC, x->oC); }

// ---------------- position table ----------------
static u64 *K0, *K1;          // keys by index
static u32 cnt, cap;
static u32 *ht;               // hash slots: index+1, 0 = empty
static u64 hcap, hmask;
static uint8_t *winf;         // immediate win available
static uint16_t *outdeg;
static u32 *indeg;

static inline u64 hash128(u128 k) {
    u64 x = (u64)k ^ ((u64)(k >> 64) * 0x9E3779B97F4A7C15ULL);
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 27; x *= 0x94D049BB133111EBULL;
    x ^= x >> 31;
    return x;
}

static void ht_rebuild(u64 newcap) {
    free(ht);
    hcap = newcap; hmask = newcap - 1;
    ht = calloc(hcap, sizeof(u32));
    if (!ht) { fprintf(stderr, "out of memory (hash)\n"); exit(1); }
    for (u32 i = 0; i < cnt; i++) {
        u128 k = ((u128)K1[i] << 64) | K0[i];
        u64 h = hash128(k) & hmask;
        while (ht[h]) h = (h + 1) & hmask;
        ht[h] = i + 1;
    }
}

static void grow(void) {
    u32 nc = cap ? cap * 2 : (1u << 20);
    K0 = realloc(K0, (size_t)nc * 8); K1 = realloc(K1, (size_t)nc * 8);
    winf = realloc(winf, nc); outdeg = realloc(outdeg, (size_t)nc * 2);
    indeg = realloc(indeg, (size_t)nc * 4);
    if (!K0 || !K1 || !winf || !outdeg || !indeg) { fprintf(stderr, "out of memory (grow)\n"); exit(1); }
    memset(indeg + cap, 0, (size_t)(nc - cap) * 4);
    cap = nc;
}

static inline u32 find(u128 k) {
    u64 h = hash128(k) & hmask;
    u64 lo = (u64)k, hi = (u64)(k >> 64);
    for (;;) {
        u32 e = ht[h];
        if (!e) return UINT32_MAX;
        if (K0[e - 1] == lo && K1[e - 1] == hi) return e - 1;
        h = (h + 1) & hmask;
    }
}

static inline u32 find_or_add(u128 k) {
    u64 h = hash128(k) & hmask;
    u64 lo = (u64)k, hi = (u64)(k >> 64);
    for (;;) {
        u32 e = ht[h];
        if (!e) break;
        if (K0[e - 1] == lo && K1[e - 1] == hi) return e - 1;
        h = (h + 1) & hmask;
    }
    if (cnt == cap) grow();
    K0[cnt] = lo; K1[cnt] = hi;
    ht[h] = cnt + 1;
    cnt++;
    if ((u64)cnt * 2 > hcap) ht_rebuild(hcap * 2);
    return cnt - 1;
}

static inline u128 key_of(u32 i) { return ((u128)K1[i] << 64) | K0[i]; }

static int cmp_u32(const void *a, const void *b) {
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

// distinct successor indices of node i (must not have immediate win)
static Succ sbuf[8192];
static u32 ibuf[8192];
static int succ_indices(u32 i, int add) {
    St s; int w;
    decode(key_of(i), &s);
    int n = gen(&s, sbuf, &w, 0);
    for (int j = 0; j < n; j++) {
        u128 k = succ_key(&sbuf[j]);
        ibuf[j] = add ? find_or_add(k) : find(k);
        if (ibuf[j] == UINT32_MAX) { fprintf(stderr, "missing successor\n"); exit(2); }
    }
    qsort(ibuf, n, sizeof(u32), cmp_u32);
    int m = 0;
    for (int j = 0; j < n; j++) if (m == 0 || ibuf[j] != ibuf[m - 1]) ibuf[m++] = ibuf[j];
    return m;
}


// Final-stage table: insert every position where both players hold only cats
// (fewer than P of each on the board), except those where the player who just
// moved already has three cats in a row (the game would be over).
static void seed_whole_stage(void) {
    u64 seeded = 0;
    for (int a = 0; a < P; a++) {
        u64 m = a ? (1ULL << a) - 1 : 0;
        for (;;) {
            u64 rest = FULL & ~m;
            int R = S - a;
            for (int b = 0; b < P && b <= R; b++) {
                u64 c = b ? (1ULL << b) - 1 : 0;
                for (;;) {
                    u64 o = PDEP(c, rest);
                    int dead = 0;
                    for (int i = 0; i < ntrip; i++) if ((o & triples[i]) == triples[i]) { dead = 1; break; }
                    if (!dead) { find_or_add(canon(m, o, m | o, P, P)); seeded++; }
                    if (!b) break;
                    u64 t = c | (c - 1); c = (t + 1) | (((~t & -~t) - 1) >> (__builtin_ctzll(c) + 1));
                    if (c >> R) break;
                }
            }
            if (!a) break;
            u64 t = m | (m - 1); m = (t + 1) | (((~t & -~t) - 1) >> (__builtin_ctzll(m) + 1));
            if (m >> S) break;
        }
    }
    fprintf(stderr, "seeded %llu placements -> %u canonical positions\n", (unsigned long long)seeded, cnt);
}

static void hexkey(u128 k, char *buf) { sprintf(buf, "%016llx%016llx", (unsigned long long)(k >> 64), (unsigned long long)k); }

static u128 parse_hex(const char *s) {
    u128 k = 0;
    for (; *s; s++) {
        int v;
        if (*s >= '0' && *s <= '9') v = *s - '0';
        else if (*s >= 'a' && *s <= 'f') v = *s - 'a' + 10;
        else continue;
        k = (k << 4) | v;
    }
    return k;
}

static int cmp_u128(const void *a, const void *b) {
    u128 x = *(const u128 *)a, y = *(const u128 *)b;
    return x < y ? -1 : x > y;
}

static void test_mode(void) {
    char line[256], hb[40];
    static u128 keys[8192];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!*line) continue;
        St s; int w;
        decode(parse_hex(line), &s);
        int n = gen(&s, sbuf, &w, 0);
        for (int j = 0; j < n; j++) keys[j] = succ_key(&sbuf[j]);
        qsort(keys, n, sizeof(u128), cmp_u128);
        int m = 0;
        for (int j = 0; j < n; j++) if (m == 0 || keys[j] != keys[m - 1]) keys[m++] = keys[j];
        printf("%d %d", w, m);
        for (int j = 0; j < m; j++) { hexkey(keys[j], hb); printf(" %s", hb); }
        printf("\n");
    }
}

// ---------------- solving ----------------
static uint8_t *val;     // 0 draw/unknown, 1 win, 2 loss (for side to move)
static uint16_t *dist;   // plies until the game ends under optimal play

static void __attribute__((unused)) print_board(u64 mine, u64 opp, u64 cat, int moverIsFirst) {
    for (int r = 0; r < N; r++) {
        printf("   ");
        for (int c = 0; c < N; c++) {
            u64 b = 1ULL << (r * N + c);
            char ch = '.';
            int firstsPiece = -1;
            if (mine & b) firstsPiece = moverIsFirst;
            else if (opp & b) firstsPiece = !moverIsFirst;
            if (firstsPiece >= 0) {
                int isCat = (cat & b) != 0;
                ch = firstsPiece ? (isCat ? 'X' : 'x') : (isCat ? 'O' : 'o');
            }
            putchar(ch); putchar(' ');
        }
        putchar('\n');
    }
}

#ifndef NO_MAIN
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s N P [test|pv]\n", argv[0]); return 1; }
    N = atoi(argv[1]); P = atoi(argv[2]);
    const char *mode = argc > 3 ? argv[3] : "solve";
    if (N < 3 || N > 6 || P < 1 || P > 15 || 2 * P > N * N) { fprintf(stderr, "bad variant\n"); return 1; }
    init_tables();
    if (!strcmp(mode, "test")) { test_mode(); return 0; }
    if (!strcmp(mode, "stage") || !strcmp(mode, "stageall")) startC = P;   // final stage: every piece is a cat

    double t0 = now();
    hcap = 1 << 22; hmask = hcap - 1;
    ht = calloc(hcap, sizeof(u32));
    u32 start = find_or_add(canon(0, 0, 0, startC, startC));
    (void)start;
    if (!strcmp(mode, "stageall")) seed_whole_stage();
    // Pass 1: enumerate reachable positions, count edges. A position from which the player to move
    // wins at once needs no edges, but its other successors are reachable (by declining the win), so
    // they are enumerated too.
    u64 E = 0;
    for (u32 i = 0; i < cnt; i++) {
        St s; int w;
        decode(key_of(i), &s);
        int n = gen(&s, sbuf, &w, 0);
        if (w) {
            winf[i] = 1; outdeg[i] = 0;
            for (int j = 0; j < n; j++) find_or_add(succ_key(&sbuf[j]));
            continue;
        }
        winf[i] = 0;
        for (int j = 0; j < n; j++) ibuf[j] = find_or_add(succ_key(&sbuf[j]));
        qsort(ibuf, n, sizeof(u32), cmp_u32);
        int m = 0;
        for (int j = 0; j < n; j++) if (m == 0 || ibuf[j] != ibuf[m - 1]) ibuf[m++] = ibuf[j];
        if (m == 0) { fprintf(stderr, "no moves at %u\n", i); return 2; }
        if (m > 65535) { fprintf(stderr, "too many successors\n"); return 2; }
        outdeg[i] = (uint16_t)m;
        for (int j = 0; j < m; j++) indeg[ibuf[j]]++;
        E += m;
        if ((i & 0xFFFFF) == 0 && i) fprintf(stderr, "  pass1 %u / %u\n", i, cnt);
    }
    u32 V = cnt;
    double t1 = now();
    fprintf(stderr, "positions %u, edges %llu, pass1 %.1fs\n", V, (unsigned long long)E, t1 - t0);

    // Pass 2: reverse adjacency.
    u64 *off = malloc((size_t)(V + 1) * 8);
    if (!off) { fprintf(stderr, "out of memory (off)\n"); return 1; }
    off[0] = 0;
    for (u32 i = 0; i < V; i++) off[i + 1] = off[i] + indeg[i];
    u32 *pred = malloc(E * 4 + 4);
    if (!pred) { fprintf(stderr, "out of memory (pred)\n"); return 1; }
    u64 *fill = (u64 *)indeg; // reuse: need 8 bytes per node -> allocate separately
    fill = malloc((size_t)V * 8);
    if (!fill) { fprintf(stderr, "out of memory (fill)\n"); return 1; }
    memcpy(fill, off, (size_t)V * 8);
    free(indeg); indeg = NULL;
    for (u32 i = 0; i < V; i++) {
        if (winf[i]) continue;
        int m = succ_indices(i, 0);
        for (int j = 0; j < m; j++) pred[fill[ibuf[j]]++] = i;
    }
    free(fill);
    double t2 = now();
    fprintf(stderr, "pass2 %.1fs\n", t2 - t1);

    // Retrograde analysis.
    val = calloc(V, 1);
    dist = calloc(V, 2);
    u32 *q = malloc((size_t)V * 4);
    u32 qh = 0, qt = 0;
    for (u32 i = 0; i < V; i++) if (winf[i]) { val[i] = 1; dist[i] = 1; q[qt++] = i; }
    uint16_t *left = outdeg; // countdown of unresolved successors
    while (qh < qt) {
        u32 j = q[qh++];
        for (u64 e = off[j]; e < off[j + 1]; e++) {
            u32 i = pred[e];
            if (val[i]) continue;
            if (val[j] == 2) { val[i] = 1; dist[i] = dist[j] + 1; q[qt++] = i; }
            else if (--left[i] == 0) { val[i] = 2; dist[i] = dist[j] + 1; q[qt++] = i; }
        }
    }
    free(q); free(pred); free(off);
    double t3 = now();
    u64 nw = 0, nl = 0, nd = 0;
    for (u32 i = 0; i < V; i++) { if (val[i] == 1) nw++; else if (val[i] == 2) nl++; else nd++; }
    fprintf(stderr, "retro %.1fs\n", t3 - t2);

    // Consistency check of the solution (independent of the queue logic).
    u64 bad = 0;
    for (u32 i = 0; i < V; i++) {
        if (winf[i]) { if (val[i] != 1 || dist[i] != 1) bad++; continue; }
        int m = succ_indices(i, 0);
        int anyLoss = 0, anyDraw = 0, allWin = 1, minL = 1 << 30, maxW = 0;
        for (int j = 0; j < m; j++) {
            u32 k = ibuf[j];
            if (val[k] == 2) { anyLoss = 1; if (dist[k] < minL) minL = dist[k]; allWin = 0; }
            else if (val[k] == 0) { anyDraw = 1; allWin = 0; }
            else if (dist[k] > maxW) maxW = dist[k];
        }
        if (val[i] == 1) { if (!anyLoss || dist[i] != minL + 1) bad++; }
        else if (val[i] == 2) { if (!allWin || dist[i] != maxW + 1) bad++; }
        else { if (anyLoss || !anyDraw) bad++; }
    }
    double t4 = now();

    // First-move breakdown and proof size from the start position.
    u32 s0 = find(canon(0, 0, 0, startC, startC));
    int fm = succ_indices(s0, 0);
    int fmWin = 0, fmLoss = 0, fmDraw = 0; // from the first player's point of view
    for (int j = 0; j < fm; j++) {
        u32 k = ibuf[j];
        if (val[k] == 2) fmWin++; else if (val[k] == 1) fmLoss++; else fmDraw++;
    }
    u64 proof = 0;
    if (val[s0]) {
        // attacker picks fastest win; defender's moves all included
        uint8_t *seen = calloc(V, 1);
        u32 *stk = malloc((size_t)V * 4);
        u32 sp = 0;
        stk[sp++] = s0; seen[s0] = 1;
        while (sp) {
            u32 i = stk[--sp];
            proof++;
            if (winf[i]) continue;
            int m = succ_indices(i, 0);
            if (val[i] == 1) {
                u32 best = UINT32_MAX; int bd = 1 << 30;
                for (int j = 0; j < m; j++) if (val[ibuf[j]] == 2 && dist[ibuf[j]] < bd) { bd = dist[ibuf[j]]; best = ibuf[j]; }
                if (!seen[best]) { seen[best] = 1; stk[sp++] = best; }
            } else {
                for (int j = 0; j < m; j++) if (!seen[ibuf[j]]) { seen[ibuf[j]] = 1; stk[sp++] = ibuf[j]; }
            }
        }
        free(seen); free(stk);
    }
    double t5 = now();
    const char *res = val[s0] == 1 ? "FIRST" : val[s0] == 2 ? "SECOND" : "DRAW";
    printf("N=%d P=%d positions=%u edges=%llu win=%llu loss=%llu draw=%llu result=%s plies=%d "
           "firstmoves=%d(w%d/l%d/d%d) proof=%llu bad=%llu time=%.1f\n",
           N, P, V, (unsigned long long)E, (unsigned long long)nw, (unsigned long long)nl,
           (unsigned long long)nd, res, dist[s0], fm, fmWin, fmLoss, fmDraw,
           (unsigned long long)proof, (unsigned long long)bad, t5 - t0);
    fprintf(stderr, "check %.1fs, proof %.1fs\n", t4 - t3, t5 - t4);
    {   // distance-to-end histogram (plies), wins and losses for the side to move
        u64 hw[64] = {0}, hl[64] = {0};
        for (u32 i = 0; i < V; i++) {
            int d = dist[i] < 63 ? dist[i] : 63;
            if (val[i] == 1) hw[d]++; else if (val[i] == 2) hl[d]++;
        }
        printf("DTM win:");
        for (int d = 0; d < 64; d++) if (hw[d]) printf(" %d:%llu", d, (unsigned long long)hw[d]);
        printf("\nDTM loss:");
        for (int d = 0; d < 64; d++) if (hl[d]) printf(" %d:%llu", d, (unsigned long long)hl[d]);
        printf("\n");
    }


    if (!strcmp(mode, "pv")) {
        // principal variation: winner fastest, loser slowest
        St s; decode(key_of(s0), &s);
        u64 mine = 0, opp = 0, cat = 0; int mC = 0, oC = 0;
        int moverIsFirst = 1;
        printf("start: %s\n", res);
        for (int ply = 1; ply < 200; ply++) {
            St cur = {mine & ~cat, mine & cat, opp & ~cat, opp & cat, mC, oC};
            int w; int n = gen(&cur, sbuf, &w, 0);
            u128 ck = canon(mine, opp, cat, mC, oC);
            u32 ci = find(ck);
            if (w) {
                // find the winning move
                // regenerate move by move to report the square
                printf("ply %d: %s to move wins immediately\n", ply, moverIsFirst ? "first(x)" : "second(o)");
                break;
            }
            int bi = -1, bd = -1;
            for (int j = 0; j < n; j++) {
                u32 k = find(succ_key(&sbuf[j]));
                int score; // higher is better for mover
                if (val[ci] == 1) score = (val[k] == 2) ? 100000 - dist[k] : -1;
                else if (val[ci] == 2) score = dist[k];
                else score = (val[k] == 0) ? 1 : 0;
                if (score > bd) { bd = score; bi = j; }
            }
            Succ *x = &sbuf[bi];
            printf("ply %d: %s plays %s at r%dc%d\n", ply, moverIsFirst ? "first(x)" : "second(o)",
                   x->type ? "cat" : "kitten", x->sq / N + 1, x->sq % N + 1);
            mine = x->mine; opp = x->opp; cat = x->cat; mC = x->mC; oC = x->oC;
            moverIsFirst = !moverIsFirst;
            print_board(mine, opp, cat, moverIsFirst);
        }
    }
    return bad ? 3 : 0;
}
#endif
