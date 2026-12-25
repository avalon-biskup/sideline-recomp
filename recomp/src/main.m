// Entry point: launcher window, then the recompiled game.
#import <Cocoa/Cocoa.h>
#include "rt.h"
#include <sys/stat.h>
Config cfg={2,0,0,90,100,0};
char data_dir[1024],save_dir[1024],mp3_dir[1024]; extern int trace; void rt_start(void);
@interface LauncherDelegate:NSObject<NSWindowDelegate> @property(strong)NSWindow*win; @property int result; @end
@implementation LauncherDelegate
-(void)play:(id)s{ self.result=1; [NSApp stopModal]; }
-(void)quit:(id)s{ self.result=0; [NSApp stopModal]; }
-(BOOL)windowShouldClose:(id)s{ self.result=0; [NSApp stopModal]; return YES; }
@end
static void load_cfg(void){ NSUserDefaults*u=NSUserDefaults.standardUserDefaults; [u registerDefaults:@{@"aspect":@2,@"fullscreen":@0,@"smooth":@0,@"music":@90,@"sfx":@100}]; cfg.aspect=(int)[u integerForKey:@"aspect"]; cfg.fullscreen=[u boolForKey:@"fullscreen"]; cfg.smooth=[u boolForKey:@"smooth"]; cfg.music_vol=(int)[u integerForKey:@"music"]; cfg.sfx_vol=(int)[u integerForKey:@"sfx"]; if(cfg.aspect<0||cfg.aspect>2)cfg.aspect=2; }
static void save_cfg(void){ NSUserDefaults*u=NSUserDefaults.standardUserDefaults; [u setInteger:cfg.aspect forKey:@"aspect"]; [u setBool:cfg.fullscreen forKey:@"fullscreen"]; [u setBool:cfg.smooth forKey:@"smooth"]; [u setInteger:cfg.music_vol forKey:@"music"]; [u setInteger:cfg.sfx_vol forKey:@"sfx"]; [u synchronize]; }
static NSTextField*label(NSString*s,NSRect r,CGFloat sz,BOOL bold){ NSTextField*t=[NSTextField labelWithString:s]; t.frame=r; t.font=bold?[NSFont boldSystemFontOfSize:sz]:[NSFont systemFontOfSize:sz]; return t; }
int launcher_run(void){
  load_cfg(); [NSApplication sharedApplication]; [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
  NSMenu*mb=[NSMenu new]; NSMenuItem*mi=[NSMenuItem new]; [mb addItem:mi]; NSMenu*am=[NSMenu new]; [am addItemWithTitle:@"Quit SideLine" action:@selector(terminate:) keyEquivalent:@"q"]; mi.submenu=am; NSApp.mainMenu=mb;
  LauncherDelegate*d=[LauncherDelegate new];
  NSWindow*w=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,520,490) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO]; w.title=@"SideLine"; w.delegate=d; w.releasedWhenClosed=NO; [w center]; NSView*v=w.contentView;
  NSString*ap=[NSString stringWithFormat:@"%s/banner.png",data_dir]; NSImage*im=[[NSImage alloc]initWithContentsOfFile:ap]; CGFloat y=490;
  if(im){ NSImageView*iv=[[NSImageView alloc]initWithFrame:NSMakeRect(0,y-170,520,170)]; iv.image=im; iv.imageScaling=NSImageScaleProportionallyUpOrDown; iv.wantsLayer=YES; iv.layer.backgroundColor=NSColor.blackColor.CGColor; [v addSubview:iv]; y-=170; } else { NSTextField*t=label(@"SIDELINE",NSMakeRect(24,y-60,470,40),30,YES); [v addSubview:t]; y-=70; }
  y-=40; [v addSubview:label(@"Aspect ratio",NSMakeRect(24,y,120,20),13,YES)];
  NSSegmentedControl*sg=[NSSegmentedControl segmentedControlWithLabels:@[@"4:3  Original",@"16:10  Wide",@"16:9  Wide"] trackingMode:NSSegmentSwitchTrackingSelectOne target:nil action:nil]; sg.frame=NSMakeRect(150,y-4,346,26); sg.selectedSegment=cfg.aspect; [v addSubview:sg];
  y-=40; [v addSubview:label(@"Display",NSMakeRect(24,y,120,20),13,YES)];
  NSButton*fs=[NSButton checkboxWithTitle:@"Full screen" target:nil action:nil]; fs.frame=NSMakeRect(150,y,120,20); fs.state=cfg.fullscreen; [v addSubview:fs];
  NSButton*sm=[NSButton checkboxWithTitle:@"Smooth scaling" target:nil action:nil]; sm.frame=NSMakeRect(290,y,160,20); sm.state=cfg.smooth; [v addSubview:sm];
  y-=40; [v addSubview:label(@"Music volume",NSMakeRect(24,y,120,20),13,YES)]; NSSlider*mv=[NSSlider sliderWithValue:cfg.music_vol minValue:0 maxValue:100 target:nil action:nil]; mv.frame=NSMakeRect(150,y-2,346,24); [v addSubview:mv];
  y-=36; [v addSubview:label(@"Effects volume",NSMakeRect(24,y,120,20),13,YES)]; NSSlider*sv=[NSSlider sliderWithValue:cfg.sfx_vol minValue:0 maxValue:100 target:nil action:nil]; sv.frame=NSMakeRect(150,y-2,346,24); [v addSubview:sv];
  NSButton*q=[NSButton buttonWithTitle:@"Quit" target:d action:@selector(quit:)]; q.frame=NSMakeRect(290,16,96,32); [v addSubview:q];
  NSButton*p=[NSButton buttonWithTitle:@"Play" target:d action:@selector(play:)]; p.frame=NSMakeRect(392,16,108,32); p.keyEquivalent=@"\r"; [v addSubview:p];
  NSTextField*hint=label(@"Player 1: arrows, Space/Z fire, X change, C bomb.   Player 2: W A S D, left Ctrl / Alt / Shift.\nReturn starts or joins, Esc goes back. Alt+Return toggles full screen. Game controllers work too.",NSMakeRect(24,58,472,44),11,NO); hint.maximumNumberOfLines=3; hint.lineBreakMode=NSLineBreakByWordWrapping; hint.textColor=NSColor.secondaryLabelColor; [v addSubview:hint];
  if(getenv("SL_LSHOT")){ NSBitmapImageRep*r=[v bitmapImageRepForCachingDisplayInRect:v.bounds]; [v cacheDisplayInRect:v.bounds toBitmapImageRep:r]; [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(getenv("SL_LSHOT")) atomically:YES]; }
  if(getenv("SL_AUTOPLAY")) [p performSelector:@selector(performClick:) withObject:nil afterDelay:1 inModes:@[NSModalPanelRunLoopMode]];
  [w makeKeyAndOrderFront:nil]; [NSApp activateIgnoringOtherApps:YES]; [NSApp runModalForWindow:w];
  cfg.aspect=(int)sg.selectedSegment; cfg.fullscreen=fs.state; cfg.smooth=sm.state; cfg.music_vol=mv.intValue; cfg.sfx_vol=sv.intValue; if(d.result) save_cfg(); [w orderOut:nil]; return d.result; }
int main(int argc,char**argv){ @autoreleasepool{
  const char*dd=getenv("SL_DATA"); NSString*res=NSBundle.mainBundle.resourcePath; snprintf(data_dir,1024,"%s",dd?dd:[res stringByAppendingPathComponent:@"data"].fileSystemRepresentation); snprintf(mp3_dir,1024,"%s/music",data_dir);
  const char*sd=getenv("SL_SAVE"); NSString*sp=sd?@(sd):[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/SideLine"]; [NSFileManager.defaultManager createDirectoryAtPath:sp withIntermediateDirectories:YES attributes:nil error:nil]; snprintf(save_dir,1024,"%s",sp.fileSystemRepresentation);
  if(getenv("SL_TRACE")) trace=atoi(getenv("SL_TRACE")); int asp=-1; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"--aspect")&&i+1<argc){ const char*a=argv[++i]; asp=!strcmp(a,"16:9")?2:!strcmp(a,"16:10")?1:0; } else if(!strcmp(argv[i],"--fullscreen")) cfg.fullscreen=1; }
  if(asp>=0) { int f=cfg.fullscreen; load_cfg(); cfg.aspect=asp; cfg.fullscreen=f; } else if(!launcher_run()) return 0;
  video_open(); audio_open(); atexit(audio_close); rt_start(); } return 0; }
