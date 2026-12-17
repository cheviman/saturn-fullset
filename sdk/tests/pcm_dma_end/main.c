/**
 *    Name:         main.c
 *    Description:  The PCM end's DMA disc (#520, #399): a 16384-byte mono 16-bit sound at 44100 Hz copied into a
 *                  16 KB ring of sound RAM in every V-blank-in by the SCU's level-2 DMA, as spec/sgl/sound.md says
 *                  SGL's PCM does: 1536 bytes a frame, the ring entered at 0C00H (where #399's run had it,
 *                  spec/sgl/records/pcm_end.txt), going on 2 bytes back after each turn, and in the V-blank-in where
 *                  the data runs out the rest of the frame's bytes from a buffer of the program's own and then the
 *                  sound's last piece, 2 bytes, each followed by a wait for its end interrupt with every other SCU
 *                  interrupt masked. The wait is armed after the start, so an end the master takes before it (the
 *                  native's before #520: 2 cycles after D2EN for 2 bytes) is never seen and the program stops
 *                  there; on the console the same transfer's end comes some 45 instructions on, inside the wait.
 *                  The back screen goes green 30 frames after the last piece; it stays blue if the program stops.
 *                  Janus code only: no Sega library. No slot is keyed: the stop is the DMA's, not the sound's.
 *    Version:      0.1.1
 *    Created:      07-12-2026
 *    Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
 *                  07-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"pcm_dma_end 0.1.0 (#520)"

// ---------- The sound and its ring (spec/sgl/sound.md, spec/sgl/records/pcm_end.txt) ----------
#define SOUND_BYTES		16384		// #399's sound: 16384 bytes, mono, 16 bits, 44100 Hz
#define PIECE_BYTES		1536		// a frame's copy at 44100 Hz, 16 bits
#define RING_BYTES		0x4000		// sound RAM 7C000H-7FFFFH
#define RING_SOUND_RAM		0x7C000
#define RING_FIRST		0x0C00		// frame 746 of #399's run with the ODE: data + 0H at 7CC00H
#define SAMPLE_BYTES		2		// after a turn the copy goes on one 16-bit sample back
#define SOUND_RAM_BASE		0x25A00000UL	// sound RAM, cache-through (SCU User's Manual, Figure 1.3, p. 4)
#define DMA_LEVEL		2
// While the end is awaited only the DMA ends are open (IMS FFFFF1FFH in #399's run), and the CPU takes levels above 5:
// the DMA ends are 5, 6 and 6 (SCU User's Manual, Table 2.1, p. 27).
#define IMS_DMA_ENDS_ONLY	(SCU_IC_MASK_ALL & ~(SCU_IC_MASK_LEVEL_0_DMA_END | SCU_IC_MASK_LEVEL_1_DMA_END | SCU_IC_MASK_LEVEL_2_DMA_END))
#define SR_DMA_ENDS		4
// The frames after the last piece that say the program went on (pcm_console.txt's "went on")
#define FRAMES_AFTER		30

// ---------- The screen (sh2_irq_hold's colours) ----------
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

static int16_t _sound[SOUND_BYTES / sizeof(int16_t)] __aligned(16);
static int16_t _silence[PIECE_BYTES / sizeof(int16_t)] __aligned(16);

static volatile uint32_t _waiting;
static volatile uint32_t _frames_after;
static volatile uint32_t _pieces;
static uint32_t _pos;
static uint32_t _ring;
static bool _ended;

static void
_dma_end(void *work __unused)
{
	_waiting = 0;
}

// A level-2 transfer into sound RAM, started and then waited for as the pattern does it: the wait is armed after
// D2EN, inside the V-blank-in, with the other SCU interrupts masked.
static void
_transfer_wait(uint32_t ring, const void *src, uint32_t len)
{
	scu_dma_handle_t handle = { 0 };
	const scu_dma_level_cfg_t cfg = {
		.mode = SCU_DMA_MODE_DIRECT,
		.xfer.direct.len = len,
		.xfer.direct.dst = SOUND_RAM_BASE + RING_SOUND_RAM + ring,
		.xfer.direct.src = (uint32_t)src,
		.space = SCU_DMA_SPACE_BUS_B,
		.stride = SCU_DMA_STRIDE_2_BYTES,
		.update = SCU_DMA_UPDATE_NONE
	};

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_set(DMA_LEVEL, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);
	scu_dma_level_end_set(DMA_LEVEL, _dma_end, NULL);

	const scu_ic_mask_t ims = scu_ic_mask_get();
	const uint8_t sr = cpu_intc_mask_get();

	scu_ic_mask_set(IMS_DMA_ENDS_ONLY);
	cpu_intc_mask_set(SR_DMA_ENDS);
	scu_dma_level_fast_start(DMA_LEVEL);
	_waiting = 1;
	while (_waiting != 0) {
	}
	cpu_intc_mask_set(sr);
	scu_ic_mask_set(ims);
	_pieces++;
}

// A frame's copy, in the V-blank-in
static void
_vblank_in(void *work __unused)
{
	if (_ended) {
		_frames_after++;
		return;
	}

	const uint32_t left = SOUND_BYTES - _pos;
	const uint32_t room = RING_BYTES - _ring;
	uint32_t n = (left < PIECE_BYTES) ? left : PIECE_BYTES;

	if (n > room) {
		n = room;
	}

	if (n == left) {
		// The data runs out: the rest of the frame's bytes from the program's own buffer, then the last piece.
		uint32_t fill = PIECE_BYTES - n;

		if (fill > room - n) {
			fill = room - n;
		}
		if (fill > 0) {
			_transfer_wait(_ring + n, _silence, fill);
		}
		_transfer_wait(_ring, (const uint8_t *)_sound + _pos, n);
		_ended = true;
		return;
	}

	_transfer_wait(_ring, (const uint8_t *)_sound + _pos, n);
	_pos += n;
	_ring += n;
	if (_ring == RING_BYTES) {
		_ring = 0;
		_pos -= SAMPLE_BYTES;
	}
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	// A saw tooth: what the samples are does not matter to the DMA.
	for (uint32_t i = 0; i < SOUND_BYTES / sizeof(int16_t); i++) {
		_sound[i] = (int16_t)(i << 6);
	}

	_pos = 0;
	_ring = RING_FIRST;
	_ended = false;
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	for (;;) {
		dbgio_printf("\x1b[1;1H" VERSION "\n\npieces %lu\nframes after the end %lu\n", (unsigned long)_pieces,
		    (unsigned long)_frames_after);
		if (_frames_after >= FRAMES_AFTER) {
			dbgio_printf("went on\n");
			vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_PASS);
		}
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
