/**
 *    Name:         isp_line.h
 *    Description:  The phone line of the PC's provider (isp_server.c): a TCP connection, chevoz's --modem-line's far end
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef ISP_LINE_H
#define ISP_LINE_H

#include <stdbool.h>
#include <stdint.h>

// Listens on 127.0.0.1, on a port the system gives. The port, or 0.
uint16_t isp_line_listen(void);
// Waits for the call, up to the time given.
bool isp_line_accept(uint32_t limit_ms);
// What came, without waiting.
uint32_t isp_line_read(void *work, uint8_t *bytes, uint32_t size);
uint32_t isp_line_write(void *work, const uint8_t *bytes, uint32_t size);
// The caller has gone.
bool isp_line_gone(void);
void isp_line_close(void);
uint32_t isp_line_ms(void);
void isp_line_sleep(void);

#endif /* !ISP_LINE_H */
