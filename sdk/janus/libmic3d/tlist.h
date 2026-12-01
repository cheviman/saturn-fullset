/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_TLIST_H_
#define _MIC3D_TLIST_H_

#include "mic3d/types.h"

#include "state.h"

typedef struct tlist {
    const texture_t *textures;
    uint16_t texture_count;
    const texture_pieces_t *pieces;
    uint16_t pieces_count;
} tlist_t;

/* The pieces of the texture in texture_slot, NULL when it has none (#147) */
static inline const texture_pieces_t * __always_inline
__tlist_pieces_get(texture_slot_t texture_slot)
{
    const tlist_t * const tlist = __state.tlist;

    if (texture_slot >= tlist->pieces_count) {
        return NULL;
    }

    const texture_pieces_t * const pieces = &tlist->pieces[texture_slot];

    return (((pieces->columns == 0) || (pieces->rows == 0)) ? NULL : pieces);
}

#ifdef DEBUG
void __tlist_pieces_columns_overrun(uint32_t columns) __noreturn;
#endif /* DEBUG */

/* A row of pieces is TEXTURE_PIECES_COLUMNS_MAX of them at most, which is
 * what render.c's stack holds: one more stops here, whether the program filled
 * texture_pieces_t by hand or tlist_pieces_make did (#375). An assert's, so
 * only under DEBUG, which libmic3d keeps in Release (#103) */
static inline void __always_inline
__tlist_pieces_columns_check(uint32_t columns __unused)
{
#ifdef DEBUG
    if (columns > TEXTURE_PIECES_COLUMNS_MAX) {
        __tlist_pieces_columns_overrun(columns);
    }
#endif /* DEBUG */
}

void __tlist_init(void);

#endif /* _MIC3D_TLIST_H_ */
