// Takes the player's own copy of the game (a folder, a zip such as eXoDOS's, or a CD image) and makes the
// folder the program plays from: the game files, image.bin (MAIN.EXE as DOS would load it) and the CD music as MP3.
// The source is only read. Everything is built in a temporary folder first, so a failed import never harms a working one.
#include "import.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <lame/lame.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p,m) _mkdir(p)
#endif
#define PATHN 2048
#define SEC 2352
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
static u32 le16(const u8*p){ return p[0]|p[1]<<8; }
static u32 le32(const u8*p){ return p[0]|p[1]<<8|p[2]<<16|(u32)p[3]<<24; }
static u64 le64(const u8*p){ return le32(p)|(u64)le32(p+4)<<32; }

// The one version of the game the program was translated from.
#define EXE_CRC 0x86527d96u
static const struct{ const char*n; u32 size,crc; int need; } files[]={
  {"MAIN.EXE",977125,EXE_CRC,1},{"SIDELINE.PKS",167176798,0x9899b555,1},{"SOUND.DPF",296872,0xa48ccbaf,1},{"MUSIC.MPF",149640,0x0193694e,1},
  {"SIDELINE.CD",7412,0xa3e91abb,1},{"APIFONT.FNT",4104,0xd76d438f,1},{"API4GW.INI",1057,0x950bc253,0},{"RANK.DAT",137,0x11e0ef85,0},{"SIDELI95.CFG",87,0xcb6d2a25,0}};
#define NFILES (int)(sizeof files/sizeof*files)
#define IMAGE_SIZE 987200
#define IMAGE_CRC 0x24cccf0bu
// The original setup program writes this file: sound card on, music from the CD.
static const u8 config[88]={0,2,10,12,88,64,96,193,129,8,1,32,16,200,32,33,128,0,14,35,34,19,8,77,224,50,129,205,4,118,16,136,67,160,10,129,16,19,126,4,0,8,137,64,40,2,151,8,108,34,16,151,192,78,2,109,8,28,32,80,64,204,128,128,80,6,212,25,144,128,64,159,0,120,242,4,0,148,104,192,144,0,108,246,20,184,48,32};
// Where the music tracks start on that CD, for an image without its .cue file.
static const u32 known[]={0,92817,116841,141116,164521,188704,212986,237130,262864,286471};
#define NTRACKS 9

volatile int import_percent;
static u64 done_,total_; static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER;
static void step(u64 n){ pthread_mutex_lock(&mx); done_+=n; int p=total_?(int)(done_*100/total_):0; import_percent=p>99?99:p; pthread_mutex_unlock(&mx); }
static char message[400]; static int fail(const char*f,...){ if(!message[0]){ va_list a; va_start(a,f); vsnprintf(message,sizeof message,f,a); va_end(a); } return 0; }
int import_wrong_copy;
static int full(void){ import_wrong_copy=0; return fail("Couldn't write the game files. Is there enough free space?"); }

static u32 crct[256]; static u32 crc(u32 c,const u8*p,size_t n){ if(!crct[1]) for(u32 i=0;i<256;i++){ u32 v=i; for(int k=0;k<8;k++) v=v>>1^(v&1?0xedb88320u:0); crct[i]=v; } c=~c; while(n--) c=crct[(c^*p++)&255]^c>>8; return ~c; }

// ---- what the source holds
typedef struct{ char path[PATHN],name[300]; u64 size,at,packed; u32 crc; int method,zip; }Entry;   // zip: path is the archive, name the file in it
static Entry*en; static int nen,cap,seen; static char tmpdir[PATHN]; static int ntmp;
static const char*base(const char*p){ const char*b=p; for(;*p;p++) if(*p=='/'||*p=='\\') b=p+1; return b; }
static int ext(const char*n,const char*e){ size_t a=strlen(n),b=strlen(e); return a>b&&!strcasecmp(n+a-b,e); }
static int wanted(const char*n){ const char*b=base(n); if(*b=='.') return 0; for(int i=0;i<NFILES;i++) if(!strcasecmp(b,files[i].n)) return 1; return ext(b,".cue")||ext(b,".bin")||ext(b,".img")||ext(b,".iso"); }
static Entry*add(void){ if(nen==cap){ cap=cap?cap*2:64; en=realloc(en,cap*sizeof*en); } memset(&en[nen],0,sizeof*en); return &en[nen++]; }
static u64 fsize(FILE*f){ fseeko(f,0,SEEK_END); return ftello(f); }

static int scan_zip(const char*path){
  FILE*f=fopen(path,"rb"); if(!f) return fail("Couldn't open %s.",base(path));
  u64 n=fsize(f); u32 t=n<66000?(u32)n:66000; u8*b=malloc(t+1),h[64]; int ok=0; u64 cd=0,cnt=0;
  fseeko(f,n-t,SEEK_SET); if(fread(b,1,t,f)==t) for(int i=(int)t-22;i>=0;i--) if(le32(b+i)==0x06054b50){ ok=1; cnt=le16(b+i+10); cd=le32(b+i+16);
    if(i>=20&&le32(b+i-20)==0x07064b50){ fseeko(f,le64(b+i-12),SEEK_SET); if(fread(h,1,56,f)==56&&le32(h)==0x06064b50){ cnt=le64(h+32); cd=le64(h+48); } } break; }
  free(b); if(!ok){ fclose(f); return fail("%s isn't a zip file, or it's damaged.",base(path)); }
  fseeko(f,cd,SEEK_SET);
  while(cnt--){ u8 x[65536]; char nm[1024]; if(fread(h,1,46,f)!=46||le32(h)!=0x02014b50) break; u32 nl=le16(h+28),xl=le16(h+30),cl=le16(h+32),k=nl<1023?nl:1023;
    if(fread(nm,1,k,f)!=k) break; nm[k]=0; fseeko(f,nl-k,SEEK_CUR); if(fread(x,1,xl,f)!=xl) break; fseeko(f,cl,SEEK_CUR);
    if(!wanted(nm)) continue;
    if(le16(h+8)&1){ fclose(f); return fail("%s is protected by a password. Extract it first.",base(path)); }
    Entry*e=add(); snprintf(e->path,PATHN,"%s",path); snprintf(e->name,sizeof e->name,"%s",k<300?nm:base(nm)); e->zip=1; e->method=le16(h+10); e->crc=le32(h+16); e->packed=le32(h+20); e->size=le32(h+24); e->at=le32(h+42);
    for(u32 i=0;i+4<=xl;i+=4+le16(x+i+2)) if(le16(x+i)==1){ u32 q=i+4; if(e->size==0xffffffff&&q+8<=xl){ e->size=le64(x+q); q+=8; } if(e->packed==0xffffffff&&q+8<=xl){ e->packed=le64(x+q); q+=8; } if(e->at==0xffffffff&&q+8<=xl) e->at=le64(x+q); } }
  fclose(f); return 1; }
static void scan_dir(const char*d,int depth,char*zip){
  DIR*h=opendir(d); if(!h) return; struct dirent*e;
  while((e=readdir(h))&&seen<100000){ if(e->d_name[0]=='.') continue; seen++; char p[PATHN]; if(snprintf(p,PATHN,"%s/%s",d,e->d_name)>=PATHN) continue; struct stat st; if(stat(p,&st)) continue;
    if(S_ISDIR(st.st_mode)){ if(depth<6) scan_dir(p,depth+1,zip); }
    else if(wanted(p)){ Entry*x=add(); snprintf(x->path,PATHN,"%s",p); snprintf(x->name,sizeof x->name,"%s",e->d_name); x->size=st.st_size; }
    else if(ext(p,".zip")&&!*zip){ char l[300]; int i=0; for(;e->d_name[i]&&i<299;i++) l[i]=(char)tolower((u8)e->d_name[i]); l[i]=0; if(strstr(l,"sideline")||strstr(l,"side line")) snprintf(zip,PATHN,"%s",p); } }
  closedir(h); }

// ---- inflate (RFC 1951), from one file to another
typedef struct{ FILE*i,*o; u64 left,out; u8 in[65536],w[65536]; u32 ip,in_n,wp,crc; u64 b; int n,err; }Z;
static void zfill(Z*z){ while(z->n<=48){ if(z->ip==z->in_n){ u32 k=z->left<65536?(u32)z->left:65536; z->in_n=k?(u32)fread(z->in,1,k,z->i):0; z->left-=z->in_n; z->ip=0; if(!z->in_n){ if(z->n<=0) z->err=1; return; } } z->b|=(u64)z->in[z->ip++]<<z->n; z->n+=8; } }
static u32 zbits(Z*z,int k){ if(z->n<k) zfill(z); if(z->n<k){ z->err=1; return 0; } u32 v=(u32)(z->b&((1ull<<k)-1)); z->b>>=k; z->n-=k; return v; }
static void zflush(Z*z){ if(!z->wp) return; if(fwrite(z->w,1,z->wp,z->o)!=z->wp) z->err=2; z->crc=crc(z->crc,z->w,z->wp); step(z->wp); }
static inline void zput(Z*z,u8 c){ z->w[z->wp++]=c; z->out++; if(z->wp==65536){ zflush(z); z->wp=0; } }
static int zcodes(const u8*l,int n,u16*t){ int c[16]={0},nx[16],k=0; for(int i=0;i<n;i++) c[l[i]]++; c[0]=0; for(int i=1;i<16;i++){ k=(k+c[i-1])<<1; nx[i]=k; if(k+c[i]>1<<i) return 0; } memset(t,0,65536);
  for(int s=0;s<n;s++) if(l[s]){ u32 v=nx[l[s]]++,r=0; for(int i=0;i<l[s];i++) r|=(v>>i&1)<<(l[s]-1-i); for(u32 q=r;q<32768;q+=1u<<l[s]) t[q]=(u16)(s<<4|l[s]); } return 1; }
static int zsym(Z*z,const u16*t){ if(z->n<15) zfill(z); u32 v=t[z->b&32767]; int l=v&15; if(!l||l>z->n){ z->err=1; return 0; } z->b>>=l; z->n-=l; return v>>4; }
static int inflate_(Z*z){
  static const u16 lb[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258},db[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
  static const u8 le[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0},od[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
  u16*lt=malloc(65536),*dt=malloc(65536); int last=0;
  while(!last&&!z->err){ last=zbits(z,1); int ty=zbits(z,2); u8 l[320]={0};
    if(ty==0){ zbits(z,z->n&7); u32 n=zbits(z,16),m=zbits(z,16); if((n^m)!=0xffff) z->err=1; while(n--&&!z->err) zput(z,(u8)zbits(z,8)); continue; }
    if(ty==1){ for(int i=0;i<288;i++) l[i]=i<144?8:i<256?9:i<280?7:8; zcodes(l,288,lt); memset(l,5,30); zcodes(l,30,dt); }
    else if(ty==2){ int hl=zbits(z,5)+257,hd=zbits(z,5)+1,hc=zbits(z,4)+4,i; for(i=0;i<hc;i++) l[od[i]]=(u8)zbits(z,3); if(!zcodes(l,19,lt)){ z->err=1; break; } memset(l,0,sizeof l);
      for(i=0;i<hl+hd&&!z->err;){ int s=zsym(z,lt); if(s<16){ l[i++]=(u8)s; continue; } int p=0,r=s==16?3+zbits(z,2):s==17?3+zbits(z,3):11+zbits(z,7); if(s==16){ if(!i){ z->err=1; break; } p=l[i-1]; } if(i+r>hl+hd){ z->err=1; break; } while(r--) l[i++]=(u8)p; }
      if(z->err||!zcodes(l+hl,hd,dt)||!zcodes(l,hl,lt)){ z->err=1; break; } }
    else { z->err=1; break; }
    while(!z->err){ int s=zsym(z,lt); if(z->err||s==256) break; if(s<256){ zput(z,(u8)s); continue; } s-=257; if(s>28){ z->err=1; break; } u32 n=lb[s]+zbits(z,le[s]); int d=zsym(z,dt); if(d>29){ z->err=1; break; } u32 o=db[d]+zbits(z,d<4?0:(d>>1)-1);
      if(o>z->out){ z->err=1; break; } while(n--) zput(z,z->w[(z->wp-o)&65535]); } }
  if(!z->err) zflush(z); free(lt); free(dt); return z->err; }

// Opens an entry for reading at any place: *at is where it starts in the file. A compressed one is unpacked to the temporary folder once.
static FILE*openent(Entry*e,u64*at){
  *at=0; FILE*f=fopen(e->path,"rb"); if(!f){ fail("Couldn't read %s.",base(e->path)); return 0; } if(!e->zip) return f;
  u8 h[30]; fseeko(f,e->at,SEEK_SET); if(fread(h,1,30,f)!=30||le32(h)!=0x04034b50){ fclose(f); fail("%s is damaged.",base(e->path)); return 0; }
  u64 d=e->at+30+le16(h+26)+le16(h+28); if(e->method==0){ *at=d; return f; }
  if(e->method!=8){ fclose(f); fail("%s uses a compression this app can't read. Extract it first.",base(e->path)); return 0; }
  char p[PATHN+32]; snprintf(p,sizeof p,"%s/unpacked%d",tmpdir,ntmp++); FILE*o=fopen(p,"wb"); if(!o){ fclose(f); full(); return 0; }
  fseeko(f,d,SEEK_SET); Z*z=calloc(1,sizeof*z); z->i=f; z->o=o; z->left=e->packed; int r=inflate_(z); if(!r&&(z->out!=e->size||z->crc!=e->crc)) r=1; free(z); if(fclose(o)&&!r) r=2; fclose(f);
  if(r){ if(r==2) full(); else fail("%s is damaged.",base(e->path)); return 0; }
  snprintf(e->path,PATHN,"%s",p); e->zip=0; return fopen(p,"rb"); }

// ---- CD images
typedef struct{ int e; u32 from,to; int audio; }Track;          // entry holding it, sectors
typedef struct{ int data,ss,so; u32 root,rootn; Track t[100]; int n; }Disc;    // data: entry, sector size and offset of its contents
static Disc*discs; static int nd;
static int disc_read(FILE*f,u64 at,const Disc*d,u32 lba,u8*o){ fseeko(f,at+(u64)lba*d->ss+d->so,SEEK_SET); return fread(o,1,2048,f)==2048; }
static int iso_open(Disc*d,int e){ static const int fm[3][2]={{2352,16},{2048,0},{2352,24}}; u64 at; FILE*f=openent(&en[e],&at); if(!f) return 0; u8 s[2048]; int ok=0;
  for(int i=0;i<3&&!ok;i++){ d->ss=fm[i][0]; d->so=fm[i][1]; if(disc_read(f,at,d,16,s)&&!memcmp(s,"\1CD001",6)) ok=1; }
  if(ok){ d->data=e; d->root=le32(s+158); d->rootn=le32(s+166); } fclose(f); return ok; }
static int iso_find(FILE*f,u64 at,const Disc*d,const char*n,u32*lba,u32*size){ u8 s[2048]; if(d->rootn>1<<20) return 0;
  for(u32 k=0;k<(d->rootn+2047)/2048;k++){ if(!disc_read(f,at,d,d->root+k,s)) return 0; for(int o=0;o+33<2048&&s[o]>33&&o+s[o]<=2048;o+=s[o]){ int l=s[o+32]; if(33+l>s[o]) continue; char m[256]; memcpy(m,s+o+33,l); m[l]=0; char*q=strchr(m,';'); if(q)*q=0; if(!(s[o+25]&2)&&!strcasecmp(m,n)){ *lba=le32(s+o+2); *size=le32(s+o+10); return 1; } } }
  return 0; }
static int sibling(int cue,const char*n){ // the file a .cue names, next to it
  for(int i=0;i<nen;i++){ Entry*a=&en[i],*c=&en[cue]; const char*x=c->zip?c->name:c->path,*y=a->zip?a->name:a->path; size_t l=base(x)-x; if((size_t)(base(y)-y)==l&&!strncmp(x,y,l)&&!strcasecmp(base(y),base(n))&&(!c->zip||!strcmp(a->path,c->path))) return i; } return -1; }
static void read_cue(int c){
  u64 at; if(en[c].size>200000) return; Entry e0=en[c]; FILE*f=openent(&en[c],&at); en[c]=e0; if(!f) return; char*t=calloc(1,en[c].size+1); fseeko(f,at,SEEK_SET); fread(t,1,en[c].size,f); fclose(f);
  Disc d; memset(&d,0,sizeof d); d.data=-1; int e=-1,plain=0; Track*k=0;
  for(char*l=strtok(t,"\r\n");l;l=strtok(0,"\r\n")){ while(*l==' '||*l=='\t'||(u8)*l==0xef||(u8)*l==0xbb||(u8)*l==0xbf) l++; char a[64]; int no,m,s,fr;
    if(!strncasecmp(l,"FILE",4)){ char*q=strchr(l,'"'),*r=q?strrchr(q+1,'"'):0; char n[600]; if(r){ *r=0; snprintf(n,sizeof n,"%s",q+1); q=r+1; } else { if(sscanf(l+4," %599s",n)!=1) continue; q=l+4; } for(char*p=q;*p;p++) *p=(char)toupper((u8)*p); plain=strstr(q,"BINARY")!=0; e=sibling(c,n); k=0; }
    else if(sscanf(l,"TRACK %d %63s",&no,a)==2){ k=0; if(d.n<99){ k=&d.t[d.n++]; memset(k,0,sizeof*k); k->e=e; k->audio=!strcasecmp(a,"AUDIO")&&plain&&no==d.n; if(!k->audio&&d.data<0&&e>=0) iso_open(&d,e); } }
    else if(k&&sscanf(l,"INDEX %d %d:%d:%d",&no,&m,&s,&fr)==4&&no==1) k->from=(m*60+s)*75+fr; }
  free(t);
  for(int i=0;i<d.n;i++) if(d.t[i].e>=0) d.t[i].to=i+1<d.n&&d.t[i+1].e==d.t[i].e?d.t[i+1].from:(u32)(en[d.t[i].e].size/SEC);
  if(d.data>=0&&(d.ss==SEC||d.n==0||d.t[0].e!=d.t[d.n-1].e||d.n==1)) discs[nd++]=d; }
static int has_music(const Disc*d){ if(d->n<NTRACKS) return 0; for(int i=1;i<NTRACKS;i++) if(!d->t[i].audio||d->t[i].e<0||d->t[i].to<=d->t[i].from) return 0; return 1; }
static void find_discs(void){
  int n=nen; discs=calloc(n+1,sizeof*discs); nd=0;
  for(int i=0;i<n;i++) if(ext(en[i].name,".cue")) read_cue(i);
  for(int i=0;i<n;i++){ if(!ext(en[i].name,".bin")&&!ext(en[i].name,".img")&&!ext(en[i].name,".iso")) continue; int used=0; for(int k=0;k<nd;k++){ if(discs[k].data==i) used=1; for(int j=0;j<discs[k].n;j++) if(discs[k].t[j].e==i) used=1; } if(used) continue;
    if(en[i].size<files[1].size) continue; Disc*d=&discs[nd]; if(!iso_open(d,i)){ memset(d,0,sizeof*d); continue; } nd++;
    if(en[i].size==(u64)known[NTRACKS]*SEC){ d->n=NTRACKS; for(int k=0;k<NTRACKS;k++) d->t[k]=(Track){i,known[k],known[k+1],k>0}; } } }

// ---- game files
// Copies one candidate; 1 if it's the right file. *found tells that a file of that name exists.
static int copy(FILE*f,u64 at,const Disc*d,u32 lba,u32 size,int k,const char*dir){
  char p[PATHN+64]; snprintf(p,sizeof p,"%s/%s",dir,files[k].n); FILE*o=fopen(p,"wb"); if(!o) return full(); u8 b[65536]; u32 c=0; int ok=1;
  if(!d) fseeko(f,at,SEEK_SET);
  for(u32 n=size;n&&ok;){ u32 w=0; if(d){ while(w<65536&&w<n){ if(!disc_read(f,at,d,lba++,b+w)){ ok=0; break; } w+=2048; } if(w>n) w=n; } else { w=n<65536?n:65536; if(fread(b,1,w,f)!=w) ok=0; }
    if(!ok) break; c=crc(c,b,w); if(fwrite(b,1,w,o)!=w) ok=full(); n-=w; step(w); }
  if(fclose(o)&&ok) ok=full(); if(ok&&c!=files[k].crc) ok=0; if(!ok) remove(p); return ok; }
static int get(int k,const char*dir,int*found){ *found=0;
  for(int i=0;i<nd;i++){ u64 at; FILE*f=openent(&en[discs[i].data],&at); if(!f) return 0; u32 l,s; int ok=0; if(iso_find(f,at,&discs[i],files[k].n,&l,&s)){ *found=1; if(s==files[k].size) ok=copy(f,at,&discs[i],l,s,k,dir); } fclose(f); if(ok) return 1; if(message[0]) return 0; }
  for(int i=0;i<nen;i++) if(!strcasecmp(base(en[i].name),files[k].n)){ *found=1; if(en[i].size!=files[k].size) continue; u64 at; FILE*f=openent(&en[i],&at); if(!f) return 0; int ok=copy(f,at,0,0,files[k].size,k,dir); fclose(f); if(ok) return 1; if(message[0]) return 0; }
  return 0; }

// MAIN.EXE is a "linear executable": puts its three objects in memory and applies the fixups,
// like the DOS extender (tools/le.py). The program keeps the game's memory 4 MB up (JB in rt.c).
static int make_image(const char*dir){
  char p[PATHN+64]; snprintf(p,sizeof p,"%s/MAIN.EXE",dir); u32 n=files[0].size; u8*d=malloc(n); FILE*f=fopen(p,"rb"); if(!f||fread(d,1,n,f)!=n){ if(f) fclose(f); free(d); return fail("Couldn't read MAIN.EXE."); } fclose(f); remove(p);
  // the file is the known one (its checksum was compared), so its offsets can be trusted
  u8*h=d+le32(d+0x3c); u32 np=le32(h+0x14),ps=le32(h+0x28),lp=le32(h+0x2c),ot=le32(h+0x40),no=le32(h+0x44),pm=le32(h+0x48),fp=le32(h+0x68),fr=le32(h+0x6c),dp=le32(h+0x80);
  u32 top=0; for(u32 i=0;i<no;i++){ u8*o=h+ot+24*i; u32 e=le32(o)+le32(o+4)+le32(o+16)*ps; if(e>top) top=e; } u8*m=calloc(1,top+0x1000);
  for(u32 i=0;i<no;i++){ u8*o=h+ot+24*i; for(u32 q=0;q<le32(o+16);q++){ u8*x=h+pm+4*(le32(o+12)-1+q); u32 e=x[0]<<16|x[1]<<8|x[2]; if(e) memcpy(m+le32(o+4)+q*ps,d+dp+(e-1)*ps,e==np?lp:ps); } }
  for(u32 i=0;i<no;i++){ u8*o=h+ot+24*i; for(u32 pg=0;pg<le32(o+16);pg++){ u8*x=h+fp+4*(le32(o+12)-1+pg),*q=h+fr+le32(x),*end=h+fr+le32(x+4); u32 b=le32(o+4)+pg*ps;
    while(q<end){ int s=q[0],fl=q[1],c=1; u8*at=q+2; q+=4; if(s&0x20){ c=*at; q=at+1; } int ob; if(fl&0x40){ ob=le16(q); q+=2; } else ob=*q++; u32 to=0; if((s&15)!=2){ if(fl&0x10){ to=le32(q); q+=4; } else { to=le16(q); q+=2; } } if(s&0x20){ at=q; q+=2*c; }
      u32 t=le32(h+ot+24*(ob-1)+4)+to; for(int j=0;j<c;j++){ u32 a=b+(int16_t)le16(at+2*j),v=(s&15)==8?t-a-4:t+0x400000; int k=s&15,sel=ob==1?0x168:0x178; if(k>=6){ m[a]=v; m[a+1]=v>>8; m[a+2]=v>>16; m[a+3]=v>>24; if(k==6){ m[a+4]=sel; m[a+5]=sel>>8; } } else { m[a]=sel; m[a+1]=sel>>8; } } } } }
  int ok=crc(0,m+0x10000,IMAGE_SIZE)==IMAGE_CRC; if(!ok) fail("Couldn't prepare MAIN.EXE.");
  if(ok){ snprintf(p,sizeof p,"%s/image.bin",dir); f=fopen(p,"wb"); ok=f&&fwrite(m+0x10000,1,IMAGE_SIZE,f)==IMAGE_SIZE; if(f&&fclose(f)) ok=0; if(!ok) full(); }
  free(d); free(m); return ok; }

// ---- music: one thread per track
typedef struct{ Entry*e; Track t; int no; const char*dir; int ok; }Job;
static void*encode(void*a){ Job*j=a; FILE*f=fopen(j->e->path,"rb"),*o=0; u64 at=0; char p[PATHN+64]; lame_t g=0; u8*s=malloc(SEC*64),*m=malloc(262144); snprintf(p,sizeof p,"%s/music/track%02d.mp3",j->dir,j->no);
  if(f&&j->e->zip){ u8 h[30]; fseeko(f,j->e->at,SEEK_SET); if(fread(h,1,30,f)==30) at=j->e->at+30+le16(h+26)+le16(h+28); }
  if(f&&(o=fopen(p,"wb+"))&&(g=lame_init())){ lame_set_in_samplerate(g,44100); lame_set_num_channels(g,2); lame_set_VBR(g,vbr_default); lame_set_VBR_quality(g,2); lame_set_bWriteVbrTag(g,1); lame_set_write_id3tag_automatic(g,0);
    int ok=lame_init_params(g)>=0; fseeko(f,at+(u64)j->t.from*SEC,SEEK_SET);
    for(u32 n=j->t.to-j->t.from;n&&ok;){ u32 k=n<64?n:64; if(fread(s,SEC,k,f)!=k){ ok=0; break; } int r=lame_encode_buffer_interleaved(g,(short*)s,k*588,m,262144); if(r<0||fwrite(m,1,r,o)!=(size_t)r) ok=0; n-=k; step((u64)k*SEC); }
    if(ok){ int r=lame_encode_flush(g,m,262144); if(r<0||fwrite(m,1,r,o)!=(size_t)r) ok=0; size_t z=lame_get_lametag_frame(g,m,262144); if(ok&&z&&z<=262144){ rewind(o); if(fwrite(m,1,z,o)!=z) ok=0; } } j->ok=ok; }
  if(g) lame_close(g); if(o&&fclose(o)) j->ok=0; if(f) fclose(f); free(s); free(m); return 0; }
static int make_music(const Disc*d,const char*dir){
  char p[PATHN+64]; snprintf(p,sizeof p,"%s/music",dir); mkdir(p,0755); Job j[NTRACKS]; pthread_t th[NTRACKS]; int run[NTRACKS]={0},ok=1; memset(j,0,sizeof j);
  for(int i=1;i<NTRACKS;i++){ u64 at; Track t=d->t[i]; FILE*f=openent(&en[t.e],&at); if(!f) return 0; fclose(f); j[i]=(Job){&en[t.e],t,i+1,dir,0}; }   // unpacks what's compressed, before the threads
  for(int i=1;i<NTRACKS;i++){ run[i]=!pthread_create(&th[i],0,encode,&j[i]); if(!run[i]) encode(&j[i]); }
  for(int i=1;i<NTRACKS;i++){ if(run[i]) pthread_join(th[i],0); ok&=j[i].ok; }
  return ok?1:fail("Couldn't convert the CD music. Is there enough free space?"); }

// ----
static void wipe(const char*d){ DIR*h=opendir(d); if(!h) return; struct dirent*e; while((e=readdir(h))){ if(!strcmp(e->d_name,".")||!strcmp(e->d_name,"..")) continue; char p[PATHN*2]; snprintf(p,sizeof p,"%s/%s",d,e->d_name); struct stat st; if(!stat(p,&st)&&S_ISDIR(st.st_mode)) wipe(p); else remove(p); } closedir(h); rmdir(d); }
static int is(const char*dir,const char*n,long long size){ char p[PATHN]; struct stat st; snprintf(p,PATHN,"%s/%s",dir,n); return !stat(p,&st)&&(size<0?st.st_size>0:st.st_size==size); }
int import_ready(const char*dir){ if(!is(dir,"image.bin",IMAGE_SIZE)||!is(dir,"SIDELINE.CFG",-1)) return 0; for(int i=1;i<NFILES;i++) if(files[i].need&&!is(dir,files[i].n,files[i].size)) return 0; return 1; }
int import_has_music(const char*dir){ for(int i=2;i<=NTRACKS;i++){ char n[32]; snprintf(n,sizeof n,"music/track%02d.mp3",i); if(!is(dir,n,-1)) return 0; } return 1; }

static int work(const char*src,const char*dir){
  struct stat st; if(stat(src,&st)) return fail("Couldn't open %s.",base(src));
  if(S_ISDIR(st.st_mode)){ char zip[PATHN]=""; scan_dir(src,0,zip); int any=0; for(int i=0;i<nen;i++) if(!strcasecmp(base(en[i].name),"SIDELINE.PKS")||en[i].size>=files[1].size) any=1; if(!any&&*zip&&!scan_zip(zip)) return 0; }
  else if(ext(src,".zip")){ if(!scan_zip(src)) return 0; }
  else if(ext(src,".7z")||ext(src,".rar")) return fail("This app opens .zip archives only. Extract this one first, then choose its folder.");
  else { char d[PATHN]; snprintf(d,PATHN,"%s",src); d[base(d)-d]=0; if(!*d) strcpy(d,"."); // one file: an image, its .cue or MAIN.EXE. The rest is next to it.
    DIR*h=opendir(d); struct dirent*e; while(h&&(e=readdir(h))) if(wanted(e->d_name)){ char p[PATHN]; if(snprintf(p,PATHN,"%s/%s",d,e->d_name)>=PATHN||stat(p,&st)||S_ISDIR(st.st_mode)) continue; Entry*x=add(); snprintf(x->path,PATHN,"%s",p); snprintf(x->name,sizeof x->name,"%s",e->d_name); x->size=st.st_size; } if(h) closedir(h); }
  // an estimate for the progress bar: unpacking the image, the big file, the music
  total_=files[1].size+(u64)(known[NTRACKS]-known[1])*SEC; for(int i=0;i<nen;i++) if(en[i].zip&&en[i].method&&en[i].size>=files[1].size) total_+=en[i].size;
  find_discs(); if(message[0]) return 0;
  for(int k=0;k<NFILES;k++){ int found; if(get(k,dir,&found)) continue; if(message[0]) return 0; if(!files[k].need) continue;
    if(k==0) return found?fail("This is another version of SideLine. The app needs the 1996 CD release."):fail("SideLine wasn't found there. The game needs its CD image: choose the folder or zip that holds it.");
    return found?fail("%s is damaged, or from another version of the game.",files[k].n):fail("%s is missing there. It's on the game's CD: choose the folder or zip that holds the CD image too.",files[k].n); }
  if(!make_image(dir)) return 0;
  char p[PATHN+64]; snprintf(p,sizeof p,"%s/SIDELINE.CFG",dir); FILE*f=fopen(p,"wb"); int ok=f&&fwrite(config,1,sizeof config,f)==sizeof config; if(f&&fclose(f)) ok=0; if(!ok) return full();
  for(int i=0;i<nd;i++) if(has_music(&discs[i])) return make_music(&discs[i],dir);
  return 1; }

// import.txt says which version of this importer made the folder, and from which copy. Raise VERSION when the result changes.
#define VERSION 1
static void mark(const char*src,char*o,int n){ struct stat s; memset(&s,0,sizeof s); stat(src,&s); snprintf(o,n,"%lld %lld %s",S_ISDIR(s.st_mode)?0ll:(long long)s.st_size,(long long)s.st_mtime,src); }
static int stamp(const char*src,const char*dir){ char p[PATHN+64],m[PATHN+64]; mark(src,m,sizeof m); snprintf(p,sizeof p,"%s/import.txt",dir); FILE*f=fopen(p,"wb"); int ok=f&&fprintf(f,"%d\n%s\n",VERSION,m)>0; if(f&&fclose(f)) ok=0; return ok?1:full(); }
int import_current(const char*src,const char*dir){ char p[PATHN+64],m[PATHN+64],l[PATHN+64]=""; int v=1; snprintf(p,sizeof p,"%s/import.txt",dir); FILE*f=fopen(p,"rb"); // no file: made by version 1, before there was one
  if(f){ if(fscanf(f,"%d ",&v)!=1) v=0; if(fgets(l,sizeof l,f)) l[strcspn(l,"\n")]=0; fclose(f); } if(v!=VERSION) return 0; if(!src) return 1; mark(src,m,sizeof m); return !strcmp(l,m); }
void import_clean(const char*dest){ char p[PATHN]; snprintf(p,PATHN,"%s.importing",dest); wipe(p); }

int import_run(const char*src,const char*dest,char*err,int n){
  char st[PATHN],old[PATHN]; snprintf(st,PATHN,"%s.importing",dest); snprintf(old,PATHN,"%s.old",dest); snprintf(tmpdir,PATHN,"%s/unpacked",st);
  message[0]=0; import_percent=0; import_wrong_copy=1; done_=total_=0; nen=seen=ntmp=0; wipe(st); int ok=!mkdir(st,0755)&&!mkdir(tmpdir,0755); if(!ok) full(); else ok=work(src,st);
  free(discs); discs=0; free(en); en=0; nen=cap=0; wipe(tmpdir);
  if(ok) ok=stamp(src,st);
  if(ok){ wipe(old); struct stat s; int had=!stat(dest,&s); if(had&&rename(dest,old)) import_wrong_copy=0,ok=fail("Couldn't replace the old game files. Are they in use?"); else if(rename(st,dest)){ if(had) rename(old,dest); import_wrong_copy=0; ok=fail("Couldn't put the game files in place."); } else wipe(old); }
  if(!ok) wipe(st); snprintf(err,n,"%s",ok?"":message); import_percent=ok?100:0; return ok; }

// For the launchers: the same, in the background.
static char bsrc[PATHN],bdest[PATHN],berr[400]; static volatile int bstate; static pthread_t bth;
static void*bg(void*a){ (void)a; int ok=import_run(bsrc,bdest,berr,sizeof berr); bstate=ok?2:3; return 0; }
int import_start(const char*src,const char*dest){ if(bstate==1) return 0; snprintf(bsrc,PATHN,"%s",src); snprintf(bdest,PATHN,"%s",dest); berr[0]=0; bstate=1; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at,8<<20); if(pthread_create(&bth,&at,bg,0)){ bstate=0; return 0; } pthread_detach(bth); return 1; }
int import_state(const char**err){ int s=bstate; if(s>1) bstate=0; if(err) *err=berr; return s; }
