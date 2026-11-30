/* Shared by the phone panel and the four native PC save-list widgets. */
#pragma once
#include <stdio.h>
#include <string.h>
enum mp_page { MP_HOME, MP_SETUP, MP_RULES, MP_ROLE, MP_HOST, MP_KEYS, MP_DIGIT, MP_JOIN, MP_VERSUS, MP_PRACTICE, MP_OPTIONS, MP_PICKER, MP_CHALLENGE, MP_WATCH_SETUP, MP_SOLO };
enum mp_action { MP_STAY, MP_CREATE, MP_CONNECT, MP_WATCH };
#include "arena_roster.h"
enum { MP_NETWORK_PLAYABLE=3 };
#define RIKU_SHARED_PROFILE "RK02"
static int mp_kairi_ready,mp_kairi_companion_ready,mp_riku_ready,mp_riku_companion_ready,mp_kh2_riku_ready;
static int mp_kh2_riku_companion_ready,mp_hooded_riku_ready,mp_hooded_riku_companion_ready;
static int mp_dark_riku_ready,mp_dark_riku_companion_ready;
static int mp_riku_kit_ready,mp_riku_companion_kit_ready;
static const char *shared_riku_body(int fighter,int side){
    switch(fighter){
    case MP_RIKU: return side?"AG_SOLO_RIKU":"AR_SOLO_RIKU";
    case MP_RIKU_KH2: return side?"AG_SOLO_RIKU_KH2":"AR_SOLO_RIKU_KH2";
    case MP_RIKU_DARK: return side?"AG_SOLO_RIKU_DARK":"AR_SOLO_RIKU_DARK";
    default: return side?"AG_SOLO_RIKU_HOODED":"AR_N_EX940_BTL";
    }
}
static int mp_is_boss(int fighter){return fighter>=MP_NETWORK_PLAYABLE && fighter<MP_FIGHTERS;}
static int mp_network_fighter(int fighter){return (unsigned)fighter<MP_NETWORK_PLAYABLE || fighter==MP_HOODED_RIKU ||
                                                (fighter>=MP_KAIRI && fighter<=MP_RIKU_DARK);}
static int mp_network_ready(int fighter){
    if(fighter==MP_KAIRI) return mp_kairi_ready && mp_kairi_companion_ready;
    if(fighter==MP_RIKU) return mp_riku_ready && mp_riku_companion_ready;
    if(fighter==MP_RIKU_KH2) return mp_kh2_riku_ready && mp_kh2_riku_companion_ready;
    if(fighter==MP_HOODED_RIKU) return mp_hooded_riku_ready && mp_hooded_riku_companion_ready;
    if(fighter==MP_RIKU_DARK) return mp_dark_riku_ready && mp_dark_riku_companion_ready;
    return (unsigned)fighter<MP_NETWORK_PLAYABLE;
}
static const char *const mp_arenas[]={
    "Sandlot","Struggle Sandlot","Coliseum","Station Plaza","Bailey","Beast's Castle Courtyard"
};
static const unsigned short mp_places[]={0x0402,0x0502,0x0006,0x0802,0x0804,0x0605};
enum {
    MP_ARENAS=sizeof(mp_arenas)/sizeof(*mp_arenas),
    MP_LEGACY_ARENAS=3,
    MP_RULE_CONFIGS=54,
    MP_LEGACY_CODES=MP_FIGHTERS*MP_LEGACY_ARENAS*MP_RULE_CONFIGS,
    MP_NEW_CODES=MP_FIGHTERS*(MP_ARENAS-MP_LEGACY_ARENAS)*MP_RULE_CONFIGS,
    MP_KAIRI_CODE_BASE=MP_NEW_CODES+MP_FIGHTERS*MP_ARENAS*MP_RULE_CONFIGS,
    MP_HERO_CODES=MP_ARENAS*MP_RULE_CONFIGS,
    MP_HERO_COUNT=MP_RIKU_DARK-MP_KAIRI+1,
    MP_HIGH_HP_CODE_BASE=MP_KAIRI_CODE_BASE+MP_HERO_COUNT*MP_HERO_CODES,
    MP_HIGH_HP_CODES=(MP_FIGHTERS+MP_HERO_COUNT)*MP_ARENAS*3*3*2,
    MP_PLAYER_PICKS=MP_NETWORK_PLAYABLE+MP_HERO_COUNT+1,
    MP_CPU_PICKS=MP_FIGHTERS+MP_HERO_COUNT,
    MP_EXT_SUFFIXES=0x1000-MP_LEGACY_CODES
};
_Static_assert(sizeof(mp_places)/sizeof(*mp_places)==MP_ARENAS,"arena names and places must match");
_Static_assert(MP_HIGH_HP_CODE_BASE+MP_HIGH_HP_CODES<16*MP_EXT_SUFFIXES && 2*MP_HIGH_HP_CODES<=0x10000,
               "extra arena invite settings must fit");
enum { MP_HP_40, MP_HP_80, MP_HP_120, MP_HP_200, MP_HP_240, MP_HP_360 };
static const int mp_hp[]={40,80,120,200,240,360}, mp_seconds[]={30,60,120};
enum { MP_HP_PRESETS=sizeof mp_hp/sizeof *mp_hp };
enum { MP_PRACTICE_NO_TIMER=sizeof mp_seconds/sizeof *mp_seconds };
enum { MP_COMBO_DUMMY=4, MP_PVP_SPAR, MP_COMBO_GUARD, MP_COMBO_REVERSAL, MP_COMBO_MIXED, MP_EXPERT_SPAR, MP_MASTER_SPAR,
       MP_COMBO_GUARD_TIMED };
static const char *const mp_cpu_levels[]={"Dummy","Easy","Normal","Hard","Passive","PvP Sparring",
                                        "Guard","Reversal","Mixed",
                                        "Expert Sparring","Master Sparring","Recovery Guard"};
static const struct { const char *label,*heading; int level; } mp_watch_difficulties[]={
    {"Hard","Hard CPU Match",3},{"Expert","Expert CPU Match",MP_EXPERT_SPAR},{"Master","Master CPU Match",MP_MASTER_SPAR}
};
enum { MP_WATCH_DIFFICULTIES=sizeof mp_watch_difficulties/sizeof *mp_watch_difficulties };
static const char mp_hex[]="0123456789abcdef";
static struct {
    enum mp_page screen, picker_return;
    int coop, fighter, arena, rounds, hp, time, bank, cpu, level, unlimited, critical;
    int preview, pick_cpu, pick_variant;
    int combo_dash_start, practice_time;
    int watch_fighter[2], watch_arena, watch_rounds, watch_auto, watch_hp, watch_difficulty, watch_second_difficulty;
    char code[17];
} mp={.hp=MP_HP_360,.time=2,.watch_fighter={0,2},.watch_hp=MP_HP_360};
static int mp_watch_difficulty(int side){
    return side && mp.watch_second_difficulty?mp.watch_second_difficulty-1:mp.watch_difficulty;
}
static const char *mp_watch_heading(void){
    return mp_watch_difficulty(1)==mp.watch_difficulty?mp_watch_difficulties[mp.watch_difficulty].heading:"CPU Match";
}
static int mp_combo_level(void){
    return mp.level==MP_COMBO_DUMMY || mp.level==MP_COMBO_GUARD_TIMED ||
           (mp.level>=MP_COMBO_GUARD && mp.level<=MP_COMBO_MIXED);
}
static int mp_spar_level(void){return mp.level==MP_PVP_SPAR || mp.level==MP_EXPERT_SPAR || mp.level==MP_MASTER_SPAR;}
static int mp_player_picks(enum mp_page page,int picks[MP_PLAYER_PICKS]){
    if(page==MP_SOLO){
        int count=0;
        if(mp_riku_ready) picks[count++]=MP_RIKU;
        if(mp_kh2_riku_ready) picks[count++]=MP_RIKU_KH2;
        if(mp_hooded_riku_ready) picks[count++]=MP_HOODED_RIKU;
        if(mp_dark_riku_ready) picks[count++]=MP_RIKU_DARK;
        return count;
    }
    int count=MP_NETWORK_PLAYABLE;
    for(int i=0;i<count;i++) picks[i]=i;
    int duel=page==MP_SETUP || page==MP_WATCH_SETUP;
    if(duel?mp_network_ready(MP_KAIRI):mp_kairi_ready) picks[count++]=MP_KAIRI;
    if(duel?mp_network_ready(MP_RIKU):page==MP_PRACTICE && mp_riku_ready) picks[count++]=MP_RIKU;
    if(duel?mp_network_ready(MP_RIKU_KH2):page==MP_PRACTICE && mp_kh2_riku_ready) picks[count++]=MP_RIKU_KH2;
    if(duel?mp_network_ready(MP_HOODED_RIKU):page==MP_PRACTICE && mp_hooded_riku_ready) picks[count++]=MP_HOODED_RIKU;
    if(duel?mp_network_ready(MP_RIKU_DARK):page==MP_PRACTICE && mp_dark_riku_ready) picks[count++]=MP_RIKU_DARK;
    return count;
}
static int mp_pick_index(const int *picks,int count,int fighter){
    for(int i=0;i<count;i++) if(picks[i]==fighter) return i;
    return 0;
}
static int mp_max_hp(const typeof(mp) *match){ return mp_hp[match->hp]/(match->critical?2:1); }
static int mp_hp_after_hit(int hp,int damage,int once_more){
    if(damage<hp) return hp-damage;
    return hp>0 && once_more;
}
/* Extra arenas use the unused suffix range and one nonce digit. Legacy codes stay byte-identical. */
static void mp_invite(const unsigned char bytes[8]){
    for(int k=0;k<7;k++) snprintf(mp.code+2*k,3,"%02x",bytes[k]);
    int critical=mp.critical && !mp.coop;
    unsigned duel_rules=(((mp.fighter*MP_ARENAS+mp.arena)*3+mp.rounds)*3+mp.time)*2+critical;
    if(!mp.coop && mp.hp>=MP_HP_240){
        /* The final unused suffix marks rules stored in four more hex digits. */
        snprintf(mp.code+8,9,"%04x""ffff",duel_rules+(mp.hp-MP_HP_240)*MP_HIGH_HP_CODES);
        mp.screen=MP_HOST;
        return;
    }
    int hero=!mp.coop && mp.fighter>=MP_KAIRI && mp_network_fighter(mp.fighter);
    int high_hp=mp.hp==MP_HP_200 && !mp.coop;
    int extra=high_hp || hero || critical || mp.arena>=MP_LEGACY_ARENAS;
    int arena_count=critical?MP_ARENAS:extra?MP_ARENAS-MP_LEGACY_ARENAS:MP_LEGACY_ARENAS;
    int arena=extra && !critical?mp.arena-MP_LEGACY_ARENAS:mp.arena;
    int hp=mp.coop && mp.hp>=MP_HP_200?MP_HP_120:mp.hp;
    unsigned config=((((mp.fighter*arena_count+arena)*3+mp.rounds)*3+hp)*3+mp.time)*2+mp.coop;
    if(extra){
        if(high_hp)
            config=MP_HIGH_HP_CODE_BASE+duel_rules;
        else if(hero)
            config=MP_KAIRI_CODE_BASE+(mp.fighter-MP_KAIRI)*MP_HERO_CODES+
                   (((mp.arena*3+mp.rounds)*3+mp.hp)*3+mp.time)*2+critical;
        else if(critical) config+=MP_NEW_CODES;
        mp.code[12]=mp_hex[config/MP_EXT_SUFFIXES];
        config=MP_LEGACY_CODES+config%MP_EXT_SUFFIXES;
    }
    snprintf(mp.code+13,4,"%03x",config);
    mp.screen=MP_HOST;
}
static int mp_decode(typeof(mp) *match){
    const char *code=match->code;
    unsigned cfg;
    if(strlen(code)!=16 || strspn(code,mp_hex)!=16 || sscanf(code+13,"%3x",&cfg)!=1) return 0;
    int extra=cfg>=MP_LEGACY_CODES;
    unsigned arena_count=extra?MP_ARENAS-MP_LEGACY_ARENAS:MP_LEGACY_ARENAS;
    if(extra) cfg=cfg-MP_LEGACY_CODES+(strchr(mp_hex,code[12])-mp_hex)*MP_EXT_SUFFIXES;
    if(extra && cfg>=MP_HIGH_HP_CODE_BASE){
        int hp=MP_HP_200;
        if(cfg==16*MP_EXT_SUFFIXES-1){
            if(sscanf(code+8,"%4x",&cfg)!=1 || cfg>=2*MP_HIGH_HP_CODES) return 0;
            hp=MP_HP_240+cfg/MP_HIGH_HP_CODES;
            cfg%=MP_HIGH_HP_CODES;
        }else{
            cfg-=MP_HIGH_HP_CODE_BASE;
            if(cfg>=MP_HIGH_HP_CODES) return 0;
        }
        match->coop=0;
        match->critical=cfg%2; cfg/=2;
        match->time=cfg%3; cfg/=3;
        match->hp=hp;
        match->rounds=cfg%3; cfg/=3;
        match->arena=cfg%MP_ARENAS;
        match->fighter=cfg/MP_ARENAS;
        return 1;
    }
    int hero=-1;
    int critical=extra && cfg>=MP_NEW_CODES;
    if(extra && cfg>=MP_KAIRI_CODE_BASE){
        cfg-=MP_KAIRI_CODE_BASE;
        if(cfg>=MP_HERO_COUNT*MP_HERO_CODES) return 0;
        hero=MP_KAIRI+cfg/MP_HERO_CODES;
        cfg%=MP_HERO_CODES;
        critical=cfg&1;
        cfg&=~1u;
        arena_count=MP_ARENAS;
    }else if(critical){cfg-=MP_NEW_CODES;arena_count=MP_ARENAS;}
    if(cfg>=MP_FIGHTERS*arena_count*MP_RULE_CONFIGS) return 0;
    if(critical && (cfg%2)) return 0;
    match->critical=critical;
    match->coop=cfg%2; cfg/=2;
    match->time=cfg%3; cfg/=3;
    match->hp=cfg%3; cfg/=3;
    match->rounds=cfg%3; cfg/=3;
    match->arena=cfg%arena_count+(extra && !critical && hero<0?MP_LEGACY_ARENAS:0);
    match->fighter=hero>=0?(unsigned)hero:cfg/arena_count;
    return 1;
}
static int mp_join_details(char *text,size_t size){
    typeof(mp) match=mp;
    if(!mp_decode(&match)) return snprintf(text,size,"Go back to check the invite code.\n");
    if(match.coop) return snprintf(text,size,"Co-op is paused\n");
    return snprintf(text,size,"You\t%s\nHost\t%s\nArena\t%s\n%d round%s  /  %d HP  /  %d sec\n%s",
                    mp_fighters[mp.fighter],mp_fighters[match.fighter],mp_arenas[match.arena],
                    match.rounds+1,match.rounds?"s":"",mp_max_hp(&match),mp_seconds[match.time],
                    match.critical?"Critical + Once More\n":"");
}
static int mp_picker_roster(int picks[MP_CPU_PICKS]){
    if(!mp.pick_cpu || mp.picker_return==MP_WATCH_SETUP)
        return mp_player_picks(mp.picker_return,picks);
    int count=MP_FIGHTERS;
    for(int i=0;i<count;i++) picks[i]=mp_order[i];
    for(int fighter=MP_KAIRI;fighter<=MP_RIKU_DARK;fighter++)
        if(mp_network_ready(fighter)) picks[count++]=fighter;
    return count;
}
static int mp_is_riku(int fighter){
    return fighter==MP_RIKU || fighter==MP_RIKU_KH2 || fighter==MP_HOODED_RIKU || fighter==MP_RIKU_DARK;
}
static int mp_picker_picks(int picks[MP_CPU_PICKS],int variants){
    int count=mp_picker_roster(picks),shown=0,group=-1;
    int preferred=mp_is_riku(mp.preview)?mp.preview:MP_RIKU;
    for(int i=0;i<count;i++){
        int fighter=picks[i];
        if(variants){
            if(mp_is_riku(fighter)) picks[shown++]=fighter;
        }else if(!mp_is_riku(fighter)) picks[shown++]=fighter;
        else if(group<0){
            group=shown;
            picks[shown++]=fighter;
        }else if(fighter==preferred) picks[group]=fighter;
    }
    return shown;
}
static int mp_picker_riku_group(void){
    int picks[MP_CPU_PICKS];
    return !mp.pick_variant && mp_is_riku(mp.preview) && mp_picker_picks(picks,1)>1;
}
static void mp_open_picker(int cpu){
    mp.picker_return=mp.screen;
    mp.pick_cpu=cpu;
    mp.pick_variant=mp.screen==MP_SOLO;
    mp.preview=mp.screen==MP_WATCH_SETUP?mp.watch_fighter[cpu]:cpu?mp.cpu:mp.fighter;
    int picks[MP_CPU_PICKS],count=mp_picker_picks(picks,mp.pick_variant);
    if(!count) return;
    mp.preview=picks[mp_pick_index(picks,count,mp.preview)];
    mp.screen=MP_PICKER;
}
static void mp_move(int direction){
    int picks[MP_CPU_PICKS],count=mp_picker_picks(picks,mp.pick_variant);
    mp.preview=picks[(mp_pick_index(picks,count,mp.preview)+count+direction)%count];
}
static int mp_picker_riku_appearance(void){
    return mp.picker_return==MP_SOLO ||
           (mp.picker_return==MP_PRACTICE && (mp.pick_cpu?mp_riku_companion_kit_ready:mp_riku_kit_ready)) ||
           ((mp.picker_return==MP_WATCH_SETUP || mp.picker_return==MP_SETUP) && mp_riku_companion_kit_ready);
}
static const char *mp_picker_hint(void){
    if(mp_picker_riku_group()) return mp_picker_riku_appearance()?"Choose an appearance":"Choose a version";
    if(mp_is_riku(mp.preview) && mp_picker_riku_appearance()) return "";
    switch(mp.preview){
    case MP_RIKU: return "Balanced";
    case MP_RIKU_KH2: return "Wider Guard window";
    case MP_HOODED_RIKU: return "Longer Light Dash";
    case MP_RIKU_DARK: return "Shadow Counter";
    default: return "";
    }
}
static const char *mp_heading(void){
    static const char *const titles[]={"Multiplayer","Versus Arena","Rules","Connection","Host invite","Enter invite","Choose digit","Join","Versus Arena","Practice","Practice options","Select character","Level 1 Gauntlet"};
    if(mp.screen==MP_WATCH_SETUP) return mp_watch_heading();
    if(mp.screen==MP_SOLO) return "Solo Riku";
    if(mp.screen==MP_OPTIONS && mp_combo_level()) return "Combo Dummy";
    if(mp.screen==MP_PICKER){
        if(mp.picker_return==MP_SOLO || (mp.pick_variant && mp_picker_riku_appearance()))
            return "Choose Riku's appearance";
        if(mp.pick_variant) return "Choose Riku version";
        if(mp.picker_return==MP_WATCH_SETUP) return mp.pick_cpu?"Choose Fighter 2":"Choose Fighter 1";
        return mp.pick_cpu?"Choose practice opponent":"Choose your fighter";
    }
    return titles[mp.screen];
}
static int mp_count(void){
    static const int counts[]={2,4,5,2,2,4,4,2,4,5,6,1,2,9,2};
    if(mp.screen==MP_VERSUS && mp_riku_kit_ready) return 5;
    return counts[mp.screen];
}
typedef struct { int *value; int count; } MpChoice;
static MpChoice mp_choice(int row){
    if(row<0 || row>=mp_count()) return (MpChoice){0};
    switch(mp.screen){
    case MP_WATCH_SETUP:{
        const MpChoice choices[]={
            {0},{0},{0},{&mp.watch_arena,MP_ARENAS},{&mp.watch_rounds,3},{&mp.watch_auto,2},
            {&mp.watch_hp,MP_HP_PRESETS},{&mp.watch_difficulty,MP_WATCH_DIFFICULTIES},
            {&mp.watch_second_difficulty,MP_WATCH_DIFFICULTIES+1}
        };
        return choices[row];
    }
    case MP_SETUP:
    case MP_PRACTICE:
        if(row==(mp.screen==MP_SETUP?1:2)) return (MpChoice){&mp.arena,MP_ARENAS};
        break;
    case MP_OPTIONS:{
        const MpChoice choices[]={
            {&mp.level,sizeof mp_cpu_levels/sizeof *mp_cpu_levels},{&mp.unlimited,8},
            mp_combo_level()?(MpChoice){&mp.combo_dash_start,2}:(MpChoice){&mp.practice_time,MP_PRACTICE_NO_TIMER+1},
            {0},{&mp.critical,2},{&mp.hp,MP_HP_PRESETS}
        };
        return choices[row];
    }
    case MP_RULES:{
        const MpChoice choices[]={{&mp.rounds,3},{&mp.hp,MP_HP_PRESETS},{&mp.time,3},{0},{&mp.critical,2}};
        return choices[row];
    }
    default: break;
    }
    return (MpChoice){0};
}
static int mp_change(int row,int direction){
    MpChoice choice=mp_choice(row);
    if(!choice.value) return 0;
    *choice.value=(*choice.value+choice.count+direction)%choice.count;
    return 1;
}
static void mp_label(int row,char *s,size_t n){
    static const char *const keys[]={"0  1  2  3","4  5  6  7","8  9  a  b","c  d  e  f"};
    switch(mp.screen){
    case MP_PICKER:{
        int picks[MP_CPU_PICKS],count=mp_picker_picks(picks,mp.pick_variant);
        snprintf(s,n,"%s\t%d / %d",mp_picker_riku_group()?"Riku":mp_fighters[mp.preview],
                 mp_pick_index(picks,count,mp.preview)+1,count);
        break;
    }
    case MP_VERSUS: snprintf(s,n,"%s",((const char *[]){"Practice","Network versus","Level 1 Gauntlet","Watch CPU Match","Solo Riku"})[row]); break;
    case MP_SOLO:
        if(row==0) snprintf(s,n,"Appearance\t%s",mp_fighters[mp.fighter]);
        else snprintf(s,n,"Start Solo Riku");
        break;
    case MP_WATCH_SETUP:
        if(row==0) snprintf(s,n,"Start match");
        else if(row<=2) snprintf(s,n,"Fighter %d\t%s",row,mp_fighters[mp.watch_fighter[row-1]]);
        else if(row==3) snprintf(s,n,"Arena\t%s",mp_arenas[mp.watch_arena]);
        else if(row==4) snprintf(s,n,"Rounds\t%d",mp.watch_rounds+1);
        else if(row==5) snprintf(s,n,"Round advance\t%s",mp.watch_auto?"Auto":"Manual");
        else if(row==6) snprintf(s,n,"HP\t%d",mp_hp[mp.watch_hp]);
        else if(row==7) snprintf(s,n,"Fighter 1 AI\t%s",mp_watch_difficulties[mp.watch_difficulty].label);
        else snprintf(s,n,"Fighter 2 AI\t%s",mp.watch_second_difficulty?
                      mp_watch_difficulties[mp_watch_difficulty(1)].label:"Same as Fighter 1");
        break;
    case MP_CHALLENGE:
        if(row==0) snprintf(s,n,"Player\t%s",mp_fighters[mp.fighter]);
        else snprintf(s,n,"Start gauntlet");
        break;
    case MP_PRACTICE:
        if(row==0) snprintf(s,n,"Player\t%s",mp_fighters[mp.fighter]);
        if(row==1) snprintf(s,n,"CPU\t%s",mp_fighters[mp.cpu]);
        if(row==2) snprintf(s,n,"Arena\t%s",mp_arenas[mp.arena]);
        if(row==3) snprintf(s,n,"Options / Start");
        if(row==4) snprintf(s,n,"Combo Dummy");
        break;
    case MP_OPTIONS:
        if(row==0) snprintf(s,n,"%s\t%s",mp_combo_level()?"Response":"CPU",mp_cpu_levels[mp.level]);
        if(row==1) snprintf(s,n,"Infinite\t%s",((const char *[]){"Off","HP","MP","HP + MP","Drive","HP + Drive","MP + Drive","All"})[mp.unlimited]);
        if(row==2){
            if(mp_combo_level()) snprintf(s,n,"Starting gap\t%s",mp.combo_dash_start?"Dash Range":"Close");
            else if(mp.practice_time==MP_PRACTICE_NO_TIMER) snprintf(s,n,"Time\tNo timer");
            else snprintf(s,n,"Time\t%d sec",mp_seconds[mp.practice_time]);
        }
        if(row==3) snprintf(s,n,"%s",mp_combo_level()?"Start":"Start practice");
        if(row==4) snprintf(s,n,"Health\t%s",mp.critical?"Critical + Once More":"Standard");
        if(row==5) snprintf(s,n,"HP\t%d",mp_max_hp(&mp));
        break;
    case MP_HOME: snprintf(s,n,"%s",row?"Co-op":"Versus Arena"); break;
    case MP_SETUP:
        if(row==0) snprintf(s,n,"Character\t%s",mp_fighters[mp.fighter]);
        else if(row==1) snprintf(s,n,"Arena\t%s",mp_arenas[mp.arena]);
        else snprintf(s,n,"%s",row==2?"Rules":"Host / Join");
        break;
    case MP_RULES:
        if(row==0) snprintf(s,n,"Rounds\t%d",mp.rounds+1);
        if(row==1) snprintf(s,n,"HP\t%d",mp_max_hp(&mp));
        if(row==2) snprintf(s,n,"Time\t%d sec",mp_seconds[mp.time]);
        if(row==3) snprintf(s,n,"Done");
        if(row==4) snprintf(s,n,"Health\t%s",mp.critical?"Critical + Once More":"Standard");
        break;
    case MP_ROLE: snprintf(s,n,"%s",row?"Join by code":mp.coop?"Host from save":"Host arena"); break;
    case MP_HOST: case MP_JOIN:
        snprintf(s,n,"%s",row?(mp.coop?(mp.screen==MP_JOIN?"Join host":"Choose save"):"Enter arena"):mp.code);
        break;
    case MP_KEYS: snprintf(s,n,"%s",keys[row]); break;
    case MP_DIGIT: snprintf(s,n,"%c",mp_hex[4*mp.bank+row]); break;
    }
}
static enum mp_action mp_select(int row){
    if(mp_change(row,1)) return MP_STAY;
    switch(mp.screen){
    case MP_PICKER:
        if(mp_picker_riku_group()){mp.pick_variant=1;break;}
        if(mp.picker_return==MP_WATCH_SETUP) mp.watch_fighter[mp.pick_cpu]=mp.preview;
        else if(mp.pick_cpu) mp.cpu=mp.preview;
        else mp.fighter=mp.preview;
        mp.pick_variant=0;
        mp.screen=mp.picker_return;
        break;
    case MP_HOME: if(row && (mp.fighter>=MP_KAIRI || mp.fighter==MP_HOODED_RIKU)) mp.fighter=0; mp.coop=row; mp.screen=row?MP_ROLE:MP_VERSUS; break;
    case MP_VERSUS:
        if(row==4 && mp_riku_kit_ready){
            int looks[MP_PLAYER_PICKS],count=mp_player_picks(MP_SOLO,looks);
            if(count){mp.fighter=looks[mp_pick_index(looks,count,mp.fighter)];mp.screen=MP_SOLO;}
            break;
        }
        if(row==3){mp.screen=MP_WATCH_SETUP;break;}
        mp.screen=row==2?MP_CHALLENGE:row?MP_SETUP:MP_PRACTICE;
        if((mp.screen==MP_SETUP && !mp_network_ready(mp.fighter)) ||
           (mp.fighter==MP_RIKU && (mp.screen==MP_CHALLENGE || !mp_riku_ready)) ||
           (mp.fighter==MP_RIKU_KH2 && (mp.screen==MP_CHALLENGE || !mp_kh2_riku_ready)) ||
           (mp.fighter==MP_RIKU_DARK && (mp.screen==MP_CHALLENGE || !mp_dark_riku_ready)) ||
           (mp.fighter==MP_HOODED_RIKU && (mp.screen==MP_CHALLENGE || !mp_hooded_riku_ready))) mp.fighter=0;
        break;
    case MP_WATCH_SETUP:
        if(row==0) return MP_WATCH;
        if(row<=2) mp_open_picker(row-1);
        break;
    case MP_CHALLENGE:
    case MP_SOLO:
        if(row) return MP_CONNECT;
        mp_open_picker(0);
        break;
    case MP_PRACTICE:
        if(row<=1) mp_open_picker(row);
        if(row>=3){
            if(row==4 && !mp_combo_level()) mp.level=MP_COMBO_DUMMY;
            mp.screen=MP_OPTIONS;
        }
        break;
    case MP_OPTIONS:
        if(row==3) return MP_CONNECT;
        break;
    case MP_SETUP:
        if(row==0) mp_open_picker(0);
        if(row==2) mp.screen=MP_RULES;
        if(row==3) mp.screen=MP_ROLE;
        break;
    case MP_RULES:
        if(row==3) mp.screen=MP_SETUP;
        break;
    case MP_ROLE:
        mp.code[0]=0;
        if(!row) return MP_CREATE;
        mp.screen=MP_KEYS; break;
    case MP_KEYS: mp.bank=row; mp.screen=MP_DIGIT; break;
    case MP_DIGIT:{
        size_t pos=strlen(mp.code);
        if(pos<16){mp.code[pos]=mp_hex[4*mp.bank+row];mp.code[pos+1]=0;}
        mp.screen=pos==15?MP_JOIN:MP_KEYS; break;
    }
    case MP_HOST: case MP_JOIN: if(row) return MP_CONNECT; break;
    }
    return MP_STAY;
}
static int mp_back(void){
    switch(mp.screen){
    case MP_HOME: return 0;
    case MP_PICKER:
        if(mp.pick_variant && mp.picker_return!=MP_SOLO) mp.pick_variant=0;
        else mp.screen=mp.picker_return;
        break;
    case MP_OPTIONS: mp.screen=MP_PRACTICE; break;
    case MP_PRACTICE: case MP_SETUP: case MP_CHALLENGE: case MP_WATCH_SETUP: case MP_SOLO: mp.screen=MP_VERSUS; break;
    case MP_VERSUS: mp.screen=MP_HOME; break;
    case MP_RULES: mp.screen=MP_SETUP; break;
    case MP_ROLE: mp.screen=mp.coop?MP_HOME:MP_SETUP; break;
    case MP_HOST: mp.screen=MP_ROLE; break;
    case MP_JOIN: mp.screen=MP_KEYS; mp.code[15]=0; break;
    case MP_KEYS:
        if(*mp.code) mp.code[strlen(mp.code)-1]=0;
        else mp.screen=MP_ROLE;
        break;
    case MP_DIGIT: mp.screen=MP_KEYS; break;
    }
    return 1;
}

static const unsigned practice_boss[]={0,0,0,0x51,0x6c9,0x3e5,0x5f8,0x8f7,0x646,0x951,0x8b6,0x96f,0x962,0x923,0x935,0x63c,0x933,0x97b,0x622,0x936};
