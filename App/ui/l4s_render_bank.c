/* Independently linked at the existing 4 KiB Overlay VMA. */
#include "l4s_render.inc"

__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    const L4S_RenderContext *c=context;
#if L4S_RENDER_PAGE == 0
    render_status(c);
#elif L4S_RENDER_PAGE == 1
    render_menu(c);
#elif L4S_RENDER_PAGE == 2
    render_storage(c);
#else
#error Invalid render bank
#endif
}
