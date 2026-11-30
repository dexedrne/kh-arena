/* KH2 owns motion playback, collision and hit resolution. Score once per input. */
enum { R_GUARD=6,R_DODGE,R_JUMP,R_IDLE,R_RUN,R_AIR,R_BANKS,R_MOTION_BASE=1024 };
/* Hooded Riku's PvP snapshot shares the native Guard and capability bits. */
enum { R_WIRE_TECH_SERIAL=7,R_WIRE_TECH_STYLE_SHIFT=15 };
typedef struct {short bank,begin,end,attack,power,bone,shape,x,y,z,offset,radius,height;} RContact;
typedef struct {
    unsigned short duration[R_BANKS],count;
    RContact rows[512];
    u64 actor,start,until,next_limit,light_hit_at;
    unsigned combo,serial,last_snapshot;
    int bank,hit,recovering,linked,shared_riku;
    float floor,move_x,move_z;
} RFighter;
static RFighter roster[2];
static _Atomic int roster_pad;
static int roster_picks[2];
static int roster_attack_bank(int bank){return (bank>=0 && bank<R_GUARD) || bank==R_AIR;}
static int roster_load_profile(RFighter *fighter,FILE *in,int shared){
    char magic[4];
    int banks=shared?R_BANKS:R_AIR;
    int ok=fread(magic,1,4,in)==4 && !memcmp(magic,shared?RIKU_SHARED_PROFILE:"AR01",4) &&
        fread(&fighter->count,2,1,in)==1 && fighter->count && fighter->count<=512 &&
        fread(fighter->duration,2,banks,in)==(size_t)banks &&
        fread(fighter->rows,sizeof(RContact),fighter->count,in)==fighter->count && fgetc(in)==EOF;
    if(!ok || !shared) return ok;
    for(int i=0;i<banks;i++) if(!fighter->duration[i] || fighter->duration[i]>600) return 0;
    for(unsigned i=0;i<fighter->count;i++){
        const RContact *row=fighter->rows+i;
        if(!roster_attack_bank(row->bank) || row->begin<1 || row->end<=row->begin ||
           row->end>=fighter->duration[row->bank] || row->power<1 || row->power>40) return 0;
    }
    return 1;
}
static const char *roster_mset_format(int side,int pick){
    return pick==MP_HOODED_RIKU && (!side || arena_duel_rules())?"AR_%s_PLY.mset":"AR_%s.mset";
}
static int roster_load(int side,int pick){
    RFighter *f=&roster[side];
    memset(f,0,sizeof *f); f->bank=-1;roster_picks[side]=pick;
    if(pick<3)return 1;
    char rel[96],path[1024];
    if(arena_riku_uses_shared(pick,side)){
        FILE *in=kh_rmc_path("riku-kit/riku-shared.bin",path,sizeof path)?fopen(path,"rb"):NULL;
        if(!in) return 0;
        int ok=roster_load_profile(f,in,1);
        fclose(in);
        f->shared_riku=ok;
        return ok;
    }
    const char *files[]={"obj/%s_%s.mdlx","obj/%s_%s.a.us"};
    for(unsigned i=0;i<sizeof files/sizeof *files;i++){
        snprintf(rel,sizeof rel,files[i],side?"AG":"AR",mp_objects[pick]);
        if(!kh_rmc_path(rel,path,sizeof path))return 0;
    }
    memcpy(rel,"obj/",4);
    snprintf(rel+4,sizeof rel-4,roster_mset_format(side,pick),mp_objects[pick]);
    if(!kh_rmc_path(rel,path,sizeof path))return 0;
    snprintf(rel,sizeof rel,"roster/%s.bin",mp_objects[pick]);
    FILE *in=kh_rmc_path(rel,path,sizeof path)?fopen(path,"rb"):NULL;
    if(!in)return 0;
    int ok=roster_load_profile(f,in,0);
    fclose(in);return ok;
}
static float roster_float(KCtx *g,u64 p){float v;memcpy(&v,hp(g,p),4);return v;}
static void roster_set(KCtx *g,u64 p,float v){memcpy(hp(g,p),&v,4);}
static int roster_local_attack_buffer(int fighter){
    return (fighter==MP_HOODED_RIKU && arena_local_attack_buffer()) || (mp_is_riku(fighter) && kh_arena_shared_riku());
}
int kh_roster_pad(KCtx *g,int buttons,u8 *lt,u8 *rt,int x,int y){
    if(!roster_local || !kh_mp_arena_active() || mp_result || mp_departure)return 0;
    float magnitude=hypotf(x,y);
    int dir='.';
    if(magnitude>8000){
        float yaw=0;
        kh_route_camera_yaw(g,&yaw);
        unsigned heading=(int)lroundf((atan2f(x,y)+yaw)*(16/6.2831853f))&15;
        unsigned speed=fminf(3,(magnitude-8000)/6200);
        dir=0x80 | (speed<<4) | heading;
    }
    int key=buttons&0x200?'L':buttons&0x4000?(buttons&0x100?'U':'E'):
            buttons&0x100?(dir=='.'?'G':'E'):buttons&0x8000?'T':
            buttons&0x2000?'F':buttons&0x1000?'J':dir;
    int uses_tech=arena_roster_tech(mp_guest?mp_pick:mp.fighter,mp_guest!=0);
    if(uses_tech){
        if((buttons&0x4000) && *rt>=128){ key='V'; *rt=0; }
        else if(buttons&0x100) key='G';
        else if((buttons&0x2000) && *lt>=128){ key='H'; *lt=0; }
        else if((buttons&0x2000) && *rt>=128){ key='U'; *rt=0; }
        else if((buttons&0x8000) && *rt>=128){ key='L'; *rt=0; }
        if(mp_guest && atomic_load(&guest_controls)) guest_queue_press(atomic_load(&guest_pad),key,1);
    }else if(key=='F' && roster_local_attack_buffer(mp.fighter)){
        if(*lt>=128){ key='H'; *lt=0; }
        else if(*rt>=128){ key='U'; *rt=0; }
    }
    if(!mp_guest && roster_local_attack_buffer(mp.fighter) && (key=='F' || key=='U') && atomic_load(&roster_pad)!=key &&
       arena_deadline && !arena_intro_frames && !atomic_load(&arena_reconnecting) && !arena_practice_paused())
        atomic_store(&roster_local_attack_pending,key);
    atomic_store(&roster_pad,key);
    if(mp_guest)atomic_store(&guest_pad,key);
    return 1;
}
static void roster_face_direction(KCtx *g,u64 actor,float yaw){
    KCtx ctx=*g;
    memcpy(&KH_XMM(&ctx,1),&yaw,4);kh_call(&ctx,GS_BASE+0x3b6560,actor,0,0,0);
}
static void roster_face(KCtx *g,u64 a,u64 b){
    roster_face_direction(g,a,atan2f(roster_float(g,b+0x670)-roster_float(g,a+0x670),
                                    roster_float(g,b+0x678)-roster_float(g,a+0x678)));
}
static void away_from(KCtx *g,u64 actor,u64 other,float speed,float *x,float *z){
    *x=roster_float(g,actor+0x670)-roster_float(g,other+0x670);
    *z=roster_float(g,actor+0x678)-roster_float(g,other+0x678);
    float length=fmaxf(1,hypotf(*x,*z));
    *x*=speed/length;
    *z*=speed/length;
}
static int roster_horizontal(u64 actor,u64 delta,KCtx *g){
    if(!kh_mp_arena_active() || mp_guest || mp_result || mp_departure) return 0;
    for(int i=0;i<2;i++){
        RFighter *f=&roster[i];
        if(f->actor!=actor || f->recovering || (f->bank!=R_RUN && f->bank!=R_IDLE && f->bank!=R_DODGE &&
           !(f->shared_riku && roster_attack_bank(f->bank)))) continue;
        roster_set(g,delta,f->move_x);
        roster_set(g,delta+8,f->move_z);
        return 1;
    }
    return 0;
}
static void roster_motion(KCtx *g,RFighter *f,int bank,u64 frame){
    KCtx ctx=*g;
    KH_XMM(&ctx,2)=KH_XMM(&ctx,3)=VZ;
    kh_call(&ctx,GS_BASE+0x3c8cd0,f->actor+0x158,R_MOTION_BASE+bank,0,0);
    f->bank=bank; f->start=frame;f->hit=0;f->light_hit_at=0;f->linked=0;f->serial++;
    f->until=frame+(bank==R_GUARD?15:bank==R_DODGE?20:bank==R_JUMP?40:
                    bank==R_IDLE || bank==R_RUN?0:f->duration[bank]);
    if(coop_trace && bank!=R_IDLE)fprintf(stderr,"roster motion bank=%d frame=%llu slot=%d actor=%llx\n",bank,(unsigned long long)frame,(int)rd32(g,f->actor+0x158+0x2c),(unsigned long long)f->actor);
}
void orig_f_3c88c0(KCtx *);
static int arena_native_steered_companion(u64 actor){
    return actor && actor==net_member && (!practice || arena_practice_steers_cpu()) && !mp_guest && kh_mp_arena_active() &&
           arena_deadline && !mp_result && !mp_departure && mp_network_fighter(mp_peer) &&
           roster_picks[1]<MP_NETWORK_PLAYABLE;
}

static int arena_ground_gait(unsigned slot){return slot<=2 || slot==214;}

void f_3c88c0(KCtx *g){
    if(arena_native_steered_companion(net_member) && A0(g)==net_member+0x158 &&
       arena_ground_gait((unsigned)A1(g)) && arena_ground_gait(rd32(g,net_member+0x184))){
        /* Let Arena steer when the native action returns to ground locomotion. */
        SET_RAX(g,1);KH_RET(g);return;
    }
    if(kh_mp_arena_active())for(int i=0;i<2;i++){
        u64 actor=guest_motion_actor[i]?guest_motion_actor[i]:roster[i].actor;
        if(actor && A0(g)==actor+0x158){SET_RAX(g,1);KH_RET(g);return;}
    }
    orig_f_3c88c0(g);
}
static void roster_step(KCtx *g,int side,u64 actor,u64 other,int key,u64 frame){
    if(roster_picks[side]<3)return;
    RFighter *f=&roster[side];
    if(f->actor!=actor){f->actor=actor;f->floor=roster_float(g,actor+0x674);f->bank=-1;f->until=0;f->recovering=0;}
    if((f->shared_riku || roster_picks[side]==MP_HOODED_RIKU) && (f->bank<0 || f->bank>=3)) f->combo=0;
    f->move_x=f->move_z=0;
    if(side && arena_combo_dummy() && f->bank==R_JUMP){
        /* Air Reset uses native physics so hits can extend the dummy's flight. */
        if(frame==f->start || duel_airborne(g,actor)) return;
        f->until=frame;
    }
    int uses_tech=arena_roster_tech(roster_picks[side],side);
    int buffer_attack=!arena_watch && (side?uses_tech && !practice:roster_local_attack_buffer(roster_picks[side]));
    u64 *attack_until=side?&duel_attack_until:&roster_local_attack_until;
    if(buffer_attack && !side){
        int pressed=atomic_exchange(&roster_local_attack_pending,0);
        if(pressed){
            roster_local_buffered_attack=pressed;
            *attack_until=frame+ARENA_ATTACK_BUFFER_FRAMES;
        }
    }
    if(f->recovering){
        if(roster_attack_bank(f->bank)){
            arena_cancel_attacks(g,actor,0);
            if(rd32(g,actor+0x184)==(unsigned)(R_MOTION_BASE+f->bank))
                arena_play_motion(g,actor,R_MOTION_BASE+R_IDLE);
        }
        f->bank=-1;
        if(frame>=arena_hurt_until[side] && !duel_airborne(g,actor)){
            f->recovering=0;
            f->until=0;
        }
    }
    int dashing=arena_roster_dash_supported(roster_picks[side],side) && arena_dashing(side,frame);
    int locked=f->recovering || dashing || (uses_tech && arena_attack_locked(side,frame));
    if(buffer_attack && frame<*attack_until && (locked || frame<f->until))
        *attack_until=frame+ARENA_ATTACK_BUFFER_FRAMES;
    if(f->recovering) return;
    int tech=dashing?R_RUN:uses_tech && arena_guarding(side,frame)?R_GUARD:
             uses_tech && arena_evade_end[side]>frame+12?R_DODGE:-1;
    if(tech>=0){
        if(f->bank!=tech) roster_motion(g,f,tech,frame);
        f->until=frame;
        return;
    }
    if(locked) return;
    if(uses_tech && (key=='G' || key=='E')) key='.';
    int angled=key>=0x80 && key<=0xbf;
    int walking=angled || (key && strchr("WASD",key));
    int queued_key=side?duel_buffered_attack:roster_local_buffered_attack;
    int attack_queued=buffer_attack && frame<*attack_until && (key=='F' || key==queued_key || key=='.' || walking);
    int chain=frame<f->until && attack_queued && queued_key=='F' && f->bank>=0 && f->bank<2 && f->light_hit_at && frame>f->light_hit_at &&
              frame-f->light_hit_at<=ARENA_ATTACK_BUFFER_FRAMES && other && !duel_airborne(g,actor);
    if(chain) arena_cancel_attacks(g,actor,0);
    if(frame>=f->until || chain){
        if(f->shared_riku && !chain && !f->hit) f->combo=0;
        int held_attack=key=='F' || key=='U';
        if(attack_queued){
            key=queued_key;
            walking=0;
        }
        int air=f->shared_riku && duel_airborne(g,actor);
        int counter=f->shared_riku && !air && shadow_status(&arena_shadow[side],arena_combat_frames)==SHADOW_READY;
        int bank=key=='F'?(air?R_AIR:counter?5:(int)(f->combo++%3)):key=='U'?3:key=='T'?4:
                 !f->shared_riku && key=='L' && frame>=f->next_limit?5:
                 key=='G'?R_GUARD:key=='E'?R_DODGE:key=='J'?R_JUMP:walking?R_RUN:R_IDLE;
        if(air && bank==R_JUMP) return;
        if(roster_attack_bank(bank) || bank<R_IDLE || bank!=f->bank){
            if(bank==5)f->next_limit=frame+480;
            if(bank==R_JUMP)f->floor=roster_float(g,actor+0x674);
            if(bank!=R_RUN) roster_face(g,actor,other);
            if(f->shared_riku && bank==R_JUMP) arena_start_jump(g,actor,ACTION_JUMP);
            roster_motion(g,f,bank,frame);
            if(f->shared_riku && bank==R_JUMP) f->until=frame+4;
            f->linked=chain;
            if(buffer_attack && roster_attack_bank(bank)){
                if(side && held_attack) duel_held_attack_seq=net_seq;
                *attack_until=0;
            }
        }
        if(walking){
            float angle=angled?(key&15)*(6.2831853f/16):
                         atan2f((key=='D')-(key=='A'),(key=='W')-(key=='S'));
            float speed=angled?3*(1+((key>>4)&3)):12;
            f->move_x=speed*sinf(angle);
            f->move_z=speed*cosf(angle);
            roster_face_direction(g,actor,angle);
        }
    }
    int age=frame-f->start;
    if(f->shared_riku && f->bank>=0 && f->bank<2 && age<8 && other){
        float dx=roster_float(g,other+0x670)-roster_float(g,actor+0x670);
        float dz=roster_float(g,other+0x678)-roster_float(g,actor+0x678);
        float distance=hypotf(dx,dz);
        if(distance>85 && distance<=180 && fabsf(roster_float(g,other+0x674)-roster_float(g,actor+0x674))<=85){
            float scale=fminf(distance-85,9)/distance;
            f->move_x=dx*scale;
            f->move_z=dz*scale;
            roster_face(g,actor,other);
        }
    }
    if(coop_trace && roster_picks[side]==MP_HOODED_RIKU && f->bank==R_RUN && age%8==0)
        fprintf(stderr,"hooded riku run frame=%llu age=%d phase=%.2f\n",
                (unsigned long long)frame,age,roster_float(g,actor+0x19c));
    if(f->bank==R_JUMP && !f->shared_riku)roster_set(g,actor+0x674,f->floor-90*sinf(3.14159265f*(age+1)/40));
    if(f->bank==R_DODGE && age<12) away_from(g,actor,other,8,&f->move_x,&f->move_z);
}
static int roster_damage(KCtx *g,int side,u64 attack){
    RFighter *f=&roster[side];
    if(!f->actor || f->hit || !roster_attack_bank(f->bank) || !GA_OK(attack) || !GA_OK(attack+7))return 0;
    int id=rd16(g,attack+2);
    for(int i=0;i<f->count;i++){
        const RContact *r=&f->rows[i];
        if(r->bank!=f->bank || r->attack!=id)continue;
        f->hit=1;
        int points=f->shared_riku?r->power:f->bank==5?12:f->bank>=3?7:4;
        if(test_log)fprintf(stderr,"roster hit fighter=%s side=%d bank=%d KH2-atkp=%d power=%d points=%d\n",f->shared_riku?"Riku":mp_objects[roster_picks[side]],side,f->bank,id,rd16(g,attack+6),points);
        return points;
    }
    return 0;
}
static unsigned roster_snapshot(KCtx *g,int side,int hp_value){
    RFighter *f=&roster[side];
    int bank=f->recovering?R_IDLE:f->bank;
    if(roster_picks[side]<3 || !f->actor || bank<0)return (unsigned)hp_value;
    float yaw=roster_float(g,f->actor+0x68c);
    unsigned heading=(unsigned)(int)lroundf(remainderf(yaw,6.2831853f)*40.743665f)&255;
    unsigned serial=f->serial&(arena_roster_tech(roster_picks[side],side)?R_WIRE_TECH_SERIAL:4095);
    return (unsigned)hp_value|((unsigned)(bank+1)<<8)|(serial<<12)|(heading<<24);
}
static void roster_mirror(KCtx *g,int side,u64 actor,unsigned word,u64 frame,u32 tick){
    unsigned mask=arena_roster_tech(roster_picks[side],side)?(R_WIRE_TECH_SERIAL<<4)|15:65535;
    unsigned state=(word>>8)&mask;
    int bank=(int)(state&15)-1;
    RFighter *f=&roster[side];
    if(roster_picks[side]<3 || bank<0 || bank>=R_BANKS)return;
    KCtx ctx=*g;
    float yaw=(word>>24)*(6.2831853f/256);
    memcpy(&KH_XMM(&ctx,1),&yaw,4);kh_call(&ctx,GS_BASE+0x3b6560,actor,0,0,0);
    if(f->actor==actor && f->last_snapshot==state)return;
    f->actor=actor;f->last_snapshot=state;roster_motion(g,f,bank,frame);
    if(coop_trace && arena_roster_tech(roster_picks[side],side))
        fprintf(stderr,"arena motion mirrored side=%d motion=%d host_tick=%u frame=%llu\n",
                side,R_MOTION_BASE+bank,tick,(unsigned long long)frame);
}
