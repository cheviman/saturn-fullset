/**
 *    Name:         program.h
 *    Description:  A program that starts another one of its disc in its own place, and leaves it a message (#1138)
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_SYS_PROGRAM_H_
#define _JANUS_KERNEL_SYS_PROGRAM_H_

/// @file
/// @brief A program that starts another one of its disc in its own place, and leaves it a message.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

__BEGIN_DECLS

/// @defgroup PROGRAM Several programs on a disc

/// @addtogroup PROGRAM
/// @{

// A game whose menus and levels don't fit in high work RAM together can be two programs, each with all of it: the menus
// start the level, and the level starts the menus again. An overlay (mm/overlay.h) changes a part of a program and
// keeps the rest; this changes all of it.
//
// The build: saturn_add_program() for each program that isn't the disc's own, and saturn_add_disc(... PROGRAMS LEVEL
// level MENUS menus), which puts them in the disc's root as LEVEL.PRG and MENUS.PRG (saturn.cmake). The disc's own
// program is named there too when another one is to start it again: the BIOS reads A.BIN, program_exec() a .PRG.
//
// Three things a program leaves the next one: the message, which program_message_get() reads; the VDP2's picture, with
// picture_kept; and whatever is in memory the new program doesn't use, whose place the two agree on. Everything else starts
// again: the new program goes through its start as at power on, its variables with their initial values.

/// @brief The most bytes of a message.
#define PROGRAM_MESSAGE_SIZE_MAX	256

/// @brief The bytes of program_exec()'s buffer beside the file's own: the message and the last code of the old program.
#define PROGRAM_BUFFER_EXTRA		512

/// @brief program_exec()'s: the file has no program's header, or one of another version, or it isn't whole.
#define PROGRAM_ERROR_HEADER		(-0x320)
/// @brief program_exec()'s: the file read doesn't match its own CRC: it was damaged on the disc or on the way.
#define PROGRAM_ERROR_CRC		(-0x321)
/// @brief program_exec()'s: the file and @ref PROGRAM_BUFFER_EXTRA bytes more don't fit in the buffer.
#define PROGRAM_ERROR_SIZE		(-0x322)
/// @brief program_exec()'s: the new program goes over the buffer.
#define PROGRAM_ERROR_BUFFER		(-0x323)
/// @brief program_exec()'s: there is a message, or a picture to keep, and the new program never asks for its message,
/// or takes a shorter one.
#define PROGRAM_ERROR_MESSAGE		(-0x324)

/// @brief What program_exec() starts, and how.
typedef struct program_exec {
	/// The file's path on the disc: "LEVEL.PRG".
	const char *name;
	/// Where the file is read, 4 bytes aligned: memory the new program doesn't go over, and nothing the running one still
	/// needs if the call fails. Low work RAM is the usual place, or a RAM cartridge.
	void *buffer;
	/// Its bytes: the file's size, which the build says, and @ref PROGRAM_BUFFER_EXTRA more at least.
	size_t buffer_size;
	/// What the new program is told, NULL for nothing; any place, the buffer too.
	const void *message;
	/// Its bytes, @ref PROGRAM_MESSAGE_SIZE_MAX at most.
	size_t message_size;
	/// The VDP2's screens stay as they are through the change and the new program's start, until it draws its own. The
	/// sprites go: the VDP1 stops.
	bool picture_kept;
} program_exec_t;

/// @brief Reads another program from the disc and starts it in the place of this one.
/// @chip CD block; then the SMPC (SSHOFF, SNDOFF), the SCU, the VDP1, the SCSP and the SH-2's on-chip modules, all stopped
/// @details The program goes on standing still while the file is read, with its interrupts and its picture; a sound the
/// SCSP plays by itself goes on, and one that streams from the disc keeps going as with any other read. Once the file is
/// in the buffer and is right, what this program started is stopped, the slave, the sound CPU and the DMAs among it, the
/// new one is put in its place and entered as the BIOS enters a disc's. Its .bss and the zeros its file leaves out are
/// cleared.
///
/// With @c picture_kept the new program's start leaves the VDP2's registers and both VDPs' memories alone, where it
/// clears them otherwise. Its first vdp2_sync() writes every register, so it sets its screens before that, and clears what
/// it uses of the VRAM, which still has the picture. Calls that write a register at once (vdp2_cram_mode_set(),
/// vdp2_vram_control_set()) change what is on screen there.
///
/// @param exec What to start, and how. It isn't kept.
/// @return Only when it fails, with this program going on as it was and the buffer written over: a PROGRAM_ERROR value,
/// what cdfs_path_find() gives (-ENOENT when there is no such file) or a CD block error, all below 0.
///
/// ### Example
/// @code{.c}
/// typedef struct { int32_t level; int32_t score; } hand_t;
///
/// const hand_t hand = { .level = 3 };
/// const program_exec_t level = {
/// 	.name = "LEVEL.PRG",
/// 	.buffer = (void *)LWRAM(0), .buffer_size = LWRAM_SIZE,
/// 	.message = &hand, .message_size = sizeof(hand),
/// 	.picture_kept = true // the menu's "LOADING"
/// };
/// const int error = program_exec(&level); // here only if it couldn't
/// @endcode
extern int program_exec(const program_exec_t *exec);

/// @brief What the program that started this one with program_exec() left it.
/// @details It is the new program's from its start on, constructors included, for as long as it runs. The disc's first
/// program finds none when the console is turned on, so no program has to tell a message from what memory had.
/// @param size[out] Its bytes, 0 with none; NULL if it isn't wanted.
/// @return The message, 4 bytes aligned, or NULL with none.
///
/// ### Example
/// @code{.c}
/// typedef struct { int32_t level; int32_t score; } hand_t;
///
/// const hand_t *hand = program_message_get(NULL);
/// int32_t score = (hand != NULL) ? hand->score : 0;
/// @endcode
extern const void *program_message_get(size_t *size);

/// @brief Whether this program was started with the picture of the one before kept (program_exec_t's @c picture_kept).
/// @return true if the VDP2 has shown it since the start.
///
/// ### Example
/// @code{.c}
/// if (!program_picture_kept()) {
/// 	// ... this program's own loading screen
/// }
/// @endcode
extern bool program_picture_kept(void);

/// @}

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_PROGRAM_H_ */
