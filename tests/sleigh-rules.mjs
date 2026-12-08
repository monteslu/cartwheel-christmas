// Starlight Sleigh's rules headless (games/sleigh/tests/test_rules.c over src/sim.c): every street at 1 to 4 CPU seats
// ends with most houses lit, hand-placed drops land where they must (chimney, roof to doorstep, the street, a stocking),
// the aim helper, bumps that only wobble, determinism, stars and medals; each part with a control that must fail.
//
//   node tests/sleigh-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['sleigh_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/sleigh/sleigh_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 600000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`sleigh rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 4) fail(`sleigh rules: ${controls} controls caught, expected 4 or more\n${out}`);
console.log(out.split('\n').filter((l) => /^street|^ok|^CONTROL/.test(l)).join('\n'));
console.log(`ok   sleigh rules (${controls} controls caught)`);
