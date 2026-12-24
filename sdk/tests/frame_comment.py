#!/usr/bin/env python3
"""
Name:         frame_comment.py
Description:  The frame checks that failed in a pull request's run, as one comment on it (#690): each check's expected,
              obtained and diff pictures, how many pixels differ and where, and the file to change when the new frame is
              right. .github/workflows/frames.yml runs it.
Version:      0.1.1
Created:      24-12-2026
Modified:     24-12-2026 (0.1.1: a replay's hashes, #1002)
Author:       Sebastian Toyos

<reports> has a folder for each platform, what ci_checks.py left in its --frame-report: ran.json, the frame checks that
ran and those that failed, and a folder for each one whose frame is wrong (framecheck.py --report: check.json,
report.json and the three pictures). One that failed with no folder gave no frame to compare: the comment names it.
The same failure with the same pictures on several platforms is one entry of the comment.

    python3 sdk/tests/frame_comment.py <reports> --out comment.md [--images <folder or URL>]
        writes the comment, its pictures under --images (default <reports>), and touches nothing else
    python3 sdk/tests/frame_comment.py <reports> --post --repo <owner/name> --pr <n> --sha <commit> --run <URL>
        [--platforms <name>,...] [--branch frame-reports]
        puts the pictures on the branch and writes the comment, or the one the pull request already has: a pull request
        has one at most. With no failure it writes none, and says so in the one there is.

GitHub shows a picture in a comment only from an address: an artifact has none a page can show, and its API takes no
attachment. So the pictures go to a branch of their own with no history of the source, <branch>/pr-<n>/<commit>, and the
comment names them at raw.githubusercontent.com. Deleting the branch only takes the pictures off old comments. A platform
of --platforms with no ran.json didn't get to its checks: the comment says it, and nothing is said to be right.

It calls GitHub through gh (GH_TOKEN). The branch needs contents: write and the comment pull-requests: write.
"""

import argparse
import base64
import hashlib
import html
import json
import re
import subprocess
import sys
from pathlib import Path

# What finds the comment again: GitHub shows no HTML comment.
MARK = "<!-- janus frame checks -->"
PICTURES = ("expected", "obtained", "diff")
ROOT = Path(__file__).resolve().parents[2]
# GitHub refuses a comment past 65,536 characters; an entry is under 1,500. The rest are named, with no pictures.
ENTRIES_MAX = 30
# Two runs may put their pictures on the branch at once: the second starts again from the first's.
PUSH_TRIES = 5


class NotFound(Exception):
	pass


class Conflict(Exception):
	pass


class Github:
	"""GitHub's REST API through gh."""

	def __init__(self, repo):
		self.repo = repo

	def call(self, method, path, body=None):
		cmd = ["gh", "api", "--method", method, f"repos/{self.repo}/{path}"]
		if body is not None:
			cmd += ["--input", "-"]
		r = subprocess.run(cmd, input=None if body is None else json.dumps(body), capture_output=True, text=True,
			encoding="utf-8")
		if r.returncode:
			if "HTTP 404" in r.stderr:
				raise NotFound(path)
			if "HTTP 422" in r.stderr or "HTTP 409" in r.stderr:
				raise Conflict(f"{path}: {r.stderr.strip()}")
			raise RuntimeError(f"gh api {method} {path}: {r.stderr.strip()}")
		return json.loads(r.stdout) if r.stdout.strip() else None


class Change:
	"""A frame check that failed, on the platforms where it gave the same pictures."""

	def __init__(self, platform, folder):
		check = json.loads((folder / "check.json").read_text(encoding="utf-8"))
		report = json.loads((folder / "report.json").read_text(encoding="utf-8"))
		self.name = str(check["check"])
		self.expected = str(check["expected"])
		self.pixels = int(report["pixels"])
		self.size = (int(report["width"]), int(report["height"]))
		self.box = tuple(int(v) for v in report["box"]) if "box" in report else None
		self.platforms = [platform]
		self.files = {picture: folder / f"{picture}.png" for picture in PICTURES}
		# Where its pictures are, under the comment's --images: names for a path and an address.
		self.path = f"{slug(platform)}/{slug(folder.name)}"
		self.key = (self.name, self.expected, self.pixels, self.box,
			*(hashlib.sha256(f.read_bytes()).hexdigest() for f in self.files.values()))


def slug(text):
	return re.sub(r"[^A-Za-z0-9_.-]+", "-", text).strip(".-") or "x"


def read_reports(root):
	"""(the platforms whose checks ran, with how many; the changes, one for each different one; the checks that failed
	with no frame to compare, as "name (platform)")."""
	ran, changes, broken = {}, {}, []
	for platform in sorted(p for p in Path(root).iterdir() if p.is_dir()):
		if not (platform / "ran.json").is_file():
			continue
		states = json.loads((platform / "ran.json").read_text(encoding="utf-8"))
		ran[platform.name] = len(states["checks"])
		broken += [f"{name} ({platform.name})" for name in states["failed"]
			if not (platform / name / "report.json").is_file()]
		for folder in sorted(p for p in platform.iterdir() if (p / "report.json").is_file()):
			change = Change(platform.name, folder)
			if change.key in changes:
				changes[change.key].platforms.append(platform.name)
			else:
				changes[change.key] = change
	return ran, sorted(changes.values(), key=lambda c: (c.name, c.platforms)), broken


def where(change):
	if change.pixels < 0:
		return f"the frame is {change.size[0]}x{change.size[1]}, not its reference's size"
	if change.pixels == 0:
		return "no pixel is wrong by itself: a colour the check asks for is missing (its log says which)"
	x0, y0, x1, y1 = change.box
	at = f"at ({x0}, {y0})" if (x0, y0) == (x1, y1) else f"from ({x0}, {y0}) to ({x1}, {y1})"
	return f"{change.pixels} pixel{'' if change.pixels == 1 else 's'} differ{'s' if change.pixels == 1 else ''}, {at}"


def accept(change):
	if change.expected.endswith(".png"):
		return f"If the new frame is right, replace <code>{html.escape(change.expected)}</code> with the obtained picture."
	if change.expected.endswith(".hashes"):
		return ("If the new frame is right, write the replay's hashes and pictures again: <code>sdk/tests/replay_check.py "
			f"--write</code>, into <code>{html.escape(change.expected)}</code>.")
	# A sample whose regions are worked out from its picture has the script beside them.
	script = Path(change.expected).with_name("make_expected.py")
	made = f" (<code>{html.escape(script.as_posix())}</code> writes it)" if (ROOT / script).is_file() else ""
	return f"If the new frame is right, change what <code>{html.escape(change.expected)}</code> says of it{made}."


def comment_text(ran, changes, images, run=None, sha=None, missing=(), broken=()):
	of = f" of {html.escape(sha[:12])}" if sha else ""
	log = f" ([run]({run}))" if run else ""
	lines = [MARK]
	if changes:
		names = {c.name for c in changes}
		lines.append(f"**{len(names)} frame check{'' if len(names) == 1 else 's'} changed**{of}{log}")
	elif broken or missing:
		lines.append(f"**No frame changed in the checks that gave one**{of}{log}")
	else:
		lines.append(f"**Every frame is the one its check expects**{of}{log}")
	lines.append("")
	lines.append("Ran on " + ", ".join(f"{html.escape(p)} ({n} checks)" for p, n in ran.items()) + "." if ran
		else "Ran on no platform.")
	if broken:
		lines.append(f"Failed with no frame to compare, their log says why: {html.escape(', '.join(broken))}.")
	if missing:
		lines.append(f"Didn't get to the checks, so nothing is known of them: {html.escape(', '.join(missing))}.")
	for change in changes[:ENTRIES_MAX]:
		lines += ["", f"### {html.escape(change.name)}", "",
			f"{where(change)} (of {change.size[0]}x{change.size[1]}), on {html.escape(', '.join(change.platforms))}.",
			accept(change), "", "| expected | obtained | diff |", "| --- | --- | --- |",
			"| " + " | ".join(f"![{p}]({images}/{change.path}/{p}.png)" for p in PICTURES) + " |"]
	if len(changes) > ENTRIES_MAX:
		lines += ["", "And, with no pictures here (they are in the run's artifacts): "
			+ ", ".join(html.escape(c.name) for c in changes[ENTRIES_MAX:]) + "."]
	return "\n".join(lines) + "\n"


def pictures_push(github, branch, folder, changes, message):
	"""Puts the changes' pictures on the branch under folder, in one commit; makes the branch when there is none."""
	tree = []
	for change in changes[:ENTRIES_MAX]:
		for picture, path in change.files.items():
			blob = github.call("POST", "git/blobs",
				{"content": base64.b64encode(path.read_bytes()).decode("ascii"), "encoding": "base64"})
			tree.append({"path": f"{folder}/{change.path}/{picture}.png", "mode": "100644", "type": "blob",
				"sha": blob["sha"]})
	for tries_left in reversed(range(PUSH_TRIES)):
		try:
			parent = github.call("GET", f"git/ref/heads/{branch}")["object"]["sha"]
			base = github.call("GET", f"git/commits/{parent}")["tree"]["sha"]
		except NotFound:
			parent = base = None
		body = {"tree": tree, **({"base_tree": base} if base else {})}
		made = github.call("POST", "git/trees", body)["sha"]
		commit = github.call("POST", "git/commits",
			{"message": message, "tree": made, "parents": [parent] if parent else []})["sha"]
		try:
			if parent:
				github.call("PATCH", f"git/refs/heads/{branch}", {"sha": commit, "force": False})
			else:
				github.call("POST", "git/refs", {"ref": f"refs/heads/{branch}", "sha": commit})
			return
		except Conflict:
			if not tries_left:
				raise


def comment_find(github, pr):
	page = 1
	while True:
		comments = github.call("GET", f"issues/{pr}/comments?per_page=100&page={page}")
		for comment in comments:
			if comment["body"].startswith(MARK):
				return comment["id"]
		if len(comments) < 100:
			return None
		page += 1


def post(github, ran, changes, pr, sha, run, branch, missing, broken=()):
	"""What was done, for the run's log."""
	found = comment_find(github, pr)
	if not changes and found is None:
		return "no frame changed: no comment"
	# Nothing ran: what the comment there is says is still the last known.
	if not changes and not ran:
		return "no platform got to its checks: the comment stays as it was"
	folder = f"pr-{pr}/{slug(sha)}"
	if changes:
		pictures_push(github, branch, folder, changes, f"The frames of #{pr} at {sha}")
	images = f"https://raw.githubusercontent.com/{github.repo}/{branch}/{folder}"
	text = comment_text(ran, changes, images, run, sha, missing, broken)
	if found is None:
		github.call("POST", f"issues/{pr}/comments", {"body": text})
		return f"{len(changes)} changed: comment written"
	github.call("PATCH", f"issues/comments/{found}", {"body": text})
	return f"{len(changes)} changed: comment {found} updated"


def main():
	parser = argparse.ArgumentParser(description="A pull request's comment on the frame checks that failed (#690).")
	parser.add_argument("reports", help="a folder with one for each platform: ci_checks.py's --frame-report")
	parser.add_argument("--out", metavar="FILE.md", help="write the comment there")
	parser.add_argument("--images", metavar="WHERE", help="where the comment's pictures are, for --out (default <reports>)")
	parser.add_argument("--post", action="store_true", help="write it on the pull request")
	parser.add_argument("--repo", help="owner/name")
	parser.add_argument("--pr", type=int, help="the pull request's number")
	parser.add_argument("--sha", help="the commit the run built")
	parser.add_argument("--run", help="the run's address")
	parser.add_argument("--platforms", default="", help="the platforms that had to run, separated by commas")
	parser.add_argument("--branch", default="frame-reports", help="where the pictures go (default frame-reports)")
	args = parser.parse_args()
	if args.post and not (args.repo and args.pr and args.sha and args.run):
		parser.error("--post needs --repo, --pr, --sha and --run")
	ran, changes, broken = read_reports(args.reports)
	missing = [p for p in args.platforms.split(",") if p and p not in ran]
	if args.out:
		text = comment_text(ran, changes, args.images or Path(args.reports).resolve().as_posix(), args.run, args.sha,
			missing, broken)
		Path(args.out).write_text(text, encoding="utf-8", newline="\n")
	if args.post:
		print("frame_comment: " + post(Github(args.repo), ran, changes, args.pr, args.sha, args.run, args.branch, missing,
			broken))
	else:
		print(f"frame_comment: {len(changes)} changed, ran on {', '.join(ran) or 'no platform'}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
