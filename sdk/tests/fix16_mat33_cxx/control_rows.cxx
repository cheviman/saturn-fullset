/**
 *    Name:         control_rows.cxx
 *    Description:  The control of #354: fix16_mat33_t's constructor from three rows as gamemath had it before
 *                  #354, declared and defined nowhere, in a struct of its own beside janus.h. A program that
 *                  calls it compiles and does not link: fix16_mat33_cxx.py builds it and it must stop on
 *                  "undefined reference to" this constructor, mangled.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

struct control_mat33_t {
	fix16_vec3_t row[FIX16_MAT33_ROWS];

	control_mat33_t(const fix16_vec3_t& row0, const fix16_vec3_t& row1, const fix16_vec3_t& row2);
};

int
main()
{
	const fix16_vec3_t row{fix16_t{1L}, fix16_t{2L}, fix16_t{3L}};
	const control_mat33_t m{row, row, row};

	while (true) {
		(void)m;
	}

	return 0;
}
