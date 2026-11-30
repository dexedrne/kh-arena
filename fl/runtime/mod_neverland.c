#include "mod_config.h"
#include "flight.h"
#include "settings.h"

struct flight_pad kh_flight_pad(void);
static int speed;
void kh_mod_neverland_init(KCtx *g) {
    (void)g;
    speed = flight_speed(getenv("KHNMC_FLIGHT_SPEED"));
}
static float number(KCtx *g, u64 address) {
    u32 bits = rd32(g, address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}
static void movement(KCtx *g, KhFn original) {
    u64 actor = KH_R8(g), result = KH_RDX(g);
    float dt;
    memcpy(&dt, &KH_XMM(g,3), 4);
    original(g);
    unsigned place = rd16(g, GS_BASE+0x717008);
    if (!speed || (place & 255) != 10 || place >> 8 > 5 ||
        actor != rd64(g, GS_BASE+0x2a11100) || rd8(g, GS_BASE+0x9006b0)) return;
    struct flight_pad pad = kh_flight_pad();
    if ((pad.buttons & 0xc0) != 0x40) return;
    unsigned index = rd32(g, GS_BASE+0xac1838);
    if (index >= 16) return;
    u64 cam = GS_BASE + (rd8(g, GS_BASE+0xac183c) ? 0xac1020 : 0xac1b50) + index*128;
    float move[3];
    int motion = flight_move(place, speed, pad, number(g,cam+0x58)-number(g,cam+0x48),
                             number(g,cam+0x60)-number(g,cam+0x50), dt, move);
    if (!motion) return;
    for (int i=0; i<3; ++i) {
        u32 bits;
        memcpy(&bits, &move[i], 4);
        wr32(g, result+i*4, bits);
    }
    if (rd32(g, actor+0x18c) & 4) {
        float blend = 20;
        memcpy(&KH_XMM(g,2), &blend, 4);
        KH_XMM(g,3) = VZ;
        kh_call(g, GS_BASE+0x3c6dc0, actor+0x158, motion, 0, 0);
    }
    KH_RAX(g) = result;
}
#define MOVE_HOOK(id) void orig_f_##id(KCtx *); \
    void f_##id(KCtx *g) { movement(g, orig_f_##id); }
void orig_f_422350(KCtx *);
void f_422350(KCtx *g){
    u64 actor=KH_R8(g);
    if(kh_arena_guest_steering(g,actor)){
        /* The ground controller integrates its own speed before the guest's stick delta. */
        u32 speed=rd32(g,actor+0x1c);
        wr32(g,actor+0x1c,0);
        movement(g,orig_f_422350);
        wr32(g,actor+0x1c,speed);
        return;
    }
    movement(g,orig_f_422350);
}
MOVE_HOOK(3cb360) /* jump */
MOVE_HOOK(423650) /* glide hover */
MOVE_HOOK(423920) /* glide */
MOVE_HOOK(424530) /* swim */
