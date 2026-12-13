/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_CONFIG_H_
#define _MIC3D_CONFIG_H_

/**
 * @file
 * @brief Declares compile-time configuration constants for the mic3d library, such as maximum command table and point
 * counts per frame.
 */

/* Maximum number of command tables per frame */
#ifndef CONFIG_MIC3D_CMDT_COUNT
/** Maximum number of command tables per frame. */
#define CONFIG_MIC3D_CMDT_COUNT   2048
#endif /* !CONFIG_MIC3D_CMDT_COUNT */

/* Maximum number of points per render call */
#ifndef CONFIG_MIC3D_POINTS_COUNT
/** Maximum number of points per render call, defaulting to one quarter of the command table count. */
#define CONFIG_MIC3D_POINTS_COUNT (CONFIG_MIC3D_CMDT_COUNT / 4)
#endif /* !CONFIG_MIC3D_POINTS_COUNT */

#endif /* !_MIC3D_CONFIG_H_ */
