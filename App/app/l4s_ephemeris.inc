/* Shared dispatch: production independent code banks and host simulation. */
#include "l4s_eph_runtime.h"
#if !defined(EPH_BANK_SAMPLE)
static uint32_t eph_u32(const uint8_t *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void eph_storage(L4S_EphCall *q) {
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
    if(q->action==EPH_TUNE){
        if(!s->local_tracking||s->tx_window_open||s->owner||s->menu_open||
           s->store_busy||s->ops->tx_state()||!s->ops->can_retune()){
            q->result=L4S_BUSY;return;
        }
        if(!q->direction){s->dial_mode=(s->dial_mode+1)%3;return;}
        int32_t d=(int32_t)s->step_hz*q->direction;
        int64_t r=(int64_t)s->rx_dial_hz+d,t=s->tx_dial_hz;
        if(s->dial_mode&&s->settings.tx_base_hz)t+=s->dial_mode==1?-d:d;
        int64_t rx=(int64_t)s->settings.rx_base_hz+r,tx=(int64_t)s->settings.tx_base_hz+t;
        if(rx<18000000||rx>1300000000||(s->settings.tx_base_hz&&(tx<18000000||tx>1300000000))){
            q->result=L4S_RANGE;return;
        }
        L4S_Pair candidate={.rx_hz=(uint32_t)rx,.tx_hz=(uint32_t)tx,.tx_enabled=s->settings.tx_base_hz!=0};
        if(!s->ops->validate_pair(&candidate)){q->result=L4S_RANGE;return;}
        s->rx_dial_hz=(int32_t)r;s->tx_dial_hz=(int32_t)t;s->pair_ready=false;
        return;
    }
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
    L4S_Pair pair={.revision=s->applied.revision+1,.tx_enabled=tx!=0};
    if(!L4S_EphTarget(rx,dr,s->settings.rx_correction_hz,s->step_hz,&pair.rx_hz)||
       (tx&&!L4S_EphTarget(tx,dt,s->settings.tx_correction_hz,s->step_hz,&pair.tx_hz))||
       !s->ops->validate_pair(&pair)){q->result=L4S_RANGE;return;}
    if(!s->pair_ready||pair.rx_hz!=s->applied.rx_hz||pair.tx_hz!=s->applied.tx_hz||
       pair.tx_enabled!=s->applied.tx_enabled){
        if(!s->ops->apply_pair(&pair)){q->result=L4S_TX_REJECTED;return;}
        s->applied=pair;
    }
    s->pair_ready=true;s->error=0;
}
#endif
