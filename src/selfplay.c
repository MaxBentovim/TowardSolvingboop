// selfplay.c - quick statistics for full boop. (or a variant): legal moves per
// turn and game length under a simple greedy policy with random noise.
// Usage: ./selfplay N P games seed noise
#define _GNU_SOURCE
#define NO_MAIN
#include "boop.c"

static u64 rng_s;
static inline u64 rnd(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 7; rng_s ^= rng_s << 17; return rng_s; }

static inline int threats(u64 me, u64 occ) {
    int t = 0;
    for (int i = 0; i < ntrip; i++) {
        u64 T = triples[i];
        if (__builtin_popcountll(me & T) == 2 && __builtin_popcountll(occ & T) == 2) t++;
    }
    return t;
}
static inline int eval_after(const Succ *x) {
    u64 occ = x->mine | x->opp;
    return 1000 * x->oC - 1000 * x->mC + 60 * __builtin_popcountll(x->opp & x->cat)
         - 60 * __builtin_popcountll(x->mine & x->cat) + 40 * threats(x->opp, occ)
         - 40 * threats(x->mine, occ) + 3 * __builtin_popcountll(x->opp) - 3 * __builtin_popcountll(x->mine);
}

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    int games = atoi(argv[3]); rng_s = 88172645463325252ULL ^ (u64)atoi(argv[4]);
    double noise = atof(argv[5]);
    init_tables();
    static Succ buf[8192];
    double sumMoves = 0, sumDistinct = 0; u64 positions = 0;
    u64 firstWins = 0, secondWins = 0, capped = 0; double sumLen = 0;
    int lenHist[7] = {0}; u64 viaLine = 0, viaAllK = 0, viaAllC = 0;
    for (int g = 0; g < games; g++) {
        St s = {0, 0, 0, 0, 0, 0};
        int ply, winner = -1;
        for (ply = 0; ply < 400; ply++) {
            int w;
            int n = gen(&s, buf, &w, 0);
            // legal placements: empty squares times the piece types in the mover's pool
            int empty = S - __builtin_popcountll(s.mk | s.mc | s.ok | s.oc);
            int types = (P - s.mC > __builtin_popcountll(s.mk)) + (s.mC > __builtin_popcountll(s.mc));
            sumMoves += empty * types;
            positions++;
            if (w) { winner = ply & 1; break; }
            int best = -1, bv = -(1 << 30);
            for (int j = 0; j < n; j++) {
                int v = eval_after(&buf[j]) + (int)((rnd() % 1000) * noise);
                if (v > bv) { bv = v; best = j; }
            }
            Succ *x = &buf[best];
            if (x->how == 1) viaLine++; else if (x->how == 2) viaAllK++; else if (x->how == 3) viaAllC++;
            s.mk = x->mine & ~x->cat; s.mc = x->mine & x->cat; s.ok = x->opp & ~x->cat; s.oc = x->opp & x->cat;
            s.mC = x->mC; s.oC = x->oC;
        }
        if (winner == 0) firstWins++; else if (winner == 1) secondWins++; else capped++;
        if (winner >= 0) { sumLen += ply + 1; int b = (ply + 1) / 20; if (b > 6) b = 6; lenHist[b]++; }
    }
    (void)sumDistinct;
    u64 done = firstWins + secondWins;
    printf("N=%d P=%d games=%d noise=%.2f: avg legal placements/turn %.1f, games decided %llu (first %llu, second %llu), "
           "unfinished after 400 plies %llu, avg length of decided games %.1f plies\n",
           N, P, games, noise, sumMoves / positions, (unsigned long long)done, (unsigned long long)firstWins,
           (unsigned long long)secondWins, (unsigned long long)capped, done ? sumLen / done : 0.0);
    printf("  per game (all games): lines removed %.2f, all-pieces-on-bed kitten graduations %.2f, cat returns %.2f\n", (double)viaLine / games, (double)viaAllK / games, (double)viaAllC / games);
    printf("  length histogram (plies, buckets of 20): ");
    for (int b = 0; b < 7; b++) printf("%d ", lenHist[b]);
    printf("\n");
    return 0;
}
