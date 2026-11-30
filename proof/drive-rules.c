#include <assert.h>
#include <stdio.h>
#include "arena_drive.h"

int main(void){
    ArenaDrive drive={0};
    int heal=0;
    assert(!drive_start(&drive,DRIVE_SHADOW,10,2));
    assert(drive_start(&drive,DRIVE_SHADOW,10,3));
    assert(!drive_start(&drive,DRIVE_SHADOW,11,3));
    assert(drive_display(&drive,10).seconds==8);
    assert(drive_display(&drive,70).seconds==7);
    assert(drive_display(&drive,490).kind==0);
    assert(drive_hit(&drive,14,10,&heal)==10 && heal==0);
    assert(drive_evaded(&drive,20,35));
    assert(!drive_evaded(&drive,21,35));
    assert(drive_display(&drive,21).progress==1);
    assert(drive_hit(&drive,22,10,&heal)==15 && heal==0);
    assert(drive_hit(&drive,23,10,&heal)==10);
    assert(!drive_display(&drive,23).progress && drive_display(&drive,23).rewarded);
    assert(!drive_display(&drive,58).rewarded);
    assert(drive_evaded(&drive,30,50));
    assert(drive_hit(&drive,121,10,&heal)==10);
    assert(!drive_evaded(&drive,490,500));
    assert(drive_start(&drive,DRIVE_LIGHT,490,3));
    assert(drive_hit(&drive,500,7,&heal)==7 && heal==0);
    assert(drive_hit(&drive,501,7,&heal)==7 && heal==0);
    assert(drive_display(&drive,501).progress==1);
    assert(drive_hit(&drive,512,7,&heal)==7 && heal==0);
    assert(drive_display(&drive,512).progress==2);
    assert(drive_hit(&drive,524,7,&heal)==11 && heal==6);
    assert(!drive_display(&drive,524).progress && drive_display(&drive,524).rewarded);
    assert(drive_hit(&drive,536,7,&heal)==7 && heal==0);
    assert(!drive_display(&drive,627).progress);
    assert(drive_hit(&drive,627,7,&heal)==7 && heal==0);
    assert(drive_hit(&drive,639,7,&heal)==7 && heal==0);
    assert(drive_hit(&drive,651,7,&heal)==11 && heal==6);
    assert(drive_hit(&drive,970,7,&heal)==7 && heal==0);
    puts("Drive cost, expiry, dodge reward, hit spacing, chain reset, heal, and HUD status passed");
}
