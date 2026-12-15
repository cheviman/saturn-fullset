/**
 *    Name:         macro_check.cpp
 *    Description:  libsgl's macros against the behavior spec/sgl/interface.json gives each one, asserted at
 *                  compile time: which field each accessor names, the values the computed ones give
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     15-12-2026 (0.1.1: DEGtoANG's values, #546)
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    C++, because a constant expression can compare the address a macro names with a member's, and a
 *    constexpr object can hold SPR_ATTRIBUTE's initializer. The accessors take a pointer and give an lvalue:
 *    SaturnRingLib's code writes CDC_PLY_SFAD(&ply) = fad and GFS_DIRTBL_TYPE(&tbl) = GFS_DIR_NAME
 *    (srl_sound.hpp, srl_cd.hpp, 796552f), except SND_INI_*, which take the structure: SND_INI_PRG_ADR(init) =
 *    (srl_sound.hpp). Each header's part builds alone with -DCHECK_<HEADER>, or all
 *    of them without any.
 */

#include <stddef.h>

/* CGADDRESS needs the build's polygon count (#258): SaturnRingLib's default. */
#ifndef SGL_MAX_POLYGONS
#define SGL_MAX_POLYGONS 1700
#endif

#include <sgl.h>
#include <sega_cdc.h>
#include <sega_gfs.h>
#include <sega_int.h>
#include <sega_snd.h>
#include <sega_sys.h>
#include <sgl_cpk.h>

#if !defined(CHECK_SGL) && !defined(CHECK_SEGA_CDC) && !defined(CHECK_SGL_CPK) && !defined(CHECK_SEGA_GFS) \
	&& !defined(CHECK_SEGA_INT) && !defined(CHECK_SEGA_SND) && !defined(CHECK_SEGA_SYS) && !defined(CHECK_SL_DEF)
#define CHECK_SGL
#define CHECK_SEGA_CDC
#define CHECK_SGL_CPK
#define CHECK_SEGA_GFS
#define CHECK_SEGA_INT
#define CHECK_SEGA_SND
#define CHECK_SEGA_SYS
#define CHECK_SL_DEF
#endif

/* The bytes of VDP1 VRAM: 512 KB (VDP1 User's Manual ST-013-R3, 2.1, the VRAM's size). */
#define CHECK_VDP1_VRAM_BYTES 0x80000

#ifdef CHECK_SEGA_CDC
static CdcPly check_ply;
static CdcPos check_pos;
static_assert(&CDC_POS_PTYPE(&check_pos) == &check_pos.ptype, "CDC_POS_PTYPE");
static_assert(&CDC_POS_FAD(&check_pos) == &check_pos.pbody.fad, "CDC_POS_FAD");
static_assert(&CDC_POS_TNO(&check_pos) == &check_pos.pbody.trkidx.tno, "CDC_POS_TNO");
static_assert(&CDC_POS_IDX(&check_pos) == &check_pos.pbody.trkidx.idx, "CDC_POS_IDX");
static_assert(&CDC_PLY_START(&check_ply) == &check_ply.start, "CDC_PLY_START");
static_assert(&CDC_PLY_END(&check_ply) == &check_ply.end, "CDC_PLY_END");
static_assert(&CDC_PLY_PMODE(&check_ply) == &check_ply.pmode, "CDC_PLY_PMODE");
static_assert(&CDC_PLY_STYPE(&check_ply) == &check_ply.start.ptype, "CDC_PLY_STYPE");
static_assert(&CDC_PLY_SFAD(&check_ply) == &check_ply.start.pbody.fad, "CDC_PLY_SFAD");
static_assert(&CDC_PLY_STNO(&check_ply) == &check_ply.start.pbody.trkidx.tno, "CDC_PLY_STNO");
static_assert(&CDC_PLY_SIDX(&check_ply) == &check_ply.start.pbody.trkidx.idx, "CDC_PLY_SIDX");
static_assert(&CDC_PLY_ETYPE(&check_ply) == &check_ply.end.ptype, "CDC_PLY_ETYPE");
static_assert(&CDC_PLY_EFAS(&check_ply) == &check_ply.end.pbody.fad, "CDC_PLY_EFAS");
static_assert(&CDC_PLY_ETNO(&check_ply) == &check_ply.end.pbody.trkidx.tno, "CDC_PLY_ETNO");
static_assert(&CDC_PLY_EIDX(&check_ply) == &check_ply.end.pbody.trkidx.idx, "CDC_PLY_EIDX");
#endif

#ifdef CHECK_SGL_CPK
static CpkCreatePara check_cpk;
static_assert(&CPK_PARA_WORK_ADDR(&check_cpk) == &check_cpk.work_addr, "CPK_PARA_WORK_ADDR");
static_assert(&CPK_PARA_WORK_SIZE(&check_cpk) == &check_cpk.work_size, "CPK_PARA_WORK_SIZE");
static_assert(&CPK_PARA_BUF_ADDR(&check_cpk) == &check_cpk.buf_addr, "CPK_PARA_BUF_ADDR");
static_assert(&CPK_PARA_BUF_SIZE(&check_cpk) == &check_cpk.buf_size, "CPK_PARA_BUF_SIZE");
static_assert(&CPK_PARA_PCM_ADDR(&check_cpk) == &check_cpk.pcm_addr, "CPK_PARA_PCM_ADDR");
static_assert(&CPK_PARA_PCM_SIZE(&check_cpk) == &check_cpk.pcm_size, "CPK_PARA_PCM_SIZE");
#endif

#ifdef CHECK_SEGA_GFS
static GfsDirTbl check_dirtbl;
static_assert(&GFS_DIRTBL_TYPE(&check_dirtbl) == &check_dirtbl.type, "GFS_DIRTBL_TYPE");
static_assert(&GFS_DIRTBL_NDIR(&check_dirtbl) == &check_dirtbl.ndir, "GFS_DIRTBL_NDIR");
static_assert(&GFS_DIRTBL_DIRNAME(&check_dirtbl) == &check_dirtbl.dir.dir_n, "GFS_DIRTBL_DIRNAME");
static_assert(GFS_WORK_SIZE(1) == sizeof(GfsMng), "GFS_WORK_SIZE(1)");
static_assert(GFS_WORK_SIZE(4) == sizeof(GfsMng) + 3 * sizeof(GfsFile), "GFS_WORK_SIZE(4)");
#endif

#ifdef CHECK_SEGA_SND
static SndIniDt check_snd;
static_assert(&SND_INI_PRG_ADR(check_snd) == &check_snd.prg_adr, "SND_INI_PRG_ADR");
static_assert(&SND_INI_PRG_SZ(check_snd) == &check_snd.prg_sz, "SND_INI_PRG_SZ");
static_assert(&SND_INI_ARA_ADR(check_snd) == &check_snd.ara_adr, "SND_INI_ARA_ADR");
static_assert(&SND_INI_ARA_SZ(check_snd) == &check_snd.ara_sz, "SND_INI_ARA_SZ");
#endif

#ifdef CHECK_SGL
/* AdjCG(cga, hs, vs, col): cga plus hs * vs * 4 >> col, up to a multiple of 32, within VDP1 VRAM. */
static_assert(AdjCG(0, 8, 8, 0) == 256, "AdjCG: an 8 by 8 texture at shift 0 is 256 bytes");
static_assert(AdjCG(0, 8, 8, 1) == 128, "AdjCG: shift 1 halves it");
static_assert(AdjCG(32, 3, 1, 1) == 64, "AdjCG: 32 + 6 rounded up to 64");
static_assert(AdjCG(64, 4, 2, 0) == 96, "AdjCG: 64 + 32, already a multiple of 32");
static_assert(AdjCG(CHECK_VDP1_VRAM_BYTES - 32, 8, 8, 0) == CHECK_VDP1_VRAM_BYTES - 32 + 256,
	"AdjCG: the sum may pass VDP1 VRAM's end, only the size is reduced (#258)");
static_assert(AdjCG(0, 512, 512, 0) == 0, "AdjCG: a size of 1 MB is 0 modulo 512 KB");
static_assert(AdjCG(64, 512, 260, 0) == 64 + (512 * 260 * 4) % CHECK_VDP1_VRAM_BYTES, "AdjCG: the size modulo 512 KB");
/* SaturnRingLib's default of 1700 polygons gives 109184 (interface.json, #258). */
static_assert(SGL_MAX_POLYGONS != 1700 || CGADDRESS == 109184, "CGADDRESS for 1700 polygons");
#endif

#ifdef CHECK_SEGA_SYS
void check_sys(void) { SYS_CHGSCUIM(0xFFFFFFFF, 0); }
#endif

#ifdef CHECK_SEGA_INT
void check_int(void) { INT_ChgMsk(INT_MSK_NULL, INT_MSK_DSP); }
#endif

#ifdef CHECK_SL_DEF
static_assert(NULL == nullptr, "NULL");
/* d's bits 30 and 31 into atrb's bits 6 and 7; dir keeps d's bits 0 to 5 and 8 to 11. a has neither bit 6
 * nor 7 here: whether a's own bits 6 and 7 stay is not what interface.json's sentence settles. */
constexpr SPR_ATTR check_attr = SPR_ATTRIBUTE(5, 6, 7, 0x0010, 0xC000FFFF);
static_assert(check_attr.texno == 5 && check_attr.colno == 6 && check_attr.gstb == 7, "SPR_ATTRIBUTE: t, c, g");
static_assert(check_attr.atrb == 0x00D0, "SPR_ATTRIBUTE: atrb takes d's bits 30 and 31 as bits 6 and 7");
static_assert(check_attr.dir == 0x0F3F, "SPR_ATTRIBUTE: dir keeps bits 0 to 5 and 8 to 11");
constexpr SPR_ATTR check_attr_low = SPR_ATTRIBUTE(1, 2, 3, 0x0004, 0x40000012);
static_assert(check_attr_low.atrb == 0x0044 && check_attr_low.dir == 0x0012, "SPR_ATTRIBUTE: bit 30 alone");
SPR_ATTR check_attr_runtime(uint16_t t, uint32_t d) { return SPR_ATTRIBUTE(t, 0, 0, 0, d); }
/* DEGtoANG (#546): d * 65536 / 360 in double, cut toward zero, an ANGLE. 60 is 10922.67, 120 21845.33, -0.5 -91.02
 * and 1 (an int) 182.04; 179.99 is 32766.18, the last whole degree's neighbour ANGLE holds. */
static_assert(DEGtoANG(60.0) == 10922 && DEGtoANG(120.0) == 21845 && DEGtoANG(90) == 16384, "DEGtoANG: cut");
static_assert(DEGtoANG(-0.5) == -91 && DEGtoANG(1) == 182 && DEGtoANG(179.99) == 32766, "DEGtoANG: toward zero");
static_assert(DEGtoANG(60.0f) == 10922, "DEGtoANG: a float worked out in double");
static_assert(sizeof(DEGtoANG(1)) == sizeof(ANGLE) && (ANGLE)-1 < 0, "DEGtoANG: an ANGLE");
constexpr ANGLE check_deg = DEGtoANG(45.0);
static_assert(check_deg == 8192, "DEGtoANG: a constant expression");
void check_sl_def(void)
{
	slBMPaletteNbg0(1);
	slBMPaletteNbg1(2);
	slBMPaletteRbg0(3);
	slZoomModeNbg0(ZOOM_HALF);
	slZoomModeNbg1(ZOOM_QUARTER);
	bool status = slGetStatus();
	bool on = slSoundOnWait();
	bool off = slSoundOffWait();
	(void)status;
	(void)on;
	(void)off;
}
#endif
