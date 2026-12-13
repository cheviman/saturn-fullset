/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <string.h>

#include <gamemath/color/rgb1555.h>
#include <gamemath/color/rgb888.h>
#include <gamemath/color/hsv.h>

void
rgb1555_rgb888_conv(const rgb1555_t *rgb1555, rgb888_t *result)
{
    *result = RGB1555_RGB888(rgb1555->msb, rgb1555->r, rgb1555->g, rgb1555->b, 0);
}

void
rgb888_rgb1555_conv(const rgb888_t *rgb888, rgb1555_t *result)
{
    *result = RGB888_RGB1555(1, rgb888->r, rgb888->g, rgb888->b);
}

/* hsv_t's hue: 256 a turn, so the byte wraps as angle_t's 16 bits do and each of its values is a hue of its own
 * (with 255 a full turn, 0 and 255 would both be red). */
#define HSV_HUE_TURN            (256UL)
/* The six sixths of a turn the hexcone's hue is measured in: red at 0, yellow at 1, green at 2, cyan at 3, blue at
 * 4, magenta at 5. */
#define HSV_HUE_SIXTHS          (6UL)
#define HSV_HUE_GREEN_SIXTH     (2UL)
#define HSV_HUE_BLUE_SIXTH      (4UL)
/* A component's largest value: saturation and value are 0 to this, as the RGB components are. */
#define HSV_COMPONENT_MAX       (255UL)

/* The hexcone model (Smith, 1978, as Python's colorsys.rgb_to_hsv takes it): value is the largest component,
 * saturation the spread over the value, hue the sixth of the largest component plus the other two's difference
 * over the spread. Each is rounded to the nearest step, a half up (#734). */
void
rgb888_hsv_conv(const rgb888_t *rgb888, hsv_t *result)
{
    const uint32_t r = rgb888->r;
    const uint32_t g = rgb888->g;
    const uint32_t b = rgb888->b;

    const uint32_t max = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
    const uint32_t min = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
    const uint32_t spread = max - min;

    result->v = max;

    if (spread == 0) {
        /* A grey, black included: no hue and no saturation. */
        result->s = 0;
        result->h = 0;

        return;
    }

    /* spread / max, in steps of 1/255, rounded. */
    result->s = ((2 * HSV_COMPONENT_MAX * spread) + max) / (2 * max);

    /* The hue in sixths of a turn times the spread, 0 up to 6 * spread. */
    uint32_t sixths;

    if (r == max) {
        sixths = (g >= b) ? (g - b) : ((HSV_HUE_SIXTHS * spread) - (b - g));
    } else if (g == max) {
        sixths = ((HSV_HUE_GREEN_SIXTH * spread) + b) - r;
    } else {
        sixths = ((HSV_HUE_BLUE_SIXTH * spread) + r) - g;
    }

    /* sixths / (6 * spread) of a turn in HSV_HUE_TURN steps, rounded; a hue that rounds up to a full turn is 0. */
    const uint32_t denominator = HSV_HUE_SIXTHS * spread;
    const uint32_t hue = ((2 * HSV_HUE_TURN * sixths) + denominator) / (2 * denominator);

    result->h = hue & (HSV_HUE_TURN - 1);
}
