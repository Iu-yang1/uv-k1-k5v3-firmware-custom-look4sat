/* Shared pure menu edits: no hardware or SPI operations in the code bank. */
static uint8_t change(uint8_t value,int direction,unsigned low,unsigned high,unsigned step)
{
    int next=(int)value+direction*(int)step;
    return next<(int)low ? high : next>(int)high ? low : (unsigned)next;
}
static void menu_cold_edit(L4S_MenuState *m,int direction)
{
    if(m->index>=14&&m->index<=16&&!m->draft.cw_hang){m->draft.cw_hang=30;m->draft.cw_keyer=1;}
    switch(m->index) {
        case 0:m->draft.mode=change(m->draft.mode,direction,0,3,1);break;
        case L4S_MENU_RX_MODE:m->draft.mode=m->draft.mode==1 ? 2 : 1;break;
        case 1:m->draft.power=change(m->draft.power,direction,0,7,1);break;
        case 2:m->draft.tx_tone=change(m->draft.tx_tone,direction,0,50,1);break;
        case 3:m->draft.rx_tone=change(m->draft.rx_tone,direction,0,50,1);break;
        case 4:m->draft.arm_tone=change(m->draft.arm_tone,direction,0,50,1);break;
        case 5:m->arm_next=!m->arm_next;break;
        case 6:m->draft.wpm=change(m->draft.wpm,direction,10,45,1);break;
        case 7:m->draft.pitch=change(m->draft.pitch,direction,45,120,5);break;
        case 8:m->draft.volume=change(m->draft.volume,direction,0,6,1);break;
        case 9:m->draft.squelch=change(m->draft.squelch,direction,0,9,1);break;
        case 14:m->draft.cw_hang=change(m->draft.cw_hang ? m->draft.cw_hang : 30,direction,1,200,1);break;
        case 15:
            if(!m->draft.cw_hang){m->draft.cw_hang=30;m->draft.cw_keyer=1;}
            m->draft.cw_keyer=change(m->draft.cw_keyer,direction,0,3,1);break;
        case 16:
            if(!m->draft.cw_hang){m->draft.cw_hang=30;m->draft.cw_keyer=1;}
            m->draft.cw_spacing=change(m->draft.cw_spacing,direction,0,44,1);
            if(m->draft.cw_spacing && m->draft.cw_spacing<5)m->draft.cw_spacing=direction>0 ? 5 : 0;
            break;
    }
}
static bool menu_handle(L4S_MenuState *m,KEY_Code_t key,bool busy)
{
    if (key==KEY_EXIT) { m->open=false;m->editing=false;return false; }
    if (busy) m->editing=false;
    if (key==KEY_MENU) {
        if (busy) {m->error=4;return false;}
        if (m->index==L4S_MENU_SAVE) return true;
        if(m->index==L4S_MENU_RX_MODE) {
            if(m->draft.mode!=1 && m->draft.mode!=2){m->error=6;return false;}
            m->editing=!m->editing;return !m->editing;
        }
        if((m->index==10 && !m->draft.rx_base_hz) || (m->index==11 && !m->draft.tx_base_hz)) {
            m->error=m->index==11 && m->draft.rx_base_hz ? 15 : 14;return false;
        }
        m->editing=!m->editing;return false;
    }
    if (key!=KEY_UP && key!=KEY_DOWN) return false;
    int direction=key==KEY_UP ? 1 : -1;
    if (!m->editing) {m->index=change(m->index,-direction,0,L4S_MENU_ITEMS-1,1);return false;}
    m->error=0;
    if(m->index>=10 && m->index<=13) {
        switch(m->index) {
        case 10:case 11: {
            uint32_t *base=m->index==10 ? &m->draft.rx_base_hz : &m->draft.tx_base_hz;
            const int32_t next=(int32_t)*base+direction*(int32_t)(m->step_hz ? m->step_hz : 250);
            if(next>=18000000 && next<=1300000000) *base=(uint32_t)next;
            break;
        }
        case 12:case 13: {
            int32_t *correction=m->index==12 ? &m->draft.rx_correction_hz : &m->draft.tx_correction_hz;
            const int32_t next=*correction+direction*(int32_t)(m->correction_step_hz ? m->correction_step_hz : 10);
            if(next>=-100000 && next<=100000) *correction=next;
            break;
        }
        }
    } else {
        menu_cold_edit(m,direction);
    }
    return false;
}
