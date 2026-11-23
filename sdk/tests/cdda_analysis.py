#!/usr/bin/env python3
"""
Name:         cdda_analysis.py
Description:  The analysis of #108's CD-DA test: it reads the WAV, the CD-DA track from the disc image, and
              checks the emulator's output against the image's samples, block by block, fitting the gain
              each block.
Version:      0.1.0
Created:      23-11-2026
Modified:     23-11-2026
Author:       Sebastian Toyos

Why it is built this way (issue #108): the reference is the track's bytes in the image, never an earlier
output of the emulator, because the CD-DA test plays a known file and the emulator's job is to reproduce
it. The gain is fitted per block because the emulator's mix scale isn't a value the manual gives, so the
check can't assume a fixed amplitude. A stretch is checked block by block so a level change in the middle
doesn't break it, while a dropped or repeated sample does: the alignment moves by one and the correlation
falls below the threshold.
"""

import math
import os
import re
import struct

# Constants
ALIGN_MIN = 0.99
CONTINUE_MIN = 0.9
BLOCK = 588
TOLERANCE_BASE = 2 / 32768
TOLERANCE_FACTOR = 0.001
SIGN_WINDOW = 32
CORRELATION_WINDOW = 1024

def read_track(cue_path, track):
	"""
	Read a track from a CUE file and return (left, right) as lists of ints.
	"""
	with open(cue_path, 'r', encoding='utf-8') as f:
		lines = f.readlines()

	cue_dir = os.path.dirname(cue_path)
	current_file = None
	current_track_num = None
	tracks = {}

	for line in lines:
		line = line.strip()
		if not line:
			continue
		upper = line.upper()
		if upper.startswith('FILE '):
			match = re.match(r'FILE\s+"([^"]+)"\s+BINARY', line, re.IGNORECASE)
			if match:
				file_path = match.group(1)
				if not os.path.isabs(file_path):
					file_path = os.path.join(cue_dir, file_path)
				current_file = file_path
		elif upper.startswith('TRACK '):
			match = re.match(r'TRACK\s+(\d+)\s+(\w+)', line, re.IGNORECASE)
			if match:
				track_num = int(match.group(1))
				track_type = match.group(2).upper()
				current_track_num = track_num
				tracks[track_num] = {
					'file': current_file,
					'type': track_type,
					'index': None
				}
		elif upper.startswith('INDEX '):
			match = re.match(r'INDEX\s+(\d+)\s+(\d+):(\d+):(\d+)', line, re.IGNORECASE)
			if match:
				index_num = int(match.group(1))
				if index_num == 1 and current_track_num is not None:
					mm = int(match.group(2))
					ss = int(match.group(3))
					ff = int(match.group(4))
					sectors = (mm * 60 + ss) * 75 + ff
					byte_offset = sectors * 2352
					tracks[current_track_num]['index'] = byte_offset

	if track not in tracks:
		raise ValueError(f"Track {track} not found in cue file")

	track_info = tracks[track]
	if track_info['index'] is None:
		raise ValueError(f"Track {track} has no INDEX 01")

	file_path = track_info['file']
	byte_offset = track_info['index']

	with open(file_path, 'rb') as f:
		f.seek(byte_offset)
		data = f.read()

	# Data should be even length (16-bit samples)
	if len(data) % 2 != 0:
		data = data[:-1]

	samples = []
	for i in range(0, len(data), 2):
		sample = struct.unpack('<h', data[i:i+2])[0]
		samples.append(sample)

	# Interleaved left, right
	left = []
	right = []
	for i in range(0, len(samples), 2):
		left.append(samples[i])
		right.append(samples[i+1])

	return left, right

def _sign_tuple(samples, start, length):
	"""
	Return a tuple of signs (1, -1, 0) for samples[start:start+length].
	"""
	tup = []
	for i in range(start, start + length):
		if i >= len(samples):
			tup.append(0)
		else:
			v = samples[i]
			if v > 0:
				tup.append(1)
			elif v < 0:
				tup.append(-1)
			else:
				tup.append(0)
	return tuple(tup)

def _correlation(a, b):
	"""
	Compute normalised correlation between two lists of numbers.
	"""
	n = len(a)
	if n == 0:
		return 0.0
	sum_a = 0.0
	sum_b = 0.0
	sum_ab = 0.0
	sum_a2 = 0.0
	sum_b2 = 0.0
	for i in range(n):
		ai = a[i]
		bi = b[i]
		sum_a += ai
		sum_b += bi
		sum_ab += ai * bi
		sum_a2 += ai * ai
		sum_b2 += bi * bi
	mean_a = sum_a / n
	mean_b = sum_b / n
	numerator = sum_ab - n * mean_a * mean_b
	denom_a = sum_a2 - n * mean_a * mean_a
	denom_b = sum_b2 - n * mean_b * mean_b
	if denom_a <= 0 or denom_b <= 0:
		return 0.0
	denominator = math.sqrt(denom_a * denom_b)
	if denominator == 0:
		return 0.0
	return numerator / denominator

def _sign_index(track_left, W):
	"""The track's offsets by the signs of the SIGN_WINDOW samples from each: built once per segments() call."""
	sign_index = {}
	for j in range(len(track_left) - W + 1):
		sign_index.setdefault(_sign_tuple(track_left, j, SIGN_WINDOW), []).append(j)
	return sign_index

def _find_alignment(out_left, out_right, track_left, track_right, n, sign_index):
	"""
	Find the track offset j that aligns with output starting at n.
	Returns (j, corr_left, corr_right) or (None, 0.0, 0.0) if no alignment found.
	"""
	W = CORRELATION_WINDOW
	if n + W > len(out_left):
		W = len(out_left) - n
	if W <= 0:
		return None, 0.0, 0.0

	out_sign = _sign_tuple(out_left, n, SIGN_WINDOW)
	candidates = sign_index.get(out_sign, [])

	best_j = None
	best_corr_left = 0.0
	best_corr_right = 0.0

	out_seg_left = out_left[n:n+W]
	out_seg_right = out_right[n:n+W]

	for j in candidates:
		if j + W > len(track_left):
			continue
		track_seg_left = track_left[j:j+W]
		track_seg_right = track_right[j:j+W]
		corr_l = _correlation(out_seg_left, track_seg_left)
		corr_r = _correlation(out_seg_right, track_seg_right)
		if corr_l > best_corr_left:
			best_corr_left = corr_l
			best_corr_right = corr_r
			best_j = j

	if best_j is not None and best_corr_left > ALIGN_MIN and best_corr_right > ALIGN_MIN:
		return best_j, best_corr_left, best_corr_right

	return None, 0.0, 0.0

def segments(out_left, out_right, track_left, track_right):
	"""
	Identify segments of the output that match the track samples.
	"""
	segs = []
	p = 0
	n_out = len(out_left)
	n_track = len(track_left)
	sign_index = _sign_index(track_left, CORRELATION_WINDOW)

	while p < n_out:
		# Step 1: Find next non-zero sample
		n = p
		while n < n_out and out_left[n] == 0.0 and out_right[n] == 0.0:
			n += 1
		if n >= n_out:
			break

		# Step 2: Alignment
		j, _, _ = _find_alignment(out_left, out_right, track_left, track_right, n, sign_index)
		if j is None:
			p = n + 1
			continue

		# Step 3: Extend in blocks
		gains_left = []
		gains_right = []
		block_corrs = [] # List of (corr_l, corr_r)
		block_residuals = [] # List of (res_l, res_r)
		
		block_idx = 0
		current_out_start = n
		current_track_start = j
		segment_length = 0
		segment_failed = False
		failed_out_start = None
		failed_out_end = None
		prev_gain_l = 0.0
		prev_gain_r = 0.0

		while True:
			block_out_start = n + block_idx * BLOCK
			block_out_end = min(block_out_start + BLOCK, n_out)
			block_track_start = j + block_idx * BLOCK
			block_track_end = min(block_track_start + BLOCK, n_track)
			
			# If we are past the track or output, we stop
			if block_out_start >= n_out or block_track_start >= n_track:
				break
				
			# Determine the actual length of this block
			# It is limited by both output and track
			out_len = block_out_end - block_out_start
			track_len = block_track_end - block_track_start
			block_len = min(out_len, track_len)
			
			if block_len <= 0:
				break

			o_left = out_left[block_out_start : block_out_start + block_len]
			o_right = out_right[block_out_start : block_out_start + block_len]
			x_left = track_left[block_track_start : block_track_start + block_len]
			x_right = track_right[block_track_start : block_track_start + block_len]

			# Compute gain and correlation
			sum_ox_l = 0.0
			sum_xx_l = 0.0
			sum_ox_r = 0.0
			sum_xx_r = 0.0
			for i in range(block_len):
				sum_ox_l += o_left[i] * x_left[i]
				sum_xx_l += x_left[i] * x_left[i]
				sum_ox_r += o_right[i] * x_right[i]
				sum_xx_r += x_right[i] * x_right[i]
			
			g_l = sum_ox_l / sum_xx_l if sum_xx_l != 0 else 0.0
			g_r = sum_ox_r / sum_xx_r if sum_xx_r != 0 else 0.0
			
			corr_l = _correlation(o_left, x_left)
			corr_r = _correlation(o_right, x_right)

			if corr_l > CONTINUE_MIN and corr_r > CONTINUE_MIN:
				# Block continues
				gains_left.append(g_l)
				gains_right.append(g_r)
				block_corrs.append((corr_l, corr_r))
				
				# Compute residual
				res_l_sq = 0.0
				res_r_sq = 0.0
				norm_o_l_sq = 0.0
				norm_o_r_sq = 0.0
				for i in range(block_len):
					res_l_sq += (o_left[i] - g_l * x_left[i]) ** 2
					res_r_sq += (o_right[i] - g_r * x_right[i]) ** 2
					norm_o_l_sq += o_left[i] ** 2
					norm_o_r_sq += o_right[i] ** 2
				
				res_l = math.sqrt(res_l_sq) / math.sqrt(norm_o_l_sq) if norm_o_l_sq > 0 else 0.0
				res_r = math.sqrt(res_r_sq) / math.sqrt(norm_o_r_sq) if norm_o_r_sq > 0 else 0.0
				block_residuals.append((res_l, res_r))
				
				segment_length = block_out_start + block_len - n
				prev_gain_l = g_l
				prev_gain_r = g_r
				block_idx += 1
			else:
				# Block fails
				segment_failed = True
				failed_out_start = block_out_start
				failed_out_end = block_out_start + block_len
				break

		if segment_failed and failed_out_start is not None:
			# Step 4: Refine end sample by sample
			# We use the previous block's gains. If no previous block (block_idx == 0), 
			# we can't refine effectively with "previous" gains, but the spec says 
			# "with g the previous block's gain". 
			# If block_idx == 0, there is no previous block. 
			# In this case, we likely just stop at the start of the failed block? 
			# Or do we compute a gain for the first part? 
			# The spec says "refine the end sample by sample inside that block".
			# If block_idx == 0, the segment length is 0 so far. 
			# Let's assume if block_idx == 0, we just don't add anything to length.
			if block_idx > 0:
				g_refine_l = prev_gain_l
				g_refine_r = prev_gain_r
				refine_end = segment_length # Current length
				# We are inside the failed block which starts at failed_out_start
				# The output index is failed_out_start + offset
				# The track index is j + (failed_out_start - n) + offset
				# We iterate from the start of the failed block
				# Wait, segment_length is the length of successful blocks.
				# The failed block starts at n + segment_length.
				# So we start checking from n + segment_length.
				check_start = n + segment_length
				check_end = failed_out_end
				
				for i in range(check_start, check_end):
					if i >= n_out:
						break
					track_idx = j + (i - n)
					if track_idx >= n_track:
						break
					
					o_l = out_left[i]
					o_r = out_right[i]
					x_l = track_left[track_idx]
					x_r = track_right[track_idx]
					
					tol_l = TOLERANCE_BASE + TOLERANCE_FACTOR * abs(g_refine_l * x_l)
					tol_r = TOLERANCE_BASE + TOLERANCE_FACTOR * abs(g_refine_r * x_r)
					
					if abs(o_l - g_refine_l * x_l) <= tol_l and abs(o_r - g_refine_r * x_r) <= tol_r:
						segment_length += 1
					else:
						break

		# Step 5: Create segment dict
		if segment_length > 0:
			max_res = 0.0
			for i in range(len(block_corrs)):
				corr_l, corr_r = block_corrs[i]
				if corr_l > 0.999 and corr_r > 0.999:
					res_l, res_r = block_residuals[i]
					if res_l > max_res:
						max_res = res_l
					if res_r > max_res:
						max_res = res_r
						
			segs.append({
				"start": n,
				"track_start": j,
				"length": segment_length,
				"gains_left": gains_left,
				"gains_right": gains_right,
				"max_residual": max_res
			})
			p = n + segment_length
		else:
			p = n + 1

	return segs

def stray_samples(out_left, out_right, segs):
	"""
	Count non-zero output samples not inside any segment.
	"""
	count = 0
	n = len(out_left)
	in_seg = [False] * n
	for seg in segs:
		start = seg["start"]
		end = start + seg["length"]
		for i in range(start, min(end, n)):
			in_seg[i] = True

	for i in range(n):
		if not in_seg[i] and (out_left[i] != 0.0 or out_right[i] != 0.0):
			count += 1
	return count

def silent(out_left, out_right, start, end):
	"""
	Check if every sample in [start, end) is exactly 0.0 on both channels.
	"""
	for i in range(start, end):
		if out_left[i] != 0.0 or out_right[i] != 0.0:
			return False
	return True

def median(values):
	"""
	Return the median of a list of numbers.
	"""
	if not values:
		return 0.0
	sorted_vals = sorted(values)
	n = len(sorted_vals)
	mid = n // 2
	if n % 2 == 0:
		return (sorted_vals[mid - 1] + sorted_vals[mid]) / 2.0
	else:
		return float(sorted_vals[mid])
