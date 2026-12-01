/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_JOURNAL_CODEC_H
#define APP_JOURNAL_CODEC_H
#include <stdbool.h>
#include <stdint.h>

/* RSJ1 compatibility: old ordinary slots 0..63 and hand-off 0x40..0x7f
 * are unchanged. Higher codes are rejected as out-of-range by old firmware,
 * rather than decoded into one of the original 64 slots. Idle stays 0xfe. */
#define APP_JOURNAL_SLOT_COUNT 100u
static inline uint8_t app_journal_encode(uint8_t slot, bool handoff)
{
    if (slot < 64u)
        return (uint8_t)(slot + (handoff ? 64u : 0u));
    return (uint8_t)(slot + (handoff ? 100u : 64u));
}
static inline uint8_t app_journal_decode(uint8_t code, bool *handoff)
{
    *handoff = false;
    if (code < 64u)
        return code;
    if (code < 128u) {
        *handoff = true;
        return (uint8_t)(code - 64u);
    }
    if (code < 164u)
        return (uint8_t)(code - 64u);
    if (code < 200u) {
        *handoff = true;
        return (uint8_t)(code - 100u);
    }
    return code; /* idle/invalid -> no resume */
}
#endif
