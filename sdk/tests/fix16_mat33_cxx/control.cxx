/**
 *    Name:         control.cxx
 *    Description:  The control of fix16_mat33_cxx (#339): fix16_mat33_t's constructor as it was before #339, the
 *                  row array initialized with parentheses around its braced list, in a struct of its own beside
 *                  janus.h. fix16_mat33_cxx.py builds it and it must not build: under -std=c++20 it stops on
 *                  "could not convert", and under the SDK's -std=c++17 with -Werror on the warning
 *                  "list-initializer for non-class type must not be parenthesized".
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

struct control_mat33_t {
    fix16_vec3_t row[FIX16_MAT33_ROWS];

    constexpr control_mat33_t(
        // Row 0
        fix16_t m00, fix16_t m01, fix16_t m02,
        // Row 1
        fix16_t m10, fix16_t m11, fix16_t m12,
        // Row 2
        fix16_t m20, fix16_t m21, fix16_t m22)
        : row({// Row 0
               {m00, m01, m02},
               // Row 1
               {m10, m11, m12},
               // Row 2
               {m20, m21, m22}}) {}
};

int
main()
{
	const control_mat33_t m{
		fix16_t{1}, fix16_t{2}, fix16_t{3},
		fix16_t{4}, fix16_t{5}, fix16_t{6},
		fix16_t{7}, fix16_t{8}, fix16_t{9}};

	while (true) {
		(void)m;
	}

	return 0;
}
