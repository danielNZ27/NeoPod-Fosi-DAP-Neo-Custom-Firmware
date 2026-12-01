#include "core/stereo.h"

#include <stddef.h>

enum {
    Q15_SHIFT = 15,
    Q15_ONE = 1 << Q15_SHIFT,
    DELAY_RESOLUTION_SHIFT = 8,
    WIDTH_UNIT = 100,
    BALANCE_UNIT = 10
};

static const double PI = 3.14159265358979;

static int32_t clamp_sample(int64_t sample)
{
    if (sample > SAMPLE_MAX) {
        return SAMPLE_MAX;
    }
    if (sample < SAMPLE_MIN) {
        return SAMPLE_MIN;
    }
    return (int32_t)sample;
}
