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
static const char *mode_name(unsigned mode)
{
    switch(mode){case L4S_FM:return "FM";case L4S_AM:return "AM";
                 case L4S_USB:return "USB";case L4S_CW_MODE:return "CW";default:return "--";}
}

static void frequency(const L4S_RenderOps *o,uint32_t hz,uint8_t row,const char *label,
                      const char *mode,bool selected,bool valid)
{
    char text[16];
    (selected?o->bold:o->small)(label,0,0,row);
    o->small(mode,0,0,row+1);
    if(!valid){
        o->large("-----",32,127,row,8);
        return;
    }
    o->format(text,sizeof(text),"%u.%05u",(unsigned)(hz/1000000u),(unsigned)(hz%1000000u/10u));
    if(hz<1000000000u && hz>=100000000u){
        char tail[3]={text[7],text[8],0};
        text[7]=0;
        o->frequency(text,32,row,false);
        o->small(tail,113,0,row+1);
    }else o->large(text,25,127,row,8);
}

/* Small quarter-wave LUT with interpolation. No float, libm or extra framebuffer. */
static int sine256(unsigned az)
{
    static const int16_t q[]={0,66,128,181,222,247,256};
    az%=3600;
    unsigned a=az%1800;
    if(a>900)a=1800-a;
    unsigned i=a/150,frac=a%150;
    int v=q[i];
    if(frac)v+=(q[i+1]-v)*(int)frac/150;
    return az>=1800?-v:v;
}
static int polar_x(unsigned az,int radius){return 27+sine256(az)*radius/256;}
static int polar_y(unsigned az,int radius){return 31-sine256(az+900)*radius/256;}
static void polar(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;
    char text[20];
    for(unsigned az=0;az<3600;az+=300){
        unsigned b=az+300;
        o->line(polar_x(az,19),polar_y(az,19),polar_x(b,19),polar_y(b,19));
        o->line(polar_x(az,10),polar_y(az,10),polar_x(b,10),polar_y(b,10));
    }
    o->line(8,31,46,31);o->line(27,12,27,50);
    o->small("N",23,0,1);
    if(s->context_valid && s->elevation_tenths>=0){
        int r=19*(900-s->elevation_tenths)/900;
        int x=polar_x(s->azimuth_tenths,r),y=polar_y(s->azimuth_tenths,r);
        o->line(x-2,y,x+2,y);o->line(x,y-2,x,y+2);
    }
    if(s->context_valid){
        o->format(text,sizeof(text),"AZ %03u",s->azimuth_tenths/10u);o->small(text,57,0,2);
        o->format(text,sizeof(text),"EL %+03d",s->elevation_tenths/10);o->small(text,57,0,3);
        if(s->elevation_tenths<0)o->small("BELOW",57,0,4);
    }else o->small("NO FIX",57,0,2);
    if(s->rssi_dbm!=L4S_RSSI_UNKNOWN){
        o->format(text,sizeof(text),"%ddBm",RSSI_DisplayDbm(s->rssi_dbm));
        o->small(text,57,0,5);
    }
}
static void details(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;char text[24];
    for(unsigned leg=0;leg<2;leg++){
        const uint32_t base=leg?s->settings.tx_base_hz:s->settings.rx_base_hz;
        const uint32_t actual=leg?s->applied.tx_hz:s->applied.rx_hz;
        const int32_t corr=leg?s->settings.tx_correction_hz:s->settings.rx_correction_hz;
        unsigned row=1+leg*2;
        if(!base){o->small(leg?"TX BASE --":"RX BASE --",0,0,row);continue;}
        o->format(text,sizeof(text),"%s %u.%05u",leg?"TX":"RX",(unsigned)(base/1000000u),(unsigned)(base%1000000u/10u));
        o->small(text,0,0,row);
        if(s->pair_ready && (!leg || s->applied.tx_enabled)){
            o->format(text,sizeof(text),"D%+ld C%+ld",(long)((int32_t)actual-(int32_t)base),(long)corr);
            text[18]=0; /* bounded LCD; individual values remain in menu */
        }else o->format(text,sizeof(text),"DELTA --");
        o->small(text,0,0,row+1);
    }
    o->format(text,sizeof(text),"STEP %uHz",s->step_hz);o->small(text,0,0,5);
}
static void render_status(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;
    const L4S_RenderOps *o=c->ops;
    char text[24];
    o->clear();
    if (!s->session && !s->local_tracking) {
        o->bold("LOOK4SAT",0,127,0);
        o->large("CONNECT USB",0,127,2,8);
        o->small("8:OFFLINE TRACK",0,127,4);
        if(s->error)o->small("SYNC TIME + CACHE",0,127,5);
        o->small("EXIT:BACK",0,127,6);
        o->blit();return;
    }
    o->format(text,sizeof(text),"%.14s",s->satellite_name[0] ? s->satellite_name : "L4S SATELLITE");
    char *suffix=text;
    while (*suffix && *suffix!='(') ++suffix;
    if(*suffix){while(suffix>text && suffix[-1]==' ')suffix--;*suffix=0;}
    o->bold(text,0,0,0);
    o->small(s->local_tracking?"MEM":"EXT",107,0,0);
    const bool hold=s->tx_window_open;
    if(s->tracking_view==1)polar(c);
    else if(s->tracking_view==2)details(c);
    else{
        frequency(o,s->applied.rx_hz,1,"RX",mode_name(s->rx_mode),!hold,s->pair_ready||hold);
        if(s->applied.tx_enabled)
            frequency(o,s->applied.tx_hz,3,"TX",mode_name(s->tx_mode),hold,s->pair_ready||hold);
        else {o->small("TX",0,0,3);o->large("RX ONLY",25,127,3,8);}
        char signal[12];
        if(s->rssi_dbm==L4S_RSSI_UNKNOWN)o->format(signal,sizeof(signal),"---dBm");
        else o->format(signal,sizeof(signal),"%s%ddBm",hold?"H":"",RSSI_DisplayDbm(s->rssi_dbm));
        if(s->context_valid)o->format(text,sizeof(text),"A%03u E%+03d %s",s->azimuth_tenths/10u,s->elevation_tenths/10,signal);
        else o->format(text,sizeof(text),"A--- E--- %s",signal);
        o->small(text,0,0,5);
    }
    if(s->error)o->format(text,sizeof(text),"E:%02u EXIT:STOP",s->error);
    else if(!s->mode_ready)o->format(text,sizeof(text),s->local_tracking?"WAIT CACHE":"WAIT PHONE SYNC");
    else if(hold && (s->owner==L4S_TX_CW || s->cw_state==L4S_CW_DONE)){
        unsigned progress=s->cw_state==L4S_CW_DONE?s->cw_length:s->ops->cw_progress();
        o->format(text,sizeof(text),"CW %u/%u HOLD",progress,s->cw_length);
    }else{
        char tx[8],rx[8],timer[8];
        o->format_tone(s->tx_mode==L4S_FM?o->tone_value(s->arm_active?s->settings.arm_tone:s->settings.tx_tone):0,tx,sizeof(tx));
        o->format_tone(s->rx_mode==L4S_FM?o->tone_value(s->settings.rx_tone):0,rx,sizeof(rx));
        o->format(timer,sizeof(timer),"%c%02u:%02u",s->pass_phase==1?'A':'L',
            (unsigned)(s->pass_seconds/60>99?99:s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
        const char *status=hold?"HOLD":s->arm_next?"ARM":s->pass_phase==3?"END":s->pass_phase?timer:"MENU";
        o->format(text,sizeof(text),"%s T%s R%s",status,tx,rx);
        text[18]=0;
    }
    o->small(text,0,0,6);
    o->blit();
}
#endif
