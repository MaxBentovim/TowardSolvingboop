// dfpn2.c - depth-bounded df-pn for boop, with the standard fixes for games
// where many move orders reach the same position:
//  * weak proof numbers (WPNS): at a node where every child must be solved,
//    the estimate is max(child) + (unsolved children - 1), not the sum, so
//    shared descendants are not counted again and again;
//  * the 1+epsilon trick for child thresholds, against thrashing between
//    siblings;
//  * initial numbers from move counts (a node with more moves is harder to
//    solve where all moves must be answered);
//  * a second table of solved results by position only, reused across depths
//    (a win within k plies is a win within any larger budget; no win within k
//    means no win within any smaller budget).
// Usage: ./dfpn2 N P depth seconds tt_log2 [eps_percent] [init_div] [rank] [hexkey]
//   eps_percent: the 1+epsilon trick's epsilon in percent (default 25); init_div: initial numbers
//   1 + moves / init_div (default 8); rank > 0: initial numbers from the evaluation's ranking of
//   the moves, 1 + rank_index / rank; hexkey: search from that position (player to move's view)
//   instead of the start. Odd depth: can the player to move force a win within depth plies;
//   even depth: can the opponent.
#define _GNU_SOURCE
#define NO_MAIN
#include "boop.c"

#define INF 0x3FFFFFFFu
#define MAXPLY 64
#define MAXC 4096

typedef struct { u64 k0, k1; u32 pn, dn; } TE;       // pn/dn by (position, role, depth)
typedef struct { u64 k0, k1; uint8_t win_d, fail_d; } SE;   // solved, by (position, role)
static TE *tt; static SE *st;
static u64 ttmask, stmask, nodes, stores;
static double deadline; static int timed_out;
static double eps = 0.25; static int initdiv = 8;
static Succ arena[MAXPLY][MAXC];
static u128 ckey[MAXPLY][MAXC], skey[MAXPLY][MAXC];
static u32 ipn[MAXPLY][MAXC], idn[MAXPLY][MAXC];

#define ROLE_OR ((u128)1 << 126)
#define ROLE_AND ((u128)1 << 125)

static inline u128 skeyof(u128 canonKey, int orNode) { return canonKey | (orNode ? ROLE_OR : ROLE_AND); }
static inline u128 nkey(u128 sk, int d) { return sk | ((u128)d << 116); }

static inline TE *tprobe(u128 k) {
    u64 h = hash128(k) & ttmask & ~1ULL;
    for (int i = 0; i < 2; i++) { TE *e = &tt[h + i]; if (e->k0 == (u64)k && e->k1 == (u64)(k >> 64)) return e; }
    return NULL;
}
static inline void tput(u128 k, u32 pn, u32 dn) {
    u64 h = hash128(k) & ttmask & ~1ULL;
    TE *a = &tt[h], *b = &tt[h + 1], *e;
    if (a->k0 == (u64)k && a->k1 == (u64)(k >> 64)) e = a;
    else if (b->k0 == (u64)k && b->k1 == (u64)(k >> 64)) e = b;
    else {
        u32 wa = a->pn + a->dn, wb = b->pn + b->dn;   // replace the cheaper entry
        if (!a->k0 && !a->k1) wa = 0;
        if (!b->k0 && !b->k1) wb = 0;
        e = wa <= wb ? a : b; stores++;
        e->k0 = (u64)k; e->k1 = (u64)(k >> 64);
    }
    e->pn = pn; e->dn = dn;
}
static inline SE *sprobe(u128 k) {
    SE *e = &st[hash128(k) & stmask];
    return (e->k0 == (u64)k && e->k1 == (u64)(k >> 64)) ? e : NULL;
}
static inline void sput(u128 k, int win_d, int fail_d) {
    SE *e = &st[hash128(k) & stmask];
    if (e->k0 == (u64)k && e->k1 == (u64)(k >> 64)) {
        if (win_d < e->win_d) e->win_d = win_d;
        if (fail_d > e->fail_d) e->fail_d = fail_d;
        return;
    }
    e->k0 = (u64)k; e->k1 = (u64)(k >> 64); e->win_d = win_d; e->fail_d = fail_d;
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
    u64 occ = x->mine | x->opp;
    return 1000 * x->oC - 1000 * x->mC + 60 * __builtin_popcountll(x->opp & x->cat)
         - 60 * __builtin_popcountll(x->mine & x->cat) + 40 * threats(x->opp, occ)
         - 40 * threats(x->mine, occ) + 3 * __builtin_popcountll(x->opp) - 3 * __builtin_popcountll(x->mine);
}
static int rankmode = 0;
static int evs[MAXC];

static inline u32 sat_add(u32 a, u32 b) { u32 s = a + b; return (s >= INF || s < a) ? INF : s; }

static inline void to_state(const Succ *x, St *t) {
    t->mk = x->mine & ~x->cat; t->mc = x->mine & x->cat;
    t->ok = x->opp & ~x->cat;  t->oc = x->opp & x->cat;
    t->mC = x->mC; t->oC = x->oC;
}

// value of a child, from tables or a move-count estimate
static inline void child_val(int ply, int i, int childOr, int cd, u32 *pn, u32 *dn) {
    SE *s = sprobe(skey[ply][i]);
    if (s) {
        if (s->win_d <= cd) { *pn = 0; *dn = INF; return; }
        if (s->fail_d >= cd) { *pn = INF; *dn = 0; return; }
    }
    TE *e = tprobe(ckey[ply][i]);
    if (e) { *pn = e->pn; *dn = e->dn; return; }
    *pn = childOr ? 1 : ipn[ply][i];
    *dn = childOr ? idn[ply][i] : 1;   // rank mode fills ipn for AND-children, idn for OR-children
}

static void mid(const St *s, u128 sk, int orNode, int d, u32 thpn, u32 thdn, int ply) {
    nodes++;
    if ((nodes & 0xFFFF) == 0 && now() > deadline) timed_out = 1;
    if (timed_out) return;
    u128 key = nkey(sk, d);
    int w;
    int n = gen(s, arena[ply], &w, 1);
    if (orNode) {
        if (w) { tput(key, 0, INF); sput(sk, 1, 0); return; }
        if (d < 3) { tput(key, INF, 0); sput(sk, 255, d); return; }
    } else {
        if (w) { tput(key, INF, 0); sput(sk, 255, 254); return; }
        if (d < 2) { tput(key, INF, 0); sput(sk, 255, d); return; }
    }
    int childOr = !orNode, cd = d - 1, m = 0;
    for (int j = 0; j < n; j++) {
        u128 csk = skeyof(succ_key(&arena[ply][j]), childOr);
        int dup = 0;
        for (int i = 0; i < m; i++) if (skey[ply][i] == csk) { dup = 1; break; }
        if (dup) continue;
        arena[ply][m] = arena[ply][j]; skey[ply][m] = csk; ckey[ply][m] = nkey(csk, cd);
        // move-count estimate for the child's mover: empty squares x piece types in hand
        const Succ *x = &arena[ply][m];
        int empt = S - __builtin_popcountll(x->mine | x->opp);
        int kit = (P - x->mC) - __builtin_popcountll(x->mine & ~x->cat) > 0;
        int cat = x->mC - __builtin_popcountll(x->mine & x->cat) > 0;
        u32 mv = (u32)(empt * (kit + cat));
        u32 h = 1 + mv / initdiv;
        ipn[ply][m] = h; idn[ply][m] = h;
        m++;
    }
    if (rankmode) {
        // rank children by the mover's evaluation; the best-looking move gets the smallest
        // number on the side the mover needs to establish (pn at OR, dn at AND)
        for (int i = 0; i < m; i++) evs[i] = eval_after(&arena[ply][i]);
        for (int i = 0; i < m; i++) {
            int r = 0;
            for (int j = 0; j < m; j++) if (evs[j] > evs[i] || (evs[j] == evs[i] && j < i)) r++;
            u32 rv = 1 + (u32)r / rankmode;
            if (orNode) ipn[ply][i] = rv;      // attacker wants a child with small pn
            else        idn[ply][i] = rv;      // defender wants a child with small dn
        }
    }
    for (;;) {
        u32 pn, dn, best1 = INF + 1, best2 = INF + 1; int bi = -1; u32 bpn = 0, bdn = 0;
        if (orNode) {
            u32 mx = 0; int k = 0; pn = INF;
            for (int i = 0; i < m; i++) {
                u32 cp, cdn; child_val(ply, i, childOr, cd, &cp, &cdn);
                if (cdn > 0) { k++; if (cdn > mx) mx = cdn; }
                if (cp < best1) { best2 = best1; best1 = cp; bi = i; bpn = cp; bdn = cdn; }
                else if (cp < best2) best2 = cp;
                if (cp < pn) pn = cp;
            }
            dn = (pn == 0) ? INF : (k == 0 ? 0 : (mx >= INF ? INF : sat_add(mx, (u32)(k - 1))));
            if (pn == 0) dn = INF;
        } else {
            u32 mx = 0; int k = 0; dn = INF;
            for (int i = 0; i < m; i++) {
                u32 cp, cdn; child_val(ply, i, childOr, cd, &cp, &cdn);
                if (cp > 0) { k++; if (cp > mx) mx = cp; }
                if (cdn < best1) { best2 = best1; best1 = cdn; bi = i; bpn = cp; bdn = cdn; }
                else if (cdn < best2) best2 = cdn;
                if (cdn < dn) dn = cdn;
            }
            pn = (dn == 0) ? INF : (k == 0 ? 0 : (mx >= INF ? INF : sat_add(mx, (u32)(k - 1))));
        }
        if (pn == 0) { tput(key, 0, INF); sput(sk, d, 0); return; }
        if (dn == 0) { tput(key, INF, 0); sput(sk, 255, d); return; }
        if (pn >= thpn || dn >= thdn) { tput(key, pn, dn); return; }
        u32 cthpn, cthdn;
        if (orNode) {
            u32 lim = best2 >= INF ? INF : (u32)(best2 * (1.0 + eps)) + 1;
            cthpn = thpn < lim ? thpn : lim;
            cthdn = thdn - dn + bdn;
            if (cthdn > INF) cthdn = INF;
        } else {
            u32 lim = best2 >= INF ? INF : (u32)(best2 * (1.0 + eps)) + 1;
            cthdn = thdn < lim ? thdn : lim;
            cthpn = thpn - pn + bpn;
            if (cthpn > INF) cthpn = INF;
        }
        St t; to_state(&arena[ply][bi], &t);
        mid(&t, skey[ply][bi], childOr, cd, cthpn, cthdn, ply + 1);
        if (timed_out) return;
        // children of this node live in arena[ply]; the recursion used ply+1, so they are intact
    }
}

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    int d = atoi(argv[3]); double secs = atof(argv[4]); int lg = atoi(argv[5]);
    if (argc > 6) eps = atoi(argv[6]) / 100.0;
    if (argc > 7) initdiv = atoi(argv[7]);
    if (argc > 8) rankmode = atoi(argv[8]);
    init_tables(); init_vmask();
    tt = calloc((size_t)1 << lg, sizeof(TE)); ttmask = ((u64)1 << lg) - 1;
    st = calloc((size_t)1 << (lg - 1), sizeof(SE)); stmask = ((u64)1 << (lg - 1)) - 1;
    for (u64 i = 0; i <= stmask; i++) st[i].win_d = 255;
    double t0 = now(); deadline = t0 + secs;
    St s0 = {0, 0, 0, 0, 0, 0};
    if (argc > 9) decode(parse_hex(argv[9]), &s0);
    int orRoot = d & 1;
    u128 rsk = skeyof(canon(s0.mk | s0.mc, s0.ok | s0.oc, s0.mc | s0.oc, s0.mC, s0.oC), orRoot);
    mid(&s0, rsk, orRoot, d, INF - 1, INF - 1, 0);
    while (!timed_out) {
        TE *e = tprobe(nkey(rsk, d));
        if (e && (e->pn == 0 || e->dn == 0)) break;
        mid(&s0, rsk, orRoot, d, INF - 1, INF - 1, 0);
    }
    TE *e = tprobe(nkey(rsk, d));
    const char *who = orRoot ? "first" : "second";
    if (timed_out || !e) printf("N=%d P=%d depth %2d (%s win?): timed out, nodes %llu, %.1fs\n", N, P, d, who, (unsigned long long)nodes, now() - t0);
    else {
        int yes = orRoot ? (e->pn == 0) : (e->dn == 0) == 0 ? 0 : 0;
        if (orRoot) yes = e->pn == 0; else yes = e->pn == 0;   // AND root: pn==0 means the second player wins
        printf("N=%d P=%d depth %2d (%s win?): %s  nodes %llu  stored %llu  %.1fs\n", N, P, d, who,
               yes ? "YES" : "no", (unsigned long long)nodes, (unsigned long long)stores, now() - t0);
    }
    return 0;
}
