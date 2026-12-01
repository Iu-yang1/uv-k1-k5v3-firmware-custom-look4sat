/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s.h"
#include "app/l4s_code_loader.h"
void UI_DisplayL4sModule(void);
void UI_DisplayL4s(void)
{
    if(L4S_LoadCode(true))UI_DisplayL4sModule();
}
