"""
Name:         make_ip.py
Description:  Control test proving that saturn_make_ip.cmake fills Janus's ip.sx exactly as
              libyaul's own make-ip fills libyaul's, and that it checks and pads the product ID
              (#167), which libyaul's ip.sx fixes. Runs on Windows, Linux and macOS.
Version:      0.2.0
Created:      17-11-2026
Modified:     23-11-2026
Author:       Sebastian Toyos

The reference stays the original: libyaul's make-ip and ip.sx from the libyaul submodule, so a slip in
Janus's copy (sdk/rebrand.py) shows up here instead of agreeing with itself.

Usage: python make_ip.py [libyaul-dir] [janus-dir]   (defaults: sdk/libyaul and sdk/janus)
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

# libyaul's ip.sx fixes the product ID (its line '.ascii "T-99901G  "'); Janus's takes it from
# saturn_add_disc (#167), so the cases compared with libyaul give saturn_make_ip.cmake the same one.
LIBYAUL_PRODUCT_ID = 'T-99901G'


def extract_awk_program(make_ip_path):
	"""Extract the awk program text from the make-ip shell script."""
	with open(make_ip_path, 'r', encoding='utf-8') as f:
		content = f.read()

	# The awk program is between "(awk '" and the closing "' \\"
	# Pattern: (awk ' ... ' \
	# Find the start: (awk '
	start_marker = "(awk '"
	start = content.find(start_marker)
	if start == -1:
		raise ValueError("Could not find awk program start marker in make-ip")

	start += len(start_marker)

	# Find the end: ' \
	# The closing is a single quote followed by a space and backslash
	# We need to find the matching closing quote that is followed by \
	end_marker = "' \\"
	end = content.find(end_marker, start)
	if end == -1:
		raise ValueError("Could not find awk program end marker in make-ip")

	awk_program = content[start:end]
	return awk_program


def escape_for_awk_string(value):
	"""Escape a value for use inside an awk string literal."""
	# Escape backslashes and double quotes
	value = value.replace('\\', '\\\\')
	value = value.replace('"', '\\"')
	return value


def substitute_awk_values(awk_program, values):
	"""
	Substitute shell variable patterns '"${IP_NAME}"' in the awk program
	with the actual values, escaped for awk string literals.
	"""
	result = awk_program
	for name, value in values.items():
		# The pattern in the shell script is: "'"${IP_NAME}"'"
		# Which appears as: '"${IP_NAME}"'
		# The quotes around it are the shell's (close the single-quoted awk program, splice the
		# variable, reopen it): they are not part of the awk text, so they go with the pattern.
		pattern = '\'"${' + name + '}"\''
		if pattern in result:
			escaped = escape_for_awk_string(value)
			result = result.replace(pattern, escaped)
		else:
			# Check if there's any remaining shell variable that we didn't handle
			pass

	# Check for any remaining '"${...}"' patterns
	remaining = re.findall(r'"\$\{([^}]+)\}"', result)
	if remaining:
		raise ValueError(f"Unresolved shell variables in awk program: {remaining}")

	return result


def to_wsl_path(path):
	"""Convert a Windows path to a WSL /mnt/... path."""
	path = os.path.abspath(path)
	# Check if it's a Windows path with a drive letter
	match = re.match(r'^([A-Za-z]):[\\/](.*)', path)
	if match:
		drive = match.group(1).lower()
		rest = match.group(2).replace('\\', '/')
		return f"/mnt/{drive}/{rest}"
	# If it's already a Unix-style path, return as is
	return path


def run_gawk(awk_program, ip_sx_path, output_path):
	"""Run the awk program with gawk, on the current platform."""
	# Write the awk program to a temporary file
	awk_file = tempfile.NamedTemporaryFile(mode='w', suffix='.awk', delete=False, encoding='utf-8')
	try:
		awk_file.write(awk_program)
		awk_file.close()
		awk_file_path = awk_file.name

		if sys.platform == 'win32':
			# Windows: run through WSL with /mnt/... paths
			ip_sx_wsl = to_wsl_path(ip_sx_path)
			awk_file_wsl = to_wsl_path(awk_file_path)

			cmd = [
				'wsl.exe', '-d', 'Ubuntu', '--',
				'gawk', '-f', awk_file_wsl, ip_sx_wsl
			]

			result = subprocess.run(cmd, capture_output=True, text=True)
			if result.returncode != 0:
				raise subprocess.CalledProcessError(result.returncode, cmd, result.stdout, result.stderr)
		else:
			# Linux and macOS: run gawk directly with native paths
			if shutil.which('gawk') is None:
				raise RuntimeError("make_ip.py needs gawk: the reference is libyaul's awk program")
			cmd = [
				'gawk', '-f', awk_file_path, ip_sx_path
			]

			result = subprocess.run(cmd, capture_output=True, text=True)
			if result.returncode != 0:
				raise subprocess.CalledProcessError(result.returncode, cmd, result.stdout, result.stderr)

		with open(output_path, 'w', encoding='utf-8') as f:
			f.write(result.stdout)
	finally:
		os.unlink(awk_file_path)


def get_cmake_executable():
	"""Get the cmake executable, allowing override via CMAKE environment variable."""
	return os.environ.get('CMAKE', 'cmake')


def run_cmake_make_ip(ip_sx_in, ip_sx_out, first_read_binary, values):
	"""Run our saturn_make_ip.cmake."""
	# Find the cmake file relative to this script
	script_dir = os.path.dirname(os.path.abspath(__file__))
	cmake_file = os.path.join(script_dir, '..', 'cmake', 'saturn_make_ip.cmake')
	cmake_file = os.path.normpath(cmake_file)

	cmake_exe = get_cmake_executable()
	cmd = [cmake_exe]
	cmd.append(f'-DIP_SX_IN={ip_sx_in}')
	cmd.append(f'-DIP_SX_OUT={ip_sx_out}')
	cmd.append(f'-DFIRST_READ_BINARY={first_read_binary}')
	cmd.append(f'-DIP_PRODUCT_ID={values.get("IP_PRODUCT_ID", LIBYAUL_PRODUCT_ID)}')
	cmd.append(f'-DIP_VERSION={values["IP_VERSION"]}')
	cmd.append(f'-DIP_RELEASE_DATE={values["IP_RELEASE_DATE"]}')
	cmd.append(f'-DIP_AREAS={values["IP_AREAS"]}')
	cmd.append(f'-DIP_PERIPHERALS={values["IP_PERIPHERALS"]}')
	cmd.append(f'-DIP_TITLE={values["IP_TITLE"]}')
	cmd.append(f'-DIP_MASTER_STACK_ADDR={values["IP_MASTER_STACK_ADDR"]}')
	cmd.append(f'-DIP_SLAVE_STACK_ADDR={values["IP_SLAVE_STACK_ADDR"]}')
	cmd.append(f'-DIP_1ST_READ_ADDR={values["IP_1ST_READ_ADDR"]}')
	cmd.append(f'-DIP_1ST_READ_SIZE={values["IP_1ST_READ_SIZE"]}')
	cmd.extend(['-P', cmake_file])

	result = subprocess.run(cmd, capture_output=True, text=True)
	if result.returncode != 0:
		raise subprocess.CalledProcessError(result.returncode, cmd, result.stdout, result.stderr)


def strip_assembler_comments_and_whitespace(text):
	"""
	Remove assembler comments (from ! outside a string to end of line) and
	trailing whitespace, then drop empty lines.
	"""
	lines = text.split('\n')
	cleaned = []
	for line in lines:
		# Remove comment: find ! that is not inside a double-quoted string
		in_string = False
		escaped = False
		cut_pos = -1
		for i, ch in enumerate(line):
			if escaped:
				escaped = False
				continue
			if ch == '\\' and in_string:
				escaped = True
				continue
			if ch == '"':
				in_string = not in_string
				continue
			if ch == '!' and not in_string:
				cut_pos = i
				break

		if cut_pos != -1:
			line = line[:cut_pos]

		# Strip trailing whitespace
		line = line.rstrip()

		# Drop empty lines
		if line:
			cleaned.append(line)

	return cleaned


def create_binary_file(path, size):
	"""Create a temporary binary file of the given size."""
	with open(path, 'wb') as f:
		f.write(b'\x00' * size)


def compute_expected_size(ip_1st_read_size, binary_size):
	"""
	Reproduce make-ip's size rule:
	- If size is negative, use the binary's size, minimum 0x00020000 (131072).
	- Otherwise, use the given size.
	"""
	# The value is text, as make-ip receives it: only a negative one is replaced, the rest goes
	# through as written (make-ip substitutes the text, not a number).
	if int(ip_1st_read_size, 0) < 0:
		return max(binary_size, 0x00020000)
	return ip_1st_read_size


def run_case(case_name, values, binary_size, libyaul_dir, janus_ip_sx, awk_program_template):
	"""Run a single test case: libyaul's make-ip on libyaul's ip.sx against ours on Janus's."""
	tmp_dir = tempfile.mkdtemp()
	try:
		# Create the binary file
		binary_path = os.path.join(tmp_dir, 'first_read.bin')
		create_binary_file(binary_path, binary_size)

		# Compute the expected size for the awk side
		expected_size = compute_expected_size(values['IP_1ST_READ_SIZE'], binary_size)
		awk_values = dict(values)
		awk_values['IP_1ST_READ_SIZE'] = str(expected_size)

		# Substitute values into the awk program
		awk_program = substitute_awk_values(awk_program_template, awk_values)

		# Find ip.sx
		ip_sx_path = os.path.join(libyaul_dir, 'libyaul', 'ip', 'ip.sx')
		if not os.path.isfile(ip_sx_path):
			# Try alternative path
			alt_path = os.path.join(libyaul_dir, 'share', 'yaul', 'ip', 'ip.sx')
			if os.path.isfile(alt_path):
				ip_sx_path = alt_path
			else:
				raise FileNotFoundError(f"ip.sx not found in {libyaul_dir}")

		# Run the reference (gawk)
		expected_output_path = os.path.join(tmp_dir, 'expected.sx')
		run_gawk(awk_program, ip_sx_path, expected_output_path)

		# Run ours (cmake)
		our_output_path = os.path.join(tmp_dir, 'our.sx')
		run_cmake_make_ip(janus_ip_sx, our_output_path, binary_path, values)

		# Read both outputs
		with open(expected_output_path, 'r', encoding='utf-8') as f:
			expected_text = f.read()
		with open(our_output_path, 'r', encoding='utf-8') as f:
			our_text = f.read()

		# Clean both
		expected_lines = strip_assembler_comments_and_whitespace(expected_text)
		our_lines = strip_assembler_comments_and_whitespace(our_text)

		# Compare
		max_len = max(len(expected_lines), len(our_lines))
		for i in range(max_len):
			exp_line = expected_lines[i] if i < len(expected_lines) else None
			our_line = our_lines[i] if i < len(our_lines) else None
			if exp_line != our_line:
				print(f"FAIL {case_name}: line {i + 1}: expected {exp_line!r} got {our_line!r}")
				return False

		print(f"ok   {case_name}")
		return True
	finally:
		# Cleanup temp dir
		for f in os.listdir(tmp_dir):
			os.unlink(os.path.join(tmp_dir, f))
		os.rmdir(tmp_dir)


# The product ID cases (#167): the IP header's product ID field, 10 bytes at 0x20-0x29 in ip.sx.
PRODUCT_ID_WIDTH = 10


def _run_product_id_case(case_name, product_id, expected_field, libyaul_dir, janus_ip_sx, awk_program_template):
	"""Run one product ID case: compare Janus's cmake output against the reference, or check the refusal."""
	tmp_dir = tempfile.mkdtemp()
	try:
		binary_path = os.path.join(tmp_dir, 'first_read.bin')
		create_binary_file(binary_path, 1000)

		values = {
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'Template',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
			'IP_PRODUCT_ID': product_id,
		}

		if expected_field is None:
			# Refused: cmake must fail with a message naming IP_PRODUCT_ID.
			our_output_path = os.path.join(tmp_dir, 'our.sx')
			try:
				run_cmake_make_ip(janus_ip_sx, our_output_path, binary_path, values)
			except subprocess.CalledProcessError as e:
				if 'IP_PRODUCT_ID' in e.stderr:
					print(f"ok   {case_name}")
					return True
				print(f"FAIL {case_name}: cmake failed but stderr does not name IP_PRODUCT_ID: {e.stderr.strip()}")
				return False
			except Exception as e:
				print(f"FAIL {case_name}: expected CalledProcessError, got {type(e).__name__}: {e}")
				return False
			print(f"FAIL {case_name}: cmake did not fail for product ID {product_id!r}")
			return False

		# Accepted: build the reference with gawk on libyaul's ip.sx, then swap in the expected field.
		awk_values = dict(values)
		awk_program = substitute_awk_values(awk_program_template, awk_values)

		ip_sx_path = os.path.join(libyaul_dir, 'libyaul', 'ip', 'ip.sx')
		if not os.path.isfile(ip_sx_path):
			alt_path = os.path.join(libyaul_dir, 'share', 'yaul', 'ip', 'ip.sx')
			if os.path.isfile(alt_path):
				ip_sx_path = alt_path
			else:
				raise FileNotFoundError(f"ip.sx not found in {libyaul_dir}")

		expected_output_path = os.path.join(tmp_dir, 'expected.sx')
		run_gawk(awk_program, ip_sx_path, expected_output_path)

		with open(expected_output_path, 'r', encoding='utf-8') as f:
			expected_text = f.read()
		expected_lines = strip_assembler_comments_and_whitespace(expected_text)

		# Find the product ID line in the reference and replace it with the expected field.
		padded_libyaul_id = LIBYAUL_PRODUCT_ID.ljust(PRODUCT_ID_WIDTH)
		ref_line = '.ascii "' + padded_libyaul_id + '"'
		count = sum(1 for l in expected_lines if l == ref_line)
		if count != 1:
			print(f"FAIL {case_name}: expected exactly one line {ref_line!r} in the reference, found {count}")
			return False
		expected_lines = [('.ascii "' + expected_field + '"') if l == ref_line else l for l in expected_lines]

		our_output_path = os.path.join(tmp_dir, 'our.sx')
		run_cmake_make_ip(janus_ip_sx, our_output_path, binary_path, values)

		with open(our_output_path, 'r', encoding='utf-8') as f:
			our_text = f.read()
		our_lines = strip_assembler_comments_and_whitespace(our_text)

		max_len = max(len(expected_lines), len(our_lines))
		for i in range(max_len):
			exp_line = expected_lines[i] if i < len(expected_lines) else None
			our_line = our_lines[i] if i < len(our_lines) else None
			if exp_line != our_line:
				print(f"FAIL {case_name}: line {i + 1}: expected {exp_line!r} got {our_line!r}")
				return False

		print(f"ok   {case_name}")
		return True
	finally:
		for f in os.listdir(tmp_dir):
			os.unlink(os.path.join(tmp_dir, f))
		os.rmdir(tmp_dir)


def run_product_id_cases(libyaul_dir, janus_ip_sx, awk_program_template):
	"""Run the product ID cases; returns True when every case passed."""
	cases = [
		("product-id-janus", "JANUS", "JANUS     "),
		("product-id-ten", "ABCDEFGHIJ", "ABCDEFGHIJ"),
		("product-id-eleven", "ABCDEFGHIJK", None),
		("product-id-empty", "", None),
		("product-id-spaces", "   ", None),
		("product-id-quote", 'A"B', None),
		("product-id-backslash", 'A\\B', None),
		("product-id-non-ascii", 'T-\u00c9', None),
		("product-id-tab", 'A\tB', None),
	]

	all_passed = True
	for case_name, product_id, expected_field in cases:
		try:
			if not _run_product_id_case(case_name, product_id, expected_field, libyaul_dir, janus_ip_sx, awk_program_template):
				all_passed = False
		except Exception as e:
			print(f"FAIL {case_name}: {e}")
			all_passed = False

	return all_passed


# The region cases (#39): a console boots a disc when the field holds its symbol and its area code is among the
# first N codes, N the field's symbols (measured, docs/decisions.md), so the codes follow the field.
# The areas field: 10 bytes at 0x40, padded with spaces (ip.sx's $AREAS, as saturn_make_ip.cmake fills it).
AREAS_WIDTH = 10
AREAS_CASES = [
	("areas-default", "JTUBKAEL", "jtue"),
	("areas-j", "J", "j"),
	("areas-u", "U", "u"),
	("areas-e", "E", "e"),
	("areas-uj", "UJ", "uj"),
	("areas-euj", "EUJ", "euj"),
	("areas-jb", "JB", "j"),
	("areas-lakbuetj", "LAKBUETJ", "uetj"),
]
AREAS_REFUSED = [
	("areas-jtubkaelxyz", "JTUBKAELXYZ"),
	("areas-lower", "j"),
	("areas-twice", "JUJ"),
	("areas-space", "J U"),
	("areas-empty", ""),
	("areas-no-code", "BKAL"),
]


def _run_areas_case(case_name, areas, codes, libyaul_dir, janus_ip_sx, awk_program_template):
	"""Run one area case: compare Janus's cmake output against the reference, or check the refusal."""
	tmp_dir = tempfile.mkdtemp()
	try:
		binary_path = os.path.join(tmp_dir, 'first_read.bin')
		create_binary_file(binary_path, 1000)

		values = {
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': areas,
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'Template',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
			'IP_PRODUCT_ID': LIBYAUL_PRODUCT_ID,
		}

		if codes is None:
			# Refused: cmake must fail with a message naming IP_AREAS.
			our_output_path = os.path.join(tmp_dir, 'our.sx')
			try:
				run_cmake_make_ip(janus_ip_sx, our_output_path, binary_path, values)
			except subprocess.CalledProcessError as e:
				if 'IP_AREAS' in e.stderr:
					print(f"ok   {case_name}")
					return True
				print(f"FAIL {case_name}: cmake failed but stderr does not name IP_AREAS: {e.stderr.strip()}")
				return False
			except Exception as e:
				print(f"FAIL {case_name}: expected CalledProcessError, got {type(e).__name__}: {e}")
				return False
			print(f"FAIL {case_name}: cmake did not fail for areas {areas!r}")
			return False

		# Accepted: build the reference with gawk on libyaul's ip.sx, then swap in the expected field and codes.
		awk_values = dict(values)
		awk_values['IP_AREAS'] = 'JTUBKAEL'
		awk_program = substitute_awk_values(awk_program_template, awk_values)

		ip_sx_path = os.path.join(libyaul_dir, 'libyaul', 'ip', 'ip.sx')
		if not os.path.isfile(ip_sx_path):
			alt_path = os.path.join(libyaul_dir, 'share', 'yaul', 'ip', 'ip.sx')
			if os.path.isfile(alt_path):
				ip_sx_path = alt_path
			else:
				raise FileNotFoundError(f"ip.sx not found in {libyaul_dir}")

		expected_output_path = os.path.join(tmp_dir, 'expected.sx')
		run_gawk(awk_program, ip_sx_path, expected_output_path)

		with open(expected_output_path, 'r', encoding='utf-8') as f:
			expected_text = f.read()
		expected_lines = strip_assembler_comments_and_whitespace(expected_text)

		# Find the areas line in the reference and replace it with the expected field.
		padded_libyaul_areas = 'JTUBKAEL'.ljust(AREAS_WIDTH)
		ref_areas_line = '.ascii "' + padded_libyaul_areas + '"'
		count = sum(1 for l in expected_lines if l == ref_areas_line)
		if count != 1:
			print(f"FAIL {case_name}: expected exactly one line {ref_areas_line!r} in the reference, found {count}")
			return False
		expected_areas_field = areas.ljust(AREAS_WIDTH)
		expected_lines = [('.ascii "' + expected_areas_field + '"') if l == ref_areas_line else l for l in expected_lines]

		# Find the four area code lines and replace them with the expected codes.
		ref_code_lines = [
			'.incbin "blobs/sys_arej.bin"',
			'.incbin "blobs/sys_aret.bin"',
			'.incbin "blobs/sys_areu.bin"',
			'.incbin "blobs/sys_aree.bin"',
		]
		# Find the first occurrence of the first code line
		start_idx = -1
		for i, l in enumerate(expected_lines):
			if l == ref_code_lines[0]:
				start_idx = i
				break
		if start_idx == -1:
			print(f"FAIL {case_name}: expected {ref_code_lines[0]!r} in the reference, not found")
			return False
		# Check that the next three lines match the rest of the reference code lines
		if start_idx + 3 >= len(expected_lines):
			print(f"FAIL {case_name}: expected four consecutive area code lines starting at line {start_idx + 1}, not enough lines")
			return False
		for j in range(1, 4):
			if expected_lines[start_idx + j] != ref_code_lines[j]:
				print(f"FAIL {case_name}: expected {ref_code_lines[j]!r} at line {start_idx + j + 1}, got {expected_lines[start_idx + j]!r}")
				return False

		# Build the expected code lines from the codes string
		expected_code_lines = [f'.incbin "blobs/sys_are{c}.bin"' for c in codes]

		# Replace the four reference lines with the expected lines
		new_lines = expected_lines[:start_idx] + expected_code_lines + expected_lines[start_idx + 4:]
		expected_lines = new_lines

		our_output_path = os.path.join(tmp_dir, 'our.sx')
		run_cmake_make_ip(janus_ip_sx, our_output_path, binary_path, values)

		with open(our_output_path, 'r', encoding='utf-8') as f:
			our_text = f.read()
		our_lines = strip_assembler_comments_and_whitespace(our_text)

		max_len = max(len(expected_lines), len(our_lines))
		for i in range(max_len):
			exp_line = expected_lines[i] if i < len(expected_lines) else None
			our_line = our_lines[i] if i < len(our_lines) else None
			if exp_line != our_line:
				print(f"FAIL {case_name}: line {i + 1}: expected {exp_line!r} got {our_line!r}")
				return False

		print(f"ok   {case_name}")
		return True
	finally:
		for f in os.listdir(tmp_dir):
			os.unlink(os.path.join(tmp_dir, f))
		os.rmdir(tmp_dir)


def run_areas_cases(libyaul_dir, janus_ip_sx, awk_program_template):
	"""Run the area cases; returns True when every case passed."""
	all_passed = True
	for case_name, areas, codes in AREAS_CASES:
		try:
			if not _run_areas_case(case_name, areas, codes, libyaul_dir, janus_ip_sx, awk_program_template):
				all_passed = False
		except Exception as e:
			print(f"FAIL {case_name}: {e}")
			all_passed = False
	for case_name, areas in AREAS_REFUSED:
		try:
			if not _run_areas_case(case_name, areas, None, libyaul_dir, janus_ip_sx, awk_program_template):
				all_passed = False
		except Exception as e:
			print(f"FAIL {case_name}: {e}")
			all_passed = False
	return all_passed


def main():
	# The reference's libyaul and the copy under test, by default sdk/libyaul and sdk/janus (relative
	# to the repository root, two folders above this file)
	repo_root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
	libyaul_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(repo_root, 'sdk', 'libyaul')
	janus_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(repo_root, 'sdk', 'janus')
	libyaul_dir = os.path.normpath(os.path.abspath(libyaul_dir))
	janus_ip_sx = os.path.join(os.path.normpath(os.path.abspath(janus_dir)), 'libjanus', 'ip', 'ip.sx')
	if not os.path.isfile(janus_ip_sx):
		print(f"FAIL: Janus's ip.sx not found at {janus_ip_sx}")
		sys.exit(1)

	# Extract the awk program from make-ip
	make_ip_path = os.path.join(libyaul_dir, 'tools', 'make-ip', 'make-ip')
	if not os.path.isfile(make_ip_path):
		print(f"FAIL: make-ip not found at {make_ip_path}")
		sys.exit(1)

	try:
		awk_program_template = extract_awk_program(make_ip_path)
	except ValueError as e:
		print(f"FAIL: {e}")
		sys.exit(1)

	# Define test cases
	# Each case: (name, values_dict, binary_size)
	# values_dict has: IP_VERSION, IP_RELEASE_DATE, IP_AREAS, IP_PERIPHERALS,
	#                  IP_TITLE, IP_MASTER_STACK_ADDR, IP_SLAVE_STACK_ADDR,
	#                  IP_1ST_READ_ADDR, IP_1ST_READ_SIZE

	cases = []

	# Case 1: libyaul example template
	cases.append((
		"template",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'Template',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 2: empty title
	cases.append((
		"empty-title",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': '',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 3: title of exactly 16 characters
	cases.append((
		"title-16",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'A' * 16,
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 4: title of 17 characters
	cases.append((
		"title-17",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'A' * 17,
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 5: title of 111 characters
	cases.append((
		"title-111",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'A' * 111,
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 6: title of 112 characters
	cases.append((
		"title-112",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'A' * 112,
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 7: title of 150 characters
	cases.append((
		"title-150",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'A' * 150,
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 8: a title with a tab and a carriage return inside. No newline: make-ip splices the title
	# into its awk program, and a newline there ends the awk string (gawk: "newline in string"),
	# so libyaul's own make-ip fails on it and there is no reference to compare with
	# (measured 17-11-2026). Ours removes it, with the other control characters.
	cases.append((
		"title-tab-cr",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'Hello\tWorld\rFoo',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 10: peripherals longer than 16 characters
	cases.append((
		"peripherals-long",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKSTEXTRALONGPERIPH',
			'IP_TITLE': 'Template',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '0',
		},
		1000
	))

	# Case 11: 1st read size -1 with binary of 1000 bytes (expected 131072)
	cases.append((
		"size-neg-small",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'Template',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '-1',
		},
		1000
	))

	# Case 12: 1st read size -1 with binary of 200000 bytes (expected 200000)
	cases.append((
		"size-neg-large",
		{
			'IP_VERSION': 'V1.000',
			'IP_RELEASE_DATE': '19940101',
			'IP_AREAS': 'JTUBKAEL',
			'IP_PERIPHERALS': 'JAMKST',
			'IP_TITLE': 'Template',
			'IP_MASTER_STACK_ADDR': '0x06004000',
			'IP_SLAVE_STACK_ADDR': '0x06001E00',
			'IP_1ST_READ_ADDR': '0x06004000',
			'IP_1ST_READ_SIZE': '-1',
		},
		200000
	))

	# Run all cases
	all_passed = True
	for case_name, values, binary_size in cases:
		try:
			result = run_case(case_name, values, binary_size, libyaul_dir, janus_ip_sx, awk_program_template)
			if not result:
				all_passed = False
		except Exception as e:
			print(f"FAIL {case_name}: {e}")
			all_passed = False

	if not run_product_id_cases(libyaul_dir, janus_ip_sx, awk_program_template):
		all_passed = False
	if not run_areas_cases(libyaul_dir, janus_ip_sx, awk_program_template):
		all_passed = False

	sys.exit(0 if all_passed else 1)


if __name__ == '__main__':
	main()
