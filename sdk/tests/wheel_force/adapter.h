/**
 *    Name:         adapter.h
 *    Description:  A model of the wheel adapter written from docs/wheel-force.md alone, for the PC: it takes the levels of
 *                  TH and TR with their times and gives TL, R, L, D and U, and keeps the forces it was asked for (#1071)
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef WHEEL_FORCE_TEST_ADAPTER_H
#define WHEEL_FORCE_TEST_ADAPTER_H

#include <stdbool.h>
#include <stdint.h>

// What adapter_read() gives: TL in bit 4, R L D U in bits 3 to 0, where PDR has them (the document's section 1).
#define ADAPTER_TL 0x10
#define ADAPTER_NIBBLE 0x0F

// The nibbles of an order still to come and of its answer (section 4.3): 5 bytes.
#define ADAPTER_ORDER_BYTES 5

typedef enum {
	ADAPTER_IDLE,
	ADAPTER_READING,
	ADAPTER_GREETING,
	ADAPTER_ORDER,
	ADAPTER_RESULT
} adapter_state_t;

typedef struct {
	// Set by the test after adapter_init(), and whenever it wants.
	bool ready;             // READY: a wheel with a motor on the USB side
	uint8_t version;        // the highest version it knows, 1 by default
	uint64_t answer_ns;     // from a TR edge to TL's change (T3), 2000 by default
	uint64_t sample_ns;     // from a TR edge to the reading of TH (T2), 1000 by default
	uint8_t buttons[2];     // the first two bytes of the wheel's data (section 2), FFH by default
	uint8_t wheel;          // its third, 127 by default

	// What the test reads.
	adapter_state_t state;
	uint8_t spring_centre;
	uint8_t spring_strength;
	uint8_t constant_dir;
	uint8_t constant_strength;
	uint8_t shake_strength;
	uint8_t shake_hz;
	uint64_t shake_until_ns; // when the shake ends; a shake is on while shake_strength isn't 0
	uint32_t taken;          // orders answered TAKEN
	uint32_t wrong;          // orders answered WRONG
	uint32_t unknown;        // orders answered UNKNOWN
	uint32_t cut;            // messages cut short (what sets CUT, beside a wrong checksum)
	uint32_t let_go;         // times T8 ended a force
	bool cut_flag;           // the CUT bit
	uint8_t order[ADAPTER_ORDER_BYTES]; // the last order's bytes, as they came

	// The model's own.
	uint64_t now_ns;         // the last time it was given
	bool th;
	bool tr;
	uint64_t edge_ns;        // the last TR edge, or TH's for a reading
	uint64_t taken_ns;       // the last order taken
	uint32_t step;           // edges since the state began
	bool sample_due;         // a bit of an order waits for its T2
	uint8_t shown;           // TL and the nibble on the lines now
	uint8_t next;            // what they will be
	uint64_t next_ns;        // when; the nibble goes before TL by T4
	bool next_due;
} adapter_t;

// An adapter that has just started, its wheel ready, TH and TR at 1.
void adapter_init(adapter_t *adapter);

// The levels of the console's two lines from now_ns on. Times never go back.
void adapter_lines(adapter_t *adapter, uint64_t now_ns, bool th, bool tr);

// The adapter's five lines at now_ns.
uint8_t adapter_read(adapter_t *adapter, uint64_t now_ns);

// The force on the wheel at now_ns with its byte at x, from -255 (left) to 255 (right), the shake left out: the
// spring and the constant force added and cut at the limit (section 5).
int32_t adapter_force(adapter_t *adapter, uint64_t now_ns, uint8_t x);

#endif
