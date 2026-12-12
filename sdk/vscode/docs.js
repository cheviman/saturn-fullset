/**
 *    Name:         docs.js
 *    Description:  The documentation Janus's headers give their macros, by name (#45): the /// block right above each
 *                  #define, as the headers' comments name the manual, page and table. clangd shows a declaration's
 *                  comment on hover but never a macro's (measured with clangd 23.1: a macro's hover is its
 *                  definition and expansion only), and every register of the hardware is a macro, so the extension's
 *                  hover reads them here. No VS Code in this file, so a test runs it with node alone.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

'use strict';

const fs = require('fs');
const path = require('path');

// A doc line and a #define: the headers' own style (vdp2/map.h).
const DOC_LINE = /^\s*\/\/\/\s?(.*)$/;
const DEFINE = /^\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)\b/;

/** Every .h under dir, recursively, in a stable order. */
function headers(dir, out = []) {
	let entries;
	try {
		entries = fs.readdirSync(dir, { withFileTypes: true });
	} catch (e) {
		return out;
	}
	entries.sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
	for (const e of entries) {
		const p = path.join(dir, e.name);
		if (e.isDirectory()) headers(p, out);
		else if (e.isFile() && e.name.endsWith('.h')) out.push(p);
	}
	return out;
}

/** The text of a /// block: @brief and @details dropped as words, @see and @{ @} lines left out (they point at other
    names, which the hover doesn't link). */
function docText(lines) {
	const kept = [];
	for (const l of lines) {
		if (/^@(see|addtogroup|defgroup|ingroup|\{|\})/.test(l.trim())) continue;
		kept.push(l.replace(/^@(brief|details)\s+/, ''));
	}
	return kept.join('\n').trim();
}

/** {name: {text, file, line}} for every #define with a /// block right above it, in the .h files under includeDir.
    The first header that documents a name keeps it. */
function indexHeaders(includeDir) {
	const index = {};
	for (const file of headers(includeDir)) {
		let lines;
		try {
			lines = fs.readFileSync(file, 'utf8').split(/\r?\n/);
		} catch (e) {
			continue;
		}
		let block = [];
		for (let i = 0; i < lines.length; i++) {
			const doc = DOC_LINE.exec(lines[i]);
			if (doc) {
				block.push(doc[1]);
				continue;
			}
			const def = DEFINE.exec(lines[i]);
			if (def && block.length && !(def[1] in index)) {
				const text = docText(block);
				if (text) index[def[1]] = { text, file, line: i + 1 };
			}
			block = [];
		}
	}
	return index;
}

/** Where a Janus install keeps the headers a project compiles with: <root>/sh2eb-elf/include (sdk/CMakeLists.txt's
    install). */
function includeDir(root) {
	return path.join(root, 'sh2eb-elf', 'include');
}

module.exports = { indexHeaders, includeDir, docText };
