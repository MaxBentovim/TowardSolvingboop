// rulegap.c - how often the printed rules and Board Game Arena's differ in play: turns that end, after
// booping, with a line of three (not all cats) and all P of the player's pieces on the board. The printed
// rules then let the player remove any one piece instead of a line. Built with -DRULEBOOK, for games played under
// the printed rules, it also counts how often the player did so, and how often a line of three was then left on the
// board: the piece taken back can be one of the line's own.
//
// Usage: ./rulegap N P records < game_records_depth3.txt   recorded games: turns where it happened, and
//                                                          where some legal placement would have led to it
//        ./rulegap N P greedy GAMES SEED NOISE             the greedy bot of selfplay.c, same games
#define _GNU_SOURCE
#define main selfplay_main
#include "selfplay.c"
#undef main
#include "moves.h"

static u64 turns, happened, possible, lines, singles, single_then, left_line, games, games_with;

// Counts a turn: the n outcomes of a position, and the one that was played. Returns 1 if the placement ended the turn
// with both. Then one of its outcomes removes a line from a full set of P pieces, which leaves P - 3.
static int count_turn(const Succ *all, int n, const Succ *played) {
    int any = 0, both = 0;
    for (int j = 0; j < n; j++)
        if (all[j].how == 1 && __builtin_popcountll(all[j].opp) == P - 3) {
            any = 1;
            both |= all[j].sq == played->sq && all[j].type == played->type;
        }
    turns++; possible += any; lines += played->how == 1; singles += played->how > 1;
    if (!both) return 0;
    happened++;
    if (played->how == 1) return 1;
    single_then++;
    for (int i = 0; i < ntrip; i++) if ((played->opp & triples[i]) == triples[i]) { left_line++; break; }
    return 1;
}

static St state(const Succ *x) {
    return (St){x->mine & ~x->cat, x->mine & x->cat, x->opp & ~x->cat, x->opp & x->cat, x->mC, x->oC};
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: see the top of rulegap.c\n"); return 1; }
    N = atoi(argv[1]); P = atoi(argv[2]);
    init_tables();
    static Succ buf[8192];
    if (!strcmp(argv[3], "records")) {
        char line[256], hx[64], move[64], last_move[64] = "", text[64];
        int game, left, last_game = -1, last_left = 0, in_game = 0;
        u128 last = 0;
        while (fgets(line, sizeof line, stdin)) {
            if (line[0] == 'G') continue;
            if (sscanf(line, "%d %d %63s %63s", &game, &left, hx, move) != 4) { fprintf(stderr, "not a turn with its move: %s", line); return 2; }
            u128 k = parse_hex(hx);
            if (game != last_game) { games++; games_with += in_game; in_game = 0; }
            else if (left == last_left - 1) {                 // the turn played from `last` to `k`
                St s; int w, found = -1;
                decode(last, &s);
                int n = gen(&s, buf, &w, 0);
                for (int i = 0; i < n && found < 0; i++) { write_move(&s, &buf[i], text); if (!strcmp(text, last_move)) found = i; }
                if (found < 0 || pack(buf[found].mine, buf[found].opp, buf[found].cat, buf[found].mC, buf[found].oC) != k) {
                    fprintf(stderr, "game %d, %d plies left: %s does not lead to the next position\n", game, last_left, last_move);
                    return 2;
                }
                in_game |= count_turn(buf, n, &buf[found]);
            }
            last_game = game; last_left = left; last = k;
            strcpy(last_move, move);
        }
        games_with += in_game;
    } else {
        if (argc < 7) return 1;
        games = atoi(argv[4]); rng_s = 88172645463325252ULL ^ (u64)atoi(argv[5]);
        double noise = atof(argv[6]);
        for (u64 g = 0; g < games; g++) {                     // the loop of selfplay.c
            St s = {0, 0, 0, 0, 0, 0};
            int in_game = 0;
            for (int ply = 0; ply < 400; ply++) {
                int w, n = gen(&s, buf, &w, 0), best = -1, bv = -(1 << 30);
                if (w) break;
                for (int j = 0; j < n; j++) {
                    int v = eval_after(&buf[j]) + (int)((rnd() % 1000) * noise);
                    if (v > bv) { bv = v; best = j; }
                }
                in_game |= count_turn(buf, n, &buf[best]);
                s = state(&buf[best]);
            }
            games_with += in_game;
        }
    }
    printf("boop(%d,%d) %s: %llu games, %llu turns that did not win; lines removed %llu, single pieces removed %llu\n"
           "  turns ending with both a line and all %d pieces on the board: %llu (%.2f%% of turns), in %llu games (%.1f%%)\n"
           "  of these, turns that took back one piece: %llu, of which a line of three stayed on the board after %llu\n"
           "  turns where some placement led there: %llu (%.2f%%)\n", N, P, argv[3], (unsigned long long)games,
           (unsigned long long)turns, (unsigned long long)lines, (unsigned long long)singles, P, (unsigned long long)happened,
           100.0 * happened / turns, (unsigned long long)games_with, 100.0 * games_with / games, (unsigned long long)single_then,
           (unsigned long long)left_line, (unsigned long long)possible, 100.0 * possible / turns);
    return 0;
}
