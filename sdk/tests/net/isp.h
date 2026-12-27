/**
 *    Name:         isp.h
 *    Description:  A provider for the check of libnet's PPP (#47), isp.c
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef ISP_H
#define ISP_H

#include <stdbool.h>
#include <stdint.h>

#include "end.h"

// 10.64.0.1 and 10.64.0.2: not the link's.
#define ISP_ADDRESS		0x0A400001U
#define ISP_CALLER_ADDRESS	0x0A400002U
#define ISP_USER		"player"
#define ISP_PASSWORD		"check"

// How it asks for the password.
typedef enum isp_ask {
	ISP_ASKS_NOTHING,
	ISP_ASKS_CHAP,
	ISP_ASKS_PAP
} isp_ask_t;

bool isp_open(const end_host_t *host, isp_ask_t ask);
bool isp_up(void);
// The line cut: false while lwIP still holds it, to be tried again after a turn.
bool isp_close(void);
void isp_names_answer(int fd);

// What an end that means harm sends, whole frames written by hand: with isp_open()'s session, or with no PPP of its own.
#define ISP_PROTOCOL_LCP	0xC021
#define ISP_PROTOCOL_CHAP	0xC223
#define ISP_FRAME_MAX		1500

void isp_raw_open(const end_host_t *host);
void isp_raw_turn(void);
void isp_frame_send(uint16_t protocol, const uint8_t *bytes, uint32_t size);
// How many buffers of 64 bytes lwIP's heap still has room for.
uint32_t isp_heap_left(void);

#endif /* !ISP_H */
