#!/usr/bin/env node
// One romdev tool call on a named session (the MCP server's HTTP tool route), for looking at and playing Twinkle Tree by
// hand from a shell: the session keeps its host between calls, so a person or an agent can load, play ranges and take
// screenshots step by step while the server's live view shows it.
//
//   node games/ornaments/tools/rd.mjs <session> <tool> '<json args>'
import { call } from '../../../tests/lib/romdev.mjs';

const [session, tool, json] = process.argv.slice(2);
if (!session || !tool) { console.error("usage: rd.mjs <session> <tool> '<json args>'"); process.exit(2); }
const out = await call(tool, json ? JSON.parse(json) : {}, session);
console.log(typeof out === 'string' ? out : JSON.stringify(out, null, 1).slice(0, +(process.env.RD_MAX || 6000)));
