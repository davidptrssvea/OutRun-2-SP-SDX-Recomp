/* Coastal sunset header, drawn at triple density along with the type. */
static void polyInk(HDC dc,POINT *pt,int n,COLORREF color){
 HBRUSH b=CreateSolidBrush(color);HGDIOBJ last=SelectObject(dc,b),pen=SelectObject(dc,GetStockObject(NULL_PEN));
 Polygon(dc,pt,n);SelectObject(dc,pen);SelectObject(dc,last);DeleteObject(b);
}
static void palm(HDC dc,int x,int y,float scale){
 COLORREF shade=RGB(20,17,60);
 POINT trunk[]={{x,y},{x+3,y},{x+14*scale,y+32*scale},{x+26*scale,y+94*scale},{x+14*scale,y+94*scale},{x+9*scale,y+35*scale}};
 polyInk(dc,trunk,6,shade);
 for(int i=0;i<9;i++){
   float t=i*.61f-4.1f,dx=cosf(t)*(i%2?53:43)*scale,dy=sinf(t)*30*scale;
   for(int j=0;j<12;j++){
    float u=j/12.f,v=(j+1)/12.f;
    float ax=x+u*dx,ay=y+dy*u-12*scale*sinf(u*3.14f);
    float bx=x+v*dx,by=y+dy*v-12*scale*sinf(v*3.14f);
    float frond=(2+9*sinf(v*3.14f))*scale;
    POINT leaf[]={{ax,ay},{bx,by},{bx+dx*.06f,by+frond},{ax,ay+2}};
    polyInk(dc,leaf,4,shade);
   }
 }
}
static void sunset(HDC dc){
 for(int i=0;i<96;i++){
  float t=i/96.f;
  pause_fill(dc,0,i,700,1,RGB(81+170*t,34+63*t,147-42*t));
  int k=i-64;
  if(abs(k)<50&&(i<62||i%8<5)){
   int r=sqrtf(2500-k*k);pause_fill(dc,546-r,i,r*2,1,RGB(255,244-75*t,126-69*t));
  }
 }
 for(int y=96;y<132;y++)pause_fill(dc,0,y,700,1,RGB(27,160-(y-96)*3,209-(y-96)*2));
 for(int i=0;i<16;i++)pause_fill(dc,501+(i*37)%77,97+2*i,9+i*2,1,RGB(255,165,116));
 POINT coast[]={{700,82},{672,86},{641,94},{619,94},{604,99},{700,102}};
 polyInk(dc,coast,6,RGB(69,28,101));palm(dc,621,35,1.08f);palm(dc,678,60,.75f);
 POINT wedge[]={{0,0},{492,0},{404,132},{0,132}};
 polyInk(dc,wedge,4,RGB(18,19,57));
 for(int i=0;i<3;i++){int x=491+10*i;POINT stripe[]={{x,0},{x+7,0},{x-81,132},{x-88,132}};
  polyInk(dc,stripe,4,i==0?RGB(253,56,112):i==1?RGB(255,185,48):RGB(255,247,217));}
 pause_fill(dc,0,131,700,3,RGB(45,227,233));
}
static int canReturn,returnChoice,canRetry,quitRow;
#include "or2_input_lab.h"
/* Configuration is a draft. Only the explicit test button may energize a wheel. */
static struct {WTControl original;int step;float left;const wchar_t *message;} guide;
static int wtHud;
static const wchar_t *wtCurveLabel(int i){
 const wchar_t *names[]={L"Original",L"Gear",L"Belt",L"Linear DD"};return names[i];
}
static void wtGuideExit(int keep){
 wtCompareEnd();
 if(!keep)draft.output=guide.original;
 page=WHEEL_TUNE;row=0;
}
static void wtGuideSample(float travel,int attached,int model){
 if(!attached||!isfinite(travel)){guide.message=L"Connect and calibrate the wheel in the launcher.";return;}
 if(!guide.step){
  if(fabsf(travel)>.05f){guide.message=L"Centre the rim first. Check axis calibration.";return;}
 }else if(guide.step==1){
  if(travel>-.12f||travel< -1.02f){guide.message=L"Turn left 90 degrees and hold.";return;}
  guide.left=travel;
 }else if(guide.step==2){
  int arc=wtMeasureArc(guide.left,travel);
  if(!arc){guide.step=0;guide.message=L"Uneven travel. Return to centre and try again.";return;}
  draft.output.rotation=arc;
  draft.output.curve=wtCurveFor(model);
  draft.output.minimum=1; /* start at zero compensation */
  draft.output.adaptive=0;
 }else return;
 guide.message=NULL;guide.step++;
}
static int wtGuideAxis(int slot,float *travel){
 SDL_LockJoysticks();
 SDL_GameController *p=g_pad[slot];
 int ready=wtPad(p)&&SDL_GameControllerGetAttached(p);
 *travel=ready?wtRawTravel(&wt,SDL_JoystickGetAxis(SDL_GameControllerGetJoystick(p),wt.steer)):0;
 SDL_UnlockJoysticks();
 return ready;
}
/* Session-only force changes use the active binding, never draft settings. */
enum {WT_STEP,WT_RESTORE,WT_SPIKE};
static struct {int slot,model,from,to,origin,kind,profile;Uint32 opened;unsigned binding;} wtRisk;
static int wtSaveFailed,wtStartupPrompt;
static unsigned wtSpikeDraft;
static int wtSpikeAvailable(int slot){
 return wheels[slot].model==WT_R12&&wtPad(g_pad[slot])&&wtBindingAllowed(slot);
}
static void wtSpikeSetup(ORSettings *d){
 d->wheel=FEEL_PHYSICS;d->ffbTune=0;d->force=10;d->vibration=7;
 d->haptic[0]=7;d->haptic[1]=6;d->haptic[2]=9;d->haptic[3]=5;
 d->tyreFeel=3;memset(d->trim,0,sizeof d->trim);
 d->output=(WTControl){.method=WT_ENHANCED,.rotation=1,.centre=2,.boost=4,.curve=3,.damping=3,.stop=2};
}
/* Keep the action list stable during a visit, including a device loss. */
enum {FF_MODE,FF_STRENGTH,FF_CENTRE,FF_CORNER,FF_ROAD,FF_TYRES,FF_IMPACT,FF_DRIVER,FF_ARC,FF_SPIKE,FF_RESET,FF_APPLY,FF_COUNT};
static int wtShowPreset,wtShowDriver,wtShowArc;
static int wtActions(int *items){
 int n=0;
 for(int k=0;k<FF_COUNT;k++){
  if((k==FF_TYRES&&draft.wheel==FEEL_ORIGINAL)||(k==FF_DRIVER&&!wtShowDriver)||(k==FF_ARC&&!wtShowArc)||(k==FF_SPIKE&&!wtShowPreset))continue;
  if(items)items[n]=k;
  n++;
 }
 return n;
}
static int wtAction(int i){
 int items[FF_COUNT],n=wtActions(items);
 return i>=0&&i<n?items[i]:-1;
}
static int wtGraphFromBasic;
static int wtRaiseOK(int slot){
 Wheel *w=&wheels[slot];
 return wt.gain>0&&wt.gain<=20&&w->model>WT_GENERIC&&!wtLimitedX(w->model)&&
        wheelReady(slot)&&!w->pending&&wtPad(g_pad[slot])&&wtPower()&&wtBindingAllowed(slot);
}
static void wtChangeRaceCap(Wheel *w,int cap){
 w->raceLimit=!cap?-1:cap==wt.gain?0:cap;
 w->trace=(WTTrace){0};w->hasTrace=0;
 fprintf(stderr,"[wheel] session race limit %d%% / model %d / startup %d%%\n",wtRaceCap(w),w->model,wt.gain);
}
static void wtRemember(Wheel *w){
 wtSaveFailed=!wtWriteRace(w->model,wtRaceCap(w));
 if(wtSaveFailed)fprintf(stderr,"[wheel] could not save preferred race strength\n");
}
static int wtHighAccepted(const Wheel *w){
 return w->highAccepted&&w->highBinding==w->binding&&w->highProfile==wtProfileSlot&&w->highModel==w->model;
}
static void wtAsk(int slot,int to,int kind,int origin){
 Wheel *w=&wheels[slot];
 wtRisk.profile=wtProfileSlot;wtRisk.slot=slot;wtRisk.model=w->model;wtRisk.binding=w->binding;
 wtRisk.from=wtRaceCap(w);wtRisk.to=to;wtRisk.kind=kind;
 wtRisk.origin=origin;wtRisk.opened=SDL_GetTicks();page=WHEEL_RISK;row=0;
}
/* Call on the game thread while stopped. High output needs session consent.
   Rebinding the same model invalidates any outstanding consent. */
static int wtOffer(int slot,int spike){
 Wheel *w=&wheels[slot];
 if((w->restoreChecked&&!spike)||!wtRaiseOK(slot))return 0;
 w->restoreChecked=1;
 int saved=wtReadRace(w->model);
 if(saved>=0&&saved<wtRaceCap(w))wtChangeRaceCap(w,saved);
 if(spike&&wtRaceCap(w)>wt.gain)wtChangeRaceCap(w,wt.gain);
 int preset=spike&&wtSpikeAvailable(slot);
 int target=preset?70:saved;
 if(target<=wtRaceCap(w))return 0;
 if(target<=30||wtHighAccepted(w)){
  wtChangeRaceCap(w,target);
  if(preset)wtRemember(w);
  return 0;
 }
 wtAsk(slot,target,preset?WT_SPIKE:WT_RESTORE,HOME);
 fprintf(stderr,"[wheel] profile %d / %s %d%% / awaiting confirmation\n",wtProfileSlot+1,preset?"Spike R12":"remembered",target);
 return 1;
}
static void wtTuneControl(int back,int select,int delta){
 if(page==WHEEL_RISK){
  if(!back&&!select)return;
  int slot=pad_slot(driver_id());
  SDL_LockJoysticks();
  Wheel *w=&wheels[slot];
  if(!back&&row==1&&SDL_GetTicks()-wtRisk.opened>=1000&&slot==wtRisk.slot&&
     w->model==wtRisk.model&&w->binding==wtRisk.binding&&wtRaceCap(w)==wtRisk.from&&
     wtRisk.profile==wtProfileSlot&&wtRisk.to>30&&wtRisk.to>wtRisk.from&&wtRisk.to<=100&&!(wtRisk.to%5)&&wtRaiseOK(slot)&&
     ((wtRisk.kind==WT_STEP&&wtRisk.to==wtRisk.from+5)||
      (wtRisk.kind==WT_RESTORE&&wtRisk.to==wtReadRace(w->model))||
      (wtRisk.kind==WT_SPIKE&&wtRisk.to==70&&wtSpikeAvailable(slot)))){
    w->highAccepted=1;w->highBinding=w->binding;w->highProfile=wtProfileSlot;w->highModel=w->model;
    wtChangeRaceCap(w,wtRisk.to);
    if(wtRisk.kind!=WT_RESTORE)wtRemember(w);
  }
  SDL_UnlockJoysticks();
  wtRisk.to=0;page=wtRisk.origin;row=page==WHEEL_TUNE?6:page==WHEEL_BASIC?FF_STRENGTH:0;
  return;
 }
 if(((page==WHEEL_TUNE&&row==6)||(page==WHEEL_BASIC&&row==FF_STRENGTH))&&!back&&(select||delta)){
  int slot=pad_slot(driver_id());
  wheelStop();
  SDL_LockJoysticks();
  Wheel *w=&wheels[slot];int cap=wtRaceCap(w);
  if(delta<0){
    if(cap>=5&&w->model>WT_GENERIC&&!wtLimitedX(w->model)){
     wtChangeRaceCap(w,cap-5);
     if(wtRaiseOK(slot))wtRemember(w);
    }
  }else if(cap<100&&wtRaiseOK(slot)){
    int saved=select&&!delta?wtReadRace(w->model):-1;
    int target=saved>cap?saved:cap+5;
    if(target>30&&!wtHighAccepted(w))wtAsk(slot,target,saved>cap?WT_RESTORE:WT_STEP,page);
    else{
     wtChangeRaceCap(w,target);
     if(saved<=cap)wtRemember(w);
    }
  }
  SDL_UnlockJoysticks();
  return;
 }
 WTControl *o=&draft.output;
 int d=delta?delta:select;
 if(page==WHEEL_BASIC){
  int action=wtAction(row);
  if(!d)return;
  if(action==FF_MODE){
   draft.wheel=draft.wheel==FEEL_ORIGINAL?FEEL_PHYSICS:FEEL_ORIGINAL;
   wtSpikeDraft=0;
  }else if(action>=FF_CENTRE&&action<=FF_ROAD){
   int *v=&draft.trim[action-FF_CENTRE];*v=SDL_clamp(*v+d,-10,10);
  }else if(action==FF_ARC){
   o->rotation=wtNextArc(o->rotation,d);
  }else if(action==FF_IMPACT){
   draft.haptic[2]=SDL_clamp(draft.haptic[2]+d,0,10);
  }else if(action==FF_TYRES){
   draft.tyreFeel=SDL_clamp(draft.tyreFeel+d,0,4);
  }
  return;
 }
 if(page==WHEEL_GRAPH){
  if(back||(select&&row==1)){page=wtGraphFromBasic?WHEEL_BASIC:WHEEL_TUNE;row=5;}
  else if(!row&&d)wtHud=!wtHud;
  return;
 }
 if(page==WHEEL_GUIDE){
  if(back){wtGuideExit(0);return;}
  int slot=pad_slot(driver_id());
  if(guide.step<3){
   if(select){float x;int ok=wtGuideAxis(slot,&x);wtGuideSample(x,ok,wheels[slot].model);}
  }else if(!row&&d){
   wheelStop();o->minimum=SDL_clamp(o->minimum+d,1,7);guide.message=NULL;
  }else if(row==1&&select){
   float x;
   if(!wt.gain||SDL_AtomicGet(&wheelCut)){
    guide.message=wt.gain?L"Output cut for this session.":L"FFB is off. Set a limit with W in the launcher.";return;
   }
   if(!wtGuideAxis(slot,&x)||fabsf(x)<.01f||fabsf(x)>.3f){
    guide.message=L"Hold the rim slightly off centre before testing.";return;
   }
   wtCompareRun(slot,1);
   guide.message=comparison.result[o->method][1]>0?L"Test sent. Keep the lowest setting you can feel.":L"Unavailable. Check limit, spring, focus and F8.";
  }else if(row==2&&select)wtGuideExit(1);
  return;
 }
 if(back||(row==7&&select)){page=WHEEL_LAB;row=12;return;}
 if(row==5&&select){wtGraphFromBasic=0;page=WHEEL_GRAPH;row=0;return;}
 if(!o->method||!d)return;
 if(!row&&select){
  wtCompareBegin();guide.original=*o;guide.step=0;guide.message=NULL;page=WHEEL_GUIDE;row=0;
 }else if(row==1)o->curve=(o->curve+4+d)%4;
 else if(row==2)o->adaptive=!o->adaptive;
 else if(row==3)o->damping=(o->damping+4+d)%4;
 else if(row==4)o->stop=(o->stop+4+d)%4;
}
static WTTrace wtSnapshot(int slot){
 SDL_LockJoysticks();WTTrace copy=wheels[slot].trace;SDL_UnlockJoysticks();return copy;
}
static WTPoint wtHistory(const WTTrace *t,unsigned i){
 if(i>=WT_SAMPLES||i<WT_SAMPLES-t->count)return (WTPoint){0};
 return t->sample[(t->head+i)%WT_SAMPLES];
}
static float wtGraphValue(WTPoint p,int channel){
 return wtClamp((channel==0?p.axis:channel==1?p.centre:p.road)/fmaxf(.01f,.01f*wtRaceCap(&wheels[pad_slot(driver_id())])));
}
static float wtGraphPeak(const WTTrace *t,int *clips){
 float peak=0;*clips=0;
 for(unsigned i=WT_SAMPLES-t->count;i<WT_SAMPLES;i++){
  WTPoint p=wtHistory(t,i);peak=fmaxf(peak,p.peak);*clips+=!!p.limit;
 }
 return peak;
}
static void wtDrawHud(void){
 if(!wtHud||!wtActive||!inRace())return;
 WTTrace t=wtSnapshot(pad_slot(driver_id()));
 if(!t.count)return;
 int w,h;SDL_GL_GetDrawableSize(g_win.win,&w,&h);if(w<1||h<1)return;
 GLint fb,program;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);glGetIntegerv(GL_CURRENT_PROGRAM,&program);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);glPushAttrib(GL_ALL_ATTRIB_BITS);
 glDrawBuffer(GL_BACK);glViewport(0,0,w,h);glUseProgram(0);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);
 glDisable(GL_ALPHA_TEST);glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_FRAMEBUFFER_SRGB);
 glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
 glColorMask(1,1,1,1);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 for(int i=7;i>=0;i--){glActiveTexture(GL_TEXTURE0+i);glDisable(GL_TEXTURE_2D);glDisable(GL_TEXTURE_CUBE_MAP);}
 glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glOrtho(0,800,540,0,-1,1);
 glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();glTranslatef(616,431,0);
 glColor4ub(13,16,45,214);glRectf(-5,-43,164,43);
 glColor4ub(125,132,165,180);glRectf(0,0,159,.6f);
 for(int k=2;k>=0;k--){
  if(!k)glColor3ub(128,235,248);else if(k==1)glColor3ub(255,209,71);else glColor3ub(252,251,255);
  glLineWidth(fmaxf(1,h/640.f));glBegin(GL_LINE_STRIP);
  for(unsigned i=WT_SAMPLES-t.count;i<WT_SAMPLES;i++)glVertex2f(i,-37*wtGraphValue(wtHistory(&t,i),k));
  glEnd();
 }
 /* Bar shows the latest command in absolute output units. Tick = race ceiling. */
 WTPoint latest=wtHistory(&t,WT_SAMPLES-1);
 glColor3ub(38,49,85);glRectf(0,44,160,49);
 if(latest.limit)glColor3ub(255,76,108);else glColor3ub(128,235,248);
 glRectf(0,44,160*latest.peak,49);
 float mark=1.6f*wtRaceCap(&wheels[pad_slot(driver_id())]);
 glColor3ub(255,209,71);glRectf(mark-1,43,mark+1,50);
 glColor3ub(255,76,108);
 for(int i=0;i<WT_SAMPLES;i++)if(wtHistory(&t,i).limit)glRectf(i,-42,i+1,-39);
 glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glPopAttrib();glUseProgram(program);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);
}
enum { MIX_MUSIC, MIX_ENGINE, MIX_VOICE, MIX_EFFECTS, MIX_CRASH, MIX_SKID,
       MIX_STICK, MIX_RAMP, MIX_BALANCE, MIX_CLARITY, MIX_RESTORE, MIX_APPLY, MIX_ROWS };
static int or_count(void){
 if(page==WHEEL_BASIC)return wtActions(NULL);
 if(page==WHEEL_RISK)return 2;
 if(page==WHEEL_TUNE)return 8;
 if(page==WHEEL_GUIDE)return guide.step<3?1:3;
 if(page==WHEEL_GRAPH)return 2;
 if(page==INPUT_TEST)return 1;
 if(page==INPUT_CAL)return labWheel?5:6;
 if(page==ARCADE)return 11;
 if(page==WHEEL_COMPARE)return 5;
 if(page==WHEEL_LAB)return 15;
 if(page==TIME_TRIAL)return 8;
 if(page==HOME)return (split_id?8:14)+canReturn+canRetry;
 if(page==KEYS&&!split_id)return OR_KEYS+2;
 const int rows[]={11,14,11,PAD_COUNT+4,2,2,12,4,4,9,MIX_ROWS,7,16,7,5,8,0,6};return rows[page];
}
static int or_step(void){return page==WHEEL_BASIC?370/or_count():page==INPUT_TEST?37:page==INPUT_CAL?39:page==ARCADE?36:page==WHEEL_COMPARE?45:page==WHEEL_TUNE?40:page==WHEEL_GUIDE?47:page==WHEEL_GRAPH?47:page==WHEEL_LAB?23:page==TIME_TRIAL?32:split_id&&page==HOME?41:page==MIXER?32:page==DETAIL?49:page==KEYS?(split_id?36:31):page==PAD?29:page==COAST?26:page==VIDEO?28:page==PERFORMANCE?43:page==HOME?(or_count()==16?25:or_count()==15?27:or_count()==14?29:or_count()==13?31:or_count()==12?33:36):page>=ARCADE?55:page==FEEDBACK?33:72;}
static int or_top(void){return page==WHEEL_BASIC?182:page==INPUT_TEST?506:page==INPUT_CAL?311: page==WHEEL_COMPARE?312:page==WHEEL_RISK?390:page==WHEEL_TUNE?220:page==WHEEL_GRAPH?447:page==WHEEL_GUIDE?(guide.step<3?482:398):page==WHEEL_LAB?197:page==FEEDBACK?158:page==TIME_TRIAL?296:page==PERFORMANCE?345:page==COAST?134:split_id&&page==HOME?182:page==RADIO?237:page==HOME?148:(page==QUIT_GAME||page==RELOAD)?208:page>=FEEDBACK?148:148;}
static int or_hit(int x,int y,int *dir){
 int w,h;SDL_GetWindowSize(g_win.win,&w,&h);
 float scale=fminf(w/960.f,h/650.f);if(scale<=0)return -1;
 x=(int)((x-w*.5f)/scale+PANEL_W*.5f);y=(int)((y-h*.5f)/scale+PANEL_H*.5f)-or_top();
 if(x<32||x>PANEL_W-32||y<0||y%or_step()>=or_step()-5||y/or_step()>=or_count())return -1;
 *dir=page==TIME_TRIAL?(x>=307&&x<411?-1:1):x>PANEL_W-245 && x<PANEL_W-142?-1:1;
 return y/or_step();
}
static const wchar_t *wtMethodName(int i){
 return i==WT_DIRECT?L"Direct Drive":i==WT_ENHANCED?L"Enhanced":L"Classic";
}
static const wchar_t *or_label(int i,wchar_t *v){
 if(page==HOME&&wtActive&&i==canRetry+(split_id?3:4))return L"Force feedback";
 if(page==WHEEL_BASIC){
  static const wchar_t *names[]={L"Mode",L"Race strength",L"Centring",L"Corner resistance",L"Road effects",L"Tyre feel",L"Collision force",L"Driver change",L"Wheel rotation",L"Spike  /  MOZA R12",L"Reset mix",L"Apply settings"};
  static const wchar_t *levels[]={L"Off",L"Light",L"Medium",L"Strong",L"Max"};
  int k=wtAction(i);
  if(k==FF_MODE)wcscpy(v,draft.wheel==FEEL_ORIGINAL?L"Original":L"Enhanced");
  else if(k==FF_STRENGTH){
   int slot=pad_slot(driver_id());
   if(!wt.gain||SDL_AtomicGet(&wheelCut))wcscpy(v,L"Off");
   else if(!wheelReady(slot))wcscpy(v,L"Unavailable");
   else swprintf(v,64,L"%d%%",wtRaceCap(&wheels[slot]));
  }else if(k>=FF_CENTRE&&k<=FF_ROAD)swprintf(v,64,L"%d%%",100+10*draft.trim[k-FF_CENTRE]);
  else if(k==FF_IMPACT)swprintf(v,64,L"%d%%",10*draft.haptic[2]);
  else if(k==FF_TYRES)wcscpy(v,levels[draft.tyreFeel]);
  else if(k==FF_ARC)swprintf(v,64,draft.output.rotation?L"%d\u00b0":L"Auto %d\u00b0",wtDegrees(WT_EVO_MAX,draft.output));
  else if(k==FF_DRIVER)wcscpy(v,draft.shared?L"One wheel":L"Automatic");
  else if(k==FF_SPIKE&&wtSpikeDraft)return L"Spike  /  R12 preset loaded";
  return names[k];
 }
 if(page==WHEEL_RISK)return i?(wtRisk.kind==WT_RESTORE?L"Accept risk and restore strength":L"I accept the risk. Raise limit"):L"Keep current limit";
 if(page==WHEEL_TUNE){
  const wchar_t *labels[]={L"Calibration wizard",L"Response curve",L"Adaptive minimum",L"Dynamic damping",L"Soft lock",L"Force graph",L"Race limit (session)",L"Back to wheel setup"};
  const wchar_t *levels[]={L"Off",L"Light",L"Medium",L"Strong"};
  WTControl o=draft.output;
  if(i==6){
   Wheel *w=&wheels[pad_slot(driver_id())];
   if(!wt.gain||SDL_AtomicGet(&wheelCut))wcscpy(v,L"Off");
   else if(wtLimitedX(w->model)||w->model<=WT_GENERIC)wcscpy(v,L"Locked");
   else swprintf(v,64,L"%d%%",wtRaceCap(w));
  }
  if(i>=1&&i<=4&&o.method)wcscpy(v,i==1?wtCurveLabel(o.curve):i==2?(o.adaptive?L"On":L"Off"):levels[i==3?o.damping:o.stop]);
  return labels[i];
 }
 if(page==WHEEL_GUIDE){
  if(guide.step<3)return L"Confirm position";
  if(!i)swprintf(v,64,L"%d%%",wtMinimum(0,draft.output));
  return !i?L"Minimum force":i==1?L"Try spring once":L"Keep in setup";
 }
 if(page==WHEEL_GRAPH){
  if(!i)wcscpy(v,wtHud?L"On":L"Off");
  return i?L"Back to setup":L"Live graph in race";
 }
 if(page==INPUT_TEST)return L"Back to Arcade settings";
 if(page==INPUT_CAL)return labLabel(i,v);
 if(page==WHEEL_COMPARE){
  static const wchar_t *items[]={L"Test method",L"Test spring",L"Test vibration",L"Use in setup",L"Back to setup"};
  if(i==0)wcscpy(v,wtMethodName(comparison.method));
  return items[i];
 }
 if(page==WHEEL_LAB){
  static const wchar_t *labels[]={L"FFB method",L"Minimum force",L"Wheel rotation",L"Dynamic centring",
   L"Steering force",L"Vibration master",L"Road surface",L"Collision",L"FFB boost",L"Centring strength",L"Tyre feel",L"Compare methods",L"Tuning & force limit",L"Restore defaults",L"Apply settings"};
  WTControl o=draft.output;
  int slot=pad_slot(driver_id()),model=wheels[slot].model;
  if(!i)wcscpy(v,wtMethodName(o.method));
  if(i>=1&&i<=3&&!o.method)wcscpy(v,L"Default");
  else if(i==1){
   if(!o.minimum&&!model)wcscpy(v,L"Auto");
   else swprintf(v,64,o.minimum?L"%d%%":L"Auto %d%%",wtMinimum(model,o));
  }else if(i==2){
   if(!o.rotation&&!model)wcscpy(v,L"Auto");
   else swprintf(v,64,o.rotation?L"%d\u00b0":L"Auto %d\u00b0",wtDegrees(model,o));
  }else if(i==3){
   const wchar_t *levels[]={L"Normal",L"Light",L"Sport",L"Off"};wcscpy(v,levels[o.centre]);
  }else if(i==8)swprintf(v,64,L"%d%%",100+25*o.boost);
  else if(i==9)swprintf(v,64,L"%d%%",wtReturnPercent(o));
  else if(i==10){
   const wchar_t *names[]={L"Off",L"Light",L"Medium",L"Strong",L"Advanced"};
   wcscpy(v,names[draft.tyreFeel]);
  }
  else if(i>=4&&i<=7)swprintf(v,64,L"%d%%",10*(i==4?draft.force:i==5?draft.vibration:draft.haptic[9-i]));
  return labels[i];
 }
 static const wchar_t *names[][PAD_COUNT+6]={
 {L"Resume",L"Graphics",L"Keyboard",L"Controller",L"Drivers & feedback",L"CRT shaders",L"Jukebox",L"Arcade settings",L"Audio mixer",L"Road records",L"Exit to desktop"},
 {L"Internal resolution",L"Bloom",L"Sun glare",L"Anti-aliasing",L"Anisotropic filtering",L"Car reflections",L"Display mode",L"Frame rate",L"V-Sync",L"HUD layout",L"HUD opacity",L"Hide countdown",L"Restore defaults",L"Apply settings"},
 {L"Steer left",L"Steer right",L"Accelerate",L"Brake",L"Insert coin",L"Start",L"Shift up",L"Shift down",L"View",L"Test (operator)",L"Service (operator)",L"Restore defaults",L"Apply settings"},
 {L"Steering",L"Steering dead zone",L"Accelerate",L"Brake",L"Insert coin",L"Arcade start",L"Extra pause button",L"View",L"Shift up",L"Shift down",L"Previous track",L"Next track",L"Restore defaults",L"Apply settings"},
 {L"Go back",L"Yes, exit game"},{L"On next launch",L"Restart now"},
 {L"Driver change",L"Steering vibration",L"Vibration master",L"Gear shift",L"Drift",L"Collision",L"Road surface",L"Impulse triggers",L"Test vibration",L"Test triggers",L"Restore defaults",L"Apply settings"},
 {L"Display profile",L"Intensity",L"Restore defaults",L"Apply settings"},
 {L"Select track",L"Jump to Custom Radio",L"Play & resume",L"Stop music & resume"},
 {L"Free play",L"Difficulty",L"Starting time",L"Cabinet region",L"Motion notice",L"15 continuous courses",L"Attract sound",L"Input test",L"Calibration settings",L"Restore defaults",L"Apply settings"},
 {L"Music",L"Engine volume",L"Voices",L"Effects",L"Crash volume",L"Tyre skid",L"Stick sensitivity",L"Keyboard steering",L"Sound balance",L"Voice playback",L"Restore defaults",L"Apply settings"},
 {L"01    Best score",L"02    Runner-up",L"03    Third place",L"Runs started",L"Top speed",L"Distance driven",L"Back to pit stop"},
 {L"Graphics profile",L"Ambient occlusion  /  GTAO",L"Contact shadows",L"Enhanced car paint",L"Enhanced water",L"God rays",L"Anti-aliasing",L"Enhanced bloom",L"Color grading",L"Dynamic shadows",L"HD surface detail",L"Car shadow strength",L"Car shadow softness",L"Advanced graphics",L"Reset profile",L"Apply settings"}};
 if(!split_id&&page==HOME&&i==or_count()-3-canReturn)return L"Time Attack Deluxe";
 if(page==HOME&&i==or_count()-2-canReturn)return L"Camera & Photo Mode";
 if(page==LENS){
   const wchar_t *keys[]={L"Photo Mode",L"Speed FOV",L"Camera motion",L"Smooth follow",L"Restore original camera",L"Apply settings"};
   if(i==0&&!inRace())wcscpy(v,L"In race only");
   if(i>0&&i<4){if(draft.lens[i-1])swprintf(v,64,L"%d%%",draft.lens[i-1]*10);else wcscpy(v,L"Off");}
   return keys[i];
 }
 if(page==HOME&&i==canRetry+(split_id?1:10))return L"Deluxe graphics";
 if(split_id&&page==HOME&&i==canRetry+2)return L"Frame rate & benchmark";
 if(split_id&&page==HOME){
  if(i==canRetry+3)return L"Drivers & feedback";
  if(i==canRetry+4)return L"Audio mixer";
  if(i==canRetry+5)return L"Jukebox";
 }
 if(page==PERFORMANCE){
  const wchar_t *keys[]={L"Frame rate",L"V-Sync",L"Sample window",L"Reset benchmark",L"Apply settings"};
  if(i==0)wcscpy(v,draft.refresh?(native120()?L"120 Hz 3D":L"120 Hz EXP"):L"60 Hz");
  if(i==1)wcscpy(v,draft.vsync?L"On":L"Off");
  if(i==2)wcscpy(v,benchWindow==1?L"First 10 s":benchWindow==2?L"Last 10 s":L"Full run");
  return keys[i];
 }
 if(page==DETAIL){
  const wchar_t *keys[]={L"Extended draw distance",L"High quality LOD",L"Depth precision",L"Transparency AA",L"Enhanced particles",L"Edge motion blur",L"Restore defaults",L"Apply settings"};
  const wchar_t *values[][4]={{L"Original",L"Extended",L"Far"},{L"Original",L"High",L"Ultra",L"Max"},{L"Original",L"2x",L"4x"},{L"Off",L"Light",L"Strong"},{L"Original",L"Enhanced",L"High"},{L"Off",L"Light",L"Strong"}};
  if(i<6)wcscpy(v,values[i][draft.detail[i]]);
  return keys[i];
 }
 if(page==ADVANCED){
  const wchar_t *keys[]={L"Screen space reflections",L"Shadow maps",L"TAA strength",L"HDR output",L"Scene detail",L"Restore defaults",L"Apply settings"};
  const wchar_t *levels[][4]={{L"Off",L"Low",L"Medium",L"High"},{L"Off",L"1024",L"2048",L"4096"},{L"Off",L"Light",L"Balanced",L"Strong"},{L"Off",L"400 nits",L"600 nits",L"1000 nits"}};
  if(i<4)wcscpy(v,levels[i][draft.advanced[i]]);
  return keys[i];
 }
 if(page==COAST){
  const wchar_t *profiles[]={L"Arcade Original",L"Arcade Plus",L"Deluxe",L"Sunset Edition"};
  const wchar_t *strength[]={L"Off",L"Low",L"Medium",L"High"};
  const wchar_t *grade[]={L"Off",L"Natural",L"Vivid",L"Sunset"};
  ORSettings check=draft;coastPreset(&check,draft.style);
  if(!i)swprintf(v,64,L"%ls%ls",profiles[draft.style],memcmp(check.fx,draft.fx,sizeof draft.fx)?L" *":L"");
  if(i>=1&&i<=10)wcscpy(v,i==8?grade[draft.fx[7]]:i==6?aaName(&draft):strength[draft.fx[i-1]]);
  if(i==11)wcscpy(v,strength[draft.fx[10]]);
  if(i==12)wcscpy(v,draft.fx[11]?strength[draft.fx[11]]:L"Sharp");
  return names[COAST][i];
 }
 v[0]=0;
 if(page==ARCADE){
  const wchar_t *levels[]={L"Very easy",L"Easy",L"Normal",L"Hard",L"Very hard"};
  const wchar_t *regions[]={L"Japan",L"USA",L"Export"};
  if(i==0)wcscpy(v,draft.freeplay?L"On":L"Off");
  if(i==1)wcscpy(v,levels[draft.level]);
  if(i==2){if(draft.bonus)swprintf(v,64,L"%+d sec",draft.bonus);else wcscpy(v,L"Standard");}
  if(i==3)wcscpy(v,regions[draft.region]);
  if(i==4)wcscpy(v,draft.autoskip?L"Auto skip":L"Any button");
  if(i==5)wcscpy(v,draft.courses?L"Enabled":L"Original");
  if(i==6)wcscpy(v,draft.attractAudio==2?L"On":draft.attractAudio?L"Off":L"Original");
 }
 if(page==MIXER){
  if(i==MIX_CLARITY)wcscpy(v,draft.rawVoice?L"Original":L"Clear");
  if(i==MIX_BALANCE)wcscpy(v,draft.music==ARCADE_MUSIC&&draft.motor==ARCADE_ENGINE?L"Arcade":
                     draft.music==100&&draft.motor==100?L"Classic":L"Custom");
  int value[]={draft.music,draft.motor,draft.voices,draft.effects,draft.crashVolume,draft.skid,draft.sensitivity};
  if(i<MIX_RAMP)swprintf(v,64,L"%d%%",value[i]);
  if(i==MIX_RAMP){if(draft.ramp)swprintf(v,64,L"%d ms",(draft.ramp*1000+30)/60);else wcscpy(v,L"Instant");}
 }
 if(page==RECORDS){
  if(i<3){if(book.best[i])swprintf(v,64,L"%07u",book.best[i]);else wcscpy(v,L"-------");}
  if(i==3)swprintf(v,64,L"%u",book.runs);
  if(i==4)swprintf(v,64,L"%u km/h",book.peak);
  if(i==5)swprintf(v,64,L"%.2f km",book.km);
 }
 if(page==RADIO && i==0)swprintf(v,64,L"%02d / %02d",radioTrack+1,15+fileCount);
 if(page==FEEDBACK){
  if(i>=3&&i<=7)swprintf(v,64,L"%d%%",draft.haptic[i-3]*10);
  if(!i&&pair)return split_keyboard?L"P1 pad   /   P2 keyboard":L"Two controllers";
  if(!i)wcscpy(v,draft.shared?L"One pad":L"Automatic");
  if(i==1||i==2)swprintf(v,64,L"%d%%",10*(i==1?draft.force:draft.vibration));
 }
 if(page==TUBE){
  const wchar_t *profiles[]={L"Off",L"Arcade CRT",L"Soft CRT",L"Sharp CRT",L"SD 29\" FST",L"DX 46\""};
  if(i==0)wcscpy(v,profiles[draft.crt]);
  if(i==1)swprintf(v,64,L"%d%%",10*draft.intensity);
 }
 if(page==VIDEO){
  if(i==9)wcscpy(v,draft.hudWide?L"16:9":L"Arcade");
  if(i==10)swprintf(v,64,L"%d%%",100-10*draft.hudFade);
  if(i==11){static const wchar_t *names[]={L"Off",L"Start",L"Timer",L"Both"};wcscpy(v,names[draft.hideClock]);}
  if(i==8)wcscpy(v,draft.vsync?L"On":L"Off");
  if(i==7)wcscpy(v,draft.refresh?(native120()?L"120 Hz 3D":L"120 Hz  EXP"):L"60 Hz");
  if(i==6)wcscpy(v,draft.display==0?L"Borderless":draft.display==1?L"Windowed":L"Fullscreen");
  int w=widths[draft.resolution];
  if(i==0)swprintf(v,64,L"%d x %d",w,heights[draft.resolution]);
  if(i==1||i==2)swprintf(v,64,L"%d%%",10*(i==1?draft.bloom:draft.sun));
  if(i==5)swprintf(v,64,L"%d x %d",128<<draft.reflect,128<<draft.reflect);
  if(i==3)wcscpy(v,aaName(&draft));
  if(i==4){if(draft.af)swprintf(v,64,L"%dx",1<<draft.af);else wcscpy(v,L"Off");}
 }
 if(page==KEYS&&split_id&&i>=OR_TEST)return names[KEYS][i+2];
 if(page==KEYS&&i<OR_KEYS)MultiByteToWideChar(CP_UTF8,0,SDL_GetScancodeName(draft.keys[i]),-1,v,64);
 if(page==PAD){
   if(i==0)wcscpy(v,draft.stick?L"Right stick":L"Left stick");
   if(i==1)swprintf(v,64,L"%d%%",draft.dead);
   if(i>=2&&i<PAD_COUNT+2){
     int b=draft.pad[i-2];if(b>=32)wcscpy(v,b==32?L"RT":b==33?L"LT":b==OR_RS_UP?L"RS Up":L"RS Down");
     else if(b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER)wcscpy(v,L"LB");
     else if(b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)wcscpy(v,L"RB");
     else {const char *name=SDL_GameControllerGetStringForButton(b);MultiByteToWideChar(CP_UTF8,0,name?name:"?",-1,v,64);CharUpperBuffW(v,wcslen(v));}
   }
 }
 if(orListen && i==row)wcscpy(v,page==KEYS?L"Press a key":L"Press input");
 if(split_id&&page==HOME&&i==0)return L"Resume race";
 if(page==HOME&&canReturn&&i==or_count()-2)return L"Back to Start Menu";
 if(page==HOME&&i==or_count()-1)return split_id?L"Exit both cars":L"Exit to desktop";
 if(page==QUIT_GAME&&returnChoice==2&&i)return L"Yes, restart race";
 if(page==QUIT_GAME&&returnChoice&&i)return L"Yes, return to Start Menu";
 if(page==HOME&&canRetry&&i==1)return L"Restart Race";
 return names[page][i-(page==HOME&&canRetry&&i>1)];
}
#include "or2_time_panel.h"
// GDI text starts at the top of the line box, including internal leading.
// Centre the actual type in each band and retain bold italic for long values.
static int bandTextY(HDC dc,HFONT font,int y){
 TEXTMETRICW tm;SelectObject(dc,font);GetTextMetricsW(dc,&tm);
 return y+(or_step()-4-tm.tmHeight)/2;
}
static void bandValue(HDC dc,HFONT item,int y,const wchar_t *text,COLORREF color){
 SIZE size;int len=(int)wcslen(text);HFONT fit=NULL;
 HGDIOBJ prev=SelectObject(dc,item);
 GetTextExtentPoint32W(dc,text,len,&size);
 if(size.cx>168){
   LOGFONTW spec;
   if(GetObjectW(item,sizeof spec,&spec)){
     spec.lfHeight=-max(12,(-spec.lfHeight*166)/size.cx);
     fit=CreateFontIndirectW(&spec);
     if(fit){SelectObject(dc,fit);GetTextExtentPoint32W(dc,text,len,&size);}
   }
 }
 HFONT face=fit?fit:item;
 int cy=bandTextY(dc,face,y);
 pause_text(dc,face,PANEL_W-157-size.cx/2,cy,text,color);
 SelectObject(dc,prev);if(fit)DeleteObject(fit);
}
static const wchar_t *wtLastResult(int status){
 return status==3?L"Playing":status==2?L"Idle":status==1?L"Sent":status<0?L"Unavailable":L"-";
}
static void or_draw(HDC dc,HFONT title,HFONT item,HFONT hint){
 if(page==TIME_TRIAL){taPanel(dc,title,item,hint);return;}
 const wchar_t *titles[]={L"Pit stop",L"Graphics",L"Keyboard",L"Controller",L"Exit to desktop?",L"Settings saved",L"Drivers & feedback",L"CRT shaders",L"Jukebox",L"Arcade settings",L"Audio mixer",L"Road records",L"Deluxe graphics",L"Advanced graphics",L"Performance",L"Scene detail",L"Controller rescue",L"Dynamic Camera",L"",L"FFB / Advanced",L"FFB test",L"Input test",L"Calibration",L"Wheel tuning",L"Calibration",L"Force graph",L"Force warning",L"Force feedback"};
 if(returnChoice==2)titles[QUIT_GAME]=L"Restart Race?";
 else if(returnChoice)titles[QUIT_GAME]=L"Back to Start Menu?";
 if(split_id&&page==HOME)titles[HOME]=L"Versus pit stop";
 COLORREF navy=RGB(13,16,45),ice=RGB(128,235,248),gold=RGB(255,209,71),white=RGB(252,251,255);
 int W=PANEL_W,H=PANEL_H;
 pause_fill(dc,0,0,W,H,navy);sunset(dc);
 pause_text(dc,hint,33,12,L"O U T R U N   2   S P     /     S D X",ice);
 pause_text(dc,title,32,38,titles[page],RGB(224,40,107));
 pause_text(dc,title,30,35,titles[page],white);
 wchar_t sub[128];
 swprintf(sub,128,L"%d x %d    /    %ls    /    AF %dx",or2_w,or2_h,raceAA(&current)?aaName(&current):L"AA off",or2_af);
 if(page==RADIO){
   int now=radioLive();
   pause_text(dc,hint,34,98,!inRace()?L"Start a race to play music":radioError?L"Check your local WAV or FLAC files":!fileCount?L"Add WAV or FLAC to Custom Radio and restart":radioTrack>=15?L"CUSTOM RADIO    /    LOCAL":L"COAST RADIO    /    ADX",ice);
   pause_text(dc,radioTrack>=15?hint:item,48,153,trackTitle(radioTrack),gold);
   swprintf(sub,128,L"Now playing    /    %ls",trackTitle(now));
   pause_text(dc,hint,49,194,sub,ice);
 }
 if(page==WHEEL_BASIC){
  const wchar_t *tips[]={L"Choose your driving feel",L"Total force during a race",L"Return to centre at low speed",L"Steering weight in bends",L"Kerbs and road texture",L"Grip and release in a slide",L"Hits from cars and barriers",L"Taking turns at the wheel",L"Spike's steering preset",L"Restore the feedback mix",L"Save and return to Pit stop"};
  int k=wtAction(row),slot=pad_slot(driver_id());
  pause_text(dc,hint,34,98,tips[k],ice);
  const wchar_t *help=L"100% is the standard mix. Race strength caps the total.";
  if(k==FF_MODE)help=draft.wheel==FEEL_ORIGINAL?
    (!bootBoard?L"Arcade forces. Restart after applying this mode.":L"Steering and impacts from the arcade game."):
    L"Feel the road, cornering load and changes in grip.";
  if(k==FF_STRENGTH){
   help=!wt.gain?L"Enable FFB in wheel setup before starting the game.":
    SDL_AtomicGet(&wheelCut)?L"Output stopped. Restart to enable forces.":
    wheels[slot].model==WT_EVO_MAX?L"EVO Max stays locked at 5%.":
    wheels[slot].model==WT_LINK?L"Simucube Link stays locked at 5%.":
    !wtRaiseOK(slot)?L"Check your wheel and apply settings to retry.":
    wtRaceCap(&wheels[slot])==100?L"Maximum. Left lowers and saves immediately.":
    wtHighAccepted(&wheels[slot])?L"Left / right adjusts by 5%. Saved immediately.":
    L"Adjust by 5%. Confirm once above 30%.";
   if(wtRaiseOK(slot)){
    int saved=wtReadRace(wheels[slot].model);
    if(saved>wtRaceCap(&wheels[slot])){
     swprintf(sub,128,L"Enter to restore saved strength (%d%%). Right adds 5%%.",saved);
     help=sub;
    }
   }
  }
  if(k==FF_IMPACT)help=L"Impact feedback on wheel and pad. Audio is separate.";
  if(k==FF_TYRES)help=L"Stronger feedback as the tyres approach the limit.";
  if(k==FF_ARC)help=L"Match SimPro rotation. The base settings do not change.";
  if(k==FF_DRIVER)help=L"Share one wheel or switch devices between drivers.";
  if(k==FF_SPIKE)help=wtSpikeDraft?L"Apply to save. Confirm 70% separately or stay low.":L"Use 180 degrees in Pit House. Enter loads the mix.";
  if(k==FF_RESET)help=L"Restore steering, road and impact defaults.";
  if(k==FF_APPLY)help=L"Race strength saves immediately.";
  if(wtSaveFailed)help=L"Could not save strength. Check write access to Local.";
  pause_text(dc,hint,39,144,help,gold);
 }
 if(page==WHEEL_RISK){
  swprintf(sub,128,wtRisk.kind==WT_SPIKE?L"Spike R12    /    %d%%  to  %d%%":wtRisk.kind==WT_RESTORE?L"Saved strength    /    %d%%  to  %d%%":L"Race force limit    /    %d%%  to  %d%%",wtRisk.from,wtRisk.to);
  pause_text(dc,hint,34,98,sub,ice);
  pause_text(dc,item,40,161,L"Strong forces can cause injury.",gold);
  pause_text(dc,hint,40,215,L"Secure the base and wheel. Start with low driver torque.",white);
  pause_text(dc,hint,40,246,L"Keep the hardware stop within reach. F8 cuts game output.",white);
  pause_text(dc,hint,40,277,L"Unlocks up to 100% for this wheel until you quit.",white);
  swprintf(sub,128,L"%hs    /    Profile %d    /    Confirm once above 30%%",wtPreset(wtRisk.model)->name,wtProfileSlot+1);
  pause_text(dc,hint,40,308,sub,ice);
  pause_text(dc,hint,40,339,L"Wait one second, then choose the second option to accept.",gold);
 }
 if(page==WHEEL_TUNE&&row==6){
  int slot=pad_slot(driver_id());
  pause_text(dc,hint,34,98,L"Race only   /   5% steps   /   100% max",ice);
  pause_text(dc,hint,39,153,!wt.gain?L"Enable FFB with W in the launcher first.":!wtRaiseOK(slot)?
   L"Requires a supported, connected wheel with active FFB.":L"Left / right adjusts by 5%. Saved immediately.",gold);
  swprintf(sub,128,L"Startup %d%%   /   Confirm once above 30%%   /   F8 cuts forces",wt.gain);
  pause_text(dc,hint,39,180,sub,ice);
 }else if(page==WHEEL_TUNE){
  const wchar_t *tips[]={L"Measure rotation and fine-tune forces",L"Shape the steering response",L"Ease compensation as steering speeds up",L"Extra resistance at higher speeds",L"Progressive stop over the last 10%",L"Inspect recent force commands",L"Session limit",L"Apply in Wheel setup to save"};
  pause_text(dc,hint,34,98,tips[row],ice);
  pause_text(dc,hint,39,153,draft.output.method?L"Calibration changes stay in setup until you apply.":L"Select Enhanced or Direct Drive in Wheel setup first.",gold);
  pause_text(dc,hint,39,180,row==2&&!wtMinimum(wheels[pad_slot(driver_id())].model,draft.output)?
   L"Set Minimum force above zero for adaptive compensation.":draft.wheel==FEEL_ORIGINAL?
   L"Choose Physics or Combined to use the driving effects.":L"F8 cuts wheel output for this session.",ice);
 }
 if(page==WHEEL_GUIDE){
  int slot=pad_slot(driver_id());float x;
  int ok=wtGuideAxis(slot,&x);
  const wchar_t *steps[]={L"Centre the wheel",L"Hold 90 degrees to the left",L"Hold 90 degrees to the right",L"Return to centre"};
  swprintf(sub,128,L"Step %d of 4    /    F8 cuts forces",guide.step+1);
  pause_text(dc,hint,34,98,sub,ice);
  pause_text(dc,item,40,152,steps[guide.step],white);
  if(guide.step<3){
   pause_text(dc,hint,40,202,L"Use a quarter turn on each side. Keep the driver range fixed.",ice);
   pause_fill(dc,50,266,600,12,RGB(34,40,79));pause_fill(dc,349,258,2,28,white);
   if(ok)pause_fill(dc,346+(int)(296*wtClamp(x)),258,8,28,gold);
   swprintf(sub,128,L"Calibrated axis    %+.1f%%",100*x);
   pause_text(dc,item,50,308,ok?sub:L"No wheel on this seat",gold);
   pause_text(dc,hint,40,370,L"Confirm each position. No automatic force test.",ice);
  }else{
   swprintf(sub,128,L"%d\u00b0 total   /   %ls curve   /   Adaptive off",wtDegrees(wheels[slot].model,draft.output),wtCurveLabel(draft.output.curve));
   pause_text(dc,item,40,202,sub,gold);
   pause_text(dc,hint,40,251,L"Optional test. Hold the rim just off centre with both hands.",ice);
   pause_text(dc,hint,40,278,L"Try zero first. Raise one step only if needed. F8 stops output.",ice);
   pause_text(dc,hint,40,305,L"Minimum is a share of the limit. Test capped at 5% for 0.6 s.",ice);
  }
  pause_text(dc,hint,40,guide.step<3?430:349,guide.message?guide.message:L"Esc cancels all changes from this guide.",gold);
 }
 if(page==WHEEL_GRAPH){
  int slot=pad_slot(driver_id());
  WTTrace t=wtSnapshot(slot);
  pause_text(dc,hint,34,98,L"Commands    /    25 ms peak samples",ice);
  pause_text(dc,hint,44,150,L"Steering",ice);pause_text(dc,hint,181,150,L"Centring",gold);
  pause_text(dc,hint,322,150,L"Vibration",white);pause_text(dc,hint,470,150,L"Clipping",RGB(255,76,108));
  pause_fill(dc,44,187,610,175,RGB(25,31,66));pause_fill(dc,44,274,610,1,RGB(95,99,144));
  for(int k=2;k>=0;k--){
   int prev=274;
   for(unsigned i=WT_SAMPLES-t.count;i<WT_SAMPLES;i++){
    WTPoint p=wtHistory(&t,i);
    int x=48+(int)i*600/(WT_SAMPLES-1),y=274-(int)(80*wtGraphValue(p,k));
    if(i==WT_SAMPLES-t.count)prev=y;
    pause_fill(dc,x,y<prev?y:prev,4,abs(y-prev)+2,k==0?ice:k==1?gold:white);prev=y;
    if(p.limit)pause_fill(dc,x,188,4,5,RGB(255,76,108));
   }
  }
  int clips;float peak=wtGraphPeak(&t,&clips);
  swprintf(sub,128,L"Peak %.1f%%   /   Limit %d%%   /   Clipped %d of %u",100*peak,wtRaceCap(&wheels[slot]),clips,t.count);
  pause_text(dc,hint,44,377,t.count?sub:L"Drive with FFB enabled to capture commands.",white);
  pause_text(dc,hint,44,405,SDL_AtomicGet(&wheelCut)?L"Output cut for this session.":current.output.method?L"Command, not torque. Red marks limited 25 ms samples.":L"Classic estimates spring load. Red marks limited samples.",ice);
 }
 if(page==WHEEL_COMPARE){
   int seat=pad_slot(driver_id());
   int mode=comparison.method;
   const wchar_t *tip=row==0?L"Left / right to pick a method":row==1?L"Hold the rim slightly off centre":
     row==2?L"One short pulse at up to 5%":row==3?L"Return to setup and apply to save":L"Keep the original setup";
   pause_text(dc,hint,34,98,tip,ice);
   const wchar_t *state=SDL_AtomicGet(&wheelCut)?L"Output cut / Restart the game":
    !wtPad(g_pad[seat])?L"No wheel on this seat":!wt.gain?L"FFB off / Use W in the launcher":
    row==1&&(!draft.force||!wt.spring||(mode&&draft.output.centre==3))?L"Enable spring and centring":
    row==2&&!draft.vibration?L"Raise vibration master first":L"Test limit 5%   /   F8 stops output";
   swprintf(sub,128,L"Saved %ls   /   %ls",wtMethodName(current.output.method),state);
   pause_text(dc,hint,37,141,sub,gold);
   pause_text(dc,hint,49,170,L"Driver report",ice);
   pause_text(dc,hint,314,170,L"Spring",ice);
   pause_text(dc,hint,497,170,L"Vibration",ice);
   for(int m=0;m<3;m++){
    if(wtKD3Only&&m!=WT_DIRECT)continue;
    int y=wtKD3Only?193:193+m*28;
    if(m==mode)pause_fill(dc,34,y,630,26,RGB(9,94,112));
    pause_text(dc,item,49,y,wtMethodName(m),m==mode?gold:white);
    for(int k=0;k<2;k++){
     int result=comparison.result[m][k];
     pause_text(dc,hint,k?314:497,y+3,wtLastResult(result),result<0?RGB(255,154,130):white);
    }
   }
   pause_text(dc,hint,43,280,wtKD3Only?L"KD3  /  DirectInput only. Confirm direction at the rim.":L"Last driver status only. Compare what you feel at the rim.",ice);
 }
 if(page==WHEEL_LAB){
   const wchar_t *tips[]={draft.output.method==2?L"Native DirectInput / One force signal":draft.output.method?L"SDL / Software centring + vibration":L"SDL / Driver spring and damping",
    L"Compensation as a share of the limit",L"Match the full rotation in your driver",L"Return force builds with speed",
    L"Steering and damping",L"Master for road, gears and impacts",L"Kerbs, rough ground and road edges",
    L"Wall contact and crash response",L"Lift weak forces within your limit",L"Return force during driving only",
    draft.wheel==1?L"Use Physics or Combined to feel tyres":L"Loads in bends, eases as you slide",
    L"Try a spring or pulse before saving",L"Calibration, race limit and live graph",L"Reset this page only",L"Save and return to Pit stop"};
   pause_text(dc,hint,34,98,wtKD3Only&&!row?L"KD3  /  DirectInput only  /  Steering X":!draft.output.method&&row>=1&&row<=3?L"Choose Enhanced or Direct Drive first":tips[row],ice);
   int slot=pad_slot(driver_id());
   SDL_LockJoysticks();
   Wheel *w=&wheels[slot];
   const wchar_t *status=SDL_AtomicGet(&wheelCut)?L"Output cut":!wtPad(g_pad[slot])?L"No wheel":
    !wt.gain?L"FFB off":!wheelReady(slot)?L"Unavailable":w->driver==1?L"Last playing":w->driver==0?L"Last idle":L"Unverified";
   swprintf(sub,128,L"Applied %ls   /   Limit %d%%   /   %ls",wtMethodName(current.output.method),wtRaceCap(w),status);
   if(wtPad(g_pad[slot])&&draft.output.method){
    size_t len=wcslen(sub);
    swprintf(sub+len,128-len,L"   /   %+.0f\u00b0",wtAngle(w->model,draft.output,wtSteering(g_pad[slot])/32767.f));
   }
   pause_text(dc,hint,39,142,sub,gold);
   if(current.output.method!=draft.output.method)swprintf(sub,128,L"Selected %ls   /   Choose Apply settings to switch",wtMethodName(draft.output.method));
   else if(wtPack(current.output)!=wtPack(draft.output)||draft.tyreFeel!=current.tyreFeel)wcscpy(sub,L"Apply settings to use this setup.");
   else if(w->needsSoftware)wcscpy(sub,L"Spring unavailable. Select Enhanced and apply.");
   else if(!wheelReady(slot))wcscpy(sub,!wt.gain?L"Set a wheel limit in the launcher with W.":L"Check device, focus and runtime.log. Apply to retry.");
   else if(!w->hasTrace)wcscpy(sub,L"Drive or run a test to capture the peak request.");
   else if(!current.output.method&&w->lastKind==2)swprintf(sub,128,L"Spring test   /   Slope %.2f%%   /   Driver status above",100*w->wavePeak);
   else swprintf(sub,128,L"%ls   /   %ls %.2f%%   /   Wave %.2f%%",w->lastKind?L"Test peak":L"Drive peak",
      w->axisPeak<0?L"Left":w->axisPeak>0?L"Right":L"Axis",100*fabsf(w->axisPeak),100*w->wavePeak);
   SDL_UnlockJoysticks();
   pause_text(dc,hint,39,166,sub,ice);
 }
 if(page==FEEDBACK){
   swprintf(sub,128,L"%ls   /   Driver %d",g_pad[0]&&g_pad[1]?L"2 pads":g_pad[0]||g_pad[1]?L"1 pad":L"No pad",driver_id()+1);
   pause_text(dc,hint,39,135,sub,gold);
   pause_text(dc,hint,34,98,testResult==1?L"Pulse sent":testResult==2?L"Rumble unavailable":testResult==3?L"Trigger pulse sent":
       testResult==4?L"Triggers unavailable":testResult==5?L"Increase trigger strength":row==7||row==9?L"Requires supported triggers":L"Gamepad vibration",ice);
 }
 if(page==PAD)pause_text(dc,hint,34,98,L"Start pauses and resumes a race",ice);
 if(page==TUBE)pause_text(dc,hint,34,98,L"Applied on resume",ice);
 if(page==INPUT_TEST||page==INPUT_CAL)labDraw(dc,item,hint);
 if(page==ARCADE)pause_text(dc,hint,34,98,row==7?L"Live steering, pedals and switches":row==8?L"Preview and save input response":row==0||row==3?L"Restart for free play or region":row==4?L"BEFORE YOU START    /    Motion notice":row==5?L"Available at your next mode selection":row==6?L"Applies to the next attract sequence":L"Race settings apply next run",ice);
 if(page==MIXER)pause_text(dc,hint,34,98,row==MIX_CLARITY?L"Clear uses smoother voice playback":row==MIX_BALANCE?L"Music and engine only":row==MIX_ENGINE?L"100% original  /  200% max":row==MIX_CRASH?L"Impacts / 0-200% of Effects":row==MIX_SKID?L"Tyre slip / Relative to Effects":row==MIX_RAMP?L"Time to full steering lock":L"Applied on resume",ice);
 if(page==RECORDS)pause_text(dc,hint,34,98,recordError?L"Cannot save local records":L"Local bests    /    All difficulties",recordError?gold:ice);
 if(split_id&&page==HOME){
   wcscpy(sub,L"Split screen   /   Both cars paused");
   if(raceSheet&&raceSheet->target){
     if(raceSheet->target>1)swprintf(sub,128,L"Versus Cup   /   First to %d   /   Both paused",raceSheet->target);
     wchar_t score[80];
     swprintf(score,80,L"%ls    %d   -   %d    %ls",raceSheet->names[0],raceSheet->score[0],raceSheet->score[1],raceSheet->names[1]);
     HFONT old=SelectObject(dc,hint);SIZE extent;GetTextExtentPoint32W(dc,score,wcslen(score),&extent);SelectObject(dc,old);
     if(extent.cx>PANEL_W-96)swprintf(score,80,L"P1    %d   -   %d    P2",raceSheet->score[0],raceSheet->score[1]);
     pause_text(dc,hint,48,143,score,gold);
   }else pause_text(dc,hint,48,143,split_vertical?L"1P   Left      /      2P   Right":L"1P   Top      /      2P   Bottom",gold);
 }
 if(page==HOME)pause_text(dc,hint,34,98,sub,ice);
 if(page==ADVANCED){
   const wchar_t *tips[]={L"Visible reflections on glossy surfaces",L"Light depth for cars and scenery",L"Temporal anti-aliasing during races",hdrStatus(),L"Distance, LOD, depth, cutouts and particles",L"Switch all four effects off",L"Save and return to Pit stop"};
   pause_text(dc,hint,34,98,tips[row],ice);
 }
 if(page==DETAIL){
  const wchar_t *tips[]={L"Keep small roadside objects visible longer",L"Delay model changes for traffic and scenery",L"More precision at distance, closer near clipping",L"Smooth edges on fences and foliage",L"Tyre smoke, gravel, sparks and water spray",L"Speed blur at the sides / HUD stays sharp",L"Restore original scene detail",L"Save and return to Pit stop"};
  pause_text(dc,hint,34,98,tips[row],ice);
 }
 if(page==COAST)pause_text(dc,hint,34,98,row==6?aaHint():row==13?L"Reflections, maps, TAA and HDR":row==11?L"Adjust darkness under the car":row==12?L"Adjust edge softness only":split_id?L"Applied to both drivers on resume":L"Left / right to tune    * Customized",ice);
 if(page==RESCUE){
   int i=lostSlot();
   swprintf(sub,128,L"PLAYER %d    /    %ls",i+1,g_pad[i]?L"CONTROLLER DETECTED":L"DISCONNECTED");
   pause_text(dc,hint,34,98,pair?L"Both drivers paused":L"Race paused",ice);
   pause_fill(dc,34,190,W-68,155,RGB(34,40,79));
   pause_text(dc,item,55,215,sub,gold);
   pause_text(dc,hint,55,275,L"Reconnect the controller for this player.",white);
   pause_text(dc,hint,55,305,L"Press A or Start on that pad to confirm.",ice);
 }
 if(page==LENS){
   const wchar_t *tips[]={L"Freeze the race and frame your shot",L"Widen the view as speed increases",L"Lean into fast turns",L"Ease sudden changes in direction",L"Turn all three effects off",L"Save and return to Pit stop"};
   pause_text(dc,hint,34,98,tips[row],ice);
 }
 if(page==PERFORMANCE)benchPanel(dc,item,hint,ice,gold,white);
 if(page==VIDEO)pause_text(dc,hint,34,101,row==3?aaHint():row==7?flowHint():row==8?syncHint():row==9?L"Move instruments to the screen edges":row==10?L"Race instruments only":row==11?L"Visual only / race time still counts":L"Restart for size, mode or reflections",ice);
 if(page==QUIT_GAME)pause_text(dc,item,34,157,returnChoice==2?(split_id?L"Both cars will restart together.":L"Return to the starting grid.") : split_id?L"The race will end for both players.":L"Your current run will end.",ice);
 if(page==RELOAD){
   wcscpy(sub,L"Restart to apply your changes.");
   pause_text(dc,item,34,141,sub,ice);pause_text(dc,hint,34,178,L"Restarting now ends the current run.",gold);
 }
 for(int i=0;i<or_count();i++){
    int y=or_top()+i*or_step(),on=row==i,cy=bandTextY(dc,item,y);
    int apply=((page>=VIDEO&&page<=PAD)||page==FEEDBACK||page==TUBE||page>=ARCADE)&&i==or_count()-1;
    int bottom=y+or_step()-4;
    POINT band[]={{41,y},{W-27,y},{W-40,bottom},{28,bottom}};
    polyInk(dc,band,4,on?gold:apply?RGB(9,94,112):RGB(34,40,79));
    if(on)for(int j=0;j<3;j++){
      int x=38-8*j;POINT flash[]={{x,y},{x-5,y},{x-18,bottom},{x-13,bottom}};
      polyInk(dc,flash,4,j==0?RGB(255,76,108):j==1?RGB(255,153,43):ice);
    }
    wchar_t v[64]={0};const wchar_t *label=or_label(i,v);
    pause_text(dc,item,51,cy,label,on?navy:white);
    if(v[0]){
      bandValue(dc,item,y,v,on?navy:ice);
      if((page>=FEEDBACK&&page!=RECORDS&&!(page==LENS&&!i)&&!(page==WHEEL_BASIC&&wtAction(i)==FF_STRENGTH&&(!wtRaiseOK(pad_slot(driver_id()))))&&!(page==WHEEL_LAB&&i>=1&&i<=3&&!draft.output.method))||page==VIDEO||(page==PAD&&i<2)){
        pause_text(dc,item,W-259,cy,L"<",on?navy:ice);pause_text(dc,item,W-69,cy,L">",on?navy:ice);
      }
    }else if(on)pause_text(dc,item,W-69,cy,L">",navy);
 }
 const wchar_t *msg=L"Enter / A   Select                 Esc / B   Back";
 if(page==HOME)msg=!split_id&&pending()?L"Restart to apply pending settings.":L"Enter / A   Select                 Esc / B   Resume";
 if(page>=FEEDBACK||page==VIDEO)msg=L"Left / right   Adjust       Enter / A   Select       Esc / B   Cancel";
 if(page==WHEEL_BASIC)msg=L"Left / right   Adjust     A   Select     B   Back     F8   Stop FFB";
 if(page==INPUT_TEST)msg=L"Try your controls     /     Esc or B   Back";
 if(page==INPUT_CAL)msg=L"Left / right   Adjust       Enter / A   Select       Esc / B   Cancel";
 if(page==WHEEL_RISK)msg=L"Up / down   Choose       Enter / A   Confirm       Esc / B   Cancel";
 if(page==WHEEL_TUNE||page==WHEEL_GRAPH)msg=L"Left / right   Adjust       Enter / A   Select       Esc / B   Back";
 if(page==WHEEL_GUIDE&&guide.step<3)msg=L"Enter / A   Confirm                  Esc / B   Cancel";
 if(page==WHEEL_COMPARE)msg=L"Left / right   Method       Enter / A   Select       Esc / B   Back";
 if(page==RESCUE)msg=pair?L"Esc / B   Leave race":L"Enter   Use keyboard         Esc / B   Leave race";
 if(page==RECORDS)msg=L"Enter / A   Back                     Esc / B   Back";
 if(page==RADIO)msg=L"Left / right   Browse tracks        Enter / A   Select        Esc / B   Back";
 if(page==KEYS||page==PAD)msg=L"Select to rebind. Existing inputs swap. Esc / B cancels changes.";
 if(orListen)msg=page==KEYS?L"Press a key. Esc cancels. Function keys are reserved.":(row==8||row==9)?L"Button, trigger or right stick up/down. Esc cancels.":L"Press a button or trigger. Esc cancels.";
 if(saveError)msg=saveError==4?L"Photo Mode is available during a race.":saveError==3?L"Music playback is available during a race.":saveError==1?L"Could not save OutRun.ini. Check write access.":L"Input unavailable. Choose another input or cancel.";
 if(saveError&&page==INPUT_CAL&&labWheel)msg=L"Could not save this wheel profile. Check the device and profile.";
 pause_text(dc,hint,34,H-42,msg,saveError?RGB(255,128,95):ice);
}

