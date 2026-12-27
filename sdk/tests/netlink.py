#!/usr/bin/env python3
"""
Name:         netlink.py
Description:  libnet's NetLink modem (cheviman/saturn-chevoz#355, #47) on the native emulator: the disc tests/netlink_guest
              calls a provider on the PC (tests/net/isp_server.c), brings PPP up and exchanges bytes over TCP, at
              28,800 bit/s with no lag and with 100 ms; with no modem in the slot; with nobody listening; and with the
              provider hanging up mid-way
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

    py sdk/tests/netlink.py <the sdk's build folder> <isp_server> [--only CASE] [--wrong] [the emulator's options]

It needs the headless's --cart netlink and --modem-line (cheviman/saturn-chevoz#355), the target netlink_guest_disc, and
isp_server, built with the PC's compiler (cmake -S sdk/tests/net -B build/net).

--wrong is the control: the provider gives one byte back wrong, so the run must fail. What this doesn't say: the driver and
the emulator's modem are made from the same public sources, so neither says what a console's modem does.
"""

import argparse
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading

import framecheck

# The program starts at about frame 855 (#832). A call, PPP and 8 KB each way at 28,800 bit/s are some 400 more.
FRAMES = 2400
LIMIT = 900
LAG_MS = 100
HANGUP_AFTER = 3000
WRONG_BYTE = 5000

# Each case: whether the slot has the modem, whether somebody answers, the line's lag, the provider's options, and the
# lines the program and the provider must say.
CASES = {
	"plain": (True, True, 0, [], ["ok PPP is up", "ok every byte came back", "ok each one as the server changes it",
		"ok PPP closed", "ok hung up"], "the caller"),
	"lag": (True, True, LAG_MS, [], ["ok PPP is up", "ok every byte came back", "ok each one as the server changes it",
		"ok PPP closed", "ok hung up"], "the caller"),
	"nomodem": (False, False, 0, [], ["info no modem in the slot"], None),
	"nobody": (True, False, 0, [], ["info no carrier"], None),
	"hangup": (True, True, 0, ["--hangup-after", str(HANGUP_AFTER)], ["ok PPP is up", "ok PPP says the call was lost",
		"ok the modem says no carrier"], "hung up"),
}


def port_free():
	with socket.socket() as s:
		s.bind(("127.0.0.1", 0))
		return s.getsockname()[1]


def case_run(run, cue, server, name, wrong, folder):
	modem, answered, lag, options, expected, end = CASES[name]
	out = folder / (name + ".txt")
	said = []
	provider = None
	reader = None
	port = port_free()

	if answered:
		extra = ["--wrong", str(WRONG_BYTE)] if wrong else []
		provider = subprocess.Popen([str(server)] + options + extra, stdout=subprocess.PIPE, text=True, errors="replace")
		first = provider.stdout.readline().split()
		if len(first) != 2 or first[0] != "port":
			provider.kill()
			print("FAIL %s: the provider didn't start: %s" % (name, first))
			return False
		port = int(first[1])
		reader = threading.Thread(target=lambda: said.extend(line.rstrip() for line in provider.stdout))
		reader.start()

	line = [str(run.path), str(cue), str(FRAMES), run.bios, "--mednafen-debug", str(out)]
	if getattr(run, "drive", None):
		line += ["--drive", run.drive]
	if modem:
		line += ["--cart", "netlink", "--modem-line", str(port), "--modem-lag", str(lag)]
	else:
		line += ["--cart", "none"]

	good = True
	try:
		done = subprocess.run(line, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace",
			timeout=LIMIT)
		if provider is not None:
			provider.wait(timeout=30)
			reader.join()
	finally:
		if provider is not None and provider.poll() is None:
			provider.kill()

	lines = out.read_text(encoding="ascii", errors="replace").splitlines() if out.is_file() else []
	for text in lines:
		print("     %s: %s" % (name, text))
		good = good and not text.startswith("FAIL")
	for text in said:
		print("     %s, provider: %s" % (name, text))
		good = good and not text.startswith("FAIL")
	for text in expected:
		if text not in lines:
			print("FAIL %s: the program didn't say \"%s\"" % (name, text))
			good = False
	if not lines or lines[-1] != "end":
		print("FAIL %s: the program didn't get to its end: %s" % (name, done.stderr.splitlines()[-1:]))
		good = False
	if end is not None and not any(text.startswith("done ") and end in text for text in said):
		print("FAIL %s: the provider didn't end with \"%s\"" % (name, end))
		good = False
	print("%s %s" % ("ok  " if good else "FAIL", name))
	return good


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=pathlib.Path)
	parser.add_argument("server", type=pathlib.Path, help="isp_server, built from tests/net")
	parser.add_argument("--only", choices=tuple(CASES), help="one of the cases")
	parser.add_argument("--wrong", action="store_true", help="the control: a wrong byte from the provider, which must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.exit(str(e))

	cue = args.build / "tests/netlink_guest/netlink_guest.cue"
	names = [args.only] if args.only else ["plain"] if args.wrong else list(CASES)
	with tempfile.TemporaryDirectory() as folder:
		results = [case_run(run, cue, args.server.resolve(), name, args.wrong, pathlib.Path(folder)) for name in names]

	print("ok   netlink" if all(results) else "FAIL netlink")
	return 0 if all(results) else 1


if __name__ == "__main__":
	sys.exit(main())
