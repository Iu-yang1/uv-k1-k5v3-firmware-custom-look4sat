/* Copyright 2026 Iu-yang1. SPDX-License-Identifier: Apache-2.0 */
#include "app_banked.h"
#include <string.h>
static uint16_t le16(const uint8_t *p) { return p[0] | (uint16_t)p[1]<<8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t)le16(p+2)<<16; }
bool APP_BankDescriptor(const AppBankPackage *p,uint8_t index,AppBankDescriptor *d)
{
    uint8_t b[APP_BANK_DIR_SIZE];
    if(index>=p->count || !p->read(p->ctx,APP_BANK_HEADER_SIZE+index*APP_BANK_DIR_SIZE,b,sizeof(b)))
        return false;
    d->offset=le16(b);d->packed=le16(b+2);d->raw=le16(b+4);
    d->entry=le16(b+6);d->crc=le32(b+8);
    return d->packed!=0 && d->packed<=d->raw && d->raw>=2 &&
        d->raw<=p->execution_max && d->entry<=d->raw-2 && !(d->entry&1u) &&
        d->offset>=APP_BANK_HEADER_SIZE+p->count*APP_BANK_DIR_SIZE &&
        d->offset<=p->size && d->packed<=p->size-d->offset;
}
bool APP_BankOpen(AppBankPackage *p,AppBankRead read,void *ctx,
                  uint16_t size,uint16_t execution_max)
{
    uint8_t h[APP_BANK_HEADER_SIZE];
    if(size<sizeof(h) || !read(ctx,0,h,sizeof(h)) || le32(h)!=APP_BANK_MAGIC ||
       !h[4] || h[4]>APP_BANK_COUNT_MAX || h[5] || h[6] || h[7])
        return false;
    *p=(AppBankPackage){read,ctx,size,execution_max,h[4]};
    unsigned offset=sizeof(h)+p->count*APP_BANK_DIR_SIZE;
    for(uint8_t i=0;i<p->count;i++){
        AppBankDescriptor d;
        if(!APP_BankDescriptor(p,i,&d) || d.offset!=offset)return false;
        offset+=d.packed;
    }
    return offset==size;
}
typedef struct {
    const AppBankPackage *p;
    uint16_t offset,end;
    uint8_t cursor,valid;
    uint8_t buf[64];
} Stream;
static int byte(Stream *s)
{
    if(s->cursor==s->valid){
        unsigned left=s->end-s->offset;
        if(!left)return -1;
        s->valid=left>sizeof(s->buf)?sizeof(s->buf):left;
        if(!s->p->read(s->p->ctx,s->offset,s->buf,s->valid))return -1;
        s->offset+=s->valid;s->cursor=0;
    }
    return s->buf[s->cursor++];
}
static bool length(Stream *s,unsigned *n,unsigned limit)
{
    if(*n>limit)return false;
    if(*n!=15)return true;
    int b;
    do {
        b=byte(s);
        if(b<0 || (unsigned)b>limit-*n)return false;
        *n+=(unsigned)b;
    }while(b==255);
    return true;
}
static bool lz4_decode(const AppBankPackage *p,const AppBankDescriptor *d,uint8_t *dst)
{
    Stream s={.p=p,.offset=d->offset,.end=(uint16_t)(d->offset+d->packed)};
    unsigned pos=0;
    while(pos<d->raw){
        int token=byte(&s);
        if(token<0)return false;
        unsigned n=(unsigned)token>>4;
        if(!length(&s,&n,d->raw-pos))return false;
        while(n--){
            int b=byte(&s);
            if(b<0)return false;
            dst[pos++]=(uint8_t)b;
        }
        if(s.offset==s.end && s.cursor==s.valid)return pos==d->raw;
        if(d->raw-pos<4u)return false;
        int lo=byte(&s),hi=byte(&s);
        if(lo<0 || hi<0)return false;
        unsigned distance=(unsigned)lo|((unsigned)hi<<8);
        if(!distance || distance>pos)return false;
        n=(unsigned)token&15u;
        if(!length(&s,&n,d->raw-pos-4u))return false;
        n+=4;
        while(n--){dst[pos]=dst[pos-distance];++pos;}
    }
    return s.offset==s.end && s.cursor==s.valid;
}
bool APP_BankUnpack(const AppBankPackage *p,const AppBankDescriptor *d,uint8_t *dst)
{
    if(!d->packed || d->packed>d->raw || d->raw<2 || d->raw>p->execution_max ||
       d->offset>p->size || d->packed>p->size-d->offset)return false;
    if(d->packed==d->raw)return p->read(p->ctx,d->offset,dst,d->raw);
    return lz4_decode(p,d,dst);
}
bool APP_BankLoad(const AppBankPackage *p,uint8_t index,uint8_t *dst,AppBankDescriptor *d)
{
    if(!APP_BankDescriptor(p,index,d))return false;
    memset(dst,0,p->execution_max);
    return APP_BankUnpack(p,d,dst);
}
