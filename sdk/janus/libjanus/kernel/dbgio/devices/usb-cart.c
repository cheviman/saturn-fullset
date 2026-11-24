/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <usb-cart.h>

#include <internal.h>
#include <dbgio/dbgio-internal.h>

typedef enum state_flags {
    STATE_IDLE            = 0,
    STATE_INITIALIZED     = 1 << 0,
    STATE_BUFFER_DIRTY    = 1 << 1,
    STATE_BUFFER_FLUSHING = 1 << 2
} state_flags_t;

#define BUFFER_FLUSH_POW      5
#define BUFFER_FLUSH_REM_MASK 0x1F

static void _init(const void *params);
static void _deinit(void);
static void _puts(const char *buffer);
static void _printf(const char *format, va_list ap);
static void _flush(void);

static struct {
    FILE file;
    uint8_t buffer[USB_CART_OUT_EP_SIZE];
    size_t count;
} _cookie;

const dbgio_dev_ops_t __dbgio_dev_ops_usb_cart = {
    .dev            = DBGIO_DEV_USB_CART,
    .default_params = NULL,
    .init           = _init,
    .deinit         = _deinit,
    .font_load      = NULL,
    .display_set    = NULL,
    .puts           = _puts,
    .printf         = _printf,
    .flush          = _flush
};

static void
_buffer_send(void)
{
    if (_cookie.count == 0) {
        return;
    }

    /* XXX: Needs to be reworked */
    /* usb_cart_byte_send(SSLOAD_COMM_CMD_LOG); */
    usb_cart_long_send(_cookie.count);

    for (size_t i = 0; i < _cookie.count; i++) {
        usb_cart_byte_send(_cookie.buffer[i]);
    }

    _cookie.count = 0;
}

static int
_file_put(char ch, FILE *f __unused)
{
    _cookie.buffer[_cookie.count++] = ch;

    if (_cookie.count == USB_CART_OUT_EP_SIZE) {
        _buffer_send();
    }

    return (unsigned char)ch;
}

static int
_file_flush(FILE *f __unused)
{
    _buffer_send();

    return 0;
}

static void
_init(const void *params __unused)
{
    /* libyaul's buffer was taken from the program's heap and given back to Janus's own, and picolibc's FILE
     * has no buffer field (#48) */
    _cookie.count = 0;
    _cookie.file = (FILE)FDEV_SETUP_STREAM(_file_put, NULL, _file_flush, _FDEV_SETUP_WRITE);
}

static void
_deinit(void)
{
    fflush(&_cookie.file);
}

static void
_puts(const char *buffer)
{
    (void)fputs(buffer, &_cookie.file);
}

static void
_printf(const char *format, va_list ap)
{
    (void)vfprintf(&_cookie.file, format, ap);
}

static void
_flush(void)
{
    fflush(&_cookie.file);
}
