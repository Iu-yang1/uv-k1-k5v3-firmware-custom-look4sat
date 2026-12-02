/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s.h"
#include "l4s_render.h"
#include "app/l4s_control.h"
#include "app/cwmacro.h"
#include "driver/st7565.h"
#include "external/printf/printf.h"
#include "ui/helper.h"

static void render_line(int16_t x1,int16_t y1,int16_t x2,int16_t y2)
{
    UI_DrawLineBuffer(gFrameBuffer,x1,y1,x2,y2,true);
}
#ifdef ENABLE_L4S_RENDER_BANKS
#include "fw_code.h"
extern const FW_CodeImage l4s_render_images[L4S_RENDER_COUNT];
#else
#include "l4s_render.inc"
#endif

static const L4S_RenderOps render_ops = {
    .clear=UI_DisplayClear, .small=UI_PrintStringSmallNormal,
    .large=UI_PrintString, .blit=ST7565_BlitFullScreen,
    .frequency=UI_DisplayFrequency,.bold=UI_PrintStringSmallBold,.line=render_line,
    .format=snprintf_,
    .tone_value=L4S_CtcssValue, .format_tone=L4S_FormatTone,
    .smallest=GUI_DisplaySmallest,.inverse=GUI_DisplaySmallestInverse
};

void UI_DisplayL4s(void)
{
    char tail[17];
#ifdef ENABLE_L4S_RENDER_BANKS
    CW_GetTxDisplayTail(tail,sizeof(tail));
#else
    tail[0]=0;
#endif
    L4S_RenderContext c = {
        .state=L4S_GetState(), .menu=L4S_GetMenu(),
        .store=L4S_GetStore(), .macros=L4S_GetMacros(), .ops=&render_ops, .utc_ms=L4S_GetUtc(),.cw_tail=tail
    };
    c.macro_busy=L4S_MacrosBusy(c.macros);
    c.store_busy=L4S_StoreBusy(c.store);
    const bool details=L4S_Tracking(c.state)&&c.state->tracking_view==2&&!c.state->tx_window_open&&!c.menu->open;
    const bool workspace=L4S_Tracking(c.state)&&c.state->tracking_view>=L4S_VIEW_CW&&!c.menu->open;
    const unsigned page=(c.macro_busy || c.store_busy || workspace) ? L4S_RENDER_STORAGE :
                        (c.menu->open||details) ? L4S_RENDER_MENU : L4S_RENDER_STATUS;
    c.action=details?2:0;
#ifdef ENABLE_L4S_RENDER_BANKS
    if (!FW_CODE_Run(&l4s_render_images[page], &c)) {
        UI_DisplayClear();
        UI_PrintStringSmallNormal("L4S ASSET ERROR",0,127,3);
        ST7565_BlitFullScreen();
    }
#else
    switch (page) {
        case L4S_RENDER_STORAGE: render_storage(&c); break;
        case L4S_RENDER_MENU: if(details)render_details_page(&c);else render_menu(&c);break;
        default: render_status(&c); break;
    }
#endif
}
