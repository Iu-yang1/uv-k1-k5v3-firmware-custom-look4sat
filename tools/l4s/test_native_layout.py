"""Compile the shared menu layout and check the actual draw-call trace."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class NativeLayoutTest(unittest.TestCase):
    def test_draw_calls(self):
        harness = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menu_layout.inc"
typedef struct { char kind,text[64]; uint8_t x1,x2,y; } Draw;
static Draw trace[20];
static unsigned used;
static void add(char kind,const char *t,uint8_t x1,uint8_t x2,uint8_t y){
    assert(used<20);trace[used]=(Draw){kind,"",x1,x2,y};
    snprintf(trace[used++].text,64,"%s",t);
}
static void small(const char*t,uint8_t a,uint8_t b,uint8_t y){add('s',t,a,b,y);}
static void bold(const char*t,uint8_t a,uint8_t b,uint8_t y){add('b',t,a,b,y);}
static void large(const char*t,uint8_t a,uint8_t b,uint8_t y,uint8_t w){assert(w==8);add('l',t,a,b,y);}
static void cw(const char*t,uint8_t a,uint8_t b,uint8_t y){add('c',t,a,b,y);}
static void capsule(const char*t,uint8_t a,uint8_t b,uint8_t y){add('p',t,a,b,y);}
static bool empty(const char*t,uint8_t n){assert(n==4);return !t[0];}
static const MenuLayoutOps ops={small,bold,large,cw,capsule,empty,snprintf};
int main(void){
    char names[24][4]={{0}};
    memcpy(names[0],"ABC",4);
    MenuLayoutContext c={.ops=&ops,.input.scan={names,(1u<<23)|1u,0,24},.mode=ML_SCAN_EDIT};
    for(unsigned cur=0;cur<24;cur++){
        c.input.scan.cursor=cur;used=0;menu_layout_render(&c);
        unsigned pos=0;
        for(unsigned row=0;row<5;row++){
            unsigned i=(cur+row+22)%24;
            char expected[9];
            if(i==0)memcpy(expected,"01 (ABC)",9);
            else snprintf(expected,sizeof(expected),"%02u",i+1);
            assert(trace[pos].kind==(row==2?'b':'s')&&trace[pos].y==row+1);
            assert(!strcmp(trace[pos++].text,expected));
            if(i==23||i==0){assert(trace[pos].kind=='p'&&trace[pos].x1==115);pos++;}
        }
        assert(pos==used);
    }
    c.mode=ML_SCAN_SUMMARY;c.x1=50;c.x2=127;used=0;menu_layout_render(&c);
    assert(used==2&&!strcmp(trace[0].text,"SELECTED")&&!strcmp(trace[1].text,"02/24"));
    assert(trace[0].x1==58&&trace[1].x1==97);
    c.mode=ML_VALUE_TEXT;
    for(unsigned lines=1;lines<=7;lines++){
        char txt[16];unsigned n=0;
        for(unsigned i=0;i<lines;i++){if(i)txt[n++]='\n';txt[n++]='A'+i;}
        txt[n]=0;c.input.value.text=txt;c.input.value.cw_first=true;used=0;
        menu_layout_render(&c);assert(used==lines);
        unsigned y=(lines>3?3:2)-lines/2;
        for(unsigned i=0;i<lines;i++){
            assert(trace[i].kind==(lines>3?'s':i==0?'c':'l'));
            assert(trace[i].y==y+i*(lines>3?1:2));
            assert(trace[i].text[0]==(char)('A'+i)&&trace[i].text[1]==0);
        }
    }
    char edit[93];memset(edit,' ',92);edit[92]=0;
    edit[0]=1;edit[1]=6;edit[2]='A';edit[3]=' ';edit[4]='B';
    c.mode=ML_CW_EDIT;c.x1=50;c.x2=127;c.input.cw_edit.text=edit;c.input.cw_edit.capacity=92;
    for(unsigned i=0;i<92;i++){
        c.input.cw_edit.cursor=i;used=0;menu_layout_render(&c);
        assert(used==4&&trace[0].kind=='c'&&strlen(trace[0].text)<=9);
        assert(!strcmp(trace[1].text,"^")&&trace[1].x1>=50&&trace[1].x1<=114);
        assert(!strcmp(trace[2].text,"4/46")&&!strcmp(trace[3].text,"Hold MENU"));
    }
    c.mode=ML_CW_PREVIEW;c.input.cw_edit.cursor=4;c.input.cw_edit.capacity=5;
    used=0;menu_layout_render(&c);
    assert(used==2&&!strcmp(trace[0].text,"sksosA B")&&!strcmp(trace[1].text,"4 chars"));
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "layout.c"
            source.write_text(harness)
            binary=source.with_suffix("")
            subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror","-I",str(ROOT/"App/ui"),
                            str(source),"-o",str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

if __name__ == "__main__":
    unittest.main()
