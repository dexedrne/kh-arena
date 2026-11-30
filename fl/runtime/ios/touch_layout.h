#pragma once
#include <math.h>

enum { KH_TOUCH_AUTO, KH_TOUCH_ALWAYS, KH_TOUCH_OFF };
enum { KH_TOUCH_FIELD_FACES, KH_TOUCH_MENU_FACES, KH_TOUCH_BACK_FACE };
typedef struct { int mode,size,opacity,fixed,sensitivity,shortcuts,dpad,title_list,practice_resets,pvp_shortcuts,arena_hud,face_labels; } KHTouchSettings;
extern void (*kh_ios_touch_changed)(KHTouchSettings);
void kh_touch_practice_reset(int air);
void kh_touch_practice_mark(void);
void kh_touch_practice_cycle(void);
void kh_touch_practice_swap(void);
enum { KH_TOUCH_DASH=1, KH_TOUCH_GUARD, KH_TOUCH_REVERSAL };
void kh_touch_pvp_press(int action);
static inline int kh_touch_visible(int mode,int physical){
    return mode==KH_TOUCH_ALWAYS || (mode==KH_TOUCH_AUTO && !physical);
}

enum { KH_UP, KH_DOWN, KH_LEFT, KH_RIGHT, KH_A, KH_B, KH_X, KH_Y,
       KH_LT, KH_LB, KH_L3, KH_MENU, KH_RMC, KH_R3, KH_RB, KH_RT,
       KH_SLOT_A, KH_SLOT_B, KH_SLOT_X, KH_SLOT_Y, KH_RESET, KH_AIR_RESET, KH_TOUCH_COUNT };
static inline int kh_touch_pvp_action(int i,KHTouchSettings options){
    return i>=KH_SLOT_B && i<KH_SLOT_B+options.pvp_shortcuts?i-KH_SLOT_B+KH_TOUCH_DASH:0;
}
static inline int kh_touch_button_visible(int i,KHTouchSettings options){
    if(i>=KH_RESET) return i-KH_RESET<options.practice_resets;
    if(kh_touch_pvp_action(i,options)) return 1;
    if(i>=KH_SLOT_A) return options.shortcuts && (options.pvp_shortcuts<KH_TOUCH_REVERSAL || i!=KH_SLOT_A);
    return i>=KH_A || options.dpad;
}
static inline unsigned kh_touch_mask(int i){
    static const unsigned masks[KH_TOUCH_COUNT]={1,2,4,8,0x1000,0x2000,0x4000,0x8000,
        0x10000,0x100,0x40,0x10,0x50,0x80,0x200,0x20000,0x1100,0x2100,0x4100,0x8100};
    return masks[i];
}
static inline double kh_touch_diameter(int size,double w,double h){
    return fmin(44+size*6,fmin((w-8)/(h>w?10:8.6),h/(h>w?16:9)));
}
static inline double kh_touch_arena_floor(double w,double h){
    /* The portrait HUD grows with width on wider screens. */
    return h>w?fmin(.86*h,h-.25*w):.70*h;
}
static inline double kh_touch_reset_row(KHTouchSettings options,double w,double h,double d){
    if(w>=h && w<14*d) return 1.8*d;
    return h-fmax(24,(options.arena_hud && h>w?2.25:.77)*d);
}
/* Positions are relative to the lower corners of the safe area, in button diameters. */
static inline void kh_touch_button_frame(int i,KHTouchSettings options,double w,double h,double *x,double *y,double *diameter){
    double d=kh_touch_diameter(options.size,w,h);
    double face_y=h-(h>w?3.1:2.95)*d;
    if(i<KH_LT){
        static const int dx[]={0,0,-1,1,0,1,-1,0},dy[]={-1,1,0,0,1,0,0,-1};
        *x=(i<KH_A?1.8*d:w-1.8*d)+dx[i]*1.08*d;
        *y=face_y+dy[i]*1.08*d;
    }else if(i<KH_SLOT_A){
        int n=i-KH_LT;
        *x=n<4?(.75+n*1.04)*d:w-(.75+(7-n)*1.04)*d;
        *y=h-5.20*d;
    }else if(i<KH_RESET){
        int n=i-KH_SLOT_A;
        *x=n<2?(.75+n*1.04)*d:w-(.75+(3-n)*1.04)*d;
        if(options.pvp_shortcuts && i==KH_SLOT_B) *x=w-2.83*d;
        *y=h-6.27*d;
    }else{
        double offset=options.practice_resets>1?fmax(24,.72*d):0;
        *x=w*.5+(i==KH_AIR_RESET?offset:-offset);
        *y=kh_touch_reset_row(options,w,h,d);
    }
    /* Leave the native command panel and player gauges readable under the controls. */
    if(options.arena_hud && i<KH_RESET){
        *y-=fmax(0,face_y+1.58*d-kh_touch_arena_floor(w,h));
        /* In landscape the upper right rows now share the radar's height. */
        if(w>=h && *x>w/2 && i>=KH_RMC && *y-d/2<.26*h)
            *x-=fmin(3.65*d,fmax(0,w-8.85*d));
    }
    /* The native title rows occupy the lower left. Keep arrows and their shoulder rows together above them. */
    if(options.title_list && options.dpad && (i<KH_A || (i>=KH_LT && i<=KH_MENU) || i==KH_SLOT_A || i==KH_SLOT_B))
        *y-=fmin(3*d,h-7*d);
    *diameter=d;
}
static inline int kh_touch_button_at(KHTouchSettings options,double w,double h,double px,double py){
    double best=INFINITY;
    int found=-1;
    for(int i=0;i<KH_TOUCH_COUNT;i++){
        if(!kh_touch_button_visible(i,options)) continue;
        double x,y,d;
        kh_touch_button_frame(i,options,w,h,&x,&y,&d);
        double dx=px-x,dy=py-y,reach=fmax(22,d*.60),dist=dx*dx+dy*dy;
        if(fabs(dx)<=reach && fabs(dy)<=reach && dist<best){best=dist; found=i;}
    }
    return found;
}
static inline void kh_touch_stick_home(int side,KHTouchSettings options,double w,double h,double *x,double *y){
    double d=kh_touch_diameter(options.size,w,h);
    double inset=fmin(4.4*d,w*.43);
    if(options.arena_hud && h>w) inset=fmin(inset,w/2-.85*d-2);
    *x=side?w-inset:inset; *y=h>w?h-2.4*d:h-1.2*d;   /* portrait: as low as the button cluster (owner 2026-11-23) */
    if(options.arena_hud){
        *y=fmin(*y,kh_touch_arena_floor(w,h)-.85*d);
        if(h>w && options.practice_resets)
            *y=fmin(*y,kh_touch_reset_row(options,w,h,d)-1.35*d-2);
    }
}
typedef struct { double x,y,dx,dy; } KHStick;
static inline void kh_touch_drag(KHStick *s,double x,double y,double radius,int fixed,int sensitivity){
    radius*=100.0/sensitivity;
    double dx=x-s->x,dy=y-s->y,len=hypot(dx,dy);
    if(len>radius){
        dx*=radius/len; dy*=radius/len;
        if(!fixed){s->x=x-dx; s->y=y-dy;}
    }
    double reach=fmin(len/radius,1.);
    if(reach<=.16){s->dx=s->dy=0;return;}
    double gain=(reach-.16)/(.84*reach);
    s->dx=dx/radius*gain; s->dy=-dy/radius*gain;
}
