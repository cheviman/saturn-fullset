/**
 *    Name:         screen_plane_driver.c
 *    Description:  Runs gamemath's fix16_screen_plane.h on the PC for screen_plane.py (#615): one case a line in,
 *                  one result a line out
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.2.0: the plane's depth, its scales and its numbers in a table, #947);
 *                  24-12-2026 (0.1.1: sdk/host in the stand-in's place, #960)
 *    Author:       Sebastian Toyos
 *
 *    "r x y tz width height span" prints the ramp's start, line and dot as signed decimals; "m z0 z1 z2 tx ty tz"
 *    prints the matrix's z column and translation after fix16_screen_plane_mirror_z. "d x y z tz cx cy distance width
 *    height largest" prints the depth's start, line, dot and distance, its least and its reach, the shift for 44 and 18
 *    bits and the numbers' start, line and dot in a table of 128 / n; "s distance least span steps" prints its
 *    steps + 1 scales. The values are decimal
 *    32-bit numbers. sdk/host's headers come first on the include path, then gamemath's (host_gamemath.py).
 */

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include <gamemath/fix16/fix16_screen_plane.h>

int
main(void)
{
	char kind[4];

	while (scanf("%3s", kind) == 1) {
		fix16_mat43_t m;

		memset(&m, 0, sizeof(m));
		if (strcmp(kind, "r") == 0) {
			int32_t x, y, tz;
			uint32_t width, height, span;
			fix16_screen_ramp_t ramp;

			if (scanf("%" SCNd32 " %" SCNd32 " %" SCNd32 " %" SCNu32 " %" SCNu32 " %" SCNu32, &x, &y, &tz,
			    &width, &height, &span) != 6) {
				return 2;
			}
			m.rotation.row[2].x = x;
			m.rotation.row[2].y = y;
			m.translation.z = tz;
			fix16_screen_plane_ramp_calc(&ramp, &m, width, height, span);
			printf("%" PRId32 " %" PRId32 " %" PRId32 "\n", ramp.start, ramp.line, ramp.dot);
		} else if (strcmp(kind, "m") == 0) {
			int32_t z[3], t[3];

			if (scanf("%" SCNd32 " %" SCNd32 " %" SCNd32 " %" SCNd32 " %" SCNd32 " %" SCNd32, &z[0], &z[1], &z[2],
			    &t[0], &t[1], &t[2]) != 6) {
				return 2;
			}
			for (int i = 0; i < 3; i++) {
				m.rotation.row[i].z = z[i];
			}
			m.translation.x = t[0];
			m.translation.y = t[1];
			m.translation.z = t[2];
			fix16_screen_plane_mirror_z(&m);
			printf("%" PRId32 " %" PRId32 " %" PRId32 " %" PRId32 " %" PRId32 " %" PRId32 "\n", m.rotation.row[0].z,
			    m.rotation.row[1].z, m.rotation.row[2].z, m.translation.x, m.translation.y, m.translation.z);
		} else if (strcmp(kind, "d") == 0) {
			int32_t x, y, z, tz, view;
			uint32_t cx, cy, width, height, largest;
			fix16_screen_depth_t depth;
			fix16_screen_ramp_t ramp;

			if (scanf("%" SCNd32 " %" SCNd32 " %" SCNd32 " %" SCNd32 " %" SCNu32 " %" SCNu32 " %" SCNd32 " %" SCNu32
			    " %" SCNu32 " %" SCNu32, &x, &y, &z, &tz, &cx, &cy, &view, &width, &height, &largest) != 10) {
				return 2;
			}
			m.rotation.row[2].x = x;
			m.rotation.row[2].y = y;
			m.rotation.row[2].z = z;
			m.translation.z = tz;
			fix16_screen_plane_depth_calc(&depth, &m, cx, cy, view);

			const uint64_t reach = fix16_screen_plane_depth_reach(&depth, width, height);
			const int32_t shift = fix16_screen_plane_shift_calc(depth.distance, 7, reach, largest, 44, 18);

			fix16_screen_plane_table_ramp_calc(&ramp, &depth, 7, shift);
			printf("%" PRId64 " %" PRId64 " %" PRId64 " %" PRId32 " %" PRId64 " %" PRIu64 " %" PRId32 " %" PRId32 " %" PRId32
			    " %" PRId32 "\n", depth.start, depth.line, depth.dot, depth.distance,
			    fix16_screen_plane_depth_least(&depth, width, height), reach, shift, ramp.start, ramp.line, ramp.dot);
		} else if (strcmp(kind, "s") == 0) {
			int32_t distance;
			int64_t least;
			uint32_t span, steps;
			fix16_screen_scale_t scale;

			if (scanf("%" SCNd32 " %" SCNd64 " %" SCNu32 " %" SCNu32, &distance, &least, &span, &steps) != 4) {
				return 2;
			}
			fix16_screen_plane_scale_start(&scale, distance, least, span, steps);
			for (uint32_t i = 0; i <= steps; i++) {
				printf("%" PRId32 "%c", fix16_screen_plane_scale_next(&scale), (i == steps) ? '\n' : ' ');
			}
		} else {
			return 2;
		}
	}

	return 0;
}
