# libtga

A reader of TGA images held in memory: it checks a file's header and turns its pixels into the Saturn's 15-bit
colour (RGB555 with bit 15 as the opaque bit) for a VDP2 bitmap or a VDP1 sprite, or a colour-mapped image into
palette indices and a palette. The file can be an array in the program (the sample's) or bytes read from the disc into
a buffer first. A picture known when the program is built is better converted by the build, with no decoding on the
Saturn (`saturn_add_asset`, in [a project of your own](../../README.md#installing-and-a-project-of-your-own)); libtga
is for images that come as TGA files at run time.

A program takes it with `LIBRARIES tga` in `saturn_add_disc`, or `janus add tga`, and `#include <tga.h>`.

## The example

[`sdk/samples/tga`](../../samples/tga/main.c): a 32x32 run-length-encoded true-colour TGA in the program, decoded into
RGB555 and shown as a bitmap on NBG0 through liblayer2d, four squares of colour on a grey back screen.

```c
#include <janus.h>
#include <tga.h>

extern const uint8_t tga_image[]; // the file, in the program

static uint16_t __aligned(4) _decoded[32 * 32];

bool
image_decode(void)
{
	// tga_read fills in the rest. Black is the colour read as transparent.
	tga_t tga = {
		.tga_options = {
			.transparent_pixel = 0,
			.msb = false
		}
	};

	if (tga_read(&tga, tga_image) != TGA_FILE_OK) {
		return false; // not a TGA libtga reads: tga_error_stringify says why
	}

	// It returns the number of pixels written, or an error (a negative TGA_ code).
	return tga_image_decode(&tga, _decoded) == 32 * 32;
}
```

`tga_read` reads the header and fills the `tga_t` (type, size, bits per pixel, palette); nothing is decoded yet, and
the width and height it found say how big the buffer for the pixels must be. `tga_image_decode` writes them, a
16-bit word a pixel for a true-colour image.

The check:

```
py sdk/tests/framecheck.py build/sdk/samples/tga/tga.cue sdk/samples/tga/expected.json
```

## What it reads

- **True colour**, plain (type 2) or run-length encoded (type 10), 16, 24 or 32 bits a pixel: `tga_image_decode`
  writes RGB555 words with bit 15 set; a pixel of the colour `tga_options.transparent_pixel` names is written as 0
  instead (transparent), or 8000H if `tga_options.msb` is set. The buffer is aligned to 2 bytes at least: the
  run-length path stops with `TGA_MEMORY_UNALIGNMENT_ERROR` otherwise.
- **Colour-mapped**, plain (type 1), with a palette of 15, 16, 24 or 32 bits an entry: `tga_image_decode` writes the
  indices, a byte a pixel, or two pixels a byte when the palette is small (`tga_cmap_len` up to 16; with an odd number
  of pixels the last byte's low 4 bits are 0), and
  `tga_image_decode_tiled` writes them in 8x8 cells, for a VDP2 cell plane. `tga_cmap_decode` writes the palette in
  RGB555 with bit 15 set and exchanges the transparent colour's entry with entry 0, the one the VDPs leave
  transparent; the image decoders exchange the same two indices, so each pixel keeps its colour. Give `tga_t` the
  same `tga_options` for both.
- **Not read:** grey-scale images (types 3 and 11) and run-length-encoded colour-mapped ones (type 9), which give
  `TGA_FILE_NOT_SUPPORTED`; an image whose origin isn't the top-left corner (bit 5 of the descriptor set, bit 4
  clear), which gives the same; and one wider than 512 or taller than 482 pixels, `TGA_FILE_CORRUPTED`.

The functions, one by one: the reference, [`tga.h`](tga.h).
