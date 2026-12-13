/**
 *    Name:         sega_gfs_macros.h
 *    Description:  The macros of sega_gfs.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sega_gfs.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SEGA_GFS_MACROS_H_
#define _JANUS_SGL_SEGA_GFS_MACROS_H_

/** The directory name field (dir_n) of the directory entry within a GFS directory table structure. */
#define GFS_DIRTBL_DIRNAME(p) ((p)->dir.dir_n)

/** The number of directories field (ndir) of a GFS directory table structure. */
#define GFS_DIRTBL_NDIR(p) ((p)->ndir)

/** The type field (type) of a GFS directory table structure. */
#define GFS_DIRTBL_TYPE(p) ((p)->type)

/** The total size in bytes required for GFS work memory. */
#define GFS_WORK_SIZE(n) (sizeof(GfsMng) + sizeof(GfsFile) * ((n) - 1))

#endif /* _JANUS_SGL_SEGA_GFS_MACROS_H_ */