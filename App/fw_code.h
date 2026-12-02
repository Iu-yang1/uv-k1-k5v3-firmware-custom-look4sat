/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef FW_CODE_H
#define FW_CODE_H
#include <stdbool.h>
#include <stdint.h>

/* One firmware-bound, independently linked synchronous code bank.
 * Not a third-party app format. Code and constants are in the same bank.
 * No nested bank calls or use of the sector-cache workspace by callbacks.
 * Raw NOR command callbacks may start erase/program operations provided
 * the command consumes its input synchronously and bank loading waits
 * until WIP clears. No callback may retain a bank-local pointer. */
#define FW_CODE_VMA 0x20000280u
#define FW_CODE_MAX 4096u
typedef struct {
    const uint8_t *bytes;
    uint32_t crc;
    uint16_t size;   /* decoded length */
    uint16_t packed; /* equal to size for direct DMA reads */
} FW_CodeImage;
bool FW_CODE_Run(const FW_CodeImage *image, const void *context);
#endif
