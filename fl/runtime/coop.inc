#include <limits.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include "arena_shadow_counter.h"

static int coop_fd=-2, coop_trace;
static u64 coop_actor, coop_last_frame, coop_move_until;
static u16 coop_place;
static char coop_direction;

#include <arpa/inet.h>
#include <fcntl.h>

/* H1: invite, epoch/tick/ack, place, ready, two XYZ/HP records.
   G1: invite, epoch/sequence/last observed tick, held direction. */
static char net_header[18]={'H','1'};
enum { ARENA_RIKU_KIT_WIRE=0x524b3032 };
static int net_mode,duel_mode;
static u32 net_epoch,net_seq;
static u64 net_member,net_host;
static u16 net_place;

static void put32(char *p,u32 n){ n=htonl(n); memcpy(p,&n,4); }
static u32 get32(const char *p){ u32 n; memcpy(&n,p,4); return ntohl(n); }

enum { GUEST_HEADING_FIRST=0x80, GUEST_HEADING_LAST=0x8f, GUEST_HEADING_CAP=1<<22,
       GUEST_ACTION_FIRST=0xc0, GUEST_ACTION_RETRY_CAP=1<<21, GUEST_ACTION_RETRY_FRAMES=12,
       GUEST_ACTION_MAX_AGE=18, GUEST_ATTACK_TAP=0xc4, GUEST_BLIZZARD_TAP=0xc5, GUEST_EVADE_TAP=0xc6,
       GUEST_HOODED_SPECIAL_TAP=0xc7,
       ARENA_ATTACK_BUFFER_FRAMES=18,
       GUEST_MOVE_GRACE_NS=250000000,
       GUEST_CLOCK_CAP=0xce, GUEST_MOTION_CAP=0xcf, ARENA_CLOCK_PACKET=5, ARENA_LEAVE_PACKET=0xd0,
       GUEST_REMATCH_CAP=0xd1, GUEST_RESULT_VOTE=0xd2,
       ARENA_INTRO_PACKET=0xd3, GUEST_NEXT_ROUND_CAP=0xd4,
       ARENA_WIRE_RESULT=1<<23,
       GUEST_HOODED_RIKU_PICK='n' };
enum { ARENA_WIDE_STATE=0x40, ARENA_WIDE_INTRO=6, ARENA_WIDE_LEAVE=7 };

/* The 360 HP rules carry both high HP bits in the state byte, leaving the motion words intact. */
static unsigned arena_wide_state(unsigned state,int host_hp,int guest_hp){
    if(state==ARENA_INTRO_PACKET) state=ARENA_WIDE_INTRO;
    if(state==ARENA_LEAVE_PACKET) state=ARENA_WIDE_LEAVE;
    return ARENA_WIDE_STATE|state|((host_hp>>8)<<3)|((guest_hp>>8)<<4);
}

static const char guest_quick_actions[]="GVHJ";
static const float guest_heading_unit=6.283185307f/16;
static int guest_heading_toward(float x,float z){
    return GUEST_HEADING_FIRST+((int)lroundf(atan2f(x,z)/guest_heading_unit)&15);
}
static int guest_move_heading(unsigned key){
    if(key>=GUEST_HEADING_FIRST && key<=GUEST_HEADING_LAST) return key-GUEST_HEADING_FIRST;
    switch(key){
    case 'W': return 0;
    case 'D': return 4;
    case 'S': return 8;
    case 'A': return 12;
    default: return -1;
    }
}
static int net_guest,net_motion_support,net_clock_support;
static u64 arena_peer_seen,arena_peer_ack_at,arena_entry_deadline;
static u64 arena_pause_at,arena_resume_at;
static u64 arena_member_recovered_at;
static int arena_guest_attack_needs_release;
static unsigned arena_pause_serial;
static struct { u64 actor; float xyz[3]; } arena_held_poses[3];
enum { ARENA_JOIN_SECONDS=12, ARENA_LOAD_SECONDS=20 };
enum { ARENA_LINK_GRACE_NS=400000000, ARENA_SNAPSHOT_MAX_GAP_NS=100000000 };
static u32 arena_peer_sequence;
enum { ARENA_REVERSAL_NOTICE_FRAMES=60, ARENA_CLOCK_REVERSAL=40, ARENA_CLOCK_PAUSE=42,
       ARENA_CLOCK_SHADOW=43, ARENA_CLOCK_RESUME=45, ARENA_CLOCK_COUNTER=46, ARENA_CLOCK_GUEST_MP=50,
       ARENA_CLOCK_HURT=60, ARENA_CLOCK_HURT_TIMED=62 };
enum { GUEST_BLIZZARD_COST=12, GUEST_BLIZZARD_MOTION=212 };
enum { ARENA_COUNTER_GUARD=1, ARENA_COUNTER_REVERSAL, ARENA_COUNTER_WINDOW=60, ARENA_COUNTER_NOTICE=90 };
typedef struct { u8 kind,damage,frames,padding; } ArenaCounterCue;
typedef struct { u64 opened_at,until; ArenaCounterCue cue; } ArenaCounter;
static u64 arena_reversal_notice[2];
static ArenaShadowCounter arena_shadow[2];
static ArenaCounter arena_counter[2];
static struct {
    u64 reversal[2],hurt_until[2];
    ArenaShadowCounter shadow[2];
    ArenaCounter counter;
    u32 tick,snapshot_tick,remaining_ms,healed_at[2],damage_snapshot[2];
    u32 charge,charge_max;
    u8 mp,mp_max;
    unsigned round,score[2],pause,resuming,hurt_timing;
} guest_round_clock;

static u32 arena_guest_hud_tick(void){
    /* Match the host's combat window even when the guest renders faster. */
    u32 tick=guest_round_clock.snapshot_tick;
    return tick>guest_round_clock.tick?tick:guest_round_clock.tick;
}

static unsigned arena_shadow_hud_status(int side){
    return mp_guest?shadow_status(&guest_round_clock.shadow[side],arena_guest_hud_tick()):
                    shadow_status(&arena_shadow[side],arena_combat_frames);
}

static _Atomic int guest_controls,guest_pad,guest_action_pending,guest_attack_pending;
static _Atomic int guest_jump_held;
static _Atomic int guest_heading_support;
static _Atomic int guest_blizzard_supported;
enum { ARENA_LOCK_CHORDED=2 };
static _Atomic int arena_lock_held,arena_lock_toggle;
static int arena_guest_air_motion=-1;
static u64 guest_motion_actor[2];

static ArenaCounter arena_counter_from_wire(const char *wire,u64 frame){
    unsigned remaining=(u8)wire[0],kind=(u8)wire[1],damage=(u8)wire[2],delay=(u8)wire[3];
    if(!remaining || remaining>(damage?ARENA_COUNTER_NOTICE:ARENA_COUNTER_WINDOW) ||
       (kind!=ARENA_COUNTER_GUARD && kind!=ARENA_COUNTER_REVERSAL) ||
       delay>=ARENA_COUNTER_WINDOW || (!damage && delay)) return (ArenaCounter){0};
    return (ArenaCounter){.until=frame+remaining,.cue={.kind=kind,.damage=damage,.frames=delay}};
}

static unsigned guest_action_code(int action){
    if(action=='M') return GUEST_BLIZZARD_TAP;
    if(action=='E') return GUEST_EVADE_TAP;
    const char *key=action?strchr(guest_quick_actions,action):NULL;
    return key?GUEST_ACTION_FIRST+(unsigned)(key-guest_quick_actions):0;
}

static void guest_queue_press(int previous,int direction,int arena){
    if(previous==direction) return;
    if(arena && direction=='F') atomic_store(&guest_attack_pending,GUEST_ATTACK_TAP);
    else if(direction=='M') atomic_store(&guest_attack_pending,GUEST_BLIZZARD_TAP);
    else if(arena && direction=='U') atomic_store(&guest_attack_pending,GUEST_HOODED_SPECIAL_TAP);
    else if(guest_action_code(direction)) atomic_store(&guest_action_pending,direction);
}

/* SetCameraFocus uses the camera director's actor slot at +0x50. */
#define ARENA_CAMERA_FOCUS (GS_BASE+0x718cb0ull)
#define ARENA_CAMERA_LOCK_ID (GS_BASE+0xabe540ull)
#define ARENA_LOCK_HUD_POOL (GS_BASE+0xabe8a0ull)
static u64 camera_focus_override,camera_focus_saved;
static u64 arena_lock_record,arena_lock_target,arena_lock_pool;
static int arena_player_lock;
static int arena_watch_camera,arena_watch_side;

static int arena_practice_lock(void){
    return arena_watch || arena_pvp_spar() || arena_combo_dummy() || kh_arena_shared_riku();
}

u64 kh_arena_lock_record(u64 native){
    return kh_mp_arena_active() && (!practice || arena_practice_lock())?arena_lock_record:native;
}

static void arena_pvp_lock_clear(KCtx *g){
    if(!g || !arena_lock_record) return;
    KCtx call=*g;
    if(rd64(g,ARENA_LOCK_HUD_POOL)!=arena_lock_pool){
        wr64(g,arena_lock_record+0x18,0);
        wr64(g,arena_lock_record+0x28,0);
    }
    if(rd32(g,ARENA_CAMERA_LOCK_ID)!=rd32(g,arena_lock_record+4))
        wr32(g,arena_lock_record,1); /* Clear the marker without releasing another camera target. */
    wr64(g,arena_lock_record+0x38,0);
    kh_call(&call,GS_BASE+0x3dd510,arena_lock_record,0,0,0);
    ga_free(arena_lock_record);
    arena_lock_record=arena_lock_target=arena_lock_pool=0;
    if(coop_trace) fprintf(stderr,"arena %s lock off\n",mp_guest?"guest":"host");
}

static void arena_pvp_lock_frame(KCtx *g,int active,u64 player,u64 opponent){
    if(!active){
        atomic_store(&arena_lock_toggle,0);
        arena_player_lock=0;
        arena_pvp_lock_clear(g);
        return;
    }
    int toggle=atomic_exchange(&arena_lock_toggle,0);
    int enabled=arena_watch?(arena_watch_camera^=toggle):(arena_player_lock^=toggle);
    u64 focus=player?rd64(g,ARENA_CAMERA_FOCUS):0;
    if(!enabled || !player || !opponent || ((focus || mp_guest) && focus!=player)){
        arena_pvp_lock_clear(g);
        return;
    }
    u64 pool=rd64(g,ARENA_LOCK_HUD_POOL);
    if(arena_lock_record && (opponent!=arena_lock_target || pool!=arena_lock_pool ||
                             rd64(g,arena_lock_record+0x38)!=player)) arena_pvp_lock_clear(g);
    KCtx call=*g;
    if(arena_lock_record){
        kh_call(&call,GS_BASE+0x3dd770,arena_lock_record,0,0,0);
        return;
    }
    if(!pool) return;
    /* The duel owns its target while the native camera and reticle handle presentation. */
    u64 record=ga_calloc(1,0x60);
    if(!record) kh_fatal(g,"arena: lock-on record allocation");
    u64 target=record+0x48;
    kh_call(&call,GS_BASE+0x3bda50,target,0,0,0);
    kh_call(&call,GS_BASE+0x3bee60,target,opponent,0,0);
    wr64(g,record+0x38,player);
    kh_call(&call,GS_BASE+0x3dd650,record,2,target,0);
    arena_lock_record=record;
    arena_lock_target=opponent;
    arena_lock_pool=pool;
    if(coop_trace) fprintf(stderr,"arena %s lock on target=%08x camera=%08x reticle=%d\n",mp_guest?"guest":"host",
                           rd32(g,record+4),rd32(g,ARENA_CAMERA_LOCK_ID),rd64(g,record+0x18)!=0);
}

unsigned kh_arena_field_pad(unsigned buttons,int captured){
    if(!kh_mp_arena_active()) return buttons;
    /* Wait for a physical release after a reset, result, countdown, or connection pause. */
    buttons&=~atomic_load(&arena_buttons_need_release);
    int held=!!(buttons&0x200);
    if((practice && !arena_practice_lock()) || mp_departure){
        atomic_store(&arena_lock_held,held?ARENA_LOCK_CHORDED:0);
        return buttons;
    }
    int toggle;
    if(arena_combo_dummy()){
        /* A standalone R1 tap commits on release, leaving time to chord it with R3. */
        if(held && (captured || (buttons&0x80) || atomic_load(&arena_lock_held)==ARENA_LOCK_CHORDED))
            held=ARENA_LOCK_CHORDED;
        toggle=atomic_exchange(&arena_lock_held,held)==1 && !held && !captured;
    }else{
        toggle=!atomic_exchange(&arena_lock_held,held) && held && !captured;
    }
    if(toggle && !mp_result && (mp_guest?arena_guest_hp_ready:arena_deadline!=0))
        atomic_fetch_xor(&arena_lock_toggle,1);
    return buttons&~0x200u;
}

static void arena_camera_restore(KCtx *g){
    if(camera_focus_override && rd64(g,ARENA_CAMERA_FOCUS)==camera_focus_override){
        u64 lead=rd64(g,GS_BASE+0x2a11100);
        wr64(g,ARENA_CAMERA_FOCUS,camera_focus_saved==lead?camera_focus_saved:0);
    }
    camera_focus_override=camera_focus_saved=0;
}

static void arena_camera_follow(KCtx *g,u64 lead,u64 actor){
    if(camera_focus_override && camera_focus_override!=actor) arena_camera_restore(g);
    u64 focus=rd64(g,ARENA_CAMERA_FOCUS);
    if(focus && focus!=lead) return;
    camera_focus_saved=focus;
    camera_focus_override=actor;
    wr64(g,ARENA_CAMERA_FOCUS,actor);
}

static void arena_guest_camera(KCtx *g,u64 host,u64 member,u16 place){
    if(!kh_mp_arena_active() || !arena_guest_hp_ready || mp_departure || arena_result_leaving ||
       !host || !member || place!=mp_places[mp.arena]){
        arena_camera_restore(g);
        return;
    }
    arena_camera_follow(g,host,member);
}

static void arena_watch_lock_frame(KCtx *g,u64 host,u64 member){
    int switched=atomic_exchange(&arena_watch_switch,0);
    int in_arena=arena_deadline && !arena_result_leaving;
    int active=in_arena && !mp_result;
    if(switched && active) arena_watch_side^=1;
    if(arena_watch_side && in_arena) arena_camera_follow(g,host,member);
    else arena_camera_restore(g);
    int following_member=active && rd64(g,ARENA_CAMERA_FOCUS)==member;
    if(switched && active && test_log)
        fprintf(stderr,"arena spectator follows fighter %d\n",following_member+1);
    arena_pvp_lock_frame(g,active,following_member?member:host,following_member?host:member);
}

unsigned kh_coop_guest_pad(KCtx *g,int buttons,u8 *lt,int rt,int x,int y){
    if(roster_local || !atomic_load(&guest_controls)) return 0;
    int arena=kh_mp_arena_active();
    int direction='.';
    if(arena && (buttons&0x4000)) direction=rt>=128?'V':buttons&0x100?'G':'E';
    else if(buttons&(arena?0x2000:0x1000)){
        direction=arena && *lt>=128?'H':'F';
        if(direction=='H') *lt=0;
        else if(arena && atomic_load(&guest_blizzard_supported) && (rt>=128 || atomic_load(&guest_pad)=='M'))
            direction='M';
    }
    else if(abs(x)>8000 || abs(y)>8000){
        float yaw;
        if(arena && kh_route_camera_yaw(g,&yaw)){
            int index=(int)lroundf((atan2f(x,y)+yaw)/guest_heading_unit)&15;
            direction=atomic_load(&guest_heading_support)?GUEST_HEADING_FIRST+index:"WDSA"[((index+2)/4)&3];
        }else direction=abs(x)>=abs(y)?(x>0?'D':'A'):(y>0?'W':'S');
    }
    int previous=atomic_exchange(&guest_pad,direction);
    guest_queue_press(previous,direction,arena);
    int jump=arena && (buttons&0x1000);
    if(!atomic_exchange(&guest_jump_held,jump) && jump && !guest_action_code(direction))
        atomic_store(&guest_action_pending,'J');
    if(direction=='G') return 0x7100;
    return arena?0x7000:0x1000;
}

static void net_open(KCtx *g){
    const char *code=getenv("KHNMC_COOP_INVITE"), *ip=getenv("KHNMC_COOP_RELAY");
    if(!code) return;
    if(!code || strlen(code)!=16 || strspn(code,"0123456789abcdef")!=16)
        kh_fatal(g,"coop: invalid invite");
    memcpy(net_header+2,code,16);
    if(coop_fd<0){
        struct sockaddr_in relay={.sin_family=AF_INET,.sin_port=htons(39751)};
        if(!ip || inet_pton(AF_INET,ip,&relay.sin_addr)!=1)
            kh_fatal(g,"coop: expected numeric IPv4 relay address");
        coop_fd=socket(AF_INET,SOCK_DGRAM,0);
        if(coop_fd<0 || connect(coop_fd,(struct sockaddr *)&relay,sizeof relay)<0)
            kh_fatal(g,"coop: relay socket: %s",strerror(errno));
    }
    int flags=fcntl(coop_fd,F_GETFL);
    if(flags<0 || fcntl(coop_fd,F_SETFL,flags|O_NONBLOCK)<0) kh_fatal(g,"coop: nonblocking socket");
    duel_mode=getenv("KHNMC_COOP_DUEL") && !strcmp(getenv("KHNMC_COOP_DUEL"),"1");
    const char *role=getenv("KHNMC_COOP_ROLE");
    if(role && strcmp(role,"guest") && strcmp(role,"host")) kh_fatal(g,"coop: unknown role");
    net_guest=role && !strcmp(role,"guest");
    net_mode=1;
}

enum { DUEL_ATTACK_COOLDOWN=45 };
static u64 duel_actor,duel_sheet,duel_last_input,duel_last_attack,duel_blade;
static u64 duel_attack_until;
static int duel_buffered_attack;
static u32 duel_held_attack_seq;
static u64 roster_local_attack_until;
static _Atomic int roster_local_attack_pending;
static int roster_local_buffered_attack;
static _Atomic u64 native_local_attack_until,native_local_attack_pulse_until;
static u32 duel_old_team,duel_blade_team;

static void arena_clear_local_attack(void){
    atomic_store(&roster_local_attack_pending,0);
    roster_local_attack_until=0;
    atomic_store(&native_local_attack_until,0);
    atomic_store(&native_local_attack_pulse_until,0);
}

static int duel_blade_owned(KCtx *g,u64 blade,u64 actor){
    if(!actor || !GA_OK(blade) || !GA_OK(blade+0x920)) return 0;
    u64 row=rd64(g,blade+0x918);
    if(!GA_OK(row) || rd32(g,row)!=0x872) return 0;
    KCtx lookup=*g;
    return kh_call(&lookup,GS_BASE+0x4ad270,rd32(g,blade+0x6a0),0,0,0)==actor;
}

static void duel_release_blade(KCtx *g){
    if(g && duel_blade_owned(g,duel_blade,duel_actor) && rd32(g,duel_blade+0x4dc)==2)
        wr32(g,duel_blade+0x4dc,duel_blade_team);
    duel_blade=0;
}

static void duel_update_blade(KCtx *g,u64 actor){
    if(!duel_blade_owned(g,duel_blade,actor)){
        duel_release_blade(g);
        KCtx lookup=*g;
        u64 node=rd64(g,actor+0x8b8);
        for(int i=0;i<16 && GA_OK(node) && GA_OK(node+0x107);i++){
            u64 child=node-0x7b0;
            if(duel_blade_owned(g,child,actor)){
                duel_blade=child;
                duel_blade_team=rd32(g,child+0x4dc);
                break;
            }
            node=kh_call(&lookup,GS_BASE+0x4ad270,rd32(g,node+0x104),0,0,0);
        }
    }
    if(duel_blade) wr32(g,duel_blade+0x4dc,2);
}

int kh_coop_damage_trace(KCtx *g,u64 attacker,u64 victim,u64 attack,s32 damage){
    /* The native companion Keyblade is a separate attack source. */
    if(kh_mp_arena_active() && attacker==duel_blade && duel_blade_owned(g,attacker,net_member))
        attacker=net_member;
    int applied=arena_damage(g,attacker,victim,attack,damage,kh_game_frames());
    if(!duel_mode || !coop_trace || !net_member || net_place!=0x0402 ||
       rd64(g,GS_BASE+0x2a239b0)!=net_member || rd64(g,GS_BASE+0x2a11100)!=net_host) return applied;
    const char *from=attacker==net_member?"guest":attacker==net_host?"host":"other";
    const char *to=victim==rd64(g,net_member+0x5c0)?"guest":
                   victim==rd64(g,net_host+0x5c0)?"host":"other";
    fprintf(stderr,"duel damage from=%s to=%s amount=%d attack=%llx\n",
            from,to,damage,(unsigned long long)attack);
    return applied;
}


static void duel_release(KCtx *g){
    duel_attack_until=0;
    if(!duel_actor) return;
    duel_release_blade(g);
    if(g && rd64(g,GS_BASE+0x2a239b0)==duel_actor && GA_OK(duel_actor+0x5c8) &&
       rd64(g,duel_actor+0x5c0)==duel_sheet && rd32(g,duel_actor+0x4dc)==2)
        wr32(g,duel_actor+0x4dc,duel_old_team);
    duel_actor=0;
}

static int duel_airborne(KCtx *g,u64 actor){
    KCtx call=*g;
    return (u8)kh_call(&call,GS_BASE+0x3ba9a0,actor,0,0,0) || (rd32(g,actor+0x18c)&0x40);
}

static int duel_attack_motion(unsigned motion){return motion>=201 && motion<=206;}
static int duel_hit_motion(unsigned motion){return motion>=10 && motion<=19;}

static int duel_attack_pose(unsigned motion){
    return duel_attack_motion(motion) || (mp_peer==MP_KAIRI && motion==GUEST_BLIZZARD_MOTION);
}

static int duel_attack_recovering(KCtx *g,u64 actor,unsigned motion){
    return !practice && ((duel_attack_pose(motion) && rd64(g,actor+0x4b0)) ||
                         arena_guest_hit_recovery(g,actor));
}

void orig_f_3cad00(KCtx *);
void f_3cad00(KCtx *g){
    if((!practice || arena_practice_steers_cpu()) && !mp_guest && kh_mp_arena_active() && mp_network_fighter(mp_peer) &&
       net_member && A0(g)==net_member+0x390 && net_member==rd64(g,GS_BASE+0x2a239b0) &&
       GA_OK(A1(g)) && GA_OK(A1(g)+3)){
        KCtx call=*g;
        u64 name=kh_call(&call,GS_BASE+0x4ad270,rd32(g,A1(g)),0,0,0);
        if(GA_OK(name) && GA_OK(name+18)){
            const char *action=hp(g,name);
            /* Campaign follow and jump actions fight the Arena's own steering. */
            if(!strcmp(action,"move_player") || !strcmp(action,"move_player_combat") ||
               !strcmp(action,"follow_player") || !strcmp(action,"move_target_near") ||
               !strcmp(action,"jump_player") || !strcmp(action,"jump_target")){
                SET_RAX(g,0);
                KH_RET(g);
                return;
            }
        }
    }
    orig_f_3cad00(g);
}

enum { ACTION_JUMP=1, ACTION_CARPET_JUMP=0x14, ARENA_NATIVE_JUMP_HEIGHT=140 };
enum { ARENA_GUEST_ROLL_MOTION=180 };
enum { KH2_RIKU_OPENER_MOTION=604, KH2_RIKU_FOLLOWUP_MOTION=608 };
static void arena_start_jump(KCtx *g,u64 actor,int action){
    KCtx call=*g;
    const float height=ARENA_NATIVE_JUMP_HEIGHT;
    memcpy(&KH_XMM(&call,1),&height,sizeof height);
    kh_call(&call,GS_BASE+0x3cbc30,actor,0,0,0);
    kh_call(&call,GS_BASE+0x3b4da0,actor,action,0,0);
}

static void duel_input(KCtx *g,u64 frame,u64 host,u64 actor,u64 sheet,char direction){
    if(!GA_OK(actor+0xe1c)) return;
    u64 row=kh_call(g,GS_BASE+0x4ad270,rd32(g,actor+8),0,0,0);
    if(!GA_OK(row) || !GA_OK(row+40)) return;
    const char *name=hp(g,row+8);
    if(mp_session?strncmp(name,"N_PO010_RTN",12) && strncmp(name,"HM_ROX_RTN",11) &&
                  strncmp(name,"MP_AXEL_RTN",12) && strncmp(name,"MP_KAIRI_RTN",13) &&
                  strncmp(name,"MP_RIKU_RTN",12) && strncmp(name,"MP_RIKU_KH2_RTN",16) &&
                  strncmp(name,"MP_RIKU_DARK_RTN",sizeof "MP_RIKU_DARK_RTN"):
                  memcmp(name,"N_PO010_BTL",12)) return;
    if(!duel_actor){
        duel_actor=actor; duel_sheet=sheet; duel_old_team=rd32(g,actor+0x4dc);
        duel_last_attack=0;
    }
    duel_last_input=frame;
    wr32(g,actor+0x4dc,2);
    if(mp_session && (arena_duel_rules() || arena_cpu_level())) duel_update_blade(g,actor);
    if(arena_intro_frames) return;
    int buffered=frame<duel_attack_until;
    int blizzard=buffered && duel_buffered_attack=='M';
    int cpu_air_attack=direction=='J' && (arena_cpu_duel() || arena_practice_steers_cpu());
    if((direction!='F' && !cpu_air_attack && !buffered) ||
       !GA_OK(rd64(g,actor+0x4a0))) return;
    if(blizzard && ((s32)rd32(g,sheet+0x180)<=0 || (arena_duel_rules() && duel_airborne(g,actor)))){
        duel_attack_until=0;
        return;
    }
    unsigned motion=rd32(g,actor+0x184);
    int active_combo=coop_trace && duel_attack_motion(motion) && rd64(g,actor+0x4b0);
    int arena=kh_mp_arena_active();
    if(frame-duel_last_attack<DUEL_ATTACK_COOLDOWN ||
       (arena && ((arena_duel_rules() && arena_attack_locked(1,frame)) || duel_attack_recovering(g,actor,motion)))){
        /* Packet freshness was checked on receipt. Keep the admitted tap through recovery. */
        if(buffered) duel_attack_until=frame+ARENA_ATTACK_BUFFER_FRAMES;
        return;
    }
    int air=!blizzard && mp_session && (cpu_air_attack || (arena_duel_rules() && duel_airborne(g,actor)));
    static u64 actions[4],target;
    int slot=blizzard?3:mp_session?air:2;
    if(!actions[slot]) actions[slot]=ga_strdup(blizzard?"atk_blizzard":mp_session?(air?"atk_combo_a":"atk_combo_g"):"atk_fire");
    if(!target) target=ga_alloc(32,16);
    u64 action=actions[slot];
    if(!action || !target) kh_fatal(g,"coop: duel action allocation");
    u64 cast_entry=0;
    if(blizzard){
        KCtx lookup=*g;
        cast_entry=kh_call(&lookup,GS_BASE+0x3ca700,rd64(g,actor+0x4a0),action,0,0);
        if(!cast_entry) return;
        roster_face(g,actor,host);
    }
    kh_call(g,GS_BASE+0x3bda50,target,0,0,0);
    kh_call(g,GS_BASE+0x3bee60,target,host,0,0);
    kh_call(g,GS_BASE+0x1b8070,actor,1,target,0);
    kh_call(g,GS_BASE+0x3cae60,actor+0x390,action,0,0);
    if(blizzard){
        if(rd64(g,actor+0x4a8)!=cast_entry || !rd64(g,actor+0x4b0)) return;
        s32 mp_now=(s32)rd32(g,sheet+0x180);
        /* The native subtraction starts MP Charge when the cost would go below zero. */
        kh_call(g,GS_BASE+0x3d3cf0,actor,(u32)-(GUEST_BLIZZARD_COST+(mp_now==GUEST_BLIZZARD_COST)),0,0);
    }
    if(coop_trace && air){
        KCtx lookup=*g;
        u64 entry=kh_call(&lookup,GS_BASE+0x3ca700,rd64(g,actor+0x4a0),action,0,0);
        if(entry && rd64(g,actor+0x4a8)==entry && rd64(g,actor+0x4b0))
            fprintf(stderr,"%s frame=%llu\n",(cpu_air_attack || arena_cpu_duel())?"arena CPU aerial attack started":"arena guest aerial attack started",
                    (unsigned long long)frame);
    }
    if(coop_trace) fprintf(stderr,"duel requested %s tick=%llu target=%llx actor=%llx prior_combo=%d prior_motion=%u\n",
            (char *)hp(g,action),(unsigned long long)frame,(unsigned long long)host,(unsigned long long)actor,active_combo,motion);
    duel_last_attack=frame;
    if(direction=='F' && !blizzard) duel_held_attack_seq=net_seq;
    duel_attack_until=0;
}

static void arena_peer_end(KCtx *g,int result){
    if(mp_result>=2 && mp_result<=4 && (result==ARENA_PEER_LEFT || result==ARENA_PEER_LOST))
        arena_result_peer_end=result;
    else mp_result=result;
    mp_restart=0;
    arena_result_votes=0;
    arena_intro_frames=0;
    arena_fight_until=0;
    arena_leave_prompt=0;
    arena_pause_at=arena_resume_at=0;
    atomic_store(&arena_reconnecting,0);
    coop_actor=0;
    duel_release(g);
    arena_clear_local_attack();
    arena_pvp_lock_frame(g,0,0,0);
    atomic_store(&guest_controls,0);
    if(coop_trace) fprintf(stderr,"arena %s role=%s\n",result==ARENA_PEER_LEFT?"opponent left":
                           result==ARENA_PEER_LOST?"connection lost":result==ARENA_JOIN_TIMEOUT?"join timed out":"start timed out",
                           mp_guest?"guest":"host");
}

static void arena_set_reconnecting(int state){
    int before=atomic_exchange(&arena_reconnecting,state);
    if(!before && state)
        atomic_fetch_or(&arena_buttons_need_release,atomic_load(&menu_buttons_held)&arena_combat_buttons());
    if(before && state==ARENA_LINK_READY){
        memset(arena_held_poses,0,sizeof arena_held_poses);
        if(before==ARENA_LINK_RESUMING) arena_fight_until=kh_game_frames()+ARENA_FIGHT_NOTICE_FRAMES;
    }
    if(coop_trace && state!=before)
        fprintf(stderr,"arena connection %s role=%s frame=%llu\n",
                state==ARENA_LINK_RESUMING?"recovering":state==ARENA_LINK_WAITING?"paused":"resumed",mp_guest?"guest":"host",
                (unsigned long long)kh_game_frames());
}

static void arena_hold_positions(KCtx *g,u64 host,u64 member,u64 extra,int refreshed){
    const u64 actors[]={host,member,extra};
    for(unsigned side=0;side<sizeof actors/sizeof *actors;side++){
        u64 actor=actors[side];
        if(!GA_OK(actor) || !GA_OK(actor+0x9c0) || (side && actor==host)){
            arena_held_poses[side].actor=0;
            continue;
        }
        int entering=actor!=arena_held_poses[side].actor;
        void *position=hp(g,actor+0x670);
        /* Cancel the old action without losing the position where the fight paused. */
        if(entering || refreshed)
            memcpy(arena_held_poses[side].xyz,position,sizeof arena_held_poses[side].xyz);
        if(entering){
            arena_held_poses[side].actor=actor;
            if(side<2) arena_once_more_frame[side]=arena_stagger_until[side]=0;
            arena_reset_fighter(g,actor);
        }
        memcpy(position,arena_held_poses[side].xyz,sizeof arena_held_poses[side].xyz);
    }
}

static int arena_pause_for_gap(KCtx *g,u64 frames_since_ack){
    if(!kh_mp_arena_active() || !arena_deadline || mp_result || !arena_peer_seen) return 0;
    u64 now=kh_host_ns();
    /* Allow four snapshot intervals for an advancing ack when frames are slow. */
    int stalled=frames_since_ack>=12 && now-(arena_peer_ack_at?:arena_peer_seen)>=ARENA_LINK_GRACE_NS;
    if(stalled && !arena_pause_at){
        arena_pause_at=now;
        arena_pause_serial=(arena_pause_serial+1)&127;
        memset(arena_counter,0,sizeof arena_counter);
        if(net_host && net_member){
            unsigned retired=arena_cancel_attacks(g,net_host,net_member);
            arena_cancel_items(g,net_host,net_member);
            if(coop_trace && retired) fprintf(stderr,"arena connection retired %u active attacks on host\n",retired);
        }
        duel_release(g);
        arena_clear_local_attack();
    }
    if(arena_pause_at) arena_hold_positions(g,net_host,net_member,0,0);
    if(stalled) arena_resume_at=0;
    else if(arena_pause_at){
        if(net_clock_support && !arena_resume_at) arena_resume_at=now+1000000000ull;
        if(now>=arena_resume_at) arena_pause_at=arena_resume_at=0;
    }
    int state=arena_resume_at?ARENA_LINK_RESUMING:arena_pause_at?ARENA_LINK_WAITING:ARENA_LINK_READY;
    arena_set_reconnecting(state);
    return state;
}

static int arena_peer_timed_out(KCtx *g){
    if(!kh_mp_arena_active() || practice) return 0;
    u64 now=kh_host_ns();
    if(mp_guest?arena_guest_hp_ready:arena_deadline!=0){
        if(!arena_peer_seen || now-arena_peer_seen<6000000000ull) return 0;
        arena_peer_end(g,ARENA_PEER_LOST);
    }else{
        if(!arena_entry_deadline || now<arena_entry_deadline) return 0;
        arena_peer_end(g,mp_departure?ARENA_JOIN_TIMEOUT:ARENA_START_TIMEOUT);
    }
    return 1;
}

static int arena_host_has_peer(u64 member,u16 place){
    return mp_peer>=0 && (!arena_deadline || (member && place==mp_places[mp.arena]));
}

static void guest_frame(KCtx *g,u32 frame,u64 host,u64 member,u16 place){
    static u32 epoch,tick,seq,last_seen,camera_sample,mirror_sample;
    static char latest[65];
    static struct { u32 started; char packet[31]; } retry[2];
    static u16 room;
    static int ready,retry_supported;
    static unsigned generation;
    if(mp_session && generation!=mp_generation){
        tick=seq=epoch=last_seen=camera_sample=mirror_sample=0;ready=retry_supported=0;room=0;generation=mp_generation;
        memset(&guest_round_clock,0,sizeof guest_round_clock);
        memset(retry,0,sizeof retry);
        atomic_store(&guest_attack_pending,0);
        arena_guest_air_motion=-1;
        memset(guest_motion_actor,0,sizeof guest_motion_actor);
    }
    if(arena_result_leaving){
        if(mp_remote_room==mp_places[mp.arena]){
            char p[31];
            memcpy(p,net_header,18); p[0]='G'; put32(p+18,epoch); put32(p+22,++seq);
            put32(p+26,tick); p[30]=(char)ARENA_LEAVE_PACKET;
            write(coop_fd,p,sizeof p);
        }
        return;
    }
    int received=0,clock_received=0;
    int remote_room_at_start=mp_remote_room;
    unsigned intro_at_start=arena_intro_frames;
    u8 clock_hurt[2];
    for(int i=0;i<32;i++){
        char p[66];
        ssize_t n=recv(coop_fd,p,sizeof p,MSG_DONTWAIT);
        if(n<0) break;
        if(n!=65 || memcmp(p,net_header,18)) continue;
        u32 packet_epoch=get32(p+18),packet_tick=get32(p+22);
        u16 packet_room=((u8)p[30]<<8)|(u8)p[31];
        unsigned state=(u8)p[32];
        unsigned host_hp=(u8)p[48],guest_hp=(u8)p[64];
        if((state&0xe0)==ARENA_WIDE_STATE){
            if(!kh_mp_arena_active() || mp.hp!=MP_HP_360) continue;
            host_hp|=(state&8)<<5;
            guest_hp|=(state&16)<<4;
            state&=7;
            if(state==ARENA_WIDE_INTRO) state=ARENA_INTRO_PACKET;
            else if(state==ARENA_WIDE_LEAVE) state=ARENA_LEAVE_PACKET;
            else if(state<1 || state>4) continue;
        }else if(kh_mp_arena_active() && mp.hp==MP_HP_360 &&
                 ((state>=1 && state<=4) || state==ARENA_INTRO_PACKET || state==ARENA_LEAVE_PACKET)) continue;
        int outcome=state>=2 && state<=4?state:0;
        /* Gameplay snapshots cannot open the guest round or advance its cursor before loading. */
        if((outcome || state==1 || state==ARENA_INTRO_PACKET) && kh_mp_arena_active() &&
           (mp_departure || mp_remote_room!=packet_room ||
            (!arena_guest_hp_ready && (!member || place!=packet_room)))) continue;
        if(kh_mp_arena_active() && (outcome || state==1 || state==ARENA_INTRO_PACKET)){
            unsigned max_hp=mp_max_hp(&mp);
            if(host_hp>max_hp || guest_hp>max_hp) continue;
            if(outcome){
                int expected=host_hp==guest_hp?4:host_hp>guest_hp?2:3;
                if(packet_epoch!=epoch || !arena_guest_hp_ready || (!ready && !mp_result) || outcome!=expected)
                    continue;
            }else if(mp_result && packet_epoch==epoch) continue;
        }
        if(state==ARENA_LEAVE_PACKET){
            if(kh_mp_arena_active() && !mp_departure && mp_remote_room==mp_places[mp.arena] &&
               (packet_epoch==epoch || packet_epoch==epoch+1) && packet_tick>tick && packet_room==mp_places[mp.arena]){
                unsigned final=(u8)p[33],max_hp=mp_max_hp(&mp);
                unsigned expected=host_hp==guest_hp?4:host_hp>guest_hp?2:3;
                if(!mp_result && ready && arena_guest_hp_ready && packet_epoch==epoch && final==expected &&
                   host_hp<=max_hp && guest_hp<=max_hp && arena_receive_result(get32(p+45))){
                    arena_set_health(0,host_hp,packet_tick);
                    arena_set_health(1,guest_hp,packet_tick);
                    mp_result=final;
                    if(coop_trace)
                        fprintf(stderr,"arena guest result=%d round=%d hp=%d,%d score=%d,%d host_tick=%u\n",
                                mp_result,arena_round,arena_hp[0],arena_hp[1],arena_score[0],arena_score[1],packet_tick);
                }
                arena_peer_end(g,ARENA_PEER_LEFT);
                return;
            }
            continue;
        }
        if(state==ARENA_CLOCK_PACKET){
            /* The opening clock can arrive before the Fight snapshot for this countdown. */
            int opening_clock=!ready && arena_intro_frames && packet_tick>=tick;
            if(mp_session && !mp.coop && (ready || opening_clock) && !mp_result && packet_epoch==epoch &&
               packet_room==mp_places[mp.arena] && packet_tick>guest_round_clock.tick){
                u32 ms=get32(p+33);
                unsigned round=(u8)p[37],host_score=(u8)p[38],guest_score=(u8)p[39];
                if(ms<=(u32)mp_seconds[mp.time]*1000 && round>0 &&
                   round<=(unsigned)mp.rounds+1 && host_score+guest_score<round &&
                   (!opening_clock || round==(unsigned)arena_round)){
                    unsigned pause=(u8)p[ARENA_CLOCK_PAUSE];
                    /* A faster guest must display the host's clock instead of extrapolating its own. */
                    if(!guest_round_clock.tick || ms<guest_round_clock.remaining_ms || pause!=guest_round_clock.pause)
                        guest_round_clock.remaining_ms=ms;
                    guest_round_clock.pause=pause;
                    guest_round_clock.resuming=(pause&1) && p[ARENA_CLOCK_RESUME]==1;
                    clock_received=1;
                    guest_round_clock.tick=packet_tick;
                    guest_round_clock.round=round;
                    guest_round_clock.score[0]=host_score;
                    guest_round_clock.score[1]=guest_score;
                    guest_round_clock.counter=arena_counter_from_wire(p+ARENA_CLOCK_COUNTER,frame);
                    unsigned mp_now=(u8)p[ARENA_CLOCK_GUEST_MP],mp_max=(u8)p[ARENA_CLOCK_GUEST_MP+1];
                    guest_round_clock.mp_max=mp_pick==MP_KAIRI && mp_now<=mp_max?mp_max:0;
                    guest_round_clock.mp=mp_now;
                    u32 charge=get32(p+ARENA_CLOCK_GUEST_MP+2);
                    u32 charge_max=get32(p+ARENA_CLOCK_GUEST_MP+6);
                    float remaining,total;
                    memcpy(&remaining,&charge,4);
                    memcpy(&total,&charge_max,4);
                    int charging=mp_now==0 && total<=36000.f && remaining>0 && remaining<=total;
                    guest_round_clock.charge=charging?charge:0;
                    guest_round_clock.charge_max=charging?charge_max:0;
                    guest_round_clock.hurt_timing=(u8)p[ARENA_CLOCK_HURT_TIMED]==1 &&
                        (u8)p[ARENA_CLOCK_HURT]<=ARENA_FACE_HURT_FRAMES &&
                        (u8)p[ARENA_CLOCK_HURT+1]<=ARENA_FACE_HURT_FRAMES;
                    for(int side=0;side<2;side++){
                        unsigned remaining=(u8)p[ARENA_CLOCK_REVERSAL+side];
                        guest_round_clock.reversal[side]=remaining<=ARENA_REVERSAL_NOTICE_FRAMES?frame+remaining:0;
                        guest_round_clock.shadow[side]=shadow_from_wire((u8)p[ARENA_CLOCK_SHADOW+side],packet_tick);
                        clock_hurt[side]=(u8)p[ARENA_CLOCK_HURT+side];
                    }
                }
            }
            continue;
        }
        unsigned intro=0,intro_round=0;
        if(state==ARENA_INTRO_PACKET){
            u32 word=get32(p+45);
            intro=(word>>8)&255;
            intro_round=(word>>16)&3;
            if(!kh_mp_arena_active() || packet_room!=mp_places[mp.arena] ||
               !intro || intro>ARENA_INTRO_FRAMES || !intro_round || intro_round>(unsigned)mp.rounds+1) continue;
        }
        if(packet_tick<=tick) continue;
        if(mp_session && !mp.coop) arena_peer_seen=kh_host_ns();
        memcpy(latest,p,65);
        int new_epoch=epoch!=packet_epoch;
        if(new_epoch){
            arena_rematch_supported=0;
            arena_next_round_supported=0;
            arena_result_votes=0;
            arena_intro_frames=0;
            arena_fight_until=0;
            memset(arena_hurt_until,0,sizeof arena_hurt_until);
            memset(&guest_round_clock,0,sizeof guest_round_clock);
            clock_received=0;
            memset(retry,0,sizeof retry);
            atomic_store(&guest_action_pending,0);
            atomic_store(&guest_attack_pending,0);
            arena_guest_air_motion=-1;
            memset(guest_motion_actor,0,sizeof guest_motion_actor);
        }
        tick=packet_tick; epoch=packet_epoch; room=packet_room;
        last_seen=frame;
        if(mp_session && !mp.coop && !mp_remote_room && state==16u+(unsigned)mp_pick){
            network_shared_riku=mp_riku_companion_kit_ready && get32(p+45)==ARENA_RIKU_KIT_WIRE;
            mp_remote_room=mp_places[mp.arena];
            if(coop_trace && network_shared_riku) fprintf(stderr,"arena guest negotiated the shared Riku kit\n");
        }
        if(mp_session && mp.coop && p[32]==1 && (room&255)>=2 && (room&255)<=18 && (room>>8)<64) mp_remote_room=room;
        if(mp_session && !mp.coop){
            if(room==mp_places[mp.arena] && ((state>=1 && state<=4) || intro)){
                guest_round_clock.snapshot_tick=tick;
                unsigned previous_intro=atomic_exchange(&arena_intro_frames,intro);
                if(intro) arena_round=intro_round;
                else if(previous_intro && !outcome) arena_fight_until=frame+ARENA_FIGHT_NOTICE_FRAMES;
                if(state==1){
                    unsigned caps=get32(p+45);
                    atomic_store(&guest_heading_support,!!(caps&GUEST_HEADING_CAP));
                    retry_supported=mp_network_fighter(mp.fighter) && mp_network_fighter(mp_pick) &&
                                    (caps&GUEST_ACTION_RETRY_CAP);
                }
                for(int side=0;side<2;side++){
                    unsigned word=get32(p+45+16*side);
                    int hp=side?guest_hp:host_hp;
                    if(arena_guest_hp_ready && !new_epoch){
                        if(hp>arena_hp[side]){
                            guest_round_clock.hurt_until[side]=0;
                            guest_round_clock.healed_at[side]=tick;
                        }else if(hp<arena_hp[side]) guest_round_clock.damage_snapshot[side]=tick;
                        arena_set_health(side,hp,tick);
                    }else arena_hp[side]=hp;
                    if(outcome && !side) arena_receive_result(word);
                    if(state==1) arena_receive_combat(side,word);
                }
                arena_guest_hp_ready=1;
                if(outcome && (mp_result!=outcome || new_epoch)){
                    arena_result_confirm_at=(u64)frame+ARENA_RESULT_CONFIRM_FRAMES;
                    if(coop_trace)
                        fprintf(stderr,"arena guest result=%d round=%d hp=%d,%d score=%d,%d host_tick=%u\n",
                                outcome,arena_round,arena_hp[0],arena_hp[1],arena_score[0],arena_score[1],tick);
                }
                if(coop_trace && state==1 && !ready)
                    fprintf(stderr,"arena guest round ready hp=%d,%d\n",arena_hp[0],arena_hp[1]);
                mp_result=outcome;
            }
        }
        ready=state==1; received=1;
    }
    if(clock_received){
        /* A delayed damage cue cannot bring back a hurt portrait after healing. */
        u32 clock_tick=guest_round_clock.tick;
        for(int side=0;side<2;side++){
            unsigned hurt=clock_hurt[side];
            guest_round_clock.hurt_until[side]=clock_tick>=guest_round_clock.healed_at[side] &&
                hurt && hurt<=ARENA_FACE_HURT_FRAMES ? (u64)clock_tick+hurt:0;
        }
    }
    if((clock_received || received) && guest_round_clock.hurt_timing){
        /* A clock covering the damage snapshot replaces the fallback, even after the cue expires. */
        for(int side=0;side<2;side++)
            if(guest_round_clock.tick>=guest_round_clock.damage_snapshot[side]) arena_hurt_until[side]=0;
    }
    if(arena_peer_timed_out(g)) return;
    int recent=kh_mp_arena_active()?
        arena_peer_seen && kh_host_ns()-arena_peer_seen<ARENA_LINK_GRACE_NS:frame-last_seen<=12;
    int syncing=member && (ready || arena_intro_frames) && room==place && recent &&
               (mp_session || place==0x0402 || place==0x0804);
    int waiting=kh_mp_arena_active() && arena_guest_hp_ready && !mp_result && !mp_departure &&
        (((ready || arena_intro_frames) && !recent) || (guest_round_clock.pause&1) ||
         (atomic_load(&arena_reconnecting) && guest_round_clock.tick && !clock_received));
    int link_state=!waiting?ARENA_LINK_READY:recent && guest_round_clock.resuming?ARENA_LINK_RESUMING:ARENA_LINK_WAITING;
    if(kh_mp_arena_active()) arena_set_reconnecting(link_state);
    if(syncing && (received || arena_intro_frames)){
        float xyz[2][3];
        for(int i=0;i<2;i++) for(int j=0;j<3;j++){
            u32 bits=get32(latest+33+16*i+4*j);
            memcpy(&xyz[i][j],&bits,4);
            if(!isfinite(xyz[i][j]) || fabsf(xyz[i][j])>1000000) syncing=0;
        }
        if(syncing){
            if(ready && !waiting && mp_session && !mp.coop){
                for(int side=0;side<2;side++){
                    u64 actor=side?member:host;
                    unsigned word=get32(latest+45+16*side);
                    roster_mirror(g,side,actor,word,frame,tick);
                    arena_mirror_combat(g,side,actor,side?host:member,word,frame,tick);
                }
            }
            memcpy(hp(g,host+0x670),xyz[0],12);
            memcpy(hp(g,member+0x670),xyz[1],12);
            if(kh_mp_arena_active()) arena_sync_hp(g,host,member);
            if(coop_trace && (!atomic_load(&guest_controls) || frame>=mirror_sample)){
                mirror_sample=frame+12;
                fprintf(stderr,"guest mirror frame=%u host_tick=%u ack=%u companion_x=%.2f pad=%02x\n",
                        frame,tick,get32(latest+26),xyz[1][0],(unsigned)(atomic_load(&guest_pad)?:'.'));
            }
            if(coop_trace && mp_session && !mp.coop && frame>=camera_sample){
                float x,z;
                camera_sample=frame+8;
                if(kh_route_camera_at(g,&x,&z))
                    fprintf(stderr,"arena guest camera frame=%u separation=%.1f host=%.1f guest=%.1f\n",frame,
                            hypotf(xyz[0][0]-xyz[1][0],xyz[0][2]-xyz[1][2]),
                            hypotf(x-xyz[0][0],z-xyz[0][2]),hypotf(x-xyz[1][0],z-xyz[1][2]));
            }
        }
    }
    if(waiting){
        arena_hold_positions(g,host,member,0,syncing && (received || arena_intro_frames));
        if(coop_trace && member && frame%12==0)
            fprintf(stderr,"arena guest paused height y=%.3f frame=%u\n",arena_held_poses[1].xyz[1],frame);
    }
    arena_guest_camera(g,host,member,place);
    int lock_round=kh_mp_arena_active() && arena_guest_hp_ready && !arena_intro_frames && !mp_result && !mp_departure &&
                   !arena_result_leaving;
    arena_pvp_lock_frame(g,lock_round,room==place && place==mp_places[mp.arena]?member:0,host);
    int active=syncing && ready;
    int controlling=active && !waiting;
    atomic_store(&guest_blizzard_supported,controlling && retry_supported && guest_round_clock.mp_max);
    if(active && clock_received && guest_round_clock.mp_max){
        u64 hud_sheet=rd64(g,host+0x5c0);
        if(GA_OK(hud_sheet) && GA_OK(hud_sheet+0x1c3)){
            wr32(g,hud_sheet+0x180,guest_round_clock.mp);
            wr32(g,hud_sheet+0x184,guest_round_clock.mp_max);
            wr32(g,hud_sheet+0x1bc,guest_round_clock.charge);
            wr32(g,hud_sheet+0x1c0,guest_round_clock.charge_max);
        }
    }
    atomic_store(&guest_controls,controlling);
    if(!active){
        memset(guest_motion_actor,0,sizeof guest_motion_actor);
        atomic_store(&guest_heading_support,0);
    }
    if(!controlling){
        memset(retry,0,sizeof retry);
        atomic_store(&guest_pad,'.');
        atomic_store(&guest_action_pending,0);
        atomic_store(&guest_attack_pending,0);
        atomic_store(&guest_jump_held,0);
    }
    /* Slow guests must acknowledge snapshots on every frame to keep the match live. */
    int offer_clock=kh_mp_arena_active() && mp_remote_room &&
        (frame%24==0 || !remote_room_at_start || (!intro_at_start && arena_intro_frames));
    if(frame%2==0 || (ready && kh_mp_arena_active()) || offer_clock){
        char p[31];
        memcpy(p,net_header,18); p[0]='G'; put32(p+18,epoch); put32(p+22,++seq);
        put32(p+26,tick);
        int pick=mp_pick==MP_HOODED_RIKU?GUEST_HOODED_RIKU_PICK:mp_ids[mp_pick];
        int picking=mp_session && !mp.coop && !mp_remote_room;
        p[30]=picking?pick:mp_session && !member?'?':atomic_load(&guest_pad)?:'.';
        /* A pick is processed before the host checks its ack. Keep the legacy fighter byte. */
        if(picking && mp_riku_companion_kit_ready) put32(p+26,ARENA_RIKU_KIT_WIRE);
        int action=controlling?atomic_exchange(&guest_action_pending,0):0;
        int attack=controlling?atomic_exchange(&guest_attack_pending,0):0;
        if(retry_supported && controlling){
            /* An Attack tap and a defensive input can retry independently. */
            unsigned presses[]={guest_action_code(action),attack};
            for(unsigned i=0;i<sizeof presses/sizeof *presses;i++){
                if(presses[i]){
                    memcpy(retry[i].packet,p,sizeof p);
                    retry[i].packet[30]=(char)presses[i];
                    retry[i].started=frame;
                    put32(p+22,++seq);
                }
                if(retry[i].packet[30] && frame-retry[i].started<GUEST_ACTION_RETRY_FRAMES)
                    write(coop_fd,retry[i].packet,sizeof p);
                else retry[i].packet[30]=0;
            }
            /* Keep held Evade and give older hosts one plain packet for a released tap. */
            if(p[30]!='E' && guest_action_code((u8)p[30])) p[30]='.';
            if(action=='E' && p[30]=='.') p[30]='E';
        }else if(action) p[30]=action;
        write(coop_fd,p,sizeof p);
        if(kh_mp_arena_active() && mp_remote_room && frame%24==0){
            p[30]=(char)ARENA_INTRO_PACKET;
            write(coop_fd,p,sizeof p);
        }
        if(offer_clock){
            p[30]=(char)GUEST_CLOCK_CAP;
            write(coop_fd,p,sizeof p);
        }
        if(arena_result_ready_enabled() && (arena_result_votes&2)){
            p[30]=(char)GUEST_RESULT_VOTE;
            write(coop_fd,p,sizeof p);
        }
        if((active || arena_intro_frames) && kh_mp_arena_active() && frame%24==0){
            /* Keep legacy movement and action packets intact while advertising motion support. */
            p[30]=(char)GUEST_MOTION_CAP;
            write(coop_fd,p,sizeof p);
            p[30]=(char)GUEST_REMATCH_CAP;
            write(coop_fd,p,sizeof p);
            if(mp.rounds){
                p[30]=(char)GUEST_NEXT_ROUND_CAP;
                write(coop_fd,p,sizeof p);
            }
        }
    }
}

static int net_poll(KCtx *g,u64 frame,u64 host,u64 member,u16 place){
    static u32 net_ack,result_tick,action_seq,attack_seq;
    static u16 sent_guest_mp;
    static u64 last_ack_frame,last_snapshot_at;
    if(mp_result>=ARENA_PEER_LOST || arena_result_peer_end) return 0;
    if(net_guest){ guest_frame(g,(u32)frame,host,member,place); return 0; }
    if(!mp_result) result_tick=0;
    if(duel_actor && (member!=duel_actor || place!=net_place || frame-duel_last_input>6)) duel_release(g);
    if(net_member!=member || net_host!=host || net_place!=place){
        net_member=member; net_host=host; net_place=place;
        net_motion_support=0;
        net_epoch++; net_seq=net_ack=result_tick=action_seq=attack_seq=0; coop_actor=0;
        arena_peer_ack_at=0;
        last_ack_frame=frame;
        last_snapshot_at=0;
        sent_guest_mp=0;
        duel_held_attack_seq=0;
        duel_attack_until=0;
    }
    int direction=0,action=0;
    for(int i=0;i<32;i++){
        char p[32];
        ssize_t n=recv(coop_fd,p,sizeof p,MSG_DONTWAIT);
        if(n<0) break;
        if(n!=31 || memcmp(p,"G1",2) || memcmp(p+2,net_header+2,16) || !p[30]) continue;
        if(kh_mp_arena_active() && mp_peer<0){
            const char *pick=memchr(mp_ids,p[30],MP_RIKU_DARK+1);
            /* The new pick byte keeps older clients from admitting Hooded Riku as a legacy boss. */
            if(p[30]==GUEST_HOODED_RIKU_PICK && mp_network_ready(MP_HOODED_RIKU)) mp_peer=MP_HOODED_RIKU;
            else if(pick && pick-mp_ids!=MP_HOODED_RIKU &&
                    (pick-mp_ids<MP_FIGHTERS || mp_network_ready((int)(pick-mp_ids))))
                mp_peer=(int)(pick-mp_ids);
            if(mp_peer>=0){
                network_shared_riku=(mp_is_riku(mp.fighter) || mp_is_riku(mp_peer)) &&
                    mp_riku_companion_kit_ready && get32(p+26)==ARENA_RIKU_KIT_WIRE;
                if(coop_trace && network_shared_riku) fprintf(stderr,"arena host negotiated the shared Riku kit\n");
            }
        }
        u32 ack=get32(p+26),age=(u32)frame-ack;
        if(age>60) continue;
        u32 packet_epoch=get32(p+18);
        unsigned input=(u8)p[30];
        u32 seq=get32(p+22);
        if(input==ARENA_LEAVE_PACKET){
            /* A departure sent at the result still applies if the next round just opened. */
            if((packet_epoch==net_epoch || packet_epoch+1==net_epoch) &&
               kh_mp_arena_active() && !mp_departure && arena_host_has_peer(member,place) && seq>arena_peer_sequence){
                arena_peer_end(g,ARENA_PEER_LEFT);
                return 0;
            }
            continue;
        }
        if(packet_epoch!=net_epoch) continue;
        if(mp_session && !mp.coop && seq>arena_peer_sequence){
            arena_peer_sequence=seq;
            arena_peer_seen=kh_host_ns();
        }
        if(input==ARENA_INTRO_PACKET){
            if(kh_mp_arena_active() && !arena_deadline) arena_intro_supported=1;
            continue;
        }
        if(input==GUEST_CLOCK_CAP){
            /* This capability belongs to the match, including while fighters load. */
            if(kh_mp_arena_active() && mp_peer>=0 && !mp_result) net_clock_support=1;
            continue;
        }
        if(!member) continue;
        int arena=kh_mp_arena_active(),scripted=arena && (mp_is_boss(mp_peer) || arena_riku_uses_shared(mp_peer,1));
        /* A retransmitted action can carry a snapshot from before the fall. */
        int before_recovery=arena && frame-age<arena_member_recovered_at;
        if(input==GUEST_REMATCH_CAP){
            if(arena && arena_deadline && !mp_result) arena_rematch_supported=1;
            continue;
        }
        if(input==GUEST_NEXT_ROUND_CAP){
            if(arena && arena_deadline && !mp_result) arena_next_round_supported=1;
            continue;
        }
        if(input==GUEST_RESULT_VOTE){
            if(arena_result_ready_enabled() && result_tick && ack>=result_tick){
                if(ack>net_ack) net_ack=ack;
                arena_vote_result(1,frame);
            }
            continue;
        }
        if(input==GUEST_MOTION_CAP){
            if(arena && !mp_result) net_motion_support=1;
            continue;
        }
        int attack=input==GUEST_ATTACK_TAP?'F':
                   input==GUEST_BLIZZARD_TAP && mp_peer==MP_KAIRI && net_clock_support?'M':
                   input==GUEST_HOODED_SPECIAL_TAP &&
                       (mp_peer==MP_HOODED_RIKU || arena_riku_uses_shared(mp_peer,1))?'U':0;
        if(attack){
            if(arena && !before_recovery && !arena_guest_attack_needs_release && arena_deadline &&
               !arena_intro_frames && !mp_result && !arena_pause_at && mp_network_fighter(mp_peer) &&
               mp_network_fighter(mp.fighter) && seq>attack_seq){
                attack_seq=seq;
                u64 observed=frame-age;
                /* The held packet follows its tap in sequence, even when separate presses share an ack. */
                if(age<ARENA_ATTACK_BUFFER_FRAMES && seq>duel_held_attack_seq){
                    duel_attack_until=observed+ARENA_ATTACK_BUFFER_FRAMES;
                    duel_buffered_attack=attack;
                    if(coop_trace) fprintf(stderr,"arena quick guest input=%c seq=%u frame=%llu\n",
                                          attack,seq,(unsigned long long)frame);
                }
            }
            continue;
        }
        int quick=input==GUEST_EVADE_TAP?'E':0;
        if(input>=GUEST_ACTION_FIRST && input<GUEST_ACTION_FIRST+sizeof guest_quick_actions-1)
            quick=guest_quick_actions[input-GUEST_ACTION_FIRST];
        if(quick){
            if(age<GUEST_ACTION_MAX_AGE && arena && !before_recovery && !arena_intro_frames && !mp_result &&
               !arena_pause_at && !(quick=='H' && arena_guest_attack_needs_release) && mp_network_fighter(mp_peer) &&
               mp_network_fighter(mp.fighter) && seq>action_seq){
                action_seq=seq;
                action=quick;
                if(coop_trace) fprintf(stderr,"arena quick guest input=%c seq=%u frame=%llu\n",action,seq,(unsigned long long)frame);
            }
            continue;
        }
        if(seq<=net_seq) continue;
        if(!(arena && input>=GUEST_HEADING_FIRST && input<=(scripted?0xbf:GUEST_HEADING_LAST)) &&
           !strchr(scripted?"WASD.FUTLGEJHV":arena?"WASD.FEVGHJ":
                   duel_mode&&place==0x0402?"WASD.F":"WASD.",input)) continue;
        if(ack>net_ack){
            net_ack=ack;
            arena_peer_ack_at=kh_host_ns();
            last_ack_frame=frame;
        }
        net_seq=seq; direction=input;
        int held_attack=arena && (input=='F' || input=='H' || input=='U');
        if(arena && !before_recovery && !held_attack) arena_guest_attack_needs_release=0;
        if(held_attack && (before_recovery || arena_guest_attack_needs_release)) direction='.';
        else if(guest_action_code(input)){
            if(before_recovery || age>=GUEST_ACTION_MAX_AGE) direction='.';
            else if(input!='E' && !scripted) action=input;
        }
    }
    if(arena_peer_timed_out(g)) return 0;
    if(arena_result_ready_enabled() && arena_result_votes==3) mp_restart=1;
    int previous_link=atomic_load(&arena_reconnecting);
    int link_state=arena_pause_for_gap(g,frame-last_ack_frame);
    int link_changed=link_state!=previous_link;
    if(link_state || previous_link) action=direction=0;
    int restarting=mp_restart && mp_result;
    int intro_before=arena_intro_frames!=0;
    if(!link_state && (!restarting || (result_tick && net_ack>=result_tick)))
        arena_tick(g,frame,host,member,restarting?'.':(action?:direction));
    if(arena_member_recovered_at==frame) action=direction=0;
    if(restarting && !mp_restart){
        /* Old attack inputs cannot carry over to the opening of the next round. */
        net_epoch++; net_seq=net_ack=result_tick=action_seq=attack_seq=0;
        arena_result_votes=0;
        arena_peer_ack_at=0;
        last_ack_frame=frame;
        sent_guest_mp=0;
        duel_held_attack_seq=0;
        action=direction=0; coop_actor=0;
        duel_release(g);
    }
    int opened_intro=intro_before && !arena_intro_frames && !mp_result;
    if(intro_before || arena_intro_frames) action=direction=0;
    int can_lock=kh_mp_arena_active() && !practice && arena_deadline && !arena_intro_frames && !mp_result && !mp_departure;
    arena_pvp_lock_frame(g,can_lock,host,member);
    u64 snapshot_now=kh_mp_arena_active() && arena_deadline?kh_host_ns():0;
    if(frame%3==0 || opened_intro || link_changed ||
       (snapshot_now && snapshot_now-last_snapshot_at>=ARENA_SNAPSHOT_MAX_GAP_NS)){
        char p[65]={0};
        memcpy(p,net_header,18); put32(p+18,net_epoch); put32(p+22,(u32)frame);
        put32(p+26,net_seq); p[30]=place>>8; p[31]=(char)place;
        p[32]=mp_result?mp_result:mp_session && !mp.coop && mp_peer>=0 &&
              (!member || !arena_deadline)?16+mp_peer:!!member;
        unsigned intro=arena_intro_frames;
        if(intro && member) p[32]=(char)ARENA_INTRO_PACKET;
        if(mp_result && member && !result_tick) result_tick=(u32)frame;
        if(member){
            u64 actors[2]={host,member};
            for(int i=0;i<2;i++){
                char *record=p+33+i*16;
                for(int j=0;j<3;j++) put32(record+4*j,rd32(g,actors[i]+0x670+4*j));
                unsigned word=mp_session && !mp.coop?arena_snapshot(g,i,frame):rd32(g,rd64(g,actors[i]+0x5c0));
                if(intro) word=(word&255)|(intro<<8)|((unsigned)arena_round<<16);
                put32(record+12,word);
            }
        }
        if(network_shared_riku && p[32]==16+mp_peer) put32(p+45,ARENA_RIKU_KIT_WIRE);
        unsigned state=(u8)p[32];
        if(kh_mp_arena_active() && mp.hp==MP_HP_360 && ((state>=1 && state<=4) || state==ARENA_INTRO_PACKET))
            p[32]=(char)arena_wide_state(state,arena_hp[0],arena_hp[1]);
        if(write(coop_fd,p,sizeof p)==sizeof p) last_snapshot_at=snapshot_now;
        /* A confirmed Reversal can charge Shadow Counter while both HP totals hold. */
        int shadow_ready=shadow_status(&arena_shadow[0],arena_combat_frames)==SHADOW_READY ||
                         shadow_status(&arena_shadow[1],arena_combat_frames)==SHADOW_READY;
        u64 mp_sheet=0;
        u16 guest_mp=0;
        if(net_clock_support && state==1 && mp_peer==MP_KAIRI && mp_network_fighter(mp.fighter)){
            mp_sheet=rd64(g,member+0x5c0);
            unsigned now=rd32(g,mp_sheet+0x180),max=rd32(g,mp_sheet+0x184);
            if(now<=max && max<=255) guest_mp=(now<<8)|max;
        }
        if(net_clock_support && state==1 && arena_deadline &&
           (frame%12==0 || opened_intro || link_changed || shadow_ready || guest_mp!=sent_guest_mp ||
            arena_hurt_until[0]>frame || arena_hurt_until[1]>frame)){
            /* Use the relay's existing packet size and a separate state byte. */
            p[32]=ARENA_CLOCK_PACKET;
            memset(p+33,0,sizeof p-33);
            put32(p+33,arena_remaining_ms(arena_deadline,arena_round_now()));
            p[37]=(char)arena_round;
            p[38]=(char)arena_score[0];
            p[39]=(char)arena_score[1];
            p[ARENA_CLOCK_PAUSE]=(char)((arena_pause_serial<<1)|(link_state!=ARENA_LINK_READY));
            p[ARENA_CLOCK_RESUME]=link_state==ARENA_LINK_RESUMING;
            p[ARENA_CLOCK_HURT_TIMED]=1;
            const ArenaCounter *counter=&arena_counter[1];
            if(counter->until>frame){
                p[ARENA_CLOCK_COUNTER]=(char)(counter->until-frame);
                p[ARENA_CLOCK_COUNTER+1]=(char)counter->cue.kind;
                p[ARENA_CLOCK_COUNTER+2]=(char)counter->cue.damage;
                p[ARENA_CLOCK_COUNTER+3]=(char)counter->cue.frames;
            }
            for(int side=0;side<2;side++){
                u64 end=arena_reversal_notice[side];
                p[ARENA_CLOCK_REVERSAL+side]=end>frame?(u8)(end-frame):0;
                p[ARENA_CLOCK_SHADOW+side]=(u8)shadow_wire(&arena_shadow[side],arena_combat_frames);
                end=arena_hurt_until[side];
                p[ARENA_CLOCK_HURT+side]=end>frame?(u8)(end-frame):0;
            }
            if(guest_mp){
                /* A nonzero maximum also advertises the shortcut to newer guests. */
                p[ARENA_CLOCK_GUEST_MP]=(char)(guest_mp>>8);
                p[ARENA_CLOCK_GUEST_MP+1]=(char)guest_mp;
                put32(p+ARENA_CLOCK_GUEST_MP+2,rd32(g,mp_sheet+0x1bc));
                put32(p+ARENA_CLOCK_GUEST_MP+6,rd32(g,mp_sheet+0x1c0));
            }
            if(write(coop_fd,p,sizeof p)==sizeof p) sent_guest_mp=guest_mp;
        }
    }
    return direction;
}

static void coop_poll(KCtx *g,u64 frame){
    if(coop_fd==-2){
        const char *value=getenv("KHNMC_COOP_FD");
        coop_fd=-1;
        if(value){
            char *end;
            long n=strtol(value,&end,10);
            struct stat st;
            if(!*value || *end || n<3 || n>INT_MAX || fstat(n,&st) || !S_ISSOCK(st.st_mode))
                kh_fatal(g,"coop: expected an inherited socket descriptor");
            coop_fd=(int)n;
        }
        net_open(g);
        coop_trace=getenv("KHNMC_ROUTE_TRACE")!=NULL;
    }
    if(coop_fd<0 && !(mp_session && practice)) return;
    if(arena_result_leaving){
        /* Repeat briefly during the title transition so dropping one datagram does not look like a timeout. */
        if(net_mode && arena_leave_copies && frame%3==0){
            --arena_leave_copies;
            if(net_guest) guest_frame(g,(u32)frame,0,0,0);
            else if(arena_host_has_peer(net_member,net_place)){
                char p[65]={0};
                u16 room=mp_places[mp.arena];
                memcpy(p,net_header,18); put32(p+18,net_epoch); put32(p+22,(u32)frame);
                p[30]=room>>8; p[31]=(char)room; p[32]=(char)ARENA_LEAVE_PACKET;
                /* Carry the final score when the earlier result snapshots did not arrive. */
                if(mp_result>=2 && mp_result<=4){
                    p[33]=(char)mp_result;
                    put32(p+45,arena_result_snapshot());
                    p[64]=(char)arena_hp[1];
                }
                if(mp.hp==MP_HP_360) p[32]=(char)arena_wide_state(ARENA_LEAVE_PACKET,
                    p[33]?arena_hp[0]:0,p[33]?arena_hp[1]:0);
                write(coop_fd,p,sizeof p);
            }
        }
        coop_actor=0;
        return;
    }
    char direction=0;
    for(int i=0;!practice && !net_mode && i<32;i++){
        char data[2];
        ssize_t n=recv(coop_fd,data,sizeof data,MSG_DONTWAIT);
        if(n<0) break;
        if(n==1 && data[0] && strchr("WASD.",data[0])) direction=data[0];
    }
    if(coop_trace && g && frame%180==0){
        fprintf(stderr,"coop admission frame=%llu friends=%d field=%s slot1=%llx\n",
            (unsigned long long)frame,kh_friends_campaign(g),field_blocked(g,0)?:"ready",
            (unsigned long long)rd64(g,GS_BASE+0x2a239b0));
    }
    const char *blocked=field_blocked(g,0);
    /* A boss special can suspend field polling after its lethal contact. */
    if(g && blocked && mp_session && challenge_stage && arena_deadline && !mp_result &&
       !mp_departure && !challenge_next && (arena_hp[0]<=0 || (arena_hp[1]<=0 && arena_extra_hp<=0)))
        arena_finish_round(frame);
    KhPlayerSheet host;
    if(!g || (!mp_session && !kh_friends_campaign(g)) || blocked ||
       !kh_route_player_sheet(g,&host) || host.hp<=0){ if(net_mode) net_poll(g,frame,0,0,0); coop_actor=0; return; }
    /* f_3d5c50(1) -> f_3c3270(0), the engine's first companion. */
    u64 actor=rd64(g,GS_BASE+0x2a239b0);
    if(arena_native_boss_cpu()){
        actor=arena_find_opponent(g,mp_saved_slot);
        if(arena_extra_slot) arena_extra_actor=arena_find_opponent(g,arena_extra_slot);
    }
    if(arena_practice_paused()){
        if(!arena_held_poses[0].actor) arena_cancel_fight_actions(g,host.obj,actor);
        arena_hold_positions(g,host.obj,arena_hp[1]?actor:0,arena_extra_hp?arena_extra_actor:0,0);
        coop_actor=0;
        return;
    }
    if(practice && arena_held_poses[0].actor) memset(arena_held_poses,0,sizeof arena_held_poses);
    if(arena_partner() && arena_deadline && !arena_hp[1]){
        net_host=host.obj; net_member=0;
        arena_tick(g,frame,host.obj,0,'.');
        return;
    }
    u16 place=rd16(g,GS_BASE+0x717008);
    if(!GA_OK(actor) || !GA_OK(actor+0x9c0) || actor==host.obj ||
       actor==rd64(g,GS_BASE+0x2a105d0)){ if(net_mode) net_poll(g,frame,0,0,0); coop_actor=0; return; }
    u64 sheet=rd64(g,actor+0x5c0);
    if(!arena_is_battle_sheet(sheet) || (s32)rd32(g,sheet)<=0){ if(net_mode) net_poll(g,frame,0,0,0); coop_actor=0; return; }
    if(practice){
        net_host=host.obj;net_member=actor;net_place=place;
        arena_tick(g,frame,host.obj,actor,'.');
        if(arena_watch) arena_watch_lock_frame(g,host.obj,actor);
        else if(arena_practice_lock()) arena_pvp_lock_frame(g,arena_deadline && !mp_result,host.obj,actor);
        if(arena_member_recovered_at==frame) direction='.';
        else if(arena_cpu_duel()) direction=mp_result?'.':arena_cpu_keys[1];
        else if(!mp_is_boss(arena_cpu())) direction=arena_practice_cpu_direction(g,frame,actor,host.obj);
    }
    if(net_mode) direction=net_poll(g,frame,host.obj,actor,place);
    if(mp_session && arena_riku_uses_shared(mp_guest?mp_pick:mp_peer,1)){coop_actor=0;return;}
    if((!mp_session || !mp_is_boss(mp_peer)) && duel_mode && !mp_result &&
       (arena_intro_frames || direction || frame<duel_attack_until) && (mp_session || place==0x0402))
        duel_input(g,frame,host.obj,actor,sheet,arena_intro_frames?'.':direction);
    if(coop_trace && direction && frame%30==0){
        float pos[3];
        memcpy(pos,hp(g,actor+0x670),sizeof pos);
        fprintf(stderr,"coop sample frame=%llu slot=1 actor=%llx input=%02x xyz=(%.2f,%.2f,%.2f)\n",
            (unsigned long long)frame,(unsigned long long)actor,(unsigned)(u8)direction,pos[0],pos[1],pos[2]);
    }
    if(mp_session && !mp.coop && mp_is_boss(mp_peer)){coop_actor=0;return;}
    if(direction){
        coop_actor=actor; coop_place=place; coop_last_frame=frame; coop_direction=direction;
        /* CPU rendering can delay stick samples. An explicit release still replaces the held direction. */
        coop_move_until=net_mode && !mp_guest && kh_mp_arena_active() && guest_move_heading((u8)direction)>=0?
            kh_host_ns()+GUEST_MOVE_GRACE_NS:0;
    }else if(actor!=coop_actor || place!=coop_place ||
             (frame-coop_last_frame>6 && (!coop_move_until || kh_host_ns()>=coop_move_until))) coop_actor=0;
}

void orig_f_3b7ca0(KCtx *);
void f_3b7ca0(KCtx *g){
    u64 actor=A0(g);
    orig_f_3b7ca0(g);
    int mirrored_kh2_followup=actor && actor==guest_motion_actor[0] && !mp_result && !mp_departure &&
                              kh_arena_kh2_riku_active() && rd32(g,actor+0x184)==KH2_RIKU_FOLLOWUP_MOTION;
    if(mp_guest && kh_mp_arena_active() && (mirrored_kh2_followup ||
       ((arena_intro_frames || atomic_load(&arena_reconnecting)) &&
        (actor==rd64(g,GS_BASE+0x2a11100) || actor==rd64(g,GS_BASE+0x2a239b0))))){
        wr32(g,KH_RAX(g),0);
        wr32(g,KH_RAX(g)+8,0);
        return;
    }
    if(kh_mp_arena_active() && !mp_guest && !mp_result && !mp_departure){
        int side=actor==net_host?0:actor==net_member?1:-1;
        u64 frame=kh_game_frames();
        if((arena_practice_paused() && (side>=0 || actor==arena_extra_actor)) ||
           (side>=0 && (arena_intro_frames || atomic_load(&arena_reconnecting) || arena_guarding(side,frame)))){
            wr32(g,KH_RAX(g),0);
            wr32(g,KH_RAX(g)+8,0);
            return;
        }
        if(side>=0 && arena_evade_delta(g,side,actor,KH_RAX(g),frame)) return;
        if(side>=0 && arena_dash_delta(g,side,actor,KH_RAX(g),frame)) return;
        if(side==0 && kh_arena_kh2_riku_active() && rd32(g,actor+0x184)==KH2_RIKU_FOLLOWUP_MOTION){
            /* The campaign follow-up crosses the opponent before its contact in Arena. */
            wr32(g,KH_RAX(g),0);
            wr32(g,KH_RAX(g)+8,0);
            return;
        }
        if(side==1 && frame<arena_stagger_until[1]){
            /* The companion's recoil reuses a roll clip that can carry it through the attacker. */
            if(rd32(g,actor+0x184)==ARENA_GUEST_ROLL_MOTION){
                wr32(g,KH_RAX(g),0);
                wr32(g,KH_RAX(g)+8,0);
            }
            return;
        }
    }
    if(arena_combo_dummy() && actor==net_member && practice_combo_active) return;
    if(roster_horizontal(actor,KH_RAX(g),g)) return;
    if(!coop_actor || actor!=coop_actor || actor!=rd64(g,GS_BASE+0x2a239b0) ||
       actor==rd64(g,GS_BASE+0x2a11100) || coop_place!=rd16(g,GS_BASE+0x717008) ||
       (!mp_session && !kh_friends_campaign(g)) || field_blocked(g,0)) return;
    static int reported;
    if(!reported){
        reported=1;
        fprintf(stderr,"coop: horizontal motion active, host=%llx companion=%llx place=%04x input=%02x\n",
            (unsigned long long)rd64(g,GS_BASE+0x2a11100),(unsigned long long)actor,coop_place,(unsigned)(u8)coop_direction);
    }
    /* Practice CPUs supply their own movement speed once the native controller is disabled. */
    float speed=arena_practice_steers_cpu()?8.f:2.f;
    float x=speed*((coop_direction=='D')-(coop_direction=='A'));
    float z=speed*((coop_direction=='W')-(coop_direction=='S'));
    unsigned heading=(u8)coop_direction;
    if(heading>=GUEST_HEADING_FIRST && heading<=GUEST_HEADING_LAST){
        float yaw=(heading-GUEST_HEADING_FIRST)*guest_heading_unit;
        x=speed*sinf(yaw);
        z=speed*cosf(yaw);
    }
    memcpy(hp(g,KH_RAX(g)),&x,4);
    memcpy(hp(g,KH_RAX(g)+8),&z,4);
}

static int arena_portrait_expression(int side,int max_hp,u64 frame);

int kh_coop_selftest(KCtx *g){
    /* Enter the same lifted motion call for each member, using fixture actors. */
    u64 members=ga_alloc(3*0xe00,16), out=ga_alloc(16,16);
    memset(hp(g,members),0,3*0xe00);
    wr32(g,GS_BASE+0x9a98b0+0x2498,3);
    wr32(g,GS_BASE+0x9a98b0+0x419c,KH_FRIENDS_MARK);
    wr16(g,GS_BASE+0x717008,0x0102);
    wr64(g,GS_BASE+0x2a11100,members);
    wr64(g,GS_BASE+0x2a105d0,members);
    extern void kh_route_state_test_set_field_cmds(u64);
    kh_route_state_test_set_field_cmds(1);
    for(int i=0;i<3;i++){
        u64 actor=members+0xe00*i, sheet=GS_BASE+0x2a17290+0x278*i;
        wr64(g,actor+0x5c0,sheet); wr32(g,sheet,10);
        if(i) wr64(g,GS_BASE+0x2a239b0+8*(i-1),actor);
    }
    u32 baseline[3][4];
    for(int i=0;i<3;i++){
        kh_call(g,GS_BASE+0x3b7ca0,members+i*0xe00,out,0,0);
        memcpy(baseline[i],hp(g,out),16);
    }
    coop_poll(g,1);
    for(int i=0;i<3;i++){
        u32 expected[4]; memcpy(expected,baseline[i],16);
        if(i==1){expected[0]=0x40000000;expected[2]=0;}
        kh_call(g,GS_BASE+0x3b7ca0,members+i*0xe00,out,0,0);
        if(memcmp(expected,hp(g,out),16)) kh_fatal(g,"coop test member %d",i);
        fprintf(stderr,"coop fixture member %d output X=%08x Z=%08x\n",i,rd32(g,out),rd32(g,out+8));
    }
    wr8(g,GS_BASE+0x9006b0,1);
    kh_call(g,GS_BASE+0x3b7ca0,members+0xe00,out,0,0);
    if(memcmp(baseline[1],hp(g,out),16)) kh_fatal(g,"coop test menu");
    wr8(g,GS_BASE+0x9006b0,0);
    wr64(g,GS_BASE+0x2a239b0,0);
    kh_call(g,GS_BASE+0x3b7ca0,members+0xe00,out,0,0);
    if(memcmp(baseline[1],hp(g,out),16)) kh_fatal(g,"coop test retired slot");
    wr64(g,GS_BASE+0x2a239b0,members+0xe00);
    fprintf(stderr,"coop fixture menu and retired slot preserved native motion\n");
    coop_poll(g,8);
    kh_call(g,GS_BASE+0x3b7ca0,members+0xe00,out,0,0);
    if(memcmp(baseline[1],hp(g,out),16)) kh_fatal(g,"coop test expiry");
    fprintf(stderr,"coop fixture expired input restored native motion\n");
    extern void kh_arena_test_combat(KCtx *,u64,u64,u64);
    kh_arena_test_combat(g,members,members+0xe00,out);
    int wire[2];
    if(socketpair(AF_UNIX,SOCK_DGRAM,0,wire)) kh_fatal(g,"Arena portrait fixture socket");
    int previous_fd=coop_fd,previous_coop=mp.coop,previous_hp=mp.hp;
    coop_fd=wire[0];
    mp.coop=0;
    mp.hp=MP_HP_40;
    mp_session=mp_guest=1;
    mp_remote_room=mp_places[mp.arena];
    ++mp_generation;
    arena_guest_hp_ready=0;
    const struct { u32 tick; u8 clock,hp,hurt,poll,expression; } updates[]={
        {1000,0,10,0,0,0},{1000,1,0,16,0,0},{1018,1,0,0,0,0},
        {1018,0,10,0,1,ARENA_FACE_CRITICAL},
        {1027,0,10,0,0,0},{1021,1,0,16,2,ARENA_FACE_HURT},
        {1030,0,20,0,3,ARENA_FACE_NEUTRAL},
        {1028,1,0,16,4,ARENA_FACE_NEUTRAL},
        {1032,0,10,0,0,0},{1032,1,0,0,5,ARENA_FACE_HURT},
        {1033,0,20,0,6,ARENA_FACE_NEUTRAL},
        {1050,0,10,0,0,0},{1050,2,0,4,7,ARENA_FACE_HURT},
        {1054,0,10,0,8,ARENA_FACE_CRITICAL},
        {1060,0,20,0,9,ARENA_FACE_NEUTRAL},
        {1070,0,10,0,10,ARENA_FACE_HURT},
        {1090,2,0,0,11,ARENA_FACE_CRITICAL},
        {1105,2,0,0,12,ARENA_FACE_CRITICAL},
        {1104,0,5,0,13,ARENA_FACE_CRITICAL},
        {1110,0,3,0,14,ARENA_FACE_HURT},
        {1112,0,2,0,0,0},{1112,2,0,255,15,ARENA_FACE_HURT},
        {1114,0,2,0,40,ARENA_FACE_HURT},
        {1115,0,2,0,41,ARENA_FACE_HURT},
        {1128,0,2,0,42,ARENA_FACE_CRITICAL},
        {1130,0,0,0,43,ARENA_FACE_HURT},{1146,0,0,0,44,ARENA_FACE_CRITICAL},
    };
    for(unsigned i=0;i<sizeof updates/sizeof *updates;i++){
        char packet[65]={0};
        memcpy(packet,net_header,18);
        put32(packet+18,1);
        put32(packet+22,updates[i].tick);
        u16 place=mp_places[mp.arena];
        packet[30]=place>>8; packet[31]=(u8)place;
        packet[32]=updates[i].clock?ARENA_CLOCK_PACKET:updates[i].tick>=1130?2:1;
        if(updates[i].clock){
            packet[37]=1;
            packet[ARENA_CLOCK_HURT+1]=updates[i].hurt;
            packet[ARENA_CLOCK_HURT_TIMED]=updates[i].clock==2;
            if(updates[i].tick==1112) packet[ARENA_CLOCK_SHADOW+1]=3;
        }else{
            packet[48]=packet[32]==2?40:updates[i].hp;
            packet[64]=updates[i].hp;
        }
        if(send(wire[1],packet,sizeof packet,0)!=sizeof packet) kh_fatal(g,"Arena portrait fixture packet");
        if(updates[i].poll){
            u32 frame=700+updates[i].poll;
            if(arena_guest_hp_ready) guest_frame(g,frame,0,0,0);
            else guest_frame(g,frame,members,members+0xe00,place);
            int expression=arena_portrait_expression(1,40,frame);
            if(expression!=updates[i].expression)
                kh_fatal(g,"Arena guest portrait at host tick %u expected=%u actual=%d",
                         updates[i].tick,updates[i].expression,expression);
            if(updates[i].tick==1050 && arena_portrait_expression(1,40,frame+20)!=ARENA_FACE_HURT)
                kh_fatal(g,"Arena guest hurt portrait expired before the host's next snapshot");
            if(updates[i].tick>=1114 && arena_shadow_hud_status(1)!=(updates[i].tick==1114?SHADOW_READY:0))
                kh_fatal(g,"Arena guest Shadow Counter cue followed the guest clock at host tick %u",updates[i].tick);
        }
    }
    if(shadow_status(&guest_round_clock.shadow[1],1114)!=SHADOW_READY ||
       shadow_status(&guest_round_clock.shadow[1],1115))
        kh_fatal(g,"Arena guest Shadow Counter deadline must use the host tick");
    ++mp_generation;
    mp_result=arena_guest_hp_ready=0;
    char opening[65]={0};
    memcpy(opening,net_header,18);
    put32(opening+18,2);
    u16 place=mp_places[mp.arena];
    opening[30]=place>>8;opening[31]=(u8)place;
    mp_remote_room=0;
    mp_departure=1;
    opening[32]=3;
    put32(opening+22,2010);
    opening[48]=40;
    if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena early result fixture packet");
    guest_frame(g,799,0,0,0);
    if(mp_result || arena_guest_hp_ready)
        kh_fatal(g,"Arena guest accepted a result before entering the match");
    opening[32]=16+mp_pick;
    put32(opening+22,1999);
    if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena admission fixture packet");
    guest_frame(g,800,0,0,0);
    if(mp_remote_room!=place) kh_fatal(g,"An early result invalidated the Arena admission");
    mp_departure=0;
    opening[32]=3;
    put32(opening+22,2011);
    if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena loading result fixture packet");
    guest_frame(g,801,0,0,0);
    if(mp_result || arena_guest_hp_ready)
        kh_fatal(g,"Arena guest accepted a result during the field load");
    const u8 loading_states[]={ARENA_INTRO_PACKET,1,3};
    for(unsigned i=0;i<sizeof loading_states;i++){
        opening[32]=(char)loading_states[i];
        put32(opening+22,2012+i);
        put32(opening+45,(1<<16)|(1<<8)|40);
        if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena loading snapshot fixture packet");
    }
    guest_frame(g,802,0,0,0);
    if(mp_result || arena_guest_hp_ready || arena_intro_frames)
        kh_fatal(g,"Arena loading snapshots enabled a result before the guest field was ready");
    fprintf(stderr,"Arena admission fixture rejected results before joining and during loading\n");
    const u32 full_time=(u32)mp_seconds[mp.time]*1000;
    const u8 opening_states[]={ARENA_INTRO_PACKET,ARENA_CLOCK_PACKET,1};
    for(unsigned step=0;step<sizeof opening_states;step++){
        opening[32]=(char)opening_states[step];
        put32(opening+22,step?2001:2000);
        memset(opening+33,0,sizeof opening-33);
        if(step==1){
            put32(opening+33,full_time);
            opening[37]=1;
        }else{
            put32(opening+45,(step?0:(1<<16)|(1<<8))|40);
            opening[64]=40;
        }
        if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena opening clock fixture packet");
        guest_frame(g,803+step,members,members+0xe00,place);
        if(!arena_guest_hp_ready || arena_hp[0]!=40 || arena_hp[1]!=40)
            kh_fatal(g,"Arena guest did not receive full health on entering the field");
        if(arena_intro_frames!=(step<2)) kh_fatal(g,"Arena clock packet changed the countdown");
        if(step && (guest_round_clock.tick!=2001 || guest_round_clock.remaining_ms!=full_time))
            kh_fatal(g,"Arena guest lost the opening clock before Fight");
    }
    const struct { u8 epoch,state,host_hp,guest_hp,result; } endings[]={
        {3,3,0,40,0},
        {2,1,255,40,0},
        {2,3,40,0,0},
        {2,2,25,20,2},
        {2,1,40,40,2},
        {3,1,40,40,0},
    };
    int expected_host=40,expected_guest=40;
    for(unsigned i=0;i<sizeof endings/sizeof *endings;i++){
        put32(opening+18,endings[i].epoch);
        put32(opening+22,2020+i);
        opening[32]=endings[i].state;
        put32(opening+45,endings[i].host_hp);
        put32(opening+61,endings[i].guest_hp);
        if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena result epoch fixture packet");
        guest_frame(g,806+i,members,members+0xe00,place);
        if(i==3 || i==5){expected_host=endings[i].host_hp;expected_guest=endings[i].guest_hp;}
        if(mp_result!=endings[i].result || arena_hp[0]!=expected_host || arena_hp[1]!=expected_guest)
            kh_fatal(g,"Arena guest health and result became inconsistent at result check %u",i);
    }
    fprintf(stderr,"Arena result fixture verified current round, final health, and clean restart\n");
    put32(opening+22,2030);
    opening[32]=(char)ARENA_LEAVE_PACKET;
    opening[33]=2;
    put32(opening+45,ARENA_WIRE_RESULT|(1u<<8)|(1u<<10)|19);
    put32(opening+61,0);
    if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena departure result fixture packet");
    guest_frame(g,812,members,members+0xe00,place);
    if(mp_result!=2 || arena_result_peer_end!=ARENA_PEER_LEFT || arena_round!=1 ||
       arena_hp[0]!=19 || arena_hp[1] || arena_score[0]!=1 || arena_score[1])
        kh_fatal(g,"Arena guest lost the final result when the host left");
    mp_result=arena_result_peer_end=0;
    fprintf(stderr,"Arena departure fixture preserved the knockout, final HP, and score\n");
    mp.hp=MP_HP_360;
    mp_remote_room=place;
    ++mp_generation;
    arena_guest_hp_ready=0;
    const struct { unsigned state,host,guest; } wide[]={
        {ARENA_INTRO_PACKET,360,360},{1,360,360},{1,275,249},{2,275,249}
    };
    for(unsigned i=0;i<sizeof wide/sizeof *wide;i++){
        put32(opening+18,4);
        put32(opening+22,3000+i);
        opening[32]=(char)arena_wide_state(wide[i].state,wide[i].host,wide[i].guest);
        memset(opening+33,0,sizeof opening-33);
        put32(opening+45,(wide[i].host&255)|(i==0?(1u<<16)|(1u<<8):
                                          i==3?ARENA_WIRE_RESULT|(1u<<8)|(1u<<10):0));
        opening[64]=(char)wide[i].guest;
        if(send(wire[1],opening,sizeof opening,0)!=sizeof opening) kh_fatal(g,"Arena 360 HP fixture packet");
        guest_frame(g,820+i,members,members+0xe00,place);
        if(!arena_guest_hp_ready || arena_hp[0]!=(int)wide[i].host || arena_hp[1]!=(int)wide[i].guest ||
           arena_intro_frames!=(i==0) || mp_result!=(i==3?2:0))
            kh_fatal(g,"Arena 360 HP fixture lost health or round state at step %u",i);
    }
    fprintf(stderr,"Arena 360 HP fixture verified countdown, damage past 255 HP, and final score\n");
    mp_result=0;
    arena_guest_camera(g,0,0,0);
    close(wire[0]); close(wire[1]);
    coop_fd=previous_fd;
    mp.coop=previous_coop;
    mp.hp=previous_hp;
    mp_session=mp_guest=arena_guest_hp_ready=mp_remote_room=0;
    fprintf(stderr,"Arena guest portrait fixture verified newest hurt cues, timing and healing\n");
    return 0;
}
