#include <assert.h>
#include <stdio.h>
#include "arena_shadow_counter.h"

int main(void){
    ArenaShadowCounter counter={0};
    assert(!shadow_arm(&counter,100,0));
    assert(shadow_arm(&counter,105,100));
    assert(shadow_status(&counter,105)==SHADOW_READY);
    assert(!shadow_arm(&counter,110,100) && counter.until==195);
    assert(!shadow_bonus(&counter,112,12,0));
    assert(!shadow_bonus(&counter,112,0,1));
    assert(shadow_bonus(&counter,150,13,1)==6);
    assert(shadow_status(&counter,150)==SHADOW_LANDED);
    assert(!shadow_bonus(&counter,151,12,1));
    assert(!shadow_arm(&counter,152,100));
    assert(shadow_status(&counter,210)==0);
    assert(shadow_arm(&counter,230,229));
    ArenaShadowCounter remote=shadow_from_wire(shadow_wire(&counter,260),500);
    assert(shadow_status(&remote,559)==SHADOW_READY && shadow_status(&remote,560)==0);
    assert(!shadow_bonus(&counter,320,12,1));
    assert(shadow_arm(&counter,350,347));
    shadow_hurt(&counter);
    assert(!shadow_bonus(&counter,351,12,1) && !shadow_arm(&counter,351,347));
    assert(shadow_arm(&counter,380,377));
    assert(shadow_bonus(&counter,400,18,1)==9);
    remote=shadow_from_wire(shadow_wire(&counter,411),800);
    assert(shadow_status(&remote,848)==SHADOW_LANDED && shadow_status(&remote,849)==0);
    remote=shadow_from_wire(127,900);
    assert(shadow_status(&remote,900)==0);
    remote=shadow_from_wire(128|61,900);
    assert(shadow_status(&remote,900)==0);
    puts("Shadow Counter timing, repeat avoidance, close hit, interruption and wire expiry passed");
    return 0;
}
