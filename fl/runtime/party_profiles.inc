/* The four sumn tables share the lifetime of the installed battle BAR.
 * Keep native summon indices stable through dismissal and save/load. */
extern int kh_party_sora;
static int party_profiles(KCtx *g){
    const u64 slot=GS_BASE+0x2ae55e8;
    u64 table=rd64(g,slot);
    kh_party_sora=0;
    if(!table) return 0;
    u32 tag=rd32(g,table);
    int profile=tag==0x334d4653?0:tag==0x334d4650?1:tag==0x334d4750?2:tag==0x334d4850?3:-1;
    if(profile<0) return 0;
    int active=kh_friends_campaign(g);
    u64 cmds=rd64(g,GS_BASE+0x2a161e8);
    unsigned count=cmds?rd32(g,cmds+4):0;
    active=active && count && rd16(g,cmds+8+48ull*(count-1))==0x327;
    int look=kh_look_enabled();
    int leader=look==3?2:(look==1 || look==2);
    int desired=active?leader+1:0;
    if(profile!=desired) wr64(g,slot,table-264*profile+264*desired);
    static const u16 original[]={85,86,2397,87,88,89,1644,1648,2401,803,2563,2564,2565,2566};
    int sora=active && (look==1 || look==2);
    kh_party_sora=sora;
    for(unsigned i=4;i<=9;i++){
        u64 field=GS_BASE+0x2a25300+2*i;
        unsigned id=rd16(g,field);
        for(unsigned j=0;j<sizeof original/sizeof original[0];j++){
            if(sora && id==original[j]) wr16(g,field,0xa10+j);
            if(!sora && id==0xa10+j) wr16(g,field,original[j]);
        }
    }
    return active;
}
