/* Portable wheel test build. The launcher owns the calibration.
 * Bind a verified SDL device, never just the first joystick or controller.
 * Positions are the driver's raw readings so inverted and shared pedals work. */
#ifndef OR2_WHEEL_INPUT
#define OR2_WHEEL_INPUT
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
enum { WT_AXES=16, WT_KEYS=9 };
typedef struct {
 int steer,mid,left,right,gas,idle,full,brake,free,down;
 int seat,gain,keys[WT_KEYS];
 int lever[2]; /* One-based TH8A button numbers. Both zero means disabled. */
 int gate[6]; /* H pattern, one-based USB buttons. Zero if sequential. */
 int range,steerDead,pedalDead,spring,damper;
 char pedals[33],shifter[33]; /* SDL device GUIDs, empty for built-in */
} WTProfile;
static WTProfile wt;
static char wtGuid[33];
static int wtActive;
enum { WT_GENERIC=1, WT_R12=12, WT_RS50=50, WT_KD3=303, WT_FANATEC=820, WT_TMX=151, WT_DFGT=299 };
static const struct WTDefault {int model; const char *name; int dead,pedal,spring,damper;} wtPresets[]={
 {WT_GENERIC,"Universal",3,5,70,60},{29,"Logitech G29",2,4,100,100},{920,"Logitech G920",2,4,100,100},
 {923,"Logitech G923",2,4,95,90},{25,"Logitech G25",3,5,100,85},{27,"Logitech G27",3,5,100,85},
 {WT_DFGT,"Driving Force GT",3,6,95,80},{300,"Thrustmaster T300RS / GT",1,4,85,80},
 {248,"Thrustmaster T248",2,4,85,85},{150,"Thrustmaster T150",2,5,90,90},{WT_TMX,"Thrustmaster TMX",2,5,90,90},
 {3,"MOZA R3",1,3,75,65},{5,"MOZA R5",1,3,70,60},{9,"MOZA R9",1,3,60,55},
 {WT_R12,"MOZA R12",1,3,55,50},{WT_RS50,"Logitech RS50",1,3,65,55},
 {WT_FANATEC,"Fanatec CSL DD / GT DD Pro",1,3,65,60},{WT_KD3,"VelocityOne Race KD3",1,4,75,70}
};
static const struct WTDefault *wtPreset(int model){
 for(unsigned i=0;i<sizeof wtPresets/sizeof *wtPresets;i++)if(wtPresets[i].model==model)return &wtPresets[i];
 return wtPresets;
}
static void wtDefaults(WTProfile *p,int model){
 const struct WTDefault *m=wtPreset(model);
 p->range=100;p->steerDead=m->dead;p->pedalDead=m->pedal;p->spring=m->spring;p->damper=m->damper;p->gain=0;
}
/* CRP and CRP2 can share the same USB product ID. Never assume a
   particular pedal axis order or send haptics to a pedal controller. */
static void wtNameKey(char *id,int size,const char *name){
 int n=0;
 for(;name&&*name&&n<size-1;name++){
  unsigned char c=*name;
  if(c>='A'&&c<='Z')c+='a'-'A';
  if((c>='a'&&c<='z')||(c>='0'&&c<='9'))id[n++]=(char)c;
 }
 id[n]=0;
}
static int wtCRPKind(int vid,int pid,const char *name){
 if(vid!=0x346e)return 0;
 char id[256];wtNameKey(id,sizeof id,name);
 if(pid==0x11||strstr(id,"crp2"))return 2;
 return pid==1||strstr(id,"crppedal")?1:0;
}
static int wtIdentify(int vid,int pid,const char *name){
 if(wtCRPKind(vid,pid,name))return 0;
 char id[256];wtNameKey(id,sizeof id,name);
 if(strstr(id,"pedal")||strstr(id,"shifter")||strstr(id,"handbrake")||strstr(id,"gearshift"))return 0;
 if(strstr(id,"kd3")&&(strstr(id,"velocityone")||strstr(id,"turtlebeach")||strstr(id,"racekd3")))return WT_KD3;
 if(vid==0x346e){
   if(pid==6||pid==0x16||pid==0x1c)return WT_R12;
   if(pid==5)return 3;
   if(pid==4)return 5;
   if(pid==2)return 9;
   const char *model=strstr(id,"r12");
   if(model&&!(model[3]>='0'&&model[3]<='9'))return WT_R12;
 }
 if(strstr(id,"mozar3"))return 3;
 if(strstr(id,"mozar5"))return 5;
 if(strstr(id,"mozar9"))return 9;
 if((vid==0xeb7&&pid==0x20)||strstr(id,"csldd")||strstr(id,"gtddpro"))return WT_FANATEC;
 if(vid==0x044f){
   if(pid==0xb696||strstr(id,"t248"))return 248;
   if(pid==0xb677||strstr(id,"t150"))return 150;
   if(pid==0xb67f||strstr(id,"tmx"))return WT_TMX;
   if(pid!=0xb65d&&strstr(id,"t300"))return 300;
 }
 if(vid==0x046d){
   /* C275 is the startup personality and C274 is console mode.
      C272 is shared with the PRO, so require a matching RS50 name. */
   if(pid==0xc276)return WT_RS50;
   const char *rs=strstr(id,"rs50");
   if(rs&&!(rs[4]>='0'&&rs[4]<='9'))return WT_RS50;
   if(pid==0xc299)return 25;
   if(pid==0xc29b)return 27;
   if(pid==0xc29a)return WT_DFGT;
 }


 /* Only the enumerated T300 modes. The generic boot PID is shared
    with other bases and cannot safely identify a calibrated T300. */
 if(vid==0x044f&&(pid==0xb66e||pid==0xb66f||pid==0xb66d))return 300;
 if(vid==0x046d){
  if(pid==0xc24f||pid==0xc260)return 29;
  if(pid==0xc261||pid==0xc262)return 920;
  if(pid==0xc266||pid==0xc267||pid==0xc26d||pid==0xc26e)return 923;
 }
 const char *s=name;
 if(!s||(vid!=0x046d&&!strstr(s,"Logitech")))return 0;
 return strstr(s,"G923")?923:strstr(s,"G920")?920:strstr(s,"G29")?29:0;
}
/* Shared by the launcher and the game. A partial product name can offer
   calibration but cannot grant output to an unrecognised USB device. */
static int wtOutputModel(int vid,int pid,const char *name){
 int model=wtIdentify(vid,pid,name);
 if(model==WT_RS50)return vid==0x046d&&(pid==0xc276||pid==0xc272)?model:0;
 if(model==WT_R12)return vid==0x346e&&(pid==6||pid==0x16||pid==0x1c)?model:0;
 return model;
}
static int wtModel(int ix){
 if(ix<0||ix>=SDL_NumJoysticks())return 0;
 return wtIdentify(SDL_JoystickGetDeviceVendor(ix),SDL_JoystickGetDeviceProduct(ix),SDL_JoystickNameForIndex(ix));
}
static int wtCRP(int i){
 if(i<0||i>=SDL_NumJoysticks()||SDL_JoystickGetDeviceVendor(i)!=0x346e)return 0;
 return wtCRPKind(0x346e,SDL_JoystickGetDeviceProduct(i),SDL_JoystickNameForIndex(i));
}
/* The USB TH8A may appear as "T500 RS Gear Shift". Never give it
   a player slot, controller mapping or haptic output. */
static int wtShifter(int i){
 return i>=0&&i<SDL_NumJoysticks()&&SDL_JoystickGetDeviceVendor(i)==0x044f&&
        SDL_JoystickGetDeviceProduct(i)==0xb660;
}
static SDL_Joystick *wtOpenLever(void){
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtShifter(i))return SDL_JoystickOpen(i);
 return NULL;
}
static void wtDeviceGuid(int i,char *g){
 SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i),g,33);
}
static int wtGuidOK(const char *s){
 return s&&strlen(s)==32&&strspn(s,"0123456789abcdefABCDEF")==32;
}
static int wtMatch(int ix,const char *s){
 if(!*s)return 0;
 char guid[33];wtDeviceGuid(ix,guid);return !strcmp(guid,s);
}
static int wtPeripheral(int ix){
 return wtShifter(ix)||wtCRP(ix)||(wtActive&&(wtMatch(ix,wt.pedals)||wtMatch(ix,wt.shifter)));
}
static int wtCanForce(int ix){
 if(ix<0||ix>=SDL_NumJoysticks()||!wtOutputModel(SDL_JoystickGetDeviceVendor(ix),
    SDL_JoystickGetDeviceProduct(ix),SDL_JoystickNameForIndex(ix)))return 0;
 char guid[33];wtDeviceGuid(ix,guid);
 for(int j=0;j<SDL_NumJoysticks();j++)if(j!=ix&&wtMatch(j,guid))return 0;
 return 1;
}
static SDL_Joystick *wtOpenGuid(const char *s){
 int found=-1;
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtMatch(i,s)){
  if(found>=0)return NULL; /* identical GUIDs are ambiguous */
  found=i;
 }
 return found<0?NULL:SDL_JoystickOpen(found);
}
static int wtAxisOK(int v){return v>=-32768&&v<=32767;}
static int wtValid(const WTProfile *p,int n){
 if(p->range<25||p->range>100||(unsigned)p->steerDead>15||(unsigned)p->pedalDead>15||
    (unsigned)p->spring>100||(unsigned)p->damper>100)return 0;
 if((*p->pedals&&!wtGuidOK(p->pedals))||(*p->shifter&&!wtGuidOK(p->shifter))||
   (*p->pedals&&!strcmp(p->pedals,p->shifter)))return 0;
 if((unsigned)p->seat>1||(p->gain!=0&&p->gain!=5&&p->gain!=10&&p->gain!=20))return 0;
 if((p->lever[0]||p->lever[1])&&(((unsigned)p->lever[0]-1)>=128||
    ((unsigned)p->lever[1]-1)>=128||p->lever[0]==p->lever[1]))return 0;
 for(int i=0;i<6;i++){
   if((unsigned)p->gate[i]>128||!!p->gate[i]!=!!p->gate[0]||(p->gate[i]&&p->lever[0]))return 0;
   for(int j=0;j<i;j++)if(p->gate[i]&&p->gate[i]==p->gate[j])return 0;
 }
 if(p->steer<0||p->gas<0||p->brake<0||p->steer>=n||p->gas>=(*p->pedals?WT_AXES:n)||p->brake>=(*p->pedals?WT_AXES:n)||
    (!*p->pedals&&(p->steer==p->gas||p->steer==p->brake)))return 0;
 if(!wtAxisOK(p->mid)||!wtAxisOK(p->left)||!wtAxisOK(p->right)||!wtAxisOK(p->idle)||
    !wtAxisOK(p->full)||!wtAxisOK(p->free)||!wtAxisOK(p->down))return 0;
 if(abs(p->left-p->mid)<3000||abs(p->right-p->mid)<3000||((p->left<p->mid)==(p->right<p->mid)))return 0;
 if(abs(p->full-p->idle)<4000||abs(p->down-p->free)<4000)return 0;
 if(p->gas==p->brake&&((p->full<p->idle)==(p->down<p->free)))return 0;
 for(int k=0;k<WT_KEYS;k++){
   if(p->keys[k]<-1||p->keys[k]>127)return 0;
   for(int a=0;a<k;a++)if(p->keys[k]>=0&&p->keys[k]==p->keys[a])return 0;
 }
 return 1;
}
static int wtPath(char *path,const char *g){
 if(!g||strlen(g)!=32||strspn(g,"0123456789abcdefABCDEF")!=32)return 0;
#ifdef SDX_PORTABLE_PATH
 int m=snprintf(path,MAX_PATH,"%ls\\Wheel-%s.ini",localRoot.path,g);
#else
 char root[MAX_PATH]={0};
 DWORD n=GetModuleFileNameA(NULL,root,sizeof root);if(!n||n>=sizeof root)return 0;
 char *b=strrchr(root,'\\');if(!b)return 0;*b=0;
 int m=snprintf(path,MAX_PATH,"%s\\..\\Wheel-%s.ini",root,g);
#endif
 return m>0&&m<MAX_PATH-24;
}
enum { WT_SLOTS=3 };
typedef struct { int selected,mask;WTProfile slot[WT_SLOTS]; } WTBank;
static int wtReadSlot(FILE *f,WTProfile *t,int version){
 wtDefaults(t,29);
 if(fscanf(f,"%d %d %d %d %d %d %d %d %d %d %d %d",
    &t->steer,&t->mid,&t->left,&t->right,&t->gas,&t->idle,&t->full,&t->brake,&t->free,&t->down,&t->seat,&t->gain)!=12)return 0;
 for(int k=0;k<WT_KEYS;k++)if(fscanf(f,"%d",&t->keys[k])!=1)return 0;
 if(version>=2&&fscanf(f,"%d %d",&t->lever[0],&t->lever[1])!=2)return 0;
 if(version>=4){
   if(fscanf(f,"%d%d%d%d%d%32s%32s",&t->range,&t->steerDead,&t->pedalDead,&t->spring,&t->damper,t->pedals,t->shifter)!=7)return 0;
   if(!strcmp(t->pedals,"-"))*t->pedals=0;
   if(!strcmp(t->shifter,"-"))*t->shifter=0;
 }
 if(version>=5){
  for(int i=0;i<6;i++)if(fscanf(f,"%d",&t->gate[i])!=1)return 0;
 }else memset(t->gate,0,sizeof t->gate);
 return wtValid(t,WT_AXES);
}
/* Import the original calibration as slot 1. Never silently activate a
   different profile (and potentially its forces) if a file is incomplete. */
static int wtReadBank(const char *g,WTBank *bank){
 char path[MAX_PATH],format[32]={0};
 *bank=(WTBank){0};
 if(!wtPath(path,g))return 0;
 FILE *f=fopen(path,"r");if(!f)return 0;
 WTBank b={0};int ok=fscanf(f,"%31s",format)==1;
 int legacy=!strcmp(format,"SDX-Logitech-1");
 if(legacy||!strcmp(format,"SDX-Wheel-2"))b.mask=1;
 else ok=ok&&(!strcmp(format,"SDX-Wheel-3")||!strcmp(format,"SDX-Wheel-4")||!strcmp(format,"SDX-Wheel-5"))&&fscanf(f,"%d %d",&b.selected,&b.mask)==2&&
    (unsigned)b.selected<WT_SLOTS&&(unsigned)b.mask<(1u<<WT_SLOTS)&&(b.mask&(1<<b.selected));
 for(int i=0;ok&&i<WT_SLOTS;i++)if(b.mask&(1<<i))ok=wtReadSlot(f,&b.slot[i],legacy?1:!strcmp(format,"SDX-Wheel-5")?5:!strcmp(format,"SDX-Wheel-4")?4:3);
 fclose(f);
 if(!ok)return 0;
 *bank=b;return 1;
}
static int wtLoad(const char *g,WTProfile *p){
 WTBank b;if(!wtReadBank(g,&b))return 0;
 *p=b.slot[b.selected];return 1;
}
/* Commit only the visible draft. The three slots and active slot move
   together, so cancelling a change or losing a write leaves the old file. */
static void wtWriteSlot(FILE *f,const WTProfile *v){
   fprintf(f,"%d %d %d %d\n%d %d %d %d %d %d\n%d %d\n",v->steer,v->mid,v->left,v->right,
     v->gas,v->idle,v->full,v->brake,v->free,v->down,v->seat,v->gain);
   for(int k=0;k<WT_KEYS;k++)fprintf(f,"%d%c",v->keys[k],k==WT_KEYS-1?'\n':' ');
   fprintf(f,"%d %d\n",v->lever[0],v->lever[1]);
   fprintf(f,"%d %d %d %d %d %s %s\n",v->range,v->steerDead,v->pedalDead,v->spring,v->damper,
     *v->pedals?v->pedals:"-",*v->shifter?v->shifter:"-");
   for(int i=0;i<6;i++)fprintf(f,"%d%c",v->gate[i],i==5?'\n':' ');
}
static int wtSaveAt(const char *g,const WTProfile *p,int selected){
 char path[MAX_PATH],tmp[MAX_PATH];
 if((unsigned)selected>=WT_SLOTS||!wtValid(p,WT_AXES)||!wtPath(path,g))return 0;
 WTBank b;
 if(!wtReadBank(g,&b)&&GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES)return 0;
 b.selected=selected;b.mask|=1<<selected;b.slot[selected]=*p;
 snprintf(tmp,sizeof tmp,"%s.%lu.tmp",path,GetCurrentProcessId());
 FILE *f=fopen(tmp,"w");if(!f)return 0;
 fprintf(f,"SDX-Wheel-5 %d %d\n",b.selected,b.mask);
 for(int i=0;i<WT_SLOTS;i++)if(b.mask&(1<<i)){
   const WTProfile *v=&b.slot[i];
   wtWriteSlot(f,v);
 }
 int ok=!ferror(f);if(fclose(f))ok=0;
 if(ok&&MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 1;
 DeleteFileA(tmp);return 0;
}
static int wtScale(int raw,int start,int end,int dead){
 if(start==end)return 0;
 double v=(raw-start)*100.0/(end-start);
 if(v<=dead)return 0;
 if(v>=100)return 32767;
 return (int)((v-dead)*32767.0/(100-dead)+.5);
}
static int wtSteer(const WTProfile *p,int raw){
 int r=p->mid+(p->right-p->mid)*p->range/100;
 int l=p->mid+(p->left-p->mid)*p->range/100;
 return wtScale(raw,p->mid,r,p->steerDead)-wtScale(raw,p->mid,l,p->steerDead);
}
static int wtPedal(const WTProfile *p,int which,int raw){
 return which?wtScale(raw,p->free,p->down,p->pedalDead):wtScale(raw,p->idle,p->full,p->pedalDead);
}
static int wtInstall(const char *g,const WTProfile *p){
 /* GameController events supply the buttons. The calibrated analog path
    reads raw axes, including axes that SDL would otherwise treat as sticks. */
 const char *buttons[]={"start","a","b","y","dpup","dpdown","back","leftshoulder","rightshoulder"};
 char map[640];
 if(!wtGuidOK(g)||!strcmp(p->pedals,g)||!strcmp(p->shifter,g)||!wtValid(p,WT_AXES))return 0;
 int n=snprintf(map,sizeof map,"%s,SDX calibrated wheel,leftx:a%d%s,dpleft:h0.8,dpright:h0.2,",
     g,p->steer,p->left>p->right?"~":"");
 if(!*p->pedals)n+=snprintf(map+n,sizeof map-n,"righttrigger:a%d%s,lefttrigger:a%d%s,",
    p->gas,p->full<p->idle?"~":"",p->brake,p->down<p->free?"~":"");
 for(int k=0;k<WT_KEYS;k++)if(p->keys[k]>=0)
    n+=snprintf(map+n,sizeof map-n,"%s:b%d,",buttons[k],p->keys[k]);
 if(p->keys[4]<0)strcat(map,"dpup:h0.1,");
 if(p->keys[5]<0)strcat(map,"dpdown:h0.4,");
 for(int ix=0;ix<SDL_NumJoysticks();ix++)if(wtMatch(ix,g)&&wtCRP(ix))return 0;
 if(SDL_GameControllerAddMapping(map)<0)return 0;
 wt=*p;
 int selected=-1;
 for(int ix=0;ix<SDL_NumJoysticks();ix++)if(wtMatch(ix,g)){selected=ix;break;}
 if(!wtCanForce(selected))wt.gain=0;
 memcpy(wtGuid,g,33);wtActive=1;return 1;
}
static int wtIndex(int ix){
 if(!wtActive||wtPeripheral(ix))return 0;
 char g[33];wtDeviceGuid(ix,g);return !strcmp(g,wtGuid);
}
static int wtPad(SDL_GameController *p){
 if(!wtActive||!p)return 0;
 SDL_Joystick *js=SDL_GameControllerGetJoystick(p);if(!js)return 0;
 char g[33];SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(js),g,33);return !strcmp(g,wtGuid);
}
static int wtSteering(SDL_GameController *p){
 return wtSteer(&wt,SDL_JoystickGetAxis(SDL_GameControllerGetJoystick(p),wt.steer));
}
static SDL_Joystick *wtPedalUnit;
static void wtClosePedals(void){
 if(wtPedalUnit)SDL_JoystickClose(wtPedalUnit);
 wtPedalUnit=NULL;
}
static int wtTrigger(SDL_GameController *p,int brake){
 /* A newly opened device may report zero until its first pedal sample.
    Never launch a car on an uninitialised half-pressed accelerator. */
 static SDL_JoystickID prior=-1;static int armed[2];
 SDL_Joystick *js=SDL_GameControllerGetJoystick(p);
 if(*wt.pedals){
   if(wtPedalUnit&&!SDL_JoystickGetAttached(wtPedalUnit))wtClosePedals();
   if(!wtPedalUnit){
     static Uint32 retry;
     armed[0]=armed[1]=0;
     Uint32 now=SDL_GetTicks();if(retry&&!SDL_TICKS_PASSED(now,retry))return 0;
     wtPedalUnit=wtOpenGuid(wt.pedals);
     /* Only delay failed probes. A successful open must not block a
        second setup or an immediate reattach. */
     retry=wtPedalUnit?0:now+750;
     if(wtPedalUnit)fprintf(stderr,"[wheel] USB pedals %04x:%04x axes %d gas %d brake %d, release to arm\n",
       SDL_JoystickGetVendor(wtPedalUnit),SDL_JoystickGetProduct(wtPedalUnit),
       SDL_JoystickNumAxes(wtPedalUnit),wt.gas,wt.brake);
   }
   js=wtPedalUnit;
   if(!js||SDL_JoystickNumAxes(js)<=wt.gas||SDL_JoystickNumAxes(js)<=wt.brake)return 0;
 }
 SDL_JoystickID id=SDL_JoystickInstanceID(js);
 if(id!=prior){prior=id;armed[0]=armed[1]=0;}
 int value=wtPedal(&wt,brake,SDL_JoystickGetAxis(js,brake?wt.brake:wt.gas));
 if(!value)armed[brake]=1;
 return armed[brake]?value:0;
}
/* Suppress held input on attach, unpause and driver handover.
   The lever works alongside the paddles, in a race or while holding the brake on the selection screens. */
static int wtLeverStep(SDL_Joystick *js,const WTProfile *p,int active,int *armed){
 if(!js||!active||!p->lever[0]||!SDL_JoystickGetAttached(js)||
    SDL_JoystickNumButtons(js)<p->lever[0]||SDL_JoystickNumButtons(js)<p->lever[1]){
  *armed=0;return 0;
 }
 int up=SDL_JoystickGetButton(js,p->lever[0]-1),down=SDL_JoystickGetButton(js,p->lever[1]-1);
 if(!up&&!down){*armed=1;return 0;}
 int step=*armed?up-down:0;
 *armed=0;return step;
}
/* SDX accepts sequential shift edges. A physical gate selects a target,
   never a write to the car. Wait for neutral after attach or pause. */
typedef struct {int armed,target,last,tries,wait;unsigned tick;} WTGate;
static int wtGateRead(SDL_Joystick *js,const WTProfile *p){
 int gear=0,n=SDL_JoystickNumButtons(js);
 for(int i=0;i<6;i++){
  int b=p->gate[i]-1;if(b<0||b>=n)return -1;
  if(SDL_JoystickGetButton(js,b)){if(gear)return -1;gear=i+1;}
 }
 return gear;
}
static int wtGateStep(WTGate *s,int engaged,int gear,int active,unsigned tick,int *block){
 *block=0;
 if(!active||engaged<0||engaged>6||gear<1||gear>6){
  *s=(WTGate){0};return 0;
 }
 if(!engaged){*s=(WTGate){.armed=1};return 0;}
 *block=1;
 if(!s->armed)return 0;
 if(s->target!=engaged){
  s->target=engaged;s->tries=0;s->last=gear;
  s->tick=tick;s->wait=2; /* let the physical contacts settle */
 }
 if(gear==engaged){s->tries=6;return 0;}
 if(s->tries>=6||tick-s->tick<(unsigned)s->wait)return 0;
 if(s->tries&&gear==s->last)return 0; /* shift declined, e.g. a five-speed car */
 s->last=gear;s->tick=tick;s->wait=6;s->tries++;
 return engaged>gear?1:-1;
}
static void wtFromLauncher(void){
 char g[40]={0};WTProfile p;
 if(GetEnvironmentVariableA("OR2_WHEEL_GUID",g,sizeof g)!=32||!wtLoad(g,&p))return;
 if(wtInstall(g,&p))fprintf(stderr,"[wheel] profile loaded, preferred split seat %d, output limit %d%%\n",p.seat+1,wt.gain);
}
#endif
