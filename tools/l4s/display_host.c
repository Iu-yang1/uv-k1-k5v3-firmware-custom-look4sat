/* Host display hooks using production UI renderer and firmware fonts. No hardware access. */
#include "app/l4s_control.h"
#include "ui/l4s.h"
#include "font.h"
#include <string.h>
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
static uint8_t framebuffer[7][128];
static char lines[7][24];
static unsigned overflow;
void _putchar(char ch) { (void)ch; }
void UI_DisplayClear(void) { memset(framebuffer,0,sizeof(framebuffer)); memset(lines,0,sizeof(lines)); overflow=0; }
void ST7565_BlitFullScreen(void) {}
void UI_PrintString(const char *text,uint8_t start,uint8_t end,uint8_t row,uint8_t width)
{
    (void)end;
    size_t n=strlen(text);
    if (row>=6 || start+n*width>128 || n>=sizeof(lines[0])) { overflow++; return; }
    if (lines[row][0]) {
        strncat(lines[row]," ",sizeof(lines[row])-strlen(lines[row])-1);
        strncat(lines[row],text,sizeof(lines[row])-strlen(lines[row])-1);
    } else memcpy(lines[row],text,n+1);
    for (unsigned i=0;i<n;i++) if (text[i]>' ' && text[i]<127) {
        FONT_DrawBigGlyph(text[i]-' '-1,framebuffer[row]+start+i*width,
                          framebuffer[row+1]+start+i*width);
    }
}
void UI_PrintStringSmallNormal(const char *text,uint8_t start,uint8_t end,uint8_t row)
{
    size_t n=strlen(text);
    if (end>start) {
        if (n*7>(unsigned)(end-start+1)) { overflow++; return; }
        start+=(end-start-n*7+1)/2;
    }
    if (row>=7 || start+n*7>128 || n>=sizeof(lines[0])) { overflow++; return; }
    if (lines[row][0]) {
        strncat(lines[row]," ",sizeof(lines[row])-strlen(lines[row])-1);
        strncat(lines[row],text,sizeof(lines[row])-strlen(lines[row])-1);
    } else memcpy(lines[row],text,n+1);
    for (unsigned i=0;i<n;i++) if (text[i]>' ' && text[i]<127) {
        unsigned bit=(text[i]-' '-1)*FONT_SMALL_WIDTH*7u;
        for(unsigned column=0;column<FONT_SMALL_WIDTH;column++,bit+=7u) {
            unsigned packed=gFontSmallPacked[bit>>3] | ((unsigned)gFontSmallPacked[(bit>>3)+1]<<8);
            framebuffer[row][start+i*7+1+column]=(packed>>(bit&7))&0x7fu;
        }
    }
}
void UI_PrintStringSmallBold(const char *text,uint8_t start,uint8_t end,uint8_t row)
{ UI_PrintStringSmallNormal(text,start,end,row); }
void UI_DisplayFrequency(const char *text,uint8_t x,uint8_t row,bool center)
{
    (void)center;
    size_t len=strlen(text);
    unsigned px=x;
    if(row>=6){overflow++;return;}
    if(lines[row][0])strncat(lines[row]," ",sizeof(lines[row])-strlen(lines[row])-1);
    strncat(lines[row],text,sizeof(lines[row])-strlen(lines[row])-1);
    for(unsigned i=0;i<len;i++){
        unsigned w=text[i]=='.'?3u:13u;
        if(px+w>128){overflow++;return;}
        if(text[i]=='.'){for(unsigned k=0;k<3;k++)framebuffer[row+1][px+k]=0x60;}
        else if(text[i]>='0'&&text[i]<='9')
            FONT_DrawBigDigit(FONT_BIG_DIGITS_DEFAULT,text[i]-'0',framebuffer[row]+px,framebuffer[row+1]+px);
        px+=w;
    }
}
/* Firmware line callback is passed the shared frame; the host substitutes it. */
uint8_t gFrameBuffer[7][128];
void UI_DrawLineBuffer(uint8_t (*buffer)[128],int16_t x1,int16_t y1,int16_t x2,int16_t y2,bool black)
{
    (void)buffer;
    int dx=x2>x1?x2-x1:x1-x2, sx=x1<x2?1:-1;
    int dy=y2>y1?y1-y2:y2-y1, sy=y1<y2?1:-1,err=dx+dy;
    for(;;){
        if(x1<0||x1>=128||y1<0||y1>=56){overflow++;return;}
        if(black)framebuffer[y1/8][x1]|=1u<<(y1%8);
        if(x1==x2&&y1==y2)break;
        int e2=2*err;if(e2>=dy){err+=dy;x1+=sx;}if(e2<=dx){err+=dx;y1+=sy;}
    }
}
EXPORT unsigned Host_Render(uint8_t *out) { UI_DisplayL4s(); memcpy(out,framebuffer,sizeof(framebuffer)); return overflow; }
EXPORT const char *Host_DisplayText(unsigned row) { return row<7 ? lines[row] : ""; }
