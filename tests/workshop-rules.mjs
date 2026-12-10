// workshop's rules headless (games/workshop/tools/workshop_test.c): the three nights' layouts (every station reachable),
// a toy's whole road (belt, hammer, paint, wrap, sleigh), belts that turn round, chutes that jam until banged loose,
// the paint shop that moves, whole nights of computer elves at every level and team size ending with stars,
// computer elves that spread out (seldom three in a bunch), teamwork, determinism; each part with a control that must
// fail.
//
//   node tests/workshop-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['workshop_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/workshop/workshop_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`workshop rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 5) fail(`workshop rules: ${controls} controls caught, expected 5 or more\n${out}`);
console.log(`ok   workshop rules (${controls} controls caught)`);
