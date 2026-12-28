// sevencats.c - a randomized check of Proposition 2: in the final stage of boop(N,P) with N*N > 5(P-1),
// a player who starts a turn with P-1 cats on the board can win at once. Draws candidates of the final
// stage in which the player to move has P-1 cats on the board and the opponent, who has just moved and
// has no three cats in a row, a random number from 0 to P-1, and checks each for an immediate win.
// Usage: ./sevencats N P samples seed
#define NO_WMAIN
#include "wsolve.c"

static u64 rs = 88172645463325252ULL;
static u64 rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static u64 random_set(u64 avoid, int k) {              // k random squares outside avoid
    u64 m = 0;
    while (__builtin_popcountll(m) < k) {
        int sq = rnd() % S;
        if (!((avoid | m) >> sq & 1)) m |= 1ULL << sq;
    }
    return m;
}

static int has_triple(u64 m) {
    for (int i = 0; i < ntrip; i++)
        if ((m & triples[i]) == triples[i]) return 1;
    return 0;
}

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    long samples = atol(argv[3]);
    rs ^= (u64)atol(argv[4]) * 0x9E3779B97F4A7C15ULL;
    init_tables(); init_vmask();
    static Succ all[MAXS];
    long wins = 0, by_opp[16] = {0};
    for (long i = 0; i < samples; i++) {
        u64 m = random_set(0, P - 1), o;
        int k = rnd() % P;
        do { o = random_set(m, k); } while (has_triple(o));
        St s = {0, m, 0, o, P, P};                     // mover's kittens, cats; opponent's; cat totals
        int w;
        gen(&s, all, &w, 0);
        wins += w; by_opp[k] += w;
    }
    printf("boop(%d,%d) final stage, mover with %d cats on the board: %ld of %ld sampled candidates have an "
           "immediate win\n", N, P, P - 1, wins, samples);
    return wins == samples ? 0 : 1;
}
