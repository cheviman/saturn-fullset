/**
 *    Name:         list.c
 *    Description:  SGL's VDP1 list (#18, #271): what a frame's sprites and models become, from spec/sgl/sprite.md's
 *                  "The list of a frame", with slWindow and slZdspLevel (spec/sgl/polygon.md), over liblayer2d's
 *                  draw_list in the program's memory (#579)
 *    Version:      0.10.1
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
 *                  08-12-2026 (0.8.0: the list is draw_list_work's, SGL's work area and choices handed to it, #579)
 *                  08-12-2026 (0.9.0: libsgl computes nothing of the list: the sizes as SGL has them, the points,
 *                  slZdspLevel's range, END's longwords, the screen's window and the clearing command's place are
 *                  draw_list_work's, #579, #484; the models in a reserve of SGL_MODELS records draw_list_work walks,
 *                  and slWindow's refusal its option, #579; the corner a command starts at and the clearing
 *                  command draw_list_work's options, SGL's corners with all four outside an SGL exception, #579)
 *                  14-12-2026 (0.10.0: a second window's words the VDP1 doesn't read, as SGL writes them, an SGL
 *                  exception; SGL's generator, whose state one of them holds, #509)
 *                  24-12-2026 (0.10.1: the frames closed counted, _sgl_list_frames, #933)
 *    Author:       Sebastian Toyos
 *
 *    The list is liblayer2d's draw_list_work (#579, #484): the entries, their halves, the order of each window, the
 *    sort, the SCU's table, the near and far limits and the shifts taken, the command and point limits, the tables
 *    written word by word. What stays here is SGL's: its work area, sizes and limits handed to draw_list_work as SGL
 *    has them, the words its frames write in their head tables and END. On top of the calls, one SGL exception: the
 *    corner SGL puts first with all four outside the window (_sgl_list_corners_turn).
 *
 *    The memory is the program's work area (draw_list_work_t):
 *    - SpriteBuf is SGL's (sprite.md, "Where a command is built", #386 item 12): two halves of SpriteBufSize / 2
 *      bytes, each slSynch moving to the other one, so the frame after the n-th slSynch since slInitSystem
 *      builds in half n mod 2. A command is built in an entry of 36 bytes, the VDP1 table in its first 32, and
 *      goes to VDP1 VRAM from there: the words its call doesn't write are what the entry held. The sprites take
 *      entries from the half's last one down when they are called, slPutPolygon's faces from its first one up
 *      when slSynch draws them, in the order they are drawn.
 *    - The models wait for slSynch in a reserve of SGL_MODELS records, draw_list_work's (list_internal.h says why).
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

#include "../liblayer2d/draw_list_work.h"

#include "sgl_internal.h"
#include "list_internal.h"

/* The tables of the frames' head (system.md): 1 and 2, the first window's, then the clearing command's, 3. */
#define SGL_TABLE_USER_CLIP	1
#define SGL_TABLE_LOCAL		2
#define SGL_HEAD_USER_CLIP	(SGL_TABLE_USER_CLIP - DRAW_LIST_WORK_HEAD_TABLE)
#define SGL_HEAD_LOCAL		(SGL_TABLE_LOCAL - DRAW_LIST_WORK_HEAD_TABLE)
#define SGL_HEAD_WINDOW		2	/* the head's tables; the clearing command is draw_list_work's, after them */
/* What goes to a table: its first 15 words. SGL doesn't write the 16th (+1E), which the VDP1 doesn't read, in any
 * command or window table: it keeps what VDP1 VRAM held (sprite.md, "Where a command is built", #505, #513: VRAM
 * filled with a pattern before slInitSystem kept it there in every command and window table measured; the 0000
 * #386 item 14 read was VRAM's). //? The SCU's indirect DMA with a count that isn't a multiple of 4 is run on the
 * native only, not on the console. */
#define SGL_SENT_WORDS		DRAW_LIST_WORK_READ_WORDS

/* With a negative frame count every frame's list starts with a command of SGL's own in table 3, which clears the
 * frame buffer with a draw, and the frame's commands go from table 4 on (system.md, "Frames with a negative frame
 * count", #505): TV_320x224, TV_320x240 and TV_320x256 with -1 and -2 measured, and not TV_704x480 with -1, whose
 * frames' tables are those of the frame count 1. Ours draws it as an option (DRAW_LIST_WORK_CLEAR_EACH_FRAME, with the
 * modes that skip it, clear_skip_modes): libsgl passes SGL's choice, every mode but TV_704x480. //? Why TV_704x480
 * has none isn't known: whether the hardware needs the skip there is #589's console probe to say (if it doesn't,
 * the skip becomes an SGL exception); the other modes and frame counts below -2 aren't measured. Its words (ST-013-R3): a scaled
 * sprite with its zoom point at the character's upper left (command 1, zoom point 5H, 7.5 and Figure 6.1), jump
 * 0; SPD alone in CMDPMOD, so color 0 is drawn (6.3); color bank 0; the character at 0x7FF00 (CMDSRCA FFE0 times
 * 8), the first group of slInitSystem's 32 greys, 4 words of 0000 (system.md, "Beyond the tables"); 8 dots by 1
 * line; the zoom point at minus the local coordinates (table 2's), the screen's top left, and the display's width
 * and height as table 0 gives them, its CMDXC and CMDYC: draw_list_work's at each close, from the first window's
 * local coordinates and the screen's size (clear_width, clear_height). */
#define SGL_CLEAR_CTRL		0x0501
#define SGL_CLEAR_LINK		0x0000
#define SGL_CLEAR_PMOD		0x0040
#define SGL_CLEAR_COLR		0x0000
#define SGL_CLEAR_SRCA		0xFFE0
#define SGL_CLEAR_SIZE		0x0101
/* CMDXC to CMDGRDA: the VDP1 doesn't read them for this command (a zoom point leaves out +14H to +1AH, 7.5;
 * CMDGRDA serves only Gouraud's color calculation, 6.3). SGL's 10 bytes there are a copy of its own section, which
 * system.md doesn't give and a verdict doesn't compare (as END's link, above): libsgl's own choice is 0, written,
 * so what was there doesn't show through (the words a draw_list_words_t is given 0 in). */

/* CMDCTRL of the list's end (sprite.md and records/list_frames.txt). */
#define SGL_CTRL_END		0x8000

/* The first window's two tables as slInitSystem writes them and the frames write again (system.md, "VDP1 VRAM", m224
 * and "Which of those words SGL writes", #350): user clipping CMDCTRL 1008 CMDLINK 0008, local coordinates 100A
 * and 000C, and their coordinates; the other words stay as they are (#319). sgl_interface.py checks them against
 * Janus's base state, which gen_first_state_base.py checks against system.md (#584). */
#define SGL_FIRST_USER_CLIP_CTRL	0x1008
#define SGL_FIRST_USER_CLIP_LINK	0x0008
#define SGL_FIRST_LOCAL_CTRL		0x100A
#define SGL_FIRST_LOCAL_LINK		0x000C
#define SGL_USER_CLIP_WORDS	(DRAW_LIST_WORD_BIT(SGL_CMD_CTRL) | DRAW_LIST_WORD_BIT(SGL_CMD_LINK) | \
				 DRAW_LIST_WORD_BIT(SGL_CMD_XA) | DRAW_LIST_WORD_BIT(SGL_CMD_YA) | DRAW_LIST_WORD_BIT(SGL_CMD_XC) | \
				 DRAW_LIST_WORD_BIT(SGL_CMD_YC))
#define SGL_LOCAL_WORDS		(DRAW_LIST_WORD_BIT(SGL_CMD_CTRL) | DRAW_LIST_WORD_BIT(SGL_CMD_LINK) | \
				 DRAW_LIST_WORD_BIT(SGL_CMD_XA) | DRAW_LIST_WORD_BIT(SGL_CMD_YA))
/* A table's first 15 words: the clearing command's and END's. */
#define SGL_SENT_MASK		DRAW_LIST_WORDS_FIRST(SGL_SENT_WORDS)

/* END, in table 3 after slInitSystem and in the table after a frame's last command (system.md, "VDP1 VRAM", "Which
 * of those words SGL writes", #350): SGL writes its 15 words, CMDCTRL 8000 and seven longwords past it, and not
 * the 16th (+1E). The longwords at +02 and +06 are the addresses of the program's SortList and Zbuffer variables;
 * the five from +0A to +1D are addresses of SGL's own link. */
#define SGL_END_SORT_LIST	1	/* the word index of the longword at +02 */
#define SGL_END_ZBUFFER		3	/* at +06 */
/* //? The five longwords of SGL's link, +0A to +1D: system.md doesn't give them and a verdict doesn't compare them
 * (spec/README.md, "Asking for a verdict", Sebas 01-12-2026, #412); no address of libsgl's stands for them. libsgl
 * writes them, as SGL does, so what was there doesn't show through, with 0 (the words a draw_list_words_t is given
 * 0 in). */

#define SGL_WINDOWS		2	/* a frame's (CGADDRESS's sentence in interface.json) */

/* 80.0 after slInitSystem, the same as slZdspLevel(1) gives: 160.0 shifted once (sprite.md). */
#define SGL_ZDSP_LEVEL_START	1
/* The near plane is the screen's distance shifted right by the level (sprite.md: 80.0 with 1, 40.0 with 2, 20.0 with
 * 3, 1.25 with 7). Only 1 to 7 are taken (polygon.md, slZdspLevel's "Levels", #386): read through slSetSprite's
 * return after slZdspLevel(3) and then each value, 1 to 7 gave 00500000 to 00014000, each half the one before,
 * and 0 and every value above 7 measured (8 to 17, 20, 24, 31, 32, 33, 63, 64, 255, 256, 7FFFH, 8000H and FFFFH)
 * left level 3's 00140000. */
#define SGL_ZDSP_LEVEL_MIN	1
#define SGL_ZDSP_LEVEL_MAX	7

#define SGL_DMA_LEVEL	1

/* SpriteBuf's halves (sprite.md, "Where a command is built"). */
#define SGL_HALVES		2

/* The models a frame keeps until slSynch. //? SGL keeps them in its work area, how and how many isn't in spec/: 512
 * records hold the most a frame of sgl_list.py's records reserves, 459 (list_limits, 08-12-2026). Until #579 they
 * were in Janus's heap, doubling from 16 records as the frames asked, so no frame was refused for its count of
 * models (a heap with no room stopped the program); now the 513th model of a frame is refused as MaxPolygons
 * refuses, its call returning 0, and counted (draw_list_work_refused_get). */
#define SGL_MODELS		512

/* SGL's generator (sprite.md, "The generator", #509): S' = S x 1103515245 + 12345 modulo 2^32, gamemath's lcg.h with
 * the C standard's pair. slInitSystem steps it five times and doesn't set it, each slSynch once (system.c), slWindow
 * not at all. It starts at 0, as SGL's in a work area zeroed before slInitSystem (the probes'). //? slRandom, which
 * steps it too and returns its rounded upper half, isn't in spec/sgl/interface.json (#774): libsgl can't have it
 * under SGL's name. //? S when SGL's work area isn't zeroed first isn't measured. */
lcg_t _sgl_random = {
	.state = 0,
	.multiplier = LCG_ISO_C_MULTIPLIER,
	.increment = LCG_ISO_C_INCREMENT
};

/* The frame's second window: draw_list_work's slot 1 (slWindow's refusal leaves no third). */
#define SGL_SECOND_SLOT		1
/* What SGL writes in a second window's user clipping command where the VDP1 reads nothing (sprite.md, "A second
 * window's two commands", #509): 512 and 320 in words 2 and 3, 1 in word 13. */
#define SGL_SECOND_CLIP_PMOD	0x0200
#define SGL_SECOND_CLIP_COLR	0x0140
#define SGL_SECOND_CLIP_YD	0x0001
/* The generator's state in the local coordinates command's words 8 and 9, word 8 the upper half (sprite.md). */
#define SGL_SECOND_RANDOM_SHIFT	16
/* slInitSystem's window's Zlimit, a second window's P when no slWindow came before it. //? Not measured: sprite.md's
 * runs set a first window before every second one; 0 here. */
#define SGL_START_DEPTH		0

static struct {
	draw_list_work_t work;
	draw_list_work_slot_t slots[SGL_WINDOWS];
	draw_list_words_t end;
	/* The head the last slSynch gave its list: the first window's tables. */
	draw_list_words_t head[SGL_HEAD_WINDOW];
	sgl_model_t models[SGL_MODELS];	/* the frame's, in call order: draw_list_work's records */
	sgl_window_t windows[SGL_WINDOWS];
	sgl_window_t first_window;
	sgl_window_t second_before;	/* the window in force when the second slWindow came */
	uint32_t second_random;		/* the generator's state then */
	uint32_t frames;		/* _sgl_list_close calls, this one's included */
	sgl_model_draw_t model_draw;
	volatile bool ready;		/* sent at the next V-blank-out */
} _sgl_list;

/* The clearing command's words but its corners (SGL_CLEAR_CTRL's comment). */
static const draw_list_words_t _sgl_list_clear = {
	.words = {
		[SGL_CMD_CTRL] = SGL_CLEAR_CTRL,
		[SGL_CMD_LINK] = SGL_CLEAR_LINK,
		[SGL_CMD_PMOD] = SGL_CLEAR_PMOD,
		[SGL_CMD_COLR] = SGL_CLEAR_COLR,
		[SGL_CMD_SRCA] = SGL_CLEAR_SRCA,
		[SGL_CMD_SIZE] = SGL_CLEAR_SIZE
	},
	.mask = SGL_SENT_MASK
};

/* The modes SGL draws no clearing command in (SGL_CLEAR_CTRL's comment). */
#define SGL_CLEAR_SKIP_COUNT	1
static const uint16_t _sgl_list_clear_skip[SGL_CLEAR_SKIP_COUNT] = { TV_704x480 };

/* END's 15 words (SGL_CTRL_END's comment). */
static void
_sgl_list_end_words(draw_list_words_t *end)
{
	*end = (draw_list_words_t){
		.words = { [SGL_CMD_CTRL] = SGL_CTRL_END },
		.mask = SGL_SENT_MASK
	};
	draw_list_words_long_set(end, SGL_END_SORT_LIST, (uint32_t)(uintptr_t)&SortList);
	draw_list_words_long_set(end, SGL_END_ZBUFFER, (uint32_t)(uintptr_t)&Zbuffer);
}

/* A model drawn at the close (polygon.c's, _sgl_list_model_draw_set). */
static void
_sgl_list_record_draw(void *record)
{
	_sgl_list.model_draw(record);
}

void
_sgl_list_work_read(void)
{
	_sgl_list.work = (draw_list_work_t){
		.entries = (void *)(uintptr_t)SpriteBuf,
		.entries_bytes = SpriteBufSize,
		.halves = SGL_HALVES,
		.entry_bytes = SGL_ENTRY_BYTES,
		.sent_words = SGL_SENT_WORDS,
		.transfers = (draw_list_transfer_t *)(uintptr_t)SortList,
		.transfers_bytes = SortListSize,
		.command_limit = MaxPolygons,
		.point_limit = MaxVertices,
		.shift_min = SGL_ZDSP_LEVEL_MIN,
		.shift_max = SGL_ZDSP_LEVEL_MAX,
		.records = _sgl_list.models,
		.records_bytes = sizeof(_sgl_list.models),
		.record_bytes = sizeof(sgl_model_t),
		.record_draw = _sgl_list_record_draw,
		.window_later = DRAW_LIST_WORK_WINDOW_LATER_REFUSES,
		.corners = DRAW_LIST_WORK_CORNERS_FIRST_INSIDE,
		/* A negative frame count is SGL's way to ask for it (system.md). */
		.clear = (_sgl_system.frames < 0) ? DRAW_LIST_WORK_CLEAR_EACH_FRAME : DRAW_LIST_WORK_CLEAR_NONE,
		.clear_words = &_sgl_list_clear,
		.clear_width = _sgl_system.width,
		.clear_height = _sgl_system.height,
		.mode = _sgl_system.tv,
		.clear_skip_modes = _sgl_list_clear_skip,
		.clear_skip_count = SGL_CLEAR_SKIP_COUNT,
		.slots = _sgl_list.slots,
		.slot_count = SGL_WINDOWS,
		.end = &_sgl_list.end,
		.dma_level = SGL_DMA_LEVEL
	};
}

void
_sgl_list_init(uint16_t width, uint16_t height)
{
	/* slInitSystem's window is 0, 0, 319, 223, 160, 112 with 320x224 (sprite.md): the screen and its center,
	 * as its VDP1 tables, with no far limit. //? sprite.md's are 320x224's. */
	draw_list_work_window_t window;

	draw_list_work_window_screen(&window, width, height);

	const sgl_window_t screen = {
		.left = window.clip_left,
		.top = window.clip_top,
		.right = window.clip_right,
		.bottom = window.clip_bottom,
		.center_x = window.local_x,
		.center_y = window.local_y,
		.depth = SGL_START_DEPTH,
		.slot = 0
	};

	_sgl_list.ready = false;
	_sgl_list.windows[0] = screen;
	_sgl_list.first_window = screen;
	_sgl_list_end_words(&_sgl_list.end);
	_sgl_list_work_read();
	draw_list_work_init(&_sgl_list.work);
	(void)draw_list_work_window_open(&window);
	(void)draw_list_work_near_set(&_sgl_system.screen_dist, SGL_ZDSP_LEVEL_START);
}

uint16_t *
_sgl_list_sprite_take(FIXED z)
{
	return draw_list_work_take(z);
}

sgl_model_t *
_sgl_list_model_take(uint32_t faces, uint32_t points, bool from_end)
{
	const uint32_t window = draw_list_work_window_get();
	/* MaxPolygons, MaxVertices and SGL_MODELS (sprite.md, "The limits"): the call that passes any of them returns 0. */
	sgl_model_t * const model = draw_list_work_reserve(faces, points);

	if (model == NULL) {
		return NULL;
	}
	model->faces = (uint16_t)faces;
	model->window = (uint8_t)window;
	model->from_end = from_end;

	return model;
}

uint16_t *
_sgl_list_face(const sgl_model_t *model, uint16_t key)
{
	return draw_list_work_drawn(model->from_end ? DRAW_LIST_WORK_FROM_LAST : DRAW_LIST_WORK_FROM_FIRST, model->window,
	    key);
}

const sgl_window_t *
_sgl_list_window_at(uint32_t number)
{
	return &_sgl_list.windows[number];
}

const sgl_window_t *
_sgl_list_window(void)
{
	return &_sgl_list.windows[draw_list_work_window_get()];
}

FIXED
_sgl_list_near_plane(void)
{
	return draw_list_work_near_get();
}

int64_t
_sgl_list_far_plane(const sgl_window_t *window, FIXED near)
{
	return draw_list_work_far_get(window->slot, near);
}

void
_sgl_list_model_draw_set(sgl_model_draw_t draw)
{
	_sgl_list.model_draw = draw;
}

/* The nearest depth that is drawn, for the calls that follow: the key is taken in the call (sprite.md). A level
 * outside SGL_ZDSP_LEVEL_MIN to SGL_ZDSP_LEVEL_MAX changes nothing (draw_list_work_t's shift_min and shift_max). */
void
slZdspLevel(uint16_t level)
{
	(void)draw_list_work_near_shift_set(level);
}

/* Before any command of the frame it replaces the first window, tables 1 and 2's; after one it is the
 * frame's second window, and once there is a second one it returns 0 and changes nothing (sprite.md). The far
 * limit is the near plane plus depth in whole units.
 *
 * //? The first window is the one that holds in the frames after. spec/ says a window holds until another
 * slWindow, measured with one window, and doesn't say what holds after a frame with two. In records/
 * list_frames.txt, [25]'s first frame comes after [24]'s, whose second window was another one, and has the
 * first one's values in tables 1 and 2 before any call of its own could replace them (#386). */
bool
slWindow(int16_t left, int16_t top, int16_t right, int16_t bottom, int16_t depth, int16_t center_x, int16_t center_y)
{
	const draw_list_work_window_t window = {
		.clip_left = left,
		.clip_top = top,
		.clip_right = right,
		.clip_bottom = bottom,
		.local_x = center_x,
		.local_y = center_y,
		.far = depth
	};

	/* Over the first window when the frame has no command yet, as the second one when it has, and refused once
	 * there is a second one (DRAW_LIST_WORK_WINDOW_LATER_REFUSES). */
	if (!draw_list_work_window_open(&window)) {
		return false;
	}

	const uint32_t slot = draw_list_work_window_get();

	_sgl_list.windows[slot] = (sgl_window_t){
		.left = left,
		.top = top,
		.right = right,
		.bottom = bottom,
		.center_x = center_x,
		.center_y = center_y,
		.depth = depth,
		.slot = (uint8_t)slot
	};
	/* A second window: what its tables' unread words take, as the call finds them (_sgl_list_second_words). */
	if (slot == SGL_SECOND_SLOT) {
		_sgl_list.second_before = _sgl_list.windows[0];
		_sgl_list.second_random = _sgl_random.state;
	}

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
	if (draw_list_work_corners_start(command, window->slot)) {
		return;
	}

	/* SGL exception: with all four corners outside the window, ours leaves the command as given, A first
	 * (DRAW_LIST_WORK_CORNERS_FIRST_INSIDE); SGL puts another corner first by its own rules
	 * (_sgl_corner_outside_sprite, _sgl_corner_outside_polygon), which no fact of the hardware's asks for (the
	 * command started at another corner draws what it drew: vdp1_corners_start_at, ST-013-R3 §7.6, p. 124). Where
	 * it changes the command, in the records (#579): 4068 of list_corners_out.txt's 8191 slDispSprite4P calls, 2090
	 * of list_corners_turned.txt's 3071 slDispSpriteHV commands and 2124 of list_corners_quads.txt's 3072
	 * slPutPolygon quads; in the others its rule gives A. */
	vdp1_corners_start_at(command, polygon ? _sgl_corner_outside_polygon(command) : _sgl_corner_outside_sprite(command));
}

/* The head the frame's list is sent with: the first window's two tables, the words slInitSystem writes in them and
 * the frames write again (system.md, #350). The clearing command is draw_list_work's (SGL_CLEAR_CTRL's comment). */
static void
_sgl_list_head(void)
{
	const sgl_window_t * const first = &_sgl_list.first_window;
	draw_list_words_t * const clip = &_sgl_list.head[SGL_HEAD_USER_CLIP];
	draw_list_words_t * const local = &_sgl_list.head[SGL_HEAD_LOCAL];

	clip->words[SGL_CMD_CTRL] = SGL_FIRST_USER_CLIP_CTRL;
	clip->words[SGL_CMD_LINK] = SGL_FIRST_USER_CLIP_LINK;
	clip->words[SGL_CMD_XA] = (uint16_t)first->left;
	clip->words[SGL_CMD_YA] = (uint16_t)first->top;
	clip->words[SGL_CMD_XC] = (uint16_t)first->right;
	clip->words[SGL_CMD_YC] = (uint16_t)first->bottom;
	clip->mask = SGL_USER_CLIP_WORDS;
	local->words[SGL_CMD_CTRL] = SGL_FIRST_LOCAL_CTRL;
	local->words[SGL_CMD_LINK] = SGL_FIRST_LOCAL_LINK;
	local->words[SGL_CMD_XA] = (uint16_t)first->center_x;
	local->words[SGL_CMD_YA] = (uint16_t)first->center_y;
	local->mask = SGL_LOCAL_WORDS;
}

/* SGL exception: in a second window's user clipping and local coordinates commands SGL writes every word, the ones
 * the VDP1 doesn't read (ST-013-R3 §7.2, p. 112; §7.3, p. 116) too, with what it had at hand (sprite.md, "A second
 * window's two commands", #509): P, the window in force when the second slWindow came, and W, the second one. User
 * clipping: 512 and 320 in words 2 and 3, P's left and top in 4 and 5, P's right and bottom in 8 and 9, P's Zlimit
 * in 12, 1 in 13, W's Zlimit in 14. Local coordinates: W's width and height in 2 and 3, P's center in 4 and 5, the
 * generator's state at the call in 8 and 9. Ours writes 0 there (draw_list_work); the words the VDP1 reads are the
 * same. Every one of the 3168 words of sprite.md's 36 frames but 10 and 11 of the local coordinates, which hold an
 * address in SGL's own work area (0 here: the judge doesn't compare them, spec/README.md). */
static void
_sgl_list_second_words(void)
{
	uint16_t * const clip = draw_list_work_window_tables_get(SGL_SECOND_SLOT, DRAW_LIST_WORK_WINDOW_TABLE_CLIP);
	uint16_t * const local = draw_list_work_window_tables_get(SGL_SECOND_SLOT, DRAW_LIST_WORK_WINDOW_TABLE_LOCAL);

	if ((clip == NULL) || (local == NULL)) {
		return;
	}

	const sgl_window_t * const p = &_sgl_list.second_before;
	const sgl_window_t * const w = &_sgl_list.windows[SGL_SECOND_SLOT];

	clip[SGL_CMD_PMOD] = SGL_SECOND_CLIP_PMOD;
	clip[SGL_CMD_COLR] = SGL_SECOND_CLIP_COLR;
	clip[SGL_CMD_SRCA] = (uint16_t)p->left;
	clip[SGL_CMD_SIZE] = (uint16_t)p->top;
	clip[SGL_CMD_XB] = (uint16_t)p->right;
	clip[SGL_CMD_YB] = (uint16_t)p->bottom;
	clip[SGL_CMD_XD] = (uint16_t)p->depth;
	clip[SGL_CMD_YD] = SGL_SECOND_CLIP_YD;
	clip[SGL_CMD_GRDA] = (uint16_t)w->depth;
	local[SGL_CMD_PMOD] = (uint16_t)(w->right - w->left + 1);
	local[SGL_CMD_COLR] = (uint16_t)(w->bottom - w->top + 1);
	local[SGL_CMD_SRCA] = (uint16_t)p->center_x;
	local[SGL_CMD_SIZE] = (uint16_t)p->center_y;
	local[SGL_CMD_XB] = (uint16_t)(_sgl_list.second_random >> SGL_SECOND_RANDOM_SHIFT);
	local[SGL_CMD_YB] = (uint16_t)_sgl_list.second_random;
}

/* The frame's models drawn where they were called, each window sorted and SortList's transfers made
 * (draw_list_work_close), and the next frame in the other half. */
uint32_t
_sgl_list_frames(void)
{
	return _sgl_list.frames;
}

void
_sgl_list_close(void)
{
	_sgl_list.frames++;
	_sgl_list.first_window = _sgl_list.windows[0];
	/* Each slSynch moves to the other half, whether it sends its list or not (sprite.md: the frame after the n-th
	 * slSynch builds in half n mod 2). //? The halves were measured with slSynch calls that waited: that one that
	 * returns at once moves too is the sentence's reading, not a measurement. */
	_sgl_list_head();
	draw_list_work_close(_sgl_list.head, SGL_HEAD_WINDOW);
	_sgl_list_second_words();
}

void
_sgl_list_send(void)
{
	/* The V-blank-out reads the rest once this is set. */
	__asm__ volatile ("" : : : "memory");
	_sgl_list.ready = true;
}

void
_sgl_list_end_write(uint32_t table)
{
	draw_list_words_t end;

	_sgl_list_end_words(&end);
	draw_list_work_words_write(table, &end);
}

void
_sgl_list_upload(void)
{
	if (!_sgl_list.ready) {
		return;
	}

	/* The head's words, END's 15 after the last command, nothing past it (sprite.md, system.md), and the commands'
	 * transfer by the SCU. */
	draw_list_work_send();
	_sgl_list.ready = false;
}
