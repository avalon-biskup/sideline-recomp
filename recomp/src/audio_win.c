// Audio for Windows: sound effects mixer (SDL), CD soundtrack from MP3 through Media Foundation,
// XMIDI music through the Windows MIDI synth. Effects and the XMIDI interpreter are the same as audio.m.
#define COBJMACROS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>
#include "rt.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <pthread.h>
#define RATE 44100
static SDL_AudioDeviceID dev;
#define LK SDL_LockAudioDevice(dev)
#define UL SDL_UnlockAudioDevice(dev)
// --- CD tracks (frame addresses taken from sideline.cue) ---
const u32 cd_start[]={0,92817,116841,141116,164521,188704,212986,237130,262864}; const int cd_tracks=9; const u32 cd_leadout=286471;
static int cd_track; static u32 cd_lba,cd_end,cd_from; static u64 cd_played; static int cd_on,cd_paused; static float cdg=1;
#define LOUD -20.0
static const float cd_lufs[]={0,LOUD,-21.2,-20.3,-19.9,-18.5,-18.4,-20.1,-22.6,-21.5};
// The reader is only touched on the audio thread: cd_play() leaves a request that cd_mix() carries out.
// Media Foundation is loaded at run time: Windows "N" editions may lack it, and then only the CD music is missing
static HRESULT(WINAPI*pMFStartup)(ULONG,DWORD); static HRESULT(WINAPI*pMFCreateMediaType)(IMFMediaType**); static HRESULT(WINAPI*pMFCreateSourceReaderFromURL)(LPCWSTR,IMFAttributes*,IMFSourceReader**);
static int mf_load(void){ HMODULE a=LoadLibraryA("mfplat.dll"),b=LoadLibraryA("mfreadwrite.dll"); if(!a||!b) return 0;
  pMFStartup=(void*)GetProcAddress(a,"MFStartup"); pMFCreateMediaType=(void*)GetProcAddress(a,"MFCreateMediaType"); pMFCreateSourceReaderFromURL=(void*)GetProcAddress(b,"MFCreateSourceReaderFromURL");
  return pMFStartup&&pMFCreateMediaType&&pMFCreateSourceReaderFromURL&&SUCCEEDED(pMFStartup(MF_VERSION,MFSTARTUP_LITE)); }
static IMFSourceReader*rd; static int rd_track; static volatile int req_open; static int req_t; static u64 req_frame;
static s16*pb; static u32 pbn,pbp,pbcap; static u64 skip_to; static int rd_eof,mf_ok;
static void rd_close(void){ if(rd){ IMFSourceReader_Release(rd); rd=0; } rd_track=0; pbn=pbp=0; }
static int rd_open(int t){ rd_close(); char p[1200]; snprintf(p,sizeof p,"%s/track%02d.mp3",mp3_dir,t); WCHAR w[1200]; MultiByteToWideChar(CP_UTF8,0,p,-1,w,1200);
  if(FAILED(pMFCreateSourceReaderFromURL(w,NULL,&rd))){ fprintf(stderr,"missing %s\n",p); rd=0; return 0; }
  IMFMediaType*mt=0; pMFCreateMediaType(&mt); IMFMediaType_SetGUID(mt,&MF_MT_MAJOR_TYPE,&MFMediaType_Audio); IMFMediaType_SetGUID(mt,&MF_MT_SUBTYPE,&MFAudioFormat_PCM);
  IMFMediaType_SetUINT32(mt,&MF_MT_AUDIO_BITS_PER_SAMPLE,16); IMFMediaType_SetUINT32(mt,&MF_MT_AUDIO_SAMPLES_PER_SECOND,RATE); IMFMediaType_SetUINT32(mt,&MF_MT_AUDIO_NUM_CHANNELS,2);
  IMFSourceReader_SetStreamSelection(rd,MF_SOURCE_READER_ALL_STREAMS,FALSE); IMFSourceReader_SetStreamSelection(rd,MF_SOURCE_READER_FIRST_AUDIO_STREAM,TRUE);
  HRESULT h=IMFSourceReader_SetCurrentMediaType(rd,MF_SOURCE_READER_FIRST_AUDIO_STREAM,NULL,mt); IMFMediaType_Release(mt);
  if(FAILED(h)){ fprintf(stderr,"cannot decode %s\n",p); rd_close(); return 0; } rd_track=t; rd_eof=0; return 1; }
static void rd_seek(u64 frame){ PROPVARIANT v; PropVariantInit(&v); v.vt=VT_I8; v.hVal.QuadPart=(LONGLONG)(frame*10000000ull/RATE); IMFSourceReader_SetCurrentPosition(rd,&GUID_NULL,&v); pbn=pbp=0; skip_to=frame; rd_eof=0; }
// next decoded block into pb; drops what lies before skip_to (seeking lands on a frame boundary before it)
static int rd_fill(void){ for(;;){ DWORD fl=0; LONGLONG ts=0; IMFSample*s=0; if(FAILED(IMFSourceReader_ReadSample(rd,MF_SOURCE_READER_FIRST_AUDIO_STREAM,0,NULL,&fl,&ts,&s))){ rd_eof=1; return 0; }
    if(fl&MF_SOURCE_READERF_ENDOFSTREAM){ if(s) IMFSample_Release(s); rd_eof=1; return 0; } if(!s) continue;
    IMFMediaBuffer*b=0; IMFSample_ConvertToContiguousBuffer(s,&b); BYTE*d; DWORD n; IMFMediaBuffer_Lock(b,&d,NULL,&n); u32 fr=n/4;
    if(fr>pbcap){ pbcap=fr*2; pb=realloc(pb,pbcap*4); } memcpy(pb,d,fr*4); IMFMediaBuffer_Unlock(b); IMFMediaBuffer_Release(b); IMFSample_Release(s);
    u64 at=(u64)ts*RATE/10000000ull; pbp=0; pbn=fr; if(skip_to){ if(at+fr<=skip_to) continue; if(at<skip_to) pbp=(u32)(skip_to-at); skip_to=0; } if(pbp<pbn) return 1; } }
static void cd_open(int t){ cd_track=t; cdg=t<=9?powf(10,(LOUD-cd_lufs[t])/20):1; }
static int trk(u32 lba){ int t=cd_tracks; while(t>1&&cd_start[t-1]>lba)t--; return t; }
void cd_play(u32 lba,u32 n){ LK; int t=trk(lba); cd_on=0; cd_paused=0; cd_from=lba; cd_end=lba+n; if(cd_end>cd_leadout)cd_end=cd_leadout; cd_played=0;
  if(t>1&&n&&mf_ok){ cd_open(t); req_t=t; req_frame=(u64)(lba-cd_start[t-1])*588; req_open=1; cd_on=1; } UL; }
void cd_stop(void){ LK; if(cd_on) cd_paused=1; UL; }
void cd_resume(void){ LK; cd_paused=0; UL; }
u32 cd_pos(void){ u32 p=cd_from+(u32)(cd_played/588); return p>cd_end?cd_end:p; }
int cd_busy(void){ return cd_on&&!cd_paused; }
static void cd_mix(float*o,int n){ static int com; if(!com){ com=1; CoInitializeEx(NULL,COINIT_MULTITHREADED); }
  if(req_open){ req_open=0; if(rd_track!=req_t||!rd) rd_open(req_t); if(rd) rd_seek(req_frame); else cd_on=0; }
  int g=0;
  while(g<n&&cd_on&&!cd_paused&&rd){ u64 left=(u64)(cd_end-cd_from)*588-cd_played; if(!left||cd_end<=cd_from){cd_on=0;break;}
    if(pbp>=pbn&&!rd_fill()){ // track ended: continue to next track if the request spans it
      int t=cd_track+1; if(t<=cd_tracks&&cd_start[t-1]<cd_end&&cd_end-cd_start[t-1]>150){ cd_played=(u64)(cd_start[t-1]-cd_from)*588; cd_open(t); if(rd_open(t)) continue; } cd_played=(u64)(cd_end-cd_from)*588; cd_on=0; break; }
    u32 k=pbn-pbp; if(k>(u32)(n-g)) k=n-g; if(k>left) k=(u32)left; float v=cdg*cfg.music_vol/100.f/32768.f;
    for(u32 i=0;i<k*2;i++) o[g*2+i]+=pb[pbp*2+i]*v; pbp+=k; g+=k; cd_played+=k; } }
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
// --- XMIDI, played on the Windows MIDI synth ---
// Its output can't be measured here, so each song's gain comes from tools/midi_levels.m (measured on the
// Mac DLS synth: FNV-1a hash of the EVNT data -> gain to -20 LUFS); the gain is applied through CC7.
static const struct{u32 h;float g;}song_gain[]={{0xbc224348u,0.323f},{0x15fa1f3du,0.510f},{0x81a269f1u,0.432f},{0xc95d9753u,0.296f},{0x5cc8f44du,0.595f},{0x9c22ba21u,0.468f},{0xdaccdefcu,0.409f},{0x8e17e615u,0.645f},{0x1c84920bu,0.586f},{0xce5fb874u,0.509f},{0x58cf9747u,0.433f},{0xa29e8b84u,0.405f},{0x87558a91u,0.394f},{0xc2284b72u,0.333f},{0xd65cf2f1u,0.671f},{0xca3558aeu,0.427f},{0x542bd4e1u,0.591f},{0xf08dcaa8u,0.540f},{0xb048ec11u,0.402f},{0xaa7a4d18u,0.377f},{0x5e9221a3u,0.542f},{0xba031544u,0.257f},{0xe51344cfu,0.303f},{0xc820d4f0u,0.298f},{0x7954d29fu,0.271f},{0x2af5a3e5u,0.426f},{0xc419c77au,0.359f},{0x500fb67eu,0.542f},{0x862fc396u,0.479f},};
static HMIDIOUT mo; static float xgain=1; static u8*xm; static u32 xp,xe; static int xon,xpause,xloops,xvol=127; static s32 xwait;
static struct{u8 ch,n;s32 t;}nt[64]; static int nnt; static u32 lp_pos[8];static int lp_cnt[8],nlp; static u32 xstart; static u8 chvol[16];
static int cc7(int v){ float a=xgain*xvol/127.f*cfg.music_vol/100.f; int r=(int)(v*sqrtf(a)+.5f); return r>127?127:r; } // GM: CC7 gain is 40 log10(v/127) dB
static void mid(u8 a,u8 b,u8 c){ if(!mo) return; if((a&0xf0)==0xb0&&b==7){ chvol[a&15]=c; c=cc7(c); } midiOutShortMsg(mo,a|b<<8|c<<16); }
static void revol(void){ if(mo) for(int ch=0;ch<16;ch++) midiOutShortMsg(mo,(0xb0|ch)|7<<8|cc7(chvol[ch])<<16); }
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
// sequencer clock: 120 Hz from its own thread (the synth isn't fed by the SDL callback here)
static void*midi_clock(void*u){ u64 last=now_us(); double acc=0; for(;;){ Sleep(2); u64 t=now_us(); LK; if(xon&&!xpause){ acc+=(t-last)*120e-6; int k=0; while(acc>=1&&k++<16){ acc-=1; if(xon)xtick(); } if(acc>4) acc=0; } else acc=0; UL; last=t; } return 0; }
static void cb(void*u,Uint8*s,int len){ float*o=(float*)s; int n=len/8; memset(s,0,len); cd_mix(o,n); dig_mix(o,n); for(int i=0;i<n*2;i++){ float a=fabsf(o[i]); if(a>.8f) o[i]=copysignf(.8f+.2f*tanhf((a-.8f)*5),o[i]); } }
void audio_open(void){
  CoInitializeEx(NULL,COINIT_MULTITHREADED); mf_ok=mf_load(); if(!mf_ok) fprintf(stderr,"Media Foundation unavailable: no CD music\n");
  if(midiOutOpen(&mo,MIDI_MAPPER,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){ mo=0; fprintf(stderr,"no MIDI synth\n"); }
  SDL_AudioSpec a={0}; a.freq=RATE;a.format=AUDIO_F32SYS;a.channels=2;a.samples=512;a.callback=cb; dev=SDL_OpenAudioDevice(0,0,&a,0,0); if(!dev) fprintf(stderr,"audio: %s\n",SDL_GetError()); else SDL_PauseAudioDevice(dev,0);
  pthread_t th; pthread_create(&th,0,midi_clock,0); }
void audio_close(void){ if(dev){ LK; xon=0; hush(); UL; SDL_CloseAudioDevice(dev); dev=0; } if(mo){ midiOutReset(mo); midiOutClose(mo); mo=0; } }
// --- guest-facing replacements (cdecl, args at esp+4...) ---
#define A(i) r32(R(4)+4+4*(i))
#define RETV(v) do{ R(0)=(v); c->eip=pop32(c); return; }while(0)
static int tr(void){ static int t=-1; if(t<0)t=getenv("SL_AUDIOLOG")!=0; return t; }
void hle_ret0(CPU*c){ RETV(0); } void hle_ret1(CPU*c){ RETV(1); } void hle_mss_init(CPU*c){ RETV(0); }
void hle_dig_init(CPU*c){ RETV(1); }
void hle_seq_play(CPU*c){ u32 a=A(0),lps=A(1),len=0; LK; hush(); xon=0; u32 ev=find_evnt(a,a+0x10000,&len); if(tr()) fprintf(stderr,"XMI play %x loops %d evnt %x len %u\n",a,lps,ev,len);
  if(ev){ xm=realloc(xm,len+16); memcpy(xm,MEM+ev,len); memset(xm+len,0xff,16); xp=xstart=0; xe=len; xloops=lps; xwait=0; nlp=0; xpause=0;
    u32 h=2166136261u; for(u32 i=0;i<len;i++) h=(h^xm[i])*16777619u; xgain=0.42f; for(unsigned i=0;i<sizeof song_gain/sizeof*song_gain;i++) if(song_gain[i].h==h) xgain=song_gain[i].g;
    song_reset(); xon=1; } UL; RETV(ev!=0); }
void hle_seq_stop(CPU*c){ LK; hush(); xon=0; UL; RETV(0); } void hle_seq_pause(CPU*c){ LK; xpause=1; hush(); UL; RETV(0); } void hle_seq_resume(CPU*c){ xpause=0; RETV(0); }
void hle_seq_status(CPU*c){ RETV(xon&&!xpause); } void hle_seq_setvol(CPU*c){ LK; xvol=A(0)&127; revol(); UL; RETV(0); } void hle_seq_getvol(CPU*c){ RETV(xvol); }
void hle_voice_busy(CPU*c){ u32 i=A(0); RETV(i<8?vo[i].on:0); } void hle_voice_count(CPU*c){ RETV(8); }
void hle_voice_play(CPU*c){ u32 p=A(0),n=A(1),rate=A(2),f=A(3); int i; LK; for(i=0;i<8&&vo[i].on;i++); if(i==8){UL;RETV(-1);} if(n>4000000)n=0; if(tr()) fprintf(stderr,"sfx %x len %u rate %u fmt %u\n",p,n,rate,f); Voice*x=&vo[i]; free(x->d); x->d=malloc(n+4); memcpy(x->d,MEM+p,n); x->n=n; x->fmt=f; x->pos=0; x->step=(double)rate/RATE; x->on=n>0; UL; RETV(i); }
void hle_dig_setvol(CPU*c){ dvol=A(0)&127; RETV(0); } void hle_dig_getvol(CPU*c){ RETV(dvol); }
void hle_stream_open(CPU*c){ srate=A(0)?A(0):11025; sfmt=A(1); sopen=1; RETV(2048); }
void hle_stream_ready(CPU*c){ RETV(!sq[0].d?0:!sq[1].d?1:-1); }
void hle_stream_load(CPU*c){ u32 p=A(1),n=A(2); if(n&&n<2000000){ u8*d=malloc(n); memcpy(d,MEM+p,n); LK; int i=sq[0].d?1:0; free(sq[i].d); sq[i].d=d; sq[i].n=n; UL; } RETV(0); }
void hle_dig_stop(CPU*c){ LK; for(int i=0;i<8;i++)vo[i].on=0; for(int i=0;i<2;i++){free(sq[i].d);sq[i].d=0;} UL; RETV(0); }
