# cartwheel-christmas

Christmas games for kids and families, made with
[cartwheel-engine](https://github.com/monteslu/cartwheel-engine). Each game runs as a
[wasmcart](https://github.com/wasmcart) cart: one shared screen, up to four players on gamepads, computer players
for empty seats.

All nine games use Cartwheel Engine 0.280.0. Look for the changing lights in Twinkle Tree,
powder that follows each turn in Sled Dash and reflections on the Jingle Pins lane.

## Building

```sh
scripts/fetch-deps.sh
scripts/build.sh
```

The carts land in `build/cart-wgpu/carts/`. See [AGENTS.md](AGENTS.md) for the tests and the rules every game
follows.

## Games

### Snowpal Scramble

![Four snowmen playing around a turquoise pond edged with frost](docs/screenshots/snowball.jpg)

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

Follow the blue tracks from the corners of the yard to the pond. Warm lamplight falls across the
snow, and the pond turns from deep blue in the middle to cloudy ice at the bank.

[See the snowstorm](games/snowball/art/shot-3.jpg) · [See the awards](games/snowball/art/shot-4.jpg)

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

On integrated graphics, choose **Auto** for a lighter reflection pass and
a 16.7 ms frame budget. High and Ultra keep screen-space reflections and
multisampling available. The deck keeps the largest shadow map for the pins.

- **The throw**: aim the line, then hold the throw button: a big power meter beside the ball fills from a soft blue to a
  hot red and back down again. Let go and the ball rolls with the power it shows; let go in the gold band near the top
  for the best ball. While it rolls, push left or right to put spin on it and hook it into the pocket: a swirl on the
  ball and a trail of lights ahead of it show the spin and where it is going. There is only so much spin to give, so it
  stays bowling.
- **Little ones**: bumpers (candy-cane rails rise out of the gutters) and a firmer quick tap, so a tap of the button
  always reaches the elves. On by default.
- **Grown-ups**: turn the bumpers off for the real game: step across the approach, pick the power and steer the hook.
  Real pin action, real scoring.
- Choose 5 or 10 frames. With a mouse or touch screen, drag down anywhere on the lane and release to roll.
  The meter accounts for the space below your starting point, so you can reach the gold band from the ball.
  Hold either side of the screen to steer. At the end every bowler’s whole card shows beside the cheering elves.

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

Windblown snow follows the bends. Look for cooler shadows beside the candy stripes and blue paint
at each jump. [See Pinewood Run in the afternoon](games/sledrace/art/shot-2.jpg).

![A red toboggan rounding the turn at Cocoa Bend](docs/screenshots/sledrace-3.jpg)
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

### Tinsel Tracks (`train`)

![Tinsel Tracks: the little steam engine and its toy wagons crossing the river on a trestle bridge](docs/screenshots/train.jpg)

Lay the track ahead of a little Christmas steam engine and get it to the station, one piece at a time, before it runs
out of rails. Six stops on the way to the North Pole (Snowy Meadow, Frozen River, Mountain Pass, Switch Yard, Forest
Village, North Pole), from a blue morning to a rosy dusk: go round the firs, cottages and snowmen, build a trestle
bridge over the river, dig a tunnel through the mountain, throw a switch to take the loop past a station, and pick up
the toy wagons waiting there (presents, a teddy bear, a rocking horse, a Christmas tree, candy), each one hopping onto
the train in a shower of glitter. The engine chuffs along on its own at a gentle pace, slows to a stop where the
track ends and toots for more, and goes on as soon as a piece joins on.

- One to four players together on one screen, each a kid who runs to their tile carrying a crate of track over their
  head; computer kids (Gentle, Busy or Off) fill the empty seats. A Gentle helper only lends a hand when the train is
  about to stop, so the way is the children's.
- The piece in your hands turns to join the track next to it; the gold tile always shows where the track can go next
  and the piece that fits, so a newcomer can follow it alone. Crates of track along the way give three more pieces.
- Three stars a stop: the station, every toy wagon, and on time (the train hardly waited). The stops unlock one by one
  on the map, and the stars you won are kept.
- Music: Jingle Bells, We Wish You a Merry Christmas and Deck the Halls (public domain) in our own arrangements.

| Pad | |
|---|---|
| Stick or d-pad | Walk to a tile |
| South | Lay a piece (or throw the switch you stand on) |
| West | Turn the piece |
| East | Take a piece back |
| North (hold) | Whistle: the train hurries |
| Shoulders | Jump to the end of the track |
| Start | Pause |

The river casts a turquoise tint along the banks. Wind-shaped drifts catch the afternoon light
in the Switch Yard. [See the last stop at dusk](games/train/art/shot-5.jpg).

![The Switch Yard with a loop of track by the station](docs/screenshots/train-2.jpg)

Tests: `node tests/train-rules.mjs` (the rules headless), `node tests/gate.mjs --gates-file train-gates.json`
(computer-played rounds on one stop and all six, a newcomer from the gold tile alone, an idle seat, the core moments as
frame bursts, grounding, flashes, contrast, no "no program" banner on any preset, nothing built in play).
Models: `games/train/tools/make-models.sh` (Blender, headless); music: `node games/train/tools/make-audio.mjs`;
launcher art: `games/train/tools/make-art.sh`. Codename `train` (`games/train`); credits in
[games/train/CREDITS](games/train/CREDITS).

### Elf Toyworks (`workshop`)

![Elf Toyworks](docs/screenshots/workshop.jpg)

Santa's sleigh leaves at the end of the night, and the toy workshop has orders to fill. Up to four elves share one
workshop: grab a tray of toy parts as it rides out of the candy-striped chute along the belt, put it on a bench and
hold the work button while the parts hop into place under the hammer, set the wooden toy on the turntable of a paint
booth of the colour the order board wants, wrap it at a wrap table while the box rises round it fold by fold, and drop
the present into the sleigh at the loading door. Trains, teddies, cars and rockets in red, blue and yellow; a present
that fills an order on the board earns the most, a fast one a bonus, any other present something too.

- Three nights, each with its own layout, a little busier than the last: Cosy Start (trains and teddies, two booths,
  one belt), Busy Belts (cars and yellow paint join; the long belt turns round now and then, after its frame glows
  gold, and the chute jams until an elf bangs its box loose) and Sleigh Eve (rockets, two chutes, and a paint shop
  that rolls along its rail from one bay to the other).
- One to four people on pads; computer elves (Easy, Normal, Hard) fill the other seats, and a person alone gets an
  Easy helper. Helpers leave a person's next job to them, and take it over only after a while with no pad touched;
  they spread over the benches and tables instead of crowding one.
- No reading needed: a bouncing arrow in the elf's colour floats over where the toy in hand goes next (the bench, the
  booth of a colour the board wants, the wrap table, the sleigh), and a bubble over the elf shows the button to press
  there; progress rings fill over the stations. Stars for the night, an award for every elf, and the next night.

| Pad | |
|---|---|
| Stick or d-pad | Walk |
| South | Grab and put down |
| West (hold) | Work: hammer, wrap, bang a jammed chute |
| East | Dash |
| Start | Pause |

Codename `workshop` (`games/workshop`); credits in [games/workshop/CREDITS](games/workshop/CREDITS).
Tests: `node tests/workshop-rules.mjs` (the rules headless) and `node tests/gate.mjs --gates-file workshop-gates.json`
(computer nights on 1 and 4 elves on every host, a toy's whole road from chute to sleigh, a newcomer from the cues
alone, text contrast, flashes, grounding, every graphics preset with no missing program, nothing built in play).
Launcher art: `games/workshop/tools/make-art.sh`; sounds and music: `games/workshop/tools/make-audio.mjs`.

### Lantern Choir (`carols`)

![Lantern Choir](docs/screenshots/carols.jpg)

Sing carols from house to house down a snowy street at night. Each player is a kid with a lantern and sings a part of
the carol: the tune, the harmony, the handbells or the low voice. Stars float down a beam of light to each lantern;
sing as a star reaches the ring round your lantern and your voice is heard in the carol. Sing well and the house in
front of the choir lights up, window by window, then the string lights along its roof; sing the last chord together
and the door swings open, warm light spills onto the snow and the family steps out to wave.

- One to four players on one screen; computer carolers (Gentle, Normal, Great) sing every part nobody takes, and
  never miss a note everyone sings together.
- Four carols, all public-domain melodies in our own arrangements, sung by voices made in code: Jingle Bells, Deck the
  Halls, Joy to the World and We Wish You a Merry Christmas, from the gentlest to the busiest. Each is sung at three
  houses with a walk between them; every house earns up to three stars, and each carol's best is saved.
- Notes: a star (sing), a star with a tail (hold it to the end of the tail), a bell from the second carol on (ring),
  and gold rings where every part sings at once. Few notes (the default: at most one a beat) or More.
- Nothing fails: a missed note dims the lantern for a moment and drops that voice from the carol until the next one.
  Everyone gets an award at the end (Right on time, Longest run, Bell ringer, Big voice, Team singer, Brightest lantern).
- Timing is on the carol's own audio clock, with wide windows for small hands (Great within 80 ms, Good within
  160 ms) and a Sound delay setting for a slow television.
- Controls: the bottom face button sings (hold it for a long note), the left one rings a bell.

Tests: `node tests/carols-rules.mjs` (the rules headless), `node tests/gate.mjs --gates-file carols-gates.json`
(the notes heard where they are drawn, whole carols sung through the pads by one and four players, a newcomer from
on-screen cues, flashes, text contrast, grounding, and no missing program or GPU build in play on any preset; GL and
WebGPU).
Music: `node games/carols/tools/make-music.mjs`; models: `games/carols/tools/make-models.sh` (Blender, headless);
launcher art: `games/carols/tools/make-art.sh`.

### Gingerbread Builders (`gingerbread`)

![Gingerbread Builders: four elf bakers stacking gingerbread houses on the kitchen counter](docs/screenshots/gingerbread.jpg)

Build a gingerbread house in a cosy kitchen at night. Gingerbread pieces drop from above one at a time (walls with
glowing candy-glass windows, long floors, shingled roofs, bricks, gumdrops, peppermints, candy canes and piping bags
of icing): steer each one as it falls, turn it, drop it fast, and stack a house on your cake board before the pieces
run out. Everything that lands is real physics: a tall tower sways, a peppermint rolls, a crooked roof slides off and
crumbles on the counter. Press ice and the whole house sets with royal icing so it holds together. When the pieces are
gone the elf judges come out and hold up their cards: stars for a tall house, for candy, and for style (a roof on top,
walls that stand up, few pieces dropped).

- One to four players on one screen. Contest: a board each, computer elves (Gentle, Normal, Clever) on every other
  board, most stars over three rounds wins. Together: one wide board for everyone, a computer helper for one player.
- Three rounds that get harder: faster pieces, candy canes, higher targets, and in round three the stand mixer on
  the counter rattles the boards (it hums and wobbles first, so nobody is caught out).
- Help for little ones: a see-through piece shows where yours will land, and a gold twinkle shows a good spot
  (always in round one; Builder help in Settings keeps it on). Dotted lines behind each house show the height for one,
  two and three stars.
- Everyone gets an award on the cake podium at the end: Star Baker, Tallest House, Sweetest House, Tidy Baker, Icing
  Champ, Busy Baker or Great Baker.
- Controls: stick or d-pad to move the piece, the side face buttons (or the shoulders) to turn it, the bottom face
  button (or down) to drop it fast, the top face button to ice the house.

![The elf judges hold up their cards](docs/screenshots/gingerbread-2.jpg)
![Together: one big house for everyone](docs/screenshots/gingerbread-3.jpg)

Tests: `node tests/gingerbread-rules.mjs` (the physics, the judges, the computer elves, determinism, headless),
`node tests/gate.mjs --gates-file gingerbread-gates.json` (whole computer-played games on one and four players, a
Together round, an idle seat, a newcomer from cues alone, the wobble moment as a frame burst, flashes, contrast,
grounding, no program missing on any preset and nothing built on the GPU in play, GL and WebGPU).
Music (public-domain carols in our own arrangements) and sounds: `games/gingerbread/tools/make-audio.mjs`; launcher art:
`games/gingerbread/tools/make-art.sh`.

Codename `gingerbread` (`games/gingerbread`); credits in [games/gingerbread/CREDITS](games/gingerbread/CREDITS).

### Twinkle Tree (`ornaments`)

![Twinkle Tree: four players, four trees in a cosy room at night](docs/screenshots/ornaments.jpg)

An ornament match puzzle on big Christmas trees for one to four players. Every seat has its own tree in a cosy
living room at night, its elf at its foot holding up the next ornament in a glowing ring, its bottom branches already
dressed with ornaments waiting for a match. Move the gold hook along the top of the tree and drop the ornament: it
falls down its column to the lowest free branch. Three of a kind in a row along a branch or down a column pop in a burst of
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
the lights as a burst of frames, flashes, grounding of every hook and prop and room between the ornaments in a column,
text contrast, no "no program" banner on any preset, nothing built on the GPU in play). Models:
`node games/ornaments/tools/models/make-models.mjs`; sounds and music: `node games/ornaments/tools/make-audio.mjs`;
launcher art: `games/ornaments/tools/make-art.sh`.

Codename `ornaments` (`games/ornaments`); credits in [games/ornaments/CREDITS](games/ornaments/CREDITS).

## License

MIT, see [LICENSE](LICENSE). Each game's `CREDITS` lists the licences of its assets.
