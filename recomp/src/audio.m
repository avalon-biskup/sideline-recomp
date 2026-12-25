// Audio: sound effects mixer, CD soundtrack from MP3, XMIDI music through the macOS DLS synth.
#import <AudioToolbox/AudioToolbox.h>
#include "rt.h"
#include <SDL.h>
#include <pthread.h>
#define RATE 44100
static SDL_AudioDeviceID dev;
#define LK SDL_LockAudioDevice(dev)
#define UL SDL_UnlockAudioDevice(dev)
// --- CD tracks (frame addresses taken from sideline.cue) ---
const u32 cd_start[]={0,92817,116841,141141,164521,188704,212986,237180,262914}; const int cd_tracks=9; const u32 cd_leadout=286471;
static ExtAudioFileRef cdf; static int cd_track; static u32 cd_lba,cd_end,cd_from; static u64 cd_played; static int cd_on,cd_paused; static float cdg=1;
// music is levelled to -20 LUFS: measured loudness of each CD track, and MIDI songs are measured when they start
#define LOUD -20.0
static const float cd_lufs[]={0,LOUD,-21.2,-20.3,-19.9,-18.5,-18.4,-20.1,-22.6,-21.5};
static void cd_open(int t){ if(cdf){ExtAudioFileDispose(cdf);cdf=0;} cd_track=t; cdg=t<=9?powf(10,(LOUD-cd_lufs[t])/20):1; char p[1200]; snprintf(p,sizeof p,"%s/track%02d.mp3",mp3_dir,t);
  CFURLRef u=CFURLCreateFromFileSystemRepresentation(0,(UInt8*)p,strlen(p),false); if(ExtAudioFileOpenURL(u,&cdf)){ fprintf(stderr,"missing %s\n",p); cdf=0; } CFRelease(u);
  if(cdf){ AudioStreamBasicDescription d={RATE,kAudioFormatLinearPCM,kAudioFormatFlagsNativeFloatPacked,8,1,8,2,32,0}; ExtAudioFileSetProperty(cdf,kExtAudioFileProperty_ClientDataFormat,sizeof d,&d); } }
static int trk(u32 lba){ int t=cd_tracks; while(t>1&&cd_start[t-1]>lba)t--; return t; }
void cd_play(u32 lba,u32 n){ LK; int t=trk(lba); cd_on=0; cd_paused=0; cd_from=lba; cd_end=lba+n; if(cd_end>cd_leadout)cd_end=cd_leadout; cd_played=0;
  if(t>1&&n){ if(t!=cd_track||!cdf) cd_open(t); if(cdf){ ExtAudioFileSeek(cdf,(SInt64)(lba-cd_start[t-1])*588); cd_on=1; } } UL; }
void cd_stop(void){ LK; if(cd_on) cd_paused=1; UL; }
void cd_resume(void){ LK; cd_paused=0; UL; }
u32 cd_pos(void){ u32 p=cd_from+(u32)(cd_played/588); return p>cd_end?cd_end:p; }
int cd_busy(void){ return cd_on&&!cd_paused; }
static void cd_mix(float*o,int n){ static float b[4096*2]; int g=0; 
  while(g<n&&cd_on&&!cd_paused&&cdf){ u64 left=(u64)(cd_end-cd_from)*588-cd_played; if(!left||cd_end<=cd_from){cd_on=0;break;} UInt32 k=n-g; if(k>4096)k=4096; if(k>left)k=(UInt32)left;
    AudioBufferList l={1,{{2,k*8,b}}}; if(ExtAudioFileRead(cdf,&k,&l)){cd_on=0;break;}
    if(!k){ // track ended: continue to next track if the request spans it
      int t=cd_track+1; if(t<=cd_tracks&&cd_start[t-1]<cd_end&&cd_end-cd_start[t-1]>150){ cd_played=(u64)(cd_start[t-1]-cd_from)*588; cd_open(t); continue; } cd_played=(u64)(cd_end-cd_from)*588; cd_on=0; break; }
    for(UInt32 i=0;i<k*2;i++) o[g*2+i]+=b[i]*cdg*cfg.music_vol/100.f; g+=k; cd_played+=k; } }
// --- digital samples ---
typedef struct{u8*d;u32 n,fmt;double pos,step;int on;}Voice; static Voice vo[8]; static int dvol=127;
static struct{u8*d;u32 n;}sq[2]; static double spos; static u32 srate=11025,sfmt; static int sopen;
static float smp(const u8*d,u32 n,u32 fmt,u32 i,int ch){ // fmt bit0 16-bit, bit1 stereo
  u32 st=fmt&2?2:1; u32 k=i*st+(st==2?ch:0); if(fmt&1){ if(k*2+1>=n)return 0; s16 v; memcpy(&v,d+k*2,2); return v/32768.f; } if(k>=n)return 0; return (d[k]-128)/128.f; }
static u32 frames(u32 n,u32 f){ return n/((f&1?2:1)*(f&2?2:1)); }
static float lerp(const u8*d,u32 n,u32 f,double p,int ch){ u32 i=p; float a=smp(d,n,f,i,ch),b=i+1<frames(n,f)?smp(d,n,f,i+1,ch):a; return a+(b-a)*(float)(p-i); }
static void dig_mix(float*o,int n){ float g=dvol/127.f*cfg.sfx_vol/100.f*0.5f;
  for(int v=0;v<8;v++){ Voice*x=&vo[v]; if(!x->on)continue; u32 fn=frames(x->n,x->fmt); for(int i=0;i<n;i++){ if(x->pos>=fn){x->on=0;break;} o[i*2]+=lerp(x->d,x->n,x->fmt,x->pos,0)*g; o[i*2+1]+=lerp(x->d,x->n,x->fmt,x->pos,1)*g; x->pos+=x->step; } }
  for(int i=0;i<n&&sq[0].d;i++){ u32 fn=frames(sq[0].n,sfmt); o[i*2]+=lerp(sq[0].d,sq[0].n,sfmt,spos,0)*g; o[i*2+1]+=lerp(sq[0].d,sq[0].n,sfmt,spos,1)*g; spos+=(double)srate/RATE; if(spos>=fn){ spos-=fn; free(sq[0].d); sq[0]=sq[1]; sq[1].d=0; } } }
// --- XMIDI ---
static AudioUnit synth,probe,msynth; static volatile int xprobe,xabort; static int xrun; static pthread_t xthr; static float xgain=1; static u8*xm; static u32 xp,xe; static int xon,xpause,xloops,xvol=127; static double xacc; static s32 xwait;
static struct{u8 ch,n;s32 t;}nt[64]; static int nnt; static u32 lp_pos[8];static int lp_cnt[8],nlp; static u32 xstart; static u64 synth_t;
static void mid(u8 a,u8 b,u8 c){ if(msynth) MusicDeviceMIDIEvent(msynth,a,b,c,0); }
static void hush(void){ for(int i=0;i<nnt;i++) mid(0x80|nt[i].ch,nt[i].n,0); nnt=0; for(int ch=0;ch<16;ch++){ mid(0xb0|ch,123,0); } }
static void song_reset(void){ for(int ch=0;ch<16;ch++){ mid(0xb0|ch,121,0); mid(0xb0|ch,7,100); mid(0xb0|ch,10,64); mid(0xc0|ch,0,0); } }
static u32 vl(void){ u32 v=0; u8 b; do{ b=xm[xp++]; v=v<<7|(b&0x7f);}while((b&0x80)&&xp<xe); return v; }
static void xtick(void){
  for(int i=0;i<nnt;) if(--nt[i].t<=0){ mid(0x80|nt[i].ch,nt[i].n,0); nt[i]=nt[--nnt]; } else i++;
  if(xwait>0){ xwait--; if(xwait>0) return; }
  while(xp<xe){ u8 s=xm[xp];
    if(s<0x80){ u32 d=0; while(xp<xe&&xm[xp]<0x80){ d+=xm[xp]; if(xm[xp++]!=0x7f)break; } xwait=d; if(d) return; continue; }
    xp++; u8 ch=s&15;
    switch(s>>4){
    case 9:{ u8 n=xm[xp],v=xm[xp+1]; xp+=2; u32 d=vl(); mid(s,n,v); if(nnt<64){ nt[nnt].ch=ch; nt[nnt].n=n; nt[nnt++].t=d?d:1; } break; }
    case 8: case 0xa: case 0xe: mid(s,xm[xp],xm[xp+1]); xp+=2; break;
    case 0xb:{ u8 k=xm[xp],v=xm[xp+1]; xp+=2; if(k==116){ if(nlp<8){lp_pos[nlp]=xp;lp_cnt[nlp++]=v;} } else if(k==117){ if(nlp){ if(v<64) nlp--; else if(lp_cnt[nlp-1]==0) xp=lp_pos[nlp-1]; else if(--lp_cnt[nlp-1]>0) xp=lp_pos[nlp-1]; else nlp--; } } else if(k<110) mid(s,k,v); break; }
    case 0xc: case 0xd: mid(s,xm[xp],0); xp++; break;
    case 0xf: if(s==0xff){ u8 t=xm[xp++]; u32 l=vl(); xp+=l; if(t==0x2f){ if(xloops==0||--xloops>0){ xp=xstart; nlp=0; xwait=1; return; } xon=0; hush(); return; } } else { u32 l=vl(); xp+=l; } break; } }
  xon=0; hush(); }
static u32 be(u32 a){ return MEM[a]<<24|MEM[a+1]<<16|MEM[a+2]<<8|MEM[a+3]; }
static u32 find_evnt(u32 a,u32 end,u32*len){ while(a+8<=end){ u32 l=be(a+4); if(!memcmp(MEM+a,"EVNT",4)){*len=l;return a+8;} if(!memcmp(MEM+a,"FORM",4)||!memcmp(MEM+a,"CAT ",4)){ u32 r=find_evnt(a+12,a+8+l,len); if(r)return r; } a+=8+((l+1)&~1u); } return 0; }
static void seq_mix(float*o,int n){ if(!synth)return; static float l[8192],r[8192]; 
  for(int g=0;g<n;){ int k=n-g; if(k>64)k=64; if(xon&&!xpause&&!xprobe){ xacc+=k*120.0/RATE; while(xacc>=1){ xacc-=1; if(xon)xtick(); } }
    AudioTimeStamp ts={0}; ts.mFlags=kAudioTimeStampSampleTimeValid; ts.mSampleTime=synth_t; synth_t+=k; struct{AudioBufferList b;AudioBuffer x;}bl; bl.b.mNumberBuffers=2; bl.b.mBuffers[0]=(AudioBuffer){1,k*4,l}; bl.b.mBuffers[1]=(AudioBuffer){1,k*4,r}; AudioUnitRenderActionFlags f=0;
    if(!AudioUnitRender(synth,&f,&ts,0,k,&bl.b)){ float v=xgain*xvol/127.f*cfg.music_vol/100.f; float*L=bl.b.mBuffers[0].mData,*Q=bl.b.mBuffers[1].mData; for(int i=0;i<k;i++){ o[(g+i)*2]+=L[i]*v; o[(g+i)*2+1]+=Q[i]*v; } } g+=k; } }
static void cb(void*u,Uint8*s,int len){ float*o=(float*)s; int n=len/8; memset(s,0,len); cd_mix(o,n); dig_mix(o,n); seq_mix(o,n); for(int i=0;i<n*2;i++){ float a=fabsf(o[i]); if(a>.8f) o[i]=copysignf(.8f+.2f*tanhf((a-.8f)*5),o[i]); } }
static AudioUnit new_synth(AudioComponent ac){ AudioUnit u; if(AudioComponentInstanceNew(ac,&u)) return 0; AudioStreamBasicDescription f={RATE,kAudioFormatLinearPCM,kAudioFormatFlagsNativeFloatPacked|kAudioFormatFlagIsNonInterleaved,4,1,4,2,32,0}; AudioUnitSetProperty(u,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&f,sizeof f); return AudioUnitInitialize(u)?0:u; }
// Gain that brings the loaded song to LOUD: plays it through a second synth as fast as it will
// go and measures integrated loudness (ITU-R BS.1770, 400 ms blocks without overlap).
static float level(void){
  static struct{u32 h;float g;}memo[32]; static int nm; u32 h=2166136261u; for(u32 i=0;i<xe;i++) h=(h^xm[i])*16777619u;
  for(int i=0;i<nm;i++) if(memo[i].h==h) return memo[i].g;
  static const double b1[]={1.5308412300503478,-2.6509799951547297,1.1690790799215869},a1[]={-1.6636551132560204,0.7125954280732254},b2[]={1,-2,1},a2[]={-1.9891696736297957,0.9891990357870394};
  double z[2][4]={{0}},bl[128]; int nb=0,in=0; double acc=0,tick=0; static u64 pt; static float l[64],r[64]; u64 t0=now_us();
  s32 sl=xloops; xloops=1; msynth=probe; song_reset();
  for(int n=0;xon&&nb<100&&!xabort;n+=64){
    tick+=64*120.0/RATE; while(tick>=1){ tick-=1; if(xon)xtick(); }
    AudioTimeStamp ts={0}; ts.mFlags=kAudioTimeStampSampleTimeValid; ts.mSampleTime=pt; pt+=64; struct{AudioBufferList b;AudioBuffer x;}q; q.b.mNumberBuffers=2; q.b.mBuffers[0]=(AudioBuffer){1,256,l}; q.b.mBuffers[1]=(AudioBuffer){1,256,r}; AudioUnitRenderActionFlags f=0;
    if(AudioUnitRender(probe,&f,&ts,0,64,&q.b)) break;
    for(int i=0;i<64;i++){ for(int k=0;k<2;k++){ double*y=z[k],x=((float*)q.b.mBuffers[k].mData)[i],o=b1[0]*x+y[0]; y[0]=b1[1]*x-a1[0]*o+y[1]; y[1]=b1[2]*x-a1[1]*o; x=o; o=b2[0]*x+y[2]; y[2]=b2[1]*x-a2[0]*o+y[3]; y[3]=b2[2]*x-a2[1]*o; acc+=o*o; }
      if(++in==17640){ bl[nb++]=acc/17640; in=0; acc=0; if(nb==100)break; } } }
  if(nb==0&&in) bl[nb++]=acc/in;
  hush(); AudioUnitReset(probe,kAudioUnitScope_Global,0); msynth=synth; xloops=sl; xp=xstart=0; xwait=0; nlp=0; xon=1;
  double gate=1.1724653e-7,L=-70; for(int pass=0;pass<2;pass++){ double s=0; int m=0; for(int i=0;i<nb;i++) if(bl[i]>gate){ s+=bl[i]; m++; } if(!m) break; s/=m; gate=s*0.1; if(gate<1.1724653e-7)gate=1.1724653e-7; L=-0.691+10*log10(s); }
  float g=L<-60?1:powf(10,(LOUD-L)/20); if(g>3)g=3; if(getenv("SL_AUDIOLOG")) fprintf(stderr,"MIDI %.1f LUFS, gain %.2f, %d blocks, %d ms\n",L,g,nb,(int)(now_us()-t0)/1000);
  if(nm<32&&!xabort){ memo[nm].h=h; memo[nm++].g=g; } return g; }
void audio_open(void){
  AudioComponentDescription d={kAudioUnitType_MusicDevice,kAudioUnitSubType_DLSSynth,kAudioUnitManufacturer_Apple,0,0}; AudioComponent ac=AudioComponentFindNext(0,&d);
  if(ac){ synth=new_synth(ac); probe=new_synth(ac); msynth=synth; if(!synth) fprintf(stderr,"no MIDI synth\n"); }
  SDL_AudioSpec a={0}; a.freq=RATE;a.format=AUDIO_F32SYS;a.channels=2;a.samples=512;a.callback=cb; dev=SDL_OpenAudioDevice(0,0,&a,0,0); if(!dev) fprintf(stderr,"audio: %s\n",SDL_GetError()); else SDL_PauseAudioDevice(dev,0); }
void audio_close(void){ if(dev){ SDL_CloseAudioDevice(dev); dev=0; } }
// --- guest-facing replacements (cdecl, args at esp+4...) ---
#define A(i) r32(R(4)+4+4*(i))
#define RETV(v) do{ R(0)=(v); c->eip=pop32(c); return; }while(0)
static int tr(void){ static int t=-1; if(t<0)t=getenv("SL_AUDIOLOG")!=0; return t; }
void hle_ret0(CPU*c){ RETV(0); } void hle_ret1(CPU*c){ RETV(1); } void hle_mss_init(CPU*c){ RETV(0); }
void hle_dig_init(CPU*c){ RETV(1); }
// the song starts as soon as its level is known (a fraction of a second, off the game thread)
static void*leveller(void*u){ float g=level(); if(!xabort){ LK; xgain=g; song_reset(); UL; } xprobe=0; return 0; }
static void level_wait(int stop){ if(!xrun) return; if(stop) xabort=1; pthread_join(xthr,0); xrun=0; }
void hle_seq_play(CPU*c){ level_wait(1); u32 a=A(0),lps=A(1),len=0; LK; hush(); xon=0; u32 ev=find_evnt(a,a+0x10000,&len); if(tr()) fprintf(stderr,"XMI play %x loops %d evnt %x len %u\n",a,lps,ev,len); if(ev){ xm=realloc(xm,len+16); memcpy(xm,MEM+ev,len); memset(xm+len,0xff,16); xp=xstart=0; xe=len; xloops=lps; xwait=0; nlp=0; xacc=0; xpause=0; if(synth&&probe){ xprobe=1; xabort=0; xon=1; xrun=!pthread_create(&xthr,0,leveller,0); if(!xrun) xprobe=0; } else xon=1; } UL; RETV(ev!=0); }
void hle_seq_stop(CPU*c){ level_wait(1); LK; hush(); xon=0; UL; RETV(0); } void hle_seq_pause(CPU*c){ level_wait(0); LK; xpause=1; hush(); UL; RETV(0); } void hle_seq_resume(CPU*c){ xpause=0; RETV(0); }
void hle_seq_status(CPU*c){ RETV(xon&&!xpause); } void hle_seq_setvol(CPU*c){ xvol=A(0)&127; RETV(0); } void hle_seq_getvol(CPU*c){ RETV(xvol); }
void hle_voice_busy(CPU*c){ u32 i=A(0); RETV(i<8?vo[i].on:0); } void hle_voice_count(CPU*c){ RETV(8); }
void hle_voice_play(CPU*c){ u32 p=A(0),n=A(1),rate=A(2),f=A(3); int i; LK; for(i=0;i<8&&vo[i].on;i++); if(i==8){UL;RETV(-1);} if(n>4000000)n=0; if(tr()) fprintf(stderr,"sfx %x len %u rate %u fmt %u\n",p,n,rate,f); Voice*x=&vo[i]; free(x->d); x->d=malloc(n+4); memcpy(x->d,MEM+p,n); x->n=n; x->fmt=f; x->pos=0; x->step=(double)rate/RATE; x->on=n>0; UL; RETV(i); }
void hle_dig_setvol(CPU*c){ dvol=A(0)&127; RETV(0); } void hle_dig_getvol(CPU*c){ RETV(dvol); }
void hle_stream_open(CPU*c){ srate=A(0)?A(0):11025; sfmt=A(1); sopen=1; RETV(2048); }
void hle_stream_ready(CPU*c){ RETV(!sq[0].d?0:!sq[1].d?1:-1); }
void hle_stream_load(CPU*c){ u32 p=A(1),n=A(2); if(n&&n<2000000){ u8*d=malloc(n); memcpy(d,MEM+p,n); LK; int i=sq[0].d?1:0; free(sq[i].d); sq[i].d=d; sq[i].n=n; UL; } RETV(0); }
void hle_dig_stop(CPU*c){ LK; for(int i=0;i<8;i++)vo[i].on=0; for(int i=0;i<2;i++){free(sq[i].d);sq[i].d=0;} UL; RETV(0); }
