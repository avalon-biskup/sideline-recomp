// Linux entry point: launcher window drawn with SDL (mouse, keyboard or controller), then the recompiled game.
#include "rt.h"
#include <SDL.h>
#include <unistd.h>
#include <sys/stat.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>
Config cfg={2,0,0,90,100,0};
char data_dir[1024],save_dir[1024],mp3_dir[1024]; extern int trace; void rt_start(void);
static char ini[1100];
void show_fatal(const char*m){ if(!getenv("SL_CONSOLE")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"SideLine stopped",m,0); }
static int clampi(int v,int lo,int hi,int d){ return v<lo||v>hi?d:v; }
static void load_cfg(void){ FILE*f=fopen(ini,"r"); char k[32]; int v; if(f){ while(fscanf(f," %31[^=]=%d",k,&v)==2){ if(!strcmp(k,"aspect"))cfg.aspect=v; else if(!strcmp(k,"fullscreen"))cfg.fullscreen=v!=0; else if(!strcmp(k,"smooth"))cfg.smooth=v!=0; else if(!strcmp(k,"music"))cfg.music_vol=v; else if(!strcmp(k,"sfx"))cfg.sfx_vol=v; } fclose(f); }
  cfg.aspect=clampi(cfg.aspect,0,2,2); cfg.music_vol=clampi(cfg.music_vol,0,100,90); cfg.sfx_vol=clampi(cfg.sfx_vol,0,100,100); }
static void save_cfg(void){ FILE*f=fopen(ini,"w"); if(!f) return; fprintf(f,"aspect=%d\nfullscreen=%d\nsmooth=%d\nmusic=%d\nsfx=%d\n",cfg.aspect,cfg.fullscreen,cfg.smooth,cfg.music_vol,cfg.sfx_vol); fclose(f); }
// ---- launcher
#define LW 520
#define LH 490
static SDL_Renderer*rn; static float sc=1;
typedef struct{ stbtt_bakedchar g[96]; SDL_Texture*t; float px,asc; }Font; static Font fr,fb,fs;
static u8*slurp(const char*n){ char p[1100]; snprintf(p,sizeof p,"%s/%s",data_dir,n); FILE*f=fopen(p,"rb"); if(!f) return 0; fseek(f,0,SEEK_END); long k=ftell(f); rewind(f); u8*d=malloc(k); if(fread(d,1,k,f)!=(size_t)k){ free(d); d=0; } fclose(f); return d; }
static void font(Font*f,const char*n,float px){ u8*d=slurp(n); if(!d) return; int S=512; f->px=px; u8*a=0; for(;;S*=2){ a=realloc(a,S*S); if(stbtt_BakeFontBitmap(d,0,px*sc,a,S,S,32,96,f->g)>0||S>=4096) break; }
  stbtt_fontinfo fi; int as,de,lg; stbtt_InitFont(&fi,d,0); stbtt_GetFontVMetrics(&fi,&as,&de,&lg); f->asc=as*stbtt_ScaleForPixelHeight(&fi,px*sc);
  u32*c=malloc(S*S*4); for(int i=0;i<S*S;i++) c[i]=0xffffff|(u32)a[i]<<24; if(f->t) SDL_DestroyTexture(f->t); f->t=SDL_CreateTexture(rn,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,S,S); SDL_SetTextureBlendMode(f->t,SDL_BLENDMODE_BLEND); SDL_UpdateTexture(f->t,0,c,S*4); free(c); free(a); free(d); }
static float textw(Font*f,const char*s){ float w=0; for(;*s;s++) if(*s>=32&&*s<127) w+=f->g[*s-32].xadvance; return w/sc; }
static void text(Font*f,const char*s,float x,float y,u32 col){ if(!f->t) return; SDL_SetTextureColorMod(f->t,col>>16&255,col>>8&255,col&255); float px=x*sc,py=(float)(int)(y*sc+f->asc);
  for(;*s;s++){ if(*s<32||*s>126) continue; stbtt_bakedchar*g=&f->g[*s-32]; SDL_Rect a={g->x0,g->y0,g->x1-g->x0,g->y1-g->y0}; SDL_FRect b={(float)(int)(px+g->xoff+.5f),(float)(int)(py+g->yoff+.5f),a.w,a.h}; SDL_RenderCopyF(rn,f->t,&a,&b); px+=g->xadvance; } }
static void box(float x,float y,float w,float h,u32 c){ SDL_SetRenderDrawColor(rn,c>>16&255,c>>8&255,c&255,255); SDL_FRect r={x*sc,y*sc,w*sc,h*sc}; SDL_RenderFillRectF(rn,&r); }
static void ctext(Font*f,const char*s,SDL_FRect r,u32 c){ text(f,s,r.x+(r.w-textw(f,s))/2,r.y+(r.h-f->px)/2,c); }
enum{ I_43,I_1610,I_169,I_FS,I_SM,I_MV,I_SV,I_QUIT,I_PLAY,NI };
static const SDL_FRect it[NI]={{150,196,112,28},{266,196,112,28},{382,196,114,28},{150,238,124,24},{290,238,160,24},{150,276,346,24},{150,312,346,24},{290,442,96,32},{392,442,108,32}};
static const char*const nm[NI]={"4:3  Original","16:10  Wide","16:9  Wide","Full screen","Smooth scaling","","","Quit","Play"};
#define ACC 0x2f7fd6
static void draw(SDL_Texture*ban,int bw,int bh,int foc,int hov){
  box(0,0,LW,LH,0x1d2025); box(0,0,LW,170,0); if(ban){ float h=170,w=bw*h/bh; if(w>LW){ w=LW; h=bh*w/bw; } SDL_FRect r={(LW-w)/2*sc,(170-h)/2*sc,w*sc,h*sc}; SDL_RenderCopyF(rn,ban,0,&r); }
  static const char*const l[]={"Aspect ratio","Display","Music volume","Effects volume"}; static const int ly[]={202,242,280,316}; for(int i=0;i<4;i++) text(&fb,l[i],24,ly[i],0xf0f2f5);
  for(int i=0;i<NI;i++){ SDL_FRect r=it[i]; int h=hov==i;
    if(foc==i) box(r.x-2,r.y-2,r.w+4,r.h+4,0x8fc1ff);
    if(i<=I_169||i>=I_QUIT){ int on=i<=I_169?cfg.aspect==i:i==I_PLAY; box(r.x,r.y,r.w,r.h,on?(h?0x3f8fe6:ACC):(h?0x454a53:0x363a42)); ctext(&fr,nm[i],r,0xffffff); }
    else if(i<=I_SM){ if(foc==i) box(r.x,r.y,r.w,r.h,0x1d2025); int on=i==I_FS?cfg.fullscreen:cfg.smooth; box(r.x+4,r.y+4,16,16,on?ACC:(h?0x545a65:0x454a53)); if(on) box(r.x+8,r.y+8,8,8,0xffffff); text(&fr,nm[i],r.x+28,r.y+(r.h-fr.px)/2,0xe4e7eb); }
    else { box(r.x,r.y,r.w,r.h,0x1d2025); int v=i==I_MV?cfg.music_vol:cfg.sfx_vol; float w=r.w-44,x=r.x+4; box(x,r.y+10,w,4,0x454a53); box(x,r.y+10,w*v/100,4,ACC); box(x+w*v/100-5,r.y+4,10,16,h?0xffffff:0xdfe3e8); char b[8]; snprintf(b,8,"%d",v); text(&fr,b,r.x+r.w-32,r.y+(r.h-fr.px)/2,0xe4e7eb); } }
  static const char*const hint[]={"Player 1: arrows, Space/Z fire, X change, C bomb.","Player 2: W A S D, left Ctrl / Alt / Shift.","Enter starts or joins, Esc goes back. Alt+Enter toggles full screen.","Game controllers work too, here and in the game."};
  for(int i=0;i<4;i++) text(&fs,hint[i],24,352+i*18,0x9aa1ab); }
static int hit(float x,float y){ for(int i=0;i<NI;i++) if(x>=it[i].x&&x<it[i].x+it[i].w&&y>=it[i].y&&y<it[i].y+it[i].h) return i; return -1; }
static void setvol(int i,float x){ int v=(int)((x-it[i].x-4)/(it[i].w-44)*100+.5f); v=v<0?0:v>100?100:v; if(i==I_MV)cfg.music_vol=v; else cfg.sfx_vol=v; }
int launcher_run(void){
  load_cfg(); SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1"); SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED,"0"); if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)) fatal("SDL: %s",SDL_GetError());
  SDL_Window*w=SDL_CreateWindow("SideLine",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,LW,LH,SDL_WINDOW_ALLOW_HIGHDPI); rn=w?SDL_CreateRenderer(w,-1,SDL_RENDERER_PRESENTVSYNC):0; if(!rn&&w) rn=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE); if(!rn) fatal("SDL: %s",SDL_GetError());
  char p[1100]; snprintf(p,sizeof p,"%s/banner.bmp",data_dir); SDL_Surface*s=SDL_LoadBMP(p); SDL_Texture*ban=0; int bw=1,bh=1; if(s){ bw=s->w; bh=s->h; ban=SDL_CreateTextureFromSurface(rn,s); SDL_FreeSurface(s); }
  SDL_GameController*gc[4]={0}; int foc=I_PLAY,hov=-1,drag=-1,res=-1; float last=0; u32 t0=SDL_GetTicks();
  while(res<0){ int ow,oh; SDL_GetRendererOutputSize(rn,&ow,&oh); sc=(float)ow/LW; if(sc!=last){ last=sc; font(&fr,"ui.ttf",15); font(&fb,"ui-bold.ttf",15); font(&fs,"ui.ttf",13); }
    draw(ban,bw,bh,foc,hov);
    if(getenv("SL_LSHOT")&&SDL_GetTicks()-t0>300){ SDL_Surface*c=SDL_CreateRGBSurfaceWithFormat(0,ow,oh,32,SDL_PIXELFORMAT_ARGB8888); SDL_RenderReadPixels(rn,0,SDL_PIXELFORMAT_ARGB8888,c->pixels,c->pitch); SDL_SaveBMP(c,getenv("SL_LSHOT")); SDL_FreeSurface(c); unsetenv("SL_LSHOT"); }
    SDL_RenderPresent(rn); if(getenv("SL_AUTOPLAY")&&SDL_GetTicks()-t0>1000) res=1;
    SDL_Event e; if(!SDL_WaitEventTimeout(&e,50)) continue;
    do{ int act=0,dx=0,dy=0;
      switch(e.type){
      case SDL_QUIT: res=0; break;
      case SDL_MOUSEMOTION: hov=hit(e.motion.x,e.motion.y); if(drag>=0) setvol(drag,e.motion.x); break;
      case SDL_MOUSEBUTTONDOWN: if(e.button.button==1){ int h=hit(e.button.x,e.button.y); if(h==I_MV||h==I_SV){ foc=drag=h; setvol(h,e.button.x); } else if(h>=0){ foc=h; act=1; } } break;
      case SDL_MOUSEBUTTONUP: drag=-1; break;
      case SDL_KEYDOWN: switch(e.key.keysym.sym){ case SDLK_ESCAPE: res=0; break; case SDLK_RETURN: case SDLK_KP_ENTER: if(!e.key.repeat&&!(e.key.keysym.mod&KMOD_ALT)) res=foc==I_QUIT?0:1; break; case SDLK_SPACE: act=1; break; case SDLK_TAB: foc=(foc+(e.key.keysym.mod&KMOD_SHIFT?NI-1:1))%NI; break;
        case SDLK_LEFT: dx=-1; break; case SDLK_RIGHT: dx=1; break; case SDLK_UP: dy=-1; break; case SDLK_DOWN: dy=1; break; } break;
      case SDL_CONTROLLERDEVICEADDED: for(int i=0;i<4;i++) if(!gc[i]){ gc[i]=SDL_GameControllerOpen(e.cdevice.which); break; } break;
      case SDL_CONTROLLERBUTTONDOWN: switch(e.cbutton.button){ case SDL_CONTROLLER_BUTTON_A: act=1; break; case SDL_CONTROLLER_BUTTON_START: res=1; break; case SDL_CONTROLLER_BUTTON_B: res=0; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: dx=-1; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: dx=1; break; case SDL_CONTROLLER_BUTTON_DPAD_UP: dy=-1; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: dy=1; break; } break; }
      if(dx){ if(foc==I_MV||foc==I_SV){ int*v=foc==I_MV?&cfg.music_vol:&cfg.sfx_vol; *v+=dx*5; *v=*v<0?0:*v>100?100:*v; } else if(foc+dx>=0&&foc+dx<NI&&it[foc+dx].y==it[foc].y) foc+=dx; }
      if(dy){ static const u8 row[NI]={0,0,0,1,1,2,3,4,4},first[5]={I_43,I_FS,I_MV,I_SV,I_PLAY}; int r=row[foc]+dy; if(r>=0&&r<5) foc=r==0?I_43+cfg.aspect:first[r]; }
      if(act){ if(foc<=I_169) cfg.aspect=foc; else if(foc==I_FS) cfg.fullscreen^=1; else if(foc==I_SM) cfg.smooth^=1; else if(foc==I_QUIT) res=0; else if(foc==I_PLAY) res=1; }
    } while(SDL_PollEvent(&e)); }
  if(res) save_cfg(); for(int i=0;i<4;i++) if(gc[i]) SDL_GameControllerClose(gc[i]); SDL_DestroyRenderer(rn); SDL_DestroyWindow(w); SDL_QuitSubSystem(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER); return res; }
static void mkdirs(char*p){ for(char*q=p+1;*q;q++) if(*q=='/'){ *q=0; mkdir(p,0755); *q='/'; } mkdir(p,0755); }
int main(int argc,char**argv){
  char e[1000]; ssize_t n=readlink("/proc/self/exe",e,sizeof e-1); e[n>0?n:0]=0; char*b=strrchr(e,'/'); if(b)*b=0;
  const char*dd=getenv("SL_DATA"); if(dd) snprintf(data_dir,1024,"%s",dd); else snprintf(data_dir,1024,"%s/../share/sideline",e); snprintf(mp3_dir,1024,"%s/music",data_dir);
  const char*sd=getenv("SL_SAVE"),*xd=getenv("XDG_DATA_HOME"),*hm=getenv("HOME"); if(sd) snprintf(save_dir,1024,"%s",sd); else if(xd&&*xd=='/') snprintf(save_dir,1024,"%s/SideLine",xd); else snprintf(save_dir,1024,"%s/.local/share/SideLine",hm?hm:"."); mkdirs(save_dir);
  snprintf(ini,sizeof ini,"%s/settings.ini",save_dir);
  if(!getenv("SL_CONSOLE")){ char lg[1100]; snprintf(lg,sizeof lg,"%s/sideline.log",save_dir); if(!freopen(lg,"w",stderr)) freopen("/dev/null","w",stderr); setvbuf(stderr,0,_IONBF,0); }
  SDL_SetHint(SDL_HINT_APP_NAME,"SideLine"); setenv("SDL_VIDEO_WAYLAND_WMCLASS","sideline",0); setenv("SDL_VIDEO_X11_WMCLASS","sideline",0);
  if(getenv("SL_TRACE")) trace=atoi(getenv("SL_TRACE")); int asp=-1; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--aspect")&&i+1<argc){ const char*a=argv[++i]; asp=!strcmp(a,"16:9")?2:!strcmp(a,"16:10")?1:0; } else if(!strcmp(argv[i],"--fullscreen")) cfg.fullscreen=1; }
  if(asp>=0){ int f=cfg.fullscreen; load_cfg(); cfg.aspect=asp; cfg.fullscreen=f; } else if(!launcher_run()) return 0;
  video_open(); audio_open(); atexit(audio_close); rt_start(); return 0; }
