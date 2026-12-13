/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_WHICH_H_
#define _JANUS_CPU_WHICH_H_

/// @file
/// @brief Declares the cpu_which_t enum that identifies the master or slave CPU.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @defgroup CPU_DUAL CPU Dual

/// @addtogroup CPU_DUAL
/// @{

/// ID for which CPU.
typedef enum cpu_which {
        /// ID for master CPU
        CPU_MASTER,
        /// ID for slave CPU.
        CPU_SLAVE
} cpu_which_t;

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_WHICH_H_ */
