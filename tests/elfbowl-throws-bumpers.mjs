#!/usr/bin/env node
// One part of tests/elfbowl-throws.mjs as a gate of its own (bumpers), so no one gate holds a slow lane for long.
//
//   node tests/elfbowl-throws-bumpers.mjs [--gpu gl|webgpu|gl,webgpu]
process.argv.push('--part', 'bumpers');
await import('./elfbowl-throws.mjs');
