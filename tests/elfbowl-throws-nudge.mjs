#!/usr/bin/env node
// One part of tests/elfbowl-throws.mjs as a gate of its own (nudge), so no one gate holds a slow lane for long.
//
//   node tests/elfbowl-throws-nudge.mjs [--gpu gl|webgpu|gl,webgpu]
process.argv.push('--part', 'nudge');
await import('./elfbowl-throws.mjs');
