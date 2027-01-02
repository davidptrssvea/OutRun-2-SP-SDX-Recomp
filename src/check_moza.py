"""Simulate MOZA and Logitech direct drive USB devices on Windows using the launcher's MinGW/SDL2 toolchain."""
from pathlib import Path
import os, shutil, subprocess, tempfile

source = r"""
/* Build as a stand-alone test with the launcher's SDL2 and Windows libraries.
   Use only SDL virtual joysticks. Never initialise the haptic subsystem. */
static const char *testPaths[64];
#define SDL_MAIN_HANDLED
#include <SDL.h>
#define SDL_JoystickPathForIndex(i) ((unsigned)(i)<64?testPaths[i]:0)
#include "games/or2/src/launcher.c"
#include <assert.h>

/* The same virtual wheel must survive preview, cancel and apply in game.
   Keep the input test isolated from the real game and from haptic output. */
typedef struct {int dead,stick,sensitivity,ramp,pad[10];} ORSettings;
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
 if(vid==0x10f5&&pid==0x7130){v.naxes=7;v.nbuttons=124;v.nhats=2;}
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
static void fanatecPair(void){
 const char *name="Fanatec CSL DD";
 int a=attachVID(0xeb7,0x20,name,1),b=attachVID(0xeb7,0x20,name,1);
 assert(a==0&&b==1&&!wtCanForce(a)&&!wtCanForce(b));
 testPaths[a]="\\\\?\\HID#VID_0EB7&PID_0020&Col02#6&12345678&1&0001#{1234}";
 testPaths[b]="\\\\?\\HID#VID_0EB7&PID_0020&Col01#6&12345678&1&0000#{1234}";
 assert(wtSibling(a,b)&&wtSibling(b,a)&&wtCanForce(b)&&wtCanForce(a));
 assert(wtTwinMoved(0,0,-5000,0)&&!wtTwinMoved(5000,0,5000,0));
 SDL_Joystick *js=SDL_JoystickOpen(b);assert(js&&wtOpened(js)==b);
 char id[33];wtDeviceGuid(b,id);assert(wtMatch(a,id));
 WTDraft slots[WT_SLOTS],d;wtProfiles(slots,&d,id,8,b);
 calibrate(&d,js,NULL);wtCycleOutput(&d);assert(d.p.gain==5);
 assert(wtInstall(id,&d.p)&&!wt.gain&&!wtChosenEntry(b));
 assert(wtSaveEntry(id,b)&&wtLoadEntry(id)==1&&wtPrefer(a)==b);
 assert(wtInstall(id,&d.p)&&wt.gain==5&&wtIndex(b)&&!wtIndex(a));
 assert(wtChosenEntry(b)&&!wtChosenEntry(a));
 testPaths[a]="\\\\?\\HID#VID_0EB7&PID_0020&Col02#6&87654321&1&0001#{1234}";
 assert(!wtCanForce(b)&&!wtCanForce(a));
 SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(b));assert(!wtChosenEntry(a));
 assert(wtInstall(id,&d.p)&&!wt.gain);
 char path[MAX_PATH];assert(wtEntryPath(path,id)&&!remove(path));
 assert(!SDL_JoystickDetachVirtual(a));testPaths[a]=testPaths[b]=NULL;wtActive=wtEntry=0;
 puts("PASS WT15 virtual Fanatec pair, saved path, missing wheel, duplicate bases");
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
 assert(wtFind()==wi); /* ignore CRP2 even if enumerated first */
 assert(wtSaveAt(guid,&d.p,0)&&wtInstall(guid,&d.p));
 assert(SetEnvironmentVariableA("OR2_WHEEL_GUID",guid));
 wtFromLauncher();assert(wtProfileSlot==0&&wtWriteRace(WT_R12,70));
 char pref[MAX_PATH];assert(wtRacePath(pref,WT_R12));
 wtActive=0;wtProfileSlot=-1;wtFromLauncher();
 assert(wtActive&&wtProfileSlot==0&&wtReadRace(WT_R12)==70&&wt.gain==5);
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
 wtFromLauncher();assert(wtProfileSlot==1&&wtReadRace(WT_R12)<0);
 assert(!remove(pref)&&SetEnvironmentVariableA("OR2_WHEEL_GUID",NULL));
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
 const int gains[]={5,0,5,0,5};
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
 v.name=pid==0xb689?"Thrustmaster TS-PC Racer":pid==0xb660?"TH8A USB":"T300RS PC preset";
 int i=SDL_JoystickAttachVirtualEx(&v);assert(i>=0&&SDL_JoystickIsVirtual(i));return i;
}
static void key09(int key){
 SDL_Event e;SDL_zero(e);e.type=SDL_KEYDOWN;e.key.state=SDL_PRESSED;e.key.keysym.sym=key;assert(SDL_PushEvent(&e)==1);
}
static void tspcTests(void){
 WTDraft slots[WT_SLOTS],d;char g[33],path[MAX_PATH];
 int ix=t300Device(0xb689,8,24,1);
 SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js);wtDeviceGuid(ix,g);assert(wtPath(path,g));
 wtProfiles(slots,&d,g,8,ix);
 assert(d.model==WT_TSPC&&!d.stage&&!d.noForce&&!d.p.gain&&!d.p.t300Arc);
 calibrate(&d,js,NULL);d.p.keys[0]=17;
 assert(wtSaveAt(g,&d.p,0));wtProfiles(slots,&d,g,8,ix);
 assert(!d.p.gain&&d.p.keys[0]==17&&d.p.gas==4&&d.p.brake==6);
 wtCycleOutput(&d);assert(d.p.gain==5&&wtSaveAt(g,&d.p,0));
 int dup=t300Device(0xb689,8,24,1);
 wtProfiles(slots,&d,g,8,ix);assert(d.noForce==WT_DUPLICATE&&!d.p.gain);
 assert(!SDL_JoystickDetachVirtual(dup));
 wtProfiles(slots,&d,g,8,ix);assert(!d.noForce&&d.p.gain==5&&d.p.keys[0]==17);
 assert(DeleteFileA(path));SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(ix));
 puts("PASS WT21 TS-PC Racer off by default, calibration, binding, duplicate rejection and restore");
}
static void t300Tests(void){
 tspcTests();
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
 assert(!p.t300Arc);
 d.p=p;d.line=3;d.model=300;
 for(int k=1;k<=5;k++){
  wtAdjust(&d,1);int arc=wtT300Arcs[k];
  assert(d.p.t300Arc==arc&&d.p.range==100);
  int limit=32767*270/arc;
  assert(wtSteer(&d.p,limit)==32767&&wtSteer(&d.p,-32768*270/arc)==-32767);
  assert(!wtSteer(&d.p,0)&&abs(wtSteer(&d.p,limit/2)-16384)<=4);
  assert(wtSaveAt(g,&d.p,1));WTBank bank;assert(wtReadBank(g,&bank)&&bank.selected==1);
  assert(bank.slot[1].t300Arc==arc&&!bank.slot[0].t300Arc&&bank.slot[0].gain==5&&bank.slot[1].gate[5]==6);
 }
 wtAdjust(&d,1);assert(!d.p.t300Arc&&wtSteer(&d.p,8192)<8200);
 d.p.t300Arc=350;assert(!wtSaveAt(g,&d.p,1));
 assert(wtSaveAt(g,&p,0));
 SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
 key09(SDLK_t);key09(SDLK_UP);key09(SDLK_LEFT);key09(SDLK_RETURN);key09(SDLK_RETURN);
 assert(wtSetup(dc,renderer,tex,pixels)==1&&wt.t300Arc==1080&&wt.gain==5);
 assert(wtLoad(g,&p)&&p.t300Arc==1080&&p.gate[5]==6);
 puts("PASS T300 270 arcade mode, W/T controls, five driver ranges, activation, isolation, save and reload");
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
static void boxTest(SDL_GameController *pad,SDL_Joystick *js,WTDraft d,const char *guid){
 SDL_VirtualJoystickDesc v={0};
 v.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;v.type=SDL_JOYSTICK_TYPE_UNKNOWN;
 v.vendor_id=0x16d0;v.product_id=0x0d66;v.name="Simucube Link";v.naxes=8;v.nbuttons=128;v.nhats=1;
 int ix=SDL_JoystickAttachVirtualEx(&v);assert(ix>=0);
 assert(wtModel(ix)==WT_LINK&&!wtCanForce(ix));
 SDL_Joystick *box=SDL_JoystickOpen(ix);assert(box);
 wtNextBox(&d,guid);assert(wtMatch(ix,d.p.box));
 int orig=d.p.keys[1];assert(orig==21);
 d.bindingBox=1;d.button=0;
 for(int k=0;k<WT_KEYS;k++)wtBind(&d,k==8?WT_BUTTONS:k==1?21:127-k);
 assert(d.button==-1&&d.p.keys[1]==orig&&d.p.boxKey[1]==22);
 d.button=1;wtBind(&d,127);assert(d.conflict&&d.p.boxKey[1]==22);
 d.conflict=0;d.button=-1;
 assert(wtSaveAt(guid,&d.p,1));
 WTBank bank;assert(wtReadBank(guid,&bank)&&bank.selected==1&&bank.mask==3&&
     !*bank.slot[0].box&&bank.slot[0].gain==5&&bank.slot[1].boxKey[0]==128);
 assert(wtShare(&d,1,js)&&wtShare(&d,0,js)&&!d.p.gain&&d.p.boxKey[1]==22);
 assert(wtInstall(guid,&bank.slot[1])&&wtPeripheral(ix)&&!wtIndex(ix));
 wtBoxRefresh(pad);assert(wtBox==box&&wtBoxArmed);
 for(int k=0;k<WT_KEYS;k++){
   int key=wt.boxKey[k]-1;
   SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
   if(key>=128)assert(!SDL_JoystickSetVirtualHat(box,0,1));
   else assert(!SDL_JoystickSetVirtualButton(box,key,1));
   SDL_GameControllerUpdate();
   int n=0;SDL_Event e;
   while(SDL_PollEvent(&e)){
     if(wtBoxEvent(&e))continue;
     if(e.type==SDL_CONTROLLERBUTTONDOWN){
       assert(e.cbutton.which==SDL_JoystickInstanceID(js)&&e.cbutton.button==wtBoxButtons[k]);n++;
     }
   }
   assert(n==1&&wtLogicalButton(pad,wtBoxButtons[k]));
   wtBoxRefresh(pad);assert(!wtBoxArmed&&!wtLogicalButton(pad,wtBoxButtons[k]));
   if(key>=128)assert(!SDL_JoystickSetVirtualHat(box,0,0));
   else assert(!SDL_JoystickSetVirtualButton(box,key,0));
   SDL_GameControllerUpdate();while(SDL_PollEvent(&e))wtBoxEvent(&e);
   assert(wtBoxArmed&&!wtLogicalButton(pad,wtBoxButtons[k]));
 }
 assert(!SDL_JoystickSetVirtualButton(js,21,1));SDL_GameControllerUpdate();
 assert(wtLogicalButton(pad,SDL_CONTROLLER_BUTTON_A));
 assert(!SDL_JoystickSetVirtualButton(js,21,0));SDL_GameControllerUpdate();
 int dup=SDL_JoystickAttachVirtualEx(&v);assert(dup>=0);
 wtBoxRefresh(pad);assert(!wtBox);
 assert(!SDL_JoystickDetachVirtual(dup));wtBoxRefresh(pad);assert(wtBox);
 assert(!SDL_JoystickDetachVirtual(ix));assert(!wtLogicalButton(pad,SDL_CONTROLLER_BUTTON_START));
 wtBoxClose();SDL_JoystickClose(box);
 assert(wtInstall(guid,&bank.slot[0])&&wtSaveAt(guid,&bank.slot[0],0));
 assert(!*wt.box&&wt.gain==5);
 puts("PASS WT13: Link without actuator blocked, 9 auxiliary bindings, 128th button, POV, duplicate, unplug, held keys, shared file, mixed slots");
}
static void r3Grid(void){
 const char *g="030007036e3400000500000000000000";
 const char *bundle="MOZA R3 Racing Wheel and Pedals";
 assert(!wtIdentify(0x346e,5,bundle)); /* original name-only path */
 assert(wtR3Bundle(0x346e,5,"R3 Pedals",g,8,128,1));
 assert(!wtR3Bundle(0x346e,5,"R3 Pedals",NULL,8,128,1));
 assert(!wtR3Bundle(0x346e,5,"CRP2 pedals",g,8,128,1));
 assert(!wtR3Bundle(0x346e,5,"Shifter",g,8,128,1));
 assert(!wtR3Bundle(0x346e,5,bundle,g,7,128,1));
 assert(!wtR3Bundle(0x346e,5,bundle,g,8,127,1));
 assert(!wtR3Bundle(0x346e,5,bundle,g,8,128,0));
 assert(!wtR3Bundle(0x346e,1,bundle,g,8,128,1));
 assert(!wtR3Bundle(0x346e,0x11,bundle,g,8,128,1));
 assert(!wtR3Bundle(1,5,bundle,g,8,128,1));
 SDL_VirtualJoystickDesc v={0};
 v.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;v.type=SDL_JOYSTICK_TYPE_GAMECONTROLLER;
 v.vendor_id=0x346e;v.product_id=5;v.name=bundle;v.naxes=8;v.nbuttons=128;v.nhats=1;
 int ix=SDL_JoystickAttachVirtualEx(&v);assert(ix>=0);
 assert(wtFind()==ix&&wtModel(ix)==WT_R3&&wtCanForce(ix)&&SDL_IsGameController(ix));
 SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js);wtReport(ix,js);
 FILE *log=fopen("Wheel-check.txt","r");assert(log);
 char data[2048]={0};assert(fread(data,1,sizeof data-1,log)>0);fclose(log);
 assert(strstr(data,"resolved model 3\nFFB profile MOZA R3 / ID check eligible"));
 WTDraft slots[WT_SLOTS],d;char guid[33],path[MAX_PATH];wtDeviceGuid(ix,guid);assert(wtPath(path,guid));
 wtProfiles(slots,&d,guid,8,ix);assert(d.model==WT_R3&&!d.noForce&&!d.p.gain);
 calibrate(&d,js,NULL);
 d.p.keys[1]=21;d.p.keys[4]=12;d.p.keys[5]=13;
 assert(wtSaveAt(guid,&d.p,0));wtProfiles(slots,&d,guid,8,ix);
 assert(!d.p.gain&&d.p.keys[1]==21&&d.p.keys[4]==12&&d.p.keys[5]==13);
 wtCycleOutput(&d);assert(d.p.gain==5);
 assert(wtSaveAt(guid,&d.p,0)&&wtLoad(guid,&d.p)&&wtInstall(guid,&d.p)&&wt.gain==5);
 SDL_GameController *pad=SDL_GameControllerOpen(ix);assert(pad&&wtPad(pad));
 for(int i=0;i<4;i++){
  int mask=1<<i;
  SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
  assert(!SDL_JoystickSetVirtualHat(js,0,mask));SDL_GameControllerUpdate();
  SDL_Event e;int raw=0,logical=0;
  while(SDL_PollEvent(&e)){
   if(e.type==SDL_JOYHATMOTION){
    assert(wtMenuPOV(&e)==(i==0?-1:i==2?1:0));raw++;
    e.jhat.which++;assert(!wtMenuPOV(&e));e.jhat.which--;
    e.jhat.hat=1;assert(!wtMenuPOV(&e));e.jhat.hat=0;
    wt.keys[1]=WT_BUTTONS+i;assert(!wtMenuPOV(&e));wt.keys[1]=21;
   }
   if(e.type==SDL_CONTROLLERBUTTONDOWN){
    assert(i==1||i==3);
    assert(e.cbutton.button==(i==1?SDL_CONTROLLER_BUTTON_DPAD_RIGHT:SDL_CONTROLLER_BUTTON_DPAD_LEFT));logical++;
   }
  }
  assert(raw==1&&logical==(i%2));
  assert(wtCabinetPOV(pad,1)==(i==0?-1:i==2?1:0));
  assert(!wtCabinetPOV(pad,0));
  assert(!SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_UP));
  assert(!SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_DOWN));
  assert(!SDL_JoystickSetVirtualHat(js,0,0));SDL_GameControllerUpdate();
 }
 for(int j=0;j<3;j++){
  int key=j==2?21:12+j;
  assert(!SDL_JoystickSetVirtualButton(js,key,1));SDL_GameControllerUpdate();
  assert(SDL_GameControllerGetButton(pad,j==0?SDL_CONTROLLER_BUTTON_DPAD_UP:j==1?SDL_CONTROLLER_BUTTON_DPAD_DOWN:SDL_CONTROLLER_BUTTON_A));
  assert(!SDL_JoystickSetVirtualButton(js,key,0));SDL_GameControllerUpdate();
 }
 boxTest(pad,js,d,guid);
 v.name="MOZA R3";
 int dup=SDL_JoystickAttachVirtualEx(&v);assert(dup>=0&&!wtCanForce(ix)&&!wtCanForce(dup));
 assert(!SDL_JoystickDetachVirtual(dup));
 SDL_GameControllerClose(pad);SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(ix));wtActive=0;
 assert(!remove(path));
 puts("PASS #15 R3 combined 8/128/1, auto detection, save / reload 5%, POV menu, paddles, A, duplicates and accessories");
}
static void checkR3(int count){
 SDL_VirtualJoystickDesc v={0};
 v.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;v.type=SDL_JOYSTICK_TYPE_WHEEL;
 v.vendor_id=0x346e;v.product_id=5;v.name="MOZA R3";v.naxes=8;v.nbuttons=count;v.nhats=4;
 int ix=SDL_JoystickAttachVirtualEx(&v);assert(ix>=0);
 SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js&&SDL_JoystickNumButtons(js)==count);
 char guid[33],path[MAX_PATH];wtDeviceGuid(ix,guid);assert(wtPath(path,guid));
 WTDraft slots[WT_SLOTS],d;wtProfiles(slots,&d,guid,8,ix);
 assert(d.model==3&&!d.noForce&&!d.p.gain);
 calibrate(&d,js,NULL);wtCycleOutput(&d);assert(d.p.gain==5);
 d.button=0;wtBind(&d,count-1);
 assert(wtSaveAt(guid,&d.p,0)&&wtLoad(guid,&d.p)&&wtInstall(guid,&d.p)&&wt.gain==5);
 SDL_GameController *pad=SDL_GameControllerOpen(ix);assert(pad&&wtPad(pad));
 for(int j=0;j<count;j++){
  d.button=0;unsigned held=0;
  SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
  assert(!SDL_JoystickSetVirtualButton(js,j,1));SDL_GameControllerUpdate();
  SDL_Event ev;int got=0;
  while(SDL_PollEvent(&ev))if(ev.type==SDL_JOYBUTTONDOWN&&ev.jbutton.which==SDL_JoystickInstanceID(js)&&ev.jbutton.button==j){got++;wtInputEvent(&d,js,&ev,&held);}
  assert(d.lastInput==j+1&&d.p.keys[0]==j&&d.button==1);
  assert(wtInstall(guid,&d.p));
  assert(got==1&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
  assert(!SDL_JoystickSetVirtualButton(js,j,0));SDL_GameControllerUpdate();
  assert(!SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
 }
 printf("PASS MOZA R3 %d buttons, raw input + SDL mapping, FFB limit save\n",count);
 unsigned held=0;
 d.button=0;
 SDL_Event e={0};e.type=SDL_JOYHATMOTION;e.jhat.which=SDL_JoystickInstanceID(js);
 e.jhat.value=3;wtInputEvent(&d,js,&e,&held);assert(!d.button);
 for(int h=0;h<4;h++)for(int dir=0;dir<4;dir++){
  int mask=1<<dir;
  e.jhat.hat=h;e.jhat.value=mask;
  wtInputEvent(&d,js,&e,&held);assert(d.button==1&&d.p.keys[0]==128+4*h+dir);
  e.jhat.value=1<<((dir+1)%4);wtInputEvent(&d,js,&e,&held);assert(d.button==1);
  e.jhat.value=0;wtInputEvent(&d,js,&e,&held);
  assert(wtSaveAt(guid,&d.p,1));assert(wtLoad(guid,&d.p));assert(wtInstall(guid,&d.p));
  assert(!SDL_JoystickSetVirtualHat(js,h,mask));SDL_GameControllerUpdate();
  assert(SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
  for(int b=SDL_CONTROLLER_BUTTON_DPAD_UP;b<=SDL_CONTROLLER_BUTTON_DPAD_RIGHT;b++)assert(!SDL_GameControllerGetButton(pad,b));
  assert(!SDL_JoystickSetVirtualHat(js,h,0));SDL_GameControllerUpdate();
  assert(!SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
  d.button=0;
 }
 assert(wtShare(&d,1,js));d.p.keys[0]=-1;
 assert(wtShare(&d,0,js)&&d.p.keys[0]==143&&!d.p.gain);
 WTBank bank;assert(wtReadBank(guid,&bank)&&bank.slot[0].keys[0]==count-1&&bank.slot[1].keys[0]==143);
 assert(!wtKeyPresent(js,144));d.p.keys[0]=144;assert(!wtValid(&d.p,8));
 d.p.keys[0]=-1;e.type=SDL_JOYBUTTONDOWN;e.jbutton.which=SDL_JoystickInstanceID(js);
 e.jbutton.button=count;wtInputEvent(&d,js,&e,&held);assert(!d.button&&d.p.keys[0]==-1);
 e.jbutton.which++;e.jbutton.button=30;wtInputEvent(&d,js,&e,&held);assert(!d.button);
 int dup=SDL_JoystickAttachVirtualEx(&v);assert(dup>=0);
 wtProfiles(slots,&d,guid,8,ix);assert(d.noForce==WT_DUPLICATE&&!d.p.gain);wtCycleOutput(&d);assert(!d.p.gain);
 assert(!SDL_JoystickDetachVirtual(dup));
 assert(wtCanForce(ix));
 /* Exercise the B menu, including selection of a single action. */
 SDL_GameControllerClose(pad);
 HDC dc=CreateCompatibleDC(NULL);assert(dc);
 HBITMAP bmp=CreateBitmap(1280,720,1,32,NULL);assert(bmp);
 HGDIOBJ old=SelectObject(dc,bmp);
 SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,1280,720,32,SDL_PIXELFORMAT_ARGB8888);assert(surface);
 SDL_Renderer *renderer=SDL_CreateSoftwareRenderer(surface);assert(renderer);
 SDL_Texture *tex=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,3840,2160);
 void *pixels=calloc(3840*2160,4);assert(tex&&pixels);
 SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
 key09(SDLK_b);key09(SDLK_UP);
 SDL_zero(e);e.type=SDL_JOYBUTTONDOWN;e.jbutton.which=SDL_JoystickInstanceID(js);
 e.jbutton.button=count-1;assert(SDL_PushEvent(&e)==1);
 key09(SDLK_b);key09(SDLK_DOWN);
 SDL_zero(e);e.type=SDL_JOYHATMOTION;e.jhat.which=SDL_JoystickInstanceID(js);
 e.jhat.value=SDL_HAT_UP;assert(SDL_PushEvent(&e)==1);
 key09(SDLK_ESCAPE);key09(SDLK_RETURN);key09(SDLK_ESCAPE);
 assert(wtSetup(dc,renderer,tex,pixels)==1&&wt.gain==5);
 WTProfile saved;assert(wtLoad(guid,&saved)&&saved.keys[0]==143&&saved.keys[1]==128&&saved.keys[8]==count-1);
 pad=SDL_GameControllerOpen(ix);assert(pad&&wtPad(pad));
 assert(!SDL_JoystickSetVirtualButton(js,count-1,1)&&!SDL_JoystickSetVirtualHat(js,0,SDL_HAT_UP));
 SDL_GameControllerUpdate();
 assert(SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_A));
 assert(SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER));
 assert(!SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_UP));
 free(pixels);SDL_DestroyTexture(tex);SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
 SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
 puts("PASS R3 launcher action select / B / Esc / save / POV and high button together");
 puts("PASS R3 POV x 16 / profile slots / share / foreign and duplicate devices");
 SDL_GameControllerClose(pad);SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(ix));wtActive=0;
 assert(!remove(path));
}
/* Compile the production radio selector with a fake track list. */
static SDL_GameController *g_pad[2];
enum { PAD_PREV=8 };
static const ORSettings defaults={.pad={[8]=SDL_CONTROLLER_BUTTON_LEFTSHOULDER,[9]=SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}};
static int split_id,g_pause_requested,or2_request,fileCount,changes;
static int driver_id(void){return 0;}
static int pad_slot(int seat){return seat;}
static int inRace(void){return 1;}
static int radioLive(void){return 0;}
static void tuneTrack(int i){or2_request=i;changes++;}
/* PRODUCTION_RADIO */
static void trackTest(SDL_GameController *pad,SDL_Joystick *js,int lb,int rb){
 g_pad[0]=pad;changes=or2_request=0;track_poll(0,1);
 for(int i=0;i<2;i++){
  int key=i?rb:lb;
  assert(!SDL_JoystickSetVirtualButton(js,key,1));SDL_GameControllerUpdate();
  for(int n=0;n<120;n++)track_poll(0,0);
  assert(or2_request==(i?0:14)&&changes==i+1);
  assert(!SDL_JoystickSetVirtualButton(js,key,0));SDL_GameControllerUpdate();track_poll(0,0);
 }
 assert(!SDL_JoystickSetVirtualButton(js,lb,1)&&!SDL_JoystickSetVirtualButton(js,rb,1));
 SDL_GameControllerUpdate();track_poll(0,0);assert(changes==2);
 assert(!SDL_JoystickSetVirtualButton(js,lb,0)&&!SDL_JoystickSetVirtualButton(js,rb,0));
 SDL_GameControllerUpdate();track_poll(0,0);g_pad[0]=NULL;
}
static void xboxFallback(void){
 int ix=attachVID(0x1234,0x7654,"Virtual SDL wheel",1);
 char guid[33],map[350];wtDeviceGuid(ix,guid);
 snprintf(map,sizeof map,"%s,Virtual SDL wheel,a:b12,b:b11,x:b13,y:b14,start:b15,back:b16,leftshoulder:b22,rightshoulder:b21,leftstick:b20,rightstick:b19,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,",guid);
 assert(SDL_GameControllerAddMapping(map)>=0);
 SDL_Joystick *js=SDL_JoystickOpen(ix);assert(js);
 WTDraft slots[WT_SLOTS],d;wtProfiles(slots,&d,guid,8,ix);
 assert(d.p.keys[0]==15&&d.p.keys[1]==12&&d.p.keys[2]==11&&d.p.keys[3]==14&&
    d.p.keys[6]==16&&d.p.keys[7]==22&&d.p.keys[8]==21&&!d.p.gain);
 calibrate(&d,js,NULL);assert(wtInstall(guid,&d.p)&&!wt.gain);
 SDL_GameController *pad=SDL_GameControllerOpen(ix);assert(pad&&wtPad(pad));
 trackTest(pad,js,22,21);
 assert(SDL_GameControllerGetBindForButton(pad,SDL_CONTROLLER_BUTTON_X).value.button==13);
 assert(SDL_GameControllerGetBindForButton(pad,SDL_CONTROLLER_BUTTON_RIGHTSTICK).value.button==19);
 d.p.keys[7]=13;assert(wtInstall(guid,&d.p));
 assert(SDL_GameControllerGetBindForButton(pad,SDL_CONTROLLER_BUTTON_X).bindType==SDL_CONTROLLER_BINDTYPE_NONE);
 trackTest(pad,js,13,21);
 assert(wtSeedButtons(&d.p,ix)&&d.p.keys[7]==22);
 SDL_GameControllerClose(pad);SDL_JoystickClose(js);assert(!SDL_JoystickDetachVirtual(ix));wtActive=0;
 puts("PASS SDL wheel: native Xbox layout, radio, manual override and reset");
}
int main(void){
 SDL_SetMainReady();SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
 assert(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER));
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtCRP(i)||wtModel(i)==WT_R3||wtModel(i)==WT_R12||wtModel(i)==WT_RS50){
  fprintf(stderr,"Disconnect physical MOZA R3, R12, CRP pedals and RS50 for this virtual test.\n");
  SDL_Quit();return 2;
 }
 {
  int ix=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,16,0);
  assert(ix>=0);
  SDL_GameController *pad=SDL_GameControllerOpen(ix);assert(pad&&!wtPad(pad));
  SDL_Joystick *js=SDL_GameControllerGetJoystick(pad);
  current.pad[6]=OR_RS_UP;current.pad[7]=OR_RS_DOWN;
  for(int d=-1;d<=1;d++){
   assert(!SDL_JoystickSetVirtualAxis(js,SDL_CONTROLLER_AXIS_RIGHTY,30000*d));
   SDL_GameControllerUpdate();
   assert(!!pedal(pad,6)==(d<0)&&!!pedal(pad,7)==(d>0));
  }
  current.pad[6]=SDL_CONTROLLER_BUTTON_B;
  assert(!SDL_JoystickSetVirtualButton(js,SDL_CONTROLLER_BUTTON_B,1));
  SDL_GameControllerUpdate();assert(pedal(pad,6)==32767);
  SDL_GameControllerClose(pad);assert(!SDL_JoystickDetachVirtual(ix));current=defaults;
  puts("PASS virtual pad right stick up, neutral, down and B");
 }
 wcscpy(localRoot.path,L".");
 {
  SDL_VirtualJoystickDesc v={.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION,.type=SDL_JOYSTICK_TYPE_WHEEL,
    .vendor_id=0x3670,.product_id=0x0501,.name="SIMAGIC Alpha EVO Max",.naxes=7,.nbuttons=216};
  int a=SDL_JoystickAttachVirtualEx(&v);assert(a>=0&&wtModel(a)==WT_EVO_MAX&&wtCanForce(a)&&wtFind()==a);
  char guid[33];wtDeviceGuid(a,guid);WTDraft slots[WT_SLOTS],d;
  wtProfiles(slots,&d,guid,7,a);assert(!d.noForce&&!d.p.gain);
  d.p.steer=1;d.p.left=-30000;d.p.right=30000;wtCycleOutput(&d);assert(!d.p.gain);
  d.p.steer=0;wtCycleOutput(&d);assert(d.p.gain==5);
  wtCycleOutput(&d);assert(!d.p.gain);
  int b=SDL_JoystickAttachVirtualEx(&v);assert(b>=0&&wtForceCheck(a)==WT_DUPLICATE);
  assert(!SDL_JoystickDetachVirtual(b)&&!SDL_JoystickDetachVirtual(a));
  for(int n=0;n<5;n++){
   v.vendor_id=n==3?0x16c0:n==4?0xcafe:0x3670;
   v.product_id=n==3?0x05e1:n==4?0xa301:0x501;
   v.name=n==0?"SIMAGIC Pedals":"SIMAGIC Alpha EVO Max";
   v.naxes=n==1?6:7;v.nbuttons=n==2?215:216;
   int t=SDL_JoystickAttachVirtualEx(&v);assert(t>=0&&!wtModel(t)&&!wtCanForce(t));
   assert(!SDL_JoystickDetachVirtual(t));
  }
  puts("PASS EVO Max 7/216, X calibration, opt-in, duplicates, wrong layout and separate peripherals");
 }
 int hint=attachVID(0x1234,0x1111,"Logitech G-923",1);
 int other=attachVID(0x044f,0xb66e,"Thrustmaster T300 RS",1);
 assert(wtModel(hint)==923&&!wtCanForce(hint)&&wtFind()==other);
 int kd=attachVID(0x10f5,0x7130,"VelocityOne Race KD3",1);
 assert(wtModel(kd)==WT_KD3&&wtCanForce(kd));
 char kdGuid[33];wtDeviceGuid(kd,kdGuid);WTDraft kdSlots[WT_SLOTS],kdDraft;
 wtProfiles(kdSlots,&kdDraft,kdGuid,7,kd);
 assert(kdDraft.model==WT_KD3&&!kdDraft.p.gain);
 SDL_Joystick *kdStick=SDL_JoystickOpen(kd);assert(kdStick);
 assert(kdDraft.p.keys[1]==0&&kdDraft.p.keys[4]==5&&kdDraft.p.keys[5]==4&&kdDraft.p.keys[0]==19&&kdDraft.p.keys[6]==17);
 SDL_JoystickSetVirtualHat(kdStick,1,SDL_HAT_UP);
 setAxis(kdStick,0,0);setAxis(kdStick,3,-32768);setAxis(kdStick,4,-32768);capture(&kdDraft,kdStick,NULL,0);
 setAxis(kdStick,0,-30000);capture(&kdDraft,kdStick,NULL,1);
 setAxis(kdStick,0,30000);capture(&kdDraft,kdStick,NULL,2);
 setAxis(kdStick,0,0);setAxis(kdStick,3,32767);capture(&kdDraft,kdStick,NULL,3);
 setAxis(kdStick,3,-32768);setAxis(kdStick,4,32767);capture(&kdDraft,kdStick,NULL,4);
 assert(kdDraft.p.gas==3&&kdDraft.p.brake==4&&kdDraft.p.steer==0);
 for(int j=0;j<2;j++)assert(wtPedal(&kdDraft.p,j,-32768)==0&&wtPedal(&kdDraft.p,j,32767)==32767);
 kdDraft.p.steer=1;wtCycleOutput(&kdDraft);assert(!kdDraft.p.gain);
 kdDraft.p.steer=0;
 wtCycleOutput(&kdDraft);assert(kdDraft.p.gain==5);
 char savedPath[1024];assert(wtPath(savedPath,kdGuid));
 assert(wtSaveAt(kdGuid,&kdDraft.p,0)&&wtFind()==kd);
 WTProfile restoredKD;
 assert(wtLoad(kdGuid,&restoredKD)&&wtInstall(kdGuid,&restoredKD));
 SDL_GameController *kdPad=SDL_GameControllerOpen(kd);assert(kdPad&&wtPad(kdPad));
 /* Reproduce two Menu/View pairs. One press must produce exactly one
    logical button-down event, including while held across updates. */
 const int kdKeys[]={19,17,0,5,4,1,2,3,6,7,19,17};
 const int kdActions[]={SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_A,
   SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,
   SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
   SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_BACK};
 SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
 for(int i=0;i<SDL_arraysize(kdKeys);i++){
  for(int down=1;down>=0;down--){
   assert(!SDL_JoystickSetVirtualButton(kdStick,kdKeys[i],down));
   SDL_GameControllerUpdate();SDL_GameControllerUpdate();
   for(int j=0;j<10;j++)assert(!!SDL_GameControllerGetButton(kdPad,kdActions[j])==(down&&kdActions[j]==kdActions[i]));
   SDL_Event event;int count=0;
   while(SDL_PollEvent(&event))if((event.type==SDL_CONTROLLERBUTTONDOWN||event.type==SDL_CONTROLLERBUTTONUP)&&
      event.cbutton.which==SDL_JoystickInstanceID(kdStick)){
     assert(event.type==(down?SDL_CONTROLLERBUTTONDOWN:SDL_CONTROLLERBUTTONUP)&&event.cbutton.button==kdActions[i]);count++;
   }
   assert(count==1);
  }
 }
 trackTest(kdPad,kdStick,6,7);
 for(int d=0;d<4;d++){
  assert(!SDL_JoystickSetVirtualHat(kdStick,0,1<<d));SDL_GameControllerUpdate();
  assert(wtCabinetPOV(kdPad,1)==(d==0?-1:d==2?1:0)&&!wtCabinetPOV(kdPad,0));
  assert(SDL_GameControllerGetButton(kdPad,SDL_CONTROLLER_BUTTON_DPAD_LEFT)==(d==3));
  assert(SDL_GameControllerGetButton(kdPad,SDL_CONTROLLER_BUTTON_DPAD_RIGHT)==(d==1));
  assert(!SDL_GameControllerGetButton(kdPad,SDL_CONTROLLER_BUTTON_DPAD_UP)&&!SDL_GameControllerGetButton(kdPad,SDL_CONTROLLER_BUTTON_DPAD_DOWN));
 }
 SDL_GameControllerClose(kdPad);
 puts("PASS KD3 ABXY, D-pad menu, LB/RB, track wrap, held buttons and both pressed");
 puts("PASS KD3 Menu/Start, View/Back (coin), A and both paddles: press, hold, release, repeat after profile reload");
 WTProfile customKD=restoredKD;customKD.keys[0]=23;customKD.keys[6]=37;
 assert(wtSaveAt(kdGuid,&customKD,0));
 wtProfiles(kdSlots,&kdDraft,kdGuid,7,kd);
 assert(kdDraft.p.keys[0]==23&&kdDraft.p.keys[6]==37&&kdDraft.p.gain==5);

 assert(!remove(savedPath));
 assert(!SDL_JoystickDetachVirtual(other));assert(!SDL_JoystickDetachVirtual(hint));
 kd=wtFindGuid(kdGuid);assert(kd>=0&&wtFind()==kd);
 puts("PASS WT15 priority: calibrated KD3 over T300 over unverified name");
 int kdDup=attachVID(0x10f5,0x7130,"VelocityOne Race KD3 second",1);
 assert(!wtCanForce(kd)&&!wtCanForce(kdDup));
 assert(!SDL_JoystickDetachVirtual(kdDup));
 SDL_JoystickClose(kdStick);assert(!SDL_JoystickDetachVirtual(kd));
 puts("PASS virtual KD3: 10f5:7130, calibration, Off > 5%, duplicate lock");
 xboxFallback();
 r3Grid();
 if(!SDL_NumJoysticks()){fanatecPair();t300Tests();checkR3(127);checkR3(128);}
 else puts("SKIP R3 and T300RS full launcher test with physical devices present");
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
    host = (src / 'lindberghrecomp/src/runtime/host_sdl.c').read_text(encoding="utf-8")
    config = (src / 'lindberghrecomp/src/runtime/or2_config.h').read_text(encoding="utf-8")
    radio = config[config.index('enum { OR_RS_UP'):config.index('enum { PAD_PREV')]
    radio += config[config.index('static int pedal('):config.index('/* Seed a portable install')]
    radio += host[host.index('static unsigned trackHeld'):host.index('static SDL_Joystick *wtLever;')]
    source = source.replace('/* PRODUCTION_RADIO */',radio)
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
