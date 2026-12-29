/**
 *    Name:         list_internal.h
 *    Description:  What libsgl's drawing modules share (#18): the frame's VDP1 list, from spec/sgl/sprite.md
 *    Version:      0.9.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.1.1: _sgl_words_swap, #401)
 *                  07-12-2026 (0.2.0: the commands in SpriteBuf's entries and halves, the models kept apart, #509)
 *                  07-12-2026 (0.2.1: the 16th word never written, #509)
 *                  08-12-2026 (0.3.0: the corners turned by Janus's vdp1/corners.h, _sgl_words_swap gone; the
 *                  polygons' rule with the four outside, #526)
 *                  08-12-2026 (0.4.0: the list is liblayer2d's draw_list_work: a sprite taken by its z, the far limit
 *                  draw_list's, SGL's work area read again by the PC test, #579)
 *                  08-12-2026 (0.5.0: a model is a record of draw_list_work's reserve, its place in the call order
 *                  draw_list_work's, #579)
 *                  09-12-2026 (0.6.0: a model keeps the matrix in gamemath's layout, which libmic3d's model_draw
 *                  takes, #586)
 *                  24-12-2026 (0.8.0: a model of slPutPolygonX's keeps its light, and _sgl_list_frames, #933)
 *                  24-12-2026 (0.8.1: that light in polygon.c, which only a program with slInitGouraud links, #933)
 *                  25-12-2026 (0.9.0: a model keeps the matrix's rotation, the light and the depth's limits, its points
 *                  placed in the call, and may be drawn before slSynch, #1043, #1044)
 *    Author:       Sebastian Toyos
 *
 *    The list is liblayer2d's draw_list_work (#579), in SGL's work area. A sprite's command is built in an entry of
 *    SpriteBuf when it is called; a model's points are placed in the call, and its faces are drawn by the slave from
 *    then on, or by slSynch, each one drawn taking its entry then (sprite.md, "Where a command is built", #386
 *    item 12; "When SGL reads a model", #1043). slSynch also sorts each window's commands, and the list goes to VDP1
 *    VRAM in the V-blank-out that follows a slSynch that waits for one (list.c, system.md's slSynch).
 */

#ifndef _JANUS_SGL_LIST_INTERNAL_H_
#define _JANUS_SGL_LIST_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

#include "math_internal.h"
#include "../liblayer2d/draw_list_work.h"

#include <gamemath/lcg.h>

/* A command table's words (VDP1 User's Manual ST-013-R3, chapter 6): CMDCTRL to CMDGRDA and one the VDP1
 * doesn't read. */
#define SGL_CMD_WORDS	16
#define SGL_CMD_CTRL	0
#define SGL_CMD_LINK	1
#define SGL_CMD_PMOD	2
#define SGL_CMD_COLR	3
#define SGL_CMD_SRCA	4
#define SGL_CMD_SIZE	5
#define SGL_CMD_XA	6
#define SGL_CMD_YA	7
#define SGL_CMD_XB	8
#define SGL_CMD_YB	9
#define SGL_CMD_XC	10
#define SGL_CMD_YC	11
#define SGL_CMD_XD	12
#define SGL_CMD_YD	13
#define SGL_CMD_GRDA	14

/* CMDCTRL's direction bits (ST-013-R3, 6.1): across and down. */
#define SGL_CTRL_FLIP_ACROSS	0x0010
#define SGL_CTRL_FLIP_DOWN	0x0020

#define SGL_CORNERS	4

/* An entry of SpriteBuf (sprite.md, "Where a command is built", #386 item 12): 36 bytes, whose first 32 are the
 * VDP1 table. SGL doesn't write its last 4: with SpriteBufSize 360 the bytes of SpriteBuf it wrote went to 536,
 * 572 and 896 for 10, 11 and 20 polygons in the half at 180 (list_limits.txt), 4 short of each frame's last entry's
 * end. libsgl keeps there what the frame's order needs (list.c); no table reads them, and the verdict doesn't
 * compare work RAM (spec/README.md). */
#define SGL_ENTRY_BYTES	36

typedef struct {
	uint16_t command[SGL_CMD_WORDS];
	uint16_t key;
	int16_t next;		/* the next entry of the window's order, by its number in the half */
} sgl_entry_t;

_Static_assert(sizeof(sgl_entry_t) == SGL_ENTRY_BYTES, "an entry is not the 36 bytes SGL builds a command in");

/* The models a frame keeps until slSynch. //? SGL keeps them in its work area, how and how many isn't in spec/: 512
 * records hold the most a frame of sgl_list.py's records reserves, 459 (list_limits, 08-12-2026). Until #579 they
 * were in Janus's heap, doubling from 16 records as the frames asked, so no frame was refused for its count of
 * models (a heap with no room stopped the program); now the 513th model of a frame is refused as MaxPolygons
 * refuses, its call returning 0, and counted (draw_list_work_refused_get). */
#define SGL_MODELS		512

/* A model waiting to be drawn: SGL reads its faces and its ATTRs after the call returns, on the slave (sprite.md,
 * "When SGL reads a model"), so what the call fixes is kept with it. Its points are in Pbuffer when the call returns,
 * from the frame's points before it on. A record of draw_list_work's (draw_list_work_reserve), in list.c's reserve
 * and not in the work area: an entry's words that the face's command doesn't write are what it held before (#509),
 * so the model can't wait in its faces' entries, as a 72-byte slot of SpriteBuf did before. */
typedef struct {
	/* draw_list_work's part: its faces, its window, its points' place and where it goes in the call order. */
	draw_list_work_record_t record;
	/* The current matrix's, in gamemath's layout (#586): what the faces' normals need of it. */
	fix16_mat33_t rotation;
	const void *data;	/* a PDATA, or an XPDATA, which starts the same way */
	FIXED near;
	FIXED light[SGL_MATRIX_COLS];	/* slLight's */
	uint32_t depth_near;	/* slSetDepthLimit's three */
	uint16_t depth_range;
	uint16_t depth_step;
	uint16_t depth_table;	/* slSetDepthTbl's */
	/* slPutPolygon's; without, slDispPolygon's, whose faces take their entries from the half's end, as the sprites. */
	bool perspective;
	bool own_attributes;	/* each face's, or the first one for all of them */
	bool shaded;		/* slPutPolygonX's: data is an XPDATA, whose normals its light (polygon.c) works on */
	bool bring;		/* slNearClipFlag's at the call: without it a UseNearClip face has a second limit (polygon.c) */
} sgl_model_t;

/* slWindow's (polygon.md): the edges and the center, in dots of the screen. Its fifth argument, the far limit, is
 * draw_list_work's (_sgl_list_far_plane). */
typedef struct {
	int16_t left;
	int16_t top;
	int16_t right;
	int16_t bottom;
	int16_t center_x;
	int16_t center_y;
	int16_t depth;		/* slWindow's fifth argument, its Zlimit */
	uint8_t slot;		/* draw_list_work's, of the frame's windows */
} sgl_window_t;

/* slInitSystem's: an empty frame in SpriteBuf's first half, the screen as its window, slZdspLevel's first
 * level. */
void _sgl_list_init(uint16_t width, uint16_t height);

/* SGL's work area handed to draw_list_work again: SpriteBuf and SortList, and their sizes and MaxPolygons as the
 * variables hold them now. _sgl_list_init's; the PC test's too, which changes the sizes between its runs. */
void _sgl_list_work_read(void);

/* A sprite's command at z in this frame's list, in the window the calls are in: its entry, taken from the half's end,
 * with the words as the entry held them (the 16th is never sent, list.c), its key z less the near plane in whole
 * dots; or NULL, with nothing taken, for a z not past the near plane or past the window's far limit, or past
 * MaxPolygons. */
uint16_t *_sgl_list_sprite_take(FIXED z);

/* A model of faces faces and points points in this frame's list, in call order: its record, with draw_list_work's part
 * set, or NULL past MaxPolygons or MaxVertices, with nothing taken. A model of no faces only counts its points. */
sgl_model_t *_sgl_list_model_take(uint32_t faces, uint32_t points);

/* A model's place among the frame's, below SGL_MODELS. */
uint32_t _sgl_list_model_index(const sgl_model_t *model);

/* The window the calls are in, and one of the frame's by its number (sgl_model_t's window). */
const sgl_window_t *_sgl_list_window(void);
/* SGL's generator (list.c): slInitSystem and slSynch step it, a second window's local coordinates table holds it. */
extern lcg_t _sgl_random;
const sgl_window_t *_sgl_list_window_at(uint32_t number);

/* How many frames were closed (_sgl_list_close), the one being closed not included: the last one's number, and one less
 * than the number of the frame the calls are in. */
uint32_t _sgl_list_frames(void);

/* The screen's distance shifted right by slZdspLevel's argument (sprite.md). */
FIXED _sgl_list_near_plane(void);

/* The last z that is drawn: the near plane plus the window's fifth argument, as 64 bits so it can't overflow
 * (draw_list_work_far_get). */
int64_t _sgl_list_far_plane(const sgl_window_t *window, FIXED near);

/* The corner a four-corner command starts at (sprite.md): turns the corners and CMDCTRL. With the four outside the
 * window, the sprites' rule or the polygons' (#513). */
void _sgl_list_corners_turn(uint16_t *command, const sgl_window_t *window, bool polygon);

/* What draws each model of the frame, in call order: the slave from the call on (draw_list_work_record_ready), or
 * slSynch. polygon.c sets it, so a program that draws no models doesn't link it. */
typedef void (*sgl_model_draw_t)(sgl_model_t *model);

void _sgl_list_model_draw_set(sgl_model_draw_t draw);

/* slInitSystem's first step: every model the slave may draw is drawn when it returns, so the slave can be stopped. */
void _sgl_list_finish(void);

/* slSynch's: ends the frame's calls, draws the models that aren't yet and sorts the list in this frame's half, and moves
 * to the other half for the next frame. The list isn't sent yet. */
void _sgl_list_close(void);

/* A slSynch that waits for a V-blank's: the list _sgl_list_close left goes to VDP1 VRAM in the next V-blank-out.
 * A slSynch that returns at once doesn't call it, and its list is never sent (system.md, slSynch, #510). */
void _sgl_list_send(void);

/* The V-blank-out's: puts the list _sgl_list_send gave in VDP1 VRAM. */
void _sgl_list_upload(void);
/* END's 15 words in a command table (list.c): slInitSystem's table 3 and each frame's last (system.md, #350). */
void _sgl_list_end_write(uint32_t table);

#endif /* _JANUS_SGL_LIST_INTERNAL_H_ */
