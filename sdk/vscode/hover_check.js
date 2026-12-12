/**
 *    Name:         hover_check.js
 *    Description:  What the extension's hover shows for each name, without VS Code (#45): node hover_check.js
 *                  <Janus root> <name>... prints {name: text or null} as JSON. sdk/tests/vscode_template.py runs it.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

'use strict';

const docs = require('./docs');

const [root, ...names] = process.argv.slice(2);
if (!root || !names.length) {
	process.stderr.write('usage: node hover_check.js <Janus root> <name>...\n');
	process.exit(2);
}
const index = docs.indexHeaders(docs.includeDir(root));
const out = {};
for (const n of names) out[n] = index[n] ? index[n].text : null;
process.stdout.write(JSON.stringify(out, null, 1) + '\n');
