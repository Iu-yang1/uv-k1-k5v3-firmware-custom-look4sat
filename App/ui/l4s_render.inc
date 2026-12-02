/* Shared native host renderer and independently linked firmware code banks. */
#include "l4s_render.h"
#include "helper/rssi.h"

#if !defined(L4S_RENDER_PAGE) || L4S_RENDER_PAGE <= 2
static void tiny(const L4S_RenderOps *o,const char *text,unsigned x,unsigned row)
{
    o->smallest(text,x,row*8+1,false,true);
}
static void utc_label(const L4S_RenderContext *c,char *text)
{
    const L4S_RenderOps *o=c->ops;
    if(c->utc_ms){
        /* Valid UTC anchors (2020–2100) have a high word below one day. */
        uint32_t m=(uint32_t)(c->utc_ms>>32),low=(uint32_t)c->utc_ms;
        for(unsigned i=0;i<32;i++){
            m=(m<<1)|(low>>31);low<<=1;
            if(m>=86400000u)m-=86400000u;
        }
        o->format(text,32,"%02u:%02uZ",(unsigned)(m/3600000u),(unsigned)(m/60000u%60u));
    }else o->format(text,32,"--:--Z");
    tiny(o,text,88,0);
}

static void tracking_header(const L4S_RenderContext *c,char *text)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;
    o->format(text,32,"%.16s",(s->context_valid||s->local_tracking)&&s->satellite_name[0]?s->satellite_name:"L4S SATELLITE");
    tiny(o,text,0,0);tiny(o,s->local_tracking?"INT":"EXT",68,0);utc_label(c,text);
}
#endif

#if !defined(L4S_RENDER_PAGE) || L4S_RENDER_PAGE == 1
static void details(const L4S_RenderContext *c,char *text)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;
    for(unsigned tx=0;tx<2;tx++){
        uint32_t base=tx?s->settings.tx_base_hz:s->settings.rx_base_hz;
        if(base&&s->local_tracking)base=(uint32_t)((int64_t)base+(tx?s->tx_dial_hz:s->rx_dial_hz));
        uint32_t actual=tx?s->applied.tx_hz:s->applied.rx_hz;
        int32_t corr=tx?s->settings.tx_correction_hz:s->settings.rx_correction_hz;
        unsigned row=1+tx*2;
        if(base)o->format(text,32,"%s B %u.%05u",tx?"TX":"RX",(unsigned)(base/1000000u),(unsigned)(base%1000000u/10u));
        else o->format(text,32,"%s B %s",tx?"TX":"RX",tx&&s->settings.rx_base_hz?"OFF":"---");
        o->small(text,0,0,row);
        if(base&&actual&&s->pair_ready&&(!tx||s->applied.tx_enabled))
            o->format(text,32,"DELTA %+d CORR %+d",(int)((int32_t)actual-(int32_t)base),(int)corr);
        else o->format(text,32,"DELTA --- CORR %+d",(int)corr);
        tiny(o,text,0,row+1);
    }
    if(s->local_tracking)o->format(text,32,"%s %u %c%c %s",
        s->dial_mode==1?"INV":s->dial_mode==2?"NORM":s->dial_mode==3?"TX":"PARK",s->dial_step_hz?s->dial_step_hz:s->step_hz,
        s->scan_flags&L4S_SCAN_LOW?'L':'-',s->scan_flags&L4S_SCAN_HIGH?'H':'-',
        s->scan_flags&L4S_SCAN_RUNNING?"RUN":"");
    else o->format(text,32,"%s %u Hz",s->dial_mode==1?"INV":s->dial_mode==2?"NORM":s->dial_mode==3?"TX":"PARK",s->dial_step_hz?s->dial_step_hz:s->step_hz);
    o->small(text,0,0,5);
}

static void render_details_page(const L4S_RenderContext *c)
{
    const L4S_RenderOps *o=c->ops;
    const L4S_State *s=c->state;
    char text[32];o->clear();tracking_header(c,text);details(c,text);
    tiny(o,s->error?"ERROR - 7:VFO EXIT":s->local_tracking?"3:FREQ 4:STEP F:*0:9":"3:FREQ 4:STEP F:MODE",0,6);
    o->blit();
}
#endif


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
    o->small((menu->cw_only||(menu->index>=6&&menu->index<=8)||(menu->index>=14&&menu->index<=16)) ? "CW SETTINGS" : menu->index>=10&&menu->index<=13 ? "REF MHz / CORR Hz" : "L4S MENU",0,127,0);
    const unsigned position=menu->cw_only?L4S_CwMenuPosition(menu->index):menu->index;
    const unsigned count=menu->cw_only?8:L4S_MENU_ITEMS;
    const unsigned page=position/5*5;
    const unsigned first=page>count-5?count-5:page;
    for(unsigned row=1;row<=5;row++) {
        const unsigned item=menu->cw_only?L4S_CwMenuItem(first+row-1):first+row-1;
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
static void render_operator(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;
    static const char *const input[]={"PTT","PORT KEY","BUTTONS","BTN REV","PORT","PORT REV","BOTH","BOTH REV","USB","USB REV","USB KEY","TEXT"};
    char text[32];o->clear();tracking_header(c,text);
    if(s->tracking_view==L4S_VIEW_INPUT){
        o->small("CW KEY INPUT",0,127,1);
        o->large(input[s->cw_pending<=11?s->cw_pending:0],0,127,3,8);
        tiny(o,s->error?"INPUT ERROR":!s->local_tracking&&s->cw_pending>=8&&s->cw_pending<=10?"USB OFFLINE ONLY":"UP/DN:SELECT",0,5);
        tiny(o,"M:SET X:BACK",0,6);
    }else if(s->tracking_view==L4S_VIEW_MENU){
        static const char *const labels[]={"1 RADIO SETTINGS","2 LINEAR TUNE","3 CW PANEL","4 CW SETTINGS","5 CAL / PROFILE"};
        for(unsigned i=0;i<5;i++)o->small(labels[i],8,0,i+1);
        tiny(o,">",0,s->menu_cursor+1);
        tiny(o,"UP/DN M:OK X:BACK",0,6);
    }else if(s->tracking_view==L4S_VIEW_ENTRY){
        o->small(s->dial_mode==3?"TX REFERENCE MHz":"RX REFERENCE MHz",0,127,2);
        if(s->entry_len>=6)o->format(text,32,"%u.%05u",(unsigned)(s->entry_value/100000u),(unsigned)(s->entry_value%100000u));
        else o->format(text,32,"%u",(unsigned)s->entry_value);
        o->large(s->entry_len?text:"--------",0,127,3,8);
        o->small(s->error?"CHECK FREQ":"7-9 DIGITS / 10Hz",0,127,5);
        tiny(o,"M:SET DN:DEL X:BACK",0,6);
    }else{
        o->format(text,32,"RX %u.%05u",(unsigned)(s->applied.rx_hz/1000000u),(unsigned)(s->applied.rx_hz%1000000u/10u));o->small(text,0,0,1);
        o->format(text,32,"TX %u.%05u",(unsigned)(s->applied.tx_hz/1000000u),(unsigned)(s->applied.tx_hz%1000000u/10u));o->small(s->applied.tx_enabled?text:"RX ONLY",0,0,2);
        o->line(0,24,127,24);
        o->format(text,32,"%s %uWPM %s",input[s->cw_source<=11?s->cw_source:0],s->settings.wpm,s->tx_window_open?"TX":s->pair_ready?"RX":"SYNC");
        tiny(o,text,0,3);
        if(s->cw_source==11){
            if(s->tx_window_open){
                o->small(c->cw_tail?c->cw_tail:"",0,0,4);
                o->format(text,32,"CW %u/%u",s->ops->cw_progress(),s->cw_length);tiny(o,text,0,5);
                tiny(o,"EXIT:STOP",0,6);
            }else{
                const char *tail=s->cw_text+(s->text_len>17?s->text_len-17:0);
                o->small(tail,0,0,4);tiny(o,"UP:NEXT DN:DEL *:SPACE",0,5);
                tiny(o,"M:SEND F:INPUT X:BACK",0,6);
            }
        }else{
            o->small(s->tx_mode!=L4S_CW_MODE?"TX CW REQUIRED":c->cw_tail?c->cw_tail:"",0,0,4);
            tiny(o,"1:F1 2:F2 3:F3 4:F4",0,5);
            tiny(o,s->error?"ERROR X:STOP F:INPUT":"M:SET F:INPUT X:BACK",0,6);
        }
    }
    o->blit();
}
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
    render_operator(c);
}
#endif

#if !defined(L4S_RENDER_PAGE) || L4S_RENDER_PAGE == 0
/* All coordinates refer to the existing 56-pixel content buffer. The
 * eight-pixel system status bar remains owned by the native display. */
static void frequency(const L4S_RenderOps *o,const char *label,uint32_t hz,uint8_t mode,
                      unsigned row,bool inverse,bool ready)
{
    static const char *const modes[]={"FM","AM","USB","CW"};
    char text[12];
    if(inverse)o->inverse(label,2,row,false,true,13);
    else tiny(o,label,2,row);
    if(!ready||!hz){
        o->small(ready?"RX ONLY":"WAIT SYNC",20,127,row+1);
        return;
    }
    tiny(o,modes[mode&3],2,row+1);
    unsigned n=o->format(text,sizeof(text),"%u.%05u",(unsigned)(hz/1000000u),(unsigned)(hz%1000000u/10u));
    o->small(text+n-2,114,0,row+1);
    text[n-2]=0;
    o->frequency(text,112-3-(n-3)*13,row,false);
}

/* A quadrant table instead of libm or another framebuffer. */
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
static int polar_x(unsigned az,int r){return 27+sine256(az)*r/256;}
static int polar_y(unsigned az,int r){return 29-sine256(az+900)*r/256;}
static void polar(const L4S_RenderContext *c,char *text)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;
    for(unsigned az=0;az<3600;az+=300){
        unsigned b=az+300;
        o->line(polar_x(az,15),polar_y(az,15),polar_x(b,15),polar_y(b,15));
        o->line(polar_x(az,8),polar_y(az,8),polar_x(b,8),polar_y(b,8));
    }
    o->line(12,29,42,29);o->line(27,14,27,44);
    o->smallest("N",26,8,false,true);
    o->smallest("W",5,27,false,true);
    o->smallest("E",46,27,false,true);
    if(!s->context_valid){tiny(o,"NO POSITION",54,3);return;}
    o->format(text,32,"AZ %u.%u",(unsigned)(s->azimuth_tenths/10),(unsigned)(s->azimuth_tenths%10));tiny(o,text,54,2);
    int el=s->elevation_tenths;
    o->format(text,32,"EL %s%u.%u",el<0?"-":"+",(unsigned)(el<0?-el:el)/10,(unsigned)(el<0?-el:el)%10);tiny(o,text,54,3);
    if(el<0)tiny(o,"BELOW HORIZON",54,4);
    else {
        int r=15*(900-el)/900,x=polar_x(s->azimuth_tenths,r),y=polar_y(s->azimuth_tenths,r);
        o->line(x-1,y-1,x+1,y-1);o->line(x-1,y+1,x+1,y+1);
        o->line(x-1,y-1,x-1,y+1);o->line(x+1,y-1,x+1,y+1);
    }
    if(s->rssi_dbm!=L4S_RSSI_UNKNOWN){o->format(text,32,"%ddBm",RSSI_DisplayDbm(s->rssi_dbm));tiny(o,text,54,5);}
}
static void render_status(const L4S_RenderContext *c)
{
    const L4S_State *s=c->state;const L4S_RenderOps *o=c->ops;
    char text[32];
    o->clear();
    if(!L4S_Tracking(s)){
        o->bold("LOOK4SAT",0,0,0);utc_label(c,text);
        o->small("OFFLINE TRACK",0,127,1);
        if(s->cached_preview){
            o->bold(s->satellite_name,0,127,2);
            if(s->pass_seconds)o->format(text,sizeof(text),"AOS %u:%02u",(unsigned)(s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
            else o->format(text,sizeof(text),"PASS IN PROGRESS");
            o->small(text,0,127,3);
        }else o->small(c->utc_ms?"NO VALID PASS":"SYNC UTC VIA USB",0,127,3);
        o->small("UP/DN:SELECT 8:GO",0,127,4);
        o->small("USB:ONLINE TRACK",0,127,5);
        o->small("EXIT:BACK",0,127,6);o->blit();return;
    }
    tracking_header(c,text);
    bool hold=s->tx_window_open;
    unsigned view=hold?0:s->tracking_view;
    if(view==1){
        polar(c,text);
        tiny(o,s->error?"ERROR - 7:VFO EXIT":"POLAR 6:DEL 7:VFO 8:CW",0,6);
        o->blit();return;
    }
    bool ready=s->pair_ready||hold;
    frequency(o,"RX",s->applied.rx_hz,s->rx_mode,1,!hold,ready);
    frequency(o,"TX",s->applied.tx_enabled?s->applied.tx_hz:0,s->tx_mode,3,hold,ready);
    if(s->context_valid)o->format(text,sizeof(text),"A%03u E%+03d",(unsigned)(s->azimuth_tenths/10),(int)(s->elevation_tenths/10));
    else o->format(text,sizeof(text),"A--- E---");
    tiny(o,text,0,5);
    if(s->rssi_dbm==L4S_RSSI_UNKNOWN)o->format(text,sizeof(text),"---dBm");
    else o->format(text,sizeof(text),"%ddBm",RSSI_DisplayDbm(s->rssi_dbm));
    tiny(o,text,64,5);if(hold)tiny(o,"HOLD",111,5);
    if(s->error)o->format(text,sizeof(text),"ERROR %02u EXIT:STOP",s->error);
    else if(hold && (s->owner==L4S_TX_CW || s->cw_state==L4S_CW_DONE)){
        unsigned progress=s->cw_state==L4S_CW_DONE?s->cw_length:s->ops->cw_progress();
        o->format(text,sizeof(text),"CW %u/%u HOLD EXIT",progress,s->cw_length);
    }else if(!s->mode_ready)o->format(text,sizeof(text),s->local_tracking?"WAIT CACHE":"WAIT PHONE SYNC");
    else{
        char tx[8],rx[8],timer[9];
        o->format_tone(s->tx_mode==L4S_FM?o->tone_value(s->arm_active?s->settings.arm_tone:s->settings.tx_tone):0,tx,sizeof(tx));
        o->format_tone(s->rx_mode==L4S_FM?o->tone_value(s->settings.rx_tone):0,rx,sizeof(rx));
        o->format(timer,sizeof(timer),"%c%02u:%02u",s->pass_phase==1?'A':'L',
            (unsigned)(s->pass_seconds/60>99?99:s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
        const char *status=hold?"HOLD":s->arm_next?"ARM":s->pass_phase==3?"END":s->pass_phase?timer:"MENU";
        if(s->tx_mode==L4S_CW_MODE)o->format(text,sizeof(text),"1-4:MAC %s 8:CW",status);
        else o->format(text,sizeof(text),"T%s R%s %s 8:CW",tx,rx,status);
    }
    tiny(o,text,0,6);o->blit();
}
#endif
