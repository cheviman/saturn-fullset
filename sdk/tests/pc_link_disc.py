#!/usr/bin/env python3
"""
Name:         pc_link_disc.py
Description:  The PC link (#1076) on the native emulator: this program is the PC. It writes memory, runs a program and reads
              back what that one wrote and logged (#1080), damages what goes by, and says which rates each way of receiving keeps up with
Version:      0.4.0
Created:      27-12-2026
Modified:     29-12-2026 (0.4.0: --rates fails on every rate the server takes that loses, with padded programs, #1215; 0.3.0: reception by DMA, #1081), 28-12-2026 (0.2.1: Server takes more of the emulator's arguments, #1090), 27-12-2026
Author:       Sebastian Toyos

    py sdk/tests/pc_link_disc.py <repository's build of the sdk> [--rates] [the emulator's options]

It needs the headless's --sci-port (cheviman/saturn-chevoz#348) and the discs samples/pc_link and tests/pc_link_guest. The
bytes are docs/pc-link.md's, written here again.

What this doesn't say: the emulator's line has no noise and its rate is the SCI's own, so a cable's losses, a rate a
little off and which connector the line is on are the console's to say (#92).
"""

import argparse
import pathlib
import socket
import struct
import subprocess
import sys
import threading
import time

import framecheck

DOWNLOAD, UPLOAD, EXECUTE, INFO, LOG_READ = 1, 2, 6, 0x40, 0x43
OK, CHECK, LINE, ADDRESS = 0, 1, 2, 3
PROGRAM = 0x06004000
VRAM = 0x25E40000
# tests/pc_link_guest/main.c's
REQUEST, REQUEST_MAGIC = 0x00200000, 0x50434C4B
COUNTER, BLOCK, BLOCK_SIZE = 0x00200100, 0x00200200, 0x2000
LOG_SIZE = 0x1000
POLL, WIDE, LOG, RETURN, DMA, SMALL, TAKEN, STEAL = 1, 2, 4, 8, 16, 32, 64, 128
STATS, TAKEN_AT, STOLEN_AT = 0x00200180, REQUEST + 56, REQUEST + 60
ASSET_SIZE, ASSET_LAYOUT, ASSET_COMMAND = 0x200, 0x4E313038, 0x42
ERROR_DMAC = 8
ERROR_RATE = 1
UPLOADS = 4	# of 16 KB, at each rate near the fastest an interrupt takes: one upload alone may miss a V blank
FRAMES = 10000000
# The server gives a command up 2 seconds after the last byte; the PC waits for more than that of the emulator's time
WAIT = 120.0

CLOCK, CLOCK_WIDE = 26874100, 28636400
failures = []


TRIES = 8	# tools/janus/link.c's 4 for each of two transfers


def check(ok, name, why=""):
	print(("ok   " if ok else "FAIL ") + name + ("" if ok else ": " + str(why)), flush=True)
	if not ok:
		failures.append(name)
	return ok


def crc(data, value=0):
	for byte in data:
		value ^= byte
		for _ in range(8):
			value = ((value << 1) ^ 0x07) & 0xFF if value & 0x80 else value << 1
	return value


def noise(size, seed):
	"""tests/pc_link_guest/main.c's block."""
	out = bytearray()
	for _ in range(size):
		seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
		out.append(seed >> 24)
	return bytes(out)


class Silence(Exception):
	pass


class Server:
	"""The emulator with a disc, and its serial line."""

	def __init__(self, run, cue, extra=()):
		command = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-port", "master:0", *extra]
		if getattr(run, "drive", None):
			command += ["--drive", run.drive]
		self.process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace")
		self.port, self.said = None, []
		self.wait = WAIT
		threading.Thread(target=self._listen, daemon=True).start()
		end = time.monotonic() + WAIT
		while self.port is None and self.process.poll() is None and time.monotonic() < end:
			time.sleep(0.01)
		if self.port is None:
			self.close()
			raise RuntimeError("no serial port: this headless has no --sci-port?\n" + "".join(self.said[-5:]))
		self.connect()

	def connect(self):
		"""The port takes one program at a time: another's, once this one's link is closed."""
		self.link = socket.create_connection(("127.0.0.1", self.port), timeout=WAIT)

	def _listen(self):
		for line in self.process.stderr:
			self.said.append(line)
			if line.startswith("SCI: ") and "listening" in line:
				self.port = int(line.split()[-1].rsplit(":", 1)[1])

	def close(self):
		if self.process.poll() is None:
			self.process.kill()
		self.process.wait()

	def send(self, data):
		self.link.sendall(data)

	def take(self, size, wait=None):
		out = b""
		self.link.settimeout(wait or self.wait)
		try:
			while len(out) < size:
				piece = self.link.recv(size - len(out))
				if not piece:
					raise Silence("the emulator closed the line")
				out += piece
		except socket.timeout:
			raise Silence("%d bytes of %d" % (len(out), size)) from None
		except ConnectionError as e:
			time.sleep(1)
			raise RuntimeError("the emulator ended (%s): %s\n%s" % (self.process.poll(), e, "".join(self.said[-8:]))) from None
		return out

	def drain(self, wait):
		"""What comes by itself until `wait` seconds pass with nothing."""
		out = b""
		self.link.settimeout(wait)
		try:
			while True:
				piece = self.link.recv(4096)
				if not piece:
					return out
				out += piece
		except socket.timeout:
			return out

	def info(self, wait=None):
		self.send(struct.pack(">BII", INFO, 0, 0))
		reply = self.take(11, wait)
		if reply[:3] != b"\x00\x08\x01" or crc(reply[2:10]) != reply[10]:
			raise Silence("not an INFO: " + reply.hex())
		return struct.unpack(">I", reply[6:10])[0]

	def ready(self):
		"""Until a server answers: before that there is none, or a log at another rate."""
		end = time.monotonic() + 120
		wait = 0.3
		while time.monotonic() < end:
			self.drain(wait)
			try:
				return self.info(1.0)
			except Silence:
				# A server out of step wants 2 of its own seconds of quiet, and a loaded PC's emulator is slower than a console.
				wait = min(wait * 1.5, 10)
		raise RuntimeError("no server answered")

	def message(self, command, address, data):
		head = struct.pack(">BII", command, address, len(data))
		if command == EXECUTE:
			head += bytes(4)
		return head + data + bytes([crc(data)])

	def upload(self, address, data, command=UPLOAD, wait=None):
		self.send(self.message(command, address, data))
		return self.take(1, wait)[0]

	def download(self, address, size, wait=None):
		self.send(struct.pack(">BII", DOWNLOAD, address, size))
		reply = self.take(size + 1, wait)
		if crc(reply[:-1]) != reply[-1]:
			raise Silence("a download's check")
		return reply[:-1]

	def log(self, position, room=2048):
		"""The log's next bytes, and the position after them."""
		self.send(struct.pack(">BII", LOG_READ, position, room))
		head = self.take(9)
		first, count = struct.unpack(">II", head[1:])
		if head[0] != OK or count > room:
			raise Silence("not a LOG: " + head.hex())
		reply = self.take(count + 1)
		if crc(head[1:] + reply[:-1]) != reply[-1]:
			raise Silence("a LOG's check")
		return reply[:-1], first + count


def rate_near(clock, divisor):
	return clock // (128 * divisor)


def program_start(server, program, seed, rate, flags):
	"""tests/pc_link_guest run by the server that is there; the rate its own says it has, 0 if it isn't there."""
	server.upload(REQUEST, struct.pack(">IIIIII", REQUEST_MAGIC, seed, rate, flags, 0xFF, 0))
	status = server.upload(PROGRAM, program, EXECUTE)
	if status != OK:
		return 0
	server.ready()
	magic, _, _, _, result, real = struct.unpack(">6I", server.download(REQUEST, 24))
	return real if (magic, result) == (REQUEST_MAGIC, 0) else 0


def counts(server):
	"""How far the slave of tests/pc_link_guest counts between two reads."""
	first = server.download(COUNTER, 4)
	return struct.unpack(">I", server.download(COUNTER, 4))[0] - struct.unpack(">I", first)[0]


def log_lines(text):
	"""The numbers of tests/pc_link_guest's two lines a frame, in their order, and what is neither."""
	numbers, others = {"error: a line of the log ": [], "a line of stdout ": []}, []
	for line in text.decode("latin-1").split("\n")[:-1]:
		name = next((n for n in numbers if line.startswith(n) and line[len(n):].isdigit()), None)
		if name:
			numbers[name].append(int(line[len(name):]))
		else:
			others.append(line)
	return list(numbers.values()), others


def whole(numbers):
	"""Every frame's from the first to the last, none twice."""
	return bool(numbers) and numbers == list(range(numbers[0], numbers[0] + len(numbers)))


def log(server):
	"""tests/pc_link_guest is logging: its lines beside transfers, and what is said when they are more than its buffer."""
	data = noise(2048, 5)
	# Commands with no answer are expected here.
	server.wait = 15

	def rest(at):
		text = b""
		# Not until there is nothing left: an emulator much faster than this PC's answers always has a kilobyte more.
		for _ in range(6):
			piece, at = server.log(at)
			text += piece
			if len(piece) < 1024:
				break
		return text, at

	def asked(ask):
		"""What needs no line of the log: asked for again when the command lost a character."""
		for _ in range(TRIES - 1):
			try:
				return ask()
			except Silence:
				server.drain(2.5)
		return ask()

	# What it logged until now, while nobody asked, is more than the buffer.
	at = asked(lambda: rest(0))[1]
	text, clean, lost = b"", 0, 0
	while clean < 8 and lost < TRIES:
		# 2 KB are 0.4 s of line, and two lines a frame 1.2 KB of log: asked for between a transfer and the next. The
		# buffer has room for three times that, as this PC's own delays are time of the emulator's too.
		try:
			status = server.upload(VRAM, data)
			piece, at = rest(at)
			text += piece
			down = server.download(VRAM, len(data))
			piece, at = rest(at)
			text += piece
		except Silence:
			# A command that lost a character: no answer (docs/pc-link.md, section 3).
			status = LINE
			server.drain(2.5)
		if status == LINE:
			# This program's V-blank-in and its slave take over a character's time now and then: said, and sent again, as
			# tools/janus/link.c does. 2 seconds of quiet went by, more than the log's bytes hold.
			lost += 1
			text, clean, at = b"", 0, asked(lambda: rest(at))[1]
			continue
		if status != OK or down != data:
			break
		clean += 1
	# From its first whole line: stdout's goes in a character at a time, and may have been asked for in the middle.
	(lines, printed), others = log_lines(text[text.find(b"\n") + 1:])
	check(clean == 8, "transfers beside two lines a frame come right, or it is said: %d sent again" % lost, status)
	check(whole(lines) and whole(printed) and len(lines) > 60 and not others,
		"and no line is lost: %d of the log, %d of stdout" % (len(lines), len(printed)), others[:3])

	# An answer that came damaged is asked for again.
	again = asked(lambda: server.log(at))[0]
	check(len(again) > 0 and asked(lambda: server.log(at))[0].startswith(again), "the same lines come again until the PC has them")

	# Control: more than the buffer holds while the line is busy with something else.
	asked(lambda: server.download(VRAM, 0x8000))
	text = b""
	for _ in range(8):
		piece, at = asked(lambda: server.log(at))
		text += piece
	(lines, printed), others = log_lines(text)
	gaps = sum(b - a - 1 for part in (lines, printed) for a, b in zip(part, part[1:]))
	said = sum(int(o.rsplit(" ", 1)[1]) for o in others if o.startswith("error: log overflow, lines lost: "))
	check(not whole(lines) and gaps > 0 and gaps <= said, "control: 32 KB in one go lose lines, and the log says how many", (gaps, said, others[:4]))


def protocol(server, program, sample):
	room = server.ready()
	check(room >= len(program), "the sample's staging has room for a program", room)

	data = noise(5000, 7)
	check(server.upload(VRAM, data) == OK and server.download(VRAM, len(data)) == data, "a block of VRAM goes and comes back")

	# Damaged on the way: the program that runs goes on, and the block isn't there.
	message = bytearray(server.message(EXECUTE, PROGRAM, program))
	message[4000] ^= 0x20
	before = server.download(PROGRAM, 4096)
	server.send(message)
	check(server.take(1)[0] == CHECK, "control: a program with a byte changed on the way is refused by the check")
	check(server.download(PROGRAM, 4096) == before, "and the running one is as it was")

	message = server.message(UPLOAD, VRAM, data)
	server.send(message[:3000] + message[3001:])
	check(server.take(1)[0] == LINE, "a lost byte is said")
	check(server.upload(VRAM, data) == OK, "and the next command is done")

	server.send(message[:2000])
	check(server.take(1)[0] == LINE, "a transfer cut short is said")
	check(server.upload(VRAM, data) == OK, "and the next command is done")

	server.send(b"\x07" + message[1:100])
	said = server.drain(6.0)
	check(said == b"", "a command there isn't has no answer", said.hex())
	# 6 seconds of a loaded PC may be less than the 2 of its own the server wants before another command.
	server.ready()
	check(server.upload(VRAM, data) == OK, "and the next command is done")

	check(server.upload(PROGRAM, data) == ADDRESS, "a block over the running program is refused")
	check(server.upload(VRAM + 0x40000 - 100, data) == ADDRESS, "one past the end of VRAM is refused")

	seed = 0x1234
	rate = program_start(server, program, seed, 52488, 0)
	check(rate == rate_near(CLOCK, 4), "a program goes up and runs", rate)
	got = server.download(BLOCK, BLOCK_SIZE)
	check(got == noise(BLOCK_SIZE, seed), "the block it wrote comes back the same")
	check(got != noise(BLOCK_SIZE, seed + 1), "control: another seed's block isn't it")
	check(counts(server) > 0, "its slave runs")

	rate = program_start(server, program, seed + 2, 52488, LOG)
	check(rate != 0 and server.download(BLOCK, BLOCK_SIZE) == noise(BLOCK_SIZE, seed + 2), "it runs again, over itself")
	check(server.drain(1.0) == b"", "its log and stdout don't go out by themselves")
	log(server)
	server.wait = WAIT

	# The program there still logs: one that comes damaged is sent again, as in log().
	status = LINE
	for _ in range(TRIES):
		if status == LINE:
			status = server.upload(PROGRAM, sample, EXECUTE)
	check(status == OK, "the sample runs again", status)
	server.ready()
	check(counts(server) == 0, "and the slave of the one before is stopped", counts(server))


def stats(server):
	names = ("overruns", "framings", "damaged", "done", "frames", "poll", "ticks", "slave", "changed", "asset_sum")
	return dict(zip(names, struct.unpack(">10I", server.download(STATS, 40))))


def guest_open(server, program, divisor, flags):
	"""tests/pc_link_guest at CLOCK's rate for divisor, asked and then run: whether it went up."""
	server.upload(REQUEST, struct.pack(">IIIIII", REQUEST_MAGIC, 3, rate_near(CLOCK, divisor), flags, 0xFF, 0))
	status = server.upload(PROGRAM, program, EXECUTE)
	server.drain(1.0)
	return status == OK


def cost(first, last):
	"""Of the time between two readings: the share in pc_link_poll(), and the slave's counts per 1000 ticks."""
	ticks = (last["ticks"] - first["ticks"]) & 0xFFFFFFFF
	poll = (last["poll"] - first["poll"]) & 0xFFFFFFFF
	slave = (last["slave"] - first["slave"]) & 0xFFFFFFFF
	return 100.0 * poll / ticks, 1000.0 * slave / ticks


def dma(server, program):
	"""By DMA, a program that draws each frame at the SCI's highest rate at 320 dots (#1081)."""
	if not check(guest_open(server, program, 1, DMA), "DMA: the program goes up"):
		return
	server.ready()
	data = noise(0x10000, 41)
	time.sleep(2)
	idle = stats(server), None
	time.sleep(3)
	idle = idle[0], stats(server)
	first = stats(server)
	wrong = 0
	for turn in range(4):
		if server.upload(VRAM, data) != OK or server.download(VRAM, len(data)) != data:
			wrong += 1
	last = stats(server)
	rate = struct.unpack(">I", server.download(REQUEST + 20, 4))[0]
	check(rate == rate_near(CLOCK, 1) and wrong == 0, "DMA at %d bit/s: 4 x 64 KB up, the same bytes down" % rate, wrong)
	check((last["overruns"], last["framings"], last["damaged"]) == (0, 0, 0), "and no overrun, framing error or command lost", last)
	check(last["frames"] - first["frames"] > 200, "the program drew meanwhile: %d frames" % (last["frames"] - first["frames"]))
	print("     pc_link_poll() %.2f%% of the time idle, %.2f%% receiving (and sending, which holds it)" % (cost(*idle)[0],
		cost(first, last)[0]))
	print("     slave counts per 1000 ticks: %.2f idle, %.2f receiving" % (cost(*idle)[1], cost(first, last)[1]))

	# Uploads alone, so no answer of 64 KB is in the poll's time.
	first = stats(server)
	for turn in range(4):
		check_ok = server.upload(VRAM, data) == OK
		if not check_ok:
			break
	last = stats(server)
	check(check_ok and last["overruns"] == 0, "4 x 64 KB up with nothing down", last)
	print("     receiving alone: pc_link_poll() %.2f%%, slave %.2f per 1000 ticks, %d bytes in %d frames" % (cost(first, last)
		+ (4 * len(data), last["frames"] - first["frames"])))

	# An asset, put in its place only with no DMA running: the server's own channel doesn't count.
	asset = noise(ASSET_SIZE, 8)
	head = struct.pack(">BIII", ASSET_COMMAND, 0, len(asset), ASSET_LAYOUT)
	server.send(head + asset + bytes([crc(asset, crc(head))]))
	status = server.take(1, 30.0)[0]
	time.sleep(1)
	now = stats(server)
	check((status, now["changed"], now["asset_sum"]) == (OK, 1, sum(asset)), "an asset goes into its place by DMA",
		(status, now["changed"], now["asset_sum"]))

	# Control: a ring that a frame's characters don't fit in loses, and says so.
	if not check(guest_open(server, program, 1, DMA | SMALL), "control: the program with a ring of 64 bytes goes up"):
		return
	server.ready()
	before = stats(server)
	try:
		status = server.upload(VRAM, data[:0x4000], wait=20.0)
	except Silence:
		status = "no answer"
	server.drain(2.5)
	server.ready()
	now = stats(server)
	check(status != OK and now["overruns"] > before["overruns"], "control: it loses characters, counted as overruns",
		(status, now["overruns"]))

	# The server with that ring would lose the next program too: a command of a few bytes still gets through it.
	if not check(rate_return(server, CLOCK), "and back to the rate that works"):
		return

	# The same rate by interrupt is one the server doesn't take (#1215).
	if not check(guest_open(server, program, 1, 0), "by interrupt at the same rate the program goes up"):
		return
	server.ready()
	result = rate_result(server)
	check(result == ERROR_RATE, "and pc_link_open() refuses it", result)


def dma_channel(server, program):
	"""The channel taken before the server is asked for, and after (#1081). A machine of its own: at 209,953 by interrupt
	not even the command that asks for the safe rate is sure to get through."""
	server.ready()
	if not check(guest_open(server, program, 4, DMA | TAKEN), "the program with the channel taken goes up"):
		return
	server.ready()
	said = struct.unpack(">I", server.download(TAKEN_AT, 4))[0]
	check(said == ERROR_DMAC, "a channel with a transfer under way is refused", said)

	if not check(guest_open(server, program, 4, DMA), "the program by DMA goes up again"):
		return
	server.ready()
	server.upload(STOLEN_AT, struct.pack(">I", 0xFFFFFFFF))
	server.upload(REQUEST + 12, struct.pack(">I", STEAL))
	server.drain(2.0)
	server.ready()
	said = struct.unpack(">I", server.download(STOLEN_AT, 4))[0]
	check(said == 0, "a channel set by another closes the server", said)


def rate_return(server, clock):
	"""Four bytes, asked until they get there: at a rate that loses characters a short command still does, mostly."""
	for _ in range(20):
		server.drain(3.0)
		try:
			if server.upload(REQUEST + 12, struct.pack(">I", RETURN), wait=20.0) != OK:
				continue
			server.drain(3.0)
			if struct.unpack(">I", server.download(REQUEST + 20, 4, 20.0))[0] - rate_near(clock, 4) in (0, 1):
				return True
		except Silence:
			pass
	return False


def rate_result(server):
	"""What pc_link_open() said to the program that has just gone up, asked until it is heard."""
	for _ in range(5):
		server.drain(1.0)
		try:
			return struct.unpack(">I", server.download(REQUEST + 16, 4, 20.0))[0]
		except Silence:
			pass
	return None


def transfer(server, data):
	"""16 KB up and down: whether both were right, and what each did."""
	up = down = "no answer"
	try:
		up = server.upload(VRAM, data)
		server.drain(1.0)
		down = server.download(VRAM, len(data), 20.0) == data
	except Silence as e:
		down = str(e)
	return up == OK and down is True, "%s; %s" % ("ok" if up == OK else "lost (%s)" % up, "ok" if down is True else down)


def rates(server, programs, restart):
	"""16 KB up and down at each rate, in each way of receiving, for every rate the server takes: one it takes loses nothing.
	By interrupt, near the fastest one, with the code of the program in several places (#1215), and more than one upload. Then
	the program is told to go back to a rate that works; if not even that gets there, `restart` boots another emulator.
	Returns the server in use."""
	data = noise(0x4000, 99)
	server.ready()
	print("     rate, dots, by: 16 KB up; 16 KB down")
	for flags, clock in ((0, CLOCK), (WIDE, CLOCK_WIDE)):
		for way in (0, POLL, DMA):
			for divisor in (1, 2, 3, 4, 8):
				asked = rate_near(clock, divisor)
				for padding, program in programs:
					if padding and (way or divisor > 3):
						continue
					name = "%d, %d, %s" % (asked, 352 if flags else 320, {0: "interrupt", POLL: "polling", DMA: "DMA"}[way])
					name += ", %d bytes of padding" % padding if padding else ""
					server.upload(REQUEST, struct.pack(">IIIIII", REQUEST_MAGIC, divisor, asked, flags | way, 0xFF, 0))
					if not check(server.upload(PROGRAM, program, EXECUTE) == OK, name + ": the program goes up"):
						return server
					result = rate_result(server)
					if result == ERROR_RATE and not way and divisor < 3:
						print("     %s: not offered" % name, flush=True)
						continue
					if not check(result == 0, name + ": the server opens", result):
						server = restart()
						server.ready()
						continue
					server.drain(1.0)
					good, what = True, ""
					for _ in range(1 if way or divisor > 3 else UPLOADS):
						good, what = transfer(server, data)
						if not good:
							break
					print("     %s: %s" % (name, what), flush=True)
					check(good, name)
					if rate_return(server, clock):
						continue
					check(not good, name + ": back to the rate that works")
					server = restart()
					server.ready()
	return server


def main():
	parser = argparse.ArgumentParser(description="The PC link on the native emulator (#1076).")
	parser.add_argument("build", help="the repository's build of the sdk")
	parser.add_argument("--rates", action="store_true", help="the rates each way of receiving takes, in place of the protocol")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"pc_link_disc: {e}")
		return 2
	if run.kind != "native":
		print("pc_link_disc: the native emulator's: htmlsaturn has no serial port", file=sys.stderr)
		return 2

	build = pathlib.Path(args.build)
	sample = build / "samples" / "pc_link" / "pc_link"
	program = (build / "tests" / "pc_link_guest" / "pc_link_guest.bin").read_bytes()
	padded = [(padding, (build / "tests" / "pc_link_guest" / ("pc_link_guest_pad%d.bin" % padding)).read_bytes())
		for padding in (256, 1024, 2048)]
	server = None
	try:
		server = Server(run, sample.with_suffix(".cue"))
		if args.rates:
			def restart():
				nonlocal server
				server.close()
				server = None
				server = Server(run, sample.with_suffix(".cue"))
				return server

			server = rates(server, [(0, program), *padded], restart)
		else:
			protocol(server, program, sample.with_suffix(".bin").read_bytes())
			dma(server, program)
			server.close()
			server = Server(run, sample.with_suffix(".cue"))
			dma_channel(server, program)
	except (Silence, RuntimeError) as e:
		check(False, "the line", e)
	finally:
		if server is not None:
			server.close()
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
