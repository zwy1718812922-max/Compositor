// Structural verification only. Press-specific certification stays with the printer.
const fs = require('node:fs');
const path = require('node:path');
const { validatePdfX } = require('pdfnative');

for (const name of ['print.pdf', 'boards.pdf']) {
    const pdf = fs.readFileSync(path.join(process.argv[2], name));
    const result = validatePdfX(new Uint8Array(pdf));
    console.log(name, JSON.stringify(result));
    if (!result.valid || result.errors.length) process.exitCode = 1;
}
