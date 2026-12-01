/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_code_loader.h"
#include "apps/app_overlay.h"
#include "driver/py25q16.h"
#include "fw_assets.h"
#include <stdint.h>

extern const uint8_t __l4s_eph_asset[], __l4s_eph_size[];
extern const uint8_t __l4s_ui_asset[], __l4s_ui_size[];

/* Each caller loads immediately before a bounded synchronous invocation.
 * No module may invoke a sector-cache writer, a modal overlay or the other
 * module. Interrupt handlers must not access this main-loop workspace. */
bool L4S_LoadCode(bool ui)
{
    if (!FW_ASSETS_IsValid() || APP_OverlayRunning() || PY25Q16_ProfileBusy()) return false;
    const uint8_t *src = ui ? __l4s_ui_asset : __l4s_eph_asset;
    const uint32_t size = (uint32_t)(ui ? __l4s_ui_size : __l4s_eph_size);
    if (!size || size > APP_OVERLAY_MAX) return false;
    PY25Q16_InvalidateCache();
    FW_ASSETS_Read(src, PY25Q16_OverlayBuffer(), size);
    return true;
}
