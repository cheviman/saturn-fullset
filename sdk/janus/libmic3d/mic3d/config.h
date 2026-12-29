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

/* Most faces of a mesh the slave works out when it is split (#871) */
#ifndef CONFIG_MIC3D_SPLIT_FACES_COUNT
/** Most faces of a mesh the slave SH-2 works out with RENDER_CPUS_SPLIT: its part is the mesh's last faces,
 * CONFIG_MIC3D_SPLIT_FACES_SHARE of them, at most this many. */
#define CONFIG_MIC3D_SPLIT_FACES_COUNT 128
#endif /* !CONFIG_MIC3D_SPLIT_FACES_COUNT */

/* The quads the slave's faces can make (#1014) */
#ifndef CONFIG_MIC3D_SPLIT_RECORDS_COUNT
/** Most commands the slave SH-2 works out for a mesh, each kept in libmic3d's memory until the master joins it, 48
 * bytes a command: one for each of its faces, CONFIG_MIC3D_SPLIT_FACES_COUNT at least, and one for each piece of a
 * face drawn in pieces or cut. The faces whose pieces don't fit are the master's. */
#define CONFIG_MIC3D_SPLIT_RECORDS_COUNT 256
#endif /* !CONFIG_MIC3D_SPLIT_RECORDS_COUNT */

/* The quads the master can work out of a posted list while the slave draws the rest (#1158) */
#ifndef CONFIG_MIC3D_POSTED_RECORDS_COUNT
/** Most commands the master works out of a render_meshes_post list at the wait, 48 bytes each: one a face of the meshes
 * it takes and a few more a mesh. Only a program that calls render_meshes_wait links them. */
#define CONFIG_MIC3D_POSTED_RECORDS_COUNT 512
#endif /* !CONFIG_MIC3D_POSTED_RECORDS_COUNT */

/* What render_occluder_add and render_portal_enter keep (#702) */
#ifndef CONFIG_MIC3D_OCCLUDERS_COUNT
/** Most occluders a frame keeps (render_occluder_add): each is tested against every mesh the frustum lets through. */
#define CONFIG_MIC3D_OCCLUDERS_COUNT 8
#endif /* !CONFIG_MIC3D_OCCLUDERS_COUNT */

#ifndef CONFIG_MIC3D_PORTALS_COUNT
/** Most portals one inside another (render_portal_enter). */
#define CONFIG_MIC3D_PORTALS_COUNT 8
#endif /* !CONFIG_MIC3D_PORTALS_COUNT */

#ifndef CONFIG_MIC3D_WINDOWS_COUNT
/** Most times a frame goes to clipping faces to a rectangle, a portal entered or gone back to (#1016): past them the
 * faces of a room are drawn whole. 12 bytes each, in a program that enters a portal (#1021). */
#define CONFIG_MIC3D_WINDOWS_COUNT 32
#endif /* !CONFIG_MIC3D_WINDOWS_COUNT */

/* The slave's share of a split mesh (#883) */
#ifndef CONFIG_MIC3D_SPLIT_POINTS_SHARE
/** The points of a mesh the slave SH-2 works out with RENDER_CPUS_SPLIT, in 256ths of them: 128 is half. */
#define CONFIG_MIC3D_SPLIT_POINTS_SHARE 128
#endif /* !CONFIG_MIC3D_SPLIT_POINTS_SHARE */

#ifndef CONFIG_MIC3D_SPLIT_FACES_SHARE
/** The faces of a mesh the slave SH-2 works out with RENDER_CPUS_SPLIT, in 256ths of them: 128 is half. */
#define CONFIG_MIC3D_SPLIT_FACES_SHARE 128
#endif /* !CONFIG_MIC3D_SPLIT_FACES_SHARE */

#endif /* !_MIC3D_CONFIG_H_ */
