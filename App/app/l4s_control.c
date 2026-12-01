/* Copyright 2026 Iu_yang1. SPDX-License-Identifier: Apache-2.0 */
#include "l4s_control.h"
#include "l4s_protocol.h"
#include "l4s_rssi.h"
#include "l4s_io.h"
#ifdef ENABLE_L4S_OFFLINE
#include "l4s_eph_store.h"
#include "l4s_code_loader.h"
#endif
#include "app/app.h"
#include "app/chFrScanner.h"
#include "app/cwapp.h"
#include "app/cwkeyer.h"
#include "app/cwguard.h"
#include "app/cwmacro.h"
#include "app/cpo.h"
#ifdef ENABLE_FEAT_F4HWN_OVERLAY_APPS
#include "apps/app_overlay.h"
#endif
#include "app/scanner.h"
#include "app/uart.h"
#include "driver/gpio.h"
#include "driver/keyboard.h"
#include "driver/backlight.h"
#include "driver/millis.h"
#include "driver/vcp.h"
#include "driver/py25q16.h"
#include "driver/bk4819.h"
#include "dcs.h"
#include "frequencies.h"
#include "misc.h"
#include "radio.h"
#include "settings.h"
#include "ui/ui.h"
#include <string.h>

_Static_assert((int)MODULATION_FM==(int)L4S_FM && (int)MODULATION_AM==(int)L4S_AM &&
    (int)MODULATION_USB==(int)L4S_USB && (int)MODULATION_CW==(int)L4S_CW_MODE,
    "L4S and radio modulation IDs must agree");
static L4S_State state;
static bool initialized, release_latch;
static bool key_release_latch;
static uint8_t requested_page;
static uint32_t last_display_ms;
static bool ptt_raw, ptt_down;
static bool local_ptt_request;
static uint32_t ptt_changed_ms;
static volatile bool usb_lost;
static L4S_MenuState menu;
static L4S_UserConfig profile;
static L4S_Store store;
static L4S_Macros macros;
static L4S_UserConfig pending_config;
static bool local_save_pending,completion_handled;
#ifdef ENABLE_L4S_OFFLINE
static L4S_EphStore eph;
static L4S_EphClock clock_utc;
static L4S_EphPass offline_pass;
static uint32_t offline_updated;
static uint8_t offline_requested;
static bool eph_initialized;
static uint16_t offline_index=UINT16_MAX;
static bool eph_read(uint32_t address, void *data, unsigned size)
{
    if(PY25Q16_ProfileBusy()) return false;
    PY25Q16_ReadBuffer(address,data,size);
    return true;
}
static const L4S_EphOps eph_ops={eph_read,PY25Q16_ProfileEraseStart,
    PY25Q16_ProfileProgramStart,PY25Q16_ProfileBusy};
#endif
static bool apply_user_config(const L4S_UserConfig *config);
static void apply_tone(FREQ_Config_t *target, uint8_t choice);
static void setup_receive(void);
/* Legacy saved mode 1 (RX CW / TX CW) becomes RX USB / TX CW in L4S.
   Normalize only in RAM; do not rewrite stored profiles without consent. */
static void prefer_usb_receive_for_saved_cw(L4S_UserConfig *c)
{
    if (c->mode == 1) c->mode = 2;
}
static void profile_read(uint32_t address,void *data,unsigned size);
static struct {
    VFO_Info_t vfo[2];
    uint8_t tx_vfo, cross, dual, battery_save, key_input, wpm, pitch, volume, squelch, cw_hang, cw_keyer, cw_spacing;
    bool vox, breakin, cross_mode, monitor;
    int8_t scan;
} saved;

bool L4S_Active(void) { return L4S_TrackingActive(&state); }
const L4S_State *L4S_GetState(void) { return &state; }
const L4S_MenuState *L4S_GetMenu(void) { return &menu; }
bool L4S_BlockPhysicalPtt(void) { return L4S_Active() || release_latch || L4S_StoreBusy(&store) || L4S_MacrosBusy(&macros)
#ifdef ENABLE_L4S_OFFLINE
        || L4S_EphStoreBusy(&eph)
#endif
        ; }
const L4S_Store *L4S_GetStore(void) {return &store;}
const L4S_Macros *L4S_GetMacros(void) {return &macros;}
void L4S_RecordLinkError(bool crc) {if(crc)state.crc_errors++;else state.length_errors++;}
void L4S_UsbLost(void) { usb_lost = true; }

static uint8_t tx_state(void)
{
    if (gCW_PlaybackActive || gCW_State != CW_INACTIVE) return L4S_TX_CW;
    if (gCurrentFunction == FUNCTION_TRANSMIT)
        return state.owner == L4S_TX_VOICE ? L4S_TX_VOICE : L4S_TX_LOCAL;
    return L4S_TX_OFF;
}

static void stop_tx(void)
{
    CW_StopPlayback();
    if (gCW_State != CW_INACTIVE) CW_EndTxNow();
    /* Emergency/remote release must not extend TX with Roger/CTCSS tails. */
    setup_receive();
    gPttIsPressed = false; gPttOnePushCounter = 0;
    gFlagEndTransmission = false; gRTTECountdown_10ms = 0;
    release_latch = GPIO_IsPttPressed();
    if (state.arm_active) { apply_tone(&gTxVfo->freq_config_TX,state.settings.tx_tone); state.arm_active=false; }
    if(menu.open) menu.arm_next=false;
    gUpdateDisplay = true; gUpdateStatus = true;
}

static bool enter(void)
{
#ifdef ENABLE_FEAT_F4HWN_OVERLAY_APPS
    if (APP_OverlayRunning()) return false;
#endif
#ifdef ENABLE_L4S_OFFLINE
    if(L4S_EphStoreBusy(&eph))return false;
#endif
    if (L4S_StoreBusy(&store) || L4S_MacrosBusy(&macros) || PY25Q16_ProfileBusy() || tx_state() || gCW_Recording ||
        (gScreenToDisplay != DISPLAY_MAIN && gScreenToDisplay != DISPLAY_L4S) ||
        SCANNER_IsScanning() || gCssBackgroundScan || gRequestSaveSettings || gRequestSaveVFO ||
        (gEeprom.CW_KEY_INPUT & CW_KEY_FLAG_USB_PORT) || GPIO_IsPttPressed() || release_latch ||
        gKeyReading0 != KEY_INVALID || gKeyReading1 != KEY_INVALID)
        return false;
    SETTINGS_SaveVfoIndicesFlush();
    memcpy(saved.vfo, gEeprom.VfoInfo, sizeof(saved.vfo));
    saved.tx_vfo=gEeprom.TX_VFO; saved.cross=gEeprom.CROSS_BAND_RX_TX;
    saved.dual=gEeprom.DUAL_WATCH; saved.battery_save=gEeprom.BATTERY_SAVE;
    saved.vox=gEeprom.VOX_SWITCH; saved.key_input=gEeprom.CW_KEY_INPUT;
    saved.wpm=gEeprom.CW_KEY_WPM; saved.breakin=gEeprom.CW_BREAKIN_ENABLE;
    saved.pitch=gEeprom.CW_TONE_FREQUENCY; saved.volume=gEeprom.CW_SIDETONE_LEVEL;
    saved.squelch=gEeprom.SQUELCH_LEVEL;
    saved.cw_hang=gEeprom.CW_HANG_10MS;saved.cw_keyer=gEeprom.CW_KEYER_MODE;saved.cw_spacing=gEeprom.CW_FARNSWORTH_WPM;
    saved.cross_mode=gCW_CrossMode; saved.monitor=gMonitor; saved.scan=gScanStateDir;
    VFO_Info_t original_rx=*gRxVfo, original_tx=*gTxVfo;
    state.applied=(L4S_Pair){original_rx.pRX->Frequency*10, original_tx.pTX->Frequency*10, 0, false};
    state.rx_mode=original_rx.Modulation; state.tx_mode=original_tx.Modulation;
    gEeprom.VfoInfo[0]=original_rx; gEeprom.VfoInfo[1]=original_tx;
    gEeprom.TX_VFO=1; gEeprom.CROSS_BAND_RX_TX=CROSS_BAND_CHAN_B;
    gEeprom.DUAL_WATCH=DUAL_WATCH_OFF; gEeprom.BATTERY_SAVE=0;
    gEeprom.VOX_SWITCH=false; gEeprom.CW_KEY_INPUT=CW_KEY_INPUT_HANDKEY;
    gEeprom.CW_BREAKIN_ENABLE=true; gCW_CrossMode=false;
    gScanStateDir=SCAN_OFF; gScheduleScanListen=gScheduleDualWatch=false;
    gVfoConfigureMode=VFO_CONFIGURE_NONE;
    gFlagReconfigureVfos=gFlagResetVfos=false;
    for (unsigned i=0;i<2;i++) {
        VFO_Info_t *v=&gEeprom.VfoInfo[i];
        v->pRX=&v->freq_config_RX; v->pTX=&v->freq_config_TX;
        v->FrequencyReverse=false; v->TX_OFFSET_FREQUENCY_DIRECTION=TX_OFFSET_FREQUENCY_DIRECTION_OFF;
        v->freq_config_RX.CodeType=CODE_TYPE_OFF; v->freq_config_TX.CodeType=CODE_TYPE_OFF;
        v->DTMF_PTT_ID_TX_MODE=PTT_ID_OFF;
    }
    FUNCTION_Select(FUNCTION_FOREGROUND); RADIO_SelectVfos(); RADIO_SetupRegisters(true);
    uint8_t record[L4S_PROFILE_SIZE];
    L4S_DefaultConfig(&profile); profile.power=original_tx.OUTPUT_POWER;
    PY25Q16_ReadBuffer(L4S_PROFILE_ADDR,record,sizeof(record));
    state.saved_settings_valid=L4S_DecodeProfile(record,&profile);
    prefer_usb_receive_for_saved_cw(&profile);
    state.saved_settings=profile;memset(state.saved_key,0,16);memset(state.context_key,0,16);
    if(state.saved_settings_valid) memcpy(state.saved_key,L4S_GetProfileKey(),16);
    state.user_modified=false;
    state.profile_selected=false;state.step_hz=100;
    apply_user_config(&profile); state.settings=profile;
    state.rx_mode=gRxVfo->Modulation;
    state.tx_mode=gTxVfo->Modulation;
    memset(&menu,0,sizeof(menu)); state.menu_open=false;
    usb_lost=false;
    gRequestDisplayScreen=DISPLAY_INVALID;
    GUI_SelectNextDisplay(DISPLAY_L4S);
    gUpdateDisplay=true; gUpdateStatus=true;
    return true;
}

static void leave(void)
{
    L4S_StoreCancel(&store);L4S_MacrosCancel(&macros);local_save_pending=false;
#ifdef ENABLE_L4S_OFFLINE
    L4S_EphStoreCancel(&eph);
#endif
    memcpy(gEeprom.VfoInfo,saved.vfo,sizeof(saved.vfo));
    gEeprom.TX_VFO=saved.tx_vfo; gEeprom.CROSS_BAND_RX_TX=saved.cross;
    gEeprom.DUAL_WATCH=saved.dual; gEeprom.BATTERY_SAVE=saved.battery_save;
    gEeprom.VOX_SWITCH=saved.vox; gEeprom.CW_KEY_INPUT=saved.key_input;
    gEeprom.CW_KEY_WPM=saved.wpm; gEeprom.CW_BREAKIN_ENABLE=saved.breakin;
    gEeprom.CW_TONE_FREQUENCY=saved.pitch; gEeprom.CW_SIDETONE_LEVEL=saved.volume;
    gEeprom.SQUELCH_LEVEL=saved.squelch;
    gEeprom.CW_HANG_10MS=saved.cw_hang;gEeprom.CW_KEYER_MODE=saved.cw_keyer;gEeprom.CW_FARNSWORTH_WPM=saved.cw_spacing;
    gCW_CrossMode=saved.cross_mode;
    RADIO_SelectVfos(); gMonitor=saved.monitor; RADIO_SetupRegisters(true);
    if(saved.monitor) APP_StartListening(FUNCTION_MONITOR);
    gRequestDisplayScreen=DISPLAY_INVALID;
    GUI_SelectNextDisplay(DISPLAY_MAIN);
    gScanStateDir=saved.scan;
    menu.open=false;state.menu_open=false;
    gUpdateDisplay=true; gUpdateStatus=true;
}

static bool validate_pair(const L4S_Pair *p)
{
    if (RX_freq_check(p->rx_hz/10) != 0) return false;
    if (p->tx_enabled && (RX_freq_check(p->tx_hz/10) != 0 ||
        (gTxVfo->TX_LOCK && TX_freq_check(p->tx_hz/10) != 0))) return false;
    return true;
}

static bool can_retune(void)
{
    return gCurrentFunction != FUNCTION_TRANSMIT && gCW_State == CW_INACTIVE && !gCW_PlaybackActive &&
        (!GPIO_IsPttPressed() || local_ptt_request);
}

bool L4S_ReceiveMonitor(void)
{
    return gRxVfo->Modulation==MODULATION_CW || gRxVfo->Modulation==MODULATION_USB || gEeprom.SQUELCH_LEVEL==0;
}

static void setup_receive(void)
{
    gMonitor=L4S_ReceiveMonitor();
    RADIO_SetupRegisters(true);
    if(gMonitor) APP_StartListening(FUNCTION_MONITOR);
}

static bool apply_pair(const L4S_Pair *p)
{
    if (!can_retune() || !validate_pair(p)) return false;
    const uint32_t f[2]={p->rx_hz/10, p->tx_enabled ? p->tx_hz/10 : p->rx_hz/10};
    for (unsigned i=0;i<2;i++) {
        VFO_Info_t *v=&gEeprom.VfoInfo[i];
        v->freq_config_RX.Frequency=v->freq_config_TX.Frequency=f[i];
        v->Band=FREQUENCY_GetBand(f[i]); v->StepFrequency=1;
        RADIO_ConfigureSquelchAndOutputPower(v);
    }
    setup_receive(); gUpdateDisplay=true;
    return true;
}

static bool set_mode(uint8_t rx, uint8_t tx, uint8_t narrow)
{
    static const uint8_t modes[]={MODULATION_FM,MODULATION_AM,MODULATION_USB,MODULATION_CW};
    if (!can_retune() || rx>3 || (tx!=L4S_FM && tx!=L4S_CW_MODE)) return false;
    gRxVfo->Modulation=modes[rx]; gTxVfo->Modulation=modes[tx];
    gRxVfo->CHANNEL_BANDWIDTH=gTxVfo->CHANNEL_BANDWIDTH=narrow ? BANDWIDTH_NARROW : BANDWIDTH_WIDE;
    gRxVfo->freq_config_RX.CodeType=CODE_TYPE_OFF;
    if (tx==L4S_CW_MODE) gTxVfo->freq_config_TX.CodeType=CODE_TYPE_OFF;
    static const uint8_t zero_key[16]={0};
    const bool use_profile=memcmp(state.saved_key,state.context_key,16)==0 || memcmp(state.saved_key,zero_key,16)==0;
    state.settings.tx_tone=use_profile ? profile.tx_tone : 0; state.settings.rx_tone=use_profile ? profile.rx_tone : 0;
    apply_tone(&gRxVfo->freq_config_RX,rx==L4S_FM ? state.settings.rx_tone : 0);
    apply_tone(&gTxVfo->freq_config_TX,tx==L4S_FM ? state.settings.tx_tone : 0);
    state.settings.mode=tx==L4S_FM ? (narrow ? 3 : 0) : rx==L4S_USB ? 2 : 1;
    RADIO_SelectVfos(); setup_receive();
    gUpdateDisplay=true; return true;
}

static bool apply_rx_mode(uint8_t mode)
{
    if((mode!=1 && mode!=2) || state.tx_mode!=L4S_CW_MODE ||
        (state.rx_mode!=L4S_CW_MODE && state.rx_mode!=L4S_USB) ||
        state.tx_window_open || !can_retune()) return false;
    gRxVfo->Modulation=mode==1 ? MODULATION_CW : MODULATION_USB;
    state.rx_mode=mode==1 ? L4S_CW_MODE : L4S_USB;
    state.settings.mode=mode;state.user_modified=true;state.profile_generation++;
    setup_receive();return true;
}

static void apply_tone(FREQ_Config_t *target,uint8_t choice)
{
    target->CodeType=choice ? CODE_TYPE_CONTINUOUS_TONE : CODE_TYPE_OFF;
    target->Code=choice ? choice-1 : 0;
}

static bool apply_user_config(const L4S_UserConfig *c)
{
    if (!L4S_ValidConfig(c) || !can_retune() || state.tx_window_open || GPIO_IsPttPressed()) return false;
    const bool fm=c->mode==0 || c->mode==3;
    gRxVfo->Modulation=fm ? MODULATION_FM : c->mode==1 ? MODULATION_CW : MODULATION_USB;
    gTxVfo->Modulation=fm ? MODULATION_FM : MODULATION_CW;
    if(fm) gRxVfo->CHANNEL_BANDWIDTH=gTxVfo->CHANNEL_BANDWIDTH=c->mode==3 ? BANDWIDTH_NARROW : BANDWIDTH_WIDE;
    gTxVfo->OUTPUT_POWER=c->power;
    gEeprom.CW_KEY_WPM=c->wpm;gEeprom.CW_TONE_FREQUENCY=c->pitch;gEeprom.CW_SIDETONE_LEVEL=L4S_NativeSidetoneLevel(c->volume);
    gEeprom.CW_HANG_10MS=c->cw_hang?c->cw_hang:30;gEeprom.CW_KEYER_MODE=c->cw_hang?c->cw_keyer:1;gEeprom.CW_FARNSWORTH_WPM=c->cw_spacing;
    gEeprom.SQUELCH_LEVEL=c->squelch;
    apply_tone(&gTxVfo->freq_config_TX,fm ? c->tx_tone : 0);
    apply_tone(&gRxVfo->freq_config_RX,fm ? c->rx_tone : 0);
    for(unsigned i=0;i<2;i++) RADIO_ConfigureSquelchAndOutputPower(&gEeprom.VfoInfo[i]);
    RADIO_SelectVfos();setup_receive();
    return true;
}

static void profile_read(uint32_t address,void *data,unsigned size)
{
    if(store.ready && size==64 && address>=L4S_SAT_PROFILE_ADDR && address<L4S_SAT_PROFILE_ADDR+56*64) {
        L4S_StoreRead(&store,(address-L4S_SAT_PROFILE_ADDR)/64,data);return;
    }
    PY25Q16_ReadBuffer(address,data,size);
}
static void raw_profile_read(uint32_t address,void *data,unsigned size) {PY25Q16_ReadBuffer(address,data,size);}
static bool valid_profile_record(const uint8_t record[64]) {
    L4S_UserConfig c;if(!L4S_DecodeSatelliteRecord(record,&c))return false;
    if(!c.rx_base_hz)return !c.tx_base_hz;
    L4S_Pair pair={c.rx_base_hz,c.tx_base_hz,0,c.tx_base_hz!=0};
    return validate_pair(&pair);
}
static const L4S_StoreOps store_ops={raw_profile_read,PY25Q16_ProfileEraseStart,PY25Q16_ProfileProgramStart,PY25Q16_ProfileBusy,valid_profile_record};

static bool tone(uint16_t tenths)
{
    if (!can_retune()) return false;
    unsigned index=0;
    if (tenths) {
        if (gTxVfo->Modulation != MODULATION_FM) return false;
        for (index=0;index<50 && CTCSS_Options[index]!=tenths;index++);
        if (index==50) return false;
    }
    gTxVfo->freq_config_TX.CodeType=CODE_TYPE_OFF;
    if (tenths) {
        gTxVfo->freq_config_TX.CodeType=CODE_TYPE_CONTINUOUS_TONE;
        gTxVfo->freq_config_TX.Code=index;
    }
    return true;
}

static bool ptt_on(void)
{
    if (!can_retune() || state.menu_open || release_latch || gEeprom.KEY_LOCK || (!local_ptt_request && GPIO_IsPttPressed()) ||
        (gTxVfo->BUSY_CHANNEL_LOCK && (g_SquelchLost || gCurrentFunction==FUNCTION_RECEIVE))) return false;
    const bool arm=local_ptt_request && state.arm_active;
    if (arm) apply_tone(&gTxVfo->freq_config_TX,state.settings.arm_tone);
    gPttIsPressed=true; RADIO_PrepareTX();
    if (gCurrentFunction!=FUNCTION_TRANSMIT) {
        gPttIsPressed=false;apply_tone(&gTxVfo->freq_config_TX,state.settings.tx_tone);return false;
    }
    state.arm_active=arm;
    gUpdateDisplay=true; return true;
}

static bool cw_start(const uint8_t *text, uint8_t length, uint8_t wpm)
{
    if (!can_retune() || state.menu_open || release_latch || GPIO_IsPttPressed() || gEeprom.KEY_LOCK || CW_GuardIsLocked() || gBatteryDisplayLevel==0 ||
        gBatteryDisplayLevel>6 || !validate_pair(&state.applied) ||
        (gTxVfo->BUSY_CHANNEL_LOCK && (g_SquelchLost || gCurrentFunction==FUNCTION_RECEIVE))) return false;
    gEeprom.CW_KEY_WPM=wpm;
    if (!CW_StartRemoteTextPlayback(text,length)) return false;
    /* The lead-in runs before RADIO_PrepareTX clears the previous attempt's status.
       Do not let that historical status fail an accepted message before its first dit. */
    gTxTimerCountdown_500ms=0;
    gTxTimeoutReached=false;
    RADIO_SetVfoState(VFO_STATE_NORMAL);
    return true;
}

static bool cw_active(void) { return gCW_PlaybackActive; }
static bool cw_failed(void) { return gTxTimeoutReached || CW_GuardIsLocked() || VfoState[1]!=VFO_STATE_NORMAL; }
static uint8_t cw_progress(void) { return CW_TextPlaybackPosition(); }
static uint8_t select_profile(uint8_t operation,const uint8_t *p)
{
    (void)operation;
    L4S_UserConfig candidate;
    L4S_DefaultConfig(&candidate);candidate.power=saved.vfo[saved.tx_vfo].OUTPUT_POWER;
    bool found=L4S_LoadSatelliteProfile(p,&candidate,profile_read);
    if(!found) {
        uint8_t record[L4S_PROFILE_SIZE];L4S_UserConfig legacy;
        profile_read(L4S_PROFILE_ADDR,record,sizeof(record));
        if(L4S_DecodeProfile(record,&legacy) && !memcmp(L4S_GetProfileKey(),p+16,16)) {candidate=legacy;found=true;}
    }
    prefer_usb_receive_for_saved_cw(&candidate);
    if(!apply_user_config(&candidate)) return L4S_TX_REJECTED;
    profile=state.settings=state.saved_settings=candidate;
    memcpy(state.context_key,p,16);memcpy(state.saved_key,p,16);
    memcpy(state.satellite_name,p+32,16);state.satellite_name[16]=0;
    state.saved_settings_valid=found;state.profile_selected=true;state.profile_generation++;
    state.context_valid=false;state.pass_phase=0;state.pass_seconds=0;
    state.pair_ready=state.mode_ready=false;state.user_modified=false;
    state.arm_next=false;state.arm_active=false;
    state.rx_mode=gRxVfo->Modulation;
    state.tx_mode=gTxVfo->Modulation;
    gUpdateDisplay=true;return L4S_APPLIED;
}
static uint8_t store_command(const uint8_t *p,size_t n) {
#ifdef ENABLE_L4S_OFFLINE
    if(L4S_EphStoreBusy(&eph) && (!n || p[0]!=0))return L4S_BUSY;
#endif
    bool allowed=!state.tx_window_open && can_retune() && !GPIO_IsPttPressed() && !menu.open && !L4S_MacrosBusy(&macros);
    uint8_t result=L4S_StoreCommand(&store,p,n,allowed,&state.correction_step_hz);
    if(result==L4S_ACCEPTED){state.pair_ready=false;completion_handled=false;}
    state.store_busy=L4S_StoreBusy(&store)||L4S_MacrosBusy(&macros);return result;
}
static size_t store_reply(const uint8_t *p,uint8_t *out) {
    size_t n=L4S_StoreReply(&store,p,state.correction_step_hz,out);
    if(!state.saved_settings_valid || !L4S_ConfigEqual(&state.settings,&state.saved_settings))out[4]|=8;
    return n;
}
static uint8_t macro_command(const uint8_t *p,size_t n) {
#ifdef ENABLE_L4S_OFFLINE
    if(L4S_EphStoreBusy(&eph) && (!n || p[0]!=0))return L4S_BUSY;
#endif
    bool allowed=!L4S_StoreBusy(&store)&&!state.tx_window_open&&!state.owner&&!tx_state()&&!menu.open&&can_retune();
    uint8_t result=L4S_MacrosCommand(&macros,p,n,state.session,allowed);
    state.store_busy=L4S_StoreBusy(&store)||L4S_MacrosBusy(&macros);if(result==1)state.pair_ready=false;
    return result;
}
static size_t macro_reply(const uint8_t *p,size_t n,uint8_t *out){return L4S_MacrosReply(&macros,p,n,out);}
#ifdef ENABLE_L4S_OFFLINE
static uint8_t ephemeris_command(const uint8_t *p,size_t n)
{
    if(!eph_initialized)return L4S_NOT_READY;
    if(!n)return L4S_BAD_LENGTH;
    if(p[0]==0)return n==1?L4S_APPLIED:L4S_BAD_LENGTH;
    if(p[0]==5 && n==5 && L4S_Read32(p+1)==eph.transaction){L4S_EphStoreCancel(&eph);return L4S_APPLIED;}
    if(p[0]==1 && n==9) {
        uint64_t utc=L4S_Read32(p+1)|(uint64_t)L4S_Read32(p+5)<<32;
        L4S_EphClockSync(&clock_utc,utc,millis());
        return L4S_APPLIED;
    }
    if(state.tx_window_open||state.owner||!can_retune()||menu.open||
        L4S_StoreBusy(&store)||L4S_MacrosBusy(&macros))return L4S_BUSY;
    if(!L4S_LoadCode(false))return L4S_BUSY;
    if(p[0]==2 && n==13) {
        if(!L4S_EphStoreBegin(&eph,L4S_Read32(p+1),L4S_Read32(p+5),L4S_Read32(p+9)))return L4S_BUSY;
        state.store_busy=true;state.pair_ready=false;return L4S_ACCEPTED;
    }
    if(p[0]==3 && n>9 && n<=73)
        return L4S_EphStorePut(&eph,L4S_Read32(p+1),L4S_Read32(p+5),p+9,n-9,millis())?L4S_ACCEPTED:L4S_BUSY;
    if(p[0]==4 && n==5)
        return L4S_EphStoreFinish(&eph,L4S_Read32(p+1))?L4S_ACCEPTED:L4S_BUSY;
    return L4S_BAD_LENGTH;
}

static size_t ephemeris_reply(uint8_t *p)
{
    p[0]=1;p[1]=eph.phase;p[2]=eph.pending;p[3]=clock_utc.valid;
    L4S_Write32(p+4,eph.bank.generation);L4S_Write32(p+8,eph.transaction);
    L4S_Write32(p+12,eph.offset);L4S_Write16(p+16,eph.bank.count);
    return 18;
}

static uint32_t offline_seconds(uint64_t delta)
{
    return (uint32_t)(delta > UINT32_MAX ? UINT32_MAX : delta) / 1000u;
}

static bool offline_select(uint64_t utc,int direction)
{
    if(!eph.active||L4S_EphStoreBusy(&eph)||!L4S_LoadCode(false)||
       !L4S_EphSelectPass(L4S_EphStoreRead,&eph,&eph.bank,utc,&offline_index,direction,&offline_pass)) {
        state.context_valid=false;state.error=L4S_NOT_READY;return false;
    }
    memcpy(state.satellite_name,offline_pass.name,sizeof(state.satellite_name));
    state.context_valid=true;state.error=0;return true;
}

static bool offline_start(uint64_t utc)
{
    if(!offline_select(utc,0)||!enter())return false;
    uint8_t profile_args[48]={0};
    memcpy(profile_args,offline_pass.profile_key,16);
    memcpy(profile_args+32,offline_pass.name,16);
    if(select_profile(0,profile_args)!=L4S_APPLIED){leave();return false;}
    state.offline=true;state.mode_ready=true;state.context_valid=false;
    state.rssi_dbm=L4S_RSSI_UNKNOWN;state.rssi=0;state.applied.revision=0;
    state.settings.rx_base_hz=offline_pass.rx_base_hz;state.settings.tx_base_hz=offline_pass.tx_base_hz;
    state.error=0;state.pair_ready=false;
    return true;
}

static void offline_tick(uint64_t utc,uint32_t now)
{
    if(!state.offline)return;
    if(utc>eph.bank.valid_until_ms||utc>offline_pass.start_ms+offline_pass.duration_ms) {
        L4S_Abort(&state,L4S_CANCELLED);return;
    }
    if(utc<offline_pass.start_ms) {
        state.pass_phase=1;
        state.pass_seconds=offline_seconds(offline_pass.start_ms-utc)+1u;
        state.pair_ready=false;return;
    }
    if(state.tx_window_open||state.owner||state.store_busy||menu.open||!can_retune())return;
    if(state.pair_ready&&(uint32_t)(now-offline_updated)<250)return;
    if(!L4S_LoadCode(false)){state.pair_ready=false;return;}
    offline_updated=now;
    L4S_EphPoint point;
    if(!L4S_EphAtTime(L4S_EphStoreRead,&eph,&offline_pass,utc,&point)) {
        L4S_Abort(&state,L4S_CANCELLED);return;
    }
    uint32_t rx=state.settings.rx_base_hz,tx=state.settings.tx_base_hz;
    int32_t dr=point.rx_offset_hz,dt=point.tx_offset_hz;
    if(offline_pass.encoding==L4S_EPH_VELOCITY) {
        L4S_EphDoppler(rx,point.velocity_half_mps,false,&dr);
        L4S_EphDoppler(tx,point.velocity_half_mps,true,&dt);
    } else if(rx!=offline_pass.rx_base_hz||tx!=offline_pass.tx_base_hz) {
        state.pair_ready=false;state.error=L4S_STALE;return;
    }
    /* A missing saved mode/tone profile permits RX, not an unconfigured uplink. */
    L4S_Pair pair={.revision=state.applied.revision+1,.tx_enabled=tx&&state.saved_settings_valid};
    if(!L4S_EphTarget(rx,dr,state.settings.rx_correction_hz,state.step_hz,&pair.rx_hz)||
       (pair.tx_enabled&&!L4S_EphTarget(tx,dt,state.settings.tx_correction_hz,state.step_hz,&pair.tx_hz))) {
        state.pair_ready=false;state.error=L4S_RANGE;return;
    }
    uint8_t result=L4S_ApplyTrackingPair(&state,pair);
    if(result!=L4S_APPLIED){state.pair_ready=false;state.error=result;}
    state.azimuth_tenths=point.azimuth_tenths;state.elevation_tenths=point.elevation_tenths;
    state.context_valid=true;state.pass_phase=2;
    state.pass_seconds=offline_seconds(offline_pass.start_ms+offline_pass.duration_ms-utc);
    state.pass_updated=now;
}
#endif
static const L4S_Ops ops={enter,leave,validate_pair,apply_pair,set_mode,tone,ptt_on,stop_tx,
                         cw_start,tx_state,cw_active,cw_failed,cw_progress,can_retune,select_profile,store_command,store_reply,
                         apply_user_config,macro_command,macro_reply
#ifdef ENABLE_L4S_OFFLINE
                         ,ephemeris_command,ephemeris_reply
#endif
};

void L4S_ControlTick(void)
{
    if (!initialized) { L4S_Init(&state,&ops);L4S_StoreInit(&store,&store_ops);L4S_MacrosInit(&macros,&store_ops);
        initialized=true; }
    if (requested_page) {
        const uint8_t page = requested_page;
        requested_page = 0;
        if (!L4S_Active() && !tx_state() && !gCW_PlaybackActive && !gCW_Recording) {
            if (page == 1) {
#ifdef ENABLE_L4S_OFFLINE
                offline_index=UINT16_MAX;offline_requested=4;state.context_valid=false;
#endif
                GUI_SelectNextDisplay(DISPLAY_L4S);
            }
            else if (page == 2) CPO_Enter();
        }
    }
    /* Expire the session before a flash commit or a newly pressed local PTT. */
    if(usb_lost) {state.usb_losses++;if(state.session)L4S_Abort(&state,L4S_CANCELLED);usb_lost=false;}
    L4S_Tick(&state,millis());
    L4S_StoreTick(&store,millis());
    L4S_MacrosTick(&macros,millis(),state.session);
    const uint32_t sample_time=millis();
#ifdef ENABLE_L4S_OFFLINE
    if(!eph_initialized && L4S_LoadCode(false)) {
        L4S_EphStoreInit(&eph,&eph_ops);
        eph_initialized=true;
    }
    if(eph_initialized && L4S_EphStoreBusy(&eph)) {
        if(PY25Q16_ProfileBusy()) {
            if(eph.pending && (uint32_t)(sample_time-eph.started)>3000u)eph.phase=EPH_FAILED;
        } else if(L4S_LoadCode(false))L4S_EphStoreTick(&eph,sample_time);
        else {eph.phase=EPH_FAILED;eph.pending=false;}
    }
    state.store_busy=L4S_StoreBusy(&store)||L4S_MacrosBusy(&macros)||L4S_EphStoreBusy(&eph);
    uint64_t utc;
    if(L4S_EphClockRead(&clock_utc,sample_time,&utc)) {
        if(offline_requested && gKeyReading0==KEY_INVALID && gKeyReading1==KEY_INVALID) {
            unsigned request=offline_requested;offline_requested=0;
            if(!L4S_Active()) {
                if(request==1) {
                    if(!offline_start(utc))state.error=L4S_NOT_READY;
                } else offline_select(utc,request==2?1:request==3?-1:0);
                gUpdateDisplay=true;
            }
        }
        if(!L4S_Active() && gScreenToDisplay==DISPLAY_L4S && state.context_valid) {
            uint32_t seconds=utc<offline_pass.start_ms?offline_seconds(offline_pass.start_ms-utc)+1u:0;
            if(state.pass_seconds!=seconds){state.pass_seconds=seconds;gUpdateDisplay=true;}
            if(utc>offline_pass.start_ms+offline_pass.duration_ms){state.context_valid=false;gUpdateDisplay=true;}
        }
        offline_tick(utc,sample_time);
    }
#endif
    if (L4S_RssiDue(&state,sample_time,state.tx_window_open || tx_state()!=L4S_TX_OFF)) {
        L4S_UpdateRssi(&state,sample_time,BK4819_GetRSSI(),RADIO_GetRssiCorrection(),gEEPROM_RSSI_CALIB[gRxVfo->Band]);
    }
    if(store.phase==L4S_STORE_DONE && !completion_handled && !GPIO_IsPttPressed() && can_retune()) {
        if(L4S_Active()) {
            L4S_UserConfig current;bool found;
            if(local_save_pending){current=pending_config;found=true;}
            else {
                L4S_DefaultConfig(&current);
                found=L4S_LoadSatelliteProfile(state.context_key,&current,profile_read);
                prefer_usb_receive_for_saved_cw(&current);
            }
            const bool unchanged=!local_save_pending && found==state.saved_settings_valid &&
                (!found || L4S_ConfigEqual(&current,&state.saved_settings));
            if(!unchanged && apply_user_config(&current)) {
                profile=state.settings=state.saved_settings=current;memcpy(state.saved_key,state.context_key,16);
                state.saved_settings_valid=found;state.user_modified=true;state.profile_generation++;
                state.rx_mode=gRxVfo->Modulation;
                state.tx_mode=gTxVfo->Modulation;
                state.pair_ready=false;state.mode_ready=found;
                state.arm_next=local_save_pending && menu.arm_next;
                if(!found)state.applied.tx_enabled=false;
                menu.open=false;state.menu_open=false;gUpdateDisplay=true;
            }
        }
        local_save_pending=false;completion_handled=true;
    }
    if((store.phase==L4S_STORE_FAILED || store.phase==L4S_STORE_CANCELLED) && local_save_pending) {
        menu.error=store.error;local_save_pending=false;gUpdateDisplay=true;
    }
    state.store_busy=L4S_StoreBusy(&store) || L4S_MacrosBusy(&macros) || (store.phase==L4S_STORE_DONE && !completion_handled);
#ifdef ENABLE_L4S_OFFLINE
    state.store_busy |= L4S_EphStoreBusy(&eph);
#endif
    if (release_latch && !GPIO_IsPttPressed()) release_latch=false;
    if (L4S_Active()) {
        const bool timed_out = state.tx_window_open && (uint32_t)(millis()-state.tx_started) >=
            ((uint32_t)gEeprom.TX_TIMEOUT_TIMER+1)*5000u;
        if (timed_out) {
            L4S_StopTx(&state,L4S_TIMEOUT);
        }
        const bool physical=GPIO_IsPttPressed();
        if (physical!=ptt_raw) { ptt_raw=physical; ptt_changed_ms=millis(); }
        if (physical!=ptt_down && (!physical || (uint32_t)(millis()-ptt_changed_ms)>=30u)) {
            ptt_down=physical;
            local_ptt_request=physical;
            const uint8_t result=L4S_LocalPtt(&state,physical,millis());
            local_ptt_request=false;
            if (physical && result!=L4S_APPLIED) release_latch=true;
        }
    } else ptt_down=ptt_raw=GPIO_IsPttPressed();
    L4S_Tick(&state,millis());
    if (L4S_Active() && (uint32_t)(millis()-last_display_ms)>=250u) {
        last_display_ms=millis(); gUpdateDisplay=true; gUpdateStatus=true;
    }
}

bool L4S_LocalKey(KEY_Code_t key, bool pressed, bool held)
{
#ifdef ENABLE_L4S_OFFLINE
    if(L4S_EphStoreBusy(&eph)) {
        if(pressed&&!held&&key==KEY_EXIT)L4S_EphStoreCancel(&eph);
        return true;
    }
    if(!L4S_Active() && gScreenToDisplay==DISPLAY_L4S &&
       (key==KEY_MENU||key==KEY_UP||key==KEY_DOWN)) {
        if(!pressed) {
            if(clock_utc.valid)offline_requested=key==KEY_MENU?1:key==KEY_DOWN?2:3;
            else {state.error=L4S_NOT_READY;gUpdateDisplay=true;}
        }
        return true;
    }
#endif
    if(L4S_Active()&&L4S_MacrosBusy(&macros)){
        if(pressed&&!held&&key==KEY_MENU)L4S_MacrosConfirm(&macros);
        if(pressed&&!held&&key==KEY_EXIT){L4S_MacrosCancel(&macros);key_release_latch=true;}
        if(!pressed)key_release_latch=false;
        return true;
    }
    if(!L4S_Active() && L4S_StoreBusy(&store))return true;
    if(L4S_Active() && state.store_busy) {
        if(!pressed)key_release_latch=false;
        if(pressed && !held && key==KEY_EXIT){L4S_StoreCancel(&store);menu.open=false;state.menu_open=false;key_release_latch=true;}
        else if(pressed && !held && key==KEY_MENU)L4S_StoreConfirm(&store);
        return true;
    }
    if (L4S_Active() && !key_release_latch) {
        if(pressed) BACKLIGHT_TurnOn();
        if (held && key!=KEY_UP && key!=KEY_DOWN) return true;
        if (menu.open) {
            if (pressed) {
                const bool busy=state.tx_window_open || !can_retune() || GPIO_IsPttPressed() ||
                    (menu.index==L4S_MENU_RX_MODE && state.tx_mode!=L4S_CW_MODE);
                if (L4S_MenuKey(&menu,key,busy)) {
                    if(menu.index==L4S_MENU_RX_MODE) {
                        if(!apply_rx_mode(menu.draft.mode)) menu.error=4;
                    }
                    else if ((menu.arm_next && ((menu.draft.mode!=0 && menu.draft.mode!=3) || !menu.draft.arm_tone))) menu.error=3;
                    else {
                        uint8_t result=state.profile_selected ? L4S_StoreUpsert(&store,state.context_key,state.satellite_name,
                            &menu.draft,store.transaction+1 ? store.transaction+1 : 1) : L4S_NOT_READY;
                        if(result==L4S_ACCEPTED){pending_config=menu.draft;local_save_pending=true;completion_handled=false;state.pair_ready=false;state.store_busy=true;}
                        if (!result) {
                            apply_user_config(&menu.draft);
                            profile=state.settings=menu.draft;
                            state.saved_settings=profile;memcpy(state.saved_key,state.context_key,16);
                            state.saved_settings_valid=true;state.user_modified=true;
                            state.rx_mode=gRxVfo->Modulation;
                            state.tx_mode=gTxVfo->Modulation;
                            state.mode_ready=true;state.arm_next=menu.arm_next;
                            state.pair_ready=false;state.profile_generation++;
                            menu.open=false;
                        } else if(result!=L4S_ACCEPTED)menu.error=result;
                    }
                }
                if (!menu.open) key_release_latch=true;
                state.menu_open=menu.open;gUpdateDisplay=true;
            }
            return true;
        }
        if(key==KEY_SIDE1){if(!state.tx_window_open&&can_retune()){if(pressed){gMonitor=true;APP_StartListening(FUNCTION_MONITOR);}else setup_receive();}return true;}
        if(pressed&&!held&&key>=KEY_1&&key<=KEY_4&&state.tx_mode==L4S_CW_MODE){
            uint8_t text[L4S_MACRO_TEXT];uint8_t n=L4S_MacrosRead(&macros,key-KEY_1,text);
            state.error=n?L4S_LocalCw(&state,text,n,millis()):L4S_NOT_READY;
            if(state.error==L4S_ACCEPTED)state.error=0;
            gUpdateDisplay=true;return true;
        }
        uint8_t shortcut=L4S_ShortcutMenuIndex(key);
        if(pressed&&!held&&shortcut!=255&&state.mode_ready){
            menu=(L4S_MenuState){.draft=state.settings,.open=true,.arm_next=state.arm_next,.step_hz=state.step_hz,
                .correction_step_hz=state.correction_step_hz,.index=shortcut};
            state.menu_open=true;gUpdateDisplay=true;return true;
        }
        if (key==KEY_MENU && pressed) {
            if(!state.mode_ready){gUpdateDisplay=true;return true;}
            menu=(L4S_MenuState){.draft=state.settings,.open=true,.arm_next=state.arm_next,.step_hz=state.step_hz,
                .correction_step_hz=state.correction_step_hz};
            state.menu_open=true;gUpdateDisplay=true;return true;
        }
    }
    uint8_t previous=state.ui_page;
    bool handled=L4S_FilterKey(&state,key,pressed,&key_release_latch);
    if(previous!=state.ui_page)gUpdateDisplay=true;
    return handled;
}

bool L4S_RequestPage(uint8_t page)
{
    if (page > 1 || L4S_Active() || tx_state() || gCW_PlaybackActive || gCW_Recording ||
        L4S_StoreBusy(&store) || L4S_MacrosBusy(&macros)) return false;
    requested_page = page + 1;
    return true;
}

void L4S_ProcessKeys(KEY_Code_t key, bool pressed, bool held)
{
    if (!L4S_LocalKey(key,pressed,held) && !L4S_Active()) GUI_SelectNextDisplay(DISPLAY_MAIN);
}

bool L4S_HandleUart(uint32_t port, const uint8_t *body, size_t size)
{
    uint16_t cmd=size>=2 ? L4S_Read16(body) : 0;
#ifdef ENABLE_L4S_OFFLINE
    if (cmd<L4S_HELLO || cmd>L4S_EPHEMERIS) {
        if(L4S_EphStoreBusy(&eph)||state.offline)return true;
#else
    if (cmd<L4S_HELLO || cmd>L4S_PASS_INFO) {
#endif
        if(L4S_StoreBusy(&store))return true;
        if (L4S_Active()) {
            if(port!=UART_PORT_VCP)return true;
            L4S_Abort(&state,L4S_CANCELLED);
        }
        return false;
    }
    if (port!=UART_PORT_VCP) return true;
    L4S_ControlTick();
    uint8_t reply[L4S_MAX_BODY];
    static uint8_t frame[L4S_MAX_BODY+8];
    size_t n=L4S_Handle(&state,body,size,millis(),reply);
    if (n && !cdc_acm_l4s_reply(frame,L4S_EncodeFrame(reply,n,frame)))state.reply_drops++;
    return true;
}
