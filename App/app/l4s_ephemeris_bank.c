/* Independently linked firmware banks: storage and sample never call across banks. */
#include <stddef.h>
void *memcpy(void *dst,const void *src,size_t n){unsigned char *d=dst;const unsigned char *s=src;while(n--)*d++=*s++;return dst;}
void *memset(void *dst,int v,size_t n){unsigned char *d=dst;while(n--)*d++=(unsigned char)v;return dst;}
int memcmp(const void *a,const void *b,size_t n){const unsigned char *x=a,*y=b;while(n--){if(*x!=*y)return *x-*y;x++;y++;}return 0;}
#include "l4s_ephemeris.c"
#include "l4s_eph_store.c"
#if L4S_RENDER_PAGE == 5
#define EPH_BANK_STORAGE
#else
#define EPH_BANK_SAMPLE
#endif
#include "l4s_ephemeris.inc"
__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context){
#if L4S_RENDER_PAGE == 5
    eph_storage((L4S_EphCall *)context);
#else
    eph_tracking((L4S_EphCall *)context);
#endif
}
