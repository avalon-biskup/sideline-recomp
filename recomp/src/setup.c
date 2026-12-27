// Shared by the three systems' entry points: settings.ini, and the setup step a launcher can run without a window.
#include "rt.h"
#include "import.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
extern char data_dir[];
static int in(int v,int lo,int hi,int d){ return v<lo||v>hi?d:v; }
void cfg_load(const char*ini){
  FILE*f=fopen(ini,"r"); char l[256],k[32],t[64]; int v; if(!f) return;
  while(fgets(l,sizeof l,f)){ if(sscanf(l," %31[^= \t;#[] = %63[^\r\n;#]",k,t)!=2||map_read(k,t)||sscanf(t,"%d",&v)!=1) continue;
    if(!strcmp(k,"aspect")) cfg.aspect=in(v,0,2,2); else if(!strcmp(k,"fullscreen")) cfg.fullscreen=v!=0; else if(!strcmp(k,"smooth")) cfg.smooth=v!=0; else if(!strcmp(k,"music")) cfg.music_vol=in(v,0,100,90);
    else if(!strcmp(k,"sfx")) cfg.sfx_vol=in(v,0,100,100); else if(!strcmp(k,"pad1")) cfg.pad[0]=v; else if(!strcmp(k,"pad2")) cfg.pad[1]=v; }
  fclose(f); }
void cfg_save(const char*ini){
  FILE*f=fopen(ini,"w"); if(!f) return;
  fprintf(f,"[SideLine]\naspect=%d\nfullscreen=%d\nsmooth=%d\nmusic=%d\nsfx=%d\npad1=%d\npad2=%d\n",cfg.aspect,cfg.fullscreen,cfg.smooth,cfg.music_vol,cfg.sfx_vol,cfg.pad[0],cfg.pad[1]);
  for(int p=0;p<2;p++) for(int a=0;a<NACT;a++){ char k[16],t[64]; map_key(p,a,k); map_write(p,a,t); fprintf(f,"%s=%s\n",k,t); }
  fclose(f); }

// --prepare [--game <path>]: imports the game, with "progress 0.4 Text" lines on stdout (RecompLauncher's setup step).
// Without a path it only checks that an earlier import is still good. Returns the exit code, or -1 without --prepare.
int setup_run(int argc,char**argv){
  int on=0; const char*src=0; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--prepare")) on=1; else if(!strncmp(argv[i],"--game=",7)) src=argv[i]+7; else if(!strcmp(argv[i],"--game")&&i+1<argc) src=argv[++i]; }
  if(!on) return -1;
  setvbuf(stdout,0,_IONBF,0); if(src&&!*src) src=0;
  import_clean(data_dir); if(import_ready(data_dir)&&import_current(src,data_dir)){ printf("progress 1 Already built\n"); return 0; }
  if(!src){ printf("The game's files aren't here yet. Choose your copy of SideLine to set it up.\n"); return 1; }
  const char*e=""; int last=-1,s; if(!import_start(src,data_dir)){ printf("Couldn't start the import.\n"); return 1; }
  while((s=import_state(&e))==1){ int p=import_percent; if(p!=last) printf("progress %.2f Importing the game and its music\n",(last=p)/100.); usleep(100000); }
  if(s==3){ if(import_wrong_copy) printf("wrong-input game %s\n",e); else printf("%s\n",e); return 1; }
  printf("progress 1 %s\n",import_has_music(data_dir)?"Ready to play":"Ready to play, without music: it wasn't in the files you chose"); return 0; }
