// notriple.c - for k = 0..K, the number of sets of k squares of an N x N board that contain no
// three squares in a row (consecutive, in a row, column or diagonal). Used by
// scripts/count_positions.py to exclude positions in which the player who has just moved has
// three cats in a row (Lemma 2 of the paper).
// Usage: ./notriple N K
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef uint64_t u64;

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s N K\n", argv[0]); return 1; }
    int N = atoi(argv[1]), K = atoi(argv[2]), S = N * N;
    u64 tri[256]; int nt = 0;
    int dr[4] = {0, 1, 1, 1}, dc[4] = {1, 0, 1, -1};
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++)
            for (int d = 0; d < 4; d++) {
                int r2 = r + 2 * dr[d], c2 = c + 2 * dc[d];
                if (r2 < 0 || r2 >= N || c2 < 0 || c2 >= N) continue;
                tri[nt++] = (1ULL << (r * N + c)) | (1ULL << ((r + dr[d]) * N + c + dc[d])) | (1ULL << (r2 * N + c2));
            }
    for (int k = 0; k <= K && k <= S; k++) {
        unsigned long long count = 0;
        if (k == 0) { printf("0 1\n"); continue; }
        u64 v = (1ULL << k) - 1, top = 1ULL << S;
        while (v < top) {
            int bad = 0;
            for (int t = 0; t < nt; t++) if ((v & tri[t]) == tri[t]) { bad = 1; break; }
            if (!bad) count++;
            u64 c = v & -v, r = v + c;          // Gosper's hack: next set of k bits
            v = (((r ^ v) >> 2) / c) | r;
        }
        printf("%d %llu\n", k, count);
    }
    return 0;
}
