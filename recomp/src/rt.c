// Runtime: guest memory, dispatch, DOS / DPMI / BIOS services, interrupts and timers.
#include "rt.h"
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <execinfo.h>
#include <signal.h>
#endif
#include <pthread.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#include <time.h>
#include <errno.h>
#define CSEL 0x168
#define DSEL 0x170
#define PSEL 0x180
#define ESEL 0x188
#define DEFINT 0xFF000000u
#define IRQRET 0xFE000000u
CPU cpu; volatile int irq_pending; int trace;
static GFn jt[0x80000];
#define JB 0x400000u
#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifdef _WIN32
static u64 mono_us(void){ static LARGE_INTEGER f; LARGE_INTEGER t; if(!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (u64)(t.QuadPart/f.QuadPart*1000000+t.QuadPart%f.QuadPart*1000000/f.QuadPart); }
static void bt(void){}
#else
#ifdef __APPLE__
static u64 mono_us(void){ return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)/1000; }
#else
static u64 mono_us(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (u64)t.tv_sec*1000000+t.tv_nsec/1000; }
#endif
static void bt(void){ void*a[40]; int n=backtrace(a,40); backtrace_symbols_fd(a,n,2); }
#endif
static double speed=1; u64 now_us(void){ static u64 t0; u64 t=mono_us(); if(!t0){ t0=t; if(getenv("SL_FAST")) speed=atof(getenv("SL_FAST")); } return t0+(u64)((t-t0)*speed); }
void fatal(const char*f,...){ va_list ap; va_start(ap,f); fprintf(stderr,"FATAL: "); vfprintf(stderr,f,ap); fprintf(stderr,"\n"); va_end(ap); bt();
#ifdef _WIN32
  { char m[600]; va_start(ap,f); vsnprintf(m,sizeof m,f,ap); va_end(ap); MessageBoxA(0,m,"SideLine stopped",MB_ICONERROR); }
#elif defined __linux__
  { extern void show_fatal(const char*); char m[600]; va_start(ap,f); vsnprintf(m,sizeof m,f,ap); va_end(ap); show_fatal(m); }
#endif
  audio_close(); exit(2); }
static void regs(CPU*c){ fprintf(stderr,"eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x ebp=%08x esp=%08x eip=%08x es=%x fs=%x gs=%x ds=%x\n",R(0),R(3),R(1),R(2),R(6),R(7),R(5),R(4),c->eip,c->sel[0],c->sel[4],c->sel[5],c->sel[3]); }
void trap(CPU*c,u32 at,const char*w){ regs(c); fatal("trap at %x: %s",at,w); }
void div_err(CPU*c,u32 at){ static int n; if(n++<10) fprintf(stderr,"divide error at %x\n",at); R(0)=0;R(2)=0; }
#ifdef _WIN32
static LONG WINAPI segv(EXCEPTION_POINTERS*e){ EXCEPTION_RECORD*r=e->ExceptionRecord; if(r->ExceptionCode!=EXCEPTION_ACCESS_VIOLATION&&r->ExceptionCode!=EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
  fprintf(stderr,"EXCEPTION %lx guest address %llx\n",r->ExceptionCode,r->NumberParameters>1?(unsigned long long)((u8*)r->ExceptionInformation[1]-MEM):0ull); regs(&cpu); fflush(stderr); MessageBoxA(0,"The game crashed. Details are in sideline.log.","SideLine stopped",MB_ICONERROR); _exit(3); }
// reserve the 4 GB guest window early, before other libraries take address space
void mem_reserve(void){ static int done; if(done) return; done=1; if(VirtualAlloc(MEM,1ull<<32,MEM_RESERVE,PAGE_NOACCESS)!=MEM||!VirtualAlloc(MEM,0x7400000,MEM_COMMIT,PAGE_READWRITE)) fatal("cannot reserve guest memory"); }
#else
static void segv(int s,siginfo_t*i,void*u){ fprintf(stderr,"SIGNAL %d guest address %llx\n",s,(unsigned long long)((u8*)i->si_addr-MEM)); regs(&cpu); bt(); _exit(3); }
#endif
// ---- selectors
typedef struct{u32 base,limit;int used;}Desc; static Desc gdt[512];
static int dalloc(int n){ for(int i=0x32;i+n<512;i++){int k;for(k=0;k<n&&!gdt[i+k].used;k++);if(k==n){for(k=0;k<n;k++){gdt[i+k].used=1;gdt[i+k].base=0;gdt[i+k].limit=0;}return i<<3;}} fatal("out of selectors"); return 0; }
void load_seg(CPU*c,int s,u32 sel){ c->sel[s]=sel; c->base[s]=gdt[(sel>>3)&511].base; }
u32 sel_limit(u32 sel){ return gdt[(sel>>3)&511].limit; }
static void reseg(CPU*c,u32 sel){ for(int i=0;i<6;i++) if((c->sel[i]>>3)==(sel>>3)) c->base[i]=gdt[sel>>3&511].base; }
void do_cpuid(CPU*c){ R(0)=0x543; R(3)=R(1)=R(2)=0; }
// ---- memory block allocator (extended memory, above the image)
#define HEAP0 0x800000u
#define HEAP1 0x6000000u
typedef struct{u32 a,n;}Blk; static Blk blk[4096]; static int nblk;
static u32 xalloc(u32 n){ n=(n+0xfff)&~0xfffu; u32 at=HEAP0; int i; for(i=0;i<nblk;i++){ if(blk[i].a-at>=n)break; at=blk[i].a+blk[i].n+0x1000; }
  if(at+n>HEAP1||nblk>=4096) return 0; memmove(blk+i+1,blk+i,(nblk-i)*sizeof(Blk)); blk[i]=(Blk){at,n}; nblk++; memset(MEM+at,0,n); return at; }
static int xfree(u32 a){ for(int i=0;i<nblk;i++) if(blk[i].a==a){ memmove(blk+i,blk+i+1,(nblk-i-1)*sizeof(Blk)); nblk--; return 1; } return 0; }
static u32 xsize(u32 a){ for(int i=0;i<nblk;i++) if(blk[i].a==a) return blk[i].n; return 0; }
// DOS memory: paragraphs
static u32 dosnext=0x2000; static struct{u32 seg,n,sel;}dosb[256]; static int ndos;
static u32 dosalloc(u32 para,u32*sel){ u32 s=dosnext; if(s+para>0x9f00) return 0; dosnext+=para+1; int d=dalloc(1); gdt[d>>3].base=s<<4; gdt[d>>3].limit=para*16-1; *sel=d; if(ndos<256){dosb[ndos].seg=s;dosb[ndos].n=para;dosb[ndos++].sel=d;} return s; }
// ---- vectors
static struct{u32 off;u16 sel;}pmvec[256]; static u32 rmvec[256];
// ---- pit
static u32 pit_div=65536,pit_wl,pit_wr_st,pit_rd_st,pit_latched; static int pit_latch; static u64 pit_next; 
static double pit_us(void){ return pit_div*1000000.0/1193182.0; }
static u32 pit_count(void){ u64 t=now_us(); u64 k=(u64)(t*1.193182); return (pit_div-(k%pit_div))&0xffff; }
// ---- dispatch
void dispatch(CPU*c){
  u32 e=c->eip;
  if(e-JB<0x80000){ GFn f=jt[e-JB]; if(f){ __attribute__((musttail)) return f(c);} regs(c); fatal("dispatch to unknown address %x (link %x)",e,e-JB); }
  if((e>>16)==(DEFINT>>16)){ // default interrupt handler -> behave as BIOS, then iret
    u32 n=e&0xff;
    if(n==8) w32(0x46c,r32(0x46c)+1);
    else if(n==9){ extern void bios_key(u32); bios_key(port_in(c,0x60,1)); }
    c->eip=pop32(c); pop32(c); set_flags(c,pop32(c)); return; }
  if((e>>16)==(IRQRET>>16)) return;
  regs(c); fatal("dispatch to %x",e);
}
static void call_vec(CPU*c,int n){
  CPU s=*c; push32(c,get_flags(c)); push32(c,CSEL); push32(c,IRQRET); c->iflag=0; c->eip=pmvec[n].off; dispatch(c);
  if(c->eip!=IRQRET) fprintf(stderr,"irq %d returned to %x\n",n,c->eip);
  *c=s;
}
// ---- keyboard
static u8 kb_last; static u32 bkb[32]; static int bh,bt_; u32 kshift;
extern const u8 sc_ascii[128],sc_ascii_sh[128];
void bios_key(u32 sc){ static int e0; if(sc==0xe0){e0=1;return;} int up=sc&0x80; u32 k=sc&0x7f; u32 bit=0;
  if(k==0x2a)bit=2; else if(k==0x36)bit=1; else if(k==0x1d)bit=4; else if(k==0x38)bit=8;
  if(bit){ if(up)kshift&=~bit; else kshift|=bit; } else if(!up){ u32 a=(kshift&3)?sc_ascii_sh[k]:sc_ascii[k]; if(e0)a=0xe0; if(((bh+1)&31)!=bt_){ bkb[bh]=k<<8|a; bh=(bh+1)&31; } }
  e0=0; }
static void int16(CPU*c){ u32 ah=R(0)>>8&0xff;
  if(ah==0||ah==0x10){ while(bh==bt_){ service_irq(c); usleep(500);} W16(0,bkb[bt_]); if(ah==0&&(R(0)&0xff)==0xe0) WL(0,0); bt_=(bt_+1)&31; }
  else if(ah==1||ah==0x11){ if(bh==bt_) c->zf=1; else { c->zf=0; W16(0,bkb[bt_]); } }
  else if(ah==2) WL(0,kshift); else if(ah==0x12) W16(0,kshift); }
// ---- interrupt service: called at safe points when the 1 ms ticker fired
static u64 next_present; u64 vsync_period=16667; static int in_vs; int max_nest;
u64 vs_phase(void){ return now_us()%vsync_period; }
static u64 last_vs;
static void ticker_vs(CPU*c){ u64 f=now_us()/vsync_period; if(f!=last_vs){ last_vs=f; if(!in_vs){in_vs=1; video_poll(c); video_present(); in_vs=0;} } }
extern u32 mss_ticks(void);
void guest_tick(CPU*c);
void service_irq(CPU*c){
  irq_pending=0; ticker_vs(c); guest_tick(c);
  if(!c->iflag) return;
  static int depth; if(depth>3) return; depth++;
  u64 t=now_us(); double per=pit_us();
  if(!pit_next||t>pit_next+200000) pit_next=t+(u64)per;
  int n=0; while(t>=pit_next&&n++<4){ pit_next+=(u64)per; call_vec(c,8); }
  int k; n=0; while(n++<8&&(k=kbd_next())>=0){ kb_last=k; call_vec(c,9); }
  depth--; }
static void*ticker(void*a){ for(;;){ usleep(1000); irq_pending=1; } return 0; }
// ---- ports
u32 port_in(CPU*c,u32 p,int size){
  switch(p){
  case 0x60: return kb_last; case 0x61: { static u32 t; t^=0x10; return t; } case 0x64: return 0;
  case 0x201: return 0xff;
  case 0x71: { time_t t=time(0); struct tm*m=localtime(&t); extern u32 cmos; if(cmos==0) return (m->tm_sec/10)<<4|(m->tm_sec%10); if(cmos==2) return (m->tm_min/10)<<4|m->tm_min%10; if(cmos==4) return (m->tm_hour/10)<<4|m->tm_hour%10; if(cmos==0xb)return 2; return 0; }
  case 0x40: { if(!pit_latch){ pit_latched=pit_count(); pit_latch=2; } u32 v=pit_latch==2?pit_latched&0xff:pit_latched>>8; pit_latch--; return v; }
  case 0x20: case 0x21: case 0xa0: case 0xa1: return 0;
  case 0x3da: { if(UNLIKELY(irq_pending)) service_irq(c); u32 v=vga_port_in(p); static u32 last,same; if(v==last){ if(++same>8){ usleep(100); } } else same=0; last=v; return v; }
  }
  if(p>=0x3c0&&p<0x3e0) return vga_port_in(p);
  return 0xff; }
u32 cmos;
void port_out(CPU*c,u32 p,u32 v,int size){
  if(size==2){ port_out(c,p,v&0xff,1); port_out(c,p+1,v>>8&0xff,1); return; }
  v&=0xff;
  if(p>=0x3c0&&p<0x3e0){ vga_port_out(p,v); return; }
  if(p==0x43){ if((v&0xf0)==0||(v&0x30)==0){ pit_latched=pit_count(); pit_latch=2; } else if((v>>6)==0) pit_wr_st=0; return; }
  if(p==0x40){ if(!pit_wr_st){ pit_wl=v; pit_wr_st=1; } else { pit_wr_st=0; pit_div=pit_wl|v<<8; if(!pit_div)pit_div=65536; pit_next=0; if(trace)fprintf(stderr,"PIT div %u (%.1f Hz)\n",pit_div,1193182.0/pit_div); } return; }
  if(p==0x70) cmos=v&0x7f; }
// ---- files
static int fds[64]; static char fpath[1024];
static int find_ci(const char*dir,const char*name,char*out){ DIR*d=opendir(dir); if(!d) return 0; struct dirent*e; int ok=0; while((e=readdir(d))) if(!strcasecmp(e->d_name,name)){ snprintf(out,1024,"%s/%s",dir,e->d_name); ok=1; break; } closedir(d); return ok; }
static const char*resolve(const char*g,int wr){ // map guest path to save dir first, then data dir
  const char*s=g; if(s[0]&&s[1]==':') s+=2; while(*s=='\\'||*s=='/') s++; char n[256]; strncpy(n,s,255); n[255]=0; for(char*p=n;*p;p++) if(*p=='\\')*p='/'; char*b=strrchr(n,'/'); b=b?b+1:n;
  if(find_ci(save_dir,b,fpath)) return fpath;
  if(!wr&&find_ci(data_dir,b,fpath)) return fpath;
  if(wr==1&&find_ci(data_dir,b,fpath)){ char dst[1024]; snprintf(dst,1024,"%s/%s",save_dir,b); int i=open(fpath,O_RDONLY|O_BINARY),o=open(dst,O_CREAT|O_WRONLY|O_TRUNC|O_BINARY,0644); char buf[65536]; long k; while((k=read(i,buf,sizeof buf))>0) write(o,buf,k); close(i); close(o); strcpy(fpath,dst); return fpath; }
  snprintf(fpath,1024,"%s/%s",save_dir,b); return fpath; }
static const char*gstr(u32 a){ return (char*)MEM+a; }
static void err(CPU*c,u32 e){ c->cf=1; R(0)=e; }
u32 dta; static DIR*fd_dir; static char fpat[64];
static int patmatch(const char*p,const char*s){ if(!*p) return !*s; if(*p=='*') { if(p[1]=='.'&&!strchr(s,'.')) return 1; return patmatch(p+1,s)||(*s&&patmatch(p,s+1)); } if(*p=='?') return *s&&patmatch(p+1,s+1); return (*p|32)==(*s|32)&&patmatch(p+1,s+1); }
static int findnext(void){ struct dirent*e; while(fd_dir&&(e=readdir(fd_dir))) if(e->d_name[0]!='.'&&patmatch(fpat,e->d_name)){ char f[1024]; snprintf(f,1024,"%s/%s",data_dir,e->d_name); struct stat st; stat(f,&st); memset(MEM+dta+21,0,22); MEM[dta+21]=0x20; w32(dta+26,st.st_size); strncpy((char*)MEM+dta+30,e->d_name,12); return 1; } return 0; }
static void int21(CPU*c){
  u32 ah=R(0)>>8&0xff,al=R(0)&0xff; u32 dsdx=SB(3)+R(2); if(trace>1) fprintf(stderr,"int21 ax=%04x bx=%x cx=%x dx=%x\n",R(0)&0xffff,R(3),R(1),R(2));
  c->cf=0;
  switch(ah){
  case 0x02: if(trace) fputc(R(2)&0xff,stderr); break;
  case 0x09: { u32 a=dsdx; while(MEM[a]!='$') fputc(MEM[a++],stderr); break; }
  case 0x0e: R(0)=(R(0)&~0xffu)|5; break;
  case 0x19: WL(0,2); break;
  case 0x1a: dta=dsdx; break;
  case 0x25: pmvec[al].off=R(2); pmvec[al].sel=c->sel[3]; break;
  case 0x35: R(3)=pmvec[al].off; load_seg(c,0,pmvec[al].sel); break;
  case 0x2a: { time_t t=time(0); struct tm*m=localtime(&t); W16(1,m->tm_year+1900); WH(2,m->tm_mon+1); WL(2,m->tm_mday); WL(0,m->tm_wday); break; }
  case 0x2c: { struct timespec ts; clock_gettime(CLOCK_REALTIME,&ts); struct tm*m=localtime(&ts.tv_sec); WH(1,m->tm_hour); WL(1,m->tm_min); WH(2,m->tm_sec); WL(2,ts.tv_nsec/10000000); break; }
  case 0x30: R(0)=0x0007; R(3)=0; R(1)=0; break;
  case 0x33: WL(2,0); break;
  case 0x36: R(0)=64;R(3)=20000;R(1)=512;R(2)=60000; break;
  case 0x3b: case 0x39: break;
  case 0x3c: case 0x3d: case 0x5b: { const char*p=resolve(gstr(dsdx),ah!=0x3d?2:(al&3)?1:0); int h; int fl=ah!=0x3d?O_RDWR|O_CREAT|O_TRUNC:(al&3)==0?O_RDONLY:(al&3)==1?O_WRONLY:O_RDWR; int f=open(p,fl|O_BINARY,0644);
      if(trace) fprintf(stderr,"open(%s)->%s %d\n",gstr(dsdx),p,f);
      if(f<0){err(c,2);break;} for(h=5;h<64&&fds[h]>=0;h++); fds[h]=f; R(0)=h; break; }
  case 0x3e: { u32 h=R(3)&0xffff; if(h<64&&fds[h]>=0){ if(h>=5)close(fds[h]); fds[h]=-1; } else err(c,6); break; }
  case 0x3f: { u32 h=R(3)&0xffff; if(h==0){R(0)=0;break;} if(h>=64||fds[h]<0){err(c,6);break;} if(trace>1)fprintf(stderr,"read %x n=%x ->%x\n",h,R(1),dsdx); long n=read(fds[h],MEM+dsdx,R(1)); if(n<0){fprintf(stderr,"read err %d at %x n %x\n",errno,dsdx,R(1));err(c,5);}else R(0)=n; break; }
  case 0x40: { u32 h=R(3)&0xffff; if(h==1||h==2){ if(trace)fwrite(MEM+dsdx,1,R(1),stderr); R(0)=R(1); break; } if(h>=64||fds[h]<0){err(c,6);break;} if(R(1)==0){ ftruncate(fds[h],lseek(fds[h],0,SEEK_CUR)); R(0)=0; break;} long n=write(fds[h],MEM+dsdx,R(1)); if(n<0)err(c,5);else R(0)=n; break; }
  case 0x41: { char n[1024]; strcpy(n,resolve(gstr(dsdx),0)); if(strncmp(n,save_dir,strlen(save_dir))||unlink(n)) err(c,2); break; }
  case 0x42: { if(trace>1)fprintf(stderr,"lseek %x al=%x %x:%x\n",R(3),al,R(1),R(2)); u32 h=R(3)&0xffff; if(h>=64||fds[h]<0){err(c,6);break;} s32 o=(s32)((R(1)&0xffff)<<16|(R(2)&0xffff)); off_t r=lseek(fds[h],al==0?(off_t)(u32)o:o,al==0?SEEK_SET:al==1?SEEK_CUR:SEEK_END); if(r<0)err(c,0x19); else { W16(0,r); W16(2,(u32)r>>16); R(0)=(R(0)&0xffff); R(2)&=0xffff; } break; }
  case 0x43: { struct stat st; if(stat(resolve(gstr(dsdx),0),&st)) err(c,2); else R(1)=0x20; break; }
  case 0x44: if(al==0){ u32 h=R(3)&0xffff; R(2)=h<5?0x80d3:0x0002; } else if(al==8) R(0)=1; else if(al==9) R(2)=(R(3)&0xff)==4?0x1000:0; else if(al==0xe) WL(0,0); else err(c,1); break;
  case 0x47: MEM[SB(3)+R(6)]=0; break;
  case 0x48: { u32 a=xalloc((R(3)&0xffff)*16); if(!a) err(c,8); else R(0)=a; break; }
  case 0x49: xfree(R(0)); break;
  case 0x4a: break;
  case 0x4c: exit(al);
  case 0x4e: { strncpy(fpat,gstr(dsdx),63); char*b=strrchr(fpat,'\\'); if(!b)b=strrchr(fpat,':'); if(b) memmove(fpat,b+1,strlen(b)); if(fd_dir)closedir(fd_dir); fd_dir=opendir(data_dir); if(!findnext()) err(c,18); break; }
  case 0x4f: if(!findnext()) err(c,18); break;
  case 0x57: R(1)=R(2)=0x21; break;
  case 0x5d: case 0x62: R(3)=PSEL; break;
  case 0xff: R(0)=0x4734ffff; break;
  default: fprintf(stderr,"int21 ah=%02x unhandled\n",ah); err(c,1);
  } }
// ---- MSCDEX
static void msf(u32 a,u32 lba){ lba+=150; MEM[a]=lba%75; MEM[a+1]=lba/75%60; MEM[a+2]=lba/4500; MEM[a+3]=0; }
static int bcd(int v){ return v/10<<4|v%10; }
extern int cd_media; 
static void cd_request(u32 q){
  u32 cmd=MEM[q+2],st=0x100; u32 cb=r16(q+0xe)+r16(q+0x10)*16;
  if(cmd==3){ u32 f=MEM[cb];
    switch(f){
    case 1: w32(cb+2,cd_pos()); break; case 4: memcpy(MEM+cb+1,"\0\xff\1\xff\2\xff\3\xff",8); break;
    case 6: w32(cb+1,0x210); break; case 7: w16(cb+2,2048); break; case 8: w32(cb+1,cd_leadout); break; case 9: MEM[cb+1]=1; break;
    case 10: MEM[cb+1]=1; MEM[cb+2]=cd_tracks; msf(cb+3,cd_leadout); break;
    case 11: { int t=MEM[cb+1]; if(t<1)t=1; if(t>cd_tracks)t=cd_tracks; msf(cb+2,cd_start[t-1]); MEM[cb+6]=t==1?0x40:0; break; }
    case 12: { u32 p=cd_pos(); int t=cd_tracks; while(t>1&&cd_start[t-1]>p)t--; MEM[cb+1]=1; MEM[cb+2]=bcd(t); MEM[cb+3]=1; u32 d=p-cd_start[t-1]; MEM[cb+4]=d/4500; MEM[cb+5]=d/75%60; MEM[cb+6]=d%75; MEM[cb+7]=0; p+=150; MEM[cb+8]=p/4500; MEM[cb+9]=p/75%60; MEM[cb+10]=p%75; break; }
    case 15: w16(cb+1,0); msf(cb+3,cd_pos()); msf(cb+7,cd_leadout); break; } }
  else if(cmd==0x84){ u32 s=r32(q+0xe),n=r32(q+0x12); if(MEM[q+0xd]) s=(s>>16&0xff)*4500+(s>>8&0xff)*75+(s&0xff)-150; if(trace) fprintf(stderr,"CD play %u +%u\n",s,n); cd_play(s,n); }
  else if(cmd==0x85) cd_stop(); else if(cmd==0x88) cd_resume();
  if(cd_busy()) st|=0x200; w16(q+3,st); }
// 2Fh register image
static void int2f(u32*ax,u32*bx,u32*cx,u32 esbx){ u32 a=*ax&0xffff;
  if(a==0x1500){ *bx=1; *cx=3; } else if(a==0x150b){ *bx=0xadad; *ax=(*cx&0xffff)==3?0xffff:0; } else if(a==0x150c) *bx=0x0217; else if(a==0x1510) cd_request(esbx); else if(a==0x1600) *ax=0x1600; else if(a==0x160a){ *ax=0; *bx=0x400; } } // (reports Win95: disables the game's own paging code)
// ---- video BIOS
static int vesa_info(u32 mode,u32 a){ static const struct{int m,w,h,b;}ms[]={{0x100,640,400,8},{0x101,640,480,8},{0x103,800,600,8}}; for(int i=0;i<3;i++) if(ms[i].m==(int)(mode&0x1ff)){ memset(MEM+a,0,256); w16(a,0x9b); MEM[a+2]=7; MEM[a+3]=0; w16(a+4,64); w16(a+6,64); w16(a+8,0xa000); w16(a+0xa,0); w32(a+0xc,0); w16(a+0x10,ms[i].w); w16(a+0x12,ms[i].w); w16(a+0x14,ms[i].h); MEM[a+0x16]=8; MEM[a+0x17]=16; MEM[a+0x18]=1; MEM[a+0x19]=ms[i].b; MEM[a+0x1a]=1; MEM[a+0x1b]=4; MEM[a+0x1d]=3; MEM[a+0x1e]=1; w32(a+0x28,0x7000000); return 1; } return 0; }
void vesa_setmode(int m); extern int vesa_bank;
static void int10(u32*pa,u32*pb,u32*pc,u32*pd,u32 esdi){ u32 ax=*pa&0xffff,ah=ax>>8;
  if(trace&&ah!=0xe&&ah!=9&&ah!=2) fprintf(stderr,"int10 ax=%04x bx=%x cx=%x dx=%x\n",ax,*pb&0xffff,*pc,*pd);
  if(ah==0){ vga_setmode(ax&0x7f); return; } if(ah==0xe){ vga_text_out(ax&0xff); return; } if(ah==0xf){ *pa=(*pa&0xffff0000)|80<<8|vga_mode; return; }
  if(ah==0x4f){ u32 ok=0x4f; switch(ax&0xff){
    case 0: memcpy(MEM+esdi,"VESA",4); w16(esdi+4,0x200); w32(esdi+6,0xF0000000); w32(esdi+0xa,1); { u32 l=esdi+0x22; w16(esdi+0xe,l&15); w16(esdi+0x10,l>>4); w16(l,0x100);w16(l+2,0x101);w16(l+4,0x103);w16(l+6,0xffff);} w16(esdi+0x12,32); break;
    case 1: if(!vesa_info(*pc&0x1ff,esdi)) ok=0x14f; break;
    case 2: vesa_setmode(*pb&0x1ff); break;
    case 3: *pb=vga_mode; break;
    case 5: if(*pb&0x100) *pd=vesa_bank; else vesa_bank=*pd&0xff; break;
    case 7: if((*pb&0x7f)==0) vesa_start=(*pc&0xffff)+((*pd&0xffff)<<16); break;
    case 0xa: ok=0x14f; break;
    default: ok=0x14f; } *pa=(*pa&0xffff0000)|ok; } }
static void int31(CPU*c){ u32 ax=R(0)&0xffff; u32 b=R(3)&0xffff; c->cf=0; Desc*d=&gdt[b>>3&511];
  if(trace>1) fprintf(stderr,"int31 ax=%04x bx=%x cx=%x dx=%x\n",ax,b,R(1),R(2));
  switch(ax){
  case 0: R(0)=dalloc(R(1)&0xffff); break; case 1: d->used=0; break;
  case 2: { int s=dalloc(1); gdt[s>>3].base=b<<4; gdt[s>>3].limit=0xffff; R(0)=s; break; } case 3: R(0)=8; break;
  case 6: W16(1,d->base>>16); W16(2,d->base); break; case 7: d->base=R(1)<<16|(R(2)&0xffff); reseg(c,b); break;
  case 8: d->limit=R(1)<<16|(R(2)&0xffff); break; case 9: break;
  case 0xa: { int s=dalloc(1); gdt[s>>3]=*d; gdt[s>>3].used=1; R(0)=s; break; }
  case 0xb: { u32 a=SB(0)+R(7); u32 l=d->limit; int g=l>0xfffff; if(g)l>>=12; w16(a,l); w16(a+2,d->base); MEM[a+4]=d->base>>16; MEM[a+5]=0xf2; MEM[a+6]=(g?0xc0:0x40)|l>>16; MEM[a+7]=d->base>>24; break; }
  case 0xc: { u32 a=SB(0)+R(7); d->base=r16(a+2)|MEM[a+4]<<16|MEM[a+7]<<24; d->limit=r16(a)|(MEM[a+6]&15)<<16; if(MEM[a+6]&0x80) d->limit=d->limit<<12|0xfff; reseg(c,b); break; }
  case 0xd: d->used=1; break;
  case 0x100: { u32 sel; u32 s=dosalloc(b,&sel); if(!s){c->cf=1;R(0)=8;R(3)=0;} else { R(0)=(R(0)&0xffff0000)|s; R(2)=sel; } break; }
  case 0x101: case 0x102: break;
  case 0x200: W16(1,rmvec[b&255]>>16); W16(2,rmvec[b&255]); break; case 0x201: rmvec[b&255]=R(1)<<16|(R(2)&0xffff); break;
  case 0x202: W16(1,CSEL); R(2)=DEFINT|0xfff; break; case 0x203: break;
  case 0x204: W16(1,pmvec[b&255].sel); R(2)=pmvec[b&255].off; break;
  case 0x205: pmvec[b&255].off=R(2); pmvec[b&255].sel=R(1); if(trace) fprintf(stderr,"setvec %x -> %x\n",b&255,R(2)); break;
  case 0x300: { u32 a=SB(0)+R(7); u32 r[8]; for(int i=0;i<8;i++) r[i]=r32(a+4*i); u32 es=r16(a+0x22); // edi esi ebp - ebx edx ecx eax
     u32 n=b&0xff; if(n==0x10) int10(&r[7],&r[4],&r[6],&r[5],es*16+(r[0]&0xffff)); else if(n==0x2f) int2f(&r[7],&r[4],&r[6],es*16+(r[4]&0xffff)); else if(trace) fprintf(stderr,"simulate int %x ax=%x\n",n,r[7]);
     for(int i=4;i<8;i++) w32(a+4*i,r[i]); break; }
  case 0x301: case 0x302: if(trace) fprintf(stderr,"RM call ignored\n"); break;
  case 0x303: R(1)=0xf000;R(2)=0x100; break; case 0x304: case 0x305: case 0x306: break;
  case 0x400: R(0)=0x005a; R(3)=1; R(1)=4; R(2)=0x870; break;
  case 0x500: { u32 a=SB(0)+R(7); for(int i=0;i<12;i++) w32(a+4*i,0xffffffff); u32 f=HEAP1-HEAP0; for(int i=0;i<nblk;i++) f-=blk[i].n; w32(a,f); w32(a+4,f>>12); w32(a+8,f>>12); w32(a+12,f>>12); w32(a+16,f>>12); w32(a+20,f>>12); w32(a+24,f>>12); break; }
  case 0x501: { u32 a=xalloc(R(3)<<16|(R(1)&0xffff)); if(!a){c->cf=1;R(0)=0x8013;break;} W16(3,a>>16); W16(1,a); W16(6,a>>16); W16(7,a); break; }
  case 0x502: if(!xfree(R(6)<<16|(R(7)&0xffff))) {c->cf=1;R(0)=0x8023;} break;
  case 0x503: { u32 o=R(6)<<16|(R(7)&0xffff),n=R(3)<<16|(R(1)&0xffff),os=xsize(o); if(!os){c->cf=1;R(0)=0x8023;break;} u32 a=xalloc(n); if(!a){c->cf=1;R(0)=0x8013;break;} memcpy(MEM+a,MEM+o,os<n?os:n); xfree(o); W16(3,a>>16); W16(1,a); W16(6,a>>16); W16(7,a); break; }
  case 0x600: case 0x601: case 0x602: case 0x603: case 0x702: case 0x703: break; case 0x604: R(3)=0; R(1)=4096; break;
  case 0x800: break; case 0x801: break;
  case 0x900: WL(0,c->iflag); c->iflag=0; break; case 0x901: WL(0,c->iflag); c->iflag=1; break; case 0x902: WL(0,c->iflag); break;
  default: if(trace) fprintf(stderr,"int31 %04x unhandled\n",ax); c->cf=1; R(0)=0x8001; } }
void do_int(CPU*c,u32 n){
  if(UNLIKELY(irq_pending)&&c->iflag) service_irq(c);
  switch(n){ case 0x10: { u32 a=R(0),b=R(3),x=R(1),d=R(2); int10(&a,&b,&x,&d,SB(0)+R(7)); R(0)=a;R(3)=b;R(1)=x;R(2)=d; break; }
  case 0x16: int16(c); break; case 0x21: int21(c); break; case 0x31: int31(c); break;
  case 0x2f: int2f(&R(0),&R(3),&R(1),SB(0)+R(3)); break; case 0x33: if((R(0)&0xffff)==0) W16(0,0); else if((R(0)&0xffff)==3){W16(3,0);} break;
  case 0x11: R(0)=0x21; break; case 0x12: R(0)=640; break; case 0x1a: R(1)=r16(0x46e); R(2)=r16(0x46c); break; case 0x67: WH(0,0x80); break;
  default: if(trace) fprintf(stderr,"int %x ax=%x\n",n,R(0)); } }
double rf80(u32 a){ u64 m=r64(a); u32 e=r16(a+8); if(!m&&!(e&0x7fff)) return 0; double d=ldexp((double)m,(int)(e&0x7fff)-16383-63); return e&0x8000?-d:d; }
void wf80(u32 a,double d){ int e; double f=frexp(fabs(d),&e); if(d==0){w64(a,0);w16(a+8,0);return;} w64(a,(u64)ldexp(f,64)); w16(a+8,(e-1+16383)|(d<0?0x8000:0)); }
// ---- start-up
extern char data_dir[],save_dir[]; extern const unsigned char image_bin[]; 
void rt_start(void){
#ifdef _WIN32
  mem_reserve(); SetUnhandledExceptionFilter(segv); timeBeginPeriod(1);
#else
  if(mmap(MEM,1ull<<32,PROT_NONE,MAP_FIXED|MAP_PRIVATE|MAP_ANON|MAP_NORESERVE,-1,0)!=MEM) fatal("cannot reserve guest memory");
  mprotect(MEM,0x7400000,PROT_READ|PROT_WRITE);
  struct sigaction sa={0}; sa.sa_sigaction=segv; sa.sa_flags=SA_SIGINFO; sigaction(SIGSEGV,&sa,0); sigaction(SIGBUS,&sa,0);
#endif
  char p[1100]; snprintf(p,sizeof p,"%s/image.bin",data_dir); FILE*f=fopen(p,"rb"); if(!f) fatal("missing %s",p); fread(MEM+0x410000,1,0x100000,f); fclose(f);
  ws_init();
  for(int i=0;i<fn_count;i++) jt[fn_table[i].addr-JB]=fn_table[i].fn;
  for(int i=0;i<256;i++){ pmvec[i].off=DEFINT|i; pmvec[i].sel=CSEL; rmvec[i]=0xf0000000|i; }
  for(int i=0;i<64;i++) fds[i]=-1; for(int i=0;i<5;i++) fds[i]=0;
  gdt[CSEL>>3]=(Desc){0,~0u,1}; gdt[DSEL>>3]=(Desc){0,~0u,1}; gdt[PSEL>>3]=(Desc){0x1000,0xff,1}; gdt[ESEL>>3]=(Desc){0x1100,0xff,1};
  w16(0x1000+0x2c,ESEL); w16(0x1002,0x9fff); MEM[0x1080]=0; MEM[0x1081]=13;
  memcpy(MEM+0x1100,"PATH=C:\\\0\0\1\0C:\\MAIN.EXE\0",27);
  w8(0x449,3); w16(0x44a,80); 
  CPU*c=&cpu; c->fcw=0x37f; load_seg(c,0,PSEL); load_seg(c,1,CSEL); load_seg(c,2,DSEL); load_seg(c,3,DSEL); load_seg(c,4,0); load_seg(c,5,0);
  R(4)=guest_stack; c->iflag=1; c->eip=guest_entry;
  pthread_t th; pthread_create(&th,0,ticker,0);
  dispatch(c);
  fprintf(stderr,"guest returned\n"); }
// per-service guest housekeeping: the 120 Hz tick counter the sound timer used to bump
void guest_tick(CPU*c){ static u64 t0; u64 t=now_us(); if(!t0)t0=t; w32(0x4f0558,(u32)((t-t0)*120/1000000)); }
void unwind(CPU*c,u32 ra){ if(trace) fprintf(stderr,"unwind: at %x got %x esp %x\n",ra-JB,c->eip-JB,R(4)); }
