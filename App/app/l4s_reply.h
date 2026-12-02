/* Pure extended reply ABI: basic CAT snapshots and RF operations stay resident. */
#ifndef L4S_REPLY_H
#define L4S_REPLY_H
#include "l4s_protocol.h"
typedef struct {
    const L4S_State *state;
    uint8_t *out;
    uint16_t cmd;
    bool dbm;
    uint16_t (*tone)(uint8_t);
    size_t size;
} L4S_ExtReply;
#endif
