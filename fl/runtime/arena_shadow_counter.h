#pragma once
#include <stdint.h>
#include <limits.h>

enum { SHADOW_READY=1, SHADOW_LANDED, SHADOW_WINDOW=90, SHADOW_NOTICE=60 };
typedef struct { uint64_t until,last_reversal; unsigned state; } ArenaShadowCounter;

static inline unsigned shadow_status(const ArenaShadowCounter *counter,uint64_t frame){
    return frame<counter->until?counter->state:0;
}

static inline int shadow_arm(ArenaShadowCounter *counter,uint64_t frame,uint64_t reversal){
    if(!reversal || counter->last_reversal==reversal) return 0;
    *counter=(ArenaShadowCounter){frame+SHADOW_WINDOW,reversal,SHADOW_READY};
    return 1;
}

static inline int shadow_bonus(ArenaShadowCounter *counter,uint64_t frame,int damage,int in_range){
    if(damage<2 || !in_range || shadow_status(counter,frame)!=SHADOW_READY) return 0;
    counter->state=SHADOW_LANDED;
    counter->until=frame+SHADOW_NOTICE;
    int bonus=damage/2;
    return bonus<INT_MAX-damage?bonus:INT_MAX-damage;
}

static inline void shadow_hurt(ArenaShadowCounter *counter){
    if(counter->state==SHADOW_READY) counter->until=0;
}

static inline unsigned shadow_wire(const ArenaShadowCounter *counter,uint64_t frame){
    unsigned state=shadow_status(counter,frame);
    return state?(unsigned)(counter->until-frame)|(state==SHADOW_LANDED?128:0):0;
}

static inline ArenaShadowCounter shadow_from_wire(unsigned byte,uint64_t frame){
    unsigned duration=byte&127,state=byte&128?SHADOW_LANDED:SHADOW_READY;
    if(!duration || duration>(state==SHADOW_LANDED?SHADOW_NOTICE:SHADOW_WINDOW))
        return (ArenaShadowCounter){0};
    return (ArenaShadowCounter){.until=frame+duration,.state=state};
}
