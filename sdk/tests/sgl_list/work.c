/**
 *    Name:         work.c
 *    Description:  The work area of libsgl's list test (#18, #271): the 22 variables a program defines
 *                  (spec/sgl/system.md, #260), with the sizes of one of list_limits.txt's programs
 *    Version:      0.2.1
 *    Created:      30-11-2026
 *    Modified:     06-12-2026
 *                  07-12-2026 (0.2.0: room below SpriteBuf, and replay_work_clear, #509)
 *                  14-12-2026 (0.2.1: SortList on the contract's boundary, 32768, so sgl_list_depth fits, #802)
 *    Author:       Sebastian Toyos
 *
 *    The buffers have the sizes of libsgl's own work area (workarea.c), whatever the variables say, as the
 *    records' programs had theirs at the usual size (list_limits.txt). sgl_list.py gives the four sizes
 *    (WORK_*), from the records. On the PC the variables aren't const, so that one program runs every part
 *    (this file doesn't include sl_def.h there), and the buffers are larger, since a pointer is.
 *
 *    SpriteBuf has room below it: a frame with more sprites than its half has entries goes on below the half
 *    (sprite.md, "Where a command is built", #509), and list_limits.txt's SpriteBufSize 360 frames have up to 20
 *    sprites in halves of 5 entries. Above it, the buffer's USUAL_SPRITE_BUF_SIZE is room for those frames' polygons.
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
/* SortList on the boundary libsgl's contract asks (workarea.c): a power of two at least its size, 32768 for 20472
 * bytes. Not workarea.c's 0x10000: sgl_list_depth's program ends within 48 KB of SGL's system area, and a 64 KB
 * boundary puts up to 64 KB of fill before the list, as round sdk01-r6's 2 KB of code did (#802). */
#define USUAL_SORT_LIST_ALIGN	0x8000
#define BUF_ALIGN		8

/* The entries below SpriteBuf (above): list_limits.txt's frames of 20 sprites go 15 below half 0's first entry. */
#define SPRITE_BUF_LEAD		(32 * 36)

void replay_work_clear(void);
void replay_work_pattern(void);

#ifdef SGL_HOST_TEST

#define HOST_TIMES	4

static _Alignas(BUF_ALIGN) uint8_t _pbuffer[USUAL_PBUFFER_SIZE * HOST_TIMES];
static _Alignas(BUF_ALIGN) uint8_t _sprite_buf[SPRITE_BUF_LEAD + USUAL_SPRITE_BUF_SIZE * HOST_TIMES];
static _Alignas(BUF_ALIGN) uint8_t _sort_list[USUAL_SORT_LIST_SIZE * HOST_TIMES];

/* Zbuffer is only an address on the PC: list.c writes &Zbuffer into a table's link longwords (#319), which
 * sgl_list.py leaves out, and nothing of libsgl's reads the buffer (as the disc's, below). */
static _Alignas(BUF_ALIGN) uint8_t _zbuffer[BUF_ALIGN];

const void *Zbuffer = _zbuffer;
const void *Pbuffer = _pbuffer;
const void *SpriteBuf = &_sprite_buf[SPRITE_BUF_LEAD];
const void *SortList = _sort_list;

uint16_t MaxVertices = USUAL_MAX_VERTICES;
uint16_t MaxPolygons = USUAL_MAX_POLYGONS;
uint32_t SortListSize = USUAL_SORT_LIST_SIZE;
uint32_t SpriteBufSize = USUAL_SPRITE_BUF_SIZE;

void replay_sizes(uint32_t polygons, uint32_t vertices, uint32_t sort_list, uint32_t sprite_buf);

void _sgl_list_work_read(void);

void
replay_sizes(uint32_t polygons, uint32_t vertices, uint32_t sort_list, uint32_t sprite_buf)
{
	MaxPolygons = (uint16_t)polygons;
	MaxVertices = (uint16_t)vertices;
	SortListSize = sort_list;
	SpriteBufSize = sprite_buf;
	/* draw_list_work reads the work area through libsgl's draw_list_work_t, filled from these at slInitSystem: SGL's
	 * are constants a program defines, which only this test changes (#579). */
	_sgl_list_work_read();
}

#else

#include <sys/cdefs.h>

#include <sgl.h>

#include "sgl_layout.h"

/* The buffers the list doesn't use, at their smallest: nothing of libsgl's touches them. */
#define UNUSED_BUF_SIZE		16

static uint8_t _unused_buf[UNUSED_BUF_SIZE] __aligned(BUF_ALIGN);
static uint8_t _pbuffer[USUAL_PBUFFER_SIZE] __aligned(BUF_ALIGN);
static uint8_t _sprite_buf[SPRITE_BUF_LEAD + USUAL_SPRITE_BUF_SIZE] __aligned(BUF_ALIGN);
static uint8_t _sort_list[USUAL_SORT_LIST_SIZE] __aligned(USUAL_SORT_LIST_ALIGN);

const void *CommandBuf = _unused_buf;
const void *CLOfstBuf = _unused_buf;
const void *Zbuffer = _unused_buf;
const void *Pbuffer = _pbuffer;
const void *SpriteBuf = &_sprite_buf[SPRITE_BUF_LEAD];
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

/* SpriteBuf as a program starts with it, the room below included: the records' program cleared it before
 * slInitSystem (sprite.md, "The tables"), and each file of records is a program of its own. */
void
replay_work_clear(void)
{
	for (uint32_t k = 0; k < sizeof(_sprite_buf); k++) {
		_sprite_buf[k] = 0;
	}
}

/* As sprite.md's probe filled it (#386 item 12): each word of SpriteBuf names itself, so a word a command keeps
 * says the entry and the half it came from. */
void
replay_work_pattern(void)
{
	uint16_t * const words = (uint16_t *)(uintptr_t)SpriteBuf;

	for (uint32_t k = 0; k < (SpriteBufSize / sizeof(uint16_t)); k++) {
		words[k] = (uint16_t)k;
	}
}
