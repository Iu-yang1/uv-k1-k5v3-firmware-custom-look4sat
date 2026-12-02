#include "app/l4s_operator.h"
#include "app/l4s_eph_runtime.h"
static void operator_key(L4S_OperatorCall *q)
{
    L4S_State *s=q->state;KEY_Code_t key=q->key;
    const unsigned view=s->tracking_view;
    q->result=OP_USED;
    if(s->tx_window_open||s->owner||s->ops->tx_state()){
        if(key==KEY_EXIT&&view==L4S_VIEW_CW)q->result=OP_STOP;
        else q->result=OP_NONE;
        return;
    }
    if(view==L4S_VIEW_MENU){
        if(key==KEY_UP){s->menu_cursor=(s->menu_cursor+4)%5;return;}
        if(key==KEY_DOWN){s->menu_cursor=(s->menu_cursor+1)%5;return;}
        if(key==KEY_MENU)key=(KEY_Code_t)(KEY_1+s->menu_cursor);
        if(key==KEY_1)q->result=OP_MENU;
        else if(key==KEY_2)s->tracking_view=L4S_VIEW_DIAL;
        else if(key==KEY_3)s->tracking_view=L4S_VIEW_CW;
        else if(key==KEY_4)q->result=OP_CW_MENU;
        else if(key==KEY_5)q->result=OP_CAL;
        else if(key==KEY_EXIT||key==KEY_MENU)s->tracking_view=L4S_VIEW_VFO;
        return;
    }
    if(view==L4S_VIEW_ENTRY){
        if(key<=KEY_9&&!q->held&&s->entry_len<9){
            s->entry_value=s->entry_value*10u+key;s->entry_len++;
        }else if(key==KEY_DOWN&&s->entry_len){s->entry_value/=10u;s->entry_len--;}
        else if(key==KEY_EXIT)s->tracking_view=L4S_VIEW_DIAL;
        else if(key==KEY_MENU){q->result=OP_DIAL;q->argument=EPH_DIAL_DIRECT;}
        return;
    }
    if(view==L4S_VIEW_INPUT){
        if(key==KEY_UP)s->cw_pending=(s->cw_pending+1)%12;
        else if(key==KEY_DOWN)s->cw_pending=(s->cw_pending+11)%12;
        else if(key==KEY_MENU)q->result=OP_INPUT;
        else if(key==KEY_EXIT)s->tracking_view=L4S_VIEW_CW;
        return;
    }
    if(view==L4S_VIEW_CW){
        if(key==KEY_F&&!q->held){s->cw_pending=s->cw_source;s->tracking_view=L4S_VIEW_INPUT;return;}
        if(key==KEY_EXIT){s->tracking_view=L4S_VIEW_VFO;return;}
        if(s->cw_source==11){
            /* Explicit commit with UP, or wait 700 ms / change digit. */
            static const char alphabet[10][6]={" 0","1/?.-","ABC2","DEF3","GHI4","JKL5","MNO6","PQRS7","TUV8","WXYZ9"};
            if(key<=KEY_9&&!q->held){
                if(s->text_len&&s->text_key==key&&q->now-s->entry_tick<700u){
                    if(!alphabet[key][++s->text_cycle])s->text_cycle=0;
                    s->cw_text[s->text_len-1]=alphabet[key][s->text_cycle];
                }else if(s->text_len<32){
                    s->text_key=key;s->text_cycle=0;
                    s->cw_text[s->text_len++]=alphabet[key][0];s->cw_text[s->text_len]=0;
                }
                s->entry_tick=q->now;return;
            }
            s->text_key=255;
            if(key==KEY_DOWN&&s->text_len)s->cw_text[--s->text_len]=0;
            else if(key==KEY_STAR&&s->text_len<32){s->cw_text[s->text_len++]=' ';s->cw_text[s->text_len]=0;}
            else if(key==KEY_MENU)q->result=OP_TEXT;
            return;
        }
        if(key==KEY_MENU||key==KEY_8)q->result=OP_CW_MENU;
        else if(key==KEY_UP||key==KEY_DOWN){q->result=OP_DIAL;q->argument=key==KEY_UP?1:-1;}
        else if(key>=KEY_1&&key<=KEY_4)q->result=OP_NONE;
        else if(key==KEY_7)s->tracking_view=L4S_VIEW_VFO;
        return;
    }
    if(key==KEY_EXIT&&view!=L4S_VIEW_VFO){s->tracking_view=L4S_VIEW_VFO;s->scan_flags&=~L4S_SCAN_RUNNING;return;}
    if(key==KEY_MENU){s->tracking_view=L4S_VIEW_MENU;s->menu_cursor=0;s->scan_flags&=~L4S_SCAN_RUNNING;return;}
    if(key==KEY_8){s->tracking_view=L4S_VIEW_CW;s->scan_flags&=~L4S_SCAN_RUNNING;return;}
    if(key==KEY_UP||key==KEY_DOWN||(view==L4S_VIEW_DIAL&&(key==KEY_F||key==KEY_STAR||key==KEY_0||key==KEY_9||key==KEY_4||key==KEY_3))){
        if(!s->settings.rx_base_hz){q->result=OP_NONE;return;}
        if(view==L4S_VIEW_DIAL&&key==KEY_3){
            s->entry_len=0;s->entry_value=0;s->tracking_view=L4S_VIEW_ENTRY;s->scan_flags&=~L4S_SCAN_RUNNING;return;
        }
        q->result=OP_DIAL;
        q->argument=key==KEY_UP?1:key==KEY_DOWN?-1:key==KEY_F?EPH_DIAL_MODE:
            key==KEY_STAR?EPH_DIAL_LOW:key==KEY_0?EPH_DIAL_HIGH:key==KEY_9?EPH_DIAL_SCAN:EPH_DIAL_STEP;
        return;
    }
    q->result=OP_NONE;
}
