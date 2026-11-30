#pragma once
#include <stdint.h>

enum { DRIVE_SHADOW=1, DRIVE_LIGHT, DRIVE_COST=3, DRIVE_DURATION=480,
       DRIVE_FOLLOWUP=90, DRIVE_HIT_SPACING=12, DRIVE_REWARD_DISPLAY=30 };

typedef struct {
    uint64_t expires, counter_until, last_evade, last_hit, reward_until;
    int kind, hits;
} ArenaDrive;

static int drive_active(const ArenaDrive *drive, uint64_t frame){
    return drive->kind && frame<drive->expires;
}

typedef struct {
    uint8_t kind, seconds, progress, rewarded;
} ArenaDriveDisplay;

static ArenaDriveDisplay drive_display(const ArenaDrive *drive, uint64_t frame){
    if(!drive_active(drive,frame)) return (ArenaDriveDisplay){0};
    int progress=drive->kind==DRIVE_SHADOW?frame<drive->counter_until:
                 frame-drive->last_hit<=DRIVE_FOLLOWUP?drive->hits:0;
    return (ArenaDriveDisplay){
        .kind=drive->kind,
        .seconds=(drive->expires-frame+59)/60,
        .progress=progress,
        .rewarded=frame<drive->reward_until,
    };
}

static int drive_start(ArenaDrive *drive, int kind, uint64_t frame, unsigned bars){
    if(!kind || bars<DRIVE_COST || drive_active(drive,frame)) return 0;
    *drive=(ArenaDrive){.kind=kind,.expires=frame+DRIVE_DURATION};
    return 1;
}

static int drive_evaded(ArenaDrive *drive, uint64_t frame, uint64_t evade_end){
    if(!drive_active(drive,frame) || drive->kind!=DRIVE_SHADOW ||
       !evade_end || drive->last_evade==evade_end) return 0;
    drive->last_evade=evade_end;
    drive->counter_until=frame+DRIVE_FOLLOWUP;
    return 1;
}

static int drive_hit(ArenaDrive *drive, uint64_t frame, int damage, int *heal){
    *heal=0;
    if(damage<=0 || !drive_active(drive,frame)) return damage;
    if(drive->kind==DRIVE_SHADOW){
        if(frame>=drive->counter_until) return damage;
        drive->counter_until=0;
        drive->reward_until=frame+DRIVE_REWARD_DISPLAY;
        return damage+damage/2;
    }
    if(drive->hits && frame-drive->last_hit>DRIVE_FOLLOWUP) drive->hits=0;
    if(drive->last_hit && frame-drive->last_hit<DRIVE_HIT_SPACING) return damage;
    drive->last_hit=frame;
    if(++drive->hits<3) return damage;
    drive->hits=0;
    *heal=6;
    drive->reward_until=frame+DRIVE_REWARD_DISPLAY;
    return damage+4;
}
