/* The camera: one view of the whole board's width the camera can hold (VIEW_COLS columns, all seven rows), high and
 * looking down across it, following the train east so the engine stays a quarter in from the left and the track to
 * lay is ahead of it. At a round's end it comes down to the station; on the title it drifts along with the train. */
#include "game.h"

#include "cartwheel/pick3d.h"

static cw_node cam;
static float cx, cz_off;
static bool snapped;
/* the play camera: its distance from the board's middle, its pitch down, its field of view, the look point's offset
 * toward the camera (the "view" request changes them, for tuning) */
static float V_DIST = 42, V_PITCH = 0.74f, V_FOV = 38, V_DZ = 2.2f;
static void cmd_view(int argc, const char **argv, cw_reply *r) {
  if (argc >= 5) V_DIST = (float)atof(argv[1]), V_PITCH = (float)atof(argv[2]), V_FOV = (float)atof(argv[3]), V_DZ = (float)atof(argv[4]);
  cw_node_set(cam, "fov", cw_val_float(V_FOV));
  cw_reply_printf(r, "{\"dist\":%.2f,\"pitch\":%.3f,\"fov\":%.1f,\"dz\":%.2f}", V_DIST, V_PITCH, V_FOV, V_DZ);
}
cw_node view_camera(void) { return cam; }

void view_init(void) {
  cam = cw_node_get(world_level(), "Camera1");
  cw_node_set(cam, "fov", cw_val_float(V_FOV));
  cw_debug_command("view", "view dist pitch fov dz: the play camera (tuning)", cmd_view);
}

/* the camera looking at (x, z) on the board from its usual height and angle */
static void aim(float x, float z, float dist, float pitch, float yaw_off) {
  float cp = cw_cos(pitch), sp = cw_sin(pitch);
  t3_vec3 at = { x, 0, z };
  t3_vec3 eye = { x + cw_sin(yaw_off) * dist * cp, dist * sp, z + cw_cos(yaw_off) * dist * cp };
  cw_node3d_set_position(cam, eye);
  cw_node3d_look_at(cam, at, (t3_vec3){ 0, 1, 0 });
}

/* the left edge of the columns shown, as a float: the engine a quarter in */
static float left_x(const sim_game *G) {
  t3_vec3 e = train3d_engine_pos();
  float W = (float)G->L.w * TILE, span = (float)VIEW_COLS * TILE;
  float l = e.x - 3.4f * TILE;
  if (G->state == RS_LOOK || e.x == 0) l = 0;
  return clampf(l, 0, W - span);
}

void view_snap(const sim_game *G) {
  cx = left_x(G) + (float)VIEW_COLS * TILE * 0.5f;
  snapped = true;
}

void view_tick(const sim_game *G, float dt) {
  float want = left_x(G) + (float)VIEW_COLS * TILE * 0.5f;
  if (!snapped) cx = want, snapped = true;
  cx += (want - cx) * fminf(1, dt * 1.6f);
  cz_off = 0;
  aim(cx, (float)ROWS * TILE * 0.5f + V_DZ, V_DIST, V_PITCH, 0);
}

void view_attract(const sim_game *G, float t) {
  (void)t;
  float want = left_x(G) + (float)VIEW_COLS * TILE * 0.5f;
  cx += (want - cx) * 0.03f;
  aim(cx, (float)ROWS * TILE * 0.5f + 2.0f, 38, 0.72f, 0.18f * cw_sin(t * 0.12f));
}

void view_end(const sim_game *G, float t) {
  /* down to the goal: the train at the platform, the kids in front */
  t3_vec3 g = tile_pos(G->L.w - 2, 0);
  for (int r = 0; r < ROWS; r++)
    if (G->L.t[r][G->L.w - 1].terrain == T_GOAL) g = tile_pos(G->L.w - 2, r);
  if (G->state == RS_OUT) g = train3d_engine_pos();
  float k = clampf(t / 2.5f, 0, 1), e = k * k * (3 - 2 * k);
  float x = cx + (g.x - 2 - cx) * e, z = ((float)ROWS * TILE * 0.5f + 1.5f) + (g.z + 1.0f - ((float)ROWS * TILE * 0.5f + 1.5f)) * e;
  aim(x, z - 0.5f * e, V_DIST + (21 - V_DIST) * e, V_PITCH + (0.5f - V_PITCH) * e, -0.18f * e + 0.05f * cw_sin(t * 0.3f) * e);
}

bool view_project(t3_vec3 p, cw_vec2 *out) {
  cw_vec2 cv = cw_r2d_canvas_size();
  float depth;
  *out = cw_camera3d_world_to_screen(cam, (cw_rect){ 0, 0, cv.x, cv.y }, p, &depth);
  return depth > 0;
}
