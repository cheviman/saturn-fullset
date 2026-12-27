# Drawing with the VDP1 and the VDP2 directly

The Saturn has two video chips. The VDP1 draws sprites and polygons into a frame buffer, from a list of commands. The
VDP2 reads its planes from its own memory as the beam moves, and puts the VDP1's picture among them. libjanus gives
you both as they are: the lists, the memory and the registers are yours.

Start higher if you can: libgame2d for a 2D game, liblayer2d for planes and lists that are worked out for you,
libmic3d for models. Come here for what they don't do, or to know what they do.

## The display

`user_init` runs before `main`, and is the place to choose the screen.

```c
#define WIDTH 320
#define HEIGHT 224

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 8)); // the last word of VRAM
	vdp2_sprite_priority_set(0, 6); // where the VDP1's picture goes among the planes
	vdp2_tvmd_display_set();
}
```

The VDP2's calls change a copy of its registers in work RAM, and `vdp2_sync` sends it at the next vertical blank. That
is why a frame never shows half of a change.

## A list for the VDP1

A list starts with three commands that set the clips and the origin, and ends with one that says it ends.

```c
#include <string.h>

#define SQUARE_SIDE 32

enum {
	CMDT_PREAMBLE = 0,
	CMDT_SQUARE = VDP1_ENV_CMDT_PREAMBLE_COUNT,
	CMDT_END,
	CMDT_COUNT
};

static vdp1_cmdt_t cmdts[CMDT_COUNT];

void
list_build(void)
{
	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(319, 223),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(319, 223),
		.local = INT16_VEC2_INITIALIZER(160, 112) // (0, 0) is the middle of the screen
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE };

	memset(cmdts, 0, sizeof(cmdts));
	vdp1_env_preamble_populate(&cmdts[CMDT_PREAMBLE], &coords);

	vdp1_cmdt_polygon_set(&cmdts[CMDT_SQUARE]);
	vdp1_cmdt_draw_mode_set(&cmdts[CMDT_SQUARE], draw_mode);
	vdp1_cmdt_color_set(&cmdts[CMDT_SQUARE], RGB1555(1, 31, 20, 0));

	vdp1_cmdt_end_set(&cmdts[CMDT_END]);
}

void
square_draw(int16_t x, int16_t y)
{
	const int16_t right = (int16_t)(x + SQUARE_SIDE - 1); // the last dot is drawn too
	const int16_t bottom = (int16_t)(y + SQUARE_SIDE - 1);
	const int16_vec2_t corners[4] = {
		{ .x = x, .y = y },
		{ .x = right, .y = y },
		{ .x = right, .y = bottom },
		{ .x = x, .y = bottom }
	};

	vdp1_cmdt_vtx_set(&cmdts[CMDT_SQUARE], corners);

	vdp1_sync_cmdt_put(cmdts, CMDT_COUNT, 0);
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}
```

Put the list every frame: `vdp1_sync_render` draws nothing unless one was put. `vdp1_sync_wait` returns when the chip
has changed the frame buffers, so it also keeps the game at the screen's pace.

## A plane of the VDP2

A bit map is the shortest plane: one picture, no cells. The VDP2 reads VRAM in a fixed pattern of eight accesses, and
each bank has its own. A plane whose reads aren't in the pattern shows garbage, with no error. `plane_banks_set`, in
liblayer2d, works the pattern out.

```c
#include <string.h>

#include <plane_banks.h>

#define PICTURE_WORDS (512 * 256 / 4) // 512 x 256 dots of 8 bits, in 32-bit words

extern const uint32_t picture[PICTURE_WORDS];
extern const uint16_t palette[256];

void
picture_show(void)
{
	const vdp2_scrn_bitmap_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_256,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = VDP2_CRAM_ADDR(0),
		.bitmap_base = VDP2_VRAM_ADDR(0, 0)
	};
	volatile uint32_t * const vram = (volatile uint32_t *)VDP2_VRAM_ADDR(0, 0);
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);
	plane_banks_screens_t screens;
	plane_banks_plan_t plan;

	for (uint32_t i = 0; i < PICTURE_WORDS; i++) {
		vram[i] = picture[i];
	}
	for (uint32_t i = 0; i < 256; i++) {
		cram[i] = palette[i]; // colour RAM takes words, never bytes
	}

	memset(&screens, 0, sizeof(screens));
	screens.nbg[0] = (plane_banks_screen_t){
		.on = true,
		.bitmap = true,
		.colours = PLANE_BANKS_COLOURS_256,
		.reduction = 1,
		.cg_size = PICTURE_WORDS * sizeof(uint32_t),
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = VDP2_VRAM_BANK_A0
	};
	screens.vcs_bank = PLANE_BANKS_ANY;
	plane_banks_set(&screens, &plan);

	vdp2_scrn_bitmap_format_set(&format);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
	vdp2_sync();
	vdp2_sync_wait();
}
```

`sdk/samples/tiles` and `sdk/samples/palette` do the same with cells.

## Limits and costs

- A command takes 32 bytes of VDP1 VRAM. The default partitions leave room for 2048.
- A 16-bit frame buffer is erased while it is shown. In the variable change mode the vertical blank erases it, and
  reaches 179 rows of a 320 x 224 screen on NTSC. `vdp1_sync_erase_cover_set` covers the rest.
- A field on NTSC is 449,204 cycles of the SH-2 at 320 dots, so that is what a game has at 60 frames a second.
- The DMA of the SCU can't read or write low work RAM: it locks the machine. Keep a list or a picture you copy with it
  in high work RAM.
