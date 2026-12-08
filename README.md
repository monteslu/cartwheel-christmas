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
gifts for a surprise (three snowballs at once, a giant snowball, fast boots, a shield of ice, a snow cannon). Three
hits and a snowman flops into a pile of snow and builds itself back up two seconds later: nobody is ever out.
Whoever has the most stars when the time is up wins, and every player gets an award.

- One to four people on pads; computer snowmen (Easy, Normal or Hard) fill the other seats.
- Each person picks big or small aim help on the ready card, so a young child and a grown-up can play together.
- The player in the lead wears a crown, and a hit on the crown is worth more. Gifts come up near whoever is behind.
- Rounds are 1, 1.5 or 2 minutes (Settings). The last 20 seconds are a snow storm with stars worth double.

Codename `snowball` (`games/snowball`); credits in [games/snowball/CREDITS](games/snowball/CREDITS).

### Jingle Pins (`elfbowl`)

![Jingle Pins](docs/screenshots/elfbowl.jpg)

Ten-pin bowling in the elves' workshop, where the pins are ten little elves. Stand behind the bowler and roll a shiny
glass ornament down the lane at them: they brace, tumble, giggle and hop back up while the pinsetter sweeps. One elf
wears the gold star hat and hops along the back row while you aim: knock it down to win a star. One to four bowlers take
turns on one lane, with computer bowlers (Easy, Normal, Hard) for empty seats; press throw while a computer bowls to
hurry its ball along.

- **Little ones**: bumpers (candy-cane rails rise out of the gutters) and an easy roll: aim, press, it rolls. On by
  default.
- **Grown-ups**: turn the bumpers off for the real game: step across the approach, draw the ball back for power, aim the
  line and stop the curve meter to hook it into the pocket. A line of lights shows where the curve will take it, and
  even the strongest curve from the middle reaches the elves. Real pin action, real scoring.
- A short game of 5 frames or a full game of 10; a pad, or a touch screen (pull back from the ball and let go). At the
  end the elves cheer under the winner's ornament.

![A strike: the elves tumble and the crowd cheers](docs/screenshots/elfbowl-2.jpg)
![The results: the elves cheer under the winner's ornament](docs/screenshots/elfbowl-3.jpg)

Codename `elfbowl` (`games/elfbowl`); credits in [games/elfbowl/CREDITS](games/elfbowl/CREDITS).

### Sled Dash (`sledrace`)

![Sled Dash: four players in split screen on Lantern Ridge](docs/screenshots/sledrace.jpg)

A sledding race down snowy Christmas hills for one to four players, with computer kids in every other sled. Six
kids race on toboggans, runner sleds, saucers and snow tubes past snowmen, firs, cabins and candy-cane gates: grab
presents and ride through the gates for a burst of speed, fly off the jumps with spins, flips and grabs, and land
them for a boost. Three hills (Cocoa Bend on a bright morning, Pinewood Run through the firs, Lantern Ridge at sunset
with the giant jump) or the Holiday Cup over all three. Each person gets their own view (side by side for two, in
quadrants for three and four).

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

## License

MIT, see [LICENSE](LICENSE). Each game's `CREDITS` lists the licences of its assets.
