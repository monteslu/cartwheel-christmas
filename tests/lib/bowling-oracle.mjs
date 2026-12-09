// Ten-pin scoring written from the rules of the game, not from elfbowl's code: the reference tests/elfbowl-rules.mjs
// checks against canonical games before it judges anything, and tests/elfbowl-card.mjs holds the drawn score card to.
//
//   oracle(rolls, nf) -> { total, frames[10] (-1 until known), marks[10][3] ("X", "/", "-", digits, ""), balls[] }
export function oracle(rolls, nf = 10) {
  const frames = Array(10).fill(-1);
  const marks = Array.from({ length: 10 }, () => ['', '', '']);
  const balls = []; // balls bowled in each frame
  let total = 0, i = 0;
  const m = (v) => (v === 10 ? 'X' : v === 0 ? '-' : String(v));
  for (let f = 0; f < nf && i < rolls.length; f++) {
    const a = rolls[i], b = rolls[i + 1], c = rolls[i + 2];
    if (f < nf - 1) {
      if (a === 10) {
        marks[f][0] = 'X';
        total += 10 + (b ?? 0) + (c ?? 0);
        if (b !== undefined && c !== undefined) frames[f] = total;
        i += 1; balls.push(1);
      } else {
        marks[f][0] = m(a);
        if (b === undefined) { balls.push(1); break; }
        if (a + b === 10) {
          marks[f][1] = '/';
          total += 10 + (c ?? 0);
          if (c !== undefined) frames[f] = total;
        } else {
          marks[f][1] = m(b);
          total += a + b;
          frames[f] = total;
        }
        i += 2; balls.push(2);
      }
    } else {
      marks[f][0] = m(a);
      if (b !== undefined) marks[f][1] = a !== 10 && a + b === 10 ? '/' : m(b);
      if (c !== undefined) marks[f][2] = a === 10 && b !== 10 && b + c === 10 ? '/' : m(c);
      const needs = a === 10 || (b !== undefined && a + b === 10) ? 3 : 2;
      const have = [a, b, c].filter((v) => v !== undefined).length;
      balls.push(Math.min(have, needs));
      if (a !== 10 && b === undefined) break;
      total += a + (b ?? 0) + (c ?? 0);
      if (have >= needs) frames[f] = total;
      i += 3;
    }
  }
  return { total, frames, marks, balls };
}

