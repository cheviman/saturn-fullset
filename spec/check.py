#!/usr/bin/env python3
#	Name:         check.py
#	Description:  Checks spec/ (#22): interface.json is well formed, every macro has its sentence, and every
#	              function has its section in its module's file, measured or marked //?
#	Version:      0.2.0
#	Created:      28-11-2026
#	Modified:     30-11-2026
#	Author:       Sebastian Toyos
#
# It reads only spec/, so the implementation side (#18) can run it too. Exit 1 when something is missing;
# what is marked //? is counted and listed, not an error: it is open, and said so.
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


def sections(text):
	"""The sections of a module file, name -> body."""
	marks = list(HEADING.finditer(text))
	out = {}
	for i, m in enumerate(marks):
		end = marks[i + 1].start() if i + 1 < len(marks) else len(text)
		nxt = re.search(r'^## ', text[m.end():end], re.M)
		out[m.group(1)] = text[m.end():m.end() + nxt.start()] if nxt else text[m.end():end]
	return out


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
					open_items.append(f'{mod}.md {n}: measured, with open questions')
			elif '//?' in body:
				open_items.append(f'{mod}.md {n}: not measured yet')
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
			open_items.append(f'{mod}.md {n} (variable): with open questions')
	total = len(spec['functions'])
	print(f'functions: {total}, measured {measured}, open {total - measured}; '
		f'types {len(spec["types"])}, constants {len(spec["constants"])}, macros {len(spec["macros"])}, '
		f'variables {len(spec["variables"])}')
	for o in open_items:
		print('open:', o)
	for e in errors:
		print('ERROR:', e)
	return 1 if errors else 0


if __name__ == '__main__':
	sys.exit(main())
