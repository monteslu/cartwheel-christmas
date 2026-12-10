/* The camera: one shared view of the counter. In play it frames every board and the tallest house with room for the
 * pieces coming down (and the HUD's top bar), easing out as the houses grow and in as they fall; at the judging it
 * comes close to the house being judged; at the end to the podium; behind the title it drifts along the counter.
 * It never shakes (the mixer rattles the boards and the pads, not the picture). */
#include "game.h"

#include "cartwheel/pick3d.h"

static cw_node cam;
static float cx, cy, dist, fov = 36;
static bool have;

void view_init(void) {
  cam = cw_node_get(world_level(), "Camera");
  if (!cw_node_valid(cam)) CW_FATAL("gingerbread: main.cwscene has no Camera");
}
cw_node view_camera(void) { return cam; }

static void place(float x, float y, float d, float tilt, float f) {
  cw_node3d_set_position(cam, (t3_vec3){ x, y + d * tilt, d });
  cw_node3d_look_at(cam, (t3_vec3){ x, y, 0 }, (t3_vec3){ 0, 1, 0 });
  cw_node_set(cam, "fov", cw_val_float(f));
}

/* the distance that shows w metres across and h up at the boards' plane */
static float fit(float w, float h, float f) {
  float tv = tanf(f * 0.5f * 3.14159265f / 180), th = tv * 16.0f / 9.0f;
  return fmaxf(w * 0.5f / th, h * 0.5f / tv);
}

void view_tick(const sim_game *g, float dt, bool snap) {
  float x0 = 1e9f, x1 = -1e9f, top = 4.2f;
  for (int b = 0; b < g->boards; b++) {
    float bx = board_x(g, b), hw = g->b[b].half_w;
    x0 = fminf(x0, bx - hw - 0.4f), x1 = fmaxf(x1, bx + hw + 0.4f);
    top = fmaxf(top, g->b[b].top + 0.8f);
  }
  /* the bakers beside the boards */
  if (g->mode == MODE_CONTEST) x1 += 1.5f, x0 -= 0.4f;
  else x0 -= 1.6f, x1 += 1.6f;
  for (int s = 0; s < g->seats; s++)
    if (g->s[s].piece >= 0) top = fmaxf(top, g->b[g->s[s].board].p[g->s[s].piece].y + 0.9f);
  /* the HUD's top bar takes a ninth of the screen, the counter's front edge shows at the foot */
  float bottom = -1.5f, h = (top - bottom) * 1.14f, w = x1 - x0;
  float tx = (x0 + x1) * 0.5f, ty = bottom + h * 0.5f, td = fit(w, h, fov);
  if (snap || !have) cx = tx, cy = ty, dist = td, have = true;
  else {
    float k = 1 - expf(-dt * 1.6f);
    cx += (tx - cx) * k, cy += (ty - cy) * k, dist += (td - dist) * k;
  }
  place(cx, cy, dist, 0.16f, fov);
}

void view_judge(const sim_game *g, int b, float t) {
  float hw = g->b[b].half_w;
  /* the house and, to its right, the judges' row (their cards held up beside it, never over it) */
  float x0 = board_x(g, b) - hw - 0.5f, x1 = judge_x(g, b, 2) + judge_gap(g) * 0.5f + 0.3f, bx = (x0 + x1) * 0.5f;
  float top = fmaxf(3.0f, g->b[b].height + 1.4f);
  float h = (top + 1.6f) * 1.1f, w = x1 - x0; /* the judges' feet at the foot of the picture, the house's top under the HUD's words */
  float k = fminf(1, t / 0.7f);
  k = k * k * (3 - 2 * k);
  float td = fit(w, h, fov), ty = -1.2f + h * 0.5f;
  (void)k;
  const float e = 0.07f; /* about half a second to settle on the next house */
  cx += (bx - cx) * e, cy += (ty - cy) * e, dist += (td - dist) * e;
  place(cx, cy, dist, 0.12f, fov);
}

void view_results(float t) {
  float k = fminf(1, t / 1.5f);
  k = k * k * (3 - 2 * k);
  float td = 8.5f, ty = 1.8f;
  cx += (0 - cx) * k * 0.1f, cy += (ty - cy) * k * 0.1f, dist += (td - dist) * k * 0.1f;
  place(cx, cy, dist, 0.12f, fov);
}

void view_attract(float t) {
  /* slowly along the counter and back, a little closer than in play */
  float x = 3.2f * sinf(t * 0.07f), d = 13.5f + 1.5f * sinf(t * 0.05f);
  cx = x, cy = 3.6f, dist = d, have = true;
  place(cx, cy, dist, 0.14f, fov);
}

bool view_project(t3_vec3 p, cw_vec2 *out) {
  float d;
  *out = cw_camera3d_world_to_screen(cam, cw_rect_make(0, 0, 1920, 1080), p, &d);
  return d > 0;
}
