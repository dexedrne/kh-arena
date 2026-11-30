/* loadwatch.c : ALWAYS-ON loading-screen watchdog (owner 2026-11-25, the iPhone: "the loading screen icon was still on the screen
 * while i was fighting it", a near-empty dark picture, and the phone build does not log file reads).
 *
 * What is watched (all read-only; nothing is written to the game):
 *   - the engine's background file-load request list: head [0x142a0d628], tail [0x142a0d630] (the list bgload.c serialises; the
 *     node layout is the one bgload.c documents from the exe: +0 u32 next object id, +4 u32 state 0 pending / 1 being read /
 *     2 read, +8 the 40-byte request name, +0x30 kind, +0x38 buffer, +0x40 callback, +0x48 argument, +0x50 bytes read so far).
 *     The game's own "a load is running" test is exe 0x3a0a30 = [0x142a0d628] != 0 (route_state.c documents that the camp menu is
 *     refused while it returns true; 0x3a09c0 starts the loader thread 0x3a0c60 and the completion task 0x3a0790).
 *   - the loader's file read in progress: 0x3f99e0 / 0x3f9850 (bgload.c calls kh_loadwatch_read/`_end` around them; the same two
 *     functions are also called directly by the port's own voice-bank loader, so the record is per thread).
 *   - the field: FIELD_COMMAND.execute calls in the last game frame (route_state.c kh_route_field_parts), the system menu
 *     (MENU::isRunning [0x1409006b0]) and a running story scene, so that "the game stopped running the field" is told apart from
 *     a menu or a cutscene.
 *   - the backend's draw counter (gfx_draws), printed as the confirmation: a loading screen draws a handful of 2D primitives.
 *
 * WHEN IT PRINTS (always on, no switch; a block at most every LOADW_QUIET_MS while the state lasts):
 *   A. a load request has been in the list, or the field has not run, for more than LOADW_UP_MS (2 s) while the game is in a world
 *      with no system menu and no story scene: a header line with how long, the field/menu/scene/draw state, then one line per
 *      pending request (name, state, age, bytes read, buffer, callback, argument) and one line per thread inside a read.
 *      This is the line the next phone run needs: it names what the loading screen waits for.
 *   B. after A, when the field runs again and the list is empty: one "gone after N s" line.
 *   C. a request in the list longer than LOADW_STUCK_MS (15 s) is named at once ("STUCK"), also while a menu or a scene is up.
 * Counters go to the exit report (kh_loadwatch_report).
 *
 * NOT KNOWN: which sprite the game draws as its loading icon.  The trigger is the game state the icon reports (a non-empty load
 * list / a field that does not run), not the icon itself; the draw count is printed as the confirmation. */
#include "khnmc_rt.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <unistd.h>

#define BG_HEAD    (GS_BASE+0x2a0d628ull)
#define PTAB       (GS_BASE+0x2b0d720ull)
#define MENU_RUN   (GS_BASE+0x9006b0ull)
#define NOW_WORLD  (GS_BASE+0x717008ull)

#define LOADW_UP_MS     2000ull
#define LOADW_QUIET_MS  5000ull
#define LOADW_STUCK_MS  15000ull
#define LOADW_MAXNODES  32

extern _Atomic u64 gfx_draws;
int kh_scene_pack_active(void);
void kh_route_field_parts(KCtx *g,u64 *field_cmds,int *windows,int *waiting);

/* ---- readers inside a file read (the loader thread and the port's own voice loader) ------------------------------------------- */
#define LOADW_READERS 8
typedef struct { int used; unsigned tid; u64 start_ns; char path[120]; } Reader;
static Reader readers[LOADW_READERS];
static pthread_mutex_t rm=PTHREAD_MUTEX_INITIALIZER;
static _Atomic u64 c_reads, c_read_ns_max;
static _Atomic int c_readers_now;

/* path is the guest pointer the read was given (rcx of 0x3f99e0 / 0x3f9850); it is copied byte by byte and never trusted */
void kh_loadwatch_read(KCtx *g,u64 path){
    (void)g;
    unsigned tid=(unsigned)pthread_self();
    u64 now=kh_host_ns();
    char name[120]; size_t k=0;
    if(path && GA_OK(path)){
        for(;k+1<sizeof name;k++){
            if(!GA_OK(path+k)) break;
            char c=(char)((const unsigned char*)((uintptr_t)(path+k)+gs_bias))[0];
            if(!c) break;
            name[k]=c;
        }
    }
    name[k]=0;
    if(!k) snprintf(name,sizeof name,"(no name)");
    pthread_mutex_lock(&rm);
    int slot=-1;
    for(int i=0;i<LOADW_READERS;i++) if(readers[i].used && readers[i].tid==tid){ slot=i; break; }
    for(int i=0;i<LOADW_READERS && slot<0;i++) if(!readers[i].used) slot=i;
    if(slot<0){ int oldest=0; for(int i=1;i<LOADW_READERS;i++) if(readers[i].start_ns<readers[oldest].start_ns) oldest=i; slot=oldest; }
    if(!readers[slot].used) atomic_fetch_add(&c_readers_now,1);
    readers[slot].used=1; readers[slot].tid=tid; readers[slot].start_ns=now;
    snprintf(readers[slot].path,sizeof readers[slot].path,"%s",name);
    pthread_mutex_unlock(&rm);
    atomic_fetch_add(&c_reads,1);
}
void kh_loadwatch_read_end(void){
    unsigned tid=(unsigned)pthread_self();
    pthread_mutex_lock(&rm);
    for(int i=0;i<LOADW_READERS;i++) if(readers[i].used && readers[i].tid==tid){
        u64 d=kh_host_ns()-readers[i].start_ns, m=atomic_load(&c_read_ns_max);
        while(d>m && !atomic_compare_exchange_weak(&c_read_ns_max,&m,d)){}
        readers[i].used=0; atomic_fetch_sub(&c_readers_now,1); break;
    }
    pthread_mutex_unlock(&rm);
}

/* ---- the request list ------------------------------------------------------------------------------------------------------- */
static int ok_range(u64 a,u64 n){ return GA_OK(a) && GA_OK(a+n-1); }
static u64 dq(u64 a){ u64 v; memcpy(&v,(void*)((uintptr_t)a+gs_bias),8); return v; }
static u32 dd(u64 a){ u32 v; memcpy(&v,(void*)((uintptr_t)a+gs_bias),4); return v; }
static u64 id_to_ptr(u32 id){
    if(!id) return 0;
    u32 v=id&0x7fffffffu; u64 base=dq(PTAB+8ull*(v>>25));
    if(base==~0ull) return 0;
    return (base&~(0x1ffffffull))|(u64)(v&0x1ffffffu);
}
static int node_ok(u64 p){ return ok_range(p,0x60); }
static void node_name(u64 p,char *out,size_t cap){
    if(!node_ok(p)){ snprintf(out,cap,"(unreadable)"); return; }
    snprintf(out,cap,"%.40s",(const char*)((uintptr_t)(p+8)+gs_bias));
    for(char *c=out;*c;c++) if((unsigned char)*c<0x20||(unsigned char)*c>0x7e) *c='?';
}
typedef struct { u64 node, first_ns; } Track;
static Track track[LOADW_MAXNODES]; static int ntrack;
static u64 tracked_first(u64 node,u64 now){
    for(int i=0;i<ntrack;i++) if(track[i].node==node) return track[i].first_ns;
    if(ntrack<LOADW_MAXNODES){ track[ntrack].node=node; track[ntrack].first_ns=now; ntrack++; }
    return now;
}
static u64 tracked_age(u64 node,u64 now){
    for(int i=0;i<ntrack;i++) if(track[i].node==node) return now>track[i].first_ns?now-track[i].first_ns:0;
    return 0;
}
static void tracked_prune(const u64 *alive,int n){
    int k=0;
    for(int i=0;i<ntrack;i++){
        int keep=0; for(int j=0;j<n;j++) if(alive[j]==track[i].node){ keep=1; break; }
        if(keep) track[k++]=track[i];
    }
    ntrack=k;
}

/* ---- the watch --------------------------------------------------------------------------------------------------------------- */
static int up, printed, quit_printed;
static u64 up_since_ns, up_since_frame, last_print_ns, last_stuck_ns;
static int stall_since_valid; static u64 stall_since_ns, stall_since_frame;
static _Atomic u64 c_episodes, c_reports, c_stuck, c_field_stall_frames;

/* ---- the report block (also used by the selftest) --------------------------------------------------------------------------- */
static u64 draw_mark; static u64 draw_mark_frame;
static void dump(FILE *f,KCtx *g,u64 now,u64 frame,u64 head,int n,int age_ns,int fc,int menu,int scene,int stuck,u64 up_frames){
    u64 draws=atomic_load_explicit(&gfx_draws,memory_order_relaxed);
    u64 dw=draws>=draw_mark?draws-draw_mark:0, dfl=frame>=draw_mark_frame?frame-draw_mark_frame:0;
    draw_mark=draws; draw_mark_frame=frame;
    char room[16]; snprintf(room,sizeof room,"%02x:%02x",rd8(g,NOW_WORLD),rd8(g,NOW_WORLD+1));
    fprintf(f,"kh: loadwatch: %s: %.1f s (%llu game frames) room=%s field=%s menu=%d scene=%d pending=%d draws=%llu over %llu game frames (%.1f per frame) list=%s\n",
            stuck?"STUCK load request (over 15 s)":"the loading state is up",(double)age_ns/1e9,(unsigned long long)up_frames,
            room,fc?"runs":"stopped",menu,scene,n,(unsigned long long)dw,(unsigned long long)dfl,dfl?(double)dw/(double)dfl:0.0,head?"not empty":"empty");
    u64 p=head; int k=0;
    while(p && k<LOADW_MAXNODES){
        if(!node_ok(p)){ fprintf(f,"kh: loadwatch:  request %d at %llx: NOT a readable node (the walk stops)\n",k,(unsigned long long)p); break; }
        char nm[64]; node_name(p,nm,sizeof nm);
        u32 st=dd(p+4), kind=dd(p+0x30);
        fprintf(f,"kh: loadwatch:  request %d: '%s' state=%u (%s) kind=%u age=%.1f s bytes=%llu buffer=%llx callback=%llx arg=%llx\n",
                k,nm,st,st==0?"pending, not picked up":st==1?"being read":st==2?"read, waiting for the completion task":"?",
                kind,(double)tracked_age(p,now)/1e9,(unsigned long long)dq(p+0x50),
                (unsigned long long)dq(p+0x38),(unsigned long long)dq(p+0x40),(unsigned long long)dq(p+0x48));
        p=id_to_ptr(dd(p)); k++;
    }
    pthread_mutex_lock(&rm);
    for(int i=0;i<LOADW_READERS;i++) if(readers[i].used)
        fprintf(f,"kh: loadwatch:  thread %u has been inside the read of '%s' for %.1f s\n",readers[i].tid,readers[i].path,(double)(now-readers[i].start_ns)/1e9);
    pthread_mutex_unlock(&rm);
    if(head && !n) fprintf(f,"kh: loadwatch:  (the list head %llx is not a readable node)\n",(unsigned long long)head);
    if(!head) fprintf(f,"kh: loadwatch:  (the load list is empty: the game waits for no file request; the field stall alone keeps this up)\n");
}

/* One game frame, on the game thread (the 0x105e10 hook, after the frame is done). */
void kh_loadwatch_frame(KCtx *g,u64 frame){
    u64 now=kh_host_ns();
    u64 head=rd64(g,BG_HEAD);
    u64 nodes[LOADW_MAXNODES]; int n=0;
    u64 p=head, oldest=0;
    while(p && n<LOADW_MAXNODES){
        if(!node_ok(p)) break;
        nodes[n++]=p;
        u64 t=tracked_first(p,now);
        if(!oldest || t<oldest) oldest=t;
        p=id_to_ptr(dd(p));
    }
    tracked_prune(nodes,n);

    u64 fc=0; int win=0,wait=0; kh_route_field_parts(g,&fc,&win,&wait);
    int world=rd8(g,NOW_WORLD)!=0xff;
    int menu=rd8(g,MENU_RUN)!=0;
    int scene=kh_scene_pack_active()!=0;
    /* "the game is not running the field": no field command this frame, in a world, no menu, no scene, no message window waiting */
    int stalled=world && !fc && !menu && !scene && !wait;
    if(stalled){ if(!stall_since_valid){ stall_since_valid=1; stall_since_ns=now; stall_since_frame=frame; } }
    else stall_since_valid=0;

    u64 list_age  = oldest && now>oldest ? now-oldest : 0;
    u64 stall_age = stall_since_valid && now>stall_since_ns ? now-stall_since_ns : 0;
    int list_up  = n>0 && list_age>LOADW_UP_MS*1000000ull;
    int field_up = stalled && stall_age>LOADW_UP_MS*1000000ull;
    int is_up = list_up || field_up;
    if(stalled) atomic_fetch_add(&c_field_stall_frames,1);

    if(is_up && !up){ up=1; printed=0; quit_printed=0; up_since_ns=now; up_since_frame=frame; atomic_fetch_add(&c_episodes,1); }
    if(up && !is_up && !menu && !scene && !quit_printed){
        fprintf(stderr,"kh: loadwatch: the loading state is gone after %.1f s (%llu game frames); field %s, load list %d\n",
                (double)(now-up_since_ns)/1e9,(unsigned long long)(frame-up_since_frame),fc?"runs":"does not run",n);
        quit_printed=1; up=0; printed=0;
    }
    if(!is_up && !menu && !scene){ up=0; }

    int stuck = list_age>LOADW_STUCK_MS*1000000ull && (!last_stuck_ns || now-last_stuck_ns>LOADW_QUIET_MS*1000000ull);
    if(stuck){ last_stuck_ns=now; atomic_fetch_add(&c_stuck,1); }

    if((is_up || stuck) && (stuck || !printed || now-last_print_ns>LOADW_QUIET_MS*1000000ull)){
        printed=1; last_print_ns=now; atomic_fetch_add(&c_reports,1);
        dump(stderr,g,now,frame,head,n,list_up?list_age:stall_age,fc,menu,scene,stuck,up?frame-up_since_frame:0);
    }
}

/* exit report, called with the other reports */
void kh_loadwatch_report(FILE *f){
    if(!atomic_load(&c_episodes) && !atomic_load(&c_reads)) return;
    fprintf(f,"kh: loadwatch: %llu loading-state episodes, %llu report lines, %llu STUCK lines, %llu field-stall game frames, %llu file reads by the loader (longest %llu ms)\n",
            (unsigned long long)atomic_load(&c_episodes),(unsigned long long)atomic_load(&c_reports),(unsigned long long)atomic_load(&c_stuck),
            (unsigned long long)atomic_load(&c_field_stall_frames),(unsigned long long)atomic_load(&c_reads),(unsigned long long)(atomic_load(&c_read_ns_max)/1000000));
}

/* =============================================================================================================================
 * selftest: a synthetic request list in guest memory (two nodes, ids through the object-id table), one recorded read; the report
 * is written to a temporary file and read back, so the test checks the words a phone run would show.  Everything the test writes
 * (the id-table slots it uses, the list head) is saved and restored.
 * ============================================================================================================================= */
int kh_loadwatch_selftest(KCtx *g){
    int checks=0,fails=0;
#define LW(c) do{ checks++; if(!(c)){ fails++; fprintf(stderr,"loadwatch selftest FAIL: %s (line %d)\n",#c,__LINE__); } }while(0)
    u64 sv_head=rd64(g,BG_HEAD);
    u64 sv_tab[64]; int slot=-1;
    for(int i=0;i<64;i++){ sv_tab[i]=dq(PTAB+8ull*i); if(slot<0 && sv_tab[i]==~0ull) slot=i; }
    if(slot<0) slot=60;
    u64 region=ga_pages(0x4000000);
    LW(region!=0);
    if(region){
        u64 base=(region+0x1ffffffull)&~0x1ffffffull; if(base+0x2000000ull>region+0x4000000ull) base=region&~0x1ffffffull;
        u64 A=base+0x1000, B=base+0x2000;
        memset(hp(g,A),0,0x60); memset(hp(g,B),0,0x60);
        u32 idA=(u32)(((u64)slot<<25)|(A&0x1ffffffull)), idB=(u32)(((u64)slot<<25)|(B&0x1ffffffull));
        snprintf((char*)hp(g,A+8),40,"map/bb12.map");  wr32(g,A,idB); wr32(g,A+4,1); wr32(g,A+0x30,4);
        wr64(g,A+0x50,1234); wr64(g,A+0x38,0x111); wr64(g,A+0x40,0x222); wr64(g,A+0x48,0x333);
        snprintf((char*)hp(g,B+8),40,"obj/P_EX100.mdlx"); wr32(g,B,0); wr32(g,B+4,2); wr32(g,B+0x30,1); wr64(g,B+0x50,77);
        wr64(g,PTAB+8ull*(u64)slot,base);
        wr64(g,BG_HEAD,A);
        u64 now=kh_host_ns();
        ntrack=0; tracked_first(A,now-3000000000ull); tracked_first(B,now-1000000000ull);
        u64 name=ga_strdup("obj/P_EX100.mdlx");
        kh_loadwatch_read(g,name);
        char dir[KH_TMP_MAX],path[KH_TMP_MAX+64];
        kh_tmp_path(dir,sizeof dir,"khnmc-loadwatch-XXXXXX");
        int ok=mkdtemp(dir)!=NULL;
        LW(ok);
        if(ok){
            snprintf(path,sizeof path,"%s/report.txt",dir);
            FILE *o=fopen(path,"wb");
            LW(o!=NULL);
            if(o){
                dump(o,g,now,100,A,2,3000000000ull,0,0,0,0,10);
                dump(o,g,now,101,0,0,0,1,0,0,0,10);
                fclose(o);
                FILE *r=fopen(path,"rb"); LW(r!=NULL);
                if(r){
                    static char text[8192]; size_t n=fread(text,1,sizeof text-1,r); text[n]=0; fclose(r);
                    LW(strstr(text,"pending=2")!=NULL);
                    LW(strstr(text,"request 0: 'map/bb12.map' state=1 (being read) kind=4 age=3.0 s bytes=1234 buffer=111 callback=222 arg=333")!=NULL);
                    LW(strstr(text,"request 1: 'obj/P_EX100.mdlx' state=2 (read, waiting for the completion task)")!=NULL);
                    LW(strstr(text,"has been inside the read of 'obj/P_EX100.mdlx'")!=NULL);
                    LW(strstr(text,"(the load list is empty: the game waits for no file request")!=NULL);
                    LW(strstr(text,"field=runs")!=NULL);
                }
            }
            kh_loadwatch_read_end();
            unlink(path); rmdir(dir);
        }
        ga_free(name); ntrack=0;
        wr64(g,PTAB+8ull*(u64)slot,sv_tab[slot]);
        wr64(g,BG_HEAD,sv_head);
        ga_pages_free(region,0x4000000);
    }
    fprintf(stderr,"kh: loadwatch selftest: %d checks, %d failures\n",checks,fails);
#undef LW
    return fails;
}
