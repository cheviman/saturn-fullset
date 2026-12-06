/**
 *    Name:         list.c
 *    Description:  SGL's VDP1 list (#18, #271): what a frame's sprites and models become, from spec/sgl/sprite.md's
 *                  "The list of a frame", with slWindow and slZdspLevel (spec/sgl/polygon.md)
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     05-12-2026 (0.2.0: END's 15 words and the opening tables' CTRL and LINK in every frame, #319)
 *                  05-12-2026 (0.2.1: slZdspLevel's levels never measured and _sgl_list_open's wait, marked, #18)
 *                  06-12-2026 (0.2.2: the four corners outside, measured with no rule, marked, #386)
 *                  06-12-2026 (0.3.0: sprite.md's corner put first when all four are outside, #386)
 *    Author:       Sebastian Toyos
 *
 *    Why this isn't liblayer2d's draw_list (#15): draw_list opens its list once and sorts all of it together,
 *    and SGL's has a second window in the middle, with its own two tables, and sorts each window alone. draw_list
 *    stops the program on a list that is full or a coordinate out of range, where SGL's calls return 0. It
 *    writes its three opening tables whole and an END of 32 bytes, and libsgl writes only the words system.md
 *    says SGL's frames write (#319, #350): END's 15 and not its 16th. It also makes each command from its own
 *    description, so it couldn't
 *    hold slSetSprite's words as they are given, or a model that is only read at slSynch. Nothing of its
 *    behaviour changes: what both need is the sort by depth, and this one links the slots instead of sorting an
 *    array of indices.
 *
 *    The memory is the program's work area: the slots in SpriteBuf and the transfers in SortList. SortList's
 *    12 bytes for each command and its alignment are what the SCU's indirect DMA asks of its table (Janus's
 *    scu/dma.h, scu_dma_xfer_t), so that is how the commands go to VDP1 VRAM, with level 1, the one that
 *    ends in each V-blank-out of SGL's (system.md, "One frame with nothing drawn").
 *
 *    The limits are sprite.md's. MaxPolygons counts every command, MaxVertices the models' points, and the
 *    call that passes either of them returns 0. SortListSize isn't checked by any call: the list has the first
 *    SortListSize / 12 commands of the order. SGL writes past it and can show the same list again in the next
 *    frame; here nothing is written past it and the next frame is its own. SpriteBufSize isn't checked either:
 *    the slots need 72 bytes for each command, which SaturnRingLib's sizes have.
 */

#include <stddef.h>
#include <stdint.h>

#include "sgl_internal.h"
#include "list_internal.h"

/* VDP1 VRAM, and the command tables from its start (ST-013-R3, chapter 6). */
#define SGL_VDP1_VRAM		0x25C00000UL
#define SGL_TABLE_BYTES		(SGL_CMD_WORDS * sizeof(uint16_t))
#define SGL_TABLE_USER_CLIP	1
#define SGL_TABLE_LOCAL		2
#define SGL_TABLE_FIRST		3	/* a frame's commands: tables 0 to 2 are the system ones (system.md) */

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
 * 3, 1.25 with 7; polygon.md, the same planes in what is drawn at 1, 2, 3 and 7). Every other level is this rule
 * carried on, not a measurement (#18): //? level 0, 4 to 6 and 8 up were never measured drawing anything;
 * polygon.md's slZdspLevel(0x8000) and slZdspLevel(0xFFFF) were called in a case that drew nothing and the dump
 * showed no change, so what SGL makes of them is not known. A shift of 32 or more is undefined in C, so the level
 * stops at 31, where a FIXED has nothing left to shift out: that is C's limit, not SGL's. */
#define SGL_ZDSP_LEVEL_MAX	31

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
 * calls _sgl_list_close and _sgl_list_upload for each frame. */
#define SGL_INTERRUPTS	0
#else
_Static_assert(sizeof(sgl_transfer_t) == SGL_TRANSFER_BYTES, "a transfer is not an entry of the SCU's table");
_Static_assert(sizeof(sgl_transfer_t) == sizeof(scu_dma_xfer_t), "nor Janus's");
#define SGL_INTERRUPTS	1
#endif

#define SGL_DMA_LEVEL	1

static struct {
	sgl_slot_t *slots;
	uint32_t slot_count;
	uint32_t point_count;
	bool open;			/* a call of this frame was made */
	uint32_t window;		/* the one the calls are in */
	bool second;			/* slWindow set the second one in this frame */
	sgl_window_t windows[SGL_WINDOWS];
	uint32_t zdsp_level;
	sgl_model_draw_t model_draw;
	uint16_t window_commands[SGL_WINDOW_COMMANDS][SGL_CMD_WORDS];
	uint32_t transfer_count;	/* the list slSynch left ready */
	sgl_window_t first_window;
	volatile bool ready;
} _sgl_list;

static sgl_slot_t *_sgl_sort_heads[SGL_SORT_BUCKETS];
static sgl_slot_t **_sgl_sort_tails[SGL_SORT_BUCKETS];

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
	_sgl_list.slot_count = 0;
	_sgl_list.point_count = 0;
	_sgl_list.window = 0;
	_sgl_list.second = false;
	_sgl_list.windows[0] = screen;
	_sgl_list.zdsp_level = SGL_ZDSP_LEVEL_START;
	_sgl_list.slots = (sgl_slot_t *)(uintptr_t)SpriteBuf;
}

/* The first call of a frame: the frame before has to be out of SpriteBuf and SortList, which it is when slSynch
 * has waited for a V-blank-out. When slSynch returned at once (SynchCount below 0), it is waited for here, with no
 * limit: from a V-blank handler, or with the V-blank-out masked, it never returns (#18; libsgl.h says where). */
static void
_sgl_list_open(void)
{
	if (_sgl_list.open) {
		return;
	}
#if SGL_INTERRUPTS
	while (_sgl_list.ready) {
	}
	scu_dma_level_wait(SGL_DMA_LEVEL);
#endif
	_sgl_list.open = true;
	_sgl_list.slot_count = 0;
	_sgl_list.point_count = 0;
	_sgl_list.window = 0;
	_sgl_list.second = false;
}

sgl_slot_t *
_sgl_list_take(uint32_t slots, uint32_t points)
{
	_sgl_list_open();

	if ((slots > (MaxPolygons - _sgl_list.slot_count)) || (points > (MaxVertices - _sgl_list.point_count))) {
		return NULL;
	}

	sgl_slot_t * const first = &_sgl_list.slots[_sgl_list.slot_count];

	for (uint32_t k = 0; k < slots; k++) {
		first[k].kind = SGL_SLOT_NONE;
		first[k].window = (uint8_t)_sgl_list.window;
	}

	_sgl_list.slot_count += slots;
	_sgl_list.point_count += points;

	return first;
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
	_sgl_list.zdsp_level = (level > SGL_ZDSP_LEVEL_MAX) ? SGL_ZDSP_LEVEL_MAX : level;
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
	if (_sgl_list.slot_count > 0) {
		_sgl_list.second = true;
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

void
_sgl_words_swap(uint16_t *command, uint32_t a, uint32_t b)
{
	/* A corner is two words, x and y. */
	for (uint32_t k = 0; k < 2; k++) {
		const uint16_t word = command[a + k];

		command[a + k] = command[b + k];
		command[b + k] = word;
	}
}

/* A coordinate as the rule for four corners outside weighs it (sprite.md, "The corner a command starts at", #386
 * item 8): v at 0 or more, -v - 1 below 0. */
static int32_t
_sgl_corner_weight(int32_t v)
{
	return (v >= 0) ? v : (-v - 1);
}

/* The corner put first when all four are outside the window (sprite.md, "The corner a command starts at", #386
 * item 8; the 8191 calls of records/list_corners_out.txt): A stays first when its x and y have different signs,
 * 0 counting with the positives. If not, the one of B, C and D with the least x' + y' (_sgl_corner_weight), the
 * earliest of them on a tie; A isn't compared with them. x and y are the command's, whole dots from the
 * window's center. //? Measured with slDispSprite4P and slPutPolygon quads only: slDispSpriteHV with an angle
 * wasn't measured with the four outside, and 9 of 15 quads with a point SGL brings closer don't follow it
 * (polygon.md, "Points very far out", which polygon.c doesn't do either). */
static uint32_t
_sgl_corner_outside_first(const uint16_t *command)
{
	const int32_t xa = (int16_t)command[SGL_CMD_XA];
	const int32_t ya = (int16_t)command[SGL_CMD_YA];

	if ((xa < 0) != (ya < 0)) {
		return 0;
	}

	uint32_t first = 1;
	int32_t least = INT32_MAX;

	for (uint32_t k = 1; k < SGL_CORNERS; k++) {
		const int32_t weight = _sgl_corner_weight((int16_t)command[SGL_CMD_XA + k * 2]) +
		    _sgl_corner_weight((int16_t)command[SGL_CMD_YA + k * 2]);

		if (weight < least) {
			least = weight;
			first = k;
		}
	}

	return first;
}

void
_sgl_list_corners_turn(uint16_t *command, const sgl_window_t *window)
{
	const int32_t left = window->left - window->center_x;
	const int32_t right = window->right - window->center_x;
	const int32_t top = window->top - window->center_y;
	const int32_t bottom = window->bottom - window->center_y;
	uint32_t first = SGL_CORNERS;

	for (uint32_t k = SGL_CORNERS; k > 0; k--) {
		const int32_t x = (int16_t)command[SGL_CMD_XA + (k - 1) * 2];
		const int32_t y = (int16_t)command[SGL_CMD_YA + (k - 1) * 2];

		if ((x >= left) && (x <= right) && (y >= top) && (y <= bottom)) {
			first = k - 1;
		}
	}
	if (first == SGL_CORNERS) {
		first = _sgl_corner_outside_first(command);
	}

	/* The first corner inside, or the rule's with none inside, becomes A: B is across from it, D down and C
	 * both, and CMDCTRL's direction bits turn over with it (sprite.md). */
	const bool across = (first == 1) || (first == 2);
	const bool down = (first == 2) || (first == 3);

	if (across) {
		_sgl_words_swap(command, SGL_CMD_XA, SGL_CMD_XB);
		_sgl_words_swap(command, SGL_CMD_XD, SGL_CMD_XC);
		command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_ACROSS;
	}
	if (down) {
		_sgl_words_swap(command, SGL_CMD_XA, SGL_CMD_XD);
		_sgl_words_swap(command, SGL_CMD_XB, SGL_CMD_XC);
		command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_DOWN;
	}
}

/* The commands of one window from the greatest key to the least, equal keys in call order (sprite.md): the slots
 * linked in call order, then one stable pass for each byte of the key, the low one first. */
static sgl_slot_t *
_sgl_list_sort(uint32_t window)
{
	sgl_slot_t *first = NULL;
	sgl_slot_t **tail = &first;

	for (uint32_t k = 0; k < _sgl_list.slot_count; k++) {
		sgl_slot_t * const slot = &_sgl_list.slots[k];

		if ((slot->kind == SGL_SLOT_COMMAND) && (slot->window == window)) {
			*tail = slot;
			tail = &slot->next;
		}
	}
	*tail = NULL;

	for (uint32_t pass = 0; pass < SGL_SORT_PASSES; pass++) {
		const uint32_t shift = pass * SGL_SORT_BITS;

		for (uint32_t k = 0; k < SGL_SORT_BUCKETS; k++) {
			_sgl_sort_tails[k] = &_sgl_sort_heads[k];
		}
		for (sgl_slot_t *slot = first; slot != NULL; slot = slot->next) {
			const uint32_t bucket = (slot->key >> shift) & (SGL_SORT_BUCKETS - 1);

			*_sgl_sort_tails[bucket] = slot;
			_sgl_sort_tails[bucket] = &slot->next;
		}

		tail = &first;
		for (uint32_t k = SGL_SORT_BUCKETS; k > 0; k--) {
			if (_sgl_sort_tails[k - 1] != &_sgl_sort_heads[k - 1]) {
				*tail = _sgl_sort_heads[k - 1];
				tail = _sgl_sort_tails[k - 1];
			}
		}
		*tail = NULL;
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
		.bytes = SGL_TABLE_BYTES,
		.destination = SGL_VDP1_VRAM + (SGL_TABLE_FIRST + count) * SGL_TABLE_BYTES,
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
	for (uint32_t k = 0; k < _sgl_list.slot_count; k++) {
		if (_sgl_list.slots[k].kind == SGL_SLOT_MODEL) {
			_sgl_list.model_draw(&_sgl_list.slots[k]);
		}
	}

	for (uint32_t window = 0; window < (_sgl_list.second ? SGL_WINDOWS : 1); window++) {
		const sgl_slot_t *slot = _sgl_list_sort(window);

		/* A second window without a command has no tables (CGADDRESS's sentence in interface.json). */
		if ((window > 0) && (slot != NULL)) {
			_sgl_list_second_window_add();
		}
		for (; slot != NULL; slot = slot->next) {
			_sgl_list_transfer_add(slot->as.command);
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
	/* A frame without a call waits for nothing, since it doesn't use the buffers: slSynch has to return at once
	 * with SynchCount below 0 (system.md). If the list before hasn't gone out yet, this empty one goes instead. */
	_sgl_list.transfer_count = 0;
	if (_sgl_list.open) {
		_sgl_list_build();
	}

	_sgl_list.first_window = _sgl_list.windows[0];
	_sgl_list.open = false;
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

	/* END after the last command, its 15 words: nothing past it is written (sprite.md, system.md). //? With slInitSystem's
	 * frame count -1 SGL's frames also write the first 15 words of table 4 (system.md, fm1, TV_320x224); with what,
	 * and in the other resolutions, isn't given, so libsgl doesn't. */
	_sgl_list_end_write(SGL_TABLE_FIRST + _sgl_list.transfer_count);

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

		for (uint32_t w = 0; w < SGL_CMD_WORDS; w++) {
			_sgl_bus_write16(transfers[k].destination + w * sizeof(uint16_t), words[w]);
		}
	}
#endif
	_sgl_list.ready = false;
}
