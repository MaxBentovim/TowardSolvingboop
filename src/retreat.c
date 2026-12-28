// retreat.c - backward ("retreating") proof search on positions from real games.
// Input lines: "gid r hexkey" where r = plies left in the actual game including the
// winning move; the player to move is the eventual winner when r is odd.
// For each game, walk back from the end (r = 1, 2, 3, ...) and try to prove the
// eventual winner's forced win, by iterative deepening up to r + SLACK plies.
// A game's walk stops after two consecutive positions that are not proved.
// Usage: ./retreat N P node_budget seconds_per_position maxr < positions
#define NO_WMAIN
#include "wsolve.c"

#define SLACK 6

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    u64 budget = strtoull(argv[3], 0, 10);
    double secs = atof(argv[4]);
    int maxr = atoi(argv[5]);
    init_tables(); init_vmask();
    int lg = 23;
    tt = malloc(sizeof(TTE) << lg);
    ttmask = ((u64)1 << lg) - 1;
    char line[256];
    int curg = -1, fails = 0;
    while (fgets(line, sizeof line, stdin)) {
        int gid, r; char hx[64];
        if (sscanf(line, "%d %d %63s", &gid, &r, hx) != 3) continue;
        if (gid != curg) { curg = gid; fails = 0; }
        if (fails >= 2 || r > maxr) continue;
        St s; decode(parse_hex(hx), &s);
        u128 key = canon(s.mk | s.mc, s.ok | s.oc, s.mc | s.oc, s.mC, s.oC);
        for (u64 i = 0; i <= ttmask; i++) { tt[i].k0 = tt[i].k1 = 0; tt[i].win_d = 255; tt[i].fail_d = 0; }
        memset(hist, 0, sizeof hist);
        nodes = 0; ttstores = 0; timed_out = 0; node_limit = budget;
        double t0 = now(); deadline = t0 + secs;
        int proved = 0, D = 0, dlast = 0; u64 lastIter = 0;
        int dmax = r + SLACK;
        for (int d = (r & 1) ? 1 : 2; d <= dmax; d += 2) {
            u64 n0 = nodes;
            int ok = (r & 1) ? attack(&s, key, d, 0) : defend(&s, key, d, 0);
            if (timed_out) break;
            lastIter = nodes - n0;
            if (ok) { proved = 1; D = d; break; }
            dlast = d;
        }
        const char *st = proved ? "PROVED" : timed_out ? "BUDGET" : "OPEN";
        printf("%d %d %s %d %d %llu %llu %.2f\n", gid, r, st, D, dlast, (unsigned long long)nodes,
               (unsigned long long)lastIter, now() - t0);
        fflush(stdout);
        if (!proved) fails++; else fails = 0;
    }
    return 0;
}
