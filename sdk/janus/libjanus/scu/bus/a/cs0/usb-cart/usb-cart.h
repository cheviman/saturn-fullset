/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_USB_CART_H_
#define _JANUS_USB_CART_H_

/// @file
/// @brief Inline helpers and declarations for byte-level and DMA communication with the USB cart.

#include <sys/cdefs.h>

#include <stdint.h>
#include <stdbool.h>

#include <usb-cart/map.h>

__BEGIN_DECLS

/// @defgroup USB_CART USB Cart

/// @addtogroup USB_CART
/// @{

/// @brief 64-byte packet containing 62-byte payload.
#define USB_CART_OUT_EP_SIZE 62

/// @brief Determine if the receive buffer is full.
///
/// @details When the @c RXF# flag is low, this indicates there is still unread
/// data in the internal receive buffer remaining to be read by the downstream
/// FPGA or micro.
/// @return true when bit 0 of FLAGS (RXF#) reads 1.
///
/// ### Example
/// @code{.c}
/// if (!usb_cart_rxf_full()) {
/// 	// RXF# low: a byte from the host is waiting
/// 	uint8_t value = usb_cart_byte_read();
/// }
/// @endcode
static inline bool __always_inline
usb_cart_rxf_full(void)
{
    return ((MEMORY_READ(8, USB_CART(FLAGS)) & 0x01) == 0x01);
}

/// @brief Determine if the transfer buffer is full.
///
/// @details When the @c TXE# flag is low, this indicates there is enough
/// internal transmit buffer space available for writing data back to the host.
/// @return true when bit 1 of FLAGS (TXE#) reads 1.
///
/// ### Example
/// @code{.c}
/// if (!usb_cart_txe_full()) {
/// 	// TXE# low: room for a byte to the host
/// 	usb_cart_byte_send(0x55);
/// }
/// @endcode
static inline bool __always_inline
usb_cart_txe_full(void)
{
    return ((MEMORY_READ(8, USB_CART(FLAGS)) & 0x02) == 0x02);
}

/// @brief Wait until the receive buffer is not full, but not necessarily empty.
///
/// @details When the @c RXF# flag is low, this indicates there is still unread
/// data in the internal receive buffer remaining to be read by the downstream
/// FPGA or micro.
///
/// ### Example
/// @code{.c}
/// usb_cart_rxf_wait();
/// @endcode
static inline void __always_inline
usb_cart_rxf_wait(void)
{
    while ((usb_cart_rxf_full())) {
    }
}

/// @brief Wait until the transfer buffer is not full, but not necessarily
/// empty.
///
/// @details When the TXE# flag is low, this indicates there is enough internal
/// transmit buffer space available for writing data back to the host.
///
/// ### Example
/// @code{.c}
/// usb_cart_txe_wait();
/// @endcode
static inline void __always_inline
usb_cart_txe_wait(void)
{
    while ((usb_cart_txe_full())) {
    }
}

/// @brief Read a 8-bit value.
///
/// @details Waits until the receive buffer has is non-empty.
///
/// @returns A 8-bit value value read.
///
/// ### Example
/// @code{.c}
/// uint8_t value = usb_cart_byte_read();
/// @endcode
static inline uint8_t __always_inline
usb_cart_byte_read(void)
{
    usb_cart_rxf_wait();

    return MEMORY_READ(8, USB_CART(FIFO));
}

/// @brief Write an 8-bit value.
///
/// @details Waits until the transfer buffer is not full.
///
/// @param c The 8-bit value to write.
///
/// ### Example
/// @code{.c}
/// usb_cart_byte_send(0x55);
/// @endcode
static inline void __always_inline
usb_cart_byte_send(uint8_t c)
{
    usb_cart_txe_wait();
    MEMORY_WRITE(8, USB_CART(FIFO), c);
}

/// @brief Initialize USB cart.
///
/// ### Example
/// @code{.c}
/// usb_cart_init();
/// @endcode
extern void usb_cart_init(void);

/// @brief Reads an 8-bit value and writes an 8-bit value.
///
/// @details The function first waits until the receive buffer is non-empty, the
/// reads a byte then stores the value.
///
/// The function then waits until the transfer buffer is not full to send a
/// byte.
///
/// @param c The 8-bit value to exchange.
///
/// @returns The first 8-bit read value.
///
/// ### Example
/// @code{.c}
/// uint8_t received = usb_cart_byte_xchg(0xAA);
/// @endcode
extern uint8_t usb_cart_byte_xchg(uint8_t c);

/// @brief Read a 32-bit value.
///
/// @details Waits for the receive buffer to be non-empty on every byte.
///
/// @returns The 32-bit read value.
///
/// ### Example
/// @code{.c}
/// uint32_t value = usb_cart_long_read();
/// @endcode
extern uint32_t usb_cart_long_read(void);

/// @brief Write a 32-bit value.
///
/// @note Waits for transfer buffer to be non-full on every byte.
///
/// @param w The 32-bit value.
///
/// ### Example
/// @code{.c}
/// extern const uint32_t value; // the program's word for the host
/// usb_cart_long_send(value); // its upper byte first
/// @endcode
extern void usb_cart_long_send(uint32_t w);

/// @brief Use DMA to read.
///
/// @details This function is synchronous. CPU-DMAC is used to retrieve buffer
/// in chunks of 62 bytes. Any remaining bytes are received byte per byte.
///
/// @warning This function is rather unstable for unknown reasons.
///
/// @param buffer The buffer to write to.
/// @param len    The size of @p buffer in bytes.
///
/// ### Example
/// @code{.c}
/// static uint8_t buffer[USB_CART_OUT_EP_SIZE];
/// usb_cart_dma_read(buffer, sizeof buffer);
/// @endcode
extern void usb_cart_dma_read(void *buffer, uint32_t len);

/// @brief Use DMA to write.
///
/// @details This function is synchronous. CPU-DMAC is used to transfer in
/// chunks of 62 bytes. Any remaining bytes are transferred byte per byte.
///
/// @warning This function is rather unstable for unknown reasons.
///
/// @param buffer The buffer to transfer.
/// @param len    The size of @p buffer in bytes.
///
/// ### Example
/// @code{.c}
/// static uint8_t payload[USB_CART_OUT_EP_SIZE]; // the program's bytes for the host
/// usb_cart_dma_send(payload, sizeof payload);
/// @endcode
extern void usb_cart_dma_send(const void *buffer, uint32_t len);

/// @}

__END_DECLS

#endif /* !_JANUS_USB_CART_H_ */
