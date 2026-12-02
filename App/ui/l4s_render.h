/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef UI_L4S_RENDER_H
#define UI_L4S_RENDER_H
#include <stddef.h>
#include "app/l4s_protocol.h"
#include "app/l4s_store.h"
#include "app/l4s_macros.h"
#include "app/l4s_operator.h"

enum { L4S_RENDER_STATUS, L4S_RENDER_MENU, L4S_RENDER_STORAGE, L4S_RENDER_COUNT };
typedef struct {
    void (*clear)(void);
    void (*small)(const char *,uint8_t,uint8_t,uint8_t);
    void (*large)(const char *,uint8_t,uint8_t,uint8_t,uint8_t);
    void (*blit)(void);
    void (*frequency)(const char *,uint8_t,uint8_t,bool);
    void (*bold)(const char *,uint8_t,uint8_t,uint8_t);
    void (*line)(int16_t,int16_t,int16_t,int16_t);
    int (*format)(char *,size_t,const char *,...);
    uint16_t (*tone_value)(uint8_t);
    void (*format_tone)(uint16_t,char *,unsigned);
    void (*smallest)(const char *,uint8_t,uint8_t,bool,bool);
    void (*inverse)(const char *,uint8_t,uint8_t,bool,bool,uint8_t);
} L4S_RenderOps;
typedef struct {
    uint8_t action; /* 0 render, 1 menu key (separate layout), 2 details */
    const L4S_State *state;
    const L4S_MenuState *menu;
    const L4S_Store *store;
    const L4S_Macros *macros;
    const L4S_RenderOps *ops;
    bool macro_busy, store_busy;
    uint64_t utc_ms;
    const char *cw_tail;
} L4S_RenderContext;
#endif
