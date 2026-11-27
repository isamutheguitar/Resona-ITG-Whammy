// params.h: parameters for Whammy DSP (org.itg.whammy-dsp).
#ifndef PARAMS_H
#define PARAMS_H

#include <stdint.h>

#include <resona/module.h>

enum Param : uint32_t {
    P_PEDAL = 0,
    P_MODE,
    P_MIX,
    P_COUNT,
};

// name (12 characters at most), minimum, maximum, default, unit
const resona_param kParams[P_COUNT] = {
    {"PEDAL",   0.0f, 127.0f,   0.0f, ""},
    {"MODE",    0.0f,   3.0f,   0.0f, ""},
    {"MIX",     0.0f, 100.0f, 100.0f, "%"},
};

#endif
