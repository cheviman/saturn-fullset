"""
Name:         rebrand.py
Description:  Writes Janus (sdk/janus) from libyaul's committed tree: every yaul renamed to janus, minus
              the paths the repository must not hold.
Version:      0.1.0
Created:      18-11-2026
Modified:     18-11-2026
Author:       Sebastian Toyos

It reads the committed tree, not the working tree, because a Windows checkout has CRLF where the
repository stores LF. The exclusions keep out what this repository must not hold: Sega's IP.BIN codes,
GPLv3 code (the SDK is MIT) and libyaul's own README and logo. An upstream fix comes into Janus by
running this on the newer libyaul into another folder and applying the diff between the two outputs.

Usage: python sdk/rebrand.py sdk/libyaul sdk/janus [--force]
"""

import io
import os
import re
import shutil
import subprocess
import sys
import tarfile

def run_git(repo, args):
	"""Run a git command in the repo, return stdout bytes or raise."""
	cmd = ["git", "-C", repo, "-c", "core.autocrlf=false", "-c", "core.eol=lf"] + args
	proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
	if proc.returncode != 0:
		sys.stderr.buffer.write(proc.stderr)
		sys.exit(1)
	return proc.stdout

def is_excluded(path):
	"""Return (excluded, reason) for a path."""
	# IP.BIN security/area codes belong to Sega; SDK build uses the libyaul submodule
	if path.startswith("libyaul/ip/blobs/"):
		return True, "ip-blobs"
	# satconv is GPLv3, incompatible with the MIT SDK
	if path.startswith("tools/satconv/"):
		return True, "satconv"
	# libyaul's own README and logo; Janus has its own
	if path.startswith(".images/") or path == "README.md":
		return True, "readme-images"
	# Editor project file
	if path == ".projectile":
		return True, "projectile"
	return False, None

def is_verbatim(path):
	"""Check if a path must be copied byte-for-byte."""
	if path in ("LICENSE", "AUTHORS", "CONTRIBUTORS"):
		return True
	return False

URL_PATTERN = re.compile(r"https?://\S+")
KEPT_ON_FORCE = "README.md"


def rename(text):
	return text.replace("YAUL", "JANUS").replace("Yaul", "Janus").replace("yaul", "janus")


def transform_text(content):
	"""Apply renaming rules to text content, preserving line structure."""
	out_lines = []
	for line in content.split("\n"):
		# The credit to libyaul's authors stays as they wrote it
		if "Copyright" in line:
			out_lines.append(line)
			continue

		# Links to the original project must keep working: URLs and yaul-org are left alone
		protected = [(m.start(), m.end()) for m in URL_PATTERN.finditer(line)]
		protected += [(m.start(), m.end()) for m in re.finditer(r"yaul-org", line)]
		protected.sort()
		merged = []
		for start, end in protected:
			if merged and start <= merged[-1][1]:
				merged[-1] = (merged[-1][0], max(merged[-1][1], end))
			else:
				merged.append((start, end))

		result = []
		pos = 0
		for start, end in merged:
			result.append(rename(line[pos:start]))
			result.append(line[start:end])
			pos = end
		result.append(rename(line[pos:]))
		out_lines.append("".join(result))

	return "\n".join(out_lines)

def rename_path(path):
	"""Replace yaul with janus in every path component."""
	parts = path.split("/")
	renamed_parts = [part.replace("yaul", "janus") for part in parts]
	return "/".join(renamed_parts)

def main():
	if len(sys.argv) < 3:
		print("Usage: python rebrand.py <libyaul-repo> <out-dir> [--force]", file=sys.stderr)
		sys.exit(1)

	repo = sys.argv[1]
	out_dir = sys.argv[2]
	force = "--force" in sys.argv[3:]

	# Get HEAD commit hash
	commit_hash = run_git(repo, ["rev-parse", "HEAD"]).decode("utf-8").strip()

	# Check output directory
	if os.path.exists(out_dir):
		if os.listdir(out_dir):
			if not force:
				print(f"Error: {out_dir} exists and is not empty. Use --force to overwrite.", file=sys.stderr)
				sys.exit(1)
			# With --force, only delete if .rebrand exists
			if not os.path.exists(os.path.join(out_dir, ".rebrand")):
				print(f"Error: {out_dir} does not contain .rebrand; refusing to delete.", file=sys.stderr)
				sys.exit(1)
			# Janus's README is ours, not libyaul's (libyaul's is excluded), so it survives a rewrite
			for entry in os.listdir(out_dir):
				if entry == KEPT_ON_FORCE:
					continue
				path = os.path.join(out_dir, entry)
				if os.path.isdir(path) and not os.path.islink(path):
					shutil.rmtree(path)
				else:
					os.remove(path)

	os.makedirs(out_dir, exist_ok=True)

	# Get tar archive of HEAD
	tar_data = run_git(repo, ["archive", "--format=tar", "HEAD"])
	tar_file = tarfile.open(fileobj=io.BytesIO(tar_data), mode="r:")

	stats = {
		"written": 0,
		"renamed": 0,
		"verbatim": 0,
		"excluded": {"ip-blobs": 0, "satconv": 0, "readme-images": 0, "projectile": 0}
	}

	for member in tar_file.getmembers():
		if not member.isfile():
			continue

		src_path = member.name

		# Check exclusions
		excluded, reason = is_excluded(src_path)
		if excluded:
			stats["excluded"][reason] += 1
			continue

		# Determine if verbatim
		verbatim = is_verbatim(src_path)

		# Read content
		extract_file = tar_file.extractfile(member)
		if extract_file is None:
			continue
		content = extract_file.read()

		# Check for NUL bytes (binary)
		if b"\x00" in content:
			verbatim = True

		# Rename path
		dst_path = rename_path(src_path)
		if dst_path != src_path:
			stats["renamed"] += 1

		# Transform content if not verbatim
		if not verbatim:
			try:
				text = content.decode("utf-8")
				text = transform_text(text)
				content = text.encode("utf-8")
			except UnicodeDecodeError:
				# If not valid UTF-8, treat as binary
				verbatim = True

		if verbatim:
			stats["verbatim"] += 1

		# Write file
		dst_full = os.path.join(out_dir, *dst_path.split("/"))
		os.makedirs(os.path.dirname(dst_full), exist_ok=True)

		with open(dst_full, "wb") as f:
			f.write(content)

		# Set executable bit on POSIX
		if os.name != "nt" and (member.mode & 0o111):
			os.chmod(dst_full, 0o755)

		stats["written"] += 1

	# Write .rebrand file
	rebrand_path = os.path.join(out_dir, ".rebrand")
	with open(rebrand_path, "w", encoding="utf-8", newline="\n") as f:
		f.write(f"source: libyaul\ncommit: {commit_hash}\n")

	# Print summary
	print(f"Source commit: {commit_hash}")
	print(f"Files written: {stats['written']}")
	print(f"Files renamed: {stats['renamed']}")
	print(f"Files verbatim: {stats['verbatim']}")
	print(f"Excluded (ip-blobs): {stats['excluded']['ip-blobs']}")
	print(f"Excluded (satconv): {stats['excluded']['satconv']}")
	print(f"Excluded (readme-images): {stats['excluded']['readme-images']}")
	print(f"Excluded (projectile): {stats['excluded']['projectile']}")

	sys.exit(0)

if __name__ == "__main__":
	main()