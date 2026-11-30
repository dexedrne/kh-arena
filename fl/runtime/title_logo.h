#pragma once
#include <stddef.h>
#define KH_TITLE_LAYOUT "menu/us/title.2ld"
/* Preserve the three existing saved screen IDs. Friends uses the extended layout. */
enum { KH_TITLE_ROXAS, KH_TITLE_XION, KH_TITLE_AXEL, KH_TITLE_FRIENDS, KH_TITLE_SCREENS };
#define KH_TITLE_SCREENS_GEOMETRY 79092   /* byte of b"T90G" in the screens layout (tools/pack_title_screens.py) */
/* Boot intro (2026-11-23): the screens layout also carries each screen's three hooded-figure line-art sketch layers (title.2ld
 * texture slots 3, 5, 6, shown zoomed before the title).  Nine extra slots follow the 17 native ones: slot 17+3*screen+k is sketch
 * k (0 -> -3, 1 -> -5, 2 -> -6) of screen 0/1/2 (roxas/xion/axel), served from that screen's pack remastered/menu/us/title.2ld/-N.png
 * (Roxas: the rmc overlay of the tree) like the picture (slot 4). */
#define KH_TITLE_SKETCHES 9
#define KH_TITLE_SKETCH_BASE 17
#define KH_TITLE_TEXTURES (17+KH_TITLE_SKETCHES)
int kh_title_variant(int *picture);
void kh_title_logo_path(int id,const char *suffix,char *host,size_t cap);
int kh_title_screen(void);                     /* the screen shown now: the setting, Roxas when its pack is missing */
int kh_title_screen_available(int screen);     /* its picture is present (Roxas: always) */
int kh_title_screen_picture(int screen,char *host,size_t cap);   /* the host file of its picture slot (0 = the tree's own) */
int kh_title_screen_sketch(int screen,int slot,char *host,size_t cap);  /* the host file of its boot sketch slot 3/5/6 (0 = the tree's own) */
int kh_title_screen_next(int screen);          /* the next available screen after `screen` (wraps; Roxas at least) */
int kh_title_screen_step(int screen,int forward); /* the next / previous available screen (wraps; Roxas at least) */
int kh_title_screen_stored(void);              /* the setting as stored (invalid -> Roxas), without the pack fallback */
const char *kh_title_screen_name(int screen);

int kh_title_layout_rows(void);
int kh_title_has_extras(void);
int kh_title_preview_set(const char *name);
