"""Run the lab state machine with fake output devices. No input or motor access."""
from pathlib import Path
import tempfile,subprocess,os
root=Path(__file__).absolute().parent
src=(root/'ffb_lab.c').read_text(encoding="utf-8")
gcc=Path(os.environ['SDX_GCC'])
mock=r"""
static Uint32 tick;
static int readFault;
static int focus=1,pressed=1,attached=1,calls,stopped,failure,rawX;
static int send(float torque){
 assert(active&&focus&&attached&&held&&pressed&&!cut&&fabsf(torque)<=testLimit*.01f+.000001f);
 calls++;return !failure;
}
#define GetForegroundWindow() (focus?hwnd:NULL)
#define IsIconic(x) 0
#define GetAsyncKeyState(x) ((x)==VK_SPACE&&pressed?0x8000:0)
#define SDL_JoystickUpdate() ((void)0)
#define SDL_NumJoysticks() 1
#define SDL_JoystickGetDeviceVendor(i) vid
#define SDL_JoystickGetDeviceProduct(i) pid
#define SDL_JoystickGetDeviceInstanceID(i) 0
#define SDL_JoystickInstanceID(j) 0
#define SDL_JoystickGetAttached(j) attached
#define SDL_JoystickNumAxes(j) 1
#define SDL_JoystickGetAxis(j,i) rawX
#define wtCanForce(i) 1
#define SDL_GetTicks() tick
#define wtDIAxis(n,r) (*(r)=readFault==4?0:readFault==5?-rawX:rawX+(readFault==2?5000:0),readFault!=1)
#define wtDIWrite(n,t,l,now) (assert((l)==testLimit),native.running=1,native.lastStatus=1,send(t))
#define wtDIStop(n) (stopped++,1)
#define wtDIRelease(n) memset(n,0,sizeof *n)
#define wtDIOpen(n,w,v,p,path) (native.effect=(void*)1,1)
#define SDL_JoystickIsHaptic(j) 1
#define SDL_HapticOpenFromJoystick(j) ((void*)1)
#define SDL_HapticNumAxes(h) 1
#define SDL_HapticQuery(h) (SDL_HAPTIC_CONSTANT|SDL_HAPTIC_STATUS)
#define SDL_HapticNewEffect(h,e) 1
#define SDL_HapticStopEffect(h,i) (stopped++,0)
#define SDL_HapticStopAll(h) 0
#define SDL_HapticDestroyEffect(h,i) ((void)0)
#define SDL_HapticClose(h) ((void)0)
#define SDL_HapticUpdateEffect(h,i,e) (send(-(e)->constant.level/32767.f)?0:-1)
#define SDL_HapticRunEffect(h,i,k) 0
#define SDL_HapticGetEffectStatus(h,i) 1
"""
src=src.replace('static void record(const char *fmt,...){',mock+'\nstatic void record(const char *fmt,...){')
src=src[:src.index('static HFONT title,')]+r"""
int main(void){
 hwnd=(HWND)1;js=(SDL_Joystick*)1;
 vid=0x10f5;pid=0x7130;model=WT_KD3;method=NATIVE;
 key(SDLK_1);key(SDLK_2);assert(method==NATIVE&&!calls);
 for(method=0;method<NATIVE;method++)assert(!connectOutput()&&!haptic&&!native.effect);
 assert(connectOutput()&&native.effect&&!haptic&&!calls);native.effect=NULL;
 vid=0x44f;pid=0xb66e;model=300;
 for(int m=0;m<3;m++)for(int k=0;k<2;k++)for(int l=2;l<=30;l=l==2?5:l+5)
 for(int reason=0;reason<=6;reason++){
  stage=active=cut=held=calls=stopped=failure=rawX=stopAt=failed=priorTest=0;customPulse=1;pressed=focus=attached=1;
  tick=0xffffff00u;limit=l;kind=k;
  key(SDLK_1+m);assert(method==m&&!calls);
  key(SDLK_SPACE);assert(!active&&!calls);
  key(SDLK_RETURN);rawX=-5500;key(SDLK_RETURN);rawX=5500;key(SDLK_RETURN);rawX=0;key(SDLK_RETURN);
  assert(stage==4&&!calls);rawX=k?5000:0;
  key(SDLK_SPACE);assert(active&&!calls);
  if(m!=2)assert(effect.constant.direction.dir[0]==m&&effect.constant.length==100);
  tick+=10;step();assert(active&&calls==1);
  switch(reason){
   case 1:pressed=0;break;
   case 2:focus=0;break;
   case 3:attached=0;break;
   case 4:key(SDLK_F8);assert(cut);break;
   case 5:failure=1;break;
   case 6:tick+=60;break;
  }
  for(int i=0;i<60;i++){tick+=10;step();}
  assert(!active&&stopped==1);
  assert(calls==(reason==0?(k?54:15):reason==5?2:1));
  assert(testLimit==l&&peak<=testLimit*100);
 }
 stage=4;held=pressed=cut=active=calls=failed=priorTest=0;focus=attached=1;resetLimit();
 key(SDLK_l);assert(limit==5);key(SDLK_l);assert(proposed==10);
 key(SDLK_F10);assert(limit==5);key(SDLK_k);assert(!proposed&&limit==5);
 key(SDLK_l);tick+=1001;pressed=1;key(SDLK_F10);assert(limit==5&&!calls);pressed=0;key(SDLK_k);
 for(int n=10;n<=30;n+=5){
  key(SDLK_l);assert(proposed==n&&limit==n-5);tick+=1001;key(SDLK_F10);
  assert(!proposed&&limit==n&&!active&&!calls);
 }
 key(SDLK_l);assert(limit==30&&!proposed);key(SDLK_k);assert(limit==25);
 key(SDLK_l);key(SDLK_F8);assert(!proposed&&cut&&!calls);
 resetLimit();assert(limit==2);
 puts("PASS Lab warning, delay, SPACE interlock, F8 and session reset");
 scanOnly=1;model=WT_KD3;method=NATIVE;stage=4;held=1;active=0;stopAt=0;cut=0;rawX=0;calls=0;
 key(SDLK_SPACE);begin();assert(!active&&!connectOutput()&&!calls);
 scanOnly=0;
 model=WT_LINK;limit=2;method=NATIVE;
 key(SDLK_l);key(SDLK_1);key(SDLK_2);assert(method==NATIVE&&limit==2);
 method=X_AXIS;assert(!connectOutput());method=NATIVE;limit=5;assert(!connectOutput());
 limit=2;assert(connectOutput());finish("done");
 puts("PASS Link requires native X and base limit 2%");
 model=WT_EVO_MAX;stage=4;held=pressed=cut=failed=active=priorTest=options=kind=0;
 method=defaultMethod(model);assert(method==NATIVE);
 key(SDLK_l);key(SDLK_1);key(SDLK_2);key(SDLK_g);key(SDLK_t);
 assert(method==NATIVE&&limit==2&&!proposed&&!canQuickPulse());
 method=X_AXIS;assert(!connectOutput());method=NATIVE;limit=5;assert(!connectOutput());
 limit=2;assert(connectOutput());finish("done");model=WT_LINK;
 puts("PASS EVO Max fixed 2%, no quick boost, native X only");
 resetLimit();kind=cut=pressed=held=active=stopAt=rawX=calls=failure=stage=tracking=0;
 tick=50000;key(SDLK_g);assert(!proposed);key(SDLK_RETURN);
 assert(stage==1&&!calls);
 for(int j=1;j<=3;j++){
  rawX=j==1?-5500:j==2?5500:0;
  for(int n=0;n<7;n++){tick+=40;guide(tick);}
  assert(stage==j&&!active);
  focus=0;guide(tick);focus=1;
  for(int n=0;n<8;n++){tick+=40;guide(tick);}
  assert(stage==j+1&&!active&&!calls);
 }
 assert(defaultMethod(WT_R3)==NATIVE&&defaultMethod(WT_KD3)==NATIVE&&defaultMethod(WT_LINK)==NATIVE&&defaultMethod(300)==X_AXIS);
 key(SDLK_F2);key(SDLK_g);assert(options&&!proposed);key(SDLK_b);assert(!options&&customPulse);
 key(SDLK_p);assert(!customPulse);
 puts("PASS Guided steering: stable samples, focus reset, device defaults, advanced opt-in");
 int devices[]={WT_LINK,WT_KD3,WT_R3,300,300,300};
 for(int dev=0;dev<6;dev++)for(int target=15;target<=20;target+=5)for(int reason=0;reason<11;reason++){
  resetLimit();kind=cut=pressed=held=active=stopAt=rawX=calls=failure=priorTest=failed=0;
  stage=4;attached=focus=1;model=devices[dev];method=dev>=3?dev-3:defaultMethod(model);
  vid=dev==0?0x16d0:dev==1?0x10f5:dev==2?0x346e:0x44f;
  pid=dev==0?0x0d66:dev==1?0x7130:dev==2?5:0xb66e;
  pressed=1;key(SDLK_SPACE);assert(!active&&!calls&&!held);
  key(SDLK_t);assert(!proposed);pressed=0;
  key(target==15?SDLK_g:SDLK_t);assert(proposed==target&&quickRequest);
  key(SDLK_F10);assert(!pulseOnce);
  tick+=1001;
  if(reason==1){key(SDLK_k);assert(!proposed&&!pulseOnce);continue;}
  if(reason==2){pressed=1;key(SDLK_F10);assert(!pulseOnce);continue;}
  if(reason==9){attached=0;key(SDLK_F10);assert(!pulseOnce);continue;}
  if(reason==10){proposed=30;key(SDLK_F10);assert(!pulseOnce);continue;}
  key(SDLK_F10);assert(pulseOnce==target&&limit==2&&!active&&!calls);
  if(reason==3){tick+=10000;expirePulse();assert(!pulseOnce);continue;}
  if(reason==4){key(SDLK_c);assert(!pulseOnce&&!kind);continue;}
  if(reason==5){resetLimit();assert(!pulseOnce);continue;}
  pressed=1;key(SDLK_SPACE);assert(active&&testLimit==target&&!pulseOnce);
  tick+=10;step();assert(peak==target*100);
  if(reason==6)focus=0;
  if(reason==7)key(SDLK_F8);
  if(reason==8)pressed=0;
  for(int j=0;j<20;j++){tick+=10;step();}
  assert(!active&&limit==2&&!pulseOnce&&peak<=target*100);
  assert(calls==(reason==0?15:1));
  tick+=1200;held=0;pressed=focus=1;key(SDLK_SPACE);assert(!active);
 }
 puts("PASS 132 quick-pulse cases: 15/20 percent, interlocks, expiry, cancel, release, cutoff and no replay");
 for(int fault=1;fault<=3;fault++){
  resetLimit();kind=cut=pressed=held=active=stopAt=rawX=calls=failure=priorTest=failed=0;
  stage=4;attached=focus=1;model=300;method=NATIVE;
  key(SDLK_g);tick+=1001;key(SDLK_F10);pressed=1;key(SDLK_SPACE);assert(active);
  readFault=fault;failure=fault==3;tick+=10;step();
  assert(failed&&!active&&calls==(fault==3)&&peak==0&&!pulseOnce);
  assert(strstr(message,fault==1?"could not read":fault==2?"readings differ":"rejected"));
  key(SDLK_t);assert(!proposed);
 }
 puts("PASS Distinct DirectInput errors: read, axis mismatch, effect write");
 for(int reason=0;reason<=8;reason++){
  resetLimit();failure=cut=held=active=stopAt=calls=priorTest=failed=0;
  focus=attached=pressed=kind=1;model=300;method=NATIVE;stage=4;rawX=4555;
  tick=0xfffffff0u;readFault=4;key(SDLK_SPACE);tick+=15;step();
  assert(active&&waitingForX&&!calls&&!peak);
  readFault=0;
  if(reason==1)pressed=0;
  if(reason==2)focus=0;
  if(reason==3)attached=0;
  if(reason==4)key(SDLK_F8);
  if(reason==5)readFault=1;
  if(reason==6)readFault=4;
  if(reason==7)readFault=5;
  if(reason==8)tick+=20;
  for(int j=0;j<3;j++){tick+=10;step();}
  if(!reason){
   assert(active&&!waitingForX&&calls==3);
   readFault=4;tick+=10;step();assert(failed&&!active&&calls==3);
  }else assert(!active&&!calls&&!peak);
 }
 puts("PASS T300 initial zero X: match, release, focus, unplug, F8, read failure, timeout, opposite and late X");
 resetLimit();kind=pressed=attached=focus=1;model=300;method=NATIVE;stage=4;
 failure=cut=held=active=stopAt=calls=priorTest=failed=options=0;
 rawX=2400;key(SDLK_SPACE);assert(!active&&!calls);
 rawX=-7200;held=0;key(SDLK_SPACE);assert(!active&&!calls);
 for(int i=0;i<7;i++)for(int s=0;s<2;s++){
  resetLimit();kind=s;failure=cut=held=active=stopAt=calls=priorTest=failed=pressed=options=0;
  focus=attached=1;model=300;method=NATIVE;stage=4;rawX=4555;
  key(capKeys[i]);
  if(i>=2){
   assert(proposed==capValues[i]&&limit==2&&!calls);
   tick+=1001;key(SDLK_F10);
  }
  assert(!proposed&&limit==capValues[i]&&method==NATIVE&&kind==s&&!calls&&!active);
  assert(customPulse==!s);
  key(SDLK_4);assert(limit==2&&!calls);
  pressed=1;key(SDLK_0);assert(!proposed&&limit==2);
  pressed=0;model=WT_LINK;key(SDLK_0);assert(!proposed&&limit==2);
 }
 puts("PASS T300 limit shortcuts and 15 ms first sample at +13.9 percent");
 puts("PASS FFB Lab: 294 scenarios, 3 backends, 2 tests, 7 limits, release, focus, unplug, F8, failed write, timer gap and wrap");
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 d=Path(d)
 (d/'check.c').write_text(src,encoding='utf-8')
 subprocess.run([gcc,'-O2','-std=c11','-I',root,'-I',gcc.parent.parent/'include',d/'check.c','-o',d/'check.exe','-lSDL2','-lsetupapi','-ldinput8','-ldxguid','-luuid','-lgdi32'],check=True)
 subprocess.run([d/'check.exe'],check=True,timeout=30)
