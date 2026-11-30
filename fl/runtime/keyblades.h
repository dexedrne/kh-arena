#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Offsets relative to the ordinary KH2 save, matching f_3a14e0, f_3a1410,
 * f_3c4720 and the count-byte branch of f_3c3fe0. */
enum { KB_PARTY=0x24f0, KB_FORMS=KB_PARTY+0xe04, KB_BAG=0x3580, KB_SLOTS=0x140 };
typedef struct { uint16_t item[5]; int starting; } BladeMemory;

static uint16_t blade_word(const void *p) {
    uint16_t n;
    memcpy(&n,p,sizeof n);
    return n;
}

static int blade_slot(const unsigned char *table,unsigned id) {
    if (!table || !id) return -1;
    int32_t count;
    memcpy(&count,table+4,4);
    if (count<=0 || count>65536) return -1;
    for (int i=0;i<count;i++) {
        const unsigned char *r=table+8+24*i;
        if (blade_word(r)!=id) continue;
        int slot=blade_word(r+18);
        return r[2]==2 && !(r[3]&1) && slot<KB_SLOTS ? slot : -1;
    }
    return -1;
}

static int blade_in_other_slot(const unsigned char *save,unsigned id) {
    /* f_3a14e0 party stride, both weapon words from f_3a1780.
     * Thirteen party records end at the ten form records (f_3a1410). */
    for (int i=0;i<13;i++) {
        const unsigned char *p=save+KB_PARTY+0x114*i;
        if ((i && blade_word(p)==id) || blade_word(p+2)==id) return 1;
    }
    for (int i=0;i<10;i++)
        if (blade_word(save+KB_FORMS+i*0x38)==id) return 1;
    return 0;
}

typedef struct {
    uint16_t old, want;
    int oldslot, slot;
} BladeSwap;

/* Validate before the appearance is bound. A failed model bind then needs no rollback. */
static int blade_prepare(BladeSwap *swap,const BladeMemory *m,const unsigned char *save,
                         const unsigned char *table,int to,uint16_t fallback) {
    if ((unsigned)to>5) return 0;
    swap->old=blade_word(save+KB_PARTY);
    swap->oldslot=blade_slot(table,swap->old);
    if (swap->oldslot<0 || blade_word(save+0x3fea)) return 0; /* script loan, f_3a1600 */
    swap->want=to<5 && m->item[to] ? m->item[to] : fallback;
    swap->slot=blade_slot(table,swap->want);
    if (swap->slot<0 && swap->want!=fallback) {
        swap->want=fallback;
        swap->slot=blade_slot(table,fallback);
    }
    if (swap->slot<0 || swap->old==swap->want) { swap->want=swap->old; return 1; }
    return swap->oldslot!=swap->slot && save[KB_BAG+swap->oldslot]<99 &&
           (save[KB_BAG+swap->slot] || !blade_in_other_slot(save,swap->want));
}

/* The caller grants one with f_3c3f00 before committing a missing blade. */
static void blade_commit(BladeMemory *m,unsigned char *save,int from,const BladeSwap *swap) {
    if (swap->old!=swap->want) {
        save[KB_BAG+swap->slot]--;
        save[KB_BAG+swap->oldslot]++;
        memcpy(save+KB_PARTY,&swap->want,2);
    }
    if ((unsigned)from<5) m->item[from]=swap->old;
    m->starting=0;
}

/* Bind each slot's settings to the serialized bytes so stale records are ignored.
 * CRC and the portrait byte can be refreshed by the save-row formatter. */
static uint64_t blade_save_key(const unsigned char *save) {
    uint64_t h=UINT64_C(14695981039346656037);
    for (int i=12;i<0x10fc0;i++)
        if (i!=0x419c) h=(h^save[i])*UINT64_C(1099511628211);
    return h;
}

static int blade_record(FILE *f,BladeMemory *m,int load) {
    uint16_t record[7]={0x4b31};
    if (!load) {
        record[1]=(uint16_t)m->starting;
        memcpy(record+2,m->item,sizeof m->item);
        return fwrite(record,1,sizeof record,f)==sizeof record;
    }
    if (fread(record,1,sizeof record,f)!=sizeof record || fgetc(f)!=EOF || ferror(f) ||
        record[0]!=0x4b31 || record[1]>1) return 0;
    memcpy(m->item,record+2,sizeof m->item);
    m->starting=record[1];
    return 1;
}
