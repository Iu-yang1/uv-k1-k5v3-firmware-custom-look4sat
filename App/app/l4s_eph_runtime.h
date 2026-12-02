/* Unified multi-pass firmware-bank call ABI. */
#ifndef L4S_EPH_RUNTIME_H
#define L4S_EPH_RUNTIME_H
#include "l4s_protocol.h"
#include "l4s_eph_store.h"
typedef struct {
    L4S_EphStore store;
    L4S_EphClock clock;
    L4S_EphPass pass;
    uint32_t sync_tick;
    uint16_t index;
    bool initialized;
} L4S_EphCache;
enum { EPH_COMMAND, EPH_TICK, EPH_SELECT, EPH_SAMPLE, EPH_TUNE };
enum { EPH_DIAL_MODE=0, EPH_DIAL_LOW=2, EPH_DIAL_HIGH=3, EPH_DIAL_SCAN=4, EPH_DIAL_TICK=5, EPH_DIAL_STEP=6, EPH_DIAL_DIRECT=7 };
typedef struct {
    L4S_EphCache *cache;
    L4S_State *state;
    const L4S_EphOps *ops;
    const uint8_t *data;
    uint32_t now;
    size_t length;
    uint8_t action,result;
    int8_t direction;
    bool allow_begin;
} L4S_EphCall;
static inline bool eph_busy(const L4S_EphCache *c) {
    return c->store.pending || (c->store.phase>=EPH_ERASE && c->store.phase<=EPH_COMMIT);
}
/* UTC anchor is resident: it does not require a usable asset pack or idle NOR. */
static inline uint8_t eph_sync_clock(L4S_EphCache *c,const uint8_t *p,size_t n,uint32_t now) {
    if(n!=9)return L4S_BAD_LENGTH;
    uint64_t utc=L4S_Read32(p+1)|(uint64_t)L4S_Read32(p+5)<<32;
    if(utc<1577836800000ULL || utc>4102444800000ULL)return L4S_RANGE;
    c->clock.utc_ms=utc;c->clock.tick=now;c->clock.valid=true;c->sync_tick=now;
    return L4S_APPLIED;
}
#endif
