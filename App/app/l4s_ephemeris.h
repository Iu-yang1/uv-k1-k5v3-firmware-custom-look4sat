/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef L4S_EPHEMERIS_H
#define L4S_EPHEMERIS_H
#include "l4s_protocol.h"

/* Two shared, previously unused sectors between macro banks and RX/TX log. */
#define L4S_EPH_A 0x016000u
#define L4S_EPH_B 0x017000u
#define L4S_EPH_MAGIC 0x3145344cu /* L4E1 */
#define L4S_EPH_SECTOR 4096u
#define L4S_EPH_CLOCK_MAX 86400000u
typedef struct {
    uint32_t magic,start_utc;
    uint16_t count,step_ms;
    uint32_t rx_base,tx_base;
    int32_t rx_corr,tx_corr;
    uint32_t generation;
    uint16_t step_hz,data_crc,header_crc;
    uint8_t rx_mode,tx_mode,narrow,tx_tone,rx_tone,reserved;
    uint8_t key[16];
    char name[16];
    uint32_t los_offset_ms; /* exact LOS relative to start_utc; 0 = last sample */
} L4S_EphHeader;
typedef struct {
    uint16_t az;
    int16_t el,rate; /* 0.1 degree, 0.1 degree, signed m/s */
} L4S_EphPoint;
_Static_assert(sizeof(L4S_EphHeader)==80 && offsetof(L4S_EphHeader,key)==44 &&
               sizeof(L4S_EphPoint)==6,"L4E1 wire ABI");
#define L4S_EPH_MAX_POINTS ((L4S_EPH_SECTOR-sizeof(L4S_EphHeader))/sizeof(L4S_EphPoint))

typedef struct {
    void (*read)(uint32_t,void *,unsigned);
    bool (*erase)(uint32_t);
    bool (*program)(uint32_t,const void *,unsigned);
    uint16_t (*crc)(uint16_t,const uint8_t *,size_t);
} L4S_EphOps;
typedef struct {
    L4S_EphHeader header;
    uint32_t sync_utc,sync_tick,address;
    uint16_t sync_ms,next;
    bool clock_valid,uploading,committing;
} L4S_EphCache;
enum { EPH_COMMAND, EPH_LOAD, EPH_SAMPLE };
typedef struct {
    L4S_EphCache *cache;
    L4S_State *state;
    const L4S_EphOps *ops;
    const uint8_t *data;
    uint32_t now;
    size_t length;
    uint8_t action,result;
    bool allow_begin;
} L4S_EphCall;
#endif
