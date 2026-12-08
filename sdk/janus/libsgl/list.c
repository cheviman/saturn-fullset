/**
 *    Name:         list.c
 *    Description:  SGL's VDP1 list (#18, #271): what a frame's sprites and models become, from spec/sgl/sprite.md's
 *                  "The list of a frame", with slWindow and slZdspLevel (spec/sgl/polygon.md)
 *    Version:      0.7.0
 *    Created:      30-11-2026
 *    Modified:     05-12-2026 (0.2.0: END's 15 words and the opening tables' CTRL and LINK in every frame, #319)
 *                  05-12-2026 (0.2.1: slZdspLevel's levels never measured and _sgl_list_open's wait, marked, #18)
 *                  06-12-2026 (0.2.2: the four corners outside, measured with no rule, marked, #386)
 *                  06-12-2026 (0.3.0: sprite.md's corner put first when all four are outside, #386)
 *                  07-12-2026 (0.3.1: slZdspLevel takes 1 to 7 only, as polygon.md measures since #386, #506)
 *                  07-12-2026 (0.4.0: SpriteBuf's entries and halves, #509; a list is sent only by a slSynch that
 *                  waits, #510)
 *                  07-12-2026 (0.4.1: #506's slZdspLevel and #509's entries joined)
 *                  07-12-2026 (0.5.0: a table's 16th word never written, as sprite.md corrects #386 item 14, #509)
 *                  07-12-2026 (0.6.0: with a negative frame count, the clearing command in table 3 and the frame's
 *                  list from table 4, #505)
 *                  08-12-2026 (0.7.0: the polygons' corner put first with all four outside, and the corners turned
 *                  by Janus's vdp1/corners.h, #526)
 *    Author:       Sebastian Toyos
 *
 *    Why this isn't liblayer2d's draw_list (#15): draw_list opens its list once and sorts all of it together,
 *    and SGL's has a second window in the middle, with its own two tables, and sorts each window alone. draw_list
 *    stops the program on a list that is full or a coordinate out of range, where SGL's calls return 0. It
 *    writes its three opening tables whole and an END of 32 bytes, and libsgl writes only the words system.md
 *    says SGL's frames write (#319, #350): END's 15 and not its 16th. It also makes each command from its own
 *    description, so it couldn't
 *    hold slSetSprite's words as they are given, or a model that is only read at slSynch. Nothing of its
 *    behaviour changes: what both need is the sort by depth, and this one links the entries instead of sorting
 *    an array of indices.
 *
 *    The memory is the program's work area: the commands in SpriteBuf and the transfers in SortList.
 *    - SpriteBuf is SGL's (sprite.md, "Where a command is built", #386 item 12): two halves of SpriteBufSize / 2
 *      bytes, each slSynch moving to the other one, so the frame after the n-th slSynch since slInitSystem
 *      builds in half n mod 2. A command is built in an entry of 36 bytes, the VDP1 table in its first 32, and
 *      goes to VDP1 VRAM from there: the words its call doesn't write are what the entry held. The sprites take
 *      entries from the half's last one down when they are called, slPutPolygon's faces from its first one up
 *      when slSynch draws them, in the order they are drawn.
 *    - The models wait for slSynch in records of libsgl's own, in Janus's heap (list_internal.h says why).
 *    - SortList's 12 bytes for each command and its alignment are what the SCU's indirect DMA asks of its table
 *      (Janus's scu/dma.h, scu_dma_xfer_t), so that is how the commands go to VDP1 VRAM, with level 1, the one
 *      that ends in each V-blank-out of SGL's (system.md, "One frame with nothing drawn").
 *
 *    Only a slSynch that waits for a V-blank sends its list (system.md, slSynch, "A slSynch that returns at
 *    once", #510): one that returns at once leaves its list built in its half and never sent, and the next V-blank
 *    sends the list of the slSynch that waits for it. Since the next frame builds in the other half, nothing has to
 *    wait for the list before to go out.
 *
 *    The limits are sprite.md's. MaxPolygons counts every command, MaxVertices the models' points, and the
 *    call that passes either of them returns 0. SortListSize isn't checked by any call: the list has the first
 *    SortListSize / 12 commands of the order. SGL writes past it and can show the same list again in the next
 *    frame; here nothing is written past it and the next frame is its own. SpriteBufSize isn't checked either, by
 *    SGL or here: past the half's entries the sprites go on down below it and the polygons up past it, as SGL's
 *    do (sprite.md, "The limits": its polygons wrote SpriteBuf to 896 bytes with SpriteBufSize 360), so a work
 *    area too small for its frames has its neighbours written. //? SGL stopped the program in the frames where its
 *    sprites and its polygons needed more entries than the half has between them; why isn't measured, and here the
 *    entries they share hold the command written last.
 */

#include <stddef.h>
#include <stdint.h>

#include <vdp1/corners.h>

#include "sgl_internal.h"
#include "list_internal.h"

/* VDP1 VRAM, and the command tables from its start (ST-013-R3, chapter 6). */
#define SGL_VDP1_VRAM		0x25C00000UL
#define SGL_TABLE_BYTES		(SGL_CMD_WORDS * sizeof(uint16_t))
#define SGL_TABLE_USER_CLIP	1
#define SGL_TABLE_LOCAL		2
#define SGL_TABLE_FIRST		3	/* a frame's commands: tables 0 to 2 are the system ones (system.md) */
/* What goes to a table: its first 15 words. SGL doesn't write the 16th (+1E), which the VDP1 doesn't read, in any
 * command or window table: it keeps what VDP1 VRAM held (sprite.md, "Where a command is built", #505, #513: VRAM
 * filled with a pattern before slInitSystem kept it there in every command and window table measured; the 0000
 * #386 item 14 read was VRAM's). So a transfer is 30 bytes. //? The SCU's indirect DMA with a count that isn't
 * a multiple of 4 is run on the native only, not on the console. */
#define SGL_SENT_WORDS		15
#define SGL_SENT_BYTES		(SGL_SENT_WORDS * sizeof(uint16_t))

/* With a negative frame count every frame's list starts with a command of SGL's own in table 3, which clears the
 * frame buffer with a draw, and the frame's commands go from table 4 on (system.md, "Frames with a negative frame
 * count", #505): TV_320x224, TV_320x240 and TV_320x256 with -1 and -2 measured, and not TV_704x480 with -1, whose
 * frames' tables are those of the frame count 1. //? Why TV_704x480 has none, the other modes and frame counts
 * below -2 aren't measured: libsgl gives the command in every mode but TV_704x480. Its words (ST-013-R3): a scaled
 * sprite with its zoom point at the character's upper left (command 1, zoom point 5H, 7.5 and Figure 6.1), jump
 * 0; SPD alone in CMDPMOD, so color 0 is drawn (6.3); color bank 0; the character at 0x7FF00 (CMDSRCA FFE0 times
 * 8), the first group of slInitSystem's 32 greys, 4 words of 0000 (system.md, "Beyond the tables"); 8 dots by 1
 * line; the zoom point at minus the local coordinates (table 2's), the screen's top left, and the display's width
 * and height as table 0 gives them, its CMDXC and CMDYC. */
#define SGL_CLEAR_TABLE		SGL_TABLE_FIRST
#define SGL_CLEAR_CTRL		0x0501
#define SGL_CLEAR_LINK		0x0000
#define SGL_CLEAR_PMOD		0x0040
#define SGL_CLEAR_COLR		0x0000
#define SGL_CLEAR_SRCA		0xFFE0
#define SGL_CLEAR_SIZE		0x0101
/* CMDXC to CMDGRDA: the VDP1 doesn't read them for this command (a zoom point leaves out +14H to +1AH, 7.5;
 * CMDGRDA serves only Gouraud's color calculation, 6.3). SGL's 10 bytes there are a copy of its own section, which
 * system.md doesn't give and a verdict doesn't compare (as END's link, above): libsgl's own choice is 0, written,
 * so what was there doesn't show through. */
#define SGL_CLEAR_UNREAD	0x0000

/* CMDCTRL of the list's end, and of a second window's two tables, whose jump bits are 0 (sprite.md and
 * records/list_frames.txt). */
#define SGL_CTRL_END		0x8000
#define SGL_CTRL_USER_CLIP	0x0008
#define SGL_CTRL_LOCAL		0x000A

/* The first window's two tables as slInitSystem writes them and the frames write again (system.md, "VDP1 VRAM", m224
 * and "Which of those words SGL writes", #350): user clipping CMDCTRL 1008 CMDLINK 0008, local coordinates 100A
 * and 000C. gen_base_state.py checks them against system.md. */
#define SGL_FIRST_USER_CLIP_CTRL	0x1008
#define SGL_FIRST_USER_CLIP_LINK	0x0008
#define SGL_FIRST_LOCAL_CTRL		0x100A
#define SGL_FIRST_LOCAL_LINK		0x000C

/* END, in table 3 after slInitSystem and in the table after a frame's last command (system.md, "VDP1 VRAM", "Which
 * of those words SGL writes", #350): SGL writes its 15 words, CMDCTRL 8000 and seven longwords past it, and not
 * the 16th (+1E). The longwords at +02 and +06 are the addresses of the program's SortList and Zbuffer variables;
 * the five from +0A to +1D are addresses of SGL's own link. */
#define SGL_END_WORDS		15
#define SGL_END_SORT_LIST	1	/* the word index of the longword at +02 */
#define SGL_END_ZBUFFER		3	/* at +06 */
#define SGL_END_LINK		5	/* +0A, the first of the five */
/* //? The five longwords of SGL's link: system.md doesn't give them and a verdict doesn't compare them (spec/README.md,
 * "Asking for a verdict", Sebas 01-12-2026, #412); no address of libsgl's stands for them. libsgl writes them, as
 * SGL does, so what was there doesn't show through, with 0. */
#define SGL_END_LINK_VALUE	0x0000
#define SGL_WORD_BITS		16

#define SGL_WINDOWS		2	/* a frame's (CGADDRESS's sentence in interface.json) */
#define SGL_WINDOW_COMMANDS	2	/* the second one's user clipping and local coordinates */

/* 80.0 after slInitSystem, the same as slZdspLevel(1) gives: 160.0 shifted once (sprite.md). */
#define SGL_ZDSP_LEVEL_START	1
/* The near plane is the screen's distance shifted right by the level (sprite.md: 80.0 with 1, 40.0 with 2, 20.0 with
 * 3, 1.25 with 7). Only 1 to 7 are taken (polygon.md, slZdspLevel's "Levels", #386): read through slSetSprite's
 * return after slZdspLevel(3) and then each value, 1 to 7 gave 00500000 to 00014000, each half the one before,
 * and 0 and every value above 7 measured (8 to 17, 20, 24, 31, 32, 33, 63, 64, 255, 256, 7FFFH, 8000H and FFFFH)
 * left level 3's 00140000. */
#define SGL_ZDSP_LEVEL_MIN	1
#define SGL_ZDSP_LEVEL_MAX	7

/* The key is sorted a byte at a time. */
#define SGL_SORT_BUCKETS	256
#define SGL_SORT_PASSES		2
#define SGL_SORT_BITS		8

/* An entry of the SCU's indirect table, as Janus's scu_dma_xfer_t (scu/dma.h): 12 bytes on the Saturn. */
typedef struct {
	uint32_t bytes;
	uint32_t destination;
	uintptr_t source;
} sgl_transfer_t;

#define SGL_TRANSFER_BYTES	12

#ifdef SGL_HOST_TEST
/* sdk/tests/sgl_list.py builds this on the PC, where the work area is its own and nothing runs on its own: it
 * calls _sgl_list_close, _sgl_list_send and _sgl_list_upload for each frame. */
#include <stdlib.h>
#define SGL_INTERRUPTS	0
#else
#include <stdlib.h>
_Static_assert(sizeof(sgl_transfer_t) == SGL_TRANSFER_BYTES, "a transfer is not an entry of the SCU's table");
_Static_assert(sizeof(sgl_transfer_t) == sizeof(scu_dma_xfer_t), "nor Janus's");
#define SGL_INTERRUPTS	1
#endif

#define SGL_DMA_LEVEL	1

/* SpriteBuf's halves (sprite.md, "Where a command is built"). */
#define SGL_HALVES		2
/* No entry: the end of an order. An entry's number is from its half's first one, and can be below 0 or past the
 * half's last one when SpriteBufSize is too small (above). */
#define SGL_ENTRY_NONE		INT16_MIN

/* The first models' records, and how they grow: as many as the frames have needed, in Janus's heap. */
#define SGL_MODELS_FIRST	16
#define SGL_MODELS_GROWTH	2

/* A window's commands in call order, then in the list's: entries linked by number. */
typedef struct {
	int16_t first;
	int16_t last;
} sgl_order_t;

static struct {
	uint32_t half;			/* the one this frame builds in */
	uint32_t commands;		/* the frame's, MaxPolygons': the sprites and the models' faces */
	uint32_t point_count;
	uint32_t sprites;		/* entries the sprites took from the half's end */
	uint32_t from_end;		/* entries taken from the end: the sprites, then slDispPolygon's faces */
	uint32_t from_start;		/* entries taken from the start: slPutPolygon's faces */
	sgl_model_t *models;		/* the frame's, in call order */
	uint32_t model_count;
	uint32_t model_capacity;
	bool open;			/* a call of this frame was made */
	uint32_t window;		/* the one the calls are in */
	bool second;			/* slWindow set the second one in this frame */
	uint32_t second_sprites;	/* the sprites called before it */
	sgl_window_t windows[SGL_WINDOWS];
	sgl_order_t orders[SGL_WINDOWS];
	uint32_t zdsp_level;
	sgl_model_draw_t model_draw;
	uint16_t window_commands[SGL_WINDOW_COMMANDS][SGL_CMD_WORDS];
	uint32_t transfer_count;	/* the list the last slSynch built */
	sgl_window_t first_window;
	volatile bool ready;		/* sent at the next V-blank-out */
} _sgl_list;

static int16_t _sgl_sort_heads[SGL_SORT_BUCKETS];
static int16_t _sgl_sort_tails[SGL_SORT_BUCKETS];

/* An entry of this frame's half by its number: the address, which can be outside SpriteBuf past its size. */
static sgl_entry_t *
_sgl_entry(int32_t number)
{
	const uintptr_t half = (uintptr_t)SpriteBuf + _sgl_list.half * (SpriteBufSize / SGL_HALVES);

	return (sgl_entry_t *)(half + (uintptr_t)((intptr_t)number * SGL_ENTRY_BYTES));
}

/* The number of the half's last entry: the sprites' first. //? SpriteBufSize / 2 was a multiple of 36 in every
 * size measured (122832, 14832, 360): whether the last entry is counted from the half's start, as here, or ends at
 * the half's end when it isn't, is not measured. */
static int32_t
_sgl_entry_last(void)
{
	return (int32_t)((SpriteBufSize / SGL_HALVES) / SGL_ENTRY_BYTES) - 1;
}

/* The next entry from the end of the half, and from its start. */
static int32_t
_sgl_entry_from_end(void)
{
	return _sgl_entry_last() - (int32_t)_sgl_list.from_end++;
}

static int32_t
_sgl_entry_from_start(void)
{
	return (int32_t)_sgl_list.from_start++;
}

/* A command of the frame in its entry: the key, the rest as it was. The 16th word isn't sent (SGL_SENT_WORDS). */
static uint16_t *
_sgl_entry_take(int32_t number, uint16_t key)
{
	sgl_entry_t * const entry = _sgl_entry(number);

	entry->key = key;

	return entry->command;
}

/* Whether the frames start with the clearing command (SGL_CLEAR_CTRL's comment). */
static bool
_sgl_list_clears(void)
{
	return (_sgl_system.frames < 0) && (_sgl_system.tv != SGL_TV_704X480);
}

/* The table of the frame's first command: after the clearing command when there is one. */
static uint32_t
_sgl_list_first_table(void)
{
	return _sgl_list_clears() ? (SGL_CLEAR_TABLE + 1) : SGL_TABLE_FIRST;
}

/* An entry at the end of a window's order. */
static void
_sgl_order_add(uint32_t window, int32_t number)
{
	sgl_order_t * const order = &_sgl_list.orders[window];

	_sgl_entry(number)->next = SGL_ENTRY_NONE;
	if (order->first == SGL_ENTRY_NONE) {
		order->first = (int16_t)number;
	} else {
		_sgl_entry(order->last)->next = (int16_t)number;
	}
	order->last = (int16_t)number;
}

void
_sgl_list_init(uint16_t width, uint16_t height)
{
	/* slInitSystem's window is 0, 0, 319, 223, 160, 112 with 320x224 (sprite.md): the screen and its center,
	 * as its VDP1 tables. //? sprite.md's are 320x224's. */
	const sgl_window_t screen = {
		.right = (int16_t)(width - 1),
		.bottom = (int16_t)(height - 1),
		.center_x = (int16_t)(width / 2),
		.center_y = (int16_t)(height / 2)
	};

	_sgl_list.ready = false;
	_sgl_list.open = false;
	_sgl_list.half = 0;
	_sgl_list.commands = 0;
	_sgl_list.point_count = 0;
	_sgl_list.sprites = 0;
	_sgl_list.from_end = 0;
	_sgl_list.from_start = 0;
	_sgl_list.model_count = 0;
	_sgl_list.window = 0;
	_sgl_list.second = false;
	_sgl_list.windows[0] = screen;
	_sgl_list.zdsp_level = SGL_ZDSP_LEVEL_START;
}

/* The first call of a frame. The list before is in the other half, and is sent, or never will be, by the time its
 * slSynch has returned: nothing waits for it. */
static void
_sgl_list_open(void)
{
	if (_sgl_list.open) {
		return;
	}
	_sgl_list.open = true;
	_sgl_list.commands = 0;
	_sgl_list.point_count = 0;
	_sgl_list.sprites = 0;
	_sgl_list.from_end = 0;
	_sgl_list.from_start = 0;
	_sgl_list.model_count = 0;
	_sgl_list.window = 0;
	_sgl_list.second = false;
}

/* Whether the frame has room for commands and points more (sprite.md, "The limits"). */
static bool
_sgl_list_room(uint32_t commands, uint32_t points)
{
	return (commands <= (MaxPolygons - _sgl_list.commands)) && (points <= (MaxVertices - _sgl_list.point_count));
}

uint16_t *
_sgl_list_sprite_take(uint16_t key)
{
	_sgl_list_open();

	if (!_sgl_list_room(1, 0)) {
		return NULL;
	}
	_sgl_list.commands++;
	_sgl_list.sprites++;

	return _sgl_entry_take(_sgl_entry_from_end(), key);
}

sgl_model_t *
_sgl_list_model_take(uint32_t faces, uint32_t points, bool from_end)
{
	_sgl_list_open();

	if (!_sgl_list_room(faces, points)) {
		return NULL;
	}
	if (_sgl_list.model_count == _sgl_list.model_capacity) {
		const uint32_t capacity = (_sgl_list.model_capacity == 0) ? SGL_MODELS_FIRST :
		    (_sgl_list.model_capacity * SGL_MODELS_GROWTH);
		sgl_model_t * const models = realloc(_sgl_list.models, capacity * sizeof(sgl_model_t));

		/* //? No heap left for the frame's models: SGL keeps them in its work area, how isn't in spec/, so libsgl
		 * has no limit of SGL's to give here and stops, rather than return 0 where SGL returns 1. */
		if (models == NULL) {
			abort();
		}
		_sgl_list.models = models;
		_sgl_list.model_capacity = capacity;
	}

	sgl_model_t * const model = &_sgl_list.models[_sgl_list.model_count++];

	model->faces = (uint16_t)faces;
	model->window = (uint8_t)_sgl_list.window;
	model->sprites_before = _sgl_list.sprites;
	model->from_end = from_end;
	_sgl_list.commands += faces;
	_sgl_list.point_count += points;

	return model;
}

uint16_t *
_sgl_list_face(const sgl_model_t *model, uint16_t key)
{
	const int32_t number = model->from_end ? _sgl_entry_from_end() : _sgl_entry_from_start();
	uint16_t * const command = _sgl_entry_take(number, key);

	_sgl_order_add(model->window, number);

	return command;
}

const sgl_window_t *
_sgl_list_window_at(uint32_t number)
{
	return &_sgl_list.windows[number];
}

const sgl_window_t *
_sgl_list_window(void)
{
	_sgl_list_open();

	return &_sgl_list.windows[_sgl_list.window];
}

FIXED
_sgl_list_near_plane(void)
{
	return _sgl_system.screen_dist >> _sgl_list.zdsp_level;
}

int64_t
_sgl_list_far_plane(const sgl_window_t *window, FIXED near)
{
	return window->limited ? (near + (int64_t)window->depth * SGL_FIXED_ONE) : INT32_MAX;
}

void
_sgl_list_model_draw_set(sgl_model_draw_t draw)
{
	_sgl_list.model_draw = draw;
}

/* The nearest depth that is drawn, for the calls that follow: the key is taken in the call (sprite.md). */
void
slZdspLevel(uint16_t level)
{
	if ((level >= SGL_ZDSP_LEVEL_MIN) && (level <= SGL_ZDSP_LEVEL_MAX)) {
		_sgl_list.zdsp_level = level;
	}
}

/* Before any command of the frame it replaces the first window, tables 1 and 2's; after one it is the
 * frame's second window, and once there is a second one it returns 0 and changes nothing (sprite.md).
 *
 * //? The first window is the one that holds in the frames after. spec/ says a window holds until another
 * slWindow, measured with one window, and doesn't say what holds after a frame with two. In records/
 * list_frames.txt, [25]'s first frame comes after [24]'s, whose second window was another one, and has the
 * first one's values in tables 1 and 2 before any call of its own could replace them (#386). */
bool
slWindow(int16_t left, int16_t top, int16_t right, int16_t bottom, int16_t depth, int16_t center_x, int16_t center_y)
{
	_sgl_list_open();

	if (_sgl_list.second) {
		return false;
	}
	if (_sgl_list.commands > 0) {
		_sgl_list.second = true;
		_sgl_list.second_sprites = _sgl_list.sprites;
		_sgl_list.window = 1;
	}

	_sgl_list.windows[_sgl_list.window] = (sgl_window_t){
		.left = left,
		.top = top,
		.right = right,
		.bottom = bottom,
		.center_x = center_x,
		.center_y = center_y,
		.depth = depth,
		.limited = true
	};

	return true;
}

/* A coordinate as the rules for four corners outside weigh it (sprite.md, "The corner a command starts at", #386
 * item 8): v at 0 or more, -v - 1 below 0. */
static int32_t
_sgl_corner_weight(int32_t v)
{
	return (v >= 0) ? v : (-v - 1);
}

static int32_t
_sgl_corner_weight_xy(const uint16_t *command, uint32_t k)
{
	return _sgl_corner_weight(vdp1_corners_x(command, k)) + _sgl_corner_weight(vdp1_corners_y(command, k));
}

/* The corner the sprites put first when all four are outside the window (sprite.md, "The corner a command starts
 * at", #386 item 8; the 8191 slDispSprite4P calls of records/list_corners_out.txt, and slDispSpriteHV's with an angle
 * after the zoom point's own turn, the 3071 of records/list_corners_turned.txt, #513): A stays first when its x and
 * y have different signs, 0 counting with the positives. If not, the one of B, C and D with the least x' + y'
 * (_sgl_corner_weight), the earliest of them on a tie; A isn't compared with them. x and y are the command's,
 * whole dots from the window's center. */
static uint32_t
_sgl_corner_outside_sprite(const uint16_t *command)
{
	if ((vdp1_corners_x(command, VDP1_CORNERS_A) < 0) != (vdp1_corners_y(command, VDP1_CORNERS_A) < 0)) {
		return VDP1_CORNERS_A;
	}

	uint32_t first = VDP1_CORNERS_B;
	int32_t least = INT32_MAX;

	for (uint32_t k = VDP1_CORNERS_B; k < VDP1_CORNERS_COUNT; k++) {
		const int32_t weight = _sgl_corner_weight_xy(command, k);

		if (weight < least) {
			least = weight;
			first = k;
		}
	}

	return first;
}

/* The corner the polygons put first when all four are outside (sprite.md, #513; the 3072 slPutPolygon quads of
 * records/list_corners_quads.txt and #271's 24 of records/list_corners.txt): the one of the four with the least
 * x' + y', A included and its signs not looked at, the earliest in the order A, B, C, D on a tie. //? Measured with
 * slPutPolygon's quads: slPutPolygonS's and slDispPolygon's faces with the four outside aren't, and take it too. */
static uint32_t
_sgl_corner_outside_polygon(const uint16_t *command)
{
	uint32_t first = VDP1_CORNERS_A;
	int32_t smallest = INT32_MAX;

	for (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {
		const int32_t weight = _sgl_corner_weight_xy(command, k);

		if (weight < smallest) {
			smallest = weight;
			first = k;
		}
	}

	return first;
}

void
_sgl_list_corners_turn(uint16_t *command, const sgl_window_t *window, bool polygon)
{
	const int32_t left = window->left - window->center_x;
	const int32_t right = window->right - window->center_x;
	const int32_t top = window->top - window->center_y;
	const int32_t bottom = window->bottom - window->center_y;
	uint32_t first = VDP1_CORNERS_COUNT;

	for (uint32_t k = VDP1_CORNERS_COUNT; k > 0; k--) {
		if (vdp1_corners_inside(vdp1_corners_x(command, k - 1), vdp1_corners_y(command, k - 1), left, top, right,
		    bottom)) {
			first = k - 1;
		}
	}
	if (first == VDP1_CORNERS_COUNT) {
		first = polygon ? _sgl_corner_outside_polygon(command) : _sgl_corner_outside_sprite(command);
	}

	/* The first corner inside, or the rule's with none inside, becomes A, CMDCTRL's direction bits turning over
	 * with the corners that change places: the VDP1's own rule (Janus's vdp1/corners.h). */
	vdp1_corners_start_at(command, first);
}

/* A sprite of the frame in its window's order: the k-th called, in the entry the k-th from the end. */
static void
_sgl_list_sprite_order(uint32_t k)
{
	const uint32_t window = (_sgl_list.second && (k >= _sgl_list.second_sprites)) ? 1 : 0;

	_sgl_order_add(window, _sgl_entry_last() - (int32_t)k);
}

/* The frame's commands in call order, in each window's order: the sprites as they were called, each model's
 * faces drawn where it was called. */
static void
_sgl_list_draw(void)
{
	uint32_t sprite = 0;

	for (uint32_t w = 0; w < SGL_WINDOWS; w++) {
		_sgl_list.orders[w].first = SGL_ENTRY_NONE;
		_sgl_list.orders[w].last = SGL_ENTRY_NONE;
	}
	for (uint32_t k = 0; k < _sgl_list.model_count; k++) {
		sgl_model_t * const model = &_sgl_list.models[k];

		for (; sprite < model->sprites_before; sprite++) {
			_sgl_list_sprite_order(sprite);
		}
		if (model->faces > 0) {
			_sgl_list.model_draw(model);
		}
	}
	for (; sprite < _sgl_list.sprites; sprite++) {
		_sgl_list_sprite_order(sprite);
	}
}

/* The commands of one window from the greatest key to the least, equal keys in call order (sprite.md): one
 * stable pass of its order for each byte of the key, the low one first. */
static int16_t
_sgl_list_sort(uint32_t window)
{
	int16_t first = _sgl_list.orders[window].first;

	for (uint32_t pass = 0; pass < SGL_SORT_PASSES; pass++) {
		const uint32_t shift = pass * SGL_SORT_BITS;

		for (uint32_t k = 0; k < SGL_SORT_BUCKETS; k++) {
			_sgl_sort_heads[k] = SGL_ENTRY_NONE;
		}
		for (int16_t number = first; number != SGL_ENTRY_NONE;) {
			sgl_entry_t * const entry = _sgl_entry(number);
			const int16_t next = entry->next;
			const uint32_t bucket = (entry->key >> shift) & (SGL_SORT_BUCKETS - 1);

			entry->next = SGL_ENTRY_NONE;
			if (_sgl_sort_heads[bucket] == SGL_ENTRY_NONE) {
				_sgl_sort_heads[bucket] = number;
			} else {
				_sgl_entry(_sgl_sort_tails[bucket])->next = number;
			}
			_sgl_sort_tails[bucket] = number;
			number = next;
		}

		first = SGL_ENTRY_NONE;
		int16_t last = SGL_ENTRY_NONE;

		for (uint32_t k = SGL_SORT_BUCKETS; k > 0; k--) {
			if (_sgl_sort_heads[k - 1] == SGL_ENTRY_NONE) {
				continue;
			}
			if (first == SGL_ENTRY_NONE) {
				first = _sgl_sort_heads[k - 1];
			} else {
				_sgl_entry(last)->next = _sgl_sort_heads[k - 1];
			}
			last = _sgl_sort_tails[k - 1];
		}
	}

	return first;
}

static void
_sgl_list_transfer_add(const uint16_t *command)
{
	sgl_transfer_t * const transfers = (sgl_transfer_t *)(uintptr_t)SortList;
	const uint32_t count = _sgl_list.transfer_count;

	if (count >= (SortListSize / SGL_TRANSFER_BYTES)) {
		return;
	}

	transfers[count] = (sgl_transfer_t){
		.bytes = SGL_SENT_BYTES,
		.destination = SGL_VDP1_VRAM + (_sgl_list_first_table() + count) * SGL_TABLE_BYTES,
		.source = (uintptr_t)command
	};
	_sgl_list.transfer_count = count + 1;
}

/* The second window's two tables. The words the VDP1 doesn't read are 0 here: sprite.md says they hold other
 * values in SGL's, without a rule. */
static void
_sgl_list_second_window_add(void)
{
	const sgl_window_t * const window = &_sgl_list.windows[1];
	uint16_t * const clip = _sgl_list.window_commands[0];
	uint16_t * const local = _sgl_list.window_commands[1];

	for (uint32_t k = 0; k < SGL_CMD_WORDS; k++) {
		clip[k] = 0;
		local[k] = 0;
	}
	clip[SGL_CMD_CTRL] = SGL_CTRL_USER_CLIP;
	clip[SGL_CMD_XA] = (uint16_t)window->left;
	clip[SGL_CMD_YA] = (uint16_t)window->top;
	clip[SGL_CMD_XC] = (uint16_t)window->right;
	clip[SGL_CMD_YC] = (uint16_t)window->bottom;
	local[SGL_CMD_CTRL] = SGL_CTRL_LOCAL;
	local[SGL_CMD_XA] = (uint16_t)window->center_x;
	local[SGL_CMD_YA] = (uint16_t)window->center_y;

	_sgl_list_transfer_add(clip);
	_sgl_list_transfer_add(local);
}

/* The frame's models drawn, each window sorted, and a transfer for each command. */
static void
_sgl_list_build(void)
{
	_sgl_list_draw();

	for (uint32_t window = 0; window < (_sgl_list.second ? SGL_WINDOWS : 1); window++) {
		int16_t number = _sgl_list_sort(window);

		/* A second window without a command has no tables (CGADDRESS's sentence in interface.json). */
		if ((window > 0) && (number != SGL_ENTRY_NONE)) {
			_sgl_list_second_window_add();
		}
		for (; number != SGL_ENTRY_NONE; number = _sgl_entry(number)->next) {
			_sgl_list_transfer_add(_sgl_entry(number)->command);
		}
	}

#if SGL_INTERRUPTS
	if (_sgl_list.transfer_count > 0) {
		sgl_transfer_t * const transfers = (sgl_transfer_t *)(uintptr_t)SortList;

		transfers[_sgl_list.transfer_count - 1].source |= SCU_DMA_INDIRECT_TABLE_END;
	}
#endif
}

void
_sgl_list_close(void)
{
	/* SortList is the list before's until its transfer ends, which the V-blank-out that sent it started. */
#if SGL_INTERRUPTS
	scu_dma_level_wait(SGL_DMA_LEVEL);
#endif
	_sgl_list.transfer_count = 0;
	if (_sgl_list.open) {
		_sgl_list_build();
	}

	_sgl_list.first_window = _sgl_list.windows[0];
	_sgl_list.open = false;
	/* Each slSynch moves to the other half, whether it sends its list or not (sprite.md: the frame after the n-th
	 * slSynch builds in half n mod 2). //? The halves were measured with slSynch calls that waited: that one that
	 * returns at once moves too is the sentence's reading, not a measurement. */
	_sgl_list.half ^= 1;
}

void
_sgl_list_send(void)
{
	/* The V-blank-out reads the rest once this is set. */
	__asm__ volatile ("" : : : "memory");
	_sgl_list.ready = true;
}

static void
_sgl_list_word_write(uint32_t table, uint32_t word, uint16_t value)
{
	_sgl_bus_write16(SGL_VDP1_VRAM + table * SGL_TABLE_BYTES + word * sizeof(uint16_t), value);
}

void
_sgl_list_end_write(uint32_t table)
{
	const uint32_t sort_list = (uint32_t)(uintptr_t)&SortList;
	const uint32_t zbuffer = (uint32_t)(uintptr_t)&Zbuffer;

	_sgl_list_word_write(table, SGL_CMD_CTRL, SGL_CTRL_END);
	_sgl_list_word_write(table, SGL_END_SORT_LIST, (uint16_t)(sort_list >> SGL_WORD_BITS));
	_sgl_list_word_write(table, SGL_END_SORT_LIST + 1, (uint16_t)sort_list);
	_sgl_list_word_write(table, SGL_END_ZBUFFER, (uint16_t)(zbuffer >> SGL_WORD_BITS));
	_sgl_list_word_write(table, SGL_END_ZBUFFER + 1, (uint16_t)zbuffer);
	for (uint32_t w = SGL_END_LINK; w < SGL_END_WORDS; w++) {
		_sgl_list_word_write(table, w, SGL_END_LINK_VALUE);
	}
}

/* The clearing command's 15 words (SGL_CLEAR_CTRL's comment); the 16th isn't written. */
static void
_sgl_list_clear_write(void)
{
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_CTRL, SGL_CLEAR_CTRL);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_LINK, SGL_CLEAR_LINK);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_PMOD, SGL_CLEAR_PMOD);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_COLR, SGL_CLEAR_COLR);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_SRCA, SGL_CLEAR_SRCA);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_SIZE, SGL_CLEAR_SIZE);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_XA, (uint16_t)-_sgl_list.first_window.center_x);
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_YA, (uint16_t)-_sgl_list.first_window.center_y);
	/* Table 0's CMDXC and CMDYC, which slInitSystem writes from the mode's size (system.c). */
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_XB, (uint16_t)(_sgl_system.width - 1));
	_sgl_list_word_write(SGL_CLEAR_TABLE, SGL_CMD_YB, (uint16_t)(_sgl_system.height - 1));
	for (uint32_t w = SGL_CMD_XC; w <= SGL_CMD_GRDA; w++) {
		_sgl_list_word_write(SGL_CLEAR_TABLE, w, SGL_CLEAR_UNREAD);
	}
}

void
_sgl_list_upload(void)
{
	if (!_sgl_list.ready) {
		return;
	}

	/* The first window's tables: the words slInitSystem writes in them, which the frames write again (system.md,
	 * #350); the others stay as they are (#319). */
	_sgl_list_word_write(SGL_TABLE_USER_CLIP, SGL_CMD_CTRL, SGL_FIRST_USER_CLIP_CTRL);
	_sgl_list_word_write(SGL_TABLE_USER_CLIP, SGL_CMD_LINK, SGL_FIRST_USER_CLIP_LINK);
	_sgl_list_word_write(SGL_TABLE_LOCAL, SGL_CMD_CTRL, SGL_FIRST_LOCAL_CTRL);
	_sgl_list_word_write(SGL_TABLE_LOCAL, SGL_CMD_LINK, SGL_FIRST_LOCAL_LINK);
	_sgl_list_word_write(SGL_TABLE_USER_CLIP, SGL_CMD_XA, (uint16_t)_sgl_list.first_window.left);
	_sgl_list_word_write(SGL_TABLE_USER_CLIP, SGL_CMD_YA, (uint16_t)_sgl_list.first_window.top);
	_sgl_list_word_write(SGL_TABLE_USER_CLIP, SGL_CMD_XC, (uint16_t)_sgl_list.first_window.right);
	_sgl_list_word_write(SGL_TABLE_USER_CLIP, SGL_CMD_YC, (uint16_t)_sgl_list.first_window.bottom);
	_sgl_list_word_write(SGL_TABLE_LOCAL, SGL_CMD_XA, (uint16_t)_sgl_list.first_window.center_x);
	_sgl_list_word_write(SGL_TABLE_LOCAL, SGL_CMD_YA, (uint16_t)_sgl_list.first_window.center_y);

	/* The clearing command, and END after the last command, its 15 words: nothing past it is written (sprite.md,
	 * system.md). */
	if (_sgl_list_clears()) {
		_sgl_list_clear_write();
	}
	_sgl_list_end_write(_sgl_list_first_table() + _sgl_list.transfer_count);

#if SGL_INTERRUPTS
	if (_sgl_list.transfer_count > 0) {
		const scu_dma_level_cfg_t cfg = {
			.mode = SCU_DMA_MODE_INDIRECT,
			.xfer.indirect = (scu_dma_xfer_t *)(uintptr_t)SortList,
			.space = SCU_DMA_SPACE_BUS_B,
			.stride = SCU_DMA_STRIDE_2_BYTES,
			.update = SCU_DMA_UPDATE_NONE
		};
		scu_dma_handle_t handle = { 0 };

		scu_dma_config_buffer(&handle, &cfg);
		scu_dma_config_set(SGL_DMA_LEVEL, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);
		scu_dma_level_end_set(SGL_DMA_LEVEL, NULL, NULL);
		scu_dma_level_fast_start(SGL_DMA_LEVEL);
	}
#else
	const sgl_transfer_t * const transfers = (const sgl_transfer_t *)SortList;

	for (uint32_t k = 0; k < _sgl_list.transfer_count; k++) {
		const uint16_t * const words = (const uint16_t *)transfers[k].source;

		for (uint32_t w = 0; w < (transfers[k].bytes / sizeof(uint16_t)); w++) {
			_sgl_bus_write16(transfers[k].destination + w * sizeof(uint16_t), words[w]);
		}
	}
#endif
	_sgl_list.ready = false;
}
