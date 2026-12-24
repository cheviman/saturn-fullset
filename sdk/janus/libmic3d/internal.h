/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_INTERNAL_H_
#define _MIC3D_INTERNAL_H_

#include "mic3d/sizes.h"

#include "render.h"
#include "sort.h"
#include "tlist.h"
#include "camera.h"
#include "cull.h"
#include "occlude.h"
#include "display.h"
#include "light.h"
#include "state.h"
#include "gst.h"
#include "points.h"
#include "slave.h"
#include "shade.h"

static_assert(sizeof(sort_single_t) == STRUCT_MIC3D_SORT_SINGLES_BYTE_SIZE);
static_assert(sizeof(vdp1_cmdt_t) == STRUCT_MIC3D_CMDTS_BYTE_SIZE);
static_assert(sizeof(depth_value_t) == STRUCT_MIC3D_DEPTH_VALUES_BYTE_SIZE);
static_assert(sizeof(screen_point_t) == STRUCT_MIC3D_SCREEN_POINTS_BYTE_SIZE);
static_assert(sizeof(fix16_mat43_t) == STRUCT_MIC3D_RENDER_MATRICES_BYTE_SIZE);
static_assert(sizeof(fix16_mat33_t) == STRUCT_MIC3D_LIGHT_MATRICES_BYTE_SIZE);
static_assert(sizeof(rgb1555_t) == STRUCT_MIC3D_COLORS_BYTE_SIZE);
static_assert(sizeof(pipeline_t) == STRUCT_MIC3D_WORK_BYTE_SIZE);

#endif /* _MIC3D_INTERNAL_H_ */
