/* The six stops on the way to the North Pole: each a tile map (terrain) and the track the level lays itself.
 *
 * terrain: . snow   T fir   H cottage   o rocks   s snowman   ~ river (bridge across)   ^ mountain (tunnel through)
 *          0-4 a station with that toy wagon waiting (W_*)   G the goal station   + a crate of track
 * track:   - east-west   | north-south   L north-east   J north-west   7 west-south   F south-east
 *          A switch from the west: straight on, or bend north   B joins a bend from the north onto the line east
 *          C switch from the west: straight on, or bend south   D joins a bend from the south onto the line east */
#include <string.h>

#include "sim.h"

typedef struct {
  const char *name;
  int w, start_r, slack;
  float speed;
  const char *terrain[ROWS], *track[ROWS];
} level_def;

static const level_def LV[LEVELS] = {
  { "Snowy Meadow", 18, 3, 9, 0.40f,
    { "TT..T..TT...T..TTT",
      "T....H.......+..TT",
      ".....T..0......T..",
      "...........T.....G",
      "..+...T...........",
      "T.......H...T.....",
      "TT..TT.....TT..TTT" },
    { "                  ",
      "                  ",
      "                  ",
      "---              -",
      "                  ",
      "                  ",
      "                  " } },
  { "Frozen River", 22, 3, 7, 0.44f,
    { "TT..T.T~..TT...~..TTTT",
      "T...H..~......+~...H.T",
      "....T..~.......~......",
      "...+...~...T...~.....G",
      "..T....~...1...~..T...",
      "T....s.~.......~......",
      "TT..TT.~..TTT..~.TT.TT" },
    { "                      ",
      "                      ",
      "                      ",
      "---                  -",
      "                      ",
      "                      ",
      "                      " } },
  { "Mountain Pass", 24, 3, 6, 0.47f,
    { "TT..T.^^^.T..T..^^.TT.TT",
      "T.....^^^...2...^^..H..T",
      "..o...^^^.......^^.....T",
      "......^^^...T...^^......",
      "...+..^^^....+..^^...T.G",
      "T..s..^^^..T....^^......",
      "TT..TT^^^..TT...^^..TT.T" },
    { "                        ",
      "                        ",
      "                        ",
      "---                     ",
      "                       -",
      "                        ",
      "                        " } },
  { "Switch Yard", 24, 3, 6, 0.50f,
    { "TT..T..TT..T..T...T..TTT",
      "T.....H....T....H......T",
      "........0..............T",
      "............o...........",
      "...+..T..........4...T.G",
      "T..........+..........TT",
      "TT..TTT...TTT..TT..TTTTT" },
    { "                        ",
      "                        ",
      "      F---7             ",
      "---   A---B    C---D    ",
      "               L---J   -",
      "                        ",
      "                        " } },
  { "Forest Village", 26, 3, 5, 0.53f,
    { "TTT.T.TT.TT.T..T~T.TT.T.TT",
      "T.H..T....3...T.~.H...T..T",
      "...T...H......o.~....T...T",
      "......T...T...+.~..T.....G",
      "..+..T.....H....~...4..T..",
      "T....H...T......~T........",
      "TTT.TTT.TT.TTT.T~TTT.TT.TT" },
    { "                          ",
      "                          ",
      "                          ",
      "---                      -",
      "                          ",
      "                          ",
      "                          " } },
  { "North Pole", 30, 3, 5, 0.56f,
    { "TT.T..~..T...^^^..T.T..T.TT.TT",
      "T.....~..H...^^^..H.....s....T",
      "......~..1...^^^.....4.......T",
      "......~...T..^^^.............G",
      "..T...~..+...^^^...T.....T....",
      "T..s..~......^^^...H....+....T",
      "TT.T..~..TT..^^^..TT.TT.TT.TTT" },
    { "                              ",
      "                              ",
      "                    F-7       ",
      "---                 A-B      -",
      "                              ",
      "                              ",
      "                              " } },
};

const char *sim_level_name(int level) { return level >= 0 && level < LEVELS ? LV[level].name : ""; }

void sim_level_build(sim_level *L, int level) {
  memset(L, 0, sizeof *L);
  const level_def *d = &LV[level < 0 ? 0 : level >= LEVELS ? LEVELS - 1 : level];
  L->w = d->w, L->start_r = d->start_r, L->speed = d->speed, L->slack = d->slack;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < d->w; c++) {
      sim_tile *t = &L->t[r][c];
      t->owner = -1, t->wagon = -1;
      char ch = d->terrain[r][c];
      switch (ch) {
        case 'T': t->terrain = T_TREE; break;
        case 'H': t->terrain = T_HOUSE; break;
        case 'o': case 's': t->terrain = T_ROCK; break;
        case '~': t->terrain = T_RIVER; break;
        case '^': t->terrain = T_MOUNT; break;
        case 'G': t->terrain = T_GOAL; break;
        case '+': t->terrain = T_BUNDLE; break;
        default:
          if (ch >= '0' && ch <= '4') t->terrain = T_STATION, t->wagon = (int8_t)(ch - '0'), L->wagons_total++;
          else t->terrain = T_SNOW;
      }
      uint8_t m = 0;
      switch (d->track[r][c]) {
        case '-': m = 1 << P_EW; break;
        case '|': m = 1 << P_NS; break;
        case 'L': m = 1 << P_EN; break;
        case 'J': m = 1 << P_NW; break;
        case '7': m = 1 << P_WS; break;
        case 'F': m = 1 << P_SE; break;
        case 'A': m = 1 << P_EW | 1 << P_NW; break;
        case 'B': m = 1 << P_EW | 1 << P_EN; break;
        case 'C': m = 1 << P_EW | 1 << P_WS; break;
        case 'D': m = 1 << P_EW | 1 << P_SE; break;
      }
      if (m) t->mask = m, t->fixed = 1;
    }
}
