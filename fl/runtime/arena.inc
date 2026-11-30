static u64 roster_player;
static char roster_names[64];
static unsigned char mp_saved_row[96];
static unsigned char arena_start[0x10fc0];
static int arena_nmc_room;
static int arena_partner_final_ko;
/* Start above verified ground so KH2 settles both fighters onto the floor. */
static const float arena_spawns[MP_ARENAS][2][3]={
    {{-1475,-12,-1050},{-500,-7,-1050}},
    {{-1475,-12,-1050},{-500,-7,-1050}},
    {{0,-12,-900},{0,-12,900}},
    {{-1500,-12,100},{-300,-12,100}},
    {{-1450,-912,1100},{-250,-912,1100}},
    {{0,-12,600},{0,-12,-750}},
};
static const float arena_duo_spawns[3][3]={
    {-1460,-12,-820},{-1000,-12,-1050},{-1350,-12,-600},
};
static const float arena_solo_final_spawns[2][3]={
    {-700,-12,-380},{170,-12,-380},
};
enum { GAUNTLET_DUO_MAX_HIT=CHALLENGE_HP/4 };
static float arena_round_spawns[2][3];


#include "roster.inc"

int kh_mp_arena_active(void){return mp_session && !mp.coop;}
int kh_arena_round_pending(void){
    return mp_seen_field && kh_mp_arena_active() && !mp_departure && arena_awaiting_round();
}
int kh_route_arena_result(void){return kh_mp_arena_active() && mp_result>=2 && mp_result<=4;}
int kh_arena_blocks_item_task(KCtx *g,u64 actor){
    return (mp_guest || mp_result || arena_pause_at || arena_practice_paused()) &&
           kh_mp_arena_active() && !mp_departure && actor &&
           (actor==rd64(g,GS_BASE+0x2a11100) || actor==rd64(g,GS_BASE+0x2a239b0));
}
int kh_arena_spectating(void){return kh_mp_arena_active() && arena_watch;}
int kh_arena_nmc_room(void){return kh_mp_arena_active() && arena_nmc_room;}

void orig_f_4e5600(KCtx *g);
void f_4e5600(KCtx *g){
    /* The platform's Settings shortcut also tests Square. Keep the combat input intact. */
    if(kh_mp_arena_active() && !mp_departure &&
       rd64(g,KH_RSP(g))==GS_BASE+0x14ebdc && rd16(g,GS_BASE+0x782758)==0x8000){
        SET_RAX(g,0);
        KH_RET(g);
        return;
    }
    orig_f_4e5600(g);
}

static u64 arena_find_opponent(KCtx *g,u64 slot){
    KCtx lookup=*g;
    u64 actor=rd64(g,GS_BASE+0x2a171c8);
    for(int i=0;actor && i<512;i++){
        if(!GA_OK(actor) || !GA_OK(actor+0xa94)) return 0;
        if(arena_is_battle_sheet(rd64(g,actor+0x5c0)) &&
           kh_call(&lookup,GS_BASE+0x4ad270,rd32(g,actor+8),0,0,0)==slot) return actor;
        u32 next=rd32(g,actor+0xa90);
        actor=next?kh_call(&lookup,GS_BASE+0x4ad270,next,0,0,0):0;
    }
    return 0;
}
static int arena_max_hp(int side){
    if(!challenge_stage) return mp_max_hp(&mp);
    return side?challenge_fight()->hp:challenge_max_hp();
}
static void arena_sync_hp(KCtx *g,u64 host,u64 member){
    const u64 actors[]={host,member};
    for(int side=0;side<2;side++){
        if(!actors[side] || (side && arena_partner() && !arena_hp[side])) continue;
        u64 sheet=rd64(g,actors[side]+0x5c0);
        if(!GA_OK(sheet) || !GA_OK(sheet+7)) continue;
        int max=arena_max_hp(side);
        wr32(g,sheet+4,max);
        /* Keep native hit reactions available after the dummy's displayed health bottoms out. */
        int hp_now=side && arena_combo_dummy() && arena_hp[side]<=1?max:arena_hp[side];
        wr32(g,sheet,hp_now>0?hp_now:1);
    }
    if(arena_extra_actor && arena_extra_hp>0){
        u64 sheet=rd64(g,arena_extra_actor+0x5c0);
        if(!arena_is_battle_sheet(sheet)) return;
        wr32(g,sheet+4,challenge_fight()->partner_hp);
        wr32(g,sheet,arena_extra_hp);
    }
}
enum { COMBO_HUD_HIDDEN=UINT16_MAX };
typedef struct { u16 hits,juggle; int damage; } ComboDummyHud;
_Static_assert(sizeof(ComboDummyHud)==8,"combo recap fits one atomic word");
static _Atomic ComboDummyHud combo_dummy_hud=(ComboDummyHud){.hits=COMBO_HUD_HIDDEN};
static _Atomic ComboDummyHud combo_dummy_best;
static _Atomic u16 combo_dummy_longest;
static struct { ComboDummyHud score; unsigned style; u32 hit_gaps; } combo_dummy_last;
static _Atomic u32 combo_dummy_hit_gaps_hud;
static u32 combo_dummy_hit_gaps;
static u16 combo_dummy_juggle;
static int combo_dummy_gap_reversed,combo_dummy_mixed_next;
static u64 combo_dummy_last_air_frame,combo_dummy_guard_until;
static int combo_dummy_hold_position;
static float practice_reset_point[2][3];
static float practice_reset_yaw[2];
static int practice_reset_saved;
enum { RESET_NOTICE_SAVED=1, RESET_NOTICE_CLEARED, RESET_NOTICE_LAND };
static struct { unsigned kind; u64 until; } practice_reset_notice;
static _Atomic unsigned spar_reset_hud;
enum { ARENA_COMBO_TIMEOUT=150, COMBO_STYLE_MOVES=5, COMBO_STYLE_POINTS=100/COMBO_STYLE_MOVES,
       COMBO_HUD_STYLE_MASK=127, COMBO_HUD_TIMED_GUARD=1<<7,
       COMBO_HUD_ACTIVE=1<<8, COMBO_HUD_REACTIVE=1<<9, COMBO_HUD_GAP_SHIFT=10, COMBO_HUD_GAP_MASK=1023,
       COMBO_HUD_READY_SHIFT=20, COMBO_HUD_READY_MASK=255, COMBO_HUD_REVERSAL=1<<28,
       COMBO_HUD_RESET_SAVED=1<<29, COMBO_HUD_NEEDS_GROUND=1<<30, COMBO_HUD_MIXED=1u<<31,
       COMBO_HUD_GAP_MAX=999, COMBO_HUD_TIMED_OUT=COMBO_HUD_READY_MASK, COMBO_HUD_FRAME_MAX=COMBO_HUD_TIMED_OUT-1 };
_Static_assert(COMBO_STYLE_MOVES*COMBO_STYLE_POINTS<=COMBO_HUD_STYLE_MASK,"Style fits the combo HUD");
typedef struct {
    u32 moves[COMBO_STYLE_MOVES];
    u64 last_hit;
    unsigned count;
} ArenaComboStyle;
static ArenaComboStyle combo_style[2];
static unsigned arena_guest_style[2];
static unsigned arena_guest_guard[2];
static _Atomic unsigned combo_style_hud;
static _Atomic unsigned shadow_counter_hud;
static _Atomic unsigned arena_intro_hud;
static _Atomic ArenaCounterCue arena_counter_hud;
typedef struct { u8 active,seconds,round,total,you,foe,ladder,padding; } ArenaClockDisplay;
_Static_assert(sizeof(ArenaClockDisplay)==8,"round clock HUD fits one atomic word");
static _Atomic ArenaClockDisplay pvp_clock_hud;
enum { ARENA_CLOCK_HZ=60 };

static int arena_fighter(int side){
    return side?(mp_guest?mp_pick:mp_peer):mp.fighter;
}

static int arena_dark_riku(int side){
    int appearance=arena_fighter(side);
    return appearance==MP_RIKU_DARK || arena_riku_uses_shared(appearance,side);
}

static ComboDummyHud combo_dummy_score(void){
    /* shortcut: the HUD caps hit counts at 65534, widen it if drills need longer combos. */
    int hits=practice_hits[0];
    return (ComboDummyHud){.hits=hits<COMBO_HUD_HIDDEN?hits:COMBO_HUD_HIDDEN-1,
                           .juggle=combo_dummy_juggle,.damage=practice_damage[0]};
}

static void combo_dummy_record(u64 frame){
    ComboDummyHud attempt=combo_dummy_score();
    combo_dummy_last.score=attempt;
    combo_dummy_last.style=combo_style[0].count*COMBO_STYLE_POINTS;
    combo_dummy_last.hit_gaps=combo_dummy_hit_gaps;
    ComboDummyHud best=atomic_load(&combo_dummy_best);
    if(attempt.damage>best.damage || (attempt.damage==best.damage && attempt.hits>best.hits)){
        best.hits=attempt.hits;
        best.damage=attempt.damage;
        if(test_log) fprintf(stderr,"combo dummy best hits=%d damage=%d frame=%llu\n",
                             best.hits,best.damage,(unsigned long long)frame);
    }
    if(attempt.juggle>best.juggle) best.juggle=attempt.juggle;
    if(attempt.hits>atomic_load(&combo_dummy_longest)){
        atomic_store(&combo_dummy_longest,attempt.hits);
        if(test_log) fprintf(stderr,"combo dummy longest hits=%u frame=%llu\n",
                             (unsigned)attempt.hits,(unsigned long long)frame);
    }
    atomic_store(&combo_dummy_best,best);
    if(test_log) fprintf(stderr,"combo dummy juggle=%u best=%u frame=%llu\n",
                         (unsigned)attempt.juggle,(unsigned)best.juggle,(unsigned long long)frame);
}

static void combo_dummy_reset_attempt(void){
    practice_combo_last_hit=practice_combo_ended_at=combo_dummy_last_air_frame=0;
    practice_combo_active=0;
    practice_combo_gap=practice_combo_recovery=0;
    combo_dummy_gap_reversed=0;
    combo_dummy_guard_until=0;
    combo_dummy_juggle=0;
    combo_dummy_hit_gaps=0;
    practice_hits[0]=practice_damage[0]=0;
    combo_style[0].count=0;
    arena_hp[1]=arena_max_hp(1);
}

static void arena_counter_defended(int target,unsigned kind,u64 frame){
    if(!mp_result && !arena_result_leaving && arena_duel_rules())
        arena_counter[target]=(ArenaCounter){.opened_at=frame,.until=frame+ARENA_COUNTER_WINDOW,.cue={.kind=kind}};
}

static u32 arena_remaining_ms(u64 deadline,u64 now){
    return deadline>now?(u32)((deadline-now+999999)/1000000):0;
}

static u64 arena_round_now(void){
    return arena_combat_frames*1000000000ull/ARENA_CLOCK_HZ;
}
enum { ARENA_REVERSAL_FRAMES=12, ARENA_EVADE_REARM=24, ARENA_EVADE_SPEED=9 };
enum { ARENA_HOODED_LINK_STAGGER=24 };
enum { KAIRI_EVADE_MOTION=814, KH2_RIKU_BACKSTEP_MOTION=46, ARENA_HOST_AUTOGUARD_MOTION=42 };
static _Atomic int arena_reversal_pressed;
static u64 arena_reversal_at[2];
static u64 arena_counted_reversal[2];
static unsigned arena_reversal_serial[2];
static int arena_reversal_held[2];
typedef struct { float x,z,dx,dz; int rolling; } ArenaEvadePath;
static ArenaEvadePath arena_evade_path[2];
static unsigned arena_guest_reversal[2];
static u64 arena_jump_actor;
static float arena_jump_y;
enum { ARENA_GUARD_FRAMES=8, ARENA_KH2_RIKU_GUARD_FRAMES=12, ARENA_GUARD_REARM=24, ARENA_GUARD_RECOIL=12 };
enum { ARENA_GUARD_ACTIVE=1, ARENA_GUARD_BLOCKED=2 };
static _Atomic int arena_guard_pressed;
static struct { u64 until,ready,blocked_until,recoil_until; int held; } arena_guard[2];
enum { ARENA_DASH_FRAMES=14, ARENA_HOODED_DASH_FRAMES=18, ARENA_DASH_REARM=42, ARENA_DASH_GAP=110 };
static _Atomic int arena_dash_pressed;
static struct { u64 until,ready; int held; } arena_dash[2];
static int arena_guest_dash[2];
typedef struct { u16 buttons; u8 rt,enabled; s16 x,y; } ArenaSparPad;
_Static_assert(sizeof(ArenaSparPad)==8,"one atomic sparring pad sample");
static _Atomic ArenaSparPad arena_spar_pad;
static int arena_sparring;
static u64 arena_spar_start;
static u64 arena_watch_advance_at;
enum { ARENA_WATCH_RESULT_FRAMES=180 };
static unsigned arena_watch_defense_opening;
enum { ARENA_CPU_DASH_PROGRESS=48, ARENA_CPU_TARGET_DRIFT=80, ARENA_CPU_DETOUR_FRAMES=32,
       ARENA_CPU_RESET_COOLDOWN=180 };
typedef struct {
    u64 next_attack,next_defense,next_jump,jump_at,next_recovery,last_counter,detour_until;
    u64 buffered_counter,next_recovery_punish;
    int detour_key;
    unsigned reactions,stalled_dashes;
    float dash_distance,dash_target_x,dash_target_z;
} ArenaCpu;
static ArenaCpu arena_cpu_ai[2];

static unsigned arena_player_evade_slot(unsigned motion){
    if(mp.fighter==MP_RIKU || mp.fighter==MP_RIKU_DARK) return 696;
    if(mp.fighter==MP_KAIRI) return KAIRI_EVADE_MOTION;
    if(mp.fighter==MP_RIKU_KH2) return KH2_RIKU_BACKSTEP_MOTION;
    return motion;
}

static u64 arena_player_opponent(KCtx *g,u64 primary){
    if(!arena_extra_hp || !arena_extra_actor) return primary;
    if(!primary || !arena_hp[1]) return arena_extra_actor;
    u32 target_id;
    KCtx lookup=*g;
    if(kh_route_lock_on(g,&target_id) &&
       kh_call(&lookup,GS_BASE+0x4ad270,target_id,0,0,0)==arena_extra_actor) return arena_extra_actor;
    return primary;
}

static int arena_host_hit_recovery(KCtx *g,u64 actor,unsigned motion){
    /* The player also uses these slots during a jump, with native action control available. */
    return arena_player_tech() && arena_hurt_until[0] && roster_picks[0]<MP_NETWORK_PLAYABLE &&
           (duel_hit_motion(motion) || motion==ARENA_HOST_AUTOGUARD_MOTION) && !(rd32(g,actor+0x18c)&4);
}

unsigned kh_arena_native_pad(KCtx *g,unsigned buttons,u8 *lt,int rt){
    if(!kh_mp_arena_active() || roster_local || mp_departure) return buttons;
    if(mp_guest) return buttons&~0x7000;
    int tech=arena_player_tech();
    int native_guard=!tech && !challenge_stage && mp.fighter==0;
    int reversal=tech && (buttons&0x4000) && rt>=128;
    int guard=tech && !reversal && (buttons&0x4100)==0x4100;
    int dash=(tech || arena_combo_dummy()) && !(buttons&0x4000) && (buttons&0x2000) && *lt>=128;
    atomic_store(&arena_reversal_pressed,reversal);
    atomic_store(&arena_guard_pressed,guard);
    atomic_store(&arena_dash_pressed,dash);
    atomic_store(&arena_evade_pressed,!native_guard && !reversal && !guard && (buttons&0x4000));
    static int attack_held;
    int attack=!dash && (buttons&0x2000);
    int pressed=attack && !attack_held;
    attack_held=attack;
    u64 actor=net_host;
    int buffer_attack=arena_local_attack_buffer() || arena_watch;
    int kh2_riku=kh_arena_kh2_riku_active();
    if((buffer_attack || kh2_riku) && arena_deadline && actor && !arena_intro_frames && !mp_result &&
       !arena_result_leaving && !atomic_load(&arena_reconnecting) && !arena_practice_paused()){
        enum { NATIVE_ATTACK_RECOVERY_LIMIT=60, NATIVE_ATTACK_PULSE_FRAMES=2, NATIVE_ATTACK_RETRY_FRAMES=4 };
        u64 frame=kh_game_frames();
        unsigned motion=rd32(g,actor+0x184);
        /* A native roll may still own the controls after the Arena's sidestep window. */
        int roll=arena_reversal_at[0] && frame-arena_reversal_at[0]<NATIVE_ATTACK_RECOVERY_LIMIT &&
                 motion==arena_player_evade_slot(roster_picks[0]==0?696:814);
        int hurt=arena_host_hit_recovery(g,actor,motion);
        int locked=arena_attack_locked(0,frame) || roll || hurt;
        int strike=(motion>=600 && motion<688) || motion==724 || motion==728 || motion==732 || motion==736;
        float phase=strike?roster_float(g,actor+0x19c):0;
        ArenaCpu *cpu=&arena_cpu_ai[0];
        const ArenaCounter *counter=&arena_counter[0];
        int counter_tap=arena_watch && counter->cue.kind && !counter->cue.damage && frame<counter->until &&
                        cpu->last_counter==counter->opened_at && cpu->buffered_counter!=counter->opened_at;
        static unsigned queued_motion;
        static float queued_phase;
        static u64 queued_retry;
        if(arena_watch && (atomic_load(&native_local_attack_until) || atomic_load(&native_local_attack_pulse_until)) &&
           (frame>=counter->until || counter->cue.damage || cpu->buffered_counter!=counter->opened_at)){
            atomic_store(&native_local_attack_until,0);
            atomic_store(&native_local_attack_pulse_until,0);
        }
        if(frame>=atomic_load(&native_local_attack_until)) queued_motion=0;
        /* A new motion, or a restart of the same slot, acknowledges the tap. */
        if(queued_motion && strike){
            if(motion!=queued_motion || phase+1<queued_phase){
                if(arena_watch && test_log)
                    fprintf(stderr,"arena CPU buffered counter started opened=%llu frame=%llu\n",
                            (unsigned long long)cpu->buffered_counter,(unsigned long long)frame);
                atomic_store(&native_local_attack_until,0);
                atomic_store(&native_local_attack_pulse_until,0);
                queued_motion=0;
            }else queued_phase=phase;
        }
        /* Retry one CPU counter tap through native recoil while the opening is active. */
        int kh2_opener=kh2_riku && motion==KH2_RIKU_OPENER_MOTION;
        if(pressed && (arena_watch?counter_tap:buffer_attack?(locked || strike):kh2_opener && !locked)){
            if(counter_tap) cpu->buffered_counter=counter->opened_at;
            atomic_store(&native_local_attack_until,counter_tap?counter->until:frame+NATIVE_ATTACK_RECOVERY_LIMIT);
            queued_motion=locked?0:motion;
            queued_phase=phase;
            queued_retry=frame+NATIVE_ATTACK_RETRY_FRAMES;
        }
        if(kh2_opener && !locked && !dash && !(buttons&0x4000) && phase>=22 && phase<46 &&
           (pressed || queued_motion==motion)){
            /* The variant has a separate second swing with no player combo input trigger. */
            arena_play_motion(g,actor,KH2_RIKU_FOLLOWUP_MOTION);
            arena_clear_local_attack();
            queued_motion=0;
            buttons&=~0x2000u;
        }else if(buffer_attack && locked){
            u64 until=atomic_load(&native_local_attack_until);
            if(hurt && frame<until)
                atomic_compare_exchange_strong(&native_local_attack_until,&until,frame+NATIVE_ATTACK_RECOVERY_LIMIT);
            atomic_store(&native_local_attack_pulse_until,0);
            buttons&=~0x2000u;
        }else if(buffer_attack && !dash){
            /* The pose can leave its strike slot before the native controller takes Attack. */
            if(queued_motion && frame>=queued_retry){
                queued_retry=frame+NATIVE_ATTACK_RETRY_FRAMES;
                atomic_store(&native_local_attack_pulse_until,frame+NATIVE_ATTACK_PULSE_FRAMES);
            }else if(!queued_motion && !strike && frame<atomic_exchange(&native_local_attack_until,0))
                atomic_store(&native_local_attack_pulse_until,frame+NATIVE_ATTACK_PULSE_FRAMES);
            if(frame<atomic_load(&native_local_attack_pulse_until)) buttons|=0x2000u;
            if(!strike && (buttons&0x2000) && !arena_watch &&
               arena_lock_record && net_member && arena_lock_target==net_member)
                roster_face(g,actor,net_member);
        }
    }
    if(guard) buttons&=~0x100u;
    if(dash){ buttons&=~0x2000u; *lt=0; }
    return (buttons&~(native_guard?0x3000u:0x7000u)) | ((buttons&0x2000)>>1) | ((buttons&0x1000)<<1);
}

void kh_arena_spar_input(KCtx *g,u16 *buttons,u8 *lt,u8 *rt,s16 *x,s16 *y){
    if(kh_mp_arena_active() && !mp_guest && kh_game_frames()<arena_stagger_until[0]){
        *buttons&=~0x1000u;
        *x=*y=0;
        return;
    }
    ArenaSparPad pad=atomic_load(&arena_spar_pad);
    if((!pad.enabled && !arena_watch) || !mp_session || mp_departure || mp_result || arena_result_leaving ||
       arena_practice_paused() || field_blocked(g,0)) return;
    if(arena_watch){
        /* Keep camera recenter. The native camp menu expects a campaign party. */
        *buttons&=0x80u;
        *lt=0;
    }else *buttons&=~0xf200u;
    *buttons|=pad.buttons;
    *rt=pad.rt; *x=pad.x; *y=pad.y;
}

static void arena_spar_approach(KCtx *g,ArenaSparPad *pad,float dx,float dz){
    float yaw=0;
    kh_route_camera_yaw(g,&yaw);
    float angle=atan2f(dx,dz)-yaw;
    pad->x=(s16)(sinf(angle)*30000);
    pad->y=(s16)(cosf(angle)*30000);
}

static int arena_attack_phase(KCtx *g,u64 opponent,int side,int recovery){
    unsigned motion=rd32(g,opponent+0x184),reaction=0;
    float phase=roster_float(g,opponent+0x19c);
    if(arena_roster_tech(roster_picks[!side],!side)){
        const RFighter *fighter=&roster[!side];
        if(fighter->actor!=opponent || fighter->hit || !roster_attack_bank(fighter->bank)) return 0;
        int last_contact=-1;
        for(unsigned i=0;i<fighter->count;i++){
            const RContact *contact=&fighter->rows[i];
            if(contact->bank!=fighter->bank) continue;
            if(!recovery){
                if(phase>=contact->begin-5 && phase<contact->begin) return 1;
            }else{
                /* An open contact has no authored end from which to time a punish. */
                if(contact->end<contact->begin) return 0;
                if(contact->end>last_contact) last_contact=contact->end;
            }
        }
        return recovery && last_contact>=0 && phase>last_contact && phase<=last_contact+12;
    }
    if(side && motion>=600 && motion<688){
        reaction=motion==616?20:motion==620?16:13;
        /* Kairi's slash lands later than the other fighters using this slot. */
        if(motion==612 && arena_fighter(0)==MP_KAIRI) reaction=20;
        if(motion==620){
            /* The finisher's contact frame depends on the fighter's motion bank. */
            if(roster_picks[0]==0) reaction=21;
            else if(roster_picks[0]==1) reaction=29;
            else if(roster_picks[0]==MP_KAIRI) reaction=25;
        }
    }
    if(side && (motion==724 || motion==728)) reaction=motion==724?12:8;
    if(!side && motion>=201 && motion<=206) reaction=motion==201?11:motion==202?8:10;
    if(!reaction) return 0;
    return recovery ? phase>=reaction+10 && phase<reaction+22 : phase>=reaction && phase<reaction+6;
}

static int arena_roster_ready(int side,u64 frame){
    const RFighter *fighter=&roster[side];
    return !arena_roster_dash_supported(roster_picks[side],side) ||
           (!fighter->recovering && (!roster_attack_bank(fighter->bank) || frame>=fighter->until));
}

static int arena_cpu_dash(KCtx *g,int side,u64 frame,u64 actor,u64 opponent,float distance){
    ArenaCpu *cpu=&arena_cpu_ai[side];
    if(!cpu->dash_distance) return 'H';
    float ox=roster_float(g,opponent+0x670),oz=roster_float(g,opponent+0x678);
    float x=ox-cpu->dash_target_x,z=oz-cpu->dash_target_z;
    int stalled=distance+ARENA_CPU_DASH_PROGRESS>=cpu->dash_distance &&
                x*x+z*z<=ARENA_CPU_TARGET_DRIFT*ARENA_CPU_TARGET_DRIFT;
    cpu->stalled_dashes=stalled?cpu->stalled_dashes+1:0;
    if(stalled && cpu->stalled_dashes<=2){
        float dx=ox-roster_float(g,actor+0x670),dz=oz-roster_float(g,actor+0x678);
        int heading=(int)lroundf(atan2f(dx,dz)/guest_heading_unit);
        int turn=(cpu->stalled_dashes+side)&1?4:12;
        cpu->detour_key=GUEST_HEADING_FIRST+((heading+turn)&15);
        cpu->detour_until=frame+ARENA_CPU_DETOUR_FRAMES;
        /* Check the next dash after the detour, never the old sample twice. */
        cpu->dash_distance=0;
        if(test_log) fprintf(stderr,"arena CPU detour side=%d frame=%llu direction=%d distance=%.1f\n",side,
                             (unsigned long long)frame,cpu->detour_key-GUEST_HEADING_FIRST,distance);
        return cpu->detour_key;
    }
    if(cpu->stalled_dashes<3 || frame<cpu->next_recovery) return 'H';
    const float (*starts)[3]=arena_spawns[arena_map()];
    float own=hypotf(ox-starts[side][0],oz-starts[side][2]);
    float other=hypotf(ox-starts[!side][0],oz-starts[!side][2]);
    const float *spawn=starts[own<180 || (other>=180 && other<own)?!side:side];
    if(side) duel_release(g);
    memcpy(hp(g,actor+0x670),spawn,sizeof starts[side]);
    arena_reset_fighter(g,actor);
    roster_face(g,actor,opponent);
    cpu->dash_distance=0;
    cpu->stalled_dashes=0;
    cpu->jump_at=0;
    cpu->next_attack=frame+18;
    cpu->next_recovery=frame+ARENA_CPU_RESET_COOLDOWN;
    if(test_log) fprintf(stderr,"arena CPU repositioned side=%d frame=%llu distance=%.1f\n",side,
                         (unsigned long long)frame,distance);
    return '.';
}

static int arena_cpu_missed_defense(int side,u64 frame){
    if(arena_guarding(side,frame) || arena_evading(side,frame)) return 0;
    u64 reversal=arena_reversal_at[side];
    if(reversal && frame>=reversal+ARENA_REVERSAL_FRAMES && frame<reversal+ARENA_EVADE_REARM)
        return arena_counted_reversal[side]!=reversal?ARENA_COUNTER_REVERSAL:0;
    if(arena_guard[side].until && frame>=arena_guard[side].until && frame<arena_guard[side].ready &&
       !arena_guard[side].blocked_until) return ARENA_COUNTER_GUARD;
    return 0;
}

static int arena_cpu_move(KCtx *g,int side,u64 frame,u64 actor,u64 opponent,float dx,float dz,float distance){
    ArenaCpu *cpu=&arena_cpu_ai[side];
    if(arena_attack_locked(side,frame) || !arena_roster_ready(side,frame)) return '.';
    unsigned own_motion=rd32(g,actor+0x184);
    if(side?arena_guest_hit_recovery(g,actor):arena_host_hit_recovery(g,actor,own_motion)) return '.';
    int expert=arena_expert_or_higher(side);
    int master=arena_cpu_difficulty(side)==MP_MASTER_SPAR;
    float ground_range=master?135:165;
    int technique_ready=frame>=arena_evade_end[side];
    int scripted=arena_roster_tech(roster_picks[side],side);
    int airborne=duel_airborne(g,actor);
    float height_gap=roster_float(g,opponent+0x674)-roster_float(g,actor+0x674);
    int in_air_attack_reach=fabsf(height_gap)<=185;
    int above_ground_reach=height_gap< -90;
    int can_jump=frame>=cpu->next_jump && distance<=(side?130:165);
    int jump_counter=expert && !scripted && can_jump && above_ground_reach && height_gap>=-ARENA_NATIVE_JUMP_HEIGHT;
    const ArenaCounter *counter=&arena_counter[side];
    int counter_now=!airborne && (fabsf(height_gap)<=110 || jump_counter) && frame<counter->until &&
                    counter->cue.kind && !counter->cue.damage &&
                    cpu->last_counter<counter->opened_at;
    int scripted_punish=(arena_watch || expert) && scripted && counter_now && counter->cue.kind==ARENA_COUNTER_REVERSAL;
    /* A confirmed counter can close distance as soon as Reversal travel ends. */
    int early_counter=(counter_now && !scripted) || scripted_punish;
    if(!technique_ready && !early_counter) return '.';
    /* Master keeps its counter opening if it can defend against the next wind-up. */
    int punish=expert && counter_now && distance<=ground_range;
    if((master || !punish) && technique_ready && !airborne && in_air_attack_reach && distance<230 &&
       frame>=cpu->next_defense && arena_attack_phase(g,opponent,side,0)){
        unsigned reaction=cpu->reactions++ + side;
        int reversal=reaction&1;
        /* Two Expert CPUs can mirror a fixed Guard/Reversal cycle indefinitely. */
        if(expert && arena_watch && reaction%5==4) reversal^=1;
        reversal|=expert && frame<arena_guard[side].ready;
        int delay=expert?(side?26:32):(side?45:58);
        if(master) delay=reversal?ARENA_EVADE_REARM:ARENA_GUARD_REARM;
        cpu->next_defense=frame+delay;
        if(test_log && punish) fprintf(stderr,"arena CPU defers counter side=%d frame=%llu\n",side,(unsigned long long)frame);
        return reversal?'V':'G';
    }
    /* The finisher pose can linger after the companion's attack script ends. */
    if((arena_watch || expert) && side && duel_attack_motion(own_motion) && rd64(g,actor+0x4b0)) return '.';
    if(distance<=165){
        cpu->dash_distance=0;
        cpu->stalled_dashes=0;
        cpu->detour_until=0;
    }else if(!airborne && frame<cpu->detour_until) return cpu->detour_key;
    if(technique_ready && !airborne && distance>=240 && distance<=1200 && frame>=arena_dash[side].ready &&
       fabsf(height_gap)<=110){
        return arena_cpu_dash(g,side,frame,actor,opponent,distance);
    }
    float attack_range=airborne && cpu->jump_at?(side?85:126):ground_range;
    if(distance>attack_range)
        return guest_heading_toward(dx,dz);
    if(side && !scripted && duel_actor==actor && frame-duel_last_attack<DUEL_ATTACK_COOLDOWN) return '.';
    int missed_defense=0,recovery_punish=0;
    if(master && !counter_now && !airborne && height_gap>=-90 && height_gap<=110 &&
       frame>=cpu->next_recovery_punish){
        missed_defense=arena_cpu_missed_defense(!side,frame);
        recovery_punish=missed_defense || arena_attack_phase(g,opponent,side,1);
    }
    if(!counter_now && !recovery_punish && frame<cpu->next_attack) return '.';
    int attack=scripted_punish?'U':'F';
    if(!airborne){
        cpu->jump_at=0;
        int opening_done=frame-arena_spar_start>=(side?360u:330u);
        int target_above=height_gap< -35;
        int ready=(rd32(g,actor+0x18c)&4) || own_motion<=2 || own_motion==214 ||
                  (side && arena_pvp_spar() && target_above && own_motion>=201 && own_motion<=203);
        if(!recovery_punish && (!counter_now || jump_counter || (!expert && counter->cue.kind==ARENA_COUNTER_GUARD)) &&
           can_jump && ready &&
           (target_above || (opening_done && distance>=(side?70:90)))){
            cpu->jump_at=frame;
            cpu->next_jump=frame+(expert?190:arena_pvp_spar()?330:255);
            /* The companion's native aerial string already includes its takeoff. */
            cpu->next_attack=frame+(side?(expert?80:arena_pvp_spar()?112:96):6);
            if(!side && test_log) fprintf(stderr,"arena CPU jump side=0 frame=%llu\n",(unsigned long long)frame);
            attack='J';
        }else if(above_ground_reach) return '.';
    }else if(!cpu->jump_at || !in_air_attack_reach) return '.';
    if(attack=='F'){
        int delay=expert?(arena_pvp_spar()?72:side?32:16):arena_pvp_spar()?112:side?52:27;
        if(master) delay-=arena_pvp_spar()?20:4;
        cpu->next_attack=frame+delay;
        if(scripted)
            cpu->next_attack+=roster[side].duration[roster[side].combo%3];
    }
    if(counter_now){
        cpu->last_counter=counter->opened_at;
        if(test_log) fprintf(stderr,"arena CPU counter try side=%d opened=%llu frame=%llu distance=%.1f\n",side,
                             (unsigned long long)counter->opened_at,(unsigned long long)frame,distance);
    }
    if(recovery_punish){
        cpu->next_recovery_punish=frame+36;
        if(test_log){
            if(missed_defense) fprintf(stderr,"arena CPU punishes missed %s side=%d frame=%llu\n",
                                      missed_defense==ARENA_COUNTER_GUARD?"Guard":"Reversal",side,(unsigned long long)frame);
            else fprintf(stderr,"arena CPU recovery punish side=%d frame=%llu\n",side,(unsigned long long)frame);
        }
    }
    roster_face(g,actor,opponent);
    return attack;
}

static int arena_practice_cpu_direction(KCtx *g,u64 frame,u64 actor,u64 player){
    int level=arena_cpu_level();
    if(!level || mp_result) return '.';
    if(level==3 && duel_airborne(g,actor)) return '.';
    float x=roster_float(g,player+0x670)-roster_float(g,actor+0x670);
    float z=roster_float(g,player+0x678)-roster_float(g,actor+0x678);
    if(x*x+z*z>100.f*100.f) return guest_heading_toward(x,z);
    float height=roster_float(g,actor+0x674)-roster_float(g,player+0x674);
    if(level==3 && height>=55.f && duel_airborne(g,player)){
        if(height<=ARENA_NATIVE_JUMP_HEIGHT && frame-duel_last_attack>=DUEL_ATTACK_COOLDOWN && !rd64(g,actor+0x4b0) &&
           !arena_guest_hit_recovery(g,actor)) return 'J';
        return '.';
    }
    return frame%(level==1?120:level==2?72:45)==0?'F':'.';
}

static void arena_spar_trace_motion(KCtx *g,u64 frame,u64 player,u64 opponent,float distance){
    static int last_motion[2]={-1,-1};
    const u64 actors[]={player,opponent};
    for(int side=0;side<2;side++){
        int motion=(int)rd32(g,actors[side]+0x184);
        if(motion!=last_motion[side]){
            last_motion[side]=motion;
            fprintf(stderr,"arena spar motion side=%d slot=%d frame=%llu distance=%.1f\n",
                    side,motion,(unsigned long long)frame,distance);
        }
    }
}

static void arena_spar_frame(KCtx *g,u64 frame,u64 player,u64 opponent,unsigned recovered){
    if((!arena_sparring && !arena_cpu_duel()) || !opponent) return;
    float dx=roster_float(g,opponent+0x670)-roster_float(g,player+0x670);
    float dz=roster_float(g,opponent+0x678)-roster_float(g,player+0x678);
    float distance=hypotf(dx,dz);
    if(arena_cpu_duel()){
        arena_cpu_keys[1]=recovered&2?'.':arena_cpu_move(g,1,frame,opponent,player,-dx,-dz,distance);
        if(!arena_watch){
            if(test_log) arena_spar_trace_motion(g,frame,player,opponent,distance);
            return;
        }
    }
    unsigned age=frame-arena_spar_start,beat=age%127;
    ArenaSparPad pad={.enabled=1};
    u32 target;
    if(arena_watch){
        arena_cpu_keys[0]=recovered&1?'.':arena_cpu_move(g,0,frame,player,opponent,dx,dz,distance);
        if(arena_cpu_keys[0]=='F') pad.buttons=0x2000;
        if(arena_cpu_keys[0]=='J') pad.buttons=0x1000;
        if((u8)arena_cpu_keys[0]>=GUEST_HEADING_FIRST){
            if(frame<arena_cpu_ai[0].detour_until){
                float heading=((u8)arena_cpu_keys[0]-GUEST_HEADING_FIRST)*guest_heading_unit;
                arena_spar_approach(g,&pad,sinf(heading),cosf(heading));
            }else arena_spar_approach(g,&pad,dx,dz);
        }
    }else if(beat>=8 && beat<=10 && !kh_route_lock_on(g,&target)){
        pad.buttons=0x200;
    }else if((beat>=22 && beat<=24 && (arena_sparring!=2 || age>=127)) || (beat>=43 && beat<=45) ||
             (beat>=69 && beat<=71) || (beat>=102 && beat<=104)){
        pad.buttons=0x2000;
    }else if((age<127 || distance<350) && beat>=34 && beat<=36){
        pad.buttons=0x4000;
    }else if((age<127 || distance<400) && beat>=52 && beat<=63){
        pad.rt=255;
        if(beat>=59) pad.buttons=0x4000;
    }else if(distance>450 && beat>=74 && beat<97){
        arena_spar_approach(g,&pad,dx,dz);
    }
    ArenaSparPad prev=atomic_exchange(&arena_spar_pad,pad);
    if(!test_log && arena_watch) return;
    const char *command=pad.buttons==0x4000?(pad.rt?"Reversal input":"Guard"):
                        pad.buttons==0x2000?(distance>240?"range attack":"attack"):NULL;
    if(command && prev.buttons!=pad.buttons)
        fprintf(stderr,"arena spar input=%s frame=%llu distance=%.1f\n",command,(unsigned long long)frame,distance);
    arena_spar_trace_motion(g,frame,player,opponent,distance);
}

static unsigned arena_pvp_style(int side,u64 frame){
    if(mp_guest) return arena_guest_style[side];
    ArenaComboStyle *style=&combo_style[side];
    return frame-style->last_hit<ARENA_COMBO_TIMEOUT?style->count:0;
}

/* Native fighter snapshots use only the low HP byte. Boss snapshots carry motion data. */
enum { ARENA_WIRE_STYLE_SHIFT=8, ARENA_WIRE_STYLE_MASK=7,
       ARENA_WIRE_REVERSAL_SHIFT=11, ARENA_WIRE_REVERSAL_ACTIVE=64, ARENA_WIRE_REVERSAL_MASK=63,
       ARENA_WIRE_GUARD_SHIFT=18, ARENA_WIRE_GUARD_MASK=3, ARENA_WIRE_DASH=1<<20,
       ARENA_WIRE_GUEST_AIR=1<<21, ARENA_WIRE_MOTION=1<<23,
       ARENA_WIRE_ROSTER_REVERSING=1<<23, ARENA_WIRE_RESULT_READY=1<<17, ARENA_WIRE_RESULT_VOTES_SHIFT=18 };
_Static_assert(COMBO_STYLE_MOVES<=ARENA_WIRE_STYLE_MASK,"Style fits the native snapshot");

static int arena_reversing(int side,u64 frame){
    return arena_reversal_at[side] && frame-arena_reversal_at[side]<ARENA_REVERSAL_FRAMES;
}

static int arena_evading(int side,u64 frame){
    return arena_evade_end[side]>frame+ARENA_REVERSAL_FRAMES;
}

static int arena_guarding(int side,u64 frame){
    return frame<arena_guard[side].until && frame>=arena_guard[side].blocked_until;
}
static int arena_dashing(int side,u64 frame){ return frame<arena_dash[side].until; }
static unsigned arena_guard_window(int side){
    return roster[side].shared_riku || arena_fighter(side)==MP_RIKU_KH2?ARENA_KH2_RIKU_GUARD_FRAMES:ARENA_GUARD_FRAMES;
}

static int arena_guard_close(KCtx *g,u64 defender,u64 attacker){
    float x=roster_float(g,defender+0x670)-roster_float(g,attacker+0x670);
    float z=roster_float(g,defender+0x678)-roster_float(g,attacker+0x678);
    return x*x+z*z<=240.f*240.f;
}

static int arena_attack_locked(int side,u64 frame){
    return arena_evading(side,frame) || arena_guarding(side,frame) || arena_dashing(side,frame) ||
           frame<arena_guard[side].recoil_until || frame<arena_stagger_until[side];
}

int kh_route_arena_opponent_windup(KCtx *g,u64 frame){
    int side=mp_guest;
    u64 actor=side?guest_motion_actor[1]:net_host;
    u64 opponent=side?guest_motion_actor[0]:net_member;
    if(!kh_mp_arena_active() || (practice && !arena_pvp_spar()) || mp_result || mp_departure ||
       (side?!atomic_load(&guest_controls):!arena_deadline || arena_intro_frames || arena_pause_at) ||
       !actor || !opponent || arena_attack_locked(side,frame) || frame<arena_evade_end[side] ||
       field_blocked(g,0)) return 0;
    float dx=roster_float(g,opponent+0x670)-roster_float(g,actor+0x670);
    float dz=roster_float(g,opponent+0x678)-roster_float(g,actor+0x678);
    if(dx*dx+dz*dz>=230.f*230.f) return 0;
    if(side){
        /* A mirrored motion starts when the snapshot arrives. React to its opening pose. */
        unsigned motion=rd32(g,opponent+0x184);
        return motion>=600 && motion<688 && roster_float(g,opponent+0x19c)<13.f;
    }
    return arena_attack_phase(g,opponent,0,0);
}

static float arena_dash_offset(KCtx *g,u64 actor,u64 other,float *x,float *z){
    if(!other || !(fabsf(roster_float(g,actor+0x674)-roster_float(g,other+0x674))<=110)) return 0;
    *x=roster_float(g,other+0x670)-roster_float(g,actor+0x670);
    *z=roster_float(g,other+0x678)-roster_float(g,actor+0x678);
    return hypotf(*x,*z);
}

static int arena_dash_has_space(float distance){
    return isfinite(distance) && distance>ARENA_DASH_GAP+1;
}

static int arena_dash_delta(KCtx *g,int side,u64 actor,u64 out,u64 frame){
    if(!arena_dashing(side,frame)) return 0;
    /* Feed native horizontal motion so the arena collision solver owns the step. */
    float x,z,distance=arena_dash_offset(g,actor,side?net_host:arena_player_opponent(g,net_member),&x,&z);
    int advance=arena_dash_has_space(distance);
    float remaining=distance-ARENA_DASH_GAP;
    if(arena_dashing(1-side,frame)) remaining*=0.5f;
    float step=roster[side].shared_riku || arena_fighter(side)==MP_HOODED_RIKU?56:45;
    float scale=advance?fminf(step,remaining)/distance:0;
    roster_set(g,out,advance?x*scale:0);
    roster_set(g,out+8,advance?z*scale:0);
    return 1;
}

static void arena_start_evade(KCtx *g,int side,u64 actor,float dx,float dz,u64 frame){
    arena_evade_end[side]=frame+ARENA_EVADE_REARM;
    arena_evade_path[side]=(ArenaEvadePath){roster_float(g,actor+0x670),roster_float(g,actor+0x678),dx,dz,0};
}

static void arena_reversal_step(KCtx *g,int side,u64 actor,u64 opponent,u64 frame){
    float dx=roster_float(g,actor+0x670)-roster_float(g,opponent+0x670);
    float dz=roster_float(g,actor+0x678)-roster_float(g,opponent+0x678);
    float heading=dx || dz?atan2f(dz,-dx):roster_float(g,actor+0x68c)+1.5707963f;
    arena_start_evade(g,side,actor,sinf(heading),cosf(heading),frame);
    if(side) roster_face_direction(g,actor,heading);
    else roster_face(g,actor,opponent);
}

static unsigned combo_dummy_reversal_motion(void){
    return roster[1].shared_riku || mp_is_boss(mp_peer)?R_MOTION_BASE+R_DODGE:2;
}

static int combo_dummy_reversing(void){
    return mp.level==MP_COMBO_REVERSAL || (mp.level==MP_COMBO_MIXED && combo_dummy_gap_reversed);
}

static int combo_dummy_mixed_reversal(void){
    if(combo_dummy_mixed_next){
        int reversal=combo_dummy_mixed_next==MP_COMBO_REVERSAL;
        combo_dummy_mixed_next=0;
        return reversal;
    }
    /* Shuffle each pair so two consecutive reps always cover both defenses. */
    int reversal=(kh_host_ns()>>10)&1;
    combo_dummy_mixed_next=reversal?MP_COMBO_GUARD:MP_COMBO_REVERSAL;
    return reversal;
}

static int arena_evade_delta(KCtx *g,int side,u64 actor,u64 out,u64 frame){
    if(!arena_evading(side,frame)) return 0;
    const ArenaEvadePath *path=&arena_evade_path[side];
    if(!path->dx && !path->dz) return 0;
    /* Cap each native motion query at one step and cap total travel for the frame. */
    float progress=(roster_float(g,actor+0x670)-path->x)*path->dx+
                   (roster_float(g,actor+0x678)-path->z)*path->dz;
    u64 elapsed=frame+ARENA_EVADE_REARM-arena_evade_end[side];
    float step=fminf(ARENA_EVADE_SPEED,fmaxf(0,(elapsed+1)*ARENA_EVADE_SPEED-progress));
    roster_set(g,out,step*path->dx);
    roster_set(g,out+8,step*path->dz);
    return 1;
}

static unsigned arena_guard_status(int side,u64 frame){
    if(mp_guest) return arena_guest_guard[side];
    if(arena_guarding(side,frame)) return ARENA_GUARD_ACTIVE;
    return frame<arena_guard[side].blocked_until?ARENA_GUARD_BLOCKED:0;
}

static void arena_play_motion(KCtx *g,u64 actor,unsigned motion){
    KCtx ctx=*g;
    KH_XMM(&ctx,2)=KH_XMM(&ctx,3)=VZ;
    kh_call(&ctx,GS_BASE+0x3c8cd0,actor+0x158,motion,0,0);
}

static void arena_player_evade_motion(KCtx *g,u64 actor,unsigned motion){
    arena_play_motion(g,actor,arena_player_evade_slot(motion));
}

static void arena_reset_fighter(KCtx *g,u64 actor){
    /* Clear scripted attacks as well as the native controller action. */
    KCtx call=*g;
    kh_call(&call,GS_BASE+0x3ca440,actor+0x390,0,0,0);
    kh_call(&call,GS_BASE+0x3b4da0,actor,0,0,0);
    arena_play_motion(g,actor,0);
    kh_call(&call,GS_BASE+0x3b64d0,actor,actor+0x670,0,0);
    for(int side=0;side<2;side++){
        RFighter *fighter=&roster[side];
        int pick=roster_picks[side];
        if(fighter->actor!=actor || (!arena_roster_tech(pick,side) && !(pick==MP_HOODED_RIKU && arena_combo_dummy()))) continue;
        fighter->bank=-1;
        fighter->until=0;
        fighter->recovering=0;
        fighter->last_snapshot=0;
    }
}

static unsigned arena_cancel_attacks(KCtx *g,u64 player,u64 opponent){
    KCtx call=*g;
    u32 player_id=player?(u32)kh_call(&call,GS_BASE+0x4ad240,player,0,0,0):0;
    u32 opponent_id=opponent?(u32)kh_call(&call,GS_BASE+0x4ad240,opponent,0,0,0):0;
    u32 blade_id=duel_blade_owned(g,duel_blade,opponent)?
        (u32)kh_call(&call,GS_BASE+0x4ad240,duel_blade,0,0,0):0;
    unsigned retired=0;
    /* The native iterator selects temporary attacks. Battle update normally retires them on bit 11. */
    for(u64 attack=kh_call(&call,GS_BASE+0x3cfe90,0,0,0,0);attack;
        attack=kh_call(&call,GS_BASE+0x3cfe90,attack,0,0,0)){
        u32 owner=rd32(g,attack+0xc);
        u32 flags=rd32(g,attack+8);
        if(!(flags&0x800) && owner && (owner==player_id || owner==opponent_id || owner==blade_id)){
            wr32(g,attack+8,flags|0x800);
            ++retired;
        }
    }
    return retired;
}

static void arena_cancel_fight_actions(KCtx *g,u64 host,u64 member){
    /* Native boss effects retain references to their attacks until the effects end. */
    u64 opponent=!arena_native_boss_cpu() && GA_OK(member) && GA_OK(member+0x9c0)?member:0;
    arena_cancel_attacks(g,host,opponent);
    arena_cancel_items(g,host,member);
    duel_release(g);
    arena_clear_local_attack();
    memset(arena_evade_end,0,sizeof arena_evade_end);
    memset(arena_evade_path,0,sizeof arena_evade_path);
    memset(arena_reversal_at,0,sizeof arena_reversal_at);
    memset(arena_counter,0,sizeof arena_counter);
    for(int side=0;side<2;side++){
        arena_dash[side].until=0;
        arena_guard[side].until=arena_guard[side].blocked_until=arena_guard[side].recoil_until=0;
    }
}

static void arena_cancel_items(KCtx *g,u64 player,u64 opponent){
    const u64 head=GS_BASE+0x2ae75b0,tail=GS_BASE+0x2ae75b8;
    KCtx lookup=*g;
    u64 previous=0,task=rd64(g,head);
    while(GA_OK(task) && GA_OK(task+0x1b)){
        u32 next_id=rd32(g,task+0x18);
        u64 next=kh_call(&lookup,GS_BASE+0x4ad270,next_id,0,0,0);
        u64 owner=rd64(g,task+8);
        unsigned item=rd32(g,task+4);
        if(item && owner && (owner==player || owner==opponent)){
            /* Unlink as the native scheduler does when it releases an expired task. */
            if(previous) wr32(g,previous+0x18,next_id);
            else wr64(g,head,next);
            if(rd64(g,tail)==task) wr64(g,tail,previous);
            wr32(g,task+0x18,(u32)kh_call(&lookup,GS_BASE+0x4ad240,0,0,0,0));
            kh_call(&lookup,GS_BASE+0x152570,task,0,0,0);
            if(test_log) fprintf(stderr,"arena cancelled pending item id=%u\n",item);
        }else previous=task;
        task=next;
    }
}

static void arena_require_fresh_input(unsigned buttons){
    atomic_fetch_or(&arena_buttons_need_release,atomic_load(&menu_buttons_held)&buttons);
    atomic_store(&roster_pad,'.');
    atomic_store(&arena_dash_pressed,0);
}

static unsigned arena_recover_station_fighters(KCtx *g,u64 frame,u64 host,u64 member,const float starts[2][3]){
    if(rd16(g,GS_BASE+0x717008)!=0x0802) return 0;
    unsigned recovered=0;
    const u64 actors[]={host,member};
    for(int side=0;side<2;side++){
        u64 actor=actors[side];
        if(!actor || !(roster_float(g,actor+0x674)>starts[side][1]+180)) continue;
        recovered|=1u<<side;
        arena_cancel_attacks(g,side?0:actor,side?actor:0);
        arena_cancel_items(g,actor,0);
        if(side){
            arena_member_recovered_at=frame;
            if(!practice) arena_guest_attack_needs_release=1;
            duel_release(g);
            coop_actor=0;
            if(arena_jump_actor==actor) arena_jump_actor=0;
        }else{
            arena_clear_local_attack();
            arena_require_fresh_input(0x2000u);
        }
        arena_dash[side].until=arena_reversal_at[side]=0;
        arena_guard[side].until=arena_guard[side].blocked_until=arena_guard[side].recoil_until=0;
        arena_stagger_until[side]=0;
        arena_once_more_frame[side]=0;
        arena_evade_path[side]=(ArenaEvadePath){0};
        if(arena_evade_end[side]>frame+ARENA_REVERSAL_FRAMES)
            arena_evade_end[side]=frame+ARENA_REVERSAL_FRAMES;
        arena_counter[side]=(ArenaCounter){0};
        arena_cpu_ai[side].dash_distance=0;
        arena_cpu_ai[side].stalled_dashes=0;
        arena_cpu_ai[side].detour_until=arena_cpu_ai[side].jump_at=0;
        memcpy(hp(g,actor+0x670),arena_round_spawns[side],sizeof arena_round_spawns[side]);
        arena_reset_fighter(g,actor);
        if(test_log) fprintf(stderr,"arena recovered Station Plaza fighter %d\n",side);
    }
    /* Both fighters must be at their new positions before either turns. */
    if(host && member){
        if(recovered&1) roster_face(g,host,member);
        if(recovered&2) roster_face(g,member,host);
    }
    return recovered;
}

static int arena_mirror_motion(KCtx *g,u64 actor,unsigned motion){
    KCtx call=*g;
    /* The wire carries the final motion slot, after the native stance remap. */
    u64 base=rd64(g,actor+0x158),overlay=rd64(g,actor+0x160);
    if((!overlay || !kh_call(&call,GS_BASE+0x40d7a0,overlay,motion,0,0)) &&
       (!base || !kh_call(&call,GS_BASE+0x40d7a0,base,motion,0,0))) return 0;
    arena_play_motion(g,actor,motion);
    return rd32(g,actor+0x184)==motion;
}

static void arena_dash_motion(KCtx *g,int side,u64 actor,u64 opponent){
    roster_face(g,actor,opponent);
    arena_play_motion(g,actor,side?2:8);
}

static int arena_guest_gait_heading=-1;

static int arena_guest_hit_recovery(KCtx *g,u64 actor){
    int cpu=arena_cpu_duel() && actor && actor==net_member &&
            roster_picks[1]<MP_NETWORK_PLAYABLE && arena_hurt_until[1];
    if(!cpu && !arena_native_steered_companion(actor)) return 0;
    unsigned motion=rd32(g,actor+0x184);
    /* The companion also uses the roll clip for a light hit reaction. */
    return duel_hit_motion(motion) || (motion==ARENA_GUEST_ROLL_MOTION && !arena_evade_path[1].rolling);
}

int kh_arena_guest_steering(KCtx *g,u64 actor){
    if(!arena_native_steered_companion(actor) || (rd32(g,actor+0x18c)&0x40) || (rd32(g,actor+0x190)&1)) return 0;
    unsigned motion=rd32(g,actor+0x184);
    if(arena_evade_path[1].rolling && motion==ARENA_GUEST_ROLL_MOTION &&
       arena_evade_end[1]>kh_game_frames()+ARENA_REVERSAL_FRAMES) return 1;
    /* The native companion can keep an attack pose after the action script has stopped. */
    return arena_ground_gait(motion) || (duel_attack_pose(motion) && !rd64(g,actor+0x4b0));
}

static unsigned arena_result_snapshot(void){
    unsigned votes=arena_result_ready_enabled()?ARENA_WIRE_RESULT_READY|(arena_result_votes<<ARENA_WIRE_RESULT_VOTES_SHIFT):0;
    return (arena_hp[0]&255)|ARENA_WIRE_RESULT|(arena_round<<8)|(arena_score[0]<<10)|(arena_score[1]<<12)|votes;
}

static unsigned arena_snapshot(KCtx *g,int side,u64 frame){
    if(mp_result && !side) return arena_result_snapshot();
    unsigned word=roster_snapshot(g,side,arena_hp[side]&255);
    if(arena_roster_tech(roster_picks[side],side)){
        word|=GUEST_HEADING_CAP|arena_pvp_style(side,frame)<<R_WIRE_TECH_STYLE_SHIFT;
        if(!side && mp_network_fighter(mp_peer)) word|=GUEST_ACTION_RETRY_CAP;
        word|=arena_guard_status(side,frame)<<ARENA_WIRE_GUARD_SHIFT;
        if(arena_dashing(side,frame)) word|=ARENA_WIRE_DASH;
        if(arena_reversing(side,frame)) word|=ARENA_WIRE_ROSTER_REVERSING;
    }else if(roster_picks[side]<MP_NETWORK_PLAYABLE){
        word|=GUEST_HEADING_CAP|arena_pvp_style(side,frame)<<ARENA_WIRE_STYLE_SHIFT;
        if(!side && mp_network_fighter(mp_peer)) word|=GUEST_ACTION_RETRY_CAP;
        word|=arena_guard_status(side,frame)<<ARENA_WIRE_GUARD_SHIFT;
        if(arena_dashing(side,frame)) word|=ARENA_WIRE_DASH;
        int reversing=arena_reversing(side,frame);
        if(side && arena_jump_actor){
            if(net_member!=arena_jump_actor || !duel_airborne(g,net_member)) arena_jump_actor=0;
            else if(!reversing){
                unsigned motion=rd32(g,net_member+0x184);
                float y=roster_float(g,net_member+0x674);
                /* The companion's idle AI can replace Jump and Fall in the motion register. */
                if(!duel_hit_motion(motion) && (motion<204 || motion>206)) motion=y<=arena_jump_y?3:4;
                arena_jump_y=y;
                /* The airborne guest uses the reversal heading byte for its native motion. */
                return word|ARENA_WIRE_GUEST_AIR|(motion<<24);
            }
        }
        u64 actor=side?net_member:net_host;
        if(net_motion_support && actor && !(word&ARENA_WIRE_DASH) && !reversing){
            unsigned motion=rd32(g,actor+0x184);
            if(motion<2048){
                float yaw=roster_float(g,actor+0x68c);
                unsigned heading=(unsigned)(int)lroundf(remainderf(yaw,6.2831853f)/guest_heading_unit)&15;
                /* Active snapshots use the reversal fields for motion and facing when neither tech owns them. */
                return word|ARENA_WIRE_MOTION|(heading<<14)|((motion>>8)<<11)|((motion&255)<<24);
            }
        }
        if(arena_reversal_at[side]){
            unsigned state=arena_reversal_serial[side];
            if(reversing) state|=ARENA_WIRE_REVERSAL_ACTIVE;
            if(actor){
                float yaw=roster_float(g,actor+0x68c);
                unsigned heading=(unsigned)(int)lroundf(remainderf(yaw,6.2831853f)*40.743665f)&255;
                word|=(state<<ARENA_WIRE_REVERSAL_SHIFT)|(heading<<24);
            }
        }
    }
    return word;
}
static void arena_receive_combat(int side,unsigned word){
    int native=roster_picks[side]<MP_NETWORK_PLAYABLE;
    int roster_tech=arena_roster_tech(roster_picks[side],side);
    unsigned count=(word>>(roster_tech?R_WIRE_TECH_STYLE_SHIFT:ARENA_WIRE_STYLE_SHIFT))&ARENA_WIRE_STYLE_MASK;
    arena_guest_style[side]=(native || roster_tech) && count<=COMBO_STYLE_MOVES?count:0;
    arena_guest_guard[side]=native || roster_tech?(word>>ARENA_WIRE_GUARD_SHIFT)&ARENA_WIRE_GUARD_MASK:0;
}

static int arena_receive_result(unsigned word){
    unsigned round=(word>>8)&3,host=(word>>10)&3,guest=(word>>12)&3;
    if(!(word&ARENA_WIRE_RESULT) || !round || round>(unsigned)mp.rounds+1 || host+guest>round)
        round=host=guest=0;
    arena_round=round;
    arena_score[0]=host;
    arena_score[1]=guest;
    if(mp_guest){
        int ready=round && (word&ARENA_WIRE_RESULT_READY);
        arena_rematch_supported=ready && round>(unsigned)mp.rounds;
        arena_next_round_supported=ready && round<=(unsigned)mp.rounds;
        if(ready) arena_result_votes|=(word>>ARENA_WIRE_RESULT_VOTES_SHIFT)&3;
    }
    return round!=0;
}

static void arena_mirror_combat(KCtx *g,int side,u64 actor,u64 opponent,unsigned word,u64 frame,u32 tick){
    if(arena_roster_tech(roster_picks[side],side)){
        int reversal=!!(word&ARENA_WIRE_ROSTER_REVERSING),dash=!!(word&ARENA_WIRE_DASH);
        if(test_log && reversal && !arena_guest_reversal[side])
            fprintf(stderr,"arena reversal mirrored side=%d frame=%llu\n",side,(unsigned long long)frame);
        if(test_log && dash && !arena_guest_dash[side])
            fprintf(stderr,"arena light dash mirrored side=%d frame=%llu\n",side,(unsigned long long)frame);
        arena_guest_reversal[side]=reversal;
        arena_guest_dash[side]=dash;
        return;
    }
    if(roster_picks[side]>=MP_NETWORK_PLAYABLE) return;
    if(word&ARENA_WIRE_MOTION){
        guest_motion_actor[side]=actor;
        unsigned motion=(((word>>11)&7)<<8)|(word>>24);
        roster_face_direction(g,actor,((word>>14)&15)*guest_heading_unit);
        if(rd32(g,actor+0x184)!=motion && arena_mirror_motion(g,actor,motion) && test_log)
            fprintf(stderr,"arena motion mirrored side=%d motion=%u host_tick=%u frame=%llu\n",
                    side,motion,tick,(unsigned long long)frame);
        if(side) arena_guest_air_motion=-1;
        arena_guest_dash[side]=0;
        return;
    }
    int dash=!!(word&ARENA_WIRE_DASH);
    unsigned state=(word>>ARENA_WIRE_REVERSAL_SHIFT)&(ARENA_WIRE_REVERSAL_MASK|ARENA_WIRE_REVERSAL_ACTIVE);
    if(side && (word&ARENA_WIRE_GUEST_AIR)){
        unsigned motion=word>>24;
        if(arena_guest_air_motion!=(int)motion){
            if(arena_mirror_motion(g,actor,motion) && test_log)
                fprintf(stderr,"arena guest air motion=%u frame=%llu\n",motion,(unsigned long long)frame);
            arena_guest_air_motion=(int)motion;
        }
    }else if(side && arena_guest_air_motion>=0){
        arena_guest_air_motion=-1;
        if(!dash && !(state&ARENA_WIRE_REVERSAL_ACTIVE)) arena_play_motion(g,actor,5);
    }
    if(state!=arena_guest_reversal[side]){
        arena_guest_reversal[side]=state;
        if(state && !dash) roster_face_direction(g,actor,(word>>24)*(6.2831853f/256));
        if(state&ARENA_WIRE_REVERSAL_ACTIVE){
            if(side) arena_play_motion(g,actor,2);
            else arena_player_evade_motion(g,actor,roster_picks[0]==0?696:814);
            if(test_log) fprintf(stderr,"arena reversal mirrored side=%d frame=%llu\n",side,(unsigned long long)frame);
        }
    }
    if(dash && !arena_guest_dash[side]){
        arena_dash_motion(g,side,actor,opponent);
        if(test_log) fprintf(stderr,"arena light dash mirrored side=%d frame=%llu\n",side,(unsigned long long)frame);
    }
    arena_guest_dash[side]=dash;
}

static void combo_style_hit(KCtx *g,int side,u64 attacker,u64 attack,u64 frame){
    /* Group simultaneous hitboxes by the attacker's current move. */
    u32 move=roster_picks[side]>=MP_NETWORK_PLAYABLE?(0x10000u|roster[side].bank):rd32(g,attacker+0x184);
    if(!move && GA_OK(attack) && GA_OK(attack+3)) move=0x20000u|rd16(g,attack+2);
    ArenaComboStyle *style=&combo_style[side];
    if(!practice && frame-style->last_hit>=ARENA_COMBO_TIMEOUT) style->count=0;
    style->last_hit=frame;
    unsigned i=0;
    while(i<style->count && style->moves[i]!=move) ++i;
    if(move && i==style->count && i<COMBO_STYLE_MOVES){
        style->moves[i]=move;
        ++style->count;
    }
    if(arena_combo_dummy()){
        int airborne=duel_airborne(g,net_member);
        if(combo_dummy_juggle<COMBO_HUD_HIDDEN-1) combo_dummy_juggle+=airborne;
        if(test_log) fprintf(stderr,"combo dummy move=%u style=%u frame=%llu air=%d,%d y=%.1f,%.1f\n",
                            move,style->count*COMBO_STYLE_POINTS,(unsigned long long)frame,
                            duel_airborne(g,attacker),airborne,
                            roster_float(g,attacker+0x674),roster_float(g,net_member+0x674));
    }
    if(test_log && arena_duel_rules()) fprintf(stderr,"arena strike side=%d motion=%u frame=%llu\n",side,
        arena_roster_tech(roster_picks[side],side)?(unsigned)(R_MOTION_BASE+roster[side].bank):move,(unsigned long long)frame);
}

static int arena_portrait_expression(int side,int max_hp,u64 frame){
    if(mp_guest) frame=arena_guest_hud_tick();
    if(frame<arena_hurt_until[side] || (mp_guest && frame<guest_round_clock.hurt_until[side])) return ARENA_FACE_HURT;
    return arena_hp[side]*4<=max_hp?ARENA_FACE_CRITICAL:ARENA_FACE_NEUTRAL;
}

int kh_arena_fighter_portrait(int fighter){
    switch(fighter){
    case MP_KAIRI: return ARENA_HUD_KAIRI;
    case MP_RIKU: return ARENA_HUD_RIKU;
    case MP_RIKU_KH2: return ARENA_HUD_RIKU_KH2;
    case MP_HOODED_RIKU: return ARENA_HUD_RIKU_HOODED;
    case MP_RIKU_DARK: return ARENA_HUD_RIKU_DARK;
    default: return (unsigned)fighter<MP_NETWORK_PLAYABLE?fighter:-1;
    }
}

int kh_arena_player_hp(KCtx *g,ArenaHpBar *bar){
    if(!kh_mp_arena_active() || mp_departure) return 0;
    if((mp_guest?!arena_guest_hp_ready:!arena_deadline) || field_blocked(g,FIELD_ALLOW_IDLE)) return 0;
    bar->hp[0]=arena_hp[0];
    bar->hp[1]=arena_hp[1];
    bar->max_hp[0]=arena_max_hp(0);
    bar->max_hp[1]=arena_max_hp(1);
    bar->guest=mp_guest;
    unsigned shadow=atomic_load(&shadow_counter_hud);
    /* The renderer caches its HP rows in host and guest order. */
    bar->shadow=mp_guest?((shadow&3)<<2)|(shadow>>2):shadow;
    bar->expression=arena_portrait_expression(mp_guest,bar->max_hp[mp_guest],kh_game_frames());
    bar->generation=mp_generation;
    bar->foe=0;
    bar->portrait=kh_arena_fighter_portrait(mp_guest?mp_pick:mp.fighter);
    if(!mp_guest && arena_partner() && (arena_extra_hp>0 || arena_partner_final_ko)){
        u32 target_id;
        KCtx lookup=*g;
        if(arena_hp[1]<=0 || (kh_route_lock_on(g,&target_id) &&
           kh_call(&lookup,GS_BASE+0x4ad270,target_id,0,0,0)==arena_extra_actor)){
            bar->hp[1]=arena_extra_hp;
            bar->max_hp[1]=challenge_fight()->partner_hp;
            bar->foe=1;
        }
    }
    return bar->max_hp[0]>0 && bar->max_hp[1]>0;
}

static void arena_update_hud(KCtx *g,u64 frame){
    unsigned intro=0;
    if(kh_mp_arena_active() && !mp_departure && !mp_result){
        unsigned remaining=arena_intro_frames;
        intro=remaining?1+(remaining+59)/60:frame<arena_fight_until;
    }
    if(atomic_exchange(&arena_intro_hud,intro)!=intro && intro && test_log)
        fprintf(stderr,"arena round intro %u frame=%llu\n",intro-1,(unsigned long long)frame);
    int dummy=arena_combo_dummy() && arena_deadline;
    int ladder=challenge_stage && arena_deadline;
    int shared=kh_arena_shared_riku() && arena_deadline;
    int pvp=!ladder && kh_mp_arena_active() && !arena_intro_frames && arena_duel_rules() &&
            (mp_guest?atomic_load(&guest_controls):arena_deadline!=0);
    int field=(dummy || pvp || ladder || shared) && mp_session && !mp_departure && !mp_result && !field_blocked(g,0);
    ComboDummyHud combo={.hits=COMBO_HUD_HIDDEN};
    unsigned points=combo_style[0].count*COMBO_STYLE_POINTS;
    unsigned combo_flags=practice_combo_active?COMBO_HUD_ACTIVE:0;
    if(dummy && mp.level==MP_COMBO_GUARD_TIMED){
        combo_flags|=COMBO_HUD_TIMED_GUARD;
        if(arena_combat_frames<combo_dummy_guard_until) combo_flags|=COMBO_HUD_REACTIVE;
    }else if(dummy && mp.level>=MP_COMBO_GUARD) combo_flags|=COMBO_HUD_REACTIVE;
    if(dummy && mp.level==MP_COMBO_MIXED) combo_flags|=COMBO_HUD_MIXED;
    if(dummy && combo_dummy_reversing()) combo_flags|=COMBO_HUD_REVERSAL;
    unsigned reset_notice=frame<practice_reset_notice.until?practice_reset_notice.kind:0;
    if(dummy && practice_reset_saved) combo_flags|=COMBO_HUD_RESET_SAVED;
    if(dummy && reset_notice==RESET_NOTICE_LAND) combo_flags|=COMBO_HUD_NEEDS_GROUND;
    atomic_store(&spar_reset_hud,field && arena_pvp_spar()?reset_notice:0);
    int showing_last=0;
    unsigned recovery=0;
    u32 hit_gaps=0;
    if(field && dummy){
        combo=combo_dummy_score();
        hit_gaps=combo_dummy_hit_gaps;
        if(!combo.hits){
            combo=combo_dummy_last.score;
            points=combo_dummy_last.style;
            hit_gaps=combo_dummy_last.hit_gaps;
            showing_last=combo.hits>0;
        }
        combo_flags|=practice_combo_gap<<COMBO_HUD_GAP_SHIFT;
        if(!practice_combo_active) recovery=practice_combo_recovery;
    }
    unsigned display=points|combo_flags|(recovery<<COMBO_HUD_READY_SHIFT);
    unsigned before=atomic_exchange(&combo_style_hud,display);
    u32 previous_gaps=atomic_exchange(&combo_dummy_hit_gaps_hud,hit_gaps);
    if(test_log && hit_gaps && hit_gaps!=previous_gaps)
        fprintf(stderr,"combo dummy HUD gaps=%08x\n",hit_gaps);
    if(test_log && showing_last && before!=display)
        fprintf(stderr,"combo dummy HUD last hits=%d damage=%d style=%u gaps=%08x\n",combo.hits,combo.damage,points,hit_gaps);
    if(test_log && recovery && recovery!=((before>>COMBO_HUD_READY_SHIFT)&COMBO_HUD_READY_MASK)){
        if(recovery==COMBO_HUD_TIMED_OUT) fprintf(stderr,"combo dummy HUD timed out\n");
        else fprintf(stderr,"combo dummy HUD ready after=%u%sf\n",recovery,recovery==COMBO_HUD_FRAME_MAX?"+":"");
    }
    atomic_store(&combo_dummy_hud,combo);
    ArenaCounterCue counter={0};
    const ArenaCounter *local_counter=mp_guest?&guest_round_clock.counter:&arena_counter[0];
    if(field && (arena_pvp_spar() || (test_log && !practice)) &&
       !atomic_load(&arena_reconnecting) && frame<local_counter->until) counter=local_counter->cue;
    ArenaCounterCue previous_counter=atomic_exchange(&arena_counter_hud,counter);
    if(test_log && !practice && counter.kind && memcmp(&previous_counter,&counter,sizeof counter))
        fprintf(stderr,"arena counter state side=%d kind=%u damage=%u delay=%u frame=%llu\n",mp_guest,
                counter.kind,counter.damage,counter.frames,(unsigned long long)frame);
    unsigned shadow=0;
    ArenaClockDisplay clock={0};
    if(field && (pvp || ladder || shared)){
        unsigned you_shadow=arena_dark_riku(mp_guest)?arena_shadow_hud_status(mp_guest):0;
        unsigned foe_shadow=arena_dark_riku(!mp_guest)?arena_shadow_hud_status(!mp_guest):0;
        shadow=you_shadow|(foe_shadow<<2);
        unsigned round=mp_guest?guest_round_clock.round:arena_round;
        int clock_ready=mp_guest?guest_round_clock.tick!=0:arena_deadline && arena_deadline!=UINT64_MAX;
        if((pvp || ladder) && round && clock_ready){
            u32 remaining=mp_guest?guest_round_clock.remaining_ms:arena_remaining_ms(arena_deadline,arena_round_now());
            clock.active=1;
            clock.seconds=(remaining+999)/1000;
            if(ladder){
                clock.ladder=1;
                clock.round=challenge_stage;
                clock.total=CHALLENGE_FIGHTS;
            }else if(!practice || (arena_watch && mp.rounds)){
                clock.round=round;
                clock.total=mp.rounds+1;
                clock.you=mp_guest?guest_round_clock.score[1]:arena_score[0];
                clock.foe=mp_guest?guest_round_clock.score[0]:arena_score[1];
            }
        }
    }
    ArenaClockDisplay before_clock=atomic_exchange(&pvp_clock_hud,clock);
    if(test_log && clock.active && memcmp(&before_clock,&clock,sizeof clock))
        fprintf(stderr,"arena clock round=%u/%u time=%u you=%u foe=%u frame=%llu\n",
                clock.round,clock.total,clock.seconds,clock.you,clock.foe,(unsigned long long)frame);
    if(test_log){
        static unsigned previous_scores,previous_guards,previous_reversals;
        unsigned you=0,foe=0,guards=0,reversals=0;
        if(field && pvp){
            you=arena_pvp_style(mp_guest,frame)*COMBO_STYLE_POINTS;
            foe=arena_pvp_style(!mp_guest,frame)*COMBO_STYLE_POINTS;
            guards=arena_guard_status(mp_guest,frame)|(arena_guard_status(!mp_guest,frame)<<2);
            const u64 *notices=mp_guest?guest_round_clock.reversal:arena_reversal_notice;
            if(!arena_pvp_spar())
                reversals=(!(shadow&3) && frame<notices[mp_guest])|((!(shadow>>2) && frame<notices[!mp_guest])<<1);
        }
        unsigned scores=you|(foe<<8);
        if(previous_scores!=scores)
            fprintf(stderr,"arena PvP Style you=%u foe=%u frame=%llu\n",you,foe,(unsigned long long)frame);
        if(previous_guards!=guards)
            fprintf(stderr,"arena PvP Guard you=%u foe=%u frame=%llu\n",guards&3,guards>>2,(unsigned long long)frame);
        if(previous_reversals!=reversals)
            fprintf(stderr,"arena PvP Reversal you=%u foe=%u frame=%llu\n",reversals&1,reversals>>1,(unsigned long long)frame);
        previous_scores=scores;
        previous_guards=guards;
        previous_reversals=reversals;
    }
    if(atomic_exchange(&shadow_counter_hud,shadow)!=shadow && test_log)
        fprintf(stderr,"arena Shadow Counter HUD you=%u foe=%u frame=%llu\n",shadow&3,shadow>>2,(unsigned long long)frame);
}

static int combo_dummy_hud_text(u8 text[KH_MENU_TEXT_SIZE],ComboDummyHud combo){
    unsigned style=atomic_load(&combo_style_hud);
    int active=style&COMBO_HUD_ACTIVE;
    int timed=style&COMBO_HUD_TIMED_GUARD;
    const char *mode=timed?"Recovery Guard":style&COMBO_HUD_MIXED?"Mixed":!(style&COMBO_HUD_REACTIVE)?"Passive":
                     style&COMBO_HUD_REVERSAL?"Reversal":"Guard";
    char label[256],detail[80]="";
    if(combo.hits)
        snprintf(label,sizeof label,"%s%u hit%s  /  %d dmg  /  Style %u",active?"":"Last ",
                 (unsigned)combo.hits,combo.hits==1?"":"s",combo.damage,style&COMBO_HUD_STYLE_MASK);
    else snprintf(label,sizeof label,"%s dummy",mode);

    unsigned gap=(style>>COMBO_HUD_GAP_SHIFT)&COMBO_HUD_GAP_MASK;
    unsigned recovery=(style>>COMBO_HUD_READY_SHIFT)&COMBO_HUD_READY_MASK;
    if(gap){
        unsigned frames=gap-1;
        int capped=frames>COMBO_HUD_GAP_MAX;
        snprintf(detail,sizeof detail,"%s %u%sf",style&COMBO_HUD_REVERSAL?"Reversed":"Blocked",
                 capped?COMBO_HUD_GAP_MAX:frames,capped?"+":"");
    }else if(timed && (style&COMBO_HUD_REACTIVE)) snprintf(detail,sizeof detail,"Guard up");
    if(recovery){
        size_t used=strlen(detail);
        if(recovery==COMBO_HUD_TIMED_OUT)
            snprintf(detail+used,sizeof detail-used,"%sTimed out",used?"  /  ":"");
        else snprintf(detail+used,sizeof detail-used,"%sReady %u%sf",used?"  /  ":"",recovery,
                      recovery==COMBO_HUD_FRAME_MAX?"+":"");
    }
    if(*detail){
        size_t used=strlen(label);
        snprintf(label+used,sizeof label-used,"\n%s",detail);
        *detail=0;
    }
    if(combo.hits){
        if(combo.juggle) snprintf(detail,sizeof detail,"Juggle %u",(unsigned)combo.juggle);
        u32 gaps=atomic_load(&combo_dummy_hit_gaps_hud);
        if(combo.hits>1 && gaps){
            size_t used=strlen(detail);
            snprintf(detail+used,sizeof detail-used,"%sGaps",used?"  /  ":"");
            for(int shift=24;shift>=0;shift-=8){
                unsigned sample=(gaps>>shift)&255;
                used=strlen(detail);
                if(sample) snprintf(detail+used,sizeof detail-used," %u%sf",sample-1,sample==UINT8_MAX?"+":"");
            }
        }
    }
    size_t used=strlen(label);
    if(*detail) snprintf(label+used,sizeof label-used,"\n%s",detail);
    used=strlen(label);
    if(style&COMBO_HUD_NEEDS_GROUND){
        snprintf(label+used,sizeof label-used,"\nLand both fighters first");
    }else if(!active){
        ComboDummyHud best=atomic_load(&combo_dummy_best);
        unsigned longest=atomic_load(&combo_dummy_longest);
        if(style&COMBO_HUD_RESET_SAVED)
            snprintf(label+used,sizeof label-used,"\n%s%sReset point saved",combo.hits?mode:"",combo.hits?"  /  ":"");
        else if(best.hits){
            const char *mode_prefix=combo.hits && (style&(COMBO_HUD_REACTIVE|COMBO_HUD_TIMED_GUARD))?mode:"";
            snprintf(label+used,sizeof label-used,"\n%s%sBest %u hit%s  /  %d dmg",
                     mode_prefix,*mode_prefix?"  /  ":"",(unsigned)best.hits,best.hits==1?"":"s",best.damage);
            used=strlen(label);
            if(longest>best.hits) snprintf(label+used,sizeof label-used,"  /  Max %u",longest);
            used=strlen(label);
            if(best.juggle) snprintf(label+used,sizeof label-used,"  /  Air %u",(unsigned)best.juggle);
        }
    }
    encode_system_text(text,label);
    return KH_ARENA_HUD_COMBO;
}

int kh_arena_hud_text(u8 text[KH_MENU_TEXT_SIZE]){
    int link_state=atomic_load(&arena_reconnecting);
    if(link_state && !arena_leave_prompt && !arena_result_leaving && atomic_load(&font_ready)>0){
        encode_system_text(text,link_state==ARENA_LINK_RESUMING?"Connection restored\nGet ready":"Reconnecting...");
        return KH_ARENA_HUD_NOTICE;
    }
    unsigned intro=arena_intro_hud;
    if(intro && atomic_load(&font_ready)>0 && !arena_leave_prompt && !arena_result_leaving){
        char label[48];
        if(intro==1) snprintf(label,sizeof label,"Fight!");
        else snprintf(label,sizeof label,"Round %d/%d\n%u",arena_round,mp.rounds+1,intro-1);
        encode_system_text(text,label);
        return KH_ARENA_HUD_NOTICE;
    }
    if(kh_arena_round_pending() && !mp_result &&
       !arena_leave_prompt && !arena_result_leaving && atomic_load(&font_ready)>0){
        encode_system_text(text,"Waiting for opponent");
        return KH_ARENA_HUD_NOTICE;
    }
    ComboDummyHud combo=atomic_load(&combo_dummy_hud);
    if(combo.hits!=COMBO_HUD_HIDDEN && atomic_load(&font_ready)>0)
        return combo_dummy_hud_text(text,combo);
    ArenaCounterCue counter=arena_pvp_spar()?atomic_load(&arena_counter_hud):(ArenaCounterCue){0};
    unsigned shadow=practice && !arena_watch && !challenge_stage && (arena_pvp_spar() || kh_arena_shared_riku())?
        atomic_load(&shadow_counter_hud):0;
    unsigned reset=atomic_load(&spar_reset_hud);
    if(counter.kind==ARENA_COUNTER_REVERSAL && (shadow&3) && !counter.damage) counter.kind=0;
    ArenaClockDisplay clock=atomic_load(&pvp_clock_hud);
    if((!counter.kind && !shadow && !clock.active && !reset) ||
       atomic_load(&font_ready)<=0) return 0;
    char label[320]="";
    if(clock.active){
        unsigned minutes=clock.seconds/60,seconds=clock.seconds%60;
        if(clock.ladder)
            snprintf(label,sizeof label,"Fight %u/%u   %u:%02u",clock.round,clock.total,minutes,seconds);
        else if(clock.total>1 && arena_watch)
            snprintf(label,sizeof label,"Round %u/%u   %u:%02u   %u - %u",
                     clock.round,clock.total,minutes,seconds,clock.you,clock.foe);
        else if(clock.total>1)
            snprintf(label,sizeof label,"Round %u/%u   %u:%02u   You %u  Foe %u",
                     clock.round,clock.total,minutes,seconds,clock.you,clock.foe);
        else snprintf(label,sizeof label,"%u:%02u",minutes,seconds);
    }
    if(counter.kind){
        size_t used=strlen(label);
        const char *technique=counter.kind==ARENA_COUNTER_REVERSAL?"Reversal":"Guard";
        if(counter.damage) snprintf(label+used,sizeof label-used,"%s%s counter   %u damage   %uf",used?"\n":"",
                                    technique,counter.damage,counter.frames);
        else snprintf(label+used,sizeof label-used,"%s%s confirmed   Counter now",used?"\n":"",technique);
    }
    for(unsigned side=0;side<2;side++){
        unsigned state=(shadow>>(2*side))&3;
        if(!state) continue;
        size_t used=strlen(label);
        snprintf(label+used,sizeof label-used,"%s%sShadow Counter %s",used?"\n":"",
                 side?"Foe ":"",state==SHADOW_READY?"ready":"landed");
    }
    if(reset){
        size_t used=strlen(label);
        snprintf(label+used,sizeof label-used,"%s%s",used?"\n":"",
                 reset==RESET_NOTICE_SAVED?"Reset point saved":reset==RESET_NOTICE_CLEARED?"Reset point cleared":
                 "Land both fighters to save");
    }
    encode_system_text(text,label);
    return KH_ARENA_HUD_NOTICE;
}

static const char *arena_prepare_connection(int watch,int guest,int pick,int offline){
    if(watch && (!mp_network_ready(mp.watch_fighter[0]) || !mp_network_ready(mp.watch_fighter[1])))
        return "Fighter Arena data missing";
    if(guest && !mp_decode(&mp)) return "Invalid invite";
    if(mp.coop) return "Co-op is paused";
    if(guest && !mp.coop && !mp_network_fighter(mp.fighter))
        return "Invite uses an older Arena roster";
    if(!mp.coop && (mp.screen==MP_HOST || guest) &&
       (!mp_network_ready(mp.fighter) || !mp_network_ready(pick)))
        return "Fighter Arena data missing";
    if(mp.screen==MP_CHALLENGE && !kh_rmc_find("arena-duo-tt04.ard")) return "Arena update data missing";
    if(mp.screen==MP_SOLO && (!mp_riku_kit_ready || !mp_is_riku(mp.fighter))) return "Riku Arena data missing";
    if(mp.screen==MP_OPTIONS){
        if(mp_spar_level() && !mp_network_fighter(mp.cpu))
            return "Choose a playable fighter as CPU";
        if((mp_spar_level() || mp.cpu>=MP_KAIRI) && !mp_network_ready(mp.cpu))
            return "Fighter Arena data missing";
    }
    if(guest || !mp.coop){
        char path[1024]; unsigned crc;
        FILE *f=kh_rmc_path("arena-start.bin",path,sizeof path)?fopen(path,"rb"):NULL;
        if(!f) return "Arena data missing";
        int ok=fread(arena_start,1,sizeof arena_start,f)==sizeof arena_start && fgetc(f)==EOF;
        fclose(f);
        memcpy(&crc,arena_start+8,4);
        if(!ok || memcmp(arena_start,"KH2J\x3a\0\0\0",8) || crc!=kh_save_crc(arena_start)) return "Invalid arena data";
    }
    if(!offline && coop_fd<0){
        struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(39751)};
        const char *ip=getenv("KHNMC_COOP_RELAY");
        if(!ip || inet_pton(AF_INET,ip,&addr.sin_addr)!=1) return "Set relay IPv4 in khnmc.conf";
        int fd=socket(AF_INET,SOCK_DGRAM,0);
        if(fd<0) return "Relay socket unavailable";
        if(connect(fd,(struct sockaddr *)&addr,sizeof addr)<0 || fcntl(fd,F_SETFL,O_NONBLOCK)<0){
            close(fd);return "Cannot open relay";
        }
        coop_fd=fd;
    }
    return NULL;
}

static const char *mp_connect(KCtx *g,int watch){
    typeof(mp) local=mp;
    int guest=mp.screen==MP_JOIN;
    int offline=watch || mp.screen==MP_OPTIONS || mp.screen==MP_CHALLENGE || mp.screen==MP_SOLO;
    const char *error=arena_prepare_connection(watch,guest,local.fighter,offline);
    if(error){
        mp=local;
        return error;
    }
    if(watch || guest) arena_menu_settings=local;
    mp_pick=local.fighter;
    arena_solo_riku=mp.screen==MP_SOLO;
    challenge_stage=mp.screen==MP_CHALLENGE || arena_solo_riku;
    challenge_next=0;
    challenge_hp=challenge_max_hp();
    arena_watch=watch;
    arena_watch_camera=watch;
    arena_watch_side=0;
    atomic_store(&arena_watch_switch,0);
    if(watch){
        mp.fighter=mp.watch_fighter[0];mp.cpu=mp.watch_fighter[1];mp.arena=mp.watch_arena;
        mp.level=mp_watch_difficulties[mp.watch_difficulty].level;
        mp.rounds=mp.watch_rounds;
        mp.hp=mp.watch_hp;mp.time=2;mp.unlimited=0;mp.critical=0;
    }
    arena_begin(offline,guest);
    (void)g;
    return NULL;
}
static void arena_begin(int offline,int guest){
    practice=offline;
    arena_partner_final_ko=0;
    arena_player_lock=0;
    arena_watch_defense_opening=0;
    arena_watch_advance_at=0;
    arena_clear_local_attack();
    if(!practice) memcpy(net_header+2,mp.code,16);
    mp_guest=net_guest=guest; net_mode=!practice; duel_mode=!mp.coop;
    mp_result=arena_result_peer_end=0; arena_deadline=0; arena_round=0; arena_score[0]=arena_score[1]=0; arena_guest_hp_ready=0;
    arena_rematch_supported=0;
    arena_next_round_supported=0;
    arena_result_votes=0;
    arena_result_confirm_at=0;
    arena_intro_supported=0;
    arena_intro_frames=arena_fight_until=0;
    memset(arena_hurt_until,0,sizeof arena_hurt_until);
    memset(arena_stagger_until,0,sizeof arena_stagger_until);
    memset(arena_reversal_notice,0,sizeof arena_reversal_notice);
    memset(arena_shadow,0,sizeof arena_shadow);
    atomic_store(&combo_dummy_best,(ComboDummyHud){0});
    atomic_store(&combo_dummy_longest,0);
    memset(&combo_dummy_last,0,sizeof combo_dummy_last);
    combo_dummy_mixed_next=0;
    practice_reset_saved=0;
    practice_reset_notice.until=0;
    arena_peer_seen=arena_peer_ack_at=0; arena_peer_sequence=0;
    arena_member_recovered_at=0;
    arena_guest_attack_needs_release=0;
    arena_pause_at=arena_resume_at=arena_pause_serial=0;
    memset(arena_held_poses,0,sizeof arena_held_poses);
    atomic_store(&arena_reconnecting,0);
    arena_entry_deadline=!offline && guest && !mp.coop?kh_host_ns()+ARENA_JOIN_SECONDS*1000000000ull:0;
    memset(arena_guest_style,0,sizeof arena_guest_style);
    memset(arena_guest_reversal,0,sizeof arena_guest_reversal);
    memset(arena_guest_guard,0,sizeof arena_guest_guard);
    memset(arena_guest_dash,0,sizeof arena_guest_dash);
    arena_jump_actor=0;
    arena_guest_air_motion=-1;
    arena_guest_gait_heading=-1;
    memset(guest_motion_actor,0,sizeof guest_motion_actor);
    net_motion_support=net_clock_support=network_shared_riku=0;
    atomic_store(&arena_evade_pressed,0);
    atomic_store(&arena_reversal_pressed,0);
    atomic_store(&arena_guard_pressed,0);
    atomic_store(&arena_dash_pressed,0);
    atomic_store(&arena_spar_pad,((ArenaSparPad){0}));
    const char *spar=getenv("KHNMC_ARENA_SPAR");
    arena_sparring=0;
    if(offline && !arena_watch && !challenge_stage && mp.fighter==0 && mp.level==3 && arena_native_boss_cpu() &&
       spar && (!strcmp(spar,"1") || !strcmp(spar,"2"))) arena_sparring=spar[0]-'0';
    if(arena_sparring) mp.hp=2;
    arena_nmc_room=!challenge_stage && !mp.arena && mp.fighter==0 && arena_native_boss_cpu() &&
                   kh_rmc_find("arena-nmc-tt04.ard");
    mp_peer=practice?arena_cpu():-1; mp_remote_room=0; mp_seen_field=0; ++mp_generation;
    mp_session=1; mp_departure=1;
}

static void arena_equip_reversal(KCtx *g,u64 save){
    enum { REVERSAL_ITEM=423, EQUIPPED=0x8000 };
    u64 free_slot=0;
    for(int i=0;i<80;i++){
        u64 slot=save+KB_PARTY+0x54+2*i;
        u16 entry=rd16(g,slot);
        if((entry&~EQUIPPED)==REVERSAL_ITEM){
            wr16(g,slot,REVERSAL_ITEM|EQUIPPED);
            return;
        }
        if(!entry && !free_slot) free_slot=slot;
    }
    if(free_slot) wr16(g,free_slot,REVERSAL_ITEM|EQUIPPED);
}

static void arena_restore_loadout(KCtx *g){
    enum { ITEM_LOADOUT=KB_PARTY+0x34, ITEM_WORDS=16 };
    u64 save=GS_BASE+0x9a98b0;
    /* Restore the eight carried slots and their eight automatic refill assignments. */
    memcpy(hp(g,save+ITEM_LOADOUT),arena_start+ITEM_LOADOUT,ITEM_WORDS*sizeof(u16));
    KCtx lookup=*g;
    for(int i=0;i<ITEM_WORDS;i++){
        unsigned id=blade_word(arena_start+ITEM_LOADOUT+i*sizeof(u16));
        if(!id) continue;
        u64 item=kh_call(&lookup,GS_BASE+0x3e39a0,id,0,0,0);
        if(!item) continue;
        unsigned stock=rd16(g,item+0x12);
        if(stock<KB_SLOTS) wr8(g,save+KB_BAG+stock,arena_start[KB_BAG+stock]);
    }
}

int kh_mp_depart(KCtx *g){
    if(!mp_departure || mp_result) return 0;
    wr32(g,GS_BASE+0xb1d5f4,0);
    if(!mp.coop && ((!mp_guest && mp_peer<0) || (mp_guest && !mp_remote_room))) return 0;
    if(mp.coop && mp_guest && !mp_remote_room) return 0;
    mp_departure=0;
    
    u64 save=GS_BASE+0x9a98b0;
    KCtx lookup=*g;
    int peer=mp.coop?1:mp_guest?mp_pick:mp_peer;
    u64 slot=kh_call(&lookup,GS_BASE+0x3e0f10,mp.coop || arena_nmc_room?0x5d:0x5c,0,0,0);
    u64 ally=kh_call(&lookup,GS_BASE+0x3e0f10,0x63,0,0,0);
    u64 model=kh_call(&lookup,GS_BASE+0x3e0f10,peer==0?0xa41:0x428,0,0,0);
    if(!slot || !ally || !model){mp_session=0;kh_warn("arena: missing party resources");return 0;}
    if(arena_partner()){
        arena_extra_slot=kh_call(&lookup,GS_BASE+0x3e0f10,practice_boss[arena_partner()],0,0,0);
        if(!arena_extra_slot){mp_session=0;kh_warn("arena: missing second boss");return 0;}
    }
    mp_saved_slot=slot;
    memcpy(mp_saved_row,hp(g,slot),96);
    memcpy(hp(g,slot+4),hp(g,ally+4),92);
    memcpy(hp(g,slot+8),hp(g,model+8),64);
    memcpy(hp(g,slot+88),hp(g,model+88),8);
    roster_local=0;
    int riku=kh_arena_riku_active();
    int shared_player=arena_riku_uses_shared(mp.fighter,0);
    int shared_opponent=arena_riku_uses_shared(peer,1);
    if(!mp.coop && (!roster_load(0,riku && !shared_player?0:mp.fighter==MP_KAIRI?1:mp.fighter) ||
                   !roster_load(1,!shared_opponent && mp_is_riku(peer) && peer!=MP_HOODED_RIKU?0:peer==MP_KAIRI?1:peer))){
        memcpy(hp(g,slot),mp_saved_row,96);mp_saved_slot=0;mp_session=0;kh_warn("arena: missing fighter data");return 0;
    }
    if(arena_native_boss_cpu()){
        u64 boss=kh_call(&lookup,GS_BASE+0x3e0f10,practice_boss[peer],0,0,0);
        if(!boss){memcpy(hp(g,slot),mp_saved_row,96);mp_saved_slot=0;mp_session=0;return 0;}
        memcpy(hp(g,slot+4),hp(g,boss+4),92);
    }else if(!mp.coop && mp_is_boss(peer)){
        snprintf(hp(g,slot+8),32,"AG_%s",mp_objects[peer]);
        snprintf(hp(g,slot+40),32,roster_mset_format(1,peer),mp_objects[peer]);
    }
    if(!mp.coop && (roster[0].shared_riku || mp_is_boss(mp.fighter))){
        roster_player=kh_call(&lookup,GS_BASE+0x3e0f10,0x54,0,0,0);
        if(!roster_player){memcpy(hp(g,slot),mp_saved_row,96);mp_saved_slot=0;mp_session=0;return 0;}
        memcpy(roster_names,hp(g,roster_player+8),64);
        if(roster[0].shared_riku){
            snprintf(hp(g,roster_player+8),32,"%s",shared_riku_body(mp.fighter,0));
            snprintf(hp(g,roster_player+40),32,"riku-shared.mset");
        }else{
            snprintf(hp(g,roster_player+8),32,"AR_%s",mp_objects[mp.fighter]);
            snprintf(hp(g,roster_player+40),32,roster_mset_format(0,mp.fighter),mp_objects[mp.fighter]);
        }
    }
    roster_local=!mp.coop && mp_is_boss(mp_guest?peer:mp.fighter);atomic_store(&roster_pad,'.');
    if(peer==2) snprintf((char *)hp(g,slot+8),32,"MP_AXEL_RTN");
    if(peer==MP_KAIRI) snprintf((char *)hp(g,slot+8),32,"MP_KAIRI_RTN");
    if(peer==MP_RIKU) snprintf((char *)hp(g,slot+8),32,"MP_RIKU_RTN");
    if(peer==MP_RIKU_KH2) snprintf((char *)hp(g,slot+8),32,"MP_RIKU_KH2_RTN");
    if(peer==MP_RIKU_DARK) snprintf((char *)hp(g,slot+8),32,"MP_RIKU_DARK_RTN");
    if(roster[1].shared_riku){
        snprintf(hp(g,slot+8),32,"%s",shared_riku_body(peer,1));
        snprintf(hp(g,slot+40),32,"riku-shared.mset");
    }
    if(roster[mp_guest!=0].shared_riku) roster_local=1;
    if(mp.coop && !mp_guest){
        wr32(g,GS_BASE+0xb1d5e4,1);
        wr8(g,GS_BASE+0xbf31a8,4);
        if(test_log) fprintf(stderr,"co-op host opening native Load\n");
        return -1;
    }
    memcpy(hp(g,save),arena_start,sizeof arena_start);
    if(arena_nmc_room) arena_equip_reversal(g,save);
    int look=mp.fighter==MP_KAIRI?KH_LOOK_KAIRI:mp.fighter==2?KH_LOOK_AXEL:riku || mp_is_boss(mp.fighter)?0:mp.fighter;
    wr32(g,save+0x419c,KH_FRIENDS_MARK|(look<<9));
    u16 place=mp.coop?mp_remote_room:mp_places[arena_map()];
    wr16(g,save+12,place);
    if(!mp.coop && (place==0x0804 || place==0x0605)){
        /* Bailey and the Courtyard inherit campaign enemy waves from the Arena seed. */
        unsigned room=(place&255)*64+(place>>8);
        wr16(g,save+0x12+6*room,0);
    }
    if(challenge_stage){
        wr8(g,save+0x24ff,1);
        wr32(g,save+0x36e0,0);
    }
    if(look==KH_LOOK_KAIRI){
        int slot=blade_slot(hp(g,rd64(g,GS_BASE+0x2a25370)),606);
        if(slot>=0) wr16(g,save+KB_PARTY,606);
    }
    kh_select_saved_look(g,look);
    kh_call(&lookup,GS_BASE+0x3a05f0,0,0,0,0);
    kh_call(&lookup,GS_BASE+0x2e5000,0,0,0,0);
    wr32(g,GS_BASE+0xb1d5e0,1);
    wr32(g,rd64(g,GS_BASE+0x79cf00)+0x27c,1);
    u64 layout=rd64(g,GS_BASE+0xb1d5d0);
    KCtx ctx=*g;
    kh_call(&ctx,rd64(g,rd64(g,layout)+0x20),layout,0,0,0);
    if(test_log) fprintf(stderr,"arena depart role=%s place=%04x look=%d\n",mp_guest?"guest":"host",rd16(g,save+12),look);
    if(!practice && !mp.coop) arena_entry_deadline=kh_host_ns()+ARENA_LOAD_SECONDS*1000000000ull;
    return 1;
}

static void arena_hold_intro(KCtx *g,u64 host,u64 member){
    const float (*starts)[3]=arena_spawns[arena_map()];
    roster_set(g,host+0x670,starts[0][0]);
    roster_set(g,host+0x678,starts[0][2]);
    roster_set(g,member+0x670,starts[1][0]);
    roster_set(g,member+0x678,starts[1][2]);
    arena_sync_hp(g,host,member);
}

static int arena_once_more_active(KCtx *g,int side,u64 actor,u64 frame){
    u64 last=arena_once_more_frame[side];
    if(!last || last==frame) return last!=0;
    if(frame<arena_stagger_until[side]) return 1;
    unsigned motion=rd32(g,actor+0x184);
    int airborne=duel_airborne(g,actor);
    int ready;
    if(roster_picks[side]<MP_NETWORK_PLAYABLE){
        ready=((rd32(g,actor+0x18c)&4) && (!side || !arena_guest_hit_recovery(g,actor))) ||
              (!airborne && motion==214);
    }else ready=!airborne && (!motion || motion==R_MOTION_BASE+R_IDLE || motion==R_MOTION_BASE+R_RUN);
    if(ready || (!airborne && frame-last>=ARENA_COMBO_TIMEOUT)){
        arena_once_more_frame[side]=0;
        return 0;
    }
    if(airborne) arena_once_more_frame[side]=frame;
    return 1;
}

static void combo_dummy_recovery_tick(KCtx *g,u64 member,u64 frame){
    if(!practice_combo_last_hit) return;
    u64 age=arena_combat_frames-practice_combo_last_hit;
    if(practice_combo_active && age){
        if(duel_airborne(g,member)){
            combo_dummy_last_air_frame=arena_combat_frames;
            return;
        }
        unsigned motion=rd32(g,member+0x184);
        /* Companion motion 214 is the run that can start directly after a reaction. */
        int ready=roster_picks[1]<MP_NETWORK_PLAYABLE?
            ((rd32(g,member+0x18c)&4) || motion==214):(!motion || motion==R_MOTION_BASE+R_IDLE);
        ready=ready && frame>=arena_stagger_until[1];
        /* A long flight must leave time for the native landing reaction. */
        u64 ground_since=practice_combo_last_hit>combo_dummy_last_air_frame?practice_combo_last_hit:combo_dummy_last_air_frame;
        if(ready || arena_combat_frames-ground_since>=ARENA_COMBO_TIMEOUT){
            combo_dummy_record(frame);
            practice_combo_active=0;
            practice_combo_ended_at=arena_combat_frames;
            unsigned frames=age<COMBO_HUD_FRAME_MAX?(unsigned)age:COMBO_HUD_FRAME_MAX;
            practice_combo_recovery=ready?frames:COMBO_HUD_TIMED_OUT;
            if(ready && mp.level==MP_COMBO_GUARD_TIMED){
                unsigned window=arena_guard_window(1);
                combo_dummy_guard_until=arena_combat_frames+window;
                if(test_log) fprintf(stderr,"combo dummy recovery guard frame=%llu window=%u\n",
                                     (unsigned long long)frame,window);
            }
            if(test_log) fprintf(stderr,"combo dummy ended hits=%d damage=%d frame=%llu air=0\n",
                                practice_hits[0],practice_damage[0],(unsigned long long)frame);
        }
    }
    if(!practice_combo_active){
        arena_hp[1]=arena_max_hp(1);
        arena_once_more_frame[1]=0;
        practice_combo_last_hit=0;
        if(test_log) fprintf(stderr,"combo dummy recovered hp=%d hits=%d damage=%d frame=%llu\n",
                            arena_hp[1],practice_hits[0],practice_damage[0],(unsigned long long)frame);
    }
}

static void arena_finish_round(u64 frame){
    /* A late attack tap can land after the round finishes. */
    arena_result_confirm_at=frame+ARENA_RESULT_CONFIRM_FRAMES;
    if(challenge_stage) mp_result=arena_hp[0]>0 && arena_hp[1]<=0 && arena_extra_hp<=0?2:3;
    else mp_result=arena_hp[0]==arena_hp[1]?4:arena_hp[0]>arena_hp[1]?2:3;
    if(mp_result<4) arena_score[mp_result-2]++;
    if(arena_watch && mp.watch_auto && arena_round<=mp.rounds) arena_watch_advance_at=frame+ARENA_WATCH_RESULT_FRAMES;
    if(test_log) fprintf(stderr,"arena round %d finished result=%d hp=%d,%d score=%d,%d frame=%llu\n",
        arena_round,mp_result,arena_hp[0],arena_hp[1],arena_score[0],arena_score[1],(unsigned long long)frame);
}

static void arena_tick(KCtx *g,u64 frame,u64 host,u64 member,int peer){
    if(!kh_mp_arena_active() || mp_guest || challenge_next || arena_result_leaving || (!peer && !arena_deadline)) return;
    if(arena_watch && arena_watch_advance_at && frame>=arena_watch_advance_at) mp_restart=1;
    if((!arena_deadline || mp_restart || practice_reset) &&
       (!host || !member || (arena_partner() && !arena_extra_actor))) return;
    const float (*starts)[3]=arena_partner()?arena_duo_spawns:
        arena_solo_final_duel()?arena_solo_final_spawns:arena_spawns[arena_map()];
    if(practice_reset==PRACTICE_CYCLE_RESPONSE){
        static const int responses[]={MP_COMBO_DUMMY,MP_COMBO_GUARD,MP_COMBO_REVERSAL,MP_COMBO_MIXED,MP_COMBO_GUARD_TIMED};
        for(unsigned i=0;i<sizeof responses/sizeof *responses;i++)
            if(mp.level==responses[i]){
                mp.level=responses[(i+1)%(sizeof responses/sizeof *responses)];
                break;
            }
        combo_dummy_mixed_next=0;
        practice_reset=PRACTICE_GROUND_RESET;
        if(test_log) fprintf(stderr,"combo dummy response=%d frame=%llu\n",mp.level,(unsigned long long)frame);
    }
    if(practice_reset==PRACTICE_MARK_RESET){
        practice_reset=0;
        practice_reset_notice.until=frame+90;
        const char *mode=arena_combo_dummy()?"combo dummy":"sparring";
        if(practice_reset_saved){
            practice_reset_saved=0;
            practice_reset_notice.kind=RESET_NOTICE_CLEARED;
            if(test_log) fprintf(stderr,"%s reset position cleared\n",mode);
        }else if(duel_airborne(g,host) || duel_airborne(g,member)){
            practice_reset_notice.kind=RESET_NOTICE_LAND;
        }else{
            memcpy(practice_reset_point[0],hp(g,host+0x670),sizeof practice_reset_point[0]);
            memcpy(practice_reset_point[1],hp(g,member+0x670),sizeof practice_reset_point[1]);
            practice_reset_yaw[0]=roster_float(g,host+0x68c);
            practice_reset_yaw[1]=roster_float(g,member+0x68c);
            practice_reset_saved=1;
            practice_reset_notice.kind=RESET_NOTICE_SAVED;
            if(test_log){
                const float *from=practice_reset_point[0],*to=practice_reset_point[1];
                fprintf(stderr,"%s reset position saved player %.0f %.0f %.0f opponent %.0f %.0f %.0f\n",
                        mode,from[0],from[1],from[2],to[0],to[1],to[2]);
            }
        }
    }
    if(practice_reset==PRACTICE_SWAP && (duel_airborne(g,host) || duel_airborne(g,member))){
        practice_reset=0;
        practice_reset_notice.kind=RESET_NOTICE_LAND;
        practice_reset_notice.until=frame+90;
    }
    if(!arena_deadline || mp_restart || practice_reset){
        int reset_round=practice_reset && !arena_combo_dummy();
        int reset_combat=practice_reset || mp_restart;
        /* Native boss effects retain references to their attacks until the effects end. */
        if(reset_combat){
            arena_cancel_attacks(g,host,arena_native_boss_cpu()?0:member);
            arena_cancel_items(g,host,member);
        }
        if(practice_reset){
            arena_require_fresh_input(ARENA_COMBAT_BUTTONS|0x8100u);
            atomic_store(&arena_evade_pressed,0);
            atomic_store(&arena_reversal_pressed,0);
            atomic_store(&arena_guard_pressed,0);
            memset(arena_guard,0,sizeof arena_guard);
            memset(arena_reversal_at,0,sizeof arena_reversal_at);
            memset(arena_reversal_held,0,sizeof arena_reversal_held);
            memset(arena_evade_path,0,sizeof arena_evade_path);
        }
        arena_clear_local_attack();
        memset(arena_cpu_ai,0,sizeof arena_cpu_ai);
        memset(arena_counter,0,sizeof arena_counter);
        memset(arena_hurt_until,0,sizeof arena_hurt_until);
        memset(arena_stagger_until,0,sizeof arena_stagger_until);
        int air_reset=practice_reset==PRACTICE_AIR_RESET;
        int swap=practice_reset==PRACTICE_SWAP;
        int saved_reset=!swap && practice_reset_saved && (arena_combo_dummy() || arena_pvp_spar());
        float *player_start=arena_round_spawns[0];
        float *member_start=arena_round_spawns[1];
        if(swap){
            memcpy(player_start,hp(g,member+0x670),sizeof starts[0]);
            memcpy(member_start,hp(g,host+0x670),sizeof starts[1]);
            practice_reset_notice.until=0;
        }else if(saved_reset){
            memcpy(player_start,practice_reset_point[0],sizeof starts[0]);
            memcpy(member_start,practice_reset_point[1],sizeof starts[1]);
        }else{
            memcpy(player_start,starts[0],sizeof starts[0]);
            memcpy(member_start,starts[1],sizeof starts[1]);
            if(arena_sparring==2) member_start[0]=starts[0][0]+160;
            if(arena_combo_dummy()){
                float dx=starts[1][0]-starts[0][0],dz=starts[1][2]-starts[0][2];
                float gap=air_reset?92:mp.combo_dash_start?520:150;
                float scale=gap/hypotf(dx,dz);
                member_start[0]=starts[0][0]+dx*scale;
                member_start[1]=starts[0][1];
                member_start[2]=starts[0][2]+dz*scale;
            }
        }
        memcpy(hp(g,host+0x670),player_start,sizeof starts[0]);
        memcpy(hp(g,member+0x670),member_start,sizeof starts[1]);
        if(reset_combat){
            arena_reset_fighter(g,host);
            arena_reset_fighter(g,member);
            if(practice_reset) roster[0].combo=roster[1].combo=0;
            if(practice_reset && !challenge_stage) arena_restore_loadout(g);
            /* The native full refill also clears the MP charge timer. */
            KCtx call=*g;
            kh_call(&call,GS_BASE+0x3c20c0,rd64(g,host+0x5c0),0,0,0);
            if(practice || mp_peer==MP_KAIRI)
                kh_call(&call,GS_BASE+0x3c20c0,rd64(g,member+0x5c0),0,0,0);
            if(practice && !arena_combo_dummy()) duel_release(g);
            memset(arena_once_more_frame,0,sizeof arena_once_more_frame);
            memset(arena_evade_end,0,sizeof arena_evade_end);
        }
        if(saved_reset){
            roster_face_direction(g,host,practice_reset_yaw[0]);
            roster_face_direction(g,member,practice_reset_yaw[1]);
        }else{
            roster_face(g,host,member);
            roster_face(g,member,host);
        }
        if(arena_extra_actor){
            const float *other=arena_duo_spawns[2];
            memcpy(hp(g,arena_extra_actor+0x670),other,sizeof arena_duo_spawns[2]);
            roster_face(g,arena_extra_actor,host);
            if(test_log) fprintf(stderr,"arena second boss %s starts %.0f %.0f %.0f\n",mp_fighters[arena_partner()],other[0],other[1],other[2]);
        }
        if(test_log){
            fprintf(stderr,"arena starts: player %.0f %.0f %.0f opponent %.0f %.0f %.0f\n",
                    player_start[0],player_start[1],player_start[2],member_start[0],member_start[1],member_start[2]);
            if(practice_reset) fprintf(stderr,"practice reset positions player=1 cpu=1\n");
        }
        if(arena_combo_dummy()){
            memset(arena_dash,0,sizeof arena_dash);
            combo_dummy_hold_position=saved_reset || !air_reset;
            if(practice_reset && practice_combo_active) combo_dummy_record(frame);
            combo_dummy_reset_attempt();
            arena_hp[0]=arena_max_hp(0);
            if(air_reset){
                arena_start_jump(g,member,ACTION_JUMP);
                if(roster[1].shared_riku || roster_picks[1]==MP_HOODED_RIKU){
                    roster[1].actor=member;
                    roster_motion(g,&roster[1],R_JUMP,frame);
                }else arena_play_motion(g,member,3);
                if(test_log) fprintf(stderr,"combo dummy air reset frame=%llu\n",(unsigned long long)frame);
            }
        }
        if(reset_round){
            arena_round=arena_score[0]=arena_score[1]=0;
            arena_deadline=0;
        }
        practice_reset=0;
    }else if(arena_combo_dummy() && combo_dummy_hold_position && !practice_hits[0]){
        roster_set(g,member+0x670,arena_round_spawns[1][0]);
        roster_set(g,member+0x678,arena_round_spawns[1][2]);
    }else if(practice && !arena_cpu_level() && !arena_combo_dummy()){
        roster_set(g,member+0x670,starts[1][0]);
        roster_set(g,member+0x678,starts[1][2]);
    }
    if(mp_restart){
        for(int i=0;i<2;i++){roster[i].actor=0;roster[i].next_limit=0;roster[i].combo=0;}
        mp_restart=0; mp_result=0;
        arena_watch_advance_at=0;
        if((practice && !arena_watch) || arena_round>mp.rounds){
            arena_restore_loadout(g);
            arena_round=0;
            arena_score[0]=arena_score[1]=0;
        }
        arena_deadline=0;
    }
    if(mp_result) return;
    if(arena_deadline && !arena_intro_frames) ++arena_combat_frames;
    if(!arena_deadline){
        /* The dummy reserves frame zero for an attempt that has not landed a hit. */
        arena_combat_frames=arena_combo_dummy()?1:0;
        arena_round++;
        arena_jump_actor=0;
        arena_guest_gait_heading=-1;
        memset(practice_hits,0,sizeof practice_hits);memset(practice_damage,0,sizeof practice_damage);
        memset(combo_style,0,sizeof combo_style);
        memset(arena_once_more_frame,0,sizeof arena_once_more_frame);
        memset(arena_evade_end,0,sizeof arena_evade_end);
        memset(arena_reversal_at,0,sizeof arena_reversal_at);
        memset(arena_counted_reversal,0,sizeof arena_counted_reversal);
        memset(arena_reversal_notice,0,sizeof arena_reversal_notice);
        memset(arena_shadow,0,sizeof arena_shadow);
        memset(arena_reversal_held,0,sizeof arena_reversal_held);
        memset(arena_guard,0,sizeof arena_guard);
        memset(arena_dash,0,sizeof arena_dash);
        arena_hp[0]=challenge_stage?challenge_hp:arena_max_hp(0);
        arena_hp[1]=arena_max_hp(1);
        arena_spar_start=frame;
        if(arena_watch){
            for(int side=0;side<2;side++)
                if(arena_expert_or_higher(side)) arena_cpu_ai[side].reactions=arena_watch_defense_opening;
            arena_watch_defense_opening^=1;
        }
        if(arena_partner()) arena_extra_hp=challenge_fight()->partner_hp;
        if(test_log && challenge_stage)
            fprintf(stderr,"%s %d/%d cpu=%s level=%u exp=%u hp=%d,%d\n",
                    arena_solo_riku?"solo riku":"level-one gauntlet",challenge_stage,CHALLENGE_FIGHTS,
                mp_fighters[arena_cpu()],rd8(g,GS_BASE+0x9a98b0+0x24ff),rd32(g,GS_BASE+0x9a98b0+0x36e0),arena_hp[0],arena_hp[1]);
        else if(test_log && arena_watch){
            fprintf(stderr,"%s CPU match %s vs %s hp=%d,%d\n",mp_watch_difficulties[mp.watch_difficulty].label,
                    mp_fighters[mp.fighter],mp_fighters[mp.cpu],arena_hp[0],arena_hp[1]);
            fprintf(stderr,"arena CPU tiers first=%s second=%s\n",mp_watch_difficulties[mp.watch_difficulty].label,
                    mp_watch_difficulties[mp_watch_difficulty(1)].label);
        }
        else if(test_log && arena_pvp_spar())
            fprintf(stderr,"%s player=%s cpu=%s hp=%d,%d\n",
                    mp.level==MP_MASTER_SPAR?"Master sparring":mp.level==MP_EXPERT_SPAR?"Expert sparring":"PvP sparring",
                    mp_fighters[mp.fighter],mp_fighters[mp.cpu],arena_hp[0],arena_hp[1]);
        else if(test_log && practice)fprintf(stderr,"practice player=%s cpu=%s level=%d infinite=%d hp=%d,%d\n",
            mp_fighters[mp.fighter],mp_fighters[mp.cpu],mp.level,mp.unlimited,arena_hp[0],arena_hp[1]);
        int time=practice && !arena_watch?mp.practice_time:mp.time;
        if(arena_combo_dummy() || (!challenge_stage && time==MP_PRACTICE_NO_TIMER))
            arena_deadline=UINT64_MAX;
        else arena_deadline=arena_round_now()+(u64)(challenge_stage?90:mp_seconds[time])*1000000000ull;
        if(!practice && arena_intro_supported){
            arena_intro_frames=ARENA_INTRO_FRAMES;
            arena_fight_until=0;
            arena_hold_intro(g,host,member);
            return;
        }
        if(test_log) fprintf(stderr,"arena round %d started frame=%llu\n",arena_round,(unsigned long long)frame);
    }
    if(arena_intro_frames){
        if(!--arena_intro_frames){
            arena_deadline=arena_round_now()+(u64)mp_seconds[mp.time]*1000000000ull;
            arena_fight_until=frame+ARENA_FIGHT_NOTICE_FRAMES;
            if(test_log) fprintf(stderr,"arena round %d started frame=%llu\n",arena_round,(unsigned long long)frame);
        }
        arena_hold_intro(g,host,member);
        return;
    }
    unsigned recovered=arena_recover_station_fighters(g,frame,host,member,starts);
    if(recovered&2) peer='.';
    if(arena_combo_dummy() && combo_dummy_reversing() && arena_evade_end[1] &&
       frame+ARENA_REVERSAL_FRAMES==arena_evade_end[1]){
        if(rd32(g,member+0x184)==combo_dummy_reversal_motion()){
            arena_play_motion(g,member,roster_picks[1]>=MP_NETWORK_PLAYABLE?R_MOTION_BASE+R_IDLE:0);
            roster_face(g,member,host);
        }
        if(test_log){
            float dx=roster_float(g,member+0x670)-arena_evade_path[1].x;
            float dz=roster_float(g,member+0x678)-arena_evade_path[1].z;
            fprintf(stderr,"combo dummy reversal ended frame=%llu distance=%.1f\n",
                    (unsigned long long)frame,hypotf(dx,dz));
        }
    }
    if(arena_combo_dummy()){
        if(recovered&2){
            if(practice_combo_active) combo_dummy_record(frame);
            combo_dummy_reset_attempt();
        }else combo_dummy_recovery_tick(g,member,frame);
    }
    arena_spar_frame(g,frame,host,member,recovered);
    if(arena_cpu_duel()) peer=(u8)arena_cpu_keys[1];
    else if(roster[1].shared_riku && member && !(recovered&2))
        peer=arena_practice_cpu_direction(g,frame,member,host);
    static int remote_key;static u64 remote_at;
    if(peer){remote_key=peer;remote_at=frame;}
    u64 actors[]={host,member};
    int local_key=arena_watch?(u8)arena_cpu_keys[0]:atomic_load(&roster_pad);
    for(int side=0;side<2;side++){
        u64 actor=actors[side];
        if(!actor) continue;
        if(mp.critical && !challenge_stage) arena_once_more_active(g,side,actor,frame);
        int roster_tech=arena_roster_tech(roster_picks[side],side);
        int roster_dash=arena_roster_dash_supported(roster_picks[side],side);
        if(roster_picks[side]>=MP_NETWORK_PLAYABLE && !roster_dash) continue;
        int key=side?peer:roster_dash || arena_watch?local_key:0;
        int hurt=side?arena_guest_hit_recovery(g,actor):arena_host_hit_recovery(g,actor,rd32(g,actor+0x184));
        int ready=!(recovered&(1u<<side)) && arena_roster_ready(side,frame) && !hurt;
        u64 opponent=side?host:arena_player_opponent(g,member);
        if(ready && side && !roster_tech && !practice && peer=='J' && frame>=arena_evade_end[side] &&
           !arena_attack_locked(side,frame) && !duel_airborne(g,actor)){
            arena_jump_y=roster_float(g,actor+0x674);
            arena_start_jump(g,actor,ACTION_CARPET_JUMP);
            arena_play_motion(g,actor,3);
            arena_jump_actor=actor;
            if(test_log) fprintf(stderr,"arena guest jump frame=%llu\n",(unsigned long long)frame);
        }
        int tech_rules=side?arena_duel_rules():arena_player_tech();
        int tech=tech_rules || roster_tech;
        int dash=(tech || (!side && arena_combo_dummy())) &&
            (side || roster_dash || arena_watch?key=='H':atomic_load(&arena_dash_pressed));
        float dx,dz;
        float distance=dash || arena_dashing(side,frame)?arena_dash_offset(g,actor,opponent,&dx,&dz):0;
        if(arena_dashing(side,frame) && !arena_dash_has_space(distance)) arena_dash[side].until=0;
        if(tech && opponent && (!side || peer)){
            int held=side || roster_tech || arena_watch?key=='V':atomic_load(&arena_reversal_pressed);
            int guard=side || roster_tech || arena_watch?key=='G':atomic_load(&arena_guard_pressed);
            if(ready && guard && !arena_guard[side].held && frame>=arena_guard[side].ready &&
               frame>=arena_evade_end[side] && !arena_attack_locked(side,frame)){
                arena_guard[side].until=frame+arena_guard_window(side);
                arena_guard[side].ready=frame+ARENA_GUARD_REARM;
                arena_guard[side].blocked_until=0;
                roster_face(g,actor,opponent);
                if(test_log) fprintf(stderr,"arena guard side=%d frame=%llu\n",side,(unsigned long long)frame);
            }
            arena_guard[side].held=guard;
            if(ready && held && !arena_reversal_held[side] && frame>=arena_evade_end[side] && !arena_attack_locked(side,frame)){
                arena_reversal_at[side]=frame;
                arena_reversal_serial[side]=arena_reversal_serial[side]%ARENA_WIRE_REVERSAL_MASK+1;
                arena_reversal_step(g,side,actor,opponent,frame);
                if(side) duel_last_attack=frame>=DUEL_ATTACK_COOLDOWN?frame-DUEL_ATTACK_COOLDOWN:0;
                if(!roster_tech){
                    if(side) arena_play_motion(g,actor,2);
                    else arena_player_evade_motion(g,actor,roster_picks[0]==0?696:814);
                }
                if(test_log) fprintf(stderr,"arena reversal side=%d frame=%llu\n",side,(unsigned long long)frame);
            }
            arena_reversal_held[side]=held;
        }
        if(ready && dash && !arena_dash[side].held && arena_dash_has_space(distance) && distance<=1200 &&
           frame>=arena_dash[side].ready && frame>=arena_evade_end[side] && !arena_attack_locked(side,frame)){
            unsigned duration=roster[side].shared_riku || arena_fighter(side)==MP_HOODED_RIKU?ARENA_HOODED_DASH_FRAMES:ARENA_DASH_FRAMES;
            arena_dash[side].until=frame+duration;
            arena_dash[side].ready=frame+ARENA_DASH_REARM;
            if(arena_cpu_duel() && (side || arena_watch)){
                ArenaCpu *cpu=&arena_cpu_ai[side];
                cpu->dash_distance=distance;
                cpu->dash_target_x=roster_float(g,opponent+0x670);
                cpu->dash_target_z=roster_float(g,opponent+0x678);
            }
            if(side) duel_last_attack=frame>=DUEL_ATTACK_COOLDOWN?frame-DUEL_ATTACK_COOLDOWN:0;
            if(roster_dash) roster_face(g,actor,opponent);
            else arena_dash_motion(g,side,actor,opponent);
            if(test_log) fprintf(stderr,"arena light dash side=%d frame=%llu distance=%.1f\n",
                                side,(unsigned long long)frame,distance);
        }
        if(opponent && (!side || peer)) arena_dash[side].held=dash;
        if(roster_dash && !roster_tech) continue;
        /* The directly played roll has no native action to return Kairi to locomotion. */
        if(!side && mp.fighter==MP_KAIRI && arena_evade_end[0] &&
           frame+ARENA_REVERSAL_FRAMES>=arena_evade_end[0] && rd32(g,actor+0x184)==KAIRI_EVADE_MOTION)
            arena_reset_fighter(g,actor);
        /* The native recoil clip provides the backstep pose. Release it when travel ends. */
        if(!side && mp.fighter==MP_RIKU_KH2 && arena_evade_end[0] &&
           frame+ARENA_REVERSAL_FRAMES==arena_evade_end[0] && rd32(g,actor+0x184)==KH2_RIKU_BACKSTEP_MOTION)
            arena_reset_fighter(g,actor);
        if(arena_evade_path[side].rolling && !arena_evading(side,frame)){
            arena_evade_path[side].rolling=0;
            unsigned motion=rd32(g,actor+0x184);
            /* A directly played roll has no native action to unlock Attack. */
            if(!side && motion==arena_player_evade_slot(814)) arena_reset_fighter(g,actor);
            else if(side && arena_native_steered_companion(actor) && motion==ARENA_GUEST_ROLL_MOTION){
                arena_play_motion(g,actor,0);
                if(opponent) roster_face(g,actor,opponent);
            }
        }
        if(arena_reversing(side,frame)) continue;
        if(opponent && arena_reversal_at[side] && frame-arena_reversal_at[side]==ARENA_REVERSAL_FRAMES)
            roster_face(g,actor,opponent);
        int evade=side || roster_tech?key=='E':atomic_load(&arena_evade_pressed);
        if(ready && evade && frame>=arena_evade_end[side] && (!tech_rules || !arena_attack_locked(side,frame))){
            float x=0,z=0;
            if(opponent) away_from(g,actor,opponent,1,&x,&z);
            arena_start_evade(g,side,actor,x,z,frame);
            if(!side && !roster_tech){
                arena_player_evade_motion(g,actor,814);
                arena_evade_path[side].rolling=1;
            }
            else if(kh_arena_guest_steering(g,actor) && !duel_airborne(g,actor) &&
                    arena_mirror_motion(g,actor,ARENA_GUEST_ROLL_MOTION)){
                arena_evade_path[side].rolling=1;
                if(x || z) roster_face_direction(g,actor,atan2f(x,z));
            }
            if(test_log) fprintf(stderr,"arena evade side=%d frame=%llu\n",side,(unsigned long long)frame);
        }
    }
    if(member && roster_picks[1]>=3)wr32(g,member+0x4dc,2);
    roster_step(g,0,host,member,local_key,frame);
    if(!arena_native_boss_cpu()) roster_step(g,1,member,host,frame-remote_at<=8?remote_key:'.',frame);
    if(!(recovered&2) && kh_arena_guest_steering(g,member) && !arena_attack_locked(1,frame) &&
       frame+ARENA_REVERSAL_FRAMES>=arena_evade_end[1] && frame>=arena_hurt_until[1] && !duel_airborne(g,member)){
        int heading=coop_actor==member && coop_place==net_place?guest_move_heading((u8)coop_direction):-1;
        unsigned motion=heading>=0;
        if(heading>=0) arena_guest_gait_heading=heading;
        if(arena_guest_gait_heading>=0) roster_face_direction(g,member,arena_guest_gait_heading*guest_heading_unit);
        if(rd32(g,member+0x184)!=motion){
            arena_play_motion(g,member,motion);
            if(test_log) fprintf(stderr,"arena host guest gait motion=%u frame=%llu\n",
                                 rd32(g,member+0x184),(unsigned long long)frame);
        }
    }else arena_guest_gait_heading=-1;
    if(practice && !challenge_stage){
        u64 sheet=rd64(g,host+0x5c0);
        if(mp.unlimited&2) wr32(g,sheet+0x180,rd32(g,sheet+0x184));
        if(mp.unlimited&4) refill_drive(g,host);
    }
    int defeated=arena_hp[1]<=0 && arena_extra_hp<=0;
    if(arena_hp[0]<=0 || defeated || arena_round_now()>=arena_deadline){
        arena_finish_round(frame);
        arena_cancel_fight_actions(g,host,member);
    }
    arena_sync_hp(g,host,member);
}

static void arena_ignore_impact(KCtx *g,u64 defender){
    /* Both native damage builders retain the hit record across CalcDamage. Flag it as immune. */
    u64 caller=rd64(g,KH_RSP(g)),hit=0;
    if(caller==GS_BASE+0x3ce8a7) hit=KH_R64(g,KO_R14);
    if(caller==GS_BASE+0x3cefc0) hit=KH_RBP(g);
    if(!GA_OK(hit) || !GA_OK(hit+0x28)) return;
    KCtx lookup=*g;
    if(kh_call(&lookup,GS_BASE+0x4ad270,rd32(g,hit+0x14),0,0,0)!=defender) return;
    wr32(g,hit+0x18,rd32(g,hit+0x18)|4u);
    wr8(g,hit+0x26,0);
}

static int arena_restore_health(int side,int amount,u64 frame){
    if(mp_result || amount<=0 || arena_hp[side]<=0) return 0;
    int missing=arena_max_hp(side)-arena_hp[side];
    int restored=amount<missing?amount:missing;
    if(restored<=0) return 0;
    arena_set_health(side,arena_hp[side]+restored,frame);
    return restored;
}

void kh_arena_item_heal(KCtx *g,u64 sheet,int amount){
    if(!kh_mp_arena_active() || mp_guest || mp_departure || !arena_deadline || arena_pause_at ||
       arena_intro_frames || arena_practice_paused()) return;
    const u64 actors[]={net_host,net_member};
    for(int side=0;side<2;side++){
        if(actors[side] && rd64(g,actors[side]+0x5c0)==sheet){
            int restored=arena_restore_health(side,amount,kh_game_frames());
            if(test_log && restored) fprintf(stderr,"arena item restored side=%d amount=%d hp=%d\n",
                                            side,restored,arena_hp[side]);
            return;
        }
    }
}

static int arena_damage(KCtx *g,u64 attacker,u64 victim,u64 attack,s32 damage,u64 frame){
    if(!kh_mp_arena_active()) return damage;
    if(mp_guest){
        /* The host owns both health totals. Local replayed hits must never trigger Game Over. */
        if(victim && !mp_departure){
            const u64 actors[]={rd64(g,GS_BASE+0x2a11100),rd64(g,GS_BASE+0x2a239b0)};
            for(unsigned side=0;side<2;side++)
                if(GA_OK(actors[side]+0x5c0) && victim==rd64(g,actors[side]+0x5c0)) return 0;
        }
        return damage;
    }
    if(!arena_deadline || !net_host) return damage;
    int target=-1,defeated_boss=0;
    if(attacker==net_host){
        if(net_member && victim==rd64(g,net_member+0x5c0)) target=1;
        else if(arena_extra_actor && victim==rd64(g,arena_extra_actor+0x5c0)) target=2;
    }else if(attacker && victim==rd64(g,net_host+0x5c0)){
        int boss=attacker==net_member?1:attacker==arena_extra_actor?2:0;
        if(!boss && arena_native_boss_cpu() && GA_OK(attacker+0x91f)){
            /* Larxene's attacking copies share the boss's object entry. */
            u64 entry=rd64(g,attacker+0x918);
            if(entry) boss=entry==mp_saved_slot?1:entry==arena_extra_slot?2:0;
        }
        if(boss){
            target=0;
            defeated_boss=arena_partner() && (boss==1?arena_hp[1]<=0:arena_extra_hp<=0);
            if(defeated_boss && test_log && damage>0)
                fprintf(stderr,"arena ignored defeated boss hit foe=%d frame=%llu\n",boss,(unsigned long long)frame);
        }
    }
    int caster=attacker==net_host?0:attacker && attacker==net_member?1:-1;
    int self=caster>=0 && victim==rd64(g,attacker+0x5c0);
    if(target<0 && !self) return damage;
    /* CalcDamage returns the native Cure amount as a positive number. */
    int cure=GA_OK(attack) && GA_OK(attack+5) && rd8(g,attack+5)==1 && rd8(g,attack+4)==6;
    u64 defender=self?attacker:target==2?arena_extra_actor:target?net_member:net_host;
    if(defeated_boss || mp_result || arena_pause_at || arena_intro_frames || arena_practice_paused()){
        if(damage>0) arena_ignore_impact(g,defender);
        return 0;
    }
    if(self && !cure) return arena_duel_rules() && damage>0?0:damage;
    if(cure){
        if(!self){
            arena_ignore_impact(g,defender);
            return 0;
        }
        int restored=arena_restore_health(caster,damage,frame);
        if(test_log && restored) fprintf(stderr,"arena Cure side=%d restored=%d hp=%d frame=%llu\n",
                                        caster,restored,arena_hp[caster],(unsigned long long)frame);
        return restored;
    }
    if(target==2){
        if(damage<=0 || !arena_extra_hp) return 0;
        arena_extra_hp=mp_hp_after_hit(arena_extra_hp,damage,0);
        if(!arena_extra_hp && !arena_hp[1]) arena_partner_final_ko=1;
        if(test_log) fprintf(stderr,"arena damage target=2 amount=%d remaining=%d\n",damage,arena_extra_hp);
        return arena_extra_hp?damage:rd32(g,victim);
    }
    int dummy_reversal=target && arena_combo_dummy() && combo_dummy_reversing();
    if((arena_duel_rules() || arena_combo_dummy()) && arena_attack_locked(1-target,frame)){
        if(damage>0 && (frame<arena_guard[1-target].recoil_until || frame<arena_stagger_until[1-target]))
            arena_ignore_impact(g,defender);
        return 0;
    }
    if(arena_evading(target,frame)){
        if(damage>0) arena_ignore_impact(g,defender);
        if(damage>0 && !dummy_reversal && arena_reversing(target,frame)){
            arena_reversal_notice[target]=frame+ARENA_REVERSAL_NOTICE_FRAMES;
            if(arena_counted_reversal[target]!=arena_reversal_at[target]){
                arena_counted_reversal[target]=arena_reversal_at[target];
                arena_counter_defended(target,ARENA_COUNTER_REVERSAL,frame);
            }
            if(!mp_result && arena_dark_riku(target) &&
               shadow_arm(&arena_shadow[target],arena_combat_frames,arena_reversal_at[target]) && test_log)
                fprintf(stderr,"arena Shadow Counter ready side=%d frame=%llu\n",target,(unsigned long long)frame);
            if(test_log) fprintf(stderr,"arena reversal avoided hit side=%d frame=%llu\n",target,(unsigned long long)frame);
        }
        return 0;
    }
    int native_attacker=roster_picks[1-target]<MP_NETWORK_PLAYABLE;
    if(damage<=0 && native_attacker)return damage;
    int native_defender=roster_picks[target]<MP_NETWORK_PLAYABLE;
    int scripted_duelist=arena_roster_tech(roster_picks[target],target);
    s16 move_power=0;
    int standard_spell=0,melee=0;
    if(!challenge_stage && native_attacker && (native_defender || scripted_duelist) &&
       GA_OK(attack) && GA_OK(attack+7)){
        unsigned kind=rd8(g,attack+5);
        melee=kind==0;
        standard_spell=kind==1 && rd8(g,attack+4)<5;
        if(melee || standard_spell)
            move_power=(s16)rd16(g,attack+6);
    }
    if(!native_defender){
        if(!scripted_duelist && (roster[target].bank==R_GUARD || roster[target].bank==R_DODGE))return 0;
        if(!arena_watch && native_attacker && move_power<=0)damage=4;
    }
    int level=arena_cpu_level();
    if(!native_attacker && (target || !arena_native_boss_cpu())){
        damage=roster_damage(g,1-target,attack);
        if(!damage) return 0;
    }
    if((arena_duel_rules() || (!target && challenge_stage) || roster[target].shared_riku) &&
       damage>0 && frame<arena_guard[target].until){
        int close=arena_guard_close(g,defender,attacker);
        if(close || standard_spell){
            arena_ignore_impact(g,defender);
            if(arena_guarding(target,frame)){
                /* End the stance now and protect any other contacts already in this frame. */
                arena_guard[target].until=frame+1;
                arena_guard[target].blocked_until=frame+36;
                if(close) arena_guard[1-target].recoil_until=frame+ARENA_GUARD_RECOIL;
                if(target) duel_last_attack=frame>=DUEL_ATTACK_COOLDOWN?frame-DUEL_ATTACK_COOLDOWN:0;
                arena_counter_defended(target,ARENA_COUNTER_GUARD,frame);
                if(roster[target].shared_riku)
                    shadow_arm(&arena_shadow[target],arena_combat_frames,frame);
                if(test_log) fprintf(stderr,"arena guard blocked side=%d frame=%llu\n",target,(unsigned long long)frame);
            }
            return 0;
        }
    }
    int duel=arena_duel_rules();
    if(move_power>0 || (duel && melee)){
        /* Campaign stats differ by seat. Preserve the power of each contact on a shared scale. */
        damage=move_power>0?(move_power*6+99)/100:6;
        if(duel && melee && damage>12) damage=12;
    }
    if(!duel){
        if(damage<=0 || (!target && !level))return 0;
        if(!target && level==1) damage=(damage+1)/2;
        if(!target && level==3) damage+=damage/2+1;
        /* The two bosses can overlap attacks, and campaign specials can exceed the entire Level 1 health pool. */
        if(!target && arena_partner() && damage>GAUNTLET_DUO_MAX_HIT) damage=GAUNTLET_DUO_MAX_HIT;
        if(arena_combo_dummy() && target){
            /* The native fighter can recover before the next Arena frame poll. */
            if(practice_combo_active) combo_dummy_recovery_tick(g,defender,frame);
            if(!practice_combo_active){
                int mixed=mp.level==MP_COMBO_MIXED;
                int timed=mp.level==MP_COMBO_GUARD_TIMED;
                int guarded=arena_combat_frames<combo_dummy_guard_until;
                if(timed && guarded) guarded=standard_spell || arena_guard_close(g,defender,attacker);
                if(practice_hits[0] && (guarded ||
                                       ((mp.level==MP_COMBO_GUARD || mixed || dummy_reversal) && !practice_combo_gap))){
                    arena_ignore_impact(g,defender);
                    if(!practice_combo_gap){
                        u64 gap=arena_combat_frames-practice_combo_ended_at;
                        /* Reserve zero for an attempt that has not been blocked. */
                        practice_combo_gap=gap>COMBO_HUD_GAP_MAX?COMBO_HUD_GAP_MAX+2:(unsigned)gap+1;
                        combo_dummy_gap_reversed=mixed?combo_dummy_mixed_reversal():dummy_reversal;
                        if(combo_dummy_gap_reversed){
                            arena_reversal_step(g,1,defender,attacker,frame);
                            arena_play_motion(g,defender,combo_dummy_reversal_motion());
                        }else if(timed)
                            combo_dummy_guard_until=arena_combat_frames+1;
                        else
                            combo_dummy_guard_until=arena_combat_frames+arena_guard_window(1);
                        if(test_log) fprintf(stderr,"combo dummy gap %s hp=%d frame=%llu gap=%llu\n",
                                             combo_dummy_gap_reversed?"reversed":"blocked",arena_hp[1],
                                             (unsigned long long)frame,(unsigned long long)gap);
                    }
                    return 0;
                }
                practice_hits[0]=practice_damage[0]=0;
                practice_combo_gap=0;
                combo_dummy_guard_until=0;
                combo_dummy_gap_reversed=0;
                combo_dummy_juggle=0;
                combo_dummy_hit_gaps=0;
                combo_style[0].count=0;
            }else{
                u64 gap=arena_combat_frames-practice_combo_last_hit;
                unsigned sample=gap<COMBO_HUD_FRAME_MAX?(unsigned)gap:COMBO_HUD_FRAME_MAX;
                /* Zero marks an empty slot. Simultaneous contacts can legitimately have a zero-frame gap. */
                combo_dummy_hit_gaps=(combo_dummy_hit_gaps<<8)|(sample+1);
            }
            practice_combo_active=1;
            practice_combo_last_hit=arena_combat_frames;
            combo_style_hit(g,0,attacker,attack,frame);
        }
        ++practice_hits[1-target];practice_damage[1-target]+=damage;
    }
    if(damage>0 && arena_hp[target]>0){
        if(duel || (!target && challenge_stage)){
            arena_dash[target].until=0;
            arena_evade_path[target].rolling=0;
        }
        if(duel){
            combo_style[target].count=0;
            combo_style_hit(g,1-target,attacker,attack,frame);
        }
    }
    if(damage>=2 && shadow_status(&arena_shadow[1-target],arena_combat_frames)==SHADOW_READY && arena_hp[target]>0){
        float dx=roster_float(g,attacker+0x670)-roster_float(g,defender+0x670);
        float dz=roster_float(g,attacker+0x678)-roster_float(g,defender+0x678);
        float dy=roster_float(g,attacker+0x674)-roster_float(g,defender+0x674);
        int bonus=shadow_bonus(&arena_shadow[1-target],arena_combat_frames,damage,dx*dx+dz*dz<=230.f*230.f && fabsf(dy)<=110);
        if(bonus && test_log) fprintf(stderr,"arena Shadow Counter landed side=%d base=%d bonus=%d frame=%llu\n",
                                     1-target,damage,bonus,(unsigned long long)frame);
        damage+=bonus;
    }
    int before=arena_hp[target];
    if(target || !arena_infinite_hp()){
        int critical=mp.critical && !challenge_stage;
        int once_more=critical && arena_once_more_active(g,target,defender,frame);
        int keep_at_one=critical && (before>1 || once_more);
        int remaining=mp_hp_after_hit(before,damage,keep_at_one);
        if(arena_combo_dummy() && target && !remaining) remaining=1;
        arena_set_health(target,remaining,frame);
        if(keep_at_one) arena_once_more_frame[target]=frame;
    }
    if(damage>0 && before>0){
        RFighter *source=&roster[1-target];
        if((source->shared_riku || roster_picks[1-target]==MP_HOODED_RIKU) && source->bank>=0 && source->bank<2){
            source->light_hit_at=frame;
            if(source->bank==1 && source->linked && arena_hp[target]>0 && !duel_airborne(g,defender)){
                arena_guard[target].until=0;
                arena_stagger_until[target]=frame+ARENA_HOODED_LINK_STAGGER;
            }
        }
        shadow_hurt(&arena_shadow[target]);
        if(before==arena_hp[target]) arena_hurt_until[target]=frame+ARENA_FACE_HURT_FRAMES;
        if(scripted_duelist && roster[target].actor==defender){
            RFighter *fighter=&roster[target];
            /* Disarm contacts immediately, before the next fighter update retires the attack. */
            fighter->hit=fighter->recovering=1;
            fighter->combo=0;
            fighter->serial++;
        }
    }
    if(damage>0 && !arena_counter[target].cue.damage) arena_counter[target].until=0;
    ArenaCounter *counter=&arena_counter[1-target];
    if(before>arena_hp[target] && frame<counter->until && !counter->cue.damage){
        counter->cue.damage=before-arena_hp[target];
        counter->cue.frames=frame-counter->opened_at;
        counter->until=frame+ARENA_COUNTER_NOTICE;
        if(test_log && arena_pvp_spar() && target) fprintf(stderr,"arena spar counter %s damage=%u frame=%llu delay=%u\n",
            counter->cue.kind==ARENA_COUNTER_REVERSAL?"reversal":"guard",counter->cue.damage,
            (unsigned long long)frame,counter->cue.frames);
        if(test_log && !practice) fprintf(stderr,"arena counter side=%d kind=%u damage=%u frame=%llu delay=%u\n",
            1-target,counter->cue.kind,counter->cue.damage,(unsigned long long)frame,counter->cue.frames);
        if(test_log && arena_cpu_duel() && (arena_watch || !target))
            fprintf(stderr,"arena CPU counter landed side=%d kind=%u damage=%u frame=%llu delay=%u\n",
                1-target,counter->cue.kind,counter->cue.damage,(unsigned long long)frame,counter->cue.frames);
    }
    if(test_log) fprintf(stderr,"arena damage target=%d amount=%d remaining=%d\n",target,damage,arena_hp[target]);
    int hp_now=(int)rd32(g,victim);
    if(arena_combo_dummy() && target && hp_now<=1){
        hp_now=arena_max_hp(1);
        wr32(g,victim,hp_now);
    }
    if(target && arena_partner() && !arena_hp[target]) return hp_now;
    return damage<hp_now?damage:hp_now>1?hp_now-1:0;
}

void kh_arena_test_combat(KCtx *g,u64 host,u64 member,u64 delta){
    typeof(mp) saved=mp;
    int saved_guest_pick=mp_pick;
    mp=(typeof(mp)){.fighter=MP_RIKU_DARK,.arena=MP_ARENAS-1,.rounds=2,.hp=MP_HP_200,.time=2,.critical=1};
    mp_invite((const unsigned char[8]){0});
    typeof(mp) high_hp_guest={0};
    strcpy(high_hp_guest.code,mp.code);
    if(!mp_decode(&high_hp_guest) || high_hp_guest.fighter!=mp.fighter || high_hp_guest.arena!=mp.arena ||
       high_hp_guest.rounds!=mp.rounds || high_hp_guest.time!=mp.time || !high_hp_guest.critical ||
       mp_max_hp(&high_hp_guest)!=100)
        kh_fatal(g,"Arena 200 HP invite lost the host's rules");
    mp=(typeof(mp)){.fighter=MP_NETWORK_PLAYABLE,.arena=3,.hp=2};
    mp_invite((const unsigned char[8]){0});
    mp.screen=MP_JOIN;
    mp.fighter=2;
    mp.arena=0;
    mp.rounds=2;
    mp.hp=1;
    mp.time=2;
    typeof(mp) local=mp;
    const char *join_error=mp_connect(g,0);
    if(!join_error || strcmp(join_error,"Invite uses an older Arena roster"))
        kh_fatal(g,"Arena join fixture must reject the old boss invite");
    if(memcmp(&mp,&local,sizeof mp) || mp_pick!=saved_guest_pick)
        kh_fatal(g,"Arena join error replaced local fighter or match rules");
    mp=(typeof(mp)){.coop=1};
    mp_invite((const unsigned char[8]){0});
    mp.screen=MP_JOIN;
    mp.coop=0;
    local=mp;
    join_error=mp_connect(g,0);
    if(!join_error || strcmp(join_error,"Co-op is paused") || memcmp(&mp,&local,sizeof mp))
        kh_fatal(g,"Arena accepted a Co-op invite or changed the local setup");
    mp=(typeof(mp)){.fighter=0,.arena=3,.rounds=2,.hp=2,.time=1,.critical=1};
    mp_invite((const unsigned char[8]){0});
    int saved_page=page,saved_row=row,saved_open=menu_open;
    const char *saved_feedback=feedback;
    int invite_font=atomic_exchange(&font_ready,1),invite_portrait;
    u32 invite_roster;
    u8 invite_panel[KH_MENU_TEXT_SIZE],invite_expected[KH_MENU_TEXT_SIZE];
    mp_session=mp_departure=1;
    char invite_line[32];
    snprintf(invite_line,sizeof invite_line,"Invite  %s",mp.code);
    encode_system_text(invite_expected,invite_line);
    if(kh_menu_text(invite_panel,&invite_portrait,&invite_roster)!=1 ||
       !strstr((const char *)invite_panel,(const char *)invite_expected))
        kh_fatal(g,"Arena host lost its invite code while waiting");
    mp_session=mp_departure=0;
    mp.screen=MP_JOIN;mp.fighter=2;mp.arena=0;mp.rounds=mp.hp=mp.time=mp.critical=0;
    local=mp;
    menu_open=1;page=MULTIPLAYER;row=1;feedback=NULL;
    kh_menu_pad(g,0,0,0,0,0,0,0);
    encode_system_text(invite_expected,"You\tAxel\nHost\tRoxas\nArena\tStation Plaza\n"
                                        "3 rounds  /  60 HP  /  60 sec\nCritical + Once More");
    if(kh_menu_text(invite_panel,&invite_portrait,&invite_roster)!=2 ||
       !strstr((const char *)invite_panel,(const char *)invite_expected) || memcmp(&local,&mp,sizeof mp))
        kh_fatal(g,"Arena join review lost the invite rules or changed the local setup");
    page=saved_page;row=saved_row;menu_open=saved_open;feedback=saved_feedback;
    atomic_store(&font_ready,invite_font);
    const struct { enum mp_page from; int opponent; const char *heading; } picker_slots[]={
        {MP_WATCH_SETUP,0,"Choose Fighter 1"},
        {MP_WATCH_SETUP,1,"Choose Fighter 2"},
        {MP_PRACTICE,0,"Choose your fighter"},
        {MP_PRACTICE,1,"Choose practice opponent"},
        {MP_SETUP,0,"Choose your fighter"},
    };
    for(unsigned i=0;i<sizeof picker_slots/sizeof *picker_slots;i++){
        mp.screen=picker_slots[i].from;
        mp_open_picker(picker_slots[i].opponent);
        if(strcmp(mp_heading(),picker_slots[i].heading))
            kh_fatal(g,"Arena picker did not identify the slot: %s",picker_slots[i].heading);
    }
    mp.screen=MP_PRACTICE;mp.level=3;
    if(mp_count()!=5 || mp_select(4)!=MP_STAY || mp.screen!=MP_OPTIONS ||
       mp.level!=MP_COMBO_DUMMY || strcmp(mp_heading(),"Combo Dummy") || mp_select(3)!=MP_CONNECT)
        kh_fatal(g,"Practice did not open the Combo Dummy configuration");
    mp.screen=MP_PRACTICE;mp.level=MP_COMBO_GUARD_TIMED;
    mp_select(4);
    if(mp.level!=MP_COMBO_GUARD_TIMED) kh_fatal(g,"Combo Dummy lost its configured response");
    mp.level=0;
    int *const riku_packs[]={&mp_riku_ready,&mp_kh2_riku_ready,&mp_hooded_riku_ready,&mp_dark_riku_ready};
    int saved_riku_packs[sizeof riku_packs/sizeof *riku_packs];
    for(unsigned i=0;i<sizeof riku_packs/sizeof *riku_packs;i++){
        saved_riku_packs[i]=*riku_packs[i];
        *riku_packs[i]=1;
    }
    mp.screen=MP_PRACTICE;mp.fighter=0;
    mp_open_picker(0);
    mp_move(-1);
    int picks[MP_CPU_PICKS],count=mp_picker_picks(picks,0),riku_entries=0;
    for(int i=0;i<count;i++) riku_entries+=mp_is_riku(picks[i]);
    char riku_label[32];
    mp_label(0,riku_label,sizeof riku_label);
    if(riku_entries!=1 || strncmp(riku_label,"Riku\t",5)) kh_fatal(g,"Arena displayed separate Riku roster entries");
    mp_select(0);
    if(mp.screen!=MP_PICKER || mp.fighter!=0 || mp_picker_picks(picks,mp.pick_variant)!=4)
        kh_fatal(g,"Arena did not open the available Riku versions");
    mp_move(-1);
    if(mp.preview!=MP_RIKU_DARK || strcmp(mp_picker_hint(),"Shadow Counter"))
        kh_fatal(g,"Arena picker mixed the trait and browse controls");
    mp_back();
    if(mp.screen!=MP_PICKER || mp.pick_variant || mp.fighter!=0)
        kh_fatal(g,"Arena did not cancel the variant selection");
    mp_select(0);
    mp_select(0);
    if(mp.screen!=MP_PRACTICE || mp.fighter!=MP_RIKU_DARK)
        kh_fatal(g,"Arena did not keep the selected Riku version");
    mp_riku_ready=mp_kh2_riku_ready=mp_hooded_riku_ready=0;
    mp_open_picker(0);
    mp_label(0,riku_label,sizeof riku_label);
    mp_select(0);
    if(strncmp(riku_label,"Dark Riku\t",10) || mp.screen!=MP_PRACTICE || mp.fighter!=MP_RIKU_DARK)
        kh_fatal(g,"Arena required a version choice for the only available Riku");
    int previous_kit=mp_riku_kit_ready;
    mp_riku_kit_ready=1;
    mp_open_picker(0);
    if(mp.screen!=MP_PICKER || *mp_picker_hint())
        kh_fatal(g,"Riku practice picker advertised a different moveset");
    mp_back();
    mp.screen=MP_VERSUS;
    mp_select(4);
    if(mp.screen!=MP_SOLO || mp_count()!=2 || mp.fighter!=MP_RIKU_DARK)
        kh_fatal(g,"Solo Riku did not open with an available appearance");
    mp_select(0);
    if(mp.screen!=MP_PICKER || strcmp(mp_heading(),"Choose Riku's appearance") ||
       mp_picker_picks(picks,mp.pick_variant)!=1)
        kh_fatal(g,"Solo Riku showed fighters outside its appearance picker");
    mp_back();
    if(mp.screen!=MP_SOLO || mp_select(1)!=MP_CONNECT)
        kh_fatal(g,"Solo Riku could not launch from its appearance screen");
    int saved_session=mp_session,saved_practice=practice;
    mp_session=practice=1;
    mp.coop=0;mp.level=MP_COMBO_DUMMY;
    if(!kh_arena_shared_riku() || !arena_roster_tech(mp.fighter,0) || arena_roster_tech(mp.fighter,1))
        kh_fatal(g,"Combo Dummy did not restrict the shared Riku kit to the player");
    mp.level=2;
    if(!kh_arena_shared_riku() || !arena_practice_lock())
        kh_fatal(g,"Riku practice lost the shared moveset or lock-on");
#if KH_IOS_PATHS
    if(arena_touch_tech_count()!=KH_TOUCH_REVERSAL)
        kh_fatal(g,"Riku practice did not expose its combat touch shortcuts");
#endif
    int saved_watch=arena_watch;
    int saved_watch_pack=mp_riku_companion_kit_ready;
    mp_riku_companion_kit_ready=1;
    mp.cpu=MP_HOODED_RIKU;
    if(!arena_riku_uses_shared(mp.cpu,1) || arena_native_boss_cpu())
        kh_fatal(g,"Practice routed shared Riku through the native boss controller");
    int saved_challenge=challenge_stage;
    challenge_stage=1;
    if(arena_riku_uses_shared(mp.cpu,1))
        kh_fatal(g,"The shared companion kit replaced a gauntlet opponent");
    challenge_stage=saved_challenge;
    arena_watch=1;
    mp_riku_companion_kit_ready=0;
    if(kh_arena_shared_riku()) kh_fatal(g,"CPU Watch used the shared Riku kit without companion data");
    mp_riku_companion_kit_ready=1;
    if(!arena_riku_uses_shared(mp.fighter,0) || !arena_riku_uses_shared(mp.fighter,1))
        kh_fatal(g,"CPU Watch did not use the shared kit in both fighter slots");
    int saved_network_kit=network_shared_riku;
    practice=0;
    network_shared_riku=0;
    if(arena_riku_uses_shared(mp.fighter,0) || arena_riku_uses_shared(mp.cpu,1))
        kh_fatal(g,"Network Arena used the shared kit before the guest agreed");
    network_shared_riku=1;
    if(!arena_riku_uses_shared(mp.fighter,0) || !arena_riku_uses_shared(mp.cpu,1))
        kh_fatal(g,"Network Arena did not use the agreed kit in both fighter slots");
    network_shared_riku=saved_network_kit;
    mp_riku_companion_kit_ready=saved_watch_pack;
    arena_watch=saved_watch;
    mp_session=saved_session;practice=saved_practice;
    mp_riku_kit_ready=previous_kit;
    for(unsigned i=0;i<sizeof riku_packs/sizeof *riku_packs;i++) *riku_packs[i]=saved_riku_packs[i];
    mp=saved;
    kh_rmc_arena_faces_selftest();
    for(int side=0;side<2;side++){
        arena_set_health(0,40,10);
        arena_set_health(1,40,10);
        arena_set_health(side,30,11);
        if(arena_portrait_expression(!side,40,11)!=ARENA_FACE_NEUTRAL ||
           arena_portrait_expression(side,40,11)!=ARENA_FACE_HURT ||
           arena_portrait_expression(side,40,26)!=ARENA_FACE_HURT ||
           arena_portrait_expression(side,40,27)!=ARENA_FACE_NEUTRAL)
            kh_fatal(g,"hit portrait fixture side %d",side);
        arena_set_health(side,10,28);
        if(arena_portrait_expression(side,40,28)!=ARENA_FACE_HURT ||
           arena_portrait_expression(side,40,44)!=ARENA_FACE_CRITICAL)
            kh_fatal(g,"critical portrait fixture side %d",side);
        arena_set_health(side,5,45);
        arena_set_health(side,40,46);
        if(arena_portrait_expression(side,40,46)!=ARENA_FACE_NEUTRAL)
            kh_fatal(g,"refilled portrait fixture side %d",side);
        arena_set_health(side,10,47);
        if(arena_portrait_expression(side,40,75)!=ARENA_FACE_CRITICAL)
            kh_fatal(g,"late portrait draw must not restart an expired hit, side %d",side);
    }
    memset(arena_hurt_until,0,sizeof arena_hurt_until);
    const u64 actors[]={host,member};
    mp_session=1;
    arena_deadline=UINT64_MAX;
    net_host=host;net_member=member;
    int previous_peer=mp_peer;
    mp_peer=MP_KAIRI;
    const unsigned lingering_poses[]={203,GUEST_BLIZZARD_MOTION};
    for(unsigned i=0;i<sizeof lingering_poses/sizeof *lingering_poses;i++){
        unsigned pose=lingering_poses[i];
        wr32(g,member+0x184,pose);
        wr64(g,member+0x4b0,member);
        if(!duel_attack_recovering(g,member,pose) || kh_arena_guest_steering(g,member))
            kh_fatal(g,"active guest action must keep controls locked, pose %u",pose);
        wr64(g,member+0x4b0,0);
        if(duel_attack_recovering(g,member,pose) || !kh_arena_guest_steering(g,member))
            kh_fatal(g,"finished guest action kept controls locked, pose %u",pose);
    }
    wr32(g,member+0x184,10);
    if(!duel_attack_recovering(g,member,10) || kh_arena_guest_steering(g,member))
        kh_fatal(g,"native guest hit reaction lost its recovery lock");
    wr32(g,member+0x184,0);
    mp_peer=previous_peer;
    u64 previous_lock_pool=rd64(g,ARENA_LOCK_HUD_POOL);
    wr64(g,ARENA_LOCK_HUD_POOL,0);
    atomic_store(&arena_lock_toggle,1);
    arena_pvp_lock_frame(g,1,host,member);
    arena_pvp_lock_frame(g,1,0,member);
    if(!arena_player_lock || arena_lock_record)
        kh_fatal(g,"Arena lost lock-on choice while the reticle or fighter was unavailable");
    atomic_store(&arena_lock_toggle,1);
    arena_pvp_lock_frame(g,1,0,member);
    if(arena_player_lock) kh_fatal(g,"Arena must honor unlock while the fighter is unavailable");
    atomic_store(&arena_lock_toggle,1);
    arena_pvp_lock_frame(g,1,host,member);
    arena_pvp_lock_frame(g,0,host,member);
    if(arena_player_lock || arena_lock_record) kh_fatal(g,"Arena kept lock-on past the round");
    for(int guest=0;guest<=1;guest++){
        mp_guest=arena_guest_hp_ready=guest;
        for(int loading=0;loading<=1;loading++){
            mp_departure=loading;
            kh_arena_field_pad(0x200,1);
            mp_departure=0;
            kh_arena_field_pad(0x200,0);
            if(atomic_load(&arena_lock_toggle)) kh_fatal(g,"Arena toggled held R1 after controls opened, seat %d",guest);
            kh_arena_field_pad(0,0);
        }
        kh_arena_field_pad(0x200,0);
        kh_arena_field_pad(0x200,0);
        if(atomic_exchange(&arena_lock_toggle,0)!=1) kh_fatal(g,"Arena missed a fresh R1 press, seat %d",guest);
        kh_arena_field_pad(0,0);
    }
    mp_guest=arena_guest_hp_ready=0;
    wr64(g,ARENA_LOCK_HUD_POOL,previous_lock_pool);
#if KH_IOS_PATHS
    typeof(mp) saved_mp=mp;
    practice=1;
    mp.level=MP_COMBO_DUMMY;
    mp.fighter=mp.cpu=0;
    touch_face_labels_frame(g);
    if(touch_settings.face_labels!=KH_TOUCH_FIELD_FACES) kh_fatal(g,"touch Arena combat face labels");
    arena_leave_prompt=1;
    touch_face_labels_frame(g);
    if(touch_settings.face_labels!=KH_TOUCH_MENU_FACES) kh_fatal(g,"touch Arena leave prompt face labels");
    arena_leave_prompt=0;
    mp_result=3;
    challenge_stage=1;
    touch_face_labels_frame(g);
    if(touch_settings.face_labels!=KH_TOUCH_MENU_FACES) kh_fatal(g,"touch Gauntlet loss face labels");
    challenge_stage=0;
    mp_result=ARENA_JOIN_TIMEOUT;
    mp_departure=1;
    touch_face_labels_frame(g);
    if(touch_settings.face_labels!=KH_TOUCH_MENU_FACES) kh_fatal(g,"touch Arena retry face labels");
    mp_result=mp_departure=0;
    touch_face_labels_frame(g);
    if(touch_settings.face_labels!=KH_TOUCH_FIELD_FACES) kh_fatal(g,"touch Arena did not restore combat face labels");
    kh_touch_practice_reset(1);
    arena_touch_controls_frame(g);
    if(touch_settings.practice_resets!=2 || !touch_settings.arena_hud || practice_reset!=PRACTICE_AIR_RESET)
        kh_fatal(g,"touch combo air reset fixture");
    KHTouchSettings layout=touch_settings;
    layout.dpad=layout.shortcuts=1;
    layout.pvp_shortcuts=KH_TOUCH_REVERSAL;
    layout.title_list=0;
    const double safe_sizes[][2]={{756,369},{390,751},{393,498}};
    const double hud_edges[]={260,650,408};
    for(unsigned view=0;view<sizeof safe_sizes/sizeof *safe_sizes;view++) for(layout.size=0;layout.size<=2;layout.size++){
        double w=safe_sizes[view][0],h=safe_sizes[view][1],x,y,d;
        for(int button=0;button<KH_TOUCH_COUNT;button++){
            if(!kh_touch_button_visible(button,layout)) continue;
            kh_touch_button_frame(button,layout,w,h,&x,&y,&d);
            if(x<d/2 || x+d/2>w || y<d/2 || y+d/2>h ||
               (button<KH_RESET && y+d/2>hud_edges[view]) || kh_touch_button_at(layout,w,h,x,y)!=button)
                kh_fatal(g,"Arena touch button overlaps the HUD or leaves its hit target: view=%u button=%d",view,button);
            if(!view && x+d/2>604 && y-d/2<90 && button>=KH_RMC && button<KH_RESET)
                kh_fatal(g,"Arena touch button overlaps the landscape radar: button=%d",button);
        }
        for(int side=0;side<2;side++){
            kh_touch_stick_home(side,layout,w,h,&x,&y);
            if(y+.85*d>hud_edges[view]) kh_fatal(g,"Arena touch stick overlaps the HUD: view=%u side=%d",view,side);
        }
    }
    if(kh_touch_pvp_action(KH_SLOT_B,touch_settings)!=KH_TOUCH_DASH || kh_touch_pvp_action(KH_SLOT_X,touch_settings))
        kh_fatal(g,"touch combo dash shortcut fixture");
    u16 combo_buttons=0;
    u8 combo_lt=0,combo_rt=0;
    kh_touch_pvp_press(KH_TOUCH_DASH);
    kh_touch_pvp_pad(g,5,&combo_buttons,&combo_lt,&combo_rt);
    if(kh_arena_native_pad(g,combo_buttons,&combo_lt,combo_rt) || !atomic_load(&arena_dash_pressed))
        kh_fatal(g,"touch combo dash input fixture");
    roster_local=1;
    mp.fighter=MP_HOODED_RIKU;
    arena_touch_controls_frame(g);
    if(touch_settings.pvp_shortcuts!=KH_TOUCH_DASH)
        kh_fatal(g,"touch Hooded Riku combo dash shortcut fixture");
    combo_buttons=combo_lt=combo_rt=0;
    kh_touch_pvp_press(KH_TOUCH_DASH);
    kh_touch_pvp_pad(g,8,&combo_buttons,&combo_lt,&combo_rt);
    if(!kh_roster_pad(g,combo_buttons,&combo_lt,&combo_rt,0,0) || atomic_load(&roster_pad)!='H' || combo_lt)
        kh_fatal(g,"touch Hooded Riku combo dash input fixture");
    atomic_store(&roster_pad,'.');
    {
        int saved_kit=mp_riku_kit_ready;
        mp_riku_kit_ready=1;
        mp.fighter=MP_RIKU;
        arena_touch_controls_frame(g);
        if(touch_settings.pvp_shortcuts!=KH_TOUCH_REVERSAL)
            kh_fatal(g,"touch shared Riku combo dummy omitted defensive shortcuts");
        for(int action=KH_TOUCH_GUARD;action<=KH_TOUCH_REVERSAL;action++){
            combo_buttons=combo_lt=combo_rt=0;
            kh_touch_pvp_press(action);
            kh_touch_pvp_pad(g,10+2*(action-KH_TOUCH_GUARD),&combo_buttons,&combo_lt,&combo_rt);
            if(!kh_roster_pad(g,combo_buttons,&combo_lt,&combo_rt,0,0) ||
               atomic_load(&roster_pad)!=(action==KH_TOUCH_GUARD?'G':'V'))
                kh_fatal(g,"touch shared Riku combo dummy lost defensive action %d",action);
        }
        atomic_store(&roster_pad,'.');
        mp.fighter=MP_HOODED_RIKU;
        mp_riku_kit_ready=saved_kit;
    }
    practice_reset=0;
    kh_touch_practice_reset(1);
    arena_touch_controls_frame(g);
    if(touch_settings.practice_resets!=2 || practice_reset!=PRACTICE_AIR_RESET)
        kh_fatal(g,"touch Hooded Riku player air reset fixture");
    roster_local=0;
    mp.fighter=0;
    mp.cpu=MP_HOODED_RIKU;
    practice_reset=0;
    kh_touch_practice_reset(1);
    arena_touch_controls_frame(g);
    if(touch_settings.practice_resets!=2 || practice_reset!=PRACTICE_AIR_RESET)
        kh_fatal(g,"touch Hooded Riku dummy air reset fixture");
    mp.cpu=0;
    practice_reset=0;
    arena_touch_controls_frame(g);
    if(practice_reset) kh_fatal(g,"touch practice tap repeated");
    kh_touch_practice_mark();
    arena_touch_controls_frame(g);
    if(practice_reset!=PRACTICE_MARK_RESET) kh_fatal(g,"touch save reset point fixture");
    practice_reset=0;
    kh_touch_practice_cycle();
    arena_touch_controls_frame(g);
    if(practice_reset!=PRACTICE_CYCLE_RESPONSE) kh_fatal(g,"touch dummy response fixture");
    practice_reset=0;
    kh_touch_practice_swap();
    arena_touch_controls_frame(g);
    if(practice_reset!=PRACTICE_SWAP) kh_fatal(g,"touch dummy position swap fixture");
    practice_reset=0;
    mp.level=MP_PVP_SPAR;
    kh_touch_practice_reset(1);
    arena_touch_controls_frame(g);
    if(touch_settings.practice_resets!=1 || !touch_settings.pvp_shortcuts || practice_reset)
        kh_fatal(g,"touch sparring air reset fixture");
    kh_touch_practice_reset(0);
    arena_touch_controls_frame(g);
    if(practice_reset!=PRACTICE_GROUND_RESET) kh_fatal(g,"touch ground reset fixture");
    practice_reset=0;
    kh_touch_practice_mark();
    arena_touch_controls_frame(g);
    if(practice_reset!=PRACTICE_MARK_RESET) kh_fatal(g,"touch sparring reset point fixture");
    practice_reset=0;
    u8 saved_menu=rd8(g,GS_BASE+0x9006b0);
    wr8(g,GS_BASE+0x9006b0,1);
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,0x80,0,0,0,0,0,0);
    kh_menu_pad(g,0,0,0,0,0,0,0);
    if(practice_reset) kh_fatal(g,"controller practice reset queued while the game menu was open");
    kh_touch_practice_reset(0);
    arena_touch_controls_frame(g);
    wr8(g,GS_BASE+0x9006b0,saved_menu);
    if(touch_settings.practice_resets || touch_settings.pvp_shortcuts || !touch_settings.arena_hud || practice_reset)
        kh_fatal(g,"touch practice resets while paused");
    practice=0;
    mp=saved_mp;
    kh_touch_practice_reset(0);
    arena_touch_controls_frame(g);
    if(touch_settings.practice_resets || practice_reset || atomic_load(&touch_practice_request))
        kh_fatal(g,"touch practice reset reached a versus match");
    kh_touch_practice_mark();
    arena_touch_controls_frame(g);
    if(practice_reset) kh_fatal(g,"touch save reset point reached a versus match");
    kh_touch_practice_cycle();
    arena_touch_controls_frame(g);
    if(practice_reset) kh_fatal(g,"touch dummy response reached a versus match");
    kh_touch_practice_swap();
    arena_touch_controls_frame(g);
    if(practice_reset) kh_fatal(g,"touch dummy position swap reached a versus match");
    fprintf(stderr,"touch practice reset fixture passed ground, air, swap, pause, and versus isolation\n");
    int saved_peer=mp_peer,saved_pick=mp_pick;
    mp.fighter=mp_peer=mp_pick=0;
    arena_touch_controls_frame(g);
    if(!touch_settings.pvp_shortcuts || touch_settings.practice_resets)
        kh_fatal(g,"touch versus shortcuts fixture");
    extern void kh_route_state_test_set_field_cmds(u64);
    kh_route_state_test_set_field_cmds(0);
    arena_touch_controls_frame(g);
    if(touch_settings.pvp_shortcuts!=KH_TOUCH_REVERSAL)
        kh_fatal(g,"touch combat buttons disappeared during a field frame without commands");
    ArenaHpBar idle_bar;
    if(!kh_arena_player_hp(g,&idle_bar))
        kh_fatal(g,"Arena HP disappeared during a field frame without commands");
    u16 idle_buttons=0;
    u8 idle_lt=0,idle_rt=0;
    kh_touch_pvp_press(KH_TOUCH_REVERSAL);
    arena_touch_controls_frame(g);
    kh_touch_pvp_pad(g,17,&idle_buttons,&idle_lt,&idle_rt);
    if(idle_buttons || idle_lt || idle_rt)
        kh_fatal(g,"touch Reversal accepted while field commands were unavailable");
    kh_route_state_test_set_field_cmds(1);
    kh_touch_pvp_pad(g,18,&idle_buttons,&idle_lt,&idle_rt);
    if(idle_buttons!=0x4000 || idle_lt || idle_rt!=255)
        kh_fatal(g,"touch Reversal lost on one idle field frame");
    for(int i=KH_TOUCH_DASH;i<=KH_TOUCH_REVERSAL;i++){
        u64 frame=20+3*i;
        u16 buttons=0x6001;
        u8 left=255,right=255;
        kh_touch_pvp_press(i);
        kh_touch_pvp_pad(g,frame,&buttons,&left,&right);
        if(!(buttons&1) || kh_arena_native_pad(g,buttons,&left,right)!=1 ||
           atomic_load(&arena_dash_pressed)!=(i==KH_TOUCH_DASH) ||
           atomic_load(&arena_guard_pressed)!=(i==KH_TOUCH_GUARD) ||
           atomic_load(&arena_reversal_pressed)!=(i==KH_TOUCH_REVERSAL))
            kh_fatal(g,"touch host combat chord fixture %d",i);
        mp_guest=1;
        arena_guest_hp_ready=1;
        atomic_store(&guest_controls,1);
        buttons=0;left=right=0;
        kh_touch_pvp_pad(g,frame+1,&buttons,&left,&right);
        kh_coop_guest_pad(g,buttons,&left,right,0,0);
        if(atomic_exchange(&guest_action_pending,0)!="HGV"[i-KH_TOUCH_DASH])
            kh_fatal(g,"touch guest combat chord fixture %d",i);
        buttons=0;left=right=0;
        kh_touch_pvp_pad(g,frame+2,&buttons,&left,&right);
        if(buttons || left || right) kh_fatal(g,"touch combat pulse lingered");
        kh_coop_guest_pad(g,0,&left,0,0,0);
        mp_guest=0;
        arena_guest_hp_ready=0;
        atomic_store(&guest_controls,0);
    }
    kh_arena_native_pad(g,0,&(u8){0},0);
    mp_guest=arena_guest_hp_ready=1;
    arena_touch_controls_frame(g);
    u16 missed_buttons=0;
    u8 missed_lt=0,missed_rt=0;
    kh_touch_pvp_press(KH_TOUCH_REVERSAL);
    kh_touch_pvp_pad(g,40,&missed_buttons,&missed_lt,&missed_rt);
    if(!touch_settings.pvp_shortcuts || missed_buttons || missed_lt || missed_rt)
        kh_fatal(g,"touch shortcuts changed layout or forwarded input during a snapshot gap");
    atomic_store(&guest_controls,1);
    kh_touch_pvp_pad(g,41,&missed_buttons,&missed_lt,&missed_rt);
    if(missed_buttons!=0x4000 || missed_lt || missed_rt!=255)
        kh_fatal(g,"touch Reversal lost on one guest snapshot gap");
    missed_buttons=missed_lt=missed_rt=0;
    atomic_store(&guest_controls,0);
    kh_touch_pvp_press(KH_TOUCH_REVERSAL);
    kh_touch_pvp_pad(g,44,&missed_buttons,&missed_lt,&missed_rt);
    atomic_store(&guest_controls,1);
    kh_touch_pvp_pad(g,50,&missed_buttons,&missed_lt,&missed_rt);
    if(missed_buttons || missed_lt || missed_rt)
        kh_fatal(g,"touch Reversal leaked out of an extended guest snapshot gap");
    atomic_store(&guest_controls,0);
    mp_guest=arena_guest_hp_ready=0;
    mp=saved_mp;mp_peer=saved_peer;mp_pick=saved_pick;
    arena_touch_controls_frame(g);
    fprintf(stderr,"touch combat shortcut fixture passed both seats, tap release, and snapshot gaps\n");
#endif
    u8 lt=0;
    if(kh_arena_native_pad(g,0x4100,&lt,0) || !atomic_load(&arena_guard_pressed) ||
       kh_arena_native_pad(g,0x100,&lt,0)!=0x100 || atomic_load(&arena_guard_pressed))
        kh_fatal(g,"arena guard chord fixture");
    lt=255;
    if(kh_arena_native_pad(g,0x2000,&lt,0) || lt || !atomic_load(&arena_dash_pressed) ||
       kh_arena_native_pad(g,0x2000,&lt,0)!=0x1000 || atomic_load(&arena_dash_pressed))
        kh_fatal(g,"arena light dash chord fixture");
    /* A camera lock should also aim a native swing at the Arena opponent. */
    roster_set(g,member+0x670,80);
    arena_lock_record=1;
    arena_lock_target=member;
    kh_arena_native_pad(g,0x2000,&lt,0);
    if(fabsf(roster_float(g,host+0x68c)-atan2f(80,0))>0.001f)
        kh_fatal(g,"arena locked attack did not face the opponent");
    arena_lock_record=arena_lock_target=0;
    roster_set(g,member+0x670,0);
    roster_set(g,host+0x68c,0);
    kh_arena_native_pad(g,0,&lt,0);
    extern int kh_input_host_test(int);
    extern u32 kh_input_state(KCtx *,u32,u64,u64);
    int previous_host_input=kh_input_host_test(1);
    const struct { u16 buttons; u8 lt,rt; char move; } chords[]={
        {0x2000,255,0,'H'},{0x4000,0,255,'V'},{0x4100,0,0,'G'},
    };
    for(int guest=0;guest<=1;guest++){
        mp_guest=arena_guest_hp_ready=guest;
        atomic_store(&guest_controls,guest);
        for(unsigned i=0;i<sizeof chords/sizeof *chords;i++){
            if(chords[i].move=='V') kh_input_host_pad_set(0x4000,0,0,0,0,0,0);
            if(chords[i].move=='G'){
                kh_input_host_pad_set(0x100,0,0,0,0,0,0);
                kh_input_state(g,0,delta,kh_game_frames());
            }
            kh_input_host_pad_set(chords[i].buttons,chords[i].lt,chords[i].rt,0,0,0,0);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            if(kh_input_state(g,0,delta,kh_game_frames())) kh_fatal(g,"short Arena chord poll");
            int action=guest?atomic_exchange(&guest_action_pending,0):atomic_load(&arena_dash_pressed)?'H':
                atomic_load(&arena_reversal_pressed)?'V':atomic_load(&arena_guard_pressed)?'G':0;
            if(action!=chords[i].move) kh_fatal(g,"short Arena chord %c lost on seat %d",chords[i].move,guest);
            kh_input_state(g,0,delta,kh_game_frames());
            if(guest?atomic_load(&guest_action_pending):atomic_load(&arena_dash_pressed) ||
               atomic_load(&arena_reversal_pressed) || atomic_load(&arena_guard_pressed))
                kh_fatal(g,"short Arena chord repeated on seat %d",guest);
        }
        const struct { u16 buttons; u8 rt; char move; } followups[]={
            {0x1000,0,'J'},{0x4100,0,'G'},{0x4000,255,'V'},
        };
        for(unsigned i=0;i<sizeof followups/sizeof *followups;i++){
            kh_input_host_pad_set(followups[i].buttons,0,followups[i].rt,0,0,0,0);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_host_pad_set(0x2000,0,0,0,0,0,0);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            int first=guest?atomic_exchange(&guest_action_pending,0):rd16(g,delta+4)==0x2000?'J':
                atomic_load(&arena_guard_pressed)?'G':atomic_load(&arena_reversal_pressed)?'V':0;
            if(first!=followups[i].move || atomic_load(&guest_attack_pending))
                kh_fatal(g,"Arena lost a short %c before Attack on seat %d",followups[i].move,guest);
            kh_input_state(g,0,delta,kh_game_frames());
            if(guest?atomic_exchange(&guest_attack_pending,0)!=GUEST_ATTACK_TAP:rd16(g,delta+4)!=0x1000)
                kh_fatal(g,"Arena lost a short Attack after %c on seat %d",followups[i].move,guest);
            kh_input_state(g,0,delta,kh_game_frames());
        }
        for(int countdown=0;countdown<=1;countdown++){
            const char *phase=countdown?"countdown":"reconnect";
            if(countdown) arena_intro_frames=1;
            else atomic_store(&arena_reconnecting,ARENA_LINK_WAITING);
            /* The block must see the live held faces even when a tap is already queued. */
            kh_input_host_pad_set(0x2000,0,0,0,0,0,0);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_host_pad_set(0x5000,0,255,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            arena_intro_frames=0;
            atomic_store(&arena_reconnecting,ARENA_LINK_READY);
            kh_input_state(g,0,delta,kh_game_frames());
            if(rd16(g,delta+4) || atomic_load(&guest_action_pending) || atomic_load(&arena_reversal_pressed))
                kh_fatal(g,"Arena %s fired a held Jump or Reversal on seat %d",phase,guest);
            kh_input_host_pad_set(0x4000,0,255,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            kh_input_host_pad_set(0x5000,0,255,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            int jump=guest?atomic_exchange(&guest_action_pending,0)=='J':rd16(g,delta+4)==0x2000;
            if(!jump || atomic_load(&arena_reversal_pressed))
                kh_fatal(g,"Arena %s must release Jump separately from Reversal on seat %d",phase,guest);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            kh_input_host_pad_set(0x4000,0,255,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            if(guest?atomic_exchange(&guest_action_pending,0)!='V':!atomic_load(&arena_reversal_pressed))
                kh_fatal(g,"Arena %s lost a fresh Reversal on seat %d",phase,guest);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
        }
    }
    int previous_fighter=mp.fighter,previous_pick=mp_pick;
    int saved_kit=mp_riku_kit_ready,saved_peer_kit=network_shared_riku;
    const int riku_looks[]={MP_HOODED_RIKU,MP_RIKU,MP_RIKU_KH2,MP_HOODED_RIKU,MP_RIKU_DARK};
    roster_local=1;
    for(unsigned scenario=0;scenario<2*(sizeof riku_looks/sizeof *riku_looks);scenario++){
        unsigned look=scenario/2;
        int guest=scenario%2;
        mp_riku_kit_ready=network_shared_riku=look!=0;
        mp.fighter=mp_pick=riku_looks[look];
        mp_guest=arena_guest_hp_ready=guest;
        atomic_store(&guest_controls,guest);
        for(int phase=0;phase<3;phase++){
            arena_intro_frames=phase==0;
            arena_set_reconnecting(phase==1?ARENA_LINK_WAITING:ARENA_LINK_READY);
            mp_result=phase==2?2:0;
            kh_input_host_pad_set(0x8100,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            arena_intro_frames=mp_result=0;
            arena_set_reconnecting(ARENA_LINK_READY);
            kh_input_state(g,0,delta,kh_game_frames());
            if(atomic_load(&roster_pad)!='.' || atomic_load(&guest_action_pending))
                kh_fatal(g,"Riku appearance %d replayed held L1 or Triangle, phase %d seat %d",mp.fighter,phase,guest);
            kh_input_host_pad_set(0x8000,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            if(atomic_load(&roster_pad)!='.') kh_fatal(g,"Releasing L1 fired Riku's held Triangle");
            kh_input_host_pad_set(0x8100,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            if(atomic_load(&roster_pad)!='G' || (guest && atomic_exchange(&guest_action_pending,0)!='G'))
                kh_fatal(g,"Riku appearance %d lost fresh L1 Guard, phase %d seat %d",mp.fighter,phase,guest);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            kh_input_host_pad_set(0x8000,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
            if(atomic_load(&roster_pad)!='T') kh_fatal(g,"Riku appearance %d lost fresh Triangle, phase %d seat %d",mp.fighter,phase,guest);
            kh_input_host_pad_set(0,0,0,0,0,0,0);
            kh_input_state(g,0,delta,kh_game_frames());
        }
    }
    roster_local=0;
    mp_riku_kit_ready=saved_kit;network_shared_riku=saved_peer_kit;
    mp.fighter=previous_fighter;mp_pick=previous_pick;
    mp_guest=arena_guest_hp_ready=0;
    atomic_store(&guest_controls,0);
    kh_input_host_pad_set(0x2000,0,0,0,0,0,0);
    kh_input_host_pad_set(0,255,0,0,0,0,0);
    if(kh_input_state(g,0,delta,kh_game_frames()) || atomic_load(&arena_dash_pressed) || rd16(g,delta+4)!=0x1000)
        kh_fatal(g,"Arena combined Attack with an unrelated trigger press");
    kh_input_host_pad_set(0x2000,255,0,0,0,0,0);
    kh_input_host_pad_set(0,0,0,0,0,0,0);
    kh_input_host_pad_sync(0,0,0,0,0,0,0);
    if(kh_input_state(g,0,delta,kh_game_frames()) || atomic_load(&arena_dash_pressed) || rd16(g,delta+4))
        kh_fatal(g,"Arena replayed a controller chord after resync");
    kh_input_host_test(previous_host_input);
    kh_arena_native_pad(g,0,&lt,0);
    fprintf(stderr,"Arena input fixture verified short Light Dash and short Attack after Jump, Guard or Reversal on both seats\n");
    const unsigned air_strikes[]={724,728,732,736};
    for(unsigned i=0;i<sizeof air_strikes/sizeof *air_strikes;i++){
        wr32(g,host+0x184,air_strikes[i]);
        kh_arena_native_pad(g,0x2000,&lt,0);
        if(atomic_load(&native_local_attack_until)<=kh_game_frames())
            kh_fatal(g,"Arena lost a short Attack during native aerial strike %u",air_strikes[i]);
        arena_clear_local_attack();
        kh_arena_native_pad(g,0,&lt,0);
    }
    wr32(g,host+0x184,0);
    fprintf(stderr,"Arena input fixture verified Attack buffering for all four native aerial strikes\n");
    atomic_store(&guest_controls,1);
    if(kh_coop_guest_pad(g,0x4100,&lt,0,0,0)!=0x7100 || atomic_exchange(&guest_action_pending,0)!='G' ||
       kh_coop_guest_pad(g,0x100,&lt,0,0,0)!=0x7000)
        kh_fatal(g,"arena guard guest chord fixture");
    lt=255;
    if(kh_coop_guest_pad(g,0x2000,&lt,0,0,0)!=0x7000 || lt || atomic_exchange(&guest_action_pending,0)!='H' ||
       kh_coop_guest_pad(g,0x2000,&lt,0,0,0)!=0x7000 || atomic_load(&guest_pad)!='F')
        kh_fatal(g,"arena light dash guest chord fixture");
    if(guest_action_code('M')!=0xc5 || guest_action_code('J')!=0xc3)
        kh_fatal(g,"arena Blizzard guest packet fixture");
    kh_coop_guest_pad(g,0,&lt,0,0,0);
    atomic_store(&guest_attack_pending,0);
    atomic_store(&guest_blizzard_supported,1);
    if(kh_coop_guest_pad(g,0x2000,&lt,255,0,0)!=0x7000 ||
       atomic_load(&guest_action_pending) || atomic_exchange(&guest_attack_pending,0)!=GUEST_BLIZZARD_TAP ||
       kh_coop_guest_pad(g,0x2000,&lt,0,0,0)!=0x7000 || atomic_load(&guest_action_pending) ||
       atomic_load(&guest_attack_pending) || atomic_load(&guest_pad)!='M')
        kh_fatal(g,"arena Blizzard guest chord fixture");
    atomic_store(&guest_blizzard_supported,0);
    kh_coop_guest_pad(g,0,&lt,0,0,0);
    atomic_store(&guest_controls,0);
    u64 previous_focus=rd64(g,ARENA_CAMERA_FOCUS);
    mp_guest=arena_guest_hp_ready=1;
    if(arena_damage(g,member,rd64(g,host+0x5c0),0,100,0) ||
       arena_damage(g,host,rd64(g,member+0x5c0),0,100,0))
        kh_fatal(g,"arena guest native damage fixture");
    wr64(g,ARENA_CAMERA_FOCUS,host);
    arena_guest_camera(g,host,member,mp_places[mp.arena]);
    if(rd64(g,ARENA_CAMERA_FOCUS)!=member) kh_fatal(g,"arena guest camera focus fixture");
    arena_guest_camera(g,0,0,0);
    if(rd64(g,ARENA_CAMERA_FOCUS)!=host) kh_fatal(g,"arena guest camera restore fixture");
    mp_guest=arena_guest_hp_ready=0;
    arena_watch=arena_watch_side=practice=1;
    arena_watch_lock_frame(g,host,member);
    if(rd64(g,ARENA_CAMERA_FOCUS)!=member) kh_fatal(g,"spectator camera must follow fighter 2");
    mp_result=3;
    arena_watch_lock_frame(g,host,member);
    if(rd64(g,ARENA_CAMERA_FOCUS)!=member || arena_lock_record || arena_player_lock)
        kh_fatal(g,"spectator result changed the selected fighter or retained the lock");
    u8 previous_title_reset=rd8(g,GS_BASE+0xabac5a);
    arena_return_to_title(g);
    if(rd64(g,ARENA_CAMERA_FOCUS)!=host || camera_focus_override)
        kh_fatal(g,"spectator camera still owned fighter 2 when leaving for title");
    wr8(g,GS_BASE+0xabac5a,previous_title_reset);
    arena_watch=arena_watch_side=practice=mp_result=arena_result_leaving=0;
    wr64(g,ARENA_CAMERA_FOCUS,previous_focus);
    u64 weapon=ga_calloc(1,48);
    for(int hooded=0;hooded<=1;hooded++){
        for(int side=0;side<2;side++){
            u64 victim=rd64(g,actors[side]+0x5c0),attacker=actors[!side];
            int pick=roster_picks[side];
            if(hooded) roster_picks[side]=MP_HOODED_RIKU;
            arena_hp[side]=40;
            wr32(g,victim,40);
            wr16(g,weapon+6,100);
            if(arena_damage(g,attacker,victim,weapon,side?18:6,20)!=6 || arena_hp[side]!=34)
                kh_fatal(g,"network weapon base damage fixture target=%d hooded=%d",side,hooded);
            wr16(g,weapon+6,200);
            if(arena_damage(g,attacker,victim,weapon,side?36:12,21)!=12 || arena_hp[side]!=22)
                kh_fatal(g,"network weapon power fixture target=%d hooded=%d",side,hooded);
            wr8(g,weapon+5,1);
            wr8(g,weapon+4,1);
            wr16(g,weapon+6,50);
            if(arena_damage(g,attacker,victim,weapon,17,22)!=3 || arena_hp[side]!=19)
                kh_fatal(g,"network spell contact power fixture target=%d hooded=%d",side,hooded);
            wr16(g,weapon+6,150);
            if(arena_damage(g,attacker,victim,weapon,52,23)!=9 || arena_hp[side]!=10)
                kh_fatal(g,"network spell finisher power fixture target=%d hooded=%d",side,hooded);
            wr8(g,weapon+4,5);
            int spell_damage=hooded?4:9;
            if(arena_damage(g,attacker,victim,weapon,9,24)!=spell_damage || arena_hp[side]!=10-spell_damage)
                kh_fatal(g,"network special spell fixture target=%d hooded=%d",side,hooded);
            wr8(g,weapon+4,6);
            int before=arena_hp[side],max_hp=arena_max_hp(!side);
            arena_set_health(!side,max_hp-7,24);
            if(arena_damage(g,attacker,victim,weapon,56,25) || arena_hp[side]!=before ||
               arena_damage(g,attacker,rd64(g,attacker+0x5c0),weapon,112,25)!=7 || arena_hp[!side]!=max_hp)
                kh_fatal(g,"Arena Cure must restore only the caster and cap HP at maximum, side %d",!side);
            wr8(g,weapon+4,0);
            wr8(g,weapon+5,0);
            arena_hp[side]=40;
            wr32(g,victim,40);
            wr16(g,weapon+6,400);
            if(arena_damage(g,attacker,victim,weapon,side?80:24,25)!=12 || arena_hp[side]!=28)
                kh_fatal(g,"Arena melee cap fixture target=%d hooded=%d",side,hooded);
            wr16(g,weapon+6,0);
            if(arena_damage(g,attacker,victim,weapon,side?18:6,26)!=6 || arena_hp[side]!=22)
                kh_fatal(g,"Arena unscaled melee fixture target=%d hooded=%d",side,hooded);
            practice=arena_watch=1;
            arena_hp[side]=40;
            wr32(g,victim,40);
            wr16(g,weapon+6,100);
            if(arena_damage(g,attacker,victim,weapon,side?18:6,25)!=6 || arena_hp[side]!=34)
                kh_fatal(g,"CPU match weapon power fixture target=%d hooded=%d",side,hooded);
            practice=arena_watch=0;
            wr32(g,victim,10);
            roster_picks[side]=pick;
        }
    }
    int previous_practice_level=mp.level;
    practice=1;
    for(int side=0;side<2;side++){
        u64 victim=rd64(g,actors[side]+0x5c0);
        mp.level=side?0:2;
        arena_hp[side]=40;
        wr32(g,victim,40);
        wr16(g,weapon+6,75);
        if(arena_damage(g,actors[!side],victim,weapon,14,26)!=5 || arena_hp[side]!=35)
            kh_fatal(g,"Practice applied campaign damage to an Arena opener, target=%d",side);
        wr16(g,weapon+6,100);
        if(arena_damage(g,actors[!side],victim,weapon,39,27)!=6 || arena_hp[side]!=29)
            kh_fatal(g,"Practice applied campaign damage to an Arena follow-up, target=%d",side);
        wr32(g,victim,10);
    }
    practice=0;
    mp.level=previous_practice_level;
    memset(practice_hits,0,sizeof practice_hits);
    memset(practice_damage,0,sizeof practice_damage);
    /* Coop selftests run before the game's object-id table is initialized. */
    u64 native_hit=ga_calloc(1,48),id_table=GS_BASE+0x2b0d720;
    u64 saved_id_slot=rd64(g,id_table);
    u32 saved_id_guard=rd32(g,id_table+512);
    wr32(g,id_table+512,0x80000000u);
    for(int side=0;side<2;side++){
        u64 defender=actors[side],attacker=actors[!side],victim=rd64(g,defender+0x5c0);
        KCtx impact=*g;
        wr64(g,id_table,defender&~(GA_WIN-1));
        u32 defender_id=0x80000000u|(u32)(defender&(GA_WIN-1));
        KH_RSP(&impact)-=0x108;
        wr64(g,KH_RSP(&impact),GS_BASE+(side?0x3cefc0:0x3ce8a7));
        KH_R64(&impact,KO_R14)=KH_RBP(&impact)=native_hit;
        wr32(g,native_hit+0x14,defender_id);
        wr32(g,native_hit+0x18,0);
        wr8(g,native_hit+0x26,1);
        arena_hp[side]=10;
        arena_start_evade(g,side,defender,1,0,70);
        if(arena_damage(&impact,attacker,victim,0,3,81) || arena_hp[side]!=10 ||
           arena_reversal_notice[side] || !(rd32(g,native_hit+0x18)&4) || rd8(g,native_hit+0x26))
            kh_fatal(g,"arena evade must suppress native hit reaction side %d",side);
        wr32(g,native_hit+0x18,0);
        wr8(g,native_hit+0x26,1);
        if(arena_damage(&impact,attacker,victim,0,3,82)!=3 || arena_hp[side]!=7 ||
           rd32(g,native_hit+0x18) || rd8(g,native_hit+0x26)!=1)
            kh_fatal(g,"arena evade protection ended side %d",side);
        arena_evade_end[side]=0;

        roster_set(g,defender+0x670,0);
        roster_set(g,attacker+0x670,100);
        arena_hp[side]=10;
        arena_guard[side].until=98;
        for(int contact=0;contact<2;contact++){
            wr32(g,native_hit+0x18,0);
            wr8(g,native_hit+0x26,1);
            if(arena_damage(&impact,attacker,victim,0,3,90) || arena_hp[side]!=10 ||
               !(rd32(g,native_hit+0x18)&4) || rd8(g,native_hit+0x26))
                kh_fatal(g,"arena guard must suppress both native impacts, side %d contact %d",side,contact);
        }
        memset(arena_guard,0,sizeof arena_guard);
        memset(arena_counter,0,sizeof arena_counter);
    }
    wr32(g,id_table+512,saved_id_guard);
    wr64(g,id_table,saved_id_slot);
    ga_free(native_hit);
    for(int side=0;side<2;side++){
        u64 victim=rd64(g,actors[side]+0x5c0),opponent=rd64(g,actors[!side]+0x5c0);
        arena_hp[side]=arena_hp[!side]=10;
        arena_reversal_at[side]=100;
        arena_evade_end[side]=124;
        if(arena_damage(g,actors[!side],victim,0,3,110) ||
           arena_damage(g,actors[!side],victim,0,3,111) || arena_hp[side]!=10 ||
           arena_damage(g,actors[side],opponent,0,3,111) || arena_hp[!side]!=10 ||
           arena_damage(g,actors[!side],victim,0,3,112)!=3 || arena_hp[side]!=7)
            kh_fatal(g,"arena reversal fixture side %d",side);
        if(arena_reversal_notice[side]!=111+ARENA_REVERSAL_NOTICE_FRAMES)
            kh_fatal(g,"arena reversal feedback side %d",side);
        arena_reversal_at[side]=arena_evade_end[side]=0;
        arena_reversal_notice[side]=0;
    }
    for(int side=0;side<2;side++){
        u64 defender=actors[side],attacker=actors[!side];
        u64 victim=rd64(g,defender+0x5c0),other=rd64(g,attacker+0x5c0);
        arena_guard[side].until=208;
        arena_hp[side]=arena_hp[!side]=10;
        roster_set(g,defender+0x670,0);
        roster_set(g,attacker+0x670,241);
        if(arena_damage(g,attacker,victim,0,3,200)!=3 || arena_hp[side]!=7)
            kh_fatal(g,"arena guard range fixture side %d",side);
        roster_set(g,attacker+0x670,240);
        if(arena_damage(g,defender,other,0,3,207) || arena_hp[!side]!=10 ||
           arena_damage(g,attacker,victim,0,3,207) || arena_hp[side]!=7 ||
           arena_guard_status(side,207)!=ARENA_GUARD_BLOCKED ||
           arena_damage(g,attacker,victim,0,3,218) || arena_hp[side]!=7 ||
           arena_damage(g,defender,other,0,3,218)!=3 || arena_hp[!side]!=7 ||
           arena_damage(g,attacker,victim,0,3,219)!=3 || arena_hp[side]!=4)
            kh_fatal(g,"arena guard block and counter fixture side %d",side);
        if(!side){
            int previous_font=atomic_exchange(&font_ready,1);
            u8 panel[KH_MENU_TEXT_SIZE],expected[KH_MENU_TEXT_SIZE];
            arena_update_hud(g,219);
            atomic_store(&arena_counter_hud,arena_counter[0].cue);
            atomic_store(&pvp_clock_hud,((ArenaClockDisplay){.active=1,.seconds=42}));
            encode_system_text(expected,"0:42");
            for(int watch=0;watch<=1;watch++){
                practice=arena_watch=watch;
                if(kh_arena_hud_text(panel)!=KH_ARENA_HUD_NOTICE || strcmp((const char *)panel,(const char *)expected))
                    kh_fatal(g,"Arena match HUD must show only the clock during a Guard counter, watch=%d",watch);
                atomic_store(&shadow_counter_hud,SHADOW_READY|(SHADOW_LANDED<<2));
                if(kh_arena_hud_text(panel)!=KH_ARENA_HUD_NOTICE || strcmp((const char *)panel,(const char *)expected))
                    kh_fatal(g,"Arena match HUD must keep Shadow Counter out of the clock text, watch=%d",watch);
                atomic_store(&shadow_counter_hud,0);
            }
            practice=arena_watch=0;
            atomic_store(&pvp_clock_hud,((ArenaClockDisplay){0}));
            atomic_store(&font_ready,previous_font);
        }
        arena_guard[side].until=308;
        if(arena_damage(g,attacker,victim,0,3,308)!=3)
            kh_fatal(g,"arena guard expiry fixture side %d",side);
        memset(arena_guard,0,sizeof arena_guard);
        memset(arena_counter,0,sizeof arena_counter);
        roster_set(g,attacker+0x670,301);
        arena_hp[side]=10;
        arena_guard[side].until=328;
        wr8(g,weapon+5,1);
        wr8(g,weapon+4,5);
        wr16(g,weapon+6,50);
        if(arena_damage(g,attacker,victim,weapon,3,320)!=3 || arena_hp[side]!=7)
            kh_fatal(g,"arena ranged special damage fixture side %d",side);
        wr8(g,weapon+4,1);
        if(arena_damage(g,attacker,victim,weapon,3,321) || arena_hp[side]!=7 ||
           arena_guard_status(side,321)!=ARENA_GUARD_BLOCKED ||
           arena_guard[!side].recoil_until || arena_counter[side].cue.kind!=ARENA_COUNTER_GUARD)
            kh_fatal(g,"arena ranged spell guard fixture side %d",side);
        if(arena_damage(g,attacker,victim,weapon,3,321) || arena_hp[side]!=7 ||
           arena_counter[side].opened_at!=321 || arena_counter[side].until!=321+ARENA_COUNTER_WINDOW)
            kh_fatal(g,"arena guard must block both spell contacts on the same frame, side %d",side);
        if(arena_damage(g,attacker,victim,weapon,3,322)!=3 || arena_hp[side]!=4)
            kh_fatal(g,"arena ranged spell guard ended before the next frame, side %d",side);
        wr8(g,weapon+4,0);
        wr8(g,weapon+5,0);
        memset(arena_guard,0,sizeof arena_guard);
        memset(arena_counter,0,sizeof arena_counter);
    }
    for(int side=0;side<2;side++){
        u64 actor=actors[side],opponent=actors[!side],victim=rd64(g,actor+0x5c0);
        roster_set(g,actor+0x670,0);
        roster_set(g,opponent+0x670,400);
        arena_dash[side].until=414;
        if(!arena_dash_delta(g,side,actor,delta,400) || roster_float(g,delta)!=45 || roster_float(g,delta+8))
            kh_fatal(g,"arena light dash movement fixture side %d",side);
        roster_set(g,opponent+0x670,ARENA_DASH_GAP+20);
        arena_dash[!side].until=402;
        if(!arena_dash_delta(g,side,actor,delta,401) || fabsf(roster_float(g,delta)-10)>0.001f)
            kh_fatal(g,"arena light dash spacing fixture side %d",side);
        arena_dash[!side].until=0;
        roster_set(g,opponent+0x674,111);
        if(!arena_dash_delta(g,side,actor,delta,402) || roster_float(g,delta) ||
           arena_dash_delta(g,side,actor,delta,414))
            kh_fatal(g,"arena light dash height and expiry fixture side %d",side);
        roster_set(g,opponent+0x674,0);
        arena_hp[side]=10;
        if(arena_damage(g,opponent,victim,0,3,403)!=3 || arena_hp[side]!=7 || arena_dashing(side,403))
            kh_fatal(g,"arena light dash interrupt fixture side %d",side);
    }
    int original_fighter=mp.fighter,original_peer=mp_peer;
    for(int side=0;side<2;side++){
        int *fighter=side?&mp_peer:&mp.fighter;
        *fighter=MP_RIKU_KH2;
        arena_guard[side].until=420+arena_guard_window(side);
        if(!arena_guarding(side,431) || arena_guarding(side,432) || arena_guard_window(!side)!=8)
            kh_fatal(g,"KH2 Riku guard window fixture side %d",side);
        arena_guard[side].until=0;
        *fighter=MP_HOODED_RIKU;
        roster_set(g,actors[side]+0x670,0);
        roster_set(g,actors[!side]+0x670,1000);
        arena_dash[side].until=440;
        if(!arena_dash_delta(g,side,actors[side],delta,430) || fabsf(roster_float(g,delta)-56)>0.001f)
            kh_fatal(g,"Hooded Riku light dash step fixture side %d",side);
        arena_dash[side].until=0;
        mp.fighter=original_fighter; mp_peer=original_peer;
    }
    fprintf(stderr,"Riku variant fixture verified KH2 Guard and Hooded Light Dash on both seats\n");
    int previous_level=mp.level;
    int previous_font=atomic_exchange(&font_ready,1);
    u8 cue_text[KH_MENU_TEXT_SIZE],cue_expected[KH_MENU_TEXT_SIZE];
    ArenaClockDisplay previous_clock=atomic_load(&pvp_clock_hud);
    u64 previous_deadline=arena_deadline;
    int previous_seen_field=mp_seen_field,previous_hp_ready=arena_guest_hp_ready;
    encode_system_text(cue_expected,"Waiting for opponent");
    for(mp_guest=0;mp_guest<2;mp_guest++){
        arena_deadline=mp_guest?previous_deadline:0;
        arena_guest_hp_ready=!mp_guest;
        mp_seen_field=0;
        if(kh_arena_hud_text(cue_text) && !strcmp((const char *)cue_text,(const char *)cue_expected))
            kh_fatal(g,"Arena field waiting cue appeared before loading, seat %d",mp_guest);
        mp_seen_field=1;
        if(kh_arena_hud_text(cue_text)!=KH_ARENA_HUD_NOTICE || strcmp((const char *)cue_text,(const char *)cue_expected))
            kh_fatal(g,"Arena field was silent while waiting for the first round, seat %d",mp_guest);
        arena_deadline=previous_deadline;
        arena_guest_hp_ready=1;
        if(kh_arena_hud_text(cue_text) && !strcmp((const char *)cue_text,(const char *)cue_expected))
            kh_fatal(g,"Arena field waiting cue survived a ready round, seat %d",mp_guest);
    }
    mp_guest=0;
    arena_guest_hp_ready=previous_hp_ready;
    mp_seen_field=previous_seen_field;
    for(unsigned total=1;total<=3;total+=2){
        atomic_store(&pvp_clock_hud,((ArenaClockDisplay){.active=1,.seconds=42,.round=1,
                     .total=total,.you=total>1}));
        encode_system_text(cue_expected,total==1?"0:42":"Round 1/3   0:42   You 1  Foe 0");
        size_t length=strlen((const char *)cue_expected);
        if(kh_arena_hud_text(cue_text)!=KH_ARENA_HUD_NOTICE ||
           memcmp(cue_text,cue_expected,length) || (cue_text[length] && cue_text[length]!=2))
            kh_fatal(g,"Arena clock header fixture for %u round(s)",total);
    }
    atomic_store(&pvp_clock_hud,((ArenaClockDisplay){.active=1,.seconds=90,.round=2,
                 .total=CHALLENGE_FIGHTS,.ladder=1}));
    encode_system_text(cue_expected,"Fight 2/3   1:30");
    if(kh_arena_hud_text(cue_text)!=KH_ARENA_HUD_NOTICE || strcmp((const char *)cue_text,(const char *)cue_expected))
        kh_fatal(g,"Solo Riku HUD did not show the ladder fight and clock");
    atomic_store(&pvp_clock_hud,previous_clock);
    arena_leave_prompt=1;
    for(int mode=0;mode<3;mode++){
        practice=mode==1;
        arena_deadline=mode==2?0:previous_deadline;
        int portrait; u32 picker;
        encode_system_text(cue_expected,practice?"Match paused.":mode==2?"Waiting for the first round.":"The match keeps running.");
        if(kh_menu_text(cue_text,&portrait,&picker)!=1 || picker || !strstr((const char *)cue_text,(const char *)cue_expected))
            kh_fatal(g,"arena leave dialog timing fixture, mode=%d",mode);
        encode_system_text(cue_expected,mode==2?"Keep waiting":"Keep playing");
        if(!strstr((const char *)cue_text,(const char *)cue_expected))
            kh_fatal(g,"arena leave dialog cancel label fixture, mode=%d",mode);
    }
    arena_deadline=previous_deadline;
    arena_leave_prompt=0;
    practice=1;
    mp.level=MP_COMBO_DUMMY;
    arena_update_hud(g,490);
    atomic_store(&combo_dummy_hud,((ComboDummyHud){.hits=3,.juggle=2,.damage=18}));
    const ComboDummyHud attempts[]={{.hits=5,.juggle=2,.damage=42},
                                  {.hits=8,.juggle=1,.damage=30},
                                  {.hits=4,.juggle=4,.damage=22}};
    for(unsigned i=0;i<sizeof attempts/sizeof *attempts;i++){
        practice_hits[0]=attempts[i].hits;
        practice_damage[0]=attempts[i].damage;
        combo_dummy_juggle=attempts[i].juggle;
        combo_dummy_record(491+i);
    }
    practice_hits[0]=practice_damage[0]=combo_dummy_juggle=0;
    atomic_store(&combo_dummy_hit_gaps_hud,(1u<<8)|25u);
    for(int active=0;active<=1;active++){
        atomic_store(&combo_style_hud,active?COMBO_HUD_ACTIVE:0);
        encode_system_text(cue_expected,active?"3 hits  /  18 dmg  /  Style 0\nJuggle 2  /  Gaps 0f 24f":
            "Last 3 hits  /  18 dmg  /  Style 0\nJuggle 2  /  Gaps 0f 24f\nBest 5 hits  /  42 dmg  /  Max 8  /  Air 4");
        if(kh_arena_hud_text(cue_text)!=KH_ARENA_HUD_COMBO || strcmp((const char *)cue_text,(const char *)cue_expected))
            kh_fatal(g,"compact combo HUD fixture, active=%d",active);
    }
    atomic_store(&combo_style_hud,COMBO_HUD_REACTIVE|COMBO_HUD_MIXED|COMBO_HUD_REVERSAL|
                 (24u<<COMBO_HUD_GAP_SHIFT)|(152u<<COMBO_HUD_READY_SHIFT));
    encode_system_text(cue_expected,"Last 3 hits  /  18 dmg  /  Style 0\nReversed 23f  /  Ready 152f\n"
                                    "Juggle 2  /  Gaps 0f 24f\n"
                                    "Mixed  /  Best 5 hits  /  42 dmg  /  Max 8  /  Air 4");
    if(kh_arena_hud_text(cue_text)!=KH_ARENA_HUD_COMBO || strcmp((const char *)cue_text,(const char *)cue_expected))
        kh_fatal(g,"compact combo defense HUD fixture");
    atomic_store(&combo_style_hud,100|COMBO_HUD_TIMED_GUARD|COMBO_HUD_REACTIVE|(24u<<COMBO_HUD_READY_SHIFT));
    encode_system_text(cue_expected,"Last 3 hits  /  18 dmg  /  Style 100\nGuard up  /  Ready 24f\n"
                                    "Juggle 2  /  Gaps 0f 24f\n"
                                    "Recovery Guard  /  Best 5 hits  /  42 dmg  /  Max 8  /  Air 4");
    if(kh_arena_hud_text(cue_text)!=KH_ARENA_HUD_COMBO || strcmp((const char *)cue_text,(const char *)cue_expected))
        kh_fatal(g,"recovery guard HUD fixture");
    atomic_store(&combo_dummy_best,((ComboDummyHud){0}));
    atomic_store(&combo_dummy_longest,0);
    memset(&combo_dummy_last,0,sizeof combo_dummy_last);
    atomic_store(&combo_dummy_hit_gaps_hud,0);
    fprintf(stderr,"combo recap fixture verified live feedback and independent damage, length and juggle records\n");
    mp.level=MP_PVP_SPAR;
    u64 player_sheet=rd64(g,host+0x5c0),opponent_sheet=rd64(g,member+0x5c0);
    for(int attempt=0;attempt<3;attempt++){
        u64 frame=500+100*attempt;
        arena_hp[0]=10;
        arena_hp[1]=1;
        arena_reversal_at[0]=frame;
        arena_evade_end[0]=frame+24;
        if(arena_damage(g,member,player_sheet,0,3,frame+10) ||
           arena_damage(g,member,player_sheet,0,3,frame+11) ||
           arena_counter[0].cue.kind!=ARENA_COUNTER_REVERSAL || arena_counter[0].opened_at!=frame+10)
            kh_fatal(g,"sparring reversal opening fixture");
        if(!attempt){
            arena_update_hud(g,frame+11);
            encode_system_text(cue_expected,"Reversal confirmed   Counter now");
            if(!kh_arena_hud_text(cue_text) || !strstr((const char *)cue_text,(const char *)cue_expected))
                kh_fatal(g,"sparring counter opening HUD fixture");
        }
        if(attempt==1) arena_damage(g,member,player_sheet,0,3,frame+24);
        arena_damage(g,host,opponent_sheet,0,3,frame+(attempt==2?70:25));
        if(arena_counter[0].cue.damage!=(attempt?0:1) || arena_counter[0].cue.frames!=(attempt?0:15))
            kh_fatal(g,"sparring counter timing or damage fixture %d",attempt);
        if(!attempt){
            arena_update_hud(g,frame+25);
            encode_system_text(cue_expected,"Reversal counter   1 damage   15f");
            if(!kh_arena_hud_text(cue_text) || !strstr((const char *)cue_text,(const char *)cue_expected))
                kh_fatal(g,"sparring counter result HUD fixture");
        }
    }
    atomic_store(&font_ready,previous_font);
    arena_reversal_at[0]=arena_evade_end[0]=0;
    memset(arena_counter,0,sizeof arena_counter);
    mp.level=previous_level;
    practice=0;
    fprintf(stderr,"sparring counter fixture verified first contact, HUD timing, damage, interruption, and expiry\n");
    u64 saved_combat_frames=arena_combat_frames;
    for(int side=0;side<2;side++){
        int *fighter=side?&mp_peer:&mp.fighter,previous_fighter=*fighter;
        *fighter=MP_RIKU_DARK;
        u64 dark=actors[side],other=actors[!side];
        u64 dark_sheet=rd64(g,dark+0x5c0),other_sheet=rd64(g,other+0x5c0);
        roster_set(g,dark+0x670,0);
        roster_set(g,other+0x670,80);
        for(int expired=0;expired<2;expired++){
            u64 opening=720+200*side+100*expired;
            arena_hp[0]=arena_hp[1]=10;
            arena_combat_frames=200;
            arena_reversal_at[side]=opening;
            arena_evade_end[side]=opening+ARENA_EVADE_REARM;
            if(arena_damage(g,other,dark_sheet,0,4,opening+1))
                kh_fatal(g,"Arena Shadow Counter could not arm through Reversal, side %d",side);
            arena_reversal_at[side]=arena_evade_end[side]=0;
            arena_combat_frames+=SHADOW_WINDOW-1+expired;
            arena_pause_at=1;
            if(arena_damage(g,dark,other_sheet,0,4,opening+250))
                kh_fatal(g,"Arena Shadow Counter hit during a pause, side %d",side);
            arena_pause_at=0;
            int expected=expired?4:6;
            if(arena_damage(g,dark,other_sheet,0,4,opening+251)!=expected || arena_hp[!side]!=10-expected)
                kh_fatal(g,"Arena Shadow Counter did not follow combat time, side %d, expired=%d",side,expired);
        }
        arena_shadow[side]=(ArenaShadowCounter){0};
        arena_reversal_notice[side]=arena_counted_reversal[side]=0;
        *fighter=previous_fighter;
    }
    arena_combat_frames=saved_combat_frames;
    memset(arena_counter,0,sizeof arena_counter);
    fprintf(stderr,"Arena Shadow Counter fixture verified the last active frame and expiry on both seats\n");
    practice=arena_watch=1;
    for(int side=0;side<2;side++){
        u64 frame=850+100*side,actor=actors[side],opponent=actors[!side];
        u64 sheet=rd64(g,actor+0x5c0);
        arena_hp[0]=arena_hp[1]=10;
        arena_reversal_at[side]=frame;
        arena_evade_end[side]=frame+24;
        if(arena_damage(g,opponent,sheet,0,3,frame+10) ||
           arena_damage(g,opponent,sheet,0,3,frame+11) ||
           arena_counter[side].cue.kind!=ARENA_COUNTER_REVERSAL ||
           arena_counter[side].opened_at!=frame+10 || arena_counter[side].until!=frame+70)
            kh_fatal(g,"confirmed CPU Reversal must open one counter window, side %d",side);
        arena_reversal_at[side]=arena_evade_end[side]=0;
    }
    memset(arena_counter,0,sizeof arena_counter);
    fprintf(stderr,"CPU counter fixture verified one confirmed opening on both sides\n");
    /* Supply the grounded actor entry the native airborne check looks up. */
    u64 ground_entry=ga_calloc(1,16);
    u64 old_id_slot=rd64(g,id_table);
    u32 old_id_guard=rd32(g,id_table+512);
    wr64(g,id_table,ground_entry&~(GA_WIN-1));
    wr32(g,id_table+512,0x80000000u);
    u32 ground_entry_id=0x80000000u|(u32)(ground_entry&(GA_WIN-1));
    wr32(g,host+12,ground_entry_id);
    wr32(g,member+12,ground_entry_id);
    int saved_critical=mp.critical;
    practice=arena_watch=0;
    for(int side=0;side<2;side++){
        u64 actor=actors[side],attacker=actors[!side],sheet=rd64(g,actor+0x5c0);
        u32 flags=rd32(g,actor+0x18c);
        u64 hurt_before=arena_hurt_until[side];
        int hp_before=arena_hp[side],native_hp=rd32(g,sheet);
        arena_once_more_frame[side]=0;
        mp.critical=0;
        arena_hp[side]=5;
        wr32(g,sheet,5);
        /* The Arena owns the KO. The native sheet must still stay above zero. */
        if(arena_damage(g,attacker,sheet,0,5,1199)!=4 || arena_hp[side]!=0)
            kh_fatal(g,"Standard Arena lethal hit must knock out immediately, side %d",side);
        mp.critical=1;
        arena_hp[side]=5;
        wr32(g,sheet,5);
        wr32(g,actor+0x18c,(flags&~4u)|0x40);
        wr32(g,actor+0x184,14);
        roster_set(g,actor+0x674,-80);
        if(arena_damage(g,attacker,sheet,0,5,1200)!=4 || arena_hp[side]!=1)
            kh_fatal(g,"Critical hit skipped one HP, side %d",side);
        wr32(g,sheet,1);
        arena_damage(g,attacker,sheet,0,3,1200);
        shadow_arm(&arena_shadow[side],arena_combat_frames,1259);
        arena_damage(g,attacker,sheet,0,3,1270);
        if(shadow_status(&arena_shadow[side],arena_combat_frames))
            kh_fatal(g,"A protected hit kept Shadow Counter charged, side %d",side);
        arena_shadow[side]=(ArenaShadowCounter){0};
        if(arena_hp[side]!=1)
            kh_fatal(g,"Once More expired during the same airborne string, side %d",side);
        if(arena_portrait_expression(side,20,1270)!=ARENA_FACE_HURT ||
           arena_portrait_expression(side,20,1286)!=ARENA_FACE_CRITICAL)
            kh_fatal(g,"A protected hit did not flash the hurt portrait, side %d",side);
        wr32(g,actor+0x18c,flags&~0x44u);
        wr32(g,actor+0x184,5);
        roster_set(g,actor+0x674,0);
        arena_damage(g,attacker,sheet,0,3,1280);
        if(arena_hp[side]!=1) kh_fatal(g,"Once More expired during landing recovery, side %d",side);
        wr32(g,actor+0x18c,(flags&~0x40u)|4);
        wr32(g,actor+0x184,0);
        arena_damage(g,attacker,sheet,0,3,1281);
        if(arena_hp[side]) kh_fatal(g,"Once More blocked a fresh hit after recovery, side %d",side);
        arena_once_more_frame[side]=0;
        arena_hp[side]=hp_before;
        arena_hurt_until[side]=hurt_before;
        wr32(g,sheet,native_hp);
        wr32(g,actor+0x18c,flags);
    }
    mp.critical=saved_critical;
    practice=arena_watch=1;
    mp.watch_difficulty=2;
    {
        RFighter saved_roster=roster[1];
        int saved_pick=roster_picks[1];
        roster_picks[1]=MP_HOODED_RIKU;
        roster[1]=(RFighter){.actor=member,.bank=0,.count=3,
            .rows={{.begin=22,.end=36},{.begin=36,.end=44},{.begin=65,.end=82}}};
        roster_set(g,member+0x19c,45);
        if(arena_attack_phase(g,member,0,1))
            kh_fatal(g,"CPU treated the gap in Hooded Riku's attack as recovery");
        roster_set(g,member+0x19c,61);
        if(!arena_attack_phase(g,member,0,0))
            kh_fatal(g,"CPU missed the windup for Hooded Riku's later contact");
        roster_set(g,member+0x19c,83);
        if(!arena_attack_phase(g,member,0,1))
            kh_fatal(g,"CPU missed recovery after Hooded Riku's final contact");
        roster[1]=(RFighter){.actor=member,.bank=3,.count=1,.rows={{.bank=3,.begin=20,.end=-1}}};
        roster_set(g,member+0x19c,8);
        if(arena_attack_phase(g,member,0,1))
            kh_fatal(g,"CPU treated an open-ended attack's startup as recovery");
        roster[1]=saved_roster;
        roster_picks[1]=saved_pick;
        roster_set(g,member+0x19c,0);
    }
    for(int side=0;side<2;side++){
        u64 actor=actors[side],opponent=actors[!side],frame=980;
        roster_set(g,actor+0x670,0);
        roster_set(g,opponent+0x670,100);
        arena_cpu_ai[side].next_attack=frame+40;
        arena_counter[side]=(ArenaCounter){.opened_at=frame-30,.until=frame+30,.cue={.kind=ARENA_COUNTER_GUARD}};
        wr32(g,opponent+0x184,side?604:201);
        roster_set(g,opponent+0x19c,14);
        arena_set_health(side,40,frame-2);
        arena_set_health(side,30,frame-1);
        u32 actor_flags=rd32(g,actor+0x18c);
        wr32(g,actor+0x18c,actor_flags&~4u);
        wr32(g,actor+0x184,side?ARENA_GUEST_ROLL_MOTION:ARENA_HOST_AUTOGUARD_MOTION);
        if(arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='.' ||
           arena_cpu_ai[side].next_defense)
            kh_fatal(g,"Master must finish hit recovery before defending, side %d",side);
        if(!side){
            wr32(g,actor+0x18c,actor_flags|4u);
            if(arena_host_hit_recovery(g,actor,18))
                kh_fatal(g,"Arena must allow attacks during a controllable airborne pose after taking damage");
        }
        wr32(g,actor+0x18c,actor_flags);
        wr32(g,actor+0x184,0);
        float opponent_y=roster_float(g,opponent+0x674);
        float actor_y=roster_float(g,actor+0x674);
        for(int direction=-1;direction<=1;direction+=2){
            roster_set(g,opponent+0x674,actor_y+direction*200);
            if(arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='.' || arena_cpu_ai[side].next_defense)
                kh_fatal(g,"Master defended against an out-of-height windup, side %d, direction %d",side,direction);
        }
        roster_set(g,opponent+0x674,opponent_y);
        int action=arena_cpu_move(g,side,frame,actor,opponent,100,0,100);
        if(action!='G' && action!='V')
            kh_fatal(g,"Master must defend against a second windup, side %d, got %c",side,action);
        roster_set(g,opponent+0x19c,40);
        if(arena_cpu_move(g,side,frame+12,actor,opponent,100,0,100)!='F')
            kh_fatal(g,"Master must keep the counter after the follow-up windup, side %d",side);
        wr32(g,opponent+0x184,0);
        roster_set(g,opponent+0x19c,0);
        arena_hurt_until[side]=0;
        arena_cpu_ai[side]=(ArenaCpu){0};
        arena_counter[side]=(ArenaCounter){0};
    }
    for(int side=0;side<2;side++){
        int defender=!side;
        u64 actor=actors[side],opponent=actors[defender],frame=990;
        arena_cpu_ai[side].next_attack=frame+90;
        arena_guard[defender].until=frame;
        arena_guard[defender].ready=frame+ARENA_GUARD_REARM-ARENA_GUARD_FRAMES;
        if(arena_cpu_move(g,side,frame-1,actor,opponent,100,0,100)!='.' ||
           arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='F')
            kh_fatal(g,"Master must punish a missed Guard only after it ends, side %d",side);
        arena_cpu_ai[side]=(ArenaCpu){.next_attack=frame+90};
        arena_guard[defender].blocked_until=frame+35;
        if(arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='.')
            kh_fatal(g,"Master treated a successful Guard as a whiff, side %d",side);
        memset(&arena_guard[defender],0,sizeof arena_guard[defender]);
        arena_reversal_at[defender]=frame-ARENA_REVERSAL_FRAMES;
        arena_evade_end[defender]=arena_reversal_at[defender]+ARENA_EVADE_REARM;
        if(arena_cpu_move(g,side,frame-1,actor,opponent,100,0,100)!='.' ||
           arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='F')
            kh_fatal(g,"Master must punish a missed Reversal only after travel, side %d",side);
        arena_cpu_ai[side]=(ArenaCpu){.next_attack=frame+90};
        arena_counted_reversal[defender]=arena_reversal_at[defender];
        if(arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='.')
            kh_fatal(g,"Master treated a successful Reversal as a whiff, side %d",side);
        arena_reversal_at[defender]=arena_evade_end[defender]=arena_counted_reversal[defender]=0;
        arena_cpu_ai[side]=(ArenaCpu){0};
    }
    arena_counter[1]=(ArenaCounter){.opened_at=994,.until=1054,.cue={.kind=ARENA_COUNTER_GUARD}};
    arena_cpu_ai[1].next_attack=1040;
    wr32(g,member+0x184,203);
    wr64(g,member+0x4b0,ground_entry);
    if(arena_cpu_move(g,1,1000,member,host,100,0,100)!='.' || arena_cpu_ai[1].last_counter)
        kh_fatal(g,"Master must keep the counter while the companion attack script is active");
    wr64(g,member+0x4b0,0);
    if(arena_cpu_move(g,1,1001,member,host,100,0,100)!='F')
        kh_fatal(g,"Master missed a counter while stuck in a finished companion finisher pose");
    wr32(g,member+0x184,0);
    arena_cpu_ai[1]=(ArenaCpu){0};
    arena_counter[1]=(ArenaCounter){0};
    u64 saved_duel_actor=duel_actor,saved_duel_last_attack=duel_last_attack;
    duel_actor=member;
    duel_last_attack=1000;
    arena_cpu_ai[1].next_attack=1028;
    arena_counter[1]=(ArenaCounter){.opened_at=1030,.until=1090,.cue={.kind=ARENA_COUNTER_REVERSAL}};
    if(arena_cpu_move(g,1,1044,member,host,185,0,185)!=guest_heading_toward(185,0))
        kh_fatal(g,"Master stopped approaching during native attack cooldown");
    if(arena_cpu_move(g,1,1044,member,host,100,0,100)!='.' || arena_cpu_ai[1].next_attack!=1028 ||
       arena_cpu_ai[1].last_counter)
        kh_fatal(g,"Master spent an attack before native cooldown ended");
    if(arena_cpu_move(g,1,1045,member,host,100,0,100)!='F' || arena_cpu_ai[1].last_counter!=1030)
        kh_fatal(g,"Master did not attack when native cooldown ended");
    duel_actor=saved_duel_actor;duel_last_attack=saved_duel_last_attack;
    arena_cpu_ai[1]=(ArenaCpu){0};
    arena_counter[1]=(ArenaCounter){0};
    for(int side=0;side<2;side++){
        u64 frame=1010,actor=actors[side],opponent=actors[!side];
        roster_set(g,opponent+0x674,-135);
        arena_cpu_ai[side].next_attack=frame+40;
        arena_counter[side]=(ArenaCounter){.opened_at=frame-8,.until=frame+52,.cue={.kind=ARENA_COUNTER_GUARD}};
        if(arena_cpu_move(g,side,frame,actor,opponent,100,0,100)!='J' ||
           arena_cpu_ai[side].last_counter!=frame-8)
            kh_fatal(g,"Master must jump to counter a nearby opponent above ground attack reach, side %d",side);
        roster_set(g,opponent+0x674,0);
        arena_cpu_ai[side]=(ArenaCpu){0};
        arena_counter[side]=(ArenaCounter){0};
    }
    mp.watch_difficulty=0;
    u64 previous_spar_start=arena_spar_start;
    arena_spar_start=600;
    arena_cpu_ai[0].next_attack=1060;
    arena_counter[0]=(ArenaCounter){.opened_at=1010,.until=1070,.cue={.kind=ARENA_COUNTER_GUARD}};
    if(arena_cpu_move(g,0,1020,host,member,110,0,110)!='J' || arena_cpu_ai[0].last_counter!=1010)
        kh_fatal(g,"Hard must be able to jump for a grounded Guard counter in aerial range");
    arena_cpu_ai[0]=(ArenaCpu){0};
    arena_counter[0]=(ArenaCounter){0};
    u64 reversal_start=1040,followup=reversal_start+ARENA_REVERSAL_FRAMES;
    for(int side=0;side<2;side++){
        u64 actor=actors[side],opponent=actors[!side];
        arena_evade_end[side]=reversal_start+ARENA_EVADE_REARM;
        arena_counter[side]=(ArenaCounter){.opened_at=reversal_start+2,.until=reversal_start+62,.cue={.kind=ARENA_COUNTER_REVERSAL}};
        if(arena_cpu_move(g,side,followup-1,actor,opponent,200,0,200)!='.' ||
           arena_cpu_move(g,side,followup,actor,opponent,200,0,200)!=guest_heading_toward(200,0) ||
           arena_cpu_ai[side].last_counter)
            kh_fatal(g,"Hard CPU must close in when Reversal travel ends, side %d",side);
        if(arena_cpu_move(g,side,followup+1,actor,opponent,100,0,100)!='F' ||
           arena_cpu_ai[side].last_counter!=reversal_start+2)
            kh_fatal(g,"Hard CPU must follow up before Reversal recharges, side %d",side);
        arena_evade_end[side]=0;
        arena_cpu_ai[side]=(ArenaCpu){0};
        arena_counter[side]=(ArenaCounter){0};
    }
    arena_spar_start=previous_spar_start;
    mp.watch_difficulty=2;
    arena_jump_actor=member;
    u32 member_state=rd32(g,member+0x18c);
    wr32(g,member+0x18c,member_state|0x40);
    roster_set(g,member+0x674,-80);
    for(unsigned motion=14;motion<=15;motion++){
        wr32(g,member+0x184,motion);
        unsigned airborne=arena_snapshot(g,1,1040);
        if(!(airborne&ARENA_WIRE_GUEST_AIR) || airborne>>24!=motion)
            kh_fatal(g,"arena airborne snapshot hid guest hit reaction %u",motion);
    }
    wr32(g,member+0x184,0);
    roster_set(g,member+0x674,-70);
    if(arena_snapshot(g,1,1041)>>24!=4)
        kh_fatal(g,"arena airborne snapshot must fall back to Fall after the hit pose ends");
    wr32(g,member+0x18c,member_state);
    roster_set(g,member+0x674,0);
    arena_jump_actor=0;
    int previous_hp=arena_hp[1];
    arena_hp[1]=17;
    practice_combo_active=1;
    practice_combo_last_hit=1000;
    arena_combat_frames=1151;
    wr32(g,member+0x18c,member_state|0x40);
    roster_set(g,member+0x674,-70);
    combo_dummy_recovery_tick(g,member,1151);
    if(!practice_combo_active || practice_combo_last_hit!=1000 || arena_hp[1]!=17)
        kh_fatal(g,"combo dummy expired the juggle before landing");
    wr32(g,member+0x18c,member_state&~0x44);
    wr32(g,member+0x184,5);
    roster_set(g,member+0x674,0);
    arena_combat_frames=1152;
    combo_dummy_recovery_tick(g,member,1152);
    if(!practice_combo_active || practice_combo_last_hit!=1000 || arena_hp[1]!=17)
        kh_fatal(g,"combo dummy expired the juggle during landing recovery");
    wr32(g,member+0x18c,(member_state&~0x40)|4);
    wr32(g,member+0x184,0);
    arena_combat_frames=1153;
    combo_dummy_recovery_tick(g,member,1153);
    if(practice_combo_active || practice_combo_ended_at!=1153 || practice_combo_recovery!=153)
        kh_fatal(g,"combo dummy did not report the actual recovery after a long juggle");
    combo_dummy_last_air_frame=practice_combo_last_hit=practice_combo_ended_at=arena_combat_frames=0;
    practice_combo_recovery=0;
    arena_watch=0;
    mp.level=MP_COMBO_GUARD;
    arena_hp[1]=40;
    wr32(g,opponent_sheet,40);
    arena_combat_frames=1200;
    if(arena_damage(g,host,opponent_sheet,0,3,1200)!=3 ||
       arena_damage(g,host,opponent_sheet,0,3,1200)!=3 ||
       !practice_combo_active || practice_hits[0]!=2 || combo_dummy_hit_gaps!=1)
        kh_fatal(g,"combo dummy must group contacts in the same drill frame");
    arena_combat_frames=1201;
    if(arena_damage(g,host,opponent_sheet,0,3,1201) ||
       practice_combo_active || practice_hits[0]!=2 || practice_combo_gap!=1)
        kh_fatal(g,"combo dummy must guard a contact on its first ready frame");
    if(arena_hp[1]!=arena_max_hp(1) || combo_dummy_last.score.damage!=6)
        kh_fatal(g,"guard dummy must refill on recovery and retain the last combo damage");
    unsigned guard_frames=arena_guard_window(1);
    arena_combat_frames+=guard_frames-1;
    if(arena_damage(g,host,opponent_sheet,0,3,1380) || practice_combo_active || practice_hits[0]!=2)
        kh_fatal(g,"guard dummy must protect the full drill window even after a pause");
    ++arena_combat_frames;
    if(arena_damage(g,host,opponent_sheet,0,3,1381)!=3 || !practice_combo_active || practice_hits[0]!=1)
        kh_fatal(g,"guard dummy must accept a new combo once its block expires");
    ++arena_combat_frames;
    if(arena_damage(g,host,opponent_sheet,0,3,1382) || practice_combo_active || practice_combo_gap!=1)
        kh_fatal(g,"guard dummy must block again after recovering from the new combo");
    u32 previous_member_x=rd32(g,member+0x670),previous_member_z=rd32(g,member+0x678);
    roster_set(g,member+0x670,roster_float(g,host+0x670)+100);
    wr32(g,member+0x678,rd32(g,host+0x678));
    mp.level=MP_COMBO_GUARD_TIMED;
    arena_combat_frames=1400;
    if(arena_damage(g,host,opponent_sheet,0,3,1400)!=3 || !practice_combo_active)
        kh_fatal(g,"recovery guard dummy must take the opener");
    ++arena_combat_frames;
    combo_dummy_recovery_tick(g,member,1401);
    if(practice_combo_active || combo_dummy_guard_until!=1401+guard_frames)
        kh_fatal(g,"recovery guard must open without waiting for a follow-up");
    arena_combat_frames+=guard_frames-1;
    if(arena_damage(g,host,opponent_sheet,0,3,1580) || practice_combo_gap!=guard_frames ||
       combo_dummy_guard_until!=1401+guard_frames)
        kh_fatal(g,"recovery guard must block at the end of its active window without extending it");
    ++arena_combat_frames;
    if(arena_damage(g,host,opponent_sheet,0,3,1581)!=3 || !practice_combo_active)
        kh_fatal(g,"recovery guard must be punishable the frame its window expires");
    roster_set(g,member+0x670,roster_float(g,host+0x670)+301);
    wr8(g,weapon+5,1);
    wr8(g,weapon+4,1);
    wr16(g,weapon+6,50);
    ++arena_combat_frames;
    if(arena_damage(g,host,opponent_sheet,weapon,3,1582) || !practice_combo_gap ||
       combo_dummy_guard_until!=arena_combat_frames+1)
        kh_fatal(g,"recovery guard must block a distant spell and spend its stance");
    if(arena_damage(g,host,opponent_sheet,weapon,3,1582) || practice_combo_active)
        kh_fatal(g,"recovery guard must protect simultaneous spell contacts");
    ++arena_combat_frames;
    if(arena_damage(g,host,opponent_sheet,weapon,3,1583)!=3 || !practice_combo_active)
        kh_fatal(g,"recovery guard must accept a spell on the frame after a block");
    wr8(g,weapon+4,5);
    ++arena_combat_frames;
    if(arena_damage(g,host,opponent_sheet,weapon,3,1584)!=3 || !practice_combo_active || combo_dummy_guard_until)
        kh_fatal(g,"recovery guard must be open to distant special attacks");
    wr8(g,weapon+4,0);
    wr8(g,weapon+5,0);
    wr32(g,member+0x670,previous_member_x);
    wr32(g,member+0x678,previous_member_z);
    mp.level=previous_level;
    practice_combo_active=0;
    practice_hits[0]=practice_damage[0]=0;
    practice_combo_last_hit=practice_combo_ended_at=arena_combat_frames=combo_dummy_guard_until=0;
    practice_combo_gap=practice_combo_recovery=combo_dummy_hit_gaps=0;
    arena_once_more_frame[1]=0;
    memset(&combo_dummy_last,0,sizeof combo_dummy_last);
    atomic_store(&combo_dummy_best,((ComboDummyHud){0}));
    atomic_store(&combo_dummy_longest,0);
    arena_hp[1]=previous_hp;
    wr32(g,member+0x18c,member_state);
    wr32(g,host+12,0);
    wr32(g,member+12,0);
    wr64(g,id_table,old_id_slot);
    wr32(g,id_table+512,old_id_guard);
    ga_free(ground_entry);
    mp.watch_difficulty=0;
    practice=arena_watch=0;
    fprintf(stderr,"Master CPU fixture verified defense through a follow-up windup on both sides\n");
    for(int side=0;side<2;side++){
        u64 actor=actors[side],opponent=actors[!side],frame=1000;
        roster_set(g,actor+0x670,0);
        roster_set(g,opponent+0x670,500);
        ArenaCpu *cpu=&arena_cpu_ai[side];
        *cpu=(ArenaCpu){.dash_distance=500,.dash_target_x=500};
        int first=GUEST_HEADING_FIRST+(side?0:8),second=GUEST_HEADING_FIRST+(side?8:0);
        if(arena_cpu_dash(g,side,frame,actor,opponent,500)!=first ||
           cpu->detour_until!=frame+ARENA_CPU_DETOUR_FRAMES ||
           arena_cpu_dash(g,side,frame+ARENA_CPU_DETOUR_FRAMES,actor,opponent,500)!='H')
            kh_fatal(g,"CPU dash detour before retry fixture side %d",side);
        cpu->dash_distance=500;
        if(arena_cpu_dash(g,side,frame+74,actor,opponent,500)!=second ||
           arena_cpu_dash(g,side,frame+74+ARENA_CPU_DETOUR_FRAMES,actor,opponent,500)!='H')
            kh_fatal(g,"CPU dash detour change of direction fixture side %d",side);
        *cpu=(ArenaCpu){0};
    }
    fprintf(stderr,"CPU dash detour fixture verified both directions and a new dash after each\n");
    int previous_rounds=mp.rounds,portrait;
    u32 picker;
    u8 expected[KH_MENU_TEXT_SIZE],panel[KH_MENU_TEXT_SIZE];
    mp.rounds=1; arena_round=1; mp_result=2;
    arena_score[0]=1; arena_score[1]=0;
    arena_hp[0]=9; arena_hp[1]=0;
    for(mp_guest=0;mp_guest<2;mp_guest++){
        encode_system_text(expected,mp_guest?
            "Foe wins\nRound 1 / 2\tScore 0 - 1\nKnockout\tHP 0 - 9\n\rWaiting for host\tA  Back to title":
            "You win\nRound 1 / 2\tScore 1 - 0\nKnockout\tHP 9 - 0\n\rB  Next round\tA  Back to title");
        if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || strcmp((const char *)panel,(const char *)expected))
            kh_fatal(g,"arena knockout result perspective seat %d",mp_guest);
    }
    mp_guest=1;
    arena_receive_result(ARENA_WIRE_RESULT|(1<<8)|(1<<10)|ARENA_WIRE_RESULT_READY|(1<<ARENA_WIRE_RESULT_VOTES_SHIFT));
    encode_system_text(expected,"Foe wins\nRound 1 / 2\tScore 0 - 1\nKnockout\tHP 0 - 9\nOpponent ready\n\rB  Next round\tA  Back to title");
    if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"arena guest next-round readiness fixture");
    arena_result_confirm_at=kh_game_frames()+6;
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,0x2000,0,0,0,0,0,0);
    if(arena_result_votes!=1 || mp_restart) kh_fatal(g,"arena early attack voted at results");
    arena_result_confirm_at=0;
    kh_menu_pad(g,0x2000,0,0,0,0,0,0);
    if(arena_result_votes!=1 || mp_restart) kh_fatal(g,"arena held attack voted at results");
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,0x2000,0,0,0,0,0,0);
    if(arena_result_votes!=3 || mp_restart) kh_fatal(g,"arena guest next-round vote fixture");
    kh_menu_pad(g,0,0,0,0,0,0,0);
    previous_host_input=kh_input_host_test(1);
    arena_result_votes=1;
    kh_input_host_pad_sync(0x3000,0,0,0,0,0,0);
    if(kh_input_state(g,0,delta,kh_game_frames()) || arena_result_leaving || arena_result_votes!=1)
        kh_fatal(g,"arena result accepted controller buttons held at resync");
    kh_input_host_pad_set(0x2000,0,0,0,0,0,0);
    kh_input_state(g,0,delta,kh_game_frames());
    if(arena_result_votes!=1) kh_fatal(g,"arena result released both buttons when one came up");
    kh_input_host_pad_set(0,0,0,0,0,0,0);
    kh_input_state(g,0,delta,kh_game_frames());
    kh_input_host_pad_sync(0x2000,0,0,0,0,0,0);
    kh_input_host_pad_set(0,0,0,0,0,0,0);
    kh_input_state(g,0,delta,kh_game_frames());
    if(arena_result_votes!=1) kh_fatal(g,"arena latched a sampled button released between polls");
    kh_input_host_pad_set(0x2000,0,0,0,0,0,0);
    kh_input_state(g,0,delta,kh_game_frames());
    if(arena_result_votes!=3 || mp_restart) kh_fatal(g,"arena result missed a fresh press after controller resync");
    kh_input_host_test(previous_host_input);
    kh_menu_pad(g,0,0,0,0,0,0,0);
    arena_next_round_supported=0;
    arena_result_votes=0;
    mp_guest=0; arena_round=2;
    arena_score[0]=arena_score[1]=1;
    arena_hp[0]=24; arena_hp[1]=12;
    unsigned report=arena_snapshot(g,0,404);
    arena_round=arena_score[0]=arena_score[1]=0;
    mp_guest=1;
    /* Older hosts may set the retired statistics bit. Score and readiness keep their positions. */
    if(report&(1u<<20)) kh_fatal(g,"arena result advertised retired statistics");
    arena_receive_result(report|(1u<<20));
    for(mp_guest=0;mp_guest<2;mp_guest++){
        encode_system_text(expected,mp_guest?
            "Draw\nFinal score\t1 - 1\nTime up\tHP 12 - 24\n\rWaiting for host\tA  Back to title":
            "Draw\nFinal score\t1 - 1\nTime up\tHP 24 - 12\n\rB  Rematch\tA  Back to title");
        if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || strcmp((const char *)panel,(const char *)expected))
            kh_fatal(g,"arena tied result fixture seat %d",mp_guest);
    }
    arena_rematch_supported=1;
    arena_result_votes=1;
    for(mp_guest=0;mp_guest<2;mp_guest++){
        encode_system_text(expected,mp_guest?
            "Draw\nFinal score\t1 - 1\nTime up\tHP 12 - 24\nOpponent ready\n\rB  Rematch\tA  Back to title":
            "Draw\nFinal score\t1 - 1\nTime up\tHP 24 - 12\n\rWaiting for opponent\tA  Back to title");
        if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || strcmp((const char *)panel,(const char *)expected))
            kh_fatal(g,"arena rematch readiness fixture seat %d",mp_guest);
    }
    arena_rematch_supported=0;
    arena_result_votes=0;
    mp_guest=0;
    u8 previous_reset=rd8(g,GS_BASE+0xabac5a);
    kh_menu_pad(g,0,0,0,0,0,0,0);
    mp_restart=1;
    kh_menu_pad(g,0x1000,0,0,0,0,0,0);
    kh_menu_pad(g,0x2000,0,0,0,0,0,0);
    arena_tick(g,405,host,member,'.');
    if(!arena_result_leaving || mp_restart || mp_result!=2 || arena_score[0]!=1 || arena_score[1]!=1)
        kh_fatal(g,"arena results preserved while returning to title");
#if KH_IOS_PATHS
    arena_touch_controls_frame(g);
    if(touch_settings.arena_hud) kh_fatal(g,"Arena touch layout remained active while returning to title");
#endif
    if(!arena_leave_copies) kh_fatal(g,"arena result exit must notify the opponent");
    wr8(g,GS_BASE+0xabac5a,previous_reset);
    kh_menu_pad(g,0,0,0,0,0,0,0);
    arena_result_leaving=0;
    arena_leave_copies=0;
    for(mp_guest=0;mp_guest<2;mp_guest++){
        mp_restart=1;
        arena_peer_end(g,ARENA_PEER_LEFT);
        encode_system_text(expected,mp_guest?
            "Draw\nFinal score\t1 - 1\nTime up\tHP 12 - 24\n\rOpponent left\tA  Back to title":
            "Draw\nFinal score\t1 - 1\nTime up\tHP 24 - 12\n\rOpponent left\tA  Back to title");
        if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || strcmp((const char *)panel,(const char *)expected))
            kh_fatal(g,"arena result changed when opponent left, seat %d",mp_guest);
        kh_menu_pad(g,0x2000,0,0,0,0,0,0);
        if(mp_restart) kh_fatal(g,"arena restarted without an opponent");
        kh_menu_pad(g,0,0,0,0,0,0,0);
    }
    arena_result_peer_end=0;
    int result_fighter=mp.fighter,result_cpu=mp.cpu;
    arena_watch=1; mp_guest=0; mp.fighter=0; mp.cpu=2; mp.rounds=2;
    arena_round=2; mp_result=3; arena_score[0]=0; arena_score[1]=2;
    encode_system_text(expected,"Axel wins\nRound complete  2 / 3\tScore  0 - 2\nRoxas vs Axel\tHard\n\rB  Next round\tA  Back to title");
    if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"spectator next-round result fixture");
    arena_round=3; mp_result=2; arena_score[0]=1;
    encode_system_text(expected,"Axel wins\nMatch complete  3 / 3\tScore  1 - 2\nRoxas vs Axel\tHard");
    if(kh_menu_text(panel,&portrait,&picker)!=2 || picker || memcmp(panel,expected,strlen((const char *)expected)))
        kh_fatal(g,"spectator match winner must use the cumulative score");
    encode_system_text(expected,"\rB  Rematch\tA  Back to title");
    if(!strstr((const char *)panel,(const char *)expected)) kh_fatal(g,"spectator rematch result fixture");
    int previous_family=atomic_exchange(&pad_family,1),previous_swap=atomic_exchange(&faces_reversed,1),previous_page=page;
    page=ROOT;
    encode_system_text(expected,"\rCross  Rematch\tCircle  Back to title");
    if(kh_menu_text(panel,&portrait,&picker)!=2 || !strstr((const char *)panel,(const char *)expected))
        kh_fatal(g,"spectator result lost the swapped PlayStation buttons");
    mp_result=ARENA_PEER_LOST;
    encode_system_text(expected,"\rCircle  Back to title");
    if(kh_menu_text(panel,&portrait,&picker)!=2 || !strstr((const char *)panel,(const char *)expected))
        kh_fatal(g,"arena disconnect showed Back from the previous page");
    page=previous_page;
    faces_reversed=previous_swap;
    pad_family=previous_family;
    fprintf(stderr,"spectator result fixture verified next round, cumulative winner, and rematch\n");
    arena_watch=0;
    practice=1; challenge_stage=2; mp_result=0;
    u64 saved_member=net_member;
    net_member=0;
    u64 saved_entry=rd64(g,member+0x918),saved_slot=mp_saved_slot;
    u64 host_sheet=rd64(g,host+0x5c0);
    u32 saved_health=rd32(g,host_sheet);
    mp_saved_slot=delta;
    arena_hp[0]=4;
    wr32(g,host_sheet,4);
    wr64(g,member+0x918,delta);
    if(arena_damage(g,member,host_sheet,0,16,1699)!=3 || arena_hp[0])
        kh_fatal(g,"Gauntlet copy hit bypassed Arena HP or caused native Game Over");
    wr32(g,host_sheet,saved_health);
    wr64(g,member+0x918,saved_entry);
    mp_saved_slot=saved_slot;
    challenge_stage=CHALLENGE_FIGHTS;
    arena_extra_actor=member;
    arena_extra_hp=5;
    u8 gauntlet_lt=255;
    if(kh_arena_native_pad(g,0x2000,&gauntlet_lt,0) || gauntlet_lt || !atomic_load(&arena_dash_pressed) ||
       kh_arena_native_pad(g,0x4100,&gauntlet_lt,0) || !atomic_load(&arena_guard_pressed) ||
       kh_arena_native_pad(g,0x4000,&gauntlet_lt,255) || !atomic_load(&arena_reversal_pressed))
        kh_fatal(g,"Gauntlet dropped the player combat chords");
    kh_arena_native_pad(g,0,&gauntlet_lt,0);
    if(!arena_native_boss_cpu() || arena_duel_rules())
        kh_fatal(g,"Gauntlet player combat chords changed the boss controller");
    arena_hp[0]=CHALLENGE_HP;
    wr32(g,host_sheet,CHALLENGE_HP);
    if(arena_damage(g,member,host_sheet,0,2,1700)!=2 ||
       arena_damage(g,member,host_sheet,0,31,1701)!=GAUNTLET_DUO_MAX_HIT ||
       arena_hp[0]!=CHALLENGE_HP-2-GAUNTLET_DUO_MAX_HIT)
        kh_fatal(g,"Gauntlet duo special defeated the player in one contact or changed light damage");
    float gauntlet_position[3];
    memcpy(gauntlet_position,hp(g,member+0x670),sizeof gauntlet_position);
    memcpy(hp(g,member+0x670),hp(g,host+0x670),sizeof gauntlet_position);
    arena_guard[0].until=1710;
    if(arena_damage(g,member,host_sheet,0,5,1703) || arena_guard_status(0,1703)!=ARENA_GUARD_BLOCKED)
        kh_fatal(g,"Gauntlet Guard did not block a nearby boss hit");
    memset(arena_guard,0,sizeof arena_guard);
    memcpy(hp(g,member+0x670),gauntlet_position,sizeof gauntlet_position);
    int after_guard=arena_hp[0];
    arena_hp[1]=5; arena_extra_hp=0;
    if(arena_damage(g,member,host_sheet,0,5,1711) || arena_hp[0]!=after_guard)
        kh_fatal(g,"Gauntlet defeated partner still damaged the player");
    arena_extra_actor=0;
    arena_extra_slot=delta;
    wr64(g,member+0x918,delta);
    if(arena_damage(g,member,host_sheet,0,5,1712) || arena_hp[0]!=after_guard)
        kh_fatal(g,"Gauntlet defeated partner's copy still damaged the player");
    wr64(g,member+0x918,saved_entry);
    arena_extra_slot=0;
    net_member=member; arena_hp[1]=0; arena_extra_hp=5;
    if(arena_damage(g,member,host_sheet,0,5,1713) || arena_hp[0]!=after_guard)
        kh_fatal(g,"Gauntlet defeated primary boss still damaged the player");
    net_member=0; arena_extra_actor=member;
    wr32(g,host_sheet,saved_health);
    /* A native copy can share the boss's object entry before it has a battle sheet. */
    u64 saved_delta=rd64(g,delta);
    wr64(g,member+0x5c0,delta);
    arena_extra_hp=1;
    arena_sync_hp(g,0,0);
    if(rd64(g,delta)!=saved_delta) kh_fatal(g,"Gauntlet partner wrote to a non-battle sheet");
    wr64(g,member+0x5c0,opponent_sheet);
    for(int partner_last=0;partner_last<2;partner_last++){
        arena_hp[1]=partner_last?0:5;
        arena_extra_hp=1;
        arena_damage(g,host,opponent_sheet,0,1,1700);
        if(arena_extra_hp) kh_fatal(g,"Gauntlet partner knockout fixture did not land");
        arena_hp[1]=0;
        ArenaHpBar bar;
        if(!kh_arena_player_hp(g,&bar) || bar.hp[1] || bar.foe!=(unsigned)partner_last ||
           bar.max_hp[1]!=(partner_last?challenge_fights[CHALLENGE_FIGHTS-1].partner_hp:arena_max_hp(1)))
            kh_fatal(g,"Gauntlet health bar lost the last foe, partner last %d",partner_last);
    }
    net_member=saved_member;
    arena_extra_actor=0;
    arena_partner_final_ko=0;
    challenge_stage=1; challenge_hp=8; arena_hp[0]=18; mp_result=2;
    arena_result_confirm_at=kh_game_frames()+ARENA_RESULT_CONFIRM_FRAMES;
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next || mp_result!=2 || challenge_hp!=8 || rd8(g,GS_BASE+0xabac5a)!=previous_reset)
        kh_fatal(g,"Gauntlet advanced on a late attack");
    arena_result_confirm_at=0;
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next || mp_result!=2) kh_fatal(g,"Gauntlet advanced on a held attack");
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next!=CHALLENGE_ADVANCE || mp_result || challenge_hp!=CHALLENGE_HP || rd8(g,GS_BASE+0xabac5a)!=1)
        kh_fatal(g,"Gauntlet next-fight confirmation or carryover heal failed");
    encode_system_text(expected,"Loading fight 2/3...");
    if(kh_menu_text(panel,&portrait,&picker)!=1 || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"Gauntlet next-fight loading prompt was missing before the reload");
    for(int cleared=0;cleared<2;cleared++){
        challenge_stage=cleared?CHALLENGE_FIGHTS:1;
        mp_result=cleared?2:3; challenge_next=0;
        wr8(g,GS_BASE+0xabac5a,previous_reset);
        kh_menu_pad(g,0,0,0,0,0,0,0);
        if(cleared){
            kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
            if(challenge_next || mp_result!=2 || rd8(g,GS_BASE+0xabac5a)!=previous_reset)
                kh_fatal(g,"Gauntlet dismissed its victory result with Attack");
        }
        kh_menu_pad(g,ARENA_RESULT_BACK,0,0,0,0,0,0);
        if(challenge_next!=CHALLENGE_EXIT || mp_result || rd8(g,GS_BASE+0xabac5a)!=1)
            kh_fatal(g,"Gauntlet Back failed to leave a finished run");
    }
    challenge_stage=2; challenge_next=0; challenge_hp=8; mp_result=3;
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next!=CHALLENGE_RETRY || mp_result || challenge_next_fight()!=1)
        kh_fatal(g,"Gauntlet retry did not return to the first fight");
    encode_system_text(expected,"Loading fight 1/3...");
    if(kh_menu_text(panel,&portrait,&picker)!=1 || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"Gauntlet retry showed the wrong fight before the reload");
    arena_solo_riku=1;challenge_stage=2;challenge_next=0;challenge_hp=23;arena_hp[0]=0;mp_result=3;
    arena_result_confirm_at=kh_game_frames()+ARENA_RESULT_CONFIRM_FRAMES;
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    arena_result_confirm_at=0;
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next || mp_result!=3) kh_fatal(g,"Solo Riku retried on a held attack");
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next!=CHALLENGE_RETRY || challenge_stage!=2 || challenge_hp!=23 || mp_result || rd8(g,GS_BASE+0xabac5a)!=1)
        kh_fatal(g,"Solo Riku retry changed the checkpoint or failed to request a reload");
    encode_system_text(expected,"Loading fight 2/3...");
    if(kh_menu_text(panel,&portrait,&picker)!=1 || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"Solo Riku retry showed the wrong fight before the reload");
    u64 completed_deadline=arena_deadline;
    challenge_next=0;
    arena_deadline=0;
    if(kh_menu_text(panel,&portrait,&picker)!=1 || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"Solo Riku lost the loading prompt before the new round was ready");
    arena_deadline=completed_deadline;
    wr8(g,GS_BASE+0xabac5a,previous_reset);
    challenge_stage=CHALLENGE_FIGHTS;challenge_next=0;arena_hp[0]=7;arena_hp[1]=0;
    arena_finish_round(kh_game_frames());
    encode_system_text(expected,"Solo Riku cleared\n");
    if(kh_menu_text(panel,&portrait,&picker)!=2 || strncmp((const char *)panel,(const char *)expected,
       strlen((const char *)expected)))
        kh_fatal(g,"Solo Riku finale did not show its victory result");
    kh_menu_pad(g,0,0,0,0,0,0,0);
    kh_menu_pad(g,ARENA_RESULT_ACCEPT,0,0,0,0,0,0);
    if(challenge_next || mp_result!=2) kh_fatal(g,"Solo Riku victory accepted Attack");
    kh_menu_pad(g,ARENA_RESULT_BACK,0,0,0,0,0,0);
    if(challenge_next!=CHALLENGE_EXIT || mp_result || rd8(g,GS_BASE+0xabac5a)!=1)
        kh_fatal(g,"Solo Riku victory could not return to title");
    encode_system_text(expected,"Returning to title...");
    if(kh_menu_text(panel,&portrait,&picker)!=1 || strcmp((const char *)panel,(const char *)expected))
        kh_fatal(g,"Solo Riku showed the wrong prompt when leaving a completed run");
    wr8(g,GS_BASE+0xabac5a,previous_reset);
    kh_menu_pad(g,0,0,0,0,0,0,0);
    practice=challenge_stage=challenge_next=challenge_hp=arena_solo_riku=0;
    fprintf(stderr,"Gauntlet results fixture verified deliberate advance, carryover healing, restart, and exit\n");
    mp.fighter=result_fighter; mp.cpu=result_cpu; mp.rounds=previous_rounds;
    mp_guest=mp_result=arena_round=arena_score[0]=arena_score[1]=0;
    mp_session=0;
    arena_deadline=net_host=net_member=0;
    fprintf(stderr,"arena reversal fixture verified both sidesteps, hit protection, and feedback expiry\n");
    fprintf(stderr,"arena guard fixture verified both roles, melee range, distant spell blocks, and counter recovery\n");
    fprintf(stderr,"arena light dash fixture verified both chords, spacing, height, and hit interruption\n");
    fprintf(stderr,"arena result fixture preserved the draw after departure and blocked a restart for both seats\n");
    fprintf(stderr,"arena guest camera fixture verified focus and restoration\n");
}
