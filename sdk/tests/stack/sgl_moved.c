/**
 *    Name:         sgl_moved.c
 *    Description:  stack_sgl_moved's work area (#746): libsgl's default one with the program's own TransList and
 *                  MasterStack, which libsgl's start reads for the master's stack's end
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A program on the SGL face defines its work area (spec/sgl/system.md, "The symbols the libraries use and none of
 *    them defines"); this one takes libsgl's workarea.c for all of it but the system area's two variables
 *    (SGL_WORK_SYSTEM_OWN), so libsgl.a's workarea.o is not linked. The places are the ones system.md measured SGL
 *    with as controls: the list at 060FD000 ("The system area: the transfer list and the master's stack") and the
 *    stack's top 1 KB below the default, both still in the system area and the list below the stack. The stack's end
 *    libsgl's start must give is then 060FD100 (060FD000 + 240, rounded up to the guard's 256 bytes), its top
 *    060FF000: tests/stack.py's SGL_MOVED_* keep these in step.
 */

#define SGL_WORK_SYSTEM_OWN
#include "workarea.c"

#define SGL_MOVED_MASTER_STACK	0x060FF000UL
#define SGL_MOVED_TRANS_LIST	0x060FD000UL

const void *MasterStack = (const void *)SGL_MOVED_MASTER_STACK;
const void *TransList = (const void *)SGL_MOVED_TRANS_LIST;
