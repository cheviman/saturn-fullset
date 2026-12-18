/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_MAP_H_
#define _JANUS_VDP2_MAP_H_

/// @file
/// @brief VDP2 I/O register map: register offsets, the register shadow type, and register-level access.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if !defined(__cplusplus)
#include <gamemath/fix16/fix16_vec2.h>
#include <gamemath/int16.h>
#endif /* !__cplusplus */

/// @addtogroup MEMORY_MAP
/// @defgroup MEMORY_MAP_VDP2_IO_REGISTERS VDP2 I/O
/// @ingroup MEMORY_MAP
/// @{


/// @brief TV screen mode (read allowed): VDP2(TVMD), 0x25F80000 (180000H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define TVMD   0x0000UL
/// @brief External signal enable (read allowed): VDP2(EXTEN), 0x25F80002 (180002H in the VDP2).
/// @details Bits: EXLTEN 9, EXSYEN 8, DASEL 1, EXBGEN 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define EXTEN  0x0002UL
/// @brief Screen status (read only): VDP2(TVSTAT), 0x25F80004 (180004H in the VDP2).
/// @details Bits: EXLTFG 9, EXSYFG 8, VBLANK 3, HBLANK 2, ODD 1, PAL 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define TVSTAT 0x0004UL
/// @brief VRAM size (read allowed): VDP2(VRSIZE), 0x25F80006 (180006H in the VDP2).
/// @details Bits: VRAMSZ 15, VER3-VER0 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define VRSIZE 0x0006UL
/// @brief H counter (read only): VDP2(HCNT), 0x25F80008 (180008H in the VDP2).
/// @details Bits: HCT9-HCT0 9-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define HCNT   0x0008UL
/// @brief V counter (read only): VDP2(VCNT), 0x25F8000A (18000AH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define VCNT   0x000AUL
/// @brief RAM control (read allowed): VDP2(RAMCTL), 0x25F8000E (18000EH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define RAMCTL 0x000EUL
/// @brief VRAM cycle pattern (bank A0), T0-T3: VDP2(CYCA0L), 0x25F80010 (180010H in the VDP2).
/// @details Bits: VCP0A03-VCP0A00 15-12, VCP1A03-VCP1A00 11-8, VCP2A03-VCP2A00 7-4, VCP3A03-VCP3A00 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCA0L 0x0010UL
/// @brief VRAM cycle pattern (bank A0), T4-T7: VDP2(CYCA0U), 0x25F80012 (180012H in the VDP2).
/// @details Bits: VCP4A03-VCP4A00 15-12, VCP5A03-VCP5A00 11-8, VCP6A03-VCP6A00 7-4, VCP7A03-VCP7A00 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCA0U 0x0012UL
/// @brief VRAM cycle pattern (bank A1), T0-T3: VDP2(CYCA1L), 0x25F80014 (180014H in the VDP2).
/// @details Bits: VCP0A13-VCP0A10 15-12, VCP1A13-VCP1A10 11-8, VCP2A13-VCP2A10 7-4, VCP3A13-VCP3A10 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCA1L 0x0014UL
/// @brief VRAM cycle pattern (bank A1), T4-T7: VDP2(CYCA1U), 0x25F80016 (180016H in the VDP2).
/// @details Bits: VCP4A13-VCP4A10 15-12, VCP5A13-VCP5A10 11-8, VCP6A13-VCP6A10 7-4, VCP7A13-VCP7A10 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCA1U 0x0016UL
/// @brief VRAM cycle pattern (bank B0), T0-T3: VDP2(CYCB0L), 0x25F80018 (180018H in the VDP2).
/// @details Bits: VCP0B03-VCP0B00 15-12, VCP1B03-VCP1B00 11-8, VCP2B03-VCP2B00 7-4, VCP3B03-VCP3B00 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCB0L 0x0018UL
/// @brief VRAM cycle pattern (bank B0), T4-T7: VDP2(CYCB0U), 0x25F8001A (18001AH in the VDP2).
/// @details Bits: VCP4B03-VCP4B00 15-12, VCP5B03-VCP5B00 11-8, VCP6B03-VCP6B00 7-4, VCP7B03-VCP7B00 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCB0U 0x001AUL
/// @brief VRAM cycle pattern (bank B1), T0-T3: VDP2(CYCB1L), 0x25F8001C (18001CH in the VDP2).
/// @details Bits: VCP0B13-VCP0B10 15-12, VCP1B13-VCP1B10 11-8, VCP2B13-VCP2B10 7-4, VCP3B13-VCP3B10 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCB1L 0x001CUL
/// @brief VRAM cycle pattern (bank B1), T4-T7: VDP2(CYCB1U), 0x25F8001E (18001EH in the VDP2).
/// @details Bits: VCP4B13-VCP4B10 15-12, VCP5B13-VCP5B10 11-8, VCP6B13-VCP6B10 7-4, VCP7B13-VCP7B10 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CYCB1U 0x001EUL
/// @brief Screen display enable: VDP2(BGON), 0x25F80020 (180020H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define BGON   0x0020UL
/// @brief Mosaic control: VDP2(MZCTL), 0x25F80022 (180022H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MZCTL  0x0022UL
/// @brief Special function code select: VDP2(SFSEL), 0x25F80024 (180024H in the VDP2).
/// @details Bits: R0SFCS 4, N3SFCS 3, N2SFCS 2, N1SFCS 1, N0SFCS 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SFSEL  0x0024UL
/// @brief Special function code: VDP2(SFCODE), 0x25F80026 (180026H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SFCODE 0x0026UL
/// @brief Character control (NBG0, NBG1): VDP2(CHCTLA), 0x25F80028 (180028H in the VDP2).
/// @details Bits: N1CHCN1-N1CHCN0 13-12, N1BMSZ1-N1BMSZ0 11-10, N1BMEN 9, N1CHSZ 8, N0CHCN2-N0CHCN0 6-4, N0BMSZ1-N0BMSZ0 3-2, N0BMEN 1, N0CHSZ 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CHCTLA 0x0028UL
/// @brief Character control (NBG2, NBG3, RBG0): VDP2(CHCTLB), 0x25F8002A (18002AH in the VDP2).
/// @details Bits: R0CHCN2-R0CHCN0 14-12, R0BMSZ 10, R0BMEN 9, R0CHSZ 8, N3CHCN 5, N3CHSZ 4, N2CHCN 1, N2CHSZ 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CHCTLB 0x002AUL
/// @brief Bitmap palette number (NBG0, NBG1): VDP2(BMPNA), 0x25F8002C (18002CH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define BMPNA  0x002CUL
/// @brief Bitmap palette number (RBG0): VDP2(BMPNB), 0x25F8002E (18002EH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define BMPNB  0x002EUL
/// @brief Pattern name control (NBG0): VDP2(PNCN0), 0x25F80030 (180030H in the VDP2).
/// @details Bits: N0PNB 15, N0CNSM 14, N0SPR 9, N0SCC 8, N0SPLT6-N0SPLT4 7-5, N0SCN4-N0SCN0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PNCN0  0x0030UL
/// @brief Pattern name control (NBG1): VDP2(PNCN1), 0x25F80032 (180032H in the VDP2).
/// @details Bits: N1PNB 15, N1CNSM 14, N1SPR 9, N1SCC 8, N1SPLT6-N1SPLT4 7-5, N1SCN4-N1SCN0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PNCN1  0x0032UL
/// @brief Pattern name control (NBG2): VDP2(PNCN2), 0x25F80034 (180034H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PNCN2  0x0034UL
/// @brief Pattern name control (NBG3): VDP2(PNCN3), 0x25F80036 (180036H in the VDP2).
/// @details Bits: N3PNB 15, N3CNSM 14, N3SPR 9, N3SCC 8, N3SPLT6-N3SPLT4 7-5, N3SCN4-N3SCN0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PNCN3  0x0036UL
/// @brief Pattern name control (RBG0): VDP2(PNCR), 0x25F80038 (180038H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PNCR   0x0038UL
/// @brief Plane size: VDP2(PLSZ), 0x25F8003A (18003AH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PLSZ   0x003AUL
/// @brief Map offset (NBG0-NBG3): VDP2(MPOFN), 0x25F8003C (18003CH in the VDP2).
/// @details Bits: N3MP8-N3MP6 14-12, N2MP8-N2MP6 10-8, N1MP8-N1MP6 6-4, N0MP8-N0MP6 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPOFN  0x003CUL
/// @brief Map offset (rotation parameters A, B): VDP2(MPOFR), 0x25F8003E (18003EH in the VDP2).
/// @details Bits: RBMP8-RBMP6 6-4, RAMP8-RAMP6 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPOFR  0x003EUL
/// @brief Map (NBG0, planes A, B): VDP2(MPABN0), 0x25F80040 (180040H in the VDP2).
/// @details Bits: N0MPB5-N0MPB0 13-8, N0MPA5-N0MPA0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPABN0 0x0040UL
/// @brief Map (NBG0, planes C, D): VDP2(MPCDN0), 0x25F80042 (180042H in the VDP2).
/// @details Bits: N0MPD5-N0MPD0 13-8, N0MPC5-N0MPC0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPCDN0 0x0042UL
/// @brief Map (NBG1, planes A, B): VDP2(MPABN1), 0x25F80044 (180044H in the VDP2).
/// @details Bits: N1MPB5-N1MPB0 13-8, N1MPA5-N1MPA0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPABN1 0x0044UL
/// @brief Map (NBG1, planes C, D): VDP2(MPCDN1), 0x25F80046 (180046H in the VDP2).
/// @details Bits: N1MPD5-N1MPD0 13-8, N1MPC5-N1MPC0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPCDN1 0x0046UL
/// @brief Map (NBG2, planes A, B): VDP2(MPABN2), 0x25F80048 (180048H in the VDP2).
/// @details Bits: N2MPB5-N2MPB0 13-8, N2MPA5-N2MPA0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPABN2 0x0048UL
/// @brief Map (NBG2, planes C, D): VDP2(MPCDN2), 0x25F8004A (18004AH in the VDP2).
/// @details Bits: N2MPD5-N2MPD0 13-8, N2MPC5-N2MPC0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPCDN2 0x004AUL
/// @brief Map (NBG3, planes A, B): VDP2(MPABN3), 0x25F8004C (18004CH in the VDP2).
/// @details Bits: N3MPB5-N3MPB0 13-8, N3MPA5-N3MPA0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPABN3 0x004CUL
/// @brief Map (NBG3, planes C, D): VDP2(MPCDN3), 0x25F8004E (18004EH in the VDP2).
/// @details Bits: N3MPD5-N3MPD0 13-8, N3MPC5-N3MPC0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPCDN3 0x004EUL
/// @brief Map (rotation parameter A, planes A, B): VDP2(MPABRA), 0x25F80050 (180050H in the VDP2).
/// @details Bits: RAMPB5-RAMPB0 13-8, RAMPA5-RAMPA0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPABRA 0x0050UL
/// @brief Map (rotation parameter A, planes C, D): VDP2(MPCDRA), 0x25F80052 (180052H in the VDP2).
/// @details Bits: RAMPD5-RAMPD0 13-8, RAMPC5-RAMPC0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPCDRA 0x0052UL
/// @brief Map (rotation parameter A, planes E, F): VDP2(MPEFRA), 0x25F80054 (180054H in the VDP2).
/// @details Bits: RAMPF5-RAMPF0 13-8, RAMPE5-RAMPE0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPEFRA 0x0054UL
/// @brief Map (rotation parameter A, planes G, H): VDP2(MPGHRA), 0x25F80056 (180056H in the VDP2).
/// @details Bits: RAMPH5-RAMPH0 13-8, RAMPG5-RAMPG0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPGHRA 0x0056UL
/// @brief Map (rotation parameter A, planes I, J): VDP2(MPIJRA), 0x25F80058 (180058H in the VDP2).
/// @details Bits: RAMPJ5-RAMPJ0 13-8, RAMPI5-RAMPI0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPIJRA 0x0058UL
/// @brief Map (rotation parameter A, planes K, L): VDP2(MPKLRA), 0x25F8005A (18005AH in the VDP2).
/// @details Bits: RAMPL5-RAMPL0 13-8, RAMPK5-RAMPK0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPKLRA 0x005AUL
/// @brief Map (rotation parameter A, planes M, N): VDP2(MPMNRA), 0x25F8005C (18005CH in the VDP2).
/// @details Bits: RAMPN5-RAMPN0 13-8, RAMPM5-RAMPM0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPMNRA 0x005CUL
/// @brief Map (rotation parameter A, planes O, P): VDP2(MPOPRA), 0x25F8005E (18005EH in the VDP2).
/// @details Bits: RAMPP5-RAMPP0 13-8, RAMPO5-RAMPO0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPOPRA 0x005EUL
/// @brief Map (rotation parameter B, planes A, B): VDP2(MPABRB), 0x25F80060 (180060H in the VDP2).
/// @details Bits: RBMPB5-RBMPB0 13-8, RBMPA5-RBMPA0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPABRB 0x0060UL
/// @brief Map (rotation parameter B, planes C, D): VDP2(MPCDRB), 0x25F80062 (180062H in the VDP2).
/// @details Bits: RBMPD5-RBMPD0 13-8, RBMPC5-RBMPC0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPCDRB 0x0062UL
/// @brief Map (rotation parameter B, planes E, F): VDP2(MPEFRB), 0x25F80064 (180064H in the VDP2).
/// @details Bits: RBMPF5-RBMPF0 13-8, RBMPE5-RBMPE0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPEFRB 0x0064UL
/// @brief Map (rotation parameter B, planes G, H): VDP2(MPGHRB), 0x25F80066 (180066H in the VDP2).
/// @details Bits: RBMPH5-RBMPH0 13-8, RBMPG5-RBMPG0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPGHRB 0x0066UL
/// @brief Map (rotation parameter B, planes I, J): VDP2(MPIJRB), 0x25F80068 (180068H in the VDP2).
/// @details Bits: RBMPJ5-RBMPJ0 13-8, RBMPI5-RBMPI0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPIJRB 0x0068UL
/// @brief Map (rotation parameter B, planes K, L): VDP2(MPKLRB), 0x25F8006A (18006AH in the VDP2).
/// @details Bits: RBMPL5-RBMPL0 13-8, RBMPK5-RBMPK0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPKLRB 0x006AUL
/// @brief Map (rotation parameter B, planes M, N): VDP2(MPMNRB), 0x25F8006C (18006CH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPMNRB 0x006CUL
/// @brief Map (rotation parameter B, planes O, P): VDP2(MPOPRB), 0x25F8006E (18006EH in the VDP2).
/// @details Bits: RBMPP5-RBMPP0 13-8, RBMPO5-RBMPO0 5-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define MPOPRB 0x006EUL
/// @brief Screen scroll value (NBG0, horizontal integer part): VDP2(SCXIN0), 0x25F80070 (180070H in the VDP2).
/// @details Bits: N0SCXI10-N0SCXI0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCXIN0 0x0070UL
/// @brief Screen scroll value (NBG0, horizontal fractional part): VDP2(SCXDN0), 0x25F80072 (180072H in the VDP2).
/// @details Bits: N0SCXD1-N0SCXD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCXDN0 0x0072UL
/// @brief Screen scroll value (NBG0, vertical integer part): VDP2(SCYIN0), 0x25F80074 (180074H in the VDP2).
/// @details Bits: N0SCYI10-N0SCYI0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCYIN0 0x0074UL
/// @brief Screen scroll value (NBG0, vertical fractional part): VDP2(SCYDN0), 0x25F80076 (180076H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCYDN0 0x0076UL
/// @brief Coordinate increment (NBG0, horizontal integer part): VDP2(ZMXIN0), 0x25F80078 (180078H in the VDP2).
/// @details Bits: N0ZMXI2-N0ZMXI0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMXIN0 0x0078UL
/// @brief Coordinate increment (NBG0, horizontal fractional part): VDP2(ZMXDN0), 0x25F8007A (18007AH in the VDP2).
/// @details Bits: N0ZMXD1-N0ZMXD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMXDN0 0x007AUL
/// @brief Coordinate increment (NBG0, vertical integer part): VDP2(ZMYIN0), 0x25F8007C (18007CH in the VDP2).
/// @details Bits: N0ZMYI2-N0ZMYI0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMYIN0 0x007CUL
/// @brief Coordinate increment (NBG0, vertical fractional part): VDP2(ZMYDN0), 0x25F8007E (18007EH in the VDP2).
/// @details Bits: N0ZMYD1-N0ZMYD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMYDN0 0x007EUL
/// @brief Screen scroll value (NBG1, horizontal integer part): VDP2(SCXIN1), 0x25F80080 (180080H in the VDP2).
/// @details Bits: N1SCXI10-N1SCXI0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCXIN1 0x0080UL
/// @brief Screen scroll value (NBG1, horizontal fractional part): VDP2(SCXDN1), 0x25F80082 (180082H in the VDP2).
/// @details Bits: N1SCXD1-N1SCXD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCXDN1 0x0082UL
/// @brief Screen scroll value (NBG1, vertical integer part): VDP2(SCYIN1), 0x25F80084 (180084H in the VDP2).
/// @details Bits: N1SCYI10-N1SCYI0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCYIN1 0x0084UL
/// @brief Screen scroll value (NBG1, vertical fractional part): VDP2(SCYDN1), 0x25F80086 (180086H in the VDP2).
/// @details Bits: N1SCYD1-N1SCYD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCYDN1 0x0086UL
/// @brief Coordinate increment (NBG1, horizontal integer part): VDP2(ZMXIN1), 0x25F80088 (180088H in the VDP2).
/// @details Bits: N1ZMXI2-N1ZMXI0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMXIN1 0x0088UL
/// @brief Coordinate increment (NBG1, horizontal fractional part): VDP2(ZMXDN1), 0x25F8008A (18008AH in the VDP2).
/// @details Bits: N1ZMXD1-N1ZMXD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMXDN1 0x008AUL
/// @brief Coordinate increment (NBG1, vertical integer part): VDP2(ZMYIN1), 0x25F8008C (18008CH in the VDP2).
/// @details Bits: N1ZMYI2-N1ZMYI0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMYIN1 0x008CUL
/// @brief Coordinate increment (NBG1, vertical fractional part): VDP2(ZMYDN1), 0x25F8008E (18008EH in the VDP2).
/// @details Bits: N1ZMYD1-N1ZMYD8 15-8.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMYDN1 0x008EUL
/// @brief Screen scroll value (NBG2, horizontal): VDP2(SCXN2), 0x25F80090 (180090H in the VDP2).
/// @details Bits: N2SCX10-N2SCX0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCXN2  0x0090UL
/// @brief Screen scroll value (NBG2, vertical): VDP2(SCYN2), 0x25F80092 (180092H in the VDP2).
/// @details Bits: N2SCY10-N2SCY0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCYN2  0x0092UL
/// @brief Screen scroll value (NBG3, horizontal): VDP2(SCXN3), 0x25F80094 (180094H in the VDP2).
/// @details Bits: N3SCX10-N3SCX0 10-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCXN3  0x0094UL
/// @brief Screen scroll value (NBG3, vertical): VDP2(SCYN3), 0x25F80096 (180096H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCYN3  0x0096UL
/// @brief Reduction enable: VDP2(ZMCTL), 0x25F80098 (180098H in the VDP2).
/// @details Bits: N1ZMQT 9, N1ZMHF 8, N0ZMQT 1, N0ZMHF 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ZMCTL  0x0098UL
/// @brief Line and vertical cell scroll control (NBG0, NBG1): VDP2(SCRCTL), 0x25F8009A (18009AH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SCRCTL 0x009AUL
/// @brief Vertical cell scroll table address (NBG0, NBG1), upper: VDP2(VCSTAU), 0x25F8009C (18009CH in the VDP2).
/// @details Bits: VCSTA18-VCSTA16 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define VCSTAU 0x009CUL
/// @brief Vertical cell scroll table address (NBG0, NBG1), lower: VDP2(VCSTAL), 0x25F8009E (18009EH in the VDP2).
/// @details Bits: VCSTA15-VCSTA1 15-1.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define VCSTAL 0x009EUL
/// @brief Line scroll table address (NBG0), upper: VDP2(LSTA0U), 0x25F800A0 (1800A0H in the VDP2).
/// @details Bits: N0LSTA18-N0LSTA16 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LSTA0U 0x00A0UL
/// @brief Line scroll table address (NBG0), lower: VDP2(LSTA0L), 0x25F800A2 (1800A2H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LSTA0L 0x00A2UL
/// @brief Line scroll table address (NBG1), upper: VDP2(LSTA1U), 0x25F800A4 (1800A4H in the VDP2).
/// @details Bits: N1LSTA18-N1LSTA16 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LSTA1U 0x00A4UL
/// @brief Line scroll table address (NBG1), lower: VDP2(LSTA1L), 0x25F800A6 (1800A6H in the VDP2).
/// @details Bits: N1LSTA15-N1LSTA1 15-1.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LSTA1L 0x00A6UL
/// @brief Line color screen table address, upper: VDP2(LCTAU), 0x25F800A8 (1800A8H in the VDP2).
/// @details Bits: LCCLMD 15, LCTA18-LCTA16 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LCTAU  0x00A8UL
/// @brief Line color screen table address, lower: VDP2(LCTAL), 0x25F800AA (1800AAH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LCTAL  0x00AAUL
/// @brief Back screen table address, upper: VDP2(BKTAU), 0x25F800AC (1800ACH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define BKTAU  0x00ACUL
/// @brief Back screen table address, lower: VDP2(BKTAL), 0x25F800AE (1800AEH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define BKTAL  0x00AEUL
/// @brief Rotation parameter mode: VDP2(RPMD), 0x25F800B0 (1800B0H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define RPMD   0x00B0UL
/// @brief Rotation parameter read control: VDP2(RPRCTL), 0x25F800B2 (1800B2H in the VDP2).
/// @details Bits: RBKASTRE 10, RBYSTRE 9, RBXSTRE 8, RAKASTRE 2, RAYSTRE 1, RAXSTRE 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define RPRCTL 0x00B2UL
/// @brief Coefficient table control: VDP2(KTCTL), 0x25F800B4 (1800B4H in the VDP2).
/// @details Bits: RBKLCE 12, RBKMD1-RBKMD0 11-10, RBKDBS 9, RBKTE 8, RAKLCE 4, RAKMD1-RAKMD0 3-2, RAKDBS 1, RAKTE 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define KTCTL  0x00B4UL
/// @brief Coefficient table address offset (rotation parameters A, B): VDP2(KTAOF), 0x25F800B6 (1800B6H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define KTAOF  0x00B6UL
/// @brief Screen over pattern name (rotation parameter A): VDP2(OVPNRA), 0x25F800B8 (1800B8H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define OVPNRA 0x00B8UL
/// @brief Screen over pattern name (rotation parameter B): VDP2(OVPNRB), 0x25F800BA (1800BAH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define OVPNRB 0x00BAUL
/// @brief Rotation parameter table address (rotation parameters A, B), upper: VDP2(RPTAU), 0x25F800BC (1800BCH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define RPTAU  0x00BCUL
/// @brief Rotation parameter table address (rotation parameters A, B), lower: VDP2(RPTAL), 0x25F800BE (1800BEH in the VDP2).
/// @details Bits: RPTA15-RPTA1 15-1.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define RPTAL  0x00BEUL
/// @brief Window position (W0, horizontal start point): VDP2(WPSX0), 0x25F800C0 (1800C0H in the VDP2).
/// @details Bits: W0SX9-W0SX0 9-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPSX0  0x00C0UL
/// @brief Window position (W0, vertical start point): VDP2(WPSY0), 0x25F800C2 (1800C2H in the VDP2).
/// @details Bits: W0SY8-W0SY0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPSY0  0x00C2UL
/// @brief Window position (W0, horizontal end point): VDP2(WPEX0), 0x25F800C4 (1800C4H in the VDP2).
/// @details Bits: W0EX9-W0EX0 9-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPEX0  0x00C4UL
/// @brief Window position (W0, vertical end point): VDP2(WPEY0), 0x25F800C6 (1800C6H in the VDP2).
/// @details Bits: W0EY8-W0EY0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPEY0  0x00C6UL
/// @brief Window position (W1, horizontal start point): VDP2(WPSX1), 0x25F800C8 (1800C8H in the VDP2).
/// @details Bits: W1SX9-W1SX0 9-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPSX1  0x00C8UL
/// @brief Window position (W1, vertical start point): VDP2(WPSY1), 0x25F800CA (1800CAH in the VDP2).
/// @details Bits: W1SY8-W1SY0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPSY1  0x00CAUL
/// @brief Window position (W1, horizontal end point): VDP2(WPEX1), 0x25F800CC (1800CCH in the VDP2).
/// @details Bits: W1EX9-W1EX0 9-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPEX1  0x00CCUL
/// @brief Window position (W1, vertical end point): VDP2(WPEY1), 0x25F800CE (1800CEH in the VDP2).
/// @details Bits: W1EY8-W1EY0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WPEY1  0x00CEUL
/// @brief Window control (NBG0, NBG1): VDP2(WCTLA), 0x25F800D0 (1800D0H in the VDP2).
/// @details Bits: N1LOG 15, N1SWE 13, N1SWA 12, N1W1E 11, N1W1A 10, N1W0E 9, N1W0A 8, N0LOG 7, N0SWE 5, N0SWA 4, N0W1E 3, N0W1A 2, N0W0E 1, N0W0A 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WCTLA  0x00D0UL
/// @brief Window control (NBG2, NBG3): VDP2(WCTLB), 0x25F800D2 (1800D2H in the VDP2).
/// @details Bits: N3LOG 15, N3SWE 13, N3SWA 12, N3W1E 11, N3W1A 10, N3W0E 9, N3W0A 8, N2LOG 7, N2SWE 5, N2SWA 4, N2W1E 3, N2W1A 2, N2W0E 1, N2W0A 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WCTLB  0x00D2UL
/// @brief Window control (RBG0, sprite): VDP2(WCTLC), 0x25F800D4 (1800D4H in the VDP2).
/// @details Bits: SPLOG 15, SPSWE 13, SPSWA 12, SPW1E 11, SPW1A 10, SPW0E 9, SPW0A 8, R0LOG 7, R0SWE 5, R0SWA 4, R0W1E 3, R0W1A 2, R0W0E 1, R0W0A 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WCTLC  0x00D4UL
/// @brief Window control (parameter window, color calculation window): VDP2(WCTLD), 0x25F800D6 (1800D6H in the VDP2).
/// @details Bits: CCLOG 15, CCSWE 13, CCSWA 12, CCW1E 11, CCW1A 10, CCW0E 9, CCW0A 8, RPLOG 7, RPW1E 3, RPW1A 2, RPW0E 1, RPW0A 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define WCTLD  0x00D6UL
/// @brief Line window table address (W0), upper: VDP2(LWTA0U), 0x25F800D8 (1800D8H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LWTA0U 0x00D8UL
/// @brief Line window table address (W0), lower: VDP2(LWTA0L), 0x25F800DA (1800DAH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LWTA0L 0x00DAUL
/// @brief Line window table address (W1), upper: VDP2(LWTA1U), 0x25F800DC (1800DCH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LWTA1U 0x00DCUL
/// @brief Line window table address (W1), lower: VDP2(LWTA1L), 0x25F800DE (1800DEH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LWTA1L 0x00DEUL
/// @brief Sprite control: VDP2(SPCTL), 0x25F800E0 (1800E0H in the VDP2).
/// @details Bits: SPCCCS1-SPCCCS0 13-12, SPCCN2-SPCCN0 10-8, SPCLMD 5, SPWINEN 4, SPTYPE3-SPTYPE0 3-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SPCTL  0x00E0UL
/// @brief Shadow control: VDP2(SDCTL), 0x25F800E2 (1800E2H in the VDP2).
/// @details Bits: TPSDSL 8, BKSDEN 5, R0SDEN 4, N3SDEN 3, N2SDEN 2, N1SDEN 1, N0SDEN 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SDCTL  0x00E2UL
/// @brief Color RAM address offset (NBG0-NBG3): VDP2(CRAOFA), 0x25F800E4 (1800E4H in the VDP2).
/// @details Bits: N3CAOS2-N3CAOS0 14-12, N2CAOS2-N2CAOS0 10-8, N1CAOS2-N1CAOS0 6-4, N0CAOS2-N0CAOS0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CRAOFA 0x00E4UL
/// @brief Color RAM address offset (RBG0, sprite): VDP2(CRAOFB), 0x25F800E6 (1800E6H in the VDP2).
/// @details Bits: SPCAOS2-SPCAOS0 6-4, R0CAOS2-R0CAOS0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CRAOFB 0x00E6UL
/// @brief Line color screen enable: VDP2(LNCLEN), 0x25F800E8 (1800E8H in the VDP2).
/// @details Bits: SPLCEN 5, R0LCEN 4, N3LCEN 3, N2LCEN 2, N1LCEN 1, N0LCEN 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define LNCLEN 0x00E8UL
/// @brief Special priority mode: VDP2(SFPRMD), 0x25F800EA (1800EAH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SFPRMD 0x00EAUL
/// @brief Color calculation control: VDP2(CCCTL), 0x25F800EC (1800ECH in the VDP2).
/// @details Bits: BOKEN 15, BOKN2-BOKN0 14-12, EXCCEN 10, CCRTMD 9, CCMD 8, SPCCEN 6, LCCCEN 5, R0CCEN 4, N3CCEN 3, N2CCEN 2, N1CCEN 1, N0CCEN 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCCTL  0x00ECUL
/// @brief Special color calculation mode: VDP2(SFCCMD), 0x25F800EE (1800EEH in the VDP2).
/// @details Bits: R0SCCM1-R0SCCM0 9-8, N3SCCM1-N3SCCM0 7-6, N2SCCM1-N2SCCM0 5-4, N1SCCM1-N1SCCM0 3-2, N0SCCM1-N0SCCM0 1-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define SFCCMD 0x00EEUL
/// @brief Priority number (sprites 0, 1): VDP2(PRISA), 0x25F800F0 (1800F0H in the VDP2).
/// @details Bits: S1PRIN2-S1PRIN0 10-8, S0PRIN2-S0PRIN0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRISA  0x00F0UL
/// @brief Priority number (sprites 2, 3): VDP2(PRISB), 0x25F800F2 (1800F2H in the VDP2).
/// @details Bits: S3PRIN2-S3PRIN0 10-8, S2PRIN2-S2PRIN0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRISB  0x00F2UL
/// @brief Priority number (sprites 4, 5): VDP2(PRISC), 0x25F800F4 (1800F4H in the VDP2).
/// @details Bits: S5PRIN2-S5PRIN0 10-8, S4PRIN2-S4PRIN0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRISC  0x00F4UL
/// @brief Priority number (sprites 6, 7): VDP2(PRISD), 0x25F800F6 (1800F6H in the VDP2).
/// @details Bits: S7PRIN2-S7PRIN0 10-8, S6PRIN2-S6PRIN0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRISD  0x00F6UL
/// @brief Priority number (NBG0, NBG1): VDP2(PRINA), 0x25F800F8 (1800F8H in the VDP2).
/// @details Bits: N1PRIN2-N1PRIN0 10-8, N0PRIN2-N0PRIN0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRINA  0x00F8UL
/// @brief Priority number (NBG2, NBG3): VDP2(PRINB), 0x25F800FA (1800FAH in the VDP2).
/// @details Bits: N3PRIN2-N3PRIN0 10-8, N2PRIN2-N2PRIN0 2-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRINB  0x00FAUL
/// @brief Priority number (RBG0): VDP2(PRIR), 0x25F800FC (1800FCH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define PRIR   0x00FCUL
/// @brief Color calculation ratio (sprites 0, 1): VDP2(CCRSA), 0x25F80100 (180100H in the VDP2).
/// @details Bits: S1CCRT4-S1CCRT0 12-8, S0CCRT4-S0CCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRSA  0x0100UL
/// @brief Color calculation ratio (sprites 2, 3): VDP2(CCRSB), 0x25F80102 (180102H in the VDP2).
/// @details Bits: S3CCRT4-S3CCRT0 12-8, S2CCRT4-S2CCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRSB  0x0102UL
/// @brief Color calculation ratio (sprites 4, 5): VDP2(CCRSC), 0x25F80104 (180104H in the VDP2).
/// @details Bits: S5CCRT4-S5CCRT0 12-8, S4CCRT4-S4CCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRSC  0x0104UL
/// @brief Color calculation ratio (sprites 6, 7): VDP2(CCRSD), 0x25F80106 (180106H in the VDP2).
/// @details Bits: S7CCRT4-S7CCRT0 12-8, S6CCRT4-S6CCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRSD  0x0106UL
/// @brief Color calculation ratio (NBG0, NBG1): VDP2(CCRNA), 0x25F80108 (180108H in the VDP2).
/// @details Bits: N1CCRT4-N1CCRT0 12-8, N0CCRT4-N0CCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRNA  0x0108UL
/// @brief Color calculation ratio (NBG2, NBG3): VDP2(CCRNB), 0x25F8010A (18010AH in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRNB  0x010AUL
/// @brief Color calculation ratio (RBG0): VDP2(CCRR), 0x25F8010C (18010CH in the VDP2).
/// @details Bits: R0CCRT4-R0CCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRR   0x010CUL
/// @brief Color calculation ratio (line color screen, back screen): VDP2(CCRLB), 0x25F8010E (18010EH in the VDP2).
/// @details Bits: BKCCRT4-BKCCRT0 12-8, LCCCRT4-LCCCRT0 4-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CCRLB  0x010EUL
/// @brief Color offset enable: VDP2(CLOFEN), 0x25F80110 (180110H in the VDP2).
/// @details Bits: SPCOEN 6, BKCOEN 5, R0COEN 4, N3COEN 3, N2COEN 2, N1COEN 1, N0COEN 0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CLOFEN 0x0110UL
/// @brief Color offset select: VDP2(CLOFSL), 0x25F80112 (180112H in the VDP2).
/// @details Its bits: ST-058-R2 16.1, Register Map, p. 296-314; what each does: 16.3, Register Bit
/// Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define CLOFSL 0x0112UL
/// @brief Color offset A (red): VDP2(COAR), 0x25F80114 (180114H in the VDP2).
/// @details Bits: COARD8-COARD0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define COAR   0x0114UL
/// @brief Color offset A (green): VDP2(COAG), 0x25F80116 (180116H in the VDP2).
/// @details Bits: COAGR8-COAGR0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define COAG   0x0116UL
/// @brief Color offset A (blue): VDP2(COAB), 0x25F80118 (180118H in the VDP2).
/// @details Bits: COABL8-COABL0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define COAB   0x0118UL
/// @brief Color offset B (red): VDP2(COBR), 0x25F8011A (18011AH in the VDP2).
/// @details Bits: COBRD8-COBRD0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define COBR   0x011AUL
/// @brief Color offset B (green): VDP2(COBG), 0x25F8011C (18011CH in the VDP2).
/// @details Bits: COBGR8-COBGR0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define COBG   0x011CUL
/// @brief Color offset B (blue): VDP2(COBB), 0x25F8011E (18011EH in the VDP2).
/// @details Bits: COBBL8-COBBL0 8-0.
/// ST-058-R2 16.1, Register Map, p. 296-314; what each bit does: 16.3, Register Bit Functions, p. 328-388.
/// @see VDP2
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define COBB   0x011EUL

/// @brief VDP2 I/O register.
typedef union vdp2_ioregs {
    /// @brief VDP2 I/O register buffer.
    uint16_t buffer[144];

    struct {
        /// @brief VDP2 I/O register.
        uint16_t tvmd;
        /// @brief VDP2 I/O register.
        uint16_t exten;
        /// @brief VDP2 I/O register.
        uint16_t tvstat;
        /// @brief VDP2 I/O register.
        uint16_t vrsize;
        /// @brief VDP2 I/O register.
        uint16_t hcnt;
        /// @brief VDP2 I/O register.
        uint16_t vcnt;
        /// @brief No register: 18000CH is reserved (ST-058-R2 16.1, p. 296). A field, not an unnamed bit-field, so
        /// every compiler gives it 2 bytes (#742).
        uint16_t reserved_00c;
        /// @brief VDP2 I/O register.
        uint16_t ramctl;

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t cyca0l;
                /// @brief VDP2 I/O register.
                uint16_t cyca0u;
                /// @brief VDP2 I/O register.
                uint16_t cyca1l;
                /// @brief VDP2 I/O register.
                uint16_t cyca1u;
                /// @brief VDP2 I/O register.
                uint16_t cycb0l;
                /// @brief VDP2 I/O register.
                uint16_t cycb0u;
                /// @brief VDP2 I/O register.
                uint16_t cycb1l;
                /// @brief VDP2 I/O register.
                uint16_t cycb1u;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t cyc[4];
        };

        /// @brief VDP2 I/O register.
        uint16_t bgon;
        /// @brief VDP2 I/O register.
        uint16_t mzctl;
        /// @brief VDP2 I/O register.
        uint16_t sfsel;
        /// @brief VDP2 I/O register.
        uint16_t sfcode;
        /// @brief VDP2 I/O register.
        uint16_t chctla;
        /// @brief VDP2 I/O register.
        uint16_t chctlb;
        /// @brief VDP2 I/O register.
        uint16_t bmpna;
        /// @brief VDP2 I/O register.
        uint16_t bmpnb;
        /// @brief VDP2 I/O register.
        uint16_t pncn0;
        /// @brief VDP2 I/O register.
        uint16_t pncn1;
        /// @brief VDP2 I/O register.
        uint16_t pncn2;
        /// @brief VDP2 I/O register.
        uint16_t pncn3;
        /// @brief VDP2 I/O register.
        uint16_t pncr;
        /// @brief VDP2 I/O register.
        uint16_t plsz;
        /// @brief VDP2 I/O register.
        uint16_t mpofn;
        /// @brief VDP2 I/O register.
        uint16_t mpofr;
        /// @brief VDP2 I/O register.
        uint16_t mpabn0;
        /// @brief VDP2 I/O register.
        uint16_t mpcdn0;
        /// @brief VDP2 I/O register.
        uint16_t mpabn1;
        /// @brief VDP2 I/O register.
        uint16_t mpcdn1;
        /// @brief VDP2 I/O register.
        uint16_t mpabn2;
        /// @brief VDP2 I/O register.
        uint16_t mpcdn2;
        /// @brief VDP2 I/O register.
        uint16_t mpabn3;
        /// @brief VDP2 I/O register.
        uint16_t mpcdn3;
        /// @brief VDP2 I/O register.
        uint16_t mpabra;
        /// @brief VDP2 I/O register.
        uint16_t mpcdra;
        /// @brief VDP2 I/O register.
        uint16_t mpefra;
        /// @brief VDP2 I/O register.
        uint16_t mpghra;
        /// @brief VDP2 I/O register.
        uint16_t mpijra;
        /// @brief VDP2 I/O register.
        uint16_t mpklra;
        /// @brief VDP2 I/O register.
        uint16_t mpmnra;
        /// @brief VDP2 I/O register.
        uint16_t mpopra;
        /// @brief VDP2 I/O register.
        uint16_t mpabrb;
        /// @brief VDP2 I/O register.
        uint16_t mpcdrb;
        /// @brief VDP2 I/O register.
        uint16_t mpefrb;
        /// @brief VDP2 I/O register.
        uint16_t mpghrb;
        /// @brief VDP2 I/O register.
        uint16_t mpijrb;
        /// @brief VDP2 I/O register.
        uint16_t mpklrb;
        /// @brief VDP2 I/O register.
        uint16_t mpmnrb;
        /// @brief VDP2 I/O register.
        uint16_t mpoprb;

#if !defined(__cplusplus)
        union {
            struct {
#endif /* !__cplusplus */
                /// @brief VDP2 I/O register.
                uint16_t scxin0;
                /// @brief VDP2 I/O register.
                uint16_t scxdn0;
                /// @brief VDP2 I/O register.
                uint16_t scyin0;
                /// @brief VDP2 I/O register.
                uint16_t scydn0;
#if !defined(__cplusplus)
            } __packed;

            /// @brief VDP2 I/O register.
            fix16_vec2_t sc0;
        };
#endif /* !__cplusplus */

#if !defined(__cplusplus)
        union {
            struct {
#endif /* !__cplusplus */
                /// @brief VDP2 I/O register.
                uint16_t zmxin0;
                /// @brief VDP2 I/O register.
                uint16_t zmxdn0;
                /// @brief VDP2 I/O register.
                uint16_t zmyin0;
                /// @brief VDP2 I/O register.
                uint16_t zmydn0;
#if !defined(__cplusplus)
            } __packed;

            /// @brief VDP2 I/O register.
            fix16_vec2_t zm0;
        };
#endif /* !__cplusplus */

#if !defined(__cplusplus)
        union {
            struct {
#endif /* !__cplusplus */
                /// @brief VDP2 I/O register.
                uint16_t scxin1;
                /// @brief VDP2 I/O register.
                uint16_t scxdn1;
                /// @brief VDP2 I/O register.
                uint16_t scyin1;
                /// @brief VDP2 I/O register.
                uint16_t scydn1;
#if !defined(__cplusplus)
            } __packed;

            /// @brief VDP2 I/O register.
            fix16_vec2_t sc1;
        };
#endif /* !__cplusplus */

#if !defined(__cplusplus)
        union {
            struct {
#endif /* !__cplusplus */
                /// @brief VDP2 I/O register.
                uint16_t zmxin1;
                /// @brief VDP2 I/O register.
                uint16_t zmxdn1;
                /// @brief VDP2 I/O register.
                uint16_t zmyin1;
                /// @brief VDP2 I/O register.
                uint16_t zmydn1;
#if !defined(__cplusplus)
            } __packed;

            /// @brief VDP2 I/O register.
            fix16_vec2_t zm1;
        };
#endif /* !__cplusplus */

#if !defined(__cplusplus)
        union {
            struct {
#endif /* !__cplusplus */
                /// @brief VDP2 I/O register.
                uint16_t scxn2;
                /// @brief VDP2 I/O register.
                uint16_t scyn2;
#if !defined(__cplusplus)
            } __packed;

            /// @brief VDP2 I/O register.
            int16_vec2_t scn2;
        };
#endif /* !__cplusplus */

#if !defined(__cplusplus)
        union {
            struct {
#endif /* !__cplusplus */
                /// @brief VDP2 I/O register.
                uint16_t scxn3;
                /// @brief VDP2 I/O register.
                uint16_t scyn3;
#if !defined(__cplusplus)
            } __packed;

            /// @brief VDP2 I/O register.
            int16_vec2_t scn3;
        };
#endif /* !__cplusplus */

        /// @brief VDP2 I/O register.
        uint16_t zmctl;
        /// @brief VDP2 I/O register.
        uint16_t scrctl;

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t vcstau;
                /// @brief VDP2 I/O register.
                uint16_t vcstal;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t vcsta;
        };

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t lsta0u;
                /// @brief VDP2 I/O register.
                uint16_t lsta0l;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t lsta0;
        };

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t lsta1u;
                /// @brief VDP2 I/O register.
                uint16_t lsta1l;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t lsta1;
        };

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t lctau;
                /// @brief VDP2 I/O register.
                uint16_t lctal;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t lcta;
        };

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t bktau;
                /// @brief VDP2 I/O register.
                uint16_t bktal;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t bkta;
        };

        /// @brief VDP2 I/O register.
        uint16_t rpmd;
        /// @brief VDP2 I/O register.
        uint16_t rprctl;
        /// @brief VDP2 I/O register.
        uint16_t ktctl;
        /// @brief VDP2 I/O register.
        uint16_t ktaof;
        /// @brief VDP2 I/O register.
        uint16_t ovpnra;
        /// @brief VDP2 I/O register.
        uint16_t ovpnrb;

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t rptau;
                /// @brief VDP2 I/O register.
                uint16_t rptal;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t rpta;
        };

        /// @brief VDP2 I/O register.
        uint16_t wpsx0;
        /// @brief VDP2 I/O register.
        uint16_t wpsy0;
        /// @brief VDP2 I/O register.
        uint16_t wpex0;
        /// @brief VDP2 I/O register.
        uint16_t wpey0;
        /// @brief VDP2 I/O register.
        uint16_t wpsx1;
        /// @brief VDP2 I/O register.
        uint16_t wpsy1;
        /// @brief VDP2 I/O register.
        uint16_t wpex1;
        /// @brief VDP2 I/O register.
        uint16_t wpey1;
        /// @brief VDP2 I/O register.
        uint16_t wctla;
        /// @brief VDP2 I/O register.
        uint16_t wctlb;
        /// @brief VDP2 I/O register.
        uint16_t wctlc;
        /// @brief VDP2 I/O register.
        uint16_t wctld;

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t lwta0u;
                /// @brief VDP2 I/O register.
                uint16_t lwta0l;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t lwta0;
        };

        union {
            struct {
                /// @brief VDP2 I/O register.
                uint16_t lwta1u;
                /// @brief VDP2 I/O register.
                uint16_t lwta1l;
            } __packed;

            /// @brief VDP2 I/O register.
            uint32_t lwta1;
        };

        /// @brief VDP2 I/O register.
        uint16_t spctl;
        /// @brief VDP2 I/O register.
        uint16_t sdctl;
        /// @brief VDP2 I/O register.
        uint16_t craofa;
        /// @brief VDP2 I/O register.
        uint16_t craofb;
        /// @brief VDP2 I/O register.
        uint16_t lnclen;
        /// @brief VDP2 I/O register.
        uint16_t sfprmd;
        /// @brief VDP2 I/O register.
        uint16_t ccctl;
        /// @brief VDP2 I/O register.
        uint16_t sfccmd;
        /// @brief VDP2 I/O register.
        uint16_t prisa;
        /// @brief VDP2 I/O register.
        uint16_t prisb;
        /// @brief VDP2 I/O register.
        uint16_t prisc;
        /// @brief VDP2 I/O register.
        uint16_t prisd;
        /// @brief VDP2 I/O register.
        uint16_t prina;
        /// @brief VDP2 I/O register.
        uint16_t prinb;
        /// @brief VDP2 I/O register.
        uint16_t prir;
        /// @brief No register: 1800FEH is reserved (ST-058-R2 16.1). A field for the same reason as reserved_00c.
        uint16_t reserved_0fe;
        /// @brief Color calculation ratio for sprites 0 and 1 (CCRSA, offset 0x0100).
        uint16_t ccrsa;
        /// @brief VDP2 I/O register.
        uint16_t ccrsb;
        /// @brief VDP2 I/O register.
        uint16_t ccrsc;
        /// @brief VDP2 I/O register.
        uint16_t ccrsd;
        /// @brief VDP2 I/O register.
        uint16_t ccrna;
        /// @brief VDP2 I/O register.
        uint16_t ccrnb;
        /// @brief VDP2 I/O register.
        uint16_t ccrr;
        /// @brief VDP2 I/O register.
        uint16_t ccrlb;
        /// @brief VDP2 I/O register.
        uint16_t clofen;
        /// @brief VDP2 I/O register.
        uint16_t clofsl;
        /// @brief VDP2 I/O register.
        uint16_t coar;
        /// @brief VDP2 I/O register.
        uint16_t coag;
        /// @brief VDP2 I/O register.
        uint16_t coab;
        /// @brief VDP2 I/O register.
        uint16_t cobr;
        /// @brief VDP2 I/O register.
        uint16_t cobg;
        /// @brief VDP2 I/O register.
        uint16_t cobb;
    };
} vdp2_ioregs_t;

/// The shadow is the register block as the VDP2 has it, on every compiler that builds it, the PC's included: 120H
/// bytes, each field at its register's offset (ST-058-R2 16.1, Register Map, p. 296-314), so a setter that writes a
/// field by name writes the word the hardware reads at that offset (#742: MSVC gave an unnamed 16-bit bit-field of
/// unsigned int four bytes and laid every register from RAMCTL on 2 to 8 bytes late, 128H in all). The C11 keyword,
/// not assert.h's static_assert, so a host test's assert.h that leaves the Saturn size checks out keeps these.
#if defined(__cplusplus)
#define __VDP2_IOREGS_CHECK(e)	static_assert(e, #e)
#else
#define __VDP2_IOREGS_CHECK(e)	_Static_assert(e, #e)
#endif /* __cplusplus */
#define __VDP2_IOREGS_AT(field, offset)	__VDP2_IOREGS_CHECK(offsetof(vdp2_ioregs_t, field) == (offset))

__VDP2_IOREGS_CHECK(sizeof(vdp2_ioregs_t) == (COBB + sizeof(uint16_t)));
__VDP2_IOREGS_CHECK(sizeof(((vdp2_ioregs_t *)0)->buffer) == sizeof(vdp2_ioregs_t));
__VDP2_IOREGS_AT(tvmd, TVMD);
__VDP2_IOREGS_AT(exten, EXTEN);
__VDP2_IOREGS_AT(tvstat, TVSTAT);
__VDP2_IOREGS_AT(vrsize, VRSIZE);
__VDP2_IOREGS_AT(hcnt, HCNT);
__VDP2_IOREGS_AT(vcnt, VCNT);
__VDP2_IOREGS_AT(ramctl, RAMCTL);
__VDP2_IOREGS_AT(cyca0l, CYCA0L);
__VDP2_IOREGS_AT(cyca0u, CYCA0U);
__VDP2_IOREGS_AT(cyca1l, CYCA1L);
__VDP2_IOREGS_AT(cyca1u, CYCA1U);
__VDP2_IOREGS_AT(cycb0l, CYCB0L);
__VDP2_IOREGS_AT(cycb0u, CYCB0U);
__VDP2_IOREGS_AT(cycb1l, CYCB1L);
__VDP2_IOREGS_AT(cycb1u, CYCB1U);
__VDP2_IOREGS_AT(cyc, CYCA0L);
__VDP2_IOREGS_AT(bgon, BGON);
__VDP2_IOREGS_AT(mzctl, MZCTL);
__VDP2_IOREGS_AT(sfsel, SFSEL);
__VDP2_IOREGS_AT(sfcode, SFCODE);
__VDP2_IOREGS_AT(chctla, CHCTLA);
__VDP2_IOREGS_AT(chctlb, CHCTLB);
__VDP2_IOREGS_AT(bmpna, BMPNA);
__VDP2_IOREGS_AT(bmpnb, BMPNB);
__VDP2_IOREGS_AT(pncn0, PNCN0);
__VDP2_IOREGS_AT(pncn1, PNCN1);
__VDP2_IOREGS_AT(pncn2, PNCN2);
__VDP2_IOREGS_AT(pncn3, PNCN3);
__VDP2_IOREGS_AT(pncr, PNCR);
__VDP2_IOREGS_AT(plsz, PLSZ);
__VDP2_IOREGS_AT(mpofn, MPOFN);
__VDP2_IOREGS_AT(mpofr, MPOFR);
__VDP2_IOREGS_AT(mpabn0, MPABN0);
__VDP2_IOREGS_AT(mpcdn0, MPCDN0);
__VDP2_IOREGS_AT(mpabn1, MPABN1);
__VDP2_IOREGS_AT(mpcdn1, MPCDN1);
__VDP2_IOREGS_AT(mpabn2, MPABN2);
__VDP2_IOREGS_AT(mpcdn2, MPCDN2);
__VDP2_IOREGS_AT(mpabn3, MPABN3);
__VDP2_IOREGS_AT(mpcdn3, MPCDN3);
__VDP2_IOREGS_AT(mpabra, MPABRA);
__VDP2_IOREGS_AT(mpcdra, MPCDRA);
__VDP2_IOREGS_AT(mpefra, MPEFRA);
__VDP2_IOREGS_AT(mpghra, MPGHRA);
__VDP2_IOREGS_AT(mpijra, MPIJRA);
__VDP2_IOREGS_AT(mpklra, MPKLRA);
__VDP2_IOREGS_AT(mpmnra, MPMNRA);
__VDP2_IOREGS_AT(mpopra, MPOPRA);
__VDP2_IOREGS_AT(mpabrb, MPABRB);
__VDP2_IOREGS_AT(mpcdrb, MPCDRB);
__VDP2_IOREGS_AT(mpefrb, MPEFRB);
__VDP2_IOREGS_AT(mpghrb, MPGHRB);
__VDP2_IOREGS_AT(mpijrb, MPIJRB);
__VDP2_IOREGS_AT(mpklrb, MPKLRB);
__VDP2_IOREGS_AT(mpmnrb, MPMNRB);
__VDP2_IOREGS_AT(mpoprb, MPOPRB);
__VDP2_IOREGS_AT(scxin0, SCXIN0);
__VDP2_IOREGS_AT(scxdn0, SCXDN0);
__VDP2_IOREGS_AT(scyin0, SCYIN0);
__VDP2_IOREGS_AT(scydn0, SCYDN0);
#if !defined(__cplusplus)
__VDP2_IOREGS_AT(sc0, SCXIN0);
#endif /* !__cplusplus */
__VDP2_IOREGS_AT(zmxin0, ZMXIN0);
__VDP2_IOREGS_AT(zmxdn0, ZMXDN0);
__VDP2_IOREGS_AT(zmyin0, ZMYIN0);
__VDP2_IOREGS_AT(zmydn0, ZMYDN0);
#if !defined(__cplusplus)
__VDP2_IOREGS_AT(zm0, ZMXIN0);
#endif /* !__cplusplus */
__VDP2_IOREGS_AT(scxin1, SCXIN1);
__VDP2_IOREGS_AT(scxdn1, SCXDN1);
__VDP2_IOREGS_AT(scyin1, SCYIN1);
__VDP2_IOREGS_AT(scydn1, SCYDN1);
#if !defined(__cplusplus)
__VDP2_IOREGS_AT(sc1, SCXIN1);
#endif /* !__cplusplus */
__VDP2_IOREGS_AT(zmxin1, ZMXIN1);
__VDP2_IOREGS_AT(zmxdn1, ZMXDN1);
__VDP2_IOREGS_AT(zmyin1, ZMYIN1);
__VDP2_IOREGS_AT(zmydn1, ZMYDN1);
#if !defined(__cplusplus)
__VDP2_IOREGS_AT(zm1, ZMXIN1);
#endif /* !__cplusplus */
__VDP2_IOREGS_AT(scxn2, SCXN2);
__VDP2_IOREGS_AT(scyn2, SCYN2);
#if !defined(__cplusplus)
__VDP2_IOREGS_AT(scn2, SCXN2);
#endif /* !__cplusplus */
__VDP2_IOREGS_AT(scxn3, SCXN3);
__VDP2_IOREGS_AT(scyn3, SCYN3);
#if !defined(__cplusplus)
__VDP2_IOREGS_AT(scn3, SCXN3);
#endif /* !__cplusplus */
__VDP2_IOREGS_AT(zmctl, ZMCTL);
__VDP2_IOREGS_AT(scrctl, SCRCTL);
__VDP2_IOREGS_AT(vcstau, VCSTAU);
__VDP2_IOREGS_AT(vcstal, VCSTAL);
__VDP2_IOREGS_AT(vcsta, VCSTAU);
__VDP2_IOREGS_AT(lsta0u, LSTA0U);
__VDP2_IOREGS_AT(lsta0l, LSTA0L);
__VDP2_IOREGS_AT(lsta0, LSTA0U);
__VDP2_IOREGS_AT(lsta1u, LSTA1U);
__VDP2_IOREGS_AT(lsta1l, LSTA1L);
__VDP2_IOREGS_AT(lsta1, LSTA1U);
__VDP2_IOREGS_AT(lctau, LCTAU);
__VDP2_IOREGS_AT(lctal, LCTAL);
__VDP2_IOREGS_AT(lcta, LCTAU);
__VDP2_IOREGS_AT(bktau, BKTAU);
__VDP2_IOREGS_AT(bktal, BKTAL);
__VDP2_IOREGS_AT(bkta, BKTAU);
__VDP2_IOREGS_AT(rpmd, RPMD);
__VDP2_IOREGS_AT(rprctl, RPRCTL);
__VDP2_IOREGS_AT(ktctl, KTCTL);
__VDP2_IOREGS_AT(ktaof, KTAOF);
__VDP2_IOREGS_AT(ovpnra, OVPNRA);
__VDP2_IOREGS_AT(ovpnrb, OVPNRB);
__VDP2_IOREGS_AT(rptau, RPTAU);
__VDP2_IOREGS_AT(rptal, RPTAL);
__VDP2_IOREGS_AT(rpta, RPTAU);
__VDP2_IOREGS_AT(wpsx0, WPSX0);
__VDP2_IOREGS_AT(wpsy0, WPSY0);
__VDP2_IOREGS_AT(wpex0, WPEX0);
__VDP2_IOREGS_AT(wpey0, WPEY0);
__VDP2_IOREGS_AT(wpsx1, WPSX1);
__VDP2_IOREGS_AT(wpsy1, WPSY1);
__VDP2_IOREGS_AT(wpex1, WPEX1);
__VDP2_IOREGS_AT(wpey1, WPEY1);
__VDP2_IOREGS_AT(wctla, WCTLA);
__VDP2_IOREGS_AT(wctlb, WCTLB);
__VDP2_IOREGS_AT(wctlc, WCTLC);
__VDP2_IOREGS_AT(wctld, WCTLD);
__VDP2_IOREGS_AT(lwta0u, LWTA0U);
__VDP2_IOREGS_AT(lwta0l, LWTA0L);
__VDP2_IOREGS_AT(lwta0, LWTA0U);
__VDP2_IOREGS_AT(lwta1u, LWTA1U);
__VDP2_IOREGS_AT(lwta1l, LWTA1L);
__VDP2_IOREGS_AT(lwta1, LWTA1U);
__VDP2_IOREGS_AT(spctl, SPCTL);
__VDP2_IOREGS_AT(sdctl, SDCTL);
__VDP2_IOREGS_AT(craofa, CRAOFA);
__VDP2_IOREGS_AT(craofb, CRAOFB);
__VDP2_IOREGS_AT(lnclen, LNCLEN);
__VDP2_IOREGS_AT(sfprmd, SFPRMD);
__VDP2_IOREGS_AT(ccctl, CCCTL);
__VDP2_IOREGS_AT(sfccmd, SFCCMD);
__VDP2_IOREGS_AT(prisa, PRISA);
__VDP2_IOREGS_AT(prisb, PRISB);
__VDP2_IOREGS_AT(prisc, PRISC);
__VDP2_IOREGS_AT(prisd, PRISD);
__VDP2_IOREGS_AT(prina, PRINA);
__VDP2_IOREGS_AT(prinb, PRINB);
__VDP2_IOREGS_AT(prir, PRIR);
__VDP2_IOREGS_AT(ccrsa, CCRSA);
__VDP2_IOREGS_AT(ccrsb, CCRSB);
__VDP2_IOREGS_AT(ccrsc, CCRSC);
__VDP2_IOREGS_AT(ccrsd, CCRSD);
__VDP2_IOREGS_AT(ccrna, CCRNA);
__VDP2_IOREGS_AT(ccrnb, CCRNB);
__VDP2_IOREGS_AT(ccrr, CCRR);
__VDP2_IOREGS_AT(ccrlb, CCRLB);
__VDP2_IOREGS_AT(clofen, CLOFEN);
__VDP2_IOREGS_AT(clofsl, CLOFSL);
__VDP2_IOREGS_AT(coar, COAR);
__VDP2_IOREGS_AT(coag, COAG);
__VDP2_IOREGS_AT(coab, COAB);
__VDP2_IOREGS_AT(cobr, COBR);
__VDP2_IOREGS_AT(cobg, COBG);
__VDP2_IOREGS_AT(cobb, COBB);

#undef __VDP2_IOREGS_AT
#undef __VDP2_IOREGS_CHECK

/// @}

/// @brief A Colour RAM address as a CPU address (uintptr_t), used to name a range of CRAM.
typedef uintptr_t vdp2_cram_t;
/// @brief A VRAM address as a CPU address (uintptr_t), used to name a range of VRAM.
typedef uintptr_t vdp2_vram_t;

__BEGIN_DECLS

/// @brief Returns a pointer to the VDP2 register shadow.
/// @details The pointer is to the shadow the library keeps, not to the VDP2 hardware;
/// callers read fields through it (e.g. tvmd for the horizontal resolution).
/// @return Pointer to the vdp2_ioregs_t shadow.
///
/// ### Example
/// @code{.c}
/// const vdp2_ioregs_t * const regs = vdp2_regs_get();
/// @endcode
extern vdp2_ioregs_t *vdp2_regs_get(void);

/// @brief The register shadow itself, the one @ref vdp2_regs_get returns, under a name the linker knows.
///
/// @details A library that names one of its registers as a variable of its own needs the shadow's address when it
/// links, not when it runs: the variable is a symbol at the shadow's address plus the register's offset (#571). The
/// shadow is the VDP2 state's first member (vdp-internal.c checks it), so this is the state's address.
extern vdp2_ioregs_t vdp2_regs_shadow;

/// @brief Returns a copy of the VDP2 register shadow.
/// @details The copy is a snapshot; later changes to the shadow do not affect it.
/// @return A vdp2_ioregs_t value copied from the shadow.
///
/// ### Example
/// @code{.c}
/// vdp2_ioregs_t snap = vdp2_regs_copy_get();
/// @endcode
extern vdp2_ioregs_t vdp2_regs_copy_get(void);

/// @defgroup VDP2_REGS_WORDS Register-level access to the shadow (#581)
/// @{
///
/// The VDP2's registers are write-only 16-bit registers (ST-058-R2: each register's page, e.g. 4.5, p. 59), so a
/// change of some of a register's bits is made in the shadow, which holds the whole word, and the word goes to the
/// VDP2 when the shadow is committed (@ref vdp2_sync) or at once (@ref vdp2_regs_write_now). These calls name a
/// register by its offset from the register block, 180000H, as this header's macros give them, @ref TVMD (0x000) to
/// @ref COBB (0x11E) (ST-058-R2 16.1, Register Map, p. 296-314). They write what they are given, bits the VDP2
/// doesn't read included: which bits a value has is the caller's. An offset past 0x11F asserts.

/// The offsets of the register block the shadow holds: 0x000 to 0x11F, 144 words.
#define VDP2_REGS_BYTES     0x0120UL

/// @brief A register's word in the shadow.
/// @param offset The register's offset, even.
/// @return The 16-bit word the shadow holds at that offset.
///
/// ### Example
/// @code{.c}
/// uint16_t word = vdp2_regs_word_get(TVMD);
/// @endcode
extern uint16_t vdp2_regs_word_get(uint32_t offset);

/// @brief A register's word in the shadow written whole.
/// @param offset The register's offset, even.
/// @param value The word.
///
/// ### Example
/// @code{.c}
/// vdp2_regs_word_set(BGON, VDP2_FIELDS_BGON_ON); // the six screens on, in the shadow
/// @endcode
extern void vdp2_regs_word_set(uint32_t offset, uint16_t value);

/// @brief The bits of a register's word under a mask written in the shadow: (word AND NOT mask) OR (value AND
/// mask), the others kept.
/// @param offset The register's offset, even.
/// @param mask The bits written.
/// @param value Their values; its bits outside the mask aren't written.
///
/// ### Example
/// @code{.c}
/// vdp2_regs_bits_set(BGON, VDP2_FIELDS_BGON_ON, 0x0001); // NBG0 on alone, the transparency bits kept
/// @endcode
extern void vdp2_regs_bits_set(uint32_t offset, uint16_t mask, uint16_t value);

/// @brief One byte of the register block in the shadow, by its own offset, written whole: an even offset is its
/// register's bits 15 to 8 and an odd one bits 7 to 0, as the SH-2 addresses the block (big-endian, SH7604 Hardware
/// Manual 2.2.2, Data Format in Memory, p. 18: a word's high byte at its even address). The other byte of the word is kept.
/// @param offset The byte's offset, 0x000 to 0x11F.
/// @param value The byte.
///
/// ### Example
/// @code{.c}
/// vdp2_regs_byte_set(BGON + 1, 0x01); // BGON's low byte: NBG0 on alone
/// @endcode
extern void vdp2_regs_byte_set(uint32_t offset, uint8_t value);

/// @brief The bits of one byte of the register block under a mask written in the shadow, as @ref
/// vdp2_regs_bits_set does with a word and @ref vdp2_regs_byte_set places a byte.
/// @param offset The byte's offset, 0x000 to 0x11F.
/// @param mask The byte's bits written.
/// @param value Their values; its bits outside the mask aren't written.
///
/// ### Example
/// @code{.c}
/// vdp2_regs_byte_bits_set(CLOFEN + 1, 0x01, 0x01); // NBG0's colour offset on, the others kept
/// @endcode
extern void vdp2_regs_byte_bits_set(uint32_t offset, uint8_t mask, uint8_t value);

/// @brief A field of a register's word in the shadow, from its value as the manual codes it (#613): the value's bits
/// that fit the field, moved to its place, and the word's other bits kept. The value's bits past the field aren't
/// written, so a field gets only what it can hold.
/// @param offset The register's offset, even.
/// @param field The field's bits from bit 0 (vdp2/fields.h: VDP2_FIELDS_PLSZ_FIELD, VDP2_FIELDS_RAMCTL_CRMD...); they
/// need not be one run (VDP2_FIELDS_CCCTL_ENABLES_MODES).
/// @param shift The field's place in the register: its bit 0 goes to this bit.
/// @param value The field's value.
///
/// ### Example
/// @code{.c}
/// // NBG0's plane: 2 by 1 pages
/// vdp2_regs_field_set(PLSZ, VDP2_FIELDS_PLSZ_FIELD, VDP2_FIELDS_PLSZ_NBG_SHIFT(0), 1);
/// @endcode
extern void vdp2_regs_field_set(uint32_t offset, uint16_t field, uint32_t shift, uint32_t value);

/// @brief Some of a field's bits written in the shadow (#613): the bits both field and bits name get value's, the
/// others are kept. For a field of one bit per screen (CLOFEN's, CLOFSL's), the screens named in bits, and none past
/// the field.
/// @param offset The register's offset, even.
/// @param field The field, at its place in the register.
/// @param bits The bits written, of those of the field.
/// @param value Their values.
///
/// ### Example
/// @code{.c}
/// // NBG0, NBG1 and NBG3's colour offsets on, NBG2's off, the others kept
/// vdp2_regs_field_bits_set(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0x000F, 0x000B);
/// @endcode
extern void vdp2_regs_field_bits_set(uint32_t offset, uint16_t field, uint16_t bits, uint16_t value);

/// @brief One byte of a group of registers by its number, written under a mask as @ref vdp2_regs_byte_bits_set does
/// (#613): the byte at base's high byte plus number, when number is from first to last, the group's bytes
/// (vdp2/fields.h: VDP2_FIELDS_PRI_FIRST and _LAST, ...). A number outside the group writes nothing.
/// @param base The offset of the register whose high byte is number 0, even.
/// @param first The group's first number (negative for a byte before base).
/// @param last Its last number.
/// @param number The byte.
/// @param mask The byte's bits written.
/// @param value Their values.
/// @returns Whether number is in the group, and the byte written.
///
/// ### Example
/// @code{.c}
/// // byte 1 of the group is PRINA's low byte, NBG0's priority
/// bool written = vdp2_regs_number_byte_bits_set(PRINA, VDP2_FIELDS_PRI_FIRST, VDP2_FIELDS_PRI_LAST,
/// 	1, 0x07, 6);
/// @endcode
extern bool vdp2_regs_number_byte_bits_set(uint32_t base, int32_t first, int32_t last, int32_t number, uint8_t mask,
  uint8_t value);

/// @brief A register's word of the shadow written to the VDP2 now, during the call, one 16-bit write at 180000H plus
/// the offset; the shadow is left as it is, and the next commit writes the word again.
/// @details For a register whose write must reach the VDP2 before the next commit: TVMD's DISP (bit 15, ST-058-R2
/// 2.4, p. 16-18, and 15.3) or RAMCTL (as @ref vdp2_cram_mode_set writes it).
/// //? When in the frame a register written outside the V-blank takes effect isn't stated for most registers in
/// ST-058-R2, and isn't measured here.
/// @param offset The register's offset, even.
///
/// ### Example
/// @code{.c}
/// vdp2_regs_bits_set(TVMD, 0x8000, 0x8000); // DISP: the picture on
/// vdp2_regs_write_now(TVMD); // now, not at the next commit
/// @endcode
extern void vdp2_regs_write_now(uint32_t offset);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP2_MAP_H_ */
