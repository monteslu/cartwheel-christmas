# Working in cartwheel-christmas

Christmas games for kids and families, built with [cartwheel-engine](https://github.com/monteslu/cartwheel-engine),
one directory each under `games/`. They build against the prebuilt engine SDKs pinned in `scripts/deps.lock` and
ship as dual GL + WebGPU carts (`.wasc`).

Every game: playful and easy for a young child to pick up, deep enough that a grown-up playing along has fun too;
one shared screen for up to four players; gamepad first, touch second; the keyboard reaches a game as pad 0 through
the host; playable solo (computer players fill empty seats).

## Rules for every game

- Our own names, art, text and characters. No commercial game names anywhere (code, docs, commits, file names, art,
  in-game text).
- Art is made by scripts committed next to their output. Models may be built in Blender (headless, its build scripts
  committed under the game's tools/); game code and the test tools are C and JavaScript.
- Kind to kids: no gore, nothing mean-spirited, no reading needed to play (pictures and the engine's button prompts
  say what to do), short words where there is text.
- No strobe effects (flashes swell and fade) and no screen shake (rumble the pad instead).
- At most four seats.
- Fail fast: never swallow an error. Every check has a control that must fail.
- A newcomer must be able to finish a first round from on-screen cues alone.
- Loading frames stay short: init and every warm-up step hold a frame for a few tens of milliseconds at most (long
  work in parts, one a frame; glyphs and painted textures on a time budget), and renders under the loading screen run
  as a loading phase (`cw_loading_begin`) with a budget a frame. Free nodes in the next update, never inside a loading
  phase: the shader phase that follows it still holds the tree's objects. `node tests/loading-frames.mjs` checks it.

## Adding a game

1. `games/<codename>/CMakeLists.txt` declaring its apps with `cw_add_app`: the game, and `<codename>_auto` (a
   self-playing cart that cart-smoke runs: computer players in every seat).
2. `games/<codename>/src/`, `assets/`, and `programs/<codename>.txt` (three.c program table: run
   `node deps/cartwheel-sdk/linux-x64/tools/programs.mjs <app> --build build/native` under the GPU lock with
   `CW_PROJECT_ROOT` set to this repo, re-run it with `--carts`, rebuild and commit the table and its generated C).
   Give every app of the game the one table with `PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/<codename>.txt`.
3. Append the codename to `games.txt` (the one game list: CI, cart-smoke, the prompt check and the release read it).
4. Tests in `tests/<codename>-*.mjs` / `tests/<codename>-gates.json`, each with a control that must fail; headless
   rules tests in `tests/<codename>-rules.mjs` run in CI.
5. A README section and a `games/<codename>/CREDITS` with every licence.

## Build and test

| Command | Does |
|---|---|
| `scripts/fetch-deps.sh` | fetches the pinned SDKs and the engine source at the same commit (its test tools) into `deps/` |
| `scripts/build.sh [app ...]` | builds `build/native` and `build/cart-wgpu` (the cart that ships); `TARGETS=native` for one tree |
| `scripts/games.sh [targets\|release]` | the game list (`games.txt`), or the ninja targets CI builds |
| `node tests/gate.mjs --gates-file <game>-gates.json [gate ...]` | a game's gates (the engine's gate runner) |
| `node tests/cart-smoke.mjs [game ...]` | a short headless run of each game's cart (what CI runs); a game still on its loading screen runs again with four times the frames |
| `node tests/loading-frames.mjs [game ...]` | no loading frame of any game holds more than 250 ms of the game's own work (the steps aim at tens of ms) (romdev, the engine's profiler), with a control |
| `node tests/show-controls.mjs [game ...]` | Settings, Show controls: Off hides a game's controls reminder and nothing else, the choice saved (romdev), with a control |
| `node tests/cart-version.mjs [game ...]` | every cart's manifest carries this build's version, with a control |
| `node tests/cart-art.mjs` | every release cart carries its launcher art |
| `node tests/no-game-keys.mjs` | no game binds or names a key |
| `node deps/cartwheel-engine/tools/check-prompts.mjs games/<game>` | the prompt check below (CI runs it for every game) |

Anything that uses the GPU goes through the engine's GPU lock, headless:
`node deps/cartwheel-engine/tools/with-gpu-suite.mjs <name> <command>`. Split long suites into short lock holds.
Verify a game through the romdev MCP server on 127.0.0.1:7331 (loadMedia the cart, step frames with an input
schedule, screenshot) on GL and on WebGPU, and look at the pictures. `tests/lib/romdev.mjs` calls it from a script.

In a worktree run `scripts/fetch-deps.sh` (deps are per worktree; never a symlinked deps/). Delete extra builds and
frames as you go: the disk is shared and nearly full.

## Launcher art and the README screenshot

Every release game (games.txt without `dev`) ships launcher art, checked by `node tests/cart-art.mjs`:
`games/<game>/art/` with `icon.png`, `cover.jpg` (box art with the name across the top: `scripts/cover-name.sh`),
`background.jpg`, `logo.png`, `title.jpg` and 3 to 6 screenshots, named by `art/art.json` with a label each;
`cw_add_app` takes `ART ${CMAKE_CURRENT_SOURCE_DIR}/art`, a DESCRIPTION of 300 characters or less and an AUTHOR.
All of it is made by a committed script (`games/<game>/tools/make-art.sh`) from frames captured through romdev:
covers and icons are staged renders of the game's own models, never generated art; screenshots are whole frames as a
player sees them. `docs/screenshots/<game>.jpg` (1600x900) goes in the game's README section.

## CI and releases

`.github/workflows/ci.yml` (push to main, pull requests) builds every game in `games.txt` as a cart, runs the prompt
check, no-game-keys, each game's rules tests, cart-art, cart-version and cart-smoke. `.github/workflows/release.yml`
(a `v*` tag) waits for the commit's green run on main, builds the release carts and attaches them to the tag's
GitHub release with the version's `CHANGELOG.md` section as notes. CHANGELOG.md holds releases only.

## Showing controls

Prompts use the engine's button prompts (`cartwheel/prompt.h`): text names the
action, and the engine draws the glyph for the device each player holds. A pad
gets a diamond of four dots with the button to press solid, a touch screen the
on-screen control.

### The keyboard

Every wasmcart host (the play site, wasmcart-native, the libretro core, romdev's
playtest) maps the keyboard to pad 0 with one common keymap, the same for every
cart. So games read the controller only:

- Bind no keys: no `key:` in a binding string or a project.cwproj input map, no
  raw keyboard reads (`cw_input_raw()->keys`, `CW_EVENT_KEY`). Every action
  has a pad binding; mouse and touch bindings stay.
- Name no keys: no "Space", "Enter", "Esc", "Tab", "WASD", "arrow keys", key
  letters or `{key:...}` markup in any prompt, tip, help or rules text, and no
  branch on `CW_PROMPT_KEYBOARD` with keyboard-only lines.
- A keyboard player reads the pad's glyphs: a seat the engine sees on the keyboard or
  the mouse is drawn as the pad: force its prompt device to the pad each frame
  (`cw_prompt_force_device`, as cartwheel-boardgames `bk_prompt_pad()` does).
- `node tests/no-game-keys.mjs` checks the first two (CI runs it), with a control
  that must fail.

- Never write a button's name or colour in text or art: `{jump}: hop a gap`, not
  a letter or "the green button". Different pads put different letters and
  colours on the same button, and a phone has none. The word "Start"
  is the one exception.
- Text says what the button does; the glyph says which one. Draw text that holds
  prompts with `cw_prompt_text` (markup: `{action}`, `{left|right}` for a pair,
  `{pad:west}` for one physical input), and single glyphs with
  `cw_prompt_action` or `cw_prompt_binding`.
- Colours belong to the game. A green lane is fine; telling the player to press
  green is not.
- When a design is about position (lanes, answer slots), lay it out where the
  buttons sit: west, south, east left to right, or a diamond.
- Confirm is south and back is east on every pad.
- Do not track the last device yourself: ask `cw_prompt_device_of`.
- Pass the seat to a prompt that one player reads (a split-screen HUD, a ready
  slot) and `-1` to one every seat reads (a title, an instructions card).
- Every pad has four face buttons, a d-pad, two shoulders, Start and Back.
  Sticks and analog triggers are not always there: anything a game needs must
  also have a binding on a button or the d-pad.
- A line of controls shown during play (move, turn, drop) is drawn only while `cw_shell_prompts_shown()` says so, and
  the game sets `cw_shell_desc.prompts_setting` (Settings, Show controls). A prompt that asks for something now (over a
  bench, on a note, "let go to roll") stays whatever it says; a game with only such prompts has no row.

`check-prompts.mjs` fails on the usual slips in string literals ("A: jump",
"(B)", "press X", "LB / RB", "RT: gas"). It cannot see letters drawn in art or in
code, so review those by hand; keyboard hints such as "W / S: gas" have no place
at all (the keyboard is pad 0). A line that really means it carries `prompt-ok: <reason>` on it
or on the line above.
