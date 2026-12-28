/**
 *    Name:         pack_file.h
 *    Description:  The packed file fs_load() reads (#34, fs_pack.h), made in memory: what `satpack file` writes, and what
 *                  the disc maker (#1099) makes of a file that comes from the player's, so the two are the same bytes
 *                  (#1101). A program that compiles it takes these, with tools/pack and libbcl's own files, all installed
 *                  in share/janus/pack: pack_file.c, fs_pack.h, bcl.h, bcl_lz4.c, match_copy.h, and LZ4 1.10.0's lz4.c,
 *                  lz4.h, lz4hc.c and lz4hc.h (BSD-2-Clause). MIT, as the rest of tools/.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PACK_FILE_H
#define PACK_FILE_H

#include <stddef.h>
#include <stdint.h>

/* The largest file that can be packed: 16 MiB. A Saturn disc's data tracks and the VRAM a game fills are far below
   it, and a file past it is read in pieces (fs_load() takes it whole in memory). */
#define SATPACK_INPUT_MAX ((size_t)16 * 1024 * 1024)

/* The packed file of 'size' bytes of 'data', 1 to SATPACK_INPUT_MAX: fs_pack.h's header and the stream in
   FS_PACK_FORMAT, decoded back with the SDK's decoder before it is given. NULL with *packed, which the caller frees, and
   *packed_size; or what failed, with *packed NULL. */
const char *satpack_file(const uint8_t *data, size_t size, uint8_t **packed, size_t *packed_size);

/* The CRC-8 of a packed file's stream and an overlay's file: Janus's crc_calculate (fs_pack.h). */
uint8_t satpack_crc8(const uint8_t *data, size_t size);

#endif
