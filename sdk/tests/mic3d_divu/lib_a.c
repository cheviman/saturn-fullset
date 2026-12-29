/**
 *    Name:         lib_a.c
 *    Description:  sdk/tests/mic3d_divu's overlay DIVUA (#1168): a split frame with its copy of libmic3d, the first of the two,
 *                  and the frame with points on the camera's plane that must not stop (#1192).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include "divu_test.h"
#include "frame.h"

uint32_t
diva_plane(workarea_mic3d_t *workarea, bool plane)
{
	_points = plane ? _plane_points : _front;
	(void)_frame_draw(workarea);
	_points = _front;

	return render_cmdt_count_get();
}

uint32_t
diva_draw(workarea_mic3d_t *workarea)
{
	return _frame_draw(workarea);
}
