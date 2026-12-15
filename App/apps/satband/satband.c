/* SPDX-License-Identifier: Apache-2.0 */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "../app_api.h"

enum { SCAN, POINT, AUTO, N=64 };
typedef struct {
    uint32_t center, low, high, lost_at;
    uint16_t step, control;
    int gate;
    unsigned mode, bin, peak, row;
    int16_t db[N];
    bool parked, losing, frozen;
} Scope;

static bool release_peak(Scope *s, bool present, uint32_t now)
{
    if (present || s->mode != AUTO) s->losing=false;
    else if (!s->losing) { s->losing=true; s->lost_at=now; }
    return s->losing && now-s->lost_at>=30;
}

static void tune(const app_api_t *a, Scope *s, unsigned bin, bool audio)
{
    uint32_t f=s->center+((int)bin-32)*s->step;
    a->bk_write(0x38,(uint16_t)f);
    a->bk_write(0x39,f>>16);
    a->bk_write(0x30,0);
    a->bk_write(0x30,audio?s->control|512u:s->control&~512u);
    a->delay_ms(audio?6:2);
}

static void park(const app_api_t *a, Scope *s, bool on)
{
    a->set_af(APP_AF_MUTE);
    a->audio_path(false);
    a->set_agc(on);
    s->parked=on;
    s->losing=false;
    s->bin=0;
    if (on) {
        tune(a,s,s->peak,true);
        a->audio_path(true);
        a->delay_ms(6);
        a->set_af(APP_AF_FM);
    }
}

static void reset_view(const app_api_t *a, Scope *s)
{
    uint32_t margin=s->mode==POINT?0:32u*s->step;
    if (s->center<s->low+margin) s->center=s->low+margin;
    if (s->center>s->high-margin) s->center=s->high-margin;
    s->peak=32;
    for(unsigned i=0;i<N;i++) s->db[i]=-160;
    a->display_clear();
    park(a,s,s->mode==POINT);
}

static char *number(char *out,int v)
{
    if(v<0) { *out++='-'; v=-v; }
    if(v>=10) out=number(out,v/10);
    *out++='0'+v%10;
    return out;
}

static void render(const app_api_t *a, Scope *s)
{
    char text[24];
    a->status_clear();
    a->print_tiny(s->frozen?"HOLD":s->mode==POINT?"POINT":s->mode==AUTO?"AUTO 30ms":"SCAN",0,0,true,false);
    *number(text,s->gate)=0;
    a->print_tiny(text,61,0,true,false);
    *number(text,s->db[s->peak])=0;
    a->print_tiny(text,94,0,true,false);
    a->blit_status();
    for (unsigned x=0;x<128;x++) {
        int level=s->db[x/2]-s->gate+8;
        unsigned h=level<=0?0:level>=48?24:(unsigned)level/2;
        uint32_t mask=0xffffffu<<(24-h);
        if(x==64) mask|=0x555555;
        if(x==2*s->peak) mask|=7;
        for(unsigned p=0;p<3;p++) a->fb[p][x]=mask>>(8*p);
        unsigned carry=level>8+(int)((x*11+s->row*7)&31);
        for(unsigned p=3;p<6;p++) {
            unsigned col=(a->fb[p][x]<<1)|carry;
            a->fb[p][x]=col;
            carry=col>>8;
        }
        a->fb[6][x]=0;
    }
    s->row++;
    uint32_t f=s->center+((int)s->peak-32)*s->step;
    char *end=number(text,f/100000);
    *end++='.';
    number(end,100000+f%100000);
    for(unsigned i=0;i<5;i++) end[i]=end[i+1];
    end[5]=0;
    a->print_normal(text,0,0,6);
    a->print_tiny(s->parked?"FM":s->step==1250?"800k":s->step==625?"400k":"160k",84,49,false,false);
    a->blit_full();
}

__attribute__((section(".text.entry"),used))
void app_main(const app_api_t *a)
{
    Scope s;
    s.center=a->rx_freq();
    s.low=s.center<28000000?1800000:s.center<63000000?28000000:84000000;
    s.high=s.center<28000000?27999999:s.center<63000000?62999999:130000000;
    if(s.center<s.low || s.center>s.high) return;
    s.control=a->bk_read(0x30);
    s.mode=SCAN; s.step=625; s.gate=-105; s.row=0; s.frozen=false;
    unsigned prev=a->get_key();
    a->backlight_on();
    reset_view(a,&s);
    for(;;) {
        unsigned k=a->get_key();
        if(k!=prev && k!=APP_KEY_INVALID) {
            if(k==APP_KEY_EXIT) break;
            if(k==APP_KEY_MENU) {
                s.frozen=!s.frozen;
                if(s.frozen) { park(a,&s,false); a->status_clear(); a->print_tiny("HOLD",0,0,true,false); a->blit_status(); }
                else reset_view(a,&s);
            } else if(!s.frozen) {
                if(k==APP_KEY_0) s.mode=(s.mode+1)%3;
                else if(k==APP_KEY_STAR) s.step=s.step==625?1250:s.step==1250?250:625;
                else if(k==APP_KEY_UP || k==APP_KEY_DOWN) s.center+=a->nav_dir(k)*s.step;
                else if(k==APP_KEY_2 && s.gate<-45) s.gate+=5;
                else if(k==APP_KEY_8 && s.gate>-135) s.gate-=5;
                else if(k==APP_KEY_5) s.center=a->rx_freq();
                else continue;
                reset_view(a,&s);
            }
        }
        prev=k;
        a->backlight_update();
        if(s.frozen) { a->delay_ms(10); continue; }
        if(s.parked) {
            int db=a->rssi_dbm();
            s.db[s.peak]=db;
            if(release_peak(&s,db>s.gate-4 && (a->bk_read(0x63)&255)<200,a->ticks_ms())) park(a,&s,false);
            else { render(a,&s); a->delay_ms(4); }
        } else {
            tune(a,&s,s.bin,false);
            s.db[s.bin]=a->rssi_dbm();
            if(!s.bin || s.db[s.bin]>s.db[s.peak]) s.peak=s.bin;
            if(++s.bin==N) {
                s.bin=0;
                render(a,&s);
                if(s.mode==AUTO && s.db[s.peak]>=s.gate) {
                    for(unsigned i=0;i<N;i++) if(i!=s.peak) s.db[i]=-160;
                    park(a,&s,true);
                }
            }
        }
    }
    park(a,&s,false);
    a->set_agc(true);
    a->bk_write(0x30,s.control);
}
