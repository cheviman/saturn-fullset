/**
 *    Name:         run_m68k.c
 *    Description:  The codecs disc's QOA on the SCSP's 68000 (#50): the master copies the 68000's program (m68k.c) and
 *                  the clip to sound RAM, tells it to decode, and times it from there to its answer. Then it has it
 *                  decode again for the samples' hash, which costs time of its own.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "codecs_test.h"
#include "qoa.h"
#include "run.h"

// Put in this program by saturn_embed_m68k_program (sdk/cmake/saturn_m68k.cmake).
extern const uint8_t codecs_m68k_m68k[];
extern const uint8_t codecs_m68k_m68k_end[];

// Sound RAM as the SH-2 sees it, through the cache-through area, written in the 16-bit words of the 68000's own bus
// to it (tests/m68k/main.c), and its 512 KB.
#define SOUND_RAM(x)		(0x25A00000UL + (x))
#define SOUND_RAM_SIZE		0x80000UL
// Where a clip goes: past the program and its variables, under the stack at the top.
#define CLIP_OFFSET		0x8000UL
#define STACK_SIZE		0x1000UL
#define MAILBOX(word)		(CODECS_M68K_MAILBOX + 4 * (word))

// Between two looks at the 68000's answer, in FRT ticks (phi/8: about 0.6 ms): each look is a read of sound RAM,
// which takes the 68000's turn there. The looks before a 68000 that never answers is given up on: about a minute,
// past the slowest clip.
#define POLL_TICKS		2000
#define POLLS_MAX		100000

static cpu_perf_t _perf;
// The last command's number.
static uint16_t _number;

static void
_word_write(uint32_t offset, uint16_t value)
{
	*(volatile uint16_t *)SOUND_RAM(offset) = value;
}

static void
_long_write(uint32_t offset, uint32_t value)
{
	_word_write(offset, (uint16_t)(value >> 16));
	_word_write(offset + 2, (uint16_t)value);
}

static uint32_t
_long_read(uint32_t offset)
{
	const uint32_t high = *(volatile uint16_t *)SOUND_RAM(offset);

	return (high << 16) | *(volatile uint16_t *)SOUND_RAM(offset + 2);
}

// size is even: the linker script and QOA's 8-byte slices see to it.
static void
_copy(uint32_t offset, const uint8_t *from, uint32_t size)
{
	const uint16_t *src = (const uint16_t *)(const void *)from;

	for (uint32_t i = 0; i < size; i += 2) {
		_word_write(offset + i, *src++);
	}
}

// Has the 68000 run a command, and waits for its answer. False when it never answers.
static bool
_command(uint32_t command)
{
	_number++;
	_long_write(MAILBOX(CODECS_M_COMMAND), command);
	_word_write(MAILBOX(CODECS_M_NUMBER) + 2, _number);

	for (uint32_t polls = 0; polls < POLLS_MAX; polls++) {
		const uint32_t from = cpu_perf_count_get();

		while (cpu_perf_count_get() - from < POLL_TICKS) {
		}
		if (_long_read(MAILBOX(CODECS_M_ANSWER)) == _number) {
			return true;
		}
	}
	return false;
}

void
codecs_run_init(void)
{
	// Stopped before its memory is written, then started on the program's vectors.
	smpc_smc_sndoff_call();
	_copy(0, codecs_m68k_m68k, (uint32_t)(codecs_m68k_m68k_end - codecs_m68k_m68k));
	for (uint32_t i = 0; i < CODECS_MAILBOX_WORDS; i++) {
		_long_write(MAILBOX(i), 0);
	}
	smpc_smc_sndon_call();
}

void
codecs_run(const uint8_t *data, uint32_t size, volatile uint32_t *words)
{
	codec_qoa_info_t info;

	if (size > SOUND_RAM_SIZE - CLIP_OFFSET - STACK_SIZE || (size & 1) != 0 ||
	    codec_qoa_info_get(data, size, &info) == CODEC_QOA_ERROR) {
		return;
	}
	_copy(CLIP_OFFSET, data, size);
	_long_write(MAILBOX(CODECS_M_FILE), CLIP_OFFSET);
	_long_write(MAILBOX(CODECS_M_SIZE), size);

	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	const bool timed = _command(CODECS_COMMAND_TIME);
	cpu_perf_stop(&_perf);

	if (!timed || !_command(CODECS_COMMAND_HASH) || _long_read(MAILBOX(CODECS_M_SAMPLES)) == 0) {
		return;
	}

	words[CODECS_C_RATE] = info.rate;
	words[CODECS_C_CHANNELS] = info.channels;
	words[CODECS_C_SAMPLES] = _long_read(MAILBOX(CODECS_M_SAMPLES));
	words[CODECS_C_HASH] = _long_read(MAILBOX(CODECS_M_HASH));
	words[CODECS_C_DECODE] = cpu_perf_ticks_get(&_perf);
	words[CODECS_C_OK] = 1;
}
