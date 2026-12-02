/* Independently linked at the existing 4 KiB Overlay VMA. */
#include "l4s_render.inc"
#if L4S_RENDER_PAGE == 1
#define L4S_MENU_KEY_DECL static bool menu_key(L4S_MenuState *m,KEY_Code_t key,bool busy)
#include "app/l4s_menu_key.inc"
#undef L4S_MENU_KEY_DECL
#endif
#if L4S_RENDER_PAGE == 2
#include "app/l4s_operator.inc"
#endif

__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    const L4S_RenderContext *c=context;
#if L4S_RENDER_PAGE == 0
    render_status(c);
#elif L4S_RENDER_PAGE == 1
    if(*(const uint8_t *)context==1){
        L4S_MenuKeyCall *q=(L4S_MenuKeyCall *)context;
        q->apply=menu_key(q->menu,q->key,q->busy);
    }else if(c->action==2)render_details_page(c);
    else render_menu(c);
#elif L4S_RENDER_PAGE == 2
    if(c->action==3)operator_key((L4S_OperatorCall *)context);else render_storage(c);
#else
#error Invalid render bank
#endif
}
