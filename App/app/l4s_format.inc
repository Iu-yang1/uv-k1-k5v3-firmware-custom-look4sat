/* Shared L4S presentation helpers, resident in standard builds and UI overlay in offline builds. */
void L4S_FormatTone(uint16_t tone,char *text,unsigned size)
{
    if (tone) snprintf_(text,size,"%u.%u",tone/10,tone%10);
    else snprintf_(text,size,"off");
}
void L4S_MenuValue(const L4S_MenuState *m,unsigned item,char *text,unsigned size)
{
    static const char *modes[]={"FM","CW","USB/CW","NFM"};
    static const char *power[]={"USER","LOW1","LOW2","LOW3","LOW4","LOW5","MID","HIGH"};
    char tone[8];
    switch(item) {
        case 0:snprintf_(text,size,"MODE %s",modes[m->draft.mode]);break;
        case L4S_MENU_RX_MODE:snprintf_(text,size,"RX CW/USB %s",m->draft.mode==1 ? "CW" : m->draft.mode==2 ? "USB" : "N/A");break;
        case 1:snprintf_(text,size,"POWER %s",power[m->draft.power]);break;
        case 2:case 3:case 4:
            L4S_FormatTone(L4S_CtcssValue(item==2 ? m->draft.tx_tone : item==3 ? m->draft.rx_tone : m->draft.arm_tone),tone,sizeof(tone));
            snprintf_(text,size,"%s CTCSS %s",item==2 ? "TX" : item==3 ? "RX" : "ARM",tone);break;
        case 5:snprintf_(text,size,"ARM NEXT %s",m->arm_next ? "ON" : "OFF");break;
        case 6:snprintf_(text,size,"CW WPM %u",m->draft.wpm);break;
        case 7:snprintf_(text,size,"CW TONE %u Hz",m->draft.pitch*10);break;
        case 8:snprintf_(text,size,"CW VOLUME %u",m->draft.volume);break;
        case 9:snprintf_(text,size,"SQUELCH %u%s",m->draft.squelch,m->draft.squelch ? "" : " OFF");break;
        case 10:case 11: {
            uint32_t hz=item==10 ? m->draft.rx_base_hz : m->draft.tx_base_hz;
            if(!hz){snprintf_(text,size,"%s",item==11 && m->draft.rx_base_hz ? "TX B DISABLED" : item==10 ? "RX B WAIT PHONE" : "TX B WAIT PHONE");break;}
            snprintf_(text,size,"%s B %u.%05u",item==10 ? "RX" : "TX",(unsigned)(hz/1000000u),(unsigned)(hz%1000000u/10u));break;
        }
        case 12:case 13:snprintf_(text,size,"%s CORR %+d",item==12 ? "RX" : "TX",(int)(item==12 ? m->draft.rx_correction_hz : m->draft.tx_correction_hz));break;
        case 14:snprintf_(text,size,"CW HANG %u ms",(m->draft.cw_hang ? m->draft.cw_hang : 30)*10);break;
        case 15:snprintf_(text,size,"CW KEYER %s",(const char *const[]){"A","B","ULT","BUG"}[m->draft.cw_hang ? m->draft.cw_keyer : 1]);break;
        case 16:snprintf_(text,size,"CW SPACING %u",m->draft.cw_spacing);break;
        default:snprintf_(text,size,"APPLY + SAVE");break;
    }
}
