/**
 *    Name:         cases.c
 *    Description:  The split screens' corners (vdp2/split.h, #1097), over the back screen alone: its colour is the same in
 *                  the whole picture and each split gives it another colour offset, so a picture is bands of one colour,
 *                  whose lines and colours sdk/tests/vdp2_split.py knows. In order:
 *                  - four splits in a frame, three on lines that follow one another;
 *                  - a split at 100 that changes 1 to VDP2_SPLIT_REGS_MAX registers, the back's offset the last written;
 *                  - interrupts held from line 60 to the V blank, over a split at 100;
 *                  - double-density interlace, a split at line 101 of 448.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <vdp2/split.h>

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x01FFFE)
#define SPLIT_LINE 100
#define SPLIT_LINE_ODD 101
// Fields each picture stays, so that one alone can't pass for it
#define FIELDS 4
#define HELD_FROM 60
#define MASK_ALL 15

// The first words of registers nothing here shows: the map and scroll of NBG2 and NBG3, the rotation screens' maps, the
// windows (ST-058-R2 16.1, p. 296-314). Each has its count.
static const struct { uint16_t offset, count; } _idle[] = {
	{ 0x048, 4 }, { 0x050, 16 }, { 0x090, 4 }, { 0x0C0, 8 }
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

// The back's colour is black with this offset, so it is this colour.
static void
_colour(int16_t red, int16_t green, int16_t blue)
{
	const vdp2_scrn_coff_rgb_t rgb = { .r = red, .g = green, .b = blue };

	vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_A, &rgb);
}

static void
_show(uint32_t fields)
{
	vdp2_sync();
	vdp2_sync_wait();
	if (fields > 1) {
		vdp2_tvmd_vblank_in_next_wait(fields - 1);
	}
}

static void
_idle_change(uint32_t count)
{
	for (uint32_t i = 0; (i < (sizeof(_idle) / sizeof(_idle[0]))) && (count != 0); i++) {
		for (uint32_t k = 0; (k < _idle[i].count) && (count != 0); k++, count--) {
			vdp2_regs_shadow.buffer[(_idle[i].offset >> 1) + k] ^= 1;
		}
	}
}

void
main(void)
{
	vdp2_scrn_coff_set(VDP2_SCRN_BACK, VDP2_SCRN_COFF_A);

	// Four splits. Each gives the red and leaves the blue of the one before
	_colour(16, 0, 0);
	vdp2_split_begin(50);
	_colour(32, 0, 64);
	vdp2_split_end();
	for (uint16_t line = 51; line < 53; line++) {
		vdp2_split_begin(line);
		vdp2_regs_shadow.buffer[0x114 >> 1] = (uint16_t)(line + 100);
		vdp2_split_end();
	}
	vdp2_split_begin(223);
	vdp2_regs_shadow.buffer[0x114 >> 1] = 48;
	vdp2_split_end();
	_show(FIELDS);

	// The offset's blue, COAB, is written after the idle registers, whose addresses are all lower. The red says which
	// picture it is
	for (uint32_t count = 1; count <= (VDP2_SPLIT_REGS_MAX - 1); count++) {
		_colour((int16_t)(count * 4), 128, 0);
		vdp2_split_begin(SPLIT_LINE);
		_idle_change(count - 1);
		_colour((int16_t)(count * 4), 128, 255);
		vdp2_split_end();
		_show(FIELDS);
	}

	// The interrupts held over the line and over the V blank: that field has no split, the next has it at its line
	_colour(200, 0, 0);
	vdp2_split_begin(SPLIT_LINE);
	_colour(200, 0, 255);
	vdp2_split_end();
	_show(FIELDS);
	vdp2_tvmd_vblank_out_wait();
	vdp2_tvmd_vcount_wait(HELD_FROM);
	{
		const uint32_t sr_mask = cpu_intc_mask_get();

		cpu_intc_mask_set(MASK_ALL);
		vdp2_tvmd_vblank_in_wait();
		cpu_intc_mask_set(sr_mask);
	}
	vdp2_tvmd_vblank_in_next_wait(FIELDS);

	// A line of the picture in double density: the field's is half of it
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_DOUBLE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	_colour(0, 200, 0);
	vdp2_split_begin(SPLIT_LINE_ODD);
	_colour(0, 200, 255);
	vdp2_split_end();
	_show(FIELDS);

	while (true) {
		_show(1);
	}
}
