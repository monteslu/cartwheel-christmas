// Twinkle Tree's rules headless (games/ornaments/tools/rules_test.c): the hooks, drops and gravity, lines across
// and down, the snowflake, chains and their lights, the full tree letting its bottom branch go, whole nights of
// computer kids at every level on two and four trees, an idle person, a newcomer who follows the glowing hint, and
// determinism; each part with a control that must fail.
//
//   node tests/ornaments-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['ornaments_rules_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/ornaments/ornaments_rules_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`ornaments rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 5) fail(`ornaments rules: ${controls} controls caught, expected 5 or more\n${out}`);
console.log(`ok   ornaments rules (${controls} controls caught)`);
