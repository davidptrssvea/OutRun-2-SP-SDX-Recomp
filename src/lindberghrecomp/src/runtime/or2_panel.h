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
/* The camera page opens with the seat in a headset, with the strength on a 3D screen. */
enum {X_SEAT,X_VIEW,X_HANDS,X_WHEEL,X_LOCK,X_SHAKE,X_GUIDE,X_DEPTH};
static int lensExtras(void){return stereo_vr_menu()?7:stereo_strength()>=0?1:0;}
static int lensExtra(int i){return i<0||i>=lensExtras()?-1:stereo_vr_menu()?i:X_DEPTH;}
#include "or2_input_lab.h"
static int or_count(void){
 if(page==INPUT_TEST)return 1;
 if(page==INPUT_CAL)return labWheel?5:6;
 if(page==ARCADE)return 11;
 if(page==WHEEL_COMPARE)return 5;
 if(page==WHEEL_LAB)return 13;
 if(page==TIME_TRIAL)return 8;
 if(page==HOME)return (split_id?8:14)+canReturn+canRetry;
 if(page==KEYS&&!split_id)return OR_KEYS+2;
 const int rows[]={11,11,11,PAD_COUNT+4,2,2,16,4,4,9,9,7,16,7,5,8,0,6};return rows[page]+(page==LENS?lensExtras():0);
}
static int or_step(void){return page==INPUT_TEST?37:page==INPUT_CAL?39:page==ARCADE?36:page==WHEEL_COMPARE?45:page==WHEEL_LAB?27:page==TIME_TRIAL?32:split_id&&page==HOME?41:page==LENS&&lensExtras()?(lensExtras()>1?30:56):page==MIXER?43:page==DETAIL?49:page==KEYS?(split_id?36:31):page==PAD?29:page==COAST?26:page==VIDEO?35:page==PERFORMANCE?43:page==HOME?(or_count()==16?25:or_count()==15?27:or_count()==14?29:or_count()==13?31:or_count()==12?33:36):page>=ARCADE?55:page==FEEDBACK?25:72;}
static int or_top(void){return page==INPUT_TEST?506:page==INPUT_CAL?311: page==WHEEL_COMPARE?312:page==WHEEL_LAB?197:page==FEEDBACK?158:page==TIME_TRIAL?296:page==PERFORMANCE?345:page==COAST?134:split_id&&page==HOME?182:page==RADIO?237:page==HOME?148:(page==QUIT_GAME||page==RELOAD)?208:page>=FEEDBACK?148:148;}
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
 if(page==INPUT_TEST)return L"Back to Arcade settings";
 if(page==INPUT_CAL)return labLabel(i,v);
 if(page==WHEEL_COMPARE){
  static const wchar_t *items[]={L"Test method",L"Test spring",L"Test vibration",L"Use in setup",L"Back to setup"};
  if(i==0)wcscpy(v,wtMethodName(comparison.method));
  return items[i];
 }
 if(page==WHEEL_LAB){
  static const wchar_t *labels[]={L"FFB method",L"Minimum force",L"Wheel rotation",L"Dynamic centring",
   L"Steering force",L"Vibration master",L"Road surface",L"Collision",L"FFB boost",L"Centring strength",L"Compare methods",L"Restore defaults",L"Apply settings"};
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
  else if(i>=4&&i<=7)swprintf(v,64,L"%d%%",10*(i==4?draft.force:i==5?draft.vibration:draft.haptic[9-i]));
  return labels[i];
 }
 static const wchar_t *names[][PAD_COUNT+6]={
 {L"Resume",L"Graphics",L"Keyboard",L"Controller",L"Drivers & feedback",L"CRT shaders",L"Jukebox",L"Arcade settings",L"Audio mixer",L"Road records",L"Exit to desktop"},
 {L"Internal resolution",L"Bloom",L"Sun glare",L"Anti-aliasing",L"Anisotropic filtering",L"Car reflections",L"Display mode",L"Frame rate",L"V-Sync",L"Restore defaults",L"Apply settings"},
 {L"Steer left",L"Steer right",L"Accelerate",L"Brake",L"Insert coin",L"Start",L"Shift up",L"Shift down",L"View",L"Test (operator)",L"Service (operator)",L"Restore defaults",L"Apply settings"},
 {L"Steering",L"Steering dead zone",L"Accelerate",L"Brake",L"Insert coin",L"Arcade start",L"Extra pause button",L"View",L"Shift up",L"Shift down",L"Previous track",L"Next track",L"Restore defaults",L"Apply settings"},
 {L"Go back",L"Yes, exit game"},{L"On next launch",L"Restart now"},
 {L"Driver change",L"Wheel feedback",L"Steering force",L"Vibration master",L"Gear shift",L"Drift",L"Collision",L"Road surface",L"Impulse triggers",L"Test vibration",L"Test triggers",L"Wheel tuning",L"Test spring",L"FFB method & setup",L"Restore defaults",L"Apply settings"},
 {L"Display profile",L"Intensity",L"Restore defaults",L"Apply settings"},
 {L"Select track",L"Jump to Custom Radio",L"Play & resume",L"Stop music & resume"},
 {L"Free play",L"Difficulty",L"Starting time",L"Cabinet region",L"Motion notice",L"15 continuous courses",L"Attract sound",L"Input test",L"Calibration settings",L"Restore defaults",L"Apply settings"},
 {L"Music",L"Player engine",L"Voices",L"Effects",L"Tyre skid",L"Stick sensitivity",L"Keyboard steering",L"Restore defaults",L"Apply settings"},
 {L"01    Best score",L"02    Runner-up",L"03    Third place",L"Runs started",L"Top speed",L"Distance driven",L"Back to pit stop"},
 {L"Graphics profile",L"Ambient occlusion  /  GTAO",L"Contact shadows",L"Enhanced car paint",L"Enhanced water",L"God rays",L"Anti-aliasing",L"Enhanced bloom",L"Color grading",L"Dynamic shadows",L"HD surface detail",L"Car shadow strength",L"Car shadow softness",L"Advanced graphics",L"Reset profile",L"Apply settings"}};
 if(!split_id&&page==HOME&&i==or_count()-3-canReturn)return L"Time Attack Deluxe";
 if(page==HOME&&i==or_count()-2-canReturn)return stereo_vr_menu()?L"VR seat & camera":stereo_strength()>=0?L"3D, camera & Photo Mode":L"Camera & Photo Mode";
 if(page==LENS&&stereo_vr_menu()&&i<2){
   static const wchar_t *const views[]={L"Exterior",L"Interior",L"Dash",L"Front of car"};
   int view;float at[3];stereo_seat_get(&view,at);
   if(!i&&!stereo_seat_ready())wcscpy(v,L"In race only");
   if(i)wcscpy(v,views[view]);
   return i?L"VR view":L"Adjust VR seat";
 }
 if(page==LENS&&lensExtra(i)>=X_HANDS){
   static const wchar_t *const hands[]={L"Off",L"On"};
   int kind=lensExtra(i);
   if(kind==X_HANDS)wcscpy(v,hands[stereo_hands()]);
   if(kind==X_DEPTH)swprintf(v,64,L"%d%%",stereo_strength());
   if(kind==X_WHEEL)wcscpy(v,hands[stereo_wheel()]);
   if(kind==X_SHAKE)wcscpy(v,hands[stereo_rumble()]);
   if(kind==X_LOCK)swprintf(v,64,L"%d deg",stereo_wheel_lock());
   return kind==X_GUIDE?L"Show the VR controls":kind==X_HANDS?L"Hands & feet":kind==X_WHEEL?L"VR wheel steering":kind==X_LOCK?L"Turn for full lock":kind==X_SHAKE?L"VR controller rumble":L"3D strength";
 }
 if(page==LENS){
   i-=lensExtras();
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
  if(i==0)wcscpy(v,draft.refresh?L"120 Hz EXP":L"60 Hz");
  if(i==1)wcscpy(v,draft.vsync?L"On":L"Off");
  if(i==2)wcscpy(v,benchWindow==1?L"First 10 s":benchWindow==2?L"Last 10 s":L"Full run");
  return keys[i];
 }
 if(page==DETAIL){
  const wchar_t *keys[]={L"Extended draw distance",L"High quality LOD",L"Depth precision",L"Transparency AA",L"Enhanced particles",L"Edge motion blur",L"Restore defaults",L"Apply settings"};
  const wchar_t *values[][3]={{L"Original",L"Extended",L"Far"},{L"Original",L"High",L"Ultra"},{L"Original",L"2x",L"4x"},{L"Off",L"Light",L"Strong"},{L"Original",L"Enhanced",L"High"},{L"Off",L"Light",L"Strong"}};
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
  int value[]={draft.music,draft.motor,draft.voices,draft.effects,draft.skid,draft.sensitivity};
  if(i<6)swprintf(v,64,L"%d%%",value[i]);
  if(i==6){if(draft.ramp)swprintf(v,64,L"%d ms",(draft.ramp*1000+30)/60);else wcscpy(v,L"Instant");}
 }
 if(page==RECORDS){
  if(i<3){if(book.best[i])swprintf(v,64,L"%07u",book.best[i]);else wcscpy(v,L"-------");}
  if(i==3)swprintf(v,64,L"%u",book.runs);
  if(i==4)swprintf(v,64,L"%u km/h",book.peak);
  if(i==5)swprintf(v,64,L"%.2f km",book.km);
 }
 if(page==RADIO && i==0)swprintf(v,64,L"%02d / %02d",radioTrack+1,15+fileCount);
 if(page==FEEDBACK){
  if(i==13)wcscpy(v,wtMethodName(draft.output.method));
  if(i==11){
   const wchar_t *names[]={L"Auto",L"Base",L"Centre",L"Road",L"Both"};
   wcscpy(v,names[draft.ffbTune]);
  }
  if(i>=4&&i<=8)swprintf(v,64,L"%d%%",draft.haptic[i-4]*10);
  if(!i&&pair)return split_keyboard?L"P1 pad   /   P2 keyboard":L"Two controllers";
  if(i==0)wcscpy(v,draft.shared?L"One pad":L"Automatic");
  if(i==1)wcscpy(v,draft.wheel==1?L"Original":draft.wheel==2?L"Combined":L"Physics");
  if(i==2||i==3)swprintf(v,64,L"%d%%",10*(i==2?draft.force:draft.vibration));
 }
 if(page==TUBE){
  const wchar_t *profiles[]={L"Off",L"Arcade CRT",L"Soft CRT",L"Sharp CRT",L"SD 29\" FST",L"DX 46\""};
  if(i==0)wcscpy(v,profiles[draft.crt]);
  if(i==1)swprintf(v,64,L"%d%%",10*draft.intensity);
 }
 if(page==VIDEO){
  if(i==8)wcscpy(v,draft.vsync?L"On":L"Off");
  if(i==7)wcscpy(v,draft.refresh?L"120 Hz  EXP":L"60 Hz");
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
     int b=draft.pad[i-2];if(b>=32)wcscpy(v,b==32?L"RT":L"LT");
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
 const wchar_t *titles[]={L"Pit stop",L"Graphics",L"Keyboard",L"Controller",L"Exit to desktop?",L"Settings saved",L"Drivers & feedback",L"CRT shaders",L"Jukebox",L"Arcade settings",L"Audio mixer",L"Road records",L"Deluxe graphics",L"Advanced graphics",L"Performance",L"Scene detail",L"Controller rescue",L"Dynamic Camera",L"",L"Wheel setup",L"FFB test",L"Input test",L"Calibration"};
 if(lensExtras())titles[LENS]=stereo_vr_menu()?L"VR seat & camera":L"3D & camera";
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
    int y=193+m*28;
    if(m==mode)pause_fill(dc,34,y,630,26,RGB(9,94,112));
    pause_text(dc,item,49,y,wtMethodName(m),m==mode?gold:white);
    for(int k=0;k<2;k++){
     int result=comparison.result[m][k];
     pause_text(dc,hint,k?314:497,y+3,wtLastResult(result),result<0?RGB(255,154,130):white);
    }
   }
   pause_text(dc,hint,43,280,L"Last driver status only. Compare what you feel at the rim.",ice);
 }
 if(page==WHEEL_LAB){
   const wchar_t *tips[]={draft.output.method==2?L"Native DirectInput / One force signal":draft.output.method?L"SDL / Software centring + vibration":L"SDL / Driver spring and damping",
    L"Compensation as a share of the limit",L"Match the full rotation in your driver",L"Return force builds with speed",
    L"Steering and damping",L"Master for road, gears and impacts",L"Kerbs, rough ground and road edges",
    L"Wall contact and crash response",L"Lift weak forces within your limit",L"Return force during driving only",L"Try a spring or pulse before saving",L"Reset this page only",L"Save and return to Pit stop"};
   pause_text(dc,hint,34,98,!draft.output.method&&row>=1&&row<=3?L"Choose Enhanced or Direct Drive first":tips[row],ice);
   int slot=pad_slot(driver_id());
   SDL_LockJoysticks();
   Wheel *w=&wheels[slot];
   const wchar_t *status=SDL_AtomicGet(&wheelCut)?L"Output cut":!wtPad(g_pad[slot])?L"No wheel":
    !wt.gain?L"FFB off":!wheelReady(slot)?L"Unavailable":w->driver==1?L"Last playing":w->driver==0?L"Last idle":L"Unverified";
   swprintf(sub,128,L"Applied %ls   /   Limit %d%%   /   %ls",wtMethodName(current.output.method),wt.gain,status);
   if(wtPad(g_pad[slot])&&draft.output.method){
    size_t len=wcslen(sub);
    swprintf(sub+len,128-len,L"   /   %+.0f\u00b0",wtAngle(w->model,draft.output,wtSteering(g_pad[slot])/32767.f));
   }
   pause_text(dc,hint,39,142,sub,gold);
   if(current.output.method!=draft.output.method)swprintf(sub,128,L"Selected %ls   /   Choose Apply settings to switch",wtMethodName(draft.output.method));
   else if(wtPack(current.output)!=wtPack(draft.output))wcscpy(sub,L"Apply settings to use this setup.");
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
   int seat=pad_slot(driver_id());
   const wchar_t *status=SDL_AtomicGet(&wheelCut)?L"Output cut":!wtPad(g_pad[seat])?L"No wheel":
    !wt.gain?L"FFB off":wheelReady(seat)?L"Ready":L"Unavailable";
   swprintf(sub,128,L"Applied %ls   /   %ls   /   Limit %d%%   /   Boost %d%%",wtMethodName(current.output.method),status,wt.gain,100+25*current.output.boost);
   pause_text(dc,hint,39,135,sub,gold);
   swprintf(sub,128,L"%ls  /  D%d  /  %ls",g_pad[0]&&g_pad[1]?L"2 pads":g_pad[0]||g_pad[1]?L"1 pad":L"No pad",driver_id()+1,
       testResult==1?L"Pulse sent":testResult==2?L"Rumble unavailable":testResult==3?L"Trigger pulse sent":testResult==4?L"Triggers unavailable":testResult==5?L"Increase trigger strength":row==8||row==10?L"Requires supported triggers":
       draft.wheel==1&&(row==4||row==5)?L"Not used by Original wheel feedback":L"Adjust strength");
   if(row==1)swprintf(sub,128,L"%ls%ls",draft.wheel==1?L"Steering wheels: the arcade game's own forces":draft.wheel==2?L"Steering wheels: physics plus the arcade's knocks":L"Steering wheels: forces from the car",draft.wheel&&!bootBoard?L"  /  Restart":L"");
   if(row==11){
    const wchar_t *tune[]={L"G29 / G920 / G923 / T300 use Both",L"Use the 05 response curve",L"More return force near centre",L"More texture on rough ground",L"Centre and road together"};
    wcscpy(sub,draft.wheel==1?L"Use Physics or Combined to tune":tune[draft.ffbTune]);
   }
   if(row==13)wcscpy(sub,L"Enter / A   Method and diagnostics");
   if(row==12||(wtActive&&(row==2||row==3||row==9)&&wtPad(g_pad[pad_slot(driver_id())])))
     wheelFeedbackHint(sub,pad_slot(driver_id()),row,testResult,row==12?draft.force:draft.vibration);
   pause_text(dc,hint,34,98,sub,ice);
 }
 if(page==PAD)pause_text(dc,hint,34,98,L"Start pauses and resumes a race",ice);
 if(page==TUBE)pause_text(dc,hint,34,98,L"Applied on resume",ice);
 if(page==INPUT_TEST||page==INPUT_CAL)labDraw(dc,item,hint);
 if(page==ARCADE)pause_text(dc,hint,34,98,row==7?L"Live steering, pedals and switches":row==8?L"Preview and save input response":row==0||row==3?L"Restart for free play or region":row==4?L"BEFORE YOU START    /    Motion notice":row==5?L"Available at your next mode selection":row==6?L"Applies to the next attract sequence":L"Race settings apply next run",ice);
 if(page==MIXER)pause_text(dc,hint,34,98,row==4?L"Tyre slip / Relative to Effects":row==6?L"Time to full steering lock":L"Applied on resume",ice);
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
   const wchar_t *extra[]={L"Move your seat and see it change, race frozen",L"Also on A or Y while racing    /    Hold Y to move the seat",L"Drawn on the driver and passenger in the car",L"Hold both controllers like a wheel    /    Click left stick",L"How far to turn the VR wheel",L"Strength is under Drivers & feedback",L"A picture of what each button does",L"How far apart the two pictures are"};
   int kind=lensExtra(row);
   pause_text(dc,hint,34,98,kind>=0?extra[kind]:tips[row-lensExtras()],ice);
 }
 if(page==PERFORMANCE)benchPanel(dc,item,hint,ice,gold,white);
 if(page==VIDEO)pause_text(dc,hint,34,101,row==3?aaHint():row==7?flowHint():row==8?syncHint():L"Restart for size, mode or reflections",ice);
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
      if((page>=FEEDBACK&&page!=RECORDS&&!(page==LENS&&(lensExtra(i)==X_SEAT||lensExtra(i)==X_GUIDE||i==lensExtras()))&&!(page==FEEDBACK&&i==13)&&!(page==WHEEL_LAB&&i>=1&&i<=3&&!draft.output.method))||page==VIDEO||(page==PAD&&i<2)){
        pause_text(dc,item,W-259,cy,L"<",on?navy:ice);pause_text(dc,item,W-69,cy,L">",on?navy:ice);
      }
    }else if(on)pause_text(dc,item,W-69,cy,L">",navy);
 }
 const wchar_t *msg=L"Enter / A   Select                 Esc / B   Back";
 if(page==HOME)msg=!split_id&&pending()?L"Restart to apply pending settings.":L"Enter / A   Select                 Esc / B   Resume";
 if(page>=FEEDBACK||page==VIDEO)msg=L"Left / right   Adjust       Enter / A   Select       Esc / B   Cancel";
 if(page==INPUT_TEST)msg=L"Try your controls     /     Esc or B   Back";
 if(page==INPUT_CAL)msg=L"Left / right   Adjust       Enter / A   Select       Esc / B   Cancel";
 if(page==WHEEL_COMPARE)msg=L"Left / right   Method       Enter / A   Select       Esc / B   Back";
 if(page==RESCUE)msg=pair?L"Esc / B   Leave race":L"Enter   Use keyboard         Esc / B   Leave race";
 if(page==RECORDS)msg=L"Enter / A   Back                     Esc / B   Back";
 if(page==RADIO)msg=L"Left / right   Browse tracks        Enter / A   Select        Esc / B   Back";
 if(page==KEYS||page==PAD)msg=L"Select to rebind. Existing inputs swap. Esc / B cancels changes.";
 if(orListen)msg=page==KEYS?L"Press a key. Esc cancels. Function keys are reserved.":L"Press a button or pedal trigger. Esc cancels. B is reserved for Back.";
 if(saveError)msg=saveError==4?stereo_vr_menu()?L"Start a race first.":L"Photo Mode is available during a race.":saveError==3?L"Music playback is available during a race.":saveError==1?L"Could not save OutRun.ini. Check write access.":L"Input unavailable. Choose another input or cancel.";
 if(saveError&&page==INPUT_CAL&&labWheel)msg=L"Could not save this wheel profile. Check the device and profile.";
 pause_text(dc,hint,34,H-42,msg,saveError?RGB(255,128,95):ice);
}

