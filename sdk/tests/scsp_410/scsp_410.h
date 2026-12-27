/**
 *    Name:         scsp_410.h
 *    Description:  The $410 disc (cheviman/saturn-chevoz#202): the mailbox in sound RAM between the SH-2 and the
 *                  68000.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCSP_410_H
#define SCSP_410_H

#define S4_MAILBOX		0x70000
// The mailbox's words. The SH-2 writes the register, the value and then the command's number, which is new each time;
// the 68000 answers with that number.
#define S4_M_ALIVE		0
#define S4_M_COMMAND		1
#define S4_M_OPERATION		2
#define S4_M_REG		3
#define S4_M_VALUE		4
#define S4_M_ANSWER		5
#define S4_M_RESULT		6
#define S4_ALIVE		0x4100
#define S4_WRITE		1
#define S4_READ			2

#endif /* !SCSP_410_H */
