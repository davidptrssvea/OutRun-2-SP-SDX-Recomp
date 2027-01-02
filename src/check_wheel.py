"""Exercise Wheel Test 21 against mock SDL and DirectInput devices. Requires GCC and SDL2 headers.
Run python src/check_wheel.py with the kit's MinGW bin directory on PATH.
No SDL library, game files, graphics driver or physical controller required.
"""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent
runtime = root / 'lindberghrecomp/src/runtime'
wheel = (runtime / 'or2_wheel.h').read_text(encoding='utf-8')
inputs = (root / 'wheel_input.h').read_text(encoding='utf-8')
config = (runtime / 'or2_config.h').read_text(encoding='utf-8')


def cut(source, begin, end):
    start = source.index(begin)
    return source[start:source.index(end, start)] + '\n'


c = r"""
#define COBJMACROS
#include <windows.h>
#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "or2_board.h"
#include "or2_direct.h"
#define fprintf(stream, ...) ((void)0)  // suppress simulated driver messages

static unsigned now;
static int foreground,cutKey,failRun,failUpdate,failStop,stops,status[4],runs[4],dropOnUpdate;
static SDL_HapticEffect captured[4];
static int writeFlag(SDL_atomic_t *a,int v){int old=a->value;a->value=v;return old;}
static int writeUpdate(int i,const SDL_HapticEffect *e){
 if(failUpdate)return -1;
 if(dropOnUpdate)status[i]=0;
 captured[i]=*e;
 return 0;
}
static int startEffect(int i){
 if(failRun)return -1;
 ++runs[i];status[i]=1;return 0;
}
static int stopEffect(int i){
 ++stops;
 if(failStop)return -1;
 status[i]=0;return 0;
}
#define SDL_LockJoysticks() ((void)0)
#define SDL_UnlockJoysticks() ((void)0)
#define SDL_AtomicGet(x) ((x)->value)
#define SDL_AtomicSet(x,v) writeFlag((x),(v))
static Uint32 mockTime(void){return now;}
#define SDL_GetTicks() mockTime()
#define SDL_HapticUpdateEffect(d,i,e) writeUpdate(i,e)
#define SDL_HapticRunEffect(d,i,k) startEffect(i)
#define SDL_HapticStopEffect(d,i) stopEffect(i)
#define SDL_HapticStopAll(d) (failStop?-1:0)
#define SDL_HapticGetEffectStatus(d,i) status[i]
#define SDL_GetError() "mock"
#define SDL_SemPost(x) ((void)0)
#define GetAsyncKeyState(key) (cutKey?0x8000:0)
static SDL_GameController *g_pad[2];
static int simulatedSteer,connected;
#define wtPad(p) (connected)
#define wtSteering(p) (simulatedSteer)
#define SDL_GameControllerGetAttached(p) (connected)
static int wtForeground(void){return foreground;}
"""
c += cut(inputs, "enum { WT_AXES", "static int wtDeviceModel(")
c += cut(inputs, "static int wtScale(", "static int wtPedal(")
c += cut(config, "enum { OR_TEST", "enum {HOME")
c += cut(config, "enum { ARCADE_MUSIC=", "static void coastPreset")
c += cut(wheel, "enum {W_CONSTANT", "static int wtForeground")
c += cut(wheel, "static int wtPower(", "static void wheelClose")
c += cut(wheel, "static int wheelUseX(", "static int wtBindingAllowed(")
c += r"""
static int openCalls,polls,retryFault,wrongDevice;
static int wtBindingAllowed(int slot){return !wrongDevice;}
static SDL_Haptic *attempt(void){
 openCalls++;
 if(openCalls==1||retryFault==1)return NULL;
 return (SDL_Haptic*)(void*)wheels;
}
#define SDL_HapticOpenFromJoystick(j) attempt()
#define SDL_JoystickUpdate() do{polls++;if(retryFault==5)cutKey=1;}while(0)
#define SDL_JoystickGetAttached(j) (retryFault!=2)
#define SDL_JoystickInstanceID(j) 42
#define SDL_JoystickGetDeviceInstanceID(ix) (retryFault==3?43:42)
#define wtCanForce(ix) (retryFault!=4)
"""
c += cut(wheel, "static int wtRefreshInput(", "static void wheelOpenAs(")
c += r"""
static BoardFeel mockBoard={.page=-1};
void or2_board_feel(int seat,unsigned time,BoardFeel *b){*b=mockBoard;}
"""
c += cut(wheel, "static void wtHalt(Wheel *w){", "static SDL_sem *wheelDone;")
c += r"""
static Wheel *reset(int model,int gain,int live){
 memset(wheels,0,sizeof wheels);
 memset(captured,0,sizeof captured);
 memset(runs,0,sizeof runs);
 memset(status,0,sizeof status);
 Wheel *w=&wheels[0];
 w->model=model;w->status=1;
 w->dev=(SDL_Haptic*)(void*)w;
 for(int i=0;i<4;i++){w->id[i]=i;w->sent[i].constant.length=150;}
 wtDefaults(&wt, model);wt.gain=gain;
 foreground=1;cutKey=failRun=failUpdate=failStop=stops=dropOnUpdate=0;
 now=1000;wheelLive.value=live;wheelCut.value=testActive.value=0;
 return w;
}
static void playback(void){
 assert(wheelTune(923,0)==3&&wheelTune(920,0)==3&&wheelTune(29,0)==3&&wheelTune(300,0)==3);
 assert(!wheelTune(0,0)&&!wheelTune(WT_GENERIC,0)&&!wheelTune(923,1));
 assert(wheelUseX(0x046d,0xc266,1)&&!wheelUseX(0x046d,0xc266,2));
 Wheel *w=reset(923,5,1);
 SDL_HapticEffect e=w->sent[1];
 e.condition.right_coeff[0]=50;
 wheelSet(w,1,&e,1);
 assert(runs[1]==1&&w->on[1]);
 now+=10;dropOnUpdate=1;e.condition.right_coeff[0]++;
 wheelSet(w,1,&e,1);
 assert(runs[1]==2&&w->idle[1]==1&&w->recovered[1]==1);
 status[1]=0;now+=25;wheelSet(w,1,&e,1);
 assert(runs[1]==3&&w->idle[1]==2&&w->recovered[1]==2);
 status[1]=-1;now+=25;wheelSet(w,1,&e,1);
 assert(runs[1]==3&&w->unknown[1]==1);
 w->status=0;now+=40;wheelSet(w,1,&e,1);assert(runs[1]==4);
 foreground=0;now+=65;wheelSet(w,1,&e,1);assert(!w->on[1]&&runs[1]==4);
 foreground=1;failUpdate=1;e.condition.right_coeff[0]++;
 wheelSet(w,1,&e,1);assert(!w->on[1]&&wheelCut.value);
 w=reset(300,5,1);failRun=1;wheelSet(w,1,&e,1);
 assert(!w->on[1]&&wheelCut.value);
 w=reset(300,5,1);wheelSet(w,1,&e,1);failStop=1;wheelStop();
 assert(w->pending&&wheelCut.value&&w->on[1]);
 failStop=0;wtRetryStops();assert(!w->pending&&!w->on[1]&&wheelCut.value);
 for(int spring=0;spring<2;spring++){
  int i=spring?1:3;
  for(int gain=0;gain<=20;gain+=5)for(int strength=0;strength<=10;strength++){
   w=reset(300,gain,0);
   int sent=wheelTest(0,spring,strength);
   if(!gain||!strength){assert(!sent&&!runs[i]);continue;}
   assert(sent==3&&runs[i]==1&&captured[i].constant.length==150);
   int power=spring?captured[i].condition.right_coeff[0]:captured[i].periodic.magnitude;
   assert(power>0&&power<=1638);
   if(!spring&&strength==7)assert(power==1638);
   now+=151;wtWatchTest();assert(!w->on[i]&&!w->testing&&!testActive.value);
  }
  w=reset(300,5,0);assert(wheelTest(0,spring,7)==3);
  cutKey=1;wtWatchTest();assert(wheelCut.value&&!w->on[i]&&!wheelTest(0,spring,7));
  w=reset(300,5,0);assert(wheelTest(0,spring,7)==3);
  foreground=0;wtWatchTest();assert(!w->on[i]&&!wheelTest(0,spring,7));
  w=reset(300,5,1);assert(!wheelTest(0,spring,7));
  w=reset(300,5,0);w->id[i]=-1;assert(!wheelTest(0,spring,7));
 }
 puts("PASS: status recovery, expiry, missing device effects, focus, cut, failures and test limits");
}
// Convert the positive SDL magnitude to nominal DirectInput units as SDL 2.32.10 does.
static int di(int v){assert(abs(v)<=32767);return v*10000/32767;}
typedef struct {int push,coeff,sat,damping,shake,centre,period;} Request;
static int raceBoost,raceReturn;
static Request run(int model,int gain,int mode,int force,int vibration,int speed,int terrain,float slide,int hit,int fade){
    Wheel *w=reset(model,gain,1);
    WheelFrame s={.race=1,.force=force,.vibration=vibration};
    memcpy(s.haptic, defaults.haptic, sizeof(s.haptic));
    s.car=(WheelCar){.speed=speed,.gear=2,.slide=slide,.left=terrain,.right=terrain,.crash=hit?9:0};
    memset(&feel,0,sizeof(feel));
    feel.seed=0x9e3779b9u;feel.gear=2;feel.slide=feel.lastSlide=slide;
    WheelForces f=raceForces(&s,1000,.01f,NULL);
    // Same channel clamps and entry fade as wheelStep, with a controlled fade input.
    float scale=fade*.01f;
    f.constant=fminf(1,fmaxf(-1,f.constant))*scale;
    f.spring=unit(f.spring)*scale;f.saturation=unit(f.saturation)*scale;
    f.damper=unit(f.damper)*scale;f.sine=unit(f.sine)*scale;
    memset(captured,0,sizeof(captured));
    f.race=1;w->control.boost=raceBoost;w->control.returnGain=raceReturn;wheelSend(0,&f,mode+1);
    Request out={
        abs(di(captured[0].constant.level)),
        di(captured[1].condition.right_coeff[0]),
        di(captured[1].condition.right_sat[0]/2),
        di(captured[2].condition.right_coeff[0]),
        abs(di(captured[3].periodic.magnitude)),
        di(captured[1].condition.center[0]),captured[3].periodic.period
    };
    assert(out.push+out.sat+out.damping+out.shake<=gain*100);
    assert(captured[1].condition.right_coeff[0]==captured[1].condition.left_coeff[0]);
    assert(captured[1].condition.right_sat[0]==captured[1].condition.left_sat[0]);
    if(!gain||!fade)assert(!w->on[0]&&!w->on[1]&&!w->on[2]&&!w->on[3]);
    if(!force)assert(!out.coeff&&!out.damping);
    if(!vibration)assert(!out.shake&&!out.push);
    assert(out.coeff*(1.+abs(out.centre)/10000.)<=out.sat+1e-8);
    return out;
}
static void printTrial(int model,int gain,int mode,int range){
    int f=defaults.force,v=defaults.vibration;
    Request flat=run(model,gain,mode,f,v,160,0,0,0,100);
    Request rough=run(model,gain,mode,f,v,160,GROUND_ROUGH,0,0,100);
    Request kerb=run(model,gain,mode,f,v,160,GROUND_KERB,0,0,100);
    printf("%4d %2d %d %4d %6.2f %6.2f %7.3f %6.2f %6.2f %6.2f\n",model,gain,mode,range,
        flat.coeff*.01,flat.sat*.01,flat.coeff*.01*30./range,flat.shake*.01,
        rough.shake*.01,kerb.shake*.01);
}
static int refuse;
static int written,writeFail,motorStops,readStatus,stopFail;
static HRESULT WINAPI sendDI(IDirectInputEffect *x,LPCDIEFFECT p,DWORD flags){
 assert(flags==(DIEP_TYPESPECIFICPARAMS|DIEP_START)||flags==(DIEP_TYPESPECIFICPARAMS|DIEP_NORESTART));
 if(refuse&&(flags&DIEP_NORESTART))return DIERR_EFFECTPLAYING;
 assert(p->cbTypeSpecificParams==sizeof(DICONSTANTFORCE));
 written=((DICONSTANTFORCE*)p->lpvTypeSpecificParams)->lMagnitude;
 return writeFail?DIERR_INPUTLOST:DI_OK;
}
static HRESULT WINAPI statusDI(IDirectInputEffect*x,LPDWORD st){
 *st=DIEGES_PLAYING;readStatus++;return DI_OK;
}
static HRESULT WINAPI stopDI(IDirectInputEffect*x){
 motorStops++;if(stopFail)return DIERR_INPUTLOST;
 written=0;return DI_OK;
}
static IDirectInputEffectVtbl operations={.SetParameters=sendDI,.GetEffectStatus=statusDI,.Stop=stopDI};
static IDirectInputEffect mockDI={&operations};
static int lost,acquires,axisValue;
static HRESULT WINAPI pollDI(IDirectInputDevice8W *d){return lost?DIERR_INPUTLOST:DI_OK;}
static HRESULT WINAPI acquireDI(IDirectInputDevice8W *d){acquires++;lost=0;return DI_OK;}
static HRESULT WINAPI stateDI(IDirectInputDevice8W *d,DWORD size,LPVOID ptr){
 assert(size==sizeof(DIJOYSTATE2));((DIJOYSTATE2*)ptr)->lX=axisValue;return DI_OK;
}
static HRESULT WINAPI stopAllDI(IDirectInputDevice8W *d,DWORD cmd){
 assert(cmd==DISFFC_STOPALL);
 return stopFail?DIERR_INPUTLOST:DI_OK;
}
static IDirectInputDevice8WVtbl deviceOps={.Poll=pollDI,.Acquire=acquireDI,.GetDeviceState=stateDI,.SendForceFeedbackCommand=stopAllDI};
static IDirectInputDevice8W testDevice={&deviceOps};
static Wheel *native(int live){
 Wheel *w=reset(923,5,live);w->dev=NULL;w->control.method=WT_DIRECT;
 wt.mid=0;wt.left=-32768;wt.right=32767;wt.range=100;
 lost=axisValue=acquires=0;
 w->native.device=&testDevice;w->native.low=-32768;w->native.high=32767;
 w->native.effect=&mockDI;connected=1;simulatedSteer=2500;
 written=writeFail=motorStops=readStatus=stopFail=0;
 return w;
}
static int wrongReadback,staged;
static HRESULT WINAPI stageDI(IDirectInputEffect *e,LPCDIEFFECT p,DWORD flags){
 assert(flags==(DIEP_ALLPARAMS|DIEP_NODOWNLOAD));
 assert(p->dwFlags==(DIEFF_OBJECTIDS|DIEFF_CARTESIAN)&&p->cAxes==1&&p->rgdwAxes[0]==0x01000002);
 assert(!((DICONSTANTFORCE*)p->lpvTypeSpecificParams)->lMagnitude);
 staged++;return DI_OK;
}
static HRESULT WINAPI readDI(IDirectInputEffect *e,LPDIEFFECT p,DWORD flags){
 assert(staged&&p->cAxes==2&&p->dwFlags==(DIEFF_OBJECTIDS|DIEFF_CARTESIAN));
 p->cAxes=wrongReadback==1?2:1;p->rgdwAxes[0]=wrongReadback==2?0x01000102:0x01000002;
 p->rglDirection[0]=wrongReadback==3?-1:1;p->dwDuration=wrongReadback==4?INFINITE:100000;
 p->dwGain=wrongReadback==5?1:10000;p->dwTriggerButton=wrongReadback==6?0:DIEB_NOTRIGGER;
 ((DICONSTANTFORCE*)p->lpvTypeSpecificParams)->lMagnitude=wrongReadback==7?1:0;
 if(wrongReadback==8)p->cbTypeSpecificParams=0;
 return wrongReadback==9?E_FAIL:DI_OK;
}
static HRESULT WINAPI createDI(IDirectInputDevice8W *d,REFGUID type,LPCDIEFFECT p,LPDIRECTINPUTEFFECT *e,LPUNKNOWN outer){
 assert(!p&&!outer&&IsEqualGUID(type,&GUID_ConstantForce));*e=&mockDI;return DI_OK;
}
static void testKD3Stage(void){
 DWORD id=0x01000002;LONG dir=1;DICONSTANTFORCE zero={0};
 DIEFFECT def={.dwSize=sizeof def,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTIDS,.cAxes=1,
 .rgdwAxes=&id,.rglDirection=&dir,.cbTypeSpecificParams=sizeof zero,.lpvTypeSpecificParams=&zero,
 .dwDuration=100000,.dwTriggerButton=DIEB_NOTRIGGER,.dwGain=10000};
 deviceOps.CreateEffect=createDI;operations.SetParameters=stageDI;operations.GetParameters=readDI;
 for(wrongReadback=0;wrongReadback<10;wrongReadback++){
  WTNative n={.device=&testDevice,.byID=1};staged=0;
  assert(SUCCEEDED(wtDIStage(&n,&def))==(wrongReadback==0));assert(staged==1&&!written&&!acquires);
 }
 operations.SetParameters=sendDI;
 WTNative n={.effect=&mockDI,.byID=1,.continuous=1,.renewMs=50};
 assert(wtDIWrite(&n,.8f,10,1)&&written==-1000);
 assert(wtDIWrite(&n,-.8f,10,25)&&written==1000&&n.updates==1);
 assert(wtDIWrite(&n,-.8f,10,51)&&n.starts==2);
 assert(wtDIWrite(&n,0,10,52)&&!written&&!n.running);
}
static void outputTests(void){
 const DWORD id=0x01000002;
 WTAxes axes={.id=id};DIDEVICEOBJECTINSTANCEW axis={.dwFlags=DIDOI_FFACTUATOR,.dwType=id,
  .dwOfs=8,.guidType=GUID_XAxis,.wUsagePage=1,.wUsage=48};
 wtDIActuator(&axis,&axes);assert(wtDIAxesValid(&axes));
 axes.kd3=1;assert(!wtDIAxesValid(&axes));
 DIDEVICEOBJECTINSTANCEW y=axis;y.dwOfs=12;y.guidType=GUID_YAxis;y.dwType=id+256;y.wUsage=49;
 wtDIActuator(&y,&axes);assert(wtDIAxesValid(&axes));
 axes.kd3=0;assert(!wtDIAxesValid(&axes));axes.kd3=1;
 wtDIActuator(&axis,&axes);assert(!wtDIAxesValid(&axes));
 for(int i=0;i<5;i++){
  WTAxes a={.id=id,.kd3=1};DIDEVICEOBJECTINSTANCEW bad=axis;
  if(i==0)bad.dwType+=512;
  if(i==1)bad.wUsage=49;
  if(i==2)bad.wUsagePage=2;
  if(i==3)bad.guidType=GUID_YAxis;
  if(i==4)y.dwType=id;
  wtDIActuator(&bad,&a);wtDIActuator(&y,&a);assert(!wtDIAxesValid(&a));
 }
 assert(wtDIPairModel(0x346e,5)&&wtDIPairModel(0x16d0,0x0d66));
 assert(!wtDIPairModel(0x346e,0x0001)&&!wtDIPairModel(0x16d0,0x0f52));
 for(int fault=0;fault<10;fault++){
  WTAxes a={.id=id,.paired=1};
  DIDEVICEOBJECTINSTANCEW x=axis,second=axis;
  second.guidType=GUID_YAxis;second.dwType=id+256;second.wUsage=49;
  if(fault==1)x.wUsage=50;
  if(fault==2)second.wUsagePage=2;
  if(fault==3)second.dwType=id;
  if(fault==4)second.guidType=GUID_XAxis;
  if(fault==5)x.dwType+=512;
  if(fault==6)second.dwFlags=0;
  if(fault==7)x.dwFlags=0;
  if(fault==8)wtDIActuator(&second,&a);
  if(fault==9)x.dwType&=~DIDFT_FFACTUATOR;
  wtDIActuator(&second,&a);wtDIActuator(&x,&a);
  assert(wtDIAxesValid(&a)==(fault==0||fault==9));
 }
 for(int j=0;j<64;j++){
  WheelForces base={.spring=(j&32)?.15f:0,.saturation=.10f};
  assert(wtNeedsMenuSpring(j&1,j&2,j&4,j&8,j&16,base)==(j==29));
 }
 puts("PASS paired R3/Link ID and HID usage, duplicate rejection and menu spring gates");
 for(int j=0;j<32;j++)
  assert(wtR3Select(j&1?WT_R3:WT_LINK,j&2?10:13,j&4,j&8?FEEL_PHYSICS:FEEL_ORIGINAL,j&16?WT_ENHANCED:WT_CLASSIC)==(j==27));
 wtDefaults(&wt,WT_R3);
 for(int dir=-1;dir<=1;dir++){
  WheelFrame select={.menu=1,.force=defaults.force,.steering=dir*.25f};
  WheelForces base=menuForces(&select,1000);
  select.r3Select=1;
  WheelForces spring=menuForces(&select,1000);
  assert(spring.spring>base.spring&&!spring.constant&&!spring.sine&&!spring.race);
  WTFilter filter={0};WTControl ctrl={.method=WT_ENHANCED};
  WTMix r=wtMix(&filter,WT_R3,ctrl,&spring,select.steering,1000,1000,1,.05f,1);
  assert((dir?dir*r.torque<0:r.torque==0)&&fabsf(r.torque)<=.05f);
  select.force=0;assert(!menuForces(&select,1000).spring);
 }
 testKD3Stage();
 WTControl prefs={.method=WT_DIRECT,.boost=2};
 wtKD3Only=1;wtSharedMethod=WT_ENHANCED;
 assert(wtForDisk(prefs).method==WT_ENHANCED&&wtForDisk(prefs).boost==2);
 wtKD3Only=0;assert(wtForDisk(prefs).method==WT_DIRECT);
 WTMatch m={.product=42};DIDEVICEINSTANCEW dev={0};
 wtDIEnumerate(&dev,&m);assert(!m.matches);dev.guidProduct.Data1=42;
 wtDIEnumerate(&dev,&m);wtDIEnumerate(&dev,&m);assert(m.matches==2);
 WheelForces in={.spring=.55f,.saturation=.9f,.period=45};
 Wheel *w;
 for(int method=0;method<3;method++)for(int cap=0;cap<=100;cap+=5)for(int race=0;race<=1;race++){
  WheelForces high={.race=race,.constant=1,.period=45};
  w=method==WT_DIRECT?native(1):reset(300,5,1);
  w->control.method=method;w->raceLimit=cap?cap:-1;written=0;
  if(method==WT_CLASSIC)wheelSend(0,&high,0);
  else wtMixSend(0,&high,0,0,now);
  float sent=method==WT_DIRECT?abs(written)/10000.f:abs(captured[0].constant.level)/32767.f;
  assert(fabsf(sent-(race?cap:5)*.01f)<.00015f);
  wheelStop();
 }
 puts("PASS 126 race / non-race caps across Classic, Enhanced, DirectInput");
 w=native(1);
 wtMixSend(0,&in,4,.10f,now);assert(written>0&&written<=500&&w->driver==1&&readStatus==1);
 now+=10;wtMixSend(0,&in,4,-.10f,now);assert(written<0&&written>=-500&&readStatus==1);
 now+=101;wtMixSend(0,&in,4,.10f,now);assert(readStatus==2);
 wtMixSend(0,&in,4,0,now);assert(!written&&motorStops==1);
 assert(wtDIWrite(&w->native,1,5,now)&&written==-500);
 assert(wtDIWrite(&w->native,-1,20,now)&&written==2000);
 assert(wtDIWrite(&w->native,1,50,now)&&written==-5000);
 wtHalt(w);assert(!written);
 assert(!wtDIWrite(&w->native,NAN,5,now)&&!wtDIWrite(&w->native,.01f,101,now));
 writeFail=1;wtMixSend(0,&in,4,.1f,now);assert(wheelCut.value&&w->driver==-2&&!written);
 w=native(1);wtMixSend(0,&in,4,.1f,now);stopFail=1;w->native.device=NULL;wtHalt(w);
 assert(w->pending&&wheelCut.value);stopFail=0;wtRetryStops();assert(!written&&!w->pending);
 w=native(1);lost=1;wtMixSend(0,&in,4,.1f,now);assert(acquires==1&&written);
 lost=1;wtMixSend(0,&in,4,.1f,now);assert(acquires==1&&!written&&wheelCut.value);
 w=native(1);axisValue=32767;wtMixSend(0,&in,4,-.1f,now);assert(!written&&wheelCut.value);
 for(int fault=0;fault<6;fault++){
  w=native(1);in.race=1;
  wtMixSend(0,&in,4,.1f,now);assert(written);
  Uint32 sample=now;now+=5;axisValue=-20000;
  if(fault==4)stopFail=1;
  wtMixSend(0,&in,4,.1f,sample);
  if(fault==4){assert(wheelCut.value&&w->pending);stopFail=0;wtRetryStops();continue;}
  assert(!written&&w->waitingAxis&&!wheelCut.value);
  axisValue=0;now+=5;wtMixSend(0,&in,4,.1f,sample);
  assert(!written&&w->waitingAxis);
  if(fault==1)now+=35;
  if(fault==2)lost=1;
  if(fault==3)in.race=0;
  if(fault==5){axisValue=32767;wtMixSend(0,&in,4,.1f,now);assert(!written);now+=40;}
  now+=5;wtMixSend(0,&in,4,.1f,now);
  assert(!acquires&&!w->waitingAxis);
  if(fault)assert(!written&&wheelCut.value);
  else assert(written&&!wheelCut.value);
 }
 in.race=0;
 puts("PASS DirectInput zero-force wait, stale frame, fresh match, timeout, lost input, mode exit and failed stop");
 for(int cause=0;cause<5;cause++){
  w=native(0);assert(wheelTest(0,1,6)==3&&written>0);
  now+=100;simulatedSteer=-2500;wtWatchTest();assert(written<0&&written>=-500);
  if(!cause)now+=500;
  if(cause==1)cutKey=1;
  if(cause==2)foreground=0;
  if(cause==3)connected=0;
  if(cause==4)wheelLive.value=1;
  now+=10;wtWatchTest();assert(!written&&!testActive.value&&!w->testing);
  if(cause==1)assert(wheelCut.value);
 }
 w=native(0);assert(wheelTest(0,0,7));now+=150;wtWatchTest();assert(!written&&!testActive.value);
 w=reset(300,10,1);w->control.method=WT_ENHANCED;
 wtMixSend(0,&in,4,.1f,now);assert(captured[0].constant.level>0&&!runs[1]&&!runs[2]);
 now+=20;in.sine=.3f;wtMixSend(0,&in,4,-.1f,now);
 assert(captured[0].constant.level<0&&captured[3].periodic.magnitude>0);
 wheelStop();assert(!w->on[0]&&!w->on[3]);
 w=reset(300,10,0);w->control.method=WT_ENHANCED;
 assert(wheelTest(0,1,6));now+=600;wtWatchTest();assert(!w->testing&&!w->on[0]);
 puts("PASS: native axis and device matching, SDL and DirectInput direction, expiry, cutoff, failure and retry");
}
static void boostTests(void){
 for(int i=0;i<3;i++){
  int model=i==2?WT_R3:i?WT_RS50:WT_R12;
  int reference=0;
  for(int b=0;b<=4;b++){
   Wheel *w=reset(model,5,0);
   w->control=(WTControl){.method=WT_ENHANCED,.boost=b};
   connected=1;simulatedSteer=2500;
   assert(wheelTest(0,0,7));int pulse=captured[0].constant.level;
   if(!b)reference=pulse;
   assert(pulse&&pulse==reference);now+=160;wtWatchTest();assert(!testActive.value);
   WheelForces in={.spring=.55f,.saturation=.88f,.period=25};
   WTFilter filter={0};
   WTMix idle=wtMix(&filter,model,w->control,&in,0,now,now,0,.05f,0);
   assert(!idle.torque&&!idle.wave);
   for(int step=0;step<=1000;step++){
    float strength=step*.001f;
    float level=wtAmplitude(.05f,strength,b)*strength;
    assert(level>=.05f*strength-.000001f&&level<=.050001f);
    if(b)assert(level+.000001f>=wtAmplitude(.05f,strength,b-1)*strength);
   }
  }
 }
 puts("PASS: boost leaves neutral and test pulse unchanged, respects limit and increases monotonically");
}
static ORSettings current,draft;
static int split_id,opened;
static void wheelClose(int slot){memset(&wheels[slot],0,sizeof(Wheel));}
static void wheelOpenAs(int slot,WTControl o){
 Wheel *w=&wheels[slot];opened++;wheelClose(slot);w->control=o;w->model=300;
 if(o.method==WT_DIRECT||!wtPower())return; /* simulate a failed open */
 w->dev=(SDL_Haptic*)(void*)w;
 for(int i=0;i<4;i++)w->id[i]=i;
}
static void wheelOpen(int slot){wheelOpenAs(slot,current.output);}
"""
c += cut(wheel, "typedef struct {\n int method,slot,result[3][2]", "static void wheelFeedbackHint(")
c += r"""
"""
c += cut(wheel, "typedef struct {int racing,pending,resume,watch;", "static void wheel_effects(void)")
c += r"""
"""
audio = (runtime / 'hle_segaapi.c').read_text(encoding="utf-8")
c += cut(audio, "static float crowdLevel(", "void or2_road_motion(")
c += r"""
static void roadTests(void){
 float cheer=1;
 for(int i=0;i<32;i++)cheer=crowdLevel(cheer,0,512);
 assert(cheer==.125f);
 for(int i=0;i<48;i++){
  float next=crowdLevel(cheer,100,512);
  assert(next>=cheer&&next<=1&&next-cheer<.022f);
  cheer=next;
 }
 assert(cheer==1);

 int moved=0;
 for(int k=0;k<4;k++){
  assert(roadOpening(&moved,0,180)==100);
  for(int t=0;t<240;t++)assert(!roadOpening(&moved,1,0));
  assert(!roadOpening(&moved,1,-1)&&!roadOpening(&moved,1,1000));
  int last=0;
  for(int v=1;v<=8;v++){
   int gain=roadOpening(&moved,1,v);
   assert(gain>last&&gain<=100);last=gain;
  }
  assert(moved&&roadOpening(&moved,1,0)==100);
 }
 puts("PASS WT13: stationary countdown, surface fade, mid-race stop and four starts");
}
static void transitionTests(void){
 current=draft=defaults;current.output.method=1;connected=1;split_id=1;opened=0;
 Wheel *w=reset(923,5,1);g_pad[0]=(SDL_GameController*)(void*)w;
 w->control=current.output;
 SDL_Haptic *first=w->dev;
 SDL_HapticEffect next=w->sent[0];next.constant.level=400;
 wheelSet(w,0,&next,1);assert(w->on[0]&&runs[0]==1);
 wtRaceBoundary(0,0,1);assert(!opened);
 wtRaceBoundary(1,0,0);assert(!opened);
 wtRaceBoundary(1,0,1);assert(!opened&&!wheelLive.value&&wheelReady(0));
 assert(!w->on[0]&&!w->logged[0]&&stops==1&&w->driver==-1);
 for(int i=0;i<200;i++){now+=10;wtRaceBoundary(1,0,1);}
 assert(!opened&&!wtBoundary.watch);
 for(int i=0;i<100;i++){
  wheelLive.value=1;wheelSet(w,0,&next,1);
  assert(w->on[0]&&runs[0]==i+2&&w->driver==1);
  wheelStop();assert(!w->on[0]&&!status[0]);
  wtBoundary.resume=1;wtRaceBoundary(1,0,1);
  assert(!opened&&w->dev==first&&!wheelLive.value&&!w->logged[0]);
 }
 wtRaceBoundary(1,1,1);wtRaceBoundary(1,0,1);assert(!opened&&w->dev==first);
 wrongDevice=1;wtBoundary.resume=1;wtRaceBoundary(1,0,1);assert(!opened&&!wheelReady(0));wrongDevice=0;
 wheelClose(0);wtBoundary.resume=1;wtRaceBoundary(1,0,0);assert(!opened);
 wtRaceBoundary(1,0,1);assert(opened==1&&wheelReady(0));
 current.output.method=0;wtBoundary.resume=1;wtRaceBoundary(1,0,1);assert(opened==2&&w->control.method==0);
 wheelClose(0);wtBoundary.resume=1;cutKey=1;wtRaceBoundary(1,0,1);assert(opened==2&&wheelCut.value);
 cutKey=0;wtBoundary.resume=1;wtRaceBoundary(1,0,1);assert(opened==2);
 reset(300,0,0);wheelClose(0);wtBoundary.resume=1;wtRaceBoundary(1,0,0);assert(opened==2);
 reset(300,5,0);wheelClose(0);connected=0;wtRaceBoundary(1,0,1);assert(opened==2);
 connected=1;split_id=2;wtBoundary.resume=1;wtRaceBoundary(1,0,1);assert(opened==2);split_id=1;
 w=reset(923,5,1);w->on[0]=1;failStop=1;
 wtBoundary.resume=1;wtRaceBoundary(1,0,1);
 assert(wheelCut.value&&w->pending&&opened==2&&!wheelLive.value);
 reset(923,5,0);
 for(retryFault=0;retryFault<=5;retryFault++){
  polls=openCalls=0;
  SDL_Haptic *d=wtOpenSDL((SDL_Joystick*)(void*)w,0);
  assert(!!d==(retryFault==0)&&polls==1&&openCalls==(retryFault<2?2:1));
 }
 assert(wheelCut.value);
 retryFault=polls=openCalls=cutKey=0;
 assert(!wtOpenSDL((SDL_Joystick*)(void*)w,0)&&!polls&&openCalls==1);
 for(retryFault=0;retryFault<=5;retryFault++){
  w=reset(300,5,0);polls=0;
  assert(wtRefreshInput((SDL_Joystick*)(void*)w,0)==(retryFault<2)&&polls==1);
 }
 retryFault=cutKey=0;reset(300,5,0);
 puts("PASS G923: 100 resumes, zero reopens, fresh effect starts, failed stop, one bounded SDL retry and safety gates");
 for(int pid=0xb66d;pid<=0xb66f;pid++){
  assert(wheelUseX(0x044f,pid,1)&&!wheelUseX(0x044f,pid,0)&&!wheelUseX(0x044f,pid,2));
 }
 assert(!wheelUseX(0x044f,0xb65d,1)&&!wheelUseX(0x044f,0xb660,1));
 reset(300,5,1);connected=1;
 SDL_HapticEffect e=w->sent[0];e.constant.level=400;
 wheelSet(w,0,&e,1);dropOnUpdate=1;now+=10;e.constant.level++;
 wheelSet(w,0,&e,1);assert(w->idle[0]==1&&w->recovered[0]==1&&runs[0]==2);
 dropOnUpdate=split_id=opened=0;wheelStop();
 puts("PASS WT13: race entry, delayed focus, pause, restart, seat, cutoff, disconnect, T300 X and dropped effect recovery");
}
static void retentionTests(void){
 int models[]={WT_RS50,WT_R3,923,920};
 for(int m=0;m<4;m++)for(int method=0;method<2;method++){
  opened=0;connected=1;split_id=0;
  current=draft=defaults;current.output.method=draft.output.method=method;
  Wheel *w=reset(models[m],m?5:20,1);w->control=current.output;
  g_pad[0]=(SDL_GameController*)(void*)w;
  wtBoundary=(WTBoundary){0};
  int cycles=m>=2?102:6;
  w->raceLimit=60;
  for(int n=0;n<cycles;n++){
   int kind=method?W_CONSTANT:W_SPRING;
   SDL_HapticEffect effect=w->sent[kind];
   if(method)effect.constant.level=400;else effect.condition.right_coeff[0]=400;
   wheelLive.value=1;wheelSet(w,kind,&effect,1);
   assert(w->on[kind]&&status[kind]&&runs[kind]==n+1);
   if(n==cycles-1)wtRaceBoundary(1,1,1);
   else if(n)wtBoundary.resume=1;
   wtRaceBoundary(1,0,1);
   assert(wtRaceCap(w)==60&&w->model==models[m]);
   assert(!opened&&wheelReady(0)&&!w->on[kind]&&!status[kind]&&!wheelLive.value);
  }
  simulatedSteer=2500;
  wtCompareBegin();wtCompareRun(0,1);wtCompareEnd();
  assert(!opened&&wheelReady(0)&&!w->testing);
 }
 g_pad[0]=NULL;simulatedSteer=0;
 puts("PASS WT20: G920 and G923 100 pauses each, RS50 and R3 four each, both SDL paths, retained cap, restart and preview");
}
static void comparisonTests(void){
 retentionTests();
 opened=0;
 Wheel *w=reset(300,5,0);
 current=draft=defaults;current.output.method=0;draft.output.method=1;
 g_pad[0]=(SDL_GameController*)(void*)w;connected=1;simulatedSteer=2500;
 wtCompareBegin();assert(comparison.method==1&&comparison.slot==-1&&!opened&&!w->testing);
 wtCompareRun(0,1);assert(comparison.result[1][1]>0&&w->testing&&w->testPower<=.05f);
 assert(w->control.method==1&&!current.output.method&&opened==1);
 wtCompareRun(0,0);assert(comparison.result[1][0]>0&&w->testing&&opened==1);
 comparison.method=2;wtCompareRun(0,1);assert(comparison.result[2][1]==-1&&!w->testing);
 wtCompareEnd();assert(comparison.slot==-1&&!w->control.method&&wheelReady(0)&&!w->testing);
 wtCompareBegin();wtCompareRun(0,1);cutKey=1;wtCompareRun(0,0);
 assert(comparison.result[1][0]==-1&&wheelCut.value&&!w->testing);
 wtCompareEnd();assert(!wheelReady(0)&&!current.output.method);
 reset(300,0,0);wtCompareBegin();wtCompareRun(0,1);assert(comparison.slot==-1);
 reset(300,5,0);split_id=2;wtCompareRun(0,1);assert(comparison.slot==-1);
 split_id=0;connected=0;wtCompareRun(0,1);assert(comparison.slot==-1);
 g_pad[0]=NULL;simulatedSteer=0;
 puts("PASS comparison: explicit tests, restore, failed driver, 5% cap, F8, off, split seat, disconnect");
}
static void kerbTests(void){
 WheelFrame s={.method=WT_ENHANCED,.force=6,.vibration=7,.at=1000,.since=500,.race=1};
 memcpy(s.haptic,defaults.haptic,sizeof(s.haptic));s.car.speed=160;
 memset(&feel,0,sizeof(feel));s.car.left=4;s.car.right=2;
 wtContactFrame(&s,&(WheelFrame){0});assert(s.kerbSides==1&&s.kerbAt==1000);
 float peak=raceForces(&s,1000,.01f,NULL).sine;
 WheelFrame q=s;q.at+=20;q.car.left=2;
 wtContactFrame(&q,&s);assert(q.kerbSides==1);
 float tail=raceForces(&q,1020,.01f,NULL).sine;
 float dry=raceForces(&q,1091,.01f,NULL).sine;
 assert(peak>tail&&tail>dry);
 q.since++;wtContactFrame(&q,&s);assert(!q.kerbSides);
 q=s;q.car.left=2;q.car.right=4;wtContactFrame(&q,&s);assert(q.kerbSides==2);
 q.car.left=4;wtContactFrame(&q,&s);assert(q.kerbSides==3);
 q.method=WT_CLASSIC;wtContactFrame(&q,&s);assert(!q.kerbSides);
 q=s;q.car.speed=4;wtContactFrame(&q,&s);assert(!q.kerbSides);
 q=s;q.source=FEEL_ORIGINAL;wtContactFrame(&q,&s);assert(!q.kerbSides);
 q=s;q.car.left=2;q.at+=90;wtContactFrame(&q,&s);assert(!q.kerbSides);
 printf("PASS kerb signal %.3f > %.3f > %.3f, both sides, expiry and reset\n",peak,tail,dry);
}
static void centringTests(void){
 assert(wtNewMethod(300)==1&&wtNewMethod(923)==1&&wtNewMethod(WT_RS50)==1);
 for(int k=0;k<3;k++)assert(wtMethodFor(WT_KD3,k)==WT_DIRECT&&wtMethodFor(WT_LINK,k)==WT_DIRECT&&wtMethodFor(WT_R3,k)==k);
 assert(wtNewMethod(WT_KD3)==WT_DIRECT&&wheelUseX(0x10f5,0x7130,1)&&!wheelUseX(0x10f5,0x7130,2));
 assert(wtOutputModel(0x10f5,0x7130,NULL)==WT_KD3&&!wtOutputModel(0x10f5,0x7077,"VelocityOne Race KD3"));
 assert(!wtOutputModel(0x10f5,0x7130,"KD3 Pedals"));
 assert(wtNewMethod(WT_R3)==WT_ENHANCED&&wtNewMethod(WT_LINK)==WT_DIRECT);
 assert(!wtLinkEligible(WT_LINK,8,0)&&!wtLinkEligible(WT_LINK,8,-1)&&!wtLinkEligible(WT_LINK,0,1));
 assert(!wtLinkEligible(0,8,1)&&wtLinkEligible(WT_LINK,8,1));
 assert(!wtOutputModel(0x16d0,0x0d66,"Simucube Link")&&!wtIdentify(0x16d0,0x0d66,"Simucube pedals"));
 assert(!wtNewMethod(WT_GENERIC)&&!wtNewMethod(WT_R12));
 for(int i=0;i<2;i++){
  int model=i?300:923;reset(model,5,1);
  WheelForces in={.race=1,.spring=.55f,.saturation=.9f,.period=35,.sine=.1f};
  WTControl o={.method=WT_ENHANCED};
  float last=0,wave=0;
  for(int j=0;j<7;j++){
   o.returnGain=(j+5)%7;assert(wtReturnPercent(o)==50+25*j);
   WTFilter f={0};WTMix r=wtMix(&f,model,o,&in,15.f/(i?540:450),100,100,3,.05f,0);
   if(j)assert(r.wave==wave);
   assert(r.torque<last&&fabsf(r.torque)+r.wave<=.050001f);
   last=r.torque;wave=r.wave;
  }
 }
 puts("PASS centring 50..200, T300/G923, unchanged vibration and bounded output");
}
static void directDriveTests(void){
 assert(wtOutputModel(0x346e,5,NULL)==WT_R3);
 assert(wheelUseX(0x346e,5,1)&&!wheelUseX(0x346e,5,2)&&!wheelUseX(0x346e,5,0));
 assert(!wheelUseX(0x346e,6,1)&&!wheelUseX(0x346e,0xff,1)&&!wheelUseX(0,5,1));
 assert(!wtOutputModel(0x346e,5,"MOZA R3 Pedals"));
 assert(!wtOutputModel(0x346e,0xff,"MOZA Racing R3"));
 assert(!wtOutputModel(0xabcd,5,"MOZA R3"));
 assert(!wtIdentify(0x346e,0xff,"MOZA R30"));
 assert(wtOutputModel(0x046d,0xc276,NULL)==WT_RS50);
 assert(wtOutputModel(0x046d,0xc272,"Logitech RS50 Base")==WT_RS50);
 assert(!wtOutputModel(0x046d,0xc272,"Logitech PRO Racing Wheel"));
 assert(!wtOutputModel(0x046d,0xc275,"RS50")&&!wtOutputModel(0x046d,0xc274,"RS50"));
 assert(!wtOutputModel(0x046d,0xc278,"RS Shifter")&&!wtOutputModel(0x046d,0xc273,"Racing Adapter"));
 assert(!wtOutputModel(0x046d,0xc276,"Logitech RS50 Pedals"));
 assert(!wtOutputModel(0x346e,0xff,"MOZA R12")&&wtOutputModel(0x346e,0x1c,NULL)==WT_R12);
 assert(wheelUseX(0x046d,0xc276,1)&&!wheelUseX(0x046d,0xc276,2));
 for(int k=0;k<3;k++){
  int model=k==2?WT_R3:k?WT_RS50:WT_R12;
  reset(model,5,1);
  WheelFrame s={.method=WT_ENHANCED,.force=defaults.force,.vibration=defaults.vibration};
  memcpy(s.haptic,defaults.haptic,sizeof(s.haptic));s.car.speed=160;
  memset(&feel,0,sizeof(feel));
  WheelForces in=raceForces(&s,1000,.01f,NULL);in.race=1;
  float prior=0;
  printf("%s 15 deg 900 lock, 160 km/h 5%%: ",wtPreset(model)->name);
  for(int b=0;b<=4;b++){
   WTControl o={.method=WT_ENHANCED,.boost=b};WTFilter f={0};
   assert(!wtMinimum(model,o));
   WTMix r=wtMix(&f,model,o,&in,15.f/450,100,100,0,.05f,0);
   assert(-r.torque>prior&&-r.torque+r.wave<=.050001f);prior=-r.torque;
   printf("%d%% -> %+.3f%% ",100+b*25,100*r.torque);
   Wheel *w=native(1);w->model=model;wtDefaults(&wt,model);wt.gain=5;
   w->control.boost=b;
   wtMixSend(0,&in,1,.05f,now);assert(written>0&&written<=500);
   wheelStop();assert(!written);
   w=reset(model,5,1);w->control=o;wtMixSend(0,&in,1,.05f,now);
   assert(captured[0].constant.level>0&&captured[0].constant.level<=1638);wheelStop();
  }
  puts("");
 }
}
static void softwareTests(void){
 int count=0;int models[]={920,923,300,0,WT_R12,WT_RS50,WT_R3};
 for(int i=0;i<0x650000;i++){
  WTControl o=wtUnpack(i);assert(wtOptionsOK(o));
  if(wtPack(o)==i)count++;else assert(!wtPack(o));
 }
 assert(count==30240&&!wtPack(wtUnpack(-1))&&!wtPack(wtUnpack(0x50001)));
 assert(wtMinimum(923,(WTControl){0})==15&&wtMinimum(300,(WTControl){0})==5&&!wtMinimum(12,(WTControl){0}));
 assert(wtDegrees(300,(WTControl){0})==1080);
 WheelForces in={.spring=.55f,.saturation=.90f,.period=35};
 reset(923,5,1);
 WTControl o={.method=WT_ENHANCED};WTFilter filter={0};
 WTMix r=wtMix(&filter,923,o,&in,15.f/450,100,100,3,.05f,0);
 assert(r.torque<0&&r.torque>=-.05f);
 printf("G923 synthetic 15 degrees at 5%% with spring .55: %+.3f%% command\n",r.torque*100);
 o.minimum=1;assert(wtMix(&filter,923,o,&in,15.f/450,110,110,3,.05f,0).torque>r.torque);
 o.centre=3;assert(!wtMix(&filter,923,o,&in,.5f,120,120,3,.05f,0).torque);
 assert(!wtMix(&filter,923,o,&in,NAN,140,140,3,.05f,0).torque&&!filter.valid);
 int cases=0;
 for(int m=0;m<(int)(sizeof models/sizeof *models);m++)for(int method=1;method<=2;method++)for(int g=5;g<=20;g*=2){
  reset(models[m],g,1);
  for(int j=0;j<8;j++)for(int k=0;k<9;k++)for(int l=0;l<4;l++){
   for(int gain=0;gain<7;gain++)for(int boost=0;boost<=4;boost++){
   o=(WTControl){method,j,k,l,boost,gain};filter=(WTFilter){0};
   for(int a=-40;a<=40;a++){
    float pos=a*.025f;
    in=(WheelForces){.race=1,.spring=1,.saturation=1,.centre=-pos,.constant=sin(a),.damper=1,
       .sine=fabsf(cosf(a)),.terrain=.3f,.period=a+40};
    Uint32 t=0xffffff00u+10*(a+40);
    r=wtMix(&filter,models[m],o,&in,pos,t,t,3,wtLimit(),method==2);
    assert(isfinite(r.torque)&&r.wave>=0&&fabsf(r.torque)+r.wave<=wtLimit()+.000001f);
    if(method==2)assert(!r.wave);
    cases++;
    }
   }
  }
 }
 WheelFrame s={.method=1,.force=6,.vibration=7};memcpy(s.haptic,defaults.haptic,sizeof(s.haptic));
 s.car.speed=160;memset(&feel,0,sizeof(feel));
 float flat=raceForces(&s,1000,.01f,NULL).sine;s.car.left=GROUND_KERB;
 assert(raceForces(&s,1010,.01f,NULL).sine>flat);s.car.left=0;
 s.car.left=0x400;assert(raceForces(&s,1010,.01f,NULL).sine==flat); /* ordinary road */
 s.car.left=0x800;assert(raceForces(&s,1010,.01f,NULL).sine>flat);s.car.left=0;
 for(int side=-1;side<=1;side++){
  memset(&feel,0,sizeof(feel));s.steering=.2f*side;s.car.crash=30;
  WheelForces impact=raceForces(&s,1000,.01f,NULL);
  if(side)assert(impact.constant*side<0);else assert(fabsf(impact.constant)>.1f&&fabsf(impact.constant)<=.45f);
  assert(impact.sine>flat);assert(raceForces(&s,1600,.01f,NULL).sine==flat);
 }
 /* Another car: one knock for each contact, from the side it touched,
    harder for a bigger jolt, silent while held, across breaks and in Classic. */
 s.car=(WheelCar){.speed=160};s.steering=0;
 for(int side=-1;side<=1;side++){
  float last=0;
  for(int hard=0;hard<2;hard++){
   WTBump b={.touching=1};int none[4]={0},at[4]={side>0,0,side<0,0};float v[3]={0,0,1},w[3]={0,0,hard?.8f:.99f};
   memset(&feel,0,sizeof(feel));
   wtBumpStep(&b,1,1,at,0,v,160);assert(!b.bumps);
   wtBumpStep(&b,1,0,none,0,v,160);assert(!b.bumps);
   wtBumpStep(&b,1,1,at,0,w,160);assert(b.bumps==1&&b.side==side);
   for(int i=0;i<30;i++)wtBumpStep(&b,1,1,at,0,w,160);
   assert(b.bumps==1);
   s.car.bumps=b.bumps;s.car.bumpSide=b.side;s.car.bumpPower=b.power;
   WheelForces f=raceForces(&s,1000,.005f,NULL);
   if(side)assert(f.constant*side>0);else assert(fabsf(f.constant)>.1f);
   if(side&&hard)assert(fabsf(f.constant)>fabsf(last)+.1f);
   if(side)assert(fabsf(f.constant)>=.69f);else assert(fabsf(f.constant)>=.6f);
   last=f.constant;
   assert(!raceForces(&s,1600,.005f,NULL).constant);
   memset(&feel,0,sizeof(feel));s.method=0;
   assert(!raceForces(&s,1000,.005f,NULL).constant);s.method=1;
   s.car.bumps=0;
  }
 }
 /* Side to side: one push away from the other car that never swings back.
    A nose to tail touch that becomes one counts once more, and only once. */
 for(int side=-1;side<=1;side+=2){
  WTBump b={0};int at[4]={side>0,0,side<0,0},none[4]={0};float v[3]={0};
  wtBumpStep(&b,1,1,at,0,v,160);assert(b.bumps==1&&!b.flank&&b.side==side);
  wtBumpStep(&b,1,1,at,1,v,160);assert(b.bumps==2&&b.flank&&b.side==-side);
  for(int i=0;i<20;i++)wtBumpStep(&b,1,1,at,i&1,v,160);
  assert(b.bumps==2);
  wtBumpStep(&b,0,1,at,1,v,160);wtBumpStep(&b,1,1,at,1,v,160);assert(b.bumps==2);
  wtBumpStep(&b,1,0,none,0,v,160);wtBumpStep(&b,1,1,at,1,v,160);assert(b.bumps==3&&b.flank&&b.side==-side);
  s.car.bumps=b.bumps;s.car.bumpSide=b.side;s.car.bumpPower=b.power;s.car.bumpFlank=b.flank;
  memset(&feel,0,sizeof(feel));
  float before=2;
  for(int i=0;i<100;i++){
   float p=raceForces(&s,1000+5*i,.005f,NULL).constant*-side;
   assert(p>0&&p<=before+1e-6f);if(i<18)assert(p>.6f);before=p;
  }
  assert(!raceForces(&s,1600,.005f,NULL).constant);
  s.car.bumps=0;s.car.bumpFlank=0;
 }
 /* A wall gives the same single push, away from the side that touched.
    Scraping along is one hit, and a knock already under way gives way to it. */
 for(int right=0;right<2;right++){
  WTWall w={0};float v[3]={0},side=right?-1:1;int corner=right*2;
  wtWallStep(&w,1,2,corner,v,160);assert(!w.hits);
  for(int i=0;i<8;i++)wtWallStep(&w,1,0,corner,v,160);
  wtWallStep(&w,1,2,corner,v,160);assert(!w.hits);
  for(int i=0;i<9;i++)wtWallStep(&w,1,0,corner,v,160);
  wtWallStep(&w,1,2,corner+1,v,160);assert(w.hits==1&&w.side==side);
  for(int i=0;i<60;i++)wtWallStep(&w,1,i%3?0:2,corner,v,160);
  assert(w.hits==1);
  float push[2][100];
  for(int kind=0;kind<3;kind++){
   s.car=(WheelCar){.speed=160};memset(&feel,0,sizeof(feel));
   if(kind==2){s.car.slide=40;raceForces(&s,990,.005f,NULL);}
   if(kind==1){s.car.bumps=1;s.car.bumpSide=side;s.car.bumpFlank=1;}
   else{s.car.walls=w.hits;s.car.wallSide=w.side;s.car.wallPower=w.power;}
   for(int i=0;i<100;i++){
    float p=raceForces(&s,1000+5*i,.005f,NULL).constant;
    if(kind==2)assert(p==push[0][i]);else push[kind][i]=p;
    assert(p*side>0);
   }
  }
  assert(!memcmp(push[0],push[1],sizeof push[0]));
  s.car=(WheelCar){.speed=160};
 }
 {int h[4]={1,0,0,1},f[4]={0,-1,-1,2},e[4]={1,0,0,3};assert(wtBumpEdges(h,f)==2&&wtBumpEdges(h,e)==-2);}
 printf("PASS: %d software mixes, %d setups, kerbs, impact direction and decay\n",cases,count);
}
/* Synthetic steering sweeps. Verify the signal and final commands, not
   the torque a particular wheelbase or its firmware actually delivers. */
static void tyreTests(void){
 WheelFrame s={.race=1,.force=10,.vibration=10,.tyreFeel=3,.steering=.12f};
 s.car=(WheelCar){.speed=250,.gear=2,.left=2,.right=2};
 memcpy(s.haptic,defaults.haptic,sizeof(s.haptic));
 memset(&feel,0,sizeof(feel));
 float a=wtTyreCue(&s,.01f,2,0),b=a;
 for(int i=1;i<20;i++)b=wtTyreCue(&s,.01f,2,0);
 assert(a>0&&a<.05f&&b>.20f&&b<=.32f);
 feel.flex=0;
 float fast=0;
 for(int i=0;i<40;i++)fast=wtTyreCue(&s,.005f,-2,0);
 assert(fabsf(fast-b)<.00001f);
 s.steering=-.12f;
 float drop=wtTyreCue(&s,.01f,10,0);
 assert(drop>0&&drop<b);
 for(int i=0;i<20;i++)drop=wtTyreCue(&s,.01f,10,0);
 assert(drop<-.39f&&drop>=-.421f);
 assert(wtTyreCue(&s,.01f,32,0)<-.39f);
 s.steering=0;assert(!wtTyreCue(&s,.01f,2,0));s.steering=.12f;
 for(int k=0;k<11;k++){
  WheelFrame q=s;feel.flex=.20f;
  if(k==0)q.source=FEEL_ORIGINAL;
  if(k==1)q.race=0;
  if(k==2)q.tyreFeel=0;
  if(k==3)q.force=0;
  if(k==4)q.car.speed=0;
  if(k==5)q.car.wall=1;
  if(k==6)q.car.crash=1;
  if(k==7)q.car.left=GROUND_ROUGH;
  if(k==8)q.tyreFeel=5;
  if(k==9)q.steering=NAN;
  assert(!wtTyreCue(&q,.01f,2,k==10)&&!feel.flex);
 }
 s.source=FEEL_COMBINED;
 assert(wtTyreCue(&s,.01f,2,0)>0);
 s.source=FEEL_PHYSICS;
 /* Reproduce the reported RS50 Classic setup at a fixed angle, then
    compare resistance before and after the normalised slide threshold. */
 for(int m=0;m<3;m++){
  int samples=0;
  for(int dir=-1;dir<=1;dir+=2)for(int slide=2;slide<=10;slide+=8){
   float base=0,previous=0;
   for(int setting=0;setting<=3;setting++){
    Wheel *w=reset(WT_RS50,20,1);
    wt.spring=65;wt.damper=55;
    w->control=(WTControl){.method=m,.returnGain=1};
    s.steering=dir*.12f;s.method=m;s.tyreFeel=setting;s.car.slide=dir*slide;
    memset(&feel,0,sizeof(feel));feel.slide=feel.lastSlide=s.car.slide;feel.gear=2;
    WheelForces in={0};
    for(int i=0;i<100;i++)in=raceForces(&s,1000+i*5,.005f,NULL);
    assert(!in.constant);
    in.spring=unit(in.spring);in.saturation=unit(in.saturation);in.race=1;
    float strength;
    if(!m){
     wheelSend(0,&in,0);
     strength=captured[W_SPRING].condition.right_coeff[0]/32767.f;
    }else{
     WTFilter filter={0};
     WTMix r=wtMix(&filter,WT_RS50,w->control,&in,s.steering,1000,1000,0,.2f,m==2);
     assert(dir*r.torque<0&&fabsf(r.torque)+r.wave<=.200001f);
     strength=fabsf(r.torque);
    }
    if(!setting)base=strength;
    else if(slide==2)assert(strength>=previous);
    else assert(strength<previous);
    if(setting==2){
     assert(slide==2?strength>base:strength<base);
     if(dir==1)printf("RS50 %s at %d deg slide, Off to Medium: %.3f%% -> %.3f%%\n",
       !m?"Classic slope":m==1?"Enhanced command":"Direct Drive command",slide,100*base,100*strength);
    }
    previous=strength;samples++;
   }
  }
  assert(samples==16);
 }
 int cases=0;
 for(int g=0;g<=20;g+=5)if(g!=15)
 for(int tune=0;tune<=4;tune++)for(int ret=0;ret<7;ret++)for(int boost=0;boost<=4;boost++)
 for(int k=-10;k<=10;k++)for(int level=0;level<=4;level++){
  Wheel *w=reset(WT_RS50,g,1);
  w->control=(WTControl){.boost=boost,.returnGain=ret};
  if(level==4){w->control.adaptive=1;w->control.minimum=7;w->control.stop=3;w->control.damping=3;w->control.curve=tune%4;}
  s.method=0;s.steering=k*.1f;s.tyreFeel=level;
  s.car.left=k%2?GROUND_KERB:2;s.car.slide=k*1.25f;
  feel.slide=feel.lastSlide=s.car.slide;feel.flex=0;
  WheelForces f={0};
  for(int i=0;i<6;i++)f=raceForces(&s,1000+i*50,.05f,NULL);
  f.race=1;f.spring=unit(f.spring);f.saturation=unit(f.saturation);f.sine=unit(f.sine);
  if(!level||!k)assert(!f.tyre);
  if(!g)memset(captured,0,sizeof captured);
  wheelSend(0,&f,tune);
  int sat=di(captured[1].condition.right_sat[0]/2);
  int coeff=di(captured[1].condition.right_coeff[0]),ctr=abs(di(captured[1].condition.center[0]));
  assert(coeff*(1.+ctr*.0001)<=sat+.000001);
  assert(abs(di(captured[0].constant.level))+sat+di(captured[2].condition.right_coeff[0])+
         abs(di(captured[3].periodic.magnitude))<=g*100);
  for(int method=1;method<=2;method++){
   WTFilter filter={0};w->control.method=method;
   WTMix r=wtMix(&filter,WT_RS50,w->control,&f,s.steering,1000,1000,wheelTune(WT_RS50,tune),wtLimit(),method==2);
   assert(isfinite(r.torque)&&fabsf(r.torque)+r.wave<=g*.01f+.000001f);
  }
  cases++;
 }
 printf("PASS tyre feel: response, drop, sign, bypass, timing and %d bounded combinations across three methods\n",cases);
}
"""
panel = (runtime / 'or2_panel.h').read_text(encoding='utf-8')
c += config[config.index("enum {HOME"):].splitlines()[0] + '\n'
c += r"""
static int page,row;
#define pad_slot(d) 0
#define SDL_JoystickGetAxis(j,axis) simulatedSteer
"""
c += r"""
#undef fprintf
enum {WT_SLOTS=3};
static int wtEntry;
static int wtPath(char *p,const char *g){sprintf(p,"Wheel-%s.ini",g);return 1;}
"""
c += cut(inputs,"static int wtProfileSlot=", "static void wtFromLauncher(")
c += cut(panel, "static struct {WTControl original;", "static void wtDrawHud(")
c += r"""
static void wt16Tests(void){
 Wheel *w=reset(WT_R12,20,0);
 wtActive=1;wtProfileSlot=0;wtEntry=1;connected=1;wrongDevice=0;
 strcpy(wtGuid,"0123456789abcdef0123456789abcdef");
 w->binding=7;
 assert(!wtWriteRace(WT_LINK,70)&&!wtWriteRace(WT_GENERIC,20));
 assert(!wtWriteRace(WT_R12,101)&&!wtWriteRace(WT_R12,22)&&!wtWriteRace(WT_R12,-5));
 for(int i=0;i<3;i++){wtProfileSlot=i;assert(wtWriteRace(WT_R12,70-15*i));}
 for(int i=0;i<3;i++){wtProfileSlot=i;assert(wtReadRace(WT_R12)==70-15*i);}
 wtProfileSlot=0;
 assert(wtReadRace(WT_R3)<0);wtEntry=2;assert(wtReadRace(WT_R12)<0);wtEntry=1;
 wtGuid[0]='9';assert(wtReadRace(WT_R12)<0);wtGuid[0]='0';
 assert(wtOffer(0,0)&&page==WHEEL_RISK&&!row&&wtRisk.to==70&&wtRaceCap(w)==20);
 now+=1100;wtTuneControl(0,1,0);assert(page==HOME&&wtRaceCap(w)==20&&!wtOffer(0,0));
 for(int k=0;k<8;k++){
  w->restoreChecked=0;assert(wtOffer(0,0));row=1;
  now+=k?1100:900;
  if(k==1)w->binding++;
  if(k==2)wheelCut.value=1;
  if(k==3)wrongDevice=1;
  if(k==4)foreground=0;
  if(k==5)wtProfileSlot=2;
  if(k==6)connected=0;
  wtTuneControl(0,1,0);
  assert(wtRaceCap(w)==(k==7?70:20));
  wheelCut.value=wrongDevice=wtProfileSlot=0;foreground=connected=1;
 }
 assert(wtReadRace(WT_R12)==70);
 page=WHEEL_BASIC;row=FF_STRENGTH;wtTuneControl(0,0,-1);
 assert(wtReadRace(WT_R12)==65&&wtRaceCap(w)==65);
 w->raceLimit=0;w->restoreChecked=0;w->binding++;
 assert(wtOffer(0,0)&&wtRisk.to==65&&wtRaceCap(w)==20);
 wtTuneControl(1,0,0);
 assert(wtWriteRace(WT_R12,30));w->restoreChecked=0;
 assert(!wtOffer(0,0)&&wtRaceCap(w)==30&&!wtHighAccepted(w));
 assert(wtWriteRace(WT_R12,5));w->restoreChecked=0;
 assert(!wtOffer(0,0)&&wtRaceCap(w)==5);
 assert(wtWriteRace(WT_R12,0));w->restoreChecked=0;
 assert(!wtOffer(0,0)&&!wtRaceCap(w));
 char path[MAX_PATH];assert(wtRacePath(path,WT_R12));FILE *bad=fopen(path,"wb");assert(bad);
 fputs("SDX-Race-1 0123456789abcdef0123456789abcdef 0 1 12 70\njunk",bad);fclose(bad);
 assert(wtReadRace(WT_R12)<0);
 draft=defaults;wtSpikeSetup(&draft);
 assert(draft.force==10&&draft.vibration==7&&draft.wheel==0&&draft.tyreFeel==3);
 assert(wtDegrees(WT_R12,draft.output)==180&&draft.output.curve==3&&draft.output.centre==2);
 assert(draft.output.boost==4&&draft.output.method==WT_ENHANCED&&draft.output.stop==2);
 assert(wtOffer(0,1)&&wtRisk.to==70&&!wtRaceCap(w));
 row=1;now+=1200;wtTuneControl(0,1,0);assert(wtRaceCap(w)==70&&wtReadRace(WT_R12)==70);
 w->model=WT_R3;assert(!wtSpikeAvailable(0));
 wtActive=0;wtProfileSlot=-1;wtEntry=0;wtSaveFailed=0;
 WTFilter f={0};WTControl ctrl={.method=WT_ENHANCED,.boost=4};
 WheelForces contact={.race=1,.contact=1,.period=25,.constant=1.f};
 for(int cap=5;cap<=100;cap+=5){
  float prev=0;
  for(int n=0;n<=100;n++){
   contact.sine=n*.01f;
   WTMix r=wtMix(&f,WT_R12,ctrl,&contact,0,now,now,0,cap*.01f,0);
   assert(r.torque+r.wave>prev&&r.torque+r.wave<=cap*.01f&&r.torque>0);
   assert(n==0||r.limited);prev=r.torque+r.wave;
  }
 }
 puts("PASS WT16: 3 profiles, write/read, incorrect model, GUID, USB collection, malformed file, stale consent, F8, rebind, mute, R12 preset");
 for(int model=0;model<2;model++)for(int dir=-1;dir<=1;dir+=2){
  int type=model?WT_FANATEC:WT_R12;
  wtDefaults(&wt,type);wt.gain=20;
  WTControl opt=draft.output;
  if(model){opt.rotation=2;opt.returnGain=5;opt.boost=0;}
  float loaded=0;
  for(int j=0;j<4;j++){
   WheelFrame turn={.race=1,.force=10,.vibration=7,.haptic={7,6,9,5,0},.method=1,
    .tyreFeel=3,.steering=dir*.12f,.car={.speed=170,.left=0x400,.right=0x400,.slide=dir*(j?30.f+10*j:2.f)}};
   memset(&feel,0,sizeof feel);feel.slide=feel.lastSlide=turn.car.slide;
   WTFilter filter={0};WTMix result={0};
   for(int a=0;a<200;a++){
    WheelForces in=raceForces(&turn,1000+a*5,.005f,NULL);
    in.race=1;
    result=wtMix(&filter,type,opt,&in,turn.steering,1000+a*5,1000+a*5,0,.7f,0);
    assert(isfinite(result.axis)&&fabsf(result.axis)+result.wave<=.70001f);
   }
   if(!j)loaded=fabsf(result.centering);
   else assert(fabsf(result.centering)<loaded);
   printf("WT16 %s / %.1f deg slip / centring %.4f, wave %.4f\n",wtPreset(type)->name,turn.car.slide,result.centering,result.wave);
  }
 }
}
static void wt11Tests(void){
 WTControl o={.method=WT_ENHANCED,.minimum=7,.centre=2,.returnGain=6,.boost=4};
 int count=0;
 for(int rot=0;rot<=1440;rot++){
  if(rot>8&&rot<180)continue;
  for(int n=0;n<128;n++){
   o.rotation=rot;o.curve=n&3;o.stop=(n>>2)&3;o.adaptive=(n>>4)&1;o.damping=n>>5;
   int value=wtPack(o);WTControl p={0};char txt[24];sprintf(txt,"%d\r\n",value);
   assert(value>0&&wtParseOutput(txt,&p)&&!memcmp(&o,&p,sizeof o));count++;
  }
 }
 assert(!wtParseOutput("2147483648",&o)&&!wtParseOutput("1234a",&o)&&!wtParseOutput("-1",&o));
 assert(wtMeasureArc(-2.f/3,2.f/3)==2&&wtMeasureArc(-.2f,.2f)==6);
 assert(wtMeasureArc(-.3f,.3f)==600&&wtNextArc(600,1)==5&&wtNextArc(600,-1)==4);
 assert(!wtMeasureArc(-.4f,.2f)&&!wtMeasureArc(.1f,.1f)&&!wtMeasureArc(-1,NAN));
 WTProfile rev={.mid=100,.left=30100,.right=-19900};
 assert(wtRawTravel(&rev,15100)==-.5f&&wtRawTravel(&rev,-9900)==.5f);
 printf("PASS WT11: %d rotation and option round trips, reversed asymmetric axis, T300 270 degrees\n",count);
 Wheel *w=reset(300,5,0);
 wt.mid=0;wt.left=-32768;wt.right=32767;wt.range=100;
 assert(wtAngle(300,(WTControl){0},1)==540.f);
 wt.t300Arc=1080;
 for(int dir=-1;dir<=1;dir+=2){
  assert(wtAngle(300,(WTControl){0},dir)==dir*135.f);
  assert(wtAngle(WT_R3,(WTControl){0},dir)==dir*450.f);
  for(int cap=5;cap<=100;cap+=5){
   WTFilter filter={0};WheelForces stop={.race=1,.assist=1};
   for(int j=0;j<=100;j++){
    float pos=dir*.01f*j;
    WTMix v=wtMix(&filter,300,(WTControl){0},&stop,pos,j*5,j*5,0,.01f*cap,0);
    assert(fabsf(v.torque)<=.01f*cap&&(j<=90?v.torque==0:v.torque*dir<0));
   }
   stop.assist=0;assert(!wtMix(&filter,300,(WTControl){0},&stop,dir,600,600,0,cap*.01f,0).torque);
  }
 }
 wt.t300Arc=0;
 puts("PASS T300 arcade steering, signed soft stops, 5-100 percent caps, no assist and default 1080");
 current=draft=defaults;draft.output=(WTControl){.method=1,.rotation=7,.minimum=4};
 draft.force=6;opened=0;connected=1;simulatedSteer=12000;split_id=0;
 page=WHEEL_TUNE;row=6;wrongDevice=0;
 for(int n=10;n<=30;n+=5){
  wtTuneControl(0,0,1);assert(page==WHEEL_TUNE&&wtRaceCap(w)==n&&!wtHighAccepted(w));
 }
 for(int reason=0;reason<8;reason++){
  wtTuneControl(0,0,1);assert(page==WHEEL_RISK&&!row&&wtRisk.to==35);
  row=reason!=0;
  now+=reason==1?900:1100;
  if(reason==3)wheelCut.value=1;
  if(reason==4)wrongDevice=1;
  if(reason==5)w->binding++;
  if(reason==6)foreground=0;
  if(reason==7)wtProfileSlot++;
  wtTuneControl(reason==2,1,0);
  assert(page==WHEEL_TUNE&&row==6&&wtRaceCap(w)==30&&!wtHighAccepted(w));
  wheelCut.value=wrongDevice=0;foreground=1;
  if(reason==7)wtProfileSlot--;
 }
 w->model=WT_LINK;wtTuneControl(0,0,1);assert(page==WHEEL_TUNE&&wtRaceCap(w)==5);
 w->model=300;wt.gain=0;wtTuneControl(0,0,1);assert(page==WHEEL_TUNE&&!wtRaceCap(w));wt.gain=5;
 for(int n=35;n<=100;n+=5){
  wtTuneControl(0,0,1);
  if(n==35){assert(page==WHEEL_RISK&&!row);now+=1100;row=1;wtTuneControl(0,1,0);}
  assert(page==WHEEL_TUNE&&row==6&&wt.gain==5&&wtRaceCap(w)==n&&wtHighAccepted(w));
 }
 wtTuneControl(0,0,1);assert(page==WHEEL_TUNE&&wtRaceCap(w)==100);
 for(int n=95;n>=5;n-=5){wtTuneControl(0,0,-1);assert(wtRaceCap(w)==n);}
 assert(!w->raceLimit);
 page=WHEEL_BASIC;row=FF_STRENGTH;
 wtTuneControl(0,0,-1);assert(!wtRaceCap(w)&&wt.gain==5);
 foreground=0;wtTuneControl(0,0,1);assert(!wtRaceCap(w));foreground=1;
 for(int n=5;n<=100;n+=5){
   wtTuneControl(0,0,1);assert(page==WHEEL_BASIC&&row==FF_STRENGTH&&wtRaceCap(w)==n);
 }
 w->binding++;wtChangeRaceCap(w,30);wtTuneControl(0,0,1);
 assert(page==WHEEL_RISK&&!wtHighAccepted(w));wtTuneControl(1,0,0);
 puts("PASS Race limits: one warning above 30%, recross, fresh binding, F8, wrong device and Link");
 for(int i=1;i<=3;i++){
  row=i+1;for(int n=0;n<15;n++)wtTuneControl(0,0,1);assert(draft.trim[i-1]==10);
  for(int n=0;n<30;n++)wtTuneControl(0,0,-1);
  assert(draft.trim[i-1]==-10&&!current.trim[i-1]);
  draft.trim[i-1]=0;
 }
 for(int m=0;m<4;m++){
  wtShowDriver=m&1;wtShowPreset=m>>1;
  draft.wheel=FEEL_PHYSICS;row=FF_MODE;
  for(int n=0;n<4;n++){
   int enhanced=draft.wheel==FEEL_PHYSICS;
   int count=wtActions(NULL);
   assert(count==8+enhanced+wtShowDriver+wtShowPreset);
   assert(wtAction(0)==FF_MODE&&wtAction(1)==FF_STRENGTH);
   assert(wtAction(count-2)==FF_RESET&&wtAction(count-1)==FF_APPLY);
   if(wtShowPreset)assert(wtAction(count-3)==FF_SPIKE);
   assert(wtAction(5+enhanced)==FF_IMPACT);
   if(wtShowDriver)assert(wtAction(6+enhanced)==FF_DRIVER);
   assert((wtAction(5)==FF_TYRES)==enhanced);
   wtTuneControl(0,n>1,n>1?0:n?1:-1);
   assert(page==WHEEL_BASIC&&draft.wheel==(enhanced?FEEL_ORIGINAL:FEEL_PHYSICS));
  }
 }
 for(int mode=0;mode<2;mode++){
  draft.wheel=mode;row=5+(mode==FEEL_PHYSICS);draft.haptic[2]=9;
  assert(wtAction(row)==FF_IMPACT);
  for(int n=0;n<12;n++)wtTuneControl(0,0,-1);
  assert(!draft.haptic[2]);
  for(int n=0;n<12;n++)wtTuneControl(0,0,1);
  assert(draft.haptic[2]==10);
 }
 row=5;draft.wheel=1;draft.tyreFeel=0;wtTuneControl(0,0,1);assert(!draft.tyreFeel);
 draft.wheel=0;for(int n=0;n<6;n++)wtTuneControl(0,0,1);assert(draft.tyreFeel==4);
 for(int n=0;n<6;n++)wtTuneControl(0,0,-1);assert(!draft.tyreFeel);
 puts("PASS Single feedback page / Original and Enhanced / R12 / single and split");
 w->raceLimit=0;
 assert(wtRaceCap(w)==5);
 WheelFrame mix={.force=6,.vibration=7,.haptic={7,6,9,5,5},.race=1,.method=1,.car={.speed=160,.left=GROUND_KERB}};
 memset(&feel,0,sizeof feel);
 WheelForces stockMix=raceForces(&mix,now,.01f,NULL);
 mix.trim[0]=-10;WheelForces straight=raceForces(&mix,now,.01f,NULL);
 assert(stockMix.spring>0&&straight.spring==0&&straight.sine==stockMix.sine);
 mix.steering=.25f;WheelForces corner=raceForces(&mix,now,.01f,NULL);
 assert(corner.spring==stockMix.spring);
 mix.trim[1]=-10;assert(!raceForces(&mix,now,.01f,NULL).spring);
 mix.trim[1]=0;mix.trim[2]=-10;WheelForces quiet=raceForces(&mix,now,.01f,NULL);
 assert(quiet.spring==corner.spring&&!quiet.sine&&corner.sine>0);
 for(int dir=-1;dir<=1;dir+=2){
  WheelFrame turn={.race=1,.force=6,.vibration=7,.haptic={7,6,9,5,5},.method=1,
    .steering=dir*.09f,.car={.speed=155,.left=0x400,.right=0x400,.slide=dir*2.f}};
  memset(&feel,0,sizeof feel);
  WheelForces base=raceForces(&turn,now,.01f,NULL);
  turn.trim[1]=5;turn.tyreFeel=2;WheelForces firm={0};
  for(int j=0;j<100;j++)firm=raceForces(&turn,now+j*10,.01f,NULL);
  assert(firm.tyre>.10f&&firm.spring>1.4f*base.spring&&firm.sine==base.sine);
  WTControl opt={.method=WT_ENHANCED,.rotation=270};
  WTFilter temp={0};
  WTMix a=wtMix(&temp,300,opt,&base,turn.steering,now,now,0,.2f,0);
  WTMix b=wtMix(&temp,300,opt,&firm,turn.steering,now,now,0,.2f,0);
  WTMix c=wtMix(&temp,300,opt,&firm,turn.steering,now,now,0,.25f,0);
  assert(b.torque*dir<a.torque*dir&&a.torque*dir<0&&a.wave==b.wave);
  assert(fabsf(c.torque-1.25f*b.torque)<.00001f);
  printf("WT15 T300 simulated 270 deg / steering %.2f / stock20 %.3f tuned20 %.3f tuned25 %.3f / road %.3f %.3f\n",turn.steering,a.torque,b.torque,c.torque,a.wave,b.wave);
  turn.car.wall=1;assert(!raceForces(&turn,now+1100,.01f,NULL).tyre);
  turn.car.wall=0;turn.steering=0;assert(wtBend(&turn)==1.f);
 }
 WTFilter filter={0};WheelForces loud={.race=1,.constant=.9f,.sine=.7f,.period=30};
 for(int cap=0;cap<=100;cap+=5)for(int sw=0;sw<=1;sw++)for(int i=0;i<100;i++){
   WTMix r=wtMix(&filter,300,draft.output,&loud,0,now,now,0,.01f*cap,sw);
   assert(fabsf(r.torque)+r.wave<=cap*.01f+.00001f);
   assert(!cap||r.limited);now+=5;
 }
 assert(!wtMix(&filter,300,draft.output,&loud,0,now,now,0,1.01f,0).torque);
 assert(wtIdentify(0,0,"logitech G-923 wheel")==923&&!wtOutputModel(0,0,"logitech G-923 wheel"));
 assert(!wtIdentify(0,0,"Logitech G2900")&&!wtOutputModel(0x044f,0xff,"T300"));
 assert(!wtIdentify(0x346e,5,"MOZA R3 Button Box"));
 puts("PASS WT15 Basic, focus, mute, 100%, isolated channels, clipping and ID rules");
 page=WHEEL_TUNE;row=0;
 wtTuneControl(0,1,0);assert(page==WHEEL_GUIDE&&!guide.step&&!opened);
 wtTuneControl(0,1,0);assert(!guide.step);
 simulatedSteer=0;wtTuneControl(0,1,0);assert(guide.step==1);
 simulatedSteer=-21845;wtTuneControl(0,1,0);assert(guide.step==2);
 simulatedSteer=21845;wtTuneControl(0,1,0);assert(guide.step==3&&!opened&&draft.output.rotation==2&&draft.output.minimum==1&&draft.output.curve==2);
 wtTuneControl(0,0,1);assert(!opened&&draft.output.minimum==2);
 row=1;wtTuneControl(0,1,0);assert(!opened);
 simulatedSteer=2600;wt.gain=0;wtTuneControl(0,1,0);assert(!opened);
 wt.gain=5;wheelCut.value=1;wtTuneControl(0,1,0);assert(!opened);wheelCut.value=0;
 wtTuneControl(0,1,0);assert(w->testing&&w->testPower<=.05f);
 wtTuneControl(1,0,0);assert(page==WHEEL_TUNE&&!w->testing&&draft.output.rotation==7&&draft.output.minimum==4);
 wtTuneControl(0,1,0);wtGuideSample(0,1,300);wtGuideSample(-.3f,1,300);wtGuideSample(.3f,1,300);
 row=2;wtTuneControl(0,1,0);assert(page==WHEEL_TUNE&&draft.output.rotation==600&&current.output.rotation!=600);
 for(row=1;row<=4;row++)wtTuneControl(0,0,1);
 assert(draft.output.curve==3&&draft.output.adaptive&&draft.output.damping==1&&draft.output.stop==1);
 row=5;wtTuneControl(0,1,0);wtTuneControl(0,1,0);assert(page==WHEEL_GRAPH&&wtHud);
 wtTuneControl(1,0,0);wtTuneControl(1,0,0);assert(page==WHEEL_LAB&&row==12);
 for(int i=0;i<200;i++)wtPlot(w,25*i,i,-i,0,0);
 wtPlot(w,4990,0,0,.03f,1);
 WTTrace t=wtSnapshot(0);assert(t.count==160&&wtHistory(&t,0).axis==40&&wtHistory(&t,159).axis==199&&wtHistory(&t,159).limit&&wtHistory(&t,159).road==.03f);
 int clipped=0;w->trace=(WTTrace){0};
 wtPlot(w,100,.42f,0,.01f,0);wtPlot(w,105,0,0,.30f,1);wtPlot(w,130,.05f,0,0,0);
 assert(fabsf(wtGraphPeak(&w->trace,&clipped)-.43f)<.00001f&&clipped==1);
 puts("PASS WT11: guide, explicit preview, cancellation, draft, graph controls and history wrap");
 w=native(1);WTNative *di=&w->native;di->continuous=1;di->renewMs=50;
 for(unsigned i=0;i<1000;i+=5)assert(wtDIWrite(di,.02f,5,0xffffff00u+i));
 assert(di->starts==20&&!di->updates&&written==-200);
 assert(wtDIWrite(di,-.02f,5,0xffffff00u+996)&&di->updates==1&&written==200);
 refuse=1;assert(wtDIWrite(di,.03f,5,0xffffff00u+997)&&!di->continuous&&di->starts==21);refuse=0;
 assert(wtDIWrite(di,0,5,0xffffff00u+998)&&!written&&!di->running);
 puts("PASS WT11: 200 constant ticks / 20 finite starts, dynamic write, timer wrap, fallback and stop");
 for(int c=0;c<=3;c++){
  float last=0;
  for(int i=0;i<=1000;i++){float y=wtShape(i*.001f,c);assert(y>=last&&y<=1);last=y;}
 }
 assert(wtShape(.25f,1)>wtShape(.25f,2)&&wtShape(.25f,2)>wtShape(.25f,3));
 assert(!wtAdaptiveFloor(0,0,1)&&wtAdaptiveFloor(6,0,1)>wtAdaptiveFloor(6,1,1));
 assert(!wtEndStop(.8f,3)&&wtEndStop(1,3)<wtEndStop(.95f,3)&&wtEndStop(-1,3)>0);
 wt.damper=wt.spring=100;
 WheelForces in={.race=1,.assist=1,.pace=1,.damper=.25f,.period=40};
 WTFilter f={0};o=(WTControl){.method=2,.stop=3,.damping=3};
 WTMix v=wtMix(&f,300,o,&in,0,0,0,1,.05f,0);assert(!v.torque);
 WTFilter base=f;
 float fast=wtMix(&f,300,o,&in,.01f,10,10,1,.05f,0).axis;
 float slow=wtMix(&base,300,(WTControl){0},&in,.01f,10,10,1,.05f,0).axis;
 assert(fast<slow&&slow<0);
 in.damper=0;assert(wtMix(&f,300,o,&in,1,20,20,1,.05f,0).axis<0);
 in.assist=0;assert(!wtMix(&f,300,o,&in,1,30,30,1,.05f,0).axis);
 WheelFrame frame={.race=1,.force=6,.tyreFeel=4,.steering=.25f,.car={.speed=200,.left=2,.right=2}};
 memset(&feel,0,sizeof feel);float load=0,slip=0;
 for(int i=0;i<80;i++)load=wtTyreCue(&frame,.01f,2,0);
 for(int i=0;i<80;i++)slip=wtTyreCue(&frame,.01f,9,0);
 assert(load>.45f&&slip<-.50f);frame.source=FEEL_ORIGINAL;assert(!wtTyreCue(&frame,.01f,2,0));
 puts("PASS WT11: response curves, adaptive floor, speed damping, soft stop, tyre loading and release");
}
/* Separate processes guard against a false positive from static state. */
static void wtRestart(const char *scenario){
 Wheel *w=reset(WT_R12,20,0);
 wtActive=1;connected=1;wtProfileSlot=1;wtEntry=1;w->binding=1;
 strcpy(wtGuid,"1234567890abcdef1234567890abcdef");
 assert(wtRaceCap(w)==20);
 int preset=!strcmp(scenario,"preset");
 assert(wtOffer(0,preset)&&page==WHEEL_RISK&&row==0&&wtRisk.to==70);
 assert(wtRaceCap(w)==20&&wtRisk.kind==(preset?WT_SPIKE:WT_RESTORE));
 int decline=!strcmp(scenario,"decline");
 now+=1100;row=!decline;wtTuneControl(0,1,0);
 assert(page==HOME&&wtRaceCap(w)==(decline?20:70)&&wtReadRace(WT_R12)==70);
 assert(!wtOffer(0,0));
 printf("PASS WT16 R12 across processes / %s / active %d%% / remembered 70%%\n",scenario,wtRaceCap(w));
}
static void rc9WheelTests(void){
 reset(WT_EVO_MAX,5,1);
 wtShowArc=1;wtShowPreset=0;wtShowDriver=1;page=WHEEL_BASIC;draft=defaults;
 row=0;while(row<wtActions(NULL)&&wtAction(row)!=FF_ARC)row++;
 assert(wtAction(row)==FF_ARC);draft.output.rotation=0;
 wtTuneControl(0,1,0);wtTuneControl(0,1,0);assert(wtDegrees(WT_EVO_MAX,draft.output)==270);
 wtShowArc=0;
 WheelForces in={.race=1,.assist=1,.spring=.6f,.saturation=.9f,.pace=1};
 WTControl o={.method=WT_DIRECT,.rotation=2};
 for(int d=-100;d<=100;d++){
   WTFilter f={0};float pos=d*.01f;
   WTMix r=wtMix(&f,WT_EVO_MAX,o,&in,pos,10,10,0,.05f,1);
   assert(fabsf(r.torque)<=.050001f&&(!d?!r.torque:r.torque*d<0));
   assert(!wtMix(&f,WT_EVO_MAX,o,&in,pos,20,20,0,0,1).torque);
 }
 WheelFrame s={.r3Load=1,.race=1,.source=FEEL_PHYSICS,.car={.speed=145,.slide=25}};
 s.trim[0]=-10;assert(wtBend(&s)==1.f);s.car.slide=0;assert(!wtBend(&s));
 s.trim[1]=-10;s.car.slide=30;assert(!wtBend(&s));
 puts("PASS EVO rotation, zero and 5 percent ceiling, R3 drift through centre");
}
static void rc8WheelTests(void){
 assert(wtDIPairModel(0x3670,0x501)&&!wtDIPairModel(0x3670,0x502));
 assert(wtIdentify(0x3670,0x501,NULL)==WT_EVO_MAX&&!wtOutputModel(0x3670,0x501,NULL));
 assert(!wtIdentify(0x3670,0x502,"Alpha EVO Max")&&wtNewMethod(WT_EVO_MAX)==WT_DIRECT);
 assert(wtMethodFor(WT_EVO_MAX,WT_CLASSIC)==WT_DIRECT&&wtCurveFor(WT_EVO_MAX)==3);
 Wheel *w=native(1);w->model=WT_EVO_MAX;w->raceLimit=100;wt.gain=5;
 assert(wtRaceCap(w)==5);wt.gain=20;assert(!wtRaceCap(w));wt.gain=5;
 axisValue=0;
 assert(wtNativeSend(w,.2f,1100,0,5,1,1100)&&abs(written)==500);
 assert(!wtNativeSend(w,.2f,1200,0,20,1,1200)&&!written);
 for(int dir=-1;dir<=1;dir+=2){
  float v[3]={0};WTWall a={0};
  for(int i=0;i<2400;i++)wtWallStep(&a,1,i%55==10,dir+1,v,20);
  assert(a.hits==1);
  wtWallStep(&a,1,1,1-dir,v,20);assert(a.hits==2);
  for(int i=0;i<10;i++)wtWallStep(&a,1,0,1-dir,v,20);
  v[0]=.05f;wtWallStep(&a,1,1,1-dir,v,20);assert(a.hits==3);
  for(int i=0;i<75;i++)wtWallStep(&a,1,0,1-dir,v,20);
  wtWallStep(&a,1,1,1-dir,v,20);assert(a.hits==4);
  for(int trim=-10;trim<=0;trim+=5)for(int slide=10;slide<=40;slide+=30){
   float base=0;
   for(int level=0;level<=5;level++){
    /* Last pass replays the previous generic response for comparison. */
    WheelFrame s={.race=1,.force=10,.vibration=5,.haptic={7,6,9,5,0},.method=WT_ENHANCED,
     .tyreFeel=level==5?3:level,.cslDrift=level!=5,.trim={trim},.steering=slide==10?dir*.12f:0,
     .car={.speed=170,.left=0x400,.right=0x400,.slide=dir*slide}};
    memset(&feel,0,sizeof feel);feel.slide=feel.lastSlide=s.car.slide;
    wtDefaults(&wt,WT_FANATEC);wt.gain=5;WTFilter f={0};WTMix r={0};
    WTControl o={.method=WT_ENHANCED,.rotation=270,.returnGain=0};
    for(int j=0;j<200;j++){
     WheelForces in=raceForces(&s,1000+5*j,.005f,NULL);in.race=1;
     r=wtMix(&f,WT_FANATEC,o,&in,s.steering,1000+5*j,1000+5*j,wheelTune(WT_FANATEC,0),1.f,0);
     assert(isfinite(r.axis)&&fabsf(r.axis)+r.wave<=1.00001f);
    }
    if(!level)base=fabsf(r.centering);
    if(level==5&&slide==40){
     if(trim>-10)assert(fabsf(r.centering)<base);
     if(dir==1)printf("Previous Strong at 40 deg, centre %d%%: %.4f\n",100+10*trim,fabsf(r.centering));
     continue;
    }
    if(slide==40){
     assert(fabsf(fabsf(r.centering)-base)<.00001f);
     if(trim==-10)assert(!base);else assert(r.centering*dir<0);
     if(dir==1&&level==3)printf("CSL DD at 40 deg, centre %d%%: Off %.4f Strong %.4f\n",100+10*trim,base,fabsf(r.centering));
    }else if(level)assert(fabsf(r.centering)<base);
   }
  }
 }
 puts("PASS RC8 EVO game limits, 40 s intermittent scrape, recontacts, CSL DD breakaway and drift");
}
static void wt21Tests(void){
 assert(wtOutputModel(0x044f,0xb689,NULL)==WT_TSPC);
 assert(!wtOutputModel(0x044f,0xb689,"TS-PC shifter")&&!wtOutputModel(0x044f,0xb65d,"TS-PC Racer"));
 assert(!wtOutputModel(0x044f,0xb690,"TS-PC Racer")&&!wtOutputModel(0x046d,0xb689,NULL));
 assert(wtCurveFor(WT_TSPC)==2&&wtNewMethod(WT_TSPC)==WT_ENHANCED);
 assert(wheelUseX(0x044f,0xb689,1)&&!wheelUseX(0x044f,0xb689,2));
 for(int d=-1;d<=1;d+=2){
  for(int fault=0;fault<5;fault++){
   Wheel *w=native(1);w->model=WT_LINK;wt.steerDead=0;
   now=0xfffffff0u;axisValue=d*10780;
   assert(wtNativeSend(w,.2f,now,d*.329f,5,1,now)&&abs(written)==500);
   axisValue=d*17563;now+=16;
   for(int j=0;j<=48;j+=8){
    assert(!wtNativeSend(w,.2f,now+j,d*.329f,5,1,now+j-16)&&!written&&!wheelCut.value);
   }
   assert(!acquires);
   if(fault){
    if(fault==1)axisValue=-axisValue;
    if(fault==2)axisValue=0;
    now+=fault==3?100:52;
    assert(!wtNativeSend(w,.2f,now,d*.329f,5,1,now-(fault==4?40:0)));
    assert(wheelCut.value&&!written&&!acquires);
   }else{
    now+=56;
    assert(!wtNativeSend(w,.2f,now,d*.536f,5,1,now)&&!written);
    assert(!wtNativeSend(w,.2f,now+5,d*.536f,5,1,now)&&!written);
    assert(wtNativeSend(w,.2f,now+10,d*.536f,5,1,now+10)&&abs(written)==500&&!acquires);
   }
   wtHalt(w);
  }
  reset(WT_R3,5,1);
  WheelFrame s={.method=WT_ENHANCED,.source=FEEL_PHYSICS,.race=1,.force=defaults.force,
     .steering=d*.08f,.r3Load=1,.vibration=defaults.vibration,.car={.speed=150,.gear=2}};
  memcpy(s.haptic,defaults.haptic,sizeof(s.haptic));
  s.trim[1]=-10;assert(!wtBend(&s));s.car.speed=0;assert(wtBend(&s)>.99f);
  s.trim[1]=0;s.car.speed=150;s.car.slide=d*24;s.tyreFeel=2;
  memset(&feel,0,sizeof feel);feel.gear=2;feel.slide=feel.lastSlide=s.car.slide;
  WheelForces drift={0};
  for(int j=0;j<100;j++)drift=raceForces(&s,1000+j*5,.005f,NULL);
  assert(drift.tyre<0&&drift.spring>.7f&&drift.centre*d<-.24f);
  s.tyreFeel=0;WheelForces plain=raceForces(&s,1500,.005f,NULL);
  assert(!plain.tyre&&plain.centre==drift.centre&&plain.spring==drift.spring);
  memset(&feel,0,sizeof feel);feel.gear=2;s.car.slide=0;s.car.walls=0;s.car.wallSide=d;s.haptic[2]=0;
  WheelForces flat=raceForces(&s,1505,.005f,NULL);
  s.car.walls=1;
  WheelForces muted=raceForces(&s,1510,.005f,NULL);
  assert(!muted.constant&&!muted.contact&&flat.sine>0&&muted.sine==flat.sine);
  BoardFeel b={.page=2,.knock=.4f,.sine=.15f};s.source=FEEL_ORIGINAL;s.r3Load=0;
  assert(!boardForces(&s,&b).constant&&boardForces(&s,&b).sine==.15f);
  s.haptic[2]=defaults.haptic[2];assert(boardForces(&s,&b).constant<0);
  Wheel *w=reset(300,5,1);w->control.method=WT_ENHANCED;wt.t300Arc=1080;
  s.seat[1]=-1;s.steering=d;s.at=now;s.since=now-500;
  mockBoard=(BoardFeel){.page=-1,.torque=-d,.sine=.8f,.period=40};
  wheelStep(&s,now);assert(captured[0].constant.level*d>0);
  mockBoard=(BoardFeel){.page=-1};
  for(int j=95;j<=100;j++)for(int cap=5;cap<=100;cap+=5){
   WheelForces force={.race=1,.assist=1,.constant=d,.sine=.7f,.period=40,.damper=1};
   WTFilter filter={0};float pos=j*.01f*d;
   WTMix v=wtMix(&filter,300,w->control,&force,pos,now,now,0,.01f*cap,0);
   assert(v.axis*d<0&&v.axis*d+v.wave<=.00001f&&fabsf(v.axis)+v.wave<=cap*.01f+.00001f);
  }
  wt.t300Arc=0;
 }
 puts("PASS WT21 TS-PC ID, Link lag and faults, R3 corner, drift and impacts, T300 outward torque and sine");
}
static void wt20Tests(void){
 WheelFrame s={.method=WT_ENHANCED,.source=FEEL_PHYSICS,.race=1,.force=defaults.force,
   .vibration=defaults.vibration,.car={.speed=160,.left=0x400,.right=0x400,.gear=2}};
 memcpy(s.haptic,defaults.haptic,sizeof(s.haptic));
 for(int d=-1;d<=1;d+=2){
  reset(WT_R3,5,1);s.steering=d*.12f;
  memset(&feel,0,sizeof feel);feel.gear=2;
  s.r3Load=0;WheelForces base=raceForces(&s,1000,.005f,NULL);base.race=1;
  s.r3Load=1;WheelForces firm=raceForces(&s,1005,.005f,NULL);firm.race=1;
  assert(fabsf(firm.spring-1.10f*base.spring)<.00001f&&firm.sine==base.sine&&firm.constant==base.constant);
  WTControl o={.method=WT_ENHANCED,.rotation=270};WTFilter filter={0};
  WTMix before=wtMix(&filter,WT_R3,o,&base,s.steering,1000,1000,0,.5f,0);
  WTMix after=wtMix(&filter,WT_R3,o,&firm,s.steering,1005,1005,0,.5f,0);
  assert(d*after.axis<d*before.axis&&after.wave==before.wave&&fabsf(after.axis)+after.wave<=.50001f);
  if(d==1)printf("WT21 R3 simulated, 270 deg, 12%% input, 50%% limit: %.3f%% -> %.3f%%\n",100*fabsf(before.axis),100*fabsf(after.axis));
  for(int n=0;n<8;n++){
   WheelFrame q=s;
   if(!n)q.car.speed=40;
   if(n==1)q.car.wall=1;
   if(n==2)q.car.slide=12;
   if(n==3)q.car.left=GROUND_KERB;
   if(n==4)q.steering=0;
   if(n==5)q.trim[1]=-10;
   if(n==6)q.source=FEEL_ORIGINAL;
   if(n==7)q.race=0;
   assert(wtBaseBend(&q)==wtBend(&q));
  }
  s.r3Load=0;
  int models[]={WT_R3,WT_LINK,WT_R12,WT_RS50,WT_KD3,WT_FANATEC,300,920,923};
  for(int j=0;j<9;j++)for(int level=0;level<=4;level++){
   int model=models[j];reset(model,5,1);
   WheelFrame q=s;q.tyreFeel=level;q.car.slide=45*d;
   memset(&feel,0,sizeof feel);feel.slide=feel.lastSlide=q.car.slide;feel.gear=2;
   WTFilter f={0};
   for(int k=0;k<=60;k++){
    q.steering=d*(.12f-.004f*k);
    WheelForces in=raceForces(&q,1200+k*5,.005f,NULL);in.race=1;
    assert(d*in.centre<-.23f);
    WTMix result=wtMix(&f,model,o,&in,q.steering,1200+k*5,1200+k*5,0,.05f,0);
    assert(result.centering*d<0&&fabsf(result.axis)+result.wave<=.05001f);
   }
  }
  WheelFrame q=s;q.source=FEEL_ORIGINAL;q.at=1000;q.since=100;
  WheelFrame old=q;q.car.walls=1;q.car.wallSide=d;
  BoardFeel b={.page=5,.knock=.35f*d};
  assert(boardForces(&q,&b).constant*d<0);
  wtContactFrame(&q,&old);assert(boardForces(&q,&b).constant*d>0);
  b.page=12;assert(boardForces(&q,&b).constant*d<0);b.page=5;
  old=q;q.at+=119;wtContactFrame(&q,&old);assert(q.contactSide==d);
  q.at++;wtContactFrame(&q,&old);assert(!q.contactSide);
  q.car.bumps++;q.car.bumpFlank=1;q.car.bumpSide=-d;q.at++;
  wtContactFrame(&q,&old);assert(q.contactSide==-d);
  q.since++;wtContactFrame(&q,&old);assert(!q.contactSide);
  memset(&feel,0,sizeof feel);feel.gear=2;
  q=s;q.car.walls=1;q.car.wallSide=d;
  assert(raceForces(&q,2000,.005f,NULL).constant*d>0);
  q.car.walls++;q.car.wallSide=-d;
  assert(raceForces(&q,2050,.005f,NULL).constant*d<0);
  assert(feel.impactAt==2050);
  raceForces(&q,2060,.005f,NULL);assert(feel.impactAt==2050);
  q.car.bumps++;q.car.bumpSide=d;q.car.bumpFlank=1;q.car.crash=30;
  assert(raceForces(&q,2160,.005f,NULL).constant*d>0);
 }
 /* Exercise the actual wheelStep through SDL and the mock driver as well.
    The SDL constant-force sign is opposite to the game convention. */
 for(int d=-1;d<=1;d+=2){
  Wheel *w=reset(300,5,1);w->control.method=WT_ENHANCED;
  WheelFrame q=s;q.source=FEEL_ORIGINAL;q.steering=0;
  q.seat[0]=0;q.seat[1]=-1;q.at=now;q.since=now-500;
  mockBoard=(BoardFeel){.page=3,.knock=.4f*d,.next=8};
  WheelFrame prev=q;q.car.walls=1;q.car.wallSide=d;
  wtContactFrame(&q,&prev);wheelStep(&q,now);
  assert(captured[0].constant.level*d<0&&w->on[0]);
  now+=120;wheelStep(&q,now);assert(captured[0].constant.level*d>0);
  now+=10;wheelStep(&q,now);assert(!w->on[0]);
  mockBoard=(BoardFeel){.page=-1};
  q.source=FEEL_PHYSICS;q.since=now-410;q.at=now;q.car.walls=0;
  wheelStep(&q,now);
  now+=10;q.at=now;q.car.walls=1;wheelStep(&q,now);
  assert(captured[0].constant.level*d<0&&w->on[0]);
  now+=50;q.at=now;q.car.walls=2;q.car.wallSide=-d;wheelStep(&q,now);
  assert(captured[0].constant.level*d>0);
  now+=10;q.at=q.since=now;wheelStep(&q,now);assert(!w->on[0]);
 }
 puts("PASS WT20 driver output, both walls and modes, sustained scrape, stale frame and restart");
 puts("PASS WT20 R3 load, countersteer through centre on nine models, Original and Enhanced contact sequence");
 for(int fault=0;fault<8;fault++){
  Wheel *w=native(1);w->model=WT_LINK;w->raceLimit=100;assert(wtRaceCap(w)==5);
  now=0xfffffff0u;
  if(fault!=6){axisValue=6500;assert(wtNativeSend(w,.2f,now,.2f,5,1,now)&&abs(written)==500);}
  axisValue=0;now+=5;
  assert(!wtNativeSend(w,.2f,now,.2f,5,1,now)&&!written&&w->waitingAxis);
  axisValue=6500;now+=8;
  assert(!wtNativeSend(w,.2f,now,.2f,5,1,now)&&w->waitingAxis==2&&!written);
  assert(!wtNativeSend(w,.2f,now+1,.2f,5,1,now)&&!written);
  if(fault==1)now+=32;
  if(fault==2)lost=1;
  if(fault==3)axisValue=-6400;
  if(fault==4){wtHalt(w);assert(!w->waitingAxis&&!written);continue;}
  now+=9;
  int ok=wtNativeSend(w,.2f,now,.2f,fault==7?20:5,fault!=5,now);
  if(fault==3){
   assert(!ok&&!written&&w->waitingAxis==1);
   now+=25;assert(!wtNativeSend(w,.2f,now,.2f,5,1,now));
  }
  if(!fault||fault==6)assert(ok&&abs(written)==500&&!w->waitingAxis);
  else assert(!ok&&!written&&wheelCut.value);
  assert(!acquires);wtHalt(w);
 }
 puts("PASS WT20 Link 5% hard ceiling, two fresh samples, initial zero, rollover, dropout, reversal, timeout and pause");
}
int main(int argc,char **argv){
    if(argc==2){wtRestart(argv[1]);return 0;}
    roadTests();transitionTests();wt11Tests();
    wt16Tests();tyreTests();boostTests();directDriveTests();softwareTests();centringTests();kerbTests();comparisonTests();
    outputTests();
    playback();
    wt20Tests();wt21Tests();rc8WheelTests();rc9WheelTests();
    int models[]={300,29,920,923,WT_R12,WT_RS50,WT_R3,WT_TSPC},gains[]={0,5,10,20};
    int terrain[]={0,GROUND_ROUGH,GROUND_KERB,GROUND_EDGE};
    assert(wtIdentify(0x044f,0xb66e,NULL)==300);
    assert(wtIdentify(0x046d,0xc266,NULL)==923);
    assert(wtIdentify(0x046d,0xc262,NULL)==920);
    assert(wtIdentify(0x046d,0xc24f,NULL)==29);
    assert(wtIdentify(0x346e,6,NULL)==WT_R12&&wtIdentify(0x346e,0x16,NULL)==WT_R12);
    assert(wtIdentify(0x346e,1,"MOZA CRP2")==0&&wtIdentify(0x346e,0x11,NULL)==0);
    assert(wtIdentify(0x346e,4,NULL)==5&&wtIdentify(0x346e,5,NULL)==3&&wtIdentify(0x346e,2,NULL)==9);
    assert(wtIdentify(0x346e,0xff,"MOZA Racing R12 V2")==WT_R12);
    assert(wtIdentify(0x346e,0xff,"MOZA R120")==0);
    assert(wtIdentify(0x0000,6,"R12")==0);
    int trials=0;
    int noSat[4]={0}; double maxExtra[4]={0};
    static Request base[sizeof models/sizeof *models][4][9][4][7][2][3][4];
    for(raceReturn=0;raceReturn<7;raceReturn++)
    for(raceBoost=0;raceBoost<=4;raceBoost++)
    for(int m=0;m<(int)(sizeof models/sizeof *models);m++)for(int g=0;g<4;g++)for(int mode=0;mode<4;mode++)
    for(int speed=0;speed<=320;speed+=40)for(int t=0;t<4;t++)
    for(int slide=-45;slide<=45;slide+=15)for(int hit=0;hit<=1;hit++)
    for(int fade=0;fade<=100;fade+=50)for(int j=0;j<4;j++){
        Request v=run(models[m],gains[g],mode,j==0?0:j==1?10:defaults.force,
            j==2?0:j==1?10:defaults.vibration,speed,terrain[t],slide,hit,fade);
        Request *b=&base[m][g][speed/40][t][(slide+45)/15][hit][fade/50][j];
        if(!mode)*b=v;
        if(mode){
            assert(v.push==b->push && v.damping==b->damping);
            if(!t||hit)assert(v.shake==b->shake);
            assert(v.shake>=b->shake && v.sat<=b->sat);
            assert(v.centre==b->centre);
        }
        // Upper-bound scenario only: full excursion away from the drift
        // centre on a hypothetical driver ignoring condition saturation.
        double envelope=v.push+v.damping+v.shake+v.coeff*(1.+abs(v.centre)/10000.);
        double extra=envelope-gains[g]*100.;
        if(extra>1.e-8){++noSat[mode];if(extra>maxExtra[mode])maxExtra[mode]=extra;}
        assert(extra<=1.e-8);
        ++trials;
    }
    raceBoost=raceReturn=0;
    printf("Passed %d combinations. Profile 0 = Classic, 1 = spring, 2 = road, 3 = both.\n",trials);
    for(int i=0;i<4;i++)printf("No-saturation bound, mode %d: %d / %d exceed, max +%.4f pct points\n",
                               i,noSat[i],trials/4,maxExtra[i]*.01);
    printf("model %% B lock  slope    cap    15deg  flat   rough  kerb (nominal percent)\n");
    for(int m=0;m<(int)(sizeof models/sizeof *models);m++)for(int g=1;g<4;g++)for(int mode=0;mode<4;mode++)
        printTrial(models[m],gains[g],mode,m==0?1080:900);
    return 0;
}
"""

with tempfile.TemporaryDirectory(prefix="sdx-check-") as work:
    src = Path(work) / "check.c"
    exe = Path(work) / "check.exe"
    src.write_text(c, encoding="utf-8")
    subprocess.run([os.environ.get("SDX_GCC","gcc"), "-std=c11", "-O2",
                    "-Werror=implicit-function-declaration", "-o", exe, src, "-I",runtime, "-ldinput8", "-ldxguid", "-luuid", "-lm"],
                   check=True, cwd=work)
    for action in ('preset','decline','restore'):
        subprocess.run([exe,action], check=True, cwd=work,timeout=10)
    subprocess.run([exe], check=True, cwd=work)
