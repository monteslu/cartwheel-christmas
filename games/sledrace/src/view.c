/* The cameras: one chase camera per person (split screen: 1 full, 2 side by side, 3 and 4 in quadrants, the spare
 * quadrant the course map). Each keeps its vertical field of view (a narrow view sees less to the sides, never a
 * squashed picture) and widens a little with speed. A chase camera eases after its sled with a critically damped
 * spring, rises over a jump to keep the landing in the picture, and never shakes: bumps and landings rumble the pad.
 * The title flies down the hill; the line-up looks up the grid; the results swing round the finish. */
#include "game.h"

#define CAMS 4
static cw_node cam[CAMS];
static int views_now = -1;
typedef struct {
  t3_vec3 p, look, vel, last_target;
  float fov, h_air;
  bool cut;
  t3_vec3 p0, l0, p1, l1;
  float f0, f1;
} chase;
static chase C[CAMS];
static float d_cam[6];

cw_node view_camera(int i) { return cam[i < 0 || i >= CAMS ? 0 : i]; }

void view_init(void) {
  cw_debug_f32_array("view.cam0", d_cam, 6);
  cw_node lv = world_level();
  for (int i = 0; i < CAMS; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Camera%d", i + 1);
    cam[i] = cw_node_get(lv, nm);
    if (!cw_node_valid(cam[i])) cw_error("sledrace: main.cwscene has no %s", nm);
    C[i].cut = true;
  }
}

void view_setup(int views) {
  if (views == views_now) return;
  views_now = views;
  cw_node cams[CAMS] = { cam[0], cam[1], cam[2], cam[3] };
  if (views <= 1) {
    cw_pipeline *pl = cw_pipeline_of(cw_scene_app_tree());
    cw_pipeline_set_views(pl, NULL, 0);
    cw_node_set(cam[0], "current", cw_val_bool(true));
  } else {
    cw_pipeline *pl = cw_pipeline_of(cw_scene_app_tree());
    cw_pipeline_split(pl, cams, views);
    cw_pipeline_set_views_shared_post(pl, true);
  }
  for (int i = 0; i < CAMS; i++) C[i].cut = true;
}

static float clampf_v(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static t3_vec3 vadd(t3_vec3 a, t3_vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static t3_vec3 vsub(t3_vec3 a, t3_vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static t3_vec3 vmul(t3_vec3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }

/* a critically damped spring toward a moving target, frequency w (rad/s): it matches the target's velocity, so a
 * steady chase has no lag, only the jolts are smoothed */
static void spring(t3_vec3 *p, t3_vec3 *v, t3_vec3 target, t3_vec3 target_v, float w, float dt) {
  float a = w * w, b = 2 * w;
  t3_vec3 acc = vadd(vmul(vsub(target, *p), a), vmul(vsub(target_v, *v), b));
  *v = vadd(*v, vmul(acc, dt));
  *p = vadd(*p, vmul(*v, dt));
}

static void set_cam(int i, t3_vec3 p, t3_vec3 look, float fov) {
  cw_node3d_set_position(cam[i], p);
  cw_node3d_look_at(cam[i], look, v3(0, 1, 0));
  cw_node_set(cam[i], "fov", cw_val_float(fov));
}

/* the chase: close behind the sled and a little above it, looking down past the kid along the course's heading (not
 * the sled's, which swings in a carve or spins in a trick), so the kid and the sled fill the lower middle of the view
 * and the lane, its kerbs and its dressing rush past. Into a turn the camera swings out to the side a little, so the
 * kid is seen three-quarters on (the cheek, the grin, the sled's side) rather than as a back; a quadrant (three or four
 * views) sits a little closer, so the kids stay big in a small view. The field of view swells gently with speed and a
 * little more on a boost (eased, never a jolt). */
static float side_k[CAMS];
static void chase_target(const sim_race *R, int i, int views, t3_vec3 *eye, t3_vec3 *look, float *fov) {
  const sim_hill *h = R->hill;
  const sim_racer *r = &R->r[i];
  float back = views > 2 ? 2.5f : 2.4f, rise = 1.5f;
  if (R->state == RACE_COUNT) back += 1.8f, rise += 0.9f; /* on the grid: the whole sled in view, over the heads of the row behind */
  /* the swing: toward the outside of the turn the course bends into, and the way the kid leans; eased (view_tick) */
  float k = sim_lerp_at(h, h->k, r->s + 6), want = clampf_v(k * 55.0f - r->lean * 0.6f, -1, 1);
  if (R->state != RACE_GO || r->air) want *= 0.4f;
  /* through a candy-cane gate the camera keeps in line behind the sled, clear of the posts */
  for (int g = 0; g < h->gates; g++)
    if (h->gate[g].s > r->s - 6 && h->gate[g].s < r->s + 14) want = 0;
  side_k[i] += (want - side_k[i]) * 0.035f;
  float sw = side_k[i] * (views > 2 ? 1.1f : 1.35f);
  float s = r->s, d = r->d * 0.92f + sw;
  float bx, bz, ax, az;
  sim_world(h, s - back, d, &bx, &bz);
  sim_world(h, s + 8.0f, r->d * 0.9f - sw * 0.5f, &ax, &az);
  float ground_b = sim_surface(h, s - back, d);
  float ground_here = sim_surface(h, s, r->d);
  float above = r->y - ground_here;
  /* off a jump the camera rises only part of the way with the sled, so the kid climbs up the frame over their shadow
   * and the air reads as air */
  float ey = fmaxf(ground_b + rise + 0.2f, ground_here + rise + above * 0.4f);
  *eye = v3(bx, ey, bz);
  float ly = ground_here + 0.45f + above * 0.4f;
  *look = v3(ax, fminf(ly, sim_surface(h, s + 8.0f, r->d) + 0.3f + above * 0.45f), az);
  *fov = (views > 2 ? 56.0f : 52.0f) + clampf_v(r->v - 10, 0, 16) * 0.4f + (r->boost_t > 0 || r->start_boost_t > 0 ? 4.0f : 0) + r->tuck_k * 2.0f;
}

void view_tick(const sim_race *R, int views, float dt) {
  for (int i = 0; i < views && i < CAMS; i++) {
    chase *c = &C[i];
    t3_vec3 eye, look;
    float fov;
    chase_target(R, i, views, &eye, &look, &fov);
    c->p0 = c->p, c->l0 = c->look, c->f0 = c->fov;
    if (c->cut) {
      c->p = eye, c->look = look, c->fov = fov, c->vel = v3(0, 0, 0), c->last_target = eye;
      c->p0 = c->p, c->l0 = c->look, c->f0 = c->fov;
      c->cut = false;
    } else {
      t3_vec3 tv = vmul(vsub(eye, c->last_target), 1.0f / dt);
      c->last_target = eye;
      spring(&c->p, &c->vel, eye, tv, 7.0f, dt);
      c->look = vadd(c->look, vmul(vsub(look, c->look), 1 - cw_exp(-dt * 14)));
      c->fov += (fov - c->fov) * (1 - cw_exp(-dt * 1.8f));
    }
    /* never under the snow */
    float g = world_ground(c->p.x, c->p.z) + 0.8f;
    if (c->p.y < g) c->p.y = g;
    c->p1 = c->p, c->l1 = c->look, c->f1 = c->fov;
    if (i == 0) d_cam[0] = c->p.x, d_cam[1] = c->p.y, d_cam[2] = c->p.z, d_cam[3] = eye.x, d_cam[4] = eye.y, d_cam[5] = eye.z;
  }
}

/* between ticks */
void view_draw(int views, float alpha);
void view_draw(int views, float alpha) {
  for (int i = 0; i < views && i < CAMS; i++) {
    chase *c = &C[i];
    t3_vec3 p = vadd(c->p0, vmul(vsub(c->p1, c->p0), alpha)), l = vadd(c->l0, vmul(vsub(c->l1, c->l0), alpha));
    set_cam(i, p, l, c->f0 + (c->f1 - c->f0) * alpha);
  }
}

/* the title: a slow flight down the hill, high and to the side, looking along the course */
void view_attract(const sim_hill *h, float t) {
  float s = fmodf(t * 9.0f, h->len - 120) + 20;
  float side = cw_sin(t * 0.07f) * 14;
  float x, z, lx, lz;
  sim_world(h, s - 14, side, &x, &z);
  sim_world(h, s + 26, 0, &lx, &lz);
  float y = sim_ground_height(h, x, z) + 7.5f, ly = sim_surface(h, s + 26, 0) + 1.0f;
  set_cam(0, v3(x, y, z), v3(lx, ly, lz), 55);
  for (int i = 0; i < CAMS; i++) C[i].cut = true;
}

/* the line-up: each person's view on their own kid from the front and a little above, the grid behind */
void view_lineup(const sim_race *R, int views) {
  const sim_hill *h = R->hill;
  for (int i = 0; i < views && i < CAMS; i++) {
    const sim_racer *r = &R->r[i];
    float x, z, lx, lz;
    float side = views == 1 ? 0 : 0.8f;
    sim_world(h, r->s + (views == 1 ? 7.5f : 3.6f), r->d + side, &x, &z);
    sim_world(h, r->s - (views == 1 ? 3.0f : 0.0f), views == 1 ? 0 : r->d, &lx, &lz);
    float y = sim_surface(h, r->s, r->d) + (views == 1 ? 2.6f : 1.5f);
    set_cam(i, v3(x, y, z), v3(lx, sim_surface(h, r->s, r->d) + 0.55f, lz), views == 1 ? 50 : 48);
    C[i].cut = true;
  }
}

/* the results: the camera swings slowly round the finish area where the racers have parked */
void view_results(const sim_race *R, float t) {
  const sim_hill *h = R->hill;
  /* from down the runout, looking back up at the podium with the finish arch and the hill behind it */
  float s = h->len + PODIUM_S, x, z, cx, cz;
  sim_world(h, s, 0, &cx, &cz);
  float a = 0.2f * cw_sin(t * 0.18f), dist = 8.6f - 1.2f * fminf(t / 4, 1); /* close enough that the podium and the kids fill the frame */
  sim_world(h, s + dist * cw_cos(a), dist * cw_sin(a), &x, &z);
  float g = sim_surface(h, s, 0);
  set_cam(0, v3(x, g + 1.45f, z), v3(cx, g + 2.15f, cz), 54);
  for (int i = 0; i < CAMS; i++) C[i].cut = true;
}

bool view_project(int view, t3_vec3 p, cw_vec2 *out) {
  (void)view, (void)p, (void)out;
  return false;
}
