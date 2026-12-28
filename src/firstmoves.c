// firstmoves.c - the value of every distinct first placement (up to symmetry) of boop(N,P), by forward
// search: the shortest forced win for either player after that placement, searched to dmax plies.
// Squares are named as in line.c: column letter from the left, row number from the bottom.
// Usage: ./firstmoves N P dmax
#define NO_WMAIN
#include "wsolve.c"
int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]); int dmax = atoi(argv[3]);
    init_tables(); init_vmask();
    int lg = 22; tt = malloc(sizeof(TTE) << lg); ttmask = ((u64)1 << lg) - 1;
    for (u64 i = 0; i <= ttmask; i++) { tt[i].k0 = tt[i].k1 = 0; tt[i].win_d = 255; tt[i].fail_d = 0; }
    deadline = now() + 3600;
    St s = {0, 0, 0, 0, 0, 0};
    static Succ all[MAXS];
    int w, n = gen(&s, all, &w, 0);
    u128 seen[64]; int ns = 0;
    for (int i = 0; i < n; i++) {
        u128 k = succ_key(&all[i]); int dup = 0;
        for (int j = 0; j < ns; j++) if (seen[j] == k) dup = 1;
        if (dup) continue;
        seen[ns++] = k;
        St t; to_state(&all[i], &t);
        int res = 0, last = 0;                         // > 0: first player wins in res plies; < 0: loses
        for (int d = 1; d <= dmax && !res; d++) {
            if (attack(&t, k, d, 0)) res = -(d + 1);
            else if (!timed_out && defend(&t, k, d, 0)) res = d + 1;
            if (timed_out) { res = 0; break; }
            last = d;
        }
        if (timed_out)
            printf("N=%d P=%d first placement %s on %c%d: search incomplete, no forced win to %d\n", N, P,
                   all[i].type ? "cat" : "kitten", 'a' + all[i].sq % N, N - all[i].sq / N, last + 1);
        else
            printf("N=%d P=%d first placement %s on %c%d: %s %d\n", N, P, all[i].type ? "cat" : "kitten",
                   'a' + all[i].sq % N, N - all[i].sq / N,
                   res > 0 ? "first player wins in" : res < 0 ? "first player loses in" : "no forced win to",
                   res ? abs(res) : dmax);
        fflush(stdout);
    }
    return 0;
}
