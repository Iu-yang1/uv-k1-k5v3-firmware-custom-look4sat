/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#include "fw_code.h"
#include "fw_assets.h"
#include "apps/app_overlay.h"
#include "apps/app_banked.h"
#include "driver/mb_flash.h"
#include "driver/py25q16.h"
#include "py32f0xx.h"

static bool read_code(void *ctx,uint16_t offset,void *dst,uint16_t length)
{
    FW_ASSETS_Read((const uint8_t *)ctx+offset,dst,length);
    return true;
}

bool FW_CODE_Run(const FW_CodeImage *image, const void *context)
{
    uint8_t *const workspace=PY25Q16_OverlayBuffer();
    if (!FW_ASSETS_IsValid() || APP_OverlayRunning() ||
        (uintptr_t)workspace != FW_CODE_VMA ||
        image->size < 2u || image->size > FW_CODE_MAX)
        return false;
    /* FW_ASSETS_Read waits for SPI WIP, so it cannot fetch a partial bank
     * from a concurrent Store/Macro flash transaction. No write is pending
     * in the cache; invalidate both before and after borrowing its SRAM. */
    PY25Q16_InvalidateCache();
    if(image->packed==image->size) {
        FW_ASSETS_Read(image->bytes,workspace,image->size);
    } else {
        const AppBankPackage p={read_code,(void *)image->bytes,image->packed,image->size,1};
        const AppBankDescriptor d={0,image->packed,image->size,0,image->crc};
        if(!APP_BankUnpack(&p,&d,workspace))
            return false;
    }
    if (MB_Crc32Bytes(workspace, image->size) != image->crc)
        return false;
    __DSB();
    __ISB();
    void (*entry)(const void *) = (void (*)(const void *))((uintptr_t)workspace | 1u);
    entry(context);
    PY25Q16_InvalidateCache();
    return true;
}
