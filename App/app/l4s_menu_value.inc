/* Shared native and banked formatter. Format, tone lookup and tone conversion
 * are provided by the including translation unit. */
L4S_MENU_DECL
{
    static const char *modes[]={"FM","CW","USB/CW","NFM"};
    static const char *power[]={"USER","LOW1","LOW2","LOW3","LOW4","LOW5","MID","HIGH"};
    char tone[8];
    switch(item) {
        case 0:L4S_MENU_FORMAT(text,size,"MODE %s",modes[m->draft.mode]);break;
        case L4S_MENU_RX_MODE:L4S_MENU_FORMAT(text,size,"RX CW/USB %s",m->draft.mode==1 ? "CW" : m->draft.mode==2 ? "USB" : "N/A");break;
        case 1:L4S_MENU_FORMAT(text,size,"POWER %s",power[m->draft.power]);break;
        case 2:case 3:case 4:
            L4S_MENU_TONE_FORMAT(L4S_MENU_TONE_VALUE(item==2 ? m->draft.tx_tone : item==3 ? m->draft.rx_tone : m->draft.arm_tone),tone,sizeof(tone));
            L4S_MENU_FORMAT(text,size,"%s CTCSS %s",item==2 ? "TX" : item==3 ? "RX" : "ARM",tone);break;
        case 5:L4S_MENU_FORMAT(text,size,"ARM NEXT %s",m->arm_next ? "ON" : "OFF");break;
        case 6:L4S_MENU_FORMAT(text,size,"CW WPM %u",m->draft.wpm);break;
        case 7:L4S_MENU_FORMAT(text,size,"CW TONE %u Hz",m->draft.pitch*10);break;
        case 8:L4S_MENU_FORMAT(text,size,"CW VOLUME %u",m->draft.volume);break;
        case 9:L4S_MENU_FORMAT(text,size,"SQUELCH %u%s",m->draft.squelch,m->draft.squelch ? "" : " OFF");break;
        case 10:case 11: {
            uint32_t hz=item==10 ? m->draft.rx_base_hz : m->draft.tx_base_hz;
            if(!hz){L4S_MENU_FORMAT(text,size,"%s",item==11 && m->draft.rx_base_hz ? "TX B DISABLED" : item==10 ? "RX B WAIT PHONE" : "TX B WAIT PHONE");break;}
            L4S_MENU_FORMAT(text,size,"%s B %u.%05u",item==10 ? "RX" : "TX",(unsigned)(hz/1000000u),(unsigned)(hz%1000000u/10u));break;
        }
        case 12:case 13:L4S_MENU_FORMAT(text,size,"%s CORR %+d",item==12 ? "RX" : "TX",(int)(item==12 ? m->draft.rx_correction_hz : m->draft.tx_correction_hz));break;
        case 14:L4S_MENU_FORMAT(text,size,"CW HANG %u ms",(m->draft.cw_hang ? m->draft.cw_hang : 30)*10);break;
        case 15:L4S_MENU_FORMAT(text,size,"CW KEYER %s",(const char *const[]){"A","B","ULT","BUG"}[m->draft.cw_hang ? m->draft.cw_keyer : 1]);break;
        case 16:L4S_MENU_FORMAT(text,size,"CW SPACING %u",m->draft.cw_spacing);break;
        default:L4S_MENU_FORMAT(text,size,"APPLY + SAVE");break;
    }
}
