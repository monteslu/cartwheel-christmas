// sledrace's rules headless (games/sledrace/tools/sim_test.c): the three hills (lengths, a falling course, features on
// the lane, the land agreeing with the course), whole computer races on every hill at every level, an idle person
// finishing, a stick held hard over still finishing, the catch-up helping whoever is behind and never braking the
// leader, presents, tricks that never crash out, determinism; each part with a control that must fail.
//
//   node tests/sledrace-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['sledrace_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/sledrace/sledrace_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`sledrace rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 4) fail(`sledrace rules: ${controls} controls caught, expected 4 or more\n${out}`);
console.log(`ok   sledrace rules (${controls} controls caught)`);
