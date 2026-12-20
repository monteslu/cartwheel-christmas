# Changelog

Releases of cartwheel-christmas. Each version's section is its GitHub release notes.

## 0.23.1

- Jingle Pins spends less time rendering the lane. Auto uses the two room
  reflections and single-sample HDR. Manual graphics presets retain the
  full post-processing options. The deck reuses its static reflection and
  only the pin light needs a 2048-pixel shadow map.

## 0.23.0

- All nine games use Cartwheel Engine 0.280.0 with refreshed GL and WebGPU shaders and new gameplay screenshots.
- **Jingle Pins** returns the camera to the ball sooner. Dragging from the ball can now reach full power
  before the edge of the screen. The lane uses filtered reflections and softer shadows.
- **Snowpal Scramble** has more detailed pond ice. **Sled Dash** sends powder out of turns.
  **Tinsel Tracks** varies the profiles of the pines along the tracks.
- **Starlight Sleigh** adds brighter ribbons of aurora. **Lantern Choir** adds curving runner tracks
  and different shades of lamplight in the windows.
- **Elf Toyworks** has a new embroidered rug. **Gingerbread Builders** and **Twinkle Tree** use quieter
  backgrounds so the pieces stand out. Each tree has its own light colors and rhythm.

## 0.22.2

- **Snowpal Scramble** adds a frost rim to the pond, warms the yard lighting and breaks up repeating ridges in the snow.
- **Sled Dash** follows the turns with windblown snow and makes the jump markings easier to see.
- **Tinsel Tracks** adds a turquoise reflection along the riverbanks and varies the snowdrifts beside the tracks.

The launcher and README now feature 15 game screenshots and six gallery images captured at 1080p or higher.

## 0.22.1

- **Built with cartwheel-engine 0.129.3** (from 0.129.2), which lets a debug build of a game close without stopping
  over the models and materials the game still holds (debug builds of Workshop, Gingerbread, Elf Bowl and Ornaments
  stopped at shutdown), and compiles text drawn with a style written in the call in a debug build. Release builds and
  carts draw and play as before.

## 0.22.0

- **All nine games have a Display resolution setting in the Graphics page**: Auto (the size the player's host asks
  for, as before), 720p, 1080p, 1440p or 2160p. On play.wasmcart.org, which asks every game for 720p, a player can
  pick 1080p or 1440p in the game itself. The page asks before it keeps a larger size and goes back after ten seconds
  without an answer; menus, HUD and text keep their layout and get sharper, and the choice is saved with the other
  graphics settings.
- **Built with cartwheel-engine 0.129.2** (from 0.128.0), which also fixes a stop some frames after the picture was
  made larger on Low or Very Low in a scene with many lights.

## 0.21.0

- **All nine games say in their carts that four can play at once** (the manifest's `players`), so a launcher or
  play.wasmcart.org can offer them to several people.
- **Built with cartwheel-engine 0.128.0** (from 0.127.4), which writes that count into the cart from each game's
  project or build file.

## 0.20.2

- **Built with cartwheel-engine 0.127.4** (from 0.127.3). On a WebGPU host the engine now sends large buffers to the
  GPU in parts of 4 MiB, where one very large write on a scene change could stop a game. None of these nine games
  loads that much at once, so they play as before.
- The engine also stops a light turned down to zero from taking a place among the lights that shine through
  volumetric fog; none of these games uses that fog.

## 0.20.1

- **Built with cartwheel-engine 0.127.3** (from 0.127.0). Its work on objects that follow drawn ground makes games
  with engine terrain smoother; none of these nine games uses that terrain, so they play as before.
- The engine also fixes a model that changes its shape between copies drawing with missing parts on a GL host, and
  triangle culling on a WebGPU host dropping triangles of two shapes that share their triangle list.

## 0.20.0

- **Show controls** in Settings (On or Off, On by default, kept for next time): Off hides the reminder of the buttons
  during play in Snowpal Scramble, Jingle Pins, Sled Dash, Starlight Sleigh, Tinsel Tracks, Lantern Choir, Gingerbread
  Builders and Twinkle Tree. Prompts that ask for something now stay (the drop button over a chimney, the button on a
  note, "let go to roll"). Elf Toyworks has only such prompts, so it has no such row.
- **Twinkle Tree: opening Settings from the pause menu no longer ends the night**: the game went back to the title's
  trees behind the menu, and play went on with no tags, prompts or score.
- **Tinsel Tracks' loading is safer**: its warm-up kept a list of the scene's objects over many renders, and a render
  may replace some of them; it now holds on to the ones it lists and lists them again as it goes.
- **Built with cartwheel-engine 0.127.0** (from 0.126.5).

## 0.19.0

- **Built with cartwheel-engine 0.126.5** (from 0.123.0).
- **Gingerbread Builders, Twinkle Tree and Jingle Pins no longer crash now and then on a native WebGPU host**: the
  engine's renderer read past the end of a table while drawing a scene with triangle culling on (Gingerbread Builders
  crashed in about one run in five on a Steam Machine). The same fix keeps a see-through mesh from being drawn with
  another mesh's culled triangles in carts.
- **The loading screen never stands still**: a soft light sweeps over the bar on every frame, and a long stage shows
  the seconds it has taken. Each game's scene, its setup and its first warm-up step now load in frames of their own.
- **Every game starts on Auto graphics** unless the player picked a setting; a web player that asks for a preset gets
  that preset.
- **Every game draws with the right program on every step Auto graphics takes**: the program tables are surveyed on
  Auto's in-between steps (High with shadows Medium, Medium with ambient occlusion off, Low with effects Very Low)
  too, and switched along each step both ways in play.
- **Checks run for this release** on a Steam Machine and a 7600: Gingerbread Builders' whole game and newcomer run on
  native WebGPU three times each; loading frames on every game (GL and WebGPU) with its control; the hitch gates of
  Gingerbread Builders, Twinkle Tree, Elf Toyworks, Tinsel Tracks (every preset) and Sled Dash (every preset) with a
  control; Snowpal Scramble's programs on every preset and both backends with its control; a program survey of all
  18 native apps and the 9 Auto carts on both backends; every cart's smoke run; prompts, rules, cart art and version
  checks.

## 0.18.3

- **No game's loading screen stands still any more**: Lantern Choir, Gingerbread Builders, Twinkle Tree, Tinsel Tracks
  and Elf Toyworks held the loading screen for one to three seconds at a time while they set up (their fonts, painted
  textures, models and the drawing of every graphics setting, all in one frame). That work is now cut into small
  steps, one a frame, so the bar keeps moving: on a laptop GPU the longest loading frame of each game's own work went
  from 0.6 to 1.5 seconds down to about a tenth of a second. Starlight Sleigh's town no longer pauses its first title
  frame (its models are read under the loading screen), and Sled Dash reads its snow textures one a frame.
- **Tinsel Tracks and Sled Dash no longer free part of their warm-up scene inside a loading phase**, which could crash
  Tinsel Tracks soon after loading.
- **Jingle Pins draws its alley with every program it needs when Auto graphics steps down in play.** Auto's rung
  between Low and Very Low (Low with effects at Very Low) asked for 16 program states the table lacked, so a browser
  that stepped down drew the lane, walls, rails, presents and crowd with a near program (no shadows or fog) and logged
  an error for each. They are in the table now.
- **Jingle Pins: the "Great!" cheer sits on a dark card edged in gold**, so it reads over the busy lane behind it.
- **Jingle Pins: the throws check runs as four gates** (bumpers, release, nudge, hurry), so none holds a slow lane for long.
- **Lantern Choir: the bow on each wreath is a bow** (loops up and out, tails hanging apart, sized to its wreath), not a
  big red "V" on the lamp posts.
- **Lantern Choir's cover shows all four carolers** in front of the open door, with the sky above for the name.
- **Gingerbread Builders' houses go up square**: the computer elves (and a player's autopilot) no longer build
  crooked, leaning houses. Nothing square is set on a gumdrop or a candy cane, a cane lies across the middle of a floor
  (a gumdrop may sit on it) so the next walls have room, walls are never stacked on another wall's top, and each elf
  thinks ahead about a piece that would land crooked or knock another crooked.
- **Gingerbread Builders' judges stand beside the house**: their cards never cover it, and each card shows its picture
  and empty stars the moment it comes up, the first star filling straight away (no blank cards).
- **Gingerbread Builders' kitchen is warmer**: a warmer lamp and fill light, deeper shadows and brighter counter lamps.

## 0.18.2

- **Twinkle Tree builds nothing on the GPU in play on WebGPU**: the elves' eye shine drawn on one elf alone was first
  drawn in play, and the first time graphics stepped under High it built a pipeline mid-night. The loading screen now
  draws every face part of the elves both ways, on all of them together and on one alone.
- **Twinkle Tree's next ornament is easy to spot**: the elf holds it up as big as one on the tree, in a softly
  breathing ring of its own colour over a dark disc.
- **Twinkle Tree's ornaments no longer touch the one below them** in a column: each kind is drawn as big as fits its
  branch, with a little room to spare.
- **Tinsel Tracks has a title of its own**: the name in big cream letters with a red rim, as on its cover, over a line
  of track the little engine chugs along, and the menus in the game's own rounded letters.
- **Tinsel Tracks' kids are bigger**, so they are easy to see from the camera high over the board.
- **Every Tinsel Tracks kid joins the cheer at the station**: a kid left far behind (a seat nobody is playing) now
  dashes over to the line in front of the train, and kids cheer once they are in the line, not on the way; each
  award waits until its kid is there.
- **"Toot toot!" grows in and shrinks away** as the train sets off, always at full strength (it used to fade out), and
  the train's other words wait their turn instead of drawing on top of it.
- **The stop's name fits inside the "Pick a stop" panel.**

## 0.18.1

- **Elf Toyworks' computer elves spread out**: a bench, booth or table another elf stands by or is headed for now
  counts as further away, so helpers take the free bench a few steps on instead of crowding one, and an elf with
  nothing to do steps away from the others. Four computer elves stand three in a bunch a third less often.
- **Cosy Start's rug is no longer half empty**: two of its hammer benches moved from the wall to the lower middle of
  the rug, below the wrap table.
- **Elf Toyworks' launcher art shows what it says**: each screenshot is taken at its moment in the game (the night its
  label names, the results card for "The results"), the README picture is Busy Belts, and the cover stands on Sleigh
  Eve's blue rug.

## 0.18.0

- **Twinkle Tree** (new): an ornament match puzzle on big Christmas trees for one to four players on one screen. Every
  seat decorates its own tree in a cosy living room at night: move the gold hook, drop the ornament down its column,
  and three of a kind in a line along a branch or down a column pop in a burst of glitter, with chains when the ones
  above drop into a new line. Every pop lights the tree a branch further from the star down, its bulbs glowing in their
  own colours and a gold garland drawn along each lit branch; light the whole tree first to win the night. Each tree
  starts with its bottom branches dressed, six ornaments with their own shapes (a silver snowflake counts as any), three
  nights a game with stars and an award for everyone, computer kids for empty seats, a gold arrow that shows a good
  drop to new players, music on O Christmas Tree and Joy to the World (public domain) in our own arrangements.

## 0.17.2

- **Starlight Sleigh's town is made in its first frame again**, not under the loading screen: made there, its star drew
  with a state none of the game's program tables holds, so it was left undrawn and an error was logged. Its songs and
  effects are still made in small steps under the loading screen.
- The cart smoke test runs Jingle Pins, Sled Dash and Starlight Sleigh long enough to get past their loading screens,
  which now take more frames (0.17.1's release run stopped at that check, so this release carries its carts).

## 0.17.1

- **Loading never looks stuck**: Sled Dash, Starlight Sleigh, Snowpal Scramble and Jingle Pins no longer hold the
  loading screen still for up to two seconds while they set up. Their start-up work (Starlight Sleigh's songs, Jingle
  Pins' painted textures, the fonts, the yards, hills and models, and Sled Dash's drawing of every graphics setting)
  is cut into small steps, one a frame, so the bar keeps moving; a new hill picked in Sled Dash loads the same way.
  Starlight Sleigh's town is now made under the loading screen, so its first title frame no longer pauses. The
  games look and play exactly as before.

## 0.17.0

- On cartwheel-engine 0.123.0 (from 0.117.6). Every game's program table is regenerated for the engine's new
  shaders (Starlight Sleigh's gains the shadowless clustered-light twins its lamps switch to).
- **Graphics start where the host asks**: a web player that prefers Medium (play.wasmcart.org) opens every game at
  Medium on a first run instead of High; a player's saved choice still wins.
- **Every game starts on Auto graphics**: Snowpal Scramble and Jingle Pins now start on Auto, as Sled Dash and
  Starlight Sleigh do, and step down during play on a machine that cannot keep up.
- **Sled Dash** no longer forces Auto back to High after loading or on a first run; it keeps the start the engine
  chose (High, or the host's preset). A save left on a low step by an older version still goes back to that start once.
- **Tinsel Tracks** and **Gingerbread Builders** start their graphics on Auto at the host's preset (High without one)
  after loading; they were left on Very Low, the last step their loading screen draws.

## 0.16.0

- **Gingerbread Builders** (new): build a gingerbread house in a cosy kitchen at night. Walls, floors, roofs, bricks,
  gumdrops, peppermints, candy canes and icing bags drop one at a time; steer, turn and drop each one onto your cake
  board, and everything that lands is real physics: a tall tower sways and a crooked roof slides off and crumbles.
  Ice the house to set it. Elf judges hold up cards with stars for height, candy and style after each of three rounds,
  and everyone gets an award on the cake podium. One to four players on one screen: Contest (a board each, computer
  elves on the empty boards) or Together (one wide board for everyone). A see-through piece and a gold twinkle show
  newcomers where to build. Gates: whole computer-played games on one and four players, Together, an idle seat, a
  newcomer from on-screen cues, the wobble moment, flashes, contrast, grounding, programs on every preset and nothing
  built on the GPU in play, GL and WebGPU.

## 0.15.0

- **Tinsel Tracks** (new): a toy train track builder for one to four players. Lay track one piece at a time ahead of a
  little Christmas steam engine and get it to the station before the rails run out, over six stops to the North Pole:
  round firs and cottages, a trestle bridge over a frozen river, a tunnel through a mountain, a switch to take the loop
  past a station, and toy wagons to pick up on the way. The piece in hand turns itself to join the track, a gold tile
  shows where the track can go next, computer kids fill empty seats, and every stop gives up to three stars and an
  award for each kid. Music: public-domain tunes in our own arrangements. Gates for the rules, computer-played games on
  one and four players, a newcomer from the gold tile alone, the core moments as frame bursts, contrast, flashes,
  grounding, programs on every preset and nothing built in play.

## 0.14.0

- **Lantern Choir** (new game): sing carols from house to house down a snowy street at night. One to four players
  each hold a lantern and sing a part (the tune, the harmony, the handbells or the low voice) as stars and bells float
  down a beam of light to the lantern; computer carolers sing every part nobody takes. Singing in time lights the house
  window by window, then its string lights; the last chord sung together opens the door and the family steps out to
  wave. Four public-domain carols (Jingle Bells, Deck the Halls, We Wish You a Merry Christmas, Joy to the World) in
  our own arrangements with voices made in code, three houses each with up to three stars, an award for every caroler,
  and each carol's best saved. Nothing fails: a missed note only dims the lantern. Wide timing windows on the carol's
  own audio clock and a Sound delay setting.

## 0.13.0

- **Elf Toyworks** (new): a toy workshop rush for one to four elves on one screen. Grab a tray of toy parts off the
  belt, hammer the toy together at a bench, paint it in a booth of the colour the order board wants, wrap it at a wrap
  table and drop the present into Santa's sleigh before the night runs out. Three nights, each with its own layout and
  a little busier than the last: Cosy Start, Busy Belts (a belt that turns round, a chute that jams) and Sleigh Eve (a
  paint shop that rolls along its rail). Computer elves (Easy, Normal, Hard) fill empty seats; a bouncing arrow and a
  button bubble show a newcomer where the toy goes next, so no reading is needed. Stars for the night and an award for
  every elf. Music: our own arrangements of public-domain carols. Graphics start on Auto.

## 0.12.0

- **Jingle Pins**: a power meter and spin you steer. Hold the throw button and a big meter beside the ball fills, from
  a soft blue up to a hot red and back down again; let go and the ball rolls with the power it shows, and the meter
  stays a moment to show it, with a cheer for a ball let go in the gold band near the top. A quick tap still rolls,
  firmer with the bumpers up, so little ones always reach the elves. While the ball rolls, left and right put spin on
  it and hook it across the lane, within a limit so it stays bowling; a swirl on the ball, a bent arrow and a trail of
  lights ahead of it show the spin and where it is going. On a touch screen, pull back and let go, then hold a side of
  the screen to steer. Computer bowlers hold and let go of the same meter and steer their balls by level. This replaces
  the curve meter and drawing the ball back with down. New checks: the power let go at is the meter's and a strong
  release is much faster than a weak one, the spin steers the ball across the lane, and the meter's text holds its
  contrast.

## 0.11.1

- **Sled Dash**: the words that pop up during a race (presents, candy gates, big air, tricks, the start) and the
  jump sign now sit in a band just under the top bar, above the hill ahead, so they no longer cover where the rider is
  going. The jump sign is one row (ramp, "Jump!", what to press in the air), and "Super start!" waits for GO to pop
  away before it shows.

## 0.11.0

- **Sled Dash**: no more stutter in a race. Every shader and render pipeline the game can use (all three hills, every
  graphics setting, one to four views) is built under the loading screen, and a hill change is built under a loading
  screen too, so nothing is built during play. Those builds used to cost long frames that made Auto graphics step down,
  on some machines all the way to Very Low; a save left on a low step by an older version goes back to the top step
  once. The camera follows the rider through every jump, rising and turning with the flight, so the kid and sled stay
  in view in single and split screen. New gates: nothing built after loading and no long frame in a played race, and
  the rider kept in frame in every airborne frame.

## 0.10.0

- **Jingle Pins**: a solid ball throws the elves about like cartoon pins: they fly up off the deck spinning end over
  end, arms and legs flailing and hats popping off, rattle off the side walls and each other and drop into the pit
  with a "whee!" and a puff of snow, then hop back up giggling with their hats back on; the camera pulls back to hold
  the scatter and the pad rumbles on a big one. The ball reaches the elves fast and hits hard; the line covers just the
  lane, turns smoothly on the stick or the d-pad (eased in and out, slower on a light push) and the curve keeps its
  bend at the new speed, with the guide line redrawn to match. The results show every bowler's whole card, ten frames
  and the last frame's fill balls. A game of computer bowlers alone can be set up and restarted from any pad. Score
  card inks deepened so every mark reads. The program table holds the states a preset switch and the new clear
  kickback guard need, so no draw is left out.

## 0.9.1

- Launchers show every game by its name: Starlight Sleigh's cart had no title and Jingle Pins' cart was titled
  "elfbowl". The art check now fails a cart with no title or one titled with its id.

## 0.9.0

- **Sled Dash**: the hill dressed for Christmas: candy-striped kerbs and runner tracks down the lane, lamp posts and
  candy canes with strings of bulbs along the berms, bunting, piles of presents, cheering kids and snowmen, arches over
  the lane and more presents and candy-cane gates to chase. The chase camera sits closer and higher, swings out on
  turns and lets the kid climb the frame off a jump; kids grin back over a shoulder after a present, gate, trick or
  pass. New Blender-built props (snowman, gingerbread house, log cabin, arches, lamp post, trophy, saucer, snow tube).
  Pop-up words swell in and out instead of fading. Three-player games show a map of the hill in the spare corner.
  Podium award pills and medal numbers now read clearly. Four views on High stay under 15.5 ms at the 95th percentile.
  New gates for jumps, missing programs on both renderers and text contrast.

## 0.8.0

- **Snowpal Scramble**: a child playing alone gets three computer snowmen (CPU Easy seats on the join screen, which
  a person takes over or changes); a round never starts with fewer than three snowmen. The throw winds up and follows
  through, lobs a bigger ball with a shadow and a powder trail onto the snowman it was thrown at, and splats with
  lumps; with nobody ahead it turns to the nearest snowman; a lob clears your own wall. A hit rocks the snowman away
  and knocks snow off; a big ball sends it sliding. Every HUD word reads on snow. New gates for solo play, the throw,
  missing programs on every preset and text contrast.

## 0.7.0

- **Starlight Sleigh**: dropping a present feels like delivering one: presents twice the size, wrapped in the sleigh's
  colour, turning with a sparkle trail and a squash on landing; every landing lights the house at once, pops stars that
  fly to the score and chimes; a chimney landing pours gold sparkles out of the chimney; a roof landing counts at once
  and slides visibly to the doorstep; a press over the gold marker always lands; prompts on dark pills that read on
  snow. New gates for the delivery, for a missing-program banner on every preset, and for text contrast.
- Every game's gates file is checked as a list the engine runner can read.

## 0.6.0

- **Starlight Sleigh**: sleighs keep a whole sleigh apart and four fly as two neat rows under the house bar; every
  street opens and closes on a dressed park (lit bushes, lamps, snowmen, children, carollers, a bench and a sled);
  children stand whole in their yards and wave with a smooth arm; the title logo glows warm gold; a frame-time gate
  for four sleighs over the busiest street.
- **Snowpal Scramble**: snowmen stay large on screen even when spread out (a closer widest view, a gentle hold that
  keeps them near each other, edge markers for anyone out of frame); "Time!" and "Snow storm!" on solid ribbons; a
  lighter storm fog with glowing rings; warm cottage windows; a compact how-to card that leaves the yard clear; packed
  snow blocks for the forts and the podium.

## 0.5.0

- **Jingle Pins**: a strike stays rich and colourful (the warm swell that washed the lane out is now a faint gold, with
  a gate that measures it), cream setup and turn cards that match the scoreboard, a turn card that waits for the
  STRIKE! banner, a gold-to-red power arrow that starts past the ball, and an aim view that shows all ten elves.

## 0.4.0

- **Sled Dash**: cartoon kids with big eyes, rosy cheeks, knit hats, scarves and puffy coats; a closer chase camera that
  swells with speed; Christmas on every hill (decorated firs, light and lantern arches, gingerbread houses, candy-cane
  stakes, a cheering crowd); brighter light; presents in tempting lines; a bigger, friendlier HUD; a dressed podium with
  falling confetti; four players in split screen on High within the frame.
- **Starlight Sleigh**: new launcher art and screenshots from its new look: waving kids and carollers in dressed yards,
  an aurora, frost from snow clouds, an open harbour, medals with pictures and a title with sleighs over the town.
- CI gives every push to main its own run, so a later push no longer cancels the run a release waits for.

## 0.3.0

- **Snowpal Scramble**: a camera that follows the snowmen close and low, a snug yard with packed paths, little
  decorated firs as cover, candy canes and lights, and a log cottage under deep snow. Snowmen pat broken walls back up,
  their faces go "oh!" when hit and then grin, the storm greys the sky and brings soft fog, the pond is glossy ice, and
  the results put every snowman on a podium with its award. Name tags and pop-ups never pile up.
- **Starlight Sleigh**: sleighs twice the size on screen, a glowing night with warm windows and lit string lights,
  dressed yards, and computer helpers that leave the houses to the people playing.

## 0.2.0

The fourth game.

- **Starlight Sleigh** (`sleigh`): fly a reindeer sleigh over a snowy town at night and drop presents down chimneys,
  into stockings and onto doorsteps; every house that gets a present lights up. Five neighbourhoods across one night,
  one to four sleighs together (one team score) or friendly, computer helpers that leave a child's houses to the
  child, aim help that curves a near miss in, and nothing that fails: a present on a roof slides to the doorstep.

## 0.1.0

The first three games, each a dual GL + WebGPU cart for one to four players on one screen, computer players filling
empty seats, on cartwheel-engine 0.117.6.

- **Snowpal Scramble** (`snowball`): a snowman snowball fight in a snowy back yard. Tap to throw, hold for a big
  snowball, slide out of the way. Nobody is ever out: a snowman flops apart and rebuilds. Falling stars, catch-up
  gifts, a crown for the leader, a storm in the last seconds and an award for every snowman.
- **Jingle Pins** (`elfbowl`): ten-pin bowling in an elves' toy workshop, with elves for pins and a glass ornament for
  a ball. A short 5-frame game or a full 10, candy-cane bumpers and an easy roll for little ones, stance, power and
  curve for grown-ups, elves that brace, tumble and hop back up, and a star elf to hit each frame.
- **Sled Dash** (`sledrace`): a sledding race down three Christmas hills and a three-hill cup, in split screen. Four
  kinds of sled, ramps and tricks, presents and candy-cane gates for boosts, steering help on by default, nobody
  crashes out, and a podium for every racer.
