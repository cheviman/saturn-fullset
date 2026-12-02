/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _KERNEL_DBGIO_INTERNAL_H_
#define _KERNEL_DBGIO_INTERNAL_H_

#include <sys/types.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#include "dbgio.h"

__BEGIN_DECLS

typedef void (*font_load_callback_t)(void);

typedef void (*dev_ops_init_t)(const void *params);
typedef void (*dev_ops_deinit_t)(void);
typedef void (*dev_ops_display_set_t)(bool display);
typedef void (*dev_ops_font_load_t)(void);
typedef void (*dev_ops_puts_t)(const char *buffer);
typedef void (*dev_ops_printf_t)(const char *format, va_list ap);
typedef void (*dev_ops_flush_t)(void);

typedef struct dbgio_dev_ops {
    dbgio_dev_t dev;
    const void *default_params;
    dev_ops_init_t init;
    dev_ops_deinit_t deinit;
    dev_ops_display_set_t display_set;
    dev_ops_font_load_t font_load;
    dev_ops_puts_t puts;
    dev_ops_printf_t printf;
    dev_ops_flush_t flush;
} dbgio_dev_ops_t;

extern const dbgio_dev_ops_t __dbgio_dev_ops_null;
extern const dbgio_dev_ops_t __dbgio_dev_ops_vdp1;
extern const dbgio_dev_ops_t __dbgio_dev_ops_vdp2;
extern const dbgio_dev_ops_t __dbgio_dev_ops_vdp2_async;
extern const dbgio_dev_ops_t __dbgio_dev_ops_usb_cart;
extern const dbgio_dev_ops_t __dbgio_dev_ops_mednafen_debug;
extern const dbgio_dev_ops_t __dbgio_dev_ops_sci;

extern const dbgio_font_t __dbgio_default_font;

extern void __dbgio_font_1bpp_4bpp_decompress(const dbgio_font_t *font, uint8_t *dec_cg);

/* Forgets the colour RAM the libraries' palettes took (dbgio_vdp2_cram_claim):
 * __reset calls it, with every screen off, before an assert's or an exception's
 * text takes dbgio's colours (#355) */
extern void __dbgio_vdp2_cram_claims_clear(void);

/* What vdp2/usage.h reads of dbgio (#388), [first, end) as CPU addresses: the
 * VDP2 VRAM and the colours the default parameters take while they are started
 * (false when they aren't), and what a library told dbgio_vdp2_cram_claim last */
extern bool __dbgio_vdp2_default_vram_get(uintptr_t *first, uintptr_t *end);
extern bool __dbgio_vdp2_default_cram_get(vdp2_cram_t *first, vdp2_cram_t *end);
extern void __dbgio_vdp2_cram_claim_get(dbgio_vdp2_cram_user_t user, vdp2_cram_t *first, vdp2_cram_t *end);

__END_DECLS

#endif /* !_KERNEL_DBGIO_INTERNAL_H_ */
