/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_ephemeris.h"
#include <limits.h>

void L4S_EphClockSync(L4S_EphClock *clock, uint64_t utc_ms, uint32_t tick)
{
    *clock = (L4S_EphClock){utc_ms, tick, true};
}

bool L4S_EphClockRead(L4S_EphClock *clock, uint32_t tick, uint64_t *utc_ms)
{
    if (!clock->valid) return false;
    clock->utc_ms += (uint32_t)(tick - clock->tick);
    clock->tick = tick;
    *utc_ms = clock->utc_ms;
    return true;
}

static int32_t interpolate(int32_t a, int32_t b, uint32_t elapsed, uint32_t interval)
{
    /* 16-bit endpoints and <=60 s interval: use 64 bits for the product. */
    const int64_t product = (int64_t)(b - a) * elapsed;
    return a + (int32_t)((product + (product < 0 ? -(int64_t)(interval / 2) :
           (int64_t)(interval / 2))) / interval);
}

static bool valid_angles(const L4S_EphPoint *p)
{
    return p->azimuth_tenths < 3600 && p->elevation_tenths >= -900 &&
           p->elevation_tenths <= 900;
}

bool L4S_EphInterpolate(const L4S_EphPoint *a, const L4S_EphPoint *b,
                        uint32_t elapsed, uint32_t interval, L4S_EphPoint *out)
{
    if (!interval || interval > 60000 || elapsed > interval ||
        !valid_angles(a) || !valid_angles(b)) return false;
    int32_t az = b->azimuth_tenths;
    const int32_t delta = az - a->azimuth_tenths;
    if (delta > 1800) az -= 3600;
    if (delta < -1800) az += 3600;
    az = interpolate(a->azimuth_tenths, az, elapsed, interval);
    *out = (L4S_EphPoint){
        .velocity_half_mps = (int16_t)interpolate(a->velocity_half_mps, b->velocity_half_mps, elapsed, interval),
        .rx_offset_hz = (int16_t)interpolate(a->rx_offset_hz, b->rx_offset_hz, elapsed, interval),
        .tx_offset_hz = (int16_t)interpolate(a->tx_offset_hz, b->tx_offset_hz, elapsed, interval),
        .azimuth_tenths = (uint16_t)((az + 3600) % 3600),
        .elevation_tenths = (int16_t)interpolate(a->elevation_tenths, b->elevation_tenths, elapsed, interval)
    };
    return true;
}

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}

bool L4S_EphDecodePoint(uint8_t encoding, const uint8_t *bytes, unsigned size,
                        L4S_EphPoint *out)
{
    L4S_EphPoint p = {0};
    if (encoding == L4S_EPH_VELOCITY && size == 6) {
        p.velocity_half_mps = (int16_t)read16(bytes);
        bytes += 2;
    } else if (encoding == L4S_EPH_OFFSETS && size == 8) {
        p.rx_offset_hz = (int16_t)read16(bytes);
        p.tx_offset_hz = (int16_t)read16(bytes + 2);
        bytes += 4;
    } else return false;
    p.azimuth_tenths = read16(bytes);
    p.elevation_tenths = (int16_t)read16(bytes + 2);
    if (!valid_angles(&p)) return false;
    *out = p;
    return true;
}

bool L4S_EphDoppler(uint32_t base, int16_t velocity, bool uplink, int32_t *offset)
{
    const int64_t denominator = 599584916LL; /* 2*c, velocity in half m/s */
    int64_t n = (int64_t)base * velocity;
    if (!uplink) n = -n;
    *offset = (int32_t)((n + (n < 0 ? -denominator / 2 : denominator / 2)) / denominator);
    return true;
}

bool L4S_EphTarget(uint32_t base, int32_t offset, int32_t correction,
                   uint16_t step, uint32_t *target)
{
    if (!base || step < 10 || step > 10000 || step % 10) return false;
    int64_t raw = (int64_t)base + offset;
    if (raw <= 0) return false;
    raw = ((raw + step / 2) / step) * step + correction;
    if (raw < 5 || raw > UINT32_MAX - 5) return false;
    *target = (uint32_t)((raw + 5) / 10 * 10);
    return true;
}
