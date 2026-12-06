/**
 *    Name:         list_internal.h
 *    Description:  What libsgl's drawing modules share (#18): the frame's VDP1 list, from spec/sgl/sprite.md
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.1.1: _sgl_words_swap, #401)
 *    Author:       Sebastian Toyos
 *
 *    A drawing call takes slots of the frame in call order: one for a sprite, with its command, or one for
 *    each face of a model, the first one with what the model needs to be drawn later. slSynch closes the
 *    frame: the models become commands, each window's commands are sorted, and the list goes to VDP1 VRAM in
 *    the V-blank-out that follows (list.c).
 */

#ifndef _JANUS_SGL_LIST_INTERNAL_H_
#define _JANUS_SGL_LIST_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include "math_internal.h"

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

/* A model waiting for slSynch: SGL reads it after the call returns (sprite.md, "When SGL reads a model"), so
 * what the call fixes is kept with it. */
typedef struct {
	sgl_matrix_t matrix;
	const void *data;	/* a PDATA, or an XPDATA, which starts the same way */
	FIXED screen_dist;
	FIXED near;
	uint16_t faces;
	bool perspective;
	bool own_attributes;	/* each face's, or the first one for all of them */
} sgl_model_t;

typedef enum {
	SGL_SLOT_NONE,		/* a model's face that isn't drawn, or that its first slot stands for */
	SGL_SLOT_COMMAND,
	SGL_SLOT_MODEL
} sgl_slot_kind_t;

/* One of the frame's MaxPolygons commands, 72 bytes: as many as SpriteBufSize gives each of SaturnRingLib's
 * MaxPolygons + 6 (system.md, "The work area with SaturnRingLib's defaults": 122832 bytes for 1700). */
typedef struct sgl_slot sgl_slot_t;

struct sgl_slot {
	sgl_slot_t *next;	/* the order */
	uint16_t key;
	uint8_t kind;		/* sgl_slot_kind_t */
	uint8_t window;
	union {
		uint16_t command[SGL_CMD_WORDS];
		sgl_model_t model;
	} as;
};

#ifndef SGL_HOST_TEST
_Static_assert(sizeof(sgl_slot_t) == 72, "a slot is not the 72 bytes SpriteBuf has for each command");
#endif

/* slWindow's (polygon.md): the edges and the center, in dots of the screen. */
typedef struct {
	int16_t left;
	int16_t top;
	int16_t right;
	int16_t bottom;
	int16_t center_x;
	int16_t center_y;
	int16_t depth;
	bool limited;		/* depth is slWindow's: without one, the greatest FIXED is drawn */
} sgl_window_t;

/* slInitSystem's: an empty frame, the screen as its window, slZdspLevel's first level. */
void _sgl_list_init(uint16_t width, uint16_t height);

/* slots and points more of this frame's, in call order: the first slot (the next ones follow it), or NULL past
 * MaxPolygons or MaxVertices, with nothing taken. */
sgl_slot_t *_sgl_list_take(uint32_t slots, uint32_t points);

/* The window the calls are in, and one of the frame's by its number (sgl_slot_t's window). */
const sgl_window_t *_sgl_list_window(void);
const sgl_window_t *_sgl_list_window_at(uint32_t number);

/* The screen's distance shifted right by slZdspLevel's argument (sprite.md). */
FIXED _sgl_list_near_plane(void);

/* The last z that is drawn: the near plane plus the window's fifth argument, as 64 bits so it can't overflow. */
int64_t _sgl_list_far_plane(const sgl_window_t *window, FIXED near);

/* Swaps two corners of a command, a and b its x words (SGL_CMD_XA...). */
void _sgl_words_swap(uint16_t *command, uint32_t a, uint32_t b);

/* The corner a four-corner command starts at (sprite.md): turns the corners and CMDCTRL. */
void _sgl_list_corners_turn(uint16_t *command, const sgl_window_t *window);

/* What slSynch calls for each model of the frame: from the model's first slot, writes the command of each face
 * that is drawn in the model's slots. polygon.c sets it, so a program that draws no models doesn't link it. */
typedef void (*sgl_model_draw_t)(sgl_slot_t *first);

void _sgl_list_model_draw_set(sgl_model_draw_t draw);

/* slSynch's: ends the frame's calls and leaves its list ready. */
void _sgl_list_close(void);

/* The V-blank-out's: puts the list slSynch left ready in VDP1 VRAM. */
void _sgl_list_upload(void);
/* END's 15 words in a command table (list.c): slInitSystem's table 3 and each frame's last (system.md, #350). */
void _sgl_list_end_write(uint32_t table);

#endif /* _JANUS_SGL_LIST_INTERNAL_H_ */
