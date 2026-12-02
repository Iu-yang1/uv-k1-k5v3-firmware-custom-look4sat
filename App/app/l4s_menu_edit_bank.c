/* Firmware-bound cold menu edits; frequency steps remain resident. */
#include "l4s_settings.h"
#include "l4s_menu_edit.inc"
__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    const L4S_MenuEditCall *call=context;
    menu_cold_edit(call->menu,call->direction);
}
