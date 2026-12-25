// Guest CPU state and primitives used by the generated code.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
#define UNLIKELY(x) __builtin_expect(!!(x),0)
typedef struct CPU {
  u32 r[8]; u32 eip;
  u32 cf,zf,sf,of,pf,df,iflag;
  u32 base[6]; u16 sel[6];
  double st[8]; u32 ftop,fcw,fsw;
} CPU;
typedef void (*GFn)(CPU*);
typedef struct { u32 addr; GFn fn; } FnEnt;
extern const FnEnt fn_table[]; extern const int fn_count; extern const u32 guest_entry,guest_stack;
#define R(i) c->r[i]
#define SB(i) c->base[i]
#define W16(i,v) c->r[i]=(c->r[i]&0xffff0000u)|(u16)(v)
#define WL(i,v)  c->r[i]=(c->r[i]&0xffffff00u)|(u8)(v)
#define WH(i,v)  c->r[i]=(c->r[i]&0xffff00ffu)|((u32)(u8)(v)<<8)
#define PAR(r) (!__builtin_parity((u8)(r)))
#define MEM ((u8*)0x800000000ull)          // 4 GB reservation holding guest memory
#define VGA(a) UNLIKELY((u32)((a)-0xA0000u)<0x10000u)
u32 vga_read(u32 a); void vga_write(u32 a,u32 v); extern int vga_planar;
static inline u32 r8(u32 a){ if(VGA(a)) return vga_read(a); return MEM[a]; }
static inline u32 r16(u32 a){ if(VGA(a)) return vga_read(a)|vga_read(a+1)<<8; u16 v; memcpy(&v,MEM+a,2); return v; }
static inline u32 r32(u32 a){ if(VGA(a)) return vga_read(a)|vga_read(a+1)<<8|vga_read(a+2)<<16|vga_read(a+3)<<24; u32 v; memcpy(&v,MEM+a,4); return v; }
static inline u64 r64(u32 a){ u64 v; memcpy(&v,MEM+a,8); return v; }
static inline void w8(u32 a,u32 v){ if(VGA(a)){vga_write(a,v);return;} MEM[a]=(u8)v; }
static inline void w16(u32 a,u32 v){ if(VGA(a)){vga_write(a,v);vga_write(a+1,v>>8);return;} u16 x=v; memcpy(MEM+a,&x,2); }
static inline void w32(u32 a,u32 v){ if(VGA(a)){for(int i=0;i<4;i++)vga_write(a+i,v>>(8*i));return;} memcpy(MEM+a,&v,4); }
static inline void w64(u32 a,u64 v){ memcpy(MEM+a,&v,8); }
static inline float rf32(u32 a){ float f; memcpy(&f,MEM+a,4); return f; }
static inline double rf64(u32 a){ double f; memcpy(&f,MEM+a,8); return f; }
static inline void wf32(u32 a,float f){ memcpy(MEM+a,&f,4); }
static inline void wf64(u32 a,double f){ memcpy(MEM+a,&f,8); }
double rf80(u32 a); void wf80(u32 a,double d);
static inline void push32(CPU*c,u32 v){ R(4)-=4; w32(R(4),v); }
static inline u32 pop32(CPU*c){ u32 v=r32(R(4)); R(4)+=4; return v; }
static inline u32 get_flags(CPU*c){ return c->cf|2|c->pf<<2|c->zf<<6|c->sf<<7|c->iflag<<9|c->df<<10|c->of<<11; }
static inline void set_flags(CPU*c,u32 f){ c->cf=f&1;c->pf=f>>2&1;c->zf=f>>6&1;c->sf=f>>7&1;c->iflag=f>>9&1;c->df=f>>10&1;c->of=f>>11&1; }
extern volatile int irq_pending;
void service_irq(CPU*c); void dispatch(CPU*c); void trap(CPU*c,u32 at,const char*what);
void do_int(CPU*c,u32 n); u32 port_in(CPU*c,u32 p,int size); void port_out(CPU*c,u32 p,u32 v,int size);
void load_seg(CPU*c,int s,u32 sel); u32 sel_limit(u32 sel); void do_cpuid(CPU*c);
void unwind(CPU*c,u32 ra);
extern int ws_w,ws_n,ws_rp; extern u32 ws_gs,ws_wave;
#define TAIL(f) __attribute__((musttail)) return f(c)
#define CALL(ra,f) {push32(c,ra);f(c);if(UNLIKELY(c->eip!=(ra))){unwind(c,ra);return;}}
#define CALLI(ra,t) {push32(c,ra);c->eip=t;dispatch(c);if(UNLIKELY(c->eip!=(ra))){unwind(c,ra);return;}}
#define CALLFI(ra,t) {u32 t_=t;push32(c,c->sel[1]);push32(c,ra);c->eip=t_;dispatch(c);if(UNLIKELY(c->eip!=(ra))){unwind(c,ra);return;}}
#define RET(n) {c->eip=pop32(c);R(4)+=n;return;}
#define RETF(n) {c->eip=pop32(c);R(4)+=4+n;return;}
static inline void pushal(CPU*c){u32 s=R(4);for(int i=0;i<8;i++)push32(c,i==4?s:R(i));}
static inline void popal(CPU*c){for(int i=7;i>=0;i--){u32 v=pop32(c);if(i!=4)R(i)=v;}}
void div_err(CPU*c,u32 at);
static inline void div32(CPU*c,u32 d,u32 at){u64 n=(u64)R(2)<<32|R(0);if(!d||n/d>>32){div_err(c,at);return;}R(0)=n/d;R(2)=n%d;}
static inline void div16(CPU*c,u32 d,u32 at){u32 n=(R(2)&0xffff)<<16|(R(0)&0xffff);if(!d||n/d>0xffff){div_err(c,at);return;}W16(0,n/d);W16(2,n%d);}
static inline void div8(CPU*c,u32 d,u32 at){u32 n=R(0)&0xffff;if(!d||n/d>0xff){div_err(c,at);return;}W16(0,(n%d)<<8|n/d);}
static inline void idiv32(CPU*c,u32 d,u32 at){s64 n=(s64)((u64)R(2)<<32|R(0));s32 e=d;if(!e||n/e!=(s32)(n/e)){div_err(c,at);return;}R(0)=(u32)(n/e);R(2)=(u32)(n%e);}
static inline void idiv16(CPU*c,u32 d,u32 at){s32 n=(s32)((R(2)&0xffff)<<16|(R(0)&0xffff));s16 e=d;if(!e||n/e!=(s16)(n/e)){div_err(c,at);return;}W16(0,n/e);W16(2,n%e);}
static inline void idiv8(CPU*c,u32 d,u32 at){s32 n=(s16)R(0);s8 e=d;if(!e||n/e!=(s8)(n/e)){div_err(c,at);return;}W16(0,(u8)(n%e)<<8|(u8)(n/e));}
#define ROT(N,T) \
static inline T rol##N(CPU*c,u32 a,u32 n){n&=31;if(!n)return a;n%=N;T r=n?(T)((T)a<<n|(T)a>>(N-n)):(T)a;c->cf=r&1;c->of=(r>>(N-1))^(r&1);return r;} \
static inline T ror##N(CPU*c,u32 a,u32 n){n&=31;if(!n)return a;n%=N;T r=n?(T)((T)a>>n|(T)a<<(N-n)):(T)a;c->cf=r>>(N-1)&1;c->of=(r>>(N-1)^r>>(N-2))&1;return r;} \
static inline T rcl##N(CPU*c,u32 a,u32 n){n&=31;T v=a;while(n--){u32 o=v>>(N-1)&1;v=(T)(v<<1)|(T)c->cf;c->cf=o;}c->of=(v>>(N-1)&1)^c->cf;return v;} \
static inline T rcr##N(CPU*c,u32 a,u32 n){n&=31;T v=a;while(n--){u32 o=v&1;v=(T)(v>>1)|((T)c->cf<<(N-1));c->cf=o;}c->of=(v>>(N-1)^v>>(N-2))&1;return v;}
ROT(8,u8) ROT(16,u16) ROT(32,u32)
// string ops: s = source segment base; destination always ES
#define STEP(b) (c->df?(u32)-(b):(b))
#define STR(N,B) \
static inline void movs##N(CPU*c,u32 s){w##N(SB(0)+R(7),r##N(s+R(6)));R(6)+=STEP(B);R(7)+=STEP(B);} \
static inline void movs##N##_rep(CPU*c,u32 s){while(R(1)){movs##N(c,s);R(1)--;}} \
static inline void movs##N##_repne(CPU*c,u32 s){movs##N##_rep(c,s);} static inline void movs##N##_repe(CPU*c,u32 s){movs##N##_rep(c,s);} \
static inline void stos##N(CPU*c,u32 s){w##N(SB(0)+R(7),R(0));R(7)+=STEP(B);} \
static inline void stos##N##_rep(CPU*c,u32 s){while(R(1)){stos##N(c,s);R(1)--;}} \
static inline void stos##N##_repne(CPU*c,u32 s){stos##N##_rep(c,s);} \
static inline void scas##N(CPU*c,u32 s){u##N a=R(0),b=r##N(SB(0)+R(7)),r=a-b;c->cf=a<b;c->zf=!r;c->sf=r>>(N-1);c->of=(u##N)((a^b)&(a^r))>>(N-1);R(7)+=STEP(B);} \
static inline void scas##N##_repne(CPU*c,u32 s){while(R(1)){R(1)--;scas##N(c,s);if(c->zf)break;}} \
static inline void scas##N##_repe(CPU*c,u32 s){while(R(1)){R(1)--;scas##N(c,s);if(!c->zf)break;}} \
static inline void cmps##N(CPU*c,u32 s){u##N a=r##N(s+R(6)),b=r##N(SB(0)+R(7)),r=a-b;c->cf=a<b;c->zf=!r;c->sf=r>>(N-1);c->of=(u##N)((a^b)&(a^r))>>(N-1);R(6)+=STEP(B);R(7)+=STEP(B);} \
static inline void cmps##N##_repne(CPU*c,u32 s){while(R(1)){R(1)--;cmps##N(c,s);if(c->zf)break;}} \
static inline void cmps##N##_repe(CPU*c,u32 s){while(R(1)){R(1)--;cmps##N(c,s);if(!c->zf)break;}}
STR(8,1) STR(16,2) STR(32,4)
static inline void lods8(CPU*c,u32 s){WL(0,r8(s+R(6)));R(6)+=STEP(1);}
static inline void lods16(CPU*c,u32 s){W16(0,r16(s+R(6)));R(6)+=STEP(2);}
static inline void lods32(CPU*c,u32 s){R(0)=r32(s+R(6));R(6)+=STEP(4);}
static inline void lods8_rep(CPU*c,u32 s){while(R(1)){lods8(c,s);R(1)--;}}
// x87
#define ST(i) c->st[(c->ftop+(i))&7]
static inline void fpush(CPU*c,double v){c->ftop=(c->ftop-1)&7;ST(0)=v;}
static inline void fpop(CPU*c){c->ftop=(c->ftop+1)&7;}
static inline s64 frnd(CPU*c,double v){switch(c->fcw>>10&3){case 1:return (s64)floor(v);case 2:return (s64)ceil(v);case 3:return (s64)v;}return (s64)rint(v);}
static inline void fcmp_(CPU*c,double a,double b){c->fsw=a>b?0:a<b?0x100:a==b?0x4000:0x4500;}
static inline u32 fsw(CPU*c){return c->fsw|c->ftop<<11;}
