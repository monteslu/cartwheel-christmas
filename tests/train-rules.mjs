// train's rules headless (games/train/tools/sim_test.c): the six maps (a route through every station within the
// supply), the track geometry, building and taking back, switches, crates, the train stopping at the end of the track
// and going on, whole rounds played by computer kids on every stop, an idle person with gentle helpers, determinism, the
// newcomer who reads only the gold tile; each part with a control that must fail.
//
//   node tests/train-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['train_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/train/train_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`train rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 3) fail(`train rules: ${controls} controls caught, expected 3 or more\n${out}`);
console.log(`ok   train rules (${controls} controls caught)`);
