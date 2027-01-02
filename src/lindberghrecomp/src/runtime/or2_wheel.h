/* Physics force feedback for steering wheels.

   The force model is adapted from Endprodukt's OutRun 2 SP SDX work in
   njz3/linuxloader (src/loader/hardware/lindbergh/outrunFfb.c, first added in
   a233e8a, tuned in 3eb035c, 5a12363, ddd7749 and 035f46d). Starting effects
   again after the wheel drops them follows their 3b4ea0d.
   https://github.com/njz3/linuxloader
   Linux Loader is licensed under CC BY-NC-SA 4.0, and this file is offered
   under the same terms: https://creativecommons.org/licenses/by-nc-sa/4.0/
   Changes: reads the car this runtime already uses for vibration, takes its
   gains from the Drivers & feedback page, and sends the effects through SDL2.
   Local Logitech test changes: calibrated opt-in, focus and emergency cutoff,
   short renewable effects, checked stops and a shared software output limit.

   Wheel feedback selects where the forces come from:
   - Physics: the player's car, as below;
   - Original: what the game sends to the cabinet's wheel boards (or2_board.h);
   - Combined: the car, with the game's kerb and impact pages on top.

   The forces from the car:
   - tyres: a centring spring growing with speed, and a damper fading with it;
   - drift: the spring's centre moves to the counter-steer;
   - road: kerbs, rough ground and road edge, with a pull to the side left by;
   - engine shake, a swing on gear changes, a kick and rattle on impacts;
   - in the menus, a notch for each move and a firmer one for a choice.

   The game thread publishes a snapshot each frame. A thread turns it into
   effects at up to 100 Hz for Classic and 200 Hz for software mixing. */
#include "or2_board.h"
#include "or2_direct.h"
enum {W_CONSTANT,W_SPRING,W_DAMPER,W_SINE,W_COUNT};
enum {GROUND_KERB=0x8014,GROUND_ROUGH=0x2000008,GROUND_EDGE=0x800,GROUND_OUT=GROUND_ROUGH|GROUND_EDGE};
/* Constant: + pushes right. Centre: -1 left .. 1 right. The rest: 0..1. */
typedef struct {float constant,spring,saturation,centre,damper,sine,period,terrain;int race;float tyre,pace,assist,position;int clipped,contact;} WheelForces;
static float unit(float v){return fminf(1,fmaxf(0,v));}
#include "or2_torque.h"
enum { WT_SAMPLES=160 };
typedef struct {float axis,centre,road;int limit;float peak;} WTPoint;
typedef struct {WTPoint sample[WT_SAMPLES];unsigned head,count;Uint32 stamp;} WTTrace;
typedef struct {
 WTTrace trace;
 WTNative native;
 int waitingAxis,linkLag;
 Uint32 mismatchAt,mismatchSample;
 WTFilter filter;
 WTControl control;
 int requested,driver,hasTrace,lastKind,needsSoftware;
 int raceLimit; /* Active override is never read directly from disk. */
 unsigned binding;
 int restoreChecked;
 int highAccepted,highProfile,highModel;
 unsigned highBinding; /* Cleared on close. Never serialized. */
 float axisPeak,wavePeak,tracePeak,lastAngle,returnPeak;
 Uint32 testTick;
 float testPower;
 int testSpring;
 SDL_Haptic *dev;
 int id[W_COUNT],on[W_COUNT],pending;
 Uint32 asked[W_COUNT];
 int logged[W_COUNT],status,playing,model;
 unsigned idle[W_COUNT],recovered[W_COUNT],unknown[W_COUNT],checks[W_COUNT];
 int testing;
 Uint32 testAt;
 Uint32 checked[W_COUNT],reportAt;
 float peak[W_COUNT];
 SDL_HapticEffect sent[W_COUNT];
} Wheel;
static Wheel wheels[2];
/* Cleared before the forces stop, checked before each send. */
static SDL_atomic_t wheelLive,wheelCut,testActive;
static int wtForeground(void){
 DWORD id=0;HWND front=GetForegroundWindow();
 if(!front||IsIconic(front))return 0;
 GetWindowThreadProcessId(front,&id);
 return id&&(pair?(id==pair->pid[0]||id==pair->pid[1]):id==GetCurrentProcessId());
}
static int wtPower(void){
 if(!wt.gain||wt.gain>20||SDL_AtomicGet(&wheelCut)||!wtForeground())return 0;
 if(GetAsyncKeyState(VK_F8)&0x8000){
   if(!SDL_AtomicSet(&wheelCut,1))fprintf(stderr,"[wheel] F8 cut for this session\n");
   return 0;
 }
 return 1;
}
static void wtHalt(Wheel *w);
static void wheelClose(int slot){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(w->dev||w->native.effect){
  wtHalt(w);
  if(w->pending){fprintf(stderr,"[wheel] stop unconfirmed, no rebind\n");SDL_AtomicSet(&wheelCut,1);}
  if(w->dev)SDL_HapticClose(w->dev);
  wtDIRelease(&w->native);
 }
 memset(w,0,sizeof *w);
 SDL_UnlockJoysticks();
}
static int wheelThreadStart(void);
/* SDL2 translates STEERING_AXIS to Cartesian direction zero.
   On verified single-actuator wheels request X explicitly. */
static int wheelUseX(int vid,int pid,int axes){
 if(axes!=1)return 0;
 int model=wtIdentify(vid,pid,NULL);
 return model==WT_KD3||(vid==0x346e&&pid==5&&model==WT_R3)||
        (vid==0x046d&&(model==920||model==923||model==WT_RS50))||
        (vid==0x044f&&(model==300||model==248||model==150||model==WT_TMX||model==WT_TSPC));
}
static int wheelReady(int slot){
 return wheels[slot].dev!=NULL||wheels[slot].native.effect!=NULL;
}
static int wtRaceCap(const Wheel *w){
 int cap=w->raceLimit;
 if(wt.gain<=0||wt.gain>20)return 0;
 if(wtLimitedX(w->model))return wt.gain==5&&cap!=-1?5:0;
 if(w->model>WT_GENERIC&&cap==-1)return 0; /* session mute */
 if(w->model>WT_GENERIC&&cap>0&&cap<=100&&cap%5==0)return cap;
 return wt.gain;
}
static int wtBindingAllowed(int slot){
 SDL_Joystick *js=SDL_GameControllerGetJoystick(g_pad[slot]);
 if(!js||!SDL_JoystickGetAttached(js))return 0;
 SDL_JoystickID id=SDL_JoystickInstanceID(js);
 if(id<0)return 0;
 for(int ix=0;ix<SDL_NumJoysticks();ix++)if(SDL_JoystickGetDeviceInstanceID(ix)==id){
  return wtChosenEntry(ix)&&wtCanForce(ix)&&wtDeviceModel(ix,1)==wheels[slot].model;
 }
 return 0;
}
/* SDL2 DirectInput shares the joystick device. HapticClose calls
   Unacquire. A joystick update lets SDL reacquire it before one retry.
   Never retry effect writes, force stops or a different device. */
static int wtRefreshInput(SDL_Joystick *joy,int ix){
 if(!wtPower()||ix<0)return 0;
 SDL_JoystickUpdate();
 SDL_JoystickID id=SDL_JoystickInstanceID(joy);
 return id>=0&&SDL_JoystickGetAttached(joy)&&id==SDL_JoystickGetDeviceInstanceID(ix)&&
        wtCanForce(ix)&&wtPower();
}
static SDL_Haptic *wtOpenSDL(SDL_Joystick *joy,int ix){
 SDL_Haptic *dev=SDL_HapticOpenFromJoystick(joy);
 if(dev)return dev;
 fprintf(stderr,"[wheel] SDL open failed: %s\n",SDL_GetError());
 if(!wtRefreshInput(joy,ix))return NULL;
 dev=SDL_HapticOpenFromJoystick(joy);
 fprintf(stderr,"[wheel] SDL open after input poll: %s\n",dev?"ready":SDL_GetError());
 return dev;
}
static void wheelOpenAs(int slot,WTControl output){
 static const Uint16 kinds[W_COUNT]={SDL_HAPTIC_CONSTANT,SDL_HAPTIC_SPRING,SDL_HAPTIC_DAMPER,SDL_HAPTIC_SINE};
 SDL_Joystick *joy=SDL_GameControllerGetJoystick(g_pad[slot]);
 int fromSDL=wheels[slot].dev!=NULL;
 wheelClose(slot);
 /* Both split-screen windows open both pads. Only its owner drives a wheel. */
 if(split_id&&slot!=split_id-1)return;
 if(!wtPad(g_pad[slot])||SDL_AtomicGet(&wheelCut))return;
 Wheel *w=&wheels[slot];
 static unsigned serial;
 w->binding=++serial;
 w->control=output;w->driver=-1;
 int method=w->control.method;
 int vid=SDL_JoystickGetVendor(joy),pid=SDL_JoystickGetProduct(joy);
 int ix=-1;
 for(int j=0;j<SDL_NumJoysticks();j++)if(SDL_JoystickGetDeviceInstanceID(j)==SDL_JoystickInstanceID(joy)){ix=j;break;}
 w->model=wtDeviceModel(ix,1);
 /* Also protect reconnects and method previews from legacy settings. */
 if(vid==0x10f5&&pid==0x7130){
  if(w->model!=WT_KD3)return;
  method=w->control.method=WT_DIRECT;
 }
 /* Honour a lower preference, including mute, before the first race tick. */
 int preferred=wtReadRace(w->model);
 if(preferred>=0&&preferred<wt.gain)w->raceLimit=preferred?preferred:-1;
 /* The rotation wizard can suggest a curve with forces disabled. */
 if(!wt.gain){fprintf(stderr,"[wheel] game FFB off, driver centring unchanged / %04x:%04x / %s\n",vid,pid,
    !wtCanForce(ix)?"ID blocked or no actuator":"check W > F in launcher");return;}
 w->requested=1;
 if(!w->model||!wtChosenEntry(ix)||!wtCanForce(ix)||!SDL_JoystickGetAttached(joy)){
  fprintf(stderr,"[wheel] %04x:%04x unavailable or input only\n",vid,pid);return;
 }
 if(w->model==WT_KD3&&method!=WT_DIRECT)return;
 if(wtLimitedX(w->model)&&(method!=WT_DIRECT||wt.gain!=5||wt.steer!=0||wt.right<=wt.left)){
  fprintf(stderr,"[wheel] %s requires Direct Drive method, verified X steering and 5%% limit\n",wtPreset(w->model)->name);return;
 }
 if(w->model==WT_TSPC)fprintf(stderr,"[wheel] TS-PC Racer %04x:%04x / calibrated inputs / SDL axes checked at open\n",vid,pid);
 if(w->model==WT_KD3||wtLimitedX(w->model)||w->model==WT_RS50||w->model==WT_R12||w->model==WT_R3){
  if(!wtCanForce(ix)){fprintf(stderr,"[wheel] ambiguous direct drive device\n");return;}
  fprintf(stderr,"[wheel] %s %04x:%04x / race boost %d%% / spring %d%% / damping %d%%\n",
    wtPreset(w->model)->name,vid,pid,100+25*w->control.boost,wt.spring,wt.damper);
 }
 fprintf(stderr,"[wheel] method %s / model %d / %d deg / minimum %d%% of limit %d%%\n",
    method==2?"Direct Drive":method?"Enhanced":"Classic",w->model,
    w->model==300&&wt.t300Arc?270:wtDegrees(w->model,w->control),wtMinimum(w->model,w->control),wt.gain);
 if(w->model==300)fprintf(stderr,"[wheel] T300 270 mode %s / configured base %d deg / profile range %d%% / driver angle not queried\n",
     wt.t300Arc?"on":"off",wt.t300Arc?wt.t300Arc:wtDegrees(300,w->control),wt.range);
 if(method==WT_DIRECT){
  SDL_SysWMinfo info;SDL_VERSION(&info.version);
  /* Closing SDL haptics also releases its input device. Refresh that
     shared handle before DirectInput takes exclusive access. */
  if(fromSDL&&(!wtRefreshInput(joy,ix)||!wtBindingAllowed(slot))){
   fprintf(stderr,"[wheel] input unavailable after method change, leaving output off\n");return;
  }
  if((!wtIdentify(vid,pid,NULL)&&w->model!=WT_RS50)||wt.steer!=0||wt.right<=wt.left||!SDL_GetWindowWMInfo(g_win.win,&info)){
   fprintf(stderr,"[wheel] DirectInput needs a recognised device with calibrated X steering\n");return;
  }
  SDL_LockJoysticks();
  if(wheelThreadStart())wtDIOpen(&w->native,info.info.win.window,vid,pid,SDL_JoystickPath(joy));
  SDL_UnlockJoysticks();return;
 }
 if(!SDL_WasInit(SDL_INIT_HAPTIC)&&SDL_InitSubSystem(SDL_INIT_HAPTIC)){
  fprintf(stderr,"[wheel] haptics unavailable: %s\n",SDL_GetError());return;
 }
 if(SDL_JoystickIsHaptic(joy)!=1){
   fprintf(stderr,"[wheel] no haptic driver, steering only\n");return;
 }
 SDL_Haptic *dev=wtOpenSDL(joy,ix);
 if(!dev)return;
 /* Some gamepad drivers list every effect. Unless SDL knows the device as a
    wheel, expect a single force axis. Anything else keeps the rumble path. */
 unsigned can=SDL_HapticQuery(dev),need=SDL_HAPTIC_CONSTANT|(method?0:SDL_HAPTIC_SPRING);
 int known=wtPad(g_pad[slot]),axes=SDL_HapticNumAxes(dev);
 fprintf(stderr,"[wheel] device %04x:%04x, capabilities %x, axes %d, limit %d%%\n",
   SDL_JoystickGetVendor(joy),SDL_JoystickGetProduct(joy),can,axes,wt.gain);
 w->needsSoftware=!method&&(can&SDL_HAPTIC_CONSTANT)&&!(can&SDL_HAPTIC_SPRING);
 if((can&need)!=need||(!known&&axes!=1)){
  fprintf(stderr,"[wheel] player %d steering only, effects %x axes %d\n",slot+1,can,axes);
  SDL_HapticClose(dev);return;
 }
 SDL_LockJoysticks();
 w->status=!!(can&SDL_HAPTIC_STATUS);
 int useX=wheelUseX(SDL_JoystickGetVendor(joy),SDL_JoystickGetProduct(joy),axes);
 fprintf(stderr,"[wheel] direction %s, status queries %s\n",useX?"single X":"steering",w->status?"yes":"no");
 for(int i=0;i<W_COUNT;i++){
  SDL_HapticEffect *e=&w->sent[i];SDL_zerop(e);
  w->id[i]=-1;
  if(!(can&kinds[i])||(method&&(i==W_SPRING||i==W_DAMPER)))continue;
  e->type=kinds[i];
  /* type, direction and length share their place in all four layouts. */
  e->constant.direction.type=useX?SDL_HAPTIC_CARTESIAN:SDL_HAPTIC_STEERING_AXIS;
  e->constant.direction.dir[0]=useX?1:0;
  e->constant.length=150;
  if(i==W_SINE)e->periodic.period=40;
  w->id[i]=SDL_HapticNewEffect(dev,e);
  if(w->id[i]<0&&useX){
   fprintf(stderr,"[wheel] X effect %d rejected, trying steering selector\n",i);
   e->constant.direction.type=SDL_HAPTIC_STEERING_AXIS;
   e->constant.direction.dir[0]=0;
   w->id[i]=SDL_HapticNewEffect(dev,e);
  }
  if(w->id[i]<0)fprintf(stderr,"[wheel] effect %d: %s\n",i,SDL_GetError());
 }
 if(!method&&w->id[W_CONSTANT]>=0&&w->id[W_SPRING]<0)w->needsSoftware=1;
 if(w->id[W_CONSTANT]<0||(!method&&w->id[W_SPRING]<0)||!wheelThreadStart()){
  SDL_HapticClose(dev);
 }else{
  /* Leave driver centring alone when required effects or the worker failed. */
  fprintf(stderr,"[wheel] driver autocentre: %s\n",!(can&SDL_HAPTIC_AUTOCENTER)?"unknown":
    SDL_HapticSetAutocenter(dev,0)<0?"off request failed":"off request accepted");
  w->dev=dev;
  fprintf(stderr,"[wheel] player %d force feedback, effects %d %d %d %d\n",slot+1,w->id[0],w->id[1],w->id[2],w->id[3]);
 }
 SDL_UnlockJoysticks();
}
static void wheelOpen(int slot){wheelOpenAs(slot,current.output);}
/* Only rebind on a committed switch, while paused or before the next
   race snapshot. Changing the response alone never reopens a device. */
static void wtApplyMethod(int retry){
 for(int i=0;i<2;i++){
  Wheel *w=&wheels[i];
  if(!g_pad[i]||!wtPad(g_pad[i])||!wt.gain||SDL_AtomicGet(&wheelCut))continue;
  if(w->control.method!=current.output.method||(retry&&!wheelReady(i))){
   wheelOpen(i);
  }
  SDL_LockJoysticks();
  if(wtPack(w->control)!=wtPack(current.output)){w->hasTrace=0;w->trace=(WTTrace){0};}
  w->control=current.output;
  SDL_UnlockJoysticks();
 }
}
/* Never forget a failed stop. The finite driver lease remains in force even
   if the process exits, hangs, loses the device or cannot send another stop. */
static void wtHalt(Wheel *w){
 if(w->testing&&w->control.method)
  fprintf(stderr,"[wheel] end test peak %.3f%% at %+.1f deg / driver %d\n",w->tracePeak*100,w->lastAngle,w->driver);
 w->testing=0;w->waitingAxis=0;w->filter=(WTFilter){0};
 if(w->native.effect){
  w->pending=!wtDIStop(&w->native);
  if(w->pending)SDL_AtomicSet(&wheelCut,1);
  return;
 }
 if(!w->dev)return;
 int bad=0;
 for(int k=0;k<W_COUNT;k++)if(w->on[k]){
   if(!SDL_HapticStopEffect(w->dev,w->id[k]))w->on[k]=0;
   else bad=1;
 }
 if(bad&&!SDL_HapticStopAll(w->dev)){memset(w->on,0,sizeof w->on);bad=0;}
 w->pending=bad;
 if(bad&&!SDL_AtomicSet(&wheelCut,1))fprintf(stderr,"[wheel] stop failed, retrying with output disabled\n");
}
static void wheelRelease(int slot){
 SDL_LockJoysticks();wtHalt(&wheels[slot]);SDL_UnlockJoysticks();
}
static void wheelStop(void){SDL_AtomicSet(&wheelLive,0);wheelRelease(0);wheelRelease(1);}
/* The menu suspends race output. Keep watching F8 and focus during
   its isolated finite test without publishing a race snapshot. */
static int wtTestStep(Wheel *w,int slot,Uint32 now);
static void wtWatchTest(void){
 SDL_LockJoysticks();
 int active=0;
 for(int k=0;k<2;k++){
  Wheel *w=&wheels[k];
  if(w->testing){
   if(!wtPower()||!wtTestStep(w,k,SDL_GetTicks()))wtHalt(w);
   else active=1;
  }
 }
 SDL_AtomicSet(&testActive,active);
 SDL_UnlockJoysticks();
}
static void wtRetryStops(void){
 SDL_LockJoysticks();
 for(int k=0;k<2;k++)if(wheels[k].pending)wtHalt(&wheels[k]);
 SDL_UnlockJoysticks();
}
/* Truncate toward zero. Rounding independent channels up to 1/256 used
   to swallow small inputs and could also exceed the shared ceiling. */
static int level(float v){return (int)(fminf(1,fmaxf(-1,v))*32767.f);}
static int wheelStatus(Wheel *w,int i){
 return w->status?SDL_HapticGetEffectStatus(w->dev,w->id[i]):-1;
}
static void wheelSet(Wheel *w,int i,const SDL_HapticEffect *e,int wanted){
 if(w->id[i]<0||w->pending||SDL_AtomicGet(&wheelCut)||!SDL_AtomicGet(&wheelLive))return;
 if(!wanted){
  if(w->on[i]){
   if(SDL_HapticStopEffect(w->dev,w->id[i])<0)wtHalt(w);
   else w->on[i]=0;
  }
  return;
 }
 Uint32 now=SDL_GetTicks();
 int refresh=!w->on[i]||now-w->asked[i]>=65;
 int changed=memcmp(e,&w->sent[i],sizeof *e)!=0;
 /* The G923 can drop a playing effect during an update. Read back
    immediately on this family. Poll steady effects at 25 ms and renew
    before expiry even when the driver cannot answer status queries. */
 int check=w->status&&!refresh&&(now-w->checked[i]>=25||
             (changed&&(w->model==920||w->model==923||w->model==300||w->model==248||
                        w->model==150||w->model==WT_TMX||w->model==WT_TSPC)));
 if(!refresh&&!changed&&!check)return;
 int failed=changed&&SDL_HapticUpdateEffect(w->dev,w->id[i],(SDL_HapticEffect*)e)<0;
 int dropped=0;
 if(!failed&&check){
   w->checked[i]=now;
   int state=wheelStatus(w,i);
   w->checks[i]++;
   w->driver=state;
   if(state>0)w->playing=1;
   else if(state<0)w->unknown[i]++;
   else{
    if(!w->idle[i])fprintf(stderr,"[wheel] effect %d idle %u ms since run, changed %d\n",i,now-w->asked[i],changed);
    w->idle[i]++;
    /* Don't flood drivers that always report idle. Never spin on a retry. */
    if(now-w->asked[i]>=10)dropped=refresh=1;
    else w->checked[i]=now-15; /* poll again in 10 ms */
   }
 }
 if(!failed&&refresh){
  if(!SDL_AtomicGet(&wheelLive)||!wtPower()){wtHalt(w);return;}
  failed=SDL_HapticRunEffect(w->dev,w->id[i],1)<0;
  if(!failed&&dropped&&(w->driver=wheelStatus(w,i))>0){
   if(!w->recovered[i]++)fprintf(stderr,"[wheel] effect %d playing again after finite restart\n",i);
  }
 }
 if(failed){
   fprintf(stderr,"[wheel] driver rejected effect %d, output disabled: %s\n",i,SDL_GetError());
   SDL_AtomicSet(&wheelCut,1);w->on[i]=1;wtHalt(w);return;
 }
 if(!w->logged[i]){
  int playing=wheelStatus(w,i);w->driver=playing;
  w->logged[i]=1;
  if(playing>0)w->playing=1;
  fprintf(stderr,"[wheel] effect %d accepted, driver status %d (1 playing, 0 idle, -1 unknown)\n",i,playing);
 }
 w->sent[i]=*e;
 if(refresh){w->on[i]=1;w->checked[i]=w->asked[i]=now;}
}
/* Mode bits for car physics only. Preserve the cabinet and menu curves. */
static int wheelTune(int model,int setting){
 if(setting>=1&&setting<=4)return setting-1;
 return model==29||model==920||model==923||model==300?3:0;
}
/* At 40 Hz, hold four seconds of commands per seat. No file I/O and
   no measurement of physical torque. Snapshot under SDL's joystick lock. */
static void wtPlot(Wheel *w,Uint32 now,float axis,float centre,float road,int limited){
 WTTrace *t=&w->trace;
 /* Preserve a simultaneous peak. Separate bucket maxima can be from different ticks. */
 float peak=unit(fabsf(axis)+road);
 if(t->count&&now-t->stamp<25){
   WTPoint *p=&t->sample[(t->head+WT_SAMPLES-1)%WT_SAMPLES];
   if(fabsf(axis)>fabsf(p->axis))p->axis=axis;
   if(fabsf(centre)>fabsf(p->centre))p->centre=centre;
   p->road=fmaxf(p->road,road);p->limit|=limited;p->peak=fmaxf(p->peak,peak);return;
 }
 t->sample[t->head]=(WTPoint){axis,centre,road,limited,peak};
 t->head=(t->head+1)%WT_SAMPLES;t->stamp=now;
 if(t->count<WT_SAMPLES)t->count++;
}
static void wtRecord(Wheel *w,float axis,float shake,float angle,int test){
 float peak=fabsf(axis)+shake;
 if(!w->hasTrace||w->lastKind!=test||peak>w->tracePeak){
  w->tracePeak=peak;w->axisPeak=axis;w->wavePeak=shake;w->lastAngle=angle;
  w->lastKind=test;w->hasTrace=1;
 }
}
static int wtNativeSend(Wheel *w,float torque,Uint32 now,float pos,int ceiling,int race,Uint32 sample){
 /* Retain the restricted in-game ceiling at the device boundary as well. */
 if(wtLimitedX(w->model)&&ceiling!=0&&ceiling!=5)goto cut;
 if(torque!=0||w->waitingAxis){
  int raw;
  if(!wtDIAxisRead(&w->native,&raw,!w->waitingAxis)||!isfinite(pos)){
   fprintf(stderr,"[wheel] DirectInput axis read failed, stopping output\n");
   goto cut;
  }
  float axis=wtSteer(&wt,raw)/32767.f;
  /* The mixer polls faster than SDL publishes frames. Stop immediately
     on disagreement. Only a running race may wait, at zero force, for
     a new matching sample. Never reacquire during this check. */
  int link=w->model==WT_LINK;
  /* Link may publish X a few game frames ahead during a fast turn.
     Extend only a same-side gap, never a zero read or reversal. Keep the
     original deadline and sample-age requirement for all other cases. */
  int sameSide=link&&axis*pos>0&&fabsf(axis)>.045f&&fabsf(pos)>.045f;
  if(w->waitingAxis&&!sameSide)w->linkLag=0;
  Uint32 deadline=w->linkLag?100:40;
  if(w->waitingAxis&&(!race||now-w->mismatchAt>=deadline||now-sample>=40)){
   fprintf(stderr,"[wheel] DirectInput axis timeout X %+.3f SDL %+.3f age %u ms\n",axis,pos,now-sample);
   goto cut;
  }
  /* Link has two actuator descriptors. Only the verified X is used.
     Require two different game samples after a disagreement. A transient
     centre read before the first write can also wait with the motor off. */
  int disagree=fabsf(axis-pos)>.15f||(link&&fabsf(pos)>.045f&&
      (axis*pos<=0||fabsf(axis)<.01f));
  if(disagree||(w->waitingAxis&&sample==w->mismatchSample)){
   if(disagree&&w->waitingAxis){w->waitingAxis=1;w->mismatchSample=sample;}
   if(!w->waitingAxis){
    fprintf(stderr,"[wheel] DirectInput axis mismatch X %+.3f SDL %+.3f age %u ms, stopping output\n",axis,pos,now-sample);
    int centreRead=link&&fabsf(axis)<.01f&&fabsf(pos)>.045f;
    if(!race||(!w->native.running&&!centreRead)||now-sample>=40||!wtDIStop(&w->native))goto cut;
    w->linkLag=sameSide;w->waitingAxis=1;w->mismatchAt=now;w->mismatchSample=sample;w->driver=0;
   }
   w->filter=(WTFilter){0};return 0;
  }
  if(link&&w->waitingAxis==1){
   w->waitingAxis=2;w->mismatchSample=sample;return 0;
  }
  if(w->waitingAxis)fprintf(stderr,"[wheel] model %d steering resynced after %u ms / X %+.3f SDL %+.3f\n",w->model,now-w->mismatchAt,axis,pos);
  w->waitingAxis=0;
 }
 if(!wtDIWrite(&w->native,torque,ceiling,now))goto cut;
 w->driver=w->native.lastStatus;if(w->driver==1)w->playing=1;
 return 1;
cut:
 w->driver=-2;SDL_AtomicSet(&wheelCut,1);wtHalt(w);return 0;
}
static void wtMixSend(int slot,const WheelForces *f,int setting,float pos,Uint32 sample){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(wheelReady(slot)&&SDL_AtomicGet(&wheelLive)&&wtPower()&&!w->pending){
  Uint32 now=SDL_GetTicks();
  int native=w->native.effect!=NULL;
  int software=native||w->id[W_SINE]<0;
  int ceiling=f->race?wtRaceCap(w):wt.gain;
  WTMix r=wtMix(&w->filter,w->model,w->control,f,pos,now,sample,
                wheelTune(w->model,setting),ceiling*.01f,software);
  if(native){
   if(!wtNativeSend(w,r.torque,now,pos,ceiling,f->race,sample)){SDL_UnlockJoysticks();return;}
  }
  else{
   SDL_HapticEffect e=w->sent[W_CONSTANT];
   e.constant.level=(Sint16)-level(r.torque);
   wheelSet(w,W_CONSTANT,&e,e.constant.level!=0);
   if(!software){
    e=w->sent[W_SINE];
    e.periodic.magnitude=(Sint16)level(r.wave);
    e.periodic.period=(Uint16)r.period;
    wheelSet(w,W_SINE,&e,e.periodic.magnitude!=0);
   }
  }
  if(f->race){
   wtPlot(w,now,r.axis,r.centering,r.road,r.limited);
   if(fabsf(r.centering)>fabsf(w->returnPeak))w->returnPeak=r.centering;
  }
  wtRecord(w,r.torque,r.wave,wtAngle(w->model,w->control,pos),0);
  if(now-w->reportAt>=5000){
   fprintf(stderr,"[wheel] %s peak request %+.3f%% wave %.3f%% at %+.1f deg / driver %d / cap %d%%\n",
    native?"DirectInput":"Enhanced",w->axisPeak*100,w->wavePeak*100,w->lastAngle,w->driver,ceiling);
   if(native)fprintf(stderr,"[wheel] DirectInput finite starts %u / live updates %u / dynamic %d\n",
     w->native.starts,w->native.updates,w->native.continuous);
   if(w->model==WT_EVO_MAX)fprintf(stderr,"[wheel] EVO Max / rotation %d / peak return %+.3f%% command / limit %d%%\n",
     wtDegrees(w->model,w->control),100*w->returnPeak,ceiling);
   w->returnPeak=0;w->reportAt=now;
  }
 }
 SDL_UnlockJoysticks();
}
static void wheelSend(int slot,const WheelForces *f,int setting){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(w->dev&&SDL_AtomicGet(&wheelLive)&&wtPower()&&!w->pending){
  WheelForces limited=*f;
  limited.spring*=wt.spring*.01f;limited.saturation*=wt.spring*.01f;
  limited.damper*=wt.damper*.01f;f=&limited;
  /* Cap the sum of the requested amplitudes, including condition saturation. */
  if(f->race&&w->control.returnGain){
   float gain=wtReturnPercent(w->control)*.01f;
   limited.spring=unit(limited.spring*gain);
   limited.saturation=unit(limited.saturation*gain);
  }
  float sum=fabsf(f->constant)+unit(f->saturation)+unit(f->damper)+unit(f->sine);
  float limit=f->race?wtRaceCap(w)*.01f:wtLimit();
  float k=wtAmplitude(limit,sum,f->race?w->control.boost:0);
  limited.constant*=k;limited.spring*=k;limited.saturation*=k;
  limited.damper*=k;limited.sine*=k;f=&limited;
  int tune=wheelTune(w->model,setting);
  /* Road vibration can borrow only unused capacity. Preserve the
     original push, damping and impact envelope, even while drifting. */
  float travel=1.f+fabsf(limited.centre);
  if((tune&2)&&limited.terrain>0){
   float used=fabsf(limited.constant)+limited.saturation+limited.damper+limited.sine;
   float spare=fmaxf(0,limit-used);
   float reserve=fmaxf(0,limited.saturation-limited.spring*travel);
   float bonus=fminf(spare+reserve,limited.sine*(1-unit(limited.terrain)));
   limited.sine+=bonus;
   limited.saturation-=fmaxf(0,bonus-spare);
  }
  /* A driver may ignore condition saturation. Bound the slope itself
     at full travel, allowing for SDL and DirectInput quantisation. */
  if(limited.spring>0){
   float safe=fmaxf(0.f,limited.saturation-1.f/32767.f-1.f/10000.f)/travel;
   limited.spring=(tune&1)?safe:fminf(safe,limited.spring);
   /* Retain the reserved spring budget and its full-travel bound. */
   if(limited.race&&limited.tyre)
    limited.spring=fminf(safe,limited.spring*(1.f+limited.tyre));
  }
  SDL_HapticEffect e=w->sent[W_CONSTANT];
  /* SDL's steering axis: a positive level pushes to the left. */
  e.constant.level=(Sint16)-level(f->constant);
  wheelSet(w,W_CONSTANT,&e,e.constant.level!=0);
  for(int i=W_SPRING;i<=W_DAMPER;i++){
   float v=unit(i==W_SPRING?f->spring:f->damper);
   e=w->sent[i];
   e.condition.right_coeff[0]=e.condition.left_coeff[0]=(Sint16)level(v);
   e.condition.right_sat[0]=e.condition.left_sat[0]=(Uint16)(2*level(i==W_SPRING?unit(f->saturation):v));
   e.condition.center[0]=(Sint16)(i==W_SPRING?level(f->centre):0);
   wheelSet(w,i,&e,level(v)!=0);
  }
  e=w->sent[W_SINE];
  e.periodic.length=150;
  e.periodic.magnitude=(Sint16)level(unit(f->sine));
  e.periodic.period=(Uint16)fminf(1000,fmaxf(4,f->period));
  wheelSet(w,W_SINE,&e,e.periodic.magnitude!=0);
  if(f->race){
   float cent=wtClamp(f->centre-f->position)*f->spring;
   cent=copysignf(fminf(fabsf(cent),f->saturation),cent);
   wtPlot(w,SDL_GetTicks(),f->constant+cent,cent,f->sine,sum>1.f||f->clipped);
  }
  wtRecord(w,f->constant,f->sine,0,0);
  /* Report the bounded request, separately from raw physics and device
     status. A driver accepting an effect does not establish motor torque. */
  float a[]={fabsf(f->constant),f->spring,f->damper,f->sine};
  for(int j=0;j<W_COUNT;j++)if(w->id[j]>=0)w->peak[j]=fmaxf(w->peak[j],a[j]);
  Uint32 now=SDL_GetTicks();
  if(!w->reportAt)w->reportAt=now;
  if(now-w->reportAt>=5000){
   fprintf(stderr,"[wheel] model %d tune bits %d / bounded peaks %% push %.2f spring slope %.2f damping %.2f shake %.2f\n",
       w->model,tune,100*w->peak[0],100*w->peak[1],100*w->peak[2],100*w->peak[3]);
   for(int j=0;j<W_COUNT;j++)if(w->checks[j]){
    fprintf(stderr,"[wheel] effect %d checks %u idle %u confirmed restarts %u unknown %u\n",
      j,w->checks[j],w->idle[j],w->recovered[j],w->unknown[j]);
    w->checks[j]=w->idle[j]=w->recovered[j]=w->unknown[j]=0;
   }
   memset(w->peak,0,sizeof w->peak);w->reportAt=now;
  }
 }
 SDL_UnlockJoysticks();
}
/* One finite effect on an explicit press. No sustained torque test. */
static SDL_sem *wheelWake;
/* Re-read steering during the paused test, in 10 ms ticks. The software
   spring never uses an initial angle after the user has let go. Each
   driver command expires independently of the test clock. */
static int wtTestStep(Wheel *w,int slot,Uint32 now){
 Uint32 age=now-w->testAt;
 if(!w->control.method){
  if(age>=150)return 0;
  if(w->lastKind==2){
   if(!wtPad(g_pad[slot])||!SDL_GameControllerGetAttached(g_pad[slot]))return 0;
   float estimate=-wtSteering(g_pad[slot])/32767.f*w->wavePeak;
   wtPlot(w,now,estimate,estimate,0,0);
  }else wtPlot(w,now,0,0,w->wavePeak,0);
  return 1;
 }
 int spring=w->testSpring;
 if(age>=(spring?600:150)||SDL_AtomicGet(&wheelLive))return 0;
 if(now-w->testTick<10)return 1;
 w->testTick=now;
 SDL_GameController *pad=g_pad[slot];
 if(!wtPad(pad)||!SDL_GameControllerGetAttached(pad))return 0;
 float pos=wtSteering(pad)/32767.f;
 float angle=wtAngle(w->model,w->control,pos);
 float signal=spring?wtColumn(w->model,w->control,-angle,1,1,1):cosf(age*.15707963f);
 float fade=spring?unit((600.f-age)/90.f)*unit((age+10.f)/80.f):1;
 float torque=signal*w->testPower*fade;
 if(w->native.effect){
  if(!wtNativeSend(w,torque,now,pos,wt.gain,0,now))return 0;
 }else{
  SDL_HapticEffect e=w->sent[W_CONSTANT];
  e.constant.level=(Sint16)-level(torque);
  if(SDL_HapticUpdateEffect(w->dev,w->id[0],&e)<0||SDL_HapticRunEffect(w->dev,w->id[0],1)<0){
   w->on[0]=1;w->driver=-2;SDL_AtomicSet(&wheelCut,1);return 0;
  }
  w->sent[0]=e;w->on[0]=1;w->driver=wheelStatus(w,0);
 }
 wtPlot(w,now,spring?torque:0,spring?torque:0,spring?0:fabsf(torque),0);
 wtRecord(w,torque,0,angle,spring?2:1);
 return 1;
}
static int wheelTest(int slot,int spring,int strength){
 Wheel *w=&wheels[slot];int ok=0,i=spring?W_SPRING:W_SINE;
 SDL_LockJoysticks();
 if(w->control.method){
  if(wheelReady(slot)&&!w->pending&&wtPower()&&!SDL_AtomicGet(&wheelLive)&&strength>0&&
     (!spring||(wt.spring&&w->control.centre!=3))){
   w->testAt=SDL_GetTicks();w->testTick=w->testAt-10;w->testSpring=spring;
   w->testPower=fminf(.05f,wtLimit())*unit(strength/(spring?6.f:7.f))*(spring?unit(wt.spring*.01f):1.f);
   w->hasTrace=0;w->testing=1;
   if(wtTestStep(w,slot,w->testAt)){
    SDL_AtomicSet(&testActive,1);if(wheelWake)SDL_SemPost(wheelWake);
    ok=w->driver==1?3:w->driver==0?2:1;
    fprintf(stderr,"[wheel] software %s %d ms / limit %.2f%% / initial driver %d\n",
      spring?"spring":"pulse",spring?600:150,w->testPower*100,w->driver);
   }else wtHalt(w);
  }
  SDL_UnlockJoysticks();return ok;
 }
 if(w->dev&&!w->pending&&w->id[i]>=0&&wtPower()&&!SDL_AtomicGet(&wheelLive)&&
    strength>0&&(!spring||wt.spring)){
  SDL_HapticEffect e=w->sent[i];
  float max=fminf(.05f,wt.gain*.01f);
  int power=level(max*unit(strength/(spring?6.f:7.f))*(spring?wt.spring*.01f:1.f));
  e.constant.length=150;
  if(spring){
   e.condition.center[0]=0;
   e.condition.left_coeff[0]=e.condition.right_coeff[0]=(Sint16)power;
   e.condition.left_sat[0]=e.condition.right_sat[0]=(Uint16)(power*2);
  }else{
   e.periodic.magnitude=(Sint16)power;e.periodic.period=30;
  }
  ok=!SDL_HapticUpdateEffect(w->dev,w->id[i],&e)&&wtPower()&&!SDL_HapticRunEffect(w->dev,w->id[i],1);
  int playing=ok?wheelStatus(w,i):-1;
  fprintf(stderr,"[wheel] test %s %.2f%% 150 ms, limit %d%%, command %s, driver status %d\n",
    spring?"spring slope":"pulse",100.f*power/32767.f,wt.gain,ok?"accepted":"failed",playing);
  w->driver=ok?playing:-2;
  w->hasTrace=0;wtRecord(w,0,power/32767.f,0,spring?2:1);
  w->sent[i]=e;w->on[i]=1;
  if(!ok)wtHalt(w);
  else{
   w->testing=1;w->testAt=SDL_GetTicks();
   SDL_AtomicSet(&testActive,1);
   if(wheelWake)SDL_SemPost(wheelWake);
   if(playing>0)ok=3;
   else if(!playing)ok=2;
  }
 }
 SDL_UnlockJoysticks();
 return ok;
}

typedef struct {
 float speed,revs,throttle,slide; /* km/h, rpm, 0..1, degrees (- turning left of the path) */
 int gear,crash;
 int wall;                        /* touching one now */
 unsigned left,right;             /* ground codes under each side */
 int bumps;                       /* hits with another car so far */
 float bumpSide,bumpPower;        /* the last: + pushes right, 0..1 */
 int bumpFlank;                   /* it was side to side, not nose to tail */
 int walls;                       /* hits with a wall so far */
 float wallSide,wallPower;        /* the last: + pushes right, 0..1 */
} WheelCar;
enum {FEEL_PHYSICS,FEEL_ORIGINAL,FEEL_COMBINED};
/* What the game thread hands to the wheel thread. */
typedef struct {
 unsigned kerbSides;Uint32 kerbAt;
 int source,race,menu,tuning,method,tyreFeel;    /* menu: car or course selection */
 int r3Select,r3Load,cslDrift;
 float contactSide;
 Uint32 contactAt;
 int seat[2];             /* the seat each slot's wheel belongs to, -1 for none */
 int slot;                /* the driver's */
 int force,vibration,haptic[5],trim[3];
 float steering;
 Uint32 at,since;         /* this frame, and the first after a break */
 WheelCar car;
} WheelFrame;
/* Keep a short trackside contact even when the game publishes more than
   one frame between force updates. Do not copy a contact across a pause. */
static void wtContactFrame(WheelFrame *next,const WheelFrame *prev){
 next->kerbAt=next->kerbSides=0;
 next->contactSide=0;next->contactAt=0;
 /* Carry the side of a verified wall or flank hit to the board page.
    The board can start one frame later. Never infer a side from steering. */
 if(next->source==FEEL_ORIGINAL&&next->race&&(unsigned)next->slot<2&&prev->race&&
    next->since==prev->since&&next->slot==prev->slot&&prev->seat[next->slot]==next->seat[next->slot]&&
    next->source==prev->source&&next->method==prev->method&&next->car.speed>5){
  const WheelCar *car=&next->car;
  if(car->walls!=prev->car.walls||car->bumps!=prev->car.bumps){
   next->contactSide=car->walls!=prev->car.walls?car->wallSide:car->bumpFlank?car->bumpSide:0;
   next->contactAt=next->at;
  }else if(prev->contactSide&&next->at-prev->contactAt<120){
   next->contactSide=prev->contactSide;next->contactAt=prev->contactAt;
  }
 }
 if((unsigned)next->slot>=2||!next->race||!next->method||next->source==FEEL_ORIGINAL)return;
 const WheelCar *c=&next->car;
 unsigned sides=!!(c->left&GROUND_KERB)|(!!(c->right&GROUND_KERB)<<1);
 if(c->speed<=5)return;
 if(sides){next->kerbAt=next->at;next->kerbSides=sides;}
 else if(prev->race&&prev->since==next->since&&prev->slot==next->slot&&prev->seat[next->slot]==next->seat[next->slot]&&
         prev->source==next->source&&prev->method==next->method&&next->at-prev->kerbAt<90){
  next->kerbSides=prev->kerbSides;next->kerbAt=prev->kerbAt;
 }
}
/* Contact with another car, from the fields the game's own drive board code
   (SetOutFactor) and motion cabinet code (hardacuCtrl) read. Bit 0 of +6 is
   set anew each frame of contact. Each corner has three hit marks: the first
   two corners knock the cabinet's wheel right, the others left. */
/* Those first two corners are the car's right (+x, forward is -z).
   flank: the edge that was crossed is a car's side, not its nose or tail.
   Side to side pushes the wheel away from the other car. */
typedef struct {int touching,bumps,flank,flanked;float side,power,v[3];} WTBump;
/* Four corners tested against a box: hit at +0, crossed edge at +4 of each
   0x34 bytes. Edges 0 and 2 are the right and left side, 1 and 3 the ends. */
static int wtBumpEdges(const int hit[4],const int edge[4]){
 int flank=0;
 for(int i=0;i<4;i++)if(hit[i])flank+=edge[i]==0||edge[i]==2?1:edge[i]==1||edge[i]==3?-1:0;
 return flank;
}
static int wtBumpSide(const int corner[4]){return !!(corner[0]|corner[1])-!!(corner[2]|corner[3]);}
static void wtBumpStep(WTBump *b,int race,int flag,const int corner[4],int flank,const float v[3],float speed){
 int touching=flag||corner[0]||corner[1]||corner[2]||corner[3];
 float jump=0;
 for(int i=0;i<3;i++){float d=(v[i]-b->v[i])*60;jump+=d*d;b->v[i]=v[i];} /* m/s in one frame */
 jump=sqrtf(jump);
 int side=wtBumpSide(corner);
 flank=flank&&side;
 if(!race)b->flanked=1;else if(!touching)b->flanked=0;
 /* A nose to tail touch that turns into a side one is felt once more. */
 if(race&&touching&&(!b->touching||(flank&&!b->flanked))&&speed>5){
  b->bumps++;b->flank=flank;b->side=(float)(flank?-side:side);
  if(flank)b->flanked=1;
  b->power=isfinite(jump)?unit(jump/8):0;
 }
 b->touching=race?touching:1; /* a contact held through a break is no new hit */
}
/* Contact with a wall: bit 1 of +6, set anew each frame, and the corner of the
   car that touched at +0x439, 0 and 1 on its left, 2 and 3 on its right.
   Scraping along makes and breaks contact, so a new hit needs a clear gap
   of 9 frames or the other side of the car. At crawling speed, the
   flag can drop for nearly a second along one wall. Require a longer
   gap for low-energy repeats unless there is a fresh velocity impulse. */
typedef struct {int clear,hits;float side,power,v[3];} WTWall;
static void wtWallStep(WTWall *w,int race,int touching,int corner,const float v[3],float speed){
 float jump=0,side=corner>1?-1.f:1.f;
 for(int i=0;i<3;i++){float d=(v[i]-w->v[i])*60;jump+=d*d;w->v[i]=v[i];} /* m/s in one frame */
 jump=sqrtf(jump);
 if(!race){w->clear=0;return;} /* a contact held through a break is no new hit */
 if(!touching){if(w->clear<75)w->clear++;return;}
 int slowRepeat=w->hits&&side==w->side&&speed<45.f&&!(jump>=1.5f);
 if((w->clear>=(slowRepeat?75:9)||(w->hits&&side!=w->side))&&speed>5){
  w->hits++;w->side=side;w->power=isfinite(jump)?unit(jump/8):0;
 }
 w->clear=0;
}
static WheelFrame wheelFrame;
static SDL_SpinLock frameLock;
static SDL_atomic_t menuMoves,menuChoices;
static struct {
 int seat,gear,crash,outside,shiftSign,bumps,carHit,flank,walls,wallHit;
 float slide,lastSlide,noise,impact,flex,priorSteer,trail;
 Uint32 last,shiftAt,impactAt,seed;
 int moves,choices,notchSign,choice;Uint32 notchAt;
} feel={.seat=-1,.seed=0x9e3779b9u};

static void shake(WheelForces *f,float strength,float period){
 if(strength>f->sine){f->sine=strength;f->period=period;}
}
/* The page's defaults give the original tuning, 100% of each effect. */
static float share(int value,int normal){return (float)value/normal;}
/* A steering cue, not measured tyre slip. The guest supplies car slide
   angle, speed and road flags. Keep the release through sustained drifts.
   Only reduce the drift assist when the driver enabled Tyre feel.
   No extra constant force, virtual centre, oscillator or motor output. */
static float wtEase(float a,float b,float v){
 float x=unit((v-a)/(b-a));
 return x*x*(3.f-2.f*x);
}
static float wtTyreCue(const WheelFrame *s,float dt,float slide,int hit){
 const WheelCar *c=&s->car;
 if(!s->race||s->source==FEEL_ORIGINAL||s->tyreFeel<1||s->tyreFeel>4||
    !s->force||hit||c->crash||c->wall||((c->left|c->right)&GROUND_OUT)||
    !isfinite(c->speed)||!isfinite(slide)||!isfinite(s->steering)||
    !isfinite(dt)||dt<0||dt>.125f||c->speed<=24.f){
  feel.flex=feel.priorSteer=feel.trail=0;return 0;
 }
 float steer=fabsf(s->steering),slip=fabsf(slide);
 /* In a sustained drift the car is still sliding at steering zero.
    Fade the release with slip instead of snapping back at the crossing. */
 float drifting=wtEase(10.f,24.f,slip);
 float turn=fmaxf(drifting,wtEase(.004f,.065f,steer));
 float speed=wtEase(24.f,155.f,c->speed);
 float load=turn*(.55f+.45f*wtEase(.25f,3.0f,slip));
 float release=wtEase(3.0f,9.0f,slip);
 float target=speed*(.32f*load*(1-release)-.42f*turn*release);
 /* Slower take-up than unloading. The exponential step gives the same
    settling time on the 100 and 200 Hz writers and tolerates jitter. */
 if(s->tyreFeel==4){
   /* Grip estimate from the available steering, speed, car slip and
      contact flags. No individual front tyre forces in this snapshot.
      Relaxation delays initial load, then trail falls before full drift. */
   float demand=turn*(.50f+.50f*wtEase(.015f,.16f,steer));
   float scrub=wtEase(2.f,8.f,slip);
   float loadTarget=demand*(1.f-.25f*wtEase(.01f,.12f,feel.priorSteer-steer));
   feel.trail+=(loadTarget-feel.trail)*(-expm1f(-dt/(loadTarget>feel.trail?.060f:.025f)));
   feel.priorSteer=steer;
   float surface=((c->left|c->right)&GROUND_KERB)?.72f:1.f;
   target=speed*(.48f*feel.trail*surface*(1-scrub)-.55f*turn*scrub);
 }
 float tau=target<feel.flex?.039f:.075f;
 feel.flex+=(target-feel.flex)*(-expm1f(-dt/tau));
 float gate=fmaxf(drifting,wtEase(.003f,.025f,steer));
 return (s->tyreFeel==4?1.f:s->tyreFeel/3.f)*gate*feel.flex;
}
/* Split baseline return and corner load smoothly. Both share the original
   wheel angle, so the final force still points towards the drift target. */
static float wtTrim(const WheelFrame *s,int i){
 return 1.f+.1f*SDL_clamp(s->trim[i],-10,10);
}
static float wtBaseBend(const WheelFrame *s){
 float load=wtEase(.015f,.18f,fabsf(s->steering))*unit(s->car.speed/80.f);
 float bend=wtTrim(s,1),centre=wtTrim(s,0);
 /* R3: hand the parking spring to the corner control as speed builds.
    A low corner setting must not leave a second detent near straight. */
 /* Keep the drift target in control through straight ahead. A zero
    parking spring otherwise cuts out when the driver countersteers. */
 if(s->r3Load&&s->race&&!s->car.crash&&!s->car.wall)
  load=fmaxf(load,wtEase(4,20,fabsf(s->car.slide))*wtEase(10,80,s->car.speed));
 if(s->r3Load&&centre>bend)centre-=(centre-bend)*wtEase(10,80,s->car.speed);
 /* Extra corner weight is opt-in. Blend in earlier on shallow bends
    without raising road, impact, neutral or low-speed settings. */
 if(bend>1.f&&s->race&&!s->car.wall&&!s->car.crash&&
    !((s->car.left|s->car.right)&GROUND_OUT)){
  float early=wtEase(.015f,.105f,fabsf(s->steering))*wtEase(40.f,100.f,s->car.speed);
  float grip=1.f-wtEase(3.f,10.f,fabsf(s->car.slide));
  return centre*(1-load)+load+(bend-1.f)*(load+grip*fmaxf(0,early-load));
 }
 return centre*(1-load)+bend*load;
}
/* The R3 gets more steering load on gripped tarmac, with a continuous
   handover to the normal drift spring. Do not scale impacts or the carrier. */
static float wtBend(const WheelFrame *s){
 float base=wtBaseBend(s);
 if(!s->r3Load||!s->race||s->source!=FEEL_PHYSICS||s->car.crash||s->car.wall||
    ((s->car.left|s->car.right)&(GROUND_OUT|GROUND_KERB)))return base;
 float grip=1.f-wtEase(3,10,fabsf(s->car.slide));
 float load=wtEase(.015f,.105f,fabsf(s->steering))*wtEase(40,100,s->car.speed);
 return base*(1.f+.10f*load*grip*unit(wtTrim(s,1)));
}
/* A strong spring can use the whole output limit and hide or cancel a hit.
   Ease it off for a moment so the knock keeps its share of the limit.
   Enhanced and Direct Drive only. Never raises any force. */
static void wtYield(WheelForces *f,float hit){
 float keep=1.f-.8f*unit(hit);
 f->spring*=keep;f->saturation*=keep;
}
static WheelForces raceForces(const WheelFrame *s,Uint32 now,float dt,const BoardFeel *board){
 const WheelCar *c=&s->car;float wheel=s->steering;
 WheelForces f={0};
 float master=share(s->vibration,defaults.vibration);
 float steer=share(s->force,defaults.force);
 float gearing=master*share(s->haptic[0],defaults.haptic[0]);
 float drift=share(s->haptic[1],defaults.haptic[1])*fminf(1,steer);
 float impacts=master*share(s->haptic[2],defaults.haptic[2]);
 float road=master*share(s->haptic[3],defaults.haptic[3])*wtTrim(s,2);
 float pace=fminf(c->speed/160,1),roll=fminf(c->speed/80,1),push=0;

 /* An impact restarts the crash counter or makes the slide jump. */
 float jump=c->slide-feel.lastSlide;
 int solid=c->crash>feel.crash+5; /* a crash. wtWallStep counts the walls */
 int hit=solid||(fabsf(jump)>25&&c->speed>20);
 int bump=s->method&&c->bumps!=feel.bumps;
 feel.bumps=c->bumps;
 int wall=s->method&&c->walls!=feel.walls;
 feel.walls=c->walls;
 /* The slide often jumps just before the wall is reported. Its push replaces
    that knock, which has no true side. */
 /* The contact counters already debounce a sustained scrape. Give a
    separate wall or a confirmed side priority over a slide transient.
    A later crash flag must not reverse the directional hit. */
 int accept=!feel.impactAt||now-feel.impactAt>250||wall||
   (bump&&(!feel.carHit||(!feel.wallHit&&c->bumpFlank&&
      (!feel.flank||c->bumpSide*feel.impact<0))||now-feel.impactAt>=90));
 if(bump||wall)
  fprintf(stderr,"[wheel] impact car %d wall %d / %s / previous %u ms / mix %.2f\n",
    c->bumps,c->walls,accept?"new cue":"within 250 ms, previous cue retained",
    feel.impactAt?now-feel.impactAt:0,impacts);
 if((hit||bump||wall)&&accept){
  float side=jump<0?1:jump>0?-1:feel.impact>0?-1:1;
  if(s->method){
   /* Prefer an actual board knock. Otherwise use the slide change or the
      side of the road. Do not invent a direction on a head-on impact. */
   if(board&&board->page>=0&&board->page<12&&fabsf(board->level)>.01f)side=board->level>0?-1:1;
   else if(fabsf(jump)>2)side=jump<0?1:-1;
   else if(!!(c->left&GROUND_OUT)!=!!(c->right&GROUND_OUT))side=(c->left&GROUND_OUT)?1:-1;
   else side=fabsf(wheel)>.03f?(wheel>0?-1:1):0;
  }
  feel.impactAt=now;feel.impact=side*(.35f+.5f*fminf(c->speed/150,1));
  /* Another car: the side it touched, and harder for a bigger jolt. Most
     contacts are light, so even those start well above a wall's softest. */
  feel.wallHit=wall;feel.carHit=wall||(bump&&(!solid||c->bumpFlank));feel.flank=wall||(feel.carHit&&c->bumpFlank);
  if(wall)feel.impact=c->wallSide*(.70f+.30f*c->wallPower);
  else if(feel.carHit)feel.impact=c->bumpSide*(.70f+.30f*c->bumpPower);
 }
 feel.crash=c->crash;feel.lastSlide=c->slide;
 if(!c->crash)feel.slide+=(c->slide-feel.slide)*fminf(dt/.05f,1);

 float sliding=unit((fabsf(feel.slide)-4)/20);
 f.spring=steer*(.10f+.45f*powf(pace,.7f))+drift*.25f*sliding;
 f.spring*=wtBend(s);
 f.saturation=f.spring*1.6f;
 if(sliding>0)f.centre=fminf(1,fmaxf(-1,-feel.slide/45))*.5f*fminf(drift,2);
 f.damper=steer*(.06f+.16f*(1-pace));

 unsigned any=c->left|c->right;
 int kerbs=(c->left&GROUND_KERB)&&(c->right&GROUND_KERB);
 int roughs=(c->left&GROUND_ROUGH)&&(c->right&GROUND_ROUGH);
 if(any&GROUND_KERB)shake(&f,road*roll*(kerbs?.30f:.22f),33);
 if(any&GROUND_ROUGH)shake(&f,road*roll*(roughs?.159f:.116f),70);
 if(any&GROUND_EDGE)shake(&f,road*roll*.058f,45);
 if(s->method){
  /* 0x2000 appears in road traces but its material is unconfirmed.
     Keep it distinct from the known rough and kerb masks. */
  if(any&0x2000)shake(&f,road*roll*.085f,58);
  if(any&GROUND_ROUGH)shake(&f,road*roll*(roughs?.24f:.17f),62-18*pace);
  /* Give a single tyre a distinct kerb pulse, then decay over 90 ms.
     Grass / rough and the road edge keep separate slower carriers. */
  float age=(float)(now-s->kerbAt);
  float tail=(any&GROUND_KERB)?1.f:s->kerbSides?unit(1.f-age/90.f):0.f;
  if(tail>0){
   int both=(any&GROUND_KERB)?kerbs:s->kerbSides==3;
   shake(&f,road*roll*(both?.48f:.39f)*tail,45-21*pace);
  }
  if(any&GROUND_EDGE)shake(&f,road*roll*.105f,49);
  if(board&&board->page>=12)shake(&f,road*roll*.25f*fabsf(board->knock),38);
 }
 f.terrain=f.sine;
 shake(&f,road*.015f*pace,25);
 feel.seed=feel.seed*1664525u+1013904223u;
 float white=(feel.seed>>8)/(float)(1u<<24)*2-1;
 feel.noise+=(white-feel.noise)*fminf(dt/.06f,1);
 if(any&GROUND_ROUGH)push+=road*roll*.130f*feel.noise;
 /* Off the road, pull towards the side the car left it by. */
 int outL=!!(c->left&GROUND_OUT),outR=!!(c->right&GROUND_OUT);
 if(outL!=outR)feel.outside=outR?1:-1;
 else if(!outL)feel.outside=0;
 else if(!feel.outside)feel.outside=wheel<0?-1:1;
 if(feel.outside)push+=road*roll*.10f*feel.outside;
 else push+=road*roll*.06f*(!!(c->right&GROUND_KERB)-!!(c->left&GROUND_KERB));

 if(c->revs>500)shake(&f,master*(.02f+.03f*c->throttle)*(1-.7f*pace),60000/c->revs);
 if(c->gear!=feel.gear){
  if(feel.gear>0&&c->gear>0&&c->speed>5){feel.shiftAt=now;feel.shiftSign=c->gear>feel.gear?1:-1;}
  feel.gear=c->gear;
 }
 if(feel.shiftAt&&now-feel.shiftAt<100)
  push+=gearing*.10f*feel.shiftSign*sinf((now-feel.shiftAt)*6.2831853f/100);
 if(feel.impactAt&&now-feel.impactAt<500){
  float age=(now-feel.impactAt)/1000.f;
  f.contact=s->method&&s->source==FEEL_PHYSICS&&impacts>0&&age<.3f;
  /* Swing back once so the knock is felt even when it starts in the same
     direction as the spring. A head-on hit has no side, so keep it softer. */
  if(s->method){
   float knock=feel.impact!=0?feel.impact:feel.carHit?.65f:.45f;
   /* A car's knock is slower and lasts longer, so it moves the rim more. */
   float swing=feel.carHit?.16f:.13f,fade=feel.carHit?.18f:.12f;
   /* Side to side or a wall: one push away from it, no swing back. */
   if(feel.flank)push+=impacts*knock*(age<.09f?1.f:expf(-(age-.09f)/.12f));
   else push+=impacts*knock*cosf(age*6.2831853f/swing)*expf(-age/fade);
  }else push+=impacts*feel.impact*expf(-age/.12f);
  shake(&f,impacts*(feel.flank?.20f:s->method?.48f:.25f)*expf(-age/.15f),40);
  if(s->method&&impacts>0)wtYield(&f,expf(-age/(feel.carHit?.25f:.18f))*1.25f);
 }
 /* Pages 12 to 15 are the road's, the others knocks. + is left there. */
 if(board&&board->page>=0)push-=board->level*(board->page>=12?road*.35f:impacts*.5f);
 f.tyre=wtTyreCue(s,dt,feel.slide,hit||bump||wall);
 /* CSL DD: unload at breakaway, then smoothly recover the existing
    Tyre Off response in a sustained slide. Fade before both release
    multipliers and wtMix. Never bypass centre trim or the output cap. */
 if((s->cslDrift||s->r3Load)&&f.tyre<0)f.tyre*=1.f-wtEase(12.f,32.f,fabsf(feel.slide));
 /* Keep the established tyre unloading, but retain nearly half the
    countersteer target at maximum release (previously one fifth).
    The transition no longer depends on crossing the steering dead zone. */
 /* R3 keeps the drift target. wtMix already unloads the tyre once. */
 if(f.tyre<0&&sliding>0&&!s->r3Load){
  float release=unit(-f.tyre/.42f)*sliding;
  float driftPart=drift*.25f*sliding;
  float keep=1.f-release*driftPart/fmaxf(.001f,driftPart+steer*(.10f+.45f*powf(pace,.7f)));
  f.spring*=keep;f.saturation*=keep;
  f.centre*=1.f-.52f*release;
 }
 f.position=wheel;f.pace=pace;f.assist=unit(steer);
 f.constant=push;
 if(f.sine!=f.terrain||hit)f.terrain=0;
 return f;
}
/* Held lightly in the centre. Each move of the menu knocks against the turn
   that made it, or from alternate sides when the wheel is straight. */
static int wtNeedsMenuSpring(int menu,int race,int activeDriver,int method,int force,WheelForces f){
 return menu&&!race&&activeDriver&&method&&force>0&&(f.spring<=0||f.saturation<=0);
}
/* Car selection has no usable cabinet spring on some R3 setups.
   Keep this separate from race gain, menus outside SELECT and Original. */
static int wtR3Select(int model,int mode,int race,int source,int method){
 return model==WT_R3&&mode==10&&!race&&source==FEEL_PHYSICS&&method!=WT_CLASSIC;
}
static WheelForces menuForces(const WheelFrame *s,Uint32 now){
 WheelForces f={0};
 float steer=share(s->force,defaults.force),master=share(s->vibration,defaults.vibration);
 f.spring=(s->r3Select?.32f:s->menu?.10f:.08f)*steer;f.saturation=f.spring*1.5f;f.damper=(s->menu?.03f:.02f)*steer;
 int moves=SDL_AtomicGet(&menuMoves),choices=SDL_AtomicGet(&menuChoices);
 if(moves!=feel.moves||choices!=feel.choices){
  feel.choice=choices!=feel.choices;feel.notchAt=now;
  feel.notchSign=s->steering>.05f?-1:s->steering<-.05f?1:feel.notchSign<0?1:-1;
  feel.moves=moves;feel.choices=choices;
 }
 Uint32 age=now-feel.notchAt;
 if(!s->menu&&feel.notchAt&&age<60){
  float v=master*(feel.choice?.12f:.08f);
  if(age<(feel.choice?50u:35u))f.constant=v*feel.notchSign;
  shake(&f,v*.6f,feel.choice?25:15);
 }
 return f;
}
/* The board's own forces. At the page's defaults, exactly what the game asks. */
static WheelForces boardForces(const WheelFrame *s,const BoardFeel *b){
 float steer=share(s->force,defaults.force),master=share(s->vibration,defaults.vibration);
 int kind=b->page>=12?3:2;
 WheelForces f={0};
 if(s->race)steer*=wtBend(s);
 if(s->race&&kind==3)master*=wtTrim(s,2);
 float kick=-b->knock;
 if(s->race&&s->source==FEEL_ORIGINAL&&b->page>=0&&kind==2&&fabsf(s->contactSide)==1.f)
  kick=copysignf(fabsf(kick),s->contactSide);
 f.constant=-b->torque*steer+kick*master*share(s->haptic[kind],defaults.haptic[kind]);
 f.spring=b->spring*steer;f.saturation=b->saturation*steer;f.centre=b->centre;
 f.damper=b->damper*steer;f.sine=b->sine*master;f.period=b->period;
 return f;
}
/* One pass over both wheels. Returns the time until the next one. */
static int wheelStep(const WheelFrame *s,Uint32 now){
 int wait=s->method?5:10,age=(int)(now-s->at);
 /* A stuck game lets the wheel go. Forces return over 400 ms after any break. */
 float scale=age>125?0:unit((int)(now-s->since)/400.f);
 static Uint32 since;
 if(since!=s->since){ /* what happened during the break is not felt later */
  since=s->since;feel.seat=-1;
  feel.moves=SDL_AtomicGet(&menuMoves);feel.choices=SDL_AtomicGet(&menuChoices);
 }
 for(int slot=0;slot<2;slot++){
  if(s->seat[slot]<0)continue;
  WheelForces f;BoardFeel b;
  or2_board_feel(s->seat[slot],now,&b);
  if(b.page>=0&&b.next<wait)wait=b.next<1?1:b.next;
  if(s->source==FEEL_ORIGINAL){
   /* Only the active seat owns the captured car contact. */
   if(s->contactSide&&(slot!=s->slot||now-s->contactAt>=120)){
    WheelFrame neutral=*s;neutral.contactSide=0;f=boardForces(&neutral,&b);
   }else f=boardForces(s,&b);
   if(s->race&&wt.t300Arc&&wheels[slot].model==300&&s->force>0)
    f.assist=unit(share(s->force,defaults.force));
   /* Some selection pages publish no spring. Use the existing light
      menu force only for the active driver and never in a race. */
   if(wtNeedsMenuSpring(s->menu,s->race,slot==s->slot,s->method,s->force,f))
    f=menuForces(s,now);
   if(s->method&&s->race&&s->haptic[2]>0&&b.page>=0&&b.page<12)wtYield(&f,fabsf(b.knock)*2.5f);
  }
  else if(s->race){
   const WheelCar *c=&s->car;int seat=s->seat[slot];
   if(feel.seat!=seat){
    feel.bumps=c->bumps;feel.walls=c->walls;feel.seat=seat;feel.gear=c->gear;feel.crash=c->crash;feel.slide=feel.lastSlide=c->slide;
    feel.outside=0;feel.trail=feel.priorSteer=feel.flex=feel.noise=feel.impact=0;feel.shiftAt=feel.impactAt=0;feel.last=now;
   }
   float dt=fminf((int)(now-feel.last)/1000.f,.1f);feel.last=now;
   f=raceForces(s,now,fmaxf(dt,0),s->source==FEEL_COMBINED?&b:NULL);
  }else f=menuForces(s,now);
  if(s->source==FEEL_ORIGINAL||!s->race)feel.seat=-1;
  if(s->race||s->source==FEEL_ORIGINAL){ /* a race's clicks are no menu's */
   feel.moves=SDL_AtomicGet(&menuMoves);feel.choices=SDL_AtomicGet(&menuChoices);
  }
  f.clipped=fabsf(f.constant)>1||f.spring>1||f.saturation>1||f.damper>1||f.sine>1;
  f.constant=fminf(1,fmaxf(-1,f.constant))*scale;f.spring=unit(f.spring)*scale;
  f.saturation=unit(f.saturation)*scale;f.damper=unit(f.damper)*scale;f.sine=unit(f.sine)*scale;
  int tune=s->race&&s->source!=FEEL_ORIGINAL?s->tuning:1;
  f.race=s->race;f.assist*=scale;
  if(s->method)wtMixSend(slot,&f,tune,s->steering,s->at);
  else wheelSend(slot,&f,tune);
  if(slot==s->slot){
   static float push,sine,spring,load,release;static Uint32 told,session;
   if(session!=s->since){load=release=0;session=s->since;}
   load=fmaxf(load,f.tyre);release=fmaxf(release,-f.tyre);
   static int reported=-1;
   if(s->tyreFeel!=reported){
    reported=s->tyreFeel;
    fprintf(stderr,"[wheel] tyre feel %d (0 off, 1 light, 2 medium, 3 strong, 4 advanced) / source %d\n",reported,s->source);
   }
   push=fmaxf(push,fabsf(f.constant));sine=fmaxf(sine,f.sine);spring=fmaxf(spring,f.spring);
   if(!told)told=now;
   if(now-told>=20000){
    fprintf(stderr,"[wheel] %s, 20 s peaks: push %.2f spring %.2f shake %.2f\n",
     s->source==FEEL_ORIGINAL?"original":s->source==FEEL_COMBINED?"combined":"physics",push,spring,sine);
    if(s->tyreFeel)fprintf(stderr,"[wheel] tyre feel %d / requested spring change before limits +%.1f%% -%.1f%%\n",s->tyreFeel,100*load,100*release);
    push=sine=spring=load=release=0;told=now;
   }
  }
 }
 return wait;
}

static SDL_sem *wheelDone;
static SDL_atomic_t wheelQuit;
void or2_wheel_wake(void){
 if(wheelWake&&SDL_AtomicGet(&wheelLive)&&SDL_SemValue(wheelWake)<1)SDL_SemPost(wheelWake);
}
static int wheelThread(void *unused){
 (void)unused;
 SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
 int wait=10;
 while(!SDL_AtomicGet(&wheelQuit)){
  wtRetryStops();
  if(SDL_AtomicGet(&testActive))wtWatchTest();
  if(!wtPower()&&SDL_AtomicGet(&wheelLive))wheelStop();
  if(SDL_AtomicGet(&wheelLive)){
   /* Drain an in-flight snapshot before releasing an old device.
      The SDL joystick lock is recursive, as in the other SDL calls. */
   SDL_LockJoysticks();
   if(SDL_AtomicGet(&wheelLive)){
    SDL_AtomicLock(&frameLock);WheelFrame s=wheelFrame;SDL_AtomicUnlock(&frameLock);
    wait=wheelStep(&s,SDL_GetTicks());
   }
   SDL_UnlockJoysticks();
   SDL_SemWaitTimeout(wheelWake,wait);
  }else SDL_SemWaitTimeout(wheelWake,SDL_AtomicGet(&testActive)?10:65);
 }
 wheelStop();wheelClose(0);wheelClose(1);SDL_SemPost(wheelDone);
 return 0;
}
static void wheelExit(void){
 SDL_AtomicSet(&wheelQuit,1);SDL_SemPost(wheelWake);
 SDL_SemWaitTimeout(wheelDone,500);
}
static int wheelThreadStart(void){
 static int started;if(started)return 1;
 wheelWake=SDL_CreateSemaphore(0);wheelDone=SDL_CreateSemaphore(0);
 SDL_Thread *t=wheelWake&&wheelDone?SDL_CreateThread(wheelThread,"Wheel",NULL):NULL;
 if(!t){
  fprintf(stderr,"[wheel] no thread: %s\n",SDL_GetError());
  if(wheelWake)SDL_DestroySemaphore(wheelWake);
  if(wheelDone)SDL_DestroySemaphore(wheelDone);
  wheelWake=wheelDone=NULL;return 0;
 }
 SDL_DetachThread(t);atexit(wheelExit);started=1;return 1;
}
/* Pack1's cues for a menu's cursor, the car and course carousels, a choice. */
void or2_cue(unsigned sheet,unsigned cue){
 if(sheet!=rd32(GVA(0x85a578c)+4))return;
 if(cue==4||cue==49||cue==50)SDL_AtomicAdd(&menuMoves,1);
 if(cue==52)SDL_AtomicAdd(&menuChoices,1);
}
/* Temporary A/B output only. No configuration is committed in this page.
   Only an explicit spring or pulse action can start a finite test. */
typedef struct {
 int method,slot,result[3][2],tested,kind;
} WTCompare;
static WTCompare comparison={.slot=-1,.tested=-1};
static void wtCompareEnd(void){
 int slot=comparison.slot;
 if(slot<0)return;
 comparison.slot=-1;
 wheelStop();
 if(wtPower()&&wheelReady(slot)&&!wheels[slot].pending&&g_pad[slot]&&wtPad(g_pad[slot])&&
    SDL_GameControllerGetAttached(g_pad[slot])&&wtBindingAllowed(slot)&&
    wtPack(wheels[slot].control)==wtPack(current.output))return;
 wheelClose(slot);
 if(g_pad[slot]&&wtPad(g_pad[slot])&&SDL_GameControllerGetAttached(g_pad[slot]))
  wheelOpen(slot);
}
static void wtCompareBegin(void){
 wtCompareEnd();wheelStop();
 comparison=(WTCompare){.method=draft.output.method,.slot=-1,.tested=-1};
}
static void wtCompareRun(int slot,int spring){
 int method=comparison.method;
 WTControl preview=draft.output;preview.method=method;
 int result=0;
 wheelStop();
 if(comparison.slot!=slot)wtCompareEnd();
 if(slot>=0&&slot<2&&wtPad(g_pad[slot])&&SDL_GameControllerGetAttached(g_pad[slot])&&
    wtPower()&&(!split_id||slot==split_id-1)){
  comparison.slot=slot;
  if(wheelReady(slot)&&!wtBindingAllowed(slot)){
   wheelClose(slot);
  }else if(!wheelReady(slot)||wtPack(wheels[slot].control)!=wtPack(preview)){
   wheelOpenAs(slot,preview);
  }
  if(wheelReady(slot)&&wtPower()&&wtPack(wheels[slot].control)==wtPack(preview))
   result=wheelTest(slot,spring,spring?draft.force:draft.vibration);
 }
 comparison.tested=method;comparison.kind=spring;
 comparison.result[method][spring]=result?result:-1;
 fprintf(stderr,"[wheel] compare method %d %s / menu result %d / cap %d%%\n",
    method,spring?"spring":"pulse",result,wt.gain<5?wt.gain:5);
}
static void wheelFeedbackHint(wchar_t *sub,int slot,int row,int result,int strength){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 const wchar_t *msg=NULL;
 if(!wtPad(g_pad[slot]))msg=L"No wheel on this seat";
 else if(!wt.gain)msg=L"Game FFB off / Driver spring may remain";
 else if(SDL_AtomicGet(&wheelCut))msg=L"FFB stopped / Restart to reset";
 else if(wtLimitedX(w->model)&&w->control.method!=WT_DIRECT)msg=L"Apply Direct Drive / verified X only";
 else if(!wheelReady(slot))msg=w->needsSoftware?L"No driver spring / Select Enhanced":L"Steering only / Check runtime log";
 else if(wtPack(draft.output)!=wtPack(w->control))msg=L"Apply the new method before testing";
 else if(row==9||row==12){
  if(row==12&&(!strength||!wt.spring))msg=L"Raise steering force and spring";
  else if(!strength)msg=L"Raise vibration master to test";
  else if(row==12&&w->control.method&&w->control.centre==3)msg=L"Enable dynamic centring first";
  else if(!w->control.method&&row==9&&w->id[W_SINE]<0)msg=L"Driver has no sine effect";
  else if(result==6)msg=L"Driver playing / Verify force at rim";
  else if(result==7)msg=L"Test sent / Driver reports idle";
  else if(result==1)msg=L"Test sent / Status unknown";
  else if(result==2)msg=L"Test failed / Check runtime log";
  else if(w->control.method&&row==12)msg=L"Turn slightly / 600 ms / 5% max";
  else msg=row==12?L"Hold slightly off centre / 5% max":L"Short wheel pulse / 5% max";
 }
 if(msg)wcscpy(sub,msg);
 else swprintf(sub,128,L"FFB %ls / Limit %d%% / F8 stops",w->playing?L"used":L"ready",wtRaceCap(w));
 SDL_UnlockJoysticks();
}
/* Stop the effects, not the input device. SDL2 can lose the shared
   DirectInput acquisition if we close and immediately reopen on resume.
   Removal closes the slot in pad_event. A new snapshot fades in from zero. */
typedef struct {int racing,pending,resume,watch;Uint32 at;} WTBoundary;
static WTBoundary wtBoundary;
static int wtTransition(WTBoundary *b,int race,int loading,int focus){
 if(!race||loading){*b=(WTBoundary){0};return 0;}
 if(!b->racing)b->pending=1;
 else if(b->resume)b->pending=2;
 b->resume=0;b->racing=1;
 if(!focus||!b->pending)return 0;
 int why=b->pending;b->pending=0;
 return why;
}
static void wtStateReport(int i,const char *event){
 SDL_LockJoysticks();
 Wheel *w=&wheels[i];
 fprintf(stderr,"[wheel] P%d %s / method %d ready %d status %d cut %d / checks %u idle %u recovered %u unknown %u / DI starts %u updates %u\n",
   i+1,event,w->control.method,wheelReady(i),w->driver,SDL_AtomicGet(&wheelCut),
   w->checks[0]+w->checks[1]+w->checks[2]+w->checks[3],
   w->idle[0]+w->idle[1]+w->idle[2]+w->idle[3],
   w->recovered[0]+w->recovered[1]+w->recovered[2]+w->recovered[3],
   w->unknown[0]+w->unknown[1]+w->unknown[2]+w->unknown[3],
   w->native.starts,w->native.updates);
 SDL_UnlockJoysticks();
}
static void wtRaceBoundary(int race,int loading,int focus){
 WTBoundary *b=&wtBoundary;
 int why=wtTransition(b,race,loading,focus);
 if(why){
  wheelStop();
  b->watch=0;
  for(int i=0;i<2;i++){
   if((split_id&&i!=split_id-1)||!g_pad[i]||!wtPad(g_pad[i])||!SDL_GameControllerGetAttached(g_pad[i]))continue;
   wtStateReport(i,why==1?"race entry":"pause resume");
   Wheel *w=&wheels[i];
   if(!wtPower()||w->pending)continue;
   if(wheelReady(i)&&!wtBindingAllowed(i)){
    fprintf(stderr,"[wheel] P%d device identity changed, output disabled\n",i+1);
    wheelClose(i);continue;
   }
   int keep=wheelReady(i)&&w->control.method==current.output.method;
   if(!keep)wheelOpen(i);
   if(!wheelReady(i)||!wtPower()){wtStateReport(i,"output unavailable");continue;}
   /* Keep uploaded effects and the last parameters. Stop cleared on[],
      so the next nonzero command calls RunEffect. Clear stale diagnostics. */
   SDL_LockJoysticks();
   w->driver=-1;w->playing=0;w->hasTrace=0;
   memset(w->logged,0,sizeof w->logged);
   memset(w->checks,0,sizeof w->checks);
   memset(w->idle,0,sizeof w->idle);
   memset(w->unknown,0,sizeof w->unknown);
   memset(w->recovered,0,sizeof w->recovered);
   SDL_UnlockJoysticks();
   wtStateReport(i,keep?"binding retained":"binding restored");
   if(w->model==WT_R3&&w->control.method==WT_CLASSIC)
     fprintf(stderr,"[wheel] R3 Classic uses a driver spring. If centring is absent compare Enhanced at the same limit.\n");
   b->watch|=1<<i;
  }
  b->at=SDL_GetTicks();
 }
 if(b->watch&&SDL_GetTicks()-b->at>=1500){
  for(int i=0;i<2;i++)if(b->watch&(1<<i))wtStateReport(i,"first 1500 ms");
  b->watch=0;
 }
}
static void wheel_effects(void){
 if(wtActive&&wt.gain)for(int j=0;j<2;j++)if(wheels[j].requested&&wtPack(wheels[j].control)!=wtPack(current.output)){
  wheelStop();wtApplyMethod(0);break;
 }

 int seat=driver_id(),slot=pad_slot(seat),mode=rd32(GVA(0x8303cf4)),race=inRace();
 or2_board_tick(race,seat);
 /* Modes below 10 are the attract, its demo race included. */
 int focus=wtActive&&wtPower();
 wtRaceBoundary(race,retry_loading(),focus);
 focus=wtActive&&wtPower();
 WheelFrame s={.seat={-1,-1},.slot=slot,.race=race,.menu=mode==10||mode==13};
 /* Use cabinet menu feel when available. Physics otherwise holds a
    steady light spring during selection without extra selection knocks. */
 s.source=or2_board_on()&&!or2_board_starting()?(s.menu&&!race?FEEL_ORIGINAL:current.wheel):FEEL_PHYSICS;
 if(wtR3Select(wheels[slot].model,mode,race,current.wheel,current.output.method)){
  s.r3Select=1;s.source=FEEL_PHYSICS;
 }
 if(g_pad[slot]&&wheelReady(slot))s.seat[slot]=seat;
 /* On the cabinet the other seat's wheel moves too. */
 if(s.source==FEEL_ORIGINAL&&!split_id&&!current.shared&&g_pad[0]&&g_pad[!slot]&&wheelReady(!slot))s.seat[!slot]=!seat;
 /* Compare the car and board at the source, independently of whether
    a wheel is connected. No force output is enabled by diagnostics. */
 if(race&&g_frame%120==0&&(wtActive||getenv("OR2_PROBE"))){
  unsigned a=GVA(0x8279da0);
  BoardFeel b={0};b.page=-1;
  if(or2_board_on())or2_board_feel(seat,SDL_GetTicks(),&b);
  fprintf(stderr,"[wheel] source %d tick %u speed raw %d HUD %.1f slide %.1f surfaces %x/%x board %d spring %.3f damper %.3f torque %.3f page %d sample %.3f\n",
    s.source,g_frame,(int)rd32(a+0x3ac),rdss(a+0x3b0),(int16_t)rd16(a+0x172)*(360.f/65536),
    rd32(a+0x404),rd32(a+0x408),or2_board_on(),b.spring,b.damper,b.torque,b.page,b.knock);
 }
 if(race&&g_frame%120==0&&getenv("OR2_PROBE")){
  unsigned a=GVA(0x8279da0);
  fprintf(stderr,"[ffb-probe] speed %d HUD %.1f revs %.1f\n",(int)rd32(a+0x3ac),rdss(a+0x3b0),rdss(a+0x3d4)*10);
 }
 int haveSeat=s.seat[0]>=0||s.seat[1]>=0;
 if(wtActive&&wt.gain&&race){
  static int prev=-1;
  int reason=!haveSeat?1:!focus?2:retry_loading()?3:0;
  if(reason!=prev){
   fprintf(stderr,"[wheel] race P%d / %s / source %d\n",slot+1,
     reason==1?"no active FFB device":reason==2?"focus lost or cut":reason==3?"reloading":"output enabled",s.source);
   if(!reason)fprintf(stderr,"[wheel] race settings / model %d / source %d / output %d / limit %d%% / range %d%% / centre %d%% corner %d%% road %d%% / force %d vibration %d tyre %d\n",
     wheels[slot].model,s.source,current.output.method,wtRaceCap(&wheels[slot]),
     wt.t300Arc?27000/wt.t300Arc:wt.range,100+10*current.trim[0],100+10*current.trim[1],100+10*current.trim[2],
     current.force,current.vibration,s.source==FEEL_ORIGINAL?0:current.tyreFeel);
   prev=reason;
  }
 }
 if(!haveSeat||!focus||mode<10||retry_loading()){wheelStop();return;}
 if(race){
  unsigned car=GVA(0x8279da0);
  WheelCar c={(float)(int32_t)rd32(car+0x3ac),rdss(car+0x3d4)*10,rdss(car+0x3e4),
   (int16_t)rd16(car+0x172)*(360.f/65536),(int32_t)rd32(car+0x3c0),rd8(car+0x43b),
   (rd8(car+6)&2)!=0,rd32(car+0x404),rd32(car+0x408)};
  if(!(c.speed>=0&&c.speed<600)||!(c.revs>=0&&c.revs<20000)){
   static int reported;
   if(!reported){fprintf(stderr,"[wheel] invalid speed %.1f or revs %.1f, suspending forces\n",c.speed,c.revs);reported=1;}
   wheelStop();return;
  }
  if(!(c.throttle>=0&&c.throttle<=1))c.throttle=0;
  static WTBump bump={.touching=1};
  int corner[4]={rd32(car+0x6c8)|rd32(car+0x590)|rd32(car+0x664),rd32(car+0x6cc)|rd32(car+0x5c4)|rd32(car+0x698),
   rd32(car+0x6d0)|rd32(car+0x528)|rd32(car+0x5fc),rd32(car+0x6d4)|rd32(car+0x55c)|rd32(car+0x630)};
  float v[3]={rdss(car+0x24),rdss(car+0x28),rdss(car+0x2c)};
  /* The edge of our box the other car's corners crossed, and the edge of
     its box ours did. It is found the way GetEventWork finds it. */
  int flank=0;unsigned id=rd32(car+0xe84),other=0;
  if((rd8(car+6)&1)&&id<0x191)other=rd32(GVA(0x82745e4)+id*0x38);
  if(other<0x10000||other>0xaffff000u)other=0;
  for(int k=0;(rd8(car+6)&1)&&k<4;k++){
   unsigned box=k==0?car+0x528:k==1?car+0x5fc:!other?0:k==2?other+0x528:other+0x714;
   if(!box||(k==1&&rd8(car+0x4e9)<1)||(k==3&&rd8(other+0x4e9)<2))continue;
   int hit[4],edge[4];
   for(int i=0;i<4;i++){hit[i]=rd32(box+i*0x34);edge[i]=rd32(box+i*0x34+4);}
   flank+=wtBumpEdges(hit,edge);
  }
  static Uint32 bumpAt;static WTWall wall;
  if(SDL_GetTicks()-bumpAt>125){bump.touching=bump.flanked=1;wall.clear=0;}
  bumpAt=SDL_GetTicks();
  int bumps=bump.bumps;
  wtBumpStep(&bump,1,rd8(car+6)&1,corner,flank>0,v,c.speed);
  if(bump.bumps!=bumps)
   fprintf(stderr,"[wheel] car hit %d, %s, push %+.0f, strength %.2f, %.0f km/h\n",bump.bumps,bump.flank?"side":"front or back",bump.side,bump.power,c.speed);
  c.bumps=bump.bumps;c.bumpSide=bump.side;c.bumpPower=bump.power;c.bumpFlank=bump.flank;
  int walls=wall.hits;
  wtWallStep(&wall,1,rd8(car+6)&2,rd8(car+0x439),v,c.speed);
  if(wall.hits!=walls)
   fprintf(stderr,"[wheel] wall hit %d, push %+.0f, strength %.2f, %.0f km/h\n",wall.hits,wall.side,wall.power,c.speed);
  c.walls=wall.hits;c.wallSide=wall.side;c.wallPower=wall.power;
  s.car=c;
 }
 if(wtPad(g_pad[slot]))s.steering=wtSteering(g_pad[slot])/32767.f;
 s.cslDrift=race&&wheels[slot].model==WT_FANATEC&&current.wheel==FEEL_PHYSICS;
 s.r3Load=race&&wheels[slot].model==WT_R3&&current.wheel==FEEL_PHYSICS;
 s.tyreFeel=current.wheel==FEEL_ORIGINAL?0:current.tyreFeel;
 memcpy(s.trim,current.trim,sizeof s.trim);
 s.method=current.output.method;s.tuning=current.ffbTune;s.force=current.force;s.vibration=current.vibration;memcpy(s.haptic,current.haptic,sizeof s.haptic);
 s.at=SDL_GetTicks();
 SDL_AtomicLock(&frameLock);
 s.since=SDL_AtomicGet(&wheelLive)&&s.at-wheelFrame.at<=125?wheelFrame.since:s.at;
 wtContactFrame(&s,&wheelFrame);
 wheelFrame=s;
 SDL_AtomicUnlock(&frameLock);
 SDL_AtomicSet(&wheelLive,1);
 for(int i=0;i<2;i++)if(s.seat[i]<0&&wheelReady(i))wheelRelease(i);
 or2_wheel_wake();
}
