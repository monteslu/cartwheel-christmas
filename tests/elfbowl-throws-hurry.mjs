#!/usr/bin/env node
// One part of tests/elfbowl-throws.mjs as a gate of its own (hurry), so no one gate holds a slow lane for long.
//
//   node tests/elfbowl-throws-hurry.mjs [--gpu gl|webgpu|gl,webgpu]
process.argv.push('--part', 'hurry');
await import('./elfbowl-throws.mjs');
