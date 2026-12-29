/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include <sys/cdefs.h>

#include <cpu/dual.h>

#include "state.h"

state_t __state;

uint32_t __meshes_posted;

void __attribute__((__cold__, __noinline__))
__posted_call(const char *name __unused)
{
#ifdef DEBUG
    if (cpu_dual_executor_get() == CPU_MASTER) {
        __assert_func(__FILE__, __LINE__, name,
            "libmic3d is not called between render_meshes_post and "
            "render_meshes_wait");
    }
#endif /* DEBUG */
}
