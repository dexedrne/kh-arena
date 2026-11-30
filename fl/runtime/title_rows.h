#pragma once
#include <stdint.h>
#include <string.h>
/* lane T-title-cheats round 3: the title layout's own rows and label atlas (no game data in the format itself: pure code). */
#define TITLE_ATLAS_W 256
#define TITLE_ATLAS_H 256
struct title_box { int x0,y0,x1,y1; };
static const struct title_box title_cheats_letters[6]={{39,138,51,152},{20,85,34,99},{39,85,50,99},{55,85,68,99},{2,85,15,99},{2,114,10,127}};
static const struct title_box title_theater_band={0,84,131,101};
static int title_atlas_ink(const uint8_t *px,int x0,int y0,int x1,int y1){
    int n=0;
    for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){
        const uint8_t *p=px+4*((size_t)y*TITLE_ATLAS_W+(size_t)x);
        if(p[3]>8 && (int)p[0]+p[1]+p[2]>60) n++;
    }
    return n;
}
/* Write CHEATS over the THEATER word of the title label atlas (256x256 RGBA), composed from letters of this same atlas (C of
 * BACK, H/E/A/T of THEATER, S of SQUARE ENIX).  The row sprites are exchanged separately below, so the BACK sprite keeps its own
 * word (the third row) and this THEATER sprite becomes the fourth row's, reading CHEATS.  Returns 1 when it wrote, 0 when the
 * buffer is not that atlas or the word is already written (a file read twice changes nothing).  Pure: no globals, no game memory. */
static int kh_title_cheats_word(uint8_t *px,int w,int h){
    if(!px || w!=TITLE_ATLAS_W || h!=TITLE_ATLAS_H) return 0;
    /* the native THEATER's last letter (R at x 106..119) is where CHEATS (x 2..98) never reaches: ink there means the native
     * word, no ink means it is already written or not this atlas at all */
    if(title_atlas_ink(px,106,85,119,99)<4) return 0;
    for(int i=0;i<6;i++){ const struct title_box *l=&title_cheats_letters[i];
        if(title_atlas_ink(px,l->x0,l->y0,l->x1,l->y1)<4) return 0; }
    uint8_t copy[6][16*16*4]; int cw[6],ch[6];
    for(int i=0;i<6;i++){ const struct title_box *l=&title_cheats_letters[i];
        cw[i]=l->x1-l->x0; ch[i]=l->y1-l->y0;
        for(int y=0;y<ch[i];y++) memcpy(copy[i]+4*(size_t)y*cw[i],px+4*((size_t)(l->y0+y)*TITLE_ATLAS_W+(size_t)l->x0),4*(size_t)cw[i]);
    }
    for(int y=title_theater_band.y0;y<title_theater_band.y1;y++)
        for(int x=title_theater_band.x0;x<title_theater_band.x1;x++) memset(px+4*((size_t)y*TITLE_ATLAS_W+(size_t)x),0,4);
    int x=2;
    for(int i=0;i<6;i++){ int top=99-ch[i];                                  /* one baseline: the THEATER row's bottom */
        for(int y=0;y<ch[i];y++) memcpy(px+4*((size_t)(top+y)*TITLE_ATLAS_W+(size_t)x),copy[i]+4*(size_t)y*cw[i],4*(size_t)cw[i]);
        x+=cw[i]+5;
    }
    return 1;
}
static uint32_t settings_le32(const uint8_t *p){ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static void settings_st32(uint8_t *p,uint32_t v){ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }
/* the seven property runs of the game's four-row set: {third row's property, fourth row's property} and the two word parts */
static const struct { int third,fourth; uint32_t third_part,fourth_part; } title_four_rows[7]={
    {10,11,0xf,0x10}, {15,16,0xf,0x10}, {20,21,0xf,0x10}, {45,46,0x13,0x14},
    {66,67,0xb,0xc}, {91,92,0x13,0x14}, {102,103,0xf,0x10} };
/* The title layout file as the game reads it (BAR/IMGZ/IMGD): rewrite texture 8 (the label atlas) with BACK / CHEATS and exchange
 * the third and fourth row sprites of every four-row run, so the set reads NEW GAME / LOAD / BACK / CHEATS on the game's own row
 * graphics. A return value of 2 means every required part was rewritten. */
static int title_rewrite_layout(uint8_t *file,int n){
    if(!file || n<64 || memcmp(file,"BAR\1",4) || settings_le32(file+24)!=48) return 0;
    uint32_t imgz=settings_le32(file+40);
    if(imgz<48 || imgz>=(uint32_t)n || (uint32_t)n-imgz<16+9*8 || memcmp(file+imgz,"IMGZ",4)) return 0;
    if(settings_le32(file+imgz+12)<9) return 0;
    uint32_t off=settings_le32(file+imgz+16+8*8), size=settings_le32(file+imgz+20+8*8);
    if(off>=(uint32_t)n || imgz>(uint32_t)n-off || size<64+TITLE_ATLAS_W*TITLE_ATLAS_H*4 || (uint32_t)n-(imgz+off)<size) return 0;
    uint8_t *t=file+imgz+off;
    if(memcmp(t,"IMGD",4) || settings_le32(t+8)!=64 || settings_le32(t+12)!=TITLE_ATLAS_W*TITLE_ATLAS_H*4 ||
       settings_le32(t+20)!=0 || settings_le32(t+28)!=0x01000100u) return 0;

    /* the layout's property table (LAYD at file+48, its length at file+28): swap the two row sprites of every four-row run */
    uint32_t laylen=settings_le32(file+28);
    uint8_t *lay=file+48;
    if(laylen<64 || imgz-48<laylen || memcmp(lay,"LAYD",4)) return 0;
    uint32_t nprop=settings_le32(lay+8), poff=settings_le32(lay+12);
    if(nprop!=105 || poff!=32 || (uint64_t)poff+24ull*nprop>(uint64_t)laylen) return 0;
    for(int i=0;i<7;i++){
        uint8_t *a=lay+poff+24*title_four_rows[i].third, *b=a+24;
        if(settings_le32(a+8)!=title_four_rows[i].third_part || settings_le32(b+8)!=title_four_rows[i].fourth_part ||
           settings_le32(a+20)!=364 || settings_le32(b+20)!=392) return 0;
    }
    uint32_t groups=settings_le32(lay+20);
    if(groups!=0x9f8 || settings_le32(lay+16)!=20 || (uint64_t)groups+400>laylen ||
       settings_le32(lay+poff+22*24+8)!=4 || settings_le32(lay+poff+104*24+8)!=5) return 0;
    static const uint16_t first[]={0,4,8,13,18,23,24,25,26,29,30,39,49,59,70,76,85,95,96,100,105};
    for(unsigned i=0;i<20;i++){
        uint32_t expected=first[i] | ((uint32_t)(first[i+1]-first[i])<<16);
        if(settings_le32(lay+groups+20*i)!=expected) return 0;
    }
    if(!kh_title_cheats_word(t+64,TITLE_ATLAS_W,TITLE_ATLAS_H)) return 0;
    for(int i=0;i<7;i++){
        uint8_t *a=lay+poff+24*title_four_rows[i].third;
        settings_st32(a+8,title_four_rows[i].fourth_part);
        settings_st32(a+32,title_four_rows[i].third_part);
    }
    /* The cursor has a second, bright copy of the selected word. */
    settings_st32(lay+poff+22*24+8,5);
    settings_st32(lay+poff+104*24+8,4);
    /* Reveal and dismissal have their own stock three/four-row group pairs. */
    const int transitions[]={10,12,15};
    for(unsigned i=0;i<sizeof transitions/sizeof *transitions;i++){
        uint8_t *group=lay+groups+20*transitions[i];
        memcpy(group,group+20,4);
    }
    /* Keep stock no-Theater group IDs for the first three cursor positions. */
    memcpy(lay+groups,lay+groups+2*20,4);
    memcpy(lay+groups+20,lay+groups+3*20,4);
    memcpy(lay+groups+18*20,lay+groups+4*20,4);
    return 2;
}
