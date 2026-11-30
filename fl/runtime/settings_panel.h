/* Composited at KH2 font resolution, then scaled once to the current back buffer. */
enum { PANEL_W=576, PANEL_H=390, PANEL_HEADER=48, PANEL_ROW=28, PANEL_INSET=24,
       PREVIEW_W=288, PREVIEW_H=168, PICKER_W=294, PICKER_H=172, PICKER_FACE=144, PICKER_STRIP=64,
       ARENA_FACE_BYTES=ARENA_FACE*ARENA_FACE*4 };
typedef u32 PanelPixels[PANEL_H][PANEL_W];

typedef struct { const u8 *text; int length; } PanelLine;
typedef struct { PanelLine heading,rows[9],footer[2]; int count,foot_count,height; } PanelLayout;

static PanelLayout panel_layout(const u8 *text,int portrait,u32 roster){
    PanelLayout panel={0};
    int footer=0;
    for(const u8 *end=text;*text;text=*end?end+1:end){
        end=text;
        while(*end && *end!=2) end++;
        PanelLine line={text,(int)(end-text)};
        if(!panel.heading.text){ panel.heading=line; continue; }
        if(*text==4){ footer=1; line.text++; line.length--; }
        if(!line.length) continue;
        if(footer){
            if(panel.foot_count<2) panel.footer[panel.foot_count++]=line;
        }else if(panel.count<9) panel.rows[panel.count++]=line;
    }
    panel.height=PANEL_HEADER+16+(portrait>=0?PICKER_H:panel.count*PANEL_ROW);
    if(roster) panel.height+=PICKER_STRIP;
    if(panel.foot_count) panel.height+=8+panel.foot_count*PANEL_ROW;
    return panel;
}
static void panel_rect(PanelPixels dst,int x,int y,int w,int h,u32 color){
    for(int j=y;j<y+h;j++) for(int i=x;i<x+w;i++) dst[j][i]=color;
}
static int panel_advance(u8 code){
    if(code<0x20) return 6;
    for(int x=17;x>=0;x--) for(int y=0;y<24;y++) if(glyph_ink(code,x,y)) return x+2;
    return 6;
}
/* Fit long persisted values independently of their labels. */
static void panel_line(PanelPixels dst,PanelLine line,int x,int y,int room,int align,int height,u32 color){
    static _Thread_local u8 widths[256];
    const u8 *s=line.text;
    int width=0;
    for(int i=0;i<line.length;i++){
        if(!widths[s[i]]) widths[s[i]]=panel_advance(s[i]);
        width+=widths[s[i]];
    }
    if(!width) return;
    int fit=width*height/24;
    if(fit>room) fit=room;
    x+=(room-fit)*align/2;
    int left=0;
    u32 ink[]={0,0xff28313b,0xffa9b3bc,color};
    for(int i=0;i<line.length;i++){
        int end=left+widths[s[i]];
        if(s[i]>=0x20) for(int px=left*fit/width;px<end*fit/width;px++){
            int sx=px*width/fit-left;
            if(sx<0 || sx>=18) continue;
            for(int sy=0;sy<height;sy++){
                unsigned level=glyph_ink(s[i],sx,sy*24/height);
                if(level) dst[y+sy][x+px]=ink[level];
            }
        }
        left=end;
    }
}
static int read_arena_art(const char *name,int index,u8 *pixels,size_t size){
    char path[1024];
    if(index<0 || !kh_rmc_path(name,path,sizeof path)) return 0;
    FILE *file=fopen(path,"rb");
    if(!file) return 0;
    int ok=fseek(file,(long)index*size,SEEK_SET)==0 && fread(pixels,1,size,file)==size;
    fclose(file);
    return ok;
}
static int panel_arena_face(int index,int expression,u32 *pixels,unsigned width,unsigned height,unsigned pitch,u64 mask[ARENA_FACE]){
    u8 rgba[ARENA_FACE_BYTES];
    if(!kh_rmc_arena_face(index,expression,rgba)) return 0;
    for(unsigned y=0;y<ARENA_FACE;y++){
        mask[y]=0;
        for(unsigned x=0;x<ARENA_FACE;x++)
            if(rgba[4*(y*ARENA_FACE+x)+3]>=128) mask[y]|=1ull<<x;
    }
    for(unsigned y=0;y<height;y++) for(unsigned x=0;x<width;x++){
        const u8 *p=rgba+4*((y*ARENA_FACE/height)*ARENA_FACE+x*ARENA_FACE/width);
        pixels[y*pitch+x]=0xff000000u | (u32)p[0]<<16 | (u32)p[1]<<8 | p[2];
    }
    return 1;
}
static void panel_face_tile(PanelPixels dst,int left,int top,int size,u32 matte,const u8 *rgba,int source_size){
    for(int y=0;y<size;y++) for(int x=0;x<size;x++){
        const u8 *p=rgba+4*((y*source_size/size)*source_size+x*source_size/size);
        u32 color=0xff000000;
        for(int c=0;c<3;c++){
            unsigned shift=(2-c)*8,base=(matte>>shift)&255;
            color|=((p[c]*p[3]+base*(255-p[3]))/255)<<shift;
        }
        dst[top+y][left+x]=color;
    }
}
static void panel_preview(PanelPixels dst,int portrait){
    const int left=PANEL_INSET,top=PANEL_HEADER+8;
    const u32 matte=0xff202c3a;
    panel_rect(dst,left-1,top-1,PICKER_W+2,PICKER_H+2,0xff354351);
    panel_rect(dst,left,top,PICKER_W,PICKER_H,matte);
    int face=kh_arena_fighter_portrait(portrait);
    const size_t picker_bytes=PICKER_FACE*PICKER_FACE*4;
    u8 *rgba=face>=0?malloc(picker_bytes):NULL;
    int source_size=0;
    if(rgba){
        const KhRmcFile *art=kh_rmc_find("arena-picker-faces.rgba");
        if(art && art->size==ARENA_HUD_PORTRAITS*picker_bytes && read_arena_art(art->rel,face,rgba,picker_bytes))
            source_size=PICKER_FACE;
        else if(kh_rmc_arena_face(face,ARENA_FACE_NEUTRAL,rgba)) source_size=ARENA_FACE;
    }
    if(source_size){
        int x0=left+(PICKER_W-PICKER_FACE)/2,y0=top+(PICKER_H-PICKER_FACE)/2;
        panel_face_tile(dst,x0,y0,PICKER_FACE,matte,rgba,source_size);
        free(rgba);
        return;
    }
    free(rgba);
    const size_t size=PREVIEW_H*PREVIEW_W*3;
    u8 *rgb=malloc(size);
    int ok=rgb && ((portrait==23 && read_arena_art("riku-dark.rgb",0,rgb,size)) ||
                  (portrait==22 && read_arena_art("riku-kh2.rgb",0,rgb,size)) ||
                  (portrait==21 && read_arena_art("roster/riku.rgb",0,rgb,size)) ||
                  (portrait==20 && read_arena_art("roster/kairi.rgb",0,rgb,size)) ||
                  (portrait<3 && read_arena_art("roster/playable.rgb",portrait,rgb,size)) ||
                  read_arena_art("roster/portraits-r2.rgb",portrait,rgb,size));
    if(ok) for(int y=0;y<PICKER_H;y++) for(int x=0;x<PICKER_W;x++){
        const u8 *p=rgb+(y*PREVIEW_H/PICKER_H*PREVIEW_W+x*PREVIEW_W/PICKER_W)*3;
        dst[top+y][left+x]=0xff000000u | (u32)p[0]<<16 | (u32)p[1]<<8 | p[2];
    }
    free(rgb);
}
static PanelLine panel_trim_label(PanelLine line){
    while(line.length && (*line.text==1 || *line.text==0x65)){
        line.text++;
        line.length--;
    }
    return line;
}

static void panel_columns(PanelPixels dst,PanelLine line,int y,u32 label_color,u32 value_color){
    const int width=PANEL_W-2*PANEL_INSET,split=294;
    const u8 *tab=memchr(line.text,3,line.length);
    if(!tab){
        panel_line(dst,line,PANEL_INSET,y,width,0,24,label_color);
        return;
    }
    int first=(int)(tab-line.text);
    panel_line(dst,(PanelLine){line.text,first},PANEL_INSET,y,split-12,0,24,label_color);
    panel_line(dst,(PanelLine){tab+1,line.length-first-1},PANEL_INSET+split,y,width-split,2,24,value_color);
}

static void panel_paint(PanelPixels dst,const PanelLayout *panel,int portrait,u32 roster){
    const u32 accent=0xfff0bb82,primary=0xfff0eee8,secondary=0xffb3c0cb,rule=0xff354351;
    panel_rect(dst,0,0,PANEL_W,panel->height,rule);
    panel_rect(dst,1,1,PANEL_W-2,panel->height-2,0xff141c26);
    panel_rect(dst,1,1,PANEL_W-2,PANEL_HEADER-1,0xff1b2632);
    panel_rect(dst,0,PANEL_HEADER-1,PANEL_W,1,rule);
    panel_rect(dst,PANEL_INSET,0,48,3,accent);
    PanelLine heading=panel->heading;
    if(memchr(heading.text,3,heading.length)){
        static const int edges[]={24,72,215,359,503,552};
        const u8 *label=heading.text,*end=label+heading.length;
        for(int i=0;i<5 && label<end;i++){
            const u8 *stop=memchr(label,3,end-label);
            if(!stop) stop=end;
            int active=*label==0x65,x=edges[i],width=edges[i+1]-x;
            if(active){
                panel_rect(dst,x,9,width,32,0xff2b3a48);
                panel_rect(dst,x+10,39,width-20,2,accent);
                label++;
            }
            panel_line(dst,(PanelLine){label,(int)(stop-label)},x,13,width,1,24,active?accent:secondary);
            label=stop==end?end:stop+1;
        }
    }else panel_line(dst,heading,PANEL_INSET,9,PANEL_W-2*PANEL_INSET,0,32,primary);

    int top=PANEL_HEADER+8;
    if(portrait>=0){
        panel_preview(dst,portrait);
        if(panel->count){
            PanelLine row=panel_trim_label(panel->rows[0]);
            const u8 *tab=memchr(row.text,3,row.length);
            int trait=panel->count>1,show_index=tab && !roster;
            int text_h=32+28*trait+26*show_index;
            int x=PANEL_INSET+PICKER_W+24,y=top+(PICKER_H-text_h)/2,room=PANEL_W-PANEL_INSET-x;
            int name_len=tab?(int)(tab-row.text):row.length;
            panel_line(dst,(PanelLine){row.text,name_len},x,y,room,0,32,primary);
            if(trait) panel_line(dst,panel->rows[1],x,y+36,room,0,22,accent);
            if(show_index) panel_line(dst,(PanelLine){tab+1,row.length-name_len-1},x,y+36+28*trait,room,0,20,secondary);
        }
        top+=PICKER_H;
        if(roster){
            enum { TILE=56, GAP=8, FACE=46 };
            int count=0;
            for(u32 picks=roster;picks;picks>>=4) count++;
            int left=(PANEL_W-count*(TILE+GAP)+GAP)/2,selected=kh_arena_fighter_portrait(portrait);
            for(;roster;roster>>=4,left+=TILE+GAP){
                int face=(int)(roster&15)-1;
                u32 matte=face==selected?0xff354351:0xff202c3a;
                int y=top+8,border=face==selected?2:1;
                panel_rect(dst,left,y,TILE,TILE,face==selected?accent:rule);
                panel_rect(dst,left+border,y+border,TILE-2*border,TILE-2*border,matte);
                u8 rgba[ARENA_FACE_BYTES];
                if(kh_rmc_arena_face(face,ARENA_FACE_NEUTRAL,rgba))
                    panel_face_tile(dst,left+(TILE-FACE)/2,y+(TILE-FACE)/2,FACE,matte,rgba,ARENA_FACE);
            }
            top+=PICKER_STRIP;
        }
    }else for(int i=0;i<panel->count;i++,top+=PANEL_ROW){
        PanelLine row=panel->rows[i];
        if(*row.text==0x65){
            panel_rect(dst,12,top,PANEL_W-24,PANEL_ROW,0xff293744);
            panel_rect(dst,12,top,3,PANEL_ROW,accent);
        }else if(i) panel_rect(dst,PANEL_INSET,top,PANEL_W-2*PANEL_INSET,1,0xff212d3a);
        panel_columns(dst,panel_trim_label(row),top+2,primary,*row.text==0x65?accent:secondary);
    }
    if(panel->foot_count){
        top+=8;
        panel_rect(dst,1,top,PANEL_W-2,panel->height-top-1,0xff101721);
        panel_rect(dst,1,top,PANEL_W-2,1,rule);
        for(int i=0;i<panel->foot_count;i++)
            panel_columns(dst,panel->footer[i],top+5+i*PANEL_ROW,secondary,secondary);
    }
}
