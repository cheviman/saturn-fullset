"""
Name:         save_image.py
Description:  The save test's external reference (#35): reads a Saturn backup memory image on its own, from the
              community's description of the format, never through the BIOS.
Version:      0.1.0
Created:      29-11-2026
Modified:     29-11-2026
Author:       Sebastian Toyos

The source is the community description htmlsaturn's bus.js cites (SegaXtreme, "backup memory structure", thread
16803, Nov 2010: the_mad_joob's first post, corrected by TascoDLX and cafe-alpha). It says the internal memory is 32
KB in 64 KB of bus, only odd bytes carry memory, blocks are 64 bytes, block 0 is a header with "BackUpRam Format",
block 1 is a separator, saves use blocks 2 to the last, every block from 2 on begins with a 4-byte big-endian header
(0x80000000 for the first block of a save, 0 otherwise), a save is read as one stream with a specific layout (name,
language, comment, date, size, block list, data), the block list is zero-terminated, and deleting a save zeroes its
first block's header. It does not say the cartridge uses only odd bytes (taken from emu/src/cart/cart.cpp), does not
give a cartridge block size (the test passes the BIOS-reported size or finds it from block 0), and does not specify
behavior for first-block headers with top byte 0x80 but low byte not 0 (hitomi2500's 2003 thread reads low byte 01
on some saves).

    py sdk/tests/save_image.py <image> [--block-size N]
"""

import sys
import argparse
import datetime

SIGNATURE = b"BackUpRam Format"  # the_mad_joob: block 0 is the header, "BackUpRam Format" repeated to fill it
INTERNAL_BLOCK = 64  # the_mad_joob: blocks of 64 bytes on the internal memory
HEADER_FIRST = 0x80000000  # the_mad_joob: 0x80000000 on the first block of a save
EPOCH = (1980, 1, 1)  # cafe-alpha, antime: date is minutes since 1980-01-01 00:00


def logical(image):
	# the_mad_joob: only the odd bytes carry the memory (internal memory is 32 KB in 64 KB of bus).
	# #? the source speaks only of the internal memory; that a cartridge also uses only the odd bytes is taken from the emulator's cartridge (emu/src/cart/cart.cpp), not from the source.
	return bytes(image[1::2])


def minutes_1980(year, month, day, hour, minute):
	# cafe-alpha, antime: date is minutes since 1980-01-01 00:00
	dt = datetime.datetime(year, month, day, hour, minute)
	epoch = datetime.datetime(*EPOCH)
	return int((dt - epoch).total_seconds() // 60)


def find_block_size(mem):
	# the_mad_joob: block 0 is the header, "BackUpRam Format" repeated to fill it.
	# #? the source gives no cartridge block size: it is the block_size argument or, when None, found from block 0.
	sig_len = len(SIGNATURE)
	offset = 0
	while offset + sig_len <= len(mem) and mem[offset:offset + sig_len] == SIGNATURE:
		offset += sig_len
	return offset


def read_image(image, block_size=None):
	mem = logical(image)
	sig_bytes = find_block_size(mem)
	formatted = mem.startswith(SIGNATURE)

	if block_size is None:
		block_size = sig_bytes
	num_blocks = len(mem) // block_size if block_size > 0 else 0

	result = {
		"formatted": formatted,
		"block_size": block_size,
		"signature_bytes": sig_bytes,
		"blocks": num_blocks,
		"files": [],
		"used_blocks": set(),
	}

	if not formatted or block_size == 0:
		return result

	# the_mad_joob: saves use blocks 2 to the last.
	# cafe-alpha, TascoDLX: a block whose header is 0 starts no save.
	# the_mad_joob: 0x80000000 on the first block of a save.
	# #? hitomi2500's 2003 thread reads its low byte as 01 on some saves, so accept top byte 0x80.
	first_blocks = []
	for b in range(2, num_blocks):
		if b * block_size + 4 > len(mem):
			break
		header = int.from_bytes(mem[b * block_size:b * block_size + 4], "big")
		if header == 0:
			continue
		# Accept first-block header whose top byte is 0x80
		if (header >> 24) == 0x80:
			first_blocks.append((b, header))

	for first_block, header in first_blocks:
		file_dict = {
			"name": "",
			"language": 0,
			"comment": "",
			"date": 0,
			"size": 0,
			"data": b"",
			"blocks": [first_block],
			"header": header,
			"error": None,
		}
		result["files"].append(file_dict)
		result["used_blocks"].add(first_block)

		# the_mad_joob: a save is read as one stream: the first block's bytes after its 4-byte header,
		# then each block of its block list in order, again after each one's 4-byte header.
		# TascoDLX: the header "grows as needed".
		# The list is read from the stream while the stream itself is being followed: the next block to follow
		# is always already in the part of the list read so far (each block holds 30 or more list entries),
		# so read lazily.

		stream = bytearray()
		# Start with first block's data (after 4-byte header)
		block_data_start = first_block * block_size + 4
		block_data_end = (first_block + 1) * block_size
		if block_data_start <= len(mem):
			stream.extend(mem[block_data_start:min(block_data_end, len(mem))])

		# First, parse the fixed header from the initial stream content
		# 0x00 name, 11 bytes
		# 0x0B language, 1 byte
		# 0x0C comment, 10 bytes
		# 0x16 date, 4 bytes big-endian
		# 0x1A data size in bytes, 4 bytes big-endian
		# 0x1E the block list

		if len(stream) < 0x1E:
			file_dict["error"] = "stream too short for header"
			continue

		name_bytes = stream[0x00:0x0B]
		file_dict["name"] = name_bytes.rstrip(b"\x00").decode("latin-1")

		file_dict["language"] = stream[0x0B]

		comment_bytes = stream[0x0C:0x16]
		file_dict["comment"] = comment_bytes.rstrip(b"\x00").decode("latin-1")

		file_dict["date"] = int.from_bytes(stream[0x16:0x1A], "big")

		# TascoDLX reads a 0 word then a 16-bit size; the same bytes below 64 KB, #? above it
		file_dict["size"] = int.from_bytes(stream[0x1A:0x1E], "big")

		# The block list from 0x1E: 16-bit big-endian block numbers ended by 0x0000 (TascoDLX). need() follows
		# the next block of the list not followed yet, both for the list and for the data after it.
		error = None
		data_start = None
		list_entries = []
		pos = 0x1E
		followed = 0

		def need(n):
			nonlocal followed
			while len(stream) < n and followed < len(list_entries):
				next_block = list_entries[followed]
				if next_block >= num_blocks:
					return False
				block_data_start = next_block * block_size + 4
				block_data_end = (next_block + 1) * block_size
				if block_data_start > len(mem):
					return False
				stream.extend(mem[block_data_start:min(block_data_end, len(mem))])
				followed += 1
			return len(stream) >= n

		try:
			# Read list entries
			while True:
				if not need(pos + 2):
					if not list_entries:
						error = "stream too short for block list"
					else:
						error = f"stream too short for block list at position {pos}"
					break
				entry = int.from_bytes(stream[pos:pos + 2], "big")
				if entry == 0:
					data_start = pos + 2
					break
				if len(list_entries) >= num_blocks:
					error = "block list never ended"   # more blocks than the memory has: a list that loops
					break
				else:
					list_entries.append(entry)
					file_dict["blocks"].append(entry)
					result["used_blocks"].add(entry)
					pos += 2

			if error:
				file_dict["error"] = error
				continue

			# Now read data
			data_needed = file_dict["size"]
			if not need(data_start + data_needed):
				error = "data runs past the listed blocks"
				file_dict["error"] = error
				continue

			file_dict["data"] = bytes(stream[data_start:data_start + data_needed])

		except Exception as e:
			file_dict["error"] = str(e)

	return result


def main():
	parser = argparse.ArgumentParser(description="Read a Saturn backup memory image")
	parser.add_argument("image", help="path to the image file")
	parser.add_argument("--block-size", type=int, default=None, help="block size in bytes")
	args = parser.parse_args()

	try:
		with open(args.image, "rb") as f:
			image = f.read()
	except OSError as e:
		print(f"error: {e}", file=sys.stderr)
		return 1

	result = read_image(image, args.block_size)

	print(f"formatted={result['formatted']} block_size={result['block_size']} blocks={result['blocks']}")

	for f in result["files"]:
		# date as YYYY-MM-DD HH:MM
		minutes = f["date"]
		dt = datetime.datetime(*EPOCH) + datetime.timedelta(minutes=minutes)
		date_str = dt.strftime("%Y-%m-%d %H:%M")
		blocks_count = len(f["blocks"])
		err_str = f" error={f['error']}" if f["error"] else ""
		print(f"name={f['name']} comment={f['comment']} language={f['language']} date={date_str} size={f['size']} blocks={blocks_count}{err_str}")

	return 0


if __name__ == "__main__":
	sys.exit(main())