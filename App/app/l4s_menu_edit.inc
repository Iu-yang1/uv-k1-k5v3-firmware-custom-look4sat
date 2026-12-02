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
