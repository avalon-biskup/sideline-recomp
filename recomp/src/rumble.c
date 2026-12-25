// Controller rumble: hooks on the game routines for bombs, hits, pickups and boss explosions.
// Each hook starts the rumble and then runs the original routine unchanged.
#include "rt.h"
#define JB 0x400000u
#define G(a) r32((a)+JB)
#define P1OBJ 0x93528   // ship objects of the two players (0 = not in play)
#define P2OBJ 0x935d0
extern void f_22e7d(CPU*),f_210b4(CPU*),f_15940(CPU*),f_2aacd(CPU*),f_2904a(CPU*);
enum {PICKUP,HIT,BOMB,BOSS};
static const struct{u16 lo,hi;int ms;const char*n;} fx[]={{0x2800,0x5000,130,"pickup"},{0xa000,0x8000,380,"hit"},{0xffff,0xffff,1300,"bomb"},{0xffff,0xffff,2200,"boss"}};
static void fire(int pl,int k){
  static int cur[2]; static u64 until[2]; u64 t=now_us();
  if(G(0x93618)&0xc0000000||G(0x93030)==0) return;             // demo or title screen
  for(int i=0;i<2;i++) if(pl==2||pl==i){
    if(t<until[i]&&cur[i]>k) continue;                         // a stronger one is still running
    if(t<until[i]&&cur[i]==k&&until[i]-t>fx[k].ms*800) continue; // just started
    cur[i]=k; until[i]=t+fx[k].ms*1000; pad_rumble(i,fx[k].lo,fx[k].hi,fx[k].ms);
    if(getenv("SL_AUDIOLOG")) fprintf(stderr,"rumble P%d %s\n",i+1,fx[k].n); } }
static u32 obj(CPU*c,u32 o){ return r32(SB(4)+R(3)+o); }
static int owner(u32 ship){ return ship&&ship==G(P2OBJ)?1:0; }
void rb_bomb(CPU*c){ fire(r32(R(4)+4)==0x214c7+JB,BOMB); TAIL(f_22e7d); }
void rb_die(CPU*c){ fire(obj(c,0x48)!=0x93428+JB,HIT); TAIL(f_210b4); }
void rb_boss(CPU*c){ fire(2,BOSS); TAIL(f_2aacd); }
void rb_blast(CPU*c){ fire(2,BOSS); TAIL(f_2904a); }           // cluster explosion, bosses and mid-bosses only
// the sound effect request: 0xc = power-up collected, 0x1b = shield hit, 0 from 23411 = extra ship item
void rb_sound(CPU*c){ u32 id=r32(R(4)+4),ra=r32(R(4))-JB;
  if(id==0xc) fire(owner(obj(c,0x38)),PICKUP); else if(ra==0x23411) fire(owner(R(6)),PICKUP); else if(id==0x1b) fire(owner(R(3)),HIT);
  TAIL(f_15940); }
