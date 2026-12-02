/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_io.h"
#include <string.h>
bool L4S_SendCommandReply(L4S_ReplyBuffer *buffer, const uint8_t *data, size_t size,
                          int (*submit)(const uint8_t *, size_t))
{
    if (buffer->busy || !size || size>sizeof(buffer->data)) return false;
    memcpy(buffer->data,data,size);
    buffer->busy=true;
    if (submit(buffer->data,size)<0) { buffer->busy=false; return false; }
    return true;
}
bool L4S_SendReply(L4S_ReplyBuffer *buffer, bool dtr, const uint8_t *data, size_t size,
                   int (*submit)(const uint8_t *, size_t))
{
    return dtr && size<=L4S_MAX_BODY+8 && L4S_SendCommandReply(buffer,data,size,submit);
}
void L4S_ReplyComplete(L4S_ReplyBuffer *buffer) { buffer->busy=false; }
bool L4S_FilterKey(L4S_State *state, KEY_Code_t key, bool pressed, bool *release_latch)
{
    if (*release_latch) {
        if (!pressed) *release_latch=false;
        return true;
    }
    if (!L4S_Tracking(state)) return false;
    if(pressed && key>=KEY_5 && key<=KEY_7){
        state->tracking_view=key==KEY_7?0:key-KEY_5+1;
        if(state->tracking_view!=2)state->scan_flags&=~L4S_SCAN_RUNNING;
    }
    if (key==KEY_EXIT && pressed) {
        *release_latch=true;
        L4S_Abort(state,L4S_CANCELLED);
    }
    return true; /* Consume other keys; physical PTT has its own path. */
}
