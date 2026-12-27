# The 2D layer: sprites and planes

liblayer2d keeps the lists and the plans that both video chips need. It places characters in VDP1 VRAM, sorts a
frame's sprites by depth, places the VDP2's planes and works out which memory bank serves each read. The game logic,
the pads and the time stay in the program.

Take libgame2d first if its calls are enough: it is built on this one. Take liblayer2d when you want windows, several
planes, colour calculation or more sprites than libgame2d's calls allow, and libjanus alone when you write the lists
yourself.

## A frame of the draw list

`draw_list_init` once; then, each frame, begin, add in any order, submit. The depth decides what is drawn first: the
larger, the farther.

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
because they share the banks and the reads of VDP2 VRAM.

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
