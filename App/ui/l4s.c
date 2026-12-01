/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s.h"
#include "app/l4s_control.h"
#include "driver/st7565.h"
#include "external/printf/printf.h"
#include "ui/helper.h"
#include "helper/rssi.h"
#include <string.h>

static void display_menu(const L4S_State *s,const L4S_MenuState *menu)
{
    char text[24],value[22];
    UI_PrintStringSmallNormal(menu->index>=14&&menu->index<=16 ? "CW SETTINGS" : menu->index>=10&&menu->index<=13 ? "REF MHz / CORR Hz" : "L4S MENU",0,127,0);
    const unsigned page=menu->index/5*5;
    const unsigned first=page>L4S_MENU_ITEMS-5 ? L4S_MENU_ITEMS-5 : page;
    for(unsigned row=1;row<=5;row++) {
        const unsigned item=first+row-1;
        L4S_MenuValue(menu,item,value,sizeof(value));
        snprintf_(text,sizeof(text),"%c %s",item==menu->index ? (menu->editing ? '*' : '>') : ' ',value);
        UI_PrintStringSmallNormal(text,0,0,row);
    }
    const char *footer=s->tx_window_open ? "TX: VIEW ONLY" : menu->error==13 ? "PROFILE FULL EXIT" : menu->error==12 ? "SAVE ERROR / EXIT" :
        menu->error==3 ? "SET FM + ARM TONE" : menu->error==14 ? "SYNC PHONE FIRST" : menu->error==15 ? "RECEIVE ONLY" :
        menu->error==10 ? "START PHONE TRACK" : menu->error==5 ? "INVALID FREQUENCY" : "M:EDIT X:CANCEL";
    UI_PrintStringSmallNormal(footer,0,0,6);
    ST7565_BlitFullScreen();
}

/* Content rows 0..6 follow the native eight-pixel status bar. */
static void tiny(const char *text,unsigned x,unsigned row)
{
    GUI_DisplaySmallest(text,x,row*8+1,false,true);
}

static void frequency(const char *label,uint32_t hz,uint8_t mode,unsigned row,bool inverse)
{
    static const char *const modes[]={"FM","AM","USB","CW"};
    char text[12];
    if(inverse)GUI_DisplaySmallestInverse(label,2,row,false,true,13);
    else tiny(label,2,row);
    if(!hz) {
        UI_PrintStringSmallNormal(row==3?"RX ONLY":"WAIT SYNC",20,127,row+1);
        return;
    }
    tiny(modes[mode&3],2,row+1);
    snprintf_(text,sizeof(text),"%u.%05u",(unsigned)(hz/1000000u),(unsigned)(hz%1000000u/10u));
    unsigned n=strlen(text);
    UI_PrintStringSmallNormal(text+n-2,114,0,row+1);
    text[n-2]=0;
    UI_DisplayFrequency(text,112-3-(n-3)*13,row,false);
}

/* Integer polar plot; north is up, azimuth clockwise, zenith at centre.
 * 10-degree quadrant table, linear interpolation in tenths of a degree. */
static int sine(unsigned angle)
{
    static const uint8_t table[]={0,17,34,50,64,77,87,94,98,100};
    angle%=3600;
    bool neg=angle>=1800;
    angle%=1800;
    if(angle>900)angle=1800-angle;
    unsigned i=angle/100,frac=angle%100;
    int value=table[i];
    if(frac)value+=(table[i+1]-value)*(int)frac/100;
    return neg?-value:value;
}
static void circle(int radius)
{
    int x=radius,y=0,d=1-radius;
    while(x>=y) {
        for(int sign=-1;sign<=1;sign+=2) {
            UI_DrawPixelBuffer(gFrameBuffer,27+x,30+sign*y,true);
            UI_DrawPixelBuffer(gFrameBuffer,27-x,30+sign*y,true);
            UI_DrawPixelBuffer(gFrameBuffer,27+y,30+sign*x,true);
            UI_DrawPixelBuffer(gFrameBuffer,27-y,30+sign*x,true);
        }
        y++;
        if(d<0)d+=2*y+1;
        else {x--;d+=2*(y-x)+1;}
    }
}
static void polar(const L4S_State *s,char *text)
{
    circle(16);circle(8);
    UI_DrawLineBuffer(gFrameBuffer,11,30,43,30,true);
    UI_DrawLineBuffer(gFrameBuffer,27,14,27,46,true);
    GUI_DisplaySmallest("N",26,8,false,true);
    GUI_DisplaySmallest("W",4,28,false,true);
    GUI_DisplaySmallest("E",46,28,false,true);
    if(!s->context_valid){tiny("NO POSITION",54,3);return;}
    snprintf_(text,32,"AZ %u.%u",(unsigned)(s->azimuth_tenths/10),(unsigned)(s->azimuth_tenths%10));tiny(text,54,2);
    snprintf_(text,32,"EL %s%u.%u",s->elevation_tenths<0?"-":"+",
        (unsigned)(s->elevation_tenths<0?-s->elevation_tenths:s->elevation_tenths)/10,
        (unsigned)(s->elevation_tenths<0?-s->elevation_tenths:s->elevation_tenths)%10);tiny(text,54,3);
    if(s->elevation_tenths<0){tiny("BELOW HORIZON",54,4);return;}
    int rad=16*(900-s->elevation_tenths)/900;
    int x=27+rad*sine(s->azimuth_tenths)/100;
    int y=30-rad*sine(s->azimuth_tenths+900)/100;
    UI_DrawRectangleBuffer(gFrameBuffer,x-1,y-1,x+1,y+1,true);
}

static void details(const L4S_State *s,char *text)
{
    for(unsigned tx=0;tx<2;tx++) {
        uint32_t base=tx?s->settings.tx_base_hz:s->settings.rx_base_hz;
        uint32_t actual=tx?s->applied.tx_hz:s->applied.rx_hz;
        int32_t corr=tx?s->settings.tx_correction_hz:s->settings.rx_correction_hz;
        unsigned row=1+2*tx;
        if(base)snprintf_(text,32,"%s B %u.%05u",tx?"TX":"RX",(unsigned)(base/1000000u),(unsigned)(base%1000000u/10));
        else snprintf_(text,32,"%s B %s",tx?"TX":"RX",tx&&s->settings.rx_base_hz?"OFF":"---");
        UI_PrintStringSmallNormal(text,0,0,row);
        if(base&&actual&&s->pair_ready)
            snprintf_(text,32,"DELTA %+d CORR %+d",(int)((int32_t)actual-(int32_t)base),(int)corr);
        else snprintf_(text,32,"DELTA --- CORR %+d",(int)corr);
        tiny(text,0,row+1);
    }
    snprintf_(text,32,"STEP %u Hz",s->step_hz);UI_PrintStringSmallNormal(text,0,0,5);
}

void UI_DisplayL4s(void)
{
    const L4S_State *s=L4S_GetState();
    char text[32];
    const L4S_MenuState *menu=L4S_GetMenu();
    const L4S_Store *store=L4S_GetStore();
    const L4S_Macros *macros=L4S_GetMacros();
    UI_DisplayClear();
    if(L4S_MacrosBusy(macros)){
        UI_PrintStringSmallNormal(macros->phase==L4S_MACRO_CONFIRM ? "SAVE F1-F4?" : "SYNC F1-F4",0,127,0);
        UI_PrintStringSmallNormal("4 SLOTS / 92 CHARS",0,0,2);
        UI_PrintStringSmallNormal(macros->phase==L4S_MACRO_CONFIRM ? "MENU:SAVE EXIT:NO" : "EXIT:CANCEL",0,0,6);
    } else if(L4S_StoreBusy(store)) {
        UI_PrintStringSmallNormal(store->error ? "STORAGE ERROR" : store->phase==L4S_STORE_CONFIRM ? "CONFIRM PROFILES" : "SAVING PROFILES",0,127,0);
        snprintf_(text,sizeof(text),"ADD %u UPDATE %u",store->added,store->replaced);UI_PrintStringSmallNormal(text,0,0,2);
        snprintf_(text,sizeof(text),"DELETE %u  %u%%",store->deleted,store->progress);UI_PrintStringSmallNormal(text,0,0,3);
        UI_PrintStringSmallNormal(store->phase==L4S_STORE_CONFIRM ? "MENU:YES EXIT:NO" : "EXIT:CANCEL",0,0,6);
    } else if(menu->open) {display_menu(s,menu);return;}
    else if(!L4S_TrackingActive(s)) {
        UI_PrintStringSmallNormal("LOOK4SAT",0,127,0);
#ifdef ENABLE_L4S_OFFLINE
        if(s->context_valid) {
            UI_PrintStringSmallNormal(s->satellite_name,0,127,2);
            snprintf_(text,sizeof(text),"AOS %u:%02u",(unsigned)(s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
            UI_PrintStringSmallNormal(text,0,127,3);
            UI_PrintStringSmallNormal("UP/DN MENU:START",0,127,4);
        } else {
            UI_PrintStringSmallNormal(s->error?"SYNC / NO PASS":"MENU:OFFLINE",0,127,2);
            UI_PrintStringSmallNormal("CONNECT USB",0,127,4);
        }
#else
        UI_PrintStringSmallNormal("CONNECT USB",0,127,3);
#endif
        UI_PrintStringSmallNormal("EXIT:BACK",0,127,6);
    } else {
        bool hold=s->tx_window_open;
        unsigned view=hold?0:s->ui_page;
        snprintf_(text,sizeof(text),"%.14s",s->context_valid&&s->satellite_name[0]?s->satellite_name:"L4S SATELLITE");
#ifdef ENABLE_L4S_OFFLINE
        if(s->offline&&s->satellite_name[0])snprintf_(text,sizeof(text),"%.14s",s->satellite_name);
#endif
        UI_PrintStringSmallNormal(text,0,0,0);
#ifdef ENABLE_L4S_OFFLINE
        tiny(s->offline?"INT":"EXT",115,0);
#else
        tiny("EXT",115,0);
#endif
        if(view) {
            if(view==1)polar(s,text);else details(s,text);
            tiny(view==1?"POLAR  6:DEL 7:VFO":"DELTA Hz 5:POL 7:VFO",0,6);
        } else {
            bool known=s->applied.revision!=0;
            frequency("RX",known?s->applied.rx_hz:0,s->rx_mode,1,!hold);
            frequency("TX",known&&s->applied.tx_enabled?s->applied.tx_hz:0,s->tx_mode,3,hold);
            
            if(s->context_valid)snprintf_(text,sizeof(text),"A%03u E%+03d",(unsigned)(s->azimuth_tenths/10),(int)(s->elevation_tenths/10));
            else snprintf_(text,sizeof(text),"A--- E---");
            tiny(text,0,5);
            if(s->rssi_dbm==L4S_RSSI_UNKNOWN)snprintf_(text,sizeof(text),"---dBm");
            else snprintf_(text,sizeof(text),"%ddBm",RSSI_DisplayDbm(s->rssi_dbm));
            tiny(text,64,5);
            if(hold)tiny("HOLD",111,5);
            if(hold && (s->owner==L4S_TX_CW || s->cw_state==L4S_CW_DONE))
                snprintf_(text,sizeof(text),"CW %u/%u HOLD EXIT",s->cw_state==L4S_CW_DONE?s->cw_length:s->ops->cw_progress(),s->cw_length);
            else {
                char tx[8],rx[8],timer[9];
                L4S_FormatTone(s->tx_mode==L4S_FM?L4S_CtcssValue(s->arm_active?s->settings.arm_tone:s->settings.tx_tone):0,tx,sizeof(tx));
                L4S_FormatTone(s->rx_mode==L4S_FM?L4S_CtcssValue(s->settings.rx_tone):0,rx,sizeof(rx));
                snprintf_(timer,sizeof(timer),"%c%02u:%02u",s->pass_phase==1?'A':s->pass_phase==2?'L':'E',
                    (unsigned)(s->pass_seconds/60>99?99:s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
                snprintf_(text,sizeof(text),"T%s R%s %s 5/6",tx,rx,hold?"HOLD":s->arm_next?"ARM":s->pass_phase?timer:"MENU");
            }
            if(s->error)snprintf_(text,sizeof(text),"ERROR %02u EXIT:STOP",s->error);
            if(!s->mode_ready)snprintf_(text,sizeof(text),"WAIT PHONE SYNC");
#ifdef ENABLE_L4S_OFFLINE
            if(s->offline&&s->pass_phase==1)snprintf_(text,sizeof(text),"WAIT AOS A%02u:%02u 5/6",(unsigned)(s->pass_seconds/60>99?99:s->pass_seconds/60),(unsigned)(s->pass_seconds%60));
#endif
            tiny(text,0,6);
        }
    }
    ST7565_BlitFullScreen();
}
