/* Pure UI event ABI: no RF or flash I/O inside the bank. */
#ifndef APP_L4S_OPERATOR_H
#define APP_L4S_OPERATOR_H
#include "l4s_protocol.h"
enum { L4S_VIEW_VFO, L4S_VIEW_POLAR, L4S_VIEW_DIAL, L4S_VIEW_CW, L4S_VIEW_MENU, L4S_VIEW_ENTRY, L4S_VIEW_INPUT };
enum { OP_NONE, OP_USED, OP_MENU, OP_CW_MENU, OP_CAL, OP_DIAL, OP_INPUT, OP_TEXT, OP_STOP };
typedef struct {
    uint8_t action; /* 3: operator key in the storage/render bank */
    L4S_State *state;
    uint32_t now;
    KEY_Code_t key;
    bool held;
    uint8_t result;
    int8_t argument;
} L4S_OperatorCall;
#endif
