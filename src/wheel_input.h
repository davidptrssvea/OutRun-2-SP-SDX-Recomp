/* Portable wheel test build. The launcher owns the calibration.
 * Bind a verified SDL device, never just the first joystick or controller.
 * Positions are the driver's raw readings so inverted and shared pedals work. */
#ifndef OR2_WHEEL_INPUT
#define OR2_WHEEL_INPUT
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
enum { WT_AXES=16, WT_KEYS=9, WT_BUTTONS=128, WT_HATS=4, WT_INPUTS=WT_BUTTONS+4*WT_HATS };
typedef struct {
 int steer,mid,left,right,gas,idle,full,brake,free,down;
 int seat,gain,keys[WT_KEYS];
 int lever[2]; /* One-based TH8A button numbers. Both zero means disabled. */
 int gate[6]; /* H pattern, one-based USB buttons. Zero if sequential. */
 int range,steerDead,pedalDead,spring,damper;
 int t300Arc; /* Opt-in 270 degree game travel. Value is full driver travel. */
 char box[33]; int boxKey[WT_KEYS]; /* 1-based, zero unbound, never in shared files */
 char pedals[33],shifter[33]; /* SDL device GUIDs, empty for built-in */
} WTProfile;
static WTProfile wt;
static char wtGuid[33];
static int wtActive;
enum { WT_GENERIC=1, WT_LINK=306, WT_R3=3, WT_R12=12, WT_RS50=50, WT_KD3=303, WT_FANATEC=820, WT_TMX=151, WT_DFGT=299, WT_TSPC=301, WT_EVO_MAX=501 };
static const struct WTDefault {int model; const char *name; int dead,pedal,spring,damper;} wtPresets[]={
 {WT_LINK,"Simucube Link / SC3",1,3,50,45},{WT_GENERIC,"Universal",3,5,70,60},{29,"Logitech G29",2,4,100,100},{920,"Logitech G920",2,4,100,100},
 {923,"Logitech G923",2,4,95,90},{25,"Logitech G25",3,5,100,85},{27,"Logitech G27",3,5,100,85},
 {WT_DFGT,"Driving Force GT",3,6,95,80},{300,"Thrustmaster T300RS / GT",1,4,85,80},
 {248,"Thrustmaster T248",2,4,85,85},{150,"Thrustmaster T150",2,5,90,90},{WT_TMX,"Thrustmaster TMX",2,5,90,90},
 {WT_R3,"MOZA R3",1,3,75,65},{5,"MOZA R5",1,3,70,60},{9,"MOZA R9",1,3,60,55},
 {WT_R12,"MOZA R12",1,3,55,50},{WT_RS50,"Logitech RS50",1,3,65,55},
 {WT_FANATEC,"Fanatec CSL DD / GT DD Pro",1,3,65,60},{WT_KD3,"VelocityOne Race KD3",1,4,75,70},
 {WT_TSPC,"Thrustmaster TS-PC Racer",1,4,85,80},
 {WT_EVO_MAX,"SIMAGIC Alpha EVO Max",1,3,50,45}
};
static const struct WTDefault *wtPreset(int model){
 for(unsigned i=0;i<sizeof wtPresets/sizeof *wtPresets;i++)if(wtPresets[i].model==model)return &wtPresets[i];
 return wtPresets;
}
/* These profiles require calibrated native X and a fixed opt-in game limit. */
static int wtLimitedX(int model){return model==WT_LINK||model==WT_EVO_MAX;}
static void wtDefaults(WTProfile *p,int model){
 const struct WTDefault *m=wtPreset(model);
 p->t300Arc=0;p->range=100;p->steerDead=m->dead;p->pedalDead=m->pedal;p->spring=m->spring;p->damper=m->damper;p->gain=0;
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
static int wtModelToken(const char *id,const char *model){
 const char *hit=strstr(id,model);
 if(!hit)return 0;
 char suffix=hit[strlen(model)];
 return suffix<'0'||suffix>'9';
}
static int wtIdentify(int vid,int pid,const char *name){
 if(wtCRPKind(vid,pid,name))return 0;
 char id[256];wtNameKey(id,sizeof id,name);
 if(strstr(id,"buttonbox")||strstr(id,"buttonpanel")||strstr(id,"racingadapter")||strstr(id,"dashboard"))return 0;
 if(strstr(id,"pedal")||strstr(id,"shifter")||strstr(id,"handbrake")||strstr(id,"gearshift"))return 0;
 if(vid==0x3670)return pid==0x0501?WT_EVO_MAX:0;
 /* USB Link can be a hub for accessories. This ID alone never enables output. */
 if(vid==0x16d0&&pid==0x0d66)return WT_LINK;
 /* Native KD3, separate from VelocityOne Race 7077. */
 if(vid==0x10f5&&pid==0x7130)return WT_KD3;
 if(strstr(id,"kd3")&&(strstr(id,"velocityone")||strstr(id,"turtlebeach")||strstr(id,"racekd3")))return WT_KD3;
 if(vid==0x346e){
   if(pid==6||pid==0x16||pid==0x1c)return WT_R12;
   if(pid==5)return WT_R3;
   if(pid==4)return 5;
   if(pid==2)return 9;
   const char *model=strstr(id,"r12");
   if(model&&!(model[3]>='0'&&model[3]<='9'))return WT_R12;
 }
 const char *r3=strstr(id,"mozar3");
 if(!r3&&vid==0x346e)r3=strstr(id,"r3");
 if(r3){
   const char *suffix=strstr(r3,"r3")+2;
   if(*suffix<'0'||*suffix>'9')return WT_R3;
 }
 if(wtModelToken(id,"mozar5"))return 5;
 if(wtModelToken(id,"mozar9"))return 9;
 if((vid==0xeb7&&pid==0x20)||strstr(id,"csldd")||strstr(id,"gtddpro"))return WT_FANATEC;
 if(vid==0x044f){
   if(pid==0xb689)return WT_TSPC;
   if(pid==0xb696||strstr(id,"t248"))return 248;
   if(pid==0xb677||strstr(id,"t150"))return 150;
   if(pid==0xb67f||strstr(id,"tmx"))return WT_TMX;
   if(pid!=0xb65d&&wtModelToken(id,"t300"))return 300;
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
 /* Name-only hints are for calibration. Require a hardware match for output. */
 if(vid==0x044f||strstr(id,"thrustmaster")){
  if(pid!=0xb65d&&wtModelToken(id,"t300"))return 300;
  if(wtModelToken(id,"t248"))return 248;
  if(wtModelToken(id,"t150"))return 150;
 }
 if(vid!=0x046d&&!strstr(id,"logitech"))return 0;
 return wtModelToken(id,"g923")?923:wtModelToken(id,"g920")?920:wtModelToken(id,"g29")?29:0;
}
/* Shared by the launcher and the game. A partial product name can offer
   calibration but cannot grant output to an unrecognised USB device. */
static int wtOutputModel(int vid,int pid,const char *name){
 int model=wtIdentify(vid,pid,name);
 if(model==WT_KD3)return vid==0x10f5&&pid==0x7130?WT_KD3:0;
 if(wtLimitedX(model))return 0; /* needs live device checks below */
 if(model==WT_R3)return vid==0x346e&&pid==5?model:0;
 if(model==WT_RS50)return vid==0x046d&&(pid==0xc276||pid==0xc272)?model:0;
 if(model==WT_R12)return vid==0x346e&&(pid==6||pid==0x16||pid==0x1c)?model:0;
 return model&&wtIdentify(vid,pid,NULL)==model?model:0;
}
/* A combined R3 can include accessory words in its product string.
   Only recognise a rejected name on the actual R3 USB port with the
   full layout reported in #15. Never promote a standalone accessory. */
static int wtR3Bundle(int vid,int pid,const char *name,const char *guid,int axes,int buttons,int hats){
 if(vid!=0x346e||pid!=5||axes!=8||buttons!=128||hats!=1)return 0;
 char id[256];wtNameKey(id,sizeof id,name);
 if(wtCRPKind(vid,pid,name)||strstr(id,"shifter")||strstr(id,"handbrake")||strstr(id,"gearshift"))return 0;
 return (guid&&!strcmp(guid,"030007036e3400000500000000000000"))||
        (strstr(id,"wheel")&&strstr(id,"pedal"));
}
static int wtLinkEligible(int model,int axes,int haptic){
 return model==WT_LINK&&axes>0&&haptic==1;
}
static int wtDeviceModel(int ix,int output){
 if(ix<0||ix>=SDL_NumJoysticks())return 0;
 int v=SDL_JoystickGetDeviceVendor(ix),p=SDL_JoystickGetDeviceProduct(ix);
 const char *name=SDL_JoystickNameForIndex(ix);
 if(v==0x3670&&p==0x0501){
   /* #26: the base has a separate USB pedal set. Never infer output
      from a vendor, product string or an accessory alone. */
   if(wtIdentify(v,p,name)!=WT_EVO_MAX)return 0;
   SDL_Joystick *js=SDL_JoystickOpen(ix);if(!js)return 0;
   int match=SDL_JoystickNumAxes(js)==7&&SDL_JoystickNumButtons(js)==216;
   SDL_JoystickClose(js);
   return match?WT_EVO_MAX:0;
 }
 if(v==0x16d0&&p==0x0d66){
   int id=wtIdentify(v,p,name);
   if(id!=WT_LINK)return 0;
   SDL_Joystick *js=SDL_JoystickOpen(ix);if(!js)return 0;
   int axes=SDL_JoystickNumAxes(js);
   int ok=output?wtLinkEligible(id,axes,SDL_JoystickIsHaptic(js)):axes>0;
   SDL_JoystickClose(js);
   return ok?id:0;
 }
 int m=output?wtOutputModel(v,p,name):wtIdentify(v,p,name);
 if(m||v!=0x346e||p!=5)return m;
 SDL_Joystick *js=SDL_JoystickOpen(ix);if(!js)return 0;
 char g[33];SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(js),g,33);
 int match=wtR3Bundle(v,p,SDL_JoystickName(js),g,SDL_JoystickNumAxes(js),
                      SDL_JoystickNumButtons(js),SDL_JoystickNumHats(js));
 SDL_JoystickClose(js);
 return match?WT_R3:0;
}
static int wtModel(int ix){return wtDeviceModel(ix,0);}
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
/* One USB wheel can expose several game controller collections with the same
   IDs. Fanatec 0eb7:0020 has two: the wheel, and one for peripherals such
   as a shifter, load cell pedals or handbrake. Windows names them
   \\?\HID#VID_x&PID_y&ColNN#<parent>&<index>#{guid}. Only treat two entries as
   one wheel if everything except the collection and index matches. Any other
   path format, and a second physical wheel, still counts as a duplicate. */
/* Limit the exception to the reported CSL DD pair. Unknown formats,
   two bases, repeated collections and non-HID controllers fail closed. */
static int wtSameUsb(const char *a,const char *b){
 const char *prefix="\\\\?\\hid#vid_0eb7&pid_0020&col";
 size_t n=strlen(prefix);
 if(!a||!b||SDL_strncasecmp(a,prefix,n)||SDL_strncasecmp(b,prefix,n))return 0;
 if(!strncmp(a+n,"02#",3)){const char *swap=a;a=b;b=swap;}
 if(strncmp(a+n,"01#",3)||strncmp(b+n,"02#",3))return 0;
 const char *parent=a+n+3,*end=strchr(parent,'#');
 if(!end||end-parent<10||strncmp(end-5,"&0000",5))return 0;
 size_t len=end-parent-5;
 if(strspn(parent,"0123456789abcdefABCDEF&")!=len+5||parent[0]=='&'||
    parent[len-1]=='&'||!memchr(parent,'&',len))return 0;
 const char *second=b+n+3;
 return !SDL_strncasecmp(parent,second,len)&&!strncmp(second+len,"&0001#",6)&&
        end[1]=='{'&&end[strlen(end)-1]=='}'&&!SDL_strcasecmp(end,second+len+5);
}
static int wtSibling(int ix,int j){
 if(ix==j||ix<0||j<0||SDL_JoystickGetDeviceVendor(ix)!=0xeb7||
    SDL_JoystickGetDeviceProduct(ix)!=0x20||SDL_JoystickGetDeviceVendor(j)!=0xeb7||
    SDL_JoystickGetDeviceProduct(j)!=0x20)return 0;
 return wtSameUsb(SDL_JoystickPathForIndex(ix),SDL_JoystickPathForIndex(j));
}
static int wtHasSibling(int ix){
 for(int j=0;j<SDL_NumJoysticks();j++)if(wtSibling(ix,j))return 1;
 return 0;
}
/* HID collection number, 1 to 255. The only part of the path that tells the
   entries of one wheel apart and stays the same on every USB port. */
static int wtCollection(int ix){
 const char *path=SDL_JoystickPathForIndex(ix),*col=path?SDL_strcasestr(path,"&col"):NULL;
 return col?(int)strtol(col+4,NULL,16)&255:0;
}
static int wtEntry; /* collection chosen in Wheel setup for the active wheel */
/* An entry of the active wheel that was not the one chosen in Wheel setup.
   It has the same GUID, so it must never take a player slot. */
static int wtSpare(int ix){
 if(!wtActive||!wtEntry||!wtMatch(ix,wtGuid)||wtCollection(ix)==wtEntry)return 0;
 for(int j=0;j<SDL_NumJoysticks();j++)if(wtSibling(ix,j)&&wtCollection(j)==wtEntry)return 1;
 return 0;
}
/* Recheck on open and resume. A missing saved collection must not
   silently redirect forces to the peripheral after a hotplug. */
static int wtChosenEntry(int ix){
 if(ix<0)return 0;
 if(SDL_JoystickGetDeviceVendor(ix)!=0xeb7||SDL_JoystickGetDeviceProduct(ix)!=0x20)return 1;
 return wtEntry?wtCollection(ix)==wtEntry:!wtHasSibling(ix);
}
static int wtPeripheral(int ix){
 return wtSpare(ix)||wtShifter(ix)||wtCRP(ix)||(wtActive&&(wtMatch(ix,wt.pedals)||wtMatch(ix,wt.shifter)||wtMatch(ix,wt.box)));
}
enum { WT_FORCE_OK, WT_UNVERIFIED, WT_DUPLICATE };
static int wtForceCheck(int ix){
 if(!wtDeviceModel(ix,1))return WT_UNVERIFIED;
 char guid[33];wtDeviceGuid(ix,guid);
 int model=wtModel(ix),link=model==WT_LINK,kd3=model==WT_KD3;
 int r3=SDL_JoystickGetDeviceVendor(ix)==0x346e&&SDL_JoystickGetDeviceProduct(ix)==5;
 for(int j=0;j<SDL_NumJoysticks();j++)if(j!=ix&&!wtSibling(ix,j)){
   if((model==WT_EVO_MAX&&SDL_JoystickGetDeviceVendor(j)==0x3670&&SDL_JoystickGetDeviceProduct(j)==0x0501)||wtMatch(j,guid)||(SDL_JoystickGetDeviceVendor(ix)==0xeb7&&SDL_JoystickGetDeviceProduct(ix)==0x20&&
      SDL_JoystickGetDeviceVendor(j)==0xeb7&&SDL_JoystickGetDeviceProduct(j)==0x20)||(kd3&&SDL_JoystickGetDeviceVendor(j)==0x10f5&&SDL_JoystickGetDeviceProduct(j)==0x7130)||(link&&SDL_JoystickGetDeviceVendor(j)==0x16d0&&SDL_JoystickGetDeviceProduct(j)==0x0d66)||(r3&&SDL_JoystickGetDeviceVendor(j)==0x346e&&SDL_JoystickGetDeviceProduct(j)==5))
    return WT_DUPLICATE;
 }
 return WT_FORCE_OK;
}
static int wtCanForce(int ix){
 return wtForceCheck(ix)==WT_FORCE_OK;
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
/* Slots 0..127 are physical buttons. Reserve four cardinal directions
   per POV after them. A raw button index must never alias a POV. */
static int wtHasPOV(const WTProfile *p){
 for(int i=0;i<WT_KEYS;i++)if(p->keys[i]>=WT_BUTTONS)return 1;
 return 0;
}
static int wtKeyPresent(SDL_Joystick *js,int key){
 if(key<0)return key==-1;
 if(key<WT_BUTTONS)return key<SDL_JoystickNumButtons(js);
 return key<WT_INPUTS&&(key-WT_BUTTONS)/4<SDL_JoystickNumHats(js);
}
static const int wtT300Arcs[]={0,270,360,540,900,1080};
static int wtT300ArcIndex(int arc){
 for(int i=0;i<6;i++)if(wtT300Arcs[i]==arc)return i;
 return -1;
}
static int wtValid(const WTProfile *p,int n){
 if(wtT300ArcIndex(p->t300Arc)<0)return 0;
 if(p->range<25||p->range>100||(unsigned)p->steerDead>15||(unsigned)p->pedalDead>15||
    (unsigned)p->spring>100||(unsigned)p->damper>100)return 0;
 if((*p->pedals&&!wtGuidOK(p->pedals))||(*p->shifter&&!wtGuidOK(p->shifter))||
   (*p->pedals&&!strcmp(p->pedals,p->shifter)))return 0;
 if(*p->box&&(!wtGuidOK(p->box)||!strcmp(p->box,p->pedals)||!strcmp(p->box,p->shifter)))return 0;
 for(int k=0;k<WT_KEYS;k++){
   if((unsigned)p->boxKey[k]>WT_INPUTS||(!*p->box&&p->boxKey[k]))return 0;
   for(int a=0;a<k;a++)if(p->boxKey[k]&&p->boxKey[k]==p->boxKey[a])return 0;
 }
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
   if(p->keys[k]<-1||p->keys[k]>=WT_INPUTS)return 0;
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
/* Kept beside the profile, so its format and shared profiles stay the same. */
static int wtEntryPath(char *path,const char *g){
 if(!wtPath(path,g))return 0;
 strcpy(strrchr(path,'.'),".entry");return 1;
}
static int wtLoadEntry(const char *g){
 char path[MAX_PATH];int col=0;
 if(!wtEntryPath(path,g))return 0;
 FILE *f=fopen(path,"r");if(!f)return 0;
 if(fscanf(f,"SDX-Entry-1 %d",&col)!=1||col<1||col>255)col=0;
 fclose(f);return col;
}
static int wtSaveEntry(const char *g,int ix){
 char path[MAX_PATH];
 if(!wtHasSibling(ix))return 1;
 int col=wtCollection(ix);
 if(!col||!wtEntryPath(path,g))return 0;
 FILE *f=fopen(path,"w");if(!f)return 0;
 int ok=fprintf(f,"SDX-Entry-1 %d\n",col)>0;
 return fclose(f)==0&&ok;
}
/* Swap a wheel's first entry for the one saved in Wheel setup. */
static int wtPrefer(int ix){
 if(ix<0||!wtHasSibling(ix))return ix;
 char g[33];wtDeviceGuid(ix,g);int col=wtLoadEntry(g);
 if(!col||wtCollection(ix)==col)return ix;
 for(int j=0;j<SDL_NumJoysticks();j++)if(wtSibling(ix,j)&&wtCollection(j)==col)return j;
 return ix;
}
enum { WT_SLOTS=3 };
typedef struct { int selected,mask;WTProfile slot[WT_SLOTS]; } WTBank;
static int wtReadSlot(FILE *f,WTProfile *t,int version){
 wtDefaults(t,29);
 if(fscanf(f,"%d %d %d %d %d %d %d %d %d %d %d %d",
    &t->steer,&t->mid,&t->left,&t->right,&t->gas,&t->idle,&t->full,&t->brake,&t->free,&t->down,&t->seat,&t->gain)!=12)return 0;
 for(int k=0;k<WT_KEYS;k++)if(fscanf(f,"%d",&t->keys[k])!=1)return 0;
 if(version<6&&wtHasPOV(t))return 0;
 if(version>=2&&fscanf(f,"%d %d",&t->lever[0],&t->lever[1])!=2)return 0;
 if(version>=4){
   if(fscanf(f,"%d%d%d%d%d%32s%32s",&t->range,&t->steerDead,&t->pedalDead,&t->spring,&t->damper,t->pedals,t->shifter)!=7)return 0;
   if(!strcmp(t->pedals,"-"))*t->pedals=0;
   if(!strcmp(t->shifter,"-"))*t->shifter=0;
 }
 if(version>=5){
  for(int i=0;i<6;i++)if(fscanf(f,"%d",&t->gate[i])!=1)return 0;
 }else memset(t->gate,0,sizeof t->gate);
 *t->box=0;memset(t->boxKey,0,sizeof t->boxKey);
 if(version>=7){
   if(fscanf(f,"%32s",t->box)!=1)return 0;
   if(!strcmp(t->box,"-"))*t->box=0;
   for(int k=0;k<WT_KEYS;k++)if(fscanf(f,"%d",&t->boxKey[k])!=1)return 0;
 }
 if(version>=8&&fscanf(f,"%5d",&t->t300Arc)!=1)return 0;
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
 else ok=ok&&(!strcmp(format,"SDX-Wheel-3")||!strcmp(format,"SDX-Wheel-4")||!strcmp(format,"SDX-Wheel-5")||!strcmp(format,"SDX-Wheel-6")||!strcmp(format,"SDX-Wheel-7")||!strcmp(format,"SDX-Wheel-8"))&&fscanf(f,"%d %d",&b.selected,&b.mask)==2&&
    (unsigned)b.selected<WT_SLOTS&&(unsigned)b.mask<(1u<<WT_SLOTS)&&(b.mask&(1<<b.selected));
 for(int i=0;ok&&i<WT_SLOTS;i++)if(b.mask&(1<<i))ok=wtReadSlot(f,&b.slot[i],legacy?1:format[10]-'0');
 fclose(f);
 if(!ok)return 0;
 for(int i=0;i<WT_SLOTS;i++)if((b.mask&(1<<i))&&!strcmp(b.slot[i].box,g))return 0;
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
 if((unsigned)selected>=WT_SLOTS||!wtValid(p,WT_AXES)||!wtPath(path,g)||!strcmp(g,p->box))return 0;
 WTBank b;
 if(!wtReadBank(g,&b)&&GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES)return 0;
 b.selected=selected;b.mask|=1<<selected;b.slot[selected]=*p;
 snprintf(tmp,sizeof tmp,"%s.%lu.tmp",path,GetCurrentProcessId());
 FILE *f=fopen(tmp,"w");if(!f)return 0;
 int version=5;
 for(int i=0;i<WT_SLOTS;i++)if((b.mask&(1<<i))&&wtHasPOV(&b.slot[i]))version=6;
 for(int i=0;i<WT_SLOTS;i++)if((b.mask&(1<<i))&&*b.slot[i].box)version=7;
 for(int i=0;i<WT_SLOTS;i++)if((b.mask&(1<<i))&&b.slot[i].t300Arc)version=8;
 fprintf(f,"SDX-Wheel-%d %d %d\n",version,b.selected,b.mask);
 for(int i=0;i<WT_SLOTS;i++)if(b.mask&(1<<i)){
   const WTProfile *v=&b.slot[i];
   wtWriteSlot(f,v);
   if(version>=7){
     fprintf(f,"%s",*v->box?v->box:"-");
     for(int k=0;k<WT_KEYS;k++)fprintf(f," %d",v->boxKey[k]);
     fputc('\n',f);
     if(version>=8)fprintf(f,"%d\n",v->t300Arc);
   }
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
 int scale=p->t300Arc?270:p->range,span=p->t300Arc?p->t300Arc:100;
 int r=p->mid+(p->right-p->mid)*scale/span;
 int l=p->mid+(p->left-p->mid)*scale/span;
 return wtScale(raw,p->mid,r,p->steerDead)-wtScale(raw,p->mid,l,p->steerDead);
}
static int wtPedal(const WTProfile *p,int which,int raw){
 return which?wtScale(raw,p->free,p->down,p->pedalDead):wtScale(raw,p->idle,p->full,p->pedalDead);
}
/* Keep SDX profiles compatible. The first nine slots can be rebound in W.
   Extra Xbox buttons are available only when no explicit binding uses them. */
enum { WT_X=WT_KEYS,WT_LS,WT_RS,WT_LEFT,WT_RIGHT,WT_LAYOUT };
static const SDL_GameControllerButton wtXboxActions[WT_LAYOUT]={
 SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,
 SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
 SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
 SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_LEFTSTICK,SDL_CONTROLLER_BUTTON_RIGHTSTICK,
 SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT
};
static int wtClaimed(const int *keys,int n,int key){
 for(int i=0;i<n;i++)if(keys[i]==key)return 1;
 return 0;
}
static int wtButtonIndex(SDL_GameControllerButtonBind b){
 if(b.bindType==SDL_CONTROLLER_BINDTYPE_BUTTON&&(unsigned)b.value.button<WT_BUTTONS)return b.value.button;
 if(b.bindType==SDL_CONTROLLER_BINDTYPE_HAT&&(unsigned)b.value.hat.hat<WT_HATS)
  for(int d=0;d<4;d++)if(b.value.hat.hat_mask==(1<<d))return WT_BUTTONS+4*b.value.hat.hat+d;
 return -1; /* No axes, combined directions or undocumented numbering. */
}
/* Capture SDL's own mapping before our calibrated mapping replaces it.
   Reopening setup must never treat a user's remap as factory defaults. */
static void wtNativeButtons(int ix,int *keys){
 static struct {char guid[33];int keys[WT_LAYOUT];} cache[8];
 static unsigned next;
 char g[33];wtDeviceGuid(ix,g);
 for(int j=0;j<8;j++)if(!strcmp(g,cache[j].guid)){
  memcpy(keys,cache[j].keys,sizeof cache[j].keys);return;
 }
 if(!SDL_IsGameController(ix))return;
 SDL_GameController *pad=SDL_GameControllerOpen(ix);if(!pad)return;
 const char *name=SDL_GameControllerName(pad);
 if(!name||strcmp(name,"SDX calibrated wheel")){
  for(int i=0;i<WT_LAYOUT;i++)keys[i]=wtButtonIndex(SDL_GameControllerGetBindForButton(pad,wtXboxActions[i]));
  unsigned j=next++%8;memcpy(cache[j].guid,g,sizeof g);
  memcpy(cache[j].keys,keys,sizeof cache[j].keys);
 }
 SDL_GameControllerClose(pad);
}
static int wtXboxLayout(int ix,int *keys){
 for(int i=0;i<WT_LAYOUT;i++)keys[i]=-1;
 if(ix<0||ix>=SDL_NumJoysticks())return 0;
 int model=wtModel(ix),pid=SDL_JoystickGetDeviceProduct(ix);
 int kd3=model==WT_KD3&&pid==0x7130&&SDL_JoystickGetDeviceVendor(ix)==0x10f5;
 static const int t300[]={7,2,4,3,1,0,6,-1,-1};
 static const int logi[]={9,0,2,3,4,5,8,7,6};
 /* KD3 PC: Menu, A, B, Y, right/left paddles, View, LB/RB. */
 static const int kd[]={19,0,1,3,5,4,17,6,7};
 const int *preset=NULL;
 if(kd3)preset=kd;
 else if(model==300&&(pid==0xb66e||pid==0xb66f||pid==0xb66d))preset=t300;
 else if((model==29||model==920||model==923||model==WT_RS50)&&wtCanForce(ix))preset=logi;
 SDL_Joystick *js=SDL_JoystickOpen(ix);if(!js)return 0;
 if(kd3&&SDL_JoystickNumButtons(js)!=124){SDL_JoystickClose(js);return 0;}
 if(preset){
  for(int i=0;i<WT_KEYS;i++)if(!wtKeyPresent(js,preset[i])){SDL_JoystickClose(js);return 0;}
  memcpy(keys,preset,WT_KEYS*sizeof(int));
 }
 if(kd3)keys[WT_X]=2;
 else{
  int native[WT_LAYOUT];for(int i=0;i<WT_LAYOUT;i++)native[i]=-1;
  wtNativeButtons(ix,native);
  for(int i=0;i<WT_LAYOUT;i++){
   /* A wheel POV takes priority over SDL's generic virtual-pad directions. */
   if(i>=WT_LEFT&&SDL_JoystickNumHats(js)>0)continue;
   int key=native[i];
   if(keys[i]<0&&key>=0&&wtKeyPresent(js,key)&&!wtClaimed(keys,WT_LAYOUT,key))keys[i]=key;
  }
 }
 SDL_JoystickClose(js);
 for(int i=0;i<WT_KEYS;i++)if(keys[i]>=0)return 1;
 return 0;
}
static int wtInstall(const char *g,const WTProfile *p){
 /* GameController events supply the buttons. The calibrated analog path
    reads raw axes, including axes that SDL would otherwise treat as sticks. */
 char map[640];
 if(!wtGuidOK(g)||!strcmp(p->pedals,g)||!strcmp(p->shifter,g)||!strcmp(p->box,g)||!wtValid(p,WT_AXES))return 0;
 int n=snprintf(map,sizeof map,"%s,SDX calibrated wheel,leftx:a%d%s,",
     g,p->steer,p->left>p->right?"~":"");
 if(!*p->pedals)n+=snprintf(map+n,sizeof map-n,"righttrigger:a%d%s,lefttrigger:a%d%s,",
    p->gas,p->full<p->idle?"~":"",p->brake,p->down<p->free?"~":"");
 int selected=-1;
 for(int ix=0;ix<SDL_NumJoysticks();ix++)if(wtMatch(ix,g)){
  if(wtCRP(ix))return 0;
  if(selected<0)selected=wtPrefer(ix);
 }
 int layout[WT_LAYOUT];wtXboxLayout(selected,layout);
 memcpy(layout,p->keys,sizeof p->keys);
 for(int i=WT_X;i<WT_LAYOUT;i++)if(layout[i]>=0&&wtClaimed(layout,i,layout[i]))layout[i]=-1;
 /* Keep wheel paddles on up/down and restore free hat directions in menus. */
 const int slots[]={4,WT_RIGHT,5,WT_LEFT};
 for(int d=0;d<4;d++)if(layout[slots[d]]<0&&!wtClaimed(layout,WT_LAYOUT,WT_BUTTONS+d))
  layout[slots[d]]=WT_BUTTONS+d;
 for(int i=0;i<WT_LAYOUT;i++){
  int key=layout[i];if(key<0)continue;
  const char *name=SDL_GameControllerGetStringForButton(wtXboxActions[i]);
  if(!name||n<0||n>=(int)sizeof map)return 0;
  if(key<WT_BUTTONS)n+=snprintf(map+n,sizeof map-n,"%s:b%d,",name,key);
  else n+=snprintf(map+n,sizeof map-n,"%s:h%d.%d,",name,(key-WT_BUTTONS)/4,1<<((key-WT_BUTTONS)%4));
 }
 if(n<0||n>=(int)sizeof map||SDL_GameControllerAddMapping(map)<0)return 0;
 wt=*p;
 if(wt.t300Arc&&(selected<0||wtModel(selected)!=300))wt.t300Arc=0;
 wtEntry=wtLoadEntry(g);
 if(!wtCanForce(selected))wt.gain=0;
 /* Several entries and none chosen yet: steer, but send no forces. */
 if(!wtChosenEntry(selected))wt.gain=0;
 if(wtModel(selected)==WT_KD3&&(wt.steer!=0||wt.right<=wt.left))wt.gain=0;
 if(wtLimitedX(wtModel(selected))&&(wt.gain!=5||wt.steer!=0||wt.right<=wt.left))wt.gain=0;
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
/* Paddle bindings occupy SDL's D-pad up/down. In menus only, restore
   the free directions on hat 0 without generating gameplay shifts.
   A direction already assigned to any action belongs to SDL alone. */
static int wtFreePOV(int v){
 if(v!=SDL_HAT_UP&&v!=SDL_HAT_DOWN)return 0;
 if(wt.keys[v==SDL_HAT_UP?4:5]<0)return 0;
 int key=WT_BUTTONS+(v==SDL_HAT_UP?0:2);
 for(int k=0;k<WT_KEYS;k++)if(wt.keys[k]==key)return 0;
 return v==SDL_HAT_UP?-1:1;
}
static int wtMenuPOV(const SDL_Event *e){
 if(!wtActive||e->type!=SDL_JOYHATMOTION||e->jhat.hat)return 0;
 if(!wtPad(SDL_GameControllerFromInstanceID(e->jhat.which)))return 0;
 return wtFreePOV(e->jhat.value);
}
static int wtCabinetPOV(SDL_GameController *p,int menu){
 if(!menu||!wtPad(p))return 0;
 SDL_Joystick *js=SDL_GameControllerGetJoystick(p);
 return SDL_JoystickNumHats(js)>0?wtFreePOV(SDL_JoystickGetHat(js,0)):0;
}
/* An auxiliary button box supplements the wheel. No extra player,
   steering axis or output device. Bind by GUID, route by live instance. */
static SDL_Joystick *wtBox;
static SDL_JoystickID wtBoxOwner=-1;
static int wtBoxArmed;
static unsigned wtBoxHats;
static const int wtBoxButtons[WT_KEYS]={
 SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,
 SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
 SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER
};
static void wtBoxClose(void){
 if(wtBox)SDL_JoystickClose(wtBox);
 wtBox=NULL;wtBoxOwner=-1;wtBoxArmed=0;wtBoxHats=0;
}
static int wtBoxRaw(int key){
 if(!wtBox||key<0||!wtKeyPresent(wtBox,key))return 0;
 if(key<WT_BUTTONS)return SDL_JoystickGetButton(wtBox,key);
 return SDL_JoystickGetHat(wtBox,(key-WT_BUTTONS)/4)==(1<<((key-WT_BUTTONS)%4));
}
static void wtBoxRefresh(SDL_GameController *p){
 wtBoxClose();
 if(!wtActive||!*wt.box||!wtPad(p)||!SDL_GameControllerGetAttached(p))return;
 SDL_Joystick *owner=SDL_GameControllerGetJoystick(p);
 wtBox=wtOpenGuid(wt.box);
 if(!wtBox||wtBox==owner){wtBoxClose();return;}
 wtBoxOwner=SDL_JoystickInstanceID(owner);
 for(int k=0;k<WT_KEYS;k++)if(wtBoxRaw(wt.boxKey[k]-1))return;
 wtBoxArmed=1;
}
static int wtLogicalButton(SDL_GameController *p,int button){
 if(SDL_GameControllerGetButton(p,button))return 1;
 if(!wtBoxArmed||!wtBox||!wtPad(p)||!SDL_JoystickGetAttached(wtBox)||
    SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p))!=wtBoxOwner)return 0;
 for(int k=0;k<WT_KEYS;k++)if(wtBoxButtons[k]==button)return wtBoxRaw(wt.boxKey[k]-1);
 return 0;
}
/* Convert only in our own event loop. Never inject system keystrokes. */
static int wtBoxEvent(SDL_Event *e){
 if(!wtBox)return 0;
 SDL_JoystickID id=SDL_JoystickInstanceID(wtBox);
 if(e->type==SDL_CONTROLLERAXISMOTION)return e->caxis.which==id;
 if(e->type==SDL_CONTROLLERBUTTONDOWN||e->type==SDL_CONTROLLERBUTTONUP)return e->cbutton.which==id;
 int key=-1;
 if(e->type==SDL_JOYHATMOTION&&e->jhat.which==id){
   int h=e->jhat.hat,val=e->jhat.value;
   if(h>=WT_HATS)return 1;
   if(!val)wtBoxHats&=~(1u<<h);
   else if(!(wtBoxHats&(1u<<h))){
    for(int j=0;j<4;j++)if(val==(1<<j))key=WT_BUTTONS+h*4+j;
    wtBoxHats|=1u<<h;
   }
 }else if((e->type==SDL_JOYBUTTONDOWN||e->type==SDL_JOYBUTTONUP)&&e->jbutton.which==id){
   if(e->type==SDL_JOYBUTTONDOWN&&e->jbutton.button<WT_BUTTONS)key=e->jbutton.button;
 }else return 0;
 if(!SDL_JoystickGetAttached(wtBox)||!SDL_GameControllerFromInstanceID(wtBoxOwner))return 1;
 if(!wtBoxArmed){
   for(int k=0;k<WT_KEYS;k++)if(wtBoxRaw(wt.boxKey[k]-1))return 1;
   wtBoxArmed=1;return 1;
 }
 if(key>=0)for(int k=0;k<WT_KEYS;k++)if(wt.boxKey[k]==key+1){
   Uint32 at=e->common.timestamp;
   SDL_zero(*e);e->type=SDL_CONTROLLERBUTTONDOWN;e->cbutton.timestamp=at;
   e->cbutton.which=wtBoxOwner;e->cbutton.button=wtBoxButtons[k];e->cbutton.state=SDL_PRESSED;
   return 0;
 }
 return 1;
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
/* Local preference, never a motor enable. Keep it outside shared calibration
   files. Bind to the profile selected at launch, even if Setup runs again. */
static int wtProfileSlot=-1;
static int wtRacePath(char path[MAX_PATH],int model){
 if(!wtActive||(unsigned)wtProfileSlot>=WT_SLOTS||model<=WT_GENERIC||wtLimitedX(model)||
    !wtPath(path,wtGuid))return 0;
 sprintf(strrchr(path,'.'),".race%d",wtProfileSlot+1);
 return 1;
}
static int wtReadRace(int model){
 char path[MAX_PATH],line[128],exact[128];
 if(!wtRacePath(path,model))return -1;
 FILE *f=fopen(path,"rb");if(!f)return -1;
 size_t n=fread(line,1,sizeof line,f);
 int ok=!ferror(f)&&n<sizeof line;fclose(f);
 if(!ok)return -1;
 for(int cap=0;cap<=100;cap+=5){
  int size=snprintf(exact,sizeof exact,"SDX-Race-1 %s %d %d %d %d\n",wtGuid,wtProfileSlot,wtEntry,model,cap);
  if(size==(int)n&&!memcmp(line,exact,n))return cap;
 }
 return -1;
}
static int wtWriteRace(int model,int cap){
 char path[MAX_PATH],tmp[MAX_PATH];
 if(cap<0||cap>100||cap%5||!wtRacePath(path,model))return 0;
 snprintf(tmp,sizeof tmp,"%s.%lu.tmp",path,GetCurrentProcessId());
 FILE *f=fopen(tmp,"wb");if(!f)return 0;
 int ok=fprintf(f,"SDX-Race-1 %s %d %d %d %d\n",wtGuid,wtProfileSlot,wtEntry,model,cap)>0;
 if(fclose(f))ok=0;
 if(ok&&MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 1;
 DeleteFileA(tmp);return 0;
}
static void wtFromLauncher(void){
 char g[40]={0};WTBank b;
 if(GetEnvironmentVariableA("OR2_WHEEL_GUID",g,sizeof g)!=32||!wtReadBank(g,&b))return;
 wtProfileSlot=b.selected;
 WTProfile p=b.slot[b.selected];
 if(wtInstall(g,&p))fprintf(stderr,"[wheel] profile loaded, preferred split seat %d, output limit %d%%\n",p.seat+1,wt.gain);
}
#endif
