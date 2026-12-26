// Measures every XMIDI song in MUSIC.MPF through the macOS DLS synth and prints a gain table
// (FNV-1a hash of the EVNT data, gain to -20 LUFS) for the Windows build, which has no synth to measure with.
#include "../src/audio.m"
Config cfg={2,0,0,90,100,0}; char data_dir[1024],save_dir[1024],mp3_dir[1024],res_dir[1024];
u64 now_us(void){ return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)/1000; }
u32 vga_read(u32 a){ return 0; } void vga_write(u32 a,u32 v){}
int main(int argc,char**argv){
  FILE*f=fopen(argv[1],"rb"); if(!f) return 1; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); u8*d=malloc(n); fread(d,1,n,f); fclose(f);
  AudioComponentDescription cd={kAudioUnitType_MusicDevice,kAudioUnitSubType_DLSSynth,kAudioUnitManufacturer_Apple,0,0}; AudioComponent ac=AudioComponentFindNext(0,&cd);
  synth=new_synth(ac); probe=new_synth(ac); msynth=synth;
  for(long o=0;o+8<n;o++){ if(memcmp(d+o,"EVNT",4)) continue; u32 len=d[o+4]<<24|d[o+5]<<16|d[o+6]<<8|d[o+7]; if(o+8+len>n) continue;
    xm=realloc(xm,len+16); memcpy(xm,d+o+8,len); memset(xm+len,0xff,16); xe=len; xp=xstart=0; xloops=0; xwait=0; nlp=0; xon=1; xabort=0;
    u32 h=2166136261u; for(u32 i=0;i<len;i++) h=(h^xm[i])*16777619u; float g=level(); printf("{0x%08xu,%.3ff},",h,g); fflush(stdout); }
  printf("\n"); return 0; }
