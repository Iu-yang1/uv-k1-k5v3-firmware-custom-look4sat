/* Shared native host renderer and independently linked firmware code banks. */
#include "l4s_render.h"
#include "helper/rssi.h"

#if !defined(L4S_RENDER_PAGE) || L4S_RENDER_PAGE == 1
#define L4S_MENU_DECL static void render_menu_value(const L4S_RenderOps *o,const L4S_MenuState *m,unsigned item,char *text,unsigned size)
#define L4S_MENU_FORMAT o->format
#define L4S_MENU_TONE_FORMAT o->format_tone
#define L4S_MENU_TONE_VALUE o->tone_value
#include "app/l4s_menu_value.inc"
#undef L4S_MENU_DECL
#undef L4S_MENU_FORMAT
#undef L4S_MENU_TONE_FORMAT
#undef L4S_MENU_TONE_VALUE
static void render_menu(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;
    const L4S_MenuState *menu=c->menu;
    const L4S_RenderOps *o=c->ops;
    o->clear();
    char text[24],value[22];
    o->small(menu->index>=14&&menu->index<=16 ? "CW SETTINGS" : menu->index>=10&&menu->index<=13 ? "REF MHz / CORR Hz" : "L4S MENU",0,127,0);
    const unsigned page=menu->index/5*5;
    const unsigned first=page>L4S_MENU_ITEMS-5 ? L4S_MENU_ITEMS-5 : page;
    for(unsigned row=1;row<=5;row++) {
        const unsigned item=first+row-1;
        render_menu_value(o,menu,item,value,sizeof(value));
        o->format(text,sizeof(text),"%c %s",item==menu->index ? (menu->editing ? '*' : '>') : ' ',value);
        o->small(text,0,0,row);
    }
    const char *footer=s->tx_window_open ? "TX: VIEW ONLY" : menu->error==13 ? "PROFILE FULL EXIT" : menu->error==12 ? "SAVE ERROR / EXIT" :
        menu->error==3 ? "SET FM + ARM TONE" : menu->error==14 ? "SYNC PHONE FIRST" : menu->error==15 ? "RECEIVE ONLY" :
        menu->error==10 ? "START PHONE TRACK" : menu->error==5 ? "INVALID FREQUENCY" : "M:EDIT X:CANCEL";
    o->small(footer,0,0,6);
    o->blit();
}


#endif

#if !defined(L4S_RENDER_PAGE) || L4S_RENDER_PAGE == 2
static void render_storage(const L4S_RenderContext *c)
{
    const L4S_RenderOps *o=c->ops;
    const L4S_Store *store=c->store;
    const L4S_Macros *macros=c->macros;
    char text[24];
    o->clear();
    if(c->macro_busy){
        o->small(macros->phase==L4S_MACRO_CONFIRM ? "SAVE F1-F4?" : "SYNC F1-F4",0,127,0);
        o->small("4 SLOTS / 92 CHARS",0,0,2);
        o->small(macros->phase==L4S_MACRO_CONFIRM ? "MENU:SAVE EXIT:NO" : "EXIT:CANCEL",0,0,6);
        o->blit();return;
    }
    if(c->store_busy) {
        o->small(store->error ? "STORAGE ERROR" : store->phase==L4S_STORE_CONFIRM ? "CONFIRM PROFILES" : "SAVING PROFILES",0,127,0);
        o->format(text,sizeof(text),"ADD %u UPDATE %u",store->added,store->replaced);o->small(text,0,0,2);
        o->format(text,sizeof(text),"DELETE %u  %u%%",store->deleted,store->progress);o->small(text,0,0,3);
        o->small(store->phase==L4S_STORE_CONFIRM ? "MENU:YES EXIT:NO" : "EXIT:CANCEL",0,0,6);
        o->blit();return;
    }

}
#endif

#if !defined(L4S_RENDER_PAGE) || L4S_RENDER_PAGE == 0
static void render_status(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;
    const L4S_RenderOps *o=c->ops;
    char text[24];
    const char *mode=s->tx_mode==L4S_CW_MODE ? "CW" : "FM";
    o->clear();
    if (!s->session && !s->applied.rx_hz && !s->context_valid) {
        o->small("LOOK4SAT",0,127,0);
        o->small("CONNECT USB",0,127,3);
        o->small("EXIT:BACK",0,127,6);
        o->blit();return;
    }
    o->format(text,sizeof(text),"%.15s",s->context_valid && s->satellite_name[0] ? s->satellite_name : "L4S SATELLITE");
    char *suffix=text;
    while (*suffix && *suffix!='(') ++suffix;
    if (!*suffix) suffix=0;
    if(suffix) {while(suffix>text && suffix[-1]==' ')suffix--;*suffix=0;}
    o->small(text,0,0,0);
    o->small(mode,112,0,0);
    char signal[12];
    if(s->rssi_dbm==L4S_RSSI_UNKNOWN)o->format(signal,sizeof(signal),"---dBm");
    else o->format(signal,sizeof(signal),"%ddBm",RSSI_DisplayDbm(s->rssi_dbm));
    if (s->context_valid)
        o->format(text,sizeof(text),"A%03u E%+03d %s",s->azimuth_tenths/10,s->elevation_tenths/10,signal);
    else o->format(text,sizeof(text),"A--- E--- %s",signal);
    o->small(text,0,127,1);
    o->format(text,sizeof(text),"RX %u.%05u",(unsigned)(s->applied.rx_hz/1000000u),
              (unsigned)(s->applied.rx_hz%1000000u/10u));
    o->large(text,0,0,2,8);
    if (s->applied.tx_enabled)
        o->format(text,sizeof(text),"TX %u.%05u",(unsigned)(s->applied.tx_hz/1000000u),
                  (unsigned)(s->applied.tx_hz%1000000u/10u));
    else o->format(text,sizeof(text),"TX DISABLED");
    o->large(text,0,0,4,8);
    if (s->tx_window_open && (s->owner==L4S_TX_CW || s->cw_state==L4S_CW_DONE)) {
        const unsigned progress=s->cw_state==L4S_CW_DONE ? s->cw_length : s->ops->cw_progress();
        o->format(text,sizeof(text),"CW %u/%u HOLD EXIT",progress,s->cw_length);
    } else {
        char tx[8],rx[8];
        o->format_tone(s->tx_mode==L4S_FM ? o->tone_value(s->arm_active ? s->settings.arm_tone : s->settings.tx_tone) : 0,tx,sizeof(tx));
        o->format_tone(s->rx_mode==L4S_FM ? o->tone_value(s->settings.rx_tone) : 0,rx,sizeof(rx));
        char timer[9];o->format(timer,sizeof(timer),"%c%02u:%02u",s->pass_phase==1?'A':s->pass_phase==2?'L':'E',
            (unsigned)(s->pass_seconds/60>99?99:s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
        o->format(text,sizeof(text),"T%s R%s %s",tx,rx,s->tx_window_open ? "HOLD" : s->arm_next ? "ARM" : s->pass_phase?timer:"MENU");
    }
    if (s->error) o->format(text,sizeof(text),"%s E:%02u EXIT:STOP",mode,s->error);
    if(!s->mode_ready)o->format(text,sizeof(text),"WAIT PHONE SYNC");
    o->small(text,0,0,6);
    o->blit();
}

#endif
