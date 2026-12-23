/* -*- mode: c -*- */

static void _async_init(const dbgio_vdp2_t *params);
static void _async_flush(void);

static void _dma_handler_flush(void *work);
static void _rows_late_send(void) __noinline;

const dbgio_dev_ops_t __dbgio_dev_ops_vdp2_async = {
    .dev            = DBGIO_DEV_VDP2_ASYNC,
    .default_params = &_default_params,
    .init           = (dev_ops_init_t)_async_init,
    .deinit         = _shared_deinit,
    .display_set    = _shared_display_set,
    .font_load      = _shared_font_load,
    .puts           = _shared_puts,
    .printf         = _shared_printf,
    .flush          = _async_flush
};

static void
_async_init(const dbgio_vdp2_t *params)
{
    _shared_init(params);

    /* Nothing is started when dbgio's reads don't fit (#345) */
    if (_dev_state == NULL) {
        return;
    }

    /* Return if we're already initialized */
    if ((_dev_state->state & STATE_INITIALIZED) == STATE_INITIALIZED) {
        return;
    }

    _dev_state->state = STATE_INITIALIZED;
}

static void
_async_flush(void)
{
    if (_dev_state == NULL) {
        return;
    }

    if ((_dev_state->state & STATE_INITIALIZED) != STATE_INITIALIZED) {
        return;
    }

    /* Ahead of the dirty test, which it used to follow: both only return.
     * While a flush is under way the buffer drops writes, so what a UTF-8
     * sequence still holds waits for the next flush (#38, cons.c) */
    if ((_dev_state->state & STATE_BUFFER_FLUSHING) == STATE_BUFFER_FLUSHING) {
        return;
    }

    __cons_flush();

    uint32_t first;
    uint32_t last;

    if (!_rows_dirty_get(&first, &last)) {
        return;
    }

    _reads_check();

    _dev_state->state |= STATE_BUFFER_FLUSHING;

    const vdp2_scrn_normal_map_t * const normal_map =
      _dev_state->params.normal_map;

    uint16_t * const plane = (uint16_t *)normal_map->plane_a;

    const uint32_t offset = first * _dev_state->page_stride;
    const uint32_t bytes = (last - first + 1) * _dev_state->page_stride * sizeof(*_dev_state->page_ptr);

    /* #952. Only the rows written since the last flush. The V-blank-in must not come between the transfer's queueing
     * and its callback's: the transfer would go without it, and FLUSHING would stay until another queued one */
    const uint32_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    /* The frame's list has no room (#809): the text stays dirty, and the next flush queues it. The callback, added
     * anyway, ran after the list's transfer and cleared the dirty state of text that hadn't gone (#823) */
    if (!vdp_dma_enqueue(&plane[offset], &_dev_state->page_ptr[offset], bytes)) {
        _dev_state->state &= ~STATE_BUFFER_FLUSHING;
    } else {
        _rows_clean(first, last);

        _dev_state->sent_first = first;
        _dev_state->sent_last = last;

        vdp_dma_callback_add(_dma_handler_flush, NULL);
    }

    cpu_intc_mask_set(sr_mask);
}

/* #952. Runs in the V-blank-in once the queue's transfers have ended. Text printed between the flush and this V
 * blank still reaches the screen in it, as it did when the whole page went */
static void
_dma_handler_flush(void *work __unused)
{
    /* A dbgio_dev_deinit() since the flush */
    if (_dev_state == NULL) {
        return;
    }

    const cell_pair_t * const quads = (const cell_pair_t *)_dev_state->row_dirty;

    /* Mostly nothing was written since the flush: 8 reads */
    if ((quads[0] | quads[1] | quads[2] | quads[3] | quads[4] | quads[5] | quads[6] | quads[7]) != 0) {
        _rows_late_send();
    }

    const uint8_t state_mask = STATE_BUFFER_FLUSHING |
                               STATE_BUFFER_FORCE_FLUSHING;

    _dev_state->state &= ~state_mask;
}

/* The rows written since the flush that it didn't send, copied by the CPU. Those it sent are clean: what was written
 * to them since they were queued was in memory before the transfer read it */
static void
_rows_late_send(void)
{
    const uint32_t stride = _dev_state->page_stride;
    volatile cell_pair_t * const plane = (volatile cell_pair_t *)_dev_state->params.normal_map->plane_a;
    const cell_pair_t * const page = (const cell_pair_t *)_dev_state->page_ptr;

    for (uint32_t row = 0; row < _dev_state->page_rows; row++) {
        if (_dev_state->row_dirty[row] == 0) {
            continue;
        }

        _dev_state->row_dirty[row] = 0;

        if ((row >= _dev_state->sent_first) && (row <= _dev_state->sent_last)) {
            continue;
        }

        const uint32_t first = (row * stride) / 2;

        for (uint32_t i = first; i < (first + (stride / 2)); i++) {
            plane[i] = page[i];
        }
    }
}
