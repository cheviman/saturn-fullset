/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _TGA_H_
#define _TGA_H_

/**
 * @file
 * @brief Declares the TGA image file reader, decoder functions, and associated types and error codes for loading and
 * decoding TGA images into pixel buffers.
 */

#include <sys/cdefs.h>

#include <stdint.h>
#include <stdbool.h>

__BEGIN_DECLS

/** Operation completed successfully. */
#define TGA_FILE_OK                   0
/** The file format was not recognized. */
#define TGA_FILE_UNKNOWN_FORMAT      -1
/** The file is corrupted or has invalid data. */
#define TGA_FILE_CORRUPTED           -2
/** The file format or feature is not supported by this library. */
#define TGA_FILE_NOT_SUPPORTED       -3
/** A memory error, -4. */
#define TGA_MEMORY_ERROR             -4
/** A memory alignment error occurred. */
#define TGA_MEMORY_UNALIGNMENT_ERROR -5

/** Holds the state and metadata for reading and decoding a TGA image file. */
typedef struct {
    /** Pointer to the TGA file data in memory. */
    const char *tga_file;

/** No image data present. */
#define TGA_IMAGE_TYPE_NONE            0
/** Colormapped (palette-based) image, uncompressed. */
#define TGA_IMAGE_TYPE_CMAP            1
/** True color image, uncompressed. */
#define TGA_IMAGE_TYPE_TRUE_COLOR      2
/** Grayscale image, uncompressed. */
#define TGA_IMAGE_TYPE_GRAYSCALE       3
/** Colormapped (palette-based) image, RLE compressed. */
#define TGA_IMAGE_TYPE_RLE_CMAP        9
/** True color image, RLE compressed. */
#define TGA_IMAGE_TYPE_RLE_TRUE_COLOR 10
/** Grayscale image, RLE compressed. */
#define TGA_IMAGE_TYPE_RLE_GRAYSCALE  11
    /** The type of image data in the TGA file. */
    uint8_t tga_type;

    /** Bits per pixel for the image data. */
    uint8_t tga_bpp;
    /** Width of the image in pixels. */
    uint16_t tga_width;
    /** Height of the image in pixels. */
    uint16_t tga_height;

    /** Bits per pixel for the colormap entries. */
    uint8_t tga_cmap_bpp;
    /** Number of entries in the colormap. */
    uint16_t tga_cmap_len;
    /** Total size in bytes of the colormap data. */
    uint32_t tga_cmap_bytes;

    struct {
        /** Determine the transparent pixel color (in RGB555) */
        uint32_t transparent_pixel;
        /** Enable setting MSB bit for transparent pixel color */
        bool msb;
    } tga_options; /**< What a program may set before decoding: the color read as transparent, and its MSB. */
} tga_t __aligned(4);

/**
 * Reads and parses a TGA file header, validating its contents and populating the tga structure.
 *
 * @param tga Pointer to the tga structure to populate with file information.
 * @param file Pointer to the TGA file data in memory.
 * @return TGA_FILE_OK on success, or an error code on failure.
 *
 * ### Example
 * @code{.c}
 * extern const uint8_t file_data[]; // the program's own, the TGA file's bytes
 * tga_t tga;
 * int32_t result;
 * result = tga_read(&tga, file_data);
 * @endcode
 */
int32_t tga_read(tga_t *tga, const uint8_t *file);
/**
 * Decodes a TGA image into tiled format. A colour-mapped image gives the indices of the colours as tga_cmap_decode
 * writes them: the transparent colour's and entry 0's are exchanged.
 *
 * @param tga Pointer to the tga structure containing image data.
 * @param dst Pointer to the destination buffer for the decoded image.
 * @return The result of the decoder helper, or an error code on failure.
 *
 * ### Example
 * @code{.c}
 * extern tga_t tga; // from tga_read
 * extern uint8_t dst_buffer[]; // the program's own, with room for the picture
 * int32_t result;
 * result = tga_image_decode_tiled(&tga, dst_buffer);
 * @endcode
 */
int32_t tga_image_decode_tiled(const tga_t *tga, void *dst);
/**
 * Decodes a TGA image into linear format. A colour-mapped image gives the indices of the colours as tga_cmap_decode
 * writes them: the transparent colour's and entry 0's are exchanged. With a colour map of 16 entries or less the
 * indices are two a byte, the first pixel in the high 4 bits; with an odd number of pixels the last byte's low 4 bits
 * are 0.
 *
 * @param tga Pointer to the tga structure containing image data.
 * @param dst Pointer to the destination buffer for the decoded image.
 * @return The result of the decoder helper, or an error code on failure.
 *
 * ### Example
 * @code{.c}
 * extern tga_t tga; // from tga_read
 * extern uint8_t dst_buffer[]; // the program's own, with room for the picture
 * int32_t result;
 * result = tga_image_decode(&tga, dst_buffer);
 * @endcode
 */
int32_t tga_image_decode(const tga_t *tga, void *dst);
/**
 * Decodes the colormap from a TGA file, converting entries to RGB555 format and handling transparency: the entry of the
 * transparent colour, the last one if several are, is exchanged with entry 0, the one the VDPs leave transparent.
 *
 * @param tga Pointer to the tga structure containing colormap data.
 * @param dst Pointer to the destination buffer for the decoded colormap entries.
 * @return The number of colormap entries decoded, or an error code on failure.
 *
 * ### Example
 * @code{.c}
 * extern tga_t tga; // from tga_read
 * uint16_t cmap_buffer[256];
 * int32_t result;
 * result = tga_cmap_decode(&tga, cmap_buffer);
 * @endcode
 */
int32_t tga_cmap_decode(const tga_t *tga, uint16_t *dst);
/**
 * Converts a TGA error code to a human-readable string.
 *
 * @param error The error code to convert.
 * @return A pointer to a static string describing the error.
 *
 * ### Example
 * @code{.c}
 * int32_t result = TGA_FILE_CORRUPTED; // what tga_read returned
 * const char *msg = tga_error_stringify(result);
 * @endcode
 */
const char *tga_error_stringify(int error);

__END_DECLS

#endif /* !_TGA_H_ */
