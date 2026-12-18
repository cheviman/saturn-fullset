/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_ARP_H_
#define _JANUS_ARP_H_

/// @file
/// @brief Declares the cartridge ARP (Active Response Protocol) interface over the SCU bus.

#include <sys/cdefs.h>

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

__BEGIN_DECLS

/// @defgroup ARP Cartridge ARP

/// @addtogroup ARP
/// @{

/// @brief ARP Function types.
typedef enum arp_function_type {
    /// Invalid function.
    ARP_FUNCTION_TYPE_NONE     = 0,
    /// Download function.
    ARP_FUNCTION_TYPE_DOWNLOAD = 1,
    /// Upload function.
    ARP_FUNCTION_TYPE_UPLOAD   = 2,
    /// Upload and execute function.
    ARP_FUNCTION_TYPE_EXEC     = 3
} arp_function_type_t;

/// @brief Callback type.
typedef struct arp_callback arp_callback_t;

/// @brief Callback handler.
typedef void (*arp_callback_handler_t)(const arp_callback_t *);

/// @brief What the ARP function that ran last did: its type, the address and the length of its
/// transfer.
struct arp_callback {
    /// Function recently executed.
    arp_function_type_t function_type;
    /// Address.
    void *ptr;
    /// Length of transfer.
    size_t len;
} __aligned(4);

/// @brief Determine if the ARP is busy.
/// @returns `true` if ARP is busy. Otherwise, `false`.
///
/// ### Example
/// @code{.c}
/// bool busy = arp_busy_status();
/// if (busy) {
/// 	// wait until the ARP port is free
/// }
/// @endcode
extern bool arp_busy_status(void);

/// @brief Perform the ARP handshake.
///
/// @details This function blocks until the handshake is successful.
///
/// @returns `true` if the handshake is successful. Otherwise, `false`.
///
/// ### Example
/// @code{.c}
/// bool ok = arp_sync_nonblock();
/// if (!ok) {
/// 	// handshake failed
/// }
/// @endcode
extern bool arp_sync_nonblock(void);

/// @brief Detect if the ARP cartridge in inserted.
///
/// @note The detection scheme simply checks if the vendor is a valid 16-bit
/// value.
///
/// @returns `true` if the ARP cartridge is detected.
///
/// ### Example
/// @code{.c}
/// if (arp_detect()) {
/// 	// ARP cartridge is present
/// }
/// @endcode
extern bool arp_detect(void);

/// @brief Obtain a copy of the ARP cartridge version string.
///
/// @note This function allocates a 256-byte buffer with malloc(). The caller
/// is responsible for freeing the allocated string.
///
/// @returns A copy of the ARP cartridge version string.
///
/// ### Example
/// @code{.c}
/// char *version = arp_version_string_get(); // 256 bytes from malloc()
/// // the program shows it, then gives it back
/// free(version);
/// @endcode
extern char *arp_version_string_get(void);

/// @brief Read a 32-bit value via the parallel port.
///
/// @note Does not wait for ARP.
///
/// @returns The 32-bit read value.
///
/// ### Example
/// @code{.c}
/// while (arp_busy_status()) {
/// }
/// uint32_t word = arp_long_read();
/// @endcode
extern uint32_t arp_long_read(void);

/// @brief Read a 8-bit value via the parallel port.
///
/// @note Does not wait for ARP.
///
/// @returns The 8-bit read value.
///
/// ### Example
/// @code{.c}
/// while (arp_busy_status()) {
/// }
/// uint8_t byte = arp_byte_read();
/// @endcode
extern uint8_t arp_byte_read(void);

/// @brief Reads an 8-bit value and writes an 8-bit value via the parallel port.
///
/// @details The function polls using @ref arp_busy_status until ARP is no
/// longer busy.
///
/// Once the ARP is free, a byte is read and stored, Then immediately, @p c is
/// written (sent).
///
/// @param c The 8-bit value to exchange.
///
/// @returns The 8-bit read value.
///
/// ### Example
/// @code{.c}
/// uint8_t received = arp_byte_xchg(0x42);
/// @endcode
extern uint8_t arp_byte_xchg(uint8_t c);

/// @brief Set the ARP function callback handler.
///
/// @details The callback is invoked depending on the function invoked within
/// @ref arp_function_nonblock.
///
/// @param handler The handler.
///
/// ### Example
/// @code{.c}
/// static void arp_called(const arp_callback_t *callback)
/// {
/// 	// the ARP asked for function callback->function_type
/// }
///
/// static void start(void)
/// {
/// 	arp_function_callback_set(arp_called);
/// }
/// @endcode
extern void arp_function_callback_set(arp_callback_handler_t handler);

/// @brief Perform ARP functions.
///
/// @details This function performs the following ARP functions:
///  - Download memory from Saturn to host.
///  - Upload binary to Saturn from host and jump (if requested).
///
/// @warning The function still currently blocks.
///
/// ### Example
/// @code{.c}
/// arp_function_nonblock();
/// @endcode
extern void arp_function_nonblock(void);

/// @brief Return to the ARP menu.
///
/// @warning This forcefully jumps to the ARP entry point.
///
/// ### Example
/// @code{.c}
/// arp_return();
/// @endcode
__noreturn extern void arp_return(void);

/// @brief Write a 32-bit value via the parallel port.
///
/// @note Does not wait for ARP.
///
/// @param w The 32-bit value.
///
/// ### Example
/// @code{.c}
/// while (arp_busy_status()) {
/// }
/// extern uint32_t checksum; // the program's own word
/// arp_long_send(checksum); // doesn't wait for the ARP itself
/// @endcode
extern void arp_long_send(uint32_t w);

/// @brief Perform the ARP handshake.
///
/// @details This function blocks until the handshake is successful.
///
/// ### Example
/// @code{.c}
/// arp_sync();
/// @endcode
extern void arp_sync(void);

/// @}

__END_DECLS

#endif /* !_JANUS_ARP_H_ */
