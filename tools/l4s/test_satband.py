"""Native receiver logic with synthetic tones and a memory LCD, no radio."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class SatBandTest(unittest.TestCase):
    def test_main_screen_shortcut(self):
        source = (ROOT / 'App/app/main.c').read_text(encoding='utf-8')
        switch = source.split('static void processFKeyFunction(', 1)[1]
        branch = switch[switch.index('case KEY_5:'):switch.index('case KEY_6:')]
        program = r'''
#include <assert.h>
#include <stdint.h>
#define ENABLE_L4S_CONTROL
#define ENABLE_FEAT_F4HWN_OVERLAY_APPS
enum { KEY_5 = 5, APP_SHORTCUT_SATBAND = 5, DISPLAY_MAIN = 1,
       APP_OK = 0, APP_CHAIN_ABORTED = 2, BEEP_500HZ_60MS_DOUBLE_BEEP_OPTIONAL = 3 };
static int launches, scans, result, gBeepToPlay, gRequestDisplayScreen;
static void toggle_chan_scanlist(void) { scans++; }
static int APP_LaunchOverlayShortcut(int id) {
    assert(id == APP_SHORTCUT_SATBAND);
    launches++;
    return result;
}
static void press(int beep) {
    switch (KEY_5) {
''' + branch + r'''
    }
}
int main(void) {
    press(0);
    assert(launches == 1 && !scans && !gBeepToPlay && gRequestDisplayScreen == DISPLAY_MAIN);
    press(1);
    assert(launches == 1 && scans == 1);
    result = 99;
    press(0);
    assert(launches == 2 && scans == 1 && gBeepToPlay == 3);
}
'''
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / 'shortcut.exe'
            subprocess.run(['gcc', '-std=c11', '-Wall', '-Werror', '-x', 'c', '-',
                            '-o', str(binary)], input=program, text=True, check=True)
            subprocess.run([str(binary)], check=True, timeout=5)

    def test_receiver(self):
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / 'receiver.exe'
            subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-I', str(ROOT / 'App'), '-x', 'c', '-', '-lm', '-o', str(binary)],
                           input=HARNESS, text=True, check=True)
            subprocess.run([str(binary)], check=True, timeout=5)


HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "app/l4s_afc.h"
/* The target build checks 32-bit ABI offsets. Host callbacks have 64-bit pointers. */
#define _Static_assert(...)
#include "apps/satband/satband.c"
#undef _Static_assert
static unsigned char lcd[7][128];
static unsigned frames, key, tick, writes;
static bool sound;
static void noop(void) {}
static void clear(void) { memset(lcd,0,sizeof(lcd)); }
static void frame(void) {frames++;}
static void audio(bool on) {sound=on;}
static void agc(bool on) {(void)on;}
static void af(uint8_t mode) {assert(mode==APP_AF_MUTE || mode==APP_AF_FM);}
static void tiny(const char *s,uint8_t x,uint8_t y,bool a,bool b){(void)s;(void)x;(void)y;(void)a;(void)b;}
static void normal(const char *s,uint8_t x,uint8_t y,uint8_t l){(void)x;(void)y;(void)l;assert(strchr(s,'.'));}
static uint32_t freq(void){return 43500000;}
static uint32_t ticks(void){return tick;}
static void delay(uint32_t ms){tick+=ms;}
static uint16_t read_reg(uint8_t r){(void)r;return 0;}
static void write_reg(uint8_t r,uint16_t v){(void)v;assert(r==0x30||r==0x38||r==0x39);writes++;}
static int16_t rssi(void){return -60;}
static uint8_t keys(void){
    unsigned k=key++;
    if(k==65 || k==69) return APP_KEY_0;
    if(k==66) assert(sound);
    if(k==70) assert(!sound);
    if(k==135) {assert(sound);return APP_KEY_EXIT;}
    return APP_KEY_INVALID;
}
int main(void){
    L4S_Afc a={0};
    uint16_t samples[96]={0};
    assert(!tone_hz(samples));
    for(int f=450;f<=1200;f+=50){
        for(int i=0;i<96;i++) samples[i]=2048+400*sin(6.283185307*f*i/8000.0);
        assert(abs(tone_hz(samples)-f)<21);
    }
    for(int i=0;i<96;i++) samples[i]=2048+250*sin(6.283185307*700*i/8000.)+250*sin(6.283185307*970*i/8000.);
    assert(!tone_hz(samples));
    for(int i=0;i<30;i++) afc_observe(&a,false,true,i%2?70:-70);
    assert(!a.locked && !a.correction);
    for(int i=0;i<60;i++) afc_observe(&a,false,true,100);
    assert(a.locked && a.correction==16);
    for(int i=0;i<7;i++) afc_observe(&a,false,false,0);
    assert(a.locked);
    afc_observe(&a,false,true,300);
    assert(!a.locked && !a.correction);
    for(int i=0;i<3;i++) afc_observe(&a,false,true,-60);
    assert(a.correction==-2);
    a=(L4S_Afc){0};
    for(int i=0;i<3;i++) afc_observe(&a,true,true,0);
    assert(a.locked);
    for(int i=0;i<3;i++) afc_observe(&a,true,false,0);
    assert(!a.locked);
    Scope s={.mode=AUTO,.gate=-100,.center=43500000,.peak=32};
    assert(!release_peak(&s,false,10)); assert(!release_peak(&s,false,39));
    assert(!release_peak(&s,true,40)); assert(!release_peak(&s,false,0xfffffff0));
    assert(release_peak(&s,false,14));
    s.mode=POINT; assert(!release_peak(&s,false,1000));
    app_api_t api={.fb=lcd,.status_clear=noop,.display_clear=clear,.blit_status=noop,
        .print_normal=normal,.print_tiny=tiny,.blit_full=frame,.get_key=keys,.rx_freq=freq,
        .backlight_update=noop,.backlight_on=noop,.audio_path=audio,.set_af=af,.set_agc=agc,.bk_read=read_reg,
        .bk_write=write_reg,.delay_ms=delay,.ticks_ms=ticks,.rssi_dbm=rssi};
    for(int i=0;i<64;i++) s.db[i]=-140;
    s.db[32]=-50; render(&api,&s); assert(lcd[3][64]==1 && lcd[3][60]==0);
    s.db[32]=-140; render(&api,&s); assert(lcd[3][64]==2);
    app_main(&api); assert(frames>=7 && writes>512 && !sound);
    return 0;
}
'''
