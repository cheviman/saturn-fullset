/**
 *    Name:         scrn_fields.h
 *    Description:  A scroll screen's fields written alone in the shadow from values as the manual codes them, with
 *                  no check of what the caller gives: a value's bits past a field aren't written (#613)
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Janus's setters of vdp2/scrn_funcs.h take a whole format and assert on a value outside its field. These take a
 *    field's value as ST-058-R2 codes it and write the field alone, so a face that hands its caller's values on
 *    (libsgl, #484) gets the field the VDP2 reads, and nothing stops. Where a field is, is vdp2/fields.h's.
 */

#ifndef _JANUS_VDP2_SCRN_FIELDS_H_
#define _JANUS_VDP2_SCRN_FIELDS_H_

#include <sys/cdefs.h>

#include <stdint.h>

#include <vdp2/scrn_shared.h>

__BEGIN_DECLS

/// @defgroup VDP2_SCRN_FIELDS VDP2 scroll screen fields
/// @{

/// @brief A screen's character control, its fields of CHCTLA or CHCTLB, in the shadow (#613).
/// @details control is laid out as CHCTLA's low byte holds NBG0's: the character color count in bits 6 to 4, the bit
/// map size in 3 and 2, the bit map enable in 1 and the character size in 0 (ST-058-R2 4.5, Character Control
/// Register, p. 60-63). The screen takes the low bits of each field it has (vdp2/fields.h,
/// vdp2_fields_char_control): NBG1 two bits of the color count, RBG0 one of the bit map size, NBG2 and NBG3 one of
/// the color count and the character size. The register's other bits are kept.
/// @param scroll_screen NBG0 to NBG3 or RBG0.
/// @param control The character control byte.
extern void vdp2_scrn_char_control_set(vdp2_scrn_t scroll_screen, uint32_t control);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_FIELDS_H_ */
