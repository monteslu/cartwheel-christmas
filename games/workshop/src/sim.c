/* workshop's rules (game.h). Deterministic: no trigonometry, one random stream, fixed ticks. */
#include <math.h>
#include <string.h>

#include "game.h"

/* The nights. Map letters:
 *   .  floor             #  a shelf (solid)          T  a counter (holds a toy)     H  a hammer bench
 *   W  a wrap table      S  the sleigh's side        r  the paint shop's rail       R B Y  a paint booth on the rail
 *   C  a chute's bang box (the chute drops onto the belt cell beside it, below or to the right)
 *   > < v ^  a belt running that way                 =  a belt that turns round (starts running right)
 * Belts are traced from these: a run of cells in a line, or a turn where an arrow points into the next cell. */
const night_def NIGHT[NIGHTS] = {
  { "Cosy Start",
    { "C>>>>>.#.rRrBr#",
      "...............",
      "#H..TT.....T..S",
      "#H............S",
      "#.....TWWT....S",
      "..............S",
      "......HH.......",
      "##T.........T##" },
    2, 2, 7 * TICK_HZ, 16 * TICK_HZ, 0, 0, 0, 0, { 15, 55, 95 } },
  { "Busy Belts",
    { "#rRrBrYr#...#.#",
      "...............",
      "H.....C.......S",
      "H.===========.S",
      "H.............S",
      "..T...WW...T..S",
      "...............",
      "TT....HH.....TT" },
    3, 3, 6 * TICK_HZ, 13 * TICK_HZ, 30 * TICK_HZ, 20 * TICK_HZ, 34 * TICK_HZ, 0, { 15, 50, 85 } },
  { "Sleigh Eve",
    { "rRrBrYrrrrrr..#",
      "...............",
      "H...C.....C...S",
      "H.=====.=====.S",
      "H.............S",
      "..W..T...T..W.S",
      "...............",
      "TT....HHH....TT" },
    4, 3, 11 * TICK_HZ / 2, 11 * TICK_HZ, 26 * TICK_HZ, 24 * TICK_HZ, 36 * TICK_HZ, 38 * TICK_HZ, { 15, 45, 80 } },
};
#define SHOP_SHIFT 6
#define SHOP_MOVE_TICKS 90
#define FLIP_WARN 150
#define SHOP_WARN 150
#define MAX_TRAYS 9   /* toys in the workshop before the chutes wait */

uint32_t sim_rand(sim *s) {
  uint32_t x = s->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return s->rng = x ? x : 0x9e3779b9u;
}
static int rnd(sim *s, int n) { return n > 0 ? (int)(sim_rand(s) % (uint32_t)n) : 0; }

static void ev(sim *s, int kind, int a, int b, int c, float x, float z) {
  if (s->ev_n < MAXEV) s->ev[s->ev_n++] = (ws_event){ kind, a, b, c, x, z };
}

int sim_cell_at(float x, float z) {
  float fc = x + GW * 0.5f, fr = z + GH * 0.5f;
  if (fc < 0 || fr < 0) return -1;
  int c = (int)fc, r = (int)fr;
  if (c >= GW || r >= GH) return -1;
  return cell_of(c, r);
}
bool sim_solid(const sim *s, int cell) { return cell < 0 || s->cell[cell] != C_FLOOR; }

/* ── belts ── */
static void belt_cell_xz(const sim *s, int bi, int k, float *x, float *z) {
  const belt *b = &s->b[bi];
  *x = cell_x(b->cell[k]), *z = cell_z(b->cell[k]);
}
/* a point along a belt (0 at its first cell's start edge, n at its last cell's end edge), through each cell's middle */
void sim_belt_pos(const sim *s, int bi, float sv, float *x, float *z) {
  const belt *b = &s->b[bi];
  if (sv < 0.5f || b->n == 1) {
    float x0, z0;
    belt_cell_xz(s, bi, 0, &x0, &z0);
    float dx = 1, dz = 0;
    if (b->n > 1) { float x1, z1; belt_cell_xz(s, bi, 1, &x1, &z1); dx = x1 - x0, dz = z1 - z0; }
    float k = (b->n == 1 ? sv : sv) - 0.5f;
    *x = x0 + dx * k, *z = z0 + dz * k;
    return;
  }
  if (sv > (float)b->n - 0.5f) {
    float x0, z0, x1, z1;
    belt_cell_xz(s, bi, b->n - 2, &x0, &z0);
    belt_cell_xz(s, bi, b->n - 1, &x1, &z1);
    float k = sv - ((float)b->n - 0.5f);
    *x = x1 + (x1 - x0) * k, *z = z1 + (z1 - z0) * k;
    return;
  }
  int k = (int)(sv - 0.5f);
  if (k > b->n - 2) k = b->n - 2;
  float f = sv - 0.5f - (float)k, x0, z0, x1, z1;
  belt_cell_xz(s, bi, k, &x0, &z0);
  belt_cell_xz(s, bi, k + 1, &x1, &z1);
  *x = x0 + (x1 - x0) * f, *z = z0 + (z1 - z0) * f;
}
static int belt_index_of(const sim *s, int bi, int cell) {
  for (int k = 0; k < s->b[bi].n; k++)
    if (s->b[bi].cell[k] == cell) return k;
  return -1;
}
/* room for a toy at sv on a belt (none within BELT_GAP) */
static bool belt_room(const sim *s, int bi, float sv, int except) {
  for (int i = 0; i < MAXI; i++) {
    const toy *t = &s->t[i];
    if (!t->live || i == except || t->at != AT_BELT || t->who != bi) continue;
    if (fabsf(t->s - sv) < BELT_GAP) return false;
  }
  return true;
}

/* ── booths ── */
float sim_booth_z(const sim *s, int booth) { return cell_z(s->bo[booth].cell_a); }
int sim_booth_at(const sim *s, int cell) {
  if (s->shop_move) return -1;
  for (int k = 0; k < s->nbooths; k++)
    if ((s->shop_bay ? s->bo[k].cell_b : s->bo[k].cell_a) == cell) return k;
  return -1;
}

/* ── orders ── */
int sim_order_for(const sim *s, int kind, int color) {
  int best = -1;
  for (int k = 0; k < MAXORD; k++)
    if (s->o[k].live && s->o[k].kind == kind && s->o[k].color == color && (best < 0 || s->o[k].age > s->o[best].age)) best = k;
  return best;
}
static void new_order(sim *s) {
  const night_def *n = &NIGHT[s->night];
  for (int k = 0; k < MAXORD; k++) {
    if (s->o[k].live) continue;
    /* a kind and colour not on the board yet when it can (a board of four different toys) */
    int kind = rnd(s, n->kinds), color = rnd(s, n->colors);
    for (int tries = 0; tries < 6 && sim_order_for(s, kind, color) >= 0; tries++) kind = rnd(s, n->kinds), color = rnd(s, n->colors);
    s->o[k] = (order){ true, (int8_t)kind, (int8_t)color, 0, 50 * TICK_HZ };
    ev(s, EV_ORDER, k, kind, color, 0, 0);
    return;
  }
}
/* the points a star takes: the night's for one elf, more for a bigger team (a team of four makes about twice the toys of one) */
int sim_star_need(const sim *s, int k) {
  static const int TEAM[MAXP + 1] = { 10, 10, 15, 19, 22 };
  int p = s->players < 1 ? 1 : s->players > MAXP ? MAXP : s->players;
  return k == 0 ? NIGHT[s->night].stars[0] : NIGHT[s->night].stars[k] * TEAM[p] / 10;
}
int sim_stars_for(const sim *s, int score) {
  int st = 0;
  for (int k = 0; k < 3; k++)
    if (score >= sim_star_need(s, k)) st = k + 1;
  return st;
}

/* ── toys ── */
static int new_toy(sim *s, int kind) {
  for (int i = 0; i < MAXI; i++) {
    if (s->t[i].live) continue;
    s->t[i] = (toy){ true, (int8_t)kind, STG_PARTS, -1, AT_NONE, -1, -1, 0, 0, 0, -1, -1, 0, ++s->serial };
    return i;
  }
  return -1;
}
static int trays_live(const sim *s) {
  int n = 0;
  for (int i = 0; i < MAXI; i++) n += s->t[i].live;
  return n;
}
/* the kind a chute drops: one an order wants that the workshop does not have on its way already */
static int kind_wanted(sim *s) {
  const night_def *n = &NIGHT[s->night];
  int want[TOY_KINDS] = { 0 }, have[TOY_KINDS] = { 0 };
  for (int k = 0; k < MAXORD; k++)
    if (s->o[k].live) want[s->o[k].kind]++;
  for (int i = 0; i < MAXI; i++)
    if (s->t[i].live) have[s->t[i].kind]++;
  int best = -1, bestgap = 0;
  for (int k = 0; k < n->kinds; k++) {
    int gap = want[k] - have[k];
    if (gap > bestgap || (gap == bestgap && best >= 0 && gap > 0 && rnd(s, 2))) best = k, bestgap = gap;
  }
  return best >= 0 ? best : rnd(s, n->kinds);
}

void sim_toy_pos(const sim *s, int ti, float *x, float *y, float *z) {
  const toy *t = &s->t[ti];
  *y = 0.9f;
  switch (t->at) {
  case AT_HAND: {
    const elf *e = &s->e[(int)t->who];
    *x = e->x + e->fx * 0.42f, *z = e->z + e->fz * 0.42f, *y = 0.62f;
    break;
  }
  case AT_CELL: *x = cell_x(t->cell), *z = cell_z(t->cell), *y = s->cell[t->cell] == C_BENCH ? 0.86f : s->cell[t->cell] == C_WRAP ? 0.84f : 0.9f; break;
  case AT_BELT: sim_belt_pos(s, t->who, t->s, x, z), *y = 0.78f; break;
  case AT_BOOTH: *x = s->bo[(int)t->who].x, *z = sim_booth_z(s, t->who) + 0.12f, *y = 0.55f; break;
  default: *x = *z = 0;
  }
}

/* ── what an elf can do with a cell ── */
int sim_action(const sim *s, int i, int cell, int *toy_out) {
  const elf *e = &s->e[i];
  *toy_out = -1;
  if (cell < 0) return ACT_NONE;
  int kind = s->cell[cell];
  const toy *h = e->hold >= 0 ? &s->t[e->hold] : NULL;
  if (kind == C_BELT) {
    int b = s->cell_belt[cell], k = belt_index_of(s, b, cell);
    float mid = (float)k + 0.5f;
    if (h) return belt_room(s, b, mid, -1) ? ACT_PUT : ACT_NOPE;
    int best = -1;
    float bd = 0.75f;
    for (int t = 0; t < MAXI; t++) {
      if (!s->t[t].live || s->t[t].at != AT_BELT || s->t[t].who != b) continue;
      float d = fabsf(s->t[t].s - mid);
      if (d < bd) bd = d, best = t;
    }
    *toy_out = best;
    return best >= 0 ? ACT_GRAB : ACT_NONE;
  }
  if (kind == C_COUNTER || kind == C_BENCH || kind == C_WRAP) {
    int on = s->cell_toy[cell];
    if (h) return on < 0 ? ACT_PUT : ACT_NOPE;
    if (on < 0) return ACT_NONE;
    const toy *t = &s->t[on];
    *toy_out = on;
    if (kind == C_BENCH && t->stage == STG_PARTS && !s->no_hammer) return ACT_WORK;
    if (kind == C_WRAP && t->stage == STG_PAINTED) return ACT_WORK;
    return ACT_GRAB;
  }
  if (kind == C_RAIL) {
    int bo = sim_booth_at(s, cell);
    if (bo < 0) return ACT_NONE;
    int in = s->bo[bo].toy;
    if (h) {
      if (in >= 0) return ACT_NOPE;
      return (h->stage == STG_BUILT || (h->stage == STG_PAINTED && h->color != s->bo[bo].color)) ? ACT_PUT : ACT_NOPE;
    }
    if (in < 0) return ACT_NONE;
    *toy_out = in;
    return ACT_GRAB; /* a toy can come out mid-paint: it keeps the colour it had */
  }
  if (kind == C_SLEIGH) return h ? (h->stage == STG_WRAPPED ? ACT_PUT : ACT_NOPE) : ACT_NONE;
  if (kind == C_CHUTE_BOX) {
    for (int k = 0; k < s->nchutes; k++)
      if (s->ch[k].box == cell && s->ch[k].jammed) return h ? ACT_NOPE : ACT_WORK;
    return ACT_NONE;
  }
  return ACT_NONE;
}

/* the cell elf i faces (the best in reach, ahead of it) and what it can do there */
static void pick_target(sim *s, int i, int prefer) {
  elf *e = &s->e[i];
  int c0 = sim_cell_at(e->x, e->z);
  e->target = -1, e->target_toy = -1, e->target_act = ACT_NONE;
  if (c0 < 0) return;
  int cc = c0 % GW, cr = c0 / GW;
  float best = 1e9f;
  int bact = ACT_NONE, btoy = -1, bcell = -1;
  for (int dr = -1; dr <= 1; dr++)
    for (int dc = -1; dc <= 1; dc++) {
      int c = cc + dc, r = cr + dr;
      if ((!dc && !dr) || c < 0 || r < 0 || c >= GW || r >= GH) continue;
      int cell = cell_of(c, r);
      if (!sim_solid(s, cell)) continue;
      /* the gap from the elf to the cell's box */
      float x = cell_x(cell), z = cell_z(cell);
      float gx = fmaxf(fabsf(e->x - x) - 0.5f, 0), gz = fmaxf(fabsf(e->z - z) - 0.5f, 0);
      float gap = sqrtf(gx * gx + gz * gz);
      if (gap > (cell == prefer ? REACH + 0.25f : REACH)) continue;
      float dx = x - e->x, dz = z - e->z, d = sqrtf(dx * dx + dz * dz);
      float cosv = d > 0.01f ? (dx * e->fx + dz * e->fz) / d : 1;
      if (cosv < (cell == prefer ? -0.3f : 0.35f)) continue;
      int t;
      int act = sim_action(s, i, cell, &t);
      float score = d * (2.0f - cosv) - (act != ACT_NONE && act != ACT_NOPE ? 0.6f : 0) - (cell == prefer && act != ACT_NONE && act != ACT_NOPE ? 3.0f : 0);
      if (score < best) best = score, bact = act, btoy = t, bcell = cell;
    }
  e->target = bcell, e->target_toy = btoy, e->target_act = bact;
}

static void take(sim *s, int i, int ti) {
  toy *t = &s->t[ti];
  if (t->at == AT_CELL) s->cell_toy[t->cell] = -1;
  if (t->at == AT_BOOTH) s->bo[(int)t->who].toy = -1;
  t->at = AT_HAND, t->who = (int8_t)i, t->cell = -1;
  s->e[i].hold = ti;
}

static void deliver(sim *s, int i, int ti) {
  toy *t = &s->t[ti];
  int k = sim_order_for(s, t->kind, t->color), pts = 3;
  float filled = 0, slot = 0;
  if (k >= 0) {
    pts = 10 + (s->o[k].age < s->o[k].fast ? 5 : 0);
    if (s->o[k].age < s->o[k].fast) s->fast++;
    s->o[k].live = false;
    s->filled++;
    filled = 1, slot = (float)k;
    if (s->order_t > 3 * TICK_HZ) s->order_t = 3 * TICK_HZ; /* a new order soon */
  } else s->extras++;
  s->score += pts;
  s->e[i].delivered++;
  ev(s, EV_DELIVER, i, ti, pts, filled, slot);
  t->live = false;
  s->e[i].hold = -1;
}

static void put(sim *s, int i, int cell) {
  elf *e = &s->e[i];
  int ti = e->hold;
  toy *t = &s->t[ti];
  int kind = s->cell[cell];
  if (kind == C_SLEIGH) { deliver(s, i, ti); return; }
  e->hold = -1;
  if (kind == C_BELT) {
    int b = s->cell_belt[cell];
    t->at = AT_BELT, t->who = (int8_t)b, t->s = (float)belt_index_of(s, b, cell) + 0.5f;
  } else if (kind == C_RAIL) {
    int bo = sim_booth_at(s, cell);
    t->at = AT_BOOTH, t->who = (int8_t)bo, t->paint = 0, t->paint_from = t->color, t->by = (int8_t)i;
    s->bo[bo].toy = ti;
    ev(s, EV_PAINTING, bo, ti, 0, cell_x(cell), cell_z(cell));
  } else {
    t->at = AT_CELL, t->cell = (int16_t)cell, t->who = -1;
    s->cell_toy[cell] = (int16_t)ti;
  }
  ev(s, EV_PUT, i, ti, cell, cell_x(cell), cell_z(cell));
}

/* a swing of work at the target: a hammer hit, a fold of paper, a bang on a chute */
static void work_hit(sim *s, int i) {
  elf *e = &s->e[i];
  int cell = e->target;
  if (cell < 0) return;
  s->cell_work[cell] = 0;
  if (s->cell[cell] == C_CHUTE_BOX) {
    for (int k = 0; k < s->nchutes; k++) {
      chute *c = &s->ch[k];
      if (c->box != cell || !c->jammed) continue;
      c->bangs++, e->bangs++;
      ev(s, EV_BANG, i, k, c->bangs, cell_x(cell), cell_z(cell));
      if (c->bangs >= UNJAM_BANGS) {
        c->jammed = false, c->bangs = 0, c->timer = TICK_HZ / 2;
        const night_def *n = &NIGHT[s->night];
        c->jam_t = n->jam_min + rnd(s, n->jam_max - n->jam_min + 1);
        ev(s, EV_UNJAM, k, i, 0, cell_x(cell), cell_z(cell));
      }
    }
    return;
  }
  int ti = s->cell_toy[cell];
  if (ti < 0) return;
  toy *t = &s->t[ti];
  if (s->cell[cell] == C_BENCH && t->stage == STG_PARTS) {
    t->hits++, e->hits++;
    ev(s, EV_HAMMER, i, ti, t->hits, cell_x(cell), cell_z(cell));
    if (t->hits >= HAMMER_HITS) t->stage = STG_BUILT, t->hits = 0, ev(s, EV_BUILT, i, ti, 0, cell_x(cell), cell_z(cell));
  } else if (s->cell[cell] == C_WRAP && t->stage == STG_PAINTED) {
    t->hits++;
    ev(s, EV_FOLD, i, ti, t->hits, cell_x(cell), cell_z(cell));
    if (t->hits >= WRAP_FOLDS) t->stage = STG_WRAPPED, t->hits = 0, e->wraps++, ev(s, EV_WRAPPED, i, ti, 0, cell_x(cell), cell_z(cell));
  }
}

/* ── elves ── */
static void move_elf(sim *s, int i, const ws_input *in) {
  elf *e = &s->e[i];
  float mx = in->mx, mz = in->mz, ml = sqrtf(mx * mx + mz * mz);
  if (ml > 1) mx /= ml, mz /= ml, ml = 1;
  bool working = e->work_t > 0;
  float speed = WALK * (working ? 0 : 1);
  float tx = mx * speed, tz = mz * speed;
  float k = ml > 0.05f ? 0.35f : 0.45f; /* quick to start, quicker to stop */
  e->vx += (tx - e->vx) * k, e->vz += (tz - e->vz) * k;
  if (ml > 0.2f && !working) e->fx = mx / ml, e->fz = mz / ml;
  if (e->dash_cool > 0) e->dash_cool--;
  if (in->dash && !e->dash_cool && !working) {
    e->dash = DASH_TICKS, e->dash_cool = DASH_COOL;
    ev(s, EV_DASH, i, 0, 0, e->x, e->z);
  }
  float vx = e->vx, vz = e->vz;
  if (e->dash > 0) e->dash--, vx = e->fx * 8.5f, vz = e->fz * 8.5f;
  float dt = 1.0f / TICK_HZ;
  float nx = e->x + vx * dt, nz = e->z + vz * dt;
  /* the cells' boxes push the elf out (circle against box), and the room's walls */
  for (int pass = 0; pass < 2; pass++) {
    int c0 = sim_cell_at(nx, nz);
    int cc = c0 >= 0 ? c0 % GW : (int)(nx + GW * 0.5f), cr = c0 >= 0 ? c0 / GW : (int)(nz + GH * 0.5f);
    for (int dr = -1; dr <= 1; dr++)
      for (int dc = -1; dc <= 1; dc++) {
        int c = cc + dc, r = cr + dr;
        if (c < 0 || r < 0 || c >= GW || r >= GH) continue;
        int cell = cell_of(c, r);
        if (!sim_solid(s, cell)) continue;
        float x0 = cell_x(cell) - 0.5f, x1 = x0 + 1, z0 = cell_z(cell) - 0.5f, z1 = z0 + 1;
        float px = fminf(fmaxf(nx, x0), x1), pz = fminf(fmaxf(nz, z0), z1);
        float dx = nx - px, dz = nz - pz, d2 = dx * dx + dz * dz;
        if (d2 >= ELF_R * ELF_R) continue;
        if (d2 > 1e-8f) {
          float d = sqrtf(d2), push = ELF_R - d;
          nx += dx / d * push, nz += dz / d * push;
        } else { /* inside: out along the shortest way */
          float l = nx - x0, rr = x1 - nx, u = nz - z0, dd = z1 - nz, m = fminf(fminf(l, rr), fminf(u, dd));
          if (m == l) nx = x0 - ELF_R; else if (m == rr) nx = x1 + ELF_R; else if (m == u) nz = z0 - ELF_R; else nz = z1 + ELF_R;
        }
      }
    float hx = GW * 0.5f - ELF_R, hz = GH * 0.5f - ELF_R;
    nx = fminf(fmaxf(nx, -hx), hx), nz = fminf(fmaxf(nz, -hz), hz);
  }
  float moved = sqrtf((nx - e->x) * (nx - e->x) + (nz - e->z) * (nz - e->z));
  e->vx = (nx - e->x) * TICK_HZ, e->vz = (nz - e->z) * TICK_HZ;
  if (e->dash) e->vx = vx * 0.3f + e->vx * 0.7f, e->vz = vz * 0.3f + e->vz * 0.7f;
  e->x = nx, e->z = nz;
  int before = e->stride / 45;
  e->stride += (int)(moved * 100);
  if (e->stride / 45 != before) ev(s, EV_STEP, i, 0, 0, e->x, e->z);
}

static void elves_apart(sim *s) {
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++) {
      elf *a = &s->e[i], *b = &s->e[j];
      float dx = b->x - a->x, dz = b->z - a->z, d2 = dx * dx + dz * dz, m = ELF_R * 2;
      if (d2 >= m * m) continue;
      float d = sqrtf(d2);
      if (d < 1e-4f) dx = 1, dz = 0, d = 1;
      float p = (m - d) * 0.5f;
      float ax = a->x - dx / d * p, az = a->z - dz / d * p, bx = b->x + dx / d * p, bz = b->z + dz / d * p;
      /* never pushed into a solid cell */
      if (!sim_solid(s, sim_cell_at(ax, az))) a->x = ax, a->z = az;
      if (!sim_solid(s, sim_cell_at(bx, bz))) b->x = bx, b->z = bz;
    }
}

static void elf_step(sim *s, int i, const ws_input *in) {
  elf *e = &s->e[i];
  if (e->nope > 0) e->nope--;
  move_elf(s, i, in);
  pick_target(s, i, in->prefer1 - 1);
  if (s->state != ST_PLAY) { e->work_t = 0; return; }
  if (in->grab) {
    if (e->hold < 0 && e->target_toy >= 0 && (e->target_act == ACT_GRAB || e->target_act == ACT_WORK)) {
      take(s, i, e->target_toy);
      e->carried++;
      ev(s, EV_GRAB, i, e->hold, e->target, e->x, e->z);
    } else if (e->target_act == ACT_PUT) put(s, i, e->target);
    else if (e->target_act == ACT_NOPE || (e->hold >= 0 && e->target >= 0)) e->nope = 30, ev(s, EV_NOPE, i, 0, 0, e->x, e->z);
    pick_target(s, i, in->prefer1 - 1);
  }
  if (in->work && e->target_act == ACT_WORK && e->hold < 0) {
    e->work_t++;
    if (e->work_t % HIT_TICKS == HIT_TICKS / 2) work_hit(s, i);
    pick_target(s, i, in->prefer1 - 1);
  } else e->work_t = 0;
}

/* ── the workshop ── */
static void belts_step(sim *s) {
  float ds = BELT_SPEED / TICK_HZ;
  const night_def *n = &NIGHT[s->night];
  for (int b = 0; b < s->nbelts; b++) {
    belt *bl = &s->b[b];
    if (bl->flips && s->state == ST_PLAY) {
      if (--bl->flip_t == FLIP_WARN) ev(s, EV_FLIP_WARN, b, 0, 0, 0, 0);
      if (bl->flip_t <= 0) bl->flipped = !bl->flipped, bl->flip_t = n->flip_ticks, ev(s, EV_FLIP, b, bl->flipped, 0, 0, 0);
    }
    /* toys move toward the end in order, the front one first, each stopping BELT_GAP behind the one ahead */
    float dir = bl->flipped ? -1.0f : 1.0f, end = bl->flipped ? 0.5f : (float)bl->n - 0.5f;
    int order[MAXI], m = 0;
    for (int i = 0; i < MAXI; i++)
      if (s->t[i].live && s->t[i].at == AT_BELT && s->t[i].who == b) order[m++] = i;
    for (int a = 1; a < m; a++)
      for (int c = a; c > 0 && s->t[order[c]].s * dir > s->t[order[c - 1]].s * dir; c--) {
        int tmp = order[c]; order[c] = order[c - 1], order[c - 1] = tmp;
      }
    float limit = end;
    for (int k = 0; k < m; k++) {
      toy *t = &s->t[order[k]];
      float want = t->s + ds * dir;
      if ((want - limit) * dir > 0) want = (t->s - limit) * dir > 0 ? t->s : limit;
      t->s = want;
      limit = t->s - BELT_GAP * dir;
    }
  }
}

static void chutes_step(sim *s) {
  if (s->state != ST_PLAY) return;
  const night_def *n = &NIGHT[s->night];
  for (int k = 0; k < s->nchutes; k++) {
    chute *c = &s->ch[k];
    if (c->jammed) continue;
    if (n->jam_max && --c->jam_t <= 0) {
      c->jammed = true, c->bangs = 0;
      ev(s, EV_JAM, k, 0, 0, cell_x(c->box), cell_z(c->box));
      continue;
    }
    if (--c->timer > 0) continue;
    belt *bl = &s->b[c->belt];
    int k0 = -1;
    for (int q = 0; q < bl->n; q++)
      if (s->cell[bl->cell[q]] == C_BELT && ((bl->cell[q] == c->box + GW) || (bl->cell[q] == c->box + 1 && (c->box % GW) + 1 < GW)))
        k0 = q;
    float at = (float)(k0 < 0 ? 0 : k0) + 0.5f;
    if (trays_live(s) >= MAX_TRAYS || !belt_room(s, c->belt, at, -1)) { c->timer = TICK_HZ / 2; continue; }
    int ti = new_toy(s, kind_wanted(s));
    if (ti < 0) { c->timer = TICK_HZ; continue; }
    s->t[ti].at = AT_BELT, s->t[ti].who = (int8_t)c->belt, s->t[ti].s = at;
    c->timer = n->drop_ticks * s->nchutes;
    ev(s, EV_DROP, k, ti, 0, cell_x(bl->cell[k0 < 0 ? 0 : k0]), cell_z(bl->cell[k0 < 0 ? 0 : k0]));
  }
}

static void booths_step(sim *s) {
  const night_def *n = &NIGHT[s->night];
  if (n->shop_ticks && s->state == ST_PLAY) {
    if (s->shop_move > 0) {
      if (--s->shop_move == 0) ev(s, EV_SHOP_MOVE, s->shop_bay, 1, 0, 0, 0);
    } else {
      if (--s->shop_t == SHOP_WARN) ev(s, EV_SHOP_WARN, 0, 0, 0, 0, 0);
      if (s->shop_t <= 0) {
        s->shop_bay = !s->shop_bay, s->shop_move = SHOP_MOVE_TICKS, s->shop_t = n->shop_ticks;
        ev(s, EV_SHOP_MOVE, s->shop_bay, 0, 0, 0, 0);
      }
    }
  }
  for (int k = 0; k < s->nbooths; k++) {
    booth *b = &s->bo[k];
    float xa = cell_x(b->cell_a), xb = cell_x(b->cell_b);
    float f = s->shop_move ? 1.0f - (float)s->shop_move / SHOP_MOVE_TICKS : 1.0f;
    f = f * f * (3 - 2 * f);
    b->x = s->shop_bay ? xa + (xb - xa) * f : xb + (xa - xb) * f;
    if (b->toy < 0) continue;
    toy *t = &s->t[b->toy];
    if (t->color == b->color && t->stage == STG_PAINTED) continue;
    if (++t->paint >= PAINT_TICKS) {
      t->color = b->color, t->stage = STG_PAINTED, t->paint = 0, t->hits = 0;
      ev(s, EV_PAINTED, k, b->toy, b->color, b->x, sim_booth_z(s, k));
      if (t->by >= 0) s->e[(int)t->by].paints++;
    }
  }
}

static void orders_step(sim *s) {
  if (s->state != ST_PLAY) return;
  const night_def *n = &NIGHT[s->night];
  for (int k = 0; k < MAXORD; k++)
    if (s->o[k].live) s->o[k].age++;
  int live = 0;
  for (int k = 0; k < MAXORD; k++) live += s->o[k].live;
  if (live < 2 && s->order_t > 90) s->order_t = 90; /* the board never runs low */
  if (--s->order_t <= 0) {
    new_order(s);
    s->order_t = n->order_ticks;
  }
}

static void awards(sim *s) {
  bool used[AWARD_KINDS] = { 0 };
  for (int i = 0; i < s->players; i++) s->award[i] = -1;
  /* each elf the award it earned most, by the share of the team's work, no award given twice while another fits */
  for (int round = 0; round < s->players; round++) {
    int bi = -1, ba = -1;
    float bv = -1;
    for (int i = 0; i < s->players; i++) {
      if (s->award[i] >= 0) continue;
      const elf *e = &s->e[i];
      float v[AWARD_KINDS] = { (float)e->hits / HAMMER_HITS, (float)e->paints, (float)e->wraps, (float)e->delivered * 1.2f, (float)e->bangs / UNJAM_BANGS * 1.5f, (float)e->carried * 0.3f };
      for (int a = 0; a < AWARD_KINDS; a++)
        if (!used[a] && v[a] > bv) bv = v[a], bi = i, ba = a;
    }
    if (bi < 0) break;
    s->award[bi] = ba, used[ba] = true;
  }
  for (int i = 0; i < s->players; i++)
    if (s->award[i] < 0) s->award[i] = AWARD_HELPER;
}

static void hash_state(sim *s) {
  uint32_t h = 2166136261u;
#define MIX(v) do { uint32_t _v = (uint32_t)(v); h = (h ^ _v) * 16777619u; } while (0)
  MIX(s->tick); MIX(s->score); MIX(s->rng); MIX(s->filled);
  for (int i = 0; i < s->players; i++) {
    uint32_t bx, bz;
    memcpy(&bx, &s->e[i].x, 4), memcpy(&bz, &s->e[i].z, 4);
    MIX(bx); MIX(bz); MIX(s->e[i].hold);
  }
  for (int i = 0; i < MAXI; i++)
    if (s->t[i].live) { uint32_t b; memcpy(&b, &s->t[i].s, 4); MIX(i); MIX(s->t[i].stage); MIX(s->t[i].at); MIX(b); }
#undef MIX
  s->hash = h;
}

void sim_step(sim *s, const ws_input in[MAXP]) {
  s->ev_n = 0;
  s->tick++;
  s->state_ticks++;
  for (int c = 0; c < GW * GH; c++)
    if (s->cell_work[c] < 30000) s->cell_work[c]++;
  if (s->state == ST_COUNT) {
    if (!s->hold && s->state_ticks % TICK_HZ == 0 && s->state_ticks < COUNT_TICKS) ev(s, EV_TICK_DOWN, 0, 3 - s->state_ticks / TICK_HZ, 0, 0, 0);
    if (s->hold) s->state_ticks = 0;
    if (s->state_ticks >= COUNT_TICKS) s->state = ST_PLAY, s->state_ticks = 0, ev(s, EV_GO, 0, 0, 0, 0, 0);
  } else if (s->state == ST_PLAY) {
    s->clock--;
    if (s->clock > 0 && s->clock <= 10 * TICK_HZ && s->clock % TICK_HZ == 0) ev(s, EV_TICK_DOWN, 0, s->clock / TICK_HZ, 0, 0, 0);
    if (s->clock <= 0) {
      s->state = ST_END, s->state_ticks = 0, s->stars = sim_stars_for(s, s->score);
      if (!s->stars && (s->filled + s->extras) > 0) s->stars = 1; /* one present is a star */
      awards(s);
      ev(s, EV_TIME, 0, 0, 0, 0, 0);
    }
  }
  for (int i = 0; i < s->players; i++)
    if (s->e[i].on) elf_step(s, i, &in[i]);
  elves_apart(s);
  belts_step(s);
  chutes_step(s);
  booths_step(s);
  orders_step(s);
  for (int i = 0; i < MAXI; i++)
    if (s->t[i].live) s->t[i].age++;
  hash_state(s);
}

static void trace_belts(sim *s) {
  bool used[GW * GH] = { 0 };
  s->nbelts = 0;
  for (int pass = 0; pass < 2; pass++)
    for (int cell = 0; cell < GW * GH; cell++) {
      int c = cell % GW, r = cell / GW;
      char ch = NIGHT[s->night].map[r][c];
      if (used[cell] || !(ch == '>' || ch == '<' || ch == 'v' || ch == '^' || ch == '=')) continue;
      /* a start: nothing flows into it (the first pass); the second pass takes loops (none in the maps) */
      int prev = -1;
      static const int DC[4] = { 1, -1, 0, 0 }, DR[4] = { 0, 0, 1, -1 };
      static const char DCH[4] = { '>', '<', 'v', '^' };
      for (int d = 0; d < 4; d++) {
        int pc = c - DC[d], pr = r - DR[d];
        if (pc < 0 || pr < 0 || pc >= GW || pr >= GH) continue;
        char p = NIGHT[s->night].map[pr][pc];
        if (p == DCH[d] && ch != '=') prev = 1;
        if (ch == '=' && d == 0 && p == '=') prev = 1;
      }
      if (prev >= 0 && pass == 0) continue;
      if (s->nbelts >= MAXBELT) break;
      belt *b = &s->b[s->nbelts];
      memset(b, 0, sizeof *b);
      b->chute = -1;
      int cc = c, cr = r;
      while (cc >= 0 && cr >= 0 && cc < GW && cr < GH && b->n < MAXBC) {
        int cl = cell_of(cc, cr);
        char x = NIGHT[s->night].map[cr][cc];
        if (used[cl] || !(x == '>' || x == '<' || x == 'v' || x == '^' || x == '=')) break;
        if (ch == '=' && x != '=') break;
        if (ch != '=' && x == '=') break;
        used[cl] = true;
        b->cell[b->n++] = (int16_t)cl;
        s->cell_belt[cl] = (int8_t)s->nbelts;
        if (x == '>' || x == '=') cc++;
        else if (x == '<') cc--;
        else if (x == 'v') cr++;
        else cr--;
      }
      b->flips = ch == '=';
      s->nbelts++;
    }
}

void sim_init(sim *s, int night, int players, uint32_t seed, int night_ticks) {
  memset(s, 0, sizeof *s);
  if (night < 0 || night >= NIGHTS) night = 0;
  s->night = night;
  s->rng = seed ? seed * 2654435761u + 1 : 0x1234567u;
  for (int k = 0; k < 4; k++) sim_rand(s);
  s->players = players > MAXP ? MAXP : players;
  s->clock = night_ticks;
  s->state = ST_COUNT;
  const night_def *n = &NIGHT[night];
  for (int cell = 0; cell < GW * GH; cell++) s->cell_toy[cell] = -1, s->cell_belt[cell] = -1, s->cell_work[cell] = 30000;
  for (int r = 0; r < GH; r++)
    for (int c = 0; c < GW; c++) {
      int cell = cell_of(c, r);
      switch (n->map[r][c]) {
      case '#': s->cell[cell] = C_SHELF; break;
      case 'T': s->cell[cell] = C_COUNTER; break;
      case 'H': s->cell[cell] = C_BENCH; break;
      case 'W': s->cell[cell] = C_WRAP; break;
      case 'S': s->cell[cell] = C_SLEIGH; if (s->nsleigh < 8) s->sleigh[s->nsleigh++] = (int16_t)cell; break;
      case 'C': s->cell[cell] = C_CHUTE_BOX; break;
      case 'r': s->cell[cell] = C_RAIL; break;
      case 'R': case 'B': case 'Y':
        s->cell[cell] = C_RAIL;
        if (s->nbooths < MAXBOOTH) {
          booth *b = &s->bo[s->nbooths++];
          b->color = n->map[r][c] == 'R' ? COL_RED : n->map[r][c] == 'B' ? COL_BLUE : COL_YELLOW;
          b->cell_a = (int16_t)cell, b->cell_b = (int16_t)(n->shop_ticks ? cell + SHOP_SHIFT : cell);
          b->x = cell_x(cell), b->toy = -1;
        }
        break;
      case '>': case '<': case 'v': case '^': case '=': s->cell[cell] = C_BELT; break;
      default: s->cell[cell] = C_FLOOR;
      }
    }
  trace_belts(s);
  for (int k = 0; k < s->nbelts; k++) s->b[k].flip_t = n->flip_ticks + k * (n->flip_ticks / 2);
  /* the chutes: each bang box drops onto the belt cell below it or to its right */
  for (int cell = 0; cell < GW * GH && s->nchutes < MAXCHUTE; cell++) {
    if (s->cell[cell] != C_CHUTE_BOX) continue;
    int c = cell % GW, below = cell + GW, right = c + 1 < GW ? cell + 1 : -1;
    int on = below < GW * GH && s->cell[below] == C_BELT ? below : right >= 0 && s->cell[right] == C_BELT ? right : -1;
    if (on < 0) continue;
    chute *ch = &s->ch[s->nchutes];
    ch->belt = s->cell_belt[on], ch->box = (int16_t)cell, ch->timer = TICK_HZ + s->nchutes * n->drop_ticks;
    ch->jam_t = n->jam_max ? n->jam_min + rnd(s, n->jam_max - n->jam_min + 1) : 0;
    s->b[ch->belt].chute = s->nchutes;
    s->nchutes++;
  }
  s->shop_t = n->shop_ticks;
  /* the elves start on the floor in the front middle, facing the back */
  static const float SX[MAXP] = { -2.4f, 2.4f, -0.8f, 0.8f };
  for (int i = 0; i < s->players; i++) {
    elf *e = &s->e[i];
    e->on = true, e->hold = -1, e->target = -1, e->target_toy = -1;
    e->x = SX[i], e->z = 2.0f + (i >= 2 ? 0.0f : 0.0f);
    int cell = sim_cell_at(e->x, e->z);
    for (int tries = 0; sim_solid(s, cell) && tries < GH; tries++) e->z -= 1, cell = sim_cell_at(e->x, e->z);
    e->fx = 0, e->fz = -1;
  }
  for (int k = 0; k < MAXORD; k++) s->o[k].live = false;
  new_order(s);
  new_order(s);
  new_order(s);
  s->order_t = n->order_ticks;
  s->ev_n = 0;
  hash_state(s);
}

const char *sim_award_name(int a) {
  static const char *const N[AWARD_KINDS] = { "Hammer Hero", "Paint Pro", "Wrap Star", "Sleigh Loader", "Chute Fixer", "Busy Helper" };
  return a >= 0 && a < AWARD_KINDS ? N[a] : "";
}
const char *sim_toy_name(int k) {
  static const char *const N[TOY_KINDS] = { "train", "teddy", "car", "rocket" };
  return k >= 0 && k < TOY_KINDS ? N[k] : "";
}
