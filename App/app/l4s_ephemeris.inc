/* Shared firmware-bank and host implementation. All SPI operations use resident callbacks. */
#include "l4s_ephemeris.h"

static uint16_t eph_u16(const uint8_t *p){return p[0]|(uint16_t)p[1]<<8;}
static uint32_t eph_u32(const uint8_t *p){return eph_u16(p)|(uint32_t)eph_u16(p+2)<<16;}
static void eph_copy(void *dst,const void *src,unsigned n){
    uint8_t *d=dst;const uint8_t *s=src;while(n--)*d++=*s++;
}
static bool eph_frequency(uint32_t hz){return hz>=18000000u && hz<=1300000000u;}
static bool eph_header(const L4S_EphHeader *h)
{
    if(h->magic!=L4S_EPH_MAGIC || h->start_utc<1577836800u ||
       h->start_utc>UINT32_MAX-86400u || h->count<2 || h->count>L4S_EPH_MAX_POINTS ||
       h->step_ms<1000u || h->step_ms>30000u ||
       (uint32_t)(h->count-1)*h->step_ms>14400000u ||
       !eph_frequency(h->rx_base) || (h->tx_base && !eph_frequency(h->tx_base)) ||
       h->rx_corr < -100000 || h->rx_corr>100000 || h->tx_corr < -100000 || h->tx_corr>100000 ||
       h->step_hz<10 || h->step_hz>10000 || h->step_hz%10 ||
       h->rx_mode>L4S_CW_MODE || (h->tx_mode!=L4S_FM && h->tx_mode!=L4S_CW_MODE) ||
       h->narrow>2 || h->tx_tone>50 || h->rx_tone>50 || h->reserved || h->los_offset_ms>(uint32_t)(h->count-1)*h->step_ms)return false;
    for(unsigned i=0;i<16;i++)if(h->name[i] && (h->name[i]<' ' || h->name[i]>'~'))return false;
    return true;
}
static uint16_t eph_header_crc(const L4S_EphOps *o,L4S_EphHeader *h)
{
    uint16_t old=h->header_crc;h->header_crc=0;
    uint16_t crc=o->crc(0,(const uint8_t *)h,sizeof(*h));h->header_crc=old;return crc;
}
static bool eph_payload(const L4S_EphOps *o,uint32_t addr,const L4S_EphHeader *h)
{
    L4S_EphPoint points[8];
    unsigned left=h->count;
    uint16_t crc=0;
    addr+=sizeof(*h);
    while(left){
        unsigned n=left>8?8:left;
        o->read(addr,points,n*sizeof(*points));
        crc=o->crc(crc,(const uint8_t *)points,n*sizeof(*points));
        for(unsigned i=0;i<n;i++)
            if(points[i].az>=3600 || points[i].el < -900 || points[i].el>900 ||
               points[i].rate < -12000 || points[i].rate>12000)return false;
        addr+=n*sizeof(*points);left-=n;
    }
    return crc==h->data_crc;
}
static bool eph_read_header(const L4S_EphOps *o,uint32_t addr,L4S_EphHeader *h)
{
    o->read(addr,h,sizeof(*h));
    return eph_header(h) && h->generation && eph_header_crc(o,h)==h->header_crc &&
           eph_payload(o,addr,h);
}
static uint32_t eph_active(const L4S_EphOps *o,L4S_EphHeader *h)
{
    L4S_EphHeader b;
    bool aok=eph_read_header(o,L4S_EPH_A,h),bok=eph_read_header(o,L4S_EPH_B,&b);
    if(bok && (!aok || (int32_t)(b.generation-h->generation)>0)){
        eph_copy(h,&b,sizeof(b));return L4S_EPH_B;
    }
    return aok?L4S_EPH_A:0;
}
static bool eph_clock(const L4S_EphCache *c,uint32_t now,uint32_t *sec,uint16_t *ms)
{
    const uint32_t elapsed=now-c->sync_tick;
    if(!c->clock_valid || elapsed>=L4S_EPH_CLOCK_MAX)return false;
    const uint32_t total=elapsed+c->sync_ms;
    *sec=c->sync_utc+total/1000u;*ms=total%1000u;
    return true;
}
static int32_t eph_offset(const L4S_EphHeader *h,uint32_t sec,uint16_t ms)
{
    const int32_t delta=(int32_t)(sec-h->start_utc);
    if(delta>86400)return INT32_MAX;
    if(delta < -86400)return INT32_MIN;
    return delta*1000+ms;
}
static int32_t eph_lerp(int32_t a,int32_t b,uint32_t frac,uint32_t step)
{
    return a+(b-a)*(int32_t)frac/(int32_t)step;
}
static uint32_t eph_target(uint32_t hz,int32_t rate,uint16_t step,int32_t correction)
{
    /* f * v / c, using scaled frequency: at 1.3 GHz and 12 km/s the
     * signed product stays below INT32_MAX. Approximation < 1 Hz from c
     * rounding plus <0.4 Hz from frequency scaling; rate quantization separate. */
    int32_t product=(int32_t)(hz/10000u)*rate;
    int32_t shifted=(int32_t)hz+product/29979;
    shifted=(shifted+step/2)/step*step+correction;
    return (uint32_t)((shifted+5)/10*10);
}
static uint32_t eph_duration(const L4S_EphHeader *h)
{
    return h->los_offset_ms?h->los_offset_ms:(uint32_t)(h->count-1)*h->step_ms;
}
static uint8_t eph_sample(L4S_EphCall *q)
{
    L4S_EphCache *c=q->cache;L4S_State *s=q->state;
    uint32_t sec;uint16_t ms;
    if(!eph_clock(c,q->now,&sec,&ms))return L4S_NOT_READY;
    int32_t offset=eph_offset(&c->header,sec,ms);
    uint32_t duration=eph_duration(&c->header);
    if(offset<0){
        s->context_valid=false;s->pair_ready=false;s->pass_phase=1;
        s->pass_seconds=offset==INT32_MIN?86400u:((uint32_t)(-offset)+999)/1000;
        return L4S_APPLIED;
    }
    if((uint32_t)offset>=duration){
        s->context_valid=false;s->pair_ready=false;s->pass_phase=3;s->pass_seconds=0;
        return L4S_APPLIED;
    }
    unsigned index=(uint32_t)offset/c->header.step_ms,frac=(uint32_t)offset%c->header.step_ms;
    L4S_EphPoint p[2];
    q->ops->read(c->address+sizeof(c->header)+index*sizeof(*p),p,sizeof(p));
    int az=p[1].az;
    int diff=az-p[0].az;
    if(diff>1800)az-=3600;else if(diff < -1800)az+=3600;
    s->azimuth_tenths=(eph_lerp(p[0].az,az,frac,c->header.step_ms)+3600)%3600;
    s->elevation_tenths=eph_lerp(p[0].el,p[1].el,frac,c->header.step_ms);
    s->context_valid=true;s->pass_phase=2;s->pass_seconds=(duration-(uint32_t)offset+999)/1000;
    if(s->elevation_tenths<0){s->pair_ready=false;return L4S_APPLIED;}
    /* HOLD applies throughout voice/CW, including inter-element gaps. */
    if(s->tx_window_open || s->owner || s->store_busy || s->menu_open || !s->mode_ready ||
       s->ops->tx_state() || !s->ops->can_retune())return L4S_APPLIED;
    int32_t rate=eph_lerp(p[0].rate,p[1].rate,frac,c->header.step_ms);
    uint16_t step=s->step_hz;
    if(step<10 || step>10000 || step%10 || !eph_frequency(s->settings.rx_base_hz) ||
       (s->settings.tx_base_hz && !eph_frequency(s->settings.tx_base_hz)))return L4S_RANGE;
    L4S_Pair pair={
        eph_target(s->settings.rx_base_hz,-rate,step,s->settings.rx_correction_hz),
        s->settings.tx_base_hz?eph_target(s->settings.tx_base_hz,rate,step,s->settings.tx_correction_hz):0,
        s->applied.revision+1,s->settings.tx_base_hz!=0
    };
    if(!s->ops->validate_pair(&pair))return L4S_RANGE;
    if(!s->pair_ready || pair.rx_hz!=s->applied.rx_hz || pair.tx_hz!=s->applied.tx_hz ||
       pair.tx_enabled!=s->applied.tx_enabled){
        if(!s->ops->apply_pair(&pair))return L4S_TX_REJECTED;
        s->applied.rx_hz=pair.rx_hz;s->applied.tx_hz=pair.tx_hz;
        s->applied.tx_enabled=pair.tx_enabled;s->applied.revision=pair.revision;
    }
    s->pair_ready=true;s->error=0;
    return L4S_APPLIED;
}
static uint8_t eph_command(L4S_EphCall *q)
{
    L4S_EphCache *c=q->cache;const L4S_EphOps *o=q->ops;
    const uint8_t *p=q->data;size_t n=q->length;
    if(!n)return L4S_BAD_LENGTH;
    switch(p[0]){
    case 0: /* CLOCK: phone UTC seconds + milliseconds, RAM anchor only */
        if(n!=7)return L4S_BAD_LENGTH;
        if(eph_u32(p+1)<1577836800u || eph_u32(p+1)>UINT32_MAX-86400u || eph_u16(p+5)>=1000)return L4S_RANGE;
        c->sync_utc=eph_u32(p+1);c->sync_ms=eph_u16(p+5);c->sync_tick=q->now;c->clock_valid=true;
        return L4S_APPLIED;
    case 1:{ /* BEGIN, header with generation/header_crc = 0 */
        if(n!=1+sizeof(c->header))return L4S_BAD_LENGTH;
        if(!q->allow_begin || c->uploading || c->committing)return L4S_BUSY;
        L4S_EphHeader h;
        eph_copy(&h,p+1,sizeof(h));
        if(!eph_header(&h) || h.generation || h.header_crc)return L4S_RANGE;
        uint32_t active=eph_active(o,&c->header);
        h.generation=active?c->header.generation+1:1;
        if(!h.generation)h.generation=1;
        c->address=active==L4S_EPH_A?L4S_EPH_B:L4S_EPH_A;
        if(!o->erase(c->address))return L4S_BUSY;
        eph_copy(&c->header,&h,sizeof(h));c->next=0;c->uploading=true;
        return L4S_ACCEPTED;
    }
    case 2:{ /* DATA: contiguous payload offset u16, bytes, no page crossing */
        if(n<4 || n>108)return L4S_BAD_LENGTH;
        if(!c->uploading || c->committing)return L4S_NOT_READY;
        unsigned offset=eph_u16(p+1),size=n-3,limit=c->header.count*sizeof(L4S_EphPoint);
        if(offset!=c->next)return L4S_STALE;
        if(offset>limit || size>limit-offset || (offset+sizeof(c->header))%256+size>256)return L4S_RANGE;
        if(!o->program(c->address+sizeof(c->header)+offset,p+3,size))return L4S_BUSY;
        c->next+=size;return L4S_ACCEPTED;
    }
    case 3: /* COMMIT, read back full payload and publish header last */
        if(n!=1)return L4S_BAD_LENGTH;
        if(!c->uploading || c->committing || c->next!=c->header.count*sizeof(L4S_EphPoint))return L4S_NOT_READY;
        if(!eph_payload(o,c->address,&c->header)){c->uploading=false;return L4S_RANGE;}
        c->header.header_crc=eph_header_crc(o,&c->header);
        if(!o->program(c->address,&c->header,sizeof(c->header)))return L4S_BUSY;
        c->uploading=false;c->committing=true;
        return L4S_ACCEPTED;
    case 4: /* STATUS: after WIP is clear, verify committed header */
        if(n!=1)return L4S_BAD_LENGTH;
        if(c->committing){
            c->committing=false;
            return eph_read_header(o,c->address,&c->header)?L4S_APPLIED:L4S_RANGE;
        }
        return L4S_APPLIED;
    case 5: /* CANCEL uncommitted upload; no change to prior active sector */
        if(n!=1)return L4S_BAD_LENGTH;
        c->uploading=false;return L4S_APPLIED;
    default:return L4S_UNSUPPORTED;
    }
}
static void eph_dispatch(L4S_EphCall *q)
{
    if(q->action==EPH_COMMAND){q->result=eph_command(q);return;}
    if(q->action==EPH_SAMPLE){q->result=eph_sample(q);return;}
    uint32_t sec;uint16_t ms;
    L4S_EphCache *c=q->cache;
    c->address=eph_active(q->ops,&c->header);
    if(!c->address || !eph_clock(c,q->now,&sec,&ms) ||
       eph_offset(&c->header,sec,ms)>=(int32_t)eph_duration(&c->header))
        q->result=L4S_NOT_READY;
    else q->result=L4S_APPLIED;
}
