/* Wheel Test 21. Standalone bench for one verified X actuator.
   No game data, no settings file, no automatic motor tests. */
#define COBJMACROS
#define SDL_MAIN_HANDLED
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <stdarg.h>
#include <assert.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include "wheel_input.h"
static void record(const char *fmt,...);
#define WT_DI_TRACE(...) record(__VA_ARGS__)
#include "lindberghrecomp/src/runtime/or2_direct.h"
#include <setupapi.h>
#include <initguid.h>
#include <devpkey.h>

enum { STEER, X_AXIS, NATIVE };
static const char *methods[]={"SDL steering","SDL Cartesian X","DirectInput X"};
static SDL_Window *window;
static HWND hwnd;
static SDL_Joystick *js;
static SDL_Haptic *haptic;
static SDL_HapticEffect effect;
static WTNative native;
static int effectId=-1,method=X_AXIS,limit=2,kind,stage,active,cut,device=-1,driver=-1;
static int model,vid,pid,peak,checked,played,held,observed=-1,priorTest;
static Uint32 start,last,stopAt,warningAt;
static int waitingForX;
static int proposed,quickRequest,pulseOnce,testLimit,customPulse;
static int pulseCap(void){return pulseOnce&&!kind?pulseOnce:limit;}
static int validLabLimit(int cap){return cap==2||(cap>=5&&cap<=30&&cap%5==0);}
static void clearPulse(void){quickRequest=pulseOnce=0;}
static void resetLimit(void){limit=2;customPulse=proposed=0;clearPulse();}
static char history[262144],message[160],saved[128];
static int options,tracking,failed,completed,historyWrapped;
static Uint32 stableAt,lastSample;
static float anchor;
static unsigned attempts;
static int defaultMethod(int m){
 return m==WT_KD3||wtLimitedX(m)||m==WT_R3?NATIVE:X_AXIS;
}
static size_t used;
static int scanOnly,axisSeen,axisLo[16],axisHi[16],lastButton;
static void sampleInputs(void){
 if(!scanOnly||!js||!SDL_JoystickGetAttached(js))return;
 for(int i=0;i<SDL_JoystickNumAxes(js)&&i<16;i++){
   int v=SDL_JoystickGetAxis(js,i);
   if(!(axisSeen&(1<<i))||v<axisLo[i])axisLo[i]=v;
   if(!(axisSeen&(1<<i))||v>axisHi[i])axisHi[i]=v;
   axisSeen|=1<<i;
 }
}

static void record(const char *fmt,...){
 saved[0]=0;
 char s[400];va_list a;va_start(a,fmt);vsnprintf(s,sizeof s,fmt,a);va_end(a);
 size_t n=strlen(s);if(used+n+2>=sizeof history){
  char *skip=strchr(history+1024,'\n');if(!skip)return;
  historyWrapped=1;used-=skip+1-history;memmove(history,skip+1,used);
 }
 memcpy(history+used,s,n);used+=n;history[used++]='\r';history[used++]='\n';history[used]=0;
}
static void note(const char *s){snprintf(message,sizeof message,"%s",s);}
static void saveReport(void){
 if(scanOnly){
  sampleInputs();
  record("Input scan only / no force tests / last button %d",lastButton);
  for(int i=0;i<16;i++)if(axisSeen&(1<<i))record("axis %d min %d max %d",i,axisLo[i],axisHi[i]);
 }
 wchar_t path[32768];DWORD n=GetModuleFileNameW(NULL,path,32768);
 strcpy(saved,"Could not save. Extract to a writable folder.");
 if(!n||n>32600||!wcsrchr(path,L'\\'))return;
 wchar_t *base=wcsrchr(path,L'\\')+1;
 for(int i=1;i<=999;i++){
  swprintf(base,80,scanOnly?L"FFB-input-%03d.txt":L"FFB-report-%03d.txt",i);
  HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
  if(f==INVALID_HANDLE_VALUE){if(GetLastError()==ERROR_FILE_EXISTS)continue;return;}
  const char header[]="SDX Wheel Test 21 / FFB Lab / 0.8.0-rc8 / driver status is not a torque measurement\r\n";
  char summary[160];
  int len=snprintf(summary,sizeof summary,"Session / %u attempts / %s / review before sharing\r\n",attempts,historyWrapped?"oldest entries omitted":"full history");
  DWORD w;int ok=WriteFile(f,header,sizeof header-1,&w,NULL)&&w==sizeof header-1&&
     WriteFile(f,summary,len,&w,NULL)&&w==(DWORD)len&&
     WriteFile(f,history,(DWORD)used,&w,NULL)&&w==used&&FlushFileBuffers(f);
  CloseHandle(f);
  if(ok)snprintf(saved,sizeof saved,"Saved FFB-%s-%03d.txt next to FFB-Lab.exe",scanOnly?"input":"report",i);
  return;
 }
}
static int safeId(int v,int p,const char *name){
 int m=wtOutputModel(v,p,name);
 if(!m||m==WT_GENERIC||!v||!p)return 0;
 return wtIdentify(v,p,NULL)==m||(v==0x046d&&p==0xc272&&m==WT_RS50)?m:0;
}
static int entries; /* controller entries belonging to the selected wheel */
static int uniqueWheel(void){
 if(!js||!SDL_JoystickGetAttached(js))return 0;
 int ix=-1;
 for(int j=0;j<SDL_NumJoysticks();j++)
  if(SDL_JoystickGetDeviceInstanceID(j)==SDL_JoystickInstanceID(js))ix=j;
 if(ix<0)return 0;
 entries=1;
 for(int j=0;j<SDL_NumJoysticks();j++)if(j!=ix&&
    SDL_JoystickGetDeviceVendor(j)==vid&&SDL_JoystickGetDeviceProduct(j)==pid){
  if(!wtSibling(ix,j))return 0;
  entries++;
 }
 return wtCanForce(ix)&&SDL_JoystickNumAxes(js)>0;
}
static int focused(void){
 return hwnd&&GetForegroundWindow()==hwnd&&!IsIconic(hwnd)&&!cut&&!(GetAsyncKeyState(VK_F8)&0x8000);
}
static float position(void){return js?SDL_JoystickGetAxis(js,0)/32768.f:0;}
static int confirm(int step,float x){
 if(!isfinite(x)||fabsf(x)>1)return 0;
 if(step==0||step==3)return fabsf(x)<.04f;
 return step==1?x<-.10f:step==2&&x>.10f;
}
static int pose(int spring,float x){
 return isfinite(x)&&(spring?(fabsf(x)>=.045f&&fabsf(x)<=.28f):fabsf(x)<.04f);
}
static int startPose(int spring,float x){
 return pose(spring,x)&&(!spring||model!=300||(fabsf(x)>=.10f&&fabsf(x)<=.16f));
}
static void checkPosition(float x){
 if(stage>=4||!confirm(stage,x))return;
 record("axis check %d / X %+.3f",stage+1,x);
 stage++;tracking=0;
 note(stage==4?"Steering verified.":"Hold the next position briefly.");
}
/* The guide only captures input. Enter at centre opts in to the sweep.
   Never start or queue an effect when the last checkpoint is reached. */
static void guide(Uint32 now){
 if(!stage||stage>=4||cut||active||options||scanOnly||!js||held||!focused()||
    !SDL_JoystickGetAttached(js)||(GetAsyncKeyState(VK_SPACE)&0x8000)){
   tracking=0;return;
 }
 float x=position();
 if(!confirm(stage,x)){tracking=0;return;}
 if(!tracking||now-lastSample>100||fabsf(x-anchor)>.025f){
   tracking=1;anchor=x;stableAt=now;
 }
 lastSample=now;
 if(now-stableAt>=280)checkPosition(x);
}
static int allowed(int calibrated,int ready,int focus,int key,int tripped,Uint32 age,int spring){
 return calibrated==4&&ready&&focus&&key&&!tripped&&age<(spring?550u:160u);
}
static float demand(int spring,Uint32 age,float x,int cap){
 if(!validLabLimit(cap)||!isfinite(x)||fabsf(x)>1||age>=(spring?550u:160u))return 0;
 float strength=cap*.01f;
 if(!spring)return strength*sinf(age*.15707963f);
 float ramp=fminf(1.f,fminf(age/80.f,(550.f-age)/80.f));
 return -strength*ramp*fmaxf(-1.f,fminf(1.f,x*7.f));
}
static int canQuickPulse(void){
 return !scanOnly&&model!=WT_EVO_MAX&&model>WT_GENERIC&&stage==4&&!kind&&!failed&&!cut&&!active&&!options&&
        (!pulseOnce||pulseOnce==15||pulseOnce==20)&&
        (model!=WT_LINK||(method==NATIVE&&limit==2))&&(model!=WT_KD3||method==NATIVE);
}
static void finish(const char *why){
 int ok=1;
 if(native.effect)ok=wtDIStop(&native);
 if(haptic){
  if(effectId>=0){
   if(SDL_HapticStopEffect(haptic,effectId)<0&&SDL_HapticStopAll(haptic)<0)ok=0;
   SDL_HapticDestroyEffect(haptic,effectId);
  }
  SDL_HapticClose(haptic);haptic=NULL;effectId=-1;
 }
 wtDIRelease(&native);
 if(active){
  record("end %s / elapsed %u ms / peak command %.2f%% / status samples %d, playing %d / stop %s",
    why,SDL_GetTicks()-start,peak*.01,checked,played,ok?"ok":"failed");
  completed=ok&&!strncmp(why,"Complete.",9);
  failed=!completed&&strcmp(why,"Stopped.");
  stopAt=SDL_GetTicks();priorTest=peak>0;active=0;
 }
 pulseOnce=0;
 if(!ok){cut=1;record("stop failed / disabled");}
 note(cut?"Output disabled. Close and reopen the lab.":why);
}
/* Read the USB parent's Windows driver version, not the generic SDL HID
   child. Never include a path, instance ID or serial in the report. */
static int driverDigits(const wchar_t *s,char out[64]){
 size_t n=wcslen(s);
 if(!n||n>=64||s[0]==L'.'||s[n-1]==L'.')return 0;
 for(size_t i=0;i<n;i++){
  if(s[i]==L'.'){if(i&&s[i-1]==L'.')return 0;}
  else if(s[i]<L'0'||s[i]>L'9')return 0;
  out[i]=(char)s[i];
 }
 out[n]=0;return 1;
}
static void reportT300Driver(int product){
 wchar_t prefix[48],id[512],v[64];
 swprintf(prefix,48,L"USB\\VID_044F&PID_%04X\\",product);
 HDEVINFO devices=SetupDiGetClassDevsW(NULL,L"USB",NULL,DIGCF_ALLCLASSES|DIGCF_PRESENT);
 char version[64];int count=0,valid=0;
 if(devices!=INVALID_HANDLE_VALUE){
  SP_DEVINFO_DATA info={.cbSize=sizeof info};
  for(DWORD i=0;SetupDiEnumDeviceInfo(devices,i,&info);i++){
   if(!SetupDiGetDeviceInstanceIdW(devices,&info,id,512,NULL)||_wcsnicmp(id,prefix,wcslen(prefix)))continue;
   count++;
   DEVPROPTYPE type=0;DWORD size=0;
   if(SetupDiGetDevicePropertyW(devices,&info,&DEVPKEY_Device_DriverVersion,&type,
        (BYTE*)v,sizeof v,&size,0)&&type==DEVPROP_TYPE_STRING&&size>=4&&size<=sizeof v&&
        size%sizeof(wchar_t)==0&&!v[size/sizeof(wchar_t)-1])valid=driverDigits(v,version);
  }
  SetupDiDestroyDeviceInfoList(devices);
 }
 record("T300 USB Windows driver %s / firmware not queried",count==1&&valid?version:"unknown");
}
static void choose(int next){
 int oldMethod=method,oldModel=model,oldVid=vid,oldPid=pid;
 resetLimit();
 finish("No supported wheel. Connect in PC mode and press R.");
 if(js)SDL_JoystickClose(js);
 js=NULL;stage=model=vid=pid=priorTest=0;observed=driver=-1;peak=0;
 tracking=options=kind=failed=completed=played=checked=0;
 int count=SDL_NumJoysticks();
 axisSeen=lastButton=0;
 if(scanOnly)for(int i=0;i<count;i++){
   int v=SDL_JoystickGetDeviceVendor(i),p=SDL_JoystickGetDeviceProduct(i);
   record("input %d USB %04x:%04x / model %d",i,v,p,wtModel(i));
 }
 for(int k=0;k<count;k++){
  int i=(next+k)%count;
  int v=SDL_JoystickGetDeviceVendor(i),p=SDL_JoystickGetDeviceProduct(i);
  int id=safeId(v,p,SDL_JoystickNameForIndex(i));
  if(!id&&v==0x346e&&p==5&&wtDeviceModel(i,1)==WT_R3)id=WT_R3;
  if(!scanOnly&&v==0x3670&&p==0x0501){
   id=wtDeviceModel(i,1);
   if(!id){record("EVO Max 3670:0501 / expected 7 axes and 216 buttons");continue;}
  }
  if(!scanOnly&&v==0x16d0&&p==0x0d66){
   id=wtDeviceModel(i,1);
   if(!id){record("Link 16d0:0d66 / no verified haptic steering interface");continue;}
  }
  if(scanOnly)id=wtModel(i)?wtModel(i):WT_GENERIC;
  if(!id)continue;
  if(!(js=SDL_JoystickOpen(i)))continue;
  device=i;vid=v;pid=p;model=id;
  method=(next==0&&id==300&&oldModel==id&&v==oldVid&&p==oldPid)?oldMethod:defaultMethod(id);
  if(id==300&&vid==0x044f)reportT300Driver(pid);
  if(!scanOnly&&(!model||!uniqueWheel())){
   record("blocked %04x:%04x / duplicate or invalid input",v,p);
   SDL_JoystickClose(js);js=NULL;model=0;note("Ambiguous wheel. Disconnect duplicate devices and press R.");continue;
  }
  record("selected %04x:%04x %s / %d axes / %d buttons",v,p,wtPreset(model)->name,SDL_JoystickNumAxes(js),SDL_JoystickNumButtons(js));
  if(scanOnly){note("Input only. Turn the wheel and press both pedals, then S.");break;}
  if(id==WT_KD3){method=NATIVE;limit=2;note("KD3: DirectInput only. Check steering X before testing.");}
  else if(id==WT_EVO_MAX){method=NATIVE;limit=2;customPulse=1;note("EVO Max: experimental X only. Fixed 2% test.");}
  else if(id==WT_LINK){method=NATIVE;limit=2;note("Link: verify X. DirectInput only.");}
  else if(entries>1){
   record("entry %d / one USB wheel with %d controller entries",i,entries);
   note("This wheel has several entries. If X does not move, press Tab.");
  }
  else note("Check the axis. No force during calibration.");
  break;
 }
}
static int connectOutput(void){
 if((pulseOnce&&!canQuickPulse())||scanOnly||proposed||!validLabLimit(limit)||(limit>5&&model<=WT_GENERIC))return 0;
 if((model==WT_KD3||(vid==0x10f5&&pid==0x7130))&&method!=NATIVE)return 0;
 if(wtLimitedX(model)&&(method!=NATIVE||limit!=2))return 0;
 if(method==NATIVE){
  if(!wtDIOpen(&native,hwnd,vid,pid,SDL_JoystickPath(js)))return 0;
  record("DirectInput dynamic %d / renewal %lu ms",native.continuous,native.renewMs);
  return 1;
 }
 if(SDL_JoystickIsHaptic(js)!=1||!(haptic=SDL_HapticOpenFromJoystick(js)))return 0;
 unsigned caps=SDL_HapticQuery(haptic);int axes=SDL_HapticNumAxes(haptic);
 record("SDL %04x / force axes %d / status available %d",caps,axes,!!(caps&SDL_HAPTIC_STATUS));
 if(axes!=1){record("Blocked: expected one force axis, found %d",axes);return 0;}
 if(!(caps&SDL_HAPTIC_CONSTANT))return 0;
 SDL_zero(effect);effect.type=SDL_HAPTIC_CONSTANT;
 effect.constant.direction.type=method==X_AXIS?SDL_HAPTIC_CARTESIAN:SDL_HAPTIC_STEERING_AXIS;
 effect.constant.direction.dir[0]=method==X_AXIS;
 effect.constant.length=100;
 effectId=SDL_HapticNewEffect(haptic,&effect);
 if(effectId<0)return 0;
 if(caps&SDL_HAPTIC_AUTOCENTER)record("autocentre off request %d",SDL_HapticSetAutocenter(haptic,0));
 return 1;
}
static void expirePulse(void){
 if(pulseOnce&&SDL_GetTicks()-warningAt>=10000){
  clearPulse();note("Pulse expired. Base limit restored.");
 }
}
static void begin(void){
 if(scanOnly||options||active||failed||proposed||stage!=4||!held||!focused()||!(GetAsyncKeyState(VK_SPACE)&0x8000))return;
 if(!kind&&!pulseOnce&&!customPulse&&model!=WT_EVO_MAX)return;
 /* SDL close can release joystick acquisition. Refresh the physical
    axis before handing it to the exclusive DirectInput interface. */
 SDL_JoystickUpdate();
 if(!uniqueWheel()){resetLimit();stage=0;failed=1;record("Blocked: selected wheel changed");note("Check the wheel and rescan.");return;}
 if(stopAt&&SDL_GetTicks()-stopAt<750){note("Wait a second before repeating.");return;}
 if(!startPose(kind,position())){
  note(!kind?"Centre the rim before the pulse.":model==300?"Hold 10 to 16% off centre.":"Hold slightly off centre (5 to 28%).");return;
 }
 testLimit=pulseCap();
 failed=completed=0;attempts++;
 record("request %s / %s / cap %d%% / X %.3f",methods[method],kind?"spring":"pulse",testLimit,position());
 if(!connectOutput()){
  record("unavailable / no compatible output opened");
  clearPulse();priorTest=peak=played=checked=0;observed=driver=-1;
  failed=1;finish("No output. Close other wheel apps and check the device.");return;
 }
 clearPulse();priorTest=peak=played=checked=0;observed=driver=-1;
 waitingForX=0;start=SDL_GetTicks();last=start-10;active=1;note("Testing. Release SPACE to stop.");
}
static void step(void){
 if(!active)return;
 Uint32 now=SDL_GetTicks(),age=now-start;
 if(!allowed(stage,js&&SDL_JoystickGetAttached(js),focused(),held&&(GetAsyncKeyState(VK_SPACE)&0x8000),cut,age,kind)){
  finish(age>=(kind?550u:160u)&&focused()&&held&&(GetAsyncKeyState(VK_SPACE)&0x8000)&&js&&SDL_JoystickGetAttached(js)?"Complete. Mark what you felt with Y or N.":"Stopped.");return;
 }
 if(now-last>50){finish("Timing gap. Stopped.");return;}
 if(now-last<10)return;
 float x=position();
 if(fabsf(x)>(kind?.34f:.12f)){finish("Axis left the test range.");return;}
 float v=demand(kind,age,x,testLimit);int ok=0;
 if(method==NATIVE){
  int raw;
  if(!wtDIAxis(&native,&raw)){
   record("DirectInput X read failed / SDL X %+.3f",x);
   finish("DirectInput could not read steering. Save the report.");return;
  }
  /* T300 spring: the first exclusive X read may still report centre.
     Only wait before the first command. Keep the original deadline and
     require a fresh, same-side sample while Space remains held. */
  float direct=raw/32768.f;
  if(model==300&&kind&&!peak&&!native.running&&fabsf(x)>=.045f&&fabsf(direct)<.01f&&age<40){
   if(!waitingForX)record("T300 waiting at zero force / DirectInput X %+.3f / SDL X %+.3f",direct,x);
   waitingForX=1;last=now;return;
  }
  if(fabsf(direct-x)>=.12f||(model==300&&kind&&
     ((waitingForX&&(age>=40||!pose(1,x)))||(fabsf(x)>=.045f&&(direct*x<=0||fabsf(direct)<.01f))))){
   record("axis mismatch / DirectInput X %+.3f / SDL X %+.3f",raw/32768.f,x);
   finish("Steering readings differ. Recheck the selected wheel.");return;
  }
  if(waitingForX){
   record("T300 matching X at %u ms / DirectInput %+.3f / SDL %+.3f",age,direct,x);
   waitingForX=0;
  }
  ok=wtDIWrite(&native,v,testLimit,now);
  driver=native.running?native.lastStatus:-1;
 }else{
  effect.constant.level=(Sint16)(-32767*v);
  ok=SDL_HapticUpdateEffect(haptic,effectId,&effect)>=0&&SDL_HapticRunEffect(haptic,effectId,1)>=0;
  driver=ok&&(SDL_HapticQuery(haptic)&SDL_HAPTIC_STATUS)?SDL_HapticGetEffectStatus(haptic,effectId):-1;
 }
 if(!ok){record("%s write failed",methods[method]);finish("Driver rejected the effect. Save the report.");return;}
 int amp=(int)lroundf(10000*fabsf(v));if(amp>peak)peak=amp;
 if(driver>=0){checked++;if(driver>0)played++;}
 last=now;
}
static const SDL_Keycode capKeys[]={SDLK_4,SDLK_5,SDLK_6,SDLK_7,SDLK_8,SDLK_9,SDLK_0};
static const int capValues[]={2,5,10,15,20,25,30};
static void key(SDL_Keycode k){
 if(k==SDLK_F8){resetLimit();cut=1;finish("F8");return;}
 if(k==SDLK_s&&!active&&!proposed&&!pulseOnce){saveReport();return;}
 if(cut||!focused()||active)return;
 if(proposed){
  if(k==SDLK_F10&&SDL_GetTicks()-warningAt>=1000&&!held&&!(GetAsyncKeyState(VK_SPACE)&0x8000)&&
     !scanOnly&&stage==4&&model>WT_GENERIC&&uniqueWheel()&&
     (quickRequest?((proposed==15||proposed==20)&&canQuickPulse()):(!wtLimitedX(model)&&proposed>limit&&(proposed==limit+5||model==300)&&validLabLimit(proposed)))){
   if(quickRequest){
    pulseOnce=proposed;quickRequest=proposed=0;warningAt=SDL_GetTicks();
    record("Warning accepted / one %d%% pulse / base %d%%",pulseOnce,limit);
    note("Pulse armed for 10 s. Hold SPACE once or K to cancel.");return;
   }
   clearPulse();
   if(model==300&&!kind&&!options)customPulse=1;
   limit=proposed;proposed=0;priorTest=peak=played=checked=0;observed=driver=-1;
   record("Warning accepted / limit %d%%",limit);
   note("Limit changed. No force until you hold SPACE.");return;
  }
  if(k==SDLK_F10)return;
  quickRequest=proposed=0;note("Cancelled. Limit unchanged.");return;
 }
 if(k==SDLK_TAB||k==SDLK_r){held=0;choose(k==SDLK_TAB?device+1:0);return;}
 if(scanOnly||!js||failed)return;
 if(pulseOnce&&k!=SDLK_SPACE){
  clearPulse();note("Pulse cancelled. Base limit restored.");return;
 }
 if(k==SDLK_F2||(options&&k==SDLK_RETURN)){options=!options;tracking=0;return;}
 if(options&&k==SDLK_b){
  kind=options=priorTest=0;customPulse=1;observed=-1;return;
 }
 if(options&&(k==SDLK_SPACE||k==SDLK_t||k==SDLK_g))return;
 if(k==SDLK_t||k==SDLK_g){
  if(!canQuickPulse())return;
  if(held||(GetAsyncKeyState(VK_SPACE)&0x8000)||!uniqueWheel())return;
  proposed=k==SDLK_g?15:20;quickRequest=1;warningAt=SDL_GetTicks();return;
 }
 if(k==SDLK_RETURN&&stage<4){
  float pos=position();
  if(!confirm(stage,pos)){note("Check the rim position and X direction before continuing.");return;}
  checkPosition(pos);return;
 }
 if((k==SDLK_y||k==SDLK_n)&&!priorTest){note("No command sent. Y / N needs a test with output.");return;}
 if((k==SDLK_y||k==SDLK_n)&&priorTest){
  observed=k==SDLK_y;
  record("driver's physical observation: %s",observed?"felt":"not felt");return;
 }
 if(k==SDLK_SPACE){if(stage==4&&(pulseOnce||(!priorTest&&(kind||customPulse||model==WT_EVO_MAX)))){held=1;begin();}return;}
 if(model==WT_KD3&&(k==SDLK_1||k==SDLK_2)){note("KD3: DirectInput only.");return;}
 if(model==WT_EVO_MAX&&(k==SDLK_l||k==SDLK_k||k==SDLK_1||k==SDLK_2)){note("EVO Max: fixed at 2%, DirectInput X only.");return;}
 if(model==WT_LINK&&(k==SDLK_l||k==SDLK_k||k==SDLK_1||k==SDLK_2)){note("Link: 2% base. T requests one verified pulse.");return;}
 if(model==300&&!options&&stage==4){
  for(int i=0;i<7;i++)if(k==capKeys[i]){
   if(held||(GetAsyncKeyState(VK_SPACE)&0x8000)||!uniqueWheel()||(priorTest&&observed<0))return;
   int target=capValues[i];
   if(target>5&&target>limit){proposed=target;quickRequest=0;warningAt=SDL_GetTicks();return;}
   limit=target;customPulse=!kind;
   priorTest=peak=played=checked=completed=0;observed=driver=-1;
   record("T300 selected limit %d%% / %s",limit,methods[method]);return;
  }
 }
 if(k>=SDLK_1&&k<=SDLK_3)method=k-SDLK_1;
 else if(k==SDLK_p||k==SDLK_c){kind=k==SDLK_c;customPulse=model==WT_EVO_MAX&&!kind;options=0;}
 else if(k==SDLK_k)limit=limit<=5?2:limit-5;
 else if(k==SDLK_l){
  if(limit==2)limit=5;
  else if(model<=WT_GENERIC||limit==30){note("Maximum for this device. K lowers the limit.");return;}
  else if(stage!=4||!uniqueWheel()){note("Complete the steering checks first.");return;}
  else if(held||(GetAsyncKeyState(VK_SPACE)&0x8000)){note("Release SPACE before changing the limit.");return;}
  else{proposed=limit+5;warningAt=SDL_GetTicks();return;}
 }
 else return;
 failed=completed=0;
 clearPulse();priorTest=peak=0;observed=driver=-1;played=checked=0;note("Selection changed. No force until you hold SPACE.");
}
static HFONT title,body,small,big,tag;
#include "games/or2/src/coast.h"
enum { W=880,H=602 };
static const COLORREF ink=RGB(13,16,45),gold=RGB(255,209,71),ice=RGB(128,235,248),
 paper=RGB(252,251,255),pink=RGB(255,116,146),slate=RGB(33,40,81),muted=RGB(174,184,221),mint=RGB(105,241,199);
static void bar(HDC dc,int x,int y,int w,int h,COLORREF color){
 RECT r={x,y,x+w,y+h};SetDCBrushColor(dc,color);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
static void label(HDC dc,HFONT font,int x,int y,COLORREF color,const char *fmt,...){
 char s[400];va_list a;va_start(a,fmt);vsnprintf(s,sizeof s,fmt,a);va_end(a);
 SelectObject(dc,font);SetTextColor(dc,color);TextOutA(dc,x,y,s,(int)strlen(s));
}
static COLORREF fade(COLORREF a,COLORREF b,float f){
 return RGB(GetRValue(a)*(1-f)+GetRValue(b)*f,GetGValue(a)*(1-f)+GetGValue(b)*f,GetBValue(a)*(1-f)+GetBValue(b)*f);
}
static void banner(HDC d){
 int clip=SaveDC(d);IntersectClipRect(d,0,0,W,118);
 for(int y=0;y<118;y++){
  int x=532-y*2/3;
  bar(d,x,y,W-x,1,y<84?fade(RGB(83,31,151),RGB(255,98,106),y/84.f):fade(RGB(22,193,217),RGB(23,66,156),(y-84)/34.f));
  int k=y-72;
  if(y>=9&&y<84&&(y<48||y%8<6)){
   int r=(int)sqrtf(63*63-k*k);
   bar(d,688-r,y,r*2,1,fade(RGB(255,254,144),RGB(255,159,61),y/85.f));
  }
  if(y>=84&&!(y%3))bar(d,648+y%11,y,55+y%19,1,gold);
  bar(d,x-21,y,6,1,RGB(246,51,111));bar(d,x-12,y,6,1,gold);bar(d,x-3,y,6,1,paper);
 }
 POINT beach[]={{751,87},{809,75},{880,69},{880,92}};
 polyInk(d,beach,4,RGB(68,31,102));palm(d,790,39,1.08f);palm(d,854,65,.77f);
 RestoreDC(d,clip);
 label(d,tag,32,14,ice,"O U T R U N   2   S P      /      W H E E L   T E S T   2 0");
 const char *name=scanOnly?"Input scan":"FFB Lab";
 label(d,title,33,38,RGB(224,34,113),"%s",name);label(d,title,30,35,paper,"%s",name);
 bar(d,0,118,W,3,ice);
}
typedef struct {RECT rc;SDL_Keycode key;} Button;
static Button buttons[24];static int countButtons;
static void button(HDC d,int x,int y,int w,COLORREF bg,SDL_Keycode k,const char *s){
 POINT box[]={{x+10,y},{x+w,y},{x+w-10,y+38},{x,y+38}};
 polyInk(d,box,4,bg);
 SelectObject(d,tag);SetTextColor(d,bg==slate?paper:ink);
 RECT r={x,y,x+w,y+38};
 DrawTextA(d,s,-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
 if(k&&countButtons<24)buttons[countButtons++]=(Button){r,k};
}
static void click(int x,int y){
 /* Only keyboard holds can drive the wheel. Risk acceptance is keyboard-only. */
 for(int i=0;i<countButtons;i++)if(PtInRect(&buttons[i].rc,(POINT){x,y})){
  SDL_Keycode k=buttons[i].key;
  if(k!=SDLK_SPACE&&k!=SDLK_F10)key(k);
  break;
 }
}
static void drawLab(HDC d,int connected,float x){
 countButtons=0;
 SetBkMode(d,TRANSPARENT);bar(d,0,0,W,H,ink);banner(d);
 label(d,body,32,135,connected?paper:pink,"%s",connected?wtPreset(model)->name:"No wheel selected");
 if(connected)label(d,small,386,141,muted,"%04X / %04X",vid,pid);
 if(!active&&!proposed&&!pulseOnce&&!cut){
  button(d,540,132,165,slate,SDLK_TAB,"Tab   Next device");
  button(d,713,132,136,slate,SDLK_r,"R   Rescan");
 }
 bar(d,32,182,816,1,RGB(57,66,111));
 if(scanOnly){
  label(d,tag,34,199,mint,"INPUT ONLY     /     MOTOR OFF");
  label(d,big,32,224,paper,connected?"Try each control":"Connect a device and press R");
  label(d,small,34,279,ice,"Turn the wheel, press each pedal separately and try the buttons.");
  int n=0;
  for(int j=0;j<16&&n<8;j++)if((axisSeen&(1<<j))&&axisHi[j]-axisLo[j]>256){
    label(d,small,34+(n%2)*380,320+(n/2)*28,paper,"Axis %d     %d  to  %d",j,axisLo[j],axisHi[j]);n++;
  }
  if(lastButton)label(d,body,34,442,gold,"Last button    %d",lastButton);
 }else if(cut||!connected){
  label(d,tag,34,213,pink,"MOTOR OFF");
  label(d,big,32,245,paper,cut?"Output disabled":"Check your connection");
  label(d,small,34,310,ice,"%s",cut?"Close and reopen the lab before testing again.":message);
  if(!cut)label(d,small,34,350,paper,"Close other wheel apps. For inputs only, run Scan-Inputs.cmd.");
 }else if(proposed){
  label(d,tag,34,205,pink,"WARNING     /     SUDDEN WHEEL MOVEMENT CAN CAUSE INJURY");
  if(quickRequest)label(d,big,32,232,paper,"One %d%% pulse for 160 ms",proposed);
  else label(d,big,32,232,paper,"Raise the limit from %d%% to %d%%?",limit,proposed);
  label(d,small,34,297,paper,"Secure the base, use low driver torque and keep the hardware stop within reach.");
  label(d,small,34,328,paper,"Actual torque depends on your base. F8 stops software output only.");
  label(d,small,34,359,ice,quickRequest?"Single use. No force until you hold SPACE.":"This session only. Confirming sends no force.",limit);
  label(d,body,34,424,gold,SDL_GetTicks()-warningAt<1000?"Read the warning first.":held||(GetAsyncKeyState(VK_SPACE)&0x8000)?"Release SPACE first.":"F10    I understand and accept the risk");
  button(d,702,421,145,slate,SDLK_k,"K   Cancel");
 }else if(options){
  label(d,tag,34,201,ice,"ADVANCED     /     OUTPUT PAUSED");
  label(d,body,34,236,paper,"Test method");
  if(model==WT_KD3||wtLimitedX(model))label(d,small,34,283,ice,"DirectInput X only for this wheel");
  else for(int i=0;i<3;i++){
   char b[64];snprintf(b,sizeof b,"%d    %s",i+1,methods[i]);
   button(d,32+i*272,276,263,i==method?gold:slate,SDLK_1+i,b);
  }
  label(d,body,34,346,paper,"Test limit    %d%%",limit);
  if(!wtLimitedX(model)){button(d,300,344,140,slate,SDLK_k,"K   Lower");button(d,450,344,140,slate,SDLK_l,"L   Raise");}
  else label(d,small,298,350,ice,model==WT_EVO_MAX?"EVO Max stays at 2%.":"Link stays at 2% for regular tests.");
  label(d,small,34,401,muted,"Changes affect the lab only. Release SPACE before changing the limit.");
  button(d,32,443,206,gold,SDLK_RETURN,"Enter   Back to test");
  button(d,257,443,309,slate,SDLK_b,"B   Use this level for a pulse");
 }else{
  int result=priorTest&&!active&&!pulseOnce;
  int quick=model!=WT_EVO_MAX&&stage==4&&!kind&&!active&&!pulseOnce&&!customPulse;
  int phase=stage<4?0:result||failed?2:1;
  const char *tabs[]={"01    Steering","02    Force test","03    Result"};
  if(model==300&&stage==4){
   int locked=active||pulseOnce||failed||(result&&observed<0);
   const char *names[]={"1  Steering","2  Cartesian X","3  DirectInput X"};
   for(int i=0;i<3;i++)button(d,32+136*i,193,134,i==method?ice:slate,locked?0:SDLK_1+i,names[i]);
   label(d,tag,449,201,muted,"Limit");
   for(int i=0;i<7;i++){
    char name[10];snprintf(name,sizeof name,"%d%%",capValues[i]);
    button(d,496+51*i,193,51,capValues[i]==limit?gold:slate,locked?0:capKeys[i],name);
   }
  }else for(int i=0;i<3;i++){
   int left=32+i*274;
   label(d,tag,left+2,197,i==phase?gold:i<phase?mint:muted,"%s",tabs[i]);
   bar(d,left,225,266,3,i==phase?gold:i<phase?mint:slate);
  }
  const char *turn[]={"Centre the wheel","Turn slightly left","Turn slightly right","Return to centre"};
  const char *tip[]={"Keep the wheel straight and press Enter to begin.","Hold past -10% briefly. No need to turn to the stop.","Hold past +10% briefly. No need to turn to the stop.","Hold steady in the middle to finish the check."};
  int ready=stage<4?confirm(stage,x):startPose(kind,x);
  int cooldown=stopAt&&SDL_GetTicks()-stopAt<750;
  if(failed){
   label(d,big,32,244,pink,"Test stopped");
   label(d,small,34,304,paper,"%s",message);
   label(d,small,34,352,ice,"Press S to save the details. Check the connection before retrying.");
   button(d,32,431,198,gold,SDLK_r,"R   Check again");
  }else if(result){
   label(d,big,32,244,paper,observed<0?"Did you feel it?":observed?"Force felt":"No force felt");
   label(d,small,34,302,ice,"%s   /   Limit %d%%   /   Peak %.2f%%   /   %s   /   %s",kind?"Spring":"Pulse",testLimit,peak*.01,completed?"Completed":"Stopped early",played?"Driver reported playback":checked?"Driver idle":"Driver status unknown");
   button(d,32,352,185,observed==1?mint:observed<0?gold:slate,SDLK_y,"Y   Felt it");
   button(d,225,352,185,observed==0?gold:slate,SDLK_n,"N   No force");
   if(observed>=0){
    label(d,small,436,360,paper,"Answer recorded. Save once at the end.");
    button(d,32,429,182,slate,kind?SDLK_p:SDLK_c,kind?"P   Try pulse":"C   Try spring");
    button(d,225,429,147,slate,kind?SDLK_c:SDLK_p,kind?"C   Repeat":"P   New pulse");
   }else label(d,small,34,431,muted,"Your answer records what you felt at the rim. It never changes the force.");
  }else{
   if(stage<4)label(d,big,32,244,paper,"%s",turn[stage]);
   else if(quick)label(d,big,32,244,paper,"Choose a pulse");
   else label(d,big,32,244,active?pink:paper,"%s    %d%%",active?"Testing":kind?"Centring spring":"Test pulse",active?testLimit:pulseCap());
   if(stage<4)label(d,small,34,300,ice,"%s",tip[stage]);
   else if(quick)label(d,small,34,300,ice,model==300?"Choose a one-off pulse below or click a limit above for a custom pulse.":"One short vibration (160 ms). Choose a level to review the warning.");
   else label(d,small,34,300,ice,"%s",active?"Release SPACE to stop.":kind&&model==300?"Hold 10 to 16% off centre. Keep both hands on the rim throughout.":kind?"Hold 5 to 28% off centre. Expect a gentle pull towards the middle.":"Hold the wheel steady in the centre. Expect a brief vibration.");
   int left=40,len=668,mid=left+len/2;
   bar(d,left,358,len,10,RGB(48,58,98));
   if(stage==1||stage==2)bar(d,stage==1?mid-102:mid+34,358,68,10,mint);
   else if(stage==4&&kind&&model==300){bar(d,mid-53,358,20,10,mint);bar(d,mid+33,358,20,10,mint);}
   else if(stage==4&&kind){bar(d,mid-93,358,78,10,mint);bar(d,mid+15,358,78,10,mint);}
   else bar(d,mid-13,358,26,10,mint);
   bar(d,mid,349,2,28,paper);
   bar(d,mid+(int)(x*len*.5f)-5,345,10,36,gold);
   label(d,body,738,345,ready?mint:gold,"%+.1f%%",x*100);
   label(d,tag,40,385,muted,"LEFT");label(d,tag,345,385,muted,"CENTRE");label(d,tag,653,385,muted,"RIGHT");
   if(stage<4){
    button(d,32,430,245,ready?gold:slate,SDLK_RETURN,stage?"Enter   Confirm now":"Enter   Start check");
    label(d,small,296,438,ready?mint:muted,"Position %d of 4    /    Motor off",stage+1);
   }else if(quick){
    button(d,32,430,216,gold,SDLK_g,"G   15% pulse");
    button(d,260,430,216,slate,SDLK_t,"T   20% pulse");
    button(d,631,430,216,slate,SDLK_c,"C   Try spring");
   }else{
    button(d,32,430,276,active?pink:ready&&!cooldown?gold:slate,0,active?"Release SPACE to stop":cooldown?"Please wait":!ready?"Move to the green zone":"Hold SPACE to test");
    if(pulseOnce){
     Uint32 elapsed=SDL_GetTicks()-warningAt;
     label(d,small,329,438,gold,"Armed for %u s",elapsed>=10000?0:(10999-elapsed)/1000);
     button(d,693,430,153,slate,SDLK_k,"K   Cancel");
    }else if(!active){
     button(d,323,430,202,slate,kind?SDLK_p:SDLK_c,kind?"P   Switch to pulse":"C   Switch to spring");
     if(limit==2&&!wtLimitedX(model))button(d,538,430,180,slate,SDLK_l,"L   Set 5%");
    }
   }
  }
 }
 bar(d,32,492,816,1,RGB(57,66,111));
 if(!active&&!proposed&&!pulseOnce)button(d,32,504,169,!*saved&&(failed||observed>=0)?gold:slate,SDLK_s,"S   Save report");
 if(*saved&&!proposed&&!pulseOnce&&!active)label(d,small,213,511,ice,"%s",saved);
 else if(!active&&!proposed&&!pulseOnce)label(d,small,214,511,muted,"%s",scanOnly?"Input readings only":attempts?"One report covers this session.":"No game settings changed.");
 if(connected&&!active&&!failed&&!proposed&&!pulseOnce&&!scanOnly&&!cut)
  button(d,688,504,160,slate,SDLK_F2,options?"F2   Back":"F2   Advanced");
 if(active||pulseOnce)label(d,body,34,508,pink,"Hold the rim firmly. Release SPACE to stop.");
 bar(d,0,554,W,48,RGB(25,31,66));
 label(d,tag,33,567,scanOnly?ice:pink,scanOnly?"SCAN ONLY":"F8   Stop FFB");
 label(d,small,167,566,paper,"%s",scanOnly?"No motor tests in this mode.":"Secure base, low torque, hands on rim, hardware stop nearby.");
 label(d,tag,766,567,muted,"Esc   Exit");
}
static void paint(void){
 HDC screen=GetDC(hwnd),dc=CreateCompatibleDC(screen);
 HBITMAP buffer=CreateCompatibleBitmap(screen,W,H);HGDIOBJ old=SelectObject(dc,buffer);
 drawLab(dc,js!=NULL,position());
 BitBlt(screen,0,0,W,H,dc,0,0,SRCCOPY);
 SelectObject(dc,old);DeleteObject(buffer);DeleteDC(dc);ReleaseDC(hwnd,screen);
}

static HFONT type(int pixels,int heavy){
 return CreateFontA(-pixels,0,0,0,heavy?900:500,heavy,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Segoe UI");
}
static int selftest(void){
 #define HIDP(id,col,inst) "\\\\?\\HID#VID_0EB7&PID_" id "&Col" col "#" inst "#{4d1e55b2}"
 assert(wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0020","02","6&172dec84&1&0001")));
 assert(wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),"\\\\?\\hid#vid_0eb7&pid_0020&col02#6&172DEC84&1&0001#{4d1e55b2}"));
 assert(!wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0020","02","6&99999999&1&0001")));
 assert(!wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0004","02","6&172dec84&1&0001")));
 assert(!wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0020","01","6&172dec84&1&0000")));
 assert(!wtSameUsb("\\\\?\\HID#VID_0EB7&PID_0020#6&1&0&0000#{a}","\\\\?\\HID#VID_0EB7&PID_0020#6&1&0&0001#{a}"));
 assert(!wtSameUsb(NULL,NULL)&&!wtSameUsb("","")&&!wtSameUsb("XInput#0","XInput#1"));
 assert(!wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0020","01","6&172dec84&1&0001")));
 assert(!wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0020","02","6&172dec84&1&0007")));
 assert(!wtSameUsb(HIDP("0020","01","6&172dec84&1&0000"),HIDP("0020","02","6&172dec84&1&0001") "x"));
 assert(!wtSameUsb(HIDP("0004","01","6&172dec84&1&0000"),HIDP("0004","02","6&172dec84&1&0001")));
 #undef HIDP
 char version[64];
 assert(driverDigits(L"2.11.57.0",version)&&!strcmp(version,"2.11.57.0"));
 assert(!driverDigits(L"test/path",version)&&!driverDigits(L"1..3",version)&&!driverDigits(L"",version));
 assert(safeId(0x10f5,0x7130,NULL)==WT_KD3&&!safeId(0x10f5,0x7077,"VelocityOne Race KD3"));
 assert(safeId(0xeb7,0x20,NULL)==WT_FANATEC&&!safeId(0xeb7,4,NULL)&&!safeId(0xeb7,0xe07,NULL)&&!safeId(0xeb7,0x183b,NULL));
 assert(safeId(0x044f,0xb689,"Thrustmaster TS-PC Racer")==WT_TSPC&&defaultMethod(WT_TSPC)==X_AXIS);
 assert(!safeId(0x044f,0xb689,"TS-PC pedals")&&!safeId(0x044f,0xb65d,"TS-PC Racer"));
 assert(safeId(0x044f,0xb66e,NULL)==300&&safeId(0x346e,5,NULL)==WT_R3);
 assert(!safeId(0x044f,0xb660,NULL)&&!safeId(0x346e,1,"MOZA CRP2")&&!safeId(0x044f,0xb65d,"T300"));
 assert(confirm(0,0)&&confirm(1,-.2f)&&confirm(2,.2f)&&confirm(3,0));
 assert(!confirm(1,.2f)&&!confirm(2,-.2f)&&!pose(0,.1f)&&!pose(1,0));
 for(int i=0;i<32;i++)assert(allowed(i&1?4:0,i&2,i&4,i&8,i&16,15,0)==(i==15));
 for(int cap=2;cap<=30;cap=cap==2?5:cap+5)for(int spring=0;spring<2;spring++)
 for(int ms=0;ms<650;ms++)for(int x=-100;x<=100;x++){
  float f=demand(spring,ms,x*.01f,cap);
  assert(isfinite(f)&&fabsf(f)<=cap*.01f+.000001f);
  if(spring)assert(f*x<=0);
  if(ms>=(spring?550:160))assert(!f&&!allowed(4,1,1,1,0,ms,spring));
 }
 assert(!demand(1,200,.5f,35)&&!demand(1,200,.5f,7)&&!demand(1,200,NAN,5));
 assert(demand(1,150,.25f,5)<-.049f&&demand(0,10,0,2)>.019f);
 for(int i=0;i<3000;i++)record("test record %d",i);
 assert(used<sizeof history&&strstr(history,"test record 2999"));
 return 0;
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE prior,LPSTR args,int show){
 if(!strcmp(args,"--self-test"))return selftest();
 scanOnly=!strcmp(args,"--scan")||!strcmp(args,"--check-scan");
 int preview=!strcmp(args,"--check-ui")||!strcmp(args,"--check-scan");
 SDL_SetMainReady();
 if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS|(preview?0:SDL_INIT_JOYSTICK|(scanOnly?0:SDL_INIT_HAPTIC))))return 2;
 window=SDL_CreateWindow("OutRun 2 SP SDX  /  Wheel Test 21  /  RC8",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,preview?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN);
 SDL_SysWMinfo info;SDL_VERSION(&info.version);
 if(!window||!SDL_GetWindowWMInfo(window,&info))return 3;
 hwnd=info.info.win.window;
 title=type(54,1);body=type(23,1);small=type(17,0);big=type(39,1);tag=type(16,1);
 if(!preview)choose(0);
 int quit=preview;Uint32 next=0;
 do{
  SDL_Event e;
  if(!cut&&(GetAsyncKeyState(VK_F8)&0x8000))key(SDLK_F8);
  while(SDL_PollEvent(&e)){
   if(e.type==SDL_QUIT||(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE)){quit=1;break;}
   if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){
    held=tracking=0;if(active)finish("Focus lost.");resetLimit();note("Focus lost. Limit reset to 2%.");
   }
   if(scanOnly&&js&&e.type==SDL_JOYBUTTONDOWN&&e.jbutton.which==SDL_JoystickInstanceID(js))lastButton=1+e.jbutton.button;
   if(e.type==SDL_JOYDEVICEREMOVED||e.type==SDL_JOYDEVICEADDED){
    if(active)finish("Device change.");resetLimit();held=stage=tracking=options=priorTest=failed=0;observed=-1;note("Device change. Repeat the X checks.");
    if(js&&!(scanOnly?SDL_JoystickGetAttached(js):uniqueWheel())){SDL_JoystickClose(js);js=NULL;model=stage=0;note("Device change. Press R to scan.");}
    else if(!js&&!cut&&e.type==SDL_JOYDEVICEADDED)choose(0);
   }
   if(e.type==SDL_KEYUP&&e.key.keysym.sym==SDLK_SPACE){held=0;if(active)finish("Stopped.");}
   if(!preview&&e.type==SDL_MOUSEBUTTONUP&&e.button.button==SDL_BUTTON_LEFT)click(e.button.x,e.button.y);
   if(!preview&&e.type==SDL_KEYDOWN&&!e.key.repeat)key(e.key.keysym.sym);
  }
  if(!quit){if(scanOnly)sampleInputs();else{guide(SDL_GetTicks());expirePulse();step();}}
  if(preview||(Sint32)(SDL_GetTicks()-next)>=0){paint();next=SDL_GetTicks()+33;}
  SDL_Delay(active?1:7);
 }while(!quit);
 finish("Closed.");if(js)SDL_JoystickClose(js);
 DeleteObject(title);DeleteObject(body);DeleteObject(small);DeleteObject(tag);DeleteObject(big);
 SDL_DestroyWindow(window);SDL_Quit();return 0;
}
