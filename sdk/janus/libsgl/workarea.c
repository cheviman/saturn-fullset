/**
 *    Name:         workarea.c
 *    Description:  SGL's work area with SaturnRingLib's defaults (#269): the variables a program defines, given
 *                  here for a program that defines none, from spec/sgl/system.md
 *    Version:      0.2.0
 *    Created:      28-11-2026
 *    Modified:     02-12-2026 (0.1.1: SGL_WORK_EVENT_LISTS_OWN, #402)
 *                  14-12-2026 (0.1.2: SGL_WORK_SYSTEM_OWN, #746)
 *                  21-12-2026 (0.2.0: the sizes a SaturnRingLib program's build gives, #932)
 *    Author:       Sebastian Toyos
 *
 *    SGL's libraries leave these 22 variables to the program (system.md, "The symbols the libraries use and none
 *    of them defines", #260), and SaturnRingLib keeps the buffers in the program's own BSS. This object is pulled
 *    from libsgl.a only when a program defines none of them: libsgl's start reads MasterStack, so a program with a
 *    work area of its own (SaturnRingLib's workarea.c) keeps its own, and one that defines some of them and not
 *    MasterStack gets a duplicate symbol at the link.
 *
 *    The values are srl_probe's at main, built with SaturnRingLib's defaults (system.md, "The work area with
 *    SaturnRingLib's defaults").
 */

#include <stddef.h>
#include <stdint.h>

#include "include/sl_def.h"
#include "sgl_layout.h"

/* SaturnRingLib's SGL_MAX_VERTICES, SGL_MAX_POLYGONS, SGL_MAX_EVENTS, SGL_MAX_WORKS and SGL_SLAVE_BUF_SIZE: its defaults
 * in libsgl.a, and what each program's makefile gives when shared.mk compiles this file with the program (#932, the
 * SRC/workarea.c of the folder sdk/cmake/saturnringlib.cmake makes). */
#ifndef SGL_MAX_VERTICES
#define SGL_MAX_VERTICES		2500
#endif
#ifndef SGL_MAX_POLYGONS
#define SGL_MAX_POLYGONS		1700
#endif
#ifndef SGL_MAX_EVENTS
#define SGL_MAX_EVENTS			64
#endif
#ifndef SGL_MAX_WORKS
#define SGL_MAX_WORKS			256
#endif
#ifndef SGL_SLAVE_BUF_SIZE
#define SGL_SLAVE_BUF_SIZE		71680
#endif

/* The commands of a frame's list: the polygons and six more (interface.json, SpriteVRAM's area after SGL's list) */
#define SGL_WORK_COMMANDS		(SGL_MAX_POLYGONS + 6)

/* SortListSize and SpriteBufSize: 12 bytes a command, the SCU's indirect table, and a 36-byte entry a command in two
 * halves (sprite.md, #509). With 1700 polygons they are the 20472 and 122832 measured. */
#define SGL_WORK_SORT_LIST_SIZE		(12 * SGL_WORK_COMMANDS)
#define SGL_WORK_SPRITE_BUF_SIZE	(2 * 36 * SGL_WORK_COMMANDS)

/* The buffers' sizes, the distances between them in srl_probe's BSS: CommandBuf SaturnRingLib's
 * SGL_SLAVE_BUF_SIZE, CLOfstBuf 32 x 3 x 32, Pbuffer 16 bytes for each vertex, Zbuffer to the next */
#define SGL_WORK_CLOFST_BUF_SIZE	(32 * 3 * 32)
#define SGL_WORK_PBUFFER_SIZE		(16 * SGL_MAX_VERTICES)
#define SGL_WORK_ZBUFFER_SIZE		31504

/* SortList sat at 06050000: the contract asks a boundary that is a power of two at least its size. //? Whether
 * SGL needs 0x10000 or only the 32768 its size asks is not measured: 0x10000, as measured. */
#define SGL_WORK_SORT_LIST_ALIGN	0x10000

/* The buffers' words: four-aligned, as the arrays SaturnRingLib's workarea.c defines. //? Whether SGL needs more
 * than that of each buffer, or their order, is not measured (system.md). */
#define SGL_WORK_BUF_ALIGN		4

static uint8_t _sgl_command_buf[SGL_SLAVE_BUF_SIZE] __aligned(SGL_WORK_BUF_ALIGN);
static uint8_t _sgl_clofst_buf[SGL_WORK_CLOFST_BUF_SIZE] __aligned(SGL_WORK_BUF_ALIGN);
static uint8_t _sgl_pbuffer[SGL_WORK_PBUFFER_SIZE] __aligned(SGL_WORK_BUF_ALIGN);
static uint8_t _sgl_sprite_buf[SGL_WORK_SPRITE_BUF_SIZE] __aligned(SGL_WORK_BUF_ALIGN);
static uint8_t _sgl_zbuffer[SGL_WORK_ZBUFFER_SIZE] __aligned(SGL_WORK_BUF_ALIGN);
static uint8_t _sgl_sort_list[SGL_WORK_SORT_LIST_SIZE] __aligned(SGL_WORK_SORT_LIST_ALIGN);

const void *CommandBuf = _sgl_command_buf;
const void *CLOfstBuf = _sgl_clofst_buf;
const void *Pbuffer = _sgl_pbuffer;
const void *SpriteBuf = _sgl_sprite_buf;
const void *Zbuffer = _sgl_zbuffer;
const void *SortList = _sgl_sort_list;

/* A program that places the system area's two variables itself, with the rest of the work area as here
 * (sdk/tests/stack's stack_sgl_moved: libsgl's start reads them for the master's stack's end, #746), defines
 * SGL_WORK_SYSTEM_OWN and includes this file for the rest. */
#ifndef SGL_WORK_SYSTEM_OWN
const void *MasterStack = (const void *)SGL_MASTER_STACK;
const void *TransList = (const void *)SGL_TRANS_LIST;
#endif

/* //? What slInitSystem puts in the event and work lists is not in spec/ (#306). A program that places these four
 * arrays itself, where their neighbours are its own (sdk/tests/sgl_events/open.c, #402), defines
 * SGL_WORK_EVENT_LISTS_OWN and includes this file for the rest. */
#ifndef SGL_WORK_EVENT_LISTS_OWN
EVENT EventBuf[SGL_MAX_EVENTS];
WORK WorkBuf[SGL_MAX_WORKS];
EVENT *RemainEvent[SGL_MAX_EVENTS];
WORK *RemainWork[SGL_MAX_WORKS];
#endif

const uint16_t EventSize = sizeof(EVENT);
const uint16_t WorkSize = sizeof(WORK);
const uint16_t MaxVertices = SGL_MAX_VERTICES;
const uint16_t MaxPolygons = SGL_MAX_POLYGONS;
const uint16_t MaxEvents = SGL_MAX_EVENTS;
const uint16_t MaxWorks = SGL_MAX_WORKS;
const uint32_t SortListSize = SGL_WORK_SORT_LIST_SIZE;
const uint32_t SpriteBufSize = SGL_WORK_SPRITE_BUF_SIZE;

/* //? The sound driver's work area is not measured (#251): none. */
const void *PCM_Work = NULL;
const uint32_t PCM_WkSize = 0;
