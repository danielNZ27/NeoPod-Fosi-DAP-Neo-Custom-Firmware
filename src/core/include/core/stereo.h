#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    STEREO_WIDTH_MIN = 0,
    STEREO_WIDTH_MAX = 200,
    STEREO_WIDTH_DEFAULT = 100,
    STEREO_BALANCE_MIN = -10,
    STEREO_BALANCE_MAX = 10,
    STEREO_CROSSFEED_DELAY_SAMPLES = 256,
    STEREO_CROSSFEED_LEVEL_DEFAULT = 60,
    STEREO_CROSSFEED_CUTOFF_HZ = 700,
    STEREO_CROSSFEED_DELAY_US = 300
};

typedef struct StereoChannelState {
    int32_t line[STEREO_CROSSFEED_DELAY_SAMPLES];
    int pos;
    int32_t lp;
} StereoChannelState;

typedef struct Stereo {
    bool crossfeed;
    uint32_t sample_rate;
    int alpha_q15;
    int feed_q15;
    int direct_q15;
    int delay_samples;
    StereoChannelState left;
    StereoChannelState right;
    uint16_t width;
    int8_t balance;
    bool mono;
} Stereo;

void stereo_init(Stereo *stereo);
void stereo_set_sample_rate(Stereo *stereo, uint32_t sample_rate);
void stereo_set_crossfeed(Stereo *stereo, bool enabled);
void stereo_set_width(Stereo *stereo, uint16_t width);
void stereo_set_balance(Stereo *stereo, int8_t balance);
void stereo_set_mono(Stereo *stereo, bool mono);
void stereo_reset(Stereo *stereo);
void stereo_process_frame(Stereo *stereo, int32_t *left, int32_t *right);
