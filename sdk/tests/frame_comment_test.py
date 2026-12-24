#!/usr/bin/env python3
"""
Name:         frame_comment_test.py
Description:  The frame checks' reports and their comment on a pull request (#690), without a console's BIOS, an emulator
              or GitHub: frames made here, one pixel of one moved by one step of a colour, judged by janus framecheck,
              and frame_comment.py's calls answered by a GitHub of this file's own.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The control is the frame with nothing changed: no report, no comment. Read by itself the comment must name the check, the
one pixel at its place and the file to change; on the pull request it must be one comment, whatever the number of runs.

    python3 sdk/tests/frame_comment_test.py <janus of the host tools>
"""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

import frame_comment
import framecheck

W, H = 320, 224
# The pixel moved, and how: one step of the 5 bits a colour has, which a widened byte shows as 8.
AT = (123, 45)
STEP = 8
MAGENTA = (255, 0, 255)


class FakeGithub:
	"""The calls frame_comment.py makes, over a repository in memory. Another run's commit gets in first once."""

	def __init__(self):
		self.repo = "someone/something"
		self.blobs, self.trees, self.commits, self.refs, self.comments = {}, {}, {}, {}, []
		self.race = False

	def call(self, method, path, body=None):
		path = path.split("?")[0]
		if (method, path) == ("POST", "git/blobs"):
			return {"sha": self.keep(self.blobs, body["content"])}
		if (method, path) == ("POST", "git/trees"):
			tree = dict(self.trees[body["base_tree"]]) if "base_tree" in body else {}
			tree.update({entry["path"]: entry["sha"] for entry in body["tree"]})
			return {"sha": self.keep(self.trees, tree)}
		if (method, path) == ("POST", "git/commits"):
			return {"sha": self.keep(self.commits, body)}
		if (method, path) == ("POST", "git/refs"):
			self.refs[body["ref"]] = body["sha"]
			return {}
		if path.startswith("git/ref/heads/"):
			ref = "refs/heads/" + path.rsplit("/", 1)[1]
			if ref not in self.refs:
				raise frame_comment.NotFound(path)
			return {"object": {"sha": self.refs[ref]}}
		if path.startswith("git/commits/"):
			return {"tree": {"sha": self.commits[path.rsplit("/", 1)[1]]["tree"]}}
		if method == "PATCH" and path.startswith("git/refs/"):
			ref = "refs" + path[len("git/refs"):]
			if self.race:
				self.race = False
				other = self.keep(self.trees, {**self.trees[self.commits[self.refs[ref]]["tree"]], "other.png": "0"})
				self.refs[ref] = self.keep(self.commits, {"tree": other, "parents": [self.refs[ref]]})
			if self.commits[body["sha"]]["parents"] != [self.refs[ref]]:
				raise frame_comment.Conflict("not a fast forward")
			self.refs[ref] = body["sha"]
			return {}
		if path == "issues/7/comments":
			if method == "GET":
				return list(self.comments)
			self.comments.append({"id": 100 + len(self.comments), "body": body["body"]})
			return self.comments[-1]
		if method == "PATCH" and path.startswith("issues/comments/"):
			next(c for c in self.comments if str(c["id"]) == path.rsplit("/", 1)[1])["body"] = body["body"]
			return {}
		raise AssertionError(f"a call this test doesn't know: {method} {path}")

	@staticmethod
	def keep(where, what):
		sha = f"{len(where):040x}"
		where[sha] = what
		return sha

	def files(self):
		return self.trees[self.commits[self.refs["refs/heads/frame-reports"]]["tree"]]


def frame(change=None):
	"""A picture with a gradient, so a pixel out of place would show; one channel of a pixel a step up with change."""
	rgba = bytearray()
	for y in range(H):
		for x in range(W):
			rgba += bytes(((x // 10 % 31) * STEP, (y // 7 % 31) * STEP, ((x + y) // 16 % 31) * STEP, 255))
	if change:
		rgba[(change[1] * W + change[0]) * 4 + 1] += STEP
	return bytes(rgba)


def judged(janus, expected, picture, folder, name):
	"""framecheck.py's judging of a frame that is already there: its report, when it fails."""
	r = subprocess.run([janus, "framecheck", expected, picture], capture_output=True, text=True)
	if r.returncode == 1:
		framecheck.report_open(folder, name, expected)
		r = subprocess.run([janus, "framecheck", expected, picture, "--report", folder], capture_output=True, text=True)
	assert r.returncode in (0, 1), r.stderr
	return r.returncode


def ran(platform, checks, failed):
	platform.mkdir(parents=True, exist_ok=True)
	(platform / "ran.json").write_text(json.dumps({"checks": checks, "failed": failed}), encoding="utf-8")


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	janus = str(Path(sys.argv[1]).resolve())
	with tempfile.TemporaryDirectory(prefix="janus-frame-comment-") as base:
		base = Path(base)
		same, moved = base / "same.png", base / "moved.png"
		framecheck.write_rgba_png(str(same), W, H, frame())
		framecheck.write_rgba_png(str(moved), W, H, frame(AT))
		whole, regions = base / "whole.json", base / "regions.json"
		whole.write_text(json.dumps({"frames": 1, "png": "same.png"}), encoding="utf-8")
		# A region of that one pixel, with the colour frame() gives it.
		cell = [AT[0] // 10 % 31, AT[1] // 7 % 31, sum(AT) // 16 % 31]
		regions.write_text(json.dumps({"frames": 1, "regions": [
			{"name": "cell", "x": AT[0], "y": AT[1], "w": 1, "h": 1, "rgb555": cell}]}), encoding="utf-8")

		# The report of each kind of expected.json, and the control.
		for name, expected in (("whole", whole), ("regions", regions)):
			assert judged(janus, str(expected), str(same), base / "none", name) == 0 and not (base / "none").exists(), \
				f"{name}: the frame it expects fails, or leaves a report"
			folder = base / "reports" / "linux-x64" / name
			folder.parent.mkdir(parents=True, exist_ok=True)
			assert judged(janus, str(expected), str(moved), folder, name) == 1, f"{name}: the moved pixel passes"
			report = json.loads((folder / "report.json").read_text(encoding="utf-8"))
			assert report == {"width": W, "height": H, "pixels": 1, "box": [*AT, *AT]}, f"{name}: {report}"
			at = (AT[1] * W + AT[0]) * 4
			pictures = {p: framecheck.read_rgba(folder / f"{p}.png") for p in frame_comment.PICTURES}
			assert pictures["obtained"] == (W, H, frame(AT)), f"{name}: the obtained picture isn't the frame"
			want = framecheck.read_rgba(same)[2]
			got = pictures["expected"][2]
			assert got[:at] == want[:at] and got[at + 4:] == want[at + 4:], f"{name}: the expected picture isn't the reference"
			assert [c >> 3 for c in got[at:at + 3]] == cell, f"{name}: the expected pixel is {tuple(got[at:at + 3])}"
			marked = [i for i in range(W * H) if tuple(pictures["diff"][2][i * 4:i * 4 + 3]) == MAGENTA]
			assert marked == [at // 4], f"{name}: the diff marks {marked[:5]}"
		print(f"PASS report: one pixel at {AT} moved by a step, found with its pictures by a reference and by a region; "
			"the frame unchanged leaves none")

		# The same on another platform, where a check more gave no frame, and a third whose checks never ran.
		reports = base / "reports"
		names = ["whole", "regions", "hangs"]
		ran(reports / "linux-x64", names, ["whole", "regions"])
		ran(reports / "macos-arm64", names, ["whole", "hangs"])
		(reports / "windows-x64").mkdir()
		judged(janus, str(whole), str(moved), reports / "macos-arm64" / "whole", "whole")
		done, changes, broken = frame_comment.read_reports(reports)
		assert done == {"linux-x64": 3, "macos-arm64": 3} and broken == ["hangs (macos-arm64)"], (done, broken)
		assert [(c.name, c.platforms) for c in changes] == [("regions", ["linux-x64"]),
			("whole", ["linux-x64", "macos-arm64"])], [(c.name, c.platforms) for c in changes]
		text = frame_comment.comment_text(done, changes, "images", missing=["windows-x64"], broken=broken)
		for part in ("**2 frame checks changed**", f"1 pixel differs, at ({AT[0]}, {AT[1]}) (of {W}x{H}), on linux-x64, "
				"macos-arm64.", "nothing is known of them: windows-x64", "log says why: hangs (macos-arm64)",
				"same.png</code> with the obtained picture",
				"regions.json</code> says of it.", "![diff](images/linux-x64/whole/diff.png)"):
			assert part in text, f"the comment lacks {part!r}:\n{text}"

		# On the pull request: no comment for no change; one for a change, the same one after, and it says when it is over.
		github = FakeGithub()
		clean = {"linux-x64": 3}
		send = lambda done, changes, sha, missing=(): frame_comment.post(github, done, changes, 7, sha, "https://run",
			"frame-reports", missing)
		assert send(clean, [], "a" * 40) == "no frame changed: no comment" and not github.comments and not github.refs
		send(done, changes, "b" * 40)
		assert len(github.comments) == 1, github.comments
		body = github.comments[0]["body"]
		root = "https://raw.githubusercontent.com/someone/something/frame-reports/"
		linked = {part.split(")")[0][len(root):] for part in body.split("](") if part.startswith(root)}
		assert len(linked) == 6 and linked == set(github.files()), f"{linked} against {set(github.files())}"
		github.race = True
		send(done, changes, "c" * 40)
		assert len(github.comments) == 1 and "cccccccccccc" in github.comments[0]["body"], github.comments
		assert len(github.files()) == 13 and "other.png" in github.files(), sorted(github.files())
		before = github.comments[0]["body"]
		send({}, [], "d" * 40, ["linux-x64"])
		assert github.comments[0]["body"] == before, "a run that got to no check changed the comment"
		send(clean, [], "e" * 40)
		assert len(github.comments) == 1 and "Every frame is the one its check expects" in github.comments[0]["body"]
		print("PASS comment: no change, no comment; a change, one with its pictures on the branch, kept over a push that "
			"came between; then what the next runs say in the same one")
	return 0


if __name__ == "__main__":
	sys.exit(main())
