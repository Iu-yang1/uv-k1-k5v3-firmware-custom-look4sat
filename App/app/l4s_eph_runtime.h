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
enum { EPH_COMMAND, EPH_TICK, EPH_SELECT, EPH_SAMPLE };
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
#endif
