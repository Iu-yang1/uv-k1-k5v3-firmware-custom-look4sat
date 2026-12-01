/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_L4S_EPH_STORE_H
#define APP_L4S_EPH_STORE_H
#include "l4s_ephemeris.h"

enum { EPH_IDLE, EPH_ERASE, EPH_UPLOAD, EPH_VERIFY, EPH_COMMIT,
       EPH_DONE, EPH_FAILED, EPH_CANCELLED };
typedef struct {
    bool (*read)(uint32_t address, void *data, unsigned size);
    bool (*erase)(uint32_t address);
    bool (*program)(uint32_t address, const void *data, unsigned size);
    bool (*busy)(void);
} L4S_EphOps;

typedef struct {
    const L4S_EphOps *ops;
    L4S_EphBank bank;
    uint32_t active, destination, transaction, size, offset, erased, started;
    uint8_t phase, pending_size;
    bool pending, cancel;
    uint8_t chunk[64];
} L4S_EphStore;

void L4S_EphStoreInit(L4S_EphStore *, const L4S_EphOps *);
bool L4S_EphStoreBusy(const L4S_EphStore *);
bool L4S_EphStoreRead(void *, uint32_t, void *, unsigned);
bool L4S_EphStoreBegin(L4S_EphStore *, uint32_t transaction, uint32_t size, uint32_t expected);
bool L4S_EphStorePut(L4S_EphStore *, uint32_t transaction, uint32_t offset,
                     const uint8_t *, unsigned size, uint32_t now);
bool L4S_EphStoreFinish(L4S_EphStore *, uint32_t transaction);
void L4S_EphStoreCancel(L4S_EphStore *);
void L4S_EphStoreTick(L4S_EphStore *, uint32_t now);
#endif
