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
   effects at 100 Hz, because the samples of the game's pages last 16 ms. */
#include "or2_board.h"
enum {W_CONSTANT,W_SPRING,W_DAMPER,W_SINE,W_COUNT};
enum {GROUND_KERB=0x8014,GROUND_ROUGH=0x2000008,GROUND_EDGE=0xc00,GROUND_OUT=GROUND_ROUGH|GROUND_EDGE};
typedef struct {
 SDL_Haptic *dev;
 int id[W_COUNT],on[W_COUNT]; /* on until a stop succeeds */
 Uint32 ran[W_COUNT];
 SDL_HapticEffect sent[W_COUNT];
} Wheel;
static Wheel wheels[2];
/* Constant: + pushes right. Centre: -1 left .. 1 right. The rest: 0..1. */
typedef struct {float constant,spring,saturation,centre,damper,sine,period;} WheelForces;
/* Cleared before the forces stop, checked before each send. */
static SDL_atomic_t wheelLive;
/* An effect ends by itself unless it is refreshed, so a stop the wheel refuses
   or a frozen game cannot leave a force applied. */
enum {EFFECT_MS=1000,REFRESH_MS=400};
static float unit(float v){return fminf(1,fmaxf(0,v));}

static void wheelClose(int slot){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(w->dev)SDL_HapticClose(w->dev);
 memset(w,0,sizeof *w);
 SDL_UnlockJoysticks();
}
static void wheelThreadStart(void);
static void wheelOpen(int slot){
 static const Uint16 kinds[W_COUNT]={SDL_HAPTIC_CONSTANT,SDL_HAPTIC_SPRING,SDL_HAPTIC_DAMPER,SDL_HAPTIC_SINE};
 SDL_Joystick *joy=SDL_GameControllerGetJoystick(g_pad[slot]);
 wheelClose(slot);
 /* Both split-screen windows open both pads. Only its owner drives a wheel. */
 if(split_id&&slot!=split_id-1)return;
 if(SDL_JoystickIsHaptic(joy)!=1)return;
 if(!SDL_WasInit(SDL_INIT_HAPTIC)&&SDL_InitSubSystem(SDL_INIT_HAPTIC)){
  fprintf(stderr,"[wheel] haptics unavailable: %s\n",SDL_GetError());return;
 }
 SDL_Haptic *dev=SDL_HapticOpenFromJoystick(joy);
 if(!dev){fprintf(stderr,"[wheel] cannot open: %s\n",SDL_GetError());return;}
 /* Some gamepad drivers list every effect. Unless SDL knows the device as a
    wheel, expect a single force axis. Anything else keeps the rumble path. */
 unsigned can=SDL_HapticQuery(dev),need=SDL_HAPTIC_CONSTANT|SDL_HAPTIC_SPRING;
 int known=SDL_JoystickGetType(joy)==SDL_JOYSTICK_TYPE_WHEEL,axes=SDL_HapticNumAxes(dev);
 if((can&need)!=need||(!known&&axes!=1)){
  fprintf(stderr,"[wheel] player %d keeps rumble, effects %x axes %d\n",slot+1,can,axes);
  SDL_HapticClose(dev);return;
 }
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(can&SDL_HAPTIC_GAIN)SDL_HapticSetGain(dev,100);
 if(can&SDL_HAPTIC_AUTOCENTER)SDL_HapticSetAutocenter(dev,0);
 for(int i=0;i<W_COUNT;i++){
  SDL_HapticEffect *e=&w->sent[i];SDL_zerop(e);
  w->id[i]=-1;
  if(!(can&kinds[i]))continue;
  e->type=kinds[i];
  /* type, direction and length share their place in all four layouts. */
  e->constant.direction.type=SDL_HAPTIC_STEERING_AXIS;
  e->constant.length=EFFECT_MS;
  if(i==W_SINE)e->periodic.period=40;
  w->id[i]=SDL_HapticNewEffect(dev,e);
  if(w->id[i]<0)fprintf(stderr,"[wheel] effect %d: %s\n",i,SDL_GetError());
 }
 if(w->id[W_CONSTANT]<0&&w->id[W_SPRING]<0){
  SDL_HapticClose(dev);memset(w,0,sizeof *w);
 }else{
  w->dev=dev;
  fprintf(stderr,"[wheel] player %d force feedback, effects %d %d %d %d\n",slot+1,w->id[0],w->id[1],w->id[2],w->id[3]);
  wheelThreadStart();
 }
 SDL_UnlockJoysticks();
}
static int wheelReady(int slot){return wheels[slot].dev!=NULL;}
/* A refused stop stays pending: the next one tries again. */
static void wheelHalt(Wheel *w,int i){
 if(!w->on[i])return;
 if(!SDL_HapticStopEffect(w->dev,w->id[i])){w->on[i]=0;return;}
 static int told;if(told++<5)fprintf(stderr,"[wheel] stop %d: %s\n",i,SDL_GetError());
 if(!SDL_HapticStopAll(w->dev))memset(w->on,0,sizeof w->on);
}
static void wheelRelease(int slot){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 for(int i=0;i<W_COUNT;i++)if(w->dev)wheelHalt(w,i);
 SDL_UnlockJoysticks();
}
static void wheelStop(void){SDL_AtomicSet(&wheelLive,0);wheelRelease(0);wheelRelease(1);}
/* Steps of 1/256 so that tiny changes do not cost a device call. */
static int level(float v){return (int)lrintf(fminf(1,fmaxf(-1,v))*256)*32767/256;}
static void wheelSet(Wheel *w,int i,const SDL_HapticEffect *e,int wanted){
 if(w->id[i]<0)return;
 if(!wanted){wheelHalt(w,i);return;}
 /* Refreshing also restarts effects the wheel has dropped: Windows can take
    exclusive access away while SDL goes on reporting success. */
 Uint32 now=SDL_GetTicks();
 int due=!w->on[i]||now-w->ran[i]>=REFRESH_MS;
 if(!due&&!memcmp(e,&w->sent[i],sizeof *e))return;
 if(SDL_HapticUpdateEffect(w->dev,w->id[i],(SDL_HapticEffect*)e)||
    (due&&SDL_HapticRunEffect(w->dev,w->id[i],1))){
  static int told;if(told++<5)fprintf(stderr,"[wheel] update %d: %s\n",i,SDL_GetError());
  /* Never leave the last force applied after a failed update. */
  w->on[i]=1;wheelHalt(w,i);return;
 }
 w->sent[i]=*e;
 if(due){w->on[i]=1;w->ran[i]=now;}
}
static void wheelSend(int slot,const WheelForces *f){
 Wheel *w=&wheels[slot];
 SDL_LockJoysticks();
 if(w->dev&&SDL_AtomicGet(&wheelLive)){
  SDL_HapticEffect e=w->sent[W_CONSTANT];
  /* SDL's steering axis: a positive level pushes to the left. */
  e.constant.level=(Sint16)-level(f->constant);
  wheelSet(w,W_CONSTANT,&e,e.constant.level!=0);
  for(int i=W_SPRING;i<=W_DAMPER;i++){
   float v=unit(i==W_SPRING?f->spring:f->damper);
   e=w->sent[i];
   e.condition.right_coeff[0]=e.condition.left_coeff[0]=(Sint16)level(v);
   e.condition.right_sat[0]=e.condition.left_sat[0]=(Uint16)(2*level(i==W_SPRING?unit(f->saturation):1));
   e.condition.center[0]=(Sint16)(i==W_SPRING?level(f->centre):0);
   wheelSet(w,i,&e,level(v)!=0);
  }
  e=w->sent[W_SINE];
  e.periodic.magnitude=(Sint16)level(unit(f->sine));
  e.periodic.period=(Uint16)fminf(1000,fmaxf(4,f->period));
  wheelSet(w,W_SINE,&e,e.periodic.magnitude!=0);
 }
 SDL_UnlockJoysticks();
}
/* The menu's test: a short shake at the drafted vibration strength. */
static int wheelTest(int slot,float strength){
 Wheel *w=&wheels[slot];int ok=0;
 SDL_LockJoysticks();
 if(w->dev&&w->id[W_SINE]>=0){
  SDL_HapticEffect e=w->sent[W_SINE];
  e.periodic.magnitude=(Sint16)level(unit(strength));e.periodic.period=40;e.periodic.length=320;
  ok=!SDL_HapticUpdateEffect(w->dev,w->id[W_SINE],&e)&&!SDL_HapticRunEffect(w->dev,w->id[W_SINE],1);
  if(ok)w->on[W_SINE]=1; /* stopped by stop_motors, resent by the next frame */
 }
 SDL_UnlockJoysticks();
 return ok;
}

typedef struct {
 float speed,revs,throttle,slide; /* km/h, rpm, 0..1, degrees (- turning left of the path) */
 int gear,crash;
 unsigned left,right;             /* ground codes under each side */
} WheelCar;
enum {FEEL_PHYSICS,FEEL_ORIGINAL,FEEL_COMBINED};
/* What the game thread hands to the wheel thread. */
typedef struct {
 int source,race,menu;    /* menu: car or course selection */
 int seat[2];             /* the seat each slot's wheel belongs to, -1 for none */
 int slot;                /* the driver's */
 int force,vibration,haptic[5];
 float steering;
 Uint32 at,since;         /* this frame, and the first after a break */
 WheelCar car;
} WheelFrame;
static WheelFrame wheelFrame;
static SDL_SpinLock frameLock;
static SDL_atomic_t menuMoves,menuChoices;
static struct {
 int seat,gear,crash,outside,shiftSign;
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
 int hit=c->crash>feel.crash+5||(fabsf(jump)>25&&c->speed>20);
 if(hit&&(!feel.impactAt||now-feel.impactAt>250)){
  float side=jump<0?1:jump>0?-1:feel.impact>0?-1:1;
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
  shake(&f,impacts*.25f*expf(-age/.15f),40);
 }
 /* Pages 12 to 15 are the road's, the others knocks. + is left there. */
 if(board&&board->page>=0)push-=board->level*(board->page>=12?road*.35f:impacts*.5f);
 f.constant=push;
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
 int wait=10,age=(int)(now-s->at);
 /* A stuck game lets the wheel go. Forces return over 400 ms after any break. */
 float scale=age>300?0:unit((int)(now-s->since)/400.f);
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
    feel.seat=seat;feel.gear=c->gear;feel.crash=c->crash;feel.slide=feel.lastSlide=c->slide;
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
  wheelSend(slot,&f);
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

static SDL_sem *wheelWake,*wheelDone;
static SDL_atomic_t wheelQuit;
void or2_wheel_wake(void){
 if(wheelWake&&SDL_AtomicGet(&wheelLive)&&SDL_SemValue(wheelWake)<1)SDL_SemPost(wheelWake);
}
static int wheelThread(void *unused){
 (void)unused;
 SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
 int wait=10;
 while(!SDL_AtomicGet(&wheelQuit)){
  if(SDL_AtomicGet(&wheelLive)){
   SDL_AtomicLock(&frameLock);WheelFrame s=wheelFrame;SDL_AtomicUnlock(&frameLock);
   wait=wheelStep(&s,SDL_GetTicks());
   SDL_SemWaitTimeout(wheelWake,wait);
  }else SDL_SemWait(wheelWake);
 }
 wheelStop();SDL_SemPost(wheelDone);
 return 0;
}
static void wheelExit(void){
 SDL_AtomicSet(&wheelQuit,1);SDL_SemPost(wheelWake);
 SDL_SemWaitTimeout(wheelDone,500);
}
static void wheelThreadStart(void){
 static int tried;if(tried++)return;
 wheelWake=SDL_CreateSemaphore(0);wheelDone=SDL_CreateSemaphore(0);
 SDL_Thread *t=wheelWake&&wheelDone?SDL_CreateThread(wheelThread,"Wheel",NULL):NULL;
 if(!t){fprintf(stderr,"[wheel] no thread: %s\n",SDL_GetError());return;}
 SDL_DetachThread(t);atexit(wheelExit);
}
/* Pack1's cues for a menu's cursor, the car and course carousels, a choice. */
void or2_cue(unsigned sheet,unsigned cue){
 if(sheet!=rd32(GVA(0x85a578c)+4))return;
 if(cue==4||cue==49||cue==50)SDL_AtomicAdd(&menuMoves,1);
 if(cue==52)SDL_AtomicAdd(&menuChoices,1);
}
/* In split screen either window may have the focus, as in split_log. */
static int wheelFocus(void){
 if(!split_id)return !!(SDL_GetWindowFlags(g_win.win)&SDL_WINDOW_INPUT_FOCUS);
 DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
 return pid&&(pid==pair->pid[0]||pid==pair->pid[1]);
}
static void wheel_effects(void){
 int seat=driver_id(),slot=pad_slot(seat),mode=rd32(GVA(0x8303cf4)),race=inRace();
 or2_board_tick(race,seat);
 /* Modes below 10 are the attract, its demo race included. */
 int focus=wheelFocus();
 WheelFrame s={.seat={-1,-1},.slot=slot,.race=race,.menu=mode==10||mode==13};
 s.source=or2_board_on()&&!or2_board_starting()?current.wheel:FEEL_PHYSICS;
 if(g_pad[slot]&&wheelReady(slot))s.seat[slot]=seat;
 /* On the cabinet the other seat's wheel moves too. */
 if(s.source==FEEL_ORIGINAL&&!split_id&&!current.shared&&g_pad[0]&&g_pad[!slot]&&wheelReady(!slot))s.seat[!slot]=!seat;
 if((s.seat[0]<0&&s.seat[1]<0)||!focus||mode<10||retry_loading()){wheelStop();return;}
 if(race){
  unsigned car=GVA(0x8279da0);
  WheelCar c={(float)(int32_t)rd32(car+0x3ac),rdss(car+0x3d4)*10,rdss(car+0x3e4),
   (int16_t)rd16(car+0x172)*(360.f/65536),(int32_t)rd32(car+0x3c0),rd8(car+0x43b),
   rd32(car+0x404),rd32(car+0x408)};
  if(!(c.speed>=0&&c.speed<600)||!(c.revs>=0&&c.revs<20000)){wheelStop();return;}
  if(!(c.throttle>=0&&c.throttle<=1))c.throttle=0;
  s.car=c;
 }
 if(g_pad[slot])s.steering=SDL_GameControllerGetAxis(g_pad[slot],current.stick?SDL_CONTROLLER_AXIS_RIGHTX:SDL_CONTROLLER_AXIS_LEFTX)/32767.f;
 s.force=current.force;s.vibration=current.vibration;memcpy(s.haptic,current.haptic,sizeof s.haptic);
 s.at=SDL_GetTicks();
 SDL_AtomicLock(&frameLock);
 s.since=SDL_AtomicGet(&wheelLive)&&s.at-wheelFrame.at<=300?wheelFrame.since:s.at;
 wheelFrame=s;
 SDL_AtomicUnlock(&frameLock);
 SDL_AtomicSet(&wheelLive,1);
 for(int i=0;i<2;i++)if(s.seat[i]<0&&wheelReady(i))wheelRelease(i);
 or2_wheel_wake();
}
