/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef UI_MENU_LAYOUT_H
#define UI_MENU_LAYOUT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { ML_SCAN_EDIT, ML_SCAN_SUMMARY, ML_VALUE_TEXT };
typedef struct {
    void (*small)(const char *,uint8_t,uint8_t,uint8_t);
    void (*bold)(const char *,uint8_t,uint8_t,uint8_t);
    void (*large)(const char *,uint8_t,uint8_t,uint8_t,uint8_t);
    void (*cw)(const char *,uint8_t,uint8_t,uint8_t);
    void (*capsule)(const char *,uint8_t,uint8_t,uint8_t);
    bool (*empty_name)(const char *,uint8_t);
    int (*format)(char *,size_t,const char *,...);
} MenuLayoutOps;
typedef struct {
    const MenuLayoutOps *ops;
    union {
        struct {
            const char (*names)[4];
            uint32_t mask;
            uint8_t cursor,count;
        } scan;
        struct {
            char *text;
            bool cw_first;
        } value;
    } input;
    uint8_t mode,x1,x2;
} MenuLayoutContext;
#endif
