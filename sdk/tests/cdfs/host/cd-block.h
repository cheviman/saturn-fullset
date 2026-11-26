/**
 *    Name:         cd-block.h
 *    Description:  Stands in for Janus's cd-block.h in cdfs_test: what cdfs.c and cdfs.h use of it,
 *                  CDFS_SECTOR_SIZE (its own) and fad_t, FAD2LBA and LBA2FAD (from cd-block/cmd.h, which
 *                  it includes), with their values, without the SH-2's headers (cpu/dmac.h) and the CD
 *                  block's commands. sector_t and sector_buffer_t are cdfs.h's own.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CDFS_TEST_CD_BLOCK_H
#define CDFS_TEST_CD_BLOCK_H

#include <stdint.h>

#define CDFS_SECTOR_SIZE (2048U)

// cd-block/cmd.h's: a sector's FAD is its LBA plus the 150 sectors (2 s) before the first track's data.
typedef uint32_t fad_t;

#define FAD2LBA(fad)	((fad) - 150)
#define LBA2FAD(lba)	((lba) + 150)

#endif
