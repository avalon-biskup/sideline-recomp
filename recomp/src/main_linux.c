// Linux entry point: launcher window drawn with SDL (mouse, keyboard or controller), then the recompiled game.
#include "rt.h"
#include "import.h"
#include <dlfcn.h>
#include <pthread.h>
#include <SDL.h>
#include <unistd.h>
#include <sys/stat.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>
Config cfg={2,0,0,90,100,{0,0}};
char data_dir[1024],save_dir[1024],mp3_dir[1024],res_dir[1024]; extern int trace; void rt_start(void);
static char ini[1100];
void show_fatal(const char*m){ if(!getenv("SL_CONSOLE")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"SideLine stopped",m,0); }
static int clampi(int v,int lo,int hi,int d){ return v<lo||v>hi?d:v; }
static void load_cfg(void){ FILE*f=fopen(ini,"r"); char k[32]; int v; if(f){ while(fscanf(f," %31[^=]=%d",k,&v)==2){ if(!strcmp(k,"aspect"))cfg.aspect=v; else if(!strcmp(k,"fullscreen"))cfg.fullscreen=v!=0; else if(!strcmp(k,"smooth"))cfg.smooth=v!=0; else if(!strcmp(k,"music"))cfg.music_vol=v; else if(!strcmp(k,"sfx"))cfg.sfx_vol=v; else if(!strcmp(k,"pad1"))cfg.pad[0]=v; else if(!strcmp(k,"pad2"))cfg.pad[1]=v; } fclose(f); }
  cfg.aspect=clampi(cfg.aspect,0,2,2); cfg.music_vol=clampi(cfg.music_vol,0,100,90); cfg.sfx_vol=clampi(cfg.sfx_vol,0,100,100); }
static void save_cfg(void){ FILE*f=fopen(ini,"w"); if(!f) return; fprintf(f,"aspect=%d\nfullscreen=%d\nsmooth=%d\nmusic=%d\nsfx=%d\npad1=%d\npad2=%d\n",cfg.aspect,cfg.fullscreen,cfg.smooth,cfg.music_vol,cfg.sfx_vol,cfg.pad[0],cfg.pad[1]); fclose(f); }
// ---- launcher
#define LW 520
#define LH 584
static SDL_Renderer*rn; static float sc=1;
typedef struct{ stbtt_bakedchar g[96]; SDL_Texture*t; float px,asc; }Font; static Font fr,fb,fs;
static u8*slurp(const char*n){ char p[1100]; snprintf(p,sizeof p,"%s/%s",res_dir,n); FILE*f=fopen(p,"rb"); if(!f) return 0; fseek(f,0,SEEK_END); long k=ftell(f); rewind(f); u8*d=malloc(k); if(fread(d,1,k,f)!=(size_t)k){ free(d); d=0; } fclose(f); return d; }
static void font(Font*f,const char*n,float px){ u8*d=slurp(n); if(!d) return; int S=512; f->px=px; u8*a=0; for(;;S*=2){ a=realloc(a,S*S); if(stbtt_BakeFontBitmap(d,0,px*sc,a,S,S,32,96,f->g)>0||S>=4096) break; }
  stbtt_fontinfo fi; int as,de,lg; stbtt_InitFont(&fi,d,0); stbtt_GetFontVMetrics(&fi,&as,&de,&lg); f->asc=as*stbtt_ScaleForPixelHeight(&fi,px*sc);
  u32*c=malloc(S*S*4); for(int i=0;i<S*S;i++) c[i]=0xffffff|(u32)a[i]<<24; if(f->t) SDL_DestroyTexture(f->t); f->t=SDL_CreateTexture(rn,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,S,S); SDL_SetTextureBlendMode(f->t,SDL_BLENDMODE_BLEND); SDL_UpdateTexture(f->t,0,c,S*4); free(c); free(a); free(d); }
static float textw(Font*f,const char*s){ float w=0; for(;*s;s++) if(*s>=32&&*s<127) w+=f->g[*s-32].xadvance; return w/sc; }
static void text(Font*f,const char*s,float x,float y,u32 col){ if(!f->t) return; SDL_SetTextureColorMod(f->t,col>>16&255,col>>8&255,col&255); float px=x*sc,py=(float)(int)(y*sc+f->asc);
  for(;*s;s++){ if(*s<32||*s>126) continue; stbtt_bakedchar*g=&f->g[*s-32]; SDL_Rect a={g->x0,g->y0,g->x1-g->x0,g->y1-g->y0}; SDL_FRect b={(float)(int)(px+g->xoff+.5f),(float)(int)(py+g->yoff+.5f),a.w,a.h}; SDL_RenderCopyF(rn,f->t,&a,&b); px+=g->xadvance; } }
static void box(float x,float y,float w,float h,u32 c){ SDL_SetRenderDrawColor(rn,c>>16&255,c>>8&255,c&255,255); SDL_FRect r={x*sc,y*sc,w*sc,h*sc}; SDL_RenderFillRectF(rn,&r); }
static void ctext(Font*f,const char*s,SDL_FRect r,u32 c){ text(f,s,r.x+(r.w-textw(f,s))/2,r.y+(r.h-f->px)/2,c); }

// ---- choosing the game files: the desktop's own dialog through its portal, else zenity or kdialog
typedef struct{ void*d1,*d2; u32 d3; int d4; int p; void*pad[8]; }DIter;   // DBusMessageIter, opaque
static void*dl; static void*sym(const char*n){ return dl?dlsym(dl,n):0; }
static int portal(int folder,char*out,int n){ // 1 chosen, 0 cancelled, -1 not available
  if(!dl) dl=dlopen("libdbus-1.so.3",RTLD_NOW); if(!dl) return -1;
#define F(ret,name,...) ret(*name)(__VA_ARGS__)=sym("dbus_" #name); if(!name) return -1;
  F(void*,bus_get_private,int,void*) F(void,connection_set_exit_on_disconnect,void*,u32) F(void*,message_new_method_call,const char*,const char*,const char*,const char*) F(void,message_iter_init_append,void*,DIter*) F(u32,message_iter_append_basic,DIter*,int,const void*)
  F(u32,message_iter_open_container,DIter*,int,const char*,DIter*) F(u32,message_iter_close_container,DIter*,DIter*) F(void*,connection_send_with_reply_and_block,void*,void*,int,void*) F(void,bus_add_match,void*,const char*,void*)
  F(u32,connection_read_write,void*,int) F(void*,connection_pop_message,void*) F(u32,message_is_signal,void*,const char*,const char*) F(u32,message_iter_init,void*,DIter*) F(u32,message_iter_next,DIter*) F(int,message_iter_get_arg_type,DIter*) F(void,message_iter_get_basic,DIter*,void*)
  F(void,message_iter_recurse,DIter*,DIter*) F(void,message_unref,void*) F(void,connection_close,void*) F(void,connection_unref,void*) F(const char*,message_get_path,void*)
  void*c=bus_get_private(0,0); if(!c) return -1; connection_set_exit_on_disconnect(c,0); int res=-1;
  bus_add_match(c,"type='signal',interface='org.freedesktop.portal.Request',member='Response'",0);
  void*m=message_new_method_call("org.freedesktop.portal.Desktop","/org/freedesktop/portal/desktop","org.freedesktop.portal.FileChooser","OpenFile");
  DIter a,d,e,v; const char*parent="",*title=folder?"Choose the folder that holds SideLine":"Choose SideLine: a zip or a CD image",*key="directory"; u32 yes=1;
  message_iter_init_append(m,&a); message_iter_append_basic(&a,'s',&parent); message_iter_append_basic(&a,'s',&title); message_iter_open_container(&a,'a',"{sv}",&d);
  if(folder){ message_iter_open_container(&d,'e',0,&e); message_iter_append_basic(&e,'s',&key); message_iter_open_container(&e,'v',"b",&v); message_iter_append_basic(&v,'b',&yes); message_iter_close_container(&e,&v); message_iter_close_container(&d,&e); }
  message_iter_close_container(&a,&d); void*r=connection_send_with_reply_and_block(c,m,10000,0); message_unref(m);
  if(r){ const char*h=0; char want[300]=""; if(message_iter_init(r,&a)&&message_iter_get_arg_type(&a)=='o'){ message_iter_get_basic(&a,&h); snprintf(want,sizeof want,"%s",h); } message_unref(r);
    for(int go=*want!=0;go&&connection_read_write(c,500);) while(go&&(m=connection_pop_message(c))){ const char*p=message_get_path(m); if(message_is_signal(m,"org.freedesktop.portal.Request","Response")&&p&&!strcmp(p,want)){ go=0; res=0; u32 code=1; message_iter_init(m,&a); message_iter_get_basic(&a,&code); if(code>1) res=-1;
        if(!code&&message_iter_next(&a)) for(message_iter_recurse(&a,&d);message_iter_get_arg_type(&d)=='e';message_iter_next(&d)){ const char*k; message_iter_recurse(&d,&e); message_iter_get_basic(&e,&k); if(strcmp(k,"uris")) continue; message_iter_next(&e); message_iter_recurse(&e,&v); DIter l; message_iter_recurse(&v,&l); if(message_iter_get_arg_type(&l)!='s') continue; const char*u; message_iter_get_basic(&l,&u);
          if(!strncmp(u,"file://",7)){ int o=0; for(u+=7;*u&&o<n-1;u++){ unsigned x; if(*u=='%'&&sscanf(u+1,"%2x",&x)==1){ out[o++]=(char)x; u+=2; } else out[o++]=*u; } out[o]=0; res=1; } } }
        message_unref(m); } }
  connection_close(c); connection_unref(c); return res; }
#undef F
static int ask(const char*cmd,char*out,int n){ FILE*f=popen(cmd,"r"); if(!f) return -1; out[0]=0; if(!fgets(out,n,f)) out[0]=0; out[strcspn(out,"\n")]=0; int r=pclose(f); r=WIFEXITED(r)?WEXITSTATUS(r):127; return r==127?-1:!r&&*out?1:0; }
static char chosen[1024]; static volatile int picking; // 0 idle, 1 open, 2 chosen, 3 cancelled, 4 no dialog on this system
static void*picker(void*a){ int folder=a!=0,r=portal(folder,chosen,1024);
  if(r<0) r=ask(folder?"zenity --file-selection --directory --title='Choose the folder that holds SideLine' 2>/dev/null":"zenity --file-selection --title='Choose SideLine: a zip or a CD image' 2>/dev/null",chosen,1024);
  if(r<0) r=ask(folder?"kdialog --getexistingdirectory ~ 2>/dev/null":"kdialog --getopenfilename ~ 2>/dev/null",chosen,1024);
  picking=r>0?2:r?4:3; return 0; }
static void pick(int folder){ if(picking||import_state(0)==1) return; picking=1; pthread_t t; if(pthread_create(&t,0,picker,(void*)(long)folder)) picking=0; else pthread_detach(t); }

// ---- window
enum{ I_43,I_1610,I_169,I_FS,I_SM,I_MV,I_SV,I_P1,I_P2,I_FILE,I_DIR,I_QUIT,I_PLAY,NI };
static const SDL_FRect it[NI]={{150,196,112,28},{266,196,112,28},{382,196,114,28},{150,236,124,24},{290,236,160,24},{150,272,346,24},{150,304,346,24},{220,338,276,26},{220,370,276,26},{24,536,122,32},{152,536,122,32},{290,536,96,32},{392,536,108,32}};
static const char*const nm[NI]={"4:3  Original","16:10  Wide","16:9  Wide","Full screen","Smooth scaling","","","","","Zip or image...","Folder...","Quit","Play"};
static const u8 row[NI]={0,0,0,1,1,2,3,4,5,6,6,6,6};
#define ACC 0x2f7fd6
static int ready,busy; static char error[400]; static PadInfo pl[16]; static int npl;
static int off(int i){ return (i==I_PLAY&&(!ready||busy))||((i==I_FILE||i==I_DIR)&&(busy||picking)); }
static void begin(const char*p){ if(busy||getenv("SL_DATA")) return; error[0]=0; busy=import_start(p,data_dir); }
static const char*padname(int id){ if(!id) return "Automatic"; if(id==-1) return "Off"; for(int k=0;k<npl;k++) if(pl[k].id==id) return pl[k].name; return "Not connected"; }
static void padstep(int i,int d){ int ids[19]={0,-1},n=2,at=-1; for(int k=0;k<npl;k++) ids[n++]=pl[k].id; for(int k=0;k<n;k++) if(ids[k]==cfg.pad[i]) at=k; if(at<0){ at=n; ids[n++]=cfg.pad[i]; } cfg.pad[i]=ids[(at+d+n)%n]; }
static void wrap(Font*f,const char*s,float x,float y,float w,u32 c){ char l[400]=""; while(*s){ int k=(int)strcspn(s," "); char t[400]; snprintf(t,400,"%s%s%.*s",l,*l?" ":"",k,s); if(*l&&textw(f,t)>w){ text(f,l,x,y,c); y+=19; snprintf(l,400,"%.*s",k,s); } else strcpy(l,t); s+=k; while(*s==' ') s++; } text(f,l,x,y,c); }
static void draw(SDL_Texture*ban,int bw,int bh,int foc,int hov){
  box(0,0,LW,LH,0x1d2025); box(0,0,LW,170,0); if(ban){ float h=170,w=bw*h/bh; if(w>LW){ w=LW; h=bh*w/bw; } SDL_FRect r={(LW-w)/2*sc,(170-h)/2*sc,w*sc,h*sc}; SDL_RenderCopyF(rn,ban,0,&r); }
  static const char*const l[]={"Aspect ratio","Display","Music volume","Effects volume","Controllers"}; static const int ly[]={202,240,276,308,343}; for(int i=0;i<5;i++) text(&fb,l[i],24,ly[i],0xf0f2f5);
  text(&fr,"Player 1",150,343,0xe4e7eb); text(&fr,"Player 2",150,375,0xe4e7eb);
  for(int i=0;i<NI;i++){ SDL_FRect r=it[i]; int h=hov==i&&!off(i);
    if(foc==i) box(r.x-2,r.y-2,r.w+4,r.h+4,0x8fc1ff);
    if(i<=I_169||i>=I_FILE){ int on=i<=I_169?cfg.aspect==i:off(i)?0:ready?i==I_PLAY:i==I_FILE||i==I_DIR; box(r.x,r.y,r.w,r.h,on?(h?0x3f8fe6:ACC):(h?0x454a53:0x363a42)); ctext(&fr,nm[i],r,off(i)?0x7a808a:0xffffff); }
    else if(i==I_P1||i==I_P2){ box(r.x,r.y,r.w,r.h,h?0x454a53:0x363a42); char t[64]; snprintf(t,64,"%s",padname(cfg.pad[i-I_P1])); while(*t&&textw(&fr,t)>r.w-60) t[strlen(t)-1]=0; ctext(&fr,t,r,0xffffff); text(&fb,"<",r.x+10,r.y+(r.h-fb.px)/2,0xb8bec8); text(&fb,">",r.x+r.w-20,r.y+(r.h-fb.px)/2,0xb8bec8); }
    else if(i<=I_SM){ if(foc==i) box(r.x,r.y,r.w,r.h,0x1d2025); int on=i==I_FS?cfg.fullscreen:cfg.smooth; box(r.x+4,r.y+4,16,16,on?ACC:(h?0x545a65:0x454a53)); if(on) box(r.x+8,r.y+8,8,8,0xffffff); text(&fr,nm[i],r.x+28,r.y+(r.h-fr.px)/2,0xe4e7eb); }
    else { box(r.x,r.y,r.w,r.h,0x1d2025); int v=i==I_MV?cfg.music_vol:cfg.sfx_vol; float w=r.w-44,x=r.x+4; box(x,r.y+10,w,4,0x454a53); box(x,r.y+10,w*v/100,4,ACC); box(x+w*v/100-5,r.y+4,10,16,h?0xffffff:0xdfe3e8); char b[8]; snprintf(b,8,"%d",v); text(&fr,b,r.x+r.w-32,r.y+(r.h-fr.px)/2,0xe4e7eb); } }
  static const char*const hint[]={"Player 1: arrows, Space/Z fire, X change, C bomb.","Player 2: W A S D, left Ctrl / Alt / Shift.","Enter starts or joins, Esc goes back. Alt+Enter toggles full screen."};
  for(int i=0;i<3;i++) text(&fs,hint[i],24,408+i*17,0x9aa1ab);
  if(busy){ text(&fr,"Importing the game and its music...",24,470,0xf0f2f5); box(24,496,472,8,0x363a42); box(24,496,472*import_percent/100.f,8,ACC); }
  else if(error[0]) wrap(&fr,error,24,470,472,0xff8c73);
  else if(!ready) wrap(&fr,"To start, choose your copy of SideLine: a zip (such as eXoDOS's), its CD image, or the game's folder. You can also drop it here.",24,470,472,0xf0f2f5);
  else text(&fr,import_has_music(data_dir)?"Ready to play. The two buttons below replace the game files.":"Ready to play, without music: it wasn't in the files you chose.",24,470,0xf0f2f5); }
static int hit(float x,float y){ for(int i=0;i<NI;i++) if(x>=it[i].x&&x<it[i].x+it[i].w&&y>=it[i].y&&y<it[i].y+it[i].h) return i; return -1; }
static void setvol(int i,float x){ int v=(int)((x-it[i].x-4)/(it[i].w-44)*100+.5f); v=v<0?0:v>100?100:v; if(i==I_MV)cfg.music_vol=v; else cfg.sfx_vol=v; }
int launcher_run(void){
  load_cfg(); SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1"); SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED,"0"); if(SDL_Init(SDL_INIT_VIDEO)) fatal("SDL: %s",SDL_GetError()); pad_open();
  SDL_Window*w=SDL_CreateWindow("SideLine",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,LW,LH,SDL_WINDOW_ALLOW_HIGHDPI); rn=w?SDL_CreateRenderer(w,-1,SDL_RENDERER_PRESENTVSYNC):0; if(!rn&&w) rn=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE); if(!rn) fatal("SDL: %s",SDL_GetError());
  char p[1100]; snprintf(p,sizeof p,"%s/banner.bmp",res_dir); SDL_Surface*s=SDL_LoadBMP(p); SDL_Texture*ban=0; int bw=1,bh=1; if(s){ bw=s->w; bh=s->h; ban=SDL_CreateTextureFromSurface(rn,s); SDL_FreeSurface(s); }
  SDL_GameController*gc[4]={0}; ready=import_ready(data_dir); busy=0; int foc=ready?I_PLAY:I_FILE,hov=-1,drag=-1,res=-1,shot=getenv("SL_LSHOT_AT")?atoi(getenv("SL_LSHOT_AT")):300; float last=0; u32 t0=SDL_GetTicks();
  if(getenv("SL_IMPORT")) begin(getenv("SL_IMPORT"));
  while(res<0){ int ow,oh; SDL_GetRendererOutputSize(rn,&ow,&oh); sc=(float)ow/LW; if(sc!=last){ last=sc; font(&fr,"ui.ttf",15); font(&fb,"ui-bold.ttf",15); font(&fs,"ui.ttf",13); }
    npl=pad_list(pl,16);
    if(picking>1){ int k=picking; picking=0; if(k==2) begin(chosen); else if(k==4) snprintf(error,sizeof error,"No file dialog found on this system. Drop the zip, CD image or folder on this window instead."); }
    if(busy){ const char*e; int k=import_state(&e); if(k>1){ busy=0; ready=import_ready(data_dir); if(k==3) snprintf(error,sizeof error,"%s",e); else { foc=I_PLAY; if(getenv("SL_AUTOPLAY")) res=1; } } }
    draw(ban,bw,bh,foc,hov);
    if(getenv("SL_LSHOT")&&(int)(SDL_GetTicks()-t0)>shot){ SDL_Surface*c=SDL_CreateRGBSurfaceWithFormat(0,ow,oh,32,SDL_PIXELFORMAT_ARGB8888); SDL_RenderReadPixels(rn,0,SDL_PIXELFORMAT_ARGB8888,c->pixels,c->pitch); SDL_SaveBMP(c,getenv("SL_LSHOT")); SDL_FreeSurface(c); unsetenv("SL_LSHOT"); }
    SDL_RenderPresent(rn); if(getenv("SL_AUTOPLAY")&&ready&&!busy&&SDL_GetTicks()-t0>1000) res=1;
    SDL_Event e; if(!SDL_WaitEventTimeout(&e,50)) continue;
    do{ int act=0,dx=0,dy=0;
      switch(e.type){
      case SDL_QUIT: res=0; break;
      case SDL_DROPFILE: if(!picking) begin(e.drop.file); SDL_free(e.drop.file); break;
      case SDL_MOUSEMOTION: hov=hit(e.motion.x,e.motion.y); if(drag>=0) setvol(drag,e.motion.x); break;
      case SDL_MOUSEBUTTONDOWN: if(e.button.button==1){ int h=hit(e.button.x,e.button.y); if(h==I_MV||h==I_SV){ foc=drag=h; setvol(h,e.button.x); } else if(h==I_P1||h==I_P2){ foc=h; padstep(h-I_P1,e.button.x<it[h].x+40?-1:1); } else if(h>=0&&!off(h)){ foc=h; act=1; } } break;
      case SDL_MOUSEBUTTONUP: drag=-1; break;
      case SDL_KEYDOWN: switch(e.key.keysym.sym){ case SDLK_ESCAPE: res=0; break; case SDLK_RETURN: case SDLK_KP_ENTER: if(!e.key.repeat&&!(e.key.keysym.mod&KMOD_ALT)){ if(foc>=I_FILE||!ready) act=1; else if(!busy) res=1; } break; case SDLK_SPACE: act=1; break; case SDLK_TAB: do foc=(foc+(e.key.keysym.mod&KMOD_SHIFT?NI-1:1))%NI; while(off(foc)); break;
        case SDLK_LEFT: dx=-1; break; case SDLK_RIGHT: dx=1; break; case SDLK_UP: dy=-1; break; case SDLK_DOWN: dy=1; break; } break;
      case SDL_CONTROLLERDEVICEADDED: for(int i=0;i<4;i++) if(!gc[i]){ gc[i]=SDL_GameControllerOpen(e.cdevice.which); break; } break;
      case SDL_CONTROLLERDEVICEREMOVED: for(int i=0;i<4;i++) if(gc[i]&&!SDL_GameControllerGetAttached(gc[i])){ SDL_GameControllerClose(gc[i]); gc[i]=0; } break;
      case SDL_CONTROLLERBUTTONDOWN: switch(e.cbutton.button){ case SDL_CONTROLLER_BUTTON_A: act=1; break; case SDL_CONTROLLER_BUTTON_START: if(ready&&!busy) res=1; break; case SDL_CONTROLLER_BUTTON_B: res=0; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: dx=-1; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: dx=1; break; case SDL_CONTROLLER_BUTTON_DPAD_UP: dy=-1; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: dy=1; break; } break; }
      if(dx){ if(foc==I_MV||foc==I_SV){ int*v=foc==I_MV?&cfg.music_vol:&cfg.sfx_vol; *v+=dx*5; *v=*v<0?0:*v>100?100:*v; } else if(foc==I_P1||foc==I_P2) padstep(foc-I_P1,dx); else { int t=foc+dx; while(t>=0&&t<NI&&row[t]==row[foc]&&off(t)) t+=dx; if(t>=0&&t<NI&&row[t]==row[foc]) foc=t; } }
      if(dy){ static const u8 first[7]={I_43,I_FS,I_MV,I_SV,I_P1,I_P2,I_PLAY}; int r=row[foc]+dy; if(r>=0&&r<7) foc=r==0?I_43+cfg.aspect:r==6&&off(I_PLAY)?(off(I_FILE)?I_QUIT:I_FILE):first[r]; }
      if(act&&!off(foc)){ if(foc<=I_169) cfg.aspect=foc; else if(foc==I_FS) cfg.fullscreen^=1; else if(foc==I_SM) cfg.smooth^=1; else if(foc==I_P1||foc==I_P2) padstep(foc-I_P1,1); else if(foc==I_FILE||foc==I_DIR) pick(foc==I_DIR); else if(foc==I_QUIT) res=0; else if(foc==I_PLAY) res=1; }
    } while(SDL_PollEvent(&e)); }
  save_cfg(); for(int i=0;i<4;i++) if(gc[i]) SDL_GameControllerClose(gc[i]); SDL_DestroyRenderer(rn); SDL_DestroyWindow(w); pad_shut(); SDL_QuitSubSystem(SDL_INIT_VIDEO); return res; }
static void mkdirs(char*p){ for(char*q=p+1;*q;q++) if(*q=='/'){ *q=0; mkdir(p,0755); *q='/'; } mkdir(p,0755); }
int main(int argc,char**argv){
  char e[1000]; ssize_t n=readlink("/proc/self/exe",e,sizeof e-1); e[n>0?n:0]=0; char*b=strrchr(e,'/'); if(b)*b=0;
  const char*sd=getenv("SL_SAVE"),*xd=getenv("XDG_DATA_HOME"),*hm=getenv("HOME"); if(sd) snprintf(save_dir,1024,"%s",sd); else if(xd&&*xd=='/') snprintf(save_dir,1024,"%s/SideLine",xd); else snprintf(save_dir,1024,"%s/.local/share/SideLine",hm?hm:"."); mkdirs(save_dir);
  const char*dd=getenv("SL_DATA"),*rd=getenv("SL_RES"); if(dd) snprintf(data_dir,1024,"%s",dd); else snprintf(data_dir,1024,"%s/game",save_dir); snprintf(mp3_dir,1024,"%s/music",data_dir);
  if(rd) snprintf(res_dir,1024,"%s",rd); else snprintf(res_dir,1024,"%s/../share/sideline",e);
  snprintf(ini,sizeof ini,"%s/settings.ini",save_dir);
  if(!getenv("SL_CONSOLE")){ char lg[1100]; snprintf(lg,sizeof lg,"%s/sideline.log",save_dir); if(!freopen(lg,"w",stderr)) freopen("/dev/null","w",stderr); setvbuf(stderr,0,_IONBF,0); }
  SDL_SetHint(SDL_HINT_APP_NAME,"SideLine"); setenv("SDL_VIDEO_WAYLAND_WMCLASS","sideline",0); setenv("SDL_VIDEO_X11_WMCLASS","sideline",0);
  if(getenv("SL_TRACE")) trace=atoi(getenv("SL_TRACE")); int asp=-1,fs=0; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--aspect")&&i+1<argc){ const char*a=argv[++i]; asp=!strcmp(a,"16:9")?2:!strcmp(a,"16:10")?1:0; } else if(!strcmp(argv[i],"--fullscreen")) fs=1;
    else if(!strcmp(argv[i],"--import")&&i+1<argc){ char m[400]; int ok=import_run(argv[++i],data_dir,m,400); printf("%s\n",ok?"Imported.":m); return !ok; } }
  if(asp>=0&&import_ready(data_dir)){ load_cfg(); cfg.aspect=asp; cfg.fullscreen=fs; } else if(!launcher_run()) return 0;
  video_open(); audio_open(); atexit(audio_close); rt_start(); return 0; }
