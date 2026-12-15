/* Shared bank for non-overlapping menu and receive processing. */
#include "l4s_settings.h"
#include "l4s_menu_edit.inc"
#include "l4s_protocol.h"
#include "l4s_af_capture.inc"
__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    L4S_MenuEditCall *call=(L4S_MenuEditCall *)context;
    if(call->menu) call->accept=menu_handle(call->menu,call->key,call->busy);
    else {
        L4S_State *s=call->receiver;
        bool fm=s->rx_mode==L4S_FM;
        int tone=fm?0:afc_measure();
        afc_observe(&s->afc,fm,fm?s->rssi>=2:tone!=0,tone-10*s->settings.pitch);
    }
}
