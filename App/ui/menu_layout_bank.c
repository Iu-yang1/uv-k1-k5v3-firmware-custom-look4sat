/* Independently linked native menu layout. */
#include "menu_layout.inc"
__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    menu_layout_render(context);
}
