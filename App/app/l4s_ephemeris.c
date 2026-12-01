/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_ephemeris.h"
#include <limits.h>

__attribute__((section(".text.l4s_resident")))
void L4S_EphClockSync(L4S_EphClock *clock, uint64_t utc_ms, uint32_t tick)
{
    *clock = (L4S_EphClock){utc_ms, tick, true};
}

__attribute__((section(".text.l4s_resident")))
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
    const int32_t delta = b - a;
    const uint32_t magnitude = (uint32_t)(delta < 0 ? -delta : delta);
    const int32_t step = (int32_t)((magnitude * elapsed + interval / 2) / interval);
    return a + (delta < 0 ? -step : step);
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
    /* Exact rounded quotient without pulling a general 64-bit divider into
     * the M0+ image. Maximum u32*32768/(2*c) is below 2^18. */
    const uint32_t denominator = 599584916u;
    const uint32_t magnitude = velocity < 0 ? -(int32_t)velocity : velocity;
    uint64_t remainder = (uint64_t)base * magnitude + denominator / 2;
    uint64_t divisor = (uint64_t)denominator << 17;
    uint32_t quotient = 0;
    for (unsigned i = 0; i < 18; ++i) {
        quotient <<= 1;
        if (remainder >= divisor) { remainder -= divisor; quotient |= 1; }
        divisor >>= 1;
    }
    *offset = ((velocity < 0) != !uplink) ? -(int32_t)quotient : (int32_t)quotient;
    return true;
}

bool L4S_EphTarget(uint32_t base, int32_t offset, int32_t correction,
                   uint16_t step, uint32_t *target)
{
    if (!base || step < 10 || step > 10000 || step % 10) return false;
    int64_t raw = (int64_t)base + offset;
    if (raw <= 0 || raw > UINT32_MAX - step) return false;
    raw = (int64_t)(((uint32_t)raw + step / 2) / step) * step + correction;
    if (raw < 5 || raw > UINT32_MAX - 5) return false;
    *target = ((uint32_t)raw + 5) / 10 * 10;
    return true;
}

static uint32_t read32(const uint8_t *p)
{
    return read16(p) | (uint32_t)read16(p + 2) << 16;
}

static uint64_t read64(const uint8_t *p)
{
    return read32(p) | (uint64_t)read32(p + 4) << 32;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *p, unsigned n)
{
    while (n--) {
        crc ^= *p++;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return crc;
}

static unsigned point_size(uint8_t encoding)
{
    return encoding == L4S_EPH_VELOCITY ? 6 :
           encoding == L4S_EPH_OFFSETS ? 8 : 0;
}

static bool read_pass(L4S_EphRead read, void *ctx, const L4S_EphBank *bank,
                      uint32_t offset, L4S_EphPass *out, uint32_t *next)
{
    uint8_t h[L4S_EPH_PASS_HEADER];
    if (offset > bank->used || bank->used - offset < sizeof(h) ||
        !read(ctx, offset, h, sizeof(h))) return false;
    L4S_EphPass p = {
        .norad = read32(h), .start_ms = read64(h + 4),
        .count = read16(h + 12), .interval_ms = read16(h + 14), .encoding = h[16],
        .rx_base_hz = read32(h + 20), .tx_base_hz = read32(h + 24),
        .duration_ms = read32(h + 60), .points_offset = offset + sizeof(h),
        .rx_mode = h[64]&3, .narrow=h[64]>>2, .tx_mode=h[65],
        .step_hz=read16(h+66), .tx_tone=read16(h+68), .rx_tone=read16(h+70),
        .rx_corr=(int32_t)read32(h+72), .tx_corr=(int32_t)read32(h+76)
    };
    unsigned stride = point_size(p.encoding);
    if (!stride || !p.norad || p.rx_base_hz<18000000u || p.rx_base_hz>1300000000u ||
        (p.tx_base_hz && (p.tx_base_hz<18000000u || p.tx_base_hz>1300000000u)) ||
        p.narrow>2 || (p.tx_mode!=0 && p.tx_mode!=3) ||
        p.step_hz<10 || p.step_hz>10000 || p.step_hz%10 ||
        p.rx_corr < -100000 || p.rx_corr>100000 || p.tx_corr < -100000 || p.tx_corr>100000 ||
        p.count < 2 ||
        !p.interval_ms || p.interval_ms > 60000 || !p.duration_ms) return false;
    uint32_t sampled = (uint32_t)(p.count - 1) * p.interval_ms;
    if (p.duration_ms > sampled || p.duration_ms <= sampled - p.interval_ms ||
        p.start_ms > bank->valid_until_ms ||
        sampled > bank->valid_until_ms - p.start_ms ||
        p.count * stride > bank->used - p.points_offset) return false;
    for (unsigned i = 0; i < 16; ++i) {
        p.profile_key[i] = h[28 + i];
        if (h[44 + i] && (h[44 + i] < 32 || h[44 + i] > 126)) return false;
        p.name[i] = (char)h[44 + i];
    }
    *next = p.points_offset + p.count * stride;
    *out = p;
    return true;
}

static bool read_bank(L4S_EphRead read, void *ctx, L4S_EphBank *out, uint32_t marker)
{
    uint8_t h[64];
    if (!read(ctx, 0, h, sizeof(h))) return false;
    if (read32(h) != 0x3245344cu || read16(h + 4) != L4S_EPH_VERSION ||
        read16(h + 6) != L4S_EPH_BANK_HEADER ||
        read32(h + L4S_EPH_COMMIT_OFFSET) != marker ||
        (crc32_update(UINT32_MAX, h, 52) ^ UINT32_MAX) != read32(h + 52)) return false;
    L4S_EphBank bank = {
        .used = read32(h + 8), .generation = read32(h + 12), .count = read16(h + 16),
        .created_ms = read64(h + 24), .valid_until_ms = read64(h + 32),
        .latitude_e7 = (int32_t)read32(h + 40),
        .longitude_e7 = (int32_t)read32(h + 44), .altitude_m = (int32_t)read32(h + 48)
    };
    if (bank.used < L4S_EPH_BANK_HEADER || bank.used > L4S_EPH_BANK_SIZE ||
        bank.valid_until_ms <= bank.created_ms ||
        bank.latitude_e7 < -900000000 || bank.latitude_e7 > 900000000 ||
        bank.longitude_e7 < -1800000000 || bank.longitude_e7 > 1800000000) return false;
    uint32_t crc = UINT32_MAX, expected = read32(h + 20);
    for (uint32_t offset = L4S_EPH_BANK_HEADER; offset < bank.used;) {
        unsigned n = bank.used - offset > sizeof(h) ? sizeof(h) : bank.used - offset;
        if (!read(ctx, offset, h, n)) return false;
        crc = crc32_update(crc, h, n);
        offset += n;
    }
    if ((crc ^ UINT32_MAX) != expected) return false;
    uint32_t offset = L4S_EPH_BANK_HEADER;
    for (uint16_t i = 0; i < bank.count; ++i) {
        L4S_EphPass pass;
        if (!read_pass(read, ctx, &bank, offset, &pass, &offset)) return false;
    }
    if (offset != bank.used) return false;
    *out = bank;
    return true;
}

bool L4S_EphReadBank(L4S_EphRead read, void *ctx, L4S_EphBank *out)
{
    return read_bank(read, ctx, out, L4S_EPH_COMMITTED);
}

bool L4S_EphReadStaged(L4S_EphRead read, void *ctx, L4S_EphBank *out)
{
    return read_bank(read, ctx, out, UINT32_MAX);
}

bool L4S_EphReadPass(L4S_EphRead read, void *ctx, const L4S_EphBank *bank,
                     uint16_t index, L4S_EphPass *out)
{
    if (index >= bank->count) return false;
    uint32_t offset = L4S_EPH_BANK_HEADER;
    for (uint16_t i = 0; i <= index; ++i)
        if (!read_pass(read, ctx, bank, offset, out, &offset)) return false;
    return true;
}

/* Select by bank order, skipping expired records. Initial selection is the
 * earliest surviving pass, and subsequent up/down actions wrap. */
bool L4S_EphSelectPass(L4S_EphRead read, void *ctx, const L4S_EphBank *bank,
                       uint64_t utc, uint16_t *index, int direction, L4S_EphPass *out)
{
    if(utc > bank->valid_until_ms || !bank->count) return false;
    uint32_t offset=L4S_EPH_BANK_HEADER;
    unsigned best=UINT16_MAX, distance=UINT16_MAX;
    L4S_EphPass pass;
    for(unsigned i=0;i<bank->count;i++) {
        if(!read_pass(read,ctx,bank,offset,&pass,&offset))return false;
        if(utc>=pass.start_ms+pass.duration_ms)continue;
        if(*index>=bank->count) {
            if(best!=UINT16_MAX && pass.start_ms>=out->start_ms)continue;
        } else {
            unsigned d=direction<0 ? *index+bank->count-i : i+bank->count-*index;
            if(d>=bank->count)d-=bank->count;
            if(direction && !d)d=bank->count;
            if(d>=distance)continue;
            distance=d;
        }
        *out=pass;best=i;
    }
    if(best==UINT16_MAX)return false;
    *index=(uint16_t)best;return true;
}

static bool read_point(L4S_EphRead read, void *ctx, const L4S_EphPass *pass,
                       unsigned index, L4S_EphPoint *out)
{
    uint8_t bytes[8];
    unsigned stride = point_size(pass->encoding);
    return stride && index < pass->count &&
           read(ctx, pass->points_offset + index * stride, bytes, stride) &&
           L4S_EphDecodePoint(pass->encoding, bytes, stride, out);
}

bool L4S_EphAtTime(L4S_EphRead read, void *ctx, const L4S_EphPass *pass,
                   uint64_t utc_ms, L4S_EphPoint *out)
{
    if (!pass->interval_ms || utc_ms < pass->start_ms ||
        utc_ms - pass->start_ms >= pass->duration_ms) return false;
    uint32_t elapsed = (uint32_t)(utc_ms - pass->start_ms);
    unsigned index = elapsed / pass->interval_ms;
    uint32_t fraction = elapsed % pass->interval_ms;
    if (!read_point(read, ctx, pass, index, out)) return false;
    if (!fraction) return true;
    L4S_EphPoint a = *out, b;
    return read_point(read, ctx, pass, index + 1, &b) &&
           L4S_EphInterpolate(&a, &b, fraction, pass->interval_ms, out);
}
