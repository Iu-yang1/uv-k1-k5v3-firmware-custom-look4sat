/* Shared dispatch: production independent code banks and host simulation. */
#include "l4s_eph_runtime.h"
#if !defined(EPH_BANK_SAMPLE)
static uint32_t eph_u32(const uint8_t *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
/* Session-only controls. This function shares the storage bank, but performs
 * no NOR writes; the sample bank applies the next Doppler-corrected pair. */
static void eph_tune(L4S_EphCall *q)
{
    L4S_State *s=q->state;
    const int action=q->direction;
    q->result=L4S_BUSY;
    if(!L4S_Tracking(s)||s->tx_window_open||s->owner||s->menu_open||
       s->store_busy||s->ops->tx_state()||!s->ops->can_retune()){
        s->scan_flags&=~L4S_SCAN_RUNNING;return;
    }
    uint64_t utc;
    if(s->local_tracking&&(!q->cache->initialized||!q->cache->store.active||
       !L4S_EphClockRead(&q->cache->clock,q->now,&utc)||utc>q->cache->store.bank.valid_until_ms)){
        s->scan_flags&=~L4S_SCAN_RUNNING;q->result=L4S_NOT_READY;return;
    }
    q->result=L4S_APPLIED;
    if(action!=EPH_DIAL_TICK && action!=EPH_DIAL_SCAN)s->scan_flags&=~L4S_SCAN_RUNNING;
    if(action==EPH_DIAL_MODE){s->dial_mode=(s->dial_mode+1)&3;return;}
    if(action==EPH_DIAL_STEP){
        static const uint16_t steps[]={10,50,100,250,500,1000,2500,5000,10000};
        unsigned i=0;while(i<9&&steps[i]!=(s->dial_step_hz?s->dial_step_hz:s->step_hz))i++;
        s->dial_step_hz=steps[i<9?(i+1)%9:0];return;
    }
    if(!s->local_tracking&&action>=EPH_DIAL_LOW&&action<=EPH_DIAL_TICK){q->result=L4S_UNSUPPORTED;return;}
    const uint16_t step=s->dial_step_hz?s->dial_step_hz:s->step_hz;
    if(action==EPH_DIAL_LOW){s->scan_low_hz=s->rx_dial_hz;s->scan_flags|=L4S_SCAN_LOW;return;}
    if(action==EPH_DIAL_HIGH){s->scan_high_hz=s->rx_dial_hz;s->scan_flags|=L4S_SCAN_HIGH;return;}
    if(action==EPH_DIAL_SCAN){
        if(s->scan_flags&L4S_SCAN_RUNNING){s->scan_flags&=~L4S_SCAN_RUNNING;return;}
        if((s->scan_flags&3)!=3||s->scan_low_hz>=s->scan_high_hz||s->dial_mode==3){
            q->result=L4S_NOT_READY;return;
        }
        s->scan_flags|=L4S_SCAN_RUNNING;return;
    }
    int32_t d;
    if(action==EPH_DIAL_TICK){
        if(!(s->scan_flags&L4S_SCAN_RUNNING))return;
        if(s->tracking_view!=2||s->pass_phase==3){s->scan_flags&=~L4S_SCAN_RUNNING;return;}
        if(s->pass_phase!=2||!s->context_valid||s->elevation_tenths<0)return;
        int32_t next=s->rx_dial_hz+step;
        if(next<s->scan_low_hz||next>s->scan_high_hz)next=s->scan_low_hz;
        d=next-s->rx_dial_hz;
    }else if(action==1||action==-1)d=(int32_t)step*action;
    else if(action==EPH_DIAL_DIRECT){
        /* Eight or nine digits in 10 Hz units; the last five are decimals.
         * Limit before multiplication and reject non-existent TX reference. */
        if((s->entry_len<7||s->entry_len>9)||s->entry_value<1800000u||s->entry_value>130000000u||
            (s->dial_mode==3&&!s->settings.tx_base_hz)){q->result=L4S_RANGE;return;}
        uint32_t base=s->dial_mode==3?s->settings.tx_base_hz:s->settings.rx_base_hz;
        int32_t dial=s->dial_mode==3?s->tx_dial_hz:s->rx_dial_hz;
        d=(int32_t)(s->entry_value*10u)-(int32_t)base-dial;
    }else{q->result=L4S_UNSUPPORTED;return;}
    if(!s->settings.rx_base_hz||(s->dial_mode==3&&!s->settings.tx_base_hz)){q->result=L4S_NOT_READY;return;}
    int64_t r=s->rx_dial_hz,t=s->tx_dial_hz;
    if(s->dial_mode!=3)r+=d;
    if(s->settings.tx_base_hz){
        if(s->dial_mode==1)t-=d;
        else if(s->dial_mode>=2)t+=d;
    }
    int64_t rx=(int64_t)s->settings.rx_base_hz+r,tx=(int64_t)s->settings.tx_base_hz+t;
    if(rx<18000000||rx>1300000000||(s->settings.tx_base_hz&&(tx<18000000||tx>1300000000))){
        s->scan_flags&=~L4S_SCAN_RUNNING;q->result=L4S_RANGE;return;
    }
    L4S_Pair candidate={.rx_hz=(uint32_t)rx,.tx_hz=(uint32_t)tx,.tx_enabled=s->settings.tx_base_hz!=0};
    if(!s->ops->validate_pair(&candidate)){s->scan_flags&=~L4S_SCAN_RUNNING;q->result=L4S_RANGE;return;}
    if(s->local_tracking){s->rx_dial_hz=r;s->tx_dial_hz=t;}
    else{
        /* The existing Android profile-generation exchange owns online
         * Doppler. Publish a new reference, never modify a received PAIR. */
        s->settings.rx_base_hz=candidate.rx_hz;s->settings.tx_base_hz=s->settings.tx_base_hz?candidate.tx_hz:0;
        s->rx_dial_hz=s->tx_dial_hz=0;s->user_modified=true;s->profile_generation++;
    }
    s->pair_ready=false;
}
static void eph_storage(L4S_EphCall *q) {
    if(q->action==EPH_TUNE){eph_tune(q);return;}
    L4S_EphCache *c=q->cache;
    L4S_EphStore *s=&c->store;
    if(!c->initialized) {
        L4S_EphStoreInit(s,q->ops);c->initialized=true;c->index=UINT16_MAX;
    }
    q->result=L4S_APPLIED;
    if(q->action==EPH_TICK){L4S_EphStoreTick(s,q->now);return;}
    const uint8_t *p=q->data;size_t n=q->length;
    if(!n){q->result=L4S_BAD_LENGTH;return;}
    switch(p[0]){
    case 0: if(n!=1)q->result=L4S_BAD_LENGTH;return;
    case 2:
        if(n!=13){q->result=L4S_BAD_LENGTH;return;}
        if(q->allow_begin && L4S_EphStoreBegin(s,eph_u32(p+1),eph_u32(p+5),eph_u32(p+9))){
            c->index=UINT16_MAX;q->result=L4S_ACCEPTED;return;
        }break;
    case 3:
        if(n<=9||n>73){q->result=L4S_BAD_LENGTH;return;}
        if(L4S_EphStorePut(s,eph_u32(p+1),eph_u32(p+5),p+9,n-9,q->now)){q->result=L4S_ACCEPTED;return;}break;
    case 4:
        if(n!=5){q->result=L4S_BAD_LENGTH;return;}
        if(L4S_EphStoreFinish(s,eph_u32(p+1))){q->result=L4S_ACCEPTED;return;}break;
    case 5:
        if(n!=5){q->result=L4S_BAD_LENGTH;return;}
        if(eph_u32(p+1)==s->transaction){L4S_EphStoreCancel(s);return;}break;
    default:q->result=L4S_UNSUPPORTED;return;
    }
    q->result=L4S_BUSY;
}
#endif
#if !defined(EPH_BANK_STORAGE)
static uint32_t eph_seconds(uint64_t delta) {
    return (uint32_t)(delta>UINT32_MAX?UINT32_MAX:delta)/1000u;
}
static void eph_tracking(L4S_EphCall *q) {
    L4S_EphCache *c=q->cache;L4S_State *s=q->state;
    uint64_t utc;
    q->result=L4S_NOT_READY;
    if(!c->initialized||!c->store.active||!L4S_EphClockRead(&c->clock,q->now,&utc)||
       utc>c->store.bank.valid_until_ms)return;
    if(q->action==EPH_SELECT){
        if(!L4S_EphSelectPass(L4S_EphStoreRead,&c->store,&c->store.bank,utc,&c->index,q->direction,&c->pass))return;
        s->pass_seconds=utc<c->pass.start_ms?eph_seconds(c->pass.start_ms-utc)+1u:0;
        q->result=L4S_APPLIED;return;
    }
    const L4S_EphPass *p=&c->pass;
    q->result=L4S_APPLIED;
    if(utc<p->start_ms){
        s->context_valid=false;s->pair_ready=false;s->pass_phase=1;
        s->pass_seconds=eph_seconds(p->start_ms-utc)+1u;return;
    }
    if(utc>=p->start_ms+p->duration_ms){
        s->context_valid=false;s->pair_ready=false;s->pass_phase=3;s->pass_seconds=0;return;
    }
    L4S_EphPoint point;
    if(!L4S_EphAtTime(L4S_EphStoreRead,&c->store,p,utc,&point)){q->result=L4S_NOT_READY;return;}
    s->context_valid=true;s->pass_phase=2;
    s->azimuth_tenths=point.azimuth_tenths;s->elevation_tenths=point.elevation_tenths;
    s->pass_seconds=eph_seconds(p->start_ms+p->duration_ms-utc);
    if(point.elevation_tenths<0){s->pair_ready=false;return;}
    if(s->tx_window_open||s->owner||s->store_busy||s->menu_open||!s->mode_ready||
       s->ops->tx_state()||!s->ops->can_retune())return;
    uint32_t rx=s->settings.rx_base_hz,tx=s->settings.tx_base_hz;
    int32_t dr=point.rx_offset_hz,dt=point.tx_offset_hz;
    if(p->encoding==L4S_EPH_OFFSETS && (rx!=p->rx_base_hz||tx!=p->tx_base_hz)){q->result=L4S_STALE;return;}
    rx=(uint32_t)((int64_t)rx+s->rx_dial_hz);
    if(tx)tx=(uint32_t)((int64_t)tx+s->tx_dial_hz);
    if(p->encoding==L4S_EPH_VELOCITY){
        L4S_EphDoppler(rx,point.velocity_half_mps,false,&dr);
        L4S_EphDoppler(tx,point.velocity_half_mps,true,&dt);
    }
    const uint16_t step=s->dial_step_hz&&s->dial_step_hz<s->step_hz?s->dial_step_hz:s->step_hz;
    L4S_Pair pair={.revision=s->applied.revision+1,.tx_enabled=tx!=0};
    if(!L4S_EphTarget(rx,dr,s->settings.rx_correction_hz,step,&pair.rx_hz)||
       (tx&&!L4S_EphTarget(tx,dt,s->settings.tx_correction_hz,step,&pair.tx_hz))||
       !s->ops->validate_pair(&pair)){q->result=L4S_RANGE;return;}
    if(!s->pair_ready||pair.rx_hz!=s->applied.rx_hz||pair.tx_hz!=s->applied.tx_hz||
       pair.tx_enabled!=s->applied.tx_enabled){
        if(!s->ops->apply_pair(&pair)){q->result=L4S_TX_REJECTED;return;}
        s->applied=pair;
    }
    s->pair_ready=true;s->error=0;
}
#endif
