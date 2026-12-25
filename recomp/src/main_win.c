// Windows entry point: launcher window (aspect ratio, display, volumes), then the recompiled game.
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include "rt.h"
#include <sys/stat.h>
Config cfg={2,0,0,90,100,0};
char data_dir[1024],save_dir[1024],mp3_dir[1024]; extern int trace; void rt_start(void); void mem_reserve(void);
static char ini[1100];
static void load_cfg(void){ cfg.aspect=GetPrivateProfileIntA("SideLine","aspect",2,ini); cfg.fullscreen=GetPrivateProfileIntA("SideLine","fullscreen",0,ini)!=0; cfg.smooth=GetPrivateProfileIntA("SideLine","smooth",0,ini)!=0;
  cfg.music_vol=GetPrivateProfileIntA("SideLine","music",90,ini); cfg.sfx_vol=GetPrivateProfileIntA("SideLine","sfx",100,ini); if(cfg.aspect<0||cfg.aspect>2)cfg.aspect=2;
  if(cfg.music_vol<0||cfg.music_vol>100)cfg.music_vol=90; if(cfg.sfx_vol<0||cfg.sfx_vol>100)cfg.sfx_vol=100; }
static void put(const char*k,int v){ char b[16]; snprintf(b,16,"%d",v); WritePrivateProfileStringA("SideLine",k,b,ini); }
static void save_cfg(void){ put("aspect",cfg.aspect); put("fullscreen",cfg.fullscreen); put("smooth",cfg.smooth); put("music",cfg.music_vol); put("sfx",cfg.sfx_vol); }
// ---- launcher
enum{ ID_43=101,ID_1610,ID_169,ID_FS,ID_SM,ID_MV,ID_SV };
static HBITMAP banner; static int bw,bh,result,dpi=96; static HFONT font,bold; static HWND hwin;
static int S(int v){ return MulDiv(v,dpi,96); }
static HWND ctl(HWND p,const char*cls,const char*t,DWORD st,int x,int y,int w,int h,int id,HFONT f){ HWND c=CreateWindowExA(0,cls,t,WS_CHILD|WS_VISIBLE|st,S(x),S(y),S(w),S(h),p,(HMENU)(INT_PTR)id,GetModuleHandle(0),0); SendMessageA(c,WM_SETFONT,(WPARAM)f,0); return c; }
static void read_ui(HWND w){ cfg.aspect=IsDlgButtonChecked(w,ID_169)?2:IsDlgButtonChecked(w,ID_1610)?1:0; cfg.fullscreen=IsDlgButtonChecked(w,ID_FS)==BST_CHECKED; cfg.smooth=IsDlgButtonChecked(w,ID_SM)==BST_CHECKED;
  cfg.music_vol=(int)SendDlgItemMessageA(w,ID_MV,TBM_GETPOS,0,0); cfg.sfx_vol=(int)SendDlgItemMessageA(w,ID_SV,TBM_GETPOS,0,0); }
static LRESULT CALLBACK wproc(HWND w,UINT m,WPARAM wp,LPARAM lp){
  switch(m){
  case WM_COMMAND: if(LOWORD(wp)==IDOK){ read_ui(w); result=1; DestroyWindow(w); return 0; } if(LOWORD(wp)==IDCANCEL){ result=0; DestroyWindow(w); return 0; } break;
  case WM_PAINT: { PAINTSTRUCT ps; HDC d=BeginPaint(w,&ps); RECT r; GetClientRect(w,&r); RECT t={0,0,r.right,S(170)}; FillRect(d,&t,(HBRUSH)GetStockObject(BLACK_BRUSH));
    if(banner){ HDC m2=CreateCompatibleDC(d); HGDIOBJ o=SelectObject(m2,banner); int H=S(170),W=MulDiv(bw,H,bh); if(W>r.right){ W=r.right; H=MulDiv(bh,W,bw); } SetStretchBltMode(d,HALFTONE); SetBrushOrgEx(d,0,0,0);
      StretchBlt(d,(r.right-W)/2,(S(170)-H)/2,W,H,m2,0,0,bw,bh,SRCCOPY); SelectObject(m2,o); DeleteDC(m2); }
    EndPaint(w,&ps); return 0; }
  case WM_CTLCOLORSTATIC: { HDC d=(HDC)wp; SetBkMode(d,TRANSPARENT); if(GetDlgCtrlID((HWND)lp)==200) SetTextColor(d,GetSysColor(COLOR_GRAYTEXT)); return (LRESULT)GetSysColorBrush(COLOR_WINDOW); }
  case WM_CLOSE: result=0; DestroyWindow(w); return 0;
  case WM_DESTROY: PostQuitMessage(0); return 0; }
  return DefWindowProcA(w,m,wp,lp); }
int launcher_run(void){
  load_cfg(); INITCOMMONCONTROLSEX ic={sizeof ic,ICC_BAR_CLASSES|ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic);
  HDC sd=GetDC(0); dpi=GetDeviceCaps(sd,LOGPIXELSX); ReleaseDC(0,sd);
  NONCLIENTMETRICSA nm={sizeof nm}; SystemParametersInfoA(SPI_GETNONCLIENTMETRICS,sizeof nm,&nm,0); font=CreateFontIndirectA(&nm.lfMessageFont); nm.lfMessageFont.lfWeight=FW_BOLD; bold=CreateFontIndirectA(&nm.lfMessageFont);
  char bp[1100]; snprintf(bp,sizeof bp,"%s\\banner.bmp",data_dir); banner=LoadImageA(0,bp,IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION); if(banner){ BITMAP b; GetObject(banner,sizeof b,&b); bw=b.bmWidth; bh=b.bmHeight; }
  WNDCLASSEXA wc={sizeof wc}; wc.lpfnWndProc=wproc; wc.hInstance=GetModuleHandle(0); wc.hCursor=LoadCursor(0,IDC_ARROW); wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW); wc.lpszClassName="SideLineLauncher";
  wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(1)); wc.hIconSm=wc.hIcon; RegisterClassExA(&wc);
  DWORD st=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX; RECT r={0,0,S(520),S(490)}; AdjustWindowRect(&r,st,FALSE);
  int W=r.right-r.left,H=r.bottom-r.top; RECT wa; SystemParametersInfoA(SPI_GETWORKAREA,0,&wa,0);
  HWND w=hwin=CreateWindowExA(0,wc.lpszClassName,"SideLine",st,wa.left+(wa.right-wa.left-W)/2,wa.top+(wa.bottom-wa.top-H)/2,W,H,0,0,wc.hInstance,0);
  int y=200;
  ctl(w,"STATIC","Aspect ratio",0,24,y+3,120,20,0,bold);
  ctl(w,"BUTTON","4:3  Original",BS_AUTORADIOBUTTON|WS_GROUP|WS_TABSTOP,150,y,110,24,ID_43,font); ctl(w,"BUTTON","16:10  Wide",BS_AUTORADIOBUTTON,268,y,110,24,ID_1610,font); ctl(w,"BUTTON","16:9  Wide",BS_AUTORADIOBUTTON,386,y,110,24,ID_169,font);
  CheckRadioButton(w,ID_43,ID_169,ID_43+cfg.aspect);
  y+=40; ctl(w,"STATIC","Display",0,24,y+3,120,20,0,bold);
  ctl(w,"BUTTON","Full screen",BS_AUTOCHECKBOX|WS_GROUP|WS_TABSTOP,150,y,120,24,ID_FS,font); CheckDlgButton(w,ID_FS,cfg.fullscreen);
  ctl(w,"BUTTON","Smooth scaling",BS_AUTOCHECKBOX|WS_TABSTOP,290,y,160,24,ID_SM,font); CheckDlgButton(w,ID_SM,cfg.smooth);
  y+=40; ctl(w,"STATIC","Music volume",0,24,y+5,120,20,0,bold); HWND mv=ctl(w,TRACKBAR_CLASSA,"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP|WS_GROUP,146,y,354,30,ID_MV,font);
  y+=36; ctl(w,"STATIC","Effects volume",0,24,y+5,120,20,0,bold); HWND sv=ctl(w,TRACKBAR_CLASSA,"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP|WS_GROUP,146,y,354,30,ID_SV,font);
  for(int i=0;i<2;i++){ HWND t=i?sv:mv; SendMessageA(t,TBM_SETRANGE,FALSE,MAKELPARAM(0,100)); SendMessageA(t,TBM_SETPAGESIZE,0,10); SendMessageA(t,TBM_SETPOS,TRUE,i?cfg.sfx_vol:cfg.music_vol); }
  ctl(w,"STATIC","Player 1: arrows, Space/Z fire, X change, C bomb.   Player 2: W A S D, left Ctrl / Alt / Shift.\nEnter starts or joins, Esc goes back. Alt+Enter toggles full screen. Game controllers work too.",0,24,382,472,48,200,font);
  ctl(w,"BUTTON","Quit",BS_PUSHBUTTON|WS_TABSTOP|WS_GROUP,290,442,96,32,IDCANCEL,font);
  HWND p=ctl(w,"BUTTON","Play",BS_DEFPUSHBUTTON|WS_TABSTOP,392,442,108,32,IDOK,font);
  ShowWindow(w,SW_SHOW); SetForegroundWindow(w); SetFocus(p);
  if(getenv("SL_AUTOPLAY")) PostMessageA(w,WM_COMMAND,IDOK,0);
  MSG msg; while(GetMessageA(&msg,0,0,0)>0){ if(!IsDialogMessageA(w,&msg)){ TranslateMessage(&msg); DispatchMessageA(&msg); } }
  if(result) save_cfg(); return result; }
static void exe_dir(char*o,int n){ GetModuleFileNameA(0,o,n); char*b=strrchr(o,'\\'); if(b)*b=0; }
int main(int argc,char**argv){
  mem_reserve();
  const char*dd=getenv("SL_DATA"); if(dd) snprintf(data_dir,1024,"%s",dd); else { char e[1024]; exe_dir(e,1000); snprintf(data_dir,1024,"%s\\data",e); } snprintf(mp3_dir,1024,"%s\\music",data_dir);
  const char*sd=getenv("SL_SAVE"); if(sd) snprintf(save_dir,1024,"%s",sd); else { char a[MAX_PATH]; if(SHGetFolderPathA(0,CSIDL_APPDATA,0,0,a)!=S_OK) strcpy(a,"."); snprintf(save_dir,1024,"%s\\SideLine",a); } CreateDirectoryA(save_dir,0);
  snprintf(ini,sizeof ini,"%s\\settings.ini",save_dir);
  if(!getenv("SL_CONSOLE")){ char lg[1100]; snprintf(lg,sizeof lg,"%s\\sideline.log",save_dir); freopen(lg,"w",stderr); setvbuf(stderr,0,_IONBF,0); }
  if(getenv("SL_TRACE")) trace=atoi(getenv("SL_TRACE")); int asp=-1; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--aspect")&&i+1<argc){ const char*a=argv[++i]; asp=!strcmp(a,"16:9")?2:!strcmp(a,"16:10")?1:0; } else if(!strcmp(argv[i],"--fullscreen")) cfg.fullscreen=1; }
  if(asp>=0){ int f=cfg.fullscreen; load_cfg(); cfg.aspect=asp; cfg.fullscreen=f; } else if(!launcher_run()) return 0;
  video_open(); audio_open(); atexit(audio_close); rt_start(); return 0; }
