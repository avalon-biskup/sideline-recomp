#pragma once
#include "cpu.h"
#include <stdio.h>
#include <stdlib.h>
// config chosen by the launcher
typedef struct { int aspect; /*0=4:3 1=16:10 2=16:9*/ int fullscreen; int smooth; int music_vol; int sfx_vol; int pad[2]; /*per player: 0=any -1=none, else a maker and model*/ unsigned map[2][5]; /*per player and action: controller buttons, 0=the usual ones*/ } Config;
extern Config cfg;
extern int ws_w,ws_show; void ws_init(void); u8*ws_buf(int i);
u64 now_us(void);
// video.c
void video_open(void); void video_present(void); void video_poll(CPU*c);
void vga_setmode(int m); void vga_text_out(int ch); u32 vga_port_in(u32 p); void vga_port_out(u32 p,u32 v);
extern int vga_mode; extern u32 vesa_start;
void pad_rumble(int player,int lo,int hi,int ms);
typedef struct{ int id; char name[64]; } PadInfo;
int pad_open(void); int pad_list(PadInfo*l,int max); void pad_shut(void);   // for the launchers: the connected controllers
int kbd_next(void);        // next scancode byte or -1
extern u64 vsync_period;
// audio.m
void audio_open(void); void audio_close(void);
void cd_play(u32 lba,u32 count); void cd_stop(void); void cd_resume(void); int cd_busy(void); u32 cd_pos(void);
extern const u32 cd_start[]; extern const int cd_tracks; extern const u32 cd_leadout;
void snd_init(void);
extern char data_dir[1024],save_dir[1024],mp3_dir[1024],res_dir[1024];   // res_dir: what ships with the app
int launcher_run(void);
void fatal(const char*fmt,...);
void cfg_load(const char*ini); void cfg_save(const char*ini); int setup_run(int argc,char**argv);   // setup.c
// buttons.c: what the controller buttons do, per player
enum{ A_FIRE,A_CHANGE,A_BOMB,A_START,A_BACK,NACT }; extern const char*const act_name[NACT];
u32 map_get(int p,int a); void map_set(int p,int a,int bit); void map_reset(int p); void map_label(int p,int a,char*o,int n);
void map_key(int p,int a,char*o); void map_write(int p,int a,char*o); int map_read(const char*key,const char*v); int map_bit(const char*s,int n);
u32 pad_held(void*controller); int pad_model(int j); int pad_there(int p); void pad_listen(int p); int pad_heard(void); void pad_unlisten(void);
