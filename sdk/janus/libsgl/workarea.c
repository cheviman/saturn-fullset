/**
 *    Name:         workarea.c
 *    Description:  The work area a libsgl program gets when it defines none (#269): the 22 variables interface.json
 *                  marks defined_by program, with SaturnRingLib's defaults as spec/sgl/system.md measured them
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    SGL's libraries read these variables and none of them defines them (system.md, "The symbols the libraries
 *    use and none of them defines", #260): SaturnRingLib's own workarea.c does, sized by its SGL_MAX_* settings.
 *    A program on libsgl that defines them all keeps its own: this object is in libsgl.a, and ld takes an
 *    archive's object only for a symbol still undefined. One that defines none gets these, with the sizes
 *    system.md gives for SaturnRingLib's defaults ("The work area with SaturnRingLib's defaults"): every buffer
 *    in the program's own BSS, as there, and the two addresses in the system area above the heap.
 *
 *    //? The buffers' order is not SaturnRingLib's (system.md: whether SGL needs that order, or only each
 *    buffer's size and alignment, is not measured). libsgl reads none of the buffers yet: only MasterStack and
 *    TransList are read, by the start (start.c, sgl-crt0.sx).
 */

#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "include/sl_def.h"

/* SaturnRingLib's defaults (system.md, #260): SGL_MAX_VERTICES, SGL_MAX_POLYGONS, SGL_MAX_EVENTS, SGL_MAX_WORKS
 * and SGL_SLAVE_BUF_SIZE, which the measured program was built with. */
#define SGL_WORK_MAX_VERTICES		2500
#define SGL_WORK_MAX_POLYGONS		1700
#define SGL_WORK_MAX_EVENTS		64
#define SGL_WORK_MAX_WORKS		256
#define SGL_WORK_SLAVE_BUF_SIZE		71680

/* What the variables held at main with those defaults (system.md): the event's and the work's sizes are
 * sizeof(EVENT) and sizeof(WORK) (interface_check.c asserts 128 and 64). */
#define SGL_WORK_EVENT_SIZE		128
#define SGL_WORK_WORK_SIZE		64
#define SGL_WORK_SORT_LIST_SIZE		20472
#define SGL_WORK_SPRITE_BUF_SIZE	122832

/* The buffers' sizes, each the distance system.md measured to the next buffer, and what it matches there:
 * CLOfstBuf 32 x 3 x 32, Pbuffer 16 bytes per vertex. */
#define SGL_WORK_CLOFST_BUF_SIZE	(32 * 3 * 32)
#define SGL_WORK_PBUFFER_SIZE		(16 * SGL_WORK_MAX_VERTICES)
/* //? Zbuffer's size is not given: 31504 bytes is the distance to SortList, which sat on a 0x10000 boundary
 * there, so it holds the alignment's padding too. The distance, as an upper bound. */
#define SGL_WORK_ZBUFFER_SIZE		31504
/* SortList sat at 0x06050000, "on a boundary that is a power of two at least its size" (system.md): the
 * measured boundary. */
#define SGL_WORK_SORT_LIST_ALIGN	0x10000

/* The system area at the top of high work RAM (system.md, "The memory map"): 0x060FB800 to 0x060FFC00, TransList
 * at its start and the master's stack below its end. The heap runs from the end of the BSS to TransList. */
#define SGL_WORK_TRANS_LIST		0x060FB800
#define SGL_WORK_MASTER_STACK		0x060FFC00

_Static_assert(sizeof(EVENT) == SGL_WORK_EVENT_SIZE, "EventSize is sizeof(EVENT)");
_Static_assert(sizeof(WORK) == SGL_WORK_WORK_SIZE, "WorkSize is sizeof(WORK)");

/* Four-aligned, as SGL reads its buffers 32 bits at a time (system.md, "The texture table": a table at 2 mod 4
 * took an address error). */
static uint8_t _command_buf[SGL_WORK_SLAVE_BUF_SIZE] __aligned(4);
static uint8_t _clofst_buf[SGL_WORK_CLOFST_BUF_SIZE] __aligned(4);
static uint8_t _pbuffer[SGL_WORK_PBUFFER_SIZE] __aligned(4);
static uint8_t _sprite_buf[SGL_WORK_SPRITE_BUF_SIZE] __aligned(4);
static uint8_t _zbuffer[SGL_WORK_ZBUFFER_SIZE] __aligned(4);
static uint8_t _sort_list[SGL_WORK_SORT_LIST_SIZE] __aligned(SGL_WORK_SORT_LIST_ALIGN);

const uint16_t MaxVertices = SGL_WORK_MAX_VERTICES;
const uint16_t MaxPolygons = SGL_WORK_MAX_POLYGONS;
const uint16_t MaxEvents = SGL_WORK_MAX_EVENTS;
const uint16_t MaxWorks = SGL_WORK_MAX_WORKS;
const uint16_t EventSize = SGL_WORK_EVENT_SIZE;
const uint16_t WorkSize = SGL_WORK_WORK_SIZE;
const uint32_t SortListSize = SGL_WORK_SORT_LIST_SIZE;
const uint32_t SpriteBufSize = SGL_WORK_SPRITE_BUF_SIZE;

const void *CommandBuf = _command_buf;
const void *CLOfstBuf = _clofst_buf;
const void *Pbuffer = _pbuffer;
const void *SpriteBuf = _sprite_buf;
const void *Zbuffer = _zbuffer;
const void *SortList = _sort_list;

EVENT EventBuf[SGL_WORK_MAX_EVENTS];
WORK WorkBuf[SGL_WORK_MAX_WORKS];
EVENT *RemainEvent[SGL_WORK_MAX_EVENTS];
WORK *RemainWork[SGL_WORK_MAX_WORKS];

const void *TransList = (const void *)SGL_WORK_TRANS_LIST;
const void *MasterStack = (const void *)SGL_WORK_MASTER_STACK;

/* //? PCM_Work and PCM_WkSize are not in system.md's measurement of the work area (#260): no PCM buffer, until
 * the spec gives one. Nothing in libsgl reads them. */
const void *PCM_Work = NULL;
const uint32_t PCM_WkSize = 0;
