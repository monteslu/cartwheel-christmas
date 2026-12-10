/* gingerbread's simulation (sim.h). Deterministic: Box2D steps on one thread; every trig call is Box2D's or the
 * engine's own (cw_sin and friends); the only randomness is the round's seed. */
#include "sim.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/math.h"

/* the pieces: outlines, materials. Gingerbread grips (friction 0.85), a peppermint rolls. */
const piece_def PIECE[PK_COUNT] = {
  [PK_WALL] = { "wall", 0, 0.15f, 0.62f, 0, { { 0 } }, 0.02f, 1.0f, 1.1f, 0.0f, 0, 0.95f, 2 },
  [PK_SLAB] = { "slab", 0, 1.15f, 0.13f, 0, { { 0 } }, 0.02f, 1.0f, 1.1f, 0.0f, 0, 1.15f, 2 },
  [PK_ROOF] = { "roof", 1, 0, 0, 3, { { -1.3f, -0.33f }, { 1.3f, -0.33f }, { 0, 0.72f } }, 0.03f, 0.8f, 0.7f, 0.0f, 0, 1.25f, 4 },
  [PK_BRICK] = { "brick", 0, 0.3f, 0.3f, 0, { { 0 } }, 0.03f, 1.0f, 1.1f, 0.0f, 0, 0.6f, 1 },
  [PK_GUMDROP] = { "gumdrop", 1, 0, 0, 7, { { -0.22f, -0.09f }, { 0.22f, -0.09f }, { 0.19f, 0.03f }, { 0.11f, 0.12f }, { 0, 0.15f }, { -0.11f, 0.12f }, { -0.19f, 0.03f } },
                   0.02f, 0.9f, 1.0f, 0.0f, 0, 0.44f, 1 },
  [PK_MINT] = { "mint", 2, 0.2f, 0, 0, { { 0 } }, 0, 0.9f, 0.6f, 0.0f, 0.12f, 0.12f, 1 },
  [PK_CANE] = { "cane", 3, 0.075f, 0.42f, 0, { { 0 } }, 0, 0.7f, 0.6f, 0.05f, 0, 0.15f, 4 },
  [PK_ICING] = { "icing", 2, 0.22f, 0, 0, { { 0 } }, 0, 0.5f, 0.6f, 0.0f, 0, 0.3f, 1 },
};

static const float FALL[ROUNDS] = { 0.85f, 1.1f, 1.35f };
static const float ROUND_LEN[ROUNDS] = { 100, 95, 90 };
static const int PIECES[ROUNDS] = { 22, 24, 26 };
#define FAST_FALL 6.0f
#define STEER_SPEED 3.2f
#define COUNT_LEN 3.0f
#define SETTLE_LEN 3.5f
#define SPAWN_GAP 3.0f   /* a new piece appears this far over the house's top */
#define OFF_Y (-0.12f)   /* a piece whose lowest point drops under this is off the board */
/* the look-aheads all the elves may run in one tick (a frame's worth of thinking): past it an elf goes with the best plan it
 * has tried (its first look always runs) */
#define LOOKS_A_TICK 4
static int looks_left = LOOKS_A_TICK;

static uint32_t mix32(uint32_t h) {
  h ^= h >> 16, h *= 0x7feb352du, h ^= h >> 15, h *= 0x846ca68bu, h ^= h >> 16;
  return h;
}
static uint32_t rng_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return mix32(*s); }
static float rng01(uint32_t *s) { return (float)(rng_next(s) & 0xffffff) / 16777216.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* ── the round's piece order ─────────────────────────────────────────── */

static int candy_of(uint32_t r, int round) {
  if (round == 0) return r % 3 == 2 ? PK_MINT : PK_GUMDROP;
  int k = r % 5;
  return k < 2 ? PK_GUMDROP : k < 4 ? PK_CANE : PK_MINT;
}
int sim_order(uint32_t seed, int round, int i) {
  /* a storey and its candy at a time: two walls, a slab, candy; again; then a brick or a piping bag (a ceiling and the
   * roof end every tray: spawn) */
  uint32_t r = mix32(seed * 2654435761u ^ (uint32_t)round * 40503u ^ (uint32_t)i * 2246822519u);
  int cycle = i / 10, pos = i % 10;
  switch (pos) {
    case 0: case 1: case 5: case 6: return PK_WALL;
    case 2: case 7: return PK_SLAB;
    case 3: case 8: return candy_of(r, round);
    case 4: { int k = candy_of(r >> 5, round); return k == PK_CANE ? PK_GUMDROP : k; } /* (one cane a floor: it lies across the middle) */
    default: return cycle % 2 == 0 ? PK_ICING : PK_BRICK;
  }
}

/* ── shapes ──────────────────────────────────────────────────────────── */

static b2Rot rot_of(float a) { return b2MakeRot(a); }

int sim_outline(int kind, float x, float y, float a, float out[16][2]) {
  const piece_def *d = &PIECE[kind];
  float loc[16][2];
  int n = 0;
  if (d->shape == 0) {
    float s[4][2] = { { -d->hw, -d->hh }, { d->hw, -d->hh }, { d->hw, d->hh }, { -d->hw, d->hh } };
    memcpy(loc, s, sizeof s), n = 4;
  } else if (d->shape == 1) {
    for (int k = 0; k < d->n; k++) loc[k][0] = d->pts[k][0], loc[k][1] = d->pts[k][1];
    n = d->n;
  } else if (d->shape == 2) {
    for (int k = 0; k < 12; k++) { float s, c; cw_sincos((float)k * 0.5235988f, &s, &c); loc[k][0] = c * d->hw, loc[k][1] = s * d->hw; }
    n = 12;
  } else {
    for (int k = 0; k < 6; k++) { float s, c; cw_sincos((float)k * 0.6283185f, &s, &c); loc[k][0] = c * d->hw, loc[k][1] = d->hh + s * d->hw; }
    for (int k = 0; k < 6; k++) { float s, c; cw_sincos(3.1415927f + (float)k * 0.6283185f, &s, &c); loc[6 + k][0] = c * d->hw, loc[6 + k][1] = -d->hh + s * d->hw; }
    n = 12;
  }
  b2Rot q = rot_of(a);
  for (int k = 0; k < n; k++) {
    out[k][0] = x + q.c * loc[k][0] - q.s * loc[k][1];
    out[k][1] = y + q.s * loc[k][0] + q.c * loc[k][1];
  }
  return n;
}

/* the cast proxy of a piece at a pose (world points) */
static b2ShapeProxy proxy_of(int kind, float x, float y, float a) {
  const piece_def *d = &PIECE[kind];
  b2Rot q = rot_of(a);
  b2Vec2 p[8];
  int n = 0;
  float r = d->radius;
  if (d->shape == 0) {
    float s[4][2] = { { -d->hw, -d->hh }, { d->hw, -d->hh }, { d->hw, d->hh }, { -d->hw, d->hh } };
    for (int k = 0; k < 4; k++) p[n++] = (b2Vec2){ s[k][0] - (s[k][0] > 0 ? r : -r), s[k][1] - (s[k][1] > 0 ? r : -r) };
  } else if (d->shape == 1) {
    for (int k = 0; k < d->n; k++) p[n++] = (b2Vec2){ d->pts[k][0], d->pts[k][1] };
  } else if (d->shape == 2) {
    p[n++] = (b2Vec2){ 0, 0 }, r = d->hw;
  } else {
    p[n++] = (b2Vec2){ 0, -d->hh }, p[n++] = (b2Vec2){ 0, d->hh }, r = d->hw;
  }
  for (int k = 0; k < n; k++) {
    b2Vec2 v = p[k];
    p[k] = (b2Vec2){ x + q.c * v.x - q.s * v.y, y + q.s * v.x + q.c * v.y };
  }
  return b2MakeProxy(p, n, r);
}

typedef struct { float frac; b2ShapeId shape; } cast_hit;
static float cast_cb(b2ShapeId shape, b2Pos point, b2Vec2 normal, float fraction, void *ctx) {
  (void)point, (void)normal;
  cast_hit *h = ctx;
  if (fraction < h->frac) h->frac = fraction, h->shape = shape;
  return fraction;
}
static cast_hit cast(b2WorldId w, int kind, float x, float y, float a, float dx, float dy) {
  b2ShapeProxy pr = proxy_of(kind, x, y, a);
  cast_hit h = { 2.0f, b2_nullShapeId };
  b2World_CastShape(w, b2Pos_zero, &pr, (b2Vec2){ dx, dy }, b2DefaultQueryFilter(), cast_cb, &h);
  return h;
}
static bool ov_cb(b2ShapeId shape, void *ctx) { (void)shape; ++*(int *)ctx; return false; }
static bool overlaps(b2WorldId w, int kind, float x, float y, float a) {
  b2ShapeProxy pr = proxy_of(kind, x, y, a);
  int n = 0;
  b2World_OverlapShape(w, b2Pos_zero, &pr, b2DefaultQueryFilter(), ov_cb, &n);
  return n > 0;
}

/* user data on bodies: the slot + 1 (0 the plate and the counter) */
/* a body's slot (a search: a snapshot restored in place, as the computer elves' look-ahead does, keeps no user data) */
static int slot_of_body(const sim_board *bd, b2BodyId b) {
  if (B2_ID_EQUALS(b, bd->plate) || B2_ID_EQUALS(b, bd->counter)) return -1;
  int u = (int)(intptr_t)b2Body_GetUserData(b) - 1;
  if (u >= 0 && u < bd->n && B2_ID_EQUALS(bd->p[u].body, b)) return u;
  for (int i = 0; i < bd->n; i++)
    if ((bd->p[i].state == P_LIVE || bd->p[i].state == P_OFF) && B2_ID_EQUALS(bd->p[i].body, b)) return i;
  return -1;
}

static void make_body(sim_board *bd, int slot, float vx, float vy) {
  sim_piece *p = &bd->p[slot];
  const piece_def *d = &PIECE[p->kind];
  b2BodyDef def = b2DefaultBodyDef();
  def.type = b2_dynamicBody;
  def.position = (b2Pos){ p->x, p->y };
  def.rotation = rot_of(p->a);
  def.linearVelocity = (b2Vec2){ vx, vy };
  def.userData = (void *)(intptr_t)(slot + 1);
  def.angularDamping = 0.6f, def.linearDamping = 0.1f;
  p->body = b2CreateBody(bd->world, &def);
  b2ShapeDef sd = b2DefaultShapeDef();
  sd.density = d->density, sd.material.friction = d->friction, sd.material.restitution = d->restitution;
  sd.material.rollingResistance = d->rolling;
  if (d->shape == 0) {
    b2Polygon box = b2MakeRoundedBox(d->hw - d->radius, d->hh - d->radius, d->radius);
    b2CreatePolygonShape(p->body, &sd, &box);
  } else if (d->shape == 1) {
    b2Vec2 pts[8];
    for (int k = 0; k < d->n; k++) pts[k] = (b2Vec2){ d->pts[k][0], d->pts[k][1] };
    b2Hull hull = b2ComputeHull(pts, d->n);
    b2Polygon poly = b2MakePolygon(&hull, d->radius);
    b2CreatePolygonShape(p->body, &sd, &poly);
  } else if (d->shape == 2) {
    b2Circle c = { { 0, 0 }, d->hw };
    b2CreateCircleShape(p->body, &sd, &c);
  } else {
    b2Capsule c = { { 0, -d->hh }, { 0, d->hh }, d->hw };
    b2CreateCapsuleShape(p->body, &sd, &c);
  }
}

/* ── the round ───────────────────────────────────────────────────────── */

static void board_init(sim_board *bd, float half_w) {
  memset(bd, 0, sizeof *bd);
  bd->half_w = half_w;
  b2WorldDef wd = b2DefaultWorldDef();
  wd.gravity = (b2Vec2){ 0, -9.8f };
  wd.workerCount = 1;
  wd.enableSleep = true;
  wd.contactHertz = 30, wd.contactDampingRatio = 10;
  bd->world = b2CreateWorld(&wd);
  /* the cake board: kinematic, so the mixer can rattle it; the counter under it (pieces that fall off land there) */
  b2BodyDef pd = b2DefaultBodyDef();
  pd.type = getenv("GB_STATIC") ? b2_staticBody : b2_kinematicBody;
  pd.position = (b2Pos){ 0, -0.1f };
  bd->plate = b2CreateBody(bd->world, &pd);
  b2ShapeDef sd = b2DefaultShapeDef();
  sd.material.friction = 0.9f;
  b2Polygon top = b2MakeRoundedBox(half_w - 0.02f, 0.08f, 0.02f);
  b2CreatePolygonShape(bd->plate, &sd, &top);
  /* the piped border round the board's edge: a little lip that stops a piece sliding off its foot */
  for (int e = -1; e <= 1; e += 2) {
    b2Polygon lip = b2MakeOffsetRoundedBox(0.02f, 0.03f, (b2Vec2){ (float)e * (half_w - 0.03f), 0.1f + 0.01f }, b2Rot_identity, 0.02f);
    b2CreatePolygonShape(bd->plate, &sd, &lip);
  }
  b2BodyDef cd = b2DefaultBodyDef();
  cd.position = (b2Pos){ 0, -0.45f };
  bd->counter = b2CreateBody(bd->world, &cd);
  b2Polygon ct = b2MakeBox(half_w + 4.0f, 0.2f);
  sd.material.friction = 0.7f;
  b2CreatePolygonShape(bd->counter, &sd, &ct);
  for (int c = 0; c < PROFILE_N; c++) bd->profile[c] = 0;
}

void sim_round_free(sim_game *g) {
  for (int b = 0; b < BOARDS; b++)
    if (b2World_IsValid(g->b[b].world)) b2DestroyWorld(g->b[b].world);
  memset(g->b, 0, sizeof g->b);
}

void sim_round_init(sim_game *g, int mode, int round, int players, int cpu_level, bool cpu_fill, uint32_t seed) {
  sim_round_free(g);
  memset(g, 0, sizeof *g);
  g->mode = mode, g->round = round < 0 ? 0 : round >= ROUNDS ? ROUNDS - 1 : round, g->players = players < 1 ? 1 : players > SEATS ? SEATS : players;
  g->seed = seed;
  g->fall_speed = FALL[g->round];
  g->round_len = ROUND_LEN[g->round];
  g->time_left = g->round_len;
  g->state = R_COUNT;
  if (mode == MODE_TOGETHER) {
    g->boards = 1;
    g->seats = g->players == 1 ? 2 : g->players;
    board_init(&g->b[0], g->seats <= 2 ? 2.6f : 3.4f);
  } else {
    g->boards = cpu_fill ? BOARDS : g->players;
    g->seats = g->boards;
    for (int b = 0; b < g->boards; b++) board_init(&g->b[b], 1.5f);
  }
  for (int s = 0; s < g->seats; s++) {
    sim_seat *st = &g->s[s];
    st->board = mode == MODE_TOGETHER ? 0 : s;
    st->human = s < g->players;
    st->piece = -1;
    st->icing = 2;
    st->help_x = 99;
    st->left = mode == MODE_TOGETHER ? (PIECES[g->round] * 2 + g->seats - 1) / g->seats : PIECES[g->round];
    st->level = cpu_level;
    st->rng = mix32(seed ^ (uint32_t)(s + 1) * 0x9e3779b9u);
    st->wait = 0.2f + 0.15f * (float)s * (mode == MODE_TOGETHER);
    const sim_board *bd = &g->b[st->board];
    st->lane_x = mode == MODE_TOGETHER ? -bd->half_w + ((float)s + 0.5f) * 2 * bd->half_w / (float)g->seats : 0;
    st->next_kind = sim_order(seed, g->round, 0);
    st->kind_after = sim_order(seed, g->round, 1);
    st->next_index = 0;
  }
  g->mixer_next = 12.0f;
}

void sim_targets(const sim_game *g, float height[3], int candy[3]) {
  static const float H[ROUNDS][3] = { { 1.4f, 2.5f, 3.6f }, { 1.8f, 3.0f, 4.2f }, { 2.2f, 3.5f, 4.8f } };
  static const int C[ROUNDS][3] = { { 1, 3, 5 }, { 2, 4, 6 }, { 2, 5, 8 } };
  float hm = g->mode == MODE_TOGETHER ? 1.2f : 1.0f;
  int cm = g->mode == MODE_TOGETHER ? (g->seats + 1) / 2 : 1;
  for (int k = 0; k < 3; k++) height[k] = H[g->round][k] * hm, candy[k] = C[g->round][k] * cm;
}

int sim_col(const sim_board *b, float x) {
  float x0 = -b->half_w - 0.6f, x1 = b->half_w + 0.6f;
  int c = (int)floorf((x - x0) / (x1 - x0) * (float)PROFILE_N);
  return c < 0 ? 0 : c >= PROFILE_N ? PROFILE_N - 1 : c;
}
float sim_col_x(const sim_board *b, int c) {
  float x0 = -b->half_w - 0.6f, x1 = b->half_w + 0.6f;
  return x0 + ((float)c + 0.5f) * (x1 - x0) / (float)PROFILE_N;
}

static void profile_update(sim_board *bd) {
  for (int c = 0; c < PROFILE_N; c++) {
    float x = sim_col_x(bd, c);
    b2RayResult r = b2World_CastRayClosest(bd->world, (b2Pos){ x, 40 }, (b2Vec2){ 0, -41 }, b2DefaultQueryFilter());
    bd->profile[c] = r.hit ? (float)r.point.y : -0.3f;
    int o = r.hit ? slot_of_body(bd, b2Shape_GetBody(r.shapeId)) : -1;
    bd->profile_candy[c] = o >= 0 && PK_CANDY(bd->p[o].kind);
  }
}

/* the steered piece's next kind for a seat (the round's order; a roof when time runs short and the house has none) */
static int next_for(sim_game *g, sim_seat *st) {
  int i = g->mode == MODE_TOGETHER ? g->shared_index++ : st->next_index++;
  (void)st;
  return sim_order(g->seed, g->round, i);
}

static int free_slot(sim_board *bd) {
  for (int i = 0; i < MAX_PIECES; i++)
    if (bd->p[i].state == P_FREE) { if (i >= bd->n) bd->n = i + 1; return i; }
  return -1;
}

static uint32_t g_piece_id;
static void spawn(sim_game *g, int s) {
  sim_seat *st = &g->s[s];
  sim_board *bd = &g->b[st->board];
  int slot = free_slot(bd);
  if (slot < 0) { st->wait = 0.5f; return; }
  sim_piece *p = &bd->p[slot];
  memset(p, 0, sizeof *p);
  p->kind = st->next_kind;
  st->next_kind = st->kind_after;
  st->kind_after = next_for(g, st);
  /* the roof: the last piece of every tray (shown in the preview as it comes), and in the last 20 s a roof to a house
   * with none */
  if (st->left - 1 == 2 && (g->mode == MODE_CONTEST || s == 0)) st->next_kind = PK_SLAB;
  if (st->left - 1 == 1 && (g->mode == MODE_CONTEST || s == 0)) st->next_kind = PK_ROOF;
  if (g->time_left < 20 && !bd->roof_on_top && st->next_kind != PK_ROOF && st->roofs_placed == 0) st->next_kind = PK_ROOF;
  p->state = P_FALLING, p->seat = s;
  p->variant = (int)(rng_next(&st->rng) % 4);
  p->x = st->lane_x, p->y = fmaxf(3.4f, bd->top + SPAWN_GAP);
  p->a = 0, p->turn = 0;
  p->px = p->x, p->py = p->y, p->pa = p->a;
  p->id = ++g_piece_id;
  st->piece = slot;
  st->left--;
  st->think = 0;
  st->events |= EV_SPAWN;
}

static void land(sim_game *g, int s, cast_hit hit) {
  sim_seat *st = &g->s[s];
  sim_board *bd = &g->b[st->board];
  sim_piece *p = &bd->p[st->piece];
  st->piece = -1;
  st->wait = 0.45f;
  if (p->kind == PK_ICING) {
    /* caught when it touches the house or the board; on the counter it is gone */
    b2BodyId hb = b2Shape_GetBody(hit.shape);
    int other = slot_of_body(bd, hb);
    bool caught = B2_ID_EQUALS(hb, bd->plate) || (other >= 0 && bd->p[other].state == P_LIVE && bd->p[other].on_house);
    if (caught) st->icing = st->icing < 9 ? st->icing + 1 : 9, st->events |= EV_ICING_GOT;
    else st->events |= EV_ICING_MISS;
    p->state = P_FREE;
    return;
  }
  float vy = -fminf(g->fall_speed, 2.5f);
  make_body(bd, (int)(p - bd->p), p->vx * 0.25f, vy);
  p->state = P_LIVE;
  p->age = 0;
  st->placed++, bd->placed++;
  if (PK_CANDY(p->kind)) st->candy_placed++, st->events |= EV_CANDY;
  if (p->kind == PK_ROOF) st->roofs_placed++, st->events |= EV_ROOF;
  st->events |= EV_LAND;
}

static void steer(sim_game *g, int s, const sim_input *in, float dt) {
  sim_seat *st = &g->s[s];
  sim_board *bd = &g->b[st->board];
  sim_piece *p = &bd->p[st->piece];
  const piece_def *d = &PIECE[p->kind];
  p->px = p->x, p->py = p->y, p->pa = p->a;
  /* turning: a quarter at a press, refused where it would cut into the house */
  int dturn = (in->turn_r ? 1 : 0) - (in->turn_l ? 1 : 0);
  if (dturn && d->turns > 1) {
    int nt = (p->turn + dturn + 4) % 4;
    float na = (float)nt * 1.5707964f;
    if (!overlaps(bd->world, p->kind, p->x, p->y, na)) p->turn = nt, p->a = na, st->events |= EV_TURN;
  }
  float target = clampf(in->steer, -1, 1) * STEER_SPEED;
  /* the builder's help: let go within a hand's width of the good spot and the piece eases onto it */
  if (st->human && st->help_x < 90 && in->steer == 0 && fabsf(st->help_x - p->x) < 0.25f) target = clampf((st->help_x - p->x) * 6, -1.2f, 1.2f);
  p->vx += (target - p->vx) * fminf(1, dt * 14);
  float lim = bd->half_w + 0.7f, dx = p->vx * dt;
  if (p->x + dx > lim) dx = lim - p->x, p->vx = 0;
  if (p->x + dx < -lim) dx = -lim - p->x, p->vx = 0;
  if (fabsf(dx) > 1e-6f) {
    cast_hit h = cast(bd->world, p->kind, p->x, p->y, p->a, dx, 0);
    if (h.frac <= 1) dx *= fmaxf(0, h.frac - 0.02f), p->vx = 0;
    p->x += dx;
  }
  bool idle = in->steer == 0 && !in->fast && !in->turn_l && !in->turn_r;
  float dy = -(in->fast ? FAST_FALL : g->hold_idle && st->human && idle ? 0.0f : g->fall_speed) * dt;
  cast_hit h = cast(bd->world, p->kind, p->x, p->y, p->a, 0, dy);
  if (h.frac <= 1) {
    p->y += dy * fmaxf(0, h.frac - 0.01f);
    land(g, s, h);
    return;
  }
  p->y += dy;
}

/* icing: every piece of the house welded to what it touches (the board too); slightly springy, so it still sways */
static bool welded(b2BodyId a, b2BodyId b) {
  b2JointId j[32];
  int n = b2Body_GetJoints(a, j, 32);
  for (int k = 0; k < n; k++) {
    b2BodyId x = b2Joint_GetBodyA(j[k]), y = b2Joint_GetBodyB(j[k]);
    if ((B2_ID_EQUALS(x, a) && B2_ID_EQUALS(y, b)) || (B2_ID_EQUALS(x, b) && B2_ID_EQUALS(y, a))) return true;
  }
  return false;
}
static int ice(sim_board *bd) {
  int made = 0;
  b2ContactData cd[24];
  for (int i = 0; i < bd->n; i++) {
    sim_piece *p = &bd->p[i];
    if (p->state != P_LIVE || !p->on_house) continue;
    int n = b2Body_GetContactData(p->body, cd, 24);
    for (int k = 0; k < n; k++) {
      if (cd[k].manifold.pointCount < 1) continue;
      b2BodyId a = b2Shape_GetBody(cd[k].shapeIdA), b = b2Shape_GetBody(cd[k].shapeIdB);
      b2BodyId other = B2_ID_EQUALS(a, p->body) ? b : a;
      if (B2_ID_EQUALS(other, bd->counter)) continue;
      int o = slot_of_body(bd, other);
      if (o >= 0 && (bd->p[o].state != P_LIVE || !bd->p[o].on_house)) continue;
      if (o >= 0 && o < i && bd->p[o].on_house) continue; /* each pair once (the lower slot makes it) */
      if (welded(p->body, other)) continue;
      b2Pos anchor = b2OffsetPos(b2Body_GetWorldCenter(a), cd[k].manifold.points[0].anchorA);
      b2WeldJointDef wj = b2DefaultWeldJointDef();
      wj.base.bodyIdA = p->body, wj.base.bodyIdB = other;
      b2Rot qa = b2Body_GetRotation(p->body), qb = b2Body_GetRotation(other);
      wj.base.localFrameA = (b2Transform){ b2Body_GetLocalPoint(p->body, anchor), b2InvMulRot(qa, b2Rot_identity) };
      wj.base.localFrameB = (b2Transform){ b2Body_GetLocalPoint(other, anchor), b2InvMulRot(qb, b2Rot_identity) };
      wj.linearHertz = 0, wj.angularHertz = 6, wj.angularDampingRatio = 0.6f;
      wj.base.collideConnected = true; /* the contact stays: the house is still walked through its contacts */
      b2CreateWeldJoint(bd->world, &wj);
      p->iced = true;
      if (o >= 0) bd->p[o].iced = true;
      made++;
    }
  }
  return made;
}

/* the house: pieces joined to the board through touching contacts (a breadth-first walk from the plate) */
static void survey(sim_game *g, sim_board *bd, bool profile) {
  int q[MAX_PIECES], qn = 0;
  bool adj_plate[MAX_PIECES] = { 0 };
  b2ContactData cd[24];
  static uint64_t adj[MAX_PIECES][2];
  memset(adj, 0, sizeof adj);
  for (int i = 0; i < bd->n; i++) {
    sim_piece *p = &bd->p[i];
    p->on_house = false;
    if (p->state != P_LIVE) continue;
    int n = b2Body_GetContactData(p->body, cd, 24);
    for (int k = 0; k < n; k++) {
      if (cd[k].manifold.pointCount < 1) continue;
      b2BodyId a = b2Shape_GetBody(cd[k].shapeIdA), b = b2Shape_GetBody(cd[k].shapeIdB);
      b2BodyId other = B2_ID_EQUALS(a, p->body) ? b : a;
      if (B2_ID_EQUALS(other, bd->plate)) adj_plate[i] = true;
      int o = slot_of_body(bd, other);
      if (o >= 0 && o < MAX_PIECES) adj[i][o >> 6] |= 1ull << (o & 63), adj[o][i >> 6] |= 1ull << (i & 63);
    }
  }
  for (int i = 0; i < bd->n; i++)
    if (adj_plate[i] && bd->p[i].state == P_LIVE) bd->p[i].on_house = true, q[qn++] = i;
  for (int h = 0; h < qn; h++) {
    int i = q[h];
    for (int o = 0; o < bd->n; o++)
      if ((adj[i][o >> 6] >> (o & 63)) & 1 && bd->p[o].state == P_LIVE && !bd->p[o].on_house) bd->p[o].on_house = true, q[qn++] = o;
  }
  bd->height = 0, bd->top = 0, bd->candy = 0, bd->walls_up = 0;
  int top_i = -1;
  float top_y = -1;
  float base_x = 0, base_n = 0;
  for (int i = 0; i < bd->n; i++) {
    sim_piece *p = &bd->p[i];
    if (p->state != P_LIVE) continue;
    b2AABB bb = b2Body_ComputeBounds(p->body);
    if (bb.upperBound.y > bd->top) bd->top = bb.upperBound.y;
    if (!p->on_house) continue;
    if (bb.upperBound.y > bd->height) bd->height = bb.upperBound.y;
    if (bb.upperBound.y > top_y) top_y = bb.upperBound.y, top_i = i;
    if (bb.lowerBound.y < 0.1f) base_x += p->x, base_n++;
    if (PK_CANDY(p->kind) && p->age > 0.5f) bd->candy++;
    if (p->kind == PK_WALL) {
      float a = fmodf(fabsf(p->a), 3.1415927f);
      if (a < 0.26f || a > 3.1415927f - 0.26f) bd->walls_up++;
    }
  }
  for (int s = 0; s < g->seats; s++) {
    const sim_seat *st = &g->s[s];
    if (st->piece >= 0 && &g->b[st->board] == bd) {
      float t = bd->p[st->piece].y + 0.7f;
      (void)t;
    }
  }
  bd->roof_on_top = false, bd->lean = 0;
  if (top_i >= 0) {
    const sim_piece *t = &bd->p[top_i];
    float a = fmodf(fabsf(t->a), 6.2831853f);
    if (a > 3.1415927f) a = 6.2831853f - a;
    bd->roof_on_top = t->kind == PK_ROOF && a < 0.35f;
    if (base_n > 0) bd->lean = fabsf(t->x - base_x / base_n);
  }
  if (profile) profile_update(bd);
}

static void mixer_tick(sim_game *g, float dt) {
  if (g->round < 2 || g->state != R_PLAY) return;
  if (!g->mixer_on && g->time >= g->mixer_next && g->time_left > 6) {
    g->mixer_on = 1, g->mixer_t = 0;
    for (int s = 0; s < g->seats; s++) g->s[s].events |= EV_MIXER_WARN;
  }
  if (!g->mixer_on) return;
  g->mixer_t += dt;
  if (g->mixer_on == 1 && g->mixer_t >= 2.0f) {
    g->mixer_on = 2, g->mixer_t = 0;
    for (int b = 0; b < g->boards; b++)
      for (int i = 0; i < g->b[b].n; i++)
        if (g->b[b].p[i].state == P_LIVE) b2Body_SetAwake(g->b[b].p[i].body, true);
    for (int s = 0; s < g->seats; s++) g->s[s].events |= EV_MIXER;
  }
  if (g->mixer_on == 2) {
    const float A = 0.035f, W = 6.2831853f * 3.0f, LEN = 2.0f;
    float t = g->mixer_t, env = t < 0.3f ? t / 0.3f : t > LEN - 0.3f ? fmaxf(0, (LEN - t) / 0.3f) : 1;
    for (int b = 0; b < g->boards; b++) {
      sim_board *bd = &g->b[b];
      float v = A * W * cw_cos(W * t) * env;
      if (t >= LEN) v = 0;
      bd->plate_v = v;
      b2Body_SetLinearVelocity(bd->plate, (b2Vec2){ v, 0 });
    }
    if (t >= LEN) {
      g->mixer_on = 0;
      g->mixer_next = g->time + 15.0f + 4.0f * (float)(mix32(g->seed ^ (uint32_t)(g->time * 10)) % 100) / 100.0f;
      for (int b = 0; b < g->boards; b++) g->b[b].plate_v = 0;
    }
  }
}

void sim_tick(sim_game *g, const sim_input in_people[SEATS]) {
  float dt = TICK;
  looks_left = LOOKS_A_TICK;
  g->ticks++;
  for (int s = 0; s < g->seats; s++) g->s[s].events = 0;
  for (int b = 0; b < g->boards; b++) g->b[b].events = 0;
  if (g->state == R_COUNT) {
    g->count_t += dt;
    if (g->count_t >= COUNT_LEN) g->state = R_PLAY;
  } else if (g->state == R_PLAY) {
    g->time += dt, g->time_left -= dt;
    /* every tray empty and nothing in the air: the round is built */
    bool built = true;
    for (int s = 0; s < g->seats; s++) built = built && g->s[s].left == 0 && g->s[s].piece < 0;
    if (built && g->seats > 0 && g->time > 1 && !g->stay) g->time_left = 0;
    if (g->time_left <= 0) {
      g->time_left = 0, g->state = R_SETTLE, g->settle_t = 0;
      /* hands off: the pieces still in the air go */
      for (int s = 0; s < g->seats; s++) {
        sim_seat *st = &g->s[s];
        if (st->piece >= 0) g->b[st->board].p[st->piece].state = P_FREE, st->piece = -1;
      }
    }
  } else if (g->state == R_SETTLE) {
    g->settle_t += dt;
    if (g->settle_t >= SETTLE_LEN) g->state = R_DONE;
  }
  mixer_tick(g, dt);
  /* the bakers */
  if (g->state == R_PLAY) {
    for (int s = 0; s < g->seats; s++) {
      sim_seat *st = &g->s[s];
      sim_input in;
      if (st->human) in = in_people[s];
      else sim_cpu_input(g, s, &in);
      if (in.ice) {
        sim_board *bd = &g->b[st->board];
        if (st->icing > 0) {
          if (ice(bd) > 0) st->icing--, st->events |= EV_ICED, bd->iced_times++;
        } else st->events |= EV_NO_ICING;
      }
      if (st->piece < 0) {
        st->wait -= dt;
        if (st->wait <= 0 && st->left > 0) spawn(g, s);
        continue;
      }
      steer(g, s, &in, dt);
    }
  }
  /* the boards */
  for (int b = 0; b < g->boards; b++) {
    sim_board *bd = &g->b[b];
    for (int i = 0; i < bd->n; i++) {
      sim_piece *p = &bd->p[i];
      if (p->state == P_LIVE || p->state == P_OFF) p->px = p->x, p->py = p->y, p->pa = p->a;
    }
    b2World_Step(bd->world, dt, 4);
    if (bd->plate_v == 0) {
      b2WorldTransform t = b2Body_GetTransform(bd->plate);
      if (t.p.x != 0) b2Body_SetTransform(bd->plate, (b2Pos){ 0, -0.1f }, b2Rot_identity);
    }
    bd->plate_x = (float)b2Body_GetPosition(bd->plate).x;
    for (int i = 0; i < bd->n; i++) {
      sim_piece *p = &bd->p[i];
      if (p->state != P_LIVE && p->state != P_OFF) continue;
      b2Pos pos = b2Body_GetPosition(p->body);
      b2Rot q = b2Body_GetRotation(p->body);
      p->x = (float)pos.x, p->y = (float)pos.y;
      /* the angle continues from the last (no jump at +-pi, so drawing between ticks never spins round) */
      float a = b2Rot_GetAngle(q), d = a - p->a;
      while (d > 3.1415927f) d -= 6.2831853f;
      while (d < -3.1415927f) d += 6.2831853f;
      p->a += d;
      p->age += dt;
      /* a piece just set down settles into its dab of icing: for its first second a small tilt is eased upright
       * (a torque toward the nearest quarter turn, never more than a little), so a house goes up square; a crooked
       * landing is beyond it and still slides */
      if (p->state == P_LIVE && p->age < 1.0f && (p->kind == PK_WALL || p->kind == PK_SLAB || p->kind == PK_BRICK)) {
        float q = (float)(int)lroundf(p->a / 1.5707964f) * 1.5707964f, d = q - p->a;
        if (fabsf(d) < 0.22f) {
          float I = b2Body_GetRotationalInertia(p->body), w = b2Body_GetAngularVelocity(p->body);
          b2Body_ApplyTorque(p->body, I * (60.0f * d - 10.0f * w), true);
        }
      }
      if (p->state == P_LIVE) {
        b2AABB bb = b2Body_ComputeBounds(p->body);
        b2Vec2 v = b2Body_GetLinearVelocity(p->body);
        if (bb.lowerBound.y < OFF_Y || p->y < -1.0f) {
          p->state = P_OFF, p->off_t = 0;
          if (p->kind != PK_ICING) {
            bd->lost++;
            if (p->seat >= 0 && p->seat < g->seats) g->s[p->seat].lost++, g->s[p->seat].events |= EV_LOST;
          }
        } else if (p->age > 0.3f && fabsf(v.x) > 1.2f && p->on_house) bd->events |= EV_SLIDE;
        if (p->age < TICK * 1.5f) {
          /* a landing: how hard */
          if (fabsf(v.y) > 2.0f && p->seat >= 0) g->s[p->seat].events |= EV_BIG_LAND;
        }
      } else {
        p->off_t += dt;
        if (p->off_t > 1.4f) b2DestroyBody(p->body), p->body = b2_nullBodyId, p->state = P_FREE;
      }
    }
    survey(g, bd, (g->ticks % 4) == 0 || g->state != R_PLAY);
    if (bd->height > 3.0f) bd->events |= EV_TALL;
  }
  /* the state hash: every piece's pose and every seat's count */
  uint32_t h = g->hash ^ g->ticks;
  for (int b = 0; b < g->boards; b++)
    for (int i = 0; i < g->b[b].n; i++) {
      const sim_piece *p = &g->b[b].p[i];
      if (p->state == P_FREE) continue;
      h = mix32(h ^ fbits(p->x)) ^ fbits(p->y) * 31u ^ fbits(p->a) * 131u ^ (uint32_t)p->state;
    }
  for (int s = 0; s < g->seats; s++) h = mix32(h ^ (uint32_t)(g->s[s].placed * 7 + g->s[s].lost * 131 + g->s[s].icing));
  g->hash = h;
}

float sim_drop_y(const sim_game *g, int s) {
  const sim_seat *st = &g->s[s];
  if (st->piece < 0) return -9;
  const sim_board *bd = &g->b[st->board];
  const sim_piece *p = &bd->p[st->piece];
  cast_hit h = cast(bd->world, p->kind, p->x, p->y, p->a, 0, -(p->y + 2));
  if (h.frac > 1) return -9;
  return p->y - (p->y + 2) * h.frac;
}

void sim_judge(sim_game *g, int b) {
  sim_board *bd = &g->b[b];
  survey(g, bd, true);
  float H[3];
  int C[3];
  sim_targets(g, H, C);
  int hs = 0, cs = 0, ss = 0;
  for (int k = 0; k < 3; k++) hs += bd->height >= H[k], cs += bd->candy >= C[k];
  ss = (bd->roof_on_top ? 1 : 0) + (bd->walls_up >= 2 ? 1 : 0) + (bd->lost <= (g->mode == MODE_TOGETHER ? 5 : 3) ? 1 : 0);
  bd->stars[0] = hs, bd->stars[1] = cs, bd->stars[2] = ss;
}

/* ── the computer elves ──────────────────────────────────────────────── */

/* where a piece at (x, turn) would come to rest if dropped from above everything: its centre's y (or -9) */
static float land_y(const sim_board *bd, int kind, float x, float a, float from) {
  cast_hit h = cast(bd->world, kind, x, from, a, 0, -(from + 1));
  if (h.frac > 1) return -9;
  return from - (from + 1) * h.frac;
}

/* the piece's bottom width (half), turned */
static float bottom_half(int kind, int turn) {
  const piece_def *d = &PIECE[kind];
  bool side = turn % 2 == 1;
  switch (d->shape) {
    case 0: return side ? d->hh : d->hw;
    case 1: return kind == PK_ROOF ? (turn == 0 ? 1.3f : 0.3f) : 0.2f;
    case 2: return 0.05f;
    default: return side ? d->hh : d->hw;
  }
}

static int wall_slots(const sim_board *bd, float *xs);
static float score_spot(const sim_game *g, const sim_seat *st, const sim_board *bd, int kind, int turn, float x, float *out_y) {
  float a = (float)turn * 1.5707964f;
  float from = fmaxf(bd->top, 0) + 2.5f;
  float y = land_y(bd, kind, x, a, from);
  *out_y = y;
  if (y < -1) return -1e9f;
  float hb = bottom_half(kind, turn);
  float hw = bd->half_w;
  if (x - hb < -hw + 0.05f || x + hb > hw - 0.05f) return -1e9f; /* off the board's edge */
  /* the support under the piece's bottom: the profile at its two ends and its middle */
  float bot;
  {
    float pts[16][2];
    int n = sim_outline(kind, x, y, a, pts);
    bot = 1e9f;
    for (int k = 0; k < n; k++) bot = fminf(bot, pts[k][1]);
  }
  int cl = sim_col(bd, x - hb + 0.06f), cr = sim_col(bd, x + hb - 0.06f), cm = sim_col(bd, x);
  float pl = bd->profile[cl], pr = bd->profile[cr], pm = bd->profile[cm];
  float tol = 0.09f;
  bool sl = fabsf(pl - bot) < tol, sr = fabsf(pr - bot) < tol, sm = fabsf(pm - bot) < tol;
  int flat = 0, cols = 0;
  for (int c = cl; c <= cr; c++, cols++) flat += fabsf(bd->profile[c] - bot) < tol;
  float flatk = cols ? (float)flat / (float)cols : 0;
  float s = 0;
  float H[3];
  int C[3];
  sim_targets(g, H, C);
  switch (kind) {
    case PK_WALL:
      if (turn % 2 == 1) { s = -2 + bot * 0.5f + (sl && sr ? 1 : 0); break; }
      {
        /* upright at the edge of the flat it stands on, so a slab can bridge two of them */
        float edge_l = x, edge_r = x;
        int c = cm;
        while (c > 0 && fabsf(bd->profile[c - 1] - bot) < tol) c--;
        edge_l = sim_col_x(bd, c);
        c = cm;
        while (c < PROFILE_N - 1 && fabsf(bd->profile[c + 1] - bot) < tol) c++;
        edge_r = sim_col_x(bd, c);
        float width = edge_r - edge_l;
        float d = fminf(x - edge_l, edge_r - x);
        s = 3 * flatk + (sm ? 1 : -3) + bot * 1.2f + (width > 1.6f ? 1.5f - fabsf(d - 0.3f) * 2.0f : -1.5f);
        if (width < 0.5f) s -= 4; /* (never stood on another wall's top: a tower of walls topples) */
      }
      break;
    case PK_SLAB:
      if (turn % 2 == 1) { s = -4; break; }
      s = (sl && sr ? 4 : 0) + (sm ? 0.5f : 0) + bot * 1.5f - (sl != sr ? 3 : 0) - fabsf(x) * 0.6f;
      break;
    case PK_ROOF:
      if (turn != 0) { s = -6; break; }
      s = (sl && sr && sm ? 4 : sm ? 1 : -2) + bot * 1.5f - fabsf(x) * 0.8f;
      break;
    case PK_BRICK: s = 2 * flatk + (sm ? 1 : -2) + bot * 0.8f - fabsf(x) * 0.3f; break;
    case PK_GUMDROP:
    case PK_MINT:
    case PK_CANE:
      if (kind == PK_CANE && turn % 2 == 0) s -= 1.5f;
      s += 2 * flatk + (sm ? 1 : -3) + bot * 0.9f - fabsf(x) * 0.4f;
      /* never on a roof's slope (it slides off) */
      if (!(sl && sr)) s -= 2;
      /* and clear of the wall slots, where the next storey's walls stand */
      {
        float xs[8], near = 9;
        int ns = wall_slots(bd, xs);
        for (int k = 0; k < ns; k++) near = fminf(near, fabsf(x - xs[k]));
        if (near < fmaxf(0.55f, hb + 0.22f)) s -= 4;
      }
      break;
    case PK_ICING: s = bot; break;
  }
  (void)st;
  return s;
}

/* the flat places on top of the house (and the bare board): runs of the profile within 5 cm of one height, at least
 * 0.45 m wide, on the board; on candy only for candy (a gumdrop on a cane lying down), each run all candy or none */
typedef struct { float y, x0, x1; } plat;
static int platforms(const sim_board *bd, plat *out, int cap, bool candy) {
  int n = 0, c = 0;
  while (c < PROFILE_N) {
    float x = sim_col_x(bd, c);
    if (x < -bd->half_w + 0.03f || x > bd->half_w - 0.03f || bd->profile[c] < -0.1f || (!candy && bd->profile_candy[c])) { c++; continue; }
    int e = c;
    float lo = bd->profile[c], hi = lo;
    while (e + 1 < PROFILE_N) {
      float v = bd->profile[e + 1], xx = sim_col_x(bd, e + 1);
      if (xx > bd->half_w - 0.03f || (!candy && bd->profile_candy[e + 1]) || bd->profile_candy[e + 1] != bd->profile_candy[c] || fmaxf(hi, v) - fminf(lo, v) > 0.05f) break;
      lo = fminf(lo, v), hi = fmaxf(hi, v), e++;
    }
    float w = (float)(e - c + 1) * (2 * bd->half_w + 1.2f) / (float)PROFILE_N;
    if (w >= 0.45f && n < cap) out[n].y = hi, out[n].x0 = sim_col_x(bd, c) - 0.02f, out[n].x1 = sim_col_x(bd, e) + 0.02f, n++;
    c = e + 1;
  }
  return n;
}
static float prof_at(const sim_board *bd, float x) { return bd->profile[sim_col(bd, x)]; }

typedef struct { float x, s; int t; } cand;
static int add_cand(cand *c, int n, int cap, float x, int t, float s) {
  if (n < cap) c[n].x = x, c[n].t = t, c[n].s = s, n++;
  return n;
}
/* where a house builder would put this piece: walls in pairs at the ends of a wide flat, a slab across two walls of
 * the same height, a roof on the widest top, bricks and candy on flats */
/* the wall slots of a board: 1.8 m apart (a slab's reach), centred, a wall's thickness and a bit in from its ends */
static int wall_slots(const sim_board *bd, float *xs) {
  int n = (int)floorf((2 * bd->half_w - 0.8f) / 1.8f) + 1;
  for (int k = 0; k < n; k++) xs[k] = ((float)k - (float)(n - 1) * 0.5f) * 1.8f;
  return n;
}
/* the top of the house over x (the highest profile across a wall's foot), and how flat it is there */
static float top_at(const sim_board *bd, float x, float half, float *spread) {
  float hi = -9, lo = 9;
  for (float u = x - half; u <= x + half + 1e-4f; u += 0.04f) {
    float v = prof_at(bd, u);
    hi = fmaxf(hi, v), lo = fminf(lo, v);
  }
  *spread = hi - lo;
  return hi;
}
/* a spot whose footing (where the piece's bottom, turned, would rest) is candy: nothing stands square on a gumdrop or a cane */
static bool on_candy(const sim_board *bd, int kind, int turn, float x) {
  float hb = bottom_half(kind, turn), top = -9;
  int c0 = sim_col(bd, x - hb), c1 = sim_col(bd, x + hb);
  for (int c = c0; c <= c1; c++) top = fmaxf(top, bd->profile[c]);
  /* only where it would rest: candy on the floor under a slab laid across two walls is no footing */
  for (int c = c0; c <= c1; c++)
    if (bd->profile_candy[c] && bd->profile[c] > top - 0.12f) return true;
  return false;
}
/* walls and slabs go by the slots: walls in pairs a slab's reach apart, storey over storey; a slab across two walls of
 * one height */
static int blueprint_storey(const sim_board *bd, int kind, cand *c, int n, int cap) {
  float xs[8], sp;
  int ns = wall_slots(bd, xs);
  if (kind == PK_WALL) {
    for (int k = 0; k < ns; k++) {
      float y = top_at(bd, xs[k], 0.14f, &sp), sp2;
      if (sp > 0.05f) continue;
      top_at(bd, xs[k], 0.2f, &sp2);
      if (sp2 > 0.06f) continue; /* (a wall wants a floor round its foot, not a peak) */
      float s = 10 + y;
      for (int d = -1; d <= 1; d += 2) {
        int m = k + d;
        if (m < 0 || m >= ns) continue;
        float ty = top_at(bd, xs[m], 0.14f, &sp);
        if (fabsf(ty - (y + 1.24f)) < 0.1f) s += 5;   /* its pair stands there */
        else if (ty < y - 0.1f) s -= 3;              /* a storey under it is not finished */
      }
      n = add_cand(c, n, cap, xs[k], 0, s);
    }
    for (int k = 0; k + 1 < ns; k++) {
      float m = (xs[k] + xs[k + 1]) * 0.5f, y = top_at(bd, m, 0.14f, &sp);
      /* an inner wall under the middle of the slab to come (not where the candy of the floor below sits) */
      if (sp < 0.05f && !on_candy(bd, PK_WALL, 0, m)) n = add_cand(c, n, cap, m, 0, 6 + y);
    }
  } else if (kind == PK_SLAB) {
    for (int k = 0; k + 1 < ns; k++) {
      float sa, sb, sm;
      float ta = top_at(bd, xs[k], 0.12f, &sa), tb = top_at(bd, xs[k + 1], 0.12f, &sb), tm = top_at(bd, (xs[k] + xs[k + 1]) * 0.5f, 0.1f, &sm);
      if (fabsf(ta - tb) < 0.07f && ta > tm + 0.3f) n = add_cand(c, n, cap, (xs[k] + xs[k + 1]) * 0.5f, 0, 16 + ta);
    }
  }
  return n;
}
static int blueprint(const sim_board *bd, int kind, cand *c, int cap) {
  plat P[32];
  int np = platforms(bd, P, 32, PK_CANDY(kind)), n = blueprint_storey(bd, kind, c, 0, cap);
  for (int i = 0; i < np; i++) {
    const plat *p = &P[i];
    float w = p->x1 - p->x0, mid = (p->x0 + p->x1) * 0.5f;
    switch (kind) {
      case PK_WALL:
      {
        float hw = kind == PK_WALL ? 0.15f : 0.3f, k = kind == PK_WALL ? 1.0f : 0.6f;
        if (w >= 1.7f) {
          /* a wall already standing just past one end: the other end makes the pair */
          bool left = prof_at(bd, p->x0 - 0.1f) > p->y + 0.5f, right = prof_at(bd, p->x1 + 0.1f) > p->y + 0.5f;
          float base = 3 + p->y * k + (w > 2.0f ? 1 : 0); /* (the slots come first: blueprint_storey) */
          float off = fminf(w * 0.5f - hw - 0.17f, 0.9f); /* within a slab's reach of the other */
          n = add_cand(c, n, cap, mid - off, 0, base + (right && !left ? 4 : 0) - (left ? 3 : 0));
          n = add_cand(c, n, cap, mid + off, 0, base + (left && !right ? 4 : 0) - (right ? 3 : 0));
        } else if (w >= 1.15f) n = add_cand(c, n, cap, mid, 1, 0.5f + p->y);
        else if (w >= 2 * hw + 0.12f) n = add_cand(c, n, cap, mid, 0, (kind == PK_WALL ? 1.5f : 4.0f) + p->y * k);
        break;
      }
      case PK_BRICK:
        /* a chimney or a block: in the middle of a flat, between the walls, never where a wall should stand */
        if (w >= 0.75f) n = add_cand(c, n, cap, mid, 0, 5 + p->y * 0.6f + (w < 1.7f ? 1 : 0));
        break;
      case PK_SLAB:
        for (int j = i + 1; j < np; j++) {
          const plat *q = &P[j];
          if (fabsf(q->y - p->y) > 0.07f) continue;
          float span = q->x1 - p->x0, cx = (p->x0 + q->x1) * 0.5f;
          if (span > 2.35f || span < 1.0f) continue;
          if (cx - 1.15f > p->x1 - 0.08f || cx + 1.15f < q->x0 + 0.08f) continue;
          n = add_cand(c, n, cap, cx, 0, 14 + p->y);
        }
        if (w >= 1.0f) n = add_cand(c, n, cap, mid, 0, 4 + p->y + w);
        break;
      case PK_ROOF:
        if (w >= 1.3f) n = add_cand(c, n, cap, mid, 0, 9 + p->y + w);
        else n = add_cand(c, n, cap, mid, 0, 2 + p->y);
        break;
      case PK_GUMDROP:
      case PK_MINT:
      case PK_CANE:
        /* on a flat, clear of the wall slots (where the next storey's walls go) */
        {
          float xs[8];
          int ns = wall_slots(bd, xs);
          for (float x = p->x0 + 0.24f; x <= p->x1 - 0.24f + 1e-4f; x += 0.05f) {
            float near = 9;
            for (int k = 0; k < ns; k++) near = fminf(near, fabsf(x - xs[k]));
            if (near < fmaxf(0.55f, bottom_half(kind, kind == PK_CANE ? 1 : 0) + 0.22f)) continue; /* (a candy's reach and a wall's half: a cane lying down keeps its whole length clear of the walls' feet) */
            n = add_cand(c, n, cap, x, kind == PK_CANE ? 1 : 0, 5 + p->y * 0.5f - (kind == PK_CANE ? fabsf(x) : fabsf(fabsf(x) - 0.3f)) * 0.5f); /* (two side by side on a floor; a cane across the middle) */
          }
        }
        break;
      case PK_ICING: n = add_cand(c, n, cap, mid, 0, p->y); break;
    }
  }
  int kept = 0;
  for (int k = 0; k < n; k++) {
    float lim = bd->half_w - 0.1f;
    c[k].x = c[k].x < -lim ? -lim : c[k].x > lim ? lim : c[k].x;
    if (kind != PK_ICING && on_candy(bd, kind, c[k].t, c[k].x)) {
      if (!PK_CANDY(kind)) continue; /* nothing square stands on candy */
      c[k].s -= 1;
    }
    c[kept++] = c[k];
  }
  return kept;
}
/* the look-ahead: the piece set down at (x, turn) in the board's world, the world stepped LOOK ticks, then put back
 * exactly as it was (a Box2D snapshot restored in place). How much fell off the board, how far the piece turned. */
#define LOOK 110
static uint8_t *snap_buf;
static int snap_cap;
static float look_ahead(sim_board *bd, int kind, float x, int turn, float y, float vy) {
  int need = b2World_GetSnapshot(bd->world, NULL, 0);
  if (need <= 0) return 0;
  if (need > snap_cap) {
    snap_cap = need * 2;
    snap_buf = realloc(snap_buf, (size_t)snap_cap);
    if (!snap_buf) abort();
  }
  b2World_GetSnapshot(bd->world, snap_buf, snap_cap);
  float a = (float)turn * 1.5707964f;
  /* the house's pieces' angles now: a piece that knocks another crooked is as bad as one that lands crooked */
  float before[MAX_PIECES];
  for (int i = 0; i < bd->n; i++) before[i] = bd->p[i].state == P_LIVE ? b2Rot_GetAngle(b2Body_GetRotation(bd->p[i].body)) : 0;
  int slot = free_slot(bd);
  if (slot < 0) return 0;
  sim_piece save = bd->p[slot];
  int saved_n = bd->n;
  bd->p[slot].kind = kind, bd->p[slot].x = x, bd->p[slot].y = y, bd->p[slot].a = a;
  make_body(bd, slot, 0, vy);
  b2BodyId tmp = bd->p[slot].body;
  /* the bodies resting now may be asleep: wake the ones the piece lands near (it wakes what it touches anyway) */
  for (int k = 0; k < LOOK; k++) b2World_Step(bd->world, TICK, 4);
  float bad = 0;
  for (int i = 0; i < bd->n; i++) {
    const sim_piece *q = &bd->p[i];
    if (i != slot && q->state != P_LIVE) continue;
    b2BodyId body = i == slot ? tmp : q->body;
    b2AABB bb = b2Body_ComputeBounds(body);
    if (bb.lowerBound.y < OFF_Y) bad += i == slot ? 3.0f : 2.0f;
    else {
      b2Vec2 v = b2Body_GetLinearVelocity(body);
      if (fabsf(v.x) + fabsf(v.y) > 0.8f) bad += 0.7f; /* still sliding: likely to go */
      else if (i != slot && q->on_house && !PK_CANDY(q->kind)) {
        float d = fabsf(b2Rot_GetAngle(b2Body_GetRotation(body)) - before[i]);
        while (d > 3.1415927f) d = fabsf(d - 6.2831853f);
        if (d > 0.08f) bad += 1.5f; /* knocked crooked */
      }
    }
  }
  float da = fabsf(b2Rot_GetAngle(b2Body_GetRotation(tmp)) - a);
  while (da > 3.1415927f) da = fabsf(da - 6.2831853f);
  /* landing crooked: a little tilt the icing dab eases upright; more stays crooked */
  if (kind != PK_MINT) bad += da > 0.1f ? 3.0f + fminf(da, 1.0f) * 3.0f : da * 1.5f;
  if (!b2World_RestoreFromSnapshot(bd->world, snap_buf, need)) CW_FATAL("gingerbread: the look-ahead could not restore its board");
  bd->p[slot] = save, bd->n = saved_n;
  return bad;
}

static void cpu_plan(sim_game *g, int s) {
  sim_seat *st = &g->s[s];
  sim_board *bd = &g->b[st->board];
  sim_piece *p = &bd->p[st->piece];
  static const float ERR[3] = { 0.08f, 0.08f, 0.03f }; /* (a Gentle elf is slower and never looks ahead; it still sets a piece down square) */
  int lv = st->level < 0 ? 0 : st->level > 2 ? 2 : st->level;
  enum { CAP = 128 };
  cand c[CAP];
  int nc = blueprint(bd, p->kind, c, CAP);
  float y;
  /* nowhere a builder would choose: the best two of the old column-by-column scores (the look-ahead picks) */
  if (!nc) {
    float best[2] = { -1e9f, -1e9f };
    cand g2[2] = { { 0 } };
    for (int t = 0; t < (PIECE[p->kind].turns >= 2 ? 2 : 1); t++)
      for (float x = -bd->half_w + 0.15f; x <= bd->half_w - 0.15f; x += 0.1f) {
        float sc = score_spot(g, st, bd, p->kind, t, x, &y);
        if (sc < -1e8f) continue;
        if (p->kind != PK_ICING && on_candy(bd, p->kind, t, x)) sc -= 8;
        if (sc > best[0]) best[1] = best[0], g2[1] = g2[0], best[0] = sc, g2[0] = (cand){ x, sc, t };
        else if (sc > best[1] && fabsf(x - g2[0].x) > 0.3f) best[1] = sc, g2[1] = (cand){ x, sc, t };
      }
    for (int k = 0; k < 2; k++)
      if (best[k] > -1e8f) nc = add_cand(c, nc, CAP, g2[k].x, g2[k].t, g2[k].s);
    if (!nc) { st->aim_x = p->x, st->aim_turn = p->turn; return; }
  }
  /* Together: keep to your own part of the board when it is as good */
  if (g->mode == MODE_TOGETHER)
    for (int k = 0; k < nc; k++) c[k].s -= fabsf(c[k].x - st->lane_x) * 0.4f;
  /* the best few, best first */
  enum { TOP = 8 };
  int top[TOP] = { 0 }, nt = 0;
  for (int r = 0; r < TOP && r < nc; r++) {
    int b = -1;
    for (int k = 0; k < nc; k++) {
      bool used = false;
      for (int u = 0; u < nt; u++) used |= top[u] == k;
      if (!used && (b < 0 || c[k].s > c[b].s)) b = k;
    }
    if (b >= 0) top[nt++] = b;
  }
  /* a Normal or Clever elf tries them in its head first and goes with the best that stands square (a Clever one minds
   * a wobble most); a Gentle one goes with the first idea */
  int pick = top[0];
  if (lv >= CPU_NORMAL && p->kind != PK_ICING) {
    float best = -1e9f;
    for (int u = 0; u < nt; u++) {
      cand *k = &c[top[u]];
      /* the plans come best first and the look-ahead only takes away: none left can beat the best tried */
      if (best >= k->s) break;
      if (looks_left <= 0 && best > -1e8f) break;
      float ly = land_y(bd, p->kind, k->x, (float)k->t * 1.5707964f, fmaxf(bd->top, 0) + 2.5f);
      if (ly < -1) continue;
      looks_left--;
      float sc = k->s - look_ahead(bd, p->kind, k->x, k->t, ly, -fminf(g->fall_speed, 2.5f)) * (lv == CPU_CLEVER ? 5.0f : 3.0f);
      if (sc > best) best = sc, pick = top[u];
    }
  }
  st->aim_x = c[pick].x + (rng01(&st->rng) * 2 - 1) * ERR[lv];
  st->aim_turn = c[pick].t;
}

void sim_cpu_input(sim_game *g, int s, sim_input *in) {
  memset(in, 0, sizeof *in);
  sim_seat *st = &g->s[s];
  if (st->piece < 0 || g->state != R_PLAY) return;
  sim_board *bd = &g->b[st->board];
  sim_piece *p = &bd->p[st->piece];
  static const float DELAY[3] = { 0.6f, 0.35f, 0.15f };
  int lv = st->level < 0 ? 0 : st->level > 2 ? 2 : st->level;
  float before = st->think;
  st->think += TICK;
  if (st->think < DELAY[lv]) return;
  /* plan on the first look, and again every 0.75 s (the house moves) */
  /* the autopilot on a person's seat with the help on goes for the twinkle, as a person would */
  if (st->human && st->help_x < 90) st->aim_x = st->help_x, st->aim_turn = st->help_turn;
  else if (before < DELAY[lv] || (int)(st->think / 0.75f) != (int)(before / 0.75f)) cpu_plan(g, s);
  float dx = st->aim_x - p->x;
  in->steer = clampf(dx * 2.5f, -1, 1);
  if (fabsf(dx) < 0.03f) in->steer = 0;
  if (p->turn % 2 != st->aim_turn % 2 && (g->ticks % 8) == 0) in->turn_r = true;
  bool ready = fabsf(dx) < 0.06f && p->turn % 2 == st->aim_turn % 2;
  in->fast = ready && (lv > 0 || st->think > 2.5f) && !g->stay; /* (the art's stage: the roof hangs) */
  /* icing: on a tall or leaning house, now and then */
  if (st->icing > 0 && (g->ticks % 30) == (uint32_t)s * 7 % 30) {
    int un = 0;
    for (int i = 0; i < bd->n; i++) un += bd->p[i].state == P_LIVE && bd->p[i].on_house && !bd->p[i].iced && bd->p[i].age > 1.0f;
    if ((bd->lean > 0.5f && bd->height > 1.8f && un >= 2) || un >= 7) in->ice = true;
  }
}

/* for the rules test: a piece put straight into a board's world (no seat steering it), and the icing applied */
int sim_test_place(sim_game *g, int b, int kind, float x, float y, float a) {
  sim_board *bd = &g->b[b];
  int slot = free_slot(bd);
  if (slot < 0) return -1;
  sim_piece *p = &bd->p[slot];
  memset(p, 0, sizeof *p);
  p->kind = kind, p->x = x, p->y = y, p->a = a, p->px = x, p->py = y, p->pa = a, p->seat = -1, p->id = ++g_piece_id;
  make_body(bd, slot, 0, 0);
  p->state = P_LIVE;
  return slot;
}
int sim_test_ice(sim_game *g, int b) { survey(g, &g->b[b], true); return ice(&g->b[b]); }

/* the best spot for a seat's steered piece, as a Clever elf sees it (no error): the twinkle a person's help shows */
bool sim_best_spot(sim_game *g, int s, float *x, int *turn) {
  sim_seat *st = &g->s[s];
  if (st->piece < 0) return false;
  int lv = st->level;
  uint32_t r = st->rng;
  int looks = looks_left;
  looks_left = 1 << 20; /* (the cue is the screen's, never the elves' thinking time) */
  st->level = CPU_CLEVER;
  cpu_plan(g, s);
  looks_left = looks;
  *x = st->aim_x, *turn = st->aim_turn;
  st->level = lv, st->rng = r;
  return true;
}

/* where a seat's piece would come to rest at x with a turn (its centre's y; -9 none): the twinkle's height */
float sim_land_at(const sim_game *g, int s, float x, int turn) {
  const sim_seat *st = &g->s[s];
  if (st->piece < 0) return -9;
  const sim_board *bd = &g->b[st->board];
  return land_y(bd, bd->p[st->piece].kind, x, (float)turn * 1.5707964f, fmaxf(bd->top, 0) + 2.5f);
}

/* how crooked a house is: its structural pieces (walls, slabs, bricks, the roof) that stand on the house tilted more
 * than 10 degrees off square (a roof off upright) */
int sim_crooked(const sim_game *g, int b, int *of) {
  const sim_board *bd = &g->b[b];
  int n = 0, all = 0;
  for (int i = 0; i < bd->n; i++) {
    const sim_piece *p = &bd->p[i];
    if (p->state != P_LIVE || !p->on_house || PK_CANDY(p->kind)) continue;
    float a = fmodf(fabsf(p->a), 6.2831853f);
    float q = p->kind == PK_ROOF ? (a > 3.1415927f ? 6.2831853f - a : a) : fmodf(a, 1.5707964f);
    if (p->kind != PK_ROOF && q > 0.7853982f) q = 1.5707964f - q;
    all++;
    if (q > 0.1745f) n++;
  }
  if (of) *of = all;
  return n;
}
