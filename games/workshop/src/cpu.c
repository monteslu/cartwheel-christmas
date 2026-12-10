/* workshop's computer elves, and the cue a person's elf shows (game.h).
 *
 * One planner: for what an elf holds, the next place it goes (a toy's road: bench, booth, wrap table, sleigh); empty
 * handed, the most useful toy to fetch or work on (a jammed chute first, then the toy nearest the sleigh). The elves
 * claim what they go for, so two never go for one toy, and a place another elf stands by or is headed next to costs
 * more, so they spread over the benches and tables instead of bunching at one. A path is a breadth-first walk over the
 * floor cells. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

bool cpu_no_spread;                                /* the rules test's control: elves that never spread out */
static int claim[MAXP] = { -1, -1, -1, -1 };      /* the cell each computer elf is going for */
static int claim_toy[MAXP] = { -1, -1, -1, -1 };

void cpu_reset(cpu_mem *m, int me, uint32_t seed) {
  memset(m, 0, sizeof *m);
  m->goal_cell = m->stand_cell = m->last_cell = -1;
  m->rng = seed * 747796405u + 2891336453u * (uint32_t)(me + 1);
  if (me >= 0 && me < MAXP) claim[me] = claim_toy[me] = -1;
}
static uint32_t crand(cpu_mem *m) {
  uint32_t x = m->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return m->rng = x ? x : 1;
}

/* ── paths ── */
static int dist[GW * GH], from[GW * GH];
static void bfs(const sim *s, int start) {
  int q[GW * GH], h = 0, t = 0;
  for (int c = 0; c < GW * GH; c++) dist[c] = -1, from[c] = -1;
  if (start < 0) return;
  dist[start] = 0, q[t++] = start;
  while (h < t) {
    int c = q[h++], cc = c % GW, cr = c / GW;
    static const int DC[4] = { 1, -1, 0, 0 }, DR[4] = { 0, 0, 1, -1 };
    for (int d = 0; d < 4; d++) {
      int nc = cc + DC[d], nr = cr + DR[d];
      if (nc < 0 || nr < 0 || nc >= GW || nr >= GH) continue;
      int n = cell_of(nc, nr);
      if (dist[n] >= 0 || sim_solid(s, n)) continue;
      dist[n] = dist[c] + 1, from[n] = c, q[t++] = n;
    }
  }
}
/* the nearest floor cell beside `cell` (4 ways) by the last bfs; its distance (-1 none) */
static int stand_for(int cell, int *stand) {
  int cc = cell % GW, cr = cell / GW, best = -1;
  static const int DC[4] = { 0, 0, -1, 1 }, DR[4] = { 1, -1, 0, 0 };
  for (int d = 0; d < 4; d++) {
    int nc = cc + DC[d], nr = cr + DR[d];
    if (nc < 0 || nr < 0 || nc >= GW || nr >= GH) continue;
    int n = cell_of(nc, nr);
    if (dist[n] >= 0 && (best < 0 || dist[n] < dist[best])) best = n;
  }
  if (stand) *stand = best;
  return best < 0 ? -1 : dist[best];
}
int cpu_path(const sim *s, int from_cell, int cell, int *next_cell) {
  bfs(s, from_cell);
  int stand;
  if (stand_for(cell, &stand) < 0) return -1;
  int c = stand;
  while (from[c] >= 0 && from[c] != from_cell) c = from[c];
  if (next_cell) *next_cell = c;
  return stand;
}

/* ── the plan ── */
#define CROWD_COST 3 /* a step's worth of path per other elf at a place: a free bench a few steps further wins */
/* the other elves at a place: standing next to where elf me would stand to act on cell, or headed for a cell beside it */
static int crowd_at(const sim *s, int me, int cell) {
  int stand;
  if (cpu_no_spread || stand_for(cell, &stand) < 0) return 0;
  int sc = stand % GW, sr = stand / GW, tc = cell % GW, tr = cell / GW, n = 0;
  for (int i = 0; i < s->players; i++) {
    if (i == me || !s->e[i].on) continue;
    int c = sim_cell_at(s->e[i].x, s->e[i].z);
    bool near = c >= 0 && abs(c % GW - sc) <= 1 && abs(c / GW - sr) <= 1;
    if (!near && claim[i] >= 0 && claim[i] != cell) near = abs(claim[i] % GW - tc) <= 1 && abs(claim[i] / GW - tr) <= 1;
    n += near;
  }
  return n;
}
static bool claimed(int me, int cell, int toy) {
  for (int i = 0; i < MAXP; i++)
    if (i != me && ((cell >= 0 && claim[i] == cell) || (toy >= 0 && claim_toy[i] == toy))) return true;
  return false;
}
static bool worked_by_other(const sim *s, int me, int cell) {
  for (int i = 0; i < s->players; i++)
    if (i != me && s->e[i].on && s->e[i].target == cell && s->e[i].work_t > 0) return true;
  return false;
}
/* the cell a toy is to be reached at */
static int toy_cell(const sim *s, int t) {
  const toy *y = &s->t[t];
  if (y->at == AT_CELL) return y->cell;
  if (y->at == AT_BOOTH) return s->shop_move ? -1 : (s->shop_bay ? s->bo[(int)y->who].cell_b : s->bo[(int)y->who].cell_a);
  if (y->at == AT_BELT) {
    const belt *b = &s->b[(int)y->who];
    int k = (int)(y->s);
    if (k < 0) k = 0;
    if (k >= b->n) k = b->n - 1;
    return b->cell[k];
  }
  return -1;
}
/* a toy on a belt that is still riding (not yet at its end): worth waiting for only when near the end */
static bool belt_moving(const sim *s, int t) {
  const toy *y = &s->t[t];
  if (y->at != AT_BELT) return false;
  const belt *b = &s->b[(int)y->who];
  float end = b->flipped ? 0.5f : (float)b->n - 0.5f;
  return fabsf(y->s - end) > 0.05f;
}
/* the colour a built toy of this kind should be painted: an order no toy is on its way to yet */
static int wanted_color(const sim *s, int kind, int except_toy) {
  int best = -1, bestage = -1;
  for (int k = 0; k < MAXORD; k++) {
    if (!s->o[k].live || s->o[k].kind != kind) continue;
    int covered = 0, want = 0;
    for (int j = 0; j < MAXORD; j++)
      if (s->o[j].live && s->o[j].kind == kind && s->o[j].color == s->o[k].color) want++;
    for (int t = 0; t < MAXI; t++)
      if (t != except_toy && s->t[t].live && s->t[t].kind == kind && s->t[t].stage >= STG_PAINTED && s->t[t].color == s->o[k].color) covered++;
    for (int b = 0; b < s->nbooths; b++)
      if (s->bo[b].toy >= 0 && s->bo[b].toy != except_toy && s->t[s->bo[b].toy].kind == kind && s->bo[b].color == s->o[k].color && s->t[s->bo[b].toy].stage != STG_PAINTED) covered++;
    if (covered < want && s->o[k].age > bestage) bestage = s->o[k].age, best = s->o[k].color;
  }
  return best;
}
static int booth_cell(const sim *s, int b) { return s->shop_bay ? s->bo[b].cell_b : s->bo[b].cell_a; }
/* somewhere for a toy to go next now (a free bench, booth of a wanted colour, wrap table; the sleigh always) */
static bool has_dest(const sim *s, int t) {
  const toy *y = &s->t[t];
  if (y->stage == STG_WRAPPED) return true;
  if (y->stage == STG_PAINTED) {
    for (int c = 0; c < GW * GH; c++) if (s->cell[c] == C_WRAP && s->cell_toy[c] < 0) return true;
    return false;
  }
  if (y->stage == STG_BUILT) {
    int col = wanted_color(s, y->kind, t);
    for (int b = 0; b < s->nbooths; b++) if (s->bo[b].toy < 0 && (col < 0 || s->bo[b].color == col)) return true;
    return false;
  }
  for (int c = 0; c < GW * GH; c++) if (s->cell[c] == C_BENCH && s->cell_toy[c] < 0) return true;
  return false;
}

/* the best cell for elf me to act on now and the act; the toy (grab) */
static int plan(const sim *s, int me, int *act, int *toy_out, bool claims) {
  const elf *e = &s->e[me];
  *act = ACT_NONE, *toy_out = -1;
  int best = -1, bestc = 1 << 30;
#define TRY(cell_, act_, toy_, cost_) do { \
    int _c = (cell_); \
    if (_c >= 0 && !(claims && claimed(me, _c, (toy_)))) { \
      int _d = stand_for(_c, NULL); \
      if (_d >= 0 && (_d += (cost_) + CROWD_COST * crowd_at(s, me, _c)) < bestc) bestc = _d, best = _c, *act = (act_), *toy_out = (toy_); \
    } } while (0)
  if (e->hold >= 0) {
    const toy *h = &s->t[e->hold];
    if (h->stage == STG_WRAPPED) {
      for (int k = 0; k < s->nsleigh; k++) TRY(s->sleigh[k], ACT_PUT, -1, 0);
    } else if (h->stage == STG_PAINTED) {
      for (int c = 0; c < GW * GH; c++) if (s->cell[c] == C_WRAP && s->cell_toy[c] < 0) TRY(c, ACT_PUT, -1, 0);
    } else if (h->stage == STG_BUILT) {
      int col = wanted_color(s, h->kind, e->hold);
      for (int b = 0; b < s->nbooths; b++)
        if (!s->shop_move && s->bo[b].toy < 0 && (col < 0 || s->bo[b].color == col)) TRY(booth_cell(s, b), ACT_PUT, -1, 0);
    } else {
      for (int c = 0; c < GW * GH; c++) if (s->cell[c] == C_BENCH && s->cell_toy[c] < 0) TRY(c, ACT_PUT, -1, 0);
    }
    if (best < 0) /* nowhere for it yet: a free counter near */
      for (int c = 0; c < GW * GH; c++) if (s->cell[c] == C_COUNTER && s->cell_toy[c] < 0) TRY(c, ACT_PUT, -1, 6);
    return best;
  }
  for (int k = 0; k < s->nchutes; k++)
    if (s->ch[k].jammed) TRY(s->ch[k].box, ACT_WORK, -1, -4);
  for (int t = 0; t < MAXI; t++) {
    const toy *y = &s->t[t];
    if (!y->live || y->at == AT_HAND) continue;
    int cell = toy_cell(s, t);
    if (cell < 0) continue;
    int cost = 0;
    switch (y->stage) {
    case STG_WRAPPED: cost = -6; break;
    case STG_PAINTED:
      if (y->at == AT_CELL && s->cell[cell] == C_WRAP) {
        if (!worked_by_other(s, me, cell)) TRY(cell, ACT_WORK, t, -5);
        continue;
      }
      if (y->at == AT_BOOTH && s->bo[(int)y->who].color != y->color) continue; /* being painted again */
      cost = -4;
      break;
    case STG_BUILT:
      if (y->at == AT_BOOTH) continue; /* in the booth, painting */
      cost = -2;
      break;
    default:
      if (y->at == AT_CELL && s->cell[cell] == C_BENCH) {
        if (!worked_by_other(s, me, cell)) TRY(cell, ACT_WORK, t, -3);
        continue;
      }
      cost = belt_moving(s, t) ? 4 : 0;
      break;
    }
    if (y->at == AT_CELL && s->cell[cell] == C_COUNTER && !has_dest(s, t)) continue; /* it waits there for room */
    TRY(cell, ACT_GRAB, t, cost);
  }
#undef TRY
  return best;
}

int cpu_cue(const sim *s, int me, int *act, bool keep) {
  int tg;
  bfs(s, sim_cell_at(s->e[me].x, s->e[me].z));
  claim[me] = claim_toy[me] = -1;
  int c = plan(s, me, act, &tg, true);
  /* a person's next place is theirs: the computer elves leave it to them */
  if (keep) claim[me] = c, claim_toy[me] = tg;
  return c;
}

static ws_input steer_to(const sim *s, int me, float tx, float tz, float speed) {
  const elf *e = &s->e[me];
  float dx = tx - e->x, dz = tz - e->z, d = sqrtf(dx * dx + dz * dz);
  ws_input in = { 0 };
  if (d > 0.02f) {
    float k = d < 0.3f ? d / 0.3f : 1;
    in.mx = dx / d * speed * k, in.mz = dz / d * speed * k;
  }
  return in;
}

ws_input cpu_think(const sim *s, int me, int level, cpu_mem *m) {
  static const int THINK[3] = { 16, 8, 3 };
  static const float SPEED[3] = { 0.62f, 0.85f, 1.0f };
  const elf *e = &s->e[me];
  if (level < 0) level = 0;
  if (level > 2) level = 2;
  ws_input in = m->held;
  in.grab = false, in.dash = false;
  if (s->state != ST_PLAY) { in.mx = in.mz = 0, in.work = false; m->held = in; return in; }
  int here = sim_cell_at(e->x, e->z);
  /* acting: what it came for is in reach */
  if (m->goal_cell >= 0 && e->target == m->goal_cell) {
    if (m->goal_act == ACT_WORK && e->target_act == ACT_WORK) {
      in.work = true, in.mx = in.mz = 0;
      m->held = in;
      return in;
    }
    if ((m->goal_act == ACT_GRAB || m->goal_act == ACT_PUT) && (e->target_act == ACT_GRAB || e->target_act == ACT_PUT || e->target_act == ACT_WORK)) {
      bool ok = (m->goal_act == ACT_PUT) == (e->hold >= 0);
      if (ok && (s->tick + me) % 2 == 0) {
        in.grab = true, in.mx = in.mz = 0, in.work = false;
        m->next_think = s->tick + 2;
        m->held = (ws_input){ 0 };
        return in;
      }
    }
  }
  if (s->tick < m->next_think) return in;
  m->next_think = s->tick + THINK[level] + (level == 0 && crand(m) % 9 == 0 ? 40 : 0);
  in.work = false;
  bfs(s, here);
  int act, tg;
  claim[me] = claim_toy[me] = -1;
  int goal = plan(s, me, &act, &tg, true);
  m->goal_cell = goal, m->goal_act = act;
  claim[me] = goal, claim_toy[me] = tg;
  if (goal < 0) {
    /* nothing to do: wait where it is, a step away from any elf close by (never a bunch of idle elves) */
    in.mx = in.mz = 0;
    for (int j = 0; j < s->players && !cpu_no_spread; j++) {
      if (j == me || !s->e[j].on) continue;
      float dx = e->x - s->e[j].x, dz = e->z - s->e[j].z, d = sqrtf(dx * dx + dz * dz);
      if (d >= 1.2f) continue;
      if (d < 1e-3f) dx = me < j ? 1.0f : -1.0f, dz = 0, d = 1;
      in.mx = dx / d * SPEED[level] * 0.6f, in.mz = dz / d * SPEED[level] * 0.6f;
      m->next_think = s->tick + 6;
      break;
    }
    m->held = in;
    return in;
  }
  int stand, next;
  stand = cpu_path(s, here, goal, &next);
  if (stand < 0) { m->held = (ws_input){ 0 }; return m->held; }
  float spd = SPEED[level];
  if (stand == here) {
    /* at the stand cell: lean toward the goal to face it (the cell's box stops the elf) */
    in = steer_to(s, me, cell_x(goal), cell_z(goal), spd);
  } else {
    /* along the path: aim at the next cell's middle, or straight for the stand cell when it is in the open */
    in = steer_to(s, me, cell_x(next), cell_z(next), spd);
    if (level == 2 && dist[stand] > 5 && e->dash_cool == 0 && crand(m) % 4 == 0) in.dash = true;
  }
  /* another elf in the way ahead: step round it (each to its own right, so two meeting head on pass) */
  float il = sqrtf(in.mx * in.mx + in.mz * in.mz);
  if (il > 0.1f)
    for (int j = 0; j < s->players; j++) {
      if (j == me || !s->e[j].on) continue;
      float dx = s->e[j].x - e->x, dz = s->e[j].z - e->z, d = sqrtf(dx * dx + dz * dz);
      if (d > 0.95f || d < 1e-3f) continue;
      if ((dx * in.mx + dz * in.mz) / (d * il) < 0.4f) continue;
      float px = -in.mz / il, pz = in.mx / il; /* its right */
      in.mx = in.mx * 0.5f + px * spd * 0.9f, in.mz = in.mz * 0.5f + pz * spd * 0.9f;
      break;
    }
  /* stuck in one cell for two seconds while it means to go: a step aside, then on */
  if (here != m->last_cell) m->stuck = s->tick, m->last_cell = here;
  else if (stand != here && s->tick - m->stuck > 2 * TICK_HZ) {
    in.mx = (crand(m) % 2 ? 1.0f : -1.0f) * spd, in.mz = (crand(m) % 2 ? 1.0f : -1.0f) * spd;
    m->stuck = s->tick - TICK_HZ;
    m->next_think = s->tick + 20;
  }
  m->held = in;
  m->held.grab = m->held.dash = false;
  return in;
}
