/**
 *    Name:         janus_vdp_sync.h
 *    Description:  What perf_meter.c calls of libmeter's copy of vdp_sync.c (#29, janus_vdp_sync.c). Not installed.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     29-12-2026 (0.2.0: what vdp1_time.c asks of vdp_sync.c is in vdp_sync.c, #1178)
 *    Author:       Sebastian Toyos
 */

#ifndef _METER_JANUS_VDP_SYNC_H_
#define _METER_JANUS_VDP_SYNC_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp1/cmdt.h>

__BEGIN_DECLS

// Janus's calls (vdp.h has what each does).
void __janus_vdp1_sync_wait(void);
bool __janus_vdp1_sync_draw_wait(uint16_t count);
void __janus_vdp1_sync_put_wait(void);
void __janus_vdp1_sync_render(void);
void __janus_vdp1_sync_interval_set(int8_t interval);
void __janus_vdp1_sync_force_put(void);
void __janus_vdp1_sync_cmdt_put(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index);
void __janus_vdp1_sync_cmdt_unread_put(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index);
void __janus_vdp1_sync_cmdt_list_put(const vdp1_cmdt_list_t *cmdt_list, uint16_t index);
void __janus_vdp1_sync_cmdt_orderlist_put(const vdp1_cmdt_orderlist_t *cmdt_orderlist);
void __janus_vdp1_sync_cmdt_stride_put(const void *buffer, uint16_t count, uint16_t cmdt_index, uint16_t index);
void __janus_vdp2_sync_wait(void);

__END_DECLS

#endif /* !_METER_JANUS_VDP_SYNC_H_ */
