// gingerbread's rules headless (games/gingerbread/tools/sim_test.c): the physics of a house (a straight house stands, a
// crooked roof slides off, icing holds a tower the mixer shakes down), the judges, the piece order, determinism, whole
// rounds of computer elves on every level in both modes, their houses square, idle people; each part with a control
// that must fail.
//
//   node tests/gingerbread-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['gingerbread_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/gingerbread/gingerbread_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`gingerbread rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 5) fail(`gingerbread rules: ${controls} controls caught, expected 5 or more\n${out}`);
console.log(`ok   gingerbread rules (${controls} controls caught)`);
