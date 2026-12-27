/**
 *    Name:         time.c
 *    Description:  How long a message to the wheel adapter takes the master SH-2 (#1071): smpc_wheel_force.c built in with
 *                  an adapter that answers at once, so what is timed is the console's own part
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The library's source is included with its reads of PDR going to _answer_get() here: it reads PDR as the library would,
 *    and gives the answer docs/wheel-force.md says for the edge it is at. The writes are the library's, on port 1 with
 *    nothing on it. What the stand-in takes over the plain read is timed apart and given too, for wheel_force_disc.py to take
 *    away. The adapter's own time isn't here: 48 answers of up to 10 us each (T3) come on top.
 */

#include <stdio.h>

#include <janus.h>
#include <smpc/port.h>

#define EDGES_WHOLE	48
#define RUNS		8
#define LINE_TR_BIT	0x20

// The document's answers to edges 1 to 48 (sections 4.2 to 4.4): TL in bit 4 and the nibble. READY and ACTIVE at 1.
static uint8_t _answers[EDGES_WHOLE + 1];
static uint32_t _edge_count;
static uint32_t _message_edges;
static uint8_t _tr;
static uint8_t _port_1_id = ID_RACING;
static uint32_t _reads;

static uint8_t __noinline
_answer_get(uint8_t port)
{
	(void)smpc_port_data_get(port);
	_reads++;

	return _answers[_edge_count];
}

static void __noinline
_lines_set(uint8_t port, uint8_t data)
{
	smpc_port_data_set(port, data);
	if (((data ^ _tr) & LINE_TR_BIT) != 0) {
		_tr = data & LINE_TR_BIT;
		_edge_count++;
	}
}

// The writes around the message, before the port is taken and after it is given back, aren't edges of it
static void
_direct_set(uint8_t port, bool direct)
{
	smpc_port_direct_set(port, direct);
	if (direct) {
		_tr = LINE_TR_BIT;
		_edge_count = 0;
	} else {
		_message_edges = _edge_count;
	}
}

static void
_ids_get(uint8_t ids[2])
{
	ids[0] = _port_1_id;
	ids[1] = ID_UNCONNECTED;
}

#define smpc_port_data_get _answer_get
#define smpc_port_data_set _lines_set
#define smpc_port_direct_set _direct_set
#define __smpc_peripheral_direct_ids _ids_get
#include <smpc_wheel_force.c>
#undef smpc_port_data_get
#undef smpc_port_data_set
#undef smpc_port_direct_set
#undef __smpc_peripheral_direct_ids

static void
_answers_make(void)
{
	static const uint8_t greeting[] = { 0x0A, 0x15, 0x01, 0x1E, 0x03, 0x1C };

	_answers[0] = 0x11;
	for (uint32_t edge = 1; edge <= EDGES_WHOLE; edge++) {
		_answers[edge] = ((edge & 1) != 0) ? 0x00 : 0x10;
	}
	for (uint32_t i = 0; i < sizeof(greeting); i++) {
		_answers[1 + i] = greeting[i];
	}
	_answers[EDGES_WHOLE - 1] = 0x09;
	_answers[EDGES_WHOLE] = 0x16;
}

static uint32_t
_turn_time(void)
{
	_message_edges = 0;
	_reads = 0;
	// Read by the program, so the forces go on
	__smpc_peripheral_takes++;

	const uint32_t start = cpu_perf_count_get();

	_turn();

	return cpu_perf_count_get() - start;
}

void
main(void)
{
	cpu_perf_init();
	_answers_make();

	// The stand-ins against the calls they stand for, over a message's count of each
	uint32_t start = cpu_perf_count_get();

	for (uint32_t i = 0; i < 96; i++) {
		smpc_port_data_set(1, 0x00);
	}
	const uint32_t write_plain = cpu_perf_count_get() - start;

	start = cpu_perf_count_get();
	for (uint32_t i = 0; i < 96; i++) {
		_lines_set(1, 0x00);
	}
	const uint32_t write_stand = cpu_perf_count_get() - start;

	start = cpu_perf_count_get();
	for (uint32_t i = 0; i < 96; i++) {
		(void)smpc_port_data_get(1);
	}
	const uint32_t read_plain = cpu_perf_count_get() - start;

	_edge_count = 0;
	start = cpu_perf_count_get();
	for (uint32_t i = 0; i < 96; i++) {
		(void)_answer_get(1);
	}
	const uint32_t read_stand = cpu_perf_count_get() - start;

	printf("plain write=%lu read=%lu stand write=%lu read=%lu\n", (unsigned long)write_plain, (unsigned long)read_plain,
	    (unsigned long)write_stand, (unsigned long)read_stand);

	// At the level the SMPC's interrupt has, with nothing over it
	cpu_intc_mask_set(15);
	for (uint32_t i = 0; i < RUNS; i++) {
		smpc_wheel_force_spring(1, WHEEL_CENTER, (uint8_t)(i + 1));

		const uint32_t ticks = _turn_time();

		printf("message ticks=%lu edges=%lu reads=%lu available=%u\n", (unsigned long)ticks, (unsigned long)_message_edges,
		    (unsigned long)_reads, smpc_wheel_force_available(1));
	}

	// The fields with nothing to send, with a wheel there and with a pad
	for (uint32_t i = 0; i < 2; i++) {
		const uint32_t ticks = _turn_time();

		printf("quiet ticks=%lu edges=%lu\n", (unsigned long)ticks, (unsigned long)_message_edges);
	}
	_port_1_id = ID_DIGITAL;
	for (uint32_t i = 0; i < 2; i++) {
		const uint32_t ticks = _turn_time();

		printf("pad ticks=%lu edges=%lu\n", (unsigned long)ticks, (unsigned long)_message_edges);
	}
	printf("ms ticks=%lu\n", (unsigned long)cpu_frt_count_1ms_get());
	printf("wheel_force_time end\n");

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
