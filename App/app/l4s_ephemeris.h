/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_L4S_EPHEMERIS_H
#define APP_L4S_EPHEMERIS_H
#include <stdbool.h>
#include <stdint.h>

#define L4S_EPH_BANK_A 0x1AA000u
#define L4S_EPH_BANK_B 0x1BA000u
#define L4S_EPH_BANK_SIZE 0x10000u
#define L4S_EPH_BANK_HEADER 256u
#define L4S_EPH_PASS_HEADER 64u
#define L4S_EPH_VERSION 1u
#define L4S_EPH_VELOCITY 1u
#define L4S_EPH_OFFSETS 2u

/* Runtime-only UTC anchor: never persist as evidence of a live clock.
 * Refresh by polling more frequently than one TIM2 wrap. */
typedef struct {
    uint64_t utc_ms;
    uint32_t tick;
    bool valid;
} L4S_EphClock;

typedef struct {
    int16_t velocity_half_mps;
    int16_t rx_offset_hz, tx_offset_hz;
    uint16_t azimuth_tenths;
    int16_t elevation_tenths;
} L4S_EphPoint;

void L4S_EphClockSync(L4S_EphClock *, uint64_t utc_ms, uint32_t tick);
bool L4S_EphClockRead(L4S_EphClock *, uint32_t tick, uint64_t *utc_ms);
/* frac_ms <= interval_ms <= 60000. Endpoints must be valid angles. */
bool L4S_EphInterpolate(const L4S_EphPoint *, const L4S_EphPoint *,
                       uint32_t frac_ms, uint32_t interval_ms, L4S_EphPoint *);
bool L4S_EphDecodePoint(uint8_t encoding, const uint8_t *bytes, unsigned size,
                        L4S_EphPoint *);
bool L4S_EphDoppler(uint32_t base_hz, int16_t velocity_half_mps,
                    bool uplink, int32_t *offset_hz);
/* Quantize the raw target before applying calibration once, then align to 10 Hz. */
bool L4S_EphTarget(uint32_t base_hz, int32_t offset_hz, int32_t correction_hz,
                   uint16_t step_hz, uint32_t *target_hz);
#endif
