/* Host NOR simulation: writes only clear bits and complete after one WIP poll. */
#include "l4s_eph_store.h"
#include <string.h>

static uint8_t flash[2 * L4S_EPH_BANK_SIZE];
static L4S_EphStore store;
static bool wip;
static unsigned corrupt;
static bool read_flash(uint32_t addr, void *data, unsigned size)
{
    if (wip || addr < L4S_EPH_BANK_A || addr - L4S_EPH_BANK_A > sizeof(flash) ||
        size > sizeof(flash) - (addr - L4S_EPH_BANK_A)) return false;
    memcpy(data, flash + addr - L4S_EPH_BANK_A, size);
    return true;
}
static bool erase(uint32_t addr)
{
    if(wip || addr < L4S_EPH_BANK_A || addr >= L4S_EPH_BANK_B+L4S_EPH_BANK_SIZE || addr%4096) return false;
    memset(flash + addr - L4S_EPH_BANK_A, 0xff, 4096);
    wip = true;
    return true;
}
static bool program(uint32_t addr, const void *data, unsigned size)
{
    if(wip || addr < L4S_EPH_BANK_A || addr >= L4S_EPH_BANK_B+L4S_EPH_BANK_SIZE ||
        size > L4S_EPH_BANK_B+L4S_EPH_BANK_SIZE-addr || addr%256+size>256) return false;
    uint8_t *dst = flash + addr - L4S_EPH_BANK_A;
    const uint8_t *src = data;
    for(unsigned i=0;i<size;++i)dst[i]&=src[i];
    if(corrupt){dst[0]^=1;corrupt=0;}
    wip=true;
    return true;
}
static bool busy(void) {return wip;}
static const L4S_EphOps ops={read_flash,erase,program,busy};
void EphHostReset(void){memset(flash,0xff,sizeof(flash));wip=false;corrupt=0;L4S_EphStoreInit(&store,&ops);}
void EphHostReboot(void){wip=false;L4S_EphStoreInit(&store,&ops);}
void EphHostTick(uint32_t now){wip=false;L4S_EphStoreTick(&store,now);}
bool EphHostBegin(uint32_t tx,uint32_t size,uint32_t gen){return L4S_EphStoreBegin(&store,tx,size,gen);}
bool EphHostPut(uint32_t tx,uint32_t offset,const uint8_t *data,unsigned size){return L4S_EphStorePut(&store,tx,offset,data,size,0);}
bool EphHostFinish(uint32_t tx){return L4S_EphStoreFinish(&store,tx);}
void EphHostCancel(void){L4S_EphStoreCancel(&store);}
uint32_t EphHostGeneration(void){return store.bank.generation;}
uint32_t EphHostOffset(void){return store.offset;}
uint8_t EphHostPhase(void){return store.phase;}
bool EphHostBusy(void){return L4S_EphStoreBusy(&store);}
void EphHostCorruptNext(void){corrupt=1;}
void EphHostForeignData(void){flash[L4S_EPH_BANK_SIZE+200]=0;}
