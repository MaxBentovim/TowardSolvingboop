// ssample.c - sample positions uniformly from boop's final stage (every piece is
// a cat, K cats per player, fewer than K of each on the board, the player who
// just moved has no three in a row) and classify each by forward search:
// forced win for the player to move within d plies, forced loss within d plies,
// or unresolved within dmax plies / the node budget.
// Usage: ./ssample N K samples seed dmax node_budget seconds [cats_on_board_mover cats_on_board_opponent]
// With KEYS_ONLY=1 in the environment it prints each sampled position's key instead of searching: the
// draws do not depend on the searches, so this lists the positions of a run in a second.
#define NO_WMAIN
#include "wsolve.c"
#include <math.h>

static u64 rs;
static inline u64 rnd64(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    int samples = atoi(argv[3]);
    rs = 0x9E3779B97F4A7C15ULL ^ ((u64)atoi(argv[4]) * 0x2545F4914F6CDD1DULL);
    int dmax = atoi(argv[5]);
    u64 budget = strtoull(argv[6], 0, 10);
    double secs = atof(argv[7]);
    init_tables(); init_vmask();
    int lg = 22;
    tt = malloc(sizeof(TTE) << lg);
    ttmask = ((u64)1 << lg) - 1;
    // weights of (a, b): number of placements C(S,a) * C(S-a,b)
    double w[16][16], tot = 0;
    for (int a = 0; a < P; a++) for (int b = 0; b < P; b++) {
        double c1 = 1, c2 = 1;
        for (int i = 0; i < a; i++) c1 = c1 * (S - i) / (i + 1);
        for (int i = 0; i < b; i++) c2 = c2 * (S - a - i) / (i + 1);
        w[a][b] = c1 * c2; tot += w[a][b];
    }
    int done = 0;
    while (done < samples) {
        double x = (rnd64() >> 11) * (1.0 / 9007199254740992.0) * tot;
        int A = 0, B = 0;
        if (argc > 9) { A = atoi(argv[8]); B = atoi(argv[9]); goto place; }
        for (int a = 0; a < P; a++) for (int b = 0; b < P; b++) { if (x < w[a][b] && !(A | B) && x >= 0) { A = a; B = b; x = -1; } else if (x >= 0) x -= w[a][b]; }
        place:;
        // random placement
        int cells[36]; for (int i = 0; i < S; i++) cells[i] = i;
        for (int i = 0; i < A + B; i++) { int j = i + rnd64() % (S - i); int t = cells[i]; cells[i] = cells[j]; cells[j] = t; }
        u64 m = 0, o = 0;
        for (int i = 0; i < A; i++) m |= 1ULL << cells[i];
        for (int i = A; i < A + B; i++) o |= 1ULL << cells[i];
        int dead = 0;
        for (int i = 0; i < ntrip; i++) if ((o & triples[i]) == triples[i]) { dead = 1; break; }
        if (dead) continue;
        St s = {0, m, 0, o, P, P};
        u128 key = canon(m, o, m | o, P, P);
        if (getenv("KEYS_ONLY")) {
            char hb[40]; hexkey(key, hb);
            printf("%d %d %s\n", A, B, hb);
            done++;
            continue;
        }
        for (u64 i = 0; i <= ttmask; i++) { tt[i].k0 = tt[i].k1 = 0; tt[i].win_d = 255; tt[i].fail_d = 0; }
        memset(hist, 0, sizeof hist);
        nodes = 0; timed_out = 0; node_limit = budget;
        double t0 = now(); deadline = t0 + secs;
        const char *res = "OPEN"; int D = 0, dl = 0;
        for (int d = 1; d <= dmax; d++) {
            int ok = (d & 1) ? attack(&s, key, d, 0) : defend(&s, key, d, 0);
            if (timed_out) { res = "BUDGET"; break; }
            if (ok) { res = (d & 1) ? "WIN" : "LOSS"; D = d; break; }
            dl = d;
        }
        printf("%d %d %s %d %d %llu %.2f\n", A, B, res, D, dl, (unsigned long long)nodes, now() - t0);
        fflush(stdout);
        done++;
    }
    return 0;
}
