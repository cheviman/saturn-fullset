/**
 *    Name:         smpc_smem.c
 *    Description:  SMEM as Janus's last INTBACK read it, and the console's language in it (smpc/smem.h, #38).
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#include <smpc/smem.h>

#include "smpc-internal.h"

/* __smpc_smem and __smpc_smem_read live in smpc_peripheral.c, which fills them, as __smpc_time does. */

const uint8_t *
smpc_smem_get(void)
{
        return __smpc_smem_read ? __smpc_smem : NULL;
}

smpc_smem_language_t
smpc_smem_language_get(void)
{
        if (!__smpc_smem_read) {
                return SMPC_SMEM_LANGUAGE_ENGLISH;
        }

        const uint8_t language = __smpc_smem[SMPC_SMEM_LANGUAGE_BYTE] & SMPC_SMEM_LANGUAGE_MASK;

        return (language < SMPC_SMEM_LANGUAGE_COUNT) ? (smpc_smem_language_t)language : SMPC_SMEM_LANGUAGE_ENGLISH;
}
