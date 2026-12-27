/**
 *    Name:         main.c
 *    Description:  The program tests/pc_link_disc.py runs over the link (#1076). It takes what the PC wrote at REQUEST,
 *                  fills BLOCK from its seed, sets the slave counting, and opens its own server.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <string.h>

// tests/pc_link_disc.py has these numbers too.
#define REQUEST			LWRAM(0x00000000)
#define REQUEST_MAGIC		0x50434C4BUL
#define COUNTER			LWRAM(0x00000100)
#define BLOCK			LWRAM(0x00000200)
#define BLOCK_SIZE		0x2000
#define LOG			LWRAM(0x00002400)
#define LOG_SIZE		0x1000
#define STAGING			LWRAM(0x00003F00)
#define STAGING_SIZE		(LWRAM_SIZE - 0x3F00)

#define FLAG_POLL		0x01	// received by pc_link_poll() alone
#define FLAG_WIDE		0x02	// 352 dots, the faster clock
#define FLAG_LOG		0x04	// a line of the log and one of stdout every frame, numbered
#define FLAG_RETURN		0x08	// the PC writes it while the program runs: back to RATE_SAFE, by interrupts

#define RETURN_FRAMES		10
#define RATE_SAFE		(((_flags & FLAG_WIDE) != 0) ? 55930 : 52488)

typedef struct request {
	uint32_t magic;
	uint32_t seed;
	uint32_t rate;
	uint32_t flags;
	uint32_t result;	// pc_link_open()'s, and the rate it has: this program's to write
	uint32_t rate_real;
} request_t;

static uint32_t _flags;

static void
_slave_entry(void)
{
	volatile uint32_t * const counter = (volatile uint32_t *)(CPU_CACHE_THROUGH | COUNTER);

	while (true) {
		(*counter)++;
	}
}

void
main(void)
{
	volatile request_t * const request = (volatile request_t *)(CPU_CACHE_THROUGH | REQUEST);
	uint8_t * const block = (uint8_t *)BLOCK;

	uint32_t value = request->seed;
	uint32_t frame = 0;

	for (uint32_t i = 0; i < BLOCK_SIZE; i++) {
		value = (value * 1664525UL) + 1013904223UL;
		block[i] = (uint8_t)(value >> 24);
	}

	cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_ICI);
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	pc_link_config_t config = {
		.rate = request->rate,
		.receive = ((_flags & FLAG_POLL) != 0) ? PC_LINK_RECEIVE_POLL : PC_LINK_RECEIVE_INTERRUPT,
		.staging = { (void *)STAGING, STAGING_SIZE },
		.log = { (void *)LOG, LOG_SIZE }
	};

	request->result = (uint32_t)pc_link_open(&config);
	request->rate_real = pc_link_rate_get();

	while (true) {
		pc_link_poll();

		if ((request->flags & FLAG_RETURN) != 0) {
			// The flag is seen as it is written, before the command's check has come: its status goes out first
			for (uint32_t i = 0; i < RETURN_FRAMES; i++) {
				pc_link_poll();
				vdp2_sync();
				vdp2_sync_wait();
			}
			config.rate = RATE_SAFE;
			config.receive = PC_LINK_RECEIVE_INTERRUPT;
			request->flags = 0;
			_flags = 0;
			(void)pc_link_open(&config);
			request->rate_real = pc_link_rate_get();
		}

		if ((_flags & FLAG_POLL) == 0) {
			if ((_flags & FLAG_LOG) != 0) {
				// An error: every build keeps it
				log_error("a line of the log %lu", frame);
				(void)printf("a line of stdout %lu\n", frame);
				frame++;
			}
			vdp2_sync();
			vdp2_sync_wait();
		}
	}
}

void
user_init(void)
{
	const volatile request_t * const request = (const volatile request_t *)(CPU_CACHE_THROUGH | REQUEST);

	_flags = (request->magic == REQUEST_MAGIC) ? request->flags : 0;

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,
	    ((_flags & FLAG_WIDE) != 0) ? VDP2_TVMD_HORZ_NORMAL_B : VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 16, 0));
	vdp2_tvmd_display_set();
}
