/* The street at night (game.h): three houses the choir sings to, their neighbours, a second row of houses and hills
 * behind, lamps, pines, fences, a snowman and the big tree; the sky (sky.inc, from sleigh); the camera. Each house the
 * choir sings to starts dark and lights up with the singing: its windows one by one, the string lights along its
 * eave, and when every caroler sings its last Together chord the door swings open on a warm hall, the porch lamps
 * come on and the family steps out waving. Models: the houses and the hand lantern by tools/blender/models.py, the
 * rest from sleigh (CREDITS). Render only: nothing here feeds the rules. */
#include "game.h"

#define HOUSE_DX 11.0f     /* between the houses sung to */
#define HOUSE_Z (-5.4f)    /* their centres */
#define CHOIR_Z 1.25f
#define NH CN_HOUSES
#define MAX_GROUNDED 160

enum { M_COTTAGE, M_TWOSTORY, M_DORMER, M_TOWN, M_LAMP, M_PINE, M_PINE_TALL, M_BIG_TREE, M_BENCH, M_FENCE, M_BUSH, M_SNOWMAN,
       M_KID_A, M_KID_B, M_KID_C, M_PRESENT, M_COUNT };
static const char *const MODEL_FILE[M_COUNT] = {
  "models/house_cottage.glb", "models/house_twostory.glb", "models/house_dormer.glb", "models/townhouse.glb",
  "models/lamp_post.glb", "models/pine.glb", "models/pine_tall.glb", "models/big_tree.glb", "models/bench.glb",
  "models/fence.glb", "models/bush_lights.glb", "models/snowman.glb", "models/kid_a.glb", "models/kid_b.glb",
  "models/kid_c.glb", "models/present.glb",
};
static cw_res RES[M_COUNT];
/* the house palettes: walls, roof, shutters, door */
static const uint32_t PALETTE[8][4] = {
  { 0x2F8F9D, 0x3B4A78, 0x1E5C4A, 0xB02A37 }, { 0xE0A93B, 0x6A3B3B, 0x2E4F8A, 0x2E6B57 },
  { 0x8E6BBF, 0x37404F, 0xE0A93B, 0xC8303A }, { 0xE07A5F, 0x3D4660, 0xF2EEE4, 0x1F4E7A },
  { 0x6FBF8E, 0x7A3240, 0xC8303A, 0x8E2230 }, { 0x5B8FD9, 0x4A3B5C, 0xF2EEE4, 0xE0A93B },
  { 0xEFE3C8, 0x2E6B57, 0xC8303A, 0x2E6B57 }, { 0xB3443A, 0x34384A, 0xF2EEE4, 0x1F4E7A },
};
/* each carol's three houses (kind, palette) and its two neighbours */
static const int8_t STREET[CN_SONGS][5][2] = {
  { { M_COTTAGE, 0 }, { M_TWOSTORY, 2 }, { M_DORMER, 4 }, { M_TOWN, 7 }, { M_TWOSTORY, 5 } },
  { { M_DORMER, 3 }, { M_TOWN, 7 }, { M_COTTAGE, 1 }, { M_COTTAGE, 6 }, { M_DORMER, 2 } },
  { { M_TWOSTORY, 6 }, { M_COTTAGE, 5 }, { M_TOWN, 3 }, { M_DORMER, 0 }, { M_COTTAGE, 4 } },
  { { M_TOWN, 7 }, { M_DORMER, 2 }, { M_TWOSTORY, 0 }, { M_COTTAGE, 3 }, { M_TOWN, 5 } },
};

typedef struct {
  t3_object *root, *door;
  float x, door_x, door_z, door_y, front_z;
  t3_material *win[12], *bulb[4], *inside, *transom, *lamp;
  int nwin;
  t3_color bulb_base[4];
  float lit, door_open, star_swell, family_t;
  bool opened;
  cw_node porch, glow;
  t3_material *pool;
  t3_object *family[2], *wave[2];
} house_vis;

static struct {
  t3_object *street, *sky, *moon;
  house_vis h[NH + 2];
  cw_node lights[48];
  int nlights;
  struct { t3_object *o; float base; } grounded[MAX_GROUNDED];
  int ngrounded, built;
  float lift, cam_x, t;
  bool warm;
  cw_node keep;
} V;

static cw_node node(const char *name) {
  cw_node root = cw_tree_root(cw_scene_app_tree());
  cw_node n = cw_node_get(root, name);
  if (!n.id) {
    char path[64];
    snprintf(path, sizeof path, "Root/%s", name);
    n = cw_node_get(root, path);
  }
  return n;
}
static cw_node level_node(void) { return node("Level"); }
cw_node world_level(void) { return level_node(); }
cw_node world_camera(void) { return node("Camera"); }
t3_vec3 world_door(int h) { return h >= 0 && h < NH ? (t3_vec3){ V.h[h].door_x, 1.2f, V.h[h].door_z + 0.6f } : (t3_vec3){ 0, 0, 0 }; }
t3_vec3 world_roof(int h) {
  if (h < 0 || h >= NH || !V.h[h].root) return (t3_vec3){ 0, 0, 0 };
  t3_object *pk = t3_object_get_by_name(V.h[h].root, "RoofPeak");
  return (t3_vec3){ V.h[h].x, pk ? pk->position.y : 5.5f, V.h[h].front_z - 1.0f };
}
float world_house_x(int h) { return h >= 0 && h < NH ? V.h[h].door_x : 0; }

static t3_color hexc(uint32_t h) {
  float c[3];
  for (int i = 0; i < 3; i++) {
    float v = (float)((h >> (16 - 8 * i)) & 255) / 255.0f;
    c[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  }
  return (t3_color){ c[0], c[1], c[2] };
}
static t3_object *add_mesh(t3_object *parent, t3_geometry *g, t3_material *m, float x, float y, float z) {
  t3_mesh *mesh = t3_mesh_new(g, m);
  t3_object_set_position(mesh, x, y, z);
  t3_object_add(parent, mesh);
  t3_release(mesh);
  t3_release(g);
  return (t3_object *)mesh;
}
static t3_material *std_mat(uint32_t hex, float rough) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = hexc(hex);
  m->roughness = rough;
  m->metalness = 0;
  return m;
}

#include "sky.inc"

/* ── models ── */
static bool name_is(const t3_material *m, const char *n) { return m && m->name && !strcmp(m->name, n); }
static bool name_starts(const t3_material *m, const char *n) { return m && m->name && !strncmp(m->name, n, strlen(n)); }

typedef struct { const char *name; uint32_t hex; } swap;
typedef struct { const swap *s; int n; bool own; t3_material *mine[24]; const char *mine_name[24]; int nmine; } swap_ctx;
typedef struct { const t3_material *src; uint32_t hex; t3_material *m; } mat_entry;
static mat_entry mat_cache[128];
static int mat_cache_n;
static t3_material *recolour(const t3_material *src, uint32_t hex) {
  for (int i = 0; i < mat_cache_n; i++)
    if (mat_cache[i].src == src && mat_cache[i].hex == hex) return mat_cache[i].m;
  t3_material *m = t3_material_clone(src);
  m->color = hexc(hex);
  m->version++;
  if (mat_cache_n < 128) mat_cache[mat_cache_n++] = (mat_entry){ src, hex, m };
  return m;
}
static void swap_visit(t3_object *o, void *user) {
  swap_ctx *c = user;
  o->cast_shadow = o->receive_shadow = true;
  if (o->type != T3_MESH) return;
  t3_mesh *mesh = (t3_mesh *)o;
  for (int k = 0; k < mesh->material_count; k++) {
    t3_material *m = mesh->materials[k];
    for (int i = 0; i < c->n; i++)
      if (name_is(m, c->s[i].name)) {
        t3_material *to = recolour(m, c->s[i].hex);
        t3_retain(to);
        t3_release(mesh->materials[k]);
        mesh->materials[k] = m = to;
      }
    /* the materials this house lights on its own: windows, bulbs, the hall, the transom, the porch lamps */
    if (c->own && (name_starts(m, "Glow") || name_starts(m, "Bulb") || name_is(m, "Inside") || name_is(m, "Transom") || name_is(m, "Lamp"))) {
      t3_material *own = NULL;
      for (int j = 0; j < c->nmine; j++)
        if (!strcmp(c->mine_name[j], m->name)) own = c->mine[j];
      if (!own && c->nmine < 24) {
        own = t3_material_clone(m);
        c->mine[c->nmine] = own, c->mine_name[c->nmine] = m->name, c->nmine++;
      }
      if (own) {
        t3_retain(own);
        t3_release(mesh->materials[k]);
        mesh->materials[k] = own;
      }
    }
  }
}
static t3_object *instance(int model) {
  t3_object *o = cw_gltf_instantiate(RES[model]);
  if (!o) CW_FATAL("carols: %s did not load", MODEL_FILE[model]);
  return o;
}
static void ground_note(t3_object *o, float base) {
  if (o && V.ngrounded < MAX_GROUNDED) V.grounded[V.ngrounded].o = o, V.grounded[V.ngrounded].base = base, V.ngrounded++;
}
static t3_object *place(t3_object *parent, int model, float x, float y, float z, float ry, float s, const swap *sw, int nsw, swap_ctx *own) {
  t3_object *o = instance(model);
  swap_ctx c = { sw, nsw };
  if (own) c.own = true;
  t3_object_traverse(o, swap_visit, &c);
  if (own) *own = c;
  t3_object_set_position(o, x, y + V.lift, z);
  t3_object_set_rotation(o, 0, ry, 0);
  t3_object_set_scale(o, s, s, s);
  t3_object_add(parent, o);
  t3_release(o);
  return o;
}
static void no_shadow(t3_object *o, void *u) { (void)u; o->cast_shadow = false; }

/* the glow of each emissive material the models share (Blender's emission strength does not travel) */
static void glow_visit(t3_object *o, void *u) {
  (void)u;
  if (o->type != T3_MESH) return;
  t3_mesh *m = (t3_mesh *)o;
  for (int k = 0; k < m->material_count; k++) {
    t3_material *mt = m->materials[k];
    float e = name_is(mt, "Lamp") ? 7.0f : name_starts(mt, "Glow") ? 1.8f : name_starts(mt, "Bulb") ? 3.5f : name_is(mt, "StarGold") ? 5.0f : -1;
    if (e >= 0) mt->emissive_intensity = e, mt->version++;
  }
}

static cw_node add_light(float x, float y, float z, uint32_t col, float energy, float range) {
  cw_node n = cw_node_new("OmniLight3D", NULL);
  cw_node_add_child(level_node(), n);
  t3_color c = hexc(col);
  cw_node_set(n, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(n, "energy", cw_val_float(energy));
  cw_node_set(n, "range", cw_val_float(range));
  cw_node3d_set_position(n, (t3_vec3){ x, y, z });
  if (V.nlights < (int)(sizeof V.lights / sizeof V.lights[0])) V.lights[V.nlights++] = n;
  return n;
}

/* in WORLD_INIT_PARTS parts, one a frame under the loading screen (a model a part, then the sky) */
void world_init_part(int part) {
  if (part < M_COUNT) {
    RES[part] = cw_res_load(MODEL_FILE[part], CW_RES_GLTF);
    t3_object *o = instance(part);
    t3_object_traverse(o, glow_visit, NULL);
    t3_release(o);
    return;
  }
  build_sky();
  V.built = -1;
}
int world_init_parts(void) { return M_COUNT + 1; }

/* ── the ground ── */
static uint32_t grng = 77;
static float g01(void) { grng ^= grng << 13, grng ^= grng >> 17, grng ^= grng << 5; return (float)(grng & 0xffffff) / 16777216.0f; }

/* the snow: one big field gently rolling, a little lower where the street runs, banks along the street's edges */
static float snow_h(float x, float z) {
  float h = 0.06f * sinf(x * 0.31f + z * 0.17f) * sinf(z * 0.23f - x * 0.07f);
  if (z > 2.9f && z < 12.0f) h -= 0.06f;                                     /* the street, packed down */
  float bank = expf(-(z - 2.75f) * (z - 2.75f) / 0.08f) * (0.32f + 0.12f * sinf(x * 1.3f) * sinf(x * 0.47f));
  float bank2 = expf(-(z - 12.3f) * (z - 12.3f) / 0.12f) * 0.4f;
  return h + bank + bank2;
}
static void build_ground(t3_object *S, float x0, float x1) {
  int nx = 220, nz = 112;
  float z0 = -60, z1 = 26;
  t3_geometry *g = t3_plane_geometry_new(x1 - x0, z1 - z0, nx, nz);
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ (x0 + x1) / 2, 0, (z0 + z1) / 2 }, t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, -PI / 2), (t3_vec3){ 1, 1, 1 });
  t3_geometry_apply_matrix4(g, &m);
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  float *col = malloc(sizeof(float) * 3 * (size_t)pos->count);
  for (int i = 0; i < pos->count; i++) {
    float x = p[i * 3], z = p[i * 3 + 2];
    /* Spend most of the rows on the street to resolve the shallow runner grooves. */
    float t = (z - z0) / (z1 - z0);
    z = t < 0.2f ? z0 + 310 * t : t < 0.9f ? 2 + (t - 0.2f) * 16 : 13.2f + (t - 0.9f) * 128;
    p[i * 3 + 2] = z;
    float h = snow_h(x, z);
    /* the yards are kept low where the houses and paths stand (nothing sinks or floats) */
    if (z < 2.4f && z > -9) h *= 0.15f;
    p[i * 3 + 1] = h;
    /* the street a little bluer and greyer, the runner tracks of sleds darker lines along it */
    float street = z > 2.9f && z < 12 ? 1.0f : 0.0f;
    float centre = 6.6f + 0.83f * sinf(x * 0.23f) + 0.44f * sinf(x * 0.42f + 0.6f);
    float d = fabsf(z - centre) - 0.53f;
    float tr = street * expf(-d * d / 0.033f) * (0.17f + 0.055f * sinf(x * 0.81f));
    p[i * 3 + 1] -= 0.22f * tr;
    float n = 0.03f * (g01() - 0.5f);
    float r = 0.93f - 0.05f * street - tr + n, gg = 0.95f - 0.04f * street - tr + n, b = 1.0f - 0.02f * street - tr * 0.6f + n;
    col[i * 3] = r, col[i * 3 + 1] = gg, col[i * 3 + 2] = b;
  }
  pos->version++;
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, col, pos->count, 3));
  free(col);
  t3_geometry_compute_vertex_normals(g);
  t3_material *sm = std_mat(0xF2F6FF, 0.92f);
  sm->vertex_colors = true;
  t3_object *o = add_mesh(S, g, sm, 0, 0, 0);
  o->receive_shadow = true, o->cast_shadow = false;
  t3_release(sm);
  /* the hills behind */
  t3_material *hm = std_mat(0xDDE6F8, 0.95f);
  t3_object *r1 = add_mesh(S, ridge_geometry(x0 - 120, x1 + 120, -220, -70, 42, 1.3f), hm, 0, 0, 0);
  t3_object *r2 = add_mesh(S, ridge_geometry(x0 - 200, x1 + 200, -420, -200, 95, 4.1f), hm, 0, 0, 0);
  r1->cast_shadow = r2->cast_shadow = false;
  t3_release(hm);
}

/* a path of packed snow from a door to the street */
static void path(t3_object *S, float x, float z0, float z1, float w) {
  t3_material *pm = std_mat(0xC9D3EA, 0.9f);
  add_mesh(S, quad_geometry(x - w * 0.5f, x + w * 0.5f, z0, z1, 0.025f), pm, 0, 0, 0)->receive_shadow = true;
  t3_release(pm);
}

static void free_street(void) {
  if (V.street) t3_object_remove(cw_node3d_object(level_node()), V.street);
  V.street = NULL;
  for (int i = 0; i < V.nlights; i++) cw_node_free(V.lights[i]);
  V.nlights = 0, V.ngrounded = 0;
  memset(V.h, 0, sizeof V.h);
}

/* a house: the street's (lit by the singing, with its family) or a neighbour's (lit already) */
static void house_at(t3_object *S, house_vis *hv, int kind, int palette, float x, float z, bool sung) {
  const uint32_t *pal = PALETTE[palette & 7];
  swap sw[4] = { { "Wall", pal[0] }, { "Roof", pal[1] }, { "Trim2", pal[2] }, { "Door", pal[3] } };
  swap_ctx own = { 0 };
  t3_object *o = place(S, kind, x, 0, z, 0, 1, sw, 4, &own);
  ground_note(o, 0);
  hv->root = o, hv->x = x;
  hv->door = t3_object_get_by_name(o, "Door");
  if (!hv->door) CW_FATAL("carols: %s has no Door", MODEL_FILE[kind]);
  hv->door_x = x + hv->door->position.x + 0.5f, hv->door_z = z + hv->door->position.z, hv->front_z = hv->door_z - 0.1f;
  hv->door_y = 0.37f;
  for (int j = 0; j < own.nmine; j++) {
    t3_material *m = own.mine[j];
    const char *n = own.mine_name[j];
    if (!strncmp(n, "Glow", 4) && hv->nwin < 12) {
      int k = atoi(n + 4);
      if (k >= 1 && k <= 12) hv->win[k - 1] = m, hv->nwin = k > hv->nwin ? k : hv->nwin;
    } else if (!strncmp(n, "Bulb", 4)) {
      int b = n[4] == 'R' ? 0 : n[4] == 'G' ? 1 : n[4] == 'B' ? 2 : 3;
      hv->bulb[b] = m, hv->bulb_base[b] = m->emissive;
    } else if (!strcmp(n, "Inside")) hv->inside = m;
    else if (!strcmp(n, "Transom")) hv->transom = m;
    else if (!strcmp(n, "Lamp")) hv->lamp = m;
    t3_release(m);
  }
  hv->porch = add_light(hv->door_x, 2.3f, hv->door_z + 1.1f, 0xFFB46A, 0, 9);
  hv->glow = add_light(x, 2.6f, hv->front_z + 1.4f, 0xFFC07A, 0, 11);
  t3_object *pool = radial_glow(S, 4.2f, (t3_color){ 0.55f, 0.32f, 0.12f }, hv->door_x, 0.045f, hv->door_z + 2.2f, 40);
  t3_object_set_rotation(pool, -PI / 2, 0, 0);
  t3_object_set_scale(pool, 1.3f, 1, 1);
  hv->pool = ((t3_mesh *)pool)->materials[0];
  path(S, hv->door_x, hv->door_z + 0.9f, 2.6f, 1.5f);
  hv->lit = sung ? 0 : 0.75f;
  if (sung) {
    /* the family: two kids who step into the open doorway and wave */
    for (int k = 0; k < 2; k++) {
      int model = M_KID_A + (palette + k) % 3;
      t3_object *f = place(S, model, hv->door_x + (k ? 0.62f : -0.02f), hv->door_y, hv->door_z + 0.5f + 0.1f * k, k ? -0.2f : 0.15f, k ? 0.82f : 0.95f, NULL, 0, NULL);
      f->visible = false;
      hv->family[k] = f;
      hv->wave[k] = t3_object_get_by_name(f, "ArmWave");
    }
  }
}

void world_build(int song) {
  if (song < 0 || song >= CN_SONGS) song = 0;
  if (V.built == song && V.street) return;
  free_street();
  V.built = song;
  t3_object *S = t3_group_new();
  t3_object_add(cw_node3d_object(level_node()), S);
  t3_release(S);
  V.street = S;
  grng = 77u + (uint32_t)song * 13u;
  build_ground(S, -60, 82);
  /* the three houses, a neighbour each side */
  for (int h = 0; h < NH + 2; h++) {
    float x = h < NH ? h * HOUSE_DX : h == NH ? -HOUSE_DX : NH * HOUSE_DX;
    house_at(S, &V.h[h], STREET[song][h][0], STREET[song][h][1], x, HOUSE_Z, h < NH);
  }
  /* the row of houses behind, across the back gardens: lit, small, their shadows left out */
  static const int BACK[6] = { M_COTTAGE, M_DORMER, M_TWOSTORY, M_TOWN, M_COTTAGE, M_DORMER };
  for (int k = 0; k < 11; k++) {
    float x = -36 + k * 10.5f + (g01() - 0.5f) * 2;
    t3_object *o = place(S, BACK[(k + song) % 6], x, 0, -27 - g01() * 4, (g01() - 0.5f) * 0.3f, 1, (swap[]){ { "Wall", PALETTE[(k * 3 + song) % 8][0] }, { "Roof", PALETTE[(k * 5 + 1) % 8][1] } }, 2, NULL);
    t3_object_traverse(o, no_shadow, NULL);
    ground_note(o, 0);
  }
  /* between the houses: a pine and a tall one behind, a lamp post, fences along the yards, lit bushes */
  for (int k = -1; k <= NH; k++) {
    float gx = k * HOUSE_DX + HOUSE_DX * 0.5f;
    ground_note(place(S, M_PINE, gx - 0.6f, 0, -3.2f, g01() * 6, 0.85f + g01() * 0.2f, NULL, 0, NULL), 0);
    ground_note(place(S, M_PINE_TALL, gx + 1.2f, 0, -9.0f, g01() * 6, 0.8f + g01() * 0.25f, NULL, 0, NULL), 0);
    ground_note(place(S, M_LAMP, gx, 0, -0.35f, 0, 1, NULL, 0, NULL), 0);
    add_light(gx, 3.4f, -0.1f, 0xFFC27A, 14, 10);
  }
  for (int h = 0; h < NH + 2; h++) {
    house_vis *hv = &V.h[h];
    float fz = hv->front_z + 1.6f;
    /* fences from the house's edges out to the gaps, the path left open */
    for (int s = -1; s <= 1; s += 2) {
      float a = hv->door_x + s * 1.3f, b = hv->x + s * (HOUSE_DX * 0.5f - 1.6f);
      for (float f = a; s > 0 ? f < b - 1.9f : f > b + 1.9f; f += s * 4.0f)
        ground_note(place(S, M_FENCE, f + s * 2.0f, 0, fz, 0, 1, NULL, 0, NULL), 0);
    }
    ground_note(place(S, M_BUSH, hv->x - 2.4f, 0, hv->front_z + 0.6f, 0, 0.9f, NULL, 0, NULL), 0);
  }
  /* a snowman in a yard, a bench under a lamp, presents by the big tree at the end of the street */
  ground_note(place(S, M_SNOWMAN, HOUSE_DX * 1.0f + 3.0f, 0, -0.3f, -0.5f, 0.9f, NULL, 0, NULL), 0);
  ground_note(place(S, M_BENCH, HOUSE_DX * 0.5f + 1.5f, 0, -0.45f, 0, 0.9f, NULL, 0, NULL), 0);
  ground_note(place(S, M_BIG_TREE, HOUSE_DX * (NH - 0.5f) + 0.4f, 0, -6.5f, 0, 1.0f, NULL, 0, NULL), 0);
  for (int k = 0; k < 3; k++)
    ground_note(place(S, M_PRESENT, HOUSE_DX * (NH - 0.5f) - 0.6f + k * 0.8f, 0, -4.2f + (k % 2) * 0.4f, k * 0.7f, 0.8f, NULL, 0, NULL), 0);
  add_light(HOUSE_DX * (NH - 0.5f), 3.0f, -4.0f, 0xFFD38A, 10, 9);
  V.cam_x = V.h[0].door_x;
}

/* the doorway's family, the open door and the lit hall stand on the porch: shown at once for the warm-up */
void world_warm(bool on) { V.warm = on; }

/* where the choir stands now: before a house, or walking to the next between them */
float world_choir_x(const cn_game *g, float ms, int *walking) {
  const cn_song *s = g->song;
  if (walking) *walking = 0;
  if (!s) return V.h[0].door_x;
  for (int h = 0; h < NH - 1; h++) {
    float a = (float)s->house[h][1] + 250, b = (float)s->house[h + 1][0] - 450;
    if (ms < a) return V.h[h].door_x;
    if (ms < b) {
      float t = (ms - a) / (b - a);
      if (walking) *walking = 1;
      t = t * t * (3 - 2 * t);
      return V.h[h].door_x + (V.h[h + 1].door_x - V.h[h].door_x) * t;
    }
  }
  return V.h[NH - 1].door_x;
}

void world_burst(const char *sys, t3_vec3 at) { cw_particles_burst(node(sys), at, (t3_vec3){ 0, 1, 0 }); }

void world_house_cheer(int h) {
  if (h < 0 || h >= NH) return;
  house_vis *hv = &V.h[h];
  hv->star_swell = 1;
}

static float approach(float v, float to, float rate) { return to > v ? fminf(to, v + rate) : fmaxf(to, v - rate); }

static void house_light(house_vis *hv, float warmth, int stars, int door, float dt, float tw) {
  hv->lit = approach(hv->lit, warmth, dt * 0.8f);
  hv->star_swell = fmaxf(0, hv->star_swell - dt * 1.2f);
  float sw = hv->star_swell * hv->star_swell * (3 - 2 * hv->star_swell); /* a swell that fades */
  int n = hv->nwin > 0 ? hv->nwin : 1;
  t3_color dark = { 0.03f, 0.04f, 0.085f }, warm = { 1.0f, 0.68f, 0.3f };
  for (int i = 0; i < hv->nwin; i++) {
    t3_material *m = hv->win[i];
    if (!m) continue;
    /* window i comes on as the warmth passes its share, easing in over a little of the warmth */
    float at = 0.08f + 0.62f * (float)i / (float)n, k = fminf(1, fmaxf(0, (hv->lit - at) / 0.08f));
    m->color = (t3_color){ dark.r + (warm.r - dark.r) * k, dark.g + (warm.g - dark.g) * k, dark.b + (warm.b - dark.b) * k };
    float lamp = 0.5f + 0.5f * sinf((float)i * 4.1f + 0.35f);
    m->color.g *= 1 - k * lamp * 0.22f;
    m->color.b *= 1 - k * lamp * 0.52f;
    m->emissive_intensity = 0.02f + (4.4f + 1.6f * lamp + 2.0f * sw) * k;
    m->version++;
  }
  float bulbs = fminf(1, fmaxf(0, (hv->lit - 0.4f) / 0.3f));
  for (int b = 0; b < 4; b++)
    if (hv->bulb[b]) {
      float twinkle = 0.85f + 0.15f * sinf(tw * 1.7f + (float)b * 1.9f);
      hv->bulb[b]->emissive_intensity = 0.08f + (6.5f * twinkle + 3.0f * sw) * bulbs;
      hv->bulb[b]->color = (t3_color){ 0.45f + 0.55f * bulbs, 0.45f + 0.55f * bulbs, 0.45f + 0.55f * bulbs };
      hv->bulb[b]->version++;
    }
  /* the door: swings open over a second and a half, the hall glowing behind it */
  if ((door || V.warm) && !hv->opened) hv->opened = true;
  if (!door && !V.warm) hv->opened = false, hv->door_open = 0, hv->family_t = 0;
  float want = hv->opened ? 1.0f : 0.0f;
  hv->door_open = approach(hv->door_open, want, dt / 1.4f);
  float o = hv->door_open * hv->door_open * (3 - 2 * hv->door_open);
  if (hv->door) t3_object_set_rotation(hv->door, 0, -1.85f * o, 0), hv->door->matrix_world_needs_update = true;
  float hall = fminf(1, o * 1.4f);
  if (hv->inside) hv->inside->emissive_intensity = 0.05f + 4.0f * hall, hv->inside->color = (t3_color){ 0.1f + 0.9f * hall, 0.08f + 0.72f * hall, 0.05f + 0.45f * hall }, hv->inside->version++;
  float porch = fmaxf(hall, stars >= 2 ? 0.5f : 0);
  if (hv->transom) hv->transom->emissive_intensity = 0.05f + 4.0f * porch, hv->transom->version++;
  if (hv->lamp) hv->lamp->emissive_intensity = 0.2f + 7.0f * porch, hv->lamp->version++;
  if (hv->porch.id) cw_node_set(hv->porch, "energy", cw_val_float(26.0f * hall + 8.0f * porch));
  if (hv->glow.id) cw_node_set(hv->glow, "energy", cw_val_float(9.0f * hv->lit + 10.0f * sw));
  if (hv->pool) { float l = 0.35f * hv->lit + 0.9f * hall + 0.4f * sw; hv->pool->color = (t3_color){ l, l, l }; hv->pool->version++; }
  /* the family steps out once the door is half open, and waves */
  if (hv->opened && hv->door_open > 0.5f) hv->family_t += dt;
  for (int k = 0; k < 2; k++) {
    t3_object *f = hv->family[k];
    if (!f) continue;
    float t = hv->family_t - 0.25f * (float)k;
    f->visible = t > 0;
    if (!f->visible) continue;
    float step = fminf(1, t / 0.6f);
    f->position.z = hv->door_z - 0.2f + (0.75f + 0.12f * (float)k) * step * (2 - step);
    f->matrix_world_needs_update = true;
    if (hv->wave[k]) t3_object_set_rotation(hv->wave[k], 0, 0, 0.35f * sinf(V.t * 7.0f + (float)k * 1.3f)), hv->wave[k]->matrix_world_needs_update = true;
  }
}

void world_tick(const cn_game *g, float ms, float dt) {
  (void)ms;
  V.t += dt;
  sky_tick();
  for (int h = 0; h < NH; h++)
    house_light(&V.h[h], g && g->song ? g->warmth[h] : 0, g ? g->stars[h] : 0, g ? g->door[h] : 0, dt, V.t + (float)h);
  for (int h = NH; h < NH + 2; h++) house_light(&V.h[h], 0.75f, 2, 0, dt, V.t + (float)h);
}

/* the camera: before the choir in the street (sing), drifting along the street (title, pick), pulled back over the
 * three lit houses (results) */
static float art_cam[7];
static bool art_cam_on;
/* the launcher art's camera: x relative to the camera's place along the street (the choir's) */
void world_art_cam(bool on, const float v[7]) { art_cam_on = on; if (on) memcpy(art_cam, v, sizeof art_cam); }
static float cam_lerp(float a, float b, float k) { return a + (b - a) * k; }
void world_view(float t) {
  cw_node cam = world_camera();
  int walking = 0;
  float cx = GS.ph != PH_PICK ? world_choir_x(&GS.game, GS.ms, &walking) : V.h[1].door_x;
  V.cam_x = cam_lerp(V.cam_x, cx, GS.ph == PH_SING ? 0.08f : 0.03f);
  t3_vec3 p, at;
  float fov = 46;
  if (GS.ph == PH_RESULTS) {
    float k = fminf(1, (float)GS.results_t / 150.0f);
    k = k * k * (3 - 2 * k);
    p = (t3_vec3){ V.cam_x, cam_lerp(1.65f, 2.1f, k), cam_lerp(7.9f, 9.6f, k) };
    at = (t3_vec3){ p.x, cam_lerp(2.65f, 2.9f, k), -4 };
    fov = cam_lerp(46, 50, k);
  } else if (GS.ph == PH_PICK) {
    p = (t3_vec3){ V.h[1].door_x + 2.0f * sinf(t * 0.07f), 3.4f, 15.5f };
    at = (t3_vec3){ p.x, 3.0f, -5 };
    fov = 52;
  } else {
    p = (t3_vec3){ V.cam_x, 1.65f, 7.9f };
    at = (t3_vec3){ V.cam_x, 2.65f, -3 };
  }
  if (art_cam_on) p = (t3_vec3){ art_cam[0] + V.cam_x, art_cam[1], art_cam[2] }, at = (t3_vec3){ art_cam[3] + V.cam_x, art_cam[4], art_cam[5] }, fov = art_cam[6];
  cw_node3d_set_position(cam, p);
  cw_node3d_look_at(cam, at, (t3_vec3){ 0, 1, 0 });
  cw_node_set(cam, "fov", cw_val_float(fov));
  /* the sky follows the camera; snow falls round it */
  if (V.sky) t3_object_set_position(V.sky, p.x, 0, p.z);
  cw_node snow = node("Snow");
  if (snow.id) cw_node3d_set_position(snow, (t3_vec3){ p.x, 9.0f, p.z - 7.0f });
}

bool world_project(t3_vec3 p, cw_vec2 *out, float *depth) {
  float d = 0;
  cw_vec2 c = cw_r2d_canvas_size();
  *out = cw_camera3d_world_to_screen(world_camera(), (cw_rect){ 0, 0, c.x, c.y }, p, &d);
  if (depth) *depth = d;
  return d > 0;
}

/* ── the grounding check: every model's lowest point against the ground it stands on ── */
typedef struct { float y; } low_ctx;
static void low_visit(t3_object *o, void *u) {
  low_ctx *c = u;
  if (o->type != T3_MESH || !o->visible) return;
  t3_geometry *gm = ((t3_mesh *)o)->geometry;
  t3_attribute *pa = gm ? gm->attributes[T3_ATTR_POSITION] : NULL;
  if (!pa) return;
  const float *p = t3_attribute_f32(pa);
  const float *e = o->matrix_world.e;
  for (int i = 0; i < pa->count; i++) {
    float y = e[1] * p[i * 3] + e[5] * p[i * 3 + 1] + e[9] * p[i * 3 + 2] + e[13];
    if (y < c->y) c->y = y;
  }
}
int world_grounding(float *worst, int *placed) {
  int floating = 0;
  float w = 0;
  for (int i = 0; i < V.ngrounded; i++) {
    t3_object *o = V.grounded[i].o;
    t3_object_update_matrix_world(o, true);
    low_ctx c = { 1e9f };
    t3_object_traverse(o, low_visit, &c);
    float above = c.y - V.grounded[i].base;
    if (above > 0.06f) floating++;
    if (above > w) w = above;
  }
  if (worst) *worst = w;
  if (placed) *placed = V.ngrounded;
  return floating;
}
void world_set_lift(float lift) { V.lift = lift; V.built = -1; }
