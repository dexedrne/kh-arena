static u64 form_attack_rows(KCtx *g,int current){
    u64 summon=rd64(g,GS_BASE+0x2ae55e8);
    if(!summon) return 0;
    u32 marker=rd32(g,summon);
    if(marker!=0x334d4650 && marker!=0x334d4750 && marker!=0x334d4850 && (current || marker!=0x334d4653)) return 0;
    u64 table=rd64(g,GS_BASE+0x2ae57b0);
    return table && rd32(g,table+4)==2713?table+130512:0;
}
static void form_attack(KCtx *g,u64 attack,u64 source,u64 actor){
    if(!actor || !source || !attack) return;
    u64 entry=rd64(g,actor+0x918);
    if(!entry || rd32(g,entry)-0xa10u>=14) return;
    if(source!=actor && source!=rd64(g,actor+0xd60) && source!=rd64(g,actor+0xd68)) return;
    u64 rows=form_attack_rows(g,1);
    if(!rows) return;
    u64 offset=rd64(g,attack+0x30)-(rows-130512+8);
    if(offset>=2713*48 || offset%48) return;
    u64 selected=rows+offset;
    wr64(g,attack+0x30,offset && rd8(g,selected+37)==2?selected-48:selected);
}
static u64 form_variant(KCtx *g,u64 row,int hit){
    u64 rows=form_attack_rows(g,0);
    if(!rows || row-rows>=2713*48 || (row-rows)%48) return 0;
    u64 best=row;
    for(u64 p=row+48;p<rows+2713*48;p+=48){
        if(rd16(g,p+2)!=rd16(g,row+2) || rd8(g,p+1)!=rd8(g,row+1) || rd8(g,p)>hit) break;
        if(!rd8(g,p+37) || rd8(g,p+37)==1+((hit-rd8(g,p))&1)) best=p;
    }
    return best;
}
void orig_f_3cf830(KCtx *);
void f_3cf830(KCtx *g){
    u64 attack=A0(g),source=A1(g);
    orig_f_3cf830(g);
    form_attack(g,attack,source,rd64(g,GS_BASE+0x2a11100));
}

/* Older NMC saves can have an empty offhand on a retail dual-wield form. */
void orig_f_3e0cc0(KCtx *);
void f_3e0cc0(KCtx *g){
    u64 row=A0(g),hand=A1(g);
    orig_f_3e0cc0(g);
    if(KH_RAX(g) || hand!=1 || rd32(g,row)-0xa10u>=14) return;
    unsigned form=rd8(g,row+0x57);
    if(form==1 || form==4 || form==5){
        KCtx ctx=*g;
        KH_RAX(g)=kh_call(&ctx,GS_BASE+0x3e0cc0,row,0,0,0);
    }
}
