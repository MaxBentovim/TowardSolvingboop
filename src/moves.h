// moves.h - writes positions and moves of boop.c's engine as the certificates and the benchmark do: BOARD CATS CATS
// with x for the player to move, and PIECE:SQUARE-SQUARES with the squares from which pieces are removed.
static void sqname(int sq, char *b) { sprintf(b, "%c%d", 'a' + sq % N, N - sq / N); }

static u64 own_after_boops(const St *s, int sq, int t) {     // the mover's pieces before anything is removed
    u64 occ = s->mk | s->mc | s->ok | s->oc, cats = s->mc | s->oc, mine = s->mk | s->mc, out = mine | 1ULL << sq;
    for (int d = 0; d < 8; d++) {
        int a = nb1[sq][d], b = nb2[sq][d];
        if (a < 0 || !(occ >> a & 1) || (t == 0 && cats >> a & 1) || (b >= 0 && occ >> b & 1)) continue;
        if (mine >> a & 1) { out &= ~(1ULL << a); if (b >= 0) out |= 1ULL << b; }
    }
    return out;
}

static char *write_position(const St *s, char *c) {          // BOARD CATS CATS, with x for the player to move
    for (int i = 0; i < S; i++) {
        u64 b = 1ULL << i;
        if (i && i % N == 0) *c++ = '/';
        *c++ = s->mk & b ? 'x' : s->mc & b ? 'X' : s->ok & b ? 'o' : s->oc & b ? 'O' : '.';
    }
    return c + sprintf(c, " %d %d", s->mC, s->oC);
}

static void write_move(const St *s, const Succ *x, char *c) {   // PIECE:SQUARE-SQUARES as in certificates/
    char q[8];
    sqname(x->sq, q);
    c += sprintf(c, "%c:%s", x->type ? 'X' : 'x', q);
    u64 gone = own_after_boops(s, x->sq, x->type) & ~x->opp;
    for (int sq = 0, k = 0; sq < S; sq++) if (gone >> sq & 1) { sqname(sq, q); c += sprintf(c, "%c%s", k++ ? ',' : '-', q); }
}

static void winning_move(const St *s, const Succ *out, int n, char *move) {   // a legal placement with no outcome wins at once
    u64 occ = s->mk | s->mc | s->ok | s->oc;
    int pool[2] = {P - s->mC - __builtin_popcountll(s->mk), s->mC - __builtin_popcountll(s->mc)};
    char q[8];
    for (int sq = 0; sq < S && !*move; sq++)
        for (int t = 1; t >= 0 && !*move; t--) {
            int other = (occ >> sq & 1) || pool[t] <= 0;
            for (int j = 0; j < n; j++) other |= out[j].sq == sq && out[j].type == t;
            if (!other) { sqname(sq, q); sprintf(move, "%c:%s", t ? 'X' : 'x', q); }
        }
}
