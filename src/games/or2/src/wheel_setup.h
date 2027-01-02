/* Per-device wheel setup, drawn by the existing launcher. A keyboard works
   through the whole workflow even before a controller mapping exists. */
typedef struct {
 WTProfile p;int model,noForce,crp,tune,line,pn,pr[WT_AXES],po[WT_AXES];wchar_t pedalName[85],leverName[85];int stage,n,origin[WT_AXES],raw[WT_AXES];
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
 fprintf(f,"SDX RC5 Fix 3 / SDL %u.%u.%u / devices=%d\n",
   version.major,version.minor,version.patch,count);
 for(int i=0;i<count;i++){
   fprintf(f,"Device %d VID=%04x PID=%04x model=%d gamepad=%d%s\n",i,
    SDL_JoystickGetDeviceVendor(i),SDL_JoystickGetDeviceProduct(i),
    wtModel(i),SDL_IsGameController(i),i==selected?" selected":wtShifter(i)?" TH8A":wtCRP(i)==2?" CRP2 pedals":wtCRP(i)?" CRP family pedals":"");
 }
 if(js&&selected>=0)fprintf(f,"FFB profile %s / ID check %s\n",wtPreset(wtModel(selected))->name,
     wtCanForce(selected)?"eligible":"input only - check PC mode and duplicate IDs");
 if(js)fprintf(f,"Opened: axes=%d buttons=%d hats=%d\n",
   SDL_JoystickNumAxes(js),SDL_JoystickNumButtons(js),SDL_JoystickNumHats(js));
 else fputs(selected<0?"No supported wheel found.\n":"Could not open wheel.\n",f);
 fclose(f);
}
static int wtFind(void){
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtModel(i))return i;
 for(int i=0;i<SDL_NumJoysticks();i++){
   char g[33];WTProfile p;wtDeviceGuid(i,g);
   if(!wtShifter(i)&&!wtCRP(i)&&wtLoad(g,&p))return i;
 }
 return -1;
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
 if(ix<0||ix>=SDL_NumJoysticks())return 0;
 int model=wtModel(ix),pid=SDL_JoystickGetDeviceProduct(ix);
 static const int t300[]={7,2,4,3,1,0,6,-1,-1};
 static const int logi[]={9,0,2,3,4,5,8,7,6};
 const int *map=NULL;
 if(model==300&&(pid==0xb66e||pid==0xb66f||pid==0xb66d))map=t300;
 if((model==29||model==920||model==923||model==WT_RS50)&&wtCanForce(ix))map=logi;
 if(!map)return 0;
 SDL_Joystick *js=SDL_JoystickOpen(ix);if(!js)return 0;
 int count=SDL_JoystickNumButtons(js);SDL_JoystickClose(js);
 for(int i=0;i<WT_KEYS;i++)if(map[i]>=count)return 0;
 memcpy(p->keys,map,sizeof p->keys);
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
 int canForce=wtCanForce(ix);
 for(int a=0;a<WT_SLOTS;a++){
  WTDraft *v=&drafts[a];v->model=model;
  v->noForce=!canForce;
  if(!v->stage){
   wtDefaults(&v->p,model);
   if(!(v->saved&(1<<a)))wtSeedButtons(&v->p,ix);
   if(pedal>=0&&!(v->saved&(1<<a)))wtDeviceGuid(pedal,v->p.pedals);
  }
  if(v->noForce)v->p.gain=0;
 }
 wtT300Preview(&drafts[0],g,ix);
 *d=drafts[d->slot];
}
static void wtCycleOutput(WTDraft *d){
 if(d->noForce){
  d->p.gain=0;
  d->notice=d->model==WT_RS50?L"RS50: use native PC mode and rescan.":L"Check PC mode and duplicate USB devices.";
  return;
 }
 int g=d->p.gain;
 d->p.gain=g==0?5:g==5?10:g==10?20:0;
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
 int *v[]={&p->range,&p->steerDead,&p->pedalDead,&p->spring,&p->damper};
 int step[]={5,1,1,5,5},lo[]={25,0,0,0,0},hi[]={100,15,15,100,100};
 int k=d->line;
 if(k==5){if(!d->noForce)p->gain=dir>0?(p->gain==0?5:p->gain==5?10:p->gain==10?20:0):(p->gain==0?20:p->gain==20?10:p->gain==10?5:0);return;}
 int x=*v[k]+dir*step[k];*v[k]=x<lo[k]?lo[k]:x>hi[k]?hi[k]:x;
}
static void wtTuneDraw(HDC dc,WTDraft *d){
 WTProfile *p=&d->p;
 const wchar_t *names[]={L"Steering range",L"Steering dead zone",L"Pedal dead zone",L"Centring",L"Damping",L"Game FFB limit"};
 int v[]={p->range,p->steerDead,p->pedalDead,p->spring,p->damper,p->gain};
 wchar_t text[88];swprintf(text,88,L"%hs",wtPreset(d->model)->name);
 fit(dc,84,237,24,485,ICE,text);
 for(int i=0;i<6;i++){
   int y=285+i*41,on=i==d->line;
   pause_fill(dc,81,y,508,36,on?GOLD:SLATE);
   label(dc,96,y+4,20,1,on?NAVY:WHITE,names[i]);
   swprintf(text,88,L"<   %d%%   >",v[i]);
   label(dc,439,y+5,18,0,on?NAVY:ICE,i==5&&!v[i]?(d->noForce?L"Unavailable":L"<   Off   >"):text);
 }
 fit(dc,86,553,18,478,ICE,d->line==0?L"50% reaches full lock in half the calibrated travel.":
   d->line==5?(p->gain?L"20% max. F8 stops game FFB until restart.":L"Game FFB off. Driver spring may still be felt."):L"Use the live meters to check your changes.");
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
   fprintf(f,"SDX-Share-2 %d %d\n",d->model,!!*t.pedals);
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
 ok=ok&&fscanf(f,"SDX-Share-%d %d %d",&version,&model,&usb)==3&&(version==1||version==2)&&model==d->model&&usb==!!*d->p.pedals&&
    wtReadSlot(f,&t,version==2?5:4)&&!t.gain&&!*t.shifter&&!!*t.pedals==usb;
 int c;while(ok&&(c=fgetc(f))!=EOF)if(!strchr(" \r\n\t",c))ok=0;
 fclose(f);
 if(!ok||(usb&&strcmp(t.pedals,"00000000000000000000000000000000"))||!wtValid(&t,d->n)||(usb&&(t.gas>=d->pn||t.brake>=d->pn)))return 0;
 for(int k=0;k<WT_KEYS;k++)if(t.keys[k]>=SDL_JoystickNumButtons(js))return 0;
 strcpy(t.pedals,d->p.pedals);strcpy(t.shifter,d->p.shifter);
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
static const wchar_t *wtActions[]={L"Start / pause",L"Select / View",L"Back  /  B",L"Extra pause",L"Shift up",L"Shift down",L"Insert coin",L"Previous track in race",L"Next track in race"};
static void wtBind(WTDraft *d,int key){
 if(d->button<0||d->button>=WT_KEYS||key>127)return;
 if(key>=0)for(int j=0;j<WT_KEYS;j++)if(j!=d->button&&d->p.keys[j]==key){
   if(d->conflict!=j+1){d->conflict=j+1;return;}
   d->p.keys[j]=-1;
 }
 d->conflict=0;
 d->p.keys[d->button]=key;
 if(++d->button==WT_KEYS)d->button=-1;
 d->notice=NULL;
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
 label(dc,78,40,19,0,ICE,L"S D X     /     R C 5     F I X     0 3");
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
   swprintf(s,128,L"BUTTON    /    %02d   OF   %02d",d->button+1,WT_KEYS);
   label(dc,86,250,19,0,ICE,s);
   fit(dc,86,285,40,485,GOLD,wtActions[d->button]);
   if(d->conflict){
     swprintf(s,128,L"Already used for %ls",wtActions[d->conflict-1]);
     fit(dc,86,357,23,488,GOLD,s);
     fit(dc,86,384,18,488,WHITE,L"Press again to move it, or use another button.");
   }else label(dc,86,371,22,0,WHITE,L"Press a button on your wheel.");
   fit(dc,86,432,19,489,WHITE,L"Enter clears this action. Esc ends binding.");
 }else{
   swprintf(s,128,L"%hs    /    %02d OF 06",wtPreset(d->model)->name,stage+1);
   fit(dc,86,249,19,490,ICE,s);
   fit(dc,86,284,39,480,GOLD,steps[stage]);
   fit(dc,86,344,19,490,WHITE,stage==5?L"Keyboard shortcuts":
     stage==4&&(d->crp||d->model==WT_R12)?L"Release gas. Hold your usual full braking pressure.":hint[stage]);
   if(stage==5){
    fit(dc,86,377,21,490,GOLD,L"B   Bind buttons and paddles     M   Preset");
    if(p->gain)swprintf(s,128,L"P   Player %d      F   FFB limit %d%%      T   Tune",p->seat+1,p->gain);
    else swprintf(s,128,L"P   Player %d      F   Game FFB off     T   Tune",p->seat+1);
    label(dc,86,412,19,0,ICE,s);
    swprintf(s,128,p->gate[0]?L"H   H-pattern set    /    %ls":p->lever[0]?L"S   Sequential set    /    %ls":L"S   Sequential    H   H-pattern    /    %ls",d->leverConnected?d->leverName:*p->shifter?L"Offline":L"Press K to select USB");
    fit(dc,86,448,18,492,ICE,s);
    label(dc,86,483,18,0,WHITE,L"I    Import        E    Export     /    Wheel-share.txt");
    fit(dc,86,518,17,492,WHITE,d->noForce?L"Input only. Check native PC mode and USB IDs.":
       p->gain?L"F8 cuts forces. Adjust FFB boost in Pause.":L"Press F for 5% game FFB. Enter saves.");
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
   swprintf(s,128,L"%d buttons mapped    /    %ls",n,p->gas==p->brake?L"Combined pedals":L"Separate pedals");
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
 label(dc,74,676,18,0,WHITE,d->tune?L"Up / Down   Choose       Left / Right   Adjust       Enter / Esc   Return to preview":(d->gateStep||d->leverStep)?L"Shift   Assign       Delete   Clear       Esc   Cancel":d->button>=0?L"Wheel button   Assign       Enter   Clear       Esc   Done":
     stage==5?L"Enter   Save      T   Tune      J   Pedal source      K   USB shifter      R   Recalibrate      Esc   Cancel":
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
 SDL_Joystick *js=NULL,*lever=NULL,*ped=NULL;char guid[33]={0},lastPed[33]={0},lastLever[33]={0};
 int requested=-1;wchar_t name[128]={0};
 int scanAgain=1,done=0,rc=0;
 while(!done){
   if(scanAgain){
     int i=requested>=0?requested:wtFind();requested=-1;scanAgain=0;
     if(i>=0&&(js=SDL_JoystickOpen(i))!=NULL){
       wtDeviceGuid(i,guid);wtStart(&d,SDL_JoystickNumAxes(js));
       const char *nm=SDL_JoystickName(js);
       if(!nm||!MultiByteToWideChar(CP_UTF8,0,nm,-1,name,128))swprintf(name,128,L"%hs",wtPreset(wtModel(i))->name);
       wtProfiles(drafts,&d,guid,d.n,i);
     }
     wtReport(i,js);
   }
   SDL_PumpEvents();
   if(js&&!SDL_JoystickGetAttached(js)){SDL_JoystickClose(js);js=NULL;wtStart(&d,0);}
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
     if(e.type==SDL_JOYBUTTONDOWN&&js&&d.button>=0&&e.jbutton.which==SDL_JoystickInstanceID(js)){
       wtBind(&d,e.jbutton.button);continue;
     }
     if(e.type!=SDL_KEYDOWN||e.key.repeat)continue;
     SDL_Keycode key=e.key.keysym.sym;
     if(d.tune){
       if(key==SDLK_ESCAPE||key==SDLK_RETURN||key==SDLK_KP_ENTER||key==SDLK_t)d.tune=0;
       if(key==SDLK_UP)d.line=(d.line+5)%6;
       if(key==SDLK_DOWN)d.line=(d.line+1)%6;
       if(key==SDLK_LEFT||key==SDLK_RIGHT)wtAdjust(&d,key==SDLK_RIGHT?1:-1);
       continue;
     }
     if(key==SDLK_TAB&&d.button<0&&!d.leverStep&&!d.gateStep){
       int i=wtNext(js?wtFindGuid(guid):-1,0,"","");
       if(i<0)i=wtNext(-1,0,"","");
       if(i>=0&&(!js||!wtMatch(i,guid))){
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
     if(d.button>=0){if(accept)wtBind(&d,-1);continue;}
     if(key>=SDLK_1&&key<=SDLK_3){wtSwitch(drafts,&d,key-SDLK_1);break;}
     if(key>=SDLK_KP_1&&key<=SDLK_KP_3){wtSwitch(drafts,&d,key-SDLK_KP_1);break;}
     if(key==SDLK_r||key==SDLK_j){
       if(key==SDLK_j)wtChooseDevice(d.p.pedals,1,guid,d.p.shifter);
       int slot=d.slot,saved=d.saved,model=d.model,noForce=d.noForce;
       WTProfile prev=d.p;wtStart(&d,d.n);
       d.slot=slot;d.saved=saved;d.model=model;d.noForce=noForce;wtDefaults(&d.p,model);
       if(key==SDLK_j){d.p=prev;d.p.gain=0;}
       else wtSeedButtons(&d.p,wtFindGuid(guid));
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
     if(key==SDLK_t){d.tune=1;d.notice=NULL;continue;}
     if(key==SDLK_k){
       wtChooseDevice(d.p.shifter,2,guid,d.p.pedals);
       memset(d.p.gate,0,sizeof d.p.gate);d.p.lever[0]=d.p.lever[1]=0;
       d.notice=L"S sequential / H pattern / K next device";break;
     }
     if(key==SDLK_s||key==SDLK_h){
       wtReport(wtFindGuid(guid),js);
       d.leverStep=lever&&key==SDLK_s;d.gateStep=lever&&key==SDLK_h;
       d.notice=lever?NULL:L"Use K to choose a USB shifter.";
       continue;
     }
     if(key==SDLK_m){
       d.notice=wtSeedButtons(&d.p,wtFindGuid(guid))?L"Button preset loaded. Enter saves. B remaps.":L"No button preset for this wheel. Use B to bind.";
       continue;
     }
     if(key==SDLK_b){d.button=0;d.conflict=0;d.notice=NULL;}
     if(key==SDLK_p)d.p.seat^=1;
     if(key==SDLK_f)wtCycleOutput(&d);
     if(accept){
       if(!SDL_JoystickGetAttached(js)||!wtPedalsOK(&d)){d.notice=L"Connect pedals or use J to recalibrate.";continue;}
       if(!wtValid(&d.p,d.n)||!wtSaveAt(guid,&d.p,d.slot)||!wtInstall(guid,&d.p)){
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
 if(ped)SDL_JoystickClose(ped);
 if(lever)SDL_JoystickClose(lever);
 if(js)SDL_JoystickClose(js);
 return rc;
}
