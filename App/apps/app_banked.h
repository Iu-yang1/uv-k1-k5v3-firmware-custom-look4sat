/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_BANKED_H
#define APP_BANKED_H
#include <stdbool.h>
#include <stdint.h>
#define APP_BANK_COUNT_MAX 8u
#define APP_BANK_MESSAGE_MAX 32u
#define APP_BANK_MAGIC 0x314b4246u /* FBK1, stored inside FAP1 */
#define APP_BANK_DIR_SIZE 12u
#define APP_BANK_HEADER_SIZE 8u
typedef bool (*AppBankRead)(void *ctx,uint16_t offset,void *dst,uint16_t size);
typedef struct {
    AppBankRead read;
    void *ctx;
    uint16_t size, execution_max;
    uint8_t count;
} AppBankPackage;
typedef struct {
    uint16_t offset, packed, raw, entry;
    uint32_t crc;
} AppBankDescriptor;
bool APP_BankOpen(AppBankPackage *package,AppBankRead read,void *ctx,
                  uint16_t size,uint16_t execution_max);
bool APP_BankDescriptor(const AppBankPackage *package,uint8_t index,AppBankDescriptor *out);
/* Raw or LZ4 block. Caller verifies descriptor CRC before entry. */
bool APP_BankLoad(const AppBankPackage *package,uint8_t index,uint8_t *dst,
                  AppBankDescriptor *out);
/* Decode a firmware-bound image using the same streaming codec. */
bool APP_BankUnpack(const AppBankPackage *package,const AppBankDescriptor *descriptor,
                    uint8_t *dst);
#endif
