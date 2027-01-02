/* Per-device wheel setup, drawn by the existing launcher. A keyboard works
   through the whole workflow even before a controller mapping exists. */
typedef struct {
 WTProfile p;int model,noForce,crp,tune,line,pn,pr[WT_AXES],po[WT_AXES];wchar_t pedalName[85],leverName[85];int stage,n,origin[WT_AXES],raw[WT_AXES];
 int lastInput,buttons,hats,bindingBox,boxConnected; wchar_t boxName[85];
 int button,conflict,gateStep,assigned[6],leverStep,leverFirst,leverConnected,slot,saved;
 const wchar_t *notice;
} WTDraft;
/* A short, local scan report for issue #5. Do not log device names,
   paths, serials, GUIDs, account names or raw control samples. */
static void wtReport(int selected, SDL_Joystick *js){
 wchar_t path[MAX_PATH];
 int n=swprintf(path,MAX_PATH,L"%ls\\Wheel-check.txt",localRoot.path);
 if(n<1||n>=MAX_PATH)return;
 FILE *f=_wfopen(path,L"w");
 if(!f)return;
 SDL_version version;SDL_GetVersion(&version);
 int count=SDL_NumJoysticks();
 fprintf(f,"SDX Wheel Test 21 / 0.8.0-rc9 / SDL %u.%u.%u / devices=%d\n",
   version.major,version.minor,version.patch,count);
 for(int i=0;i<count;i++){
   fprintf(f,"Device %d VID=%04x PID=%04x model=%d gamepad=%d%s\n",i,
    SDL_JoystickGetDeviceVendor(i),SDL_JoystickGetDeviceProduct(i),
    wtModel(i),SDL_IsGameController(i),i==selected?" selected":wtShifter(i)?" TH8A":wtCRP(i)==2?" CRP2 pedals":wtCRP(i)?" CRP family pedals":"");
 }
 if(js&&selected>=0&&SDL_JoystickGetDeviceVendor(selected)==0x346e&&SDL_JoystickGetDeviceProduct(selected)==5){
   int named=wtIdentify(0x346e,5,SDL_JoystickName(js));
   fprintf(f,"R3 check: %s / named model %d / resolved model %d\n",
       named==WT_R3?"USB ID":wtModel(selected)==WT_R3?"combined wheel layout":"unverified layout",named,wtModel(selected));
 }
 if(js&&selected>=0)fprintf(f,"FFB profile %s / ID check %s\n",wtPreset(wtModel(selected))->name,
     wtCanForce(selected)?"eligible (driver support not tested)":wtForceCheck(selected)==WT_DUPLICATE?
       "input only - duplicate device ID":"input only - unverified USB ID");
 if(js&&selected>=0&&wtModel(selected)==WT_LINK)
   fprintf(f,"Simucube Link candidate / SDL haptic %d / native X verification required / no automatic forces\n",SDL_JoystickIsHaptic(js));
 if(js)fprintf(f,"Opened: axes=%d buttons=%d hats=%d\n",
   SDL_JoystickNumAxes(js),SDL_JoystickNumButtons(js),SDL_JoystickNumHats(js));
 else fputs(selected<0?"No supported wheel found.\n":"Could not open wheel.\n",f);
 fclose(f);
}
static int wtFind(void){
 /* USB enumeration order can change at boot. Prefer a calibrated base,
    then a known base, then input-only candidates. Never select a bare Link. */
 int pick=-1,best=0;
 for(int i=0;i<SDL_NumJoysticks();i++){
   if(wtShifter(i)||wtCRP(i))continue;
   char g[33];WTProfile p;wtDeviceGuid(i,g);
   int saved=wtLoad(g,&p),model=wtModel(i);
   if(!saved&&(!model||model==WT_LINK))continue;
   SDL_Joystick *js=SDL_JoystickOpen(i);if(!js)continue;
   int axes=SDL_JoystickNumAxes(js);
   SDL_JoystickClose(js);
   if(axes<=0||axes>WT_AXES)continue;
   int score=(wtCanForce(i)?4:0)+(saved&&p.steer>=0&&p.steer<axes?2:0)+!!model;
   if(score>best){best=score;pick=i;}
 }
 return pick;
}
static void wtStart(WTDraft *d,int n){
 memset(d,0,sizeof *d);
 wtDefaults(&d->p,WT_GENERIC);d->model=WT_GENERIC;
 d->n=n<WT_AXES?n:WT_AXES;d->button=-1;
 for(int k=0;k<WT_KEYS;k++)d->p.keys[k]=-1;
}
/* Only new R12 slots can inherit a USB pedal suggestion. Duplicate
   controllers, disconnected devices and saved slots need explicit input. */
static int wtAutoCRP(void){
 int choice=-1;
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtCRP(i)){
  if(choice>=0)return -1;
  choice=i;
 }
 return choice;
}
static void wtDrafts(WTDraft drafts[WT_SLOTS],WTDraft *d,const char *g,int n){
 WTBank b;wtReadBank(g,&b);
 for(int i=0;i<WT_SLOTS;i++){
   WTDraft *v=&drafts[i];wtStart(v,n);
   v->slot=i;v->saved=b.mask;
   if((b.mask&(1<<i))&&wtValid(&b.slot[i],v->n)){v->p=b.slot[i];v->stage=5;}
 }
 *d=drafts[b.selected];
}
/* Suggested SDL button indices. B remaps each action. Never seed a saved
   slot, an imported profile or a wheel without enough physical buttons. */
static int wtSeedButtons(WTProfile *p,int ix){
 int layout[WT_LAYOUT];if(!wtXboxLayout(ix,layout))return 0;
 memcpy(p->keys,layout,sizeof p->keys);
 return 1;
}
/* Optional T300RS kit. Restrict the suggested calibration to the exact
   reported PC layout. Preview only, never save or start FFB on detection. */
static void wtT300Preview(WTDraft *v,const char *g,int ix){
 if(v->model!=300||v->saved||v->stage||v->noForce||v->n!=4||
    SDL_JoystickGetDeviceVendor(ix)!=0x044f||SDL_JoystickGetDeviceProduct(ix)!=0xb66e)return;
 char path[MAX_PATH];
 if(!wtPath(path,g)||GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES||GetLastError()!=ERROR_FILE_NOT_FOUND)return;
 SDL_Joystick *js=SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(ix));
 if(!js||!SDL_JoystickGetAttached(js)||!wtMatch(ix,g)||SDL_JoystickNumAxes(js)!=4||
    SDL_JoystickNumButtons(js)!=13||SDL_JoystickNumHats(js)!=1)return;
 int shifters=0;
 for(int i=0;i<SDL_NumJoysticks();i++){
  if(i!=ix&&wtModel(i)==300)return;
  if(wtShifter(i))shifters++;
 }
 if(shifters>1)return;
 WTProfile p={.steer=0,.mid=0,.left=-32768,.right=32767,
   .gas=2,.idle=32767,.full=-32768,.brake=1,.free=32767,.down=-32768,
   .range=100,.steerDead=0,.pedalDead=4,.spring=85,.damper=80};
 if(!wtSeedButtons(&p,ix))return;
 /* The six gate positions use the launcher's existing TH8A auto-detection.
    With the shifter unplugged these positions remain dormant. */
 for(int i=0;i<6;i++)p.gate[i]=i+1;
 if(!wtValid(&p,v->n))return;
 v->p=p;v->stage=5;
 v->notice=L"T300RS preset. Check pedals. FFB off. Enter saves.";
}
static void wtProfiles(WTDraft drafts[WT_SLOTS],WTDraft *d,const char *g,int n,int ix){
 wtDrafts(drafts,d,g,n);
 int model=wtModel(ix);if(!model)model=WT_GENERIC;
 int pedal=model==WT_R12?wtAutoCRP():-1;
 int block=wtForceCheck(ix);
 for(int a=0;a<WT_SLOTS;a++){
  WTDraft *v=&drafts[a];v->model=model;
  v->noForce=block;
  if(!v->stage){
   wtDefaults(&v->p,model);
   if(!(v->saved&(1<<a)))wtSeedButtons(&v->p,ix);
   if(pedal>=0&&!(v->saved&(1<<a)))wtDeviceGuid(pedal,v->p.pedals);
  }
  if(v->noForce||(model==WT_KD3&&(v->p.steer!=0||v->p.right<=v->p.left))||(wtLimitedX(model)&&(v->p.gain!=5||v->p.steer!=0||v->p.right<=v->p.left)))v->p.gain=0;
 }
 wtT300Preview(&drafts[0],g,ix);
 *d=drafts[d->slot];
}
static const wchar_t *wtBlocked(const WTDraft *d){
 if(d->noForce==WT_DUPLICATE)return L"Duplicate ID. Disconnect the duplicate and rescan.";
 if(d->model==WT_EVO_MAX)return L"EVO Max needs steering on X. Calibrate left, then right.";
 if(d->model==WT_LINK)return L"Link input only. Check haptic support and steering X.";
 if(d->model==WT_RS50)return L"RS50: use native PC mode and rescan.";
 return L"USB ID not verified. Check PC mode and Wheel-check.txt.";
}
static void wtCycleOutput(WTDraft *d){
 if(d->noForce){
  d->p.gain=0;
  d->notice=wtBlocked(d);
  return;
 }
 if(d->model==WT_KD3&&(d->p.steer!=0||d->p.left>=d->p.right)){
  d->p.gain=0;d->notice=L"KD3 needs X steering. Calibrate left, then right.";return;
 }
 if(wtLimitedX(d->model)){
  if(d->p.steer!=0||d->p.left>=d->p.right){d->p.gain=0;d->notice=wtBlocked(d);return;}
  d->p.gain=d->p.gain?0:5;
  d->notice=!d->p.gain?NULL:d->model==WT_EVO_MAX?L"Experimental X only. Limit 5%.":L"Keep Tuner in Safe mode. Limit 5%.";
  return;
 }
 d->p.gain=d->p.gain?0:5;
 d->notice=NULL;
}
static void wtSwitch(WTDraft drafts[WT_SLOTS],WTDraft *d,int i){
 if((unsigned)i>=WT_SLOTS||i==d->slot||d->button>=0||d->leverStep||d->gateStep)return;
 drafts[d->slot]=*d;
 WTDraft *next=&drafts[i];
 if(!next->stage&&!(next->saved&(1<<i))&&d->stage==5){
   next->p=d->p;next->p.gain=0;next->stage=5;
   next->notice=L"Copied settings. Forces off. Enter saves.";
 }
 memcpy(next->raw,d->raw,sizeof next->raw);
 next->leverConnected=d->leverConnected;
 *d=*next;
}
/* Device selection is explicit. Never assign an arbitrary HID as a wheel
   on launch. Devices without a known ID may be picked manually with Tab. */
static int wtNext(int old,int role,const char *wheel,const char *other){
 for(int i=old+1;i<SDL_NumJoysticks();i++){
   if(wtMatch(i,wheel)||wtMatch(i,other)||(!role&&wtShifter(i))||(role!=1&&wtCRP(i)))continue;
   SDL_Joystick *js=SDL_JoystickOpen(i);if(!js)continue;
   int ok=role==2?SDL_JoystickNumButtons(js)>=2:SDL_JoystickNumAxes(js)>0;
   SDL_JoystickClose(js);if(ok)return i;
 }
 return -1;
}
static int wtFindGuid(const char *id){
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtMatch(i,id))return i;
 return -1;
}
/* The opened device itself. Two entries of one wheel share a GUID. */
static int wtOpened(SDL_Joystick *js){
 if(js)for(int i=0;i<SDL_NumJoysticks();i++)
  if(SDL_JoystickGetDeviceInstanceID(i)==SDL_JoystickInstanceID(js))return i;
 return -1;
}
/* Before calibration, follow the entry whose steering responds. Reads input
   only. Returns the device to switch to, or -1. */
typedef struct {SDL_Joystick *js;int ix,ready,mine,other;Uint32 at;} WTTwin;
static void wtTwinClose(WTTwin *t){
 if(t->js)SDL_JoystickClose(t->js);
 *t=(WTTwin){0};
}
static int wtTwinMoved(int mine,int mine0,int other,int other0){
 return abs(other-other0)>3000&&abs(mine-mine0)<300;
}
static int wtTwinCheck(WTTwin *t,SDL_Joystick *js){
 Uint32 now=SDL_GetTicks();
 if(!t->js){
  if(t->at&&!SDL_TICKS_PASSED(now,t->at))return -1;
  t->at=now+1000;
  int ix=wtOpened(js);
  for(int j=0;j<SDL_NumJoysticks();j++)if(wtSibling(ix,j)){t->js=SDL_JoystickOpen(j);t->ix=j;break;}
  t->ready=0;t->at=now+(t->js?500:1000);return -1;
 }
 if(!SDL_JoystickGetAttached(t->js)||SDL_JoystickNumAxes(t->js)<1||SDL_JoystickNumAxes(js)<1)return -1;
 int mine=SDL_JoystickGetAxis(js,0),other=SDL_JoystickGetAxis(t->js,0);
 if(!t->ready){
  if(SDL_TICKS_PASSED(now,t->at)){t->ready=1;t->mine=mine;t->other=other;}
  return -1;
 }
 return wtTwinMoved(mine,t->mine,other,t->other)?wtOpened(t->js):-1;
}
static void wtName(SDL_Joystick *j,wchar_t *name){
 const char *s=j?SDL_JoystickName(j):NULL;
 if(!s||!MultiByteToWideChar(CP_UTF8,0,s,-1,name,85))wcscpy(name,j?L"USB input":L"Offline");
}
static void wtChooseDevice(char *id,int role,const char *wheel,const char *other){
 int next=wtNext(wtFindGuid(id),role,wheel,other);
 if(next<0)memset(id,0,33);else wtDeviceGuid(next,id);
}
static int wtPedalsOK(const WTDraft *d){
 return !*d->p.pedals||(d->pn>d->p.gas&&d->pn>d->p.brake);
}
static void wtAdjust(WTDraft *d,int dir){
 WTProfile *p=&d->p;
 int *v[]={&p->range,&p->steerDead,&p->pedalDead};
 int step[]={5,1,1},lo[]={25,0,0},hi[]={100,15,15};
 int k=d->line;
 if(d->model==300&&k==3){
  p->t300Arc=wtT300Arcs[(wtT300ArcIndex(p->t300Arc)+6+dir)%6];
  return;
 }
 if((unsigned)k>=3||(!k&&p->t300Arc))return;
 int x=*v[k]+dir*step[k];*v[k]=x<lo[k]?lo[k]:x>hi[k]?hi[k]:x;
}
static void wtTuneDraw(HDC dc,WTDraft *d){
 WTProfile *p=&d->p;
 const wchar_t *names[]={L"Steering range",L"Steering dead zone",L"Pedal dead zone",L"T300 arcade 270°"};
 int v[]={p->range,p->steerDead,p->pedalDead};
 wchar_t text[88];swprintf(text,88,L"%hs",wtPreset(d->model)->name);
 fit(dc,84,237,24,485,ICE,text);
 for(int i=0;i<(d->model==300?4:3);i++){
   int y=285+i*41,on=i==d->line;
   pause_fill(dc,81,y,508,36,on?GOLD:SLATE);
   label(dc,96,y+4,20,1,on?NAVY:WHITE,names[i]);
   if(i==3){
    if(p->t300Arc)swprintf(text,88,L"< Base %d° >",p->t300Arc);
    else wcscpy(text,L"<   Off   >");
   }else if(!i&&p->t300Arc)wcscpy(text,L"270° total");
   else swprintf(text,88,L"<   %d%%   >",v[i]);
   label(dc,428,y+5,18,0,on?NAVY:ICE,text);
 }
 if(d->model==300){
  fit(dc,86,467,18,478,GOLD,L"Match Base to the angle in Thrustmaster Control Panel.");
  fit(dc,86,499,18,478,WHITE,L"Calibrate full travel first. Software stop only.");
 }
 fit(dc,86,553,18,478,ICE,d->line==3||(!d->line&&p->t300Arc)?L"Off restores your usual steering range.":d->line==0?L"50% reaches full lock in half the calibrated travel.":
   L"Use the live meters to check your changes.");
}
/* The exchange file is one plain-text slot. It carries no path, device GUID,
   force enable bit or serial. Keep locally paired devices on import. */
static int wtShare(WTDraft *d,int writing,SDL_Joystick *js){
 wchar_t path[MAX_PATH],tmp[MAX_PATH];
 int n=swprintf(path,MAX_PATH,L"%ls\\Wheel-share.txt",localRoot.path);
 if(n<0||n>=MAX_PATH-24)return 0;
 WTProfile t=d->p;
 if(writing){
   swprintf(tmp,MAX_PATH,L"%ls.%lu.tmp",path,GetCurrentProcessId());
   FILE *f=_wfopen(tmp,L"w");if(!f)return 0;
   fprintf(f,"SDX-Share-%d %d %d\n",wtHasPOV(&t)?3:2,d->model,!!*t.pedals);
   t.gain=0;t.pedals[0]=t.shifter[0]=0;
   if(*d->p.pedals)strcpy(t.pedals,"00000000000000000000000000000000");
   wtWriteSlot(f,&t);int ok=!ferror(f);if(fclose(f))ok=0;
   if(ok&&MoveFileExW(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 1;
   DeleteFileW(tmp);return 0;
 }
 FILE *f=_wfopen(path,L"rb");if(!f)return 0;
 char buf[1025];size_t len=fread(buf,1,sizeof buf,f);int ok=len>12&&len<sizeof buf&&!ferror(f)&&!memchr(buf,0,len);
 /* Keep values within signed int before using the legacy numeric reader.
    The only long token in a share file is the USB pedal placeholder. */
 for(size_t i=0;ok&&i<len;){
   if(buf[i]<'0'||buf[i]>'9'){i++;continue;}
   size_t start=i;int zero=1;
   while(i<len&&buf[i]>='0'&&buf[i]<='9'){if(buf[i]!='0')zero=0;i++;}
   if(i-start>8&&!(zero&&i-start==32))ok=0;
 }
 int model=0,usb=0,version=0;
 rewind(f);t=(WTProfile){0};
 ok=ok&&fscanf(f,"SDX-Share-%d %d %d",&version,&model,&usb)==3&&(version>=1&&version<=3)&&model==d->model&&usb==!!*d->p.pedals&&
    wtReadSlot(f,&t,version+3)&&!t.gain&&!*t.shifter&&!!*t.pedals==usb;
 int c;while(ok&&(c=fgetc(f))!=EOF)if(!strchr(" \r\n\t",c))ok=0;
 fclose(f);
 if(!ok||(usb&&strcmp(t.pedals,"00000000000000000000000000000000"))||!wtValid(&t,d->n)||(usb&&(t.gas>=d->pn||t.brake>=d->pn)))return 0;
 for(int k=0;k<WT_KEYS;k++)if(!wtKeyPresent(js,t.keys[k]))return 0;
 strcpy(t.pedals,d->p.pedals);strcpy(t.shifter,d->p.shifter);
 strcpy(t.box,d->p.box);memcpy(t.boxKey,d->p.boxKey,sizeof t.boxKey);
 d->p=t;d->stage=5;return 1;
}
static int wtLargest(WTDraft *d,int avoid){
 int largest=3999,index=-1;
 for(int i=0;i<d->n;i++)if(i!=avoid){
   int change=abs(d->raw[i]-d->origin[i]);
   if(change>largest){largest=change;index=i;}
 }
 return index;
}
static void wtCapture(WTDraft *d){
 WTProfile *p=&d->p;
 int ext=*p->pedals&&d->stage>=3;
 const int *raw=ext?d->pr:d->raw,*origin=ext?d->po:d->origin;
 int i=wtLargest(d,d->stage>=3?p->steer:-1);
 if(*p->pedals&&(!d->pn||(d->crp&&d->pn<2))){d->notice=L"Check USB pedals. Press J to change source.";return;}
 if(ext){
   i=-1;int max=3999;
   for(int a=0;a<d->pn;a++)if(abs(raw[a]-origin[a])>max){i=a;max=abs(raw[a]-origin[a]);}
 }
 d->notice=NULL;
 switch(d->stage){
 case 0:
  memcpy(d->po,d->pr,sizeof d->pr);memcpy(d->origin,d->raw,sizeof d->raw);break;
 case 1:
  if(i<0){d->notice=L"Turn farther left, hold and press Enter.";return;}
  p->steer=i;p->mid=d->origin[i];p->left=d->raw[i];break;
 case 2:
  p->right=d->raw[p->steer];
  if(abs(p->right-p->mid)<3000||((p->right<p->mid)==(p->left<p->mid))){
   d->notice=L"Turn right past the centre point and hold.";return;
  }break;
 case 3:
  if(i<0){d->notice=L"Hold the accelerator down. Press R to start over.";return;}
  p->gas=i;p->idle=origin[i];p->full=raw[i];break;
 case 4:
  if(d->crp&&(i==p->gas||wtPedal(p,0,raw[p->gas])>1600)){
   d->notice=L"Release throttle, then press only the brake.";return;
  }
  if(i<0){d->notice=L"Release the gas and press the brake fully.";return;}
  p->brake=i;p->free=origin[i];p->down=raw[i];
  if(!wtValid(p,d->n)){d->notice=L"Check both pedals. Press R to recalibrate.";return;}
  break;
 default:return;
 }
 d->stage++;
}
static const wchar_t *wtActions[]={L"Start / pause",L"Enter / A  (View in race)",L"Back  /  B",L"Extra pause",L"Shift up",L"Shift down",L"Insert coin",L"Previous track in race",L"Next track in race"};
static void wtNextBox(WTDraft *d,const char *guid){
 int i=wtFindGuid(d->p.box)+1;
 for(;i<SDL_NumJoysticks();i++){
   if(wtMatch(i,guid)||wtMatch(i,d->p.pedals)||wtMatch(i,d->p.shifter)||wtShifter(i)||wtCRP(i))continue;
   char id[33];wtDeviceGuid(i,id);
   SDL_Joystick *js=wtOpenGuid(id);if(!js)continue;
   int ok=SDL_JoystickNumButtons(js)>0||SDL_JoystickNumHats(js)>0;
   SDL_JoystickClose(js);if(ok)break;
 }
 if(i<SDL_NumJoysticks())wtDeviceGuid(i,d->p.box);else *d->p.box=0;
 memset(d->p.boxKey,0,sizeof d->p.boxKey);
 d->notice=*d->p.box?L"V binds the box. X changes device and clears box keys.":L"Button box off. Enter saves.";
}
static int wtDraftKey(WTDraft *d,int i){
 return d->bindingBox?d->p.boxKey[i]-1:d->p.keys[i];
}
static void wtSetDraftKey(WTDraft *d,int i,int key){
 if(d->bindingBox)d->p.boxKey[i]=key+1;else d->p.keys[i]=key;
}
static void wtBind(WTDraft *d,int key){
 if(d->button<0||d->button>=WT_KEYS||key< -1||key>=WT_INPUTS)return;
 if(key>=0)for(int j=0;j<WT_KEYS;j++)if(j!=d->button&&wtDraftKey(d,j)==key){
   if(d->conflict!=j+1){d->conflict=j+1;return;}
   wtSetDraftKey(d,j,-1);
 }
 d->conflict=0;
 wtSetDraftKey(d,d->button,key);
 if(++d->button==WT_KEYS)d->button=-1;
 d->notice=NULL;
}
/* Keep the last edge visible even for momentary encoder pulses. Require
   a return to neutral between POV bindings to avoid consuming two rows. */
static void wtInputEvent(WTDraft *d,SDL_Joystick *js,const SDL_Event *e,unsigned *held){
 int key=-1;
 if(e->type==SDL_JOYBUTTONDOWN&&e->jbutton.which==SDL_JoystickInstanceID(js)){
   if(e->jbutton.button>=WT_BUTTONS)return;
   key=e->jbutton.button;
 }else if(e->type==SDL_JOYHATMOTION&&e->jhat.which==SDL_JoystickInstanceID(js)){
   int h=e->jhat.hat,v=e->jhat.value;
   if(h>=WT_HATS)return;
   if(!v){*held&=~(1u<<h);return;}
   if(*held&(1u<<h))return;
   for(int i=0;i<4;i++)if(v==(1<<i))key=WT_BUTTONS+4*h+i;
   if(key<0)return;
   *held|=1u<<h;
 }
 if(key<0||!wtKeyPresent(js,key))return;
 d->lastInput=key+1;
 if(d->button>=0)wtBind(d,key);
}
static void wtKeyLabel(wchar_t *text,int key){
 static const wchar_t *dir[]={L"Up",L"Right",L"Down",L"Left"};
 if(key<0)wcscpy(text,L"Unassigned");
 else if(key<WT_BUTTONS)swprintf(text,32,L"Button %d",key+1);
 else swprintf(text,32,L"POV %d %ls",1+(key-WT_BUTTONS)/4,dir[(key-WT_BUTTONS)%4]);
}
static void wtMeter(HDC dc,int y,const wchar_t *name,int val,int steer){
 wchar_t text[24];
 label(dc,680,y,21,0,WHITE,name);
 swprintf(text,24,L"%d%%",(int)lrintf(val*100.f/32767));
 label(dc,1058,y,21,1,GOLD,text);
 int x=680,w=446,span=val*(steer?w/2:w)/32767;
 pause_fill(dc,x,y+34,w,14,SLATE);
 if(steer)x+=w/2;
 if(span)pause_fill(dc,x+(span<0?span:0),y+34,abs(span),14,steer?ICE:GOLD);
 if(steer)pause_fill(dc,x-1,y+30,2,22,WHITE);
}
static void wtDraw(HDC dc,WTDraft *d,const wchar_t *deviceName){
 const wchar_t *steps[]={L"Centre the wheel",L"Turn left",L"Turn right",L"Press the accelerator",L"Press the brake",L"Check your inputs"};
 const wchar_t *hint[]={L"Cycle each pedal once, then release both.",L"Hold the left limit you want to use.",L"Hold the right limit you want to use.",L"Straighten up and hold full throttle.",L"Release the gas and hold full brake.",L"Try the wheel and both pedals."};

 wchar_t s[128];sunset_drive(dc);
 label(dc,78,40,19,0,ICE,L"S D X     /     W H E E L     T E S T     2 0");
 label(dc,80,74,55,1,PINK,L"Wheel setup");label(dc,76,69,55,1,WHITE,L"Wheel setup");
 if(!deviceName){
   label(dc,78,189,34,1,GOLD,L"No preset detected");
   label(dc,78,258,23,0,WHITE,L"Tab    Select a USB wheel manually");
   label(dc,78,303,22,0,WHITE,L"Check USB, power and the wheel driver,");
   label(dc,78,337,22,0,WHITE,L"then press Enter to scan again.");
   label(dc,78,394,19,0,ICE,L"Scan report    /    Local\\Wheel-check.txt");
   label(dc,78,677,21,0,ICE,L"Enter   Rescan                  Esc   Back");return;
 }
 fit(dc,78,147,24,513,ICE,deviceName);
 pause_fill(dc,631,29,548,166,NAVY);
 label(dc,646,40,18,0,ICE,L"WHEEL PROFILES     /     PRESS  1   2   3");
 for(int i=0;i<WT_SLOTS;i++){
   int x=647+i*177,active=i==d->slot;
   pause_fill(dc,x,85,162,63,active?GOLD:SLATE);
   swprintf(s,128,L"%d    %ls",i+1,(d->saved&(1<<i))?L"Saved":L"New");
   label(dc,x+17,99,23,1,active?NAVY:WHITE,s);
 }
 label(dc,648,156,17,0,WHITE,L"Tab   Change wheel       1 / 2 / 3   Switch profile");
 panel(dc,58,216,558,395,ICE);
 panel(dc,650,216,515,395,GOLD);
 const WTProfile *p=&d->p;int stage=d->stage;
 if(d->tune)wtTuneDraw(dc,d);
 else if(d->gateStep){
   label(dc,86,250,19,0,ICE,L"USB SHIFTER    /    H PATTERN");
   swprintf(s,128,L"Gear %d of 6",d->gateStep);
   label(dc,86,285,38,1,GOLD,s);
   fit(dc,86,367,21,485,WHITE,L"Engage the gear, then return to neutral.");
   fit(dc,86,405,20,485,WHITE,L"Use MT in game. Neutral enables paddles.");
   fit(dc,86,463,20,485,ICE,L"Esc cancels. Delete clears the shifter.");
 }else if(d->leverStep){
   label(dc,86,250,19,0,ICE,L"USB SHIFTER    /    SEQUENTIAL");
   label(dc,86,285,38,1,GOLD,d->leverStep==1?L"Shift up":L"Shift down");
   label(dc,86,367,21,0,WHITE,L"Move the lever, then return to neutral.");
   label(dc,86,405,20,0,WHITE,L"Use a different position for each shift.");
   label(dc,86,463,20,0,ICE,L"Esc cancels. Delete clears both shifts.");
 }else if(d->button>=0){
   swprintf(s,128,d->bindingBox?L"BUTTON BOX    /    %02d   OF   %02d":L"BUTTON    /    %02d   OF   %02d",d->button+1,WT_KEYS);
   label(dc,86,250,19,0,ICE,s);
   fit(dc,86,285,40,485,GOLD,wtActions[d->button]);
   if(d->conflict){
     swprintf(s,128,L"Already used for %ls",wtActions[d->conflict-1]);
     fit(dc,86,357,23,488,GOLD,s);
     fit(dc,86,384,18,488,WHITE,L"Press again to move it, or use another button.");
   }else label(dc,86,371,22,0,WHITE,L"Press a button or a POV direction.");
   wchar_t assigned[32];wtKeyLabel(assigned,wtDraftKey(d,d->button));
   swprintf(s,128,L"Up / Down   Choose action     /     %ls",assigned);
   fit(dc,86,475,19,489,ICE,s);
   fit(dc,86,432,19,489,WHITE,L"Enter clears this action. Esc ends binding.");
 }else{
   swprintf(s,128,L"%hs    /    %02d OF 06",wtPreset(d->model)->name,stage+1);
   fit(dc,86,249,19,490,ICE,s);
   fit(dc,86,284,39,480,GOLD,steps[stage]);
   fit(dc,86,344,19,490,WHITE,stage==5?L"Keyboard shortcuts":
     stage==4&&(d->crp||d->model==WT_R12)?L"Release gas. Hold your usual full braking pressure.":hint[stage]);
   if(stage==5){
    fit(dc,86,377,21,490,GOLD,L"B   Bind buttons and paddles     M   Preset");
    if(p->gain)swprintf(s,128,L"P   Player %d      F   Game FFB on      T   Tune",p->seat+1);
    else if(d->noForce)swprintf(s,128,L"P   Player %d      FFB unavailable      T   Tune",p->seat+1);
    else swprintf(s,128,L"P   Player %d      F   Game FFB off     T   Tune",p->seat+1);
    label(dc,86,412,19,0,ICE,s);
    swprintf(s,128,p->gate[0]?L"H   H-pattern set    /    %ls":p->lever[0]?L"S   Sequential set    /    %ls":L"S   Sequential    H   H-pattern    /    %ls",d->leverConnected?d->leverName:*p->shifter?L"Offline":L"Press K to select USB");
    fit(dc,86,448,18,492,ICE,s);
    swprintf(s,128,L"X   Button box     V   Bind    /    %ls",*p->box?d->boxName:L"Off");
    fit(dc,86,483,18,492,WHITE,s);
    fit(dc,86,518,17,492,WHITE,d->noForce?wtBlocked(d):
       d->model==WT_EVO_MAX?L"EVO Max: DirectInput X. F toggles 5%.":
       d->model==WT_LINK?L"Link: Safe mode only. F toggles 5%.":
       p->gain?L"Pause > Force feedback to adjust. F8 stops FFB.":L"Press F for 5% game FFB. Enter saves.");
   }else{
    label(dc,86,392,20,0,WHITE,L"Hold the position and press Enter.");
    label(dc,86,430,19,0,ICE,L"J    Pedal source        I    Import setup");
    fit(dc,86,466,18,495,GOLD,d->pedalName);
    label(dc,86,504,17,0,WHITE,L"Changing pedals restarts calibration.");
   }
 }
 if(d->notice&&!d->tune&&d->button<0)fit(dc,86,554,20,489,GOLD,d->notice);
 label(dc,680,249,19,0,ICE,stage==5?L"LIVE INPUTS":L"RAW AXES");
 if(stage==5){
   const int *ped=*p->pedals?d->pr:d->raw;
   wtMeter(dc,298,L"Steering",wtSteer(p,d->raw[p->steer]),1);
   wtMeter(dc,383,L"Accelerator",wtPedalsOK(d)?wtPedal(p,0,ped[p->gas]):0,0);
   wtMeter(dc,468,L"Brake",wtPedalsOK(d)?wtPedal(p,1,ped[p->brake]):0,0);
   int n=0;for(int i=0;i<WT_KEYS;i++)if(p->keys[i]>=0)n++;
   wchar_t last[32]=L"Press a control";
   if(d->lastInput)wtKeyLabel(last,d->lastInput-1);
   swprintf(s,128,L"%d buttons   %d POV   /   %d mapped   /   %ls",d->buttons,d->hats,n,last);
   fit(dc,680,536,17,448,ICE,s);
   fit(dc,680,566,17,448,wtPedalsOK(d)?WHITE:GOLD,d->pedalName);
 }else{
   int ext=*p->pedals&&stage>=3;
   for(int i=0;i<(ext?d->pn:d->n)&&i<8;i++){
    swprintf(s,128,L"%02d",i);int y=297+36*i;label(dc,680,y,18,0,WHITE,s);
    pause_fill(dc,722,y+6,314,9,SLATE);
    int reading=ext?d->pr[i]:d->raw[i];int v=(reading+32768)*313/65535;
    pause_fill(dc,722+v,y+2,4,17,GOLD);
    swprintf(s,128,L"%d",reading);label(dc,1051,y,17,0,ICE,s);
   }
 }
 label(dc,74,676,18,0,WHITE,d->tune?L"Up / Down   Choose       Left / Right   Adjust       Enter / Esc   Return to preview":(d->gateStep||d->leverStep)?L"Shift   Assign       Delete   Clear       Esc   Cancel":d->button>=0?L"Button or POV   Assign       Enter   Clear       Esc   Done":
     stage==5?L"Enter   Save     J   Pedals     K   Shifter     I / E   Import / Export     R   Recalibrate     Esc   Cancel":
     L"Enter   Capture position        R   Start over        Esc   Cancel");
}
/* Return 1 on save, 0 on cancel, -1 if the window closes. */
static void wtBindGate(WTDraft *d,int button){
 int at=d->gateStep-1;
 if((unsigned)at>=6||(unsigned)button>=128)return;
 for(int k=0;k<at;k++)if(d->assigned[k]==button+1){
  d->notice=L"Already mapped. Select another gear.";return;
 }
 d->notice=NULL;d->assigned[at]=button+1;
 if(++d->gateStep==7){
  memcpy(d->p.gate,d->assigned,sizeof d->assigned);
  d->p.lever[0]=d->p.lever[1]=0;
  d->gateStep=0;d->notice=L"H-pattern mapped. Enter saves.";
 }
}
static void wtBindLever(WTDraft *d,int button){
 if(button<0||button>=128)return;
 if(d->leverStep==1){
   d->leverFirst=button+1;d->leverStep=2;d->notice=NULL;
 }else if(d->leverStep==2){
   if(d->leverFirst==button+1){d->notice=L"Use another position for downshift.";return;}
   memset(d->p.gate,0,sizeof d->p.gate);
   d->p.lever[0]=d->leverFirst;d->p.lever[1]=button+1;
   d->leverStep=0;d->notice=L"Shifter mapped. Press Enter to save.";
 }
}
static int wtSetup(HDC dc,SDL_Renderer *renderer,SDL_Texture *tex,void *pixels){
 WTDraft drafts[WT_SLOTS]={0},d;wtStart(&d,0);
 SDL_Joystick *box=NULL;char lastBox[33]={0};unsigned boxHeld=0;
 SDL_Joystick *js=NULL,*lever=NULL,*ped=NULL;char guid[33]={0},lastPed[33]={0},lastLever[33]={0};
 int requested=-1;wchar_t name[128]={0};WTTwin twin={0};
 unsigned held=0;
 int scanAgain=1,done=0,rc=0;
 while(!done){
   if(scanAgain){
     int i=requested>=0?requested:wtPrefer(wtFind());requested=-1;scanAgain=0;wtTwinClose(&twin);
     if(i>=0&&(js=SDL_JoystickOpen(i))!=NULL){
       wtDeviceGuid(i,guid);wtStart(&d,SDL_JoystickNumAxes(js));
       const char *nm=SDL_JoystickName(js);
       if(!nm||!MultiByteToWideChar(CP_UTF8,0,nm,-1,name,128))swprintf(name,128,L"%hs",wtPreset(wtModel(i))->name);
       if(wtModel(i)==WT_LINK&&!SDL_WasInit(SDL_INIT_HAPTIC))SDL_InitSubSystem(SDL_INIT_HAPTIC);
       wtProfiles(drafts,&d,guid,d.n,i);
     }
     held=0;wtReport(i,js);
   }
   SDL_PumpEvents();
   if(js&&!SDL_JoystickGetAttached(js)){SDL_JoystickClose(js);js=NULL;wtStart(&d,0);}
   if(js&&!d.stage){
     int live=wtTwinCheck(&twin,js);
     if(live>=0){
       wtTwinClose(&twin);SDL_JoystickClose(js);js=NULL;wtStart(&d,0);requested=live;scanAgain=1;continue;
     }
   }else wtTwinClose(&twin);
   if(box&&(strcmp(lastBox,d.p.box)||!SDL_JoystickGetAttached(box))){
     SDL_JoystickClose(box);box=NULL;boxHeld=0;
     if(d.bindingBox)d.button=-1;
   }
   if(js&&!box&&*d.p.box){box=wtOpenGuid(d.p.box);strcpy(lastBox,d.p.box);}
   d.boxConnected=box!=NULL;wtName(box,d.boxName);
   if(lever&&(strcmp(lastLever,d.p.shifter)||!SDL_JoystickGetAttached(lever))){
     SDL_JoystickClose(lever);lever=NULL;d.leverStep=d.gateStep=0;
   }
   if(ped&&(strcmp(lastPed,d.p.pedals)||!SDL_JoystickGetAttached(ped))){
     SDL_JoystickClose(ped);ped=NULL;
   }
   if(js){
     if(!lever){
       lever=*d.p.shifter?wtOpenGuid(d.p.shifter):wtOpenLever();
       strcpy(lastLever,d.p.shifter);
       if(lever&&ped==lever){SDL_JoystickClose(lever);lever=NULL;}
     }
     if(!ped&&*d.p.pedals){ped=wtOpenGuid(d.p.pedals);strcpy(lastPed,d.p.pedals);}
     d.leverConnected=lever!=NULL;wtName(lever,d.leverName);
     d.crp=ped?wtCRPKind(SDL_JoystickGetVendor(ped),SDL_JoystickGetProduct(ped),SDL_JoystickName(ped)):0;
     if(d.crp)wcscpy(d.pedalName,d.crp==2?L"MOZA CRP2  /  USB":L"MOZA CRP family  /  USB");
     else if(*d.p.pedals)wtName(ped,d.pedalName);
     else wcscpy(d.pedalName,d.model==WT_R12?L"Pedals via R12  /  J for USB":L"Pedals connected to wheel base");
     d.pn=ped?SDL_JoystickNumAxes(ped):0;if(d.pn>WT_AXES)d.pn=WT_AXES;
     d.buttons=SDL_JoystickNumButtons(js);d.hats=SDL_JoystickNumHats(js);
     for(int j=0;j<d.n;j++)d.raw[j]=SDL_JoystickGetAxis(js,j);
     for(int j=0;j<d.pn;j++)d.pr[j]=SDL_JoystickGetAxis(ped,j);
   }
   SDL_Event e;
   while(!done&&SDL_PollEvent(&e)){
     if(e.type==SDL_QUIT){rc=-1;done=1;break;}
     if(e.type==SDL_JOYBUTTONDOWN&&js&&lever&&(d.leverStep||d.gateStep)&&
        e.jbutton.which==SDL_JoystickInstanceID(lever)){
       if(d.gateStep)wtBindGate(&d,e.jbutton.button);else wtBindLever(&d,e.jbutton.button);continue;
     }
     if(js&&(e.type==SDL_JOYBUTTONDOWN||e.type==SDL_JOYHATMOTION)){
       if(d.button>=0&&d.bindingBox){if(box)wtInputEvent(&d,box,&e,&boxHeld);}
       else wtInputEvent(&d,js,&e,&held);
       continue;
     }
     if(e.type!=SDL_KEYDOWN||e.key.repeat)continue;
     SDL_Keycode key=e.key.keysym.sym;
     if(d.tune){
       if(key==SDLK_ESCAPE||key==SDLK_RETURN||key==SDLK_KP_ENTER||key==SDLK_t)d.tune=0;
       int rows=d.model==300?4:3;
       if(key==SDLK_UP)d.line=(d.line+rows-1)%rows;
       if(key==SDLK_DOWN)d.line=(d.line+1)%rows;
       if(key==SDLK_LEFT||key==SDLK_RIGHT)wtAdjust(&d,key==SDLK_RIGHT?1:-1);
       continue;
     }
     if(key==SDLK_TAB&&d.button<0&&!d.leverStep&&!d.gateStep){
       int i=wtNext(wtOpened(js),0,"","");
       if(i<0)i=wtNext(-1,0,"","");
       if(i>=0&&(!js||i!=wtOpened(js))){
         if(js)SDL_JoystickClose(js);
         js=NULL;wtStart(&d,0);requested=i;scanAgain=1;break;
       }
       continue;
     }
     if(key==SDLK_ESCAPE){
       if(d.leverStep||d.gateStep){d.leverStep=d.gateStep=0;d.notice=NULL;}
       else if(d.button>=0)d.button=-1;else done=1;
       continue;
     }
     int accept=key==SDLK_RETURN||key==SDLK_KP_ENTER;
     if(!js){if(accept)scanAgain=1;continue;}
     if(key==SDLK_DELETE&&d.stage==5&&d.button<0){
       d.leverStep=d.gateStep=0;d.p.shifter[0]=0;memset(d.p.gate,0,sizeof d.p.gate);d.p.lever[0]=d.p.lever[1]=0;d.notice=L"Shifter cleared. Press Enter to save.";continue;
     }
     if(d.leverStep||d.gateStep)continue;
     if(d.button>=0){
       if(accept)wtBind(&d,-1);
       else if(key==SDLK_UP||key==SDLK_DOWN){
         d.button=(d.button+WT_KEYS+(key==SDLK_UP?-1:1))%WT_KEYS;d.conflict=0;
       }
       continue;
     }
     if(key>=SDLK_1&&key<=SDLK_3){wtSwitch(drafts,&d,key-SDLK_1);break;}
     if(key>=SDLK_KP_1&&key<=SDLK_KP_3){wtSwitch(drafts,&d,key-SDLK_KP_1);break;}
     if(key==SDLK_r||key==SDLK_j){
       if(key==SDLK_j)wtChooseDevice(d.p.pedals,1,guid,d.p.shifter);
       int slot=d.slot,saved=d.saved,model=d.model,noForce=d.noForce;
       WTProfile prev=d.p;wtStart(&d,d.n);
       d.slot=slot;d.saved=saved;d.model=model;d.noForce=noForce;wtDefaults(&d.p,model);
       if(key==SDLK_j){d.p=prev;d.p.gain=0;}
       else wtSeedButtons(&d.p,wtOpened(js));
       strcpy(d.p.pedals,prev.pedals);
       break;
     }
     if(key==SDLK_i){
       d.notice=wtShare(&d,0,js)?L"Imported. Check inputs. FFB off. Enter saves.":L"Check Wheel-share.txt, model and pedal source.";break;
     }
     if(d.stage<5){if(accept)wtCapture(&d);continue;}
     if(key==SDLK_e){
       d.notice=wtShare(&d,1,js)?L"Exported to Local\\Wheel-share.txt":L"Export failed. Check the Local folder.";continue;
     }
     if(key==SDLK_t){d.tune=1;d.line=0;d.notice=NULL;continue;}
     if(key==SDLK_k){
       wtChooseDevice(d.p.shifter,2,guid,d.p.pedals);
       memset(d.p.gate,0,sizeof d.p.gate);d.p.lever[0]=d.p.lever[1]=0;
       d.notice=L"S sequential / H pattern / K next device";break;
     }
     if(key==SDLK_s||key==SDLK_h){
       wtReport(wtOpened(js),js);
       d.leverStep=lever&&key==SDLK_s;d.gateStep=lever&&key==SDLK_h;
       d.notice=lever?NULL:L"Use K to choose a USB shifter.";
       continue;
     }
     if(key==SDLK_m){
       d.notice=wtSeedButtons(&d.p,wtOpened(js))?L"Button preset loaded. Enter saves. B remaps.":L"No button preset for this wheel. Use B to bind.";
       continue;
     }
     if(key==SDLK_x){wtNextBox(&d,guid);break;}
     if(key==SDLK_v&&!box){d.notice=L"X selects a connected USB button box.";continue;}
     if(key==SDLK_b||key==SDLK_v){d.bindingBox=key==SDLK_v;d.button=0;d.conflict=0;d.notice=NULL;}
     if(key==SDLK_p)d.p.seat^=1;
     if(key==SDLK_f)wtCycleOutput(&d);
     if(accept){
       if(!SDL_JoystickGetAttached(js)||!wtPedalsOK(&d)){d.notice=L"Connect pedals or use J to recalibrate.";continue;}
       if(*d.p.box&&(!strcmp(d.p.box,d.p.pedals)||!strcmp(d.p.box,d.p.shifter))){
         d.notice=L"Choose a separate device for the box with X.";continue;
       }
       if(!wtValid(&d.p,d.n)||!wtSaveAt(guid,&d.p,d.slot)||!wtSaveEntry(guid,wtOpened(js))||!wtInstall(guid,&d.p)){
         d.notice=L"Could not save. Check the Local folder.";continue;
       }
       done=rc=1;
     }
   }
   if(!done&&!scanAgain){
    wtDraw(dc,&d,js?name:NULL);GdiFlush();SDL_UpdateTexture(tex,NULL,pixels,3840*4);
    SDL_RenderClear(renderer);SDL_RenderCopy(renderer,tex,NULL,NULL);SDL_RenderPresent(renderer);
    SDL_Delay(33);
   }
 }
 wtTwinClose(&twin);
 if(box)SDL_JoystickClose(box);
 if(ped)SDL_JoystickClose(ped);
 if(lever)SDL_JoystickClose(lever);
 if(js)SDL_JoystickClose(js);
 return rc;
}
