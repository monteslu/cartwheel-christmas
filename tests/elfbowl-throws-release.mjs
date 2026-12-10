#!/usr/bin/env node
// One part of tests/elfbowl-throws.mjs as a gate of its own (full,power), so no one gate holds a slow lane for long.
//
//   node tests/elfbowl-throws-release.mjs [--gpu gl|webgpu|gl,webgpu]
process.argv.push('--part', 'full,power');
await import('./elfbowl-throws.mjs');
