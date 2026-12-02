/* Cold transaction steps use independent code banks, not the radio loop's
 * resident instruction budget. Raw NOR callbacks never use the code workspace. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "l4s_protocol.h"
#include "l4s_transaction_bank.h"
void *memcpy(void *d,const void *s,size_t n){uint8_t *p=d;const uint8_t *q=s;while(n--)*p++=*q++;return d;}
void *memset(void *d,int c,size_t n){uint8_t *p=d;while(n--)*p++=(uint8_t)c;return d;}
int memcmp(const void *a,const void *b,size_t n){const uint8_t *p=a,*q=b;while(n--){if(*p!=*q)return *p-*q;p++;q++;}return 0;}
char *strchr(const char *s,int c){while(*s!=(char)c){if(!*s)return NULL;s++;}return (char *)s;}
uint16_t L4S_Read16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
uint32_t L4S_Read32(const uint8_t *p){return (uint32_t)L4S_Read16(p)|((uint32_t)L4S_Read16(p+2)<<16);}
void L4S_Write16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
void L4S_Write32(uint8_t *p,uint32_t v){L4S_Write16(p,(uint16_t)v);L4S_Write16(p+2,(uint16_t)(v>>16));}
uint16_t L4S_CrcContinue(uint16_t crc,const uint8_t *p,size_t n){
    while(n--){crc^=(uint16_t)*p++<<8;for(unsigned j=0;j<8;j++)crc=(crc<<1)^((crc&0x8000)?0x1021:0);}
    return crc;
}
uint16_t L4S_Crc(const uint8_t *p,size_t n){return L4S_CrcContinue(0,p,n);}
#if L4S_RENDER_PAGE == 8
#include "l4s_store.c"
#elif L4S_RENDER_PAGE == 9
#include "l4s_macros.c"
#else
#error unsupported transaction bank
#endif
__attribute__((section(".text.entry"))) void l4s_render_entry(const void *context){
    const L4S_TransactionCall *call=context;
#if L4S_RENDER_PAGE == 8
    L4S_StoreTick(call->state,call->now);
#else
    L4S_MacrosTick(call->state,call->now,call->session);
#endif
}
