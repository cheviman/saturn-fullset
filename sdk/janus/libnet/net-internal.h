/**
 *    Name:         net-internal.h
 *    Description:  What libnet's files share (#47)
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LIBNET_NET_INTERNAL_H_
#define _LIBNET_NET_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include "net.h"

// Milliseconds from any start, wrapping at 32 bits. time.c's on the Saturn, the check's own on the PC.
uint32_t __net_ms_get(void);
// The same clock's own count, for the random numbers: two machines switched on together differ in it before they do in the
// milliseconds.
uint32_t __net_ticks_get(void);

// Starts lwIP the first time. Every entry of the library calls it.
void __net_start(void);
// One pass of a call that waits: the network's turn and the program's.
void __net_wait(void);

uint32_t __net_random(void);
void __net_random_mix(uint32_t value);

// The transports' turns, in net_poll(). NULL while theirs isn't open, so a program links only the ones it opens.
extern void (*__net_link_turn)(void);
extern void (*__net_modem_turn)(void);
extern void (*__net_ppp_turn)(void);

// The other end's address, in network order, 0 while the link isn't up; NULL as above.
extern uint32_t (*__net_link_peer_get)(void);

#endif /* !_LIBNET_NET_INTERNAL_H_ */
