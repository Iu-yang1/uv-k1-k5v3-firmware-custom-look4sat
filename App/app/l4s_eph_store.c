/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_eph_store.h"
#include <string.h>

typedef struct { const L4S_EphOps *ops; uint32_t base; } Reader;
static bool read_at(void *ctx, uint32_t offset, void *data, unsigned size)
{
    const Reader *r = ctx;
    return offset <= L4S_EPH_BANK_SIZE && size <= L4S_EPH_BANK_SIZE - offset &&
           r->ops->read(r->base + offset, data, size);
}

bool L4S_EphStoreRead(void *ctx, uint32_t offset, void *data, unsigned size)
{
    const L4S_EphStore *s = ctx;
    Reader reader = {s->ops, s->active};
    return s->active && !s->ops->busy() && read_at(&reader, offset, data, size);
}

void L4S_EphStoreInit(L4S_EphStore *s, const L4S_EphOps *ops)
{
    memset(s, 0, sizeof(*s));
    s->ops = ops;
    Reader r = {ops, L4S_EPH_BANK_A};
    if (L4S_EphReadBank(read_at, &r, &s->bank)) s->active = r.base;
    r.base = L4S_EPH_BANK_B;
    L4S_EphBank other;
    if (L4S_EphReadBank(read_at, &r, &other) &&
        (!s->active || (int32_t)(other.generation - s->bank.generation) > 0)) {
        s->bank = other;
        s->active = r.base;
    }
}

__attribute__((section(".text.l4s_resident")))
bool L4S_EphStoreBusy(const L4S_EphStore *s)
{
    return s->pending || (s->phase >= EPH_ERASE && s->phase <= EPH_COMMIT);
}

/* A separate, never-erased ownership sector makes even a torn bank-header
 * erase/program recoverable. Claim a bank only after checking its prior data.
 * NOR can finish a partially programmed ownership token (only 1->0 bits). */
static const uint8_t owner_tags[2][16]={
    {'L','4','E','2','-','O','W','N','-','A',0xc3,0x3c,0x5a,0xa5,0x96,0x69},
    {'L','4','E','2','-','O','W','N','-','B',0xc3,0x3c,0x5a,0xa5,0x96,0x69}
};
static unsigned owner_index(uint32_t base){return base==L4S_EPH_BANK_B;}
/* -1 = foreign data, 0 = blank/partially programmed, 1 = owned. */
static int ownership(const L4S_EphStore *s,uint32_t base)
{
    uint8_t buf[64];unsigned index=owner_index(base);int complete=1;
    for(unsigned off=0;off<4096;off+=sizeof(buf)){
        if(!s->ops->read(L4S_EPH_META+off,buf,sizeof(buf)))return -1;
        for(unsigned i=0;i<sizeof(buf);i++){
            unsigned pos=off+i;
            if(pos<32){
                uint8_t expected=owner_tags[pos/16][pos%16];
                if((buf[i]&expected)!=expected)return -1;
                if(pos/16==index&&buf[i]!=expected)complete=0;
            }else if(buf[i]!=0xff)return -1;
        }
    }
    return complete;
}

/* Before claiming, preserve any data which is not an L4E2 bank. */
static bool bank_owned(const L4S_EphStore *s, uint32_t base)
{
    uint8_t data[64];
    if (!s->ops->read(base, data, sizeof(data))) return false;
    if (!memcmp(data, "L4E2", 4)) return true;
    for (uint32_t offset = 0; offset < L4S_EPH_BANK_SIZE; offset += sizeof(data)) {
        if (!s->ops->read(base + offset, data, sizeof(data))) return false;
        for (unsigned i = 0; i < sizeof(data); ++i)
            if (data[i] != 0xff) return false;
    }
    return true;
}

bool L4S_EphStoreBegin(L4S_EphStore *s, uint32_t transaction, uint32_t size, uint32_t expected)
{
    if (!transaction || size < L4S_EPH_BANK_HEADER + L4S_EPH_PASS_HEADER + 12 || size > L4S_EPH_BANK_SIZE ||
        expected != s->bank.generation || L4S_EphStoreBusy(s) || s->ops->busy()) return false;
    s->destination = s->active == L4S_EPH_BANK_A ? L4S_EPH_BANK_B : L4S_EPH_BANK_A;
    int owned=ownership(s,s->destination);
    if(owned<0 || (!owned&&!bank_owned(s,s->destination)))return false;
    s->transaction = transaction;
    s->size = size;
    s->offset = 0;
    s->erased = owned?4096:0;
    s->cancel = false;
    s->phase = EPH_ERASE;
    return true;
}

static void pending(L4S_EphStore *s, unsigned size, uint32_t now)
{
    s->pending = true;
    s->pending_size = size;
    s->started = now;
}

bool L4S_EphStorePut(L4S_EphStore *s, uint32_t transaction, uint32_t offset,
                     const uint8_t *data, unsigned size, uint32_t now)
{
    if (transaction != s->transaction || s->phase != EPH_UPLOAD || s->pending ||
        offset != s->offset || offset >= s->size || !size ||
        size != (s->size - offset < 64 ? s->size - offset : 64)) return false;
    memcpy(s->chunk, data, size);
    if (!offset) {
        if (memcmp(data, "L4E2", 4)) return false;
        /* The transport image contains CMIT; the radio owns the durable marker. */
        memset(s->chunk + L4S_EPH_COMMIT_OFFSET, 0xff, 4);
    }
    if (!s->ops->program(s->destination + offset, s->chunk, size)) return false;
    pending(s, size, now);
    return true;
}

bool L4S_EphStoreFinish(L4S_EphStore *s, uint32_t transaction)
{
    if (transaction != s->transaction || s->phase != EPH_UPLOAD || s->pending ||
        s->offset != s->size) return false;
    s->phase = EPH_VERIFY;
    return true;
}

__attribute__((section(".text.l4s_resident")))
void L4S_EphStoreCancel(L4S_EphStore *s)
{
    if (L4S_EphStoreBusy(s) && s->phase != EPH_COMMIT) s->cancel = true;
}

void L4S_EphStoreTick(L4S_EphStore *s, uint32_t now)
{
    if (s->pending) {
        if (s->ops->busy()) {
            if ((uint32_t)(now - s->started) > 3000) s->phase = EPH_FAILED;
            return;
        }
        s->pending = false;
        if (s->phase == EPH_FAILED) return;
        if(s->phase==EPH_ERASE && s->pending_size && ownership(s,s->destination)!=1){
            s->phase=EPH_FAILED;return;
        }
        if (s->phase == EPH_UPLOAD) {
            uint8_t readback[64];
            if (!s->ops->read(s->destination + s->offset, readback, s->pending_size) ||
                memcmp(readback, s->chunk, s->pending_size)) {
                s->phase = EPH_FAILED;
                return;
            }
            s->offset += s->pending_size;
        }
    }
    if (s->cancel) {
        s->cancel = false;
        s->phase = EPH_CANCELLED;
        return;
    }
    Reader reader = {s->ops, s->destination};
    if (s->phase == EPH_ERASE) {
        if(!s->erased){
            unsigned index=owner_index(s->destination);
            if(!s->ops->program(L4S_EPH_META+index*16,owner_tags[index],16)){
                s->phase=EPH_FAILED;return;
            }
            s->erased=4096;
            pending(s,16,now);
            return;
        }
        if (s->erased > L4S_EPH_BANK_SIZE) { s->phase = EPH_UPLOAD; return; }
        const uint32_t offset = s->erased == L4S_EPH_BANK_SIZE ? 0 : s->erased;
        if (!s->ops->erase(s->destination + offset)) { s->phase = EPH_FAILED; return; }
        s->erased += 4096;
        pending(s, 0, now);
    } else if (s->phase == EPH_VERIFY) {
        L4S_EphBank candidate;
        if (!L4S_EphReadStaged(read_at, &reader, &candidate) ||
            candidate.used != s->size || candidate.generation != s->bank.generation + 1) {
            s->phase = EPH_FAILED;
            return;
        }
        static const uint8_t marker[] = {'C','M','I','T'};
        if (!s->ops->program(s->destination + L4S_EPH_COMMIT_OFFSET, marker, sizeof(marker))) {
            s->phase = EPH_FAILED;
            return;
        }
        s->phase = EPH_COMMIT;
        pending(s, 0, now);
    } else if (s->phase == EPH_COMMIT) {
        L4S_EphBank candidate;
        if (!L4S_EphReadBank(read_at, &reader, &candidate)) {
            s->phase = EPH_FAILED;
            return;
        }
        s->bank = candidate;
        s->active = s->destination;
        s->phase = EPH_DONE;
    }
}
