/**
 *    Name:         sega_cdc_macros.h
 *    Description:  The macros of sega_cdc.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sega_cdc.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SEGA_CDC_MACROS_H_
#define _JANUS_SGL_SEGA_CDC_MACROS_H_

/** Accessor for the frame address in the end position of a CdcPly structure. */
#define CDC_PLY_EFAS(p) CDC_POS_FAD(&(p)->end)

/** Accessor for the index number in the end position of a CdcPly structure. */
#define CDC_PLY_EIDX(p) CDC_POS_IDX(&(p)->end)

/** Accessor for the end position structure in a CdcPly structure. */
#define CDC_PLY_END(p) ((p)->end)

/** Accessor for the track number in the end position of a CdcPly structure. */
#define CDC_PLY_ETNO(p) CDC_POS_TNO(&(p)->end)

/** Accessor for the position type in the end position of a CdcPly structure. */
#define CDC_PLY_ETYPE(p) CDC_POS_PTYPE(&(p)->end)

/** Accessor for the play mode field in a CdcPly structure. */
#define CDC_PLY_PMODE(p) ((p)->pmode)

/** Accessor for the frame address in the start position of a CdcPly structure. */
#define CDC_PLY_SFAD(p) CDC_POS_FAD(&(p)->start)

/** Accessor for the index number in the start position of a CdcPly structure. */
#define CDC_PLY_SIDX(p) CDC_POS_IDX(&(p)->start)

/** Accessor for the start position structure in a CdcPly structure. */
#define CDC_PLY_START(p) ((p)->start)

/** Accessor for the track number in the start position of a CdcPly structure. */
#define CDC_PLY_STNO(p) CDC_POS_TNO(&(p)->start)

/** Accessor for the position type in the start position of a CdcPly structure. */
#define CDC_PLY_STYPE(p) CDC_POS_PTYPE(&(p)->start)

/** Accessor for the frame address in a CdcPos structure. */
#define CDC_POS_FAD(p) ((p)->pbody.fad)

/** Accessor for the index number in a CdcPos structure. */
#define CDC_POS_IDX(p) ((p)->pbody.trkidx.idx)

/** Accessor for the position type field in a CdcPos structure. */
#define CDC_POS_PTYPE(p) ((p)->ptype)

/** Accessor for the track number in a CdcPos structure. */
#define CDC_POS_TNO(p) ((p)->pbody.trkidx.tno)

#endif /* _JANUS_SGL_SEGA_CDC_MACROS_H_ */
