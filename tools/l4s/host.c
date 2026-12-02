/* Host-only, no hardware access. Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_protocol.h"
#include "l4s_rssi.h"
#include "l4s_io.h"
#include "app/l4s_control.h"
#include <string.h>
#include "app/l4s_ephemeris.c"
#include "app/l4s_eph_store.c"
#include "app/l4s_ephemeris.inc"
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
#include "app/l4s_operator.inc"
static L4S_State state;
static L4S_MenuState menu;
static bool key_latch;
const L4S_MenuState *L4S_GetMenu(void) { return &menu; }
const L4S_State *L4S_GetState(void) { return &state; }
static uint8_t tx, progress;
static bool active, denied;
static uint32_t clock_ms, cw_start_ms;
static unsigned starts, leaves, writes;
void Host_StoreCancel(void);
static uint32_t observed_store_generation;
static L4S_EphCache eph;
uint64_t L4S_GetUtc(void){return eph.clock.valid?eph.clock.utc_ms+(uint32_t)(clock_ms-eph.clock.tick):0;}
static uint8_t nor[4096+2*L4S_EPH_BANK_SIZE];
static unsigned fault_after,fault_bytes,fault_count;
static bool fault_cut;
static unsigned write_length(unsigned n) {
    if(fault_after && ++fault_count==fault_after){
        fault_cut=true;
        return fault_bytes<n?fault_bytes:n;
    }
    return n;
}
static bool nor_initialized;
static bool eph_read(uint32_t a,void *p,unsigned n){
    if(a<L4S_EPH_META||a-L4S_EPH_META>sizeof(nor)||n>sizeof(nor)-(a-L4S_EPH_META))return false;
    memcpy(p,nor+a-L4S_EPH_META,n);return true;
}
static bool eph_erase(uint32_t a){
    if(a<L4S_EPH_BANK_A||a>=L4S_EPH_BANK_B+L4S_EPH_BANK_SIZE||a%4096)return false;
    memset(nor+a-L4S_EPH_META,255,write_length(4096));return true;
}
static bool eph_program(uint32_t a,const void *p,unsigned n){
    if(a<L4S_EPH_META||a>=L4S_EPH_BANK_B+L4S_EPH_BANK_SIZE||n>L4S_EPH_BANK_B+L4S_EPH_BANK_SIZE-a||a%256+n>256)return false;
    const uint8_t *b=p;uint8_t *d=nor+a-L4S_EPH_META;
    for(unsigned j=0;j<n;j++)if((d[j]&b[j])!=b[j])return false;
    unsigned actual=write_length(n);
    for(unsigned j=0;j<actual;j++)d[j]&=b[j];
    return true;
}
static bool eph_nor_busy(void){return false;}
static const L4S_EphOps eph_ops={eph_read,eph_erase,eph_program,eph_nor_busy};
static uint8_t eph_call(uint8_t action,const uint8_t *p,size_t n){
    L4S_EphCall q={.cache=&eph,.state=&state,.ops=&eph_ops,.data=p,.now=clock_ms,
        .length=n,.action=action,.result=L4S_NOT_READY,.allow_begin=!tx&&!state.local_tracking&&!state.store_busy};
    if(action<=EPH_TICK||action==EPH_TUNE)eph_storage(&q);else eph_tracking(&q);
    return q.result;
}
static uint8_t eph_command_host(const uint8_t *p,size_t n){
    if(n&&p[0]==1)return eph_sync_clock(&eph,p,n,clock_ms);
    uint8_t result=eph_call(EPH_COMMAND,p,n);
    state.store_busy=eph_busy(&eph)||L4S_StoreBusy(L4S_GetStore())||L4S_MacrosBusy(L4S_GetMacros());
    if(state.store_busy)state.pair_ready=false;
    return result;
}
static size_t eph_reply_host(uint8_t *p){
    p[0]=1;p[1]=eph.store.phase;p[2]=eph.store.pending;p[3]=eph.clock.valid;
    L4S_Write32(p+4,eph.store.bank.generation);L4S_Write32(p+8,eph.store.transaction);
    L4S_Write32(p+12,eph.store.offset);L4S_Write16(p+16,eph.store.bank.count);return 18;
}
static bool enter(void) { return !tx && !L4S_StoreBusy(L4S_GetStore()); }
static void leave(void) { Host_StoreCancel();L4S_EphStoreCancel(&eph.store);leaves++; }
static bool validate(const L4S_Pair *p) {
    return p->rx_hz>=18000000u && p->rx_hz<=1300000000u &&
        (!p->tx_enabled || (p->tx_hz>=144000000u && p->tx_hz<=148000000u) ||
         (p->tx_hz>=430000000u && p->tx_hz<=450000000u));
}
static bool apply(const L4S_Pair *p) { (void)p; writes++; return true; }
static bool mode(uint8_t rx,uint8_t tx_mode,uint8_t narrow) { (void)rx;(void)tx_mode;(void)narrow; return true; }
static bool tone(uint16_t value) { return value==0 || value==670 || value==885; }
static bool ptt(void) { if(denied)return false; tx=L4S_TX_VOICE; starts++; return true; }
static void stop(void) { tx=0; active=false; }
static bool cw(const uint8_t *text,uint8_t n,uint8_t wpm) {
    (void)wpm;
    if(denied)return false;
    for(unsigned i=0;i<n;i++) if(!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 /?.,=-+(&",text[i]))return false;
    active=true; tx=L4S_TX_CW; cw_start_ms=clock_ms; starts++; return true;
}
static uint8_t tx_state(void) { return tx; }
static bool cw_active(void) { return active; }
static bool cw_failed(void) { return denied; }
static uint8_t cw_progress(void) { return progress; }
static bool can_retune(void) { return !tx && !active; }
void Host_StoreTick(uint32_t);
uint8_t Host_StoreCommand(const uint8_t *,unsigned,bool,uint16_t *);
size_t Host_StoreReply(const uint8_t *,uint16_t,uint8_t *);
void Host_StorageRead(uint32_t,void *,unsigned);
void Host_StorageWrite(uint32_t,const void *,unsigned);
static void profile_read(uint32_t address,void *out,unsigned n) {
    if(address>=L4S_SAT_PROFILE_ADDR && address<L4S_SAT_PROFILE_ADDR+56*64 && n==64)
        L4S_StoreRead(L4S_GetStore(),(address-L4S_SAT_PROFILE_ADDR)/64,out);
    else Host_StorageRead(address,out,n);
}
static uint8_t profile(uint8_t operation,const uint8_t *p) {
    (void)operation;
    L4S_DefaultConfig(&state.settings);
    state.saved_settings_valid=L4S_LoadSatelliteProfile(p,&state.settings,profile_read);
    state.saved_settings=state.settings;memcpy(state.context_key,p,16);memcpy(state.saved_key,p,16);
    memcpy(state.satellite_name,p+32,16);state.satellite_name[16]=0;
    state.profile_selected=true;state.profile_generation++;
    state.pair_ready=state.mode_ready=false;state.context_valid=false;state.user_modified=false;
    state.pass_phase=0;state.pass_seconds=0;
    return 0;
}
static uint8_t store_command(const uint8_t *p,size_t n) {
    uint8_t result=Host_StoreCommand(p,n,!tx && !active && !menu.open && !state.tx_window_open && !L4S_MacrosBusy(L4S_GetMacros()),&state.correction_step_hz);
    state.store_busy=L4S_StoreBusy(L4S_GetStore())||L4S_MacrosBusy(L4S_GetMacros());if(result==1)state.pair_ready=false;return result;
}
static size_t store_reply(const uint8_t *p,uint8_t *out) {
    size_t n=Host_StoreReply(p,state.correction_step_hz,out);
    if(!state.saved_settings_valid || !L4S_ConfigEqual(&state.settings,&state.saved_settings))out[4]|=8;
    return n;
}
uint8_t Host_MacrosCommand(const uint8_t *,size_t,uint32_t,bool);
size_t Host_MacrosReply(const uint8_t *,size_t,uint8_t *);
void Host_MacrosTick(uint32_t,uint32_t);
static bool apply_settings(const L4S_UserConfig *c){(void)c;return !tx&&!active;}
static uint8_t macro_command(const uint8_t *p,size_t n){
    uint8_t result=Host_MacrosCommand(p,n,state.session,!tx&&!active&&!menu.open&&!state.tx_window_open&&!L4S_StoreBusy(L4S_GetStore()));
    state.store_busy=L4S_StoreBusy(L4S_GetStore())||L4S_MacrosBusy(L4S_GetMacros());if(result==1)state.pair_ready=false;return result;
}
static const L4S_Ops ops={enter,leave,validate,apply,mode,tone,ptt,stop,cw,
                         tx_state,cw_active,cw_failed,cw_progress,can_retune,profile,store_command,store_reply,
                         apply_settings,macro_command,Host_MacrosReply,eph_command_host,eph_reply_host};
void Host_DisplayFont(uint8_t);
void Host_StoreEnsure(void);
EXPORT void Host_Reset(void) { fault_after=fault_count=0;fault_cut=false;Host_DisplayFont(0);Host_StoreEnsure();if(!nor_initialized){memset(nor,255,sizeof(nor));nor_initialized=true;}memset(&eph,0,sizeof(eph));tx=progress=0;active=denied=false;starts=leaves=writes=0;clock_ms=0;key_latch=false;memset(&menu,0,sizeof(menu));L4S_Init(&state,&ops);observed_store_generation=L4S_GetStore()->generation; }
EXPORT void Host_Tick(uint32_t now) {
    clock_ms=now;
    L4S_Tick(&state,now);
    if(eph.clock.valid&&(uint32_t)(now-eph.sync_tick)>=86400000u)eph.clock.valid=false;
    if(eph_busy(&eph))eph_call(EPH_TICK,NULL,0);
    Host_StoreTick(now);Host_MacrosTick(now,state.session);state.store_busy=eph_busy(&eph)||L4S_StoreBusy(L4S_GetStore())||L4S_MacrosBusy(L4S_GetMacros());
    if(L4S_GetStore()->generation!=observed_store_generation) {
        observed_store_generation=L4S_GetStore()->generation;state.pair_ready=false;
        if(state.profile_selected) {
            L4S_UserConfig current;L4S_DefaultConfig(&current);
            bool found=L4S_LoadSatelliteProfile(state.context_key,&current,profile_read);
            if(found!=state.saved_settings_valid || (found && !L4S_ConfigEqual(&current,&state.saved_settings))) {
                state.settings=state.saved_settings=current;state.saved_settings_valid=found;state.user_modified=true;state.profile_generation++;
                if(!found){state.applied.tx_enabled=false;state.mode_ready=false;}
            }
        }
    }
    if(state.local_tracking){
        uint8_t result=eph_call(EPH_SAMPLE,NULL,0);
        if(result!=L4S_APPLIED || state.pass_phase!=2 || !state.context_valid || state.elevation_tenths<0){
            state.pair_ready=false;if(state.tx_window_open)L4S_StopTx(&state,L4S_CANCELLED);
        }
    }
    /* Mock elapsed CW progress, not a timing or RF simulation. */
    if(active) {
        unsigned n=(now-cw_start_ms)/80;
        progress=n>state.cw_length ? state.cw_length : n;
        if(progress>=state.cw_length) { active=false; tx=0; }
    }
    L4S_Tick(&state,now);
}
EXPORT size_t Host_Handle(const uint8_t *body,size_t n,uint32_t now,uint8_t *out) {
    Host_Tick(now); return L4S_Handle(&state,body,n,now,out);
}
EXPORT void Host_Deny(uint8_t value) { denied=value!=0; }
EXPORT bool Host_SampleRssi(uint32_t now,uint16_t raw,int16_t correction) {
    static const uint16_t calibration[4]={100,150,200,250};
    if(!L4S_RssiDue(&state,now,state.tx_window_open || tx_state()!=L4S_TX_OFF))return false;
    L4S_UpdateRssi(&state,now,raw,correction,calibration);return true;
}
EXPORT uint8_t Host_LocalCw(const uint8_t *text,uint8_t n,uint32_t now){return L4S_LocalCw(&state,text,n,now);}
EXPORT void Host_LocalStop(void) { L4S_Abort(&state,L4S_CANCELLED); }
EXPORT unsigned Host_Starts(void) { return starts; }
EXPORT unsigned Host_Writes(void) { return writes; }
EXPORT unsigned Host_Leaves(void) { return leaves; }
EXPORT uint8_t Host_LocalPtt(uint8_t pressed,uint32_t now) { return L4S_LocalPtt(&state,pressed!=0,now); }
EXPORT bool Host_Key(unsigned key,bool pressed) { return L4S_FilterKey(&state,(KEY_Code_t)key,pressed,&key_latch); }
EXPORT unsigned Host_ManualStart(uint32_t now){return L4S_BeginManualCw(&state,now);}
EXPORT void Host_ManualEnd(void){L4S_EndManualCw(&state);}
EXPORT unsigned Host_OperatorKey(unsigned key,uint32_t now){
    L4S_OperatorCall q={.action=3,.state=&state,.key=(KEY_Code_t)key,.now=now};
    operator_key(&q);
    if(q.result==OP_INPUT){if(!state.local_tracking&&state.cw_pending>=8&&state.cw_pending<=10)return L4S_UNSUPPORTED;state.cw_source=state.cw_pending;state.text_key=255;state.tracking_view=L4S_VIEW_CW;}
    if(q.result==OP_DIAL){
        L4S_EphCall e={.cache=&eph,.state=&state,.ops=&eph_ops,.now=clock_ms,.action=EPH_TUNE,.direction=q.argument};
        eph_storage(&e);if(e.result==L4S_APPLIED&&q.argument==EPH_DIAL_DIRECT)state.tracking_view=L4S_VIEW_DIAL;
        if(e.result==L4S_APPLIED&&state.local_tracking)eph_call(EPH_SAMPLE,NULL,0);
        return e.result;
    }
    return q.result;
}
EXPORT void Host_MenuOpen(void) { menu=(L4S_MenuState){.draft=state.settings,.open=true,.step_hz=state.step_hz,.correction_step_hz=state.correction_step_hz};state.menu_open=true; }
EXPORT void Host_CwMenuOpen(void){Host_MenuOpen();menu.cw_only=true;menu.index=6;}
EXPORT bool Host_MenuKey(unsigned key) {
    bool apply=L4S_MenuKey(&menu,(KEY_Code_t)key,state.tx_window_open);
    state.menu_open=menu.open;return apply;
}
EXPORT void Host_MenuDraft(L4S_UserConfig *config) {*config=menu.draft;}
EXPORT void Host_ArmNext(uint8_t choice) { state.settings.arm_tone=choice;state.arm_next=true; }
EXPORT size_t Host_Encode(const uint8_t *body,size_t n,uint8_t *out) { return L4S_EncodeFrame(body,n,out); }

EXPORT void Host_TrackingView(unsigned page) { state.tracking_view=page%3; }

EXPORT unsigned Host_EphInitialized(void){return eph.initialized;}
EXPORT uint64_t Host_EphUtc(uint32_t now){uint64_t utc=0;L4S_EphClockRead(&eph.clock,now,&utc);return utc;}
EXPORT void Host_EphClear(void){memset(nor,255,sizeof(nor));memset(&eph,0,sizeof(eph));}
EXPORT void Host_EphForeign(unsigned bank){if(bank<2)nor[4096+bank*L4S_EPH_BANK_SIZE+8192]=0;else nor[100]=0;}
EXPORT void Host_EphFault(unsigned operation,unsigned bytes){fault_after=operation;fault_bytes=bytes;fault_count=0;fault_cut=false;}
EXPORT unsigned Host_EphCut(void){return fault_cut;}
EXPORT uint8_t Host_EphSelect(int direction){
    L4S_EphCall q={.cache=&eph,.state=&state,.ops=&eph_ops,.now=clock_ms,.action=EPH_SELECT,.direction=direction,.result=L4S_NOT_READY};
    eph_tracking(&q);return q.result;
}
EXPORT uint8_t Host_EphStart(uint32_t now){
    clock_ms=now;
    if(!eph.initialized)eph_call(EPH_TICK,NULL,0);
    if(Host_EphSelect(0)!=L4S_APPLIED||!L4S_StartLocal(&state,now))return L4S_NOT_READY;
    state.settings.rx_base_hz=eph.pass.rx_base_hz;state.settings.tx_base_hz=eph.pass.tx_base_hz;
    state.settings.rx_correction_hz=eph.pass.rx_corr;state.settings.tx_correction_hz=eph.pass.tx_corr;
    state.rx_mode=eph.pass.rx_mode;state.tx_mode=eph.pass.tx_mode;state.step_hz=eph.pass.step_hz;state.mode_ready=true;
    return eph_call(EPH_SAMPLE,NULL,0);
}
EXPORT uint8_t Host_EphTune(int direction){
    L4S_EphCall q={.cache=&eph,.state=&state,.ops=&eph_ops,.now=clock_ms,.action=EPH_TUNE,.direction=direction,.result=L4S_NOT_READY};
    eph_storage(&q);if(q.result==L4S_APPLIED&&(direction==1||direction==-1||direction==EPH_DIAL_TICK))return eph_call(EPH_SAMPLE,NULL,0);
    return q.result;
}
EXPORT uint32_t Host_EphField(unsigned field){
    switch(field){case 0:return state.local_tracking;case 1:return state.pass_phase;
    case 2:return state.azimuth_tenths;case 3:return state.applied.rx_hz;case 4:return state.applied.tx_hz;
    case 5:return state.pair_ready;case 6:return state.tx_window_open;case 7:return eph.store.bank.generation;case 8:return eph.index;case 10:return state.scan_flags;case 11:return state.dial_mode;
    default:return state.pass_seconds;}
}
