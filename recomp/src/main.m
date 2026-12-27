// Entry point: launcher window (settings, game files, controllers), then the recompiled game.
#import <Cocoa/Cocoa.h>
#include "rt.h"
#include "import.h"
#include <sys/stat.h>
Config cfg={2,0,0,90,100,{0,0}};
char data_dir[1024],save_dir[1024],mp3_dir[1024],res_dir[1024]; extern int trace; void rt_start(void);
static int portable; static char ini[1100];   // portable: settings.ini in save_dir instead of the user defaults
static int clampi(NSInteger v,int lo,int hi,int d){ return v<lo||v>hi?d:(int)v; }
static void load_cfg(void){ if(portable){ cfg_load(ini); return; } NSUserDefaults*u=NSUserDefaults.standardUserDefaults; [u registerDefaults:@{@"aspect":@2,@"fullscreen":@0,@"smooth":@0,@"music":@90,@"sfx":@100}];
  cfg.aspect=clampi([u integerForKey:@"aspect"],0,2,2); cfg.fullscreen=[u boolForKey:@"fullscreen"]; cfg.smooth=[u boolForKey:@"smooth"]; cfg.music_vol=clampi([u integerForKey:@"music"],0,100,90); cfg.sfx_vol=clampi([u integerForKey:@"sfx"],0,100,100);
  cfg.pad[0]=(int)[u integerForKey:@"pad1"]; cfg.pad[1]=(int)[u integerForKey:@"pad2"];
  for(int p=0;p<2;p++) for(int a=0;a<NACT;a++){ char k[16]; map_key(p,a,k); NSString*s=[u stringForKey:@(k)]; if(s) map_read(k,s.UTF8String); } }
static void save_cfg(void){ if(portable){ cfg_save(ini); return; } NSUserDefaults*u=NSUserDefaults.standardUserDefaults; [u setInteger:cfg.aspect forKey:@"aspect"]; [u setBool:cfg.fullscreen forKey:@"fullscreen"]; [u setBool:cfg.smooth forKey:@"smooth"]; [u setInteger:cfg.music_vol forKey:@"music"]; [u setInteger:cfg.sfx_vol forKey:@"sfx"];
  [u setInteger:cfg.pad[0] forKey:@"pad1"]; [u setInteger:cfg.pad[1] forKey:@"pad2"];
  for(int p=0;p<2;p++) for(int a=0;a<NACT;a++){ char k[16],t[64]; map_key(p,a,k); map_write(p,a,t); [u setObject:@(t) forKey:@(k)]; } [u synchronize]; }

static BOOL busy;   // an import is running
@class Launcher;
@interface DropView:NSView @property(weak)Launcher*to; @end
@interface Launcher:NSObject<NSWindowDelegate>{ @public
  NSWindow*win; NSSegmentedControl*aspect; NSButton*full,*smooth,*play,*quit,*files; NSSlider*music,*sfx; NSPopUpButton*pads[2]; NSButton*btns[2]; NSTextField*status; NSProgressIndicator*bar; NSString*error; PadInfo list[16]; int npad,result; }
-(void)import:(NSURL*)u; @end
@implementation DropView
-(NSDragOperation)draggingEntered:(id<NSDraggingInfo>)i{ return import_state(0)==1?NSDragOperationNone:NSDragOperationCopy; }
-(BOOL)performDragOperation:(id<NSDraggingInfo>)i{ NSURL*u=[NSURL URLFromPasteboard:i.draggingPasteboard]; if(!u.isFileURL) return NO; [self.to import:u]; return YES; }
@end
static NSTextField*label(NSView*v,NSString*s,NSRect r,CGFloat sz,BOOL bold){ NSTextField*t=[NSTextField labelWithString:s]; t.frame=r; t.font=bold?[NSFont boldSystemFontOfSize:sz]:[NSFont systemFontOfSize:sz]; [v addSubview:t]; return t; }
// One player's controller buttons: click an action, then press the button.
@interface Buttons:NSObject<NSWindowDelegate>{ @public NSWindow*win; NSButton*act[NACT]; NSTextField*info; int p,wait,there; } @end
@implementation Buttons
-(void)show{ char t[96]; there=pad_there(p); for(int a=0;a<NACT;a++){ map_label(p,a,t,96); act[a].title=wait==a?@"Press a button…":@(t); act[a].enabled=there; }
  info.stringValue=!there?@"Connect a controller to change its buttons.":wait<0?@"Click an action, then press the button you want for it. The stick and the d-pad always move.":[NSString stringWithFormat:@"Press the button for \u201c%s\u201d on the controller, or click it again to keep it as it was.",act_name[wait]]; }
-(void)pick:(NSButton*)b{ int a=(int)b.tag; pad_unlisten(); wait=wait==a?-1:a; if(wait>=0) pad_listen(p); [self show]; }
-(void)reset:(id)s{ pad_unlisten(); wait=-1; map_reset(p); [self show]; }
-(void)done:(id)s{ [NSApp stopModal]; }
-(BOOL)windowShouldClose:(id)s{ [NSApp stopModal]; return NO; }
-(void)tick:(NSTimer*)t{ if(wait>=0){ int b=pad_heard(); if(b>=0){ map_set(p,wait,b); pad_unlisten(); wait=-1; [self show]; } } if(pad_there(p)!=there){ if(there){ pad_unlisten(); wait=-1; } [self show]; } }
@end
static void buttons_run(NSWindow*over,int p){
  Buttons*d=[Buttons new]; d->p=p; d->wait=-1; const CGFloat W=400,H=312; NSWindow*w=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,W,H) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
  d->win=w; w.title=[NSString stringWithFormat:@"Player %d\u2019s buttons",p+1]; w.delegate=d; w.releasedWhenClosed=NO; NSRect o=over.frame; [w setFrameOrigin:NSMakePoint(NSMidX(o)-W/2,NSMidY(o)-H/2)];
  for(int a=0;a<NACT;a++){ CGFloat y=H-46-a*36; label(w.contentView,@(act_name[a]),NSMakeRect(24,y+3,130,20),13,YES); NSButton*b=[NSButton buttonWithTitle:@"" target:d action:@selector(pick:)]; b.tag=a; b.frame=NSMakeRect(160,y-4,222,32); b.accessibilityLabel=[NSString stringWithFormat:@"Button for %s",act_name[a]]; d->act[a]=b; [w.contentView addSubview:b]; }
  d->info=label(w.contentView,@"",NSMakeRect(24,58,352,36),12,NO); d->info.maximumNumberOfLines=2; d->info.lineBreakMode=NSLineBreakByWordWrapping; d->info.textColor=NSColor.secondaryLabelColor;
  NSButton*r=[NSButton buttonWithTitle:@"Use Defaults" target:d action:@selector(reset:)]; r.frame=NSMakeRect(18,12,130,32); [w.contentView addSubview:r];
  NSButton*k=[NSButton buttonWithTitle:@"Done" target:d action:@selector(done:)]; k.frame=NSMakeRect(286,12,96,32); k.keyEquivalent=@"\r"; [w.contentView addSubview:k];
  [d show]; if(getenv("SL_BUTTONS")&&getenv("SL_BUTTONS")[1]) [d pick:d->act[getenv("SL_BUTTONS")[1]-'0']];
  NSTimer*t=[NSTimer timerWithTimeInterval:.04 target:d selector:@selector(tick:) userInfo:nil repeats:YES]; [NSRunLoop.currentRunLoop addTimer:t forMode:NSModalPanelRunLoopMode];
  [w makeKeyAndOrderFront:nil]; [NSApp runModalForWindow:w]; [t invalidate]; pad_unlisten(); [w orderOut:nil]; }
@implementation Launcher
-(void)buttons:(NSButton*)b{ int p=(int)b.tag; cfg.pad[p]=(int)pads[p].selectedTag; buttons_run(win,p); [win makeKeyWindow]; }
-(void)padChosen:(id)s{ for(int i=0;i<2;i++) btns[i].enabled=pads[i].selectedTag!=-1; }
-(void)play:(id)s{ if(!import_ready(data_dir)||busy) return; result=1; [NSApp stopModal]; }
-(void)quit:(id)s{ result=0; [NSApp stopModal]; }
-(BOOL)windowShouldClose:(id)s{ [self quit:s]; return YES; }
-(void)choose:(id)s{ if(busy) return; NSOpenPanel*p=[NSOpenPanel openPanel]; p.message=@"Choose your copy of SideLine: the game's folder, a zip (such as eXoDOS's) or its CD image"; p.prompt=@"Import"; p.canChooseDirectories=YES; if([p runModal]==NSModalResponseOK&&p.URL) [self import:p.URL]; }
-(void)import:(NSURL*)u{ if(busy||getenv("SL_DATA")) return; error=nil; busy=import_start(u.fileSystemRepresentation,data_dir); [self show]; }
// Lists the controllers; one that was chosen stays in the list when it isn't connected.
-(void)showPads{ for(int i=0;i<2;i++){ NSPopUpButton*b=pads[i]; int now=b.numberOfItems?(int)b.selectedTag:cfg.pad[i]; [b removeAllItems];
    void(^add)(NSString*,int)=^(NSString*n,int id){ NSMenuItem*m=[[NSMenuItem alloc]initWithTitle:n action:nil keyEquivalent:@""]; m.tag=id; [b.menu addItem:m]; };
    add(@"Automatic",0); add(@"Off",-1); for(int k=0;k<npad;k++) add(@(list[k].name)?:@"Controller",list[k].id); if([b indexOfItemWithTag:now]<0) add(@"Not connected",now); [b selectItemWithTag:now]; } [self padChosen:nil]; }
-(void)show{ BOOL ok=import_ready(data_dir); play.hidden=!ok; play.enabled=!busy; files.enabled=!busy; files.title=ok?@"Replace Game Files…":@"Import Game Files…"; play.keyEquivalent=ok?@"\r":@""; files.keyEquivalent=ok?@"":@"\r"; files.frame=ok?NSMakeRect(18,12,170,32):NSMakeRect(330,12,170,32); quit.frame=NSMakeRect(ok?290:232,12,96,32);
  bar.hidden=!busy; status.textColor=error?NSColor.systemRedColor:NSColor.labelColor;
  status.stringValue=busy?@"Importing the game and its music…":error?error:!ok?@"To start, choose your copy of SideLine: the game's folder, a zip (such as eXoDOS's) or its CD image. You can also drop it here.":import_has_music(data_dir)?@"Ready to play.":@"Ready to play, without music: the CD's music wasn't in the files you chose."; }
-(void)tick:(NSTimer*)t{ static int ticks; if(++ticks==(getenv("SL_LSHOT_AT")?atoi(getenv("SL_LSHOT_AT")):4)&&getenv("SL_LSHOT")){ NSWindow*top=NSApp.modalWindow?:win; NSView*v=top.contentView.superview; NSBitmapImageRep*r=[v bitmapImageRepForCachingDisplayInRect:v.bounds]; [v cacheDisplayInRect:v.bounds toBitmapImageRep:r]; [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(getenv("SL_LSHOT")) atomically:YES]; }
  PadInfo l[16]; memset(l,0,sizeof l); int n=pad_list(l,16); if(n!=npad||memcmp(l,list,sizeof l)){ npad=n; memcpy(list,l,sizeof l); [self showPads]; }
  if(!busy) return; const char*e; int s=import_state(&e); bar.doubleValue=import_percent; if(s>1){ busy=NO; error=s==3?@(e):nil; [self show]; if(getenv("SL_AUTOPLAY")&&s==2) [self play:nil]; } }
@end

int launcher_run(void){
  load_cfg(); [NSApplication sharedApplication]; [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
  NSMenu*mb=[NSMenu new]; NSMenuItem*mi=[NSMenuItem new]; [mb addItem:mi]; NSMenu*am=[NSMenu new]; [am addItemWithTitle:@"Quit SideLine" action:@selector(terminate:) keyEquivalent:@"q"]; mi.submenu=am; NSApp.mainMenu=mb;
  Launcher*d=[Launcher new]; const CGFloat W=520,H=572; pad_open();
  NSWindow*w=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,W,H) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO]; d->win=w; w.title=@"SideLine"; w.delegate=d; w.releasedWhenClosed=NO; [w center];
  DropView*v=[[DropView alloc]initWithFrame:NSMakeRect(0,0,W,H)]; v.to=d; [v registerForDraggedTypes:@[NSPasteboardTypeFileURL]]; w.contentView=v;
  NSImage*im=[[NSImage alloc]initWithContentsOfFile:[NSString stringWithFormat:@"%s/banner.png",res_dir]]; CGFloat y=H-170;
  if(im){ NSImageView*iv=[[NSImageView alloc]initWithFrame:NSMakeRect(0,y,W,170)]; iv.image=im; iv.imageScaling=NSImageScaleProportionallyUpOrDown; iv.wantsLayer=YES; iv.layer.backgroundColor=NSColor.blackColor.CGColor; [iv unregisterDraggedTypes]; [v addSubview:iv]; } else label(v,@"SIDELINE",NSMakeRect(24,y+60,470,40),30,YES);
  y-=40; label(v,@"Aspect ratio",NSMakeRect(24,y,120,20),13,YES);
  d->aspect=[NSSegmentedControl segmentedControlWithLabels:@[@"4:3  Original",@"16:10  Wide",@"16:9  Wide"] trackingMode:NSSegmentSwitchTrackingSelectOne target:nil action:nil]; d->aspect.frame=NSMakeRect(150,y-4,346,26); d->aspect.selectedSegment=cfg.aspect; [v addSubview:d->aspect];
  y-=38; label(v,@"Display",NSMakeRect(24,y,120,20),13,YES);
  d->full=[NSButton checkboxWithTitle:@"Full screen" target:nil action:nil]; d->full.frame=NSMakeRect(150,y,120,20); d->full.state=cfg.fullscreen; [v addSubview:d->full];
  d->smooth=[NSButton checkboxWithTitle:@"Smooth scaling" target:nil action:nil]; d->smooth.frame=NSMakeRect(290,y,160,20); d->smooth.state=cfg.smooth; [v addSubview:d->smooth];
  y-=36; label(v,@"Music volume",NSMakeRect(24,y,120,20),13,YES); d->music=[NSSlider sliderWithValue:cfg.music_vol minValue:0 maxValue:100 target:nil action:nil]; d->music.frame=NSMakeRect(150,y-2,346,24); [v addSubview:d->music];
  y-=34; label(v,@"Effects volume",NSMakeRect(24,y,120,20),13,YES); d->sfx=[NSSlider sliderWithValue:cfg.sfx_vol minValue:0 maxValue:100 target:nil action:nil]; d->sfx.frame=NSMakeRect(150,y-2,346,24); [v addSubview:d->sfx];
  y-=36; label(v,@"Controllers",NSMakeRect(24,y,120,20),13,YES);
  for(int i=0;i<2;i++){ if(i) y-=32; label(v,i?@"Player 2":@"Player 1",NSMakeRect(150,y,70,20),13,NO); NSPopUpButton*b=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(216,y-4,185,26) pullsDown:NO]; b.target=d; b.action=@selector(padChosen:); b.toolTip=@"Automatic uses any controller, even one connected while you play."; b.accessibilityLabel=i?@"Controller for player 2":@"Controller for player 1"; d->pads[i]=b; [v addSubview:b];
    NSButton*k=[NSButton buttonWithTitle:@"Buttons…" target:d action:@selector(buttons:)]; k.tag=i; k.frame=NSMakeRect(402,y-7,100,32); k.accessibilityLabel=i?@"Buttons for player 2":@"Buttons for player 1"; d->btns[i]=k; [v addSubview:k]; }
  NSTextField*hint=label(v,@"Player 1: arrows, Space/Z fire, X change, C bomb.   Player 2: W A S D, left Ctrl / Alt / Shift.\nReturn starts or joins, Esc goes back. Alt+Return toggles full screen.",NSMakeRect(24,y-46,472,32),11,NO); hint.maximumNumberOfLines=2; hint.lineBreakMode=NSLineBreakByWordWrapping; hint.textColor=NSColor.secondaryLabelColor;
  d->status=label(v,@"",NSMakeRect(24,52,472,52),13,NO); d->status.maximumNumberOfLines=3; d->status.lineBreakMode=NSLineBreakByWordWrapping;
  d->bar=[[NSProgressIndicator alloc]initWithFrame:NSMakeRect(24,54,472,20)]; d->bar.indeterminate=NO; [v addSubview:d->bar];
  d->files=[NSButton buttonWithTitle:@"" target:d action:@selector(choose:)]; [v addSubview:d->files];
  d->quit=[NSButton buttonWithTitle:@"Quit" target:d action:@selector(quit:)]; [v addSubview:d->quit];
  d->play=[NSButton buttonWithTitle:@"Play" target:d action:@selector(play:)]; d->play.frame=NSMakeRect(392,12,108,32); [v addSubview:d->play];
  d->npad=pad_list(d->list,16); [d showPads]; [d show];
  NSTimer*t=[NSTimer timerWithTimeInterval:.3 target:d selector:@selector(tick:) userInfo:nil repeats:YES]; [NSRunLoop.currentRunLoop addTimer:t forMode:NSModalPanelRunLoopMode];
  if(getenv("SL_BUTTONS")) [d performSelector:@selector(buttons:) withObject:d->btns[getenv("SL_BUTTONS")[0]=='2'] afterDelay:.3 inModes:@[NSModalPanelRunLoopMode]]; // tests: "1" opens player 1's, "10" waits for their first action
  if(getenv("SL_IMPORT")) [d import:[NSURL fileURLWithPath:@(getenv("SL_IMPORT"))]];
  else if(getenv("SL_AUTOPLAY")) [d performSelector:@selector(play:) withObject:nil afterDelay:1 inModes:@[NSModalPanelRunLoopMode]];
  [w makeKeyAndOrderFront:nil]; [NSApp activateIgnoringOtherApps:YES]; [NSApp runModalForWindow:w]; [t invalidate];
  cfg.aspect=(int)d->aspect.selectedSegment; cfg.fullscreen=d->full.state; cfg.smooth=d->smooth.state; cfg.music_vol=d->music.intValue; cfg.sfx_vol=d->sfx.intValue; for(int i=0;i<2;i++) cfg.pad[i]=(int)d->pads[i].selectedTag;
  save_cfg(); [w orderOut:nil]; pad_shut(); return d->result; }
int main(int argc,char**argv){ @autoreleasepool{
  // RECOMPLAUNCHER_DATA: a launcher keeps everything with the game
  const char*sd=getenv("SL_SAVE"),*rl=getenv("RECOMPLAUNCHER_DATA"); if((!sd||!*sd)&&rl&&*rl){ sd=rl; portable=1; } NSString*sp=sd?@(sd):[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/SideLine"]; [NSFileManager.defaultManager createDirectoryAtPath:sp withIntermediateDirectories:YES attributes:nil error:nil]; snprintf(save_dir,1024,"%s",sp.fileSystemRepresentation);
  const char*dd=getenv("SL_DATA"); if(dd) snprintf(data_dir,1024,"%s",dd); else snprintf(data_dir,1024,"%s/game",save_dir); snprintf(mp3_dir,1024,"%s/music",data_dir);
  const char*rd=getenv("SL_RES"); snprintf(res_dir,1024,"%s",rd?rd:NSBundle.mainBundle.resourcePath.fileSystemRepresentation);
  snprintf(ini,sizeof ini,"%s/settings.ini",save_dir); int sr=setup_run(argc,argv); if(sr>=0) return sr;
  if(portable&&!getenv("SL_CONSOLE")){ char lg[1100]; snprintf(lg,sizeof lg,"%s/sideline.log",save_dir); if(freopen(lg,"w",stderr)) setvbuf(stderr,0,_IONBF,0); }
  if(getenv("SL_TRACE")) trace=atoi(getenv("SL_TRACE")); int asp=-1,fs=0,play=0; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--aspect")&&i+1<argc){ const char*a=argv[++i]; asp=!strcmp(a,"16:9")?2:!strcmp(a,"16:10")?1:0; } else if(!strcmp(argv[i],"--fullscreen")) fs=1; else if(!strcmp(argv[i],"--play")) play=1;
    else if(!strcmp(argv[i],"--import")&&i+1<argc){ char e[400]; int ok=import_run(argv[++i],data_dir,e,400); fprintf(stderr,"%s\n",ok?"Imported.":e); return !ok; } }
  const char*mode=getenv("RECOMPLAUNCHER_MODE"); // --play: straight into the game, with the saved settings
  if((asp>=0||play)&&import_ready(data_dir)){ load_cfg(); if(asp>=0){ cfg.aspect=asp; cfg.fullscreen=fs; } else if(fs||(mode&&!strcmp(mode,"bigpicture"))) cfg.fullscreen=1; } else if(!launcher_run()) return 0;
  video_open(); audio_open(); atexit(audio_close); rt_start(); } return 0; }
