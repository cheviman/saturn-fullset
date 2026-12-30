# The 2D layer: sprites and planes

liblayer2d keeps the lists and the plans that both video chips need. It places characters in VDP1 VRAM, sorts a
frame's sprites by depth, places the VDP2's planes and works out which memory bank serves each read. The game logic,
the pads and the time stay in the program.

Take libgame2d first if its calls are enough: it is built on this one. Take liblayer2d when you want windows, several
planes, colour calculation or more sprites than libgame2d's calls allow, and libjanus alone when you write the lists
yourself.

## A frame of the draw list

`draw_list_init` once (the list from the heap), or `draw_list_memory_init` with `DRAW_LIST_MEMORY_SIZE` bytes of your own,
which links no `malloc` (`draw_list_deinit` gives either back); then, each frame, begin, add in any order, submit. The
depth decides what is drawn first: the larger, the farther.

```c
#include <draw_list.h>

void
frame_draw(const draw_list_sprite_t *ship, const draw_list_shape_t *shadow)
{
	draw_list_begin(NULL); // the clip and the origin of the whole display
	draw_list_sprite_add(ship, 10);
	draw_list_shape_add(shadow, 20); // farther, so under the ship
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}
```

Command tables that somebody else made (a libmic3d model, the other SH-2's) go in at a depth too. A few are copied
with `draw_list_cmdts_add`. Many, such as a model of hundreds, go to a called run: VDP1 VRAM of the program's own
(`draw_list_run_t`), sent by DMA and called with one table of the list, so the CPU reads none of them. The place in the
sort is taken with `draw_list_run_add`, and the tables may be sent later, until `draw_list_submit`:

```c
#include <draw_list.h>

#define MODEL_TABLES 440

static draw_list_run_t model; // draw_list_run_init() once, in sprite_vram_alloc's VRAM

void
frame_model(const vdp1_cmdt_t *tables, uint16_t count)
{
	draw_list_begin(NULL);
	draw_list_run_add(&model, 10);              // behind what is added at a smaller depth
	draw_list_run_put(&model, tables, count);   // when the other CPU has made them
	draw_list_submit();
}
```

With asserts, a table that would leave the list (the end, a jump, a call) or set a clip stops the program; a local
coordinate set in the tables holds only among them. An array linked by CMDLINK, as `bones_model_linked_build` leaves
one, goes with `draw_list_run_linked_put` or `draw_list_cmdts_linked_add`.

A run takes more than one array, up to the tables it holds: `draw_list_run_append` sends another after what it has,
and `draw_list_run_chain_put` the two that `bones_scene_link` linked, so a scene made by both SH-2s goes at a depth:

```c
#include <draw_list.h>
#include <mic3d/bones.h>

static draw_list_run_t scene_run; // draw_list_run_init() once

void
frame_scene(bones_scene_t *scene, vdp1_cmdt_t *const cmdts[BONES_SCENE_WORKERS])
{
	uint32_t counts[BONES_SCENE_WORKERS];

	draw_list_begin(NULL);
	draw_list_run_add(&scene_run, 20);
	// ... the sprites, and both SH-2s make the scene ...
	bones_scene_link(scene, draw_list_run_place_get(&scene_run), 1200, counts);
	draw_list_run_chain_put(&scene_run, cmdts, counts, BONES_SCENE_WORKERS);
	draw_list_submit();
}
```

What a sprite goes through is a run cut in parts (`draw_list_run_parts_init`), each added at a depth of its own, such
as a model and the `behind` count that `bones_model_build` gives:

```c
#include <draw_list.h>

static draw_list_run_t model_run; // draw_list_run_parts_init(..., 2) once

void
frame_through(const draw_list_sprite_t *ring, const vdp1_cmdt_t *tables, uint16_t count, uint16_t behind)
{
	draw_list_begin(NULL);
	draw_list_run_part_add(&model_run, 0, 30);
	draw_list_sprite_add(ring, 20);
	draw_list_run_part_add(&model_run, 1, 10);
	draw_list_run_cut_put(&model_run, tables, count, behind);
	draw_list_submit();
}
```

Several models in one run of parts go part by part with `draw_list_run_part_append`: every array of part 0 first,
then every array of part 1.

The list is at table 0, where the VDP1 reads it while it draws, so a program waits for the drawing to end before the
next submit. With `draw_list_frames_set` each list goes beside the one the VDP1 has, and a frame is made while the one
before is drawn. `draw_list_show` takes the place of `vdp1_sync` and `vdp1_sync_wait`:

```c
#include <draw_list.h>

#define LIST_TABLES 400

static void
frames(void)
{
	draw_list_frames_set(VDP1_VRAM(0x20), 2 * LIST_TABLES); // once: room for two lists

	for (;;) {
		draw_list_begin(NULL);
		// ... adds ...
		draw_list_submit(); // doesn't wait for the VDP1
		draw_list_show();   // this list is drawn from here on
	}
}
```

In the automatic interval (`vdp1_sync_interval_set(0)`) `draw_list_show` returns at once. Call it and `vdp2_sync`
together with interrupts masked, the show first, so that the frame's scrolls show with its sprites, and give the region
room for three frames. What the list shown reads is not to be written over until the next `draw_list_show`: a called run takes two places, a
kept run that is written again too, and so do textures and Gouraud tables that change.

Two places for a called run hold twice the longest it can be. A run made with `draw_list_run_region_init` shares the
list's region instead, and takes each frame only what it is going to have:

```c
#include <draw_list.h>

static draw_list_run_t model; // draw_list_run_region_init(&model, 1) once

void
frame_shared(const vdp1_cmdt_t *tables, uint16_t count)
{
	draw_list_begin(NULL);
	draw_list_run_add(&model, 10);
	draw_list_run_room_take(&model, count); // waits for the VDP1 only if it doesn't fit beside the frame shown
	draw_list_run_put(&model, tables, count);
	draw_list_submit();
	draw_list_show();
}
```

A scene of the two SH-2s asks for `bones_scene_count_get` of both before `bones_scene_link`.

A second screen in the same frame, a radar or the other player's half, is a window: `draw_list_window_open` starts
one, with its own clip and origin, and it is drawn over the ones before.

## A sprite in VRAM

A sprite's dots live in VDP1 VRAM. `sprite_vram_alloc` finds the room and `sprite_vram_load` queues the copy for the
next vertical blank, so the source has to stay as it is until then.

```c
#include <draw_list.h>
#include <sprite_vram.h>

#define SHIP_W 32
#define SHIP_H 32

extern const uint16_t ship_dots[SHIP_W * SHIP_H]; // 16-bit colours, a word a dot

bool
ship_load(draw_list_sprite_t *ship)
{
	void *chars = sprite_vram_alloc(SPRITE_VRAM_CHAR, sizeof(ship_dots), NULL);

	if (chars == NULL || !sprite_vram_load(chars, ship_dots, sizeof(ship_dots))) {
		return false; // no room in VRAM, or no room in this frame's queue
	}
	*ship = (draw_list_sprite_t){
		.form = DRAW_LIST_FORM_NORMAL,
		.points = { { .x = 144, .y = 96 } },
		.char_base = (vdp1_vram_t)chars,
		.width = SHIP_W,
		.height = SHIP_H,
		.draw_mode = { .color_mode = VDP1_CMDT_CM_RGB_32768 }
	};
	return true;
}
```

Call `sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT)` before the first load.

## A plane, and moving it

A plane is a tile set, a map of it and its palettes. `plane_layer_set` takes all the planes of the scene at once,
because they share the banks and the reads of VDP2 VRAM. A program that writes its own characters and names while it runs
uses `page_plane.h` instead, which places them in one copy or in two that change with the frame. Its screens are NBG0 to
NBG3, with characters of 8 x 8 or 16 x 16 dots, and NBG2 and NBG3 come and go while the rest is shown.

**A map too big for VRAM.** `scroll_plane` streams a map whose tiles all fit in VRAM. When the different cells don't
fit, `cell_cache.h` (#1223) keeps only the ones in sight: you set the screens with `page_plane`, answer which cell is
at (x, y) and unpack a cell's characters when asked (or say "not yet"), and call `cell_cache_view_set()` and
`cell_cache_update()` once a picture. Give it places for two pictures in a row.

```c
#include <scroll_plane.h>

#define SKY_W 64
#define SKY_H 32

extern const uint32_t sky_tiles[]; // 8 x 8 dots of 4 bits, 32 bytes a tile
extern const plane_cell_t sky_map[SKY_W * SKY_H];
extern const uint16_t sky_palette[16];

static plane_layer_t layer;

void
planes_set(void)
{
	static const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0,
			.colours = PLANE_BANKS_COLOURS_16,
			.tiles = sky_tiles,
			.tile_count = 200,
			.map = sky_map,
			.map_width = SKY_W,
			.map_height = SKY_H,
			.palettes = sky_palette,
			.palette_count = 1,
			.priority = 1,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = PLANE_BANKS_ANY
		}
	};

	plane_layer_set(&layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);
}

void
sky_move(int32_t dots)
{
	plane_scroll_set(&layer, VDP2_SCRN_NBG0, fix16_int32_from(dots), 0);
}
```

The layer keeps pointers to the tiles, the map and the palettes, so they have to stay. A map larger than the plane is
written into it as it scrolls. What the hardware can't show, four planes of 256 colours for one, stops with an assert
that names the screen and what it lacks.

## A fade

```c
#include <fade.h>

void
fade_out(void)
{
	static fade_t fade;

	fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK, VDP2_SCRN_COFF_A, &FADE_RGB_NONE,
	    &FADE_RGB_BLACK, 16);
	while (fade_step(&fade)) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
```

It uses the VDP2's colour offset, so it costs a few register writes a frame, whatever is on the screen. `fade_stop`
takes the offset off again.

The offset adds, so each channel reaches its end by itself: a blue that goes to white passes through cyan. A fade by
mix (`fade_mix_start`, or `fade_mix_begin` and `fade_mix_put` for a program that works the amounts out) takes the
picture to a colour as a whole: `colour * (32 - amount) + target * amount`, in 32nds. It takes the screens' colour
calculation and the line colour screen, so it isn't for a frame with something half transparent: that one fades by
offset. `fade.h` says what it takes and has an example.

## A screen split at a line

Water, a status bar, a screen in two halves: from a line down, the VDP2's registers have other values.

```c
#include <vdp2/split.h>

void
frame_show(uint16_t water_line, fix16_t back_x)
{
	// The whole picture
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, back_x);

	// The water: NBG0's palettes 512 colours further on, and NBG1 a little to a side
	vdp2_split_begin(water_line);
	vdp2_cram_offset_set(VDP2_SCRN_NBG0, VDP2_CRAM_ADDR(512));
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, back_x + FIX16(5));
	vdp2_split_end();

	vdp2_sync();
	vdp2_sync_wait();
}
```

The split goes with the frame's registers: it shows with its picture, stays while the picture stays, and a frame that asks
for none has none. A frame has up to four, from the top down, each on top of the one before.

- **Set the whole picture first and its splits after.** A split keeps the registers its calls changed.
- **It changes registers, not memory.** The water's palettes are in colour RAM from the start, beside the others. Under the
  line, scroll with `vdp2_scrn_scroll_x_set`: `plane_scroll_set` also writes map cells, which are the whole picture's.
- **Few registers.** They are written in the blank before the line, 428 cycles at 320 dots. On the native the first goes
  165 cycles after the interrupt, eight end at 247 and sixteen at 336; past 22 the last ones are late.
- **Timer 0 is the split's** from the first one on: a program with splits doesn't use `scu_timer_t0_set`.
- **In libgame2d** draw the maps, then give the split, then `endFrame`; both frame syncs take it.

Which registers a console takes at once, and which at the next line, isn't measured yet.

## The screens every game needs

```c
#include <dram-cart.h>
#include <fs_load.h>
#include <notice.h>
#include <save.h>

#define SAVE_NAME	"MYGAME"

static save_work_t save_work;
static uint8_t level[0x10000];
static uint32_t progress;

void
game_open(void)
{
	dram_cart_init();
	notice_cartridge_need(0x400000);
	if (fs_load("LEVEL1.BIN", level, sizeof(level), NULL) != FS_LOAD_OK) {
		notice_stop(notice_text_get(NOTICE_DISC));
	}
	save_init(&save_work);
	notice_save_ask(save_read(SAVE_DEVICE_INTERNAL, SAVE_NAME, &progress, sizeof(progress), NULL));
}
```

No cartridge, a disc that can't be read, and a backup memory that is full, unformatted or failing each have their text,
and `NOTICE_ERROR` is for the game's own. `notice_stop` never returns. `notice_ask`, which `notice_save_ask` calls, waits
for A and gives the screen back as it was. The letters and the background are in the program, so nothing is read from a
disc that may be the problem. `notice_style_set` and `notice_text_set` put the game's own in their place.

## Limits and costs

- A list takes three command tables to open, one to close, and two for each window after the first.
- A vertex goes from -1024 to 1023. One outside stops the program, or is refused with `DRAW_LIST_MODE_REFUSE`.
- High-speed shrink (`hss_enable`) draws a reduced sprite faster and less exactly. On the console a 64 x 64 character
  drawn 32 dots wide went from 152,400 cycles to 52,600 (#524).
- A sprite's colour ratios share eight registers.
