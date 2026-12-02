/* Pure serializer, shared by native regression and ARM bank. */
#include "app/l4s_reply.h"
static void reply_copy(uint8_t *d,const void *src,unsigned n){
    const uint8_t *s=src;while(n--)*d++=*s++;
}
static void reply16(uint8_t *p,uint16_t x){p[0]=x;p[1]=x>>8;}
static void reply32(uint8_t *p,uint32_t x){reply16(p,x);reply16(p+2,x>>16);}
static void extended_reply(L4S_ExtReply *q)
{
    const L4S_State *s=q->state;
    uint8_t *p=q->out;
    if(q->cmd==L4S_DIAGNOSTICS){
        p[0]=q->dbm?2:1;p[1]=s->stop_reason;p[2]=s->last_rejection;
        if(q->dbm)reply16(p+3,(uint16_t)s->rssi_dbm);else p[3]=s->rssi;
        unsigned offset=q->dbm?5:4;
        const uint32_t counters[]={s->requests,s->rejected,s->aborts,s->usb_losses,s->reply_drops,s->max_gap,s->crc_errors,s->length_errors};
        for(unsigned i=0;i<8;i++)reply32(p+offset+i*4,counters[i]);
        q->size=offset+32;
    }else if(q->cmd==L4S_CW_OPTIONS){
        p[0]=1;p[1]=s->settings.wpm;p[2]=s->settings.pitch;p[3]=s->settings.volume;
        p[4]=s->settings.cw_hang?s->settings.cw_hang:30;
        p[5]=s->settings.cw_hang?s->settings.cw_keyer:1;
        p[6]=s->settings.cw_spacing;p[7]=s->user_modified;q->size=8;
    }else if(q->cmd==L4S_SETTINGS||q->cmd==L4S_PROFILE){
        reply_copy(p,s->saved_settings_valid?&s->saved_settings:&s->settings,8);
        reply16(p+8,s->tx_mode==L4S_FM?q->tone(s->arm_active?s->settings.arm_tone:s->settings.tx_tone):0);
        reply16(p+10,s->rx_mode==L4S_FM?q->tone(s->settings.rx_tone):0);
        reply16(p+12,q->tone(s->settings.arm_tone));
        p[14]=(s->menu_open||s->store_busy?1:0)|(s->arm_next?2:0)|(s->arm_active?4:0)|
            (s->user_modified?8:0)|(s->saved_settings_valid?16:0);
        reply_copy(p+15,s->saved_key,16);q->size=31;
        if(q->cmd==L4S_PROFILE){
            p+=31;p[0]=s->settings.squelch;
            reply32(p+1,s->settings.rx_base_hz);reply32(p+5,s->settings.tx_base_hz);
            reply32(p+9,(uint32_t)s->settings.rx_correction_hz);reply32(p+13,(uint32_t)s->settings.tx_correction_hz);
            reply16(p+17,s->step_hz);reply32(p+19,s->profile_generation);
            p[23]=L4S_SAT_PROFILE_COUNT;q->size+=24;
        }
    }
}
