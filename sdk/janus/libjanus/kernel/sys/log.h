/**
 *    Name:         log.h
 *    Description:  Log lines with a level, sent through the SCI (#26): the ones below the build's threshold are
 *                  not in the program
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    log_warn("%d enemies left out", count);   sends   "warn: 3 enemies left out\n"
 *
 *    An assert stops the program on what it or the hardware won't take; a log line says something and the program
 *    goes on.
 *
 *    The threshold. A program's is set when it is built: saturn_add_disc(... LOG_LEVEL <level>) or
 *    saturn_add_program's, `debug` in a Debug build and `warn` in any other if it isn't given. A call below it
 *    compiles to nothing: no text and no call in the program, and its arguments aren't evaluated, so nothing
 *    the program needs may happen in them (`log_debug("%d", count++)`). libjanus's lines, and those of the
 *    libraries of its tree, have the threshold Janus was built with (LIBJANUS_LOG_LEVEL). While the program
 *    runs, log_level_set can only leave more lines out: it can't bring back the ones that aren't in it.
 *
 *    Where a line goes. Into the FIFO of the CPU that logs it, which that CPU's SCI sends on its own: a call takes
 *    the time to format the line and copy it, never the time to send it. The FIFO holds 1024 characters, a little
 *    more than a second of line at 9600 bit/s. A line that doesn't fit is discarded whole, and while the FIFO can't
 *    take the next error line and a new one, so is every newer line. Then one line goes out before any newer one:
 *    "error: log overflow, lines lost: <how many>". Lines go out in the order they were logged. printf's text and
 *    the log's go out in the order they were written too: a character of stdout waits for the lines before it. A
 *    line logged by an interrupt while the program is inside a printf goes out whole, in the middle of the printf's
 *    text.
 *
 *    From anywhere: the master, the slave, an interrupt. Each CPU's lines go out through its own SCI. The slave
 *    in its ICI mode (cpu_dual_comm_mode_set) runs its entry at interrupt level 15, so its lines go out once the
 *    entry returns. A program that uses the SCI's TXI interrupt itself (cpu_sci_config_set) can't log on that CPU,
 *    and one that clears TE silences its log, as it does its stdout.
 */

#ifndef _JANUS_KERNEL_SYS_LOG_H_
#define _JANUS_KERNEL_SYS_LOG_H_

/// @file
/// @brief Log lines with a level, sent through the SCI; lines below the build's threshold are not in
/// the program.

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup LOG Log

/// @addtogroup LOG
/// @{

/// @brief No line at all: only for @ref log_level_set.
#define LOG_LEVEL_NONE  0
/// @brief Something failed.
#define LOG_LEVEL_ERROR 1
/// @brief Something is wrong, and the program goes on as it should.
#define LOG_LEVEL_WARN  2
/// @brief What the program is doing.
#define LOG_LEVEL_INFO  3
/// @brief What helps to find a fault.
#define LOG_LEVEL_DEBUG 4
/// @brief Every step.
#define LOG_LEVEL_TRACE 5

/// @brief The longest line sent, its level and its newline included. A longer
/// one is cut, and ends in "...".
#define LOG_LINE_SIZE   160

/* The build gives JANUS_LOG_LEVEL (saturn.cmake, libjanus.cmake, env.mk). A
 * program made another way gets saturn.cmake's defaults, as near as DEBUG can
 * tell its Debug build */
#if !defined(JANUS_LOG_LEVEL)
#if defined(DEBUG)
#define JANUS_LOG_LEVEL LOG_LEVEL_DEBUG
#else
/// @brief The build threshold when `DEBUG` is not defined: `LOG_LEVEL_WARN`.
#define JANUS_LOG_LEVEL LOG_LEVEL_WARN
#endif /* DEBUG */
#endif /* !JANUS_LOG_LEVEL */

/// @brief Log a line: printf's format and arguments, with no newline at the
/// end. The arguments of a line below the build's threshold aren't evaluated.
#define log_error(...) __log_line(LOG_LEVEL_ERROR, __VA_ARGS__)
/// @copydoc log_error
#define log_warn(...)  __log_line(LOG_LEVEL_WARN, __VA_ARGS__)
/// @copydoc log_error
#define log_info(...)  __log_line(LOG_LEVEL_INFO, __VA_ARGS__)
/// @copydoc log_error
#define log_debug(...) __log_line(LOG_LEVEL_DEBUG, __VA_ARGS__)
/// @copydoc log_error
#define log_trace(...) __log_line(LOG_LEVEL_TRACE, __VA_ARGS__)

/* The condition is a constant, so the compiler drops the call and its text at
 * any -O, and still checks them: an #if would hide a call that no longer
 * compiles until somebody lowers the threshold */
#define __log_line(level, ...)                                                 \
    do {                                                                       \
        if ((level) <= (JANUS_LOG_LEVEL)) {                                    \
            __log_printf((level), __VA_ARGS__);                                \
        }                                                                      \
    } while (0)

/// @brief Leave out more lines than the build does, on both CPUs, libjanus's
/// included.
///
/// @param level The least important level sent, or @ref LOG_LEVEL_NONE for no
/// line. At the start it is @ref LOG_LEVEL_TRACE, every line in the program.
///
/// ### Example
/// @code{.c}
/// int count = 3;
/// log_level_set(LOG_LEVEL_WARN);
/// log_info("enemies left: %d", count);
/// @endcode
extern void log_level_set(int level);

/// @brief What @ref log_level_set set last.
/// @return The level last set by @ref log_level_set, or `LOG_LEVEL_TRACE` at the start.
///
/// ### Example
/// @code{.c}
/// int level = log_level_get();
/// if (level > LOG_LEVEL_DEBUG)
/// 	log_level_set(LOG_LEVEL_DEBUG);
/// @endcode
extern int log_level_get(void);

/// @brief What each line is also given to, after the SCI: it is never sent
/// there instead.
///
/// @details For the screen, `log_output_set(dbgio_puts)` with dbgio on one of
/// its screen devices, and a `dbgio_flush` each frame as usual. The function
/// runs where the line is logged, an interrupt or the slave included, and
/// dbgio's screens can't be used from there: log only from the program itself
/// while its lines go to one. A line the SCI's FIFO discarded is given to
/// the function all the same.
///
/// @param output Takes the line with its level and newline, or `NULL` for none.
///
/// ### Example
/// @code{.c}
/// log_output_set(dbgio_puts); // the log's lines to dbgio's screen
/// log_info("level %d", 1);
/// dbgio_flush(); // once a frame
/// @endcode
extern void log_output_set(void (*output)(const char *line));

extern void __log_printf(int level, const char *format, ...) __printflike(2, 3);

/// @}

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_LOG_H_ */
