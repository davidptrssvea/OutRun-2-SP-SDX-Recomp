"""Simulate MOZA and Logitech direct drive USB devices on Windows using the launcher's MinGW/SDL2 toolchain."""
from pathlib import Path
import os, shutil, subprocess, tempfile

source = r"""
/* Build as a stand-alone test with the launcher's SDL2 and Windows libraries.
   Use only SDL virtual joysticks. Never initialise the haptic subsystem. */
#include "games/or2/src/launcher.c"
#include <assert.h>

/* The same virtual wheel must survive preview, cancel and apply in game.
   Keep the input test isolated from the real game and from haptic output. */
typedef struct {int dead,stick,sensitivity,ramp;} ORSettings;
enum {INPUT_CAL,INPUT_TEST,ARCADE};
static int page,row,saveError;
static ORSettings current,draft;
static SDL_GameController *labDevice;
static SDL_GameController *labPad(void){return labDevice;}
static int commit_settings(void){current=draft;return 1;}
/* INPUT_LAB_CONTROLS */
static void calibrationTest(SDL_GameController *pad){
 labDevice=pad;labEnter(1);assert(labWheel&&labSlot==0);
 int old=wt.range,delta=old==100?-1:1;
 labControl(0,0,delta);assert(labProfile.range!=old&&wt.range==old);
 labControl(1,0,0);assert(page==ARCADE&&row==8&&wt.range==old);
 labEnter(1);labControl(0,0,delta);
 row=4;labControl(0,1,0);
 WTProfile saved;
 assert(page==ARCADE&&!saveError&&wtLoad(wtGuid,&saved)&&saved.range==old+delta*5);
 assert(wt.range==saved.range&&saved.gain==5&&saved.keys[0]==21);
 assert(!strcmp(saved.pedals,wt.pedals)&&!strcmp(saved.shifter,wt.shifter));
 labEnter(1);labControl(0,0,-delta);row=4;labControl(0,1,0);
 assert(!saveError&&wt.range==old);
 labDevice=NULL;
 puts("PASS operator calibration preview / cancel / save / preserved wheel bindings");
}
static int attachVID(int vid,int pid,const char *name,int wheel){
 SDL_VirtualJoystickDesc v={0};
 v.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
 v.type=wheel?SDL_JOYSTICK_TYPE_WHEEL:SDL_JOYSTICK_TYPE_UNKNOWN;
 v.vendor_id=vid;v.product_id=pid;v.name=name;
 v.naxes=wheel?8:3;v.nbuttons=wheel?40:0;v.nhats=wheel?1:0;
 int i=SDL_JoystickAttachVirtualEx(&v);
 assert(i>=0&&SDL_JoystickIsVirtual(i));
 return i;
}
static int attach(int pid,const char *name,int wheel){return attachVID(0x346e,pid,name,wheel);}
static void setAxis(SDL_Joystick *js,int i,int value){
 assert(!SDL_JoystickSetVirtualAxis(js,i,(Sint16)value));
 SDL_JoystickUpdate();
}
static void capture(WTDraft *d,SDL_Joystick *w,SDL_Joystick *p,int step){
 for(int i=0;i<d->n;i++)d->raw[i]=SDL_JoystickGetAxis(w,i);
 d->pn=p?SDL_JoystickNumAxes(p):0;
 for(int i=0;i<d->pn;i++)d->pr[i]=SDL_JoystickGetAxis(p,i);
 assert(d->stage==step);wtCapture(d);
 assert(d->stage==step+1);
}
static void calibrate(WTDraft *d,SDL_Joystick *w,SDL_Joystick *p){
 SDL_Joystick *unit=p?p:w;
 int gas=p?0:4,brake=p?2:6;
 setAxis(w,0,0);setAxis(unit,gas,32767);setAxis(unit,brake,-32768);
 capture(d,w,p,0);
 setAxis(w,0,-30000);capture(d,w,p,1);
 setAxis(w,0,30000);capture(d,w,p,2);
 setAxis(w,0,0);setAxis(unit,gas,-32768);capture(d,w,p,3);
 if(p){wtCapture(d);assert(d->stage==4);} /* still applying throttle */
 setAxis(unit,gas,32767);setAxis(unit,brake,12000);capture(d,w,p,4);
 assert(d->p.gas==gas&&d->p.brake==brake&&d->p.steer==0);
 assert(wtPedal(&d->p,0,32767)==0&&wtPedal(&d->p,1,12000)==32767);
 assert(wtPedal(&d->p,1,-12000)>12000&&wtPedal(&d->p,1,-12000)<16000);
 assert(wtSteer(&d->p,-30000)==-32767&&wtSteer(&d->p,30000)==32767);
}
static void simulate(int baseID,int pedalID){
 int pi=attach(pedalID,"MOZA CRP2 Pedals",0),wi=attach(baseID,"MOZA R12",1);
 SDL_Joystick *w=SDL_JoystickOpen(wi),*p=SDL_JoystickOpen(pi);assert(w&&p);
 char guid[33],usb[33];wtDeviceGuid(wi,guid);wtDeviceGuid(pi,usb);
 assert(wtCRP(pi)==2&&!wtModel(pi)&&wtPeripheral(pi)&&wtModel(wi)==WT_R12);
 assert(!wtPeripheral(wi)&&wtAutoCRP()==pi);
 assert(wtNext(pi-1,0,"","")==wi);
 WTDraft slots[WT_SLOTS],d;
 wtProfiles(slots,&d,guid,8,wi);
 assert(!d.stage&&!d.p.gain&&!d.noForce&&!strcmp(d.p.pedals,usb));
 d.crp=2;calibrate(&d,w,p);
 d.p.keys[4]=33;
 wtCycleOutput(&d);assert(d.p.gain==5);
 assert(wtCanForce(wi)&&!wtCanForce(pi));
 assert(wtSaveAt(guid,&d.p,0)&&wtInstall(guid,&d.p));
 SDL_GameController *pad=SDL_GameControllerOpen(wi);
 assert(wt.gain==5);assert(pad&&wtPad(pad)&&!wtIndex(pi)&&wtIndex(wi));
 assert(wtTrigger(pad,1)==0); /* brake held on first connection */
 setAxis(p,2,-32768);assert(!wtTrigger(pad,1)&&!wtTrigger(pad,0));
 setAxis(p,2,12000);setAxis(p,0,-32768);
 assert(wtTrigger(pad,1)==32767&&wtTrigger(pad,0)==32767);
 SDL_JoystickClose(p);
 assert(SDL_JoystickDetachVirtual(pi)==0);
 SDL_JoystickUpdate();assert(!wtTrigger(pad,0)&&!wtTrigger(pad,1));
 wi=wtFindGuid(guid);assert(wi>=0);
 pi=attach(pedalID,"MOZA CRP2 Pedals",0);
 p=SDL_JoystickOpen(pi);assert(p);
 setAxis(p,0,-32768);setAxis(p,2,12000);SDL_Delay(800);
 assert(!wtTrigger(pad,0)&&!wtTrigger(pad,1));
 setAxis(p,0,32767);setAxis(p,2,-32768);
 assert(!wtTrigger(pad,0)&&!wtTrigger(pad,1));
 setAxis(p,0,-32768);assert(wtTrigger(pad,0)==32767);
 wtClosePedals();
 wtProfiles(slots,&d,guid,8,wi);
 assert(d.stage==5&&d.p.keys[4]==33&&!strcmp(d.p.pedals,usb));
 wtChooseDevice(d.p.pedals,1,guid,"");assert(!*d.p.pedals);
 d.stage=0;d.crp=0;calibrate(&d,w,NULL);
 assert(wtSaveAt(guid,&d.p,1)&&wtInstall(guid,&d.p));
 wtProfiles(slots,&d,guid,8,wi);assert(d.slot==1&&!*d.p.pedals&&d.stage==5);
 setAxis(w,6,-32768);assert(!wtTrigger(pad,1)&&!wtTrigger(pad,0));
 setAxis(w,6,12000);setAxis(w,4,-32768);
 assert(wtTrigger(pad,1)==32767&&wtTrigger(pad,0)==32767);
 wtSwitch(slots,&d,0);assert(!strcmp(d.p.pedals,usb));
 int extra=attach(0x11,"MOZA CRP2 Pedals",0);
 assert(wtAutoCRP()<0);
 assert(!SDL_JoystickDetachVirtual(extra));
 wtReport(wi,w);
 SDL_GameControllerClose(pad);SDL_JoystickClose(p);SDL_JoystickClose(w);
 assert(!SDL_JoystickDetachVirtual(pi));assert(!SDL_JoystickDetachVirtual(wi));
 wtActive=0;
 printf("PASS R12 346e:%04x and CRP2 346e:%04x, USB / base / save / hotplug\n",baseID,pedalID);
}
static void simulateRS50(int pid,const char *name){
 int pi=attach(0x11,"MOZA CRP2 Pedals",0);
 int si=attachVID(0x044f,0xb660,"Thrustmaster TH8A Shifter",0);
 int wi=attachVID(0x046d,pid,name,1);
 SDL_Joystick *w=SDL_JoystickOpen(wi),*p=SDL_JoystickOpen(pi);assert(w&&p);
 char guid[33],usb[33],lever[33];wtDeviceGuid(wi,guid);wtDeviceGuid(pi,usb);wtDeviceGuid(si,lever);
 assert(wtModel(wi)==WT_RS50&&wtCanForce(wi)&&!wtCanForce(pi)&&!wtCanForce(si));
 WTDraft slots[WT_SLOTS],d;
 wtProfiles(slots,&d,guid,8,wi);
 assert(!d.noForce&&!d.p.gain&&d.model==WT_RS50&&!*d.p.pedals);
 strcpy(d.p.pedals,usb);strcpy(d.p.shifter,lever);d.crp=2;
 calibrate(&d,w,p);
 assert(d.p.keys[0]==9&&d.p.keys[7]==7);
 d.p.keys[0]=21;
 const int gains[]={5,10,20,0,5};
 for(int i=0;i<5;i++){wtCycleOutput(&d);assert(d.p.gain==gains[i]);}
 assert(wtSaveAt(guid,&d.p,0)&&wtInstall(guid,&d.p)&&wt.gain==5);
 wtProfiles(slots,&d,guid,8,wi);
 assert(d.stage==5&&d.p.gain==5&&!strcmp(usb,d.p.pedals)&&!strcmp(lever,d.p.shifter));
 assert(!wtIndex(pi)&&!wtIndex(si)&&wtIndex(wi));
 SDL_GameController *pad=SDL_GameControllerOpen(wi);assert(pad&&wtPad(pad));
 calibrationTest(pad);
 assert(d.p.keys[0]==21);
 assert(!SDL_JoystickSetVirtualButton(w,21,1));SDL_GameControllerUpdate();
 assert(SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
 setAxis(p,2,-32768);assert(!wtTrigger(pad,0)&&!wtTrigger(pad,1));
 setAxis(p,0,-32768);assert(wtTrigger(pad,0)==32767);
 setAxis(w,0,-30000);assert(wtSteering(pad)==-32767);
 wtClosePedals();SDL_GameControllerClose(pad);
 int extra=attachVID(0x046d,pid,name,1);
 assert(!wtCanForce(wi)&&!wtCanForce(extra));
 assert(wtInstall(guid,&d.p)&&!wt.gain);
 assert(!SDL_JoystickDetachVirtual(extra));
 assert(wtCanForce(wi)&&wtInstall(guid,&d.p)&&wt.gain==5);
 SDL_JoystickClose(p);SDL_JoystickClose(w);
 assert(!SDL_JoystickDetachVirtual(wi));assert(!SDL_JoystickDetachVirtual(si));assert(!SDL_JoystickDetachVirtual(pi));
 wtActive=0;
 printf("PASS RS50 046d:%04x + USB CRP2 + TH8A, F cycle, buttons, steer, pedals, save, duplicate block\n",pid);
}
static void preset09(int vid,int pid,const char *name,int start){
 int ix=attachVID(vid,pid,name,1);
 SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js);
 char guid[33];wtDeviceGuid(ix,guid);
 WTDraft slots[WT_SLOTS],d;wtProfiles(slots,&d,guid,8,ix);
 assert(d.p.keys[0]==start&&!d.p.gain);
 calibrate(&d,js,NULL);d.p.keys[0]=17;
 assert(wtSaveAt(guid,&d.p,0)&&wtInstall(guid,&d.p));
 wtProfiles(slots,&d,guid,8,ix);
 assert(d.p.keys[0]==17&&!d.p.gain);
 assert(wtSeedButtons(&d.p,ix)&&d.p.keys[0]==start&&!d.p.gain);
 SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(ix));wtActive=0;
 printf("PASS button preset / remap / reload / restore %s\n",name);
}
static int t300Device(int pid,int axes,int buttons,int hats){
 SDL_VirtualJoystickDesc v={0};
 v.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
 v.type=pid==0xb660?SDL_JOYSTICK_TYPE_UNKNOWN:SDL_JOYSTICK_TYPE_WHEEL;
 v.vendor_id=0x044f;v.product_id=pid;v.naxes=axes;v.nbuttons=buttons;v.nhats=hats;
 v.name=pid==0xb660?"TH8A USB":"T300RS PC preset";
 int i=SDL_JoystickAttachVirtualEx(&v);assert(i>=0&&SDL_JoystickIsVirtual(i));return i;
}
static void key09(int key){
 SDL_Event e;SDL_zero(e);e.type=SDL_KEYDOWN;e.key.state=SDL_PRESSED;e.key.keysym.sym=key;assert(SDL_PushEvent(&e)==1);
}
static void t300Tests(void){
 WTDraft slots[WT_SLOTS],d;char g[33],path[MAX_PATH];
 for(int i=0;i<4;i++){
  int ix=t300Device(i==0?0xb66f:0xb66e,i==1?5:4,i==2?12:13,i==3?0:1);
  SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js);wtDeviceGuid(ix,g);
  wtProfiles(slots,&d,g,SDL_JoystickNumAxes(js),ix);assert(!d.stage&&!d.p.gain);
  SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(ix));
 }
 int ix=t300Device(0xb66e,4,13,1);
 SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js);wtDeviceGuid(ix,g);assert(wtPath(path,g));
 wtProfiles(slots,&d,g,4,ix);assert(d.stage==5&&!d.p.gain&&!d.saved&&!d.slot);
 assert(!*d.p.pedals&&!*d.p.shifter&&d.p.range==100&&!d.p.steerDead&&d.p.pedalDead==4&&d.p.spring==85&&d.p.damper==80);
 int dup=t300Device(0xb66e,4,13,1);wtProfiles(slots,&d,g,4,ix);assert(!d.stage&&!d.p.gain);
 assert(!SDL_JoystickDetachVirtual(dup));
 int si=t300Device(0xb660,0,8,0);
 SDL_Joystick *lever=wtOpenLever();assert(lever&&wtShifter(si));
 wtProfiles(slots,&d,g,4,ix);assert(d.stage==5&&!d.p.gain&&wtPedalsOK(&d));
 for(int i=0;i<6;i++){
  assert(!SDL_JoystickSetVirtualButton(lever,i,1));SDL_JoystickUpdate();
  assert(wtGateRead(lever,&d.p)==i+1);
  assert(!SDL_JoystickSetVirtualButton(lever,i,0));SDL_JoystickUpdate();
  assert(!wtGateRead(lever,&d.p));
 }
 HDC dc=CreateCompatibleDC(NULL);assert(dc);
 HBITMAP bmp=CreateBitmap(1280,720,1,32,NULL);assert(bmp);
 HGDIOBJ old=SelectObject(dc,bmp);
 SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,1280,720,32,SDL_PIXELFORMAT_ARGB8888);assert(surface);
 SDL_Renderer *renderer=SDL_CreateSoftwareRenderer(surface);assert(renderer);
 SDL_Texture *tex=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,3840,2160);
 void *pixels=calloc(3840*2160,4);assert(tex&&pixels);
 /* Exercise the launcher event handler on an offscreen surface. */
 assert(wtFind()==ix);SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
 key09(SDLK_ESCAPE);assert(!wtSetup(dc,renderer,tex,pixels));
 assert(GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES);
 SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);key09(SDLK_r);key09(SDLK_RETURN);key09(SDLK_ESCAPE);
 assert(!wtSetup(dc,renderer,tex,pixels)&&GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES);
 SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);key09(SDLK_f);key09(SDLK_RETURN);key09(SDLK_ESCAPE);
 assert(wtSetup(dc,renderer,tex,pixels)==1&&wtActive&&wt.gain==5);
 WTProfile p;assert(wtLoad(g,&p)&&p.gain==5&&p.gate[5]==6);
 SDL_GameController *pad=SDL_GameControllerOpen(ix);assert(pad&&wtPad(pad));
 const int keys[]={7,2,4,3,1,0,6,-1,-1};
 const int mapped[]={SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,
  SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_BACK};
 for(int i=0;i<9;i++){
  assert(p.keys[i]==keys[i]);
  if(keys[i]<0)continue;
  assert(!SDL_JoystickSetVirtualButton(js,keys[i],1));SDL_GameControllerUpdate();
  assert(SDL_GameControllerGetButton(pad,mapped[i]));
  assert(!SDL_JoystickSetVirtualButton(js,keys[i],0));SDL_GameControllerUpdate();
 }
 setAxis(js,0,-32768);assert(wtSteering(pad)==-32767);
 setAxis(js,0,32767);assert(wtSteering(pad)==32767);
 setAxis(js,0,0);setAxis(js,1,32767);setAxis(js,2,32767);
 assert(!wtSteering(pad)&&!wtTrigger(pad,0)&&!wtTrigger(pad,1));
 setAxis(js,2,-32768);assert(wtTrigger(pad,0)==32767&&!wtTrigger(pad,1));
 setAxis(js,2,32767);setAxis(js,1,-32768);assert(!wtTrigger(pad,0)&&wtTrigger(pad,1)==32767);
 SDL_GameControllerClose(pad);
 p.keys[0]=10;p.steerDead=3;p.gain=0;assert(wtSaveAt(g,&p,0));
 wtProfiles(slots,&d,g,4,ix);assert(d.stage==5&&d.saved&&d.p.keys[0]==10&&d.p.steerDead==3&&!d.p.gain);
 FILE *f=fopen(path,"w");assert(f);fputs("incomplete",f);fclose(f);
 wtProfiles(slots,&d,g,4,ix);assert(!d.stage&&!d.p.gain);
 free(pixels);SDL_DestroyTexture(tex);SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
 SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
 SDL_JoystickClose(lever);SDL_JoystickClose(js);
 assert(!SDL_JoystickDetachVirtual(si));assert(!SDL_JoystickDetachVirtual(ix));wtActive=0;
 puts("PASS T300RS preview, cancel, recalibrate, F + Enter, 7 buttons, steering, pedals, TH8A 1-6, reload, mismatches and invalid bank");
}
int main(void){
 SDL_SetMainReady();SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
 assert(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER));
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtCRP(i)||wtModel(i)==WT_R12||wtModel(i)==WT_RS50){
  fprintf(stderr,"Disconnect physical MOZA R12, CRP pedals and RS50 for this virtual test.\n");
  SDL_Quit();return 2;
 }
 wcscpy(localRoot.path,L".");
 if(!SDL_NumJoysticks())t300Tests();
 else puts("SKIP T300RS full launcher test with physical devices present");
 assert(wtCRPKind(0x346e,1,"MOZA CRP")==1);
 assert(wtCRPKind(0x346e,0x11,NULL)==2);
 assert(!wtCRPKind(0x046d,1,"CRP2"));
 preset09(0x044f,0xb66e,"Thrustmaster T300RS",7);
 preset09(0x046d,0xc266,"Logitech G923",9);
 preset09(0x046d,0xc24f,"Logitech G29",9);
 preset09(0x046d,0xc262,"Logitech G920",9);
 simulate(6,1);simulate(0x16,0x11);simulate(0x1c,0x11);
 simulateRS50(0xc276,"Logitech G HUB RS50");
 simulateRS50(0xc272,"Logitech RS50 Base for PlayStation/PC");
 int blocked=attachVID(0x046d,0xc275,"Logitech RS50",1);
 char guid[33];wtDeviceGuid(blocked,guid);
 WTDraft slots[WT_SLOTS],d;wtProfiles(slots,&d,guid,8,blocked);
 assert(d.noForce);wtCycleOutput(&d);assert(!d.p.gain&&d.notice);
 assert(!SDL_JoystickDetachVirtual(blocked));
 SDL_Quit();return 0;
}
"""

if __name__ == '__main__':
    src = Path(__file__).resolve().parent
    lab = (src / 'lindberghrecomp/src/runtime/or2_input_lab.h').read_text(encoding='utf-8')
    controls = lab[lab.index('static ORSettings labSetup'):lab.index('static SDL_GameController *labPad(')]
    controls += lab[lab.index('static void labEnter('):lab.index('static void labDraw(')]
    source = source.replace('/* INPUT_LAB_CONTROLS */', controls)
    compiler = os.environ.get('SDX_GCC') or shutil.which('gcc.exe')
    if not compiler:
        raise SystemExit('Set SDX_GCC to the MinGW-w64 compiler path.')
    gcc = Path(compiler).resolve()
    env = dict(os.environ, PATH=str(gcc.parent) + os.pathsep + os.environ['PATH'])
    with tempfile.TemporaryDirectory(prefix='sdx-moza-') as tmp:
        work = Path(tmp)
        test, exe = work / 'virtual.c', work / 'virtual.exe'
        test.write_text(source, encoding='utf-8')
        subprocess.run([gcc, '-O2', '-Werror=implicit-function-declaration',
                        '-I', gcc.parent.parent / 'include/SDL2', '-I', src,
                        test, '-o', exe, '-static-libgcc', '-lSDL2', '-lgdi32',
                        '-lshell32', '-lole32', '-lwindowscodecs', '-luuid', '-lmsimg32'],
                       check=True, cwd=work, env=env, timeout=60)
        # Only the test process should see virtual devices exclusively.
        env.update(SDL_VIDEODRIVER="dummy", SDL_JOYSTICK_HIDAPI="0", SDL_JOYSTICK_RAWINPUT="0",
                   SDL_JOYSTICK_WGI="0", SDL_XINPUT_ENABLED="0", SDL_DIRECTINPUT_ENABLED="0")
        subprocess.run([exe], check=True, cwd=work, env=env, timeout=15)
