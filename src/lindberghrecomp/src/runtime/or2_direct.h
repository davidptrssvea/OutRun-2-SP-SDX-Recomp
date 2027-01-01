/* Wheel Test 12. Native DirectInput output only. SDL retains input and calibration.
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
 DWORD statusAt,renewed,renewMs;
 int continuous,byID;
 LONG previous;
 unsigned starts,updates;
 LONG low,high;
} WTNative;
enum {WT_LEASE_US=100000};
enum {WT_ENTRIES=8};
typedef struct {DWORD product;GUID instance[WT_ENTRIES];int matches;} WTMatch;
static BOOL CALLBACK wtDIEnumerate(const DIDEVICEINSTANCEW *info,void *user){
 WTMatch *m=user;
 if(info->guidProduct.Data1==m->product){if(m->matches<WT_ENTRIES)m->instance[m->matches]=info->guidInstance;m->matches++;}
 return DIENUM_CONTINUE;
}
/* EnumObjects reports native offsets. DIJOFS_X belongs to the application's
   data format. Resolve that offset once, then match the actual object ID. */
#ifndef WT_DI_TRACE
#define WT_DI_TRACE(...) do{fprintf(stderr,"[wheel] " __VA_ARGS__);fprintf(stderr,"\n");}while(0)
#endif
typedef struct {DWORD id;int count,x,y,kd3,paired,strictX;} WTAxes;
static int wtDIPairModel(unsigned vid,unsigned pid){
 return (vid==0x3670&&pid==0x0501)||(vid==0x346e&&pid==5)||(vid==0x16d0&&pid==0x0d66);
}
static int wtDISameAxis(DWORD a,DWORD b){
 return (a&DIDFT_AXIS)&&(b&DIDFT_AXIS)&&DIDFT_GETTYPE(a)==DIDFT_GETTYPE(b)&&
        DIDFT_GETINSTANCE(a)==DIDFT_GETINSTANCE(b);
}
static int wtDIAxesValid(const WTAxes *a){
 if(a->x!=1)return 0;
 if(a->count==1)return !a->kd3;
 return (a->kd3||a->paired)&&a->count==2&&a->strictX&&a->y==1;
}
static BOOL CALLBACK wtDIActuator(const DIDEVICEOBJECTINSTANCEW *a,void *user){
 WTAxes *axes=user;
 if((a->dwType&DIDFT_FFACTUATOR)||(a->dwFlags&DIDOI_FFACTUATOR)){
  axes->count++;
  int x=IsEqualGUID(&a->guidType,&GUID_XAxis),y=IsEqualGUID(&a->guidType,&GUID_YAxis);
  WT_DI_TRACE("actuator %d / %s / id %08lx / flags %08lx / usage %u:%u",
     axes->count,x?"X":y?"Y":"other",a->dwType,a->dwFlags,a->wUsagePage,a->wUsage);
  if(wtDISameAxis(a->dwType,axes->id)&&x){
   axes->x++;
   axes->strictX=(a->dwFlags&DIDOI_FFACTUATOR)&&a->wUsagePage==1&&a->wUsage==48;
  }
  if((a->dwType&DIDFT_AXIS)&&DIDFT_GETINSTANCE(a->dwType)!=DIDFT_GETINSTANCE(axes->id)&&y&&
     (a->dwFlags&DIDOI_FFACTUATOR)&&a->wUsagePage==1&&a->wUsage==49)axes->y++;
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
/* A wheel can list several FFB entries. Only an exact match of the path that
   SDL opened may choose between them. Returns -1 if none or more than one. */
static int wtDIPick(IDirectInput8W *api,const WTMatch *m,const char *path){
 wchar_t want[MAX_PATH];int found=-1;
 if(m->matches==1)return 0;
 if(m->matches<1||m->matches>WT_ENTRIES||!path||strncmp(path,"\\\\?\\",4)||
    !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,want,MAX_PATH))return -1;
 for(int i=0;i<m->matches;i++){
  IDirectInputDevice8W *dev=NULL;
  DIPROPGUIDANDPATH gp={{sizeof gp,sizeof gp.diph,0,DIPH_DEVICE}};
  if(FAILED(IDirectInput8_CreateDevice(api,&m->instance[i],&dev,NULL)))return -1;
  int same=SUCCEEDED(IDirectInputDevice8_GetProperty(dev,DIPROP_GUIDANDPATH,&gp.diph))&&!_wcsicmp(want,gp.wszPath);
  IDirectInputDevice8_Release(dev);
  if(same){if(found>=0)return -1;found=i;}
 }
 return found;
}
/* Configure a single zero-magnitude steering effect offline. In particular
   never pass the KD3's two-actuator layout to the SDL effect creator. */
static HRESULT wtDIStage(WTNative *n,DIEFFECT *fx){
 HRESULT hr=IDirectInputDevice8_CreateEffect(n->device,&GUID_ConstantForce,NULL,&n->effect,NULL);
 if(FAILED(hr))return hr;
 hr=IDirectInputEffect_SetParameters(n->effect,fx,DIEP_ALLPARAMS|DIEP_NODOWNLOAD);
 if(FAILED(hr))return hr;
 DWORD ids[2]={0};LONG dirs[2]={0};DICONSTANTFORCE force={1};
 DIEFFECT got={.dwSize=sizeof got,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTIDS,
   .cAxes=2,.rgdwAxes=ids,.rglDirection=dirs,.lpvTypeSpecificParams=&force,.cbTypeSpecificParams=sizeof force};
 hr=IDirectInputEffect_GetParameters(n->effect,&got,DIEP_AXES|DIEP_DIRECTION|DIEP_DURATION|
    DIEP_GAIN|DIEP_TRIGGERBUTTON|DIEP_TYPESPECIFICPARAMS);
 if(FAILED(hr))return hr;
 if(got.cAxes!=1||ids[0]!=fx->rgdwAxes[0]||dirs[0]!=1||got.dwDuration!=WT_LEASE_US||
    got.dwGain!=DI_FFNOMINALMAX||got.dwTriggerButton!=DIEB_NOTRIGGER||
    got.cbTypeSpecificParams!=sizeof force||force.lMagnitude)return E_FAIL;
 return DI_OK;
}
static int wtDIOpen(WTNative *n,HWND win,unsigned vid,unsigned pid,const char *path){
 WTMatch match={.product=MAKELONG(vid,pid)};
 WTAxes axes={.kd3=vid==0x10f5&&pid==0x7130,.paired=wtDIPairModel(vid,pid)};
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
 int pick=wtDIPick(n->api,&match,path);
 if(pick<0){why="missing or ambiguous FFB device";goto fail;}
 WT_DI("device",IDirectInput8_CreateDevice(n->api,&match.instance[pick],&n->device,NULL));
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
 DIDEVICEOBJECTINSTANCEW x={.dwSize=sizeof x};
 WT_DI("steering object",IDirectInputDevice8_GetObjectInfo(dev,&x,DIJOFS_X,DIPH_BYOFFSET));
 if(!IsEqualGUID(&x.guidType,&GUID_XAxis)||!(x.dwType&DIDFT_AXIS)||
    (axes.kd3&&(!(x.dwFlags&DIDOI_FFACTUATOR)||x.wUsagePage!=1||x.wUsage!=48))){
  why="unverified steering X";goto fail;
 }
 axes.id=x.dwType;
 WT_DI("actuators",IDirectInputDevice8_EnumObjects(dev,wtDIActuator,&axes,DIDFT_AXIS|DIDFT_FFACTUATOR));
 WT_DI_TRACE("X id %08lx / flags %08lx / usage %u:%u / actuators %d X %d Y %d",
    x.dwType,x.dwFlags,x.wUsagePage,x.wUsage,axes.count,axes.x,axes.y);
 if(!wtDIAxesValid(&axes)){why="ambiguous steering actuator";hr=E_INVALIDARG;goto fail;}
 if(axes.count==2&&(!(x.dwFlags&DIDOI_FFACTUATOR)||x.wUsagePage!=1||x.wUsage!=48)){
  why="unverified paired X";hr=E_INVALIDARG;goto fail;
 }
 WT_DI("constant force support",IDirectInputDevice8_GetEffectInfo(dev,&info,&GUID_ConstantForce));
 if(!(info.dwStaticParams&DIEP_DURATION)){why="no finite duration";goto fail;}
 WT_DI("exclusive access",IDirectInputDevice8_SetCooperativeLevel(dev,win,DISCL_EXCLUSIVE|DISCL_FOREGROUND));
 /* Do not increase the device's global gain or change its steering range. */
 HRESULT centre=E_FAIL;
 DIEFFECT actual={.dwSize=sizeof actual,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS};
 if(axes.count==2||(vid==0x3670&&pid==0x0501)){
  n->byID=1;axis=axes.id;fx.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTIDS;
  WT_DI("zero X readback",wtDIStage(n,&fx));
  WT_DI("acquire",IDirectInputDevice8_Acquire(dev));
  WT_DI("download zero X",IDirectInputEffect_Download(n->effect));
  if(hr==DI_DOWNLOADSKIPPED)goto fail;
  actual.dwDuration=WT_LEASE_US;
 }else{
  centre=IDirectInputDevice8_SetProperty(dev,DIPROP_AUTOCENTER,&ac.diph);
  WT_DI("acquire",IDirectInputDevice8_Acquire(dev));
  WT_DI("create constant",IDirectInputDevice8_CreateEffect(dev,&GUID_ConstantForce,&fx,&n->effect,NULL));
  WT_DI("duration readback",IDirectInputEffect_GetParameters(n->effect,&actual,DIEP_DURATION));
  if(!actual.dwDuration||actual.dwDuration>WT_LEASE_US){why="invalid device expiry";goto fail;}
 }
 fprintf(stderr,"[wheel] DirectInput %04x:%04x X id %08lx / %d actuators, duration %lu us, autocentre %s\n",
   vid,pid,axes.id,axes.count,actual.dwDuration,n->byID?"unchanged":SUCCEEDED(centre)?"off requested":"unknown");
 /* Only update a playing effect when the driver advertises it.
    Schedule renewal at half the duration reported by the driver. */
 n->renewMs=actual.dwDuration/2000;
 n->continuous=!!(info.dwDynamicParams&DIEP_TYPESPECIFICPARAMS)&&n->renewMs>=10;
 fprintf(stderr,"[wheel] DirectInput dynamic magnitude %d / renewal %lu ms\n",n->continuous,n->renewMs);
 WT_DI_TRACE("DirectInput Ready / verified X / %d actuator(s) / %s",axes.count,n->byID?"single X readback":"single X");
 n->lastStatus=-1;return 1;
fail:
 WT_DI_TRACE("DirectInput unavailable: %s (%08lx), no output",why,(unsigned long)hr);
 wtDIRelease(n);return 0;
 #undef WT_DI
}
/* The cooperative mode can cost SDL its input on some drivers. Check the
   physical axis against the calibrated SDL sample before sending any force.
   Reacquire only when starting from rest, never replay a lost command. */
static int wtDIAxisRead(WTNative *n,int *raw,int allowAcquire){
 DIJOYSTATE2 state={0};
 if(!n->device||n->low>=n->high)return 0;
 HRESULT hr=IDirectInputDevice8_Poll(n->device);
 if(FAILED(hr)&&allowAcquire&&!n->running&&(hr==DIERR_INPUTLOST||hr==DIERR_NOTACQUIRED)){
  hr=IDirectInputDevice8_Acquire(n->device);
  if(FAILED(hr)){WT_DI_TRACE("DirectInput acquire failed %08lx",(unsigned long)hr);return 0;}
  hr=IDirectInputDevice8_Poll(n->device);
 }
 if(FAILED(hr)){WT_DI_TRACE("DirectInput poll failed %08lx",(unsigned long)hr);return 0;}
 hr=IDirectInputDevice8_GetDeviceState(n->device,sizeof state,&state);
 if(FAILED(hr)){WT_DI_TRACE("DirectInput state failed %08lx",(unsigned long)hr);return 0;}
 if(state.lX<n->low||state.lX>n->high){
  WT_DI_TRACE("DirectInput X outside range %ld [%ld,%ld]",state.lX,n->low,n->high);
  return 0;
 }
 *raw=(int)(((double)state.lX-n->low)*65535.0/((double)n->high-n->low)+0.5)-32768;
 return 1;
}
static int wtDIAxis(WTNative *n,int *raw){return wtDIAxisRead(n,raw,1);}
/* Signed game convention is positive right. Never silently retry with an
   indefinite duration or switch to a different device after a failed write. */
static int wtDIWrite(WTNative *n,float request,int limit,Uint32 now){
 if(!n->effect||!isfinite(request)||limit<0||limit>100)return 0;
 int cap=limit*100;
 LONG level=(LONG)(fmaxf(-1.f,fminf(1.f,request))*10000.f);
 if(level>cap)level=cap;
 if(level< -cap)level=-cap;
 if(!level)return wtDIStop(n);
 DICONSTANTFORCE cf={-level};
 DIEFFECT fx={.dwSize=sizeof fx,.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS,
              .cbTypeSpecificParams=sizeof cf,.lpvTypeSpecificParams=&cf};
 if(n->byID)fx.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTIDS;
 int check=!n->running||now-n->statusAt>=100;
 int start=!n->continuous||!n->running||n->lastStatus==0||now-n->renewed>=n->renewMs;
 if(!start&&level==n->previous&&!check)return 1;
 n->running=1;
 HRESULT result=IDirectInputEffect_SetParameters(n->effect,&fx,DIEP_TYPESPECIFICPARAMS|(start?DIEP_START:DIEP_NORESTART));
 if(!start&&(result==DIERR_EFFECTPLAYING||result==DIERR_UNSUPPORTED)){
   n->continuous=0;start=1;
   fprintf(stderr,"[wheel] dynamic update declined, retaining finite starts\n");
   result=IDirectInputEffect_SetParameters(n->effect,&fx,DIEP_TYPESPECIFICPARAMS|DIEP_START);
 }
 if(FAILED(result)||result==DI_DOWNLOADSKIPPED){
  WT_DI_TRACE("DirectInput %s failed %08lx",start?"start":"update",(unsigned long)result);
  wtDIStop(n);return 0;
 }
 if(start||result==DI_EFFECTRESTARTED){n->renewed=now;n->starts++;}else n->updates++;
 n->previous=level;
 if(check||n->lastStatus==0){
  DWORD flags=0;n->statusAt=now;
  n->lastStatus=SUCCEEDED(IDirectInputEffect_GetEffectStatus(n->effect,&flags))?!!(flags&DIEGES_PLAYING):-1;
 }
 return 1;
}
