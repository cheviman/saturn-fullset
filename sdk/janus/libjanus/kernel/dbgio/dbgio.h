/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_DBGIO_H_
#define _JANUS_KERNEL_DBGIO_H_

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <vdp2/scrn.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

// DBGIO_DEV_VDP2 and DBGIO_DEV_VDP2_ASYNC, with their default parameters, take NBG3 for themselves, at priority
// 7. Their characters and page are in VRAM-B1's last 4000H bytes. dbgio_dev_init writes two reads into B1's
// cycle pattern, NBG3's characters in T3 and its pattern names in T7. It changes no other timing or bank, and
// checks nothing.
//
// They are for a program with no scroll screens of its own. Beside its planes (#345; pages are ST-058-R2's):
// - Started after the planes, dbgio replaces what the program had in B1's T3 and T7, a plane's read or the
//   CPU's. If NBG3 was one of the planes, it is now dbgio's, and the plane's other reads for it stay. If a
//   screen on the display reads pattern names from A1, the cycle reads them from A1 and from B1, and p. 33 and
//   Figure 3.3 allow one of those two banks.
// - Started before the planes, dbgio loses its reads, because plane_banks_set and plane_layer_set write all
//   four banks' patterns. plane_layer_set also turns NBG3 off, unless NBG3 is one of the planes.
//   plane_banks_screens_t.reserved keeps dbgio's bytes, not its reads (#179).
// - The other screens' colours or reduction can take NBG3 off the display (p. 61; Table 5.2, p. 130).
// - In hi-res and exclusive monitor modes, T4 to T7 are outside the registers' range (p. 31, Figure 3.3), so
//   the pattern names in T7 are not read.
//? What the console shows in each case. None was measured. The native emulator doesn't have p. 33's rule
//? (#342), so a frame that looks right there doesn't show that the cycle keeps it.
//
// With the program's own parameters (dbgio_vdp2_t), dbgio writes no cycle pattern, and the program sets its
// screen's reads. Before an assert or an exception shows its text, it turns every screen off and clears every
// bank's pattern, so its reads are dbgio's only (#344).
typedef enum dbgio_dev {
    DBGIO_DEV_NULL,
    DBGIO_DEV_VDP1,
    DBGIO_DEV_VDP2,
    DBGIO_DEV_VDP2_ASYNC,
    DBGIO_DEV_USB_CART,
    DBGIO_DEV_MEDNAFEN_DEBUG
} dbgio_dev_t;

#define DBGIO_DEV_COUNT 6

typedef struct dbgio_font {
    const uint8_t *cg;
    size_t cg_size;
    const uint16_t *pal;
    size_t pal_size;
    uint8_t fg_pal;
    uint8_t bg_pal;
} dbgio_font_t;

typedef struct dbgio_vdp2_charmap {
    uint16_t pnd;
} dbgio_vdp2_charmap_t;

typedef struct dbgio_vdp2 {
    const dbgio_font_t *font;
    const dbgio_vdp2_charmap_t *font_charmap;

    const vdp2_scrn_cell_format_t *cell_format;
    const vdp2_scrn_normal_map_t *normal_map;
} dbgio_vdp2_t;

extern void dbgio_init(void);

extern void dbgio_dev_init(dbgio_dev_t dev, const void *params);
extern void dbgio_dev_default_init(dbgio_dev_t dev);
extern void dbgio_dev_deinit(void);
extern dbgio_dev_t dbgio_dev_selected_get(void);

extern void dbgio_dev_font_load(void);

extern void dbgio_display_set(bool display);

extern void dbgio_puts(const char *buffer);
extern void dbgio_printf(const char *format, ...) __printflike(1, 2);
extern void dbgio_flush(void);

__END_DECLS

#endif /* !_JANUS_KERNEL_DBGIO_H_ */
