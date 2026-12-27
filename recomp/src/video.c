// VGA (mode X / mode 13h / VESA 8-bit) emulation, window, keyboard.
#include "rt.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
int vga_mode=3,vga_planar=0,vesa_bank=0; u32 vesa_start;

static u8 plane[4][65536]; static u8 latch[4];
static u8 seq[8],gc[16],crtc[64],seqi,gci,crtci; static u8 dac[768]; static int daci,dacr,dacsub; static u32 pal[256];
static int vesaw,vesah; 
static SDL_Window*win; static SDL_Renderer*ren; static SDL_Texture*tex; static int texw,texh;
u32 frame_no; static void fake_pads(void);
u32 vga_read(u32 a){ a&=0xffff; if(vesaw) return MEM[0x7000000+vesa_bank*65536+a]; if(!vga_planar) return plane[a&3][a>>2];
  for(int i=0;i<4;i++) latch[i]=plane[i][a]; return plane[gc[4]&3][a]; }
void vga_write(u32 a,u32 v){ a&=0xffff; if(vesaw){ MEM[0x7000000+vesa_bank*65536+a]=v; return; } if(!vga_planar){ plane[a&3][a>>2]=v; return; }
  u8 m=seq[2]; if((gc[5]&3)==1){ for(int i=0;i<4;i++) if(m>>i&1) plane[i][a]=latch[i]; return; }
  if(m&1)plane[0][a]=v; if(m&2)plane[1][a]=v; if(m&4)plane[2][a]=v; if(m&8)plane[3][a]=v; }
static void regs13(void){ seq[2]=15; seq[4]=0xe; vga_planar=0; gc[5]=0x40; gc[4]=0; crtc[0xc]=crtc[0xd]=0; crtc[0x13]=40; crtc[0x12]=0x8f; crtc[9]=0x41; crtc[0x17]=0xa3; crtc[0x14]=0x40; }
void vga_setmode(int m){ws_show=-1;  vga_mode=m; vesaw=0; memset(plane,0,sizeof plane); regs13(); if(m==0x13){ /* power-on palette omitted: the game always loads its own */ } }
void vesa_setmode(int m){ vga_mode=m; vesaw=m==0x100||m==0x101?640:800; vesah=m==0x100?400:m==0x101?480:600; vesa_bank=0; vesa_start=0; memset(MEM+0x7000000,0,vesaw*vesah); }
void vga_text_out(int ch){ (void)ch; }
u64 vs_phase(void);
u32 vga_port_in(u32 p){ switch(p){ case 0x3c1:return 8; case 0x3c5:return seq[seqi&7]; case 0x3cf:return gci==6?1:gc[gci&15]; case 0x3d5:return crtc[crtci&63]; case 0x3cc:return 0xe3;
  case 0x3c9:{ u8 v=dac[dacr*3+dacsub]; if(++dacsub==3){dacsub=0;dacr=(dacr+1)&255;} return v; }
  case 0x3da:{ u64 ph=vs_phase(); static int t; t^=1; return (ph<1500?9:t); } } return 0xff; }
static void setpal(int i){ u8*d=dac+i*3; pal[i]=0xff000000|(d[0]<<2|d[0]>>4)<<16|(d[1]<<2|d[1]>>4)<<8|(d[2]<<2|d[2]>>4); }
void vga_port_out(u32 p,u32 v){ switch(p){ case 0x3c4:seqi=v;break; case 0x3c5:seq[seqi&7]=v; if(seqi==4) vga_planar=!(v&8); break; case 0x3ce:gci=v;break; case 0x3cf:gc[gci&15]=v;break; case 0x3d4:crtci=v;break; case 0x3d5:crtc[crtci&63]=v;break;
  case 0x3c7:dacr=v;dacsub=0;break; case 0x3c8:daci=v;dacsub=0;break; case 0x3c9: dac[daci*3+dacsub]=v&63; if(++dacsub==3){setpal(daci);dacsub=0;daci=(daci+1)&255;} break; } }
// --- presentation
static u32 fb[1024*768]; static int fw,fh;
static void compose(void){
  if(vesaw){ fw=vesaw;fh=vesah; for(int i=0;i<fw*fh;i++) fb[i]=pal[MEM[0x7000000+vesa_start+i]]; return; }
  if(vga_mode==3){ fw=320;fh=240; memset(fb,0,fw*fh*4); return; }
  u32 st=crtc[0xc]<<8|crtc[0xd];
  if(!vga_planar){ fw=320;fh=200; for(int i=0;i<64000;i++) fb[i]=pal[plane[i&3][(st+(i>>2))&0xffff]]; return; }
  if(ws_show>=0){ u8*b=ws_buf(ws_show); fw=ws_w; fh=crtc[0x12]==0xdf?240:200; for(int i=0;i<fw*fh;i++) fb[i]=pal[b[i]]; return; }
  fw=320; fh=crtc[0x12]==0xdf?240:200; 
  for(int y=0;y<fh;y++) for(int x=0;x<fw;x++) fb[y*fw+x]=pal[plane[x&3][(st+y*80+(x>>2))&0xffff]]; }
static const char*shotdir; static int shotevery; static char script[65536]; static char*sp;
void video_open(void){
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,cfg.smooth?"1":"0"); SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED,"0");
  if(getenv("RECOMPLAUNCHER")) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"0"); // its overlay uses the controller too
  SDL_SetHint("SDL_JOYSTICK_HIDAPI_PS4_RUMBLE","1"); SDL_SetHint("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE","1");
#ifdef _WIN32
  SDL_SetMainReady(); SDL_SetHint("SDL_WINDOWS_DPI_SCALING","1");
#endif
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER)) fatal("SDL: %s",SDL_GetError()); fake_pads();
  int h=720,w=cfg.aspect==0?960:cfg.aspect==1?1152:1280;
  win=SDL_CreateWindow("SideLine",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,w,h,SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI|(cfg.fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0));
  ren=SDL_CreateRenderer(win,-1,0); if(!win||!ren) fatal("SDL: %s",SDL_GetError());
  SDL_ShowCursor(SDL_DISABLE);
  shotdir=getenv("SL_SHOTS"); if(getenv("SL_EVERY")) shotevery=atoi(getenv("SL_EVERY")); if(getenv("SL_KEYS")) { strncpy(script,getenv("SL_KEYS"),65535); sp=script; } }
void video_present(void){
  frame_no++; compose();
  if(shotdir&&shotevery&&frame_no%shotevery==0){ SDL_Surface*s=SDL_CreateRGBSurfaceWithFormatFrom(fb,fw,fh,32,fw*4,SDL_PIXELFORMAT_ARGB8888); char n[512]; snprintf(n,512,"%s/f%06u.bmp",shotdir,frame_no); SDL_SaveBMP(s,n); SDL_FreeSurface(s); }
  if(!tex||texw!=fw||texh!=fh){ if(tex)SDL_DestroyTexture(tex); tex=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,fw,fh); texw=fw;texh=fh; }
  SDL_UpdateTexture(tex,0,fb,fw*4);
  int W,H; SDL_GetRendererOutputSize(ren,&W,&H); double ar=fw==640||fw==320||fw==800?4.0/3:(double)fw/fh; if(ws_w>320&&fw==ws_w) ar=cfg.aspect==1?16.0/10:16.0/9;
  SDL_Rect d; d.w=W; d.h=(int)(W/ar+.5); if(d.h>H){d.h=H;d.w=(int)(H*ar+.5);} d.x=(W-d.w)/2; d.y=(H-d.h)/2;
  SDL_SetRenderDrawColor(ren,0,0,0,255); SDL_RenderClear(ren); SDL_RenderCopy(ren,tex,0,&d); SDL_RenderPresent(ren); }
// --- keyboard: SDL scancode -> PC set 1
static u8 kq[256]; static u8 kh,kt; int kbd_next(void){ if(kh==kt)return -1; return kq[kt++]; }
static void kput(int v){ if((u8)(kh+1)!=kt) kq[kh++]=v; }
static u16 scmap[512]; static int scinit;
static void mkmap(void){ scinit=1; static const char*row="abcdefghijklmnopqrstuvwxyz"; static const u8 l[26]={0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c}; (void)row;
  for(int i=0;i<26;i++) scmap[SDL_SCANCODE_A+i]=l[i]; for(int i=0;i<10;i++) scmap[SDL_SCANCODE_1+i]=2+i; for(int i=0;i<10;i++) scmap[SDL_SCANCODE_F1+i]=0x3b+i; scmap[SDL_SCANCODE_F11]=0x57; scmap[SDL_SCANCODE_F12]=0x58;
  static const u16 m[][2]={{SDL_SCANCODE_RETURN,0x1c},{SDL_SCANCODE_ESCAPE,1},{SDL_SCANCODE_BACKSPACE,0xe},{SDL_SCANCODE_TAB,0xf},{SDL_SCANCODE_SPACE,0x39},{SDL_SCANCODE_MINUS,0xc},{SDL_SCANCODE_EQUALS,0xd},{SDL_SCANCODE_LEFTBRACKET,0x1a},{SDL_SCANCODE_RIGHTBRACKET,0x1b},{SDL_SCANCODE_BACKSLASH,0x2b},{SDL_SCANCODE_SEMICOLON,0x27},{SDL_SCANCODE_APOSTROPHE,0x28},{SDL_SCANCODE_GRAVE,0x29},{SDL_SCANCODE_COMMA,0x33},{SDL_SCANCODE_PERIOD,0x34},{SDL_SCANCODE_SLASH,0x35},{SDL_SCANCODE_CAPSLOCK,0x3a},{SDL_SCANCODE_LCTRL,0x1d},{SDL_SCANCODE_LSHIFT,0x2a},{SDL_SCANCODE_LALT,0x38},{SDL_SCANCODE_RSHIFT,0x36},{SDL_SCANCODE_RCTRL,0x11d},{SDL_SCANCODE_RALT,0x138},{SDL_SCANCODE_UP,0x148},{SDL_SCANCODE_DOWN,0x150},{SDL_SCANCODE_LEFT,0x14b},{SDL_SCANCODE_RIGHT,0x14d},{SDL_SCANCODE_INSERT,0x152},{SDL_SCANCODE_DELETE,0x153},{SDL_SCANCODE_HOME,0x147},{SDL_SCANCODE_END,0x14f},{SDL_SCANCODE_PAGEUP,0x149},{SDL_SCANCODE_PAGEDOWN,0x151},{SDL_SCANCODE_KP_0,0x52},{SDL_SCANCODE_KP_1,0x4f},{SDL_SCANCODE_KP_2,0x50},{SDL_SCANCODE_KP_3,0x51},{SDL_SCANCODE_KP_4,0x4b},{SDL_SCANCODE_KP_5,0x4c},{SDL_SCANCODE_KP_6,0x4d},{SDL_SCANCODE_KP_7,0x47},{SDL_SCANCODE_KP_8,0x48},{SDL_SCANCODE_KP_9,0x49},{SDL_SCANCODE_KP_PERIOD,0x53},{SDL_SCANCODE_KP_PLUS,0x4e},{SDL_SCANCODE_KP_MINUS,0x4a},{SDL_SCANCODE_KP_MULTIPLY,0x37},{SDL_SCANCODE_KP_ENTER,0x11c},{SDL_SCANCODE_KP_DIVIDE,0x135}};
  for(unsigned i=0;i<sizeof m/4;i++) scmap[m[i][0]]=m[i][1]; }
static void put(int v,int down){ if(v&0x100) kput(0xe0); kput((v&0x7f)|(down?0:0x80)); }
// The DOS defaults put player 1 on the numeric pad + right Shift/Ctrl/Alt and player 2 on the
// cursor keys. Here the cursor keys are player 1 and W A S D are player 2; Space/Z, X and C
// double as player 1's fire, change and bomb.
static void key(int sc,int down){ if(!scinit)mkmap(); int v=sc<512?scmap[sc]:0; if(!v)return;
  switch(sc){ case SDL_SCANCODE_UP:v=0x48;break; case SDL_SCANCODE_DOWN:v=0x50;break; case SDL_SCANCODE_LEFT:v=0x4b;break; case SDL_SCANCODE_RIGHT:v=0x4d;break;
    case SDL_SCANCODE_SPACE: case SDL_SCANCODE_Z: put(0x36,down);break; case SDL_SCANCODE_X: put(0x11d,down);break; case SDL_SCANCODE_C: put(0x138,down);break;
    case SDL_SCANCODE_W:put(0x148,down);break; case SDL_SCANCODE_S:put(0x150,down);break; case SDL_SCANCODE_A:put(0x14b,down);break; case SDL_SCANCODE_D:put(0x14d,down);break; }
  put(v,down); }
// --- game controllers. The launcher's choice per player: any, none, or one maker and model.
static SDL_GameController*pad[2]; static u16 padst[2];
int pad_model(int j){ return (int)((u32)SDL_JoystickGetDeviceVendor(j)<<16|SDL_JoystickGetDeviceProduct(j)); }
static void fake_pads(void){ // tests: SL_PAD="Name,vendor,product;..." (hex) plugs in made-up controllers
  const char*e=getenv("SL_PAD"); while(e&&*e){ char n[64]; unsigned v=0,p=0; if(sscanf(e,"%63[^,],%x,%x",n,&v,&p)<3) return;
    SDL_VirtualJoystickDesc d={0}; d.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION; d.type=SDL_JOYSTICK_TYPE_GAMECONTROLLER; d.naxes=SDL_CONTROLLER_AXIS_MAX; d.nbuttons=SDL_CONTROLLER_BUTTON_MAX; d.vendor_id=v; d.product_id=p; d.button_mask=(1u<<SDL_CONTROLLER_BUTTON_MAX)-1; d.axis_mask=(1u<<SDL_CONTROLLER_AXIS_MAX)-1; d.name=n;
    int at=SDL_JoystickAttachVirtualEx(&d); if(at<0) fprintf(stderr,"SL_PAD: %s\n",SDL_GetError()); else { SDL_Joystick*j=SDL_JoystickOpen(at); SDL_JoystickSetVirtualAxis(j,SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768); SDL_JoystickSetVirtualAxis(j,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768); } e=strchr(e,';'); if(e)e++; } }
int pad_open(void){ SDL_SetMainReady(); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1"); if(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) return 0; fake_pads(); return 1; }
int pad_list(PadInfo*l,int max){ int n=0; SDL_GameControllerUpdate();
  for(int j=0;j<SDL_NumJoysticks()&&n<max;j++){ if(!SDL_IsGameController(j)) continue; int id=pad_model(j),k=0; if(id==0||id==-1) continue; while(k<n&&l[k].id!=id) k++; if(k<n) continue; const char*s=SDL_GameControllerNameForIndex(j); l[n].id=id; snprintf(l[n++].name,64,"%s",s?s:"Controller"); }
  return n; }
void pad_shut(void){ SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER); }
static void pad_assign(void){ // a chosen controller goes to its player first, then the others fill up in the order they came
  for(int any=0;any<2;any++) for(int i=0;i<2;i++){ if(pad[i]||cfg.pad[i]==-1||(cfg.pad[i]==0)!=any) continue;
    for(int j=0;j<SDL_NumJoysticks();j++){ if(!SDL_IsGameController(j)||(!any&&pad_model(j)!=cfg.pad[i])) continue; SDL_JoystickID id=SDL_JoystickGetDeviceInstanceID(j); int used=0; for(int k=0;k<2;k++) if(pad[k]&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad[k]))==id) used=1; if(used) continue;
      if((pad[i]=SDL_GameControllerOpen(j))){ fprintf(stderr,"player %d: %s\n",i+1,SDL_GameControllerName(pad[i])); break; } } } }
void pad_rumble(int i,int lo,int hi,int ms){ if(pad[i]) SDL_GameControllerRumble(pad[i],lo,hi,ms); }
static void pads(void){
  static const u16 m[2][9]={{0x48,0x50,0x4b,0x4d,0x36,0x11d,0x138,0x1c,1},{0x148,0x150,0x14b,0x14d,0x1d,0x38,0x2a,0x1c,1}};
  for(int i=0;i<2;i++){ SDL_GameController*p=pad[i]; u16 st=0; if(p){
#define B(b) SDL_GameControllerGetButton(p,SDL_CONTROLLER_BUTTON_##b)
      int x=SDL_GameControllerGetAxis(p,SDL_CONTROLLER_AXIS_LEFTX),y=SDL_GameControllerGetAxis(p,SDL_CONTROLLER_AXIS_LEFTY);
      st=(B(DPAD_UP)||y<-12000)|(B(DPAD_DOWN)||y>12000)<<1|(B(DPAD_LEFT)||x<-12000)<<2|(B(DPAD_RIGHT)||x>12000)<<3|0; u32 h=pad_held(p); for(int a=0;a<NACT;a++) if(h&map_get(i,a)) st|=1<<(4+a); }
    for(int k=0;k<9;k++) if((st^padst[i])>>k&1) put(m[i][k],st>>k&1); padst[i]=st; } }
void video_poll(CPU*c){ SDL_Event e; (void)c;
  while(SDL_PollEvent(&e)){ if(e.type==SDL_QUIT) exit(0);
    if(e.type==SDL_CONTROLLERDEVICEADDED) pad_assign();
    if(e.type==SDL_CONTROLLERDEVICEREMOVED) for(int i=0;i<2;i++) if(pad[i]&&!SDL_GameControllerGetAttached(pad[i])){ SDL_GameControllerClose(pad[i]); pad[i]=0; pad_assign(); }
    if(e.type==SDL_KEYDOWN||e.type==SDL_KEYUP){ if(e.key.keysym.mod&KMOD_GUI) continue;
      if(e.key.keysym.scancode==SDL_SCANCODE_RETURN&&(e.key.keysym.mod&KMOD_ALT)){ if(e.type==SDL_KEYDOWN&&!e.key.repeat){ cfg.fullscreen^=1; SDL_SetWindowFullscreen(win,cfg.fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0);} continue; }
      key(e.key.keysym.scancode,e.type==SDL_KEYDOWN); } }
  pads();
  // scripted keys for tests:  frame+KeyName / frame-KeyName ; separated by spaces. pad1:b is a button of a made-up controller
  while(sp&&*sp){ int f=0,n=0; char op; char nm[32]; if(sscanf(sp," %d%c%31s%n",&f,&op,nm,&n)<3){*sp=0;break;} if((u32)f>frame_no)break; sp+=n; for(char*q=nm;*q;q++)if(*q=='_')*q=' '; if(!strcmp(nm,"quit"))exit(0);
    if(!strncmp(nm,"pad",3)&&nm[3]&&nm[4]==':'){ int i=nm[3]=='2',b=map_bit(nm+5,(int)strlen(nm+5)); SDL_Joystick*j=pad[i]?SDL_GameControllerGetJoystick(pad[i]):0; if(j&&b>=0){ if(b<21) SDL_JoystickSetVirtualButton(j,b,op=='+'); else SDL_JoystickSetVirtualAxis(j,b==21?SDL_CONTROLLER_AXIS_TRIGGERLEFT:SDL_CONTROLLER_AXIS_TRIGGERRIGHT,op=='+'?32767:-32768); } continue; } key(SDL_GetScancodeFromName(nm),op=='+'); } }
#define Z 0
const u8 sc_ascii[128]={Z,27,'1','2','3','4','5','6','7','8','9','0','-','=',8,9,'q','w','e','r','t','y','u','i','o','p','[',']',13,Z,'a','s','d','f','g','h','j','k','l',';','\'','`',Z,'\\','z','x','c','v','b','n','m',',','.','/',Z,'*',Z,' '};
const u8 sc_ascii_sh[128]={Z,27,'!','@','#','$','%','^','&','*','(',')','_','+',8,Z,'Q','W','E','R','T','Y','U','I','O','P','{','}',13,Z,'A','S','D','F','G','H','J','K','L',':','"','~',Z,'|','Z','X','C','V','B','N','M','<','>','?',Z,'*',Z,' '};
