/**
 *    Name:         screen_plane_driver.c
 *    Description:  Runs gamemath's fix16_screen_plane.h on the PC for screen_plane.py (#615): one case a line in,
 *                  one result a line out
 *    Version:      0.1.1
 *    Created:      09-12-2026
 *    Modified:     24-12-2026 (0.1.1: sdk/host in the stand-in's place, #960)
 *    Author:       Sebastian Toyos
 *
 *    "r x y tz width height span" prints the ramp's start, line and dot as signed decimals; "m z0 z1 z2 tx ty tz"
 *    prints the matrix's z column and translation after fix16_screen_plane_mirror_z. The values are decimal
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
		} else {
			return 2;
		}
	}

	return 0;
}
