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
enum {GROUND_KERB=0x8014,GROUND_ROUGH=0x2000008,GROUND_EDGE=0xc00,GROUND_OUT=GROUND_ROUGH|GROUND_EDGE};
/* Constant: + pushes right. Centre: -1 left .. 1 right. The rest: 0..1. */
typedef struct {float constant,spring,saturation,centre,damper,sine,period,terrain;int race;} WheelForces;
static float unit(float v){return fminf(1,fmaxf(0,v));}
#include "or2_torque.h"
typedef struct {
 WTNative native;
 WTFilter filter;
 WTControl control;
 int requested,driver,hasTrace,lastKind,needsSoftware;
 float axisPeak,wavePeak,tracePeak,lastAngle;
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
  if(w->dev)SDL_HapticClose(w->dev);
  wtDIRelease(&w->native);
 }
 memset(w,0,sizeof *w);
 SDL_UnlockJoysticks();
}
static int wheelThreadStart(void);
/* SDL2's DirectInput steering selector forces one axis and a zero
   direction vector. For these single-axis G HUB devices the Cartesian
   selector still uses exactly one axis and can specify a unit vector.
   Never select Cartesian on multi-axis devices (it would include pedals). */
static int wheelUseX(int vid,int pid,int axes){
 if(axes!=1||vid!=0x046d)return 0;
 int model=wtIdentify(vid,pid,NULL);
 return model==920||model==923||model==WT_RS50;
}
static int wheelReady(int slot){
 return wheels[slot].dev!=NULL||wheels[slot].native.effect!=NULL;
}
static void wheelOpenAs(int slot,WTControl output){
 static const Uint16 kinds[W_COUNT]={SDL_HAPTIC_CONSTANT,SDL_HAPTIC_SPRING,SDL_HAPTIC_DAMPER,SDL_HAPTIC_SINE};
 SDL_Joystick *joy=SDL_GameControllerGetJoystick(g_pad[slot]);
 wheelClose(slot);
 /* Both split-screen windows open both pads. Only its owner drives a wheel. */
 if(split_id&&slot!=split_id-1)return;
 if(!wtPad(g_pad[slot])||SDL_AtomicGet(&wheelCut))return;
 if(!wt.gain){fprintf(stderr,"[wheel] game FFB off, driver centring unchanged\n");return;}
 Wheel *w=&wheels[slot];
 w->control=output;w->requested=1;w->driver=-1;
 int method=w->control.method;
 int vid=SDL_JoystickGetVendor(joy),pid=SDL_JoystickGetProduct(joy);
 w->model=wtOutputModel(vid,pid,SDL_JoystickName(joy));
 if(!w->model||!SDL_JoystickGetAttached(joy)){
  fprintf(stderr,"[wheel] %04x:%04x unavailable or input only\n",vid,pid);return;
 }
 if(w->model==WT_RS50||w->model==WT_R12){
  int ix=-1;
  for(int j=0;j<SDL_NumJoysticks();j++)if(SDL_JoystickGetDeviceInstanceID(j)==SDL_JoystickInstanceID(joy)){ix=j;break;}
  if(!wtCanForce(ix)){fprintf(stderr,"[wheel] ambiguous direct drive device\n");return;}
  fprintf(stderr,"[wheel] %s %04x:%04x / race boost %d%% / spring %d%% / damping %d%%\n",
    wtPreset(w->model)->name,vid,pid,100+25*w->control.boost,wt.spring,wt.damper);
 }
 fprintf(stderr,"[wheel] method %s / model %d / %d deg / minimum %d%% of limit %d%%\n",
    method==2?"Direct Drive":method?"Enhanced":"Classic",w->model,
    wtDegrees(w->model,w->control),wtMinimum(w->model,w->control),wt.gain);
 if(method==WT_DIRECT){
  SDL_SysWMinfo info;SDL_VERSION(&info.version);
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
 SDL_Haptic *dev=SDL_HapticOpenFromJoystick(joy);
 if(!dev){fprintf(stderr,"[wheel] cannot open: %s\n",SDL_GetError());return;}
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
  if(wtPack(w->control)!=wtPack(current.output))w->hasTrace=0;
  w->control=current.output;
  SDL_UnlockJoysticks();
 }
}
/* Never forget a failed stop. The finite driver lease remains in force even
   if the process exits, hangs, loses the device or cannot send another stop. */
static void wtHalt(Wheel *w){
 if(w->testing&&w->control.method)
  fprintf(stderr,"[wheel] end test peak %.3f%% at %+.1f deg / driver %d\n",w->tracePeak*100,w->lastAngle,w->driver);
 w->testing=0;w->filter=(WTFilter){0};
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
             (changed&&(w->model==920||w->model==923)));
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
  if(!failed&&dropped&&(w->driver=wheelStatus(w,i))>0)w->recovered[i]++;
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
static void wtRecord(Wheel *w,float axis,float shake,float angle,int test){
 float peak=fabsf(axis)+shake;
 if(!w->hasTrace||w->lastKind!=test||peak>w->tracePeak){
  w->tracePeak=peak;w->axisPeak=axis;w->wavePeak=shake;w->lastAngle=angle;
  w->lastKind=test;w->hasTrace=1;
 }
}
static int wtNativeSend(Wheel *w,float torque,Uint32 now,float pos){
 int raw;
 if(torque!=0&&(!wtDIAxis(&w->native,&raw)||fabsf(wtSteer(&wt,raw)/32767.f-pos)>.15f)){
  fprintf(stderr,"[wheel] DirectInput axis lost or out of sync with SDL, stopping output\n");
  w->driver=-2;SDL_AtomicSet(&wheelCut,1);wtHalt(w);return 0;
 }
 if(!wtDIWrite(&w->native,torque,wt.gain,now)){
  w->driver=-2;SDL_AtomicSet(&wheelCut,1);wtHalt(w);return 0;
 }
 w->driver=w->native.lastStatus;if(w->driver==1)w->playing=1;
 return 1;
}
static void wtMixSend(int slot,const WheelForces *f,int setting,float pos,Uint32 sample){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(wheelReady(slot)&&SDL_AtomicGet(&wheelLive)&&wtPower()&&!w->pending){
  Uint32 now=SDL_GetTicks();
  int native=w->native.effect!=NULL;
  int software=native||w->id[W_SINE]<0;
  WTMix r=wtMix(&w->filter,w->model,w->control,f,pos,now,sample,
                wheelTune(w->model,setting),wtLimit(),software);
  if(native)wtNativeSend(w,r.torque,now,pos);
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
  wtRecord(w,r.torque,r.wave,wtAngle(w->model,w->control,pos),0);
  if(now-w->reportAt>=5000){
   fprintf(stderr,"[wheel] %s peak request %+.3f%% wave %.3f%% at %+.1f deg / driver %d / cap %d%%\n",
    native?"DirectInput":"Enhanced",w->axisPeak*100,w->wavePeak*100,w->lastAngle,w->driver,wt.gain);
   w->reportAt=now;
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
  float limit=wt.gain*.01f;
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
 if(!w->control.method)return age<150;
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
  if(!wtNativeSend(w,torque,now,pos))return 0;
 }else{
  SDL_HapticEffect e=w->sent[W_CONSTANT];
  e.constant.level=(Sint16)-level(torque);
  if(SDL_HapticUpdateEffect(w->dev,w->id[0],&e)<0||SDL_HapticRunEffect(w->dev,w->id[0],1)<0){
   w->on[0]=1;w->driver=-2;SDL_AtomicSet(&wheelCut,1);return 0;
  }
  w->sent[0]=e;w->on[0]=1;w->driver=wheelStatus(w,0);
 }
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
 int wall;
 unsigned left,right;             /* ground codes under each side */
} WheelCar;
enum {FEEL_PHYSICS,FEEL_ORIGINAL,FEEL_COMBINED};
/* What the game thread hands to the wheel thread. */
typedef struct {
 unsigned kerbSides;Uint32 kerbAt;
 int source,race,menu,tuning,method;    /* menu: car or course selection */
 int seat[2];             /* the seat each slot's wheel belongs to, -1 for none */
 int slot;                /* the driver's */
 int force,vibration,haptic[5];
 float steering;
 Uint32 at,since;         /* this frame, and the first after a break */
 WheelCar car;
} WheelFrame;
/* Keep a short trackside contact even when the game publishes more than
   one frame between force updates. Do not copy a contact across a pause. */
static void wtContactFrame(WheelFrame *next,const WheelFrame *prev){
 next->kerbAt=next->kerbSides=0;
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
static WheelFrame wheelFrame;
static SDL_SpinLock frameLock;
static SDL_atomic_t menuMoves,menuChoices;
static struct {
 int seat,gear,crash,outside,shiftSign,wall;
 float slide,lastSlide,noise,impact;
 Uint32 last,shiftAt,impactAt,seed;
 int moves,choices,notchSign,choice;Uint32 notchAt;
} feel={.seat=-1,.seed=0x9e3779b9u};

static void shake(WheelForces *f,float strength,float period){
 if(strength>f->sine){f->sine=strength;f->period=period;}
}
/* The page's defaults give the original tuning, 100% of each effect. */
static float share(int value,int normal){return (float)value/normal;}
static WheelForces raceForces(const WheelFrame *s,Uint32 now,float dt,const BoardFeel *board){
 const WheelCar *c=&s->car;float wheel=s->steering;
 WheelForces f={0};
 float master=share(s->vibration,defaults.vibration);
 float steer=share(s->force,defaults.force);
 float gearing=master*share(s->haptic[0],defaults.haptic[0]);
 float drift=share(s->haptic[1],defaults.haptic[1])*fminf(1,steer);
 float impacts=master*share(s->haptic[2],defaults.haptic[2]);
 float road=master*share(s->haptic[3],defaults.haptic[3]);
 float pace=fminf(c->speed/160,1),roll=fminf(c->speed/80,1),push=0;

 /* An impact restarts the crash counter or makes the slide jump. */
 float jump=c->slide-feel.lastSlide;
 int contact=s->method&&c->wall&&!feel.wall&&c->speed>8;
 feel.wall=c->wall;
 int hit=contact||c->crash>feel.crash+5||(fabsf(jump)>25&&c->speed>20);
 if(hit&&(!feel.impactAt||now-feel.impactAt>250)){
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
 }
 feel.crash=c->crash;feel.lastSlide=c->slide;
 if(!c->crash)feel.slide+=(c->slide-feel.slide)*fminf(dt/.05f,1);

 float sliding=unit((fabsf(feel.slide)-4)/20);
 f.spring=steer*(.10f+.45f*powf(pace,.7f))+drift*.25f*sliding;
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
  push+=impacts*feel.impact*expf(-age/.12f);
  shake(&f,impacts*(s->method?.48f:.25f)*expf(-age/.15f),40);
 }
 /* Pages 12 to 15 are the road's, the others knocks. + is left there. */
 if(board&&board->page>=0)push-=board->level*(board->page>=12?road*.35f:impacts*.5f);
 f.constant=push;
 if(f.sine!=f.terrain||hit)f.terrain=0;
 return f;
}
/* Held lightly in the centre. Each move of the menu knocks against the turn
   that made it, or from alternate sides when the wheel is straight. */
static WheelForces menuForces(const WheelFrame *s,Uint32 now){
 WheelForces f={0};
 float steer=share(s->force,defaults.force),master=share(s->vibration,defaults.vibration);
 f.spring=(s->menu?.10f:.08f)*steer;f.saturation=f.spring*1.5f;f.damper=(s->menu?.03f:.02f)*steer;
 int moves=SDL_AtomicGet(&menuMoves),choices=SDL_AtomicGet(&menuChoices);
 if(moves!=feel.moves||choices!=feel.choices){
  feel.choice=choices!=feel.choices;feel.notchAt=now;
  feel.notchSign=s->steering>.05f?-1:s->steering<-.05f?1:feel.notchSign<0?1:-1;
  feel.moves=moves;feel.choices=choices;
 }
 Uint32 age=now-feel.notchAt;
 if(feel.notchAt&&age<60){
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
 f.constant=-(b->torque*steer+b->knock*master*share(s->haptic[kind],defaults.haptic[kind]));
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
  if(s->source==FEEL_ORIGINAL)f=boardForces(s,&b);
  else if(s->race){
   const WheelCar *c=&s->car;int seat=s->seat[slot];
   if(feel.seat!=seat){
    feel.wall=c->wall;feel.seat=seat;feel.gear=c->gear;feel.crash=c->crash;feel.slide=feel.lastSlide=c->slide;
    feel.outside=0;feel.noise=feel.impact=0;feel.shiftAt=feel.impactAt=0;feel.last=now;
   }
   float dt=fminf((int)(now-feel.last)/1000.f,.1f);feel.last=now;
   f=raceForces(s,now,fmaxf(dt,0),s->source==FEEL_COMBINED?&b:NULL);
  }else f=menuForces(s,now);
  if(s->source==FEEL_ORIGINAL||!s->race)feel.seat=-1;
  if(s->race||s->source==FEEL_ORIGINAL){ /* a race's clicks are no menu's */
   feel.moves=SDL_AtomicGet(&menuMoves);feel.choices=SDL_AtomicGet(&menuChoices);
  }
  f.constant=fminf(1,fmaxf(-1,f.constant))*scale;f.spring=unit(f.spring)*scale;
  f.saturation=unit(f.saturation)*scale;f.damper=unit(f.damper)*scale;f.sine=unit(f.sine)*scale;
  int tune=s->race&&s->source!=FEEL_ORIGINAL?s->tuning:1;
  f.race=s->race;
  if(s->method)wtMixSend(slot,&f,tune,s->steering,s->at);
  else wheelSend(slot,&f,tune);
  if(slot==s->slot){
   static float push,sine,spring;static Uint32 told;
   push=fmaxf(push,fabsf(f.constant));sine=fmaxf(sine,f.sine);spring=fmaxf(spring,f.spring);
   if(!told)told=now;
   if(now-told>=20000){
    fprintf(stderr,"[wheel] %s, 20 s peaks: push %.2f spring %.2f shake %.2f\n",
     s->source==FEEL_ORIGINAL?"original":s->source==FEEL_COMBINED?"combined":"physics",push,spring,sine);
    push=sine=spring=0;told=now;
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
   SDL_AtomicLock(&frameLock);WheelFrame s=wheelFrame;SDL_AtomicUnlock(&frameLock);
   wait=wheelStep(&s,SDL_GetTicks());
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
  if(comparison.slot<0||wtPack(wheels[slot].control)!=wtPack(preview)||!wheelReady(slot)){
   comparison.slot=slot;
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
 else if(!wheelReady(slot))msg=w->needsSoftware?L"No driver spring / Select Enhanced":L"Steering only / Check runtime log";
 else if(wtPack(draft.output)!=wtPack(w->control))msg=L"Apply the new method before testing";
 else if(row==9||row==12){
  if(row==12&&(!strength||!wt.spring))msg=L"Raise steering force and spring";
  else if(!strength)msg=L"Raise vibration master to test";
  else if(row==12&&w->control.method&&w->control.centre==3)msg=L"Enable dynamic centring first";
  else if(!w->control.method&&row==9&&w->id[W_SINE]<0)msg=L"Driver has no sine effect";
  else if(result==6)msg=L"Test sent / Driver reports playing";
  else if(result==7)msg=L"Test sent / Driver reports idle";
  else if(result==1)msg=L"Test sent / Status unknown";
  else if(result==2)msg=L"Test failed / Check runtime log";
  else if(w->control.method&&row==12)msg=L"Turn slightly / 600 ms / 5% max";
  else msg=row==12?L"Hold slightly off centre / 5% max":L"Short wheel pulse / 5% max";
 }
 if(msg)wcscpy(sub,msg);
 else swprintf(sub,128,L"FFB %ls / Limit %d%% / F8 stops",w->playing?L"used":L"ready",wt.gain);
 SDL_UnlockJoysticks();
}
static void wheel_effects(void){
 if(wtActive&&wt.gain)for(int j=0;j<2;j++)if(wheels[j].requested&&wtPack(wheels[j].control)!=wtPack(current.output)){
  wheelStop();wtApplyMethod(0);break;
 }

 int seat=driver_id(),slot=pad_slot(seat),mode=rd32(GVA(0x8303cf4)),race=inRace();
 or2_board_tick(race,seat);
 /* Modes below 10 are the attract, its demo race included. */
 int focus=wtActive&&wtPower();
 WheelFrame s={.seat={-1,-1},.slot=slot,.race=race,.menu=mode==10||mode==13};
 s.source=or2_board_on()&&!or2_board_starting()?current.wheel:FEEL_PHYSICS;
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
   prev=reason;
  }
 }
 if(!haveSeat||!focus||mode<10||retry_loading()){wheelStop();return;}
 if(race){
  unsigned car=GVA(0x8279da0);
  WheelCar c={(float)(int32_t)rd32(car+0x3ac),rdss(car+0x3d4)*10,rdss(car+0x3e4),
   (int16_t)rd16(car+0x172)*(360.f/65536),(int32_t)rd32(car+0x3c0),rd8(car+0x43b),
   rd32(car+0x460)!=0,rd32(car+0x404),rd32(car+0x408)};
  if(!(c.speed>=0&&c.speed<600)||!(c.revs>=0&&c.revs<20000)){
   static int reported;
   if(!reported){fprintf(stderr,"[wheel] invalid speed %.1f or revs %.1f, suspending forces\n",c.speed,c.revs);reported=1;}
   wheelStop();return;
  }
  if(!(c.throttle>=0&&c.throttle<=1))c.throttle=0;
  s.car=c;
 }
 if(wtPad(g_pad[slot]))s.steering=wtSteering(g_pad[slot])/32767.f;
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
