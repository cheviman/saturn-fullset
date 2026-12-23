/* -*- mode: c -*- */

static void _sync_init(const dbgio_vdp2_t *params);
static void _sync_flush(void);

const dbgio_dev_ops_t __dbgio_dev_ops_vdp2 = {
    .dev            = DBGIO_DEV_VDP2,
    .default_params = &_default_params,
    .init           = (dev_ops_init_t)_sync_init,
    .deinit         = _shared_deinit,
    .display_set    = _shared_display_set,
    .font_load      = _shared_font_load,
    .puts           = _shared_puts,
    .printf         = _shared_printf,
    .flush          = _sync_flush
};

static void
_sync_init(const dbgio_vdp2_t *params)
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
_sync_flush(void)
{
    if (_dev_state == NULL) {
        return;
    }

    if ((_dev_state->state & STATE_INITIALIZED) == 0x00) {
        return;
    }

    /* What a UTF-8 sequence still holds is drawn before the buffer goes out
     * (#38, cons.c) */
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

    /* #952. Only the rows written since the last flush. Clean before the transfer starts: a row written while it
     * runs is marked again, and goes with the next flush */
    const uint32_t offset = first * _dev_state->page_stride;
    const uint32_t bytes = (last - first + 1) * _dev_state->page_stride * sizeof(*_dev_state->page_ptr);

    _rows_clean(first, last);

    scu_dma_transfer(2, &plane[offset], &_dev_state->page_ptr[offset], bytes);

    const uint8_t state_mask = STATE_BUFFER_FLUSHING |
      STATE_BUFFER_FORCE_FLUSHING;

    _dev_state->state &= ~state_mask;

    _dev_state->state |= STATE_INITIALIZED;
}
