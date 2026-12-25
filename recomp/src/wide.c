// Widescreen: the in-game view is built from one linked list of vertical spans per
// screen column, so a wider picture needs more columns (heads, background ring buffer)
// and a wider target. Finished frames go to a linear buffer instead of mode X planes.
#include "rt.h"
extern int trace;
#define JB 0x400000u
#define G(a) r32((a)+JB)
#define S(a,v) w32((a)+JB,v)
int ws_w=320,ws_n=21,ws_rp=0x50; u32 ws_gs=0x360000,ws_wave=0xa0d96+JB;
static void ws_dump(u32 a,int n);
int ws_show=-1;                       // >=0: compose() shows this wide buffer
static int ws_back,ws_pend;
#define HEADS 0x7100000u
#define OFFS  0x7108000u
#define WAVE  0x710c000u
#define SPARE 0x7300000u
#define WB(i) (0x7200000u+(i)*0x40000u+0x8000u)
u8*ws_buf(int i){ return MEM+WB(i); }
extern void f_143a8(CPU*),f_1183b(CPU*),f_14938(CPU*),f_17364(CPU*),f_172b2(CPU*),f_17466(CPU*),f_17c36(CPU*),f_17c1f(CPU*),f_49055(CPU*),f_11b8e(CPU*),f_11df8(CPU*),f_1424c(CPU*);
// Stage 0 is the title/attract screen and stage 3 a vertical shaft, both exactly 320 wide: they
// keep the original view.
static u32 orig_tab[4];
static void ws_select(int wide){
  ws_w=!wide?320:cfg.aspect==2?428:cfg.aspect==1?384:320;
  ws_n=ws_w==320?21:(ws_w+15)/16+1; ws_wave=ws_w==320?0xa0d96+JB:WAVE;
  S(0x9444e,ws_w);                    // right edge of the off-screen cull box
  for(int i=0;i<4;i++){ S(0x985aa+4*i,ws_w==320?orig_tab[i]:HEADS+i*ws_n*128); S(0xaea84+4*i,i*ws_n*3840); } }
void ws_init(void){
  for(int i=0;i<4;i++) orig_tab[i]=G(0x985aa+4*i);
  if(cfg.aspect) ws_gs=0x500000;
  ws_select(1); }
#define WIDE (ws_w!=320)
#define RETN {c->eip=pop32(c);return;}
void ws_flush(CPU*c){
  { static int g=-1; if(g<0) g=getenv("SL_GOD")!=0; if(g){ S(0x93408,4); S(0x93444,3); } }
  if(!WIDE) TAIL(f_143a8);
  if(G(0x92ddc)) RETN;
  CPU sv=*c; u32 yt[240]; memcpy(yt,MEM+0xd74f4+JB,sizeof yt);
  ws_back^=1; s32 shake=(s32)G(0x93130); s32 sy=(shake+(shake<0?-40:40))/80,sx=(shake-sy*80)*4;
  ws_rp=ws_w; c->iflag=0;
  for(u32 y=0;y<240;y++) w32(0xd74f4+JB+y*4,y*ws_w);
  load_seg(c,0,c->sel[3]);
  u32 top=G(0x9383a)+G(0x9304c),bot=G(0x9445a)+G(0x9304c),heads=SB(5)+G(0x99082),dst=WB(ws_back)+sy*ws_w+sx;
  for(int x=0;x<ws_w;x++){
    R(3)=r32(heads+x*4); R(1)=top; R(2)=bot; S(0x93098,dst+x); c->df=0;
    push32(c,0x1234); f_1424c(c); if(c->eip!=0x1234) fatal("column renderer returned to %x",c->eip); }
  ws_rp=0x50; memcpy(MEM+0xd74f4+JB,yt,sizeof yt); *c=sv; ws_pend=1; RETN }
// page flip: a frame rendered above replaces the page, anything else shows the 320 wide VGA page
void ws_flip(CPU*c){ if(WIDE){ ws_show=ws_pend?ws_back:-1; ws_pend=0; } TAIL(f_49055); }
// developer aids: SL_STAGE=n starts at that stage, SL_GOD=1 keeps the lives and bombs topped up
void ws_load_stage(CPU*c){ { u32 st=r32(R(4)+4); ws_select(st!=0&&st!=3); } ws_show=-1; ws_pend=0; if(trace) fprintf(stderr,"load stage %d\n",r32(R(4)+4)); TAIL(f_1183b); }
void ws_new_stage(CPU*c){ static int used; char*e=getenv("SL_STAGE"); if(e&&!used&&r32(R(4))==0x16bbdu+JB){ used=1; S(0x93030,atoi(e)); } TAIL(f_14938); }
void ws_bg_init(CPU*c){ if(WIDE) for(int i=0;i<4;i++) S(0xaea84+4*i,i*ws_n*3840); TAIL(f_17364); }
void ws_bg_offsets(CPU*c){ if(!WIDE) TAIL(f_172b2); for(int i=0;i<ws_n*32;i++) w32(OFFS+i*4,(i%(ws_n*16))*1000); RETN }
// In the looping (boss) background mode the original ring is exactly 336 columns long; the
// wider ring keeps that period so the art still joins up.
static u32 ring(void){ return ws_n*16; }
void ws_bg_layer(CPU*c){
  if(!WIDE) TAIL(f_17466);
  u32 sc=G(0xaeaa4),q=G(0xaea74+r32(R(4)+4)*4),base=r32(G(0xaea94+q*4)),tab=G(0x985aa+q*4),gs=SB(5),head=gs+G(0x99082),N=ring();
  static u32 spare; if(r32(R(4)+4)==0) spare=SPARE;
  int loop=G(0x93684)!=0; u32 s0=G(0x93044),off=(sc+N-s0)%N;
  for(int i=0;i<ws_w;i++){ u32 col=loop?(s0+(off+i)%336)%N:(sc+i)%N;
    u32 old=r32(head+i*4),top=r32(tab+col*4),tail=r32(OFFS+col*4)+base;
    if(loop&&i>=336){                 // column already on screen: its spans need private links
      u32 n=top,at=0; top=0;
      for(int k=0;k<60&&spare<SPARE+0xf0000;k++){
        memcpy(MEM+spare,MEM+gs+n,20); u32 next=r32(gs+n+0x10); if(!top) top=spare-gs; else w32(at+0x10,spare-gs);
        at=spare; spare+=20; if(n==tail) break; n=next; }
      w32(head+i*4,top); w32(at+0x10,old); continue; }
    w32(head+i*4,top); w32(gs+tail+0x10,old); }
  RETN }
void ws_scroll_fwd(CPU*c){ if(!WIDE) TAIL(f_17c36); u32 N=ring(),s=(G(0xaeaa4)+R(3))%N; 
  if(G(0x93684)){ u32 s0=G(0x93044),off=(s+N-s0)%N; s=(s0+off%336)%N; } S(0xaeaa4,s); R(6)=s; RETN }
void ws_scroll_back(CPU*c){ if(!WIDE) TAIL(f_17c1f); u32 N=ring(),s=(G(0xaeaa4)+N-R(3))%N;
  if(G(0x93684)){ u32 s0=G(0x93044),off=(s+N-s0)%N; if(off>=336) off-=N-336; s=(s0+off)%N; } S(0xaeaa4,s); R(6)=s; RETN }
// HUD text and overlays: spread the score line over the wide screen, centre everything else
static void hud(CPU*c){ u32 ra=r32(R(4))-JB; if(ra<0x25000||ra>=0x26100) return;
  s32 x=r32(R(4)+4),y=(s32)(r32(R(4)+8)-G(0x9304c)),d=ws_w-320;
  if(y<30||y>200) x+=x<107?0:x<212?d/2:d; else x+=d/2; w32(R(4)+4,x); }
// Parallax panels are pairs of sprites that leap 2*width to the right once off the left
// edge. That only covers 320 columns, so draw the panel at its next position early.
static u32 panel_width(CPU*c,u32 ent){
  for(u32 cls=0;cls<18;cls++) for(u32 n=G(0xa93b2+cls*4);n;n=r32(n)){
    u32 o=SB(4)+r32(n+4); if(r32(o+0x6c)!=ent) continue;
    u32 h=r16(o+0x2a); return ((h>=0x18&&h<=0x1f)||h==6)&&!r16(o+0x34)?r32(o+0x2c):0; }
  return 0; }
// The original quits to DOS when asked for a sprite the stage has not loaded; skip it instead.
static int missing(CPU*c){ u32 id=r32(R(4)+12); if(id<0x10000&&(s32)r32(0x99096+JB+id*8)>=0) return 0;
  static u32 last=-1; if(id!=last){ last=id; fprintf(stderr,"skipped sprite %x, stage %d, from %x\n",id,G(0x93030),r32(R(4))-JB);
    if(r32(R(4))==0x1334eu+JB) for(u32 k=0;k<18;k++) for(u32 n=G(0xa93b2+k*4);n;n=r32(n)){ u32 o=SB(4)+r32(n+4); if(r32(o+0x6c)==R(6)) fprintf(stderr,"  object type %x at %d,%d frame %x state %x\n",r16(o+0x2a),(s32)r32(o+0x54),(s32)r32(o+0x58),r16(o+0x1c),r32(o+0x2c)); } }
  return 1; }
void ws_sprite(CPU*c){
  if(missing(c)) RETN
  if(!WIDE) TAIL(f_11b8e);
  hud(c); u32 sp=R(4);
  if(r32(sp)==0x1334eu+JB){ s32 x=r32(sp+4); u32 id=r32(sp+12);
    if(x<ws_w-320&&r16(0x9909cu+JB+id*8)>=100){ u32 w=panel_width(c,R(6));
      if(w) for(x+=2*w;x<ws_w;x+=2*w){ u32 a[4]={x,r32(sp+8),id,r32(sp+16)}; for(int i=3;i>=0;i--) push32(c,a[i]); push32(c,0x1234); f_11b8e(c); R(4)=sp; } } }
  TAIL(f_11b8e); }
void ws_sprite_wave(CPU*c){ if(missing(c)) RETN if(WIDE) hud(c); TAIL(f_11df8); }
// test helper: dump guest memory on request
static void ws_dump(u32 a,int n){ for(int i=0;i<n;i+=16){ fprintf(stderr,"%x:",a+i); for(int k=0;k<16;k++) fprintf(stderr," %02x",MEM[a+JB+i+k]); fprintf(stderr,"\n"); } }
