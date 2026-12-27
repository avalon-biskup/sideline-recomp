// Which controller button does what, per player: the map itself, its text in settings.ini, and listening for a button in the launchers.
#include "rt.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#define NBTN 12
#define LT_BIT 21   // the triggers follow SDL's own buttons
#define RT_BIT 22
static const struct{ const char*id; int bit; const char*name[3]; }btn[NBTN]={ // Xbox, PlayStation, Nintendo
  {"a",SDL_CONTROLLER_BUTTON_A,{"A","Cross","A"}},{"b",SDL_CONTROLLER_BUTTON_B,{"B","Circle","B"}},{"x",SDL_CONTROLLER_BUTTON_X,{"X","Square","X"}},{"y",SDL_CONTROLLER_BUTTON_Y,{"Y","Triangle","Y"}},
  {"lb",SDL_CONTROLLER_BUTTON_LEFTSHOULDER,{"LB","L1","L"}},{"rb",SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,{"RB","R1","R"}},{"lt",LT_BIT,{"LT","L2","ZL"}},{"rt",RT_BIT,{"RT","R2","ZR"}},
  {"l3",SDL_CONTROLLER_BUTTON_LEFTSTICK,{"Left stick","L3","Left stick"}},{"r3",SDL_CONTROLLER_BUTTON_RIGHTSTICK,{"Right stick","R3","Right stick"}},{"start",SDL_CONTROLLER_BUTTON_START,{"Start","Options","Plus"}},{"back",SDL_CONTROLLER_BUTTON_BACK,{"Back","Share","Minus"}}};
#define M(b) (1u<<SDL_CONTROLLER_BUTTON_##b)
static const u32 def[NACT]={M(A),M(B)|M(RIGHTSHOULDER),M(X)|M(Y),M(START),M(BACK)};
const char*const act_name[NACT]={"Fire","Change weapon","Bomb","Start or join","Go back"};
static const char*const act_id[NACT]={"fire","change","bomb","start","back"};

// The buttons for an action. 0 in the settings is the usual ones, except those the player gave to another action.
u32 map_get(int p,int a){ u32 m=cfg.map[p][a]; if(m) return m; for(int k=0;k<NACT;k++) m|=cfg.map[p][k]; return def[a]&~m; }
void map_set(int p,int a,int bit){ // an action that would be left without a button gets the ones this one had
  u32 old=map_get(p,a),b=1u<<bit; if(old&b){ cfg.map[p][a]=b; return; }
  for(int k=0;k<NACT;k++){ if(k==a) continue; u32 m=map_get(p,k); if(m&b) cfg.map[p][k]=m&~b?m&~b:old; }
  cfg.map[p][a]=b; }
void map_reset(int p){ memset(cfg.map[p],0,sizeof cfg.map[p]); }
void map_key(int p,int a,char*o){ sprintf(o,"%s%d",act_id[a],p+1); }                     // "fire1"
void map_write(int p,int a,char*o){ u32 m=cfg.map[p][a]; *o=0; for(int i=0;i<NBTN;i++) if(m>>btn[i].bit&1){ if(*o) strcat(o,","); strcat(o,btn[i].id); } if(!*o) strcpy(o,"default"); } // "b,rb"
int map_bit(const char*s,int n){ for(int i=0;i<NBTN;i++) if((int)strlen(btn[i].id)==n&&!SDL_strncasecmp(btn[i].id,s,n)) return btn[i].bit; return -1; }
int map_read(const char*key,const char*v){ char k[16]; for(int p=0;p<2;p++) for(int a=0;a<NACT;a++){ map_key(p,a,k); if(strcmp(k,key)) continue; u32 m=0; while(*v){ int n=(int)strcspn(v,", \t\r\n"),b=map_bit(v,n); if(b>=0) m|=1u<<b; v+=n; v+=strspn(v,", \t\r\n"); } cfg.map[p][a]=m; return 1; } return 0; }

u32 pad_held(void*g){ SDL_GameController*c=g; u32 m=0; for(int i=0;i<NBTN;i++) if(btn[i].bit<LT_BIT&&SDL_GameControllerGetButton(c,btn[i].bit)) m|=1u<<btn[i].bit;
  if(SDL_GameControllerGetAxis(c,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>12000) m|=1u<<LT_BIT; if(SDL_GameControllerGetAxis(c,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>12000) m|=1u<<RT_BIT; return m; }

// ---- for the launchers. A player who chose a controller is only heard on that one.
static int theirs(int p,int j){ return SDL_IsGameController(j)&&(cfg.pad[p]==0||pad_model(j)==cfg.pad[p]); }
int pad_there(int p){ for(int j=0;j<SDL_NumJoysticks();j++) if(theirs(p,j)) return 1; return 0; }
static int style(int p){ for(int j=0;j<SDL_NumJoysticks();j++) if(theirs(p,j)) switch(SDL_GameControllerTypeForIndex(j)){
    case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5: return 1;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return 2; default: return 0; } return 0; }
void map_label(int p,int a,char*o,int n){ u32 m=map_get(p,a); int s=style(p); *o=0; for(int i=0;i<NBTN;i++) if(m>>btn[i].bit&1){ size_t l=strlen(o); snprintf(o+l,n-l,"%s%s",l?" or ":"",btn[i].name[s]); } if(!*o) snprintf(o,n,"None"); }
static struct{ SDL_GameController*g; SDL_JoystickID id; u32 was; }ear[16]; static int ears,whose;
void pad_unlisten(void){ while(ears) SDL_GameControllerClose(ear[--ears].g); }
void pad_listen(int p){ pad_unlisten(); whose=p; pad_heard(); }
int pad_heard(void){ // a button pressed since the last call, or -1. One already held down doesn't count.
  int got=-1; SDL_GameControllerUpdate();
  for(int j=0;j<SDL_NumJoysticks();j++){ if(!theirs(whose,j)) continue; SDL_JoystickID id=SDL_JoystickGetDeviceInstanceID(j); int k=0; while(k<ears&&ear[k].id!=id) k++;
    if(k==ears){ SDL_GameController*g=ears<16?SDL_GameControllerOpen(j):0; if(!g) continue; ear[k].g=g; ear[k].id=id; ear[k].was=pad_held(g); ears++; continue; }
    u32 now=pad_held(ear[k].g),f=now&~ear[k].was; ear[k].was=now; if(f&&got<0) for(got=0;!(f>>got&1);) got++; }
  return got; }
