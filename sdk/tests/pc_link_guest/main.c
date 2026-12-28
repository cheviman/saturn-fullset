/**
 *    Name:         main.c
 *    Description:  The program tests/pc_link_disc.py runs over the link (#1076). It takes what the PC wrote at REQUEST,
 *                  fills BLOCK from its seed, sets the slave counting, and opens its own server.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026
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
// Less what gdb's stub takes, at the end.
#define STAGING_SIZE		(LWRAM_SIZE - 0x3F00 - 0x2000)
#define STUB_MAGIC		0x47444253UL

#define PATTERN_SIZE		0x1000

#define FLAG_POLL		0x01	// received by pc_link_poll() alone
#define FLAG_WIDE		0x02	// 352 dots, the faster clock
#define FLAG_LOG		0x04	// a line of the log and one of stdout every frame, numbered
#define FLAG_RETURN		0x08	// the PC writes it while the program runs: back to RATE_SAFE, by interrupts

#define RETURN_FRAMES		10
// request->go: run gdb_after, and for this one with the server closed around it (#1091).
#define GO_CLOSE		2
// request->slave: load gdb_line into the slave's cache, or run the function on it.
#define SLAVE_LOAD		1
#define SLAVE_RUN		2
#define RATE_SAFE		(((_flags & FLAG_WIDE) != 0) ? 55930 : 52488)

typedef struct request {
	uint32_t magic;
	uint32_t seed;
	uint32_t rate;
	uint32_t flags;
	uint32_t result;	// pc_link_open()'s, and the rate it has: this program's to write
	uint32_t rate_real;
	// tests/pc_link_gdb.py's (#91): gdb's stub is in BLOCK, how long it is, what pc_link_gdb_start() said plus 100H, and
	// 1 to stop once.
	uint32_t stub_magic;
	uint32_t stub_size;
	uint32_t stub_result;
	uint32_t stop;
	uint32_t go;
	uint32_t after;		// what gdb_after said
	uint32_t slave;		// the slave does it and writes 0
	uint32_t slave_result;
} request_t;

static uint32_t _flags;

// What tests/pc_link_gdb.py plants breakpoints on (#1091): gdb_after(x) is x + 7, its last add in a delay slot; and one
// cache line with a function that is run to load it, and after it gdb_line(x), x + 1, the one that gets the breakpoint.
extern uint32_t gdb_after(uint32_t value);
extern void gdb_line_load(void);
extern uint32_t gdb_line(uint32_t value);

__asm__(
	".pushsection .text\n"
	".balign 16\n"
	".global _gdb_after\n"
	"_gdb_after:\n"
	"	mov r4, r0\n"
	"	add #1, r0\n"
	"	add #2, r0\n"
	"	rts\n"
	"	add #4, r0\n"
	".balign 16\n"
	".global _gdb_line_load\n"
	"_gdb_line_load:\n"
	"	rts\n"
	"	nop\n"
	".global _gdb_line\n"
	"_gdb_line:\n"
	"	mov r4, r0\n"
	"	rts\n"
	"	add #1, r0\n"
	".balign 16\n"
	".popsection\n");

static void
_slave_entry(void)
{
	volatile uint32_t * const counter = (volatile uint32_t *)(CPU_CACHE_THROUGH | COUNTER);
	volatile request_t * const request = (volatile request_t *)(CPU_CACHE_THROUGH | REQUEST);

	while (true) {
		(*counter)++;

		if (request->slave == SLAVE_LOAD) {
			cpu_cache_line_purge((void *)(uintptr_t)gdb_line_load);
			gdb_line_load();
			request->slave = 0;
		} else if (request->slave == SLAVE_RUN) {
			request->slave_result = gdb_line(0x100);
			request->slave = 0;
		}
	}
}

// What tests/pc_link_gdb.py stops in: a frame for each, and in the last a jump table, calls and a loop, for the steps.
#define KEPT_WHOLE	__attribute__((noipa, used))

static KEPT_WHOLE uint32_t
gdb_leaf(uint32_t value)
{
	return (value * 3) ^ 0x5A;
}

static KEPT_WHOLE uint32_t
gdb_place(uint32_t turns, uint32_t value)
{
	uint32_t sum = value;

	for (uint32_t i = 0; i < turns; i++) {
		switch (sum % 7) {
		case 0:
			sum += gdb_leaf(i);
			break;
		case 1:
			sum ^= i << 5;
			break;
		case 2:
			sum = (sum >> 3) + i;
			break;
		case 3:
			sum -= gdb_leaf(sum);
			break;
		case 4:
			sum += 0x1234;
			break;
		case 5:
			sum = ~sum;
			break;
		default:
			sum += 11;
			break;
		}
	}

	return sum;
}

static KEPT_WHOLE uint32_t
gdb_middle(uint32_t value)
{
	return gdb_place(6, value + 1) + 1;
}

static KEPT_WHOLE uint32_t
gdb_outer(uint32_t value)
{
	return gdb_middle(value + 0x100) + 1;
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

	request->go = 0;
	request->slave = 0;

	cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_ICI);
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	// What tests/console_mcp.py reads by words: color RAM, and the frame buffer, which stays the one it is (manual change,
	// and none asked for: FCM 1, FCT 0, ST-013-R3's FBCR).
	MEMORY_WRITE(16, VDP1(FBCR), 0x0002);
	vdp2_sync();
	vdp2_sync_wait();
	vdp2_sync();
	vdp2_sync_wait();
	for (uint32_t i = 0; i < (PATTERN_SIZE / 2); i++) {
		MEMORY_WRITE(16, VDP1_FB(i * 2), (uint16_t)((i * 0x3B1) + 0x1234));
		MEMORY_WRITE(16, VDP2_CRAM(i * 2), (uint16_t)((i * 0x2F3) + 0x0421));
	}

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

		if (request->stub_magic == STUB_MAGIC) {
			request->stub_magic = 0;
			// Past the cache, as the link wrote it.
			request->stub_result = 0x100 | (uint32_t)pc_link_gdb_start((const void *)(CPU_CACHE_THROUGH | BLOCK),
			    request->stub_size);
		}

		if (request->stop == 1) {
			request->stop = 0;
			pc_link_gdb_break();
		}

		if (request->go != 0) {
			const uint32_t go = request->go;

			request->go = 0;

			if (go == GO_CLOSE) {
				// The upload that asks for it gets its status first.
				for (uint32_t i = 0; i < RETURN_FRAMES; i++) {
					pc_link_poll();
					vdp2_sync();
					vdp2_sync_wait();
				}
				pc_link_close();
			}

			request->after = gdb_after(go);

			if (go == GO_CLOSE) {
				(void)pc_link_open(&config);
			}
		}

		// Not when it polls: at 209,953 a character is 1280 cycles, and what runs between two polls has to fit in that.
		if ((_flags & FLAG_POLL) == 0) {
			// What pc_link_poll() leaves in them depends on a PC being on the line, and a gdb shows them at gdb_outer()'s entry.
			__asm__ volatile ("mov #0, r1\n\tmov #0, r2\n\tmov #0, r3\n\tmov #0, r5\n\tmov #0, r6\n\tmov #0, r7"
			    ::: "r1", "r2", "r3", "r5", "r6", "r7");
			(void)gdb_outer(BLOCK_SIZE);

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
