#!/usr/bin/env python3
#	Name:         check.py
#	Description:  Checks spec/ (#22): interface.json is well formed, every macro has its sentence, and every
#	              function has its section in its module's file, measured or marked //?
#	Version:      0.3.0
#	Created:      28-11-2026
#	Modified:     06-12-2026
#	Author:       Sebastian Toyos
#
# It reads only spec/, so the implementation side (#18) can run it too. Exit 1 when something is missing;
# what is marked //? is counted and listed, not an error: it is open, and said so.
# The open sections are counted in three kinds (06-12-2026, Sebas chose this over keeping one count): a section with a
# question the native can still answer is "open"; one whose only questions are the console's is "console only" (they
# wait for a console probe or the cable, #1/#2); one whose only questions are the sweep's edge, which no measurement
# closes, is "generic". So the first count shows what the native can still answer.
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SECTIONS = ('headers', 'functions', 'types', 'constants', 'macros', 'variables')
# A function's section: "## `name`", up to the next "## " heading.
# A record: "Measured:" or, with the issue that took it, "Measured (#250):".
MEASURED = re.compile(r'Measured(?: [(]#[0-9]+[)])?:')
HEADING = re.compile(r'^## `(\w+)`\s*$', re.M)
# A //? line, and the sentences in it that only ask for the console (taken off the line before it is judged).
OPEN_LINE = re.compile(r'^//\?(.*)$', re.M)
CONSOLE = re.compile(r'(?:Not measured: on the console|Nothing (?:else )?on the console|Nor the console)\.(?=\s|$)')
# The sentence that marks the edge of a sweep, the same in every section that has one: no measurement closes it, since
# past any sweep there are more values. Only this one: a section that says what its calls left unseparated, or when in
# the frame a value is written, asks something the native can answer, so it stays open.
GENERIC = (
	re.compile(r'^Not measured: values outside the sweep, and arguments swept together\.$'),
)
KINDS = ('open', 'console only', 'generic')


def sections(text):
	"""The sections of a module file, name -> body."""
	marks = list(HEADING.finditer(text))
	out = {}
	for i, m in enumerate(marks):
		end = marks[i + 1].start() if i + 1 < len(marks) else len(text)
		nxt = re.search(r'^## ', text[m.end():end], re.M)
		out[m.group(1)] = text[m.end():m.end() + nxt.start()] if nxt else text[m.end():end]
	return out


def kind(body):
	"""What a section's //? lines still ask: 'open' (something the native can answer), 'console only', or 'generic'."""
	console = generic = False
	for m in OPEN_LINE.finditer(body):
		line = m.group(1).strip()
		rest = CONSOLE.sub('', line).strip()
		if rest != line:
			console = True
		if not rest:
			continue
		if any(g.match(rest) for g in GENERIC):
			generic = True
			continue
		return 'open'
	return 'console only' if console else 'generic' if generic else 'open'


def main():
	errors, open_items = [], []
	spec = json.loads((HERE / 'sgl' / 'interface.json').read_text(encoding='utf-8'))
	for s in SECTIONS:
		if not isinstance(spec.get(s), dict):
			errors.append(f'interface.json: "{s}" is missing or not an object')
	if errors:
		print('\n'.join(errors))
		return 1
	for n, f in spec['functions'].items():
		for k in ('header', 'module', 'returns', 'params'):
			if k not in f:
				errors.append(f'function {n}: no "{k}"')
	for n, m in spec['macros'].items():
		if not isinstance(m.get('behavior'), str) or not m['behavior'].strip():
			errors.append(f'macro {n}: no behavior sentence')
	for n, t in spec['types'].items():
		body = t['is'] if t.get('kind') == 'typedef' else t
		if isinstance(body, dict) and body.get('kind') == 'struct':
			last = -1
			for mem in body['members']:
				if 'offset' in mem and mem['offset'] < last:
					errors.append(f'type {n}: member {mem["name"]} goes back to offset {mem["offset"]}')
				last = mem.get('offset', last)
	modules = {}
	for n, f in spec['functions'].items():
		modules.setdefault(f['module'], []).append(n)
	measured = 0
	for mod, names in sorted(modules.items()):
		path = HERE / 'sgl' / f'{mod}.md'
		secs = sections(path.read_text(encoding='utf-8')) if path.exists() else {}
		for n in sorted(names):
			body = secs.get(n)
			if body is None:
				errors.append(f'{mod}.md: no section for {n}')
			elif MEASURED.search(body):
				measured += 1
				if '//?' in body:
					open_items.append((kind(body), f'{mod}.md {n}: measured, with open questions'))
			elif '//?' in body:
				open_items.append((kind(body), f'{mod}.md {n}: not measured yet'))
			else:
				errors.append(f'{mod}.md {n}: neither measured nor marked //?')
	# #257: a variable whose behavior is in a module (the ones SaturnRingLib declares itself) has its section there
	for n, v in spec['variables'].items():
		if v.get('defined_by') not in ('library', 'program'):
			errors.append(f'variable {n}: defined_by is neither library nor program')
		mod = v.get('module')
		if mod is None:
			continue
		path = HERE / 'sgl' / f'{mod}.md'
		body = sections(path.read_text(encoding='utf-8')).get(n) if path.exists() else None
		if body is None or not body.strip():
			errors.append(f'{mod}.md: no section for variable {n}')
		elif '//?' in body:
			open_items.append((kind(body), f'{mod}.md {n} (variable): with open questions'))
	total = len(spec['functions'])
	print(f'functions: {total}, measured {measured}, open {total - measured}; '
		f'types {len(spec["types"])}, constants {len(spec["constants"])}, macros {len(spec["macros"])}, '
		f'variables {len(spec["variables"])}')
	counts = {k: sum(1 for c, _ in open_items if c == k) for k in KINDS}
	print(f'sections with //?: {len(open_items)}: ' + ', '.join(f'{k} {counts[k]}' for k in KINDS))
	for k in KINDS:
		for c, o in open_items:
			if c == k:
				print(f'{k}:', o)
	for e in errors:
		print('ERROR:', e)
	return 1 if errors else 0


if __name__ == '__main__':
	sys.exit(main())
