"""Exercise production asset mapping, erase, write and CRC on simulated NOR."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class ResidentStorageTest(unittest.TestCase):
    def test_split_pack_on_all_firmware_slots(self):
        source = (ROOT / "App/driver/mb_flash.c").read_text()
        start = source.index("uint32_t MB_AssetAddress(")
        end = source.index("\n#endif", start)
        code = source[start:end]
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#define ENABLE_FEAT_F4HWN_FW_ASSETS
#include "driver/mb_flash.h"
#include "fw_assets.h"
#define MB_EXT_SECTOR 4096u
static uint8_t nor[0x200000];
static uint8_t mb_spi_err;
static void mb_spi_polled_mode(void) {}
static void mb_ext_read(uint32_t a,uint8_t *d,uint32_t n) {
    assert(a<=sizeof(nor) && n<=sizeof(nor)-a); memcpy(d,nor+a,n);
}
static uint32_t mb_ext_crc_update(uint32_t a,uint32_t n,uint32_t crc) {
    assert(a<=sizeof(nor) && n<=sizeof(nor)-a);
    while(n--) {
        crc^=nor[a++];
        for(unsigned i=0;i<8;i++)crc=(crc>>1)^((0u-(crc&1u))&0xedb88320u);
    }
    return crc;
}
static bool mb_ext_sector_erase(uint32_t a) {
    assert(a%4096u==0 && a<=sizeof(nor)-4096u);
    memset(nor+a,0xff,4096u); return true;
}
static bool mb_ext_program(uint32_t a,const uint8_t *d,uint32_t n) {
    assert(a<=sizeof(nor) && n<=sizeof(nor)-a);
    while(n--) { if((nor[a]&*d)!=*d)return false; nor[a++]&=*d++; }
    return true;
}
''' + code + r'''
static uint8_t pack[MB_ASSET_CAPACITY];
static uint32_t crc_bytes(const uint8_t *p,unsigned n) {
    uint32_t c=0xffffffffu;
    while(n--) {
        c^=*p++;
        for(unsigned k=0;k<8;k++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);
    }
    return c^0xffffffffu;
}
int main(void) {
    for(unsigned slot=0;slot<MB_SLOT_COUNT;slot++){
        const uint32_t base=MB_ASSET_REGION_BASE+slot*MB_ASSET_SLOT_SIZE;
        const uint32_t tail=MB_SLOT0_EXT_BASE+slot*MB_SLOT_STRIDE+MB_ASSET_TAIL_OFFSET;
        const uint32_t ext=MB_ASSET_EXT_BASE+slot*MB_ASSET_EXT_SIZE;
        const uint32_t extra=MB_ASSET_EXTRA_BASE+slot*MB_ASSET_EXTRA_SIZE;
        const unsigned prefix=MB_ASSET_SLOT_SIZE+MB_ASSET_TAIL_SIZE+MB_ASSET_EXT_SIZE;
        const unsigned sizes[]={512,MB_ASSET_SLOT_SIZE,MB_ASSET_SLOT_SIZE+1,
            MB_ASSET_SLOT_SIZE+MB_ASSET_TAIL_SIZE,MB_ASSET_SLOT_SIZE+MB_ASSET_TAIL_SIZE+1,prefix,prefix+1,MB_ASSET_CAPACITY};
        for(unsigned j=0;j<sizeof(sizes)/sizeof(sizes[0]);j++){
            unsigned size=sizes[j],n;
            memset(nor,0x69,sizeof(nor));
            assert(MB_AssetErase(slot)==MB_OK);
            for(unsigned i=0;i<sizeof(nor);i++)
                assert(nor[i]==(((i>=base&&i<base+MB_ASSET_SLOT_SIZE)||
                    (i>=tail&&i<tail+MB_ASSET_TAIL_SIZE)||(i>=ext&&i<ext+MB_ASSET_EXT_SIZE)||(i>=extra&&i<extra+MB_ASSET_EXTRA_SIZE))?0xff:0x69));
            for(unsigned i=sizeof(fw_assets_header_t);i<size;i++)pack[i]=(uint8_t)(i*31u+slot);
            fw_assets_header_t h={.magic=FW_ASSETS_MAGIC,.version=FW_ASSETS_VERSION,
                .header_size=sizeof(h),.payload_size=size-sizeof(h),
                .payload_crc32=crc_bytes(pack+sizeof(h),size-sizeof(h))};
            h.build_id[0]=(uint8_t)(slot+1);
            memcpy(pack,&h,sizeof(h));
            /* Header last, as installed by UV Studio. Chunks cross 16 KiB boundary. */
            for(unsigned off=sizeof(h);off<size;off+=113){
                n=size-off<113?size-off:113;
                assert(MB_AssetWrite(slot,off,pack+off,n)==MB_OK);
            }
            assert(MB_AssetValidate(slot,NULL,0,NULL)==MB_ERR_MAGIC);
            assert(MB_AssetWrite(slot,0,pack,sizeof(h))==MB_OK);
            assert(MB_AssetValidate(slot,h.build_id,h.payload_size,NULL)==MB_OK);
            assert(memcmp(nor+base,pack,size<MB_ASSET_SLOT_SIZE?size:MB_ASSET_SLOT_SIZE)==0);
            if(size>MB_ASSET_SLOT_SIZE){
                unsigned left=size-MB_ASSET_SLOT_SIZE;
                unsigned n_tail=left<MB_ASSET_TAIL_SIZE?left:MB_ASSET_TAIL_SIZE;
                assert(memcmp(nor+tail,pack+MB_ASSET_SLOT_SIZE,n_tail)==0);
                if(left>n_tail){
                    unsigned ext_len=left-n_tail<MB_ASSET_EXT_SIZE?left-n_tail:MB_ASSET_EXT_SIZE;
                    assert(memcmp(nor+ext,pack+MB_ASSET_SLOT_SIZE+n_tail,ext_len)==0);
                    if(size>prefix)assert(memcmp(nor+extra,pack+prefix,size-prefix)==0);
                }
            }
            assert(MB_AssetWrite(slot,MB_ASSET_CAPACITY,pack,1)==MB_ERR_SIZE);
            assert(MB_AssetValidate(slot,h.build_id,h.payload_size+1,NULL)==MB_ERR_MISMATCH);
            nor[size>MB_ASSET_SLOT_SIZE?tail:base+sizeof(h)]^=1;
            assert(MB_AssetValidate(slot,NULL,0,NULL)==MB_ERR_CRC);
        }
    }
    for(unsigned slot=0;slot<MB_SLOT_COUNT;slot++){
        memset(nor,0x69,sizeof(nor));
        memcpy(nor+MB_ASSET_EXT_BASE+(slot/2)*0x2000,"FAP1",4);
        assert(MB_AssetErase(slot)==MB_ERR_PROTECTED);
        assert(MB_AssetWrite(slot,MB_ASSET_SLOT_SIZE+MB_ASSET_TAIL_SIZE,pack,1)==MB_ERR_PROTECTED);
        assert(nor[MB_ASSET_REGION_BASE+slot*MB_ASSET_SLOT_SIZE]==0x69);
        for(unsigned off=0;off<MB_ASSET_EXTRA_SIZE;off+=0x2000){
            memset(nor,0x69,sizeof(nor));
            memcpy(nor+MB_ASSET_EXTRA_BASE+slot*MB_ASSET_EXTRA_SIZE+off,"FAP1",4);
            assert(MB_AssetErase(slot)==MB_ERR_PROTECTED);
            assert(MB_AssetWrite(slot,MB_ASSET_CAPACITY-1,pack,1)==MB_ERR_PROTECTED);
            assert(nor[MB_ASSET_REGION_BASE+slot*MB_ASSET_SLOT_SIZE]==0x69);
        }
    }
    assert(MB_AssetErase(MB_SLOT_COUNT)==MB_ERR_SLOT);
    assert(MB_AssetWrite(MB_SLOT_COUNT,0,pack,1)==MB_ERR_SLOT);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "asset.c"
            path.write_text(harness)
            binary = path.with_suffix("")
            subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror","-I",str(ROOT/"App"),
                            str(path),"-o",str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

if __name__ == "__main__":
    unittest.main()
