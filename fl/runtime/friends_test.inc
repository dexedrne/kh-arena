/* Private-data integration fixture, selected only by KHNMC_SELFTEST_ONLY=friends. */
static u64 friends_fixture_bar(KCtx *g,const char *name){
    char path[4096];
    snprintf(path,sizeof path,"%s/obj/%s.mset",getenv("KHNMC_DATA")?:"",name);
    FILE *f=fopen(path,"rb");
    if(!f || fseek(f,0,SEEK_END)) kh_fatal(g,"Friends fixture missing %s",path);
    long size=ftell(f);
    if(size<=0 || size>8*1024*1024) kh_fatal(g,"Friends fixture size");
    rewind(f);
    u64 bar=ga_alloc(size,128);
    if(!bar || fread(hp(g,bar),1,size,f)!=(size_t)size) kh_fatal(g,"Friends fixture read");
    fclose(f);
    kh_call(g,GS_BASE+0x3a64f0,bar,0,0,0);
    kh_call(g,GS_BASE+0x3a6840,bar,0,0,0);
    return bar;
}
int kh_friends_selftest(KCtx *g){
#define VERIFY(x) do { if(!(x)) kh_fatal(g,"Friends fixture failed: %s",#x); } while(0)
    /* The selftest enters before the game CRT initializes its object-id table. */
    wr32(g,GS_BASE+0x2b0d920,0x80000000u);
    memset(hp(g,GS_BASE+0x2b0d720),0xff,64*8);
    char dir[KH_TMP_MAX],conf[KH_TMP_MAX+16];
    kh_tmp_path(dir,sizeof dir,"friends-conf-XXXXXX");
    VERIFY(mkdtemp(dir));
    for(int value=1;value>=0;value--){
        VERIFY(!save_option(dir,"KHNMC_FRIENDS_MODE",value?"1":"0"));
        unsetenv("KHNMC_FRIENDS_MODE");
        snprintf(conf,sizeof conf,"%s/khnmc.conf",dir);
        FILE *in=fopen(conf,"r"); VERIFY(in); read_saved_options(in,conf);
        VERIFY(getenv("KHNMC_FRIENDS_MODE") && atoi(getenv("KHNMC_FRIENDS_MODE"))==value);
    }
    snprintf(conf,sizeof conf,"%s/khnmc.conf",dir);
    unlink(conf); rmdir(dir);
    fprintf(stderr,"Friends PASS phone config persisted on and off\n");
    u64 a=ga_calloc(1,4096),w=ga_calloc(1,4096),e=ga_calloc(1,96),t=ga_calloc(1,512);
    u64 body=friends_fixture_bar(g,"P_EX100"),weapon=friends_fixture_bar(g,"W_EX010");
    wr64(g,a+0x918,e); memcpy(hp(g,e+40),"P_EX100.mset",13); wr16(g,e+78,1);
    wr64(g,a+0x930,body); wr64(g,a+0x158,body); wr64(g,w+0x158,weapon);
    wr64(g,a+0xd60,w); wr64(g,w+0xbf8,a); wr64(g,GS_BASE+0x2ae57b8,t);
    wr32(g,t+12,288); wr64(g,a+0xd50,t+288);
    VERIFY(!friends_enabled && friends_bind(g,a,friends_wants(g,KH_LOOK_XION),1) && !friends_pack);
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","1") && friends_wants(g,KH_LOOK_XION) && friends_wants(g,KH_LOOK_HOODED) && !friends_wants(g,KH_LOOK_AXEL));
    u64 old=kh_call(g,GS_BASE+0x40d7a0,body,760,0,0);
    VERIFY(old && rd32(g,old)==0x01524142);
    VERIFY(friends_bind(g,a,friends_wants(g,KH_LOOK_XION),0) && rd64(g,a+0x158)==body);
    extern void kh_route_state_test_set_field_cmds(u64);
    extern void kh_settings_frame(KCtx *,uint64_t);
    memcpy(hp(g,e+8),"P_EX100",8);
    wr32(g,a+8,kh_call(g,GS_BASE+0x4ad240,e,0,0,0));
    wr64(g,a+0x5c0,GS_BASE+0x2a17290);wr32(g,GS_BASE+0x2a17290,100);
    wr64(g,GS_BASE+0x2a11100,a);wr8(g,GS_BASE+0x717008,2);
    kh_route_state_test_set_field_cmds(1);kh_look_set(g,KH_LOOK_XION);
    wr32(g,GS_BASE+0x2a11404,1);
    kh_settings_frame(g,1); VERIFY(rd64(g,a+0x158)==body);
    u64 save=GS_BASE+0x9a98b0;
    wr32(g,save+0x2498,3); wr32(g,save+0x419c,KH_FRIENDS_MARK|(KH_LOOK_XION<<9));
    wr32(g,a+12,kh_call(g,GS_BASE+0x4ad240,GS_BASE+0x750950,0,0,0));
    wr32(g,a+0x180,155);
    kh_settings_frame(g,1); VERIFY(rd64(g,a+0x158)==body);
    wr32(g,a+0x180,0);
    kh_settings_frame(g,1); VERIFY(rd64(g,a+0x158)!=body);
    u64 shared_body=rd64(g,a+0x158), shared_weapon=rd64(g,w+0x158), shared_actions=rd64(g,a+0xd50);
    VERIFY(friends_bind(g,a,0,1));
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","0"));
    int fighter=mp.fighter, coop=mp.coop;
    mp_session=1; mp.coop=0; mp.fighter=1; /* Xion */
    kh_settings_frame(g,1);
    VERIFY(rd64(g,a+0x158)==shared_body && rd64(g,w+0x158)==shared_weapon && rd64(g,a+0xd50)==shared_actions);
    VERIFY(!kh_player_blocks_drive(g));
    mp.fighter=MP_KAIRI; VERIFY(kh_player_blocks_drive(g));
    mp.fighter=MP_RIKU; VERIFY(kh_player_blocks_drive(g));
    mp_session=mp_seen_field=0; mp.coop=coop; mp.fighter=fighter;
    kh_look_set(g,KH_LOOK_KAIRI); VERIFY(kh_player_blocks_drive(g));
    kh_look_set(g,KH_LOOK_XION); VERIFY(!kh_player_blocks_drive(g));
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","1"));
    fprintf(stderr,"Friends PASS campaign and Arena combat bind the same Xion body, weapon and actions; Kairi Drive stays disabled\n");
    wr32(g,save+0x2498,0); wr32(g,save+0x419c,0);
    wr32(g,GS_BASE+0x2a11404,0);
    VERIFY(!look_blocked(g,0));
    kh_settings_frame(g,2);
    VERIFY(rd64(g,a+0x930)==body && rd64(g,w+0x158)==friends_pack+FRIEND_WEAPON);
    u64 active=rd64(g,a+0x158);
    u64 clip=kh_call(g,GS_BASE+0x40d7a0,active,764,0,0);
    VERIFY(clip>=active && clip<friends_pack+FRIEND_WEAPON && rd32(g,clip)==0x01524142);
    u64 motion=kh_call(g,GS_BASE+0x3c78b0,0,clip,0,0);
    VERIFY(motion>=clip && motion<friends_pack+FRIEND_WEAPON);
    VERIFY(rd64(g,a+0xd50)==friends_pack+FRIEND_ACTIONS+rd32(g,friends_pack+FRIEND_ACTIONS+12));
    /* Use the lifted constructor, imported bsearch, and live attack row field. */
    u64 attacks=ga_calloc(1,8+2713*48),atk=ga_calloc(1,512);
    wr32(g,attacks+4,2713);
    memcpy(hp(g,attacks+8),hp(g,friends_pack+FRIEND_ATTACKS),2713*48);
    wr64(g,GS_BASE+0x2ae57b0,attacks); wr64(g,GS_BASE+0x2a11100,a);
    wr8(g,attacks+8+760*48+37,0); wr8(g,attacks+8+761*48+37,0);
    VERIFY(friends_attack(g,attacks+8+761*48,w,a)==friends_pack+FRIEND_ATTACKS+760*48);
    unsigned id=rd16(g,attacks+10),sub=rd8(g,attacks+9);
    u64 global=kh_call(g,GS_BASE+0x3eafc0,id,sub,0,0);
    VERIFY(global>=attacks+8 && global<attacks+8+2713*48);
    kh_call5(g,GS_BASE+0x3cf830,atk,a,0,id,sub);
    VERIFY(rd64(g,atk+0x30)==friends_pack+FRIEND_ATTACKS+global-attacks-8);
    VERIFY(kh_call(g,GS_BASE+0x3eb230,rd64(g,atk+0x30),0,0,0)>=friends_pack+FRIEND_ATTACKS);
    kh_call5(g,GS_BASE+0x3cf830,atk,w,0,id,sub);
    VERIFY(rd64(g,atk+0x30)!=global);
    kh_call5(g,GS_BASE+0x3cf830,atk,ga_calloc(1,4096),0,id,sub);
    VERIFY(rd64(g,atk+0x30)==global);
    fprintf(stderr,"Friends PASS lifted attack constructor uses private row for player/weapon and global row for another source\n");
    kh_look_set(g,KH_LOOK_ROXAS); kh_settings_frame(g,3);
    VERIFY(rd64(g,a+0x158)==body && rd64(g,w+0x158)==weapon && rd64(g,a+0xd50)==t+288);
    VERIFY(kh_call(g,GS_BASE+0x40d7a0,body,760,0,0)==old && rd32(g,clip)==0x01524142);
    fprintf(stderr,"Friends PASS lifted motion reader: NMC slot 760=%llx retail slot 764=%llx retained after restore; weapon and action set round trip\n",(unsigned long long)old,(unsigned long long)clip);
    kh_look_set(g,KH_LOOK_HOODED); kh_settings_frame(g,4); VERIFY(rd64(g,a+0x158)==active);
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","0"));kh_settings_frame(g,5); VERIFY(rd64(g,a+0x158)==body);
    fprintf(stderr,"Friends PASS production settings frames: battle held, Xion bound, Roxas restored, hooded Xion bound, disable restored\n");
    /* Use the installed global ATKP, including its variant flags. */
    char battle_path[4096];
    snprintf(battle_path,sizeof battle_path,"%s/00battle.bin",getenv("KHNMC_DATA"));
    FILE *battle=fopen(battle_path,"rb"); VERIFY(battle);
    u32 hdr[4],rec[4]; VERIFY(fread(hdr,sizeof hdr,1,battle)==1 && hdr[0]==0x01524142);
    int found=0;
    for(unsigned i=0;i<hdr[1];i++){
        VERIFY(fread(rec,sizeof rec,1,battle)==1);
        if(!memcmp(rec+1,"atkp",4)){
            VERIFY(rec[3]>=8+2713*48 && !fseek(battle,rec[2],SEEK_SET));
            VERIFY(fread(hp(g,attacks),8+2713*48,1,battle)==1);
            found=1; break;
        }
    }
    fclose(battle); VERIFY(found && rd32(g,attacks+4)==2713);
    kh_look_set(g,KH_LOOK_AXEL);
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","1"));
    kh_settings_frame(g,6);
    VERIFY(axel_pack && rd64(g,a+0x160)==axel_bar(g,0) && rd64(g,w+0x160)==axel_bar(g,2));
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","0"));
    axel_frame(g,a,0);
    mp_session=1; mp.coop=0; mp.fighter=2; /* Axel */
    kh_settings_frame(g,6);
    VERIFY(rd64(g,a+0x160)==axel_bar(g,0) && rd64(g,w+0x160)==axel_bar(g,2));
    mp_session=mp_seen_field=0; mp.coop=coop; mp.fighter=fighter;
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","1"));
    wr64(g,a+0x168,a);
    wr64(g,w+0x168,w);
    static const int axel_combo_variants[][2]={{612,608},{620,616},{736,732}};
    for(int i=0;i<2;i++){
        u64 ctrl=(i?w:a)+0x158,overlay=rd64(g,ctrl+8);
        for(unsigned j=0;j<sizeof axel_combo_variants/sizeof *axel_combo_variants;j++){
            int slot=axel_combo_variants[j][0],donor=axel_combo_variants[j][1];
            u64 clip=kh_call(g,GS_BASE+0x40d7a0,overlay,donor,0,0);
            u64 motion=kh_call(g,GS_BASE+0x3c78b0,0,clip,0,0);
            VERIFY(motion && kh_call(g,GS_BASE+0x3c7a00,ctrl,slot/4,0,0)==motion);
        }
    }
    const int lea_actions[]={224,228,232,688,692};
    for(unsigned i=0;i<sizeof(lea_actions)/sizeof(*lea_actions);i++){
        int slot=lea_actions[i];
        u64 anb=kh_call(g,GS_BASE+0x40d7a0,axel_bar(g,0),slot,0,0);
        u64 m=kh_call(g,GS_BASE+0x3c78b0,0,anb,0,0);
        VERIFY(m>axel_pack && m<axel_pack+AXEL_SIZE && rd32(g,m+160)==229);
        VERIFY(kh_call(g,GS_BASE+0x3c7a00,a+0x158,slot/4,0,0)==m);
        fprintf(stderr,"Lea base action %d resolves %u samples\n",slot,rd32(g,m+180));
    }
    u64 left=ga_calloc(1,4096);
    wr64(g,a+0xd68,left);wr64(g,left+0xbf8,a);
    wr64(g,a+0x158,friends_fixture_bar(g,"P_EX100_KH1F"));
    wr64(g,w+0x158,friends_fixture_bar(g,"W_EX010_KH1F"));
    wr64(g,left+0x158,friends_fixture_bar(g,"W_EX010_KH1F_L"));
    memcpy(hp(g,e+40),"P_EX100_KH1F.mset",18);wr16(g,e+78,66);
    wr32(g,GS_BASE+0x2a11404,1);
    kh_settings_frame(g,7);
    u64 owners[3]={a,w,left};
    int tracks[3]={1,3,4},slots[]={604,608,616,724,732,884,992,728};
    for(int j=0;j<3;j++){
        u64 ctrl=owners[j]+0x158, overlay=rd64(g,ctrl+8);
        VERIFY(overlay==axel_bar(g,tracks[j]));
        wr64(g,ctrl+16,owners[j]);
        for(int k=0;k<8;k++){
            u64 anb=kh_call(g,GS_BASE+0x40d7a0,overlay,slots[k],0,0);
            u64 m=kh_call(g,GS_BASE+0x3c78b0,0,anb,0,0);
            VERIFY(m>axel_pack && m<axel_pack+AXEL_SIZE && rd32(g,m+144)==1);
            VERIFY(rd32(g,m+160)==(j?12:229));
            VERIFY(kh_call(g,GS_BASE+0x3c7a00,ctrl,slots[k]/4,0,0)==m);
            /* Call the relocated raw motion vtable as the native controller does. */
            u64 vtable=rd64(g,m);
            VERIFY(vtable>=GS_BASE && vtable<GS_BASE+IMG_SIZE);
            VERIFY(kh_call(g,rd64(g,vtable+8),m,0,0,0)==rd32(g,m+176));
            wr64(g,ctrl+0x18,m);
            u64 tr_entry=kh_call(g,GS_BASE+0x3a6420,anb,16,0,0);
            VERIFY(tr_entry);
            u64 tr=kh_call(g,GS_BASE+0x4ad270,rd32(g,tr_entry+8),0,0,0),p=tr+4;
            int hits=0;
            for(int n=0;n<rd8(g,tr);n++){
                int kind=rd8(g,p+4),count=rd8(g,p+5);
                if(kind==10 || kind==33){
                    unsigned id=rd16(g,p+6);
                    kh_call5(g,GS_BASE+0x3cf830,atk,owners[j],0,id,0);
                    u64 row=rd64(g,atk+0x30);
                    u64 retail_rows=axel_pack+AXEL_SIZE-2713*48;
                    VERIFY(row>=retail_rows && row<retail_rows+2713*48 && rd16(g,row+2)==id);
                    if(id==432) VERIFY(rd16(g,row+6)==25);
                    u64 variant=kh_call(g,GS_BASE+0x3eb230,row,1,0,0);
                    VERIFY(variant>=row && variant<retail_rows+2713*48 && rd16(g,variant+2)==id);
                    fprintf(stderr,"Axel hit slot=%d track=%d ticks=%d..%d id=%u group=%u ATKP row=%llu\n",
                        slots[k],tracks[j],rd16(g,p),rd16(g,p+2),id,rd16(g,p+8),(unsigned long long)((row-retail_rows)/48));
                    hits++;
                }
                p+=6+2*count;
            }
            static const int expected_hits[3][8]={{0,0,0,1,0,1,1,0},{1,1,3,0,1,0,2,1},{1,0,2,0,1,0,2,0}};
            VERIFY(hits==expected_hits[j][k]);
            fprintf(stderr,"Axel motion slot=%d track=%d bones=%u samples=%u resolved windows=%d\n",
                slots[k],tracks[j],rd32(g,m+160),rd32(g,m+180),hits);
        }
        wr64(g,ctrl+0x18,body);
        kh_call5(g,GS_BASE+0x3cf830,atk,owners[j],0,432,0);
        u64 native_row=rd64(g,atk+0x30);
        VERIFY(native_row>=attacks+8 && native_row<attacks+8+2713*48 && rd16(g,native_row+6)==250);
        /* Air2 is supplied by Lea on all three Limit tracks. */
        u64 original=kh_call(g,GS_BASE+0x40d7a0,overlay,728,0,0);
        VERIFY(original && kh_call(g,GS_BASE+0x3c7a00,ctrl,182,0,0)==kh_call(g,GS_BASE+0x3c78b0,0,original,0,0));
    }
    wr64(g,left+0x160,weapon);
    kh_settings_frame(g,8);
    VERIFY(!rd64(g,a+0x160) && !rd64(g,w+0x160) && rd64(g,left+0x160)==weapon);
    wr64(g,left+0x160,0);kh_settings_frame(g,9);
    VERIFY(rd64(g,a+0x160)==axel_bar(g,1));
    VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","0"));kh_settings_frame(g,10);
    VERIFY(!rd64(g,a+0x160) && !rd64(g,w+0x160) && !rd64(g,left+0x160));
    fprintf(stderr,"Axel PASS base and in-battle Limit tracks, native fallback, foreign overlay and disable\n");
    memcpy(hp(g,e+40),"P_EX100.mset",13);wr16(g,e+78,1);
    wr64(g,a+0x158,body);wr64(g,w+0x158,weapon);wr64(g,a+0xd68,0);
    wr32(g,GS_BASE+0x2a11404,0);
    char combo_path[4096];
    if(kh_look_asset(KH_LOOK_KAIRI,"combo.bin",combo_path,sizeof combo_path)){
        kh_look_set(g,KH_LOOK_KAIRI);
        VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","1"));
        kh_settings_frame(g,11);
        VERIFY(kairi_combo);
        VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","0"));
        kairi_frame(g,a,0);
        mp_session=1; mp.coop=0; mp.fighter=MP_KAIRI;
        kh_settings_frame(g,11);
        VERIFY(rd64(g,a+0x160)==kairi_bar(g,0) && rd64(g,w+0x160)==kairi_bar(g,1));
        mp_session=mp_seen_field=0; mp.coop=coop; mp.fighter=fighter;
        VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","1"));
        const u64 owners[]={a,w};
        for(int track=0;track<2;track++){
            u64 ctrl=owners[track]+0x158,bar=kairi_bar(g,track);
            VERIFY(rd64(g,ctrl+8)==bar);
            const int slots[]={604,608,612,616,620,724,728,732,736};
            unsigned count=rd32(g,bar+4)>736?sizeof slots/sizeof *slots:4;
            for(unsigned i=0;i<count;i++){
                int slot=slots[i];
                u64 clip=kh_call(g,GS_BASE+0x40d7a0,bar,slot,0,0);
                u64 motion=kh_call(g,GS_BASE+0x3c78b0,0,clip,0,0);
                VERIFY(motion>=kairi_combo && motion<kairi_combo+KAIRI_COMBO_SIZE);
                VERIFY(kh_call(g,GS_BASE+0x3c7a00,ctrl,slot/4,0,0)==motion);
            }
        }
        VERIFY(kh_call(g,GS_BASE+0x3c7a00,a+0x158,191,0,0)==motion);
        wr64(g,a+0x160,weapon);
        kh_settings_frame(g,12);
        VERIFY(rd64(g,a+0x160)==weapon && !rd64(g,w+0x160));
        wr64(g,a+0x160,0);
        kh_settings_frame(g,13);
        kh_look_set(g,KH_LOOK_ROXAS);
        kh_settings_frame(g,14);
        VERIFY(rd64(g,a+0x158)==body && rd64(g,w+0x158)==weapon);
        VERIFY(!rd64(g,a+0x160) && !rd64(g,w+0x160));
        VERIFY(!kh_setting_set("KHNMC_FRIENDS_MODE","0"));
        fprintf(stderr,"Kairi PASS %s links resolved on body and weapon, stock fallback, foreign overlay and switch out\n",
                rd32(g,kairi_bar(g,0)+4)>736?"ground and air":"legacy ground");
    }
#undef VERIFY
    return 0;
}

/* Only the field/world queries are doubled. The real native row builder populates
 * the three lists consumed by the real field input routine. */
static u64 friends_field_calls(void *user,const struct kh_modb_call *call,int index){
    (void)index;
    KCtx *ctx=user;
    if(call->rva==0x3b0f20 && call->a[1]<KH_SWITCH_ROXAS){
        u64 list=call->a[0]; unsigned n=rd32(ctx,list+0x10);
        wr32(ctx,list+0x10,n+1); return list+0x14+n*12;
    }
    switch(call->rva){
    case 0x3b11d0: case 0x3b0f20: case 0x3b68b0: case 0x152380:
        return kh_call(ctx,GS_BASE+call->rva,call->a[0],call->a[1],call->a[2],call->a[3]);
    default: return 0;
    }
}
/* Standalone FAE host run, reuses the M1 actor and real retail motion pack. */
int kh_friends_campaign_selftest(KCtx *g){
#define CHECK(x) do{ if(!(x)) kh_fatal(g,"Friends campaign fixture line %d: %s",__LINE__,#x); }while(0)
    CHECK(!kh_friends_selftest(g));
    extern int kh_newgame_axel_selftest(KCtx *);
    extern void f_34caa0(KCtx *);
    extern void kh_settings_frame(KCtx *,uint64_t);
    CHECK(!kh_newgame_axel_selftest(g));
    KCtx ctx=*g;
    u64 save=GS_BASE+0x9a98b0,player=rd64(g,GS_BASE+0x2a11100);
    u64 item=0,cmd=0;
    const char *path=getenv("KHNMC_TEST_FRIENDS_SYSTEM");
    FILE *in=path?fopen(path,"rb"):NULL;
    CHECK(in && !fseek(in,0,SEEK_END)); long size=ftell(in);
    CHECK(size>32 && size<2*1024*1024); rewind(in);
    u64 bar=ga_alloc(size,16); CHECK(fread(hp(g,bar),1,size,in)==(size_t)size); fclose(in);
    for(unsigned i=0;i<rd32(g,bar+4);i++){
        u64 e=bar+16+16*i;
        CHECK(e+16<=bar+size && (u64)rd32(g,e+8)+rd32(g,e+12)<=(u64)size);
        if(!memcmp(hp(g,e+4),"cmd",4)) cmd=bar+rd32(g,e+8);
        if(!memcmp(hp(g,e+4),"item",4)) item=bar+rd32(g,e+8);
    }
    CHECK(cmd && item);
    wr64(g,GS_BASE+0x2a161e8,cmd); wr64(g,GS_BASE+0x2a25370,item);
    u64 plrp=ga_calloc(1,136); wr32(g,plrp+4,1); wr16(g,plrp+8,7);
    wr64(g,GS_BASE+0x2a253d0,plrp);
    u64 choice=GS_BASE+0xb1d810;
    kh_look_set(g,KH_LOOK_ROXAS);
    for(int row=0;row<3;row++){
        wr32(g,choice,row); kh_call(&ctx,GS_BASE+0x2b88c0,0,0,0,0);
        CHECK(rd32(g,save+0x2498)==(row?3:2) && kh_friends_campaign(g)==(row==2));
        CHECK(row!=2 || kh_look_enabled()==KH_LOOK_ROXAS);
    }
    CHECK(!friends_enabled && friends_wants(g,KH_LOOK_XION));
    fprintf(stderr,"FAE PASS native New Game commit: Critical=2, LTN=3, Friends=3 + Roxas; default-off preference independent\n");

    u64 menu=ga_calloc(1,0x1400),cursor=ga_calloc(1,64);
    wr64(g,GS_BASE+0xbeecc8,menu); wr64(g,GS_BASE+0xbeecd8,cursor);
    KCtx pick=*g; KH_RSP(&pick)-=0x108; wr64(g,KH_RSP(&pick),GS_BASE+0x35c817);
    A0(&pick)=menu; f_34caa0(&pick); CHECK(rd32(g,menu)==3);
    pick=*g; KH_RSP(&pick)-=0x108; wr64(g,KH_RSP(&pick),GS_BASE+0x35c817);
    A0(&pick)=menu; f_34caa0(&pick); CHECK(rd32(g,menu)==3);
    for(unsigned i=0;i<4;i++){
        unsigned row=i%3;
        CHECK(rd16(g,menu+4+6*row)==KH_SWITCH_ITEM+row);
        wr16(g,cursor,row+1); wr16(g,GS_BASE+0xbeec30+26*2,i);
        kh_call(&ctx,GS_BASE+0x35c6a0,0,0,0,0);
        CHECK(rd16(g,save+0x36f8+2*i)==KH_SWITCH_XION+row);
    }
    fprintf(stderr,"FAE PASS native Customize table/sort hook and lifted confirmation stored Xion, Axel, Cycle, Xion in all four slots\n");
    /* Synthetic renderer BARs and prebuilt spare instances as in a warmed field.
     * Real object-id encode/decode, resources, combat packs, inventory and request completion run below. */
    int looks[]={KH_LOOK_ROXAS,KH_LOOK_XION,KH_LOOK_AXEL,KH_LOOK_KAIRI};
    int kairi_ready=kh_look_switch_ready(KH_LOOK_KAIRI);
    u64 models[4],instances[4],motion=rd64(g,player+0x930),w=rd64(g,player+0xd60),native_hand=rd64(g,w+0x158);
    for(int i=0;i<3+kairi_ready;i++){
        u64 b=ga_calloc(1,64); models[i]=ga_calloc(1,64); instances[i]=ga_calloc(1,64);
        wr32(g,b+4,2); wr16(g,b+16,4); wr16(g,b+32,7);
        wr32(g,b+24,kh_call(&ctx,GS_BASE+0x4ad240,models[i],0,0,0));
        wr32(g,b+40,kh_call(&ctx,GS_BASE+0x4ad240,b,0,0,0));
        wr64(g,instances[i]+0x20,models[i]); strcpy(art[i].stem,"P_EX100");
        art[i].body=b; art[i].face=ga_calloc(1,32); art[i].mode=looks[i];
        if(i) idle[0].instance[i-1]=instances[i];
    }
    wr64(g,player+0x7b0,instances[0]); wr64(g,player+0xa88,models[0]);
    wr64(g,player+0x920,art[0].body); wr64(g,player+0x928,art[0].face);
    wr16(g,save+KB_PARTY,41); wr16(g,save+0x3fea,0);
    u64 fc=ga_calloc(1,0xd00),vt=ga_calloc(1,0x80),pad=ga_calloc(1,64);
    wr64(g,fc,vt); wr64(g,vt+32,GS_BASE+0x3f22e0); wr64(g,fc+0xae8,pad);
    wr32(g,player+0x6c8,0x80); wr64(g,player+0xdd0,fc);
    wr32(g,player+12,kh_call(&ctx,GS_BASE+0x4ad240,ga_calloc(1,64),0,0,0));
    unsigned ids[]={KH_SWITCH_AXEL,KH_SWITCH_XION,KH_SWITCH_AXEL,KH_SWITCH_CYCLE,KH_SWITCH_XION};
    int targets[]={2,1,2,kairi_ready?3:0,1};
    for(unsigned i=0;i<5;i++){
        int shortcut=i>=2;
        unsigned choice=shortcut?i-1:2-i;
        int target=targets[i];
        u64 list=fc+(shortcut?0x2a8:0x428);
        for(unsigned kind=0;kind<=12;kind++){
            u64 lst=fc+0x28+128*kind; wr32(g,lst,kind); wr64(g,lst+8,fc);
        }
        wr64(g,fc+0xae0,player);
        wr64(g,fc+0xaf0,fc+0x328); wr64(g,fc+0x9a8,fc+0xaf0);
        struct kh_modb_mock mock={.fake=friends_field_calls,.user=&ctx};
        kh_modb_sink=&mock; kh_call(&ctx,GS_BASE+0x3f29e0,fc,0,0,0); kh_modb_sink=NULL;
        CHECK(rd16(g,fc+0x328+0x16+2*12)==KH_SWITCH_MENU && rd8(g,fc+0x328+0x19+2*12)<4);
        CHECK(rd32(g,fc+0x428+0x10)==3 && rd16(g,fc+0x428+0x16+12)==KH_SWITCH_XION);
        if(shortcut){
            kh_call(&ctx,GS_BASE+0x3b2800,fc,5,0,0);
        }else{
            kh_call(&ctx,GS_BASE+0x3b1b80,fc+0x328,2,0,0);
            wr64(g,pad+8,4); kh_call(&ctx,GS_BASE+0x3b11e0,fc+0x328,0,0,0);
            kh_call(&ctx,GS_BASE+0x3b1b80,list,choice,0,0);
        }
        CHECK(rd64(g,rd64(g,fc+0x9a8))==list);
        CHECK(rd16(g,list+0x16+12*choice)==ids[i]);
        u64 keys=shortcut?rd64(g,GS_BASE+0x5c4ee0+8*choice):4;
        wr64(g,pad+8,keys); kh_call(&ctx,GS_BASE+0x3b11e0,list,0,0,0);
        CHECK(kh_settings_look()==looks[target]);
        kh_settings_frame(g,20+2*i); kh_settings_frame(g,21+2*i);
        CHECK(kh_look_enabled()==looks[target] && rd64(g,player+0xa88)==models[target]);
        int retail=target==1 || target==3;
        CHECK(rd64(g,player+0x158)==(retail?friends_pack+FRIEND_BODY:motion));
        CHECK(rd64(g,w+0x158)==(retail?friends_pack+FRIEND_WEAPON:native_hand));
        CHECK(rd16(g,save+KB_PARTY)==(retail?606:target==2?498:41));
        CHECK(rd64(g,player+0x160)==(target==2?axel_bar(g,0):target==3 && kairi_combo?kairi_bar(g,0):0));
        CHECK(rd64(g,w+0x160)==(target==2?axel_bar(g,2):target==3 && kairi_combo?kairi_bar(g,1):0));
        if(target==2){
            u64 ctrl=w+0x158;
            u64 clip=kh_call(&ctx,GS_BASE+0x3c7a00,ctrl,152,0,0);
            CHECK(clip>axel_pack && clip<axel_pack+AXEL_SIZE);
            wr64(g,ctrl+0x18,clip);
            u64 attack=ga_calloc(1,512);
            kh_call5(&ctx,GS_BASE+0x3cf830,attack,w,0,431,0);
            u64 row=rd64(g,attack+0x30);
            CHECK(row>=axel_pack+AXEL_SIZE-2713*48 && row<axel_pack+AXEL_SIZE && rd16(g,row+2)==431);
            fprintf(stderr,"FAE Axel ground link slot 608 resolves private attack 431\n");
        }
        CHECK(kh_friends_campaign(g));
        /* A held button has no trigger edge in the pad record. */
        wr64(g,pad+8,0); kh_call(&ctx,GS_BASE+0x3b11e0,list,0,0,0);
        CHECK(atomic_load(&look_request)<0);
        fprintf(stderr,"FAE PASS %s cmd=%x look=%d equipped=%u body/hand profile=%s\n",shortcut?"shortcut":"Party",ids[i],kh_look_enabled(),rd16(g,save+KB_PARTY),target==3?"Kairi":target==1?"retail":target==2?"Axel":"NMC");
    }
    wr32(g,player+0xde0,3); wr16(g,GS_BASE+0x9acdd4,3); /* the native saved form word */
    struct kh_modb_mock form_mock={.fake=friends_field_calls,.user=&ctx};
    kh_modb_sink=&form_mock; kh_call(&ctx,GS_BASE+0x3f29e0,fc,0,0,0); kh_modb_sink=NULL;
    CHECK(rd16(g,fc+0x2a8+0x16)==KH_SWITCH_XION && rd8(g,fc+0x2a8+0x19)==5);
    wr32(g,player+0xde0,0); wr16(g,GS_BASE+0x9acdd4,0);
    fprintf(stderr,"FAE PASS held input produced no new request; Limit Form shortcut retained switch ID and disabled the row\n");
    const char *battle_path=getenv("KHNMC_TEST_FRIENDS_BATTLE");
    if(battle_path){
        in=fopen(battle_path,"rb"); CHECK(in && !fseek(in,0,SEEK_END));
        long length=ftell(in); CHECK(length>0 && length<8*1024*1024); rewind(in);
        u64 raw=ga_alloc(length,16),stock=0,attacks=0;
        CHECK(fread(hp(g,raw),1,length,in)==(size_t)length); fclose(in);
        for(unsigned i=0;i<rd32(g,raw+4);i++){
            u64 e=raw+16+i*16;
            CHECK(rd32(g,e+8)+(u64)rd32(g,e+12)<=(u64)length);
            if(!memcmp(hp(g,e+4),"sumn",4)) stock=raw+rd32(g,e+8);
            if(!memcmp(hp(g,e+4),"atkp",4)) attacks=raw+rd32(g,e+8);
        }
        CHECK(stock && attacks);
        kh_call(&ctx,GS_BASE+0x3e6d00,stock,0,0,0);
        wr64(g,GS_BASE+0x2ae57b0,attacks);
        wr16(g,GS_BASE+0x2a25308,85);
        wr16(g,GS_BASE+0x2a2530a,2564);
        unsigned actors[]={0xa0b,0xa0c,0x6c8};
        for(int lead=0;lead<3;lead++){
            kh_select_saved_look(&ctx,looks[lead]);
            form_mock.ncalls=0;
            kh_modb_sink=&form_mock; kh_call(&ctx,GS_BASE+0x3f29e0,fc,0,0,0); kh_modb_sink=NULL;
            int n=0;
            for(int peer=0;peer<3;peer++) if(lead!=peer){
                unsigned command=0x325+peer;
                CHECK(rd16(g,fc+0xb76+2*n++)==command);
                unsigned idx=kh_call(&ctx,GS_BASE+0x3e6be0,command,0,0,0);
                u64 r=kh_call(&ctx,GS_BASE+0x3e6b80,idx,0,0,0);
                CHECK(r && rd16(g,r+4)==actors[peer]);
            }
            CHECK(rd16(g,GS_BASE+0x2a2530a)==(lead==1?0xa1b:2564));
            CHECK(!rd16(g,fc+0xb7a) && rd16(g,GS_BASE+0x2a25308)==(lead==1?0xa10:85));
            CHECK(rd16(g,kh_call(&ctx,GS_BASE+0x3e6b80,2,0,0,0)+4)==0x7f5);
            CHECK(rd16(g,kh_call(&ctx,GS_BASE+0x3e6b80,3,0,0,0)+4)==0x30a);
        }
        kh_select_saved_look(&ctx,KH_LOOK_XION); kh_party_frame(g);
        wr16(g,GS_BASE+0x9acdd4,3);
        CHECK(kh_call(&ctx,GS_BASE+0x3b68b0,698,0,0,0)==cmd+8+48ull*(rd32(g,cmd+4)+1));
        wr16(g,GS_BASE+0x9acdd4,0);
        u64 form_entry=rd64(g,player+0x918), atk=ga_calloc(1,256);
        unsigned old=rd32(g,form_entry); wr32(g,form_entry,0xa10);
        wr64(g,atk+0x30,attacks+8); form_attack(g,atk,w,player);
        CHECK(rd64(g,atk+0x30)==attacks+130512 && form_variant(g,attacks+130512,0));
        wr32(g,form_entry,old);
        wr32(g,player+12,kh_call(&ctx,GS_BASE+0x4ad240,GS_BASE+0x750950,0,0,0));
        wr32(g,GS_BASE+0x2a11404,1); kh_settings_frame(g,200);
        CHECK(!look_blocked(g,-1));
        u64 blockers[]={player+0x180,player+0x1c,GS_BASE+0x2a11162,GS_BASE+0x2a111f8,
                        player+0xde0,GS_BASE+0x2a24ee8,GS_BASE+0x9acdd4,GS_BASE+0x2a24edc,GS_BASE+0x9ba8d1,player+0x160};
        for(unsigned i=0;i<sizeof blockers/sizeof blockers[0];i++){
            wr8(g,blockers[i],1); CHECK(!kh_friends_switch(g,KH_SWITCH_ROXAS,1)); wr8(g,blockers[i],0);
        }
        CHECK(kh_friends_switch(g,KH_SWITCH_ROXAS,1));
        wr32(g,player+0x180,155); kh_settings_frame(g,201); wr32(g,player+0x180,0);
        CHECK(kh_look_enabled()==KH_LOOK_XION && atomic_load(&look_request)<0);
        u64 sheet=rd64(g,player+0x5c0);
        wr32(g,sheet,17); wr32(g,sheet+0x180,63); wr8(g,sheet+0x1b1,4);
        wr64(g,player+0x670,0x4180000042300000ull); wr32(g,player+0x678,0x42a00000);
        wr32(g,player+0x68c,0x3fc00000); wr64(g,player+0xdc8,w);
        CHECK(kh_friends_switch(g,KH_SWITCH_ROXAS,1)); kh_settings_frame(g,202); kh_settings_frame(g,203);
        CHECK(kh_look_enabled()==KH_LOOK_ROXAS && rd64(g,player+0x158)==motion && rd16(g,save+KB_PARTY)==41);
        CHECK(rd64(g,player+0x5c0)==sheet && rd32(g,sheet)==17 && rd32(g,sheet+0x180)==63 && rd8(g,sheet+0x1b1)==4);
        CHECK(rd64(g,player+0x670)==0x4180000042300000ull && rd32(g,player+0x678)==0x42a00000);
        CHECK(rd32(g,player+0x68c)==0x3fc00000 && rd64(g,player+0xdc8)==w);
        CHECK(!kh_friends_switch(g,KH_SWITCH_XION,1)); kh_settings_frame(g,232);
        CHECK(kh_friends_switch(g,KH_SWITCH_XION,1)); kh_settings_frame(g,233); kh_settings_frame(g,234);
        CHECK(kh_look_enabled()==KH_LOOK_XION && rd64(g,player+0x158)==friends_pack+FRIEND_BODY);
        wr32(g,GS_BASE+0x2a11404,0);
        wr32(g,save+0x419c,0); kh_party_frame(g);
        CHECK(rd64(g,GS_BASE+0x2ae55e8)==stock && rd16(g,GS_BASE+0x2a25308)==85);
        fprintf(stderr,"M3 PASS six native summon command/index/object lookups, Samurai/Namine retained, form member/Limit/attack routing, battle guards/commit/cooldown, shared HP MP Drive position facing lock-on and ordinary table restore\n");
    }
    wr32(g,save+0x419c,KH_FRIENDS_MARK|(7u<<9)); CHECK(!kh_friends_campaign(g));
    wr32(g,save+0x419c,KH_FRIENDS_MARK|(KH_LOOK_XION<<9));
    wr32(g,GS_BASE+0x2a11404,1); CHECK(!kh_friends_switch(g,KH_SWITCH_AXEL,1));
    wr32(g,GS_BASE+0x2a11404,0);
    kh_call(&ctx,GS_BASE+0x325e20,0,0,0,0);
    u64 disk=ga_calloc(1,0x10fc0);
    memcpy(hp(g,save),"KH2J\x3a\0\0\0",8);
    kh_call(&ctx,GS_BASE+0x2ed110,disk,0,0,0);
    CHECK(rd32(g,disk+8)==kh_save_crc(hp(g,disk)) && kh_friends_save(g,disk));
    wr32(g,choice,1); kh_call(&ctx,GS_BASE+0x2b88c0,0,0,0,0);
    CHECK(!kh_friends_campaign(g) && !kh_friends_switch(g,KH_SWITCH_AXEL,1));
    CHECK(rd16(g,kh_call(&ctx,GS_BASE+0x3b68b0,KH_SWITCH_XION,0,0,0))==0x68);
    wr64(g,save+0x36f8,0); kh_call(&ctx,GS_BASE+0x2ed0e0,disk,0,0,0);
    CHECK(kh_friends_campaign(g) && kh_look_enabled()==KH_LOOK_XION && rd64(g,save+0x36f8)==rd64(g,disk+0x36f8));
    fprintf(stderr,"FAE PASS battle and ordinary LTN reject switch, manual serialization checksum and lifted reload restored mode, look and slots\n");
#undef CHECK
    return 0;
}
