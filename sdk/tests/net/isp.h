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

bool isp_open(const end_host_t *host);
bool isp_up(void);
// The line cut: false while lwIP still holds it, to be tried again after a turn.
bool isp_close(void);
void isp_names_answer(int fd);

#endif /* !ISP_H */
