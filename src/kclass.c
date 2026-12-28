// kclass.c - classify given positions (hex keys, player to move's view) by forward
// search: forced win / forced loss for the player to move within d plies, or not.
// Usage: ./kclass N P dmax node_budget seconds < keys
#define NO_WMAIN
#include "wsolve.c"
int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    int dmax = atoi(argv[3]); u64 budget = strtoull(argv[4], 0, 10); double secs = atof(argv[5]);
    init_tables(); init_vmask();
    int lg = argc > 6 ? atoi(argv[6]) : 22; tt = malloc(sizeof(TTE) << lg); ttmask = ((u64)1 << lg) - 1;
    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        char hx[64]; if (sscanf(line, "%63s", hx) != 1) continue;
        St s; decode(parse_hex(hx), &s);
        u128 key = canon(s.mk | s.mc, s.ok | s.oc, s.mc | s.oc, s.mC, s.oC);
        for (u64 i = 0; i <= ttmask; i++) { tt[i].k0 = tt[i].k1 = 0; tt[i].win_d = 255; tt[i].fail_d = 0; }
        memset(hist, 0, sizeof hist);
        nodes = 0; timed_out = 0; node_limit = budget; double t0 = now(); deadline = t0 + secs;
        const char *res = "OPEN"; int D = 0, dl = 0;
        for (int d = 1; d <= dmax; d++) {
            int ok = (d & 1) ? attack(&s, key, d, 0) : defend(&s, key, d, 0);
            if (timed_out) { res = "BUDGET"; break; }
            if (ok) { res = (d & 1) ? "WIN" : "LOSS"; D = d; break; }
            dl = d;
        }
        printf("%s %s %d %d %llu %.2f\n", hx, res, D, dl, (unsigned long long)nodes, now() - t0);
        fflush(stdout);
    }
    return 0;
}
