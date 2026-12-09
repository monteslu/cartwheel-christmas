/* train (Tinsel Tracks): the rules (sim.h). Pure C, no engine: the game, the tests and the computer kids share it. */
#include "sim.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int sim_control_bad_pairs;
const int8_t PAIR_SIDES[PAIRS][2] = { { SIDE_E, SIDE_W }, { SIDE_S, SIDE_N }, { SIDE_E, SIDE_N }, { SIDE_N, SIDE_W }, { SIDE_W, SIDE_S }, { SIDE_S, SIDE_E } };
const int8_t SIDE_DC[4] = { 1, 0, -1, 0 }, SIDE_DR[4] = { 0, 1, 0, -1 };

#define ACC 0.9f   /* m/s^2 pulling away */
#define DEC 1.3f   /* m/s^2 braking */
#define DWELL 1.6f /* seconds at a station */
#define OUT_WAIT 15.0f
#define ON_TIME 8.0f

static bool in_board(const sim_level *L, int c, int r) { return c >= 0 && c < L->w && r >= 0 && r < ROWS; }
static int other_side(int p, int s) {
  if (sim_control_bad_pairs && p == P_SE) return s == SIDE_S ? SIDE_W : SIDE_S; /* (the rules test's control) */
  return PAIR_SIDES[p][0] == s ? PAIR_SIDES[p][1] : PAIR_SIDES[p][1] == s ? PAIR_SIDES[p][0] : -1;
}
static bool pair_has(int p, int s) { return other_side(p, s) >= 0; }

bool sim_is_switch(const sim_tile *t) { return t->mask && (t->mask & (t->mask - 1)); }
int sim_pair_of_state(const sim_tile *t) {
  int first = -1, second = -1;
  for (int p = 0; p < PAIRS; p++)
    if (t->mask & (1 << p)) { if (first < 0) first = p; else second = p; }
  return second >= 0 && t->state ? second : first;
}

int sim_route(const sim_level *L, int c, int r, int in) {
  if (!in_board(L, c, r)) return -1;
  const sim_tile *t = &L->t[r][c];
  if (!t->mask) return -1;
  int n = 0, ps[2] = { -1, -1 };
  for (int p = 0; p < PAIRS; p++)
    if ((t->mask & (1 << p)) && pair_has(p, in) && n < 2) ps[n++] = p;
  if (n == 0) return -1;
  if (n == 1) return ps[0];
  return sim_pair_of_state(t); /* from the shared side: the way the switch is set */
}

/* the terrain allows this pair */
static bool terrain_allows(int terrain, int p) {
  switch (terrain) {
    case T_SNOW: case T_BUNDLE: return true;
    case T_RIVER: case T_MOUNT: case T_STATION: return p == P_EW;
    default: return false;
  }
}
static bool buildable(int terrain) { return terrain == T_SNOW || terrain == T_BUNDLE || terrain == T_RIVER || terrain == T_MOUNT || terrain == T_STATION; }

/* ── geometry ── */
float sim_seg_len(const sim_seg *s) { return (s->in + 2) % 4 == s->out ? TILE : TILE * 0.25f * 3.14159265f; }
static void side_mid(int c, int r, int s, float *x, float *z) {
  *x = ((float)c + 0.5f + 0.5f * (float)SIDE_DC[s]) * TILE, *z = ((float)r + 0.5f + 0.5f * (float)SIDE_DR[s]) * TILE;
}
void sim_seg_point(const sim_seg *s, float d, float *x, float *z, float *heading) {
  float len = sim_seg_len(s), f = len > 0 ? d / len : 0;
  float x0, z0, x1, z1;
  side_mid(s->c, s->r, s->in, &x0, &z0), side_mid(s->c, s->r, s->out, &x1, &z1);
  if ((s->in + 2) % 4 == s->out) {
    *x = x0 + (x1 - x0) * f, *z = z0 + (z1 - z0) * f;
    *heading = atan2f((float)SIDE_DR[s->out], (float)SIDE_DC[s->out]);
    return;
  }
  /* a quarter bend round the corner between the two sides */
  float cx = ((float)s->c + 0.5f + 0.5f * (float)(SIDE_DC[s->in] + SIDE_DC[s->out])) * TILE;
  float cz = ((float)s->r + 0.5f + 0.5f * (float)(SIDE_DR[s->in] + SIDE_DR[s->out])) * TILE;
  float a0 = atan2f(z0 - cz, x0 - cx), a1 = atan2f(z1 - cz, x1 - cx), da = a1 - a0;
  while (da > 3.14159265f) da -= 6.2831853f;
  while (da < -3.14159265f) da += 6.2831853f;
  float a = a0 + da * f, R = TILE * 0.5f;
  *x = cx + cosf(a) * R, *z = cz + sinf(a) * R;
  float tx = -sinf(a) * (da > 0 ? 1 : -1), tz = cosf(a) * (da > 0 ? 1 : -1);
  *heading = atan2f(tz, tx);
}

void sim_train_point(const sim_game *G, float back, float *x, float *z, float *heading) {
  float d = G->u - back;
  int i = 0;
  while (d < 0 && i + 1 < G->nseg) i++, d += sim_seg_len(&G->seg[i]);
  if (d < 0) d = 0;
  sim_seg_point(&G->seg[i], d, x, z, heading);
}

/* the stretch after s: the next tile and how the train runs through it; false where the track ends */
static bool next_seg(const sim_level *L, const sim_seg *s, sim_seg *n) {
  int c = s->c + SIDE_DC[s->out], r = s->r + SIDE_DR[s->out], in = (s->out + 2) % 4;
  int p = sim_route(L, c, r, in);
  if (p < 0) return false;
  n->c = (int8_t)c, n->r = (int8_t)r, n->in = (int8_t)in, n->out = (int8_t)other_side(p, in);
  return true;
}

bool sim_frontier(const sim_game *G, int *c, int *r, int *in) {
  sim_seg s = G->seg[0], n;
  for (int k = 0; k < MAXW * ROWS; k++) {
    if (!next_seg(&G->L, &s, &n)) {
      *c = s.c + SIDE_DC[s.out], *r = s.r + SIDE_DR[s.out], *in = (s.out + 2) % 4;
      return in_board(&G->L, *c, *r);
    }
    s = n;
  }
  return false; /* (a loop: no end) */
}

/* how far the train may run before it must stand: the end of the track, a station with a wagon, the goal */
static float room_ahead(const sim_game *G) {
  const sim_level *L = &G->L;
  sim_seg s = G->seg[0];
  float len = sim_seg_len(&s), room = 0;
  /* the stop on this stretch itself (its centre), if the train has not reached it yet */
  const sim_tile *t = in_board(L, s.c, s.r) ? &L->t[s.r][s.c] : NULL;
  if (t && ((t->terrain == T_STATION && t->wagon >= 0) || t->terrain == T_GOAL) && G->u < len * 0.5f) return len * 0.5f - G->u;
  room = len - G->u;
  for (int k = 0; k < 6 && room < 30; k++) {
    sim_seg n;
    if (!next_seg(L, &s, &n)) return room;
    const sim_tile *nt = &L->t[n.r][n.c];
    float nl = sim_seg_len(&n);
    if ((nt->terrain == T_STATION && nt->wagon >= 0) || nt->terrain == T_GOAL) return room + nl * 0.5f;
    room += nl, s = n;
  }
  return room;
}

/* ── the planner: the fewest pieces from the end of the track through every station it can reach to the goal ── */
#define NST (ROWS * MAXW * 4)
static int st_id(int c, int r, int in) { return (r * MAXW + c) * 4 + in; }
typedef struct { float cost; int prev; int8_t pair; } pnode;

static int8_t sbit[ROWS][MAXW];
static void station_bits(const sim_level *L) {
  int k = 0;
  for (int rr = 0; rr < ROWS; rr++)
    for (int cc = 0; cc < MAXW; cc++) sbit[rr][cc] = cc < L->w && L->t[rr][cc].terrain == T_STATION && L->t[rr][cc].wagon >= 0 ? (int8_t)k++ : -1;
}
static int station_bit(const sim_level *L, int c, int r) { (void)L; return sbit[r][c]; }

/* Dijkstra over (tile, side in, stations reached); returns the cost to the goal (or -1) and fills G->plan */
typedef struct { float cost; int id; } hitem;
static hitem heap[NST * 8 * 4];
static int nheap;
static void hpush(float cost, int id) {
  int i = nheap++;
  heap[i] = (hitem){ cost, id };
  while (i > 0 && heap[(i - 1) / 2].cost > heap[i].cost) { hitem t = heap[i]; heap[i] = heap[(i - 1) / 2], heap[(i - 1) / 2] = t, i = (i - 1) / 2; }
}
static hitem hpop(void) {
  hitem top = heap[0];
  heap[0] = heap[--nheap];
  int i = 0;
  for (;;) {
    int l = i * 2 + 1, r = l + 1, m = i;
    if (l < nheap && heap[l].cost < heap[m].cost) m = l;
    if (r < nheap && heap[r].cost < heap[m].cost) m = r;
    if (m == i) break;
    hitem t = heap[i]; heap[i] = heap[m], heap[m] = t, i = m;
  }
  return top;
}
static float plan_from(sim_game *G, int c0, int r0, int in0) {
  const sim_level *L = &G->L;
  int nstat = 0;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < L->w; c++) nstat += L->t[r][c].terrain == T_STATION && L->t[r][c].wagon >= 0;
  if (nstat > 3) nstat = 3;
  station_bits(L);
  int masks = 1 << nstat, N = NST * masks;
  static pnode P[NST * 8];
  static uint8_t done[NST * 8];
  for (int i = 0; i < N; i++) P[i].cost = 1e9f, P[i].prev = -1, P[i].pair = -1, done[i] = 0;
  G->plan_n = 0;
  if (!in_board(L, c0, r0)) return -1;
  int s0 = st_id(c0, r0, in0) * masks;
  P[s0].cost = 0;
  nheap = 0;
  hpush(0, s0);
  float best = -1;
  int best_i = -1, best_bits = -1, best_pair = -1;
  while (nheap > 0) {
    hitem h = hpop();
    int u = h.id;
    if (done[u] || h.cost > P[u].cost) continue;
    done[u] = 1;
    float uc = P[u].cost;
    int mask = u % masks, sid = u / masks, in = sid % 4, cell = sid / 4, c = cell % MAXW, r = cell / MAXW;
    const sim_tile *t = &L->t[r][c];
    int pairs[PAIRS], np = 0;
    if (t->mask) {
      int p = sim_route(L, c, r, in);
      if (p >= 0) pairs[np++] = p;
    } else if (buildable(t->terrain)) {
      for (int p = 0; p < PAIRS; p++)
        if (pair_has(p, in) && terrain_allows(t->terrain, p)) pairs[np++] = p;
    }
    for (int k = 0; k < np; k++) {
      int p = pairs[k], out = other_side(p, in);
      float step = t->mask ? 0.0f : t->terrain == T_BUNDLE && !t->taken ? 0.4f : 1.0f;
      if (!t->mask && (p != P_EW && p != P_NS)) step += 0.05f; /* a bend costs a hair more: straight lines read better */
      int m2 = mask, sb = station_bit(L, c, r);
      if (sb >= 0 && sb < nstat) m2 |= 1 << sb;
      if (t->terrain == T_GOAL) { /* the goal reached through its laid track */
        int bits = __builtin_popcount((unsigned)m2);
        if (bits > best_bits || (bits == best_bits && uc + step < best)) best_bits = bits, best = uc + step, best_i = u, best_pair = p;
        continue;
      }
      int nc = c + SIDE_DC[out], nr = r + SIDE_DR[out];
      if (!in_board(L, nc, nr)) continue;
      int v = st_id(nc, nr, (out + 2) % 4) * masks + m2;
      if (uc + step < P[v].cost) { P[v].cost = uc + step, P[v].prev = u, P[v].pair = (int8_t)p; hpush(P[v].cost, v); }
    }
  }
  if (best_i < 0) return -1;
  /* back from the goal: a state's .pair is the pair laid on the tile of the state before it */
  static int chain[NST * 8], pair_at[NST * 8];
  int n = 0, cur = best_i, pr = best_pair;
  while (cur >= 0 && n < NST * 8) {
    chain[n] = cur, pair_at[n] = pr, n++;
    pr = P[cur].pair;
    cur = P[cur].prev;
  }
  for (int k = n - 1; k >= 0; k--) {
    int sid = chain[k] / masks, cell = sid / 4, c = cell % MAXW, r = cell / MAXW;
    if (L->t[r][c].mask) continue;
    G->plan[G->plan_n].c = (int8_t)c, G->plan[G->plan_n].r = (int8_t)r, G->plan[G->plan_n].pair = (int8_t)pair_at[k];
    G->plan_n++;
  }
  return best;
}

/* the switches ahead: a branch toward a waiting wagon that the switch is not set for (its tile, else -1) */
static bool branch_has_wagon(const sim_level *L, sim_seg s) {
  for (int k = 0; k < 12; k++) {
    const sim_tile *t = &L->t[s.r][s.c];
    if (t->terrain == T_STATION && t->wagon >= 0) return true;
    sim_seg n;
    if (!next_seg(L, &s, &n)) return false;
    s = n;
  }
  return false;
}
static bool switch_to_flip(const sim_game *G, int *fc, int *fr) {
  const sim_level *L = &G->L;
  sim_seg s = G->seg[0];
  for (int k = 0; k < 40; k++) {
    int c = s.c + SIDE_DC[s.out], r = s.r + SIDE_DR[s.out], in = (s.out + 2) % 4;
    if (!in_board(L, c, r)) return false;
    const sim_tile *t = &L->t[r][c];
    if (!t->mask) return false;
    if (sim_is_switch(t)) {
      int n = 0, ps[2];
      for (int p = 0; p < PAIRS; p++)
        if ((t->mask & (1 << p)) && pair_has(p, in) && n < 2) ps[n++] = p;
      if (n == 2) {
        int cur = sim_pair_of_state(t), alt = ps[0] == cur ? ps[1] : ps[0];
        sim_seg a = { (int8_t)c, (int8_t)r, (int8_t)in, (int8_t)other_side(alt, in) }, b = { (int8_t)c, (int8_t)r, (int8_t)in, (int8_t)other_side(cur, in) };
        sim_seg an, bn;
        bool alt_w = next_seg(L, &a, &an) && branch_has_wagon(L, an), cur_w = next_seg(L, &b, &bn) && branch_has_wagon(L, bn);
        if (alt_w && !cur_w && !t->passed) { *fc = c, *fr = r; return true; }
      }
    }
    sim_seg n;
    if (!next_seg(L, &s, &n)) return false;
    s = n;
  }
  return false;
}

void sim_replan(sim_game *G) {
  G->cue_c = G->cue_r = -1, G->cue_pair = -1;
  int fc, fr;
  if (switch_to_flip(G, &fc, &fr)) { G->cue_c = fc, G->cue_r = fr, G->cue_pair = -1; G->plan_n = 0; return; }
  int c, r, in;
  if (!sim_frontier(G, &c, &r, &in)) { G->plan_n = 0; return; }
  const sim_tile *t = &G->L.t[r][c];
  if (t->mask && !t->fixed) { G->cue_c = c, G->cue_r = r, G->cue_pair = -2; G->plan_n = 0; return; } /* a piece in the way: take it back */
  if (plan_from(G, c, r, in) < 0) { G->plan_n = 0; return; }
  if (G->plan_n > 0) G->cue_c = G->plan[0].c, G->cue_r = G->plan[0].r, G->cue_pair = G->plan[0].pair;
}

/* ── building ── */
static bool open_end_into(const sim_level *L, int c, int r, int s) {
  int nc = c + SIDE_DC[s], nr = r + SIDE_DR[s];
  if (!in_board(L, nc, nr)) return false;
  const sim_tile *t = &L->t[nr][nc];
  if (!t->mask) return false;
  int back = (s + 2) % 4;
  for (int p = 0; p < PAIRS; p++)
    if ((t->mask & (1 << p)) && pair_has(p, back)) return true;
  return false;
}

bool sim_can_build(const sim_game *G, int c, int r) {
  if (!in_board(&G->L, c, r)) return false;
  const sim_tile *t = &G->L.t[r][c];
  return !t->mask && buildable(t->terrain);
}

int sim_shapes(const sim_game *G, int c, int r, int out[PAIRS]) {
  if (!sim_can_build(G, c, r)) return 0;
  const sim_level *L = &G->L;
  int terrain = L->t[r][c].terrain;
  int score[PAIRS], n = 0;
  bool open[4], any = false;
  for (int s = 0; s < 4; s++) open[s] = open_end_into(L, c, r, s), any |= open[s];
  for (int p = 0; p < PAIRS; p++) {
    if (!terrain_allows(terrain, p)) continue;
    int a = PAIR_SIDES[p][0], b = PAIR_SIDES[p][1];
    int ends = open[a] + open[b];
    if (any && !ends) continue; /* next to the track: only what joins it */
    /* both ends must lead somewhere on the board (the north and south edges are a wall) */
    bool ok = true;
    for (int k = 0; k < 2; k++) {
      int s = PAIR_SIDES[p][k], nr = r + SIDE_DR[s];
      if (nr < 0 || nr >= ROWS) ok = false;
    }
    if (!ok) continue;
    int sc = ends * 100 + (p == P_EW ? 5 : p == P_NS ? 3 : 0);
    if (c == G->cue_c && r == G->cue_r && p == G->cue_pair) sc += 1000;
    out[n] = p, score[n] = sc, n++;
  }
  /* best first (a stable sort: the pair order breaks ties) */
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && score[j] > score[j - 1]; j--) {
      int t = score[j]; score[j] = score[j - 1], score[j - 1] = t;
      t = out[j]; out[j] = out[j - 1], out[j - 1] = t;
    }
  return n;
}

bool sim_can_take(const sim_game *G, int c, int r) {
  if (!in_board(&G->L, c, r)) return false;
  const sim_tile *t = &G->L.t[r][c];
  if (!t->mask || t->fixed || t->passed) return false;
  /* not the tile the engine is about to run onto */
  sim_seg n;
  if (G->state == RS_RUN && next_seg(&G->L, &G->seg[0], &n) && n.c == c && n.r == r && sim_seg_len(&G->seg[0]) - G->u < 3.0f) return false;
  return true;
}

static void hash_in(sim_game *G, uint32_t v) { G->hash = (G->hash ^ v) * 16777619u; }

void sim_game_init(sim_game *G, int level, int seats, int cpu_level, uint32_t seed) {
  memset(G, 0, sizeof *G);
  G->level = level;
  sim_level_build(&G->L, level);
  G->seats = seats < 1 ? 1 : seats > SEATS ? SEATS : seats;
  G->cpu_level = cpu_level;
  for (int i = 0; i < SEATS; i++) {
    G->cpu_seat[i] = i >= G->seats && cpu_level > 0;
    G->s[i].c = 2 + i, G->s[i].r = G->L.start_r + (i % 2 ? 1 : -1) * (1 + i / 2);
    if (G->s[i].r < 0) G->s[i].r = 0;
    if (G->s[i].r >= ROWS) G->s[i].r = ROWS - 1;
    G->s[i].cpu_t = (int)(seed % 37u) + i * 23;
  }
  /* the train on the laid start: the engine at the middle of column 0, the rest behind it off the board's west edge */
  G->nseg = SEG_HIST;
  for (int k = 0; k < SEG_HIST; k++) G->seg[k] = (sim_seg){ (int8_t)(-k), (int8_t)G->L.start_r, SIDE_W, SIDE_E };
  G->u = TILE * 0.5f;
  G->L.t[G->L.start_r][0].passed = 1;
  G->state = RS_LOOK;
  G->hash = 2166136261u ^ seed;
  sim_replan(G);
  /* the supply: the fewest pieces to the goal through every station, and the level's spare */
  int c, r, in;
  float need = 0;
  if (sim_frontier(G, &c, &r, &in)) {
    sim_game *tmp = malloc(sizeof *tmp);
    if (tmp) {
      *tmp = *G;
      for (int rr = 0; rr < ROWS; rr++)
        for (int cc = 0; cc < tmp->L.w; cc++)
          if (tmp->L.t[rr][cc].terrain == T_BUNDLE) tmp->L.t[rr][cc].terrain = T_SNOW; /* (count every piece: the crates are a bonus) */
      need = plan_from(tmp, c, r, in);
      free(tmp);
    }
  }
  G->supply = G->supply_start = (int)ceilf(need < 0 ? 10 : need) + G->L.slack;
  if (G->no_supply_test) G->supply = 0;
}

static void seat_tick(sim_game *G, int i, const sim_input *in) {
  sim_seat *s = &G->s[i];
  s->ev = 0;
  int lo = G->view_c, hi = G->view_c + VIEW_COLS - 1;
  if (hi >= G->L.w) hi = G->L.w - 1;
  if (in->to_end) {
    int c, r, e;
    if (G->cue_c >= 0) s->c = G->cue_c, s->r = G->cue_r;
    else if (sim_frontier(G, &c, &r, &e)) s->c = c, s->r = r;
    s->shape = 0;
  }
  if (in->dc || in->dr) {
    s->c += in->dc, s->r += in->dr;
    s->shape = 0, s->move_t = 0;
  } else s->move_t++;
  if (s->c < lo) s->c = lo;
  if (s->c > hi) s->c = hi;
  if (s->r < 0) s->r = 0;
  if (s->r >= ROWS) s->r = ROWS - 1;
  sim_tile *t = &G->L.t[s->r][s->c];
  if (in->next_shape) {
    int sh[PAIRS], n = sim_shapes(G, s->c, s->r, sh);
    if (n > 1) s->shape = (s->shape + 1) % n;
  }
  if (in->build) {
    if (t->mask && sim_is_switch(t)) {
      /* a switch: flip it, unless the train is on it */
      bool on = false;
      for (int k = 0; k < 6 && k < G->nseg; k++) on |= G->seg[k].c == s->c && G->seg[k].r == s->r;
      if (t->placed_tick == G->ticks) on = true; /* (one flip a tick, whoever presses) */
      if (!on) t->state ^= 1, t->placed_tick = G->ticks, s->ev |= EV_SWITCH, s->switches++;
      else s->ev |= EV_CANT;
    } else {
      int sh[PAIRS], n = sim_shapes(G, s->c, s->r, sh);
      if (n == 0 || G->supply <= 0) s->ev |= EV_CANT;
      else {
        int p = sh[s->shape % n];
        for (int k = 0; k < n; k++)
          if (in->pair >= 0 && sh[k] == in->pair) p = in->pair; /* (a computer kid names the shape it means) */
        t->mask = (uint8_t)(1 << p), t->owner = (int8_t)i, t->placed_tick = G->ticks, t->state = 0;
        G->supply--;
        s->placed++, s->ev |= EV_PLACE;
        if (t->terrain == T_RIVER) s->bridges++;
        if (t->terrain == T_MOUNT) s->tunnels++;
        if (t->terrain == T_BUNDLE && !t->taken) t->taken = 1, G->supply += BUNDLE_PIECES, s->ev |= EV_BUNDLE, s->bundles++;
        s->shape = 0;
      }
    }
  } else if (in->take) {
    if (sim_can_take(G, s->c, s->r)) {
      t->mask = 0, t->owner = -1;
      G->supply++;
      s->placed--, s->ev |= EV_TAKE;
      if (t->terrain == T_RIVER) s->bridges--;
      if (t->terrain == T_MOUNT) s->tunnels--;
    } else s->ev |= EV_CANT;
  }
  if (in->whistle && !s->whistle_held) s->ev |= EV_WHISTLE;
  s->whistle_held = in->whistle;
}

static void train_tick(sim_game *G) {
  sim_level *L = &G->L;
  G->tev = 0;
  if (G->state != RS_RUN) return;
  G->run_t += TICK;
  if (G->dwell > 0) {
    G->dwell -= TICK;
    G->v = 0;
    return;
  }
  float vmax = L->speed * TILE * (G->hurry ? 1.35f : 1.0f);
  float room = room_ahead(G);
  float vt = sqrtf(2 * DEC * fmaxf(0, room - 0.05f));
  if (vt > vmax) vt = vmax;
  if (G->v < vt) G->v = fminf(vt, G->v + ACC * TICK);
  else G->v = vt; /* (braking follows the room left exactly) */
  if (room < 0.06f) G->v = 0;
  bool was = G->stopped;
  G->stopped = G->v < 0.02f;
  /* standing at the end of the track (not at a station, not won) */
  if (G->stopped) {
    G->wait_t += TICK;
    G->stuck_t += TICK;
    if (!was) G->tev |= TE_STOP;
    /* out of track, or a dead end no track can lead on from */
    if ((G->supply <= 0 && G->stuck_t > OUT_WAIT) || (G->cue_c < 0 && G->stuck_t > 6.0f)) { G->state = RS_OUT; G->tev |= TE_OUT; return; }
  } else {
    if (was) G->tev |= TE_GO;
    G->stuck_t = 0;
  }
  float before = G->u;
  G->u += G->v * TICK;
  float len = sim_seg_len(&G->seg[0]);
  /* the stop at this tile's centre: a station's wagon, the goal */
  sim_tile *t = &L->t[G->seg[0].r][G->seg[0].c];
  if (G->seg[0].c >= 0 && before < len * 0.5f && G->u >= len * 0.5f - 0.08f) {
    if (t->terrain == T_STATION && t->wagon >= 0) {
      G->u = len * 0.5f, G->v = 0;
      if (G->wagons < MAX_WAGONS) G->wagon_kind[G->wagons++] = t->wagon;
      t->wagon = -1;
      G->supply += STATION_PIECES;
      G->dwell = DWELL;
      G->tev |= TE_COUPLE | TE_STATION;
      return;
    }
    if (t->terrain == T_GOAL) {
      G->u = len * 0.5f, G->v = 0;
      G->state = RS_WON;
      G->tev |= TE_ARRIVE;
      G->stars = 1 + (G->wagons >= L->wagons_total) + (G->wait_t < ON_TIME);
      return;
    }
  }
  while (G->u >= len) {
    sim_seg n;
    if (!next_seg(L, &G->seg[0], &n)) { G->u = len, G->v = 0; break; }
    G->u -= len;
    memmove(&G->seg[1], &G->seg[0], sizeof(sim_seg) * (SEG_HIST - 1));
    G->seg[0] = n;
    len = sim_seg_len(&n);
    sim_tile *nt = &L->t[n.r][n.c];
    nt->passed = 1;
    if (nt->owner >= 0) G->s[nt->owner].used++;
    G->tev |= TE_TILE;
    if (nt->terrain == T_RIVER) G->tev |= TE_BRIDGE;
    if (nt->terrain == T_MOUNT && L->t[G->seg[1].r][G->seg[1].c].terrain != T_MOUNT) G->tev |= TE_TUNNEL;
  }
}

void sim_game_tick(sim_game *G, const sim_input in[SEATS]) {
  G->ticks++;
  if (G->state == RS_WON || G->state == RS_OUT) return;
  if (G->state == RS_LOOK && ++G->look_t >= 240) G->state = RS_RUN;
  /* the camera's columns: the engine a quarter in from the left */
  float hx, hz, hh;
  sim_train_point(G, 0, &hx, &hz, &hh);
  int vc = (int)floorf(hx / TILE) - 3;
  if (vc > G->L.w - VIEW_COLS) vc = G->L.w - VIEW_COLS;
  if (vc < 0) vc = 0;
  G->view_c = vc;
  G->hurry = false;
  for (int i = 0; i < SEATS; i++) {
    seat_tick(G, i, &in[i]);
    G->hurry |= in[i].whistle;
  }
  /* (a whistle held: the pad's "whistle" is pressed as long as it is held; in[].whistle is a held flag) */
  train_tick(G);
  sim_replan(G);
  hash_in(G, (uint32_t)G->ticks);
  hash_in(G, (uint32_t)(G->u * 1000));
  hash_in(G, (uint32_t)G->supply);
  hash_in(G, (uint32_t)(G->seg[0].c * 8 + G->seg[0].r));
  for (int i = 0; i < SEATS; i++) hash_in(G, (uint32_t)(G->s[i].c * 16 + G->s[i].r) ^ G->s[i].ev);
}

/* ── computer kids ── */
static void walk_to(const sim_seat *s, int c, int r, sim_input *in) {
  if (s->c != c) in->dc = c > s->c ? 1 : -1;
  else if (s->r != r) in->dr = r > s->r ? 1 : -1;
}

void sim_cpu_input(sim_game *G, int i, sim_input *in, int level) {
  memset(in, 0, sizeof *in);
  in->pair = -1;
  sim_seat *s = &G->s[i];
  if (G->state == RS_WON || G->state == RS_OUT) return;
  int pace = level >= 2 ? 40 : 220, reach = level >= 2 ? 6 : 1;
  /* a gentle kid helps when the train is near the end of the track: a person lays the way */
  if (level < 2) {
    int fc, fr, fin;
    float hx, hz, hh;
    sim_train_point(G, 0, &hx, &hz, &hh);
    if (sim_frontier(G, &fc, &fr, &fin)) {
      float d = fabsf(((float)fc + 0.5f) * TILE - hx) + fabsf(((float)fr + 0.5f) * TILE - hz);
      if (d > TILE * 2.2f && G->state == RS_RUN) return;
    }
  }
  if (s->cpu_t > 0) { s->cpu_t--; }
  if (level < 2) { /* a gentle kid: only the first computer kid helps, and slowly */
    int first = -1;
    for (int j = 0; j < SEATS && first < 0; j++) if (G->cpu_seat[j]) first = j;
    if (first != i) return;
  }
  /* which job: the k-th step of the plan, k this kid's turn among the computer kids (so two never chase one tile) */
  int order = 0;
  for (int j = 0; j < i; j++) order += G->cpu_seat[j] || j >= G->seats;
  int tc = -1, tr = -1, tp = -1;
  if (G->cue_pair == -1 && G->cue_c >= 0) { /* a switch to flip: the first computer kid's job */
    if (order != 0) return;
    tc = G->cue_c, tr = G->cue_r;
  }
  else if (G->cue_pair == -2) { tc = G->cue_c, tr = G->cue_r, tp = -2; }
  else if (G->plan_n > 0) {
    int k = order % (reach < G->plan_n ? reach : G->plan_n);
    tc = G->plan[k].c, tr = G->plan[k].r, tp = G->plan[k].pair;
    if (tc < G->view_c || tc >= G->view_c + VIEW_COLS) tc = G->plan[0].c, tr = G->plan[0].r, tp = G->plan[0].pair;
  }
  if (tc < 0) return;
  if ((G->ticks + i * 3) % 6 == 0 && (s->c != tc || s->r != tr)) { walk_to(s, tc, tr, in); return; }
  if (s->c != tc || s->r != tr || s->cpu_t > 0) return;
  s->cpu_t = pace;
  if (tp == -2) { in->take = true; return; }
  if (tp < 0) { in->build = true; return; } /* (the switch) */
  int sh[PAIRS], n = sim_shapes(G, s->c, s->r, sh);
  for (int k = 0; k < n; k++)
    if (sh[k] == tp) { s->shape = k; in->build = true; in->pair = tp; return; }
}

/* the newcomer: sees the glowing tile (the cue) only; reacts a third of a second late, sometimes steps past it */
void sim_newcomer_input(sim_game *G, int i, sim_input *in, int bad, uint32_t *rng) {
  memset(in, 0, sizeof *in);
  in->pair = -1;
  sim_seat *s = &G->s[i];
  static int seen_c = -1, seen_r = -1, seen_t;
  if (G->cue_c != seen_c || G->cue_r != seen_r) seen_c = G->cue_c, seen_r = G->cue_r, seen_t = 20;
  if (seen_t > 0) { seen_t--; return; }
  if (seen_c < 0 || G->ticks % 9) return;
  *rng = *rng * 1664525u + 1013904223u;
  int roll = (int)((*rng >> 16) % 10);
  if (bad) { /* the control: walks away from the glow, presses build anywhere */
    in->dc = s->c > seen_c ? 1 : -1;
    in->dr = roll < 3 ? 1 : 0;
    in->build = roll == 5;
    return;
  }
  if (s->c != seen_c || s->r != seen_r) {
    walk_to(s, seen_c, seen_r, in);
    if (roll == 0) in->dc = in->dc ? in->dc : 1, in->dr = 0; /* a little wrong */
    return;
  }
  if (roll < 7) in->build = true; /* (presses most of the time it is there) */
}
