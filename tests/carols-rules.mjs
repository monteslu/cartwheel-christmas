// Lantern Choir's rules headless (games/carols/tools/rules_test.c over src/sim.c): every carol on both charts, a singer
// on every note's time (all Great, three stars and the door at every house), an idle person (no stars, no door), late,
// early, very late and wrong-button singers, holds let go halfway, the computer alone at every level, the charts' shape
// and determinism. The control (--control: the "perfect" singer 250 ms late) must fail.
//
//   node tests/carols-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['carols_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/carols/carols_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 600000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
if (r.status !== 0 || !/^ok: 0 failure/m.test(out)) fail(`carols rules (exit ${r.status ?? r.signal})\n${out}`);
const c = spawnSync(exe, ['--control'], { encoding: 'utf8', timeout: 600000 });
const cout = `${c.stdout || ''}${c.stderr || ''}`;
const caught = (cout.match(/^FAIL /gm) || []).length;
if (c.status === 0 || caught < 10) fail(`carols rules control: a singer 250 ms late passed (exit ${c.status}, ${caught} failures)\n${cout.slice(-2000)}`);
console.log(`ok   carols rules (control caught: ${caught} failures with the singer 250 ms late)`);
