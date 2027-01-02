/* OutRun settings. UI works on draft, commit on Apply. */
enum { OR_TEST=9, OR_SERVICE, OR_KEYS };
enum { OR_RS_UP=34, OR_RS_DOWN };
enum { PAD_PREV=8, PAD_NEXT, PAD_COUNT };
/* Output is independent of the physics / arcade source. The all-zero
   encoding keeps old profiles on the Wheel Test 07 signal path. */
enum {WT_CLASSIC,WT_ENHANCED,WT_DIRECT};
typedef struct {int method,minimum,rotation,centre,boost,returnGain,curve,adaptive,damping,stop;} WTControl;
/* Keep legacy zero as 100%. The order in the menu is 50 to 200. */
static int wtReturnPercent(WTControl p){
 return 50+25*((p.returnGain+2)%7);
}
static int wtKD3Only,wtSharedMethod;
/* The forced KD3 backend is local to this session. Keep the saved choice
   available to other wheels even when applying unrelated menu edits. */
static WTControl wtForDisk(WTControl out){
 if(wtKD3Only)out.method=wtSharedMethod;
 return out;
}
static int wtMethodFor(int model,int method){
 return model==WT_KD3||wtLimitedX(model)?WT_DIRECT:method;
}
static int wtNewMethod(int model){
 switch(model){
 case 25:case 27:case 29:case 920:case 923:case WT_DFGT:case WT_RS50:
 case 150:case 248:case 300:case WT_TMX:case WT_TSPC:case WT_R3:return WT_ENHANCED;
 case WT_KD3:case WT_LINK:case WT_EVO_MAX:return WT_DIRECT;
 default:return WT_CLASSIC;
 }
}
/* Rotation stores a preset index or a measured full arc in degrees.
   Keep the old word for legacy settings. The extended encoding fits a
   signed LONG, including in the shared split-screen control block. */
static int wtOptionsOK(WTControl p){
 return (unsigned)p.method<=2&&(unsigned)p.minimum<=7&&
  ((unsigned)p.rotation<=8||(p.rotation>=180&&p.rotation<=1440))&&
  (unsigned)p.centre<=3&&(unsigned)p.boost<=4&&(unsigned)p.returnGain<=6&&
  (unsigned)p.curve<=3&&(unsigned)p.adaptive<=1&&(unsigned)p.damping<=3&&(unsigned)p.stop<=3;
}
static int wtPack(WTControl p){
 if(!wtOptionsOK(p))return 0;
 if(p.rotation<=8&&!(p.curve|p.adaptive|p.damping|p.stop))
  return p.method|(p.minimum<<4)|(p.rotation<<8)|(p.centre<<12)|(p.boost<<16)|(p.returnGain<<20);
 int v=((p.rotation*3+p.method)*5+p.boost)*7+p.returnGain;
 return 0x40000000|(v<<12)|(p.centre<<10)|(p.minimum<<7)|(p.curve<<5)|(p.adaptive<<4)|(p.damping<<2)|p.stop;
}
static WTControl wtUnpack(int value){
 WTControl p={0};
 if(value<0)return p;
 if(value&0x40000000){
  int v=(value&0x3fffffff)>>12;
  p.returnGain=v%7;v/=7;p.boost=v%5;v/=5;p.method=v%3;p.rotation=v/3;
  p.centre=(value>>10)&3;p.minimum=(value>>7)&7;p.curve=(value>>5)&3;
  p.adaptive=(value>>4)&1;p.damping=(value>>2)&3;p.stop=value&3;
 }else p=(WTControl){value&15,(value>>4)&15,(value>>8)&15,(value>>12)&15,(value>>16)&15,(value>>20)&15};
 return wtOptionsOK(p)&&wtPack(p)==value?p:(WTControl){0};
}
static int wtParseOutput(const char *s,WTControl *out){
 size_t n=strspn(s,"0123456789");
 if(!n||n>10||s[n+strspn(s+n," \t\r\n")]||(n==10&&strncmp(s,"2147483647",10)>0))return 0;
 int v=atoi(s);WTControl parsed=wtUnpack(v);
 if(wtPack(parsed)!=v)return 0;
 *out=parsed;return 1;
}
static const int wtArcs[]={0,180,270,360,540,720,900,1080,1440};
static int wtDegrees(int model,WTControl p){
 return p.rotation>=180?p.rotation:(unsigned)(p.rotation-1)<8?wtArcs[p.rotation]:model==300?1080:900;
}
static int wtNextArc(int arc,int d){
 if(arc<=8)return (arc+9+d)%9;
 if(d>0){for(int i=1;i<=8;i++)if(wtArcs[i]>arc)return i;}
 else for(int i=8;i;i--)if(wtArcs[i]<arc)return i;
 return 0;
}
/* Use the calibrated physical axis, before gameplay dead zone and range.
   Both samples must be near a quarter turn on opposite sides. */
static float wtRawTravel(const WTProfile *p,int raw){
 int delta=raw-p->mid,span=delta*(double)(p->right-p->mid)>0?p->right-p->mid:p->mid-p->left;
 return span?delta/(float)span:0;
}
static int wtMeasureArc(float left,float right){
 if(!isfinite(left)||!isfinite(right)||left>-.12f||right<.12f||left< -1.02f||right>1.02f||
    fabsf(left+right)>.10f*(right-left))return 0;
 float arc=360.f/(right-left);
 if(arc<176||arc>1500)return 0;
 for(int i=1;i<=8;i++)if(fabsf(arc-wtArcs[i])<=.035f*wtArcs[i])return i;
 return (int)lroundf(arc/5)*5;
}
static int wtMinimum(int model,WTControl p){
 /* Percent of the selected limit. No automatic boost on direct-drive hardware. */
 if(p.minimum)return (p.minimum-1)*5;
 if(model==29||model==920||model==923||model==25||model==27)return 15;
 return model==300||model==150||model==248||model==WT_TSPC?5:0;
}
typedef struct {
 int resolution,bloom,sun,aa,af,stick,dead;
 int keys[OR_KEYS],pad[PAD_COUNT];
 int force,vibration,shared,crt,intensity;
 int reflect;
 int freeplay,level,bonus,region,autoskip,sensitivity,ramp,display,music,motor,effects;
 int advanced[4]; /* SSR, light-space depth, TAA, scRGB */
 int refresh; /* 0 = original, 1 = interpolated race display */
 int style,fx[12]; /* 10: car shadow opacity, 11: edge softness */
 int voices,haptic[5]; /* gear, drift, impact, surface, triggers */
 int detail[6]; /* draw range, LOD, depth precision, cutout AA, particles, edge blur */
 int lens[3];
 int chrono[3]; /* retain PB, ghost opacity, split notices */
 int skid,crashVolume; /* percentages of effects bus */
 int vsync;
 int wheel; /* wheel forces: 0 physics, 1 the game's own, 2 both */
 int ffbTune; /* 0 Auto, 1 Classic, 2 Centre, 3 Road, 4 Both */
 WTControl output;
 int courses,attractAudio,tyreFeel; /* 0 retains Wheel Test 09 */
 int trim[3]; /* centre, bend, surface: signed 10% steps relative to stock */
 /* Store transparency so a zero-filled legacy profile stays fully visible. */
 int hudWide,hudFade,hideClock,rawVoice;
} ORSettings;
enum {HOME,VIDEO,KEYS,PAD,QUIT_GAME,RELOAD,FEEDBACK,TUBE,RADIO,ARCADE,MIXER,RECORDS,COAST,ADVANCED,PERFORMANCE,DETAIL,RESCUE,LENS,TIME_TRIAL,WHEEL_LAB,WHEEL_COMPARE,INPUT_TEST,INPUT_CAL,WHEEL_TUNE,WHEEL_GUIDE,WHEEL_GRAPH,WHEEL_RISK,WHEEL_BASIC};
static const int widths[]={1280,1600,1920,2560,3200,3840,2560,3440,3840,3840,5120,5120,7680};
static const int heights[]={720,900,1080,1440,1800,2160,1080,1440,1600,1080,1440,2160,1440};
enum {RES_COUNT=sizeof widths/sizeof *widths};
int or2_cube=512;
static int activeReflection;


enum { ARCADE_MUSIC=90, ARCADE_ENGINE=135, ENGINE_MAX=200, CRASH_MAX=200 };
static const ORSettings defaults={5,10,10,1,4,0,14,
 {SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_C,SDL_SCANCODE_RETURN,SDL_SCANCODE_Z,SDL_SCANCODE_X,SDL_SCANCODE_V,SDL_SCANCODE_T,SDL_SCANCODE_S},
 {32,33,SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
  SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},6,7,0,0,10,2, 1,2,0,1,1,100,10,0,ARCADE_MUSIC,ARCADE_ENGINE,100,{0,0,0,0},0,2,{2,2,2,2,2,1,2,2,2,2,2,2},100,{7,6,9,5,5},{0,0,0,0,0},{0,0,0},{1,6,1},100,100,1,0,0,{0}};
static void coastPreset(ORSettings *v,int p){
 static const int values[4][12]={{0,0,0,0,0,0,0,0,0,0,2,0},{1,1,1,1,0,1,1,1,1,1,2,1},{2,2,2,2,2,1,2,2,2,2,2,2},{2,2,2,2,3,1,2,3,2,2,2,2}};
 v->style=p;memcpy(v->fx,values[p],sizeof v->fx);
}
static int coastValid(const ORSettings *v){
 if((unsigned)v->style>3)return 0;
 for(int i=0;i<12;i++)if((unsigned)v->fx[i]>3)return 0;
 return 1;
}
static ORSettings current,draft;
static int wtMethodSaved;
// Preserve older INI files. The race renderer prioritizes temporal, then SMAA,
// then the output FXAA pass. Keep the two settings pages in sync.
static int dlStatus(void);
static int raceAA(const ORSettings *o){
 return o->advanced[2]?4+o->advanced[2]:o->fx[5]?1+o->fx[5]:o->aa;
}
static const wchar_t *aaName(const ORSettings *o){
 static const wchar_t *names[]={L"Off",L"FXAA",L"SMAA 1x",L"SMAA Ultra",L"NVIDIA DLAA",L"TAA Light",L"TAA Balanced",L"TAA Strong"};
 return raceAA(o)==4&&(split_id||dlStatus()<0)?L"DLAA (off)":names[raceAA(o)];
}
static const wchar_t *aaHint(void){
 if(raceAA(&draft)==4)return split_id?L"Single player only  /  SMAA Ultra in split":dlStatus()<0?L"DLAA off  /  Check Local\\DLAA bridge  /  SMAA Ultra":L"GeForce RTX  /  Native resolution";
 return raceAA(&draft)==3?L"Color edges   /   No frame history":L"Race AA   /   Applied on resume";
}
static void selectAA(int mode){
 draft.advanced[2]=mode>4?mode-4:0;
 draft.fx[5]=mode==4?3:mode==3?2:mode>=2;
 draft.aa=mode!=0;
}
static int page,row,orListen,activeRes,saveError;
int arcade_free,arcade_level;
/* Read the game's own operator assignments unless explicitly overridden.
   The 15-course option is local to solo selection, never linked cabinets. */
unsigned or2_operator_value(unsigned native,int sound){
 if(split_id)return native;
 if(sound)return current.attractAudio?(unsigned)(current.attractAudio==2):native;
 return current.courses?2u:native;
}
static int bootRegion,bootDisplay,bootBoard;
/* The game only starts its wheel boards while it boots. */
static int wheelPending(void){return current.wheel&&!bootBoard;}
int arcade_timer(int ticks){
 if(ticks<=0||!current.bonus)return ticks;
 int t=ticks+current.bonus*60;
 return t<600?600:t;
}
static int pending(void){return wheelPending()||arcade_free!=current.freeplay||bootRegion!=current.region||bootDisplay!=current.display||activeRes!=current.resolution||activeReflection!=current.reflect;}
static char cfg[MAX_PATH+80];
int or2_w=3840,or2_h=2160,or2_display_w=3840,or2_display_h=2160,or2_af=16;
float or2_bloom=1,or2_sun=1;
static int valid_settings(const ORSettings *o){
 if(!wtOptionsOK(o->output))return 0;
 for(int i=0;i<3;i++)if(o->trim[i]<-10||o->trim[i]>10)return 0;
 if((unsigned)o->hudWide>1||(unsigned)o->hudFade>10||(unsigned)o->hideClock>3||(unsigned)o->rawVoice>1)return 0;
 if((unsigned)o->vsync>1||(unsigned)o->ffbTune>4||(unsigned)o->tyreFeel>4)return 0;
 for(int i=0;i<4;i++)if((unsigned)o->advanced[i]>3)return 0;
 for(int i=0;i<5;i++)if((unsigned)o->haptic[i]>10)return 0;
 if((unsigned)o->crashVolume>CRASH_MAX)return 0;
 if((unsigned)o->voices>100||(unsigned)o->wheel>2)return 0;
 if(!coastValid(o))return 0;
 if((unsigned)o->freeplay>1||(unsigned)o->level>4||o->bonus< -15||o->bonus>30||o->bonus%5||
    (unsigned)o->region>2||(unsigned)o->autoskip>1||o->sensitivity<50||o->sensitivity>150||
    (unsigned)o->ramp>20||(unsigned)o->display>2||(unsigned)o->music>100||
    (unsigned)o->motor>ENGINE_MAX||(unsigned)o->effects>100)return 0;
 if((unsigned)o->resolution>=RES_COUNT||(unsigned)o->reflect>2||(unsigned)o->bloom>15||(unsigned)o->sun>15||
    (unsigned)o->aa>1||(unsigned)o->af>4||(unsigned)o->stick>1||(unsigned)o->dead>40)return 0;
 if((unsigned)o->force>10||(unsigned)o->vibration>10||(unsigned)o->shared>1||
    (unsigned)o->crt>5||(unsigned)o->intensity>10)return 0;
 for(int i=0;i<OR_KEYS;i++){
   if(o->keys[i]<1||o->keys[i]>=SDL_NUM_SCANCODES||o->keys[i]==SDL_SCANCODE_ESCAPE)return 0;
   for(int j=0;j<i;j++)if(o->keys[j]==o->keys[i])return 0;
 }
 for(int i=0;i<PAD_COUNT;i++){
   if((unsigned)o->pad[i]>=SDL_CONTROLLER_BUTTON_MAX && !((i==6||i==7)&&(o->pad[i]==OR_RS_UP||o->pad[i]==OR_RS_DOWN)) && !(i!=4 && (o->pad[i]==32||o->pad[i]==33)))return 0;
   for(int j=0;j<i;j++)if(o->pad[j]==o->pad[i])return 0;
 }
 return 1;
}
/* Shared by the two local cabinets. The engine fader needs eight bits
   so levels above 127% cannot spill into the effects channel. */
static unsigned packLevels(int music,int motor,int effects,int voices){
 return music|(motor<<7)|(effects<<15)|(voices<<22);
}
static void unpackLevels(ORSettings *o,unsigned m){
 o->music=m&127;o->motor=(m>>7)&255;o->effects=(m>>15)&127;o->voices=(m>>22)&127;
}
static void or2_params(void){
 extern void or2_voice_mode(int);
 or2_voice_mode(current.rawVoice);
 extern void or2_mix_levels(int,int,int,int,int,int);
 or2_mix_levels(split_id==2?0:current.music,split_id?current.motor*7/10:current.motor,split_id?current.effects/2:current.effects,split_id?current.voices/2:current.voices,current.skid,current.crashVolume);
 fprintf(stderr,"[arcade] free %d level %d seconds %+d region %d auto %d stick %d keyboard %d display %d mix %d/%d/%d\n",
 current.freeplay,current.level,current.bonus,current.region,current.autoskip,current.sensitivity,current.ramp,current.display,current.music,current.motor,current.effects);
 or2_bloom=current.bloom*.1f;or2_sun=current.sun*.1f;or2_af=1<<current.af;
 fprintf(stderr,"[or2-settings] internal %dx%d next %d bloom %.1f sun %.1f FXAA %d AF %d stick %d dead %d gas key %d pad gas %d\n",or2_w,or2_h,widths[current.resolution],or2_bloom,or2_sun,current.aa,or2_af,current.stick,current.dead,current.keys[2],current.pad[0]);
}
static void radioScan(void);
static int portable_profile_invalid;
void or2_load(void){
 char exe[MAX_PATH+1]={0};GetModuleFileNameA(NULL,exe,MAX_PATH);
 char *last=strrchr(exe,'\\');if(last)*last=0;
 snprintf(cfg,sizeof cfg,"%s\\..\\%s",exe,getenv("OR2_PROBE")&&getenv("OR2_QA_CFG")?"qaMenu\\test.ini":"OutRun.ini");
 split_open();radioScan();current=defaults;wtMethodSaved=0;
 /* Legacy environment setting seeds profiles that have no saved choice. */
 if(getenv("LINDBERGH_VSYNC"))current.vsync=!!env_int("LINDBERGH_VSYNC",1);
 FILE *f=fopen(cfg,"r");
 portable_profile_invalid=!f;
 if(f){
   ORSettings o=current;
   int ok=fscanf(f,"[OutRun]\nresolution=%d\nbloom=%d\nsun=%d\nfxaa=%d\naf=%d\nstick=%d\ndeadzone=%d\nkeyboard=",
      &o.resolution,&o.bloom,&o.sun,&o.aa,&o.af,&o.stick,&o.dead)==7;
   for(int i=0;i<9;i++)ok&=fscanf(f,"%d",&o.keys[i])==1;
   /* Existing profiles can already have T or S assigned. Never displace
      a driving key when adding the two operator switches. */
   for(int i=OR_TEST;i<OR_KEYS;i++){
    int key=defaults.keys[i];
    for(int candidate=SDL_SCANCODE_A;;candidate++){
     int used=0;for(int j=0;j<i;j++)if(o.keys[j]==key)used=1;
     if(!used){o.keys[i]=key;break;}
     key=candidate;
    }
   }
   for(int i=0;i<8;i++)ok&=fscanf(f,i?"%d":"\ncontroller=%d",&o.pad[i])==1;
   int songsRead=fscanf(f,"%d%d",&o.pad[PAD_PREV],&o.pad[PAD_NEXT]);
   if(songsRead==1)ok=0;
   if(songsRead<=0){
     /* Old profiles may already use either shoulder. Preserve every binding. */
     const int spare[]={SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_LEFTSTICK,
       SDL_CONTROLLER_BUTTON_RIGHTSTICK,SDL_CONTROLLER_BUTTON_DPAD_LEFT,
       SDL_CONTROLLER_BUTTON_DPAD_RIGHT,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_Y,
       SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_BACK};
     for(int i=PAD_PREV;i<PAD_COUNT;i++){
       for(unsigned k=0;k<sizeof spare/sizeof *spare;k++){
         int used=0;for(int j=0;j<PAD_COUNT;j++)if(i!=j&&o.pad[i]==o.pad[j])used=1;
         if(!used)break;
         o.pad[i]=spare[k];
       }
     }
   }
   int extra=fscanf(f,"\nforce=%d\nvibration=%d\nshared=%d\ncrt=%d\nintensity=%d",&o.force,&o.vibration,&o.shared,&o.crt,&o.intensity);
   if(extra!=EOF && extra!=5)ok=0;
   /* Accept the removed HUD line from older profiles. */
   int dx=fscanf(f,"\nreflections=%d",&o.reflect);
   if(dx==0)dx=fscanf(f,"hud=%*d\nreflections=%d",&o.reflect);
   if(dx!=EOF && dx!=1)ok=0;
   int arcade=fscanf(f,"\n[Arcade]\nfreeplay=%d\nlevel=%d\nbonus=%d\nregion=%d\nautoskip=%d\nsensitivity=%d\nramp=%d\ndisplay=%d\nmusic=%d\nmotor=%d\neffects=%d",&o.freeplay,&o.level,&o.bonus,&o.region,&o.autoskip,&o.sensitivity,&o.ramp,&o.display,&o.music,&o.motor,&o.effects);
   if(arcade!=EOF&&arcade!=11)ok=0;
   o.voices=o.effects; /* old mixer used the same slider for both */
   char line[160];
   while(fgets(line,sizeof line,f)){
    if(!strncmp(line,"operator_options=",17)){
     int courses,audio;
     if(sscanf(line+17,"%d %d",&courses,&audio)==2&&(unsigned)courses<2&&(unsigned)audio<3){
       o.courses=courses;o.attractAudio=audio;
     }
     continue;
    }
    if(!strncmp(line,"operator_keys=",14)){
     ORSettings candidate=o;
     if(sscanf(line+14,"%d %d",&candidate.keys[OR_TEST],&candidate.keys[OR_SERVICE])==2&&valid_settings(&candidate))o=candidate;
     continue;
    }
    if(!strncmp(line,"ffb_mix=",8)){
     ORSettings candidate=o;char tail;
     if(sscanf(line+8,"%3d %3d %3d %c",candidate.trim,candidate.trim+1,candidate.trim+2,&tail)==3&&valid_settings(&candidate))o=candidate;
     continue;
    }
    if(!strncmp(line,"ffb_output=",11)){
     wtMethodSaved=wtParseOutput(line+11,&o.output);
     continue;
    }
    if(!strncmp(line,"tyre_feel=",10)){
     if(line[10]>='0'&&line[10]<='4'&&!line[11+strspn(line+11," \t\r\n")])o.tyreFeel=line[10]-'0';
     continue;
    }
    if(!strncmp(line,"ffb_tune=",9)){
     if(line[9]>='0'&&line[9]<='4'&&!line[10+strspn(line+10," \t\r\n")])o.ffbTune=line[9]-'0';
     continue;
    }
    if(!strncmp(line,"vsync=",6)){
     if((line[6]=='0'||line[6]=='1')&&line[7+strspn(line+7," \t\r\n")]==0)o.vsync=line[6]-'0';
     continue;
    }
    int hz;if(sscanf(line,"frame_rate=%d",&hz)==1){o.refresh=hz==120;continue;}
    ORSettings t=o;
    if(sscanf(line,"drive_audio=%d %d %d %d %d %d",&t.voices,t.haptic,t.haptic+1,t.haptic+2,t.haptic+3,t.haptic+4)==6){
     if(valid_settings(&t))o=t;
     continue;
    }
    if(!strncmp(line,"race_hud=",9)){
      int a,b,c;char tail;
      if(sscanf(line+9,"%d %d %d %c",&a,&b,&c,&tail)==3&&(unsigned)a<=1&&(unsigned)b<=10&&(unsigned)c<=3){
        o.hudWide=a;o.hudFade=b;o.hideClock=c;
      }
      continue;
    }
    if(!strncmp(line,"voice_original=",15)){
      int raw;char tail;
      if(sscanf(line+15,"%d %c",&raw,&tail)==1&&(unsigned)raw<=1)o.rawVoice=raw;
      continue;
    }
    if(!strncmp(line,"crash_volume=",13)){
     char *end;
     long v=strtol(line+13,&end,10);
     if(end!=line+13&&!end[strspn(end," \t\r\n")]&&v>=0&&v<=CRASH_MAX)o.crashVolume=(int)v;
     continue;
    }
    if(sscanf(line,"tyre_skid=%d",&t.skid)==1){
     if((unsigned)t.skid<=100)o=t;
     continue;
    }
    if(sscanf(line,"wheel=%d",&t.wheel)==1){
     if((unsigned)t.wheel<3)o=t;continue;
    }
    if(sscanf(line,"edge_blur=%d",t.detail+5)==1){
     if((unsigned)t.detail[5]<3)o=t;
     continue;
    }
    int *d=t.detail;
    if(sscanf(line,"chrono=%d %d %d",t.chrono,t.chrono+1,t.chrono+2)==3){
     if((unsigned)t.chrono[0]<2&&(unsigned)t.chrono[1]<=10&&(unsigned)t.chrono[2]<2)o=t;continue;
    }
    if(sscanf(line,"camera=%d %d %d",t.lens,t.lens+1,t.lens+2)==3){
     if((unsigned)t.lens[0]<=10&&(unsigned)t.lens[1]<=10&&(unsigned)t.lens[2]<=10)o=t;continue;
    }
    if(sscanf(line,"scene_detail=%d %d %d %d %d",d,d+1,d+2,d+3,d+4)==5){
     int valid=1;for(int j=0;j<5;j++)if((unsigned)d[j]>(j==1?3u:2u))valid=0;
     if(valid)o=t;continue;
    }
    int *a=t.advanced;
    if(sscanf(line,"advanced=%d %d %d %d",a,a+1,a+2,a+3)==4){
      if((unsigned)(a[0]|a[1]|a[2]|a[3])<=3)o=t;
      continue;
    }
    int count=sscanf(line,"coast=%d %d %d %d %d %d %d %d %d %d %d %d %d",&t.style,t.fx,t.fx+1,t.fx+2,t.fx+3,t.fx+4,t.fx+5,t.fx+6,t.fx+7,t.fx+8,t.fx+9,t.fx+10,t.fx+11);
    if(count==9&&(unsigned)t.style<4)t.fx[8]=t.fx[9]=t.style>1?2:t.style;
    if(count==9||count==11){t.fx[10]=2;t.fx[11]=t.fx[8];}
    if((count==9||count==11||count==13)&&coastValid(&t))o=t;
   }
   fclose(f);if(ok&&valid_settings(&o))current=o;else {
     portable_profile_invalid=1;wtMethodSaved=0;
     fprintf(stderr,"[or2-settings] invalid profile, using defaults\n");
   }
 }
 /* Migrate the retired combined source. Preserve existing device tuning. */
 if(current.wheel==2)current.wheel=0;
 arcade_free=current.freeplay;arcade_level=current.level;bootRegion=current.region;bootDisplay=current.display;
 char code[2]={(char)('0'+bootRegion),0};
 _putenv_s("LINDBERGH_REGION",code);_putenv_s("LINDBERGH_COUNTRY",code);
 activeRes=current.resolution;or2_w=widths[activeRes];or2_h=heights[activeRes];activeReflection=current.reflect;or2_cube=128<<activeReflection;if(split_id){arcade_free=1;activeRes=getenv("OR2_PROBE")&&!getenv("OR2_FULL")?0:9;or2_w=widths[activeRes];or2_h=heights[activeRes];if(split_vertical){or2_w=1920;or2_h=2160;}}
 extern void or2_board_enable(void);
 bootBoard=current.wheel!=0;if(bootBoard)or2_board_enable();
 or2_params();
}
/* Marks the wheel start-up. A mark left by a crash or a hang means the next
   launch leaves the start-up out once. A normal exit clears it. */
static char boardMark[MAX_PATH+100];
static void board_mark_clear(void){DeleteFileA(boardMark);}
int or2_board_guard(int begin){
 if(!begin){board_mark_clear();return 1;}
 snprintf(boardMark,sizeof boardMark,"%s.wheel%d",cfg,split_id);
 if(DeleteFileA(boardMark))return 0;
 FILE *f=fopen(boardMark,"w");if(f)fclose(f);
 atexit(board_mark_clear);
 return 1;
}
static int commit_settings(void){
 char temp[sizeof cfg+24];snprintf(temp,sizeof temp,"%s.%lu.tmp",cfg,GetCurrentProcessId());
 if(!valid_settings(&draft))return 0;
 FILE *f=fopen(temp,"w");if(!f)return 0;
 fprintf(f,"[OutRun]\nresolution=%d\nbloom=%d\nsun=%d\nfxaa=%d\naf=%d\nstick=%d\ndeadzone=%d\nkeyboard=",
 draft.resolution,draft.bloom,draft.sun,draft.aa,draft.af,draft.stick,draft.dead);
 for(int i=0;i<9;i++)fprintf(f,"%d ",draft.keys[i]);
 fprintf(f,"\ncontroller=");
 for(int i=0;i<PAD_COUNT;i++)fprintf(f,"%d ",draft.pad[i]);
 fprintf(f,"\nforce=%d\nvibration=%d\nshared=%d\ncrt=%d\nintensity=%d\n",draft.force,draft.vibration,draft.shared,draft.crt,draft.intensity);
 fprintf(f,"reflections=%d\n",draft.reflect);
 fprintf(f,"\n[Arcade]\nfreeplay=%d\nlevel=%d\nbonus=%d\nregion=%d\nautoskip=%d\nsensitivity=%d\nramp=%d\ndisplay=%d\nmusic=%d\nmotor=%d\neffects=%d\n",draft.freeplay,draft.level,draft.bonus,draft.region,draft.autoskip,draft.sensitivity,draft.ramp,draft.display,draft.music,draft.motor,draft.effects);
 fprintf(f,"\n[Deluxe]\ncoast=%d",draft.style);for(int i=0;i<12;i++)fprintf(f," %d",draft.fx[i]);fprintf(f,"\n");
 fprintf(f,"advanced=%d %d %d %d\n",draft.advanced[0],draft.advanced[1],draft.advanced[2],draft.advanced[3]);
 fprintf(f,"chrono=%d %d %d\n",draft.chrono[0],draft.chrono[1],draft.chrono[2]);
 fprintf(f,"camera=%d %d %d\n",draft.lens[0],draft.lens[1],draft.lens[2]);
 fprintf(f,"operator_options=%d %d\n",draft.courses,draft.attractAudio);
 fprintf(f,"operator_keys=%d %d\n",draft.keys[OR_TEST],draft.keys[OR_SERVICE]);
 fprintf(f,"edge_blur=%d\n",draft.detail[5]);
 fprintf(f,"scene_detail=%d %d %d %d %d\n",draft.detail[0],draft.detail[1],draft.detail[2],draft.detail[3],draft.detail[4]);
 fprintf(f,"drive_audio=%d %d %d %d %d %d\n",draft.voices,draft.haptic[0],draft.haptic[1],draft.haptic[2],draft.haptic[3],draft.haptic[4]);
 fprintf(f,"tyre_skid=%d\ncrash_volume=%d\n",draft.skid,draft.crashVolume);
 fprintf(f,"ffb_mix=%d %d %d\n",draft.trim[0],draft.trim[1],draft.trim[2]);
 WTControl stored=wtForDisk(draft.output);
 int saveMethod=wtMethodSaved||wtPack(stored)||(!wtKD3Only&&
   (page==WHEEL_BASIC||page==WHEEL_LAB||(page==FEEDBACK&&wtActive)));
 if(saveMethod)
  fprintf(f,"ffb_output=%d\n",wtPack(stored));
 fprintf(f,"wheel=%d\nffb_tune=%d\ntyre_feel=%d\n",draft.wheel,draft.ffbTune,draft.tyreFeel);
 fprintf(f,"race_hud=%d %d %d\nvoice_original=%d\n",draft.hudWide,draft.hudFade,draft.hideClock,draft.rawVoice);
 fprintf(f,"frame_rate=%d\nvsync=%d\n",draft.refresh?120:60,draft.vsync);
 int ok=!ferror(f);if(fclose(f)!=0)ok=0;
 if(!ok||!MoveFileExA(temp,cfg,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileA(temp);return 0;}
 wtMethodSaved=!!saveMethod;
 current=draft;or2_params();
 if(pair){
  LONG h=current.force|(current.vibration<<4)|(current.wheel<<28);
  for(int j=0;j<5;j++)h|=current.haptic[j]<<(8+j*4);
  InterlockedExchange(&pair->rumble,h);
  InterlockedExchange(&pair->mix,packLevels(current.music,current.motor,current.effects,current.voices)|(current.rawVoice<<29));
  InterlockedExchange(&pair->wheelMix,(current.trim[0]+10)|((current.trim[1]+10)<<5)|((current.trim[2]+10)<<10));
  InterlockedExchange(&pair->wheelControl,wtPack(current.output));
  InterlockedExchange(&pair->crashVolume,current.crashVolume);
  InterlockedExchange(&pair->tuning,0x10000|current.sensitivity|(current.ramp<<8)|(current.skid<<17)|(current.ffbTune<<24)|(current.tyreFeel<<27));
  LONG details=0x1000;for(int i=0;i<6;i++)details|=current.detail[i]<<(2*i);
  InterlockedExchange(&pair->camera,4096|current.lens[0]|(current.lens[1]<<4)|(current.lens[2]<<8));
  InterlockedExchange(&pair->details,details);
  InterlockedExchange(&pair->syncChoice,1+current.vsync);
  InterlockedExchange(&pair->rate,current.refresh?120:60);
  InterlockedIncrement(&pair->resetStats);
  LONG v=4|current.style;for(int i=0;i<12;i++)v|=current.fx[i]<<(3+i*2);LONG a=current.aa<<8;for(int i=0;i<4;i++)a|=current.advanced[i]<<(2*i);InterlockedExchange(&pair->advanced,a);InterlockedExchange(&pair->styles,v);}
 return 1;
}
static void syncDrive(void){
 if(!pair||!pair->tuning)return;
 LONG h=pair->rumble,m=pair->mix;
 if(pair->camera)for(int j=0;j<3;j++)current.lens[j]=(pair->camera>>(4*j))&15;
 LONG trims=pair->wheelMix;
 for(int i=0;i<3;i++)current.trim[i]=SDL_clamp((trims>>(5*i))&31,0,20)-10;
 current.output=wtUnpack(pair->wheelControl);
 if(wtKD3Only)current.output.method=WT_DIRECT;
 current.force=h&15;current.vibration=(h>>4)&15;current.wheel=(h>>28)&3;
 for(int j=0;j<5;j++)current.haptic[j]=(h>>(8+j*4))&15;
 unpackLevels(&current,m);current.rawVoice=(m>>29)&1;
 current.crashVolume=pair->crashVolume;
 current.sensitivity=pair->tuning&255;current.ramp=(pair->tuning>>8)&255;current.skid=(pair->tuning>>17)&127;current.ffbTune=(pair->tuning>>24)&7;current.tyreFeel=(pair->tuning>>27)&7;
 or2_params();
}
static int pedal(SDL_GameController *p,int i){
 if(!p)return 0;
 /* The launcher maps the wheel to the stock logical actions. Keep its
    calibrated axes and paddle assignments independent of gamepad remaps. */
 int wheel=wtPad(p),v=wheel?defaults.pad[i]:current.pad[i];
 if(v>=32&&wheel)return wtTrigger(p,v!=32);
 if(v==OR_RS_UP||v==OR_RS_DOWN){
   int y=SDL_GameControllerGetAxis(p,SDL_CONTROLLER_AXIS_RIGHTY);
   return (v==OR_RS_UP?-y:y)>16000?32767:0;
 }
 if(v>=32)return SDL_GameControllerGetAxis(p,v==32?SDL_CONTROLLER_AXIS_TRIGGERRIGHT:SDL_CONTROLLER_AXIS_TRIGGERLEFT);
 return wtLogicalButton(p,v)?32767:0;
}


/* Seed a portable install using the native parser, defaults and atomic writer.
   Negative arguments preserve existing graphics settings during migration. */
int portable_check_profile(void){return portable_profile_invalid?4:0;}
int portable_configure(int style,int resolution,int hz){
 if(portable_profile_invalid&&GetFileAttributesA(cfg)!=INVALID_FILE_ATTRIBUTES)return 4;
 if(style< -1||style>3||resolution< -1||resolution>=RES_COUNT||(hz!=-1&&hz!=60&&hz!=120))return 2;
 draft=current;
 if(style>=0)coastPreset(&draft,style);
 if(resolution>=0)draft.resolution=resolution;
 if(hz>0)draft.refresh=hz==120;
 return commit_settings()?0:3;
}
