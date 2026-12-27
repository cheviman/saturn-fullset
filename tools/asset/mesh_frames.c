/**
 *    Name:         mesh_frames.c
 *    Description:  A model animated by its points (#1047, mesh_frames.h).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The numbers a point is written as. A character of 446 points in fix16 is 5352 bytes a frame, 2676 in 16 bits and 1338
 *    in 8. An axis is as wide as the model goes along it in the whole animation, and its step is that over the most steps
 *    the number has, 65535 or 255, rounded up to a whole fix16 step. But when the coordinates are all multiples of one
 *    step that the number reaches, as a model drawn to a grid or one under a unit wide has them, that is the step, and
 *    every point comes back as it was.
 *
 *    A normal is as long as one, so its numbers need no scale: 64 or 16384 to one, and not the most the number has, 127 or
 *    32767, because then one isn't a whole number of steps and comes back short of it. A light is cut to one of 32 levels, so
 *    every face square to it was drawn a level darker than the still model's (10 of the 280 faces of
 *    sdk/tests/mic3d/frames.c).
 */

#include <stdlib.h>
#include <string.h>

#include "mesh_frames.h"

// FNV-1a (64 bits): which corners may be equal. Any hash would do: the numbers are compared.
#define HASH_START 0xCBF29CE484222325u
#define HASH_PRIME 0x100000001B3u

// A normal's one, in 8 and in 16 bits.
#define NORMAL_ONE_BYTE 64
#define NORMAL_ONE_HALF 16384

static uint64_t
hash_of(const double *values, int width)
{
	uint64_t hash = HASH_START;
	for (int i = 0; i < width; i++) {
		// 0.0 and -0.0 are equal and have other bits.
		double v = values[i] + 0.0;
		unsigned char bytes[sizeof(v)];
		memcpy(bytes, &v, sizeof(v));
		for (size_t b = 0; b < sizeof(v); b++) {
			hash = (hash ^ bytes[b]) * HASH_PRIME;
		}
	}
	return hash;
}

static int
equal(const double *a, const double *b, int width)
{
	for (int i = 0; i < width; i++) {
		if (a[i] != b[i]) {
			return 0;
		}
	}
	return 1;
}

int
mesh_frames_join(const double *values, int count, int width, int *number)
{
	// A table of a power of two with half its places free at least: the first corner of each point, -1 none.
	size_t room = 16;
	while (room < (size_t)count * 2) {
		room *= 2;
	}
	int *table = (int *)malloc(room * sizeof(int));
	if (!table) {
		return -1;
	}
	memset(table, 0xFF, room * sizeof(int));
	int points = 0;
	for (int c = 0; c < count; c++) {
		const double *own = values + (size_t)c * (size_t)width;
		size_t at = (size_t)hash_of(own, width) & (room - 1);
		while (table[at] >= 0 && !equal(values + (size_t)table[at] * (size_t)width, own, width)) {
			at = (at + 1) & (room - 1);
		}
		if (table[at] < 0) {
			table[at] = c;
			number[c] = points++;
		} else {
			number[c] = number[table[at]];
		}
	}
	free(table);
	return points;
}

static uint32_t
divisor(uint32_t a, uint32_t b)
{
	while (b != 0) {
		uint32_t rest = a % b;
		a = b;
		b = rest;
	}
	return a;
}

int32_t
mesh_frames_scale(const int32_t *vectors, int count, int bytes, MeshFramesScale *scale)
{
	const uint32_t steps = bytes == 1 ? 255 : 65535;
	scale->bytes = bytes;
	for (int k = 0; k < 3; k++) {
		int32_t least = vectors[k], most = vectors[k];
		for (int i = 1; i < count; i++) {
			int32_t v = vectors[i * 3 + k];
			least = v < least ? v : least;
			most = v > most ? v : most;
		}
		uint32_t wide = (uint32_t)most - (uint32_t)least;
		uint32_t common = 0;
		for (int i = 0; i < count; i++) {
			common = divisor(common, (uint32_t)vectors[i * 3 + k] - (uint32_t)least);
		}
		uint32_t step = common != 0 && wide / common <= steps ? common : wide / steps + (wide % steps != 0);
		step = step ? step : 1;
		scale->step[k] = (int32_t)step;
		// The number 0 is the middle one of those the axis takes, so the offset is a place on the model.
		uint32_t taken = wide / step + (wide % step != 0);
		scale->offset[k] = (int32_t)(least + (int64_t)step * ((taken + 1) / 2));
	}
	int64_t off = 0;
	for (int i = 0; i < count * 3; i++) {
		int64_t back = mesh_frames_unpack(scale, i % 3, mesh_frames_pack(scale, i % 3, vectors[i]));
		int64_t d = back > vectors[i] ? back - vectors[i] : vectors[i] - back;
		off = d > off ? d : off;
	}
	return (int32_t)off;
}

int
mesh_frames_pack(const MeshFramesScale *scale, int k, int32_t value)
{
	int64_t from = (int64_t)value - scale->offset[k];
	int64_t step = scale->step[k];
	int64_t number = from >= 0 ? (from + step / 2) / step : -((-from + step / 2) / step);
	int64_t most = scale->bytes == 1 ? 127 : 32767;
	return (int)(number > most ? most : number < -most - 1 ? -most - 1 : number);
}

int32_t
mesh_frames_unpack(const MeshFramesScale *scale, int k, int number)
{
	int64_t value = scale->offset[k] + (int64_t)scale->step[k] * number;
	// The top step can pass what fix16 holds by less than itself, and the console's sum would wrap: no number written does,
	// since each is the nearest to a value that is held, but the clamp says so.
	return (int32_t)(value > INT32_MAX ? INT32_MAX : value < INT32_MIN ? INT32_MIN : value);
}

int
mesh_frames_normal_pack(int32_t value, int bytes)
{
	int step = 0x10000 / (bytes == 1 ? NORMAL_ONE_BYTE : NORMAL_ONE_HALF);
	return (int)(value >= 0 ? (value + step / 2) / step : -((-value + step / 2) / step));
}
