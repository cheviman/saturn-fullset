#!/usr/bin/env python3
"""
Name:         net_disc.py
Description:  libnet (#47) on the native emulator: the disc tests/net_guest alone, over its loopback, and two of it, of
              the echo sample and of the two-console Pong, joined by their SCIs. Prints what each said, with the costs in cycles
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

    py sdk/tests/net_disc.py <the sdk's build folder> [--alone] [--rate-apart] [the emulator's options]

It needs the headless's --sci-link (cheviman/saturn-chevoz#348) and the targets net_guest_disc,
net_guest_apart_disc, net_echo_disc and net_pong_script_disc.

--rate-apart is the control: one of the two machines is a build with another rate (net_guest_apart), so that the link must
not come up. What this doesn't say: the emulator's line has no noise, a character arrives a scanline late, and nothing here
says what the console's cable carries.
"""

import argparse
import pathlib
import socket
import subprocess
import sys
import tempfile
import time

import framecheck

# The program starts at about frame 855 (#832), and each ends within 700 more, the wait for an end that isn't there in it.
ALONE_FRAMES = 1600
GUEST_FRAMES = 1800
LINK_FRAMES = 2100
LIMIT = 900


def port_free():
	with socket.socket() as s:
		s.bind(("127.0.0.1", 0))
		return s.getsockname()[1]


def command(run, cue, frames, out, extra):
	line = [str(run.path), str(cue), str(frames), run.bios, "--mednafen-debug", str(out)]
	if getattr(run, "drive", None) and "--drive" not in extra:
		line += ["--drive", run.drive]
	return line + extra


def said(path):
	return path.read_text(encoding="ascii", errors="replace").splitlines() if path.is_file() else []


def run_all(run, cues, frames, folder):
	"""One machine, or two joined. What each one said."""
	port = port_free()
	outs, processes = [], []
	for i, cue in enumerate(cues):
		extra = [] if len(cues) == 1 else ["--sci-link", "%s:%d" % (("listen", "connect")[i], port)]
		outs.append(folder / ("said%d.txt" % i))
		# The same disc in two machines started at once is the same machine twice, down to the number each draws, and no two
		# consoles are: the second one's drive is an ODE, which starts the program sooner.
		if i == 1:
			extra += ["--drive", "ode"]
		processes.append(subprocess.Popen(command(run, cue, frames, outs[-1], extra), stdout=subprocess.DEVNULL,
			stderr=subprocess.PIPE, text=True, errors="replace"))
		if i == 0 and len(cues) == 2:
			time.sleep(1)
	errors = []
	try:
		for p in processes:
			errors.append(p.communicate(timeout=LIMIT)[1])
	finally:
		for p in processes:
			if p.poll() is None:
				p.kill()
	return [said(o) for o in outs], errors


def judge(name, lines, last, errors):
	good = True
	for line in lines:
		print("     %s: %s" % (name, line))
		good = good and not line.startswith("FAIL")
	if not lines or lines[-1] != last:
		print("FAIL %s didn't get to \"%s\": %s" % (name, last, errors.splitlines()[-1:]))
		good = False
	return good


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=pathlib.Path)
	parser.add_argument("--alone", action="store_true", help="the loopback and the costs, with one machine")
	parser.add_argument("--only", choices=("guest", "echo", "pong"), help="one of the pairs")
	parser.add_argument("--rate-apart", action="store_true", help="the control: two rates, no link")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.exit(str(e))

	guest = args.build / "tests/net_guest/net_guest.cue"
	apart = args.build / "tests/net_guest/net_guest_apart.cue"
	echo = args.build / "samples/net_echo/net_echo.cue"
	pong = args.build / "samples/net_pong/net_pong_script.cue"
	good = True

	with tempfile.TemporaryDirectory() as folder:
		folder = pathlib.Path(folder)
		if args.alone:
			lines, errors = run_all(run, [guest], ALONE_FRAMES, folder)
			good = judge("alone", lines[0], "end", errors[0])
		elif args.rate_apart:
			lines, errors = run_all(run, [guest, apart], GUEST_FRAMES, folder)
			for i in range(2):
				good = judge("machine %d" % i, lines[i], "end", errors[i]) and good
				if "info no other end" not in lines[i]:
					print("FAIL the link came up with two rates")
					good = False
		else:
			if args.only in (None, "guest"):
				lines, errors = run_all(run, [guest, guest], GUEST_FRAMES, folder)
				for i in range(2):
					good = judge("machine %d" % i, lines[i], "end", errors[i]) and good
					if "ok no character was lost" not in lines[i]:
						print("FAIL machine %d had no link" % i)
						good = False
			if args.only in (None, "echo"):
				lines, errors = run_all(run, [echo, echo], LINK_FRAMES, folder)
				for i in range(2):
					good = judge("echo %d" % i, lines[i], "echo: 0", errors[i]) and good
			if args.only in (None, "pong"):
				lines, errors = run_all(run, [pong, pong], LINK_FRAMES, folder)
				states = []
				for i in range(2):
					good = judge("pong %d" % i, lines[i], "end", errors[i]) and good
					states += [line for line in lines[i] if line.startswith("state ")]
				# Two zeros are alike too, and so are two matches in which nothing was guessed wrong.
				again = [int(line.split()[2]) for said_by in lines for line in said_by if line.startswith("info again ")]
				if sum(again) == 0:
					print("FAIL no frame was played again: nothing was proved")
					good = False
				if len(states) != 2 or states[0] != states[1] or states[0].startswith("state 00000000"):
					print("FAIL the two matches: %s" % states)
					good = False

	print("ok   net_disc" if good else "FAIL net_disc")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
