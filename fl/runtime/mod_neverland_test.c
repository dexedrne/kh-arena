#include "mod_config.h"
#include "flight.h"
int kh_mod_neverland_selftest(KCtx *g) {
    (void)g;
    float v[3];
    struct flight_pad p = {.buttons=0x40, .right_trigger=255};
    int failed = flight_move(0x50a,16,p,0,1,0.5f,v)!=22 || v[1]!=-8;
    p.left_trigger=255;
    failed |= flight_move(10,16,p,0,1,1,v)!=20 || v[1]!=0;
    p.right_trigger=0;
    failed |= flight_move(10,16,p,0,1,1,v)!=23 || v[1]!=16;
    p.x=32767;
    failed |= flight_move(10,16,p,1,0,1,v)!=21 || v[2]>=0 || hypotf(v[1],v[2])>16.01f;
    failed |= flight_move(0x60a,16,p,1,0,1,v)!=0 || flight_move(11,16,p,1,0,1,v)!=0;
    p.buttons=0;
    failed |= flight_move(10,16,p,1,0,1,v)!=0;
    fprintf(stderr,"Neverland controller movement: %s\n",failed?"FAIL":"pass");
    return failed;
}
