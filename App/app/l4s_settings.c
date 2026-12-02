/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_settings.h"
#include "l4s_protocol.h"
#include "dcs.h"
#include "external/printf/printf.h"
#include <string.h>
_Static_assert(offsetof(L4S_UserConfig,squelch)==8,"Legacy profile prefix changed");
static uint8_t profile_key[16];
void L4S_SetProfileKey(const uint8_t key[16]) {memcpy(profile_key,key,16);}
const uint8_t *L4S_GetProfileKey(void) {return profile_key;}
_Static_assert(L4S_PROFILE_ADDR>=0x00A171u && L4S_PROFILE_ADDR+L4S_PROFILE_SIZE<=0x00B000u,"Profile overlaps legacy settings/calibration");
_Static_assert(L4S_SAT_PROFILE_ADDR>=L4S_PROFILE_ADDR+L4S_PROFILE_SIZE &&
    L4S_SAT_PROFILE_ADDR+L4S_SAT_PROFILE_SIZE*L4S_SAT_PROFILE_COUNT==0x00B000u,"Satellite profiles overlap allocated storage");
uint8_t L4S_NativeSidetoneLevel(uint8_t volume)
{
    static const uint8_t levels[]={0,6,11,12,13,14,15};
    return volume<sizeof(levels) ? levels[volume] : 0;
}

void L4S_DefaultConfig(L4S_UserConfig *c) { *c=(L4S_UserConfig){.power=7,.wpm=20,.pitch=60,.volume=4}; }
bool L4S_ValidConfig(const L4S_UserConfig *c)
{
    return c->mode<=3 && c->power<=7 && c->wpm>=10 && c->wpm<=45 && c->pitch>=45 &&
        c->pitch<=120 && c->pitch%5==0 && c->volume<=6 && c->tx_tone<=50 && c->rx_tone<=50 && c->arm_tone<=50 && c->squelch<=9 &&
        (!c->rx_base_hz || (c->rx_base_hz>=18000000u && c->rx_base_hz<=1300000000u)) &&
        (!c->tx_base_hz || (c->tx_base_hz>=18000000u && c->tx_base_hz<=1300000000u)) &&
        c->rx_correction_hz>=-100000 && c->rx_correction_hz<=100000 &&
        c->tx_correction_hz>=-100000 && c->tx_correction_hz<=100000 &&
        c->cw_hang<=200 && c->cw_keyer<=3 && (!c->cw_spacing || (c->cw_spacing>=5 && c->cw_spacing<=44));
}
void L4S_EncodeProfile(const L4S_UserConfig *c,uint8_t out[L4S_PROFILE_SIZE])
{
    memset(out,0,L4S_PROFILE_SIZE);memcpy(out,"L4SP",4);out[4]=2;memcpy(out+5,c,8);memcpy(out+13,profile_key,16);
    out[29]=c->squelch;
    L4S_Write16(out+30,L4S_Crc(out,30));
}
bool L4S_ConfigEqual(const L4S_UserConfig *a,const L4S_UserConfig *b) {
    return !memcmp(a,b,9) && a->rx_base_hz==b->rx_base_hz && a->tx_base_hz==b->tx_base_hz &&
        a->rx_correction_hz==b->rx_correction_hz && a->tx_correction_hz==b->tx_correction_hz &&
        a->cw_hang==b->cw_hang && a->cw_keyer==b->cw_keyer && a->cw_spacing==b->cw_spacing;
}
bool L4S_DecodeProfile(const uint8_t data[L4S_PROFILE_SIZE],L4S_UserConfig *c)
{
    L4S_UserConfig candidate={0};
    if (memcmp(data,"L4SP",4) || (data[4]!=1 && data[4]!=2) ||
        (data[4]==1 && data[29]!=0) || L4S_Read16(data+30)!=L4S_Crc(data,30)) return false;
    memcpy(&candidate,data+5,8);
    candidate.squelch=data[4]==1 ? 0 : data[29];
    if (!L4S_ValidConfig(&candidate)) return false;
    *c=candidate;memcpy(profile_key,data+13,16);return true;
}
bool L4S_SaveProfile(const L4S_UserConfig *c,void (*read)(uint32_t,void *,unsigned),
                     void (*write)(uint32_t,const void *,unsigned))
{
    uint8_t previous[L4S_PROFILE_SIZE],record[L4S_PROFILE_SIZE],verify[L4S_PROFILE_SIZE];
    if(!L4S_ValidConfig(c)) return false;
    read(L4S_PROFILE_ADDR,previous,sizeof(previous));
    bool blank=true;
    for(unsigned i=0;i<sizeof(previous);i++) if(previous[i]!=0xff) blank=false;
    if(!blank && (memcmp(previous,"L4SP",4) || (previous[4]!=1 && previous[4]!=2))) return false;
    L4S_EncodeProfile(c,record);
    if(memcmp(record,previous,sizeof(record))) write(L4S_PROFILE_ADDR,record,sizeof(record));
    read(L4S_PROFILE_ADDR,verify,sizeof(verify));
    return memcmp(record,verify,sizeof(record))==0;
}

static bool blank_record(const uint8_t *data,unsigned size)
{
    for(unsigned i=0;i<size;i++) if(data[i]!=0xff) return false;
    return true;
}
static uint16_t satellite_crc(const uint8_t data[64])
{
    if(data[4]==1)return L4S_Crc(data,60);
    uint8_t copy[64];memcpy(copy,data,64);copy[60]=copy[61]=0;
    return L4S_Crc(copy,64);
}
bool L4S_DecodeSatelliteRecord(const uint8_t data[L4S_SAT_PROFILE_SIZE],L4S_UserConfig *config)
{
    if(memcmp(data,"L4SM",4) || (data[4]!=1 && data[4]!=2) || data[63] ||
        (data[4]==1 && (data[46] || data[47] || data[62])) ||
        L4S_Read16(data+60)!=satellite_crc(data)) return false;
    L4S_UserConfig c={0};memcpy(&c,data+5,9);
    c.rx_base_hz=L4S_Read32(data+30);c.tx_base_hz=L4S_Read32(data+34);
    c.rx_correction_hz=(int32_t)L4S_Read32(data+38);c.tx_correction_hz=(int32_t)L4S_Read32(data+42);
    if(data[4]==2){c.cw_hang=data[46];c.cw_keyer=data[47];c.cw_spacing=data[62];if(!c.cw_hang)return false;}
    if(!L4S_ValidConfig(&c)) return false;
    *config=c;return true;
}
bool L4S_LoadSatelliteProfile(const uint8_t key[16],L4S_UserConfig *config,void (*read)(uint32_t,void *,unsigned))
{
    uint8_t record[L4S_SAT_PROFILE_SIZE];
    for(unsigned i=0;i<L4S_SAT_PROFILE_COUNT;i++) {
        read(L4S_SAT_PROFILE_ADDR+i*sizeof(record),record,sizeof(record));
        if(!memcmp(record+14,key,16) && L4S_DecodeSatelliteRecord(record,config)) return true;
    }
    return false;
}
uint8_t L4S_SaveSatelliteProfile(const uint8_t key[16],const char *name,const L4S_UserConfig *c,
    void (*read)(uint32_t,void *,unsigned),void (*write)(uint32_t,const void *,unsigned))
{
    if(!L4S_ValidConfig(c) || blank_record(key,16)) return 12;
    uint8_t old[L4S_SAT_PROFILE_SIZE],record[L4S_SAT_PROFILE_SIZE]={0},verify[L4S_SAT_PROFILE_SIZE];
    int available=-1,target=-1;
    for(unsigned i=0;i<L4S_SAT_PROFILE_COUNT;i++) {
        read(L4S_SAT_PROFILE_ADDR+i*sizeof(old),old,sizeof(old));
        if(blank_record(old,sizeof(old))) {if(available<0) available=i;}
        else if(!memcmp(old,"L4SM",4) && !memcmp(old+14,key,16)) {
            if(old[4]!=1 && old[4]!=2) return 12;
            target=i;break;
        }
    }
    if(target<0) target=available;
    if(target<0) return 13;
    L4S_EncodeSatelliteRecord(key,name,c,record);
    const uint32_t address=L4S_SAT_PROFILE_ADDR+(unsigned)target*sizeof(record);
    read(address,old,sizeof(old));
    if(memcmp(old,record,sizeof(old))) write(address,record,sizeof(record));
    read(address,verify,sizeof(verify));
    return memcmp(record,verify,sizeof(record)) ? 12 : 0;
}
void L4S_EncodeSatelliteRecord(const uint8_t key[16],const char *name,const L4S_UserConfig *c,uint8_t record[64]) {
    memset(record,0,64);memcpy(record,"L4SM",4);record[4]=1;memcpy(record+5,c,9);memcpy(record+14,key,16);
    L4S_Write32(record+30,c->rx_base_hz);L4S_Write32(record+34,c->tx_base_hz);
    L4S_Write32(record+38,(uint32_t)c->rx_correction_hz);L4S_Write32(record+42,(uint32_t)c->tx_correction_hz);
    strncpy((char *)record+48,name,12);
    if(c->cw_hang){record[4]=2;record[46]=c->cw_hang;record[47]=c->cw_keyer;record[62]=c->cw_spacing;}
    L4S_Write16(record+60,satellite_crc(record));
}
uint8_t L4S_CtcssChoice(uint16_t tenths)
{
    if (!tenths) return 0;
    for (unsigned i=0;i<50;i++) if (CTCSS_Options[i]==tenths) return i+1;
    return 255;
}
uint16_t L4S_CtcssValue(uint8_t choice) { return choice && choice<=50 ? CTCSS_Options[choice-1] : 0; }
void L4S_FormatTone(uint16_t tone,char *text,unsigned size)
{
    if (tone) snprintf_(text,size,"%u.%u",tone/10,tone%10);
    else snprintf_(text,size,"off");
}
#ifdef ENABLE_L4S_RENDER_BANKS
#include "fw_code.h"
#include "ui/l4s_render.h"
extern const FW_CodeImage l4s_render_images[L4S_RENDER_COUNT];
bool L4S_MenuKey(L4S_MenuState *m,KEY_Code_t key,bool busy)
{
    if(key==KEY_EXIT){m->open=false;m->editing=false;return false;}
    L4S_MenuKeyCall call={.action=1,.menu=m,.key=key,.busy=busy};
    return FW_CODE_Run(&l4s_render_images[L4S_RENDER_MENU],&call)&&call.apply;
}
#else
#define L4S_MENU_KEY_DECL bool L4S_MenuKey(L4S_MenuState *m,KEY_Code_t key,bool busy)
#include "l4s_menu_key.inc"
#undef L4S_MENU_KEY_DECL
#endif
#ifndef ENABLE_L4S_RENDER_BANKS
#define L4S_MENU_DECL void L4S_MenuValue(const L4S_MenuState *m,unsigned item,char *text,unsigned size)
#define L4S_MENU_FORMAT snprintf_
#define L4S_MENU_TONE_FORMAT L4S_FormatTone
#define L4S_MENU_TONE_VALUE L4S_CtcssValue
#include "l4s_menu_value.inc"
#undef L4S_MENU_DECL
#undef L4S_MENU_FORMAT
#undef L4S_MENU_TONE_FORMAT
#undef L4S_MENU_TONE_VALUE
#endif
uint8_t L4S_ShortcutMenuIndex(KEY_Code_t key)
{
    switch(key){case KEY_UP:return 10;case KEY_DOWN:return 11;case KEY_STAR:return 12;case KEY_F:return 13;
        case KEY_9:return 1;case KEY_0:return 9;default:return 255;}
}
