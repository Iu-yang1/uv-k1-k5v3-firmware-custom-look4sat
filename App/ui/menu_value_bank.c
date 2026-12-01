/* Independently linked cold formatter. */
#include "menu_value.inc"
__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    menu_value_render(context);
}
