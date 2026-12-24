/**
 *    Name:         profile.h
 *    Description:  Profiling zones (#693): the parts of a program, named, whose start and end the emulator records
 *                  on the SH-2 that runs them; nothing in the program unless its build asks for them
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *        void ai_update(void)
 *        {
 *            PROFILE_ZONE("ai");           // from here to the end of the block
 *            ...
 *        }
 *
 *        PROFILE_BEGIN("draw list");       // or between two calls, which may be in two functions
 *        ...
 *        PROFILE_END("draw list");
 *
 *    The build asks for them with saturn_add_disc(... PROFILE) or saturn_add_program's, which defines JANUS_PROFILE.
 *    Without it every macro here compiles to nothing: no code, no name, and the name's argument isn't evaluated, so
 *    the program is the one it would be without the macros, byte for byte (sdk/tests/profile_zones.py checks it).
 *
 *    With it, a zone's start writes the address of its name to PROFILE_BEGIN_ADDR, and its end to PROFILE_END_ADDR:
 *    one longword store each, which the native emulator's `chevoz_headless --zones <file>` takes and nothing else
 *    sees. The file is a Perfetto trace (Chrome's trace event JSON, which ui.perfetto.dev opens): each zone's
 *    start and length in cycles of the SH-2 that ran it, the master's and the slave's side by side, with each
 *    V-blank in and the VDP1's drawings. Zones nest; an end closes the innermost zone open on that CPU, which must
 *    have the same name (the names are compared, not the addresses, so PROFILE_BEGIN and PROFILE_END may each
 *    have their own copy of the text).
 *
 *    What a zone costs, with PROFILE: the two stores, each a longword write that leaves through the cache-through
 *    partition to the A-bus, and the address of the name loaded before it. The zone's length counts its start's
 *    store and not its end's. sdk/tests/profile_zones.py measures zones of known length on the native within
 *    PROFILE's tolerance there.
 *
 *    From anywhere: the master, the slave, an interrupt handler (a handler's zone nests in what it interrupted).
 */

#ifndef _JANUS_KERNEL_SYS_PROFILE_H_
#define _JANUS_KERNEL_SYS_PROFILE_H_

/// @file
/// @brief Profiling zones (#693): macros that record the start and end of named regions on the SH-2.
/// @details When JANUS_PROFILE is set, each zone writes its name's address to PROFILE_BEGIN_ADDR or
/// PROFILE_END_ADDR;
/// without it every macro compiles to nothing and the program is byte for byte what it would be without
/// them.

#include <stdint.h>
#include <sys/cdefs.h>

#include <scu/map.h>

__BEGIN_DECLS

/// @defgroup PROFILE Profiling zones

/// @addtogroup PROFILE
/// @{

/// @brief Where a zone's start is written: CS0's 0x00100010, beside the
/// Mednafen debug port (0x00100001, dbgio's DBGIO_DEV_MEDNAFEN_DEBUG). A
/// Saturn with nothing in the slot, or a cartridge with nothing at 0x021xxxxx,
/// drops the write; the native emulator does too, with --zones on or off
/// (docs/decisions.md, #207 and #693).
#define PROFILE_BEGIN_ADDR      CS0(0x00100010UL)
/// @brief Where a zone's end is written.
#define PROFILE_END_ADDR        CS0(0x00100014UL)

/* The console's side, the same zones timed by perf_meter's FRT counters (#29), is not there yet: a PROFILE build is
 * for the emulator (#712). //? Not run on a console: whether a longword write to an empty CS0 costs there what it costs on
 * the native is not measured (the console probe of #117's A-bus figures has no write to CS0):
 * sdk/tests/console_probes's zone_cost asks it, with each SH-2's FRT over the same three zones (#712) */

#if defined(JANUS_PROFILE) && JANUS_PROFILE

static inline void
__profile_write(uint32_t address, const char *name)
{
        /* The compiler moves no memory access across the store: what the zone holds stays inside it */
        __asm__ volatile ("" : : : "memory");
        *(volatile uint32_t *)address = (uint32_t)name;
        __asm__ volatile ("" : : : "memory");
}

static inline const char *
__profile_zone_begin(const char *name)
{
        __profile_write(PROFILE_BEGIN_ADDR, name);

        return name;
}

static inline void
__profile_zone_end(const char * const *name)
{
        __profile_write(PROFILE_END_ADDR, *name);
}

#define __PROFILE_JOIN2(a, b) a##b
#define __PROFILE_JOIN(a, b) __PROFILE_JOIN2(a, b)

/// @brief A zone from here to the end of the enclosing block, however it is
/// left (a return, a break, a goto out of it). @p name is a string literal.
#define PROFILE_ZONE(name)                                                     \
        static const char __PROFILE_JOIN(__profile_name_, __LINE__)[] = name;  \
        const char * const __PROFILE_JOIN(__profile_zone_, __LINE__)           \
            __attribute__ ((cleanup (__profile_zone_end))) =                   \
            __profile_zone_begin(__PROFILE_JOIN(__profile_name_, __LINE__))

/// @brief A zone's start. @p name is a string literal, the same text as its
/// PROFILE_END's.
#define PROFILE_BEGIN(name)     __profile_write(PROFILE_BEGIN_ADDR, (name))

/// @brief A zone's end.
#define PROFILE_END(name)       __profile_write(PROFILE_END_ADDR, (name))

#else /* !JANUS_PROFILE */

/// @brief Expands to ((void)0) when JANUS_PROFILE is not set; a zone from here to the end of the block.
/// @param name A string literal naming the zone.
#define PROFILE_ZONE(name)      ((void)0)
/// @brief Expands to ((void)0) when JANUS_PROFILE is not set; a zone's start.
/// @param name A string literal naming the zone.
#define PROFILE_BEGIN(name)     ((void)0)
/// @brief Expands to ((void)0) when JANUS_PROFILE is not set; a zone's end.
/// @param name A string literal naming the zone.
#define PROFILE_END(name)       ((void)0)

#endif /* JANUS_PROFILE */

/// @}

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_PROFILE_H_ */
