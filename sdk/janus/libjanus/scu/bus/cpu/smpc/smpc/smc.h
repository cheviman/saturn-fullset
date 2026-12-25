/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 *
 * Modified:     13-12-2026 (Sebastian Toyos: SF taken with interrupts masked, so a command can't meet the INTBACK
 *               sent at VBLANK-IN, #556)
 *               13-12-2026 (Sebastian Toyos: SF taken through a claim that keeps the other CPU out too, #745)
 *               14-12-2026 (Sebastian Toyos: smpc_smc_call holds the lock until OREG31 is read, smpc_smc_hold, #757)
 *               14-12-2026 (Sebastian Toyos: the parameters and COMREG written under the take's mask, smpc_smc_send and
 *               smpc_smc_hold, #779)
 *               14-12-2026 (Sebastian Toyos: smpc_smc_abandon, a failed CPU's lock given back, #778)
 *               15-12-2026 (Sebastian Toyos: INTBACK's IREG1 mask keeps bit 7, P2MD1, #791; smpc_smc_wait only waits,
 *               without the SF take it had with enter, #792)
 *               15-12-2026 (Sebastian Toyos: the claim alone, without a command, is the library's own, #806)
 */

#ifndef _JANUS_SMPC_SMC_H_
#define _JANUS_SMPC_SMC_H_

/// @file
/// @brief Declares SMPC command codes and inline functions to send them via COMREG and poll SF.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/intc.h>
#include <smpc/map.h>

__BEGIN_DECLS

/// @defgroup SMPC_SMC SMPC SMC

/// @addtogroup SMPC_SMC
/// @{

/// @brief SMPC commands
typedef enum cpu_smpc_cmd {
        /// SMPC command to turn master CPU on.
        SMPC_SMC_MSHON    = 0x00,
        /// SMPC command to turn slave CPU on.
        SMPC_SMC_SSHON    = 0x02,
        /// SMPC command to turn slave CPU off.
        SMPC_SMC_SSHOFF   = 0x03,
        /// SMPC command to turn sound CPU on.
        SMPC_SMC_SNDON    = 0x06,
        /// SMPC command to turn sound CPU off.
        SMPC_SMC_SNDOFF   = 0x07,
        /// SMPC command to turn CD-block on.
        SMPC_SMC_CDON     = 0x08,
        /// SMPC command to turn CD-block off.
        SMPC_SMC_CDOFF    = 0x09,
        /// SMPC command to reset the system.
        SMPC_SMC_SYSRES   = 0x0D,
        /// SMPC command to change clock to 352-mode.
        SMPC_SMC_CKCHG352 = 0x0E,
        /// SMPC command to change clock to 320-mode.
        SMPC_SMC_CKCHG320 = 0x0F,
        /// SMPC command to acquire SMPC status and peripheral data.
        SMPC_SMC_INTBACK  = 0x10,
        /// SMPC command to set RTC time.
        SMPC_RTC_SETTIME  = 0x16,
        /// SMPC command to set data to SMEM.
        SMPC_SMC_SETSMEM  = 0x17,
        /// SMPC command to send an NMI request to the master CPU.
        SMPC_SMC_NMIREQ   = 0x18,
        /// SMPC command to enable NMI generation.
        SMPC_SMC_RESENAB  = 0x19,
        /// SMPC command to disable NMI generation.
        SMPC_SMC_RESDISA  = 0x1A
} cpu_smpc_cmd_t;

/// SF's bit 0: 1 while a command runs (ST-169-R1, section 2.2's flows, figures 2.2 to 2.4).
#define SMPC_SMC_SF_BUSY 0x01

/// SR's interrupt mask at its highest, I3-I0 at 15 (SH7604 hardware manual, 2.1.2, p. 16).
#define SMPC_SMC_MASK_ALL 15

/// The SMPC's parameter registers, IREG0 to IREG6 (ST-169-R1, p. 6): the most smpc_smc_send() and smpc_smc_hold()
/// write.
#define SMPC_SMC_IREG_COUNT 7

/// INTBACK's IREG0 as smpc_smc_intback_call() takes it: bit 0 alone, the switch that asks for the SMPC's status
/// (00H or 01H, ST-169-R1, INTBACK's parameters, p. 37).
#define SMPC_SMC_INTBACK_IREG0_MASK 0x01

/// INTBACK's IREG1 as smpc_smc_intback_call() takes it: the fields ST-169-R1 defines on p. 37, P2MD1-P2MD0 in bits 7-6,
/// P1MD1-P1MD0 in 5-4, PEN in 3 and OPE in 1. Bits 2 and 0 can't be written (the figure marks them "---") and go out
/// as 0. Bit 7 is in the mask: a port's 0-byte mode is mode 11, "the port is not accessed" and left out of the result
/// (p. 37, figure 3.11 on p. 63), and port 2's has P2MD1 at 1 (#791; the mask was 7FH before, and 11 came out as 01,
/// 255-byte mode).
#define SMPC_SMC_INTBACK_IREG1_MASK 0xFA

/// INTBACK's IREG2, always F0H (ST-169-R1, INTBACK's parameters, p. 38).
#define SMPC_SMC_INTBACK_IREG2 0xF0

/// @brief Sends a command: waits for SF to read 0, takes it with this CPU's interrupts masked and the other CPU kept
/// out by a lock (smpc_smc.c, #745), and writes the parameters and COMREG before this CPU's interrupts are as they
/// were again (#779), then gives the lock back.
/// @chip SMPC (SF, IREG, COMREG), SH-2 (SR's interrupt mask, TAS.B)
///
/// A handler of this CPU's that sends a command comes before SF's take, and its command goes out first, or after
/// COMREG, and it waits for this one to end: never in between, where SF is taken and no command will clear it.
///
/// @param command The command.
/// @param iregs Its parameters, IREG0 first, or NULL with @p ireg_count 0.
/// @param ireg_count How many, at most @ref SMPC_SMC_IREG_COUNT.
///
/// ### Example
/// @code{.c}
/// smpc_smc_send(SMPC_SMC_RESENAB, NULL, 0); // the reset button's NMI on, no parameters
/// @endcode
extern void smpc_smc_send(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count);

/// The commands smpc_smc_queue() holds at once, unless smpc_smc_queue_config_set() gives it other room.
#define SMPC_SMC_QUEUE_COUNT 4

/// @brief One command that waits in the queue.
typedef struct smpc_smc_queue_entry {
	/// @brief The command.
	cpu_smpc_cmd_t command;
	/// @brief How many of its parameters.
	uint8_t ireg_count;
	/// @brief Its parameters, IREG0 first.
	uint8_t iregs[SMPC_SMC_IREG_COUNT];
} smpc_smc_queue_entry_t;

/// @brief The queue's room and how it is sent (smpc_smc_queue_config_set()).
typedef struct smpc_smc_queue_config {
	/// @brief The program's memory for the commands that wait, kept as long as the queue is used; NULL for Janus's own
	/// @ref SMPC_SMC_QUEUE_COUNT.
	smpc_smc_queue_entry_t *entries;
	/// @brief How many entries has; not read with NULL.
	uint32_t count;
	/// @brief Every command that waits goes out at one VBLANK-IN, each once the one before has ended, and not one a
	/// field. The handler lasts them all: 30 to 70 us each (ST-169-R1, tables 2.1 to 2.3, pp. 11 and 12).
	bool all;
} smpc_smc_queue_config_t;

/// @brief The queue's room and how it is sent; Janus's own is @ref SMPC_SMC_QUEUE_COUNT commands, one a field (#948).
/// @chip none
///
/// @param config What it has from now on.
/// @return true when it was changed; false, with nothing changed, while a command waits.
///
/// ### Example
/// @code{.c}
/// static smpc_smc_queue_entry_t entries[16];
/// const smpc_smc_queue_config_t config = { .entries = entries, .count = 16, .all = true };
/// smpc_smc_queue_config_set(&config); // before the first smpc_smc_queue()
/// @endcode
extern bool smpc_smc_queue_config_set(const smpc_smc_queue_config_t *config);

/// @brief Leaves a command for the VBLANK-IN's handler to send, before the field's INTBACK (#932): the call writes no
/// register and doesn't wait for the SMPC.
/// @details For a program whose peripherals are read (smpc_peripheral_init()) and that sends a command from the middle
/// of a frame, where smpc_smc_send() would wait for an INTBACK in progress to end. One command goes out a field, or all
/// of them (smpc_smc_queue_config_set()), in the order they were queued, at the end of the VBLANK-IN's handler and 300 us
/// after the VBLANK-IN, which that field's handler waits for (ST-169-R1, issue timing for other commands, p. 17), with the
/// INTBACK stopped too (smpc_peripheral_intback_enable()). Without smpc_peripheral_init() nothing sends them.
/// @chip none in the call; SMPC (SF, IREG, COMREG) at the VBLANK-IN
///
/// @param command The command.
/// @param iregs Its parameters, IREG0 first, copied in the call, or NULL with @p ireg_count 0.
/// @param ireg_count How many, at most @ref SMPC_SMC_IREG_COUNT.
/// @return true when it was queued, false with the queue full: @ref SMPC_SMC_QUEUE_COUNT waiting, or the room
/// smpc_smc_queue_config_set() gave.
///
/// ### Example
/// @code{.c}
/// if (!smpc_smc_queue(SMPC_SMC_SNDON, NULL, 0)) { // the sound CPU on at the next V-blank-in
/// 	// four commands wait already
/// }
/// @endcode
extern bool smpc_smc_queue(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count);

/// @brief Sends a command whose result the caller reads, as smpc_smc_send() does, and keeps the lock until
/// smpc_smc_release(), so that neither Janus's VBLANK-IN INTBACK nor the other CPU's command can take SF between the
/// command's end and the read of its result (#757). The SMPC writes a command's code to OREG31 when it begins one
/// (ST-169-R1, p. 21), so a command that slipped in there gave the caller its own code.
/// @chip SMPC (SF, IREG, COMREG), SH-2 (SR's interrupt mask, TAS.B)
///
/// This CPU's interrupts are masked from SF's take to the COMREG write (#779) and as they were for the rest of the
/// hold: the VBLANK-IN handler skips that field's INTBACK, and the other CPU waits for the lock. A handler that
/// interrupts a hold of its own CPU's and sends a command goes on under that hold instead of waiting for good, and the
/// interrupted caller then reads the handler's command's code.
///
/// @param command The command.
/// @param iregs Its parameters, IREG0 first, or NULL with @p ireg_count 0.
/// @param ireg_count How many, at most @ref SMPC_SMC_IREG_COUNT.
/// @return true when this call took the lock, false when this CPU held it already (the call was made from a
/// handler that interrupted a hold); either way it goes to smpc_smc_release().
///
/// ### Example
/// @code{.c}
/// bool held = smpc_smc_hold(SMPC_SMC_RESENAB, NULL, 0);
/// smpc_smc_wait();
/// uint8_t code = MEMORY_READ(8, OREG(31)); // the command's code, read before anything else can send one
/// smpc_smc_release(held);
/// @endcode
extern bool smpc_smc_hold(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count);

/// @brief Gives back the lock smpc_smc_hold() took, once the command's result is read.
/// @chip SH-2 (SR's interrupt mask)
///
/// @param held what smpc_smc_hold() returned: false leaves the lock to the hold it was taken under.
///
/// ### Example
/// @code{.c}
/// bool held = smpc_smc_hold(SMPC_SMC_RESENAB, NULL, 0);
/// smpc_smc_wait();
/// uint8_t code = MEMORY_READ(8, OREG(31));
/// smpc_smc_release(held);
/// @endcode
extern void smpc_smc_release(bool held);

/// @brief Gives back the lock if this CPU holds it, whatever hold took it, for a CPU that won't send a command again:
/// a slave's crash, so that the master's crash screen can send its commands (#778). The command the lock was held
/// for may still run; whoever takes SF next waits for it.
/// @chip SH-2 (SR's interrupt mask)
///
/// ### Example
/// @code{.c}
/// smpc_smc_abandon(); // the slave's crash handler, so the master's crash screen can send commands
/// @endcode
extern void smpc_smc_abandon(void);

/// @brief Waits while SF's bit 0 reads 1: the SMPC is busy with a command, or an INTBACK holds SF at 1 between its
/// batches (ST-169-R1, p. 43).
/// @chip SMPC (SF)
///
/// @note There is no real need to call this function, as there are inlined
/// functions that handle the call to SMPC commands.
///
/// It only waits, and takes nothing: a command is sent with smpc_smc_send() or smpc_smc_hold(), which take SF and
/// write the parameters and COMREG under one mask (#779). Until #792 this function also took SF, for a caller that
/// wrote its command after it; a handler of that caller's CPU that sent a command in between waited for good.
///
/// ### Example
/// @code{.c}
/// smpc_smc_send(SMPC_SMC_RESENAB, NULL, 0);
/// smpc_smc_wait(); // the SMPC has ended the command
/// @endcode
static inline void __always_inline
smpc_smc_wait(void)
{
        volatile uint8_t * const reg_sf = (volatile uint8_t *)SMPC(SF);

        while ((*reg_sf & SMPC_SMC_SF_BUSY) != 0);
}

/// @brief Call an SMPC command.
///
/// @note There is no real need to call use this function, as there are inlined
/// functions that handle the call to SMPC commands.
///
/// @param cmd The SMPC command
/// @return The value read from OREG(31) after the command completes, before anything else can take SF (#757).
///
/// ### Example
/// @code{.c}
/// uint8_t code = smpc_smc_call(SMPC_SMC_RESENAB);
/// @endcode
static inline uint8_t __always_inline
smpc_smc_call(cpu_smpc_cmd_t cmd)
{
        const bool held = smpc_smc_hold(cmd, NULL, 0);

        smpc_smc_wait();

        const uint8_t result = MEMORY_READ(8, OREG(31));

        smpc_smc_release(held);

        return result;
}

/// @brief Call SMPC command to turn CD-block off.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_CDOFF with smpc_smc_send()
/// uint8_t code = smpc_smc_cdoff_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_cdoff_call(void)
{
        return smpc_smc_call(SMPC_SMC_CDOFF);
}

/// @brief SMPC command to turn CD-block on.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_CDON with smpc_smc_send()
/// uint8_t code = smpc_smc_cdon_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_cdon_call(void)
{
        return smpc_smc_call(SMPC_SMC_CDON);
}

/// @brief Call SMPC command to change clock to 320-mode.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_CKCHG320 with smpc_smc_send()
/// uint8_t code = smpc_smc_ckchg320_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_ckchg320_call(void)
{
        return smpc_smc_call(SMPC_SMC_CKCHG320);
}

/// @brief Call SMPC command to change clock to 352-mode.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_CKCHG352 with smpc_smc_send()
/// uint8_t code = smpc_smc_ckchg352_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_ckchg352_call(void)
{
        return smpc_smc_call(SMPC_SMC_CKCHG352);
}

/// @brief Call SMPC command to acquire SMPC status and peripheral data.
///
/// @details This function does not wait until the SMPC INTBACK command ends.
/// This is purposely done for asynchronous reasons.
///
/// @warning Do not use this function, as Janus uses this function to SMPC status
/// and fetch peripheral data.
/// @param ireg0 Value written to IREG(0), masked to bit 0.
/// @param ireg1 Value written to IREG(1), masked to bits 7-4, 3 and 1 (@ref SMPC_SMC_INTBACK_IREG1_MASK).
/// @return Always 0; the function does not wait for the command to finish.
///
/// ### Example
/// @code{.c}
/// // Janus's own: its V-blank-in sends INTBACK; a program reads the pads through Janus's input
/// uint8_t code = smpc_smc_intback_call(SMPC_SMC_INTBACK_IREG0_MASK, 0); // the status alone, PEN off
/// @endcode
static inline uint8_t __always_inline
smpc_smc_intback_call(uint8_t ireg0, uint8_t ireg1)
{
        /* Fetch peripheral data "SMPC" status */
        const uint8_t iregs[] = {
                (uint8_t)(ireg0 & SMPC_SMC_INTBACK_IREG0_MASK),
                (uint8_t)(ireg1 & SMPC_SMC_INTBACK_IREG1_MASK),
                SMPC_SMC_INTBACK_IREG2
        };

        smpc_smc_send(SMPC_SMC_INTBACK, iregs, sizeof(iregs));

        return 0;
}

/// @brief Call SMPC command to turn master CPU on.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_MSHON with smpc_smc_send()
/// uint8_t code = smpc_smc_mshon_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_mshon_call(void)
{
        return smpc_smc_call(SMPC_SMC_MSHON);
}

/// @brief Call SMPC command to send an NMI request to the master CPU.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// uint8_t code = smpc_smc_nmireq_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_nmireq_call(void)
{
        return smpc_smc_call(SMPC_SMC_NMIREQ);
}

/// @brief SMPC command to acquire SMPC status and peripheral data.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// uint8_t code = smpc_smc_resdisa_call(); // the reset button no longer raises the NMI
/// @endcode
static inline uint8_t __always_inline
smpc_smc_resdisa_call(void)
{
        return smpc_smc_call(SMPC_SMC_RESDISA);
}

/// @brief Call SMPC command to enable NMI generation.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// uint8_t code = smpc_smc_resenab_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_resenab_call(void)
{
        return smpc_smc_call(SMPC_SMC_RESENAB);
}

/// @brief Call SMPC command to set data to SMEM.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// uint8_t code = smpc_smc_setsmem_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_setsmem_call(void)
{
        return smpc_smc_call(SMPC_SMC_SETSMEM);
}

/// @brief Call SMPC command to turn sound CPU off.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_SNDOFF with smpc_smc_send()
/// uint8_t code = smpc_smc_sndoff_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_sndoff_call(void)
{
        return smpc_smc_call(SMPC_SMC_SNDOFF);
}

/// @brief Call SMPC command to turn sound CPU on.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_SNDON with smpc_smc_send()
/// uint8_t code = smpc_smc_sndon_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_sndon_call(void)
{
        return smpc_smc_call(SMPC_SMC_SNDON);
}

/// @brief Call SMPC command to turn slave CPU off.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_SSHOFF with smpc_smc_send()
/// uint8_t code = smpc_smc_sshoff_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_sshoff_call(void)
{
        return smpc_smc_call(SMPC_SMC_SSHOFF);
}

/// @brief Call SMPC command to turn slave CPU on.
///
/// @warning Do not use this function.
/// @return The value read from OREG(31) after the command completes.
///
/// ### Example
/// @code{.c}
/// // Janus's own (the header says not to use it): a program sends SMPC_SMC_SSHON with smpc_smc_send()
/// uint8_t code = smpc_smc_sshon_call();
/// @endcode
static inline uint8_t __always_inline
smpc_smc_sshon_call(void)
{
        return smpc_smc_call(SMPC_SMC_SSHON);
}

/// @brief Call SMPC command to reset the system.
///
/// @note Predictably, never returns.
///
/// ### Example
/// @code{.c}
/// smpc_smc_sysres_call(); // doesn't return
/// @endcode
__noreturn static inline void __always_inline
smpc_smc_sysres_call(void)
{
        smpc_smc_send(SMPC_SMC_SYSRES, NULL, 0);

        smpc_smc_wait();

        __builtin_unreachable();
}

/// @}

__END_DECLS

#endif /* !_JANUS_SMPC_SMC_H_ */
