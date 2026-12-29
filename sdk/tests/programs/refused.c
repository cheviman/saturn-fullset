/**
 *    Name:         refused.c
 *    Description:  What program_exec() must refuse, each with its own error and the program going on (#1138); and then the same
 *                  file with nothing wrong, which must start. programs.py reads the lines
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>

#define QUIET	"QUIET.PRG"

static void
_exec(const char *what, const program_exec_t *exec)
{
	printf("refused: %s %d\n", what, program_exec(exec));
}

void
main(void)
{
	static const uint32_t word = 1;
	void * const low = (void *)LWRAM(0);

	_exec("missing", &(program_exec_t){ .name = "NOTHERE.PRG", .buffer = low, .buffer_size = LWRAM_SIZE });
	_exec("header", &(program_exec_t){ .name = "NOTPRG.PRG", .buffer = low, .buffer_size = LWRAM_SIZE });
	_exec("crc", &(program_exec_t){ .name = "DAMAGED.PRG", .buffer = low, .buffer_size = LWRAM_SIZE });
	_exec("size", &(program_exec_t){ .name = QUIET, .buffer = low, .buffer_size = 4096 });
	_exec("message", &(program_exec_t){ .name = QUIET, .buffer = low, .buffer_size = LWRAM_SIZE, .message = &word,
	    .message_size = sizeof(word) });
	_exec("picture", &(program_exec_t){ .name = QUIET, .buffer = low, .buffer_size = LWRAM_SIZE, .picture_kept = true });

	// The other program goes over this one's heap: quiet.c has 64 KB for that.
	const size_t size = 0x40000;
	void * const high = malloc(size);

	_exec("buffer", &(program_exec_t){ .name = QUIET, .buffer = high, .buffer_size = size });

	_exec("nothing", &(program_exec_t){ .name = QUIET, .buffer = low, .buffer_size = LWRAM_SIZE });
}
