/**
 *    Name:         work.c
 *    Description:  The work area of libsgl's list test (#18, #271): the 22 variables a program defines
 *                  (spec/sgl/system.md, #260), with the sizes of one of list_limits.txt's programs
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     06-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The buffers have the sizes of libsgl's own work area (workarea.c), whatever the variables say, as the
 *    records' programs had theirs at the usual size (list_limits.txt). sgl_list.py gives the four sizes
 *    (WORK_*), from the records. On the PC the variables aren't const, so that one program runs every part
 *    (this file doesn't include sl_def.h there), and the buffers are larger, since a pointer is.
 */

#include <stddef.h>
#include <stdint.h>

/* workarea.c's: SaturnRingLib's defaults (system.md, #260). */
#define USUAL_MAX_VERTICES	2500
#define USUAL_MAX_POLYGONS	1700
#define USUAL_MAX_EVENTS	64
#define USUAL_MAX_WORKS		256
#define USUAL_SORT_LIST_SIZE	20472
#define USUAL_SPRITE_BUF_SIZE	122832
#define USUAL_PBUFFER_SIZE	(16 * USUAL_MAX_VERTICES)
#define USUAL_SORT_LIST_ALIGN	0x10000
#define BUF_ALIGN		8

#ifdef SGL_HOST_TEST

#define HOST_TIMES	4

static _Alignas(BUF_ALIGN) uint8_t _pbuffer[USUAL_PBUFFER_SIZE * HOST_TIMES];
static _Alignas(BUF_ALIGN) uint8_t _sprite_buf[USUAL_SPRITE_BUF_SIZE * HOST_TIMES];
static _Alignas(BUF_ALIGN) uint8_t _sort_list[USUAL_SORT_LIST_SIZE * HOST_TIMES];

/* Zbuffer is only an address on the PC: list.c writes &Zbuffer into a table's link longwords (#319), which
 * sgl_list.py leaves out, and nothing of libsgl's reads the buffer (as the disc's, below). */
static _Alignas(BUF_ALIGN) uint8_t _zbuffer[BUF_ALIGN];

const void *Zbuffer = _zbuffer;
const void *Pbuffer = _pbuffer;
const void *SpriteBuf = _sprite_buf;
const void *SortList = _sort_list;

uint16_t MaxVertices = USUAL_MAX_VERTICES;
uint16_t MaxPolygons = USUAL_MAX_POLYGONS;
uint32_t SortListSize = USUAL_SORT_LIST_SIZE;
uint32_t SpriteBufSize = USUAL_SPRITE_BUF_SIZE;

void replay_sizes(uint32_t polygons, uint32_t vertices, uint32_t sort_list, uint32_t sprite_buf);

void
replay_sizes(uint32_t polygons, uint32_t vertices, uint32_t sort_list, uint32_t sprite_buf)
{
	MaxPolygons = (uint16_t)polygons;
	MaxVertices = (uint16_t)vertices;
	SortListSize = sort_list;
	SpriteBufSize = sprite_buf;
}

#else

#include <sys/cdefs.h>

#include <sgl.h>

#include "sgl_layout.h"

/* The buffers the list doesn't use, at their smallest: nothing of libsgl's touches them. */
#define UNUSED_BUF_SIZE		16

static uint8_t _unused_buf[UNUSED_BUF_SIZE] __aligned(BUF_ALIGN);
static uint8_t _pbuffer[USUAL_PBUFFER_SIZE] __aligned(BUF_ALIGN);
static uint8_t _sprite_buf[USUAL_SPRITE_BUF_SIZE] __aligned(BUF_ALIGN);
static uint8_t _sort_list[USUAL_SORT_LIST_SIZE] __aligned(USUAL_SORT_LIST_ALIGN);

const void *CommandBuf = _unused_buf;
const void *CLOfstBuf = _unused_buf;
const void *Zbuffer = _unused_buf;
const void *Pbuffer = _pbuffer;
const void *SpriteBuf = _sprite_buf;
const void *SortList = _sort_list;

const void *MasterStack = (const void *)SGL_MASTER_STACK;
const void *TransList = (const void *)SGL_TRANS_LIST;

EVENT EventBuf[USUAL_MAX_EVENTS];
WORK WorkBuf[USUAL_MAX_WORKS];
EVENT *RemainEvent[USUAL_MAX_EVENTS];
WORK *RemainWork[USUAL_MAX_WORKS];

const uint16_t EventSize = sizeof(EVENT);
const uint16_t WorkSize = sizeof(WORK);
const uint16_t MaxVertices = WORK_MAX_VERTICES;
const uint16_t MaxPolygons = WORK_MAX_POLYGONS;
const uint16_t MaxEvents = USUAL_MAX_EVENTS;
const uint16_t MaxWorks = USUAL_MAX_WORKS;
const uint32_t SortListSize = WORK_SORT_LIST_SIZE;
const uint32_t SpriteBufSize = WORK_SPRITE_BUF_SIZE;

const void *PCM_Work = NULL;
const uint32_t PCM_WkSize = 0;

#endif
