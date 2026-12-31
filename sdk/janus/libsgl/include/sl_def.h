/**
 *    Name:         sl_def.h
 *    Description:  SGL's header of this name, the 327 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

/**
 * @file
 * @brief SGL's header of this name, the 327 names of it interface.json gives.
 */

#ifndef _JANUS_SGL_SL_DEF_H_
#define _JANUS_SGL_SL_DEF_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
/** The value 0x400 (1024), a constant of sl_def.h; libsgl's code doesn't use it. */
#define CC_EXT 0x400
/** The value 1, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CC_PR_CN 1
/** The value 2, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CC_PR_cn 2
/** The value 0, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CC_pr_CN 0
/** The value 0, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CHAR_SIZE_1x1 0
/** The value 1, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CHAR_SIZE_2x2 1
/** The value 24, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL128Bnk 24
/** The value 0, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL16Bnk 0
/**
 * The value 8, a constant of sl_def.h (CMDPMOD's colour mode 1, a look-up table of 16 colours, ST-013-R3, CMDPMOD);
 * libsgl's code doesn't use it.
 */
#define CL16Look 8
/** The value 32, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL256Bnk 32
/** The value 40, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL32KRGB 40
/** The value 16, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL64Bnk 16
/**
 * The value 4: a colour calculation constant of sl_def.h, the Gouraud mode. polygon.c sets it in CMDPMOD's colour
 * calculation bits, and a static_assert checks it equals MODEL_PMOD_GOURAUD.
 */
#define CL_Gouraud 4
/** The value 2, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL_Half 2
/**
 * The value 0, a constant of sl_def.h. polygon.c's comment records that it was measured with UseDepth: the quad's
 * CMDPMOD 0028 became 002C, and model_draw ORs the bit in.
 */
#define CL_Replace 0
/** The value 1, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL_Shadow 1
/** The value 3, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CL_Trans 3
/** The value 0, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CN_10BIT 0
/** The value 0x4000 (16384), a constant of sl_def.h; libsgl's code doesn't use it. */
#define CN_12BIT 0x4000
/** The value 0, a constant of sl_def.h; libsgl's code doesn't use it. */
#define COL_TYPE_16 0
/** The value 16, a constant of sl_def.h; libsgl's code doesn't use it. */
#define COL_TYPE_256 16
/** The value 1, a constant of sl_def.h; libsgl's code doesn't use it. */
#define CRM16_2048 1
/**
 * The value 0: a constant of sl_def.h. math.c's comment names it as meaning the current matrix, the unit matrix case.
 */
#define CURRENT 0
/**
 * The value 1: a plane constant of sl_def.h, the double-plane flag. polygon.c sets it in a face's ATTR flag, where only
 * bit 0 counts (bits 1 to 7 changed nothing over 1024 faces), so Dual_Plane is that bit.
 */
#define Dual_Plane 1
/** The value 128: a constant of sl_def.h; libsgl's code doesn't use it. */
#define ECdis 128
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define ECenb 0
/** The value 6, a constant of sl_def.h; libsgl's code doesn't use it. */
#define FUNC_Line 6
/** The value 5, a constant of sl_def.h; libsgl's code doesn't use it. */
#define FUNC_PolyLine 5
/** The value 4, a constant of sl_def.h; libsgl's code doesn't use it. */
#define FUNC_Polygon 4
/** The value 2, a constant of sl_def.h; libsgl's code doesn't use it. */
#define FUNC_Texture 2
/** The value 8, a constant of sl_def.h; libsgl's code doesn't use it. */
#define FUNC_UserClip 8
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define HSSoff 0
/** The value 4096 (0x1000): a constant of sl_def.h; libsgl's code doesn't use it. */
#define HSSon 0x1000
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define K_2WORD 0
/**
 * The value 32 (0x20): a bit flag in sl_def.h; scroll.c:1083 says it is not one of KTCTL's bits and is what makes SGL
 * give the coefficient's bank to the coefficient table.
 */
#define K_DOT 32
/** The value 64 (0x40): a constant of sl_def.h; libsgl's code doesn't use it. */
#define K_FIX 64
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define K_LINE 0
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define K_OFF 0
/** The value 1: a constant of sl_def.h; libsgl's code doesn't use it. */
#define K_ON 1
/** The value 64 (0x40): a constant of sl_def.h; libsgl's code doesn't use it. */
#define Line 64
/** The value 10: a constant of sl_def.h; libsgl's code doesn't use it. */
#define MEGA_ID_StnShooting 10
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define MESHoff 0
/** The value 256 (0x100): a constant of sl_def.h; libsgl's code doesn't use it. */
#define MESHon 0x100
/** The value 1: a constant of sl_def.h; libsgl's code doesn't use it. */
#define NBG0ON 1
/** The value 2: a constant of sl_def.h; libsgl's code doesn't use it. */
#define NBG1ON 2
/** The value 4: a constant of sl_def.h; libsgl's code doesn't use it. */
#define NBG2ON 4
/** The value 8: a constant of sl_def.h; libsgl's code doesn't use it. */
#define NBG3ON 8
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define No_Gouraud 0
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define No_Option 0
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define No_Palet 0
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define No_Texture 0
/** The value 255: a constant of sl_def.h; libsgl's code doesn't use it. */
#define PER_ID_NotConnect 255
/** The value 37: a constant of sl_def.h; libsgl's code doesn't use it. */
#define PER_ID_StnShooting 37
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define PL_SIZE_1x1 0
/** The value 1: a constant of sl_def.h; libsgl's code doesn't use it. */
#define PL_SIZE_2x1 1
/** The value 3: a constant of sl_def.h; libsgl's code doesn't use it. */
#define PL_SIZE_2x2 3
/** The value 32768 (0x8000): a constant of sl_def.h; libsgl's code doesn't use it. */
#define PNB_1WORD 0x8000
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define PNB_2WORD 0
/** The value 4096 (0x1000): a constant of sl_def.h; libsgl's code doesn't use it. */
#define Page 0x1000
/** The value 2048 (0x800): a constant of sl_def.h; libsgl's code doesn't use it. */
#define Pclpoff 0x800
/** The value 0: a constant of sl_def.h; libsgl's code doesn't use it. */
#define Pclpon 0
/**
 * The value 0: a scroll register selector used alongside RB; libsgl's scroll code uses it in the context of slOverRA/RB
 * and slKtableRA/RB.
 */
#define RA 0
/**
 * The value 1: a scroll register selector paired with RA; libsgl's scroll code uses it in the context of slOverRA/RB
 * and slKtableRA/RB.
 */
#define RB 1
/** The value 16: a constant of sl_def.h; libsgl's code doesn't use it. */
#define RBG0ON 16
/** The value 64: a constant of sl_def.h; libsgl's code doesn't use it. */
#define SPRON 64
/** The value 64, the same as SPRON: a constant of sl_def.h; libsgl's code doesn't use it. */
#define SPdis 64
/**
 * The value 0: the face's plane in polygon ATTR's flag, the counterpart of Dual_Plane 1; only its bit 0 counts.
 * libsgl's polygon code uses it as the base of the plane field.
 */
#define Single_Plane 0
/** The value 0x25A00000: a constant of sl_def.h; libsgl's code doesn't use it. */
#define SoundRAM 0x25A00000
/** The value 0x25C00000: a constant of sl_def.h; libsgl's code doesn't use it. */
#define SpriteVRAM 0x25C00000
/** The value 64: a constant of sl_def.h; libsgl's code doesn't use it. */
#define UseClip 64
/**
 * The value 16: an ATTR flag bit enabling depth on a face; libsgl's polygon code puts its bit in CMDPMOD (the quad's
 * CMDPMOD went from 0028 to 002C) and the depth's level in CMDGRDA.
 */
#define UseDepth 16
/**
 * The value 128: an ATTR flag bit enabling Gouraud shading on a face; libsgl's polygon code uses it alongside
 * UseTexture when building the face's command words.
 */
#define UseGouraud 128
/**
 * The value 8: an ATTR flag bit enabling lighting on a face; libsgl's polygon code uses it in the face's sort byte and
 * changes CMDCOLR by the light's direction.
 */
#define UseLight 8
/**
 * The value 64: an ATTR flag bit enabling near clipping on a face; libsgl's polygon code uses it so that a face is
 * drawn when its key is above half the near plane.
 */
#define UseNearClip 64
/** The value 32: a constant of sl_def.h; libsgl's code doesn't use it. */
#define UsePalette 32
/**
 * The value 4: an ATTR flag bit enabling texturing on a face; libsgl's polygon code uses it as the base of the sort
 * byte's mask (UseTexture - 1) and adds the texture table entry's CGadr and HVsize in CMDSRCA and CMDSIZE.
 */
#define UseTexture 4
/** The value 0x25F00000: the VDP2 base address of colour RAM; libsgl's code doesn't use it. */
#define VDP2_COLRAM 0x25F00000
/** The value 0x25E00000: the VDP2 base address of VRAM area A0; libsgl's code doesn't use it. */
#define VDP2_VRAM_A0 0x25E00000
/** The value 0x25E20000: the VDP2 base address of VRAM area A1; libsgl's code doesn't use it. */
#define VDP2_VRAM_A1 0x25E20000
/** The value 0x25E40000: the VDP2 base address of VRAM area B0; libsgl's code doesn't use it. */
#define VDP2_VRAM_B0 0x25E40000
/** The value 0x25E60000: the VDP2 base address of VRAM area B1; libsgl's code doesn't use it. */
#define VDP2_VRAM_B1 0x25E60000
/** The value 0x400 (1024): a window constant; libsgl's code doesn't use it. */
#define Window_In 0x400
/** The value 0x600 (1536): a window constant; libsgl's code doesn't use it. */
#define Window_Out 0x600
/** The value 0: a zoom level constant; libsgl's code doesn't use it. */
#define ZOOM_1 0
/** The value 1: a zoom level constant; libsgl's code doesn't use it. */
#define ZOOM_HALF 1
/** The value 2: a zoom level constant; libsgl's code doesn't use it. */
#define ZOOM_QUARTER 2
/** The value 0 in PCM.mode: one channel. */
#define _Mono 0
/** The value 0 in PCM.mode: samples of 16 bits. */
#define _PCM16Bit 0
/** The value 16 in PCM.mode: samples of 8 bits. */
#define _PCM8Bit 16
/** The value 128 in PCM.mode: two channels, the samples of one after the other's. */
#define _Stereo 128
/** The value 1: a bit-mask constant for NBG0; libsgl's code doesn't use it. */
#define bmNBG0 1
/** The value 0: a bitmap layer constant in sl_def.h; libsgl's code doesn't use it. */
#define bmNBG1 0
/** The value 3: a bitmap layer constant in sl_def.h; libsgl's code doesn't use it. */
#define bmRBG0 3
/** The value 1: a scroll layer constant in sl_def.h; libsgl's code doesn't use it. */
#define scnNBG0 1
/** The value 0: a scroll layer constant in sl_def.h; libsgl's code doesn't use it. */
#define scnNBG1 0
/** The value 3: a scroll layer constant in sl_def.h; libsgl's code doesn't use it. */
#define scnNBG2 3
/** The value 2: a scroll layer constant in sl_def.h; libsgl's code doesn't use it. */
#define scnNBG3 2
/** The value 5: a scroll layer constant in sl_def.h; libsgl's code doesn't use it. */
#define scnRBG0 5
/**
 * The value -7: the scroll priority constant for sprite 0; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR0 (-7)
/**
 * The value -8: the scroll priority constant for sprite 1; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR1 (-8)
/**
 * The value -5: the scroll priority constant for sprite 2; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR2 (-5)
/**
 * The value -6: the scroll priority constant for sprite 3; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR3 (-6)
/**
 * The value -3: the scroll priority constant for sprite 4; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR4 (-3)
/**
 * The value -4: the scroll priority constant for sprite 5; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR5 (-4)
/**
 * The value -1: the scroll priority constant for sprite 6; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR6 (-1)
/**
 * The value -2: the scroll priority constant for sprite 7; scroll.c names it among the PRISD group (scnSPR0 to
 * scnSPR7).
 */
#define scnSPR7 (-2)
/** The value 0x40032 (262194): a sprite flip constant in sl_def.h; libsgl's code doesn't use it. */
#define sprHVflip 0x40032
/** The value 0x40012 (262162): a sprite flip constant in sl_def.h; libsgl's code doesn't use it. */
#define sprHflip 0x40012
/** The value -1073741818: a sprite drawing mode constant in sl_def.h; libsgl's code doesn't use it. */
#define sprLine (-1073741818)
/** The value 0x40002 (262146): a sprite flip constant in sl_def.h; libsgl's code doesn't use it. */
#define sprNoflip 0x40002
/** The value -1073741819: a sprite drawing mode constant in sl_def.h; libsgl's code doesn't use it. */
#define sprPolyLine (-1073741819)
/** The value -1073741820: a sprite drawing mode constant in sl_def.h; libsgl's code doesn't use it. */
#define sprPolygon (-1073741820)
/** The value 0x40022 (262178): a sprite flip constant in sl_def.h; libsgl's code doesn't use it. */
#define sprVflip 0x40022

/* slInitSystem's TV modes, by the bits of its first argument (spec/sgl/system.md, the sweep). */
/**
 * slInitSystem's TV mode of 320 dots by 224 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_320x224, NULL, 1);
 * @endcode
 */
#define TV_320x224 0x00
/**
 * slInitSystem's TV mode of 320 dots by 240 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_320x240, NULL, 1);
 * @endcode
 */
#define TV_320x240 0x01
/**
 * slInitSystem's TV mode of 320 dots by 256 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_320x256, NULL, 1);
 * @endcode
 */
#define TV_320x256 0x02
/**
 * slInitSystem's TV mode of 320 dots by 448 lines, double interlace.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_320x448, NULL, 1);
 * @endcode
 */
#define TV_320x448 0x10
/**
 * slInitSystem's TV mode of 352 dots by 224 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_352x224, NULL, 1);
 * @endcode
 */
#define TV_352x224 0x04
/**
 * slInitSystem's TV mode of 352 dots by 240 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_352x240, NULL, 1);
 * @endcode
 */
#define TV_352x240 0x05
/**
 * slInitSystem's TV mode of 640 dots by 224 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_640x224, NULL, 1);
 * @endcode
 */
#define TV_640x224 0x08
/**
 * slInitSystem's TV mode of 640 dots by 480 lines, double interlace.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_640x480, NULL, 1);
 * @endcode
 */
#define TV_640x480 0x19
/**
 * slInitSystem's TV mode of 704 dots by 224 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_704x224, NULL, 1);
 * @endcode
 */
#define TV_704x224 0x0C
/**
 * slInitSystem's TV mode of 704 dots by 240 lines.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_704x240, NULL, 1);
 * @endcode
 */
#define TV_704x240 0x0D
/**
 * slInitSystem's TV mode of 704 dots by 480 lines, double interlace.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_704x480, NULL, 1);
 * @endcode
 */
#define TV_704x480 0x1D
/**
 * slInitSystem's TV mode of 704 dots by 512 lines, double interlace.
 *
 * ### Example
 * @code{.c}
 * slInitSystem(TV_704x512, NULL, 1);
 * @endcode
 */
#define TV_704x512 0x1E

struct evnt;
struct rdat;
struct work;

/**
 * A 16-bit signed type (int16_t) for rotation angles; math.c uses it as the argument of _sgl_sincos, slRotX, slRotY and
 * slRotZ.
 */
typedef int16_t ANGLE;

/**
 * A structure describing a polygon's rendering attributes: flag, sort, texno, atrb, colno, gstb and dir; polygon.c
 * names its flag, sort and texno fields, and sprite.c reads texno to look up a texture.
 */
typedef struct {
	/**
	 * A member of ATTR of type uint8_t, named flag; polygon.c uses it as the face's plane: Single_Plane 0 and
	 * Dual_Plane 1, and only its bit 0 counts.
	 */
	uint8_t flag;
	/**
	 * A member of ATTR of type uint8_t, named sort; polygon.c uses it under SGL_SORT_MASK as the key's depth, with
	 * SORT_BFR, SORT_MIN, SORT_MAX and SORT_CEN.
	 */
	uint8_t sort;
	/**
	 * A member of ATTR of type uint16_t, named texno; sprite.c reads it to index into the system's texture table.
	 */
	uint16_t texno;
	/** A member of ATTR of type uint16_t, named atrb; libsgl's code doesn't read it. */
	uint16_t atrb;
	/** A member of ATTR of type uint16_t, named colno; libsgl's code doesn't read it. */
	uint16_t colno;
	/** A member of ATTR of type uint16_t, named gstb; libsgl's code doesn't read it. */
	uint16_t gstb;
	/**
	 * A uint16_t member of ATTR holding the sprite direction and zoom code. slDispSpriteHV reads it: bits under
	 * SGL_HV_COMM_MASK set the command's scaling flag, and bits under SGL_HV_ZOOM_MASK (shifted by
	 * SGL_HV_ZOOM_SHIFT) give the zoom-point code for slDispSprite4P's zoom helper.
	 */
	uint16_t dir;
} ATTR;

/**
 * An opaque type for a user-defined event callback slot. The library keeps a linked list of EVENT pointers (EventTop,
 * EventLast, EventNow in event.c); the struct evnt holds a pointer to its owning WORK, forward and backward links, a
 * function pointer, and a 112-byte user area. The program defines EventBuf[] and EventSize; libsgl reads them.
 */
typedef struct evnt EVENT;

/**
 * A 32-bit signed integer type (int32_t) used throughout libsgl for fixed-point coordinates, vectors, and matrix
 * elements.
 */
typedef int32_t FIXED;

/**
 * A typedef for an array of four uint16_t values, representing a Gouraud colour table entry. slInitGouraud accepts a
 * pointer to such an array.
 */
typedef uint16_t GOURAUDTBL[4];

/**
 * One sound: what slPCMOn plays it with, and slPCMParmChange changes. Its channel is what names it in slPCMOff,
 * slPCMParmChange and slPCMStat.
 */
typedef struct {
	/** _Mono or _Stereo, with _PCM16Bit or _PCM8Bit. */
	uint8_t mode;
	/** The number that names the sound: two sounds that play at once have different ones. */
	uint8_t channel;
	/** The volume, 0 to 127: its upper three bits count, 6 dB a step, and under 16 there is no sound. */
	uint8_t level;
	/**
	 * The pan of a mono sound, -128 to 127: 0 is the middle, up to 127 takes the left output down, and below 0 the
	 * right one, 3 dB each 8. A stereo sound's channels go left and right whatever it is.
	 */
	int8_t pan;
	/**
	 * The slot's pitch as the SCSP has it: the octave in bits 14 to 11, signed, and the fraction in bits 9 to 0. 0
	 * is 44100 Hz, 7000H 11025 Hz.
	 */
	uint16_t pitch;
	/** Not used: what the effect fields do isn't measured. */
	uint8_t eflevelR;
	/** Not used: what the effect fields do isn't measured. */
	uint8_t efselectR;
	/** Not used: what the effect fields do isn't measured. */
	uint8_t eflevelL;
	/** Not used: what the effect fields do isn't measured. */
	uint8_t efselectL;
} PCM;

/**
 * A typedef for FIXED[3], a three-component fixed-point point. A static assert in polygon.c confirms it is the same
 * size as a fix16_vec3_t.
 */
typedef FIXED POINT[3];

/** A FIXED array of three elements (x, y, z), representing a direction or normal in 3-D space. */
typedef FIXED VECTOR[3];

/**
 * A structure describing one face of a polygon model: a normal vector followed by four vertex indices. A static assert
 * in polygon.c confirms its layout matches model_face_t (normal then corners).
 */
typedef struct {
	/**
	 * A VECTOR (FIXED[3]) member of POLYGON holding the face normal. It sits at the same offset as model_face_t's
	 * normal field, confirmed by a static assert in polygon.c.
	 */
	VECTOR norm;
	/**
	 * A uint16_t[4] member of POLYGON holding the four vertex indices of the face. It sits at the same offset as
	 * model_face_t's corners field, confirmed by a static assert in polygon.c.
	 */
	uint16_t Vertices[4];
} POLYGON;

/**
 * A structure describing a polygon model: a pointer to its vertex table and count, a pointer to its face table and
 * count, and a pointer to its attribute table. slPutPolygon, slPutPolygonS, and slDispPolygon take a PDATA pointer.
 */
typedef struct {
	/**
	 * A POINT pointer member of PDATA giving the model's vertex table. slPutPolygon passes it to the model renderer
	 * as the points array.
	 */
	POINT *pntbl;
	/**
	 * A uint32_t member of PDATA giving the number of vertices in the model. slPutPolygon passes it as the points
	 * count.
	 */
	uint32_t nbPoint;
	/**
	 * A POLYGON pointer member of PDATA giving the model's face table. slPutPolygon passes it to the model renderer
	 * as the faces array.
	 */
	POLYGON *pltbl;
	/**
	 * A uint32_t member of PDATA giving the number of faces in the model. slPutPolygon uses it to allocate a model
	 * entry and checks it for zero before drawing.
	 */
	uint32_t nbPolygon;
	/**
	 * An ATTR pointer member of PDATA giving the model's per-face attribute table. slPutPolygon passes it to the
	 * model renderer as the attributes array.
	 */
	ATTR *attbl;
} PDATA;

/**
 * A structure describing one analog peripheral port's state: identity, extension, data, push/pull counts, and an x/y/z
 * reading.
 */
typedef struct {
	/**
	 * A uint8_t member of PerAnalog identifying the peripheral; libsgl's code doesn't read or write it directly.
	 */
	uint8_t id;
	/**
	 * A uint8_t member of PerAnalog indicating the peripheral's extension mode; libsgl's code doesn't read or write
	 * it directly.
	 */
	uint8_t ext;
	/**
	 * A uint16_t member of PerAnalog holding the analog data value; libsgl's code doesn't read or write it directly
	 * (the name also appears as a local variable in polygon.c, unrelated to this member).
	 */
	uint16_t data;
	/**
	 * A uint16_t member of PerAnalog giving the push threshold; libsgl's code doesn't read or write it directly.
	 */
	uint16_t push;
	/**
	 * A uint16_t member of PerAnalog giving the pull threshold; libsgl's code doesn't read or write it directly.
	 */
	uint16_t pull;
	/**
	 * A uint8_t member of PerAnalog named x; libsgl's math.c reads it when it transforms a point through a matrix.
	 */
	uint8_t x;
	/**
	 * A uint8_t member of PerAnalog named y; libsgl's math.c reads it when it transforms a point through a matrix.
	 */
	uint8_t y;
	/**
	 * A uint8_t member of PerAnalog named z; libsgl's math.c reads it when it transforms a point through a matrix.
	 */
	uint8_t z;
	/** A uint8_t member of PerAnalog named dummy1; libsgl's code doesn't use it. */
	uint8_t dummy1;
	/** An array of three uint32_t members of PerAnalog named dummy2; libsgl's code doesn't use them. */
	uint32_t dummy2[3];
} PerAnalog;

/**
 * A struct of sl_def.h: one entry of Smpc_Peripheral, as a pad has it. It holds an id, an ext byte, a data word, push
 * and pull, and four uint32_t with the peripheral's bytes past the second.
 */
typedef struct {
	/** A uint8_t: the peripheral's id as the SMPC gives it (02H a pad), or PER_ID_NotConnect. */
	uint8_t id;
	/** A uint8_t member of PerDigital named ext; libsgl leaves it 0. */
	uint8_t ext;
	/** A uint16_t: the peripheral's first two bytes, a pad's buttons, 0 for one held down. */
	uint16_t data;
	/** A uint16_t: 0 for a button held down now and not at the INTBACK before. */
	uint16_t push;
	/** A uint16_t: 0 for a button released now and held down at the INTBACK before. */
	uint16_t pull;
	/** An array of four uint32_t: the peripheral's bytes from its third on, an analog pad's axes first. */
	uint32_t dummy2[4];
} PerDigital;

/**
 * A struct of sl_def.h: an entry of Smpc_Peripheral as a mouse or a Virtua Gun has it, with x and y after push and
 * pull, and three uint32_t of padding.
 */
typedef struct {
	/** A uint8_t: the id, 23H or E3H for a mouse and PER_ID_StnShooting for a gun. */
	uint8_t id;
	/** A uint8_t member of PerPoint named ext; libsgl leaves it 0. */
	uint8_t ext;
	/**
	 * A uint16_t: the buttons, 0 for one held down: bit 11 START, 10 the left one or the trigger, 9 the right one,
	 * 8 the middle one.
	 */
	uint16_t data;
	/** A uint16_t: 0 for a button held down now and not at the INTBACK before. */
	uint16_t push;
	/** A uint16_t: 0 for a button released now and held down at the INTBACK before. */
	uint16_t pull;
	/** A uint16_t: a mouse's signed movement across since the INTBACK before, or the dot a gun points at. */
	uint16_t x;
	/**
	 * A uint16_t: a mouse's signed movement up and down since the INTBACK before, with the mouse's sign, or the
	 * line a gun points at.
	 */
	uint16_t y;
	/** An array of three uint32_t members of PerPoint named dummy2; libsgl's code doesn't use them. */
	uint32_t dummy2[3];
} PerPoint;

/**
 * A name for struct rdat, whose members sl_def.h gives; libsgl's scroll.c defines slRparaInitSet, which takes a pointer
 * to one.
 */
typedef struct rdat ROTSCROLL;

/**
 * A 16-word command table for one sprite, holding control, link, pattern, colour, source, size and eight coordinate
 * words (XA, YA, XB, YB, XC, YC, XD, YD as int16_t) plus GRDA and DMMY. libsgl's sprite.c asserts that its layout
 * matches the 16-word command table liblayer2d expects, with CTRL at offset 0 and GRDA at word SGL_CMD_GRDA.
 */
typedef struct {
	/** A uint16_t member of SPRITE at word offset 0, the first word of the sprite command table. */
	uint16_t CTRL;
	/** A uint16_t member of SPRITE named LINK, the second word of the sprite command table. */
	uint16_t LINK;
	/** A uint16_t member of SPRITE named PMOD, the third word of the sprite command table. */
	uint16_t PMOD;
	/** A uint16_t member of SPRITE named COLR, the fourth word of the sprite command table. */
	uint16_t COLR;
	/** A uint16_t member of SPRITE named SRCA, the fifth word of the sprite command table. */
	uint16_t SRCA;
	/** A uint16_t member of SPRITE named SIZE, the sixth word of the sprite command table. */
	uint16_t SIZE;
	/** An int16_t member of SPRITE named XA, the seventh word of the sprite command table. */
	int16_t XA;
	/** An int16_t member of SPRITE, the Y coordinate of vertex A; libsgl's code doesn't read it. */
	int16_t YA;
	/** An int16_t member of SPRITE, the X coordinate of vertex B; libsgl's code doesn't read it. */
	int16_t XB;
	/** An int16_t member of SPRITE, the Y coordinate of vertex B; libsgl's code doesn't read it. */
	int16_t YB;
	/** An int16_t member of SPRITE, the X coordinate of vertex C; libsgl's code doesn't read it. */
	int16_t XC;
	/** An int16_t member of SPRITE, the Y coordinate of vertex C; libsgl's code doesn't read it. */
	int16_t YC;
	/** An int16_t member of SPRITE, the X coordinate of vertex D; libsgl's code doesn't read it. */
	int16_t XD;
	/** An int16_t member of SPRITE, the Y coordinate of vertex D; libsgl's code doesn't read it. */
	int16_t YD;
	/** A uint16_t member of SPRITE; libsgl's code doesn't read it. */
	uint16_t GRDA;
	/** A uint16_t member of SPRITE, named as dummy; libsgl's code doesn't read it. */
	uint16_t DMMY;
} SPRITE;

/**
 * The sprite attribute block that slDispSprite4P and slDispSpriteHV take: texture, colour, sort and direction. Its five
 * uint16_t fields match sprite_command's look word for word, and libsgl's sprite.c hands the program's SPR_ATTR
 * straight to sprite_command.
 */
typedef struct {
	/**
	 * A uint16_t member of SPR_ATTR, the texture table index. sprite.c reads it to pick the TEXTURE entry from the
	 * system's texture array.
	 */
	uint16_t texno;
	/** A uint16_t member of SPR_ATTR; libsgl's code doesn't read it. */
	uint16_t atrb;
	/** A uint16_t member of SPR_ATTR; libsgl's code doesn't read it. */
	uint16_t colno;
	/** A uint16_t member of SPR_ATTR; libsgl's code doesn't read it. */
	uint16_t gstb;
	/**
	 * A uint16_t member of SPR_ATTR that packs the zoom code and the communication word. sprite.c reads it to build
	 * the sprite command: the zoom bits select the scaling centre, and the communication bits are XORed into the
	 * command's CTRL word.
	 */
	uint16_t dir;
} SPR_ATTR;

/** A real-time-clock date and time block, held inside SmpcStatus as rtc; libsgl's code doesn't read it. */
typedef struct {
	/** A uint16_t member of SmpcDateTime, the year; libsgl's code doesn't read it. */
	uint16_t year;
	/** A uint8_t member of SmpcDateTime, the month; libsgl's code doesn't read it. */
	uint8_t month;
	/** A uint8_t member of SmpcDateTime, the day of the month; libsgl's code doesn't read it. */
	uint8_t date;
	/** A uint8_t member of SmpcDateTime, the hour; libsgl's code doesn't read it. */
	uint8_t hour;
	/** A uint8_t member of SmpcDateTime, the minute; libsgl's code doesn't read it. */
	uint8_t minute;
	/** A uint8_t member of SmpcDateTime, the second; libsgl's code doesn't read it. */
	uint8_t second;
	/** A uint8_t member of SmpcDateTime, named as dummy; libsgl's code doesn't read it. */
	uint8_t dummy;
} SmpcDateTime;

/**
 * A peripheral status block a program reads through Smpc_Status, which sl_def.h declares as defined by the library. Its
 * members are the SMPC condition, the real-time clock, the ctg and area bytes, and the system and smem words.
 */
typedef struct {
	/** A uint8_t: the status's first byte, whether the clock was set and the reset button is disabled. */
	uint8_t cond;
	/** A uint8_t member of SmpcStatus, named as dummy; libsgl's code doesn't read it. */
	uint8_t dummy1;
	/** A uint16_t member of SmpcStatus, named as dummy; libsgl's code doesn't read it. */
	uint16_t dummy2;
	/** A SmpcDateTime: the console's clock, in BCD, with the day of the week in the month's high four bits. */
	SmpcDateTime rtc;
	/** A uint8_t: the cartridge code. */
	uint8_t ctg;
	/** A uint8_t: the area code, 1 Japan, 4 North America, CH Europe. */
	uint8_t area;
	/** A uint16_t: the two bytes of the system's status. */
	uint16_t system;
	/** A uint32_t: the four bytes of battery-backed memory, the first one highest. */
	uint32_t smem;
} SmpcStatus;

/**
 * A structure of four uint16_t fields describing a sprite texture: its horizontal size, vertical size,
 * character-generator address and a combined horizontal/vertical size. libsgl's polygon.c asserts that HVsize follows
 * CGadr in memory, and sprite.c reads Hsize and Vsize to compute sprite corners.
 */
typedef struct {
	/**
	 * A uint16_t member of TEXTURE, the horizontal size of the texture in dots; sprite.c reads it (with
	 * SGL_HV_EXCEPTION_DOTS added) to compute sprite turn corners.
	 */
	uint16_t Hsize;
	/**
	 * A uint16_t member of TEXTURE, the vertical size of the texture in dots; sprite.c reads it (with
	 * SGL_HV_EXCEPTION_DOTS added) to compute sprite turn corners.
	 */
	uint16_t Vsize;
	/**
	 * A uint16_t member of TEXTURE, the character-generator address of the texture; polygon.c asserts that HVsize
	 * immediately follows it in memory.
	 */
	uint16_t CGadr;
	/**
	 * A uint16_t member of TEXTURE, a combined horizontal/vertical size; polygon.c asserts that it immediately
	 * follows CGadr in memory.
	 */
	uint16_t HVsize;
} TEXTURE;

/**
 * An opaque structure whose first member is a next pointer to another WORK; the rest is reserved for the program in a
 * 60-byte user array. libtask's event.c uses sizeof(WORK) as the block size and offsetof(WORK, next) for the link
 * offset when managing the work free-list.
 */
typedef struct work WORK;

/**
 * A structure describing an extended polygon model: a point table, polygon table, attribute table, and a vector
 * (normal) table. Its first four fields (pntbl, nbPoint, pltbl, nbPolygon) match PDATA's layout so libsgl can read them
 * through either type.
 */
typedef struct {
	/**
	 * A POINT pointer member of XPDATA, the table of 3-D vertices for the model; polygon.c reads it as the model's
	 * point source.
	 */
	POINT *pntbl;
	/**
	 * A uint32_t member of XPDATA, the number of entries in the point table; polygon.c passes it as the point count
	 * when building the model.
	 */
	uint32_t nbPoint;
	/**
	 * A POLYGON pointer member of XPDATA, the table of face definitions for the model; polygon.c reads it as the
	 * model's face source.
	 */
	POLYGON *pltbl;
	/**
	 * A uint32_t member of XPDATA, the number of entries in the polygon table; polygon.c passes it as the face
	 * count and checks for zero.
	 */
	uint32_t nbPolygon;
	/**
	 * An ATTR pointer member of XPDATA, the table of per-face attributes for the model; polygon.c reads it as the
	 * model's attribute source.
	 */
	ATTR *attbl;
	/**
	 * A VECTOR pointer member of XPDATA, the table of per-vertex normals for the model; polygon.c reads it for lit
	 * rendering.
	 */
	VECTOR *vntbl;
} XPDATA;

/**
 * An enumeration of the commands the program sends to the SMPC (system management microcontroller) through
 * slRequestCommand.
 */
enum SmpcCommand {
	/** The value 0: the SMPC command to turn the master on. */
	SMPC_MSHON = 0,
	/** The value 1: the SMPC command to turn the sub-screen on. */
	SMPC_SSHON = 1,
	/** The value 2: the SMPC command to turn the sub-screen off. */
	SMPC_SSHOFF = 2,
	/** The value 3: the SMPC command to turn sound on. */
	SMPC_SNDON = 3,
	/** The value 4: the SMPC command to turn sound off. */
	SMPC_SNDOFF = 4,
	/** The value 5: the SMPC command to turn the CD on. */
	SMPC_CDON = 5,
	/** The value 6: the SMPC command to turn the CD off. */
	SMPC_CDOFF = 6,
	/** The value 7: the SMPC command to request a system reset. */
	SMPC_SYSRES = 7,
	/** The value 8: the SMPC command to check a 352-cycle count. */
	SMPC_CKC352 = 8,
	/** The value 9: the SMPC command to check a 320-cycle count. */
	SMPC_CKC320 = 9,
	/** The value 10: the SMPC command to request an NMI. */
	SMPC_NMIREQ = 10,
	/** The value 11: the SMPC command to enable reset. */
	SMPC_RESENA = 11,
	/** The value 12: the SMPC command to disable reset. */
	SMPC_RESDIS = 12,
	/** The value 13: a member of SMPC, the SMPC command selectors in sl_def.h; libsgl's code doesn't use it. */
	SMPC_GETSTS = 13,
	/** The value 14: a member of SMPC, the SMPC command selectors in sl_def.h; libsgl's code doesn't use it. */
	SMPC_GETPER = 14,
	/** The value 15: a member of SMPC, the SMPC command selectors in sl_def.h; libsgl's code doesn't use it. */
	SMPC_SETMEM = 15,
	/** The value 16: a member of SMPC, the SMPC command selectors in sl_def.h; libsgl's code doesn't use it. */
	SMPC_SETTIM = 16,
	/**
	 * The value 17: the last member of SMPC, the SMPC command selectors in sl_def.h; libsgl's code doesn't use it.
	 */
	SMPC_CMDMAX = 17,
};

/** The type of the SMPC external latch enable values in sl_def.h; libsgl's code doesn't use it. */
enum SmpcExtLatch {
	/** The value 0: a member of SmpcExtLatch, enabling the SMPC external latch; libsgl's code doesn't use it. */
	SMPC_EXL_ENA = 0,
	/** The value 1: a member of SmpcExtLatch, disabling the SMPC external latch; libsgl's code doesn't use it. */
	SMPC_EXL_DIS = 1,
};

/** The type of the SMPC selection values in sl_def.h; libsgl's code doesn't use it. */
enum SmpcSelect {
	/** The value 0: a member of SmpcSelect, selecting SH2 direct mode; libsgl's code doesn't use it. */
	SMPC_SH2_DIRECT = 0,
	/** The value 1: a member of SmpcSelect, selecting control mode; libsgl's code doesn't use it. */
	SMPC_CONTROL = 1,
};

/** The type of the SMPC wait-mode values in sl_def.h; libsgl's code doesn't use it. */
enum SmpcWaitMode {
	/** The value 0: a member of SmpcWaitMode, selecting no wait; libsgl's code doesn't use it. */
	SMPC_NO_WAIT = 0,
	/** The value 1: a member of SmpcWaitMode, selecting wait; libsgl's code doesn't use it. */
	SMPC_WAIT = 1,
};

/** The type of the sort-base values in sl_def.h, which polygon.c checks against the MODEL_DEPTH constants. */
enum base {
	/**
	 * The value 0: a member of base, the sort base for previous depth; polygon.c's static assert checks it equals
	 * MODEL_DEPTH_PREVIOUS.
	 */
	SORT_BFR = 0,
	/**
	 * The value 1: a member of base, the sort base for least depth; polygon.c's static assert checks it equals
	 * MODEL_DEPTH_LEAST.
	 */
	SORT_MIN = 1,
	/**
	 * The value 2: a member of base, the sort base for greatest depth; polygon.c's static assert checks it equals
	 * MODEL_DEPTH_GREATEST.
	 */
	SORT_MAX = 2,
	/**
	 * The value 3: a member of base, the sort base for mean depth; polygon.c's static assert checks it equals
	 * MODEL_DEPTH_MEAN.
	 */
	SORT_CEN = 3,
};

/** The type of the boolean logic values in sl_def.h; libsgl's code doesn't use it. */
enum booleanLogic {
	/** The value 0: a member of booleanLogic, the false condition; libsgl's code doesn't use it. */
	FALSE = 0,
	/** The value 1: a member of booleanLogic, the true condition; libsgl's code doesn't use it. */
	TRUE = 1,
};

/** The type of the boolean switch values in sl_def.h; system.c uses ON. */
enum booleanSwitch {
	/** The value 0: a member of booleanSwitch, the off state; libsgl's code doesn't use it. */
	OFF = 0,
	/** The value 1: a member of booleanSwitch, the on state; libsgl's code doesn't use it. */
	ON = 1,
};

/** The type of the axis-selection values in sl_def.h; libsgl's code doesn't use it. */
enum ps {
	/** The value 0: a member of ps, selecting the X axis; libsgl's code doesn't use it. */
	X = 0,
	/** The value 1: a member of ps, selecting the Y axis; libsgl's code doesn't use it. */
	Y = 1,
	/** The value 2: a member of ps, selecting the Z axis; libsgl's code doesn't use it. */
	Z = 2,
	/** The value 3: a member of ps, selecting the X, Y and Z axes; libsgl's code doesn't use it. */
	XYZ = 3,
	/** Enumerator value 4 in enum ps. libsgl's code doesn't use it. */
	XYZS = 4,
	/** Enumerator value 5 in enum ps. libsgl's code doesn't use it. */
	XYZSS = 5,
	/** Enumerator value 2 in enum ps. libsgl's code doesn't use it. */
	XY = 2,
	/** Enumerator value 3 in enum ps. An alias for Sh. */
	S = 3,
	/** Enumerator value 3 in enum ps. An alias for S. */
	Sh = 3,
	/** Enumerator value 4 in enum ps. libsgl's code doesn't use it. */
	Sv = 4,
};

/** An event structure that links into a doubly-linked list of events managed by libsgl's event system. */
struct evnt {
	/**
	 * A pointer to the WORK structure that owns this event. libsgl's event.c uses it to find the memory block chain
	 * via task_list_memory_block_chain_give() when an event is freed.
	 */
	WORK *work;
	/**
	 * A pointer to the next event in the doubly-linked list. libsgl's event.c walks this chain to find free events
	 * and to clean up.
	 */
	struct evnt *next;
	/** A pointer to the previous event in the doubly-linked list. */
	struct evnt *before;
	/** A function pointer member of struct evnt, taking no arguments and returning nothing. */
	void (*exad)(void);
	/** An array of 112 uint8_t bytes in struct evnt. */
	uint8_t user[112];
};

/** Holds rotation and scroll state data. ROTSCROLL is a typedef for it. */
struct rdat {
	/** A FIXED member of struct rdat, named XST. */
	FIXED XST;
	/** A FIXED member of struct rdat, named YST. */
	FIXED YST;
	/** A FIXED member of struct rdat, named ZST. */
	FIXED ZST;
	/** A FIXED member of struct rdat, named DXST. */
	FIXED DXST;
	/** A FIXED member of struct rdat, named DYST. */
	FIXED DYST;
	/** A FIXED member of struct rdat, named DX. */
	FIXED DX;
	/** A FIXED member of struct rdat, named DY. */
	FIXED DY;
	/** A FIXED member of struct rdat, named MATA. */
	FIXED MATA;
	/** A FIXED member of struct rdat, named MATB. */
	FIXED MATB;
	/** A FIXED member of struct rdat, named MATC. */
	FIXED MATC;
	/** A FIXED member of struct rdat, named MATD. */
	FIXED MATD;
	/** A FIXED member of struct rdat, named MATE. */
	FIXED MATE;
	/** A FIXED member of struct rdat, named MATF. */
	FIXED MATF;
	/** An int16_t member of struct rdat, named PX. */
	int16_t PX;
	/** An int16_t member of struct rdat, named PY. */
	int16_t PY;
	/** An int16_t member of struct rdat, named PZ. */
	int16_t PZ;
	/** An int16_t member of struct rdat, named dummy0. */
	int16_t dummy0;
	/** An int16_t member of struct rdat, named CX; libsgl's code doesn't read it. */
	int16_t CX;
	/** An int16_t member of struct rdat, named CY; libsgl's code doesn't read it. */
	int16_t CY;
	/** An int16_t member of struct rdat, named CZ; libsgl's code doesn't read it. */
	int16_t CZ;
	/** An int16_t member of struct rdat, named dummy1; libsgl's code doesn't read it. */
	int16_t dummy1;
	/** A FIXED member of struct rdat, named MX; libsgl's code doesn't read it. */
	FIXED MX;
	/** A FIXED member of struct rdat, named MY; libsgl's code doesn't read it. */
	FIXED MY;
	/** A FIXED member of struct rdat, named KX; libsgl's code doesn't read it. */
	FIXED KX;
	/** A FIXED member of struct rdat, named KY; libsgl's code doesn't read it. */
	FIXED KY;
	/** A uint32_t member of struct rdat, named KAST; libsgl's code doesn't read it. */
	uint32_t KAST;
	/** An int32_t member of struct rdat, named DKAST; libsgl's code doesn't read it. */
	int32_t DKAST;
	/** An int32_t member of struct rdat, named DKA; libsgl's code doesn't read it. */
	int32_t DKA;
};

/**
 * A work unit in SGL's event system; the program's work area holds an array of these and libsgl's event.c manages them
 * through libtask's block stack (RemainWork, WorkCount, MaxWorks). Each work links to the next through its next member.
 */
struct work {
	/**
	 * A struct work * member of struct work, named next; event.c sets it to NULL when the work is pushed onto the
	 * stack and follows it when draining the remaining list.
	 */
	struct work *next;
	/** A uint8_t array of 60 bytes in struct work, named user; libsgl's code doesn't use it. */
	uint8_t user[60];
};

/* What the program defines and the library reads (the work area), and what the library
 * defines and the program reads: interface.json's defined_by. */
/**
 * A const void * defined by the program and read by libsgl; workarea.c sets it to point at the offset buffer (32 × 3 ×
 * 32 bytes).
 */
extern const void *CLOfstBuf; /* defined by the program */
/**
 * A const void * defined by the program and read by libsgl; workarea.c sets it to point at the command buffer that
 * SaturnRingLib uses for drawing commands.
 */
extern const void *CommandBuf; /* defined by the program */
/**
 * An EVENT[] defined by the program and read by libsgl; event.c passes it as the entry array to libtask's event stack,
 * giving SGL its pool of EVENT structures.
 */
extern EVENT EventBuf[]; /* defined by the program */
/**
 * A const uint16_t defined by the program; workarea.c sets it to sizeof(EVENT), the size in bytes of one EVENT
 * structure.
 */
extern const uint16_t EventSize; /* defined by the program */
/**
 * A const void * defined by the program; start.c passes its address to SaturnRingLib as the stack for the master
 * thread, with R15 and GBR pointing at it at main.
 */
extern const void *MasterStack; /* defined by the program */
/**
 * A const uint16_t defined by the program; event.c uses it as the capacity of the event stack (RemainEvent). SGL checks
 * no capacity, so a take with a count past MaxEvents reads and writes past RemainEvent.
 */
extern const uint16_t MaxEvents; /* defined by the program */
/**
 * A const uint16_t defined by the program; list.c uses it as the command limit for slInitList, refusing a model that
 * would exceed it.
 */
extern const uint16_t MaxPolygons; /* defined by the program */
/**
 * A const uint16_t defined by the program; list.c uses it as the point limit for slInitList, refusing a model that
 * would exceed it.
 */
extern const uint16_t MaxVertices; /* defined by the program */
/**
 * A const uint16_t defined by the program; event.c uses it as the capacity of the work stack (RemainWork). SGL checks
 * no capacity, so a take with a count past MaxWorks reads and writes past RemainWork.
 */
extern const uint16_t MaxWorks; /* defined by the program */
/**
 * A const uint32_t the program defines (workarea.c: 0). Not read: the sounds' work area is in the sound RAM Janus's
 * driver gives.
 */
extern const uint32_t PCM_WkSize; /* defined by the program */
/** A const void * the program defines (workarea.c: NULL). Not read, as PCM_WkSize. */
extern const void *PCM_Work; /* defined by the program */
/**
 * A const void * defined by the program; polygon.c uses it as the placed buffer for model points (each 16 bytes) when
 * slSynch transforms a model's vertices.
 */
extern const void *Pbuffer; /* defined by the program */
/**
 * An EVENT *[] defined by the program; event.c passes it to libtask as the event entry stack, with EventCount tracking
 * how many are free and MaxEvents the total capacity.
 */
extern EVENT * RemainEvent[]; /* defined by the program */
/**
 * A WORK *[] defined by the program; event.c passes it to libtask as the work block stack, with WorkCount tracking how
 * many are free and MaxWorks the total capacity.
 */
extern WORK * RemainWork[]; /* defined by the program */
/**
 * The peripherals, 30 entries: 0 to 14 are port 1's and 15 to 29 port 2's. A peripheral in the port itself is the
 * port's first entry, and a multitap's connector n the nth. Each slSynch interval has one INTBACK, and the entries
 * change once in it, so a program that looks at them once for each slSynch sees every push once. data, push and pull
 * are 0 for "yes": data for a button that is down, push only in the first reading that finds it down and pull in the
 * first that finds it up. An entry with nothing connected has the id PER_ID_NotConnect and the three released. A
 * mouse's x and y are sums of its movements, which only the program puts back to 0, and its buttons are at A, B, C and
 * START's bits. A Virtua Gun's x and y are the HCNT and VCNT it latched, 0 when it saw no light, on a port the program
 * reads (slSetPortSelect1).
 */
extern PerDigital *Smpc_Peripheral; /* defined by the library */
/**
 * The SMPC's status as an INTBACK gives it: the clock, the cartridge and area codes and the four bytes of
 * battery-backed memory. slInitSystem asks for it once, and after slRequestCommand(SMPC_GETSTS, SMPC_NO_WAIT) every
 * INTBACK fills it, until SMPC_GETPER.
 */
extern SmpcStatus *Smpc_Status; /* defined by the library */
/**
 * A pointer the program defines and libsgl reads, to the sort list SGL's draw list sends to the SCU. list.c writes its
 * address into the draw list's end-of-list entry and uses it as the transfer table for the SCU's indirect DMA.
 */
extern const void *SortList; /* defined by the program */
/**
 * The size in bytes of SortList, defined by the program and read by libsgl. list.c passes it as the transfer bytes of
 * the draw list; the list holds the first SortListSize / 12 commands of the order.
 */
extern const uint32_t SortListSize; /* defined by the program */
/**
 * A pointer the program defines and libsgl reads, to the sprite buffer SGL fills with sprite commands. list.c splits it
 * into two halves of SpriteBufSize / 2 and passes its total size as the entries bytes of the draw list.
 */
extern const void *SpriteBuf; /* defined by the program */
/**
 * The size in bytes of SpriteBuf, defined by the program and read by libsgl. list.c passes it as the entries bytes of
 * the draw list; the buffer is split into two halves of SpriteBufSize / 2.
 */
extern const uint32_t SpriteBufSize; /* defined by the program */
/**
 * A pointer libsgl defines, to the transparency list. sgl_layout.h places it at the start of the work area and
 * workarea.c initialises it from SGL_TRANS_LIST.
 */
extern const void *TransList; /* defined by the program */
/**
 * An array of WORK the program defines and libsgl reads, the pool of work entries SGL uses for its event system.
 * event.c initialises its free stack with WorkBuf as the blocks.
 */
extern WORK WorkBuf[]; /* defined by the program */
/**
 * The size in bytes of one WORK entry, defined by the program and read by libsgl. workarea.c sets it to sizeof(WORK).
 */
extern const uint16_t WorkSize; /* defined by the program */
/**
 * A pointer libsgl defines, to the Z buffer SGL's draw list uses for depth. list.c writes its address into the draw
 * list's end-of-list entry and workarea.c initialises it from _sgl_zbuffer.
 */
extern const void *Zbuffer; /* defined by the program */

/**
 * Copies a block of memory with the SCU's DMA, level 0. The first argument is the destination, the second the source,
 * and the third the size in bytes. It returns without waiting for the end and purges nothing: a program that reads the
 * destination through the cache waits (scu_dma_transfer_wait()) and purges it. The SCU copies nothing from work RAM-H
 * to itself. Goes to Janus's scu_dma_transfer().
 *
 * ### Example
 * @code{.c}
 * extern uint8_t dest[256], source[256]; // the program's own
 * DMA_ScuMemCopy(dest, source, 256);
 * @endcode
 */
extern void DMA_ScuMemCopy(void *, void *, uint32_t);
/**
 * Maps a 16-bytes-per-unit rotation map for RBG0 plane A. The layout argument points to 16 bytes describing the map.
 * Goes to libsgl's _sgl_map_rotation_16() on VDP2_SCRN_RBG0_PA with MPABRA and VDP2_FIELDS_MPOFR_RA_SHIFT.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t map_layout[16]; // the program's own, a plane a byte
 * sl16MapRA(map_layout);
 * @endcode
 */
extern void sl16MapRA(uint8_t *);
/**
 * Maps a 16-bytes-per-unit rotation map for RBG0 plane B. The layout argument points to 16 bytes describing the map.
 * Goes to libsgl's _sgl_map_rotation_16() on VDP2_SCRN_RBG0_PB with MPABRB and VDP2_FIELDS_MPOFR_RB_SHIFT.
 *
 * SGL exception: the first byte of layout is taken as a signed number for the map offset, where sl16MapRA takes it as
 * unsigned; measured against scroll.md, the same 16 bytes leave MPOFR different between the two calls.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t map_layout[16]; // the program's own, a plane a byte
 * sl16MapRB(map_layout);
 * @endcode
 */
extern void sl16MapRB(uint8_t *);
/**
 * Maps a 1-bytes-per-unit rotation map for RBG0 plane A. The map argument points to the map data. Goes to libsgl's
 * _sgl_map_rotation_1() on VDP2_SCRN_RBG0_PA with MPABRA and VDP2_FIELDS_MPOFR_RA_SHIFT.
 *
 * ### Example
 * @code{.c}
 * void *map_data = (void *)VDP2_VRAM_A1;
 * sl1MapRA(map_data);
 * @endcode
 */
extern void sl1MapRA(void *);
/**
 * Maps a 1-bytes-per-unit rotation map for RBG0 plane B. The map argument points to the map data. Goes to libsgl's
 * _sgl_map_rotation_1() on VDP2_SCRN_RBG0_PB with MPABRB and VDP2_FIELDS_MPOFR_RB_SHIFT.
 *
 * ### Example
 * @code{.c}
 * void *map_data = (void *)VDP2_VRAM_A1;
 * sl1MapRB(map_data);
 * @endcode
 */
extern void sl1MapRB(void *);
/**
 * Sets the palette number for a bit-map screen's palette byte. The number names the byte at BMPNA's high byte plus the
 * number; the palette is the value written. Goes to Janus's vdp2_regs_number_byte_bits_set() on BMPNA.
 *
 * SGL exception: a field is ORed and never cleared, so bits 5 and 4 take the argument's only where the register already
 * has them; a byte that has them keeps them. For numbers past the register range the write goes past the field with
 * _sgl_byte_past().
 *
 * ### Example
 * @code{.c}
 * slBMPalette(0, 3);
 * @endcode
 */
extern void slBMPalette(uint16_t, uint16_t);
/**
 * Sets the background colour at a VRAM address. The address argument gives the word address and the color argument is
 * the RGB555 value written as one longword together with BKTAU and BKTAL. Goes to Janus's
 * vdp2_scrn_back_color_address_set().
 *
 * ### Example
 * @code{.c}
 * slBack1ColSet((void *)0x00E00000, 0x7BEF);
 * @endcode
 */
extern void slBack1ColSet(void *, uint16_t);
/**
 * Sets up NBG0 as a bit-map screen. The type argument gives the colour count, the size argument the bit-map size, and
 * the bitmap argument the VRAM address of the bit-map data. Goes to Janus's vdp2_scrn_bitmap_control_set() and
 * vdp2_scrn_bitmap_map_offset_set() on VDP2_SCRN_NBG0.
 *
 * SGL exception: the arguments' bits past the normal field range are ORed into CHCTLA, and the whole address is written
 * to MPOFN, both beyond what Janus's calls alone write.
 *
 * ### Example
 * @code{.c}
 * void *bitmap_vram = (void *)VDP2_VRAM_A0;
 * slBitMapNbg0(3, 2, bitmap_vram);
 * @endcode
 */
extern void slBitMapNbg0(uint16_t, uint16_t, void *);
/**
 * Sets up NBG1 as a bit-map screen. The type argument gives the colour count, the size argument the bit-map size, and
 * the bitmap argument the VRAM address of the bit-map data. Goes to Janus's vdp2_scrn_bitmap_control_set() and
 * vdp2_scrn_bitmap_map_offset_set() on VDP2_SCRN_NBG1.
 *
 * SGL exception: the arguments shifted to the high byte have their bits past the normal field range ORed into CHCTLA,
 * and the whole address is written to MPOFN, both beyond what Janus's calls alone write.
 *
 * ### Example
 * @code{.c}
 * void *bitmap_vram = (void *)VDP2_VRAM_A0;
 * slBitMapNbg1(3, 2, bitmap_vram);
 * @endcode
 */
extern void slBitMapNbg1(uint16_t, uint16_t, void *);
/**
 * Sets up RBG0 as a bit-map screen. The type argument gives the colour count, the size argument the bit-map size, and
 * the bitmap argument the VRAM address of the bit-map data. Goes to Janus's vdp2_scrn_bitmap_control_set() and
 * vdp2_scrn_bitmap_map_offset_set() on VDP2_SCRN_RBG0_PA.
 *
 * SGL exception: the arguments shifted to the high byte have their bits past RBG0's fields ORed into CHCTLB and bit 11
 * cleared, and MPOFR is written with the whole address from bit 17 on, all 16 bits, beyond what Janus's calls alone
 * write.
 *
 * ### Example
 * @code{.c}
 * void *bitmap_vram = (void *)VDP2_VRAM_A0;
 * slBitMapRbg0(3, 2, bitmap_vram);
 * @endcode
 */
extern void slBitMapRbg0(uint16_t, uint16_t, void *);
/**
 * Applies the current matrix to the point (x, y, z) and writes the result into out[0], out[1], out[2]. Goes to
 * gamemath's fix16_mat43_pos3_mul() on libsgl's current matrix.
 *
 * @return The address of out cast to FIXED.
 *
 * ### Example
 * @code{.c}
 * FIXED result[3];
 * slCalcPoint(0x10000, 0x20000, 0x30000, result); // 1.0, 2.0, 3.0
 * @endcode
 */
extern FIXED slCalcPoint(FIXED, FIXED, FIXED, FIXED *);
/**
 * Applies the current matrix's rotation to the vector src (no translation) and writes the result into dst[0], dst[1],
 * dst[2]. src may be dst. Goes to gamemath's fix16_mat43_vec3_mul() on libsgl's current matrix.
 *
 * @return The address of dst cast to FIXED.
 *
 * ### Example
 * @code{.c}
 * FIXED src[3] = { 0x10000, 0, 0 }, dst[3]; // 1.0, 0.0, 0.0
 * slCalcVector(src, dst);
 * @endcode
 */
extern FIXED slCalcVector(FIXED *, FIXED *);
/**
 * Sets the character control for NBG0. The type argument gives the colour count and the size argument the character
 * size. Goes to Janus's vdp2_scrn_char_control_set() on VDP2_SCRN_NBG0.
 *
 * SGL exception: CHCTLA's low byte is written whole by SGL, including bit 7, beyond what Janus's call alone writes.
 *
 * ### Example
 * @code{.c}
 * slCharNbg0(3, 2);
 * @endcode
 */
extern void slCharNbg0(uint16_t, uint16_t);
/**
 * Sets the character control for NBG1. The type argument gives the colour count and the size argument the character
 * size. Goes to Janus's vdp2_scrn_char_control_set() on VDP2_SCRN_NBG1.
 *
 * SGL exception: CHCTLA's high byte is written whole by SGL, so the colour count's third bit, which NBG1 does not have,
 * reaches bit 14, and bit 15 takes the byte's bit 7, beyond what Janus's call alone writes.
 *
 * ### Example
 * @code{.c}
 * slCharNbg1(2, 2);
 * @endcode
 */
extern void slCharNbg1(uint16_t, uint16_t);
/**
 * Sets the character control for NBG2. The type argument gives the colour count and the size argument the character
 * size. Goes to Janus's vdp2_scrn_char_control_set() on VDP2_SCRN_NBG2.
 *
 * SGL exception: CHCTLB's bits 3 to 0 are written whole by SGL, the type 3 bits right ORed with the size, so the type's
 * bit 3 lands on N2CHSZ, and nothing of the previous value stays, beyond what Janus's call alone writes.
 *
 * ### Example
 * @code{.c}
 * slCharNbg2(1, 2);
 * @endcode
 */
extern void slCharNbg2(uint16_t, uint16_t);
/**
 * Sets the character control for NBG3. The type argument gives the colour count and the size argument the character
 * size. Goes to Janus's vdp2_scrn_char_control_set() on VDP2_SCRN_NBG3.
 *
 * SGL exception: CHCTLB's bits 7 to 4 are written whole by SGL, the type 1 bit left ORed with the size 4 bits left, so
 * the type's bit 3 and the size's bit 1 land on NBG3's own, and nothing of the previous value stays, beyond what
 * Janus's call alone writes.
 *
 * ### Example
 * @code{.c}
 * slCharNbg3(1, 2);
 * @endcode
 */
extern void slCharNbg3(uint16_t, uint16_t);
/**
 * Sets the character control for RBG0. The type argument gives the colour count and the size argument the character
 * size. Goes to Janus's vdp2_scrn_char_control_set() on VDP2_SCRN_RBG0.
 *
 * SGL exception: CHCTLB's high byte is written whole by SGL, so the bit-map size's high bit, which RBG0 does not have,
 * reaches bit 11, and bit 15 takes the byte's bit 7, beyond what Janus's call alone writes.
 *
 * ### Example
 * @code{.c}
 * slCharRbg0(1, 1);
 * @endcode
 */
extern void slCharRbg0(uint16_t, uint16_t);
/**
 * Whether the peripherals are read with INTBACK at every frame: true as slInitSystem leaves it, false after
 * slIntBackCancel. It reads and writes no SMPC register.
 *
 * @return true while the INTBACK goes out at every V-blank-in.
 *
 * Goes to Janus's smpc_peripheral_intback_enabled() (#561).
 *
 * ### Example
 * @code{.c}
 * if (slCheckIntBackSet()) {
 * 	slIntBackCancel();
 * }
 * @endcode
 */
extern bool slCheckIntBackSet(void);
/**
 * Declared under SGL's name in sl_def.h (the math module), taking a FIXED * and a FIXED. libsgl has no body for it yet,
 * so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A fixed; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern FIXED arg1[];
 * extern FIXED arg2;
 * FIXED result = slCheckOnScreen(arg1, arg2);
 * @endcode
 */
extern FIXED slCheckOnScreen(FIXED *, FIXED);
/**
 * Closes an event and returns it and its works to the free pools. The event argument is the event to close. Goes to
 * libtask's task_list_memory_unlink() and task_list_memory_block_chain_give() on libsgl's event list.
 *
 * SGL exception: works given back past MaxWorks are stored at RemainWork[WorkCount] with no sign, adding one to
 * WorkCount in 16 bits, each next read after its work is written, where libtask's give would refuse a full stack.
 *
 * ### Example
 * @code{.c}
 * extern EVENT *my_event; // from slSetEvent
 * slCloseEvent(my_event);
 * @endcode
 */
extern void slCloseEvent(EVENT *);
/**
 * Sets the colour offset for screens using offset A. The red, green and blue arguments each give the 9-bit offset
 * value. Goes to Janus's vdp2_regs_field_set() on COAR, COAG and COAB.
 *
 * SGL exception: each register is written with the argument whole, 16 bits, so -1 gives FFFF, beyond the 9-bit field
 * Janus's call alone writes.
 *
 * ### Example
 * @code{.c}
 * slColOffsetA(1, 2, 3);
 * @endcode
 */
extern void slColOffsetA(int16_t, int16_t, int16_t);
/**
 * Assigns screens to use colour offset A. The screens argument is a bitmask of which screens get offset A; their bits
 * are set in CLOFEN and cleared in CLOFSL, so a screen given offset B loses it. Goes to Janus's
 * vdp2_regs_field_bits_set() on CLOFEN and CLOFSL.
 *
 * SGL exception: the argument's bits past the screens' field are set in CLOFEN and cleared in CLOFSL too, beyond what
 * Janus's calls alone write.
 *
 * ### Example
 * @code{.c}
 * slColOffsetAUse(0x000F);
 * @endcode
 */
extern void slColOffsetAUse(uint16_t);
/**
 * Sets the colour offset to the red, green and blue values given. Each argument is a signed value written into the
 * corresponding colour-offset register of the VDP2. Goes to vdp2's register field writes on COBR, COBG and COBB.
 *
 * ### Example
 * @code{.c}
 * slColOffsetB(10, -5, 3);
 * @endcode
 *
 * SGL exception: past the field, the same values are written again with SGL's own word mask, which a copy without it
 * misses in 26 cases.
 */
extern void slColOffsetB(int16_t, int16_t, int16_t);
/**
 * Selects which screens use colour offset B by setting their bits in both CLOFEN and CLOFSL. The argument is a bitmask
 * of screens. Goes to vdp2's register field bit-set on CLOFEN and CLOFSL.
 *
 * ### Example
 * @code{.c}
 * slColOffsetBUse(0x0003);
 * @endcode
 *
 * SGL exception: the argument's bits past the screens' field are set in both CLOFEN and CLOFSL too, which a copy
 * without it misses in 84 cases.
 */
extern void slColOffsetBUse(uint16_t);
/**
 * Selects which screens have colour offset enabled by writing the argument into CLOFEN's screen field. The argument is
 * a bitmask of screens. Goes to vdp2's register field set on CLOFEN.
 *
 * ### Example
 * @code{.c}
 * slColOffsetOn(0x0003);
 * @endcode
 *
 * SGL exception: CLOFEN is set to the argument whole, including bits 0x80 and 0x100, which a copy without it misses in
 * 9 cases.
 */
extern void slColOffsetOn(uint16_t);
/**
 * Sets the colour RAM mode in RAMCTL's shadow, which the frame writes to the VDP2 after V-blank-in. The argument names
 * the mode. Goes to vdp2's register field set on RAMCTL.
 *
 * ### Example
 * @code{.c}
 * slColRAMMode(0);
 * @endcode
 *
 * SGL exception: the argument's bits 2 and 3 reach RAMCTL's bits 14 and 15, and stay, which a copy without it misses in
 * 14 cases.
 */
extern void slColRAMMode(uint16_t);
/**
 * Sets the colour calculation rate for one of VDP2's colour registers. The first argument is a signed number that names
 * the byte: -8 to -1 selects the sprite registers CCRSA to CCRSD, and 0 to 7 selects CCRNA to CCRLB. The second
 * argument is the rate value written as a full byte. Goes to vdp2's register number byte bits set starting at CCRNA.
 *
 * ### Example
 * @code{.c}
 * slColRate(0, 0x80);
 * @endcode
 *
 * SGL exception: from 8 on, and before -8, the write reaches the registers around CCRNA to CCRLB through
 * _sgl_byte_past, which a copy without it misses in 108 cases.
 */
extern void slColRate(int16_t, uint16_t);
/**
 * Sets the colour calculation enables and mode bits in CCCTL. The argument is the value written to the enables and
 * modes field. Goes to vdp2's register field set on CCCTL.
 *
 * ### Example
 * @code{.c}
 * slColorCalc(0x0001);
 * @endcode
 *
 * SGL exception: SGL replaces bits 11 to 0 whole, including bits 11 and 7 which belong to no one's field, and ORs the
 * argument's bits 15 to 12 in (the extended colour calculation's, which stay through the calls that follow), which a
 * copy without it misses in 6 cases.
 */
extern void slColorCalc(uint16_t);
/**
 * Selects which screens have colour calculation enabled by writing the argument into CCCTL's enables field. The
 * argument is a bitmask of screens. Goes to vdp2's register field set on CCCTL.
 *
 * ### Example
 * @code{.c}
 * slColorCalcOn(0x0003);
 * @endcode
 *
 * SGL exception: CCCTL's low byte is the argument's whole, including bit 7, which a copy without it misses in 1 case.
 */
extern void slColorCalcOn(uint16_t);
/**
 * Declared under SGL's name in sl_def.h (the math module), taking a FIXED * and a FIXED *. libsgl has no body for it
 * yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A fixed; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern FIXED arg1[];
 * extern FIXED arg2[];
 * FIXED result = slConvert3Dto2DFX(arg1, arg2);
 * @endcode
 */
extern FIXED slConvert3Dto2DFX(FIXED *, FIXED *);
/**
 * Chooses the palette number of what slPrint writes from then on: the argument's 4 low bits. It changes no register and
 * nothing in VRAM. libsgl doesn't have slPrint, which isn't in the interface, so nothing reads it.
 *
 * ### Example
 * @code{.c}
 * extern uint16_t arg1; // the program's own
 * slCurColor(arg1);
 * @endcode
 */
extern void slCurColor(uint16_t);
/**
 * Chooses which rotation parameter table slScrMatSet will use. The value 0 selects table A; every other value selects
 * table B. Table A is the default before any call. Goes to libsgl's internal _sgl_rotation_current state variable.
 *
 * ### Example
 * @code{.c}
 * slCurRpara(0);
 * @endcode
 */
extern void slCurRpara(uint16_t);
/**
 * Copies a block of memory with a DMA channel. The first argument is the source address, the second the destination,
 * and the third the size in bytes. Any count of bytes is copied whole. The whole cache is purged at the call, so what
 * the program reads after slDMAWait() is the copy. Goes to Janus's cpu_dmac_transfer() on SGL's DMA channel. Size 0 and
 * sizes above twice SGL_VDP2_VRAM_BYTES are ignored.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t src[256], dst[256]; // the program's own
 * slDMACopy(src, dst, 256);
 * @endcode
 */
extern void slDMACopy(void *, void *, uint32_t);
/**
 * Waits for the DMA transfer to finish. Goes to Janus's cpu_dmac_transfer_wait() on SGL's DMA channel.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t src[256], dst[256]; // the program's own
 * slDMACopy(src, dst, 256); slDMAWait();
 * @endcode
 */
extern void slDMAWait(void);
/**
 * Reads the argument's hexadecimal digits as decimal ones, digits above 9 too: 0x1999 gives 1999, 0xFF gives 165. Goes
 * to gamemath's uint32_digits_decimal.
 *
 * @return The number.
 *
 * ### Example
 * @code{.c}
 * extern uint32_t arg1; // the program's own
 * uint32_t result = slDec2Hex(arg1);
 * @endcode
 */
extern uint32_t slDec2Hex(uint32_t);
/**
 * Adds a polygon model to the display list for rendering. Takes a pointer to the model data and a 16-bit attribute
 * word.
 *
 * @return True when the model was added.
 *
 * Goes to libsgl's internal _sgl_model_add(), which places the model in the list; the attribute's value against
 * SGL_DISP_FIRST_ATTR chooses whether the model is drawn.
 *
 * ### Example
 * @code{.c}
 * extern PDATA model; // the program's own, loaded before
 * slDispPolygon(&model, 0);
 * @endcode
 */
extern bool slDispPolygon(PDATA *, uint16_t);
/**
 * Adds a four-corner sprite to the display list. Takes a pointer to four FIXED corner positions, a FIXED z-depth, and a
 * pointer to the sprite attributes.
 *
 * @return False when any corner falls outside the window or the list is full, true otherwise.
 *
 * Goes to libsgl's internal sprite command list: it checks the corners against the window limits, takes a command slot
 * by z-depth, sets the corners rounded down to dots, and turns them through the window.
 *
 * @cost 707 cycles a call, on the native emulator, its cycles and not the console's (sdk/tests/sgl_list_cost.py;
 * docs/decisions.md, "What it costs" of the work area list).
 *
 * ### Example
 * @code{.c}
 * extern SPR_ATTR attr; // the program's own
 * FIXED corners[8] = { -0x200000, -0x200000, 0x200000, -0x200000,
 * 	0x200000, 0x200000, -0x200000, 0x200000 };
 * FIXED z = 0x640000; // 100.0; the corners, x and y each, at 32.0 from the centre
 * slDispSprite4P(corners, z, &attr);
 * @endcode
 */
extern bool slDispSprite4P(FIXED *, FIXED, SPR_ATTR *);
/**
 * Adds a scaled or rotated sprite to the display list. Takes a pointer to the sprite's position and scale as FIXED
 * values, a pointer to the sprite attributes, and an angle. When the angle is 0 the sprite is drawn scaled; any other
 * angle draws the four-corner sprite through a turn.
 *
 * @return False when the position is outside the window or the list is full, true otherwise.
 *
 * Goes to libsgl's internal sprite command list and, for a non-zero angle, to _sgl_hv_turned().
 *
 * @cost 314 cycles a call, on the native emulator, its cycles and not the console's (sdk/tests/sgl_list_cost.py;
 * docs/decisions.md, "What it costs" of the work area list).
 *
 * ### Example
 * @code{.c}
 * extern SPR_ATTR attr; // the program's own
 * FIXED pos[5] = { 0, 0, 0x640000, 0x10000, 0x10000 }; // x, y, z, and the scale across and down
 * slDispSpriteHV(pos, &attr, 0);
 * @endcode
 *
 * SGL exception: x is compared by its whole part only (the dot its command gets), while y is compared as it is, which
 * no hardware fact asks for; taken out, sgl_list.py's records differ in 12 returns. CMDCTRL's command bits 3 to 0 are
 * dir's XOR 3 rather than the scaled sprite's fixed command, which differs for every direction but the four-corner
 * sprite's; taken out, list_sprites differs in 72 CMDCTRL words. A zoom code in dir's bits 11 to 8 that isn't a valid
 * zoom point but isn't 0 goes to CMDCTRL as it is rather than being replaced by the center; taken out, list_sprites
 * differs in 56 CMDCTRL words.
 */
extern bool slDispSpriteHV(FIXED *, SPR_ATTR *, ANGLE);
/**
 * Turns the dynamic frame on (ON) or off (OFF). With it on a frame lasts until the VDP1 has ended the list before and
 * no late frame is made up; a negative third argument of slInitSystem turns it on. With interlace it changes nothing.
 * ON while the VDP1 is still drawing changes the frame buffers once and returns when the drawing has ended (system.md,
 * slDynamicFrame).
 *
 * SGL can leave the program waiting for ever where ON comes right after the slSynch that sent a list longer than a
 * field with SynchConst 1 and the dynamic frame off; here the program goes on.
 *
 * @return Always true.
 *
 * Goes to libjanus's vdp_frame: its change rules (vdp_frame_change_t) and vdp_frame_change_wait().
 *
 * ### Example
 * @code{.c}
 * slDynamicFrame(ON);
 * @endcode
 */
extern bool slDynamicFrame(uint16_t);
/**
 * Runs the events of the event list: the list is walked from the top, calling each event's function in order; an event
 * set or inserted after the running event's function returns will run in the same pass, but one closed after it runs
 * will not. Goes to libtask's task_list_memory_run() on libsgl's event list.
 *
 * ### Example
 * @code{.c}
 * slExecuteEvent();
 * @endcode
 */
extern void slExecuteEvent(void);
/**
 * Takes the next event from the event list and returns it unlinked.
 *
 * @return The taken event, or NULL when the list is empty.
 *
 * Goes to libtask's task_list_memory_entry_take() on libsgl's event list.
 *
 * ### Example
 * @code{.c}
 * EVENT *ev = slGetEvent();
 * @endcode
 *
 * SGL exception: when the event count is non-zero but the take returns NULL, SGL takes an event past the capacity
 * through _sgl_event_take_past(), rather than returning NULL as libtask's take does.
 */
extern EVENT * slGetEvent(void);
/**
 * Copies the current transformation matrix into the caller's array. The argument is a pointer to a 3×3 array of FIXED
 * values. Goes to libsgl's internal _sgl_matrix_to() on the current matrix, which starts as the unit rotation after
 * slInitSystem.
 *
 * ### Example
 * @code{.c}
 * FIXED m[3][3]; slGetMatrix(m);
 * @endcode
 */
extern void slGetMatrix(FIXED (*)[3]);
/**
 * Reads peripheral port 1's seven pins as the SMPC's data register gives them (PDR1), with the INTBACK going on or not.
 * Goes to Janus's smpc_port_data_get.
 *
 * @return The register's byte.
 *
 * ### Example
 * @code{.c}
 * uint8_t result = slGetPortData1();
 * @endcode
 */
extern uint8_t slGetPortData1(void);
/**
 * Reads peripheral port 2's seven pins as the SMPC's data register gives them (PDR2), with the INTBACK going on or not.
 * Goes to Janus's smpc_port_data_get.
 *
 * @return The register's byte.
 *
 * ### Example
 * @code{.c}
 * uint8_t result = slGetPortData2();
 * @endcode
 */
extern uint8_t slGetPortData2(void);
/**
 * Takes the next work item from the work list and returns it.
 *
 * @return The taken work item, or NULL when the list is empty.
 *
 * Goes to libtask's task_list_memory_block_take() on libsgl's event list.
 *
 * ### Example
 * @code{.c}
 * WORK *w = slGetWork();
 * @endcode
 *
 * SGL exception: when the work count exceeds the capacity, SGL takes RemainWork[WorkCount - 1] read as a signed 16-bit
 * index, leaves WorkCount - 1 and sets the work's next to NULL, rather than refusing a count above the capacity as
 * libtask's take does.
 */
extern WORK * slGetWork(void);
/**
 * Copies the program's Gouraud tables to VDP1 VRAM, at slInitGouraud's table number times 8: from the first entry to
 * the last one the last slSynch's drawing gave colors to, 8 bytes each. With no such polygon drawn it copies nothing.
 * The CPU copies them, before the function returns.
 *
 * ### Example
 * @code{.c}
 * slGouraudTblCopy();
 * @endcode
 */
extern void slGouraudTblCopy(void);
/**
 * Initializes the event and work lists. Both lists are emptied and both stacks are filled so that entry i is at place
 * i. EventNow is not written, nor any byte of EventBuf or WorkBuf. Goes to libtask's task_list_memory_start() with
 * libsgl's MaxEvents and MaxWorks.
 *
 * ### Example
 * @code{.c}
 * slInitEvent();
 * @endcode
 */
extern void slInitEvent(void);
/**
 * Starts the Gouraud shading that slPutPolygonX works out from its light. The arguments are the program's table of 4
 * colors for each shaded polygon, the most polygons it holds (which limits nothing), the Gouraud table number of its
 * first entry (a VDP1 VRAM address divided by 8, as an ATTR's gstb), and a work buffer of one byte for each vertex of a
 * model. It also goes back to the starting colors, slSetGouraudColor(C_RGB(31, 31, 31))'s. Goes to libmic3d's
 * model_draw as its model_gouraud_t.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern GOURAUDTBL arg1[];
 * extern uint32_t arg2;
 * extern uint32_t arg3;
 * extern uint8_t arg4[];
 * slInitGouraud(arg1, arg2, arg3, arg4);
 * @endcode
 */
extern void slInitGouraud(GOURAUDTBL (*), uint32_t, uint32_t, uint8_t *);
/**
 * Starts the sound, as SND_Init: the driver given isn't read, and of the area map only what SND_Init reads; both may be
 * NULL. The program embeds Janus's driver, with saturn_add_sound_driver() in CMake.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern uint8_t arg1[];
 * extern uint32_t arg2;
 * extern uint8_t arg3[];
 * extern uint32_t arg4;
 * slInitSound(arg1, arg2, arg3, arg4);
 * @endcode
 */
extern void slInitSound(uint8_t *, uint32_t, uint8_t *, uint32_t);
/**
 * Initializes the entire SGL system: sets the clock, stores the TV mode, texture pointer and frame count, initializes
 * the frame, resets the matrix stack to the unit matrix, sends RESENAB to the SCU, starts Janus's chips (CPU, SCU,
 * VDP1, VDP2, slave), computes the screen distance for the given width, initializes the display list, and starts the
 * frame. The first argument is the TV mode, the second a pointer to the texture table, and the third the number of
 * frames. Goes to Janus's __sys_init_kept(), cpu_dual.c for the slave, and libsgl's internal frame, matrix, and list
 * initialization.
 *
 * The two rotation parameter tables it writes start at Xst 256 - width / 4 and Yst 256 - height / 4 (width 320: B0H,
 * 352: A8H, 640: 60H, 704: 50H; height 224: C8H, 240: C4H, 256: C0H, 448: 90H, 480: 88H, 512: 80H). Measured on
 * TV_320x224, TV_320x240, TV_320x256 and TV_704x480; the other modes take the same rule, our choice until they are
 * measured (#677).
 *
 * ### Example
 * @code{.c}
 * extern TEXTURE textures[]; // the program's own
 * slInitSystem(TV_704x480, textures, 2); // a frame every 2 fields
 * @endcode
 */
extern void slInitSystem(uint16_t, TEXTURE *, int8_t);
/**
 * Stops the INTBACK of every frame: from the next frame on the peripherals aren't read, and slCheckIntBackSet gives
 * false. It writes no SMPC register, and calling it again changes nothing.
 *
 * @return Always false, as SGL's returns 0.
 *
 * Goes to Janus's smpc_peripheral_intback_enable(false) (#561).
 *
 * ### Example
 * @code{.c}
 * slIntBackCancel();
 * @endcode
 */
extern bool slIntBackCancel(void);
/**
 * Sets the function called at every V-blank-in, whether the program calls slSynch or not, with the CPU's interrupt mask
 * at 0. Another call replaces it, and NULL leaves none. slInitSystem clears it: call it after. A function may last past
 * the V-blank-out, whose work is done at its end, but not a whole field. Goes to Janus's cpu_intc_mask_get/set() and
 * vdp_frame_after_set() on libsgl's frame.
 *
 * ### Example
 * @code{.c}
 * extern void my_handler(void); // the program's own
 * slIntFunction(my_handler);
 * @endcode
 */
extern void slIntFunction(void (*) (void));
/**
 * Inverts the current 4×3 matrix in place. Takes no arguments. Goes to gamemath's fix16_mat43_elimination_invert(),
 * whose rotation is SGL's word for word, then works out the translation by SGL's own rule from the elimination's steps.
 * A matrix with no inverse is not tested for: a pivot of 0 goes through the SH-2's division unit as any divisor, and
 * the matrix holds what comes out.
 *
 * ### Example
 * @code{.c}
 * FIXED m[4][3] = { { 0x10000, 0, 0 }, { 0, 0x10000, 0 }, { 0, 0, 0x10000 }, { 0, 0, 0 } }; // the identity
 * slLoadMatrix(m); slInversMatrix();
 * @endcode
 *
 * SGL exception: the translation loses its low 8 bits in every step: where gamemath's takes t / p with 16 fraction
 * bits, SGL's takes it with 8, times 2^8. Against gamemath's, it changes 1190 words in 453 of 1006 recorded matrices.
 */
extern void slInversMatrix(void);
/**
 * Sets the k-table address and mode for rotation parameter A. The address argument is the VRAM destination and the mode
 * argument selects the table's operation mode. Goes to the internal helper _sgl_ktable() with the RBG0 PA screen,
 * SGL_RPARA_A, the KTCTL RA field mask and word-granularity addressing. From then on slScrMatSet fills the table for
 * this parameter, or reads slMakeKtable's with K_FIX, until the call with address 0 and mode 0.
 *
 * ### Example
 * @code{.c}
 * slKtableRA((void *)0x05E00000, 0);
 * @endcode
 */
extern void slKtableRA(void *, uint16_t);
/**
 * Sets the k-table address and mode for rotation parameter B. The address argument is the VRAM destination and the mode
 * argument selects the table's operation mode. Goes to the internal helper _sgl_ktable() with the RBG0 PB screen,
 * SGL_RPARA_B, the KTCTL RB field shifted by VDP2_FIELDS_KTCTL_RB_SHIFT and byte-granularity addressing. From then on
 * slScrMatSet fills the table for this parameter, or reads slMakeKtable's with K_FIX, until the call with address 0 and
 * mode 0.
 *
 * ### Example
 * @code{.c}
 * slKtableRB((void *)0x05E00800, 1);
 * @endcode
 */
extern void slKtableRB(void *, uint16_t);
/**
 * Sets the light direction vector for UseLight polygon faces. The direction argument is a pointer to three FIXED values
 * giving the light's direction in the program's axes; at draw time each UseLight face's normal, turned by the matrix as
 * the front test turns it, is dotted with the light negated (libmic3d's light_level_turned_color). Goes to no call of
 * our libraries: it copies the three values into libsgl's own light vector, _sgl_light[], as they are given.
 *
 * ### Example
 * @code{.c}
 * FIXED light_dir[3] = { 0, -65536, 0 };
 * slLight(light_dir);
 * @endcode
 */
extern void slLight(FIXED *);
/**
 * Copies a 4×3 matrix into the current matrix on the matrix stack. The m argument is a pointer to four rows of three
 * FIXED elements each. Goes to the internal helper _sgl_matrix_from() to read the rows back exactly.
 *
 * ### Example
 * @code{.c}
 * FIXED my_matrix[4][3] = { { 0x10000, 0, 0 }, { 0, 0x10000, 0 }, { 0, 0, 0x10000 }, { 0, 0, 0 } }; // the identity
 * slLoadMatrix(my_matrix);
 * @endcode
 */
extern void slLoadMatrix(FIXED (*)[3]);
/**
 * Turns and moves the current matrix into a view looking from a camera position toward a target, with an additional
 * roll angle. The cam argument is the camera position (three FIXED), the target argument is the look-at point (three
 * FIXED), and the angle argument is the roll ANGLE. The current matrix is turned by the angle, then by the pitch, then
 * by the yaw, and moved by the camera negated: goes to gamemath's fix16_mat43_inplace_z_sincos_rotate(), _x_, _y_ and
 * fix16_mat43_inplace_translate(), the pitch's and yaw's sines and cosines quotients of fix16_div() over the direction
 * and its roots, the roll's libsgl's own.
 *
 * SGL exception: the roots of the direction's squares are even, less than two under the true ones, and lower by two
 * more for some sums of 2^62 or more; with the true root 81 of 423 recorded views differ.
 *
 * SGL exception: a view straight up or down, or of the camera's own point, is divided by 0 all the same and takes the
 * division unit's 7FFFFFFF or 80000000, where gamemath's fix16_mat43_inplace_lookat_sincos() refuses.
 *
 * ### Example
 * @code{.c}
 * FIXED cam_pos[3] = { 0, 0, -0x640000 }, target_pos[3] = { 0, 0, 0 }; // from z = -100.0 to the origin
 * slUnitMatrix(CURRENT);
 * slLookAt(cam_pos, target_pos, 0);
 * @endcode
 */
extern void slLookAt(FIXED *, FIXED *, ANGLE);
/**
 * Fills VRAM with a perspective k-table for scroll rotation. The address argument is the VRAM destination. Goes to
 * vdp2_scrn_coeff_table_write() to write blocks of SGL_KTABLE_LONGS values computed from
 * vdp2_fields_coeff_perspective() with the middle coefficient SGL_KTABLE_MIDDLE, each floored by the internal helper
 * _sgl_ktable_floor().
 *
 * ### Example
 * @code{.c}
 * slMakeKtable((void *)0x05E00000);
 * @endcode
 */
extern void slMakeKtable(void *);
/**
 * Maps character data for NBG0 across four VRAM regions. Goes to the internal helper _sgl_map_nbg() with NBG0's
 * registers (MPABN0, PNCN0, CHCTLA and its cell-size field), passing it the four pointer arguments as they are given.
 *
 * ### Example
 * @code{.c}
 * void *map = (void *)VDP2_VRAM_A1; // one plane, shown on the four
 * slMapNbg0(map, map, map, map);
 * @endcode
 */
extern void slMapNbg0(void *, void *, void *, void *);
/**
 * Maps character data for NBG1 across four VRAM regions. Goes to the internal helper _sgl_map_nbg() with NBG1's
 * registers (MPABN1, PNCN1, CHCTLA and its cell-size field), passing it the four pointer arguments as they are given.
 *
 * ### Example
 * @code{.c}
 * void *map = (void *)VDP2_VRAM_A1; // one plane, shown on the four
 * slMapNbg1(map, map, map, map);
 * @endcode
 */
extern void slMapNbg1(void *, void *, void *, void *);
/**
 * Maps character data for NBG2 across four VRAM regions. Goes to the internal helper _sgl_map_nbg() with NBG2's
 * registers (MPABN2, PNCN2, CHCTLB and its cell-size field), passing it the four pointer arguments as they are given.
 * It never writes PNCN2.
 *
 * ### Example
 * @code{.c}
 * void *map = (void *)VDP2_VRAM_A1; // one plane, shown on the four
 * slMapNbg2(map, map, map, map);
 * @endcode
 */
extern void slMapNbg2(void *, void *, void *, void *);
/**
 * Maps character data for NBG3 across four VRAM regions. Goes to the internal helper _sgl_map_nbg() with NBG3's
 * registers (MPABN3, PNCN3, CHCTLB and its cell-size field), passing it the four pointer arguments as they are given.
 *
 * ### Example
 * @code{.c}
 * void *map = (void *)VDP2_VRAM_A1; // one plane, shown on the four
 * slMapNbg3(map, map, map, map);
 * @endcode
 */
extern void slMapNbg3(void *, void *, void *, void *);
/**
 * Multiplies a 4×3 matrix into the current matrix on the matrix stack. The m argument is a pointer to four rows of
 * three FIXED elements each. Goes to the internal helper _sgl_matrix_apply(). The multiplication order (m × current,
 * not current × m) is not settled by the record (#256).
 *
 * ### Example
 * @code{.c}
 * FIXED extra_matrix[4][3] = { { 0x10000, 0, 0 }, { 0, 0x10000, 0 }, { 0, 0, 0x10000 }, { 0, 0, 0 } }; // the identity
 * slMultiMatrix(extra_matrix);
 * @endcode
 */
extern void slMultiMatrix(FIXED (*)[3]);
/**
 * Whether slPutPolygon brings a point more than 512 dots from the center, across or down, closer to it: 1, as
 * slInitSystem leaves it, does, and 0 leaves every point where the projection puts it. slDispPolygon's points are never
 * moved. Goes to no library call: it is libsgl's own, an SGL exception over libmic3d's model_points_place.
 *
 * ### Example
 * @code{.c}
 * slNearClipFlag(0); // every corner where the projection puts it
 * @endcode
 */
extern void slNearClipFlag(uint32_t);
/**
 * Sets the screen-over pattern for rotation parameter A. The pattern argument is a uint16_t whose each bit is the
 * register's. Goes to vdp2_scrn_rotation_over_pattern_set() on the RBG0 PA screen.
 *
 * ### Example
 * @code{.c}
 * slOverPatRA(0x0001);
 * @endcode
 */
extern void slOverPatRA(uint16_t);
/**
 * Sets the screen-over pattern for rotation parameter B. The pattern argument is a uint16_t whose each bit is the
 * register's. Goes to vdp2_scrn_rotation_over_pattern_set() on the RBG0 PB screen.
 *
 * ### Example
 * @code{.c}
 * slOverPatRB(0x0001);
 * @endcode
 */
extern void slOverPatRB(uint16_t);
/**
 * Sets the screen-over mode for rotation parameter A. The mode argument is a uint16_t cast to the VDP2 screen-over
 * type. Goes to vdp2_scrn_rotation_sop_set() with rotation parameter A's mode (VDP2_SCRN_RP_MODE_0), clearing the field
 * and ORing the mode shifted to it.
 *
 * ### Example
 * @code{.c}
 * slOverRA(0);
 * @endcode
 */
extern void slOverRA(uint16_t);
/**
 * Sets the screen-over mode for rotation parameter B. The mode argument is a uint16_t cast to the VDP2 screen-over
 * type. Goes to vdp2_scrn_rotation_sop_set() with rotation parameter B's mode (VDP2_SCRN_RP_MODE_1), clearing the field
 * and ORing the mode shifted to it.
 *
 * ### Example
 * @code{.c}
 * slOverRB(1);
 * @endcode
 */
extern void slOverRB(uint16_t);
/**
 * Stops the sound of the PCM's channel, if it plays.
 *
 * @return true, always.
 *
 * ### Example
 * @code{.c}
 * extern PCM arg1[]; // the program's own
 * bool result = slPCMOff(arg1);
 * @endcode
 */
extern bool slPCMOff(PCM *);
/**
 * Plays samples of the program's memory, signed and big-endian, on the PCM's channel, with its mode, level, pan and
 * pitch. size is in bytes, both channels of a stereo sound together: all of the first one's samples, then all of the
 * second one's. Two sounds play at a time. The memory is read while the sound plays, a piece in every vertical blank,
 * so interrupts must be on.
 *
 * @return 0 or 1, the sound's place, or -2 when the channel already plays, two sounds do, or the driver isn't there.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern PCM arg1[];
 * extern uint8_t arg2[];
 * extern uint32_t arg3;
 * int8_t result = slPCMOn(arg1, arg2, arg3);
 * @endcode
 */
extern int8_t slPCMOn(PCM *, void *, uint32_t);
/**
 * Gives the sound of the PCM's channel the structure's level, pan and pitch as they are now, if it plays.
 *
 * @return true, always.
 *
 * ### Example
 * @code{.c}
 * extern PCM arg1[]; // the program's own
 * bool result = slPCMParmChange(arg1);
 * @endcode
 */
extern bool slPCMParmChange(PCM *);
/**
 * Whether the PCM's channel plays, from slPCMOn to the sound's end or slPCMOff.
 *
 * @return true while it plays.
 *
 * ### Example
 * @code{.c}
 * extern PCM arg1[]; // the program's own
 * bool result = slPCMStat(arg1);
 * @endcode
 */
extern bool slPCMStat(PCM *);
/**
 * Pages character and color data for NBG0. Goes to the internal helper _sgl_page() with NBG0's registers (PNCN0, CHCTLA
 * and its cell-size field), passing it the three arguments as they are given.
 *
 * ### Example
 * @code{.c}
 * void *cells_addr = (void *)VDP2_VRAM_B0, *colors_addr = (void *)VDP2_COLRAM;
 * slPageNbg0(cells_addr, colors_addr, 0x0100);
 * @endcode
 */
extern void slPageNbg0(void *, void *, uint16_t);
/**
 * Pages character and color data for NBG1. Goes to the internal helper _sgl_page() with NBG1's registers (PNCN1, CHCTLA
 * and its cell-size field), passing it the three arguments as they are given.
 *
 * ### Example
 * @code{.c}
 * void *cells_addr = (void *)VDP2_VRAM_B0, *colors_addr = (void *)VDP2_COLRAM;
 * slPageNbg1(cells_addr, colors_addr, 0x0100);
 * @endcode
 */
extern void slPageNbg1(void *, void *, uint16_t);
/**
 * Pages character and color data for NBG2. Goes to the internal helper _sgl_page() with NBG2's registers (PNCN2, CHCTLB
 * and its cell-size field), passing it the three arguments as they are given.
 *
 * ### Example
 * @code{.c}
 * void *cells_addr = (void *)VDP2_VRAM_B0, *colors_addr = (void *)VDP2_COLRAM;
 * slPageNbg2(cells_addr, colors_addr, 0x0100);
 * @endcode
 */
extern void slPageNbg2(void *, void *, uint16_t);
/**
 * Pages character and color data for NBG3. Goes to the internal helper _sgl_page() with NBG3's registers (PNCN3, CHCTLB
 * and its cell-size field), passing it the three arguments as they are given. The cell size comes from CHCTLB's bit 4
 * as slCharNbg3 left it, and the color RAM mode from RAMCTL's bit 13.
 *
 * ### Example
 * @code{.c}
 * void *cells_addr = (void *)VDP2_VRAM_B0, *colors_addr = (void *)VDP2_COLRAM;
 * slPageNbg3(cells_addr, colors_addr, 0x0100);
 * @endcode
 */
extern void slPageNbg3(void *, void *, uint16_t);
/**
 * Pages character and color data for RBG0. Goes to the internal helper _sgl_page() with RBG0's registers (PNCR, CHCTLB
 * and its cell-size field), passing it the three arguments as they are given, then calls vdp2_scrn_rotation_bank_set()
 * to give the cells' bank the character patterns with VDP2_SCRN_BANK_MOVE.
 *
 * ### Example
 * @code{.c}
 * void *cells_addr = (void *)VDP2_VRAM_B0, *colors_addr = (void *)VDP2_COLRAM;
 * slPageRbg0(cells_addr, colors_addr, 0x0100);
 * @endcode
 */
extern void slPageRbg0(void *, void *, uint16_t);
/**
 * Sets the screen's distance from the angle of view for perspective projection. The angle argument is the field-of-view
 * ANGLE. Computes the view distance from the screen width (160 for TV_320x224 and TV_320x240, 352 for TV_704x480) using
 * math3d_view_distance_fov_calc(), then stores the result in both the library's internal screen_dist and the global
 * MsScreenDist. The near plane is the distance shifted right by slZdspLevel's level, and the projection's distance has
 * its fraction cleared.
 *
 * ### Example
 * @code{.c}
 * slPerspective(0x2000);
 * @endcode
 *
 * SGL exception: the tangent step T(j) used by SGL is not the true tangent truncated for 5622 of the steps
 * (gen_tan.py); libsgl applies a lookup table of SGL's measured values at those steps via _sgl_tan_exception[] and
 * calls math3d_view_distance_tan_calc() with the SGL value instead.
 */
extern void slPerspective(ANGLE);
/**
 * Sets the plane size for NBG0. The size argument is a uint16_t. Goes to the internal helper _sgl_plane() with NBG0's
 * plane-size field shift (VDP2_FIELDS_PLSZ_NBG_SHIFT(0)).
 *
 * ### Example
 * @code{.c}
 * slPlaneNbg0(0x0002);
 * @endcode
 */
extern void slPlaneNbg0(uint16_t);
/**
 * Sets the plane size for NBG1. The size argument is a uint16_t. Goes to the internal helper _sgl_plane() with NBG1's
 * plane-size field shift (VDP2_FIELDS_PLSZ_NBG_SHIFT(1)).
 *
 * ### Example
 * @code{.c}
 * slPlaneNbg1(0x0002);
 * @endcode
 */
extern void slPlaneNbg1(uint16_t);
/**
 * Sets the plane size for NBG2. The size argument is a uint16_t. Goes to the internal helper _sgl_plane() with NBG2's
 * plane-size field shift (VDP2_FIELDS_PLSZ_NBG_SHIFT(2)).
 *
 * ### Example
 * @code{.c}
 * slPlaneNbg2(0x0002);
 * @endcode
 */
extern void slPlaneNbg2(uint16_t);
/**
 * Sets the plane size of NBG3 to the given size. Goes to Janus's _sgl_plane() with the VDP2 plane-size shift for NBG3.
 *
 * ### Example
 * @code{.c}
 * slPlaneNbg3(0x0100);
 * @endcode
 */
extern void slPlaneNbg3(uint16_t);
/**
 * Sets the plane size of the RA rotation background to the given size. Goes to Janus's _sgl_plane() with the VDP2
 * plane-size shift for RA.
 *
 * ### Example
 * @code{.c}
 * slPlaneRA(0x0100);
 * @endcode
 */
extern void slPlaneRA(uint16_t);
/**
 * Sets the plane size of the RB rotation background to the given size. Goes to Janus's _sgl_plane() with the VDP2
 * plane-size shift for RB.
 *
 * ### Example
 * @code{.c}
 * slPlaneRB(0x0100);
 * @endcode
 */
extern void slPlaneRB(uint16_t);
/**
 * Pops the current matrix off the matrix stack. Returns true when there was one to pop. Goes to gamemath's
 * fix16_mat43_stack_pop() on libsgl's matrix stack, which starts at level 1 after slInitSystem.
 * @return true when a matrix was popped, false when the stack was already empty.
 *
 * ### Example
 * @code{.c}
 * FIXED x = 0x10000, y = 0x20000, z = 0x30000; // 1.0, 2.0, 3.0
 * slPushMatrix(); slTranslate(x, y, z); slPopMatrix();
 * @endcode
 */
extern bool slPopMatrix(void);
/**
 * Sets the priority byte of a sprite or background register. The signed number names the byte at PRINA's high byte plus
 * the number: -8 to -1 the sprite's registers PRISA to PRISD, and 0 to 5 PRINA to PRIR. Goes to Janus's
 * vdp2_regs_number_byte_bits_set() for the named range.
 *
 * SGL exception: from 6 on, and before -8, the number reaches registers around PRINA, and from 28H on or before -F8H
 * outside the copy; libsgl writes past the field with _sgl_byte_past() to match, which a copy without it misses in 108
 * cases.
 *
 * ### Example
 * @code{.c}
 * slPriority(0, 3);
 * @endcode
 */
extern void slPriority(int16_t, uint16_t);
/**
 * Pushes the current matrix onto the matrix stack. Returns true on success. Goes to gamemath's fix16_mat43_stack_push()
 * on libsgl's matrix stack.
 * @return true when the matrix was pushed; what SGL does when the stack is full is not measured.
 *
 * ### Example
 * @code{.c}
 * slPushMatrix();
 * @endcode
 */
extern bool slPushMatrix(void);
/**
 * Pushes the unit matrix onto the matrix stack. Returns true on success. Goes to gamemath's
 * fix16_mat43_stack_identity_push() on libsgl's matrix stack.
 * @return true when the unit matrix was pushed.
 *
 * ### Example
 * @code{.c}
 * slPushUnitMatrix();
 * @endcode
 */
extern bool slPushUnitMatrix(void);
/**
 * Adds a polygon model to the display list. Returns true on success. Goes to libsgl's internal _sgl_model_add() with
 * shading and depth enabled.
 * @return true when the model was added, false on failure.
 *
 * ### Example
 * @code{.c}
 * extern PDATA model; // the program's own, loaded before
 *
 * slPutPolygon(&model);
 * @endcode
 */
extern bool slPutPolygon(PDATA *);
/**
 * Adds a polygon model to the display list with shading. Returns true on success. Goes to libsgl's internal
 * _sgl_model_add() with shading and depth enabled, the same commands as slPutPolygon.
 * @return true when the model was added, false on failure.
 *
 * ### Example
 * @code{.c}
 * extern PDATA model; // the program's own, loaded before
 * slPutPolygonS(&model);
 * @endcode
 */
extern bool slPutPolygonS(PDATA *);
/**
 * Adds a model with a normal for each vertex to the display list, drawn as slPutPolygon draws it. Each of its polygons
 * drawn with UseGouraud gets 4 colors in slInitGouraud's table, in the entry its ATTR's gstb numbers, from the second
 * argument, the light's direction in the program's axes, and its vertices' normals. slGouraudTblCopy sends the table to
 * VDP1 VRAM.
 *
 * ### Example
 * @code{.c}
 * extern XPDATA xmodel; // the program's own
 * FIXED light[3] = { 0, -0x10000, 0 };
 * slPutPolygonX(&xmodel, light);
 * @endcode
 */
extern void slPutPolygonX(XPDATA *, FIXED *);
/**
 * Gives a pseudorandom number from 0 to 1.0, both ends in, by the generator libsgl's draw list and slSynch step too, so
 * the row a program gets depends on how many slSynch it makes: libgamemath's lcg_unit_next (the C standard's multiplier
 * and increment, 32 bits).
 *
 * @return The number, a 16.16 fixed-point value from 0 to 00010000H.
 *
 * ### Example
 * @code{.c}
 * // 0 to 9, and 10 when slRandom gives 1.0
 * int32_t number = (slRandom() * 10) >> 16;
 * @endcode
 */
extern FIXED slRandom(void);
/**
 * Asks for an SMPC command, by enum SmpcCommand. With the INTBACK going on, SMPC_NO_WAIT sends it before the next
 * frame's INTBACK, after the ones asked for before it, up to 31 at once (Janus's smpc_smc_queue), and SMPC_WAIT is
 * refused; after slIntBackCancel it is sent during the call. SMPC_GETSTS has every INTBACK from then on bring
 * Smpc_Status too, SMPC_GETPER the peripherals alone again, and either starts the INTBACK after slIntBackCancel. The
 * clock changes (SMPC_CKC352 and SMPC_CKC320), SMPC_SETMEM and SMPC_SETTIM are refused.
 *
 * @return True when it was refused, and nothing is sent; false when it was taken.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern uint8_t arg1;
 * extern uint8_t arg2;
 * bool result = slRequestCommand(arg1, arg2);
 * @endcode
 */
extern bool slRequestCommand(uint8_t, uint8_t);
/**
 * Returns an event to the event system. Goes to libsgl's internal _sgl_event_give(), which writes the event at the
 * count's place and nothing else; its works are not given back, an entry still in the list stays linked, and one given
 * back twice is written past MaxEvents.
 *
 * ### Example
 * @code{.c}
 * extern EVENT *ev; // from slGetEvent
 * slReturnEvent(ev);
 * @endcode
 */
extern void slReturnEvent(EVENT *);
/**
 * Returns a work to the work system. Goes to libtask's task_list_memory_block_give(); when that refuses a full stack,
 * SGL writes the work at RemainWork[WorkCount] read as a signed 16-bit index, past the program's RemainWork, and adds
 * one to WorkCount in 16 bits.
 *
 * SGL exception: a work given back past MaxWorks writes past RemainWork and increments WorkCount in 16 bits, where
 * libtask's give refuses a full stack.
 *
 * ### Example
 * @code{.c}
 * extern WORK *wk; // from slGetWork
 * slReturnWork(wk);
 * @endcode
 */
extern void slReturnWork(WORK *);
/**
 * Rotates the current matrix around an arbitrary axis by the given angle. The axis is given as x, y, z in FIXED and the
 * angle in ANGLE. Goes to libsgl's _sgl_sincos() and then gamemath's fix16_mat43_inplace_axis_sincos_rotate() with
 * SGL's sine and each product floored on its own (FIX16_MAT43_SUM_PRODUCTS_16_16).
 *
 * ### Example
 * @code{.c}
 * slRotAX(0x10000, 0, 0, 0x2000); // 45 degrees about x
 * @endcode
 */
extern void slRotAX(FIXED, FIXED, FIXED, ANGLE);
/**
 * Rotates the current matrix around the X axis by the given angle. Goes to libsgl's _sgl_sincos() to get the sine and
 * cosine at SGL's 32768 steps, then to slRotXSC().
 *
 * ### Example
 * @code{.c}
 * slRotX(0x4000); // 90 degrees
 * @endcode
 */
extern void slRotX(ANGLE);
/**
 * Rotates the current matrix around the X axis using pre-computed sine and cosine. Rows 1 and 2 are mixed, row 0 and
 * row 3 untouched. Goes to gamemath's fix16_mat43_inplace_x_sincos_rotate().
 *
 * ### Example
 * @code{.c}
 * FIXED s = 46341, c = 46341; // the sine and the cosine of 45 degrees
 * slRotXSC(s, c);
 * @endcode
 */
extern void slRotXSC(FIXED, FIXED);
/**
 * Rotates the current matrix around the Y axis by the given angle. Goes to libsgl's _sgl_sincos() to get the sine and
 * cosine at SGL's 32768 steps, then to slRotYSC().
 *
 * ### Example
 * @code{.c}
 * slRotY(0x4000); // 90 degrees
 * @endcode
 */
extern void slRotY(ANGLE);
/**
 * Rotates the current matrix around the Y axis using pre-computed sine and cosine. Rows 0 and 2 are mixed, row 1 and
 * row 3 untouched. Goes to gamemath's fix16_mat43_inplace_y_sincos_rotate().
 *
 * ### Example
 * @code{.c}
 * FIXED s = 46341, c = 46341; // the sine and the cosine of 45 degrees
 * slRotYSC(s, c);
 * @endcode
 */
extern void slRotYSC(FIXED, FIXED);
/**
 * Rotates the current matrix around the Z axis by the given angle. Goes to libsgl's _sgl_sincos() to get the sine and
 * cosine at SGL's 32768 steps, then to slRotZSC().
 *
 * ### Example
 * @code{.c}
 * slRotZ(0x4000); // 90 degrees
 * @endcode
 */
extern void slRotZ(ANGLE);
/**
 * Rotates the current matrix around the Z axis using pre-computed sine and cosine. Rows 0 and 1 are mixed, row 2 and
 * row 3 untouched. Goes to gamemath's fix16_mat43_inplace_z_sincos_rotate().
 *
 * ### Example
 * @code{.c}
 * FIXED s = 46341, c = 46341; // the sine and the cosine of 45 degrees
 * slRotZSC(s, c);
 * @endcode
 */
extern void slRotZSC(FIXED, FIXED);
/**
 * Initializes a rotation scroll table at the given address. Sets the VDP2 rotation table address, writes the table
 * header, and initializes each of SGL_RPARA_COUNT rotation tables with the system's width, height and screen distance.
 * Goes to Janus's vdp2_scrn_rotation_table_address_set(), vdp2_scrn_rotation_tables_set() and
 * vdp2_scrn_rotation_table_init().
 *
 * ### Example
 * @code{.c}
 * ROTSCROLL rpara;
 * slRparaInitSet(&rpara);
 * @endcode
 */
extern void slRparaInitSet(ROTSCROLL *);
/**
 * Sets the rotation plane mode in the VDP2's RPMD register from the argument's bits 1 and 0. Goes to Janus's
 * vdp2_regs_field_set() for the RPMD field.
 *
 * SGL exception: RPMD is the argument whole, so a value of 4 gives 0004 rather than being masked to the field's 2 bits;
 * libsgl writes past the field with _sgl_past_field() to match, which a copy without it misses in 15 cases.
 *
 * ### Example
 * @code{.c}
 * slRparaMode(1);
 * @endcode
 */
extern void slRparaMode(uint16_t);
/**
 * Scales the current matrix by the given x, y, z factors. Rows 0 to 2 are scaled, row 3 untouched. Goes to gamemath's
 * fix16_mat43_inplace_scale().
 *
 * ### Example
 * @code{.c}
 * slScale(0x20000, 0x8000, 0x30000); // 2.0, 0.5, 3.0
 * @endcode
 */
extern void slScale(FIXED, FIXED, FIXED);
/**
 * Chooses the VDP2's cycle patterns for the screens of the argument (NBG0ON to NBG3ON) and turns those screens on. Each
 * screen's reads go in the banks its data is in, by the addresses the program gave last: slPageNbg0 to 3 the cells,
 * slMapNbg0 to 3 the map (its first address), slBitMapNbg0 and 1 the bit map. Until they are called, NBG0's and NBG1's
 * data is in VRAM-B1 and NBG2's and NBG3's in VRAM-A0. Goes to Janus's vdp2_access_setup_get(),
 * vdp2_access_halves_place(), vdp2_access_halves_fill(), vdp2_access_cycp_write() and vdp2_regs_field_set().
 * @return false when the screens have a pattern; true when they have none, with nothing written.
 *
 * SGL exception: with VRAM-A or VRAM-B not split, the reads of data in its second half go in that half's cycle pattern
 * register, which the VDP2 doesn't read then, so the screen isn't shown right; vdp2_access_place_data() places them
 * where the VDP2 reads. A copy without the exception misses 4491 cases.
 *
 * SGL exception: a timing where a read was tried and moved on keeps the read's code, which no screen needs; a copy
 * without it misses 854 cases.
 *
 * SGL exception: BGON's low byte is the argument's whole, so its bits 7 and 6 reach BGON's, which are no screen's;
 * libsgl writes past the field with _sgl_past_field() to match, which a copy without it misses in 408 cases.
 *
 * ### Example
 * @code{.c}
 * void *cells = (void *)0x25E60000, *map = (void *)0x25E70000; // both in VRAM-B1
 * void *colors = (void *)0x25F00000;
 * slCharNbg3(COL_TYPE_16, CHAR_SIZE_1x1);
 * slPageNbg3(cells, colors, PNB_1WORD);
 * slMapNbg3(map, map, map, map);
 * if (slScrAutoDisp(NBG3ON)) {
 * 	// no cycle pattern shows the screen: nothing changed
 * }
 * @endcode
 */
extern bool slScrAutoDisp(uint32_t);
/**
 * Converts the current matrix to a screen-plane matrix by taking its inverse and then mirroring the z column. Goes to
 * slInversMatrix(), then gamemath's fix16_screen_plane_mirror_z(), and loads the result back as the current matrix.
 *
 * ### Example
 * @code{.c}
 * slScrMatConv();
 * @endcode
 */
extern void slScrMatConv(void);
/**
 * Writes the current matrix into the rotation table chosen by slCurRpara. Sets the rotation matrix rows and translation
 * from the current matrix, then computes the KAst, dKAst and dKAx ramp coefficients along M02 and M12, the matrix's
 * third column, over the screen width and height. Goes to Janus's vdp2_scrn_rotation_matrix_center_set(), with the
 * translation counted from the center SGL keeps beside the tables (set by slInitSystem and slRparaInitSet) rather than
 * the table's own Cx and Cy, and gamemath's fix16_screen_plane_ramp_calc().
 *
 * SGL exception: at 640 and 704 dots width, SGL's ramp spans half the width and half the height, reaching 511 at the
 * screen's middle, where gamemath's spans the full screen; libsgl halves width and height in those modes to match,
 * which a copy without it misses in 55 of the 198 tables.
 *
 * SGL exception: SGL divides the span first, in 32 bits: q is (|W x| + |H y|) / 511 with each product and the sum kept
 * to 32 bits and read as signed, and KAst, dKAst and dKAx are 64-bit dividends over q, 7FFFFFFF or 80000000 past 32
 * bits and by 0 as the SH-2's division unit gives them (scroll.md, #541).
 *
 * Once slKtableRA or slKtableRB has given the parameter a coefficient table, slScrMatSet takes care of the coefficients
 * too, so the plane shows in perspective (#947). Without K_FIX it writes 512 coefficients at the table's address, in
 * VDP2 VRAM, inside the call: the scales of the plane's depths over the screen, gamemath's
 * fix16_screen_plane_scale_next() in Janus's vdp2_fields_coeff_scale(), 800H bytes, or 400H with 1-word ones (bit 1 of
 * the mode). With K_FIX it writes none and the plane reads slMakeKtable's table: A to F are scaled by a power of two
 * and KAst, dKAst and dKAx are the place of each dot in that table, gamemath's fix16_screen_plane_table_ramp_calc().
 * Called with address 0 and mode 0, slKtableRA and slKtableRB give the plane with no coefficients again.
 *
 * SGL exception: with a coefficient table SGL's depths go by a step rounded down, a scale of 128.0 or more keeps its
 * low bits where Janus's dot is transparent, the numbers in slMakeKtable's table come from a reciprocal rounded first,
 * and KAst counts a table of 1-word coefficients as if they were of 2 words (scroll.c has each one with what a copy
 * without it misses).
 *
 * ### Example
 * @code{.c}
 * slScrMatSet();
 * @endcode
 */
extern void slScrMatSet(void);
/**
 * Sets the scroll position of NBG0 to the given x and y in FIXED. Goes to Janus's vdp2_scrn_scroll_x_set() and
 * vdp2_scrn_scroll_y_set() for NBG0, writing the full 32-bit value including the fraction's low byte.
 *
 * ### Example
 * @code{.c}
 * slScrPosNbg0(0xC8000, 0x400000); // 12.5, 64.0
 * @endcode
 */
extern void slScrPosNbg0(FIXED, FIXED);
/**
 * Sets the scroll position of NBG1 to the given x and y in FIXED. Goes to Janus's vdp2_scrn_scroll_x_set() and
 * vdp2_scrn_scroll_y_set() for NBG1.
 *
 * ### Example
 * @code{.c}
 * slScrPosNbg1(0xC8000, 0x400000); // 12.5, 64.0
 * @endcode
 */
extern void slScrPosNbg1(FIXED, FIXED);
/**
 * Sets the scroll position of NBG2 to the given x and y in FIXED. NBG2 uses whole dots alone: the fraction is discarded
 * by an arithmetic shift. Goes to Janus's vdp2_scrn_scroll_x_set() and vdp2_scrn_scroll_y_set() for NBG2.
 *
 * ### Example
 * @code{.c}
 * slScrPosNbg2(0xC8000, 0x400000); // 12.5, 64.0
 * @endcode
 */
extern void slScrPosNbg2(FIXED, FIXED);
/**
 * Sets the scroll position of NBG3 to the given x and y in FIXED. Goes to Janus's vdp2_scrn_scroll_x_set() and
 * vdp2_scrn_scroll_y_set() for NBG3.
 *
 * ### Example
 * @code{.c}
 * slScrPosNbg3(0xC8000, 0x400000); // 12.5, 64.0
 * @endcode
 */
extern void slScrPosNbg3(FIXED, FIXED);
/**
 * Sets the horizontal and vertical scale factors for NBG0, each given as a FIXED value. Goes to Janus's
 * vdp2_scrn_reduction_x_set() and vdp2_scrn_reduction_y_set() for VDP2_SCRN_NBG0, with the scale converted by
 * vdp2_fields_reduction_step().
 *
 * ### Example
 * @code{.c}
 * slScrScaleNbg0(0x10000, 0x20000);
 * @endcode
 */
extern void slScrScaleNbg0(FIXED, FIXED);
/**
 * Sets the horizontal and vertical scale factors for NBG1, each given as a FIXED value. Goes to Janus's
 * vdp2_scrn_reduction_x_set() and vdp2_scrn_reduction_y_set() for VDP2_SCRN_NBG1, with the scale converted by
 * vdp2_fields_reduction_step().
 *
 * ### Example
 * @code{.c}
 * slScrScaleNbg1(0x10000, 0x10000);
 * @endcode
 */
extern void slScrScaleNbg1(FIXED, FIXED);
/**
 * Enables or disables transparent display for background layers selected by the low five bits of the argument. Goes to
 * Janus's vdp2_scrn_display_get(), vdp2_fields_bgon_tpon() and vdp2_scrn_display_set() on the BGON field.
 *
 * ### Example
 * @code{.c}
 * slScrTransparent(0x1F);
 * @endcode
 *
 * SGL exception: SGL passes the argument's low byte into the high byte of BGON, so bits 7 to 5 of the argument reach
 * bits 15 to 13 of the register, which are no screen's; a copy without that step misses 3 cases.
 */
extern void slScrTransparent(uint16_t);
/**
 * Declared under SGL's name in sl_def.h (the polygon module), taking an uint16_t. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern uint16_t arg1; // the program's own
 * slSetAmbient(arg1);
 * @endcode
 */
extern void slSetAmbient(uint16_t);
/**
 * Sets the depth levels that UseDepth faces get, from near, depth and step. Goes to no library call: it stores the
 * three values in libsgl's own _sgl_depth_limit state.
 *
 * ### Example
 * @code{.c}
 * slSetDepthLimit(0, 4, 5);
 * @endcode
 */
extern void slSetDepthLimit(uint32_t, uint16_t, uint16_t);
/**
 * Writes count Gouraud tables into VDP1 VRAM from number * 8 bytes on before it returns, table i with table[i] at all
 * four corners (libmic3d's model_depth_cue_table), and makes number the table number UseDepth faces add their level to;
 * the table is copied by the call and count isn't kept to 32.
 *
 * ### Example
 * @code{.c}
 * // four levels, nearest first, each an RGB code: bit 15, then 5 bits each of blue, green and red
 * static uint16_t fade[4] = { 0xFFFF, 0xC210, 0xA108, 0x8000 };
 * slSetDepthTbl(fade, 1024, 4); // tables 1024 to 1027, from VDP1 VRAM byte 1024 * 8
 * @endcode
 */
extern void slSetDepthTbl(uint16_t *, uint16_t, uint16_t);
/**
 * Appends an event handler function to the end of the event list and returns the new event. Goes to libtask's
 * task_list_memory_add() on libsgl's event list; when no entry is free and events already exist, it falls back to
 * task_list_memory_link() after taking a past event.
 *
 * @return The newly created event, or NULL when no entry is free and no events exist.
 *
 * ### Example
 * @code{.c}
 * extern void myHandler(void); // the program's own
 * EVENT *ev = slSetEvent(myHandler);
 * @endcode
 *
 * SGL exception: SGL takes a past event and reuses its slot when no entry is free and events already exist, instead of
 * returning NULL; libsgl does the same through _sgl_event_take_past() and task_list_memory_link().
 */
extern EVENT * slSetEvent(void (*) (void));
/**
 * Links an event handler function right after the given event in the event list and returns the new event. Goes to
 * libtask's task_list_memory_add_after() on libsgl's event list; when no entry is free and events already exist, it
 * falls back to task_list_memory_link_after(). Returns NULL and changes nothing when no entry is free and no events
 * exist.
 *
 * @return The newly created event, or NULL when no entry is free and no events exist.
 *
 * ### Example
 * @code{.c}
 * extern void myHandler(void); // the program's own
 * extern EVENT *afterEvent; // from slSetEvent
 * EVENT *ev = slSetEventNext(afterEvent, myHandler);
 * @endcode
 *
 * SGL exception: SGL takes a past event and reuses its slot when no entry is free and events already exist, instead of
 * returning NULL; libsgl does the same through _sgl_event_take_past() and task_list_memory_link_after().
 */
extern EVENT * slSetEventNext(EVENT *, void (*) (void));
/**
 * Declared under SGL's name in sl_def.h (the polygon module), taking an uint16_t. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern uint16_t arg1; // the program's own
 * slSetFlatColor(arg1);
 * @endcode
 */
extern void slSetFlatColor(uint16_t);
/**
 * Makes the 32 colors slPutPolygonX's Gouraud shading takes from one color: each channel of entry i is i + c - 31,
 * where c is the color's, and 0 below that. Bit 15 is 0. slSetGouraudTbl and this one replace each other's.
 *
 * ### Example
 * @code{.c}
 * extern uint16_t arg1; // the program's own
 * slSetGouraudColor(arg1);
 * @endcode
 */
extern void slSetGouraudColor(uint16_t);
/**
 * Makes the program's 32 colors the ones slPutPolygonX's Gouraud shading takes: entry 0 for a normal along the light,
 * entry 31 for one against it. They are taken as they are, bit 15 included, and read when a model is drawn.
 * slSetGouraudColor and this one replace each other's.
 *
 * ### Example
 * @code{.c}
 * extern uint16_t arg1[]; // the program's own
 * slSetGouraudTbl(arg1);
 * @endcode
 */
extern void slSetGouraudTbl(uint16_t *);
/**
 * Writes peripheral port 1's seven data bits (PDR1), with the INTBACK going on or not. They reach the pins once the
 * port is the program's (slSetPortSelect1) and the pins are outputs (slSetPortDir1). Goes to Janus's
 * smpc_port_data_set.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * slSetPortData1(arg1);
 * @endcode
 */
extern void slSetPortData1(uint8_t);
/**
 * Writes peripheral port 2's seven data bits (PDR2), with the INTBACK going on or not. They reach the pins once the
 * port is the program's (slSetPortSelect2) and the pins are outputs (slSetPortDir2). Goes to Janus's
 * smpc_port_data_set.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * slSetPortData2(arg1);
 * @endcode
 */
extern void slSetPortData2(uint8_t);
/**
 * Sets which of peripheral port 1's seven pins are outputs, a 1 bit each (DDR1). It is refused while the INTBACK goes
 * on: slIntBackCancel first. Goes to Janus's smpc_port_direction_set.
 *
 * @return True when it was refused, and nothing written; false when it was done.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * bool result = slSetPortDir1(arg1);
 * @endcode
 */
extern bool slSetPortDir1(uint8_t);
/**
 * Sets which of peripheral port 2's seven pins are outputs, a 1 bit each (DDR2). It is refused while the INTBACK goes
 * on: slIntBackCancel first. Goes to Janus's smpc_port_direction_set.
 *
 * @return True when it was refused, and nothing written; false when it was done.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * bool result = slSetPortDir2(arg1);
 * @endcode
 */
extern bool slSetPortDir2(uint8_t);
/**
 * Lets peripheral port 1's pin latch the VDP2's counters, as a light gun does: SMPC_EXL_ENA turns it on, any other
 * value off (EXLE's bit; port 2's stays). Goes to Janus's smpc_port_latch_set.
 *
 * @return Always false, as SGL's returns 0.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * bool result = slSetPortExt1(arg1);
 * @endcode
 */
extern bool slSetPortExt1(uint8_t);
/**
 * Lets peripheral port 2's pin latch the VDP2's counters, as a light gun does: SMPC_EXL_ENA turns it on, any other
 * value off (EXLE's bit; port 1's stays). Goes to Janus's smpc_port_latch_set.
 *
 * @return Always false, as SGL's returns 0.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * bool result = slSetPortExt2(arg1);
 * @endcode
 */
extern bool slSetPortExt2(uint8_t);
/**
 * Chooses who drives peripheral port 1: SMPC_SH2_DIRECT for the program, any other value for the SMPC (IOSEL's bit;
 * port 2's stays). It is refused while the INTBACK goes on: slIntBackCancel first. Goes to Janus's
 * smpc_port_direct_set.
 *
 * @return True when it was refused, and nothing written; false when it was done.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * bool result = slSetPortSelect1(arg1);
 * @endcode
 */
extern bool slSetPortSelect1(uint8_t);
/**
 * Chooses who drives peripheral port 2: SMPC_SH2_DIRECT for the program, any other value for the SMPC (IOSEL's bit;
 * port 1's stays). It is refused while the INTBACK goes on: slIntBackCancel first. Goes to Janus's
 * smpc_port_direct_set.
 *
 * @return True when it was refused, and nothing written; false when it was done.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t arg1; // the program's own
 * bool result = slSetPortSelect2(arg1);
 * @endcode
 */
extern bool slSetPortSelect2(uint8_t);
/**
 * Sends a sprite's command table to the VDP1 list at the given Z coordinate. Goes to libsgl's internal
 * _sgl_list_sprite_take() to get a command slot, then to sprite_command_table_set() to copy the sprite's words into it;
 * the 16th word, which the VDP1 doesn't read, is not written.
 *
 * @return True when the command slot was taken and the sprite was sent, false when no slot was available.
 *
 * @cost 232 cycles a call, on the native emulator, its cycles and not the console's (sdk/tests/sgl_list_cost.py;
 * docs/decisions.md, "What it costs" of the work area list).
 *
 * ### Example
 * @code{.c}
 * extern SPRITE mySprite; // the program's own
 * slSetSprite(&mySprite, 0x640000);
 * @endcode
 */
extern bool slSetSprite(SPRITE *, FIXED);
/**
 * Declared under SGL's name in sl_def.h (the system module), taking a void (*) (void *) and a void *. libsgl has no
 * body for it yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern void handler(void *);
 * extern uint8_t arg1[];
 * slSlaveFunc(handler, arg1);
 * @endcode
 */
extern void slSlaveFunc(void (*) (void *), void *);
/**
 * Sets the sprite colour calculation condition from the low two bits of the argument. Goes to Janus's
 * vdp2_regs_field_set() on the SPCTL register's SPCCCS field.
 *
 * ### Example
 * @code{.c}
 * slSpriteCCalcCond(1);
 * @endcode
 *
 * SGL exception: SGL shifts the condition four bits left and byte-swaps the result before ORing it into SPCTL, so
 * 0x0008 reaches bit 15, 0x0040 reaches bit 2 and 0x0800 reaches bit 7, while bits 12 to 15 are left nowhere; a copy
 * without that step misses 14 cases.
 */
extern void slSpriteCCalcCond(uint16_t);
/**
 * Sets the sprite colour calculation number from the low three bits of the argument. Goes to Janus's
 * vdp2_regs_field_set() on the SPCTL register's SPCCN field.
 *
 * ### Example
 * @code{.c}
 * slSpriteCCalcNum(1);
 * @endcode
 *
 * SGL exception: SGL ORs the argument with its two bytes swapped, so the rest of its low byte reaches SPCTL's high one
 * and its high byte the low one, touching sprite type and window bits; a copy without that step misses 13 cases.
 */
extern void slSpriteCCalcNum(uint16_t);
/**
 * Waits for the end of a frame, synchronising the display copy to VDP2. Goes to Janus's vdp_frame_wait() on libsgl's
 * frame state. When the internal SynchCount is zero or more, it waits SynchCount + 1 V-blank-ins and returns after the
 * V-blank-out that follows the last; when SynchCount is below zero it returns at once, leaving its list unsent.
 *
 * ### Example
 * @code{.c}
 * slSynch();
 * @endcode
 */
extern void slSynch(void);
/**
 * Turns the display off. Goes to Janus's vdp2_regs_bits_set() to clear the DISP bit of TVMD in the shadow, then
 * vdp2_regs_write_now() to write TVMD to the VDP2 during the call.
 *
 * ### Example
 * @code{.c}
 * slTVOff();
 * @endcode
 */
extern void slTVOff(void);
/**
 * Turns the display on. Goes to Janus's vdp2_tvmd_display_set(), which sets the DISP bit of TVMD in the shadow with no
 * write to the VDP2 during the call.
 *
 * ### Example
 * @code{.c}
 * slTVOn();
 * @endcode
 */
extern void slTVOn(void);
/**
 * Queues one copy of size bytes from src to dst for the next V-blank-in, after the VDP2 registers. Goes to Janus's
 * vdp_dma_xfer_enqueue(), on the frame's transfer list that slInitSystem gives room for 20 copies
 * (vdp_dma_capacity_set()).
 *
 * SGL exception: every copy's write address goes on by 2 bytes (vdp_dma_stride_set(SCU_DMA_STRIDE_2_BYTES)), where
 * Janus's list gives each copy the step its destination needs (scu_dma_write_stride_get()). They differ only off the
 * B-bus: on the console a copy of more than 4 bytes into work RAM-H doesn't arrive whole (#788).
 *
 * @return true when queued; false from the 21st call in a frame on, and for a size of 0, which writes nothing.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t src_buffer[64], dst_buffer[64]; // the program's own
 * bool queued = slTransferEntry(src_buffer, dst_buffer, sizeof(src_buffer));
 * @endcode
 */
extern bool slTransferEntry(void *, void *, uint16_t);
/**
 * Adds a translation to the current transformation matrix by rotating the given offsets through the current rotation
 * and adding them to the current translation. Goes to gamemath's fix16_mat43_inplace_translate().
 *
 * ### Example
 * @code{.c}
 * slTranslate(0x10000, 0x20000, 0x30000);
 * @endcode
 */
extern void slTranslate(FIXED, FIXED, FIXED);
/**
 * Transposes the rotation part of the current matrix in place and zeroes its translation. Goes to gamemath's
 * fix16_mat33_inplace_transpose() and fix16_vec3_zero() on the current matrix.
 *
 * ### Example
 * @code{.c}
 * slTransposeMatrix();
 * @endcode
 */
extern void slTransposeMatrix(void);
/**
 * Resets the rotation part of the given matrix to the identity matrix, leaving its translation unchanged. When the
 * argument is NULL, resets the current matrix's rotation instead. Goes to gamemath's fix16_mat33_identity() through
 * libsgl's _sgl_matrix_from() and _sgl_matrix_to() helpers.
 *
 * ### Example
 * @code{.c}
 * slUnitAngle(NULL);
 * @endcode
 */
extern void slUnitAngle(FIXED (*)[3]);
/**
 * Resets a matrix to the identity matrix. When the argument is NULL, resets the current matrix. Goes to gamemath's
 * fix16_mat43_identity() through libsgl's _sgl_matrix_to() helper.
 *
 * ### Example
 * @code{.c}
 * slUnitMatrix(NULL);
 * @endcode
 */
extern void slUnitMatrix(FIXED (*)[3]);
/**
 * Clears the translation row of a 3×4 matrix while keeping its rotation. When the pointer is NULL it zeroes libsgl's
 * current translation vector instead. Goes to gamemath's fix16_vec3_zero() and fix16_mat43_t helpers through
 * _sgl_matrix_from() and _sgl_matrix_to().
 *
 * ### Example
 * @code{.c}
 * FIXED matrix[4][3] = { { 0x10000, 0, 0 }, { 0, 0x10000, 0 }, { 0, 0, 0x10000 }, { 0, 0, 0 } }; // the identity
 * slUnitTranslate(matrix);
 * @endcode
 */
extern void slUnitTranslate(FIXED (*)[3]);
/**
 * Sets the clipping window for the current frame: left, top, right and bottom, depth as the far limit in whole units,
 * and center_x, center_y as the local centre. Goes to draw_list_work_window_open() and draw_list_work_window_get().
 *
 * @return true when the window was placed, false when a second window already exists for the frame and nothing changed.
 *
 * ### Example
 * @code{.c}
 * slWindow(0, 0, 320, 224, 256, 160, 112);
 * @endcode
 */
extern bool slWindow(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t);
/**
 * Sets the nearest depth that will be drawn for subsequent calls. A level outside SGL_ZDSP_LEVEL_MIN to
 * SGL_ZDSP_LEVEL_MAX has no effect.
 *
 * ### Example
 * @code{.c}
 * slZdspLevel(100);
 * @endcode
 */
extern void slZdspLevel(uint16_t);
/**
 * Sets the zoom mode for a given number. The number names the byte at ZMCTL's high byte + the number, replaced whole: 0
 * its high byte (NBG1's), 1 its low one (NBG0's), Janus's group; from 2 on it is in the registers after ZMCTL, and from
 * 88H on past 11FH. Goes to vdp2's vdp2_regs_number_byte_bits_set() for ZMCTL's own bytes, and to _sgl_byte_past() when
 * the number falls past them.
 *
 * ### Example
 * @code{.c}
 * slZoomMode(0, 1);
 * @endcode
 */
extern void slZoomMode(uint16_t, uint16_t);

#ifdef __cplusplus
}
#endif

#include "sl_def_macros.h"

#endif /* _JANUS_SGL_SL_DEF_H_ */
