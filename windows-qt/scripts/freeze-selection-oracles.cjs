// Test-only reference from the unchanged original color/alpha selection model.
const fs = require('node:fs');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const crypto = require('node:crypto');
(async () => {
  const original = path.resolve('E:/Compositor/windows/src/selection-model.mjs');
  const destination = path.resolve(__dirname, '../tests/fixtures/selection-oracles.json');
  if (fs.existsSync(destination)) throw new Error('Frozen selection oracle already exists');
  const { colorSelection, combineSelection } = await import(pathToFileURL(original));
  const width = 29, height = 23, pixels = new Uint8ClampedArray(width * height * 4);
  for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
    const i = (y * width + x) * 4, k = (Math.floor(x / 4) + Math.floor(y / 5)) % 4;
    pixels.set([k * 63 + (x % 3), k * 60 + (y % 3), 255 - k * 50, k === 0 ? 0 : k * 85], i);
  }
  const cases = [];
  for (const contiguous of [false, true]) for (const tolerance of [0, 2, 32, 128, 255]) {
    for (const seeds of [[{ x: 5, y: 6 }], [{ x: -3, y: 1 }, { x: 16.5, y: 18.4 }, { x: 90, y: 90 }]]) {
      cases.push({ contiguous, tolerance, seeds, output: Buffer.from(colorSelection(pixels, width, height, seeds, tolerance, contiguous)).toString('base64') });
    }
  }
  const a = Uint8Array.from({ length: 64 }, (_, i) => (i * 71) % 256);
  const b = Uint8Array.from({ length: 64 }, (_, i) => (i * 39 + 13) % 256);
  const combinations = ['replace', 'add', 'subtract', 'intersect'].map(mode => ({ mode, a: Buffer.from(a).toString('base64'), b: Buffer.from(b).toString('base64'), output: Buffer.from(combineSelection(a, b, mode)).toString('base64') }));
  fs.writeFileSync(destination, JSON.stringify({ source: original, sourceSHA256: crypto.createHash('sha256').update(fs.readFileSync(original)).digest('hex'), width, height, input: Buffer.from(pixels).toString('base64'), cases, combinations }, null, 2));
  console.log(destination, cases.length, combinations.length);
})().catch(error => { console.error(error); process.exitCode = 1; });
