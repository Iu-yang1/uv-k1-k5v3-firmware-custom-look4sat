/* Native menu layout is a pure synchronous renderer. No flash writes. */
#include "menu_layout.h"

static unsigned cw_width(char ch)
{
    return ch>=1 && ch<=6 ? ch==6 ? 3u : 2u : 1u;
}

static void menu_cw_text(const MenuLayoutContext *c)
{
    static const char letters[][4]={"sk","bk","ka","sn","ur","sos"};
    const MenuLayoutOps *o=c->ops;
    const char *text=c->input.cw_edit.text;
    const bool editing=c->mode==ML_CW_EDIT;
    unsigned start=editing?c->input.cw_edit.cursor:0,columns=0,position=0,cursor=0,count=0;
    char display[10],label[12];
    while(start){
        unsigned width=cw_width(text[start-1]);
        if(columns+width>4)break;
        columns+=width;start--;
    }
    for(unsigned i=start;i<c->input.cw_edit.capacity;i++){
        const unsigned width=cw_width(text[i]);
        if(position+width>9)break;
        if(i==c->input.cw_edit.cursor)cursor=position;
        if(width>1)for(unsigned j=0;j<width;j++)display[position++]=letters[(unsigned)text[i]-1][j];
        else display[position++]=text[i];
    }
    display[position]=0;
    o->cw(display,c->x1,0,2);
    if(editing){
        o->large("^",c->x1+cursor*8,0,4,8);
        for(unsigned i=0;i<c->input.cw_edit.capacity;i++)if(text[i]!=' ')count++;
        o->format(label,sizeof(label),"%u/46",count);
        o->large(label,c->x1,c->x2,0,8);
        o->large("Hold MENU",c->x1,c->x2,5,8);
    }else{
        o->format(label,sizeof(label),"%u chars",(unsigned)c->input.cw_edit.cursor);
        o->large(label,c->x1,c->x2,4,8);
    }
}

static void menu_layout_render(const MenuLayoutContext *c)
{
    const MenuLayoutOps *o=c->ops;
    if(c->mode==ML_SCAN_EDIT){
        char text[9];
        unsigned count=c->input.scan.count;
        for(int8_t row=-2;row<=2;row++){
            const uint8_t index=(uint8_t)((c->input.scan.cursor+row+count)%count);
            const uint8_t line=(uint8_t)(3+row);
            const char *name=c->input.scan.names[index];
            if(o->empty_name(name,sizeof(c->input.scan.names[0])))
                o->format(text,sizeof(text),"%02u",(unsigned)(index+1));
            else
                o->format(text,sizeof(text),"%02u (%.3s)",(unsigned)(index+1),name);
            if(row==0)o->bold(text,54,0,line);
            else o->small(text,54,0,line);
            if(c->input.scan.mask & (1u<<index))
                o->capsule("ON",115,11,(uint8_t)(line*8u+1u));
        }
    }else if(c->mode==ML_SCAN_SUMMARY){
        const uint8_t label_w=35u,count_w=23u,gap=4u;
        const uint8_t label_x=(uint8_t)(c->x1+(c->x2-c->x1+1u-label_w-gap-count_w)/2u);
        uint32_t mask=c->input.scan.mask;
        uint8_t selected=0;
        char count[6];
        while(mask){
            selected+=(uint8_t)(mask&1u);
            mask>>=1;
        }
        o->format(count,sizeof(count),"%02u/%02u",(unsigned)selected,(unsigned)c->input.scan.count);
        o->capsule("SELECTED",label_x,label_w,6u*8u+1u);
        o->capsule(count,(uint8_t)(label_x+label_w+gap),count_w,6u*8u+1u);
    }else if(c->mode==ML_CW_EDIT || c->mode==ML_CW_PREVIEW){
        menu_cw_text(c);
    }else{
        char *text=c->input.value.text;
        unsigned i,len=0,lines=1;
        while(text[len])len++;
        if(!len)return;
        for(i=0;i+1<len;i++){
            if(text[i]=='\n'){lines++;text[i]=0;}
        }
        const bool small=lines>3;
        if(lines>7)lines=7;
        unsigned y=(small?3:2)-lines/2;
        for(i=0;i<len && lines>0;lines--){
            if(small)o->small(text+i,c->x1,c->x2,y);
            else if(c->input.value.cw_first && i==0)o->cw(text+i,c->x1,c->x2,y);
            else o->large(text+i,c->x1,c->x2,y,8);
            while(i<len && text[i]>=32)i++;
            while(i<len && text[i]<32)i++;
            y+=small?1:2;
        }
    }
}
