/**
 *    Name:         saroo.h
 *    Description:  The SAROO in the cartridge slot (#902): finding it, and handing the CD block on the A-bus to the
 *                  console's own drive and back, with CS0 left as the cartridge the program found. And its 8 MB of
 *                  RAM beside the cartridge's 4 (#1062).
 *    Version:      0.2.0
 *    Created:      20-12-2026
 *    Modified:     26-12-2026 (0.2.0: saroo_ram_init and the area, #1062); 21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_SAROO_H_
#define _JANUS_SAROO_H_

/// @file
/// @brief The SAROO: its ID, its switch between its own CD block and the console's own drive, and its 8 MB of RAM
/// beside the cartridge's.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scu/map.h>

__BEGIN_DECLS

/**
 * A SAROO takes the console's CD block's place on the A-bus: its FPGA answers the block's registers and its
 * microcontroller the commands, from the disc images on its SD card. The console's own block and drive are still
 * there, held by the SMPC's CDOFF (the SAROO's menu leaves them so before it starts a program), and the SAROO hands
 * the bus back to them when a program asks (#902, Sebastian Toyos, 20-12-2026): a program that came from the SD can
 * then play an audio CD in the console's drive (cd_block_cdda_play() from CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST).
 *
 * The facts are from tpunix/SAROO (GPL-3.0-only, read as a hardware reference: `Firm_Saturn/main.h` names the
 * registers and the control bits, `Firm_Saturn/cdblock.c` the switch, `FPGA/SSMaster.v` what the bits drive), and
 * from the console: a running program cleared the CD block bit and sent CDON, and the console's own block answered
 * (#234 `cr_latches`, #280 `cd_onoff`, #651 `cd_auth`; `docs/decisions.md`).
 *
 * One block at a time: while the console's drive has the bus, nothing reads the SD. A program that plays the
 * console's drive while it runs loads first what it will need (the SAROO's 4 MB RAM cartridge holds it).
 */

/// @brief The SAROO's ID register: CS2's 0x7000, 0x25807000 (`Firm_Saturn/main.h`, SS_ID).
#define SAROO_ID_ADDR			CS2(0x7000UL)
/// @brief What the ID register reads with a SAROO in the slot: 5253H, "SR" (`FPGA/SSMaster.v`; a disc read it on
/// the console, #234).
#define SAROO_ID_CODE			0x5253U

/// @brief The SAROO's control register: CS2's 0x97004, 0x25897004 (`Firm_Saturn/main.h`, SS_CTRL). Its FPGA picks it
/// by A14-A12 and A5-A2 alone (`FPGA/SSMaster.v`), so 0x25807004 reaches it too.
#define SAROO_CTRL_ADDR			CS2(0x97004UL)
/// @brief The control register's bit 15: set, the SAROO's own CD block has the bus; clear, the console's own. It
/// also picks which one's CD audio goes to the SCSP (`FPGA/SSMaster.v`: the CD block's reads, SS_OUTEN and the I2S
/// select SS_SSEL follow it).
#define SAROO_CTRL_CD_BLOCK		0x8000U
/// @brief The control register's bits 13-12: what CS0 is (`Firm_Saturn/main.h`, `FPGA/SSMaster.v`).
#define SAROO_CTRL_CS0_MASK		0x3000U
/// @brief CS0 as the SAROO's 4 MB RAM cartridge, the slot's default: the SAROO's own switch writes it both ways
/// (`Firm_Saturn/cdblock.c`), and the console read B000 with the SAROO's block on, 3000 with it off (#234).
#define SAROO_CTRL_CS0_RAM_4M		0x3000U

/// @brief Returned by saroo_cd_block_console() and saroo_cd_block_saroo() when no SAROO answers its ID.
#define SAROO_ERROR_ABSENT		(-0x200)

/// @brief Whether a SAROO is in the slot: its ID register reads SAROO_ID_CODE.
/// @details //? What a console without a SAROO reads there is not measured: CS2's 0x7000 is a cartridge's space,
/// which no other cartridge in our set decodes.
/// @return true when the ID register reads SAROO_ID_CODE.
/// @chip SAROO (ID register, CS2)
///
/// ### Example
/// @code{.c}
/// if (saroo_detect()) {
/// 	// a SAROO: the console's own drive may hold a music CD
/// }
/// @endcode
extern bool saroo_detect(void);

/**
 * Hands the CD block to the console's own drive: the control register's bit 15 cleared, the rest of it as it was
 * (CS0 stays the cartridge the program found), then cd_block_on(), which sends CDON to the console's held block, waits
 * until its drive settles and authenticates its disc again (#651). The SAROO's own switch writes the register whole
 * with CS0 at 4 MB; keeping the other bits is ours, so a program's cartridge never changes under it. On the console,
 * with a music CD in its drive, it took 236-660 fields (4-11 s), with a game disc 522-526, and found no disc in
 * 216-217; the control register read 3000 after it (#903). Sometimes the console's drive never leaves BUSY after CDON:
 * the call returns CD_BLOCK_ERROR_TIMEOUT after 926 fields (15 s), and the next call in the same run did too (#909).
 *
 * The SAROO still sees every command written to the CD block meanwhile and runs none: a write to CR4 interrupts its
 * microcontroller whatever bit 15 says (`FPGA/SSMaster.v`), which drops the command while bit 15 is clear
 * (`Firm_MCU/Saturn/saturn_cdc.c`, cdc_cmd_process()). Its HIRQ is cleared by the console's writes all the same
 * (`FPGA/SSMaster.v`, ss_hirq_clr: bit 15 gates no write), CMOK with it; saroo_cd_block_saroo() raises it again.
 */
/// @return 0 when the console's drive settled with a disc, SAROO_ERROR_ABSENT with no SAROO, or what cd_block_on()
///  returns: -CD_STATUS_NO_DISC or -CD_STATUS_OPEN with no disc, CD_BLOCK_ERROR_TIMEOUT (a drive stuck in BUSY among
///  them, #909), or a negative CD block status.
/// @chip SAROO (control register), SMPC (CDON), CD block
///
/// ### Example
/// @code{.c}
/// if (saroo_cd_block_console() == 0) {
/// 	cd_block_cdda_play(CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST, CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST, 0);
/// }
/// @endcode
extern int saroo_cd_block_console(void);

/**
 * Takes the CD block back from the console's drive: cd_block_off() (CDOFF, the console's block held, as the SAROO's
 * menu leaves it), the control register's bit 15 set, a Get Status written to CR1-CR4 when the SAROO's CMOK is down,
 * then cd_block_on() on the SAROO's own block, which starts it afresh (cd_block_init()) and waits for its drive. Files
 * read from the SD again after it.
 *
 * The SAROO's CMOK is down once the console's block has had a command (saroo_cd_block_console()), and only an
 * answered command raises it (`Firm_MCU/Saturn/saturn_cdc.c`, cdc_cmd_process()): the Get Status is that command.
 * Without it cd_block_init() waited for CMOK forever: the console run stopped in this call, after track 1 had played
 * (sdk/tests/saroo_cd 0.1.0, #903). With it the call returned 0 within a field and the SD read again (0.1.1, #903).
 *
 * The console's drive is held as it is: one that plays keeps spinning under CDOFF (0.1.2, #903). Stopping it first
 * changed nothing measured (#909).
 */
/// @return 0, SAROO_ERROR_ABSENT with no SAROO, or what cd_block_on() returns: CD_BLOCK_ERROR_TIMEOUT when the
///  SAROO's CMOK doesn't come back in its bound.
/// @chip SMPC (CDOFF), SAROO (control register), CD block
///
/// ### Example
/// @code{.c}
/// cd_block_cdda_stop();
/// if (saroo_cd_block_saroo() == 0) {
/// 	// fopen() reads the SD's disc image again
/// }
/// @endcode
extern int saroo_cd_block_saroo(void);

/// @brief The SAROO's 8 MB of RAM beside the RAM cartridge's 4 (#1062): CS0's 0x00800000, 0x22800000 uncached, right
/// after the cartridge's last byte. The FPGA decodes it whatever CS0 is set to be, and calls it free space
/// (`FPGA/SSMaster.v` at the tag v0.9); the 4 MB at CS0's start are the SAROO's own, its firmware and what it shares
/// with its microcontroller, and are nobody else's.
/// @details //? Read in that source, not yet run on a console: that the released 0.9 is that source, and that the
/// SAROO's firmware leaves these 8 MB alone while a program runs. `sdk/tests/saroo_ram` is the disc that asks both.
#define SAROO_RAM_ADDR			CS0(0x00800000UL)
/// @brief The bytes at SAROO_RAM_ADDR: 8 MB.
#define SAROO_RAM_SIZE			0x00800000UL

/**
 * Looks for the SAROO's 8 MB of RAM: first its ID (saroo_detect()), and with no SAROO nothing is written, there or to
 * the SCU. With one, the SCU gets the RAM cartridge's A-bus settings, the ones dram_cart_init() writes, which hold a
 * read while the SAROO's SDRAM is late (#29). Then a word for each address line and the area's last are written and read
 * back, and the cartridge's word a lost A23 would write instead must keep its value. Every word is put back, so a
 * program may call it again with its data there; nothing else (the slave, a DMA, an interrupt) may touch the cartridge
 * meanwhile.
 *
 * It is storage, for tracks, pictures, sounds or animations: the A-bus reads some 4 MB/s, too slow for code or for
 * data in a loop. A program must run without it: only a SAROO has it. dram_cart_init() and its 4 MB are as they were,
 * found or not, before this call or after it.
 */
/// @return true when the 8 MB are there; false with no SAROO in the slot, or when they don't hold what is written.
/// @chip SAROO (ID register, SDRAM), SCU (ASR0, AREF)
///
/// ### Example
/// @code{.c}
/// dram_cart_init();
/// if (saroo_ram_init()) {
/// 	uint8_t *more = saroo_ram_area_get(); // 8 MB, besides dram_cart_area_get()'s 4
/// }
/// @endcode
extern bool saroo_ram_init(void);

/// @brief The SAROO's 8 MB of RAM.
/// @return SAROO_RAM_ADDR once saroo_ram_init() found them, or NULL.
///
/// ### Example
/// @code{.c}
/// if (saroo_ram_init()) {
/// 	uint8_t *tracks = saroo_ram_area_get();
/// }
/// @endcode
extern void *saroo_ram_area_get(void);

/// @brief The bytes of the SAROO's RAM a program has.
/// @return SAROO_RAM_SIZE once saroo_ram_init() found them, or 0.
///
/// ### Example
/// @code{.c}
/// saroo_ram_init();
/// size_t room = dram_cart_size_get() + saroo_ram_size_get();
/// @endcode
extern size_t saroo_ram_size_get(void);

__END_DECLS

#endif /* !_JANUS_SAROO_H_ */
