/**
 *    Name:         extension.js
 *    Description:  Janus's VS Code extension (#45): hover on a macro of Janus's headers (a register, VDP2(TVMD))
 *                  shows the comment its header gives it (docs.js). The Janus is the project's janus.root setting,
 *                  which janus new writes in .vscode/settings.json; the headers are read on the first hover and
 *                  again when the setting changes.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

'use strict';

const vscode = require('vscode');
const docs = require('./docs');

let cached = null;	// {root, index}

function index() {
	const root = vscode.workspace.getConfiguration('janus').get('root');
	if (!root) return null;
	if (!cached || cached.root !== root) cached = { root, index: docs.indexHeaders(docs.includeDir(root)) };
	return cached.index;
}

function activate(context) {
	const provider = {
		provideHover(document, position) {
			const range = document.getWordRangeAtPosition(position, /[A-Za-z_][A-Za-z0-9_]*/);
			if (!range) return null;
			const idx = index();
			const entry = idx && idx[document.getText(range)];
			if (!entry) return null;
			const md = new vscode.MarkdownString();
			md.appendText(entry.text);
			return new vscode.Hover(md, range);
		},
	};
	context.subscriptions.push(vscode.languages.registerHoverProvider(['c', 'cpp'], provider));
	context.subscriptions.push(vscode.workspace.onDidChangeConfiguration((e) => {
		if (e.affectsConfiguration('janus.root')) cached = null;
	}));
}

function deactivate() {}

module.exports = { activate, deactivate };
