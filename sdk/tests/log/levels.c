/**
 *    Name:         levels.c
 *    Description:  The log's levels (#26): one line each, the arguments of the ones left out, the runtime
 *                  threshold, a line too long, libjanus's own line and one of libjanus's asserts
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    log.py reads main() below and works out from it, and from the threshold of each disc, what the SCI must send:
 *    one statement a line, each one of the forms it knows (log.py, levels_expected).
 */

#include <fcntl.h>
#include <stdio.h>

#include <janus.h>

// The levels whose arguments were evaluated, a bit each.
static unsigned int _evaluated = 0;

static int
evaluate(int level)
{
	_evaluated |= 1U << level;

	return level;
}

void
main(void)
{
	log_error("first error, level %d", evaluate(LOG_LEVEL_ERROR));
	log_warn("first warn, level %d", evaluate(LOG_LEVEL_WARN));
	log_info("first info, level %d", evaluate(LOG_LEVEL_INFO));
	log_debug("first debug, level %d", evaluate(LOG_LEVEL_DEBUG));
	log_trace("first trace, level %d", evaluate(LOG_LEVEL_TRACE));
	printf("evaluated %02x\n", _evaluated);
	log_level_set(LOG_LEVEL_WARN);
	log_error("raised error");
	log_warn("raised warn");
	log_info("raised info");
	log_level_set(LOG_LEVEL_NONE);
	log_error("no error");
	log_level_set(LOG_LEVEL_TRACE);
	log_error("restored error");
	log_warn("restored warn");
	log_info("restored info");
	log_debug("restored debug");
	log_trace("restored trace");
	log_error("%0200d", 0);
	open("NOFILE.TXT", O_RDONLY);
	log_error("before the assert");
	dbgio_dev_default_init(DBGIO_DEV_COUNT);
	log_error("after the assert");
}
