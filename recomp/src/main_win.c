#define COBJMACROS
// Windows entry point: launcher window (settings, game files, controllers), then the recompiled game.
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include "rt.h"
#include "import.h"
#include <sys/stat.h>
Config cfg={2,0,0,90,100,{0,0}};
char data_dir[1024],save_dir[1024],mp3_dir[1024],res_dir[1024]; extern int trace; void rt_start(void); void mem_reserve(void);
static char ini[1100];
static void load_cfg(void){ cfg_load(ini); }
static void save_cfg(void){ cfg_save(ini); }
// ---- launcher
enum{ ID_43=101,ID_1610,ID_169,ID_FS,ID_SM,ID_MV,ID_SV,ID_P1,ID_P2,ID_B1,ID_B2,ID_FILE,ID_DIR,ID_STATUS,ID_BAR };
#define LH 584
static HBITMAP banner; static int bw,bh,result,dpi=96; static HFONT font,bold; static HWND hwin;
static int S(int v){ return MulDiv(v,dpi,96); }
static HWND ctl(HWND p,const char*cls,const char*t,DWORD st,int x,int y,int w,int h,int id,HFONT f){ HWND c=CreateWindowExA(0,cls,t,WS_CHILD|WS_VISIBLE|st,S(x),S(y),S(w),S(h),p,(HMENU)(INT_PTR)id,GetModuleHandle(0),0); SendMessageA(c,WM_SETFONT,(WPARAM)f,0); return c; }
static PadInfo pl[16]; static int npl,ready,busy; static char error[400];
// Lists the controllers; one that was chosen stays in the list when it isn't connected.
static void show_pads(HWND w,int first){ for(int i=0;i<2;i++){ HWND c=GetDlgItem(w,ID_P1+i); int k=(int)SendMessageA(c,CB_GETCURSEL,0,0),now=first||k<0?cfg.pad[i]:(int)SendMessageA(c,CB_GETITEMDATA,k,0),found=0; SendMessageA(c,CB_RESETCONTENT,0,0);
    for(k=-2;k<=npl;k++){ int id=k==-2?0:k==-1?-1:k<npl?pl[k].id:now; if(k==npl&&found) break; int at=(int)SendMessageA(c,CB_ADDSTRING,0,(LPARAM)(k==-2?"Automatic":k==-1?"Off":k<npl?pl[k].name:"Not connected")); SendMessageA(c,CB_SETITEMDATA,at,id); if(id==now&&!found){ found=1; SendMessageA(c,CB_SETCURSEL,at,0); } } EnableWindow(GetDlgItem(w,ID_B1+i),now!=-1); } }
static void show(HWND w){ ready=import_ready(data_dir); ShowWindow(GetDlgItem(w,ID_BAR),busy?SW_SHOW:SW_HIDE); EnableWindow(GetDlgItem(w,IDOK),ready&&!busy); EnableWindow(GetDlgItem(w,ID_FILE),!busy); EnableWindow(GetDlgItem(w,ID_DIR),!busy);
  SetDlgItemTextA(w,ID_STATUS,busy?"Importing the game and its music...":error[0]?error:!ready?"To start, choose your copy of SideLine: a zip (such as eXoDOS's), its CD image, or the game's folder. You can also drop it here.":import_has_music(data_dir)?"Ready to play. The two buttons on the left replace the game files.":"Ready to play, without music: it wasn't in the files you chose.");
  InvalidateRect(GetDlgItem(w,ID_STATUS),0,TRUE); if(!busy) SetFocus(GetDlgItem(w,ready?IDOK:ID_FILE)); }
static void begin(HWND w,const char*p){ if(busy||getenv("SL_DATA")) return; error[0]=0; busy=import_start(p,data_dir); show(w); }
static void pick(HWND w,int folder){ IFileOpenDialog*d=0; if(FAILED(CoCreateInstance(&CLSID_FileOpenDialog,0,CLSCTX_INPROC_SERVER,&IID_IFileOpenDialog,(void**)&d))) return; DWORD o=0; IFileOpenDialog_GetOptions(d,&o); IFileOpenDialog_SetOptions(d,o|FOS_FORCEFILESYSTEM|(folder?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST));
  IFileOpenDialog_SetTitle(d,folder?L"Choose the folder that holds SideLine":L"Choose SideLine: a zip or a CD image"); if(!folder){ COMDLG_FILTERSPEC f[]={{L"Zip or CD image",L"*.zip;*.cue;*.bin;*.img;*.iso"},{L"All files",L"*.*"}}; IFileOpenDialog_SetFileTypes(d,2,f); }
  IShellItem*it=0; char p[2048]=""; if(SUCCEEDED(IFileOpenDialog_Show(d,w))&&SUCCEEDED(IFileOpenDialog_GetResult(d,&it))){ PWSTR s=0; if(SUCCEEDED(IShellItem_GetDisplayName(it,SIGDN_FILESYSPATH,&s))){ WideCharToMultiByte(CP_ACP,0,s,-1,p,sizeof p,0,0); CoTaskMemFree(s); } IShellItem_Release(it); }
  IFileOpenDialog_Release(d); if(*p) begin(w,p); }
static void read_ui(HWND w){ for(int i=0;i<2;i++){ int k=(int)SendDlgItemMessageA(w,ID_P1+i,CB_GETCURSEL,0,0); if(k>=0) cfg.pad[i]=(int)SendDlgItemMessageA(w,ID_P1+i,CB_GETITEMDATA,k,0); }
   cfg.aspect=IsDlgButtonChecked(w,ID_169)?2:IsDlgButtonChecked(w,ID_1610)?1:0; cfg.fullscreen=IsDlgButtonChecked(w,ID_FS)==BST_CHECKED; cfg.smooth=IsDlgButtonChecked(w,ID_SM)==BST_CHECKED;
  cfg.music_vol=(int)SendDlgItemMessageA(w,ID_MV,TBM_GETPOS,0,0); cfg.sfx_vol=(int)SendDlgItemMessageA(w,ID_SV,TBM_GETPOS,0,0); }
// One player's controller buttons: click an action, then press the button.
static int who,kwait,kthere; static HWND kwin;
static void kshow(void){ char t[160]; kthere=pad_there(who); for(int a=0;a<NACT;a++){ map_label(who,a,t,sizeof t); SetDlgItemTextA(kwin,300+a,kwait==a?"Press a button...":t); EnableWindow(GetDlgItem(kwin,300+a),kthere); }
  if(!kthere) strcpy(t,"Connect a controller to change its buttons."); else if(kwait<0) strcpy(t,"Click an action, then press the button you want for it. The stick and the d-pad always move."); else snprintf(t,sizeof t,"Press the button for \"%s\" on the controller. Esc keeps it as it was.",act_name[kwait]);
  SetDlgItemTextA(kwin,ID_STATUS,t); InvalidateRect(GetDlgItem(kwin,ID_STATUS),0,TRUE); }
static LRESULT CALLBACK kproc(HWND w,UINT m,WPARAM wp,LPARAM lp){ int id=LOWORD(wp);
  switch(m){
  case WM_COMMAND: if(id>=300&&id<300+NACT){ int a=kwait==id-300?-1:id-300; pad_unlisten(); kwait=a; if(a>=0) pad_listen(who); kshow(); return 0; }
    if(id==310||(id==IDCANCEL&&kwait>=0)){ pad_unlisten(); kwait=-1; if(id==310) map_reset(who); kshow(); return 0; } if(id==IDOK||id==IDCANCEL){ SendMessageA(w,WM_CLOSE,0,0); return 0; } break;
  case WM_TIMER: if(kwait>=0){ int b=pad_heard(); if(b>=0){ map_set(who,kwait,b); pad_unlisten(); kwait=-1; kshow(); } } if(pad_there(who)!=kthere){ if(kthere){ pad_unlisten(); kwait=-1; } kshow(); } return 0;
  case WM_CTLCOLORSTATIC: SetBkMode((HDC)wp,TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
  case WM_CLOSE: pad_unlisten(); EnableWindow(hwin,TRUE); DestroyWindow(w); kwin=0; return 0; }
  return DefWindowProcA(w,m,wp,lp); }
static void buttons_run(int p){
  static int reg; if(!reg){ reg=1; WNDCLASSEXA wc={sizeof wc}; wc.lpfnWndProc=kproc; wc.hInstance=GetModuleHandle(0); wc.hCursor=LoadCursor(0,IDC_ARROW); wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW); wc.lpszClassName="SideLineButtons"; RegisterClassExA(&wc); }
  who=p; kwait=-1; DWORD st=WS_POPUP|WS_CAPTION|WS_SYSMENU; RECT r={0,0,S(400),S(304)},o; AdjustWindowRect(&r,st,FALSE); GetWindowRect(hwin,&o); int W=r.right-r.left,H=r.bottom-r.top;
  kwin=CreateWindowExA(WS_EX_DLGMODALFRAME,"SideLineButtons",p?"Player 2's buttons":"Player 1's buttons",st,(o.left+o.right-W)/2,(o.top+o.bottom-H)/2,W,H,hwin,0,GetModuleHandle(0),0); if(!kwin) return;
  for(int a=0;a<NACT;a++){ ctl(kwin,"STATIC",act_name[a],0,24,20+a*36+5,130,20,0,bold); ctl(kwin,"BUTTON","",BS_PUSHBUTTON|WS_TABSTOP,160,20+a*36,216,28,300+a,font); }
  ctl(kwin,"STATIC","",0,24,206,352,40,ID_STATUS,font); ctl(kwin,"BUTTON","Use defaults",BS_PUSHBUTTON|WS_TABSTOP,24,256,120,32,310,font); ctl(kwin,"BUTTON","Done",BS_DEFPUSHBUTTON|WS_TABSTOP,280,256,96,32,IDOK,font);
  kshow(); SetTimer(kwin,1,40,0); EnableWindow(hwin,FALSE); ShowWindow(kwin,SW_SHOW); SetFocus(GetDlgItem(kwin,kthere?300:IDOK));
  MSG m; while(kwin){ int k=GetMessageA(&m,0,0,0); if(k<=0){ if(!k) PostQuitMessage((int)m.wParam); break; } if(!IsDialogMessageA(kwin,&m)){ TranslateMessage(&m); DispatchMessageA(&m); } }
  SetFocus(GetDlgItem(hwin,ID_B1+p)); }
static LRESULT CALLBACK wproc(HWND w,UINT m,WPARAM wp,LPARAM lp){
  switch(m){
  case WM_COMMAND: if(LOWORD(wp)==ID_B1||LOWORD(wp)==ID_B2){ read_ui(w); buttons_run(LOWORD(wp)-ID_B1); return 0; }
    if((LOWORD(wp)==ID_P1||LOWORD(wp)==ID_P2)&&HIWORD(wp)==CBN_SELCHANGE){ read_ui(w); for(int i=0;i<2;i++) EnableWindow(GetDlgItem(w,ID_B1+i),cfg.pad[i]!=-1); return 0; }
    if(LOWORD(wp)==IDOK){ if(!ready||busy){ if(!busy) pick(w,0); return 0; } read_ui(w); result=1; DestroyWindow(w); return 0; } if(LOWORD(wp)==ID_FILE||LOWORD(wp)==ID_DIR){ pick(w,LOWORD(wp)==ID_DIR); return 0; } if(LOWORD(wp)==IDCANCEL){ read_ui(w); result=0; DestroyWindow(w); return 0; } break;
  case WM_PAINT: { PAINTSTRUCT ps; HDC d=BeginPaint(w,&ps); RECT r; GetClientRect(w,&r); RECT t={0,0,r.right,S(170)}; FillRect(d,&t,(HBRUSH)GetStockObject(BLACK_BRUSH));
    if(banner){ HDC m2=CreateCompatibleDC(d); HGDIOBJ o=SelectObject(m2,banner); int H=S(170),W=MulDiv(bw,H,bh); if(W>r.right){ W=r.right; H=MulDiv(bh,W,bw); } SetStretchBltMode(d,HALFTONE); SetBrushOrgEx(d,0,0,0);
      StretchBlt(d,(r.right-W)/2,(S(170)-H)/2,W,H,m2,0,0,bw,bh,SRCCOPY); SelectObject(m2,o); DeleteDC(m2); }
    EndPaint(w,&ps); return 0; }
  case WM_CTLCOLORSTATIC: { HDC d=(HDC)wp; SetBkMode(d,TRANSPARENT); int id=GetDlgCtrlID((HWND)lp); if(id==200) SetTextColor(d,GetSysColor(COLOR_GRAYTEXT)); else if(id==ID_STATUS&&error[0]&&!busy) SetTextColor(d,RGB(190,40,30)); return (LRESULT)GetSysColorBrush(COLOR_WINDOW); }
  case WM_DROPFILES: { char p[2048]; if(DragQueryFileA((HDROP)wp,0,p,sizeof p)) begin(w,p); DragFinish((HDROP)wp); return 0; }
  case WM_TIMER: { PadInfo l[16]; memset(l,0,sizeof l); int n=pad_list(l,16); if(n!=npl||memcmp(l,pl,sizeof l)){ if(!SendDlgItemMessageA(w,ID_P1,CB_GETDROPPEDSTATE,0,0)&&!SendDlgItemMessageA(w,ID_P2,CB_GETDROPPEDSTATE,0,0)){ npl=n; memcpy(pl,l,sizeof l); show_pads(w,0); } }
    if(busy){ const char*e; int s=import_state(&e); SendDlgItemMessageA(w,ID_BAR,PBM_SETPOS,import_percent,0); if(s>1){ busy=0; snprintf(error,sizeof error,"%s",s==3?e:""); show(w); if(s==2&&getenv("SL_AUTOPLAY")) PostMessageA(w,WM_COMMAND,IDOK,0); } } return 0; }
  case WM_CLOSE: read_ui(w); result=0; DestroyWindow(w); return 0;
  case WM_DESTROY: PostQuitMessage(0); return 0; }
  return DefWindowProcA(w,m,wp,lp); }
int launcher_run(void){
  load_cfg(); INITCOMMONCONTROLSEX ic={sizeof ic,ICC_BAR_CLASSES|ICC_STANDARD_CLASSES|ICC_PROGRESS_CLASS}; InitCommonControlsEx(&ic); CoInitializeEx(0,COINIT_APARTMENTTHREADED); pad_open();
  HDC sd=GetDC(0); dpi=GetDeviceCaps(sd,LOGPIXELSX); ReleaseDC(0,sd);
  NONCLIENTMETRICSA nm={sizeof nm}; SystemParametersInfoA(SPI_GETNONCLIENTMETRICS,sizeof nm,&nm,0); font=CreateFontIndirectA(&nm.lfMessageFont); nm.lfMessageFont.lfWeight=FW_BOLD; bold=CreateFontIndirectA(&nm.lfMessageFont);
  char bp[1100]; snprintf(bp,sizeof bp,"%s\\banner.bmp",res_dir); banner=LoadImageA(0,bp,IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION); if(banner){ BITMAP b; GetObject(banner,sizeof b,&b); bw=b.bmWidth; bh=b.bmHeight; }
  WNDCLASSEXA wc={sizeof wc}; wc.lpfnWndProc=wproc; wc.hInstance=GetModuleHandle(0); wc.hCursor=LoadCursor(0,IDC_ARROW); wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW); wc.lpszClassName="SideLineLauncher";
  wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(1)); wc.hIconSm=wc.hIcon; RegisterClassExA(&wc);
  DWORD st=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX; RECT r={0,0,S(520),S(LH)}; AdjustWindowRect(&r,st,FALSE);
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
  y+=38; ctl(w,"STATIC","Controllers",0,24,y+3,120,20,0,bold); for(int i=0;i<2;i++){ ctl(w,"STATIC",i?"Player 2":"Player 1",0,150,y+3+i*30,66,20,0,font); ctl(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP|WS_GROUP,220,y+i*30,186,300,ID_P1+i,font); ctl(w,"BUTTON","Buttons...",BS_PUSHBUTTON|WS_TABSTOP|WS_GROUP,412,y+i*30-1,88,26,ID_B1+i,font); }
  y+=64; ctl(w,"STATIC","Player 1: arrows, Space/Z fire, X change, C bomb.   Player 2: W A S D, left Ctrl / Alt / Shift.\nEnter starts or joins, Esc goes back. Alt+Enter toggles full screen.",0,24,y,472,48,200,font);
  ctl(w,"STATIC","",0,24,470,472,36,ID_STATUS,font); ctl(w,PROGRESS_CLASSA,"",0,24,508,472,14,ID_BAR,font);
  ctl(w,"BUTTON","Zip or image...",BS_PUSHBUTTON|WS_TABSTOP|WS_GROUP,24,536,122,32,ID_FILE,font); ctl(w,"BUTTON","Folder...",BS_PUSHBUTTON|WS_TABSTOP,152,536,122,32,ID_DIR,font);
  ctl(w,"BUTTON","Quit",BS_PUSHBUTTON|WS_TABSTOP,290,536,96,32,IDCANCEL,font);
  HWND p=ctl(w,"BUTTON","Play",BS_DEFPUSHBUTTON|WS_TABSTOP,392,536,108,32,IDOK,font);
  npl=pad_list(pl,16); show_pads(w,1); DragAcceptFiles(w,TRUE); SetTimer(w,1,300,0);
  ShowWindow(w,SW_SHOW); SetForegroundWindow(w); show(w); if(getenv("SL_IMPORT")) begin(w,getenv("SL_IMPORT")); (void)p;
  if(getenv("SL_AUTOPLAY")&&ready&&!busy) PostMessageA(w,WM_COMMAND,IDOK,0);
  MSG msg; while(GetMessageA(&msg,0,0,0)>0){ if(!IsDialogMessageA(w,&msg)){ TranslateMessage(&msg); DispatchMessageA(&msg); } }
  save_cfg(); pad_shut(); return result; }
static void exe_dir(char*o,int n){ GetModuleFileNameA(0,o,n); char*b=strrchr(o,'\\'); if(b)*b=0; }
int main(int argc,char**argv){
  mem_reserve();
  const char*sd=getenv("SL_SAVE"); if(!sd||!*sd) sd=getenv("RECOMPLAUNCHER_DATA"); if(sd&&!*sd) sd=0; if(sd) snprintf(save_dir,1024,"%s",sd); else { char a[MAX_PATH]; if(SHGetFolderPathA(0,CSIDL_APPDATA,0,0,a)!=S_OK) strcpy(a,"."); snprintf(save_dir,1024,"%s\\SideLine",a); } CreateDirectoryA(save_dir,0);
  char e[1024]; exe_dir(e,1000); const char*dd=getenv("SL_DATA"),*rd=getenv("SL_RES"); if(dd) snprintf(data_dir,1024,"%s",dd); else snprintf(data_dir,1024,"%s\\game",save_dir); snprintf(mp3_dir,1024,"%s\\music",data_dir);
  if(rd) snprintf(res_dir,1024,"%s",rd); else snprintf(res_dir,1024,"%s\\data",e);
  snprintf(ini,sizeof ini,"%s\\settings.ini",save_dir);
  int sr=setup_run(argc,argv); if(sr>=0) return sr;
  if(!getenv("SL_CONSOLE")){ char lg[1100]; snprintf(lg,sizeof lg,"%s\\sideline.log",save_dir); freopen(lg,"w",stderr); setvbuf(stderr,0,_IONBF,0); }
  if(getenv("SL_TRACE")) trace=atoi(getenv("SL_TRACE")); int asp=-1,fs=0,play=0; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--aspect")&&i+1<argc){ const char*a=argv[++i]; asp=!strcmp(a,"16:9")?2:!strcmp(a,"16:10")?1:0; } else if(!strcmp(argv[i],"--fullscreen")) fs=1; else if(!strcmp(argv[i],"--play")) play=1;
    else if(!strcmp(argv[i],"--import")&&i+1<argc){ char m[400]; int ok=import_run(argv[++i],data_dir,m,400); fprintf(stderr,"%s\n",ok?"Imported.":m); return !ok; } }
  const char*mode=getenv("RECOMPLAUNCHER_MODE"); // --play: straight into the game, with the saved settings
  if((asp>=0||play)&&import_ready(data_dir)){ load_cfg(); if(asp>=0){ cfg.aspect=asp; cfg.fullscreen=fs; } else if(fs||(mode&&!strcmp(mode,"bigpicture"))) cfg.fullscreen=1; } else if(!launcher_run()) return 0;
  video_open(); audio_open(); atexit(audio_close); rt_start(); return 0; }
