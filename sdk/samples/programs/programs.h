/**
 *    Name:         programs.h
 *    Description:  What the sample's two programs share (#1138): the message one leaves the other, and what both do while they
 *                  run, so that the change stops something: the slave at work and a note that doesn't end
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PROGRAMS_H
#define PROGRAMS_H

#include <janus.h>

/// The programs' files, as CMakeLists.txt names them.
#define PROGRAMS_MENU	"MENU.PRG"
#define PROGRAMS_LEVEL	"LEVEL.PRG"

/// @brief The message: what a game would say of the player.
typedef struct programs_hand {
	/// The levels played.
	uint32_t round;
	uint32_t score;
} programs_hand_t;

/// @brief Says on stdout how this program finds its memory and the machine, and puts the slave and the sound driver to work.
/// @param who The program, as its lines begin.
void programs_start(const char *who);

/// @brief The screen in one colour with a line of text.
/// @param back The back screen's colour.
/// @param text The line.
void programs_screen(rgb1555_t back, const char *text);

/// @brief Waits.
/// @param fields How many fields.
void programs_wait(uint32_t fields);

/// @brief Starts the other program.
/// @param who The one that runs, as its lines begin.
/// @param name The other's file.
/// @param hand What it is told.
/// @param picture_kept Whether this one's picture stays until the other draws.
void programs_go(const char *who, const char *name, const programs_hand_t *hand, bool picture_kept);

#endif /* !PROGRAMS_H */
