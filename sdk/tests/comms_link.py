#!/usr/bin/env python3
"""
Name:         comms_link.py
Description:  The PC side of the Action Replay's Comms Link against the native emulator's --comms-link
              (cheviman/saturn-chevoz#317)
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/comms_link.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree. sdk/tests/comms_link exchanges 256 bytes with arp_byte_xchg; this connects to the
headless's --comms-link port, sends them and checks what comes back, which depends on what the disc received. Three
runs: the exchange; the same with one byte of the PC's changed, which the disc must count as one wrong; and nothing on
the PC side, where the disc must stay waiting on STATUS.
"""

import argparse
import re
import socket
import subprocess
import sys
import threading
from pathlib import Path

import framecheck
import sci_project
from sci_out import parse_sci_out

# The program starts near frame 855; 256 exchanges take no frame to speak of.
FRAMES = 1300
BYTES = 256
FIRST_REPLY = 0xA5
REPLY_XOR = 0x5A
# The byte of the second run's that is changed.
CHANGED = 100
TIMEOUT_S = 600
PORT_LINE = re.compile(r"comms link: listening on 127\.0\.0\.1:(\d+)")


def pc_bytes(changed=None):
	out = bytearray((i * 7 + 3) & 0xFF for i in range(BYTES))
	if changed is not None:
		out[changed] ^= 0x01
	return bytes(out)


def replies(sent):
	return bytes([FIRST_REPLY] + [b ^ REPLY_XOR for b in sent[:-1]])


def exchange(run, base, name, send):
	"""Runs the disc with send on the PC side (None: nothing there). (what the Saturn sent, its SCI lines)."""
	out_file = base / f"{name}-sci-out.txt"
	cmd = [str(run.path), str(base / "build" / "comms_link.cue"), str(FRAMES), run.bios, "--cart", "ar",
		"--sci-out", str(out_file)]
	if send is not None:
		cmd += ["--comms-link", "0"]
	process = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace")
	timer = threading.Timer(TIMEOUT_S, process.kill)
	timer.start()
	got = bytearray()
	said = []
	try:
		if send is not None:
			port = None
			for line in process.stderr:
				said.append(line)
				found = PORT_LINE.search(line)
				if found:
					port = int(found.group(1))
					break
			if port is None:
				raise sci_project.ProjectError(f"FAIL {name}: no port said\n{''.join(said)[-2048:]}")
			with socket.create_connection(("127.0.0.1", port), timeout=TIMEOUT_S) as link:
				# The rest of stderr is read on the side, so the run never waits for this to take it.
				reader = threading.Thread(target=lambda: said.extend(process.stderr), daemon=True)
				reader.start()
				link.sendall(send)
				while True:
					data = link.recv(4096)
					if not data:
						break
					got += data
				reader.join()
		else:
			said.extend(process.stderr)
		if process.wait() != 0:
			raise sci_project.ProjectError(f"FAIL {name}: exit {process.returncode}\n{''.join(said)[-2048:]}")
	finally:
		timer.cancel()
		if process.poll() is None:
			process.kill()
	text = bytes(b for (_, cpu, _, b) in parse_sci_out(out_file) if cpu == "master")
	return bytes(got), text.decode("ascii", errors="replace").splitlines()


def main():
	parser = argparse.ArgumentParser(description="The Comms Link's PC side (cheviman/saturn-chevoz#317).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"comms_link: {e}")
		return 2
	if run.kind != "native":
		print("comms_link: --comms-link is the native emulator's (chevoz_headless)")
		return 2

	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-comms-link-")
		sci_project.build(entries, Path(__file__).resolve().parent / "comms_link", base)
		whole = exchange(run, base, "exchange", pc_bytes())
		changed = exchange(run, base, "changed", pc_bytes(CHANGED))
		alone = exchange(run, base, "alone", None)
	except (sci_project.ProjectError, OSError) as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	checks = [
		("the disc got the 256 bytes sent", f"comms: exchanged {BYTES} wrong 0" in whole[1]),
		("the PC got the 256 replies to them", whole[0] == replies(pc_bytes())),
		("control, one byte changed: the disc counts it", f"comms: exchanged {BYTES} wrong 1" in changed[1]),
		("control, one byte changed: the replies follow it", changed[0] == replies(pc_bytes(CHANGED))),
		("control, nothing on the PC side: the disc waits", "comms: waiting" in alone[1] and
			"comms: done" not in alone[1]),
	]
	for name, ok in checks:
		print(f"{'ok  ' if ok else 'FAIL'} {name}")
	failed = sum(not ok for _, ok in checks)
	print("PASS" if failed == 0 else f"FAIL {failed} (the PC got {len(whole[0])} and {len(changed[0])} bytes)")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
