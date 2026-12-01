/* Host display hooks using production UI renderer and firmware fonts. No hardware access. */
#include "app/l4s_control.h"
#include "ui/l4s.h"
#include "font.h"
#include "ui/helper.h"
#include "driver/st7565.h"
#include "fw_assets.h"
#include <string.h>
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
uint8_t gFrameBuffer[7][128];
uint8_t gStatusLine[128];
#define framebuffer gFrameBuffer
static char lines[7][64];
static uint8_t selected_font;
static unsigned overflow;
void _putchar(char ch) { (void)ch; }
#ifdef ENABLE_FEAT_F4HWN_FW_ASSETS
void FW_ASSETS_Read(const void *src,void *dst,uint32_t len){memcpy(dst,src,len);}
#endif
EXPORT void Host_DisplayFont(uint8_t font){selected_font=font;}
static void log_text(const char *text,unsigned row){
    if(row>=7){overflow++;return;}
    if(lines[row][0])strncat(lines[row]," ",sizeof(lines[row])-strlen(lines[row])-1);
    strncat(lines[row],text,sizeof(lines[row])-strlen(lines[row])-1);
}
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
#ifdef ENABLE_FEAT_F4HWN_FW_ASSETS
        const uint8_t *font=FONT_GetSmallFont(selected_font,false);
        memcpy(framebuffer[row]+start+i*7+1,font+(text[i]-' '-1)*FONT_SMALL_WIDTH,FONT_SMALL_WIDTH);
#else
        unsigned bit=(text[i]-' '-1)*FONT_SMALL_WIDTH*7u;
        for(unsigned column=0;column<FONT_SMALL_WIDTH;column++,bit+=7u) {
            unsigned packed=gFontSmallPacked[bit>>3] | ((unsigned)gFontSmallPacked[(bit>>3)+1]<<8);
            framebuffer[row][start+i*7+1+column]=(packed>>(bit&7))&0x7fu;
        }
#endif
    }
}
void UI_PrintStringSmallBold(const char *text,uint8_t start,uint8_t end,uint8_t row)
{ UI_PrintStringSmallNormal(text,start,end,row); }
void UI_DisplayFrequency(const char *text,uint8_t x,uint8_t row,bool center)
{
    (void)center;
    log_text(text,row);
    if(row>=6){overflow++;return;}
    for(;*text;text++){
        unsigned width=*text=='.'?3:13;
        if(x+width>128){overflow++;return;}
        if(*text=='.')memset(framebuffer[row+1]+x,0x60,3);
        else if(*text>='0'&&*text<='9')FONT_DrawBigDigit(selected_font,*text-'0',framebuffer[row]+x,framebuffer[row+1]+x);
        x+=width;
    }
}
void UI_DrawPixelBuffer(uint8_t (*buffer)[128],uint8_t x,uint8_t y,bool black)
{
    if(x>=128||y>=56){overflow++;return;}
    if(black)buffer[y/8][x]|=1u<<(y%8);
    else buffer[y/8][x]&=~(1u<<(y%8));
}
void GUI_DisplaySmallest(const char *text,uint8_t x,uint8_t y,bool statusbar,bool fill)
{
    if(statusbar||x+strlen(text)*4>128||y+5>56){overflow++;return;}
    log_text(text,y/8);
    for(;*text;text++,x+=4){
        if(*text<' '||*text>126){overflow++;return;}
        for(unsigned i=0;i<3;i++)for(unsigned j=0;j<6;j++)
            if(gFont3x5[*text-' '][i]&(1u<<j))UI_DrawPixelBuffer(framebuffer,x+i,y+j,fill);
    }
}
void GUI_DisplaySmallestInverse(const char *text,uint8_t x,uint8_t row,bool statusbar,bool fill,uint8_t end)
{
    if(x<2||end>=128||row>=7||statusbar){overflow++;return;}
    GUI_DisplaySmallest(text,x,row*8+1,false,fill);
    const unsigned start=(unsigned)x-2u;
    for(unsigned i=start;i<=end;i++)framebuffer[row][i]^=(i==start||i==end)?0x3e:0x7f;
}
void UI_DrawLineBuffer(uint8_t (*buffer)[128],int16_t x1,int16_t y1,int16_t x2,int16_t y2,bool black)
{
    int dx=x2-x1,dy=y2-y1;
    int n=dx<0?-dx:dx,m=dy<0?-dy:dy;
    if(m>n)n=m;
    for(int i=0;i<=n;i++)UI_DrawPixelBuffer(buffer,x1+(n?dx*i/n:0),y1+(n?dy*i/n:0),black);
}
void UI_DrawRectangleBuffer(uint8_t (*buffer)[128],int16_t x1,int16_t y1,int16_t x2,int16_t y2,bool black)
{
    UI_DrawLineBuffer(buffer,x1,y1,x2,y1,black);UI_DrawLineBuffer(buffer,x1,y2,x2,y2,black);
    UI_DrawLineBuffer(buffer,x1,y1,x1,y2,black);UI_DrawLineBuffer(buffer,x2,y1,x2,y2,black);
}
EXPORT unsigned Host_Render(uint8_t *out) { UI_DisplayL4s(); memcpy(out,framebuffer,sizeof(framebuffer)); return overflow; }
EXPORT const char *Host_DisplayText(unsigned row) { return row<7 ? lines[row] : ""; }
