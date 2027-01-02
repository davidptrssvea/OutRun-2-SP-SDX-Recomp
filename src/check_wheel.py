"""Exercise Wheel Test 09 against mock SDL and DirectInput devices. Requires GCC and SDL2 headers.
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
typedef struct { int page; float level,knock; } BoardFeel;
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
c += cut(inputs, "enum { WT_AXES", "static int wtModel(")
c += cut(inputs, "static int wtScale(", "static int wtPedal(")
c += cut(config, "enum { OR_TEST", "enum {HOME")
c += cut(config, "static const ORSettings defaults", "static void coastPreset")
c += cut(wheel, "enum {W_CONSTANT", "static int wtForeground")
c += cut(wheel, "static int wtPower(", "static void wheelClose")
c += cut(wheel, "static int wheelUseX(", "static void wheelOpenAs(")
c += cut(wheel, "static void wtHalt(Wheel *w){", "static WheelForces menuForces(")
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
static int written,writeFail,motorStops,readStatus,stopFail;
static HRESULT WINAPI sendDI(IDirectInputEffect *x,LPCDIEFFECT p,DWORD flags){
 assert(flags==(DIEP_TYPESPECIFICPARAMS|DIEP_START));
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
static IDirectInputDevice8WVtbl deviceOps={.Poll=pollDI,.Acquire=acquireDI,.GetDeviceState=stateDI};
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
static void outputTests(void){
 WTAxes axes={0};DIDEVICEOBJECTINSTANCEW axis={.dwFlags=DIDOI_FFACTUATOR,.dwOfs=DIJOFS_X,.guidType=GUID_XAxis};
 wtDIActuator(&axis,&axes);assert(axes.count==1&&axes.x==1);
 axis.dwOfs=DIJOFS_Y;wtDIActuator(&axis,&axes);assert(axes.count==2&&axes.x==1);
 WTMatch m={.product=42};DIDEVICEINSTANCEW dev={0};
 wtDIEnumerate(&dev,&m);assert(!m.matches);dev.guidProduct.Data1=42;
 wtDIEnumerate(&dev,&m);wtDIEnumerate(&dev,&m);assert(m.matches==2);
 WheelForces in={.spring=.55f,.saturation=.9f,.period=45};
 Wheel *w=native(1);
 wtMixSend(0,&in,4,.10f,now);assert(written>0&&written<=500&&w->driver==1&&readStatus==1);
 now+=10;wtMixSend(0,&in,4,-.10f,now);assert(written<0&&written>=-500&&readStatus==1);
 now+=101;wtMixSend(0,&in,4,.10f,now);assert(readStatus==2);
 wtMixSend(0,&in,4,0,now);assert(!written&&motorStops==1);
 assert(wtDIWrite(&w->native,1,5,now)&&written==-500);
 assert(wtDIWrite(&w->native,-1,20,now)&&written==2000);
 wtHalt(w);assert(!written);
 assert(!wtDIWrite(&w->native,NAN,5,now)&&!wtDIWrite(&w->native,.01f,25,now));
 writeFail=1;wtMixSend(0,&in,4,.1f,now);assert(wheelCut.value&&w->driver==-2&&!written);
 w=native(1);wtMixSend(0,&in,4,.1f,now);stopFail=1;w->native.device=NULL;wtHalt(w);
 assert(w->pending&&wheelCut.value);stopFail=0;wtRetryStops();assert(!written&&!w->pending);
 w=native(1);lost=1;wtMixSend(0,&in,4,.1f,now);assert(acquires==1&&written);
 lost=1;wtMixSend(0,&in,4,.1f,now);assert(acquires==1&&!written&&wheelCut.value);
 w=native(1);axisValue=32767;wtMixSend(0,&in,4,-.1f,now);assert(!written&&wheelCut.value);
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
 for(int i=0;i<2;i++){
  int model=i?WT_RS50:WT_R12;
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
static void comparisonTests(void){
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
 assert(wtOutputModel(0x046d,0xc276,NULL)==WT_RS50);
 assert(wtOutputModel(0x046d,0xc272,"Logitech RS50 Base")==WT_RS50);
 assert(!wtOutputModel(0x046d,0xc272,"Logitech PRO Racing Wheel"));
 assert(!wtOutputModel(0x046d,0xc275,"RS50")&&!wtOutputModel(0x046d,0xc274,"RS50"));
 assert(!wtOutputModel(0x046d,0xc278,"RS Shifter")&&!wtOutputModel(0x046d,0xc273,"Racing Adapter"));
 assert(!wtOutputModel(0x046d,0xc276,"Logitech RS50 Pedals"));
 assert(!wtOutputModel(0x346e,0xff,"MOZA R12")&&wtOutputModel(0x346e,0x1c,NULL)==WT_R12);
 assert(wheelUseX(0x046d,0xc276,1)&&!wheelUseX(0x046d,0xc276,2));
 for(int k=0;k<2;k++){
  int model=k?WT_RS50:WT_R12;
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
 int count=0;int models[]={920,923,300,0,WT_R12,WT_RS50};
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
 for(int m=0;m<6;m++)for(int method=1;method<=2;method++)for(int g=5;g<=20;g*=2){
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
 for(int side=-1;side<=1;side++){
  memset(&feel,0,sizeof(feel));s.steering=.2f*side;s.car.wall=1;
  WheelForces impact=raceForces(&s,1000,.01f,NULL);
  if(side)assert(impact.constant*side<0);else assert(!impact.constant);
  assert(impact.sine>flat);assert(raceForces(&s,1600,.01f,NULL).sine==flat);
 }
 printf("PASS: %d software mixes, %d setups, kerbs, impact direction and decay\n",cases,count);
}
int main(void){
    boostTests();directDriveTests();softwareTests();centringTests();kerbTests();comparisonTests();
    outputTests();
    playback();
    int models[]={300,29,920,923,WT_R12,WT_RS50},gains[]={0,5,10,20};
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
    static Request base[6][4][9][4][7][2][3][4];
    for(raceReturn=0;raceReturn<7;raceReturn++)
    for(raceBoost=0;raceBoost<=4;raceBoost++)
    for(int m=0;m<6;m++)for(int g=0;g<4;g++)for(int mode=0;mode<4;mode++)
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
    for(int m=0;m<6;m++)for(int g=1;g<4;g++)for(int mode=0;mode<4;mode++)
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
    subprocess.run([exe], check=True, cwd=work)
