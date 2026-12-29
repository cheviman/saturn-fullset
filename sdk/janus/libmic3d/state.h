/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_STATE_H_
#define _MIC3D_STATE_H_

#include <assert.h>

#include <cpu/dual.h>

#include <gamemath/fix16.h>

#include "mic3d.h"

typedef struct render render_t;
typedef struct sort sort_t;
typedef struct tlist tlist_t;
typedef struct light light_t;
typedef struct gst gst_t;
typedef struct mstack mstack_t;

typedef struct {
    workarea_mic3d_t *workarea;
    render_t *render;
    sort_t *sort;
    tlist_t *tlist;
    mstack_t *mstack;
    light_t *light;
    gst_t *gst;
} state_t;

extern state_t __state;

/* Whether a list of meshes is posted to the slave and not waited for
 * (render_meshes_post, #1140): the master's. In state.c, which every call
 * links already, and set by batch.c, which only a program that posts links */
extern uint32_t __meshes_posted;

/* What every call of libmic3d's that reads or writes its state starts with:
 * between render_meshes_post and render_meshes_wait the slave owns it, so a
 * call on the master stops here, the assert naming it. The slave's own calls
 * are its job's */
#define POSTED_CHECK()                                                      \
    assert(((__meshes_posted == 0) ||                                       \
        (cpu_dual_executor_get() != CPU_MASTER)) &&                         \
        "libmic3d is not called between render_meshes_post and "            \
        "render_meshes_wait")

#endif /* _MIC3D_STATE_H_ */
