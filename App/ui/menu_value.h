/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef UI_MENU_VALUE_H
#define UI_MENU_VALUE_H
#include <stddef.h>
#include <stdint.h>
enum {
    MV_NONE,
    MV_SQL,
    MV_ABR,
    MV_AUTOLK,
    MV_TOT,
    MV_SAVE,
    MV_SC_REV,
    MV_RP_STE,
    MV_D_PRE,
    MV_D_HOLD,
    MV_CW_FREQ,
    MV_CW_SIDETONE_LEVEL,
    MV_CW_KEY_WPM,
    MV_CW_BKIN,
    MV_CW_HANG,
    MV_CW_MSG_REPEAT,
    MV_CW_ROGER_DITS,
    MV_SET_OFF
};
typedef struct {
    int32_t value;
    uint8_t kind;
    char *text;
    uint8_t *gauge_line, *gauge_min, *gauge_max;
    const char *off;
    int (*format)(char *, size_t, const char *, ...);
} MenuValueContext;
#endif
