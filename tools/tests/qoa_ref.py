"""
    Name:         qoa_ref.py
    Description:  A QOA decoder for the tests (#50), written from the format's specification (qoaformat.org, "The
                  Quite OK Audio Format", D. Szablewski), apart from the encoder satasset uses and from the decoders
                  the Saturn runs: what a QOA file must decode to, for tools/tests/satasset_qoa.py and the SDK's
                  codec tests.
    Version:      0.1.0
    Created:      30-11-2026
    Modified:     30-11-2026
    Author:       Sebastian Toyos

    The format: an 8-byte file header ("qoaf", the samples a channel), then frames. A frame: 8 bytes (channels, the
    rate in 24 bits, the frame's samples a channel, the frame's size), for each channel the predictor's state (4
    past samples and 4 weights, 16 bits each), then slices of 64 bits, the channels in turn: a 4-bit scale factor
    and 20 residuals of 3 bits. A sample is the predictor's guess plus the residual's value at the slice's scale,
    held to 16 bits; the weights then move by the residual's value / 16, each by the sign of its past sample.
    Everything big endian.
"""

import math
import struct

MAGIC = b"qoaf"
SLICE_SAMPLES = 20
FRAME_SLICES = 256
FRAME_SAMPLES = SLICE_SAMPLES * FRAME_SLICES
LMS_TAPS = 4
FILE_HEADER = 8
FRAME_HEADER = 8
LMS_BYTES = LMS_TAPS * 2 * 2
SLICE_BYTES = 8


def _round_away(x):
	"""To the nearest, ties away from zero, as the specification rounds the dequantized values."""
	return int(math.floor(abs(x) + 0.5)) * (1 if x >= 0 else -1)


# scalefactor[s] = round((s + 1) ** 2.75); a residual q's value at scale s is scalefactor[s] * dqt[q], rounded.
SCALEFACTORS = [int(round((s + 1) ** 2.75)) for s in range(16)]
DQT = [0.75, -0.75, 2.5, -2.5, 4.5, -4.5, 7.0, -7.0]
DEQUANT = [[_round_away(sf * d) for d in DQT] for sf in SCALEFACTORS]


def frame_size(channels, samples):
	"""A frame's bytes for that many samples a channel."""
	slices = (samples + SLICE_SAMPLES - 1) // SLICE_SAMPLES
	return FRAME_HEADER + LMS_BYTES * channels + SLICE_BYTES * slices * channels


def file_size(channels, samples):
	"""A file's bytes: its header and its frames, all but the last of FRAME_SAMPLES samples."""
	size = FILE_HEADER
	left = samples
	while left > 0:
		n = min(left, FRAME_SAMPLES)
		size += frame_size(channels, n)
		left -= n
	return size


def decode(data):
	"""A QOA file's (rate, channels, samples): the samples a list of 16-bit values, the channels in turn. Raises
	ValueError for a file that is not the format's."""
	if len(data) < FILE_HEADER + FRAME_HEADER or data[:4] != MAGIC:
		raise ValueError("not a QOA file")
	total = struct.unpack(">I", data[4:8])[0]
	p = FILE_HEADER
	out = []
	rate = channels = None
	done = 0
	while done < total:
		if p + FRAME_HEADER > len(data):
			raise ValueError("the file ends before its samples do")
		f_channels = data[p]
		f_rate = int.from_bytes(data[p + 1:p + 4], "big")
		f_samples, f_size = struct.unpack(">HH", data[p + 4:p + 8])
		if rate is None:
			rate, channels = f_rate, f_channels
		if (f_rate, f_channels) != (rate, channels) or f_samples == 0 or f_size != frame_size(f_channels, f_samples):
			raise ValueError(f"frame at {p}: {f_channels} channels, {f_rate} Hz, {f_samples} samples, {f_size} bytes")
		if p + f_size > len(data):
			raise ValueError("the last frame is cut short")
		q = p + FRAME_HEADER
		history = []
		weights = []
		for _ in range(channels):
			history.append(list(struct.unpack(">4h", data[q:q + 8])))
			weights.append(list(struct.unpack(">4h", data[q + 8:q + 16])))
			q += LMS_BYTES
		frame = [0] * (f_samples * channels)
		slices = (f_samples + SLICE_SAMPLES - 1) // SLICE_SAMPLES
		for s in range(slices):
			count = min(SLICE_SAMPLES, f_samples - s * SLICE_SAMPLES)
			for c in range(channels):
				bits = int.from_bytes(data[q:q + SLICE_BYTES], "big")
				q += SLICE_BYTES
				dequant = DEQUANT[bits >> 60]
				h = history[c]
				w = weights[c]
				for i in range(count):
					residual = dequant[(bits >> (57 - 3 * i)) & 7]
					predicted = (w[0] * h[0] + w[1] * h[1] + w[2] * h[2] + w[3] * h[3]) >> 13
					sample = max(-32768, min(32767, predicted + residual))
					delta = residual >> 4
					for t in range(LMS_TAPS):
						w[t] += -delta if h[t] < 0 else delta
					h[0], h[1], h[2], h[3] = h[1], h[2], h[3], sample
					frame[(s * SLICE_SAMPLES + i) * channels + c] = sample
		out += frame
		done += f_samples
		p += f_size
	return rate, channels, out
