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


## License

MIT, see [LICENSE](LICENSE). Each game's `CREDITS` lists the licences of its assets.
