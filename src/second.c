// second.c - a second engine for boop., written separately from boop.c so that each can check the other.
//
// It shares no code with boop.c and works differently: the board is an array of squares, not bit masks;
// all pushes are read off the board as it stood before the piece was placed, not made one after another;
// positions are encoded in base 5; and the solver sweeps over all positions once for every length of win
// instead of working backwards through a queue.
//
// Rules, where the printed rulebook and Board Game Arena's rules summary differ (a player who has both a
// line of three and all P pieces on the board after booping):
//   bga       the line comes first, so one line must be removed
//   rulebook  the player chooses: remove a line, or any one piece
//   either    the first player never uses that choice, the second may: what the first player can force here,
//             that player can force under both
//   either2   the same with the players exchanged
//
// Positions are read and written as text: the rows from the top, separated by "/", then the cat totals (on
// the board and in the pool) of the player to move and of the opponent. x and X are the kittens and cats
// of the player to move, o and O the opponent's, "." an empty square. Example: ..x../.O.../...../...../..... 0 3
//
// Usage:
//   ./second N P solve RULES [table FILE] [playbook FILE] [delay FILE]
//       Every position reachable from the empty board, solved exactly. table: one line per position up to
//       symmetry, "BOARD CATS CATS RESULT PLIES", each board the first of its eight images in ASCII order.
//       playbook: a strategy for the first player (for the second with either2), for
//       certificates/check_certificate.py: a win if there is one, else a way never to lose.
//       delay: where the first player wins, a strategy for the second that puts the win off as long as
//       possible: it shows that no win is faster. With either2 it holds under both rule sets.
//   ./second N P stage RULES [table FILE]     the same for every position of the final stage (all cats)
//   ./second N P moves RULES < positions      legal placements, how many win at once, distinct next positions
//   ./second N P search RULES D < positions   the shortest forced win for either player, up to D plies; and,
//                                             for a win in 3 to 7 plies, every move that wins as fast
//   ./second N P check RULES win|hold|D [START ...] < playbook
//                                             checks a playbook as certificates/check_certificate.py does, but fast
//                                             enough for millions of positions: with win, the player to move in
//                                             each START ("BOARD CATS CATS", by default the empty board) wins; with
//                                             hold, that player never loses; with a number D, that player cannot win
//                                             within D plies, and the playbook is the opponent's. With either, the
//                                             player with the playbook never uses the choice and the other may. For
//                                             win and hold, a header line "# player: second" makes the empty board a
//                                             position of the opponent's. D is at most 1000. Whatever is not written
//                                             exactly as it should be is refused (scripts/test_second.py).
//   ./second N P perft RULES D                sequences of D plies from the empty board
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint64_t u64;
typedef uint32_t u32;

enum { EMPTY, YOUR_CAT, MY_CAT, YOUR_KITTEN, MY_KITTEN };   // in ASCII order of ".OXox"
static const char LETTER[] = ".OXox";
static const int SWAP[5] = {EMPTY, MY_CAT, YOUR_CAT, MY_KITTEN, YOUR_KITTEN};

typedef struct { uint8_t sq[36]; uint8_t my_cats, your_cats, second; } Pos;   // second: the second player moves
typedef struct { Pos pos; uint8_t piece, square, ngone, gone[3]; } Move;
typedef struct { u64 a, b; } Code;

static int N, P, S, HALF;
static int choice[2];                      // may the first / second player choose?
static int near8[36][8], beyond8[36][8], nnear[36];   // beyond = -1: off the board
static int line3[128][3], nlines;
static int image[8][36];

static void setup(void) {
    S = N * N; HALF = S / 2;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            int s = r * N + c;
            for (int dr = -1; dr <= 1; dr++)
                for (int dc = -1; dc <= 1; dc++) {
                    int r1 = r + dr, c1 = c + dc, r2 = r1 + dr, c2 = c1 + dc;
                    if ((!dr && !dc) || r1 < 0 || r1 >= N || c1 < 0 || c1 >= N) continue;
                    near8[s][nnear[s]] = r1 * N + c1;
                    beyond8[s][nnear[s]++] = r2 < 0 || r2 >= N || c2 < 0 || c2 >= N ? -1 : r2 * N + c2;
                }
            for (int k = 0; k < 4; k++) {
                int dr = k > 0, dc = k == 1 ? 0 : k == 3 ? -1 : 1;     // right, down, down-right, down-left
                if (r + 2 * dr >= N || c + 2 * dc >= N || c + 2 * dc < 0) continue;
                for (int i = 0; i < 3; i++) line3[nlines][i] = (r + i * dr) * N + c + i * dc;
                nlines++;
            }
            for (int k = 0; k < 8; k++) {                              // four turns, each also transposed
                int a = r, b = c;
                for (int i = 0; i < k % 4; i++) { int t = a; a = b; b = N - 1 - t; }
                if (k >= 4) { int t = a; a = b; b = t; }
                image[k][s] = a * N + b;
            }
        }
}

// All ways to play one turn. Returns the number of moves that do not win; *placements counts the legal
// placements and *winning those that win at once. With out == NULL it stops at the first win.
static int play(const Pos *p, Move *out, int *placements, int *winning) {
    int count[5] = {0}, n = 0;
    for (int s = 0; s < S; s++) count[p->sq[s]]++;
    int pool[2] = {P - p->my_cats - count[MY_KITTEN], p->my_cats - count[MY_CAT]};
    int may_choose = choice[p->second];
    *placements = *winning = 0;
    for (int s = 0; s < S; s++) {
        if (p->sq[s] != EMPTY) continue;
        for (int cat = 0; cat < 2; cat++) {
            if (pool[cat] <= 0) continue;
            ++*placements;
            uint8_t b[36];
            memcpy(b, p->sq, sizeof b);
            b[s] = cat ? MY_CAT : MY_KITTEN;
            for (int i = 0; i < nnear[s]; i++) {
                int v = p->sq[near8[s][i]], to = beyond8[s][i];
                if (v == EMPTY || (!cat && (v == MY_CAT || v == YOUR_CAT))) continue;
                if (to >= 0) { if (p->sq[to] != EMPTY) continue; b[to] = v; }
                b[near8[s][i]] = EMPTY;
            }
            int mine = 0, kittens = 0, rows[128], nrows = 0, won = 0;
            for (int i = 0; i < S; i++) { kittens += b[i] == MY_KITTEN; mine += b[i] == MY_KITTEN || b[i] == MY_CAT; }
            if (mine >= 3)
                for (int i = 0; i < nlines; i++) {
                    int c = 0, k = 0;
                    for (int j = 0; j < 3; j++) { int v = b[line3[i][j]]; c += v == MY_CAT; k += v == MY_KITTEN; }
                    if (c == 3) won = 1;
                    if (c + k == 3) rows[nrows++] = i;
                }
            if (mine == P && !kittens) won = 1;
            if (won) { ++*winning; if (!out) return 0; continue; }
            if (!out) continue;
            Move m;
            memset(&m, 0, sizeof m);
            m.piece = cat; m.square = s;
            for (int i = 0; i < S; i++) m.pos.sq[i] = SWAP[b[i]];
            m.pos.second = !p->second;
            m.pos.my_cats = p->your_cats;
            m.pos.your_cats = p->my_cats;
            for (int i = 0; i < nrows; i++) {
                Move q = m;
                q.ngone = 3;
                for (int j = 0; j < 3; j++) {
                    int t = line3[rows[i]][j];
                    q.gone[j] = t; q.pos.sq[t] = EMPTY; q.pos.your_cats += b[t] == MY_KITTEN;
                }
                out[n++] = q;
            }
            if (mine == P && (!nrows || may_choose))
                for (int t = 0; t < S; t++) {
                    if (b[t] != MY_KITTEN && b[t] != MY_CAT) continue;
                    Move q = m;
                    q.ngone = 1;
                    q.gone[0] = t; q.pos.sq[t] = EMPTY; q.pos.your_cats += b[t] == MY_KITTEN;
                    out[n++] = q;
                }
            else if (!nrows) out[n++] = m;
        }
    }
    return n;
}

static int wins_now(const Pos *p) {                         // a win needs three cats on the board, so two before the move
    int a, w, cats = 0;
    for (int s = 0; s < S; s++) cats += p->sq[s] == MY_CAT;
    if (cats < 2) return 0;
    play(p, NULL, &a, &w);
    return w > 0;
}

// ---- codes: base 5, the first half of the squares in a, the second half and the totals in b
static Code encode(const Pos *p, int k) {
    Code c = {0, 0};
    for (int i = 0; i < HALF; i++) c.a = c.a * 5 + p->sq[image[k][i]];
    for (int i = HALF; i < S; i++) c.b = c.b * 5 + p->sq[image[k][i]];
    c.b |= (u64)p->my_cats << 48 | (u64)p->your_cats << 52 | (u64)(p->second && choice[0] != choice[1]) << 56;
    return c;
}
static int less(Code x, Code y) { return x.a != y.a ? x.a < y.a : x.b < y.b; }
static int same(Code x, Code y) { return x.a == y.a && x.b == y.b; }
static Code canonical(const Pos *p) {                       // the first image in ASCII order
    Code best = encode(p, 0);
    for (int k = 1; k < 8; k++) {
        u64 a = 0;
        for (int i = 0; i < HALF; i++) a = a * 5 + p->sq[image[k][i]];
        if (a > best.a) continue;
        Code c = encode(p, k);
        if (less(c, best)) best = c;
    }
    return best;
}
static Pos decode(Code c) {
    Pos p;
    memset(&p, 0, sizeof p);
    p.my_cats = c.b >> 48 & 15; p.your_cats = c.b >> 52 & 15; p.second = c.b >> 56 & 1;
    c.b &= ((u64)1 << 48) - 1;
    for (int i = S - 1; i >= HALF; i--) { p.sq[i] = c.b % 5; c.b /= 5; }
    for (int i = HALF - 1; i >= 0; i--) { p.sq[i] = c.a % 5; c.a /= 5; }
    return p;
}
static u64 mix(Code c) {
    u64 x = c.a * 0xff51afd7ed558ccdULL ^ (c.b + 0x632be59bd9b4e019ULL) * 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 32; x *= 0xd6e8feb86659fd93ULL; x ^= x >> 29;
    return x;
}

// ---- reading numbers, positions and moves: whatever is not written exactly as it should be is refused
static int whole(const char *s, long least, long most, long *v) {     // is s a whole number in that range?
    char *end;
    if (*s < '0' || *s > '9') return 0;
    errno = 0;
    *v = strtol(s, &end, 10);
    return !*end && !errno && *v >= least && *v <= most;
}
static int number(const char *s, long least, long most, const char *what) {
    long v;
    if (whole(s, least, most, &v)) return (int)v;
    fprintf(stderr, "%s must be a whole number from %ld to %ld, not \"%s\"\n", what, least, most, s);
    exit(1);
}
static int read_square(const char *s) {                    // a1 is the bottom left square
    int c = s[0] - 'a', r = s[0] ? s[1] - '0' : 0;
    return c < 0 || c >= N || r < 1 || r > N ? -1 : (N - r) * N + c;
}
static int read_move(const char *s, int *piece, int *square, int *ngone, int *gone) {   // x:c3, X:b3-b4 or x:b3-a4,b3,c2
    if ((s[0] != 'x' && s[0] != 'X') || s[1] != ':' || (*square = read_square(s + 2)) < 0) return 0;
    *piece = s[0] == 'X';
    *ngone = 0;
    for (s += 4; *s; s += 3) {
        if (*s != (*ngone ? ',' : '-') || *ngone == 3 || (gone[*ngone] = read_square(s + 1)) < 0) return 0;
        ++*ngone;
    }
    return *ngone != 2;
}
static void show(const Pos *p, char *out) {
    for (int s = 0; s < S; s++) { if (s && s % N == 0) *out++ = '/'; *out++ = LETTER[p->sq[s]]; }
    sprintf(out, " %d %d", p->my_cats, p->your_cats);
}
static int read_pos(const char *in, Pos *p) {               // "BOARD CATS CATS", with pieces that the players can have
    char board[64], mine[16], yours[16], more[2];
    int have[5] = {0};
    long mc, yc;
    memset(p, 0, sizeof *p);
    if (sscanf(in, "%63s %15s %15s %1s", board, mine, yours, more) != 3) return 0;
    if (!whole(mine, 0, P, &mc) || !whole(yours, 0, P, &yc) || (int)strlen(board) != S + N - 1) return 0;
    for (int i = 0, s = 0; board[i]; i++) {
        if (i % (N + 1) == N) { if (board[i] != '/') return 0; continue; }
        const char *at = strchr(LETTER, board[i]);
        if (!at) return 0;
        have[p->sq[s++] = at - LETTER]++;
    }
    p->my_cats = mc; p->your_cats = yc;
    return have[MY_CAT] <= mc && have[YOUR_CAT] <= yc && have[MY_KITTEN] <= P - mc && have[YOUR_KITTEN] <= P - yc;
}
static void *need(void *p) { if (!p) { fprintf(stderr, "out of memory\n"); exit(1); } return p; }
static int cmp_code(const void *x, const void *y) {
    const Code *a = x, *b = y;
    return less(*a, *b) ? -1 : less(*b, *a);
}
static int cmp_u32(const void *x, const void *y) { u32 a = *(const u32 *)x, b = *(const u32 *)y; return a < b ? -1 : a > b; }

// ---- exact solution
static Code *code; static u32 count, room, *slot; static u64 slots;
static u32 *succ; static u64 *first, nsucc, succroom;
static uint8_t *result, *length;                            // result: 0 draw, 1 win, 2 loss for the player to move
static Move buf[4096];

static u32 index_of(Code c, int add) {
    if (add && (u64)count * 2 >= slots) {
        free(slot);
        slots = slots ? slots * 2 : 1 << 20;
        slot = need(calloc(slots, sizeof *slot));
        for (u32 i = 0; i < count; i++) { u64 h = mix(code[i]) & (slots - 1); while (slot[h]) h = (h + 1) & (slots - 1); slot[h] = i + 1; }
    }
    u64 h = mix(c) & (slots - 1);
    for (; slot[h]; h = (h + 1) & (slots - 1)) if (same(code[slot[h] - 1], c)) return slot[h] - 1;
    if (!add) { fprintf(stderr, "position not found\n"); exit(2); }
    if (count == room) { room = room ? room * 2 : 1 << 20; code = need(realloc(code, room * sizeof *code)); }
    code[count] = c; slot[h] = count + 1;
    return count++;
}

static void add_stage(Pos *p, int s, int mine, int yours) {  // every placement of fewer than P cats each
    if (s == S) {
        for (int i = 0; i < nlines; i++)
            if (p->sq[line3[i][0]] == YOUR_CAT && p->sq[line3[i][1]] == YOUR_CAT && p->sq[line3[i][2]] == YOUR_CAT) return;
        index_of(canonical(p), 1);
        return;
    }
    p->sq[s] = EMPTY; add_stage(p, s + 1, mine, yours);
    if (mine < P - 1) { p->sq[s] = MY_CAT; add_stage(p, s + 1, mine + 1, yours); }
    if (yours < P - 1) { p->sq[s] = YOUR_CAT; add_stage(p, s + 1, mine, yours + 1); }
    p->sq[s] = EMPTY;
}

static int next_indices(const Pos *p, u32 *out, int *win) {
    int pl, n = play(p, buf, &pl, win), m = 0;
    for (int i = 0; i < n; i++) out[i] = index_of(canonical(&buf[i].pos), 1);
    qsort(out, n, sizeof *out, cmp_u32);
    for (int i = 0; i < n; i++) if (!m || out[i] != out[m - 1]) out[m++] = out[i];
    return m;
}

static void solve(int stage) {
    static u32 tmp[4096];
    Pos p;
    memset(&p, 0, sizeof p);
    if (stage) p.my_cats = p.your_cats = P;
    index_of(canonical(&p), 1);
    if (stage) add_stage(&p, 0, 0, 0);
    u64 firstroom = 0; u32 resroom = 0;
    for (u32 i = 0; i < count; i++) {
        if (i + 2 > firstroom) { firstroom = firstroom ? firstroom * 2 : 1 << 20; first = need(realloc(first, firstroom * sizeof *first)); }
        if (i == 0) first[0] = 0;
        if (i >= resroom) { resroom = resroom ? resroom * 2 : 1 << 20; result = need(realloc(result, resroom)); length = need(realloc(length, resroom)); }
        Pos q = decode(code[i]);
        int win, m = next_indices(&q, tmp, &win);            // moves that decline a win count as reachable too
        result[i] = win ? 1 : 0; length[i] = win ? 1 : 0;
        if (win) m = 0;
        if (nsucc + m > succroom) { succroom = succroom ? succroom * 3 / 2 : 1 << 24; succ = need(realloc(succ, succroom * sizeof *succ)); }
        memcpy(succ + nsucc, tmp, m * sizeof *tmp);
        nsucc += m; first[i + 1] = nsucc;
    }
    for (int n = 2, idle = 0; idle < 2; n++) {               // even n: losses in n plies; odd n: wins in n
        u32 found = 0;
        if (n > 250) { fprintf(stderr, "a win longer than 250 plies\n"); exit(2); }
        for (u32 i = 0; i < count; i++) {
            if (result[i]) continue;
            int yes = !(n & 1);
            for (u64 e = first[i]; e < first[i + 1]; e++) {
                u32 j = succ[e];
                if (n & 1) { if (result[j] == 2 && length[j] == n - 1) { yes = 1; break; } }
                else if (result[j] != 1 || length[j] >= n) { yes = 0; break; }
            }
            if (yes) { result[i] = n & 1 ? 1 : 2; length[i] = n; found++; }
        }
        idle = found ? 0 : idle + 1;
    }
    u64 w = 0, l = 0;
    for (u32 i = 0; i < count; i++) { w += result[i] == 1; l += result[i] == 2; }
    printf("boop(%d,%d)%s: positions %u, wins %llu, losses %llu, draws %llu; first position %s", N, P, stage ? " final stage" : "", count,
           (unsigned long long)w, (unsigned long long)l, (unsigned long long)(count - w - l),
           result[0] == 1 ? "won by the player to move" : result[0] == 2 ? "lost by the player to move" : "drawn");
    if (result[0]) printf(" in %d plies", length[0]);
    printf("\n");
}

static int name_move(const Move *m, char *out);
static void write_table(const char *path) {
    FILE *f = need(fopen(path, "w"));
    static const char *word[] = {"draw", "win", "loss"};
    char text[80];
    for (u32 i = 0; i < count; i++) {
        Pos p = decode(code[i]);
        show(&p, text);
        fprintf(f, "%s %s %d\n", text, word[result[i]], length[i]);
    }
    if (fclose(f)) exit(1);
}

// A strategy for one player (holder 0: the first, 1: the second): one move for every position that can arise with
// that player to move, a fastest win if there is one, else a move after which the opponent has no forced win. Among
// such moves it takes the one that adds the fewest positions to the playbook, which keeps it small.
static int new_positions(u32 k, const uint8_t *known) {
    static Move after[4096];
    Pos p = decode(code[k]);
    int a, w, n = play(&p, after, &a, &w), c = 0;
    for (int i = 0; i < n; i++) c += !known[index_of(canonical(&after[i].pos), 0)];
    return c;
}
static void name_win(const Pos *p, int m, char *move) {        // a winning placement: legal, with no outcome among the m in buf
    int left[2] = {P - p->my_cats, p->my_cats};
    for (int s = 0; s < S; s++) { left[0] -= p->sq[s] == MY_KITTEN; left[1] -= p->sq[s] == MY_CAT; }
    for (int s = 0; s < S && !*move; s++)
        for (int cat = 1; cat >= 0 && !*move; cat--) {
            int other = p->sq[s] != EMPTY || left[cat] <= 0;
            for (int j = 0; j < m; j++) other |= buf[j].square == s && buf[j].piece == cat;
            if (!other) sprintf(move, "%c:%c%d", cat ? 'X' : 'x', 'a' + s % N, N - s / N);
        }
}
static void write_playbook(const char *path, const char *rules, int holder) {
    int win = result[0] == (holder ? 2 : 1);
    if (!win && result[0]) { printf("that player loses: no playbook\n"); return; }
    FILE *f = need(fopen(path, "w"));
    // positions met with the player to move, and with the opponent: in a draw one can be both
    uint8_t *mine = need(calloc(count, 1)), *yours = need(calloc(count, 1));
    u32 *todo = need(malloc(((size_t)count * 2) * sizeof *todo)), n = 0, rows = 0, total = 0;
    fprintf(f, "# boop playbook\n# board: %dx%d\n# pieces: %d\n# rules: %s\n# player: %s\n", N, N, P, rules, holder ? "second" : "first");
    if (win) fprintf(f, "# claim: win in %d\n", length[0]); else fprintf(f, "# claim: never loses\n");
    fprintf(f, "# x and X are this player's kittens and cats, o and O the opponent's; rows from the top\n"
            "# a move is PIECE:SQUARE, then -SQUARES for the pieces it removes; a1 is the bottom left square\n"
            "# columns are plies left at most (0: no limit), board, cats of x, cats of o, move of x\n");
    // an entry of todo is an index, and whose turn it is in the lowest bit
    todo[n++] = holder; (holder ? yours : mine)[0] = 1;
    for (int d = win ? length[0] : 0; d >= !!win; d--) {     // the longest wins first, so that shared positions are found
        for (u32 at = 0; at < n; at++) {
            u32 entry = todo[at], i = entry >> 1;
            if (win && length[i] != d) continue;
            if (!win) { entry = todo[--n]; i = entry >> 1; at--; }   // a way not to lose: the newest first
            total++;
            Pos p = decode(code[i]);
            int pl, w, m = play(&p, buf, &pl, &w);
            if (entry & 1) {
                for (int j = 0; j < m; j++) { u32 k = index_of(canonical(&buf[j].pos), 0); if (!mine[k]) { mine[k] = 1; todo[n++] = k << 1; } }
                continue;
            }
            char text[80], move[40] = "";
            show(&p, text);
            rows++;
            if (w) name_win(&p, m, move);
            else {
                int best = -1, least = 1 << 30;
                for (int j = 0; j < m && least; j++) {
                    u32 k = index_of(canonical(&buf[j].pos), 0);
                    if (win ? result[k] != 2 || length[k] != d - 1 : result[k] == 1) continue;
                    int c = yours[k] ? 0 : 1 + new_positions(k, mine);
                    if (c < least) { best = j; least = c; }
                }
                u32 k = index_of(canonical(&buf[best].pos), 0);
                if (!yours[k]) { yours[k] = 1; todo[n++] = k << 1 | 1; }
                name_move(&buf[best], move);
            }
            fprintf(f, "%d %s %s\n", d, text, move);
        }
    }
    if (fclose(f)) exit(1);
    printf("playbook: the %s player %s; %u positions with that player to move, %u in all\n", holder ? "second" : "first",
           win ? "wins" : "never loses", rows, total);
}

// Where the first player wins in L plies: moves for the second with which no win comes within L - 1. A row says for
// how many more plies its position must hold; positions that need hold for less than two are left out.
static void write_delay(const char *path, const char *rules) {
    if (result[0] != 1) { printf("the first player does not win: nothing to delay\n"); return; }
    static Move after[4096];
    FILE *f = need(fopen(path, "w"));
    int most = length[0] - 1;
    uint8_t *must = need(calloc(count, 1));                  // plies that a position with the second player to move must hold
    u32 rows = 0;
    fprintf(f, "# boop playbook\n# board: %dx%d\n# pieces: %d\n# rules: %s\n# player: second\n# claim: not beaten within %d plies\n"
            "# x and X are this player's kittens and cats, o and O the opponent's; rows from the top\n"
            "# a move is PIECE:SQUARE, then -SQUARES for the pieces it removes; a1 is the bottom left square\n"
            "# columns are plies still to hold, board, cats of x, cats of o, move of x\n", N, N, P, rules, most);
    Pos p = decode(code[0]);
    int pl, w, m = play(&p, buf, &pl, &w);
    for (int j = 0; j < m; j++) must[index_of(canonical(&buf[j].pos), 0)] = most - 1;
    for (int d = most - 1; d >= 2; d -= 2)                   // the longest first, so that each position is listed once
        for (u32 i = 0; i < count; i++) {
            if (must[i] != d) continue;
            char text[80], move[40] = "";
            p = decode(code[i]);
            show(&p, text);
            m = play(&p, buf, &pl, &w);
            if (w) name_win(&p, m, move);
            else {                                           // of the moves that hold, one that adds the fewest positions
                int best = -1, least = 1 << 30;
                for (int j = 0; j < m && least; j++) {
                    u32 k = index_of(canonical(&buf[j].pos), 0);
                    if (result[k] == 1 && length[k] < d) continue;
                    int a, v, c = 0, n = d > 3 ? play(&buf[j].pos, after, &a, &v) : 0;
                    for (int q = 0; q < n; q++) c += must[index_of(canonical(&after[q].pos), 0)] < d - 2;
                    if (c < least) { best = j; least = c; }
                }
                name_move(&buf[best], move);
                int a, v, n = d > 3 ? play(&buf[best].pos, after, &a, &v) : 0;
                for (int q = 0; q < n; q++) { u32 k = index_of(canonical(&after[q].pos), 0); if (must[k] < d - 2) must[k] = d - 2; }
            }
            fprintf(f, "%d %s %s\n", d, text, move);
            rows++;
        }
    if (fclose(f)) exit(1);
    printf("playbook: the second player is not beaten within %d plies; %u positions with that player to move\n", most, rows);
}

// ---- forced wins within d plies, by plain AND/OR search with a table of results
typedef struct { Code c; uint8_t win, nowin, loss, noloss; } Entry;   // smallest depth proved, largest refuted
static Entry *memo; static u64 memos;
static u64 nodes;
static Move stack[64][2048];
static Code codes[64][2048];
static int score[64][2048], tried[2][36][2];                 // tried: how often a placement has settled a position

static Entry *entry(Code c) {
    Entry *e = &memo[mix(c) & (memos - 1)];
    if (!same(e->c, c)) { e->c = c; e->win = e->loss = 255; e->nowin = e->noloss = 0; }
    return e;
}
// How promising a move looks for the player who made it. This only decides which moves are tried first.
static int promise(const Move *m, int role) {
    const Pos *q = &m->pos;
    int v = 1000 * (q->your_cats - q->my_cats) + tried[role][m->square][m->piece];
    for (int s = 0; s < S; s++) v += q->sq[s] == YOUR_CAT ? 60 : q->sq[s] == MY_CAT ? -60 : 0;
    for (int i = 0; i < nlines; i++) {                       // two in a line with the third square empty
        int c[5] = {0};
        for (int j = 0; j < 3; j++) c[q->sq[line3[i][j]]]++;
        if (c[EMPTY] != 1) continue;
        if (c[YOUR_CAT] + c[YOUR_KITTEN] == 2) v += 40 * (1 + c[YOUR_CAT]);
        if (c[MY_CAT] + c[MY_KITTEN] == 2) v -= 40 * (1 + c[MY_CAT]);
    }
    return v;
}
static void next_best(int ply, int i, int n) {               // brings the most promising of the moves i to n-1 to place i
    int b = i;
    for (int j = i + 1; j < n; j++) if (score[ply][j] > score[ply][b]) b = j;
    if (b == i) return;
    Move m = stack[ply][i]; stack[ply][i] = stack[ply][b]; stack[ply][b] = m;
    Code c = codes[ply][i]; codes[ply][i] = codes[ply][b]; codes[ply][b] = c;
    int v = score[ply][i]; score[ply][i] = score[ply][b]; score[ply][b] = v;
}
static int loses(const Pos *p, Code c, int d, int ply);
static int wins(const Pos *p, Code c, int d, int ply) {      // can the player to move force a win within d plies?
    nodes++;
    if (d < 1) return 0;
    Entry *e = entry(c);
    if (e->win <= d) return 1;
    if (e->nowin >= d) return 0;
    if (wins_now(p)) { e->win = 1; return 1; }
    int found = 0;
    if (d >= 3) {
        int a, w, n = play(p, stack[ply], &a, &w);
        for (int i = 0; i < n && !found; i++) {              // is a reply known to lose already?
            codes[ply][i] = canonical(&stack[ply][i].pos);
            score[ply][i] = promise(&stack[ply][i], 0);
            found = entry(codes[ply][i])->loss <= d - 1;
        }
        for (int i = 0; i < n && !found; i++) {
            next_best(ply, i, n);
            found = loses(&stack[ply][i].pos, codes[ply][i], d - 1, ply + 1);
            if (found) tried[0][stack[ply][i].square][stack[ply][i].piece] += d * d;
        }
    }
    e = entry(c);
    if (found) { if (d < e->win) e->win = d; } else if (d > e->nowin) e->nowin = d;
    return found;
}
static int loses(const Pos *p, Code c, int d, int ply) {     // can the opponent force a win within d plies?
    nodes++;
    if (d < 2) return 0;
    Entry *e = entry(c);
    if (e->loss <= d) return 1;
    if (e->noloss >= d) return 0;
    int a, w, n = play(p, stack[ply], &a, &w), lost = !w && n;
    for (int i = 0; i < n && lost; i++) {
        score[ply][i] = promise(&stack[ply][i], 1);
        if (d < 4) continue;
        codes[ply][i] = canonical(&stack[ply][i].pos);
        lost = entry(codes[ply][i])->nowin < d - 1;          // is a reply known to hold already?
    }
    for (int i = 0; i < n && lost; i++) {
        next_best(ply, i, n);
        lost = d < 4 ? wins_now(&stack[ply][i].pos) : wins(&stack[ply][i].pos, codes[ply][i], d - 1, ply + 1);
        if (!lost) tried[1][stack[ply][i].square][stack[ply][i].piece] += d * d;
    }
    e = entry(c);
    if (lost) { if (d < e->loss) e->loss = d; } else if (d > e->noloss) e->noloss = d;
    return lost;
}

static int name_move(const Move *m, char *out) {             // X:b3-a4,b3,c2: a cat on b3, then a line removed
    char *c = out + sprintf(out, "%c:%c%d", m->piece ? 'X' : 'x', 'a' + m->square % N, N - m->square / N);
    for (int j = 0; j < m->ngone; j++) c += sprintf(c, "%c%c%d", j ? ',' : '-', 'a' + m->gone[j] % N, N - m->gone[j] / N);
    return c - out;
}

// ---- checking a playbook: every row's move is played, every answer must lead to a row
static void bad(const char *what, const Pos *p) {
    char text[80];
    if (p) show(p, text);
    printf("REJECTED: %s%s%s\n", what, p ? ": " : "", p ? text : "");
    exit(1);
}
static long row_of(Code c) {                                 // -1 if the position is not listed
    if (!slots) return -1;
    u64 h = mix(c) & (slots - 1);
    while (slot[h] && !same(code[slot[h] - 1], c)) h = (h + 1) & (slots - 1);
    return (long)slot[h] - 1;
}
#define LONGEST 1000                                         // plies: the most that a row or a claim may say
static void check_playbook(const char *rules, int hold, int delay, int nstart, char **start) {   // delay: plies to hold, 0 for the other modes
    char line[256], board[64], move[64], text[128], number3[3][16], more[2];
    int for_second = 0;                                      // the empty board is then a position of the opponent's
    uint16_t *left = NULL, *best = NULL;                     // plies left at most (to hold at least), by row; by opponent's position
    Code *answer = NULL; u32 rows = 0, rowroom = 0, answers = 0, answerroom = 0;
    while (fgets(line, sizeof line, stdin)) {
        int n1, n2, a, w, m, piece, square, ngone, gone[3];
        long plies;
        Pos p;
        if (!strchr(line, '\n') && !feof(stdin)) bad("a line is too long", NULL);
        if (*line == '#') {
            for_second |= !strncmp(line, "# player: second", 16);
            if (sscanf(line, "# board: %dx%d", &n1, &n2) == 2 && (n1 != N || n2 != N)) bad("it is for another board", NULL);
            if (sscanf(line, "# pieces: %d", &n1) == 1 && n1 != P) bad("it is for another number of pieces", NULL);
            continue;
        }
        if (sscanf(line, "%15s %63s %15s %15s %63s %1s", number3[0], board, number3[1], number3[2], move, more) != 5) bad("a line is no row", NULL);
        sprintf(text, "%s %s %s", board, number3[1], number3[2]);
        if (!whole(number3[0], 0, LONGEST, &plies) || !read_pos(text, &p)) bad("a line is no row", NULL);
        if (!read_move(move, &piece, &square, &ngone, gone)) bad("a move is not written as one", &p);
        if (rows == rowroom) { rowroom = rowroom ? rowroom * 2 : 1 << 20; left = need(realloc(left, rowroom * sizeof *left)); }
        u32 before = count, r = index_of(canonical(&p), 1);
        if (count == before) bad("a position is listed twice", &p);
        left[r] = plies; rows++;
        m = play(&p, buf, &a, &w);
        int found = -1, placed = 0, pool[2] = {P - p.my_cats, p.my_cats};
        for (int s = 0; s < S; s++) { pool[0] -= p.sq[s] == MY_KITTEN; pool[1] -= p.sq[s] == MY_CAT; }
        if (p.sq[square] != EMPTY || pool[piece] <= 0) bad("an illegal placement", &p);
        for (int j = 0; j < m; j++) {
            if (buf[j].square != square || buf[j].piece != piece) continue;
            placed = 1;
            int same_gone = buf[j].ngone == ngone;
            for (int k = 0; k < ngone && same_gone; k++) same_gone = buf[j].gone[k] == gone[k];
            if (same_gone) found = j;
        }
        if (!placed) {                                       // a legal placement without outcomes wins at once
            if (ngone || (!hold && !delay && plies < 1)) bad("a winning move that removes something, or no plies left", &p);
            continue;
        }
        if (found < 0) bad("an illegal move", &p);
        if (answers == answerroom) {
            answerroom = answerroom ? answerroom * 2 : 1 << 20;
            answer = need(realloc(answer, answerroom * sizeof *answer)); best = need(realloc(best, answerroom * sizeof *best));
        }
        answer[answers] = canonical(&buf[found].pos); best[answers++] = plies;
    }
    if (ferror(stdin)) bad("it cannot be read to its end", NULL);
    if (!rows) bad("there is no move in it", NULL);
    size_t room_for = (size_t)answers + nstart + 1;
    answer = need(realloc(answer, room_for * sizeof *answer)); best = need(realloc(best, room_for * sizeof *best));
    if (delay) {
        for (int i = 0; i < nstart; i++) {
            Pos p;
            if (!read_pos(start[i], &p)) bad("a start is no position", NULL);
            p.second = 1;                                    // here the opponent moves first
            answer[answers] = canonical(&p); best[answers++] = delay + 1;
            printf("%s: the player to move cannot win within %d plies\n", start[i], delay);
        }
        nstart = 0;
    } else if (for_second) {
        Pos p;
        memset(&p, 0, sizeof p);
        p.second = 1;                                        // the opponent moves first
        answer[answers] = canonical(&p); best[answers++] = LONGEST + 2;
        nstart = 0;
        printf("after any first move of the first player the second %s\n", hold ? "never loses" : "wins");
    }
    for (int i = 0; i < nstart; i++) {
        Pos p;
        if (!read_pos(start[i], &p)) bad("a start is no position", NULL);
        long r = row_of(canonical(&p));
        if (r < 0) bad("a start is not listed", &p);
        printf(hold ? "%s: the player to move never loses\n" : "%s: the player to move wins within %d plies\n", start[i], left[r]);
    }
    u64 tried = 0, seenroom = 1 << 16; u32 distinct = 0;
    while (seenroom < 2 * (u64)answers) seenroom *= 2;
    u32 *order = need(malloc(((size_t)answers + 1) * sizeof *order)), *seen = need(calloc(seenroom, sizeof *seen));
    for (u32 i = 0; i < answers; i++) {                      // the opponent's positions, each once, with the strictest number of plies
        u64 h = mix(answer[i]) & (seenroom - 1);
        while (seen[h] && !same(answer[seen[h] - 1], answer[i])) h = (h + 1) & (seenroom - 1);
        if (!seen[h]) { seen[h] = i + 1; order[distinct++] = i; }
        else if (delay ? best[i] > best[seen[h] - 1] : best[i] < best[seen[h] - 1]) best[seen[h] - 1] = best[i];
    }
    free(seen);
    for (u32 i = 0; i < distinct; i++) {
        Pos q = decode(answer[order[i]]);
        int a, w, m = play(&q, buf, &a, &w), plies = best[order[i]];
        if (delay && plies < 2) continue;                    // such a row claims nothing
        if (w) bad("the opponent can win", &q);
        if (!m) bad("the opponent has no move", &q);
        for (int j = 0; j < m; j++) {
            tried++;
            if (delay && plies < 4) continue;                // the time to hold is over after this answer and the next move
            long r = row_of(canonical(&buf[j].pos));
            if (r < 0) bad("an answer leads to a position that is not listed", &buf[j].pos);
            if (delay ? left[r] < plies - 2 : !hold && left[r] > plies - 2)
                bad(delay ? "a position holds for too few plies" : "the plies left do not fall by two", &buf[j].pos);
        }
    }
    printf("PROVED under %s, from the starts above: %u positions with that player to move, %u with the opponent, %llu answers tried\n",
           rules, rows, distinct, (unsigned long long)tried);
}

static u64 perft(const Pos *p, int d) {
    int a, w, n = play(p, stack[d], &a, &w);
    if (d == 1) return (u64)n + w;                            // a winning placement ends the game: it counts at the last ply
    u64 t = 0;
    for (int i = 0; i < n; i++) t += perft(&stack[d][i].pos, d - 1);
    return t;
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: see the top of second.c\n"); return 1; }
    N = number(argv[1], 3, 6, "the side of the board"); P = number(argv[2], 3, 8, "the pieces a player");
    const char *mode = argv[3], *rules = argv[4];
    if (!strcmp(rules, "rulebook")) choice[0] = choice[1] = 1;
    else if (!strcmp(rules, "either")) choice[1] = 1;
    else if (!strcmp(rules, "either2")) choice[0] = 1;
    else if (strcmp(rules, "bga")) { fprintf(stderr, "rules: bga, rulebook, either or either2\n"); return 1; }
    setup();
    char line[512], text[80];
    if (!strcmp(mode, "solve") || !strcmp(mode, "stage")) {
        for (int i = 5; i < argc; i += 2)
            if (i + 1 == argc || (strcmp(argv[i], "table") && strcmp(argv[i], "playbook") && strcmp(argv[i], "delay"))) {
                fprintf(stderr, "after the rules come table, playbook or delay, each with a file\n");
                return 1;
            }
        solve(!strcmp(mode, "stage"));
        for (int i = 5; i + 1 < argc; i += 2)
            if (!strcmp(argv[i], "table")) write_table(argv[i + 1]);
            else if (!strcmp(argv[i], "playbook")) write_playbook(argv[i + 1], choice[0] != choice[1] ? "either" : rules, choice[0] > choice[1]);
            else if (!strcmp(argv[i], "delay")) write_delay(argv[i + 1], choice[0] != choice[1] ? "either" : rules);
    } else if (!strcmp(mode, "moves")) {
        static Code next[4096], nextsym[4096];
        while (fgets(line, sizeof line, stdin)) {
            Pos p;
            if (!read_pos(line, &p)) { fprintf(stderr, "bad position: %s", line); return 1; }
            int a, w, n = play(&p, buf, &a, &w), m = 0, k = 0;
            for (int i = 0; i < n; i++) { next[i] = encode(&buf[i].pos, 0); nextsym[i] = canonical(&buf[i].pos); }
            qsort(next, n, sizeof *next, cmp_code); qsort(nextsym, n, sizeof *nextsym, cmp_code);
            for (int i = 0; i < n; i++) { m += !i || !same(next[i], next[i - 1]); k += !i || !same(nextsym[i], nextsym[i - 1]); }
            printf("%d %d %d %d\n", a, w, m, k);              // placements, winning ones, next positions, up to symmetry
        }
    } else if (!strcmp(mode, "search") && argc > 5) {
        int dmax = number(argv[5], 1, 60, "the plies to search");
        memos = (u64)1 << (argc > 6 ? number(argv[6], 10, 32, "the size of the table, as a power of two,") : 22);
        memo = need(malloc(memos * sizeof *memo));
        while (fgets(line, sizeof line, stdin)) {
            Pos p;
            if (!read_pos(line, &p)) { fprintf(stderr, "bad position: %s", line); return 1; }
            for (u64 i = 0; i < memos; i++) memo[i].c.a = memo[i].c.b = ~(u64)0;
            memset(tried, 0, sizeof tried);
            int d = 1, r = 0;
            nodes = 0;
            Code c = canonical(&p);
            for (; d <= dmax && !r; d++) r = d & 1 ? wins(&p, c, d, 0) : loses(&p, c, d, 0) ? 2 : 0;
            show(&p, text);
            printf("%s %s %d %llu", text, r == 1 ? "win" : r == 2 ? "loss" : "open", r ? d - 1 : dmax, (unsigned long long)nodes);
            if (r == 1 && d - 1 >= 3 && d - 1 <= 7) {        // longer lists take too long
                int a, w, n = play(&p, buf, &a, &w);
                char move[40];
                for (int i = 0; i < n; i++)
                    if (loses(&buf[i].pos, canonical(&buf[i].pos), d - 2, 1)) { name_move(&buf[i], move); printf(" %s", move); }
            }
            printf("\n");
            fflush(stdout);
        }
    } else if (!strcmp(mode, "check") && argc > 5) {
        char empty[80]; Pos p;
        memset(&p, 0, sizeof p);
        show(&p, empty);
        char *start[] = {empty};
        int hold = !strcmp(argv[5], "hold");
        long delay = 0;
        if (!hold && strcmp(argv[5], "win") && !whole(argv[5], 1, LONGEST, &delay)) {
            fprintf(stderr, "what to check must be win, hold or a whole number of plies from 1 to %d, not \"%s\"\n", LONGEST, argv[5]);
            return 1;
        }
        check_playbook(rules, hold, (int)delay, argc > 6 ? argc - 6 : 1, argc > 6 ? argv + 6 : start);
    } else if (!strcmp(mode, "perft") && argc > 5) {
        Pos p;
        memset(&p, 0, sizeof p);
        for (int d = 1, most = number(argv[5], 1, 60, "the plies"); d <= most; d++) { printf("%d plies: %llu sequences\n", d, (unsigned long long)perft(&p, d)); fflush(stdout); }
    } else { fprintf(stderr, "usage: see the top of second.c\n"); return 1; }
    return 0;
}
