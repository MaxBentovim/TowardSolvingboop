// ladder.c - alpha-beta bots for boop. (validated engine in boop.c).
// Self-play at a given search depth, head-to-head matches, and game records.
//
//   ./ladder 6 8 selfplay DEPTH GAMES SEED [records_file]
//   ./ladder 6 8 match DEPTH_A DEPTH_B GAMES SEED
//
// Each game starts with two random plies for variety; after that each bot
// plays its best move by alpha-beta search to DEPTH plies, with small random
// noise at the leaves. A game stops on a win, when a position occurs for the
// third time (a loop), or after CAP plies (unfinished).
//
// The records keep the decided games: a line "G game winner plies", then one for every turn, "game, plies left
// with the winning move, position, move". The move is the one that the bot chose, since the next position does
// not always tell: two placements can lead to the same one.
#define _GNU_SOURCE
#define NO_MAIN
#include "boop.c"
#include "moves.h"

#define CAP 300
#define WIN 1000000
#define MAXPLY 16

static u64 rng_s = 0x9E3779B97F4A7C15ULL;
static inline u64 rnd(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 7; rng_s ^= rng_s << 17; return rng_s; }
static int noise_amp = 8;
static u64 nodes;

static inline int pc(u64 x) { return __builtin_popcountll(x); }

static inline void two_counts(u64 me, u64 mecats, u64 occ, int *thr, int *cthr) {
    int t = 0, c = 0;
    for (int i = 0; i < ntrip; i++) {
        u64 T = triples[i];
        if (pc(occ & T) == 2) {
            if (pc(me & T) == 2) { t++; if (pc(mecats & T) == 2) c++; }
        }
    }
    *thr = t; *cthr = c;
}

// Static evaluation from the point of view of the player to move.
static int eval_state(const St *s) {
    u64 mine = s->mk | s->mc, opp = s->ok | s->oc, occ = mine | opp;
    int mt, mct, ot, oct;
    two_counts(mine, s->mc, occ, &mt, &mct);
    two_counts(opp, s->oc, occ, &ot, &oct);
    int myPoolCats = s->mC - pc(s->mc), oppPoolCats = s->oC - pc(s->oc);
    int v = 1000 * (s->mC - s->oC) + 80 * (pc(s->mc) - pc(s->oc)) + 4 * (pc(mine) - pc(opp))
          + 50 * mt - 35 * ot
          + (myPoolCats > 0 ? 250 : 60) * mct - (oppPoolCats > 0 ? 180 : 50) * oct;
    return v;
}

static inline void to_state(const Succ *x, St *t) {
    t->mk = x->mine & ~x->cat; t->mc = x->mine & x->cat;
    t->ok = x->opp & ~x->cat;  t->oc = x->opp & x->cat;
    t->mC = x->mC; t->oC = x->oC;
}

static Succ sb[MAXPLY][8192];
static int ord_sc[MAXPLY][8192], ord_ix[MAXPLY][8192];

static void order(int ply, int n) {
    for (int j = 0; j < n; j++) {
        St t; to_state(&sb[ply][j], &t);
        ord_sc[ply][j] = -eval_state(&t);
        ord_ix[ply][j] = j;
    }
    // insertion sort, descending
    for (int i = 1; i < n; i++) {
        int x = ord_ix[ply][i], v = ord_sc[ply][x], k = i - 1;
        while (k >= 0 && ord_sc[ply][ord_ix[ply][k]] < v) { ord_ix[ply][k + 1] = ord_ix[ply][k]; k--; }
        ord_ix[ply][k + 1] = x;
    }
}

static int negamax(const St *s, int depth, int alpha, int beta, int ply) {
    nodes++;
    int w;
    int n = gen(s, sb[ply], &w, 1);
    if (w) return WIN - ply;
    if (depth == 0 || ply >= MAXPLY - 1) return eval_state(s) + (int)(rnd() % (2 * noise_amp + 1)) - noise_amp;
    order(ply, n);
    int best = -2 * WIN;
    for (int i = 0; i < n; i++) {
        St t; to_state(&sb[ply][ord_ix[ply][i]], &t);
        int v = -negamax(&t, depth - 1, -beta, -alpha, ply + 1);
        if (v > best) best = v;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    return best;
}

// Choose a move. Returns 1 if the mover wins at once (game over), else writes next state. Writes the move, too.
static int choose(const St *s, int depth, int random_move, St *next, char *move) {
    int w;
    int n = gen(s, sb[0], &w, 1);
    *move = 0;
    if (w) { n = gen(s, sb[0], &w, 0); winning_move(s, sb[0], n, move); return 1; }
    if (random_move) { Succ *x = &sb[0][rnd() % n]; to_state(x, next); write_move(s, x, move); return 0; }
    order(0, n);
    int best = -2 * WIN, bi = ord_ix[0][0];
    int alpha = -2 * WIN;
    for (int i = 0; i < n; i++) {
        int j = ord_ix[0][i];
        St t; to_state(&sb[0][j], &t);
        int v = -negamax(&t, depth - 1, -2 * WIN, -alpha, 1);
        if (v > best) { best = v; bi = j; }
        if (best > alpha) alpha = best;
    }
    to_state(&sb[0][bi], next);
    write_move(s, &sb[0][bi], move);
    return 0;
}

static u128 rawkey(const St *s) { return pack(s->mk | s->mc, s->ok | s->oc, s->mc | s->oc, s->mC, s->oC); }

// Plays one game; dFirst/dSecond are search depths. Returns 0 first wins, 1 second wins,
// 2 loop, 3 unfinished. *len = plies played (including the winning move).
static u128 hist[CAP + 1];
static char moved[CAP + 1][40];
static int play(int dFirst, int dSecond, int *len, FILE *rec, int gid) {
    St s = {0, 0, 0, 0, 0, 0};
    u128 canonHist[CAP + 1];
    int result = 3, ply;
    for (ply = 0; ply < CAP; ply++) {
        hist[ply] = rawkey(&s);
        u128 ck = canon(s.mk | s.mc, s.ok | s.oc, s.mc | s.oc, s.mC, s.oC);
        canonHist[ply] = ck;
        int reps = 0;
        for (int i = ply - 2; i >= 0; i -= 2) if (canonHist[i] == ck) reps++;
        if (reps >= 2) { result = 2; if (getenv("LOOPLOG")) { char hb[40]; hexkey(rawkey(&s), hb); fprintf(stderr, "LOOP ply %d moverCats %d oppCats %d moverOn %d oppOn %d key %s\n", ply, s.mC, s.oC, __builtin_popcountll(s.mk | s.mc), __builtin_popcountll(s.ok | s.oc), hb); } break; }
        int d = (ply % 2 == 0) ? dFirst : dSecond;
        St nx;
        if (choose(&s, d, ply < 2, &nx, moved[ply])) { result = ply % 2; ply++; break; }
        s = nx;
    }
    *len = ply;
    if (rec && result <= 1) {
        fprintf(rec, "G %d %d %d\n", gid, result, ply);
        for (int i = 0; i < ply; i++) {
            char hb[40]; hexkey(hist[i], hb);
            fprintf(rec, "%d %d %s %s\n", gid, ply - i, hb, moved[i]);
        }
    }
    return result;
}

int main(int argc, char **argv) {
    N = atoi(argv[1]); P = atoi(argv[2]);
    init_tables();
    const char *mode = argv[3];
    if (!strcmp(mode, "selfplay")) {
        int d = atoi(argv[4]), games = atoi(argv[5]);
        rng_s ^= (u64)atoi(argv[6]) * 0x2545F4914F6CDD1DULL;
        FILE *rec = argc > 7 ? fopen(argv[7], "w") : NULL;
        if (argc > 7 && !rec) { fprintf(stderr, "cannot write %s\n", argv[7]); return 1; }
        int cnt[4] = {0}; double sumLen = 0; int decided = 0;
        double t0 = now();
        for (int g = 0; g < games; g++) {
            int len; int r = play(d, d, &len, rec, g);
            cnt[r]++;
            if (r <= 1) { sumLen += len; decided++; }
        }
        printf("selfplay depth=%d games=%d: first %d, second %d, loops %d, unfinished %d; "
               "first-player share of decided %.1f%%; avg length %.1f plies; nodes %llu; %.0fs\n",
               d, games, cnt[0], cnt[1], cnt[2], cnt[3],
               decided ? 100.0 * cnt[0] / decided : 0.0, decided ? sumLen / decided : 0.0,
               (unsigned long long)nodes, now() - t0);
        if (rec) fclose(rec);
    } else if (!strcmp(mode, "match")) {
        int dA = atoi(argv[4]), dB = atoi(argv[5]), games = atoi(argv[6]);
        rng_s ^= (u64)atoi(argv[7]) * 0x2545F4914F6CDD1DULL;
        int aWins = 0, bWins = 0, other = 0;
        double t0 = now();
        for (int g = 0; g < games; g++) {
            int len, aFirst = (g % 2 == 0);
            int r = aFirst ? play(dA, dB, &len, NULL, g) : play(dB, dA, &len, NULL, g);
            if (r >= 2) other++;
            else if ((r == 0) == aFirst) aWins++;
            else bWins++;
        }
        printf("match depth %d vs depth %d, %d games: %d-%d (others %d), %.0fs\n", dA, dB, games, aWins, bWins, other, now() - t0);
    }
    return 0;
}
