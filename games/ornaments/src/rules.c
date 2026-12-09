/* Twinkle Tree's rules (rules.h). Integers only, so every host plays the same night. */
#include "rules.h"

#include <string.h>

static const int8_t ROW_LO[ORN_ROWS] = { 2, 2, 1, 1, 0, 0, 0 };

bool orn_valid(int r, int c) { return r >= 0 && r < ORN_ROWS && c >= ROW_LO[r] && c <= ORN_COLS - 1 - ROW_LO[r]; }
int orn_col_top(int c) {
  for (int r = 0; r < ORN_ROWS; r++)
    if (orn_valid(r, c)) return r;
  return ORN_ROWS;
}
int orn_landing(const orn_tree *t, int c) {
  if (c < 0 || c >= ORN_COLS) return -1;
  int top = orn_col_top(c);
  for (int r = ORN_ROWS - 1; r >= top; r--)
    if (!t->cell[r][c]) return r;
  return -1;
}
int orn_night_kinds(int night) { return night <= 0 ? 4 : 5; }
int orn_night_target(int night) { return night <= 0 ? 8 : night == 1 ? 10 : 12; }

static uint32_t xs(uint32_t *s) {
  uint32_t x = *s ? *s : 0x9e3779b9u;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return *s = x;
}

static uint8_t new_kind(orn_tree *t) {
  uint32_t r = xs(&t->rng);
  if (++t->since_wild >= 11 && (r >> 8) % 3 == 0) {
    t->since_wild = 0;
    return ORN_WILD;
  }
  return (uint8_t)(1 + (r >> 16) % (uint32_t)t->kinds);
}

void orn_tree_init(orn_tree *t, int kinds, int target, uint32_t seed) {
  memset(t, 0, sizeof *t);
  t->kinds = kinds, t->target = target;
  t->rng = seed * 2654435761u + 12345u;
  t->col = ORN_COLS / 2;
  t->done_tick = -1;
  t->held = new_kind(t), t->next = new_kind(t);
  t->hint_col = ORN_COLS / 2;
  t->crng_init = 0;
}

static void ev(orn_tree *t, int type, int r, int c, int kind, int r2, int n, int at) {
  if (t->nev >= ORN_EV_MAX) return;
  t->ev[t->nev++] = (orn_ev){ (uint8_t)type, (uint8_t)r, (uint8_t)c, (uint8_t)kind, (int8_t)r2, (uint8_t)n, (uint16_t)(at > 65535 ? 65535 : at) };
}

/* marks every hook in a line of three or more of one kind (a snowflake counts as any); returns the lights the lines
 * are worth (3: 1, 4: 2, 5 or more: 3) and the number marked */
static int find_lines(const orn_tree *t, bool mark[ORN_ROWS][ORN_COLS], int *marked) {
  int lights = 0;
  memset(mark, 0, sizeof(bool) * ORN_ROWS * ORN_COLS);
  if (t->no_match) { *marked = 0; return 0; }
  for (int dir = 0; dir < 2; dir++) {
    int lines = dir == 0 ? ORN_ROWS : ORN_COLS, len = dir == 0 ? ORN_COLS : ORN_ROWS;
    for (int L = 0; L < lines; L++)
      for (int k = 1; k <= ORN_KINDS; k++) {
        int run = 0, real = 0;
        for (int i = 0; i <= len; i++) {
          int r = dir == 0 ? L : i, c = dir == 0 ? i : L;
          int v = i < len && orn_valid(r, c) ? t->cell[r][c] : 0;
          if (v == k || v == ORN_WILD) {
            run++, real += v == k;
            continue;
          }
          if (run >= 3 && real > 0) {
            lights += run >= 5 ? 3 : run - 2;
            for (int j = i - run; j < i; j++) mark[dir == 0 ? L : j][dir == 0 ? j : L] = true;
          }
          run = real = 0;
        }
      }
  }
  int n = 0;
  for (int r = 0; r < ORN_ROWS; r++)
    for (int c = 0; c < ORN_COLS; c++) n += mark[r][c];
  *marked = n;
  return lights;
}

/* every column settles down to its bottom; FALL events at tick at; returns the longest fall in branches */
static int settle(orn_tree *t, int at) {
  int most = 0;
  for (int c = 0; c < ORN_COLS; c++) {
    int top = orn_col_top(c), w = ORN_ROWS - 1;
    for (int r = ORN_ROWS - 1; r >= top; r--) {
      if (!t->cell[r][c]) continue;
      if (r != w) {
        t->cell[w][c] = t->cell[r][c], t->cell[r][c] = 0;
        ev(t, OEV_FALL, w, c, t->cell[w][c], r, 0, at);
        if (w - r > most) most = w - r;
      }
      w--;
    }
  }
  return most;
}

static bool full(const orn_tree *t) {
  for (int c = 0; c < ORN_COLS; c++)
    if (orn_landing(t, c) >= 0) return false;
  return true;
}

/* pops lines, lets the rest fall, again while lines form; when the tree is full the bottom branch drops into the
 * presents. at: the tick it starts; returns the tick it ends */
static int resolve(orn_tree *t, int at, bool no_gravity, bool no_chain) {
  bool mark[ORN_ROWS][ORN_COLS];
  for (int guard = 0; guard < 24; guard++) {
    int step = 0;
    for (;;) {
      int marked, lights = find_lines(t, mark, &marked);
      if (!marked) break;
      step++;
      if (step >= 2) {
        ev(t, OEV_CHAIN, 0, 0, 0, 0, step, at);
        if (!no_chain) lights += step - 1;
      }
      for (int r = 0; r < ORN_ROWS; r++)
        for (int c = 0; c < ORN_COLS; c++)
          if (mark[r][c]) ev(t, OEV_POP, r, c, t->cell[r][c], 0, step, at), t->cell[r][c] = 0;
      t->pops++, t->popped += marked;
      if (marked > t->best_pop) t->best_pop = marked;
      if (step > t->best_chain) t->best_chain = step;
      at += 24;
      t->lights += lights;
      if (t->lights > t->target) t->lights = t->target;
      ev(t, OEV_LIGHT, 0, 0, 0, 0, t->lights, at - 12);
      if (t->lights >= t->target && !t->done) {
        t->done = true;
        ev(t, OEV_DONE, 0, 0, 0, 0, 0, at);
      }
      if (no_gravity) break;
      at += 6 + 4 * settle(t, at);
    }
    if (t->done || !full(t)) return at;
    /* nothing more fits: the bottom branch lets go into the presents and the tree drops a branch */
    for (int c = 0; c < ORN_COLS; c++)
      if (t->cell[ORN_ROWS - 1][c]) ev(t, OEV_DUMP, ORN_ROWS - 1, c, t->cell[ORN_ROWS - 1][c], 0, 0, at), t->cell[ORN_ROWS - 1][c] = 0;
    t->dumps++;
    at += 20;
    at += 6 + 4 * settle(t, at);
  }
  return at;
}

bool orn_tree_drop(orn_tree *t, bool no_gravity, bool no_chain) {
  if (t->busy > 0 || t->done) return false;
  int c = t->col, r = orn_landing(t, c);
  if (r < 0) {
    t->bonks++;
    return false;
  }
  t->nev = 0;
  t->ev_seq++;
  t->cell[r][c] = t->held;
  ev(t, OEV_LAND, r, c, t->held, -1, 0, 0);
  int at = 6 + 3 * (r + 1);
  at = resolve(t, at, no_gravity, no_chain);
  if (at < 16) at = 16; /* the elf tosses the next one up to the hook in this time */
  t->held = t->next, t->next = new_kind(t);
  t->drops++;
  t->busy = at;
  t->idle_ticks = 0;
  return true;
}

void orn_tree_swap(orn_tree *t) {
  uint8_t k = t->held;
  t->held = t->next, t->next = k;
  t->swaps++;
}

static int same(int a, int b) { return a && b && (a == b || a == ORN_WILD || b == ORN_WILD); }

orn_eval orn_tree_eval(const orn_tree *t, int c, int kind) {
  orn_eval e = { 0 };
  int r = orn_landing(t, c);
  if (r < 0) return e;
  e.ok = true;
  e.height = r;
  /* neighbours of its kind it would touch: beside it on its branch, and the line below it */
  if (orn_valid(r, c - 1)) e.touch += same(t->cell[r][c - 1], kind) * (1 + (orn_valid(r, c - 2) && same(t->cell[r][c - 2], kind)));
  if (orn_valid(r, c + 1)) e.touch += same(t->cell[r][c + 1], kind) * (1 + (orn_valid(r, c + 2) && same(t->cell[r][c + 2], kind)));
  if (r + 1 < ORN_ROWS) e.touch += same(t->cell[r + 1][c], kind) * (1 + (r + 2 < ORN_ROWS && same(t->cell[r + 2][c], kind)));
  static orn_tree tmp;
  tmp = *t;
  tmp.busy = 0, tmp.done = false, tmp.col = (int8_t)c, tmp.held = (uint8_t)kind;
  int before = tmp.lights;
  tmp.target = 1000;
  orn_tree_drop(&tmp, false, false);
  e.lights = tmp.lights - before;
  e.chain = tmp.best_chain > t->best_chain ? tmp.best_chain : 0;
  for (int i = 0; i < tmp.nev; i++)
    if (tmp.ev[i].type == OEV_CHAIN && tmp.ev[i].n > e.chain) e.chain = tmp.ev[i].n;
  e.popped = tmp.popped - t->popped;
  return e;
}

static int score(const orn_eval *e) {
  if (!e->ok) return -1000000;
  return e->lights * 1000 + e->chain * 300 + e->touch * 45 + e->height * 8;
}

void orn_tree_hint(orn_tree *t) {
  int best = -2000000, bc = t->col, pop = 0;
  for (int c = 0; c < ORN_COLS; c++) {
    orn_eval e = orn_tree_eval(t, c, t->held);
    int s = score(&e) - (c > t->col ? c - t->col : t->col - c); /* ties: the nearer column */
    if (s > best) best = s, bc = c, pop = e.lights > 0;
  }
  t->hint_col = bc, t->hint_pop = pop;
}

static const int THINK[3] = { 64, 34, 18 }, STEP[3] = { 9, 6, 4 }, SLIP[3] = { 30, 12, 0 };

void orn_cpu_input(orn_night *n, int i, orn_input *in) {
  memset(in, 0, sizeof *in);
  orn_tree *t = &n->t[i];
  if (t->done) return;
  if (!t->crng_init) t->crng = n->seed * 7919u + (uint32_t)i * 104729u + (uint32_t)n->night * 31u + 1u, t->crng_init = 1;
  if (t->cpu_wait > 0) { t->cpu_wait--; return; }
  int lv = t->cpu_level < 0 ? 0 : t->cpu_level > 2 ? 2 : t->cpu_level;
  if (t->cpu_step == 0) {
    if (t->busy > 0) return;
    /* every column with the held ornament and with the next one (a swap first) */
    int sc[2 * ORN_COLS], best = 0;
    for (int s = 0; s < 2; s++)
      for (int c = 0; c < ORN_COLS; c++) {
        orn_eval e = orn_tree_eval(t, c, s ? t->next : t->held);
        sc[s * ORN_COLS + c] = score(&e) - s * 20 + (int)(xs(&t->crng) % 30);
      }
    for (int k = 1; k < 2 * ORN_COLS; k++)
      if (sc[k] > sc[best]) best = k;
    /* a gentler kid sometimes takes a plainer place */
    if ((int)(xs(&t->crng) % 100) < SLIP[lv]) {
      int k = (int)(xs(&t->crng) % (2 * ORN_COLS));
      if (sc[k] > -1000000) best = k;
    }
    t->cpu_swap = best >= ORN_COLS, t->cpu_target = best % ORN_COLS;
    t->cpu_step = 1;
    t->cpu_wait = THINK[lv] + (int)(xs(&t->crng) % 16);
    return;
  }
  if (t->cpu_swap) { in->swap = true, t->cpu_swap = 0, t->cpu_wait = 10; return; }
  if (t->col != t->cpu_target) { in->move = t->cpu_target > t->col ? 1 : -1, t->cpu_wait = STEP[lv]; return; }
  if (t->busy > 0) return;
  in->drop = true;
  t->cpu_step = 0;
  t->cpu_wait = 8;
}

/* a night's tree starts dressed: the bottom two branches full and the ends of the third, ornaments placed so that no
 * three of a kind are in a line yet (a snowflake never), so every drop has rows to match against from the first one */
void orn_tree_dress(orn_tree *t, uint32_t seed) {
  int kinds = t->kinds;
  uint32_t pr = seed * 747796405u + 2891336453u;
  for (int r = ORN_ROWS - 1; r >= ORN_ROWS - 3; r--)
    for (int c = 0; c < ORN_COLS; c++) {
      if (r == ORN_ROWS - 3 && c >= 2 && c <= ORN_COLS - 3) continue;
      if (!orn_valid(r, c)) continue;
      uint8_t k = 0;
      for (int tries = 0; tries < 32 && !k; tries++) {
        uint8_t kk = (uint8_t)(1 + (xs(&pr) >> 16) % (uint32_t)kinds);
        bool across = c >= 2 && t->cell[r][c - 1] == kk && t->cell[r][c - 2] == kk;
        bool down = r <= ORN_ROWS - 3 && t->cell[r + 1][c] == kk && t->cell[r + 2][c] == kk;
        if (!across && !down) k = kk;
      }
      t->cell[r][c] = k ? k : (uint8_t)(1 + (c + r) % kinds);
    }
}

void orn_night_init(orn_night *n, int trees, int humans, int night, int cpu_level, uint32_t seed, bool hints) {
  memset(n, 0, sizeof *n);
  n->trees = trees < 1 ? 1 : trees > ORN_SEATS ? ORN_SEATS : trees;
  n->humans = humans;
  n->night = night;
  n->seed = seed;
  n->hints = hints;
  n->state = NIGHT_COUNT;
  n->count_ticks = ORN_COUNT_TICKS;
  n->first_done_tick = -1;
  for (int i = 0; i < n->trees; i++) {
    /* every tree is dealt the same ornaments: a fair race */
    orn_tree_init(&n->t[i], orn_night_kinds(night), orn_night_target(night), seed * 31u + (uint32_t)night * 977u + 5u);
    n->t[i].cpu = i >= humans;
    n->t[i].cpu_level = cpu_level;
    orn_tree_dress(&n->t[i], seed * 131u + (uint32_t)night * 7919u + 3u);
    orn_tree_hint(&n->t[i]);
  }
}

uint32_t orn_hash(const orn_night *n) {
  uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
  MIX(n->tick), MIX(n->state);
  for (int i = 0; i < n->trees; i++) {
    const orn_tree *t = &n->t[i];
    for (int r = 0; r < ORN_ROWS; r++)
      for (int c = 0; c < ORN_COLS; c++) MIX(t->cell[r][c]);
    MIX(t->held), MIX(t->next), MIX(t->col), MIX(t->lights), MIX(t->drops), MIX(t->done_tick);
  }
#undef MIX
  return h;
}

static void place_trees(orn_night *n) {
  for (int i = 0; i < n->trees; i++) {
    int p = 1;
    const orn_tree *a = &n->t[i];
    for (int j = 0; j < n->trees; j++) {
      const orn_tree *b = &n->t[j];
      bool better = (b->done && !a->done) || (b->done && a->done && b->done_tick < a->done_tick) || (!b->done && !a->done && b->lights > a->lights);
      if (better) p++;
    }
    n->place[i] = p;
  }
}

void orn_night_tick(orn_night *n, const orn_input *in) {
  if (n->state == NIGHT_DONE) return;
  if (n->state == NIGHT_COUNT) {
    if (--n->count_ticks <= 0) n->state = NIGHT_PLAY;
    n->hash = orn_hash(n);
    return;
  }
  n->tick++;
  for (int i = 0; i < n->trees; i++) {
    orn_tree *t = &n->t[i];
    if (t->busy > 0) t->busy--;
    if (t->done) continue;
    orn_input a;
    if (t->cpu) orn_cpu_input(n, i, &a);
    else a = in ? in[i] : (orn_input){ 0 };
    bool any = a.move || a.drop || a.swap;
    if (a.move) {
      int c = t->col + a.move;
      t->col = (int8_t)(c < 0 ? 0 : c >= ORN_COLS ? ORN_COLS - 1 : c);
    }
    if (a.swap) orn_tree_swap(t);
    if (a.drop) orn_tree_drop(t, n->no_gravity, n->no_chain);
    if (t->done && t->done_tick < 0) {
      t->done_tick = n->tick;
      if (n->first_done_tick < 0) n->first_done_tick = n->tick;
    }
    if (!any) t->idle_ticks++;
    if (!t->cpu || i < n->humans) orn_tree_hint(t);
    t->since_drop = a.drop ? 0 : t->since_drop + 1;
    t->hint_show = n->hints && !t->done && t->busy == 0 && t->since_drop >= (n->night == 0 ? 90 : 150);
  }
  bool all = true;
  for (int i = 0; i < n->trees; i++) all = all && n->t[i].done;
  int reason = all ? 1 : n->first_done_tick >= 0 && n->tick - n->first_done_tick >= ORN_GRACE_TICKS ? 2 : n->tick >= ORN_NIGHT_TICKS ? 3 : 0;
  if (reason) {
    n->end_reason = reason;
    n->state = NIGHT_DONE;
    place_trees(n);
  }
  n->hash = orn_hash(n);
}
