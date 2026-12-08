// snowball's rules headless (games/snowball/tools/snowball_test.c): determinism, scoring, a throw with nobody ahead going to the nearest snowman, whole rounds of computer
// snowmen at every level (each ends; nobody is out past the two-second rebuild, outside the yard or inside a wall;
// every player gets an award), walls packed back up by walking into them, aim help that helps, hard beating easy, no ganging up on a person, gifts coming up near
// whoever trails; each family with a control that must fail.
//
//   node tests/snowball-rules.mjs [rounds-per-level]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['snowball_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/snowball/snowball_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [process.argv[2] || '6'], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
process.stdout.write(out);
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`snowball rules (exit ${r.status ?? r.signal})`);
if (controls < 9) fail(`snowball rules: ${controls} controls caught, expected 9`);
console.log(`ok   snowball rules (${controls} controls caught)`);
