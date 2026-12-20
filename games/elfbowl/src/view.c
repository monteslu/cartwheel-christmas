/* elfbowl's view (view.h), games-for-dad bowling's alley with the elves (elves.c) on the spots and the workshop's dressing
 * (dress.c) round it. Lengths are the simulation's px (bowl.h) until the last moment, VW() turns them into render
 * units, so every number here reads against the original's. */
#include "view.h"
#include "cartwheel/profile.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/math.h"
#include "bowl.h"
#include "dress.h"
#include "elves.h"
#include "geo.h"
#include "tex.h"
bool fx_off(const char *part); /* main.c */

/* the gutters, capping and kickbacks, as sim.c builds them */
#define GW BW_GUT_W
#define G_R BW_GUT_R
#define G_DEPTH BW_GUT_DEPTH
#define CAP_H BW_CAP_H
#define CAP_X (BW_LANE_W * 0.5f + GW)          /* the capping's inner face */
#define CAP_W BW_CAP_W
#define KICK_H 210.0f                           /* drawn lower than sim.c's 380 so they never wall off the racks beside ours */
#define KICK_NEAR_H 46.0f                      /* drawn lower on the camera's side (under a pin's height), so it never hides the rack */
#define KICK_Z0 (BW_PIN_ROW_Z - 150.0f)
#define PIT_Z1 (BW_DECK_END_Z + BW_PIT_LEN)
#define PITCH ((CAP_X + CAP_W) * 2.0f)          /* one lane to the next */
#define APPROACH_Z0 (-880.0f)
#define MASK_Z 4200.0f                          /* the masking panels' face */
#define MASK_Y0 560.0f
#define MASK_Y1 900.0f

#define SWEEP_UP 420.0f
#define SWEEP_DOWN 26.0f
#define TABLE_UP 520.0f
#define TABLE_DOWN (BW_PIN_H + 6.0f)
#define TROPHY_R 64.0f
#define TROPHY_KNOT_Y 1410.0f  /* under the beam over the rack */
#define TROPHY_KNOT_Z 3600.0f
#define TROPHY_DROP 1060.0f

static struct {
  cw_node root, alley;
  int step;
  cw_node ball, sweep, table, rake;
  /* the results: an ornament in each winner's colour hangs from the beam over the rack on a red ribbon */
  cw_node trophy[4];
  int trophy_mask;
  t3_material *ball_m[4];
  cw_node deck_light, glow_light, lamps[3];
  float glow, glow_target, glow_kind;
  float t;
  /* the grounding gate (view_ground): every placed prop's gap to what it stands on, px; ELFBOWL_GROUND_RAISE lifts
   * our lane's props (its control) */
  float raise_px;
  struct { const char *what; float gap; } ground[64];
  int nground;
  cw_node ret;
  float ret_x, ret_z1, ret_w;
  bool hide;
  /* ELFBOWL_PIN_SOLO (the solid-pin check, tests/bowling-pin-solid.mjs): the head pin alone, every other pin of ours
   * and the neighbours' racks hidden */
  bool solo;
  /* ELFBOWL_PIN_LOOK_OLD (the solid-pin check's control): the pins, their lamp and the probes as the port had them
   * before: the lamp straight over the deck, the pins in the lane probe's capture */
  bool old_look;
  /* ELFBOWL_PIN_UNCAPTURED (the same check's reference): no reflection probe captures a pin */
  bool uncaptured;
} V;

static void ground_add(const char *what, float gap) {
  if (V.nground < 64) V.ground[V.nground].what = what, V.ground[V.nground].gap = gap, V.nground++;
}

static t3_vec3 P3(float x, float y, float z) { return (t3_vec3){ VW(x), VW(y), VW(z) }; }

static t3_texture *texture(uint8_t *px, int w, int h, bool repeat) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

static t3_material *standard(float r, float g, float b, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b }, m->roughness = rough, m->metalness = metal;
  return m;
}
/* lacquer: a clear coat over a colour or a map */
static t3_material *lacquer(t3_texture *map, float r, float g, float b, float rough, float coat, float coat_rough) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = (t3_color){ r, g, b }, m->roughness = rough, m->metalness = 0;
  m->clearcoat = coat, m->clearcoat_roughness = coat_rough;
  if (map) t3_material_set_map(m, map), t3_release(map);
  return m;
}

/* a node holding one mesh (the node owns it; the mesh keeps the geometry and material) */
static cw_node piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  t3_object_add(grp, mesh);
  cw_node3d_set_object(n, grp);
  t3_release(mesh), t3_release(grp), t3_release(g), t3_release(m);
  return n;
}

static cw_node spot(cw_node parent, const char *name, t3_vec3 at, t3_vec3 aim, t3_color c, float energy, float angle, float penumbra, bool shadow) {
  cw_node l = cw_node_new("SpotLight3D", name);
  cw_node_add_child(parent, l);
  cw_node3d_set_position(l, at);
  cw_node3d_look_at(l, aim, (t3_vec3){ 0, 0, 1 });
  cw_node_set(l, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(l, "energy", cw_val_float(energy));
  cw_node_set(l, "angle", cw_val_float(angle));
  cw_node_set(l, "penumbra", cw_val_float(penumbra));
  cw_node_set(l, "decay", cw_val_float(2));
  cw_node_set(l, "range", cw_val_float(VW(3600)));
  if (shadow) {
    cw_node_set(l, "shadow", cw_val_bool(true));
    cw_node_set(l, "shadow_size", cw_val_int(!strcmp(name, "DeckLamp") ? 2048 : 1024));
    cw_node_set(l, "shadow_radius", cw_val_float(1.8f));
    cw_node_set(l, "shadow_intensity", cw_val_float(0.91f));
    cw_node_set(l, "shadow_bias", cw_val_float(getenv("ELFBOWL_SHADOW_BIAS") ? (float)atof(getenv("ELFBOWL_SHADOW_BIAS")) : 0.0f));
    cw_node_set(l, "shadow_normal_bias", cw_val_float(getenv("ELFBOWL_SHADOW_NORMAL_BIAS") ? (float)atof(getenv("ELFBOWL_SHADOW_NORMAL_BIAS")) : 0.0f));
  }
  return l;
}

/* ── the pieces ────────────────────────────────────────────────────────── */

/* one lane's fixed parts, x0 its centre: the boards, the gutters, the capping either side, the kickbacks, the pit */
static void lane_module(cw_node parent, float x0, bool ours, t3_material *lane_m, t3_material *app_m, t3_material *gut_m, t3_material *cap_m,
                        t3_material *kick_m, t3_material *pit_m, t3_material *curtain_m, t3_material *trim_m) {
  (void)ours;
  /* the boards */
  {
    gb b = { 0 };
    float hx = BW_LANE_W * 0.5f;
    float p[4][3] = { { VW(x0 - hx), 0, VW(BW_FOUL_Z) }, { VW(x0 - hx), 0, VW(BW_LANE_LEN) }, { VW(x0 + hx), 0, VW(BW_LANE_LEN) }, { VW(x0 + hx), 0, VW(BW_FOUL_Z) } };
    float uv[4][2] = { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 } };
    gb_quad(&b, p, uv);
    t3_retain(lane_m);
    piece(parent, "Lane", gb_geometry(&b), lane_m, false, true);
  }
  /* the approach, under the gutters' ends too */
  {
    gb b = { 0 };
    float hx = CAP_X + CAP_W;
    float p[4][3] = { { VW(x0 - hx), 0, VW(APPROACH_Z0) }, { VW(x0 - hx), 0, VW(BW_FOUL_Z) }, { VW(x0 + hx), 0, VW(BW_FOUL_Z) }, { VW(x0 + hx), 0, VW(APPROACH_Z0) } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad(&b, p, uv);
    t3_retain(app_m);
    piece(parent, "Approach", gb_geometry(&b), app_m, false, true);
  }
  /* the gutters: the channel sim.c builds, from the foul line to the deck's end */
  {
    gb b = { 0 };
    float half_span = asinf((GW * 0.5f) / G_R);
    for (int s = -1; s <= 1; s += 2) {
      float cx = x0 + (float)s * (BW_LANE_W * 0.5f + GW * 0.5f);
      gb_channel(&b, VW(cx), VW(G_R - G_DEPTH), VW(G_R), -half_span, half_span, VW(BW_FOUL_Z), VW(BW_LANE_LEN), 18, 12);
    }
    t3_retain(gut_m);
    piece(parent, "Gutters", gb_geometry(&b), gut_m, false, true);
  }
  /* the capping beside each gutter, and its bright trim along the top */
  {
    gb b = { 0 }, t = { 0 };
    float z0 = BW_FOUL_Z, z1 = KICK_Z0;
    for (int s = -1; s <= 1; s += 2) {
      float cx = x0 + (float)s * (CAP_X + CAP_W * 0.5f);
      gb_box(&b, VW(cx), VW((CAP_H - G_DEPTH - 12) * 0.5f), VW((z0 + z1) * 0.5f), VW(CAP_W * 0.5f), VW((CAP_H + G_DEPTH + 12) * 0.5f), VW((z1 - z0) * 0.5f), 0);
      gb_box(&t, VW(cx), VW(CAP_H + 1.5f), VW((z0 + z1) * 0.5f), VW(CAP_W * 0.5f - 2), VW(1.5f), VW((z1 - z0) * 0.5f), 0);
    }
    t3_retain(cap_m), t3_retain(trim_m);
    piece(parent, "Capping", gb_geometry(&b), cap_m, true, true);
    piece(parent, "CappingTrim", gb_geometry(&t), trim_m, false, true);
  }
  /* the kickbacks beside the deck and the pit (the pair between our lane and the camera is drawn low, and so is every
   * lane's on the camera's side) */
  {
    gb b = { 0 };
    for (int s = -1; s <= 1; s += 2) {
      float cx = x0 + (float)s * (CAP_X + CAP_W * 0.5f);
      float h = (s < 0 || (cx < 0 && cx > -PITCH)) ? KICK_NEAR_H : KICK_H;
      gb_box(&b, VW(cx), VW((h - BW_PIT_DEPTH) * 0.5f), VW((KICK_Z0 + PIT_Z1) * 0.5f), VW(CAP_W * 0.5f), VW((h + BW_PIT_DEPTH) * 0.5f), VW((PIT_Z1 - KICK_Z0) * 0.5f), 0);
    }
    t3_retain(kick_m);
    piece(parent, "Kickbacks", gb_geometry(&b), kick_m, true, true);
  }
  /* our lane's low kickback on the camera's side carries a clear guard up to the far one's height, so an elf that
   * bounces off it in the air is seen to meet something (sim.c's wall is there either way); its top edge catches the
   * light faintly */
  if (ours) {
    float cx = x0 - (CAP_X + CAP_W * 0.5f), y0 = KICK_NEAR_H, y1 = KICK_H;
    gb g = { 0 }, e = { 0 };
    gb_box(&g, VW(cx), VW((y0 + y1) * 0.5f), VW((KICK_Z0 + PIT_Z1) * 0.5f), VW(2), VW((y1 - y0) * 0.5f), VW((PIT_Z1 - KICK_Z0) * 0.5f), 0);
    gb_box(&e, VW(cx), VW(y1 - 2), VW((KICK_Z0 + PIT_Z1) * 0.5f), VW(3), VW(2), VW((PIT_Z1 - KICK_Z0) * 0.5f), 0);
    t3_material *gm = standard(0.85f, 0.95f, 1.0f, 0.05f, 0), *em = standard(1, 1, 1, 0.2f, 0);
    gm->transparent = true, gm->opacity = 0.10f, gm->depth_write = false;
    em->transparent = true, em->opacity = 0.35f, em->depth_write = false;
    piece(parent, "KickGuard", gb_geometry(&g), gm, false, false);
    piece(parent, "KickGuardEdge", gb_geometry(&e), em, false, false);
  }
  /* the pit: its floor, the deck's end face, the gutters' ends, and the curtain at the back */
  {
    gb b = { 0 };
    gb_box(&b, VW(x0), VW(-BW_PIT_DEPTH - 10), VW((BW_LANE_LEN + PIT_Z1) * 0.5f), VW(CAP_X), VW(10), VW((PIT_Z1 - BW_LANE_LEN) * 0.5f), 0);
    gb_box(&b, VW(x0), VW(-BW_PIT_DEPTH * 0.5f), VW(BW_LANE_LEN + 4), VW(CAP_X), VW(BW_PIT_DEPTH * 0.5f), VW(4), 0);
    t3_retain(pit_m);
    piece(parent, "Pit", gb_geometry(&b), pit_m, false, true);
    gb c = { 0 };
    gb_box(&c, VW(x0), VW((MASK_Y1 - BW_PIT_DEPTH) * 0.5f), VW(PIT_Z1 + 10), VW(CAP_X + CAP_W), VW((MASK_Y1 + BW_PIT_DEPTH) * 0.5f), VW(10), 0);
    t3_retain(curtain_m);
    piece(parent, "Curtain", gb_geometry(&c), curtain_m, false, true);
  }
}

/* the masking panel over a lane's deck, its art lit from inside, and the light bar under it */
static void masking(cw_node parent, float x0, int style, t3_material *box_m, t3_material *bar_m) {
  float hx = CAP_X + CAP_W;
  gb b = { 0 };
  gb_box(&b, VW(x0), VW((MASK_Y0 + MASK_Y1) * 0.5f), VW(MASK_Z + 40), VW(hx), VW((MASK_Y1 - MASK_Y0) * 0.5f), VW(40), 0);
  t3_retain(box_m);
  piece(parent, "MaskingBox", gb_geometry(&b), box_m, false, true);
  gb f = { 0 };
  float p[4][3] = { { VW(x0 + hx - 6), VW(MASK_Y0 + 6), VW(MASK_Z - 1) }, { VW(x0 + hx - 6), VW(MASK_Y1 - 6), VW(MASK_Z - 1) },
                    { VW(x0 - hx + 6), VW(MASK_Y1 - 6), VW(MASK_Z - 1) }, { VW(x0 - hx + 6), VW(MASK_Y0 + 6), VW(MASK_Z - 1) } };
  float uv[4][2] = { { 1, 1 }, { 1, 0 }, { 0, 0 }, { 0, 1 } };
  gb_quad(&f, p, uv);
  (void)style;
  t3_texture *art = texture(bw_tex_night(), BW_PANEL_TEX_W, BW_PANEL_TEX_H, false);
  t3_material *m = standard(0.02f, 0.02f, 0.02f, 0.4f, 0);
  m->emissive = (t3_color){ 1, 1, 1 }, m->emissive_intensity = 1.6f;
  t3_material_set_texture(m, T3_EMISSIVE_MAP, art);
  t3_release(art);
  piece(parent, "MaskingArt", gb_geometry(&f), m, false, false);
  /* the light bar under the panel, tucked under its overhang (seen from above it is hidden; it lights the deck) */
  gb l = { 0 };
  gb_box(&l, VW(x0), VW(MASK_Y0 - 4), VW(MASK_Z + 40), VW(hx - 30), VW(3), VW(10), 0);
  t3_retain(bar_m);
  piece(parent, "LightBar", gb_geometry(&l), bar_m, false, false);
}

/* ── building ──────────────────────────────────────────────────────────── */

void view_init(cw_node root) {
  memset(&V, 0, sizeof V);
  V.root = root;
}

static t3_material *M_lane, *M_app, *M_gut, *M_cap, *M_kick, *M_pit, *M_curtain, *M_trim, *M_maskbox, *M_bar;

bool view_build_step(void) {
  static const char *const PART[] = { "elfbowl.alley0", "elfbowl.alley1", "elfbowl.alley2", "elfbowl.alley3", "elfbowl.alley4", "elfbowl.alley5", "elfbowl.alley6", "elfbowl.alley7", "elfbowl.alley8", "elfbowl.alley9" };
  CW_PROFILE_SCOPE(PART[V.step < 9 ? V.step : 9]);
  switch (V.step++) {
  case 0:
    V.alley = cw_node_new("Node3D", "Alley");
    cw_node_add_child(V.root, V.alley);
    M_lane = lacquer(texture(bw_tex_lane(), BW_LANE_TEX_W, BW_LANE_TEX_H, false), 1, 1, 1, 0.24f, 0.8f, 0.16f);
    return false;
  case 1:
    M_app = lacquer(texture(bw_tex_approach(), BW_APPROACH_TEX_W, BW_APPROACH_TEX_H, false), 1, 1, 1, 0.5f, 0.35f, 0.3f);
    /* the gutters: brushed aluminium, streaked along their run (the streaks vary its tint and roughness), so the lamps
     * and the lit lane spread along them as bright lines; the capping: a lacquered composite in teal with a satin coat;
     * the kickbacks: panels painted green with a candy-stripe band (tex.c) */
    {
      M_gut = standard(0.62f, 0.63f, 0.66f, 1, 1);
      t3_texture *tint = texture(bw_tex_brushed(false), BW_BRUSHED_TEX, BW_BRUSHED_TEX, true);
      t3_material_set_map(M_gut, tint), t3_release(tint);
      uint8_t *rp = bw_tex_brushed(true);
      t3_texture *rt = t3_texture_new(BW_BRUSHED_TEX, BW_BRUSHED_TEX, rp); /* linear: a roughness, not a colour */
      free(rp);
      rt->wrap_s = rt->wrap_t = T3_REPEAT, rt->anisotropy = 8, rt->generate_mipmaps = true;
      t3_material_set_texture(M_gut, T3_ROUGHNESS_MAP, rt), t3_release(rt);
    }
    M_cap = lacquer(NULL, 0.42f, 0.02f, 0.03f, 0.32f, 0.8f, 0.1f);
    M_kick = lacquer(texture(bw_tex_kick(), BW_KICK_TEX_W, BW_KICK_TEX_H, false), 1, 1, 1, 0.5f, 0.3f, 0.45f);
    /* the pit: black cushioning that takes no highlight (the pin light shines into it from in front of the rack) */
    M_pit = t3_mesh_physical_material_new(0xffffff);
    M_pit->color = (t3_color){ 0.006f, 0.006f, 0.007f }, M_pit->roughness = 1, M_pit->specular_intensity = 0;
    /* the curtain behind the deck: red velvet with a gold fringe, a stage for the elves */
    M_curtain = t3_mesh_physical_material_new(0xffffff);
    M_curtain->roughness = 0.9f, M_curtain->sheen = 1;
    M_curtain->sheen_color = (t3_color){ 0.9f, 0.25f, 0.3f }, M_curtain->sheen_roughness = 0.4f;
    {
      t3_texture *ct = texture(bw_tex_curtain(), BW_CURTAIN_TEX, BW_CURTAIN_TEX, true);
      t3_material_set_map(M_curtain, ct), t3_release(ct);
    }
    /* the capping's edge: brushed steel, rough enough that a lamp spreads along it instead of burning a point */
    M_trim = standard(0.95f, 0.72f, 0.32f, 0.35f, 1);
    M_maskbox = standard(0.45f, 0.06f, 0.08f, 0.45f, 0);
    M_bar = standard(0.1f, 0.1f, 0.1f, 0.5f, 0);
    M_bar->emissive = (t3_color){ 1.0f, 0.92f, 0.8f }, M_bar->emissive_intensity = 1.5f;
    return false;
  case 2: {
    view_ground_setup();
    /* our lane, and the lanes beside it */
    lane_module(V.alley, 0, true, M_lane, M_app, M_gut, M_cap, M_kick, M_pit, M_curtain, M_trim);
    return false;
  }
  case 3: {
    /* the masking panels, the ball returns, the carpet */
    masking(V.alley, 0, 0, M_maskbox, M_bar);
    return false;
  }
  case 4:
    return false;
  case 5: {
    /* the elves on the spots and the crowd, then (a step of its own) the workshop's dressing */
    elves_init(V.alley);
    return false;
  }
  case 6: {
    dress_build(V.alley);
    elves_set_raise(V.raise_px);
    dress_set_raise(V.raise_px);
    return false;
  }
  case 7: {
    /* the ball: layer 2, so the lane's mirror (the probe) leaves it out */
    /* the ball: a glass ornament in each seat's colour (view_ball_seat picks the bowler's) */
    const float (*SEAT)[3] = BW_SEAT_ORNAMENT;
    for (int k = 0; k < 4; k++) V.ball_m[k] = lacquer(texture(bw_tex_ornament(SEAT[k][0], SEAT[k][1], SEAT[k][2], k), BW_BALL_TEX_W, BW_BALL_TEX_H, false), 1, 1, 1, 0.16f, 1, 0.02f);
    for (int k = 0; k < 4; k++) V.ball_m[k]->metalness = 0.25f;
    t3_retain(V.ball_m[0]);
    V.ball = piece(V.alley, "Ball", t3_sphere_geometry_new(VW(BW_BALL_R), 64, 48), V.ball_m[0], true, true);
    cw_node_set(V.ball, "layers", cw_val_int(2));
    /* the winners' ornaments: the node is the ribbon's knot on the beam, the ornament hangs TROPHY_DROP below it */
    for (int k = 0; k < 4; k++) {
      V.trophy[k] = cw_node_new("Node3D", "Trophy");
      cw_node_add_child(V.alley, V.trophy[k]);
      t3_retain(V.ball_m[k]);
      cw_node orb = piece(V.trophy[k], "Ornament", t3_sphere_geometry_new(VW(TROPHY_R), 64, 48), V.ball_m[k], true, true);
      cw_node3d_set_position(orb, P3(0, -TROPHY_DROP, 0));
      gb g = { 0 };
      gb_cyl(&g, 0, VW(-TROPHY_DROP + TROPHY_R - 10), 0, VW(-TROPHY_DROP + TROPHY_R + 22), VW(24), 24, true);
      gb_band(&g, 0, VW(-TROPHY_DROP + TROPHY_R + 8), 0, VW(-TROPHY_DROP + TROPHY_R + 14), VW(24), VW(27), 24);
      float ring[25][3];
      for (int i = 0; i < 25; i++) {
        float a = 6.2831853f * (float)i / 24;
        ring[i][0] = VW(sinf(a) * 14), ring[i][1] = VW(-TROPHY_DROP + TROPHY_R + 36 + cosf(a) * 14), ring[i][2] = 0;
      }
      gb_tube(&g, (const float (*)[3])ring, 25, VW(3.5f), 10);
      piece(V.trophy[k], "OrnamentCap", gb_geometry(&g), standard(0.95f, 0.72f, 0.32f, 0.25f, 1), true, true);
      gb r = { 0 };
      gb_box(&r, 0, VW((-TROPHY_DROP + TROPHY_R + 50) * 0.5f), 0, VW(7), VW((TROPHY_DROP - TROPHY_R - 50) * 0.5f), VW(1.5f), 0);
      gb_ellipsoid(&r, 0, VW(-10), VW(-6), VW(22), VW(14), VW(8), 16); /* the bow at the knot */
      t3_material *rm = lacquer(NULL, 0.75f, 0.04f, 0.06f, 0.35f, 0.4f, 0.3f);
      piece(V.trophy[k], "Ribbon", gb_geometry(&r), rm, true, true);
      cw_node_set(V.trophy[k], "visible", cw_val_bool(false));
    }
    /* the pinsetter: the sweep, the setting table, the rake */
    gb s = { 0 };
    gb_box(&s, 0, 0, 0, VW(CAP_X - 4), VW(22), VW(8), 0);
    gb_box(&s, 0, VW(26), 0, VW(CAP_X - 4), VW(4), VW(10), 0);
    V.sweep = piece(V.alley, "Sweep", gb_geometry(&s), standard(0.75f, 0.75f, 0.78f, 0.25f, 1), true, true);
    gb t = { 0 };
    gb_box(&t, 0, 0, 0, VW(BW_LANE_W * 0.5f + 20), VW(6), VW(190), 0);
    for (int i = 0; i < 4; i++) gb_box(&t, VW(-160 + 106.0f * (float)i), VW(18), 0, VW(6), VW(12), VW(190), 0);
    V.table = piece(V.alley, "Table", gb_geometry(&t), standard(0.30f, 0.31f, 0.34f, 0.4f, 0.8f), true, true);
    gb r = { 0 };
    gb_box(&r, 0, 0, 0, VW(CAP_X - 4), VW(30), VW(10), 0);
    V.rake = piece(V.alley, "Rake", gb_geometry(&r), standard(0.06f, 0.06f, 0.07f, 0.5f, 0.4f), true, true);
    return false;
  }
  case 8: {
    /* the lamps over our lane (their shadows: the ball's and the pins'), the deck lamp under the masking panel, a
     * lamp over each lane beside ours, and the warm light that swells over the deck */
    const t3_color warm = { 1.0f, 0.90f, 0.78f };
    /* three.c lights a surface with eight spot lights at most, and the shadowed ones must be made first: four shadowed
     * (two lane lamps, the deck lamp, the lamp over the bowlers' end behind the ball returns, which throws their shadows
     * forward onto the approach), then four plain */
    for (int i = 0; i < 2; i++) {
      float z = 1000 + 1350 * (float)i;
      /* a cone that pools on our lane and its gutters and stops short of the next lane, whose lacquer would otherwise
       * mirror the lamp as a hot spot right under the camera */
      V.lamps[i] = spot(V.alley, "LaneLamp", P3(-120, 1400, z), P3(0, 0, z + 200), warm, 1500, 0.52f, 0.85f, true);
    }
    /* the pin light: over the lane in front of the rack, as an alley hangs it, so it lights the pins' faces down to
     * their bases (straight over the deck it lit only their heads: each pin's head shadowed its own neck and its belly
     * its lower half). High enough that the coat's highlight lands on the shoulder, not on the stripes; a little to the
     * right, so each back pin's shadow runs straight back from its base. A small normal bias keeps the shadow off the lit
     * side of the lathe's facets. */
    if (V.old_look) V.deck_light = spot(V.alley, "DeckLamp", P3(0, MASK_Y0 - 20, MASK_Z - 520), P3(0, 0, BW_PIN_ROW_Z + 120), (t3_color){ 1, 0.95f, 0.88f }, 700, 0.75f, 0.6f, true);
    else V.deck_light = spot(V.alley, "DeckLamp", P3(145, 780, BW_PIN_ROW_Z - 400), P3(0, 40, BW_PIN_ROW_Z + 130), (t3_color){ 1, 0.95f, 0.88f }, 1000, 0.5f, 0.6f, true);
    if (!V.old_look && !getenv("ELFBOWL_SHADOW_NORMAL_BIAS")) cw_node_set(V.deck_light, "shadow_normal_bias", cw_val_float(0.002f));
    spot(V.alley, "ApproachLamp", P3(PITCH * 0.5f, 1400, -1300), P3(PITCH * 0.3f, 0, 0), warm, 1500, 0.8f, 0.7f, true);
    /* the plain lamps light the lanes two and more away only: their cones stop short of our lane, so nothing of ours is
     * lit where its shadow should be (tests/bowling-ground.mjs) */
    /* the plain lamps light the dressing: the tree and its presents, the far side, the crowd */
    spot(V.alley, "TreeLamp", P3(300, 1400, 2500), P3(600, 300, 3500), warm, 1300, 0.6f, 0.6f, false);
    spot(V.alley, "ShelfLamp", P3(-250, 1400, 2900), P3(-820, 560, 3800), warm, 1300, 0.6f, 0.6f, false);
    spot(V.alley, "CrowdLamp", P3(-300, 1400, 2300), P3(520, 60, 2650), warm, 1000, 0.55f, 0.7f, false);
    /* a soft fill on the elves' faces from the camera's side */
    spot(V.alley, "ElfFill", P3(-900, 420, BW_PIN_ROW_Z), P3(0, 70, BW_PIN_ROW_Z + 130), (t3_color){ 1.0f, 0.93f, 0.85f }, 650, 0.32f, 0.8f, false);
    V.glow_light = cw_node_new("OmniLight3D", "DeckGlow");
    cw_node_add_child(V.alley, V.glow_light);
    cw_node3d_set_position(V.glow_light, P3(0, 300, BW_PIN_ROW_Z + 100));
    cw_node_set(V.glow_light, "color", cw_val_color(1, 0.7f, 0.35f, 1));
    cw_node_set(V.glow_light, "energy", cw_val_float(0));
    cw_node_set(V.glow_light, "range", cw_val_float(VW(1600)));
    cw_node_set(V.glow_light, "decay", cw_val_float(2));
    return true;
  }
  default: return true;
  }
}

/* ── every frame ───────────────────────────────────────────────────────── */

static void set_xform(cw_node n, cw_xform3 x) {
  cw_node3d_set_position(n, x.p);
  cw_node3d_set_quaternion(n, x.q);
}

/* the pinsetter's parts come down from out of frame: the higher they are in the cycle, the further above it they are
 * drawn (they rest out of sight, never hanging over the rack) */
static float lift_out(float y, float lo, float hi) {
  float k = (y - lo) / (hi - lo);
  k = k < 0 ? 0 : k > 1 ? 1 : k;
  return y + 1600 * k * k;
}

void view_sync(const bw_sim *s, float dt) {
  if (!cw_node_valid(V.ball)) return;
  V.t += dt;
  /* ELFBOWL_GROUND_RAISE (the grounding gate's control) draws them 5 cm up; ELFBOWL_GROUND_HIDE leaves them out (the
   * shadow check's reference picture) */
  cw_xform3 bx = cw_body3d_transform(s->ball);
  bx.p.y += VW(V.raise_px);
  set_xform(V.ball, bx);
  cw_node_set(V.ball, "visible", cw_val_bool(!V.hide));
  if (cw_node_valid(V.ret)) cw_node_set(V.ret, "visible", cw_val_bool(!V.hide));
  elves_sync(s, dt);
  dress_sync(dt, s->bumpers_up);
  /* the winners' ornaments swing a little on their ribbons and turn */
  {
    int n = 0, i = 0;
    for (int k = 0; k < 4; k++) n += (V.trophy_mask >> k) & 1;
    for (int k = 0; k < 4; k++) {
      bool on = (V.trophy_mask >> k) & 1;
      cw_node_set(V.trophy[k], "visible", cw_val_bool(on));
      if (!on) continue;
      float x = ((float)i - (float)(n - 1) * 0.5f) * 190, ph = (float)k * 1.7f;
      i++;
      cw_node3d_set_position(V.trophy[k], P3(x, TROPHY_KNOT_Y, TROPHY_KNOT_Z));
      t3_quat sw = t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 0, 0, 1 }, 0.035f * sinf(V.t * 1.3f + ph)), t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, 0.02f * sinf(V.t * 0.9f + ph)));
      cw_node3d_set_quaternion(V.trophy[k], t3_quat_multiply(sw, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, V.t * 0.6f + ph)));
    }
  }
  float sy = lift_out(s->sweep_y, SWEEP_DOWN, SWEEP_UP);
  cw_node3d_set_position(V.sweep, P3(0, sy, BW_PIN_ROW_Z - 110));
  /* the sweep and the rake stay out of sight: from the rack camera in front of the deck they read as bare bars across
   * the picture, and the elves hop off the deck by themselves (elves.c) while the bodies are carried away */
  cw_node_set(V.sweep, "visible", cw_val_bool(false));
  float ty = lift_out(s->table_y, TABLE_DOWN, TABLE_UP + 1);
  cw_node3d_set_position(V.table, P3(0, ty + 6, BW_PIN_ROW_Z + 160));
  cw_node_set(V.table, "visible", cw_val_bool(false)); /* the elves jump on and off it: drawn as their own hops (elves.c) */
  cw_xform3 rx = cw_body3d_transform(s->rake);
  set_xform(V.rake, rx);
  cw_node_set(V.rake, "visible", cw_val_bool(false));
  /* the celebration's light: swells over a third of a second, holds, then fades over two (never a flash) */
  if (V.glow_target > 0) {
    V.glow += dt / 0.35f;
    if (V.glow >= 1) V.glow = 1, V.glow_target = 0;
  } else if (V.glow > 0) V.glow = fmaxf(0, V.glow - dt / 2.2f);
  float k = V.glow * V.glow * (3 - 2 * V.glow);
  /* the flash check's control (ELFBOWL_FLASH_CONTROL): the glow strobes at 5 Hz, which the check must catch */
  const char *fc = cw_test_env("ELFBOWL_FLASH_CONTROL");
  /* the room is lit bright and warm, so the swell is a touch of gold: a strong warm light here washed the elves and
   * the deck out to pale orange (tests/elfbowl-strike.mjs measures it). ELFBOWL_STRIKE_OLD_GLOW (that check's
   * control) brings the old orange swell back */
  bool old_glow = cw_test_env("ELFBOWL_STRIKE_OLD_GLOW") && atoi(cw_test_env("ELFBOWL_STRIKE_OLD_GLOW"));
  float peak = old_glow ? (V.glow_kind > 1.5f ? 300.0f : 210.0f) : (V.glow_kind > 1.5f ? 30.0f : 22.0f);
  if (fx_off("glow")) peak = 0;
  if (V.glow > 0) cw_node_set(V.glow_light, "color", old_glow ? cw_val_color(1, 0.7f, 0.35f, 1) : cw_val_color(1, 0.88f, 0.62f, 1));
  if (fc && atoi(fc) && V.glow > 0) k = fmodf(V.t * 5, 1) < 0.5f ? 1 : 0, peak = 600.0f;
  cw_node_set(V.glow_light, "energy", cw_val_float(k * peak));
}

void view_ball_seat(int seat) {
  t3_object *grp = cw_node3d_object(V.ball);
  if (!grp || grp->child_count < 1 || grp->children[0]->type != T3_MESH) CW_FATAL("elfbowl: the ball has no mesh");
  t3_mesh *m = (t3_mesh *)grp->children[0];
  t3_material *want = V.ball_m[((seat % 4) + 4) % 4];
  if (m->materials[0] != want) t3_retain(want), t3_release(m->materials[0]), m->materials[0] = want;
}

void view_celebrate(int kind) {
  V.glow_target = 1, V.glow_kind = (float)kind;
}

/* The cameras, each a shot: where the eye is, what it looks at (px) and its vertical field of view. The camera eases
 * from one shot to the next.
 *
 *   aim     far behind and above the bowler, looking down the lane on a long lens: the ornament whole at the bottom of
 *           the frame, the rack at the far end under the score cards with the elves about 120 px tall. High enough
 *           (6.5 degrees down at the rack) that the hats and faces of the three elves standing two rows behind others
 *           show over their heads, so all ten read; the room runs back far enough (dress.c RZ0) to hold the eye
 *   chase   the ball's run: the camera rides behind it, and from half way down closes in on the rack
 *   rack    the rack close up from in front and to the bowler's left, low enough that a standing elf reads as standing
 *           and a falling one as falling: the turn's hello, the crash and the count
 *   crash   the moment the ball reaches the rack: the rack shot pulled back and up a touch, so the elves the ball throws
 *           into the air stay in the frame as they fly, bounce off the kickbacks and drop into the pit (it eases there,
 *           never shakes; the pad rumbles instead)
 *   party   the results: the rack from in front, the elves cheering under the winner's ornament */
typedef struct { float ex, ey, ez, tx, ty, tz, fov; } shot;

static shot aim_shot(float stance) { return (shot){ stance * 0.35f, 972, -3400, stance * 0.18f, -129, 3000, 8.9f }; }
static const shot RACK_SHOT = { -235, 285, 2990, -10, 62, 3900, 30 };
static const shot CRASH_SHOT = { -300, 380, 2760, -10, 150, 3960, 33 };
static const shot PARTY_SHOT = { 60, 260, 2700, 180, 230, 3800, 30 };

static shot chase_shot(float bx, float bz) {
  return (shot){ bx * 0.55f, 330, bz - 1250, bx * 0.4f, -20, bz + 2400, 19 };
}

static shot mix(shot a, shot b, float t) {
  return (shot){ a.ex + (b.ex - a.ex) * t, a.ey + (b.ey - a.ey) * t, a.ez + (b.ez - a.ez) * t, a.tx + (b.tx - a.tx) * t,
                 a.ty + (b.ty - a.ty) * t, a.tz + (b.tz - a.tz) * t, a.fov + (b.fov - a.fov) * t };
}

static void place(cw_node camera, shot s) {
  cw_node3d_set_position(camera, P3(s.ex, s.ey, s.ez));
  cw_node3d_look_at(camera, P3(s.tx, s.ty, s.tz), (t3_vec3){ 0, 1, 0 });
  cw_node_set(camera, "fov", cw_val_float(s.fov));
}

static struct { shot now; float hold, rack_t; bool set, party; } CAM;

void view_camera_show_rack(float secs) { CAM.rack_t = secs; }
void view_camera_release(void) { CAM.rack_t = 0, CAM.hold = 0; }
void view_camera_party(bool on) {
  CAM.party = on;
  if (!on) V.trophy_mask = 0;
}
void view_trophy(int winner_mask) { V.trophy_mask = winner_mask & 15; }

void view_camera(cw_node camera) {
  CAM.now = aim_shot(0), CAM.set = true;
  place(camera, CAM.now);
}

void view_camera_update(cw_node camera, const bw_sim *s, float dt) {
  float bx, by, bz;
  bw_sim_ball_pos(s, &bx, &by, &bz);
  if (!CAM.set) CAM.now = aim_shot(0), CAM.set = true;
  shot want = aim_shot(s->rolling ? 0 : bx);
  /* Bring the ornament clear of the hints by the time the player starts pulling. */
  float rate = 7.5f;
  if (CAM.party) {
    want = PARTY_SHOT, rate = 1.6f;
  } else if (s->rolling) {
    /* ride behind the ball, then close in on the rack as it arrives: by the head pin the rack fills the frame */
    float cz = fminf(bz, BW_PIN_ROW_Z - 900);
    float u = (bz - BW_FOUL_Z) / (BW_PIN_ROW_Z - BW_FOUL_Z);
    u = u < 0.45f ? 0 : u > 0.92f ? 1 : (u - 0.45f) / 0.47f;
    want = mix(chase_shot(bx, cz), RACK_SHOT, u * u * (3 - 2 * u));
    rate = 4.5f;
    if (s->hit_rack) want = CRASH_SHOT, rate = 2.6f; /* the crash: ease back to hold the scatter */
    CAM.hold = 1.6f; /* the count, and the elves hopping back up while the pinsetter sweeps */
  } else if (CAM.rack_t > 0) {
    /* a turn begins: a look at the elves waving, then back to the ball */
    CAM.rack_t -= dt;
    want = RACK_SHOT;
  } else if (CAM.hold > 0) {
    CAM.hold -= dt;
    want = CAM.now;
  }
  float k = 1 - expf(-dt * rate);
  CAM.now = mix(CAM.now, want, k);
  place(camera, CAM.now);
}

/* ── the grounding gate ─────────────────────────────────────────────────── */

static int ground_cam = -1;

void view_ground_setup(void) {
  if (ground_cam >= 0) return;
  V.raise_px = getenv("ELFBOWL_GROUND_RAISE") ? 0.05f * 90.0f : 0; /* 5 cm in render units */
  V.hide = getenv("ELFBOWL_GROUND_HIDE") != NULL;
  V.solo = getenv("ELFBOWL_PIN_SOLO") != NULL;
  V.old_look = getenv("ELFBOWL_PIN_LOOK_OLD") != NULL;
  V.uncaptured = getenv("ELFBOWL_PIN_UNCAPTURED") != NULL;
  if (V.uncaptured) {
    cw_node p = cw_node_get(V.root, "Probe");
    if (!cw_node_valid(p)) CW_FATAL("elfbowl: the scene has no Probe");
    cw_node_set(p, "cull_mask", cw_val_int(9));
  }
  if (V.old_look) {
    /* the control: the lane's probe as it was (its box over the rack too, captured 9.6 units in front of the head pin)
     * and no deck probe */
    cw_node p = cw_node_get(V.root, "Probe"), d = cw_node_get(V.root, "DeckProbe");
    if (!cw_node_valid(p) || !cw_node_valid(d)) CW_FATAL("elfbowl: the scene has no Probe or DeckProbe");
    cw_node_set(p, "position", cw_val_vec3(0, 4, 26));
    cw_node_set(p, "size", cw_val_vec3(16, 12, 64));
    cw_node_set(p, "origin_offset", cw_val_vec3(0, -2.5f, 6));
    cw_node_free(d);
  }
  ground_cam = getenv("ELFBOWL_GROUND_CAM") ? atoi(getenv("ELFBOWL_GROUND_CAM")) : 0;
}

int view_ground_cam(void) { return ground_cam < 0 ? 0 : ground_cam; }
float view_raise_px(void) { return V.raise_px; }
bool view_hidden_props(void) { return V.hide; }

float view_ground_worst(const bw_sim *s, int *n, const char **what) {
  float worst = 0;
  const char *w = "";
  int k = 0;
  for (int i = 0; i < V.nground; i++, k++)
    if (fabsf(V.ground[i].gap) > fabsf(worst)) worst = V.ground[i].gap, w = V.ground[i].what;
  /* the pins standing on the deck and the ball at the foul line, as drawn */
  for (int i = 0; i < 10; i++) {
    const bw_pin *p = &s->pins[i];
    if (p->parked || p->down || p->lifted) continue;
    cw_xform3 x = cw_body3d_transform(p->body);
    float uy = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
    if (uy < 0.999f) continue;
    float gap = x.p.y * BW_PPM - BW_PIN_H * 0.5f + V.raise_px;
    k++;
    if (fabsf(gap) > fabsf(worst)) worst = gap, w = "pin on the deck";
  }
  if (!s->rolling) {
    cw_xform3 b = cw_body3d_transform(s->ball);
    float gap = b.p.y * BW_PPM - BW_BALL_R + V.raise_px;
    k++;
    if (fabsf(gap) > fabsf(worst)) worst = gap, w = "ball on the approach";
  }
  *n = k, *what = w;
  return worst;
}

/* the low cameras: 1 behind the rack in the pit, looking back up the lane along the deck; 2 low on the lane beyond
 * the foul line, looking back at the ball and the ball return; 3 level with the head pin, in front of it, close (the
 * pin check, tests/bowling-pin.mjs) */
bool view_ground_camera(cw_node camera) {
  if (ground_cam <= 0) return false;
  if (ground_cam == 1) {
    cw_node3d_set_position(camera, P3(-60, 95, 4330));
    cw_node3d_look_at(camera, P3(0, 20, 3760), (t3_vec3){ 0, 1, 0 });
    cw_node_set(camera, "fov", cw_val_float(36));
  } else if (ground_cam == 3) {
    cw_node3d_set_position(camera, P3(0, BW_PIN_H * 0.5f, BW_PIN_ROW_Z - 700));
    cw_node3d_look_at(camera, P3(0, BW_PIN_H * 0.5f, BW_PIN_ROW_Z), (t3_vec3){ 0, 1, 0 });
    cw_node_set(camera, "fov", cw_val_float(14));
  } else {
    cw_node3d_set_position(camera, P3(150, 110, 1180));
    cw_node3d_look_at(camera, P3(150, 20, 0), (t3_vec3){ 0, 1, 0 });
    cw_node_set(camera, "fov", cw_val_float(40));
  }
  cw_node_set(camera, "near", cw_val_float(0.1f));
  return true;
}

/* the bases the shadow check measures under: the point of each base nearest the camera, in world px, and its radius.
 * Ten pins (cam 1), or the ball and the ball return's base (cam 2). */
int view_ground_bases(const bw_sim *s, float (*out)[4], int cap) {
  int n = 0;
  if (ground_cam == 1) {
    for (int i = 0; i < 10 && n < cap; i++) {
      cw_xform3 x = cw_body3d_transform(s->pins[i].body);
      float r = BW_PIN_R * 0.426f;
      out[n][0] = x.p.x * BW_PPM, out[n][1] = 0, out[n][2] = x.p.z * BW_PPM + r, out[n][3] = r, n++;
    }
  } else if (ground_cam == 2) {
    cw_xform3 b = cw_body3d_transform(s->ball);
    out[n][0] = b.p.x * BW_PPM, out[n][1] = 0, out[n][2] = b.p.z * BW_PPM + BW_BALL_R * 0.2f, out[n][3] = BW_BALL_R * 0.35f, n++;
    /* a flat base (no ground under it to see): its radius negative */
    if (n < cap) out[n][0] = V.ret_x, out[n][1] = 0, out[n][2] = V.ret_z1, out[n][3] = -V.ret_w, n++;
  } else if (ground_cam == 3 && cap >= 2) {
    /* the head pin's foot and crown on its axis: the pin check measures heights on the pin between them */
    cw_xform3 x = cw_body3d_transform(s->pins[0].body);
    float base = x.p.y * BW_PPM - BW_PIN_H * 0.5f;
    out[n][0] = x.p.x * BW_PPM, out[n][1] = base, out[n][2] = x.p.z * BW_PPM, out[n][3] = 1, n++;
    out[n][0] = x.p.x * BW_PPM, out[n][1] = base + BW_PIN_H, out[n][2] = x.p.z * BW_PPM, out[n][3] = 1, n++;
  }
  return n;
}
