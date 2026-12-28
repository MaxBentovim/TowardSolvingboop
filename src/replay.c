// replay.c - plays a given sequence of placements from a position given as a hex key and reports, for
// each position on the way, whether the player to move can win at once, and whether the last position
// is the first again, exactly (the same key, with no rotation or reflection).
// Moves are read after the key as "C b6" (cat) or "K b6" (kitten); squares are named as in line.c. A
// move with a choice of line or of piece to remove takes a third word, the choice's number in the
// engine's order.
// Usage: ./replay N P < input
#define NO_WMAIN
#include "wsolve.c"

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    init_tables(); init_vmask();
    char hx[64], pc[8], sqn[8];
    if (scanf("%63s", hx) != 1) return 1;
    u128 start = parse_hex(hx), cur = start;
    St s; decode(cur, &s);
    static Succ all[MAXS];
    int ply = 0;
    while (scanf("%7s %7s", pc, sqn) == 2) {
        int t = (pc[0] == 'C' || pc[0] == 'c'), sq = (N - (sqn[1] - '0')) * N + (sqn[0] - 'a'), w, choice = 0, k = -1;
        int n = gen(&s, all, &w, 0), m = 0;
        ply++;
        // A: the player to move in the given position; B: the other player
        printf("ply %d: %s to move, immediate win available: %s\n", ply, ply % 2 ? "A" : "B", w ? "yes" : "no");
        for (int i = 0; i < n; i++)
            if (all[i].sq == sq && all[i].type == t) { if (m == choice) k = i; m++; }
        if (k < 0) { printf("  %s %s: not a legal non-winning placement\n", t ? "cat" : "kitten", sqn); return 2; }
        if (m > 1) printf("  (%d choices; the first taken)\n", m);
        cur = pack(all[k].mine, all[k].opp, all[k].cat, all[k].mC, all[k].oC);
        char hb[40]; hexkey(cur, hb);
        printf("  %s on %s -> %s\n", t ? "cat" : "kitten", sqn, hb);
        decode(cur, &s);
    }
    int w; gen(&s, all, &w, 0);
    printf("after ply %d: %s to move, can win at once: %s; position equals the first exactly: %s\n", ply,
           ply % 2 ? "B" : "A",
           w ? "yes" : "no", cur == start ? "yes" : "no");
    return 0;
}
