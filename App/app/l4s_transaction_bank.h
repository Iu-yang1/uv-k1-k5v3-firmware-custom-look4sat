/* Firmware-private synchronous transaction bank ABI. */
#ifndef L4S_TRANSACTION_BANK_H
#define L4S_TRANSACTION_BANK_H
#include <stdint.h>
typedef struct { void *state; uint32_t now,session; } L4S_TransactionCall;
#endif
