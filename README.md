# cartwheel-christmas

Christmas games for kids and families, made with
[cartwheel-engine](https://github.com/monteslu/cartwheel-engine). Each game runs as a
[wasmcart](https://github.com/wasmcart) cart: one shared screen, up to four players on gamepads, computer players
for empty seats.

## Building

```sh
scripts/fetch-deps.sh
scripts/build.sh
```

The carts land in `build/cart-wgpu/carts/`. See [AGENTS.md](AGENTS.md) for the tests and the rules every game
follows.

## Games

### Snowpal Scramble

![Snowpal Scramble](docs/screenshots/snowball.jpg)

Up to four snowmen in a snowy back yard, in a snowball fight. Tap to throw a snowball at the snowman the ring
marks, hold to roll a big one, slide out of the way, catch the gold stars that fall from the sky and walk into
gifts for a surprise (three snowballs at once, a giant snowball, fast boots, a shield of ice, a snow cannon). Hide
behind the snow walls and the little firs, and walk into a broken wall to pack it back up. Three hits and a snowman
flops into a pile of snow and builds itself back up two seconds later: nobody is ever out. Whoever has the most
stars when the time is up wins, and everyone climbs onto the podium for an award.

- One to four people on pads; computer snowmen (Easy, Normal or Hard) fill the other seats. On the join screen the
  seats a person does not take already hold Easy computer snowmen, so a child playing alone has three snowmen to throw
  at; a person who joins takes one over, and up or down on a seat changes its level or empties it. A round never
  starts with fewer than three snowmen.
- A throw winds up, lobs a big snowball high over the yard with its shadow on the snow under it and a puff of powder
  behind, and comes down on the snowman the ring marks (with nobody ahead, it turns to the nearest snowman). A hit
  rocks the snowman back and knocks a chunk of snow off it; a big snowball knocks it sliding.
- Each person picks big or small aim help on the ready card, so a young child and a grown-up can play together.
- The player in the lead wears a crown, and a hit on the crown is worth more. Gifts come up near whoever is behind.
- Rounds are 1, 1.5 or 2 minutes (Settings). The last 20 seconds are a snow storm with stars worth double.
- The camera stays close on the snowmen and widens as they spread out, and the snowmen keep near each other, so
  everyone can see their own snowman from across the room; an arrow at the edge of the screen points to a star or
  gift out of view.

Codename `snowball` (`games/snowball`); credits in [games/snowball/CREDITS](games/snowball/CREDITS).

### Jingle Pins (`elfbowl`)

![Jingle Pins](docs/screenshots/elfbowl.jpg)

Ten-pin bowling in the elves' workshop, where the pins are ten little elves. Stand behind the bowler and roll a shiny
glass ornament down the lane at them: they brace, and a solid ball sends them flying, arms and legs flailing, hats
popping off, spinning end over end off the side walls and each other into the pit with a "whee!". Nobody is hurt: they
lie there giggling, then hop back up while the pinsetter sweeps and their hats pop back on. One elf
wears the gold star hat and hops along the back row while you aim: knock it down to win a star. One to four bowlers take
turns on one lane, with computer bowlers (Easy, Normal, Hard) for empty seats; press throw while a computer bowls to
hurry its ball along.

- **Little ones**: bumpers (candy-cane rails rise out of the gutters) and an easy roll: aim, press, it rolls. On by
  default.
- **Grown-ups**: turn the bumpers off for the real game: step across the approach, draw the ball back for power, aim the
  line and stop the curve meter to hook it into the pocket. A line of lights shows where the curve will take it, and
  even the strongest curve from the middle reaches the elves. Real pin action, real scoring.
- A short game of 5 frames or a full game of 10; a pad, or a touch screen (pull back from the ball and let go). At the
  end every bowler's whole card shows beside the elves cheering under the winner's ornament.

![A strike: the elves fly and the crowd cheers](docs/screenshots/elfbowl-2.jpg)
![The results: every frame of each card, and the elves cheering under the winner's ornament](docs/screenshots/elfbowl-3.jpg)

Codename `elfbowl` (`games/elfbowl`); credits in [games/elfbowl/CREDITS](games/elfbowl/CREDITS).

### Sled Dash (`sledrace`)

![Sled Dash: four players in split screen on Lantern Ridge](docs/screenshots/sledrace.jpg)

A sledding race down snowy Christmas hills for one to four players, with computer kids in every other sled. Six
kids race on toboggans, runner sleds, saucers and snow tubes down a groomed lane with candy-striped kerbs, between
candy canes and lamp posts strung with coloured bulbs and bunting, past cheering kids, snowmen, decorated firs and
gingerbread houses, under an arch of lights every few seconds: grab presents and ride through the gates for a burst of speed, fly off the
jumps with spins, flips and grabs, and land them for a boost. Three hills (Cocoa Bend on a bright morning with
candy canes and strings of lights, Pinewood Run through a forest of dressed firs in the golden afternoon, Lantern
Ridge under paper lanterns at sunset with the giant jump) or the Holiday Cup over all three, and a crowd of kids
cheering at the finish. Each person gets their own view (side by side for two, in
quadrants for three and four, with a map of the whole hill in the spare quadrant for three); the camera swings out on
the turns to show each kid's face, and a kid grins back over their shoulder after a boost or a pass. Off a jump the camera
turns and draws back with the sled, so the kid stays whole in the picture through the highest flight, in every view.
Every hill, sled and effect is built and drawn once under the loading screen (each graphics preset and each count of
views too), so a race makes nothing new on the GPU.

Kind to young players: the sled goes down the hill by itself, and with the stick let go the steering help follows the
good line; nobody crashes out (a snowman is a poof of snow, a landing mid-trick a wobble); whoever is behind gets a
gentle tailwind and bigger present boosts; every racer is celebrated on the podium with an award. For grown-ups: the
inside line is shorter, carving costs speed, a tuck is faster but steers wider, drafting, a push start on the green
light, trick combos, and Speedy computer kids.

| Pad | |
|---|---|
| Stick or d-pad | Steer |
| South (hold) | Tuck down and go faster; press on GO for a push start |
| West, North, East in the air | Spin, flip, grab |
| Start | Pause |

![Cocoa Bend: a red toboggan down the groomed lane, presents ahead](docs/screenshots/sledrace-3.jpg)
![The podium: every kid on the hill celebrated, with an award each](docs/screenshots/sledrace-2.jpg)

Codename `sledrace` (`games/sledrace`); credits in [games/sledrace/CREDITS](games/sledrace/CREDITS).

### Starlight Sleigh (`games/sleigh`)

![Starlight Sleigh](docs/screenshots/sleigh.jpg)

Fly a reindeer sleigh over a snowy town at night and drop presents down chimneys, into stockings hung between the
houses and onto doorsteps. Every house that gets a present lights its windows and its string lights, and the goal is
a lit street: five neighbourhoods across one night (Maple Lane, Pine Hill, Harbor Row, Town Square, Frosty Farm),
each adding something new: tall trees and stocking lines, wind off the water, geese and the big town tree whose star
lights it up when you fly through it, snow clouds over the farm.

- One to four players on one screen; computer helpers (Easy, Normal, Hard) fill any seat. Beside a person a helper
  waits at the back of the sky and only takes a house that went by with no present, so the houses are the child's.
- Together (the default): one team score and streak. Friendly: each sleigh counts its own and everyone ends with a
  medal with a picture on it (Chimney Champ, Stocking Star, Super Streak, Star Catcher, Busy Elf, Doorstep Hero).
- Nothing fails: a present on a roof slides down to the doorstep, a bump only spins the sleigh, and every street ends
  in a celebration with one to three stars. Aim help (Big, Small, Off) curves a near miss into the chimney.
- Each sleigh shows where its present will land, a star, heart, tree or bell in its colour, turning gold over a
  chimney or a stocking. With Big aim help a present dropped over the gold marker, or a moment after it moves on,
  goes where it showed.
- Presents are big wrapped boxes with a ribbon, in the sleigh's colour, turning as they fall with a trail of
  sparkles. Every delivery celebrates where it lands: the house swells warm and lights up, stars pop up and fly to the
  score, which counts it at once, with a chime and a puff of snow. A chimney is the biggest, sparkles pouring out of
  it; a present on a roof counts as it lands and slides down and hops onto the doorstep.
- Sleighs never crash into each other or cover one another on screen: two that meet ease apart, one over the other
  or side by side. A snow cloud frosts a sleigh white for a moment.
- Controls: stick or d-pad to fly, any face button to drop a present.

Tests: `node tests/sleigh-rules.mjs` (the rules headless), `node tests/gate.mjs --gates-file sleigh-gates.json`
(CPU streets on GL and WebGPU, an idle seat, grounding, a newcomer from cues alone, flashes, a five-street soak, the
frame time of four sleighs over Town Square on High and Very Low, a present's size and a delivery's feedback against
the v0.6.0 cart, every text at 4.5:1 against what it sits on, and no "no program" banner on any preset through a
player's whole path).
Models: `games/sleigh/tools/make-models.sh` (Blender, headless); launcher art: `games/sleigh/tools/make-art.sh`.

### Twinkle Tree (`ornaments`)

![Twinkle Tree: four players, four trees in a cosy room at night](docs/screenshots/ornaments.jpg)

An ornament match puzzle on big Christmas trees for one to four players. Every seat has its own tree in a cosy
living room at night, its elf at its foot holding up the next ornament, its bottom branches already dressed with
ornaments waiting for a match. Move the gold hook along the top of the tree and drop the ornament: it falls down
its column to the lowest free branch. Three of a kind in a row along a branch or down a column pop in a burst of
glitter, the ornaments above drop into the gaps, and a line that drop makes pops too: a chain. Every pop lights
your tree a branch further, from the star down, each branch's string of bulbs swelling in, glowing in its own
colours, and a gold bead garland drawn along it. Light the whole tree first to win the night; three nights a
game, stars for every tree each night and an award for everyone at the end.

Six ornaments, each its own shape as well as its own colour: a red ball, a gold bell, a blue drop, a green pine cone, a
purple star, and a silver snowflake that counts as any of them. Night one has four kinds, nights two and three all
five and more lights to win.

Kind to young players: nothing is ever lost (a full tree lets its bottom branch drop into the presents), the column
your hook is over shows where the ornament will land, and when you wait a moment a gold arrow points at a good place
to drop. Computer kids (Gentle, Normal, Speedy) play the trees nobody holds. For grown-ups: swap the held ornament for
the elf's, set up chains for extra lights, and race the Speedy kids.

| Pad | |
|---|---|
| Stick or d-pad | Move the hook |
| South (or down) | Drop the ornament |
| West | Swap it for the one the elf holds |
| Start | Pause |

![One person and a computer kid: the elf holds up the next ornament](docs/screenshots/ornaments-2.jpg)
![The end of a night: every tree lit and dressed in gold garlands](docs/screenshots/ornaments-3.jpg)

Tests: `node tests/ornaments-rules.mjs` (the rules headless), `node tests/gate.mjs --gates-file ornaments-gates.json`
(whole games of computer kids on two and four trees on every host, an idle seat, a newcomer from cues alone, the pop and
the lights as a burst of frames, flashes, grounding of every hook and prop, text contrast, no "no program" banner on any
preset, nothing built on the GPU in play). Models: `node games/ornaments/tools/models/make-models.mjs`; sounds and
music: `node games/ornaments/tools/make-audio.mjs`; launcher art: `games/ornaments/tools/make-art.sh`.

Codename `ornaments` (`games/ornaments`); credits in [games/ornaments/CREDITS](games/ornaments/CREDITS).

## License

MIT, see [LICENSE](LICENSE). Each game's `CREDITS` lists the licences of its assets.
