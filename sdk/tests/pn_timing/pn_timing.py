# Name:         pn_timing.py
# Description:  #648's probe: runs the pn_timing disc on an emulator at one frame in the middle of each page,
#               reads which NBGs were drawn (the block in column k is drawn when every dot inside it has the
#               hue of NBG k), and says per case and column whether the block was drawn beside what two rules
#               predict: the any-timing rule (the native's before #648: a bank holds pattern names when any
#               timing of it has a command 0..3 of an NBG that is on; NBG k is lost when one of its pattern name
#               reads is in an A bank a and both a and a + 2 hold pattern names) and the same-timing rule (the
#               native's since, as the console's second disc showed it: at a timing where both banks of a pair
#               have a command 0..3 of an NBG that is on, the A bank's screen draws nothing and the B bank's
#               reads at the OR of the two pages' offsets, drawing the block of the page there). The controls
#               are judged always (cases whose KNOWN is not -1: the console's answer where it is already known),
#               the rule only with --rule. With --png, classify the given frames instead of running an emulator
#               (for Mednafen's frames, whose case is read from the marker).
# Version:      0.2.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos
#
#   py sdk/tests/pn_timing/pn_timing.py build/sdk/tests/pn_timing/pn_timing.cue
#   py sdk/tests/pn_timing/pn_timing.py build/sdk/tests/pn_timing/pn_timing.cue --rule same

import argparse
import collections
import concurrent.futures
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck

HERE = pathlib.Path(__file__).resolve().parent
# The dots left out at each edge of a box before reading it, so an off-by-one edge doesn't count.
INSET = 2
BANKS = ("A0", "A1", "B0", "B1")
TIMINGS = 8
NBGS = 4
# A marker square is lit when each of its channels is brighter than this.
MARK_LIT = 128
# A dot is dark when its brightest channel is below this (the background of the screen).
DARK_MAX = 32
# The hue of a dot: bit 2 red, bit 1 green, bit 0 blue, each channel at or above this.
HUE_CHANNEL = 64
# The VDP2 registers the dump holds, as byte offsets into vdp2-regs.bin (big-endian 16-bit).
REG_RAMCTL = 0x0E
REG_CYC_L = 0x10
REG_CYC_U = 0x12
REG_BGON = 0x20
RAMCTL_VALUE = 0x0300
# The most common colours an "other" block names, with their counts.
DETAIL_COUNT = 6
# A bank's pair partner: A0 (0) with B0 (2), A1 (1) with B1 (3) (ST-058-R2 p. 33).
PAIR_OTHER = 2
# main.c's pages: NBG k's 64 x 64 two-word pattern names at (k + 1) x PAGE_BYTES of its bank (its PAGE_OFFSET).
PAGE_BYTES = 64 * 64 * 4


def page_offset(k):
	"""Where main.c puts NBG k's page in a bank."""
	return PAGE_BYTES * (k + 1)


def defines():
	"""pn_timing.h's #define PN_TIMING_<NAME> <value> lines, as a dict without the prefix: ints as int, strings
	without the quotes."""
	values = {}
	for line in (HERE / "pn_timing.h").read_text(encoding="utf-8").splitlines():
		m = re.match(r'#define\s+PN_TIMING_(\w+)\s+(?:"([^"]*)"|(-?\d+|0x[0-9A-Fa-f]+[UuLl]*))\s*$', line)
		if not m:
			continue
		name, text = m.group(1), m.group(2)
		if text is not None:
			values[name] = text
		else:
			v = m.group(3)
			if v.lstrip("-").startswith("0x"):
				values[name] = int(re.sub(r"[UuLl]+$", "", v), 0)
			else:
				values[name] = int(v)
	return values


def cases(d):
	"""The cases of the disc, one dict each: n, name, the four cycle pattern words, the NBGs on, the console's
	answer."""
	out = []
	for n in range(1, d["CASES"] + 1):
		p = "CASE%d_" % n
		out.append({"n": n, "name": d[p + "NAME"],
		            "words": [d[p + w] for w in ("A0", "A1", "B0", "B1")],
		            "on": d[p + "ON"], "known": d[p + "KNOWN"]})
	return out


def nibble(word, t):
	"""Timing t (0..7) of a cycle pattern word: its top nibble is T0 (Table 3.5 p. 40)."""
	return (word >> (28 - 4 * t)) & 0xF


def decode(words):
	"""For each NBG k, its reads as (bank, timing): "pn" the pattern name reads (command 0..3) and "cg" the
	character reads (command 4..7), banks 0..3 then timings 0..7 in that order."""
	out = [{"pn": [], "cg": []} for _ in range(NBGS)]
	for b in range(len(BANKS)):
		for t in range(TIMINGS):
			c = nibble(words[b], t)
			if c < 4:
				out[c]["pn"].append((b, t))
			elif c < 8:
				out[c - 4]["cg"].append((b, t))
	return out


def holds_pattern_names(words, b, on):
	"""Whether bank b has a command 0..3 of an NBG that is on at any timing: the any-timing rule's "holds pattern names"."""
	return any(nibble(words[b], t) < 4 and (on >> nibble(words[b], t)) & 1 for t in range(TIMINGS))


def partner(case, names, k):
	"""The NBG that is on and reads its pattern names at the same timing in the other bank of NBG k's pair
	(A0/B0, A1/B1), or None."""
	for b, t in names[k]["pn"]:
		for j in range(NBGS):
			if j != k and (case["on"] >> j) & 1 and (b ^ PAIR_OTHER, t) in names[j]["pn"]:
				return j
	return None


def predict(case):
	"""(any, same, unknown): the columns drawn under each rule (bit k column k, where NBG k's page has its
	block), and the columns the same rule can't tell. The any-timing rule: an NBG that is on draws its own
	block unless it loses its pattern names. The same-timing rule as the console showed it (#648): the A
	bank's screen of a same-timing pair draws nothing, the B bank's reads its pattern names at the OR of the
	two pages' offsets in its own bank, and draws the block of the page there: NBG j's when this case wrote
	NBG j's page in that bank (main.c puts it in the bank of j's first pattern name read, or in bank 0), an
	unknown one when an earlier case did, none at an offset no page has."""
	words, on = case["words"], case["on"]
	names = decode(words)
	any_mask = on
	same_mask = unknown = 0
	for k in range(NBGS):
		if not (on >> k) & 1:
			continue
		for a in (0, 1):
			if any(b == a for b, _ in names[k]["pn"]) and holds_pattern_names(words, a, on) \
			   and holds_pattern_names(words, a + PAIR_OTHER, on):
				any_mask &= ~(1 << k)
		if not names[k]["pn"]:
			continue
		bank = names[k]["pn"][0][0]
		other = partner(case, names, k)
		offset = page_offset(k)
		if other is not None:
			if bank < PAIR_OTHER:
				continue
			offset |= page_offset(other)
		j = next((j for j in range(NBGS) if page_offset(j) == offset), None)
		if j is None:
			continue
		page_bank = names[j]["pn"][0][0] if names[j]["pn"] else 0
		if page_bank == bank:
			same_mask |= 1 << j
		else:
			unknown |= 1 << j
	return any_mask, same_mask, unknown


def has_pair(case):
	"""Whether two NBGs that are on read pattern names at the same timing in the two banks of a pair."""
	names = decode(case["words"])
	return any(partner(case, names, k) is not None for k in range(NBGS) if (case["on"] >> k) & 1)


def case_of(d, w, rgba):
	"""The case the marker shows: the case whose square is lit (every channel above MARK_LIT) less one, -1 when
	none."""
	lit = 0
	for m in range(d["CASES"]):
		x = d["MARK_X"] + m * d["MARK_PITCH"] + d["MARK_SIDE"] // 2
		y = d["MARK_Y"] + d["MARK_SIDE"] // 2
		k = (y * w + x) * 4
		if rgba[k] > MARK_LIT and rgba[k + 1] > MARK_LIT and rgba[k + 2] > MARK_LIT:
			lit += 1
	return lit - 1


def hue(rgb):
	"""The hue of a colour: bit 2 red, bit 1 green, bit 0 blue, each channel at or above HUE_CHANNEL."""
	h = 0
	for bit, v in ((2, rgb[0]), (1, rgb[1]), (0, rgb[2])):
		if v >= HUE_CHANNEL:
			h |= 1 << bit
	return h


def classify(d, w, rgba, k):
	"""The block of NBG k as (state, detail): "drawn" (every dot of its hue and exactly two colours), "empty"
	(every dot dark), "lines" (dark dots and dots of the hue of the character at VRAM address 0, some of the
	latter), else "other" with the most common colours and their counts."""
	count = collections.Counter()
	x0 = d["BLOCK_LEFT"] + k * d["BLOCK_PITCH"]
	for yy in range(d["BLOCK_Y"] + INSET, d["BLOCK_Y"] + d["BLOCK_H"] - INSET):
		for xx in range(x0 + INSET, x0 + d["BLOCK_W"] - INSET):
			i = (yy * w + xx) * 4
			count[(rgba[i], rgba[i + 1], rgba[i + 2])] += 1
	want = d["HUE_NBG%d" % k]
	if len(count) == 2 and all(hue(c) == want for c in count):
		return "drawn", ""
	if all(max(c) < DARK_MAX for c in count):
		return "empty", ""
	if all(max(c) < DARK_MAX or hue(c) == d["HUE_ZERO"] for c in count) \
	   and any(hue(c) == d["HUE_ZERO"] for c in count):
		return "lines", ""
	top = ", ".join("%s x%d" % (c, n) for c, n in count.most_common(DETAIL_COUNT))
	return "other", top


def read_dump(dump_dir, case):
	"""The faults of the dump's registers against the case: RAMCTL, the four banks' cycle pattern words and BGON,
	vdp2-regs.bin's big-endian 16-bit registers at their byte offsets."""
	path = pathlib.Path(dump_dir) / "vdp2-regs.bin"
	if not path.is_file():
		return []
	data = path.read_bytes()
	word = lambda off: (data[off] << 8) | data[off + 1]
	faults = []
	if word(REG_RAMCTL) != RAMCTL_VALUE:
		faults.append("RAMCTL reads 0x%04X, the case's 0x%04X" % (word(REG_RAMCTL), RAMCTL_VALUE))
	for b in range(len(BANKS)):
		l, u = word(REG_CYC_L + 4 * b), word(REG_CYC_U + 4 * b)
		if l != case["words"][b] >> 16 or u != case["words"][b] & 0xFFFF:
			faults.append("%s reads 0x%04X 0x%04X, the case's 0x%04X 0x%04X" %
			              (BANKS[b], l, u, case["words"][b] >> 16, case["words"][b] & 0xFFFF))
	if word(REG_BGON) & 0x0F != case["on"]:
		faults.append("BGON reads 0x%04X, the case's NBGs on 0x%02X" % (word(REG_BGON), case["on"]))
	return faults


def read_pattern_names(reads, first_frame):
	"""The pattern name reads of a run's --vdp2-reads file from first_frame on (the page read: the file has every
	page of the run before it): its lines that contain "pattern-name-bank", without the frame number before the
	first space, in order and without repeats."""
	path = pathlib.Path(reads)
	if not path.is_file():
		return []
	seen, out = set(), []
	for line in path.read_text(encoding="utf-8").splitlines():
		frame, _, text = line.partition(" ")
		if "pattern-name-bank" not in text or not frame.isdigit() or int(frame) < first_frame:
			continue
		if text not in seen:
			seen.add(text)
			out.append(text)
	return out


def run_one(d, run, cue, out, i):
	"""One case's run: (code, png, dump, reads, stderr), the dump's folder made and the native asked for its
	pattern name reads."""
	frames = d["FRAMES_FIRST"] + i * d["FRAMES_STEP"]
	png = out / ("%s.f%d.png" % (cue.stem, frames))
	dump = out / ("%s.f%d.dump" % (cue.stem, frames))
	dump.mkdir(parents=True, exist_ok=True)
	reads = out / ("%s.f%d.reads.txt" % (cue.stem, frames))
	code, _, stderr = framecheck.run_emulator(run, cue, frames, png, dump_dir=dump,
		extra_args=["--vdp2-reads", reads] if run.kind == "native" else None)
	return code, png, dump, reads, stderr


def mask_list(mask):
	"""The NBGs of a mask, "N1 N2", "-" when there are none."""
	return " ".join("N%d" % k for k in range(NBGS) if (mask >> k) & 1) or "-"


def reads_of(names, k, key):
	"""One NBG's reads of one kind (key "pn" or "cg") as "A1 T2" (bank then timings, several banks joined by
	"; "), "-" when it has none."""
	reads = names[k][key]
	if not reads:
		return "-"
	return "; ".join("%s T%s" % (BANKS[b], ",".join(str(t) for bb, t in reads if bb == b))
	                 for b in range(len(BANKS)) if any(bb == b for bb, _ in reads))


def main():
	parser = argparse.ArgumentParser(description="Run the pn_timing disc and say, per case and NBG, whether its block was drawn.")
	parser.add_argument("cue", help="pn_timing.cue")
	parser.add_argument("--out", metavar="DIR", help="where the frames go (default: beside the disc)")
	parser.add_argument("--jobs", type=int, default=4, metavar="N", help="the runs at once (default 4)")
	parser.add_argument("--rule", choices=("any", "same"), help="judge every case as the %s rule predicts" % "any or same")
	parser.add_argument("--png", action="append", metavar="FILE", help="classify this frame instead of running the emulator")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	d = defines()
	all_cases = cases(d)
	cue = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else cue.parent
	out.mkdir(parents=True, exist_ok=True)
	faults = []

	runs = []
	if args.png:
		runs = [(None, pathlib.Path(p), None, None, "") for p in args.png]
	else:
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print("FAIL %s" % e)
			return 2
		with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
			runs = list(pool.map(lambda i: run_one(d, run, cue, out, i), range(d["CASES"])))
	for code, png, dump, reads, stderr in runs:
		# --png's frames have no exit code: only the file must be there.
		if (code is not None and code != 0) or not png.is_file():
			print("FAIL the emulator wrote no frame %s (exit %s): %s" % (png, code, stderr.strip()[-400:]))
			return 1

	# The frames of each case, in the order given. With --png a page has many: the one in the middle is read, away
	# from the frames around a case change, when the display is off while the pages are written.
	frames_of = collections.defaultdict(list)
	for png, dump, reads in ((r[1], r[2], r[3]) for r in runs):
		w, h, rgba = framecheck.read_rgba(str(png))
		c = case_of(d, w, rgba)
		if c < 0 or c >= d["CASES"]:
			# Before the program's first page (the BIOS) no marker is lit: only an emulator run must show one.
			if not args.png:
				faults.append("frame %s: no case marker lit" % png)
			continue
		frames_of[c].append((png, dump, reads, w, rgba))
	seen = {}
	for c in sorted(frames_of):
		seen[c] = frames_of[c][len(frames_of[c]) // 2]
		print("frame %s: case %d (%s), %d frames of it" % (seen[c][0], c + 1, all_cases[c]["name"], len(frames_of[c])))

	observed = {}
	names_by_case = {}
	reads_by_case = {}
	states_by_case = {}
	for c, (png, dump, reads, w, rgba) in sorted(seen.items()):
		case = all_cases[c]
		names_by_case[c] = decode(case["words"])
		if dump is not None:
			faults.extend("case %d %s: %s" % (c + 1, case["name"], f) for f in read_dump(dump, case))
		# Each case is read in its own frame.
		states_by_case[c] = [classify(d, w, rgba, k) for k in range(NBGS)]
		mask = 0
		for k in range(NBGS):
			state, detail = states_by_case[c][k]
			if state == "drawn":
				mask |= 1 << k
			# A B screen of a same-timing pair draws another page (#648): an off NBG's column may hold it.
			if not (case["on"] >> k) & 1 and state != "empty" and not has_pair(case):
				faults.append("case %d NBG%d is off but its block is %s %s" % (c + 1, k, state, detail))
		observed[c] = mask
		if reads is not None:
			# The quarter page before the frame read: FRAMES_* sit near the middle of a page, so it is all that page.
			frames = int(re.search(r"\.f(\d+)\.reads\.txt$", str(reads)).group(1))
			lines = read_pattern_names(reads, frames - d["PAGE_FRAMES"] // 4)
			if lines:
				reads_by_case[c] = lines

	for c, case in enumerate(all_cases):
		if c not in seen:
			faults.append("case %d not seen: move PN_TIMING_FRAMES_*" % (c + 1))
			continue
		if case["known"] != -1 and observed[c] != case["known"]:
			faults.append("case %d (%s): drawn %s, the console drew %s" %
			              (c + 1, case["name"], mask_list(observed[c]), mask_list(case["known"])))
		if args.rule:
			any_mask, same_mask, unknown = predict(case)
			want, free = (any_mask, 0) if args.rule == "any" else (same_mask, unknown)
			if observed[c] & ~free != want & ~free:
				faults.append("case %d (%s): drawn %s, the %s rule gives %s" %
				              (c + 1, case["name"], mask_list(observed[c]), args.rule, mask_list(want)))

	print()
	print("| case | name | NBG | on | pattern names | characters | seen | any timing | same timing | console |")
	print("|---|---|---|---|---|---|---|---|---|---|")
	for c, case in enumerate(all_cases):
		any_mask, same_mask, unknown = predict(case)
		names = names_by_case.get(c)
		for k in range(NBGS):
			on = "on" if (case["on"] >> k) & 1 else "off"
			if c in seen:
				state, detail = states_by_case[c][k]
				seen_text = state if not detail else "%s (%s)" % (state, detail)
			else:
				seen_text = "-"
			any_text = "off" if on == "off" else ("drawn" if (any_mask >> k) & 1 else "lost")
			same_text = ("drawn" if (same_mask >> k) & 1 else "?" if (unknown >> k) & 1
			             else "off" if on == "off" else "lost")
			console = "?" if case["known"] == -1 else ("drawn" if (case["known"] >> k) & 1 else "lost")
			print("| %d | %s | N%d | %s | %s | %s | %s | %s | %s | %s |" %
			      (c + 1, case["name"], k, on,
			       reads_of(names, k, "pn") if names else "-",
			       reads_of(names, k, "cg") if names else "-",
			       seen_text, any_text, same_text, console))
	print()
	for c, lines in sorted(reads_by_case.items()):
		print("case %d: %s" % (c + 1, "; ".join(lines)))
	for f in faults:
		print("FAIL %s" % f)
	if faults:
		return 1
	print("PASS every case seen, the controls as the console drew them%s" %
	      ("; every case as the %s rule" % args.rule if args.rule else ""))
	return 0


if __name__ == "__main__":
	sys.exit(main())
