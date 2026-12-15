/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int8_t correction, candidate; /* 10 Hz, reception only */
    uint8_t good, misses;
    bool enabled, locked;
} L4S_Afc;

/* Accept a keyed burst only when rising edges have consistent spacing.
 * The sampler rejects late conversions before calling this estimator. */
static inline int tone_hz(const uint16_t samples[96])
{
    unsigned sum=0, lo=4095, hi=0;
    for(unsigned i=0;i<96;i++) {
        unsigned v=samples[i];
        sum+=v;
        if(v<lo) lo=v;
        if(v>hi) hi=v;
    }
    if(hi-lo<40 || lo<8 || hi>4087) return 0;
    unsigned mid=sum/96, band=(hi-lo)/8;
    unsigned first=0,last=0,count=0,shortest=96,longest=0;
    bool armed=false;
    for(unsigned i=0;i<96;i++) {
        if(samples[i]+band<mid) armed=true;
        if(!armed || samples[i]<=mid+band) continue;
        armed=false;
        if(!count) first=i;
        else {
            unsigned period=i-last;
            if(period<shortest) shortest=period;
            if(period>longest) longest=period;
        }
        last=i; count++;
    }
    if(count<4 || longest>shortest+2) return 0;
    return (8000*(count-1)+(last-first)/2)/(last-first);
}

static inline void afc_observe(L4S_Afc *a,bool fm,bool present,int error_hz)
{
    if(!present || (!fm && (error_hz < -180 || error_hz > 180))) {
        a->good=0;
        if(a->misses<8) a->misses++;
        if(a->misses>=(fm?3:8)) { a->locked=false; a->correction=0; }
        return;
    }
    a->misses=0;
    int e=fm?0:error_hz/10;
    if(e>a->candidate+3 || e<a->candidate-3) a->good=0;
    a->candidate=e;
    if(++a->good<3) return;
    a->good=0;
    a->locked=true;
    if(e>=2 && a->correction<15) a->correction+=2;
    if(e<=-2 && a->correction>-15) a->correction-=2;
}
