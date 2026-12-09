/* bowling: the alley's numbers, shared by the simulation, the view and the tests.
 *
 * Every length here is in the original game's units, "px": the lane runs at 8 px per inch (pins on 12 in centres
 * are PIN_SPACING = 96 px apart), and the physics world is those px divided by PPM (90 px to the simulated metre), as
 * the original's Box3D world was. Keeping the original's numbers, and its scale, is what keeps the throw, the hook
 * and the pin action exactly as they were tuned: see the original's docs/BOWLING.md for why each value is what it is.
 * tests/bowling-rack.mjs reads these #defines straight out of this file. */
#ifndef ELFBOWL_BOWL_H
#define ELFBOWL_BOWL_H

#define BW_PPM 90.0f                 /* px to the simulated metre */
#define BW_GRAVITY 9.81f             /* simulated metres per second squared */

/* the lane: its width is set by the rack (the corner pins must stand on the boards), its run is shortened from life
 * so the ball stays big enough to see */
#define BW_LANE_W 344.0f
#define BW_LANE_LEN 4140.0f          /* the near end of the model to the pit */
#define BW_FOUL_Z 620.0f             /* where the boards start; the ball sits at FOUL_Z + BALL_R */
#define BW_GUTTER_W 90.0f           /* the original's flat gutter */
/* the gutters as built (sim.c, view.c): a circular channel just wide enough for the ball to drop into and run along
 * its bottom. A real lane's gutter is 9.25 in, 77 px here, a little wider than its 8.5 in ball; this game's ball is
 * half again life size (52 px, so it reads from the couch), so the channel is one ball wide, 104 px (12.5 in): 1.35
 * times life against the ball's 1.5. Then the capping between this lane's gutter and the next one's, 18 px (2.2 in)
 * a side. The original's flat gutters were 90 px with 12 px walls. */
#define BW_GUT_W 104.0f
#define BW_GUT_R 54.0f
#define BW_GUT_DEPTH 44.0f
#define BW_CAP_W 18.0f
#define BW_CAP_H 24.0f
#define BW_WALL_H 60.0f
#define BW_PIT_LEN 680.0f
#define BW_PIT_DEPTH 150.0f

/* the ball, deliberately oversized (8.5 in would be lost at this camera distance) */
#define BW_BALL_R 52.0f
/* the pin: its belly radius and its height, true to scale */
#define BW_PIN_R 19.0f
#define BW_PIN_H 120.0f
#define BW_PIN_SPACING 96.0f
#define BW_PIN_ROW_Z 3740.0f         /* the head pin */
#define BW_PIN_SEG 18                /* sides of each of the pin's hulls */
/* THE ELF'S OUTLINE, the hulls sim.c builds (px from its soles: from, to, radius at each), boots to the hat's tip, round
 * the model tools/elf/make-elf.mjs sculpts: boots, the stockings flaring into the tunic's hem (the belly, BW_PIN_R), the
 * tunic with the arms at its sides, the collar, the head (its ears stand out past it a little) and the hat with its
 * bell. */
#define ELF_SECTIONS 8
#define ELF_PROFILE { { 0, 12, 9.0f, 9.0f }, { 12, 22, 8.0f, 18.0f }, { 22, 36, 18.0f, 15.5f }, { 36, 57, 16.0f, 12.5f }, \
                      { 57, 65, 12.5f, 10.0f }, { 65, 79, 12.0f, 14.5f }, { 79, 93, 14.5f, 12.5f }, { 93, 118, 12.5f, 7.5f } }
/* the bumpers: a rail over each gutter, its inner face at the lane's edge */
#define BW_BUMPER_HW 26.0f
#define BW_BUMPER_X (BW_LANE_W * 0.5f + BW_BUMPER_HW)
#define BW_BUMPER_H 46.0f
#define BW_BUMPER_PARK_Y (-1200.0f)

/* pin action (BOWLING.md "Pin action is the game") */
#define BW_BALL_FRICTION 0.18f
#define BW_LANE_FRICTION 0.6f        /* the boards (Box3D's default material); the ball meets them at sqrt(0.18 * 0.6) */
#define BW_BALL_REST 0.05f
#define BW_BALL_ROLL 0.004f
#define BW_PIN_FRICTION 0.22f
#define BW_PIN_DENSITY 0.9f          /* against the pin's computed volume */
/* THE SCATTER (tests/elfbowl-sim.mjs measures it): a real strike throws pins up off the deck end over end, rattles them
 * off the kickbacks and each other and drops most into the pit. The elves go further than maple, as a cartoon's pins
 * would: a heavier ball (7:1) that ploughs on through, springy elves (0.8) and springy kickbacks (0.85) that throw them
 * back into the rack, little damping, and THE POP (sim.c): a hard new touch tosses an elf up and tumbles it. */
#define BW_PIN_REST 0.8f
#define BW_BALL_DENSITY 0.70f        /* 7:1 ball to elf */
#define BW_KICK_REST 0.85f
#define BW_PIN_LIN_DAMP 0.02f
#define BW_PIN_ANG_DAMP 0.02f
/* the scatter check's control (bw_sim_build's old_pins): the pin action this game first shipped, elves that tip
 * over where they stood. No pop. */
#define BW_OLD_PIN_REST 0.55f
#define BW_OLD_BALL_DENSITY 0.40f
#define BW_OLD_KICK_REST 0.0f
#define BW_OLD_PIN_LIN_DAMP 0.04f
#define BW_OLD_PIN_ANG_DAMP 0.06f
/* THE POP. The ball tosses an elf it touches straight up at POP_BALL_UP px/s once it rolls at POP_BALL_SOLID (a smooth
 * ramp up from nothing at POP_BALL_LIGHT, so a slow ball only tips them); an elf or a kickback that meets one faster
 * than POP_MIN tosses it up by POP_UP_ELF / POP_UP_WALL of the excess. Only an elf near the deck pops (an elf in the air
 * just bounces), at most POP_VMAX px/s up from a pop and never climbing faster than POP_VCAP, POP_COOL s apart. Each pop
 * also tumbles it end over end away from the hit (POP_SPIN rad/s per px/s of toss, to POP_SPIN_MAX) and, from the
 * ball or another elf, carries it on along the push (POP_OUT of the toss), into the next. */
#define BW_POP_BALL_UP 600.0f
#define BW_POP_BALL_LIGHT 330.0f
#define BW_POP_BALL_SOLID 560.0f
#define BW_POP_MIN 150.0f
#define BW_POP_UP_ELF 1.0f
#define BW_POP_UP_WALL 0.8f
#define BW_POP_VMAX 600.0f
#define BW_POP_VCAP 620.0f
#define BW_POP_COOL 0.25f
#define BW_POP_SPIN 0.025f
#define BW_POP_SPIN_MAX 16.0f
#define BW_POP_OUT 0.4f
#define BW_BALL_LIN_DAMP 0.08f
#define BW_BALL_ANG_DAMP 0.12f
#define BW_SUBSTEPS 8

/* the throw: the line, then the power meter (hold the throw button, let go), then the nudge while the ball rolls; a
 * finger pulls back from the ball instead, the pull's length the power */
#define BW_MAX_PULL 300.0f           /* finger travel for full power (the newest tuning: 180 -> 300) */
#define BW_MAX_SPEED 2400.0f         /* px per second at full power: the ball crosses the lane in about a second and a half and still
                                      * meets the elves near 2000 px/s, so a full ball hits hard (the original rolled at 1500) */
#define BW_PULL_WORLD 760.0f         /* how far back up the lane the drawn arrow reaches at full power */
#define BW_MIN_SPEED 200.0f          /* a throw slower than this does not leave the hand */
/* THE HOOK, as the original tuned it: the side roll the curve meter sets (MAX_SPIN rad/s about the line of the lane at a
 * full curve), re-asserted every step while the hook bites, and a sideways push of HOOK_FORCE times the ball's weight
 * against it (shot.h). tests/bowling-hook.mjs holds the port's paths to the original cart's, recorded in romdev. */
#define BW_HOOK_FORCE 0.34f
/* the ball now leaves faster than the original's (BW_MAX_SPEED): the hook's push grows with the square of the
 * launch speed over the original's full power, so a curve bends as far down the shorter time as it did (displacement
 * goes as push times time squared), and a slower ball bends less, as the original's did */
#define BW_HOOK_REF_SPEED 1200.0f
#define BW_MAX_SPIN 3.2f             /* rad/s of side roll at a full curve */
#define BW_HOOK_START 0.18f          /* where down the run the hook starts to bite */
#define BW_HOOK_TAPER 0.35f          /* how much of the side roll is spent by the pins */
/* THE CURVE ALWAYS FOLLOWS THE METER (a departure from the original, whose curve did so only at full power). The
 * original's hook holds the ball in a skid all the way to the pins: it re-asserts the side roll as the ball's whole
 * spin every step, which takes away its forward roll, so the lane brakes the ball at about a third of g. A full-power
 * ball has the speed to skid that far; a slower one skids to a crawl mid-lane, and with its forward slip gone the side
 * roll's grip on the lane (which pulls the opposite way to the push) outpulls the push and rolls it into the far gutter.
 * So the hook asks whether the ball can afford the skid: the share k = v^2 / (2 * mu * g * d) of the distance d left to
 * the head pin that the ball could skid against the lane's friction. While k >= 1 the hook is the original's, untouched
 * (every full-power shot stays there, so it hooks exactly as the original did). Once k < 1 the ball rolls for good: its
 * spin is left alone and the push curves it, scaled by k^ROLL_PUSH; a throw that cannot afford the skid from the hand
 * also leaves it with less side roll, scaled by k^ROLL_SPIN. A slower curve then bends the meter's way by less than a
 * full-power one and still reaches the pins (tests/bowling-hook.mjs and tests/bowling-sim.mjs). */
#define BW_HOOK_ROLL_PUSH 1.5f
#define BW_HOOK_ROLL_AT 0.80f        /* past this share of the run the skid ends and the ball rolls into the rack */
#define BW_HOOK_ROLL_SPIN 2.0f
/* (The hook above is the original's curve set at the release; the game no longer throws with one, the nudge below
 * steers the spin while the ball rolls instead. It stays for the simulation check's hooked balls, tools/simcheck.c.) */

/* THE POWER METER: held, the throw button fills it from its floor to full in POWER_RISE s, then it empties back to the
 * floor as fast, over and over; letting go throws with the power it shows. Nothing is timed: a bowler can hold as long
 * as they like. The floor is what a quick tap throws: a medium ball for the full throw, a firm one with the helper on, so
 * a small child's tap always reaches the elves. The sweet band near the top is the best ball: a release in it is cheered. */
#define BW_POWER_RISE 1.05f
#define BW_POWER_FLOOR 0.30f
#define BW_POWER_FLOOR_HELPER 0.60f
#define BW_POWER_SWEET_LO 0.80f
#define BW_POWER_SWEET_HI 0.94f
/* THE NUDGE: while the ball rolls to the elves, holding left or right winds its side spin that way at NUDGE_RATE a
 * second, up to a full curve (1) either way; spin once wound stays on the ball. A ball has NUDGE_BUDGET of winding in all
 * (a full curve and half back), so it stays bowling, not driving. The spin bends the ball across the lane with a
 * sideways push of NUDGE_K * curve * vz^2 px/s^2, which is a bend of NUDGE_K * curve per px down the lane whatever the
 * speed (x'' over z): a full curve wound from the hand bends a full-power ball about 120 px by the head pin (an elf and
 * a quarter: from the middle into the pocket, or out to a corner elf), a slow one a little further. It bites on the
 * boards up to the rack, never in a gutter. */
#define BW_NUDGE_RATE 2.2f
#define BW_NUDGE_BUDGET 1.5f
#define BW_NUDGE_K 3.8e-5f
/* THE LINE: down the lane from the foul line the boards run 3100 px to the head pin and only 172 px each side of it,
 * so the useful line is a few degrees: the range is the lane and its gutters (6 degrees puts the ball in the gutter
 * by the pins), and the whole of the stick's travel goes to it */
#define BW_MAX_AIM_DEG 6.0f
#define BW_AIM_SWEEP 1.6f            /* seconds for a full push to turn the line from one end to the other */
#define BW_AIM_EASE 0.16f            /* how long the turning takes to come up to speed (and to stop): no steps */
#define BW_AIM_DRAG_GAIN 0.2f        /* a finger's pull angle to the line: a pull 30 degrees off turns it the whole 6 */

/* settling: a beat of stillness before a ball is counted */
#define BW_SETTLE_S 0.7f
#define BW_STILL_BALL 40.0f          /* px/s */
#define BW_STILL_PIN 30.0f
#define BW_DOWN_TILT 0.72f           /* a pin whose up vector's y is below this is down */

#define BW_DECK_END_Z (BW_PIN_ROW_Z + 3.0f * BW_PIN_SPACING * 0.87f + BW_PIN_R * 2.0f)
#define BW_BACK_ROW_Z (BW_PIN_ROW_Z + 3.0f * BW_PIN_SPACING * 0.87f)

/* the ten spots, head pin first, row by row from the bowler's left (x < 0 is the bowler's left) */
static inline void bw_pin_spot(int i, float *x, float *z) {
  static const int row_of[10] = { 0, 1, 1, 2, 2, 2, 3, 3, 3, 3 };
  static const int idx_of[10] = { 0, 0, 1, 0, 1, 2, 0, 1, 2, 3 };
  int row = row_of[i], k = idx_of[i];
  *x = ((float)k - (float)row * 0.5f) * BW_PIN_SPACING;
  *z = BW_PIN_ROW_Z + (float)row * BW_PIN_SPACING * 0.87f;
}

#endif
