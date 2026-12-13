/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_SIZES_H_
#define _MIC3D_SIZES_H_

/**
 * @file
 * @brief Declares byte-size constants for MIC3D library structures used in 3D rendering operations.
 */

/** Byte size of the sort singles data, 2 bytes. */
#define STRUCT_MIC3D_SORT_SINGLES_BYTE_SIZE    2
/** Byte size of the cmdts data, 32 bytes. */
#define STRUCT_MIC3D_CMDTS_BYTE_SIZE           32
/** Byte size of the depth values data, 4 bytes. */
#define STRUCT_MIC3D_DEPTH_VALUES_BYTE_SIZE    4
/** Byte size of the Z values data, 2 bytes. */
#define STRUCT_MIC3D_Z_VALUES_BYTE_SIZE        2
/** Byte size of the screen points data, 4 bytes. */
#define STRUCT_MIC3D_SCREEN_POINTS_BYTE_SIZE   4
/** Byte size of the render matrices data, 48 bytes. */
#define STRUCT_MIC3D_RENDER_MATRICES_BYTE_SIZE 48
/** Byte size of the light matrices data, 36 bytes. */
#define STRUCT_MIC3D_LIGHT_MATRICES_BYTE_SIZE  36
/** Byte size of the colors data, 2 bytes. */
#define STRUCT_MIC3D_COLORS_BYTE_SIZE          2
/** Byte size of the work data, 80 bytes. */
#define STRUCT_MIC3D_WORK_BYTE_SIZE            80

#endif /* !_MIC3D_SIZES_H_ */
