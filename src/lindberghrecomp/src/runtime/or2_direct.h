/* Wheel Test 09. Native DirectInput output only. SDL retains input and calibration.
   One exclusive device, one verified X actuator, one finite effect. */
#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <dinput.h>
typedef struct {
 IDirectInput8W *api;
 IDirectInputDevice8W *device;
 IDirectInputEffect *effect;
 int running,lastStatus;
 DWORD statusAt;
 LONG low,high;
} WTNative;
enum {WT_LEASE_US=100000};
typedef struct {DWORD product;GUID instance;int matches;} WTMatch;
static BOOL CALLBACK wtDIEnumerate(const DIDEVICEINSTANCEW *info,void *user){
 WTMatch *m=user;
 if(info->guidProduct.Data1==m->product){m->instance=info->guidInstance;m->matches++;}
 return DIENUM_CONTINUE;
}
typedef struct {int count,x;} WTAxes;
static BOOL CALLBACK wtDIActuator(const DIDEVICEOBJECTINSTANCEW *a,void *user){
 WTAxes *axes=user;
 if((a->dwType&DIDFT_FFACTUATOR)||(a->dwFlags&DIDOI_FFACTUATOR)){
  axes->count++;
  if(a->dwOfs==DIJOFS_X&&IsEqualGUID(&a->guidType,&GUID_XAxis))axes->x++;
 }
 return DIENUM_CONTINUE;
}
static int wtDIStop(WTNative *n){
 if(!n->effect||!n->running)return 1;
 if(FAILED(IDirectInputEffect_Stop(n->effect))){
  if(!n->device||FAILED(IDirectInputDevice8_SendForceFeedbackCommand(n->device,DISFFC_STOPALL)))return 0;
 }
 n->running=0;return 1;
}
static void wtDIRelease(WTNative *n){
 if(n->effect){
  wtDIStop(n);IDirectInputEffect_Unload(n->effect);IDirectInputEffect_Release(n->effect);
 }
 if(n->device){IDirectInputDevice8_Unacquire(n->device);IDirectInputDevice8_Release(n->device);}
 if(n->api)IDirectInput8_Release(n->api);
 *n=(WTNative){0};
}
static int wtDIOpen(WTNative *n,HWND win,unsigned vid,unsigned pid,const char *path){
 WTMatch match={.product=MAKELONG(vid,pid)};
 WTAxes axes={0};
 DIDEVCAPS caps={.dwSize=sizeof caps};
 DIEFFECTINFOW info={.dwSize=sizeof info};
 DWORD axis=DIJOFS_X;LONG direction=1;
 DICONSTANTFORCE zero={0};
 DIEFFECT fx={.dwSize=sizeof fx,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS,
   .dwDuration=WT_LEASE_US,.dwGain=DI_FFNOMINALMAX,.dwTriggerButton=DIEB_NOTRIGGER,
   .cAxes=1,.rgdwAxes=&axis,.rglDirection=&direction,
   .cbTypeSpecificParams=sizeof zero,.lpvTypeSpecificParams=&zero};
 DIPROPDWORD ac={{sizeof ac,sizeof ac.diph,0,DIPH_DEVICE},DIPROPAUTOCENTER_OFF};
 DIPROPGUIDANDPATH gp={{sizeof gp,sizeof gp.diph,0,DIPH_DEVICE}};
 HRESULT hr=E_INVALIDARG;
 const char *why="unknown device";
 if(!vid||!pid||!win||n->device)return 0;
 #define WT_DI(step,call) do{why=step;hr=(call);if(FAILED(hr))goto fail;}while(0)
 WT_DI("DirectInput8",DirectInput8Create(GetModuleHandleW(NULL),DIRECTINPUT_VERSION,&IID_IDirectInput8W,(void**)&n->api,NULL));
 WT_DI("enumeration",IDirectInput8_EnumDevices(n->api,DI8DEVCLASS_GAMECTRL,wtDIEnumerate,&match,DIEDFL_ATTACHEDONLY|DIEDFL_FORCEFEEDBACK));
 if(match.matches!=1){why="missing or ambiguous FFB device";goto fail;}
 WT_DI("device",IDirectInput8_CreateDevice(n->api,&match.instance,&n->device,NULL));
 IDirectInputDevice8W *dev=n->device;
 WT_DI("capabilities",IDirectInputDevice8_GetCapabilities(dev,&caps));
 if(!(caps.dwFlags&DIDC_FORCEFEEDBACK)){why="no FFB";goto fail;}
 if(path&&!strncmp(path,"\\\\?\\",4)){
  wchar_t requested[MAX_PATH];
  WT_DI("device path",IDirectInputDevice8_GetProperty(dev,DIPROP_GUIDANDPATH,&gp.diph));
  if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,requested,MAX_PATH)||
     _wcsicmp(requested,gp.wszPath)){why="device path mismatch";goto fail;}
 }
 WT_DI("axis format",IDirectInputDevice8_SetDataFormat(dev,&c_dfDIJoystick2));
 DIPROPRANGE range={{sizeof range,sizeof range.diph,DIJOFS_X,DIPH_BYOFFSET}};
 WT_DI("steering range",IDirectInputDevice8_GetProperty(dev,DIPROP_RANGE,&range.diph));
 if(range.lMin>=range.lMax){why="invalid steering range";goto fail;}
 n->low=range.lMin;n->high=range.lMax;
 WT_DI("actuators",IDirectInputDevice8_EnumObjects(dev,wtDIActuator,&axes,DIDFT_AXIS|DIDFT_FFACTUATOR));
 if(axes.count!=1||axes.x!=1){why="expected one steering X actuator";goto fail;}
 WT_DI("constant force support",IDirectInputDevice8_GetEffectInfo(dev,&info,&GUID_ConstantForce));
 if(!(info.dwStaticParams&DIEP_DURATION)){why="no finite duration";goto fail;}
 WT_DI("exclusive access",IDirectInputDevice8_SetCooperativeLevel(dev,win,DISCL_EXCLUSIVE|DISCL_FOREGROUND));
 /* Do not increase the device's global gain or change its steering range. */
 HRESULT centre=IDirectInputDevice8_SetProperty(dev,DIPROP_AUTOCENTER,&ac.diph);
 WT_DI("acquire",IDirectInputDevice8_Acquire(dev));
 WT_DI("create constant",IDirectInputDevice8_CreateEffect(dev,&GUID_ConstantForce,&fx,&n->effect,NULL));
 DIEFFECT actual={.dwSize=sizeof actual,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS};
 WT_DI("duration readback",IDirectInputEffect_GetParameters(n->effect,&actual,DIEP_DURATION));
 if(!actual.dwDuration||actual.dwDuration>WT_LEASE_US){why="invalid device expiry";goto fail;}
 fprintf(stderr,"[wheel] DirectInput %04x:%04x X, duration %lu us, autocentre %s\n",vid,pid,actual.dwDuration,SUCCEEDED(centre)?"off requested":"unknown");
 n->lastStatus=-1;return 1;
fail:
 fprintf(stderr,"[wheel] DirectInput unavailable: %s (%08lx), no output\n",why,(unsigned long)hr);
 wtDIRelease(n);return 0;
 #undef WT_DI
}
/* The cooperative mode can cost SDL its input on some drivers. Check the
   physical axis against the calibrated SDL sample before sending any force.
   Reacquire only when starting from rest, never replay a lost command. */
static int wtDIAxis(WTNative *n,int *raw){
 DIJOYSTATE2 state={0};
 if(!n->device||n->low>=n->high)return 0;
 HRESULT hr=IDirectInputDevice8_Poll(n->device);
 if(FAILED(hr)&&!n->running&&(hr==DIERR_INPUTLOST||hr==DIERR_NOTACQUIRED)){
  if(FAILED(IDirectInputDevice8_Acquire(n->device)))return 0;
  hr=IDirectInputDevice8_Poll(n->device);
 }
 if(FAILED(hr)||FAILED(IDirectInputDevice8_GetDeviceState(n->device,sizeof state,&state))||
    state.lX<n->low||state.lX>n->high)return 0;
 *raw=(int)(((double)state.lX-n->low)*65535.0/((double)n->high-n->low)+0.5)-32768;
 return 1;
}
/* Signed game convention is positive right. Never silently retry with an
   indefinite duration or switch to a different device after a failed write. */
static int wtDIWrite(WTNative *n,float request,int limit,Uint32 now){
 if(!n->effect||!isfinite(request)||limit<0||limit>20)return 0;
 int cap=limit*100;
 LONG level=(LONG)(fmaxf(-1.f,fminf(1.f,request))*10000.f);
 if(level>cap)level=cap;
 if(level< -cap)level=-cap;
 if(!level)return wtDIStop(n);
 DICONSTANTFORCE cf={-level};
 DIEFFECT fx={.dwSize=sizeof fx,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS,
              .cbTypeSpecificParams=sizeof cf,.lpvTypeSpecificParams=&cf};
 int check=!n->running||now-n->statusAt>=100;
 n->running=1;
 HRESULT result=IDirectInputEffect_SetParameters(n->effect,&fx,DIEP_TYPESPECIFICPARAMS|DIEP_START);
 if(FAILED(result)){
  fprintf(stderr,"[wheel] DirectInput write failed %08lx\n",(unsigned long)result);
  wtDIStop(n);return 0;
 }
 if(check){
  DWORD flags=0;n->statusAt=now;
  n->lastStatus=SUCCEEDED(IDirectInputEffect_GetEffectStatus(n->effect,&flags))?!!(flags&DIEGES_PLAYING):-1;
 }
 return 1;
}
