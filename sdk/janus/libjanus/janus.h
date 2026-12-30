/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/// @defgroup MEMORY_MAP Memory map
/// @defgroup MEMORY_MAP_MACROS Accessors
/// @ingroup MEMORY_MAP
/// @defgroup MEMORY_MAP_AREAS Offset Accessors
/// @ingroup MEMORY_MAP

#ifndef _JANUS_H_
#define _JANUS_H_

/// @file
/// @brief Umbrella header that pulls in all Janus subsystem headers (CPU, SCU, VDP, memory, kernel, CD,
/// etc.).

#include <bios.h>
#include <bup.h>
#include <save.h>
#include <save_pack.h>
#include <ip.h>

#include <cpu.h>
#include <smpc.h>

#include <scu.h>

/* CS0 */
#include <usb-cart.h>
#include <arp.h>
#include <flash.h>
#include <dram-cart.h>

/* CS2 */
#include <cd-block.h>
#include <cd-block/read.h>
#include <cd-block/store.h>
#include <saroo.h>

#include <vdp.h>
#include <scsp.h>

/* Kernel */
#include <dbgio.h>
#include <input.h>
#include <pc_link.h>
#include <watch.h>

#include <gamemath.h>

#include <mm/arena.h>
#include <mm/memb.h>
#include <mm/mm_stats.h>

#if defined(MALLOC_IMPL_TLSF)
#include <mm/tlsf.h>
#endif /* MALLOC_IMPL_TLSF */

#include <sys/init.h>
#include <sys/program.h>
#include <sys/dma-queue.h>
#include <sys/log.h>

#include <fs/cd/cdfs.h>

#endif /* !_JANUS_H_ */
