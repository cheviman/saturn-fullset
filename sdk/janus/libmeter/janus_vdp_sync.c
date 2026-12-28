/**
 *    Name:         janus_vdp_sync.c
 *    Description:  Janus's vdp_sync.c as it is, with the calls the performance meter times renamed (#29): perf_meter.c
 *                  defines them under their own names around these. What the meter reads of its state is at the end.
 *    Version:      0.1.2
 *    Created:      30-11-2026
 *    Modified:     28-12-2026 (0.1.2: vdp1_sync_cmdt_unread_put, #1106)
 *    Author:       Sebastian Toyos
 *
 *    A program with libmeter takes this copy and not libjanus's, as -lmeter comes before -ljanus: every symbol
 *    libjanus's vdp_sync.o defines is in this library, so ld never needs that one. A program without libmeter
 *    doesn't change. Nothing is written twice: it is the same file.
 *
 *    ld's --wrap was tried first and wraps nothing here. With LTO, GCC ties the calls to Janus's functions before ld
 *    sees them: the program linked, and the meter saw no waits and no drawings (perf_meter.py, GCC 14.3, ld 2.44).
 *    Linking without LTO would make --wrap work, and measure another program.
 */

#define vdp1_sync_wait			__janus_vdp1_sync_wait
#define vdp1_sync_draw_wait		__janus_vdp1_sync_draw_wait
#define vdp1_sync_put_wait		__janus_vdp1_sync_put_wait
#define vdp1_sync_render		__janus_vdp1_sync_render
#define vdp1_sync_interval_set		__janus_vdp1_sync_interval_set
#define vdp1_sync_force_put		__janus_vdp1_sync_force_put
#define vdp1_sync_cmdt_put		__janus_vdp1_sync_cmdt_put
#define vdp1_sync_cmdt_unread_put	__janus_vdp1_sync_cmdt_unread_put
#define vdp1_sync_cmdt_list_put		__janus_vdp1_sync_cmdt_list_put
#define vdp1_sync_cmdt_orderlist_put	__janus_vdp1_sync_cmdt_orderlist_put
#define vdp1_sync_cmdt_stride_put	__janus_vdp1_sync_cmdt_stride_put
#define vdp2_sync_wait			__janus_vdp2_sync_wait

// By name and not as "../libjanus/scu/bus/b/vdp/vdp_sync.c": libjanus's scu/bus/b/vdp is on this library's include
// path, so __FILE__ in its asserts is the -I folder's, which -fmacro-prefix-map turns into libjanus/scu/bus/b/vdp/
// vdp_sync.c on every platform. Through "../", Linux's GCC kept "libmeter/../libjanus/..." (12 bytes more) where
// Windows's gave the short one, and the five game2d_meter_* discs differed (round 3's joint run, 01-12-2026).
#include "vdp_sync.c"

#include "janus_vdp_sync.h"

bool
__janus_vdp1_list_ready(void)
{
	return (_state.vdp1.interval_mode != VDP1_INTERVAL_MODE_AUTO) &&
	    ((_state.vdp1.flags & (VDP1_FLAG_REQUEST_XFER_LIST | VDP1_FLAG_REQUEST_COMMIT_LIST)) ==
	    VDP1_FLAG_REQUEST_XFER_LIST);
}

bool
__janus_vdp1_list_started(void)
{
	return (_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST;
}

bool
__janus_vdp1_sprite_end_calls(scu_ic_ihr_t handler)
{
	return _vdp1_sprite_end_claimed && (_vdp1_sprite_end_previous == handler) &&
	    (scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END) == _vdp1_sprite_end_handler);
}
